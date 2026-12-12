// Hearthforge - forge by hand at Skyrim's forge.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
//
// The smithy, as the preview's: the game's own forge marker (the forge, its bellows, the anvil and the trough, as the
// game lays them out), Whiterun's own city walls round a dirt yard, the sky by the game's hour, the forge's fire. The
// game's meshes and textures; the floor, the sky and the trough's water made here. The bellows' handle rests on the
// ground (it hung in the air), its rope run down to it.
//
// Included inside Smith.cpp's anonymous namespace.

namespace smithy
{
	// ---------------------------------------------------------------- meshes made here (the lab's own vertex layout)
	struct Mesh
	{
		std::vector<std::uint8_t>  v;
		std::vector<std::uint16_t> i;
		std::uint16_t              base() const { return static_cast<std::uint16_t>(v.size() / Render3D::kOwnStride); }
		void                       Vert(const V& a_w, const V& a_n, const V& a_t, double a_u, double a_v)
		{
			// in the lab: the place, and the normal and tangent turned with it
			const Vec3  p = ToLab(a_w), n = DirLab(a_n).Normalized(), t = DirLab(a_t).Normalized(), b = n.Cross(t);
			const float pos[4] = { static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(p.z), static_cast<float>(b.x) };
			auto        half = [](float f) {
                std::uint32_t x;
                std::memcpy(&x, &f, 4);
                const std::uint32_t s = (x >> 16) & 0x8000;
                const int           e = static_cast<int>((x >> 23) & 0xFF) - 127 + 15;
                const std::uint32_t m = x & 0x7FFFFF;
                if (e <= 0) {
                    return static_cast<std::uint16_t>(s);
                }
                if (e >= 31) {
                    return static_cast<std::uint16_t>(s | 0x7BFF);
                }
                return static_cast<std::uint16_t>(s | (e << 10) | ((m + 0x1000) >> 13 & 0x3FF));
			};
			auto enc = [](double x) { return static_cast<std::uint8_t>(std::clamp((x * 0.5 + 0.5) * 255.0 + 0.5, 0.0, 255.0)); };
			const std::uint16_t uv[2] = { half(static_cast<float>(a_u)), half(static_cast<float>(a_v)) };
			const std::size_t   o = v.size();
			v.resize(o + Render3D::kOwnStride);
			std::memcpy(v.data() + o, pos, 16);
			std::memcpy(v.data() + o + 16, uv, 4);
			const std::uint8_t nn[4] = { enc(n.x), enc(n.y), enc(n.z), enc(b.y) }, tt[4] = { enc(t.x), enc(t.y), enc(t.z), enc(b.z) };
			std::memcpy(v.data() + o + 20, nn, 4);
			std::memcpy(v.data() + o + 24, tt, 4);
		}
		void Tri(int a, int b, int c)
		{
			i.push_back(static_cast<std::uint16_t>(a));
			i.push_back(static_cast<std::uint16_t>(b));
			i.push_back(static_cast<std::uint16_t>(c));
		}
	};
	Render3D::Item MeshItem(Mesh&& a_m, std::uint64_t a_key, ID3D11ShaderResourceView* a_tex, ID3D11ShaderResourceView* a_nrm, int a_tint, double a_gloss = 12, double a_spec = 0.06)
	{
		Render3D::Item it;
		it.desc = Render3D::kOwnDesc;
		it.vertexCount = static_cast<std::uint32_t>(a_m.v.size() / Render3D::kOwnStride);
		it.indexCount = static_cast<std::uint32_t>(a_m.i.size());
		it.dynVerts = std::make_shared<const std::vector<std::uint8_t>>(std::move(a_m.v));
		it.dynIdx = std::make_shared<const std::vector<std::uint16_t>>(std::move(a_m.i));
		it.dynKey = 0xF0A6E00000ull + a_key;
		it.diffuse = a_tex;
		it.normal = a_nrm;
		it.tint[0] = static_cast<float>(Lin((a_tint >> 16) & 255));
		it.tint[1] = static_cast<float>(Lin((a_tint >> 8) & 255));
		it.tint[2] = static_cast<float>(Lin(a_tint & 255));
		if (!a_tex) {  // no texture: its colour as it is
			it.lift[0] = ((a_tint >> 16) & 255) / 255.0f, it.lift[1] = ((a_tint >> 8) & 255) / 255.0f, it.lift[2] = (a_tint & 255) / 255.0f, it.lift[3] = 1.0f;
		}
		it.rot[0] = it.rot[4] = it.rot[8] = 1.0f;
		it.scale = 1.0f;
		it.specScale = static_cast<float>(a_spec);
		it.gloss = static_cast<float>(a_gloss);
		it.name = "forge-made";
		return it;
	}

	// ---------------------------------------------------------------- the props
	constexpr const char* kMarker = "furniture\\blacksmithforgemarker.nif";
	constexpr double      kHandleDrop = 1.391;  // the bellows handle, lowered from the rope's end (1.39 m up) to the ground
	const V               kYC{ 0.25, 0, -1.2 };  // the courtyard: one wall length a side, the smithy in the middle
	constexpr double      kYR = 7.31, kYH = 0.1;

	struct Props
	{
		Scene::Id              marker = -1, bag = -1, top = -1, handle = -1, rope = -1, water = -1;
		double                 drift[2]{};  // the water's ripples drifting
		std::vector<Scene::Id> yard;
		bool                   ropeDone = false;
		std::vector<Scene::MorphPart> ropeBase;
	} g_s;

	Scene::Id Part(std::initializer_list<const char*> a_keep)
	{
		const auto id = Scene::Add(kMarker);
		if (id >= 0) {
			Scene::KeepShapes(id, std::vector<std::string>(a_keep.begin(), a_keep.end()));
			Scene::Place(id, {}, Quat{}, 1.0f);
		}
		return id;
	}

	void Build()
	{
		g_s = {};
		// the marker: the forge, the anvil, the trough, the bellows' frame and pulleys. Its bag, the board on top and the
		// handle move (props of their own), and the trough's water is a prop of its own drawn as water (the preview's: dark,
		// nearly clear, its ripples drifting); the fire and its glow are drawn here instead (sprites)
		g_s.marker = Scene::Add(kMarker);
		if (g_s.marker >= 0) {
			Scene::HideShapes(g_s.marker, { "trigger", "warp", "bellows:6", "l_accessories02:6", "l2_handle", "l2_rope:", "water" });
			Scene::Place(g_s.marker, {}, Quat{}, 1.0f);
		} else {
			spdlog::warn("The game's forge mesh ({}) didn't load: the smithy is the yard alone", kMarker);
		}
		g_s.bag = Part({ "bellows:6" });
		g_s.top = Part({ "l_accessories02:6" });
		g_s.handle = Part({ "l2_handle" });
		g_s.rope = Part({ "l2_rope:" });
		g_s.water = Part({ "water" });
		if (g_s.water >= 0) {
			auto& lk = Scene::LookOf(g_s.water);
			lk.water = true;
			lk.lift[0] = 0x1a / 255.0f, lk.lift[1] = 0x2a / 255.0f, lk.lift[2] = 0x2e / 255.0f, lk.lift[3] = 1.0f;
			lk.uv[0] = lk.uv[1] = 3.0f;
			lk.normalScale = 0.25f;
			lk.occludes = false;
		}
		// the yard: Whiterun's walls, one a side, a cap at each corner
		auto wall = [](const char* a_model, const V& a_at, double a_rot) {
			const auto id = Scene::Add(a_model);
			if (id >= 0) {
				Scene::Place(id, ToLab(a_at), Quat::FromAxisAngle({ 0, 0, 1 }, a_rot), 1.0f);
				g_s.yard.push_back(id);
			}
		};
		const char* w = "architecture\\whiterun\\wrcitywalls\\wrwallstr01.nif";
		const char* c = "architecture\\whiterun\\wrcitywalls\\wrwallcap01.nif";
		wall(w, { kYC.x, kYH, kYC.z - kYR }, 0);
		wall(w, { kYC.x, kYH, kYC.z + kYR }, kPi);
		wall(w, { kYC.x - kYR, kYH, kYC.z }, kPi / 2);
		wall(w, { kYC.x + kYR, kYH, kYC.z }, -kPi / 2);
		for (int sx = -1; sx <= 1; sx += 2) {
			for (int sz = -1; sz <= 1; sz += 2) {
				wall(c, { kYC.x + sx * kYR, kYH, kYC.z + sz * kYR }, 0);
			}
		}
	}

	// the trough's water: its ripples drifting; stirred while the hot work is under, and by the work going in and out (as
	// the preview: three's normalScale 0.25, + 0.6 by the heat while under, + 8 by how far it moved this frame)
	void Water(double a_dt, bool a_under, double a_heat, double a_moved)
	{
		if (g_s.water < 0) {
			return;
		}
		g_s.drift[0] += a_dt * 0.01, g_s.drift[1] += a_dt * 0.006;
		auto& lk = Scene::LookOf(g_s.water);
		lk.uv[2] = static_cast<float>(g_s.drift[0]), lk.uv[3] = static_cast<float>(g_s.drift[1]);
		lk.normalScale = static_cast<float>(0.25 + (a_under ? 0.6 * std::clamp(a_heat * 4, 0.0, 1.0) : 0.0) + std::abs(a_moved) * 8);
	}

	// the bellows while it's worked: the bag squeezed down, the board on it lowered with it; the handle on the ground, the
	// rope run down to it
	void Animate(double a_pump)
	{
		if (g_s.bag >= 0) {
			// squeezed down from the ground up (its base stays on the ground), its top going down with the board on it
			const double k = 1.0 - 0.233 * a_pump;
			Scene::Place(g_s.bag, {}, Quat{}, 1.0f);
			Scene::StretchWorld(g_s.bag, 1.0f, 1.0f, static_cast<float>(k));
		}
		if (g_s.top >= 0) {
			Scene::Place(g_s.top, { 0, 0, -0.42 * 0.35 * a_pump / kS }, Quat{}, 1.0f);
		}
		if (g_s.handle >= 0) {
			Scene::Place(g_s.handle, { 0, 0, -kHandleDrop / kS }, Quat{}, 1.0f);
		}
		if (g_s.rope >= 0) {
			if (!g_s.ropeDone && Scene::MorphBase(g_s.rope, g_s.ropeBase)) {
				g_s.ropeDone = true;
			}
			if (g_s.ropeDone) {
				// the bottom ring of its hanging length, by the handle, run down with it
				std::vector<Scene::MorphDraw> d(g_s.ropeBase.size());
				for (std::size_t k = 0; k < g_s.ropeBase.size(); ++k) {
					const auto& b = g_s.ropeBase[k];
					d[k].pos = b.pos;
					d[k].nrm = b.nrm;
					for (std::size_t v = 0; v + 2 < d[k].pos.size(); v += 3) {
						const double wx = b.pos[v] * kS, wy = b.pos[v + 2] * kS, wz = -b.pos[v + 1] * kS;
						if (wy < 1.5 && std::hypot(wx + 0.53, wz + 0.35) < 0.08) {
							d[k].pos[v + 2] -= static_cast<float>(kHandleDrop / kS);
						}
					}
				}
				const float id[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
				Scene::SetMorph(g_s.rope, d, id);
			}
		}
	}

	// ---------------------------------------------------------------- the floor, the water, the sky
	std::vector<Render3D::Item> g_items;
	ID3D11ShaderResourceView *  g_skyDay = nullptr, *g_skyNight = nullptr;
	double Hash2(int i, int j)
	{
		std::uint32_t n = static_cast<std::uint32_t>(i) * 374761393u + static_cast<std::uint32_t>(j) * 668265263u;
		n = (n ^ (n >> 13)) * 1274126177u;
		return ((n ^ (n >> 16)) & 0xFFFF) / 65535.0;
	}
	double Noise2(double x, double y)
	{
		const int    xi = static_cast<int>(std::floor(x)), yi = static_cast<int>(std::floor(y));
		const double fx = x - xi, fy = y - yi, u = fx * fx * (3 - 2 * fx), v = fy * fy * (3 - 2 * fy);
		return Lerp(Lerp(Hash2(xi, yi), Hash2(xi + 1, yi), u), Lerp(Hash2(xi, yi + 1), Hash2(xi + 1, yi + 1), u), v);
	}
	double Fbm(double x, double y)
	{
		double c = 0, amp = 0.5, f = 1;
		for (int o = 0; o < 6; ++o) {
			c += Noise2(x * f + o * 17.3, y * f - o * 9.1) * amp;
			amp *= 0.5, f *= 2.03;
		}
		return c;
	}
	// the sky's two looks: by day blue overhead, paler to the horizon, with clouds; by night deep blue and stars
	void MakeSky()
	{
		if (g_skyDay && g_skyNight) {
			return;
		}
		const int                 Wd = 1024, Hd = 256;
		std::vector<std::uint8_t> day(Wd * Hd * 4), night(Wd * Hd * 4);
		for (int y = 0; y < Hd; ++y) {
			const double v = static_cast<double>(y) / (Hd - 1);  // 0 overhead .. 1 the horizon
			for (int x = 0; x < Wd; ++x) {
				const double u = static_cast<double>(x) / Wd;
				// the clouds on a layer overhead: further off toward the horizon (u round, the distance out)
				const double r = std::tan(std::min(1.45, v * kPi / 2)), cx = std::cos(u * 2 * kPi) * r * 2.2, cy = std::sin(u * 2 * kPi) * r * 2.2;
				const double cl = Smooth(0.48, 0.78, Fbm(cx + 3.1, cy + 1.7)) * (1 - Smooth(0.7, 1.0, v));
				const double top[3] = { 0.27, 0.45, 0.72 }, hor[3] = { 0.70, 0.78, 0.86 };
				auto*        d = &day[(y * Wd + x) * 4];
				for (int k = 0; k < 3; ++k) {
					const double c = Lerp(top[k], hor[k], std::pow(v, 1.6));
					d[k] = static_cast<std::uint8_t>(std::clamp(Lerp(c, 0.95, cl * 0.85) * 255.0, 0.0, 255.0));
				}
				d[3] = 255;
				const double ntop[3] = { 0.02, 0.03, 0.07 }, nhor[3] = { 0.06, 0.08, 0.13 };
				const double star = Hash2(x * 7 + 1, y * 13 + 5) > 0.9975 ? 0.6 + 0.4 * Hash2(x, y) : 0.0;
				auto*        n = &night[(y * Wd + x) * 4];
				for (int k = 0; k < 3; ++k) {
					const double c = Lerp(ntop[k], nhor[k], std::pow(v, 1.4)) + star * (1 - v);
					n[k] = static_cast<std::uint8_t>(std::clamp(c * 255.0, 0.0, 255.0));
				}
				n[3] = 255;
			}
		}
		g_skyDay = Render3D::MakeTexture(Wd, Hd, day);
		g_skyNight = Render3D::MakeTexture(Wd, Hd, night);
	}
	void MakeItems()
	{
		if (!g_items.empty()) {
			return;
		}
		auto* dirt = Scene::Texture("textures\\landscape\\dirt02.dds");
		auto* dirtN = Scene::Texture("textures\\landscape\\dirt02_n.dds");
		{
			Mesh      m;  // the ground: 40 m across, the dirt repeated 18 times
			const int b0 = m.base();
			for (int k = 0; k < 4; ++k) {
				const double x = (k == 1 || k == 2) ? 20 : -20, z = k >= 2 ? 20 : -20;
				m.Vert({ x, -0.002, z }, { 0, 1, 0 }, { 1, 0, 0 }, (x + 20) / 40 * 18, (z + 20) / 40 * 18);
			}
			m.Tri(b0, b0 + 2, b0 + 1);
			m.Tri(b0, b0 + 3, b0 + 2);
			auto it = MeshItem(std::move(m), 1, dirt, dirtN, 0xffffff, 6, 0.0);
			it.shadow = false;
			g_items.push_back(std::move(it));
		}
		MakeSky();
		if (g_skyDay && g_skyNight) {
			Mesh         m;
			const int    rings = 24, segs = 64;
			const double Rd = 34.0;
			const int    b0 = m.base();
			for (int j = 0; j <= rings; ++j) {
				const double el = static_cast<double>(j) / rings * kPi / 2 - 0.08;
				for (int i = 0; i <= segs; ++i) {
					const double az = static_cast<double>(i) / segs * 2 * kPi;
					const V      d{ std::cos(el) * std::cos(az), std::sin(el), std::cos(el) * std::sin(az) };
					m.Vert(kYC + d * Rd, d * -1.0, { -std::sin(az), 0, std::cos(az) }, static_cast<double>(i) / segs, 1.0 - std::max(0.0, el) / (kPi / 2));
				}
			}
			for (int j = 0; j < rings; ++j) {
				for (int i = 0; i < segs; ++i) {
					const int a = b0 + j * (segs + 1) + i, b = a + segs + 1;
					m.Tri(a, b, a + 1);
					m.Tri(b, b + 1, a + 1);
				}
			}
			auto it = MeshItem(std::move(m), 3, g_skyDay, nullptr, 0xffffff, 1, 0.0);
			it.unlit = true;
			it.shadow = false;
			it.lift[3] = 0.0f;
			g_items.push_back(std::move(it));
		}
		if (!dirt || !g_skyDay || !g_skyNight) {
			g_items.clear();  // (the textures aren't there yet: again next frame)
		}
	}
	const std::vector<Render3D::Item>& Items() { return g_items; }

	// the hour the smithy is lit by: the game's own, or always day or always night (the settings)
	double Hour()
	{
		switch (Config::Get().light) {
		case 1: return 13.0;
		case 2: return 23.0;
		default:
			{
				auto* cal = RE::Calendar::GetSingleton();
				return cal ? cal->GetHour() : 12.0;
			}
		}
	}
	double Day()
	{
		const double h = Hour();
		return Smooth(5.0, 8.0, h) * (1.0 - Smooth(17.5, 20.5, h));
	}

	// The place and its light, each frame, by the game's hour: by night the forge's fire throws the shadows, a cold
	// night fill and the dark closing in; by day the sun across the sky and a daylit haze, dawn and dusk between. The
	// lamp is the hot steel's own glow (and a blow's flash)
	void Place(double a_fire, const V* a_glowAt, double a_glow)
	{
		MakeItems();
		Render3D::Frame f;
		f.own = true;
		const double hour = Hour(), day = Day();
		auto         mix = [day](double a, double b) { return static_cast<float>(a + (b - a) * day); };
		const double nightBg[3] = { 0.024, 0.031, 0.043 }, dayBg[3] = { 0.58, 0.66, 0.74 };
		const double nightFog[3] = { Lin(0x06), Lin(0x08), Lin(0x0b) }, dayFog[3] = { 0.30, 0.38, 0.48 };
		for (int k = 0; k < 3; ++k) {
			f.backdrop[k] = mix(nightBg[k], dayBg[k]);
			f.fogColor[k] = mix(nightFog[k], dayFog[k]);
		}
		f.fog = static_cast<float>((0.05 + (0.02 - 0.05) * day) * kS);
		const V      fireDir = (hf::kFire + V{ 0, 0.2, 0.5 } - V{ 0.6, 0.6, 0 }).Normalized();
		const double t = std::clamp((hour - 6.0) / 12.0, 0.0, 1.0) * kPi;
		const V      sunDir = V{ -std::cos(t) * 0.8, 0.45 + 0.4 * std::sin(t), std::sin(t) * 0.6 + 0.35 }.Normalized();
		const V      toKey = (fireDir * (1 - day) + sunDir * day).Normalized();
		const Vec3   kd = DirLab(toKey);
		f.keyDir[0] = static_cast<float>(kd.x), f.keyDir[1] = static_cast<float>(kd.y), f.keyDir[2] = static_cast<float>(kd.z);
		const double flick = 0.92 + 0.08 * std::sin(g_clock * 7.3) * std::sin(g_clock * 3.1 + 1.0);
		const double kk = (0.9 + 0.6 * a_fire) * flick, low = 1.0 - std::abs(std::cos(t)) * 0.45;
		const double fire[3] = { Lin(0xff) * kk, Lin(0x8a) * kk, Lin(0x3c) * kk }, sun[3] = { 1.65 * low, 1.52 * low * low, 1.32 * low * low * low };
		const double nSky[3] = { Lin(0x3a) * 0.9, Lin(0x45) * 0.9, Lin(0x60) * 0.9 }, dSky[3] = { 0.42, 0.5, 0.62 };
		const double nGnd[3] = { Lin(0x1a) * 0.6, Lin(0x12) * 0.6, Lin(0x0c) * 0.6 }, dGnd[3] = { 0.16, 0.13, 0.1 };
		for (int k = 0; k < 3; ++k) {
			f.keyColor[k] = mix(fire[k], sun[k]);
			f.sky[k] = mix(nSky[k], dSky[k]);
			f.ground[k] = mix(nGnd[k], dGnd[k]);
		}
		if (a_glowAt && a_glow > 0.01) {
			const Vec3 l = ToLab(*a_glowAt);
			f.lamp[0] = static_cast<float>(l.x), f.lamp[1] = static_cast<float>(l.y), f.lamp[2] = static_cast<float>(l.z), f.lamp[3] = static_cast<float>(1.6 / kS);
			const double g = a_glow * 0.35;
			f.lampColor[0] = static_cast<float>(1.0 * g), f.lampColor[1] = static_cast<float>(0.36 * g), f.lampColor[2] = static_cast<float>(0.1 * g);
		}
		f.exposure = 1.1f;
		Scene::SetPlace(f);
		for (auto& it : g_items) {
			if (it.unlit) {
				// the day's sky by day (dimmer and warmer toward dawn and dusk), the night's by night
				const bool d = day >= 0.35;
				it.diffuse = d ? g_skyDay : g_skyNight;
				const double k = d ? Smooth(0.35, 1.0, day) : 1.0;
				it.tint[0] = static_cast<float>(d ? 0.55 + 0.45 * k : 1.0);
				it.tint[1] = static_cast<float>(d ? 0.42 + 0.58 * k : 1.0);
				it.tint[2] = static_cast<float>(d ? 0.36 + 0.64 * k : 1.0);
			}
		}
		Scene::SetFire(ToLab(hf::kFire), static_cast<float>(0.4 + 0.6 * a_fire));
		const float fk = static_cast<float>((1.0 - 0.5 * day) * (0.8 + 0.7 * a_fire) * flick);
		Scene::SetFireColor(1.2f * fk, 0.32f * fk, 0.07f * fk, static_cast<float>(6.0 / kS));
	}

	// the forge's fire: flames licking over the coals (taller with the bellows), a glow, embers rising
	void Fire(std::vector<Render3D::Sprite>& a_out, double a_fire)
	{
		const Vec3 bed = ToLab(V{ -0.15, 0.84, -2.35 });
		const double tall = 1.0 + 0.6 * a_fire;
		for (int i = 0; i < 9; ++i) {
			Render3D::Sprite s;
			const double a = i * 0.9, r = 0.16 / kS * (i % 3) / 2.0;
			s.pos[0] = static_cast<float>(bed.x + std::cos(a) * r), s.pos[1] = static_cast<float>(bed.y + std::sin(a) * r * 0.8), s.pos[2] = static_cast<float>(bed.z);
			s.size = static_cast<float>(0.12 / kS * tall);
			s.stretch = static_cast<float>(1.6 * tall);
			s.color[0] = 1.0f, s.color[1] = 0.8f, s.color[2] = 0.6f, s.color[3] = static_cast<float>(0.75 + 0.25 * a_fire);
			s.kind = Render3D::Sprite::Kind::Flame;
			s.seed = static_cast<float>(i * 1.7);
			a_out.push_back(s);
		}
		Render3D::Sprite g;
		g.pos[0] = static_cast<float>(bed.x), g.pos[1] = static_cast<float>(bed.y), g.pos[2] = static_cast<float>(bed.z + 0.1 / kS);
		g.size = static_cast<float>(0.9 / kS);
		g.color[0] = 1.0f, g.color[1] = 0.45f, g.color[2] = 0.15f, g.color[3] = static_cast<float>(0.45 + 0.3 * a_fire);
		g.kind = Render3D::Sprite::Kind::Glow;
		a_out.push_back(g);
		for (int i = 0; i < 12; ++i) {  // embers drifting up out of it
			const double ph = std::fmod(g_clock * (0.35 + 0.3 * a_fire) + i * 0.137, 1.0);
			Render3D::Sprite e;
			e.pos[0] = static_cast<float>(bed.x + std::sin(i * 2.3 + g_clock) * 0.15 / kS);
			e.pos[1] = static_cast<float>(bed.y + std::cos(i * 1.7) * 0.12 / kS);
			e.pos[2] = static_cast<float>(bed.z + ph * 1.1 / kS);
			e.size = static_cast<float>(0.006 / kS);
			e.color[0] = 1.0f, e.color[1] = 0.5f, e.color[2] = 0.12f, e.color[3] = static_cast<float>(1.0 - ph);
			e.kind = Render3D::Sprite::Kind::Ember;
			a_out.push_back(e);
		}
	}
}
