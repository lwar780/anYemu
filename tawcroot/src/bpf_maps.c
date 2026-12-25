/* `--bpf-maps` table: parser, store copy and lookup. See
 * include/bpf_maps.h. */

#include <stddef.h>
#include <stdint.h>

#include <fcntl.h>

#include "bpf_maps.h"
#include "errno_neg.h"
#include "io.h"
#include "linkstore.h"
#include "namespace.h"
#include "path_scratch.h"
#include "raw_sys.h"
#include "sysnr.h"
#include "tawc_string.h"

#define BPF_MAPS_MAGIC    0x31504d42u /* "BMP1" */
#define BPF_MAPS_LINE     256
#define BPF_MAPS_FILE_MAX (1024 * 1024) /* stop on endless input */

struct entry {
	char needle[TAWCROOT_BPF_NEEDLE_SIZE];
	struct bpf_stub_meta meta;
};

/* Also the layout of `<store>/bpf_maps`. */
static struct table {
	uint32_t magic;
	uint32_t count;
	struct entry e[TAWCROOT_BPF_MAPS_MAX];
} g_table;

static int g_ready;          /* g_table is final for this process image */
static volatile int g_lock;  /* serializes the lazy reload */

/* ---- parser -------------------------------------------------------------- */

static int is_space(char c) { return c == ' ' || c == '\t' || c == '\r'; }

/* Next whitespace-separated field, NUL-terminated in place; 0 at the end. */
static char *next_field(char **p)
{
	char *s = *p;
	while (is_space(*s)) s++;
	if (!*s) { *p = s; return 0; }
	char *start = s;
	while (*s && !is_space(*s)) s++;
	if (*s) *s++ = 0;
	*p = s;
	return start;
}

/* Decimal digits only: no sign, no hex, no trailing junk, no overflow. */
static int parse_u32(const char *s, unsigned int *out)
{
	uint64_t v = 0;
	if (!s || !*s) return 0;
	for (; *s; s++) {
		if (*s < '0' || *s > '9') return 0;
		v = v * 10 + (uint64_t)(*s - '0');
		if (v > UINT32_MAX) return 0;
	}
	*out = (unsigned int)v;
	return 1;
}

static void parse_line(char *line)
{
	char *needle = next_field(&line);
	if (!needle || needle[0] == '#') return;
	size_t len = strlen(needle);
	if (len >= TAWCROOT_BPF_NEEDLE_SIZE) return;

	struct bpf_stub_meta m;
	if (!parse_u32(next_field(&line), &m.type) ||
	    !parse_u32(next_field(&line), &m.key_size) ||
	    !parse_u32(next_field(&line), &m.value_size) ||
	    !parse_u32(next_field(&line), &m.zero_on_lookup) ||
	    next_field(&line))
		return;
	/* BPF_OBJ_GET_INFO_BY_FD treats a zero as "unset" and reports its
	 * default, so a zero here could only mislead. */
	if (!m.type || !m.key_size || !m.value_size || m.zero_on_lookup > 1) return;

	struct entry *e = &g_table.e[g_table.count++];
	memcpy(e->needle, needle, len + 1);
	e->meta = m;
}

long tawcroot_bpf_maps_load(const char *path)
{
	memset(&g_table, 0, sizeof g_table);
	g_ready = 0;
	if (!path) return 0;

	long fd = tawc_openat(AT_FDCWD, path, O_RDONLY | O_CLOEXEC, 0);
	if (fd < 0) return fd;

	char buf[512], line[BPF_MAPS_LINE];
	size_t len = 0, total = 0;
	int bad = 0;  /* line too long, or contains a NUL */
	long n;
	while ((n = tawc_read((int)fd, buf, sizeof buf)) > 0) {
		for (long i = 0; i < n && g_table.count < TAWCROOT_BPF_MAPS_MAX; i++) {
			if (buf[i] == '\n') {
				line[len] = 0;
				if (!bad) parse_line(line);
				len = 0;
				bad = 0;
			} else if (!buf[i] || len + 1 >= sizeof line) {
				bad = 1;
			} else {
				line[len++] = buf[i];
			}
		}
		total += (size_t)n;
		if (g_table.count >= TAWCROOT_BPF_MAPS_MAX || total >= BPF_MAPS_FILE_MAX) break;
	}
	tawc_close((int)fd);
	if (n < 0) {
		memset(&g_table, 0, sizeof g_table);
		return n;
	}
	/* Last line without a newline. */
	if (n == 0 && len && !bad) {
		line[len] = 0;
		parse_line(line);
	}
	g_table.magic = BPF_MAPS_MAGIC;
	g_ready = 1;
	return (long)g_table.count;
}

/* ---- store copy ---------------------------------------------------------- */

static long store_path(char *out, const char *suffix)
{
	size_t n = 0;
	if (!tawcroot_store_host_path_len) return TAWC_ENOENT;
	if (tawc_str_append(out, TAWCROOT_PATH_SCRATCH_SIZE, &n, tawcroot_store_host_path) ||
	    tawc_str_append(out, TAWCROOT_PATH_SCRATCH_SIZE, &n, "/bpf_maps") ||
	    tawc_str_append(out, TAWCROOT_PATH_SCRATCH_SIZE, &n, suffix))
		return TAWC_ENAMETOOLONG;
	return 0;
}

long tawcroot_bpf_maps_publish(void)
{
	if (!g_ready || !g_table.count) return 0;

	TAWCROOT_PATH_SCRATCH_AUTO(scratch);
	char *path = scratch->buf[0], *tmp = scratch->buf[1];
	long e = store_path(path, "");
	if (!e) e = store_path(tmp, ".tmp");
	if (e) return e;

	(void)TAWC_RAW(TAWC_SYS_mkdirat, AT_FDCWD, (long)tawcroot_store_host_path, 0700, 0, 0, 0);
	/* Write aside and rename: a reader never sees half a table. */
	long fd = tawc_openat(AT_FDCWD, tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, 0600);
	if (fd < 0) return fd;
	long n = tawc_write((int)fd, &g_table, sizeof g_table);
	tawc_close((int)fd);
	if (n != (long)sizeof g_table) e = n < 0 ? n : TAWC_EIO;
	if (!e) e = TAWC_RAW(TAWC_SYS_renameat2, AT_FDCWD, (long)tmp, AT_FDCWD, (long)path, 0, 0);
	if (e) {
		(void)TAWC_RAW(TAWC_SYS_unlinkat, AT_FDCWD, (long)tmp, 0, 0, 0, 0);
		return e;
	}
	tawcroot_namespace.session |= TAWC_NS_BPF_MAPS;
	return 0;
}

/* After a guest exec: refill g_table from the store. Any problem leaves it
 * empty, i.e. built-ins only. */
static void reload(void)
{
	TAWCROOT_PATH_SCRATCH_AUTO(scratch);
	char *path = scratch->buf[0];
	if (store_path(path, "")) return;
	long fd = tawc_openat(AT_FDCWD, path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW, 0);
	if (fd < 0) return;
	long n = tawc_read((int)fd, &g_table, sizeof g_table);
	tawc_close((int)fd);
	if (n != (long)sizeof g_table || g_table.magic != BPF_MAPS_MAGIC ||
	    g_table.count > TAWCROOT_BPF_MAPS_MAX) {
		g_table.count = 0;
		return;
	}
	for (uint32_t i = 0; i < g_table.count; i++)
		g_table.e[i].needle[TAWCROOT_BPF_NEEDLE_SIZE - 1] = 0;
}

int tawcroot_bpf_maps_lookup(const char *path, struct bpf_stub_meta *out)
{
	if (!__atomic_load_n(&g_ready, __ATOMIC_ACQUIRE)) {
		if (!(tawcroot_namespace.session & TAWC_NS_BPF_MAPS)) return 0;
		while (__atomic_test_and_set(&g_lock, __ATOMIC_ACQUIRE)) {}
		if (!g_ready) {
			reload();
			__atomic_store_n(&g_ready, 1, __ATOMIC_RELEASE);
		}
		__atomic_clear(&g_lock, __ATOMIC_RELEASE);
	}
	for (uint32_t i = 0; i < g_table.count; i++) {
		if (bpf_path_has(path, g_table.e[i].needle)) {
			*out = g_table.e[i].meta;
			return 1;
		}
	}
	return 0;
}
