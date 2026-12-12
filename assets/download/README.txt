Hearthforge - forge by hand at Skyrim's forge (SE, AE, 1.7 and GOG)
=================================================================

Needs: SKSE64, Address Library for SKSE Plugins. Optional: SKSE Menu Framework (in-game settings).
Enable Hearthforge.esp (a light plugin: it holds the named items your hand-forged work becomes).

Use a forge as always: pick a sword, dagger, greatsword or a piece of metal armor in the game's own menu and craft it.
Then:
  - Quick: the game's own item, as it is.
  - Forge by Hand: the smithy, and you make it yourself. One heat a pass, three passes:
      Blades start as a billet of their own steel: draw it out, bevel one edge, turn it over and bevel the other,
      then bring it to a cherry red and quench it in the trough (edge first, up and down, out as the hissing dies).
      Armor starts as an ingot (the recipe's own): draw it out to a rough piece, raise it to its shape, planish it
      smooth.
    In the fire: hold to work the bellows and push it deeper; let go and it draws back. Bring it to its working heat
    (the green band), then Space to take it to the anvil. At the anvil: strike the glowing mark when the hammer is up.
    The result: Crude (10% less damage or armor than the game's), Plain (the game's own item), Fine (+10%),
    Superb (+20%) or Masterwork (+25%), named for it: "Masterwork Steel Sword". It improves at the grindstone or
    workbench as the game's own does.

Nothing is set per item: everything is read from it (its mesh, its weapon type or body slot, its material keyword,
its damage or armor rating), so modded weapons and armor work too. A material keyword the forge doesn't know works as
steel; add your own under [Metals] in the INI. Bows, axes, maces, jewelry and leather stay the game's own.

The game pauses while you work; the smithy, its sounds and its meshes are the game's own, read from its archives.

Controls
  Mouse            aim the hammer               Left button      strike (at the anvil); hold: bellows, plunge
  Space            to the anvil / back to the fire / to the trough
  Right-drag       look round      M   sound off and on      Enter   confirm      Esc / Tab   abandon (keeps the game's own)

Controller
  Left stick       the pointer     RT    strike; hold: bellows, plunge     A or X   to the anvil / back to the fire
  LT + stick       look round      Start   confirm     B   abandon     View   sound off and on

Settings: Data\SKSE\Plugins\Hearthforge.ini (or SKSE Menu Framework > Hearthforge).
Hearthforge.log (My Games\Skyrim Special Edition\SKSE) says what it read from each item.
