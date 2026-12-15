# Hearthforge

Forge by hand at Skyrim's forge, in SE, AE, 1.7 and GOG (one DLL). A sibling of Hearthedging and Hearthenchant: the
same renderer, overlay and input, and the game's own forge, anvil, tools, items and sounds.

Use a forge as always: pick a melee weapon (a sword, dagger, greatsword, war axe, battleaxe, mace, warhammer, pick, or a modded spear, pike, glaive, halberd or scythe) in the
game's own menu and craft it.
Then choose **Quick** (the game's own weapon, as it is) or **Forge by Hand**, which takes it to the smithy: the game's own forge marker (the forge, its bellows,
the anvil and the trough), in a yard of Whiterun's walls under the sky at the game's hour.

One heat a pass, three passes. In the fire, hold to work the bellows and push the work deeper (let go and it draws
back); bring it to its working heat and take it to the anvil. There, strike the glowing mark when the hammer is up:
a blow is judged where you clicked against the ring you see (True, Good, Glancing, Off the mark), and it only moves the
metal while it's hot enough. Then back to the fire for the next pass.

A blade (sword, dagger, greatsword) starts as a billet of its own steel: draw it out, bevel one edge, turn it over and
bevel the other, then quench it at a cherry red in the trough (edge first, up and down, drawn out as the hissing dies).

A head (war axe, battleaxe, mace, warhammer) starts gathered round its eye: short, as tall and as thick as the eye. Each
way it reaches out from the haft (an axe's bit and its poll, a warhammer's face and its back, a mace's flanges, a pick's spikes) is a
part of it that lies across the anvil in turn, the eye over the edge: draw them out, dress one face (an axe's bit
thinned, a warhammer squared, a mace's flanges trued), turn it over and dress the other, then quench it (an axe edge
first, a mace or warhammer head first). The haft is fitted at the end, as a blade's hilt is.

The **Overall** grades it: Crude (under 45%) 10% less damage than the game's, Plain the game's own weapon, Fine (70%)
+10%, Superb (85%) +20%, Masterwork (94%) +25%. By default a graded weapon stays the game's own weapon, tempered to its
grade's bonus and renamed ("Masterwork Steel Sword"), so OAR movesets and other mods that look for that weapon still know
it; a Crude piece comes out plain, as tempering can't go below the game's own. With `Tempered = 0` it becomes a named
weapon instead: one of the 512 empty weapons in `Hearthforge.esp`, made a copy of the game's weapon with its damage and
worth by the grade, and kept in the SKSE co-save as what it was made from. Each has its own tempering recipe, filled from
the game weapon's own, so it improves at the grindstone as that does.

## Read from the item

Nothing is set per item. A blade's frame (which way is the tip, where the blade starts) comes from Hearthedging's
detection on the weapon's own mesh; its cross-sections, the billet and the marks from the blade itself. A head's the
same way: an axe's frame and which side its bits face from the blade detection, a mace's or warhammer's frame, its
head's span and its flanges from the blunt detection; the haft's line, the eye and how far each part reaches out from
the head's own sections. The metal (its working heat, how fast it heats and cools) comes from the weapon's material
keyword, from one table per keyword (`[Metals]` in the INI adds your own); a keyword it doesn't know works as steel.
Bows, crossbows and all armor stay the game's own.

## How it's built

- `src/sim/Forge.*` - the forging's rules, ported from the preview: plain C++, no game code. `tests/forge_test.cpp`
  plays it by script (a good smith and a sloppy one): `g++ -std=c++20 -O2 -Isrc/sim tests/forge_test.cpp
  src/sim/Forge.cpp -o forge_test && ./forge_test`.
- `src/sim/Detect.*`, `Wheel.*` - Hearthedging's blade and blunt detection (the weapon's frame).
- `src/plugin/Smith.cpp` - the game's side: the crafted item caught at the forge, the smithy, the work drawn (its own
  mesh read back and moved vertex by vertex, glowing by its heat), the sounds, sparks and steam; `SmithUi.inl` the HUD
  and cards; `Smithy.inl` the yard; `Named.cpp` the named weapons.
- `src/plugin/Scene.*`, `Render3D.*` - the shared renderer (with the work's moved vertices and hot iron added).
- `tools/make_esp.py` writes `Hearthforge.esp` and `src/plugin/EspIds.h`; `tools/translations.py` the translators'
  template.

Builds on GitHub Actions (Windows, CommonLibSSE-NG, vcpkg); `Actions > build > Run workflow` publishes the package to
the `dist` branch.

GPL-3.0 (LICENSE.txt). Nothing of Bethesda's ships with it: the meshes, textures and sounds are read from the game's
own archives.
