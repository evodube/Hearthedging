// Hearthedging - sharpen by hand at Skyrim's grindstone.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
#pragma once

// The game's own sounds, read from its archives by file (the grindstone's wheel and pedal, a blade drawn, a bow's
// string, the smithing menu's chime): nothing of Bethesda's ships with Hearthedging. Played through our own voices, so
// they sound while the game is paused and hushed (as the preview plays them).
namespace GameSound
{
	// sound\fx\... (a .wav or .xwm as the archives have it)
	void Play(const char* a_path, float a_volume, float a_frequency = 1.0f);
	// a loop kept going at a level (0 stops it), its pitch as asked
	void Loop(const char* a_key, const char* a_path, float a_volume, float a_frequency = 1.0f);
	void StopAll();

	inline constexpr const char* kGrind = "sound\\fx\\npc\\human\\bladegrind\\npc_human_bladegrind_lpm.wav";
	inline constexpr const char* kPedal = "sound\\fx\\npc\\human\\bladegrind\\npc_human_bladegrind_pedal_lp.wav";
	inline constexpr const char* kTake = "sound\\fx\\npc\\human\\blacksmith\\npc_human_blacksmith_forge_take_01.wav";
	inline constexpr const char* kShing = "sound\\fx\\wpn\\blade1hand\\wpn_blade1hand_draw_01.wav";
	inline constexpr const char* kShing2 = "sound\\fx\\wpn\\blade1hand\\wpn_blade1hand_draw_03.wav";
	inline constexpr const char* kFail = "sound\\fx\\ui\\ui_activatefail.wav";
	inline constexpr const char* kTwang = "sound\\fx\\wpn\\bow\\fire\\wpn_bow_fire_01.wav";
	inline constexpr const char* kTwang2 = "sound\\fx\\wpn\\bow\\fire\\wpn_bow_fire_02.wav";
	inline constexpr const char* kNock = "sound\\fx\\wpn\\bow\\nock\\wpn_bow_nock_01.wav";
	inline constexpr const char* kCreak = "sound\\fx\\wpn\\bow\\pull\\wpn_bow_pull_01_lpm.wav";
	inline constexpr const char* kBowDraw = "sound\\fx\\wpn\\bow\\wpn_bow_draw_01.wav";
	inline constexpr const char* kImprove = "sound\\fx\\ui\\smithing\\ui_smithing_improveweapon_01.wav";
	inline constexpr const char* kOpen = "sound\\fx\\ui\\blade\\open\\ui_menu_blade_open_01.wav";

	void Preload();  // read them all in (main thread), so the first of each isn't a frame late
}
