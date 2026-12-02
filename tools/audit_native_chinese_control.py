#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Native-only diagnostic using the same Han phonetics; not a model ceiling."""
import argparse
import concurrent.futures
import json
from pathlib import Path
import subprocess
import time
from audit_metrics import character_metrics

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('binary', type=Path)
parser.add_argument('corpus', type=Path)
parser.add_argument('results', type=Path)
parser.add_argument('output', type=Path)
args = parser.parse_args()
args.binary=args.binary.resolve(); args.corpus=args.corpus.resolve(); args.results=args.results.resolve()
args.output.mkdir(parents=True,exist_ok=True)
metadata=json.loads((args.corpus/'metadata.json').read_text())


def run(corpus, layout):
    stem=corpus['stem']; output=args.results/stem/layout; output.mkdir(parents=True,exist_ok=True)
    start=time.monotonic()
    with (output/'run.log').open('w') as log:
        subprocess.run([str(args.binary),str(args.corpus),str(output),layout,stem,'native-han'],check=True,stdout=log,stderr=subprocess.STDOUT,timeout=120)
    source=''.join(c for c in (args.corpus/(stem+'.txt')).read_text() if '\u3400'<=c<='\u9fff')
    actual=(output/(layout+'-full.txt')).read_text()
    metrics=character_metrics(source,actual)
    (args.output/(stem+'-'+layout+'-native.txt')).write_text(actual)
    return {'stem':stem,'title':corpus['title'],'layout':layout,'character_metrics':metrics,
        'pending':(output/(layout+'-pending.txt')).read_text(), 'seconds':time.monotonic()-start,
        'method':'Mixing disabled. Only H rows sent; each original non-H boundary flushes native preedit. Same generated readings, no candidate correction.'}

with concurrent.futures.ThreadPoolExecutor(max_workers=3) as pool:
    futures=[pool.submit(run,c,layout) for c in metadata['corpora'] for layout in ['hsu','standard']]
    results=[future.result() for future in concurrent.futures.as_completed(futures)]
results.sort(key=lambda r:(r['stem'],r['layout']))
(args.output/'native-control.json').write_text(json.dumps({'results':results,'caveat':'One diagnostic run per case, not part of the three-repeat stability claim. Han-only chunks are flushed at original non-H boundaries; not a theoretical ceiling for mixed text.'},ensure_ascii=False,indent=2)+'\n')
for r in results:print(r['stem'],r['layout'],r['character_metrics']['nonwhitespace_character_accuracy'],r['character_metrics']['nonwhitespace_edit_distance'])
