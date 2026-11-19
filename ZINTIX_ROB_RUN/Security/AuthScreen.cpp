#include "pch.h"
#include "AuthScreen.h"
#include "HwidCollector.h"
#include "KeyValidator.h"
#include "AntiDebug.h"
#include "imgui.h"
#include <atomic>
#include <thread>
#include <mutex>

namespace AuthScreen {

// ── State ─────────────────────────────────────────────────────────────────

enum class State { Idle, Checking, Valid, Failed };

static std::string            g_hwid;
static std::atomic<State>     g_state{ State::Idle };
static std::mutex             g_msgMutex;
static std::string            g_statusMsg;
static char                   g_keyBuf[64] = {};

static void SetMsg(const std::string& msg)
{
    std::lock_guard<std::mutex> lock(g_msgMutex);
    g_statusMsg = msg;
}

static std::string GetMsg()
{
    std::lock_guard<std::mutex> lock(g_msgMutex);
    return g_statusMsg;
}

static void StartValidation(const std::string& key)
{
    if (g_state.load() == State::Checking) return;
    g_state.store(State::Checking);
    SetMsg("Validating key...");

    // Run on a detached thread so the render loop stays responsive
    std::thread([key]() {
        const auto resp = KeyValidator::Validate(key, g_hwid);
        if (resp.result == KeyValidator::Result::Ok) {
            KeyValidator::SaveKey(key, g_hwid);
            SetMsg("Activated. Welcome!");
            g_state.store(State::Valid);
        }
        else {
            SetMsg(resp.message);
            // On HWID mismatch the saved key is useless — purge it
            if (resp.result == KeyValidator::Result::HwidMismatch)
                KeyValidator::ClearSavedKey();
            g_state.store(State::Failed);
        }
    }).detach();
}

// ── Public API ────────────────────────────────────────────────────────────

void Init()
{
    g_hwid = Hwid::Collect();

    // Anti-debug: if a debugger is attached, poison the HWID so the server
    // always rejects the key with "other_device". The cheat keeps running
    // but validation silently fails — no obvious crash for the cracker.
    if (AntiDebug::IsBeingDebugged())
        AntiDebug::PoisonHwid(g_hwid);

    std::string saved;
    if (KeyValidator::LoadSavedKey(saved, g_hwid)) {
        strncpy_s(g_keyBuf, saved.c_str(), sizeof(g_keyBuf) - 1);
        StartValidation(saved); // auto-validate on startup
    }
}

bool IsAuthenticated()
{
    return g_state.load() == State::Valid;
}

void Draw()
{
    if (IsAuthenticated()) return;

    const ImGuiIO& io = ImGui::GetIO();
    const float    cx = io.DisplaySize.x * 0.5f;
    const float    cy = io.DisplaySize.y * 0.5f;

    // ── Full-screen dim overlay ────────────────────────────────────────────
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::SetNextWindowBgAlpha(0.60f);
    ImGui::Begin("##auth_bg", nullptr,
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoBringToDisplayFront |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav);
    ImGui::End();

    // ── Activation card ───────────────────────────────────────────────────
    ImGui::SetNextWindowPos(ImVec2(cx, cy), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(440, 240), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.96f);

    constexpr ImGuiWindowFlags kCardFlags =
        ImGuiWindowFlags_NoResize  | ImGuiWindowFlags_NoMove      |
        ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav;

    ImGui::Begin("##auth_card", nullptr, kCardFlags);

    // Header
    ImGui::SetCursorPosX((440.f - ImGui::CalcTextSize("ZINTIX ROB RUN").x) * 0.5f);
    ImGui::TextColored(ImVec4(0.f, 0.68f, 1.f, 1.f), "ZINTIX ROB RUN");
    ImGui::Separator();
    ImGui::Spacing();

    // Key input
    ImGui::Text("License Key:");
    ImGui::Spacing();

    const State s = g_state.load();
    const bool  checking = (s == State::Checking);

    if (checking) ImGui::BeginDisabled();
    ImGui::SetNextItemWidth(400.f);
    const bool enterPressed = ImGui::InputText(
        "##keyinput", g_keyBuf, sizeof(g_keyBuf),
        ImGuiInputTextFlags_EnterReturnsTrue);
    if (checking) ImGui::EndDisabled();

    ImGui::Spacing();

    // Activate button
    bool activate = false;
    if (checking) {
        ImGui::BeginDisabled();
        ImGui::Button("Validating...", ImVec2(400, 0));
        ImGui::EndDisabled();
    }
    else {
        activate = ImGui::Button("Activate", ImVec2(400, 0));
    }

    if ((activate || enterPressed) && g_keyBuf[0] != '\0')
        StartValidation(std::string(g_keyBuf));

    // Status message
    ImGui::Spacing();
    const std::string msg = GetMsg();
    if (!msg.empty()) {
        ImVec4 col;
        switch (s) {
            case State::Checking: col = ImVec4(1.f, 0.8f,  0.f, 1.f); break;
            case State::Valid:    col = ImVec4(0.4f, 1.f,  0.4f, 1.f); break;
            default:              col = ImVec4(1.f, 0.3f,  0.3f, 1.f); break;
        }
        ImGui::TextColored(col, "%s", msg.c_str());
    }

    // HWID (small, dimmed)
    ImGui::Spacing();
    ImGui::SetCursorPosY(ImGui::GetWindowHeight() - ImGui::GetTextLineHeightWithSpacing() - 6.f);
    ImGui::TextDisabled("HWID: %s", g_hwid.c_str());

    ImGui::End();
}

} // namespace AuthScreen
