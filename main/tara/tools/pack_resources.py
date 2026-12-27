#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 LE-Tarantino
# SPDX-License-Identifier: MIT
#
# Builds the partition "assets" (read by device/resources.cpp): the models for the wake words and the text font.
#   pack_resources.py --output resources.bin --limit <bytes> --font <file> --models <folder of the model> ...
import argparse
import struct
import sys
import zlib
from pathlib import Path


def wake_words(folders):
    """The models in the format that srmodel_load() of ESP-SR expects: all headers first, then all files.

    Number of models, per model: name (32 bytes), number of files, per file: name (32), start, size
    """
    models = [(folder.name, sorted(f for f in folder.iterdir() if f.is_file())) for folder in folders]
    start  = 4 + sum(36 + 40 * len(files) for _, files in models)
    head, data = struct.pack("<I", len(models)), b""
    for name, files in models:
        head += struct.pack("<32sI", name.encode(), len(files))
        for file in files:
            content = file.read_bytes()
            head += struct.pack("<32sII", file.name.encode(), start + len(data), len(content))
            data += content
    return head + data


def pack(files):
    """Header and table as in resources.cpp. Every file starts at a multiple of 16."""
    HEADER, ENTRY = struct.Struct("<8sIII"), struct.Struct("<24sII")
    at = HEADER.size + ENTRY.size * len(files)
    table, data = b"", b""
    for name, content in files.items():
        data += bytes(-(at + len(data)) % 16)
        table += ENTRY.pack(name.encode(), at + len(data), len(content))
        data += content
    body = table + data
    return HEADER.pack(b"TARARES1", len(files), len(body), zlib.crc32(body)) + body


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--limit", type=lambda text: int(text, 0), required=True)
    parser.add_argument("--font", type=Path, required=True)
    parser.add_argument("--models", type=Path, nargs="+", required=True)
    args = parser.parse_args()
    image = pack({"wake_words": wake_words(args.models), "text_font": args.font.read_bytes()})
    if len(image) > args.limit:
        sys.exit(f"{len(image)} bytes do not fit into the partition with {args.limit}")
    args.output.write_bytes(image)
    print(f"{args.output.name}: {len(image)} of {args.limit} bytes")


if __name__ == "__main__":
    main()
