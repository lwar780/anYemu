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
 * guest's own file_contexts files. Exact entries beat wildcards; among
 * wildcards, the most specific match wins across all context files.
 * File-type selectors (--, -d, -l, -b, -c, -p, -s) are honored when the
 * target can be statted, and <<none>> entries are skipped. Unmatched paths
 * get a benign top-level guest label.
 */
#include "selinux_ctx.h"

#include <sys/stat.h>

#include "overlay.h"
#include "path.h"
#include "raw_sys.h"
#include "tawc_string.h"
#include "tawc_uapi.h"

#define SELINUX_CONTEXT_MAX      128
#define SELINUX_PATTERN_MAX      256
#define SELINUX_LINE_MAX         256
#define SELINUX_SYMLINK_MAX_HOPS 8
#define SELINUX_LAST_RING        8
#define SELINUX_NOINLINE         __attribute__((noinline))

static const char *const k_context_files[] = {
    "system/etc/selinux/plat_file_contexts",
    "system_ext/etc/selinux/system_ext_file_contexts",
    "product/etc/selinux/product_file_contexts",
    "vendor/etc/selinux/vendor_file_contexts",
    "odm/etc/selinux/odm_file_contexts",
};

/* Small seqlock-protected ring of recent resolved labels keyed by PID.
 * Avoids __thread (unsupported in -nostdlib static builds) while keeping
 * concurrent updates from tearing strings observed by
 * tawcroot_selinux_copy_last_context(). */
struct selinux_last_slot {
    unsigned int seq;
    long pid;
    char label[SELINUX_CONTEXT_MAX];
};

static struct selinux_last_slot g_last_ring[SELINUX_LAST_RING];
static unsigned int g_last_write_idx;
static int g_last_pub_idx = -1;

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

static int is_none_ctx(const char *s, size_t n)
{
    static const char none_tok[] = "<<none>>";
    const size_t m = sizeof(none_tok) - 1;
    if (n != m) return 0;
    for (size_t i = 0; i < m; ++i)
        if (s[i] != none_tok[i]) return 0;
    return 1;
}

static char parse_type_selector(const char *s, size_t n)
{
    if (n != 2 || s[0] != '-') return 0;
    switch (s[1]) {
    case '-':
    case 'd':
    case 'l':
    case 'b':
    case 'c':
    case 'p':
    case 's':
        return s[1];
    default:
        return 0;
    }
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

static int literal_eq_n(const char *pat, size_t plen, const char *path)
{
    size_t i = 0;
    const char *b = path;
    while (i < plen) {
        char want;
        if (pat[i] == '\\' && i + 1 < plen) { want = pat[i + 1]; i += 2; }
        else { want = pat[i]; i += 1; }
        if (*b != want) return 0;
        ++b;
    }
    return *b == 0;
}

static int has_regex_meta_n(const char *p, size_t plen)
{
    for (size_t i = 0; i < plen; ++i) {
        char c = p[i];
        if (c == '\\' && i + 1 < plen) { ++i; continue; }
        if (c == '*' || c == '?' || c == '[' || c == ']' ||
            c == '(' || c == ')' || c == '|' || c == '+' ||
            c == '{' || c == '}' || c == '^' || c == '$')
            return 1;
    }
    return 0;
}

/* Iterative, non-recursive file_contexts matcher with specificity scoring.
 * Uses the two-pointer greedy algorithm for `.*` so matching is O(N*M) worst
 * case with O(1) stack space and no exponential backtracking.
 * Returns: 0 no match, 1 wildcard/regex match, 2 exact literal match,
 *         -1 pattern contains unsupported regex syntax. */
SELINUX_NOINLINE static int match_pattern(const char *pat, const char *path,
                                          int *out_score)
{
    if (out_score) *out_score = 0;
    if (pat[0] == '^') pat++;

    size_t plen = strlen(pat);
    /* Strip a single unescaped trailing '$' end-anchor once. */
    if (plen > 0 && pat[plen - 1] == '$') {
        size_t bs = 0;
        for (size_t i = plen - 1; i > 0 && pat[i - 1] == '\\'; --i) ++bs;
        if ((bs & 1u) == 0) plen--;
    }

    /* Literal paths (including dotted binary names and escaped dots)
     * match exactly and beat every wildcard match. */
    if (!has_regex_meta_n(pat, plen)) {
        if (!literal_eq_n(pat, plen, path)) return 0;
        if (out_score) *out_score = 0x40000000;
        return 2;
    }

    /* Common directory form: prefix(/.*)? */
    static const char suffix[] = "(/.*)?";
    const size_t slen = sizeof(suffix) - 1;
    if (plen > slen) {
        int tail_ok = 1;
        for (size_t i = 0; i < slen; ++i)
            if (pat[plen - slen + i] != suffix[i]) { tail_ok = 0; break; }
        if (tail_ok) {
            const size_t blen = plen - slen;
            size_t bi = 0, pi = 0;
            int stem = 0;
            while (bi < blen) {
                char want;
                if (pat[bi] == '\\' && bi + 1 < blen) { want = pat[bi + 1]; bi += 2; }
                else {
                    char c = pat[bi];
                    if (c == '*' || c == '?' || c == '[' || c == ']' ||
                        c == '(' || c == ')' || c == '|' || c == '+' ||
                        c == '{' || c == '}' || c == '^' || c == '$')
                        return -1;
                    want = c;
                    bi += 1;
                }
                if (path[pi] != want) return 0;
                ++pi;
                ++stem;
            }
            if (path[pi] == 0 || path[pi] == '/') {
                if (stem > 1023) stem = 1023;
                if (out_score) *out_score = (stem << 10) + stem;
                return 1;
            }
            return 0;
        }
    }

    /* Validate pattern contains only literals, escapes, and ".*" and
     * compute specificity score (stem literal length + total literals). */
    int stem_len = 0;
    int lit_len = 0;
    int saw_star = 0;
    for (size_t i = 0; i < plen; ++i) {
        char c = pat[i];
        if (c == '\\') {
            if (i + 1 >= plen) return -1;
            ++i;
            ++lit_len;
            if (!saw_star) ++stem_len;
            continue;
        }
        if (c == '.' && i + 1 < plen && pat[i + 1] == '*') {
            saw_star = 1;
            ++i;
            continue;
        }
        if (c == '*' || c == '?' || c == '[' || c == ']' ||
            c == '(' || c == ')' || c == '|' || c == '+' ||
            c == '{' || c == '}' || c == '^' || c == '$')
            return -1;
        ++lit_len;
        if (!saw_star) ++stem_len;
    }

    /* Iterative two-pointer matcher for `.*`. */
    const char *const pend = pat + plen;
    const char *p = pat;
    const char *s = path;
    const char *star_p = NULL;
    const char *star_s = NULL;
    while (*s) {
        if (p + 1 < pend && p[0] == '.' && p[1] == '*') {
            star_p = p + 2;
            star_s = s;
            p = star_p;
            if (p >= pend) {
                if (stem_len > 1023) stem_len = 1023;
                if (lit_len > 1023) lit_len = 1023;
                if (out_score) *out_score = (stem_len << 10) + lit_len;
                return 1;
            }
            continue;
        }
        if (p < pend) {
            char want;
            const char *next_p;
            if (*p == '\\' && p + 1 < pend) { want = p[1]; next_p = p + 2; }
            else { want = *p; next_p = p + 1; }
            if (*s == want) {
                p = next_p;
                ++s;
                continue;
            }
        }
        if (star_p) {
            p = star_p;
            s = ++star_s;
            continue;
        }
        return 0;
    }
    while (p + 1 < pend && p[0] == '.' && p[1] == '*') p += 2;
    if (p != pend) return 0;

    if (stem_len > 1023) stem_len = 1023;
    if (lit_len > 1023) lit_len = 1023;
    if (out_score) *out_score = (stem_len << 10) + lit_len;
    return 1;
}

/* Parse one file_contexts line.
 * Returns: 2 exact match (caller stops), 1 improved wildcard match, 0 none.
 * Only updates `label` and `*best_score` when this rule beats `*best_score`
 * (or is an exact match). */
SELINUX_NOINLINE static int parse_line(const char *line, const char *path,
                                       char file_type, char *label,
                                       size_t label_cap, int *best_score)
{
    const char *p = line;
    while (is_space(*p)) ++p;
    if (*p == 0 || *p == '#') return 0;

    char pat[SELINUX_PATTERN_MAX];
    size_t pn = 0;
    while (*p && !is_space(*p) && pn + 1 < sizeof pat) pat[pn++] = *p++;
    pat[pn] = 0;
    if (pn == 0) return 0;
    /* Reject truncated patterns so we don't accidentally match a prefix. */
    if (*p && !is_space(*p)) return 0;

    while (is_space(*p)) ++p;
    if (*p == 0 || *p == '#') return 0;

    const char *tok_start = p;
    while (*p && !is_space(*p)) ++p;
    size_t tok_len = (size_t)(p - tok_start);

    char want_type = parse_type_selector(tok_start, tok_len);
    const char *ctx_start = tok_start;
    size_t ctx_len = tok_len;
    if (want_type != 0) {
        while (is_space(*p)) ++p;
        if (*p == 0 || *p == '#') return 0;
        ctx_start = p;
        while (*p && !is_space(*p)) ++p;
        ctx_len = (size_t)(p - ctx_start);
    }

    if (is_none_ctx(ctx_start, ctx_len)) return 0;
    if (!contains_object_r(ctx_start, ctx_len)) return 0;
    if (file_type != 0 && want_type != 0 && want_type != file_type) return 0;

    int score = 0;
    int m = match_pattern(pat, path, &score);
    if (m <= 0) return 0;
    if (m == 1 && score <= *best_score) return 0;

    if (label && label_cap) {
        size_t cn = ctx_len < label_cap - 1 ? ctx_len : label_cap - 1;
        memcpy(label, ctx_start, cn);
        label[cn] = 0;
    }
    *best_score = score;
    return m;
}

SELINUX_NOINLINE static int scan_context_file(const char *rel, const char *path,
                                              char file_type, char *label,
                                              size_t label_cap,
                                              int *best_score, int *exact)
{
    long fd = tawc_openat(tawcroot_view_fd(rel), rel, O_RDONLY | O_CLOEXEC, 0);
    if (fd < 0) return 0;

    char buf[512];
    char line[SELINUX_LINE_MAX];
    size_t ll = 0;
    int overflow = 0;
    int improved = 0;

    for (;;) {
        long n = tawc_read((int)fd, buf, sizeof buf);
        if (n <= 0) break;
        for (long i = 0; i < n; ++i) {
            char c = buf[i];
            if (c == '\n') {
                if (!overflow) {
                    line[ll] = 0;
                    int m = parse_line(line, path, file_type, label,
                                       label_cap, best_score);
                    if (m == 2) {
                        *exact = 1;
                        tawc_close((int)fd);
                        return 1;
                    }
                    if (m == 1) improved = 1;
                }
                ll = 0;
                overflow = 0;
            } else if (ll + 1 < sizeof line) {
                line[ll++] = c;
            } else {
                overflow = 1;
            }
        }
    }
    if (ll && !overflow) {
        line[ll] = 0;
        int m = parse_line(line, path, file_type, label, label_cap, best_score);
        if (m == 2) {
            *exact = 1;
            tawc_close((int)fd);
            return 1;
        }
        if (m == 1) improved = 1;
    }
    tawc_close((int)fd);
    return improved;
}

/* Normalize an absolute guest path into `out` (collapsing //, ., and ..,
 * stripping trailing slash except for root "/"). */
SELINUX_NOINLINE static size_t normalize_guest_path(const char *in, char *out,
                                                    size_t cap)
{
    if (!cap || !in || in[0] != '/') return 0;
    size_t out_n = 0;
    out[out_n++] = '/';
    const char *p = in;

    while (*p) {
        while (*p == '/') ++p;
        if (!*p) break;
        const char *seg = p;
        while (*p && *p != '/') ++p;
        size_t slen = (size_t)(p - seg);

        if (slen == 1 && seg[0] == '.') continue;
        if (slen == 2 && seg[0] == '.' && seg[1] == '.') {
            if (out_n > 1) {
                while (out_n > 1 && out[out_n - 1] != '/') --out_n;
                if (out_n > 1) --out_n;
            }
            continue;
        }
        if (out_n > 1) {
            if (out_n + 1 >= cap) break;
            out[out_n++] = '/';
        }
        for (size_t i = 0; i < slen && out_n + 1 < cap; ++i)
            out[out_n++] = seg[i];
    }
    out[out_n] = 0;
    return out_n;
}

/* Resolve symlinks inside the guest rootfs.
 * When `follow` is non-zero, both parent directories and the leaf symlink
 * chain are resolved. When `follow` is zero, parent directory symlinks are
 * resolved while the leaf component is left un-followed (POSIX lgetxattr). */
SELINUX_NOINLINE static void resolve_symlinks(char *path, size_t cap, int follow)
{
    char target[128];
    char combined[SELINUX_PATTERN_MAX];

    for (int hop = 0; hop < SELINUX_SYMLINK_MAX_HOPS; ++hop) {
        int replaced = 0;
        if (path[0] != '/' || path[1] == 0) break;

        size_t pos = 1;
        while (path[pos]) {
            size_t end = pos;
            while (path[end] && path[end] != '/') ++end;
            int is_leaf = (path[end] == 0);
            if (is_leaf && !follow) break;

            char saved = path[end];
            path[end] = 0;
            long rl = tawc_readlinkat(tawcroot_view_fd(path + 1), path + 1, target,
                                      sizeof target - 1);
            path[end] = saved;

            if (rl > 0 && (size_t)rl < sizeof target - 1) {
                target[rl] = 0;
                size_t cn = 0;
                if (target[0] == '/') {
                    for (size_t i = 0; target[i] && cn + 1 < sizeof combined; ++i)
                        combined[cn++] = target[i];
                } else {
                    size_t slash = 0;
                    for (size_t i = 0; i < end; ++i)
                        if (path[i] == '/') slash = i;
                    size_t base = slash ? slash + 1 : 1;
                    for (size_t i = 0; i < base && cn + 1 < sizeof combined; ++i)
                        combined[cn++] = path[i];
                    for (size_t i = 0; target[i] && cn + 1 < sizeof combined; ++i)
                        combined[cn++] = target[i];
                }
                if (path[end] == '/') {
                    for (size_t i = end; path[i] && cn + 1 < sizeof combined; ++i)
                        combined[cn++] = path[i];
                }
                combined[cn] = 0;
                normalize_guest_path(combined, path, cap);
                replaced = 1;
                break;
            }
            if (is_leaf) break;
            pos = end + 1;
        }
        if (!replaced) break;
    }
}

SELINUX_NOINLINE static char query_file_type(const char *path)
{
    if (path[0] == '/' && path[1] == 0) return 'd';
    struct stat st;
    long rv = TAWC_RAW(TAWC_SYS_fstatat, tawcroot_view_fd(path + 1),
                       (long)(path + 1), (long)&st,
                       AT_SYMLINK_NOFOLLOW, 0, 0);
    if (rv < 0) return 0;
    switch (st.st_mode & S_IFMT) {
    case S_IFREG:  return '-';
    case S_IFDIR:  return 'd';
    case S_IFLNK:  return 'l';
    case S_IFBLK:  return 'b';
    case S_IFCHR:  return 'c';
    case S_IFIFO:  return 'p';
    case S_IFSOCK: return 's';
    default:       return 0;
    }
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

SELINUX_NOINLINE static void record_last_context(const char *label)
{
    unsigned int raw = __atomic_fetch_add(&g_last_write_idx, 1u, __ATOMIC_RELAXED);
    int idx = (int)(raw & (SELINUX_LAST_RING - 1u));
    struct selinux_last_slot *slot = &g_last_ring[idx];

    unsigned int seq = __atomic_load_n(&slot->seq, __ATOMIC_RELAXED);
    if (seq & 1u) ++seq;
    __atomic_store_n(&slot->seq, seq + 1u, __ATOMIC_RELEASE);
    slot->pid = tawc_getpid();
    copy_cstr(slot->label, sizeof slot->label, label);
    __atomic_store_n(&slot->seq, seq + 2u, __ATOMIC_RELEASE);
    __atomic_store_n(&g_last_pub_idx, idx, __ATOMIC_RELEASE);
}

int tawcroot_selinux_lookup(const char *guest_path, char *out, size_t out_cap,
                            int follow)
{
    if (!guest_path || guest_path[0] != '/' || !out || out_cap < 32)
        return 0;
    if (tawcroot_rootfs_fd < 0)
        return 0;

    char path[SELINUX_PATTERN_MAX];
    if (normalize_guest_path(guest_path, path, sizeof path) == 0)
        return 0;

    resolve_symlinks(path, sizeof path, follow);
    char file_type = query_file_type(path);

    char label[SELINUX_CONTEXT_MAX];
    label[0] = 0;
    int best_score = 0;
    int exact = 0;
    for (size_t i = 0; i < sizeof k_context_files / sizeof k_context_files[0]; ++i) {
        scan_context_file(k_context_files[i], path, file_type,
                          label, sizeof label, &best_score, &exact);
        if (exact) break;
    }
    if (!label[0]) {
        const char *fb = fallback_context(path);
        if (!copy_cstr(label, sizeof label, fb) && !fb[0]) return 0;
    }
    record_last_context(label);
    /* For labels of the form ...:s0, match libselinux's NUL-inclusive size. */
    size_t len = copy_cstr(out, out_cap, label);
    if (len == 0) return 0;
    return (int)(len + 1);
}

size_t tawcroot_selinux_copy_last_context(char *out, size_t out_cap)
{
    if (!out || out_cap == 0) return 0;
    out[0] = 0;

    int start = __atomic_load_n(&g_last_pub_idx, __ATOMIC_ACQUIRE);
    if (start < 0) return 0;

    long pid = tawc_getpid();
    for (int off = 0; off < SELINUX_LAST_RING; ++off) {
        int idx = (start - off) & (SELINUX_LAST_RING - 1);
        struct selinux_last_slot *slot = &g_last_ring[idx];
        for (int tries = 0; tries < 3; ++tries) {
            unsigned int s1 = __atomic_load_n(&slot->seq, __ATOMIC_ACQUIRE);
            if ((s1 & 1u) != 0) continue;
            if (slot->pid != pid) break;
            if (slot->label[0] == 0) break;
            size_t len = copy_cstr(out, out_cap, slot->label);
            unsigned int s2 = __atomic_load_n(&slot->seq, __ATOMIC_ACQUIRE);
            if (s1 == s2) return len;
        }
    }
    out[0] = 0;
    return 0;
}

const char *tawcroot_selinux_last_context(void)
{
    int idx = __atomic_load_n(&g_last_pub_idx, __ATOMIC_ACQUIRE);
    if (idx < 0) return NULL;
    struct selinux_last_slot *slot = &g_last_ring[idx];
    return slot->label[0] ? slot->label : NULL;
}
