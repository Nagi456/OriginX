"""GameAccess.h's reads done by MyClient itself (2026-12-07, the last unit of step 6 of leaving LeviLamina):
client/game/ActorRead.h reads with no SDK header, client/GameAccessCheck.cpp compares with the SDK while it is
still in the build, and tests/layout_check_actor.h checks every offset against each pinned SDK."""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parent.parent


def read(path):
    return (ROOT / path).read_text(encoding='utf-8')


class GameAccessOwn(unittest.TestCase):
    def test_no_sdk_header_in_the_reads(self):
        for path in ('client/GameAccess.h', 'client/game/ActorRead.h'):
            self.assertNotRegex(read(path), r'#include\s+"mc/', path)

    def test_ours_are_returned_and_the_sdk_compare_is_gone(self):
        # 5a-2 (2026-12-08): test207's logs on 26.51.1 and 26.62.1 showed no difference, so ours are returned.
        self.assertFalse((ROOT / 'client/GameAccessCheck.cpp').exists())
        self.assertNotIn('GameAccessCheck', read('tools/build_client.py'))
        access = read('client/GameAccess.h')
        self.assertNotIn('AccessCheck', access)
        for name in ('AabbOf', 'IsPlayer', 'InventoryOf', 'SelectedItemOf', 'OffhandOf', 'ArmorOf', 'UuidOf',
                     'TypeNameOf', 'IsEnchanted', 'CoordinatorsOf'):
            self.assertIn('Own::' + name + '(', access)
        # the offsets stay checked against each pinned SDK until step 7
        self.assertIn('#include "layout_check_actor.h"', read('tests/layout_check.cpp'))

    def test_every_actor_row_has_five_versions(self):
        rows = re.findall(r'MYCLIENT_ACTOR_LAYOUT\((\w+),([^)]*)\)', read('client/game/Layouts.inc'))
        self.assertGreaterEqual(len(rows), 16)
        for name, values in rows:
            self.assertEqual(len(values.split(',')), 5, name)
        used = set(re.findall(r'\b([A-Z]\w+)\[ClientLayout::VersionIndex\]|Read<[^>]+>\([^,]+, ([A-Z]\w+)\)|\bAt\([^,]+, ([A-Z]\w+)\)',
                              read('client/game/ActorRead.h')))
        names = {n for group in used for n in group if n}
        self.assertTrue(names <= {name for name, _ in rows}, names - {name for name, _ in rows})

    def test_entt_is_vendored_with_its_licence(self):
        self.assertTrue((ROOT / 'client/vendor/entt/entt/entity/registry.hpp').exists())
        self.assertIn('MIT', read('client/vendor/entt/LICENSE.txt'))


if __name__ == '__main__':
    unittest.main()
