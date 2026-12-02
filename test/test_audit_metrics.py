#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
import random
import sys
import unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from audit_metrics import edit_distance, character_metrics


def independent_dp(a, b):
    row = list(range(len(b) + 1))
    for i, left in enumerate(a, 1):
        current = [i]
        for j, right in enumerate(b, 1):
            current.append(min(row[j] + 1, current[-1] + 1, row[j-1] + (left != right)))
        row = current
    return row[-1]


class MetricsTests(unittest.TestCase):
    def test_known_edits(self):
        for a, b, distance in [('', '', 0), ('', 'abc', 3), ('kitten', 'sitting', 3),
                               ('你好，world12', '你好，word12', 1), ('中文', '中 文', 1),
                               ('A1', 'a2', 2), ('abc', 'xabcx', 2)]:
            self.assertEqual(edit_distance(a, b), distance)
            self.assertEqual(edit_distance(b, a), distance)

    def test_independent_unicode_dp(self):
        randomizer = random.Random(20261202)
        alphabet = 'abcABC012你好，。🙂'
        for _ in range(600):
            a = ''.join(randomizer.choices(alphabet, k=randomizer.randrange(26)))
            b = ''.join(randomizer.choices(alphabet, k=randomizer.randrange(26)))
            self.assertEqual(edit_distance(a, b), independent_dp(a, b))

    def test_five_thousand_threshold(self):
        source = '甲' * 5000
        at_threshold = character_metrics(source, '甲' * 4750 + '乙' * 250)
        self.assertTrue(at_threshold['meets_95_percent'])
        self.assertEqual(at_threshold['nonwhitespace_character_accuracy'], .95)
        beyond = character_metrics(source, '甲' * 4749 + '乙' * 251)
        self.assertFalse(beyond['meets_95_percent'])
        self.assertEqual(beyond['edits_above_95_percent_budget'], 1)
        self.assertEqual(character_metrics('中 文\n', '中文')['nonwhitespace_character_accuracy'], 1)


if __name__ == '__main__':
    unittest.main()
