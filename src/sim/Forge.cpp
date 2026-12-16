// Hearthforge - forge by hand at Skyrim's forge.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
#include "Forge.h"
#include "ForgeStones.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <unordered_map>

namespace hf
{
	namespace
	{
		double Clamp(double x, double a, double b) { return x < a ? a : (x > b ? b : x); }
		double LerpD(double a, double b, double t) { return a + (b - a) * t; }
		double SStep(double a, double b, double x)
		{
			const double t = Clamp((x - a) / (b - a), 0, 1);
			return t * t * (3 - 2 * t);
		}
		double JsRound(double x) { return std::floor(x + 0.5); }
		const V kUp{ 0, 1, 0 };
		constexpr double kHeatScale = 1.6;
		constexpr double kSlideDeep = 0.09, kSlideRest = -0.07;
		constexpr double kPumpF = 0.45;  // strokes a second while held
		constexpr double kTongJaw = kTongJawLen;  // the tongs' jaws reach this far from their middle
		constexpr double kDrawBlows = 2;  // the first pass (the ingot drawn out) takes twice the blows a mark, and its heat lasts as long
		constexpr double kMaceDrawBlows = 1.4;  // a mace's (it has many flanges)

		struct PassDef
		{
			const char* key;
			const char* name;
			int         side;
		};
		const PassDef kBladePasses[3] = { { "draw", "Draw it out", 0 }, { "bev", "Bevel the edge", 1 }, { "bev", "Turn it over: bevel the other edge", -1 } };

		constexpr double kScore[4] = { 1, 0.8, 0.45, 0.1 };
		const char*      kHitName[4] = { "True", "Good", "Glancing", "Off the mark" };
		const char*      kHitColour[4] = { "legend", "ok", "ember", "bad" };
		const char* kVerdict[5] = { "Cold-shut and lumpy. It will hold together, mostly.", "An honest blade, as any smith would make it.",
			"True along its length, and it rings when you tap it.", "Clean bevels, a tight grain: a smith would pay for this.",
			"Flawless work. The kind of blade that gets a name." };

		// a ray and a triangle, both sides (three's Ray.intersectTriangle, no culling): the distance along it, or -1
		double RayTri(const V& o, const V& d, const V& a, const V& b, const V& c)
		{
			const V      e1 = b - a, e2 = c - a, p = d.Cross(e2);
			const double det = e1.Dot(p);
			if (std::abs(det) < 1e-12) {
				return -1;
			}
			const double inv = 1.0 / det;
			const V      s = o - a;
			const double u = s.Dot(p) * inv;
			if (u < 0 || u > 1) {
				return -1;
			}
			const V      qv = s.Cross(e1);
			const double v = d.Dot(qv) * inv;
			if (v < 0 || u + v > 1) {
				return -1;
			}
			const double t = e2.Dot(qv) * inv;
			return t >= 0 ? t : -1;
		}
	}

	// ------------------------------------------------------------------ small maths
	M3 M3::Rows(const V& a, const V& b, const V& c) { return { { { a.x, a.y, a.z }, { b.x, b.y, b.z }, { c.x, c.y, c.z } } }; }
	M3 M3::Cols(const V& a, const V& b, const V& c) { return { { { a.x, b.x, c.x }, { a.y, b.y, c.y }, { a.z, b.z, c.z } } }; }
	M3 M3::Of(const Q& q) { return Cols(q.Rotate({ 1, 0, 0 }), q.Rotate({ 0, 1, 0 }), q.Rotate({ 0, 0, 1 })); }
	V  M3::operator*(const V& v) const
	{
		return { m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z, m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z, m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z };
	}
	M3 M3::operator*(const M3& o) const
	{
		M3 r;
		for (int i = 0; i < 3; ++i) {
			for (int j = 0; j < 3; ++j) {
				r.m[i][j] = m[i][0] * o.m[0][j] + m[i][1] * o.m[1][j] + m[i][2] * o.m[2][j];
			}
		}
		return r;
	}
	M3 M3::T() const
	{
		M3 r;
		for (int i = 0; i < 3; ++i) {
			for (int j = 0; j < 3; ++j) {
				r.m[i][j] = m[j][i];
			}
		}
		return r;
	}
	Q M3::ToQuat() const
	{
		// three's setFromRotationMatrix
		const double m11 = m[0][0], m12 = m[0][1], m13 = m[0][2], m21 = m[1][0], m22 = m[1][1], m23 = m[1][2], m31 = m[2][0], m32 = m[2][1], m33 = m[2][2];
		const double tr = m11 + m22 + m33;
		Q            q;
		if (tr > 0) {
			const double s = 0.5 / std::sqrt(tr + 1.0);
			q = { 0.25 / s, (m32 - m23) * s, (m13 - m31) * s, (m21 - m12) * s };
		} else if (m11 > m22 && m11 > m33) {
			const double s = 2.0 * std::sqrt(1.0 + m11 - m22 - m33);
			q = { (m32 - m23) / s, 0.25 * s, (m12 + m21) / s, (m13 + m31) / s };
		} else if (m22 > m33) {
			const double s = 2.0 * std::sqrt(1.0 + m22 - m11 - m33);
			q = { (m13 - m31) / s, (m12 + m21) / s, 0.25 * s, (m23 + m32) / s };
		} else {
			const double s = 2.0 * std::sqrt(1.0 + m33 - m11 - m22);
			q = { (m21 - m12) / s, (m13 + m31) / s, (m23 + m32) / s, 0.25 * s };
		}
		q.Normalize();
		return q;
	}
	Q Basis(const V& x, const V& y, const V& z) { return M3::Cols(x, y, z).ToQuat(); }
	Q AxisAngle(const V& axis, double a)
	{
		const V      n = axis.Normalized();
		const double s = std::sin(a * 0.5);
		return { std::cos(a * 0.5), n.x * s, n.y * s, n.z * s };
	}
	Q FromUnit(const V& a_from, const V& a_to)  // three's setFromUnitVectors
	{
		double r = a_from.Dot(a_to) + 1.0;
		Q      q;
		if (r < 1e-6) {
			r = 0;
			q = std::abs(a_from.x) > std::abs(a_from.z) ? Q{ r, -a_from.y, a_from.x, 0 } : Q{ r, 0, -a_from.z, a_from.y };
		} else {
			const V c = a_from.Cross(a_to);
			q = { r, c.x, c.y, c.z };
		}
		q.Normalize();
		return q;
	}
	Q Slerp(const Q& a, const Q& b0, double t)
	{
		Q      b = b0;
		double c = a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z;
		if (c < 0) {
			b = { -b.w, -b.x, -b.y, -b.z };
			c = -c;
		}
		if (c > 0.9995) {
			return Q::Nlerp(a, b, t);
		}
		const double th = std::acos(Clamp(c, -1, 1)), s = std::sin(th), wa = std::sin((1 - t) * th) / s, wb = std::sin(t * th) / s;
		Q            q{ a.w * wa + b.w * wb, a.x * wa + b.x * wb, a.y * wa + b.y * wb, a.z * wa + b.z * wb };
		q.Normalize();
		return q;
	}
	V Lerp(const V& a, const V& b, double t) { return a + (b - a) * t; }

	V AnvilAxis() { return V{ 0.4399, 0, 0.898 }.Normalized(); }
	V TroughAxis() { return V{ 0.866, 0, -0.5 }.Normalized(); }

	const std::vector<MetalRow>& BuiltinMetals()
	{
		static const std::vector<MetalRow> k = {
			{ "WeapMaterialIron", { "iron", 0.56, 0.82, 1.10, 1.05 } },
			{ "WeapMaterialSteel", { "steel", 0.60, 0.82, 1.00, 1.00 } },
			{ "WeapMaterialImperial", { "steel", 0.60, 0.82, 1.00, 1.00 } },
			{ "WeapMaterialDraugrHoned", { "Skyforge steel", 0.62, 0.84, 0.95, 0.95 } },
			{ "WeapMaterialSilver", { "silver", 0.54, 0.76, 1.15, 1.10 } },
			{ "WeapMaterialOrcish", { "orichalcum", 0.62, 0.82, 0.95, 0.95 } },
			{ "WeapMaterialDwarven", { "dwarven metal", 0.62, 0.80, 0.95, 1.00 } },
			{ "WeapMaterialElven", { "moonstone", 0.64, 0.80, 1.05, 1.15 } },
			{ "WeapMaterialGlass", { "malachite", 0.66, 0.80, 1.05, 1.20 } },
			{ "WeapMaterialEbony", { "ebony", 0.70, 0.86, 0.80, 0.80 } },
			{ "WeapMaterialDaedric", { "daedric ebony", 0.72, 0.88, 0.75, 0.75 } },
			{ "DLC1WeapMaterialDragonbone", { "dragonbone", 0.72, 0.88, 0.75, 0.75 } },
			{ "DLC2WeaponMaterialNordic", { "steel and ebony", 0.64, 0.84, 0.90, 0.90 } },
			{ "DLC2WeaponMaterialStalhrim", { "stalhrim", 0.66, 0.80, 1.05, 1.25 } },
		};
		return k;
	}

	const char* HeatName(double h)
	{
		return h < 0.3 ? "Black" : h < 0.44 ? "Dull red" : h < 0.58 ? "Cherry red" : h < 0.72 ? "Orange" : h < 0.86 ? "Yellow" : "White: it's burning";
	}

	// ------------------------------------------------------------------ building the work
	Forge::Forge() { m_pose.q = Q{}; }

	namespace
	{
		void HeadCaps(const std::vector<float>& pos, std::vector<std::uint32_t>& idx, double hx, double hz, const V& mid, double girth);
		void FootCap(const std::vector<float>& pos, std::vector<std::uint32_t> vs, std::vector<std::uint32_t>& idx);
	}

	bool Forge::BuildBlade(std::vector<Part> a_parts, double a_y0, double a_y1, double a_zc, const Metal& a_metal)
	{
		m_metal = a_metal;
		m_parts = std::move(a_parts);
		m_head = false, m_strips.clear(), m_mk.clear(), m_hp.clear();
		const double y0 = a_y0, y1 = a_y1, L = y1 - y0, zc = a_zc;
		if (m_parts.empty() || L < 0.02) {
			return false;
		}
		// 1. cross-sections of the blade, from the mesh
		std::vector<double> xmn(kNS, 1e9), xmx(kNS, -1e9), tz(kNS, 0.0);
		std::vector<int>    cnt(kNS, 0);
		double              yMin = y0;
		for (const auto& p : m_parts) {
			for (std::size_t v = 0; v < p.Count(); ++v) {
				yMin = std::min(yMin, static_cast<double>(p.pos[v * 3 + 1]));
			}
		}
		for (const auto& p : m_parts) {
			for (std::size_t v = 0; v < p.Count(); ++v) {
				const double x = p.pos[v * 3], y = p.pos[v * 3 + 1], z = p.pos[v * 3 + 2];
				if (y < y0 - 0.002) {
					continue;
				}
				const int b = static_cast<int>(Clamp(std::floor((y - y0) / L * kNS), 0, kNS - 1));
				xmn[b] = std::min(xmn[b], x);
				xmx[b] = std::max(xmx[b], x);
				tz[b] = std::max(tz[b], std::abs(z - zc));
				cnt[b]++;
			}
		}
		for (int pass = 0; pass < kNS; ++pass) {
			for (int b = 0; b < kNS; ++b) {
				if (!cnt[b]) {
					const int n = b > 0 && cnt[b - 1] ? b - 1 : b + 1 < kNS && cnt[b + 1] ? b + 1 : -1;
					if (n >= 0) {
						xmn[b] = xmn[n], xmx[b] = xmx[n], tz[b] = tz[n], cnt[b] = 1;
					}
				}
			}
		}
		if (!cnt[0]) {
			return false;  // (nothing of the blade at all)
		}
		auto smooth = [](const std::vector<double>& a) {
			std::vector<double> b(a.size());
			for (std::size_t i = 0; i < a.size(); ++i) {
				double s = 0, w = 0;
				for (int j = -1; j <= 1; ++j) {
					const long q = static_cast<long>(i) + j;
					if (q >= 0 && q < static_cast<long>(a.size())) {
						s += a[q], w++;
					}
				}
				b[i] = s / w;
			}
			return b;
		};
		std::vector<double> mid(kNS), l(kNS), r(kNS), t(kNS);
		for (int i = 0; i < kNS; ++i) {
			mid[i] = (xmn[i] + xmx[i]) / 2;
		}
		m_cx = smooth(mid);
		for (int i = 0; i < kNS; ++i) {
			l[i] = std::max(0.002, m_cx[i] - xmn[i]);
			r[i] = std::max(0.002, xmx[i] - m_cx[i]);
			t[i] = std::max(0.0015, tz[i]);
		}
		m_hwL = smooth(l), m_hwR = smooth(r), m_ht = smooth(t);
		double hwMean = 0, htMean = 0, cx0 = 0;
		const int nb = kNS - 4;  // (the point left out of the averages)
		for (int i = 0; i < nb; ++i) {
			hwMean += m_hwL[i] + m_hwR[i];
			htMean += m_ht[i];
			cx0 += m_cx[i];
		}
		hwMean /= 2.0 * nb, htMean /= nb, cx0 /= nb;
		m_Wb = Clamp(hwMean * 0.6, 0.008, 0.03);
		m_Tb = Clamp(htMean * 2.6, 0.005, 0.017);
		m_Lf = 0.5;
		m_y0 = y0, m_y1 = y1, m_L = L, m_zc = zc, m_cx0 = cx0, m_yMin = yMin;
		// 2. per vertex: where it sits in the bar
		m_bp.clear();
		for (const auto& p : m_parts) {
			BladePart bp;
			const std::size_t n = p.Count();
			bp.U.assign(n, 0.0f), bp.side.assign(n, 0), bp.bl.assign(n, 0), bp.bil.assign(n * 3, 0.0f);
			// a triangle that runs from inside the hilt up into the blade (some meshes lay a long one from the guard, a
			// dwarven sword's up its whole length): its corners short of the blade taken as at the blade's foot while it's
			// worked, so the blade has no hole where it was (within a hand of the foot: not a pommel's)
			std::vector<std::uint8_t> clip(n, 0);
			for (std::size_t k = 0; k + 2 < p.idx.size(); k += 3) {
				const std::uint32_t t[3] = { p.idx[k], p.idx[k + 1], p.idx[k + 2] };
				if (t[0] >= n || t[1] >= n || t[2] >= n) {
					continue;
				}
				bool in = false;
				for (const auto i : t) {
					in = in || p.pos[i * 3 + 1] >= y0 - 0.002;
				}
				if (in) {
					for (const auto i : t) {
						const double yi = p.pos[i * 3 + 1];
						if (yi < y0 - 0.002 && yi > y0 - 0.12) {
							clip[i] = 1;
						}
					}
				}
			}
			for (std::size_t v = 0; v < n; ++v) {
				const double x = p.pos[v * 3], z = p.pos[v * 3 + 2];
				const double y = clip[v] ? y0 : p.pos[v * 3 + 1];
				if (y < y0 - 0.002) {
					bp.bil[v * 3] = static_cast<float>(x), bp.bil[v * 3 + 1] = static_cast<float>(y), bp.bil[v * 3 + 2] = static_cast<float>(z);
					continue;
				}
				const double u = Clamp((y - y0) / L, 0, 1), c = Smp(m_cx, u);
				const int    s = x >= c ? 1 : -1;
				const double hw = s > 0 ? Smp(m_hwR, u) : Smp(m_hwL, u);
				bp.U[v] = static_cast<float>(u), bp.side[v] = static_cast<std::int8_t>(s), bp.bl[v] = 1;
				bp.bil[v * 3] = static_cast<float>(cx0 + Clamp((x - c) / hw, -1, 1) * m_Wb);
				bp.bil[v * 3 + 1] = static_cast<float>(y0 + u * L * m_Lf);
				bp.bil[v * 3 + 2] = static_cast<float>(zc + Clamp((z - zc) / Smp(m_ht, u), -1, 1) * m_Tb);
			}
			for (std::size_t k = 0; k + 2 < p.idx.size(); k += 3) {
				const auto a = p.idx[k], b = p.idx[k + 1], c = p.idx[k + 2];
				if (a < n && b < n && c < n && bp.bl[a] && bp.bl[b] && bp.bl[c]) {
					bp.bladeIdx.insert(bp.bladeIdx.end(), { a, b, c });
				}
			}
			// any hole a hand across or less left in it (its open foot where the guard was, a gap in the mesh) capped, and its
			// foot shut across with the outline of its points there (the caps aren't counted in the normals)
			bp.capAt = bp.bladeIdx.size();
			HeadCaps(p.pos, bp.bladeIdx, 1e9, 1e9, V{ cx0, y0 + L / 2, zc }, 0);
			std::vector<std::uint32_t> foot;
			for (std::size_t v = 0; v < n; ++v) {
				if (bp.bl[v] && p.pos[v * 3 + 1] < y0 + 0.004) {
					foot.push_back(static_cast<std::uint32_t>(v));
				}
			}
			FootCap(p.pos, std::move(foot), bp.bladeIdx);
			m_bp.push_back(std::move(bp));
		}
		// 3. the work's length decides its marks: about one per hand's breadth of finished blade
		m_S = static_cast<int>(Clamp(JsRound(L / 0.125), 4, 10));
		// the tongs hold a short stretch of the billet's base (from 2 cm in, their jaws' length on it); the marks run from past that
		m_jaw = Clamp(0.3 * L * m_Lf, 0.02, 0.046), m_uJ = Clamp((0.02 + m_jaw + 0.02) / (L * m_Lf), 0.06, 0.5);
		m_draw.assign(m_S, 0.0), m_bevL.assign(m_S, 0.0), m_bevR.assign(m_S, 0.0);
		m_heat.assign(m_S, 0.05), m_burn.assign(m_S, 0.0);
		m_warp = 0, m_polish = 0, m_scaleLook = 1, m_dirty = true, m_hs = kHeatScale;
		m_par = 3 + 1;  // one heat a pass, and one for the quench
		m_hiltShown = false;
		m_ysig.clear();
		m_now.assign(m_parts.size(), {});
		for (std::size_t i = 0; i < m_parts.size(); ++i) {
			m_now[i] = m_parts[i].pos;
		}
		m_phase = Phase::Ask;
		m_pass = 0, m_flipped = false, m_active = -1, m_haveAnchorY = false, m_between = false, m_returnAt = 0, m_finishAt = 0;
		m_heats = 0, m_fire = 0, m_blows = 0, m_blowScore = 0, m_cold = 0, m_offHits = 0, m_forQuench = false, m_leaving = false, m_slide = kSlideRest;
		m_ing.on = false;
		ShowNow();
		Morph();
		MakeIngot();
		Morph();
		PlaceWork(0, true);
		CamFor(Phase::Ask, m_camPos, m_camLook);
		m_camLookShaken = m_camLook;
		return !m_bp.empty();
	}

	std::string Forge::Describe() const
	{
		char b[512];
		std::size_t nv = 0;
		for (const auto& p : m_parts) {
			nv += p.Count();
		}
		if (m_head) {
			double reach = 0;
			int    edged = 0;
			for (const auto& st : m_strips) {
				reach = std::max(reach, st.r0 + st.Lr);
				edged += st.edged ? 1 : 0;
			}
			const char* fam = m_pick ? "pick" : m_family == HeadSpec::Family::Mace ? "mace" : m_family == HeadSpec::Family::Hammer ? "warhammer" : "axe";
			std::snprintf(b, sizeof(b), "%s head: %zu shapes, %zu vertices; %.0f cm along the haft (the eye from %.0f), %.0f cm out from it; %zu ways out (%d edged), haft %.1f cm; %d marks to draw out; %s, working heat %.2f-%.2f",
				fam, m_parts.size(), nv, (m_y1 - m_y0) * 100, m_eyeLo * 100, reach * 100, m_strips.size(), edged, m_haftR * 200, m_S, m_metal.name.c_str(), m_metal.lo, m_metal.hi);
			return b;
		}
		double wl = 0, wr = 0;
		for (int i = 0; i < kNS; ++i) {
			wl = std::max(wl, m_hwL[i]), wr = std::max(wr, m_hwR[i]);
		}
		std::snprintf(b, sizeof(b), "blade: %zu shapes, %zu vertices; %.0f cm long, %.0f cm wide; billet %.0f x %.1f x %.1f cm; %d marks a pass; %s, working heat %.2f-%.2f", m_parts.size(), nv,
			m_L * 100, (wl + wr) * 100, m_L * m_Lf * 100, m_Wb * 200, m_Tb * 200, m_S, m_metal.name.c_str(), m_metal.lo, m_metal.hi);
	
		return b;
	}

	// ------------------------------------------------------------------ a head: war axes, battleaxes, maces, warhammers
	// Read from the mesh, nothing set per weapon. The haft's line and the head's span along it come from the weapon's own
	// sections (a mace's and a warhammer's span and haft from the game's blunt reading); which ways the head reaches out from
	// the haft from the detection too: an axe's bit (and its poll, if it reaches out), a warhammer's face and its back, a
	// mace's flanges. Each of those is worked as a strip from the eye out, as a blade is from its base: the billet is the head
	// gathered round the eye, short, as tall and as thick as the eye is; drawing out gives it back its reach, and dressing
	// each face its height and its thinness. The haft is fitted at the end, as a blade's hilt is.
	namespace
	{
		constexpr int    kHNB = 16;    // sections along each strip
		constexpr double kAnvilEdge = 0.17;  // the face's half-width: an eye hangs past its near edge
		const PassDef    kHeadPasses[4][3] = {
            { { "draw", "Draw out the bit", 0 }, { "bev", "Thin the bit", 1 }, { "bev", "Turn it over: thin the other face", -1 } },
            { { "draw", "Draw out the head", 0 }, { "bev", "Square the head", 1 }, { "bev", "Turn it over: square the other side", -1 } },
            { { "draw", "Draw out the flanges", 0 }, { "bev", "True the flanges", 1 }, { "bev", "Turn it over: true the other side", -1 } },
            { { "draw", "Draw out the spikes", 0 }, { "bev", "True the spikes", 1 }, { "bev", "Turn it over: true the other side", -1 } }
		};
		const char* kVerdictHead[5] = { "Cold-shut and lumpy. It will hold together, mostly.", "An honest head, as any smith would make it.",
			"Even and true, and it rings when you tap it.", "Clean faces, a tight grain: a smith would pay for this.",
			"Flawless work. The kind of weapon that gets a name." };

		// The work's open rings round the haft (where it was taken out of the eye): the edges only one of its triangles has, welded
		// by place (a seam splits a point in two), walked into loops. Each one near the haft's line is closed by a fan across it,
		// faced away from the head's middle, so the head's never hollow.
		void HeadCaps(const std::vector<float>& pos, std::vector<std::uint32_t>& idx, double hx, double hz, const V& mid, double girth)
		{
			const std::size_t n = pos.size() / 3;
			std::unordered_map<std::uint64_t, std::uint32_t> wmap;
			std::vector<std::uint32_t>                       wid(n), rep;
			for (std::size_t v = 0; v < n; ++v) {
				const auto q = [](float f) { return static_cast<std::uint64_t>(static_cast<std::int64_t>(JsRound(f * 1e4)) + (1 << 20)) & 0x1FFFFF; };
				const std::uint64_t k = q(pos[v * 3]) | (q(pos[v * 3 + 1]) << 21) | (q(pos[v * 3 + 2]) << 42);
				auto [it, fresh] = wmap.try_emplace(k, static_cast<std::uint32_t>(rep.size()));
				if (fresh) {
					rep.push_back(static_cast<std::uint32_t>(v));
				}
				wid[v] = it->second;
			}
			std::unordered_map<std::uint64_t, int> edges;
			for (std::size_t t = 0; t + 2 < idx.size(); t += 3) {
				for (int k = 0; k < 3; ++k) {
					const std::uint32_t a = wid[idx[t + k]], b = wid[idx[t + (k + 1) % 3]];
					if (a != b) {
						++edges[(static_cast<std::uint64_t>(std::min(a, b)) << 32) | std::max(a, b)];
					}
				}
			}
			std::unordered_map<std::uint32_t, std::vector<std::uint32_t>> next;
			for (const auto& [e, c] : edges) {
				if (c == 1) {
					const auto a = static_cast<std::uint32_t>(e >> 32), b = static_cast<std::uint32_t>(e & 0xFFFFFFFF);
					next[a].push_back(b), next[b].push_back(a);
				}
			}
			std::vector<std::uint32_t> starts;
			for (const auto& kv : next) {
				starts.push_back(kv.first);
			}
			std::sort(starts.begin(), starts.end());  // (the same caps every time)
			std::vector<std::uint8_t> seen(rep.size(), 0);
			const auto at = [&](std::uint32_t w) { return V{ pos[rep[w] * 3], pos[rep[w] * 3 + 1], pos[rep[w] * 3 + 2] }; };
			for (const auto s0 : starts) {
				if (seen[s0]) {
					continue;
				}
				std::vector<std::uint32_t> loop{ s0 };
				seen[s0] = 1;
				std::uint32_t prev = UINT32_MAX, cur = s0;
				for (;;) {
					std::uint32_t nb = UINT32_MAX;
					for (const auto w : next[cur]) {
						if (w != prev && !seen[w]) {
							nb = w;
							break;
						}
					}
					if (nb == UINT32_MAX) {
						break;
					}
					loop.push_back(nb), seen[nb] = 1, prev = cur, cur = nb;
				}
				const auto& back = next[cur];
				if (loop.size() < 3 || std::find(back.begin(), back.end(), s0) == back.end()) {
					continue;  // (not a closed ring)
				}
				V      c{};
				double far = 0;
				for (const auto w : loop) {
					const V p = at(w);
					c += p * (1.0 / static_cast<double>(loop.size()));
					far = std::max(far, std::hypot(p.x - hx, p.z - hz));
				}
				double rad = 0;
				for (const auto w : loop) {
					const V p = at(w);
					rad = std::max(rad, std::sqrt((p - c).Dot(p - c)));
				}
				const bool eye = std::hypot(c.x - hx, c.z - hz) <= girth * 1.5 && far <= girth * 3;  // the eye's: round the haft, no wider than it
				if (!eye && !(rad < 0.08)) {
					continue;  // or any other hole a hand across or less (a blade's open foot, a gap the mesh left), never a long seam
				}
				V nn{};
				for (std::size_t i = 0; i < loop.size(); ++i) {
					const V p = at(loop[i]), q = at(loop[(i + 1) % loop.size()]);
					nn.x += (p.y - q.y) * (p.z + q.z), nn.y += (p.z - q.z) * (p.x + q.x), nn.z += (p.x - q.x) * (p.y + q.y);
				}
				if ((c - mid).Dot(nn) < 0) {
					std::reverse(loop.begin(), loop.end());  // the fan wound to face out
				}
				for (std::size_t i = 1; i + 1 < loop.size(); ++i) {
					idx.insert(idx.end(), { rep[loop[0]], rep[loop[i]], rep[loop[i + 1]] });
				}
			}
		}

		// The convex outline (counter-clockwise, seen from above) of some points by their x and z, fanned shut as a cap on idx,
		// facing down: a blade's foot where the guard was
		void FootCap(const std::vector<float>& pos, std::vector<std::uint32_t> vs, std::vector<std::uint32_t>& idx)
		{
			if (vs.size() < 3) {
				return;
			}
			const auto X = [&](std::uint32_t v) { return pos[v * 3]; };
			const auto Z = [&](std::uint32_t v) { return pos[v * 3 + 2]; };
			std::sort(vs.begin(), vs.end(), [&](auto a, auto b) { return X(a) < X(b) || (X(a) == X(b) && Z(a) < Z(b)); });
			const auto cr = [&](auto o, auto a, auto b) { return (X(a) - X(o)) * (Z(b) - Z(o)) - (Z(a) - Z(o)) * (X(b) - X(o)); };
			std::vector<std::uint32_t> lo, up;
			for (const auto v : vs) {
				while (lo.size() >= 2 && cr(lo[lo.size() - 2], lo.back(), v) <= 0) {
					lo.pop_back();
				}
				lo.push_back(v);
			}
			for (auto it = vs.rbegin(); it != vs.rend(); ++it) {
				while (up.size() >= 2 && cr(up[up.size() - 2], up.back(), *it) <= 0) {
					up.pop_back();
				}
				up.push_back(*it);
			}
			lo.pop_back(), up.pop_back();
			lo.insert(lo.end(), up.begin(), up.end());
			if (lo.size() < 3) {
				return;
			}
			for (std::size_t i = 1; i + 1 < lo.size(); ++i) {  // x-z counter-clockwise is facing -y the way y = up has it wound
				idx.insert(idx.end(), { lo[0], lo[i], lo[i + 1] });
			}
		}

		double MedianOf(std::vector<double> a)
		{
			if (a.empty()) {
				return 0;
			}
			std::sort(a.begin(), a.end());
			return a[a.size() / 2];
		}
		double Smp1(const std::vector<double>& a, double u)
		{
			const int    n = static_cast<int>(a.size());
			const double f = Clamp(u, 0, 1) * n - 0.5;
			const int    i = static_cast<int>(std::floor(f));
			const double t = f - i;
			const int    i0 = std::clamp(i, 0, n - 1), i1 = std::clamp(i + 1, 0, n - 1);
			return a[i0] + (a[i1] - a[i0]) * t;
		}
		std::vector<double> Smooth1(const std::vector<double>& a)
		{
			std::vector<double> b(a.size());
			for (std::size_t i = 0; i < a.size(); ++i) {
				double s = 0, w = 0;
				for (int j = -1; j <= 1; ++j) {
					const long q = static_cast<long>(i) + j;
					if (q >= 0 && q < static_cast<long>(a.size())) {
						s += a[q], w++;
					}
				}
				b[i] = s / w;
			}
			return b;
		}
		// empty sections take their neighbours', then a light smoothing
		std::vector<double> FillSmooth(std::vector<double> a, double a_lo)
		{
			const auto ok = [](double x) { return x > -1e8 && x < 1e8; };
			for (std::size_t pass = 0; pass < a.size(); ++pass) {
				for (std::size_t i = 0; i < a.size(); ++i) {
					if (!ok(a[i])) {
						const double n = i > 0 && ok(a[i - 1]) ? a[i - 1] : i + 1 < a.size() ? a[i + 1] : 1e9;
						if (ok(n)) {
							a[i] = n;
						}
					}
				}
			}
			for (auto& x : a) {
				if (!ok(x)) {
					x = a_lo;
				}
			}
			return Smooth1(a);
		}
		double MeanOf(const std::vector<double>& a)
		{
			double s = 0;
			for (double x : a) {
				s += x;
			}
			return a.empty() ? 0 : s / a.size();
		}
	}

	bool Forge::BuildHead(std::vector<Part> a_parts, const HeadSpec& a_spec, const Metal& a_metal)
	{
		m_metal = a_metal;
		m_parts = std::move(a_parts);
		m_head = true, m_family = a_spec.family, m_pick = a_spec.pick && a_spec.family == HeadSpec::Family::Mace, m_uJ = 0;
		if (m_parts.empty()) {
			return false;
		}
		const bool axe = m_family == HeadSpec::Family::Axe;
		// the mesh's surface as points: every vertex, and points along every edge about a centimetre apart
		std::vector<double> Sm;
		for (const auto& p : m_parts) {
			const auto& pos = p.pos;
			Sm.insert(Sm.end(), pos.begin(), pos.end());
			const std::size_t n = p.Count();
			for (std::size_t t = 0; t + 2 < p.idx.size(); t += 3) {
				for (int e = 0; e < 3; ++e) {
					const auto a = p.idx[t + e], b = p.idx[t + (e + 1) % 3];
					if (a >= n || b >= n) {
						continue;
					}
					const V      pa{ pos[a * 3], pos[a * 3 + 1], pos[a * 3 + 2] }, pb{ pos[b * 3], pos[b * 3 + 1], pos[b * 3 + 2] };
					const int    k = static_cast<int>(std::min(40.0, std::ceil((pb - pa).Length() / 0.01)));
					for (int s = 1; s < k; ++s) {
						const V q = Lerp(pa, pb, static_cast<double>(s) / k);
						Sm.insert(Sm.end(), { q.x, q.y, q.z });
					}
				}
			}
		}
		if (Sm.size() < 30) {
			return false;
		}
		// the haft's line and radius, and the head's span along it, from sections across the haft
		double y0 = 1e9, y1 = -1e9;
		for (std::size_t i = 1; i < Sm.size(); i += 3) {
			y0 = std::min(y0, Sm[i]), y1 = std::max(y1, Sm[i]);
		}
		constexpr int       N = 90;
		const double        L = std::max(1e-4, y1 - y0);
		std::vector<double> xl(N, 1e9), xh(N, -1e9), zl(N, 1e9), zh(N, -1e9);
		for (std::size_t i = 0; i < Sm.size(); i += 3) {
			const int b = static_cast<int>(Clamp(std::floor((Sm[i + 1] - y0) / L * N), 0, N - 1));
			xl[b] = std::min(xl[b], Sm[i]), xh[b] = std::max(xh[b], Sm[i]), zl[b] = std::min(zl[b], Sm[i + 2]), zh[b] = std::max(zh[b], Sm[i + 2]);
		}
		std::vector<double> wd(N, -1), ok;
		for (int i = 0; i < N; ++i) {
			if (xh[i] >= xl[i]) {
				wd[i] = xh[i] - xl[i];
				ok.push_back(wd[i]);
			}
		}
		std::sort(ok.begin(), ok.end());
		const double        hw = ok.empty() ? 0.04 : ok[static_cast<std::size_t>(ok.size() * 0.25)];
		std::vector<double> mx, mz;
		for (int i = 0; i < N; ++i) {
			if (wd[i] >= 0 && wd[i] < hw * 1.5) {
				mx.push_back((xl[i] + xh[i]) / 2), mz.push_back((zl[i] + zh[i]) / 2);
			}
		}
		const double hx = MedianOf(mx), hz = MedianOf(mz);
		double       H0, H1, haftR;
		if (!axe) {
			haftR = a_spec.haftR, H0 = a_spec.y0 - 0.004, H1 = a_spec.y1 + 0.004;
		} else {
			// an axe's head: the wide stretch round its widest section, out to where it's back to the haft's width (and all of its edge)
			int k = 0;
			for (int i = 0; i < N; ++i) {
				if (wd[i] > wd[k]) {
					k = i;
				}
			}
			const auto wide = [&](int i) { return wd[i] < 0 || wd[i] > hw * 1.6; };
			int        a = k, b = k;
			while (a > 0 && wide(a - 1)) {
				--a;
			}
			while (b < N - 1 && wide(b + 1)) {
				++b;
			}
			haftR = hw / 2;
			H0 = std::min(y0 + static_cast<double>(a) / N * L, a_spec.y0) - 0.004;
			H1 = std::max(y0 + static_cast<double>(b + 1) / N * L, a_spec.y1) + 0.004;
		}
		haftR = std::max(haftR, 0.008);
		if (H1 - H0 < 0.02) {
			return false;
		}
		const auto inHead = [&](double y) { return y >= H0 && y <= H1; };
		// which ways it reaches out: the bit first
		struct Dir
		{
			double a;
			bool   edged;
		};
		std::vector<Dir> dirs;
		if (m_family == HeadSpec::Family::Mace) {
			for (double a : a_spec.flanges) {
				bool near = false;
				for (const auto& d : dirs) {
					near = near || std::abs(std::remainder(d.a - a, 2 * kPi)) < 0.35;
				}
				if (!near) {
					dirs.push_back({ a, true });
				}
			}
			if (dirs.size() < 3 && !(m_pick && !dirs.empty())) {  // (a pick keeps its one or two)
				dirs.clear();
				for (int i = 0; i < 4; ++i) {
					dirs.push_back({ i * kPi / 2, true });
				}
			}
		} else if (m_family == HeadSpec::Family::Hammer) {
			dirs = { { kPi, true }, { 0, true } };
		} else {
			std::vector<int> signs = a_spec.bits;
			if (signs.empty()) {
				signs.push_back(-1);
			}
			const auto has = [&](int s) { return std::find(signs.begin(), signs.end(), s) != signs.end(); };
			dirs = { { kPi, has(-1) }, { 0, has(1) } };
			std::stable_sort(dirs.begin(), dirs.end(), [](const Dir& p, const Dir& q) { return p.edged && !q.edged; });
		}
		std::vector<Strip> strips;
		for (const auto& d : dirs) {
			Strip st;
			st.R = { std::cos(d.a), 0, std::sin(d.a) };
			st.T = kUp.Cross(st.R);
			st.edged = d.edged;
			strips.push_back(std::move(st));
		}
		const auto which = [&](double x, double z, const std::vector<Strip>& list, double& r) {
			int k = -1;
			r = -1e9;
			for (std::size_t i = 0; i < list.size(); ++i) {
				const double q = (x - hx) * list[i].R.x + (z - hz) * list[i].R.z;
				if (q > r) {
					r = q, k = static_cast<int>(i);
				}
			}
			return k;
		};
		for (std::size_t i = 0; i < Sm.size(); i += 3) {
			if (!inHead(Sm[i + 1])) {
				continue;
			}
			double    r;
			const int k = which(Sm[i], Sm[i + 2], strips, r);
			strips[k].rmax = std::max(strips[k].rmax, r);
		}
		double rTop = 0;
		for (const auto& st : strips) {
			rTop = std::max(rTop, st.rmax);
		}
		const double r0 = m_family == HeadSpec::Family::Mace ? std::max(1.4 * haftR, 0.3 * rTop) : std::max(1.4 * haftR, 0.016);
		// the eye's foot: going up from under the head, where what's close round the haft (within 6 cm) first grows past the
		// haft's own girth there. Below it, what's within that girth is the haft (an axe's beard reaches down past it, away
		// from the haft)
		double eyeLo = H0, girth = haftR;
		if (axe) {
			const double        B = 0.005, b0 = H0 - 0.1;
			const int           nb = static_cast<int>(std::ceil((H1 - b0) / B)), nBelow = static_cast<int>(JsRound(0.1 / B));
			std::vector<double> ext(std::max(1, nb), 0.0);
			for (std::size_t i = 0; i < Sm.size(); i += 3) {
				const int b = static_cast<int>(std::floor((Sm[i + 1] - b0) / B));
				if (b < 0 || b >= nb) {
					continue;
				}
				const double rr = std::hypot(Sm[i] - hx, Sm[i + 2] - hz);
				if (rr < 0.06) {
					ext[b] = std::max(ext[b], rr);
				}
			}
			std::vector<double> below;
			for (int b = 0; b < std::min(nb, nBelow); ++b) {
				if (ext[b] > 0) {
					below.push_back(ext[b]);
				}
			}
			girth = below.empty() ? haftR : MedianOf(below);
			for (int b = nBelow; b < nb; ++b) {
				if (ext[b] > girth * 1.4) {
					eyeLo = std::max(H0, b0 + b * B);
					break;
				}
			}
		}
		const auto isHaft = [&](double x, double y, double z) { return y < eyeLo && std::hypot(x - hx, z - hz) <= girth * 1.15; };
		// a way it hardly reaches (an axe with no poll) is part of the eye
		std::vector<Strip> live;
		for (auto& st : strips) {
			if (st.rmax > r0 + 0.015) {
				live.push_back(std::move(st));
			}
		}
		if (live.empty()) {
			return false;
		}
		strips = std::move(live);
		for (auto& st : strips) {
			st.rmax = 0;
		}
		for (std::size_t i = 0; i < Sm.size(); i += 3) {
			if (inHead(Sm[i + 1])) {
				double    r;
				const int k = which(Sm[i], Sm[i + 2], strips, r);
				strips[k].rmax = std::max(strips[k].rmax, r);
			}
		}
		for (auto& st : strips) {
			st.r0 = r0, st.Lr = std::max(0.012, st.rmax - r0);
			st.ylo.assign(kHNB, 1e9), st.yhi.assign(kHNB, -1e9), st.tlo.assign(kHNB, 1e9), st.thi.assign(kHNB, -1e9);
		}
		for (std::size_t i = 0; i < Sm.size(); i += 3) {
			const double x = Sm[i], y = Sm[i + 1], z = Sm[i + 2];
			if (!inHead(y)) {
				continue;
			}
			double    r;
			const int k = which(x, z, strips, r);
			if (r <= r0) {
				continue;
			}
			auto&        st = strips[k];
			const int    b = static_cast<int>(Clamp(std::floor((r - r0) / st.Lr * kHNB), 0, kHNB - 1));
			const double t = (x - hx) * st.T.x + (z - hz) * st.T.z;
			st.ylo[b] = std::min(st.ylo[b], y), st.yhi[b] = std::max(st.yhi[b], y), st.tlo[b] = std::min(st.tlo[b], t), st.thi[b] = std::max(st.thi[b], t);
		}
		int total = 0;
		for (auto& st : strips) {
			const auto ylo = FillSmooth(st.ylo, (H0 + H1) / 2), yhi = FillSmooth(st.yhi, (H0 + H1) / 2), tlo = FillSmooth(st.tlo, 0), thi = FillSmooth(st.thi, 0);
			st.wc.resize(kHNB), st.hwU.resize(kHNB), st.hwD.resize(kHNB), st.tc.resize(kHNB), st.htP.resize(kHNB), st.htN.resize(kHNB);
			for (int i = 0; i < kHNB; ++i) {
				st.wc[i] = (ylo[i] + yhi[i]) / 2, st.hwU[i] = std::max(0.003, yhi[i] - st.wc[i]), st.hwD[i] = std::max(0.003, st.wc[i] - ylo[i]);
				st.tc[i] = (tlo[i] + thi[i]) / 2, st.htP[i] = std::max(0.0015, thi[i] - st.tc[i]), st.htN[i] = std::max(0.0015, st.tc[i] - tlo[i]);
			}
			st.wc0 = st.wc[0], st.tc0 = st.tc[0];
			st.hbU = std::min(st.hwU[0], MeanOf(st.hwU)), st.hbD = std::min(st.hwD[0], MeanOf(st.hwD));  // the eye's height, or the strip's own if it's lower (a back spike)
			st.TbP = std::max(st.htP[0], 1.5 * MeanOf(st.htP)), st.TbN = std::max(st.htN[0], 1.5 * MeanOf(st.htN));
			st.S = st.edged ? static_cast<int>(Clamp(JsRound(st.Lr / 0.05), 2, 5)) : static_cast<int>(Clamp(JsRound(st.Lr / 0.07), 1, 2));
			total += st.S;
		}
		while (total > 10) {
			auto* big = &strips[0];
			for (auto& st : strips) {
				if (st.S > big->S) {
					big = &st;
				}
			}
			if (big->S <= 1) {
				break;
			}
			big->S--, total--;
		}
		m_mk.clear();
		int off = 0;
		for (std::size_t k = 0; k < strips.size(); ++k) {
			strips[k].off = off;
			for (int j = 0; j < strips[k].S; ++j) {
				m_mk.push_back({ static_cast<int>(k), j });
			}
			off += strips[k].S;
		}
		m_strips = std::move(strips);
		m_S = off;
		m_hx = hx, m_hz = hz, m_haftR = haftR, m_r0 = r0, m_eyeLo = eyeLo, m_hLf = 0.45;
		m_y0 = H0, m_y1 = H1, m_yMin = y0, m_yMax = y1, m_zc = hz, m_cx0 = hx;
		m_draw.assign(m_S, 0.0), m_bevL.assign(m_S, 0.0), m_bevR.assign(m_S, 0.0);
		for (const auto& st : m_strips) {
			if (!st.edged) {  // a poll is only drawn out
				for (int j = 0; j < st.S; ++j) {
					m_bevL[st.off + j] = m_bevR[st.off + j] = 1.0;
				}
			}
		}
		// per vertex: its strip, how far out along it, and where it sits in the billet
		m_bp.clear(), m_hp.clear();
		double reachCl = girth * 1.5;
		for (const auto& st : m_strips) {
			reachCl = std::max(reachCl, st.r0 + st.Lr);
		}
		reachCl += 0.01;
		for (const auto& p : m_parts) {
			BladePart         bp;
			HeadPart          hp;
			const std::size_t n = p.Count();
			hp.K.assign(n, -1), hp.SF.assign(n, 0), hp.HD.assign(n, 0);
			hp.U.assign(n, 0.0f), hp.Y0.assign(n, 0.0f), hp.T0.assign(n, 0.0f), hp.YB.assign(n, 0.0f), hp.TB.assign(n, 0.0f);
			for (std::size_t v = 0; v < n; ++v) {
				const double x = p.pos[v * 3], y = p.pos[v * 3 + 1], z = p.pos[v * 3 + 2];
				if (!inHead(y) || isHaft(x, y, z)) {
					continue;
				}
				hp.HD[v] = 1;
				double    r;
				const int k = which(x, z, m_strips, r);
				if (r <= r0) {
					continue;  // the eye: as it is
				}
				const auto&  st = m_strips[k];
				const double u = Clamp((r - r0) / st.Lr, 0, 1), t = (x - hx) * st.T.x + (z - hz) * st.T.z;
				const double wcU = Smp1(st.wc, u), hwS = y >= wcU ? Smp1(st.hwU, u) : Smp1(st.hwD, u);
				const int    s = y >= wcU ? 1 : -1;
				const double tcU = Smp1(st.tc, u);
				const int    f = t >= tcU ? 1 : -1;
				const double htF = f > 0 ? Smp1(st.htP, u) : Smp1(st.htN, u);
				hp.K[v] = static_cast<std::int8_t>(k), hp.U[v] = static_cast<float>(u), hp.Y0[v] = static_cast<float>(y), hp.T0[v] = static_cast<float>(t), hp.SF[v] = static_cast<std::int8_t>(f);
				hp.YB[v] = static_cast<float>(st.wc0 + Clamp((y - wcU) / hwS, -1, 1) * HeadHb(st, u, s));
				hp.TB[v] = static_cast<float>(st.tc0 + Clamp((t - tcU) / htF, -1, 1) * HeadTb(st, u, f));
			}
			// a mace's or warhammer's long triangles that run from the head on down (or up) past it: their ends outside it
			// brought in to the head's own span while it's worked (kept where they are across, the height clipped), so none of
			// the head goes missing
			hp.CL.assign(n, 0), hp.h0 = static_cast<float>(H0), hp.h1 = static_cast<float>(H1);
			{
				for (std::size_t k = 0; k + 2 < p.idx.size(); k += 3) {
					const std::uint32_t t3[3] = { p.idx[k], p.idx[k + 1], p.idx[k + 2] };
					if (t3[0] >= n || t3[1] >= n || t3[2] >= n) {
						continue;
					}
					const int hd = hp.HD[t3[0]] + hp.HD[t3[1]] + hp.HD[t3[2]];
					if (hd == 0 || hd == 3) {
						continue;
					}
					bool ok = true, any = false;  // (only within the head's own reach round the haft: nothing else is pulled in)
					for (const auto v : t3) {
						if (!hp.HD[v] && !inHead(p.pos[v * 3 + 1])) {
							any = true;
							ok = ok && std::hypot(p.pos[v * 3] - hx, p.pos[v * 3 + 2] - hz) <= reachCl;
						}
					}
					for (const auto v : t3) {
						if (any && ok && !hp.HD[v] && !inHead(p.pos[v * 3 + 1])) {
							hp.CL[v] = 1;
						}
					}
				}
			}
			for (std::size_t k = 0; k + 2 < p.idx.size(); k += 3) {
				const auto a = p.idx[k], b = p.idx[k + 1], c = p.idx[k + 2];
				const auto w = [&](std::uint32_t v) { return hp.HD[v] || hp.CL[v]; };
				if (a < n && b < n && c < n && w(a) && w(b) && w(c)) {
					bp.bladeIdx.insert(bp.bladeIdx.end(), { a, b, c });
				}
			}
			bp.capAt = bp.bladeIdx.size();  // (the caps aren't counted in the normals: they're shaded as their rims)
			HeadCaps(p.pos, bp.bladeIdx, hx, hz, V{ hx, (H0 + H1) / 2, hz }, girth);
			m_bp.push_back(std::move(bp));
			m_hp.push_back(std::move(hp));
		}
		m_heat.assign(m_S, 0.05), m_burn.assign(m_S, 0.0);
		m_warp = 0, m_polish = 0, m_scaleLook = 1, m_dirty = true, m_hs = kHeatScale - (m_family == HeadSpec::Family::Mace ? 0.25 : 0.0);  // (a mace shown a little smaller: its head reads big)
		m_par = 3 + 1;
		m_hiltShown = false;
		m_now.assign(m_parts.size(), {});
		for (std::size_t i = 0; i < m_parts.size(); ++i) {
			m_now[i] = m_parts[i].pos;
		}
		m_phase = Phase::Ask;
		m_pass = 0, m_flipped = false, m_active = -1, m_haveAnchorY = false, m_haveAnvilAt = false, m_hk = 0, m_between = false, m_returnAt = 0, m_finishAt = 0;
		m_heats = 0, m_fire = 0, m_blows = 0, m_blowScore = 0, m_cold = 0, m_offHits = 0, m_forQuench = false, m_leaving = false, m_slide = kSlideRest;
		m_ing.on = false;
		ShowNow();
		Morph();
		MakeIngot();
		Morph();
		PlaceWork(0, true);
		CamFor(Phase::Ask, m_camPos, m_camLook);
		m_camLookShaken = m_camLook;
		bool any = false;
		for (const auto& bp : m_bp) {
			any = any || !bp.bladeIdx.empty();
		}
		return any;
	}

	double Forge::HeadHb(const Strip& st, double u, int s) const  // the billet's half-height up or down: the root's at the eye, the bar's further out
	{
		return LerpD(s > 0 ? st.hwU[0] : st.hwD[0], s > 0 ? st.hbU : st.hbD, SStep(0, 0.25, u));
	}
	double Forge::HeadTb(const Strip& st, double u, int f) const  // the billet's half-thickness on a face: the root's at the eye, the bar's further out
	{
		return LerpD(f > 0 ? st.htP[0] : st.htN[0], f > 0 ? st.TbP : st.TbN, SStep(0, 0.25, u));
	}
	double Forge::SegSmp(const std::vector<double>& a, const Strip& st, double u) const
	{
		const int    n = st.S;
		const double f = Clamp(u, 0, 1) * n - 0.5;
		const int    i = static_cast<int>(std::floor(f));
		const double t = f - i;
		const int    i0 = std::clamp(i, 0, n - 1), i1 = std::clamp(i + 1, 0, n - 1);
		return a[st.off + i0] + (a[st.off + i1] - a[st.off + i0]) * t;
	}
	double Forge::HDraw(const Strip& st, double u) const { return Clamp(SegSmp(m_sDraw, st, u), 0, 1.08); }
	double Forge::HKW(const Strip& st, double u) const
	{
		return st.edged ? Clamp(0.5 * SegSmp(m_sDraw, st, u) + 0.25 * (SegSmp(m_sBevR, st, u) + SegSmp(m_sBevL, st, u)), 0, 1.08) : HDraw(st, u);
	}
	double Forge::HKT(const Strip& st, double u, int f) const
	{
		return st.edged ? Clamp(0.5 * SegSmp(m_sDraw, st, u) + 0.5 * SegSmp(f > 0 ? m_sBevR : m_sBevL, st, u), 0, 1.08) : HDraw(st, u);
	}
	void Forge::HeadTables()  // how far out each point of each strip sits: the drawn length of every section inside it, added up
	{
		for (auto& st : m_strips) {
			constexpr int n = 32;
			st.rc.assign(n + 1, 0.0);
			for (int k = 1; k <= n; ++k) {
				st.rc[k] = st.rc[k - 1] + (m_hLf + (1 - m_hLf) * HDraw(st, (k - 0.5) / n)) / n;
			}
		}
	}
	double Forge::HReach(const Strip& st, double u) const
	{
		const auto&  rc = st.rc;
		const int    n = static_cast<int>(rc.size()) - 1;
		if (n < 1) {
			return st.r0 + st.Lr * u;
		}
		const double f = Clamp(u, 0, 1) * n;
		const int    i = std::min(n - 1, static_cast<int>(std::floor(f)));
		return st.r0 + st.Lr * (rc[i] + (rc[i + 1] - rc[i]) * (f - i));
	}
	double Forge::UFromReach(const Strip& st, double r) const
	{
		double a = 0, b = 1;
		for (int k = 0; k < 22; ++k) {
			const double m = (a + b) / 2;
			if (HReach(st, m) < r) {
				a = m;
			} else {
				b = m;
			}
		}
		return (a + b) / 2;
	}
	Forge::HeadSec Forge::HeadAt(const Strip& st, double u) const  // the strip's section at u as it is now
	{
		const double kw = HKW(st, u), kp = HKT(st, u, 1), kn = HKT(st, u, -1);
		return { HReach(st, u), LerpD(st.wc0, Smp1(st.wc, u), kw), LerpD(HeadHb(st, u, 1), Smp1(st.hwU, u), kw), LerpD(HeadHb(st, u, -1), Smp1(st.hwD, u), kw),
			LerpD(st.tc0, Smp1(st.tc, u), (kp + kn) / 2), LerpD(HeadTb(st, u, 1), Smp1(st.htP, u), kp), LerpD(HeadTb(st, u, -1), Smp1(st.htN, u), kn) };
	}
	V Forge::HeadLocal(const Strip& st, double r, double y, double t) const
	{
		return { m_hx + st.R.x * r + st.T.x * t, y, m_hz + st.R.z * r + st.T.z * t };
	}
	void Forge::MorphHead()
	{
		HeadTables();
		for (std::size_t pi = 0; pi < m_hp.size(); ++pi) {
			const auto& P = m_hp[pi];
			const auto& orig = m_parts[pi].pos;
			auto&       a = m_now[pi];
			for (std::size_t v = 0; v < P.K.size(); ++v) {
				const std::size_t o = v * 3;
				const int         k = P.K[v];
				if (k < 0) {
					a[o] = orig[o], a[o + 1] = orig[o + 1], a[o + 2] = orig[o + 2];
					if (P.CL[v] && m_polish < 1) {
						a[o + 1] = std::clamp(orig[o + 1], P.h0, P.h1);  // (clipped to the head's span while it's worked)
					}
					continue;
				}
				const auto&  st = m_strips[k];
				const double u = P.U[v];
				const double r = HReach(st, u), y = P.YB[v] + (P.Y0[v] - P.YB[v]) * HKW(st, u), t = P.TB[v] + (P.T0[v] - P.TB[v]) * HKT(st, u, P.SF[v]) + m_warp * 0.05 * u * u;
				a[o] = static_cast<float>(m_hx + st.R.x * r + st.T.x * t), a[o + 1] = static_cast<float>(y), a[o + 2] = static_cast<float>(m_hz + st.R.z * r + st.T.z * t);
			}
			const auto& ing = m_bp[pi].ing;
			if (!ing.empty()) {  // the eye goes as the strips' roots do
				double root = 0;
				for (const auto& st : m_strips) {
					root += HDraw(st, 0);
				}
				root /= std::max<std::size_t>(1, m_strips.size());
				for (std::size_t v = 0; v < P.K.size(); ++v) {
					if (!P.HD[v] && !P.CL[v]) {
						continue;
					}
					const double g = IngotG(P.K[v] >= 0 ? HDraw(m_strips[P.K[v]], P.U[v]) : root);
					for (int k = 0; k < 3; ++k) {
						a[v * 3 + k] = static_cast<float>(ing[v * 3 + k] + (a[v * 3 + k] - ing[v * 3 + k]) * g);
					}
				}
			}
		}
		Normals();
		m_dirty = false;
	}
	double Forge::MarkU(const MarkRef& m) const { return std::min((m.j + 0.5) / m_strips[m.k].S, 0.9); }
	V Forge::HeadMark(int i, int top, double jit) const  // a mark on the face that's up, somewhere up or down the strip's height
	{
		const auto&   m = m_mk[std::clamp(i, 0, static_cast<int>(m_mk.size()) - 1)];
		const auto&   st = m_strips[m.k];
		const HeadSec s = HeadAt(st, MarkU(m));
		const double  u = MarkU(m);
		const V       want = IngotAt(HeadLocal(st, s.r, s.wc + jit * 0.35 * (jit > 0 ? s.hu : s.hd), top > 0 ? s.tc + s.tp : s.tc - s.tn), HDraw(st, u));
		// on the metal itself: the nearest point of that part's face that's up, as the mesh is now (an axe's bit has holes, a beard
		// gaps), never in the tongs' jaws
		const V      g = GripLocal(0.02), upv = st.T * static_cast<double>(top);
		const double tipY = g.y + TongReach() + 0.012;
		double       bd = 1e18;
		V            best = OffTongs(want);
		for (int any = 0; any < 2 && bd > 1e17; ++any)  // (an ingot's part can be all on its sides: then any of its top)
		for (std::size_t pi = 0; pi < m_hp.size() && pi < m_nowN.size(); ++pi) {
			const auto& P = m_hp[pi];
			const auto& a = m_now[pi];
			const auto& nn = m_nowN[pi];
			for (std::size_t v = 0; v < P.K.size(); ++v) {
				if ((any ? !P.HD[v] : P.K[v] != m.k) || nn.size() < v * 3 + 3 || nn[v * 3] * upv.x + nn[v * 3 + 1] * upv.y + nn[v * 3 + 2] * upv.z < 0.55) {
					continue;
				}
				const V q{ a[v * 3], a[v * 3 + 1], a[v * 3 + 2] };
				if (q.y < tipY && std::hypot(q.x - g.x, q.z - g.z) < 0.055) {
					continue;
				}
				const double d = (q - want).Length();
				if (d < bd) {
					bd = d, best = q;
				}
			}
		}
		return best;
	}
	int Forge::NearestMarkHead(const V& p) const  // a blow off the mark: the part of the head it landed on
	{
		const bool draw = m_pass == 0;
		int        bi = 0;
		double     bd = 1e18;
		for (int i = 0; i < m_S; ++i) {
			if (!draw && !m_strips[m_mk[i].k].edged) {
				continue;
			}
			const double d = (HeadMark(i, m_flipped ? -1 : 1, 0) - p).Length();
			if (d < bd) {
				bd = d, bi = i;
			}
		}
		return bi;
	}
	Q Forge::QHead(const Strip& st, const V& Rw, const V& Yw, const V& Tw) const  // the turn that lays a strip's way out, the haft's way and its face's way onto these
	{
		return (M3::Cols(Rw, Yw, Tw) * M3::Cols(st.R, kUp, st.T).T()).ToQuat();
	}
	Pose Forge::PoseAnvilHead()  // the strip being worked lies across the face, out away from the smith, face up; the eye hangs past the near edge
	{
		const int     k = CurMark();
		const auto&   st = m_strips[k >= 0 ? m_mk[k].k : std::clamp(m_hk, 0, static_cast<int>(m_strips.size()) - 1)];
		const double  u = k >= 0 ? MarkU(m_mk[k]) : 0.5;
		const V       side = AnvilAxis().Cross(kUp).Normalized(), away = -side;
		const int     top = m_flipped ? -1 : 1;
		const V       Tw = kUp * top;
		Pose          p;
		p.q = QHead(st, away, away.Cross(Tw), Tw);
		double bt = 0;  // it rests on the lowest of its underside thereabouts
		bool   have = false;
		for (const double du : { -0.12, -0.06, 0.0, 0.06, 0.12 }) {
			const HeadSec s = HeadAt(st, Clamp(u + du, 0, 1));
			const double  b = top > 0 ? s.tc - s.tn : s.tc + s.tp;
			bt = !have ? b : top > 0 ? std::min(bt, b) : std::max(bt, b);
			have = true;
		}
		const HeadSec s = HeadAt(st, u);
		const double  j = k >= 0 ? m_jit : 0, d = HDraw(st, u);
		const V       under = IngotAt(HeadLocal(st, s.r, s.wc + j * 0.35 * (j > 0 ? s.hu : s.hd), bt), d);
		// how far out from the edge: from the part's root (while it's an ingot, the ingot's end nearest the smith)
		const auto   rOf = [&](const V& q) { return (q.x - m_hx) * st.R.x + (q.z - m_hz) * st.R.z; };
		const double rNear = m_ing.on ? LerpD(rOf({ m_ing.c[0], m_ing.c[1], m_ing.c[2] }) - (std::abs(st.R.x) * m_ing.H[0] + std::abs(st.R.z) * m_ing.H[2]), st.r0, IngotG(d)) : st.r0;
		const double across = Clamp(kAnvilEdge - (rOf(under) - rNear), -kAnvilEdge + 0.02, kAnvilEdge);
		m_anvilAt = across, m_haveAnvilAt = true;
		p.p = kAnvilFace + side * across - p.q.Rotate(under);
		return p;
	}
	double Forge::HeadUp() const  // how far the head stands off its haft: its bit's (or first way's) reach, and its back's
	{
		const auto& s0 = m_strips[0];
		double      back = m_r0;
		for (const auto& st : m_strips) {
			if (st.R.Dot(s0.R) < -0.5) {
				back = std::max(back, HReach(st, 1));
			}
		}
		return HReach(s0, 1) + back;
	}

	// ------------------------------------------------------------------ the ingot, and the shape shown
	namespace
	{
		constexpr double kIngDone = 0.9;  // how much drawing out turns the ingot into the billet: the whole first pass
	}
	void Forge::ShowNow()
	{
		m_sDraw = m_draw, m_sBevL = m_bevL, m_sBevR = m_bevR;
		m_dirty = true;
	}
	void Forge::StepShown(double dt)  // follows the work's own progress: a blow's change lands with the blow (a tenth of a second), and nothing moves between blows
	{
		const double k = 1 - std::exp(-dt * 22);
		bool         moved = false;
		for (auto [a, b] : { std::pair{ &m_sDraw, &m_draw }, std::pair{ &m_sBevL, &m_bevL }, std::pair{ &m_sBevR, &m_bevR } }) {
			if (a->size() != b->size()) {
				*a = *b, moved = true;
				continue;
			}
			for (std::size_t i = 0; i < a->size(); ++i) {
				const double d = (*b)[i] - (*a)[i];
				if (std::abs(d) > 1e-4) {
					(*a)[i] += std::abs(d) < 2e-3 ? d : d * k;
					moved = true;
				}
			}
		}
		if (moved) {
			m_dirty = true;
		}
	}
	double Forge::IngotG(double d) const { return m_ing.on ? SStep(0, kIngDone, d) : 1.0; }
	V Forge::ToIngot(const V& p) const  // where a point of the billet sits in the ingot: its box pushed out to the bar's faces, the top narrower and shorter
	{
		const auto   box = [](double x) { return (x < 0 ? -1.0 : 1.0) * std::pow(std::min(1.0, std::abs(x)), 0.35); };
		const double a[3] = { p.x, p.y, p.z };
		double       n[3], o[3];
		for (int k = 0; k < 3; ++k) {
			n[k] = box((a[k] - m_ing.c[k]) / m_ing.h[k]);
		}
		const double top = (n[m_ing.up] + 1) / 2;  // 0 its foot, 1 its top
		o[m_ing.len] = m_ing.c[m_ing.len] + n[m_ing.len] * m_ing.H[m_ing.len] * (1 - 0.14 * top);
		o[m_ing.wid] = m_ing.c[m_ing.wid] + n[m_ing.wid] * m_ing.H[m_ing.wid] * (1 - 0.24 * top);
		o[m_ing.up] = m_ing.c[m_ing.up] + n[m_ing.up] * m_ing.H[m_ing.up];
		return { o[0], o[1], o[2] };
	}
	V Forge::IngotAt(const V& p, double d) const  // a point on the work as it's shown now
	{
		const double g = IngotG(d);
		return g >= 1 ? p : Lerp(ToIngot(p), p, g);
	}
	double Forge::TongReach() const { return m_head ? 0.03 : m_jaw; }  // how far past the grip the tongs' jaws reach
	V Forge::OffTongs(V p) const  // a mark never under the tongs' jaws: on what's within their reach of the haft's line, pushed out past their tips
	{
		const V      g = GripLocal(0.02);
		const double tip = g.y + TongReach() + (m_head ? 0.012 : 0.03);
		if (p.y < tip && std::hypot(p.x - g.x, p.z - g.z) < 0.055) {
			p.y = tip;
		}
		return p;
	}
	V Forge::GripLocal(double dy) const  // where the tongs hold it: the tang (a head: the eye's foot); while it's an ingot, its end
	{
		if (m_head) {
			double root = 0;
			for (const auto& st : m_strips) {
				root += HDraw(st, 0);
			}
			return IngotAt({ m_hx, m_eyeLo + dy, m_hz }, root / std::max<std::size_t>(1, m_strips.size()));
		}
		return IngotAt({ m_cx0, m_y0 + dy, m_zc }, PY(0));
	}
	void Forge::MakeIngot()  // from the billet as it is now (nothing drawn yet): its box, made a bar with a sloped top
	{
		double lo[3] = { 1e9, 1e9, 1e9 }, hi[3] = { -1e9, -1e9, -1e9 };
		const auto work = [&](std::size_t pi, std::size_t v) { return m_head ? (m_hp[pi].HD[v] || m_hp[pi].CL[v]) : m_bp[pi].bl[v] != 0; };
		for (std::size_t pi = 0; pi < m_now.size(); ++pi) {
			for (std::size_t v = 0; v < m_now[pi].size() / 3; ++v) {
				if (work(pi, v)) {
					for (int k = 0; k < 3; ++k) {
						lo[k] = std::min(lo[k], static_cast<double>(m_now[pi][v * 3 + k])), hi[k] = std::max(hi[k], static_cast<double>(m_now[pi][v * 3 + k]));
					}
				}
			}
		}
		if (lo[0] > hi[0]) {
			return;
		}
		for (int k = 0; k < 3; ++k) {
			m_ing.c[k] = (lo[k] + hi[k]) / 2, m_ing.h[k] = std::max(1e-4, (hi[k] - lo[k]) / 2);
		}
		// its length the billet's longest way; its height the way that's up on the anvil (a blade's z, a head's face); its width the other
		const int up = m_head ? (std::abs(m_strips[0].T.x) > std::abs(m_strips[0].T.z) ? 0 : 2) : 2;
		int       r0 = up == 0 ? 1 : 0, r1 = up == 2 ? 1 : 2;
		const int len = m_ing.h[r0] >= m_ing.h[r1] ? r0 : r1, wid = len == r0 ? r1 : r0;
		m_ing.up = up, m_ing.len = len, m_ing.wid = wid;
		m_ing.H[len] = Clamp(m_ing.h[len] * 0.6, 0.05, 0.11);
		m_ing.H[wid] = Clamp(std::max(m_ing.h[wid], 0.022), 0.022, 0.034);
		m_ing.H[up] = Clamp(std::max(m_ing.h[up] * 1.2, 0.013), 0.013, 0.02);
		for (std::size_t pi = 0; pi < m_now.size(); ++pi) {
			auto& ing = m_bp[pi].ing;
			ing = m_now[pi];
			for (std::size_t v = 0; v < ing.size() / 3; ++v) {
				if (work(pi, v)) {
					const V q = ToIngot({ ing[v * 3], ing[v * 3 + 1], ing[v * 3 + 2] });
					ing[v * 3] = static_cast<float>(q.x), ing[v * 3 + 1] = static_cast<float>(q.y), ing[v * 3 + 2] = static_cast<float>(q.z);
				}
			}
		}
		m_ing.on = true, m_dirty = true;
	}

	// ------------------------------------------------------------------ the blade's shape now, along it
	double Forge::Smp(const std::vector<double>& a, double u) const
	{
		const int    n = static_cast<int>(a.size());
		const double f = Clamp(u, 0, 1) * n - 0.5;
		const int    i = static_cast<int>(std::floor(f));
		const double t = f - i;
		const int    i0 = std::clamp(i, 0, n - 1), i1 = std::clamp(i + 1, 0, n - 1);
		return a[i0] + (a[i1] - a[i0]) * t;
	}
	// a blade's cells (its marks) run from past what the tongs hold to the tip; the held part forms with the first
	double Forge::Cu(double u) const { return m_uJ > 0 ? Clamp((u - m_uJ) / (1 - m_uJ), 0, 1) : u; }
	double Forge::MarkUB(int i) const { return std::min(m_uJ + (i + 0.5) / m_S * (1 - m_uJ), 0.92); }
	double Forge::PY(double u) const { return Clamp(Smp(m_sDraw, Cu(u)), 0, 1.08); }
	double Forge::PXs(double u, int s) const { return Clamp(0.5 * Smp(m_sDraw, Cu(u)) + 0.5 * Smp(s > 0 ? m_sBevR : m_sBevL, Cu(u)), 0, 1.08); }
	double Forge::PZ(double u) const { return Clamp(0.5 * Smp(m_sDraw, Cu(u)) + 0.25 * (Smp(m_sBevR, Cu(u)) + Smp(m_sBevL, Cu(u))), 0, 1.08); }
	const std::vector<double>& Forge::LenTable() const
	{
		// how far along the bar each point sits: the drawn length of every section before it, added up
		if (m_ysig == m_sDraw && m_yc.size() == kYN + 1) {
			return m_yc;
		}
		m_yc.assign(kYN + 1, 0.0);
		for (int k = 1; k <= kYN; ++k) {
			m_yc[k] = m_yc[k - 1] + (m_Lf + (1 - m_Lf) * PY((k - 0.5) / kYN)) / kYN;
		}
		m_ysig = m_sDraw;
		return m_yc;
	}
	double Forge::YAt(double u) const
	{
		const auto&  yc = LenTable();
		const double f = Clamp(u, 0, 1) * kYN;
		const int    i = std::min(kYN - 1, static_cast<int>(std::floor(f)));
		return m_y0 + m_L * (yc[i] + (yc[i + 1] - yc[i]) * (f - i));
	}
	double Forge::HwAt(double u, int s) const { return LerpD(m_Wb, s > 0 ? Smp(m_hwR, u) : Smp(m_hwL, u), PXs(u, s)); }
	double Forge::CxAt(double u) const { return LerpD(m_cx0, Smp(m_cx, u), 0.5 * (PXs(u, 1) + PXs(u, -1))); }
	double Forge::HtAt(double u) const { return LerpD(m_Tb, Smp(m_ht, u), PZ(u)); }
	double Forge::UFromY(double y) const
	{
		double a = 0, b = 1;
		for (int k = 0; k < 22; ++k) {
			const double m = (a + b) / 2;
			if (YAt(m) < y) {
				a = m;
			} else {
				b = m;
			}
		}
		return (a + b) / 2;
	}
	std::vector<double>& Forge::PassArr(int k)
	{
		return k == 0 ? m_draw : k == 1 ? m_bevR : m_bevL;
	}
	const std::vector<double>& Forge::PassArrC(int k) const { return const_cast<Forge*>(this)->PassArr(k); }
	const char* Forge::passName(int a_k) const
	{
		const int k = std::clamp(a_k, 0, 2);
		return m_head ? kHeadPasses[m_pick ? 3 : static_cast<int>(m_family)][k].name : kBladePasses[k].name;
	}

	// ------------------------------------------------------------------ the work's vertices now
	void Forge::Morph()
	{
		if (m_head) {
			MorphHead();
			return;
		}
		for (std::size_t pi = 0; pi < m_bp.size(); ++pi) {
			const auto&       P = m_bp[pi];
			const auto&       orig = m_parts[pi].pos;
			auto&             a = m_now[pi];
			const std::size_t n = orig.size() / 3;
			for (std::size_t v = 0; v < n; ++v) {
				const std::size_t o = v * 3;
				if (!P.bl[v]) {
					a[o] = orig[o], a[o + 1] = orig[o + 1], a[o + 2] = orig[o + 2];
					continue;
				}
				const double u = P.U[v];
				const int    s = P.side[v];
				const double kx = PXs(u, s), kz = PZ(u);
				a[o] = static_cast<float>(P.bil[o] + (orig[o] - P.bil[o]) * kx);
				a[o + 1] = static_cast<float>(YAt(u) + (orig[o + 1] - (m_y0 + u * m_L)));  // (blade vertices sit at y0 + u L in the mesh, so this is yAt(u))
				a[o + 2] = static_cast<float>(P.bil[o + 2] + (orig[o + 2] - P.bil[o + 2]) * kz + m_warp * 0.07 * u * u);
				if (!P.ing.empty()) {
					const double g = IngotG(PY(u));
					for (int k = 0; k < 3; ++k) {
						a[o + k] = static_cast<float>(P.ing[o + k] + (a[o + k] - P.ing[o + k]) * g);
					}
				}
			}
		}
	
		Normals();
		m_dirty = false;
	}

	// Normals for what's drawn: worked, from its faces now (welded through its seams, so the seams don't show);
	// finished, its own again
	void Forge::Normals()
	{
		m_nowN.resize(m_now.size());
		for (std::size_t pi = 0; pi < m_now.size(); ++pi) {
			const auto& pos = m_now[pi];
			auto&       N = m_nowN[pi];
			const auto& part = m_parts[pi];
			N.assign(pos.size(), 0.0f);
			const bool own = m_polish >= 1.0 && part.nrm.size() == pos.size();
			if (own) {
				for (std::size_t v = 0; v < pos.size() / 3; ++v) {
					V n{ part.nrm[v * 3], part.nrm[v * 3 + 1], part.nrm[v * 3 + 2] };
					n = n.Normalized();
					N[v * 3] = static_cast<float>(n.x), N[v * 3 + 1] = static_cast<float>(n.y), N[v * 3 + 2] = static_cast<float>(n.z);
				}
				continue;
			}
			const auto& idx = m_bp[pi].bladeIdx;
			// welded by where each vertex was in the mesh: one normal a point
			std::unordered_map<std::uint64_t, std::uint32_t> wmap;
			std::vector<std::uint32_t>                       wid(pos.size() / 3);
			std::vector<V>                                   acc;
			for (std::size_t v = 0; v < pos.size() / 3; ++v) {
				const auto q = [](float f) { return static_cast<std::uint64_t>(static_cast<std::int64_t>(JsRound(f * 2000.0)) + (1 << 20)) & 0x1FFFFF; };
				const std::uint64_t k = q(part.pos[v * 3]) | (q(part.pos[v * 3 + 1]) << 21) | (q(part.pos[v * 3 + 2]) << 42);
				auto [it, fresh] = wmap.try_emplace(k, static_cast<std::uint32_t>(acc.size()));
				if (fresh) {
					acc.push_back({});
				}
				wid[v] = it->second;
			}
			const std::size_t n = pos.size() / 3;
			for (std::size_t t = 0; t + 2 < std::min(idx.size(), m_bp[pi].capAt); t += 3) {
				const auto a = idx[t], b = idx[t + 1], c = idx[t + 2];
				if (a >= n || b >= n || c >= n) {
					continue;
				}
				const V pa{ pos[a * 3], pos[a * 3 + 1], pos[a * 3 + 2] }, pb{ pos[b * 3], pos[b * 3 + 1], pos[b * 3 + 2] }, pc{ pos[c * 3], pos[c * 3 + 1], pos[c * 3 + 2] };
				const V fn = (pb - pa).Cross(pc - pa);  // (area-weighted)
				acc[wid[a]] += fn, acc[wid[b]] += fn, acc[wid[c]] += fn;
			}
			for (std::size_t v = 0; v < n; ++v) {
				const V nn = acc[wid[v]].Normalized();
				N[v * 3] = static_cast<float>(nn.x), N[v * 3 + 1] = static_cast<float>(nn.y), N[v * 3 + 2] = static_cast<float>(nn.z);
			}
		}
	}

	const std::vector<std::uint32_t>& Forge::drawnIdx(std::size_t a_part) const
	{
		if (!m_hiltShown && a_part < m_bp.size()) {
			return m_bp[a_part].bladeIdx;
		}
		return m_parts[a_part].idx;
	}

	void Forge::HeatGrid(int& a_nx, int& a_ny, std::array<float, 12>& a_cells, V& a_o, V& a_x, V& a_y) const
	{
		a_cells.fill(0.0f);
		if (m_head) {
			a_ny = 1;
			a_o = { m_hx - 1.0, m_y0, 0 }, a_x = { 1.0, 0, 0 }, a_y = { 0, 1.0 / std::max(1e-4, m_y1 - m_y0), 0 };
			if (m_family == HeadSpec::Family::Mace) {
				a_nx = 1, a_cells[0] = static_cast<float>(meanHeat());
				return;
			}
			// twelve cells along x, from the reach of the way out to -x to that of the way out to +x
			double lo = m_r0, hi = m_r0, root = 0;
			for (const auto& st : m_strips) {
				(st.R.x < 0 ? lo : hi) = std::max(st.R.x < 0 ? lo : hi, HReach(st, 1));
				root += m_heat[st.off];
			}
			root /= std::max<std::size_t>(1, m_strips.size());
			a_nx = 12;
			a_o = { m_hx - lo, m_y0, 0 }, a_x = { 1.0 / std::max(1e-4, lo + hi), 0, 0 };
			for (int c = 0; c < 12; ++c) {
				const double x = -lo + (c + 0.5) / 12 * (lo + hi);
				double       h = root;
				for (const auto& st : m_strips) {
					if (st.R.x * x > m_r0 * std::abs(st.R.x)) {
						h = SegSmp(m_heat, st, UFromReach(st, std::abs(x)));
					}
				}
				a_cells[c] = static_cast<float>(h);
			}
			return;
		}
		a_nx = 1, a_ny = m_S;
		const double y0 = YAt(0), y1 = YAt(1);
		a_o = { m_cx0 - 1.0, y0, 0 };
		a_x = { 0.5, 0, 0 };
		a_y = { 0, 1.0 / std::max(1e-4, y1 - y0), 0 };
	
		for (int i = 0; i < std::min<int>(12, m_S); ++i) {
			a_cells[i] = static_cast<float>(m_heat[i]);
		}
	}

	double Forge::meanHeat() const
	{
		double s = 0;
		for (double h : m_heat) {
			s += h;
		}
		return m_heat.empty() ? 0 : s / m_heat.size();
	}
	bool Forge::steaming() const { return m_phase == Phase::Quench && m_quenchDepth > 0.6; }
	double Forge::workGlow(V& a_at) const
	{
		// the hot steel lighting what's round it
		const double mh = meanHeat();
		a_at = m_head ? m_pose.Apply({ m_hx, (m_y0 + m_y1) / 2, m_hz }) + V{ 0, 0.05, 0 } : m_pose.Apply({ m_cx0, (m_y0 + m_y1 * 0.6) / 1.6, m_zc + 0.05 });
		return m_phase == Phase::Result ? 0.0 : 3.5 * std::pow(Clamp((mh - 0.35) / 0.5, 0, 1), 1.5);
	}

	// ------------------------------------------------------------------ the marks
	V Forge::VPos(int pi, int v) const { return { m_now[pi][v * 3], m_now[pi][v * 3 + 1], m_now[pi][v * 3 + 2] }; }
	void Forge::PickMark()  // anywhere along the work and across it that still needs work, never where the last one was
	{
		if (m_pass >= 3) {
			m_active = -1;
			return;
		}
		const auto&      a = PassArr(m_pass);
		std::vector<int> live, cand, far;
		for (int i = 0; i < static_cast<int>(a.size()); ++i) {
			if (a[i] < kDone) {
				live.push_back(i);
			}
		}
		if (live.empty()) {
			m_active = -1;
			return;
		}
		for (int i : live) {
			if (i != m_active) {
				cand.push_back(i);
			}
		}
		if (cand.empty()) {
			cand = live;
		}
		if (m_head) {  // mostly on the same part of the head: each change turns it on the anvil
			const int        cur = m_active >= 0 ? m_mk[m_active].k : m_hk;
			std::vector<int> same;
			for (int i : cand) {
				if (m_mk[i].k == cur) {
					same.push_back(i);
				}
			}
			if (!same.empty() && Rnd() < 0.65) {
				cand = same;
			}
			m_active = cand[std::min<std::size_t>(cand.size() - 1, static_cast<std::size_t>(Rnd() * cand.size()))];
			m_jit = Rnd(-1, 1);
			m_hk = m_mk[m_active].k;
			return;
		}
		for (int i : cand) {
			if (std::abs(i - m_active) >= 2) {
				far.push_back(i);
			}
		}
		if (!far.empty() && Rnd() < 0.75) {
			cand = far;
		}
		m_active = cand[std::min<std::size_t>(cand.size() - 1, static_cast<std::size_t>(Rnd() * cand.size()))];
		m_jit = Rnd(-1, 1);
		const double y = YAt(MarkUB(m_active));
		if (!m_haveAnchorY || std::abs(y - m_anchorY) > 0.16) {  // shift the work along the anvil only when it must
			m_anchorY = y + Rnd(-0.09, 0.09);
			m_haveAnchorY = true;
		}
	}
	int Forge::CurMark()
	{
		if (m_pass >= 3 || m_between) {
			return -1;
		}
		if (m_active < 0 || PassArr(m_pass)[m_active] >= kDone) {
			PickMark();
		}
		return m_active;
	}
	V Forge::MarkLocal(int i, int pass)
	{
		if (m_head) {
			return HeadMark(i, m_flipped ? -1 : 1, m_jit);
		}
		const double u = MarkUB(i);
		const int    s = kBladePasses[std::clamp(pass, 0, 2)].side;
		// the edge being bevelled always lies towards the smith: turned over, the other edge does
		const double j = m_jit, hw = std::min(HwAt(u, 1), HwAt(u, -1));
		const double x = s == 0 ? CxAt(u) + j * 0.4 * hw : CxAt(u) + s * HwAt(u, s) * (0.55 + 0.12 * j);
		return OffTongs(IngotAt({ x, YAt(u), m_zc + (m_flipped ? -1 : 1) * HtAt(u) }, PY(u)));
	}
	bool Forge::markShown(V& a_at, V& a_normal, double& a_r) const
	{
		auto* self = const_cast<Forge*>(this);
		const int k = m_phase == Phase::Forge ? self->CurMark() : -1;
		if (k < 0) {
			return false;
		}
		// lying on the face that's up: a blade's is its z, a head's the face of the strip being worked
		const V n = m_head ? m_strips[m_mk[k].k].T * (m_flipped ? -1.0 : 1.0) : V{ 0, 0, m_flipped ? -1.0 : 1.0 };
		a_at = m_pose.Apply(self->MarkLocal(k, m_pass) + n * 0.0015);
		a_normal = m_pose.q.Rotate(n);
		a_r = 0.0125 * m_pose.s;
		return true;
	}

	// ------------------------------------------------------------------ poses
	double Forge::SlideOut() const { return -(((m_head ? m_y1 : YAt(1)) - m_y0) * m_hs * 0.8 + 0.12); }
	Pose Forge::PoseHeat() const  // tip into the coals, flat, the tang towards the smith
	{
		// over the rim and steeply down into the fire, as the forge's own irons lie
		const V Y = V{ -0.15, -0.42, -0.9 }.Normalized();
		const V Zv = (kUp - Y * Y.y).Normalized(), X = Y.Cross(Zv);
		Pose    r;
		r.q = m_head ? QHead(m_strips[0], Zv.Cross(Y), Y, Zv) : Basis(X, Y, Zv);  // a head: top first, held by the eye, its face up
		V grip{ 0.2, 0.76, -1.7 };  // the tongs reaching over the rim and into the pit (the work's then laid down into the coals)
		r.s = m_hs;  // shown larger in the fire, to read at the forge's distance
		grip += Y * m_slide;  // held deeper in the coals, drawn back a little, or slid out over the rim
		r.p = grip - r.q.Rotate(GripLocal(0.01)) * r.s;
		// laid down into the coals: its lowest point set just into the bed's top, whatever its shape (a head's held high by
		// the eye), no further than the tongs can go and still clear the forge's rim, and as far as it's in the fire (drawn
		// out over the rim, it rises with the tongs as it was)
		constexpr double kCoalTop = 0.43, kCoalDrop = 0.14, kCoalSink = 0.07;
		double           low = 1e9;
		for (std::size_t pi = 0; pi < m_now.size(); ++pi) {
			for (const auto i : drawnIdx(pi)) {
				low = std::min(low, r.p.y + (r.q.Rotate(V{ m_now[pi][i * 3], m_now[pi][i * 3 + 1], m_now[pi][i * 3 + 2] }) * r.s).y);
			}
		}
		const double out = SlideOut(), inFire = Clamp((m_slide - out * 0.45) / (kSlideRest - out * 0.45), 0, 1);
		// (pushed deeper, it sinks on down into them: the slide's a push into the bed, not along over its top)
		const double deep = Clamp((m_slide - kSlideRest) / (kSlideDeep - kSlideRest), 0, 1);
		if (low < 1e8) {
			r.p.y += std::max(kCoalTop - kCoalSink * deep - low, -kCoalDrop) * inFire;
		}
		// and never into the forge's stones: the work and the tongs (their jaws to the ends of their handles) lifted clear
		// of them
		std::vector<V> pts;
		for (std::size_t pi = 0; pi < m_now.size(); ++pi) {
			const auto& ix = drawnIdx(pi);
			for (std::size_t k = 0; k < ix.size(); k += 3) {
				const auto i = ix[k];
				pts.push_back(r.p + r.q.Rotate(V{ m_now[pi][i * 3], m_now[pi][i * 3 + 1], m_now[pi][i * 3 + 2] }) * r.s);
			}
		}
		const V g = r.p + r.q.Rotate(GripLocal(0.02)) * r.s, along = r.q.Rotate(V{ 0, -1, 0 });
		for (double k = -0.04; k <= 0.62; k += 0.02) {
			pts.push_back(g + along * (k * r.s) - V{ 0, 0.015 * r.s, 0 });
		}
		const auto need = [&](double d) {
			double lift = 0;
			for (const auto& t : pts) {
				const V      at = t - Y * d;
				const double h = StoneHeight(at.x, at.z);
				if (h > 0) {
					lift = std::max(lift, h + 0.012 - at.y);
				}
			}
			return lift;
		};
		r.p.y += need(0);  // (lifted only: drawn back, it fought the push deeper and poked at the coals)
		return r;
	}
	Pose Forge::PoseAnvil()  // flat on the face, along the anvil, the mark under the hammer
	{
		if (m_head) {
			return PoseAnvilHead();
		}
		const V Yd = AnvilAxis(), Zv = kUp, X = Yd.Cross(Zv);
		Pose    r;
		r.q = Basis(X, Yd, Zv);
		if (m_flipped) {
			r.q = r.q * AxisAngle({ 0, 1, 0 }, kPi);
		}
		if (!m_haveAnchorY) {
			CurMark();
		}
		const double ay = m_haveAnchorY ? m_anchorY : YAt(0.5), au = UFromY(ay);
		const V      m = IngotAt({ CxAt(au), ay, m_zc - (m_flipped ? -1 : 1) * HtAt(au) }, PY(au));  // the underside sits on the face
		r.p = kAnvilFace - r.q.Rotate(m);
		return r;
	}
	Pose Forge::PoseQuench() const  // edge down, along the trough
	{
		if (m_head) {  // its bit, face or flange down, the haft's way along the trough
			// the trough's shallower than a head's tall: it goes in edge first but tipped over toward flat, as steep as still lets
			// all of it go under (measured on the head as it is), the haft's way along the trough
			const auto&  st = m_strips[0];
			const V      Yw = TroughAxis(), across = kUp.Cross(Yw).Normalized();
			const double room = kWater.y - kTroughFloor - 0.035;
			Pose         r;
			double       lo = 0, hi = 0, bestSpan = 1e9;
			for (double tip = 1.2; tip >= 0.12; tip -= 0.06) {
				const V Rw = (across * std::cos(tip) + V{ 0, -std::sin(tip), 0 }).Normalized();
				const Q qq = QHead(st, Rw, Yw, Yw.Cross(Rw));
				double  l = 1e9, h = -1e9;
				for (std::size_t pi = 0; pi < m_now.size(); ++pi) {
					for (const auto i : drawnIdx(pi)) {
						const double y = qq.Rotate(V{ m_now[pi][i * 3], m_now[pi][i * 3 + 1], m_now[pi][i * 3 + 2] }).y;
						l = std::min(l, y), h = std::max(h, y);
					}
				}
				if (h - l < bestSpan || h - l <= room) {
					bestSpan = h - l, r.q = qq, lo = l, hi = h;
				}
				if (h - l <= room) {
					break;
				}
			}
			const V      mid = r.q.Rotate({ m_hx, (m_y0 + m_y1) / 2, m_hz });
			const double from = kWater.y + 0.26 - lo, to = std::max(kWater.y - 0.02 - hi, kTroughFloor + 0.01 - lo);
			V            c{ kWater.x - mid.x, 0, kWater.z - mid.z };
			c.y = LerpD(from, to, m_quenchDepth);
			r.p = c;  // (lo and hi are from its own origin: the head's middle is set over the water's)
			return r;
		}
		const V Y = TroughAxis(), X{ 0, -1, 0 }, Zv = X.Cross(Y);
		Pose    r;
		r.q = Basis(X, Y, Zv);
		const V mid = r.q.Rotate({ m_cx0, (YAt(0) + YAt(1)) / 2, m_zc });
		double  hw = 0;
		for (int i = 0; i < kNS; ++i) {
			hw = std::max({ hw, m_hwR[i], m_hwL[i] });
		}
		V c = kWater;
		c.y = std::max(kWater.y + 0.26 - m_quenchDepth * (0.26 + hw + 0.035), kTroughFloor + hw);
		r.p = c - mid;
		return r;
	}
	Pose Forge::PoseShow() const  // held up to the firelight, hilt and all: lying across, the hilt to the right
	{
		const double th = std::tan(kFov * kPi / 360.0);
		const double top = m_cardTop > 0 ? m_cardTop : m_sh * 0.45;
		// a head stands up off its haft: far enough off that it fits in the space over the result card, as well as along
		const double up = m_head ? HeadUp() : 0, space = std::max(120.0, top - 64) / std::max(1.0, m_sh);
		const double d = std::max({ 0.8, ((m_head ? m_yMax : m_y1) - m_yMin) * 1.5, up / (0.8 * 2 * th * space) });
		const V      f = (m_camLookShaken - m_camPos).Normalized(), r = f.Cross(kUp).Normalized(), u = r.Cross(f);
		// just above the result card: aim through a point 58% of the way down from the top bar to the card's top edge
		const double yPx = LerpD(64, top, 0.58), ny = 1 - 2 * yPx / m_sh;
		const V      ray = (f + u * (ny * th)).Normalized();
		const V      c = m_camPos + ray * (d / std::max(0.2, ray.Dot(f)));
		Pose         p;
		// turned slowly to the light, back and forth, and as it's turned by hand (round its middle, any way, all the way)
		const Q spin = AxisAngle(r, std::sin(m_t * 0.4) * 0.22);
		p.q = m_showQ * spin * (m_head ? QHead(m_strips[0], u, -r, f) : Basis(u, -r, -f));  // a head: its bit up
		// a head's middle: halfway along the haft, and halfway between its bit and its back
		const V mid = m_head ? p.q.Rotate(V{ m_hx, (m_yMin + m_yMax) / 2, m_hz } + m_strips[0].R * ((HReach(m_strips[0], 1) - (up - HReach(m_strips[0], 1))) / 2))
		                     : p.q.Rotate({ m_cx0, (m_yMin + m_y1) / 2, m_zc });
		p.p = c - mid;
		return p;
	}
	void Forge::LiftOffAnvil(Pose& a_t) const
	{
		// slabs of the anvil: its top, how far across from the face's middle, how far along it (the face, its waist, the stump)
		static constexpr double kSlabs[3][4] = { { 0.8465, 0.186, -0.32, 0.5 }, { 0.8, 0.17, -0.26, 0.39 }, { 0.52, 0.38, -0.37, 0.39 } };
		const V  ax = AnvilAxis(), side = ax.Cross(kUp).Normalized();
		double   need = 0;
		for (std::size_t pi = 0; pi < m_now.size(); ++pi) {
			const auto& a = m_now[pi];
			for (const auto i : drawnIdx(pi)) {
				const V      w = a_t.p + a_t.q.Rotate(V{ a[i * 3], a[i * 3 + 1], a[i * 3 + 2] } * a_t.s);
				const double dx = w.x - kAnvilFace.x, dz = w.z - kAnvilFace.z, al = dx * ax.x + dz * ax.z, ac = std::abs(dx * side.x + dz * side.z);
				for (const auto& sl : kSlabs) {
					if (w.y < sl[0] && ac < sl[1] && al > sl[2] && al < sl[3]) {
						need = std::max(need, sl[0] - w.y);
					}
				}
			}
		}
		a_t.p.y += need;
	}
	void Forge::PlaceWork(double dt, bool snap)
	{
		Pose t = m_phase == Phase::Heat ? PoseHeat() : m_phase == Phase::Forge ? PoseAnvil() : m_phase == Phase::Quench ? PoseQuench() : m_phase == Phase::Result ? PoseShow() : PoseHeat();
		if (m_phase == Phase::Forge) {
			LiftOffAnvil(t);
			if (!snap) {
				// after a blow it stays where it was struck a moment; if it has to turn to the next mark, it's lifted off the anvil,
				// turned, and set down
				if (m_t < m_anvilHold && m_haveLastAnvil) {
					t = m_lastAnvil;
				} else {
					m_lastAnvil = t, m_haveLastAnvil = true;
				}
				const double c = std::min(1.0, std::abs(m_pose.q.w * t.q.w + m_pose.q.x * t.q.x + m_pose.q.y * t.q.y + m_pose.q.z * t.q.z)), ang = 2 * std::acos(c);
				if (ang > 0.05) {
					t.p.y += std::min(0.16, 0.06 + ang * 0.16);
				}
			}
		}
		const double k = snap ? 1 : 1 - std::exp(-dt * 6);
		m_pose.p = Lerp(m_pose.p, t.p, k);
		m_pose.q = Slerp(m_pose.q, t.q, k);
		m_pose.s = LerpD(m_pose.s, t.s, k);
	}
	Pose Forge::tongsPose() const  // gripping the tang, the handles running back to the smith
	{
		const V g = m_pose.Apply(GripLocal(0.02));
		const V along = m_pose.q.Rotate({ 0, -1, 0 });
		Pose    r;
		r.q = FromUnit({ 0, 0, 1 }, -along);
		r.s = m_pose.s;
		r.p = g + along * ((kTongJaw - TongReach()) * r.s);  // their jaws on a short stretch of the work: a blade's base, a head's eye
		return r;
	}
	Pose Forge::hammerPose() const
	{
		const V Ax = AnvilAxis();
		const V H = (Ax.Cross(kUp) * 0.62 + Ax * 0.62 + kUp * 0.12).Normalized();  // the handle, back to the smith's right hand
		const V k = (-H).Cross(kUp).Normalized();
		const Q rot = AxisAngle(k, m_hamLift * 1.8);  // raised: the head tips back
		const V X{ 0, -1, 0 }, Y = -H, Zv = X.Cross(Y);
		Pose    r;
		r.q = rot * Basis(X, Y, Zv);
		r.p = m_hamPos + V{ 0, 0.059 + m_hamLift, 0 } + H * (m_hamLift * 0.3);
		return r;
	}

	// ------------------------------------------------------------------ the camera
	void Forge::CamFor(Phase ph, V& pos, V& look)
	{
		switch (ph) {
		case Phase::Heat:
			pos = { 0.74, 1.66, 0.02 }, look = { -0.07, 0.6, -1.8 };
			return;
		case Phase::Forge:
			{
				const V      Ax = AnvilAxis(), side = Ax.Cross(kUp);
				look = kAnvilFace + V{ 0, 0.02, 0 };
				if (m_head && m_haveAnvilAt) {  // a head lies across the face: look where it's worked
					look += side.Normalized() * m_anvilAt;
				}
				pos = look + side * 0.78 + Ax * -0.1 + V{ 0, 0.78, 0 };
				return;
			}
		case Phase::Quench:
			{
				const V n{ 0.5, 0, 0.866 };
				pos = kWater + n * 0.78 + V{ 0, 1.05, 0 }, look = kWater + V{ 0, 0.05, 0 } + n * -0.05;
				return;
			}
		case Phase::Result:
			pos = { 0.25, 1.45, 0.55 }, look = { -0.1, 1.62, -1.2 };  // level, so the sky shows over the wall
			return;
		default:
			pos = { 1.75, 1.7, 1.85 }, look = { -0.05, 0.75, -1.25 };
			return;
		}
	}
	void Forge::MoveCam(double dt, bool snap)
	{
		V cp, cl;
		CamFor(m_phase, cp, cl);
		const double k = snap ? 1 : 1 - std::exp(-dt * 3.2);
		m_camPos = Lerp(m_camPos, cp, k);
		m_camLook = Lerp(m_camLook, cl, k);
		V            dir = m_camLook - m_camPos;
		const double d = dir.Length();
		dir = dir.Normalized();
		const V right = dir.Cross(kUp).Normalized();
		dir = AxisAngle(kUp, -m_lookYaw).Rotate(dir);
		dir = AxisAngle(right, -m_lookPitch).Rotate(dir);
		V look = m_camPos + dir * d;
		if (m_shake > 0) {
			look += V{ Rnd(-1, 1), Rnd(-1, 1), Rnd(-1, 1) } * (m_shake * 0.006);
			m_shake = std::max(0.0, m_shake - dt * 6);
		}
		m_camLookShaken = look;
	}
	void Forge::Turn(double a_dx, double a_dy)
	{
		// as a ball under the hand: about the axis across the drag, by how far it went
		const V      f = (m_camLookShaken - m_camPos).Normalized(), r = f.Cross(kUp).Normalized(), u = r.Cross(f);
		const V      ax = u * a_dx + r * a_dy;
		const double d = std::sqrt(ax.Dot(ax));
		if (d > 0) {
			Q q = AxisAngle(ax * (1.0 / d), d * 0.008) * m_showQ;
			const double l = std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
			q.w /= l, q.x /= l, q.y /= l, q.z /= l;
			m_showQ = q;
		}
	}
	void Forge::Look(double a_dx, double a_dy)
	{
		m_lookYaw = Clamp(m_lookYaw + a_dx * 0.003, -0.45, 0.45);
		m_lookPitch = Clamp(m_lookPitch + a_dy * 0.003, -0.3, 0.3);
	}
	Ray Forge::PointerRay() const
	{
		const double th = std::tan(kFov * kPi / 360.0), aspect = m_sw / std::max(1.0, m_sh);
		const double nx = m_mx / m_sw * 2 - 1, ny = 1 - m_my / m_sh * 2;
		const V      f = (m_camLookShaken - m_camPos).Normalized(), r = f.Cross(kUp).Normalized(), u = r.Cross(f);
		return { m_camPos, (f + r * (nx * th * aspect) + u * (ny * th)).Normalized() };
	}
	bool Forge::Project(const V& a_w, double& a_x, double& a_y) const
	{
		const double th = std::tan(kFov * kPi / 360.0), aspect = m_sw / std::max(1.0, m_sh);
		const V      f = (m_camLookShaken - m_camPos).Normalized(), r = f.Cross(kUp).Normalized(), u = r.Cross(f), d = a_w - m_camPos;
		const double z = d.Dot(f);
		if (z < 1e-4) {
			return false;
		}
		a_x = (d.Dot(r) / z / (th * aspect) + 1) / 2 * m_sw;
		a_y = (1 - d.Dot(u) / z / th) / 2 * m_sh;
		return true;
	}

	// ------------------------------------------------------------------ the play
	void Forge::Flash(const std::string& a_text, const std::string& a_colour, double a_t)
	{
		m_msg = a_text, m_msgC = a_colour, m_msgT = a_t;
		Event e;
		e.type = Event::Type::Flash, e.text = a_text, e.colour = a_colour, e.t = a_t;
		m_events.push_back(std::move(e));
	}
	void Forge::Toast(const std::string& a_text)
	{
		Event e;
		e.type = Event::Type::Toast, e.text = a_text;
		m_events.push_back(std::move(e));
	}
	void Forge::Sound(const char* a_name, double a_vol, double a_rate)
	{
		Event e;
		e.type = Event::Type::Sound, e.text = a_name, e.vol = a_vol, e.rate = a_rate;
		m_events.push_back(std::move(e));
	}
	void Forge::Burst(const V& pos, int n, double speed, std::array<double, 3> col, double up, double life, double floor)
	{
		Event e;
		e.type = Event::Type::Burst, e.pos = pos, e.n = n, e.speed = speed, e.col = col, e.up = up, e.life = life, e.floor = floor;
		m_events.push_back(std::move(e));
	}
	void Forge::Puff(const V& pos, int n, double spread)
	{
		Event e;
		e.type = Event::Type::Puff, e.pos = pos, e.n = n, e.spread = spread;
		m_events.push_back(std::move(e));
	}
	std::vector<Event> Forge::TakeEvents()
	{
		std::vector<Event> out;
		out.swap(m_events);
		return out;
	}

	double Forge::shapeProgress() const
	{
		double s = 0;
		for (int k = 0; k < 3; ++k) {
			const auto& a = PassArrC(k);
			double      t = 0;
			for (double v : a) {
				t += std::min(1.0, v / kDone);
			}
			s += a.empty() ? 1 : t / a.size();
		}
		return s / 3;
	}
	double Forge::steelScore() const
	{
		double burn = 0;
		for (double b : m_burn) {
			burn += std::min(1.0, b);
		}
		burn /= std::max(1, m_S);
		return Clamp(1 - burn * 1.4 - m_cold * 0.05, 0, 1);
	}
	double Forge::blowScore() const { return m_blows ? m_blowScore / m_blows : 0; }

	void Forge::SetPhase(Phase ph)
	{
		const Phase prev = m_phase;
		m_phase = ph;
		m_held = false, m_pumping = false, m_lookYaw = m_lookPitch = 0;
		m_showQ = Q{};
		if (ph == Phase::Heat) {
			m_heats++;
			Sound(m_heats % 2 ? "take1" : "take2", 0.7);
			m_leaving = false;
			m_slide = SlideOut();
			std::fill(m_heat.begin(), m_heat.end(), 0.05);  // every heat starts from the bottom: the bar has to be brought up again
			m_fire = 0;
		}
		if (ph == Phase::Forge || (ph == Phase::Quench && prev == Phase::Heat)) {
			Sound("take2", 0.6, 0.95);
		}
		if (ph == Phase::Forge) {
			m_between = false, m_returnAt = 0, m_active = -1;
			m_flipped = m_pass < 3 && kBladePasses[m_pass].side == -1;
		}
		if (ph == Phase::Quench) {
			m_quenchDepth = 0, m_plungedAt = -1, m_quenchOut = -1;
		}
		m_ready = 1;
	}

	void Forge::Start()
	{
		m_heats = 0;
		SetPhase(Phase::Heat);
		Sound("ok", 0.5);
		Flash("Work the bellows", "", 1.2);
	}

	void Forge::Press()
	{
		if (m_phase == Phase::Forge) {
			Strike();
		} else if (m_phase == Phase::Heat || m_phase == Phase::Quench) {
			m_held = true;
		}
	}
	void Forge::MoveOn()
	{
		if (m_phase == Phase::Heat) {
			TakeOut();
		} else if (m_phase == Phase::Forge) {
			SetPhase(Phase::Heat);
			if (m_forQuench) {
				Flash("Bring it to a cherry red for the quench", "ok", 2);
			}
		}
	}
	void Forge::TakeOut()  // slid out along its own line, over the rim, then away to the anvil or the trough
	{
		if (m_leaving) {
			return;
		}
		m_leaving = true, m_held = false;
		Sound("take1", 0.5, 1.05);
	}

	void Forge::StepHeat(double dt)
	{
		if (m_leaving) {
			m_held = false;
		}
		m_pumping = m_held;
		m_fire = m_pumping ? std::min(1.0, m_fire + dt * 1.5) : std::max(0.0, m_fire - dt * 0.4);
		// in and out of the coals: slid in to start, pushed deeper while held, drawn back a little when let go, slid out to leave
		const double out = SlideOut(), want = m_leaving ? out : m_held ? kSlideDeep : kSlideRest;
		m_slide += (want - m_slide) * (1 - std::exp(-dt * (m_leaving ? 4.5 : m_held ? 1.6 : m_slide < kSlideRest - 0.02 ? 3.2 : 2.6)));
		if (m_leaving && m_slide < out * 0.88) {
			m_leaving = false;
			if (m_forQuench) {
				SetPhase(Phase::Quench);
				Flash("Hold to plunge it", "", 1.2);
			} else {
				SetPhase(Phase::Forge);
			}
			return;
		}
		const double inFire = Clamp((m_slide - out * 0.45) / (kSlideRest - out * 0.45), 0, 1), deep = Clamp((m_slide - kSlideRest) / (kSlideDeep - kSlideRest), 0, 1);
		// one slow stroke at a time: the game's bellows sound is one long puff, so it starts once a stroke, timed so the
		// puff peaks as the handle comes down, and never over the last one
		if (m_pumping && !m_wasPumping) {
			m_pumpT = 0;
		}
		if (m_pumping) {
			const double w = kPi * 2 * kPumpF, c0 = std::cos(m_pumpT * w), s0 = std::sin(m_pumpT * w);
			m_pumpT += dt;
			const double c1 = std::cos(m_pumpT * w), s1 = std::sin(m_pumpT * w);
			if (c0 > 0 && c1 <= 0 && m_t - m_bellowsAt > 1.8) {
				m_bellowsAt = m_t;
				Sound("bellows", 0.34, Rnd(0.97, 1.03));
			}
			if (s0 > 0 && s1 <= 0) {
				Burst({ Rnd(-0.35, 0.2), 0.9, Rnd(-2.6, -1.8) }, 6, 0.9, { 3, 1.2, 0.3 }, 2.5, 1.4);
			}
		}
		m_wasPumping = m_pumping;
		// how hot it gets, and how fast, follows how deep it sits: deep in the coals the whole bar takes the heat, drawn
		// back the tip has it and the rest falls off
		const double tFire = 0.42 + 0.1 * deep + 0.5 * m_fire;
		for (int i = 0; i < m_S; ++i) {
			const double u = m_head ? (m_mk[i].j + 0.5) / m_strips[m_mk[i].k].S : (i + 0.5) / m_S, target = inFire > 0 ? tFire * (0.78 + 0.08 * deep + (0.22 - 0.08 * deep) * u) : 0.04;
			const double rate = inFire > 0 ? 0.32 * m_metal.heat * (0.6 + 0.6 * deep) * inFire : 0.012 * m_metal.cool;
			m_heat[i] += (target - m_heat[i]) * (1 - std::exp(-dt * rate));
			if (m_heat[i] > 0.88) {
				m_burn[i] += (m_heat[i] - 0.88) * dt * 2.2;
				if (Rnd() < dt * 30 * (m_heat[i] - 0.86)) {
					const V p = m_head ? HeadMark(i, 1, 0) : V{ CxAt(MarkUB(i)), YAt(MarkUB(i)), m_zc };
					Burst(m_pose.Apply(p), 2, 1.4, { 3.2, 2.8, 2.2 }, 1.6, 0.5);
				}
			}
		}
	}

	void Forge::StepForge(double dt)
	{
		for (int i = 0; i < m_S; ++i) {  // a heat lasts a pass worked steadily; bigger work holds it longer
			m_heat[i] -= (m_heat[i] - 0.04) * (1 - std::exp(-dt * m_metal.cool * 0.3 / (1.6 * m_S + 6) / (m_pass == 0 ? kDrawBlows : 1)));
		}
		m_ready = std::min(1.0, m_ready + dt / 0.42);
	}

	bool Forge::RayWork(const Ray& a_ray, V& a_hit) const
	{
		double best = 1e18;
		for (std::size_t pi = 0; pi < m_now.size(); ++pi) {
			const auto& a = m_now[pi];
			const auto& ix = drawnIdx(pi);
			for (std::size_t t = 0; t + 2 < ix.size(); t += 3) {
				const V A{ a[ix[t] * 3], a[ix[t] * 3 + 1], a[ix[t] * 3 + 2] }, B{ a[ix[t + 1] * 3], a[ix[t + 1] * 3 + 1], a[ix[t + 1] * 3 + 2] },
					C{ a[ix[t + 2] * 3], a[ix[t + 2] * 3 + 1], a[ix[t + 2] * 3 + 2] };
				const double h = RayTri(a_ray.o, a_ray.d, A, B, C);
				if (h >= 0 && h < best) {
					best = h;
				}
			}
		}
		if (best > 1e17) {
			return false;
		}
		a_hit = a_ray.o + a_ray.d * best;
		return true;
	}

	bool Forge::AimLocal(V& a_local, V& a_world, bool& a_onWork)  // the point under the pointer, on the work's upper face (local) or on the anvil (world)
	{
		const Ray    w = PointerRay();
		const Ray    l{ m_pose.q.InverseRotate(w.o - m_pose.p) * (1.0 / m_pose.s), m_pose.q.InverseRotate(w.d).Normalized() };
		const V&     o = l.o;
		const V&     d = l.d;
		auto anvil = [&]() {
			if (std::abs(w.d.y) < 1e-9) {
				return false;
			}
			const double t = (kAnvilFace.y - w.o.y) / w.d.y;
			if (t < 0) {
				return false;
			}
			a_world = w.o + w.d * t;
			a_onWork = false;
			return true;
		};
		V hit;
		if (m_head) {  // a head: the steel you can see, else the anvil
			if (RayWork(l, hit)) {
				a_local = hit, a_world = m_pose.Apply(hit), a_onWork = true;
				return true;
			}
			return anvil();
		}
		const int top = m_flipped ? -1 : 1;
		double    zt = m_zc + top * m_Tb;
		bool      have = false;
		for (int it = 0; it < 3 && std::abs(d.z) > 1e-5; ++it) {
			const double t = (zt - o.z) / d.z;
			if (t < 0) {
				have = false;
				break;
			}
			hit = o + d * t;
			have = true;
			zt = m_zc + top * HtAt(UFromY(hit.y));
		}
		if (have && hit.y > YAt(0) - 0.012 && hit.y < YAt(1) + 0.006) {
			const double u = UFromY(hit.y);
			const int    s = hit.x >= CxAt(u) ? 1 : -1;
			if (std::abs(hit.x - CxAt(u)) <= HwAt(u, s) + 0.008) {
				a_local = hit, a_world = m_pose.Apply(hit), a_onWork = true;
				return true;
			}
		}
		// whatever the sums say, a blow that lands on the steel you can see is a blow on the steel
		if (RayWork(l, hit)) {
			a_world = m_pose.Apply(hit);
			hit.z = m_zc + top * HtAt(UFromY(hit.y));
			a_local = hit, a_onWork = true;
			return true;
		}
		return anvil();
	}

	// a blow is judged where you clicked against the ring you see: on the ring it lands on the mark, whatever lies in front of it
	bool Forge::MarkOnScreen(int k, double& x, double& y, double& r, V& world)
	{
		const V loc = MarkLocal(k, m_pass);
		world = m_pose.Apply(loc);
		double ex, ey;
		if (!Project(world, x, y) || !Project(m_pose.Apply(loc + (m_head ? m_strips[m_mk[k].k].R * 0.0125 : V{ 0.0125, 0, 0 })), ex, ey)) {
			return false;
		}
		r = std::max(7.0, std::hypot(ex - x, ey - y));
		return true;
	}

	void Forge::Strike()
	{
		if (m_ready < 0.25 || m_pass >= 3) {
			return;
		}
		V    local, world;
		bool onWork = false;
		if (!AimLocal(local, world, onWork)) {
			return;
		}
		const int k0 = m_between ? -1 : CurMark();
		int       q = 3;  // true, good, glance, off
		if (k0 >= 0) {
			double mx, my, mr;
			V      mw;
			if (MarkOnScreen(k0, mx, my, mr, mw)) {
				const double dd = std::hypot(m_mx - mx, m_my - my) / mr;
				q = dd <= 1.05 ? 0 : dd <= 2.1 ? 1 : dd <= 3.6 ? 2 : 3;
				if (q != 3) {
					local = MarkLocal(k0, m_pass), world = mw, onWork = true;
				}
			}
		}
		const double f = m_ready * m_ready;
		m_ready = 0, m_swing = 1, m_strikeAt = world, m_anvilHold = m_t + 0.35;
		m_shake = 0.6 + 0.6 * f;
		char hn[16];
		std::snprintf(hn, sizeof(hn), "hammer%d", 1 + static_cast<int>(Rnd() * 4) % 4);
		if (!onWork) {  // the bare anvil
			Sound(hn, 0.8, 1.25);
			Burst(world, 6, 1.2, { 2, 1.6, 1 }, 1, 0.3, kAnvilFace.y);
			m_blows++, m_offHits++;
			Flash("Missed: you struck the anvil", "bad");
			return;
		}
		static constexpr double kBase[4] = { 0.5, 0.36, 0.18, 0.12 };
		const bool   mace = m_head && m_family == HeadSpec::Family::Mace && !m_pick;  // (a pick's two spikes: as a blade's blows)
		const double base = kBase[q] / (m_pass == 0 ? (mace ? kMaceDrawBlows : kDrawBlows) : 1) * (m_pass > 0 && mace ? 2 : 1), lo = m_metal.lo;  // (a mace's flanges drawn and trued in fewer blows)
		const int    bi = CurMark();
		auto&        arr = PassArr(m_pass);
		double       h, hf;
		if (m_head) {  // the part of the head it lands on, and a little either side along that part
			const int   mi = q == 3 || bi < 0 ? NearestMarkHead(local) : bi;
			const auto& m = m_mk[mi];
			const auto& st = m_strips[m.k];
			h = m_heat[mi], hf = h >= lo ? 1 : h >= 0.45 ? 0.5 : 0;
			const double amt = base * f * hf;
			if (m_pass == 0 || st.edged) {
				for (int s = 0; s < st.S; ++s) {
					const double d = s - m.j;
					arr[st.off + s] += amt * std::exp(-d * d / (2 * 0.4 * 0.4));
					m_heat[st.off + s] -= 0.005 * std::exp(-d * d);
				}
			}
		} else {
			const double u = Cu(UFromY(local.y));
			const int    i = static_cast<int>(Clamp(std::floor(u * m_S), 0, m_S - 1));
			h = Smp(m_heat, u), hf = h >= lo ? 1 : h >= 0.45 ? 0.5 : 0;
			const double amt = base * f * hf, at = q == 3 || bi < 0 ? u : (bi + 0.5) / m_S;
			for (int s = 0; s < m_S; ++s) {
				const double d = (at - (s + 0.5) / m_S) * m_S;
				arr[s] += amt * std::exp(-d * d / (2 * 0.4 * 0.4));
			}
			for (int s = 0; s < m_S; ++s) {
				const double d = s - i;
				m_heat[s] -= 0.005 * std::exp(-d * d);
			}
		}
		m_blows++;
		double score = kScore[q] * (f < 0.7 ? f / 0.7 : 1);
		if (hf == 0) {
			m_cold++, score = 0;
			Flash("Too cold: it cracks", "bad");
		} else if (f < 0.6) {
			Flash("Light blow: wait for the hammer", "ember");
		} else if (hf < 1) {
			Flash("Stiff: it wants more heat", "ember");
		} else {
			Flash(kHitName[q], kHitColour[q], 0.9);
		}
		m_blowScore += score;
		// the blow: the game's hammer, sparks by heat, scale
		Sound(hn, 0.55 + 0.45 * f, LerpD(1.18, 0.9, Clamp(h, 0, 1)) * Rnd(0.97, 1.03));
		const double hot = Clamp((h - 0.4) / 0.5, 0, 1);
		Burst(world, static_cast<int>(JsRound(6 + 40 * hot * f)), 2.2 + 1.5 * f, { 3.2, 1.5 + hot, 0.35 + hot * 0.4 }, 1.3, 0.8, kAnvilFace.y - 0.002);
		m_flashAt = world + V{ 0, 0.08, 0 }, m_flashLight = 3 + 6 * hot * f;
		m_dirty = true;
		// a blow that lands moves the mark on; a miss leaves it where it is
		if (q != 3 && hf > 0) {
			PickMark();
		}
		if (CurMark() < 0) {
			m_pass++;
			m_between = true, m_active = -1, m_returnAt = m_t + 1.2;  // one heat a pass: back to the fire for the next
			if (m_pass < 3) {
				Toast("Pass " + std::to_string(m_pass) + " done");
				Flash("Back to the fire", "ok", 1.2);
			} else {
				Toast("Shaped");
				Flash("Shaped: now the quench", "ok", 1.2);
				m_forQuench = true;
			}
		}
	}

	void Forge::StepQuench(double dt)
	{
		const double target = m_held ? 1 : 0, was = m_quenchDepth;
		m_quenchDepth += (target - m_quenchDepth) * (1 - std::exp(-dt * 7));
		(void)was;
		const bool under = m_quenchDepth > 0.6;
		if (under && m_plungedAt < 0) {
			m_plungedAt = m_t, m_plungeHeat = meanHeat();
			Sound(Rnd() < 0.5 ? "drop1" : "drop2", 0.9);
			Sound("quench", 0.9);
			Puff(kWater, 14, 0.3);
		}
		if (m_plungedAt >= 0 && m_quenchOut < 0 && !m_held && m_quenchDepth < 0.5) {  // drawn out
			m_quenchOut = m_t, m_outHeat = meanHeat();
			Sound("water", 0.6);
			Puff(kWater + V{ 0, 0.15, 0 }, 10, 0.3);
			m_finishAt = m_t + 1.4;
		}
		const double k = under ? 0.48 : 0.012;
		for (int i = 0; i < m_S; ++i) {
			m_heat[i] -= (m_heat[i] - 0.02) * (1 - std::exp(-dt * k));
		}
		const double mh = meanHeat();
		if (under) {
			const double dx = m_mx - m_lastMx, dy = m_my - m_lastMy;
			m_warp += std::abs(dx) * 0.00012 * Clamp(mh * 3, 0.3, 1.5);
			if (std::abs(dx) > 6) {
				Flash("Side to side: it warps", "bad", 0.7);
			}
			m_agit += std::min(std::abs(dy), 30.0) * dt * 0.02;
			m_quenchTime += dt;
			if (Rnd() < dt * 14 * Clamp(mh * 3, 0, 1)) {
				const V ta = TroughAxis();
				Puff(kWater + V{ Rnd(-0.4, 0.4) * ta.x, 0.02, Rnd(-0.4, 0.4) * ta.z }, 1, 0.08);
			}
			m_steam = 0.5 * Clamp(mh * 4, 0, 1);
			m_dirty = true;
		} else {
			m_steam = 0;
		}
		m_lastMx = m_mx, m_lastMy = m_my;
	}

	void Forge::QuenchScores(double& heatK, double& timing, double& straight, double& total) const
	{
		const double ph = m_plungeHeat;
		const bool   inBand = ph >= kQuench[0] && ph <= kQuench[1];
		heatK = inBand ? 1 : ph > kQuench[1] ? Clamp(1 - (ph - kQuench[1]) * 3.5, 0.3, 1) : Clamp(1 - (kQuench[0] - ph) * 4, 0.2, 1);
		const double out = m_outHeat;  // draw it out as the hissing dies: 0.07 to 0.14
		timing = out > 0.14 ? Clamp(1 - (out - 0.14) * 4, 0, 1) : out < 0.07 ? Clamp(1 - (0.07 - out) * 9, 0.4, 1) : 1;
		straight = Clamp(1 - m_warp * 4, 0, 1);
		total = heatK * (0.55 * timing + 0.45 * straight);
	}

	void Forge::Finish()
	{
		if (m_phase == Phase::Result) {
			return;
		}
		double s = 0;
		int    n = 0;
		for (int k = 0; k < 3; ++k) {
			for (double v : PassArr(k)) {
				s += v < kDone ? v / kDone : Clamp(1 - (v - 1.12) * 1.8, 0, 1);
				n++;
			}
		}
		const double shape = s / std::max(1, n);
		const double steel = steelScore(), blows = blowScore(), heats = Clamp(1 - std::max(0, m_heats - m_par) * 0.15, 0, 1);
		double       heatK, timing, straight, total;
		QuenchScores(heatK, timing, straight, total);
		const double ov = 0.24 * shape + 0.2 * steel + 0.2 * blows + 0.1 * heats + 0.26 * total;
		int          qi = 0;
		for (int i = 0; i < 5; ++i) {
			if (ov >= kQCut[i]) {
				qi = i;
			}
		}
		// the reveal: the item itself is the game's own mesh, shown as it is, cleaned, the hilt fitted
		std::fill(m_draw.begin(), m_draw.end(), 1.0), std::fill(m_bevL.begin(), m_bevL.end(), 1.0), std::fill(m_bevR.begin(), m_bevR.end(), 1.0);
		ShowNow();
		m_warp = 0, m_hiltShown = true;
		std::fill(m_heat.begin(), m_heat.end(), 0.0);
		m_polish = 1, m_dirty = true;
		m_card = {};
		if (qi > m_qMax) {  // (no better than one above the smith's own rank, however good the work)
			m_card.earned = qi, qi = m_qMax;
		}
		m_card.qi = qi, m_card.overall = ov, m_card.verdict = (m_head ? kVerdictHead : kVerdict)[qi];
		m_card.rows = { { "Shaped true", shape }, { "Sound steel", steel }, { "True blows", blows }, { "Heats (" + std::to_string(m_heats) + ", par " + std::to_string(m_par) + ")", heats },
			{ "Quenched at cherry, drawn in time", heatK * timing }, { "Straight", straight } };
		SetPhase(Phase::Result);
		Sound("create", 0.8);
		Event e;
		e.type = Event::Type::Done;
		m_events.push_back(e);
	}

	// ------------------------------------------------------------------ every frame
	void Forge::Step(double a_dt)
	{
		const double dt = std::min(0.05, std::max(0.0, a_dt));
		m_t += dt;
		if (m_phase == Phase::Forge && m_returnAt > 0 && m_t >= m_returnAt) {
			m_returnAt = 0;
			SetPhase(Phase::Heat);
			Flash(m_forQuench ? std::string("Bring it to a cherry red for the quench") : "Pass " + std::to_string(m_pass + 1) + ": " + passName(m_pass), "ok", 2.5);
		}
		if (m_finishAt > 0 && m_t >= m_finishAt) {
			m_finishAt = 0;
			Finish();
		}
		if (m_phase == Phase::Heat) {
			StepHeat(dt);
		} else {
			m_fire = std::max(0.0, m_fire - dt * 0.4);
			m_pumping = false;
		}
		if (m_phase == Phase::Forge) {
			StepForge(dt);
		}
		if (m_phase == Phase::Quench) {
			StepQuench(dt);
		}
		StepShown(dt);
		if (m_dirty) {
			Morph();
		}
		m_scaleLook = LerpD(m_scaleLook, m_polish > 0 ? 0 : 1, 1 - std::exp(-dt * 2));
		PlaceWork(dt, false);
		// the hammer: over where you aim, raised as it's ready, down on the blow
		{
			V    local, world;
			bool on = false;
			const V target = m_phase == Phase::Forge && AimLocal(local, world, on) ? world : kAnvilFace;
			if (m_phase != Phase::Forge) {
				m_hamPos = kAnvilFace;
			} else if (m_swing > 0) {
				m_hamPos = m_strikeAt;
				m_swing = std::max(0.0, m_swing - dt * 10);
			} else {
				m_hamPos = Lerp(m_hamPos, target, 1 - std::exp(-dt * 16));
			}
			const double goal = m_swing > 0 ? 0 : 0.03 + 0.14 * SStep(0, 1, m_ready);
			m_hamLift += (goal - m_hamLift) * (1 - std::exp(-dt * (m_swing > 0 ? 80 : 8)));
		}
		// the bellows' handle: down and up while held
		const double pump = m_pumping ? 0.5 - 0.5 * std::cos(m_pumpT * kPi * 2 * kPumpF) : 0;
		m_pumpVis = LerpD(m_pumpVis, pump, 1 - std::exp(-dt * 12));
		m_flashLight *= std::exp(-dt * 14);
		if (m_msgT > 0) {
			m_msgT -= dt;
		}
		MoveCam(dt, false);
	}

	// ------------------------------------------------------------------ the gauge
	Hud Forge::hud() const
	{
		Hud h;
		if (!(m_phase == Phase::Heat || m_phase == Phase::Forge || m_phase == Phase::Quench)) {
			return h;
		}
		auto*        self = const_cast<Forge*>(this);
		const double mh = meanHeat();
		const auto&  m = m_metal;
		const bool   msg = m_msgT > 0;
		const std::string mc = m_msgC.empty() ? "ink" : m_msgC;
		double lo = 1e9, hi = -1e9;
		for (double x : m_heat) {
			lo = std::min(lo, x), hi = std::max(hi, x);
		}
		char b[256];
		if (m_phase == Phase::Heat) {
			h.title = "Heat";
			h.n = mh, h.s0 = lo, h.s1 = hi;
			h.z0 = m_forQuench ? kQuench[0] : m.lo, h.z1 = m_forQuench ? kQuench[1] : m.hi;
			const bool inZone = mh >= h.z0 && mh <= h.z1;
			h.sub = msg ? m_msg : std::string(HeatName(mh)) + (inZone ? (m_forQuench ? ": ready for the quench" : ": working heat") : "");
			h.subColour = msg ? mc : mh > 0.86 ? "bad" : inZone ? "ok" : mh > h.z1 ? "ember" : "dim";
			h.heatName = HeatName(mh), h.heat = mh, h.zoneLabel = m_forQuench ? "Quench" : "Work";
			h.status = msg ? m_msg
			         : inZone ? (m_forQuench ? "Ready for the quench" : "Working heat")
			         : mh > 0.86 ? "It's burning: draw it back"
			         : mh > h.z1 ? "Hotter than it needs"
			                     : "Not hot enough yet";
			if (m_forQuench) {
				h.hint = "Bring it up to a <b>cherry red</b> for the quench, no hotter, then take it to the trough. Deeper heats it faster.";
			} else {
				std::snprintf(b, sizeof(b), "Pass %d of 3: <b>", m_pass + 1);
				std::string pn = passName(m_pass);
				for (auto& c : pn) {
					c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
				}
				h.hint = std::string(b) + pn +
				         "</b>. Hold to work the <b>bellows</b> and push it <b>deeper</b>, let go and it draws back. Bring it to orange or yellow, then take it to the anvil. One heat for the pass.";
			}
		} else if (m_phase == Phase::Forge) {
			h.title = "Forge";
			const int    k = self->CurMark();
			const double u = k >= 0 ? (k + 0.5) / m_S : 0.5;
			h.n = m_head ? (k >= 0 ? m_heat[k] : mh) : Smp(m_heat, u);
			h.z0 = m.lo, h.z1 = m.hi, h.s0 = lo, h.s1 = hi;
			h.sub = msg ? m_msg : (m_pass < 3 ? std::string(passName(m_pass)) : std::string("Shaped"));
			h.subColour = msg ? mc : h.n < 0.45 ? "bad" : h.n < m.lo ? "ember" : "dim";
			h.pips = 3, h.pipsOn = m_pass, h.pipsHalf = m_pass;
			h.heatName = HeatName(h.n), h.heat = h.n, h.zoneLabel = "Work";
			h.status = h.sub;
			h.hint = m_between ? (m_pass >= 3 ? "Done." : "Back to the fire for the next heat.") : h.n < 0.45 ? "<b>It's gone cold.</b> Back to the fire before it cracks."
			       : h.n < m.lo                                                                       ? "It's cooling: <b>a few more blows</b>, then back to the fire."
			                                                                                          : "Strike the <b>glowing mark</b> when the hammer is up. Work it while it's hot.";
		} else {
			h.title = "Quench";
			h.quench = true;
			h.n = Clamp(mh / 0.6, 0, 1), h.z0 = 0.07 / 0.6, h.z1 = 0.14 / 0.6;
			const bool under = m_quenchDepth > 0.6;
			h.sub = msg ? m_msg
			      : m_plungedAt < 0 ? std::string(HeatName(mh)) + (mh >= kQuench[0] && mh <= kQuench[1] ? "" : mh > kQuench[1] ? ": too hot to quench" : ": it's cooled too far")
			      : under           ? (mh > 0.14 ? "Hissing" : mh > 0.07 ? "The hissing dies: draw it out" : "Left too long: glass-hard")
			                        : "Drawn out";
			h.subColour = msg ? mc : under && mh <= 0.14 && mh >= 0.07 ? "ok" : under && mh < 0.07 ? "bad" : "dim";
			h.heatName = HeatName(mh), h.heat = mh, h.zoneLabel = "Draw out";
			h.status = msg ? m_msg
			         : m_plungedAt < 0 ? (mh >= kQuench[0] && mh <= kQuench[1] ? "Ready for the quench" : mh > kQuench[1] ? "Too hot to quench" : "It's cooled too far")
			                           : h.sub;
			h.hint = m_plungedAt < 0 ? (m_head && m_family != HeadSpec::Family::Axe ? "Hold to plunge it <b>head first</b>. Keep it moving up and down, never side to side."
			                                                                         : "Hold to plunge it <b>edge first</b>. Keep it moving up and down, never side to side.")
			                         : "Keep it moving <b>up and down</b>. Draw it out <b>as the hissing dies</b>.";
		}
		h.shape = shapeProgress(), h.steel = steelScore(), h.blows = blowScore();
		return h;
	}
}
