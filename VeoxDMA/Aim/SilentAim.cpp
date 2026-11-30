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
// Letzte in Apply berechnete Zielrichtung + Zeitstempel.  Observe() schreibt
// sie zusaetzlich (alle 5 ms), um die Schreibrate von shotInterp zu verdoppeln
// und das Wettrennen gegen das Kamera-Kopiersystem oefter zu gewinnen.
Vector3 g_lastDir{};
std::uint64_t g_lastDirMs = 0;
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

    Resolve(snap);
    if (!g_st.inputModel) {
        g_st.state = "kein InputModel";
        return;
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

bool IsGameFiring(const RobRunReader::Snapshot* snap)
{
    // Ergebnis ~5 ms cachen: Gate und Apply rufen im selben Tick, so wird die
    // Zeiger-Kette nur einmal gelesen.
    static std::uint64_t s_lastQuery = 0;
    static bool s_lastResult = false;
    const std::uint64_t now = GetTickCount64();
    if (s_lastQuery != 0 && now - s_lastQuery < 5) return s_lastResult;
    s_lastQuery = now;
    s_lastResult = false;

    if (!snap || snap->battleModel <= 0x10000) return false;

    // Client-Zeiger cachen, alle 500 ms neu aufloesen (wie der Recoil-Code):
    // battleModel -> BattleEntitiesModel -> LocalPlayerEntityModel -> Client.
    static std::uintptr_t s_client = 0;
    static std::uint64_t s_lastClientCheck = 0;
    if (s_client <= 0x10000 || now - s_lastClientCheck > 500) {
        s_lastClientCheck = now;
        const auto be = RobRunMemory::ReadPtr(
            snap->battleModel + rr::BattleModel::BattleEntitiesModel);
        if (be <= 0x10000) { s_client = 0; return false; }
        const auto lp = RobRunMemory::ReadPtr(
            be + rr::BattleEntitiesModel::LocalPlayerEntityModel);
        if (lp <= 0x10000) { s_client = 0; return false; }
        s_client = RobRunMemory::ReadPtr(lp + rr::PlayerEntityModel::Client);
        if (s_client <= 0x10000) { s_client = 0; return false; }
    }

    const auto fireModel = RobRunMemory::ReadPtr(
        s_client + rr::CharacterClientModel::FireModel);
    if (fireModel <= 0x10000) { s_client = 0; return false; }

    // Ungecacht lesen (ReadBytes waere bis 600 ms alt).
    struct { std::uint8_t isFiring; std::uint8_t hasShot; std::uint8_t pad[2];
             std::int32_t shotIndex; } fire{};
    if (!RobRunMemory::ReadBytesFresh(
            fireModel + rr::CharacterFireModel::IsFiring, &fire, sizeof(fire)))
        return false;

    s_lastResult = (fire.isFiring != 0) || (fire.hasShot != 0);
    return s_lastResult;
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
    g_lastDir = dir;                      // fuer den Observe-Zusatzschreib
    g_lastDirMs = GetTickCount64();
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
        // Schuss-Erkennung.  WICHTIG fuer 2-PC-Setups: GetAsyncKeyState liest
        // die Maus des DMA-PCs und sieht den Klick auf dem Game-PC NIE.
        // Deshalb primaer der echte Fire-Flag ueber DMA (IsGameFiring); die
        // lokale Maustaste bleibt als OR fuer Single-PC-Nutzer.  Nachlauf-
        // fenster 160 ms: beim schnellen Tap ist der Flag schon weg, bevor
        // das Spiel den Schuss-Tick verarbeitet.
        const bool lmbNow = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
        const bool gameFiring = IsGameFiring(snap);
        static std::uint64_t s_lastLmb = 0;
        const std::uint64_t lmbTick = GetTickCount64();
        if (lmbNow || gameFiring) s_lastLmb = lmbTick;
        const bool lmbDown = lmbNow || gameFiring || (lmbTick - s_lastLmb < 160);

        // NEUER ANSATZ: shotInterp.LookDirection DURCHGEHEND vorschreiben,
        // nicht erst beim erkannten Schuss.  Grund: HasShot kippt erst,
        // NACHDEM ShotArgsSystem die Richtung schon gelesen hat -- der
        // schuss-gated Write kam also immer zu spaet.  Zusaetzlich ueber-
        // schreibt ShotInterpolationSystem das Feld jeden Frame aus der
        // Kamera.  Indem wir jeden Apply-Tick (6 ms, ~2-3x pro Spiel-Frame)
        // schreiben, steht unsere Richtung schon drin, wenn der Schuss faellt.
        // Bewegt die Sicht NICHT (getestet), also silent.
        // Fuer Dauerbetrieb Aim-Taste auf "Immer" stellen.
        if (g_st.shotInterp) {
            TargetProcess.AddScatterWriteRequest(scatter,
                g_st.shotInterp + rr::ShotInterpolationModel::LookDirection,
                &dir, sizeof(dir));
        }

        // Bisherige Test-Ergebnisse (Stand: alle NICHT erfolgreich):
        //  - shotInterp.LookDirection: Write landet, Kugel folgt NICHT.
        //  - PlayerRotationInput Yaw/Pitch: bewegt die SICHT zum Gegner
        //    (kameragebunden, kein Silent), trifft trotzdem nicht.
        //  - BattleCharacterModel::ReplicatedLookDirection (0x78): CRASHT
        //    das Spiel beim Schuss.  Nicht schreiben.
        // Es bleibt nur der shotInterp-Write oben (harmlos, landet sauber).
        // BattleCharacterModel::LookDirection / ReplicatedLookDirection werden
        // NICHT geschrieben: das Spiel klemmt beim Write
        // auf diese Il2Cpp-managed Felder und crasht.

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
            float rbRotYaw = 0.f, rbRotPitch = 0.f;
            TargetProcess.ExecuteWriteScatter(scatter);  // Write zuerst ausfuehren
            {
                Memory::ScopedScatter rb(TargetProcess);
                if (rb.handle) {
                    if (g_st.shotInterp)
                        TargetProcess.AddScatterReadRequest(rb,
                            g_st.shotInterp + rr::ShotInterpolationModel::LookDirection,
                            &rbShotDir, sizeof(rbShotDir));
                    if (snap && snap->playerRotationInput > 0x10000) {
                        TargetProcess.AddScatterReadRequest(rb,
                            snap->playerRotationInput + rr::PlayerRotationInputModel::Yaw,
                            &rbRotYaw, sizeof(rbRotYaw));
                        TargetProcess.AddScatterReadRequest(rb,
                            snap->playerRotationInput + rr::PlayerRotationInputModel::Pitch,
                            &rbRotPitch, sizeof(rbRotPitch));
                    }
                    TargetProcess.ExecuteReadScatter(rb);
                }
            }
            DLOG("SilentAim::Apply fire=%d(lmb=%d dma=%d) yaw=%.3f pitch=%.3f | shotInterp=(%.3f,%.3f,%.3f) rotIn(yaw=%.3f pitch=%.3f) %s",
                (int)lmbDown, (int)lmbNow, (int)gameFiring, yaw, pitch,
                rbShotDir.x, rbShotDir.y, rbShotDir.z, rbRotYaw, rbRotPitch,
                lmbDown ? "<== SCHUSS geschrieben" : "");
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

static float AngleDeg(const Vector3& a, const Vector3& b)
{
    const float la = std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z);
    const float lb = std::sqrt(b.x * b.x + b.y * b.y + b.z * b.z);
    if (!(la > 1e-4f) || !(lb > 1e-4f)) return -1.f;
    float d = (a.x * b.x + a.y * b.y + a.z * b.z) / (la * lb);
    d = std::clamp(d, -1.f, 1.f);
    return std::acos(d) * 57.29578f;
}

void DiagShot(const RobRunReader::Snapshot* snap)
{
    if (!snap || snap->localCharacter <= 0x10000) return;
    static std::uint64_t s_last = 0, s_burstStart = 0;
    static int s_n = 0;
    static bool s_prev = false;
    const bool firing = IsGameFiring(snap);
    const std::uint64_t now = GetTickCount64();
    if (!firing) { s_prev = false; return; }
    if (!s_prev) { s_prev = true; s_burstStart = now; s_n = 0; }
    // Hoechstens 12 Zeilen pro Feuerstoss, mindestens 15 ms Abstand.
    if (s_n >= 12 || now - s_last < 15) return;
    s_last = now;
    ++s_n;

    Vector3 siPos{}, siLook{}, llDir{}, camFwd{};
    float llYaw = 0.f, llPitch = 0.f;
    float ldm[5] = {};          // 0x10..0x23: Value (3 Floats), Pad, Yaw ab 0x1C
    float ldmYaw = 0.f, ldmPitch = 0.f;
    float rotYaw = 0.f, rotPitch = 0.f;
    std::uintptr_t si = g_st.shotInterp, ll = g_st.lastLook;
    {
        Memory::ScopedScatter sc(TargetProcess);
        if (!sc.handle) return;
        if (si > 0x10000) {
            TargetProcess.AddScatterReadRequest(sc, si + rr::ShotInterpolationModel::Position, &siPos, sizeof(siPos));
            TargetProcess.AddScatterReadRequest(sc, si + rr::ShotInterpolationModel::LookDirection, &siLook, sizeof(siLook));
        }
        if (ll > 0x10000) {
            TargetProcess.AddScatterReadRequest(sc, ll + rr::LastLookDirectionModel::Yaw, &llYaw, sizeof(llYaw));
            TargetProcess.AddScatterReadRequest(sc, ll + rr::LastLookDirectionModel::Pitch, &llPitch, sizeof(llPitch));
            TargetProcess.AddScatterReadRequest(sc, ll + rr::LastLookDirectionModel::Direction, &llDir, sizeof(llDir));
        }
        if (snap->lookDirectionModel > 0x10000) {
            TargetProcess.AddScatterReadRequest(sc, snap->lookDirectionModel + rr::LookDirectionModel::Value, ldm, 12);
            TargetProcess.AddScatterReadRequest(sc, snap->lookDirectionModel + rr::LookDirectionModel::Yaw, &ldmYaw, sizeof(ldmYaw));
            TargetProcess.AddScatterReadRequest(sc, snap->lookDirectionModel + rr::LookDirectionModel::Pitch, &ldmPitch, sizeof(ldmPitch));
        }
        if (snap->playerRotationInput > 0x10000) {
            TargetProcess.AddScatterReadRequest(sc, snap->playerRotationInput + rr::PlayerRotationInputModel::Yaw, &rotYaw, sizeof(rotYaw));
            TargetProcess.AddScatterReadRequest(sc, snap->playerRotationInput + rr::PlayerRotationInputModel::Pitch, &rotPitch, sizeof(rotPitch));
        }
        if (snap->cameraModel > 0x10000)
            TargetProcess.AddScatterReadRequest(sc, snap->cameraModel + rr::BattleCameraModelOffsets::Forward, &camFwd, sizeof(camFwd));
        TargetProcess.ExecuteReadScatter(sc);
    }
    const Vector3 ldmVal{ ldm[0], ldm[1], ldm[2] };
    const bool haveWant = g_lastDirMs != 0 && Finite3(g_lastDir);
    const long long wantAge = haveWant ? static_cast<long long>(now - g_lastDirMs) : -1;
    const Vector3 want = haveWant ? g_lastDir : Vector3{};
    DLOG("ShotDiag #%d t+%llums | shotInterp=(%.3f,%.3f,%.3f) lastLook=(%.3f,%.3f,%.3f) y/p=(%.3f,%.3f) | lookModel=(%.3f,%.3f,%.3f) y/p=(%.3f,%.3f) | rotIn y/p=(%.3f,%.3f) | cam=(%.3f,%.3f,%.3f) | gewollt=(%.3f,%.3f,%.3f) alter=%lldms | Winkel zu gewollt [Grad]: shotInterp=%.1f lastLook=%.1f lookModel=%.1f cam=%.1f",
        s_n, (unsigned long long)(now - s_burstStart),
        siLook.x, siLook.y, siLook.z, llDir.x, llDir.y, llDir.z, llYaw, llPitch,
        ldmVal.x, ldmVal.y, ldmVal.z, ldmYaw, ldmPitch, rotYaw, rotPitch,
        camFwd.x, camFwd.y, camFwd.z, want.x, want.y, want.z, wantAge,
        haveWant ? AngleDeg(siLook, want) : -1.f, haveWant ? AngleDeg(llDir, want) : -1.f,
        haveWant ? AngleDeg(ldmVal, want) : -1.f, haveWant ? AngleDeg(camFwd, want) : -1.f);
}

void WritePreplaced(const RobRunReader::Snapshot* snap)
{
    // Hochfrequenter Vorschreib: schreibt die zuletzt in Apply berechnete
    // Zielrichtung erneut in shotInterp.LookDirection.  Wird jede Aim-Worker-
    // Iteration (~2 ms) aufgerufen -- 3x haeufiger als Apply (6 ms) und ueber
    // die Zeit verteilt, damit unsere Richtung oefter im Feld steht, wenn der
    // Schuss faellt, und das Kamera-Kopiersystem seltener gewinnt.
    // Nur wenn eine frische Zielrichtung anliegt (<120 ms), d.h. Silent Aim
    // aktiv und ein Ziel vorhanden ist.
    if (!snap) return;
    const std::uint64_t now = GetTickCount64();
    const std::uintptr_t si = g_st.shotInterp;
    if (si <= 0x10000 || g_lastDirMs == 0 || (now - g_lastDirMs) >= 120 ||
        !Finite3(g_lastDir))
        return;
    Vector3 d = g_lastDir;
    Memory::ScopedScatter w(TargetProcess);
    if (!w.handle) return;
    TargetProcess.AddScatterWriteRequest(w,
        si + rr::ShotInterpolationModel::LookDirection, &d, sizeof(d));
    TargetProcess.ExecuteWriteScatter(w);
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
