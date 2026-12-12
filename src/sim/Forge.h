// Hearthforge - forge by hand at Skyrim's forge.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
#pragma once

#include "Math.h"

#include <array>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

// The forging's rules, as the preview plays them: plain C++, no game code (tests/forge_test.cpp plays it by script).
//
// Everything is read from the item, nothing is set per item: its mesh, its weapon type or body slot, its material
// keyword and its damage or armor rating. A blade starts as a billet (its own steel, short and thick) and is drawn out,
// then each edge bevelled, then quenched; armor starts as an ingot (the piece's own metal) drawn out to a rough piece,
// raised to its shape and planished smooth. One heat a pass: bring it up in the fire, take it to the anvil, strike the
// glowing mark while the hammer is up, back to the fire. The work is judged at the end: Crude, Plain, Fine, Superb or
// Masterwork.
//
// The world is the preview's: metres, y up, the forge marker's own space (the game's, turned y up: (x, z, -y) x 0.01428).
// The plugin draws it in the lab with the marker at its origin.
namespace hf
{
	using V = hb::Vec3;
	using Q = hb::Quat;

	inline constexpr double kPi = 3.14159265358979323846;
	inline constexpr double kUnit = 0.01428;  // metres in a game unit

	struct M3  // rows
	{
		double m[3][3]{ { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
		static M3 Rows(const V& a, const V& b, const V& c);
		static M3 Cols(const V& a, const V& b, const V& c);
		static M3 Of(const Q& q);
		V         Row(int r) const { return { m[r][0], m[r][1], m[r][2] }; }
		V         Col(int c) const { return { m[0][c], m[1][c], m[2][c] }; }
		V         operator*(const V& v) const;
		M3        operator*(const M3& o) const;
		M3        T() const;
		Q         ToQuat() const;
	};
	Q    Basis(const V& x, const V& y, const V& z);  // three's makeBasis: the columns
	Q    AxisAngle(const V& axis, double a);
	Q    FromUnit(const V& from, const V& to);
	Q    Slerp(const Q& a, const Q& b, double t);
	V    Lerp(const V& a, const V& b, double t);

	// ------------------------------------------------------------------ what the item is made of
	struct Metal
	{
		std::string name = "steel (no known keyword)";
		double      lo = 0.60, hi = 0.82;  // its working heat
		double      heat = 1.0, cool = 1.0;  // how fast it takes the heat, and gives it up
	};
	struct MetalRow
	{
		const char* keyword;
		Metal       metal;
	};
	const std::vector<MetalRow>& BuiltinMetals();

	inline constexpr double kQuench[2] = { 0.44, 0.58 };  // cherry red, for every metal
	inline constexpr double kDone = 0.9;
	inline constexpr double kQCut[5] = { 0, 0.45, 0.70, 0.85, 0.94 };
	inline constexpr const char* kQualities[5] = { "Crude", "Plain", "Fine", "Superb", "Masterwork" };
	const char* HeatName(double a_h);

	// ------------------------------------------------------------------ the smithy (the preview's world)
	inline const V kFire{ -0.15, 1.5, -2.35 };
	inline const V kAnvilFace{ 1.084, 0.846, -0.26 };  // the middle of its face
	inline const V kWater{ 1.352, 0.3296, 0.566 };     // the trough's water
	V AnvilAxis();   // the anvil's length (the horn's way)
	V TroughAxis();
	inline constexpr double kFov = 40.0;  // degrees, up and down

	// ------------------------------------------------------------------ the item's mesh
	struct Part
	{
		std::vector<float>         pos;  // x y z a vertex
		std::vector<float>         nrm;  // (may be empty)
		std::vector<std::uint32_t> idx;  // three a triangle
		std::size_t                Count() const { return pos.size() / 3; }
	};

	enum class Phase
	{
		Ask,
		Heat,
		Forge,
		Quench,
		Result
	};

	struct Event
	{
		enum class Type
		{
			Sound,   // name: hammer1..4, take1, take2, bellows, drop1, drop2, quench, water, create, ok, focus
			Burst,   // sparks: at pos, n of them, speed, colour (linear, bright), up, life, floor (y)
			Puff,    // steam: at pos, n, spread
			Flash,   // a word on the gauge: text, colour (ok, bad, ember, legend or none), for t seconds
			Toast,   // a line across the middle
			Done     // the result is in (Result())
		};
		Type                  type = Type::Sound;
		std::string           text;
		double                vol = 1, rate = 1;
		V                     pos;
		int                   n = 0;
		double                speed = 0, up = 1.2, life = 0.7, floor = -1e9, spread = 0.1;
		std::array<double, 3> col{ 1, 1, 1 };
		std::string           colour;
		double                t = 1.4;
	};

	struct Pose
	{
		V      p;
		Q      q;
		double s = 1.0;
		V      Apply(const V& a_local) const { return p + q.Rotate(a_local * s); }
	};

	struct Ray
	{
		V o, d;
	};

	struct Card
	{
		int                                       qi = 1;
		double                                    overall = 0.0;
		std::vector<std::pair<std::string, double>> rows;  // what it was judged on (English), 0..1
		std::string                               verdict;
		double                                    stat0 = 0, stat1 = 0;  // the item's damage or armor before and after
	};

	// The gauge and the help line, as the preview's HUD has them (English: the plugin translates)
	struct Hud
	{
		std::string title, sub, subColour, hint;
		double      n = 0, z0 = 0, z1 = 0, s0 = -1, s1 = -1;
		int         pips = 0, pipsOn = 0, pipsHalf = -1;
		bool        quench = false;
		double      shape = 0, steel = 0, blows = 0;
	};

	// ------------------------------------------------------------------ the work
	class Forge
	{
	public:
		Forge();

		// The item. A blade's parts are in its canonical frame (metres: x across it, y toward the tip, z through it), the
		// blade running y0 to y1 (what's short of y0 is the hilt); armor's are in the world's axes (the game's turned y
		// up, metres), with the body slot (30 head, 32 body, 33 hands, 37 feet, 39 shield). False: nothing to work on it.
		bool BuildBlade(std::vector<Part> a_parts, double a_y0, double a_y1, double a_zc, const Metal& a_metal);
		bool BuildArmor(std::vector<Part> a_parts, int a_slot, const Metal& a_metal);
		void Start();  // By Hand: to the fire

		// every frame: the pointer (pixels) and what's held (the left button, the controller's trigger)
		void SetScreen(double a_w, double a_h) { m_sw = a_w, m_sh = a_h; }
		void SetPointer(double a_x, double a_y) { m_mx = a_x, m_my = a_y; }
		void Press();    // a click (or the trigger): a blow at the anvil; held, the bellows at the fire, the plunge at the trough
		void Release() { m_held = false; }
		void MoveOn();  // Space: out of the fire to the anvil or trough, or back to the fire
		void Look(double a_dx, double a_dy);  // right-drag (pixels), or the right stick
		void Step(double a_dt);  // (not while the game's paused under a box: the work waits)
		std::vector<Event> TakeEvents();

		// what's drawn: the work's own vertices now (its frame), and where it is
		Phase                            phase() const { return m_phase; }
		bool                             isArmor() const { return m_armor; }
		const std::vector<Part>&         parts() const { return m_parts; }
		const std::vector<std::vector<float>>& now() const { return m_now; }   // positions a part
		const std::vector<std::vector<float>>& nowNrm() const { return m_nowN; }  // normals a part (computed)
		const std::vector<std::uint32_t>& drawnIdx(std::size_t a_part) const;  // a blade's triangles without its hilt while it's worked
		bool                             hiltShown() const { return m_hiltShown; }
		bool                             polished() const { return m_polish >= 1.0; }
		const Pose&                      pose() const { return m_pose; }
		const M3&                        frameR() const { return m_R; }  // armor: world axes -> the work's
		const V&                         frameC() const { return m_C; }
		// the work's heat in cells over its own frame, for its glow: nx across, ny along (blade 1 x S, armor Rx x Ry);
		// the frame's origin and its two axes (local, each over its length: x 0..1 across, y 0..1 along)
		void HeatGrid(int& a_nx, int& a_ny, std::array<float, 12>& a_cells, V& a_o, V& a_x, V& a_y) const;
		double                           scaleLook() const { return m_scaleLook; }  // the scale on it (1 raw, 0 cleaned)
		// armor not yet struck: still the ingot (drawn as the recipe's own ingot), the size it is (along, across, up)
		bool                             untouched() const;
		const std::array<double, 3>&     ingot() const { return m_ingot; }
		double                           meanHeat() const;
		double                           fire() const { return m_fire; }
		double                           pumpVis() const { return m_pumpVis; }
		bool                             pumping() const { return m_pumping; }
		double                           quenchDepth() const { return m_quenchDepth; }
		bool                             steaming() const;
		double                           steamLevel() const { return m_steam; }
		double                           flashLight() const { return m_flashLight; }
		const V&                         flashAt() const { return m_flashAt; }
		double                           workGlow(V& a_at) const;
		// the camera (the world), its look-around already in it
		const V&                         camPos() const { return m_camPos; }
		const V&                         camLook() const { return m_camLookShaken; }
		// the tools: the hammer (shown at the anvil) and the tongs (gripping the tang, or the ingot's end)
		bool                             hammerShown() const { return m_phase == Phase::Forge; }
		Pose                             hammerPose() const;
		bool                             tongsShown() const { return m_phase != Phase::Result && m_phase != Phase::Ask; }
		Pose                             tongsPose() const;
		// the live mark (world) and how big it's drawn (its ring's radius, world), its face's normal
		bool                             markShown(V& a_at, V& a_normal, double& a_r) const;
		double                           ready() const { return m_ready; }
		Hud                              hud() const;
		const Card&                      card() const { return m_card; }
		int                              pass() const { return m_pass; }
		int                              passes() const { return 3; }
		const char*                      passName(int a_k) const;
		int                              heats() const { return m_heats; }
		int                              par() const { return m_par; }
		int                              slot() const { return m_slot; }
		double                           size() const { return m_size; }
		const V&                         showFace() const { return m_sF; }
		const V&                         showUp() const { return m_sU; }
		const Metal&                     metal() const { return m_metal; }
		bool                             forQuench() const { return m_forQuench; }
		double                           t() const { return m_t; }
		std::string                      Describe() const;  // for the log: what was read from the mesh
		void                             SetCardTop(double a_px) { m_cardTop = a_px; }  // the result card's top (pixels): the piece is shown above it

		// for the tests
		double shapeProgress() const;
		double steelScore() const;
		double blowScore() const;
		int    activeMark() { return CurMark(); }
		V      markWorld(int a_k) { return m_pose.Apply(MarkLocal(a_k, m_pass)); }
		bool   Project(const V& a_w, double& a_x, double& a_y) const;
		void   Finish();

	private:
		// the blade
		double Smp(const std::vector<double>& a, double u) const;
		double PY(double u) const;
		double PXs(double u, int s) const;
		double PZ(double u) const;
		const std::vector<double>& LenTable() const;
		double YAt(double u) const;
		double HwAt(double u, int s) const;
		double CxAt(double u) const;
		double HtAt(double u) const;
		double UFromY(double y) const;
		std::vector<double>& PassArr(int k);
		const std::vector<double>& PassArrC(int k) const;
		// both
		void   Morph();
		void   Normals();
		void   PickMark();
		void   PickMarkArmor();
		int    CurMark();
		V      MarkLocal(int i, int pass);
		V      ArmorMark(int i) const;
		V      VPos(int pi, int v) const;
		double UnderAt(const V& p) const;
		bool   SeenFromForge(const V& m, const V& anchor);
		double SlideOut() const;
		Pose   PoseHeat() const;
		Pose   PoseAnvil();
		Pose   PoseQuench() const;
		Pose   PoseShow() const;
		void   PlaceWork(double dt, bool snap);
		void   CamFor(Phase ph, V& pos, V& look);
		void   MoveCam(double dt, bool snap);
		void   SetPhase(Phase ph);
		void   StepHeat(double dt);
		void   StepForge(double dt);
		void   StepQuench(double dt);
		void   TakeOut();
		bool   AimLocal(V& a_local, V& a_world, bool& a_onWork);
		Ray    PointerRay() const;
		bool   MarkOnScreen(int k, double& x, double& y, double& r, V& world);
		void   Strike();
		void   StrikeArmor(const V& local, const V& world, double f, int q);
		double MeanHeatNear(const V& p) const;
		void   FinishArmor();
		void   QuenchScores(double& heatK, double& timing, double& straight, double& total) const;
		bool   RayWork(const Ray& a_localRay, V& a_hit) const;  // the nearest of the work's drawn triangles
		void   Flash(const std::string& a_text, const std::string& a_colour = "", double a_t = 1.4);
		void   Toast(const std::string& a_text);
		void   Sound(const char* a_name, double a_vol, double a_rate = 1.0);
		void   Burst(const V& pos, int n, double speed, std::array<double, 3> col, double up = 1.2, double life = 0.7, double floor = -1e9);
		void   Puff(const V& pos, int n, double spread = 0.1);
		double Rnd(double a = 0, double b = 1) { return std::uniform_real_distribution<double>(a, b)(m_rng); }

		std::mt19937 m_rng{ 20261212 };
		std::vector<Event> m_events;

		// what was read from the mesh
		bool                            m_armor = false;
		Metal                           m_metal;
		std::vector<Part>               m_parts;
		std::vector<std::vector<float>> m_now, m_nowN;
		int                             m_S = 4;  // marks a pass (cells, for armor)
		std::vector<double>             m_heat, m_burn;
		double                          m_warp = 0, m_polish = 0, m_scaleLook = 1;
		bool                            m_dirty = true;
		int                             m_par = 4;
		double                          m_hs = 1.6;  // how much bigger it's shown in the fire
		double                          m_y0 = 0, m_y1 = 1, m_zc = 0, m_cx0 = 0, m_yMin = 0;
		// blade
		static constexpr int            kNS = 32, kYN = 96;
		double                          m_L = 1, m_Wb = 0.01, m_Tb = 0.01, m_Lf = 0.5;
		std::vector<double>             m_cx, m_hwL, m_hwR, m_ht;
		std::vector<double>             m_draw, m_bevL, m_bevR;  // bev -1 and +1
		struct BladePart
		{
			std::vector<float>         U, bil;
			std::vector<std::int8_t>   side;
			std::vector<std::uint8_t>  bl;
			std::vector<std::uint32_t> bladeIdx;
		};
		std::vector<BladePart>          m_bp;
		mutable std::vector<double>     m_yc;
		mutable std::vector<double>     m_ysig;
		bool                            m_hiltShown = false;
		// armor
		struct ArmorPart
		{
			std::vector<float>        orig, sheet, block, nrm0, dent;
			std::vector<std::int16_t> CI;
			std::vector<float>        CW;
		};
		std::vector<ArmorPart>          m_ap;
		std::vector<double>             m_flat, m_raise, m_plan;
		std::vector<std::vector<std::array<double, 3>>> m_reps;  // a cell's marks: part, vertex, height
		int                             m_Rx = 2, m_Ry = 3, m_slot = 32, m_loops = 0;
		M3                              m_R;
		V                               m_C, m_sF{ 0, 1, 0 }, m_sU{ 0, 0, 1 };
		double                          m_Lx = 0.3, m_Ly = 0.4, m_size = 0.4;
		std::array<double, 3>           m_ingot{};

		// the play
		Phase  m_phase = Phase::Ask;
		double m_t = 0;
		double m_sw = 1920, m_sh = 1080, m_mx = 960, m_my = 540, m_lastMx = 960, m_lastMy = 540;
		bool   m_held = false, m_leaving = false, m_forQuench = false, m_flipped = false, m_between = false;
		int    m_pass = 0, m_heats = 0, m_active = -1, m_repK = 0;
		double m_slide = -0.07, m_fire = 0, m_pumpT = 0, m_pumpVis = 0, m_bellowsAt = -9, m_ready = 1, m_jit = 0;
		bool   m_pumping = false, m_wasPumping = false;
		bool   m_haveAnchorY = false, m_haveAnchorA = false;
		double m_anchorY = 0;
		V      m_anchorA;
		int    m_blows = 0, m_cold = 0, m_offHits = 0;
		double m_blowScore = 0, m_returnAt = 0, m_finishAt = 0;
		double m_quenchDepth = 0, m_plungedAt = -1, m_plungeHeat = 0, m_quenchOut = -1, m_outHeat = 1, m_agit = 0, m_quenchTime = 0, m_steam = 0;
		double m_swing = 0, m_hamLift = 0.2, m_shake = 0, m_flashLight = 0;
		V      m_strikeAt, m_hamPos, m_flashAt;
		double m_lookYaw = 0, m_lookPitch = 0;
		std::string m_msg, m_msgC;
		double m_msgT = 0;
		double m_cardTop = -1;
		Pose   m_pose;
		V      m_camPos{ 1.75, 1.7, 1.85 }, m_camLook{ -0.05, 0.75, -1.25 }, m_camLookShaken{ -0.05, 0.75, -1.25 };
		Card   m_card;
	};
}
