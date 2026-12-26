// Hearthforge - forge by hand at Skyrim's forge.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
#pragma once

// The hand-forged weapons: empty weapons in Hearthforge.esp, each made into a copy of the game's weapon the first time
// one of that quality is forged ("Masterwork Steel Sword": its damage by the quality, its worth too), and kept in the
// SKSE co-save as what it was made from, so they stay what they are across saves. Each has its own tempering recipe in
// the plugin, filled from the game weapon's own, so it can be improved as that is.
namespace Named
{
	bool EspLoaded();
	void OnDataLoaded();
	// The game item just made (in the player's pack): swapped for the named one of this quality (0 Crude .. 4
	// Masterwork; Plain keeps the game's). a_name: what it's called now. Returns what the player has.
	RE::TESBoundObject* Give(RE::TESBoundObject* a_plain, int a_quality, float a_bonusPct, std::string& a_name);
	// The game item just made: kept as the game's own, one of them tempered to this bonus (its health: the game adds
	// kDamagePerHealth damage per 1.0 over 1.0) and renamed a_name. Crude and Plain: left as they are. Returns it.
	RE::TESBoundObject* Temper(RE::TESBoundObject* a_plain, int a_quality, float a_bonusPct, std::string& a_name);
	// What a weapon of this grade is called ("Masterwork Steel Sword"), by the settings' name format and the language
	std::string Called(int a_quality, const std::string& a_name);
	// The forged weapons in the player's pack kept from stacking with others at the same tempering (hf::GradeHealth): after the
	// grindstone, which sets their health anew, and on a save loaded (those forged before this was done). Main thread.
	void KeepApart();
	// what the weapon would be at a bonus: its damage
	double StatOf(RE::TESBoundObject* a_item);
	double StatAt(RE::TESBoundObject* a_item, float a_bonusPct);

	void Save(SKSE::SerializationInterface* a_intfc);
	void Load(SKSE::SerializationInterface* a_intfc);
	void Revert(SKSE::SerializationInterface* a_intfc);
}
