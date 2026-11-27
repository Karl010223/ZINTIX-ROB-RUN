#pragma once
#include "pch.h"
#include <set>
#include <mutex>

// Aim settings for the Device Connections tab.
//
// Memory Aim writes the camera orientation/look quaternion and basis vectors
// into BattleCameraModel over DMA (one scatter transaction per step), which
// works on a two-PC setup. If the device rejects writes, or the game rebuilds
// the camera from its own input state, the optional cursor fallback drives the
// host cursor through SendInput instead.
//
// Hardware Aim submits the same pixel error to the selected KMBox/Makcu/Ferrum
// device through DeviceSession.
class AimConfig
{
	std::string ConfigName;

public:
	AimConfig(const std::string& name)
	{
		ConfigName = name;
	}

	bool Enabled = false;
	int AimType = 0;        // 0 = Memory Aim, 1 = Hardware Aim

	// Silent Aim: schreibt die Schussrichtung, nicht die Kamera.  Der Blick
	// bleibt stehen, der Server rechnet den Treffer mit unserer Richtung.
	bool SilentAim = false;
	bool SilentBacktrack = false;
	int  SilentBacktrackMs = 0;
	int TargetBone = 0;     // 0 = Head, 1 = Neck, 2 = Chest, 3 = Pelvis
	int TargetPriority = 0; // 0 = Crosshair FOV, 1 = 3D Distance, 2 = Lowest Health
	bool DynamicBoneFallback = false; // drop to chest if head is occluded or low health
	int Smoothness = 6;     // 1 (instant) .. 100 (very slow)
	// Hardware Aim only: multiplies the pixel error before it is sent to the
	// device, so a low in-game sensitivity (where one mouse count travels less
	// than one screen pixel) can be compensated without changing Smoothness.
	float HardwareGain = 1.0f; // 0.25 .. 5.0
	int Fov = 40;           // 5 .. 180 degrees
	int AimKey = 0;         // index into Aim::KeyNames()
	int MaxDistance = 400;  // metres
	bool ShowFov = true;
	bool TargetHighlight = false;  // aktuelles Ziel auf dem Schirm markieren
	bool Crosshair = false;        // eigenes Fadenkreuz in der Bildmitte
	// Draws the live aim state (key source, candidate count, chosen target,
	// pixel delta, write verdict and the reason the loop stopped) in the
	// top-left corner.
	bool ShowDebug = true;
	// Only consider characters whose animator is still evaluating (the same
	// per-character state the ESP colours as "visible"). This is an
	// animator/cull check, not wall occlusion: read-only DMA cannot tell
	// whether a bone is behind geometry.
	bool VisibleBonesOnly = false;

	// --- Silent Aim miss chance ----------------------------------------
	// Percentage of shots where the aim deliberately misses (0 = never miss,
	// 100 = always miss).  Used to make the aimbot look less suspicious.
	int SilentMissChance = 0;  // 0 .. 100 %

	// --- Memory Aim write path -----------------------------------------
	// Write the camera angles through DMA instead of moving the local cursor.
	bool MemoryWrite = true;
	// If the write is unavailable, fall back to SendInput cursor movement so
	// aim still does something on a single-PC setup.
	bool CursorFallback = false;
	// 0 = derive from Smoothness (20..92 ms). Any other value is an explicit
	// exponential response time in milliseconds.
	int ResponseMs = 0;

	// --- Target leading / sticky lock ----------------------------------
	bool Prediction = false;
	int PredictionStrength = 100; // percent, 0..200 => 0..2x lead
	int PredictionYScale = 50;    // percent, 0..100 of the Y lead
	bool HardLock = false;        // keep the current target outside the FOV
	int TargetSwitchDelay = 200;  // ms before allowing a new target (0 = instant)

	// --- Recoil / spread suppression ----------------------------------
	bool NoRecoil = false;
	bool NoSpread = false;
	bool DynamicRecoilCompensation = false;
	float RecoilStrength = 1.0f;

	// Role filters - all set to false to always allow all targets
	bool ExpIgnorePolice = false;
	bool ExpIgnoreCriminal = false;
	bool ExpIgnoreCivilian = false;
	bool ExpIgnoreTeammates = true;
	// Vom Zintix-Menue gesetzt ("Unbekannt"), darum nicht Teil des JSON.
	bool ExpIgnoreHubber = false;
	bool SkipKnocked = true;
	bool IgnoreKnock = false;
	bool HideCrosshair = false;

	// Manually trusted players (by publicId / account id). Aimbot skips these
	// the same way it skips party members when ExpIgnoreTeammates is on.
	//
	// ACHTUNG: Diese Menge wird aus zwei Threads benutzt.  Das Menue aendert
	// sie im Render-Thread (Klick auf den Vertrauens-Schalter), der Aimbot
	// liest sie im Aim-Worker bei jedem Ziel.  Ein insert rotiert den
	// Rot-Schwarz-Baum; ein gleichzeitiges count() folgt dann Zeigern mitten
	// in der Umstrukturierung und stuerzt ab.  Jeder Zugriff laeuft darum
	// ueber die Helfer unten, nie direkt auf das Feld.
	std::set<std::uint64_t> TrustedPlayers;

	static std::mutex& TrustedMutex()
	{
		static std::mutex m;
		return m;
	}

	bool IsTrusted(std::uint64_t publicId) const
	{
		if (!publicId) return false;
		std::lock_guard<std::mutex> lock(TrustedMutex());
		return TrustedPlayers.count(publicId) != 0;
	}

	void SetTrusted(std::uint64_t publicId, bool trusted)
	{
		if (!publicId) return;
		std::lock_guard<std::mutex> lock(TrustedMutex());
		if (trusted) TrustedPlayers.insert(publicId);
		else         TrustedPlayers.erase(publicId);
	}

	std::size_t TrustedCount() const
	{
		std::lock_guard<std::mutex> lock(TrustedMutex());
		return TrustedPlayers.size();
	}

	// Hardware Device connection settings
	int DeviceIndex = 0;
	std::string ComPort = "";
	std::string IpAddr = "";
	std::string NetPort = "8899";
	std::string MacId = "";
	int BaudIndex = 0;
	bool ManualPort = false;
	bool FerrumController = false;

	json ToJson()
	{
		json j;
		j[ConfigName][LIT("Enabled")] = Enabled;
		j[ConfigName][LIT("AimType")] = AimType;
		j[ConfigName][LIT("SilentBacktrackMs")] = SilentBacktrackMs;
		j[ConfigName][LIT("SilentBacktrack")] = SilentBacktrack;
		j[ConfigName][LIT("SilentAim")] = SilentAim;
		j[ConfigName][LIT("SilentMissChance")] = SilentMissChance;
		j[ConfigName][LIT("TargetBone")] = TargetBone;
		j[ConfigName][LIT("TargetPriority")] = TargetPriority;
		j[ConfigName][LIT("DynamicBoneFallback")] = DynamicBoneFallback;
		j[ConfigName][LIT("Smoothness")] = Smoothness;
		j[ConfigName][LIT("HardwareGain")] = HardwareGain;
		j[ConfigName][LIT("Fov")] = Fov;
		j[ConfigName][LIT("AimKey")] = AimKey;
		j[ConfigName][LIT("MaxDistance")] = MaxDistance;
		j[ConfigName][LIT("ShowFov")] = ShowFov;
		j[ConfigName][LIT("TargetHighlight")] = TargetHighlight;
		j[ConfigName][LIT("Crosshair")] = Crosshair;
		j[ConfigName][LIT("ShowDebug")] = ShowDebug;
		j[ConfigName][LIT("VisibleBonesOnly")] = VisibleBonesOnly;
		j[ConfigName][LIT("MemoryWrite")] = MemoryWrite;
		j[ConfigName][LIT("CursorFallback")] = CursorFallback;
		j[ConfigName][LIT("ResponseMs")] = ResponseMs;
		j[ConfigName][LIT("Prediction")] = Prediction;
		j[ConfigName][LIT("PredictionStrength")] = PredictionStrength;
		j[ConfigName][LIT("PredictionYScale")] = PredictionYScale;
		j[ConfigName][LIT("HardLock")] = HardLock;
		j[ConfigName][LIT("TargetSwitchDelay")] = TargetSwitchDelay;
		j[ConfigName][LIT("NoRecoil")] = NoRecoil;
		j[ConfigName][LIT("NoSpread")] = NoSpread;
		j[ConfigName][LIT("DynamicRecoilCompensation")] = DynamicRecoilCompensation;
		j[ConfigName][LIT("RecoilStrength")] = RecoilStrength;
		j[ConfigName][LIT("ExpIgnorePolice")] = ExpIgnorePolice;
		j[ConfigName][LIT("ExpIgnoreCriminal")] = ExpIgnoreCriminal;
		j[ConfigName][LIT("ExpIgnoreCivilian")] = ExpIgnoreCivilian;
		j[ConfigName][LIT("ExpIgnoreTeammates")] = ExpIgnoreTeammates;
		j[ConfigName][LIT("SkipKnocked")] = SkipKnocked;
		j[ConfigName][LIT("IgnoreKnock")] = IgnoreKnock;
		j[ConfigName][LIT("HideCrosshair")] = HideCrosshair;
		{
			json arr = json::array();
			{
				std::lock_guard<std::mutex> lock(TrustedMutex());
				for (auto id : TrustedPlayers) arr.push_back(std::to_string(id));
			}
			j[ConfigName][LIT("TrustedPlayers")] = arr;
		}
		j[ConfigName][LIT("DeviceIndex")] = DeviceIndex;
		j[ConfigName][LIT("ComPort")] = ComPort;
		j[ConfigName][LIT("IpAddr")] = IpAddr;
		j[ConfigName][LIT("NetPort")] = NetPort;
		j[ConfigName][LIT("MacId")] = MacId;
		j[ConfigName][LIT("BaudIndex")] = BaudIndex;
		j[ConfigName][LIT("ManualPort")] = ManualPort;
		j[ConfigName][LIT("FerrumController")] = FerrumController;
		return j;
	}

	void FromJson(const json& j)
	{
		if (!j.contains(ConfigName))
			return;
		Enabled = j[ConfigName].value(LIT("Enabled"), Enabled);
		AimType = j[ConfigName].value(LIT("AimType"), AimType);
		SilentBacktrackMs = j[ConfigName].value(LIT("SilentBacktrackMs"), SilentBacktrackMs);
		SilentBacktrack = j[ConfigName].value(LIT("SilentBacktrack"), SilentBacktrack);
		SilentAim = j[ConfigName].value(LIT("SilentAim"), SilentAim);
		SilentMissChance = j[ConfigName].value(LIT("SilentMissChance"), SilentMissChance);
		TargetBone = j[ConfigName].value(LIT("TargetBone"), TargetBone);
		TargetPriority = j[ConfigName].value(LIT("TargetPriority"), TargetPriority);
		DynamicBoneFallback = j[ConfigName].value(LIT("DynamicBoneFallback"), DynamicBoneFallback);
		Smoothness = j[ConfigName].value(LIT("Smoothness"), Smoothness);
		HardwareGain = j[ConfigName].value(LIT("HardwareGain"), HardwareGain);
		Fov = j[ConfigName].value(LIT("Fov"), Fov);
		AimKey = j[ConfigName].value(LIT("AimKey"), AimKey);
		MaxDistance = j[ConfigName].value(LIT("MaxDistance"), MaxDistance);
		ShowFov = j[ConfigName].value(LIT("ShowFov"), ShowFov);
		TargetHighlight = j[ConfigName].value(LIT("TargetHighlight"), TargetHighlight);
		Crosshair = j[ConfigName].value(LIT("Crosshair"), Crosshair);
		ShowDebug = j[ConfigName].value(LIT("ShowDebug"), ShowDebug);
		VisibleBonesOnly = j[ConfigName].value(LIT("VisibleBonesOnly"), VisibleBonesOnly);
		MemoryWrite = j[ConfigName].value(LIT("MemoryWrite"), MemoryWrite);
		CursorFallback = j[ConfigName].value(LIT("CursorFallback"), CursorFallback);
		ResponseMs = j[ConfigName].value(LIT("ResponseMs"), ResponseMs);
		Prediction = j[ConfigName].value(LIT("Prediction"), Prediction);
		PredictionStrength = j[ConfigName].value(LIT("PredictionStrength"), PredictionStrength);
		PredictionYScale = j[ConfigName].value(LIT("PredictionYScale"), PredictionYScale);
		HardLock = j[ConfigName].value(LIT("HardLock"), HardLock);
		TargetSwitchDelay = j[ConfigName].value(LIT("TargetSwitchDelay"), TargetSwitchDelay);
		NoRecoil = j[ConfigName].value(LIT("NoRecoil"), NoRecoil);
		NoSpread = j[ConfigName].value(LIT("NoSpread"), NoSpread);
		DynamicRecoilCompensation = j[ConfigName].value(LIT("DynamicRecoilCompensation"), DynamicRecoilCompensation);
		RecoilStrength = j[ConfigName].value(LIT("RecoilStrength"), RecoilStrength);
		ExpIgnorePolice = j[ConfigName].value(LIT("ExpIgnorePolice"), ExpIgnorePolice);
		ExpIgnoreCriminal = j[ConfigName].value(LIT("ExpIgnoreCriminal"), ExpIgnoreCriminal);
		ExpIgnoreCivilian = j[ConfigName].value(LIT("ExpIgnoreCivilian"), ExpIgnoreCivilian);
		ExpIgnoreTeammates = j[ConfigName].value(LIT("ExpIgnoreTeammates"), ExpIgnoreTeammates);
		SkipKnocked = j[ConfigName].value(LIT("SkipKnocked"), SkipKnocked);
		IgnoreKnock = j[ConfigName].value(LIT("IgnoreKnock"), IgnoreKnock);
		HideCrosshair = j[ConfigName].value(LIT("HideCrosshair"), HideCrosshair);
		if (j[ConfigName].contains(LIT("TrustedPlayers"))) {
			std::lock_guard<std::mutex> lock(TrustedMutex());
			TrustedPlayers.clear();
			for (const auto& v : j[ConfigName][LIT("TrustedPlayers")])
				TrustedPlayers.insert(std::stoull(v.get<std::string>()));
		}
		DeviceIndex = j[ConfigName].value(LIT("DeviceIndex"), DeviceIndex);
		ComPort = j[ConfigName].value(LIT("ComPort"), ComPort);
		IpAddr = j[ConfigName].value(LIT("IpAddr"), IpAddr);
		NetPort = j[ConfigName].value(LIT("NetPort"), NetPort);
		MacId = j[ConfigName].value(LIT("MacId"), MacId);
		BaudIndex = j[ConfigName].value(LIT("BaudIndex"), BaudIndex);
		ManualPort = j[ConfigName].value(LIT("ManualPort"), ManualPort);
		FerrumController = j[ConfigName].value(LIT("FerrumController"), FerrumController);
	}
};
