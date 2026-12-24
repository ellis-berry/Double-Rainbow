#!/usr/bin/env python3
"""Build per-function Sub-GHz packs for the universal LED remote.

Source: the Sub-GHz/LED folder of https://github.com/UberGuidoZ/Flipper
(GPL-3.0), downloaded at a pinned commit into .cache/ (not committed). Every
capture is classified by its file name with the same function table the IR
packs use (build_universal.FUNCTIONS) and written to
<out-dir>/<function>.sgpk. The app sends a function's .sgpk after its .irpk.

Only fixed codes are packed. Rolling-code protocols are refused by name (the
allow-list below), and brute-force sets are skipped: they are not one remote.

Unlike IR, most RF remotes carry an ID of their own, so a capture only works
on lights that accept any remote of that model. See README.

.sgpk layout (little endian), read front to back:
    "SGPK" u8 version=1  u16 count
    per code:
        u8  kind        0 = key (protocol encoder), 1 = raw timings
        u8  preset      0 = OOK 650 kHz, 1 = OOK 270 kHz
        u32 frequency   Hz
        u16 size        bytes of payload
        payload         key: Flipper key-file text ("Protocol: ..\\nBit: ..")
                        raw: i32 timings, us, positive = carrier on
"""

from __future__ import annotations

import argparse
import json
import re
import struct
import sys
import urllib.parse
import urllib.request
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass, field
from pathlib import Path

import build_universal as bu

REPO = "UberGuidoZ/Flipper"
FOLDER = "Sub-GHz/LED"
PINNED_COMMIT = "3415947d340d4fe518642079e132894940d0fcaf"

REPO_ROOT = Path(__file__).resolve().parent.parent
CACHE = REPO_ROOT / ".cache" / "subghz"
PROVENANCE_FILE = REPO_ROOT / "files" / "SUBGHZ_SOURCE.txt"

KIND_KEY, KIND_RAW = 0, 1
PRESETS = {"FuriHalSubGhzPresetOok650Async": 0, "FuriHalSubGhzPresetOok270Async": 1}

# Fixed-code protocols the stock firmware can encode. Anything else (KeeLoq and
# other rolling codes in particular) is left out.
STATIC_PROTOCOLS = {"Princeton", "Holtek_HT12X", "BinRAW"}
# Frames per press for the simple protocols. The stock app sends 10; cheap
# receivers act on the second or third, and a pack sends many codes in a row.
KEY_REPEAT = 5
REPEATABLE = {"Princeton", "Holtek_HT12X"}

# Raw captures hold one press: the same frame over and over, plus whatever
# noise surrounded it. Keep the first RAW_MAX_US (a dozen frames or so).
RAW_MAX_US = 700_000
RAW_MAX_TIMINGS = 2048  # keep in sync with SUBGHZ_PACK_MAX_RAW_TIMINGS
RAW_MIN_TIMINGS = 16
RAW_MAX_PULSE_US = 100_000  # a longer carrier-on is a corrupt capture

SKIP_DIR = re.compile(r"bruteforce", re.I)
# Words that are about the product, not the button
NOISE_WORDS = {"led", "leds", "light", "lights", "lamp", "button", "btn"}
# Spellings the shared function table does not know
ALIASES = {"dwn": "down"}


@dataclass
class Code:
    kind: int
    preset: int
    frequency: int
    payload: bytes
    source: str
    duration_us: int
    sources: set[str] = field(default_factory=set)
    names: set[str] = field(default_factory=set)  # button names (identify index)


def fetch(commit: str) -> Path:
    """Download FOLDER at commit into the cache (once) and return its path."""
    root = CACHE / commit
    done = root / ".complete"
    if done.exists():
        return root / FOLDER
    print(f"downloading {REPO}/{FOLDER} @ {commit[:12]} ...")
    api = f"https://api.github.com/repos/{REPO}/git/trees/{commit}?recursive=1"
    with urllib.request.urlopen(api, timeout=60) as r:
        tree = json.load(r)
    if tree.get("truncated"):
        sys.exit("GitHub returned a truncated file list; cannot continue")
    paths = [t["path"] for t in tree["tree"]
             if t["type"] == "blob" and t["path"].startswith(FOLDER + "/") and t["path"].endswith(".sub")]

    def get(path: str) -> None:
        out = root / path
        if out.exists():
            return
        out.parent.mkdir(parents=True, exist_ok=True)
        url = f"https://raw.githubusercontent.com/{REPO}/{commit}/{urllib.parse.quote(path)}"
        with urllib.request.urlopen(url, timeout=60) as r:
            out.write_bytes(r.read())

    with ThreadPoolExecutor(8) as pool:
        list(pool.map(get, paths))
    done.write_text(f"{len(paths)} files\n")
    return root / FOLDER


def parse_sub(path: Path) -> tuple[dict[str, str], list[str], list[int]]:
    """-> (first value per field, body lines after Preset, raw timings)."""
    fields: dict[str, str] = {}
    body: list[str] = []
    raw: list[int] = []
    in_body = False
    for line in path.read_text(errors="replace").splitlines():
        if ":" not in line or line.lstrip().startswith("#"):
            continue
        key, value = (part.strip() for part in line.split(":", 1))
        if key == "RAW_Data":
            raw.extend(int(v) for v in value.split())
            continue
        fields.setdefault(key, value)
        if key == "Protocol":
            in_body = True
        if in_body:
            body.append(f"{key}: {value}")
    return fields, body, raw


def trim_raw(raw: list[int]) -> list[int] | None:
    """One press worth of timings, starting with carrier-on, ending on a pause."""
    # Captures sometimes repeat a level where two lines of the file meet
    merged: list[int] = []
    for value in raw:
        if value == 0:
            continue
        if merged and (value > 0) == (merged[-1] > 0):
            merged[-1] += value
        else:
            merged.append(value)

    # An impossibly long carrier-on is a recording glitch: use the clean
    # stretch before it, or failing that the one after
    stretches: list[list[int]] = [[]]
    for value in merged:
        if value > RAW_MAX_PULSE_US:
            stretches.append([])
        else:
            stretches[-1].append(value)

    for stretch in stretches:
        while stretch and stretch[0] < 0:
            stretch = stretch[1:]
        out: list[int] = []
        total = 0
        for value in stretch:
            if total + abs(value) > RAW_MAX_US or len(out) >= RAW_MAX_TIMINGS:
                break
            out.append(value)
            total += abs(value)
        while out and out[-1] > 0:
            out.pop()  # never stop with the carrier on
        if len(out) >= RAW_MIN_TIMINGS:
            return out
    return None


def button_name(path: Path, folder: Path) -> str:
    """File name without the product's own words: 'OnAir_Off' -> 'off'."""
    product = set()
    for part in path.relative_to(folder).parts[:-1]:
        product.update(w.lower() for w in re.split(r"[\W_]+", part) if w)
    words = [w for w in re.split(r"[\s_]+", path.stem) if w]
    kept = [w for i, w in enumerate(words)
            if not (w.lower() in product or w.lower() in NOISE_WORDS
                    or (i == 0 and w.isdigit() and len(words) > 1))]
    return " ".join(ALIASES.get(w.lower(), w) for w in (kept or words))


def to_code(path: Path, rel: str, skipped: dict[str, int]) -> Code | None:
    fields, body, raw = parse_sub(path)
    protocol = fields.get("Protocol", "")
    preset = PRESETS.get(fields.get("Preset", ""))
    try:
        frequency = int(fields["Frequency"])
    except (KeyError, ValueError):
        skipped["no frequency"] += 1
        return None
    if preset is None:
        skipped["unsupported preset"] += 1
        return None

    if protocol == "RAW":
        timings = trim_raw(raw)
        if timings is None:
            skipped["unusable raw"] += 1
            return None
        return Code(KIND_RAW, preset, frequency, struct.pack(f"<{len(timings)}i", *timings),
                    rel, sum(abs(t) for t in timings))

    if protocol not in STATIC_PROTOCOLS:
        skipped[f"protocol {protocol or '?'}"] += 1
        return None
    if protocol in REPEATABLE:
        body = [l for l in body if not l.startswith("Repeat:")] + [f"Repeat: {KEY_REPEAT}"]
    text = "\n".join(body) + "\n"
    # Rough air time, for the summary only
    try:
        frame_us = int(fields.get("TE", "400")) * int(fields.get("Bit", "24")) * 4
    except ValueError:
        frame_us = 40_000
    repeats = KEY_REPEAT if protocol in REPEATABLE else 1
    return Code(KIND_KEY, preset, frequency, text.encode(), rel, frame_us * repeats)


def dedup_key(code: Code) -> tuple:
    if code.kind == KIND_RAW:
        return (KIND_RAW, code.source)  # captures of different remotes never match exactly
    # Same key on a slightly different carrier (433.89 vs 433.92) is one code
    return (KIND_KEY, round(code.frequency / 1e6), re.sub(rb"TE: \d+\n", b"", code.payload))


def build(folder: Path) -> tuple[dict[str, list[Code]], dict]:
    from collections import Counter
    per_fn: dict[str, dict[tuple, Code]] = {fn: {} for fn in bu.FUNCTIONS}
    skipped: Counter = Counter()
    unmatched: Counter = Counter()
    stats = {"files": 0, "classified": 0}
    for path in sorted(folder.rglob("*.sub")):
        rel = str(path.relative_to(folder))
        if SKIP_DIR.search(rel):
            skipped["brute-force set"] += 1
            continue
        stats["files"] += 1
        name = button_name(path, folder)
        fn = bu.classify(name)
        if fn is None:
            unmatched[bu.normalise(name)] += 1
            continue
        code = to_code(path, rel, skipped)
        if code is None:
            continue
        stats["classified"] += 1
        codes = per_fn[fn]
        code = codes.setdefault(dedup_key(code), code)
        code.sources.add(rel)
    # Short key codes first, long raw replays last
    result = {fn: sorted(codes.values(), key=lambda c: (c.kind, c.source)) for fn, codes in per_fn.items()}
    stats["skipped"] = skipped
    stats["unmatched"] = unmatched
    return result, stats


def write_pack(codes: list[Code], out: Path) -> None:
    with out.open("wb") as f:
        f.write(b"SGPK" + struct.pack("<BH", 1, len(codes)))
        for c in codes:
            f.write(struct.pack("<BBIH", c.kind, c.preset, c.frequency, len(c.payload)))
            f.write(c.payload)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out-dir", type=Path, required=True)
    ap.add_argument("--commit", default=PINNED_COMMIT, help="UberGuidoZ/Flipper commit to build from")
    ap.add_argument("--list", action="store_true", help="print every packed capture per function")
    ap.add_argument("--show-unmatched", type=int, default=0, metavar="N",
                    help="print the N most common file names that matched no function")
    args = ap.parse_args()

    folder = fetch(args.commit)
    result, stats = build(folder)
    args.out_dir.mkdir(parents=True, exist_ok=True)
    print(f"captures read: {stats['files']}, classified: {stats['classified']}")
    for reason, n in stats["skipped"].most_common():
        print(f"  skipped {n:3d}: {reason}")
    for fn, codes in result.items():
        out = args.out_dir / f"{fn}.sgpk"
        if not codes:
            out.unlink(missing_ok=True)
            print(f"  {fn:11s}: no codes")
            continue
        write_pack(codes, out)
        raw = sum(c.kind == KIND_RAW for c in codes)
        seconds = sum(c.duration_us for c in codes) / 1e6
        print(f"  {fn:11s}: {len(codes):3d} codes ({raw} raw)  ~{seconds:4.1f} s  {out.stat().st_size:6d} B")
        if args.list:
            for c in codes:
                print(f"      {'raw' if c.kind else 'key'} {c.frequency / 1e6:7.3f}  {', '.join(sorted(c.sources))}")
    if args.out_dir.resolve().parent == PROVENANCE_FILE.parent:
        PROVENANCE_FILE.write_text(
            "Sub-GHz packs (*.sgpk) were built from:\n"
            f"https://github.com/{REPO}/tree/{args.commit}/{FOLDER}\n"
            f"commit {args.commit}\n"
            "by tools/build_subghz_universal.py\n")
    if args.show_unmatched:
        print("most common unmatched:",
              ", ".join(f"{k}:{v}" for k, v in stats["unmatched"].most_common(args.show_unmatched)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
