#pragma once
#include <cstdint>

// ============================================================
// ROB RUN - Steam 4262460
//
// TypeInfo-Adressen und ClassIndex-Werte stammen aus einem Il2CppDumper-Lauf
// nach dem Spielupdate vom 23.11.2026 (script.json / dump.cs).  Die
// Feldoffsets wurden gegen denselben Dump geprueft und sind unveraendert
// geblieben -- alle 421 vergleichbaren Werte passten.
//
// kPeTimestamp, kPeSizeOfImage und kGameAssemblySha256 unten stammen noch vom
// Build 26549963 und sind jetzt rein informativ: Il2Cpp::VerifyFingerprint
// nimmt den Wert beim Attach selbst auf und vergleicht nur noch gegen sich
// selbst, damit ein Spielupdate nicht mehr jeden Zyklus alle Caches
// invalidiert.  Vorher war das eine harte Sperre.
//
// Canonical memory reference for the supported build. Every offset in this
// header is tied to the PE fingerprint below. If the game updates, re-verify
// the fingerprint first and then re-check the affected path.
//
// Sections marked "live" were read successfully from the running build.
// Sections marked "metadata" are declaration-derived and are only used behind
// defensive validation (pointer/class/field checks and finite-value checks).
// ============================================================

namespace rr {

inline constexpr const char* kBuild = "26549963";
inline constexpr std::uint32_t kPeTimestamp = 0x6B00114Du;
inline constexpr std::uint32_t kPeSizeOfImage = 0x0904F000u;
inline constexpr const char* kGameAssemblySha256 =
    "ecd0a4275325fce38c9794576c541891cb8dfaa0b0ac3a38fdd2dc9711ecb81e";
inline constexpr std::uint32_t kUnityPlayerPeTimestamp = 0x6A28669Fu;
inline constexpr std::uint32_t kUnityPlayerPeSizeOfImage = 0x02426000u;
inline constexpr const wchar_t* kProcess = L"ROB RUN.exe";
inline constexpr const wchar_t* kModule = L"GameAssembly.dll";
inline constexpr const wchar_t* kUnityModule = L"UnityPlayer.dll";

// ------------------------------------------------------------------
// Module-relative metadata slots (live verified)
// ------------------------------------------------------------------
namespace ClassTable {
inline constexpr std::uintptr_t Slot = 0x86BAEE0; // Build 27148287, aus GetClassByIndex in .text (RVA 0x6EB922)
inline constexpr std::uintptr_t MetadataHeaderSlot = 0x8625550;
}

// Loaded class indices are capture-specific. They are useful as a fast path,
// but every resolved pointer must still be validated by class identity.
namespace ClassIndex {
inline constexpr int BattleCharacterModel       = 4312;
inline constexpr int CharacterTransformModel    = 3429;
inline constexpr int BattleEntitiesModel        = 5517;
inline constexpr int BattleEntitiesUpdater      = 5524;
inline constexpr int BattleModel                = 5527;
inline constexpr int BattleCameraModel          = 7887;
inline constexpr int PlayerEntityModel          = 8711;
inline constexpr int BattleCharacterEntityModel = 9056;
inline constexpr int GameGame                   = 29431;
inline constexpr int GameGameModel              = 29432;
inline constexpr int CinemachineBrain           = 29621;
inline constexpr int CinemachineCore            = 29718;
}

// ------------------------------------------------------------------
// Il2Cpp object / class / field metadata (live verified)
// ------------------------------------------------------------------
namespace Object {
inline constexpr std::uintptr_t klass         = 0x00; // Il2CppClass*
inline constexpr std::uintptr_t monitor       = 0x08;
inline constexpr std::uintptr_t m_CachedPtr   = 0x10; // UnityEngine.Object -> native
}

namespace Klass {
inline constexpr std::uintptr_t name_ptr      = 0x10; // char*
inline constexpr std::uintptr_t namespace_ptr = 0x18; // char*
inline constexpr std::uintptr_t parent        = 0x58; // Il2CppClass*
inline constexpr std::uintptr_t fields        = 0x80; // FieldInfo*
inline constexpr std::uintptr_t static_fields = 0xB8;
inline constexpr std::uintptr_t instance_size = 0xF8; // uint32
inline constexpr std::uintptr_t flags         = 0x118; // uint32
inline constexpr std::uintptr_t field_count   = 0x124; // uint16
}

namespace FieldInfo {
inline constexpr std::uintptr_t stride         = 0x20;
inline constexpr std::uintptr_t name           = 0x00; // char*
inline constexpr std::uintptr_t type           = 0x08; // Il2CppType*
inline constexpr std::uintptr_t parent         = 0x10; // Il2CppClass*
inline constexpr std::uintptr_t offset         = 0x18; // int32
}

namespace Il2CppType {
inline constexpr std::uintptr_t code = 0x0A; // type-code byte
inline constexpr std::uint8_t CodeBoolean        = 0x02;
inline constexpr std::uint8_t CodeClass          = 0x12;
inline constexpr std::uint8_t CodeGenericInstance = 0x15;
inline constexpr std::uint8_t CodeObject         = 0x1C;
}

// ------------------------------------------------------------------
// Managed collections (live verified)
// ------------------------------------------------------------------
namespace Il2CppString {
inline constexpr std::uintptr_t length = 0x10; // int32 UTF-16 code units
inline constexpr std::uintptr_t chars  = 0x14; // UTF-16 data, not a char*
}

namespace Array {
inline constexpr std::uintptr_t max_length = 0x18; // uint64 length
inline constexpr std::uintptr_t vector     = 0x20; // element data
inline constexpr std::uintptr_t stride     = 0x08; // reference array stride
}

namespace List {
inline constexpr std::uintptr_t items = 0x10; // backing array pointer
inline constexpr std::uintptr_t count = 0x18; // int32 count
}

namespace Dict {
inline constexpr std::uintptr_t entries    = 0x18; // entries array pointer
inline constexpr std::uintptr_t count      = 0x20; // int32 count incl. removed
inline constexpr std::uintptr_t freeList   = 0x24;
inline constexpr std::uintptr_t freeCount  = 0x28;
inline constexpr std::uintptr_t version    = 0x2C;

// Dictionary<int, reference>: hash, next, key, pad, value.
inline constexpr std::uintptr_t entry_stride = 0x18;
inline constexpr std::uintptr_t entry_hash   = 0x00;
inline constexpr std::uintptr_t entry_next   = 0x04;
inline constexpr std::uintptr_t entry_key    = 0x08;
inline constexpr std::uintptr_t entry_value  = 0x10;

// Dictionary<reference, reference>: hash, next, key(8), value(8).
inline constexpr std::uintptr_t ref_entry_key   = 0x08;
inline constexpr std::uintptr_t ref_entry_value = 0x10;

// Allocated entry predicate used by this runtime: next >= -1.
inline constexpr std::int32_t entry_allocated_min = -1;
}

// ------------------------------------------------------------------
// Game and entity roots (live verified)
// ------------------------------------------------------------------
namespace Game {
inline std::uintptr_t ActiveUpdaters = 0x20; // List<reference>
inline std::uintptr_t GameModel      = 0xD8;
}

namespace GameModel {
inline std::uintptr_t BattleModel = 0x10;
inline std::uintptr_t GlobalModel = 0x30;
}

namespace BattleModel {
inline constexpr std::uintptr_t BattleCharacterModel     = 0x20;
inline constexpr std::uintptr_t PlayerRotationInput      = 0x40;
inline constexpr std::uintptr_t EntityModelDict          = 0x50;
inline constexpr std::uintptr_t BattleEntitiesModel      = 0x90;
inline constexpr std::uintptr_t PlayerEntityModel        = 0xD0;
inline constexpr std::uintptr_t BattleCameraModel        = 0x358;
// BattleInputModel: Der echte Offset wird zur Laufzeit per Scan ermittelt
// (Resolve() in SilentAim.cpp) und in g_inputModelOffset gecacht.
// 0x50 war falsch -- das ist EntityModelDict.  Kandidaten: 0x58..0x88.
// inline constexpr std::uintptr_t BattleInputModel = 0x??;  // zur Laufzeit gecacht

inline constexpr std::uintptr_t WorldEntitiesModel       = 0x518;
inline constexpr std::uintptr_t WorldEntitiesModelAlt    = 0x60;

inline constexpr std::uintptr_t CharacterSlotsModel = 0x248;
inline constexpr std::uintptr_t CharacterSlotsModelLegacy = 0x4D0;
inline constexpr std::uintptr_t ProlongedInteractionDialog = 0x188;
inline constexpr std::uintptr_t CoinsModel                 = 0x4A8;
inline constexpr std::uintptr_t CryptoCoinsModel           = 0x4B0;
inline constexpr std::uintptr_t DelayedUseAction           = 0x610;
inline constexpr std::uintptr_t BattleSettings             = 0x98;
}

namespace BattleSettingsDescription {
inline constexpr std::uintptr_t Id    = 0x10;
}

namespace PlayerRotationInputModel {
inline constexpr std::uintptr_t Yaw          = 0x10;
inline constexpr std::uintptr_t Pitch        = 0x14;
inline constexpr std::uintptr_t RotationQuat = 0x1C;
}

namespace BattleEntitiesModel {
inline constexpr std::uintptr_t EntityDict             = 0x50; // Dictionary<int, entity>
inline constexpr std::uintptr_t WorldEntitiesModel     = 0x60; // new offset set
inline constexpr std::uintptr_t CharacterSlotsRoot     = 0x80; // legacy fallback
inline constexpr std::uintptr_t LocalPlayerEntityModel = 0xD0;
inline constexpr std::uintptr_t Player                 = 0xD0; // new offset set alias
}

namespace CharacterSlotsRoot {
inline constexpr std::uintptr_t SlotDict = 0x18; // Dictionary<int, slot>
}

namespace CharacterSlotsModel {
inline constexpr std::uintptr_t SlotDict = 0x18; // new offset set
inline constexpr std::uintptr_t SlotDictLegacy = 0x10;
}

namespace BattleCharacterSlotModel {
inline constexpr std::uintptr_t _data       = 0x10;
inline constexpr std::uintptr_t Description = 0x18;
}

namespace BattleCharacterSlotData {
inline constexpr std::uintptr_t EntityId = 0x20;
inline constexpr std::uintptr_t PublicId = 0x28;
inline constexpr std::uintptr_t Nickname = 0x30; // wrapper; string at +0x18
inline constexpr std::uintptr_t ClanTag  = 0x38; // wrapper; string at +0x18
inline constexpr std::uintptr_t wrapper_value = 0x18;
}

namespace PlayerEntityModel {
inline constexpr std::uintptr_t EntityId             = 0x10; // int32 local id
inline constexpr std::uintptr_t Client               = 0x18; // new offset set
inline constexpr std::uintptr_t Server               = 0x20; // new offset set
inline constexpr std::uintptr_t BattleCharacterModel = 0x20; // server-side character
inline constexpr std::uintptr_t PublicId             = 0x28; // int64
}

namespace BattleCharacterEntityModel {
inline constexpr std::uintptr_t Slots          = 0x18; // array
inline constexpr std::uintptr_t ClientModel    = 0x20; // new offset set
inline constexpr std::uintptr_t ServerModel    = 0x28; // new offset set
inline constexpr std::uintptr_t SimulatedModel = 0x30; // legacy path
inline constexpr std::uintptr_t BattleCharacterModel = 0x20; // alias for ClientModel
}

namespace BattleCharacterModel {
inline constexpr std::uintptr_t PrivateModel            = 0x10;
inline constexpr std::uintptr_t Id                      = 0x38;
inline constexpr std::uintptr_t Data                    = 0x40;
inline constexpr std::uintptr_t Config                  = 0x48;
inline constexpr std::uintptr_t BodyIdModel             = 0x50;
inline constexpr std::uintptr_t CharacterTransformModel = 0x58;
inline constexpr std::uintptr_t ReplicatedTransform     = 0x60;
inline constexpr std::uintptr_t LastPosition            = 0x68;
inline constexpr std::uintptr_t LookDirection           = 0x70;
inline constexpr std::uintptr_t ReplicatedLookDirection = 0x78;
inline constexpr std::uintptr_t LookDirectionInput      = 0xB0;
inline constexpr std::uintptr_t LastLookDirection       = 0x88;  // LastLookDirectionModel
inline constexpr std::uintptr_t ShotInterpolation       = 0x108; // ShotInterpolationModel
inline constexpr std::uintptr_t Velocity                = 0xB8;
inline constexpr std::uintptr_t IsDeadWrapper           = 0xF0;
inline constexpr std::uintptr_t HitBoxAccess            = 0x120;
inline constexpr std::uintptr_t HitBoxId                = 0x128;
inline constexpr std::uintptr_t SkeletonAnimation       = 0x130;
inline constexpr std::uintptr_t Skeleton                = 0x138;
inline constexpr std::uintptr_t Animator                = 0x140;
inline constexpr std::uintptr_t IsSprinting             = 0x148;
inline constexpr std::uintptr_t Weapon                  = 0x150;
inline constexpr std::uintptr_t WeaponReload            = 0x158;
inline constexpr std::uintptr_t IsBackgroundReload      = 0x200;
inline constexpr std::uintptr_t RobberInventoryCost     = 0x268;
inline constexpr std::uintptr_t Knockout                = 0x298;
inline constexpr std::uintptr_t ProlongedInteraction    = 0x340;
inline constexpr std::uintptr_t Crouch                  = 0x160;
inline constexpr std::uintptr_t ItemInHands             = 0x170;
inline constexpr std::uintptr_t CharacterSpeed          = 0x180;
inline constexpr std::uintptr_t HasArmor                = 0x1B8;
inline constexpr std::uintptr_t InVehicle               = 0x1C8;
inline constexpr std::uintptr_t State                   = 0x1E0;
inline constexpr std::uintptr_t PlayerRole              = 0x208;
inline constexpr std::uintptr_t ChangeRoleTickIndex     = 0x218;
inline constexpr std::uintptr_t Pbm                     = 0x258;
inline constexpr std::uintptr_t BecomeRobberModel       = 0x260;
inline constexpr std::uintptr_t CenterPosition          = 0x290;
inline constexpr std::uintptr_t Revival                 = 0x2A0;
inline constexpr std::uintptr_t Knockdown               = 0x2D0;
inline constexpr std::uintptr_t KnockdownLeaveState     = 0x2D8;
inline constexpr std::uintptr_t CapsuleColliderParams   = 0x318;
}

namespace CharacterTransformModel {
inline constexpr std::uintptr_t Position = 0x10; // V3 + pitch/yaw/roll (radians)
inline constexpr std::uintptr_t X        = 0x10; // new offset set
inline constexpr std::uintptr_t Y        = 0x14; // new offset set
inline constexpr std::uintptr_t Z        = 0x18; // new offset set
inline constexpr std::uintptr_t Yaw      = 0x20; // new offset set
inline constexpr std::uintptr_t BackingField = 0x24; // ketamine.cc b27148287; property name lost in export
}

namespace BattleCharacterPrivateModel {
inline constexpr std::uintptr_t HealthModelAlt = 0x38;
inline constexpr std::uintptr_t Inventory      = 0x150;
inline constexpr std::uintptr_t HealthModel    = 0x1B0;
inline constexpr std::uintptr_t Aiming         = 0x1F0;
inline constexpr std::uintptr_t EquipSlots     = 0x158;
inline constexpr std::uintptr_t InitArmorModel = 0x168;
inline constexpr std::uintptr_t Pockets        = 0x170;
inline constexpr std::uintptr_t SprintModel    = 0x1D8;
inline constexpr std::uintptr_t CheatSprintEnabled          = 0x238;
inline constexpr std::uintptr_t CheatReduceIncomeDamage     = 0x240;
inline constexpr std::uintptr_t CheatReduceIncomeDetention  = 0x250;
inline constexpr std::uintptr_t InventoryUseItem            = 0x260;
inline constexpr std::uintptr_t InteractModel               = 0x288;
inline constexpr std::uintptr_t MoveSpeedModel              = 0x2C8;
inline constexpr std::uintptr_t Stamina                     = 0x2E8;

}

namespace HealthModel {
inline constexpr std::uintptr_t Health    = 0x10; // primitive wrapper
inline constexpr std::uintptr_t IsDead    = 0x18; // primitive wrapper
inline constexpr std::uintptr_t MaxAmount = 0x20; // int32
inline constexpr std::uintptr_t CriticalHealth = 0x24; // int32
}

// ------------------------------------------------------------------
// New offset set: character data, knockout and player-client fields
// ------------------------------------------------------------------
namespace BattleData {
inline constexpr std::uintptr_t Common = 0x20; // BattleCharacterModel+0x40 -> +0x20
}

namespace CommonModel {
inline constexpr std::uintptr_t Role = 0x20;
inline constexpr std::uintptr_t Position = 0x28;
inline constexpr std::uintptr_t LookDirection = 0x30;
inline constexpr std::uintptr_t IsFiring = 0x68;
inline constexpr std::uintptr_t IsSprinting = 0x88;
inline constexpr std::uintptr_t ReloadState = 0x90;
inline constexpr std::uintptr_t IsBackgroundReload = 0xA0;
inline constexpr std::uintptr_t IsCrouching = 0xA8;
inline constexpr std::uintptr_t IsDead = 0xE0;
inline constexpr std::uintptr_t VehicleEntityId = 0xF0;
}

namespace ReferenceData {
inline constexpr std::uintptr_t Value = 0x18;
}

namespace BecomeRobberModel {
inline constexpr std::uintptr_t _ts                       = 0x10; // IPrimitiveData<long>
inline constexpr std::uintptr_t _mutuallyExclusiveProcess = 0x18;
}

namespace ChangeRoleTickIndexModel {
inline constexpr std::uintptr_t Value                     = 0x10; // long
}

namespace Description {
inline constexpr std::uintptr_t Name = 0x10;
}

namespace WeaponModel {
inline constexpr std::uintptr_t ItemInHands = 0x10;
}

namespace KnockoutModel {
inline constexpr std::uintptr_t Phase            = 0x18;
inline constexpr std::uintptr_t PhaseDescription = 0x18;
inline constexpr std::uintptr_t DescriptionId    = 0x10;
inline constexpr std::uintptr_t EndTs            = 0x10; // TimestampData (+0x18 i64)
inline constexpr std::uintptr_t IsSurrendered    = 0x70;
inline constexpr std::uintptr_t IsHandcuffing    = 0x71;
inline constexpr std::uintptr_t IsHandcuffed     = 0x72;
}

namespace PlayerClient {
inline constexpr std::uintptr_t BattleCameraModel = 0x258;
inline constexpr std::uintptr_t AimAssist  = 0x2A0;
inline constexpr std::uintptr_t AutoFire   = 0x2A8;
inline constexpr std::uintptr_t Recoil     = 0x2B8;
inline constexpr std::uintptr_t FakeSpread = 0x2C0;
inline constexpr std::uintptr_t InventoryProgressItem   = 0x1A8;
inline constexpr std::uintptr_t InventoryIntention      = 0x1B0;
inline constexpr std::uintptr_t AccelerationWeightSpeed = 0x258;
inline constexpr std::uintptr_t AutoLootAfterBreak      = 0x2B0;
}

namespace AimAssist {
inline constexpr std::uintptr_t IsActive   = 0x10;
inline constexpr std::uintptr_t HasTarget  = 0x12;
inline constexpr std::uintptr_t Correction = 0x28;
inline constexpr std::uintptr_t BlockTimer = 0x34;
}

namespace CharacterClientModel {
inline constexpr std::uintptr_t FireModel = 0xB8;
}

namespace CharacterFireModel {
inline constexpr std::uintptr_t IsFiring   = 0x10;
inline constexpr std::uintptr_t HasShot    = 0x11;
inline constexpr std::uintptr_t ShotIndex  = 0x14;
inline constexpr std::uintptr_t ShotTime   = 0x18;
}

namespace RecoilModel {
inline constexpr std::uintptr_t OffsetVec = 0x10; // Vector2 (8 bytes)
}

namespace FakeSpreadModel {
inline constexpr std::uintptr_t Spread = 0x10;
inline constexpr std::uintptr_t Air    = 0x14;
inline constexpr std::uintptr_t Move   = 0x18;
}

namespace LookDirectionModel {
inline constexpr std::uintptr_t Value = 0x10;
inline constexpr std::uintptr_t Yaw   = 0x1C;
inline constexpr std::uintptr_t Pitch = 0x20;
}

namespace LookDirectionInput {
inline constexpr std::uintptr_t X        = 0x10;
inline constexpr std::uintptr_t Y        = 0x14;
inline constexpr std::uintptr_t Contains = 0x18;
}

namespace ReplicatedTransformModel {
inline constexpr std::uintptr_t PositionPrimitive    = 0x10;
inline constexpr std::uintptr_t OrientationPrimitive = 0x18;
}

namespace SkeletonConfig {
inline constexpr std::uintptr_t BonesCount     = 0x10;
inline constexpr std::uintptr_t BoneDataSize   = 0x14;
inline constexpr std::uintptr_t LocalPosOriOff = 0x18;
inline constexpr std::uintptr_t ModelOriOff    = 0x1C;
inline constexpr std::uintptr_t LengthOff      = 0x20;
inline constexpr std::uintptr_t HierarchyData  = 0x28;
inline constexpr std::uintptr_t RootIndex      = 0x34;
inline constexpr std::uintptr_t NeckIndex      = 0x44;
inline constexpr std::uintptr_t Head1Index     = 0x48;
}

namespace SkeletonModel {
inline constexpr std::uintptr_t Description = 0x10;
inline constexpr std::uintptr_t BonesData   = 0x18;
}

inline constexpr std::uint32_t BattlePlayerCapacity = 320;

// ------------------------------------------------------------------
// Active view updater (live verified)
// ------------------------------------------------------------------
namespace BattleEntitiesUpdater {
inline constexpr std::uintptr_t _battleModel                = 0x70;
inline constexpr std::uintptr_t _entitiesModelsUpdaters     = 0x30;  // Dictionary<int, IUpdater>
inline constexpr std::uintptr_t _entitiesViewsUpdaters      = 0x38;  // Dictionary<int, IUpdater>
inline constexpr std::uintptr_t _mixingCameraBlendUpdater   = 0x100; // MixingCameraBlendUpdater
inline constexpr std::uintptr_t _characterEntityViews       = 0x110; // Dictionary<int, view>

// Der Weg zum Reveal-ScriptableObject.  Am Dump geprueft:
// BattleEntitiesUpdater._battleScreenContent auf 0x68, und darin
// BattleScreenContent.<RevealViewDescriptions>k__BackingField auf 0x540.
// Darueber ist InventoryRevealViewDescriptions erreichbar -- ein Unity-Asset
// hat keine statische Singleton-Instanz, weshalb der frueher versuchte Weg
// ueber Il2Cpp-Statics nie funktionieren konnte.
inline std::uintptr_t BattleScreenContent = 0x68;
}

namespace BattleScreenContent {
inline std::uintptr_t RevealViewDescriptions = 0x540; // InventoryRevealViewDescriptions
}

// ------------------------------------------------------------------
// FreeCam.  Wichtig: BattleCameraModel ist nur ein SPIEGEL -- der
// BattleCameraModelUpdater liest den Unity-Transform und schreibt ins Modell,
// nicht umgekehrt.  Hineinschreiben bewirkt darum nichts, das Spiel
// ueberschreibt es im naechsten Frame.  Gefahren wird die Kamera von
// Cinemachine, also liegt der Hebel dort.
//
// Weg: BattleEntitiesUpdater +0x100 -> MixingCameraBlendUpdater
//      MixingCameraBlendUpdater +0x30 -> Dictionary<VirtualCamera, int>
//      CinemachineVirtualCamera +0x1F0 -> m_ComponentPipeline (Array)
//        darin die Komponente der Klasse Cinemachine3rdPersonFollow
namespace MixingCameraBlendUpdater {
inline std::uintptr_t IndexesByCamera = 0x30; // Dictionary<VirtualCamera, int>
}

namespace CinemachineVirtualCamera {
inline std::uintptr_t Follow            = 0xB0;  // Transform
inline std::uintptr_t ComponentPipeline = 0x1F0; // CinemachineComponentBase[]
}

// Diese vier Felder wendet Cinemachine selbst jeden Frame an -- deshalb ist
// das der zuverlaessige Hebel und kein Wettrennen gegen das Spiel.
namespace Cinemachine3rdPersonFollow {
inline std::uintptr_t ShoulderOffset   = 0x34; // Vector3
inline std::uintptr_t VerticalArmLength = 0x40;
inline std::uintptr_t CameraDistance   = 0x48;
inline std::uintptr_t CollisionFilter  = 0x4C; // LayerMask, 0 = keine Kollision
inline std::uintptr_t CameraRadius     = 0x58;
}

// Updater list chain:
//   list  = Q(game + 0x20)
//   array = Q(list + 0x10); count = I32(list + 0x18)
//   a = Q(array + 0x20 + i*8)
//   b = Q(a + 0x50); c = Q(b + 0x18); updater = Q(c + 0x90)
namespace UpdaterChain {
inline constexpr std::uintptr_t a_step = 0x50;
inline constexpr std::uintptr_t b_step = 0x18;
inline constexpr std::uintptr_t c_step = 0x90;
}

// ------------------------------------------------------------------
// Character visual rig (live verified)
// ------------------------------------------------------------------
namespace BattleCharacterEntityView {
inline constexpr std::uintptr_t NativeObject = 0x10; // native Unity object
inline constexpr std::uintptr_t MovementView = 0x20;
inline constexpr std::uintptr_t AnimationView = 0x28;
inline constexpr std::uintptr_t WithWeaponView = 0x30;
inline constexpr std::uintptr_t HeadPosition = 0xE8;
}

namespace AnimationView {
inline constexpr std::uintptr_t HeadView  = 0x28;
inline constexpr std::uintptr_t TorsoView = 0x30;
}

namespace HeadView {
inline constexpr std::uintptr_t Neck  = 0x20;
inline constexpr std::uintptr_t Head  = 0x28;
inline constexpr std::uintptr_t Top   = 0x30; // optional, present in some views
}

namespace TorsoView {
inline constexpr std::uintptr_t Root       = 0x20; // at the feet, not the pelvis
inline constexpr std::uintptr_t LowerSpine = 0x28;
inline constexpr std::uintptr_t UpperSpine = 0x30;
}

namespace WithWeaponView {
inline constexpr std::uintptr_t LeftArm  = 0x58;
inline constexpr std::uintptr_t RightArm = 0x60;
inline constexpr std::uintptr_t LeftLeg  = 0x68;
inline constexpr std::uintptr_t RightLeg = 0x70;
}

namespace LimbIK {
inline constexpr std::uintptr_t Bones = 0x40; // Transform[]; arms/legs are 3 elements
}

namespace PoseIKView {
inline constexpr std::uintptr_t Bones   = 0x30;
inline constexpr std::uintptr_t BoneSet = 0x50; // Dictionary<string, Transform>
}

// ------------------------------------------------------------------
// Native Unity Transform (live verified)
// ------------------------------------------------------------------
namespace UnityTransform {
inline constexpr std::uintptr_t native     = 0x10; // managed -> native
inline constexpr std::uintptr_t hierarchy  = 0x28; // native -> hierarchy
inline constexpr std::uintptr_t index      = 0x30; // uint32
inline constexpr std::uintptr_t matrices   = 0x18; // hierarchy -> LocalTRS[]
inline constexpr std::uintptr_t parents    = 0x20; // hierarchy -> int32[]
inline constexpr std::uintptr_t pointers   = 0x30; // hierarchy -> Transform*[]
inline constexpr std::uintptr_t count      = 0x38; // int32
inline constexpr std::uintptr_t trs_stride = 0x30;
}

namespace LocalTRS {
inline constexpr std::uintptr_t translation = 0x00; // float4, xyz used
inline constexpr std::uintptr_t rotation    = 0x10; // quaternion xyzw
inline constexpr std::uintptr_t scale       = 0x20; // float4, xyz used
}

// UnityPlayer get_position icall and traced native implementation.
namespace UnityPlayerRva {
inline constexpr std::uintptr_t get_position_icall = 0x000CCA20;
inline constexpr std::uintptr_t native_impl_a      = 0x006684F0;
inline constexpr std::uintptr_t native_impl_b      = 0x00059AF0;
}

// ------------------------------------------------------------------
// Camera (live verified)
// ------------------------------------------------------------------
namespace BattleCameraModelOffsets {
inline constexpr std::uintptr_t Position    = 0x10; // V3
inline constexpr std::uintptr_t Orientation = 0x1C; // quaternion xyzw
inline constexpr std::uintptr_t LookQuat    = 0x2C; // quaternion xyzw
inline constexpr std::uintptr_t Forward     = 0x3C; // V3
inline constexpr std::uintptr_t Right       = 0x48; // V3
inline constexpr std::uintptr_t Up          = 0x54; // V3
inline constexpr std::uintptr_t Distance    = 0x60; // float
inline constexpr std::uintptr_t BlockEnd    = 0x60; // new offset set: end of camera block
inline constexpr float DefaultFovDeg        = 60.0f;
}

namespace Cinemachine {
// CinemachineCore class -> static_fields(+0xB8) -> core instance at +0x08
inline constexpr std::uintptr_t CoreInstance          = 0x08;
inline constexpr std::uintptr_t BrainList             = 0x10; // List<CinemachineBrain>
inline constexpr std::uintptr_t BrainActiveCameraPrev = 0xA0; // Brain.mActiveCameraPreviousFrame
inline constexpr std::uintptr_t BrainFov              = 0xB0; // vertical FOV degrees
inline constexpr std::uintptr_t BrainStateLensFov     = 0xB0; // new offset set alias
}

namespace Fov {
inline constexpr std::uintptr_t BrainActiveCamera = 0xA0;  // Brain.mActiveCameraPreviousFrame
inline constexpr std::uintptr_t VcamLensFov       = 0xB8;  // VirtualCamera.m_Lens.FieldOfView
inline constexpr std::uintptr_t MixCameras        = 0xA8;  // MixingCamera._cameras List
inline constexpr std::uintptr_t MixupMixer        = 0x10;  // MixingCameraBlendUpdater._mixingCamera
inline constexpr std::uintptr_t BeuMixup          = 0x100; // BattleEntitiesUpdater._mixingCameraBlendUpdater
inline constexpr std::uintptr_t BeuUpdaters       = 0x30;  // BattleEntitiesUpdater._entitiesModelsUpdaters dict
inline constexpr std::uintptr_t BeuViewUpdaters   = 0x38;  // BattleEntitiesUpdater._entitiesViewsUpdaters dict
inline constexpr std::uintptr_t AimBrain          = 0x48;  // BattleAimTargetUpdater._cinemachineBrain
}

// ------------------------------------------------------------------
// Local inventory (live verified)
// ------------------------------------------------------------------
namespace CharacterInventoryModel {
inline constexpr std::uintptr_t CellsSize  = 0x10; // InventoryCellsSizeDescription*
inline constexpr std::uintptr_t Backpack   = 0x20; // EquipSlotModel*
inline constexpr std::uintptr_t BaseLines  = 0x28; // int32
}

namespace InventoryCellsSizeDescription {
inline constexpr std::uintptr_t Columns       = 0x20; // int32
inline constexpr std::uintptr_t MaximumLines  = 0x24; // int32
}

namespace InventorySlotsModel {
inline constexpr std::uintptr_t Models = 0x18; // Dictionary<desc, slot>
}

namespace InventorySlotDescription {
inline constexpr std::uintptr_t Id    = 0x10; // managed string
inline constexpr std::uintptr_t Index = 0x18; // int32
}

namespace InventorySlotModel {
inline constexpr std::uintptr_t Item  = 0x18; // ItemModel*
inline constexpr std::uintptr_t Stack = 0x20; // StackModel*
}

namespace InventoryItemModel {
inline constexpr std::uintptr_t Data = 0x10; // InventorySlotData*
}

namespace InventoryStackModel {
inline constexpr std::uintptr_t Data = 0x10; // InventorySlotData*
}

namespace InventorySlotData {
inline constexpr std::uintptr_t Value = 0x18; // inherited packed uint32
}

namespace PrimitiveData {
inline constexpr std::uintptr_t ModelData = 0x10; // new offset set: primitive model -> data
inline constexpr std::uintptr_t value = 0x18; // verified inflated wrapper
}

// Packed InventorySlot: durability bits 0..3, payload 4..18, item 19..31.
namespace PackedSlot {
inline constexpr std::uint32_t DurabilityBits = 4;
inline constexpr std::uint32_t PayloadBits    = 15;
inline constexpr std::uint32_t ItemBits       = 13;
inline constexpr std::uint32_t DurabilityMask = 0xF;
inline constexpr std::uint32_t PayloadMask    = 0x7FFF;
inline constexpr std::uint32_t ItemMask       = 0x1FFF;
inline constexpr std::uint32_t DurabilityShift = 0;
inline constexpr std::uint32_t PayloadShift    = 4;
inline constexpr std::uint32_t ItemShift       = 19;
}

namespace InventoryRva {
inline constexpr std::uintptr_t SlotItemGetter      = 0x048D1CB0;
inline constexpr std::uintptr_t StackValueGetter    = 0x048D1130;
}

// ------------------------------------------------------------------
// Item catalog and cash (live verified, except rarity mapping)
// ------------------------------------------------------------------
namespace InventoryItemDescription {
inline constexpr std::uintptr_t Id          = 0x10; // inherited string Id
inline constexpr std::uintptr_t Index       = 0x18; // int32
inline constexpr std::uintptr_t EnumItemIndex = 0x18; // new offset set alias
inline constexpr std::uintptr_t CellWidth   = 0x24; // int32
inline constexpr std::uintptr_t CellHeight  = 0x28; // int32
inline constexpr std::uintptr_t StackSize   = 0x2C; // int32
inline constexpr std::uintptr_t Rarity      = 0x30; // inline int32 (metadata)
inline constexpr std::uintptr_t IsStackable = 0x34; // bool
inline constexpr std::uintptr_t InventoryLines = 0x58; // int32
}

namespace InventoryItemDescriptions {
inline constexpr std::uintptr_t StaticItemEnum = 0x00;
inline constexpr std::uintptr_t StaticCash1    = 0xA0;
}

// Rarity names are declared, but numeric constants are not established.
namespace Rarity {
inline constexpr int NoRare = 0;
inline constexpr int Common = 1;
inline constexpr int Uncommon = 2;
inline constexpr int Rare = 3;
inline constexpr int Epic = 4;
inline constexpr int Legendary = 5;
inline constexpr int Exotic = 6;
}

// ------------------------------------------------------------------
// Held item / vehicle (metadata)
// ------------------------------------------------------------------
namespace ItemInHandsModel {
inline constexpr std::uintptr_t Current = 0x10; // IInventoryItemModel*
}

namespace EquipItemModel {
inline constexpr std::uintptr_t Data = 0x10; // wrapper holding item-definition ref
}

namespace InVehicleModel {
inline constexpr std::uintptr_t EntityId    = 0x10; // wrapper
inline constexpr std::uintptr_t SeatSlot    = 0x18; // wrapper
inline constexpr std::uintptr_t VehicleType = 0x20; // wrapper
}

namespace VehicleSeatData {
inline constexpr std::uintptr_t Occupied = 0x20; // wrapper
inline constexpr std::uintptr_t EntityId = 0x28; // wrapper
}

// ------------------------------------------------------------------
// World entities (metadata)
// ------------------------------------------------------------------
namespace WorldEntitiesModel {
inline constexpr std::uintptr_t NotSpawnedBattleCharacters = 0x480;inline constexpr std::uintptr_t BattleCharacters           = 0x488;
inline constexpr std::uintptr_t Containers                 = 0x490;
inline constexpr std::uintptr_t AccessEntities             = 0x498;
inline constexpr std::uintptr_t SecurityAlarms             = 0x5E0;
inline constexpr std::uintptr_t DroppedLootBags            = 0x4A0; // old "Loots"
inline constexpr std::uintptr_t Loots                      = 0x4A0;
inline constexpr std::uintptr_t VehicleLoots               = 0x4A8;
inline constexpr std::uintptr_t Doors                      = 0x4B0;
inline constexpr std::uintptr_t Vehicles                   = 0x4C0;
inline constexpr std::uintptr_t Cars                       = 0x4C8;
inline constexpr std::uintptr_t Helicopters                = 0x4D0;
inline constexpr std::uintptr_t MetalDetectors             = 0x4E8;
inline constexpr std::uintptr_t StaticLootObjects          = 0x4F0;
inline constexpr std::uintptr_t RandomLootObjects          = 0x4F8;
inline constexpr std::uintptr_t LootNodes                  = 0x500;
inline constexpr std::uintptr_t VehicleTrunks              = 0x510;
inline constexpr std::uintptr_t Cargos                     = 0x518;
inline constexpr std::uintptr_t CargosInstance             = 0x0C8; // plain Dictionary, fallback when the ReadOnly view will not open
inline constexpr std::uintptr_t BuildingCargos             = 0x558; // ReadOnly.Dictionary<int, IBuildingCargoModel> - the one that actually yields cargo
inline constexpr std::uintptr_t CollectionTables           = 0x528;
inline constexpr std::uintptr_t SafeDoors                  = 0x5C8;
inline constexpr std::uintptr_t StorageBoxes               = 0x560;
inline constexpr std::uintptr_t PlotContainers             = 0x578;
inline constexpr std::uintptr_t Shelvings                  = 0x580;
inline constexpr std::uintptr_t MoneyWorkbenches           = 0x530;
inline constexpr std::uintptr_t Grenades                   = 0x620;
inline constexpr std::uintptr_t SettlementCash             = 0x650;
inline constexpr std::uintptr_t FurnitureLoots             = 0x6A0;
inline constexpr std::uintptr_t BuildingLoots              = 0x6B8;
inline constexpr std::uintptr_t CashLootNodes              = 0x6E8;
inline constexpr std::uintptr_t CargoSellers               = 0x858;
inline constexpr std::uintptr_t BarterTraders              = 0x8A8;
inline constexpr std::uintptr_t FirstAidCabinetModels      = 0x710;
inline constexpr std::uintptr_t CryptoWorkbenchesPublic    = 0x758;
inline constexpr std::uintptr_t PlotLoots                  = 0x770;
inline constexpr std::uintptr_t LocationSecurityAlarms     = 0x7B0; // direct 0x320
inline constexpr std::uintptr_t SecurityPanels             = 0x508;
inline constexpr std::uintptr_t CryptoWorkbenchesRO        = 0x758;
inline constexpr std::uintptr_t CargoOpenWorkbenches       = 0x538; // direct 0xE0
inline constexpr std::uintptr_t CargoExchangeWorkbenches   = 0x548; // direct 0xF0
inline constexpr std::uintptr_t CargoProductionWorkbenches = 0x740; // direct 0x2C0
inline constexpr std::uintptr_t CargoChargeWorkbenches     = 0x750; // direct 0x2D0
inline constexpr std::uintptr_t ArchitectTables            = 0x768; // direct 0x2E8
inline constexpr std::uintptr_t Buyers                     = 0x720;
inline constexpr std::uintptr_t CharacterLaunderers        = 0x8B0; // direct 0x458
inline constexpr std::uintptr_t CashWithdrawal             = 0x8B8; // direct 0x460
inline constexpr std::uintptr_t BankManagers               = 0x8C0; // direct 0x468
inline constexpr std::uintptr_t InteractEntities           = 0x5B8;
inline constexpr std::uintptr_t UnlockEntities             = 0x5A0;
inline constexpr std::uintptr_t BreachEntities             = 0x5A8;
inline constexpr std::uintptr_t LocationDoors              = 0x690; // direct 0x210
inline constexpr std::uintptr_t SafeDoorsRO                = 0x5C8;
inline constexpr std::uintptr_t DefenseBlockPublicModels   = 0x6F8;
inline constexpr std::uintptr_t HideObjects               = 0x588;
}

namespace HideObjectModel {
inline constexpr std::uintptr_t EntityId    = 0x10; // int, -1 if empty
inline constexpr std::uintptr_t Description = 0x18; // LocationHideObjectDescription
}

namespace DefenseBlockPublicModel {
inline constexpr std::uintptr_t DescriptionModel = 0x10;
inline constexpr std::uintptr_t RaidLockTs       = 0x18; // IPrimitiveModel<long>
inline constexpr std::uintptr_t IsRaided         = 0x20; // IPrimitiveModel<bool>
inline constexpr std::uintptr_t IsSlotsEmpty     = 0x28; // IPrimitiveModel<bool>
}

// ------------------------------------------------------------------
// Plot / house models
// ------------------------------------------------------------------
namespace PlotModel {
inline constexpr std::uintptr_t _data              = 0x10;
inline constexpr std::uintptr_t Id                 = 0x18;
inline constexpr std::uintptr_t PlotSlotDescription = 0x20;
inline constexpr std::uintptr_t PlotDescription    = 0x28;
inline constexpr std::uintptr_t MainBuilding       = 0x58;
inline constexpr std::uintptr_t CompoundWall       = 0x68;
inline constexpr std::uintptr_t Outbuildings       = 0x78; // Dictionary<OutbuildingDescription, OutbuildingModel>
}

namespace PlotDescription {
inline constexpr std::uintptr_t Position    = 0x10; // inline Vector3
inline constexpr std::uintptr_t Orientation = 0x1C; // inline Quaternion
}

namespace PlotData {
inline constexpr std::uintptr_t OwnerPublicId     = 0x28;
inline constexpr std::uintptr_t MainBuildingSlot  = 0x40;
inline constexpr std::uintptr_t CompoundWallSlot  = 0x48;
inline constexpr std::uintptr_t OutbuildingSlots  = 0x50;
inline constexpr std::uintptr_t MainBuilding      = 0x58;
inline constexpr std::uintptr_t Outbuildings      = 0x60;
inline constexpr std::uintptr_t CompoundWall      = 0x68;
}

namespace SettlementPlotCommonPartData {
inline constexpr std::uintptr_t SpotIndex       = 0x20;
inline constexpr std::uintptr_t IsLocked        = 0x28;
inline constexpr std::uintptr_t OwnerPublicId   = 0x38;
inline constexpr std::uintptr_t OwnerNickname   = 0x40; // wrapper string
inline constexpr std::uintptr_t OwnerClanId     = 0x48;
inline constexpr std::uintptr_t OwnerClanName   = 0x50; // wrapper string
inline constexpr std::uintptr_t OwnerClanTag    = 0x58; // wrapper string
}

namespace PlotSlotModel {
inline constexpr std::uintptr_t MainBuildingSlot   = 0x10;
inline constexpr std::uintptr_t CompoundWallSlot   = 0x18;
inline constexpr std::uintptr_t OutbuildingSlots   = 0x20;
inline constexpr std::uintptr_t _commonPartData    = 0x30;
inline constexpr std::uintptr_t _clientPartData    = 0x38;
inline constexpr std::uintptr_t PlotSlotDescription = 0x40;
}

namespace PlotEntityModel {
inline constexpr std::uintptr_t ServerModel         = 0x18; // PlotModel
inline constexpr std::uintptr_t PlotSlotModel       = 0x20;
}

namespace MainBuildingModel {
inline constexpr std::uintptr_t DescriptionModel         = 0x10;
inline constexpr std::uintptr_t StorageSlots             = 0x38;
inline constexpr std::uintptr_t Storages                 = 0x40;
inline constexpr std::uintptr_t ShelvingSlots            = 0x48;
inline constexpr std::uintptr_t Shelvings                = 0x50;
inline constexpr std::uintptr_t MoneyWorkbench           = 0x60;
inline constexpr std::uintptr_t Doors                    = 0x80; // Dict<slot, BuilderDoorModel>
inline constexpr std::uintptr_t DefenseBlockPublicModel  = 0xA8;
inline constexpr std::uintptr_t CargoOpenWorkbenches     = 0xC0;
inline constexpr std::uintptr_t CargoExchangeWorkbenches = 0xC8;
inline constexpr std::uintptr_t LaunderingCableModel     = 0xD0;
}

namespace OutbuildingModel {
inline constexpr std::uintptr_t DescriptionModel         = 0x10;
inline constexpr std::uintptr_t StorageSlots             = 0x48;
inline constexpr std::uintptr_t Storages                 = 0x50;
inline constexpr std::uintptr_t ShelvingSlots            = 0x58;
inline constexpr std::uintptr_t Shelvings                = 0x60;
inline constexpr std::uintptr_t Doors                    = 0x80; // Dict<slot, BuilderDoorModel>
inline constexpr std::uintptr_t DefenseBlockPublicModel  = 0x98;
inline constexpr std::uintptr_t CargoOpenWorkbenches     = 0xB0;
inline constexpr std::uintptr_t CargoExchangeWorkbenches = 0xB8;
inline constexpr std::uintptr_t CryptoWorkbenchModels    = 0xC0;
inline constexpr std::uintptr_t CargoProductionWorkbenches = 0xC8;
inline constexpr std::uintptr_t CargoChargeWorkbenches   = 0xD0;
}

namespace CompoundWallModel {
inline constexpr std::uintptr_t DescriptionModel        = 0x10;
inline constexpr std::uintptr_t Doors                   = 0x28; // Dict<slot, BuilderDoorModel>
inline constexpr std::uintptr_t DefenseBlockPublicModel = 0x58;
}

namespace DescriptionModelT {
inline constexpr std::uintptr_t Value = 0x10; // T* (the description ref)
}

namespace IdentifiedBase {
inline constexpr std::uintptr_t Id    = 0x10; // System.String
inline constexpr std::uintptr_t Index = 0x18; // int32
}

namespace DoorModelOffset {
inline constexpr std::uintptr_t State = 0x30; // DoorStateModel
}

namespace DoorStateModelOffset {
inline constexpr std::uintptr_t _state = 0x10; // IPrimitiveData<DoorStateDescription>
}

namespace ContainerModel {
inline constexpr std::uintptr_t Id          = 0x10;
inline constexpr std::uintptr_t Description = 0x18; // LocationContainerDescription*
inline constexpr std::uintptr_t Position    = 0x28; // PositionModel*; xyz at +0x10
inline constexpr std::uintptr_t IsEmpty     = 0x38; // bool primitive wrapper
inline constexpr std::uintptr_t BackingField = 0x50; // ketamine.cc b27148287; property name lost in export
}

namespace LootModel {
inline constexpr std::uintptr_t Id        = 0x10;
inline constexpr std::uintptr_t Transform = 0x20; // TransformModel*
}

namespace TransformModel {
inline constexpr std::uintptr_t X = 0x10; // scalar position wrapper/float
inline constexpr std::uintptr_t Y = 0x18;
inline constexpr std::uintptr_t Z = 0x20;
}

namespace StaticLootObjectModel {
inline constexpr std::uintptr_t Description = 0x18; // V3 position at +0x30
}

namespace StaticLootObjectDescription {
inline constexpr std::uintptr_t LootItemFunc = 0x28; // Func<LootObjectItemDescription> delegate
}

namespace RandomLootObjectModel {
inline constexpr std::uintptr_t Item        = 0x18; // IPrimitiveData<LootObjectItemDescription>
inline constexpr std::uintptr_t Description = 0x20; // V3 position at +0x24
}

// LootObjectItemDescription (EnumItem) -> Func<InventoryItemDescription> at 0x20.
// Following it is what yields the tiered item id ("starh_m2") and its rarity.
// ------------------------------------------------------------------
// Loot-Reveal (lesend)
//
// Beim Oeffnen eines Containers erzeugt InventoryRevealModel.CreateRevealModel
// das Reveal-Modell mit dem VOLLSTAENDIGEN Inhalt als Dictionary<int,string>
// (Slot -> Item-Id).  Die Oberflaeche deckt daraus nur nach und nach auf und
// zaehlt das in RevealingCount mit.  Der Inhalt steht also von Anfang an im
// Speicher und laesst sich ohne Schreibzugriff lesen -- anders als Veox'
// Variante, die die Reveal-Dauer auf null patcht und dafuer eine
// schreibfaehige Karte braucht.
//
// Kette: GlobalModel -> InventoryRevealModels -> InventoryRevealModel
//        -> Dictionary<long, RevealContainerModel> -> _snapshot
// ------------------------------------------------------------------
namespace GlobalModelFields {
inline std::uintptr_t InventoryRevealModels = 0x3D8;
}

namespace InventoryRevealModels {
inline std::uintptr_t Permanent = 0x10;  // InventoryRevealModel
inline std::uintptr_t Temporary = 0x18;  // InventoryRevealModel
inline constexpr std::uintptr_t IsLoaded  = 0x20;
}

namespace InventoryRevealModel {
inline constexpr std::uintptr_t Capacity   = 0x10;
inline constexpr std::uintptr_t Queue      = 0x18;  // Queue<long>
inline std::uintptr_t Dictionary = 0x20;  // Dictionary<long, IRevealContainerModel>
}

namespace RevealContainerModel {
inline std::uintptr_t Snapshot       = 0x10;  // Dictionary<int, string>
inline std::uintptr_t Slot           = 0x18;
inline std::uintptr_t RevealingCount = 0x1C;
}

// Game.Battle.Inventory.Reveal -- der echte Aufdeck-Mechanismus.
// InventoryCellsRevealUpdater haelt die Slot-Updater und das
// ScriptableObject mit der Zellen-Verzoegerung.  Das ScriptableObject ist
// ueber Il2Cpp-Statics NICHT erreichbar (ein Unity-Asset hat keine statische
// Singleton-Instanz), wohl aber ueber dieses Feld -- deshalb scheiterte die
// bisherige Auflsoung immer.
namespace InventoryCellsRevealUpdater {
inline std::uintptr_t Updaters        = 0x20; // List<IUpdater>
inline std::uintptr_t RevealModel     = 0x28; // IRevealContainerModel
inline std::uintptr_t ViewDescriptions = 0x30; // InventoryRevealViewDescriptions
}

// Zustandsmaschine pro Slot: Close(0) -> Scan(1) -> Preview(2) -> Open(3).
// OnUpdate vergleicht die Endzeiten mit der Spielzeit und schaltet weiter.
// Dauern UND Endzeiten auf 0 lassen jede Phase im naechsten Update fertig
// werden, ohne einen Uebergang zu ueberspringen.  Shine und IconReveal sind
// Nullable<float>, also Wert dann hasValue -- geschrieben wird nur der Wert.
namespace InventoryCellsRevealSlotUpdater {
inline std::uintptr_t State              = 0x80;
inline std::uintptr_t ScanDuration       = 0x84;
inline std::uintptr_t ShineDuration      = 0x88; // Nullable<float>.value
inline std::uintptr_t IconRevealDuration = 0x90; // Nullable<float>.value
inline std::uintptr_t ScanEndTime        = 0x98;
inline std::uintptr_t ShineEndTime       = 0x9C;
inline std::uintptr_t IconRevealEndTime  = 0xA0;
}

namespace InventoryRevealViewDescriptions_ {
inline std::uintptr_t TimeToOneCellBorder = 0x58;
}

namespace LootObjectItemDescriptionModel {
inline constexpr std::uintptr_t ItemDescriptionFunc = 0x20;
}

namespace LocationLootNodeDescriptionModel {
inline constexpr std::uintptr_t LootNodeDescriptionFunc = 0x28; // Func<LootNodeDescription>
inline constexpr std::uintptr_t Position                = 0x38;
}

namespace LocationContainerDescriptionModel {
inline constexpr std::uintptr_t ContainerDescriptionFunc = 0x28; // Func<ContainerDescription>
inline constexpr std::uintptr_t Position                 = 0x30;
}

namespace VehicleModel {
inline constexpr std::uintptr_t Transform   = 0x28;
inline constexpr std::uintptr_t Description = 0x118;
}

namespace VehicleTransformModel {
inline constexpr std::uintptr_t Position = 0x10; // primitive<Vector3> wrapper
}

namespace CarModel {
inline constexpr std::uintptr_t Transform   = 0xC0;
inline constexpr std::uintptr_t Description = 0x78;
inline constexpr std::uintptr_t BackingField = 0x10; // ketamine.cc b27148287; property name lost in export
}

namespace HelicopterModel {
inline constexpr std::uintptr_t Transform   = 0x70;
inline constexpr std::uintptr_t Description = 0x48;
inline constexpr std::uintptr_t BackingField = 0x188; // ketamine.cc b27148287; property name lost in export
}

namespace GrenadeModel {
inline constexpr std::uintptr_t Description = 0x18;
inline constexpr std::uintptr_t Transform   = 0x30; // GrenadeTransformModel*
}

namespace GrenadeTransformModel {
inline constexpr std::uintptr_t Position = 0x18; // inline V3
}

// ------------------------------------------------------------------
// Extra world / valuable models (new metadata dump)
// Positions are inline Vector3 fields inside the description model.
// ------------------------------------------------------------------
namespace LootNodeModel {
inline constexpr std::uintptr_t Description         = 0x10;
inline constexpr std::uintptr_t DescriptionPosition = 0x38;
}

namespace SafeDoorModel {
inline constexpr std::uintptr_t _isUnlocked         = 0x10; // IPrimitiveData<bool>
inline constexpr std::uintptr_t _unlockEndTs        = 0x18; // IPrimitiveData<long>
inline constexpr std::uintptr_t Description         = 0x28;
inline constexpr std::uintptr_t DescriptionPosition = 0x14;
inline constexpr std::uintptr_t ShouldSwitchState   = 0x30; // bool
}

namespace StorageBoxModel {
inline constexpr std::uintptr_t DescriptionModel    = 0x20;
inline constexpr std::uintptr_t DescriptionPosition = 0x34;
}

namespace ShelvingModel {
inline constexpr std::uintptr_t DescriptionModel    = 0x18;
inline constexpr std::uintptr_t DescriptionPosition = 0x20;
}

namespace CollectionTableModel {
inline constexpr std::uintptr_t DescriptionModel    = 0x10;
inline constexpr std::uintptr_t DescValue           = 0x10; // LocationCollectionTableDescription
inline constexpr std::uintptr_t Position            = 0x20; // Vector3
inline constexpr std::uintptr_t Orientation         = 0x2C; // Vector3
inline constexpr std::uintptr_t DescriptionPosition = 0x20;
inline constexpr std::uintptr_t RewardModel         = 0x30;
}

namespace PlotContainerModel {
inline constexpr std::uintptr_t Description         = 0x10;
inline constexpr std::uintptr_t DescriptionPosition = 0x50;
}

namespace CashLootNodeModel {
inline constexpr std::uintptr_t CashAmountData      = 0x10; // CashAmountData -> +0x18 _value
inline constexpr std::uintptr_t Description         = 0x18; // LocationCashLootNodeDescription
inline constexpr std::uintptr_t DescriptionPosition = 0x24;
inline constexpr std::uintptr_t Position            = 0x24;
}

namespace SettlementCashModel {
inline constexpr std::uintptr_t Data                = 0x10; // SettlementCashPublicData
inline constexpr std::uintptr_t Description         = 0x18; // LocationSettlementCashDescription
inline constexpr std::uintptr_t DescriptionPosition = 0x1C;
inline constexpr std::uintptr_t EntityId            = 0x10; // int32
inline constexpr std::uintptr_t TaxEntityId         = 0x14; // int32
inline constexpr std::uintptr_t ConquestEntityId    = 0x18; // int32
inline constexpr std::uintptr_t CashPoint           = 0x1C; // Vector3
inline constexpr std::uintptr_t TaxPoint            = 0x28; // Vector3
inline constexpr std::uintptr_t ConquestPoint       = 0x34; // Vector3
}

namespace SettlementCashPublicData {
inline constexpr std::uintptr_t TaxCashAmount       = 0x28; // IntData -> +0x18 _value
inline constexpr std::uintptr_t CashAmount          = 0x50; // IntData -> +0x18 _value
}

namespace MoneyWorkbenchModel {
inline constexpr std::uintptr_t Data                = 0x10; // MoneyWorkbenchData
inline constexpr std::uintptr_t DescriptionModel    = 0x20; // DescriptionModel<LocationMoneyWorkbenchDescription>
inline constexpr std::uintptr_t DescValue           = 0x10; // LocationMoneyWorkbenchDescription
inline constexpr std::uintptr_t Position            = 0x20; // Vector3
inline constexpr std::uintptr_t Orientation         = 0x2C; // Vector3
inline constexpr std::uintptr_t DescriptionPosition = 0x20;
}

namespace MoneyWorkbenchData {
inline constexpr std::uintptr_t DirtyAmount         = 0x20; // CashAmountData -> +0x18 _value
inline constexpr std::uintptr_t CleanAmount         = 0x28; // CashAmountData -> +0x18 _value
}

namespace CashAmountData {
inline constexpr std::uintptr_t Value               = 0x18; // int32
}

namespace DroppedBagModel {
inline constexpr std::uintptr_t Transform        = 0x20;
inline constexpr std::uintptr_t InteractPosition = 0x28;
inline constexpr std::uintptr_t BagDescription   = 0x30; // IPrimitiveModel<CharacterBagDescription>
inline constexpr std::uintptr_t Role             = 0x38; // IPrimitiveModel<PlayerRoleDescription>
}

namespace VehicleLootModel {
inline constexpr std::uintptr_t Transform        = 0x20;
inline constexpr std::uintptr_t InteractPosition = 0x28;
inline constexpr std::uintptr_t HasCargo         = 0x38; // IPrimitiveModel<bool>
}

namespace CargoModel {
inline constexpr std::uintptr_t Description      = 0x28; // CargoDescription (EnumItem -> Identified)
inline constexpr std::uintptr_t Transform        = 0x30;
inline constexpr std::uintptr_t InteractPosition = 0x38;
}

// CargoDescription is an EnumItem (id string at IdentifiedBase::Id) that also
// carries the game's own coin values for that cargo type.
namespace BuildingCargoModel {
inline constexpr std::uintptr_t Description = 0x18; // LocationStaticCargoDescription / LocationRandomCargoDescription
}

namespace LocationStaticCargoDescriptionModel {
inline constexpr std::uintptr_t Position            = 0x24; // inline Vector3
inline constexpr std::uintptr_t CargoDescriptionFunc = 0x30; // Func<CargoDescription>
}

namespace CargoDescriptionModel {
inline constexpr std::uintptr_t Rare                 = 0x20; // RarityItem (int enum)
inline constexpr std::uintptr_t ArrestCoinsReward    = 0x30; // int32
inline constexpr std::uintptr_t ExchangeCoinsReward  = 0x34; // int32
}

// RarityItem: 0 none, 1 Common, 2 Uncommon, 3 Rare, 4 Epic, 5 Legendary, 6 Exotic.
namespace InventoryItemDescriptionModel {
inline constexpr std::uintptr_t Rarity               = 0x30; // RarityItem (int enum)
inline constexpr std::uintptr_t BasePriceFunc        = 0x78; // Func<int>
inline constexpr std::uintptr_t SellPriceModifierFunc = 0x80; // Func<InventoryItemSellPriceModifier>
inline constexpr std::uintptr_t SellPriceFunc        = 0x88; // Func<int> - the price the game pays
}

namespace InventoryItemSellPriceModifierModel {
inline constexpr std::uintptr_t Modifier = 0x20; // float
}

namespace PlotLootModel {
inline constexpr std::uintptr_t Position = 0x18;
}

namespace FurnitureLootModel {
inline constexpr std::uintptr_t Position = 0x18;
}

namespace BuildingLootModel {
inline constexpr std::uintptr_t Position = 0x18;
}

// ------------------------------------------------------------------
// ------------------------------------------------------------------
// Verified player state, inventory, currency & experimental writes
// ------------------------------------------------------------------
namespace WeaponReloadModel {
inline constexpr std::uintptr_t State = 0x10; // ReferenceData -> +0x18 non-null when reloading
inline constexpr std::uintptr_t EndTs = 0x18; // TimestampData (+0x18 i64)
}

namespace KnockdownModel {
inline constexpr std::uintptr_t EndTs           = 0x10; // TimestampData (+0x18 i64)
inline constexpr std::uintptr_t IsKnockedForward = 0x18; // BoolData (+0x18 u8)
}

namespace KnockdownLeaveStateModel {
inline constexpr std::uintptr_t IsActive = 0x10; // bool (plain stored field)
}

namespace CoinsByDataModel {
inline constexpr std::uintptr_t Data  = 0x10; // IntData (+0x18 i32)
inline constexpr std::uintptr_t Value = 0x18;
}

namespace RobberInventoryCostModel {
inline constexpr std::uintptr_t CharacterInventory      = 0x10;
inline constexpr std::uintptr_t VehicleInventory        = 0x14;
inline constexpr std::uintptr_t CharacterEquip          = 0x18;
inline constexpr std::uintptr_t CharacterInventoryCash  = 0x1C;
inline constexpr std::uintptr_t CharacterInventoryItems = 0x20;
inline constexpr std::uintptr_t VehicleInventoryCash    = 0x24;
inline constexpr std::uintptr_t VehicleInventoryItems   = 0x28;
}

namespace EquipSlotsModel {
inline constexpr std::uintptr_t Models            = 0x10; // Dictionary<EquipSlotDescription, EquipSlotModel>
inline constexpr std::uintptr_t SlotDescriptionId = 0x10;
inline constexpr std::uintptr_t ItemModel         = 0x18;
inline constexpr std::uintptr_t DurabilityModel   = 0x20;
}

namespace PocketsModel {
inline constexpr std::uintptr_t Slots      = 0x20; // -> +0x10 Dictionary<PocketSlotDescription, PocketSlotModel>
inline constexpr std::uintptr_t Models     = 0x10;
inline constexpr std::uintptr_t ItemModel  = 0x18;
inline constexpr std::uintptr_t StackModel = 0x20;
}

namespace InitArmorModel {
inline constexpr std::uintptr_t HasArmor = 0x10; // BoolData (+0x18)
inline constexpr std::uintptr_t Amount   = 0x18; // IntData (+0x18)
}

namespace StaminaModel {
inline constexpr std::uintptr_t Amount            = 0x18; // IntData (+0x18)
inline constexpr std::uintptr_t DecreaseDirection = 0x20; // BoolData (+0x18)
inline constexpr std::uintptr_t Config            = 0x28; // BattleCharacterStaminaConfig
inline constexpr std::uintptr_t ConfigWaste       = 0x10; // float
inline constexpr std::uintptr_t ConfigRecovery    = 0x14; // float
}

namespace BattleCharacterConfig {
inline constexpr std::uintptr_t SprintCooldownTime        = 0x70; // float
inline constexpr std::uintptr_t MaxSprintAngleDot         = 0x78; // float
inline constexpr std::uintptr_t EmptyHandsCharacterSpeed  = 0x90;
inline constexpr std::uintptr_t CargoCharacterSpeed       = 0x98;
inline constexpr std::uintptr_t BackingField = 0x10; // ketamine.cc b27148287; property name lost in export
}

namespace SprintModel {
inline constexpr std::uintptr_t TransitionTime = 0x28; // float
inline constexpr std::uintptr_t CooldownTime   = 0x30; // float
}

namespace CrouchModel {
inline constexpr std::uintptr_t TransitionTime = 0x20; // float
}

namespace InventoryProgressItemModel {
inline constexpr std::uintptr_t Progress    = 0x10; // float
inline constexpr std::uintptr_t ReloadEndTs = 0x18; // i64
}

namespace InventoryIntentionModel {
inline constexpr std::uintptr_t Now    = 0xA0; // SetNow -> +0x10 i64 _time (ms)
inline constexpr std::uintptr_t TimeMs = 0x10;
}

namespace ProlongedInteractionDialogModel {
inline constexpr std::uintptr_t Progress = 0x18; // float
}

namespace ProlongedInteractionModel {
inline constexpr std::uintptr_t EndTs = 0x18; // TimestampData (+0x18 i64)
}

namespace DelayedUseActionModel {
inline constexpr std::uintptr_t StartTs = 0x18; // float
inline constexpr std::uintptr_t EndTs   = 0x28; // float
}

namespace AutoLootAfterBreakModel {
inline constexpr std::uintptr_t AutoLootEndTs = 0x28; // float
}

namespace InventoryRevealViewDescriptions {
// _list liegt laut Dump auf 0x18, nicht auf 0x10.  Die alte Konstante kam
// aus einem frueheren Build und zeigte ins Leere.
inline constexpr std::uintptr_t Items    = 0x18; // List<Pair> _list
inline constexpr std::uintptr_t Size     = 0x18; // int _size
inline constexpr std::uintptr_t Data     = 0x20; // array base
inline constexpr std::uintptr_t Stride   = 0x18;
inline constexpr std::uintptr_t PairDesc = 0x10; // Pair -> Description
inline constexpr std::uintptr_t ScanTime = 0x58; // Description.TimeToOneCellBorder (f32)
inline constexpr std::uintptr_t ShineView     = 0x18; // Description -> ShineView
inline constexpr std::uintptr_t ShineDuration = 0x28; // ShineView.Duration (f32)
inline constexpr std::uintptr_t IconView      = 0x50; // Description -> IconView
inline constexpr std::uintptr_t IconDuration  = 0x18; // IconView.Duration (f32)
}

namespace RadiusInteractEntityModel {
inline constexpr std::uintptr_t PositionModel = 0x10; // XYZ at +0x10..+0x18
}

namespace SecurityAlarmModel {
inline constexpr std::uintptr_t AlarmTs      = 0x10; // TimestampData (+0x18 i64)
inline constexpr std::uintptr_t IsAlarm      = 0x18; // BoolData (+0x18 u8)
inline constexpr std::uintptr_t IsHacked     = 0x20; // BoolData (+0x18 u8)
inline constexpr std::uintptr_t Description  = 0x28;
inline constexpr std::uintptr_t DescEntityId = 0x20; // LocationSecurityAlarmDescription
inline constexpr std::uintptr_t BackingField = 0x28; // ketamine.cc b27148287; property name lost in export
}

namespace SecurityPanelModel {
inline constexpr std::uintptr_t IsHacked    = 0x10; // BoolData (+0x18 u8)
inline constexpr std::uintptr_t Description = 0x18; // LocationPanelDescription
inline constexpr std::uintptr_t DescPos     = 0x30; // Vector3
}

namespace WorkbenchWorldModels {
inline constexpr std::uintptr_t CryptoIsActive          = 0x20; // Primitive<bool>
inline constexpr std::uintptr_t CryptoDescription       = 0x30;
inline constexpr std::uintptr_t CargoOpenDescription    = 0x18; // InteractPoint at +0x38
inline constexpr std::uintptr_t CargoOpenInteractPoint  = 0x38;
inline constexpr std::uintptr_t ArchitectDescription    = 0x10; // Position at +0x14
inline constexpr std::uintptr_t ArchitectDescPos        = 0x14;
}

namespace TraderDescriptions {
inline constexpr std::uintptr_t CargoSellerPos       = 0x28; // LocationCargoSellerDescription
inline constexpr std::uintptr_t BarterTraderPos      = 0x30; // LocationBarterTraderDescription
inline constexpr std::uintptr_t BuyerDescription     = 0x18; // BuyerModel -> Desc -> +0x2C
inline constexpr std::uintptr_t BuyerDescPos         = 0x2C;
inline constexpr std::uintptr_t LaundererInteract    = 0x24; // LocationCharacterLaunderingDescription
inline constexpr std::uintptr_t CashWithdrawalPoint  = 0x1C; // LocationCashWithdrawalDescription
inline constexpr std::uintptr_t BankManagerPoint     = 0x18; // LocationBankManagerDescription
}

namespace AccessEntityModel {
inline constexpr std::uintptr_t InteractPositionModel = 0x20; // XYZ at +0x10
inline constexpr std::uintptr_t PositionModel         = 0x28; // XYZ at +0x10
inline constexpr std::uintptr_t AccessStateModel      = 0x30;
inline constexpr std::uintptr_t AccessGranted         = 0x18; // BoolData (+0x18 u8)
}

namespace DoorModel {
inline constexpr std::uintptr_t State               = 0x30; // DoorStateModel -> 0x10 RefData -> 0x18 Desc -> 0x10 Id
inline constexpr std::uintptr_t Position            = 0x38; // PositionModel (XYZ +0x10)
inline constexpr std::uintptr_t OpenCloseRequest    = 0x48;
inline constexpr std::uintptr_t StateChangeCooldown = 0x58; // +0x10 TimestampData (+0x18 i64)
inline constexpr std::uintptr_t BackingField = 0x90; // ketamine.cc b27148287; property name lost in export
}

namespace LocationDoorModel {
inline constexpr std::uintptr_t UnlockState     = 0x28; // ReferenceData -> +0x18 -> +0x10 Id ("locked"/"unlocked")
inline constexpr std::uintptr_t Description     = 0x30; // LocationDoorDescription
inline constexpr std::uintptr_t DescWorldPos    = 0x30; // Vector3
inline constexpr std::uintptr_t InnerDoorModel  = 0x38;
}

namespace TimedEntityModels {
inline constexpr std::uintptr_t UnlockTime = 0x18; // UnlockEntityModel (i64 ms)
inline constexpr std::uintptr_t CastTime   = 0x18; // BreachEntityModel (i64 ms)
}

// Spawn message declarations (metadata only; no live invocation path)
// ------------------------------------------------------------------
namespace SetInventoryItemCheatMessage {
inline constexpr std::uintptr_t Rva = 0x049C5E60;
inline constexpr std::uintptr_t SlotSource      = 0x20;
inline constexpr std::uintptr_t InventorySlot   = 0x28;
inline constexpr std::uintptr_t EquipSlot       = 0x30;
inline constexpr std::uintptr_t PocketSlot      = 0x38;
inline constexpr std::uintptr_t Item            = 0x40;
inline constexpr std::uintptr_t Count           = 0x48;
inline constexpr std::uintptr_t Ammo            = 0x50;
inline constexpr std::uintptr_t Durability      = 0x58;
inline constexpr std::uintptr_t CumulativePoints = 0x60;
inline constexpr std::uintptr_t EntityId        = 0x68;
}

namespace CheatFillExternalInventoryMessage {
inline constexpr std::uintptr_t Rva  = 0x049B0A60;
inline constexpr std::uintptr_t Item = 0x28;
}

namespace CheatAddCoinsMessage {
inline constexpr std::uintptr_t Rva    = 0x049823E0;
inline constexpr std::uintptr_t Amount = 0x20;
}

// ------------------------------------------------------------------
// Read consistency / session recovery
// ------------------------------------------------------------------
namespace Read {
inline constexpr std::uint64_t ScatterFlags = 0x121;

inline constexpr std::uint64_t RefreshTlbPartial    = 0x2001000400000000ull;
inline constexpr std::uint64_t RefreshTlbFull       = 0x2001080000000000ull;
inline constexpr std::uint64_t RefreshMemory        = 0x2001100000000000ull;
inline constexpr std::uint64_t RefreshSpecificProcess = 0x2002000300000000ull;

inline constexpr std::uint32_t PartialRefreshIntervalMs = 250;
inline constexpr std::uint32_t RecoveryRefreshMinMs     = 500;
inline constexpr std::uint32_t SceneRetryStartMs        = 100;
inline constexpr std::uint32_t SceneRetryMaxMs          = 1000;
inline constexpr std::uint32_t PersistentFailureMs      = 5000;
inline constexpr std::uint32_t ReconnectRetryMs         = 2000;
}

// ------------------------------------------------------------------
// Verified accessor RVAs. These are useful for fingerprint checks; the
// overlay reads memory directly and does not call into the game.
// ------------------------------------------------------------------
namespace AccessorRva {
inline constexpr std::uintptr_t LoadedClassTable = 0x6E7360;
inline constexpr std::uintptr_t FieldsIterator  = 0x72BEE0;
inline constexpr std::uintptr_t MethodsIterator = 0x72CAE9;
inline constexpr std::uintptr_t ClassName       = 0x6460;
inline constexpr std::uintptr_t ClassNamespace  = 0x6470;
inline constexpr std::uintptr_t StaticFields    = 0x2110;
inline constexpr std::uintptr_t InstanceSize    = 0x72C5A0;
inline constexpr std::uintptr_t ClassFlags      = 0x6F9590;
inline constexpr std::uintptr_t FieldOffset     = 0x6DD930;
inline constexpr std::uintptr_t FieldType       = 0x2B8210;
inline constexpr std::uintptr_t MethodToken     = 0x3ABE0;
inline constexpr std::uintptr_t MethodParamCount = 0x6E6BB0;
inline constexpr std::uintptr_t MethodReturnType = 0xCA60;
inline constexpr std::uintptr_t TypeCode        = 0x73E360;
}

// Legacy TypeInfo singletons. The verified root path is Game+0xD0 ->
// GameModel+0x10 -> BattleModel; these remain as a fallback for sessions where
// the Game object has not been located yet.
// BattleModel und BattleEntitiesUpdater: neu aus dem Export (Build 27148287);
// die uebrigen Eintraege stammen noch vom alten Build und sind veraltet.
namespace TypeInfo {
inline constexpr std::uintptr_t UnityCamera                = 0x8176C48;
inline constexpr std::uintptr_t BattleModel                = 0x827EEA0;
inline constexpr std::uintptr_t BattleEntitiesModel        = 0x8245928;
inline constexpr std::uintptr_t BattleEntitiesUpdater      = 0x827B650;
inline constexpr std::uintptr_t BattleCharacterEntityModel = 0x823EC50;
inline constexpr std::uintptr_t PlayerEntityModel          = 0x816DCE8;
inline constexpr std::uintptr_t BattleCameraModel          = 0x823C210;
inline constexpr std::uintptr_t ClientCharacterSlotsModel  = 0x81F2208;
inline constexpr std::uintptr_t GlobalModel                = 0x81BFBA0;
inline constexpr std::uintptr_t WorldEntitiesModel         = 0x82295C8;
inline constexpr std::uintptr_t BattleCharacterModel       = 0x823FFD0;
inline constexpr std::uintptr_t GameModels                 = 0x81B8870;
inline constexpr std::uintptr_t BlindedEffect              = 0x8261180; // new offset set
}


// Die Eingabe-Stufe fuer einen Tick.  Entscheidend sind die drei Zeitversaetze:
// der Client sagt dem Server, gegen welchen Moment der Vergangenheit er den
// Schuss pruefen soll.  Sie stehen so auch im gesendeten BattleInputData
// (dort ShotPlayerTimeOffset 0x30, ShotSimulatedTimeOffset 0x34,
// ShotLookOffset 0x38), sind also keine rein lokalen Werte.
namespace BattleInputModel {
inline constexpr std::uintptr_t LookDirection            = 0x18;  // Vector2, Mausdelta
inline constexpr std::uintptr_t IsLookDirectionChanged   = 0x32;
inline constexpr std::uintptr_t IsShot                   = 0x34;
inline constexpr std::uintptr_t ShotLookOffset           = 0x38;  // int
inline constexpr std::uintptr_t ShotPlayerTimeOffset     = 0x3C;  // int
inline constexpr std::uintptr_t ShotSimulatedTimeOffset  = 0x40;  // int
}

// BattleCharacterModel + 0x88.  Hat anders als LookDirectionModel echte
// Setter, wird von ClearLookDirectionInputSystem und ShotInterpolationSystem
// gepflegt und ist die Quelle, aus der die Schussrichtung entsteht.
namespace LastLookDirectionModel {
inline constexpr std::uintptr_t Yaw       = 0x10;
inline constexpr std::uintptr_t Pitch     = 0x14;
inline constexpr std::uintptr_t Direction = 0x18;  // Vector3
}

// BattleCharacterModel + 0x108.  ShotArgsSystem liest hierher, nicht auf die
// Kamera: _lookDirection ist die Richtung, mit der der Schuss gerechnet wird.
namespace ShotInterpolationModel {
inline constexpr std::uintptr_t Position         = 0x10;  // Vector3
inline constexpr std::uintptr_t LookDirection    = 0x1C;  // Vector3
inline constexpr std::uintptr_t OldPosition      = 0x28;  // Vector3
inline constexpr std::uintptr_t ShotLookOffset   = 0x38;  // long
inline constexpr std::uintptr_t ShotPositionOffset = 0x40; // long
}

// ------------------------------------------------------------------
// ketamine.cc offset set -- Rob Run build 27148287, Unity IL2CPP,
// exported 2026-12-04T18:24:51Z (212 entries: 211 offsets + process name).
// All offsets are instance-field offsets from the object base, the same
// kind as the rest of this file.  Values that already existed here were
// not touched; new fields inside existing namespaces carry the tag
// "ketamine.cc b27148287".  BackingField = compiler-generated property
// backing field whose property name did not survive the export.
// ------------------------------------------------------------------
inline constexpr const char* kKetamineBuild = "27148287";
// Differs from kProcess above.  Not used anywhere; which one is right is unverified.
inline constexpr const wchar_t* kKetamineProcess = L"RobRun.exe";

namespace CameraModel {
inline constexpr std::uintptr_t AlarmTs      = 0x20;
inline constexpr std::uintptr_t IsBroken     = 0x10;
inline constexpr std::uintptr_t Progress     = 0x18;
inline constexpr std::uintptr_t BackingField = 0x28;
}

namespace CharacterCargoModel {
inline constexpr std::uintptr_t Data = 0x10;
}

namespace CharacterInterruptModel {
inline constexpr std::uintptr_t AimStateModel                        = 0x40;
inline constexpr std::uintptr_t AimingModel                          = 0x38;
inline constexpr std::uintptr_t ArmedModel                           = 0xD0;
inline constexpr std::uintptr_t ArrestTargetModel                    = 0xB8;
inline constexpr std::uintptr_t BattleStanceModel                    = 0xC8;
inline constexpr std::uintptr_t BecomeRobberModel                    = 0xA8;
inline constexpr std::uintptr_t BreakColliderModel                   = 0xD8;
inline constexpr std::uintptr_t ContextMenuUseItemModel              = 0x78;
inline constexpr std::uintptr_t CrouchIntention                      = 0x70;
inline constexpr std::uintptr_t CrouchModel                          = 0x48;
inline constexpr std::uintptr_t CrouchRequest                        = 0xF8;
inline constexpr std::uintptr_t EmotionModel                         = 0xF0;
inline constexpr std::uintptr_t EmotionRequest                       = 0xE8;
inline constexpr std::uintptr_t FireModel                            = 0x18;
inline constexpr std::uintptr_t HoldingCellModel                     = 0x140;
inline constexpr std::uintptr_t Id                                   = 0x10;
inline constexpr std::uintptr_t ImmuneStateModel                     = 0x130;
inline constexpr std::uintptr_t InteractModel                        = 0x108;
inline constexpr std::uintptr_t InventoryUseItemModel                = 0x80;
inline constexpr std::uintptr_t InventoryUseItemRequest              = 0x88;
inline constexpr std::uintptr_t ItemActionProcessModel               = 0x50;
inline constexpr std::uintptr_t ItemActionRequest                    = 0x90;
inline constexpr std::uintptr_t ItemInHandsModel                     = 0x118;
inline constexpr std::uintptr_t KnockdownModel                       = 0xE0;
inline constexpr std::uintptr_t LastQuickSlotModel                   = 0x128;
inline constexpr std::uintptr_t MainMenuExitModel                    = 0x58;
inline constexpr std::uintptr_t MeleeAttackModel                     = 0xC0;
inline constexpr std::uintptr_t ProlongedInteractionModel            = 0x148;
inline constexpr std::uintptr_t ReloadIntention                      = 0x68;
inline constexpr std::uintptr_t ReloadParamsModel                    = 0x60;
inline constexpr std::uintptr_t SelectedQuickSlotModel               = 0x120;
inline constexpr std::uintptr_t SelectedQuickSlotRequest             = 0x110;
inline constexpr std::uintptr_t ShotInput                            = 0x100;
inline constexpr std::uintptr_t SprintModel                          = 0x20;
inline constexpr std::uintptr_t SurrenderModel                       = 0xA0;
inline constexpr std::uintptr_t TakeInHandsIntentionOnEquipDelayEnds = 0x138;
inline constexpr std::uintptr_t TargetAiming                         = 0x30;
inline constexpr std::uintptr_t VehicleLeaveModel                    = 0xB0;
inline constexpr std::uintptr_t WeaponReloadEvent                    = 0x98;
inline constexpr std::uintptr_t WeaponReloadModel                    = 0x28;
}

namespace InteractPositionModel {
inline constexpr std::uintptr_t BackingField = 0x18;
}

namespace PlayerBattleModel {
inline constexpr std::uintptr_t BackingField = 0x10;
}

namespace WeaponMagazineModel {
inline constexpr std::uintptr_t EquipAmmo         = 0x18;
inline constexpr std::uintptr_t SelectedQuickSlot = 0x20;
inline constexpr std::uintptr_t WeaponModel       = 0x10;
}

// Raw _fields of WorldEntitiesModel.  Namespace WorldEntitiesModel above holds
// the 0x480+ wrapper offsets; this one holds the underlying fields (the
// "direct" values noted there).
namespace WorldEntitiesModelFields {
inline constexpr std::uintptr_t AccessEntities                                   = 0x28;
inline constexpr std::uintptr_t AlarmLocationDescription                         = 0x320;
inline constexpr std::uintptr_t ArchitectTables                                  = 0x2E8;
inline constexpr std::uintptr_t BankManagers                                     = 0x468;
inline constexpr std::uintptr_t BarterTraders                                    = 0x450;
inline constexpr std::uintptr_t BattleCharacters                                 = 0x18;
inline constexpr std::uintptr_t Bollards                                         = 0x180;
inline constexpr std::uintptr_t Bots                                             = 0x318;
inline constexpr std::uintptr_t BreachEntities                                   = 0x88;
inline constexpr std::uintptr_t BreakableColliderModels                          = 0x338;
inline constexpr std::uintptr_t BreakableColliderSets                            = 0x70;
inline constexpr std::uintptr_t BuilderDoors                                     = 0x218;
inline constexpr std::uintptr_t BuilderLootEntityInventories                     = 0x240;
inline constexpr std::uintptr_t BuilderLootInventories                           = 0x248;
inline constexpr std::uintptr_t BuilderLootInventoryByCargoInventorySlot         = 0x420;
inline constexpr std::uintptr_t BuilderLootInventoryByPageInventory              = 0x418;
inline constexpr std::uintptr_t BuilderLootInventoryOwnerPositions               = 0x430;
inline constexpr std::uintptr_t BuildingCargos                                   = 0x100;
inline constexpr std::uintptr_t BuildingLootByInventory                          = 0x428;
inline constexpr std::uintptr_t BuildingLoots                                    = 0x238;
inline constexpr std::uintptr_t Buildings                                        = 0x190;
inline constexpr std::uintptr_t BuildingsByCumulativeChargers                    = 0x350;
inline constexpr std::uintptr_t BuildingsByLootNodes                             = 0x348;
inline constexpr std::uintptr_t BuyerByInventory                                 = 0x398;
inline constexpr std::uintptr_t BuyerInventories                                 = 0x2A8;
inline constexpr std::uintptr_t Buyers                                           = 0x2A0;
inline constexpr std::uintptr_t CarGarages                                       = 0x200;
inline constexpr std::uintptr_t CargoBuildings                                   = 0x360;
inline constexpr std::uintptr_t CargoChargeWorkbenches                           = 0x2D0;
inline constexpr std::uintptr_t CargoExchangeWorkbenchSlots                      = 0xF8;
inline constexpr std::uintptr_t CargoExchangeWorkbenches                         = 0xF0;
inline constexpr std::uintptr_t CargoExchangers                                  = 0x1B8;
inline constexpr std::uintptr_t CargoInventorySlotIds                            = 0x3C8;
inline constexpr std::uintptr_t CargoInventorySlots                              = 0x1A8;
inline constexpr std::uintptr_t CargoOpenWorkbenchBySlot                         = 0x3B8;
inline constexpr std::uintptr_t CargoOpenWorkbenchSlotByInventory                = 0x3A0;
inline constexpr std::uintptr_t CargoOpenWorkbenchSlotInventories                = 0x178;
inline constexpr std::uintptr_t CargoOpenWorkbenchSlots                          = 0xE8;
inline constexpr std::uintptr_t CargoOpenWorkbenches                             = 0xE0;
inline constexpr std::uintptr_t CargoProductionWorkbenchByResultCargoSlot        = 0x470;
inline constexpr std::uintptr_t CargoProductionWorkbenchResultCargoSlots         = 0x2C8;
inline constexpr std::uintptr_t CargoProductionWorkbenches                       = 0x2C0;
inline constexpr std::uintptr_t CargoSellers                                     = 0x3E0;
inline constexpr std::uintptr_t Cargos                                           = 0xC8;
inline constexpr std::uintptr_t Cars                                             = 0x60;
inline constexpr std::uintptr_t CashLootNodes                                    = 0x268;
inline constexpr std::uintptr_t CashWithdrawal                                   = 0x460;
inline constexpr std::uintptr_t CharacterLaunderers                              = 0x458;
inline constexpr std::uintptr_t CollectionCargos                                 = 0xD0;
inline constexpr std::uintptr_t Collections                                      = 0xD8;
inline constexpr std::uintptr_t ContainerByInventory                             = 0x390;
inline constexpr std::uintptr_t ContainerInventories                             = 0x168;
inline constexpr std::uintptr_t Containers                                       = 0x20;
inline constexpr std::uintptr_t CopEquipBoxes                                    = 0x2B0;
inline constexpr std::uintptr_t CopRewardBoxes                                   = 0x2B8;
inline constexpr std::uintptr_t CryptoWorkbenchPrivateModels                     = 0x2E0;
inline constexpr std::uintptr_t CryptoWorkbenchPublicModels                      = 0x2D8;
inline constexpr std::uintptr_t CumulativeChargersModel                          = 0x258;
inline constexpr std::uintptr_t DefenseBlockPrivateModels                        = 0x280;
inline constexpr std::uintptr_t DefenseBlockPublicModels                         = 0x278;
inline constexpr std::uintptr_t DefenseBlockPublicModelsByEntity                 = 0x448;
inline constexpr std::uintptr_t Doors                                            = 0x48;
inline constexpr std::uintptr_t EnterLeaveVehicleRequests                        = 0x198;
inline constexpr std::uintptr_t FirstAidCabinetModels                            = 0x290;
inline constexpr std::uintptr_t FurnitureLootEntityInventories                   = 0x228;
inline constexpr std::uintptr_t FurnitureLootInventories                         = 0x230;
inline constexpr std::uintptr_t FurnitureLootInventoryByCargoInventorySlot       = 0x410;
inline constexpr std::uintptr_t FurnitureLootInventoryByPageInventory            = 0x408;
inline constexpr std::uintptr_t FurnitureLoots                                   = 0x220;
inline constexpr std::uintptr_t Grenades                                         = 0x1A0;
inline constexpr std::uintptr_t HelicopterGarages                                = 0x208;
inline constexpr std::uintptr_t Helicopters                                      = 0x68;
inline constexpr std::uintptr_t HideObjects                                      = 0x1B0;
inline constexpr std::uintptr_t HoldingCells                                     = 0x298;
inline constexpr std::uintptr_t InteractEntities                                 = 0xA8;
inline constexpr std::uintptr_t KinematicObjectsControllers                      = 0x50;
inline constexpr std::uintptr_t LocationBreakableColliderSets                    = 0x330;
inline constexpr std::uintptr_t LocationBuildings                                = 0x378;
inline constexpr std::uintptr_t LocationContainers                               = 0x328;
inline constexpr std::uintptr_t LocationDoors                                    = 0x210;
inline constexpr std::uintptr_t LocationEventCargoSpawnPoints                    = 0x260;
inline constexpr std::uintptr_t LootInventories                                  = 0x160;
inline constexpr std::uintptr_t LootNodes                                        = 0xB0;
inline constexpr std::uintptr_t LootObjectsBuildings                             = 0x358;
inline constexpr std::uintptr_t LootableObjectGroups                             = 0x310;
inline constexpr std::uintptr_t Loots                                            = 0x38;
inline constexpr std::uintptr_t MetalDetectors                                   = 0x90;
inline constexpr std::uintptr_t MoneyWorkbenches                                 = 0x158;
inline constexpr std::uintptr_t NotSpawnedBattleCharacters                       = 0x10;
inline constexpr std::uintptr_t NpcDescriptions                                  = 0x3C0;
inline constexpr std::uintptr_t OpenCloseRequests                                = 0x78;
inline constexpr std::uintptr_t OutbuildingByCargoProductionWorkbench            = 0x400;
inline constexpr std::uintptr_t OutbuildingByPlotCar                             = 0x3F0;
inline constexpr std::uintptr_t OutbuildingByPlotHelicopter                      = 0x3F8;
inline constexpr std::uintptr_t PersonalRepositoryModels                         = 0x300;
inline constexpr std::uintptr_t PlanningBoardDescriptions                        = 0x3E8;
inline constexpr std::uintptr_t PlayerObservers                                  = 0x1C0;
inline constexpr std::uintptr_t PlotBuilderSlots                                 = 0x1F8;
inline constexpr std::uintptr_t PlotBuilderSlotsEntityIdToParentSlotsEntityId    = 0x438;
inline constexpr std::uintptr_t PlotCars                                         = 0x1D8;
inline constexpr std::uintptr_t PlotContainerByInventory                         = 0x3B0;
inline constexpr std::uintptr_t PlotContainerInventories                         = 0x138;
inline constexpr std::uintptr_t PlotContainers                                   = 0x140;
inline constexpr std::uintptr_t PlotHelicopters                                  = 0x1E0;
inline constexpr std::uintptr_t PlotLaunderingCables                             = 0x2F8;
inline constexpr std::uintptr_t PlotLoots                                        = 0x2F0;
inline constexpr std::uintptr_t PlotSlotByEntity                                 = 0x388;
inline constexpr std::uintptr_t PlotVehicleTrunks                                = 0x1E8;
inline constexpr std::uintptr_t PlotVehicles                                     = 0x1D0;
inline constexpr std::uintptr_t Plots                                            = 0x150;
inline constexpr std::uintptr_t PointsOfInterest                                 = 0x270;
inline constexpr std::uintptr_t PoliceBadgeRepositoryModels                      = 0x308;
inline constexpr std::uintptr_t RandomLootObjects                                = 0xA0;
inline constexpr std::uintptr_t RouletteModels                                   = 0x478;
inline constexpr std::uintptr_t SafeClosePanels                                  = 0x118;
inline constexpr std::uintptr_t SafeDoorBuildings                                = 0x368;
inline constexpr std::uintptr_t SafeDoors                                        = 0x110;
inline constexpr std::uintptr_t SecurityAlarmBuildings                           = 0x370;
inline constexpr std::uintptr_t SecurityAlarms                                   = 0x30;
inline constexpr std::uintptr_t SecurityPanels                                   = 0xB8;
inline constexpr std::uintptr_t SettlementCashModels                             = 0x1C8;
inline constexpr std::uintptr_t ShelvingByCargoInventorySlot                     = 0x440;
inline constexpr std::uintptr_t Shelvings                                        = 0x148;
inline constexpr std::uintptr_t SlotPlotModels                                   = 0x380;
inline constexpr std::uintptr_t StaticLootObjects                                = 0x98;
inline constexpr std::uintptr_t StorageByInventory                               = 0x3A8;
inline constexpr std::uintptr_t StorageInventories                               = 0x130;
inline constexpr std::uintptr_t Storages                                         = 0x128;
inline constexpr std::uintptr_t SubscribeEntities                                = 0x108;
inline constexpr std::uintptr_t UnlockEntities                                   = 0x80;
inline constexpr std::uintptr_t VehicleLootInventories                           = 0x170;
inline constexpr std::uintptr_t VehicleLootInventoryByCargoInventorySlot         = 0x3D8;
inline constexpr std::uintptr_t VehicleLoots                                     = 0x40;
inline constexpr std::uintptr_t VehicleSpawnerModel                              = 0x188;
inline constexpr std::uintptr_t VehicleTrunkInventories                          = 0x1F0;
inline constexpr std::uintptr_t VehicleTrunkInventoriesModelByCargoInventorySlot = 0x3D0;
inline constexpr std::uintptr_t VehicleTrunks                                    = 0xC0;
inline constexpr std::uintptr_t Vehicles                                         = 0x58;
inline constexpr std::uintptr_t VigilantNpc                                      = 0x120;
inline constexpr std::uintptr_t VigilantNpcBuildings                             = 0x340;
inline constexpr std::uintptr_t WaterZones                                       = 0x288;
inline constexpr std::uintptr_t WindowBlindsModel                                = 0x250;
}

} // namespace rr
