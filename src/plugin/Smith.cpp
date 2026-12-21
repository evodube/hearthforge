// Hearthforge - forge by hand at Skyrim's forge.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
#include "Smith.h"

#include "../sim/Detect.h"
#include "../sim/Forge.h"
#include "Audio.h"
#include "Config.h"
#include "GameSound.h"
#include "Lang.h"
#include "Named.h"
#include "Overlay.h"
#include "Render3D.h"
#include "Scene.h"
#include "SteamOverlay.h"
#include "Ui.h"

namespace Smith
{
	namespace
	{
		using namespace Ui;
		using hb::Quat;
		using hb::Vec3;
		using hf::V;

		constexpr double kPi = 3.14159265358979323846;
		double           Clamp(double v, double a = 0.0, double b = 1.0) { return v < a ? a : (v > b ? b : v); }
		double           Lerp(double a, double b, double t) { return a + (b - a) * t; }
		double           Smooth(double a, double b, double x)
		{
			const double t = Clamp((x - a) / (b - a));
			return t * t * (3 - 2 * t);
		}
		double Lin(int a_c) { return std::pow(a_c / 255.0, 2.2); }
		std::mt19937 g_rng{ 7 };
		double       Rnd(double a = 0, double b = 1) { return std::uniform_real_distribution<double>(a, b)(g_rng); }
		double       g_clock = 0.0;

		// ---------------------------------------------------------------- the preview's world and the lab's
		// The preview's world is the forge marker's own space turned y up, in metres; the lab is the game's (z up, game
		// units) with the marker at its origin
		constexpr double kS = hf::kUnit;
		Vec3             ToLab(const V& w) { return { w.x / kS, -w.z / kS, w.y / kS }; }
		Vec3             DirLab(const V& d) { return { d.x, -d.z, d.y }; }
		const Quat       kQC{ 0.70710678118654752, -0.70710678118654752, 0.0, 0.0 };  // a mesh's own axes (z up) to the preview's (y up)
		const Quat       kQA{ 0.70710678118654752, 0.70710678118654752, 0.0, 0.0 };   // the preview's to the lab's
		Quat             LabQ(const hf::Q& q) { return kQA * Quat{ q.w, q.x, q.y, q.z } * kQC; }
		const hf::M3     kA = hf::M3::Rows({ 1, 0, 0 }, { 0, 0, -1 }, { 0, 1, 0 });  // the preview's axes to the lab's

		// ---------------------------------------------------------------- the colours: the interface style's (SmithUi.inl's
		// ApplyStyle sets them each frame; these are the Forged style's, the preview's)
		ImU32 kInkC = IM_COL32(235, 229, 214, 255), kDimC = IM_COL32(166, 159, 143, 255), kEmber = IM_COL32(255, 179, 90, 255), kOk = IM_COL32(159, 211, 138, 255),
			  kBad = IM_COL32(255, 122, 92, 255), kLegend = IM_COL32(232, 207, 122, 255);
		ImU32 ColourOf(const std::string& a_c)
		{
			return a_c == "ok" ? kOk : a_c == "bad" ? kBad : a_c == "ember" ? kEmber : a_c == "legend" ? kLegend : a_c == "dim" ? kDimC : kInkC;
		}

		// ---------------------------------------------------------------- state
		std::mutex g_mtx;
		enum class Phase
		{
			Idle,
			Loading,  // the item's mesh coming in (read back for the work)
			Ask,      // Quick or Forge by Hand
			Working,
			Result
		};
		Phase  g_phase = Phase::Idle;

		// The metal as it's drawn this frame (the lab): its near end along the tongs' line (game units) and the middle of its
		// first few centimetres, for the tongs to take hold of what's on screen, whatever the mesh (a weapon replacer's
		// hilt, a tongs replacer's jaws) does to where the forging thinks it is
		struct Held
		{
			bool   ok = false;
			double nearT = 0;
			Vec3   mid;
			bool   logged = false;
			double jawUnits = 0;  // the tongs' jaws from their middle, by their own mesh (0 until it's measured)
		};
		Held g_held;

		double g_phaseAt = 0.0, g_loadT = 0.0;

		// the item the game just made
		struct Job
		{
			RE::TESBoundObject*      obj = nullptr;
			std::string              name, model;
			he::Kind                 kind = he::Kind::Sword;
			double                   stat0 = 0.0;
			hf::Metal                metal;
			bool                     known = false;
			std::string              keyword;  // the material keyword it goes by
			std::vector<std::string> keywords;
		};
		Job                        g_job;
		std::unique_ptr<hf::Forge> g_work;
		hf::M3                     g_modelToLocal;  // the item's mesh (game units) to the work's frame (metres, turned)
		bool                       g_confirm = false, g_applied = false, g_finished = false, g_spear = false, g_forgedHere = false;
		int                        g_smithing = 0;  // the player's Smithing when the work began  // (a polearm: its head worked as a blade)
		std::string                g_resultName;
		bool                       g_inCrafting = false;

		// the props
		struct Props
		{
			Scene::Id item = -1, hammer = -1, tongs = -1;
		} P;

		// sparks and steam (the preview's)
		struct Spark
		{
			V                     p, v;
			double                life = 0, max = 1, floor = -1e9;
			std::array<double, 3> col{};
		};
		std::vector<Spark> g_sparks;
		struct Steam
		{
			V      p, v;
			double life = 0, max = 1, size = 0.04;
		};
		std::vector<Steam> g_steam;

		// the line across the middle, and the gauge's word
		std::string g_toast;
		double      g_toastT = 0.0;

		// what the cards asked for (their buttons are pressed on the render thread)
		enum class Act
		{
			ByHand,
			Quick,
			Abandon,
			AbandonYes,
			AbandonNo,
			Again,
			Finished
		};
		std::vector<Act> g_acts;
		std::mutex       g_actMtx;
		void             Post(Act a_a)
		{
			std::lock_guard lk(g_actMtx);
			g_acts.push_back(a_a);
		}
		void Rumble(float a_s, float a_w, float a_ms)
		{
			if (Config::Get().rumble) {
				Overlay::Rumble(a_s, a_w, a_ms);
			}
		}

#include "Smithy.inl"

		// ---------------------------------------------------------------- the game's forge
		// a smith's rank by their Smithing: 1 Plain (under 30), 2 Fine (30), 3 Superb (55), 4 Masterwork (80)
		int SmithRank(int a_skill) { return a_skill >= 80 ? 4 : a_skill >= 55 ? 3 : a_skill >= 30 ? 2 : 1; }

		RE::GPtr<RE::CraftingMenu> Crafting()
		{
			auto* ui = RE::UI::GetSingleton();
			return ui ? ui->GetMenu<RE::CraftingMenu>() : RE::GPtr<RE::CraftingMenu>();
		}
		void ShowCrafting(bool a_show)
		{
			if (auto m = Crafting(); m && m->uiMovie) {
				m->uiMovie->SetVisible(a_show);
			}
		}
		// a bench that makes things (the forge, a mod's own smithy), not the tanning rack or the smelter's
		bool AtForge()
		{
			auto  m = Crafting();
			auto* sub = m ? m->GetCraftingSubMenu() : nullptr;
			auto* f = sub ? sub->furniture : nullptr;
			if (!f || f->workBenchData.benchType.get() != RE::TESFurniture::WorkBenchData::BenchType::kCreateObject) {
				return false;
			}
			if (f->HasKeywordString("CraftingSmithingForge") || f->HasKeywordString("CraftingSmithingSkyforge")) {
				return true;
			}
			return f->workBenchData.usesSkill.get() == RE::ActorValue::kSmithing;
		}

		std::vector<std::string> KeywordsOf(RE::TESBoundObject* a_obj)
		{
			std::vector<std::string> out;
			if (auto* kf = a_obj ? skyrim_cast<RE::BGSKeywordForm*>(a_obj) : nullptr) {
				kf->ForEachKeyword([&](RE::BGSKeyword* a_k) {
					if (a_k && a_k->GetFormEditorID() && *a_k->GetFormEditorID()) {
						out.emplace_back(a_k->GetFormEditorID());
					}
					return RE::BSContainer::ForEachResult::kContinue;
				});
			}
			return out;
		}

		he::Kind KindOf(RE::TESObjectWEAP* a_w)
		{
			using T = RE::WEAPON_TYPE;
			switch (a_w->GetWeaponType()) {
			case T::kOneHandSword: return he::Kind::Sword;
			case T::kOneHandDagger: return he::Kind::Dagger;
			case T::kTwoHandSword: return he::Kind::Greatsword;
			case T::kOneHandAxe: return he::Kind::WarAxe;
			case T::kOneHandMace: return he::Kind::Mace;
			case T::kTwoHandAxe: return a_w->HasKeywordString("WeapTypeWarhammer") ? he::Kind::Warhammer : he::Kind::Battleaxe;
			case T::kBow: return he::Kind::Bow;
			case T::kCrossbow: return he::Kind::Crossbow;
			default: return he::Kind::Other;
			}
		}

		// What's forged by hand (everything else stays the game's, no card): melee weapons - swords, daggers and greatswords
		// by their blades, war axes, battleaxes, maces and warhammers by their heads
		bool Forgeable(RE::TESBoundObject* a_obj, Job& a_job, std::string& a_why)
		{
			const auto& cfg = Config::Get();
			a_job = {};
			a_job.obj = a_obj;
			a_job.name = a_obj->GetName() ? a_obj->GetName() : "";
			a_job.keywords = KeywordsOf(a_obj);
			a_job.metal = Config::MetalOf(a_job.keywords, a_job.known);
			for (const auto& k : a_job.keywords) {
				std::string l = k;
				std::transform(l.begin(), l.end(), l.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
				if (cfg.metals.count(l)) {
					a_job.keyword = k;
					break;
				}
			}
			if (auto* w = a_obj->As<RE::TESObjectWEAP>()) {
				a_job.kind = KindOf(w);
				if (!cfg.weapons) {
					a_why = "weapons are off in the settings";
					return false;
				}
				using K = he::Kind;
				if (a_job.kind != K::Sword && a_job.kind != K::Dagger && a_job.kind != K::Greatsword && a_job.kind != K::WarAxe && a_job.kind != K::Battleaxe && a_job.kind != K::Mace &&
					a_job.kind != K::Warhammer) {
					a_why = fmt::format("a {}: only melee weapons are forged by hand", he::KindName(a_job.kind));
					return false;
				}
				if (w->IsBound()) {
					a_why = "a bound weapon";
					return false;
				}
				a_job.model = w->GetModel() ? w->GetModel() : "";
				a_job.stat0 = w->attackDamage;
			} else {
				a_why = "not a weapon";
				return false;
			}
			if (a_job.model.empty()) {
				a_why = "no mesh";
				return false;
			}
			return true;
		}

		// ---------------------------------------------------------------- opening, closing
		void CloseWork()
		{
			Audio::StopAll();
			GameSound::StopAll();
			Scene::Close();
			g_phase = Phase::Idle;
			g_work.reset();
			g_sparks.clear();
			g_steam.clear();
			g_confirm = false;
			P = {};
			Overlay::HideGameCursor(false);
			ShowCrafting(true);
			g_forgedHere = true;  // (leaving the forge after this: straight up, not its long hammering out)
		}

		void BuildScene()
		{
			smithy::Build();
			P.hammer = Scene::Add("clutter\\blacksmith\\blacksmithnovicehammer01.nif");
			P.tongs = Scene::Add("clutter\\blacksmith\\blacksmithnovicetongs01.nif");
			g_held = {};
			for (const auto id : { P.hammer, P.tongs }) {
				if (id >= 0) {
					Scene::Place(id, ToLab(hf::kAnvilFace), Quat{}, 1.0f);
					Scene::Hide(id, true);
				}
			}
			P.item = Scene::Add(g_job.model);
			if (P.item >= 0) {
				// (a weapon's sheath and its blood-on-the-edge: not the steel). The sheath by the game's own name for it only, Scb
				// (the shape or a node over it: what the game hides when the weapon's drawn, so anything else is in the hand):
				// "sheath" or "scabbard" in a name or texture also caught the blade itself (Immersive Weapons' katanas, tantos
				// and wakizashis are named "Material.000001_sheath_dae.dds", so nothing was left to forge) and Reforging's grip
				// wraps (the iron scabbard's leather)
				Scene::HideShapes(P.item, { "scb", "edgeblood", "\\blood\\" });
				Scene::Place(P.item, {}, Quat{}, 1.0f);
				Scene::Hide(P.item, true);
			}
			Scene::SetShadowBox(ToLab({ 0.4, 0, -1.0 }), static_cast<float>(3.2 / kS), static_cast<float>(3.2 / kS));
		}

		void Begin(RE::TESBoundObject* a_obj)
		{
			std::lock_guard lk(g_mtx);
			if (Scene::IsOpen() || g_phase != Phase::Idle) {
				return;
			}
			if (Overlay::Broken()) {
				spdlog::info("Drawing the smithy crashed earlier: the game's own items until the game's restarted");
				return;
			}
			Job         j;
			std::string why;
			if (!Forgeable(a_obj, j, why)) {
				spdlog::info("Crafted {} ({:08X}): the game's own ({})", a_obj->GetName() ? a_obj->GetName() : "?", a_obj->GetFormID(), why);
				return;
			}
			g_job = std::move(j);
			spdlog::info("Crafted {} ({:08X}): {} '{}', {} {} ({}), damage {:.0f}", g_job.name, a_obj->GetFormID(), he::KindName(g_job.kind), g_job.model,
				g_job.metal.name, g_job.known ? "by its keyword" : "(no keyword we know: as steel)", g_job.keyword, g_job.stat0);
			if (!Overlay::InstallInputSink()) {
				spdlog::error("No input for the forge: the game's own {} is kept", g_job.name);
				return;
			}
			ShowCrafting(false);
			Scene::Open();
			BuildScene();
			g_work = std::make_unique<hf::Forge>();
			g_phase = Phase::Loading;
			g_loadT = 0.0;
			g_applied = g_finished = g_confirm = false;
			g_toast.clear();
			g_sparks.clear();
			g_steam.clear();
			Audio::Ready();
			GameSound::Preload();
			Scene::SetEye(ToLab({ 1.75, 1.7, 1.85 }), ToLab({ -0.05, 0.75, -1.25 }), static_cast<float>(hf::kFov * Config::Get().zoom), true);
		}

		void Fail(const char* a_what)
		{
			spdlog::warn("{}: {} - the game's own is kept", g_job.name, a_what);
			RE::SendHUDMessage::ShowHUDMessage(TrF("Hearthforge {}: the game's own {} is kept.", Tr(a_what), g_job.name).c_str());
			CloseWork();
		}

		// Once the item's mesh is in: the work, read from it
		void Prepare()
		{
			std::vector<Scene::MorphPart> base;
			if (!Scene::MorphBase(P.item, base)) {
				if (g_loadT > 6.0 || Scene::MorphFailed(P.item)) {
					Fail(N_("couldn't read this item's mesh"));
				}
				return;
			}
			std::vector<hf::Part> parts(base.size());
			bool                  ok = false;
			he::Mesh m;
			for (const auto& b : base) {
				const int off = static_cast<int>(m.p.size() / 3);
				m.p.insert(m.p.end(), b.pos.begin(), b.pos.end());
				for (auto i : b.idx) {
					m.tri.push_back(off + static_cast<int>(i));
				}
			}
			he::Frame   fr;
			std::string log;
			using K = he::Kind;
			bool         axe = g_job.kind == K::WarAxe || g_job.kind == K::Battleaxe, blunt = g_job.kind == K::Mace || g_job.kind == K::Warhammer;
			// a polearm first, whatever the game calls it (a spear's a battleaxe in one mod, a mace in another): a long round haft
			// with a head at its end, the head worked as a blade is
			he::Frame      spFr;
			std::string    spLog;
			he::BladeShape spear = he::DetectSpear(m, spFr, &spLog);
			g_spear = spear.decision == "spear";
			const bool scythe = spear.decision == "scythe";  // (its blade out across the haft's end: read as a pick's one spike)
			if (g_spear || scythe) {
				spdlog::info("{}: {}", g_job.name, spLog);
				axe = scythe, blunt = false;
			}
			hf::HeadSpec head;
			double       origin[3]{};  // a mace's or warhammer's frame starts at its haft's foot, in the model (game units)
			he::BladeShape shape;
			if (blunt) {
				const auto b = he::DetectBlunt(m, g_job.kind, fr, &log);
				spdlog::info("{}: {}", g_job.name, log);
				if (!(b.hy1 - b.hy0 >= 0.02)) {  // (or not a number: a mesh with no size)
					Fail(N_("found no head on this weapon's mesh"));
					return;
				}
				head.family = g_job.kind == K::Mace ? hf::HeadSpec::Family::Mace : hf::HeadSpec::Family::Hammer;
				head.y0 = b.hy0, head.y1 = b.hy1, head.haftR = b.haftR;
				for (const auto& f : b.faces) {
					if (f.type == "flange") {
						head.flanges.push_back(std::atan2(f.n[2], f.n[0]));
					}
				}
				std::copy(std::begin(b.origin), std::end(b.origin), origin);
			} else if (g_spear) {
				shape = spear, fr = spFr;
			} else {
				shape = he::DetectBlade(m, g_job.kind, fr, &log);
				spdlog::info("{}: {}", g_job.name, log);
				if (axe && (scythe || shape.decision == "skip" || shape.edges.empty())) {
					// no bit along the head: a pick (a war pick, a pickaxe), its spikes out from the haft as a mace's flanges
					he::Frame   pf;
					std::string plog;
					const auto  b = he::DetectBlunt(m, K::Mace, pf, &plog);
					spdlog::info("{}: as a pick: {}", g_job.name, plog);
					head.family = hf::HeadSpec::Family::Mace, head.pick = true, head.y0 = b.hy0, head.y1 = b.hy1, head.haftR = b.haftR;
					for (const auto& f : b.faces) {
						if (f.type == "flange") {
							head.flanges.push_back(std::atan2(f.n[2], f.n[0]));
						}
					}
					if (!(b.hy1 - b.hy0 >= 0.02) || head.flanges.empty() || head.flanges.size() > 2) {
						Fail(N_("found no bit on this axe's mesh, nor a pick's spikes"));
						return;
					}
					fr = pf;
					std::copy(std::begin(b.origin), std::end(b.origin), origin);
				} else if (axe) {
					head.family = hf::HeadSpec::Family::Axe, head.y0 = shape.y0, head.y1 = shape.y1;
					for (const auto& e : shape.edges) {
						head.bits.push_back(e.sign);
					}
				} else if (!(shape.y1 - shape.y0 >= 0.05)) {
					Fail(N_("found no blade on this weapon's mesh"));
					return;
				}
			}
			for (int r = 0; r < 3; ++r) {
				for (int c = 0; c < 3; ++c) {
					g_modelToLocal.m[r][c] = fr.m[r][c];
				}
			}
			for (std::size_t k = 0; k < base.size(); ++k) {
				auto&       pt = parts[k];
				const auto& b = base[k];
				pt.pos.resize(b.pos.size());
				for (std::size_t v = 0; v + 2 < b.pos.size(); v += 3) {
					const double in[3] = { b.pos[v] - origin[0], b.pos[v + 1] - origin[1], b.pos[v + 2] - origin[2] };
					double       out[3];
					fr.Apply(in, out);
					pt.pos[v] = static_cast<float>(out[0]), pt.pos[v + 1] = static_cast<float>(out[1]), pt.pos[v + 2] = static_cast<float>(out[2]);
				}
				if (b.nrm.size() == b.pos.size()) {
					pt.nrm.resize(b.nrm.size());
					for (std::size_t v = 0; v + 2 < b.nrm.size(); v += 3) {
						const V n = g_modelToLocal * V{ b.nrm[v], b.nrm[v + 1], b.nrm[v + 2] };
						pt.nrm[v] = static_cast<float>(n.x), pt.nrm[v + 1] = static_cast<float>(n.y), pt.nrm[v + 2] = static_cast<float>(n.z);
					}
				}
				pt.idx = b.idx;
			}
			ok = axe || blunt ? g_work->BuildHead(std::move(parts), head, g_job.metal) : g_work->BuildBlade(std::move(parts), std::min(shape.foot, shape.y0), shape.y1, shape.zc, g_job.metal);  // (from its foot: the whole blade, not just its sharp stretch)
		
			if (!ok) {
				Fail(N_("found nothing to forge on this item's mesh"));
				return;
			}
			// the best it can come out: one grade above the smith's own rank by their Smithing
			if (auto* pc = RE::PlayerCharacter::GetSingleton()) {
				g_smithing = static_cast<int>(pc->AsActorValueOwner()->GetActorValue(RE::ActorValue::kSmithing));
			}
			g_work->SetQualityCap(Config::Get().rankCap ? (std::min)(4, SmithRank(g_smithing) + 1) : 4);
			spdlog::info("{}: {}", g_job.name, g_work->Describe());
			Scene::Hide(P.item, false);
			if (Config::Get().ask) {
				g_phase = Phase::Ask;
			} else {
				g_phase = Phase::Working;
				g_work->Start();
				GameSound::Loop("embers", GameSound::kEmbersLoop, 0.25f);
			}
			g_phaseAt = g_clock;
		}

		// ---------------------------------------------------------------- what's drawn, each frame
		void DrawWork()
		{
			auto&          w = *g_work;
			const auto&    ps = w.pose();
			const hf::M3   qm = hf::M3::Of(ps.q), toLab = kA * qm;
			const hf::M3   rot = toLab * g_modelToLocal;
			float          r9[9];
			for (int i = 0; i < 3; ++i) {
				for (int j = 0; j < 3; ++j) {
					r9[i * 3 + j] = static_cast<float>(rot.m[i][j]);
				}
			}
			const auto& now = w.now();
			const auto& nrm = w.nowNrm();
			std::vector<Scene::MorphDraw> d(now.size());
			for (std::size_t k = 0; k < now.size(); ++k) {
				const auto& a = now[k];
				d[k].pos.resize(a.size());
				d[k].nrm.resize(a.size());
				for (std::size_t v = 0; v + 2 < a.size(); v += 3) {
					const Vec3 p = ToLab(ps.Apply({ a[v], a[v + 1], a[v + 2] }));
					d[k].pos[v] = static_cast<float>(p.x), d[k].pos[v + 1] = static_cast<float>(p.y), d[k].pos[v + 2] = static_cast<float>(p.z);
					if (k < nrm.size() && nrm[k].size() == a.size()) {
						const V n = toLab * V{ nrm[k][v], nrm[k][v + 1], nrm[k][v + 2] };
						d[k].nrm[v] = static_cast<float>(n.x), d[k].nrm[v + 1] = static_cast<float>(n.y), d[k].nrm[v + 2] = static_cast<float>(n.z);
					}
				}
				d[k].idx = &w.drawnIdx(k);
			}
			{
				const V    in = w.tongsPose().q.Rotate({ 0, 0, 1 });  // the tongs' line, into the work
				const Vec3 dir = DirLab(in);
				double     nearT = 1e30;
				for (const auto& dk : d) {
					if (dk.idx) {
						for (const auto i : *dk.idx) {
							if (i * 3 + 2 < dk.pos.size()) {
								nearT = (std::min)(nearT, dir.Dot({ dk.pos[i * 3], dk.pos[i * 3 + 1], dk.pos[i * 3 + 2] }));
							}
						}
					}
				}
				Vec3        sum;
				std::size_t n = 0;
				const double slab = 0.03 * ps.s / kS;
				for (const auto& dk : d) {
					if (dk.idx) {
						for (const auto i : *dk.idx) {
							if (i * 3 + 2 < dk.pos.size()) {
								const Vec3 q{ dk.pos[i * 3], dk.pos[i * 3 + 1], dk.pos[i * 3 + 2] };
								if (dir.Dot(q) < nearT + slab) {
									sum += q, ++n;
								}
							}
						}
					}
				}
				g_held.ok = n > 0;
				g_held.nearT = nearT;
				g_held.mid = n ? sum * (1.0 / static_cast<double>(n)) : Vec3{};
			}
			Scene::SetMorph(P.item, d, r9);
			Scene::Hide(P.item, false);
			// its glow: the heat by cells over the work, in its own frame
			auto&                 lk = Scene::LookOf(P.item);
			int                   nx = 1, ny = 1;
			std::array<float, 12> cells{};
			V                     o, gx, gy;
			w.HeatGrid(nx, ny, cells, o, gx, gy);
			lk.cookMode = 5;
			std::copy(cells.begin(), cells.end(), lk.cook);
			lk.edge[0] = static_cast<float>(nx), lk.edge[1] = static_cast<float>(ny);
			lk.edge[4] = static_cast<float>(o.x), lk.edge[5] = static_cast<float>(o.x + 1.0 / std::max(1e-6, gx.x));
			lk.edge[6] = static_cast<float>(o.y), lk.edge[7] = static_cast<float>(o.y + 1.0 / std::max(1e-6, gy.y));
			lk.edge[8] = static_cast<float>(w.scaleLook()), lk.edge[9] = 1.0f;
			const Vec3 og = ToLab(ps.p);
			lk.cookRef[0] = static_cast<float>(og.x), lk.cookRef[1] = static_cast<float>(og.y), lk.cookRef[2] = static_cast<float>(og.z);
			for (int k = 0; k < 3; ++k) {
				const V a = toLab * V{ k == 0 ? 1.0 : 0.0, k == 1 ? 1.0 : 0.0, k == 2 ? 1.0 : 0.0 } * (kS / ps.s);
				lk.edge[12 + k * 4] = static_cast<float>(a.x), lk.edge[13 + k * 4] = static_cast<float>(a.y), lk.edge[14 + k * 4] = static_cast<float>(a.z);
			}
		}

		void DrawTools()
		{
			auto& w = *g_work;
			if (P.hammer >= 0) {
				const auto h = w.hammerPose();
				Scene::Place(P.hammer, ToLab(h.p), LabQ(h.q), 1.0f);
				Scene::Hide(P.hammer, !w.hammerShown());
			}
			if (P.tongs >= 0) {
				const auto t = w.tongsPose();
				Vec3       at = ToLab(t.p);
				// their jaws' reach by their own mesh (its jaws are its own -y, from its middle), once it's measured
				if (g_held.jawUnits <= 0) {
					Vec3 lo, hi;
					if (Scene::Bounds(P.tongs, lo, hi)) {
						g_held.jawUnits = (-lo.y > 2.0 && -lo.y < 60.0) ? -lo.y : hf::kTongJawLen / kS;
						spdlog::info("The tongs' mesh: ({:.1f}, {:.1f}, {:.1f}) to ({:.1f}, {:.1f}, {:.1f}); their jaws reach {:.1f} from their middle", lo.x, lo.y, lo.z, hi.x, hi.y,
							hi.z, g_held.jawUnits);
					}
				}
				// on the metal as it's drawn: the jaws' tips a few centimetres onto its near end, the jaws round its middle
				if (g_held.ok && w.tongsShown()) {
					const Vec3   dir = DirLab(t.q.Rotate({ 0, 0, 1 }));
					const double jaw = (g_held.jawUnits > 0 ? g_held.jawUnits : hf::kTongJawLen / kS) * t.s;
					const double bite = hf::kTongBite * t.s / kS;
					const Vec3   want = g_held.mid - dir * dir.Dot(g_held.mid) + dir * (g_held.nearT + bite - jaw);
					if (!g_held.logged && g_phase == Phase::Working && (want - at).Length() > 0.02 / kS) {
						g_held.logged = true;
						spdlog::info("The tongs moved {:.1f} cm along and {:.1f} cm across to take hold of the metal as it's drawn",
							(want - at).Dot(dir) * kS * 100.0, ((want - at) - dir * (want - at).Dot(dir)).Length() * kS * 100.0);
					}
					at = want;
				}
				Scene::Place(P.tongs, at, LabQ(t.q), static_cast<float>(t.s));
				Scene::Hide(P.tongs, !w.tongsShown() || g_phase == Phase::Ask);
			}
			smithy::Animate(w.pumpVis());
		}

		void StepParticles(double dt)
		{
			for (auto& s : g_sparks) {
				s.life -= dt;
				s.v.y -= 9.8 * dt;
				s.v *= std::exp(-dt * 1.2);
				s.p += s.v * dt;
				if (s.p.y < s.floor) {
					s.p.y = s.floor;
					s.v.y *= -0.35, s.v.x *= 0.6, s.v.z *= 0.6;
				}
			}
			g_sparks.erase(std::remove_if(g_sparks.begin(), g_sparks.end(), [](const Spark& s) { return s.life <= 0; }), g_sparks.end());
			for (auto& s : g_steam) {
				s.life -= dt;
				s.p += s.v * dt;
				s.v.y *= std::exp(-dt * 0.6);
			}
			g_steam.erase(std::remove_if(g_steam.begin(), g_steam.end(), [](const Steam& s) { return s.life <= 0; }), g_steam.end());
		}

		void DrawSprites()
		{
			std::vector<Render3D::Sprite> out;
			out.reserve(g_sparks.size() + g_steam.size() + 24);
			for (const auto& s : g_sparks) {
				const double k = Clamp(s.life / s.max), b = k * k * 3;
				Render3D::Sprite sp;
				sp.kind = Render3D::Sprite::Kind::Streak;
				const Vec3 head = ToLab(s.p), tail = ToLab(s.p - s.v * 0.016);
				float      ax = 0, ay = 0, bx = 0, by = 0;
				const Vec3 mid = (head + tail) * 0.5;
				sp.pos[0] = static_cast<float>(mid.x), sp.pos[1] = static_cast<float>(mid.y), sp.pos[2] = static_cast<float>(mid.z);
				sp.size = static_cast<float>(0.0012 / kS);
				if (Scene::Project(head, ax, ay) && Scene::Project(tail, bx, by)) {
					const float dx = ax - bx, dy = ay - by, len = std::sqrt(dx * dx + dy * dy);
					const float ppu = (std::max)(0.01f, Scene::PixelsPerUnit(mid));
					sp.size = 1.1f * (std::max)(1.0f, g_ui) / ppu;
					sp.rot = std::atan2(-dx, -dy);
					sp.stretch = (std::max)(1.0f, len / (2.2f * (std::max)(1.0f, g_ui)));
				}
				sp.color[0] = static_cast<float>(s.col[0] * b / 3.0), sp.color[1] = static_cast<float>(s.col[1] * b / 3.0), sp.color[2] = static_cast<float>(s.col[2] * b / 3.0);
				sp.color[3] = static_cast<float>(std::pow(k, 0.6));
				out.push_back(sp);
			}
			for (const auto& s : g_steam) {
				const double k = s.life / s.max;
				Render3D::Sprite sp;
				sp.kind = Render3D::Sprite::Kind::Smoke;
				const Vec3 p = ToLab(s.p);
				sp.pos[0] = static_cast<float>(p.x), sp.pos[1] = static_cast<float>(p.y), sp.pos[2] = static_cast<float>(p.z);
				sp.size = static_cast<float>(s.size * (1 + (1 - k) * 3) / kS);
				sp.color[0] = 0.8f, sp.color[1] = 0.82f, sp.color[2] = 0.84f, sp.color[3] = static_cast<float>(std::sin(k * kPi) * 0.3);
				sp.seed = static_cast<float>(s.max * 7.1);
				out.push_back(sp);
			}
			Scene::SetSprites(std::move(out));
		}

		// ---------------------------------------------------------------- what the work said
		float Volume(double a_v) { return static_cast<float>(a_v); }
		void  Events()
		{
			for (auto& e : g_work->TakeEvents()) {
				switch (e.type) {
				case hf::Event::Type::Sound:
					if (const char* p = GameSound::PathOf(e.text)) {
						GameSound::Play(p, Volume(e.vol), static_cast<float>(e.rate));
					}
					if (e.text.rfind("hammer", 0) == 0) {
						Rumble(0.5f + 0.4f * static_cast<float>(e.vol), 0.3f, 90.0f);
					}
					break;
				case hf::Event::Type::Burst:
					for (int k = 0; k < e.n && g_sparks.size() < 900; ++k) {
						const double a = Rnd(0, kPi * 2), r = Rnd(0.2, 1) * e.speed;
						Spark s;
						s.p = e.pos, s.v = { std::cos(a) * r, Rnd(0.3, e.up) * e.speed, std::sin(a) * r };
						s.life = s.max = Rnd(0.4, 1) * e.life;
						s.col = e.col;
						s.floor = e.floor > -1e8 ? e.floor : 0.0;
						g_sparks.push_back(s);
					}
					break;
				case hf::Event::Type::Puff:
					for (int k = 0; k < e.n && g_steam.size() < 160; ++k) {
						Steam s;
						s.p = e.pos + V{ Rnd(-e.spread, e.spread), 0, Rnd(-e.spread, e.spread) };
						s.v = { Rnd(-0.05, 0.05), Rnd(0.25, 0.6), Rnd(-0.05, 0.05) };
						s.life = s.max = Rnd(1.2, 2.4);
						s.size = Rnd(0.025, 0.055);
						g_steam.push_back(s);
					}
					break;
				case hf::Event::Type::Toast:
					g_toast = e.text;
					g_toastT = 1.6;
					break;
				case hf::Event::Type::Done:
					g_phase = Phase::Result;
					g_phaseAt = g_clock;
					{
						const int q = g_work->card().qi;
						g_resultName = q == 1 ? g_job.name : [&] {
							std::string f = Config::Get().nameFormat;
							if (const auto at = f.find("{quality}"); at != std::string::npos) {
								f.replace(at, 9, Tr(hf::kQualities[q]));
							}
							if (const auto at = f.find("{name}"); at != std::string::npos) {
								f.replace(at, 6, g_job.name);
							}
							return f;
						}();
						spdlog::info("{}: {} ({:.0f}%)", g_job.name, hf::kQualities[q], g_work->card().overall * 100);
						for (const auto& [n, v] : g_work->card().rows) {
							spdlog::info("  {} {:.0f}%", hf::Say(n, [](const std::string& a_p) { return a_p; }), v * 100);
						}
					}
					break;
				default:
					break;
				}
			}
		}

		void Loops()
		{
			const bool working = g_phase == Phase::Working || g_phase == Phase::Result;
			const double f = g_work ? g_work->fire() : 0.0;
			GameSound::Loop("fire", GameSound::kFireLoop, static_cast<float>(g_phase == Phase::Ask || g_phase == Phase::Result ? 0.18 : 0.25 + 0.45 * f));
			GameSound::Loop("embers", GameSound::kEmbersLoop, working ? 0.25f : 0.0f);
			GameSound::Loop("steam", GameSound::kSteamLoop, static_cast<float>(g_work ? g_work->steamLevel() : 0.0));
		}

		// ---------------------------------------------------------------- the end: the named item
		// experience toward the next character level for the work, by the grade (the game's own for a skill going up is the
		// skill's new level, and the next level wants 75 + 25 x level), on top of what the Smithing it earns adds as it goes up
		void AddLevelExperience(RE::PlayerCharacter* a_pc, int a_grade)
		{
			static constexpr float kByGrade[5] = { 2.0f, 5.0f, 8.0f, 12.0f, 20.0f };
			const float            add = kByGrade[std::clamp(a_grade, 0, 4)] * Config::Get().levelXp;
			auto*                  skills = a_pc->GetInfoRuntimeData().skills;
			if (add <= 0.0f || !skills || !skills->data) {
				return;
			}
			const bool could = skills->CanLevelUp();
			skills->data->xp += add;
			spdlog::info("Level experience for the work: {:.0f} ({:.0f} of {:.0f})", add, skills->data->xp, skills->data->levelThreshold);
			if (!could && skills->CanLevelUp()) {
				RE::SendHUDMessage::ShowHUDMessage(Tr("You can level up.").c_str());
			}
		}

		void Apply()
		{
			if (g_applied || !g_work) {
				return;
			}
			g_applied = true;
			const int   q = g_work->card().qi;
			std::string name = g_resultName;
			const bool  tempered = Config::Get().tempered;
			auto*       got = tempered ? Named::Temper(g_job.obj, q, Config::Bonus(q), name) : Named::Give(g_job.obj, q, Config::Bonus(q), name);
			// Smithing experience for the work, on top of the game's own for the craft: the craft's own (its skill use by the
			// item's value, 3 x value^0.65 + 25) times the setting, by the grade
			if (const float mult = Config::Get().xp; mult > 0.0f && g_job.obj) {
				static constexpr float kByGrade[5] = { 0.5f, 1.0f, 1.25f, 1.5f, 2.0f };
				const float value = static_cast<float>((std::max)(0, g_job.obj->GetGoldValue()));
				const float use = (3.0f * std::pow(value, 0.65f) + 25.0f) * kByGrade[std::clamp(q, 0, 4)] * mult;
				if (auto* pc = RE::PlayerCharacter::GetSingleton()) {
					pc->AddSkillExperience(RE::ActorValue::kSmithing, use);
					spdlog::info("Smithing experience for the work: {:.0f} (value {:.0f}, grade {})", use, value, q);
				}
			}
			if (auto* pc = RE::PlayerCharacter::GetSingleton()) {
				AddLevelExperience(pc, q);
			}
			if (!tempered && q != 1 && got == g_job.obj && !Named::EspLoaded()) {
				RE::SendHUDMessage::ShowHUDMessage(Tr("Hearthforge.esp isn't enabled: the game's own item is kept.").c_str());
			} else if (q != 1) {
				RE::SendHUDMessage::ShowHUDMessage(TrF("{} added", name).c_str());
			}
		}

		// ---------------------------------------------------------------- input
		bool g_lookDrag = false, g_rtWas = false, g_turnDrag = false;
		float g_lx = 0, g_ly = 0;
		void ProcessActs()
		{
			std::vector<Act> acts;
			{
				std::lock_guard lk(g_actMtx);
				acts.swap(g_acts);
			}
			for (const auto a : acts) {
				switch (a) {
				case Act::ByHand:
					if (g_phase == Phase::Ask && g_work) {
						g_phase = Phase::Working;
						g_phaseAt = g_clock;
						g_work->Start();
					}
					break;
				case Act::Quick:
					if (g_phase == Phase::Ask) {
						spdlog::info("Quick: the game's own {} is kept", g_job.name);
						GameSound::Play(GameSound::PathOf("create"), 0.7f);
						CloseWork();
						return;
					}
					break;
				case Act::Abandon:
					if (g_phase == Phase::Working) {
						g_confirm = true;
					}
					break;
				case Act::AbandonYes:
					spdlog::info("Abandoned: the game's own {} is kept", g_job.name);
					CloseWork();
					return;
				case Act::AbandonNo:
					g_confirm = false;
					break;
				case Act::Again:
				case Act::Finished:
					if (g_phase == Phase::Result) {
						Apply();
						CloseWork();
						if (a == Act::Finished) {
							if (auto* q = RE::UIMessageQueue::GetSingleton()) {
								q->AddMessage(RE::CraftingMenu::MENU_NAME, RE::UI_MESSAGE_TYPE::kHide, nullptr);
							}
						}
						return;
					}
					break;
				}
			}
		}

		void HandleInput()
		{
			float mx = 0, my = 0, sw = 0, sh = 0;
			Overlay::MousePos(mx, my);
			Overlay::ScreenSize(sw, sh);
			auto& w = *g_work;
			w.SetScreen(sw, sh);
			w.SetPointer(mx, my);
			const bool working = g_phase == Phase::Working && !g_confirm;
			const bool showing = g_phase == Phase::Result;
			if (g_lookDrag && working) {
				w.Look(mx - g_lx, my - g_ly);
			}
			if ((g_lookDrag || g_turnDrag) && showing) {  // the finished blade: turned by either button's drag
				w.Turn(mx - g_lx, my - g_ly);
			}
			g_lx = mx, g_ly = my;
			for (const auto& pr : Overlay::TakePresses()) {
				if (pr.button == 1) {
					g_lookDrag = pr.down && !pr.onUi;
					continue;
				}
				if (pr.button == 0 && showing) {  // grabbed anywhere but a control, the card too
					g_turnDrag = pr.down && !pr.onItem;
					continue;
				}
				if (pr.button != 0 || (pr.down && pr.onUi)) {
					continue;
				}
				if (!working) {
					continue;
				}
				if (pr.down) {
					w.Press();
				} else {
					w.Release();
				}
			}
			if (!Overlay::ButtonHeld(0) && working) {
				w.Release();
			}
			if (!Overlay::ButtonHeld(1)) {
				g_lookDrag = false;
			}
			if (!Overlay::ButtonHeld(0)) {
				g_turnDrag = false;
			}
			// the controller's A: on to the anvil, or back to the fire (as Space)
			const bool a = Overlay::UsingPad() && Overlay::KeyHeld(0x39);
			if (a && !g_rtWas && working) {
				w.MoveOn();
			}
			g_rtWas = a;
			for (const int k : Overlay::TakeKeys()) {
				switch (k) {
				case 0x39:  // Space, X: out of the fire to the anvil or the trough, or back to the fire
				case 0x23:
					if (working) {
						w.MoveOn();
					}
					break;
				case 0x32:  // M (Back): sound off and on
				case Overlay::kPadSoundKey:
					Audio::SetMuted(!Audio::Muted());
					break;
				case 0x1C:  // Enter
					if (g_phase == Phase::Ask) {
						Post(Act::ByHand);
					} else if (g_confirm) {
						Post(Act::AbandonYes);
					} else if (g_phase == Phase::Result) {
						Post(Act::Again);
					}
					break;
				case 0x0F:  // Tab
				case 0x01:  // Esc
					if (g_phase == Phase::Ask) {
						Post(Act::Quick);
					} else if (g_confirm) {
						Post(Act::AbandonNo);
					} else if (g_phase == Phase::Working) {
						Post(Act::Abandon);
					} else if (g_phase == Phase::Result) {
						Post(Act::Again);
					}
					break;
				default:
					break;
				}
			}
		}

		// ---------------------------------------------------------------- watching the forge
		class CraftWatch final : public RE::BSTEventSink<RE::ItemCrafted::Event>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::ItemCrafted::Event* a_e, RE::BSTEventSource<RE::ItemCrafted::Event>*) override
			{
				auto* obj = a_e && a_e->item ? a_e->item->As<RE::TESBoundObject>() : nullptr;
				if (!obj || !obj->IsWeapon() || !Config::Get().enabled) {
					return RE::BSEventNotifyControl::kContinue;
				}
				// (a frame later: the item's in the pack by then, and the menu's done with the crafting)
				SKSE::GetTaskInterface()->AddTask([obj] {
					if (AtForge()) {
						Begin(obj);
					}
				});
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		class MenuWatch final : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_e, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
			{
				if (a_e && std::string_view(a_e->menuName.c_str()) == RE::CraftingMenu::MENU_NAME) {
					g_inCrafting = a_e->opening;
					if (!a_e->opening && g_forgedHere && Config::Get().quickExit) {
						// forged by hand at it: the forge left at once (the game's own way out is a long hammering out, slow
						// to get through), once the menu's gone
						g_forgedHere = false;
						SKSE::GetTaskInterface()->AddTask([] {
							if (auto* pc = RE::PlayerCharacter::GetSingleton(); pc && pc->GetOccupiedFurniture()) {
								pc->StopInteractingQuick(true);
								spdlog::info("Left the forge at once");
							}
						});
					} else if (a_e->opening) {
						g_forgedHere = false;
					}
					if (!a_e->opening) {
						SKSE::GetTaskInterface()->AddTask([] {
							// the crafting menu closed under the forge (another mod closing it): the forge closes with it,
							// or it would hold the game paused with nothing under it
							std::lock_guard lk(g_mtx);
							if (Scene::IsOpen() && g_phase != Phase::Idle) {
								if (g_phase == Phase::Result) {
									Apply();
								}
								spdlog::warn("The crafting menu closed under the forge: closed it too");
								CloseWork();
							}
						});
					}
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};

#include "SmithUi.inl"
	}

	void OnDataLoaded()
	{
		Scene::Register();
		Scene::Preload({ smithy::kForge, smithy::kAnvil, smithy::kTrough, smithy::kMarker, "clutter\\blacksmith\\blacksmithnovicehammer01.nif", "clutter\\blacksmith\\blacksmithnovicetongs01.nif",
			"architecture\\whiterun\\wrcitywalls\\wrwallstr01.nif", "architecture\\whiterun\\wrcitywalls\\wrwallcap01.nif" });
		static CraftWatch s_craft;
		if (auto* src = RE::ItemCrafted::GetEventSource()) {
			src->AddEventSink(&s_craft);
		}
		static MenuWatch s_menu;
		if (auto* ui = RE::UI::GetSingleton()) {
			ui->AddEventSink<RE::MenuOpenCloseEvent>(&s_menu);
		}
		Named::OnDataLoaded();
		std::string kinds;
		for (const auto& [k, m] : Config::Get().metals) {
			(void)m;
			kinds += kinds.empty() ? k : ", " + k;
		}
		spdlog::info("Watching the forge. Metals by keyword: {}", kinds);
	}

	void OnGameLoaded()
	{
		std::lock_guard lk(g_mtx);
		if (Scene::IsOpen()) {
			CloseWork();
		}
	}

	void Tick(float a_dt)
	{
		std::lock_guard lk(g_mtx);
		const double    dt = std::clamp(static_cast<double>(a_dt), 0.001, 0.05);
		const bool      paused = g_phase != Phase::Idle && (SteamOverlay::Open() || !Overlay::GameFocused());
		Audio::SetPaused(paused);
		Overlay::RumbleTick();
		if (paused) {
			Overlay::TakePresses();
			Overlay::TakeKeys();  // (typed into the Steam overlay, not the forge: a chat's Enter would answer a card once it closed)
			return;
		}
		g_clock += dt;
		ProcessActs();
		if (g_phase == Phase::Idle || !g_work) {
			return;
		}
		if (auto* pc = RE::PlayerCharacter::GetSingleton(); pc && pc->IsInCombat() && g_phase != Phase::Result) {
			spdlog::info("In combat: left the forge, the game's own {} is kept", g_job.name);
			RE::SendHUDMessage::ShowHUDMessage(Tr("You're in a fight: the forge's own item is kept.").c_str());
			CloseWork();
			return;
		}
		static double s_undrawn = 0.0;
		s_undrawn = Overlay::SecondsSinceDrawn() > 1.0f ? s_undrawn + dt : 0.0;
		if (s_undrawn > 6.0) {
			s_undrawn = 0.0;
			spdlog::error("The forge couldn't draw for 6 s: closed, the game's own {} is kept", g_job.name);
			RE::SendHUDMessage::ShowHUDMessage(Tr("Hearthforge couldn't draw the smithy here, so the game's own item was kept. See Hearthforge.log.").c_str());
			CloseWork();
			return;
		}
		if (g_phase == Phase::Loading) {
			g_loadT += dt;
			Overlay::TakePresses();
			Overlay::TakeKeys();
			Prepare();
			if (g_phase == Phase::Idle || !g_work) {
				return;
			}
		} else {
			HandleInput();
			if (!g_confirm) {
				g_work->Step(dt);
			}
			Events();
		}
		if (g_toastT > 0) {
			g_toastT -= dt;
		}
		// the scene
		auto& w = *g_work;
		if (g_phase != Phase::Loading) {
			w.SetCardTop(g_cardTop);
			DrawWork();
			DrawTools();
			smithy::FireLook(dt, w.fire());
			// the trough's water, stirred by the quench (as the preview, only while quenching)
			static double s_depth = 0.0;
			if (w.phase() == hf::Phase::Quench) {
				const double d = w.quenchDepth();
				smithy::Water(dt, d > 0.6, w.meanHeat(), d - s_depth);
				s_depth = d;
			} else {
				smithy::Water(dt, false, 0.0, 0.0);
				s_depth = w.quenchDepth();
			}
		}
		StepParticles(dt);
		DrawSprites();
		smithy::Place(w, dt);  // (the sky, its light, the preview's lights by the hour)
		std::vector<Render3D::Item> items = smithy::Items();
		Scene::SetMeshes(std::move(items));
		Scene::SetTone(1.05f, static_cast<float>(0.38 * Config::Get().glow), true);
		Scene::SetEye(ToLab(w.camPos()), ToLab(w.camLook()), static_cast<float>(hf::kFov * Config::Get().zoom), true);
		Loops();
	}

	void Abort()
	{
		std::lock_guard lk(g_mtx);
		spdlog::error("The forge hit a problem and was closed; the game's own item is kept");
		CloseWork();
	}

	void SetupUi(float a_screenH) { Ui::Setup(a_screenH); }

	void DrawUi()
	{
		std::lock_guard lk(g_mtx);
		if (!Scene::IsOpen() || g_phase == Phase::Idle) {
			return;
		}
		DrawAll();
	}
}
