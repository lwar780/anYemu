/* Hosted tests for `--bpf-maps` (src/bpf_maps.c), observed through the
 * bpf(2) handler: BPF_OBJ_GET + BPF_OBJ_GET_INFO_BY_FD / LOOKUP_ELEM. */

#include <cleat/test.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "hosted.h"
#include "linkstore_fixture.h"

#include "bpf_maps.h"
#include "errno_neg.h"
#include "namespace.h"
#include "sysnr.h"

#define INGRESS "/sys/fs/bpf/netd_shared/map_netd_ingress_discard_map"
#define STATS   "/sys/fs/bpf/netd_shared/map_netd_stats_map_A"
#define UNKNOWN "/sys/fs/bpf/netd_shared/map_netd_brand_new_map"

static char g_file[4300];
static uint32_t g_saved_session;

static void maps_setup(th_view *v)
{
	snprintf(g_file, sizeof g_file, "%s-bpf-maps.txt", v->root);
	unlink(g_file);
	g_saved_session = tawcroot_namespace.session;
	tawcroot_namespace.session |= TAWC_NS_INIT_SESSION;
	tawcroot_namespace.session &= ~TAWC_NS_BPF_MAPS;
	tawcroot_bpf_maps_load(NULL);
}

static void maps_teardown(void)
{
	tawcroot_bpf_maps_load(NULL);
	tawcroot_namespace.session = g_saved_session;
	unlink(g_file);
}

static long load_bytes(const char *text, size_t n)
{
	FILE *f = fopen(g_file, "w");
	if (!f) return -1;
	size_t w = fwrite(text, 1, n, f);
	if (fclose(f) || w != n) return -1;
	return tawcroot_bpf_maps_load(g_file);
}

static long load_text(const char *text) { return load_bytes(text, strlen(text)); }

static long obj_get(TestCtx *test_ctx, const char *path)
{
	struct { uint64_t pathname; uint32_t bpf_fd, file_flags; } attr = {
		(uint64_t)(uintptr_t)path, 0, 0 };
	return th_sys(TAWC_SYS_bpf, 7, (long)&attr, sizeof attr, 0, 0, 0);
}

static void check_meta(TestCtx *test_ctx, const char *path,
		       uint32_t type, uint32_t key, uint32_t value)
{
	long fd = obj_get(test_ctx, path);
	test_true(fd >= 0);
	uint32_t info[21] = { 0 };
	struct { uint32_t bpf_fd, info_len; uint64_t info; } attr = {
		(uint32_t)fd, sizeof info, (uint64_t)(uintptr_t)info };
	test_int_eq(th_sys(TAWC_SYS_bpf, 15, (long)&attr, sizeof attr, 0, 0, 0), 0);
	test_int_eq(info[0], type);
	test_int_eq(info[2], key);
	test_int_eq(info[3], value);
	close((int)fd);
}

static long lookup_elem(TestCtx *test_ctx, const char *path, void *value)
{
	long fd = obj_get(test_ctx, path);
	test_true(fd >= 0);
	uint32_t key = 0;
	struct { uint32_t fd, pad; uint64_t key, value; } attr = {
		(uint32_t)fd, 0, (uint64_t)(uintptr_t)&key, (uint64_t)(uintptr_t)value };
	long rv = th_sys(TAWC_SYS_bpf, 1, (long)&attr, sizeof attr, 0, 0, 0);
	close((int)fd);
	return rv;
}

/* What the built-in table says; used wherever it must be unaffected. */
static void check_builtins(TestCtx *test_ctx)
{
	check_meta(test_ctx, INGRESS, 1, 16, 8);
	check_meta(test_ctx, STATS, 1, 16, 32);
	check_meta(test_ctx, UNKNOWN, 1, 4, 4);
}

test(hosted_bpf_maps_entry_overrides_builtin)
{
	th_view v;
	th_setup(&v, "bpf-maps-override");
	maps_setup(&v);

	check_builtins(test_ctx);
	test_int_eq(load_text("# One UI 9.5\n\n"
			      "ingress_discard_map 1 16 4 0\n"
			      "brand_new_map\t2  8 24 1"), 2); /* no final newline */
	check_meta(test_ctx, INGRESS, 1, 16, 4);
	check_meta(test_ctx, UNKNOWN, 2, 8, 24);
	/* No entry matches: built-in. */
	check_meta(test_ctx, STATS, 1, 16, 32);

	/* Table dropped: back to the built-ins. */
	tawcroot_bpf_maps_load(NULL);
	check_builtins(test_ctx);

	maps_teardown();
	th_teardown(&v);
}

test(hosted_bpf_maps_first_entry_wins)
{
	th_view v;
	th_setup(&v, "bpf-maps-order");
	maps_setup(&v);

	test_int_eq(load_text("netd_stats_map 1 1 1 0\nstats_map 1 2 2 0\n"), 2);
	check_meta(test_ctx, STATS, 1, 1, 1);
	test_int_eq(load_text("stats_map 1 2 2 0\nnetd_stats_map 1 1 1 0\n"), 2);
	check_meta(test_ctx, STATS, 1, 2, 2);

	maps_teardown();
	th_teardown(&v);
}

test(hosted_bpf_maps_zero_on_lookup)
{
	th_view v;
	th_setup(&v, "bpf-maps-zero");
	maps_setup(&v);

	uint32_t value[2] = { 0xdeadbeefU, 0xdeadbeefU };
	test_int_eq(lookup_elem(test_ctx, UNKNOWN, value), TAWC_ENOENT);
	test_int_eq(value[0], 0xdeadbeefU);
	test_int_eq(load_text("brand_new_map 2 4 4 1\n"), 1);
	test_int_eq(lookup_elem(test_ctx, UNKNOWN, value), 0);
	test_int_eq(value[0], 0);
	test_int_eq(value[1], 0xdeadbeefU);

	maps_teardown();
	th_teardown(&v);
}

test(hosted_bpf_maps_malformed_lines_ignored)
{
	th_view v;
	th_setup(&v, "bpf-maps-malformed");
	maps_setup(&v);

	static const char *const bad[] = {
		"ingress_discard_map",
		"ingress_discard_map 1 16 4",
		"ingress_discard_map 1 16 4 0 9",
		"ingress_discard_map 1 16 4 2",
		"ingress_discard_map 1 16 4x 0",
		"ingress_discard_map 1 0x10 4 0",
		"ingress_discard_map -1 16 4 0",
		"ingress_discard_map 1 +16 4 0",
		"ingress_discard_map 1 16 4294967296 0",
		"ingress_discard_map 1 16 99999999999999999999999 0",
		"ingress_discard_map 0 16 4 0",
		"ingress_discard_map 1 0 4 0",
		"ingress_discard_map 1 16 0 0",
		"#ingress_discard_map 1 16 4 0",
		"  # ingress_discard_map 1 16 4 0",
	};
	for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++)
		test_int_eq(load_text(bad[i]), 0);
	check_builtins(test_ctx);

	/* Overlong needle, overlong line, embedded NUL. */
	char text[1024];
	memset(text, 'a', sizeof text);
	memcpy(text + TAWCROOT_BPF_NEEDLE_SIZE, " 1 1 1 0\n", 9);
	test_int_eq(load_bytes(text, TAWCROOT_BPF_NEEDLE_SIZE + 9), 0);
	memset(text, ' ', sizeof text);
	memcpy(text, "stats_map 1 1 1 0", 17);
	test_int_eq(load_bytes(text, sizeof text), 0);
	test_int_eq(load_bytes("stats\0_map 1 1 1 0\n", 19), 0);

	/* Bad lines don't take their good neighbours down; CRLF is fine. */
	test_int_eq(load_text("ingress_discard_map 1 16\r\n"
			      "ingress_discard_map 1 16 4 0\r\n"
			      "stats_map one 1 1 0\r\n"), 1);
	check_meta(test_ctx, INGRESS, 1, 16, 4);
	check_meta(test_ctx, STATS, 1, 16, 32);

	maps_teardown();
	th_teardown(&v);
}

test(hosted_bpf_maps_table_is_bounded)
{
	th_view v;
	th_setup(&v, "bpf-maps-bound");
	maps_setup(&v);

	static char text[16384];
	size_t n = 0;
	for (int i = 0; i < TAWCROOT_BPF_MAPS_MAX; i++)
		n += (size_t)snprintf(text + n, sizeof text - n, "filler_%d_map 1 1 1 0\n", i);
	snprintf(text + n, sizeof text - n, "ingress_discard_map 1 16 4 0\n");
	test_int_eq(load_text(text), TAWCROOT_BPF_MAPS_MAX);
	check_meta(test_ctx, "/sys/fs/bpf/netd_shared/filler_127_map", 1, 1, 1);
	check_meta(test_ctx, INGRESS, 1, 16, 8);
	/* Input without an end or a newline. */
	test_int_eq(tawcroot_bpf_maps_load("/dev/zero"), 0);

	maps_teardown();
	th_teardown(&v);
}

test(hosted_bpf_maps_unreadable_file_keeps_builtins)
{
	th_view v;
	th_setup(&v, "bpf-maps-nofile");
	maps_setup(&v);

	test_int_eq(tawcroot_bpf_maps_load(g_file), TAWC_ENOENT);
	check_builtins(test_ctx);
	test_true(tawcroot_bpf_maps_load(v.root) < 0); /* a directory */
	check_builtins(test_ctx);
	test_int_eq(tawcroot_bpf_maps_publish(), 0);
	test_int_eq(tawcroot_namespace.session & TAWC_NS_BPF_MAPS, 0);

	maps_teardown();
	th_teardown(&v);
}

/* A guest exec re-runs tawcroot: statics are gone, the session flags and
 * the store path are ferried. load(NULL) stands in for the lost statics. */
test(hosted_bpf_maps_survive_guest_exec)
{
	th_view v;
	th_setup(&v, "bpf-maps-exec");
	maps_setup(&v);
	store_setup(&v);

	test_int_eq(load_text("ingress_discard_map 1 16 4 0\n"), 1);
	test_int_eq(tawcroot_bpf_maps_publish(), 0);
	unlink(g_file); /* only read at startup */
	tawcroot_bpf_maps_load(NULL);
	check_meta(test_ctx, INGRESS, 1, 16, 4);
	check_meta(test_ctx, STATS, 1, 16, 32);

	/* A later session without the option ignores the leftover copy. */
	tawcroot_bpf_maps_load(NULL);
	tawcroot_namespace.session &= ~TAWC_NS_BPF_MAPS;
	check_builtins(test_ctx);

	/* A damaged copy means built-ins, not garbage. */
	tawcroot_namespace.session |= TAWC_NS_BPF_MAPS;
	char path[4400];
	snprintf(path, sizeof path, "%s/bpf_maps", g_store);
	test_int_eq(truncate(path, 100), 0);
	check_builtins(test_ctx);

	store_teardown();
	maps_teardown();
	th_teardown(&v);
}
