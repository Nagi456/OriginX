// cd source && g++ -std=c++17 -Wall -Wextra -Werror -I. tests/combo_packets.cpp -o /tmp/combo_packets && /tmp/combo_packets
#include "client/ComboPackets.h"
#include <cassert>
#include <cstdio>
#include <string>
using namespace MyClientCombo;

static void VarU(std::string& s, uint64_t v) { while (v >= 0x80) { s += char((v & 0x7F) | 0x80); v >>= 7; } s += char(v); }
static void VarI(std::string& s, int32_t v) { VarU(s, (uint32_t(v) << 1) ^ uint32_t(v >> 31)); }
static std::string Head(uint32_t id) { std::string s; VarU(s, id); return s; }

int main()
{
    {   // StartGame: unique id (zigzag), runtime id, then the rest (ignored)
        std::string p = Head(PacketIds::StartGame); VarU(p, 2 * 12345); VarU(p, 300); p += "rest";
        const Packet r = ParseReceived(p.data(), p.size());
        assert(r.kind == Packet::Kind::Start && r.runtimeId == 300);
    }
    {   // ActorEvent Hurt with data -7, and a 2-byte header (sub-client bits set)
        std::string p; VarU(p, PacketIds::ActorEvent | (1u << 10)); VarU(p, 987654321ull); p += char(ActorEventHurt); VarI(p, -7);
        const Packet r = ParseReceived(p.data(), p.size());
        assert(r.kind == Packet::Kind::Hurt && r.runtimeId == 987654321ull && r.data == -7);
    }
    {   // ActorEvent that is not Hurt
        std::string p = Head(PacketIds::ActorEvent); VarU(p, 5); p += char(3); VarI(p, 0);
        assert(ParseReceived(p.data(), p.size()).kind == Packet::Kind::Other);
    }
    {   // cut short
        std::string p = Head(PacketIds::ActorEvent); VarU(p, 5);
        assert(ParseReceived(p.data(), p.size()).kind == Packet::Kind::Other);
        assert(ParseReceived(p.data(), 0).kind == Packet::Kind::Other);
    }
    {   // SetActorMotion
        std::string p = Head(PacketIds::SetActorMotion); VarU(p, 77); p += std::string(12, '\0');
        const Packet r = ParseReceived(p.data(), p.size());
        assert(r.kind == Packet::Kind::Motion && r.runtimeId == 77);
    }
    // An attack as each game version writes it. The form changed twice (1.26.30, 1.26.51), so nothing was counted in any version
    // OriginX supports (the author's logs, 2026-12: "20 attacks but no attack packet was read").
    {   // 1.26.51 and later: taken from a real one, which the official 26.51 server answered with Hurt
        const std::string p("\x1e\x00\x00\x03\x00\x0a\x02\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\xcf\x42\xb9\x9e\x09\x43\x00\x00\xdc\xc1", 27);
        const Packet r = ParseSent(p.data(), p.size(), AttackForm::Current);
        assert(r.kind == Packet::Kind::Attack && r.runtimeId == 10);
        assert(ParseSent(p.data(), p.size(), AttackForm::Optional).kind == Packet::Kind::Other);
    }
    for (const AttackForm form : {AttackForm::Optional, AttackForm::Current})
    {
        const bool flags = form == AttackForm::Optional;   // 1.26.45: a byte "there is one" before the type and before the actions
        const auto packet = [&](int32_t request, const std::string& slots, uint32_t type, uint32_t actions, uint64_t target, int32_t action) {
            std::string p = Head(PacketIds::InventoryTransaction);
            VarI(p, request); p += char(!slots.empty()); p += slots;
            if (flags) p += '\1';
            VarU(p, type);
            if (flags) p += '\1';
            VarU(p, actions); VarU(p, target); VarI(p, action);
            return p + "item...";
        };
        const auto read = [&](const std::string& p) { return ParseSent(p.data(), p.size(), form); };
        const auto hit = read(packet(0, "", TransactionUseItemOnEntity, 0, 4242, UseItemOnEntityAttack));
        assert(hit.kind == Packet::Kind::Attack && hit.runtimeId == 4242);
        // a legacy request with one entry of two slots, and one whose list was left out
        const auto listed = read(packet(-4, std::string("\1\14\2ab", 5), TransactionUseItemOnEntity, 0, 9, UseItemOnEntityAttack));
        assert(listed.kind == Packet::Kind::Attack && listed.runtimeId == 9);
        assert(read(packet(-3, "", TransactionUseItemOnEntity, 0, 9, UseItemOnEntityAttack)).kind == Packet::Kind::Attack);
        // interact, with actions (not read), another transaction, another packet, cut short anywhere
        assert(read(packet(0, "", TransactionUseItemOnEntity, 0, 4242, 0)).kind == Packet::Kind::Other);
        assert(read(packet(0, "", TransactionUseItemOnEntity, 1, 4242, UseItemOnEntityAttack)).kind == Packet::Kind::Other);
        assert(read(packet(0, "", 2, 0, 1, UseItemOnEntityAttack)).kind == Packet::Kind::Other);
        std::string other = Head(PacketIds::ActorEvent); VarU(other, 1); other += char(2); VarI(other, 0);
        assert(read(other).kind == Packet::Kind::Other);
        const std::string whole = packet(0, "", TransactionUseItemOnEntity, 0, 4242, UseItemOnEntityAttack);
        for (size_t size = 0; size < whole.size() - 7; ++size) assert(ParseSent(whole.data(), size, form).kind == Packet::Kind::Other);
    }
    {   // 1.26.45 without a type, or without actions (nothing to read there)
        std::string p = Head(PacketIds::InventoryTransaction); VarI(p, 0); p += '\0'; p += '\0'; p += '\0';
        assert(ParseSent(p.data(), p.size(), AttackForm::Optional).kind == Packet::Kind::Other);
        p = Head(PacketIds::InventoryTransaction); VarI(p, 0); p += '\0'; p += '\1'; VarU(p, TransactionUseItemOnEntity); p += '\0'; VarU(p, 7); VarI(p, 1);
        const Packet r = ParseSent(p.data(), p.size(), AttackForm::Optional);
        assert(r.kind == Packet::Kind::Attack && r.runtimeId == 7);
    }
    std::printf("combo_packets: all passed\n");
}
