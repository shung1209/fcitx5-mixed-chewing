# SPDX-License-Identifier: LGPL-2.1-or-later
# Generated with AI assistance from Codex.
"""cdecl ABI bridge to the shared production decoder; Python 3.8 compatible."""
import ctypes
import json
import os


class Decoder:
    def __init__(self, library, dictionaries, probe, layout):
        if layout not in ('hsu', 'default'):
            raise ValueError('layout must be hsu or default')
        self._dll_directory = None
        if os.name == 'nt':
            self._dll_directory = os.add_dll_directory(os.path.dirname(os.path.abspath(library)))
        try:
            self.lib = ctypes.CDLL(os.path.abspath(library))
            self.lib.mc_abi_version.restype = ctypes.c_int
            if self.lib.mc_abi_version() != 1:
                raise RuntimeError('Unsupported mixed-chewing core ABI')
            self.lib.mc_create.argtypes = [ctypes.c_char_p, ctypes.c_char_p, ctypes.c_int]
            self.lib.mc_create.restype = ctypes.c_void_p
            self.lib.mc_destroy.argtypes = [ctypes.c_void_p]
            self.lib.mc_destroy.restype = None
            self.lib.mc_context_observe.argtypes = [ctypes.c_void_p, ctypes.c_char_p]
            self.lib.mc_context_observe.restype = ctypes.c_int
            self.lib.mc_context_reset.argtypes = [ctypes.c_void_p]
            self.lib.mc_context_reset.restype = None
            self.lib.mc_decode.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_int, ctypes.c_int]
            self.lib.mc_decode.restype = ctypes.c_void_p
            self.lib.mc_candidates.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_int, ctypes.c_int, ctypes.c_int]
            self.lib.mc_candidates.restype = ctypes.c_void_p
            self.lib.mc_complete_first_tone.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_int, ctypes.c_int]
            self.lib.mc_complete_first_tone.restype = ctypes.c_void_p
            self.lib.mc_refine_chinese.argtypes = [ctypes.c_void_p, ctypes.POINTER(ctypes.c_char_p), ctypes.POINTER(ctypes.c_char_p), ctypes.POINTER(ctypes.c_int), ctypes.c_int]
            self.lib.mc_refine_chinese.restype = ctypes.c_void_p
            self.lib.mc_committed_language.argtypes = [ctypes.c_char_p, ctypes.c_int]
            self.lib.mc_committed_language.restype = ctypes.c_int
            self.lib.mc_free.argtypes = [ctypes.c_void_p]
            self.lib.mc_free.restype = None
            self.lib.mc_prefer_first_tone.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_int, ctypes.c_int]
            self.lib.mc_prefer_first_tone.restype = ctypes.c_int
            self.handle = self.lib.mc_create(os.fsencode(dictionaries) if os.name != 'nt' else dictionaries.encode('utf-8'),
                                             str(probe).encode('utf-8'), layout == 'hsu')
            if not self.handle:
                raise RuntimeError('Cannot initialize libchewing dictionaries/probe')
        except Exception:
            if self._dll_directory:
                self._dll_directory.close()
            raise

    def decode(self, keys, prior=0, boundary=False):
        encoded = keys.encode('ascii')
        if len(encoded) > 128 or any(c < 32 or c > 126 for c in encoded):
            raise RuntimeError('Decoder requires at most 128 printable ASCII keys')
        ptr = self.lib.mc_decode(self.handle, encoded, prior, boundary)
        if not ptr:
            raise RuntimeError('Decoder rejected input')
        try:
            return json.loads(ctypes.string_at(ptr).decode('utf-8'))
        finally:
            self.lib.mc_free(ptr)

    def candidates(self, keys, prior, boundary, cursor):
        encoded = keys.encode('ascii')
        if len(encoded) > 128 or any(c < 32 or c > 126 for c in encoded):
            raise RuntimeError('Decoder requires at most 128 printable ASCII keys')
        ptr = self.lib.mc_candidates(self.handle, encoded, prior, boundary, cursor)
        if not ptr:
            raise RuntimeError('Decoder rejected candidate request')
        try:
            return json.loads(ctypes.string_at(ptr).decode('utf-8'))
        finally:
            self.lib.mc_free(ptr)

    def complete_first_tone(self, keys, prior=0, boundary=False):
        ptr = self.lib.mc_complete_first_tone(self.handle, keys.encode('ascii'), prior, boundary)
        if not ptr:
            raise RuntimeError('Decoder rejected first-tone completion')
        try:
            return json.loads(ctypes.string_at(ptr).decode('utf-8'))
        finally:
            self.lib.mc_free(ptr)

    def refine_chinese(self, segments):
        count = len(segments)
        keys = (ctypes.c_char_p * count)(*(part['keys'].encode('ascii') for part in segments))
        texts = (ctypes.c_char_p * count)(*(part['text'].encode('utf-8') for part in segments))
        languages = (ctypes.c_int * count)(*(part['language'] for part in segments))
        ptr = self.lib.mc_refine_chinese(self.handle, keys, texts, languages, count)
        if not ptr:
            raise RuntimeError('Decoder rejected Chinese refinement')
        try:
            return json.loads(ctypes.string_at(ptr).decode('utf-8'))[0]
        finally:
            self.lib.mc_free(ptr)

    def observe_commit(self, text):
        if self.lib.mc_context_observe(self.handle, text.encode('utf-8')) != 0:
            raise RuntimeError('Cannot update mixed sentence context')

    def reset_context(self):
        self.lib.mc_context_reset(self.handle)

    def committed_language(self, text, previous=0):
        return self.lib.mc_committed_language(text.encode('utf-8'), previous)

    def first_tone(self, keys, prior=0, boundary=False):
        return bool(self.lib.mc_prefer_first_tone(self.handle, keys.encode('ascii'), prior, boundary))

    def close(self):
        if getattr(self, 'handle', None):
            self.lib.mc_destroy(self.handle)
            self.handle = None
        if self._dll_directory:
            self._dll_directory.close()
            self._dll_directory = None
