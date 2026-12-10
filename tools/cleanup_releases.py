#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Execute an explicit old-Release snapshot after both replacement builds publish.

Release records and their assets are removed; Git refs are never deleted.
"""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import time
from urllib.parse import quote


def gh_api(path, method='GET', missing_ok=False):
    result = subprocess.run(['gh', 'api', '--method', method, path],
                            capture_output=True, text=True)
    if result.returncode:
        if missing_ok and 'HTTP 404' in result.stderr:
            return None
        raise RuntimeError(result.stderr.strip() or 'GitHub API failed: ' + path)
    return json.loads(result.stdout) if result.stdout.strip() else None


def validate(plan, linux_sha):
    if plan.get('repository') != 'shung1209/fcitx5-mixed-chewing':
        raise RuntimeError('Unexpected repository')
    if not re.fullmatch('[0-9a-f]{40}', linux_sha):
        raise RuntimeError('A full Linux source SHA is required')
    keep = plan.get('keep', [])
    old = plan.get('remove', [])
    if len(keep) != 2 or not old:
        raise RuntimeError('Expected two replacement releases and an explicit old snapshot')
    keep_tags = {item['tag'] for item in keep}
    old_tags = {item['tag'] for item in old}
    ids = [item['id'] for item in old]
    if len(keep_tags) != 2 or len(old_tags) != len(old) or len(set(ids)) != len(ids) or keep_tags & old_tags:
        raise RuntimeError('Duplicate or protected release in removal plan')
    if any(not isinstance(i, int) or i <= 0 for i in ids):
        raise RuntimeError('Invalid release ID')
    if any(not item.get('assets') or len(set(item['assets'])) != len(item['assets']) for item in keep):
        raise RuntimeError('Expected replacement assets are required')
    if sum(bool(item.get('branch')) for item in keep) != 1:
        raise RuntimeError('Expected one Linux SHA and one PIME branch')


def replacements_ready(plan, linux_sha, api):
    root = 'repos/' + plan['repository']
    old_ids = {item['id'] for item in plan['remove']}
    for item in plan['keep']:
        release = api(root + '/releases/tags/' + item['tag'], missing_ok=True)
        if release is None or release.get('draft'):
            return False
        if release.get('tag_name') != item['tag'] or release.get('id') in old_ids:
            raise RuntimeError('Protected release identity mismatch')
        expected_sha = linux_sha
        if item.get('branch'):
            expected_sha = api(root + '/branches/' + quote(item['branch'], safe=''))['commit']['sha']
        if release.get('target_commitish') != expected_sha:
            raise RuntimeError('Replacement source SHA mismatch: ' + item['tag'])
        assets = {asset['name']: asset for asset in release.get('assets', [])}
        if any(name not in assets or assets[name].get('state') != 'uploaded' or
               assets[name].get('size', 0) <= 0 for name in item['assets']):
            return False
    return True


def execute(plan, linux_sha, api=gh_api, polls=80, pause=time.sleep):
    validate(plan, linux_sha)
    for attempt in range(polls):
        if replacements_ready(plan, linux_sha, api):
            break
        if attempt + 1 == polls:
            raise RuntimeError('Both new releases are not ready; old releases left intact')
        print('Waiting for both replacement releases and all expected uploaded assets', flush=True)
        pause(30)
    else:
        raise RuntimeError('No publication checks performed')
    root = 'repos/' + plan['repository']
    pending = []
    # Revalidate every old identity before making the first destructive call.
    for item in plan['remove']:
        release = api(root + '/releases/' + str(item['id']), missing_ok=True)
        if release is None:
            continue
        if release.get('id') != item['id'] or release.get('tag_name') != item['tag'] or \
                release.get('target_commitish') != item['target']:
            raise RuntimeError('Old release changed; refusing cleanup: ' + item['tag'])
        pending.append(item)
    removed = []
    for item in pending:
        api(root + '/releases/' + str(item['id']), method='DELETE', missing_ok=True)
        removed.append(item['tag'])
        print('Removed Release and assets; kept Git tag: ' + item['tag'], flush=True)
    return removed


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--plan', type=Path, required=True)
    parser.add_argument('--linux-sha', required=True)
    args = parser.parse_args()
    plan = json.loads(args.plan.read_text())
    if os.environ.get('GITHUB_REPOSITORY', plan['repository']) != plan['repository']:
        raise RuntimeError('Workflow repository does not match cleanup plan')
    removed = execute(plan, args.linux_sha)
    print(json.dumps({'removed': removed, 'kept': [item['tag'] for item in plan['keep']]}, ensure_ascii=False))


if __name__ == '__main__':
    main()
