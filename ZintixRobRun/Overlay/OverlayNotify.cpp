#include "pch.h"
#include "OverlayNotify.h"
#include "ConfigInstance.h"
#include "Overlay.h"
#include "ImGUI/imgui.h"
#include "RobRunReader.h"
#include <cstdio>
#include <chrono>

namespace {

std::string g_notifyText;
unsigned int g_notifyColor = 0xFFFFFFFFu;
std::chrono::steady_clock::time_point g_notifyExpiry{};

// Status window position, persisted across frames so it stays draggable.
bool g_statusPosInit = false;
ImVec2 g_statusPos{ 20.f, 20.f };

constexpr ImU32 kAccent = IM_COL32(30, 120, 255, 255);
constexpr ImU32 kText = IM_COL32(235, 238, 245, 255);
constexpr ImU32 kTextDim = IM_COL32(110, 118, 135, 255);
constexpr ImU32 kBg = IM_COL32(20, 22, 30, 190);
constexpr ImU32 kBorder = IM_COL32(50, 70, 120, 210);

struct StatusEntry {
	const char* label;
	bool enabled;
	bool reader = false; // Reader-Zustand: rot statt grau, wenn aus
};

} // namespace

void OverlayNotify::Show(const char* msg, unsigned int col, float seconds)
{
	g_notifyText = msg ? msg : "";
	g_notifyColor = col;
	g_notifyExpiry = std::chrono::steady_clock::now()
		+ std::chrono::milliseconds((int)(seconds * 1000.f));
}

void OverlayNotify::Draw()
{
	// ---- feature status window --------------------------------------------
	// The menu draws its own info bar in the same corner, so hide this one
	// while the menu is open.
	if (!Overlay::MenuOpen() && ConfigInstance.Overlay.StatusPanel)
	{
		const PlayerConfig& cfg = ConfigInstance.Player;
		// Live-Zustand des Readers statt fester "an"-Punkte: so sieht man sofort,
		// ob nach einem Spiel-Update noch etwas gelesen wird.
		const auto snap = RobRunReader::GetSnapshot();
		const bool gameOk = snap && snap->game > 0x10000;
		const bool matchOk = snap && snap->battleModel > 0x10000;
		const bool camOk = snap && snap->camera.valid;
		const size_t players = snap ? snap->entities.size() : 0;
		char playersLabel[32];
		std::snprintf(playersLabel, sizeof(playersLabel), "Spieler: %zu", players);
		const auto build = RobRunReader::GetBuildCheck();
		const bool buildOk = build.gameAssembly != 0 && build.unityPlayer != 0;
		char buildLabel[48];
		std::snprintf(buildLabel, sizeof(buildLabel), "SDK-Build: %s",
			buildOk ? "passt"
			: (build.gameAssembly == 0 && build.unityPlayer == 0 ? "Spiel + Unity neu"
			: (build.gameAssembly == 0 ? "Spiel neu" : "Unity neu")));
		char rouletteLabel[64] = "";
		bool rouletteOk = false;
		if (ConfigInstance.World.RouletteInfo) {
			const auto rl = RobRunReader::GetRouletteInfo();
			rouletteOk = rl.valid;
			if (rl.valid)
				std::snprintf(rouletteLabel, sizeof(rouletteLabel), "Roulette: Phase %d, Zahl %d", rl.phase, rl.win);
			else
				std::snprintf(rouletteLabel, sizeof(rouletteLabel), "Roulette: keine Daten");
		}
		StatusEntry entries[] = {
			{ buildLabel, buildOk, true },
			{ "Spiel gefunden", gameOk, true },
			{ "Match (BattleModel)", matchOk, true },
			{ "Kamera", camOk, true },
			{ playersLabel, players > 0, true },
			{ "Health", cfg.Health },
			{ "Distance", cfg.Distance },
			{ rouletteLabel, rouletteOk, true },
		};
		// Die Roulette-Zeile ist der letzte Eintrag und nur bei aktivierter Messung sichtbar.
		const int count = (int)(sizeof(entries) / sizeof(entries[0])) - (ConfigInstance.World.RouletteInfo ? 0 : 1);

		const float pad = 10.f;
		const float dotR = 4.f;
		const float lineH = ImGui::GetTextLineHeightWithSpacing();
		float maxW = 0.f;
		for (int i = 0; i < count; ++i)
		{
			const float w = ImGui::CalcTextSize(entries[i].label).x;
			if (w > maxW) maxW = w;
		}
		const float winW = pad + dotR * 2.f + 8.f + maxW + pad;
		const float winH = pad + lineH * count + pad;

		if (!g_statusPosInit)
		{
			g_statusPos = ImVec2(20.f, 20.f);
			g_statusPosInit = true;
		}

		ImGui::SetNextWindowPos(g_statusPos, ImGuiCond_Once);
		ImGui::SetNextWindowSize(ImVec2(winW, winH));
		ImGui::PushStyleColor(ImGuiCol_WindowBg, kBg);
		ImGui::PushStyleColor(ImGuiCol_Border, kBorder);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 6.f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(pad, pad));
		ImGui::Begin("##zintix_status_overlay", nullptr,
			ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
			ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse |
			ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBringToFrontOnFocus);

		g_statusPos = ImGui::GetWindowPos();
		ImDrawList* dl = ImGui::GetWindowDrawList();
		const ImVec2 cursor = ImGui::GetCursorScreenPos();

		for (int i = 0; i < count; ++i)
		{
			const float y = cursor.y + lineH * i + lineH * 0.5f;
			const ImU32 col = entries[i].enabled ? kAccent
				: (entries[i].reader ? IM_COL32(230, 80, 80, 255) : kTextDim);
			dl->AddCircleFilled(ImVec2(cursor.x + dotR, y), dotR, col);
			dl->AddText(ImVec2(cursor.x + dotR * 2.f + 8.f, y - lineH * 0.5f),
				entries[i].enabled ? kText : kTextDim, entries[i].label);
		}

		ImGui::End();
		ImGui::PopStyleVar(3);
		ImGui::PopStyleColor(2);
	}

	// ---- timed corner toast ------------------------------------------------
	if (g_notifyText.empty()) return;
	if (std::chrono::steady_clock::now() > g_notifyExpiry)
	{
		g_notifyText.clear();
		return;
	}
	ImDrawList* dl = ImGui::GetBackgroundDrawList();
	const ImVec2 sz = ImGui::GetIO().DisplaySize;
	const ImVec2 ts = ImGui::CalcTextSize(g_notifyText.c_str());
	const float x = sz.x - ts.x - 20.f;
	dl->AddText(ImVec2(x + 1.f, 21.f), IM_COL32(0, 0, 0, 200), g_notifyText.c_str());
	dl->AddText(ImVec2(x, 20.f), g_notifyColor, g_notifyText.c_str());
}
