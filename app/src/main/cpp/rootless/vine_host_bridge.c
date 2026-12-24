/* vine_host_bridge: guest-side consumer/producer for the host hardware bridge.
 *
 * The host app writes <instance>/rootless/run/telephony.json every second; the
 * instance's run dir is bound to /run/user/1000 inside the guest.
 *
 * Responsibilities:
 *   1. Mirror telephony.json into the gsm.* properties TelephonyManager reads
 *      directly (gsm.sim.state, gsm.operator.*, gsm.sim.operator.*, isroaming,
 *      phone-type).
 *   2. Derive a deterministic, Luhn-valid, GUEST-ONLY 15-digit IMEI from the
 *      emulated guest device identity (ro.product.{manufacturer,brand,model,
 *      device} + optional ro.boot.serialno). Never reads or mirrors the host
 *      IMEI. Publishes it to persist.vine.imei (and OEM/RIL cache props
 *      ro.ril.oem.imei, ril.imei, ril.imei0, gsm.imei).
 *      NOTE: AOSP TelephonyManager.getImei() does NOT read properties; it goes
 *      through ITelephony Binder ("phone") -> com.android.phone -> IRadioModem.
 *      See app/src/main/cpp/rootless/TELEPHONY_BRIDGE_DESIGN.md for the exact
 *      minimal IRadioModem/framework hook options to wire persist.vine.imei
 *      into TelephonyManager.getImei().
 *   3. Atomically write <state_dir>/dial.req (--dial <number|tel:uri>) so the
 *      host hardware bridge (HostHardwareBridge.handleDialRequest) opens or
 *      notifies the user to dial the number on the host OS.
 *      NOTE: Android Telecom requires an installed APK with a registered
 *      PhoneAccount/ConnectionService to intercept dialer Call button taps;
 *      see TELEPHONY_BRIDGE_DESIGN.md.
 *
 * Usage:
 *   vine_host_bridge                                          run daemon loop
 *   vine_host_bridge --once                                   print props, set nothing
 *   vine_host_bridge --imei                                   print derived guest IMEI
 *   vine_host_bridge --imei-identity <mfr> <br> <mdl> <dev> [serial]
 *                                                             derive IMEI for identity
 *   vine_host_bridge --verify-imei <imei>                     exit 0 iff Luhn-valid
 *   vine_host_bridge --dial <number|tel:uri>                  write dial.req atomically
 *   vine_host_bridge --sensors                                print parsed sensors.json state
 *   vine_host_bridge --location                               print parsed location.json state
 *   vine_host_bridge --location-inject                        inject location.json via cmd location
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#ifdef __ANDROID__
extern int __system_property_set(const char *key, const char *value);
extern int __system_property_get(const char *key, char *value);
#define PROP_VAL_MAX_LEN 92
#else
#define PROP_VAL_MAX_LEN 92
static int __system_property_set(const char *key, const char *value)
{
    (void)key;
    (void)value;
    return 0;
}
static int __system_property_get(const char *key, char *value)
{
    (void)key;
    if (value) value[0] = '\0';
    return 0;
}
#endif

#define DEFAULT_STATE_DIR "/run/user/1000"
#define MAX_DIAL_LEN 64

static const char *get_state_dir(void)
{
    const char *env = getenv("VINE_STATE_DIR");
    return (env && *env) ? env : DEFAULT_STATE_DIR;
}

static char *read_all(const char *path, size_t *len)
{
    FILE *f = fopen(path, "r");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long n = ftell(f);
    if (n < 0 || n > (1 << 20)) { fclose(f); return NULL; }
    rewind(f);
    char *buf = (char *)malloc((size_t)n + 1);
    if (!buf) { fclose(f); return NULL; }
    size_t got = fread(buf, 1, (size_t)n, f);
    fclose(f);
    buf[got] = 0;
    if (len) *len = got;
    return buf;
}

/* Value of "key" in a flat JSON object: strings without quotes, scalars raw.
 * Returns 1 when found. */
static int json_field(const char *j, const char *key, char *out, size_t outn)
{
    if (!j || !key || !out || outn == 0) return 0;
    char pat[96];
    snprintf(pat, sizeof pat, "\"%s\"", key);
    const char *p = strstr(j, pat);
    if (!p) return 0;
    p += strlen(pat);
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') ++p;
    if (*p != ':') return 0;
    ++p;
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') ++p;
    size_t n = 0;
    if (*p == '"') {
        ++p;
        while (*p && *p != '"' && n + 1 < outn) {
            if (*p == '\\' && p[1]) ++p;
            out[n++] = *p++;
        }
        out[n] = 0;
        return 1;
    }
    while (*p && *p != ',' && *p != '}' && *p != ' ' && *p != '\t' &&
           *p != '\n' && *p != '\r' && n + 1 < outn) out[n++] = *p++;
    out[n] = 0;
    return 1;
}

static void set_prop(const char *key, const char *value)
{
    static char last_key[64][64];
    static char last_val[64][128];
    static int slots = 0;
    if (!key || !value || !*value) return;
    for (int i = 0; i < slots; ++i)
        if (strcmp(last_key[i], key) == 0) {
            if (strcmp(last_val[i], value) == 0) return;
            snprintf(last_val[i], sizeof last_val[i], "%s", value);
            __system_property_set(key, value);
            return;
        }
    if (slots < 64) {
        snprintf(last_key[slots], sizeof last_key[slots], "%s", key);
        snprintf(last_val[slots], sizeof last_val[slots], "%s", value);
        ++slots;
    }
    __system_property_set(key, value);
}

static int get_prop_first(const char *k1, const char *k2, char *out, size_t outn)
{
    char tmp[PROP_VAL_MAX_LEN];
    tmp[0] = '\0';
    if (k1 && __system_property_get(k1, tmp) > 0 && tmp[0] != '\0') {
        snprintf(out, outn, "%s", tmp);
        return 1;
    }
    tmp[0] = '\0';
    if (k2 && __system_property_get(k2, tmp) > 0 && tmp[0] != '\0') {
        snprintf(out, outn, "%s", tmp);
        return 1;
    }
    out[0] = '\0';
    return 0;
}

/* -------------------------------------------------------------------------
 * Guest-only deterministic Luhn-valid IMEI derivation
 * ------------------------------------------------------------------------- */

static uint64_t fnv1a_64_update(uint64_t h, const char *s)
{
    if (!s) return h;
    for (const unsigned char *p = (const unsigned char *)s; *p; ++p) {
        h ^= (uint64_t)(*p);
        h *= 1099511628211ULL;
    }
    return h;
}

static int luhn_check_digit(const char digits14[15])
{
    int sum = 0;
    for (int i = 0; i < 14; ++i) {
        int d = digits14[i] - '0';
        /* Double every second digit from the right (0-based odd indices 1,3,...,13). */
        if (i % 2 == 1) {
            d *= 2;
            if (d > 9) d -= 9;
        }
        sum += d;
    }
    return (10 - (sum % 10)) % 10;
}

static int is_valid_imei_luhn(const char *imei)
{
    if (!imei) return 0;
    for (int i = 0; i < 15; ++i) {
        if (imei[i] < '0' || imei[i] > '9') return 0;
    }
    if (imei[15] != '\0') return 0;
    return (imei[14] - '0') == luhn_check_digit(imei);
}

static void derive_guest_imei(const char *manufacturer,
                              const char *brand,
                              const char *model,
                              const char *device,
                              const char *serial,
                              char out[16])
{
    const char *mfr = manufacturer ? manufacturer : "";
    const char *br  = brand ? brand : "";
    const char *mdl = model ? model : "";
    const char *dev = device ? device : "";
    const char *ser = (serial && strcmp(serial, "unknown") != 0) ? serial : "";

    /* Two independent FNV-1a 64-bit hashes over the guest identity tuple. */
    uint64_t h1 = 14695981039346656037ULL;
    h1 = fnv1a_64_update(h1, "vine-imei-v1|");
    h1 = fnv1a_64_update(h1, mfr); h1 = fnv1a_64_update(h1, "|");
    h1 = fnv1a_64_update(h1, br);  h1 = fnv1a_64_update(h1, "|");
    h1 = fnv1a_64_update(h1, mdl); h1 = fnv1a_64_update(h1, "|");
    h1 = fnv1a_64_update(h1, dev); h1 = fnv1a_64_update(h1, "|");
    h1 = fnv1a_64_update(h1, ser);

    uint64_t h2 = 0xcbf29ce484222325ULL ^ 0x9e3779b97f4a7c15ULL;
    h2 = fnv1a_64_update(h2, "tac-snr|");
    h2 = fnv1a_64_update(h2, dev); h2 = fnv1a_64_update(h2, "|");
    h2 = fnv1a_64_update(h2, mdl); h2 = fnv1a_64_update(h2, "|");
    h2 = fnv1a_64_update(h2, br);  h2 = fnv1a_64_update(h2, "|");
    h2 = fnv1a_64_update(h2, mfr); h2 = fnv1a_64_update(h2, "|");
    h2 = fnv1a_64_update(h2, ser);

    /* Reporting Body Identifier "35" + 6-digit deterministic TAC + 6-digit SNR. */
    unsigned long tac_tail = (unsigned long)(h1 % 1000000ULL);
    unsigned long snr      = (unsigned long)(h2 % 1000000ULL);
    snprintf(out, 16, "35%06lu%06lu", tac_tail, snr);
    out[14] = (char)('0' + luhn_check_digit(out));
    out[15] = '\0';
}

static void derive_imei_from_guest_props(char out[16])
{
    char mfr[PROP_VAL_MAX_LEN], br[PROP_VAL_MAX_LEN];
    char mdl[PROP_VAL_MAX_LEN], dev[PROP_VAL_MAX_LEN];
    char ser[PROP_VAL_MAX_LEN];

    get_prop_first("ro.product.manufacturer", "ro.product.vendor.manufacturer", mfr, sizeof mfr);
    get_prop_first("ro.product.brand", "ro.product.vendor.brand", br, sizeof br);
    get_prop_first("ro.product.model", "ro.product.vendor.model", mdl, sizeof mdl);
    get_prop_first("ro.product.device", "ro.product.vendor.device", dev, sizeof dev);
    get_prop_first("ro.boot.serialno", "ro.serialno", ser, sizeof ser);

    derive_guest_imei(mfr, br, mdl, dev, ser, out);
}

static void apply_guest_imei(int print_only)
{
    char imei[16];
    derive_imei_from_guest_props(imei);

    const char *props[] = {
        "persist.vine.imei",
        "ro.ril.oem.imei",
        "ril.imei",
        "ril.imei0",
        "gsm.imei",
    };
    for (size_t i = 0; i < sizeof props / sizeof props[0]; ++i) {
        if (print_only) printf("%s=%s\n", props[i], imei);
        else set_prop(props[i], imei);
    }
}

/* -------------------------------------------------------------------------
 * Telephony state mirror (host telephony.json -> guest gsm.* properties)
 * ------------------------------------------------------------------------- */

static void apply_telephony(const char *j, int print_only)
{
    char v[128];
    struct { const char *json; const char *prop; } map[] = {
        {"sim_state_name", "gsm.sim.state"},
        {"network_operator_name", "gsm.operator.alpha"},
        {"sim_operator_name", "gsm.sim.operator.alpha"},
        {"network_operator_numeric", "gsm.operator.numeric"},
        {"sim_operator_numeric", "gsm.sim.operator.numeric"},
        {"network_country_iso", "gsm.operator.iso-country"},
        {"sim_country_iso", "gsm.sim.operator.iso-country"},
    };
    for (size_t i = 0; i < sizeof map / sizeof map[0]; ++i) {
        if (!json_field(j, map[i].json, v, sizeof v)) continue;
        if (print_only) printf("%s=%s\n", map[i].prop, v);
        else set_prop(map[i].prop, v);
    }
    if (json_field(j, "is_network_roaming", v, sizeof v)) {
        if (print_only) printf("gsm.operator.isroaming=%s\n", v);
        else set_prop("gsm.operator.isroaming", strcmp(v, "true") == 0 ? "true" : "false");
    }
    if (json_field(j, "phone_type", v, sizeof v)) {
        if (print_only) printf("gsm.current.phone-type=%s\n", v);
        else set_prop("gsm.current.phone-type", v);
    }
}

/* -------------------------------------------------------------------------
 * Atomic dial.req writer (guest -> host HostHardwareBridge.handleDialRequest)
 * ------------------------------------------------------------------------- */

static int normalize_dial_number(const char *raw, char *out, size_t outn)
{
    if (!raw || !out || outn < 2) return 0;
    while (*raw && isspace((unsigned char)*raw)) ++raw;
    if (strncasecmp(raw, "tel:", 4) == 0) {
        raw += 4;
        while (*raw && isspace((unsigned char)*raw)) ++raw;
    }

    size_t len = strlen(raw);
    while (len > 0 && isspace((unsigned char)raw[len - 1])) --len;
    if (len == 0 || len > MAX_DIAL_LEN || len + 1 > outn) return 0;

    int has_dialable = 0;
    for (size_t i = 0; i < len; ++i) {
        unsigned char c = (unsigned char)raw[i];
        if ((c >= '0' && c <= '9') || c == '*' || c == '#') {
            has_dialable = 1;
        } else if (c == '+' || c == ',' || c == ';' || c == '-' ||
                   c == '(' || c == ')' || c == ' ') {
            /* allowed formatting characters */
        } else {
            return 0;
        }
        out[i] = (char)c;
    }
    if (!has_dialable) return 0;
    out[len] = '\0';
    return 1;
}

static int write_dial_request(const char *state_dir, const char *raw_number)
{
    char number[MAX_DIAL_LEN + 1];
    if (!normalize_dial_number(raw_number, number, sizeof number)) {
        fprintf(stderr, "vine_host_bridge: invalid dial number\n");
        return 2;
    }

    char tmp_path[512];
    char dst_path[512];
    static unsigned long seq = 0;
    int n1 = snprintf(tmp_path, sizeof tmp_path, "%s/.dial.req.tmp.%ld.%lu",
                      state_dir, (long)getpid(), ++seq);
    int n2 = snprintf(dst_path, sizeof dst_path, "%s/dial.req", state_dir);
    if (n1 < 0 || (size_t)n1 >= sizeof tmp_path || n2 < 0 || (size_t)n2 >= sizeof dst_path) {
        fprintf(stderr, "vine_host_bridge: state dir path too long\n");
        return 1;
    }

    int fd = open(tmp_path, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW, 0644);
    if (fd < 0) {
        fprintf(stderr, "vine_host_bridge: open %s failed: %s\n", tmp_path, strerror(errno));
        return 1;
    }

    char line[MAX_DIAL_LEN + 2];
    int llen = snprintf(line, sizeof line, "%s\n", number);
    size_t off = 0;
    while (off < (size_t)llen) {
        ssize_t w = write(fd, line + off, (size_t)llen - off);
        if (w < 0) {
            if (errno == EINTR) continue;
            fprintf(stderr, "vine_host_bridge: write failed: %s\n", strerror(errno));
            close(fd);
            unlink(tmp_path);
            return 1;
        }
        off += (size_t)w;
    }

    if (fsync(fd) != 0) {
        fprintf(stderr, "vine_host_bridge: fsync failed: %s\n", strerror(errno));
        close(fd);
        unlink(tmp_path);
        return 1;
    }
    if (close(fd) != 0) {
        fprintf(stderr, "vine_host_bridge: close failed: %s\n", strerror(errno));
        unlink(tmp_path);
        return 1;
    }
    if (rename(tmp_path, dst_path) != 0) {
        fprintf(stderr, "vine_host_bridge: rename %s -> %s failed: %s\n",
                tmp_path, dst_path, strerror(errno));
        unlink(tmp_path);
        return 1;
    }
    return 0;
}

/* -------------------------------------------------------------------------
 * Local Unix socket IPC for unprivileged guest dial/IMEI bridge
 * (init socket "vine_dial" -> ANDROID_SOCKET_vine_dial, or VINE_DIAL_SOCKET)
 * ------------------------------------------------------------------------- */

#define DEFAULT_DIAL_SOCKET "/dev/socket/vine_dial"

static const char *get_dial_socket_path(void)
{
    const char *env = getenv("VINE_DIAL_SOCKET");
    return (env && *env) ? env : DEFAULT_DIAL_SOCKET;
}

static int open_dial_ipc_socket(void)
{
    const char *init_fd_str = getenv("ANDROID_SOCKET_vine_dial");
    if (init_fd_str && *init_fd_str) {
        char *end = NULL;
        long fd = strtol(init_fd_str, &end, 10);
        if (end && *end == '\0' && fd >= 0 && fd <= 1024) {
            /* init creates and binds the socket; listening is up to us. Without
             * it every poll() returns POLLHUP at once and no client connects. */
            if (listen((int)fd, 8) != 0) {
                fprintf(stderr, "vine_host_bridge: listen(vine_dial): %s\n", strerror(errno));
                return -1;
            }
            return (int)fd;
        }
    }

    const char *path = getenv("VINE_DIAL_SOCKET");
    if (!path || !*path) return -1;

    struct sockaddr_un addr;
    if (strlen(path) >= sizeof(addr.sun_path)) {
        fprintf(stderr, "vine_host_bridge: VINE_DIAL_SOCKET path too long\n");
        return -1;
    }

    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;

    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", path);
    unlink(path);

    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0 ||
        listen(fd, 8) != 0) {
        fprintf(stderr, "vine_host_bridge: bind/listen %s failed: %s\n",
                path, strerror(errno));
        close(fd);
        unlink(path);
        return -1;
    }
    return fd;
}

static void write_all_fd(int fd, const char *s, size_t n)
{
    size_t off = 0;
    while (off < n) {
        ssize_t w = write(fd, s + off, n - off);
        if (w < 0) {
            if (errno == EINTR) continue;
            return;
        }
        off += (size_t)w;
    }
}

static void handle_dial_ipc_client(int cfd, const char *state_dir)
{
    struct timeval tv = {2, 0};
    (void)setsockopt(cfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    (void)setsockopt(cfd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    char buf[128];
    size_t len = 0;
    while (len + 1 < sizeof(buf)) {
        ssize_t r = read(cfd, buf + len, sizeof(buf) - 1 - len);
        if (r < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (r == 0) break;
        len += (size_t)r;
        if (memchr(buf, '\n', len) != NULL) break;
    }
    buf[len] = '\0';
    while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r' ||
                       buf[len - 1] == ' ' || buf[len - 1] == '\t')) {
        buf[--len] = '\0';
    }

    if (strcmp(buf, "PING") == 0) {
        write_all_fd(cfd, "PONG\n", 5);
    } else if (strcmp(buf, "GET_IMEI") == 0) {
        char imei[16];
        char resp[24];
        derive_imei_from_guest_props(imei);
        int n = snprintf(resp, sizeof(resp), "%s\n", imei);
        if (n > 0) write_all_fd(cfd, resp, (size_t)n);
    } else if (strncmp(buf, "DIAL ", 5) == 0) {
        int rc = write_dial_request(state_dir, buf + 5);
        if (rc == 0) {
            write_all_fd(cfd, "OK\n", 3);
        } else if (rc == 2) {
            write_all_fd(cfd, "ERR invalid number\n", 19);
        } else {
            write_all_fd(cfd, "ERR write failed\n", 17);
        }
    } else {
        write_all_fd(cfd, "ERR unknown command\n", 20);
    }
}

static int dial_ipc_client(const char *sock_path, const char *raw_number)
{
    struct sockaddr_un addr;
    if (!sock_path || strlen(sock_path) >= sizeof(addr.sun_path)) {
        fprintf(stderr, "vine_host_bridge: dial socket path too long\n");
        return 1;
    }
    char req[MAX_DIAL_LEN + 16];
    int rlen = snprintf(req, sizeof(req), "DIAL %s\n", raw_number);
    if (rlen < 0 || (size_t)rlen >= sizeof(req)) {
        fprintf(stderr, "vine_host_bridge: dial number too long\n");
        return 2;
    }
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return 1;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", sock_path);
    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        fprintf(stderr, "vine_host_bridge: connect %s failed: %s\n",
                sock_path, strerror(errno));
        close(fd);
        return 1;
    }
    write_all_fd(fd, req, (size_t)rlen);
    char resp[128];
    ssize_t n = read(fd, resp, sizeof(resp) - 1);
    close(fd);
    if (n <= 0) return 1;
    resp[n] = '\0';
    fputs(resp, stdout);
    return strncmp(resp, "OK", 2) == 0 ? 0 : 1;
}

static uint64_t monotonic_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)(ts.tv_nsec / 1000000L);
}

/* -------------------------------------------------------------------------
 * Sensors state mirror (host sensors.json -> vine.sensors.* + dump)
 * ------------------------------------------------------------------------- */

struct vine_sensor_sample {
    const char *key;
    int present;
    int num_values;
    double values[3];
    int accuracy;
    int64_t timestamp_ns;
    char name[96];
};

static const char *find_object_for_key(const char *j, const char *key)
{
    if (!j || !key) return NULL;
    char pat[96];
    snprintf(pat, sizeof pat, "\"%s\"", key);
    const char *p = strstr(j, pat);
    if (!p) return NULL;
    p += strlen(pat);
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') ++p;
    if (*p != ':') return NULL;
    ++p;
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') ++p;
    return (*p == '{') ? p : NULL;
}

static size_t object_span_len(const char *obj)
{
    if (!obj || *obj != '{') return 0;
    int depth = 0;
    int in_str = 0;
    for (size_t i = 0; obj[i]; ++i) {
        char c = obj[i];
        if (in_str) {
            if (c == '\\' && obj[i + 1]) { ++i; continue; }
            if (c == '"') in_str = 0;
            continue;
        }
        if (c == '"') { in_str = 1; continue; }
        if (c == '{') ++depth;
        else if (c == '}') {
            --depth;
            if (depth == 0) return i + 1;
        }
    }
    return 0;
}

static int parse_json_double_array(const char *obj, const char *key, double *out, int max_out)
{
    if (!obj || !key || !out || max_out <= 0) return 0;
    char pat[96];
    snprintf(pat, sizeof pat, "\"%s\"", key);
    const char *p = strstr(obj, pat);
    if (!p) return 0;
    p += strlen(pat);
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') ++p;
    if (*p != ':') return 0;
    ++p;
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') ++p;
    if (*p != '[') return 0;
    ++p;
    int count = 0;
    while (*p && count < max_out) {
        while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r' || *p == ',') ++p;
        if (*p == ']') break;
        char *end = NULL;
        double v = strtod(p, &end);
        if (end == p) break;
        out[count++] = isfinite(v) ? v : 0.0;
        p = end;
    }
    return count;
}

static int parse_sensors_json(const char *j, int *out_available,
                              struct vine_sensor_sample *samples, int max_samples)
{
    static const char *const kSensorKeys[5] = {
        "accelerometer", "gyroscope", "magnetic_field", "light", "proximity"
    };
    if (out_available) {
        char v[32];
        *out_available = (json_field(j, "available", v, sizeof v) && strcmp(v, "true") == 0) ? 1 : 0;
    }
    const int n = max_samples < 5 ? max_samples : 5;
    int present_count = 0;
    const char *sensors_obj = find_object_for_key(j, "sensors");
    size_t sensors_len = object_span_len(sensors_obj);
    char *sensors_copy = NULL;
    if (sensors_obj && sensors_len > 0) {
        sensors_copy = (char *)malloc(sensors_len + 1);
        if (sensors_copy) {
            memcpy(sensors_copy, sensors_obj, sensors_len);
            sensors_copy[sensors_len] = '\0';
        }
    }
    for (int i = 0; i < n; ++i) {
        memset(&samples[i], 0, sizeof samples[i]);
        samples[i].key = kSensorKeys[i];
        if (!sensors_copy) continue;
        const char *entry = find_object_for_key(sensors_copy, kSensorKeys[i]);
        size_t entry_len = object_span_len(entry);
        if (!entry || entry_len == 0) continue;
        char *entry_copy = (char *)malloc(entry_len + 1);
        if (!entry_copy) continue;
        memcpy(entry_copy, entry, entry_len);
        entry_copy[entry_len] = '\0';

        char v[96];
        if (json_field(entry_copy, "present", v, sizeof v) && strcmp(v, "true") == 0) {
            samples[i].present = 1;
            ++present_count;
        }
        if (json_field(entry_copy, "name", v, sizeof v)) {
            snprintf(samples[i].name, sizeof samples[i].name, "%s", v);
        }
        samples[i].num_values = parse_json_double_array(entry_copy, "values", samples[i].values, 3);
        if (json_field(entry_copy, "accuracy", v, sizeof v)) {
            samples[i].accuracy = (int)strtol(v, NULL, 10);
        }
        if (json_field(entry_copy, "timestamp_ns", v, sizeof v)) {
            samples[i].timestamp_ns = (int64_t)strtoll(v, NULL, 10);
        }
        free(entry_copy);
    }
    free(sensors_copy);
    return present_count;
}

static void apply_sensors(const char *j, int print_only)
{
    int available = 0;
    struct vine_sensor_sample samples[5];
    int present_count = parse_sensors_json(j, &available, samples, 5);
    char count_buf[16];
    snprintf(count_buf, sizeof count_buf, "%d", present_count);
    const char *avail_str = available ? "1" : "0";
    if (print_only) {
        printf("vine.sensors.available=%s\n", avail_str);
        printf("vine.sensors.count=%s\n", count_buf);
    } else {
        set_prop("vine.sensors.available", avail_str);
        set_prop("vine.sensors.count", count_buf);
    }
}

static void print_sensors(const char *j)
{
    int available = 0;
    struct vine_sensor_sample samples[5];
    int present_count = parse_sensors_json(j, &available, samples, 5);
    printf("available=%d present_count=%d\n", available, present_count);
    for (int i = 0; i < 5; ++i) {
        printf("sensor=%s present=%d accuracy=%d timestamp_ns=%lld values=",
               samples[i].key, samples[i].present, samples[i].accuracy,
               (long long)samples[i].timestamp_ns);
        for (int k = 0; k < samples[i].num_values; ++k) {
            printf("%s%.6g", k ? "," : "", samples[i].values[k]);
        }
        if (samples[i].name[0]) printf(" name=%s", samples[i].name);
        printf("\n");
    }
}

/* -------------------------------------------------------------------------
 * Location state mirror & optional mock-provider injection (location.json)
 * ------------------------------------------------------------------------- */

#define LOCATION_KEEPALIVE_MS 15000ULL
#define LOCATION_POLL_MS 500ULL
#define LOCATION_DEFAULT_ACCURACY_M 5.0

struct vine_location_fix {
    int enabled;
    int permission_granted;
    int has_fix;
    char provider[32];
    char reason[32];
    double latitude;
    double longitude;
    double altitude;
    double accuracy;
    double bearing;
    double speed;
    int has_altitude;
    int has_accuracy;
    int has_bearing;
    int has_speed;
    int64_t time_ms;
};

struct vine_location_inject_state {
    char start_count[92]; /* sys.system_server.start_count the flags below belong to */
    int appops_attempted;
    int gps_ready;
    int fused_ready;
    /* 0 = unknown (probe once), 1 = supported, -1 = unsupported (skip ext flags) */
    int ext_fields_support;
};

static int parse_location_json(const char *j, struct vine_location_fix *loc)
{
    memset(loc, 0, sizeof *loc);
    char v[96];
    if (json_field(j, "enabled", v, sizeof v))
        loc->enabled = (strcmp(v, "true") == 0);
    if (json_field(j, "permission_granted", v, sizeof v))
        loc->permission_granted = (strcmp(v, "true") == 0);
    if (json_field(j, "has_fix", v, sizeof v))
        loc->has_fix = (strcmp(v, "true") == 0);
    if (json_field(j, "provider", v, sizeof v))
        snprintf(loc->provider, sizeof loc->provider, "%s", v);
    if (json_field(j, "reason", v, sizeof v))
        snprintf(loc->reason, sizeof loc->reason, "%s", v);
    if (loc->has_fix) {
        if (json_field(j, "latitude", v, sizeof v)) loc->latitude = strtod(v, NULL);
        if (json_field(j, "longitude", v, sizeof v)) loc->longitude = strtod(v, NULL);
        if (json_field(j, "altitude", v, sizeof v)) {
            loc->altitude = strtod(v, NULL);
            loc->has_altitude = isfinite(loc->altitude);
        }
        if (json_field(j, "accuracy", v, sizeof v)) {
            loc->accuracy = strtod(v, NULL);
            loc->has_accuracy = isfinite(loc->accuracy) && loc->accuracy > 0.0;
        }
        if (json_field(j, "bearing", v, sizeof v)) {
            loc->bearing = strtod(v, NULL);
            loc->has_bearing = isfinite(loc->bearing);
        }
        if (json_field(j, "speed", v, sizeof v)) {
            loc->speed = strtod(v, NULL);
            loc->has_speed = isfinite(loc->speed);
        }
        if (json_field(j, "time_ms", v, sizeof v)) loc->time_ms = (int64_t)strtoll(v, NULL, 10);
        if (!isfinite(loc->latitude) || !isfinite(loc->longitude) ||
            loc->latitude < -90.0 || loc->latitude > 90.0 ||
            loc->longitude < -180.0 || loc->longitude > 180.0) {
            loc->has_fix = 0;
        }
    }
    return loc->has_fix;
}

static int location_fix_equal(const struct vine_location_fix *a, const struct vine_location_fix *b)
{
    if (!a || !b) return 0;
    if (a->has_fix != b->has_fix) return 0;
    if (a->time_ms != b->time_ms) return 0;
    if (a->latitude != b->latitude || a->longitude != b->longitude) return 0;
    if (a->has_altitude != b->has_altitude || (a->has_altitude && a->altitude != b->altitude)) return 0;
    if (a->has_accuracy != b->has_accuracy || (a->has_accuracy && a->accuracy != b->accuracy)) return 0;
    if (a->has_bearing != b->has_bearing || (a->has_bearing && a->bearing != b->bearing)) return 0;
    if (a->has_speed != b->has_speed || (a->has_speed && a->speed != b->speed)) return 0;
    return 1;
}

static void apply_location(const char *j, int print_only, struct vine_location_fix *out_loc)
{
    struct vine_location_fix loc;
    parse_location_json(j, &loc);
    if (out_loc) *out_loc = loc;

    const char *fix_str = loc.has_fix ? "1" : "0";
    if (print_only) printf("vine.location.has_fix=%s\n", fix_str);
    else set_prop("vine.location.has_fix", fix_str);

    if (loc.provider[0]) {
        if (print_only) printf("vine.location.provider=%s\n", loc.provider);
        else set_prop("vine.location.provider", loc.provider);
    }
    if (!loc.has_fix) return;

    char lat[32], lon[32], alt[32], acc[32], brg[32], spd[32], tms[32];
    snprintf(lat, sizeof lat, "%.7f", loc.latitude);
    snprintf(lon, sizeof lon, "%.7f", loc.longitude);
    snprintf(alt, sizeof alt, "%.2f", loc.has_altitude ? loc.altitude : 0.0);
    snprintf(acc, sizeof acc, "%.2f", loc.has_accuracy ? loc.accuracy : 0.0);
    snprintf(brg, sizeof brg, "%.2f", loc.has_bearing ? loc.bearing : 0.0);
    snprintf(spd, sizeof spd, "%.2f", loc.has_speed ? loc.speed : 0.0);
    snprintf(tms, sizeof tms, "%lld", (long long)loc.time_ms);

    if (print_only) {
        printf("vine.location.lat=%s\n", lat);
        printf("vine.location.lon=%s\n", lon);
        printf("vine.location.alt=%s\n", alt);
        printf("vine.location.acc=%s\n", acc);
        printf("vine.location.bearing=%s\n", brg);
        printf("vine.location.speed=%s\n", spd);
        printf("vine.location.time_ms=%s\n", tms);
    } else {
        set_prop("vine.location.lat", lat);
        set_prop("vine.location.lon", lon);
        set_prop("vine.location.alt", alt);
        set_prop("vine.location.acc", acc);
        set_prop("vine.location.bearing", brg);
        set_prop("vine.location.speed", spd);
        set_prop("vine.location.time_ms", tms);
    }
}

static void print_location(const char *j)
{
    struct vine_location_fix loc;
    parse_location_json(j, &loc);
    printf("enabled=%d permission_granted=%d has_fix=%d provider=%s",
           loc.enabled, loc.permission_granted, loc.has_fix, loc.provider);
    if (loc.reason[0]) printf(" reason=%s", loc.reason);
    if (loc.has_fix) {
        printf(" lat=%.7f lon=%.7f alt=%.2f acc=%.2f bearing=%.2f speed=%.2f time_ms=%lld",
               loc.latitude, loc.longitude, loc.altitude, loc.accuracy,
               loc.bearing, loc.speed, (long long)loc.time_ms);
    }
    printf("\n");
}

/* Executes argv via fork/execvp (no shell). On non-zero exit, logs a concise
 * diagnostic line with exit status and captured stderr snippet when log_err!=0. */
static int run_exec_cmd(char *const argv[], int log_err)
{
    int err_pipe[2] = {-1, -1};
    if (log_err && pipe(err_pipe) != 0) {
        err_pipe[0] = err_pipe[1] = -1;
    }

    pid_t pid = fork();
    if (pid < 0) {
        if (err_pipe[0] >= 0) close(err_pipe[0]);
        if (err_pipe[1] >= 0) close(err_pipe[1]);
        return -1;
    }
    if (pid == 0) {
        int devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0) {
            dup2(devnull, STDOUT_FILENO);
            if (err_pipe[1] < 0) dup2(devnull, STDERR_FILENO);
            close(devnull);
        }
        if (err_pipe[0] >= 0) close(err_pipe[0]);
        if (err_pipe[1] >= 0) {
            dup2(err_pipe[1], STDERR_FILENO);
            close(err_pipe[1]);
        }
        execvp(argv[0], argv);
        _exit(127);
    }

    char err_buf[256];
    size_t err_len = 0;
    err_buf[0] = '\0';
    if (err_pipe[1] >= 0) close(err_pipe[1]);
    if (err_pipe[0] >= 0) {
        while (err_len + 1 < sizeof err_buf) {
            ssize_t r = read(err_pipe[0], err_buf + err_len, sizeof err_buf - 1 - err_len);
            if (r > 0) err_len += (size_t)r;
            else if (r < 0 && errno == EINTR) continue;
            else break;
        }
        close(err_pipe[0]);
        err_buf[err_len] = '\0';
        for (size_t i = 0; i < err_len; ++i) {
            if (err_buf[i] == '\n' || err_buf[i] == '\r') err_buf[i] = ' ';
        }
    }

    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) return -1;
    }
    int rc = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    if (rc != 0 && log_err) {
        fprintf(stderr, "vine_host_bridge: cmd failed (rc=%d):", rc);
        for (int i = 0; argv[i]; ++i) fprintf(stderr, " %s", argv[i]);
        if (err_buf[0]) fprintf(stderr, " | stderr: %s", err_buf);
        fprintf(stderr, "\n");
    }
    return rc;
}

static size_t build_location_add_provider_argv(const char *provider, char **argv, size_t cap)
{
    if (!provider || cap < 12) return 0;
    size_t n = 0;
    argv[n++] = (char *)"/system/bin/cmd";
    argv[n++] = (char *)"location";
    argv[n++] = (char *)"providers";
    argv[n++] = (char *)"add-test-provider";
    argv[n++] = (char *)provider;
    argv[n++] = (char *)"--supportsAltitude";
    argv[n++] = (char *)"--supportsSpeed";
    argv[n++] = (char *)"--supportsBearing";
    argv[n++] = (char *)"--powerRequirement";
    argv[n++] = (char *)"1";
    argv[n++] = (char *)"--accuracy";
    argv[n++] = (char *)"1";
    argv[n] = NULL;
    return n;
}

static size_t build_location_enable_provider_argv(const char *provider, char **argv, size_t cap)
{
    if (!provider || cap < 8) return 0;
    size_t n = 0;
    argv[n++] = (char *)"/system/bin/cmd";
    argv[n++] = (char *)"location";
    argv[n++] = (char *)"providers";
    argv[n++] = (char *)"set-test-provider-enabled";
    argv[n++] = (char *)provider;
    argv[n++] = (char *)"true";
    argv[n] = NULL;
    return n;
}

struct vine_location_fmt_bufs {
    char coords[64];
    char acc[32];
    char alt[32];
    char brg[32];
    char spd[32];
};

static size_t build_location_set_argv(const struct vine_location_fix *loc,
                                      const char *provider,
                                      int include_ext,
                                      struct vine_location_fmt_bufs *bufs,
                                      char **argv,
                                      size_t cap)
{
    if (!loc || !loc->has_fix || !provider || !bufs || cap < 16) return 0;
    double acc_val = loc->has_accuracy ? loc->accuracy : LOCATION_DEFAULT_ACCURACY_M;
    snprintf(bufs->coords, sizeof bufs->coords, "%.7f,%.7f", loc->latitude, loc->longitude);
    snprintf(bufs->acc, sizeof bufs->acc, "%.2f", acc_val);

    size_t n = 0;
    argv[n++] = (char *)"/system/bin/cmd";
    argv[n++] = (char *)"location";
    argv[n++] = (char *)"providers";
    argv[n++] = (char *)"set-test-provider-location";
    argv[n++] = (char *)provider;
    argv[n++] = (char *)"--location";
    argv[n++] = bufs->coords;
    argv[n++] = (char *)"--accuracy";
    argv[n++] = bufs->acc;
    if (include_ext) {
        if (loc->has_altitude) {
            snprintf(bufs->alt, sizeof bufs->alt, "%.2f", loc->altitude);
            argv[n++] = (char *)"--altitude";
            argv[n++] = bufs->alt;
        }
        if (loc->has_bearing) {
            snprintf(bufs->brg, sizeof bufs->brg, "%.2f", loc->bearing);
            argv[n++] = (char *)"--bearing";
            argv[n++] = bufs->brg;
        }
        if (loc->has_speed) {
            snprintf(bufs->spd, sizeof bufs->spd, "%.2f", loc->speed);
            argv[n++] = (char *)"--speed";
            argv[n++] = bufs->spd;
        }
    }
    argv[n] = NULL;
    return n;
}

static void print_argv_line(char *const argv[])
{
    for (int i = 0; argv[i]; ++i) {
        if (i > 0) putchar(' ');
        fputs(argv[i], stdout);
    }
    putchar('\n');
}

static void print_location_cmds(const struct vine_location_fix *loc)
{
    char *appop_uid_argv[] = {
        (char *)"/system/bin/cmd", (char *)"appops", (char *)"set",
        (char *)"--uid", (char *)"0", (char *)"android:mock_location", (char *)"allow", NULL
    };
    char *loc_en_argv[] = {
        (char *)"/system/bin/cmd", (char *)"location",
        (char *)"set-location-enabled", (char *)"true", NULL
    };
    char *mode_argv[] = {
        (char *)"/system/bin/settings", (char *)"put",
        (char *)"secure", (char *)"location_mode", (char *)"3", NULL
    };
    print_argv_line(appop_uid_argv);
    print_argv_line(loc_en_argv);
    print_argv_line(mode_argv);

    const char *providers[] = {"gps", "fused"};
    for (size_t i = 0; i < 2; ++i) {
        char *add_argv[16];
        char *en_argv[16];
        if (build_location_add_provider_argv(providers[i], add_argv, 16) > 0)
            print_argv_line(add_argv);
        if (build_location_enable_provider_argv(providers[i], en_argv, 16) > 0)
            print_argv_line(en_argv);
    }
    if (loc && loc->has_fix) {
        struct vine_location_fmt_bufs bufs;
        char *set_argv[20];
        if (build_location_set_argv(loc, "gps", 1, &bufs, set_argv, 20) > 0)
            print_argv_line(set_argv);
        if (build_location_set_argv(loc, "gps", 0, &bufs, set_argv, 20) > 0)
            print_argv_line(set_argv);
        if (build_location_set_argv(loc, "fused", 0, &bufs, set_argv, 20) > 0)
            print_argv_line(set_argv);
    }
}

static void ensure_mock_location_prereqs(struct vine_location_inject_state *st)
{
    /* Grant android:mock_location to UID 0 (root) so LocationManagerService
     * allows addTestProvider/setTestProviderLocation from this service. */
    char *appop_uid_argv[] = {
        (char *)"/system/bin/cmd", (char *)"appops", (char *)"set",
        (char *)"--uid", (char *)"0", (char *)"android:mock_location", (char *)"allow", NULL
    };
    if (run_exec_cmd(appop_uid_argv, !st->appops_attempted) != 0) {
        char *appop_root_argv[] = {
            (char *)"/system/bin/cmd", (char *)"appops", (char *)"set",
            (char *)"root", (char *)"android:mock_location", (char *)"allow", NULL
        };
        (void)run_exec_cmd(appop_root_argv, !st->appops_attempted);
    }
    /* Ensure master location toggle is enabled and mode is High Accuracy (3). */
    char *loc_en_argv[] = {
        (char *)"/system/bin/cmd", (char *)"location",
        (char *)"set-location-enabled", (char *)"true", NULL
    };
    (void)run_exec_cmd(loc_en_argv, !st->appops_attempted);
    char *mode_argv[] = {
        (char *)"/system/bin/settings", (char *)"put",
        (char *)"secure", (char *)"location_mode", (char *)"3", NULL
    };
    (void)run_exec_cmd(mode_argv, !st->appops_attempted);
    st->appops_attempted = 1;
}

static int ensure_test_provider(const char *provider, int log_add_err)
{
    char *add_argv[16];
    char *en_argv[16];
    if (build_location_add_provider_argv(provider, add_argv, 16) == 0) return -1;
    /* Ignore add failure because the provider may already exist. */
    (void)run_exec_cmd(add_argv, log_add_err);
    if (build_location_enable_provider_argv(provider, en_argv, 16) == 0) return -1;
    return run_exec_cmd(en_argv, 1);
}

static int inject_one_provider(const struct vine_location_fix *loc,
                               const char *provider,
                               struct vine_location_inject_state *st)
{
    struct vine_location_fmt_bufs bufs;
    char *set_argv[20];
    int has_ext = (loc->has_altitude || loc->has_bearing || loc->has_speed);

    if (has_ext && st->ext_fields_support >= 0) {
        if (build_location_set_argv(loc, provider, 1, &bufs, set_argv, 20) > 0) {
            int rc = run_exec_cmd(set_argv, st->ext_fields_support == 1);
            if (rc == 0) {
                st->ext_fields_support = 1;
                return 0;
            }
            if (st->ext_fields_support == 0) {
                /* Stock AOSP LocationShellCommand does not accept
                 * --altitude/--bearing/--speed; remember and fall back. */
                st->ext_fields_support = -1;
            } else {
                return rc;
            }
        }
    }
    if (build_location_set_argv(loc, provider, 0, &bufs, set_argv, 20) == 0) return -1;
    return run_exec_cmd(set_argv, 1);
}

/* Adding a test provider creates its LocationProviderManager. If that happens
 * before LocationManagerService registers the real one at boot phase 600, its
 * "no manager with this name yet" check throws and takes system_server down.
 * sys.boot_completed alone is not enough: it stays 1 when system_server
 * restarts. User 0 only reaches RUNNING_UNLOCKED after phase 600, and that
 * state starts over with every new system_server. */
static int location_service_ready(void)
{
    char booted[92] = {0};
    __system_property_get("sys.boot_completed", booted);
    if (strcmp(booted, "1") != 0) return 0;

    FILE *f = popen("am get-started-user-state 0 2>/dev/null", "r");
    if (!f) return 0;
    char line[128];
    int unlocked = 0;
    while (fgets(line, sizeof line, f))
        if (strstr(line, "RUNNING_UNLOCKED")) unlocked = 1;
    pclose(f);
    return unlocked;
}

/* Uses `cmd location` mock-provider API via fork/execvp (no shell).
 * Grants mock_location appop to root, enables high-accuracy location mode,
 * registers/enables gps (required) and fused (best-effort), and recovers
 * automatically if system_server restarts and drops the test providers. */
static int inject_location_cmd(const struct vine_location_fix *loc,
                               struct vine_location_inject_state *st)
{
    if (!loc || !loc->has_fix || !st) return 1;

    /* Test providers live in system_server and are gone after it restarts, but
     * setting a location can still exit 0 then. Start over on every restart. */
    char count[92] = {0};
    __system_property_get("sys.system_server.start_count", count);
    if (strcmp(count, st->start_count) != 0) {
        memset(st, 0, sizeof *st);
        memcpy(st->start_count, count, sizeof st->start_count);
    }

    /* The checks spawn processes, so retry missing providers every 2 s at most;
     * a missing fused provider must not hold back gps. */
    static uint64_t last_setup_ms;
    const uint64_t now = monotonic_ms();
    if ((!st->gps_ready || !st->fused_ready) &&
        (!last_setup_ms || now - last_setup_ms >= 2000ULL)) {
        last_setup_ms = now;
        if (location_service_ready()) {
            ensure_mock_location_prereqs(st);
            /* Checked again right before each add: system_server may have
             * restarted while the commands above ran. */
            if (!st->gps_ready && location_service_ready() &&
                ensure_test_provider("gps", 0) == 0)
                st->gps_ready = 1;
            if (!st->fused_ready && location_service_ready() &&
                ensure_test_provider("fused", 0) == 0)
                st->fused_ready = 1;
        }
    }
    if (!st->gps_ready) return 1;

    int gps_rc = inject_one_provider(loc, "gps", st);
    if (gps_rc != 0) {
        /* system_server may have restarted and dropped test providers. */
        st->gps_ready = 0;
        st->fused_ready = 0;
        return gps_rc;
    }
    if (st->fused_ready) {
        if (inject_one_provider(loc, "fused", st) != 0) {
            st->fused_ready = 0;
        }
    }
    return 0;
}

static void print_usage(void)
{
    printf(
        "Usage:\n"
        "  vine_host_bridge                                          run daemon loop\n"
        "  vine_host_bridge --once                                   print props, set nothing\n"
        "  vine_host_bridge --imei                                   print derived guest IMEI\n"
        "  vine_host_bridge --imei-identity <mfr> <br> <mdl> <dev> [serial]\n"
        "  vine_host_bridge --verify-imei <imei>                     exit 0 iff Luhn-valid\n"
        "  vine_host_bridge --dial <number|tel:uri>                  write dial.req atomically\n"
        "  vine_host_bridge --dial-ipc <number|tel:uri>              send DIAL over vine_dial socket\n"
        "  vine_host_bridge --sensors                                print parsed sensors.json state\n"
        "  vine_host_bridge --location                               print parsed location.json state\n"
        "  vine_host_bridge --location-cmds                          print cmd location argv lines\n"
        "  vine_host_bridge --location-inject                        inject location.json via cmd location\n"
    );
}

int main(int argc, char **argv)
{
    const char *state_dir = get_state_dir();

    if (argc > 1) {
        if (strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0) {
            print_usage();
            return 0;
        }
        if (strcmp(argv[1], "--imei") == 0) {
            char imei[16];
            derive_imei_from_guest_props(imei);
            printf("%s\n", imei);
            return 0;
        }
        if (strcmp(argv[1], "--imei-identity") == 0) {
            if (argc < 6) {
                fprintf(stderr, "vine_host_bridge: --imei-identity requires <mfr> <brand> <model> <device> [serial]\n");
                return 2;
            }
            char imei[16];
            derive_guest_imei(argv[2], argv[3], argv[4], argv[5],
                              argc >= 7 ? argv[6] : "", imei);
            printf("%s\n", imei);
            return 0;
        }
        if (strcmp(argv[1], "--verify-imei") == 0) {
            if (argc < 3) return 2;
            return is_valid_imei_luhn(argv[2]) ? 0 : 1;
        }
        if (strcmp(argv[1], "--dial") == 0) {
            if (argc < 3) {
                fprintf(stderr, "vine_host_bridge: --dial requires <number|tel:uri>\n");
                return 2;
            }
            return write_dial_request(state_dir, argv[2]);
        }
        if (strcmp(argv[1], "--dial-ipc") == 0) {
            if (argc < 3) {
                fprintf(stderr, "vine_host_bridge: --dial-ipc requires <number|tel:uri>\n");
                return 2;
            }
            return dial_ipc_client(get_dial_socket_path(), argv[2]);
        }
        if (strcmp(argv[1], "--sensors") == 0) {
            char path[512];
            snprintf(path, sizeof path, "%s/sensors.json", state_dir);
            char *j = read_all(path, NULL);
            if (!j) return 1;
            print_sensors(j);
            free(j);
            return 0;
        }
        if (strcmp(argv[1], "--location") == 0) {
            char path[512];
            snprintf(path, sizeof path, "%s/location.json", state_dir);
            char *j = read_all(path, NULL);
            if (!j) return 1;
            print_location(j);
            free(j);
            return 0;
        }
        if (strcmp(argv[1], "--location-cmds") == 0) {
            char path[512];
            snprintf(path, sizeof path, "%s/location.json", state_dir);
            char *j = read_all(path, NULL);
            if (!j) return 1;
            struct vine_location_fix loc;
            int has_fix = parse_location_json(j, &loc);
            free(j);
            if (!has_fix) return 1;
            print_location_cmds(&loc);
            return 0;
        }
        if (strcmp(argv[1], "--location-inject") == 0) {
            char path[512];
            snprintf(path, sizeof path, "%s/location.json", state_dir);
            char *j = read_all(path, NULL);
            if (!j) return 1;
            struct vine_location_fix loc;
            int has_fix = parse_location_json(j, &loc);
            free(j);
            if (!has_fix) return 1;
            struct vine_location_inject_state st;
            memset(&st, 0, sizeof st);
            return inject_location_cmd(&loc, &st) == 0 ? 0 : 1;
        }
    }

    const int once = argc > 1 && strcmp(argv[1], "--once") == 0;
    const char *inject_env = getenv("VINE_LOCATION_INJECT");
    const int inject_location = (!once && inject_env && strcmp(inject_env, "1") == 0);
    struct vine_location_inject_state loc_inject_state;
    memset(&loc_inject_state, 0, sizeof loc_inject_state);
    struct vine_location_fix last_injected_loc;
    memset(&last_injected_loc, 0, sizeof last_injected_loc);
    int have_injected_loc = 0;
    uint64_t last_injected_mono_ms = 0;
    const uint64_t loop_interval_ms = inject_location ? LOCATION_POLL_MS : 1000ULL;
    int dial_sock = -1;
    if (!once) {
        signal(SIGPIPE, SIG_IGN);
        dial_sock = open_dial_ipc_socket();
    }

    char telephony_path[512];
    char sensors_path[512];
    char location_path[512];
    snprintf(telephony_path, sizeof telephony_path, "%s/telephony.json", state_dir);
    snprintf(sensors_path, sizeof sensors_path, "%s/sensors.json", state_dir);
    snprintf(location_path, sizeof location_path, "%s/location.json", state_dir);

    for (;;) {
        apply_guest_imei(once);
        char *j = read_all(telephony_path, NULL);
        if (j) {
            apply_telephony(j, once);
            free(j);
        }
        char *sj = read_all(sensors_path, NULL);
        if (sj) {
            apply_sensors(sj, once);
            free(sj);
        }
        char *lj = read_all(location_path, NULL);
        if (lj) {
            struct vine_location_fix loc;
            apply_location(lj, once, &loc);
            if (inject_location && loc.has_fix) {
                uint64_t now_mono = monotonic_ms();
                int changed = !have_injected_loc || !location_fix_equal(&loc, &last_injected_loc);
                int due_keepalive = (now_mono - last_injected_mono_ms) >= LOCATION_KEEPALIVE_MS;
                if (changed || due_keepalive) {
                    if (inject_location_cmd(&loc, &loc_inject_state) == 0) {
                        last_injected_loc = loc;
                        have_injected_loc = 1;
                        last_injected_mono_ms = now_mono;
                    }
                }
            }
            free(lj);
        }
        if (once) break;
        if (dial_sock < 0) {
            struct timespec ts = {
                (time_t)(loop_interval_ms / 1000ULL),
                (long)((loop_interval_ms % 1000ULL) * 1000000ULL)
            };
            nanosleep(&ts, NULL);
        } else {
            uint64_t deadline = monotonic_ms() + loop_interval_ms;
            for (;;) {
                uint64_t now = monotonic_ms();
                if (now >= deadline) break;
                int timeout_ms = (int)(deadline - now);
                struct pollfd pfd;
                pfd.fd = dial_sock;
                pfd.events = POLLIN;
                pfd.revents = 0;
                int pr = poll(&pfd, 1, timeout_ms);
                if (pr > 0 && (pfd.revents & POLLIN)) {
                    int cfd = accept(dial_sock, NULL, NULL);
                    if (cfd >= 0) {
                        handle_dial_ipc_client(cfd, state_dir);
                        close(cfd);
                    }
                } else if (pr > 0) {
                    /* POLLHUP/POLLERR/POLLNVAL never clears: polling again would spin. */
                    fprintf(stderr, "vine_host_bridge: vine_dial socket lost (revents=0x%x)\n",
                            (unsigned)pfd.revents);
                    close(dial_sock);
                    dial_sock = -1;
                    break;
                } else if (pr < 0 && errno != EINTR) {
                    struct timespec ts = {1, 0};
                    nanosleep(&ts, NULL);
                    break;
                }
            }
        }
    }
    return 0;
}
