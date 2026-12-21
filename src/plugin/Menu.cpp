// Hearthforge - forge by hand at Skyrim's forge.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
//
// The settings page in SKSE Menu Framework (if it's installed): every INI setting, changed live, saved to the INI.
#include "Menu.h"
#include "Config.h"
#include "Lang.h"

#define _SILENCE_CXX17_CODECVT_HEADER_DEPRECATION_WARNING
#include "SKSEMenuFramework.h"

namespace Menu
{
	namespace
	{
		namespace UI = ImGuiMCP;

		bool g_dirty = false;

		void Hint(const char* a_english)
		{
			UI::TextDisabled("%s", Tr(a_english).c_str());
			UI::Spacing();
		}
		void Changed(bool a_changed) { g_dirty |= a_changed; }
		// a label in the player's language, the English kept as its id (so a translation doesn't move its setting)
		std::string L(const char* a_english) { return Tr(a_english) + "##" + a_english; }

		// a choice of a few, by name
		void Choice(const char* a_label, int& a_value, std::initializer_list<const char*> a_names)
		{
			const auto* names = a_names.begin();
			const int   n = static_cast<int>(a_names.size()), cur = std::clamp(a_value, 0, n - 1);
			if (UI::BeginCombo(L(a_label).c_str(), Tr(names[cur]).c_str())) {
				for (int k = 0; k < n; ++k) {
					if (UI::Selectable(L(names[k]).c_str(), cur == k)) {
						a_value = k;
						g_dirty = true;
					}
				}
				UI::EndCombo();
			}
		}

		void __stdcall Settings()
		{
			auto& v = Config::Edit();
			UI::SeparatorText("Hearthforge");
			Changed(UI::Checkbox(L("Forge by hand at the forge").c_str(), &v.enabled));
			Hint("Off: the forge is the game's own.");
			Changed(UI::Checkbox(L("Ask each time").c_str(), &v.ask));
			Changed(UI::Checkbox(L("Leave the forge at once after forging by hand").c_str(), &v.quickExit));
			Hint("After each item: Quick (the game's own) or Forge by Hand. Off: always by hand.");
			Changed(UI::Checkbox(L("Melee weapons").c_str(), &v.weapons));
			Hint("What's forged by hand: swords, daggers, greatswords, war axes, battleaxes, maces and warhammers. Everything else (bows, armor) is the game's own.");
			UI::SeparatorText(L("What it earns").c_str());
			Changed(UI::Checkbox(L("Forged weapons stay the game's own (tempered)").c_str(), &v.tempered));
			Hint("On: you get the game's own weapon, tempered to its grade's bonus and renamed, so OAR movesets and other mods that look for that weapon still know it. A Crude piece comes out plain. Off: a named copy in Hearthforge.esp, its own weapon. Weapons already made stay as they are.");
			Changed(UI::SliderFloat(L("Crude").c_str(), &v.crude, -50.0f, 0.0f, "%.0f%%"));
			Changed(UI::SliderFloat(L("Fine").c_str(), &v.fine, 0.0f, 50.0f, "%.0f%%"));
			Changed(UI::SliderFloat(L("Superb").c_str(), &v.superb, 0.0f, 75.0f, "%.0f%%"));
			Changed(UI::SliderFloat(L("Masterwork").c_str(), &v.masterwork, 0.0f, 100.0f, "%.0f%%"));
			Changed(UI::Checkbox(L("No better than one grade above your Smithing rank").c_str(), &v.rankCap));
			Hint("The weapon's damage at each quality, on top of the game's own. Plain is the game's own weapon.");
			Changed(UI::SliderFloat(L("Smithing experience").c_str(), &v.xp, 0.0f, 5.0f, "x%.2f"));
			Hint("Smithing experience for forging by hand, on top of what the game gives for the craft: the craft's own times this, more for a better grade (Crude half, Plain once, Fine 1.25, Superb 1.5, Masterwork twice). 0: none.");
			Changed(UI::SliderFloat(L("Level experience").c_str(), &v.levelXp, 0.0f, 5.0f, "x%.2f"));
			Hint("Experience toward your next character level for forging by hand, by the grade (Crude 2, Plain 5, Fine 8, Superb 12, Masterwork 20), times this. Smithing going up still counts toward your level as in the game. 0: none.");
			UI::SeparatorText(L("Controls and sound").c_str());
			Changed(UI::SliderFloat(L("Mouse speed").c_str(), &v.mouseSpeed, 0.2f, 3.0f, "%.2f"));
			Changed(UI::SliderFloat(L("Stick speed").c_str(), &v.stickSpeed, 0.2f, 3.0f, "%.2f"));
			Hint("How fast the controller's left stick moves the pointer.");
			Changed(UI::SliderFloat(L("Interface size").c_str(), &v.uiScale, 0.6f, 1.6f, "%.2f"));
			Changed(UI::SliderFloat(L("Glow").c_str(), &v.glow, 0.0f, 2.0f, "%.2f"));
			Hint("How much the hot steel and the fire bloom.");
			Choice(N_("The smithy's light"), v.light, { N_("The game's hour"), N_("Always day"), N_("Always night") });
			Changed(UI::Checkbox(L("Sound").c_str(), &v.sound));
			auto pctSlider = [](const char* a_label, float& a_v) {
				float pct = a_v * 100.0f;
				if (UI::SliderFloat(L(a_label).c_str(), &pct, 0.0f, 100.0f, "%.0f%%")) {
					a_v = pct / 100.0f;
					g_dirty = true;
				}
			};
			pctSlider(N_("Master"), v.master);
			for (int k = 0; k < Config::kKinds; ++k) {
				pctSlider(Config::kSoundKindNames[k], v.kinds[k]);
			}
			Changed(UI::Checkbox(L("Show what to do next").c_str(), &v.hints));
			Changed(UI::Checkbox(L("Controller rumble").c_str(), &v.rumble));
			{
				const char* styles[] = { "Xbox", "PlayStation" };
				if (UI::BeginCombo(L("Controller buttons").c_str(), styles[v.padStyle == 1 ? 1 : 0])) {
					for (int k = 0; k < 2; ++k) {
						if (UI::Selectable(styles[k], v.padStyle == k)) {
							v.padStyle = k;
							g_dirty = true;
						}
					}
					UI::EndCombo();
				}
			}
			{
				const std::string styles[] = { L("Forged"), L("Dear Diary"), L("Skyrim"), L("SkyUI") };
				if (UI::BeginCombo(L("Interface style").c_str(), styles[std::clamp(v.uiStyle, 0, 3)].c_str())) {
					for (int k = 0; k < 4; ++k) {
						if (UI::Selectable(styles[k].c_str(), v.uiStyle == k)) {
							v.uiStyle = k;
							g_dirty = true;
						}
					}
					UI::EndCombo();
				}
				Hint("How the forge's heat gauge, cards, bars and prompts look. Forged: its own bronze plate. Dear Diary: black pages in thin bronze frames, warm peach text. Skyrim: the game's own smoke-black bands and white type. SkyUI: flat black panels in thin grey lines, white type, the chosen one a light bar.");
			}
			UI::SeparatorText(L("Language").c_str());
			{
				const auto file = Lang::File();
				UI::TextDisabled("%s", (file.empty() ? TrF("{}: no translation file, the forge speaks English", Lang::Language())
				                                     : TrF("{}: {} lines from {}", Lang::Language(), Lang::Count(), file)).c_str());
				if (UI::Button(L("Reload the translation").c_str())) {
					Lang::Load();
				}
				Hint("Translations go in Data\\SKSE\\Plugins\\Hearthforge\\Translations (Hearthforge_ENGLISH.txt there is the template). Hearthforge.log lists the lines not translated yet.");
			}
			UI::Separator();
			Changed(UI::Checkbox(L("Debug: log the keys and buttons").c_str(), &v.logInput));
			UI::Spacing();
			UI::Separator();
			if (UI::Button(L("Save to Hearthforge.ini").c_str())) {
				Config::Save();
				g_dirty = false;
			}
			UI::SameLine();
			if (UI::Button(L("Undo changes").c_str())) {
				Config::Load();
				g_dirty = false;
			}
			if (g_dirty) {
				UI::SameLine();
				UI::TextDisabled("%s", Tr("(not saved yet: changes last until you quit)").c_str());
			}
		}
	}

	void Register()
	{
		if (!SKSEMenuFramework::IsInstalled()) {
			spdlog::info("SKSE Menu Framework not installed: settings are in Hearthforge.ini");
			return;
		}
		SKSEMenuFramework::SetSection("Hearthforge");
		SKSEMenuFramework::AddSectionItem("Settings", Settings);
		spdlog::info("Settings page added to SKSE Menu Framework");
	}
}
