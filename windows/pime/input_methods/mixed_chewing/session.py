# SPDX-License-Identifier: LGPL-2.1-or-later
# Generated with AI assistance from Codex.
"""Platform-neutral composition state; key filtering never modifies it."""


class Session:
    PAGE_SIZE = 5

    def __init__(self, decoder):
        self.decoder = decoder
        self.reset()

    def reset(self):
        self.keys = ''
        self.cursor = 0
        self.choices = []
        self.selected = 0
        self.show_candidates = False
        self.prior = 0
        self.boundary = True

    def refresh(self):
        if not self.keys:
            self.choices = []
        else:
            self.choices = self.decoder.decode(self.keys, self.prior, self.boundary)
        self.selected = 0
        self.show_candidates = False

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
        self.keys = self.keys[:self.cursor] + char + self.keys[self.cursor:]
        self.cursor += len(char)
        self.refresh()
        return True

    def move(self, delta):
        self.cursor = max(0, min(len(self.keys), self.cursor + delta))

    def erase(self, backward=True):
        index = self.cursor - 1 if backward else self.cursor
        if 0 <= index < len(self.keys):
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
                self.choices = self.decoder.candidates(self.keys, self.prior, self.boundary, self.cursor)
                self.selected = next((i for i, choice in enumerate(self.choices) if choice['text'] == current), 0)
            self.show_candidates = True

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
        language = 0
        if self.choices and not raw:
            parts = self.choices[self.selected]['segments']
            if parts:
                language = parts[-1]['language']
        self.reset()
        self.prior = language if language in (1, 2) else 0
        self.boundary = space
        return text + (' ' if space else '')

    def space(self):
        if not self.keys:
            self.boundary = True
            return ' '
        if self.cursor == len(self.keys) and self.choices and not self.show_candidates:
            parts = self.choices[self.selected]['segments']
            tail = parts[-1]
            prior = parts[-2]['language'] if len(parts) > 1 else self.prior
            if self.decoder.first_tone(tail['keys'], prior, self.boundary if len(parts) == 1 else False):
                self.insert(' ')
                return None
        return self.commit(space=True)
