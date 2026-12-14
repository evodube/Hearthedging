// Hearthedging - sharpen by hand at Skyrim's grindstone.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
#pragma once

#include <map>
#include <set>
#include <string>

// Data\SKSE\Plugins\Hearthedging.ini
namespace Config
{
	// our own sounds that can be turned up or down one by one (the game's own grindstone, bow and blade sounds follow
	// the game's sound settings): their names and what the settings page calls them
	inline constexpr const char* kSoundNames[] = { "ting", "tick", "whoosh", "thrum", "impact" };
	inline constexpr const char* kSoundLabels[] = { "A face ringing clean", "The brace twist and the serving", "A string let go", "A string set ringing", "An arrow striking" };

	struct Values
	{
		bool  enabled = true;   // off: the grindstone is the game's own, as if we weren't here
		bool  ask = true;       // ask Quick or By Hand after each improvement (off: always by hand)
		bool  maces = true;      // dress maces by hand (off: a mace's improvement is the game's own)
		bool  warhammers = true; // dress warhammers by hand (off: the game's own)

		// what it earns, on top of what the game's grindstone gave
		float tierStep = 0.1f;       // the improvement one tier is worth (the game's own: 0.1 a level)
		float beyondLegendary = 0.3f;  // what a full Legendary job adds past Legendary
		float handXP = 1.0f;           // Smithing XP for work by hand: this share of what the game gave for the improvement, times the Overall
		float levelXP = 10.0f;         // character XP (toward the next level) for work by hand, times the Overall

		// the view
		float tiltDeg = 40.0f;  // (the shared scene's; the grindstone sets its own camera)
		float zoom = 1.0f;      // > 1 closer

		// play
		float mouseSpeed = 1.0f;
		float uiScale = 0.8f;
		bool  sound = true;
		float master = 0.5f;         // all of it: the Sound slider up in the corner (1 as loud as it comes)
		float volume = 0.8f;         // the grindstone, the blade, the string
		float ambience = 0.8f;       // the wheel's loops
		float effectsVolume = 0.8f;  // menu clicks
		static constexpr float kSoundDefault = 0.8f;
		std::map<std::string, float> soundLevels;
		bool  hints = true;
		bool  tips = true;
		int   padStyle = 0;  // the controller's button names: 0 Xbox, 1 PlayStation
		bool  rumble = true; // the controller shakes with the work (a string popping off, the limb loading)

		// the look
		int   heatColours = 0;  // the steel colouring with heat (straw, bronze, blue): 0 every weapon, 1 only the game's own, 2 none
		bool  headHeat = false; // and on a mace's flanges or a warhammer's faces too (off: blades and axes only)
		float sparks = 1.0f;    // how many sparks fly (0 none)
		int   light = 0;        // the smithy's light: 0 the game's time of day, 1 always day, 2 always night
		bool  lantern = true;   // a lantern hung over the work

		// diagnostics
		bool debugOverlay = false;  // draws the edges and faces found
		bool logInput = false;
	};

	const Values& Get();
	Values&       Edit();
	void          Load();
	void          Save();
	bool          TipSeen(const char* a_name);
	void          MarkTipSeen(const char* a_name);
	void          ResetTips();
	// [Edges]: a weapon whose edge was found running onto its grip: its mesh's file name (no folder) and where the
	// edge really starts, as a share of the blade from the grip (0..1)
	float EdgeStart(const std::string& a_model);
}
