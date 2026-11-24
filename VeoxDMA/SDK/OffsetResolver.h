#pragma once

// Loest die kritischen Feldoffsets zur Laufzeit ueber die IL2CPP-Metadaten auf,
// statt sich auf die aus einem Dump abgeschriebenen Konstanten zu verlassen.
//
// Hintergrund: saemtliche Offsets in RobRunSDK.h stammen aus einem
// Il2CppDumper-Lauf.  Sobald das Spiel aktualisiert wird, kann jeder davon
// verschoben sein -- im Log stand "SizeOfImage 0x9050000, Header 0x904f000",
// das laufende Spiel war also bereits ein anderer Build als der Dump.  Bis
// hierher half nur ein neuer Dump nach jedem Patch.  Die Klassen- und
// Feldnamen bleiben ueber Updates dagegen stabil, und Il2Cpp::FindField kann
// den Offset daraus lesen.
//
// Resolve() wird einmal nach Il2Cpp::Init() gerufen, bevor die Worker starten.
// Jeder Wert, der sich nicht aufloesen laesst, behaelt seine Konstante -- die
// Aufloesung kann also nur verbessern, nie verschlechtern.
namespace OffsetResolver {

// Laeuft die Tabelle durch und ueberschreibt die Offsets in RobRunSDK.h.
// Schreibt eine Zusammenfassung ins Log und meldet, wie viele Werte von der
// Konstante abwichen.
int Resolve();

}
