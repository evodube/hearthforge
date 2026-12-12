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
		const hf::M3     kCm = hf::M3::Rows({ 1, 0, 0 }, { 0, 0, 1 }, { 0, -1, 0 });  // a mesh's (game) axes to the preview's

		// ---------------------------------------------------------------- the colours (the preview's)
		constexpr ImU32 kInkC = IM_COL32(235, 229, 214, 255), kDimC = IM_COL32(166, 159, 143, 255), kEmber = IM_COL32(255, 179, 90, 255), kOk = IM_COL32(159, 211, 138, 255),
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
		double g_phaseAt = 0.0, g_loadT = 0.0;

		// the item the game just made
		struct Job
		{
			RE::TESBoundObject*      obj = nullptr;
			std::string              name, model, ingotModel;
			bool                     armor = false;
			int                      slot = 32;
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
		bool                       g_confirm = false, g_applied = false, g_finished = false;
		std::string                g_resultName;
		bool                       g_inCrafting = false;

		// the props
		struct Props
		{
			Scene::Id item = -1, ingot = -1, hammer = -1, tongs = -1;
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

		// The recipe's ingot: what the item was made from at the forge (the ingot it took most of), its mesh; else steel's
		std::string IngotModelOf(RE::TESBoundObject* a_obj)
		{
			auto* dh = RE::TESDataHandler::GetSingleton();
			std::string best;
			int         bestN = 0;
			if (dh) {
				for (auto* c : dh->GetFormArray<RE::BGSConstructibleObject>()) {
					if (!c || c->createdItem != a_obj) {
						continue;
					}
					c->requiredItems.ForEachContainerObject([&](RE::ContainerObject& a_e) {
						auto* misc = a_e.obj ? a_e.obj->As<RE::TESObjectMISC>() : nullptr;
						const char* m = misc ? misc->GetModel() : nullptr;
						if (!m || !*m) {
							return RE::BSContainer::ForEachResult::kContinue;
						}
						std::string ml = m;
						std::transform(ml.begin(), ml.end(), ml.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
						const bool ingot = misc->HasKeywordString("VendorItemOreIngot") || ml.find("ingot") != std::string::npos;
						if (ingot && a_e.count > bestN) {
							bestN = a_e.count, best = m;
						}
						return RE::BSContainer::ForEachResult::kContinue;
					});
					if (!best.empty()) {
						break;
					}
				}
			}
			if (best.empty()) {
				if (auto* steel = RE::TESForm::LookupByID<RE::TESObjectMISC>(0x0005ACE5); steel && steel->GetModel()) {
					best = steel->GetModel();
				}
			}
			return best;
		}

		// What's forged by hand (everything else stays the game's, no card): swords, daggers and greatswords; armor and
		// shields of metal (a known metal keyword, or heavy armor)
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
				if (a_job.kind != he::Kind::Sword && a_job.kind != he::Kind::Dagger && a_job.kind != he::Kind::Greatsword) {
					a_why = fmt::format("a {}: only swords, daggers and greatswords are forged by hand", he::KindName(a_job.kind));
					return false;
				}
				if (w->IsBound()) {
					a_why = "a bound weapon";
					return false;
				}
				a_job.model = w->GetModel() ? w->GetModel() : "";
				a_job.armor = false;
				a_job.stat0 = w->attackDamage;
			} else if (auto* a = a_obj->As<RE::TESObjectARMO>()) {
				if (!cfg.armor) {
					a_why = "armor is off in the settings";
					return false;
				}
				using Slot = RE::BGSBipedObjectForm::BipedObjectSlot;
				if (a->HasPartOf(Slot::kRing) || a->HasPartOf(Slot::kAmulet) || a->HasKeywordString("ArmorJewelry") || a->IsClothing()) {
					a_why = "jewelry or clothing";
					return false;
				}
				a_job.slot = a->HasPartOf(Slot::kShield) || (a->formFlags & RE::TESObjectARMO::RecordFlags::kShield) ? 39 :
				             a->HasPartOf(Slot::kBody)                                                                 ? 32 :
				             a->HasPartOf(Slot::kHead) || a->HasPartOf(Slot::kHair)                                     ? 30 :
				             a->HasPartOf(Slot::kHands)                                                                ? 33 :
				             a->HasPartOf(Slot::kFeet)                                                                 ? 37 :
				                                                                                                         0;
				if (!a_job.slot) {
					a_why = "not a helmet, cuirass, gauntlets, boots or shield";
					return false;
				}
				if (!a_job.known && !a->IsHeavyArmor()) {
					a_why = "light armor with no metal keyword we know (leather, hide, fur, scale)";
					return false;
				}
				const char* m = a->worldModels[0].GetModel();
				if (!m || !*m) {
					m = a->worldModels[1].GetModel();
				}
				a_job.model = m ? m : "";
				a_job.armor = true;
				a_job.stat0 = a->armorRating / 100.0;
			} else {
				a_why = "not a weapon or armor";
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
			ShowCrafting(true);
		}

		void BuildScene()
		{
			smithy::Build();
			P.hammer = Scene::Add("clutter\\blacksmith\\blacksmithnovicehammer01.nif");
			P.tongs = Scene::Add("clutter\\blacksmith\\blacksmithnovicetongs01.nif");
			for (const auto id : { P.hammer, P.tongs }) {
				if (id >= 0) {
					Scene::Place(id, ToLab(hf::kAnvilFace), Quat{}, 1.0f);
					Scene::Hide(id, true);
				}
			}
			P.item = Scene::Add(g_job.model);
			if (P.item >= 0) {
				// (a weapon's sheath and its blood-on-the-edge: not the steel)
				Scene::HideShapes(P.item, { "scb", "scabbard", "edgeblood", "\\blood\\", "sheath", "swordholder" });
				Scene::Place(P.item, {}, Quat{}, 1.0f);
				Scene::Hide(P.item, true);
			}
			if (g_job.armor && !g_job.ingotModel.empty()) {
				P.ingot = Scene::Add(g_job.ingotModel);
				if (P.ingot >= 0) {
					Scene::Place(P.ingot, {}, Quat{}, 1.0f);
					Scene::Hide(P.ingot, true);
				}
			}
			Scene::SetShadowBox(ToLab({ 0.4, 0, -1.0 }), static_cast<float>(3.2 / kS), static_cast<float>(3.2 / kS));
		}

		void Begin(RE::TESBoundObject* a_obj)
		{
			std::lock_guard lk(g_mtx);
			if (Scene::IsOpen() || g_phase != Phase::Idle) {
				return;
			}
			Job         j;
			std::string why;
			if (!Forgeable(a_obj, j, why)) {
				spdlog::info("Crafted {} ({:08X}): the game's own ({})", a_obj->GetName() ? a_obj->GetName() : "?", a_obj->GetFormID(), why);
				return;
			}
			if (j.armor) {
				j.ingotModel = IngotModelOf(a_obj);
			}
			g_job = std::move(j);
			spdlog::info("Crafted {} ({:08X}): {} '{}', {} {} ({}), {} {:.0f}{}", g_job.name, a_obj->GetFormID(), g_job.armor ? "armor" : he::KindName(g_job.kind), g_job.model,
				g_job.metal.name, g_job.known ? "by its keyword" : "(no keyword we know: as steel)", g_job.keyword, g_job.armor ? "armor" : "damage", g_job.stat0,
				g_job.armor ? fmt::format(", slot {}, ingot '{}'", g_job.slot, g_job.ingotModel) : "");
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
			RE::SendHUDMessage::ShowHUDMessage(fmt::format("Hearthforge {}: the game's own {} is kept.", a_what, g_job.name).c_str());
			CloseWork();
		}

		// Once the item's mesh is in: the work, read from it
		void Prepare()
		{
			std::vector<Scene::MorphPart> base;
			if (!Scene::MorphBase(P.item, base)) {
				if (g_loadT > 6.0) {
					Fail("couldn't read this item's mesh");
				}
				return;
			}
			std::vector<hf::Part> parts(base.size());
			bool                  ok = false;
			if (!g_job.armor) {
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
				const auto  shape = he::DetectBlade(m, g_job.kind, fr, &log);
				spdlog::info("{}: {}", g_job.name, log);
				if (shape.y1 - shape.y0 < 0.05) {
					Fail("found no blade on this weapon's mesh");
					return;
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
						const double in[3] = { b.pos[v], b.pos[v + 1], b.pos[v + 2] };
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
				ok = g_work->BuildBlade(std::move(parts), shape.y0, shape.y1, shape.zc, g_job.metal);
			} else {
				for (std::size_t k = 0; k < base.size(); ++k) {
					auto&       pt = parts[k];
					const auto& b = base[k];
					pt.pos.resize(b.pos.size());
					for (std::size_t v = 0; v + 2 < b.pos.size(); v += 3) {
						const V w = kCm * V{ b.pos[v], b.pos[v + 1], b.pos[v + 2] } * kS;
						pt.pos[v] = static_cast<float>(w.x), pt.pos[v + 1] = static_cast<float>(w.y), pt.pos[v + 2] = static_cast<float>(w.z);
					}
					if (b.nrm.size() == b.pos.size()) {
						pt.nrm.resize(b.nrm.size());
						for (std::size_t v = 0; v + 2 < b.nrm.size(); v += 3) {
							const V n = kCm * V{ b.nrm[v], b.nrm[v + 1], b.nrm[v + 2] };
							pt.nrm[v] = static_cast<float>(n.x), pt.nrm[v + 1] = static_cast<float>(n.y), pt.nrm[v + 2] = static_cast<float>(n.z);
						}
					}
					pt.idx = b.idx;
				}
				ok = g_work->BuildArmor(std::move(parts), g_job.slot, g_job.metal);
				if (ok) {
					g_modelToLocal = g_work->frameR() * kCm;
				}
			}
			if (!ok) {
				Fail("found nothing to forge on this item's mesh");
				return;
			}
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
			const bool ingot = P.ingot >= 0 && w.untouched();
			Vec3       ilo, ihi;
			if (ingot && Scene::Bounds(P.ingot, ilo, ihi)) {
				// the recipe's own ingot, the size of the piece's metal (along, across, up), as it lies on the tongs
				const double ext[3] = { ihi.x - ilo.x, ihi.y - ilo.y, ihi.z - ilo.z };
				int          ax[3] = { 0, 1, 2 };  // its axes, longest first
				std::sort(ax, ax + 3, [&](int a, int b) { return ext[a] > ext[b]; });
				const auto& sz = w.ingot();  // along (y), across (x), up (z): metres
				V           e[3]{};
				e[ax[0]] = { 0, 1, 0 }, e[ax[1]] = { 1, 0, 0 }, e[ax[2]] = { 0, 0, 1 };
				hf::M3 mi = hf::M3::Cols(e[0], e[1], e[2]);  // its mesh's axes to the work's
				if (mi.Col(0).Cross(mi.Col(1)).Dot(mi.Col(2)) < 0) {
					mi = hf::M3::Cols(e[0] * (ax[1] == 0 ? -1.0 : 1.0), e[1] * (ax[1] == 1 ? -1.0 : 1.0), e[2] * (ax[1] == 2 ? -1.0 : 1.0));
				}
				const double want[3] = { sz[0], sz[1], sz[2] };
				double       f[3];
				for (int k = 0; k < 3; ++k) {
					const int slot = k == ax[0] ? 0 : k == ax[1] ? 1 : 2;
					f[k] = want[slot] / std::max(1e-3, ext[k] * kS) * ps.s;
				}
				const hf::M3 R = toLab * mi;
				const V      c{ (ilo.x + ihi.x) / 2, (ilo.y + ihi.y) / 2, (ilo.z + ihi.z) / 2 };
				const V      off = R * V{ c.x * f[0], c.y * f[1], c.z * f[2] };
				const Vec3   at = ToLab(ps.p);
				Scene::Place(P.ingot, { at.x - off.x, at.y - off.y, at.z - off.z }, [&] {
					const auto q = R.ToQuat();
					return Quat{ q.w, q.x, q.y, q.z };
				}(),
					1.0f);
				Scene::Stretch(P.ingot, static_cast<float>(f[0]), static_cast<float>(f[1]), static_cast<float>(f[2]));
				Scene::Hide(P.ingot, false);
				Scene::Hide(P.item, true);
				auto& lk = Scene::LookOf(P.ingot);
				lk.cookMode = 5;
				lk.cook[0] = static_cast<float>(w.meanHeat());
				lk.edge[0] = lk.edge[1] = 1;
				lk.edge[4] = -10, lk.edge[5] = 10, lk.edge[6] = -10, lk.edge[7] = 10;
				lk.edge[8] = static_cast<float>(w.scaleLook()), lk.edge[9] = 1.0f;
				const V    ex = toLab * V{ 1, 0, 0 } * (kS / ps.s), ey = toLab * V{ 0, 1, 0 } * (kS / ps.s), ez = toLab * V{ 0, 0, 1 } * (kS / ps.s);
				const Vec3 o = ToLab(ps.p);
				lk.cookRef[0] = static_cast<float>(o.x), lk.cookRef[1] = static_cast<float>(o.y), lk.cookRef[2] = static_cast<float>(o.z);
				for (int k = 0; k < 3; ++k) {
					const V& a = k == 0 ? ex : k == 1 ? ey : ez;
					lk.edge[12 + k * 4] = static_cast<float>(a.x), lk.edge[13 + k * 4] = static_cast<float>(a.y), lk.edge[14 + k * 4] = static_cast<float>(a.z);
				}
				return;
			}
			if (P.ingot >= 0) {
				Scene::Hide(P.ingot, true);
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
				Scene::Place(P.tongs, ToLab(t.p), LabQ(t.q), static_cast<float>(t.s));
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
			smithy::Fire(out, g_work ? g_work->fire() : 0.0);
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
							spdlog::info("  {} {:.0f}%", n, v * 100);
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
		void Apply()
		{
			if (g_applied || !g_work) {
				return;
			}
			g_applied = true;
			const int   q = g_work->card().qi;
			std::string name = g_resultName;
			auto*       got = Named::Give(g_job.obj, q, Config::Bonus(q), name);
			if (q != 1 && got == g_job.obj && !Named::EspLoaded()) {
				RE::SendHUDMessage::ShowHUDMessage("Hearthforge.esp isn't enabled: the game's own item is kept.");
			} else if (q != 1) {
				RE::SendHUDMessage::ShowHUDMessage(fmt::format("{} added", name).c_str());
			}
		}

		// ---------------------------------------------------------------- input
		bool g_lookDrag = false, g_rtWas = false;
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
			if (g_lookDrag && working) {
				w.Look(mx - g_lx, my - g_ly);
			}
			g_lx = mx, g_ly = my;
			for (const auto& pr : Overlay::TakePresses()) {
				if (pr.button == 1) {
					g_lookDrag = pr.down && !pr.onUi;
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
				if (!obj || !(obj->IsWeapon() || obj->IsArmor()) || !Config::Get().enabled) {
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
		Scene::Preload({ smithy::kMarker, "clutter\\blacksmith\\blacksmithnovicehammer01.nif", "clutter\\blacksmith\\blacksmithnovicetongs01.nif",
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
			return;
		}
		g_clock += dt;
		ProcessActs();
		if (g_phase == Phase::Idle || !g_work) {
			return;
		}
		if (auto* pc = RE::PlayerCharacter::GetSingleton(); pc && pc->IsInCombat() && g_phase != Phase::Result) {
			spdlog::info("In combat: left the forge, the game's own {} is kept", g_job.name);
			RE::SendHUDMessage::ShowHUDMessage("You're in a fight: the forge's own item is kept.");
			CloseWork();
			return;
		}
		static double s_undrawn = 0.0;
		s_undrawn = Overlay::SecondsSinceDrawn() > 1.0f ? s_undrawn + dt : 0.0;
		if (s_undrawn > 6.0) {
			s_undrawn = 0.0;
			spdlog::error("The forge couldn't draw for 6 s: closed, the game's own {} is kept", g_job.name);
			RE::SendHUDMessage::ShowHUDMessage("Hearthforge couldn't draw the smithy here, so the game's own item was kept. See Hearthforge.log.");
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
		V            glowAt;
		const double glow = g_phase == Phase::Loading ? 0.0 : w.workGlow(glowAt);
		const double flash = w.flashLight();
		// one lamp: the hot steel's glow, and a blow's flash where it landed (between them by how bright each is)
		const V      lampAt = hf::Lerp(glowAt, w.flashAt(), flash / (flash + glow + 1e-3));
		smithy::Place(w.fire(), &lampAt, glow + flash);
		std::vector<Render3D::Item> items = smithy::Items();
		Scene::SetMeshes(std::move(items));
		Scene::SetTone(1.1f, static_cast<float>(0.38 * Config::Get().glow), true);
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
