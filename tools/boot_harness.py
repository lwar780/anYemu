#!/usr/bin/env python3
"""Config-driven boot diagnosis and retry harness for anYemu rootless instances.

Usage:
  python3 tools/boot_harness.py diagnose --serial 192.168.1.50:43215 --instance <id>
  python3 tools/boot_harness.py apply    --serial 192.168.1.50:43215 --instance <id> --strategy <id>
  python3 tools/boot_harness.py report   --local-dir /tmp/logs [--json]
  python3 tools/boot_harness.py watch    --serial ... --instance ... --apply-known

It reads strategies/boot-strategies.json, fetches guest kmsg / init.log /
preboot.log via adb run-as (or a local log dir for tests), identifies known
failure classes, applies runtime debug hooks via the app sandbox, and writes
diagnostics/latest-diagnosis.json plus diagnostics/unknown-blockers.json for
anything not covered by a strategy.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_CONFIG = ROOT / "strategies" / "boot-strategies.json"
DEFAULT_PACKAGE = "com.hexadecinull.vineos.debug"
DEFAULT_ADB = os.environ.get("ADB", "adb")


def run(cmd, input_text=None, check=False):
    p = subprocess.run(cmd, input=input_text, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    if check and p.returncode != 0:
        raise RuntimeError(f"command failed: {' '.join(cmd)}\n{p.stderr}")
    return p


def adb(serial, args, check=True, input_text=None):
    cmd = [DEFAULT_ADB]
    if serial:
        cmd += ["-s", serial]
    cmd += args
    return run(cmd, input_text=input_text, check=check)


def load_config(path=DEFAULT_CONFIG):
    data = json.loads(Path(path).read_text())
    strategies = data.get("strategies", [])
    for s in strategies:
        s["_patterns"] = [re.compile(p, re.I) for p in s.get("match", [])]
    return data


def find_strategies(text, config):
    hits = []
    for s in config["strategies"]:
        matched = []
        for rx in s["_patterns"]:
            m = rx.search(text)
            if m:
                matched.append(m.group(0)[:200])
        if matched:
            hits.append({"id": s["id"], "description": s.get("description", ""),
                         "matches": matched, "action": s.get("action", {})})
    return hits


def diagnosis_for_text(text, config, source="local"):
    hits = find_strategies(text, config)
    # de-duplicate + keep config order
    seen = set()
    out = []
    for h in hits:
        if h["id"] not in seen:
            seen.add(h["id"])
            out.append(h)
    lines = [l.strip("\x00\r") for l in text.splitlines() if l.strip("\x00\r")]
    fatal = next((l for l in lines if re.search(r"InitFatalReboot|FATAL|Fatal signal|Signal 6|exited with status", l, re.I)), "")
    excerpt = lines[-40:]
    # include context around first fatal
    for i, l in enumerate(lines):
        if re.search(r"InitFatalReboot|signal 6|exited with status|FATAL", l, re.I):
            excerpt = lines[max(0, i-25):i+8]
            break
    return {
        "ok": True,
        "source": source,
        "known": bool(out),
        "strategies": out,
        "fatal_line": fatal[:300],
        "excerpt": excerpt,
        "recommendation": ("apply: " + out[0]["id"]) if out else "unknown blocker — record excerpt for next build",
    }


def fetch_device_logs(serial, package, instance):
    base = f"files/instances/{instance}"
    files = {
        "kmsg": f"{base}/rootless/rootfs/dev/kmsg",
        "last_kmsg.log": f"{base}/rootless/logs/last_kmsg.log",
        "init.log": f"{base}/rootless/logs/init.log",
        "preboot.log": f"{base}/rootless/logs/preboot.log",
        "prepare.log": f"{base}/rootless/logs/prepare.log",
        "boot_logcat.log": f"{base}/rootless/data/boot_logcat.log",
        "last_logcat.log": f"{base}/rootless/data/last_logcat.log",
        "boot_props.txt": f"{base}/rootless/data/boot_props.txt",
        "boot_ps.txt": f"{base}/rootless/data/boot_ps.txt",
        "boot_probe.log": f"{base}/rootless/data/boot_probe.log",
        "vold.log": f"{base}/rootless/data/vold.log",
    }
    texts = {}
    for name, path in files.items():
        p = adb(serial, ["exec-out", "run-as", package, "sh", "-c",
                         f"if [ -f '{path}' ]; then tr '\\0' '\\n' < '{path}'; fi"],
                check=False)
        if p.returncode == 0 and p.stdout:
            texts[name] = p.stdout
    return texts


def list_instances(serial, package):
    p = adb(serial, ["shell", "run-as", package, "sh", "-c",
                     "ls files/instances 2>/dev/null"], check=False)
    return [x.strip() for x in p.stdout.splitlines() if x.strip()]


def apply_strategy(serial, package, instance, strategy, config):
    action = strategy.get("action", {})
    typ = action.get("type")
    if typ == "requires_build_fix":
        return {"applied": False, "reason": "requires_build_fix", "commit": action.get("commit"),
                "hint": action.get("hint")}
    if typ != "append_preboot":
        return {"applied": False, "reason": f"unknown action type {typ}"}
    if not serial:
        return {"applied": False, "reason": "no serial; cannot apply to device"}
    script = action.get("script", "")
    if not script:
        return {"applied": False, "reason": "empty preboot script"}
    debug_dir = f"files/instances/{instance}/debug"
    preboot = f"{debug_dir}/preboot.sh"
    marker = f"# strategy: {strategy['id']}"
    # read existing preboot.sh to avoid duplicate application
    p = adb(serial, ["exec-out", "run-as", package, "sh", "-c",
                     f"if [ -f '{preboot}' ]; then cat '{preboot}'; fi"], check=False)
    existing = p.stdout if p.returncode == 0 else ""
    if marker in existing:
        return {"applied": False, "reason": "strategy already present in preboot.sh", "marker": marker}
    snippet = f"{marker}\n{script}\n"
    # Write through the app's own stdin so the app UID can create the file even
    # though /data/local/tmp is not readable from the sandbox.
    adb(serial, ["shell", "run-as", package, "sh", "-c",
                 f"mkdir -p '{debug_dir}' && cat >> '{preboot}'"],
        check=True, input_text=snippet)
    return {"applied": True, "preboot": preboot, "marker": marker}


def write_reports(diag, out_dir=ROOT / "diagnostics"):
    out_dir.mkdir(parents=True, exist_ok=True)
    (out_dir / "latest-diagnosis.json").write_text(json.dumps(diag, indent=2) + "\n")
    if not diag.get("known"):
        unknown_path = out_dir / "unknown-blockers.jsonl"
        rec = {"time": time.strftime("%Y-%m-%dT%H:%M:%S%z"), "fatal_line": diag.get("fatal_line"),
               "excerpt": diag.get("excerpt")}
        with unknown_path.open("a") as f:
            f.write(json.dumps(rec) + "\n")
        # also write a human-readable report for the next build
        report = out_dir / "unknown-blocker.md"
        report.write_text("# Unknown blocker\n\n" + "\n".join(diag.get("excerpt", [])) + "\n")
    else:
        report = out_dir / "latest-diagnosis.md"
        report.write_text("# Diagnosis\n\n" + "\n".join(
            f"- `{s['id']}`: {s['description']} ({'; '.join(s['matches'])})" for s in diag["strategies"])
            + "\n\nFatal: " + (diag.get("fatal_line") or "") + "\n\n```\n" +
            "\n".join(diag.get("excerpt", [])) + "\n```\n")
    return out_dir / "latest-diagnosis.json"


def diagnose_device(args):
    global DEFAULT_ADB
    if args.adb:
        DEFAULT_ADB = args.adb
    package = args.package
    instance = args.instance or (list_instances(args.serial, package) or [""])[0]
    if not instance:
        raise SystemExit("no instance found; pass --instance")
    texts = fetch_device_logs(args.serial, package, instance)
    combined = "\n".join(f"=== {k} ===\n{v}" for k, v in texts.items())
    config = load_config(args.config)
    diag = diagnosis_for_text(combined, config, source=f"adb:{args.serial}/{instance}")
    diag["instance"] = instance
    diag["package"] = package
    diag["log_files"] = list(texts)
    if args.json:
        print(json.dumps(diag, indent=2))
    else:
        print(f"instance={instance} known={diag['known']} recommendation={diag['recommendation']}")
        for s in diag["strategies"]:
            print(f"  [{s['id']}] {s['description']} :: {s['matches'][:3]} action={s['action'].get('type')}")
        if diag["fatal_line"]:
            print("  fatal:", diag["fatal_line"][:200])
    if args.write_report:
        p = write_reports(diag, ROOT / "diagnostics")
        if not args.json:
            print("report:", p)
    return diag


def ui_tap_start(serial):
    """Best-effort restart of a rootless instance via the app UI."""
    p = adb(serial, ["shell", "am", "force-stop", "com.hexadecinull.vineos.debug"], check=False)
    adb(serial, ["shell", "monkey", "-p", "com.hexadecinull.vineos.debug",
                 "-c", "android.intent.category.LAUNCHER", "1"], check=False)
    time.sleep(3)
    adb(serial, ["shell", "uiautomator", "dump", "/sdcard/anemu-ui.xml"], check=False)
    p = adb(serial, ["exec-out", "cat", "/sdcard/anemu-ui.xml"], check=False)
    xml = p.stdout
    m = re.search(r'content-desc="Start [^"]*"[^>]*bounds="\[(\d+),(\d+)\]\[(\d+),(\d+)\]"', xml)
    if not m:
        return False
    x1, y1, x2, y2 = map(int, m.groups())
    adb(serial, ["shell", "input", "tap", str((x1+x2)//2), str((y1+y2)//2)], check=False)
    return True


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    common = argparse.ArgumentParser(add_help=False)
    common.add_argument("--serial", default=os.environ.get("ANDROID_SERIAL"))
    common.add_argument("--package", default=DEFAULT_PACKAGE)
    common.add_argument("--instance", default="")
    common.add_argument("--adb", default=os.environ.get("ADB", "adb"))
    common.add_argument("--config", default=str(DEFAULT_CONFIG))
    common.add_argument("--json", action="store_true")
    common.add_argument("--write-report", action="store_true")

    d = sub.add_parser("diagnose", parents=[common])
    d.set_defaults(func=diagnose_device)

    a = sub.add_parser("apply", parents=[common])
    a.add_argument("--strategy", required=True)
    def apply_cmd(args):
        config = load_config(args.config)
        inst = args.instance or (list_instances(args.serial, args.package) or [""])[0]
        s = next(x for x in config["strategies"] if x["id"] == args.strategy)
        r = apply_strategy(args.serial, args.package, inst, s, config)
        print(json.dumps(r, indent=2))
        return r
    a.set_defaults(func=apply_cmd)

    r = sub.add_parser("report", parents=[common])
    r.add_argument("--local-dir", default="")
    def report_cmd(args):
        if args.local_dir:
            texts = []
            for p in Path(args.local_dir).glob("*"):
                if p.is_file():
                    texts.append(f"=== {p.name} ===\n" + p.read_text(errors="ignore").replace("\x00", "\n"))
            diag = diagnosis_for_text("\n".join(texts), load_config(args.config), source=args.local_dir)
        else:
            diag = diagnose_device(args)
            return diag
        if args.json:
            print(json.dumps(diag, indent=2))
        else:
            print(f"known={diag['known']} recommendation={diag['recommendation']}")
            for s in diag["strategies"]:
                print(f"  [{s['id']}] {s['description']} action={s['action'].get('type')}")
        if args.write_report:
            print("report:", write_reports(diag, ROOT / "diagnostics"))
        return diag
    r.set_defaults(func=report_cmd)

    w = sub.add_parser("watch", parents=[common])
    w.add_argument("--apply-known", action="store_true")
    w.add_argument("--max-attempts", type=int, default=3)
    w.add_argument("--interval", type=int, default=15)
    w.add_argument("--restart-ui", action="store_true")
    def watch_cmd(args):
        for attempt in range(1, args.max_attempts + 1):
            diag = diagnose_device(args)
            if args.write_report:
                write_reports(diag, ROOT / "diagnostics")
            if not diag["known"]:
                print(f"attempt {attempt}: unknown blocker; report written")
                return 2
            applied = False
            if args.apply_known:
                for s in diag["strategies"]:
                    if s["action"].get("type") == "append_preboot":
                        res = apply_strategy(args.serial, args.package, diag["instance"], s, load_config(args.config))
                        print("apply", s["id"], json.dumps(res))
                        applied = applied or res.get("applied")
                if not applied:
                    print("known blockers require build fixes:", [s["id"] for s in diag["strategies"]])
                    return 1
            if applied:
                if getattr(args, "restart_ui", False):
                    ok = ui_tap_start(args.serial)
                    print("restart_ui:", ok)
                    if ok:
                        time.sleep(max(2, args.interval))
                        continue
                print(f"attempt {attempt}: applied strategy; restart the instance to retry")
                return 0
            print(f"attempt {attempt}: no applied runtime strategy")
            return 0
        return 1
    w.set_defaults(func=watch_cmd)

    args = ap.parse_args()
    res = args.func(args)
    if isinstance(res, dict) and res.get("applied") is False and res.get("reason") == "requires_build_fix":
        sys.exit(1)
    if isinstance(res, dict) and res.get("known") is False:
        sys.exit(2)


if __name__ == "__main__":
    main()
