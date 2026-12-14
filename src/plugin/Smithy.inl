// Hearthforge - forge by hand at Skyrim's forge.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
//
// The smithy, as the preview's: the game's own blacksmith meshes (the forge with its bellows, the anvil, the horse
// trough and its water), laid out as the game's forge marker lays them, Whiterun's own city walls round a dirt yard, the
// sky by the game's hour, the forge's own fire. The game's meshes and textures; the floor and the sky made here. The
// bellows' handle rests on the ground (it hung in the air), its rope run down to it.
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
	// The game's own blacksmith meshes, each where the game's forge marker lays it out (its own space is the lab's: the
	// preview's layout): the forge (its fire, the bellows' frame, pulleys and rope), the anvil, the horse trough
	constexpr const char* kForge = "clutter\\blacksmith\\blacksmithforge01\\blacksmithforge01.nif";
	constexpr const char* kAnvil = "clutter\\blacksmith\\blacksmithanvil01.nif";
	constexpr const char* kTrough = "clutter\\horsetrough\\horsetrough01.nif";
	// the bellows' bag, at rest: the forge's own is skinned and stands open as loaded (taller than the board on it, until its
	// animation poses it), so the game's forge marker's, which holds it closed under the board, as the preview drew it
	constexpr const char* kMarker = "furniture\\blacksmithforgemarker.nif";
	struct Layout
	{
		double yawDeg;
		Vec3   at;  // game units
		Quat   Q() const { return Quat::FromAxisAngle({ 0, 0, 1 }, yawDeg * kPi / 180.0); }
		Vec3   Apply(const Vec3& a_p) const  // its own space to the lab's
		{
			const double c = std::cos(yawDeg * kPi / 180.0), s = std::sin(yawDeg * kPi / 180.0);
			return { at.x + c * a_p.x - s * a_p.y, at.y + s * a_p.x + c * a_p.y, at.z + a_p.z };
		}
		Vec3 Turn(const Vec3& a_d) const
		{
			const double c = std::cos(yawDeg * kPi / 180.0), s = std::sin(yawDeg * kPi / 180.0);
			return { c * a_d.x - s * a_d.y, s * a_d.x + c * a_d.y, a_d.z };
		}
	};
	const Layout     kForgeAt{ -130.0, { -12.119, 170.581, 0.0 } };
	const Layout     kAnvilAt{ 115.0, { 77.836, 13.539, 0.0 } };
	constexpr double kAnvilHeight = 59.25;  // the game's own anvil, its base to its face (units): the sim's anvil face is there
	const Layout     kTroughAt{ 30.0, { 94.287, -39.32, 0.0 } };
	constexpr double kWaterRaise = 0.104;  // metres: the trough's water up from its mesh's (16.5 units, 0.236 m) to 0.34, as the sim has it (the rim's at 0.43)
	constexpr double kRopeDrop = 1.391;    // the rope's end, run down from where it hangs (1.39 m up) to the handle on the ground
	constexpr double kHandleDrop = 1.333;  // the bellows handle (in the forge's mesh it hangs at 1.34 m), lowered to the ground
	const V          kYC{ 0.25, 0, -1.2 };  // the courtyard: one wall length a side, the smithy in the middle
	constexpr double kYR = 7.31, kYH = 0.1;

	struct Props
	{
		Scene::Id              forge = -1, anvil = -1, trough = -1, bag = -1, top = -1, handle = -1, rope = -1, water = -1;
		double                 drift[2]{};  // the water's ripples drifting
		std::vector<Scene::Id> yard;
		bool                   ropeDone = false;
		bool                   anvilFit = false;  // a replacer's anvil brought to the game's own anvil's height (its face where the work lies)
		std::vector<Scene::MorphPart> ropeBase;
		// the forge's own animation (its fire): idle, and with the bellows worked
		RE::NiControllerSequence* idle = nullptr;
		RE::NiControllerSequence* playing = nullptr;
		bool                      seqLooked = false;
		double                    scroll = 0.0;
	} g_s;

	void BuildSky();

	Scene::Id Piece(const char* a_model, const Layout& a_at, std::vector<std::string> a_hide)
	{
		const auto id = Scene::Add(a_model);
		if (id >= 0) {
			if (!a_hide.empty()) {
				Scene::HideShapes(id, std::move(a_hide));
			}
			Scene::Place(id, a_at.at, a_at.Q(), 1.0f);
		} else {
			spdlog::warn("The game's mesh {} didn't load: the smithy is without it", a_model);
		}
		return id;
	}
	Scene::Id Part(const char* a_model, const Layout& a_at, std::initializer_list<const char*> a_keep)
	{
		const auto id = Scene::Add(a_model);
		if (id >= 0) {
			Scene::KeepShapes(id, std::vector<std::string>(a_keep.begin(), a_keep.end()));
			Scene::Place(id, a_at.at, a_at.Q(), 1.0f);
		}
		return id;
	}

	void Build()
	{
		g_s = {};
		// the forge: its fire drawn as the game draws it (flames, glow, the embers on the coals), animated by its own
		// animation; not its trigger, its heat haze, its soot shell (an untextured shade) or its two glow cards (flat, and off
		// the fire's middle). Its bellows' bag, the board on it and the handle move (pieces of their own), and the rope's end
		// runs down to the handle
		g_s.forge = Piece(kForge, kForgeAt, { "trigger", "warp", "shading", "glow", "bellows:6", "l_accessories02:6", "l2_handle", "l2_rope" });
		if (g_s.forge >= 0) {
			Scene::LookOf(g_s.forge).gameFx = true;
		}
		// (a forge replacer's mesh without the game's own bellows parts, by name: its bellows left as it has them, still, rather
		// than the game's own bag and rope put beside its own)
		bool vanillaBellows = g_s.forge >= 0;
		if (g_s.forge >= 0) {
			const auto names = Scene::ShapeNames(g_s.forge);
			for (const char* want : { "bellows:6", "l_accessories02:6", "l2_handle", "l2_rope" }) {
				if (std::none_of(names.begin(), names.end(), [&](const std::string& n) { return n.find(want) != std::string::npos; })) {
					vanillaBellows = false;
				}
			}
			if (!vanillaBellows) {
				spdlog::info("The forge's mesh is a replacer's (no {}): its bellows are left as its own, still", "bellows:6 / l2_handle / l2_rope");
			}
		}
		if (vanillaBellows) {
			g_s.bag = Part(kMarker, Layout{ 0.0, { 0, 0, 0 } }, { "bellows:6" });
			g_s.top = Part(kForge, kForgeAt, { "l_accessories02:6" });
			g_s.handle = Part(kForge, kForgeAt, { "l2_handle" });
			g_s.rope = Part(kForge, kForgeAt, { "l2_rope" });
		} else {
			g_s.bag = g_s.top = g_s.handle = g_s.rope = -1;
		}
		g_s.anvil = Piece(kAnvil, kAnvilAt, {});
		// the trough, and its own water drawn as the preview's water: dark, nearly clear, its ripples drifting
		g_s.trough = Piece(kTrough, kTroughAt, { "water" });
		// (its water raised 10 cm from where the mesh has it, toward the rim: a head goes all the way under)
		Layout wat = kTroughAt;
		wat.at.z += kWaterRaise / 0.0142875;
		g_s.water = Part(kTrough, wat, { "water" });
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
		BuildSky();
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
		if (!lk.waterNormal) {  // (the trough's water has no textures of its own: the game's water ripples, as the preview's)
			lk.waterNormal = Scene::Texture("textures\\effects\\fxwatertileflat_n.dds");
		}
		lk.uv[2] = static_cast<float>(g_s.drift[0]), lk.uv[3] = static_cast<float>(g_s.drift[1]);
		lk.normalScale = static_cast<float>(0.25 + (a_under ? 0.6 * std::clamp(a_heat * 4, 0.0, 1.0) : 0.0) + std::abs(a_moved) * 8);
	}

	// The forge's fire, as its own mesh animates it: its two animations (idle, and the bellows worked) played on a loop
	// and mixed by the bellows, read for the fire's shapes (their textures' scroll, their fade, the embers' colour); the
	// game's own interpolators give the values. Brightened by the bellows as the preview's (flickering). A mesh without
	// them (a replacer): its fire scrolled by its textures' names, as the preview's
	void FireLook(double a_dt, double a_fire)
	{
		if (g_s.forge < 0) {
			return;
		}
		auto& lk = Scene::LookOf(g_s.forge);
		const double flick = 0.9 + 0.1 * std::sin(g_clock * 13.1) * std::sin(g_clock * 7.3);
		lk.fxBoost[0] = static_cast<float>((0.8 + 0.8 * a_fire) * flick);
		lk.fxBoost[1] = static_cast<float>((0.75 + 0.55 * a_fire) * flick);
		for (int k = 0; k < 3; ++k) {  // (a glow-mapped hot iron, if the mesh has one: the preview's coals)
			const double c[3] = { 1.0, 0.38, 0.1 };
			lk.glowColor[k] = static_cast<float>(c[k] * 1.2 * (0.9 + 1.4 * a_fire) * flick);
		}
		g_s.scroll += a_dt * (1 + a_fire);
		lk.fxScroll = static_cast<float>(g_s.scroll);
		auto* root = Scene::Model(g_s.forge);
		if (!root) {
			return;
		}
		if (!g_s.seqLooked) {
			g_s.seqLooked = true;
			for (auto* c = root->GetControllers(); c; c = c->next.get()) {
				if (auto* m = netimmerse_cast<RE::NiControllerManager*>(c)) {
					g_s.idle = m->GetSequenceByName("AmIdle");
					g_s.playing = m->GetSequenceByName("Playing");
				}
			}
			spdlog::info("The forge's own animation: {}{}", g_s.idle ? "idle" : "no idle", g_s.playing ? ", worked" : ", no worked");
		}
		struct Val
		{
			float u = NAN, v = NAN, a = NAN, rgb[3]{ NAN, NAN, NAN };
		};
		std::unordered_map<std::string, Val> got[2];
		const RE::NiControllerSequence* seqs[2] = { g_s.idle, g_s.playing };
		for (int s = 0; s < 2; ++s) {
			const auto* q = seqs[s];
			if (!q) {
				continue;
			}
			const float b = q->beginKeyTime, e = q->endKeyTime, len = e - b > 0.01f ? e - b : 4.0f;
			const float t = b + static_cast<float>(std::fmod(g_clock, static_cast<double>(len)));
			const std::size_t n = (std::min)(static_cast<std::size_t>(q->arraySize), std::size_t{ 256 });
			for (std::size_t i = 0; i < n; ++i) {
				const auto& tag = q->idTagArray[i];
				auto*       ip = q->interpArray[i].interpolator.get();
				const char* ct = tag.ctlrType.c_str();
				const char* on = tag.avObjectName.c_str();
				if (!ip || !ct || !on || !*on) {
					continue;
				}
				std::string nm = on;
				std::transform(nm.begin(), nm.end(), nm.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
				auto* target = root->GetObjectByName(RE::BSFixedString(on));
				if (std::strcmp(ct, "BSEffectShaderPropertyFloatController") == 0 && ip->IsFloatValueSupported()) {
					float v = 0.0f;
					if (!ip->Update5(t, target, v)) {
						continue;
					}
					const int var = tag.ctlrID.c_str() ? std::atoi(tag.ctlrID.c_str()) : -1;
					auto&     o = got[s][nm];
					if (var == 5) {
						o.a = v;  // its alpha
					} else if (var == 6) {
						o.u = v;  // its texture across
					} else if (var == 8) {
						o.v = v;  // and along
					}
				} else if (std::strcmp(ct, "BSEffectShaderPropertyColorController") == 0 && ip->IsPoint3ValueSupported()) {
					RE::NiPoint3 c;
					if (ip->Update3(t, target, c)) {
						auto& o = got[s][nm];
						o.rgb[0] = c.x, o.rgb[1] = c.y, o.rgb[2] = c.z;
					}
				}
			}
		}
		// mixed by the bellows: idle, more of the worked one as they're worked
		const float w = static_cast<float>(std::clamp(a_fire, 0.0, 1.0));
		auto mixf = [w](float a, float b) { return std::isnan(a) ? b : std::isnan(b) ? a : a + (b - a) * w; };
		lk.anims.clear();
		std::set<std::string> names;
		for (const auto& g : got) {
			for (const auto& [k, v] : g) {
				names.insert(k);
			}
		}
		for (const auto& nm : names) {
			const Val a = got[0].count(nm) ? got[0].at(nm) : Val{}, b = got[1].count(nm) ? got[1].at(nm) : Val{};
			Scene::Look::ShapeAnim sa;
			sa.shape = nm;
			// (a texture's scroll isn't mixed: from 0.9 to 0.1 halfway would run it backwards; the idle's own)
			sa.uOff = std::isnan(a.u) ? b.u : a.u;
			sa.vOff = std::isnan(a.v) ? b.v : a.v;
			sa.alpha = mixf(a.a, b.a);
			for (int k = 0; k < 3; ++k) {
				sa.rgb[k] = mixf(a.rgb[k], b.rgb[k]);
			}
			lk.anims.push_back(std::move(sa));
		}
	}

	// the bellows while it's worked: the bag squeezed down, the board on it lowered with it; the handle on the ground, the
	// rope run down to it
	void Animate(double a_pump)
	{
		const Quat fq = kForgeAt.Q();
		// a replacer's anvil (another height than the game's own 59.25): scaled to it, so its face is where the work lies
		if (!g_s.anvilFit && g_s.anvil >= 0) {
			Vec3 lo, hi;
			if (Scene::Bounds(g_s.anvil, lo, hi)) {
				g_s.anvilFit = true;
				const double h = hi.z - lo.z;
				if (h > 1 && std::abs(h - kAnvilHeight) > 0.5) {
					const double s = kAnvilHeight / h;
					Scene::Place(g_s.anvil, kAnvilAt.at + Vec3{ 0, 0, -lo.z * s }, kAnvilAt.Q(), static_cast<float>(s));
					spdlog::info("The anvil's mesh is a replacer's ({:.1f} high, the game's is {:.1f}): scaled by {:.2f} to fit", h, kAnvilHeight, s);
				}
			}
		}
		if (g_s.bag >= 0) {
			// squeezed down from the ground up (its base stays on the ground), its top going down with the board on it
			const double k = 1.0 - 0.233 * a_pump;
			Scene::Place(g_s.bag, {}, Quat{}, 1.0f);  // (the marker's own space is the lab's)
			Scene::StretchWorld(g_s.bag, 1.0f, 1.0f, static_cast<float>(k));
		}
		if (g_s.top >= 0) {
			Scene::Place(g_s.top, kForgeAt.at + Vec3{ 0, 0, -0.42 * 0.35 * a_pump / kS }, fq, 1.0f);
		}
		if (g_s.handle >= 0) {
			Scene::Place(g_s.handle, kForgeAt.at + Vec3{ 0, 0, -kHandleDrop / kS }, fq, 1.0f);
		}
		if (g_s.rope >= 0) {
			if (!g_s.ropeDone && Scene::MorphBase(g_s.rope, g_s.ropeBase)) {
				g_s.ropeDone = true;
			}
			if (g_s.ropeDone) {
				// the bottom ring of its hanging length, by the handle, run down with it (drawn where the forge lays it)
				std::vector<Scene::MorphDraw> d(g_s.ropeBase.size());
				for (std::size_t k = 0; k < g_s.ropeBase.size(); ++k) {
					const auto& b = g_s.ropeBase[k];
					d[k].pos.resize(b.pos.size());
					d[k].nrm.resize(b.nrm.size());
					for (std::size_t v = 0; v + 2 < b.pos.size(); v += 3) {
						Vec3         p = kForgeAt.Apply({ b.pos[v], b.pos[v + 1], b.pos[v + 2] });
						const double wx = p.x * kS, wy = p.z * kS, wz = -p.y * kS;
						if (wy < 1.5 && std::hypot(wx + 0.53, wz + 0.35) < 0.08) {
							p.z -= kRopeDrop / kS;
						}
						d[k].pos[v] = static_cast<float>(p.x), d[k].pos[v + 1] = static_cast<float>(p.y), d[k].pos[v + 2] = static_cast<float>(p.z);
					}
					for (std::size_t v = 0; v + 2 < b.nrm.size(); v += 3) {
						const Vec3 n = kForgeAt.Turn({ b.nrm[v], b.nrm[v + 1], b.nrm[v + 2] });
						d[k].nrm[v] = static_cast<float>(n.x), d[k].nrm[v + 1] = static_cast<float>(n.y), d[k].nrm[v + 2] = static_cast<float>(n.z);
					}
				}
				const double c = std::cos(kForgeAt.yawDeg * kPi / 180.0), s = std::sin(kForgeAt.yawDeg * kPi / 180.0);
				const float  rot[9] = { static_cast<float>(c), static_cast<float>(-s), 0, static_cast<float>(s), static_cast<float>(c), 0, 0, 0, 1 };
				Scene::SetMorph(g_s.rope, d, rot);
			}
		}
	}

	// ---------------------------------------------------------------- the floor and the sky
	std::vector<Render3D::Item> g_items;
	void MakeItems()
	{
		if (!g_items.empty()) {
			return;
		}
		auto* dirt = Scene::Texture("textures\\landscape\\dirt02.dds");
		auto* dirtN = Scene::Texture("textures\\landscape\\dirt02_n.dds");
		if (!dirt) {
			return;  // (the textures aren't there yet: again next frame)
		}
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

	// The sky, as the preview's: the game's own atmosphere dome (coloured by the hour), its stars and galaxy, three of
	// its cloud layers (drifting), its sun and its two moons, all round the eye wherever it is. (The game gives these
	// meshes their textures by its weather; the preview's, the same, are given here.) 34 m round, the sizes as the
	// preview's at its 60
	constexpr double kSkyR = 34.0;
	struct SkyPieces
	{
		Scene::Id dome = -1, stars = -1, galaxy = -1;
		Scene::Id clouds[3]{ -1, -1, -1 };
		double    cloudOff[3]{};
		double    showLight = 0.0;
	} g_sky;
	const char* const kCloudShape[3] = { "07_cddome_horizon", "09_cdtop", "14_cdlower" };
	const char* const kCloudTex[3] = { "textures\\sky\\skyrimcloudshorizon01.dds", "textures\\sky\\skyrimcloudsupper01.dds", "textures\\sky\\skyrimcloudslower01.dds" };
	constexpr double  kCloudSpeed[3] = { 0.0016, 0.001, 0.0022 };
	Scene::Id SkyPiece(const char* a_model, std::vector<std::string> a_keep, int a_kind, int a_order)
	{
		const auto id = Scene::Add(a_model);
		if (id < 0) {
			spdlog::warn("The game's sky mesh {} didn't load: the sky is without it", a_model);
			return id;
		}
		if (!a_keep.empty()) {
			Scene::KeepShapes(id, std::move(a_keep));
		}
		auto& lk = Scene::LookOf(id);
		lk.sky = a_kind;
		lk.skyOrder = a_order;
		lk.occludes = false;
		lk.shadow = false;
		Scene::Place(id, {}, Quat{}, 1.0f);
		return id;
	}
	void BuildSky()
	{
		g_sky = {};
		g_sky.dome = SkyPiece("sky\\atmosphere.nif", {}, 1, -20);
		g_sky.stars = SkyPiece("sky\\stars.nif", { "skyrimstars" }, 3, -19);
		g_sky.galaxy = SkyPiece("sky\\stars.nif", { "skyrimgalaxy" }, 3, -19);
		for (int k = 0; k < 3; ++k) {
			g_sky.clouds[k] = SkyPiece("sky\\clouds.nif", { kCloudShape[k] }, 2, -18 + k);
		}
	}

	// ---------------------------------------------------------------- the hour and the light, as the preview's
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
	struct C3
	{
		double r = 0, g = 0, b = 0;
		C3     operator*(double k) const { return { r * k, g * k, b * k }; }
		C3     operator+(const C3& o) const { return { r + o.r, g + o.g, b + o.b }; }
	};
	double SrgbToLin(double c) { return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); }
	double LinToSrgb(double c) { return c <= 0.0031308 ? c * 12.92 : 1.055 * std::pow(c, 1.0 / 2.4) - 0.055; }
	C3     Rgb(double r, double g, double b) { return { SrgbToLin(r), SrgbToLin(g), SrgbToLin(b) }; }  // three's setRGB(.., SRGB)
	C3     Hex(int h) { return Rgb(((h >> 16) & 255) / 255.0, ((h >> 8) & 255) / 255.0, (h & 255) / 255.0); }
	C3     Mix(const C3& a, const C3& b, double t) { return { a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t }; }
	void   Put(float* a_out, const C3& c, double k = 1.0)
	{
		a_out[0] = static_cast<float>(c.r * k), a_out[1] = static_cast<float>(c.g * k), a_out[2] = static_cast<float>(c.b * k);
	}
	void PutV(float* a_out, const Vec3& v) { a_out[0] = static_cast<float>(v.x), a_out[1] = static_cast<float>(v.y), a_out[2] = static_cast<float>(v.z); }
	double SStep(double a, double b, double x) { return Smooth(a, b, x); }

	// a sprite of the sky (the sun, its glare, a moon), facing the eye: a square of the game's texture
	Render3D::Item SkySprite(std::uint64_t a_key, const char* a_tex, const V& a_at, const V& a_right, const V& a_up, double a_size, const C3& a_col, double a_alpha, bool a_add)
	{
		Mesh       m;
		const int  b0 = m.base();
		const double h = a_size * 0.5;
		const V    n = a_right.Cross(a_up);
		m.Vert(a_at - a_right * h + a_up * h, n, a_right, 0, 0);
		m.Vert(a_at + a_right * h + a_up * h, n, a_right, 1, 0);
		m.Vert(a_at + a_right * h - a_up * h, n, a_right, 1, 1);
		m.Vert(a_at - a_right * h - a_up * h, n, a_right, 0, 1);
		m.Tri(b0, b0 + 1, b0 + 2);
		m.Tri(b0, b0 + 2, b0 + 3);
		auto it = MeshItem(std::move(m), a_key, Scene::Texture(a_tex), nullptr, 0xffffff, 1, 0.0);
		it.gameFx = a_add ? 1 : 2;
		it.order = -15;
		it.noVertexColour = true;
		Put(it.fxA, a_col);
		it.fxA[3] = static_cast<float>(a_alpha);
		it.fxB[0] = 1.0f;
		it.blend = true;
		it.shadow = false;
		return it;
	}

	std::vector<Render3D::Item> g_frameItems;
	const std::vector<Render3D::Item>& Items() { return g_frameItems; }

	// The place and its light, each frame, by the hour, as the preview's: the sky's colours, the sun across it and the
	// moons, the fog; three's lights (a hemisphere, the sky all round, the sun and its shadows, the moon, the fire's
	// point light and its spotlight with shadows, the lantern, the hot steel's glow, a blow's flash, the light the
	// finished piece is shown by), their intensity over pi (three's on a Lambert surface)
	void Place(const hf::Forge& a_w, double a_dt)
	{
		MakeItems();
		constexpr double kInvPi = 1.0 / 3.14159265358979;
		const double h = Hour();
		const double ph = 2 * kPi * (h - 6.25) / 24, e = std::sin(ph);  // the sun's height: up at 6:15, highest at 12:15, down at 18:15
		const V      s0 = V{ -std::cos(ph), 0, -std::sin(ph) - 0.45 }.Normalized();
		const V      sunDir = (s0 * std::cos(e * 1.08) + V{ 0, std::sin(e * 1.08), 0 }).Normalized();
		const double day = SStep(-0.06, 0.32, e), dusk = std::exp(-std::pow(e / 0.17, 2)), night = 1 - SStep(-0.24, 0.0, e);
		const C3     topDay = Rgb(.27, .45, .72), horDay = Rgb(.70, .78, .86), topDusk = Rgb(.22, .22, .40), horDusk = Rgb(.98, .55, .28);
		const C3     topNight = Rgb(.012, .018, .04), horNight = Rgb(.04, .055, .09), sunHi = Rgb(1, .95, .86), sunLo = Rgb(1, .58, .3);
		const C3     cloudDay = Rgb(.95, .95, .97), cloudDusk = Rgb(1, .66, .5), cloudNight = Rgb(.07, .08, .11);
		const C3     gndDay = Rgb(.42, .35, .28), gndNight = Rgb(.07, .05, .04), hemiNight = Hex(0x3a4560), hemiDay = Rgb(.62, .72, .86);
		const C3     top = Mix(Mix(topNight, topDay, day), topDusk, dusk * 0.45), hor = Mix(Mix(horNight, horDay, day), horDusk, dusk * 0.8);
		const C3     sunC = Mix(sunLo, sunHi, SStep(0.05, 0.45, e)) * SStep(-0.1, 0.05, e);
		const double fire = a_w.fire(), flick = 0.9 + 0.1 * std::sin(g_clock * 13.1) * std::sin(g_clock * 7.3);

		Render3D::Frame f;
		f.own = true;
		const C3 bg = hor;
		f.backdrop[0] = static_cast<float>(LinToSrgb(bg.r)), f.backdrop[1] = static_cast<float>(LinToSrgb(bg.g)), f.backdrop[2] = static_cast<float>(LinToSrgb(bg.b));
		Put(f.fogColor, Mix(hor, top, 0.4) * 0.7);
		f.fog = static_cast<float>((0.06 + (0.018 - 0.06) * day) * (1 - 0.35 * dusk) * kS);  // (per metre, to per unit)
		// the sun: the key light, its shadows
		const Vec3 sd = DirLab(sunDir).Normalized();
		PutV(f.keyDir, sd);
		Put(f.keyColor, sunC, 2.8 * SStep(-0.02, 0.2, e) * kInvPi);
		// the hemisphere
		const double hemiI = 0.5 + (1.15 - 0.5) * day;
		Put(f.sky, Mix(Mix(hemiNight, hemiDay, day), horDusk, dusk * 0.25), hemiI * kInvPi);
		Put(f.ground, Mix(gndNight, gndDay, day), hemiI * kInvPi);
		auto& L = f.lights;
		L.on = true;
		L.unitM = static_cast<float>(kS);
		// the moon
		const V md = V{ 0.35, 0.62, -1 }.Normalized(), sdm = V{ -0.55, 0.5, -1 }.Normalized();
		PutV(L.moonDir, DirLab(md).Normalized());
		Put(L.moonColor, Hex(0x7d93c6), 0.32 * night * kInvPi);
		// points: the fire, the lantern, the hot steel, a blow's flash, the light the finished piece is shown by
		auto point = [&](const V& a_at, const C3& a_c, double a_i, double a_soft = 0.1) {
			if (L.points >= 6 || a_i <= 0.0) {
				return;
			}
			PutV(L.point[L.points], ToLab(a_at));
			Put(L.pointColor[L.points], a_c, a_i * kInvPi);
			L.pointSoft[L.points] = static_cast<float>(a_soft);
			++L.points;
		};
		point(hf::kFire, Hex(0xff7a2c), (4 + 5 * fire) * flick);
		point({ 0.5, 1.9, 0.6 }, Hex(0xffc78f), 2.4 + (0.7 - 2.4) * day);
		V            glowAt;
		const double glow = a_w.phase() == hf::Phase::Ask ? 0.0 : a_w.workGlow(glowAt);
		// (the hot steel's glow and a blow's flash lie on the anvil's face: soft up close, a warm wash, not a white spot)
		point(glowAt, Hex(0xff8a3a), glow, 0.45);
		point(a_w.flashAt(), Hex(0xffc070), a_w.flashLight(), 0.45);
		g_sky.showLight += ((a_w.phase() == hf::Phase::Result ? 2.2 : 0.0) - g_sky.showLight) * (1 - std::exp(-a_dt * 3));
		point(a_w.camPos() + V{ 0.35, 0.45, 0.1 }, Hex(0xffd2a0), g_sky.showLight);
		// the fire's spotlight, its shadows
		L.spot = true;
		PutV(L.spotPos, ToLab(hf::kFire + V{ 0.1, 0.5, 0.2 }));
		PutV(L.spotAt, ToLab(V{ 0.8, 0.5, 0.4 }));
		Put(L.spotColor, Hex(0xff8a3c), (18 + 14 * fire) * flick * kInvPi);
		L.spotAngle = 0.75f, L.spotPenumbra = 0.7f;
		L.spotNear = static_cast<float>(0.3 / kS), L.spotFar = static_cast<float>(8.0 / kS);
		// the environment, and the sky's dome
		Put(L.envTop, top), Put(L.envHor, hor), Put(L.envGround, Mix(gndNight, gndDay, day) * 0.6), Put(L.envSun, sunC * 4.0);
		L.envIntensity = static_cast<float>(0.75 + 0.25 * day);
		Put(L.skyTop, top), Put(L.skyHorizon, hor), Put(L.skySun, sunC);
		f.exposure = 1.05f;
		Scene::SetPlace(f);
		Scene::SetFire(ToLab(hf::kFire), static_cast<float>(0.4 + 0.6 * fire));

		// the sky round the eye
		const V      eye = a_w.camPos();
		const Vec3   eyeL = ToLab(eye);
		const double ru = kSkyR / kS;
		auto at = [&](Scene::Id a_id, double a_scale) {
			if (a_id >= 0) {
				Scene::Place(a_id, eyeL, Quat{}, static_cast<float>(a_scale));
			}
		};
		at(g_sky.dome, ru / 500.0);
		for (const auto id : { g_sky.stars, g_sky.galaxy }) {
			at(id, 0.97 * ru / 16.0);
			if (id >= 0) {
				auto& lk = Scene::LookOf(id);
				if (!lk.skin) {
					lk.skin = Scene::Texture(id == g_sky.stars ? "textures\\sky\\skystars.dds" : "textures\\sky\\skyrimgalaxy.dds");
				}
				lk.skyColour[0] = lk.skyColour[1] = lk.skyColour[2] = 1.0f;
				lk.skyColour[3] = static_cast<float>(night * (id == g_sky.galaxy ? 0.7 : 1.0));
			}
		}
		const C3     cloudTint = Mix(Mix(cloudNight, cloudDay, day), cloudDusk, dusk * 0.7);
		const double cloudA = 0.55 + (0.85 - 0.55) * day;
		for (int k = 0; k < 3; ++k) {
			const auto id = g_sky.clouds[k];
			at(id, ru * (0.9 - k * 0.02) / 500.0);
			if (id >= 0) {
				auto& lk = Scene::LookOf(id);
				if (!lk.skin) {
					lk.skin = Scene::Texture(kCloudTex[k]);
				}
				g_sky.cloudOff[k] += a_dt * kCloudSpeed[k];
				lk.uv[2] = static_cast<float>(g_sky.cloudOff[k]);
				Put(lk.skyColour, cloudTint);
				lk.skyColour[3] = static_cast<float>(cloudA);
			}
		}
		// the sun, its glare and the moons: facing the eye, at 0.86 of the sky's reach
		g_frameItems = g_items;
		const V fwd = (a_w.camLook() - eye).Normalized(), right = fwd.Cross(V{ 0, 1, 0 }).Normalized(), up = right.Cross(fwd);
		const double k = kSkyR / 60.0, reach = kSkyR * 0.86;
		auto sprite = [&](std::uint64_t a_key, const char* a_tex, const V& a_dir, double a_size, const C3& a_c, double a_a, bool a_add) {
			if (a_a > 0.003) {
				g_frameItems.push_back(SkySprite(a_key, a_tex, eye + a_dir * reach, right, up, a_size * k, a_c, a_a, a_add));
			}
		};
		sprite(10, "textures\\sky\\sun.dds", sunDir, 6, sunC * 1.2, SStep(-0.08, 0.02, e), true);
		sprite(11, "textures\\sky\\sunglare.dds", sunDir, 20, sunC, 0.55 * SStep(-0.05, 0.1, e), true);
		const double moonA = SStep(0.1, 0.7, night) * 0.95;
		sprite(12, "textures\\sky\\masser_full.dds", md, 11, Rgb(1, 1, 1), moonA, false);
		sprite(13, "textures\\sky\\secunda_full.dds", sdm, 3.4, Rgb(1, 1, 1), moonA, false);
	}

}
