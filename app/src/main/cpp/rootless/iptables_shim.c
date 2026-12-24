/* iptables_shim: guest-side stand-in for iptables / ip6tables and friends.
 *
 * Under tawcroot the guest runs with fake capabilities and no real
 * netfilter, so every real iptables command fails. netd refuses to start
 * when its iptables initialization fails ("Failed to initialize iptables
 * rules"). The guest's /system/bin/iptables is a multi-call binary; netd
 * runs /system/bin/iptables-restore and /system/bin/ip6tables-restore as
 * persistent children:
 *
 *   iptables-restore --noflush -w -v
 *
 * For every command it writes the restore script followed by "#PING\n" on
 * stdin and waits for the ping comment to be echoed on stdout (-v makes
 * iptables-restore echo '#' comment lines). Output before the ping is the
 * command's response: netd parses it for "-S <chain>" (child-chain discovery,
 * costly-chain cleanup) and "-nvx -L <chain>" (tethering counters). This
 * shim speaks that protocol, produces minimal valid listings for those
 * queries, and silently succeeds for everything else.
 *
 * argv[0] basename selects the personality:
 *   *restore  persistent script reader; echoes comments with -v (and always
 *             echoes #PING so netd gets its ack), answers -S/-L queries
 *   *save     empty stdout, exit 0
 *   *tables   one-shot CLI; -L/-S print a minimal listing, else exit 0
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const kFilterChains[] = {"INPUT", "FORWARD", "OUTPUT", NULL};
static const char *const kNatChains[] = {"PREROUTING", "INPUT", "OUTPUT", "POSTROUTING", NULL};
static const char *const kMangleChains[] = {"PREROUTING", "INPUT", "FORWARD", "OUTPUT", "POSTROUTING", NULL};
static const char *const kRawChains[] = {"PREROUTING", "OUTPUT", NULL};
static const char *const kSecurityChains[] = {"INPUT", "FORWARD", "OUTPUT", NULL};

static const char *const *builtin_chains(const char *table) {
    if (strcmp(table, "nat") == 0) return kNatChains;
    if (strcmp(table, "mangle") == 0) return kMangleChains;
    if (strcmp(table, "raw") == 0) return kRawChains;
    if (strcmp(table, "security") == 0) return kSecurityChains;
    return kFilterChains;
}

static int is_builtin_chain(const char *table, const char *chain) {
    for (const char *const *c = builtin_chains(table); *c; ++c) {
        if (strcmp(*c, chain) == 0) return 1;
    }
    return 0;
}

static void print_list_chain(const char *table, const char *chain) {
    if (is_builtin_chain(table, chain)) {
        printf("Chain %s (policy ACCEPT 0 packets, 0 bytes)\n", chain);
    } else {
        printf("Chain %s (0 references)\n", chain);
    }
    printf("    pkts      bytes target     prot opt in     out     source               destination\n");
}

static void print_list_table(const char *table) {
    for (const char *const *c = builtin_chains(table); *c; ++c) {
        print_list_chain(table, *c);
    }
}

static void print_save_chain(const char *table, const char *chain) {
    if (is_builtin_chain(table, chain)) {
        printf("-P %s ACCEPT\n", chain);
    } else {
        printf("-N %s\n", chain);
    }
}

static void print_save_table(const char *table) {
    for (const char *const *c = builtin_chains(table); *c; ++c) {
        printf("-P %s ACCEPT\n", *c);
    }
}

/* Parses iptables-style command options from a mutable line. Only -L/--list
 * and -S/--list-rules produce output; every other invocation is a no-op. */
static void handle_command_line(char *line, const char *default_table) {
    char table[32];
    char chain[128] = {0};
    int have_chain = 0;
    int list = 0, save = 0;

    snprintf(table, sizeof(table), "%s", default_table && default_table[0] ? default_table : "filter");

    char *savep = NULL;
    for (char *tok = strtok_r(line, " \t\r\n", &savep); tok;
         tok = strtok_r(NULL, " \t\r\n", &savep)) {
        if (strcmp(tok, "-S") == 0 || strcmp(tok, "--list-rules") == 0) {
            save = 1;
            continue;
        }
        if (strcmp(tok, "-L") == 0 || strcmp(tok, "--list") == 0) {
            list = 1;
            continue;
        }
        if (strcmp(tok, "-t") == 0 || strcmp(tok, "--table") == 0) {
            char *val = strtok_r(NULL, " \t\r\n", &savep);
            if (val) snprintf(table, sizeof(table), "%s", val);
            continue;
        }
        if (strncmp(tok, "--table=", 8) == 0) {
            snprintf(table, sizeof(table), "%s", tok + 8);
            continue;
        }
        if (tok[0] == '-' && tok[1] != '-') {
            for (const char *p = tok + 1; *p; ++p) {
                if (*p == 'S') {
                    save = 1;
                } else if (*p == 'L') {
                    list = 1;
                } else if (*p == 't') {
                    if (p[1]) {
                        snprintf(table, sizeof(table), "%s", p + 1);
                    } else {
                        char *val = strtok_r(NULL, " \t\r\n", &savep);
                        if (val) snprintf(table, sizeof(table), "%s", val);
                    }
                    break;
                }
            }
            continue;
        }
        if (tok[0] == '-') continue;
        if ((list || save) && !have_chain) {
            snprintf(chain, sizeof(chain), "%s", tok);
            have_chain = 1;
        }
    }

    if (save) {
        if (have_chain) print_save_chain(table, chain);
        else print_save_table(table);
        fflush(stdout);
    } else if (list) {
        if (have_chain) print_list_chain(table, chain);
        else print_list_table(table);
        fflush(stdout);
    }
}

/* argv[0] basename matches one of the multi-call personalities */
static int run_restore(int verbose) {
    char *line = NULL;
    size_t cap = 0;
    ssize_t n;
    char table[32] = "filter";

    while ((n = getline(&line, &cap, stdin)) != -1) {
        if (n == 0) continue;
        if (line[0] == '\n' || line[0] == '\r') continue;
        if (line[0] == '#') {
            /* With -v iptables-restore echoes comment lines, which is how
             * netd receives its #PING ack. Always echo #PING even if -v was
             * somehow omitted, so the controller never times out. */
            if (verbose || (n >= 5 && memcmp(line, "#PING", 5) == 0)) {
                fwrite(line, 1, (size_t)n, stdout);
                fflush(stdout);
            }
            continue;
        }
        if (line[0] == '*') {
            char *savep = NULL;
            char *t = strtok_r(line + 1, " \t\r\n", &savep);
            if (t) snprintf(table, sizeof(table), "%s", t);
            continue;
        }
        if (line[0] == ':') continue; /* chain definition / flush */
        handle_command_line(line, table);
    }
    free(line);
    return 0;
}

static int has_verbose_flag(int argc, char **argv) {
    for (int i = 1; i < argc; ++i) {
        const char *p = argv[i];
        while (*p) {
            while (*p == ' ' || *p == '\t' || *p == '\n') ++p;
            const char *start = p;
            while (*p && *p != ' ' && *p != '\t' && *p != '\n') ++p;
            size_t len = (size_t)(p - start);
            if (len == 0) continue;
            if (len == 9 && strncmp(start, "--verbose", 9) == 0) return 1;
            if (len >= 2 && start[0] == '-' && start[1] != '-') {
                for (size_t k = 1; k < len; ++k) {
                    if (start[k] == 'v') return 1;
                }
            }
        }
    }
    return 0;
}

/* -L/-S may be passed as separate argv entries or as one space-joined
 * string; normalising to a single line handles both. */
static int run_cli(int argc, char **argv) {
    size_t len = 0;
    for (int i = 1; i < argc; ++i) len += strlen(argv[i]) + 1;
    char *joined = (char *)malloc(len + 1);
    if (!joined) return 0;
    joined[0] = '\0';
    for (int i = 1; i < argc; ++i) {
        if (i > 1) strcat(joined, " ");
        strcat(joined, argv[i]);
    }
    handle_command_line(joined, "filter");
    free(joined);
    return 0;
}

int main(int argc, char **argv) {
    const char *name = (argc > 0 && argv[0]) ? argv[0] : "";
    const char *slash = strrchr(name, '/');
    const char *base = slash ? slash + 1 : name;

    if (strstr(base, "restore")) return run_restore(has_verbose_flag(argc, argv));
    if (strstr(base, "save")) return 0;
    return run_cli(argc, argv);
}
