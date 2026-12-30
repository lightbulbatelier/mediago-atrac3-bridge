#!/usr/bin/env python3
"""
ea3_mux.py — Optional Python fallback muxer (native C++ aa3_mux_psp.exe requires no Python).
Wraps psp_at3tool.exe or atracdenc.exe output into unencrypted PSP OpenMG EA3 (.aa3 / .oma) or RIFF (.at3).
"""
import argparse
import os
import struct
import sys


def synchsafe32(n: int) -> bytes:
    return bytes([(n >> 21) & 0x7F, (n >> 14) & 0x7F, (n >> 7) & 0x7F, n & 0x7F])


def id3_text_frame(frame_id: str, value: str) -> bytes:
    value = (value or "").strip()
    if not value:
        return b""
    payload = b"\x03" + value.encode("utf-8")
    return frame_id.encode("ascii") + struct.pack(">I", len(payload)) + b"\x00\x00" + payload


def id3_apic_frame(image_path: str) -> bytes:
    if not image_path or not os.path.isfile(image_path):
        return b""
    mime = "image/png" if image_path.lower().endswith(".png") else "image/jpeg"
    with open(image_path, "rb") as f:
        img = f.read()
    payload = b"\x00" + mime.encode("ascii") + b"\x00\x03Cover\x00" + img
    return b"APIC" + struct.pack(">I", len(payload)) + b"\x00\x00" + payload


def extract_raw_frames(input_path: str) -> bytes:
    with open(input_path, "rb") as f:
        data = f.read()
    if data.startswith(b"ea3"):
        size = ((data[6] & 0x7F) << 21) | ((data[7] & 0x7F) << 14) | ((data[8] & 0x7F) << 7) | (data[9] & 0x7F)
        pos = 10 + size
        if data[pos:pos + 3] == b"EA3":
            hdr_len = struct.unpack(">H", data[pos + 4:pos + 6])[0]
            return data[pos + hdr_len:]
    if data.startswith(b"EA3"):
        hdr_len = struct.unpack(">H", data[4:6])[0]
        return data[hdr_len:]
    if data.startswith(b"RIFF") and data[8:12] == b"WAVE":
        pos = 12
        while pos + 8 <= len(data):
            chunk_id = data[pos:pos + 4]
            chunk_size = struct.unpack("<I", data[pos + 4:pos + 8])[0]
            if chunk_id == b"data":
                return data[pos + 8:pos + 8 + chunk_size]
            pos += 8 + chunk_size + (chunk_size & 1)
    return data


CODEC_TABLE = {
    ("atrac3plus", 48):  (280, 2048, bytes([0x01, 0x00, 0x20, 0x23])),
    ("atrac3plus", 64):  (372, 2048, bytes([0x01, 0x00, 0x20, 0x2E])),
    ("atrac3plus", 128): (744, 2048, bytes([0x01, 0x00, 0x20, 0x5D])),
    ("atrac3plus", 192): (1116, 2048, bytes([0x01, 0x00, 0x20, 0x8B])),
    ("atrac3plus", 256): (1488, 2048, bytes([0x01, 0x00, 0x20, 0xBA])),
    ("atrac3plus", 352): (2048, 2048, bytes([0x01, 0x00, 0x20, 0xFF])),
    ("atrac3", 66):      (192, 1024, bytes([0x00, 0x00, 0x20, 0x18])),
    ("atrac3", 105):     (304, 1024, bytes([0x00, 0x00, 0x20, 0x26])),
    ("atrac3", 128):     (384, 1024, bytes([0x00, 0x00, 0x20, 0x30])),
    ("atrac3", 132):     (384, 1024, bytes([0x00, 0x00, 0x20, 0x30])),
}


def mux_ea3(raw: bytes, codec: str, bitrate: int, args) -> bytes:
    frame_bytes, spf, flags = CODEC_TABLE.get((codec, bitrate), (744, 2048, bytes([0x01, 0x00, 0x20, 0x5D])))
    frames = b"".join([
        id3_text_frame("TIT2", args.title),
        id3_text_frame("TPE1", args.artist),
        id3_text_frame("TALB", args.album),
        id3_text_frame("TYER", args.year),
        id3_text_frame("TRCK", args.track),
        id3_text_frame("TCON", args.genre),
        id3_text_frame("TENC", "ATRAC Bridge for Sony Media Go"),
        id3_apic_frame(args.cover),
    ])
    pad = (16 - ((len(frames) + 10) % 16)) % 16
    frames += b"\x00" * pad
    id3_hdr = b"ea3\x03\x00\x00" + synchsafe32(len(frames)) + frames
    frame_count = max(1, len(raw) // frame_bytes)
    dur_ms = int((frame_count * spf / 44100.0) * 1000)
    ea3 = bytearray(96)
    ea3[0:6] = b"EA3\x01\x00\x60"
    ea3[6:8] = b"\xFF\xFF"
    ea3[32:36] = flags
    struct.pack_into(">I", ea3, 36, dur_ms)
    struct.pack_into(">I", ea3, 40, frame_count)
    return id3_hdr + bytes(ea3) + raw


def mux_riff_at3(raw: bytes, codec: str, bitrate: int) -> bytes:
    frame_bytes, spf, _ = CODEC_TABLE.get((codec, bitrate), (192, 1024, b""))
    sr, ch = 44100, 2
    byte_rate = int((sr * frame_bytes) / spf)
    frame_count = max(1, len(raw) // frame_bytes)
    total_samples = frame_count * spf
    if codec == "atrac3plus":
        guid = bytes([0xBF, 0xAA, 0x23, 0xE9, 0x58, 0xCB, 0x71, 0x44, 0xA1, 0x19, 0xFF, 0xFA, 0x01, 0xE4, 0xCE, 0x62])
        fmt_body = struct.pack("<HHIIHHHHI", 0xFFFE, ch, sr, byte_rate, frame_bytes, 0, 34, spf, 0x03)
        fmt_body += guid + bytes([0x01, 0x00, 0x44, 0xAC, 0, 0, 0, 0, 0, 0, 0, 0])
    else:
        joint = 1 if bitrate in (66, 105) else 0
        fmt_body = struct.pack("<HHIIHHHHIHHHH", 0x0270, ch, sr, byte_rate, frame_bytes, 0, 14, 1, 0x1000, joint, joint, 1, 0)
    fmt_chunk = b"fmt " + struct.pack("<I", len(fmt_body)) + fmt_body
    fact_chunk = b"fact" + struct.pack("<IIII", 12, total_samples, 0, spf)
    data_chunk = b"data" + struct.pack("<I", len(raw)) + raw
    riff_body = b"WAVE" + fmt_chunk + fact_chunk + data_chunk
    return b"RIFF" + struct.pack("<I", len(riff_body)) + riff_body


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--input", required=True)
    p.add_argument("--output", required=True)
    p.add_argument("--container", choices=["oma", "aa3", "at3"], default="aa3")
    p.add_argument("--codec", choices=["atrac3", "atrac3plus"], default="atrac3plus")
    p.add_argument("--bitrate", type=int, default=128)
    p.add_argument("--title", default="")
    p.add_argument("--artist", default="")
    p.add_argument("--album", default="")
    p.add_argument("--year", default="")
    p.add_argument("--track", default="01")
    p.add_argument("--genre", default="")
    p.add_argument("--cover", default="")
    a = p.parse_args()
    raw = extract_raw_frames(a.input)
    out = mux_riff_at3(raw, a.codec, a.bitrate) if a.container == "at3" else mux_ea3(raw, a.codec, a.bitrate, a)
    os.makedirs(os.path.dirname(os.path.abspath(a.output)), exist_ok=True)
    with open(a.output, "wb") as f:
        f.write(out)
    print(f"[OK] Wrote {len(out):,} bytes -> {a.output}")


if __name__ == "__main__":
    main()
