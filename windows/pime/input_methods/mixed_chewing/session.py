# SPDX-License-Identifier: LGPL-2.1-or-later
# Generated with AI assistance from Codex.
"""Platform-neutral composition state; key filtering never modifies it."""
from copy import deepcopy


class Session:
    COMPACT_PAGE_SIZE = 5
    GRID_PAGE_SIZE = 25
    GRID_COLUMNS = 5
    GRID_SELECTION_KEYS = "1234567890abcdefghijklmno"

    def __init__(self, decoder):
        self.decoder = decoder
        self.reset()

    def reset(self, preserve_context=False):
        if not preserve_context:
            self.decoder.reset_context()
        self.grid = False
        self.keys = ''
        self.cursor = 0
        self.choices = []
        self.selected = 0
        self.show_candidates = False
        self.overrides = []
        self.tone_spans = []
        self.prior = 0
        self.boundary = True

    def refresh(self):
        if not self.keys:
            self.choices = []
        else:
            self.choices = self._apply_overrides(self.decoder.decode(self.keys, self.prior, self.boundary))
            if self.overrides or self.tone_spans:
                # Fixed character boundaries belong to the editor. Decode only
                # the surrounding unconfirmed text with the production core.
                fixed = self._locked_choice()
                self.choices = [fixed] + [item for item in self.choices if item['text'] != fixed['text']]
        self.selected = 0
        self.show_candidates = False

    def _locked_choice(self):
        parts = []
        position = 0
        prior = self.prior
        locks = {item[0]: item for item in self.tone_spans}
        locks.update({item[0]: item for item in self.overrides})
        for start, end, keys, text in sorted(locks.values()):
            if start > position:
                parts.extend(self.decoder.decode(self.keys[position:start], prior,
                                                  self.boundary if position == 0 else False)[0]['segments'])
            parts.append({'keys': keys, 'text': text, 'language': 2})
            position = min(end, len(self.keys))
            prior = 2
        if position < len(self.keys):
            parts.extend(self.decoder.decode(self.keys[position:], prior, False)[0]['segments'])
        choice = self.decoder.refine_chinese(parts)
        return self._apply_overrides([choice])[0]

    def _character_menu(self):
        current = self.choices[self.selected]
        start = 0
        for index, part in enumerate(current['segments']):
            end = start + len(part['keys'])
            active = start <= self.cursor < end or (self.cursor == len(self.keys) and end >= self.cursor)
            if active and ((part['language'] == 2 and len(part['text']) == 1) or
                           (part['language'] in (1, 3, 5) and part['keys'] == part['text'])):
                local = self.decoder.candidates(part['keys'],
                                                2 if part['language'] == 2 else 1, False, 0)
                result = [deepcopy(current)]
                result[0]['label'] = part['text']
                for replacement in local:
                    # Keep both sides of the edited character exactly as shown.
                    alternative = deepcopy(current)
                    replacement = deepcopy(replacement)
                    extra = sum(len(item['keys']) for item in replacement['segments']) - len(part['keys'])
                    if extra == 1 and replacement['segments'][-1]['keys'].endswith(' '):
                        replacement['segments'][-1]['keys'] = replacement['segments'][-1]['keys'][:-1]
                    alternative['segments'][index:index + 1] = replacement['segments']
                    alternative['text'] = ''.join(item['text'] for item in alternative['segments'])
                    alternative['label'] = replacement['text']
                    result.append(alternative)
                unique = {}
                for item in result:
                    unique.setdefault(item['text'], item)
                return list(unique.values())
            start = end
        return None

    def _apply_overrides(self, choices, editing=False):
        # Confirmed character boundaries are editing state, never a second ranker.
        for choice in choices:
            start = 0
            for part in choice['segments']:
                end = start + len(part['keys'])
                active = start <= self.cursor < end or (self.cursor == len(self.keys) and end >= self.cursor)
                for a, b, keys, text in self.overrides:
                    if a == start and b == end and keys == part['keys'] and part['language'] == 2:
                        if not (editing and active):
                            part['text'] = text
                start = end
            choice['text'] = ''.join(part['text'] for part in choice['segments'])
        unique = {}
        for choice in choices:
            unique.setdefault(choice['text'], choice)
        return list(unique.values())

    def _shift_overrides(self, index, removed, added):
        def shift(items):
            result = []
            for a, b, keys, text in items:
                if (removed and a <= index < b) or (not removed and a < index < b):
                    continue
                if index < a or (not removed and index == a):
                    a += added - removed
                    b += added - removed
                result.append((a, b, keys, text))
            return result
        self.overrides = shift(self.overrides)
        self.tone_spans = shift(self.tone_spans)

    def _complete_first_tone(self):
        locks = self.overrides + self.tone_spans
        split = max((item[1] for item in locks), default=0)
        if not split:
            return self.decoder.complete_first_tone(self.keys, self.prior, self.boundary)
        # Confirmed editor boundaries provide Chinese context, but the core
        # still decides the next syllable and corrects unselected homophones.
        choices = self.decoder.complete_first_tone(self.keys[split:], 2, False)
        prefix = []
        raw = 0
        for part in self.choices[self.selected]['segments']:
            raw += len(part['keys'])
            if raw > split:
                break
            prefix.append(part)
        for choice in choices:
            choice['segments'] = deepcopy(prefix) + choice['segments']
            choice.update(self.decoder.refine_chinese(choice['segments']))
        return choices

    def choose(self, index):
        choice = self.choices[index]
        start = 0
        for part in choice['segments']:
            end = start + len(part['keys'])
            active = start <= self.cursor < end or (self.cursor == len(self.keys) and end >= self.cursor)
            if active and part['language'] == 2 and len(part['text']) == 1:
                # Inferred tone spaces are decoder metadata, not physical
                # keystrokes. Keep raw commit and caret positions unchanged.
                if end > len(self.keys):
                    part['keys'] = self.keys[start:]
                    end = len(self.keys)
                self.overrides = [item for item in self.overrides if item[0] != start]
                self.overrides.append((start, end, part['keys'], part['text']))
                self.choices = [choice]
                self.selected = 0
                self.show_candidates = False
                return None
            start = end
        self.selected = index
        return self.commit()

    @property
    def text(self):
        return self.choices[self.selected]['text'] if self.choices else self.keys

    @property
    def text_cursor(self):
        # Match a raw-key caret to rendered segment boundaries. Inside a
        # converted syllable it stays before the character until its last key.
        if not self.choices:
            return self.cursor
        raw = rendered = 0
        for part in self.choices[self.selected]['segments']:
            end = raw + len(part['keys'])
            if self.cursor < end:
                return rendered + (self.cursor - raw if part['keys'] == part['text'] else 0)
            raw = end
            rendered += len(part['text'])
        return rendered

    def insert(self, char):
        if len(self.keys) >= 128:
            # Do not silently truncate or automatically commit ambiguous text.
            return False
        self._shift_overrides(self.cursor, 0, len(char))
        self.keys = self.keys[:self.cursor] + char + self.keys[self.cursor:]
        self.cursor += len(char)
        self.refresh()
        return True

    def move(self, delta):
        if self.choices:
            start = 0
            for part in self.choices[self.selected]['segments']:
                end = min(len(self.keys), start + len(part['keys']))
                if part['language'] == 2 and len(part['text']) == 1:
                    if delta < 0 and start < self.cursor <= end:
                        self.cursor = start
                        return
                    if delta > 0 and start <= self.cursor < end:
                        self.cursor = end
                        return
                start = end
        self.cursor = max(0, min(len(self.keys), self.cursor + delta))

    def erase(self, backward=True):
        index = self.cursor - 1 if backward else self.cursor
        if 0 <= index < len(self.keys):
            self._shift_overrides(index, 1, 0)
            self.keys = self.keys[:index] + self.keys[index + 1:]
            if backward:
                self.cursor -= 1
            self.refresh()

    def cycle(self, delta):
        if self.choices:
            if self.show_candidates:
                self.selected = (self.selected + delta) % len(self.choices)
            else:
                current = self.text
                menu = self._character_menu()
                self.choices = menu if menu is not None else self._apply_overrides(
                    self.decoder.candidates(self.keys, self.prior, self.boundary, self.cursor), editing=True)
                self.selected = next((i for i, choice in enumerate(self.choices) if choice['text'] == current), 0)
            self.show_candidates = True

    @property
    def PAGE_SIZE(self):
        return self.GRID_PAGE_SIZE if self.grid else self.COMPACT_PAGE_SIZE

    @property
    def selection_keys(self):
        return self.GRID_SELECTION_KEYS if self.grid else '12345'

    def toggle_grid(self):
        if not self.show_candidates:
            self.grid = True
            self.cycle(1)
        else:
            self.grid = not self.grid

    def grid_move(self, horizontal=0, vertical=0):
        if not self.show_candidates or not self.choices:
            return
        start = self.page_start
        end = min(start + self.PAGE_SIZE, len(self.choices))
        offset = self.selected - start
        if vertical:
            target = self.selected + vertical * self.GRID_COLUMNS
            if start <= target < end:
                self.selected = target
        elif horizontal:
            target = self.selected + horizontal
            if start <= target < end and (target - start) // self.GRID_COLUMNS == offset // self.GRID_COLUMNS:
                self.selected = target

    @property
    def page_start(self):
        return (self.selected // self.PAGE_SIZE) * self.PAGE_SIZE

    def page(self, delta):
        if self.show_candidates and self.choices:
            last_page = (len(self.choices) - 1) // self.PAGE_SIZE
            page = max(0, min(last_page, self.selected // self.PAGE_SIZE + delta))
            self.selected = page * self.PAGE_SIZE

    def commit(self, raw=False, space=False):
        text = self.keys if raw else self.text
        # Use actual output, including raw commits and mixed/punctuated tails.
        language = self.decoder.committed_language(text, self.prior)
        self.reset(preserve_context=True)
        self.decoder.observe_commit(text + (' ' if space else ''))
        self.prior = language
        self.boundary = space
        return text + (' ' if space else '')

    def space(self):
        if self.show_candidates:
            committed = self.choose(self.selected)
            if committed is not None:
                self.boundary = True
                self.decoder.observe_commit(' ')
                return committed + ' '
            return None
        if not self.keys:
            self.boundary = True
            self.decoder.observe_commit(' ')
            return ' '
        if self.cursor == len(self.keys) and self.choices and not self.show_candidates:
            completed = self._complete_first_tone()
            if completed:
                # The shared C++ core decides the span and native glyph. Keep
                # its completed syllable editable when more text is typed.
                self._shift_overrides(self.cursor, 0, 1)
                self.keys += ' '
                self.cursor += 1
                self.choices = self._apply_overrides(completed)
                self.selected = 0
                tail = self.choices[0]['segments'][-1]
                start = len(self.keys) - len(tail['keys'])
                self.tone_spans = [item for item in self.tone_spans if item[0] != start]
                self.tone_spans.append((start, len(self.keys), tail['keys'], tail['text']))
                return None
        return self.commit(space=True)
