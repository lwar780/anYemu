/* vine_lmkd: Android's lmkd for a rootless guest.
 *
 * The real lmkd needs PSI or memcg, both closed to an app uid. Without an
 * lmkd every oom-adj update stalls system_server ~3 s, and without kills
 * the guest keeps every app it ever started until the host's lmkd kills
 * the whole app, guest and all. So this takes system_server's process
 * priorities on /dev/socket/lmkd and, once a second, kills the least
 * important guest app while
 *   - the apps' proportional memory (Pss+SwapPss) is over the instance's
 *     budget (cached apps only), or
 *   - the host runs low on memory (cached apps, then background ones).
 * Protocol: system/memory/lmkd/include/lmkd.h (Android 13).
 *
 *   vine_lmkd [--budget-mb N] [--proc-root DIR]       socket comes from init
 *   vine_lmkd [--budget-mb N] [--proc-root DIR] PATH  listens on PATH (tests)
 */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

enum {
    LMK_PROCPRIO = 1,
    LMK_PROCREMOVE = 2,
    LMK_PROCPURGE = 3,
    LMK_GETKILLCNT = 4,
    LMK_SUBSCRIBE = 5,
    LMK_PROCKILL = 6,
    LMK_UPDATE_PROPS = 7,
};
#define MAX_CLIENTS 8
#define MAX_PROCS 2048

enum {
    ADJ_CACHED = 900,           /* CACHED_APP_MIN_ADJ */
    ADJ_PREVIOUS = 700,         /* PREVIOUS_APP_ADJ: the last app, services, cached */
    TICK_MS = 1000,
    PRESSED_TICK_MS = 250,      /* after a kill, look again soon */
    SMAPS_TTL_MS = 5000,        /* min interval between smaps_rollup reads per pid */
    SMAPS_BUDGET_PER_TICK = 16, /* max smaps_rollup reads per check_memory() tick */
};

struct proc {
    int32_t pid, uid, adj;
    long kb;            /* last measured memory in KB, -1 if not yet measured */
    int64_t sampled_ms; /* CLOCK_MONOTONIC ms of last measurement */
    uint8_t no_smaps;   /* smaps_rollup unavailable/unreadable for this pid */
};

static struct proc procs[MAX_PROCS];
static int nprocs;
static int kill_count;
static long page_kb;
static const char *proc_root = "/proc";

static struct proc *find(int32_t pid)
{
    for (int i = 0; i < nprocs; ++i)
        if (procs[i].pid == pid) return &procs[i];
    return NULL;
}

static void forget(int32_t pid)
{
    struct proc *p = find(pid);
    if (p) *p = procs[--nprocs];
}

/* Return values for per-metric readers:
 *   >= 0  measured KB
 *   -1    file missing (ENOENT / ESRCH)
 *   -2    file unreadable or missing expected field (try fallback)
 */
static long read_smaps_rollup_kb(int32_t pid)
{
    char path[256], line[256];
    int n = snprintf(path, sizeof path, "%s/%d/smaps_rollup", proc_root, (int)pid);
    if (n < 0 || n >= (int)sizeof path) return -2;
    FILE *f = fopen(path, "re");
    if (!f) return (errno == ENOENT || errno == ESRCH) ? -1 : -2;
    long pss = -1, swap_pss = 0;
    while (fgets(line, sizeof line, f)) {
        long val;
        if (sscanf(line, "Pss: %ld", &val) == 1) pss = val;
        else if (sscanf(line, "SwapPss: %ld", &val) == 1) swap_pss = val;
    }
    fclose(f);
    if (pss < 0) return -2;
    return pss + swap_pss;
}

static long read_status_kb(int32_t pid)
{
    char path[256], line[256];
    int n = snprintf(path, sizeof path, "%s/%d/status", proc_root, (int)pid);
    if (n < 0 || n >= (int)sizeof path) return -2;
    FILE *f = fopen(path, "re");
    if (!f) return (errno == ENOENT || errno == ESRCH) ? -1 : -2;
    long rss_anon = -1, vm_swap = 0;
    while (fgets(line, sizeof line, f)) {
        long val;
        if (sscanf(line, "RssAnon: %ld", &val) == 1) rss_anon = val;
        else if (sscanf(line, "VmSwap: %ld", &val) == 1) vm_swap = val;
    }
    fclose(f);
    if (rss_anon < 0) return -2;
    return rss_anon + vm_swap;
}

static long read_statm_kb(int32_t pid)
{
    char path[256], buf[128];
    int n = snprintf(path, sizeof path, "%s/%d/statm", proc_root, (int)pid);
    if (n < 0 || n >= (int)sizeof path) return -2;
    FILE *f = fopen(path, "re");
    if (!f) return (errno == ENOENT || errno == ESRCH) ? -1 : -2;
    long size = 0, resident = 0, shared = 0;
    int ok = fgets(buf, sizeof buf, f) && sscanf(buf, "%ld %ld %ld", &size, &resident, &shared) == 3;
    fclose(f);
    if (!ok) return -2;
    return resident > shared ? (resident - shared) * page_kb : 0;
}

static int proc_alive(int32_t pid)
{
    return kill(pid, 0) == 0 || errno != ESRCH;
}

/* Refresh p->kb using bounded smaps_rollup reads with status/statm fallbacks.
 * Returns 0 if the process is gone, 1 if it should be kept. */
static int sample_proc(struct proc *p, int64_t now, int *smaps_left)
{
    int stale = p->kb < 0 || (now - p->sampled_ms) >= SMAPS_TTL_MS;
    if (!stale) return proc_alive(p->pid);

    if (!p->no_smaps && *smaps_left > 0) {
        (*smaps_left)--;
        long kb = read_smaps_rollup_kb(p->pid);
        if (kb >= 0) {
            p->kb = kb;
            p->sampled_ms = now;
            return 1;
        }
        if (kb == -1 && !proc_alive(p->pid)) return 0;
        p->no_smaps = 1;
    }

    if (p->no_smaps) {
        long kb = read_status_kb(p->pid);
        if (kb < 0 && !(kb == -1 && !proc_alive(p->pid)))
            kb = read_statm_kb(p->pid);
        if (kb >= 0) {
            p->kb = kb;
            p->sampled_ms = now;
            return 1;
        }
        if (!proc_alive(p->pid)) return 0;
        return 1;
    }

    /* smaps_rollup budget exhausted for this tick; keep cached kb if any */
    return proc_alive(p->pid);
}

/* MemAvailable and MemTotal in KB, 0 if unknown; returns 1 if both were read */
static int host_memory(long *avail, long *total)
{
    char path[256], line[128];
    *avail = *total = 0;
    int got_avail = 0, got_total = 0;
    int n = snprintf(path, sizeof path, "%s/meminfo", proc_root);
    if (n < 0 || n >= (int)sizeof path) return 0;
    FILE *f = fopen(path, "re");
    if (!f) return 0;
    while (fgets(line, sizeof line, f)) {
        long val;
        if (sscanf(line, "MemTotal: %ld", &val) == 1) { *total = val; got_total = 1; }
        if (sscanf(line, "MemAvailable: %ld", &val) == 1) { *avail = val; got_avail = 1; }
    }
    fclose(f);
    return got_avail && got_total;
}

/* The lowest adj that may be killed now, or INT32_MAX for none */
static int32_t kill_floor(long budget_kb, long used_kb, int have_host, long avail, long total)
{
    if (have_host && total > 0 && avail >= 0) {
        if (avail < total / 16) return ADJ_PREVIOUS;
        if (avail < total / 8) return ADJ_CACHED;
    }
    if (budget_kb > 0 && used_kb > budget_kb) return ADJ_CACHED;
    return INT32_MAX;
}

static void send_ints(int fd, const int32_t *v, int n)
{
    int32_t out[4];
    for (int i = 0; i < n; ++i) out[i] = (int32_t)htonl((uint32_t)v[i]);
    (void)send(fd, out, (size_t)n * sizeof(int32_t), MSG_NOSIGNAL);
}

static int64_t now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

/* Kills one app if memory is short; true if it did */
static int check_memory(long budget_kb, const int *subscribers, const struct pollfd *pfd, int n)
{
    const int64_t now = now_ms();
    int smaps_left = SMAPS_BUDGET_PER_TICK;
    long used = 0;
    for (int i = 0; i < nprocs;) {
        if (!sample_proc(&procs[i], now, &smaps_left)) {
            procs[i] = procs[--nprocs]; /* died without a PROCREMOVE yet */
            continue;
        }
        if (procs[i].kb > 0) used += procs[i].kb;
        ++i;
    }
    long avail, total;
    int have_host = host_memory(&avail, &total);
    const int32_t floor = kill_floor(budget_kb, used, have_host, avail, total);
    struct proc *victim = NULL;
    long victim_kb = -1;
    for (int i = 0; i < nprocs; ++i) {
        struct proc *p = &procs[i];
        if (p->adj < floor) continue;
        if (!victim || p->adj > victim->adj || (p->adj == victim->adj && p->kb > victim_kb)) {
            victim = p;
            victim_kb = p->kb;
        }
    }
    if (!victim || kill(victim->pid, SIGKILL) != 0) return 0;
    fprintf(stderr, "vine_lmkd: killed pid %d (adj %d, %ld KB): apps %ld KB of %ld, host %ld of %ld KB free\n",
            (int)victim->pid, (int)victim->adj, victim_kb, used, budget_kb, avail, total);
    ++kill_count;
    const int32_t note[3] = { LMK_PROCKILL, victim->pid, victim->uid };
    for (int i = 1; i < n; ++i)
        if (subscribers[i]) send_ints(pfd[i].fd, note, 3);
    forget(victim->pid);
    return 1;
}

static void handle(int fd, const int32_t *req, size_t len, int *subscribed)
{
    if (len < sizeof(int32_t)) return;
    int32_t v[8];
    size_t cnt = len / sizeof(int32_t);
    if (cnt > 8) cnt = 8;
    for (size_t i = 0; i < cnt; ++i) v[i] = (int32_t)ntohl((uint32_t)req[i]);
    switch (v[0]) {
    case LMK_PROCPRIO:
        if (cnt >= 4) {
            struct proc *p = find(v[1]);
            if (!p && nprocs < MAX_PROCS) {
                p = &procs[nprocs++];
                p->pid = v[1];
                p->uid = v[2];
                p->adj = v[3];
                p->kb = -1;
                p->sampled_ms = 0;
                p->no_smaps = 0;
            } else if (p) {
                if (p->uid != v[2]) {
                    p->kb = -1;
                    p->sampled_ms = 0;
                    p->no_smaps = 0;
                }
                p->uid = v[2];
                p->adj = v[3];
            }
        }
        break;
    case LMK_PROCREMOVE:
        if (cnt >= 2) forget(v[1]);
        break;
    case LMK_PROCPURGE:
        nprocs = 0;
        break;
    case LMK_SUBSCRIBE:
        *subscribed = 1;
        break;
    case LMK_GETKILLCNT: {
        const int32_t r[2] = { LMK_GETKILLCNT, kill_count };
        send_ints(fd, r, 2);
        break;
    }
    case LMK_UPDATE_PROPS: {
        const int32_t r[2] = { LMK_UPDATE_PROPS, 0 };
        send_ints(fd, r, 2);
        break;
    }
    default: break; /* LMK_TARGET and the rest */
    }
}

static int open_socket(const char *path)
{
    if (path) {
        struct sockaddr_un sa = { .sun_family = AF_UNIX };
        if (strlen(path) >= sizeof sa.sun_path) return -1;
        strcpy(sa.sun_path, path);
        unlink(path);
        int fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
        if (fd < 0 || bind(fd, (struct sockaddr *)&sa, sizeof sa) != 0) return -1;
        return fd;
    }
    const char *env = getenv("ANDROID_SOCKET_lmkd");
    return env ? atoi(env) : -1;
}


int main(int argc, char **argv)
{
    long budget_kb = 0;
    const char *path = NULL;
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--budget-mb") && i + 1 < argc) budget_kb = atol(argv[++i]) * 1024;
        else if (!strcmp(argv[i], "--proc-root") && i + 1 < argc) proc_root = argv[++i];
        else path = argv[i];
    }
    page_kb = sysconf(_SC_PAGESIZE) / 1024;
    int lfd = open_socket(path);
    if (lfd < 0 || listen(lfd, MAX_CLIENTS) != 0) {
        fprintf(stderr, "vine_lmkd: no control socket\n");
        return 1;
    }
    struct pollfd pfd[1 + MAX_CLIENTS];
    int subscribed[1 + MAX_CLIENTS] = { 0 };
    int n = 1;
    pfd[0] = (struct pollfd){ .fd = lfd, .events = POLLIN };
    int tick = TICK_MS;
    int64_t next = now_ms() + tick;
    for (;;) {
        int64_t wait = next - now_ms();
        if (poll(pfd, (nfds_t)n, wait > 0 ? (int)wait : 0) < 0 && errno != EINTR) return 1;
        if ((pfd[0].revents & POLLIN) && n < 1 + MAX_CLIENTS) {
            int c = accept4(lfd, NULL, NULL, SOCK_CLOEXEC);
            if (c >= 0) {
                subscribed[n] = 0;
                pfd[n++] = (struct pollfd){ .fd = c, .events = POLLIN };
            }
        }
        for (int i = 1; i < n; ++i) {
            if (!pfd[i].revents) continue;
            int32_t req[16];
            ssize_t got = recv(pfd[i].fd, req, sizeof req, 0);
            if (got <= 0) {
                close(pfd[i].fd);
                subscribed[i] = subscribed[n - 1];
                pfd[i--] = pfd[--n];
                continue;
            }
            handle(pfd[i].fd, req, (size_t)got, &subscribed[i]);
        }
        if (now_ms() >= next) {
            tick = check_memory(budget_kb, subscribed, pfd, n) ? PRESSED_TICK_MS : TICK_MS;
            next = now_ms() + tick;
        }
    }
}
