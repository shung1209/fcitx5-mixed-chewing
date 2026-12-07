#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Check the live C++ decoder against the reference, not ranking accuracy."""
import importlib.util
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('reference_decoder', ROOT / 'tools/mixed_decoder_prototype.py')
module = importlib.util.module_from_spec(spec)
sys.modules[spec.name] = module
spec.loader.exec_module(module)
queries, expected = [], []
languages = dict(english=1, chinese=2, pending=3, separator=4, raw=5)
for layout in ('standard', 'hsu'):
    decoder = module.Decoder(layout)
    try:
        words = sorted(w for w in decoder.words if w.isascii() and w.isalpha() and 3 <= len(w) <= 24)
        cases = [(word, 'neutral') for word in words[::max(1, len(words) // 100)][:100]]
        prefixes, suffixes = ((('ji3', 'su3', 'cl3', '2/3'), ('su3', 'ji3', '2/3'))
                              if layout == 'standard' else
                              (('bed', 'fad', 'bid', 'led'), ('faj', 'bef', 'bej', 'baf')))
        cases += [(p + word + s, 'neutral') for p in prefixes for s in suffixes
                  for word in ('call', 'desktop', 'python', 'linux', 'server', 'email',
                               'input', 'output', 'scada', 'iccp', 'word', 'test')]
        cases += [(base + 'qzx' + suffix, 'neutral')
                  for base in ('sensor', 'relay', 'feeder', 'meter', 'control', 'station',
                               'device', 'project', 'custom', 'model', 'node', 'worker')
                  for suffix in ('42', '104', '987', '2026', '20b')]
        cases += [(word, prior) for word in ('bed', 'callsu', 'qzxvblorp', 'xyz987', 'hello world', "herself,", "ordered';", "tea's", "dogs'")
                  for prior in ('neutral', 'english', 'chinese')]
        cases += [(keys, 'neutral') for keys in ('ji32/32/3callsu3', 'xhfdlfdlfcallnef', 'x' * 128)]
        numeric = ('2027', '08:45', '13.75', '-12', '25%', 'sensor_19', 'v1.3.7', '720p', '8K')
        cases += [(word, prior) for word in numeric for prior in ('neutral', 'english', 'chinese')]
        cases += [((('ji3' + word + 'su3') if layout == 'standard' else ('xhf' + word + 'nef')), 'neutral') for word in numeric]
        structural = ('u.3', 'c.4', 'vu04', 'fm,4', 'ru/4', 'u.316.25', 'c.473.6%', 'vu0416.25', '48MP', '30FPS', 'v3.2', 'Q4.1')
        cases += [(word, prior) for word in structural for prior in ('neutral', 'english', 'chinese')]
        if layout == 'hsu':
            cases += [(word, prior) for word in ('eofmadeof', 'madeof', 'made', 'xhfmadnef', 'xhfmade nef') for prior in ('neutral', 'chinese', 'english')]
            cases += [('xhf' + word + 'nef', 'neutral') for word in ('opened','reviewed','scanned','painted','signed','copied','tried','planned','enabled','saved')]
        cases = [(keys, prior, False) for keys, prior in cases]
        if layout == 'standard':
            cases += [(keys, prior, boundary)
                      for keys in ('204g4', '204su3', '204g.3', '294g6', '204', '204g', '204s',
                                   'g4', 'g4 ', 'G4', 'v3.2', '204g4hello')
                      for prior in ('neutral', 'english', 'chinese') for boundary in (False, True)]
        for keys, prior, boundary in cases:
            result = decoder.decode(keys, prior, boundary)[0]
            text = ''.join(s.keys if s.language == 'pending' else s.text for s in result.segments)
            segments = ''.join(f'{languages[s.language]}:{s.keys.encode().hex()};' for s in result.segments)
            queries.append(f'{layout}\t{prior}\t{keys}' + ('\tboundary' if boundary else ''))
            expected.append(text.encode().hex() + '\t' + segments)
    finally:
        decoder.close()
with tempfile.TemporaryDirectory(prefix='mixed-parity-') as directory:
    result = subprocess.run([sys.argv[1], directory], input='\n'.join(queries) + '\n',
                            text=True, capture_output=True, check=True)
actual = result.stdout.splitlines()
if len(actual) != len(expected):
    raise AssertionError(f'Expected {len(expected)} rows, got {len(actual)}')
for query, want, got in zip(queries, expected, actual):
    if want != got:
        raise AssertionError(f'Port mismatch: {query!r}\nPython: {want}\nC++: {got}')
print(f'Python/C++ exact top-text and segmentation parity: {len(queries)} cases')
