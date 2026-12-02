# SPDX-License-Identifier: LGPL-2.1-or-later
"""Exact Unicode edit metrics. Repeated runs are stability checks, not new samples."""
import math


def edit_distance(reference, actual):
    """Myers bit-vector Levenshtein distance; one bit per Unicode codepoint."""
    if len(reference) > len(actual):
        reference, actual = actual, reference
    width = len(reference)
    if not width:
        return len(actual)
    masks = {}
    for i, char in enumerate(reference):
        masks[char] = masks.get(char, 0) | (1 << i)
    valid = (1 << width) - 1
    highest = 1 << (width - 1)
    positive, negative, distance = valid, 0, width
    for char in actual:
        equal = masks.get(char, 0)
        horizontal = (((equal & positive) + positive) ^ positive) | equal | negative
        plus = negative | ~(horizontal | positive)
        minus = positive & horizontal
        distance += bool(plus & highest) - bool(minus & highest)
        plus = (plus << 1) | 1
        minus <<= 1
        positive = (minus | ~(horizontal | plus)) & valid
        negative = (horizontal & plus) & valid
    return distance


def character_metrics(reference, actual):
    expected = ''.join(c for c in reference if not c.isspace())
    observed = ''.join(c for c in actual if not c.isspace())
    distance = edit_distance(expected, observed)
    denominator = len(expected)
    cer = distance / denominator if denominator else float(bool(observed))
    return {
        'reference_nonwhitespace_characters': denominator,
        'actual_nonwhitespace_characters': len(observed),
        'nonwhitespace_edit_distance': distance,
        'nonwhitespace_cer': cer,
        'nonwhitespace_character_accuracy': max(0.0, 1.0 - cer),
        'meets_95_percent': distance <= denominator * .05,
        'maximum_edits_for_95_percent': math.floor(denominator * .05),
        'edits_above_95_percent_budget': max(0, distance - math.floor(denominator * .05)),
        'raw_edit_distance_including_whitespace': edit_distance(reference, actual),
        'definition': 'max(0, 1 - Unicode Levenshtein distance / reference length), excluding whitespace; case and punctuation preserved. No transliteration or spelling normalization.',
    }
