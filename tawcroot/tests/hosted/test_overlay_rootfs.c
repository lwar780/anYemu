/* Copy-on-write rootfs view (`--overlay`, overlay.h) through the real
 * syscall handlers.
 *
 * Every test runs between ov_setup and ov_teardown, and ov_teardown
 * asserts that the base tree is unchanged: contents, modes, owners, link
 * counts, inode numbers and ctimes, so a metadata write that was undone
 * again shows up as well.
 */

#include <cleat/test.h>

#include <dirent.h>
#include <fcntl.h>
#include <ftw.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <sys/xattr.h>
#include <unistd.h>
#include <linux/fs.h>

#include "hosted.h"
#include "../integration/rootfs_helpers.h"

#include "errno_neg.h"
#include "exec_state.h"
#include "fdtab.h"
#include "linkstore.h"
#include "overlay.h"
#include "path.h"
#include "pathcache.h"
#include "sysnr.h"

/* ----- fixture ----------------------------------------------------- */

typedef struct {
	th_view  v;
	char     up[4200];      /* overlay directory */
	char     store[4200];   /* link store / path cache, if used */
	uint64_t base_sum;
} ov_view;

static uint64_t g_sum;

static void mix(const void *p, size_t n)
{
	for (const unsigned char *c = p; n--; c++)
		g_sum = (g_sum ^ *c) * 0x100000001b3ull;
}

static int sum_one(const char *path, const struct stat *st, int type,
		   struct FTW *ftw)
{
	(void)type; (void)ftw;
	mix(path, strlen(path));
	mix(&st->st_mode, sizeof st->st_mode);
	mix(&st->st_ino, sizeof st->st_ino);
	mix(&st->st_uid, sizeof st->st_uid);
	mix(&st->st_nlink, sizeof st->st_nlink);
	mix(&st->st_size, sizeof st->st_size);
	mix(&st->st_ctim.tv_sec, sizeof st->st_ctim.tv_sec);
	mix(&st->st_ctim.tv_nsec, sizeof st->st_ctim.tv_nsec);
	return 0;
}

static uint64_t tree_sum(const char *root)
{
	g_sum = 0xcbf29ce484222325ull;
	nftw(root, sum_one, 16, FTW_PHYS);
	return g_sum;
}

static void put(const char *root, const char *rel, const char *text)
{
	char p[4400];
	snprintf(p, sizeof p, "%s/%s", root, rel);
	rh_write_text(p, text);
}

static void put_dir(const char *root, const char *rel)
{
	char p[4400];
	snprintf(p, sizeof p, "%s/%s", root, rel);
	rh_mkdir_p(p, 0755);
}

/* Base, on top of the th_setup tree:
 *   etc/conf (0640) "base-conf"   etc/link -> conf   etc/sub/ (empty)
 *   data/{a,b,c}                  data/deep/x        */
static void ov_setup_impl(TestCtx *test_ctx, ov_view *o, const char *tag)
{
	memset(o, 0, sizeof *o);
	th_setup(&o->v, tag);
	const char *r = o->v.root;
	char p[4400];
	put(r, "etc/conf", "base-conf");
	snprintf(p, sizeof p, "%s/etc/conf", r);
	test_int_eq(chmod(p, 0640), 0);
	snprintf(p, sizeof p, "%s/etc/link", r);
	test_int_eq(symlink("conf", p), 0);
	put_dir(r, "data/deep");
	put(r, "data/a", "A");
	put(r, "data/b", "B");
	put(r, "data/c", "C");
	put(r, "data/deep/x", "X");

	snprintf(o->up, sizeof o->up, "%s-overlay", r);
	snprintf(o->store, sizeof o->store, "%s-store", r);
	rh_rmrf(o->up);
	rh_rmrf(o->store);
	test_int_eq(mkdir(o->up, 0755), 0);
	o->base_sum = tree_sum(r);
	test_int_eq(tawcroot_overlay_init(r, o->up, 1), 0);
	tawcroot_path_memoize_well_known();
}
#define ov_setup(o, tag) ov_setup_impl(test_ctx, (o), (tag))

static void ov_teardown_impl(TestCtx *test_ctx, ov_view *o)
{
	test_true(tree_sum(o->v.root) == o->base_sum);
	/* No half-made copies left behind. */
	DIR *d = opendir(o->up);
	test_nonnull(d);
	for (struct dirent *e; d && (e = readdir(d)); )
		test_true(strncmp(e->d_name, ".wh..wh.", 8) != 0);
	if (d) closedir(d);
	tawcroot_pathcache_init(NULL);
	th_teardown(&o->v);
	rh_rmrf(o->up);
	rh_rmrf(o->store);
	char pc[4300];
	snprintf(pc, sizeof pc, "%s-pathcache", o->store);
	unlink(pc);
}
#define ov_teardown(o) ov_teardown_impl(test_ctx, (o))

/* ----- guest-side shorthands --------------------------------------- */

#define g_open(path, flags, mode) \
	th_sys(TAWC_SYS_openat, AT_FDCWD, path, (flags) | O_CLOEXEC, mode, 0, 0)
#define g_stat(path, st) \
	th_sys(TAWC_SYS_fstatat, AT_FDCWD, path, st, 0, 0, 0)
#define g_lstat(path, st) \
	th_sys(TAWC_SYS_fstatat, AT_FDCWD, path, st, AT_SYMLINK_NOFOLLOW, 0, 0)
#define g_unlink(path) th_sys(TAWC_SYS_unlinkat, AT_FDCWD, path, 0, 0, 0, 0)
#define g_rmdir(path) \
	th_sys(TAWC_SYS_unlinkat, AT_FDCWD, path, AT_REMOVEDIR, 0, 0, 0)
#define g_mkdir(path) th_sys(TAWC_SYS_mkdirat, AT_FDCWD, path, 0755, 0, 0, 0)
#define g_rename(a, b, fl) \
	th_sys(TAWC_SYS_renameat2, AT_FDCWD, a, AT_FDCWD, b, fl, 0)

/* Contents of guest file `path`; "!<errno>" when it can't be opened. */
static const char *g_read_impl(TestCtx *test_ctx, const char *path)
{
	static char buf[256];
	long fd = g_open(path, O_RDONLY, 0);
	if (fd < 0) {
		snprintf(buf, sizeof buf, "!%ld", -fd);
		return buf;
	}
	ssize_t n = read((int)fd, buf, sizeof buf - 1);
	close((int)fd);
	buf[n > 0 ? n : 0] = 0;
	return buf;
}
#define g_read(path) g_read_impl(test_ctx, path)

static void g_write_impl(TestCtx *test_ctx, const char *path, const char *text,
			 int flags)
{
	long fd = g_open(path, O_WRONLY | flags, 0644);
	test_true(fd >= 0);
	if (fd < 0) return;
	test_int_eq(write((int)fd, text, strlen(text)), (long)strlen(text));
	close((int)fd);
}
#define g_write(path, text, flags) g_write_impl(test_ctx, path, text, flags)

/* Host-side view of a layer file: mode, or 0 if it does not exist. */
static unsigned host_mode(const char *root, const char *rel)
{
	char p[4400];
	struct stat st;
	snprintf(p, sizeof p, "%s/%s", root, rel);
	return lstat(p, &st) ? 0 : st.st_mode;
}

/* Rest of a directory listing as "name name ...", sorted. Duplicates
 * stay visible. `cap` is the getdents buffer size. */
static int cmp_str(const void *a, const void *b)
{
	return strcmp(*(char *const *)a, *(char *const *)b);
}

static const char *g_list_fd_impl(TestCtx *test_ctx, long fd, size_t cap)
{
	static char out[4096];
	static char names[256][64];
	char *sorted[256];
	int cnt = 0;
	_Alignas(8) char buf[4096];
	long n;
	while ((n = th_sys(TAWC_SYS_getdents64, fd, buf, cap, 0, 0, 0)) > 0) {
		for (long off = 0; off < n; ) {
			unsigned short reclen;
			memcpy(&reclen, buf + off + 16, sizeof reclen);
			if (cnt < 256)
				snprintf(names[cnt++], 64, "%s", buf + off + 19);
			off += reclen;
		}
	}
	test_int_eq(n, 0);
	for (int i = 0; i < cnt; i++) sorted[i] = names[i];
	qsort(sorted, (size_t)cnt, sizeof sorted[0], cmp_str);
	out[0] = 0;
	for (int i = 0; i < cnt; i++) {
		if (i) strcat(out, " ");
		strcat(out, sorted[i]);
	}
	return out;
}
#define g_list_fd(fd, cap) g_list_fd_impl(test_ctx, fd, cap)

static const char *g_list_impl(TestCtx *test_ctx, const char *path)
{
	long fd = g_open(path, O_RDONLY | O_DIRECTORY, 0);
	test_true(fd >= 0);
	const char *r = g_list_fd(fd, 4096);
	close((int)fd);
	return r;
}
#define g_list(path) g_list_impl(test_ctx, path)

/* ----- lookup ------------------------------------------------------ */

test(overlay_reads_base_without_touching_the_overlay)
{
	ov_view o;
	ov_setup(&o, "ov-read");
	uint64_t before = tree_sum(o.up);

	struct stat st;
	test_str_eq(g_read("/etc/conf"), "base-conf");
	test_str_eq(g_read("/etc/link"), "base-conf");
	test_str_eq(g_read("/lib/probe.so"), "fake-lib\n");
	test_int_eq(g_stat("/etc/conf", &st), 0);
	test_int_eq(st.st_mode & 0777, 0640);
	test_int_eq(g_lstat("/etc/link", &st), 0);
	test_true(S_ISLNK(st.st_mode));
	test_int_eq(g_stat("/nope", &st), TAWC_ENOENT);
	test_int_eq(g_stat("/etc/conf/x", &st), TAWC_ENOTDIR);
	test_int_eq(g_stat("/", &st), 0);
	test_int_eq(th_sys(TAWC_SYS_faccessat, AT_FDCWD, "/etc/conf", R_OK, 0, 0, 0), 0);
	/* Asking for write access is not writing. */
	test_int_eq(th_sys(TAWC_SYS_faccessat, AT_FDCWD, "/etc/conf", W_OK, 0, 0, 0), 0);
	test_int_eq(th_sys(TAWC_SYS_faccessat, AT_FDCWD, "/nope", W_OK, 0, 0, 0), TAWC_ENOENT);
	char buf[64] = { 0 };
	test_int_eq(th_sys(TAWC_SYS_readlinkat, AT_FDCWD, "/etc/link", buf, 63, 0, 0), 4);
	test_str_eq(buf, "conf");
	test_str_eq(g_list("/data"), ". .. a b c deep");
	/* Failing calls must not materialize parents either. */
	test_int_eq(g_open("/data/nope", O_WRONLY, 0), TAWC_ENOENT);
	test_int_eq(g_unlink("/data/nope"), TAWC_ENOENT);
	test_int_eq(g_mkdir("/data"), TAWC_EEXIST);
	test_int_eq(g_open("/etc/conf", O_WRONLY | O_CREAT | O_EXCL, 0644), TAWC_EEXIST);
	test_int_eq(g_open("/no/such/dir/f", O_WRONLY | O_CREAT, 0644), TAWC_ENOENT);
	test_int_eq(g_open("/etc/conf/f", O_WRONLY | O_CREAT, 0644), TAWC_ENOTDIR);

	test_true(tree_sum(o.up) == before);
	ov_teardown(&o);
}

/* ----- create and write -------------------------------------------- */

test(overlay_create_lands_in_overlay)
{
	ov_view o;
	ov_setup(&o, "ov-create");
	mode_t um = umask(022);

	g_write("/data/deep/new", "hello", O_CREAT);
	test_str_eq(g_read("/data/deep/new"), "hello");
	test_true(S_ISREG(host_mode(o.up, "data/deep/new")));
	test_int_eq(host_mode(o.v.root, "data/deep/new"), 0);
	/* Parents only, not their contents. */
	test_int_eq(host_mode(o.up, "data"), host_mode(o.v.root, "data"));
	test_int_eq(host_mode(o.up, "data/a"), 0);
	test_int_eq(host_mode(o.up, "data/deep/x"), 0);
	test_str_eq(g_read("/data/deep/x"), "X");

	/* Through a base symlink to a directory. */
	g_write("/lib/new.so", "so", O_CREAT | O_EXCL);
	test_true(S_ISREG(host_mode(o.up, "usr/lib/new.so")));

	test_int_eq(g_mkdir("/data/dir"), 0);
	test_int_eq(g_mkdir("/data/dir"), TAWC_EEXIST);
	test_true(S_ISDIR(host_mode(o.up, "data/dir")));
	g_write("/data/dir/f", "1", O_CREAT);
	test_int_eq(g_rmdir("/data/dir"), TAWC_ENOTEMPTY);

	umask(um);
	ov_teardown(&o);
}

test(overlay_open_for_write_copies_up)
{
	ov_view o;
	ov_setup(&o, "ov-write");
	struct stat base, st;
	char p[4400];
	snprintf(p, sizeof p, "%s/etc/conf", o.v.root);
	test_int_eq(stat(p, &base), 0);

	long rd = g_open("/etc/conf", O_RDONLY, 0);
	/* The copy keeps mode and times; no write has happened yet. */
	long fd = g_open("/etc/conf", O_RDWR, 0);
	test_true(fd >= 0);
	test_int_eq(fstat((int)fd, &st), 0);
	test_int_eq(st.st_mode, base.st_mode);
	test_int_eq(st.st_size, base.st_size);
	test_true(st.st_mtim.tv_sec == base.st_mtim.tv_sec &&
		  st.st_mtim.tv_nsec == base.st_mtim.tv_nsec);
	test_int_eq(pwrite((int)fd, "OVER", 4, 0), 4);
	close((int)fd);
	test_str_eq(g_read("/etc/conf"), "OVER-conf");
	test_str_eq(g_read("/etc/link"), "OVER-conf");
	/* As with overlayfs, an fd opened before the copy stays on the base. */
	char buf[16] = { 0 };
	test_int_eq(read((int)rd, buf, 15), 9);
	test_str_eq(buf, "base-conf");
	close((int)rd);

	g_write("/data/a", "+", O_APPEND);
	test_str_eq(g_read("/data/a"), "A+");
	g_write("/data/b", "new", O_TRUNC);
	test_str_eq(g_read("/data/b"), "new");
	/* O_CREAT on an existing base file keeps its contents. */
	g_write("/data/c", "c", O_CREAT);
	test_str_eq(g_read("/data/c"), "c");
	test_int_eq(th_sys(TAWC_SYS_truncate, "/data/deep/x", 0, 0, 0, 0, 0), 0);
	test_str_eq(g_read("/data/deep/x"), "");
	/* Symlink leaf: the target is written, the link stays in the base. */
	test_int_eq(host_mode(o.up, "etc/link"), 0);
	ov_teardown(&o);
}

test(overlay_copies_large_files_whole)
{
	ov_view o;
	ov_setup(&o, "ov-large");
	enum { SIZE = 3 * 1024 * 1024 + 17 };
	unsigned char *data = malloc(SIZE), *got = malloc(SIZE);
	for (size_t i = 0; i < SIZE; i++) data[i] = (unsigned char)(i * 31 + (i >> 12));
	char p[4400];
	snprintf(p, sizeof p, "%s/data/big", o.v.root);
	int h = open(p, O_WRONLY | O_CREAT | O_CLOEXEC, 0644);
	test_int_eq(write(h, data, SIZE), SIZE);
	close(h);
	o.base_sum = tree_sum(o.v.root);

	long fd = g_open("/data/big", O_RDWR, 0);
	test_true(fd >= 0);
	test_int_eq(pread((int)fd, got, SIZE, 0), SIZE);
	test_int_eq(memcmp(data, got, SIZE), 0);
	close((int)fd);
	free(data);
	free(got);
	ov_teardown(&o);
}

test(overlay_creates_below_read_only_base_directory)
{
	ov_view o;
	ov_setup(&o, "ov-rodir");
	char p[4400];
	snprintf(p, sizeof p, "%s/data/deep", o.v.root);
	test_int_eq(chmod(p, 0555), 0);
	o.base_sum = tree_sum(o.v.root);
	/* chmod of the file needs a copy inside a copied 0555 directory. */
	test_int_eq(th_sys(TAWC_SYS_fchmodat, AT_FDCWD, "/data/deep/x", 0600, 0, 0, 0), 0);
	test_int_eq(host_mode(o.up, "data/deep/x") & 07777, 0600);
	test_int_eq(host_mode(o.up, "data/deep") & 07777, 0555);
	snprintf(p, sizeof p, "%s/data/deep", o.up);
	chmod(p, 0755);
	snprintf(p, sizeof p, "%s/data/deep", o.v.root);
	test_int_eq(host_mode(o.v.root, "data/deep") & 07777, 0555);
	ov_teardown(&o);
	chmod(p, 0755);
	rh_rmrf(o.v.root);
}

/* ----- metadata ---------------------------------------------------- */

test(overlay_metadata_changes_copy_up)
{
	ov_view o;
	ov_setup(&o, "ov-meta");
	struct stat st;

	test_int_eq(th_sys(TAWC_SYS_fchmodat, AT_FDCWD, "/etc/conf", 0600, 0, 0, 0), 0);
	test_int_eq(g_stat("/etc/conf", &st), 0);
	test_int_eq(st.st_mode & 07777, 0600);
	test_str_eq(g_read("/etc/conf"), "base-conf");
	test_int_eq(host_mode(o.up, "etc/conf") & 07777, 0600);

	/* A directory: only itself, the contents still merge. */
	test_int_eq(th_sys(TAWC_SYS_fchmodat, AT_FDCWD, "/data", 0711, 0, 0, 0), 0);
	test_int_eq(g_stat("/data", &st), 0);
	test_int_eq(st.st_mode & 07777, 0711);
	test_str_eq(g_list("/data"), ". .. a b c deep");
	test_int_eq(host_mode(o.up, "data/a"), 0);

	struct timespec ts[2] = { { 1000, 0 }, { 2000, 0 } };
	test_int_eq(th_sys(TAWC_SYS_utimensat, AT_FDCWD, "/data/a", ts, 0, 0, 0), 0);
	test_int_eq(g_stat("/data/a", &st), 0);
	test_int_eq(st.st_mtim.tv_sec, 2000);

	/* The link itself, copied as a link. */
	test_int_eq(th_sys(TAWC_SYS_utimensat, AT_FDCWD, "/etc/link", ts,
			   AT_SYMLINK_NOFOLLOW, 0, 0), 0);
	test_true(S_ISLNK(host_mode(o.up, "etc/link")));
	test_str_eq(g_read("/etc/link"), "base-conf");

	test_int_eq(th_sys(TAWC_SYS_fchownat, AT_FDCWD, "/data/b", getuid(),
			   getgid(), 0, 0), 0);
	test_true(S_ISREG(host_mode(o.up, "data/b")));

	long rv = th_sys(TAWC_SYS_setxattr, "/data/c", "user.t", "v", 1, 0, 0);
	test_true(rv == 0 || rv == TAWC_EOPNOTSUPP);
	test_true(S_ISREG(host_mode(o.up, "data/c")));
	ov_teardown(&o);
}

/* The same through descriptors, which bypass path translation. */
test(overlay_fd_metadata_never_reaches_the_base)
{
	ov_view o;
	ov_setup(&o, "ov-fd");
	test_int_eq(tawcroot_path_add_bind("/proc", "/proc", 0), 0);
	struct stat st;
	struct timespec ts[2] = { { 1000, 0 }, { 2000, 0 } };

	long fd = g_open("/data/a", O_RDONLY, 0);
	test_int_eq(th_sys(TAWC_SYS_fchmod, fd, 0600, 0, 0, 0, 0), 0);
	test_int_eq(th_sys(TAWC_SYS_utimensat, fd, NULL, ts, 0, 0, 0), 0);
	test_int_eq(th_sys(TAWC_SYS_fchown, fd, getuid(), getgid(), 0, 0, 0), 0);
	(void)th_sys(TAWC_SYS_fsetxattr, fd, "user.t", "v", 1, 0, 0);
	test_int_eq(g_stat("/data/a", &st), 0);
	test_int_eq(st.st_mode & 07777, 0600);
	test_int_eq(st.st_mtim.tv_sec, 2000);
	close((int)fd);

	/* Reopening a read-only fd for writing. */
	char link[64];
	fd = g_open("/data/b", O_RDONLY, 0);
	snprintf(link, sizeof link, "/proc/self/fd/%ld", fd);
	g_write(link, "x", 0);
	test_str_eq(g_read("/data/b"), "x");
	close((int)fd);
	fd = g_open("/data/c", O_PATH, 0);
	snprintf(link, sizeof link, "/proc/self/fd/%ld", fd);
	test_int_eq(th_sys(TAWC_SYS_fchmodat, AT_FDCWD, link, 0600, 0, 0, 0), 0);
	test_int_eq(host_mode(o.up, "data/c") & 07777, 0600);
	close((int)fd);

	/* An fd of a removed or replaced base file has nothing to change. */
	fd = g_open("/etc/conf", O_RDONLY, 0);
	g_write("/etc/tmp", "other", O_CREAT);
	test_int_eq(g_rename("/etc/tmp", "/etc/conf", 0), 0);
	test_int_eq(th_sys(TAWC_SYS_fchmod, fd, 0777, 0, 0, 0, 0), 0);
	test_true((host_mode(o.up, "etc/conf") & 07777) != 0777);
	test_int_eq(g_unlink("/etc/conf"), 0);
	test_int_eq(th_sys(TAWC_SYS_fchmod, fd, 0777, 0, 0, 0, 0), 0);
	test_int_eq(g_stat("/etc/conf", &st), TAWC_ENOENT);
	snprintf(link, sizeof link, "/proc/self/fd/%ld", fd);
	test_int_eq(g_open(link, O_RDWR, 0), TAWC_ENOENT);
	close((int)fd);

	/* cwd is a base directory; names below it still merge. */
	test_int_eq(th_sys(TAWC_SYS_chdir, "/data/deep", 0, 0, 0, 0, 0), 0);
	g_write("/proc/self/cwd/via-cwd", "1", O_CREAT);
	test_str_eq(g_read("/data/deep/via-cwd"), "1");
	test_str_eq(g_read("via-cwd"), "1");
	test_str_eq(g_read("/proc/self/cwd/via-cwd"), "1");
	ov_teardown(&o);
}

/* ----- remove ------------------------------------------------------ */

test(overlay_unlink_base_file_makes_whiteout)
{
	ov_view o;
	ov_setup(&o, "ov-unlink");
	struct stat st;
	char buf[8];

	test_int_eq(g_unlink("/data/a"), 0);
	test_int_eq(host_mode(o.up, "data/.wh.a") & S_IFMT, S_IFREG);
	test_int_eq(g_stat("/data/a", &st), TAWC_ENOENT);
	test_int_eq(g_lstat("/data/a", &st), TAWC_ENOENT);
	test_int_eq(g_open("/data/a", O_RDONLY, 0), TAWC_ENOENT);
	test_int_eq(g_open("/data/a", O_RDWR, 0), TAWC_ENOENT);
	test_int_eq(g_unlink("/data/a"), TAWC_ENOENT);
	test_int_eq(th_sys(TAWC_SYS_faccessat, AT_FDCWD, "/data/a", F_OK, 0, 0, 0), TAWC_ENOENT);
	test_str_eq(g_list("/data"), ". .. b c deep");

	/* A symlink goes away, not its target. */
	test_int_eq(g_unlink("/etc/link"), 0);
	test_int_eq(th_sys(TAWC_SYS_readlinkat, AT_FDCWD, "/etc/link", buf, 8, 0, 0), TAWC_ENOENT);
	test_str_eq(g_read("/etc/conf"), "base-conf");

	/* Copied up first: the base entry must not come back. */
	g_write("/data/b", "x", 0);
	test_int_eq(g_unlink("/data/b"), 0);
	test_int_eq(g_stat("/data/b", &st), TAWC_ENOENT);

	/* Overlay-only files need no whiteout. */
	g_write("/data/n", "x", O_CREAT);
	test_int_eq(g_unlink("/data/n"), 0);
	test_int_eq(host_mode(o.up, "data/.wh.n"), 0);

	/* Recreate, twice. */
	for (int i = 0; i < 2; i++) {
		g_write("/data/a", "again", O_CREAT | O_EXCL);
		test_str_eq(g_read("/data/a"), "again");
		test_str_eq(g_list("/data"), ". .. a c deep");
		test_int_eq(g_unlink("/data/a"), 0);
		test_int_eq(g_stat("/data/a", &st), TAWC_ENOENT);
	}

	test_int_eq(g_unlink("/data/deep"), TAWC_EISDIR);
	test_int_eq(g_rmdir("/data/c"), TAWC_ENOTDIR);
	ov_teardown(&o);
}

test(overlay_whiteout_names_are_reserved)
{
	ov_view o;
	ov_setup(&o, "ov-wh");
	struct stat st;
	test_int_eq(g_unlink("/data/a"), 0);
	test_int_eq(g_stat("/data/.wh.a", &st), TAWC_ENOENT);
	test_int_eq(g_open("/data/.wh.a", O_RDONLY, 0), TAWC_ENOENT);
	test_int_eq(g_unlink("/data/.wh.a"), TAWC_ENOENT);
	test_int_eq(g_open("/data/.wh.b", O_WRONLY | O_CREAT, 0644), TAWC_EPERM);
	test_int_eq(g_mkdir("/data/.wh.b"), TAWC_EPERM);
	test_int_eq(g_rename("/data/b", "/data/.wh.c", 0), TAWC_EPERM);
	test_str_eq(g_read("/data/b"), "B");
	/* Only the exact prefix. */
	g_write("/data/.what", "ok", O_CREAT);
	test_str_eq(g_list("/data"), ". .. .what b c deep");
	ov_teardown(&o);
}

test(overlay_rmdir_and_opaque_mkdir)
{
	ov_view o;
	ov_setup(&o, "ov-rmdir");
	struct stat st;

	test_int_eq(g_rmdir("/data/deep"), TAWC_ENOTEMPTY);
	test_str_eq(g_read("/data/deep/x"), "X");
	test_int_eq(g_rmdir("/etc/sub"), 0);
	test_int_eq(g_stat("/etc/sub", &st), TAWC_ENOENT);
	test_int_eq(g_stat("/etc/sub/x", &st), TAWC_ENOENT);
	test_int_eq(g_open("/etc/sub/x", O_WRONLY | O_CREAT, 0644), TAWC_ENOENT);

	/* Emptied by whiteouts, then removed and made again: empty. */
	test_int_eq(g_unlink("/data/deep/x"), 0);
	test_str_eq(g_list("/data/deep"), ". ..");
	test_int_eq(g_rmdir("/data/deep"), 0);
	test_str_eq(g_list("/data"), ". .. a b c");
	test_int_eq(g_mkdir("/data/deep"), 0);
	test_str_eq(g_list("/data/deep"), ". ..");
	test_int_eq(g_stat("/data/deep/x", &st), TAWC_ENOENT);
	g_write("/data/deep/x", "new", O_CREAT);
	test_str_eq(g_read("/data/deep/x"), "new");
	test_int_eq(g_unlink("/data/deep/x"), 0);
	test_int_eq(g_rmdir("/data/deep"), 0);
	test_int_eq(g_stat("/data/deep", &st), TAWC_ENOENT);
	ov_teardown(&o);
}

/* ----- directory listing ------------------------------------------- */

test(overlay_readdir_merges_layers)
{
	ov_view o;
	ov_setup(&o, "ov-list");

	/* Opened while the directory is only in the base. */
	long early = g_open("/data", O_RDONLY | O_DIRECTORY, 0);
	g_write("/data/n1", "1", O_CREAT);
	g_write("/data/n2", "2", O_CREAT);
	g_write("/data/b", "B2", O_TRUNC);
	test_int_eq(g_unlink("/data/c"), 0);

	const char *want = ". .. a b deep n1 n2";
	test_str_eq(g_list("/data"), want);
	test_str_eq(g_list_fd(early, 4096), want);
	/* At the end it stays there, and a rewind starts over. */
	test_str_eq(g_list_fd(early, 4096), "");
	test_int_eq(lseek((int)early, 0, SEEK_SET), 0);
	test_str_eq(g_list_fd(early, 4096), want);
	close((int)early);

	/* One entry per call. */
	long fd = g_open("/data", O_RDONLY | O_DIRECTORY, 0);
	test_str_eq(g_list_fd(fd, 40), want);
	close((int)fd);

	/* The root itself. */
	g_write("/rootfile", "r", O_CREAT);
	test_int_eq(g_unlink("/lib"), 0);
	test_str_eq(g_list("/"), ". .. data etc rootfile run tmp usr");
	ov_teardown(&o);
}

/* fts (rm -r, find) checks that a directory is still the one it entered,
 * by device and inode; a copy into the overlay must not change that. */
test(overlay_directory_identity_survives_copy_up)
{
	ov_view o;
	ov_setup(&o, "ov-ino");
	test_int_eq(tawcroot_path_add_bind("/proc", "/proc", 0), 0);
	struct stat a, b;
	struct statx sx;
	test_int_eq(g_stat("/data/deep", &a), 0);
	long early = g_open("/data/deep", O_RDONLY | O_DIRECTORY, 0);
	g_write("/data/deep/n", "n", O_CREAT);
	test_true(S_ISDIR(host_mode(o.up, "data/deep")));

#define same_dir() test_true(a.st_ino == b.st_ino && a.st_dev == b.st_dev)
	test_int_eq(g_stat("/data/deep", &b), 0);
	same_dir();
	test_int_eq(th_sys(TAWC_SYS_fstat, early, &b, 0, 0, 0, 0), 0);
	same_dir();
	long late = g_open("/data/deep", O_RDONLY | O_DIRECTORY, 0);
	test_int_eq(th_sys(TAWC_SYS_fstat, late, &b, 0, 0, 0, 0), 0);
	same_dir();
	test_int_eq(th_sys(TAWC_SYS_fstatat, late, "", &b, AT_EMPTY_PATH, 0, 0), 0);
	same_dir();
	char link[64];
	snprintf(link, sizeof link, "/proc/self/fd/%ld", late);
	test_int_eq(g_stat(link, &b), 0);
	same_dir();
	test_int_eq(th_sys(TAWC_SYS_statx, AT_FDCWD, "/data/deep", 0,
			   STATX_BASIC_STATS, &sx, 0), 0);
	test_true(sx.stx_ino == a.st_ino);
	test_true(makedev(sx.stx_dev_major, sx.stx_dev_minor) == a.st_dev);
	close((int)early);
	close((int)late);

	/* A new directory of that name is another one. */
	test_int_eq(g_unlink("/data/deep/n"), 0);
	test_int_eq(g_unlink("/data/deep/x"), 0);
	test_int_eq(g_rmdir("/data/deep"), 0);
	test_int_eq(g_mkdir("/data/deep"), 0);
	test_int_eq(g_stat("/data/deep", &b), 0);
	test_true(a.st_ino != b.st_ino);
	ov_teardown(&o);
}

/* rm -r and chmod -R change a directory while reading it. */
test(overlay_readdir_survives_changes_while_reading)
{
	ov_view o;
	ov_setup(&o, "ov-walk");
	char name[64], path[128];
	for (int i = 0; i < 100; i++) {
		snprintf(name, sizeof name, "data/deep/f%03d", i);
		put(o.v.root, name, "x");
	}
	o.base_sum = tree_sum(o.v.root);

	for (int removing = 0; removing < 2; removing++) {
		int seen[100] = { 0 };
		long fd = g_open("/data/deep", O_RDONLY | O_DIRECTORY, 0);
		_Alignas(8) char buf[256];
		long n;
		while ((n = th_sys(TAWC_SYS_getdents64, fd, buf, sizeof buf, 0, 0, 0)) > 0) {
			for (long off = 0; off < n; ) {
				unsigned short reclen;
				memcpy(&reclen, buf + off + 16, sizeof reclen);
				const char *e = buf + off + 19;
				off += reclen;
				if (e[0] == '.') continue;
				if (e[0] == 'f') seen[atoi(e + 1)]++;
				snprintf(path, sizeof path, "/data/deep/%s", e);
				if (removing)
					test_int_eq(g_unlink(path), 0);
				else
					test_int_eq(th_sys(TAWC_SYS_fchmodat, AT_FDCWD, path, 0600, 0, 0, 0), 0);
			}
		}
		test_int_eq(n, 0);
		close((int)fd);
		for (int i = 0; i < 100; i++) test_int_eq(seen[i], 1);
	}
	test_int_eq(g_rmdir("/data/deep"), 0);
	ov_teardown(&o);
}

/* ----- links and rename -------------------------------------------- */

test(overlay_symlinks)
{
	ov_view o;
	ov_setup(&o, "ov-symlink");
	struct stat st;
	test_int_eq(th_sys(TAWC_SYS_symlinkat, "/data", AT_FDCWD, "/etc/sub/d", 0, 0, 0), 0);
	test_true(S_ISLNK(host_mode(o.up, "etc/sub/d")));
	test_str_eq(g_read("/etc/sub/d/a"), "A");
	g_write("/etc/sub/d/via", "v", O_CREAT);
	test_str_eq(g_read("/data/via"), "v");
	test_int_eq(th_sys(TAWC_SYS_symlinkat, "x", AT_FDCWD, "/etc/link", 0, 0, 0), TAWC_EEXIST);

	/* A base directory replaced by a link to another place. */
	test_int_eq(g_unlink("/data/deep/x"), 0);
	test_int_eq(g_rmdir("/data/deep"), 0);
	test_int_eq(th_sys(TAWC_SYS_symlinkat, "../etc", AT_FDCWD, "/data/deep", 0, 0, 0), 0);
	test_str_eq(g_read("/data/deep/conf"), "base-conf");
	test_int_eq(g_stat("/data/deep/x", &st), TAWC_ENOENT);
	ov_teardown(&o);
}

test(overlay_rename)
{
	ov_view o;
	ov_setup(&o, "ov-rename");
	struct stat st;

	/* Base file to a new name in another directory. */
	test_int_eq(g_rename("/etc/conf", "/data/deep/conf", 0), 0);
	test_int_eq(g_stat("/etc/conf", &st), TAWC_ENOENT);
	test_str_eq(g_read("/data/deep/conf"), "base-conf");
	test_int_eq(g_stat("/data/deep/conf", &st), 0);
	test_int_eq(st.st_mode & 07777, 0640);

	/* Write-then-rename over a base file. */
	g_write("/data/tmp", "new-a", O_CREAT);
	test_int_eq(g_rename("/data/tmp", "/data/a", 0), 0);
	test_str_eq(g_read("/data/a"), "new-a");
	test_int_eq(g_stat("/data/tmp", &st), TAWC_ENOENT);
	test_str_eq(g_list("/data"), ". .. a b c deep");
	test_int_eq(g_unlink("/data/a"), 0);
	test_int_eq(g_stat("/data/a", &st), TAWC_ENOENT);

	/* Base over base, and onto itself. */
	test_int_eq(g_rename("/data/b", "/data/b", 0), 0);
	test_int_eq(g_rename("/data/b", "/data/c", 0), 0);
	test_str_eq(g_read("/data/c"), "B");
	test_str_eq(g_list("/data"), ". .. c deep");

	test_int_eq(g_rename("/data/nope", "/data/x", 0), TAWC_ENOENT);
	test_int_eq(g_rename("/data/c", "/etc/probe", RENAME_NOREPLACE), TAWC_EEXIST);
	test_int_eq(g_rename("/data/c", "/etc/probe", RENAME_EXCHANGE), 0);
	test_str_eq(g_read("/etc/probe"), "B");
	test_str_eq(g_read("/data/c"), "from-rootfs\n");
	test_int_eq(g_rename("/data/c", "/data/deep", 0), TAWC_EISDIR);

	/* A base symlink moves as a symlink. */
	test_int_eq(g_rename("/etc/link", "/etc/link2", 0), 0);
	test_int_eq(g_lstat("/etc/link2", &st), 0);
	test_true(S_ISLNK(st.st_mode));
	ov_teardown(&o);
}

test(overlay_rename_directories)
{
	ov_view o;
	ov_setup(&o, "ov-rendir");
	struct stat st;

	/* With a base part: like overlayfs, the caller has to copy. */
	test_int_eq(g_rename("/data/deep", "/data/moved", 0), TAWC_EXDEV);
	test_str_eq(g_read("/data/deep/x"), "X");

	/* Overlay-only directories just move... */
	test_int_eq(g_mkdir("/data/d"), 0);
	g_write("/data/d/f", "1", O_CREAT);
	test_int_eq(g_rename("/data/d", "/data/e", 0), 0);
	test_str_eq(g_read("/data/e/f"), "1");
	test_int_eq(g_rename("/data/e", "/data/deep", 0), TAWC_ENOTEMPTY);
	test_int_eq(g_rename("/data/e", "/data/a", 0), TAWC_ENOTDIR);
	/* ...also over an emptied base directory, whose old entries must
	 * not show through afterwards. */
	test_int_eq(g_unlink("/data/deep/x"), 0);
	test_int_eq(g_rename("/data/e", "/data/deep", 0), 0);
	test_str_eq(g_list("/data/deep"), ". .. f");
	test_int_eq(g_stat("/data/deep/x", &st), TAWC_ENOENT);
	test_int_eq(g_mkdir("/data/e2"), 0);
	test_int_eq(g_rename("/data/e2", "/etc/sub", 0), 0);
	test_true(S_ISDIR(host_mode(o.up, "etc/sub")));
	ov_teardown(&o);
}

/* A hard link to a base inode would let writes through to the base. */
test(overlay_link_never_shares_a_base_inode)
{
	ov_view o;
	ov_setup(&o, "ov-link");
	test_int_eq(tawcroot_path_add_bind("/proc", "/proc", 0), 0);

	test_int_eq(th_sys(TAWC_SYS_linkat, AT_FDCWD, "/data/a", AT_FDCWD, "/data/l1", 0, 0), 0);
	g_write("/data/l1", "Z", 0);
	test_str_eq(g_read("/data/a"), "Z");
	test_int_eq(th_sys(TAWC_SYS_linkat, AT_FDCWD, "/data/a", AT_FDCWD, "/data/b", 0, 0), TAWC_EEXIST);
	test_int_eq(th_sys(TAWC_SYS_linkat, AT_FDCWD, "/nope", AT_FDCWD, "/data/b", 0, 0), TAWC_ENOENT);

	long fd = g_open("/data/b", O_RDONLY, 0);
	test_int_eq(th_sys(TAWC_SYS_linkat, fd, "", AT_FDCWD, "/data/l2", AT_EMPTY_PATH, 0), 0);
	g_write("/data/l2", "Y", 0);
	test_str_eq(g_read("/data/b"), "Y");
	close((int)fd);

	char link[64];
	fd = g_open("/data/c", O_RDONLY, 0);
	snprintf(link, sizeof link, "/proc/self/fd/%ld", fd);
	test_int_eq(th_sys(TAWC_SYS_linkat, AT_FDCWD, link, AT_FDCWD, "/data/l3", AT_SYMLINK_FOLLOW, 0), 0);
	g_write("/data/l3", "W", 0);
	test_str_eq(g_read("/data/c"), "W");
	close((int)fd);
	ov_teardown(&o);
}

/* ----- rest of the view -------------------------------------------- */

test(overlay_leaves_binds_alone)
{
	ov_view o;
	ov_setup(&o, "ov-bind");
	const char *src = th_add_bind(&o.v, "/data/deep");
	test_str_eq(g_read("/data/deep/probe.txt"), "from-bind\n");
	g_write("/data/deep/new", "n", O_CREAT);
	test_true(S_ISREG(host_mode(src, "new")));
	test_int_eq(g_unlink("/data/deep/probe.txt"), 0);
	test_int_eq(host_mode(src, "probe.txt"), 0);
	test_int_eq(host_mode(src, ".wh.probe.txt"), 0);
	test_str_eq(g_list("/data/deep"), ". .. new");
	test_int_eq(host_mode(o.up, "data"), 0);
	/* `.wh.` means nothing there. */
	g_write("/data/deep/.wh.x", "n", O_CREAT);
	test_str_eq(g_list("/data/deep"), ". .. .wh.x new");
	ov_teardown(&o);
}

/* Bind sources inside the rootfs (mount --bind /data /run/x) are part of
 * it: writes through them must not reach the base either. */
test(overlay_bind_from_the_rootfs_is_copy_on_write)
{
	ov_view o;
	ov_setup(&o, "ov-selfbind");
	char src[4400];
	snprintf(src, sizeof src, "%s/data", o.v.root);
	test_int_eq(tawcroot_path_add_bind(src, "/run/x", 0), 0);
	snprintf(src, sizeof src, "%s/etc/conf", o.v.root);
	test_int_eq(tawcroot_path_add_bind(src, "/run/conf", 0), 0);

	test_str_eq(g_read("/run/x/a"), "A");
	g_write("/run/x/a", "A2", 0);
	g_write("/run/x/deep/n", "n", O_CREAT);
	test_int_eq(g_unlink("/run/x/b"), 0);
	g_write("/run/conf", "BASE", 0);
	test_str_eq(g_read("/data/a"), "A2");
	test_str_eq(g_read("/data/deep/n"), "n");
	test_str_eq(g_read("/data/b"), "!2");
	test_str_eq(g_read("/etc/conf"), "BASE-conf");
	test_str_eq(g_list("/run/x"), ". .. a c deep");

	/* Descriptors in it map back to the bind's name, for either layer. */
	char g[256];
	long fd = g_open("/run/x/a", O_RDONLY, 0);
	test_true(tawcroot_fd_to_guest_abs((int)fd, g, sizeof g) > 0);
	test_str_eq(g, "/run/x/a");
	close((int)fd);
	test_int_eq(th_sys(TAWC_SYS_chdir, "/run/x/deep", 0, 0, 0, 0, 0), 0);
	test_true(th_sys(TAWC_SYS_getcwd, g, sizeof g, 0, 0, 0, 0) > 0);
	test_str_eq(g, "/run/x/deep");
	ov_teardown(&o);
}

test(overlay_relative_paths_and_cwd)
{
	ov_view o;
	ov_setup(&o, "ov-rel");
	char g[256];
	long fd = g_open("/data", O_RDONLY | O_DIRECTORY, 0);
	/* fd is the base directory; the file will be in the overlay. */
	long nf = th_sys(TAWC_SYS_openat, fd, "rel", O_WRONLY | O_CREAT | O_CLOEXEC, 0644, 0, 0);
	test_true(nf >= 0);
	close((int)nf);
	struct stat st;
	test_int_eq(th_sys(TAWC_SYS_fstatat, fd, "rel", &st, 0, 0, 0), 0);
	test_int_eq(th_sys(TAWC_SYS_unlinkat, fd, "a", 0, 0, 0, 0), 0);
	test_int_eq(th_sys(TAWC_SYS_fstatat, fd, "a", &st, 0, 0, 0), TAWC_ENOENT);
	close((int)fd);

	test_int_eq(th_sys(TAWC_SYS_chdir, "/data", 0, 0, 0, 0, 0), 0);
	test_true(th_sys(TAWC_SYS_getcwd, g, sizeof g, 0, 0, 0, 0) > 0);
	test_str_eq(g, "/data");
	test_str_eq(g_read("b"), "B");
	test_str_eq(g_read("deep/../rel"), "");
	test_int_eq(th_sys(TAWC_SYS_chdir, "deep", 0, 0, 0, 0, 0), 0);
	g_write("y", "Y", O_CREAT);
	test_str_eq(g_read("/data/deep/y"), "Y");
	ov_teardown(&o);
}

test(overlay_chroot_keeps_both_layers)
{
	ov_view o;
	ov_setup(&o, "ov-chroot");
	struct stat st;
	char g[256];
	g_write("/data/deep/n", "n", O_CREAT);
	test_int_eq(th_sys(TAWC_SYS_chroot, "/data", 0, 0, 0, 0, 0), 0);
	test_true(tawcroot_overlay_fd >= 0);
	test_str_eq(g_read("/a"), "A");
	test_str_eq(g_read("/deep/n"), "n");
	g_write("/a", "A2", 0);
	test_int_eq(g_unlink("/b"), 0);
	test_int_eq(g_stat("/etc", &st), TAWC_ENOENT);
	test_str_eq(g_list("/"), ". .. a c deep");
	test_true(S_ISREG(host_mode(o.up, "data/a")));
	long fd = g_open("/a", O_RDONLY, 0);
	test_true(tawcroot_fd_to_guest_abs((int)fd, g, sizeof g) > 0);
	test_str_eq(g, "/a");
	close((int)fd);

	/* What an exec child does with the transported state. */
	char base[4096], up[4096];
	strcpy(base, tawcroot_overlay_base_host);
	strcpy(up, tawcroot_overlay_upper_host);
	test_int_eq(tawcroot_overlay_init(base, up, 0), 0);
	test_str_eq(g_read("/a"), "A2");
	test_int_eq(g_stat("/b", &st), TAWC_ENOENT);
	test_str_eq(g_read("/c"), "C");

	/* An overlay-only directory is a plain single-layer root. */
	test_int_eq(g_mkdir("/only"), 0);
	test_int_eq(th_sys(TAWC_SYS_chroot, "/only", 0, 0, 0, 0, 0), 0);
	test_int_eq(tawcroot_overlay_fd, -1);
	g_write("/f", "1", O_CREAT);
	test_true(S_ISREG(host_mode(o.up, "data/only/f")));
	ov_teardown(&o);
}

/* The shared "not a symlink" cache is keyed by guest name, so a base
 * name that was cached and then replaced in the overlay must be seen. */
test(overlay_path_cache_stays_coherent)
{
	ov_view o;
	ov_setup(&o, "ov-cache");
	test_int_eq(mkdir(o.store, 0755), 0);
	tawcroot_pathcache_init(o.store);
	tawcroot_pathcache_session_start();
	test_true(tawcroot_pathcache_epoch() != 0);

	test_str_eq(g_read("/data/deep/x"), "X");
	test_true(tawcroot_pathcache_known_plain("data/deep"));
	/* Copy-up does not change what the name is. */
	g_write("/data/deep/x", "Y", 0);
	test_str_eq(g_read("/data/deep/x"), "Y");

	test_int_eq(g_unlink("/data/deep/x"), 0);
	test_int_eq(g_rmdir("/data/deep"), 0);
	test_false(tawcroot_pathcache_known_plain("data/deep"));
	test_int_eq(th_sys(TAWC_SYS_symlinkat, "../etc", AT_FDCWD, "/data/deep", 0, 0, 0), 0);
	test_str_eq(g_read("/data/deep/conf"), "base-conf");

	/* Same by rename over a cached base file. */
	test_str_eq(g_read("/data/a"), "A");
	test_int_eq(th_sys(TAWC_SYS_symlinkat, "b", AT_FDCWD, "/data/s", 0, 0, 0), 0);
	test_int_eq(g_rename("/data/s", "/data/a", 0), 0);
	test_str_eq(g_read("/data/a"), "B");
	ov_teardown(&o);
}

test(overlay_unix_socket_lands_in_overlay)
{
	ov_view o;
	ov_setup(&o, "ov-sock");
	struct sockaddr_un un = { .sun_family = AF_UNIX };
	strcpy(un.sun_path, "/run/s");
	int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
	test_int_eq(th_sys(TAWC_SYS_bind, s, &un, sizeof un, 0, 0, 0), 0);
	test_true(S_ISSOCK(host_mode(o.up, "run/s")));
	test_int_eq(listen(s, 1), 0);
	int c = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
	test_int_eq(th_sys(TAWC_SYS_connect, c, &un, sizeof un, 0, 0, 0), 0);
	close(c);
	close(s);
	ov_teardown(&o);
}

/* ----- instances and processes ------------------------------------- */

test(overlay_instances_share_a_base)
{
	ov_view o;
	ov_setup(&o, "ov-two");
	g_write("/data/a", "one", O_TRUNC);
	test_int_eq(g_unlink("/data/b"), 0);

	char second[4300];
	snprintf(second, sizeof second, "%s-2", o.up);
	rh_rmrf(second);
	test_int_eq(mkdir(second, 0755), 0);
	test_int_eq(tawcroot_overlay_init(o.v.root, second, 1), 0);
	test_str_eq(g_read("/data/a"), "A");
	test_str_eq(g_read("/data/b"), "B");
	g_write("/data/a", "two", O_TRUNC);

	/* Back to the first, as after a restart. */
	test_int_eq(tawcroot_overlay_init(o.v.root, o.up, 1), 0);
	test_str_eq(g_read("/data/a"), "one");
	test_str_eq(g_read("/data/b"), "!2");
	rh_rmrf(second);
	ov_teardown(&o);
}

test(overlay_concurrent_copy_up)
{
	ov_view o;
	ov_setup(&o, "ov-race");
	enum { PROCS = 8, ROUNDS = 40 };
	char name[64];
	for (int i = 0; i < ROUNDS; i++) {
		snprintf(name, sizeof name, "data/deep/r%d", i);
		put(o.v.root, name, "........");
	}
	o.base_sum = tree_sum(o.v.root);
	pid_t pid[PROCS];
	for (int p = 0; p < PROCS; p++) {
		pid[p] = fork();
		if (pid[p]) continue;
		for (int i = 0; i < ROUNDS; i++) {
			snprintf(name, sizeof name, "/data/deep/r%d", i);
			long fd = g_open(name, O_WRONLY, 0);
			if (fd < 0 || pwrite((int)fd, "x", 1, p) != 1) _exit(1);
			close((int)fd);
		}
		_exit(0);
	}
	for (int p = 0; p < PROCS; p++) {
		int st = -1;
		waitpid(pid[p], &st, 0);
		test_int_eq(st, 0);
	}
	/* Everybody wrote to the same copy. */
	for (int i = 0; i < ROUNDS; i++) {
		snprintf(name, sizeof name, "/data/deep/r%d", i);
		test_str_eq(g_read(name), "xxxxxxxx");
	}
	ov_teardown(&o);
}

test(overlay_rejects_unusable_directories)
{
	th_view v;
	th_setup(&v, "ov-bad");
	char p[4400];
	snprintf(p, sizeof p, "%s/etc", v.root);
	test_int_eq(tawcroot_overlay_init(v.root, p, 1), TAWC_EINVAL);
	test_int_eq(tawcroot_overlay_init(v.root, "relative", 1), TAWC_EINVAL);
	snprintf(p, sizeof p, "%s/missing", v.root);
	test_int_eq(tawcroot_overlay_init(v.root, p, 1), TAWC_ENOENT);
	test_false(tawcroot_overlay_on());
	test_str_eq(g_read("/etc/probe"), "from-rootfs\n");
	th_teardown(&v);
}

test(overlay_exec_state_carries_layers)
{
	const char *argv[] = { "/bin/x", NULL }, *envp[] = { NULL };
	tawcroot_exec_state_extras ex = {
		.rootfs_host   = "/b/sub",
		.overlay_base  = "/b",
		.overlay_upper = "/o",
	};
	size_t need = tawcroot_exec_state_estimate_bytes("/bin/x", 1, argv, envp, &ex);
	char *buf = malloc(need);
	static const char *ab[TAWCROOT_EXEC_STATE_MAX_ARGS + 1];
	static const char *eb[TAWCROOT_EXEC_STATE_MAX_ENV + 1];
	static tawcroot_exec_state out;
	test_int_eq(tawcroot_exec_state_write(buf, need, "/bin/x", 1, argv, envp, &ex), (long)need);
	test_int_eq(tawcroot_exec_state_read(buf, need, ab, eb, &out), 0);
	test_str_eq(out.overlay_base, "/b");
	test_str_eq(out.overlay_upper, "/o");
	ex.overlay_base = ex.overlay_upper = NULL;
	(void)tawcroot_exec_state_write(buf, need, "/bin/x", 1, argv, envp, &ex);
	test_int_eq(tawcroot_exec_state_read(buf, need, ab, eb, &out), 0);
	test_null(out.overlay_base);
	test_null(out.overlay_upper);
	free(buf);
}
