#pragma once

// Zintix menu, ported from the crown project.  The menu file itself is
// unchanged apart from this include; everything it writes lands in an
// EspSettings instance that ZintixBridge mirrors onto ConfigInstance.

#include "ZintixTypes.h"

namespace zx {

void ApplyStyle();

// Pushes the menu defaults (and the saved aim device) into `settings` once at
// startup so the ESP/aimbot behave like the menu shows before it is opened.
void ApplyDefaults(crown::EspSettings& settings);

// Draws the menu and writes every control back into `settings`.
void Render(crown::EspSettings& settings, const crown::Snapshot& snapshot, bool dmaError = false);

void SaveConfig();
void LoadConfig();

}  // namespace zx

// Drop-in replacement for the VeoxMenu entry points, so Main.cpp only swaps
// two call sites.
namespace ZintixMenu {

void Init();
void Draw(bool attached, const std::string& statusText);

// Vom Start aufgerufen, direkt nach Backdrop::Create -- sonst erscheint das
// Backdrop erst, wenn man das Menue einmal oeffnet.
void ApplyBackdrop();

// True once the menu's Unload button was pressed; Main can use this to leave
// its loop the same way the Delete hotkey does.
bool ShouldUnload();

}  // namespace ZintixMenu
