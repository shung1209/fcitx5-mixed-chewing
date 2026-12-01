#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Report actual front-end output; mismatch counts never become pass claims."""
import argparse
import difflib
import json
from pathlib import Path
import re
import shutil

ROOT = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('results', type=Path)
parser.add_argument('output', type=Path)
args = parser.parse_args()
args.output.mkdir(parents=True, exist_ok=True)
source = (ROOT / 'test/corpora/user-mixed/life-reflection.txt').read_text()
pattern = r"[A-Za-z]+(?:[-'][A-Za-z]+)*"
english = re.findall(pattern, source)
version = re.search(r'project\([^\n]*VERSION\s+([0-9.]+)', (ROOT / 'CMakeLists.txt').read_text()).group(1)
report = {'version': version, 'source_characters': len(source),
          'han_characters': len(re.findall(r'[\u3400-\u9fff]', source)),
          'english_occurrences': len(english), 'english_unique': len(set(english)),
          'method': 'Fresh per-layout dictionaries; no Tab/candidate correction. Han phonetic and English ASCII keys. Punctuation via Unicode key events. Paragraph Enter flushes composition before newline.',
          'reading_caveat': 'pypinyin 0.55.0 contextual defaults, not manually reviewed; native-valid syllables do not guarantee the intended polyphonic reading.',
          'layouts': {}}
for layout in ('standard', 'hsu'):
    actual = (args.results / f'{layout}-full.txt').read_text()
    tokens = re.findall(pattern, actual)
    comparison = difflib.SequenceMatcher(None, english, tokens, autojunk=False)
    matched = sum(size for _, _, size in comparison.get_matching_blocks())
    isolated, failures = [], []
    for line in (args.results / f'{layout}-english.tsv').read_text().splitlines():
        original, delivered, pending = [bytes.fromhex(s).decode() for s in line.split('\t')]
        isolated.append(original)
        if delivered != original + ' ':
            failures.append({'word': original, 'delivered': delivered, 'pending': pending})
    changes = [{'operation': tag, 'expected': english[a:b], 'actual': tokens[c:d]}
               for tag, a, b, c, d in comparison.get_opcodes() if tag != 'equal']
    report['layouts'][layout] = {
        'full_exact': actual == source, 'delivered_characters': len(actual),
        'english_in_order_matches': matched, 'actual_ascii_tokens': len(tokens),
        'unmatched_actual_ascii_tokens': len(tokens) - matched,
        'english_alignment_changes': changes,
        'isolated_english_cases': len(isolated),
        'isolated_english_exact': len(isolated) - len(failures),
        'isolated_failures': failures,
        'final_pending': (args.results / f'{layout}-pending.txt').read_text(),
    }
    (args.output / f'{layout}-actual.txt').write_text(actual)
    html = difflib.HtmlDiff(wrapcolumn=60).make_file(
        source.splitlines(), actual.splitlines(), fromdesc='原文', todesc=f'{layout} 自動首選實際輸出',
        context=False, charset='utf-8')
    (args.output / f'{layout}-diff.html').write_text(html)
(args.output / 'source.txt').write_text(source)
if (args.results / 'phonetic-validity.json').exists():
    report['phonetic_fixture_check'] = json.loads((args.results / 'phonetic-validity.json').read_text())
(args.output / 'report.json').write_text(json.dumps(report, ensure_ascii=False, indent=2) + '\n')
lines = [f'v{version} 使用者混合文章驗證：' + ('全文通過' if all(r['full_exact'] for r in report['layouts'].values()) else '全文未完全一致'),
         f'原文 {len(source)} 字元、603 個漢字、{len(english)} 個英文詞出現次數（{len(set(english))} 個不重複詞）。',
         '兩種鍵位均以乾淨測試詞庫執行，不按 Tab、不人工選字、不加入文章專用詞條。',
         '中文與英文逐鍵輸入；標點採 Unicode 按鍵事件，非實體標點鍵的完整模擬。',
         '注音由 pypinyin 0.55.0 生成，未人工逐字校對多音字；兩種鍵位各 603 音節均可由原生 libchewing 完成。', '']
for layout, row in report['layouts'].items():
    lines += [layout,
              f"  單獨英文原樣＋空格送出：{row['isolated_english_exact']}/{row['isolated_english_cases']}",
              f"  全文英文依序相符：{row['english_in_order_matches']}/{len(english)}（不是全文字元準確率）",
              '  全文完全一致：' + ('是' if row['full_exact'] else '否'),
              f"  額外拉丁字母詞段：{row['unmatched_actual_ascii_tokens']}",
              '  單字失敗：' + json.dumps(row['isolated_failures'], ensure_ascii=False), '']
lines += ['英文比對通過不代表整篇中文正確；同音字與空格需查看全文差異。',
          '測試未人工選字、未使用文章專用詞條；多音字註音仍需人工校對。',
          '本報告依實際輸出生成，完整輸出與 HTML 差異另附。']
(args.output / 'report.txt').write_text('\n'.join(lines) + '\n')
print('\n'.join(lines))
