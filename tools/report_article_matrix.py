#!/usr/bin/env python3
"""Summarize the six article audits, with Han-only native controls."""
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import zipfile
from audit_metrics import character_metrics

ROOT = Path(__file__).resolve().parents[1]
CORPUS = ROOT/'test/corpora/article-matrix-1000-5000'
OUT = ROOT.parent/'article-matrix-verification'
RESULTS = ROOT/'../../work/article-matrix-results'
metadata = json.loads((CORPUS/'metadata.json').read_text())
rows = []
han = lambda text: ''.join(re.findall('[\u3400-\u9fff]', text))
names = {'chinese':'純中文', 'english':'純英文', 'mixed':'晶晶體'}
lines = ['# v0.2.23 六篇長度／語言驗證', '',
         '每類 1,000 與 5,000 非空白 Unicode 字元，包含標點；英文以字元計，並非 1,000／5,000 個單字。兩種鍵盤各跑一次，實驗模式開、無 Tab／人工選字／強制原文；另跑四次純中文原生控制，共 16 次。每次獨立程序、偏好學習關閉。', '',
         '| 文章 | 許氏全文 | 標準全文 |', '|---|---:|---:|']
for article in metadata['articles']:
    stem = article['stem']
    source = (CORPUS/f'{stem}.txt').read_text()
    assert hashlib.sha256(source.encode()).hexdigest() == article['sha256']
    report = json.loads((OUT/stem/'report.json').read_text())
    display = {}
    for layout in ('hsu','standard'):
        row = report['layouts'][layout]
        actual = (OUT/stem/f'{layout}-actual.txt').read_text()
        log = RESULTS/stem/'mixed'/f'{layout}-run.log'
        shutil.copy2(log, OUT/stem/log.name)
        result = dict(stem=stem, kind=article['kind'], layout=layout,
                      character_metrics=row['character_metrics'],
                      literal_groups=row['literal_groups'], final_pending=row['final_pending'],
                      exact_ignoring_whitespace=row['exact_ignoring_whitespace'],
                      full_exact=row['full_exact'], extra_actual_literal_tokens=row['extra_actual_literal_tokens'],
                      unexpected_han_characters=len(han(actual)) if article['kind']=='english' else None)
        if article['kind']=='chinese':
            native = (RESULTS/stem/'native'/f'{layout}-full.txt').read_text()
            native_dir = OUT/stem/'native-control'
            native_dir.mkdir(exist_ok=True)
            (native_dir/f'{layout}-actual.txt').write_text(native)
            shutil.copy2(RESULTS/stem/'native'/f'{layout}-run.log',native_dir/f'{layout}-run.log')
            result['native_han_metrics'] = character_metrics(han(source),han(native))
            result['mixed_han_metrics'] = character_metrics(han(source),han(actual))
            result['unexpected_latin_tokens'] = re.findall('[A-Za-z]+',actual)
        total=row['character_metrics']['reference_nonwhitespace_characters']
        budget=total//10
        result['meets_90_full'] = row['character_metrics']['nonwhitespace_edit_distance']<=budget
        result['meets_90_literal_recall'] = all(
            g['full_in_order_exact']*10 >= g['total']*9 for g in row['literal_groups'].values())
        rows.append(result)
        display[layout]=f"{row['character_metrics']['nonwhitespace_character_accuracy']:.2%}"
    lines.append(f"| {names[article['kind']]} {article['nonwhitespace_characters']:,} | {display['hsu']} | {display['standard']} |")
lines += ['', '## 英文、英數與數字保留', '',
          '| 文章／鍵盤 | 英文 | 英數 | 數字 | 多餘詞條 |', '|---|---:|---:|---:|---:|']
for r in rows:
    if r['kind']=='chinese': continue
    cells=[]
    for group in ('english','alphanumeric','numeric'):
        g=r['literal_groups'][group]
        cells.append(f"{g['full_in_order_exact']}/{g['total']}" if g['total'] else '—')
    lines.append('| '+ ' | '.join([r['stem']+'/'+r['layout'], *cells, str(r['extra_actual_literal_tokens'])])+' |')
lines += ['', '## 純中文的原生對照', '',
          '原生控制只送入相同中文音節，略過標點，因此下表僅比較漢字；不能與上方包含標點的全文正確率直接相減。', '',
          '| 文章／鍵盤 | 混輸漢字 | 原生漢字 | 誤入英文詞條 |', '|---|---:|---:|---:|']
for r in rows:
    if r['kind']!='chinese': continue
    lines.append(f"| {r['stem']}/{r['layout']} | {r['mixed_han_metrics']['nonwhitespace_character_accuracy']:.2%} | {r['native_han_metrics']['nonwhitespace_character_accuracy']:.2%} | {len(r['unexpected_latin_tokens'])} |")
lines += ['', '## 範圍與限制', '',
          '全文採去空白 Unicode Levenshtein 編輯距離，保留大小寫與標點差異。詞條採全文依序完整保留數量，precision／F1 與逐字差異另在各篇 report.json、diff.html；沒有該類詞條時表格使用 —，不視為測過。', '',
          '六篇是既有原創敘事／公版英文故事的完整句子選集，長短篇可能重疊。此為固定回歸集，單輪不是重複穩定性或自然輸入分布的證明。中文讀音由 pypinyin 產生，沿用意思的顯式讀音修正；其他多音字未全部人工審核。所有音節均通過原生有效性檢查。', '',
          '測試使用 Fcitx TestFrontend，未操作 Firefox／Wayland 真實介面，也未模擬回頭選字。詞庫持久化警告保留在日誌中。各篇 report.json 的 95% 欄位沿用舊格式；本總表另計算目前 90% 門檻。']
summary=dict(metadata=metadata, rows=rows,
             module_sha256=hashlib.sha256((ROOT/'../../work/daily-build/src/libmixedchewing.so').read_bytes()).hexdigest(),
             engine_commit=subprocess.check_output(['git','rev-parse','HEAD'],cwd=ROOT,text=True).strip(),
             engine_sources_dirty=bool(subprocess.check_output(['git','status','--porcelain'],cwd=ROOT)),
             process_runs=16, repeats_per_case=1)
(OUT/'summary.json').write_text(json.dumps(summary,ensure_ascii=False,indent=2)+'\n')
(OUT/'summary.md').write_text('\n'.join(lines)+'\n')
shutil.copytree(CORPUS,OUT/'sources',dirs_exist_ok=True)
with zipfile.ZipFile(ROOT.parent/'article-matrix-verification.zip','w',zipfile.ZIP_DEFLATED) as z:
    for p in sorted(OUT.rglob('*')):
        if p.is_file(): z.write(p,p.relative_to(OUT.parent))
print('\n'.join(lines[:14]))
