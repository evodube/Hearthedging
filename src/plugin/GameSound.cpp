// Hearthedging - sharpen by hand at Skyrim's grindstone.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
#include "GameSound.h"

#include "Config.h"

namespace GameSound
{
	namespace
	{
		struct Looping
		{
			RE::BSSoundHandle h;
			std::string       path;
		};
		std::unordered_map<std::string, Looping> g_loops;
		std::unordered_set<std::string>          g_missing;

		bool Make(RE::BSSoundHandle& a_h, const char* a_path)
		{
			auto* am = RE::BSAudioManager::GetSingleton();
			if (!am || g_missing.count(a_path)) {
				return false;
			}
			// the archives' own path, and the same under Data\ (some builds of the resource lookup want it so)
			for (const auto& p : { std::string(a_path), std::string("Data\\") + a_path }) {
				RE::BSResource::ID id;
				id.GenerateFromPath(p.c_str());
				am->GetSoundHandleByFile(a_h, id, 0x1A, 128);
				if (a_h.IsValid()) {
					return true;
				}
			}
			g_missing.insert(a_path);
			spdlog::warn("Sound: the game has no {} (it'll be silent)", a_path);
			return false;
		}

		float Level(float a_v, bool a_loop)
		{
			const auto& c = Config::Get();
			return c.sound ? std::clamp(a_v * (a_loop ? c.ambience : c.volume), 0.0f, 1.0f) : 0.0f;
		}
	}

	void Play(const char* a_path, float a_volume, float a_frequency)
	{
		const float v = Level(a_volume, false);
		if (v <= 0.001f) {
			return;
		}
		RE::BSSoundHandle h;
		if (Make(h, a_path)) {
			h.SetVolume(v);
			h.SetFrequency(std::clamp(a_frequency, 0.25f, 4.0f));
			h.Play();
		}
	}

	void Loop(const char* a_key, const char* a_path, float a_volume, float a_frequency)
	{
		const float v = Level(a_volume, true);
		auto&       l = g_loops[a_key];
		if (v <= 0.002f) {
			if (l.h.IsValid()) {
				l.h.FadeOutAndRelease(80);
				l.h = RE::BSSoundHandle{};
			}
			return;
		}
		if (!l.h.IsValid() || !l.h.IsPlaying() || l.path != a_path) {
			if (l.h.IsValid()) {
				l.h.Stop();
			}
			l.h = RE::BSSoundHandle{};
			l.path = a_path;
			if (!Make(l.h, a_path)) {
				return;
			}
			l.h.SetVolume(v);
			l.h.Play();
		}
		l.h.SetVolume(v);
		l.h.SetFrequency(std::clamp(a_frequency, 0.25f, 4.0f));
	}

	void StopAll()
	{
		for (auto& [k, l] : g_loops) {
			if (l.h.IsValid()) {
				l.h.Stop();
			}
			l.h = RE::BSSoundHandle{};
		}
	}
}
