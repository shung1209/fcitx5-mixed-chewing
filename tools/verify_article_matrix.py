#!/usr/bin/env python3
"""Freeze six exact-length articles and audit both layouts without corrections."""
import concurrent.futures
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
CORPUS = ROOT / 'test/corpora/article-matrix-1000-5000'
OUT = ROOT.parent / 'article-matrix-verification'
BINARY = ROOT / '../../work/daily-build/test/articleaudit'
RESULTS = ROOT / '../../work/article-matrix-results'

def count(text):
    return sum(not c.isspace() for c in text)

def select_sentences(sentences, target):
    # Ordered subset of complete sentences, never truncate a word or pad letters.
    reached = {0: ()}
    for i, sentence in enumerate(sentences):
        length = count(sentence)
        for size, indexes in list(reached.items()):
            end = size + length
            if end <= target and end not in reached:
                reached[end] = indexes + (i,)
        if target in reached:
            return '\n'.join(sentences[i] for i in reached[target]) + '\n'
    raise ValueError(f'Cannot select exactly {target} characters')

def command(args, log):
    log.parent.mkdir(parents=True, exist_ok=True)
    with log.open('w') as handle:
        subprocess.run([str(a) for a in args], cwd=ROOT, stdout=handle,
                       stderr=subprocess.STDOUT, check=True, timeout=240)

def main():
    CORPUS.mkdir(parents=True, exist_ok=True)
    OUT.mkdir(parents=True, exist_ok=True)
    mixed = ROOT / 'test/corpora/mixed-triple-5000'
    chinese = []
    for path in sorted(mixed.glob('*.txt')):
        chinese += [s.strip() for s in re.findall(r'[^。！？!?]+[。！？!?]', path.read_text())
                    if re.search('[\u3400-\u9fff]', s) and not re.search('[A-Za-z0-9]', s)]
    articles = []
    for length in (1000, 5000):
        for kind in ('chinese', 'english', 'mixed'):
            stem = f'{kind}-{length}'
            if kind == 'chinese':
                source = select_sentences(chinese, length)
                origin = 'Complete Chinese-only sentences selected in source order from existing three original mixed narratives; reused diagnostic material.'
            elif kind == 'english':
                filename = 'carroll-alice.txt' if length == 1000 else 'chesterton-brown.txt'
                text = (ROOT / 'test/corpora' / filename).read_text()
                sentences = [' '.join(s.split()) for s in re.findall(r'[^.!?]+[.!?]', text)
                             if len(s.split()) >= 5 and not re.search(r'[0-9\u3400-\u9fff\[\]]', s)]
                source = select_sentences(sentences, length)
                origin = f'Ordered complete-sentence excerpt of {filename}; public-domain source notice retained.'
            else:
                filename = 'grid-operations.txt' if length == 1000 else 'community-workshop.txt'
                text = (mixed / filename).read_text()
                source = text if length == 5000 else select_sentences(
                    [s.strip() for s in re.findall(r'[^。！？]+[。！？]', text)], length)
                origin = f'Existing original {filename}; diagnostic reuse, not unseen validation.'
            assert count(source) == length
            if kind == 'chinese': assert not re.search('[A-Za-z0-9]', source)
            if kind == 'english': assert not re.search('[\u3400-\u9fff]', source)
            (CORPUS / f'{stem}.txt').write_text(source)
            articles.append(dict(stem=stem, kind=kind, nonwhitespace_characters=length,
                                 sha256=hashlib.sha256(source.encode()).hexdigest(), source=origin))
    metadata = dict(articles=articles, length_definition='Non-whitespace Unicode codepoints, including punctuation; English is characters, not words.',
                    method='Ordered whole-sentence selection; not a random sample; shorter/longer articles may overlap.')
    (CORPUS / 'metadata.json').write_text(json.dumps(metadata, ensure_ascii=False, indent=2)+'\n')
    shutil.copy2(ROOT / 'test/corpora/SOURCE-NOTICE.txt', CORPUS / 'SOURCE-NOTICE.txt')
    overrides = mixed / 'reading-overrides.json'
    def fixture(article):
        command([sys.executable, ROOT/'tools/build_mixed_article_fixture.py', '--corpus', CORPUS,
                 '--stem', article['stem'], '--reading-overrides', overrides,
                 '--source-description', article['source']], OUT/'fixture-logs'/f"{article['stem']}.log")
    with concurrent.futures.ThreadPoolExecutor(max_workers=3) as pool:
        list(pool.map(fixture, articles))
    print('Six exact-length fixtures validated', flush=True)
    jobs = [(a, layout, native) for a in articles for layout in ('standard','hsu')
            for native in ([False, True] if a['kind'] == 'chinese' else [False])]
    def audit(job):
        article, layout, native = job
        folder = RESULTS/article['stem']/('native' if native else 'mixed')
        args = [BINARY, CORPUS, folder, layout, article['stem']]
        if native: args.append('native-han')
        command(args, folder/f'{layout}-run.log')
        print(json.dumps(dict(stem=article['stem'], layout=layout, native=native)), flush=True)
    with concurrent.futures.ThreadPoolExecutor(max_workers=3) as pool:
        list(pool.map(audit, jobs))
    for article in articles:
        stem = article['stem']
        command([sys.executable, ROOT/'tools/report_numeric_article.py', CORPUS,
                 RESULTS/stem/'mixed', OUT/stem, '--stem', stem], OUT/f'{stem}-report.log')
    print('All 16 process audits complete', flush=True)

if __name__ == '__main__':
    main()
