# Hearthforge

Forge by hand at Skyrim's forge, in SE, AE, 1.7 and GOG (one DLL). A sibling of Hearthedging and Hearthenchant: the
same renderer, overlay and input, and the game's own forge, anvil, tools, items and sounds.

Use a forge as always: pick the item in the game's own menu and craft it. Then choose **Quick** (the game's own item,
as it is) or **Forge by Hand**, which takes it to the smithy: the game's own forge marker (the forge, its bellows,
the anvil and the trough), in a yard of Whiterun's walls under the sky at the game's hour.

One heat a pass, three passes. In the fire, hold to work the bellows and push the work deeper (let go and it draws
back); bring it to its working heat and take it to the anvil. There, strike the glowing mark when the hammer is up:
a blow is judged where you clicked against the ring you see (True, Good, Glancing, Off the mark), and it only moves the
metal while it's hot enough. Then back to the fire for the next pass.

- **Blades** (swords, daggers, greatswords) start as a billet of their own steel: draw it out, bevel one edge, turn
  it over and bevel the other, then quench it at a cherry red in the trough (edge first, up and down, drawn out as the
  hissing dies).
- **Armor** (helmets, cuirasses, gauntlets, boots and shields of metal) starts as the recipe's own ingot: draw it out
  to a rough piece (half raised already), raise it to its shape, planish it smooth.

The **Overall** grades it: Crude (under 45%) 10% less damage or armor than the game's, Plain the game's own item, Fine
(70%) +10%, Superb (85%) +20%, Masterwork (94%) +25%. A graded piece becomes a named item ("Masterwork Steel Sword"):
one of the empty weapons and armor in `Hearthforge.esp`, made a copy of the game's item with its damage or armor rating
and worth by the grade, and kept in the SKSE co-save as what it was made from. Each has its own tempering recipe, filled
from the game item's own, so it improves at the grindstone or workbench as that does.

## Read from the item

Nothing is set per item. A blade's frame (which way is the tip, where the blade starts) comes from Hearthedging's
detection on the weapon's own mesh; its cross-sections, the billet and the marks from the blade itself. Armor's frame
comes from its ground object's own mesh (its thin way, its openings, a helmet's rim); the sheet, the ingot's size and the
marks from the plate. The metal (its working heat, how fast it heats and cools) comes from the item's material keyword,
from one table per keyword (`[Metals]` in the INI adds your own); a keyword it doesn't know works as steel. Bows, axes,
maces, warhammers, jewelry and leather stay the game's own.

## How it's built

- `src/sim/Forge.*` - the forging's rules, ported from the preview: plain C++, no game code. `tests/forge_test.cpp`
  plays it by script (a good smith and a sloppy one): `g++ -std=c++20 -O2 -Isrc/sim tests/forge_test.cpp
  src/sim/Forge.cpp -o forge_test && ./forge_test`.
- `src/sim/Detect.*`, `Wheel.*` - Hearthedging's blade detection (the weapon's frame).
- `src/plugin/Smith.cpp` - the game's side: the crafted item caught at the forge, the smithy, the work drawn (its own
  mesh read back and moved vertex by vertex, glowing by its heat), the sounds, sparks and steam; `SmithUi.inl` the HUD
  and cards; `Smithy.inl` the yard; `Named.cpp` the named items.
- `src/plugin/Scene.*`, `Render3D.*` - the shared renderer (with the work's moved vertices and hot iron added).
- `tools/make_esp.py` writes `Hearthforge.esp` and `src/plugin/EspIds.h`; `tools/translations.py` the translators'
  template.

Builds on GitHub Actions (Windows, CommonLibSSE-NG, vcpkg); `Actions > build > Run workflow` publishes the package to
the `dist` branch.

GPL-3.0 (LICENSE.txt). Nothing of Bethesda's ships with it: the meshes, textures and sounds are read from the game's
own archives.
