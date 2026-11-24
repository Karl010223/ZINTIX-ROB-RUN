#pragma once
#include <cstdint>

// FreeCam ueber Cinemachine.
//
// BattleCameraModel ist nur ein Spiegel: der BattleCameraModelUpdater liest den
// Unity-Transform der Kamera und schreibt ins Modell, nicht umgekehrt.  Dort
// hineinzuschreiben bewirkt nichts.  Gefahren wird die Kamera von Cinemachine,
// und dessen Cinemachine3rdPersonFollow wendet seine Felder jeden Frame selbst
// an -- das ist der zuverlaessige Hebel, kein Wettrennen gegen das Spiel.
//
// Vier Felder tragen die Funktion:
//   ShoulderOffset  verschiebt die Kamera frei gegenueber dem Spieler
//   CameraDistance  zieht sie nach hinten
//   CollisionFilter auf 0 laesst sie durch Waende gehen
//   CameraRadius    auf 0 verhindert, dass sie aus Geometrie gedrueckt wird
//
// Beim Abschalten werden die Originalwerte zurueckgeschrieben, damit ein
// vergessener Schalter die Kamera nicht dauerhaft verstellt.
namespace FreeCam {

// Einmal pro Durchlauf aus dem Aim-Worker.  Macht nichts, solange der Schalter
// aus ist und nie etwas geschrieben wurde.
void Tick(std::uintptr_t battleEntitiesUpdater);

// Vergisst den gefundenen Zeiger, etwa bei einem Sitzungswechsel.
void Reset();

}
