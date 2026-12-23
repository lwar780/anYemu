#pragma once

#include <stddef.h>

/* Resolve a guest path's SELinux file context from the guest's own
 * file_contexts files (plat/system_ext/product/vendor/odm). When `follow`
 * is non-zero, leaf symlinks are resolved (getxattr/getfilecon semantics);
 * when zero, the leaf symlink is NOT followed (lgetxattr/lgetfilecon
 * semantics). Returns the context length including NUL, or 0 when the path
 * is not guest-absolute or no context could be resolved. The rootfs of the
 * running tawcroot (tawcroot_rootfs_fd) supplies the context files. */
int tawcroot_selinux_lookup(const char *guest_path, char *out, size_t out_cap,
                            int follow);

/* Copy the most recent file label resolved by the calling process into `out`
 * (seqlock-protected ring keyed by pid, safe without TLS). Returns the string
 * length (excluding NUL), or 0 when none is available. */
size_t tawcroot_selinux_copy_last_context(char *out, size_t out_cap);

/* Pointer-returning convenience wrapper for single-threaded callers (e.g.
 * init startup). Prefer tawcroot_selinux_copy_last_context() in code that
 * may run concurrently across threads. */
const char *tawcroot_selinux_last_context(void);
