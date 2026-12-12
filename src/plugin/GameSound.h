// Hearthforge - forge by hand at Skyrim's forge.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
#pragma once

// The game's own sounds, read from its archives by file (the smithy's: the hammer on the anvil, the tongs, the quench,
// the bellows, the fire): nothing of Bethesda's ships with Hearthforge. Played through our own voices, so they sound
// while the game is paused (as the preview plays them).
namespace GameSound
{
	// sound\fx\... (a .wav or .xwm as the archives have it)
	void Play(const char* a_path, float a_volume, float a_frequency = 1.0f);
	// a loop kept going at a level (0 stops it), its pitch as asked
	void Loop(const char* a_key, const char* a_path, float a_volume, float a_frequency = 1.0f);
	void StopAll();

	// the preview's names for them
	const char* PathOf(const std::string& a_name);  // hammer1..4, take1, take2, quench, drop1, drop2, bellows, water, create, ok, focus
	inline constexpr const char* kFireLoop = "sound\\fx\\fx\\fire\\fx_fire_medium_01_lp.wav";
	inline constexpr const char* kEmbersLoop = "sound\\fx\\fx\\fire\\fx_fire_embers_02_lp.wav";
	inline constexpr const char* kSteamLoop = "sound\\fx\\amb\\steam\\amb_steam_01_lp.wav";

	void Preload();  // read them all in (main thread), so the first of each isn't a frame late
}
