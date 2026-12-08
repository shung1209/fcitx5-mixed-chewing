# SPDX-License-Identifier: LGPL-2.1-or-later
# Generated with AI assistance from Codex.
"""Exercise PIME callbacks without needing Windows TSF on the test host."""
from pathlib import Path
import os
import sys
import tempfile
import types
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'input_methods'))


class TextService:
    def __init__(self, client):
        self.keyboardOpen = True
        self.reply = {}

    def onCompositionTerminated(self, forced):
        self.reply.clear()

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
        self.keyCode = key or char
        self.modifiers = modifiers

    def isKeyDown(self, key):
        return key in self.modifiers


class AdapterTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.decoder = Decoder(LIBRARY, os.environ.get('MC_TEST_DICT', ''), str(Path(self.temp.name) / 'probe'), 'default')
        self.service = MixedChewingTextService(None)
        self.service.session = Session(self.decoder)
        self.service.session.prior = 1

    def tearDown(self):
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


if __name__ == '__main__':
    unittest.main()
