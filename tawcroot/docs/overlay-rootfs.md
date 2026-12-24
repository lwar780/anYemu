# Shared base rootfs with a per-instance overlay

`tawcroot -r BASE --overlay DIR ... -- CMD` runs a guest on a rootfs that is
never written to. Everything the guest changes goes to `DIR`. Any number of
instances can use the same `BASE` at the same time, each with its own `DIR`.

- `DIR` is an absolute host path. It is created if only its last component is
  missing. It must not contain `BASE` or be inside it.
- `--rootfs BASE` is accepted as another spelling of `-r BASE`.
- Per-instance state that normally sits beside the rootfs (link store, path
  cache, mount and owner tables) sits beside `DIR` instead: `DIR/../tawcroot`
  and `DIR/../tawcroot-pathcache`. Give every instance its own parent directory.
- Without `--overlay` nothing changes.

Code: `src/overlay.c`, contract in `include/overlay.h`, tests in
`tests/hosted/test_overlay_rootfs.c`.

## Overlay format

The overlay is a partial copy of the tree, plus whiteouts.

| In the overlay | Meaning |
| --- | --- |
| `a/f` | Replaces `a/f` of the base |
| `a/` | Merged with `a/` of the base |
| `a/.wh.f` (empty file) | `a/f` of the base is hidden |
| `a/` and `.wh.a` | Opaque: nothing of the base's `a/` shows through |
| `.wh..wh.tmp.<pid>.<n>` in the root | Copy in progress; leftovers of dead processes are removed at session start |

A whiteout hides the **base** entry only. An overlay entry of the same name
stays visible, so recreating a name does not remove its whiteout. That is what
makes a recreated directory opaque, and it leaves no moment at which the base
entry could reappear.

## How it works

Path translation resolves the guest path to `(rootfs fd, suffix)` as before.
`tawcroot_overlay_finish` then picks the layer:

| Access | Result |
| --- | --- |
| Read, stat, readlink, `access` (also `W_OK`) | Overlay entry, else base entry that is not hidden |
| Write, truncate, chmod, chown, utimes, xattr | Copied up first, then the overlay copy |
| Create | Parent directories are copied (without contents), then created in the overlay |
| Exclusive create of a name in the base | Base entry, where the syscall fails with `EEXIST` |
| Remove, rename | Overlay; the handler prepares it first |

The symlink resolver reads links through the same lookup, so links in either
layer work.

**Copy-up** keeps mode, times, xattrs (except the SELinux label) and, where the
host allows it, the owner. A file is copied under a temporary name and put in
place with one `RENAME_NOREPLACE`, so other processes see all of it or none.

**Remove** makes the whiteout first and then removes the overlay entry, if there
is one. **Rename** copies the source up, whites out its base name, then renames.

**getdents64** reads the guest's own fd to the end, then the other layer,
dropping hidden and duplicate names. A rewind starts again from the beginning.

**Descriptors.** `fchmod`, `fchown`, `futimens`, `f*xattr`, `linkat` and
reopening through `/proc/self/fd/N` would act on a base inode directly. They
are redirected to the overlay copy.

**Directory identity.** A merged directory always reports the base's device and
inode number. `rm -r` and `find` abort if that changes while they are inside.

**Binds.** Binds from outside the rootfs are untouched. A bind whose source is
inside the rootfs (a guest `mount --bind /system/x /y`, for example) is
copy-on-write as well; otherwise it would be a way to write to the base.

**chroot** into a directory of the base keeps both layers. The original layer
roots are passed on across `execve`.

**Path cache.** It stores "this guest name exists and is not a symlink". Copy-up
does not change that. Unlink, rmdir, rename and link report the name as before,
also when all they did was create a whiteout.

## Requirements for the base

- It must not change while any overlay uses it. After rebuilding it, start with
  empty overlays.
- Its files must be readable, and its directories searchable, by the app's uid.
  The DAC rescue, which adds missing permissions temporarily, is off for the base.
- It must not contain `tawcroot:link:` symlinks, which tawcroot leaves in a
  writable rootfs when it emulates hard links. They refer to that rootfs's store.

## Limitations

- Renaming a directory that has a base part fails with `EXDEV`, as with kernel
  overlayfs. `mv` then copies; a program that only calls `rename()` fails.
  Directories that exist only in the overlay rename normally.
- A read-only fd opened before the file was copied up keeps showing the old
  contents and metadata.
- A regular file gets a new inode number when it is copied up. Hard links between
  base files are separate files after that.
- Opening a base file with `O_TRUNC` still copies its contents first. Holes in
  sparse files are filled.
- Names starting with `.wh.` are reserved: lookups fail with `ENOENT`, creating
  them with `EPERM`. Base files with names over 251 bytes cannot be removed.
- `telldir`/`seekdir` do not work for entries from the second layer. A process
  that continues a listing begun by another one gets that layer from the start.
- inotify on a base directory copies the directory up and watches the copy.
  Removing a base file then reports the creation of `.wh.<name>`. A watch on a
  base file does not see writes that copy it up.
