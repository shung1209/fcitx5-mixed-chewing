#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Generate fixed phonetic keystrokes; requires pypinyin 0.55.0 only when regenerating."""
import argparse
import ctypes as C
import importlib.metadata
import json
from pathlib import Path
import re
import string
from pypinyin import pinyin, Style
from mixed_decoder_prototype import NativeProbe

ROOT = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--corpus', type=Path, default=ROOT / 'test/corpora/user-mixed')
parser.add_argument('--stem', default='life-reflection')
parser.add_argument('--source-description', default='User-supplied article in this chat')
parser.add_argument('--reading-overrides', type=Path, help='Explicit phrase-to-Bopomofo arrays; source text is unchanged')
args = parser.parse_args()
CORPUS = args.corpus
overrides = json.loads(args.reading_overrides.read_text()) if args.reading_overrides else {}
for phrase, sounds in overrides.items():
    if len(phrase) != len(sounds):
        raise ValueError("Reading override length mismatch")
source = (CORPUS / (args.stem + '.txt')).read_text()
symbols = 'ㄅㄆㄇㄈㄉㄊㄋㄌㄍㄎㄏㄐㄑㄒㄓㄔㄕㄖㄗㄘㄙㄧㄨㄩㄚㄛㄜㄝㄞㄟㄠㄡㄢㄣㄤㄥㄦ'
standard = dict(zip(symbols, '1qaz2wsxedcrfv5tgbyhnujm8ik,9ol.0p;/-'))
standard.update({'ˊ': '6', 'ˇ': '3', 'ˋ': '4', '˙': '7'})
p = NativeProbe('hsu')
p.lib.chewing_get_phoneSeq.argtypes = [C.c_void_p]
p.lib.chewing_get_phoneSeq.restype = C.POINTER(C.c_ushort)
p.lib.chewing_phone_to_bopomofo.argtypes = [C.c_ushort, C.c_char_p, C.c_ushort]
reverse = {}
try:
    prefixes = ['']
    for length in range(1, 4):
        next_prefixes = []
        for prefix in prefixes:
            for char in string.ascii_lowercase:
                keys = prefix + char
                if not p.inspect(keys, False):
                    continue
                next_prefixes.append(keys)
                for tone in ' dfjs':
                    # A cached inspect result need not leave ctx at this syllable.
                    p.inspect.cache_clear()
                    if not p.inspect(keys + tone):
                        continue
                    phones = p.lib.chewing_get_phoneSeq(p.context)
                    try:
                        buf = C.create_string_buffer(64)
                        if p.lib.chewing_phone_to_bopomofo(phones[0], buf, 64) < 0 or not buf.value:
                            raise RuntimeError('Cannot read native phonetic code')
                        sound = buf.value.decode()
                    finally:
                        p.lib.chewing_free(phones)
                    candidate = keys + tone
                    if sound not in reverse or (len(candidate), candidate) < (len(reverse[sound]), reverse[sound]):
                        reverse[sound] = candidate
        prefixes = next_prefixes
finally:
    p.close()

rows, readings, missing = [], [], []
for match in re.finditer(r"[\u3400-\u9fff]+|[A-Za-z][A-Za-z0-9]*(?:[._'/-][A-Za-z0-9]+)*|[0-9]+[A-Za-z][A-Za-z0-9]*(?:[._'/-][A-Za-z0-9]+)*|[+-]?\d+(?:[.,:/-]\d+)*(?:%)?|[^\u3400-\u9fffA-Za-z0-9]", source):
    token = match.group()
    if '\u3400' <= token[0] <= '\u9fff':
        sounds = pinyin(token, style=Style.BOPOMOFO, heteronym=False)
        for phrase, replacement in sorted(overrides.items(), key=lambda item: -len(item[0])):
            for occurrence in re.finditer(re.escape(phrase), token):
                for index, sound in enumerate(replacement, occurrence.start()):
                    sounds[index] = [sound]
        for char, reading in zip(token, sounds):
            sound = reading[0]
            if sound.startswith('˙'):
                sound = sound[1:] + '˙'
            std_keys = ''.join(standard[c] for c in sound)
            if sound[-1:] not in 'ˊˇˋ˙':
                std_keys += ' '
            hsu_keys = reverse.get(sound)
            if hsu_keys is None:
                missing.append([char, sound])
                continue
            rows.append(('H', std_keys, hsu_keys, char))
            readings.append({'text': char, 'bopomofo': sound, 'standard': std_keys, 'hsu': hsu_keys})
    else:
        kind = 'N' if token == '\n' else 'S' if token == ' ' else 'L' if token[0].isascii() and token[0].isalpha() else 'D' if any(c.isdigit() for c in token) else 'P'
        rows.append((kind, token, token, token))
if missing:
    raise RuntimeError(f'Missing native Hsu readings: {missing}')
(CORPUS / (args.stem + '-keystrokes.tsv')).write_text(''.join(
    kind + '\t' + '\t'.join(s.encode().hex() for s in (std, hsu, original)) + '\n'
    for kind, std, hsu, original in rows))
(CORPUS / (args.stem + '-readings.json')).write_text(json.dumps({
    'source': args.source_description,
    'transcriber': 'pypinyin', 'version': importlib.metadata.version('pypinyin'),
    'reading_overrides': overrides,
    'policy': 'Contextual default readings except explicit documented phrase overrides; not fully manually reviewed; punctuation uses Unicode key events',
    'characters': readings}, ensure_ascii=False, indent=2) + '\n')
validity = {}
for layout in ('standard', 'hsu'):
    probe = NativeProbe(layout)
    try:
        failures = [r for r in readings if not probe.inspect(r[layout], True)]
        validity[layout] = {'syllables': len(readings), 'native_valid': len(readings) - len(failures), 'failures': failures}
    finally:
        probe.close()
(CORPUS / (args.stem + '-phonetic-validity.json')).write_text(json.dumps(validity, ensure_ascii=False, indent=2) + '\n')
if any(r['failures'] for r in validity.values()):
    raise RuntimeError('Generated phonetic fixture contains invalid native syllables')
print(json.dumps({'rows': len(rows), 'han_characters': len(readings), 'native_hsu_syllables': len(reverse)}, ensure_ascii=False))
