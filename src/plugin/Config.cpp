// Hearthedging - sharpen by hand at Skyrim's grindstone.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
#include "Config.h"
#include "UiLook.h"
#include "Ini.h"

namespace Config
{
	namespace
	{
		Values      g_values;
		std::set<std::string> g_tipsSeen;
		Ini::File   g_ini{ "Hearthedging.ini" };  // (read and written as a file: see Ini.h)

		std::string Str(const char* a_section, const char* a_key, const char* a_def)
		{
			std::string s = g_ini.Get(a_section, a_key, a_def);
			if (const auto c = s.find_first_of(";#"); c != std::string::npos) {
				s.resize(c);
			}
			while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) {
				s.pop_back();
			}
			return s;
		}
		float Float(const char* a_section, const char* a_key, float a_def)
		{
			const auto s = Str(a_section, a_key, "");
			if (s.empty()) {
				return a_def;
			}
			try {
				return std::stof(s);
			} catch (...) {
				return a_def;
			}
		}
		bool Bool(const char* a_section, const char* a_key, bool a_def)
		{
			const auto s = Str(a_section, a_key, "");
			if (s.empty()) {
				return a_def;
			}
			return s == "1" || _stricmp(s.c_str(), "true") == 0 || _stricmp(s.c_str(), "on") == 0;
		}
	}

	const Values& Get() { return g_values; }

	const char* TurnKeyName()
	{
		for (const auto& k : kTurnKeys) {
			if (k.code == g_values.turnKey) {
				return k.name;
			}
		}
		return "F";
	}

	bool TipSeen(const char* a_name) { return g_tipsSeen.count(a_name) > 0; }
	void MarkTipSeen(const char* a_name)
	{
		if (g_tipsSeen.insert(a_name).second) {
			if (!g_ini.Set("Tips", a_name, "1")) {
				spdlog::error("Could not save the tips seen: {}", g_ini.LastError());
			}
		}
	}
	void ResetTips()
	{
		g_tipsSeen.clear();
		if (!g_ini.RemoveSection("Tips")) {
			spdlog::error("Could not reset the tips: {}", g_ini.LastError());
		}
	}
	Values&       Edit() { return g_values; }

	void Save()
	{
		const auto& v = g_values;
		std::vector<std::tuple<std::string, std::string, std::string>> puts;
		auto put = [&puts](const char* a_section, const char* a_key, const std::string& a_value) {
			puts.emplace_back(a_section, a_key, a_value);
		};
		auto f = [](float a_v) { return fmt::format("{:.2f}", a_v); };
		put("General", "Enabled", v.enabled ? "1" : "0");
		put("General", "Ask", v.ask ? "1" : "0");
		put("General", "DressMaces", v.maces ? "1" : "0");
		put("General", "DressWarhammers", v.warhammers ? "1" : "0");
		put("Rewards", "TierStep", f(v.tierStep));
		put("Rewards", "BeyondLegendary", f(v.beyondLegendary));
		put("Rewards", "HandXP", f(v.handXP));
		put("Rewards", "LevelXP", f(v.levelXP));
		put("View", "Zoom", f(v.zoom));
		put("Play", "MouseSpeed", f(v.mouseSpeed));
		put("Play", "UiScale", f(v.uiScale));
		put("Play", "Sound", v.sound ? "1" : "0");
		put("Play", "Master", f(v.master));
		put("Play", "Volume", f(v.volume));
		put("Play", "Ambience", f(v.ambience));
		put("Play", "EffectsVolume", f(v.effectsVolume));
		for (const auto& [name, lv] : v.soundLevels) {
			put("Sounds", name.c_str(), f(lv));
		}
		put("Play", "Hints", v.hints ? "1" : "0");
		put("Play", "Rumble", v.rumble ? "1" : "0");
		put("Play", "Tips", v.tips ? "1" : "0");
		put("Play", "ControllerButtons", v.padStyle == 1 ? "PlayStation" : "Xbox");
		put("Look", "Interface", UiLook::kIni[std::clamp(v.uiStyle, 0, 3)]);
		put("Play", "TurnKey", TurnKeyName());
		put("Look", "HeatColours", v.heatColours == 1 ? "Game" : v.heatColours == 2 ? "Off" : "All");
		put("Look", "HeadHeatColours", v.headHeat ? "1" : "0");
		put("Look", "Sparks", f(v.sparks));
		put("Look", "Light", v.light == 1 ? "Day" : v.light == 2 ? "Night" : "Game");
		put("Look", "Lantern", v.lantern ? "1" : "0");
		put("Debug", "LogInput", v.logInput ? "1" : "0");
		put("Debug", "Overlay", v.debugOverlay ? "1" : "0");
		const bool ok = g_ini.Change([&puts](Ini::File::Edit& a_e) {
			for (const auto& [sec, key, val] : puts) {
				a_e.Set(sec, key, val);
			}
		});
		if (ok) {
			spdlog::info("Settings saved to {}", Ini::File::Text(g_ini.Path()));
		} else {
			spdlog::error("Settings NOT saved: {}", g_ini.LastError());
		}
	}

	void Load()
	{
		g_ini.Load();
		Values v;
		v.enabled = Bool("General", "Enabled", v.enabled);
		v.ask = Bool("General", "Ask", v.ask);
		v.maces = Bool("General", "DressMaces", v.maces);
		v.warhammers = Bool("General", "DressWarhammers", v.warhammers);
		v.tierStep = std::clamp(Float("Rewards", "TierStep", v.tierStep), 0.0f, 1.0f);
		v.beyondLegendary = std::clamp(Float("Rewards", "BeyondLegendary", v.beyondLegendary), 0.0f, 3.0f);
		v.handXP = std::clamp(Float("Rewards", "HandXP", v.handXP), 0.0f, 5.0f);
		v.levelXP = std::clamp(Float("Rewards", "LevelXP", v.levelXP), 0.0f, 200.0f);
		v.zoom = std::clamp(Float("View", "Zoom", v.zoom), 0.5f, 2.0f);
		v.mouseSpeed = std::clamp(Float("Play", "MouseSpeed", v.mouseSpeed), 0.1f, 5.0f);
		v.uiScale = std::clamp(Float("Play", "UiScale", v.uiScale), 0.5f, 2.0f);
		v.sound = Bool("Play", "Sound", v.sound);
		v.master = std::clamp(Float("Play", "Master", v.master), 0.0f, 1.0f);
		v.volume = std::clamp(Float("Play", "Volume", v.volume), 0.0f, 2.0f);
		v.ambience = std::clamp(Float("Play", "Ambience", v.ambience), 0.0f, 2.0f);
		v.effectsVolume = std::clamp(Float("Play", "EffectsVolume", v.effectsVolume), 0.0f, 2.0f);
		v.soundLevels.clear();
		for (const char* name : kSoundNames) {
			const float lv = Float("Sounds", name, -1.0f);
			if (lv >= 0.0f) {
				v.soundLevels[name] = std::clamp(lv, 0.0f, 2.0f);
			}
		}
		v.hints = Bool("Play", "Hints", v.hints);
		v.rumble = Bool("Play", "Rumble", v.rumble);
		v.tips = Bool("Play", "Tips", v.tips);
		{
			const auto pad = Str("Play", "ControllerButtons", "Xbox");
			v.padStyle = _stricmp(pad.c_str(), "PlayStation") == 0 || _stricmp(pad.c_str(), "PS") == 0 ? 1 : 0;
		}
		{
			const int s = UiLook::FromIni(Str("Look", "Interface", "Forged"));
			v.uiStyle = s < 0 ? 0 : s;
		}
		{
			const auto key = Str("Play", "TurnKey", "F");
			bool       known = false;
			for (const auto& k : kTurnKeys) {
				if (_stricmp(key.c_str(), k.name) == 0) {
					v.turnKey = k.code;
					known = true;
				}
			}
			if (!known) {
				spdlog::warn("TurnKey = {} can't be used (a letter or a number, not W, Q or C): the blade turns with F", key);
			}
		}
		{
			const auto hc = Str("Look", "HeatColours", "All");
			v.heatColours = _stricmp(hc.c_str(), "Game") == 0 ? 1 : (_stricmp(hc.c_str(), "Off") == 0 || hc == "0") ? 2 : 0;
			const auto li = Str("Look", "Light", "Game");
			v.light = _stricmp(li.c_str(), "Day") == 0 ? 1 : _stricmp(li.c_str(), "Night") == 0 ? 2 : 0;
		}
		v.headHeat = Bool("Look", "HeadHeatColours", v.headHeat);
		v.sparks = std::clamp(Float("Look", "Sparks", v.sparks), 0.0f, 2.0f);
		v.lantern = Bool("Look", "Lantern", v.lantern);
		{
			// the tips already shown
			g_tipsSeen.clear();
			for (const auto& [key, val] : g_ini.Section("Tips")) {
				if (val != "0") {
					g_tipsSeen.insert(key);
				}
			}
		}
		v.debugOverlay = Bool("Debug", "Overlay", v.debugOverlay);
		v.logInput = Bool("Debug", "LogInput", v.logInput);
		g_values = v;
		spdlog::info("Settings: {}, {}, a tier {:.2f}, beyond Legendary +{:.2f}, ui {}, turn key {}", v.enabled ? "on" : "off (the game's own grindstone)",
			v.ask ? "asks each time" : "always by hand", v.tierStep, v.beyondLegendary, v.uiScale, TurnKeyName());
	}

	float EdgeStart(const std::string& a_model)
	{
		std::string n = a_model;
		if (const auto sl = n.find_last_of("\\/"); sl != std::string::npos) {
			n = n.substr(sl + 1);
		}
		if (const auto dot = n.rfind('.'); dot != std::string::npos) {
			n.resize(dot);
		}
		std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		const float v = Float("Edges", n.c_str(), -1.0f);
		if (v >= 0.0f) {
			return std::clamp(v, 0.0f, 0.9f);
		}
		return -1.0f;
	}
}
