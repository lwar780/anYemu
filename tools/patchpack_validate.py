#!/usr/bin/env python3
"""Validate declarative patch packs against the rootless_patchpacks.cpp schema.

Checks performed (mirroring app/src/main/cpp/rootless/rootless_patchpacks.cpp):
  - Valid JSON object with only allowed top-level keys
  - schema == 1, version >= 1, id in [A-Za-z0-9._-]{1,64}
  - match has non-empty any and/or all clauses; each clause has prop + exactly
    one of equals/prefix/contains with a non-empty string value
  - No duplicate identical match clauses within a match list
  - patches is a non-empty list with only allowed keys
  - file is a guest-absolute path with no '.' or '..' components
  - offset is a non-negative integer or 0x-prefixed hex string
  - expect and replace are valid even-length hex byte strings of equal length
    and are not identical (no-op patch)
  - No duplicate pack IDs, no duplicate patch IDs across packs
  - No overlapping (file, [offset, offset + len)) byte ranges across packs
  - Swarm hygiene warning when a pack contains more than one patch
  - Optional --rootfs <dir>: verify referenced files exist and report guard state
"""

from __future__ import annotations

import argparse
import glob
import json
import os
import re
import sys
from typing import Any

PACK_ALLOWED_KEYS = {
    "schema",
    "id",
    "name",
    "description",
    "version",
    "signature",
    "match",
    "patches",
}
MATCH_ALLOWED_KEYS = {"any", "all"}
CLAUSE_ALLOWED_KEYS = {"prop", "equals", "prefix", "contains"}
CLAUSE_OPS = ("equals", "prefix", "contains")
PATCH_ALLOWED_KEYS = {"id", "description", "file", "offset", "expect", "replace"}
ID_RE = re.compile(r"^[A-Za-z0-9._-]{1,64}$")
HEX_RE = re.compile(r"^[0-9a-fA-F]+$")


def parse_offset(val: Any) -> tuple[int | None, str | None]:
    if isinstance(val, bool):
        return None, "offset must be a non-negative int or 0x hex string, got bool"
    if isinstance(val, int):
        if val < 0:
            return None, f"offset must be >= 0, got {val}"
        return val, None
    if isinstance(val, str):
        s = val.strip()
        if not s.lower().startswith("0x") or len(s) <= 2:
            return None, f"string offset must be 0x-prefixed hex, got {val!r}"
        try:
            n = int(s, 16)
        except ValueError:
            return None, f"invalid hex offset {val!r}"
        if n < 0:
            return None, f"offset must be >= 0, got {val!r}"
        return n, None
    return None, f"offset must be int or 0x hex string, got {type(val).__name__}"


def parse_hex_bytes(val: Any) -> tuple[bytes | None, str | None]:
    if not isinstance(val, str):
        return None, f"must be a hex string, got {type(val).__name__}"
    s = "".join(val.split())
    if s.lower().startswith("0x"):
        s = s[2:]
    if not s:
        return None, "hex byte string is empty"
    if len(s) % 2 != 0:
        return None, f"hex byte string has odd length ({len(s)})"
    if not HEX_RE.match(s):
        return None, f"hex byte string contains non-hex characters: {val!r}"
    return bytes.fromhex(s), None


def valid_guest_path(path: str) -> bool:
    if not path or not path.startswith("/"):
        return False
    parts = path.split("/")
    for part in parts:
        if part in (".", ".."):
            return False
    return True


def validate_clause_list(
    match_obj: dict[str, Any],
    key: str,
    prefix: str,
    errors: list[str],
    warnings: list[str],
) -> int:
    if key not in match_obj:
        return 0
    arr = match_obj[key]
    if not isinstance(arr, list):
        errors.append(f"{prefix}: match.{key} must be an array")
        return 0
    seen: set[tuple[str, str, str]] = set()
    for idx, clause in enumerate(arr):
        if not isinstance(clause, dict):
            errors.append(f"{prefix}: match.{key}[{idx}] must be an object")
            continue
        extra = set(clause.keys()) - CLAUSE_ALLOWED_KEYS
        if extra:
            errors.append(
                f"{prefix}: match.{key}[{idx}] has unknown keys: {sorted(extra)}"
            )
        prop = clause.get("prop")
        if not isinstance(prop, str) or not prop:
            errors.append(f"{prefix}: match.{key}[{idx}].prop must be a non-empty string")
            continue
        ops = [op for op in CLAUSE_OPS if op in clause]
        if len(ops) != 1:
            errors.append(
                f"{prefix}: match.{key}[{idx}] must have exactly one of {CLAUSE_OPS}"
            )
            continue
        op = ops[0]
        val = clause[op]
        if not isinstance(val, str) or not val:
            errors.append(
                f"{prefix}: match.{key}[{idx}].{op} must be a non-empty string"
            )
            continue
        sig = (prop, op, val)
        if sig in seen:
            warnings.append(
                f"{prefix}: duplicate match.{key} clause ({prop} {op} {val!r})"
            )
        seen.add(sig)
    return len(arr)


def validate_pack_file(
    path: str,
    seen_pack_ids: dict[str, str],
    seen_patch_ids: dict[str, str],
    file_ranges: dict[str, list[tuple[int, int, str, str]]],
    rootfs: str | None,
    errors: list[str],
    warnings: list[str],
) -> tuple[int, int]:
    """Validate one JSON pack file. Returns (patch_count, rootfs_checked)."""
    name = os.path.basename(path)
    try:
        with open(path, "r", encoding="utf-8") as f:
            data = json.load(f)
    except Exception as exc:
        errors.append(f"{name}: invalid JSON: {exc}")
        return 0, 0

    if not isinstance(data, dict):
        errors.append(f"{name}: root must be a JSON object")
        return 0, 0

    extra = set(data.keys()) - PACK_ALLOWED_KEYS
    if extra:
        errors.append(f"{name}: unknown top-level keys: {sorted(extra)}")

    schema = data.get("schema")
    if isinstance(schema, bool) or schema != 1:
        errors.append(f"{name}: schema must be integer 1, got {schema!r}")

    pack_id = data.get("id")
    if not isinstance(pack_id, str) or not ID_RE.match(pack_id):
        errors.append(f"{name}: id must match [A-Za-z0-9._-]{{1,64}}, got {pack_id!r}")
        pack_id = name
    else:
        if pack_id in seen_pack_ids:
            errors.append(
                f"{name}: duplicate pack id {pack_id!r} (already in {seen_pack_ids[pack_id]})"
            )
        else:
            seen_pack_ids[pack_id] = name
        if name != f"{pack_id}.json":
            warnings.append(f"{name}: filename does not match id {pack_id!r}")

    for opt_str in ("name", "description", "signature"):
        if opt_str in data and not isinstance(data[opt_str], str):
            errors.append(f"{name}: {opt_str} must be a string")

    version = data.get("version")
    if isinstance(version, bool) or not isinstance(version, int) or version < 1:
        errors.append(f"{name}: version must be integer >= 1, got {version!r}")

    match = data.get("match")
    if not isinstance(match, dict):
        errors.append(f"{name}: missing or non-object match")
    else:
        extra_m = set(match.keys()) - MATCH_ALLOWED_KEYS
        if extra_m:
            errors.append(f"{name}: match has unknown keys: {sorted(extra_m)}")
        n_any = validate_clause_list(match, "any", name, errors, warnings)
        n_all = validate_clause_list(match, "all", name, errors, warnings)
        if n_any + n_all == 0:
            errors.append(f"{name}: match must have at least one non-empty any/all list")

    patches = data.get("patches")
    if not isinstance(patches, list) or len(patches) == 0:
        errors.append(f"{name}: patches must be a non-empty array")
        return 0, 0

    if len(patches) > 1:
        warnings.append(
            f"{name}: contains {len(patches)} patches; prefer one patch per file (swarm rule)"
        )

    rootfs_checked = 0
    for idx, p in enumerate(patches):
        label = f"{name}: patches[{idx}]"
        if not isinstance(p, dict):
            errors.append(f"{label} must be an object")
            continue
        extra_p = set(p.keys()) - PATCH_ALLOWED_KEYS
        if extra_p:
            errors.append(f"{label} has unknown keys: {sorted(extra_p)}")

        pid = p.get("id")
        if not isinstance(pid, str) or not pid:
            errors.append(f"{label}.id must be a non-empty string")
            pid = f"{pack_id}[{idx}]"
        elif pid in seen_patch_ids:
            errors.append(
                f"{label}: duplicate patch id {pid!r} (already in {seen_patch_ids[pid]})"
            )
        else:
            seen_patch_ids[pid] = name

        desc = p.get("description")
        if not isinstance(desc, str) or not desc.strip():
            errors.append(f"{label} ({pid}): description must be a non-empty string")

        fpath = p.get("file")
        if not isinstance(fpath, str) or not valid_guest_path(fpath):
            errors.append(
                f"{label} ({pid}): file must be a guest-absolute path without . or .., got {fpath!r}"
            )
            fpath = None

        off, off_err = parse_offset(p.get("offset"))
        if off_err:
            errors.append(f"{label} ({pid}): {off_err}")

        exp, exp_err = parse_hex_bytes(p.get("expect"))
        if exp_err:
            errors.append(f"{label} ({pid}): expect {exp_err}")

        rep, rep_err = parse_hex_bytes(p.get("replace"))
        if rep_err:
            errors.append(f"{label} ({pid}): replace {rep_err}")

        if exp is not None and rep is not None:
            if len(exp) != len(rep):
                errors.append(
                    f"{label} ({pid}): expect length ({len(exp)}) != replace length ({len(rep)})"
                )
            elif exp == rep:
                warnings.append(f"{label} ({pid}): expect equals replace (no-op patch)")

        if fpath and off is not None and exp is not None:
            end = off + len(exp)
            ranges = file_ranges.setdefault(fpath, [])
            for prev_start, prev_end, prev_pid, prev_file in ranges:
                if off < prev_end and prev_start < end:
                    errors.append(
                        f"{label} ({pid}): overlaps {prev_pid} ({prev_file}) in {fpath} "
                        f"[{hex(off)}, {hex(end)}) vs [{hex(prev_start)}, {hex(prev_end)})"
                    )
            ranges.append((off, end, pid, name))

            if rootfs is not None:
                rootfs_checked += 1
                host_path = os.path.join(rootfs, fpath.lstrip("/"))
                if not os.path.isfile(host_path):
                    warnings.append(f"{label} ({pid}): rootfs file missing: {fpath}")
                else:
                    try:
                        with open(host_path, "rb") as hf:
                            hf.seek(off)
                            actual = hf.read(len(exp))
                        if len(actual) != len(exp):
                            warnings.append(
                                f"{label} ({pid}): offset {hex(off)} out of range in {fpath}"
                            )
                        elif actual == exp:
                            print(f"  [match]   {pid}: {fpath} @ {hex(off)}")
                        elif rep is not None and actual == rep:
                            print(f"  [applied] {pid}: {fpath} @ {hex(off)}")
                        else:
                            print(f"  [skip]    {pid}: expect mismatch at {fpath} @ {hex(off)}")
                    except OSError as exc:
                        warnings.append(f"{label} ({pid}): could not read {host_path}: {exc}")

    return len(patches), rootfs_checked


def main() -> int:
    parser = argparse.ArgumentParser(description="Validate VineOS patch packs.")
    parser.add_argument(
        "path",
        nargs="?",
        default="strategies/patch-packs",
        help="Directory containing *.json patch packs (default: strategies/patch-packs)",
    )
    parser.add_argument(
        "--rootfs",
        default=None,
        help="Optional extracted guest rootfs to verify target files and byte guards",
    )
    args = parser.parse_args()

    if os.path.isfile(args.path):
        files = [args.path]
    elif os.path.isdir(args.path):
        files = sorted(glob.glob(os.path.join(args.path, "*.json")))
    else:
        print(f"ERROR: path not found: {args.path}", file=sys.stderr)
        return 2

    if not files:
        print(f"ERROR: no *.json patch packs found in {args.path}", file=sys.stderr)
        return 2

    seen_pack_ids: dict[str, str] = {}
    seen_patch_ids: dict[str, str] = {}
    file_ranges: dict[str, list[tuple[int, int, str, str]]] = {}
    errors: list[str] = []
    warnings: list[str] = []
    total_patches = 0
    total_rootfs = 0

    for fpath in files:
        np, nr = validate_pack_file(
            fpath,
            seen_pack_ids,
            seen_patch_ids,
            file_ranges,
            args.rootfs,
            errors,
            warnings,
        )
        total_patches += np
        total_rootfs += nr

    referenced_files = sorted(file_ranges.keys())
    for w in warnings:
        print(f"WARNING: {w}", file=sys.stderr)
    for e in errors:
        print(f"ERROR: {e}", file=sys.stderr)

    print(
        f"Validated {len(files)} pack(s), {total_patches} patch(es), "
        f"{len(referenced_files)} unique target file(s): "
        f"{len(errors)} error(s), {len(warnings)} warning(s)."
    )
    if args.rootfs is not None:
        print(f"Checked {total_rootfs} patch site(s) against rootfs {args.rootfs}.")
    return 1 if errors else 0


if __name__ == "__main__":
    raise SystemExit(main())
