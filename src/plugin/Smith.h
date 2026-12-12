// Hearthforge - forge by hand at Skyrim's forge.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
#pragma once

// The forge: use it as always, pick the item in the game's own menu and craft it. Then Hearthforge asks Quick (the
// game's own item, as it is) or Forge by Hand, which takes it to the smithy, as the preview plays it: heat it in the
// fire with the bellows, strike the glowing marks on the anvil, quench it in the trough. Melee weapons only: a blade,
// or an axe's, mace's or warhammer's head. A Fine, Superb or Masterwork weapon comes out named for it, its damage above
// the game's; a Crude one below. The game pauses while you work.
namespace Smith
{
	void OnDataLoaded();
	void OnGameLoaded();
	void Tick(float a_dt);  // every frame while the smithy is open, from its menu (main thread)
	void Abort();           // something failed: close it (the game's own item is kept)
	void SetupUi(float a_screenH);
	void DrawUi();          // ImGui, inside Present
}
