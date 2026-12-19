#!/usr/bin/env python3
"""Background factory: discover latest ROM sources, download them, verify/package
them into .vrom boxes, split them for GitHub Releases, and write a manifest.

Uses only Python stdlib plus the repo's rom/build_box.py. Run from the repo root.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import lzma
import os
import re
import shutil
import subprocess
import sys
import tarfile
import time
import urllib.parse
import urllib.request
import xml.etree.ElementTree as ET
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BOXES = ROOT / "boxes"
UA = "anYemu-gsi-factory/1.0 (+https://github.com/lwar780/anYemu)"
RELEASE_CHUNK = 1700 * 1024 * 1024


def log(*a):
    print(*a, file=sys.stderr, flush=True)


def fetch_bytes(url: str, timeout: int = 60) -> bytes:
    req = urllib.request.Request(url, headers={"User-Agent": UA})
    with urllib.request.urlopen(req, timeout=timeout) as r:
        return r.read()


def download(url: str, dest: Path) -> None:
    dest.parent.mkdir(parents=True, exist_ok=True)
    if dest.exists() and dest.stat().st_size > 0:
        log(f"cache hit {dest}")
        return
    log(f"downloading {url}")
    req = urllib.request.Request(url, headers={"User-Agent": UA})
    tmp = dest.with_suffix(dest.suffix + ".part")
    with urllib.request.urlopen(req, timeout=120) as r, open(tmp, "wb") as f:
        while True:
            b = r.read(1 << 20)
            if not b:
                break
            f.write(b)
    tmp.replace(dest)
    log(f"downloaded {dest} ({dest.stat().st_size} bytes)")


def sha256_of(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest()


def box_files(names: list[str] | None = None) -> list[Path]:
    files = sorted(BOXES.glob("*.box.json"))
    if not names:
        return files
    wanted = {n.strip() for n in names if n.strip()}
    out = []
    for p in files:
        if p.name in wanted or p.name[:-9] in wanted or json.loads(p.read_text()).get("id") in wanted:
            out.append(p)
    missing = wanted - {p.name[:-9] for p in out} - {p.name for p in out} - {json.loads(p.read_text()).get("id") for p in out}
    if missing:
        raise SystemExit(f"unknown boxes: {', '.join(sorted(missing))}")
    return out


def research_source(box: dict) -> tuple[str, str | None, bool]:
    """Return (resolved_url, discovered_name, changed)."""
    current = box.get("systemSource", "")
    cfg = box.get("research") or {}
    rss = cfg.get("rss")
    if not rss:
        return current, None, False
    try:
        root = ET.fromstring(fetch_bytes(rss))
    except Exception as e:
        log(f"research failed for {box.get('id')}: {e}; keeping configured source")
        return current, None, False
    include = cfg.get("include")
    rx = re.compile(include) if include else None
    items = []
    for it in root.iter("item"):
        title = (it.findtext("title") or "").strip()
        link = (it.findtext("link") or "").strip()
        date = (it.findtext("pubDate") or "").strip()
        ts = 0
        try:
            from email.utils import parsedate_to_datetime
            ts = int(parsedate_to_datetime(date).timestamp())
        except Exception:
            pass
        if link and (rx is None or rx.search(title) or rx.search(link)):
            items.append((ts, title, link))
    if not items:
        return current, None, False
    items.sort(reverse=True)
    _, title, link = items[0]
    if "sourceforge.net/projects/" in link and not link.rstrip("/").endswith("/download"):
        link = link.rstrip("/") + "/download"
    return link, title, link != current


def discover(names: list[str] | None, output: Path) -> None:
    plan = {"boxes": []}
    for f in box_files(names):
        box = json.loads(f.read_text())
        source, latest_name, changed = research_source(box)
        plan["boxes"].append({
            "box": f.name[:-9],
            "file": f.name,
            "id": box.get("id"),
            "uiName": box.get("uiName"),
            "configuredSource": box.get("systemSource"),
            "resolvedSource": source,
            "discoveredName": latest_name,
            "changed": changed,
            "androidVersion": box.get("androidVersion"),
            "apiLevel": box.get("apiLevel"),
        })
        log(f"{f.name}: {'NEW ' + str(latest_name) if changed else 'current'}")
    output.write_text(json.dumps(plan, indent=2) + "\n")
    print(json.dumps(plan))


def extract_system(download_path: Path, images: Path) -> str:
    images.mkdir(parents=True, exist_ok=True)
    target = images / "system.img"
    low = download_path.name.lower()
    if low.endswith(".zip"):
        with zipfile.ZipFile(download_path) as z:
            names = [n for n in z.namelist() if n.lower().endswith("system.img")]
            if not names:
                raise SystemExit(f"no system.img inside {download_path}: {z.namelist()[:10]}")
            with z.open(names[0]) as src, open(target, "wb") as dst:
                shutil.copyfileobj(src, dst, 1 << 20)
    elif low.endswith(".xz"):
        with lzma.open(download_path, "rb") as src, open(target, "wb") as dst:
            shutil.copyfileobj(src, dst, 1 << 20)
    elif low.endswith(".img"):
        shutil.copyfile(download_path, target)
    else:
        raise SystemExit(f"unsupported system archive: {download_path}")
    log(f"extracted {target} ({target.stat().st_size} bytes)")
    return target


def vendor_url(vendor_source: str) -> str:
    if not vendor_source:
        return ""
    if vendor_source.lower().endswith(".json"):
        data = json.loads(fetch_bytes(vendor_source))
        resp = data.get("response", data)
        if isinstance(resp, list) and resp:
            resp = resp[0]
        return resp.get("url") or resp.get("download_url") or ""
    return vendor_source


def extract_vendor(vendor_source: str, work: Path, images: Path) -> None:
    if not vendor_source:
        return
    url = vendor_url(vendor_source)
    if not url:
        raise SystemExit(f"could not resolve vendor URL from {vendor_source}")
    dl = work / ("vendor-" + os.path.basename(urllib.parse.urlparse(url).path))
    if dl.suffix == "":
        dl = dl.with_suffix(".zip")
    download(url, dl)
    target = images / "vendor.img"
    if dl.name.lower().endswith(".zip"):
        with zipfile.ZipFile(dl) as z:
            names = [n for n in z.namelist() if n.lower().endswith("vendor.img")]
            if not names:
                raise SystemExit(f"no vendor.img inside {dl}: {z.namelist()[:10]}")
            with z.open(names[0]) as src, open(target, "wb") as dst:
                shutil.copyfileobj(src, dst, 1 << 20)
    elif dl.name.lower().endswith(".img"):
        shutil.copyfile(dl, target)
    else:
        raise SystemExit(f"unsupported vendor archive: {dl}")
    log(f"extracted {target} ({target.stat().st_size} bytes)")


def split_file(path: Path, out_dir: Path, chunk_size: int) -> list[Path]:
    chunks = []
    with open(path, "rb") as src:
        idx = 1
        while True:
            b = src.read(min(chunk_size, 1 << 20))
            if not b:
                break
            # accumulate to chunk_size without holding the whole chunk twice
            part = out_dir / f"{path.name}.part{idx:03d}"
            with open(part, "wb") as dst:
                dst.write(b)
                written = len(b)
                while written < chunk_size:
                    b2 = src.read(min(chunk_size - written, 1 << 20))
                    if not b2:
                        break
                    dst.write(b2)
                    written += len(b2)
            chunks.append(part)
            if written < chunk_size:
                break
            idx += 1
    return chunks


def prepare(box_path: Path, plan_path: Path, out_root: Path, chunk_mib: int) -> None:
    box = json.loads(box_path.read_text())
    box_key = box_path.name[:-9]
    source = box.get("systemSource", "")
    resolved_from = None
    if plan_path.exists():
        plan = json.loads(plan_path.read_text())
        for e in plan.get("boxes", []):
            if e.get("box") == box_key or e.get("id") == box.get("id"):
                if e.get("resolvedSource"):
                    source = e["resolvedSource"]
                    resolved_from = e.get("configuredSource")
                break
    if not source:
        raise SystemExit(f"{box_path}: no systemSource")
    out = out_root / box_key
    out.mkdir(parents=True, exist_ok=True)
    work = (out / "work").resolve()
    work.mkdir(parents=True, exist_ok=True)
    images = work / "images"
    dl = work / ("system-" + os.path.basename(urllib.parse.urlparse(source).path))
    if dl.suffix == "":
        dl = dl.with_suffix(".zip")
    download(source, dl)
    if box.get("systemSha256") and dl.stat().st_size < 2_000_000_000:
        got = sha256_of(dl)
        if got != box["systemSha256"]:
            log(f"warning: sha256 mismatch for {dl}: {got}")
    extract_system(dl, images)
    extract_vendor(box.get("vendorSource", ""), work, images)
    vrom = out / f"{box_key}.vrom"
    subprocess.run([sys.executable, str(ROOT / "rom" / "build_box.py"), str(box_path), str(images), str(vrom)], check=True)
    # remove intermediate images immediately to keep disk usage low
    shutil.rmtree(work, ignore_errors=True)
    chunks = []
    if vrom.stat().st_size > chunk_mib * 1024 * 1024:
        chunks = split_file(vrom, out, chunk_mib * 1024 * 1024)
        vrom.unlink()
    else:
        chunks = [vrom]
    manifest = {
        "box": box_key,
        "id": box.get("id"),
        "uiName": box.get("uiName"),
        "androidVersion": box.get("androidVersion"),
        "apiLevel": box.get("apiLevel"),
        "source": source,
        "configuredSource": resolved_from,
        "boxJson": box,
        "artifacts": [{"name": p.name, "size": p.stat().st_size, "sha256": sha256_of(p)} for p in chunks],
    }
    (out / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    notes = [
        f"# GSI Factory — {box.get('uiName', box_key)}",
        "",
        f"- box: `{box_key}`",
        f"- source: {source}",
        f"- android: {box.get('androidVersion')} / API {box.get('apiLevel')}",
        "",
        "Download all `.partNNN` files plus `manifest.json`; reassemble with:",
        "",
        "```bash",
        f"cat {box_key}.vrom.part* > {box_key}.vrom",
        "```",
        "",
        "Or recreate from parts listed in `manifest.json`.",
    ]
    (out / "RELEASE_NOTES.md").write_text("\n".join(notes) + "\n")
    log(f"prepared {box_key}: {len(chunks)} artifact(s), manifest {out / 'manifest.json'}")


def main() -> None:
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="cmd", required=True)
    d = sub.add_parser("discover")
    d.add_argument("--names", default="")
    d.add_argument("--output", required=True, type=Path)
    p = sub.add_parser("prepare")
    p.add_argument("--box", required=True, type=Path)
    p.add_argument("--plan", default=Path("factory-plan.json"), type=Path)
    p.add_argument("--out", default=Path("dist"), type=Path)
    p.add_argument("--chunk-mib", default=1700, type=int)
    args = ap.parse_args()
    if args.cmd == "discover":
        names = [n for n in args.names.replace(",", " ").split() if n] or None
        discover(names, args.output)
    elif args.cmd == "prepare":
        prepare(args.box, args.plan, args.out, args.chunk_mib)


if __name__ == "__main__":
    main()
