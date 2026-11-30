// ═══════════════════════════════════════════════════════════════════
//  Zintix — generiert mit Zintix Studio, angepasst an crown dma.
//      zx::ApplyStyle();                    // einmal nach CreateContext()
//      zx::Render(settings, snapshot, dmaError);  // jeden Frame
//  Alle Widgets schreiben direkt in crown::EspSettings (ApplyTo am Ende
//  jedes Frames), Config/Profile/Buttons wirken auf die Engine.
// ═══════════════════════════════════════════════════════════════════
#include "BuildId.h"
#include "ZintixMenu.h"

#include "imgui.h"
#include "imgui_settings.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cfloat>
#include <cstdlib>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <type_traits>
#include <vector>
#include <Windows.h>
#include "../Net/WebClient.h"

namespace zx {

    // ── Sprache (0 = Deutsch, 1 = English) — umschaltbar oben rechts im Menü ──
    inline int g_lang = 0;
    inline const char* T(const char* de, const char* en) { return g_lang ? en : de; }

    // ── Einstellungen ───────────────────────────────────────────
    inline bool  b_aimbot = true;
    inline int   i_aimkey = 0;
    inline const char* const i_aimkey_items[] = { "Right mouse", "Left mouse", "Mouse 4", "Mouse 5", "Shift", "Always",
                                                  "Controller LB", "Controller RB", "Controller L3", "Controller R3" };
    inline int   i_aim_fov = 60;
    inline bool  b_draw_fov = true;
    inline bool  b_target_hl = false;
    inline bool  b_crosshair = false;
    inline int   i_smooth_mode = 0;
    inline const char* const i_smooth_mode_items[] = { "Advanced", "Basic", "Aim path" };
    inline float f_curve[25] = {};
    inline bool  b_hardlock = false;
    inline int   i_aimspeed = 80;
    inline int   i_smooth = 25;
    inline int   i_priority = 0;
    inline const char* const i_priority_items[] = { "Closest to crosshair", "Closest distance", "Lowest HP", "Crosshair + Distance" };
    // Kopf vorausgewaehlt: AimBone() faellt ohne Auswahl ohnehin auf 0 zurueck,
    // die Oberflaeche zeigte dann aber keinen Haken, waehrend auf den Kopf
    // gezielt wurde.
    inline bool  b_bones[4] = { true, false, false, false };
    inline const char* const b_bones_items[] = { "Head", "Neck", "Chest", "Pelvis" };
    inline int   i_maxdist = 300;
    inline bool  b_vischeck = false;
    inline bool  b_ignore_team = true;
    inline bool  b_aim_robber = true;
    inline bool  b_aim_civil = true;
    inline bool  b_aim_police = true;
    // Reservierte Config-Spalte, kein Schalter.  RobRun kennt nur vier Rollen
    // (Police Officer, Criminal, Civilian, Hubber) -- eine "Prisoner"-Rolle
    // gibt es nicht, der Wert hatte also nie ein Ziel.  Die Spalte bleibt
    // erhalten, damit sich die Spaltenfolge in config.cfg nicht verschiebt;
    // genau so wurden heute Morgen die Rollenfilter auf 0 gezwungen und der
    // Aimbot stillgelegt.
    inline bool  b_aim_prisoner = true;   // reserviert, unbenutzt
    inline bool  b_aim_unknown = false;
    inline bool  b_esp = true;
    inline bool  b_esp_box = true;
    inline float b_esp_box_col[4] = { 0.184f, 0.608f, 1.0f, 1.0f };
    inline bool  b_esp_skel = true;
    inline float b_esp_skel_col[4] = { 0.918f, 0.953f, 1.0f, 1.0f };
    inline bool  b_esp_name = true;
    inline float b_esp_name_col[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    inline bool  b_esp_dist = true;
    inline float b_esp_dist_col[4] = { 0.604f, 0.671f, 0.761f, 1.0f };
    inline bool  b_esp_health = true;
    inline float b_esp_health_col[4] = { 0.29f, 0.871f, 0.502f, 1.0f };
    inline bool  b_esp_snap = false;
    inline float b_esp_snap_col[4] = { 0.184f, 0.608f, 1.0f, 1.0f };
    inline bool  b_health_boxcol = false;
    inline bool  b_enemy_count = false;
    inline bool  b_offscreen = false;
    inline bool  b_visring = false;
    inline float b_visring_col[4] = { 0.0f, 1.0f, 0.5f, 1.0f };
    inline bool  b_text_glow = true;
    inline bool  b_skel_glow = true;
    inline bool  b_clean_colors = true;

    // ── ESP-Feinabstimmung ──────────────────────────────────────
    inline float f_txt_outline = 1.0f;
    inline int   i_txt_outline_a = 160;
    inline float f_glow = 0.5f;
    inline int   i_box_outline_a = 90;
    inline float f_head_dot = 3.5f;
    inline bool  b_weapon_label = true;
    inline bool  b_weapon_icon = true;
    inline bool  b_show_firing = true;
    inline bool  b_show_reload = true;
    inline bool  b_show_armor = true;
    inline bool  b_show_stamina = true;
    inline float f_hidden_alpha = 0.35f;
    inline int   i_snap_origin = 0;
    inline float f_offscreen_radius = 350.0f;
    inline float col_weapon[4] = { 1.0f, 0.78f, 0.2f, 1.0f };
    inline float col_offscreen[4] = { 1.0f, 0.27f, 0.27f, 1.0f };
    inline float col_firing[4] = { 1.0f, 0.31f, 0.31f, 1.0f };
    inline float col_reload[4] = { 1.0f, 0.78f, 0.2f, 1.0f };
    inline float col_armor[4] = { 0.39f, 0.71f, 1.0f, 1.0f };
    inline float col_stamina[4] = { 0.24f, 0.86f, 0.39f, 1.0f };

    // ── Web-Menü (Live-Sync über Cloudflare Worker) ─────────────
    inline bool  b_web_enable = false;
    inline char  b_web_url[256]  = "https://zintix.karlhecht10.workers.dev";
    inline char  b_web_token[128] = "";
    inline std::atomic<bool> web_connected{ false };
    inline const char* web_status = "aus";
    inline bool  b_esp_cops = true;
    inline float b_esp_cops_col[4] = { 0.231f, 0.51f, 0.965f, 1.0f };
    inline bool  b_esp_robbers = true;
    inline float b_esp_robbers_col[4] = { 0.937f, 0.267f, 0.267f, 1.0f };
    inline bool  b_esp_civs = true;
    inline float b_esp_civs_col[4] = { 0.639f, 0.639f, 0.639f, 1.0f };
    inline bool  b_hide_team = false;
    inline bool  b_esp_wanted = true;
    inline float b_esp_wanted_col[4] = { 0.961f, 0.62f, 0.043f, 1.0f };
    inline bool  b_esp_role = true;
    inline float b_esp_role_col[4] = { 0.918f, 0.953f, 1.0f, 1.0f };
    inline int   i_role_font = 15;
    inline int   i_box_style = 1;
    // 0 = volles Rig, 1 = vereinfachtes Strichmaennchen aus den Gelenken.
    inline int   i_skel_style = 1;
    inline const char* const i_skel_style_items[] = { "Voll", "Einfach" };
    // Ab hier nur noch Beschriftung, ohne Box und Skelett.
    inline int   i_detail_dist = 120;
    // "3D" entfernt: das Backend zeichnet nur volle und Eck-Boxen.
    inline const char* const i_box_style_items[] = { "2D", "Corner" };
    inline float col_visible[4] = { 0.184f, 0.608f, 1.0f, 1.0f };
    inline float col_hidden[4] = { 0.937f, 0.267f, 0.267f, 1.0f };
    inline float col_team[4] = { 0.29f, 0.871f, 0.502f, 1.0f };
    inline int   i_espdist = 500;
    inline float f_esp_thick = 1.5f;
    inline bool  b_pose_smooth = true;
    inline float f_pose_alpha = 0.4f;
    inline float f_skel_thick = 1.5f;
    inline bool  b_radar = false;
    inline int   i_radar_size = 220;
    inline float f_radar_zoom = 1.5f;
    inline float f_radar_opacity = 0.85f;
    inline bool  b_radar_map = true, b_radar_rotate = true, b_radar_names = true, b_radar_dist = true,
                 b_radar_veh = true, b_radar_auto = true, b_radar_overlay = true;
    inline int   i_radar_x = 20, i_radar_y = 20;
    inline bool  b_radar_guide = true;   // nicht gespeichert: Hilfsrahmen beim Ausrichten
    inline bool  b_world = false;
    inline int   i_world_dist = 250;
    inline bool  b_world_names = true;
    inline int   i_aim_mode = 1;   // Veox AimType: 0 = Memory, 1 = Hardware

    // Silent Aim.  Schreibt nicht die Kamera, sondern die Richtung, mit der
    // der Server den Schuss rechnet.  Standardmaessig aus: es ist der erste
    // Schreibzugriff in den Eingabepfad, nicht nur ins Anzeigemodell.
    inline bool  i_silent_range_ok = false;
    inline const char* i_silent_range_text = "-";
    inline bool  b_silent = false;
    inline bool  b_silent_bt = false;
    inline int   i_silent_bt = 0;
    inline int   i_silent_miss = 0;    // 0..100 % miss chance
    inline bool  b_status_ring = false;  // pulsierender gruener Brustkreis
    inline bool  b_low_spec = false;   // Sparmodus fuer schwache Rechner

    inline bool  b_head_circle = true;
    inline bool  b_battle_mode = true;
    inline bool  b_instant_reveal = false;
    inline bool  b_instant_loot = false;
    inline bool  b_instant_unlock = false;
    inline bool  b_world_dist = true;
    inline int   i_world_font = 12;
    inline bool  b_w_cash = true;
    inline float b_w_cash_col[4] = { 0.29f, 0.871f, 0.502f, 1.0f };
    inline bool  b_w_gold = true;
    inline float b_w_gold_col[4] = { 0.984f, 0.749f, 0.141f, 1.0f };
    inline bool  b_w_jewelry = true;
    inline float b_w_jewelry_col[4] = { 0.91f, 0.475f, 0.976f, 1.0f };
    inline bool  b_w_loot_bag = true;
    inline float b_w_loot_bag_col[4] = { 0.639f, 0.902f, 0.208f, 1.0f };
    inline bool  b_w_safe = true;
    inline float b_w_safe_col[4] = { 0.976f, 0.451f, 0.086f, 1.0f };
    inline bool  b_w_atm = true;
    inline float b_w_atm_col[4] = { 0.133f, 0.827f, 0.933f, 1.0f };
    inline bool  b_w_register = true;
    inline float b_w_register_col[4] = { 0.22f, 0.741f, 0.973f, 1.0f };
    inline bool  b_w_weapons = true;
    inline float b_w_weapons_col[4] = { 0.937f, 0.267f, 0.267f, 1.0f };
    inline bool  b_w_ammo = true;
    inline float b_w_ammo_col[4] = { 0.988f, 0.647f, 0.647f, 1.0f };
    inline bool  b_w_medkit = true;
    inline float b_w_medkit_col[4] = { 0.29f, 0.871f, 0.502f, 1.0f };
    inline bool  b_w_armor = true;
    inline float b_w_armor_col[4] = { 0.376f, 0.647f, 0.98f, 1.0f };
    inline bool  b_w_keys = true;
    inline float b_w_keys_col[4] = { 0.98f, 0.8f, 0.082f, 1.0f };
    inline bool  b_w_tools = false;
    inline float b_w_tools_col[4] = { 0.659f, 0.635f, 0.62f, 1.0f };
    inline bool  b_w_vehicles = true;
    inline float b_w_vehicles_col[4] = { 0.918f, 0.953f, 1.0f, 1.0f };
    inline bool  b_w_police_cars = true;
    inline float b_w_police_cars_col[4] = { 0.231f, 0.51f, 0.965f, 1.0f };
    inline bool  b_w_delivery = true;
    inline float b_w_delivery_col[4] = { 0.984f, 0.573f, 0.235f, 1.0f };
    inline bool  b_w_doors = false;
    inline float b_w_doors_col[4] = { 0.604f, 0.671f, 0.761f, 1.0f };
    inline bool  b_w_cameras = false;
    inline float b_w_cameras_col[4] = { 0.957f, 0.247f, 0.369f, 1.0f };
    inline bool  b_w_alarms = false;
    inline float b_w_alarms_col[4] = { 0.984f, 0.443f, 0.522f, 1.0f };
    inline int   key_menu = 0x2D; // INSERT
    inline int   key_panic = 0;   // 0 = aus; schaltet alle Funktionen um
    inline bool  b_watermark = true;
    inline bool  b_show_fps = false;
    inline int   i_lang = 0;
    inline const char* const i_lang_items[] = { "Deutsch", "English" };
    inline int   i_theme = 0;  // Akzentfarbe des Menues
    inline const char* const i_theme_items[] = { "Blau", "Lila", "Rot", "Grün", "Orange", "Pink", "Cyan" };
    // Akzentfarbe je Theme (RGB normiert).
    inline ImVec4 ThemeAccent() {
        switch (i_theme) {
            case 1: return ImVec4(0.600f, 0.350f, 1.000f, 1.0f); // Lila
            case 2: return ImVec4(1.000f, 0.330f, 0.330f, 1.0f); // Rot
            case 3: return ImVec4(0.200f, 0.850f, 0.450f, 1.0f); // Gruen
            case 4: return ImVec4(1.000f, 0.550f, 0.150f, 1.0f); // Orange
            case 5: return ImVec4(1.000f, 0.330f, 0.700f, 1.0f); // Pink
            case 6: return ImVec4(0.200f, 0.850f, 0.950f, 1.0f); // Cyan
            default: return ImVec4(0.184f, 0.608f, 1.000f, 1.0f); // Blau
        }
    }
    inline float col_accent[4] = { 0.184f, 0.608f, 1.0f, 1.0f };
    inline int   i_dma_state = 2; // 0 = rot, 1 = gelb, 2 = grün
    inline int   i_kbd_state = 0; // Keyboard::IsReady() auf dem Spiel-PC
    inline int   i_write_state = -1; // DMA-Schreibzugriff: -1 unbekannt, 0 nein, 1 ja
    inline const char* const i_dma_state_text[] = { "Disconnected", "Connecting…", "Connected" };
    inline int   i_dma_device = 0;
    inline int   i_dma_retry = 5;
    inline int   i_dma_rate = 240;
    inline int   i_aimdev_state = 1; // 0 = rot, 1 = gelb, 2 = grün
    inline const char* const i_aimdev_state_text[] = { "Not found", "Connecting…", "Connected" };
    inline int   i_aimdev = 0;
    // "Arduino (Serial)" entfernt: dafuer gibt es im Backend keinen Treiber,
    // die Wahl landete unbemerkt auf dem Makcu-Protokoll.
    inline const char* const i_aimdev_items[] = { "Auto (detect)", "KMBox B+", "KMBox Net", "Makcu", "None", "Makcu Controller-FW" };
    inline char  s_aimdev_port[64] = "";
    inline int   i_aimdev_baud = 0;
    // Nur Raten, die der Veox-Treiber wirklich kennt.  9600 stand hier frueher
    // zur Auswahl, landete aber unbemerkt bei 115200.
    inline const char* const i_aimdev_baud_items[] = { "115200", "4000000" };
    inline int   i_overlay_monitor = 0;
    inline char  s_monitor_items[8][64] = {};
    inline bool  s_monitor_primary[8] = {};
    inline const char* i_monitor_items[9] = {};
    inline int   i_monitor_count = 0;
    inline int   i_overlay_mode = 0;
    inline const char* const i_overlay_mode_items[] = { "Fuser", "2. Monitor", "Window" };
    // 240 war die Vorgabe, solange der Regler ohnehin nichts bewirkte (das
    // Overlay las die Grenze nur beim Start).  Jetzt wirkt er, und 240 Bilder
    // pro Sekunde fuer ein Overlay sind auf jedem Rechner Verschwendung und
    // auf einem schwachen schaedlich.  144 deckt jeden ueblichen Monitor ab.
    inline int   i_fps = 144;
    inline bool  b_vsync = false;
    inline bool  b_overlay_streamproof = true;
    inline int   i_game_res = 1;
    inline const char* const i_game_res_items[] = { "2560×1440", "1920×1080", "1680×1050", "1280×960 (Stretched)" };
    inline int   i_game_fov = 60;
    inline bool  b_use_game_fov = true;
    inline int   i_profile = 0;
    inline const char* const i_profile_items[] = { "Default", "Legit", "Rage", "Custom" };
    inline char  s_cfgname[64] = "my_config";
    inline bool  b_dma_autoreconnect = true;

    // ── Theme-Farben für eigene Widgets ─────────────────────────
    inline ImU32 ColAccent  = IM_COL32(47, 155, 255, 255);
    inline ImU32 ColAccent2 = IM_COL32(22, 133, 229, 255);
    inline ImU32 ColTrack   = IM_COL32(31, 48, 73, 255);
    inline ImU32 ColKnob    = IM_COL32(234, 243, 255, 255);
    inline ImU32 ColOff     = IM_COL32(43, 68, 102, 255);
    inline ImU32 ColCheck   = IM_COL32(4, 16, 31, 255);
    inline ImU32 ColText3   = IM_COL32(127, 147, 173, 255);
    inline ImU32 ColTabOn   = IM_COL32(93, 177, 255, 255);
    inline ImU32 ColButton  = IM_COL32(19, 35, 60, 255);
    inline ImU32 ColNav     = IM_COL32(11, 20, 35, 255);
    inline float TrackH = 4.0f, Knob = 14.0f;

    // ── Stil ────────────────────────────────────────────────────
    void ApplyStyle() {
        ImGuiStyle& s = ImGui::GetStyle();
        s.WindowRounding = 12.0f; s.ChildRounding = 10.0f; s.FrameRounding = 7.0f;
        s.PopupRounding = 7.0f; s.GrabRounding = 7.0f; s.ScrollbarRounding = 12.0f; s.TabRounding = 7.0f;
        s.WindowBorderSize = 1.0f; s.ChildBorderSize = 1.0f; s.FrameBorderSize = 1.0f; s.PopupBorderSize = 1.0f;
        s.WindowPadding = ImVec2(18.0f, 18.0f); s.FramePadding = ImVec2(11.0f, 8.0f);
        s.ItemSpacing = ImVec2(9.0f, 6.0f); s.ItemInnerSpacing = ImVec2(8.0f, 6.0f);
        s.GrabMinSize = 14.0f; s.ScrollbarSize = 10.0f; s.WindowTitleAlign = ImVec2(0.5f, 0.5f);
        // Akzentfarbe aus dem gewaehlten Theme; acc(a) = Akzent mit Alpha a.
        const ImVec4 A = ThemeAccent();
        auto acc = [&](float a) { return ImVec4(A.x, A.y, A.z, a); };
        // Eigene Widget-Farben an den Akzent koppeln.
        ColAccent  = IM_COL32((int)(A.x*255), (int)(A.y*255), (int)(A.z*255), 255);
        ColAccent2 = IM_COL32((int)(A.x*200), (int)(A.y*200), (int)(A.z*215), 255);
        ColTabOn   = IM_COL32((int)(A.x*255 + 40 > 255 ? 255 : A.x*255 + 40),
                              (int)(A.y*255 + 40 > 255 ? 255 : A.y*255 + 40),
                              255, 255);
        ImVec4* c = s.Colors;
        c[ImGuiCol_WindowBg]             = ImVec4(0.027f, 0.051f, 0.102f, 1.0f);
        c[ImGuiCol_ChildBg]              = ImVec4(0.059f, 0.102f, 0.173f, 1.0f);
        c[ImGuiCol_PopupBg]              = ImVec4(0.059f, 0.102f, 0.173f, 1.0f);
        c[ImGuiCol_Border]               = ImVec4(0.110f, 0.169f, 0.259f, 0.9f);
        c[ImGuiCol_BorderShadow]         = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_Text]                 = ImVec4(0.765f, 0.831f, 0.918f, 1.0f);
        c[ImGuiCol_TextDisabled]         = ImVec4(0.498f, 0.576f, 0.678f, 1.0f);
        c[ImGuiCol_FrameBg]              = ImVec4(0.043f, 0.082f, 0.149f, 1.0f);
        c[ImGuiCol_FrameBgHovered]       = ImVec4(0.094f, 0.133f, 0.2f, 1.0f);
        c[ImGuiCol_FrameBgActive]        = ImVec4(0.129f, 0.169f, 0.235f, 1.0f);
        c[ImGuiCol_TitleBg]              = ImVec4(0.043f, 0.078f, 0.137f, 1.0f);
        c[ImGuiCol_TitleBgActive]        = ImVec4(0.043f, 0.078f, 0.137f, 1.0f);
        c[ImGuiCol_MenuBarBg]            = ImVec4(0.043f, 0.078f, 0.137f, 1.0f);
        c[ImGuiCol_ScrollbarBg]          = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_ScrollbarGrab]        = ImVec4(0.169f, 0.267f, 0.4f, 1.0f);
        c[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.243f, 0.337f, 0.459f, 1.0f);
        c[ImGuiCol_ScrollbarGrabActive]  = acc(1.0f);
        c[ImGuiCol_CheckMark]            = acc(1.0f);
        c[ImGuiCol_SliderGrab]           = ImVec4(0.918f, 0.953f, 1.0f, 1.0f);
        c[ImGuiCol_SliderGrabActive]     = acc(1.0f);
        c[ImGuiCol_Button]               = ImVec4(0.075f, 0.137f, 0.235f, 1.0f);
        c[ImGuiCol_ButtonHovered]        = ImVec4(0.141f, 0.204f, 0.298f, 1.0f);
        c[ImGuiCol_ButtonActive]         = acc(0.55f);
        c[ImGuiCol_Header]               = acc(0.18f);
        c[ImGuiCol_HeaderHovered]        = acc(0.26f);
        c[ImGuiCol_HeaderActive]         = acc(0.34f);
        c[ImGuiCol_Separator]            = ImVec4(0.122f, 0.188f, 0.286f, 1.0f);
        c[ImGuiCol_SeparatorHovered]     = acc(0.6f);
        c[ImGuiCol_SeparatorActive]      = acc(1.0f);
        c[ImGuiCol_Tab]                  = ImVec4(0.043f, 0.078f, 0.137f, 1.0f);
        c[ImGuiCol_TabHovered]           = ImVec4(0.075f, 0.137f, 0.235f, 1.0f);
        c[ImGuiCol_TabSelected]          = ImVec4(0.075f, 0.137f, 0.235f, 1.0f);
        c[ImGuiCol_TabSelectedOverline]  = acc(1.0f);
        c[ImGuiCol_PlotLines]            = acc(1.0f);
        c[ImGuiCol_PlotHistogram]        = acc(1.0f);
        c[ImGuiCol_TextSelectedBg]       = acc(0.35f);
    }

    // ── Widgets ─────────────────────────────────────────────────
    inline void Label(const char* text) { ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(text); }
    inline void RightAlign(float w) { ImGui::SameLine(); ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - w); }
    inline void Tip(const char* t) { if (t && t[0] && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", t); }

    // Eigene Checkbox: gefuellte Akzent-Flaeche mit Haekchen an, dezenter
    // Rahmen aus; sieht deutlich hochwertiger aus als die Standard-Checkbox.
    inline bool CheckBoxRaw(const char* id, bool* v) {
        const float fh = ImGui::GetFrameHeight();
        const float sz = fh * 0.84f;
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (fh - sz) * 0.5f);
        const ImVec2 q = ImGui::GetCursorScreenPos();
        ImGui::PushID(id);
        const bool clicked = ImGui::InvisibleButton("##cb", ImVec2(sz, sz));
        ImGui::PopID();
        if (clicked) *v = !*v;
        const bool hov = ImGui::IsItemHovered();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 a = q, b = ImVec2(q.x + sz, q.y + sz);
        const float rnd = 5.0f;
        if (*v) {
            const ImU32 glow = (ColAccent & 0x00FFFFFFu) | (70u << 24);
            dl->AddRect(ImVec2(a.x - 1.5f, a.y - 1.5f), ImVec2(b.x + 1.5f, b.y + 1.5f), glow, rnd + 1.5f, 0, 2.0f);
            dl->AddRectFilled(a, b, ColAccent, rnd);
            dl->AddLine(ImVec2(a.x + sz * 0.24f, a.y + sz * 0.52f), ImVec2(a.x + sz * 0.42f, a.y + sz * 0.70f), ColCheck, 2.2f);
            dl->AddLine(ImVec2(a.x + sz * 0.42f, a.y + sz * 0.70f), ImVec2(a.x + sz * 0.74f, a.y + sz * 0.30f), ColCheck, 2.2f);
        } else {
            dl->AddRectFilled(a, b, hov ? IM_COL32(255, 255, 255, 20) : ColOff, rnd);
            const ImU32 bd = hov ? ((ColAccent & 0x00FFFFFFu) | (170u << 24)) : IM_COL32(255, 255, 255, 45);
            dl->AddRect(a, b, bd, rnd, 0, 1.3f);
        }
        return clicked;
    }
    inline bool Check(const char* label, bool* v, const char* tip = nullptr) {
        Label(label); RightAlign(ImGui::GetFrameHeight() * 0.84f);
        const bool r = CheckBoxRaw(label, v); Tip(tip); return r;
    }
    inline bool Toggle(const char* label, bool* v, const char* tip = nullptr) {
        Label(label);
        const float h = ImGui::GetFrameHeight() * 0.72f, w = h * 1.8f;
        RightAlign(w); ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (ImGui::GetFrameHeight() - h) * 0.5f);
        const ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::PushID(label); const bool r = ImGui::InvisibleButton("##v", ImVec2(w, h)); ImGui::PopID(); Tip(tip);
        if (r) *v = !*v;
        ImDrawList* dl = ImGui::GetWindowDrawList(); const float k = h * 0.5f - 2.0f;
        dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), *v ? ColAccent : ColOff, h * 0.5f);
        dl->AddCircleFilled(ImVec2(*v ? p.x + w - k - 2.0f : p.x + k + 2.0f, p.y + h * 0.5f), k, ColKnob);
        return r;
    }
    template <typename T>
    inline bool Slider(const char* label, T* v, T mn, T mx, const char* fmt, const char* tip = nullptr) {
        char buf[64]; snprintf(buf, sizeof(buf), fmt, *v);
        // Eine Zeile: Name links, Wert und Schiene rechts.  Vorher belegte jeder
        // Regler zwei Zeilen, und die Karten wirkten leer und lang.
        const float valW = 64.0f, gap = 8.0f;
        const float w = ImGui::GetContentRegionAvail().x * 0.46f, h = ImGui::GetFrameHeight();
        Label(label); RightAlign(valW + gap + w);
        { const float tw = ImGui::CalcTextSize(buf).x;
          ImGui::AlignTextToFramePadding();
          ImGui::SetCursorPosX(ImGui::GetCursorPosX() + valW - tw);
          ImGui::TextDisabled("%s", buf); }
        ImGui::SameLine(0.0f, gap);
        const ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::PushID(label); ImGui::InvisibleButton("##v", ImVec2(w, h)); ImGui::PopID(); Tip(tip);
        bool changed = false;
        const float x0 = p.x + Knob * 0.5f, x1 = p.x + w - Knob * 0.5f;
        if (ImGui::IsItemActive()) {
            float t = (ImGui::GetIO().MousePos.x - x0) / (x1 - x0); t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
            const T nv = (T)(mn + (mx - mn) * t + (std::is_integral<T>::value ? 0.5f : 0.0f));
            if (nv != *v) { *v = nv; changed = true; }
        }
        const float t = (float)(*v - mn) / (float)(mx - mn), y = p.y + h * 0.5f, xk = x0 + (x1 - x0) * t;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(ImVec2(x0, y - TrackH * 0.5f), ImVec2(x1, y + TrackH * 0.5f), ColTrack, TrackH);
        dl->AddRectFilledMultiColor(ImVec2(x0, y - TrackH * 0.5f), ImVec2(xk, y + TrackH * 0.5f), ColAccent, ColAccent2, ColAccent2, ColAccent);
        dl->AddCircleFilled(ImVec2(xk, y), Knob * 0.5f, ColKnob);
        return changed;
    }
    inline bool CheckColor(const char* label, bool* v, float* col, const char* tip = nullptr) {
        const float fh = ImGui::GetFrameHeight();
        Label(label); RightAlign(fh + 8.0f + fh * 0.84f); ImGui::PushID(label);
        ImGui::ColorEdit4("##c", col, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel | ImGuiColorEditFlags_AlphaPreview);
        ImGui::SameLine(0.0f, 8.0f);
        const bool r = CheckBoxRaw("cc", v);
        ImGui::PopID(); Tip(tip); return r;
    }
    inline bool Combo(const char* label, int* v, const char* const items[], int n, const char* tip = nullptr) {
        const float w = ImGui::GetContentRegionAvail().x * 0.46f;
        Label(label); RightAlign(w); ImGui::SetNextItemWidth(w);
        ImGui::PushID(label); const bool r = ImGui::Combo("##v", v, items, n); ImGui::PopID(); Tip(tip); return r;
    }
    inline void MultiCombo(const char* label, bool* v, const char* const items[], int n, const char* tip = nullptr) {
        char pv[128] = "";
        // snprintf statt strncat: diese Datei bekommt den PCH und damit
        // _CRT_SECURE_NO_WARNINGS nicht, und /sdl stuft C4996 als Fehler ein.
        size_t used = 0;
        for (int i = 0; i < n && used + 1 < sizeof(pv); i++) {
            if (!v[i]) continue;
            const int w = snprintf(pv + used, sizeof(pv) - used, "%s%s", used ? ", " : "", items[i]);
            if (w < 0) break;
            used = (static_cast<size_t>(w) >= sizeof(pv) - used) ? sizeof(pv) - 1
                                                                 : used + static_cast<size_t>(w);
        }
        const float w = ImGui::GetContentRegionAvail().x * 0.46f;
        Label(label); RightAlign(w); ImGui::SetNextItemWidth(w); ImGui::PushID(label);
        if (ImGui::BeginCombo("##v", pv[0] ? pv : "None")) {
            for (int i = 0; i < n; i++) ImGui::Selectable(items[i], &v[i], ImGuiSelectableFlags_NoAutoClosePopups);
            ImGui::EndCombo();
        }
        ImGui::PopID(); Tip(tip);
    }
    inline bool Segment(const char* id, int* v, const char* const items[], int n) {
        bool changed = false; ImGui::PushID(id);
        const float w = (ImGui::GetContentRegionAvail().x - 4.0f * (n - 1)) / n;
        for (int i = 0; i < n; i++) {
            if (i) ImGui::SameLine(0.0f, 4.0f);
            const bool sel = *v == i;
            ImGui::PushStyleColor(ImGuiCol_Button, sel ? ImGui::GetStyleColorVec4(ImGuiCol_ButtonHovered) : ImGui::GetStyleColorVec4(ImGuiCol_FrameBg));
            if (ImGui::Button(items[i], ImVec2(w, 0.0f))) { *v = i; changed = true; }
            ImGui::PopStyleColor();
        }
        ImGui::PopID(); return changed;
    }
    inline bool Color(const char* label, float* col, const char* tip = nullptr) {
        Label(label); RightAlign(34.0f); ImGui::PushID(label);
        const bool r = ImGui::ColorEdit4("##v", col, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel | ImGuiColorEditFlags_AlphaPreview);
        ImGui::PopID(); Tip(tip); return r;
    }
    inline const char* KeyName(int vk) {
        static char b[16];
        switch (vk) {
            case 0x01: return "LMB"; case 0x02: return "RMB"; case 0x04: return "MMB"; case 0x05: return "MOUSE4"; case 0x06: return "MOUSE5";
            case 0x10: return "SHIFT"; case 0x11: return "CTRL"; case 0x12: return "ALT"; case 0x14: return "CAPS"; case 0x20: return "SPACE";
            case 0x2D: return "INSERT"; case 0x2E: return "DELETE"; case 0x24: return "HOME"; case 0x23: return "END"; case 0x09: return "TAB";
        }
        if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z')) { b[0] = (char)vk; b[1] = 0; return b; }
        if (vk >= 0x70 && vk <= 0x7B) { snprintf(b, sizeof(b), "F%d", vk - 0x6F); return b; }
        snprintf(b, sizeof(b), "0x%02X", vk); return b;
    }
    inline bool Keybind(const char* label, int* vk, const char* tip = nullptr) {
        static const char* waiting = nullptr;
        const bool wait = waiting == label;
        const char* txt = wait ? "..." : KeyName(*vk);
        const float w = ImGui::CalcTextSize(txt).x + 26.0f;
        Label(label); RightAlign(w); ImGui::PushID(label);
        if (ImGui::Button(txt, ImVec2(w, 0.0f))) { waiting = label; for (int k = 1; k < 0xFF; k++) GetAsyncKeyState(k); }
        ImGui::PopID(); Tip(tip);
        if (wait) for (int k = 0x02; k < 0xFF; k++) if (GetAsyncKeyState(k) & 1) { if (k != 0x1B) *vk = k; waiting = nullptr; return true; }
        return false;
    }
    inline bool Input(const char* label, char* buf, size_t size, const char* tip = nullptr) {
        const float w = ImGui::GetContentRegionAvail().x * 0.46f;
        Label(label); RightAlign(w); ImGui::SetNextItemWidth(w);
        ImGui::PushID(label); const bool r = ImGui::InputText("##v", buf, size); ImGui::PopID(); Tip(tip); return r;
    }
    inline bool Button(const char* label, int style = 0) {
        if (style == 1) { ImGui::PushStyleColor(ImGuiCol_Button, ImGui::ColorConvertU32ToFloat4(ColAccent)); ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(ColCheck)); }
        if (style == 2) { ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.55f, 0.15f, 0.15f, 0.55f)); ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.99f, 0.65f, 0.65f, 1.0f)); }
        const bool r = ImGui::Button(label, ImVec2(-FLT_MIN, 0.0f));
        if (style) ImGui::PopStyleColor(2);
        return r;
    }
    inline bool BeginCard(const char* id, const char* title) {
        const bool open = ImGui::BeginChild(id, ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);
        if (open && title && title[0]) {
            // Karten-Kopf: Akzent-Balken + Titel im Inter-Bold + weiche
            // Trennlinie, statt nur schlichtem Text.
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const ImVec2 p = ImGui::GetCursorScreenPos();
            ImFont* f = font::inter_bold ? font::inter_bold : ImGui::GetFont();
            const float fs = f->FontSize;
            dl->AddRectFilled(ImVec2(p.x, p.y + 2.0f), ImVec2(p.x + 3.0f, p.y + fs - 1.0f), ColAccent, 2.0f);
            dl->AddText(f, fs, ImVec2(p.x + 11.0f, p.y), IM_COL32(236, 243, 252, 255), title);
            ImGui::Dummy(ImVec2(0.0f, fs + 4.0f));
            const ImVec2 lp = ImGui::GetCursorScreenPos();
            const float lw = ImGui::GetContentRegionAvail().x;
            const ImU32 gl = (ColAccent & 0x00FFFFFFu) | (120u << 24);
            const ImU32 gr = (ColAccent & 0x00FFFFFFu);
            dl->AddRectFilledMultiColor(lp, ImVec2(lp.x + lw, lp.y + 1.0f), gl, gr, gr, gl);
            ImGui::Dummy(ImVec2(0.0f, 7.0f));
        }
        return open;
    }
    inline void EndCard() { ImGui::EndChild(); }
    inline void Status(const char* label, int state, const char* text) {
        static const ImU32 cols[3] = { IM_COL32(239, 68, 68, 255), IM_COL32(245, 158, 11, 255), IM_COL32(34, 197, 94, 255) };
        const ImU32 c = cols[state < 0 ? 0 : (state > 2 ? 2 : state)];
        Label(label); RightAlign(ImGui::CalcTextSize(text).x + 18.0f);
        const ImVec2 p = ImGui::GetCursorScreenPos(); const float h = ImGui::GetFrameHeight();
        ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(p.x + 5.0f, p.y + h * 0.5f), 4.0f, c);
        ImGui::SetCursorScreenPos(ImVec2(p.x + 16.0f, p.y)); ImGui::AlignTextToFramePadding();
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(c)); ImGui::TextUnformatted(text); ImGui::PopStyleColor();
    }
    inline bool LangButton(const char* t, bool on) {
        ImGui::PushStyleColor(ImGuiCol_Button, on ? ImGui::ColorConvertU32ToFloat4(ColAccent) : ImGui::GetStyleColorVec4(ImGuiCol_FrameBg));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, on ? ImGui::ColorConvertU32ToFloat4(ColAccent) : ImGui::GetStyleColorVec4(ImGuiCol_FrameBgHovered));
        const bool r = ImGui::Button(t, ImVec2(36.0f, 0.0f));
        ImGui::PopStyleColor(2); return r;
    }
    // Accent mit Alpha als ImU32 — fuer Pills, Glows und Verlaeufe.
    inline ImU32 Acc(float a) {
        const ImVec4 A = ThemeAccent();
        return IM_COL32((int)(A.x * 255), (int)(A.y * 255), (int)(A.z * 255), (int)(a * 255));
    }
    // Pill-Tab: aktiver Tab bekommt eine gefuellte Akzent-Pille mit heller
    // Schrift, beim Hovern eine zarte Flaeche, sonst nur gedaempfter Text.
    inline bool TabButton(const char* label, bool active, float width = 0.0f) {
        const ImVec2 sz(width > 0.0f ? width : ImGui::CalcTextSize(label).x + 30.0f, ImGui::GetFrameHeight() + 8.0f);
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const bool r = ImGui::InvisibleButton(label, sz);
        const bool hov = ImGui::IsItemHovered();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float rnd = sz.y * 0.5f;
        if (active) {
            dl->AddRectFilled(p, ImVec2(p.x + sz.x, p.y + sz.y), Acc(0.16f), rnd);
            dl->AddRect(p, ImVec2(p.x + sz.x, p.y + sz.y), Acc(0.55f), rnd, 0, 1.0f);
        } else if (hov) {
            dl->AddRectFilled(p, ImVec2(p.x + sz.x, p.y + sz.y), IM_COL32(255, 255, 255, 14), rnd);
        }
        const ImVec2 ts = ImGui::CalcTextSize(label);
        dl->AddText(ImVec2(p.x + (sz.x - ts.x) * 0.5f, p.y + (sz.y - ts.y) * 0.5f),
                    active ? ColTabOn : (hov ? IM_COL32(200, 214, 235, 255) : ColText3), label);
        return r;
    }

    // ── Monitore für das Overlay ────────────────────────────────
    // Primary monitor first, then the rest in enumeration order — the same
    // order overlay.cpp uses, so index 0 is always the main monitor.
    inline BOOL CALLBACK MonitorEnum(HMONITOR monitor, HDC, LPRECT, LPARAM data) {
        int* count = reinterpret_cast<int*>(data);
        if (*count < 8) {
            MONITORINFO info = {};
            info.cbSize = sizeof(info);
            if (GetMonitorInfoW(monitor, &info)) {
                s_monitor_primary[*count] = (info.dwFlags & MONITORINFOF_PRIMARY) != 0;
            }
        }
        ++*count;
        return TRUE;
    }
    inline void EnsureMonitors() {
        int count = 0;
        EnumDisplayMonitors(nullptr, nullptr, MonitorEnum, reinterpret_cast<LPARAM>(&count));
        count = count < 1 ? 1 : (count > 8 ? 8 : count);
        int item = 0;
        for (int pass = 0; pass < 2; ++pass) {
            for (int i = 0; i < count; ++i) {
                const bool primary = i < 8 ? s_monitor_primary[i] : false;
                if ((pass == 0) != primary) {
                    continue;
                }
                snprintf(s_monitor_items[item], sizeof(s_monitor_items[item]),
                         "Monitor %d%s", item + 1, primary ? " [main]" : "");
                i_monitor_items[item] = s_monitor_items[item];
                ++item;
            }
        }
        i_monitor_count = item;
        if (i_overlay_monitor >= i_monitor_count) i_overlay_monitor = i_monitor_count - 1;
        if (i_overlay_monitor < 0) i_overlay_monitor = 0;
    }

    // ── Engine-Brücke ───────────────────────────────────────────
    inline ImVec4 V4(const float* c) { return ImVec4(c[0], c[1], c[2], c[3]); }

    inline void ApplyProfile(int profile) {
        if (profile == 1) {  // Legit
            i_aim_fov = 8; i_aimspeed = 25; i_smooth = 70; b_vischeck = true;
            i_smooth_mode = 1; i_priority = 0; b_bones[0] = true;
            b_bones[1] = b_bones[2] = b_bones[3] = false;
        } else if (profile == 2) {  // Rage
            i_aim_fov = 60; i_aimspeed = 100; i_smooth = 1; b_vischeck = false;
            i_smooth_mode = 0; i_priority = 0; b_bones[0] = true;
            b_bones[1] = b_bones[2] = b_bones[3] = false;
        } else if (profile == 0) {  // Default
            i_aim_fov = 60; i_aimspeed = 65; i_smooth = 35; b_vischeck = true;
            i_smooth_mode = 0; i_priority = 0;
        }
    }

    void SaveConfig() {
        CreateDirectoryA("zintix_configs", nullptr);
        char path[MAX_PATH];
        snprintf(path, sizeof(path), "zintix_configs\\%s.cfg", s_cfgname[0] ? s_cfgname : "config");
        std::ofstream f(path, std::ios::trunc);
        if (!f) return;
        f << "zintix 3\n";
        f << "aimbot " << b_aimbot << ' ' << i_aimkey << ' ' << i_aim_fov << ' ' << b_draw_fov
          << ' ' << i_smooth_mode << ' ' << i_aimspeed << ' ' << i_smooth << ' ' << i_priority
          << ' ' << b_bones[0] << ' ' << b_bones[1] << ' ' << b_bones[2]
          << ' ' << b_bones[3] << ' '
          << i_maxdist << ' ' << b_vischeck << ' ' << b_ignore_team << ' '
          << b_aim_robber << ' ' << b_aim_civil << ' ' << b_aim_police << ' '
          << b_aim_prisoner << ' ' << b_aim_unknown
          << ' ' << i_aim_mode << ' ' << b_target_hl << ' ' << b_crosshair << ' ' << b_hardlock << '\n';
        f << "esp " << b_esp << ' ' << b_esp_box << ' ' << b_esp_skel << ' ' << b_esp_name
          << ' ' << b_esp_dist << ' ' << b_esp_health << ' ' << b_esp_snap
          << ' ' << b_pose_smooth << ' ' << f_pose_alpha
          << ' ' << b_status_ring << ' ' << b_head_circle << ' ' << b_low_spec
          << ' ' << b_health_boxcol << ' ' << b_enemy_count << ' ' << b_offscreen
          << ' ' << b_visring << ' ' << b_visring_col[0] << ' ' << b_visring_col[1]
          << ' ' << b_visring_col[2] << ' ' << b_visring_col[3]
          << ' ' << b_text_glow << ' ' << b_skel_glow << ' ' << b_clean_colors << '\n';
        f << "groups " << b_esp_cops << ' ' << b_esp_robbers << ' ' << b_esp_civs << ' '
          << b_esp_wanted << ' ' << b_esp_role << ' ' << i_role_font << ' ' << i_box_style << ' '
          << i_espdist << ' ' << f_esp_thick << ' ' << f_skel_thick << ' ' << b_hide_team << '\n';
        f << "radar " << b_radar << ' ' << i_radar_size << ' ' << f_radar_zoom << ' ' << f_radar_opacity << ' '
          << b_radar_map << ' ' << b_radar_rotate << ' ' << b_radar_names << ' ' << b_radar_dist << ' '
          << b_radar_veh << ' ' << b_radar_auto << ' ' << b_radar_overlay << ' ' << i_radar_x << ' ' << i_radar_y << '\n';
        f << "world " << b_world << ' ' << i_world_dist << ' ' << b_world_names << ' '
          << b_world_dist << ' ' << i_world_font
          << ' ' << b_instant_loot << ' ' << b_instant_unlock
          << ' ' << b_battle_mode << ' ' << b_instant_reveal << '\n';
        f << "wcat" << ' ' << b_w_cash << ' ' << b_w_gold << ' ' << b_w_jewelry
          << ' ' << b_w_loot_bag << ' ' << b_w_safe << ' ' << b_w_atm << ' ' << b_w_register
          << ' ' << b_w_weapons << ' ' << b_w_ammo << ' ' << b_w_medkit << ' ' << b_w_armor
          << ' ' << b_w_keys << ' ' << b_w_tools << ' ' << b_w_vehicles
          << ' ' << b_w_police_cars << ' ' << b_w_delivery << ' ' << b_w_doors
          << ' ' << b_w_cameras << ' ' << b_w_alarms << '\n';
        f << "colors";
        const float* cols[] = { b_esp_box_col, b_esp_skel_col, b_esp_name_col, b_esp_dist_col,
                                b_esp_health_col, b_esp_snap_col, b_esp_cops_col, b_esp_robbers_col,
                                b_esp_civs_col, b_esp_wanted_col, b_esp_role_col, col_visible,
                                col_hidden, col_team, col_accent, b_w_cash_col, b_w_gold_col,
                                b_w_jewelry_col, b_w_loot_bag_col, b_w_safe_col, b_w_atm_col,
                                b_w_register_col, b_w_weapons_col, b_w_ammo_col, b_w_medkit_col,
                                b_w_armor_col, b_w_keys_col, b_w_tools_col, b_w_vehicles_col,
                                b_w_police_cars_col, b_w_delivery_col, b_w_doors_col,
                                b_w_cameras_col, b_w_alarms_col };
        for (const float* c : cols) f << ' ' << c[0] << ' ' << c[1] << ' ' << c[2] << ' ' << c[3];
        f << '\n';
        f << "ui " << key_menu << ' ' << b_watermark << ' ' << b_show_fps << ' ' << i_lang
          << ' ' << key_panic << ' ' << i_theme << '\n';
        f << "dma " << i_dma_device << ' ' << b_dma_autoreconnect << ' ' << i_dma_retry << ' '
          << i_dma_rate << ' ' << i_overlay_monitor << ' ' << i_overlay_mode << ' ' << i_fps << ' '
          << b_vsync << ' ' << b_overlay_streamproof << ' ' << i_game_res << ' ' << i_game_fov << '\n';
        f << "aimdev " << i_aimdev << ' ' << i_aimdev_baud << '\n';
        f << "port " << s_aimdev_port << '\n';
        // Eigene Zeile statt Anhaengen an eine bestehende: so kann die
        // Spaltenfolge keiner anderen Zeile verrutschen.
        f << "silent " << b_silent << ' ' << b_silent_bt << ' ' << i_silent_bt
          << ' ' << i_silent_miss << '\n';
        f << "espstyle " << i_skel_style << ' ' << i_detail_dist << '\n';
        f << "espfine " << f_txt_outline << ' ' << i_txt_outline_a << ' ' << f_glow << ' ' << i_box_outline_a << ' '
          << f_head_dot << ' ' << b_weapon_label << ' ' << b_weapon_icon << ' ' << b_show_firing << ' '
          << b_show_reload << ' ' << b_show_armor << ' ' << b_show_stamina << ' ' << f_hidden_alpha << ' '
          << i_snap_origin << ' ' << f_offscreen_radius;
        for (float v : col_weapon) f << ' ' << v;
        for (float v : col_offscreen) f << ' ' << v;
        f << '\n';
        f << "espcols";
        for (float v : col_firing) f << ' ' << v;
        for (float v : col_reload) f << ' ' << v;
        for (float v : col_armor) f << ' ' << v;
        for (float v : col_stamina) f << ' ' << v;
        f << '\n';
        // Web-Menü: leere Felder als "-" schreiben, sonst verschluckt >> die Spalte.
        f << "webmenu " << b_web_enable << ' '
          << (b_web_url[0] ? b_web_url : "-") << ' '
          << (b_web_token[0] ? b_web_token : "-") << '\n';
        // Formatstempel.  Dateien ohne diese Zeile stammen aus einem Build, in
        // dem LoadConfig neu angehaengte Felder beim Lesen auf 0 gesetzt und
        // beim naechsten Speichern als 0 festgeschrieben hat.  Siehe LoadConfig.
        f << "version 2\n";
    }

    // std::istringstream::operator>> schreibt bei Fehler oder EOF eine 0 in die
    // Zielvariable (C++11).  Eine config.cfg aus einem aelteren Build hat
    // weniger Spalten als der aktuelle Build erwartet -- dadurch wurde jedes
    // spaeter am Zeilenende angehaengte Feld beim Laden auf 0 gesetzt statt
    // seinen Default zu behalten.  Das hat unter anderem i_aim_mode auf 0
    // (Memory) gezwungen und damit den Aimbot stillgelegt, ohne dass der Clamp
    // es bemerkt, weil 0 ein gueltiger Wert ist.  Opt uebernimmt einen Wert nur
    // dann, wenn er wirklich aus der Zeile gelesen wurde.
    struct Opt {
        std::istringstream& s;
        explicit Opt(std::istringstream& in) : s(in) {}
        template <class T> Opt& operator>>(T& v) {
            if (s) { T tmp{}; if (s >> tmp) v = tmp; }
            return *this;
        }
        // char[N] laesst sich nicht zuweisen, braucht also einen eigenen Pfad.
        template <std::size_t N> Opt& operator>>(char (&v)[N]) {
            if (s) { std::string tmp; if (s >> tmp) snprintf(v, N, "%s", tmp.c_str()); }
            return *this;
        }
    };

    void LoadConfig() {
        int cfgVersion = 0;
        char path[MAX_PATH];
        snprintf(path, sizeof(path), "zintix_configs\\%s.cfg", s_cfgname[0] ? s_cfgname : "config");
        std::ifstream f(path);
        if (!f) return;

        // Version 2 schrieb die Bone- und Welt-Flags ohne Trennzeichen und liess
        // sich darum nie zuruecklesen.  Aeltere Dateien werden deshalb verworfen
        // statt halb angewandt -- dann greifen die Defaults.
        {
            std::string head;
            std::getline(f, head);
            std::istringstream h(head);
            std::string magic;
            int version = 0;
            h >> magic >> version;
            if (magic != "zintix" || version != 3) return;
        }

        // Jede Zeile fuer sich parsen: so kann ein einzelner defekter Wert nicht
        // mehr den gesamten Rest der Config verschlucken.
        std::string line;
        while (std::getline(f, line)) {
            std::istringstream s(line);
            std::string key;
            if (!(s >> key)) continue;
            if (key == "aimbot") {
                Opt(s) >> b_aimbot >> i_aimkey >> i_aim_fov >> b_draw_fov >> i_smooth_mode >> i_aimspeed
                  >> i_smooth >> i_priority >> b_bones[0] >> b_bones[1] >> b_bones[2] >> b_bones[3]
                  >> i_maxdist >> b_vischeck >> b_ignore_team
                  >> b_aim_robber >> b_aim_civil >> b_aim_police
                  >> b_aim_prisoner >> b_aim_unknown >> i_aim_mode >> b_target_hl >> b_crosshair >> b_hardlock;
            } else if (key == "esp") {
                Opt(s) >> b_esp >> b_esp_box >> b_esp_skel >> b_esp_name >> b_esp_dist >> b_esp_health
                  >> b_esp_snap >> b_pose_smooth >> f_pose_alpha
                  >> b_status_ring >> b_head_circle >> b_low_spec
                  >> b_health_boxcol >> b_enemy_count >> b_offscreen
                  >> b_visring >> b_visring_col[0] >> b_visring_col[1]
                  >> b_visring_col[2] >> b_visring_col[3]
                  >> b_text_glow >> b_skel_glow >> b_clean_colors;
            } else if (key == "groups") {
                Opt(s) >> b_esp_cops >> b_esp_robbers >> b_esp_civs >> b_esp_wanted >> b_esp_role
                  >> i_role_font >> i_box_style >> i_espdist >> f_esp_thick >> f_skel_thick >> b_hide_team;
            } else if (key == "radar") {
                Opt(s) >> b_radar >> i_radar_size >> f_radar_zoom >> f_radar_opacity >> b_radar_map >> b_radar_rotate
                  >> b_radar_names >> b_radar_dist >> b_radar_veh >> b_radar_auto >> b_radar_overlay >> i_radar_x >> i_radar_y;
            } else if (key == "world") {
                Opt(s) >> b_world >> i_world_dist >> b_world_names >> b_world_dist >> i_world_font
                  >> b_instant_loot >> b_instant_unlock >> b_battle_mode
                  >> b_instant_reveal;
            } else if (key == "wcat") {
                Opt(s) >> b_w_cash >> b_w_gold >> b_w_jewelry >> b_w_loot_bag >> b_w_safe >> b_w_atm
                  >> b_w_register >> b_w_weapons >> b_w_ammo >> b_w_medkit >> b_w_armor >> b_w_keys
                  >> b_w_tools >> b_w_vehicles >> b_w_police_cars >> b_w_delivery >> b_w_doors
                  >> b_w_cameras >> b_w_alarms;
            } else if (key == "colors") {
                const float* cols[] = { b_esp_box_col, b_esp_skel_col, b_esp_name_col, b_esp_dist_col,
                                        b_esp_health_col, b_esp_snap_col, b_esp_cops_col, b_esp_robbers_col,
                                        b_esp_civs_col, b_esp_wanted_col, b_esp_role_col, col_visible,
                                        col_hidden, col_team, col_accent, b_w_cash_col, b_w_gold_col,
                                        b_w_jewelry_col, b_w_loot_bag_col, b_w_safe_col, b_w_atm_col,
                                        b_w_register_col, b_w_weapons_col, b_w_ammo_col, b_w_medkit_col,
                                        b_w_armor_col, b_w_keys_col, b_w_tools_col, b_w_vehicles_col,
                                        b_w_police_cars_col, b_w_delivery_col, b_w_doors_col,
                                        b_w_cameras_col, b_w_alarms_col };
                for (const float* c : cols) Opt(s) >> const_cast<float&>(c[0]) >> const_cast<float&>(c[1])
                    >> const_cast<float&>(c[2]) >> const_cast<float&>(c[3]);
            } else if (key == "ui") {
                Opt(s) >> key_menu >> b_watermark >> b_show_fps >> i_lang >> key_panic >> i_theme;
            } else if (key == "dma") {
                Opt(s) >> i_dma_device >> b_dma_autoreconnect >> i_dma_retry >> i_dma_rate
                  >> i_overlay_monitor >> i_overlay_mode >> i_fps >> b_vsync
                  >> b_overlay_streamproof >> i_game_res >> i_game_fov;
            } else if (key == "aimdev") {
                Opt(s) >> i_aimdev >> i_aimdev_baud;
            } else if (key == "silent") {
                Opt(s) >> b_silent >> b_silent_bt >> i_silent_bt >> i_silent_miss;
            } else if (key == "espstyle") {
                Opt(s) >> i_skel_style >> i_detail_dist;
            } else if (key == "espfine") {
                Opt(s) >> f_txt_outline >> i_txt_outline_a >> f_glow >> i_box_outline_a
                       >> f_head_dot >> b_weapon_label >> b_weapon_icon >> b_show_firing
                       >> b_show_reload >> b_show_armor >> b_show_stamina >> f_hidden_alpha
                       >> i_snap_origin >> f_offscreen_radius
                       >> col_weapon[0] >> col_weapon[1] >> col_weapon[2] >> col_weapon[3]
                       >> col_offscreen[0] >> col_offscreen[1] >> col_offscreen[2] >> col_offscreen[3];
            } else if (key == "espcols") {
                Opt in(s);
                for (float& v : col_firing) in >> v;
                for (float& v : col_reload) in >> v;
                for (float& v : col_armor) in >> v;
                for (float& v : col_stamina) in >> v;
            } else if (key == "webmenu") {
                int en = 0; std::string url, tok;
                if (s >> en) b_web_enable = en != 0;
                if (s >> url && url != "-") { snprintf(b_web_url, sizeof(b_web_url), "%s", url.c_str()); }
                if (s >> tok && tok != "-") { snprintf(b_web_token, sizeof(b_web_token), "%s", tok.c_str()); }
            } else if (key == "version") {
                Opt(s) >> cfgVersion;
            } else if (key == "port") {
                Opt(s) >> s_aimdev_port;
            }
        }

        // Einmalige Reparatur fuer Dateien ohne Formatstempel.  Diese stammen
        // aus einem Build, in dem operator>> jedes neu angehaengte Feld beim
        // Lesen auf 0 setzte; beim naechsten Speichern wurden diese Nullen als
        // echte Benutzerwahl festgeschrieben.  Fuer die Rollenfilter ist das
        // besonders boese: aus b_aim_* = false macht die Bruecke
        // ExpIgnore* = true, also wird JEDE Rolle ignoriert, und der Aimbot
        // meldet voellig korrekt "no target in fov", obwohl Gegner da sind.
        // Eine gespeicherte 0 ist nicht von einer bewussten Wahl zu
        // unterscheiden, also bleibt nur, die betroffenen Felder einmal auf
        // ihren Default zu setzen.  Nur Felder, deren Default NICHT 0 ist --
        // b_status_ring und b_instant_reveal stehen ohnehin auf false, und
        // b_instant_reveal zurueckzusetzen wuerde Fast Reveal abschalten.
        // Ab Version 2 entfaellt das, weil Opt() fehlende Spalten nicht nullt.
        if (cfgVersion < 2) {
            b_aim_robber = true;
            b_aim_civil = true;
            b_aim_police = true;
            b_aim_prisoner = true;
            i_aim_mode = 1;
            b_head_circle = true;
            b_battle_mode = true;
        }
    }

    inline int AimKeyVk() {
        switch (i_aimkey) {
            case 0: return 0x02;
            case 1: return 0x01;
            case 2: return 0x05;
            case 3: return 0x06;
            case 6: return 0x100C;   // Controller LB
            case 7: return 0x100D;   // Controller RB
            case 8: return 0x1009;   // Controller L3
            case 9: return 0x100A;   // Controller R3
            case 5: return -1;   // "Immer" -- kein VK, die Bruecke mappt auf Aim::kKeys[18] = 0
            default: return 0x10;
        }
    }
    inline int AimBone() {
        for (int i = 0; i < 4; ++i) if (b_bones[i]) return i;
        return 0;
    }
    inline float GameAspect() {
        switch (i_game_res) {
            case 0: return 2560.0f / 1440.0f;
            case 1: return 1920.0f / 1080.0f;
            case 2: return 1680.0f / 1050.0f;
            case 3: return 1280.0f / 960.0f;
            default: return 0.0f;
        }
    }

    inline void ApplyTo(crown::EspSettings& s, const crown::Snapshot& snap, bool dmaError) {
        // Aimbot
        s.statusRing = b_status_ring;
        s.headCircle = b_head_circle;
        s.lowSpec = b_low_spec;
        s.healthBoxColor = b_health_boxcol;
        s.enemyCounter = b_enemy_count;
        s.offscreenArrows = b_offscreen;
        s.visRing = b_visring;
        s.visRingColor = V4(b_visring_col);
        s.textGlow = b_text_glow;
        s.skeletonGlow = b_skel_glow;
        s.cleanColors = b_clean_colors;
        s.textOutline = f_txt_outline;
        s.textOutlineAlpha = i_txt_outline_a;
        s.glowStrength = f_glow;
        s.boxOutlineAlpha = i_box_outline_a;
        s.headDot = f_head_dot;
        s.weaponLabel = b_weapon_label;
        s.weaponIcon = b_weapon_icon;
        s.showFiring = b_show_firing;
        s.showReloading = b_show_reload;
        s.showArmor = b_show_armor;
        s.showStamina = b_show_stamina;
        s.hiddenAlpha = f_hidden_alpha;
        s.snapOrigin = i_snap_origin;
        s.offscreenRadius = f_offscreen_radius;
        s.weaponColor = V4(col_weapon);
        s.offscreenColor = V4(col_offscreen);
        s.firingColor = V4(col_firing);
        s.reloadColor = V4(col_reload);
        s.armorColor = V4(col_armor);
        s.staminaColor = V4(col_stamina);
        s.aim.aimMode = i_aim_mode;
        s.aim.silent = b_silent;
        s.aim.targetHighlight = b_target_hl;
        s.aim.silentBacktrack = b_silent_bt;
        s.aim.silentBacktrackMs = i_silent_bt;
        s.aim.silentMissChance = i_silent_miss;
        s.aim.enabled = b_aimbot;
        s.aim.key = AimKeyVk();
        // Holding the key is the classic behaviour; toggle is offered by the config profile.
        s.aim.toggle = false;
        s.aim.fovDegrees = static_cast<float>(i_aim_fov);
        s.aim.priority = i_priority;
        s.aim.bone = AimBone();
        s.aim.maxDistance = i_maxdist;
        s.aim.visibleOnly = b_vischeck;
        s.aim.ignoreTeam = b_ignore_team;
        s.aim.aimRobber = b_aim_robber;
        s.aim.aimCivil = b_aim_civil;
        s.aim.aimPolice = b_aim_police;
        s.aim.aimUnknown = b_aim_unknown;
        s.aim.speed = i_aimspeed;
        s.aim.smoothness = i_smooth;
        s.aim.hardLock = b_hardlock;
        s.aim.smoothMode = i_smooth_mode;  // ohne Control, nur fuer das Config-Format
        s.fovCircle = b_draw_fov;

        // Player ESP
        s.enabled = b_esp;
        s.boxes = b_esp_box;
        s.skeleton = b_esp_skel;
        s.names = b_esp_name;
        s.distance = b_esp_dist;
        s.health = b_esp_health;
        s.snaplines = b_esp_snap;
        s.boxColor = V4(b_esp_box_col);
        s.skeletonColor = V4(b_esp_skel_col);
        s.colorName = V4(b_esp_name_col);
        s.colorDistance = V4(b_esp_dist_col);
        s.colorHealth = V4(b_esp_health_col);
        s.colorSnapline = V4(b_esp_snap_col);

        // Groups
        s.roleColors = b_esp_cops || b_esp_robbers || b_esp_civs;
        s.rolePolice = b_esp_cops;
        s.roleRobber = b_esp_robbers;
        s.roleCivil = b_esp_civs;
        s.roleWanted = b_esp_wanted;
        s.roleColorPolice = V4(b_esp_cops_col);
        s.roleColorRobber = V4(b_esp_robbers_col);
        s.roleColorCivil = V4(b_esp_civs_col);
        s.roleColorWanted = V4(b_esp_wanted_col);
        s.roleLabel = b_esp_role;
        s.hideTeam = b_hide_team;
        s.roleFontSize = i_role_font;
        s.boxStyle = i_box_style;
        s.skelStyle = i_skel_style;
        s.detailDist = i_detail_dist;
        s.colorVisible = V4(col_visible);
        s.colorHidden = V4(col_hidden);
        s.colorTeam = V4(col_team);
        s.maxDistance = static_cast<float>(i_espdist);
        s.lineThickness = f_esp_thick;
        s.skeletonThickness = f_skel_thick;
        s.poseSmoothing = b_pose_smooth;
        s.poseSmoothAlpha = f_pose_alpha;

        // Radar
        s.radar = b_radar;
        s.radarSize = i_radar_size;
        s.radarZoom = f_radar_zoom;
        s.radarOpacity = f_radar_opacity;
        s.radarShowMap = b_radar_map;
        s.radarRotate = b_radar_rotate;
        s.radarNames = b_radar_names;
        s.radarDistances = b_radar_dist;
        s.radarVehicles = b_radar_veh;
        s.radarAutoMap = b_radar_auto;
        s.radarOverlay = b_radar_overlay;
        s.radarX = i_radar_x;
        s.radarY = i_radar_y;
        s.radarGuide = b_radar_guide && b_radar_overlay;

        // World ESP
        s.worldEsp = b_world;
        s.worldMaxDistance = i_world_dist;
        s.worldNames = b_world_names;
        s.battleMode = b_battle_mode;
        s.instantReveal = b_instant_reveal;
        s.instantLoot = b_instant_loot;
        s.instantUnlock = b_instant_unlock;
        s.worldDistance = b_world_dist;
        s.worldTextSize = i_world_font;
        const bool wcat[] = { b_w_cash, b_w_gold, b_w_jewelry, b_w_loot_bag, b_w_safe, b_w_atm,
                              b_w_register, b_w_weapons, b_w_ammo, b_w_medkit, b_w_armor, b_w_keys,
                              b_w_tools, b_w_vehicles, b_w_police_cars, b_w_delivery, b_w_doors,
                              b_w_cameras, b_w_alarms };
        s.worldMask = (1u << static_cast<int>(crown::WorldCategory::Other));
        for (int i = 0; i < 19; ++i) {
            if (wcat[i]) s.worldMask |= (1u << i);
        }
        const float* wcols[] = { b_w_cash_col, b_w_gold_col, b_w_jewelry_col, b_w_loot_bag_col,
                                 b_w_safe_col, b_w_atm_col, b_w_register_col, b_w_weapons_col,
                                 b_w_ammo_col, b_w_medkit_col, b_w_armor_col, b_w_keys_col,
                                 b_w_tools_col, b_w_vehicles_col, b_w_police_cars_col,
                                 b_w_delivery_col, b_w_doors_col, b_w_cameras_col, b_w_alarms_col };
        for (int i = 0; i < 19; ++i) s.worldColors[i] = V4(wcols[i]);
        s.worldColors[static_cast<int>(crown::WorldCategory::Other)] = ImVec4(0.6f, 0.6f, 0.6f, 1.0f);

        // Aim device -> external mouse backend
        {
            crown::MouseConfig cfg = s.mouse;
            switch (i_aimdev) {
                case 0: cfg.backend = crown::MouseBackend::Auto; break;       // serial, then KMBox Net
                case 1: cfg.backend = crown::MouseBackend::Makcu; break;      // KMBox B+ serial
                case 2: cfg.backend = crown::MouseBackend::KmBoxNet; break;   // KMBox Net UDP
                case 3: cfg.backend = crown::MouseBackend::Makcu; break;      // Makcu
                default: cfg.backend = crown::MouseBackend::None; break;      // None
            }
            cfg.deviceChoice = i_aimdev;
            cfg.makcuBaud = (i_aimdev == 5 || i_aimdev_baud == 1) ? 4000000 : 115200;   // Controller-FW laeuft immer mit 4 Mbaud
            // "COM port / IP": COMx selects the serial device, an IPv4 address
            // (optionally ip:port) selects KMBox Net.
            const std::string endpoint = s_aimdev_port;
            const bool looksLikeIp = endpoint.find('.') != std::string::npos;
            if (!looksLikeIp && !endpoint.empty()) {
                cfg.makcuPort = endpoint;
            } else {
                cfg.makcuPort.clear();
            }
            if (looksLikeIp) {
                std::string address = endpoint;
                int port = 0;
                const size_t colon = address.find(':');
                if (colon != std::string::npos) {
                    port = std::atoi(address.c_str() + colon + 1);
                    address.erase(colon);
                }
                if (!address.empty()) cfg.kmboxAddress = address;
                if (port > 0 && port < 65536) cfg.kmboxPort = port;
            }
            if (cfg.backend != s.mouse.backend || cfg.deviceChoice != s.mouse.deviceChoice ||
                cfg.makcuPort != s.mouse.makcuPort ||
                cfg.makcuBaud != s.mouse.makcuBaud || cfg.kmboxAddress != s.mouse.kmboxAddress ||
                cfg.kmboxPort != s.mouse.kmboxPort) {
                s.mouse = cfg;
                s.mouseReconnect = true;
            }
        }

        // Interface
        s.menuKey = key_menu;
        s.panicKey = key_panic;
        s.aim.crosshair = b_crosshair;
        s.showStatus = b_watermark;
        s.showFps = b_show_fps;
        s.overlayMonitor = i_overlay_monitor;
        s.overlayMode = i_overlay_mode;
        s.gameResIndex = i_game_res;
        s.fpsLimit = i_fps;
        s.vsync = b_vsync;
        s.streamproof = b_overlay_streamproof;
        s.pollRate = i_dma_rate;
        s.reconnectSeconds = i_dma_retry;
        s.autoReconnect = b_dma_autoreconnect;
        s.gameAspect = GameAspect();
        s.aim.gameAspect = s.gameAspect;
        s.useGameFov = b_use_game_fov;
        s.fovOverride = static_cast<float>(i_game_fov);

        // Statusanzeige im Menü
        i_write_state = snap.writeCapable;

        // Den gemessenen Backtrack-Bereich in die Karte spiegeln.  Vor der
        // ersten Messung bleibt der Regler ohne Wirkung, und das soll man
        // sehen statt es zu raten.
        {
            static char buf[64];
            i_silent_range_ok = snap.silentRangeOk;
            if (snap.silentRangeOk) {
                std::snprintf(buf, sizeof(buf), "%d..%d ms",
                    snap.silentRangeMin, snap.silentRangeMax);
                i_silent_range_text = buf;
            }
        }
        i_kbd_state = snap.dmaKeyboard ? 1 : 0;
        if (!snap.attached) i_dma_state = dmaError ? 0 : 1;
        else if (snap.status.find("searching") != std::string::npos) i_dma_state = 1;
        else i_dma_state = 2;
        i_aimdev_state = s.mouseOk ? 2 : 0;
    }

    // ── Live-Vorschau: stilisierter Spieler + ESP-Overlay ──────
    // Zeichnet einen Mannequin-Dummy und legt das aktuelle ESP-Layout
    // (Box-Stil, Skelett, Health-Bar, Name, Distanz, Snapline) in den
    // live gewaehlten Farben darueber.  Kein echtes 3D -- rein mit
    // ImDrawList, spiegelt aber alle ESP-Schalter sofort wider.
    inline void DrawPlayerPreview(float height = 300.0f) {
        ImGui::BeginChild("##player_preview", ImVec2(0.0f, height),
                          ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding);
        ImGui::TextUnformatted(T("Vorschau", "Preview"));
        ImGui::Spacing();

        const ImVec2 avail = ImGui::GetContentRegionAvail();
        const ImVec2 org   = ImGui::GetCursorScreenPos();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 p0 = org;
        const ImVec2 p1 = ImVec2(org.x + avail.x, org.y + avail.y);

        // Hintergrund: dunkler Verlauf wie eine Spielszene
        dl->AddRectFilledMultiColor(p0, p1,
            IM_COL32(18, 24, 38, 255), IM_COL32(18, 24, 38, 255),
            IM_COL32(10, 14, 22, 255), IM_COL32(10, 14, 22, 255));
        dl->AddRect(p0, p1, IM_COL32(40, 52, 74, 255), 4.0f);
        dl->PushClipRect(p0, p1, true);

        auto C = [](const float c[4]) {
            return IM_COL32((int)(c[0]*255), (int)(c[1]*255), (int)(c[2]*255), (int)(c[3]*255));
        };

        // Figur mittig, ~70 % der Hoehe
        const float cx = p0.x + avail.x * 0.5f;
        const float figTop = p0.y + avail.y * 0.14f;
        const float figH   = avail.y * 0.72f;
        const float s = figH;  // Skalierung

        // Skelett-Gelenke in normalisierten Koordinaten (x: -1..1, y: 0..1)
        struct J { float x, y; };
        const J head   { 0.00f, 0.02f };
        const J neck   { 0.00f, 0.12f };
        const J chest  { 0.00f, 0.22f };
        const J pelvis { 0.00f, 0.50f };
        const J shL    {-0.16f, 0.16f }, shR { 0.16f, 0.16f };
        const J elbL   {-0.24f, 0.33f }, elbR{ 0.24f, 0.33f };
        const J handL  {-0.22f, 0.50f }, handR{0.22f, 0.50f };
        const J hipL   {-0.11f, 0.52f }, hipR { 0.11f, 0.52f };
        const J kneeL  {-0.12f, 0.74f }, kneeR{ 0.12f, 0.74f };
        const J footL  {-0.13f, 0.98f }, footR{ 0.13f, 0.98f };
        auto P = [&](const J& j) { return ImVec2(cx + j.x * s, figTop + j.y * figH); };

        // Rob-Run-Standardcharakter (nach Spiel-Screenshot): zweifarbige Zip-Jacke
        // (tuerkise Front und Schulterstreifen, dunkelbraune Aermel und Kapuze),
        // weisses V-Shirt darunter, dunkle Jogginghose mit weissen Seitenstreifen,
        // kurzer Fade-Haarschnitt.  Aus Polygonen mit Verjuengung gezeichnet.
        const ImU32 outline = IM_COL32(104, 122, 160, 255);   // Randlicht fuer dunkle Teile auf dunklem Grund
        const ImU32 brown   = IM_COL32(66, 54, 50, 255);      // Aermel, Kapuze
        const ImU32 brownL  = IM_COL32(88, 74, 68, 255);
        const ImU32 cyan    = IM_COL32(32, 178, 226, 255);    // Jackenfront + Schulterstreifen
        const ImU32 cyanD   = IM_COL32(22, 140, 188, 255);
        const ImU32 tee     = IM_COL32(236, 232, 218, 255);
        const ImU32 pants   = IM_COL32(44, 38, 38, 255);
        const ImU32 pantsL  = IM_COL32(62, 54, 52, 255);
        const ImU32 stripe  = IM_COL32(232, 232, 236, 255);
        const ImU32 shoe    = IM_COL32(58, 60, 70, 255);
        const ImU32 sole    = IM_COL32(214, 218, 228, 255);
        const ImU32 skin    = IM_COL32(204, 150, 118, 255);
        const ImU32 skinD   = IM_COL32(176, 124, 96, 255);
        const ImU32 hair    = IM_COL32(92, 54, 38, 255);
        const ImU32 ink     = IM_COL32(30, 24, 22, 255);
        auto dot = [&](ImVec2 c, float r, ImU32 col) { dl->AddCircleFilled(c, r, col, 24); };
        auto lerp = [](ImVec2 a2, ImVec2 b2, float t) { return ImVec2(a2.x + (b2.x - a2.x) * t, a2.y + (b2.y - a2.y) * t); };
        // Verjuengtes Glied: Viereck zwischen zwei Gelenken + runde Enden.
        auto taper = [&](ImVec2 pa, ImVec2 pb, float ra, float rb, ImU32 col) {
            ImVec2 d(pb.x - pa.x, pb.y - pa.y);
            const float len = std::sqrt(d.x * d.x + d.y * d.y);
            if (len < 0.001f) return;
            const ImVec2 n(-d.y / len, d.x / len);
            ImVec2 q[4] = { ImVec2(pa.x + n.x * ra, pa.y + n.y * ra), ImVec2(pb.x + n.x * rb, pb.y + n.y * rb),
                            ImVec2(pb.x - n.x * rb, pb.y - n.y * rb), ImVec2(pa.x - n.x * ra, pa.y - n.y * ra) };
            dl->AddConvexPolyFilled(q, 4, col);
            dot(pa, ra, col); dot(pb, rb, col);
        };
        // Zweimal zeichnen: erst Kontur (etwas dicker), dann Flaeche.
        auto limb = [&](const J& a2, const J& b2, float ra, float rb, ImU32 col) {
            taper(P(a2), P(b2), s * ra + 1.6f, s * rb + 1.6f, outline);
            taper(P(a2), P(b2), s * ra, s * rb, col);
        };
        auto seg = [&](ImVec2 pa, ImVec2 pb, float ra, float rb, ImU32 col) { taper(pa, pb, s * ra, s * rb, col); };

        // Bodenschatten
        dl->AddEllipseFilled(ImVec2(cx, P(footL).y + s * 0.02f), ImVec2(s * 0.26f, s * 0.035f), IM_COL32(0, 0, 0, 90));

        // Beine (Jogginghose) + weisse Seitenstreifen
        limb(hipL, kneeL, 0.062f, 0.050f, pants);  limb(kneeL, footL, 0.050f, 0.040f, pants);
        limb(hipR, kneeR, 0.062f, 0.050f, pantsL); limb(kneeR, footR, 0.050f, 0.040f, pantsL);
        for (int side = -1; side <= 1; side += 2) {
            const J& h = side < 0 ? hipL : hipR; const J& k = side < 0 ? kneeL : kneeR; const J& f = side < 0 ? footL : footR;
            const float ox = side * s * 0.050f;
            const ImVec2 a0(P(h).x + ox, P(h).y), a1(P(k).x + ox * 0.9f, P(k).y), a2(P(f).x + ox * 0.8f, P(f).y - s * 0.03f);
            dl->AddLine(a0, a1, stripe, 1.6f); dl->AddLine(a1, a2, stripe, 1.6f);
        }
        // Sneaker (leicht nach aussen zeigend)
        for (int side = -1; side <= 1; side += 2) {
            const J& f = side < 0 ? footL : footR;
            const ImVec2 fp = P(f);
            const ImVec2 t0(fp.x - s * 0.045f, fp.y - s * 0.035f), t1(fp.x + s * 0.045f, fp.y - s * 0.035f);
            const ImVec2 t2(fp.x + s * 0.045f + side * s * 0.075f, fp.y + s * 0.012f), t3(fp.x - s * 0.045f + side * s * 0.075f, fp.y + s * 0.012f);
            ImVec2 sh[4] = { t0, t1, t2, t3 };
            dl->AddConvexPolyFilled(sh, 4, outline);
            ImVec2 sh2[4] = { ImVec2(t0.x, t0.y + 1.2f), ImVec2(t1.x, t1.y + 1.2f), ImVec2(t2.x - side * 1.0f, t2.y - 1.8f), ImVec2(t3.x + side * 1.0f, t3.y - 1.8f) };
            dl->AddConvexPolyFilled(sh2, 4, shoe);
            dl->AddRectFilled(ImVec2((t3.x < t2.x ? t3.x : t2.x), t2.y - s * 0.012f), ImVec2((t3.x < t2.x ? t2.x : t3.x), t2.y), sole, 2.0f);
        }
        // Huefte
        { ImVec2 hp[4] = { ImVec2(P(hipL).x - s * 0.075f, P(pelvis).y - s * 0.05f), ImVec2(P(hipR).x + s * 0.075f, P(pelvis).y - s * 0.05f),
                           ImVec2(P(hipR).x + s * 0.060f, P(pelvis).y + s * 0.07f), ImVec2(P(hipL).x - s * 0.060f, P(pelvis).y + s * 0.07f) };
          dl->AddConvexPolyFilled(hp, 4, outline);
          ImVec2 hp2[4] = { ImVec2(hp[0].x + 1.4f, hp[0].y + 1.4f), ImVec2(hp[1].x - 1.4f, hp[1].y + 1.4f), ImVec2(hp[2].x - 1.4f, hp[2].y - 1.4f), ImVec2(hp[3].x + 1.4f, hp[3].y - 1.4f) };
          dl->AddConvexPolyFilled(hp2, 4, pants);
          dl->AddLine(ImVec2(cx - s * 0.05f, hp[0].y + s * 0.012f), ImVec2(cx + s * 0.05f, hp[0].y + s * 0.012f), ink, 1.4f); }

        // Haende (Haut) zuerst, Aermel kommen darueber
        dot(P(handR), s * 0.040f + 1.4f, outline); dot(P(handR), s * 0.040f, skinD);
        dot(P(handL), s * 0.040f + 1.4f, outline); dot(P(handL), s * 0.040f, skin);

        // Hinterer (rechter) Arm: dunkelbrauner Aermel, tuerkiser Schulterstreifen
        limb(shR, elbR, 0.050f, 0.042f, brown); limb(elbR, handR, 0.042f, 0.036f, brown);
        seg(P(shR), lerp(P(shR), P(elbR), 0.42f), 0.050f, 0.046f, cyanD);

        // Kapuze im Nacken
        dot(ImVec2(cx, P(neck).y + s * 0.01f), s * 0.078f + 1.6f, outline);
        dot(ImVec2(cx, P(neck).y + s * 0.01f), s * 0.078f, brown);

        // Torso: breite Schultern -> Taille
        { const float sx = s * 0.175f, wx = s * 0.135f;
          const ImVec2 ps = P(neck), pp = P(pelvis);
          const float yT = ps.y + s * 0.025f, yB = pp.y + s * 0.045f;
          ImVec2 t[4] = { ImVec2(cx - sx, yT), ImVec2(cx + sx, yT), ImVec2(cx + wx, yB), ImVec2(cx - wx, yB) };
          ImVec2 to[4] = { ImVec2(t[0].x - 1.6f, t[0].y - 1.6f), ImVec2(t[1].x + 1.6f, t[1].y - 1.6f), ImVec2(t[2].x + 1.6f, t[2].y + 1.6f), ImVec2(t[3].x - 1.6f, t[3].y + 1.6f) };
          dot(ImVec2(cx - sx, yT + s * 0.03f), s * 0.060f + 1.6f, outline); dot(ImVec2(cx + sx, yT + s * 0.03f), s * 0.060f + 1.6f, outline);
          dl->AddConvexPolyFilled(to, 4, outline);
          dot(ImVec2(cx - sx, yT + s * 0.03f), s * 0.060f, brown); dot(ImVec2(cx + sx, yT + s * 0.03f), s * 0.060f, brown);
          dl->AddConvexPolyFilled(t, 4, brown);
          // Tuerkise Front und Schulterpartie
          ImVec2 fr[4] = { ImVec2(cx - sx * 0.82f, yT + s * 0.012f), ImVec2(cx + sx * 0.82f, yT + s * 0.012f),
                           ImVec2(cx + wx * 0.80f, yB - s * 0.045f), ImVec2(cx - wx * 0.80f, yB - s * 0.045f) };
          dl->AddConvexPolyFilled(fr, 4, cyan);
          ImVec2 lt[4] = { fr[0], ImVec2(cx - sx * 0.25f, yT + s * 0.012f), ImVec2(cx - wx * 0.25f, yB - s * 0.045f), fr[3] };
          dl->AddConvexPolyFilled(lt, 4, IM_COL32(52, 196, 238, 255));
          // Saum + weisser Shirtsaum
          dl->AddRectFilled(ImVec2(cx - wx, yB - s * 0.045f), ImVec2(cx + wx, yB), brownL, 3.0f);
          dl->AddRectFilled(ImVec2(cx - wx * 0.78f, yB - s * 0.012f), ImVec2(cx + wx * 0.78f, yB + s * 0.012f), tee, 2.0f);
          // V-Shirt am Hals, Reissverschluss, Kordeln, Logo
          dl->AddTriangleFilled(ImVec2(cx - s * 0.058f, yT - s * 0.004f), ImVec2(cx + s * 0.058f, yT - s * 0.004f), ImVec2(cx, yT + s * 0.115f), tee);
          dl->AddLine(ImVec2(cx, yT + s * 0.115f), ImVec2(cx, yB - s * 0.045f), ink, 1.6f);
          dl->AddLine(ImVec2(cx - s * 0.040f, yT + s * 0.02f), ImVec2(cx - s * 0.048f, yT + s * 0.17f), ink, 1.3f);
          dl->AddLine(ImVec2(cx + s * 0.040f, yT + s * 0.02f), ImVec2(cx + s * 0.048f, yT + s * 0.17f), ink, 1.3f);
          dl->AddTriangleFilled(ImVec2(cx + s * 0.055f, yT + s * 0.20f), ImVec2(cx + s * 0.095f, yT + s * 0.20f), ImVec2(cx + s * 0.075f, yT + s * 0.155f), ink); }

        // Vorderer (linker) Arm
        limb(shL, elbL, 0.050f, 0.042f, brownL); limb(elbL, handL, 0.042f, 0.036f, brown);
        seg(P(shL), lerp(P(shL), P(elbL), 0.42f), 0.050f, 0.046f, cyan);
        dot(P(handL), s * 0.040f + 1.4f, outline); dot(P(handL), s * 0.040f, skin);

        // Kopf: Hals, Gesicht, kurzer Haarschnitt
        const ImVec2 hc = P(head);
        const float hr = s * 0.075f;
        dl->AddRectFilled(ImVec2(hc.x - s * 0.028f, hc.y + hr * 0.7f), ImVec2(hc.x + s * 0.028f, hc.y + hr * 1.5f), skinD);
        dot(hc, hr + 1.8f, outline);
        dot(hc, hr, skin);
        dl->PathClear();
        dl->PathArcTo(hc, hr * 0.98f, 3.14159265f * 1.04f, 3.14159265f * 1.96f, 24);
        dl->PathLineTo(ImVec2(hc.x + hr * 0.85f, hc.y - hr * 0.30f));
        dl->PathLineTo(ImVec2(hc.x - hr * 0.85f, hc.y - hr * 0.30f));
        dl->PathFillConvex(hair);
        dot(ImVec2(hc.x - hr * 0.36f, hc.y + hr * 0.02f), hr * 0.11f, ink);
        dot(ImVec2(hc.x + hr * 0.36f, hc.y + hr * 0.02f), hr * 0.11f, ink);
        dl->AddLine(ImVec2(hc.x - hr * 0.55f, hc.y - hr * 0.14f), ImVec2(hc.x - hr * 0.18f, hc.y - hr * 0.10f), ink, 1.4f);
        dl->AddLine(ImVec2(hc.x + hr * 0.55f, hc.y - hr * 0.14f), ImVec2(hc.x + hr * 0.18f, hc.y - hr * 0.10f), ink, 1.4f);
        dl->AddLine(ImVec2(hc.x - hr * 0.22f, hc.y + hr * 0.52f), ImVec2(hc.x + hr * 0.22f, hc.y + hr * 0.52f), skinD, 1.4f);

        // Bounding-Box um die Figur
        float minX = 1e9f, minY = 1e9f, maxX = -1e9f, maxY = -1e9f;
        const J* all[] = { &head,&footL,&footR,&handL,&handR,&shL,&shR };
        for (auto* j : all) { ImVec2 q = P(*j);
            minX = (q.x<minX)?q.x:minX; maxX = (q.x>maxX)?q.x:maxX;
            minY = (q.y<minY)?q.y:minY; maxY = (q.y>maxY)?q.y:maxY; }
        const float pad = s*0.05f;
        ImVec2 bmin(minX - pad, hc.y - hr - pad);
        ImVec2 bmax(maxX + pad, maxY + pad*1.4f);

        // ── ESP-Overlay nach aktuellen Settings ──
        if (b_esp && b_esp_snap) {
            dl->AddLine(ImVec2((p0.x+p1.x)*0.5f, p1.y), ImVec2((bmin.x+bmax.x)*0.5f, bmax.y),
                        C(b_esp_snap_col), f_esp_thick);
        }
        if (b_esp && b_esp_box) {
            const ImU32 bc = C(b_esp_box_col);
            if (i_box_style == 1) { // Corner
                const float cl = (bmax.y - bmin.y) * 0.22f;
                const float th = f_esp_thick + 0.5f;
                // Ecken
                dl->AddLine(bmin, ImVec2(bmin.x+cl, bmin.y), bc, th);
                dl->AddLine(bmin, ImVec2(bmin.x, bmin.y+cl), bc, th);
                dl->AddLine(ImVec2(bmax.x, bmin.y), ImVec2(bmax.x-cl, bmin.y), bc, th);
                dl->AddLine(ImVec2(bmax.x, bmin.y), ImVec2(bmax.x, bmin.y+cl), bc, th);
                dl->AddLine(ImVec2(bmin.x, bmax.y), ImVec2(bmin.x+cl, bmax.y), bc, th);
                dl->AddLine(ImVec2(bmin.x, bmax.y), ImVec2(bmin.x, bmax.y-cl), bc, th);
                dl->AddLine(bmax, ImVec2(bmax.x-cl, bmax.y), bc, th);
                dl->AddLine(bmax, ImVec2(bmax.x, bmax.y-cl), bc, th);
            } else if (i_box_style == 2) { // 3D (versetzte Box)
                const float dx = s*0.06f, dy = -s*0.03f;
                ImVec2 o1(bmin.x+dx, bmin.y+dy), o2(bmax.x+dx, bmax.y+dy);
                dl->AddRect(ImVec2(o1.x,o1.y), ImVec2(o2.x,o1.y+(bmax.y-bmin.y)), bc, 0, 0, f_esp_thick);
                dl->AddRect(bmin, bmax, bc, 0, 0, f_esp_thick);
                dl->AddLine(bmin, o1, bc, f_esp_thick);
                dl->AddLine(ImVec2(bmax.x,bmin.y), ImVec2(o2.x,o1.y), bc, f_esp_thick);
                dl->AddLine(ImVec2(bmin.x,bmax.y), ImVec2(o1.x,o2.y), bc, f_esp_thick);
                dl->AddLine(bmax, o2, bc, f_esp_thick);
            } else { // 2D
                dl->AddRect(bmin, bmax, IM_COL32(0,0,0,160), 0, 0, f_esp_thick+1.5f);
                dl->AddRect(bmin, bmax, bc, 0, 0, f_esp_thick);
            }
        }
        if (b_esp && b_esp_skel) {
            const ImU32 sc = C(b_esp_skel_col);
            const float st = f_skel_thick;
            auto sk = [&](const J& a, const J& b){ dl->AddLine(P(a), P(b), sc, st); };
            sk(head,neck); sk(neck,chest); sk(chest,pelvis);
            sk(neck,shL); sk(shL,elbL); sk(elbL,handL);
            sk(neck,shR); sk(shR,elbR); sk(elbR,handR);
            sk(pelvis,hipL); sk(hipL,kneeL); sk(kneeL,footL);
            sk(pelvis,hipR); sk(hipR,kneeR); sk(kneeR,footR);
            const J* joints[] = {&head,&neck,&chest,&pelvis,&shL,&shR,&elbL,&elbR,
                                 &handL,&handR,&hipL,&hipR,&kneeL,&kneeR,&footL,&footR};
            for (auto* j : joints)
                dl->AddCircleFilled(P(*j), st+0.8f, sc, 8);
        }
        if (b_head_circle) {
            dl->AddCircle(hc, hr + 3.0f, C(b_esp_box_col), 20, f_esp_thick);
        }
        // Health-Bar links an der Box
        if (b_esp && b_esp_health) {
            const float bx = bmin.x - 7.0f;
            const float hpct = 0.72f;  // Demo-Wert
            dl->AddRectFilled(ImVec2(bx-3, bmin.y), ImVec2(bx, bmax.y), IM_COL32(0,0,0,180));
            const float yTop = bmax.y - (bmax.y - bmin.y) * hpct;
            dl->AddRectFilled(ImVec2(bx-3, yTop), ImVec2(bx, bmax.y), C(b_esp_health_col));
        }
        // Name ueber der Box
        if (b_esp && b_esp_name) {
            const char* nm = "Spieler";
            const ImVec2 ts = ImGui::CalcTextSize(nm);
            const ImVec2 np((bmin.x+bmax.x)*0.5f - ts.x*0.5f, bmin.y - ts.y - 3.0f);
            dl->AddText(ImVec2(np.x+1, np.y+1), IM_COL32(0,0,0,200), nm);
            dl->AddText(np, C(b_esp_name_col), nm);
        }
        // Distanz unter der Box
        if (b_esp && b_esp_dist) {
            const char* ds = "12 m";
            const ImVec2 ts = ImGui::CalcTextSize(ds);
            const ImVec2 np((bmin.x+bmax.x)*0.5f - ts.x*0.5f, bmax.y + 2.0f);
            dl->AddText(ImVec2(np.x+1, np.y+1), IM_COL32(0,0,0,200), ds);
            dl->AddText(np, C(b_esp_dist_col), ds);
        }

        dl->PopClipRect();
        ImGui::Dummy(avail);
        ImGui::EndChild();
    }

    // ── Tab: Aimbot ────────────────────────────────────────────
    inline void Tab0(crown::EspSettings& settings) {
        if (ImGui::BeginTable("##cols0", 2, ImGuiTableFlags_None)) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            BeginCard("##c0_0_0", T("Steuerung", "Controls"));
            Check(T("Aimbot aktiv", "Aimbot enabled"), &b_aimbot);
            { const char* it[] = { T("Memory (DMA-Schreibzugriff)", "Memory (DMA write)"),
                                   T("Hardware (KMBox / Makcu / Controller)", "Hardware (KMBox / Makcu / controller)") };
              Combo(T("Aim-Modus", "Aim mode"), &i_aim_mode, it, IM_ARRAYSIZE(it)); }
            { const char* it[] = { T("Rechte Maustaste", "Right mouse"), T("Linke Maustaste", "Left mouse"), T("Maus 4", "Mouse 4"), T("Maus 5", "Mouse 5"), "Shift",
                                   T("Immer (ohne Taste)", "Always (no key)"), "Controller LB", "Controller RB", "Controller L3", "Controller R3" };
              Combo(T("Aim-Taste", "Aim key"), &i_aimkey, it, IM_ARRAYSIZE(it),
                    T("Controller-Tasten funktionieren mit dem Makcu Controller-FW (LT/RT meldet die Firmware nicht).",
                      "Controller buttons need the Makcu controller firmware (it does not report LT/RT).")); }
            if (i_aimkey < 5) {
                // Tasten kommen aus drei Quellen: DMA-Tastatur, Aim-Geraet (Maus-
                // tasten der durchgeschleiften Maus) oder die Tastatur dieses PCs.
                // Fehlt die DMA-Tastatur, ist das kein Fehler -- rot war falsch.
                const bool dev = settings.mouseOk;
                const char* tk = i_kbd_state ? T("DMA-Tastatur", "DMA keyboard")
                               : dev         ? T("Aim-Gerät", "Aim device")
                                             : T("Tastatur dieses PCs", "This PC's keyboard");
                Status(T("Tastenquelle", "Key source"), (i_kbd_state || dev) ? 2 : 1, tk);
            }
            Slider<int>("FOV", &i_aim_fov, 5, 180, "%d °");
            Check(T("FOV-Kreis anzeigen", "Show FOV circle"), &b_draw_fov);
            Toggle(T("Silent Aim", "Silent Aim"), &b_silent);
            if (b_silent) {
                Slider<int>(T("Miss Chance", "Miss Chance"), &i_silent_miss, 0, 100, "%d%%");
                Check(T("Backtrack", "Backtrack"), &b_silent_bt);
                if (b_silent_bt) {
                    Slider<int>(T("Backtrack-Zeit", "Backtrack time"), &i_silent_bt, 0, 400, "%d ms");
                    // Geschrieben wird nur innerhalb des Bereichs, den das
                    // Spiel selbst benutzt; der steht erst nach ein paar
                    // eigenen Schuessen fest.
                    Status(T("Messbereich", "Measured range"),
                        i_silent_range_ok ? 2 : 1,
                        i_silent_range_ok ? i_silent_range_text
                            : T("noch nicht gemessen - erst selbst schiessen",
                                "not measured yet - fire a few shots first"));
                }
            }
            EndCard();
            BeginCard("##c0_0_1", T("Ziel", "Target"));
            { const char* it[] = { T("Nächste zum Fadenkreuz", "Closest to crosshair"), T("Nächste Distanz", "Closest distance"), T("Wenigste HP", "Lowest HP"), T("Fadenkreuz + Distanz", "Crosshair + Distance") }; Combo(T("Priorität", "Priority"), &i_priority, it, IM_ARRAYSIZE(it)); }
            { const char* it[] = { T("Kopf", "Head"), T("Hals", "Neck"), T("Brust", "Chest"), T("Becken", "Pelvis") }; MultiCombo(T("Ziel-Knochen", "Target bones"), b_bones, it, IM_ARRAYSIZE(it)); }
            Slider<int>(T("Max. Distanz", "Max distance"), &i_maxdist, 0, 1000, "%d m");
            Check(T("Nur sichtbare Ziele", "Visible targets only"), &b_vischeck);
            Check(T("Teammates ignorieren", "Ignore teammates"), &b_ignore_team,
                  T("Zielt nicht auf Party- und Clanmitglieder.", "Never aims at party or clan members."));
            Label(T("Ziel-Rollen", "Target roles"));
            Check("Robber", &b_aim_robber);
            Check("Cops", &b_aim_police);
            Check(T("Zivilisten", "Civilians"), &b_aim_civil);
            Check(T("Unbekannt", "Unknown"), &b_aim_unknown);
            EndCard();
            ImGui::TableSetColumnIndex(1);
            BeginCard("##c0_1_0", T("Stärke & Glättung", "Strength & smoothing"));
            // Aim-Staerke ist countsPerPixel: wie stark ein Pixel Zielfehler
            // ausschlaegt (Mauszaehler bzw. Stickauslenkung beim Controller-FW).
            // Zu hoch heisst Ueberschwingen und zitternde Kamera.  65 % = 1.0.
            { // Lock-Profil: setzt Staerke, Glaettung, FOV und "Ziel halten" auf einmal.
              const char* it[] = { T("Profil wählen…", "Pick a profile…"), "Legit", "Normal", T("Hart", "Hard") };
              int sel = 0;
              if (Combo(T("Lock-Profil", "Lock profile"), &sel, it, IM_ARRAYSIZE(it),
                        T("Legit: sanft und klein. Normal: ausgewogen. Hart: schnell, enger FOV-Bonus und Ziel wird gehalten.",
                          "Legit: soft and small. Normal: balanced. Hard: fast, wider FOV and the target is held.")) && sel > 0) {
                  if (sel == 1)      { i_aimspeed = 45;  i_smooth = 45; i_aim_fov = 20; b_hardlock = false; }
                  else if (sel == 2) { i_aimspeed = 80;  i_smooth = 25; i_aim_fov = 35; b_hardlock = false; }
                  else               { i_aimspeed = 100; i_smooth = 8;  i_aim_fov = 50; b_hardlock = true; }
              } }
            Slider<int>(T("Aim-Stärke", "Aim strength"), &i_aimspeed, 0, 100, "%d%%");
            Slider<int>(T("Glättung", "Smoothness"), &i_smooth, 1, 100, "%d%%");
            Check(T("Ziel halten", "Hold target"), &b_hardlock,
                  T("Bleibt am Gegner, auch wenn er kurz aus dem FOV läuft, und wechselt nicht zu einem anderen.",
                    "Stays on the enemy even if they briefly leave the FOV and does not switch targets."));
            {
                // Antwortzeit wie Aim::ResponseForSmoothness: 6 + 5 * (1 + s*9) ms.
                const float sm = std::clamp((static_cast<float>(i_smooth) - 1.f) / 99.f, 0.f, 1.f);
                ImGui::TextDisabled("%s %.0f ms", T("Antwortzeit", "Response time"), 6.f + 5.f * (1.f + sm * 9.f));
            }
            if (i_aimdev == 5)
                ImGui::TextDisabled("%s", T("Controller-FW: die Stärke bestimmt die Stick-Auslenkung.",
                                            "Controller FW: strength sets the stick deflection."));
            EndCard();
            BeginCard("##c0_1_1", T("Status", "Status"));
            { const char* tx[] = { T("Nicht verbunden", "Not connected"), T("Verbinde…", "Connecting…"), T("Verbunden", "Connected") };
              Status("Aim-Device", settings.mouseOk ? 2 : 0, tx[settings.mouseOk ? 2 : 0]); }
            if (!settings.mouseStatus.empty()) ImGui::TextDisabled("%s", settings.mouseStatus.c_str());
            Status(T("Aim-Taste", "Aim key"), settings.aimKeyDown ? 2 : 0, settings.aimKeyDown ? T("gedrückt", "held") : T("los", "idle"));
            EndCard();
            ImGui::EndTable();
        }
    }

    // ── Tab: Visuals ───────────────────────────────────────────
    inline void Tab1() {
        if (ImGui::BeginTable("##cols1", 2, ImGuiTableFlags_None)) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            BeginCard("##c1_0_0", T("Spieler-ESP", "Player ESP"));
            Check(T("ESP aktiv", "ESP enabled"), &b_esp);
            CheckColor("Box", &b_esp_box, b_esp_box_col);
            CheckColor("Skeleton", &b_esp_skel, b_esp_skel_col);
            Check(T("Kopfkreis", "Head circle"), &b_head_circle);
            CheckColor("Name", &b_esp_name, b_esp_name_col);
            CheckColor(T("Distanz", "Distance"), &b_esp_dist, b_esp_dist_col);
            CheckColor("Health-Bar", &b_esp_health, b_esp_health_col);
            CheckColor("Snaplines", &b_esp_snap, b_esp_snap_col);
            CheckColor(T("Boden-Ring", "Ground ring"), &b_visring, b_visring_col);
            Check(T("Off-Screen-Pfeile", "Off-screen arrows"), &b_offscreen);
            Check(T("Gegner-Zähler", "Enemy counter"), &b_enemy_count);
            EndCard();
            BeginCard("##c1_0_1", T("Spielergruppen", "Player groups"));
            CheckColor("Cops", &b_esp_cops, b_esp_cops_col);
            CheckColor("Robber", &b_esp_robbers, b_esp_robbers_col);
            CheckColor(T("Zivilisten", "Civilians"), &b_esp_civs, b_esp_civs_col);
            Check(T("Teammates ausblenden", "Hide teammates"), &b_hide_team,
                  T("Blendet Party- und Clanmitglieder im ESP aus.", "Hides party and clan members in the ESP."));
            EndCard();
            BeginCard("##c1_0_2", T("Zusatzinfos", "Extra info"));
            CheckColor(T("Rolle", "Role"), &b_esp_role, b_esp_role_col);
            CheckColor(T("Statuszeichen [KD] [KO] [V]", "Status tags [KD] [KO] [V]"), &b_esp_wanted, b_esp_wanted_col);
            CheckColor(T("Waffenname", "Weapon name"), &b_weapon_label, col_weapon);
            Check(T("Waffen-Icon", "Weapon icon"), &b_weapon_icon);
            CheckColor(T("Schießt", "Firing"), &b_show_firing, col_firing);
            CheckColor(T("Lädt nach", "Reloading"), &b_show_reload, col_reload);
            CheckColor(T("Rüstung", "Armor"), &b_show_armor, col_armor);
            CheckColor(T("Ausdauer", "Stamina"), &b_show_stamina, col_stamina);
            Slider<int>(T("Textgröße", "Text size"), &i_role_font, 8, 24, "%d px");
            EndCard();
            ImGui::TableSetColumnIndex(1);
            DrawPlayerPreview(300.0f);
            BeginCard("##c1_1_0", T("Stil", "Style"));
            Label(T("Box-Stil", "Box style")); Segment("##i_box_style", &i_box_style, i_box_style_items, IM_ARRAYSIZE(i_box_style_items));
            Label(T("Skelett-Stil", "Skeleton style")); Segment("##i_skel_style", &i_skel_style, i_skel_style_items, IM_ARRAYSIZE(i_skel_style_items));
            Slider<float>(T("Box-Linienstärke", "Box line width"), &f_esp_thick, 0.5f, 4.0f, "%.1f px");
            Slider<float>(T("Skeleton-Dicke", "Skeleton thickness"), &f_skel_thick, 0.5f, 5.0f, "%.1f px");
            Slider<float>(T("Kopfpunkt-Größe", "Head dot size"), &f_head_dot, 0.0f, 8.0f, "%.1f px");
            Slider<float>(T("Deckkraft verdeckter Gegner", "Hidden enemy opacity"), &f_hidden_alpha, 0.05f, 1.0f, "%.2f");
            Check(T("Box-Farbe nach HP", "Box color by HP"), &b_health_boxcol);
            Check(T("Clean-Farben", "Clean colors"), &b_clean_colors);
            Color(T("Sichtbar", "Visible"), col_visible);
            Color(T("Nicht sichtbar", "Not visible"), col_hidden);
            Color("Team", col_team);
            EndCard();
            BeginCard("##c1_1_fine", T("Distanz & Leistung", "Distance & performance"));
            Slider<int>(T("Render-Distanz", "Render distance"), &i_espdist, 0, 1000, "%d m");
            Slider<int>(T("Nur Text ab", "Text only beyond"), &i_detail_dist, 0, 400, "%d m");
            Check(T("Bewegung glätten", "Smooth motion"), &b_pose_smooth,
                  T("Mittelt die Pose über mehrere Lesevorgänge. Schnelle Gegner werden automatisch weniger geglättet.",
                    "Averages the pose across reads. Fast targets are smoothed less automatically."));
            if (b_pose_smooth) {
                Slider<float>(T("Glättung", "Smoothing"), &f_pose_alpha, 0.1f, 1.0f, "%.2f");
            }
            Check(T("Sparmodus (schwacher PC)", "Low-spec mode"), &b_low_spec);
            EndCard();
            BeginCard("##c1_1_1", T("Radar & Pfeile", "Radar & arrows"));
            Check("2D-Radar", &b_radar);
            if (b_radar) {
                Slider<int>(T("Radar-Größe", "Radar size"), &i_radar_size, 120, 400, "%d px");
                Slider<float>(T("Radar-Zoom", "Radar zoom"), &f_radar_zoom, 0.5f, 12.0f, "%.1f x");
                Check(T("Auf Spiel-Minimap legen", "Overlay the in-game minimap"), &b_radar_overlay,
                      T("Zeichnet nur die Gegnerpunkte, ohne Fenster und Kartenbild, genau über die Minimap des Spiels. Größe, Zoom und Position so einstellen, dass die Punkte passen.",
                        "Draws only the enemy dots, with no window or map image, right over the game's own minimap. Set size, zoom and position until the dots line up."));
                if (b_radar_overlay) {
                    // Auto: Groesse, Lage und Zoom aus der Bildschirmgroesse abgeleitet.  Das ist
                    // eine Schaetzung fuer die Minimap oben links, kein Auslesen des Spiels --
                    // danach mit den Reglern und dem gelben Rahmen feinjustieren.
                    if (Button(T("Automatisch anpassen", "Auto fit"), 1)) {
                        const ImVec2 ds = ImGui::GetIO().DisplaySize;
                        const float h = ds.y > 0.f ? ds.y : 1080.f, w = ds.x > 0.f ? ds.x : 1920.f;
                        i_radar_size = std::clamp(static_cast<int>(h * 0.20f), 120, 400);
                        i_radar_x = static_cast<int>(w * 0.012f);
                        i_radar_y = static_cast<int>(h * 0.085f);
                        f_radar_zoom = 5.0f;
                        b_radar_rotate = true;
                        b_radar_guide = true;
                    }
                    Check(T("Ausrichtungsrahmen zeigen", "Show alignment frame"), &b_radar_guide);
                    Slider<int>(T("Position X", "Position X"), &i_radar_x, 0, 3840, "%d px");
                    Slider<int>(T("Position Y", "Position Y"), &i_radar_y, 0, 2160, "%d px");
                }
                Slider<float>(T("Deckkraft", "Opacity"), &f_radar_opacity, 0.2f, 1.0f, "%.2f");
                Check(T("Kartenbild als Hintergrund", "Map image background"), &b_radar_map);
                Check(T("Mit Blickrichtung drehen (Minimap)", "Rotate with view (minimap)"), &b_radar_rotate);
                Check(T("Karte automatisch wählen", "Pick map automatically"), &b_radar_auto);
                Check(T("Namen", "Names"), &b_radar_names);
                Check(T("Distanzen", "Distances"), &b_radar_dist);
                Check(T("Fahrzeuge", "Vehicles"), &b_radar_veh);
            }
            Label(T("Snapline-Ursprung", "Snapline origin")); { const char* it[] = { T("Unten", "Bottom"), T("Mitte", "Center"), T("Oben", "Top") }; Segment("##i_snap_origin", &i_snap_origin, it, IM_ARRAYSIZE(it)); }
            Slider<float>(T("Pfeil-Radius", "Arrow radius"), &f_offscreen_radius, 100.0f, 600.0f, "%.0f px");
            Color(T("Pfeil-Farbe", "Arrow color"), col_offscreen);
            EndCard();
            ImGui::EndTable();
        }
    }

    // ── Tab: World ESP ─────────────────────────────────────────
    inline void Tab2() {
        if (ImGui::BeginTable("##cols2", 2, ImGuiTableFlags_None)) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            BeginCard("##c2_0_0", T("World-ESP", "World ESP"));
            Check(T("World-ESP aktiv", "World ESP enabled"), &b_world);
            Slider<int>(T("Max. Distanz", "Max distance"), &i_world_dist, 10, 1000, "%d m");
            Check(T("Item-Namen", "Item names"), &b_world_names);
            Check(T("Distanz anzeigen", "Show distance"), &b_world_dist);
            Slider<int>(T("Textgröße", "Text size"), &i_world_font, 8, 20, "%d px");
            Check(T("Battle Mode (nur Spieler-ESP)", "Battle mode (player ESP only)"), &b_battle_mode,
                  T("Blendet World-ESP, Radar und Geld-HUD aus. Die Umschalttaste ist entfernt, sonst schaltete jeder Rechtsklick um.",
                    "Hides world ESP, radar and the money HUD. The toggle key is removed; otherwise every right click flipped it."));
            EndCard();

            BeginCard("##c2_0_2", "Fast Loot");
            Check(T("Inhalte sofort anzeigen", "Reveal contents instantly"), &b_instant_reveal,
                  T("Zeigt den kompletten Inhalt eines geoeffneten Containers, ohne die Aufdeck-Animation abzuwarten. Liest nur -- funktioniert auch ohne schreibfaehige DMA-Karte.",
                    "Shows a container's full contents without waiting for the reveal animation. Read-only, so it works without a write-capable DMA card."));
            // Die Rueckleseprobe laeuft im Reveal-Patch und beantwortet, ob die
            // Karte ueberhaupt schreiben kann -- davon haengen auch Memory Aim
            // und das Sofort-Aufdecken im Spiel ab.
            {
                const char* wt[] = { T("Nein - nur Lesen moeglich", "No - read-only card"),
                                     T("Ja", "Yes"),
                                     T("Wird beim Looten geprueft", "Checked while looting") };
                const int idx = (i_write_state == 0) ? 0 : (i_write_state == 1 ? 1 : 2);
                const int tone = (i_write_state == 0) ? 0 : (i_write_state == 1 ? 2 : 1);
                Status(T("DMA-Schreibzugriff", "DMA write access"), tone, wt[idx]);
            }
            Check(T("Sofort looten", "Instant loot"), &b_instant_loot,
                  T("Setzt den Fortschrittsbalken sofort auf fertig. Braucht eine DMA-Karte mit Schreibzugriff.",
                    "Pins the interaction progress to done. Requires a DMA card with write access."));
            Check(T("Safes & Türen sofort öffnen", "Instant safe & door unlock"), &b_instant_unlock,
                  T("Entsperrt Safes und Türen in Reichweite ohne Wartezeit.",
                    "Unlocks safes and doors in range without the timer."));
            EndCard();
            BeginCard("##c2_0_1", T("Ausrüstung", "Equipment"));
            CheckColor(T("Waffen", "Weapons"), &b_w_weapons, b_w_weapons_col);
            CheckColor(T("Munition", "Ammo"), &b_w_ammo, b_w_ammo_col);
            CheckColor("Medkits", &b_w_medkit, b_w_medkit_col);
            CheckColor(T("Westen / Rüstung", "Vests / armor"), &b_w_armor, b_w_armor_col);
            CheckColor(T("Schlüssel & Keycards", "Keys & keycards"), &b_w_keys, b_w_keys_col);
            CheckColor(T("Werkzeug / Dietriche", "Tools / lockpicks"), &b_w_tools, b_w_tools_col);
            EndCard();
            ImGui::TableSetColumnIndex(1);
            BeginCard("##c2_1_0", T("Beute & Geld", "Loot & cash"));
            CheckColor(T("Bargeld", "Cash"), &b_w_cash, b_w_cash_col);
            CheckColor(T("Goldbarren", "Gold bars"), &b_w_gold, b_w_gold_col);
            CheckColor(T("Schmuck", "Jewelry"), &b_w_jewelry, b_w_jewelry_col);
            CheckColor(T("Beutesäcke", "Loot bags"), &b_w_loot_bag, b_w_loot_bag_col);
            CheckColor(T("Tresore", "Safes"), &b_w_safe, b_w_safe_col);
            CheckColor(T("Geldautomaten", "ATMs"), &b_w_atm, b_w_atm_col);
            CheckColor(T("Kassen", "Registers"), &b_w_register, b_w_register_col);
            EndCard();
            BeginCard("##c2_1_1", T("Fahrzeuge & Objekte", "Vehicles & objects"));
            CheckColor(T("Fahrzeuge", "Vehicles"), &b_w_vehicles, b_w_vehicles_col);
            CheckColor(T("Polizeifahrzeuge", "Police vehicles"), &b_w_police_cars, b_w_police_cars_col);
            CheckColor(T("Lieferungen", "Deliveries"), &b_w_delivery, b_w_delivery_col);
            CheckColor(T("Türen", "Doors"), &b_w_doors, b_w_doors_col);
            CheckColor(T("Kameras", "Cameras"), &b_w_cameras, b_w_cameras_col);
            CheckColor(T("Alarmanlagen", "Alarms"), &b_w_alarms, b_w_alarms_col);
            EndCard();
            ImGui::EndTable();
        }
    }

    // ── Tab: System (DMA, Overlay, Device, Config) ────────────
    inline void Tab3(crown::EspSettings& settings, bool dmaError) {
        static int lastDmaDevice = -1;
        static int lastProfile = 0;
        if (ImGui::BeginTable("##cols3", 2, ImGuiTableFlags_None)) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            BeginCard("##c4_0_0", T("DMA-Verbindung", "DMA connection"));
            { const char* tx[] = { T("Getrennt", "Disconnected"), T("Verbindet…", "Connecting…"), T("Verbunden", "Connected") }; Status("DMA Status", i_dma_state, tx[i_dma_state < 0 ? 0 : (i_dma_state > 2 ? 2 : i_dma_state)]); }
            { const char* it[] = { T("Automatisch", "Automatic"), "Captain DMA", "Screamer", "LeetDMA", T("Sonstiges", "Other") }; Combo(T("FPGA-Gerät", "FPGA device"), &i_dma_device, it, IM_ARRAYSIZE(it)); }
            if (i_dma_device != lastDmaDevice) {
                lastDmaDevice = i_dma_device;
                settings.requestDevice.clear();
                if (i_dma_device == 1 || i_dma_device == 2) settings.requestDevice = "fpga";
                else if (i_dma_device == 3) settings.requestDevice = "usb3380";
            }
            Check("Auto-Reconnect", &b_dma_autoreconnect, T("Verbindet automatisch neu, wenn sie abbricht", "Reconnects automatically when it drops"));
            Slider<int>(T("Reconnect-Intervall", "Reconnect interval"), &i_dma_retry, 1, 30, "%d s");
            Slider<int>("Update-Rate", &i_dma_rate, 30, 500, "%d Hz");
            if (Button(T("DMA neu verbinden", "Reconnect DMA"), 1)) { settings.requestDmaReconnect = true; }
            EndCard();
            BeginCard("##c4_1_0", T("Aim-Device", "Aim device"));
            { const char* tx[] = { T("Nicht gefunden", "Not found"), T("Verbindet…", "Connecting…"), T("Verbunden", "Connected") }; Status("Device Status", i_aimdev_state, tx[i_aimdev_state < 0 ? 0 : (i_aimdev_state > 2 ? 2 : i_aimdev_state)]); }
            { const char* it[] = { T("Auto (erkennen)", "Auto (detect)"), "KMBox B+", "KMBox Net", "Makcu", T("Keins", "None"), "Makcu Controller-FW" };
              Combo("Aim Device", &i_aimdev, it, IM_ARRAYSIZE(it),
                    T("Makcu Controller-FW: Makcu mit der Controller-Firmware (km.move wird zum rechten Stick). Controller in den Makcu stecken, Aim-Modus auf Hardware.",
                      "Makcu Controller-FW: Makcu with the controller firmware (km.move becomes the right stick). Plug the controller into the Makcu and set aim mode to Hardware.")); }
            Input(T("COM-Port / IP", "COM port / IP"), s_aimdev_port, sizeof(s_aimdev_port));
            if (i_aimdev != 5)
                Combo("Baudrate", &i_aimdev_baud, i_aimdev_baud_items, IM_ARRAYSIZE(i_aimdev_baud_items));
            if (!settings.mouseOk && !settings.mouseStatus.empty())
                ImGui::TextColored(ImVec4(0.96f, 0.45f, 0.40f, 1.0f), "%s", settings.mouseStatus.c_str());
            if (Button(T("Device verbinden", "Connect device"))) { settings.mouseReconnect = true; }
            EndCard();
            BeginCard("##c4_1_1", T("Spiel-Auflösung", "Game resolution"));
            Combo(T("Auflösung", "Resolution"), &i_game_res, i_game_res_items, IM_ARRAYSIZE(i_game_res_items));
            Check(T("FOV aus dem Spiel", "FOV from the game"), &b_use_game_fov);
            Slider<int>("In-Game FOV", &i_game_fov, 30, 120, "%d °");
            EndCard();
            BeginCard("##c5_0_0", T("Profil & Config", "Profile & config"));
            Combo("Profil", &i_profile, i_profile_items, IM_ARRAYSIZE(i_profile_items));
            if (i_profile != lastProfile) { lastProfile = i_profile; ApplyProfile(i_profile); }
            Input(T("Config-Name", "Config name"), s_cfgname, sizeof(s_cfgname));
            if (Button(T("Config speichern", "Save config"), 1)) { SaveConfig(); }
            if (Button(T("Config laden", "Load config"))) { LoadConfig(); }
            ImGui::TextDisabled("%s", "Zintix · Rob Run");
            ImGui::TextDisabled("Build %s", ZX_BUILD_ID);
            if (Button("Unload", 2)) { settings.requestUnload = true; }
            EndCard();
            ImGui::TableSetColumnIndex(1);
            BeginCard("##c4_0_1", "Overlay");
            Combo(T("Bildschirm", "Monitor"), &i_overlay_monitor, i_monitor_items, i_monitor_count);
            Label(T("Overlay-Modus", "Overlay mode")); { const char* it[] = { "Fuser", "2. Monitor", T("Fenster", "Window") }; Segment("##i_overlay_mode", &i_overlay_mode, it, IM_ARRAYSIZE(it)); }
            Slider<int>("Overlay FPS", &i_fps, 30, 360, "%d");
            Check("VSync", &b_vsync);
            Check("Streamproof", &b_overlay_streamproof);
            EndCard();
            BeginCard("##c3_0_0", T("Oberfläche", "Interface"));
            Keybind(T("Menü-Taste", "Menu key"), &key_menu);
            Keybind(T("Panic-Taste (alles an/aus)", "Panic key (toggle all)"), &key_panic);
            Check("Watermark", &b_watermark);
            Check(T("FPS-Anzeige", "FPS counter"), &b_show_fps);
            Combo(T("Sprache", "Language"), &i_lang, i_lang_items, IM_ARRAYSIZE(i_lang_items));
            { static int lastTheme = -1;
              Combo(T("Akzentfarbe", "Accent color"), &i_theme, i_theme_items, IM_ARRAYSIZE(i_theme_items));
              if (i_theme != lastTheme) { lastTheme = i_theme; ApplyStyle(); } }
            EndCard();
            BeginCard("##c4_1_2", T("Web-Menü", "Web menu"));
            { const int ws = !b_web_enable ? 0 : (web_connected.load() ? 2 : 1);
              Status("Status", ws, web_status); }
            Check(T("Web-Menü aktiv", "Web menu on"), &b_web_enable,
                  T("Steuert die Settings live über den Cloudflare Worker (PC/Handy)",
                    "Controls settings live via the Cloudflare worker (PC/phone)"));
            Input("URL", b_web_url, sizeof(b_web_url));
            Input("Token", b_web_token, sizeof(b_web_token));
            EndCard();
            ImGui::EndTable();
        }
        (void)dmaError;
    }

    // ── Menü ────────────────────────────────────────────────────
    void ApplyDefaults(crown::EspSettings& settings) {
        // Auto-load last config on startup (file "zintix_configs\config.cfg").
        LoadConfig();
        // After the load, not before: the monitor clamp has to see the value
        // that came out of the file, otherwise a config written on a two-screen
        // machine keeps pointing at a monitor that is no longer there.
        EnsureMonitors();
        // Aus einer aelteren Datei kann hier noch die entfallene 9600 stehen.
        if (i_aimdev_baud < 0 || i_aimdev_baud > 1) i_aimdev_baud = 0;
        if (i_aim_mode < 0 || i_aim_mode > 1) i_aim_mode = 1;
        if (i_silent_bt < 0 || i_silent_bt > 400) i_silent_bt = 0;
        if (i_silent_miss < 0 || i_silent_miss > 100) i_silent_miss = 0;
        if (i_aimkey < 0 || i_aimkey >= IM_ARRAYSIZE(i_aimkey_items)) i_aimkey = 0;
        if (i_aimdev < 0 || i_aimdev >= IM_ARRAYSIZE(i_aimdev_items)) i_aimdev = 0;
        if (i_box_style < 0 || i_box_style > 1) i_box_style = 1;
        if (i_skel_style < 0 || i_skel_style > 1) i_skel_style = 1;
        if (i_detail_dist < 0 || i_detail_dist > 400) i_detail_dist = 120;
        if (i_aim_fov < 5) i_aim_fov = 5;
        ApplyTo(settings, crown::Snapshot{}, false);
        settings.mouseReconnect = true;
    }

    // ── Kopfzeile: Logo-Badge, Wortmarke, Tab-Pillen, Sprache ───
    // ── Web-Menü-Sync: pollt den Worker und spiegelt die Settings ───
    // Der Poller schreibt direkt die Menü-Variablen (b_*/i_*), damit In-Game-
    // Menü und Web dieselbe Quelle teilen -> echte Zwei-Wege-Synchronisation.
    inline bool WebFindBool(const std::string& s, const char* key, bool& out) {
        const std::string pat = std::string("\"") + key + "\"";
        size_t p = s.find(pat); if (p == std::string::npos) return false;
        p = s.find(':', p + pat.size()); if (p == std::string::npos) return false;
        ++p; while (p < s.size() && s[p] == ' ') ++p;
        if (s.compare(p, 4, "true") == 0) { out = true; return true; }
        if (s.compare(p, 5, "false") == 0) { out = false; return true; }
        return false;
    }
    inline bool WebFindInt(const std::string& s, const char* key, long& out) {
        const std::string pat = std::string("\"") + key + "\"";
        size_t p = s.find(pat); if (p == std::string::npos) return false;
        p = s.find(':', p + pat.size()); if (p == std::string::npos) return false;
        ++p; while (p < s.size() && s[p] == ' ') ++p;
        bool neg = false; if (p < s.size() && s[p] == '-') { neg = true; ++p; }
        if (p >= s.size() || !isdigit((unsigned char)s[p])) return false;
        long v = 0; while (p < s.size() && isdigit((unsigned char)s[p])) { v = v * 10 + (s[p] - '0'); ++p; }
        out = neg ? -v : v; return true;
    }
    // Server-Daten -> Menü-Variablen.
    inline void WebApply(const std::string& body) {
        bool b; long n;
        if (WebFindBool(body, "esp", b))            b_esp = b;
        if (WebFindBool(body, "box", b))            b_esp_box = b;
        if (WebFindBool(body, "skeleton", b))       b_esp_skel = b;
        if (WebFindBool(body, "name", b))           b_esp_name = b;
        if (WebFindBool(body, "distance", b))       b_esp_dist = b;
        if (WebFindBool(body, "health", b))         b_esp_health = b;
        if (WebFindBool(body, "textGlow", b))       b_text_glow = b;
        if (WebFindBool(body, "skeletonGlow", b))   b_skel_glow = b;
        if (WebFindBool(body, "cleanColors", b))    b_clean_colors = b;
        if (WebFindBool(body, "enemyCounter", b))   b_enemy_count = b;
        if (WebFindBool(body, "offscreenArrows", b))b_offscreen = b;
        if (WebFindInt(body, "maxDistance", n))     i_espdist = (int)n;
        if (WebFindBool(body, "aim", b))            b_aimbot = b;
        if (WebFindBool(body, "silent", b))         b_silent = b;
        if (WebFindInt(body, "fov", n))             i_aim_fov = (int)n;
        if (WebFindInt(body, "smooth", n))          i_smooth = (int)n;
    }
    // Menü-Variablen -> Kurzfassung zum Vergleich (lokale Änderung erkennen).
    inline std::string WebSnapshot() {
        char b[256];
        snprintf(b, sizeof(b), "%d%d%d%d%d%d%d%d%d%d%d|%d|%d%d|%d|%d",
            b_esp, b_esp_box, b_esp_skel, b_esp_name, b_esp_dist, b_esp_health,
            b_text_glow, b_skel_glow, b_clean_colors, b_enemy_count, b_offscreen,
            i_espdist, b_aimbot, b_silent, i_aim_fov, i_smooth);
        return b;
    }
    // Menü-Variablen -> JSON-Body für PUT.
    inline std::string WebBuildBody() {
        auto B = [](bool v) { return v ? "true" : "false"; };
        char b[600];
        snprintf(b, sizeof(b),
            "{\"by\":\"cheat\",\"data\":{\"esp\":%s,\"box\":%s,\"skeleton\":%s,\"name\":%s,"
            "\"distance\":%s,\"health\":%s,\"textGlow\":%s,\"skeletonGlow\":%s,\"cleanColors\":%s,"
            "\"enemyCounter\":%s,\"offscreenArrows\":%s,\"maxDistance\":%d,\"aim\":%s,\"silent\":%s,"
            "\"fov\":%d,\"smooth\":%d}}",
            B(b_esp), B(b_esp_box), B(b_esp_skel), B(b_esp_name), B(b_esp_dist), B(b_esp_health),
            B(b_text_glow), B(b_skel_glow), B(b_clean_colors), B(b_enemy_count), B(b_offscreen),
            i_espdist, B(b_aimbot), B(b_silent), i_aim_fov, i_smooth);
        return b;
    }
    inline std::atomic<bool> web_stop{ false };
    inline std::thread web_thread;
    inline void WebLoop() {
        long lastRev = -1; std::string lastData; bool needInit = true;
        while (!web_stop.load(std::memory_order_relaxed)) {
            if (!b_web_enable || b_web_url[0] == 0 || b_web_token[0] == 0) {
                web_connected = false; web_status = "aus"; needInit = true; lastRev = -1;
                for (int i = 0; i < 10 && !web_stop.load(std::memory_order_relaxed); ++i) Sleep(100);
                continue;
            }
            std::string url = b_web_url, tok = b_web_token, body;
            while (!url.empty() && url.back() == '/') url.pop_back();
            int st = 0;
            if (needInit) {
                // Beim Verbinden den lokalen Stand hochladen (Web zeigt dann das Spiel).
                if (web::Request("PUT", url + "/api/config", tok, WebBuildBody(), body, st) && st == 200) {
                    long r; if (WebFindInt(body, "rev", r)) lastRev = r;
                    lastData = WebSnapshot(); needInit = false;
                    web_connected = true; web_status = "verbunden";
                } else { web_connected = false; web_status = st == 401 ? "Token falsch" : "keine Verbindung"; }
            } else if (web::Request("GET", url + "/api/config", tok, "", body, st) && st == 200) {
                web_connected = true;
                long r = lastRev; WebFindInt(body, "rev", r);
                if (r != lastRev) {                 // Server hat sich geändert -> übernehmen
                    WebApply(body); lastRev = r; lastData = WebSnapshot(); web_status = "aktualisiert";
                } else {                            // lokale Änderung? -> hochladen
                    const std::string cur = WebSnapshot();
                    if (cur != lastData) {
                        std::string rb; int st2 = 0;
                        if (web::Request("PUT", url + "/api/config", tok, WebBuildBody(), rb, st2) && st2 == 200) {
                            long r2 = lastRev; WebFindInt(rb, "rev", r2); lastRev = r2; lastData = cur; web_status = "hochgeladen";
                        }
                    } else web_status = "verbunden";
                }
            } else { web_connected = false; web_status = st == 401 ? "Token falsch" : "keine Verbindung"; }
            for (int i = 0; i < 15 && !web_stop.load(std::memory_order_relaxed); ++i) Sleep(100);
        }
    }
    inline void WebStart() {
        if (!web_thread.joinable()) { web_stop = false; web_thread = std::thread(WebLoop); web_thread.detach(); }
    }

    inline void Header(const char* const tabs[], int tabCount, int* tab) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float badge = 34.0f;
        const ImVec2 p0 = ImGui::GetCursorScreenPos();

        // Feiner Akzent-Streifen an der Fenster-Oberkante -- rahmt das Menue
        // und wirkt hochwertiger.  Innerhalb der abgerundeten Ecken.
        {
            const ImVec2 wp = ImGui::GetWindowPos();
            const float ww = ImGui::GetWindowWidth();
            dl->AddRectFilledMultiColor(ImVec2(wp.x + 16.0f, wp.y), ImVec2(wp.x + ww - 16.0f, wp.y + 2.5f),
                Acc(0.0f), Acc(0.85f), Acc(0.85f), Acc(0.0f));
        }

        // Logo-Badge "ZT" in Akzentfarbe, mit zartem Glanz von oben.
        dl->AddRectFilled(p0, ImVec2(p0.x + badge, p0.y + badge), Acc(1.0f), 9.0f);
        dl->AddRectFilledMultiColor(p0, ImVec2(p0.x + badge, p0.y + badge),
            IM_COL32(255, 255, 255, 45), IM_COL32(255, 255, 255, 0),
            IM_COL32(255, 255, 255, 0), IM_COL32(255, 255, 255, 22));
        ImFont* bf = font::inter_bold ? font::inter_bold : ImGui::GetFont();
        const ImVec2 ms = bf->CalcTextSizeA(bf->FontSize, FLT_MAX, 0.0f, "ZT");
        dl->AddText(bf, bf->FontSize, ImVec2(p0.x + (badge - ms.x) * 0.5f, p0.y + (badge - bf->FontSize) * 0.5f), ColCheck, "ZT");

        // Wortmarke + kleine Akzent-Tagline.
        ImFont* wf = font::inter_medium_big ? font::inter_medium_big : ImGui::GetFont();
        const float tx = p0.x + badge + 12.0f;
        dl->AddText(wf, wf->FontSize, ImVec2(tx, p0.y - 2.0f), IM_COL32(237, 244, 252, 255), "ZINTIX");
        dl->AddText(ImVec2(tx + 2.0f, p0.y + badge - 14.0f), Acc(0.85f), "ROB RUN");

        // Sprache rechts, vertikal auf Badge-Hoehe zentriert.
        ImGui::Dummy(ImVec2(0.0f, badge));
        ImGui::SameLine(ImGui::GetWindowWidth() - 92.0f);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (badge - ImGui::GetFrameHeight()) * 0.5f);
        if (LangButton("DE", g_lang == 0)) i_lang = 0;
        ImGui::SameLine(0.0f, 4.0f); if (LangButton("EN", g_lang == 1)) i_lang = 1;

        // Tab-Pillen.
        ImGui::Dummy(ImVec2(0.0f, 10.0f));
        for (int i = 0; i < tabCount; i++) { if (i) ImGui::SameLine(0.0f, 6.0f); if (TabButton(tabs[i], *tab == i)) *tab = i; }

        // Trennlinie als weicher Akzent-Verlauf statt harter Separator.
        ImGui::Dummy(ImVec2(0.0f, 6.0f));
        const ImVec2 lp = ImGui::GetCursorScreenPos();
        const float lw = ImGui::GetContentRegionAvail().x;
        dl->AddRectFilledMultiColor(lp, ImVec2(lp.x + lw, lp.y + 1.5f),
            Acc(0.0f), Acc(0.55f), Acc(0.55f), Acc(0.0f));
        ImGui::Dummy(ImVec2(0.0f, 8.0f));
    }
    // Abschnittstitel mit Akzent-Balken statt skaliertem Text.
    inline void SectionTitle(const char* text) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 p = ImGui::GetCursorScreenPos();
        ImFont* f = font::inter_medium_big ? font::inter_medium_big : ImGui::GetFont();
        const float fs = f->FontSize;
        dl->AddRectFilled(ImVec2(p.x, p.y + 1.0f), ImVec2(p.x + 3.0f, p.y + fs - 1.0f), Acc(1.0f), 2.0f);
        dl->AddText(f, fs, ImVec2(p.x + 12.0f, p.y), IM_COL32(237, 244, 252, 255), text);
        ImGui::Dummy(ImVec2(0.0f, fs + 6.0f));
    }

    void Render(crown::EspSettings& settings, const crown::Snapshot& snapshot, bool dmaError) {
        static int tab = 0;
        static bool webStarted = false;
        if (!webStarted) { webStarted = true; WebStart(); }
        g_lang = i_lang;
        const char* const tabs[] = { "Aimbot", "Visuals", T("World-ESP", "World ESP"), "System" };
        ImGui::SetNextWindowSize(ImVec2(1000.0f, 620.0f), ImGuiCond_FirstUseEver);
        ImGui::Begin("Zintix", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar);
        Header(tabs, IM_ARRAYSIZE(tabs), &tab);
        ImGui::BeginChild("##content", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None);
        SectionTitle(tabs[tab]);
        switch (tab) {
            case 0: Tab0(settings); break;
            case 1: Tab1(); break;
            case 2: Tab2(); break;
            case 3: Tab3(settings, dmaError); break;
        }
        ImGui::EndChild();
        ImGui::End();

        ApplyTo(settings, snapshot, dmaError);

        // Auto-save every 30 seconds so settings persist across restarts.
        {
            static ULONGLONG lastAutoSave = 0;
            const ULONGLONG now = GetTickCount64();
            if (now - lastAutoSave >= 30000) {
                lastAutoSave = now;
                SaveConfig();
            }
        }
    }

}  // namespace zx