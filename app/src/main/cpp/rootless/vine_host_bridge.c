/* vine_host_bridge: guest-side consumer of the host hardware bridge.
 *
 * The host app writes <instance>/rootless/run/<state>.json every second; the
 * instance's run dir is bound to /run/user/1000 inside the guest.  Nothing
 * was reading telephony.json there, so the guest saw no SIM / no carrier.
 * This daemon mirrors that state into the properties TelephonyManager
 * reads directly (gsm.sim.state, gsm.operator.*, gsm.sim.operator.*), giving
 * the guest the host's carrier, SIM state and network.
 *
 *   vine_host_bridge            run as a service (loops until killed)
 *   vine_host_bridge --once     print the properties once, set nothing
 */
#define _GNU_SOURCE
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

extern int __system_property_set(const char *key, const char *value);

#define STATE_DIR "/run/user/1000"
#define TELEPHONY_PATH STATE_DIR "/telephony.json"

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
    if (!j) return 0;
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
    while (*p && *p != ',' && *p != '}' && *p != ' ' && n + 1 < outn) out[n++] = *p++;
    out[n] = 0;
    return 1;
}

static void set_prop(const char *key, const char *value)
{
    static char last_key[24][64];
    static char last_val[24][128];
    static int slots = 0;
    if (!value || !*value) return;
    for (int i = 0; i < slots; ++i)
        if (strcmp(last_key[i], key) == 0) {
            if (strcmp(last_val[i], value) == 0) return;
            snprintf(last_val[i], sizeof last_val[i], "%s", value);
            __system_property_set(key, value);
            return;
        }
    if (slots < 24) {
        snprintf(last_key[slots], sizeof last_key[slots], "%s", key);
        snprintf(last_val[slots], sizeof last_val[slots], "%s", value);
        ++slots;
    }
    __system_property_set(key, value);
}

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

int main(int argc, char **argv)
{
    const int once = argc > 1 && strcmp(argv[1], "--once") == 0;
    for (;;) {
        char *j = read_all(TELEPHONY_PATH, NULL);
        if (j) {
            apply_telephony(j, once);
            free(j);
        }
        if (once) break;
        struct timespec ts = {1, 0};
        nanosleep(&ts, NULL);
    }
    return 0;
}
