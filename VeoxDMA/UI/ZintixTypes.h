#pragma once

// Standalone copies of the few types the Zintix menu binds to.  The menu was
// written against the crown engine; rather than rewriting its ~125 bindings,
// the structs it writes into are reproduced here and ZintixBridge mirrors them
// onto ConfigInstance once per frame.  Keeping the menu untouched means it can
// still be diffed against the original.

#include <string>

#include "imgui.h"

namespace crown {

enum class WorldCategory : int {
    Cash = 0, Gold, Jewelry, LootBag, Safe, Atm, Register, Weapon, Ammo, Medkit,
    Armor, Key, Tool, Vehicle, PoliceCar, Delivery, Door, Camera, Alarm, Other, Count
};

enum class MouseBackend : int {
    None = 0,
    Makcu = 1,     // MAKCU USB HID interceptor, serial "km.move(x,y)"
    KmBoxNet = 2,  // KMBox Net, UDP packet protocol
    Auto = 3       // try the serial device, then KMBox Net
};

struct MouseConfig {
    MouseBackend backend = MouseBackend::None;

    // Rohe Auswahl aus dem Menue.  MouseBackend kennt nur drei Treiber, Veox
    // aber acht; ohne dieses Feld landen KMBox B+ und Makcu beim selben.
    int deviceChoice = 0;

    std::string makcuPort;
    int makcuBaud = 115200;

    std::string kmboxAddress = "192.168.2.188";
    int kmboxPort = 6400;
    std::string kmboxUuid = "A1B2C3D4";
};

struct AimSettings {
    bool enabled = false;

    // Veox' AimType: 0 = Memory Aim (schreibt die Kamerawinkel per DMA und
    // faellt ohne Schreibzugriff auf den Mauszeiger DIESES PCs zurueck, was
    // auf einem Zwei-PC-Aufbau nichts bewirkt), 1 = Hardware Aim ueber
    // KMBox/Makcu.  Vorgabe 1, denn ohne schreibfaehige Karte ist das die
    // einzige Variante, die beim Spiel ankommt.
    int aimMode = 1;

    // Silent Aim: schreibt die Schussrichtung statt der Kamera.
    bool silent = false;
    bool silentBacktrack = false;
    int  silentBacktrackMs = 0;
    int  silentMissChance = 0;
    bool targetHighlight = false;  // aktuelles Ziel markieren
    bool crosshair = false;        // eigenes Fadenkreuz in der Mitte
    bool hardLock = false;         // Ziel halten, auch ausserhalb des FOV

    int key = 0x05;  // VK_XBUTTON1 (mouse 4)
    bool toggle = false;

    float fovDegrees = 25.0f;
    float strength = 1.0f;
    float smooth = 1.0f;
    int maxDistance = 400;
    int priority = 0;  // 0 crosshair, 1 distance, 2 lowest HP
    int bone = 0;      // 0 head, 1 neck, 2 chest, 3 pelvis

    bool targetHead = true;
    bool visibleOnly = false;
    bool ignoreTeam = false;
    float gameAspect = 0.0f;

    int speed = 65;       // 0..100
    int smoothness = 35;  // 1..100
    int smoothMode = 0;   // 0 advanced, 1 basic, 2 aim path

    bool aimRobber = true;
    bool aimCivil = false;
    bool aimPolice = false;
    bool aimUnknown = false;
};

// The menu only ever takes this by const reference and never reads a member,
// so an empty stand-in keeps its signature intact.
// Das Menue liest aus dem Snapshot nur diese zwei Felder; die Bridge fuellt
// sie aus den Argumenten, die Veox an Draw() uebergibt.
struct Snapshot {
    bool attached = false;
    std::string status;
    // Keyboard::IsReady(): wurde gafAsyncKeyState auf dem Spiel-PC gefunden?
    // Auf einem Zwei-PC-Aufbau ist das die einzige Quelle fuer die Aim-Taste,
    // denn GetAsyncKeyState laeuft auf dem Cheat-PC und sieht nichts.
    bool dmaKeyboard = false;
    // -1 noch nicht geprueft, 0 nein, 1 ja
    int writeCapable = -1;
    bool silentRangeOk = false;
    int  silentRangeMin = 0;
    int  silentRangeMax = 0;
};

struct EspSettings {
    // Veox zeichnet beides standardmaessig, und bisher gab es dafuer keinen
    // Schalter: StatusRing ist ein pulsierender gruener Kreis um die Brust
    // (Vorgabefarbe 0,255,128), HeadCircle ein Kreis um den Kopf.
    // Containerinhalte sofort anzeigen -- rein lesend, anders als Instant Loot.
    bool instantReveal = false;
    bool statusRing = false;
    bool headCircle = true;
    bool lowSpec = false;
    bool healthBoxColor = false;  // Boxfarbe nach HP
    bool enemyCounter = false;    // Zaehler sichtbarer Gegner
    bool offscreenArrows = false; // Pfeile zu Gegnern ausserhalb des Bildes
    bool visRing = false;         // Bodenkreis unter dem Gegner
    ImVec4 visRingColor = ImVec4(0.0f, 1.0f, 0.5f, 1.0f);
    bool textGlow = true;         // weicher Schein hinter Text
    bool skeletonGlow = true;     // weicher Schein hinter Skelett
    bool cleanColors = true;      // ruhiges Farbschema (Name weiss, Distanz gedaempft)
    // Feinabstimmung
    float textOutline = 1.0f;
    int   textOutlineAlpha = 160;
    float glowStrength = 0.5f;
    int   boxOutlineAlpha = 90;
    float headDot = 3.5f;
    bool  weaponLabel = true;
    bool  weaponIcon = true;
    bool  showFiring = true;
    bool  showReloading = true;
    bool  showArmor = true;
    bool  showStamina = true;
    float hiddenAlpha = 0.35f;
    int   snapOrigin = 0;
    float offscreenRadius = 350.0f;
    ImVec4 weaponColor = ImVec4(1.0f, 0.78f, 0.2f, 1.0f);
    ImVec4 offscreenColor = ImVec4(1.0f, 0.27f, 0.27f, 1.0f);
    ImVec4 firingColor = ImVec4(1.0f, 0.31f, 0.31f, 1.0f);
    ImVec4 reloadColor = ImVec4(1.0f, 0.78f, 0.2f, 1.0f);
    ImVec4 armorColor = ImVec4(0.39f, 0.71f, 1.0f, 1.0f);
    ImVec4 staminaColor = ImVec4(0.24f, 0.86f, 0.39f, 1.0f);
    bool enabled = true;

    // Players
    bool boxes = true;
    int boxStyle = 0;  // 0 = 2D, 1 = corner, 2 = 3D
    int skelStyle = 1;
    int detailDist = 120;
    bool names = true;
    bool distance = true;
    bool health = true;
    bool snaplines = false;
    bool skeleton = false;
    float lineThickness = 1.5f;
    float skeletonThickness = 1.5f;
    int roleFontSize = 15;
    bool fovCircle = false;

    // Roles
    bool roleLabel = true;
    bool hideTeam = false;   // Party- und Clanmitglieder nicht zeichnen
    bool roleColors = true;
    bool highlightSameRole = true;
    bool roleRobber = true;
    bool roleCivil = true;
    bool rolePolice = true;
    bool rolePrisoner = true;
    bool roleUnknown = true;
    bool roleWanted = false;

    // Style
    ImVec4 boxColor = ImVec4(0.36f, 0.55f, 1.00f, 1.00f);
    ImVec4 roleColorRobber = ImVec4(1.00f, 0.37f, 0.37f, 1.00f);
    ImVec4 roleColorCivil = ImVec4(0.92f, 0.92f, 0.95f, 1.00f);
    ImVec4 roleColorPolice = ImVec4(0.35f, 0.67f, 1.00f, 1.00f);
    ImVec4 roleColorPrisoner = ImVec4(0.75f, 0.50f, 1.00f, 1.00f);
    ImVec4 roleColorUnknown = ImVec4(1.00f, 0.75f, 0.30f, 1.00f);
    ImVec4 roleColorWanted = ImVec4(0.961f, 0.620f, 0.043f, 1.00f);
    ImVec4 colorVisible = ImVec4(0.36f, 0.55f, 1.00f, 1.00f);
    ImVec4 colorHidden = ImVec4(1.00f, 0.37f, 0.37f, 1.00f);
    ImVec4 colorTeam = ImVec4(0.29f, 0.87f, 0.50f, 1.00f);
    ImVec4 colorName = ImVec4(1.00f, 1.00f, 1.00f, 1.00f);
    ImVec4 colorDistance = ImVec4(0.604f, 0.671f, 0.761f, 1.00f);
    ImVec4 colorHealth = ImVec4(0.29f, 0.87f, 0.50f, 1.00f);
    ImVec4 colorSnapline = ImVec4(0.36f, 0.55f, 1.00f, 1.00f);
    ImVec4 skeletonColor = ImVec4(0.918f, 0.953f, 1.00f, 1.00f);

    // Radar
    bool radar = false;
    int radarSize = 220;
    float radarZoom = 1.5f;
    float radarOpacity = 0.85f;
    bool  radarShowMap = true;       // Kartenbild als Hintergrund
    bool  radarRotate = true;        // Karte dreht sich mit der Blickrichtung (Minimap)
    bool  radarNames = true;
    bool  radarDistances = true;
    bool  radarVehicles = true;
    bool  radarOverlay = true;       // Punkte direkt auf die Spiel-Minimap legen
    int   radarX = 20, radarY = 20;
    bool  radarGuide = false;
    bool  radarAutoMap = true;       // Karte nach Spielort waehlen

    // World ESP
    bool worldEsp = false;
    int worldMaxDistance = 250;
    bool worldNames = true;

    // Fast Loot: Veox setzt den Fortschrittsbalken per DMA-Schreibzugriff auf
    // fertig und nullt die Verzoegerungen.  Unabhaengig vom World-ESP.
    // Glaettung der Skelett- und Boxpose im Reader.  alpha ist das Gewicht des
    // neuen Samples: 1 = ungeglaettet, kleiner = fluessiger, aber traeger.
    bool poseSmoothing = true;
    float poseSmoothAlpha = 0.4f;

    bool instantLoot = false;
    bool instantUnlock = false;
    bool worldDistance = true;
    int worldTextSize = 12;
    unsigned worldMask = 0;
    ImVec4 worldColors[static_cast<int>(WorldCategory::Count)] = {};

    // Projection / range
    bool useGameFov = true;
    float fovOverride = 75.0f;
    float maxDistance = 600.0f;
    float boxWidthScale = 0.55f;
    int maxPlayers = 128;

    // Interface
    int menuKey = 0x2D;  // VK_INSERT
    int panicKey = 0;    // 0 = aus; schaltet alle Funktionen um
    bool showStatus = true;
    bool showFps = false;
    int overlayMonitor = 0;
    // Battle Mode: unterdrueckt World-ESP, Radar und Geld-HUD, zeigt also nur
    // Spieler.  Veox' Vorgabe schaltet ihn mit der RECHTEN MAUSTASTE um
    // (BattleModeKey = 0 ist Index 0 in Aim::kKeys = VK_RBUTTON), was beim
    // Zielen dauernd passiert.
    bool battleMode = true;

    int overlayMode = 0;
    // Index in die Auflösungsliste des Menues; gebraucht fuer die Groesse des
    // Backdrop-Fensters im Modus "Fenster".
    int gameResIndex = 1;
    int pollRate = 240;
    int reconnectSeconds = 5;
    float gameAspect = 0.0f;
    bool requestDmaReconnect = false;
    bool autoReconnect = true;

    std::string requestDevice;
    bool streamproof = false;
    int fpsLimit = 0;  // 0 = uncapped
    bool vsync = false;

    // Debug
    bool debugEntities = false;
    bool debugOffsets = false;

    AimSettings aim;
    MouseConfig mouse;
    bool mouseReconnect = true;
    std::string mouseStatus = "off";
    bool mouseOk = false;
    bool aimActive = false;
    bool aimKeyDown = false;
    int aimTargetId = 0;

    bool requestUnload = false;
};

}  // namespace crown
