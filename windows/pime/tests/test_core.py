# SPDX-License-Identifier: LGPL-2.1-or-later
# Generated with AI assistance from Codex.
import ctypes
import os
from pathlib import Path
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'input_methods'))
from mixed_chewing.native import Decoder
from mixed_chewing.session import Session

LIBRARY = sys.argv.pop(1)


class CoreTests(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.decoders = []

    def tearDown(self):
        for decoder in self.decoders:
            decoder.close()
            decoder.close()  # Idempotent cleanup matters on failed activation.
        self.directory.cleanup()

    def decoder(self, layout):
        decoder = Decoder(LIBRARY, os.environ.get('MC_TEST_DICT', ''), str(Path(self.directory.name) / ('probe-' + layout)), layout)
        self.decoders.append(decoder)
        return decoder

    def test_short_english_preview_and_article_after_chinese(self):
        for layout, chinese_keys, control in (('hsu', 'xhfxhf', 'en'), ('default', 'ji3ji3', 'a8')):
            decoder = self.decoder(layout)
            for context in ('', '測試', '測試 ', 'hello ', '今天準備開會 meeting，'):
                for word in ('a', 'i', 'I', 'A', 'am', 'an', 'is', 'in'):
                    with self.subTest(layout=layout, context=context, word=word):
                        session = Session(decoder)
                        decoder.observe_commit(context)
                        session.prior = decoder.committed_language(context)
                        for key in word:
                            session.insert(key)
                        self.assertEqual(session.text, word)
                for ending in (' ', '\n'):
                    session = Session(decoder)
                    decoder.observe_commit(context)
                    session.prior = decoder.committed_language(context)
                    session.insert('a')
                    self.assertEqual(session.space() if ending == ' ' else session.commit(), 'a' + (' ' if ending == ' ' else ''))
                session = Session(decoder)
                decoder.observe_commit(context)
                session.prior = decoder.committed_language(context)
                output = ''
                for key in 'a raining day':
                    if key == ' ':
                        output += session.space() or ''
                    else:
                        session.insert(key)
                output += session.commit()
                self.assertEqual(output, 'a raining day')
            for phrase in ('this is a raining day', 'I am testing'):
                session = Session(decoder)
                decoder.observe_commit('測試')
                session.prior = 2
                output = ''
                for key in phrase:
                    if key == ' ':
                        output += session.space() or ''
                    else:
                        session.insert(key)
                output += session.commit()
                self.assertEqual(output, phrase)
            session = Session(decoder)
            for key in chinese_keys + 'a':
                session.insert(key)
            self.assertEqual(session.text, '我我a')
            self.assertEqual(session.space(), '我我a ')
            session = Session(decoder)
            for key in chinese_keys + control:
                session.insert(key)
            self.assertIsNone(session.space())
            self.assertEqual(len(session.text), 3)
            self.assertTrue(all(ord(c) >= 0x3400 for c in session.text))

    def test_bounded_mixed_sentence_recovery(self):
        for layout, weak, common in (('hsu', 'ck', 'by'), ('default', 'gp', 'up')):
            decoder = self.decoder(layout)
            session = Session(decoder)
            decoder.observe_commit('今天準備開會')
            session.prior = 2
            for key in 'meeting':
                session.insert(key)
            self.assertEqual(session.space(), 'meeting ')
            for key in weak:
                session.insert(key)
            self.assertIsNone(session.space())
            self.assertTrue(all(ord(c) >= 0x3400 for c in session.text))
            session.reset()
            decoder.observe_commit('今天準備開會 review the report ')
            session.prior = 1
            for key in common:
                session.insert(key)
            self.assertEqual(session.space(), common + ' ')
            decoder.observe_commit('，')
            for key in common:
                session.insert(key)
            self.assertIsNone(session.space())
            session.reset()
            session.prior = 1
            for key in common:
                session.insert(key)
            self.assertEqual(session.space(), common + ' ')

    def test_standard_an_space_keeps_chinese_and_numeric_context(self):
        decoder = self.decoder('default')
        for prefix in ('ji3', 'u '):
            session = Session(decoder)
            for key in prefix:
                if key == ' ':
                    session.space()
                else:
                    session.insert(key)
            before = session.text
            session.insert('0')
            self.assertIsNone(session.space())
            self.assertEqual(session.text, before + '安')
        # Native dictionaries/platform builds may rank first-tone homophones
        # differently (Windows selects 唉 where Arch selects 挨).
        for keys, expected in (('9', {'挨', '唉', '哀'}), ('o', {'欸', '誒'})):
            session = Session(decoder)
            for key in 'ji3':
                session.insert(key)
            before = session.text
            session.insert(keys)
            self.assertIsNone(session.space())
            self.assertEqual(session.text[:-1], before)
            self.assertIn(session.text[-1], expected)
            self.assertEqual(session.commit(raw=True), 'ji3' + keys + ' ')
        for context in ('', 'hello '):
            for literal in ('0', '9'):
                session = Session(decoder)
                decoder.observe_commit(context)
                session.prior = decoder.committed_language(context)
                session.insert(literal)
                self.assertEqual(session.space(), literal + ' ')

    def test_hsu_m_native_final_fallback(self):
        decoder = self.decoder('hsu')
        for prefix in ('', 'xhfxhf'):
            session = Session(decoder)
            for key in prefix:
                session.insert(key)
            before = session.text
            session.insert('m')
            self.assertIsNone(session.space())
            self.assertEqual(session.text, before + '安')
            for key in 'cen':
                session.insert(key)
            self.assertIsNone(session.space())
            self.assertEqual(session.text, before + '安心')
        session = Session(decoder)
        decoder.observe_commit('hello ')
        session.prior = decoder.committed_language('hello ')
        session.insert('m')
        self.assertEqual(session.space(), 'm ')

    def test_first_tone_space_with_sentence_start_and_chinese_context(self):
        cases = {
            'hsu': ('en', 'jxa', 'tem', 'gk', 'by', 'my', 'cl', 'ce', 'gw', 'vg'),
            'default': ('up', '5jo', 'wu0', 'e;', '18', 'a8', 'g/', 'vu', 'el', 'tk'),
        }
        for layout, words in cases.items():
            decoder = self.decoder(layout)
            for prefix in ('', 'hello ', 'xhf' if layout == 'hsu' else 'ji3',
                           'e ' if layout == 'hsu' else 'u '):
                for word in words:
                    with self.subTest(layout=layout, prefix=prefix, word=word):
                        session = Session(decoder)
                        committed = ''
                        for char in prefix:
                            if char == ' ':
                                committed += session.space() or ''
                            else:
                                session.insert(char)
                        before = session.text
                        for char in word:
                            session.insert(char)
                        result = session.space()
                        english = (prefix in ('', 'hello ') and word in ('up', 'by', 'my')) or (
                            prefix == 'hello ' and word in ('en', 'gk', 'cl', 'ce', 'gw', 'vg', '18'))
                        if english:
                            self.assertEqual(result, word + ' ')
                            self.assertEqual(session.keys, '')
                        else:
                            self.assertIsNone(result)
                            self.assertEqual(len(session.text), len(before) + 1)
                            self.assertTrue(all(ord(char) >= 0x3400 for char in session.text))
                            self.assertEqual(committed, 'hello ' if prefix == 'hello ' else '')
                            # More typing must not revert the completed tone
                            # back to an English dictionary abbreviation.
                            confirmed = session.text
                            for char in 'hello':
                                session.insert(char)
                            self.assertEqual(session.text, confirmed + 'hello')

    def test_first_tone_space_does_not_lock_the_provisional_homophone(self):
        for layout, prefix, tone, rest, expected in (
                ('hsu', '', 'en', 'xaj', '因為'),
                ('hsu', 'xhf', 'en', 'xaj', '我因為'),
                ('default', 'ji3', 'up', 'jo4', '我因為')):
            decoder = self.decoder(layout)
            session = Session(decoder)
            for char in prefix + tone:
                session.insert(char)
            self.assertIsNone(session.space())
            self.assertEqual(session.overrides, [])
            for char in rest:
                session.insert(char)
            self.assertEqual(session.text, expected)
            self.assertEqual(session.commit(), expected)
        decoder = self.decoder('hsu')
        session = Session(decoder)
        for char in 'desktopjxa':
            session.insert(char)
        session.space()
        for char in 'hello':
            session.insert(char)
        self.assertEqual(session.text, 'desktop追hello')
        # A second first-tone space must retain the earlier Chinese context.
        session = Session(decoder)
        for word in ('en', 'cl'):
            for char in word:
                session.insert(char)
            self.assertIsNone(session.space())
        self.assertEqual(len(session.text), 2)
        self.assertTrue(all(ord(char) >= 0x3400 for char in session.text))

    def test_explicit_homophone_choice_survives_native_phrase_refinement(self):
        decoder = self.decoder('hsu')
        session = Session(decoder)
        for char in 'en':
            session.insert(char)
        session.space()
        session.cycle(1)
        index = next(i for i, choice in enumerate(session.choices) if choice['text'] == '音')
        session.choose(index)
        for char in 'xaj':
            session.insert(char)
        self.assertTrue(session.text.startswith('音'))
        self.assertEqual(len(session.text), 2)

    def test_first_tone_can_be_reselected_and_raw_keys_are_preserved(self):
        for layout, keys in (('hsu', 'en'), ('default', '5jo')):
            decoder = self.decoder(layout)
            session = Session(decoder)
            for char in keys:
                session.insert(char)
            self.assertIsNone(session.space())
            session.cycle(1)
            target = '因' if layout == 'hsu' else '追'
            index = next(i for i, choice in enumerate(session.choices) if choice['text'] == target)
            self.assertIsNone(session.choose(index))
            for char in 'hello':
                session.insert(char)
            self.assertEqual(session.text, target + 'hello')
            self.assertEqual(session.commit(raw=True), keys + ' hello')
        decoder = self.decoder('hsu')
        session = Session(decoder)
        for char in 'en':
            session.insert(char)
        session.space()
        session.erase()  # Removing the physical tone key invalidates its lock.
        self.assertEqual(session.overrides, [])
        self.assertEqual(session.keys, 'en')
        self.assertEqual(session.tone_spans, [])

    def test_committed_output_language_comes_from_actual_text(self):
        decoder = self.decoder('hsu')
        for text, previous, expected in (
                ('中文 code.', 2, 1), ('code 中文。123😊', 1, 2),
                ('123，😊', 2, 2), ('123', 1, 1), ('123', 0, 0),
                ('中文\n', 2, 0), ('中文\nhello', 2, 1),
                ('𠀀', 0, 2), ('ＡＢＣ', 0, 1)):
            self.assertEqual(decoder.committed_language(text, previous), expected)
        self.assertEqual(decoder.lib.mc_committed_language(b'\xff', 2), 0)
        for text, expected in (('中文 code.', 1), ('code 中文。', 2)):
            session = Session(decoder)
            session.keys = 'fixture'
            session.choices = [{'text': text, 'segments': [
                {'keys': 'fixture', 'text': text, 'language': 4}]}]
            self.assertEqual(session.commit(), text)
            self.assertEqual(session.prior, expected)
            self.assertEqual(session.keys, '')

    def test_enter_commit_biases_the_next_composition_without_preedit(self):
        for layout, chinese_keys, ambiguous in (('hsu', 'xhf', 'by'), ('default', 'ji3', 'up')):
            decoder = self.decoder(layout)
            session = Session(decoder)
            for char in chinese_keys:
                session.insert(char)
            self.assertEqual(session.commit(), '我')
            self.assertEqual(session.keys, '')
            for char in ambiguous:
                session.insert(char)
            self.assertIsNone(session.space())
            self.assertEqual(len(session.text), 1)
            self.assertGreaterEqual(ord(session.text), 0x3400)
            session.reset()
            for char in 'hello':
                session.insert(char)
            self.assertEqual(session.commit(), 'hello')
            for char in ambiguous:
                session.insert(char)
            self.assertEqual(session.space(), ambiguous + ' ')
            session.prior = 2
            for char in 'my':
                session.insert(char)
            self.assertEqual(session.commit(raw=True), 'my')
            self.assertEqual(session.prior, 1)

    def test_english_and_identifiers_both_layouts(self):
        for layout in ('hsu', 'default'):
            decoder = self.decoder(layout)
            for word in ('desktop', 'english', 'is', "tea's", 'fox', 'jump', 'dog', 'lazy',
                         'iccp', 'sensor_42', 'v1.3.7', '2026', '13.75', 'open-minded', 'qzxvblorp'):
                with self.subTest(layout=layout, word=word):
                    choices = decoder.decode(word, prior=1, boundary=True)
                    self.assertEqual(choices[0]['text'], word)
                    self.assertEqual(''.join(s['keys'] for s in choices[0]['segments']), word)

    def test_standard_chinese_and_mixed(self):
        decoder = self.decoder('default')
        self.assertEqual(decoder.decode('204g4')[0]['text'], '但是')
        self.assertEqual(decoder.decode('ji3')[0]['text'], '我')
        self.assertIn('call', decoder.decode('ji32/32/3callsu3')[0]['text'])

    def test_hsu_by_has_distinct_english_and_first_tone_candidates(self):
        decoder = self.decoder('hsu')
        for prior in (0, 1, 2):
            for boundary in (False, True):
                choices = decoder.decode('by', prior, boundary)
                self.assertEqual([choice['text'] for choice in choices], ['by', '八'])
                self.assertEqual(choices[1]['segments'], [{'keys': 'by ', 'text': '八', 'language': 2}])
        session = Session(decoder)
        session.insert('b')
        session.insert('y')
        self.assertEqual(session.space(), 'by ')
        for keys, expected in (('xhfby', '我八'), ('e by', '一八')):
            session = Session(decoder)
            for char in keys:
                session.insert(char)
            self.assertIsNone(session.space())
            self.assertEqual(session.text, expected)

    def test_homophones_are_expanded_only_when_opened(self):
        for layout, keys in (('hsu', 'ef'), ('default', 'u3')):
            decoder = self.decoder(layout)
            before = decoder.decode(keys)
            session = Session(decoder)
            for char in keys:
                session.insert(char)
            text = session.text
            session.cycle(1)
            texts = [choice['text'] for choice in session.choices]
            for word in ('以', '已', '乙', '椅', '蟻'):
                self.assertIn(word, texts)
            self.assertIn(keys, texts)
            self.assertEqual(len(texts), len(set(texts)))
            self.assertEqual(session.text, text)
            self.assertEqual(decoder.decode(keys), before)
            session.selected = texts.index('椅')
            session.show_candidates = False
            session.cycle(1)
            self.assertEqual(session.text, '椅')
            self.assertEqual(session.commit(), '椅')
            with self.assertRaises(RuntimeError):
                decoder.candidates(keys, 0, False, len(keys) + 1)
            self.assertFalse(decoder.lib.mc_candidates(None, b'ef', 0, 0, 2))

    def test_multiple_chinese_characters_can_be_corrected_without_committing(self):
        for layout, reading in (('hsu', 'ef'), ('default', 'u3')):
            session = Session(self.decoder(layout))
            for char in reading * 2:
                session.insert(char)
            session.move(-1)
            self.assertEqual(session.cursor, len(reading))
            session.move(-1)
            self.assertEqual(session.cursor, 0)
            session.cycle(1)
            first = next(i for i, item in enumerate(session.choices) if item['text'].startswith('椅'))
            self.assertIsNone(session.choose(first))
            self.assertTrue(session.keys)
            self.assertFalse(session.show_candidates)
            session.move(1)
            self.assertEqual(session.cursor, len(reading))
            session.cycle(1)
            second = next(i for i, item in enumerate(session.choices) if item['text'] == '椅以')
            self.assertIsNone(session.choose(second))
            self.assertEqual(session.text, '椅以')
            session.cursor = len(session.keys)
            for char in 'hello':
                session.insert(char)
            self.assertEqual(session.text, '椅以hello')
            session.cursor = 0
            session.erase(False)
            self.assertEqual(len(session.overrides), 1)
            self.assertEqual(session.overrides[0][0], len(reading) - 1)
            session.reset()
            self.assertFalse(session.overrides)

    def test_first_tone_choice_survives_english_and_can_be_edited_again(self):
        session = Session(self.decoder('hsu'))
        for char in 'by':
            session.insert(char)
        session.cycle(1)
        index = next(i for i, item in enumerate(session.choices) if item['text'] == '八')
        self.assertIsNone(session.choose(index))
        self.assertEqual(session.keys, 'by')
        self.assertEqual(session.text_cursor, 1)
        for char in 'hello':
            session.insert(char)
        self.assertEqual(session.text, '八hello')
        session.cursor = 0
        session.cycle(1)
        index = next(i for i, item in enumerate(session.choices) if item['text'] == '巴hello')
        self.assertIsNone(session.choose(index))
        self.assertEqual(session.text, '巴hello')
        self.assertEqual(session.keys, 'byhello')
        self.assertEqual(session.commit(), '巴hello')

    def test_raw_commit_after_first_tone_selection_keeps_actual_keys(self):
        session = Session(self.decoder('hsu'))
        for char in 'by':
            session.insert(char)
        session.cycle(1)
        session.choose(next(i for i, item in enumerate(session.choices) if item['text'] == '八'))
        self.assertEqual(session.commit(raw=True), 'by')

    def test_space_in_english_menu_keeps_the_word_separator(self):
        session = Session(self.decoder('hsu'))
        for char in 'desktop':
            session.insert(char)
        session.cycle(1)
        self.assertEqual(session.space(), 'desktop ')
        self.assertTrue(session.boundary)

    def test_homophones_keep_mixed_prefix_and_suffix(self):
        decoder = self.decoder('hsu')
        keys = 'hello efworld'
        choices = decoder.decode(keys)
        # Pick the Chinese syllable in the middle, retaining English on both sides.
        expanded = decoder.candidates(keys, 0, False, len('hello '))
        self.assertTrue(any(choice['text'] == 'hello 椅world' for choice in expanded))
        self.assertIn(choices[0]['text'], [choice['text'] for choice in expanded])

    def test_boundaries_rejected_without_crash(self):
        decoder = self.decoder('hsu')
        self.assertTrue(decoder.decode(''))
        for keys in ('x' * 129, '\n', '\x01', 'a\0b'):
            with self.assertRaises(RuntimeError):
                decoder.decode(keys)
        with self.assertRaises(UnicodeEncodeError):
            decoder.decode('中文')
        self.assertFalse(decoder.lib.mc_decode(None, b'hello', 0, 0))
        self.assertFalse(decoder.lib.mc_create(None, None, 0))

    def test_short_word_candidate_text_is_unique(self):
        for layout in ('hsu', 'default'):
            decoder = self.decoder(layout)
            for keys in ('te', 'by', 'my', 'is', 'to', 'in', 'at', 'as', 'am', 'an', 'be', 'he', 'we', 'go', 'me', 'it', 'if', 'do'):
                for prior in (0, 1, 2):
                    choices = decoder.decode(keys, prior)
                    texts = [choice['text'] for choice in choices]
                    self.assertEqual(len(texts), len(set(texts)), (layout, keys, texts))

    def test_session_edit_and_space(self):
        for layout in ('hsu', 'default'):
            s = Session(self.decoder(layout))
            s.prior = 1
            for c in 'desktop':
                self.assertTrue(s.insert(c))
            before = s.text
            s.move(-1)
            self.assertEqual(s.text, before)
            s.move(1)
            self.assertEqual(s.space(), 'desktop ')
            self.assertEqual(s.keys, '')
            for c in 'abc':
                s.insert(c)
            s.move(-1)
            s.erase()
            self.assertEqual(s.keys, 'ac')
            s.erase(False)
            self.assertEqual(s.keys, 'a')
            self.assertEqual(s.commit(raw=True), 'a')

    def test_first_tone_and_reset(self):
        s = Session(self.decoder('default'))
        for c in 'g':
            s.insert(c)
        self.assertIsNone(s.space())
        self.assertEqual(s.keys, 'g ')
        self.assertTrue(s.text)
        s.cycle(1)
        self.assertTrue(s.show_candidates)
        s.reset()
        self.assertEqual(s.text, '')
        self.assertEqual(s.cursor, 0)
        self.assertFalse(s.show_candidates)


if __name__ == '__main__':
    unittest.main()
