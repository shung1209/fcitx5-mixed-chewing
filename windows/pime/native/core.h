// SPDX-License-Identifier: LGPL-2.1-or-later
// Generated with AI assistance from Codex.
#pragma once
#ifdef _WIN32
#define MC_API __declspec(dllexport)
#else
#define MC_API __attribute__((visibility("default")))
#endif
#ifdef __cplusplus
extern "C" {
#endif
// ABI 1: UTF-8 input/output, cdecl, one non-concurrent handle per service.
MC_API int mc_abi_version(void);
// layout: 0 Standard, 1 Hsu. dict_dir must contain libchewing dictionaries.
// probe_file must be a unique writable user database, never the user's native
// DB.
MC_API void *mc_create(const char *dict_dir, const char *probe_file,
                       int layout);
MC_API void mc_destroy(void *handle);
// Additive ABI 1 context API: actual committed UTF-8 only; no surrounding text.
MC_API int mc_context_observe(void *handle, const char *text);
MC_API void mc_context_reset(void *handle);
// prior: 0 neutral, 1 English, 2 Chinese; boundary: explicit word boundary.
// Returns owned UTF-8 JSON; mc_free must release it. NULL means failure.
MC_API char *mc_decode(void *handle, const char *keys, int prior, int boundary);
MC_API int mc_prefer_first_tone(void *handle, const char *keys, int prior,
                                int boundary);
// Apply a physical first-tone space to the composition. An empty JSON
// array means it should remain an ordinary English word separator.
MC_API char *mc_complete_first_tone(void *handle, const char *keys, int prior,
                                    int boundary);
// Refine only contiguous Chinese runs using libchewing. Segment boundaries
// and non-Chinese text are preserved. Text arrays are UTF-8; keys are ASCII.
MC_API char *mc_refine_chinese(void *handle, const char *const *keys,
                                const char *const *texts, const int *languages,
                                int count);
// Classify UTF-8 committed output; returns 0 neutral, 1 English, 2 Chinese.
// Non-letter output keeps the previous language. Newlines clear it.
MC_API int mc_committed_language(const char *text, int previous);
// Expand the Chinese syllable at the raw-key cursor only when opening
// selection.
MC_API char *mc_candidates(void *handle, const char *keys, int prior,
                           int boundary, int cursor);
MC_API void mc_free(char *result);
#ifdef __cplusplus
}
#endif
