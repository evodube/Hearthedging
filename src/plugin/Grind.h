// Hearthedging - sharpen by hand at Skyrim's grindstone.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
#pragma once

// The grindstone: use it as always, pick a weapon in the game's own menu and improve it. Then Hearthedging asks Quick
// (the game's own improvement, as it is) or Sharpen by Hand, which brings the weapon to the stone: a blade's edges
// ground keen, a mace's flanges or a warhammer's faces dressed flat. Doing it well earns a tier above what the game
// gave; blueing the steel costs one. The world keeps running (a fight drops you out, keeping the game's own).
namespace Grind
{
	void OnDataLoaded();
	void OnGameLoaded();
	void Tick(float a_dt);  // every frame while the grindstone is open, from its menu (main thread)
	void Abort();           // something failed: close it (the game's own improvement is kept)
	void SetupUi(float a_screenH);
	void DrawUi();          // ImGui, inside Present
}
