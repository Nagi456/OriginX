#pragma once

#include "../client/game/SkinObjects.h"
#include "mc/deps/core/container/Blob.h"
#include "mc/deps/core/image/Image.h"
#include "mc/deps/core/math/Color.h"
#include "mc/deps/core_graphics/helpers/TintMapColor.h"
#include "mc/deps/json/Value.h"
#include "mc/client/gui/controls/renderers/SkinImages.h"
#include "mc/network/MinecraftPacketIds.h"
#include "mc/network/NetworkIdentifier.h"
#include "mc/legacy/ActorUniqueID.h"
#if __has_include("mc/client/gui/controls/renderers/PaperDollPlayerSkinInfo.h")
#include "mc/client/gui/controls/renderers/PaperDollPlayerSkinInfo.h"
#endif
#include "mc/network/packet/PlayerSkinPacket.h"
#include "mc/platform/UUID.h"
#include "mc/resources/MinEngineVersion.h"
#include "mc/util/ThreadOwner.h"
#include "mc/world/actor/player/AnimatedImageData.h"
#include "mc/world/actor/player/Player.h"
#include "mc/world/actor/player/PlayerListEntry.h"
#include "mc/world/actor/player/SerializedPersonaPieceHandle.h"
#include "mc/world/actor/player/SerializedSkinImpl.h"
#include "mc/world/actor/player/SerializedSkinRef.h"
#include "mc/world/actor/player/TrustedSkinFlag.h"

namespace SkinLayoutCheck {
namespace Layout = MyClientGame::SkinView;
namespace Skin = MyClientGame::Skin;
using MyClientGame::ClientLayout::HeaderIndex;

#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Winvalid-offsetof"
#endif
static_assert(sizeof(SerializedSkinImpl) == Layout::ImplSize[HeaderIndex] && sizeof(Skin::Impl) == sizeof(SerializedSkinImpl));
static_assert(offsetof(SerializedSkinImpl, mId) == Layout::Id[HeaderIndex]);
static_assert(offsetof(SerializedSkinImpl, mFullId) == Layout::FullId[HeaderIndex]);
static_assert(offsetof(SerializedSkinImpl, mResourcePatch) == Layout::ResourcePatch[HeaderIndex]);
static_assert(offsetof(SerializedSkinImpl, mDefaultGeometryName) == Layout::GeometryName[HeaderIndex]);
static_assert(offsetof(SerializedSkinImpl, mSkinImage) == Layout::SkinImage[HeaderIndex]);
static_assert(offsetof(SerializedSkinImpl, mCapeImage) == Layout::CapeImage[HeaderIndex]);
static_assert(offsetof(SerializedSkinImpl, mSkinAnimatedImages) == Layout::AnimatedImages[HeaderIndex]);
static_assert(offsetof(SerializedSkinImpl, mGeometryData) == Layout::Geometry[HeaderIndex]);
static_assert(offsetof(SerializedSkinImpl, mGeometryDataMinEngineVersion) == Layout::EngineVersion[HeaderIndex]);
static_assert(offsetof(SerializedSkinImpl, mGeometryDataMutable) == Layout::MutableGeometry[HeaderIndex]);
static_assert(offsetof(SerializedSkinImpl, mAnimationData) == Layout::AnimationData[HeaderIndex]);
static_assert(offsetof(SerializedSkinImpl, mCapeId) == Layout::CapeId[HeaderIndex]);
static_assert(offsetof(SerializedSkinImpl, mPersonaPieces) == Layout::PersonaPieces[HeaderIndex]);
static_assert(offsetof(SerializedSkinImpl, mArmSizeType) == Layout::ArmSizeType[HeaderIndex]);
static_assert(offsetof(SerializedSkinImpl, mPieceTintColors) == Layout::PieceTintColors[HeaderIndex]);
static_assert(offsetof(SerializedSkinImpl, mSkinColor) == Layout::SkinColor[HeaderIndex]);
static_assert(offsetof(SerializedSkinImpl, mIsTrustedSkin) == Layout::Trusted[HeaderIndex]);
static_assert(offsetof(SerializedSkinImpl, mIsPremium) == Layout::Premium[HeaderIndex]);
static_assert(offsetof(SerializedSkinImpl, mIsPersona) == Layout::Persona[HeaderIndex]);
static_assert(offsetof(SerializedSkinImpl, mIsPersonaCapeOnClassicSkin) == Layout::PersonaCape[HeaderIndex]);
static_assert(offsetof(SerializedSkinImpl, mIsPrimaryUser) == Layout::Primary[HeaderIndex]);
static_assert(offsetof(SerializedSkinImpl, mOverridesPlayerAppearance) == Layout::Overrides[HeaderIndex]);
static_assert(offsetof(SerializedSkinImpl, mProfileHash) == Layout::ProfileHash[HeaderIndex]);
template <class Impl>
constexpr unsigned PlayFabOffset()
{
    if constexpr (requires { &Impl::mPlayFabId; }) return offsetof(Impl, mPlayFabId);
    else return Layout::Absent;
}
static_assert(PlayFabOffset<SerializedSkinImpl>() == Layout::PlayFabId[HeaderIndex]);

// The field types behind the accessors.
static_assert(sizeof(SerializedSkinImpl::mSkinImage) == sizeof(Skin::Image));
static_assert(sizeof(SerializedSkinImpl::mSkinAnimatedImages) == sizeof(std::vector<Skin::AnimatedImage>));
static_assert(sizeof(SerializedSkinImpl::mGeometryData) == sizeof(Skin::JsonValue));
static_assert(sizeof(SerializedSkinImpl::mGeometryDataMinEngineVersion) == sizeof(Skin::EngineVersion));
static_assert(sizeof(SerializedSkinImpl::mPersonaPieces) == sizeof(std::vector<Skin::PersonaPiece>));
static_assert(sizeof(SerializedSkinImpl::mArmSizeType) == sizeof(Skin::ArmSize));
static_assert(sizeof(SerializedSkinImpl::mPieceTintColors) == sizeof(Skin::TintMap));
static_assert(sizeof(SerializedSkinImpl::mSkinColor) == sizeof(Skin::Color));
static_assert(sizeof(SerializedSkinImpl::mIsTrustedSkin) == sizeof(Skin::Trusted));
static_assert(static_cast<int>(SharedTypes::persona::ArmSizeType::Slim) == static_cast<int>(Skin::ArmSize::Slim));
static_assert(static_cast<int>(SharedTypes::persona::ArmSizeType::Wide) == static_cast<int>(Skin::ArmSize::Wide));
static_assert(static_cast<int>(TrustedSkinFlag::True) == static_cast<int>(Skin::Trusted::True));

// Pictures.
static_assert(sizeof(mce::Blob) == sizeof(Skin::Blob) && alignof(mce::Blob) == alignof(Skin::Blob));
static_assert(sizeof(mce::Blob::pointer_type) == sizeof(Skin::Blob::bytes));
static_assert(sizeof(mce::Blob::Deleter) == sizeof(Skin::Blob::Deleter));
static_assert(sizeof(mce::Image) == sizeof(Skin::Image) && sizeof(SkinImage) == sizeof(Skin::Image));
static_assert(offsetof(mce::Image, imageFormat) == offsetof(Skin::Image, imageFormat));
static_assert(offsetof(mce::Image, mWidth) == offsetof(Skin::Image, mWidth));
static_assert(offsetof(mce::Image, mHeight) == offsetof(Skin::Image, mHeight));
static_assert(offsetof(mce::Image, mDepth) == offsetof(Skin::Image, mDepth));
static_assert(offsetof(mce::Image, mUsage) == offsetof(Skin::Image, mUsage) && sizeof(mce::ImageUsage) == 1);
static_assert(offsetof(mce::Image, mAlphaUsage) == offsetof(Skin::Image, mAlphaUsage) && sizeof(mce::AlphaUsage) == 1);
static_assert(offsetof(mce::Image, mImageBytes) == offsetof(Skin::Image, mImageBytes));
static_assert(static_cast<unsigned>(mce::ImageFormat::RGBA8Unorm) == static_cast<unsigned>(Skin::ImageFormat::RGBA8Unorm));
static_assert(sizeof(mce::ImageFormat) == sizeof(Skin::ImageFormat));
static_assert(sizeof(SkinImages) == sizeof(Skin::Images));
static_assert(offsetof(SkinImages, mSkinImage) == offsetof(Skin::Images, mSkinImage));
static_assert(offsetof(SkinImages, mCapeImage) == offsetof(Skin::Images, mCapeImage));
static_assert(sizeof(mce::UUID) == sizeof(Skin::Uuid) && offsetof(mce::UUID, a) == 0 && offsetof(mce::UUID, b) == 8);
static_assert(sizeof(mce::Color) == sizeof(Skin::Color) && offsetof(mce::Color, r) == 0 && offsetof(mce::Color, a) == 12);

// The lists the Closet empties: same element sizes and members.
static_assert(sizeof(AnimatedImageData) == sizeof(Skin::AnimatedImage) && alignof(AnimatedImageData) == alignof(Skin::AnimatedImage));
static_assert(offsetof(AnimatedImageData, mImage) == offsetof(Skin::AnimatedImage, mImage));
static_assert(offsetof(AnimatedImageData, mFrames) == offsetof(Skin::AnimatedImage, mFrames));
static_assert(sizeof(SerializedPersonaPieceHandle) == sizeof(Skin::PersonaPiece));
static_assert(offsetof(SerializedPersonaPieceHandle, mPieceId) == offsetof(Skin::PersonaPiece, mPieceId));
static_assert(offsetof(SerializedPersonaPieceHandle, mPackId) == offsetof(Skin::PersonaPiece, mPackId));
static_assert(offsetof(SerializedPersonaPieceHandle, mProductId) == offsetof(Skin::PersonaPiece, mProductId));
static_assert(sizeof(TintMapColor) == sizeof(Skin::TintColors) && alignof(TintMapColor) == alignof(Skin::TintColors));
using SdkTintMap = std::remove_cvref_t<decltype(std::declval<SerializedSkinImpl&>().mPieceTintColors.get())>;
static_assert(sizeof(SdkTintMap::key_type) == sizeof(Skin::TintMap::key_type));
static_assert(sizeof(SdkTintMap::value_type) == sizeof(Skin::TintMap::value_type));
static_assert(alignof(SdkTintMap::value_type) == alignof(Skin::TintMap::value_type));

// The JSON model, read only.
static_assert(sizeof(Json::Value) == sizeof(Skin::JsonValue) && alignof(Json::Value) == alignof(Skin::JsonValue));
static_assert(offsetof(Json::Value, value_) == offsetof(Skin::JsonValue, value_));
static_assert(offsetof(Json::Value, type_) == offsetof(Skin::JsonValue, type_) && sizeof(Json::ValueType) == sizeof(Skin::JsonType));
static_assert(static_cast<int>(Json::ValueType::ObjectValue) == static_cast<int>(Skin::JsonType::Object));
static_assert(static_cast<int>(Json::ValueType::ArrayValue) == static_cast<int>(Skin::JsonType::Array));
static_assert(static_cast<int>(Json::ValueType::StringValue) == static_cast<int>(Skin::JsonType::String));
static_assert(sizeof(Json::Value::CZString) == sizeof(Skin::JsonKey));
static_assert(sizeof(Json::Value::ObjectValues) == sizeof(std::map<Skin::JsonKey, Skin::JsonValue, Skin::JsonKeyLess>));
static_assert(sizeof(Json::Value::ObjectValues::value_type) == sizeof(std::pair<const Skin::JsonKey, Skin::JsonValue>));
static_assert(sizeof(Json::Value::ArrayValues) == sizeof(std::vector<Skin::JsonValue*>));
static_assert(sizeof(MinEngineVersion) == sizeof(Skin::EngineVersion));
static_assert(offsetof(MinEngineVersion, mSemVersion) == offsetof(Skin::EngineVersion, sem));
static_assert(offsetof(MinEngineVersion, mCommandVersion) == offsetof(Skin::EngineVersion, mCommandVersion));
static_assert(offsetof(MinEngineVersion, mMolangVersion) == offsetof(Skin::EngineVersion, mMolangVersion));
static_assert(sizeof(CurrentCmdVersion) == sizeof(Skin::EngineVersion::mCommandVersion) && sizeof(MolangVersion) == sizeof(Skin::EngineVersion::mMolangVersion));
static_assert(sizeof(SharedTypes::persona::PieceType) == sizeof(Skin::TintMap::key_type) && std::is_enum_v<SdkTintMap::key_type>);
static_assert(sizeof(SemVersion) == sizeof(Skin::SemNumbers) + sizeof(Skin::EngineVersion::strings));
static_assert(offsetof(SemVersion, mMajor) == offsetof(Skin::SemNumbers, mMajor));
static_assert(offsetof(SemVersion, mPatch) == offsetof(Skin::SemNumbers, mPatch));
static_assert(offsetof(SemVersion, mAnyVersion) == offsetof(Skin::SemNumbers, mAnyVersion));

// The skin object and where it is held.
using SdkWrapper = SerializedSkinRef::SerializedSkinWrapper;
static_assert(offsetof(SdkWrapper, mObject) == offsetof(Skin::Wrapper, mObject));
static_assert(sizeof(SdkWrapper) == Layout::WrapperSize[HeaderIndex] && sizeof(Skin::Wrapper) <= sizeof(SdkWrapper));
static_assert(sizeof(SerializedSkinRef) == sizeof(Skin::Ref) && offsetof(SerializedSkinRef, mSkinImpl) == offsetof(Skin::Ref, mSkinImpl));
static_assert(offsetof(Player, mSkin) == Layout::PlayerSkin[HeaderIndex] && sizeof(Player::mSkin) == sizeof(std::unique_ptr<Skin::Ref>));
static_assert(offsetof(PlayerListEntry, mSkin) == Layout::ListEntrySkin[HeaderIndex] && sizeof(PlayerListEntry::mSkin) == sizeof(Skin::Ref));
static_assert(offsetof(PlayerSkinPacket, mUUID) == Layout::PacketUuid[HeaderIndex]);
static_assert(offsetof(PlayerSkinPacket, mSkin) == Layout::PacketSkin[HeaderIndex] && sizeof(PlayerSkinPacket::mSkin) == sizeof(Skin::Ref));
static_assert(offsetof(PlayerSkinPacket, mLocalizedNewSkinName) == Layout::PacketNewName[HeaderIndex]);
static_assert(offsetof(PlayerSkinPacket, mLocalizedOldSkinName) == Layout::PacketOldName[HeaderIndex]);
static_assert(static_cast<int>(MinecraftPacketIds::PlayerSkin) == Skin::PlayerSkinPacketId);
static_assert(sizeof(NetworkIdentifier) == Skin::NetworkIdentifierSize && alignof(NetworkIdentifier) <= 8);
static_assert(sizeof(ActorUniqueID) == sizeof(Skin::ActorId));
static_assert(sizeof(MinecraftPacketIds) == sizeof(int));
#if __has_include("mc/client/gui/controls/renderers/PaperDollPlayerSkinInfo.h")
static_assert(Skin::DollSkinFromPlayer);
static_assert(sizeof(PaperDollPlayerSkinInfo) == sizeof(Skin::DollSkinInfo));
static_assert(offsetof(PaperDollPlayerSkinInfo, mSkin) == offsetof(Skin::DollSkinInfo, mSkin));
static_assert(sizeof(std::optional<PaperDollPlayerSkinInfo>) == sizeof(std::optional<Skin::DollSkinInfo>));
#else
static_assert(!Skin::DollSkinFromPlayer);
#endif
#ifdef __clang__
#pragma clang diagnostic pop
#endif
}  // namespace SkinLayoutCheck
