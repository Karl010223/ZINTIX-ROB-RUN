#include "pch.h"
#include <fstream>
#include <commdlg.h>

#pragma comment(lib, "comdlg32.lib")
#include "VeoxMenu.h"
#include "ConfigInstance.h"
#include "ConfigFile.h"
#include "RobRunReader.h"
#include "RobRunMemory.h"
#include "Il2Cpp.h"
#include "DeviceSession.h"
#include "InputManager.h"
#include "../Aim/AimController.h"
#include "../Overlay/Overlay.h"
#include "../Esp/Radar.h"
#include "../Esp/WebRadar.h"
#include "../Esp/IconSprites.h"
#include "../Overlay/Backdrop.h"
#include "imgui_internal.h"
#include "imgui_settings.h"
#include "font.h"
#include "textures.h"
#include <d3d11.h>
#include <wincodec.h>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <cmath>
#include <cfloat>
#include <algorithm>
#include <map>
#include <string>
#include <filesystem>
#include <vector>

extern void RequestReattach();

// ---------------------------------------------------------------------------
// ROB RUN menu.
//
// The window is fully custom drawn: the chrome, cards, toggles, sliders and
// combos are all painted with the draw list so the look does not depend on the
// stock ImGui style. Purple accent on near-black, thin borders, animated
// hover/selection states and a fade+slide page transition.
// ---------------------------------------------------------------------------
namespace VeoxMenu {
namespace {

// ---- palette --------------------------------------------------------------
const ImVec4 kAccent = ImVec4(47 / 255.f, 155 / 255.f, 255 / 255.f, 1.f);
const ImVec4 kAccentBright = ImVec4(110 / 255.f, 190 / 255.f, 255 / 255.f, 1.f);

// Mutable so the High Contrast Menu setting can swap the whole surface at
// runtime. ApplyPalette() resets them every frame.
ImVec4 kBgTop = ImVec4(7 / 255.f, 13 / 255.f, 26 / 255.f, 1.f);
ImVec4 kBgBottom = ImVec4(4 / 255.f, 8 / 255.f, 16 / 255.f, 1.f);
ImVec4 kCard = ImVec4(15 / 255.f, 26 / 255.f, 44 / 255.f, 0.94f);
ImVec4 kCardTop = ImVec4(21 / 255.f, 34 / 255.f, 56 / 255.f, 1.f);
ImVec4 kPopup = ImVec4(15 / 255.f, 26 / 255.f, 44 / 255.f, 1.f);
// The sidebar and its page buttons reuse the card surface, so the nav and the
// page cards read as one continuous sheet (most visible in High Contrast).
ImVec4 kNav = ImVec4(15 / 255.f, 26 / 255.f, 44 / 255.f, 0.94f);
ImVec4 kNavActive = ImVec4(21 / 255.f, 34 / 255.f, 56 / 255.f, 1.f);
ImVec4 kStroke = ImVec4(1.f, 1.f, 1.f, 0.07f);
ImVec4 kTrack = ImVec4(1.f, 1.f, 1.f, 0.09f);
ImVec4 kText = ImVec4(195 / 255.f, 212 / 255.f, 234 / 255.f, 1.f);
ImVec4 kTextDim = ImVec4(127 / 255.f, 147 / 255.f, 173 / 255.f, 1.f);
ImVec4 kTextFaint = ImVec4(85 / 255.f, 100 / 255.f, 122 / 255.f, 1.f);

bool g_highContrast = false;

// ---- selectable fonts ----------------------------------------------------
struct FontEntry { const char* name; ImFont* ptr; };
constexpr int kFontCount = 7;
FontEntry g_fonts[kFontCount] = {
	{ "Maven Pro",  nullptr },
	{ "Atkinson",   nullptr },
	{ "Arial",      nullptr },
	{ "Segoe UI",   nullptr },
	{ "Consolas",   nullptr },
	{ "Tahoma",     nullptr },
	{ "Verdana",    nullptr },
};
int g_fontIndex = 0;

static void ApplySelectedFont()
{
	if (g_fonts[g_fontIndex].ptr)
		ImGui::GetIO().FontDefault = g_fonts[g_fontIndex].ptr;
	ConfigInstance.Overlay.FontName = g_fonts[g_fontIndex].name;
}

void ApplyPalette()
{
	if (g_highContrast)
	{
		kBgTop = ImVec4(55 / 255.f, 50 / 255.f, 72 / 255.f, 1.f);
		kBgBottom = kBgTop;
		kCard = ImVec4(62 / 255.f, 56 / 255.f, 80 / 255.f, 1.f);
		kCardTop = ImVec4(72 / 255.f, 65 / 255.f, 92 / 255.f, 1.f);
		kPopup = kCard;
		kStroke = ImVec4(1.f, 1.f, 1.f, 0.25f);
		kTrack = ImVec4(1.f, 1.f, 1.f, 0.30f);
		kText = ImVec4(1.f, 1.f, 1.f, 1.f);
		kTextDim = ImVec4(0.86f, 0.84f, 0.92f, 1.f);
		kTextFaint = ImVec4(0.69f, 0.67f, 0.76f, 1.f);
	}
	else
	{
		kBgTop = ImVec4(7 / 255.f, 13 / 255.f, 26 / 255.f, 1.f);
		kBgBottom = ImVec4(4 / 255.f, 8 / 255.f, 16 / 255.f, 1.f);
		kCard = ImVec4(15 / 255.f, 26 / 255.f, 44 / 255.f, 0.94f);
		kCardTop = ImVec4(21 / 255.f, 34 / 255.f, 56 / 255.f, 1.f);
		kPopup = ImVec4(15 / 255.f, 26 / 255.f, 44 / 255.f, 1.f);
		kStroke = ImVec4(1.f, 1.f, 1.f, 0.07f);
		kTrack = ImVec4(1.f, 1.f, 1.f, 0.09f);
		kText = ImVec4(195 / 255.f, 212 / 255.f, 234 / 255.f, 1.f);
		kTextDim = ImVec4(127 / 255.f, 147 / 255.f, 173 / 255.f, 1.f);
		kTextFaint = ImVec4(85 / 255.f, 100 / 255.f, 122 / 255.f, 1.f);
	}

	// Sidebar always shares the card surface; the active page button takes the
	// card header tone so it looks like the top of the page it opens.
	kNav = kCard;
	kNavActive = kCardTop;
}

const char* kPageNames[] = { "Visuals", "Radar", "Loot Filter", "Aim", "Server", "Misc", "Settings" };
constexpr int kPageCount = IM_ARRAYSIZE(kPageNames);

ID3D11ShaderResourceView* g_icon[kPageCount] = {};

// ---- texture loading ------------------------------------------------------
ID3D11ShaderResourceView* LoadTextureFromMemory(const unsigned char* data, size_t size)
{
	ID3D11Device* device = Overlay::GetDevice();
	if (!device || !data || size == 0) return nullptr;

	IWICImagingFactory* factory = nullptr;
	IWICStream* stream = nullptr;
	IWICBitmapDecoder* decoder = nullptr;
	IWICBitmapFrameDecode* frame = nullptr;
	IWICFormatConverter* converter = nullptr;
	ID3D11Texture2D* texture = nullptr;
	ID3D11ShaderResourceView* view = nullptr;

	HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
		IID_PPV_ARGS(&factory));
	if (SUCCEEDED(hr)) hr = factory->CreateStream(&stream);
	if (SUCCEEDED(hr)) hr = stream->InitializeFromMemory(const_cast<BYTE*>(data), (DWORD)size);
	if (SUCCEEDED(hr)) hr = factory->CreateDecoderFromStream(stream, nullptr,
		WICDecodeMetadataCacheOnLoad, &decoder);
	if (SUCCEEDED(hr)) hr = decoder->GetFrame(0, &frame);
	if (SUCCEEDED(hr)) hr = factory->CreateFormatConverter(&converter);
	if (SUCCEEDED(hr)) hr = converter->Initialize(frame, GUID_WICPixelFormat32bppRGBA,
		WICBitmapDitherTypeNone, nullptr, 0.f, WICBitmapPaletteTypeMedianCut);

	UINT width = 0, height = 0;
	std::vector<BYTE> pixels;
	if (SUCCEEDED(hr)) hr = converter->GetSize(&width, &height);
	if (SUCCEEDED(hr) && width && height)
	{
		pixels.resize((size_t)width * height * 4);
		hr = converter->CopyPixels(nullptr, width * 4, (UINT)pixels.size(), pixels.data());
	}

	if (SUCCEEDED(hr))
	{
		D3D11_TEXTURE2D_DESC desc{};
		desc.Width = width;
		desc.Height = height;
		desc.MipLevels = 1;
		desc.ArraySize = 1;
		desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		desc.SampleDesc.Count = 1;
		desc.Usage = D3D11_USAGE_DEFAULT;
		desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

		D3D11_SUBRESOURCE_DATA sub{};
		sub.pSysMem = pixels.data();
		sub.SysMemPitch = width * 4;

		hr = device->CreateTexture2D(&desc, &sub, &texture);
	}

	if (SUCCEEDED(hr))
	{
		D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
		srv.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		srv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
		srv.Texture2D.MipLevels = 1;
		hr = device->CreateShaderResourceView(texture, &srv, &view);
	}

	if (texture) texture->Release();
	if (converter) converter->Release();
	if (frame) frame->Release();
	if (decoder) decoder->Release();
	if (stream) stream->Release();
	if (factory) factory->Release();

	return SUCCEEDED(hr) ? view : nullptr;
}

} // namespace

// ---------------------------------------------------------------------------
// Public entry points
// ---------------------------------------------------------------------------
void ApplyStyleColors()
{
	ImGuiStyle& style = ImGui::GetStyle();
	ImVec4* colors = style.Colors;
	colors[ImGuiCol_Text] = kText;
	colors[ImGuiCol_TextDisabled] = kTextFaint;
	colors[ImGuiCol_WindowBg] = kPopup;
	colors[ImGuiCol_ChildBg] = ImVec4(0, 0, 0, 0);
	colors[ImGuiCol_PopupBg] = kPopup;
	colors[ImGuiCol_Border] = ImVec4(1, 1, 1, g_highContrast ? 0.16f : 0.08f);
	colors[ImGuiCol_BorderShadow] = ImVec4(0, 0, 0, 0);
	colors[ImGuiCol_FrameBg] = ImVec4(1, 1, 1, g_highContrast ? 0.10f : 0.05f);
	colors[ImGuiCol_FrameBgHovered] = ImVec4(1, 1, 1, g_highContrast ? 0.14f : 0.08f);
	colors[ImGuiCol_FrameBgActive] = ImVec4(1, 1, 1, g_highContrast ? 0.18f : 0.10f);
	colors[ImGuiCol_TitleBg] = kPopup;
	colors[ImGuiCol_TitleBgActive] = kPopup;
	colors[ImGuiCol_TitleBgCollapsed] = kPopup;
	colors[ImGuiCol_MenuBarBg] = kPopup;
	colors[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
	colors[ImGuiCol_ScrollbarGrab] = ImVec4(1.f, 1.f, 1.f, g_highContrast ? 0.28f : 0.16f);
	colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.75f);
	colors[ImGuiCol_ScrollbarGrabActive] = kAccent;
	colors[ImGuiCol_CheckMark] = kAccentBright;
	colors[ImGuiCol_SliderGrab] = kAccent;
	colors[ImGuiCol_SliderGrabActive] = kAccentBright;
	colors[ImGuiCol_Button] = ImVec4(1, 1, 1, 0.06f);
	colors[ImGuiCol_ButtonHovered] = ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.35f);
	colors[ImGuiCol_ButtonActive] = ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.5f);
	colors[ImGuiCol_Header] = ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.22f);
	colors[ImGuiCol_HeaderHovered] = ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.32f);
	colors[ImGuiCol_HeaderActive] = ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.42f);
	colors[ImGuiCol_Separator] = ImVec4(1, 1, 1, 0.07f);
	colors[ImGuiCol_SeparatorHovered] = kAccent;
	colors[ImGuiCol_SeparatorActive] = kAccentBright;
	colors[ImGuiCol_ResizeGrip] = ImVec4(0, 0, 0, 0);
	colors[ImGuiCol_ResizeGripHovered] = kAccent;
	colors[ImGuiCol_ResizeGripActive] = kAccentBright;
	colors[ImGuiCol_Tab] = ImVec4(1, 1, 1, 0.05f);
	colors[ImGuiCol_TabHovered] = ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.3f);
	colors[ImGuiCol_TabSelected] = ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.35f);
	colors[ImGuiCol_TabDimmed] = ImVec4(1, 1, 1, 0.03f);
	colors[ImGuiCol_TabDimmedSelected] = ImVec4(1, 1, 1, 0.06f);
	colors[ImGuiCol_NavCursor] = kAccent;
	colors[ImGuiCol_ModalWindowDimBg] = ImVec4(0, 0, 0, 0.45f);
}

void Init()
{
	ImGuiIO& io = ImGui::GetIO();

	static ImWchar glyphRanges[] = { 0x0020, 0x00FF, 0x2000, 0x206F, 0xE000, 0xF8FF, 0 };

	ImFontConfig cfg;
	cfg.FontDataOwnedByAtlas = false;

	font::inter_medium_widget = io.Fonts->AddFontFromMemoryTTF(inter_medium, sizeof(inter_medium), 15.f, &cfg, glyphRanges);
	font::inter_medium_small = io.Fonts->AddFontFromMemoryTTF(inter_medium, sizeof(inter_medium), 13.f, &cfg, glyphRanges);
	font::inter_medium_big = io.Fonts->AddFontFromMemoryTTF(inter_bold, sizeof(inter_bold), 22.f, &cfg, glyphRanges);
	font::inter_bold = io.Fonts->AddFontFromMemoryTTF(inter_bold, sizeof(inter_bold), 16.f, &cfg, glyphRanges);
	font::icomoon = io.Fonts->AddFontFromMemoryTTF(icomoon, sizeof(icomoon), 17.f, &cfg, glyphRanges);
	font::icomoon_default = io.Fonts->AddFontFromMemoryTTF(icomoon, sizeof(icomoon), 20.f, &cfg, glyphRanges);

	if (font::inter_medium_widget)
		io.FontDefault = font::inter_medium_widget;

	// Load selectable fonts from files
	{
		wchar_t exePath[MAX_PATH]{};
		GetModuleFileNameW(nullptr, exePath, MAX_PATH);
		auto exeDir = std::filesystem::path(exePath).parent_path();
		struct { int idx; std::string path; } fontFiles[] = {
			{ 0, (exeDir / "fonts" / "MavenPro-Regular.ttf").string() },
			{ 1, (exeDir / "fonts" / "AtkinsonHyperlegible-Regular.ttf").string() },
			{ 2, "C:\\Windows\\Fonts\\arial.ttf" },
			{ 3, "C:\\Windows\\Fonts\\segoeui.ttf" },
			{ 4, "C:\\Windows\\Fonts\\consola.ttf" },
			{ 5, "C:\\Windows\\Fonts\\tahoma.ttf" },
			{ 6, "C:\\Windows\\Fonts\\verdana.ttf" },
		};
		for (auto& f : fontFiles)
		{
			if (std::filesystem::exists(f.path))
				g_fonts[f.idx].ptr = io.Fonts->AddFontFromFileTTF(f.path.c_str(), 15.f, nullptr, glyphRanges);
		}

		g_fontIndex = 0;
		for (int i = 0; i < kFontCount; i++)
		{
			if (ConfigInstance.Overlay.FontName == g_fonts[i].name && g_fonts[i].ptr)
			{
				g_fontIndex = i;
				break;
			}
		}
		ApplySelectedFont();
	}

	ImGuiStyle& style = ImGui::GetStyle();
	style.WindowRounding = 12.f;
	style.ChildRounding = 10.f;
	style.FrameRounding = 8.f;
	style.PopupRounding = 10.f;
	style.GrabRounding = 6.f;
	style.ScrollbarRounding = 6.f;
	style.TabRounding = 6.f;
	style.WindowBorderSize = 0.f;
	style.ChildBorderSize = 0.f;
	style.FrameBorderSize = 0.f;
	style.WindowPadding = ImVec2(0.f, 0.f);
	style.FramePadding = ImVec2(10.f, 6.f);
	style.ItemSpacing = ImVec2(0.f, 7.f);
	style.ItemInnerSpacing = ImVec2(6.f, 4.f);
	style.ScrollbarSize = 8.f;
	style.AntiAliasedLines = true;
	style.AntiAliasedFill = true;

	g_highContrast = ConfigInstance.Overlay.HighContrastMenu;
	ApplyPalette();
	ApplyStyleColors();

	CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
	g_icon[0] = LoadTextureFromMemory(visuals, sizeof(visuals));
	g_icon[1] = LoadTextureFromMemory(world, sizeof(world));
	g_icon[2] = LoadTextureFromMemory(world, sizeof(world));
	g_icon[3] = LoadTextureFromMemory(ragebot, sizeof(ragebot));
	g_icon[4] = LoadTextureFromMemory(world, sizeof(world));
	g_icon[5] = LoadTextureFromMemory(misc, sizeof(misc));
	g_icon[6] = LoadTextureFromMemory(settings, sizeof(settings));
}

} // namespace VeoxMenu
