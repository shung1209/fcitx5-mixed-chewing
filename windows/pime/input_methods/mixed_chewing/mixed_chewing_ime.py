# SPDX-License-Identifier: LGPL-2.1-or-later
# Generated with AI assistance from Codex.
"""PIME adapter. Uses the installed textService API, never replaces it."""
import json
import os
from pathlib import Path
import tempfile

from textService import TextService
from .native import Decoder
from .session import Session

BACK, TAB, ENTER, ESC, SPACE = 8, 9, 13, 27, 32
PAGE_UP, PAGE_DOWN = 33, 34
HOME, END, LEFT, UP, RIGHT, DOWN, DELETE = 36, 35, 37, 38, 39, 40, 46


class MixedChewingTextService(TextService):
    def __init__(self, client):
        super().__init__(client)
        self.session = None
        self.decoder = None
        self._probe_dir = None
        self.error = ''
        self.layout = 'hsu'
        self._layout_key_down = False

    def _config_path(self):
        return Path(os.environ['LOCALAPPDATA']) / 'MixedChewing' / 'pime.json'

    def _new_decoder(self, layout):
        folder = Path(__file__).resolve().parent
        config_root = self._config_path().parent
        config_root.mkdir(parents=True, exist_ok=True)
        probe = tempfile.TemporaryDirectory(prefix='pime-probe-', dir=str(config_root))
        try:
            decoder = Decoder(str(folder / 'native' / 'mixed_chewing_core.dll'),
                              str(folder / 'native' / 'dict'),
                              str(Path(probe.name) / 'probe.dat'), layout)
            return decoder, probe
        except Exception:
            probe.cleanup()
            raise

    def _switch_layout(self):
        if self.session.keys:
            self.showMessage('請先按 Enter 送出，或按 Esc 取消組字，再切換鍵盤。', 4)
            return
        layout = 'default' if self.layout == 'hsu' else 'hsu'
        decoder = probe = None
        temporary_path = None
        try:
            # Prepare the new context and persist first; failures retain the
            # current working decoder and never discard composition.
            decoder, probe = self._new_decoder(layout)
            config = self._config_path()
            options = json.loads(config.read_text(encoding='utf-8-sig')) if config.exists() else {}
            options['layout'] = layout
            with tempfile.NamedTemporaryFile(mode='w', encoding='utf-8', dir=str(config.parent),
                                             prefix='pime-', suffix='.tmp', delete=False) as file:
                temporary_path = Path(file.name)
                json.dump(options, file, ensure_ascii=False)
            os.replace(str(temporary_path), str(config))
        except Exception as exc:
            if decoder:
                decoder.close()
            if probe:
                probe.cleanup()
            if temporary_path and temporary_path.exists():
                temporary_path.unlink()
            self.showMessage('鍵盤切換失敗，保留目前設定：' + str(exc), 5)
            return
        self._close()
        self.decoder, self._probe_dir = decoder, probe
        self.session = Session(decoder)
        self.layout = layout
        self.showMessage('標準注音' if layout == 'default' else '許氏注音', 3)
        self._publish()

    def onActivate(self):
        self._close()
        try:
            config = self._config_path()
            options = json.loads(config.read_text(encoding='utf-8-sig')) if config.exists() else {}
            self.layout = options.get('layout', 'hsu')
            self.decoder, self._probe_dir = self._new_decoder(self.layout)
            self.session = Session(self.decoder)
            self.error = ''
            self.setSelKeys('1234567890')
            self.customizeUI(candPerRow=1, candUseCursor=True)
        except Exception as exc:
            self._close()
            # Missing/wrong-bitness DLL must not intercept and lose app input.
            self.error = str(exc)
            self.showMessage('Mixed Chewing could not load: ' + self.error, 8)
        self._publish()

    def _close(self):
        self.session = None
        self._layout_key_down = False
        if self.decoder:
            self.decoder.close()
            self.decoder = None
        if self._probe_dir:
            self._probe_dir.cleanup()
            self._probe_dir = None

    @staticmethod
    def _grid_label(text, reference):
        if len(text) <= 8:
            return text
        common = 0
        if text != reference:
            while common < min(len(text), len(reference)) and text[common] == reference[common]:
                common += 1
        start = min(max(common - 2, 0), len(text) - 8)
        return ('…' if start else '') + text[start:start + 8] + ('…' if start + 8 < len(text) else '')

    def _publish(self):
        s = self.session
        text = s.text if s else ''
        self.setCompositionString(text)
        cursor = s.text_cursor if s else 0
        # TSF positions count UTF-16 code units, Python counts code points.
        self.setCompositionCursor(len(text[:cursor].encode('utf-16-le')) // 2)
        self.customizeUI(candPerRow=5 if s and s.grid else 1, candUseCursor=True)
        self.setSelKeys(s.selection_keys if s else '12345')
        labels = [c.get('label', c['text']) for c in s.choices] if s else []
        self.setCandidateList([self._grid_label(label, labels[0]) if s.grid else label
                               for label in labels[s.page_start:s.page_start + s.PAGE_SIZE]]
                              if s and s.show_candidates else [])
        self.setCandidateCursor(s.selected % s.PAGE_SIZE if s else 0)
        self.setShowCandidates(bool(s and s.show_candidates))

    def _context_boundary_event(self, event):
        s = self.session
        if not s or s.keys or s.prior not in (1, 2):
            return False
        if event.keyCode in (BACK, DELETE, TAB, ENTER, ESC, HOME, END, LEFT, RIGHT, UP, DOWN, PAGE_UP, PAGE_DOWN):
            return True
        return event.isKeyDown(17) and (event.keyCode in (86, 88, 89, 90) or
                                       event.charCode in (ord('v'), ord('x'), ord('y'), ord('z')))

    def filterKeyDown(self, event):
        if not self.keyboardOpen or not self.session:
            return False
        if any(event.isKeyDown(code) for code in (18, 91, 92)):
            return False
        # A bare mention trigger belongs to the application, not TSF preedit.
        # Keep @ inside an active composition (e.g. an email) unchanged.
        if event.charCode == ord('@') and not self.session.keys:
            return False
        if event.keyCode == SPACE and event.isKeyDown(17) and event.isKeyDown(16):
            return True
        if self._context_boundary_event(event):
            return True
        if event.isKeyDown(17):
            return bool(self.session.keys and event.keyCode == ENTER)
        if self.session.show_candidates and event.keyCode in (PAGE_UP, PAGE_DOWN):
            return True
        if self.session.keys and event.keyCode in (BACK, DELETE, TAB, ENTER, ESC, HOME, END, LEFT, RIGHT, UP, DOWN):
            return True
        return 32 <= event.charCode <= 126

    def onKeyDown(self, event):
        if not self.filterKeyDown(event):
            return False
        s = self.session
        if self._context_boundary_event(event):
            s.reset()
            # There was no composition; avoid a redundant TSF update.
            return False
        key = event.keyCode
        if key == SPACE and event.isKeyDown(17) and event.isKeyDown(16):
            if not self._layout_key_down:
                self._switch_layout()
                self._layout_key_down = True
            return True
        if key == ENTER:
            committed = s.choose(s.selected) if s.show_candidates and not event.isKeyDown(17) else s.commit(raw=event.isKeyDown(17))
            if committed is not None:
                self.setCommitString(committed)
        elif key == SPACE:
            committed = s.space()
            if committed is not None:
                self.setCommitString(committed)
        elif key == ESC:
            if s.show_candidates:
                s.show_candidates = False
            else:
                s.reset()
        elif key in (LEFT, RIGHT):
            if s.show_candidates:
                if s.grid:
                    s.grid_move(horizontal=-1 if key == LEFT else 1)
                else:
                    s.page(-1 if key == LEFT else 1)
            else:
                s.move(-1 if key == LEFT else 1)
        elif key in (HOME, END):
            s.cursor = 0 if key == HOME else len(s.keys)
            s.show_candidates = False
        elif key in (BACK, DELETE):
            s.erase(key == BACK)
        elif key in (PAGE_UP, PAGE_DOWN) and s.show_candidates:
            s.page(-1 if key == PAGE_UP else 1)
        elif key == DOWN and event.isKeyDown(16):
            s.toggle_grid()
        elif key in (DOWN, UP, TAB):
            if s.show_candidates and s.grid and key != TAB:
                s.grid_move(vertical=-1 if key == UP else 1)
            else:
                if not s.show_candidates:
                    s.grid = False
                s.cycle(-1 if key == UP else 1)
        elif s.show_candidates and ((s.grid and chr(event.charCode).lower() in s.selection_keys) or 49 <= event.charCode <= 57):
            offset = s.selection_keys.find(chr(event.charCode).lower())
            if 0 <= offset < s.PAGE_SIZE and s.page_start + offset < len(s.choices):
                committed = s.choose(s.page_start + offset)
                if committed is not None:
                    self.setCommitString(committed)
        else:
            if not s.insert(chr(event.charCode)):
                self.showMessage('Composition limit reached; press Enter to commit.', 3)
        self._publish()
        return True

    def filterKeyUp(self, event):
        return self._layout_key_down and event.keyCode == SPACE

    def onKeyUp(self, event):
        if self.filterKeyUp(event):
            self._layout_key_down = False
            return True
        return False

    def onCompositionTerminated(self, forced):
        super().onCompositionTerminated(forced)
        if self.session and (forced or self.session.keys):
            self.session.reset()
            self._publish()

    def onKeyboardStatusChanged(self, opened):
        self.keyboardOpen = opened
        if not opened and self.session:
            self._layout_key_down = False
            self.session.reset()
            self._publish()

    def onDeactivate(self):
        self._close()
        self._publish()
