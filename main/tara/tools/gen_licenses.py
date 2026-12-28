#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 LE-Tarantino
# SPDX-License-Identifier: MIT
#
# Creates settings/licenses.cpp (shown by the device) and THIRD_PARTY.md: licenses of the open source components.
# Call it in the project folder after a change of components:
#   gen_licenses.py <ESP-IDF folder> <folder with the licenses of the fonts>
# Fonts: LICENSE from the npm packages @fontsource/montserrat, @fontsource/noto-sans
# and @fortawesome/fontawesome-free, each in <folder>/<package name>/package/
import json, re, sys
from pathlib import Path

ROOT  = Path(__file__).resolve().parents[3]
IDF   = Path(sys.argv[1]) / "components"
FONTS = Path(sys.argv[2])
MC    = ROOT / "managed_components"
CO    = ROOT / "components"
LVGL  = MC / "lvgl__lvgl"
CHUNK = 900  # characters per text block, a block is one text field


def read(path):
    return Path(path).read_text(encoding="utf-8", errors="replace")


def paragraphs(text):
    """Paragraphs without the fixed line breaks, the screen is narrower"""
    for a, b in {"\r": "", "\f": "\n\n", "\t": " ", "©": "(c)", "“": '"', "”": '"', "‘": "'", "’": "'", "``": '"', "''": '"',
                 "海底撩": "Haidiliao [U+6D77 U+5E95 U+64A9]"}.items():
        text = text.replace(a, b)
    text = re.sub(r"(?m)^\s*[-=*_/]{4,}\s*$", "", text)
    out = []
    for block in re.split(r"\n\s*\n", text):
        lines = [re.sub(r"\s+", " ", l).strip() for l in block.split("\n") if l.strip()]
        joined = []
        for line in lines:
            new = not joined or re.match(r"(\(?[0-9a-zA-Z]{1,2}[.)] |[-*] |Copyright|\(c\)|Portions Copyright)", line)
            if new or re.search(r"(?i)^(\(c\)|copyright).*\d{4}[^.]*$", joined[-1]) and re.match(r"(?i)all rights", line):
                joined.append(line)
            else:
                joined[-1] += " " + line
        if joined:
            out.append("\n".join(joined))
    return out


def plain(text):
    return re.sub(r"[^a-z]+", " ", " ".join(paragraphs(text)).lower()).strip()


MIT = """Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE."""

DISCLAIMER = """THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE."""

BSD2 = """Redistribution and use in source and binary forms, with or without modification, are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice, this list of conditions and the following disclaimer.

2. Redistributions in binary form must reproduce the above copyright notice, this list of conditions and the following disclaimer in the documentation and/or other materials provided with the distribution."""

BSD3 = BSD2 + """

3. Neither the name of the copyright holder nor the names of its contributors may be used to endorse or promote products derived from this software without specific prior written permission.

""" + DISCLAIMER
BSD2 += "\n\n" + DISCLAIMER

APACHE = read(MC / "espressif__esp_codec_dev/LICENSE")
APACHE = APACHE[APACHE.index("Apache License"):APACHE.index("END OF TERMS AND CONDITIONS")] + "END OF TERMS AND CONDITIONS"

OFL = read(FONTS / "montserrat/package/LICENSE")
OFL = OFL[OFL.index("SIL OPEN FONT LICENSE"):]


def mit(path):
    """Copyright lines of an MIT license, the rest must be the usual wording"""
    text   = read(path)
    head   = re.split(r"Permission is hereby granted", text)[0]
    notice = "\n".join(l.strip() for l in head.split("\n") if re.search(r"(?i)copyright|\(c\)|©", l))
    body   = plain(text[len(head):])
    assert plain(MIT) in body, path
    assert notice, path
    return "MIT", notice, MIT


def lock(name):
    text = read(ROOT / "dependencies.lock")
    return re.search(r"(?m)^  " + re.escape(name) + r":\n(?:    .*\n|  +- .*\n)*?    version: (\S+)", text)[1].split("~")[0]


def library(name):
    return json.loads(read(CO / name / "library.json"))["version"]


ESPRESSIF = "Copyright (c) Espressif Systems (Shanghai) CO LTD"


def apache(name):
    return ("Apache-2.0", ESPRESSIF, APACHE)


def whole(kind, path):
    return kind, "", read(path)


def own(holder):
    """The line of one holder from the LICENSE of this project"""
    return next(l for l in mit(ROOT / "LICENSE")[1].split("\n") if holder in l)


ENTRIES = [
    ("StackChan M5 Tara", "", "MIT", own("LE-Tarantino"), MIT),
    ("StackChan (M5Stack)", "1.6.2", "MIT", own("M5Stack"), MIT),
    ("ESP-IDF", lock("idf"), "Apache-2.0", "Copyright (c) 2015-2026 Espressif Systems (Shanghai) CO LTD", APACHE),
    ("FreeRTOS", "", "MIT", "Copyright (c) 2017 Amazon.com, Inc. or its affiliates", MIT),
    ("lwIP", "", *whole("BSD", IDF / "lwip/lwip/COPYING")),
    ("Mbed TLS", "", "Apache-2.0", "Copyright The Mbed TLS Contributors\nCopyright (c) 2006-2018 ARM Limited", APACHE),
    ("wpa_supplicant", "", "BSD", "Copyright (c) 2002-2022, Jouni Malinen <j@w1.fi> and contributors. All rights reserved.\n"
     "Fast PBKDF2: Copyright (c) 2015 Joseph Birr-Pixton, CC0 1.0", BSD3),
    ("FreeBSD net80211", "", "BSD", "Copyright (c) 2004-2008 Sam Leffler, Errno Consulting. All rights reserved.", BSD2),
    ("Newlib", "", *whole("BSD", IDF / "esp_libc/COPYING.NEWLIB")),
    ("libstdc++, libgcc", "", "GPL-3.0", "Copyright (c) Free Software Foundation, Inc.",
     "Runtime libraries of the GNU compiler, licensed under the GNU General Public License, version 3 or later, with the GCC Runtime Library "
     "Exception, version 3.1. The exception permits conveying programs compiled with GCC under terms of your choice.\n\n"
     "Full texts: https://www.gnu.org/licenses/gpl-3.0.html and https://www.gnu.org/licenses/gcc-exception-3.1.html\n\n"
     "Source: https://github.com/espressif/gcc"),
    ("TLSF", "", "BSD-3-Clause", "Copyright (c) 2006-2016 Matthew Conte", BSD3),
    ("SPIFFS", "", *mit(IDF / "spiffs/spiffs/LICENSE")),
    ("HTTP Parser", "", "MIT", "Based on src/http/ngx_http_parse.c from NGINX, copyright Igor Sysoev. Additional changes are licensed under the "
     "same terms as NGINX and copyright Joyent, Inc. and other Node contributors. All rights reserved.", MIT),
    ("Xtensa HAL", "", "MIT", "Copyright (c) 1999-2015 Cadence Design Systems, Inc.\nCopyright (c) 2003, 2006, 2010, 2013 Tensilica Inc.", MIT),
    ("LVGL", lock("lvgl/lvgl"), *mit(LVGL / "LICENCE.txt")),
    ("LodePNG", "", *whole("zlib", LVGL / "src/libs/lodepng/LICENSE.txt")),
    ("QR Code generator", "", *mit(LVGL / "src/libs/qrcode/LICENSE.txt")),
    ("printf (mpaland)", "", *mit(LVGL / "src/stdlib/builtin/LICENSE_SPRINTF.txt")),
    ("esp_lvgl_port", lock("espressif/esp_lvgl_port"), *apache("esp_lvgl_port")),
    ("esp_lcd_ili9341", lock("espressif/esp_lcd_ili9341"), *apache("esp_lcd_ili9341")),
    ("ESP-SR", lock("espressif/esp-sr"), *whole("Espressif MIT", MC / "espressif__esp-sr/LICENSE")),
    ("esp_audio_codec", lock("espressif/esp_audio_codec"), *whole("Espressif MIT", MC / "espressif__esp_audio_codec/LICENSE")),
    ("esp_audio_effects", lock("espressif/esp_audio_effects"), *whole("Espressif MIT", MC / "espressif__esp_audio_effects/LICENSE")),
    ("gmf_fft", lock("espressif/gmf_fft"), *whole("Espressif MIT", MC / "espressif__gmf_fft/LICENSE")),
    ("esp_codec_dev", lock("espressif/esp_codec_dev"), *apache("esp_codec_dev")),
    ("esp32-camera", lock("espressif/esp32-camera"), "Apache-2.0", ESPRESSIF + "\nJPEG encoder: Rich Geldreich, public domain", APACHE),
    ("OpenMV (in esp32-camera)", "", "MIT", "Copyright (c) 2013/2014 Ibrahim Abdelkader <i.abdalkader@gmail.com>", MIT),
    ("esp_jpeg", lock("espressif/esp_jpeg"), *apache("esp_jpeg")),
    ("TJpgDec", "", "TJpgDec", "Copyright (C) 2021, ChaN, all right reserved.",
     "The TJpgDec module is a free software and there is NO WARRANTY.\n\nNo restriction on use. You can use, modify and redistribute it for "
     "personal, non-profit or commercial products UNDER YOUR RESPONSIBILITY.\n\nRedistributions of source code must retain the above copyright notice."),
    ("esp-dsp", lock("espressif/esp-dsp"), *apache("esp-dsp")),
    ("dl_fft", lock("espressif/dl_fft"), "MIT", ESPRESSIF, MIT),
    ("BMI270 SensorAPI", "", *whole("BSD-3-Clause", ROOT / "main/hal/drivers/bmi270/BMI270_SensorAPI/LICENSE")),
    ("FTServo_Arduino", "", *mit(ROOT / "main/hal/drivers/FTServo_Arduino/LICENSE")),
    ("ArduinoJson", library("ArduinoJson"), *mit(CO / "ArduinoJson/LICENSE.txt")),
    ("cJSON", lock("espressif/cjson"), *mit(MC / "espressif__cjson/LICENSE")),
    ("mooncake_log", library("mooncake_log"), *mit(CO / "mooncake_log/LICENSE")),
    ("{fmt}", "11.0.2", "MIT", "Copyright (c) 2012 - present, Victor Zverovich", MIT),
    ("smooth_ui_toolkit", library("smooth_ui_toolkit"), *mit(CO / "smooth_ui_toolkit/LICENSE")),
    ("Montserrat", "", "OFL-1.1", "Copyright 2024 The Montserrat.Git Project Authors (https://github.com/JulietaUla/Montserrat.git)", OFL),
    ("Noto Sans", "", "OFL-1.1", "Copyright 2022 The Noto Project Authors (https://github.com/notofonts/latin-greek-cyrillic)", OFL),
    ("Font Awesome Free", "", "OFL-1.1", "Copyright (c) Fonticons, Inc. (https://fontawesome.com)\nIcons: CC BY 4.0, https://creativecommons.org/licenses/by/4.0/",
     OFL),
    ("Material Design Icons", "7.4.47", "Apache-2.0", "Copyright (c) Pictogrammers and contributors (https://pictogrammers.com)", APACHE),
    ("xiaozhi-fonts", lock("78/xiaozhi-fonts"), "Apache-2.0", "Copyright (c) the xiaozhi-fonts authors, https://github.com/78/noto-fonts", APACHE),
]


# Where the parts are in this repository. All others are fetched by the build or belong to ESP-IDF.
FOLDERS = {
    "StackChan M5 Tara": "`main/tara`, `tests`",
    "StackChan (M5Stack)": "`main/hal`, `main/stackchan`, `main/main.cpp`",
    "LodePNG": "`main/tara/printer/u1_lodepng.*`, LVGL",
    "BMI270 SensorAPI": "`main/hal/drivers/bmi270/BMI270_SensorAPI`",
    "FTServo_Arduino": "`main/hal/drivers/FTServo_Arduino`",
    "ArduinoJson": "`components/ArduinoJson`",
    "mooncake_log": "`components/mooncake_log`",
    "{fmt}": "`components/mooncake_log/src/fmt`",
    "smooth_ui_toolkit": "`components/smooth_ui_toolkit`",
    "Montserrat": "`main/tara/ui/fonts`",
    "Font Awesome Free": "`main/tara/ui/fonts`",
    "Material Design Icons": "`main/tara/ui/choice_icons.c`, `main/tara/tools/choice_icons.json`, `main/tara/device/setup_page.html`",
}


def chunks(text):
    out = []
    for p in paragraphs(text):
        if out and len(out[-1]) + len(p) + 2 <= CHUNK:
            out[-1] += "\n\n" + p
        else:
            out.append(p)
    return out


def quoted(text):
    return '"' + text.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n") + '"'


texts, lines = {}, []
for name, version, kind, notice, text in ENTRIES:
    key  = tuple(chunks(text))
    index = texts.setdefault(key, len(texts))
    notice = "\n".join("\n".join(paragraphs(l)) for l in notice.split("\n"))
    lines.append(f"    {{{quoted(name)}, {quoted(version)}, {quoted(kind)}, {quoted(notice)}, TEXT_{index}}},")

everything = "".join(sum((list(k) for k in texts), [])) + "".join(lines)
# Characters missing in the font e_f12
strange = sorted({c for c in everything if not (0x20 <= ord(c) <= 0x7E or 0xA0 <= ord(c) <= 0xFF or c == "\n")})
assert not strange, strange

out = ["// Generated by tools/gen_licenses.py, do not edit by hand", '#include "licenses.h"', ""]
for key, index in texts.items():
    out.append(f"static const char* const TEXT_{index}[] = {{")
    out += [f"    {quoted(c)}," for c in key]
    out += ["    nullptr,", "};", ""]
out += ["const License LICENSES[] = {", *lines, "};", "const int LICENSE_COUNT = sizeof(LICENSES) / sizeof(LICENSES[0]);", ""]
(ROOT / "main/tara/settings/licenses.cpp").write_text("\n".join(out), encoding="utf-8")
INTRO = """# Third-party components

Generated by `main/tara/tools/gen_licenses.py`, do not edit by hand. The device shows the same list under Settings, System,
Version.

StackChan M5 Tara itself is under the MIT license, see `LICENSE`. What was taken over from other projects and what was
changed there is described in `UPSTREAM.md`.

- **Only for Espressif chips:** ESP-SR with its wake word models, esp_audio_codec, esp_audio_effects and gmf_fft may, by
  their license, only be used together with products of Espressif. They are not part of this repository, the build fetches
  them, but every finished firmware contains them.
- **Si12T driver** (`main/hal/drivers/Si12T`): comes with the StackChan firmware of M5Stack and carries no license notice of
  its own. It is treated as part of that firmware (MIT).
- **Pictures** (`main/stackchan/avatar`): from the StackChan firmware of M5Stack (MIT). The icons in `main/tara/ui/icons.c`
  are drawn for this project by `main/tara/tools/gen_icons.py`. The icons that can be chosen for keys and tiles are a selection
  from Material Design Icons (Apache License 2.0), only converted to another format.
- **Sounds** (`main/assets/sfx`): all synthesized for this project by `main/tara/tools/gen_sounds.py`.
- **Trademarks:** this is an independent project. It is not affiliated with or endorsed by M5Stack, Espressif, OpenAI,
  Home Assistant, Moonraker, Klipper or any maker of printers. All names belong to their owners and are only used to say
  what the firmware works with.

"""
rows, full = [], {}
for name, version, kind, notice, text in ENTRIES:
    holder = " ".join(re.sub(r" ?\(?https?://\S+", "", l).rstrip(" ,") for l in notice.split("\n")) or "see below"
    holder = holder.replace("|", "/").replace("<", "&lt;")
    rows.append(f"| {name} | {version or '-'} | {kind} | {holder} | {FOLDERS.get(name, '-')} |")
    full.setdefault(text, []).append(name)
page = INTRO + "| Component | Version | License | Copyright | Folder in this repository |\n|---|---|---|---|---|\n" + "\n".join(rows)
page += "\n\n## License texts\n"
for text, names in full.items():
    page += f"\n### {', '.join(names)}\n\n```text\n{text.strip()}\n```\n"
(ROOT / "THIRD_PARTY.md").write_text(page.replace("\r", "").replace("\f", ""), encoding="utf-8")
print(len(ENTRIES), "components,", len(texts), "texts,", len(everything), "characters")
