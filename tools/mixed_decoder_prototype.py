#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Offline beam-search experiment; never commits text to an application."""
from __future__ import annotations

import argparse
import bisect
import ctypes as C
import ctypes.util
from dataclasses import dataclass
from functools import lru_cache
import json
from pathlib import Path
import tempfile

ROOT = Path(__file__).resolve().parents[1]


@dataclass(frozen=True)
class Segment:
    keys: str
    language: str
    text: str


@dataclass(frozen=True)
class Analysis:
    score: float
    segments: tuple[Segment, ...]

    @property
    def text(self):
        return ''.join(s.text for s in self.segments)


def standard_shape(keys):
    seen = set()
    for key in keys:
        category = next((i for i, group in enumerate(
            ('1qaz2wsxedcrfv5tgbyhn', 'ujm', '8ik,9ol.0p;/-')) if key in group), -1)
        if category < 0 or category in seen:
            return False
        seen.add(category)
    return bool(keys)


def closing_quote(keys, index):
    return index < len(keys) and keys[index] == "'" and index > 0 and (
        keys[index - 1].isalpha() or keys[index - 1].isdigit()) and (
        index + 1 == len(keys) or not (keys[index + 1].isalpha() or keys[index + 1].isdigit()))


class NativeProbe:
    def __init__(self, layout):
        library = ctypes.util.find_library('chewing')
        if not library:
            raise RuntimeError('libchewing is required for the offline prototype')
        self.lib = C.CDLL(library)
        signatures = {
            'chewing_new2': ([C.c_char_p] * 4, C.c_void_p),
            'chewing_delete': ([C.c_void_p], None),
            'chewing_free': ([C.c_void_p], None),
            'chewing_KBStr2Num': ([C.c_char_p], C.c_int),
            'chewing_set_KBType': ([C.c_void_p, C.c_int], C.c_int),
            'chewing_handle_Default': ([C.c_void_p, C.c_int], C.c_int),
        }
        for name in ('Reset', 'handle_Space', 'buffer_Len', 'bopomofo_Check',
                     'commit_Check', 'keystroke_CheckIgnore'):
            signatures['chewing_' + name] = ([C.c_void_p], C.c_int)
        for name in ('buffer_String', 'bopomofo_String'):
            signatures['chewing_' + name] = ([C.c_void_p], C.c_void_p)
        for name in ('handle_Down', 'cand_Enumerate', 'cand_hasNext', 'cand_close'):
            signatures['chewing_' + name] = ([C.c_void_p], C.c_int)
        signatures['chewing_get_phoneSeq'] = ([C.c_void_p], C.POINTER(C.c_ushort))
        signatures['chewing_phone_to_bopomofo'] = ([C.c_ushort, C.c_char_p, C.c_ushort], C.c_int)
        signatures['chewing_cand_String'] = ([C.c_void_p], C.c_void_p)
        signatures['chewing_cand_choose_by_index'] = ([C.c_void_p, C.c_int], C.c_int)
        for name, (args, result) in signatures.items():
            function = getattr(self.lib, name)
            function.argtypes, function.restype = args, result
        self.storage = tempfile.TemporaryDirectory(prefix='mixed-decoder-')
        self.context = self.lib.chewing_new2(
            None, str(Path(self.storage.name) / 'probe.dat').encode(), None, None)
        if not self.context:
            self.storage.cleanup()
            raise RuntimeError('Cannot create isolated libchewing probe')
        self.layout = layout
        self.lib.chewing_set_KBType(self.context, self.lib.chewing_KBStr2Num(
            b'KB_DEFAULT' if layout == 'standard' else b'KB_HSU'))

    def close(self):
        if self.context:
            self.lib.chewing_delete(self.context)
            self.context = None
        self.inspect.cache_clear()
        self.storage.cleanup()

    def _string(self, name):
        pointer = getattr(self.lib, 'chewing_' + name)(self.context)
        try:
            return C.string_at(pointer).decode('utf-8') if pointer else ''
        finally:
            self.lib.chewing_free(pointer)

    @lru_cache(maxsize=4096)
    def inspect(self, keys, complete=True):
        if not keys or len(keys) > (4 if self.layout == 'hsu' else 5):
            return None
        tones = ' 3467' if self.layout == 'standard' else ' dfjs'
        if complete and keys[-1] not in tones:
            return None
        if self.layout == 'standard' and not standard_shape(keys[:-1] if complete else keys):
            return None
        if self.layout == 'hsu' and any(c not in 'abcdefghijklmnopqrstuvwxyz ' for c in keys):
            return None
        lib, ctx = self.lib, self.context
        lib.chewing_Reset(ctx)
        previous_phonemes = 0
        for i, key in enumerate(keys):
            if key == ' ':
                lib.chewing_handle_Space(ctx)
            else:
                lib.chewing_handle_Default(ctx, ord(key))
            if lib.chewing_keystroke_CheckIgnore(ctx) or lib.chewing_commit_Check(ctx):
                return None
            if i + 1 < len(keys) and lib.chewing_buffer_Len(ctx):
                return None
            if not complete or i + 1 < len(keys):
                # Chewing tolerates replacement of an earlier consonant/final.
                # Such editing is not evidence that *all* buffered letters form
                # a syllable. Require each non-tone key to add a phoneme.
                phonemes = len(self._string('bopomofo_String'))
                if phonemes <= previous_phonemes:
                    return None
                previous_phonemes = phonemes
        if complete:
            if lib.chewing_buffer_Len(ctx) == 1 and not lib.chewing_bopomofo_Check(ctx):
                text = self._string('buffer_String')
                c = ord(text[0]) if text else 0
                if 0x3105 <= c <= 0x312f:
                    phones = lib.chewing_get_phoneSeq(ctx)
                    try:
                        reading = C.create_string_buffer(64)
                        if not phones or lib.chewing_phone_to_bopomofo(phones[0], reading, 64) < 0:
                            return ''
                        sound = reading.value.decode('utf-8')
                        if len(sound) == 1 and 0x3105 <= ord(sound) <= 0x3112:
                            return ''
                    finally:
                        lib.chewing_free(phones)
                    lib.chewing_handle_Down(ctx)
                    lib.chewing_cand_Enumerate(ctx)
                    index = 0
                    while lib.chewing_cand_hasNext(ctx):
                        ptr = lib.chewing_cand_String(ctx)
                        try:
                            candidate = C.string_at(ptr).decode('utf-8') if ptr else ''
                        finally:
                            lib.chewing_free(ptr)
                        code = ord(candidate[0]) if len(candidate) == 1 else 0
                        if 0x3400 <= code <= 0x9fff or 0xf900 <= code <= 0xfaff or 0x20000 <= code <= 0x323af:
                            lib.chewing_cand_choose_by_index(ctx, index)
                            text = self._string('buffer_String')
                            break
                        index += 1
                    lib.chewing_cand_close(ctx)
                    c = ord(text[0]) if text else 0
                if (0x3400 <= c <= 0x4dbf or 0x4e00 <= c <= 0x9fff
                        or 0xf900 <= c <= 0xfaff or 0x20000 <= c <= 0x323af):
                    return text
                return None
        elif not lib.chewing_buffer_Len(ctx) and lib.chewing_bopomofo_Check(ctx):
            return self._string('bopomofo_String')
        return None


class Decoder:
    """Bounded N-best search over (position, last language), plus raw escape.

    Scores are experimental hand-set preferences, not probabilities. The lexicon
    contributes evidence; it never rejects an unknown English span.
    """
    def __init__(self, layout='standard', beam=6):
        if layout not in ('standard', 'hsu') or not 1 <= beam <= 16:
            raise ValueError('Choose standard/hsu and beam size 1..16')
        self.probe = NativeProbe(layout)
        self.beam = beam
        self.common_words = {
            line.strip().lower() for line in (ROOT / 'data/daily-english.txt').read_text().splitlines()
            if line.strip() and not line.startswith('#')}
        self.words = set()
        for name in ('standard-english.txt', 'daily-english.txt',
                     'story-english.txt', 'power-english.txt'):
            self.words.update(line.strip().lower() for line in (ROOT / 'data' / name).read_text().splitlines()
                              if line.strip() and not line.startswith('#'))

    @lru_cache(maxsize=512)
    def lexical_prefix(self, keys):
        if not hasattr(self, '_sorted_words'):
            self._sorted_words = sorted(self.words)
        value = keys.lower()
        i = bisect.bisect_left(self._sorted_words, value)
        return i < len(self._sorted_words) and self._sorted_words[i].startswith(value)

    def close(self):
        self.probe.close()

    def chinese_sequence(self, keys):
        if not keys or len(keys) > 32:
            return False
        reached = [False] * (len(keys) + 1)
        reached[0] = True
        for start in range(len(keys)):
            if reached[start]:
                for end in range(start + 1, min(len(keys), start + 5) + 1):
                    if self.probe.inspect(keys[start:end]):
                        reached[end] = True
        return reached[-1]

    def explicit_numeric_literal(self, raw):
        unit = next((i for i, c in enumerate(raw) if not c.isdigit()), len(raw))
        if unit == len(raw):
            return bool(raw)
        if unit == 0:
            return False
        suffix = raw[unit:]
        units = {'p', 'K', 'G', 'm', 'km', 'cm', 'mm', 'kg', 'g', 'L', 'ml', 's', 'ms', 'h', 'Hz', 'V', 'A', 'W', 'Wh', 'kW', 'kWh', 'MW', 'MWh', 'kV', 'mA', 'GB', 'MB', 'TB'}
        return suffix in units or (len(suffix) <= 4 and all('A' <= c <= 'Z' for c in suffix))

    def number_literal(self, raw):
        import re
        match = re.fullmatch(r"[+-]?[0-9]+(?:[.,:/-][0-9]+)*(?:%)?([A-Za-z]+)?", raw)
        if not match:
            return False
        suffix = match.group(1)
        return not suffix or (len(suffix) <= 4 and suffix.isupper()) or suffix in {'p','K','G','m','km','cm','mm','kg','g','L','ml','s','ms','h','Hz','V','A','W','Wh','kW','kWh','MW','MWh','kV','mA','GB','MB','TB'} or (len(suffix) >= 3 and suffix.lower() in self.words)

    def structured_identifier(self, raw):
        import re
        if not re.fullmatch(r"[A-Za-z][A-Za-z0-9]*(?:[_.][A-Za-z0-9]+)+", raw) or not any(c.isdigit() for c in raw):
            return False
        parts_raw = re.split(r"[_.]", raw)
        if not parts_raw[-1].isdigit():
            return False
        if self.probe.layout == 'standard' and '_' not in raw:
            if any(self.probe.inspect(raw[:end]) for end in range(2, min(4, len(raw)) + 1)):
                return False
        base = parts_raw[0]
        if base.lower() in self.words:
            return True
        parts = re.fullmatch(r'([A-Za-z]+)[0-9]+', base)
        if not parts:
            return False
        prefix = parts[1]
        if prefix not in ('v', 'V') and prefix.lower() not in self.common_words and (
                self.chinese_sequence(prefix) or self.chinese_sequence(prefix + base[len(prefix)])):
            return False
        return prefix.lower() in self.words or (len(prefix) <= 3 and not self.chinese_sequence(prefix))

    def decode(self, keys, prior='neutral', explicit_word_boundary=False):
        if len(keys) > 128:
            raise ValueError('Prototype accepts at most 128 buffered keys; no keys were committed')
        if prior not in ('neutral', 'english', 'chinese'):
            raise ValueError('Unknown language prior')
        if any(ord(c) < 32 or ord(c) > 126 for c in keys):
            raise ValueError('Prototype currently accepts printable ASCII keys only')
        states = [dict() for _ in range(len(keys) + 1)]
        states[0]['start'] = [Analysis(0, ())]

        def push(end, analysis):
            language = analysis.segments[-1].language
            bucket = states[end].setdefault(language, [])
            if any(a.segments == analysis.segments for a in bucket):
                return
            bucket.append(analysis)
            bucket.sort(key=lambda a: a.score, reverse=True)
            del bucket[self.beam:]

        syllable_ends = {}
        if self.probe.layout == 'standard':
            for start in range(len(keys)):
                for end in range(start + 1, min(len(keys), start + 4) + 1):
                    if keys[end - 1] in ' 3467':
                        if self.probe.inspect(keys[start:end]):
                            syllable_ends[start] = end
                        break
        for start in range(len(keys)):
            edges = []
            syllable_end = syllable_ends.get(start, start)
            next_syllable_end = syllable_end
            if (syllable_end in syllable_ends and keys[start:syllable_end].isdigit()
                    and keys[syllable_end].isalpha() and keys[syllable_ends[syllable_end] - 1].isdigit()):
                next_syllable_end = syllable_ends[syllable_end]
            if keys[start] == ' ':
                edges.append((start + 1, Segment(' ', 'separator', ' '), 0, 0))
            for end in range(start + 1, min(len(keys), start + 64) + 1):
                raw = keys[start:end]
                if raw[0].isalpha() and all(c.isalpha() or c.isdigit() or c == "'" for c in raw):
                    listed = raw.lower() in self.words and (len(raw) > 1 or raw in ("a", "I"))
                    known = listed
                    boundary = end == len(keys) or (not keys[end].isalnum() and (keys[end] != "'" or closing_quote(keys, end)))
                    # Short rare spellings/abbreviations are weak evidence for
                    # an internal switch, though valid as complete English words.
                    if not boundary and len(raw) <= 3 and raw.lower() not in self.common_words:
                        known = False
                    first_digit = next((i for i, c in enumerate(raw) if c.isdigit()), None)
                    if first_digit:
                        base = raw[:first_digit]
                        phonetic = (standard_shape(base) if self.probe.layout == 'standard'
                                    else self.probe.inspect(base, False) is not None)
                        digit_run = 0
                        for char in raw[first_digit:]:
                            if not char.isdigit():
                                break
                            digit_run += 1
                        # Multiple digits after a non-phonetic base are stronger
                        # identifier evidence than isolated tone-key matches.
                        suffix = raw[first_digit + digit_run:]
                        short_revision = not suffix or (len(suffix) == 1 and suffix.isalpha())
                        mixed_base = base.lower() not in self.words and any(
                            ((base[:split].lower() in self.words and (split > 1 or base[:split] in ('a','I'))) or (split == 1 and base[0].isupper())) and (self.chinese_sequence(base[split:]) or self.chinese_sequence(base[split:] + raw[first_digit]))
                            for split in range(1, len(base)))
                        known = known or (not phonetic and short_revision and not mixed_base and (
                            base.lower() in self.words or (digit_run >= 2 and not self.chinese_sequence(base))))
                    if (self.probe.layout == 'standard' and prior == 'english' and explicit_word_boundary
                            and start == 0 and boundary and len(raw) == 2 and raw[1].isdigit()):
                        known = True
                    score = 2 * len(raw) + 4 if known else .6 * len(raw) - 2
                    if listed and len(raw) >= 4 and raw.lower() in self.common_words:
                        score += 6
                    lower = raw.lower()
                    if self.probe.layout == 'hsu' and listed and len(raw) >= 5 and lower.endswith('ed'):
                        stem = lower[:-2]
                        forms = [stem, stem + 'e']
                        if stem.endswith('i'):
                            forms.append(stem[:-1] + 'y')
                        elif stem[-1] == stem[-2]:
                            forms.append(stem[:-1])
                        if any(form in self.words for form in forms):
                            score += 5 if lower in self.common_words else 11
                    bonus = 2 * len(raw) if known and boundary else 0
                    if explicit_word_boundary and listed and start == 0 and all(
                            not (c.isalpha() or c.isdigit()) for c in keys[end:]):
                        score += bonus
                        bonus = 0
                    edges.append((end, Segment(raw, 'english', raw), score, bonus))
                label_digit = next((i for i, c in enumerate(raw) if c.isdigit()), -1)
                numeric_label = (self.probe.layout == 'standard' and label_digit > 0
                    and len(raw) - label_digit >= 2 and raw[label_digit:].isdigit()
                    and (raw[:label_digit] == 'v' or all('A' <= c <= 'Z' for c in raw[:label_digit])))
                identifier = (self.structured_identifier(raw) or numeric_label) and (
                    self.probe.layout == 'hsu' or not self.chinese_sequence(raw))
                if self.number_literal(raw) or identifier:
                    splits_syllables = syllable_end <= end < next_syllable_end
                    ambiguous = splits_syllables or (self.probe.layout == 'standard'
                        and (standard_shape(raw) or self.probe.inspect(raw)) and prior != 'english' and not explicit_word_boundary)
                    resolution = len(raw) >= 4 and raw.endswith('p') and raw[:-1].isdigit()
                    unit_start = next((i for i, c in enumerate(raw) if not c.isdigit()), -1)
                    consumes_chinese_tail = (self.probe.layout == 'standard' and unit_start > 0
                        and end < len(keys) and self.chinese_sequence(keys[start + unit_start:]))
                    literal_evidence = (self.probe.layout == 'standard' and not splits_syllables and not consumes_chinese_tail
                        and len(raw) >= 4 and self.explicit_numeric_literal(raw) and not self.chinese_sequence(raw)
                        and (end == len(keys) or not keys[end].isdigit()))
                    literal_score = 4 * len(raw) + 8 if identifier else .2 * len(raw) - 1 if ambiguous else (4 if literal_evidence else 2.5) * len(raw) + 4 + (1 if resolution else 0)
                    edges.append((end, Segment(raw, 'english', raw), literal_score, 0))
                if end - start <= 5:
                    text = self.probe.inspect(raw)
                    if text:
                        edges.append((end, Segment(raw, 'chinese', text), 2 + 2.5 * len(raw), 0))
            for i, (end, segment, score, bonus) in enumerate(edges):
                english_first_tone = (end == syllable_end - 1 and keys[end] == ' ' and
                                      prior == 'english' and segment.keys.lower() in self.words and
                                      (len(segment.keys) > 1 or segment.keys in ('a', 'I')))
                if end < syllable_end and segment.language == 'english' and not english_first_tone:
                    edges[i] = (end, segment, score - 12, bonus)
            # Keep an incomplete Chinese tail rather than forcing an early decision.
            tail = keys[start:]
            pending = self.probe.inspect(tail, False)
            if pending:
                edges.append((len(keys), Segment(tail, 'pending', pending), .4 * len(tail) - 1, 0))
            # Preserve punctuation literally when it is not part of a syllable.
            if not keys[start].isalnum() and keys[start] != " " and (keys[start] != "'" or closing_quote(keys, start)):
                edges.append((start + 1, Segment(keys[start], 'separator', keys[start]), -1, 0))
            for previous, analyses in list(states[start].items()):
                for analysis in analyses:
                    previous_language = next((s.language for s in reversed(analysis.segments)
                                              if s.language not in ('separator', 'pending')), prior)
                    for end, segment, score, bonus in edges:
                        if previous == segment.language == 'english':
                            continue  # Never manufacture word boundaries inside raw English.
                        current = 'chinese' if segment.language == 'pending' else segment.language
                        continuity = 1 if previous_language == current else (
                            -.8 if previous_language in ('english', 'chinese') and current in ('english', 'chinese') else 0)
                        crossing_penalty = 0
                        if (self.probe.layout == 'hsu' and previous_language == 'chinese'
                                and segment.language == 'english' and len(segment.keys) <= 4
                                and end < len(keys) and not self.lexical_prefix(keys[start:])
                                and self.chinese_sequence(keys[start:])):
                            if any(self.probe.inspect(segment.keys[:split])
                                   and self.chinese_sequence(keys[start + split:])
                                   for split in range(1, len(segment.keys))):
                                crossing_penalty = 8
                        edge_score = score
                        if (self.probe.layout == 'standard' and previous_language == 'chinese'
                                and segment.language == 'english' and segment.keys.isascii()
                                and segment.keys.isdigit() and self.probe.inspect(segment.keys)):
                            edge_score = .2 * len(segment.keys) - 1
                        total = analysis.score + (edge_score + continuity) - crossing_penalty
                        if previous_language != 'chinese':
                            total += bonus
                        push(end, Analysis(total,
                                           analysis.segments + (segment,)))
        results = sorted((a for group in states[-1].values() for a in group),
                         key=lambda a: a.score, reverse=True)[:self.beam]
        # The exact raw input is always recoverable, even if all language guesses fail.
        fallback = Analysis(-1000, (Segment(keys, 'raw', keys),))
        return results + [fallback]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('keys', help='Literal physical keys, e.g. ji32/32/3callsu3')
    parser.add_argument('--layout', choices=('standard', 'hsu'), default='standard')
    parser.add_argument('--prior', choices=('neutral', 'english', 'chinese'), default='neutral')
    args = parser.parse_args()
    decoder = Decoder(args.layout)
    try:
        results = decoder.decode(args.keys, args.prior)
        print(json.dumps([{'score': round(a.score, 2), 'text': a.text,
                           'segments': [vars(s) for s in a.segments]} for a in results],
                         ensure_ascii=False, indent=2))
    finally:
        decoder.close()


if __name__ == '__main__':
    main()
