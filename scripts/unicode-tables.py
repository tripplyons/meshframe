#!/usr/bin/env python3
"""Writes native/unicode_tables.c, what text layout asks of characters, from Unicode's files.

    scripts/unicode-tables.py FOLDER

FOLDER holds these files of https://www.unicode.org/Public/17.0.0/ucd/: extracted/DerivedBidiClass.txt,
BidiBrackets.txt, auxiliary/GraphemeBreakProperty.txt, emoji/emoji-data.txt, DerivedCoreProperties.txt,
LineBreak.txt and EastAsianWidth.txt, all in one place. The build does not run this.
"""
import pathlib
import sys

VERSION = "17.0.0"
BIDI = "L R AL EN ES ET AN CS NSM BN B S WS ON LRE LRO RLE RLO PDF LRI RLI FSI PDI".split()
GRAPHEME = "Other CR LF Control Extend ZWJ Regional_Indicator Prepend SpacingMark L V T LV LVT".split()
# How characters behave where a line could break without a space. Classes not named are like letters.
BREAK = {name: i for i, names in enumerate(["AL", "ID EB EM", "OP", "CL CP EX IS SY NS CJ PO BA HY HH IN", "PR BB", "QU GL WJ CM ZWJ", "SA", "ZW"]) for name in names.split()}
HANGUL = "H2 H3 JL JV JT".split()


def read(folder, name, column=1, only=None):
    out = {}
    for line in (folder / name).read_text(encoding="utf-8").splitlines():
        parts = [p.strip() for p in line.split("#")[0].split(";")]
        if len(parts) <= column or only and parts[1] != only:
            continue
        first, _, last = parts[0].partition("..")
        for cp in range(int(first, 16), int(last or first, 16) + 1):
            out[cp] = parts[column]
    return out


def missing_bidi(folder):
    """The classes of code points that are not assigned, which the file has in comments."""
    names = {"Left_To_Right": "L", "Right_To_Left": "R", "Arabic_Letter": "AL", "European_Terminator": "ET", "Boundary_Neutral": "BN"}
    out = {}
    for line in (folder / "DerivedBidiClass.txt").read_text(encoding="utf-8").splitlines():
        if line.startswith("# @missing:"):
            span, name = [p.strip() for p in line[11:].split(";")]
            first, last = span.split("..")
            if name != "Left_To_Right":
                for cp in range(int(first, 16), int(last, 16) + 1):
                    out[cp] = names[name]
    return out


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__.strip())
    folder = pathlib.Path(sys.argv[1])
    bidi = missing_bidi(folder)
    bidi.update(read(folder, "DerivedBidiClass.txt"))
    grapheme = read(folder, "GraphemeBreakProperty.txt")
    pictures = read(folder, "emoji-data.txt", only="Extended_Pictographic")
    emoji = read(folder, "emoji-data.txt", only="Emoji_Presentation")
    conjunct = read(folder, "DerivedCoreProperties.txt", 2, "InCB")
    ignorable = read(folder, "DerivedCoreProperties.txt", only="Default_Ignorable_Code_Point")
    lines = read(folder, "LineBreak.txt")
    wide = read(folder, "EastAsianWidth.txt")

    def word(cp):
        kind = lines.get(cp, "XX")
        return (
            BIDI.index(bidi.get(cp, "L"))
            | GRAPHEME.index(grapheme.get(cp, "Other")) << 5
            | ["None", "Linker", "Consonant", "Extend"].index(conjunct.get(cp, "None")) << 9
            | (cp in pictures) << 11
            | (cp in emoji) << 12
            | BREAK.get(kind, 0) << 13
            | (wide.get(cp, "N") in "FW" and kind not in HANGUL) << 16
            | (cp in ignorable) << 17
        )

    spans, last = [], None
    for cp in range(0x110000):
        now = word(cp)
        if now != last:
            spans.append((cp, now))
            last = now
    brackets = []
    for line in (folder / "BidiBrackets.txt").read_text(encoding="utf-8").splitlines():
        parts = [p.strip() for p in line.split("#")[0].split(";")]
        if len(parts) == 3:
            brackets.append((int(parts[0], 16), int(parts[1], 16), parts[2]))

    out = [
        f"// From Unicode {VERSION} by scripts/unicode-tables.py. Do not edit.",
        "// Copyright (c) 1991-2025 Unicode, Inc. See docs/third-party.md.",
        "#include <stddef.h>",
        "#include <stdint.h>",
        "",
        "// The first code point of each stretch that shares its properties, and those:",
        "// bits 0-4 bidirectional class, 5-8 grapheme break, 9-10 conjunct break, 11 pictographic,",
        "// 12 shown as emoji, 13-15 line break, 16 wide, 17 ignorable, in the order the script has them.",
        f"static const uint32_t spans[{len(spans)}][2] = {{",
    ]
    row = "   "
    for cp, now in spans:
        item = f" {{{cp:#x},{now:#x}}},"
        if len(row) + len(item) > 116:
            out.append(row)
            row = "   "
        row += item
    out += [row, "};", "", "// Brackets, their partners, and whether they open.", f"static const uint32_t brackets[{len(brackets)}][3] = {{"]
    row = "   "
    for a, b, kind in brackets:
        item = f" {{{a:#x},{b:#x},{int(kind == 'o')}}},"
        if len(row) + len(item) > 116:
            out.append(row)
            row = "   "
        row += item
    out += [
        row,
        "};",
        "",
        "uint32_t mf_char_props(uint32_t cp) {",
        "    size_t lo = 0, hi = sizeof spans / sizeof *spans;",
        "    while (hi - lo > 1) {",
        "        size_t mid = (lo + hi) / 2;",
        "        if (spans[mid][0] <= cp) lo = mid; else hi = mid;",
        "    }",
        "    return spans[lo][1];",
        "}",
        "",
        "// The partner of a bracket, plus 1 << 31 when `cp` opens; 0 when it is none. Two pairs that mean the",
        "// same count as one.",
        "uint32_t mf_char_bracket(uint32_t cp) {",
        "    size_t lo = 0, hi = sizeof brackets / sizeof *brackets;",
        "    while (hi - lo > 1) {",
        "        size_t mid = (lo + hi) / 2;",
        "        if (brackets[mid][0] <= cp) lo = mid; else hi = mid;",
        "    }",
        "    return brackets[lo][0] == cp ? brackets[lo][1] | brackets[lo][2] << 31 : 0;",
        "}",
        "",
    ]
    (pathlib.Path(__file__).parent.parent / "native/unicode_tables.c").write_text("\n".join(out), encoding="utf-8")
    print(f"{len(spans)} spans, {len(brackets)} brackets")


main()
