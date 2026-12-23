#pragma once

#include <stddef.h>

/* Resolve a guest path's SELinux file context from the guest's own
 * file_contexts files (plat/system_ext/product/vendor/odm). Returns the
 * context length including NUL, or 0 when the path is not guest-absolute
 * or no context could be resolved. The rootfs of the running tawcroot
 * (tawcroot_rootfs_fd) supplies the context files. */
int tawcroot_selinux_lookup(const char *guest_path, char *out, size_t out_cap);
/* Most recent file label resolved by this process (for synthetic
 * security_compute_create -> domain mapping). NULL before any lookup. */
const char *tawcroot_selinux_last_context(void);
