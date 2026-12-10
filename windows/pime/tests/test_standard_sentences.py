# SPDX-License-Identifier: LGPL-2.1-or-later
"""Repeated production-core/session tests for the user's standard Zhuyin report."""
import json
from pathlib import Path
import re
import sys
import tempfile
import unittest

PIME = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(PIME / 'input_methods'))
from mixed_chewing.native import Decoder
from mixed_chewing.session import Session

LIBRARY = sys.argv.pop(1)
CASES = json.loads((PIME.parents[1] / 'test/corpora/standard-user-sentences/cases.json').read_text(encoding='utf-8'))


def ascii_keys(text):
    return ''.join(c for c in text if ord(c) < 128 and c not in ' \n\t')


class StandardSentenceTests(unittest.TestCase):
    def test_20_rounds_of_original_and_reported_order_sentences(self):
        outputs = {}
        with tempfile.TemporaryDirectory() as folder:
            decoder = Decoder(LIBRARY, '', str(Path(folder) / 'probe.sqlite3'), 'default')
            try:
                for repeat in range(20):
                    for case in CASES:
                        with self.subTest(repeat=repeat, case=case['id']):
                            session = Session(decoder)
                            prior = repeat % 3
                            if prior:
                                for char in ('hello' if prior == 1 else 'ji3'):
                                    session.insert(char)
                                session.commit()
                            output = ''
                            for row in case['segments']:
                                for char in row['keys']:
                                    if char == ' ':
                                        output += session.space() or ''
                                    else:
                                        self.assertTrue(session.insert(char))
                            output += session.commit()
                            self.assertEqual(session.keys, '')
                            self.assertEqual(ascii_keys(output), ascii_keys(case['text']))
                            self.assertEqual(re.findall('[A-Za-z]+', output), re.findall('[A-Za-z]+', case['text']))
                            for phrase in ('聽不懂', '範例'):
                                if phrase in case['text']:
                                    self.assertIn(phrase, output)
                            identity = case['id'] + ':' + str(prior)
                            if identity in outputs:
                                self.assertEqual(output, outputs[identity])
                            else:
                                outputs[identity] = output
            finally:
                decoder.close()
        report = {'rounds': 20, 'cases_per_round': len(CASES), 'total': 20 * len(CASES),
                  'criteria': 'Names and case preserved; no residual ASCII keys; native homophones are not a semantic-accuracy claim',
                  'outputs': outputs}
        (Path(LIBRARY).resolve().parent / 'standard-sentences-results.json').write_text(
            json.dumps(report, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')

    def test_original_key_order_remains_available_for_raw_commit(self):
        with tempfile.TemporaryDirectory() as folder:
            decoder = Decoder(LIBRARY, '', str(Path(folder) / 'probe.sqlite3'), 'default')
            try:
                for keys in ('j5/ ', 'uw/ ', 'wu/ ', 'ux4', 'j/23'):
                    session = Session(decoder)
                    for char in keys:
                        if char == ' ':
                            self.assertIsNone(session.space())
                        else:
                            session.insert(char)
                    self.assertEqual(session.commit(raw=True), keys)
            finally:
                decoder.close()


if __name__ == '__main__':
    unittest.main()
