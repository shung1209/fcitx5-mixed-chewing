#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Verify publication gates and exact-ID cleanup without network writes."""
from copy import deepcopy
from contextlib import redirect_stdout
import io
from pathlib import Path
import json
import unittest
import cleanup_releases as cleanup

PLAN = json.loads((Path(__file__).resolve().parents[1] / 'release-cleanup/2026-12-10.json').read_text())
SHA = 'a' * 40
PIME_SHA = 'b' * 40
ROOT = 'repos/' + PLAN['repository']


class API:
    def __init__(self):
        self.data = {ROOT + '/branches/feature%2Fpime-extension': {'commit': {'sha': PIME_SHA}}}
        self.deleted = []
        for i, item in enumerate(PLAN['keep']):
            self.data[ROOT + '/releases/tags/' + item['tag']] = {
                'id': 900000000 + i, 'tag_name': item['tag'], 'draft': False,
                'target_commitish': PIME_SHA if item.get('branch') else SHA,
                'assets': [{'name': name, 'state': 'uploaded', 'size': 42} for name in item['assets']]}
        for item in PLAN['remove']:
            self.data[ROOT + '/releases/' + str(item['id'])] = {
                'id': item['id'], 'tag_name': item['tag'], 'target_commitish': item['target']}

    def __call__(self, path, method='GET', missing_ok=False):
        if method == 'DELETE':
            self.deleted.append(path)
            self.data.pop(path, None)
            return None
        if path not in self.data and not missing_ok:
            raise AssertionError('Unexpected API read: ' + path)
        return self.data.get(path)


class CleanupTests(unittest.TestCase):
    def run_cleanup(self, api, plan=PLAN):
        with redirect_stdout(io.StringIO()):
            return cleanup.execute(plan, SHA, api=api, polls=1, pause=lambda _: None)

    def test_only_snapshot_release_ids_are_deleted_and_tags_are_untouched(self):
        api = API()
        removed = self.run_cleanup(api)
        self.assertEqual(removed, [item['tag'] for item in PLAN['remove']])
        self.assertEqual(api.deleted, [ROOT + '/releases/' + str(item['id']) for item in PLAN['remove']])
        self.assertFalse(any('/git/' in path for path in api.deleted))
        self.assertEqual(self.run_cleanup(api), [])  # Retry after partial/complete cleanup.

    def test_missing_new_windows_release_never_deletes_old_releases(self):
        api = API()
        del api.data[ROOT + '/releases/tags/' + PLAN['keep'][1]['tag']]
        with self.assertRaises(RuntimeError):
            self.run_cleanup(api)
        self.assertEqual(api.deleted, [])

    def test_incomplete_assets_never_delete_old_releases(self):
        for item in PLAN['keep']:
            api = API()
            api.data[ROOT + '/releases/tags/' + item['tag']]['assets'].pop()
            with self.assertRaises(RuntimeError):
                self.run_cleanup(api)
            self.assertEqual(api.deleted, [])

    def test_changed_release_or_new_branch_head_aborts_before_deletion(self):
        for path, field in ((ROOT + '/releases/' + str(PLAN['remove'][-1]['id']), 'tag_name'),
                            (ROOT + '/releases/tags/' + PLAN['keep'][0]['tag'], 'target_commitish')):
            api = API()
            api.data[path][field] = 'unexpected'
            with self.assertRaises(RuntimeError):
                self.run_cleanup(api)
            self.assertEqual(api.deleted, [])
        api = API()
        api.data[ROOT + '/branches/feature%2Fpime-extension']['commit']['sha'] = 'c' * 40
        with self.assertRaises(RuntimeError):
            self.run_cleanup(api)
        self.assertEqual(api.deleted, [])

    def test_a_keep_tag_cannot_be_in_the_removal_plan(self):
        plan = deepcopy(PLAN)
        plan['remove'][0]['tag'] = plan['keep'][0]['tag']
        api = API()
        with self.assertRaises(RuntimeError):
            self.run_cleanup(api, plan)
        self.assertEqual(api.deleted, [])


if __name__ == '__main__':
    unittest.main()
