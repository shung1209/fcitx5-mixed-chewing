# SPDX-License-Identifier: LGPL-2.1-or-later
# Generated with AI assistance from Codex.
"""Exercise PIME callbacks without needing Windows TSF on the test host."""
from pathlib import Path
import os
import sys
import tempfile
import types
import unittest
import json
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'input_methods'))


class TextService:
    def __init__(self, client):
        self.keyboardOpen = True
        self.reply = {}

    def onCompositionTerminated(self, forced):
        self.reply.clear()

    def customizeUI(self, **kwargs):
        self.reply['customizeUI'] = kwargs

    def __getattr__(self, name):
        if name.startswith('set'):
            return lambda value: self.reply.update({name: value})
        if name == 'showMessage':
            return lambda text, duration: self.reply.update(message=text)
        raise AttributeError(name)


sys.modules['textService'] = types.SimpleNamespace(TextService=TextService)
from mixed_chewing.mixed_chewing_ime import MixedChewingTextService
from mixed_chewing.native import Decoder
from mixed_chewing.session import Session

LIBRARY = sys.argv.pop(1)


class Event:
    def __init__(self, char=0, key=0, modifiers=()):
        self.charCode = char
        # Windows VK codes for punctuation are OEM_* values, not ASCII.
        # In particular '.' must not masquerade as VK_DELETE (46).
        punctuation = {'@': 50, ';': 186, '=': 187, ',': 188, '-': 189, '.': 190,
                       '/': 191, '`': 192, '[': 219, chr(92): 220, ']': 221, "'": 222}
        char_key = punctuation.get(chr(char), char - 32 if 97 <= char <= 122 else char)
        self.keyCode = key or char_key
        self.modifiers = modifiers

    def isKeyDown(self, key):
        return key in self.modifiers


class AdapterTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.decoder = Decoder(LIBRARY, os.environ.get('MC_TEST_DICT', ''), str(Path(self.temp.name) / 'probe'), 'default')
        self.service = MixedChewingTextService(None)
        self.service.decoder = self.decoder
        self.service.layout = 'default'
        self.service.session = Session(self.decoder)
        self.service.session.prior = 1

    def tearDown(self):
        self.service._close()
        self.decoder.close()
        self.temp.cleanup()

    def type(self, word):
        for char in word:
            event = Event(ord(char))
            before = self.service.session.keys
            self.assertTrue(self.service.filterKeyDown(event))
            self.assertTrue(self.service.filterKeyDown(event))
            self.assertEqual(self.service.session.keys, before)
            self.assertTrue(self.service.onKeyDown(event))

    def test_english_space_commit_and_cursor(self):
        self.type('desktop')
        self.service.onKeyDown(Event(key=37))
        self.assertEqual(self.service.session.cursor, 6)
        self.service.onKeyDown(Event(key=39))
        self.assertEqual(self.service.session.keys, 'desktop')
        self.service.onKeyDown(Event(32))
        self.assertEqual(self.service.reply['setCommitString'], 'desktop ')
        self.assertEqual(self.service.reply['setCompositionString'], '')

    def test_cancellation_cannot_resurrect_text(self):
        self.type('hello')
        self.service.onCompositionTerminated(True)
        self.assertEqual(self.service.session.keys, '')
        self.assertEqual(self.service.reply['setCompositionString'], '')
        self.type('world')
        self.service.onKeyboardStatusChanged(False)
        self.assertFalse(self.service.filterKeyDown(Event(97)))
        self.assertEqual(self.service.session.keys, '')

    def test_shortcuts_and_failed_activation_pass_through(self):
        for modifier in (17, 18, 91, 92):
            self.assertFalse(self.service.filterKeyDown(Event(97, modifiers=(modifier,))))
        self.service.session = None
        self.assertFalse(self.service.filterKeyDown(Event(97)))

    def test_raw_commit_and_candidates(self):
        self.type('hello')
        self.service.onKeyDown(Event(key=40))
        self.assertTrue(self.service.reply['setShowCandidates'])
        self.service.onKeyDown(Event(key=13, modifiers=(17,)))
        self.assertEqual(self.service.reply['setCommitString'], 'hello')
        self.assertFalse(self.service.reply['setShowCandidates'])

    def test_hsu_by_candidates_can_select_eight_without_duplicates(self):
        self.service._close()
        self.service.decoder, self.service._probe_dir = self.new_decoder('hsu')
        self.service.layout = 'hsu'
        self.service.session = Session(self.service.decoder)
        self.type('by')
        self.service.onKeyDown(Event(key=40))
        self.assertEqual(self.service.reply['setCandidateList'][:2], ['by', '八'])
        self.service.onKeyDown(Event(ord('2')))
        self.assertEqual(self.service.reply['setCompositionString'], '八')
        self.assertTrue(self.service.session.keys)
        self.service.onKeyDown(Event(key=13))
        self.assertEqual(self.service.reply['setCommitString'], '八')
        self.assertEqual(self.service.session.keys, '')
        self.service.session.reset()
        self.type('by')
        self.service.onKeyDown(Event(32))
        self.assertEqual(self.service.reply['setCommitString'], 'by ')

    def test_first_tone_space_callbacks_preserve_composition_and_candidates(self):
        for layout, word in (('hsu', 'en'), ('hsu', 'jxa'), ('default', '5jo')):
            self.service._close()
            self.service.decoder, self.service._probe_dir = self.new_decoder(layout)
            self.service.layout = layout
            for prefix in ('', 'e ' if layout == 'hsu' else 'u '):
                self.service.session = Session(self.service.decoder)
                self.service.reply.clear()
                self.type(prefix + word)
                self.service.onKeyDown(Event(ord(' ')))
                text = self.service.reply['setCompositionString']
                self.assertEqual(len(text), 1 if not prefix else 2)
                self.assertNotIn('setCommitString', self.service.reply)
                self.service.onKeyDown(Event(key=40))
                expected = '因' if word == 'en' else '追'
                labels = self.service.reply['setCandidateList']
                all_labels = [c.get('label', c['text']) for c in self.service.session.choices]
                self.assertIn(expected, all_labels)
                self.assertTrue(labels)
                self.service.onKeyDown(Event(key=27))
                self.type('hello')
                self.assertEqual(self.service.reply['setCompositionString'], text + 'hello')

    def test_first_tone_phrase_updates_before_enter(self):
        self.service._close()
        self.service.decoder, self.service._probe_dir = self.new_decoder('hsu')
        self.service.layout = 'hsu'
        self.service.session = Session(self.service.decoder)
        self.service.reply.clear()
        self.type('en ')
        self.type('xaj')
        self.assertEqual(self.service.reply['setCompositionString'], '因為')
        self.assertNotIn('setCommitString', self.service.reply)

    def test_normal_end_composition_retains_actual_committed_language(self):
        for layout, chinese_keys, ambiguous in (('hsu', 'xhf', 'by'), ('default', 'ji3', 'up')):
            self.service._close()
            self.service.decoder, self.service._probe_dir = self.new_decoder(layout)
            self.service.layout = layout
            self.service.session = Session(self.service.decoder)
            self.service.reply.clear()
            self.type(chinese_keys)
            self.service.onKeyDown(Event(key=13))
            self.assertEqual(self.service.reply['setCommitString'], '我')
            self.assertEqual(self.service.reply['setCompositionString'], '')
            self.service.onCompositionTerminated(False)
            self.assertEqual(self.service.session.prior, 2)
            self.type(ambiguous)
            self.service.onKeyDown(Event(ord(' ')))
            self.assertEqual(len(self.service.reply['setCompositionString']), 1)
            self.assertNotIn('setCommitString', self.service.reply)
            self.service.session.reset()
            self.type('hello')
            self.service.onKeyDown(Event(key=13))
            self.service.onCompositionTerminated(False)
            self.assertEqual(self.service.session.prior, 1)
            self.type(ambiguous)
            self.service.onKeyDown(Event(ord(' ')))
            self.assertEqual(self.service.reply['setCommitString'], ambiguous + ' ')

    def test_mixed_sentence_context_survives_normal_end_but_not_forced_end(self):
        for layout, chinese_keys, weak in (('hsu', 'xhf', 'ck'), ('default', 'ji3', 'gp')):
            self.service._close()
            self.service.decoder, self.service._probe_dir = self.new_decoder(layout)
            self.service.layout = layout
            self.service.session = Session(self.service.decoder)
            self.type(chinese_keys * 4)
            self.service.onKeyDown(Event(key=13))
            self.assertEqual(self.service.reply['setCommitString'], '我我我我')
            self.service.onCompositionTerminated(False)
            self.type('meeting ')
            self.assertEqual(self.service.reply['setCommitString'], 'meeting ')
            self.service.onCompositionTerminated(False)
            self.type(weak + ' ')
            self.assertTrue(all(ord(c) >= 0x3400 for c in self.service.session.text))
            self.assertEqual(len(self.service.session.text), 1)
            self.service.onCompositionTerminated(True)
            self.type('hello ')
            self.type(weak + ' ')
            self.assertEqual(self.service.reply['setCommitString'], weak + ' ')

    def test_article_preview_and_phrase_after_live_chinese(self):
        for layout, chinese_keys in (('hsu', 'xhfxhf'), ('default', 'ji3ji3')):
            self.service._close()
            self.service.decoder, self.service._probe_dir = self.new_decoder(layout)
            self.service.layout = layout
            self.service.session = Session(self.service.decoder)
            self.type(chinese_keys)
            self.type('a')
            self.assertEqual(self.service.reply['setCompositionString'], '我我a')
            self.service.onKeyDown(Event(32))
            self.assertEqual(self.service.reply['setCommitString'], '我我a ')
            self.service.onCompositionTerminated(False)
            self.type('raining ')
            self.assertEqual(self.service.reply['setCommitString'], 'raining ')
            self.service.onCompositionTerminated(False)
            self.type('day')
            self.service.onKeyDown(Event(key=13))
            self.assertEqual(self.service.reply['setCommitString'], 'day')

    def test_bare_at_passthrough_cannot_be_committed_again_on_enter(self):
        for layout in ('hsu', 'default'):
            self.service._close()
            self.service.decoder, self.service._probe_dir = self.new_decoder(layout)
            self.service.layout = layout
            self.service.session = Session(self.service.decoder)
            for repeat in range(100):
                self.service.session.reset()
                self.service.reply.clear()
                event = Event(ord('@'), key=50, modifiers=(16,))
                for check in range(3):
                    self.assertFalse(self.service.filterKeyDown(event))
                    self.assertEqual(self.service.session.keys, '')
                self.assertFalse(self.service.onKeyDown(event))
                self.assertNotIn('setCommitString', self.service.reply)
                self.assertNotIn('setCompositionString', self.service.reply)
                self.service.reply.clear()
                self.service.onKeyUp(event)
                self.service.onKeyDown(Event(key=13))
                self.service.onCompositionTerminated(False)
                self.assertNotIn('setCommitString', self.service.reply)
                self.assertNotIn('setCompositionString', self.service.reply)
                self.type('Discarded')
                self.service.onCompositionTerminated(True)
                self.service.reply.clear()
                self.assertFalse(self.service.onKeyDown(event))
                self.assertEqual(self.service.session.keys, '')
                self.type('User@example.com')
                self.service.reply.clear()
                self.service.onKeyDown(Event(key=13))
                self.assertEqual(self.service.reply['setCommitString'], 'User@example.com')
                self.service.onCompositionTerminated(False)
                self.assertNotIn('setCommitString', self.service.reply)
                self.assertEqual(self.service.session.keys, '')

    def test_repeated_commits_and_termination_do_not_replay_old_text(self):
        for layout in ('hsu', 'default'):
            self.service._close()
            self.service.decoder, self.service._probe_dir = self.new_decoder(layout)
            self.service.layout = layout
            self.service.session = Session(self.service.decoder)
            commits = []
            for repeat in range(50):
                for word in ('desktop', 'a', '2024', '284kg', 'Stephen', 'python3'):
                    self.type(word)
                    self.service.reply.clear()
                    self.service.onKeyDown(Event(32))
                    commits.append(self.service.reply.get('setCommitString'))
                    self.assertEqual(commits[-1], word + ' ')
                    self.service.onCompositionTerminated(False)
                    self.assertNotIn('setCommitString', self.service.reply)
                    self.assertNotIn('setCompositionString', self.service.reply)
                    self.service.reply.clear()
                    self.service.onKeyUp(Event(32))
                    self.service.onKeyDown(Event(key=13))
                    self.assertNotIn('setCommitString', self.service.reply)
                    self.assertEqual(self.service.session.keys, '')
            self.assertEqual(len(commits), 300)

    def test_external_navigation_clears_context_and_passes_through(self):
        for event in (Event(key=37), Event(key=8), Event(key=9), Event(key=13),
                      Event(key=36), Event(key=34), Event(key=86, modifiers=(17,)),
                      Event(key=90, modifiers=(17,))):
            self.service.session.reset()
            self.service.session.prior = 2
            self.service.reply.clear()
            self.assertTrue(self.service.filterKeyDown(event))
            self.assertTrue(self.service.filterKeyDown(event))
            self.assertEqual(self.service.session.prior, 2)
            self.assertFalse(self.service.onKeyDown(event))
            self.assertEqual(self.service.session.prior, 0)
            self.assertNotIn('setCommitString', self.service.reply)
        self.service.session.prior = 2
        self.service.onCompositionTerminated(True)
        self.assertEqual(self.service.session.prior, 0)
        self.service.session.prior = 2
        self.service.onKeyboardStatusChanged(False)
        self.assertEqual(self.service.session.prior, 0)

    def test_reported_standard_sentences_via_actual_callbacks(self):
        cases = json.loads((ROOT.parents[1] / 'test/corpora/standard-user-sentences/cases.json').read_text(encoding='utf-8'))
        for prior in range(3):
            for case in cases:
                self.service.session = Session(self.decoder)
                if prior:
                    self.type('hello' if prior == 1 else 'ji3')
                    self.service.onKeyDown(Event(key=13))
                    self.service.onCompositionTerminated(False)
                output = ''
                for row in case['segments']:
                    for char in row['keys']:
                        self.service.reply.clear()
                        self.assertTrue(self.service.onKeyDown(Event(ord(char))))
                        if 'setCommitString' in self.service.reply:
                            output += self.service.reply['setCommitString']
                            self.service.onCompositionTerminated(False)
                self.service.reply.clear()
                self.service.onKeyDown(Event(key=13))
                output += self.service.reply.get('setCommitString', '')
                self.assertEqual(self.service.session.keys, '')
                ascii_part = lambda text: ''.join(c for c in text if ord(c) < 128 and not c.isspace())
                self.assertEqual(ascii_part(output), ascii_part(case['text']), case['id'])
                self.service.onCompositionTerminated(False)

    def test_homophone_menu_selects_another_character(self):
        for layout, keys in (('hsu', 'ef'), ('default', 'u3')):
            self.service._close()
            self.service.decoder, self.service._probe_dir = self.new_decoder(layout)
            self.service.layout = layout
            self.service.session = Session(self.service.decoder)
            for modifiers in ((), (16,)):
                self.service.session.reset()
                self.type(keys)
                before = self.service.session.text
                self.service.onKeyDown(Event(key=40, modifiers=modifiers))
                menu = self.service.reply['setCandidateList']
                self.assertIn('乙', menu)
                self.assertIn('以', menu)
                self.assertEqual(self.service.session.text, before)
                index = menu.index('乙')
                self.assertLess(index, 9)
                self.service.onKeyDown(Event(ord(str(index + 1))))
                self.assertEqual(self.service.reply['setCompositionString'], '乙')
                self.assertFalse(self.service.session.show_candidates)
                self.service.onKeyDown(Event(key=13))
                self.assertEqual(self.service.reply['setCommitString'], '乙')
                self.assertEqual(self.service.session.keys, '')

    def test_correct_two_characters_then_continue_typing_before_commit(self):
        self.service.session.prior = 0
        self.type('u3u3')
        original_tail = self.service.session.text[1:]
        self.assertEqual(len(original_tail), 1)
        self.service.onKeyDown(Event(key=36))
        for expected, movement in (('椅' + original_tail, None), ('椅以', 39)):
            if movement is not None:
                self.service.onKeyDown(Event(key=movement))
                self.assertEqual(self.service.session.cursor, 2)
            self.service.onKeyDown(Event(key=40, modifiers=(16,)))
            for _ in range(200):
                if self.service.session.text == expected:
                    break
                self.service.onKeyDown(Event(key=9))
            self.assertEqual(self.service.session.text, expected)
            self.service.onKeyDown(Event(key=13))
            self.assertFalse(self.service.session.show_candidates)
            self.assertNotIn('setCommitString', self.service.reply)
            self.assertEqual(self.service.reply['setCompositionString'], expected)
        self.service.onKeyDown(Event(key=35))
        self.type('hello')
        self.assertEqual(self.service.session.text, '椅以hello')
        self.service.onKeyDown(Event(key=13))
        self.assertEqual(self.service.reply['setCommitString'], '椅以hello')

    def test_candidate_pages_are_short_and_numbers_follow_the_visible_page(self):
        self.service._close()
        self.service.decoder, self.service._probe_dir = self.new_decoder('hsu')
        self.service.layout = 'hsu'
        self.service.session = Session(self.service.decoder)
        self.type('ef')
        self.service.onKeyDown(Event(key=40))
        self.assertEqual(len(self.service.reply['setCandidateList']), 5)
        first = self.service.reply['setCandidateList'][:]
        self.assertTrue(self.service.filterKeyDown(Event(key=34)))
        self.service.onKeyDown(Event(key=39))
        second = self.service.reply['setCandidateList'][:]
        self.assertLessEqual(len(second), 5)
        self.assertNotEqual(first, second)
        self.assertEqual(self.service.reply['setCandidateCursor'], 0)
        self.service.onKeyDown(Event(key=37))
        self.assertEqual(self.service.reply['setCandidateList'], first)
        self.service.onKeyDown(Event(key=34))
        self.service.onKeyDown(Event(ord('1')))
        self.assertEqual(self.service.reply['setCompositionString'], second[0])
        self.service.onKeyDown(Event(key=13))
        self.assertEqual(self.service.reply['setCommitString'], second[0])

    def test_down_and_shift_down_open_without_changing_selection(self):
        self.service._close()
        self.service.decoder, self.service._probe_dir = self.new_decoder('hsu')
        self.service.layout = 'hsu'
        self.service.session = Session(self.service.decoder)
        for modifiers in ((), (16,)):
            for keys in ('by', 'te', 'my', 'is', 'to', 'in'):
                self.service.session.reset()
                self.type(keys)
                before = self.service.session.text
                self.service.onKeyDown(Event(key=40, modifiers=modifiers))
                texts = self.service.reply['setCandidateList']
                self.assertEqual(len(texts), len(set(texts)))
                self.assertEqual(self.service.reply['setCompositionString'], before)
                self.assertEqual(self.service.session.selected, 0)
                if keys == 'by':
                    self.assertEqual(texts[:2], ['by', '八'])
                    self.service.onKeyDown(Event(key=39 if modifiers else 40))
                    self.assertEqual(self.service.session.text, '八')
                    self.service.onKeyDown(Event(key=13))
                    self.assertEqual(self.service.reply['setCompositionString'], '八')
                    self.assertFalse(self.service.session.show_candidates)
                    self.service.onKeyDown(Event(key=13))
                    self.assertEqual(self.service.reply['setCommitString'], '八')

    def test_grid_opens_25_cells_with_safe_labels_and_two_dimensional_navigation(self):
        self.service.session.prior = 0
        self.type('u3')
        before = self.service.session.text
        self.service.onKeyDown(Event(key=40, modifiers=(16,)))
        s = self.service.session
        self.assertTrue(s.grid)
        self.assertEqual(s.text, before)
        self.assertEqual(self.service.reply['customizeUI']['candPerRow'], 5)
        self.assertEqual(len(self.service.reply['setCandidateList']), 25)
        labels = self.service.reply['setSelKeys']
        self.assertEqual(len(labels), 25)
        self.assertEqual(len(set(labels)), 25)
        self.service.onKeyDown(Event(key=39))
        self.assertEqual(s.selected, 1)
        self.service.onKeyDown(Event(key=40))
        self.assertEqual(s.selected, 6)
        self.service.onKeyDown(Event(key=38))
        self.assertEqual(s.selected, 1)
        self.service.onKeyDown(Event(key=37))
        self.assertEqual(s.selected, 0)
        # Letter label o selects cell 25, preserving the chosen Chinese composition.
        expected = s.choices[24]['text']
        self.service.onKeyDown(Event(ord(labels[24].upper()), modifiers=(16,)))
        self.assertEqual(s.text, expected)
        self.assertFalse(s.show_candidates)
        self.assertNotIn('setCommitString', self.service.reply)

    def test_grid_toggle_preserves_selection_and_compact_down_stays_compact(self):
        self.service.session.prior = 0
        self.type('u3')
        self.service.onKeyDown(Event(key=40))
        s = self.service.session
        self.assertFalse(s.grid)
        self.assertLessEqual(len(self.service.reply['setCandidateList']), 5)
        self.service.onKeyDown(Event(key=40, modifiers=(16,)))
        for _ in range(7):
            self.service.onKeyDown(Event(key=9))
        text, index = s.text, s.selected
        self.service.onKeyDown(Event(key=40, modifiers=(16,)))
        self.assertFalse(s.grid)
        self.assertEqual((s.text, s.selected), (text, index))
        self.assertLessEqual(len(self.service.reply['setCandidateList']), 5)
        self.service.onKeyDown(Event(key=40, modifiers=(16,)))
        self.assertTrue(s.grid)
        self.assertEqual((s.text, s.selected), (text, index))
        self.service.onKeyDown(Event(key=34))
        self.assertEqual(s.selected, 25)
        self.assertLessEqual(len(self.service.reply['setCandidateList']), 25)
        self.service.onKeyDown(Event(key=33))
        self.assertEqual(s.selected, 0)
        self.service.onKeyDown(Event(key=27))
        self.assertFalse(s.show_candidates)
        self.assertTrue(s.keys)
        self.service.onKeyDown(Event(key=40))
        self.assertFalse(s.grid)
        self.assertEqual(self.service.reply['customizeUI']['candPerRow'], 1)
        self.assertEqual(self.service.reply['setSelKeys'], '12345')

    def test_grid_shortens_labels_but_commits_the_complete_payload(self):
        word = 'internationalization'
        self.service.session.prior = 1
        self.type(word)
        self.service.onKeyDown(Event(key=40, modifiers=(16,)))
        self.assertEqual(self.service.session.text, word)
        self.assertLessEqual(len(self.service.reply['setCandidateList'][0]), 10)
        self.assertNotEqual(self.service.reply['setCandidateList'][0], word)
        self.service.onKeyDown(Event(ord('1')))
        self.assertEqual(self.service.reply['setCommitString'], word)

    def test_candidate_labels_only_show_the_edited_character(self):
        self.service.session.prior = 0
        self.type('u3u3')
        s = self.service.session
        prefix = s.text[:1]
        for modifiers in ((), (16,)):
            s.show_candidates = False
            self.service.onKeyDown(Event(key=40, modifiers=modifiers))
            self.assertTrue(all(c['text'].startswith(prefix) for c in s.choices))
            self.assertTrue(all(c['label'] == c['text'][len(prefix):] for c in s.choices))
            self.assertIn('椅', [c['label'] for c in s.choices])
            self.assertTrue(all(len(label) == 1 or label == 'u3'
                                for label in self.service.reply['setCandidateList']))

    def test_literal_target_menu_keeps_both_surrounding_characters(self):
        s = self.service.session
        # A rendered composition with the caret inside an English segment.
        # Local alternatives still come from the production C++ decoder.
        s.keys = 'u3aidu3'
        s.cursor = 3
        s.choices = [{'text': '以aid以', 'segments': [
            {'keys': 'u3', 'text': '以', 'language': 2},
            {'keys': 'aid', 'text': 'aid', 'language': 1},
            {'keys': 'u3', 'text': '以', 'language': 2}]}]
        for modifiers in ((), (16,)):
            s.show_candidates = False
            self.service.onKeyDown(Event(key=40, modifiers=modifiers))
            self.assertEqual(s.text, '以aid以')
            self.assertIn('aid', self.service.reply['setCandidateList'])
            for choice in s.choices:
                self.assertEqual(choice['text'], '以' + choice['label'] + '以')
            self.assertTrue(all('以' not in label for label in self.service.reply['setCandidateList']))

    def new_decoder(self, layout):
        probe = tempfile.TemporaryDirectory(dir=self.temp.name)
        decoder = Decoder(LIBRARY, os.environ.get('MC_TEST_DICT', ''), str(Path(probe.name) / 'probe'), layout)
        return decoder, probe

    def test_layout_toggle_persists_and_ignores_key_repeat(self):
        event = Event(key=32, modifiers=(17, 16))
        config = Path(self.temp.name) / 'MixedChewing' / 'pime.json'
        config.parent.mkdir()
        config.write_text(json.dumps({'layout': 'default', 'other': 42}))
        with patch.dict(os.environ, LOCALAPPDATA=self.temp.name), patch.object(self.service, '_new_decoder', side_effect=self.new_decoder):
            self.assertTrue(self.service.filterKeyDown(event))
            self.assertEqual(json.loads(config.read_text())['layout'], 'default')
            self.service.onKeyDown(event)
            self.assertEqual(self.service.layout, 'hsu')
            self.assertEqual(json.loads(config.read_text()), {'layout': 'hsu', 'other': 42})
            self.service.onKeyDown(event)
            self.assertEqual(self.service.layout, 'hsu')
            self.assertTrue(self.service.onKeyUp(Event(key=32)))
            self.service.onKeyDown(event)
            self.assertEqual(self.service.layout, 'default')
            self.assertEqual(self.service.decoder.decode('ji3')[0]['text'], '我')
            # Reactivation reads the saved choice, rather than resetting Hsu.
            self.service.onActivate()
            self.assertEqual(self.service.layout, 'default')
            self.assertIsNotNone(self.service.session)

    def test_layout_toggle_keeps_composition(self):
        self.type('desktop')
        before = self.service.session.keys
        with patch.object(self.service, '_new_decoder') as create:
            self.service.onKeyDown(Event(key=32, modifiers=(17, 16)))
            create.assert_not_called()
        self.assertEqual(self.service.session.keys, before)
        self.assertEqual(self.service.layout, 'default')

    def test_layout_save_failure_keeps_working_decoder(self):
        old = self.service.decoder
        config = Path(self.temp.name) / 'MixedChewing' / 'pime.json'
        config.parent.mkdir()
        config.write_text('{"layout":"default"}')
        with patch.dict(os.environ, LOCALAPPDATA=self.temp.name), patch.object(self.service, '_new_decoder', side_effect=self.new_decoder), patch('mixed_chewing.mixed_chewing_ime.os.replace', side_effect=PermissionError('read only')):
            self.service.onKeyDown(Event(key=32, modifiers=(17, 16)))
        self.assertIs(self.service.decoder, old)
        self.assertEqual(self.service.layout, 'default')
        self.assertEqual(json.loads(config.read_text())['layout'], 'default')
        self.assertEqual(list(config.parent.glob('*.tmp')), [])
        self.type('desktop')
        self.service.onKeyDown(Event(32))
        self.assertEqual(self.service.reply['setCommitString'], 'desktop ')


if __name__ == '__main__':
    unittest.main()
