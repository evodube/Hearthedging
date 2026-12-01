// Hearthedging - sharpen by hand at Skyrim's grindstone.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
#include "GameSound.h"

#include "Audio.h"

namespace GameSound
{
	namespace
	{
		// a file's name without its folder or extension: its name in the bank
		std::string NameOf(const char* a_path)
		{
			std::string n = a_path;
			if (const auto sl = n.find_last_of("\\/"); sl != std::string::npos) {
				n = n.substr(sl + 1);
			}
			if (const auto dot = n.rfind('.'); dot != std::string::npos) {
				n.resize(dot);
			}
			return "g_" + n;
		}
	}

	void Play(const char* a_path, float a_volume, float a_frequency)
	{
		const auto name = NameOf(a_path);
		if (Audio::LoadGame(name, a_path)) {
			Audio::Play({ name, a_volume, a_frequency });
		}
	}

	void Loop(const char* a_key, const char* a_path, float a_volume, float a_frequency)
	{
		const std::string name = std::string("loop_") + a_key;
		if (Audio::LoadGame(name, a_path)) {
			Audio::SetLoop(name, a_volume, a_frequency);
		}
	}

	void StopAll() { Audio::StopAll(); }

	void Preload()
	{
		for (const char* p : { kTake, kShing, kShing2, kFail, kTwang, kTwang2, kNock, kBowDraw, kImprove, kOpen }) {
			Audio::LoadGame(NameOf(p), p);
		}
		Audio::LoadGame("loop_grind", kGrind);
		Audio::LoadGame("loop_pedal", kPedal);
		Audio::LoadGame("loop_creak", kCreak);
	}
}
