// Hearthedging - sharpen by hand at Skyrim's grindstone.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
//
// The settings page in SKSE Menu Framework (if it's installed): every INI setting, changed live, saved to the INI.
#include "Menu.h"
#include "Config.h"
#include "Lang.h"

#define _SILENCE_CXX17_CODECVT_HEADER_DEPRECATION_WARNING
#include "SKSEMenuFramework.h"

namespace Menu
{
	namespace
	{
		namespace UI = ImGuiMCP;

		bool g_dirty = false;

		void Hint(const char* a_english)
		{
			UI::TextDisabled("%s", Tr(a_english).c_str());
			UI::Spacing();
		}
		void Changed(bool a_changed) { g_dirty |= a_changed; }
		// a label in the player's language, the English kept as its id (so a translation doesn't move its setting)
		std::string L(const char* a_english) { return Tr(a_english) + "##" + a_english; }

		// a choice of a few, by name
		void Choice(const char* a_label, int& a_value, std::initializer_list<const char*> a_names)
		{
			const auto* names = a_names.begin();
			const int   n = static_cast<int>(a_names.size()), cur = std::clamp(a_value, 0, n - 1);
			if (UI::BeginCombo(L(a_label).c_str(), Tr(names[cur]).c_str())) {
				for (int k = 0; k < n; ++k) {
					if (UI::Selectable(L(names[k]).c_str(), cur == k)) {
						a_value = k;
						g_dirty = true;
					}
				}
				UI::EndCombo();
			}
		}

		void __stdcall Settings()
		{
			auto& v = Config::Edit();
			UI::SeparatorText("Hearthedging");
			Changed(UI::Checkbox(L("Sharpen by hand at the grindstone").c_str(), &v.enabled));
			Hint("Off: the grindstone is the game's own.");
			Changed(UI::Checkbox(L("Ask each time").c_str(), &v.ask));
			Hint("After each improvement: Quick (the game's own) or Sharpen by Hand. Off: always by hand.");
			Changed(UI::Checkbox(L("Dress maces by hand").c_str(), &v.maces));
			Hint("Off: a mace's improvement at the grindstone is the game's own, with no work at the stone.");
			Changed(UI::Checkbox(L("Dress warhammers by hand").c_str(), &v.warhammers));
			Hint("Off: a warhammer's improvement at the grindstone is the game's own, with no work at the stone.");
			UI::SeparatorText(L("What it earns").c_str());
			Changed(UI::SliderFloat(L("One tier").c_str(), &v.tierStep, 0.0f, 0.3f, "%.2f"));
			Hint("What one tier above (or below) the game's own improvement is worth. The game's grindstone gives 0.1 a level.");
			Changed(UI::SliderFloat(L("Beyond Legendary").c_str(), &v.beyondLegendary, 0.0f, 1.0f, "%.2f"));
			Hint("What a flawless job adds to a weapon that's already Legendary.");
			Changed(UI::SliderFloat(L("Smithing XP by hand").c_str(), &v.handXP, 0.0f, 3.0f, "%.2f"));
			Hint("Smithing XP for the work at the stone, on top of the game's own for the improvement: this much of the game's, times your Overall. 1: a 100% job doubles it. 0: none.");
			Changed(UI::SliderFloat(L("Level XP by hand").c_str(), &v.levelXP, 0.0f, 50.0f, "%.0f"));
			Hint("Character XP toward your next level for the work at the stone, times your Overall (a Smithing level-up gives XP equal to the new skill level). 0: none.");
			UI::SeparatorText(L("The look").c_str());
			Choice("Heat colours", v.heatColours, { "On every weapon", "Only on the game's own weapons", "Off" });
			Hint("The steel turning straw, bronze and blue as it heats. The game's own weapons only: none on a weapon a mod adds, whose mesh may not be what Hearthedging expects. The heat bar shows it either way.");
			Changed(UI::Checkbox(L("Heat colours on maces and warhammers too").c_str(), &v.headHeat));
			Hint("Off: only blades and axes colour, where it shows which stretch is hot. A head's faces are small and worked whole: the heat bar says it.");
			Changed(UI::SliderFloat(L("Sparks").c_str(), &v.sparks, 0.0f, 2.0f, "%.2f"));
			Hint("How many sparks fly. 0 is none (they tell you the angle: the hints and the bar still do).");
			Choice("Smithy light", v.light, { "The game's time of day", "Always day", "Always night" });
			Changed(UI::Checkbox(L("A lantern over the work").c_str(), &v.lantern));
			UI::SeparatorText(L("Controls and sound").c_str());
			Changed(UI::SliderFloat(L("Zoom").c_str(), &v.zoom, 0.6f, 1.6f, "%.2f"));
			Changed(UI::SliderFloat(L("Mouse speed").c_str(), &v.mouseSpeed, 0.2f, 3.0f, "%.2f"));
			Changed(UI::SliderFloat(L("Interface size").c_str(), &v.uiScale, 0.6f, 1.6f, "%.2f"));
			Changed(UI::Checkbox(L("Sound").c_str(), &v.sound));
			{
				float pct = v.master * 100.0f;
				if (UI::SliderFloat(L("Sound volume").c_str(), &pct, 0.0f, 100.0f, "%.0f%%")) {
					v.master = pct / 100.0f;
					g_dirty = true;
				}
			}
			Hint("All of it at once, as the Sound slider in the corner at the grindstone.");
			Changed(UI::SliderFloat(L("Grindstone and string").c_str(), &v.volume, 0.0f, 2.0f, "%.2f"));
			Changed(UI::SliderFloat(L("The wheel turning").c_str(), &v.ambience, 0.0f, 2.0f, "%.2f"));
			Changed(UI::SliderFloat(L("Menu clicks").c_str(), &v.effectsVolume, 0.0f, 2.0f, "%.2f"));
			if (UI::CollapsingHeader(L("Each sound on its own").c_str())) {
				Hint("1 is as it comes, 0 is off. On top of the sliders above.");
				for (std::size_t k = 0; k < std::size(Config::kSoundNames); ++k) {
					const std::string name = Config::kSoundNames[k];
					float lv = v.soundLevels.count(name) ? v.soundLevels[name] : Config::Values::kSoundDefault;
					if (UI::SliderFloat(L(Config::kSoundLabels[k]).c_str(), &lv, 0.0f, 2.0f, "%.2f")) {
						v.soundLevels[name] = lv;
						g_dirty = true;
					}
				}
			}
			Changed(UI::Checkbox(L("Show what to do next").c_str(), &v.hints));
			Changed(UI::Checkbox(L("Controller rumble").c_str(), &v.rumble));
			{
				const char* styles[] = { "Xbox", "PlayStation" };
				if (UI::BeginCombo(L("Controller buttons").c_str(), styles[v.padStyle == 1 ? 1 : 0])) {
					for (int k = 0; k < 2; ++k) {
						if (UI::Selectable(styles[k], v.padStyle == k)) {
							v.padStyle = k;
							g_dirty = true;
						}
					}
					UI::EndCombo();
				}
			}
			if (UI::BeginCombo(L("Key to turn the blade over").c_str(), Config::TurnKeyName())) {
				for (const auto& k : Config::kTurnKeys) {
					if (UI::Selectable(k.name, v.turnKey == k.code)) {
						v.turnKey = k.code;
						g_dirty = true;
					}
				}
				UI::EndCombo();
			}
			Hint("And to the next face of a mace or warhammer. Pick another if a different mod's hotkey takes this one at the grindstone.");
			{
				const std::string styles[] = { L("Forged"), L("Dear Diary"), L("Skyrim"), L("SkyUI") };
				if (UI::BeginCombo(L("Interface style").c_str(), styles[std::clamp(v.uiStyle, 0, 3)].c_str())) {
					for (int k = 0; k < 4; ++k) {
						if (UI::Selectable(styles[k].c_str(), v.uiStyle == k)) {
							v.uiStyle = k;
							g_dirty = true;
						}
					}
					UI::EndCombo();
				}
				Hint("How the mod's gauges, cards, bars and prompts look. Forged: its own smoke-black bands and bone text. Dear Diary: black pages in thin bronze frames, warm peach text. Skyrim: the game's own bands and white type. SkyUI: flat black panels in thin grey lines, white type, the chosen one a light bar.");
			}
			UI::SeparatorText(L("Language").c_str());
			{
				const auto file = Lang::File();
				UI::TextDisabled("%s", (file.empty() ? TrF("{}: no translation file, the grindstone speaks English", Lang::Language())
				                                     : TrF("{}: {} lines from {}", Lang::Language(), Lang::Count(), file)).c_str());
				if (UI::Button(L("Reload the translation").c_str())) {
					Lang::Load();
				}
				Hint("Translations go in Data\\SKSE\\Plugins\\Hearthedging\\Translations (Hearthedging_ENGLISH.txt there is the template). Hearthedging.log lists the lines not translated yet.");
			}
			UI::Separator();
			Changed(UI::Checkbox(L("Debug: draw the edges and faces found").c_str(), &v.debugOverlay));
			Changed(UI::Checkbox(L("Debug: log the keys and buttons").c_str(), &v.logInput));
			UI::Spacing();
			UI::Separator();
			if (UI::Button(L("Save to Hearthedging.ini").c_str())) {
				Config::Save();
				g_dirty = false;
			}
			UI::SameLine();
			if (UI::Button(L("Undo changes").c_str())) {
				Config::Load();
				g_dirty = false;
			}
			if (g_dirty) {
				UI::SameLine();
				UI::TextDisabled("%s", Tr("(not saved yet: changes last until you quit)").c_str());
			}
		}
	}

	void Register()
	{
		if (!SKSEMenuFramework::IsInstalled()) {
			spdlog::info("SKSE Menu Framework not installed: settings are in Hearthedging.ini");
			return;
		}
		SKSEMenuFramework::SetSection("Hearthedging");
		SKSEMenuFramework::AddSectionItem("Settings", Settings);
		spdlog::info("Settings page added to SKSE Menu Framework");
	}
}
