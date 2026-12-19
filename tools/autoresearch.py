#!/usr/bin/env python3
"""Autoresearch: collect latest ROM/GSI sources, upstream activity, and
compatibility-relevant repos into a Markdown + JSON report.

Run from repo root. Uses only stdlib and public HTTP APIs. GITHUB_TOKEN is
optional (improves API rate limits for GitHub search/releases).
"""
from __future__ import annotations

import json
import os
import re
import sys
import urllib.parse
import urllib.request
import xml.etree.ElementTree as ET
from datetime import datetime, timezone
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BOXES = ROOT / "boxes"
UA = "anYemu-autoresearch/1.0 (+https://github.com/lwar780/anYemu)"


def get(url: str, timeout: int = 30) -> bytes:
    headers = {"User-Agent": UA}
    tok = os.environ.get("GITHUB_TOKEN")
    if tok and "api.github.com" in url:
        headers["Authorization"] = f"Bearer {tok}"
        headers["Accept"] = "application/vnd.github+json"
    req = urllib.request.Request(url, headers=headers)
    with urllib.request.urlopen(req, timeout=timeout) as r:
        return r.read()


def get_json(url: str):
    return json.loads(get(url).decode("utf-8", "replace"))


def rss_items(url: str, include: str | None = None, limit: int = 5):
    out = []
    try:
        root = ET.fromstring(get(url))
    except Exception as e:
        return [{"error": str(e)}]
    rx = re.compile(include, re.I) if include else None
    for it in root.iter("item"):
        title = (it.findtext("title") or "").strip()
        link = (it.findtext("link") or "").strip()
        date = (it.findtext("pubDate") or "").strip()
        if rx and not (rx.search(title) or rx.search(link)):
            continue
        out.append({"title": title, "link": link, "date": date})
        if len(out) >= limit:
            break
    return out


def github_releases(repo: str, limit: int = 3):
    try:
        data = get_json(f"https://api.github.com/repos/{repo}/releases?per_page={limit}")
        return [{"tag": x.get("tag_name"), "name": x.get("name"), "published": x.get("published_at"), "url": x.get("html_url")} for x in data if isinstance(x, dict)]
    except Exception as e:
        return [{"error": str(e)}]


def github_search(query: str, limit: int = 5):
    try:
        q = urllib.parse.quote(query)
        data = get_json(f"https://api.github.com/search/repositories?q={q}&sort=updated&order=desc&per_page={limit}")
        return [{"full_name": x.get("full_name"), "url": x.get("html_url"), "updated": x.get("updated_at"), "desc": (x.get("description") or "")[:140]} for x in data.get("items", [])]
    except Exception as e:
        return [{"error": str(e)}]


def main():
    report = {"generatedAt": datetime.now(timezone.utc).isoformat(), "boxes": [], "waydroid": {}, "upstream": {}, "discovery": []}

    for f in sorted(BOXES.glob("*.box.json")):
        box = json.loads(f.read_text())
        entry = {
            "box": f.name[:-9],
            "id": box.get("id"),
            "uiName": box.get("uiName"),
            "configuredSource": box.get("systemSource"),
            "latest": None,
        }
        cfg = box.get("research") or {}
        if cfg.get("rss"):
            items = rss_items(cfg["rss"], cfg.get("include"))
            entry["latest"] = items[0] if items else None
            entry["recent"] = items[:3]
        report["boxes"].append(entry)

    for kind, url in {
        "system": "https://ota.waydro.id/system/lineage/waydroid_arm64_only/VANILLA.json",
        "vendor": "https://ota.waydro.id/vendor/waydroid_arm64_only/MAINLINE.json",
    }.items():
        try:
            data = get_json(url)
            resp = data.get("response", data)
            item = resp[0] if isinstance(resp, list) and resp else resp
            report["waydroid"][kind] = {k: item.get(k) for k in ("filename", "version", "romtype", "datetime", "size", "url", "id") if isinstance(item, dict)}
        except Exception as e:
            report["waydroid"][kind] = {"error": str(e)}

    for repo in ["yoro1836/wayondroid", "WayDroid-ATV/waydroid-builds", "waydroid/waydroid"]:
        report["upstream"][repo] = github_releases(repo)

    for q in ['"ColorOS 17" GSI', 'NothingOS GSI', 'Waydroid GSI custom image', 'One UI GSI port']:
        report["discovery"].append({"query": q, "results": github_search(q)})

    lines = [
        "# anYemu autoresearch report",
        "",
        f"Generated: {report['generatedAt']}",
        "",
        "## Configured boxes",
    ]
    for b in report["boxes"]:
        lat = b.get("latest") or {}
        lines += [
            f"### {b['uiName']} (`{b['box']}`)",
            f"- configured: {b.get('configuredSource')}",
            f"- latest RSS: {lat.get('title') or lat.get('error') or 'none'}",
            f"- link: {lat.get('link', '')}",
            f"- date: {lat.get('date', '')}",
            "",
        ]
    lines += ["## Official Waydroid OTA images", ""]
    for k, v in report["waydroid"].items():
        lines.append(f"- **{k}**: {v.get('filename')} ({v.get('version')}, {v.get('romtype')}) — {v.get('url')}")
    lines += ["", "## Upstream activity", ""]
    for repo, rels in report["upstream"].items():
        lines.append(f"### {repo}")
        for r in rels[:3]:
            lines.append(f"- {r.get('tag') or r.get('error')} — {r.get('name') or ''} — {r.get('published') or ''}")
        lines.append("")
    lines += ["## Discovery (GitHub search)", ""]
    for d in report["discovery"]:
        lines.append(f"### query: {d['query']}")
        for r in d["results"]:
            lines.append(f"- {r.get('full_name') or r.get('error')} — {r.get('url') or ''} — {r.get('updated') or ''} — {r.get('desc') or ''}")
        lines.append("")

    (ROOT / "research-report.json").write_text(json.dumps(report, indent=2) + "\n")
    (ROOT / "research-report.md").write_text("\n".join(lines) + "\n")
    print(json.dumps({"boxes": len(report["boxes"]), "discoveryQueries": len(report["discovery"])}))


if __name__ == "__main__":
    main()
