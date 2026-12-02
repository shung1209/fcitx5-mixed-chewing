#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Build three distinct, fixed-length synthetic narrative/scenario corpora."""
import hashlib
import itertools
import json
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
CORPUS = ROOT / 'test/corpora/mixed-triple-5000'
DRAFTS = json.loads((CORPUS / 'authoring.json').read_text())
TEMPLATES = {
 'grid-operations': [
  '在第{n}組{subject}演練裡，我們把{first}寫在設備說明後面，再接著輸入{second}與中文註記。這組案例的重點是{detail}。同事先看原始畫面，再核對匯出的文字，不因為兩邊看起來接近就省略逐項比對。若其中一個欄位被拆開，其他欄位仍應保留，不能讓一個錯誤影響整段紀錄，也不能把人工修正後的結果拿來當作自動通過。',
  '下一段紀錄討論{subject}，測試值分別是 {first} 與 {second}。我們希望{detail}，也想知道中文緊接欄位時，是否還能維持同樣結果。負責記錄的人只描述實際看到的狀況，沒有替系統挑選候選。這讓演練保留了一些不夠漂亮的輸出，卻也讓之後的分析有明確依據，能夠分辨哪些差異來自輸入判斷，哪些需要再查原始資料。',
  '值班桌上新增一張關於{subject}的卡片，上面列著{first}、{second}，旁邊寫了「{detail}」。我們先用一般速度輸入，確認沒有漏字後，再把相同案例交給另一位同事核對。這不是要證明每個人都會得到相同看法，而是確保大家討論的是同一份結果。若看見不同內容，就保留差異，不急著把它改成預期答案，也不先假設是使用者操作錯誤。',
  '下午補做的{subject}案例，使用 {first} 和 {second} 作為假資料，主要是為了{detail}。演練結束後，檔案會和當時的設定一起保留，方便重新執行。每個數值都有它所屬的欄位，每段文字也都有前後語境；我們不希望某個看似合理的自動修正，反而讓下一班無法理解原本要記錄的意思，因此所有輸出都照原樣保存，不在驗證過程中改寫。',
  '這一輪把焦點放在{subject}，畫面先出現{first}，稍後才出現{second}。我們提醒彼此要{detail}，也要注意前後中文是否跟著改變。有些問題只在連續輸入時發生，單獨測一個欄位未必看得出來。為了避免只留下成功案例，紀錄會同時保存完整段落與獨立欄位，並註明當時沒有人工選字，讓後續檢查能清楚知道測試的實際範圍。'
 ],
 'travel-photography': [
  '翻到下一頁筆記，我開始整理{subject}，先寫{first}，再補上{second}，提醒自己要{detail}。這些符號在旅途中只是普通的記錄方式，不應該因為輸入工具不認識，就被悄悄換成別的內容。我也把當時的場景寫在旁邊，讓未來翻看時，不只看到一串孤立數值，還能記得自己為什麼要留下這筆資料，以及它和那一天的經驗有什麼關係。',
  '朋友問起{subject}，我們便把 {first} 與 {second} 寫在同一張小卡上，一起確認是否能{detail}。比起把每項設定都記在腦中，我更喜歡留下簡單、可核對的筆記。即使幾個月後忘了細節，也能從原始文字找回線索，而不是靠印象重新猜測。這種做法不會讓旅行變成工作，反而讓我在完成記錄後，更容易把注意力放回眼前的人與風景。',
  '整理照片時，我又遇到{subject}這個小問題。筆記裡的{first}和{second}都需要保留，因為它們幫助我{detail}。我沒有為了讓檔案看起來整齊，就把不同格式全部改成一樣；有些差異其實帶著當時的習慣與用途。先記錄清楚，再決定如何呈現，通常比一開始就替每個欄位做過度整理，更能保留這趟旅行原本的樣子。',
  '這一段是關於{subject}的備忘，我使用 {first}、{second} 兩個例子，希望{detail}。寫完後，我先讓文字留在原位，再回頭看整段是否讀得通順。如果輸入途中突然出現不預期的字，就把當時按了什麼也記下來。這不是旅行裡最精彩的片段，卻能讓下一次整理資料時少一些困擾，也避免在疲累的晚上，反覆為了同一個小問題重新輸入。',
  '晚上的相簿旁，多了一筆{subject}記錄，內容是{first}以及{second}。朋友提醒我要{detail}，我便把原始資料和後來的編輯分開保存。照片可以調整，文字也可以修改，但我仍想知道每一步發生過什麼。這樣做不是拒絕改變，而是讓改變有跡可循，未來想重新選擇時，仍然可以回到當時留下來的起點，不必把每一次嘗試都重新做過。'
 ],
 'community-workshop': [
  '在{subject}這張練習單上，我們放入{first}與{second}，請大家一起{detail}。講師沒有先示範一個必須照抄的答案，而是讓參加者描述自己看到的差異。只要原始內容仍然保留，討論就有共同起點；若文字在確認時消失，或被改成另一個意思，大家就很難知道問題出在哪裡。因此這一頁的結果也會和講義一起保存，方便下次準備活動時重新檢查。',
  '接著的小組活動圍繞{subject}展開，例子使用 {first} 和 {second}，希望能{detail}。有人習慣在英文前後留空白，有人則直接接著中文輸入，我們把兩種寫法都留下來。這不是在比較誰的習慣比較正確，而是提醒自己，工具應該容許不同的表達方式。若某種寫法目前還容易出錯，就清楚記錄限制，讓下一次改進可以針對實際情境，而不是針對想像中的使用者。',
  '材料桌旁還有一段{subject}說明，裡面出現{first}、{second}，用來提醒大家{detail}。參加者可以先讀整段，再回頭看個別欄位，不需要背下所有格式。我們特別保留了一些看似普通的數字，因為輸入工具的問題不一定只出現在複雜字串裡；一個簡單內容若在連打時被誤解，同樣會打斷創作的節奏，也可能讓使用者以為自己剛剛沒有把字打進去。',
  '分享前，我們又拿{subject}做了一次核對。畫面顯示 {first}，紙本則列著 {second}，大家一起確認是否能{detail}。過程中不急著把差異抹掉，也不把需要人工改選的內容算成自動成功。這種做法讓結果更容易理解，因為每個人都知道哪些是原始輸出、哪些是後來的選擇。對一場重視參與的工作坊來說，能夠說明自己的過程，比只展示一個完成品更有幫助。',
  '最後一輪練習談到{subject}，我們把{first}寫進短句，再接上{second}和中文說明，看看是否能{detail}。有人把結果和上一頁比較，也有人直接記下自己的感受。不同觀察都值得保存，因為設計者未必能預先想到每種使用情況。我們希望這份講義能持續被修改，而不是在活動結束後就變成不能碰的定稿；只要修改有理由，下一次就有機會做得更清楚。'
 ]}

def count(text):
    return sum(not c.isspace() for c in text)

def closing_subset(sentences, target):
    sums = {0: []}
    for i, sentence in enumerate(sentences):
        for length, indexes in list(sums.items())[::-1]:
            total = length + count(sentence)
            if total <= target and total not in sums:
                sums[total] = indexes + [i]
    return sums.get(target)

metadata = {'definition': 'Exactly 5000 non-whitespace Unicode codepoints per corpus; English letters and punctuation count individually.',
            'generation': 'Original topic narratives plus deliberately structured scenarios, not natural random samples; no vocabulary updates.',
            'corpora': []}
texts = {}
for stem, draft in DRAFTS.items():
    intro = draft['paragraphs']
    scenarios = [TEMPLATES[stem][i % len(TEMPLATES[stem])].format(
        n=i+1, subject=case[0], first=case[1], second=case[2], detail=case[3])
        for i, case in enumerate(draft['cases'])]
    choice = None
    for number in range(len(scenarios), -1, -1):
        paragraphs = intro + scenarios[:number]
        remaining = 5000 - count(''.join(paragraphs))
        if 60 <= remaining <= sum(count(s) for s in draft['closings']):
            indexes = closing_subset(draft['closings'], remaining)
            if indexes is not None:
                choice = paragraphs + [''.join(draft['closings'][i] for i in indexes)]
                break
    if choice is None:
        raise RuntimeError(f'Cannot make exact length for {stem}')
    text = '\n\n'.join(choice) + '\n'
    assert count(text) == 5000
    assert all(not re.search(r'[A-Za-z]$', p) for p in choice)
    (CORPUS / (stem + '.txt')).write_text(text)
    texts[stem] = text
    metadata['corpora'].append({'stem': stem, 'title': draft['title'], 'nonwhitespace_characters': count(text),
        'characters': len(text), 'han_characters': len(re.findall(r'[\u3400-\u9fff]', text)),
        'ascii_letters': len(re.findall('[A-Za-z]', text)), 'digit_characters': len(re.findall('[0-9]', text)),
        'paragraphs': len(choice), 'scenario_paragraphs': number, 'closing_sentence_indexes': indexes,
        'sha256': hashlib.sha256(text.encode()).hexdigest()})
metadata['pairwise_10_character_shingle_jaccard'] = {}
for a, b in itertools.combinations(texts, 2):
    def shingles(text):
        text = ''.join(text.split())
        return {text[i:i+10] for i in range(len(text)-9)}
    left, right = shingles(texts[a]), shingles(texts[b])
    metadata['pairwise_10_character_shingle_jaccard'][a + '/' + b] = len(left & right) / len(left | right)
(CORPUS / 'metadata.json').write_text(json.dumps(metadata, ensure_ascii=False, indent=2) + '\n')
print(json.dumps(metadata, ensure_ascii=False, indent=2))
