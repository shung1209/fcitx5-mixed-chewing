#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Summarize the measured 95% gaps; do not infer a theoretical model ceiling."""
import argparse
import hashlib
import json
from pathlib import Path

parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('report',type=Path)
args=parser.parse_args()
r=json.loads((args.report/'summary.json').read_text())
native=json.loads((args.report/'native-control/native-control.json').read_text())
lines=['# 能否同時達到 95%？','','目前結果：**尚未達到，不能宣稱已經具備 95% 全文自動首選能力。**',
       '三篇各 5,000 個非空白字元，每鍵位三次，18 次輸出均穩定；以下合計只計 15,000 個獨特參考字元，不把重跑當成更多樣本。','',
       '| 鍵位 | 全文字元準確率 | 英文保留 | 英數詞保留 | 數字格式保留 |',
       '| --- | --- | --- | --- | --- |']
analysis={}
for layout,label in [('hsu','許氏'),('standard','標準注音')]:
    a=r['aggregate'][layout]; groups=a['literal_groups']
    cells=[f"{groups[k]['worst_full_matches']}/{groups[k]['total']}（{groups[k]['worst_full_matches']/groups[k]['total']:.2%}）" for k in ('english','alphanumeric','numeric')]
    lines.append('| '+label+f" | {a['worst_aggregate_character_accuracy']:.2%} | "+' | '.join(cells)+' |')
    error_budget=int(a['unique_reference_characters']*.05)
    analysis[layout]={'current_edits':a['worst_total_edits'],'target_maximum_edits':error_budget,
        'required_edit_reduction':max(0,a['worst_total_edits']-error_budget),
        'required_fraction_of_current_errors_removed':max(0,a['worst_total_edits']-error_budget)/a['worst_total_edits'] if a['worst_total_edits'] else 0}
lines+=['','合計通過不代表每篇通過：例如許氏旅行語料的英數詞為 31/33（93.94%），仍未達門檻。各篇詳細表在 [summary.md](summary.md)。','',
        '全文 95% 的錯誤預算：','']
for layout,label in [('hsu','許氏'),('standard','標準注音')]:
    a=analysis[layout]
    lines.append(f"- {label}：目前 {a['current_edits']} 次編輯差異，目標最多 {a['target_maximum_edits']} 次；需再減少 {a['required_edit_reduction']} 次，約是目前錯誤的 {a['required_fraction_of_current_errors_removed']:.1%}。")
lines+=['','## 原生中文控制','','關閉混輸，使用相同漢字注音，在原英文／數字／標點位置完成中文組字。兩配置的中文輸出逐位元組相同；每組只跑一次作診斷，不列入三次穩定性結論。','',
        '| 語料 | 原生中文字元準確率 | 原生中文編輯距離 | 整篇95%的編輯預算 |',
        '| --- | --- | --- | --- |']
for corpus in r['corpora']['corpora']:
    row=next(n for n in native['results'] if n['stem']==corpus['stem'] and n['layout']=='hsu')
    m=row['character_metrics']
    left=(args.report/'native-control'/(corpus['stem']+'-hsu-native.txt')).read_bytes()
    right=(args.report/'native-control'/(corpus['stem']+'-standard-native.txt')).read_bytes()
    assert left==right
    lines.append('| '+corpus['title']+f" | {m['nonwhitespace_character_accuracy']:.2%} | {m['nonwhitespace_edit_distance']} | 250 |")
lines+=['',
 '原生控制已有 258～279 次中文編輯差異，接近並略高於整篇 250 次的預算。因此只修英文／數字，未必足以讓全文達標；也需要中文詞組判斷或確認轉寫。這些數字的分母與上下文不同，不能直接相加、相減當成精確錯誤歸因，更不能視為引擎的理論上限。',
 '', '## 可行方向與順序', '',
 '1. **先校對評估基準。** 固定語料與讀音，逐句檢查多音字。只有「意思」已明確正規化，其餘仍需人工審核；同音或語彙變體在目前字元標準下照樣算錯，不能事後放寬定義來湊 95%。',
 '2. **標準注音先修路徑分流。** 原生中文控制與許氏相同，混輸全文卻約 59%，顯示問題不能只歸因於鍵位或中文字庫。應逐鍵追蹤注音／標點／數字的狀態與語段邊界，避免中文退回原始字母或被數字吞入。',
 '3. **許氏先修英文邊界，再改善中文首選。** 數字已達 125/125，下一步應集中在完整英文詞、英數尾端與中文前後交接；中文詞組上下文、候選重排與使用者明確改選也需另行評估，不能只提高所有英文權重。',
 '4. **最後以未參與修正的留出語料驗收。** 這三篇日後可成為回歸測試，但不能再當作未見測試。每篇、每配置都要通過，不只看合計；同時檢查多餘輸出，保留原文／反轉出口。',
 '', '結論：**許氏的 95% 是值得追求的下一階段目標，但目前尚未證實；標準注音需要較大幅度的混輸路徑修正。** 本次量測無法保證未來一定達標，也無法推算任意真實文章的準確率。',
 '', '## 限制', '',
 '- 三篇是不同主題的原創敘事加結構化案例，不是自然文本的隨機抽樣；重跑只測穩定性。',
 '- 全文按自動首選評估，沒有人工選字；不是使用者改選後的最終品質。',
 '- 額外英數輸出也已記錄 precision/F1，並由全文編輯距離處罰。',
 '- 生成讀音未全部人工校對；日誌有原生字典保存警告，未驗證中文詞庫持久化；未操作真實 Firefox／Wayland 視窗。',
 '- 本輪沒有修改輸入引擎或詞庫。']
(args.report/'analysis-95.md').write_text('\n'.join(lines)+'\n')
(args.report/'analysis-95.json').write_text(json.dumps({'gap':analysis,'native_control':native},ensure_ascii=False,indent=2)+'\n')
print(json.dumps(analysis,ensure_ascii=False))
