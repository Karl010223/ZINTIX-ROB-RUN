#include "pch.h"
#include "PlayerEsp.h"
#include "ConfigInstance.h"
#include "RobRunReader.h"
#include "RobRunMemory.h"
#include "EspDraw.h"
#include "WeaponSprites.h"
#include "CharacterMesh.h"
#include "DebugLog.h"
#include "Diag.h"
#include "../ImGUI/imgui.h"
#include "../UI/imgui_settings.h"   // font::inter_bold
#include <cfloat>
#include <chrono>
#include <cmath>
#include <initializer_list>
#include <unordered_map>
#include <vector>

static CharacterMesh::Mesh g_charMesh;
static bool g_charMeshLoadAttempted = false;

static ImVec2 MeasureText(const char* text, float size)
{
	ImFont* font = ImGui::GetFont();
	if (!font) return ImGui::CalcTextSize(text);
	return font->CalcTextSizeA(size, FLT_MAX, 0.f, text);
}

// Vorhalt gegen die Pipeline-Latenz.
//
// Der Reader liest die Pose, veroeffentlicht einen Snapshot, und erst danach
// zeichnet dieser Thread ihn.  Beim Zeichnen ist der Snapshot typischerweise
// 10 bis 30 ms alt; bei Laufgeschwindigkeit sind das 5 bis 15 cm, und genau
// das sieht man als "das ESP haengt hinter dem Gegner".  Die Kameramatrix ist
// bereits frisch pro Frame, der verbleibende Fehler ist also die Eigenbewegung
// des Gegners seit der Abtastung.  Diese wird hier herausgerechnet: Position
// plus Geschwindigkeit mal Alter des Snapshots.
//
// Der Wert gilt jeweils fuer EINE Entity und wird von LeadScope gesetzt und
// beim Verlassen des Schleifendurchlaufs wieder geleert -- auch bei continue.
// Alles ausserhalb der Entity-Schleife zeichnet damit unveraendert.
static thread_local Vector3 g_lead{};

struct LeadScope
{
	explicit LeadScope(const Vector3& v) { g_lead = v; }
	~LeadScope() { g_lead = Vector3{}; }
	LeadScope(const LeadScope&) = delete;
	LeadScope& operator=(const LeadScope&) = delete;
};

// Pro Gegner gefuehrte, sanft nachgefuehrte Position.  Die Rohpositionen
// kommen in Snapshots und springen beim Eintreffen; damit die Darstellung
// sauber gleitet, zieht die gezeichnete Position ueber ein paar Frames an
// die neue Messung heran, statt hart umzuspringen.  Das Ergebnis wird als
// Offset in den LeadScope gegeben, wirkt also gleich auf Box, Skelett und
// Kopfkreis.  Grosse Spruenge (Teleport/Respawn/Neuerfassung) werden hart
// gesetzt, damit nichts ueber die Karte schleift.
struct SmoothState {
	Vector3 pos{}; std::uint64_t us = 0; std::uint64_t ms = 0; std::uint32_t frame = 0; bool init = false;
	// Letzte vollstaendigste Pose als Versatz zur Spielerposition.  Damit
	// laesst sich ein Skelett ergaenzen, wenn der Leser gerade nur einen Teil
	// der Gelenke liefert (halbes Skelett) oder kurz gar keine.
	Vector3 poseOff[16]{}; std::uint32_t poseMask = 0; int poseN = 0; std::uint64_t poseMs = 0;
	// Darstellung (nur Overlay-Thread): frameunabhaengig geglaettet, damit
	// Box, Einblendung und Lebensbalken nicht von Pose-Details springen.
	float dtMs = 16.f;                 // Zeit seit dem letzten gezeichneten Frame
	float alpha = 0.f;                 // Einblenden / Sichtbar-Verdeckt-Uebergang
	bool  boxInit = false;
	float boxHalfW = 0.f, boxHalfH = 0.f;  // geglaettete Boxgroesse (Pixel)
	float hpShown = -1.f;              // angezeigter Lebensanteil, <0 = unbekannt
	// Geglättete Gelenk-/Segmentversaetze relativ zur Spielerposition.  Die
	// Snapshots kommen alle 15-30 ms; ohne Glaettung steht jedes Gelenk bis zum
	// naechsten Snapshot still und springt dann (wackeliges Skelett).
	Vector3 jSm[16]{}; std::uint32_t jSmMask = 0; std::uint64_t jSmMs = 0;
	std::vector<Vector3> segSm; std::uint64_t segSmMs = 0;
};

// Zeitkonstanten-Glaettung, unabhaengig von der Framerate.
static inline float SmoothStep(float dtMs, float tauMs)
{
	return 1.0f - std::exp(-std::max(dtMs, 0.f) / tauMs);
}
// Hochaufloesende Uhr.  GetTickCount64 tickt nur alle ~15.6 ms: Snapshot-Alter
// und Frame-Zeit waren damit gestuft, der Vorhalt sprang um bis zu
// Geschwindigkeit * 15 ms (bei 30 m/s im Auto fast ein halber Meter) und die
// Glaettung stand in Frames mit dt = 0 still.
static inline std::uint64_t SteadyUs()
{
	return (std::uint64_t)std::chrono::duration_cast<std::chrono::microseconds>(
		std::chrono::steady_clock::now().time_since_epoch()).count();
}
static std::unordered_map<std::int32_t, SmoothState> g_smooth;
static std::uint32_t g_smoothFrame = 0;

static bool Project(const Matrix4x4& viewProjection, const Vector3& world,
	int width, int height, ImVec2& out)
{
	const Vector3 lead{ world.x + g_lead.x, world.y + g_lead.y, world.z + g_lead.z };
	Vector2 screen;
	if (!RobRunReader::ProjectWorld(viewProjection, lead, width, height, screen))
		return false;
	out = ImVec2(screen.x, screen.y);
	return true;
}

static bool ProjectWithRadius(const Matrix4x4& vp, const Vector3& world, float worldRadius,
	int width, int height, ImVec2& outScreen, float& outRadius)
{
	if (width <= 0 || height <= 0)
		return false;

	// Forward camera depth gate: reject points in the near-clipping frustum (< 0.40m)
	// where perspective projection divides by ~zero and explodes into massive screen coordinates.
	const float clipW = vp.matrix[0][3] * world.x + vp.matrix[1][3] * world.y +
		vp.matrix[2][3] * world.z + vp.matrix[3][3];
	if (!std::isfinite(clipW) || clipW < 0.40f)
		return false;

	if (!Project(vp, world, width, height, outScreen))
		return false;

	if (!std::isfinite(outScreen.x) || !std::isfinite(outScreen.y))
		return false;

	// Reject points far outside visible display margin
	constexpr float kMargin = 200.0f;
	if (outScreen.x < -kMargin || outScreen.x > (float)width + kMargin ||
		outScreen.y < -kMargin || outScreen.y > (float)height + kMargin)
		return false;

	// Analytical perspective radius: r = (worldRadius / clipW) * (height * 0.5f) * cot(fovY / 2)
	float fovScale = std::abs(vp.matrix[1][1]);
	if (fovScale < 0.5f || fovScale > 4.0f) fovScale = 1.0f;

	const float r = (worldRadius / clipW) * ((float)height * 0.5f) * fovScale;
	if (!std::isfinite(r) || r < 0.5f)
		return false;

	// Strict upper limit: no bone capsule or joint can exceed 20% of screen height
	const float maxRadius = (float)height * 0.20f;
	if (r > maxRadius)
		return false;

	outRadius = r;
	return true;
}

static inline bool IsValidBone(const Vector3& p, const Vector3& root)
{
	if (std::abs(p.x) < 0.1f && std::abs(p.y) < 0.1f && std::abs(p.z) < 0.1f)
		return false;
	if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z))
		return false;
	const float d = Distance(p, root);
	return d >= 0.01f && d <= 2.5f;
}

// Bein-Knochen koennen weiter vom HumanoidRootPart entfernt sein als Oberkörper-Knochen.
// Hüfte ~0.5-1.5 Studs, Knie ~1.5-2.5, Fuss ~2.5-4.0+ — daher grösserer Radius.
static inline bool IsValidLegBone(const Vector3& p, const Vector3& root)
{
	if (std::abs(p.x) < 0.1f && std::abs(p.y) < 0.1f && std::abs(p.z) < 0.1f)
		return false;
	if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z))
		return false;
	const float d = Distance(p, root);
	return d >= 0.01f && d <= 5.0f;
}

static inline bool IsValidBoneSegment(const Vector3& a, const Vector3& b, const Vector3& root)
{
	if (!IsValidBone(a, root) || !IsValidBone(b, root))
		return false;
	const float len = Distance(a, b);
	return len >= 0.02f && len <= 1.25f;
}

static inline bool IsValidLegSegment(const Vector3& a, const Vector3& b, const Vector3& root)
{
	if (!IsValidLegBone(a, root) || !IsValidLegBone(b, root))
		return false;
	const float len = Distance(a, b);
	return len >= 0.02f && len <= 2.5f;
}

static void DrawCapsuleSegment(ImDrawList* dl, const Matrix4x4& vp, int screenW, int screenH,
	const Vector3& a, float radiusA, const Vector3& b, float radiusB,
	const Vector3& root, ImU32 fillCol, bool outline, ImU32 outlineCol, float outlineThick,
	bool capA = true, bool capB = true, bool isLeg = false)
{
	if (isLeg ? !IsValidLegSegment(a, b, root) : !IsValidBoneSegment(a, b, root))
		return;

	ImVec2 sa{}, sb{};
	float ra = 0.f, rb = 0.f;
	if (!ProjectWithRadius(vp, a, radiusA, screenW, screenH, sa, ra)) return;
	if (!ProjectWithRadius(vp, b, radiusB, screenW, screenH, sb, rb)) return;

	// Sanity limit: screen distance between two bone joints cannot exceed screen height
	const float dx = sb.x - sa.x;
	const float dy = sb.y - sa.y;
	const float distSq = dx * dx + dy * dy;
	const float maxDist = (float)screenH * 0.85f;
	if (distSq > maxDist * maxDist)
		return;

	Esp::DrawCapsule2D(dl, sa, ra, sb, rb, fillCol, outline, outlineCol, outlineThick, capA, capB);
}

static void DrawSpherePoint(ImDrawList* dl, const Matrix4x4& vp, int screenW, int screenH,
	const Vector3& p, float radius, const Vector3& root,
	ImU32 fillCol, bool outline, ImU32 outlineCol, float outlineThick)
{
	if (!IsValidBone(p, root))
		return;

	ImVec2 sp{};
	float r = 0.f;
	if (!ProjectWithRadius(vp, p, radius, screenW, screenH, sp, r)) return;

	Esp::DrawSphere2D(dl, sp, r, fillCol, outline, outlineCol, outlineThick);
}

static void DrawPlayerChams(ImDrawList* dl, const RobRunReader::EntityData& ent,
	const Matrix4x4& vp, int screenW, int screenH, const PlayerConfig& pcfg)
{
	if (!pcfg.Chams)
		return;

	const Vector3 root = ent.position;
	if (std::abs(root.x) < 0.1f && std::abs(root.y) < 0.1f && std::abs(root.z) < 0.1f)
		return;

	// Reject entities inside the near camera clipping plane
	const float rootClipW = vp.matrix[0][3] * root.x + vp.matrix[1][3] * root.y +
		vp.matrix[2][3] * root.z + vp.matrix[3][3];
	if (!std::isfinite(rootClipW) || rootClipW < 0.40f)
		return;

	ImU32 chamsCol = Esp::ShadeColour(pcfg.ChamsColour, pcfg.ChamsAlpha);
	if (pcfg.ChamsVisCheck) {
		chamsCol = ent.visible
			? Esp::ShadeColour(pcfg.ChamsVisibleColour, pcfg.ChamsAlpha)
			: Esp::ShadeColour(pcfg.ChamsHiddenColour, pcfg.ChamsAlpha);
	}

	const bool outline = pcfg.ChamsOutline;
	const ImU32 outlineCol = Esp::ShadeColour(pcfg.ChamsOutlineColour, std::min(1.0f, pcfg.ChamsAlpha * 1.5f));
	const float outlineThick = 1.0f;
	const float scale = std::clamp(pcfg.ChamsScale, 0.4f, 2.5f);

	// Mesh-based chams: skin the character mesh and draw filled triangles
	if (!g_charMeshLoadAttempted) {
		g_charMeshLoadAttempted = true;
		DLOG("PlayerEsp: attempting CharacterMesh::Load");
		try {
			bool loadOk = CharacterMesh::Load("character_mesh.bin", g_charMesh);
			DLOG("PlayerEsp: CharacterMesh::Load returned %d, valid=%d, bones=%u, verts=%zu, tris=%zu",
				loadOk, g_charMesh.valid, g_charMesh.numBones,
				g_charMesh.vertices.size(), g_charMesh.indices.size() / 3);
		} catch (const std::exception& e) {
			DLOG("PlayerEsp: CharacterMesh::Load EXCEPTION: %s", e.what());
			g_charMesh.valid = false;
		} catch (...) {
			DLOG("PlayerEsp: CharacterMesh::Load UNKNOWN EXCEPTION");
			g_charMesh.valid = false;
		}
	}
	if (g_charMesh.valid && ent.boneWorldMatrices.size() >= 2) {
		thread_local std::vector<Vector3> skinned;
		static bool loggedOnce = false;
		if (!loggedOnce) {
			DLOG("PlayerEsp: mesh chams path entered, boneWorldMatrices.size=%zu, boneMap.size=%zu",
				ent.boneWorldMatrices.size(), ent.boneMap.size());
			loggedOnce = true;
		}

		static const int kDefaultBoneMap[94] = {
			9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 71, 72, 73, 74, 75, 76, 77, 78, 79, 80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 91, 92, 93, 94, 95, 96, 97, 98, 99, 100, 101, 102, 103, 104, 105, 106, 107, 108, 109, 110, 111, 112, 116, 130, 132, 133, 140, 141, 142, 143, 144, 146, 147, 148, 149, 150
		};

		const int* activeBoneMap = nullptr;
		if (ent.boneMap.size() >= g_charMesh.numBones) {
			activeBoneMap = ent.boneMap.data();
		} else if (g_charMesh.numBones == 94) {
			activeBoneMap = kDefaultBoneMap;
		}

		skinned.resize(g_charMesh.vertices.size());

		const int safeBoneCount = static_cast<int>(ent.boneWorldMatrices.size());
		CharacterMesh::Skin(g_charMesh, ent.boneWorldMatrices.data(),
			safeBoneCount, activeBoneMap, skinned.data());

		// CharacterMesh::Draw projiziert selbst und geht an Project() vorbei,
		// bekaeme den Vorhalt also nicht -- die Chams wuerden hinter dem
		// Skelett zurueckbleiben.  Darum hier direkt auf die geskinnten
		// Punkte.  Nur wenn ueberhaupt ein Vorhalt anliegt.
		if (g_lead.x != 0.f || g_lead.y != 0.f || g_lead.z != 0.f) {
			for (auto& v : skinned) {
				v.x += g_lead.x;
				v.y += g_lead.y;
				v.z += g_lead.z;
			}
		}

		if (CharacterMesh::Draw(dl, g_charMesh, skinned.data(), vp,
			screenW, screenH, chamsCol))
			return;
	}

	const auto& bp = ent.bonePoints;

	const bool haveHead = bp.hasHead && IsValidBone(bp.head, root);
	const bool haveNeck = bp.hasNeck && IsValidBone(bp.neck, root);
	const bool haveChest = bp.hasChest && IsValidBone(bp.chest, root);
	const bool havePelvis = bp.hasPelvis && IsValidBone(bp.pelvis, root);

	const bool haveLS = IsValidBone(bp.leftShoulder, root);
	const bool haveRS = IsValidBone(bp.rightShoulder, root);
	const bool haveLE = IsValidBone(bp.leftElbow, root);
	const bool haveRE = IsValidBone(bp.rightElbow, root);
	const bool haveLH = IsValidBone(bp.leftHand, root);
	const bool haveRH = IsValidBone(bp.rightHand, root);

	const bool haveLHip = IsValidLegBone(bp.leftHip, root);
	const bool haveRHip = IsValidLegBone(bp.rightHip, root);
	const bool haveLKnee = IsValidLegBone(bp.leftKnee, root);
	const bool haveRKnee = IsValidLegBone(bp.rightKnee, root);
	const bool haveLFoot = IsValidLegBone(bp.leftFoot, root);
	const bool haveRFoot = IsValidLegBone(bp.rightFoot, root);

	bool drawnAny = false;

	// ---- PASS 1: FILL everything (no outlines) ----
	// Draw all fills first so overlapping capsules create a solid body.

	// 1a. Torso capsules (always drawn — provides fill even when quad is used)
	if (haveNeck && haveChest)
	{
		DrawCapsuleSegment(dl, vp, screenW, screenH, bp.neck, 0.14f * scale,
			bp.chest, 0.24f * scale, root, chamsCol, false, 0, 0, false, false);
		drawnAny = true;
	}
	if (haveChest && havePelvis)
	{
		DrawCapsuleSegment(dl, vp, screenW, screenH, bp.chest, 0.24f * scale,
			bp.pelvis, 0.20f * scale, root, chamsCol, false, 0, 0, false, true);
		drawnAny = true;
	}
	if (haveLS && haveRS)
	{
		DrawCapsuleSegment(dl, vp, screenW, screenH, bp.leftShoulder, 0.14f * scale,
			bp.rightShoulder, 0.14f * scale, root, chamsCol, false, 0, 0, false, false);
		drawnAny = true;
	}
	if (haveLHip && haveRHip)
	{
		DrawCapsuleSegment(dl, vp, screenW, screenH, bp.leftHip, 0.14f * scale,
			bp.rightHip, 0.14f * scale, root, chamsCol, false, 0, 0, false, false);
		drawnAny = true;
	}

	// 1b. Torso quad overlay (extra fill, wider coverage at any angle)
	bool torsoQuadOk = false;
	ImVec2 sLS{}, sRS{}, sRHip{}, sLHip{};
	if (haveLS && haveRS && haveLHip && haveRHip)
	{
		float rLS = 0.f, rRS = 0.f, rRHip = 0.f, rLHip = 0.f;
		if (ProjectWithRadius(vp, bp.leftShoulder, 0.18f * scale, screenW, screenH, sLS, rLS) &&
			ProjectWithRadius(vp, bp.rightShoulder, 0.18f * scale, screenW, screenH, sRS, rRS) &&
			ProjectWithRadius(vp, bp.rightHip, 0.16f * scale, screenW, screenH, sRHip, rRHip) &&
			ProjectWithRadius(vp, bp.leftHip, 0.16f * scale, screenW, screenH, sLHip, rLHip))
		{
			const ImVec2 pts[4] = { sLS, sRS, sRHip, sLHip };
			bool isConvex = true;
			float sign = 0.f;
			for (int i = 0; i < 4; ++i) {
				const ImVec2& p0 = pts[i];
				const ImVec2& p1 = pts[(i + 1) % 4];
				const ImVec2& p2 = pts[(i + 2) % 4];
				const float cp = (p1.x - p0.x) * (p2.y - p1.y) - (p1.y - p0.y) * (p2.x - p1.x);
				if (std::abs(cp) < 1.0f) { isConvex = false; break; }
				if (sign == 0.f) sign = (cp > 0.f) ? 1.f : -1.f;
				else if ((cp > 0.f && sign < 0.f) || (cp < 0.f && sign > 0.f)) { isConvex = false; break; }
			}
			if (isConvex) {
				dl->AddQuadFilled(sLS, sRS, sRHip, sLHip, chamsCol);
				torsoQuadOk = true;
				drawnAny = true;
			}
		}
	}

	// 2a. Head fill
	if (haveHead)
	{
		DrawSpherePoint(dl, vp, screenW, screenH, bp.head, 0.14f * scale, root,
			chamsCol, false, 0, 0);
		drawnAny = true;
	}
	if (haveHead && haveNeck)
	{
		DrawCapsuleSegment(dl, vp, screenW, screenH, bp.head, 0.12f * scale,
			bp.neck, 0.12f * scale, root, chamsCol, false, 0, 0, false, false);
		drawnAny = true;
	}
	else if (haveHead && haveChest)
	{
		DrawCapsuleSegment(dl, vp, screenW, screenH, bp.head, 0.12f * scale,
			bp.chest, 0.16f * scale, root, chamsCol, false, 0, 0, false, false);
		drawnAny = true;
	}

	// 3a. Arm fills
	if (haveLS && haveLE)
	{
		DrawCapsuleSegment(dl, vp, screenW, screenH, bp.leftShoulder, 0.12f * scale,
			bp.leftElbow, 0.10f * scale, root, chamsCol, false, 0, 0, true, false);
		drawnAny = true;
	}
	if (haveLE && haveLH)
	{
		DrawCapsuleSegment(dl, vp, screenW, screenH, bp.leftElbow, 0.10f * scale,
			bp.leftHand, 0.08f * scale, root, chamsCol, false, 0, 0, false, true);
		drawnAny = true;
	}
	if (haveRS && haveRE)
	{
		DrawCapsuleSegment(dl, vp, screenW, screenH, bp.rightShoulder, 0.12f * scale,
			bp.rightElbow, 0.10f * scale, root, chamsCol, false, 0, 0, true, false);
		drawnAny = true;
	}
	if (haveRE && haveRH)
	{
		DrawCapsuleSegment(dl, vp, screenW, screenH, bp.rightElbow, 0.10f * scale,
			bp.rightHand, 0.08f * scale, root, chamsCol, false, 0, 0, false, true);
		drawnAny = true;
	}

	// 4a. Leg fills (isLeg=true: groesserer Distanzradius fuer Knie/Fuss)
	if (haveLHip && haveLKnee)
	{
		DrawCapsuleSegment(dl, vp, screenW, screenH, bp.leftHip, 0.15f * scale,
			bp.leftKnee, 0.12f * scale, root, chamsCol, false, 0, 0, true, false, true);
		drawnAny = true;
	}
	if (haveLKnee && haveLFoot)
	{
		DrawCapsuleSegment(dl, vp, screenW, screenH, bp.leftKnee, 0.12f * scale,
			bp.leftFoot, 0.09f * scale, root, chamsCol, false, 0, 0, false, true, true);
		drawnAny = true;
	}
	if (haveRHip && haveRKnee)
	{
		DrawCapsuleSegment(dl, vp, screenW, screenH, bp.rightHip, 0.15f * scale,
			bp.rightKnee, 0.12f * scale, root, chamsCol, false, 0, 0, true, false, true);
		drawnAny = true;
	}
	if (haveRKnee && haveRFoot)
	{
		DrawCapsuleSegment(dl, vp, screenW, screenH, bp.rightKnee, 0.12f * scale,
			bp.rightFoot, 0.09f * scale, root, chamsCol, false, 0, 0, false, true, true);
		drawnAny = true;
	}

	// ---- PASS 2: OUTLINE only (on top of all fills) ----
	if (outline && (outlineCol & IM_COL32_A_MASK) != 0)
	{
		const ImU32 noFill = IM_COL32(0, 0, 0, 0);

		// Torso quad outline
		if (torsoQuadOk) {
			dl->AddLine(sLS, sRS, outlineCol, outlineThick);
			dl->AddLine(sRS, sRHip, outlineCol, outlineThick);
			dl->AddLine(sRHip, sLHip, outlineCol, outlineThick);
			dl->AddLine(sLHip, sLS, outlineCol, outlineThick);
		}

		// Head outline
		if (haveHead)
			DrawSpherePoint(dl, vp, screenW, screenH, bp.head, 0.14f * scale, root,
				noFill, true, outlineCol, outlineThick);

		// Arm outlines (outer contour only — cap at shoulder and hand)
		if (haveLS && haveLE)
			DrawCapsuleSegment(dl, vp, screenW, screenH, bp.leftShoulder, 0.12f * scale,
				bp.leftElbow, 0.10f * scale, root, noFill, true, outlineCol, outlineThick, true, false);
		if (haveLE && haveLH)
			DrawCapsuleSegment(dl, vp, screenW, screenH, bp.leftElbow, 0.10f * scale,
				bp.leftHand, 0.08f * scale, root, noFill, true, outlineCol, outlineThick, false, true);
		if (haveRS && haveRE)
			DrawCapsuleSegment(dl, vp, screenW, screenH, bp.rightShoulder, 0.12f * scale,
				bp.rightElbow, 0.10f * scale, root, noFill, true, outlineCol, outlineThick, true, false);
		if (haveRE && haveRH)
			DrawCapsuleSegment(dl, vp, screenW, screenH, bp.rightElbow, 0.10f * scale,
				bp.rightHand, 0.08f * scale, root, noFill, true, outlineCol, outlineThick, false, true);

		// Leg outlines (cap at hip and foot; isLeg=true: 5.0f Distanzlimit fuer Knie/Fuss)
		if (haveLHip && haveLKnee)
			DrawCapsuleSegment(dl, vp, screenW, screenH, bp.leftHip, 0.15f * scale,
				bp.leftKnee, 0.12f * scale, root, noFill, true, outlineCol, outlineThick, true, false, true);
		if (haveLKnee && haveLFoot)
			DrawCapsuleSegment(dl, vp, screenW, screenH, bp.leftKnee, 0.12f * scale,
				bp.leftFoot, 0.09f * scale, root, noFill, true, outlineCol, outlineThick, false, true, true);
		if (haveRHip && haveRKnee)
			DrawCapsuleSegment(dl, vp, screenW, screenH, bp.rightHip, 0.15f * scale,
				bp.rightKnee, 0.12f * scale, root, noFill, true, outlineCol, outlineThick, true, false, true);
		if (haveRKnee && haveRFoot)
			DrawCapsuleSegment(dl, vp, screenW, screenH, bp.rightKnee, 0.12f * scale,
				bp.rightFoot, 0.09f * scale, root, noFill, true, outlineCol, outlineThick, false, true, true);
	}

	// 5. Fallback: if named bone points didn't resolve, render validated ent.bones
	if (!drawnAny)
	{
		for (const auto& seg : ent.bones)
		{
			if (!IsValidBoneSegment(seg.a, seg.b, root))
				continue;

			ImU32 segChamsCol = chamsCol;
			if (pcfg.ChamsVisCheck) {
				segChamsCol = seg.visible
					? Esp::ShadeColour(pcfg.ChamsVisibleColour, pcfg.ChamsAlpha)
					: Esp::ShadeColour(pcfg.ChamsHiddenColour, pcfg.ChamsAlpha);
			}
			DrawCapsuleSegment(dl, vp, screenW, screenH, seg.a, 0.12f * scale,
				seg.b, 0.12f * scale, root, segChamsCol, outline, outlineCol, outlineThick, true, true);
		}
	}
}

static void DrawOffscreenArrow(ImDrawList* dl, int screenW, int screenH,
	const Vector3& targetPos, const RobRunCamera::CameraState& cam,
	float distMeters, ImU32 color, ImFont* font, float fontSize)
{
	const float cx = (float)screenW * 0.5f;
	const float cy = (float)screenH * 0.5f;
	Vector3 toTarget = targetPos - cam.position;
	const float toTargetLen = toTarget.Length();
	if (toTargetLen < 0.001f) return;
	toTarget = toTarget / toTargetLen;

	float x = Vector3::Dot(toTarget, cam.right);
	float y = Vector3::Dot(toTarget, cam.up);
	float z = Vector3::Dot(toTarget, cam.forward);

	if (z < 0.f) {
		x = -x;
		y = -y;
	}

	const float angle = std::atan2(-y, x);
	const float radius = std::min(cx, cy) * 0.82f;
	const ImVec2 arrowPos(cx + std::cos(angle) * radius, cy + std::sin(angle) * radius);

	constexpr float arrowLen = 14.f;
	constexpr float arrowWidth = 9.f;
	const ImVec2 tip = arrowPos;
	const ImVec2 baseCenter(arrowPos.x - std::cos(angle) * arrowLen, arrowPos.y - std::sin(angle) * arrowLen);
	const ImVec2 normal(-std::sin(angle), std::cos(angle));
	const ImVec2 left(baseCenter.x + normal.x * arrowWidth * 0.5f, baseCenter.y + normal.y * arrowWidth * 0.5f);
	const ImVec2 right(baseCenter.x - normal.x * arrowWidth * 0.5f, baseCenter.y - normal.y * arrowWidth * 0.5f);

	dl->AddTriangleFilled(tip, left, right, color);

	char distBuf[16];
	std::snprintf(distBuf, sizeof(distBuf), "%.0fm", distMeters);
	ImVec2 txtSz = font ? font->CalcTextSizeA(fontSize - 2.f, FLT_MAX, 0.f, distBuf) : ImGui::CalcTextSize(distBuf);
	ImVec2 txtPos(arrowPos.x - txtSz.x * 0.5f, arrowPos.y + (std::sin(angle) >= 0.f ? 8.f : -8.f - txtSz.y));
	Esp::DrawOutlinedText(dl, txtPos, color, font, fontSize - 2.f, distBuf);
}

void DrawPlayers()
{
	static int drawCount = 0;
	++drawCount;
	if (drawCount <= 3 || (drawCount % 500) == 0)
		DLOG("DrawPlayers #%d", drawCount);

	try {

	const ImVec2 display = ImGui::GetIO().DisplaySize;
	const int screenW = (int)display.x;
	const int screenH = (int)display.y;
	if (screenW <= 0 || screenH <= 0)
		return;

	// One snapshot for the whole frame. No DMA reads happen here; bones and
	// positions were resolved by the reader worker.
	const auto snapshot = RobRunReader::GetSnapshot();
	if (!snapshot) {
		// Bisher stieg die Funktion hier lautlos aus; dann ist nicht zu
		// unterscheiden, ob der Reader nichts liefert oder die Kamera fehlt.
		if (drawCount <= 3 || (drawCount % 500) == 0) {
			DLOG("DrawPlayers #%d: kein Snapshot", drawCount);
			VeoxDiag("esp #%d: kein Snapshot", drawCount);
		}
		return;
	}

	// Letzte gueltige ViewProjection cachen.  Ein einzelner fehlgeschlagener
	// Matrix-Read (DMA-Aussetzer, Kamera kurz nicht lesbar) wuerde sonst das
	// GESAMTE ESP fuer diesen Frame ausblenden -> sichtbares Flackern.  Statt
	// nichts zu zeichnen, verwenden wir kurz die letzte gute Matrix weiter.
	static Matrix4x4 s_lastVP{};
	static bool s_haveVP = false;
	static std::uint64_t s_lastVPms = 0;
	const std::uint64_t vpNowMs = GetTickCount64();
	Matrix4x4 viewProjection{};
	if (RobRunReader::ResolveViewProjection(viewProjection, screenW, screenH)) {
		s_lastVP = viewProjection;
		s_haveVP = true;
		s_lastVPms = vpNowMs;
	} else {
		// Fehlschlag: letzte gute Matrix kurz weiterverwenden.  Fenster bewusst
		// knapp (100 ms): lang genug um einzelne DMA-Aussetzer zu ueberbruecken
		// (kein Flackern), kurz genug dass die Anzeige bei Kameradrehung nicht
		// sichtbar hinterherschleift.
		if (s_haveVP && (vpNowMs - s_lastVPms) <= 100) {
			viewProjection = s_lastVP;
		} else {
			if (drawCount <= 3 || (drawCount % 500) == 0) {
				DLOG("DrawPlayers #%d: keine Projektion (src=%s)", drawCount,
					RobRunReader::GetViewProjectionSource());
				VeoxDiag("esp #%d: keine Projektion (src=%s)", drawCount,
					RobRunReader::GetViewProjectionSource());
			}
			return;
		}
	}

	const int32_t localId = snapshot->localEntityId;
	const Vector3 localPos = snapshot->localPosition;
	const bool haveLocalPosition = !localPos.IsZero();

	ImDrawList* dl = ImGui::GetBackgroundDrawList();
	const auto& pcfg = ConfigInstance.Player;
	const ImU32 espCol = Esp::D2DColorToImU32(pcfg.TextColour);
	const ImU32 boxCol = Esp::D2DColorToImU32(pcfg.BoxColour);
	const ImU32 nameCol = Esp::D2DColorToImU32(pcfg.NameColour);
	const ImU32 distCol = Esp::D2DColorToImU32(pcfg.DistanceColour);
	const ImU32 hpTxtCol = Esp::D2DColorToImU32(pcfg.HealthTextColour);
	const ImU32 weapCol = Esp::D2DColorToImU32(pcfg.WeaponColour);
	const ImU32 roleCol = Esp::D2DColorToImU32(pcfg.RoleColour);
	const ImU32 lookCol = Esp::D2DColorToImU32(pcfg.LookingColour);
	const ImU32 stateCol = Esp::D2DColorToImU32(pcfg.StateColour);
	const float fontSize = (float)pcfg.FontSize;
	// ESP-Labels im sauberen Inter-Font statt im blockigen Standard-Font
	// (ProggyClean).  Der Standard-Font wirkt vor allem skaliert pixelig und
	// laesst das ESP billig aussehen; Inter ist ein echtes TTF und bleibt
	// gestochen scharf.  Faellt auf den Standard-Font zurueck, falls die
	// Inter-Fonts (noch) nicht geladen sind.
	ImFont* font = font::inter_medium_widget ? font::inter_medium_widget : ImGui::GetFont();
	ImFont* const baseFont = font;  // Basis; pro Gegner ggf. auf Bold gewechselt

	// Stall-Erkennung.  Bleibt der Snapshot stehen, zeichnet das ESP den
	// letzten Stand weiter: die Boxen stehen und springen beim naechsten
	// Snapshot an die richtige Stelle.  Von aussen sieht das wie Nachhaengen
	// aus, kommt aber nicht von der Glaettung.  Hier wird gemessen, wie alt
	// der Snapshot ist und wie gross die Luecken zwischen zwei Snapshots sind.
	{
		static std::uint64_t lastStamp = 0;
		static std::uint64_t worstGap = 0;
		static int gapCount = 0;
		const std::uint64_t nowMs = GetTickCount64();
		if (snapshot->stampMs != 0 && snapshot->stampMs != lastStamp) {
			if (lastStamp != 0 && snapshot->stampMs > lastStamp) {
				const std::uint64_t gap = snapshot->stampMs - lastStamp;
				if (gap > worstGap) worstGap = gap;
				if (gap > 150) {
					++gapCount;
					VeoxDiag("esp: Snapshot-Luecke %llu ms (%d. Mal)", gap, gapCount);
				}
			}
			lastStamp = snapshot->stampMs;
		}
		if (drawCount <= 3 || (drawCount % 500) == 0) {
			const std::uint64_t age = (snapshot->stampMs != 0 && nowMs >= snapshot->stampMs)
				? (nowMs - snapshot->stampMs) : 0;
			VeoxDiag("esp #%d: Snapshot %llu ms alt, groesste Luecke %llu ms, %d Luecken >150ms",
				drawCount, age, worstGap, gapCount);
		}
	}

	// Eine Zeile, die alle Ursachen auf einmal beantwortet: keine Spieler,
	// kein lokaler Bezug, alles weggeklippt, oder Schalter aus.
	if (drawCount <= 3 || (drawCount % 500) == 0) {
		VeoxDiag("esp #%d: entities=%zu localId=%d localPos=%d maxDist=%d "
			"box=%d skel=%d names=%d health=%d crim=%d pol=%d civ=%d hub=%d src=%s",
			drawCount, snapshot->entities.size(), (int)localId,
			haveLocalPosition ? 1 : 0, pcfg.MaxDistance,
			pcfg.BoxEsp ? 1 : 0, pcfg.Skeleton ? 1 : 0, pcfg.Names ? 1 : 0,
			pcfg.Health ? 1 : 0, pcfg.ShowCriminals ? 1 : 0, pcfg.ShowPolice ? 1 : 0,
			pcfg.ShowCivilians ? 1 : 0, pcfg.ShowHubbers ? 1 : 0,
			RobRunReader::GetViewProjectionSource());
	}

	// --- pose ---------------------------------------------------------
	// The reader smooths the pose on the worker (EMA over consecutive valid
	// samples) and publishes one immutable snapshot per pass, so the overlay
	// projects exactly the points it is given. There is no render-thread
	// interpolation or extrapolation: extrapolating past the newest sample was
	// what made bones overshoot and spring back every frame.
	thread_local std::vector<std::string> lookingNames;
	lookingNames.clear();

	// Text segments are rebuilt every frame for every player. Keep the buffers
	// (and the joined-line scratch) alive across frames instead of allocating
	// them per entity per frame.
	struct TextSeg { std::string text; ImU32 col; };
	thread_local std::vector<TextSeg> topSegs;
	thread_local std::vector<TextSeg> stateSegs;
	thread_local std::vector<TextSeg> lookSeg;
	thread_local std::string segFull;

	// Einmal pro Frame, nicht pro Gegner: alle Gegner teilen denselben
	// Snapshot und damit dasselbe Alter.
	const std::uint64_t frameNowUs = SteadyUs();
	const std::uint64_t frameNowMs = frameNowUs / 1000;

	// Wirkung des Vorhalts messbar machen.  Ohne diese Zeile waere "liegt es
	// jetzt genauer auf dem Gegner" wieder nur Gefuehlssache -- und genau das
	// hat heute mehrere Builds gekostet.  Einmal pro Sekunde.
	{
		static std::uint64_t s_logMs = 0;
		static std::uint64_t s_ageSum = 0; static int s_ageN = 0;
		static float s_leadSum = 0.f; static int s_leadN = 0;
		const std::uint64_t age = (snapshot->stampUs != 0 && frameNowUs > snapshot->stampUs)
			? (frameNowUs - snapshot->stampUs) / 1000 : 0;
		s_ageSum += age; ++s_ageN;
		for (const auto& e : snapshot->entities) {
			const float sp = std::sqrt(e.velocity.x*e.velocity.x +
				e.velocity.y*e.velocity.y + e.velocity.z*e.velocity.z);
			if (sp > 0.1f) { s_leadSum += sp * (std::min(age, (std::uint64_t)60) / 1000.0f); ++s_leadN; }
		}
		if (s_logMs == 0) s_logMs = frameNowMs;
		if (frameNowMs - s_logMs >= 1000) {
			DLOG("ESP-Vorhalt: Snapshot im Mittel %llu ms alt, %d bewegte Gegner, "
				 "mittlerer Vorhalt %.1f cm",
				 (unsigned long long)(s_ageN ? s_ageSum / s_ageN : 0), s_leadN,
				 s_leadN ? (s_leadSum / s_leadN) * 100.0f : 0.0f);
			s_logMs = frameNowMs; s_ageSum = 0; s_ageN = 0; s_leadSum = 0.f; s_leadN = 0;
		}
	}

	// Glaettungs-Frame hochzaehlen und Eintraege von Gegnern entfernen, die
	// seit ein paar Frames nicht mehr gezeichnet wurden (verlassen, gefiltert).
	++g_smoothFrame;
	for (auto it = g_smooth.begin(); it != g_smooth.end(); ) {
		// Zeitbasiert statt nach 3 Frames: bei 200+ fps waeren das 15 ms, ein
		// einzelner fehlender Snapshot wuerde Glaettung und Pose-Cache loeschen.
		if (it->second.ms != 0 && frameNowMs - it->second.ms > 1500) it = g_smooth.erase(it);
		else ++it;
	}

	int enemyCount = 0;  // sichtbare/gerenderte Gegner fuer den Zaehler
	for (const auto& ent : snapshot->entities)
	{
		if (ent.entityId == localId)
			continue;
		if (ent.isDead)
			continue;
		if (pcfg.HideTeammates && (ent.isPartyMember || ent.isClanMate))
			continue;

		// Per-role ESP filter. Computed once here and reused for the label and
		// colour further down, so the string is not built twice per entity.
		const std::string roleLabel =
			RobRunReader::RoleLabel(ent.role, ent.roleName);
		if (roleLabel == "Criminal" && !pcfg.ShowCriminals) continue;
		if (roleLabel == "Police Officer" && !pcfg.ShowPolice) continue;
		if (roleLabel == "Civilian" && !pcfg.ShowCivilians) continue;
		if (roleLabel == "Hubber" && !pcfg.ShowHubbers) continue;

		// Alter des Snapshots in Sekunden, gedeckelt.  Der Deckel ist die
		// Sicherung: haengt der Reader einmal, darf das Skelett nicht quer
		// ueber die Karte geschleudert werden.
		// 220 ms (statt 120 ms): das sichtbare Ruckeln kam daher, dass die Box
		// bei Snapshot-Luecken >120 ms am Cap EINFROR und beim naechsten
		// Snapshot sprang.  Mit der Geschwindigkeits-Extrapolation (gedeckelt
		// auf 15 m/s, bei Teleport genullt) gleitet sie jetzt durch die
		// typischen Luecken durch, statt stehenzubleiben.  Das ist reine
		// Vorausberechnung -- es erhoeht die Latenz nicht, sondern senkt sie.
		const std::uint64_t ageUs = (snapshot->stampUs != 0 && frameNowUs > snapshot->stampUs)
			? (frameNowUs - snapshot->stampUs) : 0;
		const float leadSec = (float)std::min<std::uint64_t>(ageUs, 220000) * 1e-6f;

		// Sanfte Nachfuehrung fuer saubere Bewegung.  Geglaettet wird die
		// bereits vorausberechnete Zielposition (Messung + Vorhalt), nicht die
		// Rohmessung -- sonst wuerde das Addieren des Vorhalts obendrauf einen
		// Rueckwaerts-Ruck bei jedem Snapshot erzeugen.  Die gezeichnete
		// Position gleitet mit Zeitkonstante 55 ms an das Ziel heran; da das
		// Ziel zwischen Snapshots stetig mitwaechst, bleibt die Darstellung
		// ueber den Snapshot-Wechsel hinweg stetig (kein Springen).  Als Offset
		// in den LeadScope wirkt es gleich auf Box, Skelett und Kopfkreis.
		// Spruenge >6 m (Teleport/Respawn/Neuerfassung) werden hart gesetzt.
		const Vector3 target{
			ent.position.x + ent.velocity.x * leadSec,
			ent.position.y + ent.velocity.y * leadSec,
			ent.position.z + ent.velocity.z * leadSec };
		Vector3 smoothOffset{};
		{
			SmoothState& st = g_smooth[ent.entityId];
			if (!st.init) { st.pos = target; st.init = true; }
			else {
				// Geschwindigkeits-Vorschub: die gezeichnete Position laeuft pro
				// Frame mit dem Gegner mit.  Ein reiner Tiefpass haengt bei
				// konstanter Geschwindigkeit immer v * Zeitkonstante hinterher
				// (5 m/s * 55 ms = 27 cm); mit Vorschub korrigiert er nur noch
				// den Rest-Fehler und liegt in der Bewegung auf dem Ziel.
				if (st.us != 0 && frameNowUs > st.us &&
					std::isfinite(ent.velocity.x) && std::isfinite(ent.velocity.y) && std::isfinite(ent.velocity.z))
				{
					const float adv = (float)std::min<std::uint64_t>(frameNowUs - st.us, 200000) * 1e-6f;
					st.pos.x += ent.velocity.x * adv;
					st.pos.y += ent.velocity.y * adv;
					st.pos.z += ent.velocity.z * adv;
				}
				const float dx = target.x - st.pos.x;
				const float dy = target.y - st.pos.y;
				const float dz = target.z - st.pos.z;
				if (dx*dx + dy*dy + dz*dz > 36.0f) {
					st.pos = target;  // harter Sprung (Teleport/Respawn)
				} else {
					float dtMs = (st.us != 0 && frameNowUs > st.us) ? (float)(frameNowUs - st.us) * 1e-3f : 16.0f;
					if (dtMs > 200.0f) dtMs = 200.0f;
					const float a = 1.0f - std::exp(-dtMs / 55.0f);
					st.pos.x += dx * a; st.pos.y += dy * a; st.pos.z += dz * a;
				}
			}
			st.dtMs = (st.us != 0 && frameNowUs > st.us)
				? std::min((float)(frameNowUs - st.us) * 1e-3f, 200.f) : 16.f;
			st.us = frameNowUs;
			st.ms = frameNowMs;
			st.frame = g_smoothFrame;
			// Project() addiert g_lead auf die Weltposition; damit die gezeichnete
			// Box/Skelett auf st.pos landet, ist der Offset st.pos - Messung.
			smoothOffset = Vector3{ st.pos.x - ent.position.x, st.pos.y - ent.position.y, st.pos.z - ent.position.z };
		}

		const LeadScope leadScope(smoothOffset);

		// Bewusst OHNE Vorhalt: die Entfernung beschreibt, wo der Gegner
		// gemessen wurde, nicht wo er gleich sein wird.  Ein Vorhalt hier
		// liesse die Anzeige an der Reichweitengrenze flackern.
		const Vector3 entPos = ent.position;

		const float distF = Distance(entPos, localPos);
		if (haveLocalPosition && (int)distF > pcfg.MaxDistance)
			continue;

		// Weit entfernte Gegner (>180 m) mit fettem Font hervorheben, damit
		// sie trotz kleiner Darstellung sofort auffallen.  Pro Gegner neu
		// gesetzt (sonst bliebe der Bold-Font fuer nachfolgende Gegner haengen).
		font = (haveLocalPosition && distF > 180.f && font::inter_bold)
			? font::inter_bold : baseFont;

		// Eigenen Spieler exakt ueber die ID ausschliessen, sobald sie aufgeloest
		// ist.  Die alte Distanzregel (< 0.75 m) hat stattdessen jeden
		// ausgeblendet, der dicht neben einem stand.
		if (localId != -1) {
			if (ent.entityId == localId)
				continue;
		}
		else if (haveLocalPosition && distF < 0.75f) {
			continue;
		}

		// Camera proximity filter: entities clipping directly into camera
		if (snapshot->camera.valid) {
			const float camDist = Distance(entPos, snapshot->camera.position);
			if (camDist < 0.50f)
				continue;
		}
		++enemyCount;  // erst nach allen Filtern, sonst zaehlt man sich selbst mit

		ImVec2 screenPos{};
		const bool projected = Project(viewProjection, entPos, screenW, screenH, screenPos);
		const bool onScreen = projected &&
			screenPos.x >= 0.f && screenPos.x <= (float)screenW &&
			screenPos.y >= 0.f && screenPos.y <= (float)screenH;

		if (!onScreen)
		{
			if (pcfg.OffscreenArrows && snapshot->camera.valid)
			{
				ImU32 offCol = Esp::D2DColorToImU32(pcfg.OffscreenColour);
				if (pcfg.VisCheck || pcfg.WallCheck) {
					offCol = ent.visible
						? Esp::D2DColorToImU32(pcfg.VisibleColour)
						: Esp::D2DColorToImU32(pcfg.HiddenColour);
				}
				DrawOffscreenArrow(dl, screenW, screenH, entPos, snapshot->camera,
					distF, offCol, font, fontSize);
			}
			continue;
		}

		// Attenuate colors by HiddenAlpha when entity is occluded (item 5)
		// Weich ein- und ueberblenden: neue Gegner erscheinen nicht schlagartig,
		// und der Wechsel sichtbar/verdeckt springt nicht mehr in der Helligkeit.
		SmoothState& vis = g_smooth[ent.entityId];
		const float alphaTarget = ent.visible ? 1.0f : std::clamp(pcfg.HiddenAlpha, 0.05f, 1.0f);
		vis.alpha += (alphaTarget - vis.alpha) * SmoothStep(vis.dtMs, 70.f);
		const float alphaMult = std::clamp(vis.alpha, 0.0f, 1.0f);
		const ImU32 boxCol = Esp::ScaleAlpha(Esp::D2DColorToImU32(pcfg.BoxColour), alphaMult);
		const ImU32 nameCol = Esp::ScaleAlpha(Esp::D2DColorToImU32(pcfg.NameColour), alphaMult);
		const ImU32 distCol = Esp::ScaleAlpha(Esp::D2DColorToImU32(pcfg.DistanceColour), alphaMult);
		const ImU32 hpTxtCol = Esp::ScaleAlpha(Esp::D2DColorToImU32(pcfg.HealthTextColour), alphaMult);
		const ImU32 weapCol = Esp::ScaleAlpha(Esp::D2DColorToImU32(pcfg.WeaponColour), alphaMult);
		const ImU32 roleCol = Esp::ScaleAlpha(Esp::D2DColorToImU32(pcfg.RoleColour), alphaMult);
		const ImU32 lookCol = Esp::ScaleAlpha(Esp::D2DColorToImU32(pcfg.LookingColour), alphaMult);
		const ImU32 stateCol = Esp::ScaleAlpha(Esp::D2DColorToImU32(pcfg.StateColour), alphaMult);
		const ImU32 espCol = Esp::ScaleAlpha(Esp::D2DColorToImU32(pcfg.TextColour), alphaMult);

		// Vis Ring: 3D Ground Circle on floor (Y + 0.05m) (item 8)
		if (pcfg.VisRing)
		{
			constexpr int kRingSegments = 24;
			constexpr float kRingRadius = 0.50f;
			const Vector3 groundCenter(entPos.x, entPos.y + 0.05f, entPos.z);
			ImVec2 rpts[kRingSegments];
			bool rvalid[kRingSegments];
			int numValid = 0;
			for (int i = 0; i < kRingSegments; ++i) {
				const float angle = (float)i * (6.2831853f / (float)kRingSegments);
				const Vector3 p(groundCenter.x + std::cos(angle) * kRingRadius, groundCenter.y, groundCenter.z + std::sin(angle) * kRingRadius);
				rvalid[i] = Project(viewProjection, p, screenW, screenH, rpts[i]);
				if (rvalid[i]) ++numValid;
			}
			if (numValid >= 12) {
				const float pulse = 0.65f + 0.35f * std::sin((float)ImGui::GetTime() * 8.f);
				ImU32 ringCol;
				if (ent.visible) {
					ringCol = IM_COL32(
						(int)(pcfg.VisRingColour.r * 255.f),
						(int)(pcfg.VisRingColour.g * 255.f),
						(int)(pcfg.VisRingColour.b * 255.f),
						(int)(255.f * pulse));
				} else {
					ringCol = IM_COL32(130, 130, 130, (int)(80.f * alphaMult));
				}
				// integer Dicke + SnapLine damit der Ring scharf bleibt
				const float ringThick = ent.visible ? 2.f : 1.f;
				for (int i = 0; i < kRingSegments; ++i) {
					int next = (i + 1) % kRingSegments;
					if (rvalid[i] && rvalid[next]) {
						dl->AddLine(Esp::SnapLine(rpts[i], ringThick),
						            Esp::SnapLine(rpts[next], ringThick),
						            ringCol, ringThick);
					}
				}
			}
		}

		// Status Ring: Subtle screen-space halo around torso/head centroid when visible (item 8)
		if (false && pcfg.StatusRing && ent.visible)  // StatusRing deaktiviert
		{
			const Vector3 centroid = ent.bonePoints.hasChest ? ent.bonePoints.chest : Vector3(entPos.x, entPos.y + 1.25f, entPos.z);
			ImVec2 screenCentroid;
			if (Project(viewProjection, centroid, screenW, screenH, screenCentroid)) {
				const float pulse = 0.70f + 0.30f * std::sin((float)ImGui::GetTime() * 10.f);
				const ImU32 statusCol = IM_COL32(
					(int)(pcfg.StatusRingColour.r * 255.f),
					(int)(pcfg.StatusRingColour.g * 255.f),
					(int)(pcfg.StatusRingColour.b * 255.f),
					(int)(230.f * pulse));
				dl->AddCircle(screenCentroid, 18.f, statusCol, 0, 1.8f);
			}
		}

		// --- chams ---
		if (pcfg.Chams)
		{
			// Chams auf Distanz sind ein Farbfleck; dort reicht die
			// Beschriftung.  farAway ist weiter unten definiert, darum hier
			// dieselbe Bedingung direkt.
			const bool chamsFar = haveLocalPosition &&
				pcfg.DetailDistance > 0 && distF > (float)pcfg.DetailDistance;
			if (!chamsFar)
				DrawPlayerChams(dl, ent, viewProjection, screenW, screenH, pcfg);
		}

		// --- skeleton bones + box ---
		bool boxValid = false;
		float minX = FLT_MAX, minY = FLT_MAX, maxX = -FLT_MAX, maxY = -FLT_MAX;

		// Jenseits der Detail-Entfernung faellt nur die Box weg.  Das Skelett
		// (und der Kopfkreis) bleibt in jeder Entfernung sichtbar.
		const bool farAway = haveLocalPosition &&
			pcfg.DetailDistance > 0 && distF > (float)pcfg.DetailDistance;

		// --- Pose aufbereiten --------------------------------------------
		// Gelenke werden gegen den Schwerpunkt der Pose geprueft, nicht gegen
		// die Spielerposition.  Vorher fiel bei einer leicht veralteten Pose
		// der Oberkoerper aus dem 2.5-m-Radius, waehrend die Beine (5 m) blieben
		// -- das halbe Skelett.  Haengt die Pose hinter der Position her, wird
		// sie waagerecht nachgezogen; fehlende Gelenke kommen aus der letzten
		// vollstaendigen Pose.
		Vector3 J[16] = {
			ent.bonePoints.head, ent.bonePoints.neck, ent.bonePoints.chest, ent.bonePoints.pelvis,
			ent.bonePoints.leftShoulder, ent.bonePoints.leftElbow, ent.bonePoints.leftHand,
			ent.bonePoints.rightShoulder, ent.bonePoints.rightElbow, ent.bonePoints.rightHand,
			ent.bonePoints.leftHip, ent.bonePoints.leftKnee, ent.bonePoints.leftFoot,
			ent.bonePoints.rightHip, ent.bonePoints.rightKnee, ent.bonePoints.rightFoot };
		bool jOk[16] = {};
		{
			bool sane[16]; int n = 0; Vector3 c{};
			for (int i = 0; i < 16; ++i) {
				const Vector3& q = J[i];
				sane[i] = std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z) &&
					!(std::abs(q.x) < 0.1f && std::abs(q.y) < 0.1f && std::abs(q.z) < 0.1f) &&
					Distance(q, entPos) <= 8.0f;
				if (sane[i]) { c.x += q.x; c.y += q.y; c.z += q.z; ++n; }
			}
			int nOk = 0;
			if (n > 0) {
				c.x /= n; c.y /= n; c.z /= n;
				// Zweiter Durchgang ohne Ausreisser, damit ein einzelnes
				// Muell-Gelenk den Schwerpunkt nicht verzieht.
				Vector3 c2{}; int n2 = 0;
				for (int i = 0; i < 16; ++i)
					if (sane[i] && Distance(J[i], c) <= 2.5f) { c2.x += J[i].x; c2.y += J[i].y; c2.z += J[i].z; ++n2; }
				if (n2 > 0) { c2.x /= n2; c2.y /= n2; c2.z /= n2; } else c2 = c;
				for (int i = 0; i < 16; ++i) {
					jOk[i] = sane[i] && Distance(J[i], c2) <= 2.2f;
					if (jOk[i]) ++nOk;
				}
				if (!ent.inVehicle) {
					const float dx = c2.x - entPos.x, dz = c2.z - entPos.z;
					const float d = std::sqrt(dx * dx + dz * dz);
					if (d > 1.1f) {
						const float k = (d - 1.1f) / d;
						for (int i = 0; i < 16; ++i)
							if (jOk[i]) { J[i].x -= dx * k; J[i].z -= dz * k; }
					}
				}
			}
			SmoothState& ps = g_smooth[ent.entityId];
			const bool cacheFresh = ps.poseMs != 0 && frameNowMs - ps.poseMs < 3000;
			if (nOk >= ps.poseN || !cacheFresh) {
				if (nOk > 0) {
					ps.poseMask = 0; ps.poseN = nOk; ps.poseMs = frameNowMs;
					for (int i = 0; i < 16; ++i) {
						if (!jOk[i]) continue;
						ps.poseMask |= (1u << i);
						ps.poseOff[i] = Vector3{ J[i].x - entPos.x, J[i].y - entPos.y, J[i].z - entPos.z };
					}
				} else { ps.poseN = 0; ps.poseMask = 0; ps.poseMs = 0; }
			} else {
				// Weniger Gelenke als zuletzt: stark ausgeduennte Pose ganz aus
				// dem Speicher (stimmig), sonst nur die Luecken fuellen.
				const bool useAll = nOk < 12;
				for (int i = 0; i < 16; ++i) {
					if (!(ps.poseMask & (1u << i))) continue;
					if (!useAll && jOk[i]) continue;
					J[i] = Vector3{ entPos.x + ps.poseOff[i].x, entPos.y + ps.poseOff[i].y, entPos.z + ps.poseOff[i].z };
					jOk[i] = true;
				}
			}
		}

		// Zu wenige benannte Gelenke (Layout ungueltig, nur Rueckfall-Segmente):
		// dann zeichnet das Strichmaennchen nur ein Stueck Koerper.  In dem Fall
		// wird fuer diesen Gegner das Segment-Skelett gezeichnet -- ein ganzer
		// Koerper, auch wenn er etwas dichter aussieht.
		{
			// Gelenke als Versatz zur Spielerposition ueber die Zeit glaetten
			// (35 ms, frameunabhaengig).  Die Position selbst wird oben schon
			// geglaettet; hier folgt nur die Koerperhaltung.  Gelenke, die fehlen
			// oder >0.8 m springen, werden hart neu gesetzt.
			SmoothState& js = g_smooth[ent.entityId];
			const bool jFresh = js.jSmMs != 0 && frameNowMs - js.jSmMs < 150;
			const float ja = jFresh ? SmoothStep(js.dtMs, 30.f) : 1.f;
			std::uint32_t newMask = 0;
			for (int i = 0; i < 16; ++i) {
				if (!jOk[i]) continue;
				const Vector3 o{ J[i].x - entPos.x, J[i].y - entPos.y, J[i].z - entPos.z };
				if (jFresh && (js.jSmMask & (1u << i))) {
					const float dx = o.x - js.jSm[i].x, dy = o.y - js.jSm[i].y, dz = o.z - js.jSm[i].z;
					if (dx*dx + dy*dy + dz*dz > 0.64f) js.jSm[i] = o;
					else { js.jSm[i].x += dx * ja; js.jSm[i].y += dy * ja; js.jSm[i].z += dz * ja; }
				} else js.jSm[i] = o;
				newMask |= (1u << i);
				J[i] = Vector3{ entPos.x + js.jSm[i].x, entPos.y + js.jSm[i].y, entPos.z + js.jSm[i].z };
			}
			js.jSmMask = newMask; js.jSmMs = frameNowMs;
		}

		int jointCount = 0;
		for (int i = 0; i < 16; ++i) if (jOk[i]) ++jointCount;
		const bool useRigFallback = pcfg.Skeleton && pcfg.SkeletonStyle == 1 &&
			jointCount < 8 && ent.bones.size() >= 20;
		{
			static std::uint64_t s_dLog = 0;
			static int s_n = 0, s_h[4] = {}, s_rig = 0, s_veh = 0, s_vehLow = 0;
			++s_n;
			++s_h[jointCount >= 16 ? 3 : (jointCount >= 12 ? 2 : (jointCount >= 8 ? 1 : 0))];
			if (useRigFallback) ++s_rig;
			if (ent.inVehicle) { ++s_veh; if (jointCount < 12) ++s_vehLow; }
			if (s_dLog == 0) s_dLog = frameNowMs;
			if (frameNowMs - s_dLog >= 1000) {
				DLOG("ESP-Skelett/s: %d Zeichnungen | Gelenke 16:%d 12-15:%d 8-11:%d <8:%d | Segment-Ersatz:%d | im Fahrzeug:%d (davon <12 Gelenke:%d)",
					s_n, s_h[3], s_h[2], s_h[1], s_h[0], s_rig, s_veh, s_vehLow);
				s_dLog = frameNowMs; s_n = s_rig = s_veh = s_vehLow = 0;
				for (int& h : s_h) h = 0;
			}
		}

		// Vereinfachtes Strichmaennchen aus den benannten Gelenken statt des
		// vollen Rigs.  Das Rig zeichnet jeden Wirbel und jeden Finger mit und
		// wirkt unruhig; hier sind es 13 klare Linien, und die Box wird aus
		// denselben Punkten gebildet, damit sie eng anliegt.
		if (pcfg.SkeletonStyle == 1 && pcfg.Skeleton && !useRigFallback)
		{
			ImU32 segCol = pcfg.SkeletonUseColour
				? Esp::ScaleAlpha(Esp::D2DColorToImU32(pcfg.SkeletonColour), alphaMult)
				: espCol;
			if (pcfg.VisCheck || pcfg.WallCheck) {
				segCol = ent.visible
					? Esp::D2DColorToImU32(pcfg.VisibleColour)
					: Esp::ScaleAlpha(Esp::D2DColorToImU32(pcfg.HiddenColour), alphaMult);
			}
			// Liniendicke auf den naechsten ganzzahligen Wert runden, damit
			// ImGui keine Subpixel-Antialiasing-Unschaerfe produziert.
			const float snapThick = std::clamp(pcfg.SkeletonThickness, 0.5f, 5.f);  // direkt vom Regler
			auto seg = [&](const Vector3& A, const Vector3& B) {
				if (Distance(A, B) > 1.7f) return;  // Ausreisser: Linie quer durch den Koerper
				ImVec2 a{}, b{};
				if (!Project(viewProjection, A, screenW, screenH, a)) return;
				if (!Project(viewProjection, B, screenW, screenH, b)) return;
				const ImVec2 as = Esp::SnapLine(a, snapThick);
				const ImVec2 bs = Esp::SnapLine(b, snapThick);
				if (false && pcfg.SkeletonGlow) {  // Glow aus: wirkt wie eine Kontur
					const unsigned ga = (unsigned)(90.f * std::clamp(pcfg.GlowStrength, 0.f, 1.f));
					if (ga > 0)
						dl->AddLine(as, bs, (segCol & 0x00FFFFFFu) | (ga << 24), snapThick + 2.0f);
				}
				dl->AddLine(as, bs, segCol, snapThick);
				minX = std::min(minX, std::min(a.x, b.x));
				maxX = std::max(maxX, std::max(a.x, b.x));
				minY = std::min(minY, std::min(a.y, b.y));
				maxY = std::max(maxY, std::max(a.y, b.y));
				boxValid = true;
			};
			// Fehlt ein Zwischengelenk, wird zum naechsten gueltigen Gelenk der
			// Kette verbunden, statt den Rest des Arms/Beins wegzulassen.
			auto chain = [&](std::initializer_list<int> idx) {
				int last = -1;
				for (int i : idx) {
					if (!jOk[i]) continue;
					if (last >= 0) seg(J[last], J[i]);
					last = i;
				}
			};
			const int armRoot = jOk[1] ? 1 : 2;
			chain({ 0, 1, 2, 3 });
			chain({ armRoot, 4, 5, 6 });
			chain({ armRoot, 7, 8, 9 });
			chain({ 3, 10, 11, 12 });
			chain({ 3, 13, 14, 15 });
		}

		SmoothState& rs = g_smooth[ent.entityId];
		const bool rigSmooth = ((pcfg.SkeletonStyle == 0 && pcfg.Skeleton) || useRigFallback);
		const bool rFresh = rigSmooth && rs.segSmMs != 0 && frameNowMs - rs.segSmMs < 150 &&
			rs.segSm.size() == ent.bones.size() * 2;
		const float ra = rFresh ? SmoothStep(rs.dtMs, 30.f) : 1.f;
		if (rigSmooth && rs.segSm.size() != ent.bones.size() * 2) rs.segSm.assign(ent.bones.size() * 2, Vector3{});
		if (rigSmooth) rs.segSmMs = frameNowMs;
		std::size_t segIdx = 0;
		for (const auto& segRaw : ent.bones)
		{
			// Volles Rig nur im Stil 0; das Skelett gilt in jeder Entfernung.
			// Die Schleife laeuft trotzdem weiter, wenn die Box noch Grenzen
			// braucht -- sonst stuende die Beschriftung im Nichts.
			const bool drawFullRig = rigSmooth;
			if (!drawFullRig && boxValid) break;

			if (!IsValidBoneSegment(segRaw.a, segRaw.b, entPos)) { ++segIdx; continue; }

			struct { Vector3 a, b; bool visible; } seg{ segRaw.a, segRaw.b, segRaw.visible };
			if (rigSmooth) {
				Vector3* sm = &rs.segSm[segIdx * 2];
				const Vector3 oa{ segRaw.a.x - entPos.x, segRaw.a.y - entPos.y, segRaw.a.z - entPos.z };
				const Vector3 ob{ segRaw.b.x - entPos.x, segRaw.b.y - entPos.y, segRaw.b.z - entPos.z };
				const Vector3 offs[2] = { oa, ob };
				for (int k = 0; k < 2; ++k) {
					const Vector3& o = offs[k];
					const float dx = o.x - sm[k].x, dy = o.y - sm[k].y, dz = o.z - sm[k].z;
					if (!rFresh || dx*dx + dy*dy + dz*dz > 0.64f) sm[k] = o;
					else { sm[k].x += dx * ra; sm[k].y += dy * ra; sm[k].z += dz * ra; }
				}
				seg.a = Vector3{ entPos.x + sm[0].x, entPos.y + sm[0].y, entPos.z + sm[0].z };
				seg.b = Vector3{ entPos.x + sm[1].x, entPos.y + sm[1].y, entPos.z + sm[1].z };
			}
			++segIdx;

			ImVec2 a{}, b{};
			if (!Project(viewProjection, seg.a, screenW, screenH, a)) continue;
			if (!Project(viewProjection, seg.b, screenW, screenH, b)) continue;

			if (drawFullRig)
			{
				// Own skeleton colour first, so an active visibility check still
				// wins and keeps the visible/hidden distinction meaningful.
				ImU32 segCol = pcfg.SkeletonUseColour
					? Esp::ScaleAlpha(Esp::D2DColorToImU32(pcfg.SkeletonColour), alphaMult)
					: espCol;
				if (pcfg.VisCheck || pcfg.WallCheck) {
					segCol = seg.visible
						? Esp::D2DColorToImU32(pcfg.VisibleColour)
						: Esp::ScaleAlpha(Esp::D2DColorToImU32(pcfg.HiddenColour), alphaMult);
				}
				// Pixel-snapping auch fuer Full-Rig-Stil (style 0)
				const float frt = std::max(1.f, std::floor(pcfg.SkeletonThickness + 0.5f));
				dl->AddLine(Esp::SnapLine(a, frt), Esp::SnapLine(b, frt), segCol, frt);
			}
			minX = std::min(minX, std::min(a.x, b.x));
			maxX = std::max(maxX, std::max(a.x, b.x));
			minY = std::min(minY, std::min(a.y, b.y));
			maxY = std::max(maxY, std::max(a.y, b.y));
			boxValid = true;
		}

		if (pcfg.HeadCircle && pcfg.Skeleton &&
			jOk[0] && jOk[1])
		{
			const Vector3& head = J[0];
			const Vector3& neck = J[1];
			const float headRadius = Distance(head, neck) * 0.5f;
			const Vector3 center(
				(head.x + neck.x) * 0.5f,
				(head.y + neck.y) * 0.5f,
				(head.z + neck.z) * 0.5f);
			ImVec2 sc{}; float sr = 0.f;
			if (headRadius > 0.02f &&
				ProjectWithRadius(viewProjection, center, headRadius,
					screenW, screenH, sc, sr))
			{
				ImU32 headCol = espCol;
				if (pcfg.VisCheck || pcfg.WallCheck) {
					headCol = ent.visible
						? Esp::D2DColorToImU32(pcfg.VisibleColour)
						: Esp::ScaleAlpha(Esp::D2DColorToImU32(pcfg.HiddenColour), alphaMult);
				}
				// Mindestens 20 Segmente, damit der Kreis auch bei kleinen Radien
				// nicht eckig wirkt. ImGui berechnet mit 0 automatisch, aber der
				// Automat nimmt oft zu wenig Segmente fuer kleine Kreise.
				const int headSegs = std::max(20, static_cast<int>(sr * 2.5f));
				dl->AddCircle(sc, sr, headCol, headSegs, 2.f);
			}
		}

		if (!boxValid)
		{
			// Ueber Project(), nicht direkt ueber ProjectWorld: sonst bekaeme
			// die Box den Vorhalt nicht und wuerde hinter dem Skelett
			// zurueckbleiben.
			auto projector = [&](const Vector3& world, float& sx, float& sy) {
				ImVec2 screen;
				if (!Project(viewProjection, world, screenW, screenH, screen))
					return false;
				sx = screen.x;
				sy = screen.y;
				return true;
			};
			// Transform position is the character root at the feet; centre the
			// box half a body height above it.
			const Vector3 center(entPos.x, entPos.y + 0.95f, entPos.z);
			ImVec2 mn{}, mx{};
			if (Esp::ProjectWorldAABB(projector, center, 0.35f, 0.95f, mn, mx))
			{
				minX = mn.x; minY = mn.y; maxX = mx.x; maxY = mx.y;
				boxValid = true;
			}
		}

		// Ein Eckpunkt knapp vor der Kameraebene (clipW zwischen 0.05 und 0.40)
		// passiert das Tor in WorldToScreen und liefert eine riesige, aber
		// endliche Koordinate.  ProjectWorldAABB prueft nur eine Mindestgroesse,
		// keine Obergrenze -- die Box spannt dann ueber den Bildschirm.  Eine
		// Box deutlich groesser als der Schirm ist immer Muell.
		if (boxValid)
		{
			const float boxW = maxX - minX;
			const float boxH = maxY - minY;
			if (!std::isfinite(boxW) || !std::isfinite(boxH) ||
				boxW > (float)screenW * 2.0f || boxH > (float)screenH * 2.0f)
			{
				boxValid = false;
			}
		}

		// Boxgroesse glaetten.  Die Box wird aus den Gelenken gebildet; schwingende
		// Haende und Fuesse, ausfallende Gelenke und Sichtwechsel lassen sonst
		// jede Kante einzeln zucken.  Die Mitte bleibt auf der Rohposition
		// (kein Nachhaengen), nur die halbe Breite/Hoehe gleitet mit 60 ms.
		// Grosse Aenderungen (Naeherkommen, neue Pose) werden hart uebernommen.
		if (boxValid)
		{
			const float cx = (minX + maxX) * 0.5f, cy = (minY + maxY) * 0.5f;
			const float hw = (maxX - minX) * 0.5f, hh = (maxY - minY) * 0.5f;
			if (hw > 0.f && hh > 0.f) {
				SmoothState& bs = g_smooth[ent.entityId];
				const bool jump = !bs.boxInit ||
					hw > bs.boxHalfW * 1.6f || hw < bs.boxHalfW * 0.6f ||
					hh > bs.boxHalfH * 1.6f || hh < bs.boxHalfH * 0.6f;
				if (jump) { bs.boxHalfW = hw; bs.boxHalfH = hh; bs.boxInit = true; }
				else {
					const float k = SmoothStep(bs.dtMs, 60.f);
					bs.boxHalfW += (hw - bs.boxHalfW) * k;
					bs.boxHalfH += (hh - bs.boxHalfH) * k;
				}
				minX = cx - bs.boxHalfW; maxX = cx + bs.boxHalfW;
				minY = cy - bs.boxHalfH; maxY = cy + bs.boxHalfH;
			}
		}

		if (boxValid && pcfg.BoxEsp && !farAway)
		{
			ImU32 currentBoxCol = boxCol;
			if (pcfg.VisCheck || pcfg.WallCheck) {
				currentBoxCol = ent.visible
					? Esp::D2DColorToImU32(pcfg.VisibleColour)
					: Esp::ScaleAlpha(Esp::D2DColorToImU32(pcfg.HiddenColour), alphaMult);
			}
			// Box-Farbe nach HP: gruen (voll) -> gelb -> rot (niedrig).
			if (pcfg.HealthBoxColor && ent.healthKnown && ent.maxHealth > 0.f) {
				const float pct = std::clamp(ent.health / ent.maxHealth, 0.f, 1.f);
				const int r = (int)((1.f - pct) * 255.f);
				const int g = (int)(pct * 220.f + 35.f);
				currentBoxCol = Esp::ScaleAlpha(IM_COL32(r, g, 40, 255), alphaMult);
			}
			// Teamfarbe zuletzt: wer im eigenen Team ist, soll sich auch dann
			// abheben, wenn die Sichtpruefung die Farbe schon gesetzt hat.
			if (ent.isPartyMember || ent.isClanMate) {
				currentBoxCol = Esp::ScaleAlpha(
					Esp::D2DColorToImU32(pcfg.TeamColour), alphaMult);
			}
			// Feste 4 Pixel Luft waren bei einem 12 Pixel hohen Gegner in
			// 200 m fast die doppelte Boxgroesse und sahen entsprechend
			// schlabberig aus.  Mitwachsend bleibt es nah wie gehabt und
			// wird in der Ferne eng.
			const float pad = std::clamp((maxY - minY) * 0.04f, 0.5f, 4.f);
			const ImVec2 boxMin(minX - pad, minY - pad);
			const ImVec2 boxMax(maxX + pad, maxY + pad);
			if (pcfg.BoxStyle == 0)
				Esp::DrawFullBox(dl, boxMin, boxMax, currentBoxCol,
					pcfg.BoxThickness, true);
			else
				Esp::DrawCornerBox(dl, boxMin, boxMax, currentBoxCol,
					pcfg.BoxThickness, 25.f, true);

			if (pcfg.Health && ent.healthKnown && ent.maxHealth > 0.f)
			{
				const float pctTarget = std::clamp(ent.health / ent.maxHealth, 0.f, 1.f);
				// Balken gleitet zum neuen Wert statt zu springen (90 ms).
				SmoothState& hs = g_smooth[ent.entityId];
				if (hs.hpShown < 0.f) hs.hpShown = pctTarget;
				else hs.hpShown += (pctTarget - hs.hpShown) * SmoothStep(hs.dtMs, 90.f);
				const float pct = std::clamp(hs.hpShown, 0.f, 1.f);
				// Rot und Gruen linear zu mischen ergibt bei der Haelfte ein
				// schmutziges Oliv (127,127,60) -- genau das sieht billig aus.
				// Ueber Gelb als Zwischenstufe bleibt die Saettigung auf dem
				// ganzen Weg erhalten: rot, gelb, gruen.
				float barR, barG;
				if (pct > 0.5f) { const float t = (pct - 0.5f) * 2.f; barR = 1.f - t * 0.78f; barG = 1.f; }
				else            { const float t = pct * 2.f;          barR = 1.f;             barG = t; }
				const ImU32 barCol = IM_COL32((int)(barR * 238.f), (int)(barG * 226.f), 72, 242);
				// Der Balken rechnete mit festen 4 Pixeln und stand nach der
				// mitwachsenden Luft nicht mehr auf der Boxkante.  Und ganze
				// Pixel: ein 3 Pixel breiter Balken auf x.37 wird sonst als
				// vier Pixel breiter Verlauf gezeichnet.
				const float barX   = std::floor(minX - pad - 5.f);
				const float barTop = std::floor(minY - pad);
				const float barBot = std::floor(maxY + pad);
				const float barH   = barBot - barTop;
				// Rahmen, dunkle Spur, Fuellung, Lichtkante.  Der Balken
				// hatte bisher nur Spur und Fuellung und stand dadurch je
				// nach Hintergrund ohne Kante da.
				const float barR_ = barX + 3.f;
				dl->AddRectFilled(ImVec2(barX, barTop),
					ImVec2(barR_, barBot), IM_COL32(20, 20, 24, 205));
				const float fillTop = std::floor(barBot - barH * pct);
				dl->AddRectFilled(ImVec2(barX, fillTop), ImVec2(barR_, barBot), barCol);
				// Feine helle Kante auf der Fuellung: gibt dem Balken Tiefe,
				// statt ihn als flachen Farbblock stehen zu lassen.
				if (barH * pct >= 2.f)
					dl->AddLine(ImVec2(barX, fillTop + 0.5f), ImVec2(barR_, fillTop + 0.5f),
						IM_COL32(255, 255, 255, 110), 1.f);

				char hpNum[16];
				std::snprintf(hpNum, sizeof(hpNum), "%.0f", ent.health);
				ImVec2 numSz = font ? font->CalcTextSizeA(fontSize - 2.f, FLT_MAX, 0.f, hpNum) : ImGui::CalcTextSize(hpNum);
				Esp::DrawOutlinedText(dl,
					ImVec2(std::floor(barX - numSz.x - 2.f), std::floor(maxY - numSz.y)),
					barCol, font, fontSize - 2.f, hpNum);
			}
		}

		// --- snaplines ---
		if (pcfg.Snaplines)
		{
			ImVec2 origin(screenW * 0.5f, (float)screenH);
			if (pcfg.SnaplineOrigin == 1) {
				origin = ImVec2(screenW * 0.5f, screenH * 0.5f);
			} else if (pcfg.SnaplineOrigin == 2) {
				origin = ImVec2(screenW * 0.5f, 0.f);
			}

			const ImVec2 snapTarget = boxValid
				? ImVec2((minX + maxX) * 0.5f, maxY + 4.f)
				: screenPos;

			ImU32 snapCol = Esp::ScaleAlpha(Esp::D2DColorToImU32(pcfg.SnaplineColour), alphaMult);
			if (pcfg.VisCheck || pcfg.WallCheck) {
				snapCol = ent.visible
					? Esp::D2DColorToImU32(pcfg.VisibleColour)
					: Esp::ScaleAlpha(Esp::D2DColorToImU32(pcfg.HiddenColour), alphaMult);
			}
			// Snapline: 1 px integer thickness, Koordinaten auf Pixel gerundet
			// (1.2f wuerde Subpixel-AA ausloesen und die Linie verwaschen machen)
			const float snapLineThick = 1.f;
			dl->AddLine(Esp::SnapLine(origin, snapLineThick),
			            Esp::SnapLine(snapTarget, snapLineThick),
			            snapCol, snapLineThick);
		}

		// --- head dot ---
		if (pcfg.HeadDot)
		{
			Vector3 headPos = jOk[0]
				? J[0]
				: Vector3(entPos.x, entPos.y + 1.70f, entPos.z);

			ImVec2 headScreen{};
			if (Project(viewProjection, headPos, screenW, screenH, headScreen))
			{
				ImU32 headCol = Esp::ScaleAlpha(Esp::D2DColorToImU32(pcfg.HeadDotColour), alphaMult);
				if (pcfg.VisCheck || pcfg.WallCheck) {
					headCol = ent.visible
						? Esp::D2DColorToImU32(pcfg.VisibleColour)
						: Esp::ScaleAlpha(Esp::D2DColorToImU32(pcfg.HiddenColour), alphaMult);
				}
				// Koordinate auf halbes Pixel setzen damit der Dot zentriert bleibt
				const ImVec2 hs = Esp::Snap(headScreen);
				const int dotSegs = std::max(16, static_cast<int>(pcfg.HeadDotRadius * 3.f));
				dl->AddCircleFilled(hs, pcfg.HeadDotRadius, headCol, dotSegs);
			}
		}

		// --- colored text segments ---

		// Pulse multiplier for active state indicators (0.5..1.0 alpha cycle)
		const float pulse = 0.6f + 0.4f * std::sin((float)ImGui::GetTime() * 8.f);
		auto PulseCol = [&](const D2D1::ColorF& c) -> ImU32 {
			return IM_COL32(
				(int)(c.r * 255.f),
				(int)(c.g * 255.f),
				(int)(c.b * 255.f),
				(int)(c.a * 255.f * pulse));
		};
		const ImU32 fireCol = PulseCol(pcfg.FiringColour);
		const ImU32 reloadCol = PulseCol(pcfg.ReloadColour);
		const ImU32 armorCol = PulseCol(pcfg.ArmorColour);

		const float textX = boxValid
			? (minX + maxX) * 0.5f
			: screenPos.x;

		auto drawSegLine = [&](const std::vector<TextSeg>& segs, float y) {
			segFull.clear();
			for (const auto& s : segs) segFull += s.text;
			if (segFull.empty()) return y;
			ImVec2 fullSize = MeasureText(segFull.c_str(), fontSize);
			float cx = textX - fullSize.x * 0.5f;
			for (const auto& s : segs) {
				ImVec2 sz = MeasureText(s.text.c_str(), fontSize);
				Esp::DrawOutlinedText(dl, ImVec2(cx, y), s.col, font, fontSize, s.text.c_str());
				cx += sz.x;
			}
			return y + fullSize.y;
		};

		// Resolve role color once — used for name and role tag
		ImU32 roleBasedCol = nameCol;
		if (pcfg.NameByRole && !roleLabel.empty()) {
			if (roleLabel == "Criminal")
				roleBasedCol = Esp::D2DColorToImU32(pcfg.CriminalColour);
			else if (roleLabel == "Police Officer")
				roleBasedCol = Esp::D2DColorToImU32(pcfg.PoliceColour);
			else if (roleLabel == "Civilian")
				roleBasedCol = Esp::D2DColorToImU32(pcfg.CivilianColour);
			else if (roleLabel == "Hubber")
				roleBasedCol = Esp::D2DColorToImU32(pcfg.HubberColour);
			if (alphaMult < 1.f)
				roleBasedCol = Esp::ScaleAlpha(roleBasedCol, alphaMult);
		}

		// Clean-Farben: Name in ruhigem Weiss statt kraeftigem Rollen-Rot.
		// Die Rolle ("[Robber]") bleibt weiter in ihrer Akzentfarbe -- so
		// traegt ein Element die Farbe, der Rest wird ruhig und gut lesbar.
		if (pcfg.CleanColors) {
			roleBasedCol = IM_COL32(236, 242, 250, 255);
			if (alphaMult < 1.f)
				roleBasedCol = Esp::ScaleAlpha(roleBasedCol, alphaMult);
		}

		// Top: name + clan tag
		topSegs.clear();
		if (pcfg.Names && !ent.nicknameUtf8.empty())
			topSegs.push_back({ ent.nicknameUtf8, roleBasedCol });
		if (pcfg.Names && !ent.clanTagUtf8.empty())
			topSegs.push_back({ " <" + ent.clanTagUtf8 + ">", roleBasedCol });

		float topY = boxValid ? (minY - 6.f) : screenPos.y;
		if (!topSegs.empty()) {
			segFull.clear();
			for (const auto& s : topSegs) segFull += s.text;
			ImVec2 sz = MeasureText(segFull.c_str(), fontSize);
			topY -= sz.y;
			drawSegLine(topSegs, topY);
		}

		// Bottom: weapon sprite + weapon name + distance
		float botY = boxValid ? (maxY + 8.f) : (screenPos.y + 14.f);
		{
			const std::string& weapStr = ent.weaponNameUtf8;
			char distBuf[32]{};
			if (pcfg.Distance)
				snprintf(distBuf, sizeof(distBuf), "%.1f m", distF);

			float spriteW = 0.f, spriteH = 0.f;
			WeaponSprites::SpriteInfo sprite{};
			if (pcfg.WeaponEsp && pcfg.WeaponSprite && !weapStr.empty()) {
				sprite = WeaponSprites::Get(weapStr);
				if (sprite.srv) {
					spriteH = fontSize + 2.f;
					spriteW = spriteH * ((float)sprite.width / (float)sprite.height);
				}
			}

			// Measure the full bottom line to center it
			float totalW = 0.f;
			if (sprite.srv) totalW += spriteW + 3.f;
			ImVec2 weapSz{};
			if (pcfg.WeaponEsp && !weapStr.empty()) {
				weapSz = MeasureText(weapStr.c_str(), fontSize);
				totalW += weapSz.x;
			}
			ImVec2 distSz{};
			if (distBuf[0]) {
				distSz = MeasureText(distBuf, fontSize);
				if (totalW > 0.f) totalW += 6.f;
				totalW += distSz.x;
			}

			if (totalW > 0.f) {
				float cx = textX - totalW * 0.5f;
				if (sprite.srv) {
					dl->AddImage((ImTextureID)sprite.srv,
						ImVec2(cx, botY), ImVec2(cx + spriteW, botY + spriteH));
					cx += spriteW + 3.f;
				}
				if (pcfg.WeaponEsp && !weapStr.empty()) {
					ImU32 wc = weapCol;
					if (pcfg.CleanColors) {
						wc = IM_COL32(205, 212, 224, 255);  // gedaempftes Hellgrau
						if (alphaMult < 1.f) wc = Esp::ScaleAlpha(wc, alphaMult);
					}
					Esp::DrawOutlinedText(dl, ImVec2(cx, botY), wc,
						font, fontSize, weapStr.c_str());
					cx += weapSz.x;
				}
				if (distBuf[0]) {
					if (pcfg.WeaponEsp && !weapStr.empty()) cx += 6.f;
					ImU32 dc = distCol;
					if (pcfg.CleanColors) {
						dc = IM_COL32(176, 185, 200, 255);  // ruhiges Grau
						if (alphaMult < 1.f) dc = Esp::ScaleAlpha(dc, alphaMult);
					}
					Esp::DrawOutlinedText(dl, ImVec2(cx, botY), dc,
						font, fontSize, distBuf);
				}
				botY += std::max(spriteH, (float)fontSize) + 2.f;
			}
		}

		// State indicators line
		stateSegs.clear();
		if (pcfg.VisCheck || pcfg.WallCheck)
		{
			const ImU32 visBadgeCol = ent.visible
				? Esp::D2DColorToImU32(pcfg.VisibleColour)
				: Esp::D2DColorToImU32(pcfg.HiddenColour);
			stateSegs.push_back({ ent.visible ? "[VIS]" : "[WALL]", visBadgeCol });
		}
		if (pcfg.Health && ent.healthKnown)
			stateSegs.push_back({ "[" + std::to_string((int)ent.health) + "hp]", hpTxtCol });
		if (pcfg.ShowFiring && ent.isFiring)
			stateSegs.push_back({ "[FIRE]", fireCol });
		if (pcfg.ShowReloading && ent.isReloading)
			stateSegs.push_back({ "[RLD]", reloadCol });
		if (pcfg.ShowArmor && (ent.hasArmor || ent.armor > 0.f))
		{
			if (pcfg.ShowArmorValue && ent.armor > 0.f)
				stateSegs.push_back({ "[ARM:" + std::to_string((int)ent.armor) + "]", armorCol });
			else
				stateSegs.push_back({ "[ARM]", armorCol });
		}
		if (pcfg.ShowStamina && ent.stamina >= 0.f)
		{
			const ImU32 stmCol = Esp::D2DColorToImU32(pcfg.StaminaColour);
			stateSegs.push_back({ "[STM:" + std::to_string((int)ent.stamina) + "]", stmCol });
		}
		if (pcfg.ShowState)
		{
			if (ent.isKnockedDown) stateSegs.push_back({ "[KD]", stateCol });
			if (ent.isKnockedOut) stateSegs.push_back({ "[KO]", stateCol });
			if (ent.isSurrendered) stateSegs.push_back({ "[SUR]", stateCol });
			if (ent.isHandcuffed) stateSegs.push_back({ "[HC]", stateCol });
		}
		if (pcfg.HiddenPlayerEsp && snapshot->world &&
			snapshot->world->hiddenEntityIds.count(ent.entityId))
			stateSegs.push_back({ "[HIDING]", IM_COL32(255, 165, 0, 255) });
		if (pcfg.ShowRole)
		{
			ImU32 roleTextCol = roleCol;
			if (pcfg.ExpRoleColors && !roleLabel.empty()) {
				if (roleLabel == "Criminal")
					roleTextCol = Esp::D2DColorToImU32(pcfg.CriminalColour);
				else if (roleLabel == "Police Officer")
					roleTextCol = Esp::D2DColorToImU32(pcfg.PoliceColour);
				else if (roleLabel == "Civilian")
					roleTextCol = Esp::D2DColorToImU32(pcfg.CivilianColour);
				else if (roleLabel == "Hubber")
					roleTextCol = Esp::D2DColorToImU32(pcfg.HubberColour);
				if (alphaMult < 1.f)
					roleTextCol = Esp::ScaleAlpha(roleTextCol, alphaMult);
			}
			if (!roleLabel.empty())
				stateSegs.push_back({ "[" + roleLabel + "]", roleTextCol });
		}
		if (ent.bagValue > 0) {
			const char* bagTag = (ent.role != 0 && ent.roleName == "Police Officer")
				? "CBAG" : "RBAG";
			stateSegs.push_back({ "[" + std::string(bagTag) + ":$"
				+ std::to_string(ent.bagValue) + "]",
				IM_COL32(120, 255, 140, 255) });
		}
		if (pcfg.WeaponEsp && ent.equipValue > 0)
			stateSegs.push_back({ "[EQ:$" + std::to_string(ent.equipValue) + "]", IM_COL32(150, 190, 255, 255) });
		if (pcfg.ShowState)
		{
			if (ent.inVehicle) stateSegs.push_back({ "[V]", stateCol });
			else if (ent.isCrouching) stateSegs.push_back({ "[C]", stateCol });
			else if (ent.isSprinting) stateSegs.push_back({ "[S]", stateCol });
			if (ent.healthKnown && ent.criticalHealth > 0.f && ent.health <= ent.criticalHealth)
				stateSegs.push_back({ "[!]", stateCol });
		}
		if (!stateSegs.empty())
			botY = drawSegLine(stateSegs, botY);

		// Looking-at-you detection
		if ((pcfg.LookingAtYou || pcfg.LookingAlert) && haveLocalPosition)
		{
			const float dx = localPos.x - entPos.x;
			const float dy = localPos.y - entPos.y;
			const float dz = localPos.z - entPos.z;
			const float len = std::sqrt(dx * dx + dy * dy + dz * dz);
			if (len > 0.01f)
			{
				const float invLen = 1.f / len;
				const float dot = ent.lookDirection.x * dx * invLen
					+ ent.lookDirection.y * dy * invLen
					+ ent.lookDirection.z * dz * invLen;
				if (dot > 0.90f)
				{
					if (pcfg.LookingAtYou) {
						lookSeg.clear();
						lookSeg.push_back({ "[LOOKING]", lookCol });
						botY = drawSegLine(lookSeg, botY);
					}
					if (pcfg.LookingAlert) {
						if (ent.nicknameUtf8.empty())
							lookingNames.push_back("Entity " + std::to_string(ent.entityId));
						else
							lookingNames.push_back(ent.nicknameUtf8);
					}
				}
			}
		}
	}

	// Gegner-Zaehler oben mittig: zeigt wie viele Gegner gerade gerendert werden.
	if (pcfg.EnemyCounter)
	{
		char cnt[32];
		std::snprintf(cnt, sizeof(cnt), "%d", enemyCount);
		char lbl[48];
		std::snprintf(lbl, sizeof(lbl), "%s: %s",
			(enemyCount == 1 ? "ENEMY" : "ENEMIES"), cnt);
		const ImVec2 disp = ImGui::GetIO().DisplaySize;
		const float cfs = baseFont->FontSize;
		const ImVec2 ts = baseFont->CalcTextSizeA(cfs, FLT_MAX, 0.f, lbl);
		const ImVec2 pos(disp.x * 0.5f - ts.x * 0.5f, disp.y * 0.035f);
		const ImU32 col = enemyCount > 0 ? IM_COL32(255, 80, 80, 255)
										 : IM_COL32(120, 200, 120, 255);
		dl->AddText(baseFont, cfs, pos, col, lbl);
	}

	if (pcfg.LookingAlert && !lookingNames.empty())
	{
		const WindowPlacement& savedAlert = ConfigInstance.Overlay.AlertWindow;
		if (savedAlert.Saved)
			ImGui::SetNextWindowPos(ImVec2(savedAlert.X, savedAlert.Y), ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSize(ImVec2(280.f, 0.f), ImGuiCond_FirstUseEver);
		ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(20, 0, 0, 200));
		ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(255, 50, 50, 200));
		ImGui::PushStyleColor(ImGuiCol_TitleBg, IM_COL32(140, 20, 20, 220));
		ImGui::PushStyleColor(ImGuiCol_TitleBgActive, IM_COL32(180, 30, 30, 230));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 2.f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 6.f);

		ImGui::Begin("Looking Alert", nullptr,
			ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize |
			ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);

		// Remember where the alert was dragged so it reopens there.
		{
			WindowPlacement& place = ConfigInstance.Overlay.AlertWindow;
			const ImVec2 wp = ImGui::GetWindowPos();
			place.Saved = true;
			place.X = wp.x;
			place.Y = wp.y;
		}

		const ImU32 alertCol = Esp::D2DColorToImU32(pcfg.LookingColour);
		for (const auto& name : lookingNames)
		{
			std::string line = name + " is looking at you!";
			ImGui::TextColored(ImColor(alertCol).Value, "%s", line.c_str());
		}

		ImGui::End();
		ImGui::PopStyleVar(2);
		ImGui::PopStyleColor(4);
	}

	// Wallet / bag value HUD. Values are read by the inventory worker once a
	// second, so this window only formats the published state. Suppressed in
	// battle mode so only player ESP remains on screen.
	if (pcfg.ExpMoneyHud && !ConfigInstance.Overlay.BattleMode &&
		snapshot->inventory && snapshot->inventory->valid)
	{
		const auto& inv = *snapshot->inventory;
		ImGui::SetNextWindowPos(ImVec2(20.f, 106.f), ImGuiCond_FirstUseEver);
		ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(12, 16, 26, 225));
		ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(255, 200, 75, 190));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.f, 8.f));

		ImGui::Begin("##MoneyCountHud", nullptr,
			ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
			ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing |
			ImGuiWindowFlags_NoNav);

		ImGui::TextColored(ImVec4(1.0f, 0.84f, 0.30f, 1.0f), "COINS : $%d", inv.coins);
		if (inv.cryptoCoins > 0)
			ImGui::TextColored(ImVec4(0.45f, 0.88f, 1.0f, 1.0f), "CRYPTO : %d", inv.cryptoCoins);
		ImGui::TextColored(ImVec4(0.60f, 0.96f, 0.65f, 0.95f),
			"BAG VALUE : $%d (Cash $%d / Items $%d)",
			inv.inventoryTotalValue, inv.inventoryCashValue, inv.inventoryItemsValue);
		if (inv.equipValue > 0 || inv.vehicleTotalValue > 0)
			ImGui::TextColored(ImVec4(0.75f, 0.82f, 0.92f, 0.90f),
				"EQUIP : $%d  |  VEH : $%d", inv.equipValue, inv.vehicleTotalValue);

		ImGui::End();
		ImGui::PopStyleVar(3);
		ImGui::PopStyleColor(2);
	}

	// Hier stand ein Overlay-Panel mit den Container-Inhalten.  Entfernt: Fast
	// Reveal soll im Spiel selbst aufdecken, nicht in einer zweiten Anzeige
	// daneben.  Der Patch dafuer sitzt in PatchRevealDescriptions.

	} catch (const std::exception& e) {
		DLOG("DrawPlayers EXCEPTION #%d: %s", drawCount, e.what());
	} catch (...) {
		DLOG("DrawPlayers UNKNOWN EXCEPTION #%d", drawCount);
	}
}

void DrawBvhDebug()
{
	if (!ConfigInstance.Player.ShowBvh) return;

	const auto scenePtr = RobRunReader::GetBvhScene();
	const CollisionBVH::Scene& scene = *scenePtr;
	if (!scene.valid || scene.nodes.empty()) return;

	const ImVec2 display = ImGui::GetIO().DisplaySize;
	const int screenW = (int)display.x;
	const int screenH = (int)display.y;
	if (screenW <= 0 || screenH <= 0) return;

	Matrix4x4 vp{};
	if (!RobRunReader::ResolveViewProjection(vp, screenW, screenH)) return;

	const auto snapshot = RobRunReader::GetSnapshot();
	if (!snapshot) return;
	const Vector3 cam = snapshot->localPosition;
	const float maxDist = (float)ConfigInstance.Player.BvhDrawDist;
	const float maxDistSq = maxDist * maxDist;

	ImDrawList* dl = ImGui::GetBackgroundDrawList();
	const ImU32 col = IM_COL32(0, 255, 255, 80);

	for (const auto& node : scene.nodes) {
		if (!node.isLeaf()) continue;

		const float cx = (node.aabbMin.x + node.aabbMax.x) * 0.5f;
		const float cy = (node.aabbMin.y + node.aabbMax.y) * 0.5f;
		const float cz = (node.aabbMin.z + node.aabbMax.z) * 0.5f;
		const float dx = cx - cam.x, dy = cy - cam.y, dz = cz - cam.z;
		if (dx*dx + dy*dy + dz*dz > maxDistSq) continue;

		Vector3 corners[8] = {
			{node.aabbMin.x, node.aabbMin.y, node.aabbMin.z},
			{node.aabbMax.x, node.aabbMin.y, node.aabbMin.z},
			{node.aabbMax.x, node.aabbMax.y, node.aabbMin.z},
			{node.aabbMin.x, node.aabbMax.y, node.aabbMin.z},
			{node.aabbMin.x, node.aabbMin.y, node.aabbMax.z},
			{node.aabbMax.x, node.aabbMin.y, node.aabbMax.z},
			{node.aabbMax.x, node.aabbMax.y, node.aabbMax.z},
			{node.aabbMin.x, node.aabbMax.y, node.aabbMax.z},
		};

		Vector2 sc[8];
		bool allOk = true;
		for (int i = 0; i < 8; ++i) {
			if (!RobRunReader::ProjectWorld(vp, corners[i], screenW, screenH, sc[i])) {
				allOk = false; break;
			}
		}
		if (!allOk) continue;

		static const int edges[12][2] = {
			{0,1},{1,2},{2,3},{3,0},
			{4,5},{5,6},{6,7},{7,4},
			{0,4},{1,5},{2,6},{3,7},
		};
		for (const auto& e : edges)
			dl->AddLine(ImVec2(sc[e[0]].x, sc[e[0]].y),
			            ImVec2(sc[e[1]].x, sc[e[1]].y), col, 1.0f);
	}
}
