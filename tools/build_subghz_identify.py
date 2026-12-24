#!/usr/bin/env python3
"""Build the data for "Sub-GHz Identify LED Lights".

Same source and rules as build_subghz_universal.py (fixed codes only), but
organised by remote instead of by function:

    files/subghz_led.sgpk   every code of every remote (same format as the
                            universal packs)
    files/subghz_led.irrm   the remotes, as buttons pointing at those codes
                            (same format as the infrared remote index)

One remote = one folder of captures. The index ends with a remote that has no
buttons, "No match": an RF light may well answer to none of the captured
remotes, and without that entry the elimination would always name one.
"""

from __future__ import annotations

import argparse
import re
import sys
from collections import Counter
from pathlib import Path

import build_codepack as cp
import build_subghz_universal as su

# Not remotes: tables of every DIP-switch setting of one product
SKIP_DIR = re.compile(r"bruteforce|Heath_Zenith_Light_Switch", re.I)
NO_MATCH_NAME = "No match"


def build(folder: Path) -> tuple[list[su.Code], dict, list[cp.Remote], Counter]:
    codes: dict[tuple, su.Code] = {}
    remotes: list[cp.Remote] = []
    skipped: Counter = Counter()

    by_dir: dict[Path, list[Path]] = {}
    for path in sorted(folder.rglob("*.sub")):
        by_dir.setdefault(path.parent, []).append(path)

    for directory, paths in sorted(by_dir.items()):
        rel_dir = directory.relative_to(folder)
        if SKIP_DIR.search(str(rel_dir)):
            skipped["not a remote (setting table)"] += len(paths)
            continue
        name = re.sub(r"\s+", " ", " ".join(rel_dir.parts).replace("_", " ")).strip()
        file_name = re.sub(r"[^A-Za-z0-9_-]", "", name.replace(" ", "_"))[:24] or "LED_Remote"
        remote = cp.Remote(f"{su.FOLDER}/{rel_dir.as_posix()}", name, file_name)
        for path in paths:
            code = su.to_code(path, str(path.relative_to(folder)), skipped)
            if code is None:
                continue
            code = codes.setdefault(su.dedup_key(code), code)
            button = su.button_name(path, folder)
            code.names.add(button)
            remote.buttons.append((button, su.dedup_key(code)))
        if remote.buttons:
            remotes.append(remote)

    remotes.append(cp.Remote("", NO_MATCH_NAME, ""))
    return list(codes.values()), codes, remotes, skipped


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out-dir", type=Path, default=su.REPO_ROOT / "files")
    ap.add_argument("--commit", default=su.PINNED_COMMIT, help="UberGuidoZ/Flipper commit to build from")
    args = ap.parse_args()

    folder = su.fetch(args.commit)
    ordered, codes, remotes, skipped = build(folder)
    if len(ordered) > 0xFFFF:
        sys.exit("too many codes for a 16-bit index")
    args.out_dir.mkdir(parents=True, exist_ok=True)
    pack, index = args.out_dir / "subghz_led.sgpk", args.out_dir / "subghz_led.irrm"
    su.write_pack(ordered, pack)
    cp.write_remote_index(remotes, ordered, codes, index)

    for reason, n in skipped.most_common():
        print(f"skipped {n:3d}: {reason}")
    poor = sum(cp.poor_test(c) for c in ordered)
    print(f"{len(remotes) - 1} remotes (+ '{NO_MATCH_NAME}'), {len(ordered)} codes "
          f"({sum(c.kind == su.KIND_RAW for c in ordered)} raw, {poor} poor tests)")
    for r in remotes[:-1]:
        print(f"  {len(r.buttons):3d} buttons  {r.name}")
    print(f"{pack.name}: {pack.stat().st_size} B, {index.name}: {index.stat().st_size} B")
    return 0


if __name__ == "__main__":
    sys.exit(main())
