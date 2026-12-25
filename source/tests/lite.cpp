#include "../LitePack.h"
#include "../TexturePacks.h"
#include <cassert>
#include <iostream>
#include <utility>
int main()
{
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "lite_test";
    fs::remove_all(dir);
    // Failed pack writes must retry even if the detected loader mode stays unchanged.
    {
        LitePack::HomeBrandRetry retry;
        assert(retry.Due(true, 0));
        retry.Finished(true, false, 0);
        assert(!retry.Due(true, 1999) && retry.Due(true, 2000));
        retry.Finished(true, true, 2000);
        assert(!retry.Due(true, 60000));
        assert(retry.Due(false, 2001)); // loader appeared: remove the prefix immediately
        retry.Finished(false, false, 2001);
        assert(!retry.Due(false, 4000) && retry.Due(false, 4001));
        assert(retry.Due(true, 2002)); // mode changed again after a partially failed write
        retry.Finished(false, true, 4001);
        assert(!retry.Due(false, 60000));
    }
    // Branding needs the native label even with all optimization switches off.
    {
        auto brand = LitePack::NothingOn();
        const int offVersion = LitePack::ContentVersion(brand);
        brand.homeBrand = true;
        assert(LitePack::ContentVersion(brand) != offVersion);
        assert(LitePack::Write(dir, brand));
        assert(!fs::exists(dir / "ui/start_screen.json"));
        assert(!fs::exists(dir / "textures/environment/clouds.png"));
        const auto start = TexturePacks::ReadFile(dir / "ui/start_screen.json");
        assert(start.empty()); // shared Lite can never emit branding, even from a stale option
        // A LeviLamina/unknown session must remove stale branding, while retaining other Lite settings.
        brand.homeBrand = false;
        brand.fastUi = true;
        assert(LitePack::Write(dir, brand));
        assert(!fs::exists(dir / "ui/start_screen.json") && fs::exists(dir / "ui/_global_variables.json"));
        assert(LitePack::Write(dir, LitePack::NothingOn()));
        assert(!fs::exists(dir / "ui/start_screen.json"));
        // A real filesystem removal error must keep loader-mode cleanup pending.
        const auto blocked = dir / "ui/start_screen.json";
        fs::create_directories(blocked);
        assert(LitePack::WriteFile(blocked / "busy", "busy"));
        assert(!LitePack::Write(dir, LitePack::NothingOn()));
        fs::remove_all(blocked);
        assert(LitePack::Write(dir, LitePack::NothingOn()));
    }
    LitePack::Options o;
    assert(LitePack::Write(dir, o));
    assert(fs::exists(dir / "manifest.json") && fs::exists(dir / "textures/environment/clouds.png"));
    assert(fs::exists(dir / "fogs/fog_default.json") && fs::exists(dir / "textures/environment/weather/rain.png"));
    const std::string png = LitePack::TransparentPng(16, 16);
    assert(png.compare(1, 3, "PNG") == 0);
    // RGBA writer: colour type 6, row filter byte 0, then R G B A per pixel in one stored block.
    {
        const std::string rgba = LitePack::RgbaPng(2, 1, {0xFF112233u, 0x80445566u});
        assert(rgba.compare(0, 8, std::string("\x89PNG\r\n\x1a\n", 8)) == 0);
        assert(rgba.compare(12, 4, "IHDR") == 0);
        auto be32 = [&](size_t at) { return (uint32_t(uint8_t(rgba[at])) << 24) | (uint32_t(uint8_t(rgba[at + 1])) << 16) |
                                            (uint32_t(uint8_t(rgba[at + 2])) << 8) | uint32_t(uint8_t(rgba[at + 3])); };
        assert(be32(16) == 2 && be32(20) == 1 && rgba[25] == 6);
        const size_t idat = rgba.find("IDAT");
        assert(idat != std::string::npos);
        const std::string payload = rgba.substr(idat + 4 + 2 + 5, 9);
        assert(payload == std::string("\x00\x11\x22\x33\xFF\x44\x55\x66\x80", 9));
        assert(LitePack::RgbaPng(4, 4, std::vector<uint32_t>(16, 0)) == LitePack::TransparentPng(4, 4));
    }
    // CRC check value
    assert(LitePack::Crc32(reinterpret_cast<const uint8_t*>("123456789"), 9) == 0xCBF43926u);
    o.clouds = false; o.fog = false;
    assert(LitePack::Write(dir, o));
    assert(!fs::exists(dir / "textures/environment/clouds.png") && !fs::exists(dir / "fogs/fog_default.json"));
    assert(fs::exists(dir / "textures/environment/sun.png"));
    // Fast Inventory: only the transition variables, 0.1 s, and removed again when switched off.
    assert(!fs::exists(dir / "ui/_global_variables.json"));
    o.fastUi = true;
    assert(LitePack::Write(dir, o));
    assert(fs::exists(dir / "ui/_global_variables.json"));
    const std::string ui = LitePack::FastUiJson();
    assert(ui.find("\"$container_transition_time_push\": 0.1") != std::string::npos);
    assert(ui.find("\"$transition_time_push_size\": 0.1") != std::string::npos);
    o.fastUi = false;
    assert(LitePack::Write(dir, o));
    assert(!fs::exists(dir / "ui/_global_variables.json"));
    // Slot highlight (Shulker Preview / Item Counter): the game ties a hovered slot's highlight and its tooltip to one
    // flag, which the DLL clears to hide the tooltip. ui_common.json takes that flag off the highlight and the border
    // and puts the tooltip in its own panel bound to it. (test125, 26.62.1: a binding added on the nested hover_text
    // itself did not hide the tooltip; a panel's #visible is the binding the game already honoured on the highlight.)
    assert(!fs::exists(dir / "ui/ui_common.json"));
    const int beforeHighlight = LitePack::ContentVersion(o);
    o.slotHighlight = true;
    assert(LitePack::ContentVersion(o) != beforeHighlight);
    assert(LitePack::Write(dir, o));
    assert(fs::exists(dir / "ui/ui_common.json"));
    const std::string common = LitePack::SlotHighlightJson();
    assert(common.find("\"namespace\": \"common\"") != std::string::npos);
    assert(common.find("\"highlight_slot_panel/highlight\"") != std::string::npos);
    assert(common.find("\"highlight_slot_panel/white_border\"") != std::string::npos);
    assert(common.find("highlight_slot_panel/highlight/hover_text") == std::string::npos);   // no nested path
    assert(common.find("\"control_name\": \"hover_text\"") != std::string::npos);          // the game's tooltip goes
    assert(common.find("\"originx_hover_text_gate\"") != std::string::npos);                 // and comes back gated
    assert(common.find("\"hover_text@common.hover_text\"") != std::string::npos);
    assert(common.find("\"binding_collection_name\": \"$item_collection_name\"") != std::string::npos);
    size_t flags = 0;
    for (size_t at = common.find("#show_persistent_bundle_hover_text"); at != std::string::npos;
         at = common.find("#show_persistent_bundle_hover_text", at + 1)) ++flags;
    assert(flags == 3);   // removed from the highlight and the border, bound on the gate
    {
        size_t depth = 0, most = 0;   // balanced braces and brackets
        for (char c : common) { if (c == '{' || c == '[') most = std::max(most, ++depth); if (c == '}' || c == ']') { assert(depth > 0); --depth; } }
        assert(depth == 0 && most > 3);
    }
    o.slotHighlight = false;
    assert(LitePack::Write(dir, o));
    assert(!fs::exists(dir / "ui/ui_common.json"));
    // Left Hand: the mirrored first-person animations, valid JSON-ish and removed again when off.
    o.leftHand = true;
    assert(LitePack::Write(dir, o));
    assert(fs::exists(dir / "animations/player_firstperson.animation.json"));
    const std::string hand = LitePack::kLeftHandAnimations;
    assert(hand.front() == '{' && hand.back() == '}' && hand.find("animation.player.first_person.empty_hand") != std::string::npos);
    o.leftHand = false;
    assert(LitePack::Write(dir, o));
    assert(!fs::exists(dir / "animations/player_firstperson.animation.json"));
    // Pack version follows the content: switching a part on or off is a version the game has not loaded yet.
    {
        LitePack::Options a = LitePack::NothingOn(), b = a;
        b.leftHand = true;
        const int va = LitePack::ContentVersion(a), vb = LitePack::ContentVersion(b);
        assert(va != vb && va >= 1 && va <= 999999 && vb >= 1 && vb <= 999999);
        assert(LitePack::ContentVersion(b) == vb);
        assert(LitePack::Write(dir, b));
        std::ifstream in(dir / "manifest.json");
        const std::string m((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        TexturePacks::Pack generated;
        assert(TexturePacks::ParseManifest(m, generated));
        assert(generated.version[0] == 1 && generated.version[1] <= 65535 && generated.version[2] <= 65535);
        assert((generated.version[1] << 16 | generated.version[2]) == vb);
        assert(LitePack::Write(dir, LitePack::NothingOn()));
        assert(!fs::exists(dir / "animations/player_firstperson.animation.json") && !fs::exists(dir / "textures/environment/clouds.png"));
    }
    // Bedrock's SemVersion components are uint16_t. The observed r40 patch 897878 must survive the HUD's
    // manifest parsing without exceeding that limit; header and module must use the same split version.
    for (const auto& [content, expected] : std::vector<std::pair<int, std::string>>{
             {65535, "[1, 0, 65535]"}, {65536, "[1, 1, 0]"}, {897878, "[1, 13, 45910]"}}) {
        const auto manifest = LitePack::Manifest(content);
        const auto first = manifest.find("\"version\": " + expected);
        assert(first != std::string::npos);
        assert(manifest.find("\"version\": " + expected, first + 1) != std::string::npos);
        TexturePacks::Pack parsed;
        assert(TexturePacks::ParseManifest(manifest, parsed));
        assert(parsed.version[1] <= 65535 && parsed.version[2] <= 65535);
        assert((parsed.version[1] << 16 | parsed.version[2]) == content);
    }
    // Particles: identifiers found by keyword, silenced only while switched on
    {
        const std::vector<std::string> files = {
            R"({"format_version":"1.10.0","particle_effect":{"description":{"identifier":"minecraft:critical_hit_emitter","basic_render_parameters":{}}}})",
            R"({"particle_effect":{"description":{"identifier" : "minecraft:mobspell_emitter"}}})",
            R"({"particle_effect":{"description":{"identifier":"minecraft:evoker_spell"}}})",
            R"({"particle_effect":{"description":{"identifier":"minecraft:basic_crit_particle"}}})",
            "not json"};
        const auto crit = LitePack::MatchParticles(files, LitePack::CritKeys());
        const auto potion = LitePack::MatchParticles(files, LitePack::PotionKeys());
        assert(crit.size() == 2 && crit[0] == "minecraft:basic_crit_particle" && crit[1] == "minecraft:critical_hit_emitter");
        assert(potion.size() == 1 && potion[0] == "minecraft:mobspell_emitter");   // evoker_spell is not a potion
        assert(LitePack::ParticleIdentifier(LitePack::SilentParticle("minecraft:x")) == "minecraft:x");
        assert(LitePack::SilentParticle("a:b").find("\"num_particles\": 0") != std::string::npos);
        assert(LitePack::ParticleFileName("minecraft:critical_hit_emitter") == "myclient_minecraft_critical_hit_emitter.json");
        LitePack::Options p;
        p.critParticles = crit; p.potionParticles = potion;
        p.noCrit = true;
        assert(LitePack::Write(dir, p));
        assert(fs::exists(dir / "particles/myclient_minecraft_critical_hit_emitter.json"));
        assert(!fs::exists(dir / "particles/myclient_minecraft_mobspell_emitter.json"));
        p.noCrit = false; p.noPotion = true;
        assert(LitePack::Write(dir, p));
        assert(!fs::exists(dir / "particles/myclient_minecraft_critical_hit_emitter.json"));
        assert(fs::exists(dir / "particles/myclient_minecraft_mobspell_emitter.json"));
        p.noPotion = false;
        assert(LitePack::Write(dir, p));
        assert(!fs::exists(dir / "particles"));
        // No particles: every identifier in the game's files, once each (with a crit switch on as well).
        const auto all = LitePack::MatchParticles(files, LitePack::AllKeys());
        assert(all.size() == 4);
        p.allParticles = all; p.noParticles = true; p.noCrit = true;
        const int before = LitePack::ContentVersion(LitePack::Options{});
        assert(LitePack::ContentVersion(p) != before);
        assert(LitePack::Write(dir, p));
        size_t written = 0;
        for (const auto& e : fs::directory_iterator(dir / "particles")) { (void)e; ++written; }
        assert(written == 4 && fs::exists(dir / "particles/myclient_minecraft_evoker_spell.json"));
        p.noParticles = false; p.noCrit = false;
        assert(LitePack::Write(dir, p));
        assert(!fs::exists(dir / "particles"));
        // No shadows: a transparent shadow texture, removed again when switched off.
        p.noShadows = true;
        assert(LitePack::Write(dir, p) && fs::exists(dir / "textures/misc/shadow.png"));
        p.noShadows = false;
        assert(LitePack::Write(dir, p) && !fs::exists(dir / "textures/misc/shadow.png"));
    }
    // Hit Effect: the game's crit particle renamed and tinted blue (an existing tint is replaced)
    {
        const std::string crit = R"({"format_version":"1.10.0","particle_effect":{"description":{"identifier":"minecraft:critical_hit_emitter","basic_render_parameters":{"material":"particles_alpha","texture":"textures/particle/particles"}},"components":{"minecraft:emitter_rate_instant":{"num_particles":12},"minecraft:particle_appearance_tinting":{"color":[1,1,1,1]},"minecraft:particle_appearance_billboard":{"size":[0.1,0.1]}}}})";
        const std::string magic = LitePack::EnchantedHitParticle(crit);
        assert(LitePack::ParticleIdentifier(magic) == LitePack::kEnchantedHitId);
        assert(magic.find("[0.4, 0.75, 1.0, 1.0]") != std::string::npos && magic.find("[1,1,1,1]") == std::string::npos);
        assert(magic.find("\"num_particles\":12") != std::string::npos && magic.find("critical_hit_emitter") == std::string::npos);
        size_t tints = 0;
        for (size_t at = magic.find("particle_appearance_tinting"); at != std::string::npos; at = magic.find("particle_appearance_tinting", at + 1)) ++tints;
        assert(tints == 1);
        assert(LitePack::EnchantedHitParticle("no identifier").empty());
        LitePack::Options h;
        h.enchantedHit = magic;
        assert(LitePack::Write(dir, h));
        assert(fs::exists(dir / "particles/myclient_myclient_enchanted_hit.json"));
        h.enchantedHit.clear();
        assert(LitePack::Write(dir, h));
        assert(!fs::exists(dir / "particles"));
    }
    fs::remove_all(dir);
    std::cout << "lite ok\n";
}
