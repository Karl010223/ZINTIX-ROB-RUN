#include "pch.h"
#include "Memory.h"
#include "CheatFunction.h"
#include "CameraFinder.h"
#include "RobRunReader.h"
#include "ConfigFile.h"
#include "ConfigInstance.h"
#include "PlayerEsp.h"
#include "WorldEsp.h"
#include "Esp/Radar.h"
#include "Esp/WebRadar.h"
#include "DebugLog.h"
#include "Esp/WeaponSprites.h"
#include "Esp/IconSprites.h"
#include "Aim/AimController.h"
#include "SDK/SkinChanger.h"
#include "SDK/FovChanger.h"
#include "Input/InputManager.h"
#include <chrono>
#include <thread>
#include "Input/DeviceSession.h"
#include "UI/VeoxMenu.h"
#include "UI/ZintixMenu.h"
#include "Updater.h"
#include "ImGUI/imgui.h"
#include "Overlay/Overlay.h"
#include "Overlay/Backdrop.h"
#include <atomic>
#include <mutex>
#include <cstdio>
#include <cstdarg>
#include <stdexcept>
#include <eh.h>

static std::atomic<bool> g_attached{ false };
static std::atomic<bool> g_stopAttach{ false };
static std::atomic<bool> g_pendingAttachToast{ false };
static std::atomic<bool> g_pendingReattach{ false };
static std::thread g_attachThread;
static HINSTANCE g_hInstance = nullptr;

// ---------------------------------------------------------------------------
// Crash trail. A release build has no symbols to hand back from the second PC,
// so every stage is written to zintix-diag.log beside the exe and an access
// violation is translated into a C++ exception the existing handlers print.
// ---------------------------------------------------------------------------
static std::mutex g_diagMutex;
static std::atomic<const char*> g_stage{ "boot" };

static void SetStage(const char* stage)
{
	g_stage.store(stage, std::memory_order_release);
}

// Fuer Dateien, die DebugLog.h nicht einbinden koennen (UI/ZintixBridge.cpp).
void ZxLogLine(const char* line) { DLOG("%s", line); }

void VeoxSetStage(const char* stage)
{
	SetStage(stage);
}

static void Diag(const char* fmt, ...);

// Public form for other translation units (the ESP logs a snapshot probe).
// Protokoll und Konsole sind getrennt: in die Datei geht alles, auf die
// Konsole nur Meilensteine.  Vorher druckte VeoxDiag jede Zeile auch auf die
// Konsole -- die ESP-Sonden und der Stall-Detektor haben sie damit geflutet.
// Die Logdatei bleibt jetzt offen statt pro Zeile neu geoeffnet zu werden; das
// lief auf dem Render-Thread.
static void DiagEmit(const char* line, bool toConsole)
{
	std::lock_guard<std::mutex> lock(g_diagMutex);

	static FILE* s_log = nullptr;
	static bool s_opened = false;
	if (!s_opened) {
		s_opened = true;
		wchar_t exePath[MAX_PATH]{};
		GetModuleFileNameW(nullptr, exePath, MAX_PATH);
		std::wstring path(exePath);
		const auto pos = path.find_last_of(L"\\/");
		if (pos != std::wstring::npos) path.resize(pos + 1);
		path += L"zintix-diag.log";
		s_log = _wfopen(path.c_str(), L"a");
	}

	SYSTEMTIME st{};
	GetLocalTime(&st);
	if (s_log) {
		fprintf(s_log, "[%02d:%02d:%02d] %s\n", st.wHour, st.wMinute, st.wSecond, line);
		fflush(s_log);   // sonst fehlt nach einem Absturz genau das Ende
	}
	if (toConsole)
		printf("  %02d:%02d:%02d  %s\n", st.wHour, st.wMinute, st.wSecond, line);
}

void VeoxDiag(const char* fmt, ...)
{
	char line[1024];
	va_list args;
	va_start(args, fmt);
	vsnprintf(line, sizeof(line), fmt, args);
	va_end(args);
	DiagEmit(line, false);
}

static void Diag(const char* fmt, ...)
{
	char line[1024];
	va_list args;
	va_start(args, fmt);
	vsnprintf(line, sizeof(line), fmt, args);
	va_end(args);
	DiagEmit(line, true);
}

static void SeTranslator(unsigned int code, EXCEPTION_POINTERS* info)
{
	char text[512];
	snprintf(text, sizeof(text), "FAULT code=0x%08X addr=%p stage=%s",
		code,
		(info && info->ExceptionRecord) ? info->ExceptionRecord->ExceptionAddress : nullptr,
		g_stage.load());
	Diag("%s", text);
	throw std::runtime_error(text);
}

static std::mutex g_statusMutex;
static std::string g_attachStatus = "Waiting for DMA card...";

// Serialises reader lifetime: Init() (attach thread) and Shutdown() (render
// thread on reattach/exit) reset the same Il2Cpp/RobRunCamera/CameraFinder
// statics, and the render thread must never be reading them while that runs.
static std::mutex g_lifecycleMutex;

static void SetAttachStatus(const std::string& text)
{
	std::lock_guard<std::mutex> lock(g_statusMutex);
	g_attachStatus = text;
}

static std::string GetAttachStatus()
{
	std::lock_guard<std::mutex> lock(g_statusMutex);
	return g_attachStatus;
}

static bool AttachGame()
{
	SetStage("attach:process");
	if (!TargetProcess.Init("ROB RUN.exe"))
	{
		SetAttachStatus("Waiting for ROB RUN...");
		return false;
	}

	SetStage("attach:modules");
	size_t gaBase = TargetProcess.GetBaseAddress("GameAssembly.dll");
	size_t unityBase = TargetProcess.GetBaseAddress("UnityPlayer.dll");
	if (!gaBase || !unityBase)
	{
		SetAttachStatus("Failed to find game modules.");
		return false;
	}

	SetStage("attach:reader");
	{
		std::lock_guard<std::mutex> lifecycle(g_lifecycleMutex);
		CameraFinder::Init(unityBase);
		RobRunReader::Init(gaBase, unityBase);
		SkinChanger::Start();
	}
	Diag("attached: GameAssembly=0x%llX UnityPlayer=0x%llX", (unsigned long long)gaBase, (unsigned long long)unityBase);
	// Resolve the game PC's gafAsyncKeyState once the DMA process context is
	// live. This can take a few seconds (kernel module scans), so it belongs on
	// the attach thread. Without it every aim key read returns false.
	SetStage("attach:keyboard");
	const bool keyboardReady = Keyboard::InitKeyboard();
	SetStage("attach:done");
	Diag("Tastenerkennung Spiel-PC: %s", keyboardReady
		? "aktiv" : "nicht gefunden (Aim-Taste auf \"Immer\" stellen)");
	if (!keyboardReady) {
		// Die Signatursuche in win32k trifft gelegentlich einen ausgelagerten
		// Zustand und scheitert dann dauerhaft fuer die ganze Sitzung -- und
		// ohne sie bleibt die Aim-Taste auf einem Zwei-PC-Aufbau fuer immer
		// "nicht gedrueckt".  Darum im Hintergrund nachfassen.
		std::thread([] {
			for (int attempt = 1; attempt <= 5; ++attempt) {
				std::this_thread::sleep_for(std::chrono::seconds(6));
				if (!g_attached.load(std::memory_order_acquire)) return;
				if (Keyboard::IsReady()) return;
				if (Keyboard::InitKeyboard()) {
					Diag("keyboard ready (Versuch %d)", attempt + 1);
					return;
				}
			}
			Diag("keyboard bleibt unavailable -- Aim-Taste auf \"Immer\" stellen");
		}).detach();
	}
	SetAttachStatus("Attached.");
	g_attached.store(true, std::memory_order_release);
	g_pendingAttachToast.store(true);
	Aim::StartAimWorker();
	return true;
}

static void StartAttachLoop()
{
	g_stopAttach.store(false);
	g_attachThread = std::thread([] {
		// The SEH translator is per-thread; this one is not the WinMain thread.
		_set_se_translator(SeTranslator);
		while (!g_stopAttach.load()) {
			try {
				if (AttachGame()) return;
			} catch (const std::exception& e) {
				Diag("attach thread exception: %s", e.what());
			} catch (...) {
				Diag("attach thread unknown exception (stage=%s)", g_stage.load());
			}
			if (!ConfigInstance.Overlay.DmaAutoReconnect) {
				SetAttachStatus("Failed to attach (auto-reconnect off).");
				return;
			}
			const int secs = ConfigInstance.Overlay.DmaRetrySeconds < 1 ? 1
				: (ConfigInstance.Overlay.DmaRetrySeconds > 30 ? 30
					: ConfigInstance.Overlay.DmaRetrySeconds);
			for (int i = 0; i < secs * 10 && !g_stopAttach.load(); ++i)
				Sleep(100);
		}
	});
}

static void StopAttachLoop()
{
	g_stopAttach.store(true);
	if (g_attachThread.joinable()) g_attachThread.join();
}

void RequestReattach()
{
	g_pendingReattach.store(true);
}

static void TickOverlay()
{
	if (g_pendingReattach.exchange(false))
	{
		Overlay::Notify("Re-attaching...", 0xFFFFCC44u, 2.f);
		// Drop the render thread's reader access before tearing anything down:
		// RefreshCamera() and the draw callbacks are gated on this flag.
		g_attached.store(false, std::memory_order_release);
		Aim::StopAimWorker();
		// Join the attach thread before taking the lifecycle lock. It may be
		// inside AttachGame holding that lock, so joining while holding it
		// would deadlock.
		StopAttachLoop();
		// An attach that completed during that join may have flipped the flag
		// back on and restarted the aim worker; undo both before shutdown.
		g_attached.store(false, std::memory_order_release);
		Aim::StopAimWorker();
		{
			std::lock_guard<std::mutex> lifecycle(g_lifecycleMutex);
			SkinChanger::Stop();
			FovChanger::Reset();
			RobRunReader::Shutdown();
			TargetProcess.ResetProcess();
		}
		SetAttachStatus("Re-attaching...");
		StartAttachLoop();
	}

	const ImVec2 display = ImGui::GetIO().DisplaySize;
	Aim::SetDisplaySize(display.x, display.y);
	if (g_attached.load(std::memory_order_acquire)) {
		RobRunReader::RefreshCamera();
	}

	if (g_pendingAttachToast.exchange(false))
		Overlay::Notify("Attached to ROB RUN", 0xFF8CDC64u, 3.f);

	// Battle mode suppresses world ESP/radar/money HUD so only player ESP is
	// shown. Toggle on the rising edge of the selected key ("Always" is not a
	// toggle key). Ignore while the menu is open to avoid accidental toggles
	// when changing the binding.
	static bool battleKeyWasHeld = false;
	if (!Overlay::MenuOpen()) {
		const int key = ConfigInstance.Overlay.BattleModeKey;
		const bool held = key >= 0 && key < Aim::KeyCount() - 1 && Aim::IsKeyHeld(key);
		if (held && !battleKeyWasHeld) {
			ConfigInstance.Overlay.BattleMode = !ConfigInstance.Overlay.BattleMode;
			Overlay::Notify(ConfigInstance.Overlay.BattleMode
				? "Battle Mode: ON (player ESP only)"
				: "Battle Mode: OFF", 0xFF8CDC64u, 2.f);
		}
		battleKeyWasHeld = held;
	} else {
		battleKeyWasHeld = false;
	}

	// Persist settings whenever the menu closes, so a user does not have to
	// remember a separate save step. Shutdown saves again as a backstop.
	static bool wasMenuOpen = false;
	const bool menuOpen = Overlay::MenuOpen();
	if (wasMenuOpen && !menuOpen) {
		ConfigFile::Save();
		// The Zintix menu keeps its own file and is the source of truth for
		// every control it owns; without this its 30s timer only runs while the
		// menu is open, so a change made and then closed would be lost on exit.
		zx::SaveConfig();
	}
	wasMenuOpen = menuOpen;
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int)
{
	g_hInstance = hInstance;
	_set_se_translator(SeTranslator);
	AllocConsole();
	FILE* fDummy;
	freopen_s(&fDummy, "CONIN$", "r", stdin);
	freopen_s(&fDummy, "CONOUT$", "w", stderr);
	freopen_s(&fDummy, "CONOUT$", "w", stdout);
	SetConsoleTitleA("Zintix - Rob Run");
	printf("\n  ZINTIX  Rob Run\n");
	printf("  Version %s\n", zx_updater::kCurrentVersion);
	printf("  ------------------------------------------------\n");
	Diag("Start (pid %lu)", GetCurrentProcessId());
	DLOG("=== WinMain entry ===");

	// Vor allem anderen: findet der Updater eine neuere Version, tauscht er die
	// EXE und startet neu, dieser Prozess endet dann hier.  Ohne Verbindung
	// oder mit no-update.txt neben der EXE laeuft es einfach weiter.
	Diag("updater: pruefe (lokal %s)", zx_updater::kCurrentVersion);
	zx_updater::CheckAndUpdate();

	StartAttachLoop();
	DLOG("AttachLoop started");

	// Apply saved settings before the menu is first drawn.
	SetStage("config");
	ConfigFile::Load();
	Diag("config loaded");
	DLOG("Config loaded");

	// Auto-connect saved aim device so it's ready before the first frame.
	{
		using Base::Hardware::DeviceKind;
		constexpr DeviceKind deviceKinds[] = { DeviceKind::Off, DeviceKind::KmboxUsb, DeviceKind::KmboxNet,
			DeviceKind::Makcu, DeviceKind::Controller, DeviceKind::Ferrum, DeviceKind::Medius,
			DeviceKind::KmboxNbPro, DeviceKind::MakcuPad };
		constexpr int baudRates[] = { 115200, 921600, 1500000, 2000000, 3000000, 4000000 };
		const auto& saved = ConfigInstance.Aim;
		if (saved.DeviceIndex > 0 && static_cast<unsigned>(saved.DeviceIndex) < std::size(deviceKinds)
			&& static_cast<unsigned>(saved.BaudIndex) < std::size(baudRates)) {
			Base::Hardware::DeviceConfig cfg;
			cfg.kind = deviceKinds[saved.DeviceIndex];
			cfg.port = saved.ComPort;
			cfg.ip = saved.IpAddr;
			cfg.networkPort = saved.NetPort;
			cfg.mac = saved.MacId;
			cfg.baud = baudRates[saved.BaudIndex];
			cfg.manualPort = saved.ManualPort || cfg.kind == DeviceKind::Ferrum;
			cfg.ferrumController = saved.FerrumController;
			Base::Hardware::Session().Connect(cfg);
		}
	}

	Overlay::Callbacks callbacks;
	callbacks.init = [] {
		// Render thread: own SEH translator, then the init stages.
		_set_se_translator(SeTranslator);
		DLOG("Overlay init callback");
		SetStage("overlay:menu");
		Diag("overlay init: menu");
		// Zintix menu replaces the Veox one; its Init still runs VeoxMenu::Init
		// internally so menu-side state the overlay relies on is set up.
		ZintixMenu::Init();
		SetStage("overlay:radar");
		Radar::Init();
		WebRadar::Init();
		SetStage("overlay:weapons");
		WeaponSprites::Init();
		SetStage("overlay:icons");
		IconSprites::Init();
		Diag("overlay init: icons (dll=%d, embedded=%d)",
			IconSprites::UsingEmbedded() ? 1 : 0, IconSprites::EmbeddedCount());
		SetStage("overlay:backdrop");
		Backdrop::Create(g_hInstance);
		// Erst jetzt, nach Create: das Menue hat seine Config in Init geladen,
		// das Backdrop-Fenster gab es zu dem Zeitpunkt aber noch nicht.
		ZintixMenu::ApplyBackdrop();
		SetStage("overlay:aim");
		Aim::StartAimWorker();
		SetStage("overlay:ready");
		Diag("overlay init: done");
		DLOG("Overlay init callback done");
	};
	callbacks.tick = [] {
		TickOverlay();
	};
	callbacks.draw = [] {
		static int frameCount = 0;
		++frameCount;
		if (frameCount <= 3 || (frameCount % 500) == 0) {
			DLOG("Draw frame #%d", frameCount);
			SetStage("draw");
			if (frameCount == 1) Diag("first draw frame");
		}
		try {
			// Only draw game state while attached: during a reattach the reader
			// is being shut down and the last snapshot is stale.
			if (g_attached.load(std::memory_order_acquire)) {
				SetStage("draw:players");
				DrawPlayers();
				SetStage("draw:bvh");
				DrawBvhDebug();
				if (!ConfigInstance.Overlay.BattleMode) {
					SetStage("draw:world");
					DrawWorldEntities();
					SetStage("draw:house");
					DrawHouseInfo();
					SetStage("draw:radar");
					Radar::Draw();
					SetStage("draw:fullmap");
					Radar::DrawFullMap();
				}
			}
			// Ausrichtungsrahmen der Minimap-Ueberlagerung soll auch ohne DMA-Verbindung
			// und im Battle Mode sichtbar sein, sonst "ist nichts zu sehen".
			if ((!g_attached.load(std::memory_order_acquire) || ConfigInstance.Overlay.BattleMode) &&
				ConfigInstance.Radar.Enabled && ConfigInstance.Radar.OverlayMode && ConfigInstance.Radar.OverlayGuide) {
				Radar::Draw(true);
			}
			// Einmal nach ein paar Sekunden die Einstellungen protokollieren, die
			// das Verhalten bestimmen.  Erst hier, weil die Bruecke sie vorher in
			// ConfigInstance schiebt, und per DLOG, damit sie in derselben
			// debug.log landen wie alles andere.
			if (frameCount == 300) {
				const auto& ac = ConfigInstance.Aim;
				const auto& pc = ConfigInstance.Player;
				DLOG("Einstellungen: AimType=%d Fov=%d Gain=%.2f Smoothness=%d Bone=%d "
				     "VisibleOnly=%d | PoseSmoothing=%d Alpha=%.2f VisCheck=%d WallCheck=%d",
				     ac.AimType, ac.Fov, ac.HardwareGain, ac.Smoothness, ac.TargetBone,
				     (int)ac.VisibleBonesOnly, (int)pc.PoseSmoothing, pc.PoseSmoothAlpha,
				     (int)pc.VisCheck, (int)pc.WallCheck);
			}
			SetStage("draw:aim");
			Aim::Draw();
			Aim::DrawDebug();
			if (Overlay::MenuOpen()) {
				SetStage("draw:menu");
				ZintixMenu::Draw(g_attached.load(std::memory_order_acquire), GetAttachStatus());
			}
			SetStage("draw:idle");
		} catch (const std::exception& e) {
			Diag("draw exception frame %d at stage=%s: %s", frameCount, g_stage.load(), e.what());
			DLOG("Draw EXCEPTION frame #%d: %s", frameCount, e.what());
		} catch (...) {
			Diag("draw unknown exception frame %d at stage=%s", frameCount, g_stage.load());
			DLOG("Draw UNKNOWN EXCEPTION frame #%d", frameCount);
		}
	};
	callbacks.shutdown = [] {
		Aim::StopAimWorker();
		ConfigFile::Save();
		zx::SaveConfig();
		IconSprites::Shutdown();
		WeaponSprites::Shutdown();
		WebRadar::Stop();
		Radar::Shutdown();
		Backdrop::Destroy();
		StopAttachLoop();
		{
			std::lock_guard<std::mutex> lifecycle(g_lifecycleMutex);
			SkinChanger::Stop();
			FovChanger::Reset();
			RobRunReader::Shutdown();
		}
	};
	callbacks.status = [] {
		return g_attached.load(std::memory_order_acquire) ? std::string("Attached") : GetAttachStatus();
	};

	const int result = Overlay::Run(hInstance, L"Zintix Rob Run", L"ZintixRobRun", callbacks);
	// Run only invokes the shutdown callback on its normal teardown path. Join
	// here too so an early startup failure cannot leave a joinable thread for
	// the static destructor to terminate on.
	Aim::StopAimWorker();
	StopAttachLoop();
	SkinChanger::Stop();
	FovChanger::Reset();
	RobRunReader::Shutdown();
	// Log() schreibt nur noch alle 500 ms auf die Platte; hier das Ende
	// erzwingen, damit die letzten Zeilen nicht im Puffer verloren gehen.
	DebugLog::Flush();
	return result;
}
