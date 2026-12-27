# SPDX-FileCopyrightText: 2026 LE-Tarantino
# SPDX-License-Identifier: MIT

"""Turns the pictures of the UI test into PNG files. Usage: to_png.py <folder>... (needs Pillow)"""
import sys
from pathlib import Path

from PIL import Image

for folder in sys.argv[1:]:
    for picture in Path(folder).glob("*.ppm"):
        Image.open(picture).save(picture.with_suffix(".png"))
