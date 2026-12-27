# SPDX-FileCopyrightText: 2026 LE-Tarantino
# SPDX-License-Identifier: MIT

"""Compares the SHA-256 and PBKDF2 of the firmware with Python's hashlib. Usage: check_hashes.py <storage_test>"""
import hashlib
import subprocess
import sys


def firmware(*args):
    return subprocess.check_output([sys.argv[1], *args], text=True).strip()


CASES = [("password", "salt", 1), ("password", "salt", 4096), ("äöü long phrase with umlauts", "0123456789abcdef", 3000),
         ("k" * 64, "s", 2), ("k" * 65, "s" * 100, 5), ("x" * 130, "", 3)]

for phrase, salt, rounds in CASES:
    expected = hashlib.pbkdf2_hmac("sha256", phrase.encode(), salt.encode(), rounds).hex()
    assert firmware("pbkdf2", phrase, salt, str(rounds)) == expected, (phrase, salt, rounds)
for length in range(200):
    assert firmware("sha256", "a" * length) == hashlib.sha256(b"a" * length).hexdigest(), length
print("SHA-256 and PBKDF2 match hashlib")
