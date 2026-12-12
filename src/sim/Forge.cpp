// Hearthforge - forge by hand at Skyrim's forge.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
#include "Forge.h"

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

		struct PassDef
		{
			const char* key;
			const char* name;
			int         side;
		};
		const PassDef kBladePasses[3] = { { "draw", "Draw it out", 0 }, { "bev", "Bevel the edge", 1 }, { "bev", "Turn it over: bevel the other edge", -1 } };
		const PassDef kArmorPasses[3] = { { "flat", "Draw out the ingot", 0 }, { "raise", "Raise it", 0 }, { "plan", "Planish it smooth", 0 } };

		constexpr double kScore[4] = { 1, 0.8, 0.45, 0.1 };
		const char*      kHitName[4] = { "True", "Good", "Glancing", "Off the mark" };
		const char*      kHitColour[4] = { "legend", "ok", "ember", "bad" };
		const char* kVerdict[5] = { "Cold-shut and lumpy. It will hold together, mostly.", "An honest blade, as any smith would make it.",
			"True along its length, and it rings when you tap it.", "Clean bevels, a tight grain: a smith would pay for this.",
			"Flawless work. The kind of blade that gets a name." };
		const char* kVerdictA[5] = { "Dented and gapping. It will turn a blow, mostly.", "Honest plate, as any smith would make it.",
			"Smooth and true, every curve where it should be.", "Clean lines and an even skin: a smith would pay for this.",
			"Flawless plate. The kind of armor that gets a name." };

		// a symmetric 3x3's eigenvectors, smallest eigenvalue first (Jacobi, as the preview's)
		std::array<V, 3> Eig3(const double (&a0)[9])
		{
			double a[9], v[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
			std::copy(a0, a0 + 9, a);
			const int pq[3][2] = { { 0, 1 }, { 0, 2 }, { 1, 2 } };
			for (int sweep = 0; sweep < 30; ++sweep) {
				for (const auto& e : pq) {
					const int    p = e[0], q = e[1];
					const double apq = a[p * 3 + q];
					if (std::abs(apq) < 1e-14) {
						continue;
					}
					const double th = 0.5 * std::atan2(2 * apq, a[q * 3 + q] - a[p * 3 + p]), c = std::cos(th), s = std::sin(th);
					for (int k = 0; k < 3; ++k) {
						const double kp = a[k * 3 + p], kq = a[k * 3 + q];
						a[k * 3 + p] = c * kp - s * kq;
						a[k * 3 + q] = s * kp + c * kq;
					}
					for (int k = 0; k < 3; ++k) {
						const double pk = a[p * 3 + k], qk = a[q * 3 + k];
						a[p * 3 + k] = c * pk - s * qk;
						a[q * 3 + k] = s * pk + c * qk;
					}
					for (int k = 0; k < 3; ++k) {
						const double kp = v[k * 3 + p], kq = v[k * 3 + q];
						v[k * 3 + p] = c * kp - s * kq;
						v[k * 3 + q] = s * kp + c * kq;
					}
				}
			}
			std::array<std::pair<double, V>, 3> e;
			for (int i = 0; i < 3; ++i) {
				e[i] = { a[i * 3 + i], V{ v[i], v[3 + i], v[6 + i] }.Normalized() };
			}
			std::sort(e.begin(), e.end(), [](const auto& x, const auto& y) { return x.first < y.first; });
			return { e[0].second, e[1].second, e[2].second };
		}
		struct Pca
		{
			V                mean;
			std::array<V, 3> axes;  // smallest first
		};
		Pca PcaOf(const std::vector<V>& pts)
		{
			Pca r;
			for (const auto& p : pts) {
				r.mean += p;
			}
			r.mean = r.mean * (1.0 / std::max<std::size_t>(1, pts.size()));
			double c[9]{};
			for (const auto& p : pts) {
				const double d[3] = { p.x - r.mean.x, p.y - r.mean.y, p.z - r.mean.z };
				for (int i = 0; i < 3; ++i) {
					for (int j = 0; j < 3; ++j) {
						c[i * 3 + j] += d[i] * d[j];
					}
				}
			}
			r.axes = Eig3(c);
			return r;
		}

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
			{ "ArmorMaterialIron", { "iron", 0.56, 0.82, 1.10, 1.05 } },
			{ "ArmorMaterialIronBanded", { "iron", 0.56, 0.82, 1.10, 1.05 } },
			{ "ArmorMaterialSteel", { "steel", 0.60, 0.82, 1.00, 1.00 } },
			{ "ArmorMaterialSteelPlate", { "steel", 0.62, 0.84, 0.95, 0.95 } },
			{ "ArmorMaterialImperialHeavy", { "steel", 0.60, 0.82, 1.00, 1.00 } },
			{ "ArmorMaterialDwarven", { "dwarven metal", 0.62, 0.80, 0.95, 1.00 } },
			{ "ArmorMaterialElven", { "moonstone", 0.64, 0.80, 1.05, 1.15 } },
			{ "ArmorMaterialElvenGilded", { "moonstone", 0.64, 0.80, 1.05, 1.15 } },
			{ "ArmorMaterialOrcish", { "orichalcum", 0.62, 0.82, 0.95, 0.95 } },
			{ "ArmorMaterialGlass", { "malachite", 0.66, 0.80, 1.05, 1.20 } },
			{ "ArmorMaterialEbony", { "ebony", 0.70, 0.86, 0.80, 0.80 } },
			{ "ArmorMaterialDaedric", { "daedric ebony", 0.72, 0.88, 0.75, 0.75 } },
			{ "DLC1ArmorMaterialDragonplate", { "dragonbone", 0.72, 0.88, 0.75, 0.75 } },
			{ "DLC2ArmorMaterialNordicHeavy", { "steel and ebony", 0.64, 0.84, 0.90, 0.90 } },
			{ "DLC2ArmorMaterialStalhrimHeavy", { "stalhrim", 0.66, 0.80, 1.05, 1.25 } },
		};
		return k;
	}

	const char* HeatName(double h)
	{
		return h < 0.3 ? "Black" : h < 0.44 ? "Dull red" : h < 0.58 ? "Cherry red" : h < 0.72 ? "Orange" : h < 0.86 ? "Yellow" : "White: it's burning";
	}

	// ------------------------------------------------------------------ building the work
	Forge::Forge() { m_pose.q = Q{}; }

	bool Forge::BuildBlade(std::vector<Part> a_parts, double a_y0, double a_y1, double a_zc, const Metal& a_metal)
	{
		m_armor = false;
		m_metal = a_metal;
		m_parts = std::move(a_parts);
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
			for (std::size_t v = 0; v < n; ++v) {
				const double x = p.pos[v * 3], y = p.pos[v * 3 + 1], z = p.pos[v * 3 + 2];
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
			m_bp.push_back(std::move(bp));
		}
		// 3. the work's length decides its marks: about one per hand's breadth of finished blade
		m_S = static_cast<int>(Clamp(JsRound(L / 0.125), 4, 10));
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
		m_pass = 0, m_flipped = false, m_active = -1, m_haveAnchorY = false, m_haveAnchorA = false, m_between = false, m_returnAt = 0, m_finishAt = 0;
		m_heats = 0, m_fire = 0, m_blows = 0, m_blowScore = 0, m_cold = 0, m_offHits = 0, m_forQuench = false, m_leaving = false, m_slide = kSlideRest;
		Morph();
		PlaceWork(0, true);
		CamFor(Phase::Ask, m_camPos, m_camLook);
		m_camLookShaken = m_camLook;
		return !m_bp.empty();
	}

	bool Forge::BuildArmor(std::vector<Part> a_parts, int a_slot, const Metal& a_metal)
	{
		m_armor = true;
		m_metal = a_metal;
		m_slot = a_slot;
		m_parts = std::move(a_parts);
		if (m_parts.empty()) {
			return false;
		}
		std::vector<V> all;
		for (const auto& p : m_parts) {
			for (std::size_t v = 0; v < p.Count(); ++v) {
				all.push_back({ p.pos[v * 3], p.pos[v * 3 + 1], p.pos[v * 3 + 2] });
			}
		}
		if (all.size() < 8) {
			return false;
		}
		// 1. the mesh's open edges (welded through its UV seams), and the loops they make: rims, openings
		std::unordered_map<std::uint64_t, int>                weld;
		std::vector<std::pair<int, int>>                      first;
		std::unordered_map<std::uint64_t, int>                edges;
		auto wid = [&](int pi, std::uint32_t v) {
			const auto& p = m_parts[pi].pos;
			const auto  q = [](float f) { return static_cast<std::uint64_t>(static_cast<std::int64_t>(JsRound(f * 1000.0)) + (1 << 20)) & 0x1FFFFF; };
			const std::uint64_t k = q(p[v * 3]) | (q(p[v * 3 + 1]) << 21) | (q(p[v * 3 + 2]) << 42);
			auto it = weld.find(k);
			if (it != weld.end()) {
				return it->second;
			}
			const int id = static_cast<int>(first.size());
			weld.emplace(k, id);
			first.push_back({ pi, static_cast<int>(v) });
			return id;
		};
		for (int pi = 0; pi < static_cast<int>(m_parts.size()); ++pi) {
			const auto& idx = m_parts[pi].idx;
			for (std::size_t t = 0; t + 2 < idx.size(); t += 3) {
				for (int e = 0; e < 3; ++e) {
					const int a = wid(pi, idx[t + e]), b = wid(pi, idx[t + (e + 1) % 3]);
					if (a == b) {
						continue;
					}
					const std::uint64_t k = a < b ? static_cast<std::uint64_t>(a) * 1000000ull + b : static_cast<std::uint64_t>(b) * 1000000ull + a;
					edges[k]++;
				}
			}
		}
		std::unordered_map<int, int> par;
		auto find = [&](int x) {
			while (par[x] != x) {
				par[x] = par[par[x]];
				x = par[x];
			}
			return x;
		};
		std::vector<int> bverts;
		for (const auto& [k, n] : edges) {
			if (n != 1) {
				continue;
			}
			const int a = static_cast<int>(k / 1000000ull), b = static_cast<int>(k % 1000000ull);
			for (int x : { a, b }) {
				if (!par.count(x)) {
					par[x] = x;
					bverts.push_back(x);
				}
			}
			par[find(a)] = find(b);
		}
		std::unordered_map<int, std::vector<V>> loops;
		for (int id : bverts) {
			const auto [pi, v] = first[id];
			const auto& p = m_parts[pi].pos;
			loops[find(id)].push_back({ p[v * 3], p[v * 3 + 1], p[v * 3 + 2] });
		}
		std::vector<std::vector<V>> loopList;
		for (auto& [r, l] : loops) {
			loopList.push_back(std::move(l));
		}
		std::sort(loopList.begin(), loopList.end(), [](const auto& a, const auto& b) { return a.size() > b.size(); });
		m_loops = static_cast<int>(loopList.size());
		const std::vector<V> big = loopList.empty() ? std::vector<V>{} : loopList[0];
		// 2. the work's own axes: z the thin way (up on the anvil), y its length, x across
		const Pca pc = PcaOf(all);
		const V   mean = pc.mean;
		V         Z, Yv;
		bool      haveY = false;
		if (a_slot == 30 && big.size() > 12) {  // a helmet: away from its rim
			const Pca rim = PcaOf(big);
			Z = rim.axes[0];
			if ((mean - rim.mean).Dot(Z) < 0) {
				Z = -Z;
			}
		} else if (a_slot == 30) {
			Z = { 0, 1, 0 };  // a closed helmet: crown up, as a ground object rests
		} else {  // the side it bulges to faces up
			Z = pc.axes[0];
			double lo = 1e9, hi = -1e9;
			for (const auto& p : all) {
				const double d = (p - mean).Dot(Z);
				lo = std::min(lo, d), hi = std::max(hi, d);
			}
			if (hi < -lo) {
				Z = -Z;
			}
		}
		auto inPlane = [&](const V& v) { return v - Z * v.Dot(Z); };
		if (a_slot == 32 && big.size() > 8) {  // body armor: from its widest opening (the waist) towards the neck
			const V wc = PcaOf(big).mean, up = inPlane(mean - wc);
			if (up.Length() > 0.02) {
				Yv = up.Normalized(), haveY = true;
			}
		}
		if (!haveY) {
			Yv = inPlane(pc.axes[2]);
			if (Yv.Length() < 1e-3) {
				Yv = inPlane(pc.axes[1]);
			}
			Yv = Yv.Normalized();
		}
		const V X = Yv.Cross(Z).Normalized();
		m_R = M3::Rows(X, Yv, Z);
		// the middle of its extent in those axes
		double lo3[3] = { 1e9, 1e9, 1e9 }, hi3[3] = { -1e9, -1e9, -1e9 };
		for (const auto& p : all) {
			const V      t = m_R * p;
			const double a[3] = { t.x, t.y, t.z };
			for (int i = 0; i < 3; ++i) {
				lo3[i] = std::min(lo3[i], a[i]), hi3[i] = std::max(hi3[i], a[i]);
			}
		}
		m_C = { (lo3[0] + hi3[0]) / 2, (lo3[1] + hi3[1]) / 2, (lo3[2] + hi3[2]) / 2 };
		const double Lx = hi3[0] - lo3[0], Ly = hi3[1] - lo3[1], xl = lo3[0] - m_C.x, yl = lo3[1] - m_C.y, zr = std::max(0.01, (hi3[2] - lo3[2]) / 2);
		constexpr double T = 0.006;  // half the sheet's thickness
		const int Rx = static_cast<int>(Clamp(JsRound(Lx / 0.14), 2, 3)), Ry = static_cast<int>(Clamp(JsRound(Ly / 0.14), 3, 4)), S = Rx * Ry;  // a mark about a hand's breadth apart
		auto cellIdx = [&](int a, int b) { return static_cast<std::int16_t>(std::clamp(b, 0, Ry - 1) * Rx + std::clamp(a, 0, Rx - 1)); };
		m_reps.assign(S, {});
		m_ap.clear();
		for (int pi = 0; pi < static_cast<int>(m_parts.size()); ++pi) {
			const auto&       pt = m_parts[pi];
			const std::size_t n = pt.Count();
			const bool        hasN = pt.nrm.size() == pt.pos.size();
			ArmorPart         ap;
			ap.orig.resize(n * 3), ap.sheet.resize(n * 3), ap.CI.resize(n * 4), ap.CW.resize(n * 4), ap.dent.resize(n);
			if (hasN) {
				ap.nrm0.resize(n * 3);
			}
			for (std::size_t v = 0; v < n; ++v) {
				const V o = m_R * V{ pt.pos[v * 3], pt.pos[v * 3 + 1], pt.pos[v * 3 + 2] } - m_C;
				ap.orig[v * 3] = static_cast<float>(o.x), ap.orig[v * 3 + 1] = static_cast<float>(o.y), ap.orig[v * 3 + 2] = static_cast<float>(o.z);
				V nr{ 0, 0, 1 };
				if (hasN) {
					nr = m_R * V{ pt.nrm[v * 3], pt.nrm[v * 3 + 1], pt.nrm[v * 3 + 2] };
					ap.nrm0[v * 3] = static_cast<float>(nr.x), ap.nrm0[v * 3 + 1] = static_cast<float>(nr.y), ap.nrm0[v * 3 + 2] = static_cast<float>(nr.z);
				}
				const double x = o.x, y = o.y, z = o.z, tz = Clamp(z / zr, -1, 1), spread = 1 + 0.22 * std::abs(tz);
				ap.sheet[v * 3] = static_cast<float>(x * spread), ap.sheet[v * 3 + 1] = static_cast<float>(y * spread), ap.sheet[v * 3 + 2] = static_cast<float>(tz * T);
				const double fx = Clamp((x - xl) / Lx, 0, 1) * Rx - 0.5, fy = Clamp((y - yl) / Ly, 0, 1) * Ry - 0.5;
				const int    ix = static_cast<int>(std::floor(fx)), iy = static_cast<int>(std::floor(fy));
				const double tx = fx - ix, ty = fy - iy;
				ap.CI[v * 4] = cellIdx(ix, iy), ap.CI[v * 4 + 1] = cellIdx(ix + 1, iy), ap.CI[v * 4 + 2] = cellIdx(ix, iy + 1), ap.CI[v * 4 + 3] = cellIdx(ix + 1, iy + 1);
				ap.CW[v * 4] = static_cast<float>((1 - tx) * (1 - ty)), ap.CW[v * 4 + 1] = static_cast<float>(tx * (1 - ty)), ap.CW[v * 4 + 2] = static_cast<float>((1 - tx) * ty),
				ap.CW[v * 4 + 3] = static_cast<float>(tx * ty);
				ap.dent[v] = static_cast<float>(std::sin(x * 173.1 + y * 91.7) * std::sin(y * 157.3 - x * 63.9));  // the hammer's dents: a fixed pattern over the plate
				if (!hasN || nr.z > 0.2) {  // facing up first, then highest
					m_reps[cellIdx(static_cast<int>(JsRound(fx)), static_cast<int>(JsRound(fy)))].push_back({ static_cast<double>(pi), static_cast<double>(v), z + (hasN && nr.z > 0.8 ? 1 : 0) });
				}
			}
			m_ap.push_back(std::move(ap));
		}
		// nothing of the finished piece may lie over a mark: it has to be there to be struck
		struct Tri
		{
			V      a, b, c;
			double bb[5];
		};
		std::vector<Tri> tris;
		for (int pi = 0; pi < static_cast<int>(m_parts.size()); ++pi) {
			const auto& idx = m_parts[pi].idx;
			const auto& o = m_ap[pi].orig;
			for (std::size_t t = 0; t + 2 < idx.size(); t += 3) {
				Tri tr;
				const auto P = [&](std::uint32_t v) { return V{ o[v * 3], o[v * 3 + 1], o[v * 3 + 2] }; };
				tr.a = P(idx[t]), tr.b = P(idx[t + 1]), tr.c = P(idx[t + 2]);
				tr.bb[0] = std::min({ tr.a.x, tr.b.x, tr.c.x }), tr.bb[1] = std::max({ tr.a.x, tr.b.x, tr.c.x });
				tr.bb[2] = std::min({ tr.a.y, tr.b.y, tr.c.y }), tr.bb[3] = std::max({ tr.a.y, tr.b.y, tr.c.y });
				tr.bb[4] = std::max({ tr.a.z, tr.b.z, tr.c.z });
				tris.push_back(tr);
			}
		}
		auto covered = [&](double x, double y, double z) {
			for (const auto& tr : tris) {
				const auto& bb = tr.bb;
				if (bb[4] < z + 0.008 || x < bb[0] || x > bb[1] || y < bb[2] || y > bb[3]) {
					continue;
				}
				const V&     a = tr.a;
				const V&     b = tr.b;
				const V&     c = tr.c;
				const double d = (b.y - c.y) * (a.x - c.x) + (c.x - b.x) * (a.y - c.y);
				if (std::abs(d) < 1e-12) {
					continue;
				}
				const double l1 = ((b.y - c.y) * (x - c.x) + (c.x - b.x) * (y - c.y)) / d, l2 = ((c.y - a.y) * (x - c.x) + (a.x - c.x) * (y - c.y)) / d, l3 = 1 - l1 - l2;
				if (l1 < 0 || l2 < 0 || l3 < 0) {
					continue;
				}
				if (l1 * a.z + l2 * b.z + l3 * c.z > z + 0.008) {
					return true;
				}
			}
			return false;
		};
		// the ingot it starts as: the sheet's metal gathered into a bar (the same volume) in an ingot's proportions,
		// narrower at the top
		double sxl = 1e9, sxh = -1e9, syl = 1e9, syh = -1e9;
		for (const auto& q : m_ap) {
			for (std::size_t v = 0; v < q.sheet.size() / 3; ++v) {
				sxl = std::min(sxl, static_cast<double>(q.sheet[v * 3])), sxh = std::max(sxh, static_cast<double>(q.sheet[v * 3]));
				syl = std::min(syl, static_cast<double>(q.sheet[v * 3 + 1])), syh = std::max(syh, static_cast<double>(q.sheet[v * 3 + 1]));
			}
		}
		const double Sx = std::max(1e-4, sxh - sxl), Sy = std::max(1e-4, syh - syl), ia = std::cbrt(Sx * Sy * 2 * T / (3.2 * 1.3 * 0.8));
		const double IL = 3.2 * ia, IW = 1.3 * ia, IH = 0.8 * ia;
		for (auto& q : m_ap) {
			const std::size_t n = q.sheet.size() / 3;
			q.block.resize(n * 3);
			for (std::size_t v = 0; v < n; ++v) {
				const double tz = q.sheet[v * 3 + 2] / T, top = 1 - 0.16 * (tz + 1) / 2;
				q.block[v * 3] = static_cast<float>(((q.sheet[v * 3] - sxl) / Sx - 0.5) * IW * top);
				q.block[v * 3 + 1] = static_cast<float>(((q.sheet[v * 3 + 1] - syl) / Sy - 0.5) * IL);
				q.block[v * 3 + 2] = static_cast<float>(tz * IH / 2);
			}
		}
		// each cell's marks: its highest points on the upper side that nothing covers
		for (auto& r : m_reps) {
			std::stable_sort(r.begin(), r.end(), [](const auto& a, const auto& b) { return a[2] > b[2]; });
			r.resize(std::min(r.size(), std::max<std::size_t>(3, static_cast<std::size_t>(std::ceil(r.size() * 0.3)))));
			std::vector<std::array<double, 3>> open;
			for (const auto& e : r) {
				const auto& o = m_ap[static_cast<int>(e[0])].orig;
				const auto  v = static_cast<std::size_t>(e[1]);
				if (!covered(o[v * 3], o[v * 3 + 1], o[v * 3 + 2])) {
					open.push_back(e);
				}
			}
			if (!open.empty()) {
				r = std::move(open);
			}
		}
		// how it's shown finished: one standard per kind of piece, for its ground object (which way faces you, which way is up).
		// Helmets and boots stand on their base facing the game's forward; body armor and gauntlets lie face up, shields
		// face down
		switch (a_slot) {
		case 30:
		case 37: m_sF = { 0, 0, -1 }, m_sU = { 0, 1, 0 }; break;
		case 33: m_sF = { 0, 1, 0 }, m_sU = { 0, 0, -1 }; break;
		case 39: m_sF = { 0, -1, 0 }, m_sU = { 0, 0, -1 }; break;
		default: m_sF = { 0, 1, 0 }, m_sU = { 0, 0, 1 }; break;
		}
		m_size = std::max({ Lx, Ly, hi3[2] - lo3[2] });
		m_ingot = { IL, IW, IH };
		m_S = S, m_Rx = Rx, m_Ry = Ry, m_Lx = Lx, m_Ly = Ly;
		m_flat.assign(S, 0.0), m_raise.assign(S, 0.0), m_plan.assign(S, 0.0), m_heat.assign(S, 0.05), m_burn.assign(S, 0.0);
		m_warp = 0, m_dirty = true, m_polish = 0, m_scaleLook = 1;
		m_cx0 = 0, m_zc = 0, m_y0 = -IL / 2, m_y1 = IL / 2, m_L = Ly, m_hs = Clamp(0.42 / std::max(Lx, Ly), 1, 1.5), m_par = 3, m_yMin = m_y0;
		for (int i = 0; i < S; ++i) {
			if (m_reps[i].empty()) {
				m_flat[i] = m_raise[i] = m_plan[i] = 1;  // nothing of the plate there: nothing to work
			}
		}
		m_now.assign(m_parts.size(), {});
		for (std::size_t i = 0; i < m_parts.size(); ++i) {
			m_now[i] = m_ap[i].block;
		}
		m_phase = Phase::Ask;
		m_haveAnchorA = false, m_repK = 0;
		m_pass = 0, m_flipped = false, m_active = -1, m_haveAnchorY = false, m_between = false, m_returnAt = 0, m_finishAt = 0;
		m_heats = 0, m_fire = 0, m_blows = 0, m_blowScore = 0, m_cold = 0, m_offHits = 0, m_forQuench = false, m_leaving = false, m_slide = kSlideRest;
		Morph();
		PlaceWork(0, true);
		CamFor(Phase::Ask, m_camPos, m_camLook);
		m_camLookShaken = m_camLook;
		return true;
	}

	std::string Forge::Describe() const
	{
		char b[512];
		std::size_t nv = 0;
		for (const auto& p : m_parts) {
			nv += p.Count();
		}
		if (m_armor) {
			std::snprintf(b, sizeof(b), "armor, slot %d: %zu shapes, %zu vertices, %d open edges; plate %.0f x %.0f cm; ingot %.0f x %.0f x %.0f cm; marks %d x %d; %s, working heat %.2f-%.2f",
				m_slot, m_parts.size(), nv, m_loops, m_Lx * 100, m_Ly * 100, m_ingot[0] * 100, m_ingot[1] * 100, m_ingot[2] * 100, m_Rx, m_Ry, m_metal.name.c_str(), m_metal.lo, m_metal.hi);
		} else {
			double wl = 0, wr = 0;
			for (int i = 0; i < kNS; ++i) {
				wl = std::max(wl, m_hwL[i]), wr = std::max(wr, m_hwR[i]);
			}
			std::snprintf(b, sizeof(b), "blade: %zu shapes, %zu vertices; %.0f cm long, %.0f cm wide; billet %.0f x %.1f x %.1f cm; %d marks a pass; %s, working heat %.2f-%.2f", m_parts.size(), nv,
				m_L * 100, (wl + wr) * 100, m_L * m_Lf * 100, m_Wb * 200, m_Tb * 200, m_S, m_metal.name.c_str(), m_metal.lo, m_metal.hi);
		}
		return b;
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
	double Forge::PY(double u) const { return Clamp(Smp(m_draw, u), 0, 1.08); }
	double Forge::PXs(double u, int s) const { return Clamp(0.5 * Smp(m_draw, u) + 0.5 * Smp(s > 0 ? m_bevR : m_bevL, u), 0, 1.08); }
	double Forge::PZ(double u) const { return Clamp(0.5 * Smp(m_draw, u) + 0.25 * (Smp(m_bevR, u) + Smp(m_bevL, u)), 0, 1.08); }
	const std::vector<double>& Forge::LenTable() const
	{
		// how far along the bar each point sits: the drawn length of every section before it, added up
		if (m_ysig == m_draw && m_yc.size() == kYN + 1) {
			return m_yc;
		}
		m_yc.assign(kYN + 1, 0.0);
		for (int k = 1; k <= kYN; ++k) {
			m_yc[k] = m_yc[k - 1] + (m_Lf + (1 - m_Lf) * PY((k - 0.5) / kYN)) / kYN;
		}
		m_ysig = m_draw;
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
		if (m_armor) {
			return k == 0 ? m_flat : k == 1 ? m_raise : m_plan;
		}
		return k == 0 ? m_draw : k == 1 ? m_bevR : m_bevL;
	}
	const std::vector<double>& Forge::PassArrC(int k) const { return const_cast<Forge*>(this)->PassArr(k); }
	const char* Forge::passName(int a_k) const
	{
		const int k = std::clamp(a_k, 0, 2);
		return m_armor ? kArmorPasses[k].name : kBladePasses[k].name;
	}

	// ------------------------------------------------------------------ the work's vertices now
	void Forge::Morph()
	{
		if (m_armor) {
			double y0 = 1e9, y1 = -1e9;
			for (std::size_t pi = 0; pi < m_ap.size(); ++pi) {
				const auto&       P = m_ap[pi];
				auto&             a = m_now[pi];
				const std::size_t n = P.orig.size() / 3;
				const bool        hasN = !P.nrm0.empty();
				for (std::size_t v = 0; v < n; ++v) {
					double kf = 0, k = 0, pl = 0;
					for (int j = 0; j < 4; ++j) {
						const int c = P.CI[v * 4 + j];
						const double wg = P.CW[v * 4 + j];
						kf += wg * m_flat[c], k += wg * m_raise[c], pl += wg * m_plan[c];
					}
					kf = Clamp(kf, 0, 1), k = Clamp(k, 0, 1.08);
					const double d = P.dent[v] * 0.0045 * std::max(std::min(k, 1.0), 0.6 * kf * (1 - k)) * (1 - Clamp(pl, 0, 1)) * (1 - m_polish);
					for (int c = 0; c < 3; ++c) {
						const std::size_t o = v * 3 + c;
						const double      b = P.block[o], r = P.sheet[o] + (P.orig[o] - P.sheet[o]) * 0.5;  // the ingot drawn out to a rough, half-raised piece, then raised to the piece
						a[o] = static_cast<float>(b + (r - b) * kf + (P.orig[o] - r) * k + (hasN ? P.nrm0[o] : (c == 2 ? 1.0 : 0.0)) * d);
					}
					y0 = std::min(y0, static_cast<double>(a[v * 3 + 1])), y1 = std::max(y1, static_cast<double>(a[v * 3 + 1]));
				}
			}
			m_y0 = y0, m_y1 = y1;
		} else {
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
					if (m_armor) {
						n = m_R * n;
					}
					n = n.Normalized();
					N[v * 3] = static_cast<float>(n.x), N[v * 3 + 1] = static_cast<float>(n.y), N[v * 3 + 2] = static_cast<float>(n.z);
				}
				continue;
			}
			const auto& idx = m_armor ? part.idx : m_bp[pi].bladeIdx;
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
			for (std::size_t t = 0; t + 2 < idx.size(); t += 3) {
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
		if (!m_armor && !m_hiltShown && a_part < m_bp.size()) {
			return m_bp[a_part].bladeIdx;
		}
		return m_parts[a_part].idx;
	}

	void Forge::HeatGrid(int& a_nx, int& a_ny, std::array<float, 12>& a_cells, V& a_o, V& a_x, V& a_y) const
	{
		a_cells.fill(0.0f);
		if (m_armor) {
			a_nx = m_Rx, a_ny = m_Ry;
			// the cells over the piece as it is now (the ingot, the rough piece, the piece), its extent across and along
			double xl = 1e9, xh = -1e9, yl = 1e9, yh = -1e9;
			for (const auto& a : m_now) {
				for (std::size_t v = 0; v < a.size() / 3; ++v) {
					xl = std::min(xl, static_cast<double>(a[v * 3])), xh = std::max(xh, static_cast<double>(a[v * 3]));
					yl = std::min(yl, static_cast<double>(a[v * 3 + 1])), yh = std::max(yh, static_cast<double>(a[v * 3 + 1]));
				}
			}
			a_o = { xl, yl, 0 };
			a_x = { 1.0 / std::max(1e-4, xh - xl), 0, 0 };
			a_y = { 0, 1.0 / std::max(1e-4, yh - yl), 0 };
		} else {
			a_nx = 1, a_ny = m_S;
			const double y0 = YAt(0), y1 = YAt(1);
			a_o = { m_cx0 - 1.0, y0, 0 };
			a_x = { 0.5, 0, 0 };
			a_y = { 0, 1.0 / std::max(1e-4, y1 - y0), 0 };
		}
		for (int i = 0; i < std::min<int>(12, m_S); ++i) {
			a_cells[i] = static_cast<float>(m_heat[i]);
		}
	}

	bool Forge::untouched() const
	{
		if (!m_armor || m_phase == Phase::Result) {
			return false;
		}
		for (std::size_t i = 0; i < m_flat.size(); ++i) {
			if (m_flat[i] > 0.0 && !m_reps[i].empty()) {
				return false;
			}
		}
		return true;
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
		a_at = m_pose.Apply({ m_cx0, (m_y0 + m_y1 * 0.6) / 1.6, m_zc + 0.05 });
		return m_phase == Phase::Result ? 0.0 : 3.5 * std::pow(Clamp((mh - 0.35) / 0.5, 0, 1), 1.5);
	}

	// ------------------------------------------------------------------ the marks
	V Forge::VPos(int pi, int v) const { return { m_now[pi][v * 3], m_now[pi][v * 3 + 1], m_now[pi][v * 3 + 2] }; }
	V Forge::ArmorMark(int i) const
	{
		if (i < 0 || i >= static_cast<int>(m_reps.size()) || m_reps[i].empty()) {
			return {};
		}
		const auto& rp = m_reps[i];
		const auto& e = rp[std::min<std::size_t>(m_repK, rp.size() - 1)];
		return VPos(static_cast<int>(e[0]), static_cast<int>(e[1]));
	}
	double Forge::UnderAt(const V& p) const  // the lowest point of the work near p: what rests on the anvil
	{
		double z = 1e9, zAll = 1e9;
		for (const auto& a : m_now) {
			for (std::size_t o = 0; o + 2 < a.size(); o += 3) {
				zAll = std::min(zAll, static_cast<double>(a[o + 2]));
				if (std::abs(a[o] - p.x) < 0.06 && std::abs(a[o + 1] - p.y) < 0.06 && a[o + 2] < z) {
					z = a[o + 2];
				}
			}
		}
		return z < 1e8 ? z : zAll;
	}
	void Forge::PickMark()  // anywhere along the work and across it that still needs work, never where the last one was
	{
		if (m_pass >= 3) {
			m_active = -1;
			return;
		}
		if (m_armor) {
			PickMarkArmor();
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
		const double y = YAt(std::min((m_active + 0.5) / m_S, 0.9));
		if (!m_haveAnchorY || std::abs(y - m_anchorY) > 0.16) {  // shift the work along the anvil only when it must
			m_anchorY = y + Rnd(-0.09, 0.09);
			m_haveAnchorY = true;
		}
	}
	bool Forge::SeenFromForge(const V& m, const V& anchor)  // would the forge camera see this point, with the work shifted so the anchor's under the hammer?
	{
		const V Yd = AnvilAxis(), Zv = kUp;
		const Q q = Basis(Yd.Cross(Zv), Yd, Zv);
		const V p = kAnvilFace - q.Rotate({ anchor.x, anchor.y, UnderAt(anchor) });
		V       cp, cl;
		CamFor(Phase::Forge, cp, cl);
		const V      o = q.InverseRotate(cp - p);
		const double dist = (m - o).Length();
		const V      d = (m - o).Normalized();
		for (std::size_t pi = 0; pi < m_now.size(); ++pi) {
			const auto& a = m_now[pi];
			const auto& ix = drawnIdx(pi);
			for (std::size_t t = 0; t + 2 < ix.size(); t += 3) {
				const V A{ a[ix[t] * 3], a[ix[t] * 3 + 1], a[ix[t] * 3 + 2] }, B{ a[ix[t + 1] * 3], a[ix[t + 1] * 3 + 1], a[ix[t + 1] * 3 + 2] },
					C{ a[ix[t + 2] * 3], a[ix[t + 2] * 3 + 1], a[ix[t + 2] * 3 + 2] };
				const double h = RayTri(o, d, A, B, C);
				if (h >= 0 && h < dist - 0.015) {
					return false;
				}
			}
		}
		return true;
	}
	void Forge::PickMarkArmor()
	{
		const auto&      a = PassArr(m_pass);
		std::vector<int> live, cand;
		for (int i = 0; i < static_cast<int>(a.size()); ++i) {
			if (a[i] < kDone) {
				live.push_back(i);
			}
		}
		if (live.empty()) {
			m_active = -1;
			return;
		}
		auto gd = [&](int i, int j) { return std::hypot(i % m_Rx - j % m_Rx, i / m_Rx - j / m_Rx); };
		for (int i : live) {
			if (i != m_active) {
				cand.push_back(i);
			}
		}
		if (cand.empty()) {
			cand = live;
		}
		if (m_active >= 0) {
			std::vector<int> far;
			for (int i : cand) {
				if (gd(i, m_active) >= 1.5) {
					far.push_back(i);
				}
			}
			if (!far.empty() && Rnd() < 0.75) {
				cand = far;
			}
		}
		// a cell and one of its points the camera can see, with the work shifted as it would be for it
		std::shuffle(cand.begin(), cand.end(), m_rng);
		int  pc = -1, pk = 0;
		for (int c : cand) {
			const auto&      rp = m_reps[c];
			std::vector<int> ks(rp.size());
			for (std::size_t k = 0; k < rp.size(); ++k) {
				ks[k] = static_cast<int>(k);
			}
			std::shuffle(ks.begin(), ks.end(), m_rng);
			for (int k : ks) {
				const V m = VPos(static_cast<int>(rp[k][0]), static_cast<int>(rp[k][1]));
				const V an = m_haveAnchorA && std::hypot(m.x - m_anchorA.x, m.y - m_anchorA.y) <= 0.12 ? m_anchorA : m;
				if (SeenFromForge(m, an)) {
					pc = c, pk = k;
					break;
				}
			}
			if (pc >= 0) {
				break;
			}
		}
		if (pc < 0) {
			pc = cand[0], pk = 0;
		}
		m_active = pc, m_repK = pk;
		const V m = ArmorMark(m_active);
		if (!m_haveAnchorA || std::hypot(m.x - m_anchorA.x, m.y - m_anchorA.y) > 0.12) {  // shift it on the anvil only when it must
			m_anchorA = m + V{ Rnd(-0.03, 0.03), Rnd(-0.03, 0.03), 0 };
			m_haveAnchorA = true;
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
		if (m_armor) {
			return ArmorMark(i);
		}
		const double u = std::min((i + 0.5) / m_S, 0.9);
		const int    s = kBladePasses[std::clamp(pass, 0, 2)].side;
		// the edge being bevelled always lies towards the smith: turned over, the other edge does
		const double j = m_jit, hw = std::min(HwAt(u, 1), HwAt(u, -1));
		const double x = s == 0 ? CxAt(u) + j * 0.4 * hw : CxAt(u) + s * HwAt(u, s) * (0.55 + 0.12 * j);
		return { x, YAt(u), m_zc + (m_flipped ? -1 : 1) * HtAt(u) };
	}
	bool Forge::markShown(V& a_at, V& a_normal, double& a_r) const
	{
		auto* self = const_cast<Forge*>(this);
		const int k = m_phase == Phase::Forge ? self->CurMark() : -1;
		if (k < 0) {
			return false;
		}
		a_at = m_pose.Apply(self->MarkLocal(k, m_pass) + V{ 0, 0, m_flipped ? -0.0015 : 0.0015 });
		a_normal = m_pose.q.Rotate({ 0, 0, m_flipped ? -1.0 : 1.0 });
		a_r = 0.0125 * m_pose.s;
		return true;
	}

	// ------------------------------------------------------------------ poses
	double Forge::SlideOut() const { return -(((m_armor ? m_y1 : YAt(1)) - m_y0) * m_hs * 0.8 + 0.12); }
	Pose Forge::PoseHeat() const  // tip into the coals, flat, the tang towards the smith
	{
		// over the rim and steeply down into the fire, as the forge's own irons lie (a sheet of plate lies flatter, over the coals)
		const V Y = (m_armor ? V{ -0.15, -0.3, -0.94 } : V{ -0.15, -0.52, -0.85 }).Normalized();
		const V Zv = (kUp - Y * Y.y).Normalized(), X = Y.Cross(Zv);
		Pose    r;
		r.q = Basis(X, Y, Zv);
		V grip = m_armor ? V{ 0.26, 0.98, -1.32 } : V{ 0.26, 0.9, -1.38 };
		r.s = m_hs;  // shown larger in the fire, to read at the forge's distance
		grip += Y * m_slide;  // held deeper in the coals, drawn back a little, or slid out over the rim
		r.p = grip - r.q.Rotate(V{ m_cx0, m_y0 + 0.01, m_zc }) * r.s;
		return r;
	}
	Pose Forge::PoseAnvil()  // flat on the face, along the anvil, the mark under the hammer
	{
		const V Yd = AnvilAxis(), Zv = kUp, X = Yd.Cross(Zv);
		Pose    r;
		if (m_armor) {  // the plate's upper side up, its length along the anvil, resting on its lowest point under the mark
			r.q = Basis(X, Yd, Zv);
			if (!m_haveAnchorA) {
				CurMark();
			}
			const V a = m_haveAnchorA ? m_anchorA : V{};
			const V m{ a.x, a.y, UnderAt(a) };
			r.p = kAnvilFace - r.q.Rotate(m);
			return r;
		}
		r.q = Basis(X, Yd, Zv);
		if (m_flipped) {
			r.q = r.q * AxisAngle({ 0, 1, 0 }, kPi);
		}
		if (!m_haveAnchorY) {
			CurMark();
		}
		const double ay = m_haveAnchorY ? m_anchorY : YAt(0.5), au = UFromY(ay);
		const V      m{ CxAt(au), ay, m_zc - (m_flipped ? -1 : 1) * HtAt(au) };  // the underside sits on the face
		r.p = kAnvilFace - r.q.Rotate(m);
		return r;
	}
	Pose Forge::PoseQuench() const  // edge down, along the trough
	{
		const V Y = TroughAxis(), X{ 0, -1, 0 }, Zv = X.Cross(Y);
		Pose    r;
		r.q = Basis(X, Y, Zv);
		const V mid = r.q.Rotate({ m_cx0, (YAt(0) + YAt(1)) / 2, m_zc });
		double  hw = 0;
		for (int i = 0; i < kNS && !m_armor; ++i) {
			hw = std::max({ hw, m_hwR[i], m_hwL[i] });
		}
		V c = kWater;
		c.y = kWater.y + 0.26 - m_quenchDepth * (0.26 + hw + 0.035);
		r.p = c - mid;
		return r;
	}
	Pose Forge::PoseShow() const  // held up to the firelight, hilt and all: lying across, the hilt to the right
	{
		const double th = std::tan(kFov * kPi / 360.0);
		// armor: as far off as fits the piece into the space above the result card (its largest size filling 80% of it)
		const double top = m_cardTop > 0 ? m_cardTop : m_sh * 0.45, space = std::max(120.0, top - 64) / m_sh;
		const double d = m_armor ? std::max(0.6, m_size / (0.8 * 2 * th * space)) : std::max(0.8, (m_y1 - m_yMin) * 1.5);
		const V      f = (m_camLookShaken - m_camPos).Normalized(), r = f.Cross(kUp).Normalized(), u = r.Cross(f);
		// just above the result card: aim through a point 58% of the way down from the top bar to the card's top edge
		const double yPx = LerpD(64, top, 0.58), ny = 1 - 2 * yPx / m_sh;
		const V      ray = (f + u * (ny * th)).Normalized();
		const V      c = m_camPos + ray * (d / std::max(0.2, ray.Dot(f)));
		Pose         p;
		if (m_armor) {  // its face to you, its top up (as the ground object rests), turned slowly to the light
			const V e1 = m_sU.Cross(m_sF);
			const Q qO = Basis(e1, m_sU, m_sF), qV = Basis(r, u, -f);
			const Q qR = m_R.ToQuat();
			const Q spin = AxisAngle(u, std::sin(m_t * 0.4) * 0.5);
			p.q = spin * qV * qO.Conjugate() * qR.Conjugate();
			p.p = c;
			return p;
		}
		const Q spin = AxisAngle(r, std::sin(m_t * 0.4) * 0.22);
		p.q = spin * Basis(u, -r, -f);
		const V mid = p.q.Rotate({ m_cx0, (m_yMin + m_y1) / 2, m_zc });
		p.p = c - mid;
		return p;
	}
	void Forge::PlaceWork(double dt, bool snap)
	{
		const Pose t = m_phase == Phase::Heat ? PoseHeat() : m_phase == Phase::Forge ? PoseAnvil() : m_phase == Phase::Quench ? PoseQuench() : m_phase == Phase::Result ? PoseShow() : PoseHeat();
		const double k = snap ? 1 : 1 - std::exp(-dt * (m_phase == Phase::Forge ? 9 : 6));
		m_pose.p = Lerp(m_pose.p, t.p, k);
		m_pose.q = Slerp(m_pose.q, t.q, k);
		m_pose.s = LerpD(m_pose.s, t.s, k);
	}
	Pose Forge::tongsPose() const  // gripping the tang, the handles running back to the smith
	{
		const V g = m_pose.Apply({ m_cx0, m_y0 + 0.02, m_zc });
		const V along = m_pose.q.Rotate({ 0, -1, 0 });
		Pose    r;
		r.q = FromUnit({ 0, 0, 1 }, -along);
		r.s = m_pose.s;
		r.p = g + along * (0.1 * r.s);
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
				const double k = m_armor ? Clamp(std::max(m_Lx, m_Ly) / 0.42, 1, 1.55) : 1;  // back a little for a big plate
				// on a tall piece (a raised helmet) the camera rises to the live mark, so it's never off the top of the frame
				double lift = 0.02;
				if (m_armor && m_active >= 0 && m_phase == Phase::Forge) {
					lift = std::max(0.02, (m_pose.Apply(MarkLocal(m_active, m_pass)).y - kAnvilFace.y) * 0.85);
				}
				look = kAnvilFace + V{ 0, lift, 0 };
				pos = look + side * (0.78 * k) + Ax * -0.1 + V{ 0, 0.78 * k, 0 };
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
			m_flipped = m_pass < 3 && !m_armor && kBladePasses[m_pass].side == -1;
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
			const double u = (i + 0.5) / m_S, target = inFire > 0 ? tFire * (0.78 + 0.08 * deep + (0.22 - 0.08 * deep) * u) : 0.04;
			const double rate = inFire > 0 ? 0.32 * m_metal.heat * (0.6 + 0.6 * deep) * inFire : 0.012 * m_metal.cool;
			m_heat[i] += (target - m_heat[i]) * (1 - std::exp(-dt * rate));
			if (m_heat[i] > 0.88) {
				m_burn[i] += (m_heat[i] - 0.88) * dt * 2.2;
				if (Rnd() < dt * 30 * (m_heat[i] - 0.86)) {
					const V p = m_armor ? (m_reps[i].empty() ? V{} : VPos(static_cast<int>(m_reps[i][0][0]), static_cast<int>(m_reps[i][0][1]))) : V{ CxAt(u), YAt(u), m_zc };
					Burst(m_pose.Apply(p), 2, 1.4, { 3.2, 2.8, 2.2 }, 1.6, 0.5);
				}
			}
		}
	}

	void Forge::StepForge(double dt)
	{
		for (int i = 0; i < m_S; ++i) {  // a heat lasts a pass worked steadily; bigger work holds it longer
			m_heat[i] -= (m_heat[i] - 0.04) * (1 - std::exp(-dt * m_metal.cool * 0.3 / (1.6 * m_S + 6)));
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
		if (m_armor) {  // plate: the surface you can see, else the anvil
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
		if (!Project(world, x, y) || !Project(m_pose.Apply(loc + V{ 0.0125, 0, 0 }), ex, ey)) {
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
		m_ready = 0, m_swing = 1, m_strikeAt = world;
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
		if (m_armor) {
			StrikeArmor(local, world, f, q);
			return;
		}
		const double u = UFromY(local.y), h = Smp(m_heat, u);
		const int    i = static_cast<int>(Clamp(std::floor(u * m_S), 0, m_S - 1));
		const int    bi = CurMark();
		static constexpr double kBase[4] = { 0.5, 0.36, 0.18, 0.12 };
		const double base = kBase[q];
		const double lo = m_metal.lo, hf = h >= lo ? 1 : h >= 0.45 ? 0.5 : 0;
		auto&        arr = PassArr(m_pass);
		const double amt = base * f * hf, at = q == 3 || bi < 0 ? u : (bi + 0.5) / m_S;
		for (int s = 0; s < m_S; ++s) {
			const double d = (at - (s + 0.5) / m_S) * m_S;
			arr[s] += amt * std::exp(-d * d / (2 * 0.4 * 0.4));
		}
		for (int s = 0; s < m_S; ++s) {
			const double d = s - i;
			m_heat[s] -= 0.005 * std::exp(-d * d);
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

	void Forge::StrikeArmor(const V& local, const V& world, double f, int q)
	{
		const char*  key = kArmorPasses[std::clamp(m_pass, 0, 2)].key;
		const int    k = CurMark();
		const double h = MeanHeatNear(local);
		int          bi = k;
		// raising and planishing: the live mark's part of the plate, or wherever it landed
		if (q == 3) {
			double bd = 1e9;
			for (int i = 0; i < m_S; ++i) {
				if (m_reps[i].empty()) {
					continue;
				}
				const double d = (VPos(static_cast<int>(m_reps[i][0][0]), static_cast<int>(m_reps[i][0][1])) - local).Length();
				if (d < bd) {
					bd = d, bi = i;
				}
			}
		}
		if (bi < 0) {
			return;
		}
		static constexpr double kBaseA[4] = { 0.62, 0.45, 0.22, 0.12 };
		const double base = kBaseA[q] * (std::string(key) == "plan" ? 1.25 : 1);  // a plate's part takes a blow or two
		const double lo = m_metal.lo, hf = h >= lo ? 1 : h >= 0.45 ? 0.5 : 0;
		auto&        arr = PassArr(m_pass);
		const double amt = base * f * hf;
		const int    cx = bi % m_Rx, cy = bi / m_Rx;
		for (int s = 0; s < m_S; ++s) {
			if (m_reps[s].empty()) {
				continue;
			}
			const double d2 = (s % m_Rx - cx) * (s % m_Rx - cx) + (s / m_Rx - cy) * (s / m_Rx - cy), add = amt * std::exp(-d2 / (2 * 0.58 * 0.58));
			arr[s] = s == bi ? arr[s] + add : std::max(arr[s], std::min(arr[s] + add, 1.0));
			m_heat[s] -= 0.005 * std::exp(-d2);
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
		char hn[16];
		std::snprintf(hn, sizeof(hn), "hammer%d", 1 + static_cast<int>(Rnd() * 4) % 4);
		Sound(hn, 0.55 + 0.45 * f, LerpD(1.1, 0.86, Clamp(h, 0, 1)) * Rnd(0.97, 1.03));  // plate rings a little lower than a bar
		const double hot = Clamp((h - 0.4) / 0.5, 0, 1);
		Burst(world, static_cast<int>(JsRound(6 + 34 * hot * f)), 2 + 1.4 * f, { 3.2, 1.5 + hot, 0.35 + hot * 0.4 }, 1.3, 0.8, kAnvilFace.y - 0.002);
		m_flashAt = world + V{ 0, 0.08, 0 }, m_flashLight = 3 + 6 * hot * f;
		m_dirty = true;
		if (q != 3 && hf > 0) {
			PickMark();
		}
		if (CurMark() < 0) {
			m_pass++;
			m_between = true, m_active = -1, m_returnAt = m_t + 1.2;
			if (m_pass >= 3) {
				m_returnAt = 0;
				Toast("Planished");
				Flash("Done: let it cool", "ok", 1.2);
				m_finishAt = m_t + 1.3;
			} else {
				Toast("Pass " + std::to_string(m_pass) + " done");
				Flash("Back to the fire", "ok", 1.2);
			}
		}
	}

	double Forge::MeanHeatNear(const V& p) const  // the heat where it was struck
	{
		if (!m_armor) {
			return meanHeat();
		}
		int    bi = 0;
		double bd = 1e9;
		for (int i = 0; i < m_S; ++i) {
			if (m_reps[i].empty()) {
				continue;
			}
			const double d = (VPos(static_cast<int>(m_reps[i][0][0]), static_cast<int>(m_reps[i][0][1])) - p).Length();
			if (d < bd) {
				bd = d, bi = i;
			}
		}
		return m_heat[bi];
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

	void Forge::FinishArmor()
	{
		auto per = [](const std::vector<double>& a) {
			double s = 0;
			for (double v : a) {
				s += v < kDone ? v / kDone : Clamp(1 - (v - 1.12) * 1.8, 0, 1);
			}
			return s / std::max<std::size_t>(1, a.size());
		};
		const double drawn = per(m_flat), shape = per(m_raise);
		double       smooth = 0;
		for (double v : m_plan) {
			smooth += std::min(1.0, v / kDone);
		}
		smooth /= std::max(1, m_S);
		const double steel = steelScore(), blows = blowScore(), heats = Clamp(1 - std::max(0, m_heats - m_par) * 0.15, 0, 1);
		const double ov = 0.12 * drawn + 0.26 * shape + 0.14 * smooth + 0.16 * steel + 0.2 * blows + 0.12 * heats;
		int          qi = 0;
		for (int i = 0; i < 5; ++i) {
			if (ov >= kQCut[i]) {
				qi = i;
			}
		}
		std::fill(m_flat.begin(), m_flat.end(), 1.0), std::fill(m_raise.begin(), m_raise.end(), 1.0), std::fill(m_plan.begin(), m_plan.end(), 1.0);
		std::fill(m_heat.begin(), m_heat.end(), 0.0);
		m_polish = 1, m_dirty = true;  // the reveal: the game's own piece, cleaned
		m_card = {};
		m_card.qi = qi, m_card.overall = ov, m_card.verdict = kVerdictA[qi];
		m_card.rows = { { "Drawn out", drawn }, { "Raised true", shape }, { "Planished smooth", smooth }, { "Sound steel", steel }, { "True blows", blows },
			{ "Heats (" + std::to_string(m_heats) + ", par " + std::to_string(m_par) + ")", heats } };
		SetPhase(Phase::Result);
		Sound("create", 0.8);
		Event e;
		e.type = Event::Type::Done;
		m_events.push_back(e);
	}

	void Forge::Finish()
	{
		if (m_phase == Phase::Result) {
			return;
		}
		if (m_armor) {
			FinishArmor();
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
		m_warp = 0, m_hiltShown = true;
		std::fill(m_heat.begin(), m_heat.end(), 0.0);
		m_polish = 1, m_dirty = true;
		m_card = {};
		m_card.qi = qi, m_card.overall = ov, m_card.verdict = kVerdict[qi];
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
			h.n = m_armor ? (k >= 0 ? m_heat[k] : mh) : Smp(m_heat, u);
			h.z0 = m.lo, h.z1 = m.hi, h.s0 = lo, h.s1 = hi;
			h.sub = msg ? m_msg : (m_pass < 3 ? std::string(passName(m_pass)) : std::string("Shaped"));
			h.subColour = msg ? mc : h.n < 0.45 ? "bad" : h.n < m.lo ? "ember" : "dim";
			h.pips = 3, h.pipsOn = m_pass, h.pipsHalf = m_pass;
			const std::string key = m_armor ? kArmorPasses[std::clamp(m_pass, 0, 2)].key : "";
			h.hint = m_between ? (m_pass >= 3 ? "Done." : "Back to the fire for the next heat.") : h.n < 0.45 ? "<b>It's gone cold.</b> Back to the fire before it cracks."
			       : h.n < m.lo                                                                       ? "It's cooling: <b>a few more blows</b>, then back to the fire."
			       : !m_armor                                                                         ? "Strike the <b>glowing mark</b> when the hammer is up. Work it while it's hot."
			       : key == "flat"                                                                    ? "Strike the <b>glowing mark</b> when the hammer is up: each blow draws the ingot out toward the piece."
			       : key == "plan"                                                                    ? "Planish: strike the <b>glowing mark</b> to smooth the dents out of the plate."
			                                                                                          : "Strike the <b>glowing mark</b> when the hammer is up: each blow raises that part of the plate toward its shape.";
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
			h.hint = m_plungedAt < 0 ? "Hold to plunge it <b>edge first</b>. Keep it moving up and down, never side to side." : "Keep it moving <b>up and down</b>. Draw it out <b>as the hissing dies</b>.";
		}
		h.shape = shapeProgress(), h.steel = steelScore(), h.blows = blowScore();
		return h;
	}
}
