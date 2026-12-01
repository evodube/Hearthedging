# Hearthedging

Sharpen by hand at Skyrim's grindstone, as in Kingdom Come: Deliverance, in SE, AE and GOG. A sibling of Hearthcooking
and Hearthbrew: the same renderer, overlay and input, and the game's own grindstone, weapons and sounds.

Use a grindstone as always and improve a weapon in the game's own menu. Then:

- **Quick** keeps the game's own improvement, as it is.
- **Sharpen by Hand** (**Dress by Hand** for maces and warhammers, **Restring by Hand** for bows and crossbows) brings
  the weapon to the stone, where you do it yourself, the game paused and hushed around you.

| | What you do | What you read it from |
| --- | --- | --- |
| Blades (swords, daggers, axes) | Pump the treadle to keep the stone singing, press the edge to it, draw it heel to tip at the right angle until every stretch is keen; turn it over for the other edge | The sparks (a long golden tail is right, short red ones too steep), the edge's colour as it heats |
| Maces and warhammers | Press each flange (face) to the stone held square until its dents are gone; rocking it rounds it over | The sparks, the face coming up bright |
| Bows and crossbows | Pull the old string's loops off the nocks (a frayed one sheds, a stuck one needs wiggling, a rotten one snaps), hook the new string on and flex the limbs to seat it, twist it until it touches the brace gauge's notch, wax it end to end, serve its middle | The limbs creaking as they load, the string slipping out of line, its note as it tightens |

## What it earns

Your Smithing sets the tier, as the game's grindstone does. Every edge (or face) at 100% without blueing the steel earns
one tier above it (`TierStep`), past Legendary more again (`BeyondLegendary`); blued steel costs a tier. A bow restrung
perfectly (seated first time, the brace height on the notch, waxed loop to loop, served tight) earns the same; a limb
overstressed (bent too far, too long) costs a tier. At Legendary
the true angle is narrower, the steel heats faster, and a 100% only goes beyond with not one spot blued (a head only
with its faces kept truly flat).

## Every weapon

There are no weapon lists: the edges are found from the weapon's own mesh (read back from the graphics card), one or
two, how far they run and their shape, and a mace's flanges or a warhammer's face and back. The game's weapon type says
what it is. `Hearthedging.log` says what was found; `[Edges]` in the INI fixes an edge that ran onto a grip.
If a weapon a mod adds shows its heat colours in odd places, the settings can keep them to the game's own weapons
(or turn them off); the heat bar shows the heat either way.

## How it's built

- `src/sim/Wheel` - the rules, plain C++ with no game code: the stone and treadle, each spot along each edge, heat and
  temper, the angle, dressing faces, and the grade. `src/sim/Detect` finds edges and faces on any mesh.
  `tests/wheel_test.cpp` plays careful and careless smiths at Exquisite and Legendary by script.
- `src/plugin` - the SKSE plugin. `Grind` watches the grindstone, runs the work and its interface; `Scene` and
  `Render3D` draw the game's own grindstone and the weapon (Hearthcooking's renderer, with steel's temper colours added,
  and a skinned bow bent on its own bones); `Bow.inl` is the restringing, its cord and tools made in code;
  `GameSound` reads the game's own grindstone, blade and bow sounds from its archives and plays them over the paused game.
- `tools/make_sounds.py` synthesizes Hearthedging's few own sounds.

Built by CI on Windows: every push runs the tests and compiles the plugin; running the workflow by hand publishes the
package to the `dist` branch.

```
g++ -std=c++20 -O2 -o build/wheel_test tests/wheel_test.cpp src/sim/Wheel.cpp src/sim/Detect.cpp && ./build/wheel_test
```

Requires SKSE64 and Address Library for SKSE Plugins. SKSE Menu Framework is optional (settings page); everything is
also in `Hearthedging.ini`. One DLL for SE 1.5.97, AE 1.6.x and 1.7.104 (SKSE 2.3.x), Steam and GOG. Not for Skyrim VR.

## Credits

- Interface fonts: Barlow Condensed, IM Fell English, Fondamento (SIL Open Font License, see `assets/fonts`).
- Settings page: SKSE Menu Framework header (MIT).
- The renderer, overlay and input plumbing come from Hearthcooking, Hearthbrew and Skyrim Yacht.

GPL-3.0 (LICENSE.txt).
