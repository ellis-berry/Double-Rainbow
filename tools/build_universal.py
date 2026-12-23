#!/usr/bin/env python3
"""Build per-function "universal remote" code packs from Flipper-IRDB.

Every IRDB button is classified by its name (e.g. "Brightness_up", "BRIGHT+",
"dim_up" -> brighter). For each function, all matching codes are deduplicated
exactly like build_codepack.py and written to <out-dir>/<function>.irpk,
most-shared code first. The app sends a whole pack when a button is pressed.

The function ids below must match the table in
scenes/double_rainbow_scene_universal.c.
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

import build_codepack as cp

# function id -> regex over the normalised button name (lowercase, words
# separated by single spaces). Order matters only for readability: a button
# may match at most one function, so patterns are kept mutually exclusive.
FUNCTIONS: dict[str, str] = {
    "power": r"power|pwr|on ?/? ?off|onoff|power toggle|toggle|switch",
    "on": r"on|power on|turn on|lights? on|all on",
    "off": r"off|power off|turn off|lights? off|all off|black ?out",
    "brighter": r"brighter|brighten|bright|bright(ness)? ?(up|\+|plus)|dim ?(up|\+|plus)"
                r"|light ?up|lum(inance)? ?(up|\+)|\+|plus|up",
    "dimmer": r"dimmer|dim|darker|dark|bright(ness)? ?(down|dn|-|minus)|dim ?(down|dn|-|minus)"
              r"|light ?(down|dn)|lum(inance)? ?(down|-)|-|minus|down",
    "red": r"red|r|r ?1|red ?1",
    "green": r"green|g|g ?1|green ?1",
    "blue": r"blue|b|b ?1|blue ?1",
    "white": r"white|w|white light|pure white",
    "yellow": r"yellow|light yellow|yellow ?1",
    "orange": r"orange|light orange|dark orange|amber|orange ?yellow|yellow ?orange",
    "pink": r"pink|light pink|hot pink|rose",
    "purple": r"purple|violet|magenta|light purple|dark purple|lavender|purp",
    "cyan": r"cyan|aqua|turquoise|teal|lighter cyan",
    "light_green": r"light ?green|lime|lime green",
    "light_blue": r"light ?blue|lighter blue|sky ?blue|baby blue|azure",
    "warm_white": r"warm|warm white|warm light|ww",
    "cool_white": r"cold|cool|cold white|cool white|cool light|cw",
    "flash": r"flash|jump|jump ?[37]",
    "strobe": r"strobe",
    "fade": r"fade|fade ?[37]|smooth|gradual|breath(ing)?",
}

COMPILED = {fn: re.compile(rf"^(?:{rx})$") for fn, rx in FUNCTIONS.items()}


def normalise(name: str) -> str:
    name = name.lower().replace("_", " ").replace("-", " - ").strip()
    name = re.sub(r"\s*([+/])\s*", r" \1 ", name)
    name = re.sub(r"\s+", " ", name).strip()
    # "bright - " style trailing operators: collapse "x -" / "x +" spacing
    return re.sub(r" ([+\-]) ?$", r" \1", name)


def classify(name: str) -> str | None:
    n = normalise(name)
    variants = {n, n.replace(" ", ""), n.replace(" / ", "/"), n.replace(" - ", " ")}
    for fn, rx in COMPILED.items():
        if any(rx.match(v) for v in variants):
            return fn
    return None


def build(irdb: Path, sources: list[str]) -> tuple[dict[str, list[cp.Code]], dict]:
    per_fn: dict[str, tuple[dict, dict]] = {fn: ({}, {}) for fn in FUNCTIONS}
    stats = {"signals": 0, "classified": 0, "raw_decoded": 0}
    order = 0
    for src in sources:
        for path in sorted((irdb / src).rglob("*.ir")):
            rel = path.relative_to(irdb)
            brand = rel.parts[1] if len(rel.parts) > 2 else path.stem
            for sig in cp.parse_ir_file(path):
                stats["signals"] += 1
                fn = classify(sig.get("name", ""))
                if fn is None:
                    continue
                try:
                    code = cp.signal_to_code(sig, brand, sig["name"], stats)
                except (ValueError, KeyError):
                    code = None
                if code is None:
                    continue
                stats["classified"] += 1
                codes, raw_buckets = per_fn[fn]
                key = cp.code_key(code, codes, raw_buckets)
                if key not in codes:
                    code.order = order
                    order += 1
                    codes[key] = code
                codes[key].sources.add(str(rel))

    result = {
        fn: sorted(codes.values(), key=lambda c: (-len(c.sources), c.order))
        for fn, (codes, _) in per_fn.items()
    }
    return result, stats


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--irdb", type=Path, default=cp.DEFAULT_IRDB,
                    help="Flipper-IRDB checkout (default: the repo's submodule)")
    ap.add_argument("--source", action="append", help="IRDB sub-folder(s) to include (repeatable)")
    ap.add_argument("--out-dir", type=Path, required=True)
    ap.add_argument("--show-unmatched", type=int, default=0, metavar="N",
                    help="print the N most common button names that matched no function")
    args = ap.parse_args()
    sources = args.source or ["LED_Lighting"]

    if not args.irdb.is_dir() or not any(args.irdb.iterdir()):
        sys.exit(f"{args.irdb} is missing or empty; run: git submodule update --init")
    result, stats = build(args.irdb, sources)
    args.out_dir.mkdir(parents=True, exist_ok=True)
    print(f"signals read: {stats['signals']}, classified: {stats['classified']}")
    for fn, codes in result.items():
        out = args.out_dir / f"{fn}.irpk"
        if not codes:
            print(f"  {fn:11s}: no codes, skipped")
            continue
        cp.write_pack(codes, out)
        raw = sum(c.kind == cp.KIND_RAW for c in codes)
        print(f"  {fn:11s}: {len(codes):4d} unique codes ({raw} raw)  {out.stat().st_size:6d} B")
    if args.out_dir.resolve().parent == cp.PROVENANCE_FILE.parent:
        cp.write_provenance(args.irdb)

    if args.show_unmatched:
        from collections import Counter
        unmatched = Counter()
        for src in sources:
            for path in (args.irdb / src).rglob("*.ir"):
                for sig in cp.parse_ir_file(path):
                    if classify(sig.get("name", "")) is None:
                        unmatched[normalise(sig.get("name", ""))] += 1
        print("most common unmatched:", ", ".join(f"{k}:{v}" for k, v in unmatched.most_common(args.show_unmatched)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
