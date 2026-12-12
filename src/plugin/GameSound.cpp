// Hearthforge - forge by hand at Skyrim's forge.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
#include "GameSound.h"

#include "Audio.h"

namespace GameSound
{
	namespace
	{
		// a file's name without its folder or extension: its name in the bank
		std::string NameOf(const char* a_path)
		{
			std::string n = a_path;
			if (const auto sl = n.find_last_of("\\/"); sl != std::string::npos) {
				n = n.substr(sl + 1);
			}
			if (const auto dot = n.rfind('.'); dot != std::string::npos) {
				n.resize(dot);
			}
			return "g_" + n;
		}
	}

	void Play(const char* a_path, float a_volume, float a_frequency)
	{
		const auto name = NameOf(a_path);
		if (Audio::LoadGame(name, a_path)) {
			Audio::Play({ name, a_volume, a_frequency });
		}
	}

	void Loop(const char* a_key, const char* a_path, float a_volume, float a_frequency)
	{
		const std::string name = std::string("loop_") + a_key;
		if (Audio::LoadGame(name, a_path)) {
			Audio::SetLoop(name, a_volume, a_frequency);
		}
	}

	void StopAll() { Audio::StopAll(); }

	const char* PathOf(const std::string& a_name)
	{
		static const std::map<std::string, const char*> k = {
			{ "hammer1", "sound\\fx\\npc\\human\\blacksmithhammer\\npc_human_blacksmith_hammer_01.wav" },
			{ "hammer2", "sound\\fx\\npc\\human\\blacksmithhammer\\npc_human_blacksmith_hammer_02.wav" },
			{ "hammer3", "sound\\fx\\npc\\human\\blacksmithhammer\\npc_human_blacksmith_hammer_03.wav" },
			{ "hammer4", "sound\\fx\\npc\\human\\blacksmithhammer\\npc_human_blacksmith_hammer_04.wav" },
			{ "take1", "sound\\fx\\npc\\human\\blacksmith\\npc_human_blacksmith_forge_take_01.wav" },
			{ "take2", "sound\\fx\\npc\\human\\blacksmith\\npc_human_blacksmith_forge_take_02.wav" },
			{ "quench", "sound\\fx\\npc\\human\\blacksmith\\npc_human_blacksmith_forge_quench_01.wav" },
			{ "drop1", "sound\\fx\\npc\\human\\blacksmith\\npc_human_blacksmith_forge_quenchdrop_01.wav" },
			{ "drop2", "sound\\fx\\npc\\human\\blacksmith\\npc_human_blacksmith_forge_quenchdrop_02.wav" },
			{ "bellows", "sound\\fx\\obj\\obj_blacksmithforge.wav" },
			{ "water", "sound\\fx\\phy\\phy_water_m_01.wav" },
			{ "create", "sound\\fx\\ui\\smithing\\ui_smithing_creategeneric_01.wav" },
			{ "ok", "sound\\fx\\ui\\ui_menu_ok.wav" },
			{ "focus", "sound\\fx\\ui\\ui_menu_focus.wav" },
		};
		const auto it = k.find(a_name);
		return it != k.end() ? it->second : nullptr;
	}

	void Preload()
	{
		for (const char* n : { "hammer1", "hammer2", "hammer3", "hammer4", "take1", "take2", "quench", "drop1", "drop2", "bellows", "water", "create", "ok", "focus" }) {
			if (const char* p = PathOf(n)) {
				Audio::LoadGame(NameOf(p), p);
			}
		}
		Audio::LoadGame("loop_fire", kFireLoop);
		Audio::LoadGame("loop_embers", kEmbersLoop);
		Audio::LoadGame("loop_steam", kSteamLoop);
	}
}
