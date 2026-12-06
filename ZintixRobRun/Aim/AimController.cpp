#include "pch.h"
#include <chrono>
#include "AimController.h"
#include "ConfigInstance.h"
#include "RobRunReader.h"
#include "RobRunSDK.h"
#include "RobRunMemory.h"
#include "DebugLog.h"
#include "Il2Cpp.h"
#include "Memory.h"
#include "DeviceSession.h"
#include "InputManager.h"
#include "Overlay.h"
#include "imgui.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <unordered_map>

namespace Aim {

namespace {

constexpr float kPi = 3.14159265358979323846f;

// Keep in sync with the labels below. 0 means "always active".
const int kKeys[] = {
    VK_RBUTTON,      // 0: Right Mouse
    VK_LBUTTON,      // 1: Left Mouse
    VK_LMENU,        // 2: Left Alt
    VK_LSHIFT,       // 3: Left Shift
    VK_XBUTTON1,     // 4: Mouse 4
    VK_XBUTTON2,     // 5: Mouse 5
    VK_MBUTTON,      // 6: Middle Mouse
    VK_LCONTROL,     // 7: Left Ctrl
    VK_CAPITAL,      // 8: Caps Lock
    VK_SPACE,        // 9: Space
    VK_TAB,          // 10: Tab
    'C',             // 11: C
    'V',             // 12: V
    'E',             // 13: E
    'F',             // 14: F
    'Q',             // 15: Q
    'X',             // 16: X
    'Z',             // 17: Z
    0x100C,          // 18: Controller LB (CTL_VK_LB)
    0x100D,          // 19: Controller RB (CTL_VK_RB)
    0x1009,          // 20: Controller L3 (CTL_VK_L3)
    0x100A,          // 21: Controller R3 (CTL_VK_R3)
    0                // 22: Always
};
const char* const kKeyNames[] = {
    "Right Mouse",
    "Left Mouse",
    "Left Alt",
    "Left Shift",
    "Mouse 4",
    "Mouse 5",
    "Middle Mouse",
    "Left Ctrl",
    "Caps Lock",
    "Space",
    "Tab",
    "C",
    "V",
    "E",
    "F",
    "Q",
    "X",
    "Z",
    "Controller LB",
    "Controller RB",
    "Controller L3",
    "Controller R3",
    "Always"
};
constexpr int kKeyCount = static_cast<int>(sizeof(kKeys) / sizeof(kKeys[0]));

std::uint64_t g_observation = 0;
int g_lastTarget = -1;
std::uint64_t g_lastTargetSwitchMs = 0;
bool g_wasAiming = false;
DebugInfo g_debug{};

std::uint64_t g_lastSessionGeneration = 0;

// Previous feet position per entity, used for target leading. Kept on the
// render thread because the reader snapshot only carries one position.
struct MotionSample {
    Vector3 position{};
    std::uint64_t tickMs = 0;
    bool valid = false;
};
std::unordered_map<int, MotionSample> g_motion;

bool Held(int keyIndex, const char** source)
{
    if (keyIndex < 0 || keyIndex >= kKeyCount) keyIndex = 0;
    const int vk = kKeys[keyIndex];
    if (vk == 0) {
        if (source) *source = "always";
        return true;
    }

    // Poll every source and OR the results. Short-circuiting on the DMA
    // keyboard was hiding a working device/host input: IsReady() only proves
    // the bitmap address was readable once, not that it points at this
    // session, so IsKeyDown() can legitimately stay false forever.
    // Controller-Tasten (0x1001..) gibt es nur beim Aim-Geraet.
    const bool controllerKey = vk >= 0x1000;
    if (!controllerKey && Keyboard::IsReady() &&
        Keyboard::IsKeyDown(static_cast<std::uint32_t>(vk))) {
        if (source) *source = "DMA keyboard";
        return true;
    }

    bool deviceDown = false;
    if (Base::Hardware::MouseDown(vk, deviceDown) && deviceDown) {
        if (source) *source = "aim device";
        return true;
    }

    auto isHostDown = [](int k) -> bool {
        if ((GetAsyncKeyState(k) & 0x8000) != 0) return true;
        if (k == VK_LMENU || k == VK_RMENU) return (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
        if (k == VK_LSHIFT || k == VK_RSHIFT) return (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
        if (k == VK_LCONTROL || k == VK_RCONTROL) return (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
        return false;
    };

    if (!controllerKey && isHostDown(vk)) {
        if (source) *source = "host keyboard";
        return true;
    }
    return false;
}

bool Finite(const Vector3& v)
{
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

// Role labels come from the reader's reflection pass. Mirror the ESP's id
// fallbacks so the aim filter and the overlay never disagree about a target.
// The teammate filter is party based: the reader resolves the local party's
// member ids and marks each entity, so same-role strangers stay targetable.
bool ShouldSkipByRole(const RobRunReader::EntityData& ent, const AimConfig& cfg)
{
    const std::string role = RobRunReader::RoleLabel(ent.role, ent.roleName);
    if (cfg.ExpIgnorePolice && role == "Police Officer") return true;
    if (cfg.ExpIgnoreCriminal && role == "Criminal") return true;
    if (cfg.ExpIgnoreCivilian && role == "Civilian") return true;
    if (cfg.ExpIgnoreHubber && role == "Hubber") return true;
    if (cfg.ExpIgnoreTeammates && (ent.isPartyMember || ent.isClanMate)) return true;
    if (cfg.IsTrusted(ent.publicId)) return true;
    return false;
}

Vector3 BonePoint(const RobRunReader::EntityData& ent, int bone)
{
    static const float heights[] = { 1.62f, 1.45f, 1.25f, 0.95f };
    const int index = (bone >= 0 && bone < 4) ? bone : 0;

    const auto& points = ent.bonePoints;
    if (points.valid) {
        Vector3 point{};
        bool have = false;
        switch (bone) {
        case 0: point = points.head;   have = true; break;
        case 1: point = points.neck;   have = true; break;
        case 2: point = points.chest;  have = true; break;
        case 3: point = points.pelvis; have = true; break;
        default: break;
        }
        // A stale or mis-resolved rig layout can point a bone at the world
        // origin. Only trust a sample that is finite and actually sits on this
        // character (feet-to-head is under 2 m).
        if (have && Finite(point)) {
            const Vector3 root(ent.position.x, ent.position.y + 1.f, ent.position.z);
            if (Distance(point, root) <= 3.f) return point;
        }
    }
    // Fallback when the rig could not be sampled: body-relative heights above
    // the transform root (which sits at the feet).
    return Vector3(ent.position.x, ent.position.y + heights[index], ent.position.z);
}

void SendRelative(int dx, int dy)
{
    INPUT input{};
    input.type = INPUT_MOUSE;
    input.mi.dx = dx;
    input.mi.dy = dy;
    input.mi.dwFlags = MOUSEEVENTF_MOVE;
    SendInput(1, &input, sizeof(input));
}

float FovRadiusPixels(float fovDeg, float verticalFovDeg, float height)
{
    fovDeg = std::clamp(fovDeg, 5.f, 180.f);
    if (fovDeg >= 179.f) return 1.0e6f; // effectively everything on screen
    const float vfov = std::clamp(verticalFovDeg, 1.f, 179.f);
    return std::tan(fovDeg * 0.5f * kPi / 180.f)
        / std::tan(vfov * 0.5f * kPi / 180.f) * (height * 0.5f);
}

// Recovers the vertical FOV encoded in the row-vector view-projection matrix.
// The second column is the camera up axis scaled by 1/tan(vfov/2), so its
// length is the projection's y scale. This makes the aim cone match whatever
// matrix the ESP actually drew with, including the native Unity fallback.
float VerticalFovFromProjection(const Matrix4x4& viewProjection, float fallback)
{
    const float x = viewProjection.matrix[0][1];
    const float y = viewProjection.matrix[1][1];
    const float z = viewProjection.matrix[2][1];
    const float yScale = std::sqrt(x * x + y * y + z * z);
    if (!std::isfinite(yScale) || yScale <= 1.0e-4f) return fallback;
    return 2.f * std::atan(1.f / yScale) * 180.f / kPi;
}

float ConeRadiusPixels(const Matrix4x4& viewProjection, float fovDeg,
    float fallbackVerticalFov, float height)
{
    return FovRadiusPixels(fovDeg,
        VerticalFovFromProjection(viewProjection, fallbackVerticalFov), height);
}

// -------- angle helpers (same convention as the reference memory aim) ------
// Unity left-handed: positive pitch is nose-down, so forward.y = -sin(pitch).

// Response time in milliseconds for the exponential gain. Smoothness 1 is the
// fastest step the reference exposes, 100 the slowest.
float ResponseForSmoothness(int smoothness)
{
    const float s = std::clamp((static_cast<float>(smoothness) - 1.f) / 99.f, 0.f, 1.f);
    const float step = 1.f + s * 9.f; // 1..10, matches the reference mapping
    // Staerkerer Lock: 11..56 ms statt 20..92 ms.  Die Kamera holt den Zielpunkt
    // damit in rund der Haelfte der Zeit ein und bleibt beim Verfolgen enger dran.
    return 6.f + 5.f * step;
}

// Reference leading: sample window 4..100 ms, speed gate 0.35..12 m/s, lead
// capped at 65 ms / response time / 0.55 m per m/s. Y lead is scaled
// separately because jump and crouch arcs do not extrapolate linearly.
[[maybe_unused]] bool ApplyLeading(const Vector3& point, const Vector3& position,
    const Vector3& previous, std::uint64_t sampleMs, float responseMs,
    int strengthPercent, int yScalePercent, Vector3& out, int& leadMs)
{
    if (sampleMs == 0) return false;
    const float seconds = static_cast<float>(sampleMs) * 0.001f;
    const float vx = (position.x - previous.x) / seconds;
    const float vy = (position.y - previous.y) / seconds;
    const float vz = (position.z - previous.z) / seconds;

    const float speedXZ = std::hypot(vx, vz);
    const float speedY = std::fabs(vy);
    if (speedXZ < 0.35f && speedY < 0.35f) return false;

    const float speed = std::sqrt(vx * vx + vy * vy + vz * vz);
    if (!std::isfinite(speed) || speed > 12.f) return false;

    float lead = std::min(0.065f, responseMs * 0.001f);
    lead = std::min(lead, 0.55f / speed);
    const float strength = std::clamp(static_cast<float>(strengthPercent) / 100.f, 0.f, 2.f);
    lead *= strength;
    const float yScale = std::clamp(static_cast<float>(yScalePercent) / 100.f, 0.f, 1.f);

    out = Vector3(
        point.x + vx * lead,
        point.y + vy * lead * yScale,
        point.z + vz * lead);
    leadMs = static_cast<int>(lead * 1000.f);
    return true;
}

} // namespace

const char* const* KeyNames() { return kKeyNames; }
int KeyCount() { return kKeyCount; }
bool IsKeyHeld(int keyIndex)
{
    const char* source = nullptr;
    return Held(keyIndex, &source);
}
static std::atomic<float> g_displayWidth{ 1920.f };
static std::atomic<float> g_displayHeight{ 1080.f };
static std::mutex g_debugMutex;
static std::atomic<bool> g_aimWorkerStop{ false };
static std::thread g_aimWorkerThread;

void SetDisplaySize(float width, float height)
{
    if (width > 0.f && height > 0.f) {
        g_displayWidth.store(width, std::memory_order_relaxed);
        g_displayHeight.store(height, std::memory_order_relaxed);
    }
}

DebugInfo GetDebug()
{
    std::lock_guard<std::mutex> lock(g_debugMutex);
    return g_debug;
}

// Fast Reveal.
//
// Der Weg zum ScriptableObject fuehrt nicht ueber den Screen-Baum, sondern
// direkt am BattleEntitiesUpdater entlang, den der Reader ohnehin gecacht hat:
//
//   BattleEntitiesUpdater + 0x68  -> BattleScreenContent
//   BattleScreenContent  + 0x540  -> InventoryRevealViewDescriptions
//
// Beide Offsets sind am Dump geprueft (_battleScreenContent und
// <RevealViewDescriptions>k__BackingField).  Die frueheren Versuche ueber
// Il2Cpp-Statics konnten nie funktionieren, weil ein Unity-Asset keine
// statische Singleton-Instanz hat; die Suche durch den Updater-Baum war
// deshalb der Umweg und ist jetzt entfallen, samt ihrer Rundreisen.
//
// Geschrieben werden nur Zeitspannen, nie Zustands- oder Fertig-Signale --
// RevealingCount auf 0 zu setzen hatte das Aufdecken abgewuergt statt es zu
// beschleunigen.
static bool PatchRevealDescriptions(std::uintptr_t battleUpdater)
{
    if (battleUpdater <= 0x10000) return false;

    const std::uintptr_t content = RobRunMemory::ReadPtr(
        battleUpdater + rr::BattleEntitiesUpdater::BattleScreenContent);
    if (content <= 0x10000) return false;

    const std::uintptr_t inst = RobRunMemory::ReadPtr(
        content + rr::BattleScreenContent::RevealViewDescriptions);
    if (inst <= 0x10000) return false;

    // Verzoegerung zwischen den Zellen auf der Hauptinstanz.
    const float cellDelay = 0.0001f;
    TargetProcess.Write(
        inst + rr::InventoryRevealViewDescriptions_::TimeToOneCellBorder, cellDelay);

    namespace rv = rr::InventoryRevealViewDescriptions;
    const std::uintptr_t list = RobRunMemory::ReadPtr(inst + rv::Items);
    if (list <= 0x10000) return true;
    const std::uintptr_t items = RobRunMemory::ReadPtr(list + rr::List::items);
    const std::int32_t size = RobRunMemory::ReadInt32(list + rr::List::count);
    if (items <= 0x10000 || size <= 0 || size > 500) return true;

    const float zero = 0.0f;
    int patched = 0;
    for (std::int32_t i = 0; i < size; ++i) {
        const std::uintptr_t pair = items + 0x20 +
            static_cast<std::uintptr_t>(i) * rv::Stride;
        const std::uintptr_t desc = RobRunMemory::ReadPtr(pair + rv::PairDesc);
        if (desc <= 0x10000) continue;
        // Shine-Dauer: ShineSettings auf 0x18, darin Duration auf 0x28.
        TargetProcess.Write(desc + 0x40, zero);
        // Icon-Dauer: IconRevealSettings auf 0x50, darin Duration auf 0x18.
        TargetProcess.Write(desc + 0x68, zero);
        ++patched;
    }

    static int s_logged = 0;
    if (s_logged < 3) {
        ++s_logged;
        DLOG("Fast Reveal: %d Beschreibungen gepatcht (content=0x%llx inst=0x%llx)",
             patched, (unsigned long long)content, (unsigned long long)inst);
    }
    return true;
}

static void TickInstantReveal()
{
    if (!ConfigInstance.World.InstantReveal) return;

    const auto snap = RobRunReader::GetSnapshot();
    if (!snap || snap->battleModel <= 0x10000) return;

    // Fast Reveal: die Anzeigedauern auf der ScriptableObject-Instanz
    // herabsetzen, erreichbar ueber den gecachten BattleEntitiesUpdater.
    // Siehe PatchRevealDescriptions.
    static std::uint64_t revealStamp = 0;
    const std::uint64_t now = GetTickCount64();
    if (now - revealStamp < 2000) return;
    revealStamp = now;
    PatchRevealDescriptions(snap->battleEntitiesUpdater);
}

void StartAimWorker()
{
    StopAimWorker();
    g_aimWorkerStop.store(false, std::memory_order_relaxed);
    g_aimWorkerThread = std::thread([] {
        using clock = std::chrono::steady_clock;
        auto lastTick = clock::now() - std::chrono::seconds(1);
        auto lastReveal = clock::now() - std::chrono::seconds(1);
        while (!g_aimWorkerStop.load(std::memory_order_relaxed)) {
            const auto now = clock::now();
            try {
                // Camera refresh stays at the loop rate (one scatter read); the
                // aim tick and the reveal patch do not need 500 Hz.
                RobRunReader::RefreshCamera();
                if (now - lastTick >= std::chrono::milliseconds(6)) {
                    lastTick = now;
                    Tick();
                }
                if (now - lastReveal >= std::chrono::milliseconds(50)) {
                    lastReveal = now;
                    TickInstantReveal();
                }
            } catch (...) {}
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    });
}

void StopAimWorker()
{
    g_aimWorkerStop.store(true, std::memory_order_relaxed);
    if (g_aimWorkerThread.joinable())
        g_aimWorkerThread.join();
}

void Tick()
{
    const auto& cfg = ConfigInstance.Aim;
	DebugInfo dbg{};
	// Publish the finished DebugInfo under the lock GetDebug() uses. Every
	// path out of Tick(), including the early returns below, publishes once
	// through this destructor; unlocked writes raced the reader.
	struct PublishDebug {
		DebugInfo& info;
		~PublishDebug() {
			std::lock_guard<std::mutex> lock(g_debugMutex);
			g_debug = info;
		}
	} publishDebug{ dbg };
    dbg.enabled = cfg.Enabled;
    dbg.menuOpen = Overlay::MenuOpen();
    dbg.aimType = cfg.AimType;
    dbg.deviceReady = Base::Hardware::Ready();

    const auto stopAiming = [] {
        if (g_wasAiming) {
            Base::Hardware::Session().Cancel(Base::Hardware::Source::Aim);
            g_wasAiming = false;
        }
    };

    if (!cfg.Enabled) {
        dbg.reason = "aim disabled";
        stopAiming();
        g_lastTarget = -1;
        return;
    }
    if (ConfigInstance.Overlay.PanicMode) {
        dbg.reason = "panic active";
        stopAiming();
        g_lastTarget = -1;
        return;
    }
    if (Overlay::MenuOpen()) {
        dbg.reason = "menu open";
        stopAiming();
        g_lastTarget = -1;
        return;
    }

    const char* keySource = "-";
    dbg.held = Held(cfg.AimKey, &keySource);
    dbg.keySource = keySource;
    const auto snapshot = RobRunReader::GetSnapshot();
    if (!dbg.held) {
        dbg.reason = "aim key not held";
        stopAiming();
        g_lastTarget = -1;
        g_motion.clear();
        return;
    }

    if (!snapshot || snapshot->entities.empty()) {
        dbg.reason = "no entities";
        stopAiming();
        return;
    }
    dbg.entities = static_cast<int>(snapshot->entities.size());

    // A scene/session change (level transition, new match) invalidates every
    // pointer the aim was holding.
    if (snapshot->sessionGeneration != g_lastSessionGeneration) {
        g_lastSessionGeneration = snapshot->sessionGeneration;
        g_lastTarget = -1;
        g_motion.clear();
    }

    const float dispX = g_displayWidth.load(std::memory_order_relaxed);
    const float dispY = g_displayHeight.load(std::memory_order_relaxed);
    const int width = static_cast<int>(dispX);
    const int height = static_cast<int>(dispY);
    if (width <= 0 || height <= 0) {
        dbg.reason = "no display size";
        return;
    }

    Matrix4x4 viewProjection{};
    if (!RobRunReader::ResolveViewProjection(viewProjection, width, height)) {
        dbg.reason = "no view projection";
        stopAiming();
        return;
    }

    // Solve angles from the same camera the projection above was built with.
    // snapshot->camera trails the render thread by up to one worker cycle, so
    // using it here biased yaw/pitch by the camera's motion since the snapshot.
    RobRunCamera::CameraState freshCamera{};
    const bool haveFreshCamera = RobRunReader::GetFreshCamera(freshCamera) &&
        freshCamera.valid;

    const float centerX = dispX * 0.5f;
    const float centerY = dispY * 0.5f;
    const float fovDeg = std::clamp(static_cast<float>(cfg.Fov), 5.f, 180.f);
    // Screen-space cone, exactly like the FOV circle and the ESP projection.
    // The previous angular dot-product gate used the worker's camera sample
    // while the projection used the fresher render-thread camera, so it could
    // reject every target while the ESP drew them on screen.
    const float verticalFov = haveFreshCamera
        ? freshCamera.verticalFov
        : (snapshot->camera.valid ? snapshot->camera.verticalFov : 60.f);
    const float radiusPixels = ConeRadiusPixels(viewProjection, fovDeg, verticalFov, dispY);

    bool found = false;
    int bestId = -1;
    Vector3 bestPoint{};
    Vector2 bestScreen{};
    float bestScore = 0.f;
    int bestLeadMs = 0;
    bool lastValid = false;
    Vector3 lastPoint{};
    Vector2 lastScreen{};
    int lastLeadMs = 0;
    // If the local transform could not be resolved the origin would reject
    // every target on distance, so only apply the range filter when we have a
    // real local position.
    const bool haveLocalPosition = !snapshot->localPosition.IsZero();
    const std::uint64_t nowMs = GetTickCount64();
    const float responseMs = ResponseForSmoothness(cfg.Smoothness);

    // Bounded sample table: entity ids churn across matches, so drop stale
    // history rather than letting the map grow for the whole session.
    if (g_motion.size() > 512) g_motion.clear();

    // Zaehler fuer jeden Ausschlussgrund.  dbg.reason landet nur im
    // Wasserzeichen, nie in der Logdatei -- deshalb war der Aim-Pfad das
    // einzige Subsystem ohne jede Beobachtbarkeit, und "no target in FOV"
    // liess sich nicht von "alle acht Gegner per Rollenfilter verworfen"
    // unterscheiden.  Genau das hat mich zu Vermutungen statt Messungen
    // gezwungen.  Einmal pro Sekunde eine Zeile, nur wenn kein Ziel gefunden
    // wurde, damit das Log im Normalbetrieb ruhig bleibt.
    struct { int total, self, dead, knocked, role, invisible, tooFar,
                 occluded, project, outsideFov; } rej{};
    float nearestPx = -1.f;

    for (const auto& ent : snapshot->entities) {
        ++rej.total;
        if (ent.entityId == snapshot->localEntityId) { ++rej.self; continue; }
        if (ent.isDead) { ++rej.dead; continue; }
        if (cfg.SkipKnocked && (ent.isKnockedDown || ent.isKnockedOut)) { ++rej.knocked; continue; }
        if (ShouldSkipByRole(ent, cfg)) { ++rej.role; continue; }
        // Visibility and wall occlusion gate
        if (cfg.VisibleBonesOnly && !ent.visible) { ++rej.invisible; continue; }
        if (haveLocalPosition &&
            Distance(ent.position, snapshot->localPosition) > cfg.MaxDistance) { ++rej.tooFar; continue; }

        int activeBone = cfg.TargetBone;
        if (cfg.DynamicBoneFallback) {
            // Drop to chest (bone 2) if low health or head occluded
            if (ent.healthKnown && ent.health <= 40.f) {
                activeBone = 2;
            } else if (RobRunReader::GetBvhStatus().loaded && RobRunReader::IsCameraOccluded(BonePoint(ent, activeBone))) {
                activeBone = 2;
            }
        }

        Vector3 point = BonePoint(ent, activeBone);
        if (cfg.VisibleBonesOnly && RobRunReader::GetBvhStatus().loaded) {
            if (RobRunReader::IsCameraOccluded(point)) {
                bool altFound = false;
                static const int altBones[] = { 0, 1, 2, 3 }; // Head, Neck, Chest, Pelvis
                for (int b : altBones) {
                    if (b == activeBone) continue;
                    Vector3 altPoint = BonePoint(ent, b);
                    if (!RobRunReader::IsCameraOccluded(altPoint)) {
                        point = altPoint;
                        altFound = true;
                        break;
                    }
                }
                if (!altFound) { ++rej.occluded; continue; }
            }
        }
        int leadMs = 0;

        // Vorhalt aus der Geschwindigkeit des Readers statt aus Positionsdifferenzen
        // dieses Threads.  Dieser Thread tickt mit 500 Hz, der Snapshot kommt aber
        // nur alle 15 bis 30 ms: aufeinanderfolgende Ticks sahen dieselbe Position
        // (Geschwindigkeit 0) oder einen Sprung durch ~2 ms (Geschwindigkeit weit
        // ueber der Grenze) -- der Vorhalt war damit entweder aus oder wild, und
        // der Zielpunkt sprang bei jedem neuen Snapshot.  Jetzt wird der Punkt
        // jeden Tick um (Alter des Snapshots + Vorhalt) mal Reader-Geschwindigkeit
        // weitergeschoben: stetig, und auch bei Fahrzeugen (bis 48 m/s).
        {
            const Vector3 v = ent.velocity;
            const float sp = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
            if (std::isfinite(sp) && sp >= 0.35f && sp <= 48.f) {
                const float yScale = std::clamp(static_cast<float>(cfg.PredictionYScale) / 100.f, 0.f, 1.f);
                // Mikrosekunden-Uhr: GetTickCount64 tickt nur alle ~15 ms, das
                // Alter (und damit der Zielpunkt) sprang bei 500 Hz stufenweise.
                const std::uint64_t nowUs = static_cast<std::uint64_t>(
                    std::chrono::duration_cast<std::chrono::microseconds>(
                        std::chrono::steady_clock::now().time_since_epoch()).count());
                const float ageSec = (snapshot->stampUs != 0 && nowUs > snapshot->stampUs)
                    ? static_cast<float>(std::min<std::uint64_t>(nowUs - snapshot->stampUs, 120000)) * 1e-6f
                    : 0.f;
                float extra = 0.f;
                if (cfg.Prediction) {
                    extra = std::min(ent.inVehicle ? 0.09f : 0.065f, responseMs * (ent.inVehicle ? 1.5f : 1.f) * 0.001f);   // Fahrzeuge: mehr Vorhalt
                    extra = std::min(extra, (ent.inVehicle ? 1.5f : 0.55f) / sp);
                    extra *= std::clamp(static_cast<float>(cfg.PredictionStrength) / 100.f, 0.f, 2.f);
                }
                const float t = ageSec + extra;
                point.x += v.x * t;
                point.y += v.y * t * yScale;
                point.z += v.z * t;
                leadMs = static_cast<int>(t * 1000.f);
            }
        }

        Vector2 screen{};
        if (!RobRunReader::ProjectWorld(viewProjection, point, width, height, screen)) {
            ++rej.project;
            continue;
        }

        if (ent.entityId == g_lastTarget) {
            lastValid = true;
            lastScreen = screen;
            lastPoint = point;
            lastLeadMs = leadMs;
        }

        const float dx = screen.x - centerX;
        const float dy = screen.y - centerY;
        const float distance = std::hypot(dx, dy);

        // Hard lock: the sticky target keeps its pick even when it leaves the
        // FOV ring, mirroring the reference's locked-target behaviour.
        if (nearestPx < 0.f || distance < nearestPx) nearestPx = distance;
        const bool isLocked = cfg.HardLock && ent.entityId == g_lastTarget;
        if (!isLocked && distance > radiusPixels) { ++rej.outsideFov; continue; }
        ++dbg.candidates;

        if (isLocked) {
            found = true;
            bestId = ent.entityId;
            bestScreen = screen;
            bestPoint = point;
            bestLeadMs = leadMs;
            break;
        }

        float score = distance;
        if (cfg.TargetPriority == 1) {
            // 3D Proximity
            score = haveLocalPosition ? Distance(ent.position, snapshot->localPosition) : distance;
        } else if (cfg.TargetPriority == 2) {
            // Lowest Health finish priority
            score = (ent.healthKnown && ent.health > 0.f) ? ent.health : (10000.f + distance);
        } else if (cfg.TargetPriority == 3) {
            // Kombination: Fadenkreuz-Naehe + 3D-Reichweite gleichgewichtet.
            // Pixel-Distanz wird auf [0..1] normiert (FOV-Radius = 1.0),
            // 3D-Distanz auf [0..1] normiert (MaxDistance = 1.0).
            const float normPx   = (radiusPixels > 0.f) ? (distance / radiusPixels) : 0.f;
            const float dist3d   = haveLocalPosition ? Distance(ent.position, snapshot->localPosition) : 0.f;
            const float normDist = (cfg.MaxDistance > 0) ? (dist3d / static_cast<float>(cfg.MaxDistance)) : 0.f;
            score = normPx + normDist; // niedrigster Wert = bestes Ziel
            if (!std::isfinite(score)) score = 9999.f;
        }

        // Das aktuelle Ziel behaelt seinen Vorsprung: normal 25 %, bei "Ziel halten"
        // 45 %.  So springt die Kamera nicht zwischen zwei nahen Gegnern.
        if (ent.entityId == g_lastTarget) score *= cfg.HardLock ? 0.55f : 0.75f;
        if (!found || score < bestScore) {
            found = true;
            bestId = ent.entityId;
            bestScreen = screen;
            bestPoint = point;
            bestScore = score;
            bestLeadMs = leadMs;
        }
    }

    if (!found) {
        static std::uint64_t s_logStamp = 0;
        const std::uint64_t logNow = GetTickCount64();
        if (logNow - s_logStamp > 1000) {
            s_logStamp = logNow;
            DLOG("Aim: kein Ziel. %d Entities | selbst=%d tot=%d down=%d "
                 "Rolle=%d unsichtbar=%d zuweit=%d verdeckt=%d Projektion=%d "
                 "ausserhalbFOV=%d | Ring=%.0fpx naechstes=%.0fpx "
                 "(Fov=%d MaxDist=%d IgnP=%d IgnCrim=%d IgnCiv=%d IgnHub=%d IgnTeam=%d)",
                 rej.total, rej.self, rej.dead, rej.knocked, rej.role,
                 rej.invisible, rej.tooFar, rej.occluded, rej.project,
                 rej.outsideFov, radiusPixels, nearestPx,
                 (int)cfg.Fov, (int)cfg.MaxDistance,
                 (int)cfg.ExpIgnorePolice, (int)cfg.ExpIgnoreCriminal,
                 (int)cfg.ExpIgnoreCivilian, (int)cfg.ExpIgnoreHubber,
                 (int)cfg.ExpIgnoreTeammates);
        }
        dbg.reason = "no target in FOV";
        stopAiming();
        g_lastTarget = -1;
        return;
    }
    if (bestId != g_lastTarget && g_lastTarget >= 0 && cfg.TargetSwitchDelay > 0 &&
        lastValid &&
        (nowMs - g_lastTargetSwitchMs) < static_cast<std::uint64_t>(cfg.TargetSwitchDelay)) {
        bestId = g_lastTarget;
        bestScreen = lastScreen;
        bestPoint = lastPoint;
        bestLeadMs = lastLeadMs;
    }
    if (bestId != g_lastTarget)
        g_lastTargetSwitchMs = nowMs;
    g_lastTarget = bestId;
    dbg.target = bestId;
    dbg.leadMs = bestLeadMs;

    const float dx = bestScreen.x - centerX;
    const float dy = bestScreen.y - centerY;
    dbg.dx = dx;
    dbg.dy = dy;

    // Target angles are measured from the camera, not the local player: the
    // camera is what actually has to turn.
    const Vector3 origin = haveFreshCamera
        ? freshCamera.position
        : (snapshot->camera.valid ? snapshot->camera.position : snapshot->localPosition);
    if (origin.IsZero()) {
        dbg.reason = "no camera origin";
        stopAiming();
        return;
    }
    dbg.distance = Distance(origin, bestPoint);

    const Vector3 dir = Vector3(
        bestPoint.x - origin.x,
        bestPoint.y - origin.y,
        bestPoint.z - origin.z);
    const float length = std::sqrt(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
    if (length < 1.0e-4f) {
        dbg.reason = "zero aim vector";
        return;
    }

    if (std::hypot(dx, dy) < 0.5f) {
        dbg.reason = "on target";
        return;
    }

    static auto s_lastTickTime = std::chrono::steady_clock::now();
    const auto nowTime = std::chrono::steady_clock::now();
    const float dt = std::clamp(std::chrono::duration<float>(nowTime - s_lastTickTime).count(), 0.001f, 0.05f);
    s_lastTickTime = nowTime;

    Base::AimMotion::Settings settings;
    settings.smoothX = settings.smoothY = std::clamp(cfg.Smoothness, 1, 100);
    settings.countsPerPixelX = settings.countsPerPixelY = 1.f;
    settings.deadzonePixels = 0.5f;

    if (cfg.AimType == 0) {
        // Cursor fallback: closed-loop relative movement on this PC. Each frame
        // re-reads the target so the gain does not need to match the game's
        // sensitivity exactly. This only reaches a game running on the same PC;
        // a two-PC setup needs Hardware Aim.
        stopAiming();
        const auto step = Base::AimMotion::Step({ dx, dy }, settings, dt);
        const int mx = static_cast<int>(std::lround(step.x));
        const int my = static_cast<int>(std::lround(step.y));
        dbg.stepX = mx;
        dbg.stepY = my;
        if (mx != 0 || my != 0) {
            SendRelative(mx, my);
            dbg.reason = "moving (cursor)";
        } else {
            dbg.reason = "inside deadzone";
        }
        return;
    }

    // Hardware Aim: the selected device smooths and quantizes the same pixel
    // error, then writes counts to the game PC. The response uses the same
    // millisecond curve as the memory write path; the old slider-only curve
    // was several times slower at high Smoothness, which made the device feel
    // unresponsive. The gain compensates for in-game sensitivity (one count is
    // not necessarily one screen pixel) and the higher cap lets flicks reach
    // the device's 127-count report limit instead of being clamped early.
    if (!Base::Hardware::Ready()) {
        dbg.reason = "hardware device not ready";
        stopAiming();
        return;
    }

    settings.responseMs = ResponseForSmoothness(cfg.Smoothness);
    settings.countsPerPixelX = settings.countsPerPixelY =
        std::clamp(cfg.HardwareGain, 0.25f, 5.f);
    settings.maxCountsPerSecond = 24000.f;

    // Makcu mit Controller-Firmware: Das Geraet bekommt keine Mauszaehler,
    // sondern eine Stickauslenkung (+-32767), die das Spiel als Drehgeschwindigkeit
    // liest.  Die Regelschleife bleibt dieselbe (Pixelfehler -> Antwortzeit), nur
    // die Einheit ist eine andere: Stickeinheiten je Pixel Fehler.  1200 ergibt bei
    // typischen 5-60 px Fehler einen Ausschlag von etwa 5-40 %; HardwareGain
    // ("Aim-Staerke") skaliert das.  Der Deckel wird von der Session auf +-32767
    // gesetzt, daher hier kein eigener Zaehlerdeckel.
    const bool pad = Base::Hardware::ActiveKind() == Base::Hardware::DeviceKind::MakcuPad;
    if (pad) {
        settings.countsPerPixelX = settings.countsPerPixelY =
            1200.f * std::clamp(cfg.HardwareGain, 0.25f, 5.f);
        settings.maxCountsPerSecond = 1.0e7f;
    }

    Base::Hardware::MotionIntent intent;
    intent.value = { dx, dy };
    intent.settings = settings;
    intent.target = static_cast<std::uint64_t>(bestId);
    intent.observation = ++g_observation;
    intent.error = true;
    intent.intervalMs = pad ? 8 : 6;
    intent.expires = Base::Hardware::Clock::now() + std::chrono::milliseconds(50);
    if (Base::Hardware::Session().Submit(Base::Hardware::Source::Aim, intent)) {
        g_wasAiming = true;
        dbg.reason = "moving (hardware)";
    } else {
        dbg.reason = "hardware submit rejected";
    }
}

void Draw()
{
    const auto& cfg = ConfigInstance.Aim;
    // Weiterzeichnen sobald FOV-Kreis, Ziel-Highlight ODER Fadenkreuz an ist.
    if (!cfg.Enabled || (!cfg.ShowFov && !cfg.TargetHighlight && !cfg.Crosshair)) return;

    const ImVec2 display = ImGui::GetIO().DisplaySize;
    if (display.x <= 0.f || display.y <= 0.f) return;

    ImDrawList* drawList = ImGui::GetBackgroundDrawList();
    const ImVec2 center(display.x * 0.5f, display.y * 0.5f);

    // Eigenes Fadenkreuz in der Bildmitte.
    if (cfg.Crosshair) {
        const float g = 3.f, len = 7.f;   // Luecke + Armlaenge
        const ImU32 cc = IM_COL32(0, 255, 120, 235);
        const ImU32 sh = IM_COL32(0, 0, 0, 180);
        // Schatten
        drawList->AddLine(ImVec2(center.x - g - len, center.y + 1), ImVec2(center.x - g, center.y + 1), sh, 2.f);
        drawList->AddLine(ImVec2(center.x + g, center.y + 1), ImVec2(center.x + g + len, center.y + 1), sh, 2.f);
        drawList->AddLine(ImVec2(center.x + 1, center.y - g - len), ImVec2(center.x + 1, center.y - g), sh, 2.f);
        drawList->AddLine(ImVec2(center.x + 1, center.y + g), ImVec2(center.x + 1, center.y + g + len), sh, 2.f);
        // Fadenkreuz
        drawList->AddLine(ImVec2(center.x - g - len, center.y), ImVec2(center.x - g, center.y), cc, 1.5f);
        drawList->AddLine(ImVec2(center.x + g, center.y), ImVec2(center.x + g + len, center.y), cc, 1.5f);
        drawList->AddLine(ImVec2(center.x, center.y - g - len), ImVec2(center.x, center.y - g), cc, 1.5f);
        drawList->AddLine(ImVec2(center.x, center.y + g), ImVec2(center.x, center.y + g + len), cc, 1.5f);
    }

    if (cfg.ShowFov) {
        float verticalFov = 60.f;
        RobRunCamera::CameraState freshCamera{};
        if (RobRunReader::GetFreshCamera(freshCamera) && freshCamera.valid)
            verticalFov = freshCamera.verticalFov;
        else {
            const auto snapshot = RobRunReader::GetSnapshot();
            if (snapshot && snapshot->camera.valid) verticalFov = snapshot->camera.verticalFov;
        }

        Matrix4x4 viewProjection{};
        float radius;
        if (RobRunReader::ResolveViewProjection(viewProjection, (int)display.x, (int)display.y)) {
            radius = ConeRadiusPixels(viewProjection, static_cast<float>(cfg.Fov),
                verticalFov, display.y);
        } else {
            radius = FovRadiusPixels(static_cast<float>(cfg.Fov), verticalFov, display.y);
        }
        radius = (std::min)(radius, std::hypot(display.x * 0.5f, display.y * 0.5f));
        drawList->AddCircle(center, radius, IM_COL32(30, 120, 255, 110), 96, 1.5f);
    }

    // Ziel-Highlight: Ring an der Position des aktuell anvisierten Gegners.
    // dx/dy aus dem letzten Tick sind der Offset vom Fadenkreuz zum Ziel;
    // target == -1 heisst "kein Ziel gelockt" (nur waehrend des Aimens gesetzt).
    if (cfg.TargetHighlight) {
        const DebugInfo d = GetDebug();
        if (d.target != -1) {
            const ImVec2 tgt(center.x + d.dx, center.y + d.dy);
            drawList->AddCircle(tgt, 15.f, IM_COL32(255, 60, 60, 235), 28, 2.0f);
            drawList->AddCircleFilled(tgt, 2.5f, IM_COL32(255, 60, 60, 235), 12);
        }
    }
}

void DrawDebug()
{
    if (!ConfigInstance.Aim.ShowDebug) return;
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    if (display.x <= 0.f || display.y <= 0.f) return;

    const DebugInfo d = GetDebug();
    char lines[8][160];
    std::snprintf(lines[0], sizeof(lines[0]), "Aim: %s", d.enabled ? "on" : "off");
    std::snprintf(lines[1], sizeof(lines[1]), "Menu: %s  Key: %s (%s)",
        d.menuOpen ? "open" : "closed", d.held ? "held" : "up", d.keySource);
    std::snprintf(lines[2], sizeof(lines[2]), "Entities: %d  Candidates: %d  Target: %d",
        d.entities, d.candidates, d.target);
    std::snprintf(lines[3], sizeof(lines[3]), "Delta: %.1f, %.1f  Step: %d, %d  Lead: %dms",
        d.dx, d.dy, d.stepX, d.stepY, d.leadMs);
    std::snprintf(lines[4], sizeof(lines[4]), "Type: %s  Device: %s",
        d.aimType == 0 ? "cursor" : "hardware", d.deviceReady ? "ready" : "not ready");
    std::snprintf(lines[5], sizeof(lines[5]), "Dist: %.0fm", d.distance);
    std::snprintf(lines[6], sizeof(lines[6]), "Reason: %s", d.reason);
    {
        const auto cam = RobRunReader::GetCameraDebug();
        const float angle = cam.forwardDot > -1.f
            ? 57.2957795f * std::acos(std::clamp(cam.forwardDot, -1.f, 1.f))
            : -1.f;
        char pose[32] = "pose=--";
        if (cam.snapshotAgeMs >= 0)
            std::snprintf(pose, sizeof(pose), "pose=%lldms",
                static_cast<long long>(cam.snapshotAgeMs));
        if (cam.nativeValid)
            std::snprintf(lines[7], sizeof(lines[7]),
                "ESP cam: native d=%.2fm a=%.1f  %s", cam.positionError, angle,
                pose);
        else
            std::snprintf(lines[7], sizeof(lines[7]),
                "ESP cam: %s (native %s)  %s",
                RobRunReader::GetViewProjectionSource(),
                cam.nativeEnabled ? "not found" : "off", pose);
    }

    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const ImVec2 origin(12.f, 12.f);
    for (int i = 0; i < 8; ++i) {
        dl->AddText(ImVec2(origin.x + 1.f, origin.y + i * 15.f + 1.f),
            IM_COL32(0, 0, 0, 200), lines[i]);
        dl->AddText(ImVec2(origin.x, origin.y + i * 15.f),
            IM_COL32(120, 200, 255, 235), lines[i]);
    }
}

} // namespace Aim
