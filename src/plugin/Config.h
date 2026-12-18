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

	// the keys the blade can be turned with: DirectInput scan codes and their names. Not the grindstone's own (Space, W,
	// Q, C, Enter, Tab, Esc).
	struct KeyName
	{
		int         code;
		const char* name;
	};
	inline constexpr KeyName kTurnKeys[] = {
		{ 0x21, "F" }, { 0x1E, "A" }, { 0x30, "B" }, { 0x20, "D" }, { 0x12, "E" }, { 0x22, "G" }, { 0x23, "H" }, { 0x17, "I" },
		{ 0x24, "J" }, { 0x25, "K" }, { 0x26, "L" }, { 0x32, "M" }, { 0x31, "N" }, { 0x18, "O" }, { 0x19, "P" }, { 0x13, "R" },
		{ 0x1F, "S" }, { 0x14, "T" }, { 0x16, "U" }, { 0x2F, "V" }, { 0x2D, "X" }, { 0x15, "Y" }, { 0x2C, "Z" },
		{ 0x02, "1" }, { 0x03, "2" }, { 0x04, "3" }, { 0x05, "4" }, { 0x06, "5" }, { 0x07, "6" }, { 0x08, "7" }, { 0x09, "8" },
		{ 0x0A, "9" }, { 0x0B, "0" },
	};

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
		int   uiStyle = 0;   // the interface's look: 0 Forged (its own), 1 Dear Diary, 2 Skyrim (the game's own), 3 SkyUI
		int   turnKey = 0x21;  // turns the blade over (the next face): a scan code, one of kTurnKeys (F)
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
	const char*   TurnKeyName();  // the turn key, as the hints name it
	void          Load();
	void          Save();
	bool          TipSeen(const char* a_name);
	void          MarkTipSeen(const char* a_name);
	void          ResetTips();
	// [Edges]: a weapon whose edge was found running onto its grip: its mesh's file name (no folder) and where the
	// edge really starts, as a share of the blade from the grip (0..1)
	float EdgeStart(const std::string& a_model);
}
