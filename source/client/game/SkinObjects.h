#pragma once
// MyClient's own view of the game's skin objects (unit 5b of leaving LeviLamina, 2026-12-08), with no SDK header:
// a player's skin (SerializedSkinRef -> ThreadOwner -> SerializedSkinImpl), its pictures (mce::Image, mce::Blob), the
// skin packet, the images handed to the doll, and the few parts of a skin's JSON model the Closet reads.
//
// Objects with the same layout in every version are small structs here. SerializedSkinImpl, whose layout differs
// between 26.51 and 26.60, is a box of its size with the fields at the offsets of the per-version table
// (Layouts.inc, MYCLIENT_SKIN_LAYOUT). tests/layout_check_skin.h checks every size and offset against the pinned SDK
// of each version.
#include "ClientInstance.h"
#include "SkinView.h"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <new>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

namespace MyClientGame::Skin {

// ---- Pictures ----

// mce::Blob: bytes freed by the function stored with them, so bytes made here are freed here (std::free) even when the
// game drops the picture, and the game's own bytes by the game's function.
inline void FreeOwnBytes(std::uint8_t* p) noexcept { std::free(p); }
struct BlobDeleter {
    void (*func)(std::uint8_t*) = &FreeOwnBytes;
    void operator()(std::uint8_t* p) const noexcept
    {
        if (p && func) func(p);
    }
};
class Blob {
public:
    using Deleter = BlobDeleter;

    Blob() noexcept = default;
    Blob(const std::uint8_t* from, std::size_t size)
    {
        if (!size) return;
        auto* buffer = static_cast<std::uint8_t*>(std::calloc(size, 1));
        if (!buffer) throw std::bad_alloc();
        if (from) std::memcpy(buffer, from, size);
        bytes.reset(buffer);
        count = size;
    }
    Blob(const Blob& other) : Blob(other.data(), other.bytes ? other.count : 0) {}
    Blob(Blob&& other) noexcept : bytes(std::move(other.bytes)), count(std::exchange(other.count, 0)) {}
    Blob& operator=(const Blob& other)
    {
        if (this != &other) {
            Blob copy(other);
            *this = std::move(copy);
        }
        return *this;
    }
    Blob& operator=(Blob&& other) noexcept
    {
        if (this != &other) {
            bytes = std::move(other.bytes);   // frees the old bytes with their own function, takes other's
            count = std::exchange(other.count, 0);
        }
        return *this;
    }

    std::uint8_t* data() noexcept { return bytes.get(); }
    const std::uint8_t* data() const noexcept { return bytes.get(); }
    std::size_t size() const noexcept { return count; }
    bool empty() const noexcept { return count == 0; }

    std::unique_ptr<std::uint8_t[], Deleter> bytes;
    std::size_t count = 0;
};

enum class ImageFormat : std::uint32_t { Unknown = 0, RGBA8Unorm = 4 };

// mce::Image (a skin's SkinImage is the same object). The member names are the game's.
struct Image {
    ImageFormat imageFormat = ImageFormat::Unknown;
    std::uint32_t mWidth = 0;
    std::uint32_t mHeight = 0;
    std::uint32_t mDepth = 1;
    std::uint8_t mUsage = 0;
    std::uint8_t mAlphaUsage = 0;
    Blob mImageBytes;
};

// SkinImages: the pictures the doll's model builder takes with a skin.
struct Images {
    const Image* mSkinImage = nullptr;
    const Image* mCapeImage = nullptr;
};

// mce::UUID
struct Uuid {
    std::uint64_t a = 0, b = 0;
    friend bool operator==(const Uuid&, const Uuid&) = default;
};

// mce::Color
struct Color {
    float r = 0, g = 0, b = 0, a = 0;
};

enum class ArmSize : std::uint8_t { Slim = 0, Wide = 1 };            // SharedTypes::persona::ArmSizeType
enum class Trusted : std::int8_t { Unset = 0, False = 1, True = 2 };  // TrustedSkinFlag

// ---- The skin's JSON model (Json::Value): read only, never built or freed here ----
struct JsonValue;
struct JsonKey {   // Json::Value::CZString
    char* cstr_ = nullptr;
};
struct JsonKeyLess {   // the map is only walked here, never searched or changed
    bool operator()(const JsonKey& l, const JsonKey& r) const { return l.cstr_ && r.cstr_ && std::strcmp(l.cstr_, r.cstr_) < 0; }
};
enum class JsonType : std::int8_t { Null = 0, Int = 1, Uint = 2, Real = 3, String = 4, Boolean = 5, Array = 6, Object = 7 };
struct JsonValue {
    union {
        std::vector<JsonValue*>* array_;
        std::map<JsonKey, JsonValue, JsonKeyLess>* map_;
        JsonKey* string_;
        std::uint64_t raw_;
    } value_{};
    JsonType type_ = JsonType::Null;

    JsonType type() const { return type_; }
    bool isNull() const { return type_ == JsonType::Null; }
    bool isString() const { return type_ == JsonType::String; }
    bool isArray() const { return type_ == JsonType::Array; }
    bool isObject() const { return type_ == JsonType::Object; }
};

// SemVersion's numbers (its two strings follow and are left alone) and MinEngineVersion around it.
struct SemNumbers {
    std::uint16_t mMajor, mMinor, mPatch;
    bool mValidVersion, mAnyVersion;
};
struct EngineVersion {
    SemNumbers sem;
    std::byte strings[16];          // pre-release and build meta (the game's packed strings)
    std::uint32_t mCommandVersion;
    std::uint16_t mMolangVersion;
};

// The lists the Closet empties (their elements are destroyed like the game's own).
struct AnimatedImage {   // AnimatedImageData
    std::uint32_t mType;
    std::uint32_t mAnimationExpression;
    Image mImage;
    float mFrames;
};
struct PersonaPiece {   // SerializedPersonaPieceHandle
    std::string mPieceId;
    std::uint32_t mPieceType;
    Uuid mPackId;
    bool mIsDefaultPiece;
    std::string mProductId;
};
struct TintColors {   // TintMapColor
    std::array<Color, 4> colors;
};
// Keyed by SharedTypes::persona::PieceType, an enum on uint32: std::hash of an enum and of its underlying integer are
// the same bytes hash, which clear() uses to find the used buckets.
using TintMap = std::unordered_map<std::uint32_t, TintColors>;

// ---- The skin object ----

// SerializedSkinImpl: a box of its size; the fields are reached through the accessors below.
class Impl {
public:
    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;

    alignas(8) std::byte raw[SkinView::ImplSize[ClientLayout::VersionIndex]];   // only its size is used
};

// Bedrock::Application::ThreadOwner<SerializedSkinImpl>: the object first, then the game's thread check.
struct Wrapper {
    Impl mObject;
};

// SerializedSkinRef: one shared_ptr to the wrapper.
struct Ref {
    std::shared_ptr<Wrapper> mSkinImpl;
};

template <class T>
T& Field(Impl& skin, const unsigned (&offsets)[5])
{
    return *reinterpret_cast<T*>(reinterpret_cast<std::byte*>(&skin) + offsets[ClientLayout::VersionIndex]);
}
template <class T>
const T& Field(const Impl& skin, const unsigned (&offsets)[5])
{
    return *reinterpret_cast<const T*>(reinterpret_cast<const std::byte*>(&skin) + offsets[ClientLayout::VersionIndex]);
}

#define MYCLIENT_SKIN_FIELD(Name, Type, Row)                                       \
    inline Type& Name(Impl& skin) { return Field<Type>(skin, SkinView::Row); }       \
    inline const Type& Name(const Impl& skin) { return Field<Type>(skin, SkinView::Row); }
MYCLIENT_SKIN_FIELD(Id, std::string, Id)
MYCLIENT_SKIN_FIELD(FullId, std::string, FullId)
MYCLIENT_SKIN_FIELD(ResourcePatch, std::string, ResourcePatch)
MYCLIENT_SKIN_FIELD(GeometryName, std::string, GeometryName)
MYCLIENT_SKIN_FIELD(SkinImage, Image, SkinImage)
MYCLIENT_SKIN_FIELD(CapeImage, Image, CapeImage)
MYCLIENT_SKIN_FIELD(AnimatedImages, std::vector<AnimatedImage>, AnimatedImages)
MYCLIENT_SKIN_FIELD(Geometry, JsonValue, Geometry)
MYCLIENT_SKIN_FIELD(MinEngineVersion, EngineVersion, EngineVersion)
MYCLIENT_SKIN_FIELD(MutableGeometry, JsonValue, MutableGeometry)
MYCLIENT_SKIN_FIELD(AnimationData, std::string, AnimationData)
MYCLIENT_SKIN_FIELD(CapeId, std::string, CapeId)
MYCLIENT_SKIN_FIELD(PersonaPieces, std::vector<PersonaPiece>, PersonaPieces)
MYCLIENT_SKIN_FIELD(ArmSizeType, ArmSize, ArmSizeType)
MYCLIENT_SKIN_FIELD(PieceTintColors, TintMap, PieceTintColors)
MYCLIENT_SKIN_FIELD(SkinColor, Color, SkinColor)
MYCLIENT_SKIN_FIELD(IsTrustedSkin, Trusted, Trusted)
MYCLIENT_SKIN_FIELD(IsPremium, bool, Premium)
MYCLIENT_SKIN_FIELD(IsPersona, bool, Persona)
MYCLIENT_SKIN_FIELD(IsPersonaCapeOnClassicSkin, bool, PersonaCape)
MYCLIENT_SKIN_FIELD(IsPrimaryUser, bool, Primary)
#undef MYCLIENT_SKIN_FIELD

// SerializedSkinImpl::mPlayFabId, before 26.60 only (nullptr where the version has none).
inline std::string* PlayFabId(Impl& skin)
{
    if constexpr (SkinView::PlayFabId[ClientLayout::VersionIndex] == SkinView::Absent) return nullptr;
    else return &Field<std::string>(skin, SkinView::PlayFabId);
}

// ---- Where skins are held ----

// Player::mSkin (std::unique_ptr<SerializedSkinRef>).
template <class PlayerType>
std::unique_ptr<Ref>& Of(PlayerType& player)
{
    return *reinterpret_cast<std::unique_ptr<Ref>*>(reinterpret_cast<std::byte*>(&player) +
                                                     SkinView::PlayerSkin[ClientLayout::VersionIndex]);
}
template <class PlayerType>
const std::unique_ptr<Ref>& Of(const PlayerType& player)
{
    return *reinterpret_cast<const std::unique_ptr<Ref>*>(reinterpret_cast<const std::byte*>(&player) +
                                                           SkinView::PlayerSkin[ClientLayout::VersionIndex]);
}

// PlayerListEntry::mSkin (a SerializedSkinRef held in the entry).
template <class Entry>
Ref& InListEntry(Entry* entry)
{
    return *reinterpret_cast<Ref*>(reinterpret_cast<std::byte*>(const_cast<std::remove_const_t<Entry>*>(entry)) +
                                   SkinView::ListEntrySkin[ClientLayout::VersionIndex]);
}

// PlayerSkinPacket (made by the game's MinecraftPackets::createPacket; fields at the same place in every version).
class Packet;
inline constexpr int PlayerSkinPacketId = 93;   // MinecraftPacketIds::PlayerSkin
inline Uuid& PacketUuid(Packet& packet) { return *reinterpret_cast<Uuid*>(reinterpret_cast<std::byte*>(&packet) + SkinView::PacketUuid[ClientLayout::VersionIndex]); }
inline Ref& PacketSkin(Packet& packet) { return *reinterpret_cast<Ref*>(reinterpret_cast<std::byte*>(&packet) + SkinView::PacketSkin[ClientLayout::VersionIndex]); }
inline const Ref& PacketSkin(const Packet& packet)
{
    return *reinterpret_cast<const Ref*>(reinterpret_cast<const std::byte*>(&packet) + SkinView::PacketSkin[ClientLayout::VersionIndex]);
}
inline std::string& PacketNewName(Packet& packet)
{
    return *reinterpret_cast<std::string*>(reinterpret_cast<std::byte*>(&packet) + SkinView::PacketNewName[ClientLayout::VersionIndex]);
}
inline std::string& PacketOldName(Packet& packet)
{
    return *reinterpret_cast<std::string*>(reinterpret_cast<std::byte*>(&packet) + SkinView::PacketOldName[ClientLayout::VersionIndex]);
}

// NetworkIdentifier: only handed on, as an empty one (all zero bytes) of its size.
class NetworkId;
inline constexpr std::size_t NetworkIdentifierSize = 176;

// ActorUniqueID
struct ActorId {
    std::int64_t rawID;
};

// PaperDollPlayerSkinInfo, the doll's answer from getSkinFromPlayer (26.45 and 26.51; 26.60 dropped both).
inline constexpr bool DollSkinFromPlayer = ClientLayout::VersionIndex < 2;
struct DollSkinInfo {
    Ref mSkin;
    const void* mDefaultSkin;
    bool mCanUseSkin;
    bool mIsLocalPlayer;
};

}  // namespace MyClientGame::Skin
