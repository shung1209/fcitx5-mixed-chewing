#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Report a mixed numeric article audit without treating commits as correctness."""
import argparse
import difflib
import hashlib
import json
from pathlib import Path
import re
from audit_metrics import character_metrics

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('corpus', type=Path)
parser.add_argument('results', type=Path)
parser.add_argument('output', type=Path)
parser.add_argument('--stem', default='day-with-numbers')
args = parser.parse_args()
args.output.mkdir(parents=True, exist_ok=True)
source = (args.corpus / (args.stem + '.txt')).read_text()
rows = [line.split('\t') for line in (args.corpus / (args.stem + '-keystrokes.tsv')).read_text().splitlines()]
assert ''.join(bytes.fromhex(row[3]).decode() for row in rows) == source
literals = [bytes.fromhex(row[3]).decode() for row in rows if row[0] in ('L', 'D')]
pattern = r"[A-Za-z][A-Za-z0-9]*(?:[._'/-][A-Za-z0-9]+)*|[0-9]+[A-Za-z][A-Za-z0-9]*(?:[._'/-][A-Za-z0-9]+)*|[+-]?\d+(?:[.,:/-]\d+)*(?:%)?"
assert re.findall(pattern, source) == literals

def category(text):
    if any(c.isalpha() for c in text):
        return 'alphanumeric' if any(c.isdigit() for c in text) else 'english'
    return 'numeric'

def alignment(expected, actual):
    matcher = difflib.SequenceMatcher(None, expected, actual, autojunk=False)
    kept = {i for a, _, size in matcher.get_matching_blocks() for i in range(a, a + size)}
    changes = [{'operation': tag, 'expected': expected[a:b], 'actual': actual[c:d]}
               for tag, a, b, c, d in matcher.get_opcodes() if tag != 'equal']
    return kept, changes

report = {
    'version': re.search(r'project\([^\n]*VERSION\s+([0-9.]+)', (Path(__file__).resolve().parents[1] / 'CMakeLists.txt').read_text()).group(1),
    'source_sha256': hashlib.sha256(source.encode()).hexdigest(),
    'source_characters': len(source),
    'nonwhitespace_characters': sum(not c.isspace() for c in source),
    'han_characters': len(re.findall(r'[\u3400-\u9fff]', source)),
    'ascii_letters': len(re.findall('[A-Za-z]', source)),
    'digit_characters': len(re.findall('[0-9]', source)),
    'literal_occurrences': len(literals),
    'method': 'Fresh per-layout Fcitx TestFrontend process, experimental decoder on, preference learning off; no Tab, candidate correction, per-article dictionary additions, or forced raw exits. Unicode punctuation and ASCII literal keystrokes. Paragraph Return flushes composition before newline.',
    'limitations': ['Generated pypinyin 0.55.0 contextual readings, not manually reviewed for all polyphones.',
                   'Valid native syllables do not guarantee intended readings or Chinese glyphs.',
                   'Unaccepted printable keys are treated as client-forwarded text; no browser or Wayland UI was driven.',
                   'In-order alignment counts are not whole-article accuracy or a guarantee of generalization.'],
    'phonetic_fixture': json.loads((args.corpus / (args.stem + '-phonetic-validity.json')).read_text()),
    'layouts': {},
}
lines = [f"v{report['version']} 中英數文章驗證（{report['nonwhitespace_characters']} 個非空白字元）",
         f"原文：{report['nonwhitespace_characters']} 個非空白字元；共 {len(source)} 字元，{report['han_characters']} 漢字、{report['ascii_letters']} 英文字母、{report['digit_characters']} 數字字元。",
         '兩種鍵位獨立乾淨詞庫，不按 Tab、不人工選字、不補詞、不以 Ctrl+Enter 強制通過。',
         '比對保留大小寫與數字格式；標點為 Unicode 按鍵，未人工驗證瀏覽器。', '']
for layout in ('standard', 'hsu'):
    actual = (args.results / (layout + '-full.txt')).read_text()
    actual_literals = re.findall(pattern, actual)
    kept, changes = alignment(literals, actual_literals)
    isolated = []
    for line in (args.results / (layout + '-english.tsv')).read_text().splitlines():
        word, delivered, pending = [bytes.fromhex(s).decode() for s in line.split('\t')]
        isolated.append({'input': word, 'delivered': delivered, 'pending': pending,
                         'exact': delivered == word + ' ', 'category': category(word)})
    assert [row['input'] for row in isolated] == literals
    groups = {}
    for name in ('english', 'alphanumeric', 'numeric'):
        indexes = [i for i, word in enumerate(literals) if category(word) == name]
        matched = sum(i in kept for i in indexes)
        actual_count = sum(category(word) == name for word in actual_literals)
        recall = matched / len(indexes) if indexes else 1.0
        precision = matched / actual_count if actual_count else float(not indexes)
        groups[name] = {'total': len(indexes), 'full_in_order_exact': matched,
                        'isolated_exact': sum(isolated[i]['exact'] for i in indexes),
                        'actual_literal_tokens': actual_count,
                        'recall': recall, 'precision': precision,
                        'f1': 2 * recall * precision / (recall + precision) if recall + precision else 0.0,
                        'meets_95_percent_recall': matched * 100 >= len(indexes) * 95}
    source_han = re.findall(r'[\u3400-\u9fff]', source)
    actual_han = re.findall(r'[\u3400-\u9fff]', actual)
    han_kept, _ = alignment(source_han, actual_han)
    char_matcher = difflib.SequenceMatcher(None, source, actual, autojunk=False)
    differences = [{'operation': tag, 'source_start': a, 'source_end': b,
                    'expected': source[a:b], 'actual': actual[c:d]}
                   for tag, a, b, c, d in char_matcher.get_opcodes() if tag != 'equal']
    characters = character_metrics(source, actual)
    row = {'character_metrics': characters,
           'meets_both_95_percent_targets': characters['meets_95_percent'] and all(g['meets_95_percent_recall'] for g in groups.values()),
           'full_exact': actual == source,
           'exact_ignoring_whitespace': ''.join(source.split()) == ''.join(actual.split()),
           'delivered_characters': len(actual), 'literal_groups': groups,
           'full_in_order_exact_literals': len(kept),
           'extra_actual_literal_tokens': len(actual_literals) - len(kept),
           'isolated_exact_literals': sum(row['exact'] for row in isolated),
           'isolated_failures': [row for row in isolated if not row['exact']],
           'full_unmatched_expected_literals': [word for i, word in enumerate(literals) if i not in kept],
           'literal_alignment_changes': changes,
           'han_in_order_matches': len(han_kept), 'actual_han_characters': len(actual_han),
           'character_differences': differences,
           'final_pending': (args.results / (layout + '-pending.txt')).read_text()}
    report['layouts'][layout] = row
    (args.output / (layout + '-actual.txt')).write_text(actual)
    (args.output / (layout + '-isolated-cases.json')).write_text(json.dumps(isolated, ensure_ascii=False, indent=2) + '\n')
    (args.output / (layout + '-diff.html')).write_text(difflib.HtmlDiff(wrapcolumn=70).make_file(
        source.splitlines(), actual.splitlines(), fromdesc='原文', todesc=layout + ' 自動首選', charset='utf-8'))
    (args.output / (layout + '-differences.json')).write_text(json.dumps(differences, ensure_ascii=False, indent=2) + '\n')
    lines += [layout, f"  非空白字元準確率：{characters['nonwhitespace_character_accuracy']:.2%}；編輯距離 {characters['nonwhitespace_edit_distance']}，95% 預算 {characters['maximum_edits_for_95_percent']}", f"  全文完全一致：{'是' if row['full_exact'] else '否'}；忽略空白後一致：{'是' if row['exact_ignoring_whitespace'] else '否'}"]
    for name, label in [('english', '英文'), ('alphanumeric', '英數詞'), ('numeric', '數字格式')]:
        group = groups[name]
        lines.append(f"  {label}：全文依序保留 {group['full_in_order_exact']}/{group['total']}；獨立輸入原文＋空格 {group['isolated_exact']}/{group['total']}")
    lines += [f"  額外英數詞段：{row['extra_actual_literal_tokens']}；最後暫存：{row['final_pending']!r}",
              '  全文未保留的英數項目：' + json.dumps(row['full_unmatched_expected_literals'], ensure_ascii=False), '']
lines += ['全文差異、完整輸出與獨立失敗均保留；不能把英文／數字相符視為中文正確。',
          '中文差異包含選詞與可能的註音轉寫歧義，未逐字人工歸因。']
(args.output / 'source.txt').write_text(source)
(args.output / 'report.json').write_text(json.dumps(report, ensure_ascii=False, indent=2) + '\n')
(args.output / 'report.txt').write_text('\n'.join(lines) + '\n')
print('\n'.join(lines))
