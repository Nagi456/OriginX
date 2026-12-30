import unittest
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
class MemoryGuards(unittest.TestCase):
    def test_skin_removal_keeps_original_until_success(self):
        text = (ROOT / 'client/MyClientData.cpp').read_text()
        self.assertNotIn('std::move(closetOriginal)', text)
        block = text[text.index('MyClientSkin::Result PutBackOwnSkin('):text.index('// --- A change waits for its look')]
        self.assertLess(block.index('if (!sent || ref->mSkinImpl != original)'), block.index('closetOriginal.reset()'))
        self.assertLess(block.index('lastSentClosetPacket = skinPacket'), block.index('PartyNetwork::Send(sender, reinterpret_cast<Packet&>(*skinPacket))'))
    def test_skin_refresh_restores_through_current_player_skin(self):
        text = (ROOT / 'client/MyClientData.cpp').read_text()
        block = text[text.index('void RefreshOwnSkinLook('):text.index('bool closetNativeSkinLogged')]
        self.assertNotIn('RestoreValue restoreSkin(ref->mSkinImpl)', block)
        self.assertRegex(block, r'~RestoreSkin\(\) noexcept \{ Restore\(\); \}')
        self.assertRegex(block, r'if \(auto& skin = Skin::Of\(player\); skin && skin->mSkinImpl != original\)\s+skin->mSkinImpl = original;')
    def test_looks_are_given_back_before_the_game_clears_the_world(self):
        # The game may forget all looks when a world is left; giving ours back later would take one of the next world's.
        text = (ROOT / 'client/MyClientData.cpp').read_text()
        leave = text[text.index('void OnExit('):text.index('struct ClientInstanceInnerGate {};')]
        self.assertIn('if (client) closetLooks.Left(GiveLookBack{*client})', leave)
        hook = text[text.index('MYCLIENT_TYPE_INSTANCE_HOOK(LevelExitHook'):]
        # The client OriginX knows, taken before it is forgotten; never the hook's `this` (test_hook_this.py).
        steps = [hook.index(step) for step in ('= MyClientGame::Client();', 'NoteClient(nullptr)', 'OnExit(client)', 'origin()')]
        self.assertEqual(steps, sorted(steps))
    def test_aabb_callers_check_missing_box(self):
        for name in ('client/MyClientData.cpp', 'client/FeatureAdapter.cpp'):
            self.assertNotIn('*MyClientGame::AabbOf(', (ROOT/name).read_text())
    def test_wic_objects_and_com_use_scope_owners(self):
        for name in ('SkinLibrary.h', 'CapeLibrary.h'):
            text = (ROOT/name).read_text()
            self.assertIn('MyClientLifetime::ComApartment apartment', text)
            self.assertIn('MyClientLifetime::ReleasePtr<IWICImagingFactory>', text)
            self.assertNotIn('if (converted) converted->Release()', text)
if __name__ == '__main__': unittest.main()
