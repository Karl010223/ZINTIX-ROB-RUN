#include "pch.h"
#include "SilentAim.h"
#include "RobRunSDK.h"
#include "RobRunMemory.h"
#include "Memory.h"
#include "DebugLog.h"
#include <algorithm>
#include <cmath>


namespace SilentAim {
namespace {

Status g_st;
std::uint64_t g_lastLog = 0;
bool g_backtrackActive = false;
int  g_savedSim = 0;
int  g_savedLook = 0;
std::uint64_t g_lastApply = 0;

bool Finite3(const Vector3& v)
{
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

// Ein int ist nur dann ein echter Zeitversatz, wenn er in der Groessenordnung
// eines Netzwerk-Fensters liegt.  Alles andere ist ein falsch aufgeloester
// Zeiger oder freigegebener Speicher.
bool PlausibleOffset(int v)
{
    return v >= -2000 && v <= 2000;
}

void Resolve(const RobRunReader::Snapshot* snap)
{
    g_st.inputModel = 0;
    g_st.lastLook = 0;
    g_st.shotInterp = 0;
    if (!snap) return;

    if (snap->battleModel > 0x10000)
        g_st.inputModel = RobRunMemory::ReadPtr(
            snap->battleModel + rr::BattleModel::BattleInputModel);
    if (snap->localCharacter > 0x10000) {
        g_st.lastLook = RobRunMemory::ReadPtr(
            snap->localCharacter + rr::BattleCharacterModel::LastLookDirection);
        g_st.shotInterp = RobRunMemory::ReadPtr(
            snap->localCharacter + rr::BattleCharacterModel::ShotInterpolation);
    }
    if (g_st.inputModel <= 0x10000) g_st.inputModel = 0;
    if (g_st.lastLook <= 0x10000) g_st.lastLook = 0;
    if (g_st.shotInterp <= 0x10000) g_st.shotInterp = 0;
}

} // namespace

void Observe(const RobRunReader::Snapshot* snap)
{
    // Der Aim-Worker laeuft im 2-ms-Takt.  Zum Messen des Wertebereichs
    // genuegt ein Blick pro 100 ms, und das sind zehn statt fuenfhundert
    // Scatter-Lesungen pro Sekunde.
    static std::uint64_t s_lastRead = 0;
    const std::uint64_t tick = GetTickCount64();
    if (s_lastRead != 0 && tick - s_lastRead < 100) return;
    s_lastRead = tick;

    Resolve(snap);
    if (!g_st.inputModel) {
        g_st.state = "kein InputModel";
        return;
    }

    int look = 0, player = 0, sim = 0;
    {
        Memory::ScopedScatter scatter(TargetProcess);
        if (!scatter.handle) return;
        TargetProcess.AddScatterReadRequest(scatter,
            g_st.inputModel + rr::BattleInputModel::ShotLookOffset,
            &look, sizeof(look));
        TargetProcess.AddScatterReadRequest(scatter,
            g_st.inputModel + rr::BattleInputModel::ShotPlayerTimeOffset,
            &player, sizeof(player));
        TargetProcess.AddScatterReadRequest(scatter,
            g_st.inputModel + rr::BattleInputModel::ShotSimulatedTimeOffset,
            &sim, sizeof(sim));
        TargetProcess.ExecuteReadScatter(scatter);
    }

    // Nur plausible Werte in den gemessenen Bereich aufnehmen, sonst zieht ein
    // einzelner Fehlgriff die Grenzen ins Unbrauchbare.
    if (!PlausibleOffset(look) || !PlausibleOffset(player) || !PlausibleOffset(sim)) {
        g_st.state = "unplausible Werte";
        return;
    }

    g_st.liveLookOffset = look;
    g_st.livePlayerOffset = player;
    g_st.liveSimOffset = sim;

    // Der Bereich, den das Spiel selbst benutzt.  Nur der ist unverdaechtig,
    // und nur dort klemmt der Server nicht.  Der Nullwert zaehlt nicht mit:
    // zwischen zwei Schuessen steht da meist 0.
    if (sim != 0) {
        if (!g_st.haveRange) {
            g_st.minSimOffset = g_st.maxSimOffset = sim;
            g_st.haveRange = true;
        } else {
            g_st.minSimOffset = std::min(g_st.minSimOffset, sim);
            g_st.maxSimOffset = std::max(g_st.maxSimOffset, sim);
        }
    }

    const std::uint64_t now = GetTickCount64();
    if (now - g_lastLog >= 1000) {
        g_lastLog = now;
        DLOG("SilentAim: input=%llx lastLook=%llx shotInterp=%llx "
             "look=%d player=%d sim=%d gemessen=[%d..%d]%s",
            (unsigned long long)g_st.inputModel,
            (unsigned long long)g_st.lastLook,
            (unsigned long long)g_st.shotInterp,
            look, player, sim,
            g_st.minSimOffset, g_st.maxSimOffset,
            g_st.haveRange ? "" : " (noch nichts gesehen)");
    }
}

bool Apply(const RobRunReader::Snapshot* snap, const Vector3& direction,
    float yaw, float pitch, const AimConfig& cfg)
{
    g_st.wrote = false;
    if (!cfg.SilentAim) {
        g_st.state = "aus";
        return false;
    }
    if (!Finite3(direction)) {
        g_st.state = "Richtung ungueltig";
        return false;
    }
    const float len2 = direction.x * direction.x + direction.y * direction.y +
        direction.z * direction.z;
    if (!std::isfinite(len2) || len2 < 0.64f || len2 > 1.44f) {
        g_st.state = "Richtung nicht normiert";
        return false;
    }
    if (!g_st.lastLook && !g_st.shotInterp) {
        g_st.state = "keine Zielobjekte";
        return false;
    }

    // Gegenprobe vor jedem Schreibvorgang: die Objekte muessen noch die sein,
    // die der Charakter jetzt besitzt.  Nach einem Rundenwechsel behaelt
    // freigegebener Speicher seine alten Werte und bestaendet jede reine
    // Zahlenpruefung.
    std::uintptr_t liveLast = 0, liveInterp = 0;
    if (snap && snap->localCharacter > 0x10000) {
        Memory::ScopedScatter scatter(TargetProcess);
        if (!scatter.handle) return false;
        TargetProcess.AddScatterReadRequest(scatter,
            snap->localCharacter + rr::BattleCharacterModel::LastLookDirection,
            &liveLast, sizeof(liveLast));
        TargetProcess.AddScatterReadRequest(scatter,
            snap->localCharacter + rr::BattleCharacterModel::ShotInterpolation,
            &liveInterp, sizeof(liveInterp));
        TargetProcess.ExecuteReadScatter(scatter);
    }
    if (liveLast != g_st.lastLook || liveInterp != g_st.shotInterp) {
        // Pointer haben sich geaendert (z.B. nach Rundenwechsel oder erstem
        // Tick). Resolve aktualisiert g_st mit den eben gelesenen Live-Werten.
        // Die Live-Werte kommen direkt aus dem Spiel, Resolve liest sie neu
        // aus dem Speicher -- wenn sie jetzt uebereinstimmen ist es sicher.
        Resolve(snap);
        // liveLast/liveInterp wurden oben gerade frisch gelesen.
        // Nach Resolve zeigen g_st.lastLook/shotInterp auf die neuen Objekte.
        // Wenn sie mit den Live-Werten uebereinstimmen, ist das Objekt gueltig.
        if (g_st.lastLook != liveLast || g_st.shotInterp != liveInterp) {
            g_st.state = "Objekt gewechselt";
            return false;
        }
    }

    Vector3 dir = direction;
    {
        Memory::ScopedScatter scatter(TargetProcess);
        if (!scatter.handle) return false;

        // Die Quelle: ShotInterpolationSystem traegt LastLookDirection in das
        // ShotInterpolationModel, und ShotArgsSystem rechnet den Schuss damit.
        if (g_st.lastLook) {
            TargetProcess.AddScatterWriteRequest(scatter,
                g_st.lastLook + rr::LastLookDirectionModel::Yaw,
                &yaw, sizeof(yaw));
            TargetProcess.AddScatterWriteRequest(scatter,
                g_st.lastLook + rr::LastLookDirectionModel::Pitch,
                &pitch, sizeof(pitch));
            TargetProcess.AddScatterWriteRequest(scatter,
                g_st.lastLook + rr::LastLookDirectionModel::Direction,
                &dir, sizeof(dir));
        }
        // Zusaetzlich direkt in das Ziel, damit ein Schuss im selben Tick
        // nicht noch die alte Richtung erwischt.
        if (g_st.shotInterp) {
            TargetProcess.AddScatterWriteRequest(scatter,
                g_st.shotInterp + rr::ShotInterpolationModel::LookDirection,
                &dir, sizeof(dir));
        }

        // Backtrack: nur innerhalb des Bereichs, den das Spiel selbst
        // benutzt.  Ohne Messung wird nichts geschrieben -- ein geratener
        // Zeitversatz wird entweder geklemmt oder faellt auf.
        if (cfg.SilentBacktrack && g_st.inputModel && g_st.haveRange) {
            int want = std::clamp(cfg.SilentBacktrackMs,
                g_st.minSimOffset, g_st.maxSimOffset);
            if (!g_backtrackActive) {
                g_savedSim = g_st.liveSimOffset;
                g_savedLook = g_st.liveLookOffset;
                g_backtrackActive = true;
            }
            TargetProcess.AddScatterWriteRequest(scatter,
                g_st.inputModel + rr::BattleInputModel::ShotSimulatedTimeOffset,
                &want, sizeof(want));
        }

        TargetProcess.ExecuteWriteScatter(scatter);
    }

    g_st.wrote = true;
    g_lastApply = GetTickCount64();
    g_st.state = cfg.SilentBacktrack
        ? (g_st.haveRange ? "Richtung + Backtrack" : "Richtung (Backtrack wartet auf Messung)")
        : "Richtung";
    return true;
}

void Release(const RobRunReader::Snapshot* snap, const AimConfig& cfg)
{
    (void)cfg;
    (void)snap;
    if (!g_backtrackActive || !g_st.inputModel) {
        g_backtrackActive = false;
        return;
    }
    // Erst zuruecknehmen, wenn wirklich nicht mehr gezielt wird.  So braucht
    // der Aufrufer nichts ueber den Zustand zu wissen und es genuegt ein
    // Aufruf im Takt des Workers.
    if (g_lastApply != 0 && GetTickCount64() - g_lastApply < 250) return;
    Memory::ScopedScatter scatter(TargetProcess);
    if (scatter.handle) {
        TargetProcess.AddScatterWriteRequest(scatter,
            g_st.inputModel + rr::BattleInputModel::ShotSimulatedTimeOffset,
            &g_savedSim, sizeof(g_savedSim));
        TargetProcess.AddScatterWriteRequest(scatter,
            g_st.inputModel + rr::BattleInputModel::ShotLookOffset,
            &g_savedLook, sizeof(g_savedLook));
        TargetProcess.ExecuteWriteScatter(scatter);
    }
    g_backtrackActive = false;
}

const Status& State() { return g_st; }

}
