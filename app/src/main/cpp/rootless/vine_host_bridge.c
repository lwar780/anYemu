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
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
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
    while (*p && *p != ',' && *p != '}' && *p != ' ' && n + 1 < outn) out[n++] = *p++;
    out[n] = 0;
    return 1;
}

static void set_prop(const char *key, const char *value)
{
    static char last_key[32][64];
    static char last_val[32][128];
    static int slots = 0;
    if (!key || !value || !*value) return;
    for (int i = 0; i < slots; ++i)
        if (strcmp(last_key[i], key) == 0) {
            if (strcmp(last_val[i], value) == 0) return;
            snprintf(last_val[i], sizeof last_val[i], "%s", value);
            __system_property_set(key, value);
            return;
        }
    if (slots < 32) {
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
    }

    const int once = argc > 1 && strcmp(argv[1], "--once") == 0;
    char telephony_path[512];
    snprintf(telephony_path, sizeof telephony_path, "%s/telephony.json", state_dir);

    for (;;) {
        apply_guest_imei(once);
        char *j = read_all(telephony_path, NULL);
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
