#pragma once

#include <cstdint>
#include "RobRunReader.h"
#include "AimConfig.h"

// Silent Aim fuer Rob Run.
//
// Der Server prueft einen Treffer nicht gegen die Kamera, sondern gegen die
// Richtung aus ShotInterpolationModel und gegen Hitboxen, die er auf einen
// vom Client genannten Zeitpunkt zurueckspult.  Beides laesst sich schreiben,
// ohne die Kamera anzufassen -- darauf beruht dieses Modul.
//
// Bewusst nur zwei Dinge:
//   1. die Schussrichtung (LastLookDirection -> ShotInterpolation)
//   2. die Zeitversaetze fuer den Schuss (Backtrack)
// Der Blick des Spielers bleibt unberuehrt.
namespace SilentAim {

struct Status {
    std::uintptr_t inputModel = 0;
    std::uintptr_t lastLook = 0;
    std::uintptr_t shotInterp = 0;

    // Was das Spiel selbst in die Zeitversaetze schreibt.  Erst messen,
    // dann hineinschreiben: ausserhalb dieses Bereichs klemmt der Server
    // oder verwirft die Eingabe.
    int liveLookOffset = 0;
    int livePlayerOffset = 0;
    int liveSimOffset = 0;
    int minSimOffset = 0;
    int maxSimOffset = 0;
    bool haveRange = false;

    // Letzter bekannter IsShot-Wert (wird in Observe() gelesen, in Apply()
    // als zusaetzlicher Trigger fuer den shotInterp-Write genutzt).
    bool isShot = false;

    bool wrote = false;
    const char* state = "-";
};

// Loest die Zeiger auf und liest die Zeitversaetze mit.  Laeuft auch bei
// abgeschaltetem Silent Aim, damit das Log den echten Wertebereich zeigt.
void Observe(const RobRunReader::Snapshot* snap);

// Schreibt Richtung und Backtrack.  direction muss normiert sein.
// Rueckgabe: true, wenn geschrieben wurde.
bool Apply(const RobRunReader::Snapshot* snap, const Vector3& direction,
    float yaw, float pitch, const AimConfig& cfg);

// Liest den echten Fire-Status des lokalen Charakters ueber DMA
// (IsFiring/HasShot).  2-PC-tauglich: unabhaengig davon, auf welchem PC die
// Maustaste gedrueckt wird.  Ergebnis ist intern ~5 ms gecacht, damit Gate
// und Apply es im selben Tick ohne Doppel-Read teilen koennen.
bool IsGameFiring(const RobRunReader::Snapshot* snap);

// Schreibt die zuletzt in Apply berechnete Zielrichtung in
// shotInterp.LookDirection.  Gedacht fuer hochfrequenten Aufruf (jede
// Aim-Worker-Iteration, ~2 ms), um das Kamera-Kopiersystem oefter zu
// ueberbieten -> hoehere Trefferquote.  Billig: ein Scatter-Write, nur wenn
// Silent Aim aktiv ist und eine frische Zielrichtung anliegt.
void WritePreplaced(const RobRunReader::Snapshot* snap);

// Reine Lese-Diagnose: waehrend das Spiel schiesst, werden alle Felder geloggt,
// aus denen die Schussrichtung stammen koennte (ShotInterpolation,
// LastLookDirection, LookDirectionModel, PlayerRotationInput, Kamera) samt
// Winkel zur von uns gewollten Richtung.  Schreibt nichts.  Zeigt, welches
// Feld beim Schuss wirklich die Richtung bestimmt und ob unser Write dort
// noch steht.
void DiagShot(const RobRunReader::Snapshot* snap);

// Nimmt den Backtrack zurueck, sobald nicht mehr gezielt wird.
void Release(const RobRunReader::Snapshot* snap, const AimConfig& cfg);

const Status& State();

}
