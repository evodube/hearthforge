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
// Everything is read from the item, nothing is set per item: its mesh, its weapon type, its material
// keyword and its damage. Melee weapons only: a blade starts as a billet (its own steel, short and thick) and is drawn
// out, then each edge bevelled, then quenched. A head (a war axe's, a battleaxe's, a mace's, a warhammer's) starts
// gathered round its eye and each way it reaches out from the haft is drawn out, then each face dressed, then quenched. One heat a pass: bring it up in the fire, take it to the anvil, strike the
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
	inline constexpr double kTongJawLen = 0.166;  // the game's tongs: their jaws reach this far from their middle
	inline constexpr double kTongBite = 0.04;     // how far their jaws' tips take hold onto the work's near end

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

	// The game stacks two of a weapon when their tempering (health) is the same, whatever they're called: a Masterwork one and
	// one improved at the grindstone to the same level became two of whichever was in the pack first. So each grade's health
	// is a hair over the level it stands for (0.015 damage at the most), which keeps every grade, and the game's own, apart.
	// Given the health it has: the same with its grade's hair (put right again after the grindstone has set it anew). One that
	// isn't at a level (another mod's wear and tear) is left as it is.
	inline float GradeHealth(float a_health, int a_grade)
	{
		const float level = std::round(a_health * 10.0f) / 10.0f;
		if (a_grade < 2 || a_grade > 4 || level < 1.05f || std::abs(a_health - level) > 0.0025f) {
			return a_health;
		}
		return level + 0.0005f * static_cast<float>(a_grade - 1);
	}

	// A line with gaps, still in English: the line, then what fills it, for whoever shows it to translate each and put them
	// together (glued together here, "Pass 2 of 3: draw it out..." was a line no translation file could have)
	inline std::string Gaps(std::string a_line, std::initializer_list<std::string> a_fill)
	{
		for (const auto& f : a_fill) {
			a_line += '\x1f';
			a_line += f;
		}
		return a_line;
	}
	// It put together, each part through a_tr (numbers as they are). {} is the next one, {0} {1} by number.
	template <class Fn>
	std::string Say(const std::string& a_s, Fn a_tr)
	{
		std::vector<std::string> part(1);
		for (const char c : a_s) {
			if (c == '\x1f') {
				part.emplace_back();
			} else {
				part.back() += c;
			}
		}
		const std::string t = a_tr(part[0]);
		if (part.size() == 1) {
			return t;
		}
		std::string out;
		std::size_t next = 1;
		for (std::size_t i = 0; i < t.size(); ++i) {
			std::size_t k = 0, len = 0;
			if (t.compare(i, 2, "{}") == 0) {
				k = next++, len = 2;
			} else if (t[i] == '{' && i + 2 < t.size() && t[i + 1] >= '0' && t[i + 1] <= '9' && t[i + 2] == '}') {
				k = static_cast<std::size_t>(t[i + 1] - '0') + 1, len = 3;
			}
			if (!len) {
				out += t[i];
				continue;
			}
			if (k < part.size()) {
				out += part[k].find_first_not_of("0123456789") == std::string::npos ? part[k] : a_tr(part[k]);
			}
			i += len - 1;
		}
		return out;
	}

	// ------------------------------------------------------------------ the smithy (the preview's world)
	inline const V kFire{ -0.15, 1.5, -2.35 };
	inline const V kAnvilFace{ 1.084, 0.846, -0.26 };  // the middle of its face
	inline const V kWater{ 1.3464, 0.34, 0.5615 };   // the trough's water: the horse trough's own (0.236 m in its mesh) raised to 0.34, so a head goes all under
	inline constexpr double kTroughFloor = 0.08;      // the trough's floor under its water (its mesh's): the work held off it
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

	// A head's reading, from the game's detection (the plugin's): its parts are in the head's frame (metres: y up the haft
	// toward the head; an axe's bits face x, a warhammer's head runs along x; a mace's flanges round the haft in x-z)
	struct HeadSpec
	{
		enum class Family
		{
			Axe,     // war axes, battleaxes: a bit (or two), and a poll if it reaches out
			Hammer,  // warhammers: the face and its back
			Mace     // maces: the flanges
		};
		Family              family = Family::Axe;
		double              y0 = 0, y1 = 0;  // an axe: its edge's span along the haft; a mace or warhammer: its head's
		double              haftR = 0;       // a mace's or warhammer's haft (an axe's is read from its mesh)
		std::vector<int>    bits;            // an axe: the ways its bits face (x: -1, +1)
		std::vector<double> flanges;         // a mace: its flanges' ways round the haft (radians in x-z: atan2(z, x))
		bool                pick = false;    // a pick (a war pick, a pickaxe): worked as a mace whose flanges are its one or two spikes
	};

	struct Card
	{
		int                                       qi = 1;
		double                                    overall = 0.0;
		std::vector<std::pair<std::string, double>> rows;  // what it was judged on (English), 0..1
		std::string                               verdict;
		double                                    stat0 = 0, stat1 = 0;  // the item's damage before and after
		int                                       earned = -1;  // what the work itself earned, when the smith's rank held it lower (else -1)
	};

	// The gauge and the help line, as the preview's HUD has them (English: the plugin translates)
	struct Hud
	{
		std::string title, sub, subColour, hint;
		// the forged plate's parts: the metal's colour by name and how hot it is (0..1), what that means now (or the
		// message), and what the band on the bar is for
		std::string heatName, status, zoneLabel;
		double      heat = 0;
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
		// blade running y0 to y1 (what's short of y0 is the hilt). False: nothing to work on it.
		bool BuildBlade(std::vector<Part> a_parts, double a_y0, double a_y1, double a_zc, const Metal& a_metal);
		// A head: its parts in its frame (see HeadSpec). False: no head to work on it.
		bool BuildHead(std::vector<Part> a_parts, const HeadSpec& a_spec, const Metal& a_metal);
		bool head() const { return m_head; }
		HeadSpec::Family family() const { return m_family; }
		// the best it can come out: one above the smith's own rank (1 Plain .. 4 Masterwork)
		void SetQualityCap(int a_qi) { m_qMax = a_qi < 1 ? 1 : a_qi > 4 ? 4 : a_qi; }
		int  qualityCap() const { return m_qMax; }
		bool             pick() const { return m_pick; }
		void Start();  // By Hand: to the fire

		// every frame: the pointer (pixels) and what's held (the left button, the controller's trigger)
		void SetScreen(double a_w, double a_h) { m_sw = a_w, m_sh = a_h; }
		void SetPointer(double a_x, double a_y) { m_mx = a_x, m_my = a_y; }
		void Press();    // a click (or the trigger): a blow at the anvil; held, the bellows at the fire, the plunge at the trough
		void Release() { m_held = false; }
		void MoveOn();  // Space: out of the fire to the anvil or trough, or back to the fire
		void Look(double a_dx, double a_dy);  // right-drag (pixels), or the right stick
		void Turn(double a_dx, double a_dy);  // the finished blade, turned in the hand by a drag (pixels): all the way round
		void Step(double a_dt);  // (not while the game's paused under a box: the work waits)
		std::vector<Event> TakeEvents();

		// what's drawn: the work's own vertices now (its frame), and where it is
		Phase                            phase() const { return m_phase; }
		const std::vector<Part>&         parts() const { return m_parts; }
		const std::vector<std::vector<float>>& now() const { return m_now; }   // positions a part
		const std::vector<std::vector<float>>& nowNrm() const { return m_nowN; }  // normals a part (computed)
		const std::vector<std::uint32_t>& drawnIdx(std::size_t a_part) const;  // a blade's triangles without its hilt while it's worked
		bool                             hiltShown() const { return m_hiltShown; }
		bool                             polished() const { return m_polish >= 1.0; }
		const Pose&                      pose() const { return m_pose; }
		// the work's heat in cells over its own frame, for its glow: nx across, ny along (1 x S);
		// the frame's origin and its two axes (local, each over its length: x 0..1 across, y 0..1 along)
		void HeatGrid(int& a_nx, int& a_ny, std::array<float, 12>& a_cells, V& a_o, V& a_x, V& a_y) const;
		double                           scaleLook() const { return m_scaleLook; }  // the scale on it (1 raw, 0 cleaned)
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
		// the tools: the hammer (shown at the anvil) and the tongs (gripping the tang)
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
		const Metal&                     metal() const { return m_metal; }
		bool                             forQuench() const { return m_forQuench; }
		double                           t() const { return m_t; }
		std::string                      Describe() const;  // for the log: what was read from the mesh
		void                             SetCardTop(double a_px) { m_cardTop = a_px; }  // the result card's top (pixels): the blade is shown above it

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
		int    CurMark();
		V      MarkLocal(int i, int pass);
		V      VPos(int pi, int v) const;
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
		void   QuenchScores(double& heatK, double& timing, double& straight, double& total) const;
		bool   RayWork(const Ray& a_localRay, V& a_hit) const;  // the nearest of the work's drawn triangles
		// a head's strips: each way it reaches out from the haft, worked from the eye out
		struct Strip
		{
			V                   R, T;  // its way out, and its face's way (T = up the haft x R)
			bool                edged = true;
			double              rmax = 0, r0 = 0, Lr = 0;
			std::vector<double> wc, hwU, hwD, tc, htP, htN;  // its sections out along it: middle and half-sizes up and down the haft, and through
			double              wc0 = 0, tc0 = 0, hbU = 0, hbD = 0, TbP = 0, TbN = 0;  // the billet's
			int                 S = 1, off = 0;  // its marks, and where they start in a pass's
			std::vector<double> rc;               // how far out each point sits now (drawn)
			std::vector<double> ylo, yhi, tlo, thi;
		};
		struct HeadSec
		{
			double r, wc, hu, hd, tc, tp, tn;
		};
		struct MarkRef
		{
			int k = 0, j = 0;  // a mark's strip, and which along it
		};
		// the ingot: every piece starts as a bar of its metal, and the first blows draw it out into the billet (or the head's
		// lump); the shape shown follows the work's own progress slowly (m_sDraw...), so each blow forms in over a moment
		void    ShowNow();
		void    StepShown(double dt);
		void    MakeIngot();
		V       ToIngot(const V& p) const;
		V       IngotAt(const V& p, double d) const;
		double  IngotG(double d) const;
		V       GripLocal(double dy) const;
		V       OffTongs(V p) const;
		double  TongReach() const;
		double  Cu(double u) const;      // a blade's cell (0..1) at u
		double  MarkUB(int i) const;     // where a blade's mark i is (u)
		void    MorphHead();
		void    HeadTables();
		double  SegSmp(const std::vector<double>& a, const Strip& st, double u) const;
		double  HDraw(const Strip& st, double u) const;
		double  HKW(const Strip& st, double u) const;
		double  HKT(const Strip& st, double u, int f) const;
		double  HeadHb(const Strip& st, double u, int s) const;
		double  HeadTb(const Strip& st, double u, int f) const;
		double  HReach(const Strip& st, double u) const;
		double  UFromReach(const Strip& st, double r) const;
		HeadSec HeadAt(const Strip& st, double u) const;
		V       HeadLocal(const Strip& st, double r, double y, double t) const;
		double  MarkU(const MarkRef& m) const;
		V       HeadMark(int i, int top, double jit) const;
		int     NearestMarkHead(const V& p) const;
		Q       QHead(const Strip& st, const V& Rw, const V& Yw, const V& Tw) const;
		Pose    PoseAnvilHead();
		double  HeadUp() const;  // how far the head stands off its haft, bit and back
		void    LiftOffAnvil(Pose& a_t) const;  // nothing of it inside the anvil (its face, waist, stump)
		void   Flash(const std::string& a_text, const std::string& a_colour = "", double a_t = 1.4);
		void   Toast(const std::string& a_text);
		void   Sound(const char* a_name, double a_vol, double a_rate = 1.0);
		void   Burst(const V& pos, int n, double speed, std::array<double, 3> col, double up = 1.2, double life = 0.7, double floor = -1e9);
		void   Puff(const V& pos, int n, double spread = 0.1);
		double Rnd(double a = 0, double b = 1) { return std::uniform_real_distribution<double>(a, b)(m_rng); }

		std::mt19937 m_rng{ 20261212 };
		std::vector<Event> m_events;

		// what was read from the mesh
		Metal                           m_metal;
		std::vector<Part>               m_parts;
		std::vector<std::vector<float>> m_now, m_nowN;
		int                             m_S = 4;  // marks a pass
		std::vector<double>             m_heat, m_burn;
		double                          m_warp = 0, m_polish = 0, m_scaleLook = 1;
		bool                            m_dirty = true;
		int                             m_par = 4;
		double                          m_hs = 1.6;  // how much bigger it's shown in the fire
		double                          m_y0 = 0, m_y1 = 1, m_zc = 0, m_cx0 = 0, m_yMin = 0;
		// blade
		static constexpr int            kNS = 32, kYN = 96;
		double                          m_L = 1, m_Wb = 0.01, m_Tb = 0.01, m_Lf = 0.5, m_jaw = 0.03, m_uJ = 0;
		std::vector<double>             m_cx, m_hwL, m_hwR, m_ht;
		std::vector<double>             m_draw, m_bevL, m_bevR;  // bev -1 and +1
		std::vector<double>             m_sDraw, m_sBevL, m_sBevR;  // as shown: following those slowly
		struct Ingot
		{
			bool   on = false;
			double c[3]{}, h[3]{ 1, 1, 1 }, H[3]{ 1, 1, 1 };
			int    len = 1, wid = 0, up = 2;
		};
		Ingot                           m_ing;
		struct BladePart
		{
			std::vector<float>         ing;  // where each vertex sits in the ingot it starts as
			std::vector<float>         U, bil;
			std::vector<std::int8_t>   side;
			std::vector<std::uint8_t>  bl;
			std::vector<std::uint32_t> bladeIdx;
			std::size_t                capAt = SIZE_MAX;  // where a head's eye caps start in bladeIdx
		};
		std::vector<BladePart>          m_bp;
		mutable std::vector<double>     m_yc;
		mutable std::vector<double>     m_ysig;
		bool                            m_hiltShown = false;
		// head
		bool                            m_head = false;
		HeadSpec::Family                m_family = HeadSpec::Family::Axe;
		bool                            m_pick = false;  // a pick: its spikes, as a mace's flanges
		int                             m_qMax = 4;      // the best it can come out (the smith's rank, one above)
		std::vector<Strip>              m_strips;
		std::vector<MarkRef>            m_mk;
		struct HeadPart
		{
			std::vector<std::int8_t>  K, SF;
			std::vector<std::uint8_t> HD, CL;  // in the head; a long triangle's end outside it, clipped in to it while it's worked
			std::vector<float>        U, Y0, T0, YB, TB;
			float                     h0 = 0, h1 = 0;
		};
		std::vector<HeadPart>           m_hp;
		double                          m_hx = 0, m_hz = 0, m_haftR = 0, m_r0 = 0, m_eyeLo = 0, m_yMax = 0, m_hLf = 0.45, m_anvilAt = 0;
		bool                            m_haveAnvilAt = false;
		int                             m_hk = 0;

		// the play
		Phase  m_phase = Phase::Ask;
		double m_t = 0;
		double m_sw = 1920, m_sh = 1080, m_mx = 960, m_my = 540, m_lastMx = 960, m_lastMy = 540;
		bool   m_held = false, m_leaving = false, m_forQuench = false, m_flipped = false, m_between = false;
		int    m_pass = 0, m_heats = 0, m_active = -1;
		double m_slide = -0.07, m_fire = 0, m_pumpT = 0, m_pumpVis = 0, m_bellowsAt = -9, m_ready = 1, m_jit = 0;
		bool   m_pumping = false, m_wasPumping = false;
		bool   m_haveAnchorY = false;
		double m_anchorY = 0;
		int    m_blows = 0, m_cold = 0, m_offHits = 0;
		double m_blowScore = 0, m_returnAt = 0, m_finishAt = 0;
		double m_quenchDepth = 0, m_plungedAt = -1, m_plungeHeat = 0, m_quenchOut = -1, m_outHeat = 1, m_agit = 0, m_quenchTime = 0, m_steam = 0;
		double m_swing = 0, m_hamLift = 0.2, m_shake = 0, m_flashLight = 0;
		double m_anvilHold = 0;  // after a blow it stays where it was struck a moment
		Pose   m_lastAnvil;
		bool   m_haveLastAnvil = false;
		V      m_strikeAt, m_hamPos, m_flashAt;
		double m_lookYaw = 0, m_lookPitch = 0;
		Q      m_showQ{};  // the finished blade turned by hand
		std::string m_msg, m_msgC;
		double m_msgT = 0;
		double m_cardTop = -1;
		Pose   m_pose;
		V      m_camPos{ 1.75, 1.7, 1.85 }, m_camLook{ -0.05, 0.75, -1.25 }, m_camLookShaken{ -0.05, 0.75, -1.25 };
		Card   m_card;
	};
}
