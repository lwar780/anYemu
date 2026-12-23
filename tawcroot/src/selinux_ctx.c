/*
 * Guest SELinux file-context emulation for tawcroot.
 *
 * The guest rootfs lives under the Android app's data directory, where the
 * host filesystem labels every inode u:object_r:app_data_file:s0:c... .
 * Android 16+ init tolerates that for some services, but Android 17 init
 * refuses to start services whose executable carries a non-guest label (and
 * ColorOS 17 then blocks forever on wait_for_prop ro.casefolding.adjusted).
 *
 * Instead of leaking the host label, resolve security.selinux from the
 * guest's own file_contexts files. Exact entries are preferred; the common
 * directory/regex forms are handled conservatively. Unmatched paths get a
 * benign top-level guest label. This keeps the whole guest seeing one
 * coherent SELinux view instead of host app-data labels.
 */
#include "selinux_ctx.h"

#include "path.h"
#include "raw_sys.h"
#include "tawc_string.h"
#include "tawc_uapi.h"

#define SELINUX_CONTEXT_MAX 128
#define SELINUX_PATTERN_MAX 256
#define SELINUX_LINE_MAX    256
#define SELINUX_NOINLINE __attribute__((noinline))

static const char *const k_context_files[] = {
    "system/etc/selinux/plat_file_contexts",
    "system_ext/etc/selinux/system_ext_file_contexts",
    "product/etc/selinux/product_file_contexts",
    "vendor/etc/selinux/vendor_file_contexts",
    "odm/etc/selinux/odm_file_contexts",
};

static char g_last_label[SELINUX_CONTEXT_MAX];

static int is_space(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static size_t copy_cstr(char *dst, size_t cap, const char *src)
{
    if (!cap) return 0;
    size_t n = 0;
    while (src && src[n] && n + 1 < cap) {
        dst[n] = src[n];
        ++n;
    }
    dst[n] = 0;
    return n;
}

static int contains_object_r(const char *s, size_t n)
{
    static const char needle[] = ":object_r:";
    const size_t m = sizeof(needle) - 1;
    if (n < m) return 0;
    for (size_t i = 0; i + m <= n; ++i) {
        size_t j = 0;
        while (j < m && s[i + j] == needle[j]) ++j;
        if (j == m) return 1;
    }
    return 0;
}

/* Conservative file_contexts matcher.
 * Returns: 0 no match, 1 wildcard/regex match, 2 exact literal match,
 *         -1 pattern contains unsupported regex syntax. */
static int literal_eq(const char *pat, const char *path)
{
    const char *a = pat, *b = path;
    while (*a) {
        char want;
        if (*a == '\\' && a[1]) { want = a[1]; a += 2; }
        else if (*a == '.') { want = *a; a++; }
        else { want = *a; a++; }
        if (*b != want) return 0;
        ++b;
    }
    return *b == 0;
}

static int has_star_meta(const char *p)
{
    for (; *p; ++p) {
        if (*p == '\\' && p[1]) { ++p; continue; }
        if (*p == '*' || *p == '?' || *p == '[' || *p == ']' ||
            *p == '(' || *p == ')' || *p == '|' || *p == '+' ||
            *p == '{' || *p == '}' || *p == '^' || *p == '$')
            return 1;
    }
    return 0;
}

/* Conservative file_contexts matcher.
 * Returns: 0 no match, 1 wildcard/regex match, 2 exact literal match,
 *         -1 pattern contains unsupported regex syntax. */
SELINUX_NOINLINE static int match_pattern(const char *pat, const char *path)
{
    if (pat[0] == '^') pat++;

    /* Literal paths (including dotted binary names and escaped dots)
     * match exactly before falling back to regex syntax. */
    if (!has_star_meta(pat)) {
        return literal_eq(pat, path) ? 2 : 0;
    }

    /* Common directory form: prefix(/.*)? */
    size_t plen = strlen(pat);
    static const char suffix[] = "(/.*)?";
    const size_t slen = sizeof(suffix) - 1;
    if (plen > slen) {
        int tail_ok = 1;
        for (size_t i = 0; i < slen; ++i)
            if (pat[plen - slen + i] != suffix[i]) { tail_ok = 0; break; }
        if (tail_ok) {
            const size_t blen = plen - slen;
            size_t i = 0;
            while (i < blen && path[i] && pat[i] == path[i]) ++i;
            if (i == blen && (path[i] == 0 || path[i] == '/')) return 1;
            return 0;
        }
    }

    /* Only handle patterns whose metacharacter is ".*" (and escaped literals). */
    for (const char *p = pat; *p; ++p) {
        if (*p == '\\') { if (!p[1]) return -1; ++p; continue; }
        if (*p == '.') {
            if (p[1] == '*') { ++p; continue; }
            /* literal dot inside an otherwise regex pattern */
            continue;
        }
        if (*p == '?' || *p == '[' || *p == ']' || *p == '(' || *p == ')' ||
            *p == '|' || *p == '+' || *p == '{' || *p == '}' || *p == '^' || *p == '$')
            return -1;
    }

    const char *p = pat, *s = path;
    while (*p) {
        if (p[0] == '.' && p[1] == '*') {
            p += 2;
            if (!*p) return 1;
            for (const char *q = s; ; ++q) {
                if (match_pattern(p, q) > 0) return 1;
                if (!*q) break;
            }
            return 0;
        }
        char want;
        if (*p == '\\' && p[1]) { want = p[1]; p += 2; }
        else { want = *p++; }
        if (*s != want) return 0;
        ++s;
    }
    return *s == 0 ? 1 : 0;
}

/* Parse one file_contexts line. Returns 0 none, 1 wildcard, 2 exact. */
SELINUX_NOINLINE static int parse_line(const char *line, const char *path,
                      char *label, size_t label_cap)
{
    const char *p = line;
    while (is_space(*p)) ++p;
    if (*p == 0 || *p == '#') return 0;

    char pat[SELINUX_PATTERN_MAX];
    size_t pn = 0;
    while (*p && !is_space(*p) && pn + 1 < sizeof pat) pat[pn++] = *p++;
    pat[pn] = 0;
    if (pn == 0) return 0;

    char ctx[SELINUX_CONTEXT_MAX];
    int have_ctx = 0;
    while (*p) {
        while (is_space(*p)) ++p;
        if (!*p || *p == '#') break;
        const char *start = p;
        while (*p && !is_space(*p)) ++p;
        size_t n = (size_t)(p - start);
        if (contains_object_r(start, n)) {
            size_t cn = n < sizeof ctx - 1 ? n : sizeof ctx - 1;
            memcpy(ctx, start, cn);
            ctx[cn] = 0;
            have_ctx = 1;
            break;
        }
    }
    if (!have_ctx) return 0;

    int m = match_pattern(pat, path);
    if (m <= 0) return 0;
    if (label && label_cap) copy_cstr(label, label_cap, ctx);
    return m;
}

SELINUX_NOINLINE static int scan_context_file(const char *rel, const char *path,
                             char *label, size_t label_cap, int *exact)
{
    long fd = tawc_openat(tawcroot_rootfs_fd, rel, O_RDONLY | O_CLOEXEC, 0);
    if (fd < 0) return 0;

    char buf[512];
    char line[SELINUX_LINE_MAX];
    size_t ll = 0;
    int overflow = 0;
    int found = 0;

    for (;;) {
        long n = tawc_read((int)fd, buf, sizeof buf);
        if (n <= 0) break;
        for (long i = 0; i < n; ++i) {
            char c = buf[i];
            if (c == '\n') {
                if (!overflow) {
                    line[ll] = 0;
                    int m = parse_line(line, path, label, label_cap);
                    if (m == 2) {
                        *exact = 1;
                        tawc_close((int)fd);
                        return 1;
                    }
                    if (m == 1 && !found) found = 1;
                }
                ll = 0;
                overflow = 0;
            } else if (ll + 1 < sizeof line) {
                line[ll++] = (char)c;
            } else {
                overflow = 1;
            }
        }
    }
    if (ll && !overflow) {
        line[ll] = 0;
        int m = parse_line(line, path, label, label_cap);
        if (m == 2) {
            *exact = 1;
            tawc_close((int)fd);
            return 1;
        }
        if (m == 1 && !found) found = 1;
    }
    tawc_close((int)fd);
    return found;
}

SELINUX_NOINLINE static const char *fallback_context(const char *path)
{
    if (path[0] == '/' && path[1] == 'd' && path[2] == 'a' && path[3] == 't' &&
        path[4] == 'a' && (path[5] == 0 || path[5] == '/'))
        return "u:object_r:system_data_file:s0";
    if (path[0] == '/' && path[1] == 'v' && path[2] == 'e' && path[3] == 'n' &&
        path[4] == 'd' && path[5] == 'o' && path[6] == 'r' &&
        (path[7] == 0 || path[7] == '/'))
        return "u:object_r:vendor_file:s0";
    if (path[0] == '/' && path[1] == 'p' && path[2] == 'r' && path[3] == 'o' &&
        path[4] == 'd' && path[5] == 'u' && path[6] == 'c' && path[7] == 't' &&
        (path[8] == 0 || path[8] == '/'))
        return "u:object_r:product_file:s0";
    if (path[0] == '/' && path[1] == 'o' && path[2] == 'd' && path[3] == 'm' &&
        (path[4] == 0 || path[4] == '/'))
        return "u:object_r:odm_file:s0";
    if (path[0] == '/' && path[1] == 's' && path[2] == 'y' && path[3] == 's' &&
        path[4] == 't' && path[5] == 'e' && path[6] == 'm' && path[7] == '_' &&
        path[8] == 'e' && path[9] == 'x' && path[10] == 't' &&
        (path[11] == 0 || path[11] == '/'))
        return "u:object_r:system_ext_file:s0";
    if (path[0] == '/' && path[1] == 'a' && path[2] == 'p' && path[3] == 'e' &&
        path[4] == 'x' && (path[5] == 0 || path[5] == '/'))
        return "u:object_r:system_file:s0";
    return "u:object_r:system_file:s0";
}

int tawcroot_selinux_lookup(const char *guest_path, char *out, size_t out_cap)
{
    if (!guest_path || guest_path[0] != '/' || !out || out_cap < 32)
        return 0;
    if (tawcroot_rootfs_fd < 0)
        return 0;

    char path[SELINUX_PATTERN_MAX];
    size_t n = 0;
    while (guest_path[n] && n + 1 < sizeof path) {
        path[n] = guest_path[n];
        ++n;
    }
    path[n] = 0;
    while (n > 1 && path[n - 1] == '/') path[--n] = 0;

    /* Resolve a leaf symlink inside the guest rootfs (e.g. app_process ->
     * app_process64) so file_contexts rules keyed on the real name match. */
    char target[128];
    for (int depth = 0; depth < 6; ++depth) {
        long rl = tawc_readlinkat(tawcroot_rootfs_fd, path + 1, target, sizeof target - 1);
        if (rl <= 0 || (size_t)rl >= sizeof target - 1) break;
        target[rl] = 0;
        if (target[0] == '/') {
            n = 0;
            while (target[n] && n + 1 < sizeof path) { path[n] = target[n]; ++n; }
            path[n] = 0;
        } else {
            size_t slash = 0;
            for (size_t i = 0; i < n; ++i) if (path[i] == '/') slash = i;
            size_t base = slash ? slash + 1 : 1;
            size_t tn = 0;
            while (target[tn] && base + tn + 1 < sizeof path) { path[base + tn] = target[tn]; ++tn; }
            path[base + tn] = 0;
            n = base + tn;
        }
        while (n > 1 && path[n - 1] == '/') path[--n] = 0;
    }

    char label[SELINUX_CONTEXT_MAX];
    label[0] = 0;
    int exact = 0;
    for (size_t i = 0; i < sizeof k_context_files / sizeof k_context_files[0]; ++i) {
        if (scan_context_file(k_context_files[i], path, label, sizeof label, &exact) && exact)
            break;
    }
    if (!label[0]) {
        const char *fb = fallback_context(path);
        if (!copy_cstr(label, sizeof label, fb) && !fb[0]) return 0;
    }
    copy_cstr(g_last_label, sizeof g_last_label, label);
    /* For labels of the form ...:s0, match libselinux's NUL-inclusive size. */
    size_t len = copy_cstr(out, out_cap, label);
    if (len == 0) return 0;
    return (int)(len + 1);
}

const char *tawcroot_selinux_last_context(void)
{
    return g_last_label[0] ? g_last_label : NULL;
}
