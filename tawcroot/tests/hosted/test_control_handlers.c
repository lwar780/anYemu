/* Hosted handler-level tests for syscalls_control.c. */

#include <cleat/test.h>

#include <signal.h>
#include <stdint.h>
#include <time.h>
#include <unistd.h>

#include "hosted.h"
#include "namespace.h"

#include "errno_neg.h"
#include "sysnr.h"

#if defined(__x86_64__)
/* Legacy getpgrp routes to getpgid(0) — Android's untrusted_app filter
 * RET_TRAPs the x86_64-only getpgrp number, and the -ENOSYS
 * fallthrough used to break bash's job-control init on the in-app
 * terminal's pty. */
test(hosted_getpgrp_routes_to_getpgid)
{
	th_view v;
	th_setup(&v, "ctl-getpgrp");

	test_int_eq(th_sys(TAWC_SYS_getpgrp, 0, 0, 0, 0, 0, 0),
		    (long)getpgid(0));

	th_teardown(&v);
}

/* Legacy time(2) → clock_gettime(CLOCK_REALTIME). Both RET_TRAPped by
 * the real emulator filter (empirical audit: docs/tawcroot/status.md);
 * clock_gettime is allowlisted. Return value and the *tloc write-back
 * must both match wall clock. */
test(hosted_legacy_time_routes_to_clock_gettime)
{
	th_view v;
	th_setup(&v, "ctl-time");

	time_t ref = time(NULL);
	long rv = th_sys(TAWC_SYS_time, 0, 0, 0, 0, 0, 0);
	test_true(rv >= (long)ref && rv <= (long)ref + 2);

	/* With a tloc pointer the same value is copied back to the guest. */
	long tloc = 0;
	long rv2 = th_sys(TAWC_SYS_time, (long)&tloc, 0, 0, 0, 0, 0);
	test_int_eq(rv2, tloc);
	test_true(tloc >= (long)ref);

	th_teardown(&v);
}

/* Legacy alarm(2) → setitimer(ITIMER_REAL). Returns the whole seconds
 * left on the previous timer (partial second rounded up). Ignore
 * SIGALRM so the armed timer can't kill the test if it ever fires. */
test(hosted_legacy_alarm_routes_to_setitimer)
{
	th_view v;
	th_setup(&v, "ctl-alarm");

	struct sigaction old_sa, ign = { 0 };
	ign.sa_handler = SIG_IGN;
	sigaction(SIGALRM, &ign, &old_sa);

	/* No prior timer → 0. Arm a large value so the disarm can't race. */
	test_int_eq(th_sys(TAWC_SYS_alarm, 1000, 0, 0, 0, 0, 0), 0);
	/* seconds is unsigned int in the kernel ABI: garbage in the high
	 * register bits with a low half of 0 must disarm, not arm a
	 * 2^32-second timer. The ~999.99s remainder rounds up to 1000. */
	test_int_eq(th_sys(TAWC_SYS_alarm, 1L << 32, 0, 0, 0, 0, 0), 1000);
	/* Confirm the disarm: no timer left. */
	test_int_eq(th_sys(TAWC_SYS_alarm, 0, 0, 0, 0, 0, 0), 0);

	sigaction(SIGALRM, &old_sa, NULL);
	th_teardown(&v);
}
#endif

/* Unsupported filters must not appear to have installed successfully. */
test(hosted_seccomp_reports_unsupported)
{
	th_view v;
	th_setup(&v, "ctl-seccomp-unsupported");
	for (int op = 0; op < 4; ++op)
		for (int flags = 0; flags < 16; ++flags)
			test_int_eq(th_sys(TAWC_SYS_seccomp, op, flags, NULL, 0, 0, 0),
			            TAWC_ENOSYS);
	for (int mode = 0; mode < 4; ++mode)
		test_int_eq(th_sys(TAWC_SYS_prctl, 22, mode, NULL, 0, 0, 0), TAWC_EINVAL);
	th_teardown(&v);
}
static void check_bpf_map_meta(TestCtx *test_ctx, const char *path, uint32_t want_type,
			       uint32_t want_key, uint32_t want_val)
{
	struct {
		uint64_t pathname;
		uint32_t bpf_fd;
		uint32_t file_flags;
	} get_attr = { (uint64_t)(uintptr_t)path, 0, 0 };

	long fd = th_sys(TAWC_SYS_bpf, 7 /* BPF_OBJ_GET */,
			 (long)&get_attr, sizeof(get_attr), 0, 0, 0);
	test_true(fd >= 0);

	uint32_t info[21];
	for (size_t i = 0; i < sizeof(info) / sizeof(info[0]); ++i)
		info[i] = 0xdeadbeefU;
	struct {
		uint32_t bpf_fd;
		uint32_t info_len;
		uint64_t info;
	} info_attr = { (uint32_t)fd, sizeof(info), (uint64_t)(uintptr_t)info };

	test_int_eq(th_sys(TAWC_SYS_bpf, 15 /* BPF_OBJ_GET_INFO_BY_FD */,
			   (long)&info_attr, sizeof(info_attr), 0, 0, 0), 0);
	/* struct bpf_map_info header: type, id, key_size, value_size */
	test_int_eq(info[0], want_type);
	test_int_eq(info[2], want_key);
	test_int_eq(info[3], want_val);

	close((int)fd);
}

/* Verify BPF_OBJ_GET_INFO_BY_FD metadata and substring ordering traps where
 * vendor/offload map names contain generic names (iface_stats_map, stats_map,
 * uid_permission_map). */
test(hosted_bpf_map_meta_and_ordering)
{
	th_view v;
	th_setup(&v, "ctl-bpf-meta");
	unsigned int prev_session = tawcroot_namespace.session;
	tawcroot_namespace.session |= TAWC_NS_INIT_SESSION;

	/* Ordering traps: specific names must match before generic substrings */
	check_bpf_map_meta(test_ctx, "/sys/fs/bpf/netd_shared/map_netd_vivo_iface_stats_map", 1, 4, 48);
	check_bpf_map_meta(test_ctx, "/sys/fs/bpf/netd_shared/map_netd_tether_stats_map", 1, 4, 48);
	check_bpf_map_meta(test_ctx, "/sys/fs/bpf/netd_shared/map_netd_iface_tcp_stats_map", 1, 4, 32);
	check_bpf_map_meta(test_ctx, "/sys/fs/bpf/netd_shared/map_netd_iface_tcp_ipv6_stats_map", 1, 4, 32);
	check_bpf_map_meta(test_ctx, "/sys/fs/bpf/netd_shared/map_netd_iface_tcp_uid_stats_map", 1, 4, 32);
	check_bpf_map_meta(test_ctx, "/sys/fs/bpf/netd_shared/map_netd_iface_udp_stats_map", 1, 4, 32);
	check_bpf_map_meta(test_ctx, "/sys/fs/bpf/netd_shared/map_netd_iface_udp_ipv6_stats_map", 1, 4, 32);
	check_bpf_map_meta(test_ctx, "/sys/fs/bpf/netd_shared/map_netd_iface_udp_uid_stats_map", 1, 4, 32);
	check_bpf_map_meta(test_ctx, "/sys/fs/bpf/netd_shared/map_netd_pack_stats_map", 1, 32, 32);
	check_bpf_map_meta(test_ctx, "/sys/fs/bpf/netd_shared/map_netd_uid_permission_chunk_map", 1, 4, 1024);

	/* Generic stats, permission, and policy maps */
	check_bpf_map_meta(test_ctx, "/sys/fs/bpf/netd_shared/map_netd_app_uid_stats_map", 1, 4, 32);
	check_bpf_map_meta(test_ctx, "/sys/fs/bpf/netd_shared/map_netd_iface_stats_map", 1, 4, 32);
	check_bpf_map_meta(test_ctx, "/sys/fs/bpf/netd_shared/map_netd_iface_index_name_map", 1, 4, 16);
	check_bpf_map_meta(test_ctx, "/sys/fs/bpf/netd_shared/map_netd_stats_map_A", 1, 16, 32);
	check_bpf_map_meta(test_ctx, "/sys/fs/bpf/netd_shared/map_netd_stats_map_B", 1, 16, 32);
	check_bpf_map_meta(test_ctx, "/sys/fs/bpf/netd_shared/map_netd_app_uid_dev_stats_map", 1, 16, 32);
	check_bpf_map_meta(test_ctx, "/sys/fs/bpf/netd_shared/map_netd_uid_permission_map", 1, 4, 1);
	check_bpf_map_meta(test_ctx, "/sys/fs/bpf/netd_shared/map_netd_blocked_ports_map", 2, 4, 8);
	check_bpf_map_meta(test_ctx, "/sys/fs/bpf/net_shared/map_clatd_clat_ingress6_map", 1, 36, 24);
	check_bpf_map_meta(test_ctx, "/sys/fs/bpf/net_shared/map_clatd_clat_egress4_map", 1, 8, 56);
	check_bpf_map_meta(test_ctx, "/sys/fs/bpf/net_shared/map_dscp_ipv4_dscp_policies_map", 2, 4, 48);
	check_bpf_map_meta(test_ctx, "/sys/fs/bpf/net_shared/map_dscp_ipv6_dscp_policies_map", 2, 4, 48);
	check_bpf_map_meta(test_ctx, "/sys/fs/bpf/netd_shared/map_netd_local_net_blocked_uid_map", 1, 4, 1);
	check_bpf_map_meta(test_ctx, "/sys/fs/bpf/netd_shared/map_netd_ingress_discard_map", 1, 16, 8);

	tawcroot_namespace.session = prev_session;
	th_teardown(&v);
}
