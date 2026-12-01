#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Gate English preservation only; deliberately not a Chinese-accuracy claim."""
import difflib
from pathlib import Path
import re
import subprocess
import sys
import tempfile

binary, corpus = sys.argv[1], Path(sys.argv[2])
pattern = r"[A-Za-z]+(?:[-'][A-Za-z]+)*"
expected = re.findall(pattern, (corpus / 'life-reflection.txt').read_text())
with tempfile.TemporaryDirectory(prefix='mixed-article-english-') as directory:
    output = Path(directory)
    for layout in ('standard', 'hsu'):
        subprocess.run([binary, str(corpus), directory, layout], check=True,
                       text=True, capture_output=True)
        actual = re.findall(pattern, (output / f'{layout}-full.txt').read_text())
        matches = sum(n for _, _, n in difflib.SequenceMatcher(None, expected, actual, autojunk=False).get_matching_blocks())
        if matches != len(expected):
            raise AssertionError(f'{layout}: retained {matches}/{len(expected)} English tokens')
        isolated = 0
        for row in (output / f'{layout}-english.tsv').read_text().splitlines():
            word, delivered, pending = [bytes.fromhex(s).decode() for s in row.split('\t')]
            if delivered != word + ' ':
                raise AssertionError(f'{layout}: {word!r} -> {delivered!r}, pending={pending!r}')
            isolated += 1
        if isolated != len(expected):
            raise AssertionError('Missing isolated English cases')
        if (output / f'{layout}-pending.txt').read_text():
            raise AssertionError(f'{layout}: unfinished final composition')
        print(f'{layout}: full article English {matches}/{len(expected)}, isolated {isolated}/{isolated}; Chinese correctness is not asserted')
