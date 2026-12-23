#!/usr/bin/env python3
"""Build a deduplicated IR "code pack" (.irpk) from Flipper-IRDB .ir files.

The pack is a small binary file with an offset table, so the Flipper app can
jump to any code instantly without parsing hundreds of text files on-device.

Deduplication:
  * NEC and NECext are normalised to the 32-bit frame they put on the air,
    so "NEC 00/45" and "NECext 00 FF / 45 BA" count as the same code.
  * Raw recordings that are really NEC frames are decoded to NEC/NECext
    (raw captures of the same button never match byte-for-byte).
  * Remaining raw signals match when they have the same length and carrier
    and every timing is within RAW_TOLERANCE of the other recording.

Codes are ordered by how many IRDB remotes share them (most common first),
which is the best order for "which code does my light respond to?" cycling.

With --remotes-out it also writes a remote index (.irrm) describing every
IRDB remote as a list of (button name, code index) pointing into the pack, so
remotes reference shared codes instead of duplicating them. The app uses it to
identify a light by elimination and to export a remote as a .ir file.

File format (little endian), version 1:
  header : magic "IRPK", u16 version, u16 reserved, u32 count,
           u32 offsets[count]           (absolute file offsets of records)
  record : u8 kind (0 = parsed, 1 = raw)
           u8 len + brand bytes, u8 len + button bytes
           u16 number of IRDB remotes sharing this code
           parsed: u8 len + protocol name, u32 address, u32 command
           raw   : u32 frequency, u16 duty (per-mille), u16 n, u32 timings[n]

Remote index (.irrm), version 2:
  header : magic "IRRM", u16 version, u16 reserved, u32 remote_count,
           u32 code_count (must equal the pack's count),
           u8 code_flags[code_count]    (bit 0: poor identification test,
                                         e.g. on/off/brightness/timer)
           u32 offsets[remote_count]
  remote : u8 len + display name, u8 len + default file name,
           u8 len + IRDB source path (e.g. LED_Lighting/Tween/Tween.ir),
           u16 n_unique, u16 unique_code_indices[n_unique] (sorted),
           u16 n_buttons, n_buttons x (u8 len + button name, u16 code index)
"""

from __future__ import annotations

import argparse
import re
import struct
import subprocess
import sys
from dataclasses import dataclass, field
from pathlib import Path

# Flipper-IRDB is a (shallow) git submodule of this repo:
#   git submodule update --init
REPO_ROOT = Path(__file__).resolve().parent.parent
DEFAULT_IRDB = REPO_ROOT / "Flipper-IRDB"
PROVENANCE_FILE = REPO_ROOT / "files" / "IRDB_SOURCE.txt"

MAGIC = b"IRPK"
VERSION = 1
REMOTES_MAGIC = b"IRRM"
REMOTES_VERSION = 2
FLAG_POOR_TEST = 0x01

# Buttons whose effect may be invisible depending on the light's state
# (On when already on, Bright+ at max, timers...): bad elimination tests.
POOR_TEST_RX = re.compile(
    r"\b(on|off|power|pwr|toggle|bright\w*|dim\w*|dark\w*|lum\w*|timer|sleep|night|"
    r"speed|quick|slow|up|down|plus|minus|max|min|\d+ ?(h|min)|sens\w*)\b|[+-]"
)

KIND_PARSED, KIND_RAW = 0, 1
MAX_RAW_TIMINGS = 1024  # must match CODEPACK_MAX_RAW_TIMINGS in the app
MAX_STR = 255
# Sanity limits for raw recordings (IRDB has a few corrupt ones, e.g. an
# 18-minute "mark" that would keep the Flipper's IR LED busy until it ends).
RAW_MAX_MARK_US = 20_000      # no IR protocol has a carrier burst this long
RAW_MAX_TOTAL_US = 2_000_000  # must match IR_TX_MAX_RAW_US in the app
RAW_TOLERANCE = 0.20  # relative timing difference still treated as the same raw code

# Protocols the Flipper firmware can encode (infrared_get_protocol_by_name).
KNOWN_PROTOCOLS = {
    "NEC", "NECext", "NEC42", "NEC42ext", "Samsung32", "RC6", "RC5", "RC5X",
    "SIRC", "SIRC15", "SIRC20", "Kaseikyo", "RCA", "Pioneer",
}


@dataclass
class Code:
    kind: int
    brand: str
    button: str
    protocol: str = ""
    address: int = 0
    command: int = 0
    frequency: int = 38000
    duty: float = 0.33
    timings: list[int] = field(default_factory=list)
    sources: set[str] = field(default_factory=set)
    names: set[str] = field(default_factory=set)  # every button name seen for it
    order: int = 0


@dataclass
class Remote:
    rel: str
    name: str
    file_name: str
    buttons: list[tuple[str, tuple]] = field(default_factory=list)  # (button, code key)


# --------------------------------------------------------------------------- parsing

def parse_ir_file(path: Path) -> list[dict]:
    """Return the signal blocks of a Flipper .ir file as dicts of raw strings."""
    signals: list[dict] = []
    cur: dict | None = None
    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        line = line.strip()
        if not line or line.startswith("#") or ":" not in line:
            continue
        key, _, value = line.partition(":")
        key, value = key.strip(), value.strip()
        if key == "name":
            cur = {"name": value}
            signals.append(cur)
        elif cur is not None:
            cur[key] = value
    return signals


def hex_le(value: str) -> int:
    return int.from_bytes(bytes(int(b, 16) for b in value.split()), "little")


# --------------------------------------------------------------------------- NEC

def nec_frame_from_parsed(protocol: str, address: int, command: int) -> int | None:
    """32-bit on-air NEC frame (LSB first) for NEC/NECext, else None."""
    if protocol == "NEC":
        a, c = address & 0xFF, command & 0xFF
        return a | ((~a & 0xFF) << 8) | (c << 16) | ((~c & 0xFF) << 24)
    if protocol == "NECext":
        return (address & 0xFFFF) | ((command & 0xFFFF) << 16)
    return None


def parsed_from_nec_frame(frame: int) -> tuple[str, int, int]:
    """Mirror the Flipper NEC decoder: plain NEC when both bytes are inverted."""
    a, ai = frame & 0xFF, (frame >> 8) & 0xFF
    c, ci = (frame >> 16) & 0xFF, (frame >> 24) & 0xFF
    if a == (~ai & 0xFF) and c == (~ci & 0xFF):
        return "NEC", a, c
    return "NECext", frame & 0xFFFF, frame >> 16


def decode_nec_raw(timings: list[int]) -> int | None:
    """Decode the first NEC frame in a raw mark/space capture, if there is one."""
    for i in range(0, len(timings) - 1, 2):  # leaders start on a mark (even index)
        if 7000 <= timings[i] <= 11000 and 3500 <= timings[i + 1] <= 5500:
            bits = timings[i + 2:i + 2 + 64]
            if len(bits) < 64 or len(timings) < i + 2 + 65:
                return None
            frame = 0
            for b in range(32):
                mark, space = bits[2 * b], bits[2 * b + 1]
                if not 300 <= mark <= 900:
                    return None
                if 300 <= space <= 900:
                    bit = 0
                elif 1200 <= space <= 2300:
                    bit = 1
                else:
                    return None
                frame |= bit << b
            if not 300 <= timings[i + 66] <= 900:  # stop mark
                return None
            return frame
    return None


def raw_similar(a: list[int], b: list[int]) -> bool:
    """Same length and every timing within RAW_TOLERANCE (relative)."""
    if len(a) != len(b):
        return False
    return all(abs(x - y) <= RAW_TOLERANCE * max(x, y) for x, y in zip(a, b))


# --------------------------------------------------------------------------- build

def remote_names(brand: str, stem: str) -> tuple[str, str]:
    """Display name and a filesystem-safe default file name for a remote."""
    squash = lambda s: re.sub(r"[^a-z0-9]", "", s.lower())
    b, st = squash(brand), squash(stem)
    # File name already carries the brand (allowing "Tween_lights/Tween_light.ir")
    name = stem if st.startswith(b) or b.startswith(st) else f"{brand} {stem}"
    name = re.sub(r"\s+", " ", name.replace("_", " ")).strip()
    file_name = re.sub(r"[^A-Za-z0-9_-]", "", name.replace(" ", "_"))[:24] or "LED_Remote"
    return name, file_name


def collect(root: Path, sources: list[str]) -> tuple[dict, dict, list[Remote]]:
    codes: dict[tuple, Code] = {}
    remotes: list[Remote] = []
    raw_buckets: dict[tuple, list[tuple]] = {}  # (carrier kHz, length) -> keys
    stats = {"files": 0, "signals": 0, "raw_decoded": 0, "skipped": 0}
    order = 0
    files: list[Path] = []
    for src in sources:
        files += sorted((root / src).rglob("*.ir"))

    for path in files:
        rel = path.relative_to(root)
        brand = rel.parts[1] if len(rel.parts) > 2 else path.stem
        stats["files"] += 1
        remote = Remote(str(rel), *remote_names(brand, path.stem))
        for sig in parse_ir_file(path):
            stats["signals"] += 1
            button = sig.get("name", "?")
            try:
                code = signal_to_code(sig, brand, button, stats)
            except (ValueError, KeyError):
                code = None
            if code is None:
                stats["skipped"] += 1
                continue
            key = code_key(code, codes, raw_buckets)
            if key not in codes:
                code.order = order
                order += 1
                codes[key] = code
            codes[key].sources.add(str(rel))
            codes[key].names.add(button)
            remote.buttons.append((button, key))
        if remote.buttons:
            remotes.append(remote)
    return codes, stats, remotes


def signal_to_code(sig: dict, brand: str, button: str, stats: dict) -> Code | None:
    kind = sig.get("type")
    if kind == "parsed":
        protocol = sig["protocol"]
        if protocol not in KNOWN_PROTOCOLS:
            return None
        address, command = hex_le(sig["address"]), hex_le(sig["command"])
        frame = nec_frame_from_parsed(protocol, address, command)
        if frame is not None:  # canonical NEC/NECext form
            protocol, address, command = parsed_from_nec_frame(frame)
        return Code(KIND_PARSED, brand, button, protocol, address, command)
    if kind == "raw":
        timings = [int(t) for t in sig["data"].split()]
        frequency = int(sig.get("frequency", 38000))
        duty = float(sig.get("duty_cycle", 0.33))
        frame = decode_nec_raw(timings)
        if frame is not None:
            stats["raw_decoded"] += 1
            protocol, address, command = parsed_from_nec_frame(frame)
            return Code(KIND_PARSED, brand, button, protocol, address, command)
        if not timings or len(timings) > MAX_RAW_TIMINGS:
            return None
        if max(timings[0::2]) > RAW_MAX_MARK_US or sum(timings) > RAW_MAX_TOTAL_US:
            stats.setdefault("rejected_raw", []).append(button)
            return None
        return Code(KIND_RAW, brand, button, frequency=frequency, duty=duty, timings=timings)
    return None


def code_key(code: Code, codes: dict, raw_buckets: dict) -> tuple:
    """Dedup key; a raw code reuses the key of an earlier similar recording."""
    if code.kind == KIND_PARSED:
        return ("parsed", code.protocol, code.address, code.command)
    bucket = raw_buckets.setdefault((round(code.frequency / 1000), len(code.timings)), [])
    for key in bucket:
        if raw_similar(codes[key].timings, code.timings):
            return key
    key = ("raw", len(codes), len(bucket))
    bucket.append(key)
    return key


def pstr(s: str) -> bytes:
    b = s.encode("utf-8")[:MAX_STR]
    return struct.pack("<B", len(b)) + b


def encode_record(code: Code) -> bytes:
    # Underscores are only IRDB's word separators; spaces read better on-screen.
    out = struct.pack("<B", code.kind)
    out += pstr(code.brand.replace("_", " ")) + pstr(code.button.replace("_", " "))
    out += struct.pack("<H", min(len(code.sources), 0xFFFF))
    if code.kind == KIND_PARSED:
        out += pstr(code.protocol) + struct.pack("<II", code.address, code.command)
    else:
        out += struct.pack("<IHH", code.frequency, round(code.duty * 1000), len(code.timings))
        out += struct.pack(f"<{len(code.timings)}I", *code.timings)
    return out


def write_pack(codes: list[Code], out: Path) -> None:
    records = [encode_record(c) for c in codes]
    header_len = 4 + 2 + 2 + 4 + 4 * len(records)
    offsets, pos = [], header_len
    for r in records:
        offsets.append(pos)
        pos += len(r)
    out.parent.mkdir(parents=True, exist_ok=True)
    with out.open("wb") as f:
        f.write(MAGIC + struct.pack("<HHI", VERSION, 0, len(records)))
        f.write(struct.pack(f"<{len(offsets)}I", *offsets))
        for r in records:
            f.write(r)


def poor_test(code: Code) -> bool:
    return any(POOR_TEST_RX.search(n.lower().replace("_", " ")) for n in code.names)


def write_remote_index(remotes: list[Remote], ordered: list[Code], codes: dict, out: Path) -> None:
    index_of = {id(c): i for i, c in enumerate(ordered)}
    key_to_index = {k: index_of[id(c)] for k, c in codes.items()}
    flags = bytes(FLAG_POOR_TEST if poor_test(c) else 0 for c in ordered)

    records = []
    for r in remotes:
        unique = sorted({key_to_index[k] for _, k in r.buttons})
        rec = pstr(r.name) + pstr(r.file_name) + pstr(r.rel)
        rec += struct.pack(f"<H{len(unique)}H", len(unique), *unique)
        rec += struct.pack("<H", len(r.buttons))
        for button, key in r.buttons:
            rec += pstr(button) + struct.pack("<H", key_to_index[key])
        records.append(rec)

    header_len = 4 + 2 + 2 + 4 + 4 + len(flags) + 4 * len(records)
    offsets, pos = [], header_len
    for rec in records:
        offsets.append(pos)
        pos += len(rec)
    out.parent.mkdir(parents=True, exist_ok=True)
    with out.open("wb") as f:
        f.write(REMOTES_MAGIC + struct.pack("<HHII", REMOTES_VERSION, 0, len(records), len(ordered)))
        f.write(flags)
        f.write(struct.pack(f"<{len(offsets)}I", *offsets))
        for rec in records:
            f.write(rec)


def irdb_commit(irdb: Path) -> str:
    """Commit hash and date of the IRDB checkout, or 'unknown'."""
    try:
        out = subprocess.run(
            ["git", "-C", str(irdb), "log", "-1", "--format=%H %cs"],
            capture_output=True, text=True, check=True,
        ).stdout.strip()
        dirty = subprocess.run(
            ["git", "-C", str(irdb), "status", "--porcelain"],
            capture_output=True, text=True, check=True,
        ).stdout.strip()
        return out + (" (with local changes)" if dirty else "")
    except (OSError, subprocess.CalledProcessError):
        return "unknown"


def write_provenance(irdb: Path) -> None:
    """Record which IRDB commit the files/ data was generated from."""
    PROVENANCE_FILE.write_text(
        "Generated by tools/build_codepack.py and tools/build_universal.py from\n"
        "https://github.com/Lucaslhm/Flipper-IRDB (CC0 1.0)\n"
        f"commit {irdb_commit(irdb)}\n"
    )


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--irdb", type=Path, default=DEFAULT_IRDB,
                    help="Flipper-IRDB checkout (default: the repo's submodule)")
    ap.add_argument("--source", action="append", help="IRDB sub-folder(s) to include (repeatable)")
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--remotes-out", type=Path, help="also write a remote index (.irrm)")
    args = ap.parse_args()
    sources = args.source or ["LED_Lighting"]

    if not args.irdb.is_dir() or not any(args.irdb.iterdir()):
        sys.exit(f"{args.irdb} is missing or empty; run: git submodule update --init")
    codes, stats, remotes = collect(args.irdb, sources)
    ordered = sorted(codes.values(), key=lambda c: (-len(c.sources), c.order))
    write_pack(ordered, args.out)
    if args.remotes_out:
        write_remote_index(remotes, ordered, codes, args.remotes_out)
    if args.out.resolve().parent == PROVENANCE_FILE.parent:
        write_provenance(args.irdb)

    parsed = sum(c.kind == KIND_PARSED for c in ordered)
    print(f"sources       : {', '.join(sources)}")
    print(f"files         : {stats['files']}")
    print(f"signals read  : {stats['signals']}")
    print(f"raw -> NEC    : {stats['raw_decoded']}")
    print(f"skipped       : {stats['skipped']}")
    if stats.get("rejected_raw"):
        print(f"  corrupt raw : {', '.join(stats['rejected_raw'])}")
    print(f"unique codes  : {len(ordered)} ({parsed} parsed, {len(ordered) - parsed} raw)")
    print(f"pack size     : {args.out.stat().st_size} bytes -> {args.out}")
    print(f"IRDB commit   : {irdb_commit(args.irdb)}")
    if args.remotes_out:
        poor = sum(poor_test(c) for c in ordered)
        print(f"remotes       : {len(remotes)} ({poor} codes flagged as poor tests)")
        print(f"index size    : {args.remotes_out.stat().st_size} bytes -> {args.remotes_out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
