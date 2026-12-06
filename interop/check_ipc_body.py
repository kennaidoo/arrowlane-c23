"""Compare the body of an Arrow IPC stream with pyarrow's own buffers."""

from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import pyarrow as pa
from fixture import fixture_table


def u8(b, o):
    return b[o]


def u16(b, o):
    return struct.unpack_from("<H", b, o)[0]


def u32(b, o):
    return struct.unpack_from("<I", b, o)[0]


def i32(b, o):
    return struct.unpack_from("<i", b, o)[0]


def i64(b, o):
    return struct.unpack_from("<q", b, o)[0]


def table(b, pos):
    vt = pos - i32(b, pos)
    return vt, u16(b, vt), u16(b, vt + 2)


def field(b, pos, slot):
    vt, vlen, _ = table(b, pos)
    entry = 4 + 2 * slot
    if entry + 2 > vlen:
        return None
    off = u16(b, vt + entry)
    return None if off == 0 else pos + off


def target(b, pos, slot):
    p = field(b, pos, slot)
    return None if p is None else p + u32(b, p)


def vector(b, pos, slot):
    p = target(b, pos, slot)
    if p is None:
        return None
    return p + 4, u32(b, p)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--exe", required=True, type=Path)
    parser.add_argument("--rows", type=int, default=3)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        frame_path = Path(tmp) / "ipc.aln"
        subprocess.run(
            [
                str(args.exe),
                "pack",
                "--lane",
                "ipc",
                "--rows",
                str(args.rows),
                "--out",
                str(frame_path),
            ],
            check=True,
        )
        raw = subprocess.run(
            [str(args.exe), "payload", str(frame_path)], capture_output=True, check=True
        ).stdout
    at = 0
    batch = None
    body = b""
    while at + 8 <= len(raw):
        if u32(raw, at) != 0xFFFFFFFF:
            print(f"bad marker at {at}")
            return 1
        meta_len = u32(raw, at + 4)
        meta_start = at + 8
        if meta_len == 0:
            break
        meta = raw[meta_start : meta_start + meta_len]
        root = u32(meta, 0)
        header_type = u8(meta, field(meta, root, 1))
        body_field = field(meta, root, 3)
        body_len = i64(meta, body_field) if body_field is not None else 0
        body_start = meta_start + meta_len
        if header_type == 3:
            batch = target(meta, root, 2)
            body = raw[body_start : body_start + body_len]
        at = body_start + body_len

    if batch is None:
        print("no record batch")
        return 1

    buffers_pos, count = vector(meta, batch, 2)
    expected = []
    table3 = fixture_table(args.rows)
    for index in range(table3.num_columns):
        array = table3.column(index).combine_chunks()
        for buf in array.buffers():
            expected.append(buf.to_pybytes() if buf is not None else b"")

    if len(expected) != count:
        print(f"buffer count: c {count}, pyarrow {len(expected)}")
        return 1

    matches = 0
    for index in range(count):
        p = buffers_pos + index * 16
        offset = i64(meta, p)
        length = i64(meta, p + 8)
        actual = body[offset : offset + length]
        if actual == expected[index]:
            matches += 1
        else:
            print(f"buffer {index}: length {length}, expected {len(expected[index])}")
    print(f"{matches} of {count} buffers identical")

    stream = pa.ipc.open_stream(pa.BufferReader(raw)).read_all()
    print("table equal", stream.equals(table3))
    return 0 if matches == count and stream.equals(table3) else 1


if __name__ == "__main__":
    raise SystemExit(main())
