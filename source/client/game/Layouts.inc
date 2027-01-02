#ifdef MYCLIENT_GAME_MODE_LAYOUT
MYCLIENT_GAME_MODE_LAYOUT(PlayerOffset, 8, 8, 8, 8, 8)
// Player::mGameMode; GameMode::mDestroyBlockPos, mDestroyProgress (Block Details; the games' own code, 2026-12-26)
MYCLIENT_GAME_MODE_LAYOUT(PlayerGameMode, 0xaa0, 0xaa0, 0xac8, 0xac8, 0xae0)
MYCLIENT_GAME_MODE_LAYOUT(MiningPos, 0x10, 0x10, 0x10, 0x10, 0x10)
MYCLIENT_GAME_MODE_LAYOUT(MiningProgress, 0x24, 0x24, 0x24, 0x24, 0x24)
#endif

#ifdef MYCLIENT_DOLL_LAYOUT
// Columns: 26.45.1, 26.51.1, 26.60.5, 26.62.1, 26.70.3.
// The 26.51 renderer/animation slots and readiness fields agree with the native
// _update path. 26.45 retains its native dirty slot without an animation query.
MYCLIENT_DOLL_LAYOUT(RendererSize, 0x190, 0x190, 0x1e8, 0x1e8, 0x200)
MYCLIENT_DOLL_LAYOUT(SelectedSkin, 0x18, 0x18, 0x18, 0x18, 0x18)
MYCLIENT_DOLL_LAYOUT(SkinByName, 0x19, 0x19, 0x19, 0x19, 0x19)
MYCLIENT_DOLL_LAYOUT(UseUuid, 0x1a, 0x1a, Absent, Absent, Absent)
MYCLIENT_DOLL_LAYOUT(SkinName, 0x38, 0x38, 0x38, 0x38, 0x38)
MYCLIENT_DOLL_LAYOUT(WaitForSkin, 0x7c, 0x7c, 0xcc, 0xcc, 0xe4)
MYCLIENT_DOLL_LAYOUT(MarkPlayerDirty, 0x7d, 0x7d, 0xcd, 0xcd, 0xe5)
MYCLIENT_DOLL_LAYOUT(Animation, 0x100, 0x100, 0x150, 0x150, 0x168)
// Unit 5b: the build cache and the removal callback the Closet resets.
MYCLIENT_DOLL_LAYOUT(SkinIndex, 0x78, 0x78, 0xc8, 0xc8, 0xe0)
MYCLIENT_DOLL_LAYOUT(RemoveSkin, 0x80, 0x80, 0xd0, 0xd0, 0xe8)
MYCLIENT_DOLL_LAYOUT(SkinLastUpdated, 0x148, 0x148, 0x198, 0x198, 0x1b0)
MYCLIENT_DOLL_LAYOUT(ContextMarkDirtySlot, 10, 11, 9, 9, 9)
MYCLIENT_DOLL_LAYOUT(ContextAnimationReadySlot, Absent, 10, Absent, Absent, Absent)
MYCLIENT_DOLL_LAYOUT(AnimationSetDirtySlot, 5, 5, 5, 5, 5)
#endif

#ifdef MYCLIENT_CLIENT_LAYOUT
// ClientInstance primary vtable slots.
// Columns: 26.45.1, 26.51.1, 26.60.5, 26.62.1, 26.70.3.
// SDK IClientInstance virtual indices from Clang's MSVC ABI layout. 26.45.1
// preserves the existing binary-checked dispatch, including the scene getter.
MYCLIENT_CLIENT_LAYOUT(ResourcePackRepository, 94, 95, 93, 93, 72)
MYCLIENT_CLIENT_LAYOUT(ResourcePackManager, 95, 96, 94, 94, 73)
MYCLIENT_CLIENT_LAYOUT(TopScreenName, 135, 136, 134, 134, 113)
MYCLIENT_CLIENT_LAYOUT(InWorldWithoutMenu, 157, 158, 156, 156, 133)
MYCLIENT_CLIENT_LAYOUT(InRealm, 159, 160, 158, 158, 135)
MYCLIENT_CLIENT_LAYOUT(Options, 174, 175, 173, 173, 149)
MYCLIENT_CLIENT_LAYOUT(ConstOptions, 173, 174, 172, 172, 148)
MYCLIENT_CLIENT_LAYOUT(UpdateChunkRadius, 196, 197, 195, 195, Absent)
MYCLIENT_CLIENT_LAYOUT(LevelRenderer, 186, 187, 185, 185, 161)
MYCLIENT_CLIENT_LAYOUT(ShaderColor, 204, 205, 203, 203, 178)
MYCLIENT_CLIENT_LAYOUT(GuiData, 217, 218, 216, 216, 190)
MYCLIENT_CLIENT_LAYOUT(SceneStack, 239, 239, 236, 236, 210)
MYCLIENT_CLIENT_LAYOUT(UIRouter, 240, 241, 238, 238, 212)
MYCLIENT_CLIENT_LAYOUT(PacketSender, 292, 293, 290, 290, 264)
MYCLIENT_CLIENT_LAYOUT(LocalPlayer, 31, 31, 30, 30, 13)
MYCLIENT_CLIENT_LAYOUT(GameConnectionInfo, 11, 11, 10, 10, 2)
MYCLIENT_CLIENT_LAYOUT(RequestLeaveGame, 15, 15, 14, 14, 6)
#endif

#ifdef MYCLIENT_MAP_LAYOUT
// Columns: 26.45.1, 26.51.1, 26.60.5, 26.62.1, 26.70.3. The same SDK borrowing
// as before applies to game objects and the virtual calls used by the map.
MYCLIENT_MAP_LAYOUT(ClientRegionSlot, 30, 30, 29, 29, 12)
MYCLIENT_MAP_LAYOUT(ClientGameSlot, 79, 79, 78, 78, 57)
MYCLIENT_MAP_LAYOUT(InServerSlot, 101, 101, 101, 101, 101)
MYCLIENT_MAP_LAYOUT(LevelDataSlot, 173, 173, 173, 173, 174)
MYCLIENT_MAP_LAYOUT(LevelIdSlot, 277, 277, 277, 277, 278)
MYCLIENT_MAP_LAYOUT(BlockSlot, 2, 2, 2, 2, 2)
// 26.70.3 BlockSource: a slot is inserted at 22 (getBlock 2 stays); from the Layout probe, docs/version-update.md.
MYCLIENT_MAP_LAYOUT(MinHeightSlot, 35, 35, 35, 35, 36)
MYCLIENT_MAP_LAYOUT(AboveTopSolidBlockSlot, 47, 47, 47, 47, 48)
MYCLIENT_MAP_LAYOUT(ClipSlot, 51, 51, 51, 51, 52)   // IBlockSource::clip(Vec3, Vec3, bool, ShapeType, ...)
MYCLIENT_MAP_LAYOUT(SourceDimension, 0x30, 0x30, 0x30, 0x30, 0x30)
MYCLIENT_MAP_LAYOUT(DimensionId, 0x1a0, 0x1a0, 0x1a0, 0x1a0, 0x1a0)
MYCLIENT_MAP_LAYOUT(LevelDataName, 0x2a8, 0x2a8, 0x2b0, 0x2b0, 0x2b0)
MYCLIENT_MAP_LAYOUT(ActorCategories, 0x210, 0x210, 0x238, 0x238, 0x240)
MYCLIENT_MAP_LAYOUT(ActorComponents, 0x218, 0x218, 0x240, 0x240, 0x248)
MYCLIENT_MAP_LAYOUT(StateVector, 0, 0, 0, 0, 0)
MYCLIENT_MAP_LAYOUT(Rotation, 0x10, 0x10, 0x10, 0x10, 0x10)
MYCLIENT_MAP_LAYOUT(StatePosition, 0, 0, 0, 0, 0)
MYCLIENT_MAP_LAYOUT(RotationAngles, 0, 0, 0, 0, 0)
MYCLIENT_MAP_LAYOUT(BlockType, 0x68, 0x68, 0x68, 0x68, 0x68)
// BlockColor 0 on 26.70.3: BlockType changed there and the colour is found from known blocks (MapColorFinder.h).
MYCLIENT_MAP_LAYOUT(BlockColor, 0x168, 0x168, 0x168, 0x168, 0)
MYCLIENT_MAP_LAYOUT(BlockNames, 0x90, 0x90, 0x90, 0x90, 0x90)
MYCLIENT_MAP_LAYOUT(BlockFullName, 0x50, 0x50, 0x50, 0x50, 0x50)
MYCLIENT_MAP_LAYOUT(BiomeHash, 0x190, 0x190, 0x190, 0x190, 0x190)
MYCLIENT_MAP_LAYOUT(HashString, 8, 8, 8, 8, 8)
MYCLIENT_MAP_LAYOUT(InvisibleSlot, 31, 31, 31, 31, 31)
// Connected Glass (GlassFaces.cpp): BlockTessellator::mRegion; TextureUVCoordinateSet: _u0, _v0, _u1, _v1
MYCLIENT_MAP_LAYOUT(TessellatorRegion, 8, 8, 8, 8, 8)
MYCLIENT_MAP_LAYOUT(FacePictureRect, 4, 4, 4, 4, 4)
// Unit 4d-2 (FeatureAdapter.cpp's replay camera, FOV, Hit Effect, Block Animation)
MYCLIENT_MAP_LAYOUT(StatePrevious, 12, 12, 12, 12, 12)       // StateVectorComponent::mPosPrev
MYCLIENT_MAP_LAYOUT(StateDelta, 24, 24, 24, 24, 24)          // StateVectorComponent::mPosDelta
MYCLIENT_MAP_LAYOUT(RotationPrevious, 8, 8, 8, 8, 8)        // ActorRotationComponent::mRotPrev
MYCLIENT_MAP_LAYOUT(ActorLevel, 472, 472, 512, 512, 512)      // Actor::mLevel (an ILevel*; Actor::getLevel reads it)
MYCLIENT_MAP_LAYOUT(SpawnParticleEffectSlot, 122, 122, 122, 122, 123)   // ILevel::spawnParticleEffect
MYCLIENT_MAP_LAYOUT(AddParticleSlot, 253, 253, 253, 253, 254)           // ILevel::addParticle
MYCLIENT_MAP_LAYOUT(AddTerrainParticleSlot, 255, 255, 255, 255, 256)    // ILevel::addTerrainParticleEffect
#endif

#ifdef MYCLIENT_GUI_LAYOUT
// GUI layouts from the pinned 26.51.1 and 26.60.5 SDKs. The other builds
// use these same SDK layouts as declared by their lock files.
// Columns: 26.45.1, 26.51.1, 26.60.5, 26.62.1, 26.70.3.
// 26.70.3's column: the list and its texts were read from the code that puts a message in it (0x1C0C0C0; 26.71.1
// 0x1C310E0). The title, tip and popup rows are still 26.62's and are NOT checked there (only 26.51.1 reads them).
MYCLIENT_GUI_LAYOUT(Messages, 0x150, 0x150, 0x150, 0x150, 0x178)
MYCLIENT_GUI_LAYOUT(MessageSize, 0x110, 0x110, 0x110, 0x110, 0x118)
MYCLIENT_GUI_LAYOUT(FullString, 0x90, 0x90, 0x90, 0x90, 0x90)
MYCLIENT_GUI_LAYOUT(FilteredFullString, 0xB0, 0xB0, 0xB0, 0xB0, 0xB0)
MYCLIENT_GUI_LAYOUT(TitleMessageField, 0x350, 0x350, 0x350, 0x350, 0x350)
MYCLIENT_GUI_LAYOUT(TipText, 0x4B0, 0x4B0, 0x4B0, 0x4B0, 0x4B0)
MYCLIENT_GUI_LAYOUT(PopupText, 0xC0, 0xC0, 0xC0, 0xC0, 0xC0)
MYCLIENT_GUI_LAYOUT(TitleText, 0, 0, 0, 0, 0)
MYCLIENT_GUI_LAYOUT(SubtitleText, 0x48, 0x48, 0x48, 0x48, 0x48)
MYCLIENT_GUI_LAYOUT(ActionBarText, 0xA0, 0xA0, 0xA0, 0xA0, 0xA0)
#endif

#ifdef MYCLIENT_PARTY_LAYOUT
// Columns: 26.45.1, 26.51.1, 26.60.5, 26.62.1, 26.70.3.
// The two borrowed SDK builds retain their matching declaration layouts.
MYCLIENT_PARTY_LAYOUT(ConnectionSize, 0x310, 0x310, 0x2f0, 0x2f0, 0x308)
MYCLIENT_PARTY_LAYOUT(PlayerName, 0xbc0, 0xbc0, 0xbe8, 0xbe8, 0xc00)
MYCLIENT_PARTY_LAYOUT(CommandVersion, 52, 52, 55, 55, 55)
MYCLIENT_PARTY_LAYOUT(PlayerIsAlive, 46, 46, 46, 46, 46)
MYCLIENT_PARTY_LAYOUT(PlayerXuid, 231, 231, 231, 231, 231)
MYCLIENT_PARTY_LAYOUT(HandlerClientByVersion, 0x58, 0x58, 0x58, 0x58, 0x60)
MYCLIENT_PARTY_LAYOUT(ConnectionTypeByVersion, 0, 0, 0, 0, 0)
MYCLIENT_PARTY_LAYOUT(ConnectionTransportByVersion, 4, 4, 4, 4, 4)
MYCLIENT_PARTY_LAYOUT(ConnectionIpByVersion, 8, 8, 8, 8, 0x20)
MYCLIENT_PARTY_LAYOUT(ConnectionUrlByVersion, 0x28, 0x28, 0x28, 0x28, 0x40)
MYCLIENT_PARTY_LAYOUT(ConnectionPortByVersion, 0x8c, 0x8c, 0x8c, 0x8c, 0xa4)
MYCLIENT_PARTY_LAYOUT(TextLocalizeByVersion, 0x30, 0x30, 0x30, 0x30, 0x30)
MYCLIENT_PARTY_LAYOUT(TextXuidByVersion, 0x38, 0x38, 0x38, 0x38, 0x38)
MYCLIENT_PARTY_LAYOUT(TextPlatformByVersion, 0x58, 0x58, 0x58, 0x58, 0x58)
MYCLIENT_PARTY_LAYOUT(TextFilteredByVersion, 0x78, 0x78, 0x78, 0x78, 0x78)
MYCLIENT_PARTY_LAYOUT(TextBodyByVersion, 0xa0, 0xa0, 0xa0, 0xa0, 0xa0)
MYCLIENT_PARTY_LAYOUT(TextBodyTagByVersion, 0xe8, 0xe8, 0xe8, 0xe8, 0xe8)
MYCLIENT_PARTY_LAYOUT(BodyFirstStringByVersion, 8, 8, 8, 8, 8)
MYCLIENT_PARTY_LAYOUT(BodySecondMemberByVersion, 0x28, 0x28, 0x28, 0x28, 0x28)
MYCLIENT_PARTY_LAYOUT(CommandTextByVersion, 0x30, 0x30, 0x30, 0x30, 0x30)
MYCLIENT_PARTY_LAYOUT(CommandOriginByVersion, 0x50, 0x50, 0x50, 0x50, 0x50)
MYCLIENT_PARTY_LAYOUT(CommandUuidByVersion, 0x58, 0x58, 0x58, 0x58, 0x58)
MYCLIENT_PARTY_LAYOUT(CommandRequestIdByVersion, 0x68, 0x68, 0x68, 0x68, 0x68)
MYCLIENT_PARTY_LAYOUT(CommandPlayerIdByVersion, 0x88, 0x88, 0x88, 0x88, 0x88)
MYCLIENT_PARTY_LAYOUT(CommandVersionFieldByVersion, 0x90, 0x90, 0x90, 0x90, 0x90)
MYCLIENT_PARTY_LAYOUT(CommandInternalByVersion, 0x94, 0x94, 0x94, 0x94, 0x94)
MYCLIENT_PARTY_LAYOUT(SenderInitializedByVersion, 1, 1, 1, 1, 1)
MYCLIENT_PARTY_LAYOUT(SenderSendToServerByVersion, 4, 4, 4, 4, 4)
MYCLIENT_PARTY_LAYOUT(TextPacketSize, 0xf8, 0xf8, 0xf8, 0xf8, 0xf8)
MYCLIENT_PARTY_LAYOUT(CommandPacketSize, 0xa0, 0xa0, 0xa0, 0xa0, 0xa0)
#endif

#ifdef MYCLIENT_SCORE_LAYOUT
MYCLIENT_SCORE_LAYOUT(DisplayObjectiveField, 0, 0, 0, 0, 0)
MYCLIENT_SCORE_LAYOUT(ObjectiveName, 0x58, 0x58, 0x58, 0x58, 0x58)
MYCLIENT_SCORE_LAYOUT(ObjectiveDisplayName, 0x78, 0x78, 0x78, 0x78, 0x78)
MYCLIENT_SCORE_LAYOUT(ObjectiveScores, 0x18, 0x18, 0x18, 0x18, 0x18)
MYCLIENT_SCORE_LAYOUT(IdentityName, 0x28, 0x28, 0x28, 0x28, 0x28)
MYCLIENT_SCORE_LAYOUT(IdentityType, 0x48, 0x48, 0x48, 0x48, 0x48)
#endif

#ifdef MYCLIENT_LEVEL_LAYOUT
// Slots are compared to the pinned ILevel SDK by layout_check.
MYCLIENT_LEVEL_LAYOUT(PlayerListName, 0x18, 0x18, 0x18, 0x18, 0x18)
MYCLIENT_LEVEL_LAYOUT(PlayerListUuid, 0x8, 0x8, 0x8, 0x8, 0x8)
MYCLIENT_LEVEL_LAYOUT(PlayerListXuid, 0x38, 0x38, 0x38, 0x38, 0x38)
MYCLIENT_LEVEL_LAYOUT(PlayerListSlot, 319, 319, 319, 319, 319)
MYCLIENT_LEVEL_LAYOUT(ScoreboardSlot, 363, 363, 363, 363, 363)
MYCLIENT_LEVEL_LAYOUT(HitResultSlot, 335, 335, 335, 335, 335)
MYCLIENT_LEVEL_LAYOUT(TimeSlot, 132, 132, 132, 132, 133)
MYCLIENT_LEVEL_LAYOUT(RuntimeActorsSlot, 325, 325, 325, 325, 325)
// The player list's value (PlayerListEntry): only its size is used; the map is read, never changed (unit 5c).
MYCLIENT_LEVEL_LAYOUT(PlayerListEntrySize, 168, 168, 200, 200, 200)
#endif

#ifdef MYCLIENT_INVENTORY_LAYOUT
// Columns: 26.45.1, 26.51.1, 26.60.5, 26.62.1, 26.70.3.
// Layout checks compare both pinned SDK families before linking.
MYCLIENT_INVENTORY_LAYOUT(StackItem, 0x8, 0x8, 0x8, 0x8, 0x8)
MYCLIENT_INVENTORY_LAYOUT(StackUserData, 0x10, 0x10, 0x10, 0x10, 0x10)
MYCLIENT_INVENTORY_LAYOUT(StackAux, 0x20, 0x20, 0x20, 0x20, 0x20)
MYCLIENT_INVENTORY_LAYOUT(StackCount, 0x22, 0x22, 0x22, 0x22, 0x22)
MYCLIENT_INVENTORY_LAYOUT(ItemMaxStackSize, 0xA8, 0xA8, 0xA8, 0xA8, 0xA8)
MYCLIENT_INVENTORY_LAYOUT(Manager, 0x5A0, 0x5A0, 0x5C8, 0x5C8, 0x5E0)
MYCLIENT_INVENTORY_LAYOUT(Models, 0xC8, 0xC8, 0xC8, 0xC8, 0xC8)
MYCLIENT_INVENTORY_LAYOUT(ShowHoverText, 0x10C0, 0x10C0, 0x10C0, 0x10C0, 0x10C0)
MYCLIENT_INVENTORY_LAYOUT(GuiScale, 0x5C, 0x5C, 0x5C, 0x5C, 0x5C)
MYCLIENT_INVENTORY_LAYOUT(InventorySize, 20, 20, 20, 20, 20)
MYCLIENT_INVENTORY_LAYOUT(InventoryItem, 7, 7, 7, 7, 7)
MYCLIENT_INVENTORY_LAYOUT(ModelSize, 4, 4, 4, 4, 4)
MYCLIENT_INVENTORY_LAYOUT(ModelItem, 8, 8, 8, 8, 8)
// 26.70.3 Item: slot 31 is gone, so 33..92 move down by one (bodies compared, docs/version-update.md).
MYCLIENT_INVENTORY_LAYOUT(ItemDescription, 92, 92, 92, 92, 91)
MYCLIENT_INVENTORY_LAYOUT(ItemMaxDamage, 36, 36, 36, 36, 35)
#endif

#ifdef MYCLIENT_HIT_LAYOUT
MYCLIENT_HIT_LAYOUT(TypeOffset, 0x18, 0x18, 0x18, 0x18, 0x18)
MYCLIENT_HIT_LAYOUT(FacingOffset, 0x1c, 0x1c, 0x1c, 0x1c, 0x1c)
MYCLIENT_HIT_LAYOUT(BlockOffset, 0x20, 0x20, 0x20, 0x20, 0x20)
MYCLIENT_HIT_LAYOUT(ResultSize, 136, 136, 136, 136, 136)
MYCLIENT_HIT_LAYOUT(EntityOffset, 0x38, 0x38, 0x38, 0x38, 0x38)   // WeakEntityRef: std::weak_ptr<EntityRegistry>, EntityId
#endif

#ifdef MYCLIENT_LOOK_LAYOUT
// Block Details and the Debug Menu (MyClientData.cpp SampleLook / SampleDebug).
// Columns: 26.45.1, 26.51.1, 26.60.5, 26.62.1, 26.70.3.
MYCLIENT_LOOK_LAYOUT(TypeDescriptionId, 0x8, 0x8, 0x8, 0x8, 0x8)
MYCLIENT_LOOK_LAYOUT(TypeTags, 0x1A0, 0x1A0, 0x1A0, 0x1A0, 0x1A0)
MYCLIENT_LOOK_LAYOUT(BlockTags, 0xD8, 0xD8, 0xD8, 0xD8, 0xD8)
// BlockType's bool bit-fields start after mRenderLayer (0x162); mRequiresCorrectToolForDrops is the 19th (bit 18).
MYCLIENT_LOOK_LAYOUT(TypeRenderLayer, 0x162, 0x162, 0x162, 0x162, 0x162)
MYCLIENT_LOOK_LAYOUT(TypeLightBlock, 0x166, 0x166, 0x166, 0x166, 0x166)
MYCLIENT_LOOK_LAYOUT(RequiresToolBit, 18, 18, 18, 18, 18)
// mIsOpaqueFullBlock is the 13th (bit 12) in every SDK header (counted 2026-12-20): a full, non-see-through block.
MYCLIENT_LOOK_LAYOUT(OpaqueFullBlockBit, 12, 12, 12, 12, 12)
MYCLIENT_LOOK_LAYOUT(HashedStringSize, 0x30, 0x30, 0x30, 0x30, 0x30)
MYCLIENT_LOOK_LAYOUT(CanDestroySpecialSlot, 33, 33, 33, 33, 32)
#endif

#ifdef MYCLIENT_SKIN_LAYOUT
// SerializedSkinImpl fields from the two pinned SDK families.
// Columns: 26.45.1, 26.51.1, 26.60.5, 26.62.1, 26.70.3.
MYCLIENT_SKIN_LAYOUT(ImplSize, 0x230, 0x230, 0x210, 0x210, 0x210)
MYCLIENT_SKIN_LAYOUT(Id, 0x0, 0x0, 0x0, 0x0, 0x0)
MYCLIENT_SKIN_LAYOUT(FullId, 0x40, 0x40, 0x20, 0x20, 0x20)
MYCLIENT_SKIN_LAYOUT(ResourcePatch, 0x60, 0x60, 0x40, 0x40, 0x40)
MYCLIENT_SKIN_LAYOUT(GeometryName, 0x80, 0x80, 0x60, 0x60, 0x60)
MYCLIENT_SKIN_LAYOUT(SkinImage, 0xa0, 0xa0, 0x80, 0x80, 0x80)
MYCLIENT_SKIN_LAYOUT(CapeImage, 0xd0, 0xd0, 0xb0, 0xb0, 0xb0)
MYCLIENT_SKIN_LAYOUT(AnimatedImages, 0x100, 0x100, 0xe0, 0xe0, 0xe0)
MYCLIENT_SKIN_LAYOUT(Geometry, 0x118, 0x118, 0xf8, 0xf8, 0xf8)
MYCLIENT_SKIN_LAYOUT(EngineVersion, 0x128, 0x128, 0x108, 0x108, 0x108)
MYCLIENT_SKIN_LAYOUT(MutableGeometry, 0x148, 0x148, 0x128, 0x128, 0x128)
MYCLIENT_SKIN_LAYOUT(CapeId, 0x178, 0x178, 0x158, 0x158, 0x158)
MYCLIENT_SKIN_LAYOUT(PersonaPieces, 0x198, 0x198, 0x178, 0x178, 0x178)
MYCLIENT_SKIN_LAYOUT(Trusted, 0x208, 0x208, 0x1e8, 0x1e8, 0x1e8)
MYCLIENT_SKIN_LAYOUT(Premium, 0x209, 0x209, 0x1e9, 0x1e9, 0x1e9)
MYCLIENT_SKIN_LAYOUT(Persona, 0x20a, 0x20a, 0x1ea, 0x1ea, 0x1ea)
MYCLIENT_SKIN_LAYOUT(PersonaCape, 0x20b, 0x20b, 0x1eb, 0x1eb, 0x1eb)
MYCLIENT_SKIN_LAYOUT(Primary, 0x20c, 0x20c, 0x1ec, 0x1ec, 0x1ec)
MYCLIENT_SKIN_LAYOUT(Overrides, 0x20d, 0x20d, 0x1ed, 0x1ed, 0x1ed)
MYCLIENT_SKIN_LAYOUT(ProfileHash, 0x210, 0x210, 0x1f0, 0x1f0, 0x1f0)
// Unit 5b (2026-12-08): the rest of what the Closet writes, and where skins are held.
MYCLIENT_SKIN_LAYOUT(PlayFabId, 0x20, 0x20, Absent, Absent, Absent)
MYCLIENT_SKIN_LAYOUT(AnimationData, 0x158, 0x158, 0x138, 0x138, 0x138)
MYCLIENT_SKIN_LAYOUT(ArmSizeType, 0x1b0, 0x1b0, 0x190, 0x190, 0x190)
MYCLIENT_SKIN_LAYOUT(PieceTintColors, 0x1b8, 0x1b8, 0x198, 0x198, 0x198)
MYCLIENT_SKIN_LAYOUT(SkinColor, 0x1f8, 0x1f8, 0x1d8, 0x1d8, 0x1d8)
MYCLIENT_SKIN_LAYOUT(WrapperSize, 0x240, 0x240, 0x220, 0x220, 0x220)
MYCLIENT_SKIN_LAYOUT(PlayerSkin, 0xab0, 0xab0, 0xad8, 0xad8, 0xaf0)
MYCLIENT_SKIN_LAYOUT(ListEntrySkin, 0x80, 0x80, 0xa0, 0xa0, 0xa0)
MYCLIENT_SKIN_LAYOUT(PacketUuid, 0x30, 0x30, 0x30, 0x30, 0x30)
MYCLIENT_SKIN_LAYOUT(PacketSkin, 0x40, 0x40, 0x40, 0x40, 0x40)
MYCLIENT_SKIN_LAYOUT(PacketNewName, 0x50, 0x50, 0x50, 0x50, 0x50)
MYCLIENT_SKIN_LAYOUT(PacketOldName, 0x70, 0x70, 0x70, 0x70, 0x70)
#endif

#ifdef MYCLIENT_OPTION_LAYOUT
// 26.45 borrows the 26.51 registry layout; option calls are disabled on that build.
// 26.70.3 (2026-12-10): the Options vtable is 0xf277f30 (26.62.1) / 0x1043b800 (26.70.3), found as the long vtable
// whose shape-aligned slots give the slots the game itself calls after getOptions (9, 13, 27, 89->87, 120->118,
// 124->122, 159->157, 333->324). Slots up to 33 are the same, a new function sits at 34 (+1), 59->56 (same body,
// neighbours 60/61 -> 57/58), and 88..142 move by -2. Option::mImpl (+8), the Impl's +0x238 and IntOption's
// mValue (+0x18) read the same in the view distance getter; ImplLock, ImplSaveTag, the other IntOption fields and
// OptionLoadSlot keep the 26.62 values, unverified.
MYCLIENT_OPTION_LAYOUT(ViewDistanceSlot, 59, 59, 59, 59, 56)
MYCLIENT_OPTION_LAYOUT(LanguageSlot, 92, 92, 92, 92, 90)
MYCLIENT_OPTION_LAYOUT(SetLanguageSlot, 91, 91, 91, 91, 89)
MYCLIENT_OPTION_LAYOUT(ChooseLanguageSlot, 15, 15, 15, 15, 15)      // I18n::chooseLanguage
MYCLIENT_OPTION_LAYOUT(PerspectiveSlot, 120, 120, 120, 120, 118)
MYCLIENT_OPTION_LAYOUT(SetHideGuiSlot, 94, 94, 94, 94, 92)
MYCLIENT_OPTION_LAYOUT(RenderCloudsSlot, 142, 142, 142, 142, 140)
MYCLIENT_OPTION_LAYOUT(SetRenderCloudsSlot, 141, 141, 141, 141, 139)
MYCLIENT_OPTION_LAYOUT(FindSlot, 29, 29, 29, 29, 29)              // getIfValid(OptionID), the mutable one
MYCLIENT_OPTION_LAYOUT(LoadFromStringSlot, 34, 34, 34, 34, 35)
// Option: its virtual load(std::string const&), its Impl and the Impl's fields; IntOption's own fields.
MYCLIENT_OPTION_LAYOUT(OptionLoadSlot, 4, 4, 4, 4, 4)
// load(std::map<string, string>&): what a setting with a value per input device takes instead (its slot 4 does nothing).
MYCLIENT_OPTION_LAYOUT(OptionLoadMapSlot, 3, 3, 3, 3, 3)
MYCLIENT_OPTION_LAYOUT(OptionImpl, 8, 8, 8, 8, 8)
MYCLIENT_OPTION_LAYOUT(ImplLock, 384, 384, 384, 384, 384)
MYCLIENT_OPTION_LAYOUT(ImplSaveTag, 392, 392, 392, 392, 392)
MYCLIENT_OPTION_LAYOUT(IntMax, 16, 16, 16, 16, 16)
MYCLIENT_OPTION_LAYOUT(IntMin, 20, 20, 20, 20, 20)
MYCLIENT_OPTION_LAYOUT(IntValue, 24, 24, 24, 24, 24)
MYCLIENT_OPTION_LAYOUT(IntClamp, 32, 32, 32, 32, 32)
MYCLIENT_OPTION_LAYOUT(IntChoices, 40, 40, 40, 40, 40)
// BoolOption::mValue. Read in the stored images of 26.51.1, 26.70.3 and 26.71.1 (2026-12-22): the constructor writes the
// value and the default at +0x10/+0x11, and load(std::string const&) (slot 4) compares and sets +0x10, then notifies.
MYCLIENT_OPTION_LAYOUT(BoolValue, 16, 16, 16, 16, 16)
// InputModeBoolOption::mValues (Auto Jump, "ctrl_autojump"). Read in all six stored images (2026-12-23): the constructor
// fills the map at +0x10, and load(map) (slot 3) looks up "ctrl_autojump_mouse" / _touch / _gamepad.
MYCLIENT_OPTION_LAYOUT(InputModeValues, 16, 16, 16, 16, 16)
#endif

#ifdef MYCLIENT_PACK_LAYOUT
MYCLIENT_PACK_LAYOUT(StackEntries, 8, 8, 8, 8, 8)
MYCLIENT_PACK_LAYOUT(StackSize, 0x28, 0x28, 0x28, 0x28, 0x28)
// 26.70.3 / 26.71.1: an entry is 8 bytes smaller, all after the report moved down (read from _composeFullStack and the entry's
// copy in both images, 2027-01-01; a 26.70 log's counts, divided by 0x128, only make sense as 0x120).
MYCLIENT_PACK_LAYOUT(SubpackIndex, 0x120, 0x120, 0x120, 0x120, 0x118)
MYCLIENT_PACK_LAYOUT(PackInstanceSize, 0x128, 0x128, 0x128, 0x128, 0x120)
MYCLIENT_PACK_LAYOUT(PackPointer, 0x100, 0x100, 0x100, 0x100, 0xf8)   // PackInstance::mPack
MYCLIENT_PACK_LAYOUT(LevelStackOffset, 0x98, 0x98, 0x130, 0x130, 0x130)
MYCLIENT_PACK_LAYOUT(GlobalStackOffset, 0xa0, 0xa0, 0x138, 0x138, 0x138)
MYCLIENT_PACK_LAYOUT(TreatmentStackOffset, 0xa8, 0xa8, 0x140, 0x140, 0x140)
MYCLIENT_PACK_LAYOUT(BaseGameStackOffset, 0xb0, 0xb0, 0x148, 0x148, 0x148)
MYCLIENT_PACK_LAYOUT(FullStackOffset, 0xb8, 0xb8, Absent, Absent, Absent)
MYCLIENT_PACK_LAYOUT(PendingRestackOffset, 0xe9, 0xe9, 0x179, 0x179, 0x189)
MYCLIENT_PACK_LAYOUT(UseGlobalOffset, 0xea, 0xea, 0x17a, 0x17a, 0x18a)
#endif

#ifdef MYCLIENT_ROUTER_LAYOUT
MYCLIENT_ROUTER_LAYOUT(HistoryOffset, 0, 0, 0, 0, 0)
MYCLIENT_ROUTER_LAYOUT(EntriesOffset, 0, 0, 0, 0, 0)
MYCLIENT_ROUTER_LAYOUT(PathOffset, 0x30, 0x30, 0x30, 0x30, 0x30)
MYCLIENT_ROUTER_LAYOUT(LocationSize, 0x98, 0x98, 0x98, 0x98, 0x98)
#endif

#ifdef MYCLIENT_RENDER_FIELDS_LAYOUT
MYCLIENT_RENDER_FIELDS_LAYOUT(ShaderColorOffset, 0, 0, 0, 0, 0)
MYCLIENT_RENDER_FIELDS_LAYOUT(ShaderDirtyOffset, 0x10, 0x10, 0x10, 0x10, 0x10)
MYCLIENT_RENDER_FIELDS_LAYOUT(ShaderSize, 0x14, 0x14, 0x14, 0x14, 0x14)
MYCLIENT_RENDER_FIELDS_LAYOUT(ChunkPositionOffset, 0x14, 0x14, 0x14, 0x14, 0x14)
MYCLIENT_RENDER_FIELDS_LAYOUT(NightvisionActiveOffset, 0x24, 0x24, 0x24, 0x24, 0x24)
MYCLIENT_RENDER_FIELDS_LAYOUT(NightvisionScaleOffset, 0x28, 0x28, 0x28, 0x28, 0x28)
MYCLIENT_RENDER_FIELDS_LAYOUT(LightDataSize, 0x44, 0x44, 0x44, 0x44, 0x44)
#endif

#ifdef MYCLIENT_ACTOR_LAYOUT
// client/game/ActorRead.h (GameAccess.h's own reads). Columns: 26.45.1, 26.51.1, 26.60.5, 26.62.1, 26.70.3.
// Checked against each pinned SDK by tests/layout_check_actor.h.
MYCLIENT_ACTOR_LAYOUT(ActorEntityContext, 0x8, 0x8, 0x8, 0x8, 0x8)
MYCLIENT_ACTOR_LAYOUT(ActorCategories, 0x210, 0x210, 0x238, 0x238, 0x240)
MYCLIENT_ACTOR_LAYOUT(ActorBuiltInComponents, 0x218, 0x218, 0x240, 0x240, 0x248)
MYCLIENT_ACTOR_LAYOUT(BuiltInAabbShape, 0x8, 0x8, 0x8, 0x8, 0x8)
MYCLIENT_ACTOR_LAYOUT(AabbShapeAabb, 0x0, 0x0, 0x0, 0x0, 0x0)
MYCLIENT_ACTOR_LAYOUT(PlayerInventoryPtr, 0x5B8, 0x5B8, 0x5E0, 0x5E0, 0x5F8)
MYCLIENT_ACTOR_LAYOUT(PlayerInventorySelected, 0x10, 0x10, 0x10, 0x10, 0x10)
MYCLIENT_ACTOR_LAYOUT(PlayerInventorySelectedContainer, 0xB0, 0xB0, 0xB0, 0xB0, 0xB0)
MYCLIENT_ACTOR_LAYOUT(PlayerInventoryInventory, 0xB8, 0xB8, 0xB8, 0xB8, 0xB8)
// ItemFullName on 26.70.3: from the game log ("Item names", test239). Only the first guess: ActorRead.h checks it.
MYCLIENT_ACTOR_LAYOUT(ItemFullName, 0x120, 0x120, 0x120, 0x120, 0x128)
MYCLIENT_ACTOR_LAYOUT(BlockTypeNameInfo, 0x90, 0x90, 0x90, 0x90, 0x90)
MYCLIENT_ACTOR_LAYOUT(NameInfoFullName, 0x50, 0x50, 0x50, 0x50, 0x50)
MYCLIENT_ACTOR_LAYOUT(BlockBlockType, 0x68, 0x68, 0x68, 0x68, 0x68)
MYCLIENT_ACTOR_LAYOUT(AttributeInstanceSize, 0x80, 0x88, 0x88, 0x88, 0x88)
MYCLIENT_ACTOR_LAYOUT(RendererChunkCoordinators, 0x28, 0x28, 0x28, 0x28, 0x28)
MYCLIENT_ACTOR_LAYOUT(IdentityClientUuid, 0xB8, 0xB8, 0xB8, 0xB8, 0xB8)
MYCLIENT_ACTOR_LAYOUT(CompoundTagTags, 0x8, 0x8, 0x8, 0x8, 0x8)
#endif

#ifdef MYCLIENT_SKY_LAYOUT
// CubemapBackgroundResources (TitleSky.h): mPanoramaImages, mCubemapTexture's shared pointer (after a vtable up to 26.51),
// mOverlayTexture; BedrockTextureData::mClientTexture's resource. Columns: 26.45.1, 26.51.1, 26.60.5, 26.62.1, 26.70.3.
MYCLIENT_SKY_LAYOUT(SkyImages, 0x40, 0x40, 0x40, 0x40, 0x40)
MYCLIENT_SKY_LAYOUT(SkyJoined, 0x3a8, 0x3a8, 0x3a0, 0x3a0, 0x3a0)
MYCLIENT_SKY_LAYOUT(SkyOverlay, 0x3f0, 0x3f0, 0x3e8, 0x3e8, 0x3e8)
MYCLIENT_SKY_LAYOUT(TextureResource, 8, 8, 0, 0, 0)
#endif

#ifdef MYCLIENT_NBT_LAYOUT
// Tag's virtual getId (the SDK's UniqueTagPtr::hold asks each list element).
MYCLIENT_NBT_LAYOUT(TagIdSlot, 5, 5, 5, 5, 5)
#endif

#ifdef MYCLIENT_CALL_LAYOUT
// FeatureAdapter.cpp's texture-pack and screen calls (unit 4d-1; client/game/GameCalls.h). Columns: 26.45.1, 26.51.1,
// 26.60.5, 26.62.1, 26.70.3. 26.45.1 runs with the 26.51 headers: its column is what that DLL called (FeatureAdapter.cpp keeps
// the pack paths that are unchecked there switched off by kPackLayoutKnown). Slots: tools/build_client.py.
MYCLIENT_CALL_LAYOUT(GameLoadManager, 11, 11, 11, 11, 11)          // IMinecraftGame::getResourceLoadManager
MYCLIENT_CALL_LAYOUT(GameClientCount, 47, 47, 47, 47, 47)          // IMinecraftGame::getClientInstanceCount
MYCLIENT_CALL_LAYOUT(GamePackManager, 76, 76, 76, 76, 76)          // IMinecraftGame::getResourcePackManager
MYCLIENT_CALL_LAYOUT(GameContentManager, 177, 177, 177, 177, 177)   // IMinecraftGame::getResourceContentManager
MYCLIENT_CALL_LAYOUT(GameTitleSky, 143, 144, 144, 144, 144)       // IMinecraftGame::getCubemapBackgroundResources (26.45.1: native, 0x9e3368)
MYCLIENT_CALL_LAYOUT(ContentInitialized, 39, 39, 40, 40, 40)       // IContentManager::isInitialized
MYCLIENT_CALL_LAYOUT(ContentReloadSources, 20, 20, 21, 21, 21)     // IContentManager::reloadSources
MYCLIENT_CALL_LAYOUT(RepoPacksByUuid, 5, 5, 5, 5, 5)              // IResourcePackRepository::getResourcePacksByUUID
MYCLIENT_CALL_LAYOUT(RepoPacksPath, 25, 25, 25, 25, 25)            // ::getResourcePacksPath
MYCLIENT_CALL_LAYOUT(RepoDevPacksPath, 29, 29, 29, 29, 29)         // ::getDevelopmentResourcePacksPath
MYCLIENT_CALL_LAYOUT(RepoRefreshAsync, 36, 36, 36, 36, 36)         // ::refreshPacksAsync
MYCLIENT_CALL_LAYOUT(RepoReloadUserPacks, 37, 37, 37, 37, 37)      // ::requestReloadUserPacks
// 26.70.3 ResourcePackRepository (vtable 0x103643e0): getPackSettingsFactory is gone, so 41/49 move down by one.
MYCLIENT_CALL_LAYOUT(RepoFactory, 41, 41, 41, 41, 40)              // ::getPackSourceFactory
MYCLIENT_CALL_LAYOUT(RepoInvalidPacks, 49, 49, 49, 49, 48)         // ::getInvalidPacks() const
MYCLIENT_CALL_LAYOUT(FactoryCreateDirectory, 7, 7, 7, 7, 7)       // PackSourceFactory::createDirectoryPackSource
MYCLIENT_CALL_LAYOUT(FactoryGetDirectory, 8, 8, 8, 8, 8)          // PackSourceFactory::getDirectoryPackSource
MYCLIENT_CALL_LAYOUT(AsyncStatus, 1, 1, 1, 1, 1)                  // Bedrock::Threading::IAsyncInfo::getStatus
MYCLIENT_CALL_LAYOUT(AsyncInfoOffset, 0, 0, 24, 24, 24)            // IAsyncInfo in IAsyncResult<void> (AsyncBase is polymorphic from 26.60)
MYCLIENT_CALL_LAYOUT(ScenePopExpected, 27, 27, 27, 27, 27)         // ISceneStack::schedulePopScreenWithExpectedNames
MYCLIENT_CALL_LAYOUT(StackDeleteSlot, 0, 0, 0, 0, 0)              // ResourcePackStack's virtual destructor (Calls::VirtualDelete)
// Fields and sizes
MYCLIENT_CALL_LAYOUT(RepoSources, 0x58, 0x58, 0x58, 0x58, 0x58)      // ResourcePackRepository::mSources
MYCLIENT_CALL_LAYOUT(SourcesPackSource, 0x8, 0x8, 0x8, 0x8, 0x8)    // RepositorySources::mPackSource
MYCLIENT_CALL_LAYOUT(CompositeSources, 0x30, 0x30, 0x30, 0x30, 0x30) // CompositePackSource::mPackSources
MYCLIENT_CALL_LAYOUT(DirectoryDiscovered, 0x52, 0x52, 0x52, 0x52, 0x52)  // DirectoryPackSource::mDiscovered
MYCLIENT_CALL_LAYOUT(InvalidPackSize, 64, 64, 64, 64, 64)          // sizeof(InvalidPack)
MYCLIENT_CALL_LAYOUT(LevelDataExperiments, 344, 344, 352, 352, 352) // LevelData::mExperiments
#endif

#ifdef MYCLIENT_NAMETAG_LAYOUT
// LevelRendererPlayer::extractNameTags' NameTagRenderObjectCollection (unit 4d-1; client/game/NameTags.h).
MYCLIENT_NAMETAG_LAYOUT(CollectionTags, 0, 0, 0, 0, 0)            // NameTagRenderObjectCollection::mNameTags
MYCLIENT_NAMETAG_LAYOUT(TagSize, 144, 144, 144, 144, 144)           // sizeof(NameTagRenderObject)
MYCLIENT_NAMETAG_LAYOUT(TagText, 0, 0, 0, 0, 0)                   // ::mNameTag
MYCLIENT_NAMETAG_LAYOUT(TagBackColor, 48, 48, 48, 48, 48)          // ::mTagColor
MYCLIENT_NAMETAG_LAYOUT(TagTextColor, 64, 64, 64, 64, 64)          // ::mTextColor
MYCLIENT_NAMETAG_LAYOUT(TagPosition, 80, 80, 80, 80, 80)           // ::mPos
MYCLIENT_NAMETAG_LAYOUT(TagScale, 92, 92, 92, 92, 92)              // ::mScale
MYCLIENT_NAMETAG_LAYOUT(TagMeshOrSize, 96, 96, 96, 96, 96)         // ::mCustomNameplaceMeshOrBackgroundSize
MYCLIENT_NAMETAG_LAYOUT(TagLineHeight, 140, 140, 140, 140, 140)     // ::mLineHeight
#endif

#ifdef MYCLIENT_DRAW_LAYOUT
// Unit 4d-2: the renderer objects FeatureAdapter.cpp's render hooks read (client/game/DrawView.h).
// Columns: 26.45.1, 26.51.1, 26.60.5, 26.62.1, 26.70.3.
MYCLIENT_DRAW_LAYOUT(RendererPrimaryClient, 336, 336, 336, 336, 336)     // GameRenderer::mPrimaryClient
MYCLIENT_DRAW_LAYOUT(PlayerRendererClient, 4456, 4456, 4448, 4448, 4456) // LevelRendererPlayer::mClientInstance
MYCLIENT_DRAW_LAYOUT(PlayerRendererView, 3864, 3864, 3856, 3856, 3864)   // LevelRendererPlayer::mRenderingParameters: starts with the view matrix (setupCamera's own code, all six versions)
MYCLIENT_DRAW_LAYOUT(CameraRendererPosition, 1620, 1620, 1612, 1612, 1620) // LevelRendererCamera::mCameraPos
MYCLIENT_DRAW_LAYOUT(CameraRendererTarget, 1632, 1632, 1624, 1624, 1632)  // LevelRendererCamera::mCameraTargetPos: the world is drawn relative to it (the outline's own code, all six versions)
MYCLIENT_DRAW_LAYOUT(PlayerRendererOutline, 4336, 4336, 4328, 4328, 4336) // LevelRendererPlayer::mOutlineSelectionMaterial (as above)
MYCLIENT_DRAW_LAYOUT(ScreenTessellator, 184, 184, 176, 176, 176)         // ScreenContext::tessellator (as above)
MYCLIENT_DRAW_LAYOUT(TessellatorOffset, 444, 460, 460, 460, 460)         // Tessellator::mPostTransformOffset
MYCLIENT_DRAW_LAYOUT(TessellatorVoid, 581, 597, 597, 597, 597)           // Tessellator::mVoidBeginEnd
MYCLIENT_DRAW_LAYOUT(TessellatorBusy, 656, 672, 672, 672, 672)           // Tessellator::mTessellating
MYCLIENT_DRAW_LAYOUT(InstancedShared, 16, 16, 16, 16, 16)               // RenderChunkInstanced::mRenderChunkShared
MYCLIENT_DRAW_LAYOUT(ContextScreen, 40, 40, 40, 40, 40)                 // BaseActorRenderContext::mScreenContext
MYCLIENT_DRAW_LAYOUT(ContextImpl, 168, 168, 168, 168, 168)               // BaseActorRenderContext::mImpl
MYCLIENT_DRAW_LAYOUT(ImplCameraPosition, 52, 52, 44, 44, 44)            // BaseActorRenderContext::Impl::mCameraPosition
MYCLIENT_DRAW_LAYOUT(ScreenMesh, 16, 16, 16, 16, 16)                    // ScreenContext's mce::MeshContext base
MYCLIENT_DRAW_LAYOUT(MeshCamera, 8, 8, 8, 8, 8)                        // mce::MeshContext::camera
MYCLIENT_DRAW_LAYOUT(MeshShaderColor, 32, 32, 32, 32, 32)               // mce::MeshContext::currentShaderColor
MYCLIENT_DRAW_LAYOUT(MeshDrawingUI, 109, 109, 101, 101, 101)             // mce::MeshContext::isDrawingUI
MYCLIENT_DRAW_LAYOUT(MeshDrawingFirstPerson, 110, 110, 102, 102, 102)    // mce::MeshContext::isDrawingFirstPersonObjects
MYCLIENT_DRAW_LAYOUT(CameraView, 0, 0, 0, 0, 0)                        // mce::Camera::viewMatrixStack
MYCLIENT_DRAW_LAYOUT(CameraWorld, 64, 64, 64, 64, 64)                   // mce::Camera::worldMatrixStack
MYCLIENT_DRAW_LAYOUT(CameraProjection, 128, 128, 128, 128, 128)          // mce::Camera::projectionMatrixStack
MYCLIENT_DRAW_LAYOUT(StackMatrices, 0, 0, 0, 0, 0)                     // MatrixStack::stack
MYCLIENT_DRAW_LAYOUT(StackDirty, 56, 56, 56, 56, 56)                    // MatrixStack::_isDirty
#endif
