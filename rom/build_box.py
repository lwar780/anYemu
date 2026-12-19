#!/usr/bin/env python3
"""Build a .vrom box from a JSON box definition and a directory containing system.img (+ vendor.img)."""
import argparse
import json
import sys
from pathlib import Path

SCRIPT_DIR = Path(__file__).resolve().parent
sys.path.insert(0, str(SCRIPT_DIR))
import package_vrom  # noqa: E402


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("box", help="box definition JSON")
    parser.add_argument("images", help="directory with system.img and optional vendor.img")
    parser.add_argument("output", help="output .vrom path")
    args = parser.parse_args()

    box = json.loads(Path(args.box).read_text())
    missing = [name for name in box.get("payload", ["system.img"]) if not (Path(args.images) / name).is_file()]
    if missing:
        raise SystemExit(f"Missing payload in {args.images}: {', '.join(missing)}")

    namespace = argparse.Namespace(
        kind="waydroid",
        images=args.images,
        output=args.output,
        name=box["uiName"],
        android_version=box["androidVersion"],
        api_level=box["apiLevel"],
        abis=",".join(box.get("requiredAbis", ["arm64-v8a"])),
        description=box.get("notes", ""),
    )
    out = package_vrom.build(namespace)
    print(f"Wrote {out}")


if __name__ == "__main__":
    main()
