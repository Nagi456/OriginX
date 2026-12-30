#pragma once
// The recorded player's armour. A server tells everybody else about it with MobArmorEquipment, and you about your own with your
// armour window (120) only, so a replay has to say it for the player's stand-in. Item layout of 1.26.40 and later.
#include "ReplayWire.h"

#include <array>
#include <cstdint>
#include <string>

class ReplayArmor {
public:
    void Clear() { for (auto& p : places_) p = kNone(); known_ = false; }
    // A packet from the server (InventoryContent, InventorySlot). True when what is worn changed.
    bool Record(const std::string& packet) {
        MyClientReplayServer::In in(packet);
        const uint32_t id = static_cast<uint32_t>(in.VarU64()) & 1023;
        if ((id != 49 && id != 50) || in.VarU64() != 120 || !in.ok) return false;
        auto now = places_;
        if (id == 49) {
            const uint64_t count = in.VarU64();
            if (!in.ok || count > now.size()) return false;
            now.fill(kNone());
            for (uint64_t i = 0; i < count; ++i) if (!Item(in, now[static_cast<size_t>(i)])) return false;
        } else {
            const uint64_t place = in.VarU64();
            if (!in.ok || place >= now.size()) return false;
            if (in.U8()) { in.U8(); if (in.U8()) in.U32le(); }        // the container's name
            std::string ignored;
            if (in.U8() && !Item(in, ignored)) return false;           // a bundle's content
            if (!in.ok || !Item(in, now[static_cast<size_t>(place)])) return false;
        }
        if (now == places_) return false;
        places_ = now; known_ = true;
        return true;
    }
    // MobArmorEquipment for that player; "" while nothing was ever worn.
    std::string Packet(uint64_t runtimeId) const {
        if (!known_) return {};
        MyClientReplayServer::Out o; o.VarU64(32); o.VarU64(runtimeId);
        for (const auto& p : places_) o.Raw(p);
        return o.b;
    }

private:
    static std::string kNone() { return std::string(8, '\0'); }
    // One item, raw: id, count, aux, net id, block, extra data.
    static bool Item(MyClientReplayServer::In& in, std::string& out) {
        const size_t from = in.at;
        in.U16le(); in.U16le(); in.VarU64();
        if (in.U8()) in.VarU64();
        in.VarU64();
        const uint64_t extra = in.VarU64();
        if (!in.ok || extra > in.Left()) return false;
        in.at += static_cast<size_t>(extra);
        out.assign(in.p + from, in.at - from);
        return true;
    }
    std::array<std::string, 5> places_{kNone(), kNone(), kNone(), kNone(), kNone()};   // head, chest, legs, feet, body
    bool known_ = false;
};
