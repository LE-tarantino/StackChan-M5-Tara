#!/bin/sh
# SPDX-FileCopyrightText: 2026 LE-Tarantino
# SPDX-License-Identifier: MIT
#
# Creates the fonts. Needs: npm i lv_font_conv @fontsource/montserrat @fortawesome/fontawesome-free
# and Montserrat 500/600/700 as m500.ttf, m600.ttf, m700.ttf in the current folder. $1 = target folder
set -e
FA=node_modules/@fortawesome/fontawesome-free/webfonts/fa-solid-900.ttf
R="0x20-0x7E,0xA0-0xFF,0x152-0x153,0x2013,0x2014,0x2018-0x201A,0x201C-0x201E,0x2022,0x2026,0x203A,0x20AC"
mk() { npx lv_font_conv --bpp 4 --format lvgl --no-compress --lv-include lvgl.h --size $2 --font m$3.ttf -r $4 ${5:+--font $FA -r $5} -o "$OUT/$1.c" --lv-font-name $1; }
OUT=$1
mk e_f12 12 500 $R
mk e_f14 14 600 $R 0xf00c,0xf054
mk e_f16 16 600 $R 0xf00c,0xf55a,0xf062,0xf054,0xf0e7
mk e_f20 20 700 $R
mk e_f24 24 700 $R 0xf071,0xf1eb,0xf254
mk e_n30 30 600 0x20,0x25,0x2C-0x3A,0xB0
mk e_n44 44 600 0x20,0x25,0x2C-0x3A
