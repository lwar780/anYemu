/* Data-driven metadata for the fake bpf(2) maps (`--bpf-maps FILE`).
 *
 * BPF_OBJ_GET hands the guest a stub fd whose type/key/value sizes must
 * match what the ROM's netd/system_server expects. The built-in table in
 * syscalls_control.c covers the known ROMs; entries from FILE are
 * consulted first, so a new ROM needs a text file, not a rebuild.
 *
 * One entry per line, blank lines and `#` comment lines ignored:
 *
 *   <substring> <type> <key_size> <value_size> <zero_on_lookup>
 *
 * Malformed lines are skipped. See README.md for the field rules. */

#pragma once

#include <stddef.h>
#include <stdint.h>

struct bpf_stub_meta {
	unsigned int type;
	unsigned int key_size;
	unsigned int value_size;
	unsigned int zero_on_lookup; /* LOOKUP_ELEM returns a zeroed value instead of ENOENT */
};

#define TAWCROOT_BPF_MAPS_MAX    128
#define TAWCROOT_BPF_NEEDLE_SIZE 96   /* including the NUL */

/* tawcroot_namespace.session flag: this session published a table in the
 * store. Taken from the top so it stays clear of the TAWC_NS_* flags
 * namespace.h allocates from the bottom. */
#define TAWC_NS_BPF_MAPS 0x80000000u

/* The one matching rule, for data entries and built-ins alike. */
static inline int bpf_path_has(const char *s, const char *sub)
{
	if (!s || !sub) return 0;
	for (size_t i = 0; s[i] && i < 256; i++) {
		size_t j = 0;
		while (sub[j] && s[i + j] == sub[j]) j++;
		if (!sub[j]) return 1;
	}
	return 0;
}

/* Startup only (single-threaded). Replace the in-memory table with the
 * entries of the host file `path`; NULL just drops the table. Returns the
 * number of entries, or -errno (table empty) if the file can't be read. */
long tawcroot_bpf_maps_load(const char *path);

/* Startup only, after the store path is configured. Forked children
 * inherit the in-memory table, but a guest exec re-runs tawcroot with
 * fresh statics: publish the table as `<store>/bpf_maps`, from where the
 * new image reloads it on first use. No-op for an empty table. */
long tawcroot_bpf_maps_publish(void);

/* First entry (file order) matching the map path: 1 and *out, else 0. */
int tawcroot_bpf_maps_lookup(const char *path, struct bpf_stub_meta *out);
