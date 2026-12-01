// Hearthedging - sharpen by hand at Skyrim's grindstone.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
#pragma once

#include "Wheel.h"

#include <vector>

// Finding what to work on any weapon's own mesh, the game's or a mod's: the blade's edges (one or two, how far they run,
// and their shape), or a mace's flanges and a warhammer's face and back. No lists of weapons: the mesh decides.
// Read in the weapon's own model space (game units, Skyrim weapons run along +y with the tip or head up) and handed
// back in a "canonical" frame in metres: y along the blade toward the tip, x across it, z through its thickness.
namespace he
{
	struct Mesh
	{
		std::vector<double> p;    // x y z per vertex (model space, game units)
		std::vector<int>    tri;  // three per triangle
		// the weapon's blood-on-the-edge shapes (hidden until it draws blood; most weapons, the game's and mods', have
		// them): where its maker put blood is on the blade. x y z per vertex, as p; empty if it has none
		std::vector<double> blood;
		std::size_t         Count() const { return p.size() / 3; }
	};

	struct Frame  // canonical (metres) = scale * (m * model) ; m a signed permutation
	{
		double m[3][3]{ { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
		double scale = 0.01428;
		void   Apply(const double* a_in, double* a_out) const;
	};

	inline constexpr double kUnit = 0.01428;  // metres in a game unit

	// a_kind from the game's weapon type (sword, dagger, war axe, battleaxe...). edges empty: it can't be worked here.
	BladeShape DetectBlade(const Mesh& a_mesh, Kind a_kind, Frame& a_frame, std::string* a_log = nullptr);
	// maces and warhammers: the head's frame is y up the haft, x the head's long way
	BluntShape DetectBlunt(const Mesh& a_mesh, Kind a_kind, Frame& a_frame, std::string* a_log = nullptr);

	bool DetectSelfTest();
}
