#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
import importlib.util
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('mixed_decoder', ROOT / 'tools/mixed_decoder_prototype.py')
module = importlib.util.module_from_spec(spec)
sys.modules[spec.name] = module
spec.loader.exec_module(module)


class DecoderTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.standard = module.Decoder('standard')
        cls.hsu = module.Decoder('hsu')

    @classmethod
    def tearDownClass(cls):
        cls.standard.close()
        cls.hsu.close()

    def test_picture_example(self):
        result = self.standard.decode('ji32/32/3callsu3')[0]
        self.assertEqual(result.text, '我等等call你')
        self.assertEqual([s.keys for s in result.segments], ['ji3', '2/3', '2/3', 'call', 'su3'])

    def test_other_mixed_sequences(self):
        for keys, text in [('su3cl3', '你好'), ('su3desktopji3', '你desktop我'),
                           ('ji3python3', '我python3'), ('su3englishji3', '你english我')]:
            with self.subTest(keys=keys):
                self.assertEqual(self.standard.decode(keys)[0].text, text)

    def test_standalone_english_and_context(self):
        for decoder in (self.standard, self.hsu):
            for word in ('bed', 'bid', 'led', 'fad', 'desktop', 'english', 'python3', 'ICCP'):
                with self.subTest(layout=decoder.probe.layout, word=word):
                    self.assertEqual(decoder.decode(word)[0].text, word)
        self.assertEqual(self.hsu.decode('bed', 'chinese')[0].segments[0].language, 'chinese')
        self.assertEqual(self.hsu.decode('bed', 'english')[0].text, 'bed')

    def test_hsu_mixed_segmentation(self):
        results = self.hsu.decode('bedcallfaj')
        self.assertEqual([s.keys for s in results[0].segments], ['bed', 'call', 'faj'])
        self.assertEqual(results[0].text, '鼻call費')
        self.assertTrue(any([s.keys for s in a.segments] != ['bed', 'call', 'faj']
                            for a in results[:-1]))
        self.assertEqual(self.hsu.decode('bedfad', 'chinese')[0].text, '鼻肥')

    def test_unknown_identifiers_and_tone_boundaries(self):
        for decoder in (self.standard, self.hsu):
            for keys in ('xyz987', 'iccpcustom42', 'sensorqzx104', 'feederqzx20b'):
                with self.subTest(layout=decoder.probe.layout, keys=keys):
                    self.assertEqual(decoder.decode(keys)[0].text, keys)
        # Several digit keys must not erase valid tone-delimited Chinese.
        self.assertEqual(self.standard.decode('ji32/3')[0].text, '我等')
        self.assertEqual(self.standard.decode('callsu3')[0].text, 'call你')
        for invalid in ('callf', 'rfaj', 'topf', 'scad'):
            self.assertIsNone(self.hsu.probe.inspect(invalid))
        for valid in ('bed', 'faj', 'bef', 'bej', 'baf', 'llf'):
            self.assertIsNotNone(self.hsu.probe.inspect(valid))

    def test_hsu_boundaries_across_words(self):
        for prefix in ('bed', 'fad', 'bid', 'led'):
            for word in ('desktop', 'server', 'python'):
                for suffix in ('faj', 'bef', 'bej', 'baf'):
                    keys = prefix + word + suffix
                    with self.subTest(keys=keys):
                        best = self.hsu.decode(keys)[0]
                        self.assertEqual([s.keys for s in best.segments], [prefix, word, suffix])
        # The remaining scada ambiguity must remain correctable, even when
        # the best-scoring hypothesis currently chooses the wrong boundary.
        self.assertTrue(any([s.keys for s in a.segments] == ['bed', 'scada', 'faj']
                            for a in self.hsu.decode('bedscadafaj')))

    def test_english_sentences(self):
        for decoder in (self.standard, self.hsu):
            for sentence in ('hello world', 'please send email', 'this is a test',
                             'I want to go', 'the quick brown fox jumps over the lazy dog'):
                with self.subTest(layout=decoder.probe.layout, sentence=sentence):
                    self.assertEqual(decoder.decode(sentence)[0].text, sentence)

    def test_no_loss_even_when_guess_is_wrong(self):
        for decoder in (self.standard, self.hsu):
            for keys in ('qzxvblorp', 'asdfghjkl', 'tea\'s', 'a1b2', 'https://example.com',
                         'ji32/32/3callsu3', 'hello world', 'xyz987'):
                for result in decoder.decode(keys):
                    self.assertEqual(''.join(s.keys for s in result.segments), keys)
                self.assertEqual(decoder.decode(keys)[-1].text, keys)

    def test_future_keys_can_change_the_guess(self):
        keys = 'ji32/32/3callsu3'
        for end in range(1, len(keys) + 1):
            results = self.standard.decode(keys[:end])
            self.assertEqual(results[-1].text, keys[:end])
        before = self.standard.decode('callsu')
        self.assertTrue(any(s.language == 'pending' for a in before for s in a.segments))
        self.assertEqual(self.standard.decode('callsu3')[0].text, 'call你')

    def test_english_punctuation_and_closing_quotes(self):
        for decoder in (self.standard, self.hsu):
            for keys in ("herself,", "ordered';", "can't", "tea's", "dogs'"):
                self.assertEqual(decoder.decode(keys, 'english', True)[0].text, keys)

    def test_numeric_formats_and_identifiers(self):
        for decoder in (self.standard, self.hsu):
            for literal in ('2027', '08:45', '13.75', '-12', '25%', 'sensor_19', 'v1.3.7', '720p', '8K'):
                with self.subTest(layout=decoder.probe.layout, literal=literal):
                    result = decoder.decode(literal, 'english')[0]
                    self.assertEqual(result.text, literal)
                    self.assertEqual(''.join(s.keys for s in result.segments), literal)
        self.assertEqual(self.standard.decode('ji32/3')[0].text, '我等')

    def test_limits(self):
        self.assertEqual(self.standard.decode('')[-1].text, '')
        with self.assertRaises(ValueError):
            self.standard.decode('a' * 129)
        with self.assertRaises(ValueError):
            self.standard.decode('私人中文')
        with self.assertRaises(ValueError):
            self.standard.decode('abc', 'invalid')


if __name__ == '__main__':
    unittest.main()
