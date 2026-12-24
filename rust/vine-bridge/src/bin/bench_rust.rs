use std::env;
use std::os::unix::io::RawFd;
use std::thread;
use std::time::Instant;
use vine_bridge::{
    accept, close_fds, connect, listen, recv, send, VineBridgeHdr, VineSubsys,
    VINE_BRIDGE_HDR_SIZE, VINE_BRIDGE_MAX_FDS, VINE_BRIDGE_MAX_PAYLOAD, VINE_FLAG_RESPONSE,
};

fn peak_rss_kb() -> u64 {
    unsafe {
        let mut usage: libc::rusage = std::mem::zeroed();
        if libc::getrusage(libc::RUSAGE_SELF, &mut usage) == 0 {
            #[cfg(target_os = "macos")]
            {
                (usage.ru_maxrss as u64) / 1024
            }
            #[cfg(not(target_os = "macos"))]
            {
                usage.ru_maxrss as u64
            }
        } else {
            0
        }
    }
}

fn percentile(sorted: &[f64], p: f64) -> f64 {
    if sorted.is_empty() {
        return 0.0;
    }
    let idx = ((sorted.len() as f64 - 1.0) * p).round() as usize;
    sorted[idx.min(sorted.len() - 1)]
}

fn main() {
    let args: Vec<String> = env::args().collect();
    if args.len() < 4 {
        eprintln!("usage: bench_rust <ping|payload|scm_rights> <iters> <payload_bytes>");
        std::process::exit(2);
    }
    let mode = args[1].as_str();
    let iters: usize = args[2].parse().expect("invalid iters");
    let payload_bytes: usize = args[3].parse().expect("invalid payload_bytes");
    assert!(payload_bytes <= VINE_BRIDGE_MAX_PAYLOAD);

    let with_fd = mode == "scm_rights";
    let actual_payload = if mode == "ping" { 0 } else { payload_bytes };
    let warmup = (iters / 10).clamp(50, 1000);
    let total_iters = warmup + iters;

    let sock_path = format!(
        "/tmp/vine_bridge_bench_rust_{}_{}.sock",
        std::process::id(),
        mode
    );
    let lfd = listen(&sock_path, 0o600).expect("listen");

    let server = thread::spawn(move || {
        let cfd = accept(lfd).expect("accept");
        let mut hdr = VineBridgeHdr::default();
        let mut buf = vec![0u8; VINE_BRIDGE_MAX_PAYLOAD];
        let mut fds = [-1 as RawFd; VINE_BRIDGE_MAX_FDS];
        for i in 0..total_iters {
            let n = recv(cfd, &mut hdr, &mut buf, &mut fds).expect("server recv");
            assert!(n > 0, "unexpected EOF at iter {i}");
            if with_fd {
                close_fds(&mut fds);
            }
            send(
                cfd,
                hdr.subsys,
                hdr.opcode,
                VINE_FLAG_RESPONSE,
                hdr.seq,
                &[],
                &[],
            )
            .expect("server send ack");
        }
        unsafe {
            libc::close(cfd);
            libc::close(lfd);
        }
    });

    let cfd = connect(&sock_path).expect("connect");
    let send_buf = vec![0xABu8; actual_payload];
    let mut ack_hdr = VineBridgeHdr::default();
    let mut ack_buf = [0u8; 64];
    let mut ack_fds = [-1 as RawFd; VINE_BRIDGE_MAX_FDS];

    let mut pipe_fd = [-1 as RawFd; 2];
    if with_fd {
        assert_eq!(unsafe { libc::pipe(pipe_fd.as_mut_ptr()) }, 0);
    }

    let mut samples_us = Vec::with_capacity(iters);
    let mut bench_start = Instant::now();

    for i in 0..total_iters {
        if i == warmup {
            bench_start = Instant::now();
        }
        let t0 = Instant::now();
        let fds_slice: &[RawFd] = if with_fd { &pipe_fd[0..1] } else { &[] };
        send(
            cfd,
            VineSubsys::Ctrl as u16,
            2,
            0,
            i as u32,
            &send_buf,
            fds_slice,
        )
        .expect("client send");
        let n = recv(cfd, &mut ack_hdr, &mut ack_buf, &mut ack_fds).expect("client recv");
        assert_eq!(n, VINE_BRIDGE_HDR_SIZE);
        let dt_us = t0.elapsed().as_secs_f64() * 1e6;
        if i >= warmup {
            samples_us.push(dt_us);
        }
    }

    let total_s = bench_start.elapsed().as_secs_f64();
    if with_fd {
        close_fds(&mut pipe_fd);
    }
    unsafe { libc::close(cfd) };
    server.join().expect("server join");
    let _ = std::fs::remove_file(&sock_path);

    samples_us.sort_by(|a, b| a.partial_cmp(b).unwrap());
    let total_msgs = (iters * 2) as f64;
    let msgs_per_sec = total_msgs / total_s;
    let bytes_moved = (iters * (actual_payload + 2 * VINE_BRIDGE_HDR_SIZE)) as f64;
    let throughput_mb_s = (bytes_moved / (1024.0 * 1024.0)) / total_s;

    println!(
        "{{\"impl\":\"rust\",\"mode\":\"{}\",\"iters\":{},\"payload_bytes\":{},\"total_ms\":{:.3},\"msgs_per_sec\":{:.1},\"throughput_mb_s\":{:.2},\"p50_us\":{:.2},\"p95_us\":{:.2},\"p99_us\":{:.2},\"peak_rss_kb\":{}}}",
        mode,
        iters,
        actual_payload,
        total_s * 1000.0,
        msgs_per_sec,
        throughput_mb_s,
        percentile(&samples_us, 0.50),
        percentile(&samples_us, 0.95),
        percentile(&samples_us, 0.99),
        peak_rss_kb()
    );
}
