Hearthedging - sharpen by hand at Skyrim's grindstone (SE, AE and GOG)
======================================================================

Needs: SKSE64, Address Library for SKSE Plugins. Optional: SKSE Menu Framework (in-game settings).
No plugin (.esp) to enable.

Use a grindstone as always and improve a weapon in the game's own menu. Then:
  - Quick: the game's own improvement, as it is.
  - Sharpen by Hand (Dress by Hand for maces and warhammers): the weapon goes to the stone and you do it yourself.
    Bring every edge (every face) to 100% without blueing the steel and it's one tier above what your Smithing allows;
    past Legendary, more again. Blue the steel and it's one tier below.
    At Legendary the true angle is narrower, the steel heats faster, and a 100% only goes beyond with not one spot blued.
  - Restring by Hand (bows and crossbows): take the old string off, hook the new one on and flex the limbs to seat it,
    twist it to the brace gauge's notch, wax it, serve its middle. A perfect restring is one tier above; an
    overstressed limb one below.

Every weapon works, your mods' too: the edges (and a mace's flanges, a warhammer's faces) are found from its own mesh.
The game pauses while you work at the stone, its own sounds hushed; the grindstone, blade and bow sounds are the
game's own, read from its archives.

Controls
  Space (hold)     pump the treadle: keep the stone in the green, where it sings
  Mouse            left and right: along the edge, heel to tip; up and down: the angle (heads: keep it square)
  Left button      press it to the stone          Right button   feather-light
  W (hold)         water on the stone: cools the steel
  F                turn the blade over (the next face)      Q (hold)   look along the edge
                   (F taken by another mod's hotkey? Change it: TurnKey in the INI, or the settings page)
  C                the view       Enter   done       Tab / Esc   stop (keeps the game's own)

  Restringing
  Left button      your hand: hold it on a loop to grab it, pull it out of the nock's ring (off) or into it (on)
  Left button      + circle: twist the string (clockwise shorter, anticlockwise longer); + drag: rub the wax,
                   circle the middle of the string to serve it
  Wheel, E / Q     a twist in or out (Shift: a quarter)      Space   set the brace height

Controller
  Left stick       the mouse        A (hold)   the treadle      RT   press      LT   feather-light
  RB (hold)        water            Y   turn / next face          D-pad up   the view     Start   done     B   stop
  Restringing: RT your hand (circle the stick to twist and serve), A pluck the string, Y set the brace height,
  D-pad up / down a twist in or out. Rumble: Rumble in the INI.

Settings: Data\SKSE\Plugins\Hearthedging.ini (or SKSE Menu Framework > Hearthedging).
Hearthedging.log (My Games\Skyrim Special Edition\SKSE) says what it found on each weapon.
