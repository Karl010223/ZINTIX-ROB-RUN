#include "pch.h"
#include "FreeCam.h"
#include "RobRunSDK.h"
#include "RobRunMemory.h"
#include "Il2Cpp.h"
#include "Memory.h"
#include "ConfigInstance.h"
#include "DebugLog.h"

#include <vector>

namespace FreeCam {
namespace {

std::uintptr_t g_follow = 0;        // Cinemachine3rdPersonFollow
std::uint64_t  g_searchStamp = 0;
bool           g_saved = false;     // Originalwerte gesichert?
bool           g_applied = false;   // etwas geschrieben, muss zurueckgesetzt werden?

struct Saved {
    float offsetX = 0.f, offsetY = 0.f, offsetZ = 0.f;
    float distance = 0.f;
    std::int32_t collisionFilter = 0;
    float radius = 0.f;
} g_orig;

// BattleEntitiesUpdater -> MixingCameraBlendUpdater -> Dictionary der
// virtuellen Kameras -> deren Komponenten-Pipeline -> die Follow-Komponente.
std::uintptr_t FindFollowComponent(std::uintptr_t beu)
{
    if (beu <= 0x10000) return 0;

    const std::uintptr_t mixer = RobRunMemory::ReadPtr(
        beu + rr::BattleEntitiesUpdater::_mixingCameraBlendUpdater);
    if (mixer <= 0x10000) return 0;

    const std::uintptr_t dict = RobRunMemory::ReadPtr(
        mixer + rr::MixingCameraBlendUpdater::IndexesByCamera);
    if (dict <= 0x10000) return 0;

    std::vector<RobRunMemory::RefDictEntry> cameras;
    if (!RobRunMemory::ReadDictRef(dict, cameras) || cameras.empty()) return 0;

    for (const auto& entry : cameras) {
        const std::uintptr_t vcam = static_cast<std::uintptr_t>(entry.key);
        if (vcam <= 0x10000) continue;

        const std::uintptr_t pipeline = RobRunMemory::ReadPtr(
            vcam + rr::CinemachineVirtualCamera::ComponentPipeline);
        if (pipeline <= 0x10000) continue;
        const std::int32_t count = RobRunMemory::ReadInt32(pipeline + rr::Array::max_length);
        if (count <= 0 || count > 32) continue;

        // Die Pipeline hat nur eine Handvoll Eintraege; alle auf einmal lesen.
        std::vector<std::uintptr_t> comps(static_cast<std::size_t>(count), 0);
        {
            Memory::ScopedScatter sc(TargetProcess);
            if (!sc.handle) continue;
            for (std::int32_t i = 0; i < count; ++i)
                TargetProcess.AddScatterReadRequest(sc,
                    pipeline + rr::Array::vector + static_cast<std::uintptr_t>(i) * rr::Array::stride,
                    &comps[i], sizeof(std::uintptr_t));
            TargetProcess.ExecuteReadScatter(sc);
        }
        for (const std::uintptr_t c : comps) {
            if (c <= 0x10000) continue;
            if (Il2Cpp::IsClass(c, "Cinemachine3rdPersonFollow")) {
                DLOG("FreeCam: Follow-Komponente gefunden (vcam=0x%llx comp=0x%llx, "
                     "%zu Kameras durchsucht)",
                     (unsigned long long)vcam, (unsigned long long)c, cameras.size());
                return c;
            }
        }
    }

    static int s_miss = 0;
    if (s_miss < 3) {
        ++s_miss;
        DLOG("FreeCam: keine Cinemachine3rdPersonFollow in %zu Kameras gefunden "
             "(mixer=0x%llx)", cameras.size(), (unsigned long long)mixer);
    }
    return 0;
}

void SaveOriginals()
{
    namespace cf = rr::Cinemachine3rdPersonFollow;
    RobRunMemory::ReadBytes(g_follow + cf::ShoulderOffset, &g_orig.offsetX, sizeof(float) * 3);
    g_orig.distance        = RobRunMemory::ReadFloat(g_follow + cf::CameraDistance);
    g_orig.collisionFilter = RobRunMemory::ReadInt32(g_follow + cf::CollisionFilter);
    g_orig.radius          = RobRunMemory::ReadFloat(g_follow + cf::CameraRadius);
    g_saved = true;
    DLOG("FreeCam: Originalwerte gesichert (Abstand=%.2f Radius=%.2f Filter=0x%X)",
         g_orig.distance, g_orig.radius, (unsigned)g_orig.collisionFilter);
}

void RestoreOriginals()
{
    if (!g_saved || g_follow <= 0x10000) return;
    namespace cf = rr::Cinemachine3rdPersonFollow;
    TargetProcess.Write(g_follow + cf::ShoulderOffset + 0, g_orig.offsetX);
    TargetProcess.Write(g_follow + cf::ShoulderOffset + 4, g_orig.offsetY);
    TargetProcess.Write(g_follow + cf::ShoulderOffset + 8, g_orig.offsetZ);
    TargetProcess.Write(g_follow + cf::CameraDistance, g_orig.distance);
    TargetProcess.Write(g_follow + cf::CollisionFilter, g_orig.collisionFilter);
    TargetProcess.Write(g_follow + cf::CameraRadius, g_orig.radius);
    g_applied = false;
    DLOG("FreeCam: Originalwerte zurueckgeschrieben");
}

} // namespace

void Reset()
{
    g_follow = 0;
    g_saved = false;
    g_applied = false;
    g_searchStamp = 0;
}

void Tick(std::uintptr_t battleEntitiesUpdater)
{
    const auto& cam = ConfigInstance.Camera;

    // Nichts tun, solange der Schalter aus ist und nie etwas geschrieben wurde.
    if (!cam.FreeCam && !g_applied) return;

    if (g_follow > 0x10000 && !Il2Cpp::IsClass(g_follow, "Cinemachine3rdPersonFollow")) {
        g_follow = 0;   // Szene gewechselt, Objekt recycelt
        g_saved = false;
        g_applied = false;
    }

    if (g_follow <= 0x10000) {
        if (!cam.FreeCam) return;
        const std::uint64_t now = GetTickCount64();
        if (now - g_searchStamp < 2000) return;   // Suche kostet Rundreisen
        g_searchStamp = now;
        g_follow = FindFollowComponent(battleEntitiesUpdater);
        if (g_follow <= 0x10000) return;
        SaveOriginals();
    }

    if (!cam.FreeCam) {
        RestoreOriginals();
        return;
    }

    namespace cf = rr::Cinemachine3rdPersonFollow;
    const float ox = cam.OffsetSide;
    const float oy = cam.OffsetUp;
    const float oz = cam.OffsetForward;
    TargetProcess.Write(g_follow + cf::ShoulderOffset + 0, ox);
    TargetProcess.Write(g_follow + cf::ShoulderOffset + 4, oy);
    TargetProcess.Write(g_follow + cf::ShoulderOffset + 8, oz);
    TargetProcess.Write(g_follow + cf::CameraDistance, cam.Distance);

    // Ohne Kollision geht die Kamera durch Waende; der Radius muss mit auf 0,
    // sonst drueckt Cinemachine sie trotzdem aus der Geometrie heraus.
    if (cam.NoCollision) {
        const std::int32_t noMask = 0;
        const float noRadius = 0.0f;
        TargetProcess.Write(g_follow + cf::CollisionFilter, noMask);
        TargetProcess.Write(g_follow + cf::CameraRadius, noRadius);
    } else {
        TargetProcess.Write(g_follow + cf::CollisionFilter, g_orig.collisionFilter);
        TargetProcess.Write(g_follow + cf::CameraRadius, g_orig.radius);
    }
    g_applied = true;
}

} // namespace FreeCam
