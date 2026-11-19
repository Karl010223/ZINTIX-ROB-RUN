#pragma once

namespace AuthScreen {

// Call once inside the Overlay init callback (after ImGui is set up).
// Loads any saved key and starts background validation automatically.
void Init();

// Returns true once a key has been validated this session.
bool IsAuthenticated();

// Draw the activation dialog.  Returns immediately when authenticated.
// Call at the TOP of the render callback before all other draw code.
void Draw();

} // namespace AuthScreen
