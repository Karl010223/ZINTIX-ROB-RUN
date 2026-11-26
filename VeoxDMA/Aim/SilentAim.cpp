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

// Der echte BattleModel-Offset fuer BattleInputModel.  0x50 war falsch
// (das ist EntityModelDict).  Beim ersten Fund wird er gecacht und bleibt
// dann fest.  -1 bedeutet: noch nicht gefunden.
static std::uintptr_t g_inputModelOffset = static_cast<std::uintptr_t>(-1);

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

// Prueft ob ein Pointer ein plausibles BattleInputModel sein koennte:
// IsShot (0x34) muss 0 oder 1 sein, die drei Zeit-Offsets muessen im
// Netzwerkfenster liegen.  Falsch-Positive sind sehr unwahrscheinlich,
// weil alle vier Felder gleichzeitig stimmen muessen.
static bool LooksLikeInputModel(std::uintptr_t ptr)
{
    if (ptr <= 0x10000) return false;
    // IsShot ist ein bool/byte bei 0x34.  Wir lesen ein uint8.
    uint8_t isShot = 0xFF;
    int look = 0x7FFFFFFF, player = 0x7FFFFFFF, sim = 0x7FFFFFFF;
    {
        Memory::ScopedScatter scatter(TargetProcess);
        if (!scatter.handle) return false;
        TargetProcess.AddScatterReadRequest(scatter, ptr + rr::BattleInputModel::IsShot,   &isShot,  sizeof(isShot));
        TargetProcess.AddScatterReadRequest(scatter, ptr + rr::BattleInputModel::ShotLookOffset,          &look,   sizeof(look));
        TargetProcess.AddScatterReadRequest(scatter, ptr + rr::BattleInputModel::ShotPlayerTimeOffset,     &player, sizeof(player));
        TargetProcess.AddScatterReadRequest(scatter, ptr + rr::BattleInputModel::ShotSimulatedTimeOffset,  &sim,    sizeof(sim));
        TargetProcess.ExecuteReadScatter(scatter);
    }
    if (isShot > 1) return false;
    if (!PlausibleOffset(look) || !PlausibleOffset(player) || !PlausibleOffset(sim)) return false;
    return true;
}

void Resolve(const RobRunReader::Snapshot* snap)
{
    g_st.inputModel = 0;
    g_st.lastLook = 0;
    g_st.shotInterp = 0;
    if (!snap) return;

    // BattleInputModel: 0x50 war falsch (kollidiert mit EntityModelDict).
    // Zuerst gecachten Offset probieren; wenn er nicht mehr stimmt oder noch
    // unbekannt ist, alle Kandidaten in 0x58..0x88 (8-Byte-Schritte) scannen.
    if (snap->battleModel > 0x10000) {
        // Gecachten Offset validieren
        if (g_inputModelOffset != static_cast<std::uintptr_t>(-1)) {
            const std::uintptr_t cand = RobRunMemory::ReadPtr(
                snap->battleModel + g_inputModelOffset);
            if (!LooksLikeInputModel(cand)) {
                // Nicht mehr gueltig -- erneut scannen (Offset VOR dem Reset loggen)
                DLOG("SilentAim: gecachter InputModel-Offset 0x%X ungueltig, scanne neu",
                    (unsigned)g_inputModelOffset);
                g_inputModelOffset = static_cast<std::uintptr_t>(-1);
            } else {
                g_st.inputModel = cand;
            }
        }

        // Scan: alle 8-Byte-Slots zwischen 0x48 und 0xC0
        if (g_inputModelOffset == static_cast<std::uintptr_t>(-1)) {
            static const std::uintptr_t kCandidates[] = {
                0x48, 0x50, 0x58, 0x60, 0x68, 0x70, 0x78,
                0x80, 0x88, 0x90, 0x98, 0xA0, 0xA8, 0xB0, 0xB8, 0xC0
            };
            for (auto off : kCandidates) {
                // 0x50 = EntityModelDict, 0x90 = BattleEntitiesModel -- ueberspringen
                if (off == 0x50 || off == 0x90) continue;
                const std::uintptr_t ptr = RobRunMemory::ReadPtr(
                    snap->battleModel + off);
                if (LooksLikeInputModel(ptr)) {
                    g_inputModelOffset = off;
                    g_st.inputModel = ptr;
                    DLOG("SilentAim: BattleInputModel gefunden bei BM+0x%X ptr=0x%llX",
                        (unsigned)off, (unsigned long long)ptr);
                    break;
                }
            }
            if (g_inputModelOffset == static_cast<std::uintptr_t>(-1)) {
                DLOG("SilentAim: BattleInputModel NICHT gefunden -- kein Treffer in 0x48..0xC0");
            }
        }
    }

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
    // Observe laeuft jetzt auch aus dem 6-ms-Tick (zusaetzlich zum 50-ms-
    // Loot-Tick), damit wir IsShot=1 erwischen koennen.  Throttle auf 5 ms
    // reduziert: genug fuer IsShot-Erkennung, aber kein Scatter-Flood.
    static std::uint64_t s_lastRead = 0;
    const std::uint64_t tick = GetTickCount64();
    if (s_lastRead != 0 && tick - s_lastRead < 5) return;
    s_lastRead = tick;

    // -----------------------------------------------------------------
    // RAW-SCAN-DUMP: BattleModel-Slots 0x48..0xC0 als Pointer ausgeben,
    // BEVOR Resolve() laeuft.  So sehen wir was wirklich dort steht,
    // auch wenn kein inputModel gefunden wird.
    // Einmal pro Sekunde oder bei Mausdruck.
    {
        static std::uint64_t s_lastScanDump = 0;
        static bool s_scanLmbPrev = false;
        const bool lmbNow = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
        const bool scanDue = (tick - s_lastScanDump) >= 1000 || (lmbNow && !s_scanLmbPrev);
        s_scanLmbPrev = lmbNow;
        if (scanDue && snap && snap->battleModel > 0x10000) {
            s_lastScanDump = tick;
            // Slots 0x48..0xC0 auslesen (25 Pointer a 8 Byte)
            static const std::uintptr_t kSlots[] = {
                0x48,0x50,0x58,0x60,0x68,0x70,0x78,
                0x80,0x88,0x90,0x98,0xA0,0xA8,0xB0,0xB8,0xC0
            };
            std::uintptr_t ptrs[16] = {};
            {
                Memory::ScopedScatter scatter(TargetProcess);
                if (scatter.handle) {
                    for (int i = 0; i < 16; ++i)
                        TargetProcess.AddScatterReadRequest(scatter,
                            snap->battleModel + kSlots[i], &ptrs[i], sizeof(ptrs[i]));
                    TargetProcess.ExecuteReadScatter(scatter);
                }
            }
            char slotbuf[16 * 24 + 64];
            char* q = slotbuf;
            q += sprintf(q, "BM=0x%llX lmb=%d\n", (unsigned long long)snap->battleModel, (int)lmbNow);
            for (int i = 0; i < 16; ++i) {
                q += sprintf(q, "  [0x%02X]=0x%llX", (unsigned)kSlots[i], (unsigned long long)ptrs[i]);
                if ((i & 1) == 1) { *q++ = '\n'; }
            }
            *q = '\0';
            DLOG("SilentAim SCAN-DUMP:\n%s", slotbuf);

            // Fuer jeden Slot: 8 Bytes ab ptr+0x30 lesen (IsShot-Bereich)
            // damit wir die rohen Werte sehen
            for (int i = 0; i < 16; ++i) {
                if (ptrs[i] <= 0x10000) continue;
                uint8_t raw[16] = {};
                {
                    Memory::ScopedScatter scatter(TargetProcess);
                    if (scatter.handle) {
                        TargetProcess.AddScatterReadRequest(scatter,
                            ptrs[i] + 0x30, raw, sizeof(raw));
                        TargetProcess.ExecuteReadScatter(scatter);
                    }
                }
                DLOG("  [0x%02X] ptr+0x30: %02X %02X %02X %02X | %02X %02X %02X %02X | %02X %02X %02X %02X | %02X %02X %02X %02X",
                    (unsigned)kSlots[i],
                    raw[0],raw[1],raw[2],raw[3],raw[4],raw[5],raw[6],raw[7],
                    raw[8],raw[9],raw[10],raw[11],raw[12],raw[13],raw[14],raw[15]);
            }
        }
    }

    Resolve(snap);
    if (!g_st.inputModel) {
        g_st.state = "kein InputModel";
        return;
    }

    // Raw-Dump: 80 Bytes ab inputModel+0x10 lesen (nur wenn inputModel gefunden).
    static uint8_t s_prevDump[80] = {};
    static bool    s_hasPrevDump  = false;
    static std::uint64_t s_lastDump = 0;
    uint8_t rawDump[80] = {};
    {
        Memory::ScopedScatter scatter(TargetProcess);
        if (!scatter.handle) return;
        TargetProcess.AddScatterReadRequest(scatter,
            g_st.inputModel + 0x10, rawDump, sizeof(rawDump));
        TargetProcess.ExecuteReadScatter(scatter);
    }
    const bool lmbDown = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    bool dumpChanged = s_hasPrevDump && memcmp(rawDump, s_prevDump, sizeof(rawDump)) != 0;
    bool dumpDue     = (tick - s_lastDump) >= 1000;
    if (lmbDown || dumpChanged || dumpDue) {
        char hexbuf[80 * 3 + 1];
        char* p = hexbuf;
        for (int i = 0; i < 80; ++i) {
            sprintf(p, "%02X ", rawDump[i]);
            p += 3;
        }
        *p = '\0';
        DLOG("SilentAim DUMP [+0x10..+0x5F] lmb=%d changed=%d:\n  %s",
            (int)lmbDown, (int)dumpChanged, hexbuf);
        memcpy(s_prevDump, rawDump, sizeof(rawDump));
        s_hasPrevDump = true;
        s_lastDump = tick;
    }

    uint8_t isShotRaw = 0;
    int look = 0, player = 0, sim = 0;
    {
        Memory::ScopedScatter scatter(TargetProcess);
        if (!scatter.handle) return;
        TargetProcess.AddScatterReadRequest(scatter,
            g_st.inputModel + rr::BattleInputModel::IsShot,
            &isShotRaw, sizeof(isShotRaw));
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
    // IsShot ist nur fuer einen kurzen Tick gesetzt.  Wir halten den Wert
    // fuer bis zu 30 ms (zwei Spiel-Frames bei 60 Hz), damit Apply() ihn
    // mit Sicherheit sieht, auch wenn Observe() leicht versetzt laeuft.
    static std::uint64_t s_isShotSince = 0;
    static bool s_wasShotLogged = false;
    if (isShotRaw == 1) {
        if (!g_st.isShot) {
            // Erster Tick mit IsShot=1 -- sofort loggen (nicht gedrosselt),
            // damit wir im Debug-Log sehen ob wir den Shot-Moment erwischen.
            DLOG("SilentAim: IsShot=1 erkannt! look=%d sim=%d input=%llx",
                look, sim, (unsigned long long)g_st.inputModel);
            s_wasShotLogged = true;
        }
        g_st.isShot = true;
        s_isShotSince = tick;
    } else if (g_st.isShot && tick - s_isShotSince > 30) {
        g_st.isShot = false;
        s_wasShotLogged = false;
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
             "isShot=%d look=%d player=%d sim=%d gemessen=[%d..%d]%s",
            (unsigned long long)g_st.inputModel,
            (unsigned long long)g_st.lastLook,
            (unsigned long long)g_st.shotInterp,
            (int)g_st.isShot,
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
    // Transienter DMA-Fehler liefert Null zurueck: in dem Fall den gecachten
    // g_st-Wert weiterverwenden statt faelschlicherweise Resolve() zu rufen.
    // Ohne diesen Guard wuerde ein einziger schlechter Read das Schreiben
    // fuer diesen Tick blockieren ("Objekt gewechselt").
    if (liveLast <= 0x10000 && liveInterp <= 0x10000) {
        // Beide Null/ungueltig -> DMA-Fehler, gecachte Werte behalten
        liveLast   = g_st.lastLook;
        liveInterp = g_st.shotInterp;
        DLOG("SilentAim::Apply: Live-Read Null/ungueltig, behalte gecachte Pointer");
    }
    if (liveLast != g_st.lastLook || liveInterp != g_st.shotInterp) {
        // Pointer haben sich geaendert (z.B. nach Rundenwechsel oder erstem
        // Tick). Resolve aktualisiert g_st mit den eben gelesenen Live-Werten.
        // Die Live-Werte kommen direkt aus dem Spiel, Resolve liest sie neu
        // aus dem Speicher -- wenn sie jetzt uebereinstimmen ist es sicher.
        Resolve(snap);
        // Nach Resolve zeigen g_st.lastLook/shotInterp auf die neuen Objekte.
        // Wenn sie mit den Live-Werten uebereinstimmen, ist das Objekt gueltig.
        // Wenn Resolve() fehlschlaegt (g_st.lastLook == 0) aber die Live-Werte
        // gueltig sind, schreiben wir trotzdem: Live-Werte sind Ground-Truth.
        if (g_st.lastLook == 0 && liveLast > 0x10000) {
            // Resolve hat keinen Cache, aber Live-Pointer sind frisch gelesen.
            // Direkt verwenden und im naechsten Observe()-Lauf cachen lassen.
            g_st.lastLook  = liveLast;
            g_st.shotInterp = liveInterp;
            DLOG("SilentAim::Apply: Resolve kein Cache, nutze Live-Pointer direkt");
        } else if (g_st.lastLook != liveLast || g_st.shotInterp != liveInterp) {
            g_st.state = "Objekt gewechselt";
            return false;
        }
    }

    Vector3 dir = direction;
    {
        Memory::ScopedScatter scatter(TargetProcess);
        if (!scatter.handle) return false;

        // LastLookDirectionModel: Yaw/Pitch/Direction -- wird von
        // ShotInterpolationSystem jeden Frame in ShotInterpolationModel
        // kopiert.  Immer schreiben: so steht unsere Zielrichtung bereit,
        // bevor das Spiel die Kopier-System-Schleife ausfuehrt.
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
        // ShotInterpolationModel::LookDirection (BCM+0x108, +0x1C) ist das
        // Feld, aus dem ShotArgsSystem die Schussrichtung liest.  Das Spiel-
        // eigene ShotInterpolationSystem ueberschreibt es jeden Frame mit der
        // echten Kamerarichtung.  Wir muessen es also genau im Schuss-Moment
        // ueberschreiben.
        //
        // Der Spiel-eigene IsShot-Flag (BattleInputModel) wurde nie gefunden
        // (falsches/genulltes Objekt).  Stattdessen nutzen wir das, was wir
        // sicher kennen: die LINKE MAUSTASTE.  Wenn der Spieler schiesst, ist
        // LMB gedrueckt -- genau dann schreiben wir unsere Richtung, und zwar
        // JEDEN Apply-Tick waehrend des Haltens, damit wir das Kopiersystem
        // im richtigen Frame ueberbieten.  Ausserhalb des Schusses NICHTS
        // schreiben, sonst verreisst es die Sicht.
        // Nachlauffenster: Beim schnellen Tap-Fire ist LMB oft schon los,
        // bevor das Spiel den Schuss-Tick verarbeitet.  Deshalb gilt "Schuss"
        // nicht nur solange LMB gedrueckt ist, sondern noch 160 ms danach --
        // so deckt das shotInterp-Write-Fenster auch kurze Klicks sicher ab.
        const bool lmbNow = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
        static std::uint64_t s_lastLmb = 0;
        const std::uint64_t lmbTick = GetTickCount64();
        if (lmbNow) s_lastLmb = lmbTick;
        const bool lmbDown = lmbNow || (lmbTick - s_lastLmb < 160);
        if (g_st.shotInterp && lmbDown) {
            TargetProcess.AddScatterWriteRequest(scatter,
                g_st.shotInterp + rr::ShotInterpolationModel::LookDirection,
                &dir, sizeof(dir));
        }
        // BattleCharacterModel::LookDirection / ReplicatedLookDirection werden
        // NICHT mehr geschrieben: das Spiel klemmt beim gleichzeitigen Write
        // auf diese Il2Cpp-managed Felder und crasht.  ShotArgsSystem liest
        // primaer aus ShotInterpolationModel (oben), das genuegt.

        // READBACK-DIAGNOSE: Nach dem Write (gleicher Scatter) sofort Yaw/Pitch
        // des lastLook-Objekts zuruecklesen.  So sehen wir im Log ob unser
        // Write wirklich im Spielspeicher landet oder vom Spiel/DMA verworfen
        // wird.  Gedrosselt auf 1x/Sekunde.
        static std::uint64_t s_lastRb = 0;
        const std::uint64_t rbNow = GetTickCount64();
        // Readback waehrend LMB sofort (jeder Schuss), sonst gedrosselt 1x/s.
        const bool rbDue = lmbDown || (rbNow - s_lastRb >= 1000);
        if (g_st.lastLook && rbDue) {
            s_lastRb = rbNow;
            Vector3 rbShotDir{};
            TargetProcess.ExecuteWriteScatter(scatter);  // Write zuerst ausfuehren
            if (g_st.shotInterp) {
                Memory::ScopedScatter rb(TargetProcess);
                if (rb.handle) {
                    TargetProcess.AddScatterReadRequest(rb,
                        g_st.shotInterp + rr::ShotInterpolationModel::LookDirection,
                        &rbShotDir, sizeof(rbShotDir));
                    TargetProcess.ExecuteReadScatter(rb);
                }
            }
            DLOG("SilentAim::Apply lmb=%d dir=(%.3f,%.3f,%.3f) | shotInterp.LookDir gelesen=(%.3f,%.3f,%.3f) %s",
                (int)lmbDown, dir.x, dir.y, dir.z,
                rbShotDir.x, rbShotDir.y, rbShotDir.z,
                lmbDown ? "<== SCHUSS, shotInterp geschrieben" : "");
            g_st.wrote = true;
            g_lastApply = GetTickCount64();
            g_st.state = lmbDown ? "Schuss (shotInterp)" : "Richtung (readback)";
            return true;  // Scatter schon ausgefuehrt, nicht nochmal unten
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
