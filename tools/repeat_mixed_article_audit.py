#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Repeat frozen-corpus audits and report accuracy separately from stability."""
import argparse
import concurrent.futures
import hashlib
import json
import math
from pathlib import Path
import shutil
import subprocess
import sys
import time
from audit_metrics import character_metrics

ROOT = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('binary', type=Path)
parser.add_argument('corpus', type=Path)
parser.add_argument('results', type=Path)
parser.add_argument('output', type=Path)
parser.add_argument('--repeats', type=int, default=3)
parser.add_argument('--workers', type=int, default=3)
parser.add_argument('--timeout', type=int, default=180)
args = parser.parse_args()
if args.repeats < 1 or args.workers < 1:
    parser.error('Positive repeat and worker counts are required')
args.binary = args.binary.resolve()
args.corpus = args.corpus.resolve()
args.results = args.results.resolve()
args.output = args.output.resolve()
args.output.mkdir(parents=True, exist_ok=True)
metadata = json.loads((args.corpus / 'metadata.json').read_text())
corpora = metadata['corpora']
for corpus in corpora:
    source = (args.corpus / (corpus['stem'] + '.txt')).read_bytes()
    assert hashlib.sha256(source).hexdigest() == corpus['sha256']
    assert sum(not c.isspace() for c in source.decode()) == 5000


def execute(stem, run, layout):
    output = args.results / stem / f'run-{run}'
    output.mkdir(parents=True, exist_ok=True)
    log = output / (layout + '-run.log')
    start = time.monotonic()
    with log.open('w') as handle:
        completed = subprocess.run([str(args.binary), str(args.corpus), str(output), layout, stem],
            stdout=handle, stderr=subprocess.STDOUT, timeout=args.timeout)
    if completed.returncode:
        raise RuntimeError(f'{stem}/{run}/{layout}: exit {completed.returncode}; see {log}')
    return {'stem': stem, 'run': run, 'layout': layout, 'seconds': time.monotonic()-start}

jobs = [(c['stem'], run, layout) for c in corpora for run in range(1, args.repeats + 1)
        for layout in ('standard', 'hsu')]
timings = []
with concurrent.futures.ThreadPoolExecutor(max_workers=args.workers) as pool:
    futures = [pool.submit(execute, *job) for job in jobs]
    for future in concurrent.futures.as_completed(futures):
        timings.append(future.result())
        print(json.dumps({'completed': len(timings), 'total': len(jobs), **timings[-1]}, ensure_ascii=False), flush=True)

runs = []
for corpus in corpora:
    stem = corpus['stem']
    for run in range(1, args.repeats + 1):
        results = args.results / stem / f'run-{run}'
        output = args.output / stem / f'run-{run}'
        subprocess.run([sys.executable, str(ROOT/'tools/report_numeric_article.py'), str(args.corpus),
            str(results), str(output), '--stem', stem], check=True, capture_output=True, text=True)
        report = json.loads((output/'report.json').read_text())
        for layout in ('standard', 'hsu'):
            row = report['layouts'][layout]
            actual = (results/(layout+'-full.txt')).read_bytes()
            isolated = (results/(layout+'-english.tsv')).read_bytes()
            pending = (results/(layout+'-pending.txt')).read_bytes()
            log_text = (results/(layout+'-run.log')).read_text()
            row['han_only_character_metrics'] = character_metrics(
                ''.join(c for c in (args.corpus/(stem+'.txt')).read_text() if '\u3400' <= c <= '\u9fff'),
                ''.join(c for c in actual.decode() if '\u3400' <= c <= '\u9fff'))
            item = {'stem': stem, 'run': run, 'layout': layout, 'metrics': row,
                    'output_sha256': hashlib.sha256(actual).hexdigest(),
                    'isolated_sha256': hashlib.sha256(isolated).hexdigest(),
                    'pending_sha256': hashlib.sha256(pending).hexdigest(),
                    'dictionary_persistence_warnings': log_text.count('Failed to flush dictionary') + log_text.count('flushing dictionary failed')}
            runs.append(item)
            shutil.copyfile(results/(layout+'-run.log'), output/(layout+'-run.log'))
        (output/'report.json').write_text(json.dumps(report, ensure_ascii=False, indent=2)+'\n')

summaries = []
for corpus in corpora:
    for layout in ('hsu', 'standard'):
        subset = [r for r in runs if r['stem'] == corpus['stem'] and r['layout'] == layout]
        stable = all(len({r[field] for r in subset}) == 1 for field in ('output_sha256','isolated_sha256','pending_sha256')) if args.repeats >= 2 else None
        groups = {}
        for name in ('english','alphanumeric','numeric'):
            rows = [r['metrics']['literal_groups'][name] for r in subset]
            total = rows[0]['total']
            matched = min(r['full_in_order_exact'] for r in rows)
            groups[name] = {'total': total, 'worst_full_matches': matched,
                'best_full_matches': max(r['full_in_order_exact'] for r in rows),
                'worst_recall': matched/total if total else 1,
                'worst_precision': min(r['precision'] for r in rows),
                'worst_f1': min(r['f1'] for r in rows),
                'minimum_additional_matches_for_95': max(0, math.ceil(total*.95)-matched),
                'meets_95_percent': matched*100 >= total*95}
        edits = max(r['metrics']['character_metrics']['nonwhitespace_edit_distance'] for r in subset)
        summaries.append({'stem': corpus['stem'], 'title': corpus['title'], 'layout': layout,
            'runs': args.repeats, 'byte_identical_across_runs': stable,
            'groups': groups, 'worst_edit_distance': edits, 'maximum_edits_for_95': 250,
            'worst_character_accuracy': min(r['metrics']['character_metrics']['nonwhitespace_character_accuracy'] for r in subset),
            'best_character_accuracy': max(r['metrics']['character_metrics']['nonwhitespace_character_accuracy'] for r in subset),
            'minimum_edit_reduction_for_95': max(0,edits-250),
            'worst_han_only_accuracy': min(r['metrics']['han_only_character_metrics']['nonwhitespace_character_accuracy'] for r in subset),
            'both_targets_met_every_run': all(r['metrics']['meets_both_95_percent_targets'] for r in subset),
            'dictionary_persistence_warnings': max(r['dictionary_persistence_warnings'] for r in subset)})

total_reference = sum(c['nonwhitespace_characters'] for c in corpora)
aggregate = {}
for layout in ('hsu','standard'):
    selected = [r for r in summaries if r['layout']==layout]
    aggregate[layout] = {'unique_reference_characters': total_reference,
        'worst_total_edits': sum(r['worst_edit_distance'] for r in selected),
        'worst_aggregate_character_accuracy': max(0,1-sum(r['worst_edit_distance'] for r in selected)/total_reference),
        'all_articles_meet_both_targets': all(r['both_targets_met_every_run'] for r in selected),
        'all_outputs_stable': all(r['byte_identical_across_runs'] for r in selected) if args.repeats >= 2 else None,
        'literal_groups': {name:{'total':sum(r['groups'][name]['total'] for r in selected),
            'worst_full_matches':sum(r['groups'][name]['worst_full_matches'] for r in selected)}
            for name in ('english','alphanumeric','numeric')}}

module = args.binary.parent.parent / 'src/libmixedchewing.so'
result = {'version': json.loads((args.output/corpora[0]['stem']/'run-1/report.json').read_text())['version'],
    'engine_commit': subprocess.check_output(['git','rev-parse','HEAD'],cwd=ROOT,text=True).strip(),
    'engine_sources_dirty': subprocess.run(['git','diff','--quiet','--','src','data','CMakeLists.txt'],cwd=ROOT).returncode != 0,
    'module_sha256': hashlib.sha256(module.read_bytes()).hexdigest(), 'corpora':metadata,
    'repeats':args.repeats,'process_runs':len(jobs), 'summary':summaries,'aggregate':aggregate,'run_results':runs,
    'threshold_policy': 'Each article/layout must have >=95% recall in every literal category and >=95% full non-whitespace character accuracy in every repeat; case/punctuation exact. Precision/F1 are separately reported to expose extra output.',
    'sampling_caveat':'Three fixed synthetic narrative/scenario corpora. Repeats measure stability, not independent samples; repeated runs are never multiplied into accuracy denominators. Not a generalization guarantee.',
    'reading_caveat':'pypinyin 0.55.0, explicit 意思 reading override to ㄧˋ ㄙ; other polyphones not exhaustively manually reviewed. All native syllables checked.',
    'timings':timings}
(args.output/'summary.json').write_text(json.dumps(result,ensure_ascii=False,indent=2)+'\n')
lines=['# 三篇五千字重複驗證與 95% 目標','',f'每篇 5,000 個非空白字元，{len(corpora)}篇共 {total_reference}；每篇兩種鍵位各跑{args.repeats}次，共 {len(jobs)} 次獨立程序。',
       '全文準確率以非空白 Unicode 字元 Levenshtein 距離計算，大小寫與標點不折疊；每篇最多容許 250 次編輯才達 95%。',
       f'以下取{args.repeats}次中最差值，重跑不增加樣本分母；只有一次時不判定重複穩定性。','','| 語料 | 鍵位 | 全文字元準確率 | 英文 | 英數詞 | 數字 | 三次一致 | 同時達95% |',
       '| --- | --- | --- | --- | --- | --- | --- | --- |']
for r in summaries:
    cells=[f"{r['groups'][name]['worst_full_matches']}/{r['groups'][name]['total']}" for name in ('english','alphanumeric','numeric')]
    lines.append('| '+r['title']+' | '+('許氏' if r['layout']=='hsu' else '標準')+f" | {r['worst_character_accuracy']:.2%} | "+' | '.join(cells)+' | '+('未測' if r['byte_identical_across_runs'] is None else '是' if r['byte_identical_across_runs'] else '否')+' | '+('是' if r['both_targets_met_every_run'] else '否')+' |')
lines+=['','完整字元錯誤預算：','']
for r in summaries:
    gaps={name:g['minimum_additional_matches_for_95'] for name,g in r['groups'].items()}
    lines.append(f"- {r['title']}／{r['layout']}：編輯距離 {r['worst_edit_distance']}，至少減少 {r['minimum_edit_reduction_for_95']} 次編輯才達 95%；英數項目缺口 {gaps}。")
lines+=['','本次不改引擎、不補詞庫、不人工選字，也不以 Ctrl+Enter 強制通過。各次使用乾淨測試資料與關閉的個人偏好學習。',
       '所有音節通過原生可組字檢查，但轉寫仍不等於完整讀音校對。這是自動首選的測試，不是人工改選後的最終輸入品質。',
       '穩定重現不代表正確；高原詞保留率也不代表沒有多餘字母，請同時看 precision/F1 及字元距離。',
       '日誌若有字典保存警告，本次不視為個人詞庫持久化測試；未驅動真實 Firefox／Wayland 視窗。',
       '這些語料日後若用來修正演算法，應視為回歸資料，再以新的留出語料確認泛化。']
(args.output/'summary.md').write_text('\n'.join(lines)+'\n')
sources=args.output/'sources';sources.mkdir(exist_ok=True)
for corpus in corpora:shutil.copyfile(args.corpus/(corpus['stem']+'.txt'),sources/(corpus['stem']+'.txt'))
shutil.copyfile(args.corpus/'metadata.json',sources/'metadata.json')
print(json.dumps({'summary':str(args.output/'summary.md'),'aggregate':aggregate},ensure_ascii=False),flush=True)
