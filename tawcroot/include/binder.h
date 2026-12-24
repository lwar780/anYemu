/* Emulated binder devices for Android guests, served by binderd.
 *
 * Active when the bind table maps a host directory to /dev/binderfs:
 * that directory holds binderd's sockets (binder, hwbinder, vndbinder)
 * and its features/ files. /dev/{binder,hwbinder,vndbinder} and
 * /dev/binderfs/<name> then open a connection to binderd instead of a
 * kernel device. Wire protocol: include/binder_wire.h.
 *
 * TAWC_ENOSYS means "not a binder path/fd", the caller carries on.
 */

#pragma once

#include <stddef.h>
#include <ucontext.h>

long tawcroot_binder_open(int dirfd, const char *path, int flags);
long tawcroot_binder_ioctl(int fd, unsigned int cmd, long arg, ucontext_t *uc);
/* Forget a binder fd the guest is closing; the caller closes it. */
void tawcroot_binder_close(int fd);
/* True iff `fd` is an open emulated binder fd (backed by AF_UNIX). */
int tawcroot_binder_is_fd(int fd);
/* Guest device path behind `fd` (resolved, as readlink(/proc/self/fd/N)
 * must answer). Returns the length written, or 0 if not a binder fd. */
long tawcroot_binder_fd_path(int fd, char *out, size_t cap);
/* dup3(2) bookkeeping: keep the binder table in step with the kernel
 * fd number when a guest dup3s onto/from a binder fd. */
void tawcroot_binder_dup3(int oldfd, int newfd);

/* Install the mmap handler (fd-backed maps at or above the reserved
 * floor trap, see filter_build.c). */
void tawcroot_binder_register(void);
