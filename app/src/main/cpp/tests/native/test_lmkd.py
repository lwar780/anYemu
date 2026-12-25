#!/usr/bin/env python3
"""vine_lmkd against processes system_server would have told it about:
- over its budget it kills the least important cached app and keeps the rest
- uses Pss+SwapPss from smaps_rollup (does not multiply shared zygote pages),
  falling back to status (RssAnon+VmSwap) and then statm when unreadable
- under host memory pressure, kills cached apps before previous/background apps,
  and never kills foreground or persistent processes

Usage: test_lmkd.py VINE_LMKD"""
import os
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import time

lmkd_bin = sys.argv[1]
failures = 0
checks = 0


def check(cond, msg):
    global failures, checks
    checks += 1
    if not cond:
        failures += 1
        print("  FAIL", msg)


def ints(*v):
    return struct.pack("!%di" % len(v), *v)


def alive(proc):
    return proc.poll() is None


def recv_ints(sock):
    data = sock.recv(64)
    return struct.unpack("!%di" % (len(data) // 4), data)


def start_lmkd(budget_mb, proc_root=None):
    tmp = tempfile.mkdtemp()
    path = os.path.join(tmp, "lmkd")
    cmd = [lmkd_bin, "--budget-mb", str(budget_mb)]
    if proc_root is not None:
        cmd += ["--proc-root", proc_root]
    cmd.append(path)
    lmkd = subprocess.Popen(cmd, stderr=subprocess.PIPE, text=True)
    for _ in range(50):
        if os.path.exists(path):
            break
        time.sleep(0.05)
    ams = socket.socket(socket.AF_UNIX, socket.SOCK_SEQPACKET)
    ams.connect(path)
    ams.send(ints(5, 0))  # LMK_SUBSCRIBE kill events
    ams.settimeout(5)
    return lmkd, ams, tmp


def stop_lmkd(lmkd, ams, procs, tmp):
    ams.close()
    for p in procs:
        if alive(p):
            p.kill()
        p.wait()
    lmkd.kill()
    err = lmkd.communicate()[1]
    shutil.rmtree(tmp, ignore_errors=True)
    return err


def write_file(path, text, mode=None):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as f:
        f.write(text)
    if mode is not None:
        os.chmod(path, mode)


def write_fake_proc(proc_root, pid, pss=None, swap_pss=0, rss_anon=None,
                    vm_swap=0, statm=None, smaps_unreadable=False,
                    status_unreadable=False):
    d = os.path.join(proc_root, str(pid))
    os.makedirs(d, exist_ok=True)
    if pss is not None:
        write_file(
            os.path.join(d, "smaps_rollup"),
            "0000-1000 ---p 0 00:00 0 [rollup]\n"
            f"Rss: {pss * 4} kB\n"
            f"Pss: {pss} kB\n"
            f"SwapPss: {swap_pss} kB\n",
            0o000 if smaps_unreadable else None,
        )
    if rss_anon is not None:
        write_file(
            os.path.join(d, "status"),
            f"Name:\tfake\nRssAnon:\t{rss_anon} kB\nVmSwap:\t{vm_swap} kB\n",
            0o000 if status_unreadable else None,
        )
    if statm is not None:
        size, resident, shared = statm
        write_file(os.path.join(d, "statm"), f"{size} {resident} {shared} 0 0 0 0\n")


def write_meminfo(proc_root, total_kb, avail_kb):
    write_file(
        os.path.join(proc_root, "meminfo"),
        f"MemTotal:       {total_kb} kB\nMemAvailable:   {avail_kb} kB\n",
    )


def spawn_sleeper():
    return subprocess.Popen([sys.executable, "-c", "import time; time.sleep(60)"])


# --- Test 1: real /proc end-to-end ---
lmkd, ams, tmp = start_lmkd(1)  # 1 MB: any app is over it
code = "import time; b = bytearray(%d); time.sleep(60)"
top = subprocess.Popen([sys.executable, "-c", code % (1 << 20)])
small = subprocess.Popen([sys.executable, "-c", code % (1 << 20)])
big = subprocess.Popen([sys.executable, "-c", code % (64 << 20)])
time.sleep(0.5)
ams.send(ints(1, top.pid, 10100, 0))       # LMK_PROCPRIO: foreground
ams.send(ints(1, small.pid, 10101, 950))   # cached
ams.send(ints(1, big.pid, 10102, 950))     # cached, bigger

note = recv_ints(ams)
check(note[:2] == (6, big.pid), "the bigger cached app is killed first (%s)" % (note,))
note = recv_ints(ams)
check(note[:2] == (6, small.pid), "then the other cached app (%s)" % (note,))
time.sleep(1.5)
check(alive(top), "the foreground app is never killed for the budget")
check(not alive(big) or big.wait(1) is not None, "killed")

ams.send(ints(4, 0, 1000))  # LMK_GETKILLCNT
check(recv_ints(ams) == (4, 2), "kill count")
ams.send(ints(7))  # LMK_UPDATE_PROPS
check(recv_ints(ams) == (7, 0), "props reload answered")

err = stop_lmkd(lmkd, ams, (top, small, big), tmp)
check("killed pid %d" % big.pid in err, "kills are logged")


# --- Test 2: smaps_rollup Pss+SwapPss does not overcount shared pages ---
proc_root = tempfile.mkdtemp()
try:
    write_meminfo(proc_root, 16 * 1024 * 1024, 12 * 1024 * 1024)
    a = spawn_sleeper()
    b = spawn_sleeper()
    # Both report huge RssAnon (60 MB each -> 120 MB > 100 MB budget) and huge
    # statm private pages, but Pss+SwapPss is only 30 MB each (60 MB <= 100 MB).
    write_fake_proc(proc_root, a.pid, pss=20 * 1024, swap_pss=10 * 1024,
                    rss_anon=60 * 1024, statm=(20000, 15000, 0))
    write_fake_proc(proc_root, b.pid, pss=20 * 1024, swap_pss=10 * 1024,
                    rss_anon=60 * 1024, statm=(20000, 15000, 0))
    lmkd, ams, tmp = start_lmkd(100, proc_root)
    ams.send(ints(1, a.pid, 10101, 950))
    ams.send(ints(1, b.pid, 10102, 950))
    time.sleep(2.2)
    check(alive(a) and alive(b), "smaps_rollup Pss+SwapPss under budget keeps both cached apps alive")
    stop_lmkd(lmkd, ams, (a, b), tmp)
finally:
    shutil.rmtree(proc_root, ignore_errors=True)


# --- Test 3: SwapPss pushes total over budget ---
proc_root = tempfile.mkdtemp()
try:
    write_meminfo(proc_root, 16 * 1024 * 1024, 12 * 1024 * 1024)
    a = spawn_sleeper()
    b = spawn_sleeper()
    # Pss alone (40+40=80 MB) is under 100 MB, but SwapPss (0+30=30 MB) pushes total to 110 MB.
    write_fake_proc(proc_root, a.pid, pss=40 * 1024, swap_pss=0)
    write_fake_proc(proc_root, b.pid, pss=40 * 1024, swap_pss=30 * 1024)
    lmkd, ams, tmp = start_lmkd(100, proc_root)
    ams.send(ints(1, a.pid, 10101, 950))
    ams.send(ints(1, b.pid, 10102, 950))
    note = recv_ints(ams)
    check(note[:2] == (6, b.pid), "SwapPss included: b killed first (%s)" % (note,))
    time.sleep(1.5)
    check(alive(a), "after b killed, remaining Pss is under budget so a survives")
    stop_lmkd(lmkd, ams, (a, b), tmp)
finally:
    shutil.rmtree(proc_root, ignore_errors=True)


# --- Test 4: fallback to status (RssAnon+VmSwap) when smaps_rollup unreadable ---
proc_root = tempfile.mkdtemp()
try:
    write_meminfo(proc_root, 16 * 1024 * 1024, 12 * 1024 * 1024)
    a = spawn_sleeper()
    b = spawn_sleeper()
    # No smaps_rollup file; falls back to status RssAnon+VmSwap.
    write_fake_proc(proc_root, a.pid, rss_anon=30 * 1024, vm_swap=10 * 1024)
    write_fake_proc(proc_root, b.pid, rss_anon=40 * 1024, vm_swap=40 * 1024)
    lmkd, ams, tmp = start_lmkd(100, proc_root)
    ams.send(ints(1, a.pid, 10101, 950))
    ams.send(ints(1, b.pid, 10102, 950))
    note = recv_ints(ams)
    check(note[:2] == (6, b.pid), "status fallback kills larger RssAnon+VmSwap (%s)" % (note,))
    stop_lmkd(lmkd, ams, (a, b), tmp)
finally:
    shutil.rmtree(proc_root, ignore_errors=True)


# --- Test 5: fallback to statm when smaps_rollup and status are missing ---
proc_root = tempfile.mkdtemp()
try:
    write_meminfo(proc_root, 16 * 1024 * 1024, 12 * 1024 * 1024)
    page_kb = os.sysconf("SC_PAGESIZE") // 1024
    # 120 MB private in statm (> 100 MB budget)
    priv_pages = (120 * 1024) // page_kb
    a = spawn_sleeper()
    write_fake_proc(proc_root, a.pid, statm=(priv_pages + 1000, priv_pages + 500, 500))
    lmkd, ams, tmp = start_lmkd(100, proc_root)
    ams.send(ints(1, a.pid, 10101, 950))
    note = recv_ints(ams)
    check(note[:2] == (6, a.pid), "statm fallback kills over-budget cached app (%s)" % (note,))
    stop_lmkd(lmkd, ams, (a,), tmp)
finally:
    shutil.rmtree(proc_root, ignore_errors=True)


# --- Test 6: kill order under severe host pressure (avail < total/16) ---
proc_root = tempfile.mkdtemp()
try:
    # 16 GB total, 512 MB available (< 1/16)
    write_meminfo(proc_root, 16 * 1024 * 1024, 512 * 1024)
    persistent = spawn_sleeper()
    fg = spawn_sleeper()
    prev = spawn_sleeper()
    cached_lo = spawn_sleeper()
    cached_hi = spawn_sleeper()
    for p in (persistent, fg, prev, cached_lo, cached_hi):
        write_fake_proc(proc_root, p.pid, pss=1024, swap_pss=0)
    lmkd, ams, tmp = start_lmkd(4096, proc_root)
    ams.send(ints(1, persistent.pid, 1000, -800))
    ams.send(ints(1, fg.pid, 10100, 0))
    ams.send(ints(1, prev.pid, 10101, 700))
    ams.send(ints(1, cached_lo.pid, 10102, 900))
    ams.send(ints(1, cached_hi.pid, 10103, 950))

    check(recv_ints(ams)[:2] == (6, cached_hi.pid), "severe host pressure kills adj 950 first")
    check(recv_ints(ams)[:2] == (6, cached_lo.pid), "then adj 900 before adj 700")
    check(recv_ints(ams)[:2] == (6, prev.pid), "then adj 700")
    time.sleep(1.5)
    check(alive(fg), "foreground process is never killed")
    check(alive(persistent), "persistent process is never killed")
    stop_lmkd(lmkd, ams, (persistent, fg, prev, cached_lo, cached_hi), tmp)
finally:
    shutil.rmtree(proc_root, ignore_errors=True)


# --- Test 7: MemAvailable == 0 still triggers host pressure kills ---
proc_root = tempfile.mkdtemp()
try:
    write_meminfo(proc_root, 16 * 1024 * 1024, 0)
    fg = spawn_sleeper()
    cached = spawn_sleeper()
    write_fake_proc(proc_root, fg.pid, pss=1024)
    write_fake_proc(proc_root, cached.pid, pss=1024)
    lmkd, ams, tmp = start_lmkd(4096, proc_root)
    ams.send(ints(1, fg.pid, 10100, 0))
    ams.send(ints(1, cached.pid, 10101, 950))
    check(recv_ints(ams)[:2] == (6, cached.pid), "MemAvailable=0 kills cached app")
    time.sleep(1.0)
    check(alive(fg), "MemAvailable=0 still never kills foreground app")
    stop_lmkd(lmkd, ams, (fg, cached), tmp)
finally:
    shutil.rmtree(proc_root, ignore_errors=True)


print("%d checks, %d failed" % (checks, failures))
sys.exit(1 if failures else 0)
