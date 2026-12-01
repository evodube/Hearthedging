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

		void __stdcall Settings()
		{
			auto& v = Config::Edit();
			UI::SeparatorText("Hearthedging");
			Changed(UI::Checkbox(L("Sharpen by hand at the grindstone").c_str(), &v.enabled));
			Hint("Off: the grindstone is the game's own.");
			Changed(UI::Checkbox(L("Ask each time").c_str(), &v.ask));
			Hint("After each improvement: Quick (the game's own) or Sharpen by Hand. Off: always by hand.");
			UI::SeparatorText(L("What it earns").c_str());
			Changed(UI::SliderFloat(L("One tier").c_str(), &v.tierStep, 0.0f, 0.3f, "%.2f"));
			Hint("What one tier above (or below) the game's own improvement is worth. The game's grindstone gives 0.1 a level.");
			Changed(UI::SliderFloat(L("Beyond Legendary").c_str(), &v.beyondLegendary, 0.0f, 1.0f, "%.2f"));
			Hint("What a flawless job adds to a weapon that's already Legendary.");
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
