#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Deterministic in-lexicon audit; timing is observational, not a CI gate."""
import json
import time

from mixed_decoder_prototype import Decoder


def main():
    report = {}
    for layout in ('standard', 'hsu'):
        decoder = Decoder(layout)
        try:
            words = sorted(word for word in decoder.words
                           if word.isascii() and word.isalpha() and 3 <= len(word) <= 24)
            samples = words[::max(1, len(words) // 1000)][:1000]
            failures, elapsed = [], []
            for word in samples:
                start = time.perf_counter()
                result = decoder.decode(word)
                elapsed.append((time.perf_counter() - start) * 1000)
                if result[0].text != word:
                    failures.append({'keys': word, 'guess': result[0].text})
            unknowns = {text: decoder.decode(text)[0].text for text in
                        ('qzxvblorp', 'asdfghjkl', 'blorptastic', 'xyz987', 'iccpcustom42')}
            mixed_failures, mixed_total = [], 0
            prefixes, suffixes = ((('ji3', 'su3', 'cl3', '2/3'), ('su3', 'ji3', '2/3'))
                                  if layout == 'standard' else
                                  (('bed', 'fad', 'bid', 'led'), ('faj', 'bef', 'bej', 'baf')))
            for prefix in prefixes:
                for suffix in suffixes:
                    if not decoder.probe.inspect(prefix) or not decoder.probe.inspect(suffix):
                        raise RuntimeError('Invalid evaluation syllable')
                    for word in ('call', 'desktop', 'python', 'linux', 'server', 'email',
                                 'input', 'output', 'scada', 'iccp', 'word', 'test'):
                        keys = prefix + word + suffix
                        expected = [prefix, word, suffix]
                        top = decoder.decode(keys)[0]
                        mixed_total += 1
                        if [s.keys for s in top.segments] != expected:
                            mixed_failures.append({'keys': keys, 'expected_keys': expected,
                                                   'guess': top.text,
                                                   'guess_keys': [s.keys for s in top.segments]})
            identifier_failures = []
            for base in ('sensor', 'relay', 'feeder', 'meter', 'control', 'station',
                         'device', 'project', 'custom', 'model', 'node', 'worker'):
                for suffix in ('42', '104', '987', '2026', '20b'):
                    keys = base + 'qzx' + suffix
                    top = decoder.decode(keys)[0]
                    if top.text != keys:
                        identifier_failures.append({'keys': keys, 'guess': top.text})
            start = time.perf_counter()
            decoder.decode('x' * 128)
            worst = (time.perf_counter() - start) * 1000
            report[layout] = {
                'samples': len(samples),
                'best_preserved': len(samples) - len(failures),
                'mismatches': len(failures),
                'first_mismatches': failures[:12],
                'mean_ms': round(sum(elapsed) / len(elapsed), 3),
                'p95_ms': round(sorted(elapsed)[int(len(elapsed) * .95)], 3),
                '128_keys_ms': round(worst, 3),
                'unknown_best': unknowns,
                'generated_mixed': {'cases': mixed_total,
                                    'correct_boundaries': mixed_total - len(mixed_failures),
                                    'first_mismatches': mixed_failures[:12]},
                'generated_unknown_identifiers': {'cases': 60,
                                                  'preserved': 60 - len(identifier_failures),
                                                  'first_mismatches': identifier_failures[:12]},
            }
        finally:
            decoder.close()
    print(json.dumps(report, ensure_ascii=False, indent=2))


if __name__ == '__main__':
    main()
