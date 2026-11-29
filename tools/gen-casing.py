#!/usr/bin/env python3
"""Writes src/scheme/special.casing: every code point whose full case mapping
(upper, lower or fold) is more than one character, from Python's Unicode
data. The simple one-to-one mappings come from coil.unicode; this file holds
only what those cannot say.

    tools/gen-casing.py > src/scheme/special.casing
"""
import sys
import unicodedata

print(f"# Full case mappings longer than one character (Unicode {unicodedata.unidata_version}).")
print("# CODE  KIND  MAPPING...   (hex code points; kind is upper, lower or fold)")
for cp in range(0x110000):
    if 0xD800 <= cp <= 0xDFFF:
        continue
    ch = chr(cp)
    for kind, mapped in (("upper", ch.upper()), ("lower", ch.lower()), ("fold", ch.casefold())):
        if len(mapped) > 1:
            print(f"{cp:04X} {kind} " + " ".join(f"{ord(c):04X}" for c in mapped))
