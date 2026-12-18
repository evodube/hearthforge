// Hearthforge - forge by hand at Skyrim's forge.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
#pragma once

#include <map>
#include <set>
#include <string>
#include <vector>

#include "../sim/Forge.h"

// Data\SKSE\Plugins\Hearthforge.ini
namespace Config
{
	// the sounds' kinds, each with its own slider (as the preview's sound menu): their keys and what they're called
	inline constexpr const char* kSoundKinds[] = { "hammer", "fire", "bellows", "tongs", "quench", "menus" };
	inline constexpr const char* kSoundKindNames[] = { "Hammer", "Fire", "Bellows", "Tongs", "Quench & steam", "Menus" };
	inline constexpr int         kKinds = static_cast<int>(std::size(kSoundKinds));

	struct Values
	{
		bool enabled = true;  // off: the forge is the game's own, as if we weren't here
		bool ask = true;      // ask Quick or By Hand after each item (off: always by hand)
		bool quickExit = true;  // after forging by hand, leave the forge at once when its menu closes (off: the game's own way out)
		bool weapons = true;  // melee weapons by hand: swords, daggers, greatswords, war axes, battleaxes, maces, warhammers

		// what it earns: the weapon's damage at each quality, on top of the game's own (percent)
		float crude = -10.0f;
		float fine = 10.0f;
		float superb = 20.0f;
		float masterwork = 25.0f;
		float xp = 1.0f;  // Smithing experience for forging by hand, on top of the game's own for the craft (times the craft's own; 0 none)
		float levelXp = 1.0f;  // character (level) experience for forging by hand, by the grade, times this (0 none)
		bool  rankCap = true;  // no better than one above the smith's rank by their Smithing (Plain under 30, Fine 30, Superb 55, Masterwork 80)
		// its name: {quality} the quality, {name} the item's own (the player's language: Hearthforge_<LANG>.txt)
		std::string nameFormat = "{quality} {name}";
		bool  tempered = true;  // the forged weapon is the game's own, tempered to its grade's bonus and renamed (off: a named copy in Hearthforge.esp)

		// play
		float mouseSpeed = 1.0f;
		float stickSpeed = 1.0f;
		float uiScale = 0.8f;
		bool  sound = true;
		float master = 0.7f;
		float kinds[kKinds] = { 1.0f, 0.8f, 0.8f, 0.9f, 1.0f, 0.7f };
		bool  hints = true;
		int   padStyle = 0;  // the controller's button names: 0 Xbox, 1 PlayStation
		int   uiStyle = 0;   // the forge's interface: 0 Forged (its own), 1 Dear Diary, 2 Skyrim (the game's own), 3 SkyUI
		bool  rumble = true;
		int   light = 0;     // the smithy lit by the game's hour (0), always day (1), always night (2)

		// the look
		float glow = 1.0f;  // bloom
		float zoom = 1.0f;  // > 1 closer
		float tiltDeg = 40.0f;  // (the shared scene's; the forge sets its own camera)

		// the metals: a material keyword to how it works (the built-in table, and the INI's [Metals] on top)
		std::map<std::string, hf::Metal> metals;

		bool logInput = false;
		// (kept for the shared sound code: the forge has no per-sound levels)
		static constexpr float kSoundDefault = 1.0f;
		std::map<std::string, float> soundLevels;
	};

	const Values& Get();
	Values&       Edit();
	void          Load();
	void          Save();
	// the item's metal by its keywords (the first one in the table); known false: none was, it works as steel
	hf::Metal MetalOf(const std::vector<std::string>& a_keywords, bool& a_known);
	float     Bonus(int a_quality);  // percent, by quality (0 Crude .. 4 Masterwork)
}
