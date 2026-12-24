/* Copy-on-write rootfs view: a read-only base rootfs shared by several
 * instances plus one writable overlay directory per instance.
 *
 * Off unless the supervisor is started with `--overlay DIR`. Every
 * query below then answers "no overlay", and translation is unchanged.
 *
 * Names in the overlay hide the same names in the base. A whiteout, an
 * empty file `.wh.<name>` in the overlay directory, hides the BASE
 * entry `<name>` only: an overlay entry next to its own whiteout stays
 * visible, and a directory in that state is opaque (nothing of the base
 * directory shows through). Whiteouts are therefore never removed when
 * a name is recreated.
 *
 * `rel` paths are relative to a layer root, without a leading '/', and
 * must already be symlink-resolved (path_resolve.c does that).
 *
 * See tawcroot/docs/overlay-rootfs.md. */

#pragma once

#include <stddef.h>

#include "path.h"

/* Overlay half of the CURRENT root view; its base half is
 * tawcroot_rootfs_fd. -1 when there is no overlay, or when the guest
 * chrooted somewhere that has a single layer. */
extern int tawcroot_overlay_fd;

/* Layer roots as given at startup, for the exec-state transport. Empty
 * without an overlay. A guest chroot does not change them. */
extern char tawcroot_overlay_base_host[4096];
extern char tawcroot_overlay_upper_host[4096];

/* Open both layers. `session_start` is set for top-level entries only:
 * it gives a new, empty overlay the base root's mode and removes copies
 * a killed process left half-made. */
long tawcroot_overlay_init(const char *base_host, const char *upper_host,
			   int session_start);

/* Forget the overlay (tests). Reserved fds are the caller's to close. */
void tawcroot_overlay_reset(void);

/* An overlay is configured, whatever the current root view is. */
int tawcroot_overlay_on(void);

/* `fd` is a layer root: of the current view or of the original one. */
int tawcroot_fd_is_root_view(int fd);

/* `fd` is a base layer root, which must never be written through. */
int tawcroot_overlay_fd_is_base(int fd);

/* Host path of an overlay-managed layer root fd, or NULL. */
const char *tawcroot_overlay_fd_host(int fd);

/* Which fd to use for the root-view file `rel` (read access), and for
 * files tawcroot itself creates in the root. Plain tawcroot_rootfs_fd
 * without an overlay. */
int tawcroot_view_fd(const char *rel);
int tawcroot_view_write_fd(void);

/* Length of the layer root that starts host path `host`, or 0. The rest
 * of `host` ("" or "/...") is the same for both layers. */
size_t tawcroot_overlay_host_root(const char *host, size_t n);

/* Bytes of `host` covered by `prefix` at a component boundary, 0 if it
 * is not covered. The two layers count as one tree. */
size_t tawcroot_overlay_host_match(const char *host, size_t n,
				   const char *prefix, size_t pl);

/* Adopt host directory `host` as the current root view. Returns 1 when
 * both layers have it (new reserved fds in *base_fd and *upper_fd, the
 * base host path in `host`), 0 when it is a single-layer directory, and
 * -errno. */
long tawcroot_overlay_enter(char *host, size_t cap, size_t *n,
			    int *base_fd, int *upper_fd);

/* Last step of a translation: pick the layer for `r`, copying up or
 * creating parent directories as the mode and intent require. */
void tawcroot_overlay_finish(tawcroot_path_result *r, char *suffix,
			     size_t cap, tawcroot_path_mode mode,
			     tawcroot_path_intent intent);

/* A /proc magic link whose host target is `host`, opened for writing:
 * on a base file, route to its overlay copy instead. Returns 1 if `r`
 * and `suffix` were rewritten, 0 if not a base file, -errno. */
long tawcroot_overlay_redirect_host(tawcroot_path_result *r,
				    const char *host, size_t n,
				    char *suffix, size_t cap);

/* readlinkat with overlay-first lookup. `bind` selects the original
 * layers plus the bind's own location; NULL is the current view. */
long tawcroot_overlay_readlink(const struct tawcroot_bind *bind,
			       const char *rel, char *out, size_t cap);

/* Make sure `rel` exists in the overlay. `fd` is any layer root fd; on
 * success it is replaced by the overlay one. No-op for other fds. */
long tawcroot_overlay_copy_up(int *fd, const char *rel);

/* Before unlinkat(*fd, rel, flags) on a root-view name. 1: done, the
 * name was only in the base. 0: go on with the overlay entry. */
long tawcroot_overlay_prepare_remove(int fd, const char *rel, int rmdir);

/* Before renameat2. Sides outside the root view are only looked at. 1:
 * nothing left to do (same file). 0: go on with the updated fds. */
long tawcroot_overlay_prepare_rename(int *ofd, const char *orel, int *nfd,
				     const char *nrel, unsigned int flags);

/* After a successful renameat2 onto (fd, rel): mark a base file of that
 * name as replaced, so open fds of it are not taken for the new file. */
void tawcroot_overlay_replaced(int fd, const char *rel);

/* If host path `host` names a base file, copy it up and rewrite `host`
 * to the overlay copy. 1: rewritten, 0: not a base file, -errno. */
long tawcroot_overlay_relocate(char *host, size_t cap);

/* For operations on an open fd that would change the inode's metadata.
 * 0: `fd` is not a base file. > 0: O_PATH fd of the overlay copy, which
 * the caller closes. -ENOENT: the file was removed from the view. */
long tawcroot_overlay_fd_twin(int fd);

/* A directory in both layers has one identity: the base inode's, before
 * and after it is copied up. (fts, find and rm -r give up when it changes
 * under them.) Call with a stat result for directory (fd, path), or for
 * fd itself with path NULL; returns 1 with the base's numbers in `dev`
 * and `ino` if they are to replace it. Regular files are not covered:
 * fstat is too hot for the lookup. */
int tawcroot_overlay_dir_identity(int fd, const char *path,
				  unsigned long *dev, unsigned long *ino);

/* getdents64 on a root-view directory. Returns 0 if `fd` is not one,
 * else 1 with the syscall result in *rv. */
int tawcroot_overlay_getdents(int fd, void *buf, size_t count, long *rv);
