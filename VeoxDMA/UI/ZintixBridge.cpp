// Bridges the Zintix menu onto the Veox backend.
//
// The menu writes into a crown::EspSettings instance exactly as it did in the
// original project.  Once per frame this file mirrors that struct onto
// ConfigInstance, which is what the ESP, the aimbot, the radar and the world
// ESP actually read.  All of the mapping lives here, so the menu file stays a
// verbatim copy and the two field sets can be compared in one place.
//
// The flow is deliberately one-way.  The menu keeps its widget state in its own
// file-static variables and rewrites EspSettings from them on every Render(),
// so anything written back into EspSettings from here would be discarded on the
// next frame.  That makes the menu the single source of truth for every setting
// it owns; it persists them itself under zintix_configs\.  Veox settings the
// menu has no control over are left untouched and keep their config values --
// among them NativeEspCamera and PoseSmoothing, which is what keeps the
// projection stable while turning.

#include "ZintixMenu.h"
// Backdrop.h zieht ein nacktes <Windows.h> herein; zusammen mit winsock2 aus
// anderen Headern gibt das C2011 auf sockaddr, weil diese Datei ohne den
// vorkompilierten Header baut.  Die gebrauchten Funktionen nehmen keine
// Windows-Typen, also hier deklarieren statt den Header einzubinden.
namespace Backdrop {
void Show();
void Hide();
void SetResolution(int width, int height);
void SetFullscreen(bool fullscreen);
void SetMonitor(int index);
}

#include "../Config/ConfigInstance.h"
#include "../Misc/Colour.h"
#include "../Overlay/Overlay.h"
#include "../Aim/AimController.h"
#include "../Input/DeviceSession.h"
#include "VeoxMenu.h"

#include <cstdlib>
#include <iterator>
#include <string>

// Defined in Main.cpp with external linkage but not exposed by any header.
// Declared at file scope on purpose: inside the anonymous namespace below this
// would declare a different, internal-linkage function and fail to link.
// Lokal deklariert statt per #include "InputManager.h": das zieht ein nacktes
// <Windows.h> in diese TU und bricht mit C2011 sockaddr (wie bei Backdrop.h).
namespace Keyboard { bool IsReady(); }
// Dito: RobRunReader.h zieht die halbe SDK-Kette mit.
#include "Aim/SilentAim.h"
// In Main.cpp definiert (DebugLog.h baut hier ohne vorkompilierten Header nicht).
void ZxLogLine(const char* line);
namespace RobRunReader { int WriteCapableState(); }

void RequestReattach();

namespace {

crown::EspSettings g_settings;
crown::Snapshot g_snapshot;
bool g_initialised = false;

inline D2D1::ColorF ToD2D(const ImVec4& c) {
    return Colour(static_cast<UINT8>(c.x * 255.0f + 0.5f),
                  static_cast<UINT8>(c.y * 255.0f + 0.5f),
                  static_cast<UINT8>(c.z * 255.0f + 0.5f),
                  static_cast<UINT8>(c.w * 255.0f + 0.5f));
}

// Both MenuKey and AimKey are indices into fixed tables on the Veox side, not
// virtual-key codes -- Overlay::kMenuKeyVk and Aim::kKeys.  The Zintix menu
// stores VK codes, so writing those straight through would pick the wrong key
// (or, out of range, silently fall back to Insert).  These translate; an
// unknown code leaves the Veox setting untouched.

int MenuKeyIndexFromVk(int vk) {
    switch (vk) {
        case VK_INSERT: return 0;
        case VK_HOME:   return 1;
        case VK_DELETE: return 2;
        case VK_END:    return 3;
        case VK_F11:    return 4;
        case VK_F12:    return 5;
        case VK_RSHIFT: return 6;
        default:        return -1;
    }
}

int AimKeyIndexFromVk(int vk) {
    // -1 ist die Menue-Option "Immer": der letzte Eintrag in Aim::kKeys ist 0,
    // und Held() gibt dafuer ohne jede Tastenabfrage true zurueck.
    if (vk == -1) return Aim::KeyCount() - 1;
    switch (vk) {
        case VK_RBUTTON:  return 0;
        case VK_LBUTTON:  return 1;
        case VK_LMENU:    return 2;
        case VK_SHIFT:    return 3;  // the menu offers one generic Shift
        case VK_LSHIFT:   return 3;
        case VK_XBUTTON1: return 4;  // Mouse 4
        case VK_XBUTTON2: return 5;  // Mouse 5
        case VK_MBUTTON:  return 6;
        case VK_LCONTROL: return 7;
        case VK_CAPITAL:  return 8;
        case VK_SPACE:    return 9;
        case VK_TAB:      return 10;
        case 'C':         return 11;
        case 'V':         return 12;
        case 'E':         return 13;
        case 'F':         return 14;
        case 'Q':         return 15;
        case 'X':         return 16;
        case 'Z':         return 17;
        case 0x100C:      return 18;  // Controller LB
        case 0x100D:      return 19;  // Controller RB
        case 0x1009:      return 20;  // Controller L3
        case 0x100A:      return 21;  // Controller R3
        default:          return -1;
    }
}

// Menu -> Veox, every frame.
void PushToVeox(const crown::EspSettings& s) {
    auto& p = ConfigInstance.Player;
    auto& a = ConfigInstance.Aim;
    auto& r = ConfigInstance.Radar;
    auto& w = ConfigInstance.World;
    auto& o = ConfigInstance.Overlay;

    // Panic-Taste: ein Druck schaltet ALLE Funktionen (ESP, Aim, Radar,
    // World) um.  Flankenerkennung, damit ein Tastendruck genau einmal
    // umschaltet.  s_panicOff bleibt ueber Frames erhalten.
    static bool s_panicOff = false;
    static bool s_panicPrev = false;
    if (s.panicKey != 0) {
        const bool downNow = (GetAsyncKeyState(s.panicKey) & 0x8000) != 0;
        if (downNow && !s_panicPrev) s_panicOff = !s_panicOff;
        s_panicPrev = downNow;
    } else {
        s_panicPrev = false;
    }

    // There is no single ESP master switch on the Veox side, so the menu's
    // `enabled` is folded into each drawing toggle.  Panic erzwingt alles aus.
    const bool on = s.enabled && !s_panicOff;

    p.BoxEsp = on && s.boxes;
    p.Health = on && s.health;
    p.HealthBoxColor = on && s.healthBoxColor;
    p.EnemyCounter = on && s.enemyCounter;
    p.OffscreenArrows = on && s.offscreenArrows;
    p.VisRing = on && s.visRing;
    p.VisRingColour = ToD2D(s.visRingColor);
    p.TextGlow = on && s.textGlow;
    p.SkeletonGlow = on && s.skeletonGlow;
    p.CleanColors = on && s.cleanColors;
    p.TextOutline = s.textOutline;
    p.TextOutlineAlpha = s.textOutlineAlpha;
    p.GlowStrength = s.glowStrength;
    p.BoxOutlineAlpha = s.boxOutlineAlpha;
    p.HeadDotRadius = s.headDot;
    p.WeaponEsp = on && s.weaponLabel;
    p.WeaponSprite = s.weaponIcon;
    p.ShowFiring = s.showFiring;
    p.ShowReloading = s.showReloading;
    p.ShowArmor = s.showArmor;
    p.ShowStamina = s.showStamina;
    p.HiddenAlpha = s.hiddenAlpha;
    p.SnaplineOrigin = s.snapOrigin;
    p.OffscreenRadius = s.offscreenRadius;
    p.WeaponColour = ToD2D(s.weaponColor);
    p.OffscreenColour = ToD2D(s.offscreenColor);
    p.FiringColour = ToD2D(s.firingColor);
    p.ReloadColour = ToD2D(s.reloadColor);
    p.ArmorColour = ToD2D(s.armorColor);
    p.StaminaColour = ToD2D(s.staminaColor);
    p.Distance = on && s.distance;
    p.Snaplines = on && s.snaplines;
    p.Skeleton = on && s.skeleton;
    p.ShowRole = on && s.roleLabel;
    p.HideTeammates = s.hideTeam;
    p.ExpRoleColors = s.roleColors;
    p.SkeletonThickness = s.skeletonThickness;
    p.FontSize = s.roleFontSize;
    p.MaxDistance = static_cast<int>(s.maxDistance);

    // Fields added to PlayerConfig for controls the Veox menu did not have.
    p.Names = on && s.names;
    p.BoxThickness = s.lineThickness;
    // The menu offers 2D / corner / 3D; Veox draws no 3D box, so that choice
    // falls back to corner brackets rather than drawing nothing.
    p.BoxStyle = (s.boxStyle == 0) ? 0 : 1;   // Menue bietet nur noch diese beiden
    p.SkeletonStyle = (s.skelStyle == 0) ? 0 : 1;
    p.DetailDistance = s.detailDist;
    p.SkeletonUseColour = true;
    p.SkeletonColour = ToD2D(s.skeletonColor);
    // Hing bisher am JSON-Wert fest, weil das Menue es nicht gesetzt hat.  Der
    // Reader regelt alpha selbst nach: schnelle Ziele werden kaum geglaettet,
    // stehende stark, ein Sprung ueber 0.25 Einheiten setzt hart nach.
    p.PoseSmoothing = s.poseSmoothing;
    p.PoseSmoothAlpha = s.poseSmoothAlpha;

    p.TeamColour = ToD2D(s.colorTeam);

    // Vom Nutzer abbestellt: Money-HUD und die "schaut dich an"-Anzeigen.
    // Als Schalter statt per Loeschung, damit sie sich zurueckholen lassen.
    // Beide standen auf Veox' Vorgabe true, ohne dass das Menue sie je
    // geschrieben haette -- der gruene Brustkreis liess sich darum nicht
    // abschalten.
    p.StatusRing = s.statusRing;
    p.HeadCircle = s.headCircle;
    p.LowSpec = s.lowSpec;

    p.ExpMoneyHud = false;
    p.LookingAtYou = false;
    p.LookingAlert = false;
    // Das Menue beschriftet diesen Schalter als Statuszeichen; er steuert
    // [KD] [KO] [SUR] [HC] [V] [C] [S] und das kritische [!].
    p.ShowState = s.roleWanted;
    // Per-role ESP filter.  "Wanted" has no Veox role of its own, so the
    // fourth Veox role (Hubber) is left visible instead of being driven by an
    // unrelated toggle.
    p.ShowCriminals = s.roleRobber;
    p.ShowPolice = s.rolePolice;
    p.ShowCivilians = s.roleCivil;

    p.BoxColour = ToD2D(s.boxColor);
    p.SnaplineColour = ToD2D(s.colorSnapline);
    p.NameColour = ToD2D(s.colorName);
    p.DistanceColour = ToD2D(s.colorDistance);
    p.HealthTextColour = ToD2D(s.colorHealth);
    p.VisibleColour = ToD2D(s.colorVisible);
    p.HiddenColour = ToD2D(s.colorHidden);
    p.CriminalColour = ToD2D(s.roleColorRobber);
    p.PoliceColour = ToD2D(s.roleColorPolice);
    p.CivilianColour = ToD2D(s.roleColorCivil);
    p.HubberColour = ToD2D(s.roleColorUnknown);
    p.StateColour = ToD2D(s.roleColorWanted);

    a.Enabled = s.aim.enabled && !s_panicOff;
    a.Fov = static_cast<int>(s.aim.fovDegrees);
    if (const int aimKeyIdx = AimKeyIndexFromVk(s.aim.key); aimKeyIdx >= 0) {
        a.AimKey = aimKeyIdx;
    }
    a.Smoothness = s.aim.smoothness;
    // "Aim Speed" hatte bisher kein Ziel.  HardwareGain skaliert den
    // Pixelfehler vor dem Senden ans Geraet; die Kurve ist so gelegt, dass der
    // Menue-Standard 65 genau 1.0 ergibt, also Veox' eigenem Standard entspricht.
    {
        const float sp = static_cast<float>(s.aim.speed < 0 ? 0 : (s.aim.speed > 100 ? 100 : s.aim.speed));
        // Obergrenze war 3.0 und damit unbrauchbar: HardwareGain ist
        // countsPerPixel, also wie viele Geraete-Counts ein Pixel Zielfehler
        // ausloest.  Bei 3.0 schiesst die Regelschleife ueber, sieht im
        // naechsten Bild den Fehler umgekehrt und schiesst zurueck -- die
        // Kamera zittert.  65 ergibt weiter 1.0 (Veox' Standard), das Maximum
        // ist 2.0 (bei Aim-Staerke 100) -- zusammen mit der kuerzeren Antwortzeit
        // ein deutlich festerer Lock; bei Zittern die Staerke senken.
        a.HardwareGain = (sp <= 65.0f) ? (0.25f + (sp / 65.0f) * 0.75f)
                                       : (1.0f + ((sp - 65.0f) / 35.0f) * 1.0f);
    }
    a.HardLock = s.aim.hardLock;
    a.TargetBone = s.aim.bone;
    a.TargetPriority = s.aim.priority;
    a.MaxDistance = s.aim.maxDistance;
    a.VisibleBonesOnly = s.aim.visibleOnly;
    a.ExpIgnoreTeammates = s.aim.ignoreTeam;
    a.ShowFov = s.fovCircle;
    a.TargetHighlight = s.aim.targetHighlight;
    a.Crosshair = s.aim.crosshair;

    a.ExpIgnorePolice = !s.aim.aimPolice;
    a.ExpIgnoreCivilian = !s.aim.aimCivil;
    a.ExpIgnoreCriminal = !s.aim.aimRobber;
    // Rolle "Hubber" -- das Menue nennt sie "Unbekannt".
    // Stand seit jeher auf Veox' Vorgabe 0 (Memory Aim), weil das Menue kein
    // Control dafuer hatte und die Bruecke es nie schrieb.  Mit AimType 0 und
    // MemoryWrite=false faellt AimController direkt in den Cursor-Pfad --
    // "moving (cursor)" im Wasserzeichen, waehrend nur der Mauszeiger DIESES
    // PCs bewegt wird.  Auf einem Zwei-PC-Aufbau kommt davon nichts an.
    // Memory Aim schreibt in den Zielprozess.  Kann die Karte das nicht, waere
    // der Aimbot stumm tot: AimController findet ein Ziel, der Schreibvorgang
    // verpufft, und mit CursorFallback=false bewegt sich gar nichts.  Darum hier
    // einmalig auf Hardware zurueckfallen, sobald der Schreibtest negativ ist.
    // Das greift auch, wenn eine alte config.cfg AimType=0 eingefroren hat.
    // Kein Log-Aufruf hier: DebugLog::Log ist inline im Header, und der Header
    // zieht ein nacktes <windows.h> herein (C2011 auf sockaddr in dieser
    // Datei).  Der Settings-Dump in Main.cpp liest ConfigInstance.Aim.AimType
    // und zeigt damit ohnehin den korrigierten Wert.
    int aimMode = s.aim.aimMode;
    if (aimMode == 0 && RobRunReader::WriteCapableState() == 0)
        aimMode = 1;
    a.AimType = aimMode;
    a.SilentAim = s.aim.silent;
    a.SilentBacktrack = s.aim.silentBacktrack;
    a.SilentBacktrackMs = s.aim.silentBacktrackMs;
    a.SilentMissChance = s.aim.silentMissChance;
    a.MemoryWrite = (aimMode == 0);
    // Der Cursor-Rueckfall kann auf diesem Aufbau nie helfen; ohne ihn meldet
    // der Debug-Text ehrlich "memory write unavailable" statt eine Bewegung
    // vorzutaeuschen.
    a.CursorFallback = false;

    a.ExpIgnoreHubber = !s.aim.aimUnknown;

    // Written only on an actual change: this runs every frame, and the device
    // strings are picked up by the connection code on another code path.
    // Assigning them unconditionally would mean four heap allocations per
    // frame and a needlessly wide window for a concurrent read.
    if (a.ComPort != s.mouse.makcuPort) a.ComPort = s.mouse.makcuPort;
    // Ohne ManualPort verwirft OpenSerial() den eingetippten Port (selected.clear())
    // und sucht selbst nach CH340/CP210 -- das Feld im Menue waere wirkungslos.
    // Leer gelassen bleibt die Automatik aktiv.
    if (const bool manual = !s.mouse.makcuPort.empty(); a.ManualPort != manual) {
        a.ManualPort = manual;
    }
    if (a.IpAddr != s.mouse.kmboxAddress) a.IpAddr = s.mouse.kmboxAddress;
    if (a.MacId != s.mouse.kmboxUuid) a.MacId = s.mouse.kmboxUuid;
    // The menu stores a raw baud rate, Veox an index into its own table
    // { 115200, 921600, 1500000, 2000000, 3000000, 4000000 }.
    a.BaudIndex = (s.mouse.makcuBaud >= 4000000) ? 5 : 0;
    if (const std::string netPort = std::to_string(s.mouse.kmboxPort);
        a.NetPort != netPort) {
        a.NetPort = netPort;
    }
    // Veox device table: 0 Off, 1 Kmbox USB, 2 Kmbox Net, 3 Makcu,
    // 4 Makcu Controller, 5 Ferrum, 6 Makcu Medius, 7 Kmbox NB Pro,
    // 8 Makcu mit Controller-Firmware (Menue-Wahl 5).
    // Gemappt wird die rohe Menuewahl, nicht der Backend-Enum: der kennt nur
    // drei Treiber, weshalb "KMBox B+" sonst beim Makcu-Protokoll landete
    // statt beim eigenen Kmbox-USB-Treiber.
    switch (s.mouse.deviceChoice) {
        case 1:  a.DeviceIndex = 1; break;   // KMBox B+  -> Kmbox USB
        case 2:  a.DeviceIndex = 2; break;   // KMBox Net -> Kmbox Net
        case 3:  a.DeviceIndex = 3; break;   // Makcu     -> Makcu
        case 5:  a.DeviceIndex = 8; break;   // Makcu Controller-FW
        case 0:  a.DeviceIndex = 3; break;   // Auto      -> serieller Makcu
        default: a.DeviceIndex = 0; break;   // None
    }

    r.Enabled = s.radar && !s_panicOff;
    r.Size = static_cast<float>(s.radarSize);
    r.Zoom = s.radarZoom;
    r.Opacity = s.radarOpacity;
    r.ShowMap = s.radarShowMap;
    r.RotateWithCamera = s.radarRotate;
    r.ShowPlayerNames = s.radarNames;
    r.ShowPlayerDistances = s.radarDistances;
    r.ShowVehicles = s.radarVehicles;
    r.AutoMapSelect = s.radarAutoMap;
    r.OverlayMode = s.radarOverlay;
    r.OverlayX = s.radarX;
    r.OverlayY = s.radarY;
    r.OverlayGuide = s.radarGuide;

    w.Enabled = s.worldEsp && !s_panicOff;
    w.MaxDistance = s.worldMaxDistance;
    w.ShowDistance = s.worldDistance;
    w.FontSize = s.worldTextSize;

    // Fast Loot haengt nicht am World-ESP: Veox' Aim-Worker ruft TickInstantLoot
    // und TickInstantUnlock alle 50 ms auf, unabhaengig vom Aimbot.
    w.InstantReveal = s.instantReveal;
    w.InstantLoot = s.instantLoot;
    w.InstantUnlock = s.instantUnlock;

    // The menu keeps one bit per crown::WorldCategory; Veox groups the same
    // pickups into coarser switches.  Only applied while the world ESP is on,
    // so an untouched mask cannot silently clear Veox's own defaults.
    if (s.worldEsp) {
        const auto has = [&](crown::WorldCategory c) {
            return (s.worldMask & (1u << static_cast<int>(c))) != 0u;
        };
        using WC = crown::WorldCategory;
        w.Valuables = has(WC::Cash) || has(WC::Gold) || has(WC::Jewelry);
        w.DroppedBags = has(WC::LootBag);
        w.Containers = has(WC::Safe) || has(WC::Register) || has(WC::Atm);
        w.Vehicles = has(WC::Vehicle) || has(WC::PoliceCar);
        w.FirstAidCabinets = has(WC::Medkit);
        w.SecurityAlarms = has(WC::Alarm);
        // WC::Other is set unconditionally by the menu as a catch-all, so it is
        // deliberately left out here -- including it would pin w.Loot to true
        // and make the weapon/ammo/armour/key/tool toggles do nothing.
        w.Loot = has(WC::Weapon) || has(WC::Ammo) || has(WC::Armor) ||
                 has(WC::Key) || has(WC::Tool);
    }

    o.FPSEnabled = s.showFps;
    o.StatusPanel = s.showStatus;
    // Der Aim-Debugtext ("Aim: on / Entities / Delta ...") oben links ist eine
    // Entwickleranzeige.  Das Zintix-Menue hat dafuer keinen Schalter, eine
    // alte config.cfg hielt ihn aber auf true -- das war das Wasserzeichen, das
    // sich nicht abschalten liess.
    a.ShowDebug = false;
    o.MonitorIndex = s.overlayMonitor;
    // Nicht nur das Config-Feld setzen: Overlay.cpp haelt die Bildratengrenze
    // in einer eigenen Variablen g_frameCap, die ausschliesslich beim Start in
    // Run() aus dem Config-Feld gelesen wird.  Ein Schreiben hierher blieb
    // danach wirkungslos -- der Regler "Overlay FPS" hat also seit jeher
    // nichts bewirkt, und das Overlay lief mit der Vorgabe weiter.  Auf einem
    // schwachen Rechner ist das die wirksamste Stellschraube ueberhaupt.
    // Nur bei echter Aenderung, weil der Setter auch ins Config-Feld schreibt.
    if (o.FrameCap != s.fpsLimit) {
        o.FrameCap = s.fpsLimit;
        Overlay::SetFrameCap(s.fpsLimit);
    }
    // Der Index deckt nur sieben Tasten ab; alles andere ergab -1 und wurde
    // stillschweigend verworfen -- man konnte die Taste einstellen, sie tat
    // aber nichts.  MenuKeyVk gilt direkt und kennt jede Taste.
    // Bisher toter Draht: diese Regler schrieben nur in EspSettings.
    o.FovChanger = s.useGameFov;
    o.CameraFov = s.fovOverride < 20.f ? 20.f : (s.fovOverride > 160.f ? 160.f : s.fovOverride);
    o.VSync = s.vsync;
    o.Streamproof = s.streamproof;
    o.DmaAutoReconnect = s.autoReconnect;
    o.DmaRetrySeconds = s.reconnectSeconds;
    w.ShowNames = s.worldNames;
    ConfigInstance.Player.PollRateHz = s.pollRate;

    o.MenuKeyVk = s.menuKey;

    // Battle Mode aus dem Menue statt per Taste.  Der letzte Eintrag in
    // Aim::KeyNames() ist "Always" und wird von der Umschaltlogik bewusst
    // ausgenommen (key < KeyCount() - 1) -- damit ist keine Taste mehr
    // belegt und der Rechtsklick schaltet nicht mehr um.
    o.BattleMode = s.battleMode;
    o.BattleModeKey = Aim::KeyCount() - 1;
    if (const int menuKeyIdx = MenuKeyIndexFromVk(s.menuKey); menuKeyIdx >= 0) {
        o.MenuKey = menuKeyIdx;   // haelt Veox' eigene Config konsistent
    }
}

// Status the menu displays but nothing in this build was filling: without
// these the panel showed "not connected" and an idle aim key for ever.
void RefreshStatus(crown::EspSettings& s) {
    using namespace Base::Hardware;

    s.aimKeyDown = Aim::IsKeyHeld(ConfigInstance.Aim.AimKey);

    const Status st = Session().GetStatus();
    s.mouseOk = st.state == LinkState::Ready;
    {
        // Zustandswechsel des Aim-Geraets ins Log: bei Verbindungsproblemen steht dort
        // der genaue Grund (Port, Baud, Antwort), nicht nur "Nicht gefunden".
        static int lastState = -1; static std::string lastErr;
        if (static_cast<int>(st.state) != lastState || st.error != lastErr) {
            lastState = static_cast<int>(st.state); lastErr = st.error;
            char buf[512];
            snprintf(buf, sizeof(buf), "Aim-Geraet: Zustand=%d Endpunkt='%s' Fehler='%s'", lastState, st.endpoint.c_str(), st.error.c_str());
            ZxLogLine(buf);
        }
    }
    switch (st.state) {
        case LinkState::Ready:
            s.mouseStatus = st.endpoint.empty() ? std::string("ready") : st.endpoint;
            break;
        case LinkState::Connecting:         s.mouseStatus = "connecting"; break;
        case LinkState::Recovering:         s.mouseStatus = "recovering"; break;
        case LinkState::NeedsConfiguration: s.mouseStatus = "needs configuration"; break;
        default:
            s.mouseStatus = st.error.empty() ? std::string("off") : st.error;
            break;
    }
}

// Main.cpp connects the aim device once at startup, before the menu exists and
// from Veox's own config.  Without this the device picked in the Zintix menu
// would never be opened and its Connect button would do nothing.
void ConnectAimDevice() {
    using namespace Base::Hardware;
    static constexpr DeviceKind kKinds[] = {
        DeviceKind::Off, DeviceKind::KmboxUsb, DeviceKind::KmboxNet, DeviceKind::Makcu,
        DeviceKind::Controller, DeviceKind::Ferrum, DeviceKind::Medius, DeviceKind::KmboxNbPro,
        DeviceKind::MakcuPad };
    static constexpr int kBaud[] = { 115200, 921600, 1500000, 2000000, 3000000, 4000000 };

    const auto& saved = ConfigInstance.Aim;
    if (saved.DeviceIndex <= 0 ||
        static_cast<unsigned>(saved.DeviceIndex) >= std::size(kKinds)) {
        Session().Disconnect();
        return;
    }

    DeviceConfig cfg;
    cfg.kind = kKinds[saved.DeviceIndex];
    cfg.port = saved.ComPort;
    cfg.ip = saved.IpAddr;
    cfg.networkPort = saved.NetPort;
    cfg.mac = saved.MacId;
    const unsigned baudIdx = static_cast<unsigned>(saved.BaudIndex);
    cfg.baud = baudIdx < std::size(kBaud) ? kBaud[baudIdx] : 115200;
    cfg.manualPort = saved.ManualPort || cfg.kind == DeviceKind::Ferrum;
    cfg.ferrumController = saved.FerrumController;
    Session().Connect(cfg);
}

}  // namespace

namespace ZintixMenu {

void Init() {
    // Veox's own menu init still runs: it sets up menu-side state and sprites
    // that other parts of the overlay reach into.  Only Draw() is replaced.
    VeoxMenu::Init();

    zx::ApplyStyle();
    // ApplyDefaults loads zintix_configs\config.cfg itself and then fills
    // g_settings from the menu's widget state.
    zx::ApplyDefaults(g_settings);
    g_initialised = true;

    // Draw() -- and with it PushToVeox -- only runs while the menu is open, so
    // without this the saved Zintix config would not reach the backend until
    // the user opened the menu once.
    PushToVeox(g_settings);

    // Same reason: open the saved aim device now instead of waiting for the
    // first time the menu is opened.
    if (g_settings.mouseReconnect) {
        g_settings.mouseReconnect = false;
        ConnectAimDevice();
    }
}

// Overlay-Modus.  Im 2-PC-Aufbau liegt hinter dem ESP nur der Desktop des
// zweiten Rechners; das Backdrop ist ein undurchsichtiges Fenster, das ihn
// samt Taskleiste verdeckt.  Veox steuert es ueber direkte Aufrufe, nicht
// ueber die Config, also muss das hier passieren.
//
// Fuser       -> kein Backdrop, durchsichtig ueber dem Spielbild
// 2. Monitor  -> Backdrop im Vollbild auf dem gewaehlten Monitor
// Fenster     -> Backdrop in der eingestellten Spielaufloesung
void ApplyBackdrop() {
    // Draw() laeuft nur bei geoeffnetem Menue und ist die einzige Stelle, die
    // Init() rief -- und erst Init() schiebt die gespeicherten Einstellungen
    // einmal ins Backend.  Bis zum ersten Menue-Oeffnen stand BattleModeKey
    // daher noch auf 0 (rechte Maustaste) und der Rechtsklick schaltete den
    // Battle Mode weiter um.  ApplyBackdrop laeuft jeden Frame, also hier.
    if (!g_initialised) {
        Init();
    }

    static int lastMode = -1;
    static int lastMonitor = -1;
    static int lastRes = -1;
    const crown::EspSettings& s = g_settings;
    if (s.overlayMode == lastMode && s.overlayMonitor == lastMonitor &&
        s.gameResIndex == lastRes) {
        return;   // Show/Hide sind Fensteroperationen, nicht jedes Bild aufrufen
    }
    lastMode = s.overlayMode;
    lastMonitor = s.overlayMonitor;
    lastRes = s.gameResIndex;

    Backdrop::SetMonitor(s.overlayMonitor < 0 ? 0 : s.overlayMonitor);

    if (s.overlayMode <= 0) {
        Backdrop::Hide();
        ConfigInstance.Overlay.BackdropVisible = false;
        return;
    }

    const bool fullscreen = (s.overlayMode == 1);
    Backdrop::SetFullscreen(fullscreen);
    if (!fullscreen) {
        int w = 1920, h = 1080;
        switch (s.gameResIndex) {
            case 0: w = 2560; h = 1440; break;
            case 2: w = 1680; h = 1050; break;
            case 3: w = 1280; h =  960; break;
            default: break;
        }
        Backdrop::SetResolution(w, h);
        ConfigInstance.Overlay.BackdropWidth = w;
        ConfigInstance.Overlay.BackdropHeight = h;
    }
    ConfigInstance.Overlay.BackdropFullscreen = fullscreen;
    ConfigInstance.Overlay.BackdropCustomRes = !fullscreen;
    ConfigInstance.Overlay.BackdropVisible = true;
    Backdrop::Show();
}

void Draw(bool attached, const std::string& statusText) {
    if (!g_initialised) {
        Init();
    }
    RefreshStatus(g_settings);
    ApplyBackdrop();

    // Das Menue leitet seine DMA-Anzeige aus diesen beiden Feldern ab; ohne sie
    // stand sie dauerhaft auf "Getrennt".
    g_snapshot.attached = attached;
    g_snapshot.status = statusText;
    g_snapshot.dmaKeyboard = Keyboard::IsReady();
    g_snapshot.writeCapable = RobRunReader::WriteCapableState();
    {
        const auto& sa = SilentAim::State();
        g_snapshot.silentRangeOk = sa.haveRange;
        g_snapshot.silentRangeMin = sa.minSimOffset;
        g_snapshot.silentRangeMax = sa.maxSimOffset;
    }

    // Veox meldet nur das Scheitern mit "Failed..."; "Waiting for ROB RUN..." und
    // "Re-attaching..." sind noch am Verbinden und duerfen nicht rot erscheinen.
    const bool dmaError = !attached && statusText.find("Failed") != std::string::npos;
    zx::Render(g_settings, g_snapshot, dmaError);
    PushToVeox(g_settings);

    // The menu raises this whenever the device selection changes, and once at
    // startup via ApplyDefaults.
    if (g_settings.mouseReconnect) {
        g_settings.mouseReconnect = false;
        ConnectAimDevice();
    }

    // "DMA neu verbinden" in the menu.  The consumer clears the flag, which is
    // what the original project's main loop did too.
    if (g_settings.requestDmaReconnect) {
        g_settings.requestDmaReconnect = false;
        RequestReattach();
    }

    // The menu's Unload button sets this; route it to the same clean shutdown
    // the exit hotkey uses instead of leaving the button dead.
    if (g_settings.requestUnload) {
        g_settings.requestUnload = false;
        Overlay::RequestExit();
    }
}

bool ShouldUnload() {
    return g_settings.requestUnload;
}

}  // namespace ZintixMenu
