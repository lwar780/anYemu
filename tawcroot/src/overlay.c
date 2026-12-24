/* Copy-on-write rootfs view. Contract in include/overlay.h, design in
 * tawcroot/docs/overlay-rootfs.md.
 *
 * Order of host operations is what keeps concurrent processes and
 * killed ones from seeing or leaving a wrong view:
 *   - copies are built under a hidden temporary name and appear with one
 *     RENAME_NOREPLACE;
 *   - a whiteout is made BEFORE the overlay entry it backs up goes away,
 *     so the base entry never flashes back;
 *   - both steps re-check the view under a flock on the overlay root, so
 *     a slow copy cannot resurrect a name removed meanwhile.
 */

#include <stddef.h>
#include <stdint.h>

#include <asm/unistd.h>
#include <sys/stat.h>

#include "errno_neg.h"
#include "fdtab.h"
#include "io.h"
#include "linkstore.h"
#include "overlay.h"
#include "path.h"
#include "path_scratch.h"
#include "raw_sys.h"
#include "sysnr.h"
#include "tawc_string.h"
#include "tawc_uapi.h"

#define WH          ".wh."
#define WH_LEN      4
/* The whiteout spelling of a name guests cannot create, so it can never
 * be a real whiteout. */
#define TMP_PREFIX  ".wh..wh.tmp."
#define TMP_MAX     64

#define SCRATCH     TAWCROOT_PATH_SCRATCH_SIZE

int  tawcroot_overlay_fd = -1;
char tawcroot_overlay_base_host[4096];
char tawcroot_overlay_upper_host[4096];

struct layers { int lo, up; };

static int           g_on;
static struct layers g_orig = { -1, -1 };
static size_t        g_lo_len, g_up_len;

/* ---------------------------------------------------------------- */
/* State and host-path mapping                                       */

int tawcroot_overlay_on(void) { return g_on; }

static struct layers current_view(void)
{
	return (struct layers){ tawcroot_rootfs_fd, tawcroot_overlay_fd };
}

/* Layers `fd` is one of. 0 if it is not an overlay-managed root. */
static int layers_of(int fd, struct layers *l)
{
	if (!g_on || fd < 0) return 0;
	*l = current_view();
	if (l->up >= 0 && (fd == l->up || fd == l->lo)) return 1;
	*l = g_orig;
	return fd == l->up || fd == l->lo;
}

int tawcroot_fd_is_root_view(int fd)
{
	struct layers l;
	return fd == tawcroot_rootfs_fd || layers_of(fd, &l);
}

int tawcroot_overlay_fd_is_base(int fd)
{
	struct layers l;
	return layers_of(fd, &l) && fd == l.lo;
}

int tawcroot_view_write_fd(void)
{
	return tawcroot_overlay_fd >= 0 ? tawcroot_overlay_fd
					: tawcroot_rootfs_fd;
}

size_t tawcroot_overlay_host_root(const char *host, size_t n)
{
	if (!g_on || !host) return 0;
	if (n >= g_up_len && !memcmp(host, tawcroot_overlay_upper_host, g_up_len) &&
	    (n == g_up_len || host[g_up_len] == '/'))
		return g_up_len;
	if (n >= g_lo_len && !memcmp(host, tawcroot_overlay_base_host, g_lo_len) &&
	    (n == g_lo_len || host[g_lo_len] == '/'))
		return g_lo_len;
	return 0;
}

static int host_is_base(const char *host, size_t n)
{
	return tawcroot_overlay_host_root(host, n) == g_lo_len && g_on &&
	       !memcmp(host, tawcroot_overlay_base_host, g_lo_len);
}

static int covers(const char *s, size_t n, const char *prefix, size_t pl)
{
	return pl <= n && !memcmp(s, prefix, pl) && (n == pl || s[pl] == '/');
}

size_t tawcroot_overlay_host_match(const char *host, size_t n,
				   const char *prefix, size_t pl)
{
	if (pl == 0) return 0;
	if (covers(host, n, prefix, pl)) return pl;
	size_t hr = tawcroot_overlay_host_root(host, n);
	size_t pr = hr ? tawcroot_overlay_host_root(prefix, pl) : 0;
	if (!pr || !covers(host + hr, n - hr, prefix + pr, pl - pr)) return 0;
	return hr + pl - pr;
}

const char *tawcroot_overlay_fd_host(int fd)
{
	if (!g_on || fd < 0) return 0;
	if (fd == g_orig.up) return tawcroot_overlay_upper_host;
	if (fd == g_orig.lo) return tawcroot_overlay_base_host;
	return 0;
}

/* `host` past its layer root, without the leading '/'. */
static const char *host_rel(const char *host, size_t root)
{
	const char *p = host + root;
	while (*p == '/') p++;
	return p;
}

/* ---------------------------------------------------------------- */
/* Lookup                                                            */

/* st_mode of `path` under `fd` ("" = fd itself), or -errno. */
static long mode_at(int fd, const char *path)
{
	struct stat st;
	long rv = TAWC_RAW(TAWC_SYS_fstatat, fd, (long)(*path ? path : "."),
			   (long)&st, AT_SYMLINK_NOFOLLOW, 0, 0);
	return rv < 0 ? rv : (long)st.st_mode;
}

static int is_wh_name(const char *name)
{
	return tawc_starts_with(name, WH);
}

static int is_dots(const char *n)
{
	return n[0] == '.' && (!n[1] || (n[1] == '.' && !n[2]));
}

static int has_wh_component(const char *p)
{
	for (; *p; p++) {
		if (is_wh_name(p)) return 1;
		while (*p && *p != '/') p++;
		if (!*p) break;
	}
	return 0;
}

static size_t leaf_start(const char *path)
{
	size_t leaf = 0;
	for (size_t i = 0; path[i]; i++)
		if (path[i] == '/') leaf = i + 1;
	return leaf;
}

/* "<dir>/.wh.<leaf>" for `path`. */
static long wh_path(const char *path, char *out)
{
	size_t leaf = leaf_start(path), n = leaf;
	memcpy(out, path, leaf);
	out[leaf] = 0;
	long e = tawc_str_append(out, SCRATCH, &n, WH);
	return e ? e : tawc_str_append(out, SCRATCH, &n, path + leaf);
}

/* Copy of `rel` without trailing slashes. */
static long strip_copy(char *out, const char *rel)
{
	long n = tawc_str_copy(out, SCRATCH, rel);
	if (n < 0) return n;
	n = (long)tawc_strlen(out);
	while (n > 0 && out[n - 1] == '/') out[--n] = 0;
	return n;
}

struct loc {
	unsigned up;   /* st_mode in the overlay, 0: not there */
	unsigned lo;   /* st_mode of a base entry that is not hidden */
	int      hidden;
	long     err;  /* why the name is missing, when both are 0 */
};

/* Find stripped `rel` in both layers. `want_lo` 0 skips the base stat
 * (loc.lo stays 0). Fails only on errors other than "missing". */
static long locate(struct layers l, const char *rel, int want_lo,
		   struct loc *out)
{
	out->up = out->lo = 0;
	out->hidden = 0;
	out->err = TAWC_ENOENT;

	TAWCROOT_PATH_SCRATCH_AUTO(scratch);
	char *path = scratch->buf[0], *wh = scratch->buf[1];
	long e = tawc_str_copy(path, SCRATCH, rel);
	if (e < 0) return e;

	size_t i = 0;
	while (path[i]) {
		while (path[i] && path[i] != '/') i++;
		char saved = path[i];
		path[i] = 0;
		long m = mode_at(l.up, path);
		if (m < 0 && m != TAWC_ENOENT && m != TAWC_ENOTDIR) return m;
		if (!out->hidden && !wh_path(path, wh) && mode_at(l.up, wh) > 0)
			out->hidden = 1;
		path[i] = saved;
		if (m < 0) break;
		if (!saved) { out->up = (unsigned)m; break; }
		if (!S_ISDIR(m)) {
			out->hidden = 1;
			out->err = TAWC_ENOTDIR;
			return 0;
		}
		while (path[i] == '/') i++;
	}
	if (!*rel) out->up = S_IFDIR | 0700;
	if (out->hidden || !want_lo) return 0;
	long m = mode_at(l.lo, rel);
	if (m > 0) out->lo = (unsigned)m;
	else if (m == TAWC_ENOENT || m == TAWC_ENOTDIR) out->err = m;
	else if (!out->up) return m;
	return 0;
}

int tawcroot_view_fd(const char *rel)
{
	struct layers l = current_view();
	if (l.up < 0) return l.lo;
	if (mode_at(l.up, rel) > 0) return l.up;
	struct loc at;
	if (locate(l, rel, 0, &at) < 0 || at.hidden) return l.up;
	return l.lo;
}

/* ---------------------------------------------------------------- */
/* Changing the overlay                                              */

static long lock(void)
{
	long fd = tawc_openat(g_orig.up, ".",
			      O_RDONLY | O_DIRECTORY | O_CLOEXEC, 0);
	if (fd < 0) return fd;
	long rv;
	do {
		rv = TAWC_RAW(__NR_flock, fd, 2 /* LOCK_EX */, 0, 0, 0, 0);
	} while (rv == TAWC_EINTR);
	return fd;
}

static void unlock(long fd)
{
	if (fd >= 0) tawc_close((int)fd);
}

/* A copied directory keeps the base mode, which may lack owner write.
 * Copying below it must work anyway: grant it for one operation. */
static int widen_parent(int fd, const char *path, char *parent, long *mode)
{
	size_t leaf = leaf_start(path);
	memcpy(parent, path, leaf);
	parent[leaf ? leaf - 1 : 0] = 0;
	if (!leaf) { parent[0] = '.'; parent[1] = 0; }
	*mode = mode_at(fd, parent);
	if (*mode < 0 || (*mode & 0300) == 0300) return 0;
	return TAWC_RAW(TAWC_SYS_fchmodat, fd, (long)parent,
			(*mode & 07777) | 0700, 0, 0, 0) == 0;
}

/* Issue syscall `nr`, which creates `path` under overlay fd `up`. */
static long create(int up, const char *path, long nr, long a, long b, long c,
		   long d, long e)
{
	long rv = TAWC_RAW(nr, a, b, c, d, e, 0);
	if (rv != TAWC_EACCES) return rv;
	TAWCROOT_PATH_SCRATCH_AUTO(scratch);
	long mode;
	if (!widen_parent(up, path, scratch->buf[0], &mode)) return rv;
	rv = TAWC_RAW(nr, a, b, c, d, e, 0);
	(void)TAWC_RAW(TAWC_SYS_fchmodat, up, (long)scratch->buf[0],
		       mode & 07777, 0, 0, 0);
	return rv;
}

/* Everything but the SELinux label, which the host assigns. Best
 * effort: an app may not be allowed to set what the base carries. */
static void copy_xattrs(int in, int out)
{
	TAWCROOT_PATH_SCRATCH_AUTO(scratch);
	char *names = scratch->buf[0], *value = scratch->buf[1];
	long n = TAWC_RAW(TAWC_SYS_flistxattr, in, (long)names, SCRATCH, 0, 0, 0);
	for (long i = 0; i < n; i += (long)tawc_strlen(names + i) + 1) {
		if (tawc_streq(names + i, "security.selinux")) continue;
		long vn = TAWC_RAW(TAWC_SYS_fgetxattr, in, (long)(names + i),
				   (long)value, SCRATCH, 0, 0);
		if (vn >= 0)
			(void)TAWC_RAW(TAWC_SYS_fsetxattr, out,
				       (long)(names + i), (long)value, vn, 0, 0);
	}
}

static long copy_data(int in, int out)
{
	for (;;) {
		long n = TAWC_RAW(__NR_sendfile, out, in, 0, 0x7ffff000, 0, 0);
		if (n == TAWC_EINTR) continue;
		if (n == TAWC_EINVAL || n == TAWC_ENOSYS) break;
		if (n <= 0) return n;
	}
	/* Continues from wherever sendfile stopped. */
	TAWCROOT_PATH_SCRATCH_AUTO(scratch);
	char *buf = scratch->buf[0];
	for (;;) {
		long n = tawc_read(in, buf, SCRATCH);
		if (n == TAWC_EINTR) continue;
		if (n <= 0) return n;
		for (long off = 0; off < n; ) {
			long w = tawc_write(out, buf + off, (size_t)(n - off));
			if (w == TAWC_EINTR) continue;
			if (w <= 0) return w < 0 ? w : TAWC_EIO;
			off += w;
		}
	}
}

static void copy_times(int up, const char *path, const struct stat *st)
{
	long ts[4] = { (long)st->st_atim.tv_sec, (long)st->st_atim.tv_nsec,
		       (long)st->st_mtim.tv_sec, (long)st->st_mtim.tv_nsec };
	(void)TAWC_RAW(TAWC_SYS_utimensat, up, (long)path, (long)ts,
		       AT_SYMLINK_NOFOLLOW, 0, 0);
}

/* The parent must already be in the overlay. */
static long copy_dir(struct layers l, const char *path)
{
	struct stat st;
	long rv = TAWC_RAW(TAWC_SYS_fstatat, l.lo, (long)path, (long)&st,
			   AT_SYMLINK_NOFOLLOW, 0, 0);
	if (rv < 0) return rv;
	long lk = lock();
	struct loc at;
	rv = locate(l, path, 1, &at);
	if (!rv && !at.up) {
		rv = !at.lo ? at.err
			    : create(l.up, path, TAWC_SYS_mkdirat, l.up,
				     (long)path, 0700, 0, 0);
		if (!rv) {
			long in = tawc_openat(l.lo, path, O_RDONLY | O_DIRECTORY |
					      O_CLOEXEC | O_NOFOLLOW, 0);
			long out = tawc_openat(l.up, path, O_RDONLY | O_DIRECTORY |
					       O_CLOEXEC | O_NOFOLLOW, 0);
			if (in >= 0 && out >= 0) copy_xattrs((int)in, (int)out);
			if (in >= 0) tawc_close((int)in);
			if (out >= 0) tawc_close((int)out);
			(void)TAWC_RAW(TAWC_SYS_fchownat, l.up, (long)path,
				       st.st_uid, st.st_gid, AT_SYMLINK_NOFOLLOW, 0);
			(void)TAWC_RAW(TAWC_SYS_fchmodat, l.up, (long)path,
				       st.st_mode & 07777, 0, 0, 0);
			copy_times(l.up, path, &st);
		}
	}
	unlock(lk);
	return rv;
}

/* Every ancestor of stripped `path` as an overlay directory. */
static long ensure_parents(struct layers l, const char *path)
{
	size_t leaf = leaf_start(path);
	if (!leaf) return 0;
	TAWCROOT_PATH_SCRATCH_AUTO(scratch);
	char *p = scratch->buf[0];
	memcpy(p, path, leaf);
	p[leaf - 1] = 0;
	long m = mode_at(l.up, p);
	if (m > 0) return S_ISDIR(m) ? 0 : TAWC_ENOTDIR;

	for (size_t i = 0; ; i++) {
		if (p[i] && p[i] != '/') continue;
		char saved = p[i];
		p[i] = 0;
		struct loc at;
		long e = locate(l, p, 1, &at);
		if (!e && !at.up)
			e = !at.lo ? at.err
			  : !S_ISDIR(at.lo) ? TAWC_ENOTDIR : copy_dir(l, p);
		else if (!e && !S_ISDIR(at.up))
			e = TAWC_ENOTDIR;
		p[i] = saved;
		if (e || !saved) return e;
	}
}

/* Build a private copy of base entry `path` as `tmp` in the overlay. */
static long build_copy(struct layers l, const char *path, const char *tmp)
{
	const int up = g_orig.up;
	struct stat st;
	long rv = TAWC_RAW(TAWC_SYS_fstatat, l.lo, (long)path, (long)&st,
			   AT_SYMLINK_NOFOLLOW, 0, 0);
	if (rv < 0) return rv;

	if (S_ISLNK(st.st_mode)) {
		TAWCROOT_PATH_SCRATCH_AUTO(scratch);
		char *target = scratch->buf[0];
		long n = tawc_readlinkat(l.lo, path, target, SCRATCH);
		if (n < 0) return n;
		if (n >= SCRATCH) return TAWC_ENAMETOOLONG;
		target[n] = 0;
		rv = create(up, tmp, TAWC_SYS_symlinkat, (long)target, up,
			    (long)tmp, 0, 0);
	} else if (S_ISREG(st.st_mode)) {
		long in = tawc_openat(l.lo, path,
				      O_RDONLY | O_CLOEXEC | O_NOFOLLOW, 0);
		if (in < 0) return in;
		long out = create(up, tmp, TAWC_SYS_openat, up, (long)tmp,
				  O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC,
				  0600, 0);
		rv = out < 0 ? out : copy_data((int)in, (int)out);
		if (!rv) copy_xattrs((int)in, (int)out);
		tawc_close((int)in);
		if (out >= 0) tawc_close((int)out);
	} else {
		rv = create(up, tmp, TAWC_SYS_mknodat, up, (long)tmp,
			    (st.st_mode & S_IFMT) | 0600, (long)st.st_rdev, 0);
	}
	if (rv < 0) return rv;
	/* chown clears setid bits, so the mode comes after it. */
	(void)TAWC_RAW(TAWC_SYS_fchownat, up, (long)tmp, st.st_uid, st.st_gid,
		       AT_SYMLINK_NOFOLLOW, 0);
	if (!S_ISLNK(st.st_mode))
		rv = TAWC_RAW(TAWC_SYS_fchmodat, up, (long)tmp,
			      st.st_mode & 07777, 0, 0, 0);
	copy_times(up, tmp, &st);
	return rv;
}

static long copy_leaf(struct layers l, const char *path)
{
	static unsigned long counter;
	char tmp[TMP_MAX] = TMP_PREFIX;
	size_t n = sizeof TMP_PREFIX - 1;
	(void)tawc_str_append_dec(tmp, sizeof tmp, &n, tawc_getpid());
	(void)tawc_str_append(tmp, sizeof tmp, &n, ".");
	(void)tawc_str_append_dec(tmp, sizeof tmp, &n, (long)
		__atomic_fetch_add(&counter, 1, __ATOMIC_RELAXED));

	long rv = build_copy(l, path, tmp);
	if (!rv) {
		long lk = lock();
		struct loc at;
		rv = locate(l, path, 1, &at);
		if (!rv && !at.up)
			rv = !at.lo ? at.err
				    : create(l.up, path, TAWC_SYS_renameat2,
					     g_orig.up, (long)tmp, l.up,
					     (long)path, RENAME_NOREPLACE);
		else if (!rv)
			rv = TAWC_EEXIST;   /* someone else copied it first */
		unlock(lk);
		if (!rv) return 0;
	}
	(void)TAWC_RAW(TAWC_SYS_unlinkat, g_orig.up, (long)tmp, 0, 0, 0, 0);
	return rv == TAWC_EEXIST ? 0 : rv;
}

/* `path` is stripped. */
static long copy_up(struct layers l, const char *path)
{
	struct loc at;
	long e = locate(l, path, 1, &at);
	if (e || at.up) return e;
	if (!at.lo) return at.err;
	e = ensure_parents(l, path);
	if (e) return e;
	return S_ISDIR(at.lo) ? copy_dir(l, path) : copy_leaf(l, path);
}

static long whiteout(struct layers l, const char *path)
{
	long e = ensure_parents(l, path);
	if (e) return e;
	TAWCROOT_PATH_SCRATCH_AUTO(scratch);
	char *wh = scratch->buf[0];
	e = wh_path(path, wh);
	if (e) return e;
	long lk = lock();
	long fd = tawc_openat(l.up, wh, O_WRONLY | O_CREAT | O_CLOEXEC |
			      O_NOFOLLOW, 0600);
	unlock(lk);
	if (fd < 0) return fd;
	tawc_close((int)fd);
	return 0;
}

/* ---------------------------------------------------------------- */
/* Directories                                                       */

#define D_OFF   8
#define D_RECLEN 16
#define D_TYPE  18
#define D_NAME  19

static long open_dir(int fd, const char *rel)
{
	return tawc_openat(fd, *rel ? rel : ".", O_RDONLY | O_DIRECTORY |
			   O_CLOEXEC | O_NOFOLLOW, 0);
}

/* 1 when overlay directory `updir` has a whiteout for `name`. */
static int whited_out(int updir, const char *name)
{
	char wh[WH_LEN + 256];
	size_t n = 0;
	return !tawc_str_append(wh, sizeof wh, &n, WH) &&
	       !tawc_str_append(wh, sizeof wh, &n, name) &&
	       mode_at(updir, wh) > 0;
}

/* Walk directory `dir`: with `unlink_wh`, remove its whiteouts; else
 * return 1 at the first entry visible through overlay dir `updir` (-1:
 * no overlay directory). */
static long scan_dir(int dir, int updir, int unlink_wh)
{
	TAWCROOT_PATH_SCRATCH_AUTO(scratch);
	char *buf = scratch->buf[0];
	long n;
	while ((n = tawc_getdents64(dir, buf, SCRATCH)) > 0) {
		for (long off = 0; off < n; ) {
			unsigned short reclen;
			memcpy(&reclen, buf + off + D_RECLEN, sizeof reclen);
			const char *name = buf + off + D_NAME;
			off += reclen;
			if (is_dots(name)) continue;
			if (unlink_wh) {
				if (is_wh_name(name))
					(void)TAWC_RAW(TAWC_SYS_unlinkat, dir,
						       (long)name, 0, 0, 0, 0);
			} else if (!is_wh_name(name) &&
				   (updir < 0 || !whited_out(updir, name))) {
				return 1;
			}
		}
	}
	return n;
}

/* 0 if merged directory `path` shows no entries, else -errno. */
static long check_empty(struct layers l, const char *path, const struct loc *at)
{
	long up = at->up ? open_dir(l.up, path) : -1;
	if (at->up && up < 0) return up;
	long rv = up >= 0 ? scan_dir((int)up, -1, 0) : 0;
	if (!rv && at->lo && S_ISDIR(at->lo)) {
		long lo = open_dir(l.lo, path);
		rv = lo < 0 ? lo : scan_dir((int)lo, (int)up, 0);
		if (lo >= 0) tawc_close((int)lo);
	}
	if (up >= 0) tawc_close((int)up);
	return rv > 0 ? TAWC_ENOTEMPTY : rv;
}

/* So that the host rmdir or rename-over finds the directory empty. */
static void purge_whiteouts(struct layers l, const char *path)
{
	long up = open_dir(l.up, path);
	if (up < 0) return;
	(void)scan_dir((int)up, -1, 1);
	tawc_close((int)up);
}

/* A merged listing reads the guest's own fd to its end, then the other
 * layer. Where it is in the second part is kept here, by fd number; a
 * rewind (offset 0) or another directory on that number starts over. */
struct listing {
	int32_t  fd;
	uint32_t second;
	uint64_t dev, ino;
	long     eof;     /* offset of the guest fd at its own end */
	long     pos;     /* offset in the other layer */
};
#define LISTINGS 1024
static struct listing g_listing[LISTINGS];

/* What to do with entries of one layer: */
struct filter {
	int  updir;       /* overlay directory, -1: none */
	int  lodir;       /* set: drop overlay names the base part listed */
	int  from_base;   /* entries come from the base */
	int  second;      /* second part: also drop "." and ".." */
	int  drop_upper;  /* base part comes last: overlay names were listed */
	long d_off;
};

static long filter_entries(char *p, long n, const struct filter *f)
{
	long out = 0;
	for (long in = 0; in < n; ) {
		unsigned short reclen;
		memcpy(&reclen, p + in + D_RECLEN, sizeof reclen);
		if (reclen < D_NAME + 1 || in + reclen > n) break;
		const char *name = p + in + D_NAME;
		int drop = is_wh_name(name) || (f->second && is_dots(name));
		if (!drop && !is_dots(name) && f->from_base && f->updir >= 0) {
			drop = whited_out(f->updir, name);
			if (!drop && mode_at(f->updir, name) > 0) {
				if (f->drop_upper) drop = 1;
				/* Replaced since: the type may differ. */
				else p[in + D_TYPE] = 0 /* DT_UNKNOWN */;
			}
		}
		if (!drop && f->lodir >= 0)
			drop = mode_at(f->lodir, name) > 0 &&
			       !whited_out(f->updir, name);
		if (!drop) {
			if (f->second)
				memcpy(p + in + D_OFF, &f->d_off, sizeof f->d_off);
			if (out != in) memmove(p + out, p + in, reclen);
			out += reclen;
		}
		in += reclen;
	}
	return out;
}

static long read_filtered(int fd, void *buf, size_t count,
			  const struct filter *f)
{
	for (;;) {
		long n = tawc_getdents64(fd, buf, count);
		if (n <= 0) return n;
		n = filter_entries(buf, n, f);
		if (n > 0) return n;
	}
}

int tawcroot_overlay_getdents(int fd, void *buf, size_t count, long *rv)
{
	if (!g_on) return 0;
	struct stat st;
	*rv = TAWC_RAW(TAWC_SYS_fstat, fd, (long)&st, 0, 0, 0, 0);
	if (*rv < 0 || !S_ISDIR(st.st_mode)) return 0;
	TAWCROOT_PATH_SCRATCH_AUTO(scratch);
	char *host = scratch->buf[0];
	long hn = tawcroot_proc_fd_to_host_path(fd, host, SCRATCH);
	size_t root = hn > 0 ? tawcroot_overlay_host_root(host, (size_t)hn) : 0;
	if (!root) return 0;

	int base = host_is_base(host, (size_t)hn);
	const char *rel = host_rel(host, root);
	struct loc at;
	if (locate(g_orig, rel, 1, &at) < 0) return 0;
	if (base && !at.lo) {      /* removed from the view */
		*rv = TAWC_ENOENT;
		return 1;
	}
	int up_dir = S_ISDIR(at.up), lo_dir = S_ISDIR(at.lo);
	long upd = up_dir ? open_dir(g_orig.up, rel) : -1;
	long lod = lo_dir && base && up_dir ? open_dir(g_orig.lo, rel) : -1;

	struct listing *s = &g_listing[fd & (LISTINGS - 1)];
	long off = tawc_lseek(fd, 0, SEEK_CUR);
	int resume = s->second && s->fd == fd && s->dev == (uint64_t)st.st_dev &&
		     s->ino == (uint64_t)st.st_ino && off == s->eof && off != 0;
	if (!resume) {
		struct filter f = { .updir = (int)upd, .lodir = -1,
				    .from_base = base };
		s->second = 0;
		*rv = read_filtered(fd, buf, count, &f);
		if (*rv == 0 && (base ? up_dir : lo_dir)) {
			s->fd  = fd;
			s->dev = (uint64_t)st.st_dev;
			s->ino = (uint64_t)st.st_ino;
			s->eof = tawc_lseek(fd, 0, SEEK_CUR);
			s->pos = 0;
			s->second = 1;
			resume = 1;
		}
	}
	if (resume) {
		long other = open_dir(base ? g_orig.up : g_orig.lo, rel);
		*rv = 0;
		if (other >= 0) {
			struct filter f = {
				.updir = (int)upd, .lodir = (int)lod,
				.from_base = !base, .second = 1,
				.drop_upper = 1, .d_off = s->eof,
			};
			if (s->pos)
				(void)tawc_lseek((int)other, s->pos, SEEK_SET);
			*rv = read_filtered((int)other, buf, count, &f);
			s->pos = tawc_lseek((int)other, 0, SEEK_CUR);
			tawc_close((int)other);
		}
	}
	if (upd >= 0) tawc_close((int)upd);
	if (lod >= 0) tawc_close((int)lod);
	return 1;
}

int tawcroot_overlay_dir_identity(int fd, const char *path,
				  unsigned long *dev, unsigned long *ino)
{
	if (!g_on) return 0;
	TAWCROOT_PATH_SCRATCH_AUTO(scratch);
	char *host = scratch->buf[0], *rel = scratch->buf[1];
	struct layers l;
	if (path && layers_of(fd, &l)) {
		if (fd != l.up || strip_copy(rel, path) < 0) return 0;
	} else {
		/* An open fd, or a /proc link to a directory. */
		long pfd = path ? tawc_openat(fd, path, O_PATH | O_CLOEXEC, 0) : fd;
		if (pfd < 0) return 0;
		long n = tawcroot_proc_fd_to_host_path((int)pfd, host, SCRATCH);
		if (path) tawc_close((int)pfd);
		if (n <= 0) return 0;
		size_t root = tawcroot_overlay_host_root(host, (size_t)n);
		if (!root || host_is_base(host, (size_t)n)) return 0;
		if (tawc_str_copy(rel, SCRATCH, host_rel(host, root)) < 0) return 0;
		l = g_orig;
	}
	struct loc at;
	struct stat st;
	if (locate(l, rel, 1, &at) || !S_ISDIR(at.up) || !S_ISDIR(at.lo) ||
	    TAWC_RAW(TAWC_SYS_fstatat, l.lo, (long)(*rel ? rel : "."), (long)&st,
		     AT_SYMLINK_NOFOLLOW, 0, 0))
		return 0;
	*dev = (unsigned long)st.st_dev;
	*ino = (unsigned long)st.st_ino;
	return 1;
}

/* ---------------------------------------------------------------- */
/* Translation                                                       */

static long route(struct layers l, const char *suffix, tawcroot_path_mode mode,
		  tawcroot_path_intent intent, int *fd)
{
	int creates = mode == TAWCROOT_PATH_PARENT_CREATE ||
		      intent == TAWCROOT_PATH_INTENT_CREATE;
	if (has_wh_component(suffix)) return creates ? TAWC_EPERM : TAWC_ENOENT;

	/* The overlay is the safe answer: nothing done through it can
	 * change the base, and a missing name fails there natively. */
	*fd = l.up;
	if (!*suffix || mode == TAWCROOT_PATH_PARENT_REMOVE) return 0;

	TAWCROOT_PATH_SCRATCH_AUTO(scratch);
	char *path = scratch->buf[0];
	long e = strip_copy(path, suffix);
	if (e < 0) return e;

	struct loc at;
	int reads = !creates && (intent == TAWCROOT_PATH_INTENT_READ ||
				 intent == TAWCROOT_PATH_INTENT_WRITE_PROBE);
	if (reads) {
		if (mode_at(l.up, path) > 0) return 0;
		if (!locate(l, path, 0, &at) && !at.up && !at.hidden) *fd = l.lo;
		return 0;
	}
	/* Unreadable overlay directory: let the syscall itself say so, DAC
	 * rescue works from the route. */
	if (locate(l, path, 1, &at) || at.up) return 0;
	if (at.lo) {
		/* An exclusive create fails with EEXIST on the base entry,
		 * and so does O_CREAT on a directory with EISDIR. */
		if (mode == TAWCROOT_PATH_PARENT_CREATE ||
		    (creates && S_ISDIR(at.lo))) {
			*fd = l.lo;
			return 0;
		}
		return copy_up(l, path);
	}
	if (creates) return ensure_parents(l, path);
	return at.err;
}

/* Location of bind `b` plus `suffix`, relative to the layer roots. */
static long bind_rel(const struct tawcroot_bind *b, const char *suffix,
		     char *out, size_t cap)
{
	size_t n = 0, sn = tawc_strlen(suffix);
	const char *rel = host_rel(b->src, b->overlay_root);
	long e = tawc_str_append(out, cap, &n, rel);
	if (b->leaf[0]) suffix = sn && suffix[sn - 1] == '/' ? "/" : "";
	else if (!e && n && sn) e = tawc_str_append(out, cap, &n, "/");
	return e ? e : tawc_str_append(out, cap, &n, suffix);
}

void tawcroot_overlay_finish(tawcroot_path_result *r, char *suffix,
			     size_t cap, tawcroot_path_mode mode,
			     tawcroot_path_intent intent)
{
	if (!g_on || r->err) return;
	struct layers l = current_view();
	if (r->base_fd == tawcroot_rootfs_fd) {
		if (l.up < 0) return;
	} else {
		const struct tawcroot_bind *b = 0;
		for (size_t i = 0; i < tawcroot_n_binds && !b; i++)
			if (tawcroot_binds[i].active &&
			    tawcroot_binds[i].src_fd == r->base_fd)
				b = &tawcroot_binds[i];
		if (!b || !b->overlay_root) return;
		TAWCROOT_PATH_SCRATCH_AUTO(scratch);
		long e = bind_rel(b, suffix, scratch->buf[0], SCRATCH);
		if (!e) e = tawc_str_copy(suffix, cap, scratch->buf[0]);
		if (e < 0) { r->err = e; return; }
		r->via = b;
		l = g_orig;
	}
	r->err = route(l, suffix, mode, intent, &r->base_fd);
}

long tawcroot_overlay_readlink(const struct tawcroot_bind *bind,
			       const char *rel, char *out, size_t cap)
{
	struct layers l = current_view();
	TAWCROOT_PATH_SCRATCH_AUTO(scratch);
	if (bind) {
		long e = bind_rel(bind, rel, scratch->buf[0], SCRATCH);
		if (e) return e;
		rel = scratch->buf[0];
		l = g_orig;
	}
	long n = tawc_readlinkat(l.up, rel, out, cap);
	if (n != TAWC_ENOENT && n != TAWC_ENOTDIR) return n;
	struct loc at;
	long e = locate(l, rel, 0, &at);
	if (e) return e;
	if (at.hidden) return at.err;
	return tawc_readlinkat(l.lo, rel, out, cap);
}

/* ---------------------------------------------------------------- */
/* Handler helpers                                                   */

long tawcroot_overlay_copy_up(int *fd, const char *rel)
{
	struct layers l;
	if (!layers_of(*fd, &l)) return 0;
	TAWCROOT_PATH_SCRATCH_AUTO(scratch);
	long e = strip_copy(scratch->buf[0], rel);
	if (e < 0) return e;
	e = copy_up(l, scratch->buf[0]);
	if (!e) *fd = l.up;
	return e;
}

long tawcroot_overlay_prepare_remove(int fd, const char *rel, int rmdir)
{
	struct layers l;
	if (!layers_of(fd, &l)) return 0;
	TAWCROOT_PATH_SCRATCH_AUTO(scratch);
	char *path = scratch->buf[0];
	long n = strip_copy(path, rel);
	if (n < 0) return n;
	struct loc at;
	long e = locate(l, path, 1, &at);
	if (e) return e;
	unsigned mode = at.up ? at.up : at.lo;
	if (!mode) return at.err;
	if (S_ISDIR(mode) && !rmdir) return TAWC_EISDIR;
	if (!S_ISDIR(mode) && (rmdir || rel[n])) return TAWC_ENOTDIR;
	if (rmdir) {
		e = check_empty(l, path, &at);
		if (e) return e;
	}
	if (at.lo) {
		e = whiteout(l, path);
		if (e) return e;
	}
	if (!at.up) return 1;
	if (rmdir) purge_whiteouts(l, path);
	return 0;
}

long tawcroot_overlay_prepare_rename(int *ofd, const char *orel, int *nfd,
				     const char *nrel, unsigned int flags)
{
	struct layers ol, nl;
	int oin = layers_of(*ofd, &ol), nin = layers_of(*nfd, &nl);
	if (!oin && !nin) return 0;
	TAWCROOT_PATH_SCRATCH_AUTO(scratch);
	char *op = scratch->buf[0], *np = scratch->buf[1];
	long e = strip_copy(op, orel);
	if (e >= 0) e = strip_copy(np, nrel);
	if (e < 0) return e;

	struct loc o = { 0 }, n = { 0 };
	if (oin) {
		e = locate(ol, op, 1, &o);
		if (e) return e;
		if (!o.up && !o.lo) return o.err;
	} else {
		long m = mode_at(*ofd, op);
		if (m < 0) return m;
		o.up = (unsigned)m;
	}
	if (nin) {
		e = locate(nl, np, 1, &n);
		if (e) return e;
	} else {
		long m = mode_at(*nfd, np);
		if (m > 0) n.up = (unsigned)m;
	}

	int odir = S_ISDIR(o.up ? o.up : o.lo);
	unsigned nmode = n.up ? n.up : n.lo;
	int ndir = S_ISDIR(nmode);
	if ((flags & RENAME_NOREPLACE) && nmode) return TAWC_EEXIST;
	if (oin && nin && nmode && ol.up == nl.up && tawc_streq(op, np)) return 1;
	/* As overlayfs without redirect_dir: moving a directory that has a
	 * base part would mean copying the whole subtree. mv(1) and friends
	 * fall back to doing that themselves on EXDEV. */
	if (odir && o.lo) return TAWC_EXDEV;
	if (flags & RENAME_EXCHANGE) {
		if (!nmode) return n.err ? n.err : TAWC_ENOENT;
		if (ndir && n.lo) return TAWC_EXDEV;
	} else if (nmode) {
		if (odir && !ndir) return TAWC_ENOTDIR;
		if (!odir && ndir) return TAWC_EISDIR;
		if (ndir && nin) {
			e = check_empty(nl, np, &n);
			if (e) return e;
		}
	}

	if (nin) {
		e = ensure_parents(nl, np);
		/* Whatever fails later, the target must still be there. */
		if (!e && !n.up && n.lo && ((flags & RENAME_EXCHANGE) || ndir))
			e = copy_up(nl, np);
		if (!e && n.lo && ((flags & RENAME_EXCHANGE) || ndir))
			e = whiteout(nl, np);
		if (e) return e;
		if (ndir && !(flags & RENAME_EXCHANGE)) purge_whiteouts(nl, np);
		*nfd = nl.up;
	}
	if (oin) {
		if (!o.up) e = copy_up(ol, op);
		if (!e && o.lo) e = whiteout(ol, op);
		if (e) return e;
		*ofd = ol.up;
	}
	return 0;
}

void tawcroot_overlay_replaced(int fd, const char *rel)
{
	struct layers l;
	if (!layers_of(fd, &l)) return;
	TAWCROOT_PATH_SCRATCH_AUTO(scratch);
	char *path = scratch->buf[0];
	struct loc at;
	if (strip_copy(path, rel) >= 0 && !locate(l, path, 1, &at) &&
	    at.up && at.lo)
		(void)whiteout(l, path);
}

/* The overlay copy of base host path `host`. With a whiteout the name
 * is gone or now means another file, so the base inode has no copy. */
static long twin_of(const char *host, size_t n, const char **rel)
{
	if (!host_is_base(host, n)) return 0;
	*rel = host_rel(host, g_lo_len);
	struct loc at;
	long e = locate(g_orig, *rel, 1, &at);
	if (!e && !at.lo) e = TAWC_ENOENT;
	if (!e && !at.up) e = copy_up(g_orig, *rel);
	return e ? e : 1;
}

/* The copy became an emulated hardlink: its data is in the link store. */
static int hardlink_token(const char *rel, char *tok)
{
	return tawcroot_store_link_fd >= 0 && *rel &&
	       tawcroot_link_leaf_token(g_orig.up, rel, tok,
					TAWCROOT_LINK_TOKEN_MAX) == 1;
}

long tawcroot_overlay_relocate(char *host, size_t cap)
{
	const char *rel;
	long e = twin_of(host, tawc_strlen(host), &rel);
	if (e <= 0) return e;
	TAWCROOT_PATH_SCRATCH_AUTO(scratch);
	char *out = scratch->buf[0];
	size_t n = 0;
	e = tawc_str_append(out, SCRATCH, &n, tawcroot_overlay_upper_host);
	if (!e) e = tawc_str_append(out, SCRATCH, &n, "/");
	if (!e) e = tawc_str_append(out, SCRATCH, &n, rel);
	if (!e) e = tawc_str_copy(host, cap, out);
	return e < 0 ? e : 1;
}

long tawcroot_overlay_fd_twin(int fd)
{
	if (!g_on) return 0;
	TAWCROOT_PATH_SCRATCH_AUTO(scratch);
	char *host = scratch->buf[0];
	long n = tawcroot_proc_fd_to_host_path(fd, host, SCRATCH);
	if (n <= 0) return 0;
	const char *rel;
	long e = twin_of(host, (size_t)n, &rel);
	if (e <= 0) return e;
	char tok[TAWCROOT_LINK_TOKEN_MAX];
	int up = g_orig.up;
	if (hardlink_token(rel, tok)) { up = tawcroot_store_link_fd; rel = tok; }
	return tawc_openat(up, *rel ? rel : ".",
			   O_PATH | O_NOFOLLOW | O_CLOEXEC, 0);
}

long tawcroot_overlay_redirect_host(tawcroot_path_result *r,
				    const char *host, size_t n,
				    char *suffix, size_t cap)
{
	if (!g_on) return 0;
	const char *rel;
	long e = twin_of(host, n, &rel);
	if (e <= 0) return e;
	char tok[TAWCROOT_LINK_TOKEN_MAX];
	int up = g_orig.up;
	if (hardlink_token(rel, tok)) { up = tawcroot_store_link_fd; rel = tok; }
	e = tawc_str_copy(suffix, cap, rel);
	if (e < 0) return e;
	r->base_fd = up;
	return 1;
}

/* ---------------------------------------------------------------- */
/* Setup                                                             */

long tawcroot_overlay_enter(char *host, size_t cap, size_t *n,
			    int *base_fd, int *upper_fd)
{
	size_t root = tawcroot_overlay_host_root(host, *n);
	if (!root) return 0;
	TAWCROOT_PATH_SCRATCH_AUTO(scratch);
	char *rel = scratch->buf[0], *out = scratch->buf[1];
	long e = tawc_str_copy(rel, SCRATCH, host_rel(host, root));
	if (e < 0) return e;

	int lo = g_orig.lo, up = g_orig.up;
	if (*rel) {
		struct loc at;
		e = locate(g_orig, rel, 1, &at);
		if (e) return e;
		if (!S_ISDIR(at.lo))
			return host_is_base(host, *n) ? TAWC_ENOENT : 0;
		e = copy_up(g_orig, rel);
		if (e) return e;
		int *slot[2] = { &lo, &up };
		for (int i = 0; i < 2; i++) {
			long fd = tawc_openat(*slot[i], rel, O_PATH |
					      O_DIRECTORY | O_CLOEXEC, 0);
			if (fd < 0) return fd;
			long rs = tawcroot_fd_reserve((int)fd);
			if (rs < 0) { tawc_close((int)fd); return rs; }
			*slot[i] = (int)rs;
		}
	}
	size_t pos = 0;
	e = tawc_str_append(out, SCRATCH, &pos, tawcroot_overlay_base_host);
	if (!e && *rel) e = tawc_str_append(out, SCRATCH, &pos, "/");
	if (!e) e = tawc_str_append(out, SCRATCH, &pos, rel);
	if (!e) e = tawc_str_copy(host, cap, out);
	if (e < 0) return e;
	*n = pos;
	*base_fd = lo;
	*upper_fd = up;
	return 1;
}

/* Remove copies left by killed processes; report whether anything else
 * is in the overlay. */
static int sweep_overlay(void)
{
	long dir = open_dir(g_orig.up, "");
	if (dir < 0) return 1;
	TAWCROOT_PATH_SCRATCH_AUTO(scratch);
	char *buf = scratch->buf[0];
	int used = 0;
	long n;
	while ((n = tawc_getdents64((int)dir, buf, SCRATCH)) > 0) {
		for (long off = 0; off < n; ) {
			unsigned short reclen;
			memcpy(&reclen, buf + off + D_RECLEN, sizeof reclen);
			const char *name = buf + off + D_NAME;
			off += reclen;
			if (is_dots(name)) continue;
			used = 1;
			if (!tawc_starts_with(name, TMP_PREFIX)) continue;
			long pid = 0;
			for (const char *p = name + sizeof TMP_PREFIX - 1;
			     *p >= '0' && *p <= '9'; p++)
				pid = pid * 10 + (*p - '0');
			if (pid > 0 && TAWC_RAW(__NR_kill, pid, 0, 0, 0, 0, 0) ==
					       TAWC_ESRCH)
				(void)TAWC_RAW(TAWC_SYS_unlinkat, dir,
					       (long)name, 0, 0, 0, 0);
		}
	}
	tawc_close((int)dir);
	return used;
}

static long open_layer(const char *host, char *canon, size_t *len, int *fd)
{
	long f = tawc_openat(AT_FDCWD, host, O_PATH | O_DIRECTORY | O_CLOEXEC, 0);
	if (f < 0) return f;
	long n = tawcroot_proc_fd_to_host_path((int)f, canon, 4096);
	long rs = n < 0 ? n : n == 1 ? TAWC_EINVAL : tawcroot_fd_reserve((int)f);
	if (rs < 0) { tawc_close((int)f); return rs; }
	*len = (size_t)n;
	*fd = (int)rs;
	return 0;
}

long tawcroot_overlay_init(const char *base_host, const char *upper_host,
			   int session_start)
{
	tawcroot_overlay_reset();
	if (!base_host || !upper_host || upper_host[0] != '/') return TAWC_EINVAL;
	long e = open_layer(upper_host, tawcroot_overlay_upper_host, &g_up_len,
			    &g_orig.up);
	if (!e) e = open_layer(base_host, tawcroot_overlay_base_host, &g_lo_len,
			       &g_orig.lo);
	/* Nested layers would show one inside the other. */
	if (!e && (covers(tawcroot_overlay_upper_host, g_up_len,
			  tawcroot_overlay_base_host, g_lo_len) ||
		   covers(tawcroot_overlay_base_host, g_lo_len,
			  tawcroot_overlay_upper_host, g_up_len)))
		e = TAWC_EINVAL;
	if (e) { tawcroot_overlay_reset(); return e; }
	g_on = 1;

	if (session_start && !sweep_overlay()) {
		long m = mode_at(g_orig.lo, "");
		if (m > 0)
			(void)TAWC_RAW(TAWC_SYS_fchmodat, g_orig.up, (long)".",
				       (m & 07777) | 0700, 0, 0, 0);
	}
	int lo, up;
	e = tawcroot_overlay_enter(tawcroot_rootfs_host_path,
				   sizeof tawcroot_rootfs_host_path,
				   &tawcroot_rootfs_host_path_len, &lo, &up);
	if (e < 0) return e;
	if (e) {
		tawcroot_rootfs_fd = lo;
		tawcroot_overlay_fd = up;
	}
	return 0;
}

void tawcroot_overlay_reset(void)
{
	g_on = 0;
	g_orig.lo = g_orig.up = -1;
	g_lo_len = g_up_len = 0;
	tawcroot_overlay_fd = -1;
	tawcroot_overlay_base_host[0] = tawcroot_overlay_upper_host[0] = 0;
	memset(g_listing, 0, sizeof g_listing);
}
