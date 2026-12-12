// Hearthforge - forge by hand at Skyrim's forge.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
#pragma once

// The hand-forged items: empty weapons and armor in Hearthforge.esp, each made into a copy of the game's item the
// first time one of that quality is forged ("Masterwork Steel Sword": its damage or armor rating by the quality, its
// worth too), and kept in the SKSE co-save as what it was made from, so they stay what they are across saves. Each has
// its own tempering recipe in the plugin, filled from the game item's own, so it can be improved as that is.
namespace Named
{
	bool EspLoaded();
	void OnDataLoaded();
	// The game item just made (in the player's pack): swapped for the named one of this quality (0 Crude .. 4
	// Masterwork; Plain keeps the game's). a_name: what it's called now. Returns what the player has.
	RE::TESBoundObject* Give(RE::TESBoundObject* a_plain, int a_quality, float a_bonusPct, std::string& a_name);
	// what the item would be at a bonus: its damage, or its armor rating
	double StatOf(RE::TESBoundObject* a_item);
	double StatAt(RE::TESBoundObject* a_item, float a_bonusPct);

	void Save(SKSE::SerializationInterface* a_intfc);
	void Load(SKSE::SerializationInterface* a_intfc);
	void Revert(SKSE::SerializationInterface* a_intfc);
}
