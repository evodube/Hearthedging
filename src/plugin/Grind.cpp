// Hearthedging - sharpen by hand at Skyrim's grindstone.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
#include "Grind.h"

#include "Audio.h"
#include "Config.h"
#include "GameSound.h"
#include "Lang.h"
#include "Overlay.h"
#include "Render3D.h"
#include "Scene.h"
#include "SteamOverlay.h"
#include "Ui.h"
#include "UiLook.h"

#include <sstream>

#include "../sim/Detect.h"
#include "../sim/Wheel.h"

namespace Grind
{
	namespace
	{
		using hb::Quat;
		using hb::Vec3;
		using namespace Ui;

		constexpr double kPi = 3.14159265358979323846;
		constexpr double kDeg = kPi / 180.0;
		double Clamp(double a_x, double a_lo, double a_hi) { return a_x < a_lo ? a_lo : (a_x > a_hi ? a_hi : a_x); }
		double Lerp(double a_a, double a_b, double a_t) { return a_a + (a_b - a_a) * a_t; }
		double Ease(double a_rate, double a_dt) { return 1.0 - std::exp(-a_dt * a_rate); }
		double Smooth(double a_lo, double a_hi, double a_x)
		{
			const double t = Clamp((a_x - a_lo) / (a_hi - a_lo), 0.0, 1.0);
			return t * t * (3.0 - 2.0 * t);
		}
		double U(double a_metres) { return a_metres / he::kUnit; }  // metres -> game units

		// the preview's master level (0.9 x 0.7) over ours (each sound's 0.8 x the 0.8 slider x the 1.6 master)
		constexpr float kPV = 0.615f;
		std::mt19937 g_rng{ 12345 };
		double       Rnd(double a_lo, double a_hi) { return std::uniform_real_distribution<double>(a_lo, a_hi)(g_rng); }
		double       Gauss() { return std::normal_distribution<double>(0.0, 1.0)(g_rng); }

		// ---------------------------------------------------------------- 3x3 rotations
		struct M3
		{
			double m[3][3]{ { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
			static M3 Cols(const Vec3& a_x, const Vec3& a_y, const Vec3& a_z)
			{
				M3 r;
				r.m[0][0] = a_x.x, r.m[1][0] = a_x.y, r.m[2][0] = a_x.z;
				r.m[0][1] = a_y.x, r.m[1][1] = a_y.y, r.m[2][1] = a_y.z;
				r.m[0][2] = a_z.x, r.m[1][2] = a_z.y, r.m[2][2] = a_z.z;
				return r;
			}
			M3 operator*(const M3& o) const
			{
				M3 r;
				for (int i = 0; i < 3; ++i) {
					for (int j = 0; j < 3; ++j) {
						r.m[i][j] = m[i][0] * o.m[0][j] + m[i][1] * o.m[1][j] + m[i][2] * o.m[2][j];
					}
				}
				return r;
			}
			Vec3 operator*(const Vec3& v) const { return { m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z, m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z, m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z }; }
			M3   T() const
			{
				M3 r;
				for (int i = 0; i < 3; ++i) {
					for (int j = 0; j < 3; ++j) {
						r.m[i][j] = m[j][i];
					}
				}
				return r;
			}
		};
		Quat ToQuat(const M3& a_m)
		{
			Quat         q;
			const auto&  m = a_m.m;
			const double tr = m[0][0] + m[1][1] + m[2][2];
			if (tr > 0) {
				const double s = std::sqrt(tr + 1.0) * 2;
				q = { 0.25 * s, (m[2][1] - m[1][2]) / s, (m[0][2] - m[2][0]) / s, (m[1][0] - m[0][1]) / s };
			} else if (m[0][0] > m[1][1] && m[0][0] > m[2][2]) {
				const double s = std::sqrt(1.0 + m[0][0] - m[1][1] - m[2][2]) * 2;
				q = { (m[2][1] - m[1][2]) / s, 0.25 * s, (m[0][1] + m[1][0]) / s, (m[0][2] + m[2][0]) / s };
			} else if (m[1][1] > m[2][2]) {
				const double s = std::sqrt(1.0 + m[1][1] - m[0][0] - m[2][2]) * 2;
				q = { (m[0][2] - m[2][0]) / s, (m[0][1] + m[1][0]) / s, 0.25 * s, (m[1][2] + m[2][1]) / s };
			} else {
				const double s = std::sqrt(1.0 + m[2][2] - m[0][0] - m[1][1]) * 2;
				q = { (m[1][0] - m[0][1]) / s, (m[0][2] + m[2][0]) / s, (m[1][2] + m[2][1]) / s, 0.25 * s };
			}
			q.Normalize();
			return q;
		}
		M3 AxisAngle(const Vec3& a_axis, double a_a)
		{
			const Vec3   n = a_axis.Normalized();
			const double c = std::cos(a_a), s = std::sin(a_a), t = 1 - c;
			M3           r;
			r.m[0][0] = t * n.x * n.x + c, r.m[0][1] = t * n.x * n.y - s * n.z, r.m[0][2] = t * n.x * n.z + s * n.y;
			r.m[1][0] = t * n.x * n.y + s * n.z, r.m[1][1] = t * n.y * n.y + c, r.m[1][2] = t * n.y * n.z - s * n.x;
			r.m[2][0] = t * n.x * n.z - s * n.y, r.m[2][1] = t * n.y * n.z + s * n.x, r.m[2][2] = t * n.z * n.z + c;
			return r;
		}
		Vec3 RotateAbout(const Vec3& a_v, const Vec3& a_axis, double a_a) { return AxisAngle(a_axis, a_a) * a_v; }

		// ---------------------------------------------------------------- the grindstone (the game's own animated one,
		// furniture\clutter\blacksmithsharpeningwheelanimating.nif, in its own space: game units, z up, the axle along x)
		constexpr const char* kWheelModel = "furniture\\clutter\\blacksmithsharpeningwheelanimating.nif";
		const Vec3            kC0{ 0.0, 97.07, 34.2 };       // the stone's middle
		const Vec3            kWheelPivot{ 10.79, 97.07, 34.2 };
		const Vec3            kPedalPivot{ 19.4, 71.43, 2.0 };
		const Vec3            kLinkRest{ 19.26, 97.07, 30.2 };
		constexpr double      kR = 16.1, kHW = 3.8;          // the stone's radius and half its width
		constexpr double      kPinR = 4.0, kRod = 26.8, kPedalD = 25.64;
		const double          kPhi = 12.0 * kDeg;            // the work is done a little toward you from the top
		const Vec3            kNV{ 0.0, -std::sin(12.0 * kDeg), std::cos(12.0 * kDeg) };   // out of the stone, at the work
		const Vec3            kTV{ 0.0, -std::cos(12.0 * kDeg), -std::sin(12.0 * kDeg) };  // along its face, toward you
		Vec3                  Cc() { return kC0 + kNV * kR; }
		Vec3                  MV() { return -kTV; }  // the way the stone's face runs at the work (away and up)
		struct View
		{
			Vec3 eye, look;
		};
		// the preview's two views, drawn back a third from what they look at (the preview's felt too close in game)
		constexpr double kBack = 1.35;
		View PulledBack(const Vec3& a_eye, const Vec3& a_look) { return { a_look + (a_eye - a_look) * kBack, a_look }; }
		const View kViews[2] = { PulledBack({ 14.0, 32.67, 86.8 }, { -3.5, 108.3, 42.0 }), PulledBack({ 0.0, 48.05, 71.4 }, { 0.0, 102.7, 50.4 }) };

		// ---------------------------------------------------------------- state
		std::mutex g_mtx;
		enum class Phase
		{
			Idle,
			Loading,  // the weapon's mesh read back so its edges can be found
			Ask,      // Quick or Sharpen by Hand
			Working,
			Reading,  // done: held up to the firelight
			Result
		};
		Phase  g_phase = Phase::Idle;
		double g_clock = 0.0, g_phaseAt = 0.0;

		// the improvement the game just made
		struct Job
		{
			RE::TESObjectWEAP* weap = nullptr;
			RE::ExtraDataList* xl = nullptr;
			float              h0 = 1.0f, h1 = 1.0f;  // before, and as the game's grindstone left it
			float              xpGame = 0.0f;         // the Smithing XP the game gave for the improvement
			std::string        name, model;
			he::Kind           kind = he::Kind::Other;
		};
		Job g_job;
		bool IsBow() { return g_job.kind == he::Kind::Bow || g_job.kind == he::Kind::Crossbow; }
		// one of the game's own weapons (Skyrim and its official add-ons), not one a mod adds: an enchanted copy by the
		// mesh of the weapon it was made from
		bool GameOwn(const RE::TESObjectWEAP* a_w)
		{
			if (a_w && a_w->templateWeapon) {
				a_w = a_w->templateWeapon;
			}
			const auto* f = a_w ? a_w->GetFile(0) : nullptr;
			if (!f) {
				return false;
			}
			for (const char* own : { "Skyrim.esm", "Update.esm", "Dawnguard.esm", "HearthFires.esm", "Dragonborn.esm" }) {
				if (_stricmp(f->fileName, own) == 0) {
					return true;
				}
			}
			return false;
		}
		// the steel colours with heat on this one (the settings: every weapon, only the game's own, or none; a mace's or
		// warhammer's head only if asked for)
		bool HeatColours()
		{
			const auto& c = Config::Get();
			if (he::IsBlunt(g_job.kind) && !c.headHeat) {
				return false;  // (a mace's or warhammer's head: off unless asked for, the heat bar says it)
			}
			const int hc = c.heatColours;
			return hc == 0 || (hc == 1 && GameOwn(g_job.weap));
		}

		// restringing a bow or a crossbow (Bow.inl, at the end)
		namespace bow
		{
			void Reset();
			bool Prepare(bool& a_fail);
			void Step(double a_dt);
			void Look(double a_dt);
			void Input();
			bool Key(int a_k);
			void Hud(float W, float H);
			void KeyLines(std::vector<std::vector<std::pair<std::string, bool>>>& a_lines);
			void Result(float W, float H);
			void Finish();
			bool Running();
			void Again();
		}
		// the smithy round it at night (Smithy.inl, at the end)
		namespace smithy
		{
			void Build();
			void Place(const Vec3* a_lamp);
			void Fire(std::vector<Render3D::Sprite>& a_out);
			const std::vector<Render3D::Item>& Items();
		}

		// the grindstone's watch
		std::atomic<bool> g_atWheel{ false }, g_inCrafting{ false };
		std::map<std::pair<RE::TESBoundObject*, RE::ExtraDataList*>, float> g_snap;
		double g_lastPoll = 0.0;

		// the scene
		struct Parts
		{
			Scene::Id body = -1, wheel = -1, pedal = -1, link = -1, weapon = -1;
		} P;
		he::Frame                 g_frame;
		he::BladeShape            g_blade;
		he::BluntShape            g_head;
		Vec3                      g_headOrigin;  // the head frame's origin, in the weapon's model space
		std::vector<double>       g_faceReach;   // per face: how far behind it its heat colour reaches (metres: past a recess)
		std::unique_ptr<he::Work> g_work;
		he::Blade*                g_bl = nullptr;  // (the same, as what it is)
		he::Blunt*                g_bt = nullptr;
		std::string               g_log;
		int                       g_view = 0;
		double                    g_push = 0.0, g_shake = 0.0;
		double                    g_loadT = 0.0;

		// the weapon's pose
		Vec3   g_pos;
		M3     g_rot;
		bool   g_trans = false;
		double g_transT = 0.0;
		Vec3   g_fromPos;
		Quat   g_fromRot;
		double g_inspect = 0.0;  // 0 on the stone .. 1 held up to look at
		bool   g_inspectHold = false;
		double g_readAt = 0.0;
		bool   g_pressedOnce = false;
		double g_flash = 0.0;  // a glint over the edge when a spot (or the whole edge) comes keen

		// input
		bool   g_lmb = false, g_rmb = false;
		bool   g_help = false, g_confirm = false;
		double g_mx = 0.5, g_my = 0.55;

		// the outcome
		he::Result g_result;
		float      g_newHealth = 1.0f;
		float      g_xpGive = 0.0f;   // Smithing XP for the work by hand (given on Finished)
		float      g_lvlGive = 0.0f;  // and character XP, toward the next level
		bool       g_applied = false;

		// sparks
		struct Spark
		{
			Vec3   p, v;
			double life = 0.5, age = 0.0;
			float  col[4]{ 1, 1, 1, 1 };
			bool   mud = false;
		};
		std::vector<Spark> g_sparks;
		double             g_sparkRate = 0.0;

		// messages
		std::string g_toast;
		double      g_toastAt = -10.0;
		void        Toast(std::string a_t)
		{
			g_toast = std::move(a_t);
			g_toastAt = g_clock;
		}
		std::string g_hint;
		double      g_hintAt = -10.0;
		std::map<std::string, double> g_hintCD;
		void Hint(const char* a_key, const std::string& a_text, bool a_force = false)
		{
			auto& last = g_hintCD[a_key];
			if (!a_force && last > 0.0 && g_clock - last < 9.0) {
				return;
			}
			last = g_clock;
			g_hint = a_text;
			g_hintAt = g_clock;
		}

		struct PadNames
		{
			const char *a, *b, *x, *y, *lb, *rb, *lt, *rt, *menu, *view;
		};
		const PadNames& Pad()
		{
			static const PadNames kXbox{ "A", "B", "X", "Y", "LB", "RB", "LT", "RT", "Menu", "View" };
			static const PadNames kPs{ "Cross", "Circle", "Square", "Triangle", "L1", "R1", "L2", "R2", "Options", "Share" };
			return Config::Get().padStyle == 1 ? kPs : kXbox;
		}

		// the preview's hint lines (<em> is ember); the controller's where they differ
		std::string HintText(const std::string& a_key)
		{
			const bool pad = Overlay::UsingPad();
			const auto& p = Pad();
			if (a_key == "start") return pad ? TrF("Hold <em>{}</em> to spin the stone.", p.a) : Tr("Hold <em>Space</em> to spin the stone.");
			if (a_key == "slow") return pad ? TrF("The stone has slowed. Hold <em>{}</em> to keep it spinning.", p.a) : Tr("The stone has slowed. Hold <em>Space</em> to keep it spinning.");
			if (a_key == "idle") return pad ? TrF("Squeeze <em>{}</em> to press the blade to the stone. The stick slides and angles it.", p.rt)
				                            : Tr("Press the blade to the stone with the left mouse button. Move the mouse left and right to slide it, up and down to angle it.");
			if (a_key == "grind") return pad ? Tr("Push the stick up and down to change the angle. Watch the sparks.") : Tr("Move the mouse up and down to change the angle. Watch the sparks.");
			if (a_key == "grind-blunt") return Tr("Hold the face <em>square</em> to the stone: keep the gauge in the middle. Rocking it rounds the face over.");
			if (a_key == "warm") return Tr("The steel is turning straw-coloured. Keep the blade moving.");
			if (a_key == "lost") return Tr("Blued. That stretch has lost its temper: it will still take an edge, but won't hold it.");
			if (a_key == "all-done") return Tr("Both edges are keen. Let's see it in the firelight.");
			if (a_key == "all-done-blunt") return Tr("Every face dressed.");
			if (a_key == "other-edge") return Tr("The blade turns over to its other edge.");
			if (a_key == "other-face") return Tr("The head turns to the next face.");
			if (a_key == "read") return Tr("Held up to the firelight.");
			if (a_key == "one-edge") return TrF("An axe has one bit. Flip it with <em>[{}]</em> to grind the other face.", pad ? p.y : Config::TurnKeyName());
			return {};
		}
		std::set<std::string> g_seen;
		void HintKey(const std::string& a_key, bool a_force = false)
		{
			const auto t = HintText(a_key);
			if (t.empty()) {
				return;
			}
			g_seen.insert(a_key);
			Hint(a_key.c_str(), t, a_force);
		}
		void HintOnce(const std::string& a_key)
		{
			if (!g_seen.count(a_key)) {
				HintKey(a_key, true);
			}
		}


		enum class Act
		{
			ByHand,
			Quick,
			Abandon,
			AbandonYes,
			AbandonNo,
			Done,
			Help,
			Turn,
			View,
			Again
		};
		std::vector<Act> g_acts;
		std::mutex       g_actMtx;
		void             Post(Act a_a)
		{
			std::lock_guard lk(g_actMtx);
			g_acts.push_back(a_a);
		}

		RE::GPtr<RE::CraftingMenu> Crafting()
		{
			auto* ui = RE::UI::GetSingleton();
			return ui ? ui->GetMenu<RE::CraftingMenu>() : RE::GPtr<RE::CraftingMenu>();
		}
		void ShowCrafting(bool a_show)
		{
			if (auto m = Crafting(); m && m->uiMovie) {
				m->uiMovie->SetVisible(a_show);
			}
		}
		bool AtGrindstone()
		{
			auto  m = Crafting();
			auto* sub = m ? m->GetCraftingSubMenu() : nullptr;
			auto* f = sub ? sub->furniture : nullptr;
			return f && f->workBenchData.benchType.get() == RE::TESFurniture::WorkBenchData::BenchType::kSmithingWeapon;
		}

		// [trace] what the crafting menu was opened from, once each time it opens (for reports from players)
		std::atomic<bool> g_stationLogged{ false };
		void TraceStation()
		{
			if (g_stationLogged.exchange(true)) {
				return;
			}
			auto  m = Crafting();
			auto* sub = m ? m->GetCraftingSubMenu() : nullptr;
			auto* f = sub ? sub->furniture : nullptr;
			if (!m) {
				spdlog::info("[trace] Crafting menu: not found in the interface");
				return;
			}
			if (!sub) {
				spdlog::info("[trace] Crafting menu: no station menu inside it (visible {})", m->uiMovie && m->uiMovie->GetVisible());
				return;
			}
			if (!f) {
				spdlog::info("[trace] Crafting menu: no station furniture (visible {})", m->uiMovie && m->uiMovie->GetVisible());
				return;
			}
			const auto* file = f->GetFile(0);
			spdlog::info("[trace] Crafting menu at {:08X} \"{}\" from {}, bench type {}, grindstone {} (visible {})", f->GetFormID(),
				f->GetName() ? f->GetName() : "", file ? file->GetFilename() : "?", static_cast<int>(f->workBenchData.benchType.get()),
				AtGrindstone(), m->uiMovie && m->uiMovie->GetVisible());
		}

		// ---------------------------------------------------------------- the game's improvement levels
		int TierOf(float a_health)
		{
			// Fine at 1.1, a level each 0.1, Legendary from 1.6
			return static_cast<int>(std::clamp(std::floor((a_health - 1.0f) * 10.0f + 0.001f) - 1.0f, -1.0f, 5.0f));
		}
		std::string TierName(int a_t)
		{
			if (a_t < 0) {
				return Tr("No improvement");
			}
			return a_t > 5 ? Tr("Beyond Legendary") : Tr(he::kTiers[a_t]);
		}

		he::Kind KindOf(RE::TESObjectWEAP* a_w)
		{
			using T = RE::WEAPON_TYPE;
			switch (a_w->GetWeaponType()) {
			case T::kOneHandSword: return he::Kind::Sword;
			case T::kOneHandDagger: return he::Kind::Dagger;
			case T::kOneHandAxe: return he::Kind::WarAxe;
			case T::kOneHandMace: return he::Kind::Mace;
			case T::kTwoHandSword: return he::Kind::Greatsword;
			case T::kTwoHandAxe: return a_w->HasKeywordString("WeapTypeWarhammer") ? he::Kind::Warhammer : he::Kind::Battleaxe;
			case T::kBow: return he::Kind::Bow;
			case T::kCrossbow: return he::Kind::Crossbow;
			default: return he::Kind::Other;
			}
		}

		// ---------------------------------------------------------------- watching the grindstone's own improvement
		float HealthOf(RE::ExtraDataList* a_xl)
		{
			auto* h = a_xl ? a_xl->GetByType<RE::ExtraHealth>() : nullptr;
			return h ? h->health : 1.0f;
		}

		template <class F>
		void EachWeaponList(F a_f)
		{
			auto* pc = RE::PlayerCharacter::GetSingleton();
			auto* inv = pc ? pc->GetInventoryChanges() : nullptr;
			if (!inv || !inv->entryList) {
				return;
			}
			for (auto* e : *inv->entryList) {
				if (!e || !e->object || !e->object->IsWeapon() || !e->extraLists) {
					continue;
				}
				for (auto* xl : *e->extraLists) {
					if (xl) {
						a_f(e->object, xl);
					}
				}
			}
		}

		// the player's Smithing: its level and the XP toward the next, to see what the game gave for an improvement
		struct SmithXP
		{
			float level = 0.0f, xp = 0.0f, threshold = 0.0f;
		};
		SmithXP g_xp0;
		SmithXP ReadSmithXP()
		{
			auto* pc = RE::PlayerCharacter::GetSingleton();
			auto* sk = pc ? pc->GetInfoRuntimeData().skills : nullptr;
			if (!sk || !sk->data) {
				return {};
			}
			const auto& d = sk->data->skills[RE::PlayerCharacter::PlayerSkills::Data::Skill::kSmithing];
			return { d.level, d.xp, d.levelThreshold };
		}
		float XPSince(const SmithXP& a_was)
		{
			const SmithXP now = ReadSmithXP();
			if (now.level > a_was.level + 0.5f) {  // levelled up on it: the rest of that level, and into the next
				return std::max(0.0f, a_was.threshold - a_was.xp) + now.xp;
			}
			return std::max(0.0f, now.xp - a_was.xp);
		}
		// Smithing XP, as XP (what the skill's bar shows): the game's AddSkillExperience takes skill use, which the
		// skill's use multiplier and offset turn into XP
		void GiveSmithXP(float a_xp)
		{
			auto* pc = RE::PlayerCharacter::GetSingleton();
			auto* av = RE::ActorValueList::GetActorValueInfo(RE::ActorValue::kSmithing);
			if (!pc || a_xp <= 0.0f) {
				return;
			}
			float use = a_xp;
			if (av && av->skill && av->skill->useMult > 0.0f) {
				use = (std::max)(0.0f, a_xp - av->skill->offsetMult) / av->skill->useMult;
			}
			if (use > 0.0f) {
				pc->AddSkillExperience(RE::ActorValue::kSmithing, use);
				spdlog::info("  {:.1f} Smithing XP for the work by hand", a_xp);
			}
		}

		// character XP, toward the next level (as a skill's level-up gives it). Past the threshold, the level is there to
		// take in the skills menu, as after any skill's level-up
		void GiveLevelXP(float a_xp)
		{
			auto* pc = RE::PlayerCharacter::GetSingleton();
			auto* sk = pc ? pc->GetInfoRuntimeData().skills : nullptr;
			if (!sk || !sk->data || a_xp <= 0.0f) {
				return;
			}
			const bool could = sk->CanLevelUp();
			sk->data->xp += a_xp;
			spdlog::info("  {:.1f} XP toward the next level ({:.0f} / {:.0f})", a_xp, sk->data->xp, sk->data->levelThreshold);
			if (!could && sk->CanLevelUp()) {
				RE::SendHUDMessage::ShowHUDMessage(Tr("You can level up.").c_str());
			}
		}

		void Snapshot()
		{
			g_xp0 = ReadSmithXP();
			g_snap.clear();
			EachWeaponList([](RE::TESBoundObject* a_o, RE::ExtraDataList* a_xl) { g_snap[{ a_o, a_xl }] = HealthOf(a_xl); });
		}

		void OpenWork();
		void CloseWork();

		void Poll()
		{
			std::lock_guard lk(g_mtx);
			if (!g_atWheel || g_phase != Phase::Idle || !Config::Get().enabled) {
				return;
			}
			Job found;
			bool hit = false;
			EachWeaponList([&](RE::TESBoundObject* a_o, RE::ExtraDataList* a_xl) {
				const float h = HealthOf(a_xl);
				const auto  it = g_snap.find({ a_o, a_xl });
				const float before = it != g_snap.end() ? it->second : 1.0f;
				if (!hit && h > before + 0.0005f) {
					hit = true;
					found.weap = a_o->As<RE::TESObjectWEAP>();
					found.xl = a_xl;
					found.h0 = before;
					found.h1 = h;
				}
			});
			if (!hit || !found.weap) {
				return;
			}
			found.xpGame = XPSince(g_xp0);
			Snapshot();
			found.kind = KindOf(found.weap);
			found.name = found.weap->GetName() ? found.weap->GetName() : "";
			found.model = found.weap->GetModel() ? found.weap->GetModel() : "";
			spdlog::info("The grindstone improved {} ({}) from {:.2f} to {:.2f} ({})", found.name, he::KindName(found.kind), found.h0, found.h1, TierName(TierOf(found.h1)));
			if (found.kind == he::Kind::Other || found.model.empty()) {
				spdlog::info("  not something sharpened at the stone here: the game's own is kept");
				return;
			}
			if ((found.kind == he::Kind::Mace && !Config::Get().maces) || (found.kind == he::Kind::Warhammer && !Config::Get().warhammers)) {
				spdlog::info("  {} aren't dressed by hand (settings): the game's own is kept", found.kind == he::Kind::Mace ? "maces" : "warhammers");
				return;
			}
			g_job = found;
			OpenWork();
		}

		// The game's own "improved" chime plays the moment the grindstone improves a weapon, before the work at the stone
		// even begins. While you're at the grindstone it's silenced (its sound forms turned all the way down) and
		// Hearthedging plays it at the end instead, as the preview does. Put back as it was when the menu closes.
		std::vector<std::pair<RE::BGSStandardSoundDef*, std::uint16_t>> g_muted;
		void MuteImprove(bool a_mute)
		{
			if (!a_mute) {
				for (auto& [d, att] : g_muted) {
					d->soundCharacteristics.staticAttenuation = att;
				}
				g_muted.clear();
				return;
			}
			if (!g_muted.empty()) {
				return;
			}
			std::vector<RE::BSResource::ID> ids;
			for (const char* f : { "ui_smithing_improveweapon_01.wav", "ui_smithing_improveweapon_02.wav", "ui_improveweapon.wav" }) {
				const std::string sub = std::string(f).rfind("ui_improve", 0) == 0 ? "sound\\fx\\ui\\smithing\\" : "sound\\fx\\ui\\smithing\\";
				for (const auto& pre : { std::string(), std::string("data\\") }) {
					RE::BSResource::ID id;
					id.GenerateFromPath((pre + sub + f).c_str());
					ids.push_back(id);
				}
			}
			auto* dh = RE::TESDataHandler::GetSingleton();
			if (!dh) {
				return;
			}
			for (auto* form : dh->GetFormArray<RE::BGSSoundDescriptorForm>()) {
				auto* def = form ? skyrim_cast<RE::BGSStandardSoundDef*>(form->soundDescriptor) : nullptr;
				if (!def) {
					continue;
				}
				for (const auto& sf : def->soundFiles) {
					bool hit = false;
					for (const auto& id : ids) {
						hit |= sf.file == id.file && sf.dir == id.dir && std::memcmp(sf.ext, id.ext, 4) == 0;
					}
					if (hit) {
						g_muted.emplace_back(def, def->soundCharacteristics.staticAttenuation);
						def->soundCharacteristics.staticAttenuation = 10000;  // -100 dB
						break;
					}
				}
			}
			spdlog::info("The game's improve chime: {} sound form(s) hushed while at the grindstone", g_muted.size());
		}

		// While a crafting menu is open: once it's the grindstone's, a few times a second on the main thread, look for the
		// weapon it just improved (its improvement level changed in the pack). A little thread of our own asks for each
		// look (a task that queued itself again would run without end within one frame: the game froze).
		std::atomic<bool> g_watcher{ false }, g_lookQueued{ false };
		void PollStep()
		{
			g_lookQueued = false;
			if (!g_inCrafting) {
				return;
			}
			if (!g_atWheel) {
				TraceStation();
				if (AtGrindstone()) {
					spdlog::info("[trace] At the grindstone: waiting for the lock");
					std::lock_guard lk(g_mtx);
					spdlog::info("[trace] At the grindstone: reading the pack");
					Snapshot();
					g_atWheel = true;
					spdlog::info("[trace] At the grindstone: hushing the improve chime");
					MuteImprove(true);
					spdlog::info("At the grindstone: {} weapons watched", g_snap.size());
				}
			} else {
				const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
				if (now - g_lastPoll > 0.1) {
					g_lastPoll = now;
					Poll();
				}
			}
		}

		void StartWatcher()
		{
			if (g_watcher.exchange(true)) {
				spdlog::info("[trace] Station watcher already running");
				return;
			}
			spdlog::info("[trace] Station watcher started");
			std::thread([] {
				while (g_inCrafting) {
					std::this_thread::sleep_for(std::chrono::milliseconds(120));
					if (g_inCrafting && !g_lookQueued.exchange(true)) {
						if (auto* t = SKSE::GetTaskInterface()) {
							t->AddTask([] { PollStep(); });
						} else {
							g_lookQueued = false;
						}
					}
				}
				g_watcher = false;
				spdlog::info("[trace] Station watcher stopped");
			}).detach();
		}

		class MenuWatch final : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_e, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
			{
				// [trace] every menu that opens or closes (Tab at a station, what the game opens over it)
				if (a_e) {
					spdlog::info("[trace] Menu {} {}", a_e->menuName.c_str(), a_e->opening ? "opening" : "closing");
				}
				if (a_e && std::string_view(a_e->menuName.c_str()) == RE::CraftingMenu::MENU_NAME) {
					if (a_e->opening) {
						g_inCrafting = true;
						g_atWheel = false;
						g_stationLogged = false;
						StartWatcher();
					} else {
						g_inCrafting = false;
						g_atWheel = false;
						SKSE::GetTaskInterface()->AddTask([] {
							{
								// the crafting menu closed under the grindstone (Tab, or another mod closing it): the
								// grindstone closes with it, or it would hold the game paused with nothing under it
								std::lock_guard lk(g_mtx);
								if (Scene::IsOpen()) {
									spdlog::warn("The crafting menu closed under the grindstone: closed it too, the game's own {} is kept", g_job.name);
									CloseWork();
								}
							}
							spdlog::info("[trace] Crafting menu closed: giving the improve chime back");
							MuteImprove(false);
							spdlog::info("[trace] Crafting menu closed: done");
						});
					}
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		// [trace] the keys pressed while a crafting menu is open (Tab, Esc, activate), so a report shows what was pressed last
		class KeyTrace final : public RE::BSTEventSink<RE::InputEvent*>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* a_event, RE::BSTEventSource<RE::InputEvent*>*) override
			{
				if (!a_event || !g_inCrafting) {
					return RE::BSEventNotifyControl::kContinue;
				}
				for (auto* e = *a_event; e; e = e->next) {
					auto* btn = e->AsButtonEvent();
					if (btn && btn->IsDown()) {
						spdlog::info("[trace] Key down at a station: device {} code {:X} ({})", static_cast<int>(e->GetDevice()), btn->GetIDCode(),
							btn->QUserEvent().c_str());
					}
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		// ---------------------------------------------------------------- the scene: the grindstone and the weapon
		Scene::Id AddPart(std::initializer_list<const char*> a_keep, std::initializer_list<const char*> a_hide)
		{
			const auto id = Scene::Add(kWheelModel);
			if (id < 0) {
				return id;
			}
			if (a_keep.size()) {
				Scene::KeepShapes(id, std::vector<std::string>(a_keep.begin(), a_keep.end()));
			}
			if (a_hide.size()) {
				Scene::HideShapes(id, std::vector<std::string>(a_hide.begin(), a_hide.end()));
			}
			Scene::Place(id, {}, Quat{}, 1.0f);
			return id;
		}

		void BuildScene()
		{
			// the frame and its seat; the stone and its wheel turn, and the treadle rocks the pedal through the linkage.
			// No can of water hung over it (you pour by hand).
			P.body = AddPart({}, { "wheel:", "pedal", "linkage", "bucket", "handle", "pole", "sparksemit" });
			P.wheel = AddPart({ "wheel:" }, {});
			P.pedal = AddPart({ "pedal" }, {});
			P.link = AddPart({ "linkage" }, {});
			if (P.body < 0) {
				Toast(Tr("The game's grindstone mesh didn't load: drawing the weapon alone"));
			}
			P.weapon = Scene::Add(g_job.model);
			if (P.weapon >= 0) {
				// (blood: the splatter shapes by name, or a texture in the game's blood folder; not just "blood", or the Bloodskal
				// Blade - BloodSword:0, bloodsword_d.dds - would hide itself)
				Scene::HideShapes(P.weapon, { "scb", "scabbard", "edgeblood", "\\blood\\", "sheath", "swordholder" });
				Scene::Hide(P.weapon, true);
			}
			smithy::Build();
			Scene::SetShadowBox({ 0.0, 90.0, 0.0 }, 70.0f, 80.0f);
		}

		// the edge's point at u, in the weapon's canonical frame (game units)
		Vec3 EdgePoint(int a_e, double a_u, double a_out = 0.0)
		{
			const auto& s = g_blade;
			return { U(s.EdgeX(a_e, a_u)) + s.edges[a_e].sign * a_out, U(Lerp(s.y0, s.y1, a_u)), U(s.zc) };
		}

		// A blade at the stone: its edge (at u along it) on the work, held at angle a, lifted off by lift (metres).
		// Ported as it plays in the preview: follows a curved edge so the stretch being worked runs square across, and
		// never lets steel pass into the stone.
		void BladePose(double a_u, double a_a, double a_lift, Vec3& a_pos, M3& a_rot)
		{
			const int    e = g_bl->edge, s = g_blade.edges[e].sign;
			const Vec3   L = kTV * std::cos(a_a) - kNV * std::sin(a_a);
			const Vec3   Uv = kTV * std::sin(a_a) + kNV * std::cos(a_a);
			const Vec3   X = L * s, Y{ static_cast<double>(g_bl->dir), 0, 0 }, Z = X.Cross(Y);
			M3           R = M3::Cols(X, Y, Z);
			const double len = std::max(0.05, g_blade.Length()), h = Clamp(0.8 * he::Stone::kHalfWidth / len, 0.02, 0.2);
			Vec3         t = R * (EdgePoint(e, std::min(1.0, a_u + h)) - EdgePoint(e, std::max(0.0, a_u - h)));
			t -= Uv * t.Dot(Uv);
			const double along = t.Dot(Y);
			if (t.Length() > 1e-6 && std::abs(along) > 1e-6) {
				double yaw = std::atan2(t.Dot(L), std::abs(along)) * (along < 0 ? -1.0 : 1.0);
				yaw = Clamp(yaw, -0.6, 0.6);
				R = AxisAngle(Uv, -yaw) * R;
			}
			a_pos = Cc() - R * EdgePoint(e, a_u) + Uv * U(a_lift);
			// never into the stone, and never quite on it either (the steel and the stone flickered through each other
			// where they met): the edge and the bevel behind it kept a hair (1.5 mm) clear of the stone's face
			constexpr double kClear = 0.11;
			for (int it = 0; it < 4; ++it) {
				double pen = 0.0;
				for (int k = 0; k <= 64; ++k) {
					for (const double in : { 0.0, -0.7, -1.4, -2.8 }) {
						const Vec3 q = R * EdgePoint(e, k / 64.0, in) + a_pos;
						if (std::abs(q.x - kC0.x) > kHW * 1.05) {
							continue;
						}
						pen = std::max(pen, kR + kClear - std::hypot(q.y - kC0.y, q.z - kC0.z));
					}
				}
				if (pen <= 1e-4) {
					break;
				}
				a_pos += Uv * (pen + 0.01);
			}
			a_rot = R;
		}

		// A head at the stone: the face in hand square on the work (tilted by tilt), slid across by slide (metres)
		void HeadPose(double a_slide, double a_tilt, double a_lift, Vec3& a_pos, M3& a_rot)
		{
			const auto& f = g_head.faces[g_bt->face];
			const Vec3  n = Vec3{ f.n[0], f.n[1], f.n[2] }.Normalized(), y{ 0, 1, 0 }, b = n.Cross(y);
			const Vec3  Nw = RotateAbout(-kNV, { 1, 0, 0 }, a_tilt), Xw{ static_cast<double>(g_bt->dir), 0, 0 }, Bw = Nw.Cross(Xw);
			const M3    Ml = M3::Cols(n, y, b), Mw = M3::Cols(Nw, Xw, Bw);
			a_rot = Mw * Ml.T();
			const Vec3 p = a_rot * Vec3{ U(f.p[0]), U(f.p[1]), U(f.p[2]) };
			a_pos = Cc() - p + kNV * (U(a_lift) + 0.11);  // (a hair clear of the stone: they flickered through each other)
			a_pos.x += U(a_slide);
		}

		// The camera's frame
		void CamBasis(Vec3& a_eye, Vec3& a_f, Vec3& a_r, Vec3& a_up)
		{
			const auto& v = kViews[g_view];
			a_eye = v.eye;
			a_f = (v.look - v.eye).Normalized();
			a_r = a_f.Cross({ 0, 0, 1 }).Normalized();
			a_up = a_r.Cross(a_f);
		}

		// Done: held up to the firelight, turning slowly
		void InspectPose(Vec3& a_pos, M3& a_rot)
		{
			Vec3 eye, f, r, up;
			CamBasis(eye, f, r, up);
			const double k = g_phase == Phase::Reading ? g_clock - g_readAt : 0.0;
			if (g_bl) {
				const int  s = g_blade.edges.empty() ? 1 : g_blade.edges[g_bl->edge].sign;
				const Vec3 toCam = RotateAbout(-f, r, -0.18);
				const Vec3 X = toCam * s, Y = -r, Z = X.Cross(Y);
				M3         R = M3::Cols(X, Y, Z);
				R = AxisAngle(Y, 0.5) * R;
				if (g_phase == Phase::Reading) {
					R = AxisAngle(Y, std::sin(k * 1.3) * 0.4) * R;
					R = AxisAngle(up, std::sin(k * 0.7) * 0.12) * R;
				}
				const double len = std::max(0.28, g_blade.Length() * 0.95);
				const Vec3   mid = R * EdgePoint(g_bl->edge, 0.5);
				a_pos = eye + f * U(len) + up * U(-0.035 * len) - mid;
				a_rot = R;
			} else {
				const Vec3 Yw = -RotateAbout(r, f, 0.35);  // the haft off down to the left, the head up and to the right
				const Vec3 toCam = -f, side = Yw.Cross(toCam).Normalized();
				const double a = -0.6 + k * 1.1;
				const Vec3   Xw = (toCam * std::cos(a) + side * std::sin(a)).Normalized(), Zw = Xw.Cross(Yw);
				a_rot = M3::Cols(Xw, Yw, Zw);
				const Vec3 head = a_rot * Vec3{ 0, U((g_head.hy0 + g_head.hy1) / 2), 0 };
				const double dist = 0.42 + (g_head.hy1 - g_head.hy0) * 0.8;
				a_pos = eye + f * U(dist) + up * U(-0.02 * dist) - head;
			}
		}

		// the weapon drawn: its pose in the work's frame, then the frame from its own model
		void PlaceWeapon(const Vec3& a_pos, const M3& a_rot)
		{
			if (P.weapon < 0) {
				return;
			}
			M3 F;
			for (int i = 0; i < 3; ++i) {
				for (int j = 0; j < 3; ++j) {
					F.m[i][j] = g_frame.m[i][j];
				}
			}
			const M3   R = a_rot * F;
			const Vec3 off = g_bt ? R * g_headOrigin : Vec3{};
			Scene::Place(P.weapon, a_pos - off, ToQuat(R), 1.0f);
			Scene::Hide(P.weapon, false);
		}

		// ---------------------------------------------------------------- opening, closing
		void CloseWork()
		{
			Audio::StopAll();
			GameSound::StopAll();
			Scene::Close();
			g_phase = Phase::Idle;
			g_work.reset();
			g_bl = nullptr;
			g_bt = nullptr;
			g_sparks.clear();
			g_help = g_confirm = false;
			P = {};
			ShowCrafting(true);
		}

		void OpenWork()
		{
			if (Scene::IsOpen()) {
				return;
			}
			if (Overlay::Broken()) {
				spdlog::info("Drawing the grindstone crashed earlier: the game's own until the game's restarted");
				return;
			}
			if (!Overlay::InstallInputSink()) {  // (normally in since the game data loaded: this is the last chance)
				spdlog::error("No input for the grindstone: the game's own improvement is kept");
				return;
			}
			ShowCrafting(false);
			Scene::Open();
			BuildScene();
			g_clock = 0.0;
			g_phase = Phase::Loading;
			g_loadT = 0.0;
			g_applied = false;
			g_xpGive = 0.0f;
			g_lvlGive = 0.0f;
			g_toast.clear();
			g_hint.clear();
			g_hintCD.clear();
			g_seen.clear();
			g_pressedOnce = false;
			g_flash = 0.0;
			g_trans = false;
			g_inspect = 0.0;
			g_push = 0.0;
			const auto& v = kViews[g_view];
			Scene::SetEye(v.eye, v.look, 38.0f, true);
			Audio::Ready();
			GameSound::Preload();
			if (IsBow()) {
				bow::Reset();
			}
		}

		// Once the weapon's mesh is in: what to work on it (no edge or face found: the game's own is kept)
		void Prepare()
		{
			if (IsBow()) {
				bool fail = false;
				if (bow::Prepare(fail)) {
					g_phase = Config::Get().ask ? Phase::Ask : Phase::Working;
					g_phaseAt = g_clock;
					if (g_phase == Phase::Working) {
						GameSound::Play(GameSound::kOpen, 0.8f * kPV);
					}
				} else if (fail) {
					RE::SendHUDMessage::ShowHUDMessage(Tr("Hearthedging couldn't restring this one: the game's own improvement is kept.").c_str());
					CloseWork();
				}
				return;
			}
			std::vector<double> pos, blood;
			std::vector<int>    tri;
			if (!Scene::Geometry(P.weapon, pos, tri, &blood, g_loadT < 1.5)) {  // (its blood shapes waited for a moment)
				if (g_loadT > 4.0) {
					spdlog::warn("{}: its mesh never came back from the graphics card - the game's own improvement is kept", g_job.name);
					RE::SendHUDMessage::ShowHUDMessage(Tr("Hearthedging couldn't read this weapon's mesh: the game's own improvement is kept.").c_str());
					CloseWork();
				}
				return;
			}
			he::Mesh m;
			m.p = std::move(pos);
			m.tri = std::move(tri);
			m.blood = std::move(blood);
			g_log.clear();
			const int skill = std::max(0, TierOf(g_job.h1));
			if (he::IsBlunt(g_job.kind)) {
				g_head = he::DetectBlunt(m, g_job.kind, g_frame, &g_log);
				g_headOrigin = Vec3{ g_head.origin[0], g_head.origin[1], g_head.origin[2] };
				// a face's colour reaches the metal however far it's recessed behind its point (a warhammer's face with a
				// raised rim, or one sunk in its ring: the Daedric warhammer's): the frontmost metal in its middle
				g_faceReach.assign(g_head.faces.size(), 0.0);
				for (std::size_t k = 0; k < g_head.faces.size(); ++k) {
					const auto& fc = g_head.faces[k];
					const bool  flange = fc.type == "flange";
					const double base = flange ? 0.016 : 0.012, wide = flange ? 0.09 : 0.06;
					const Vec3   fp{ fc.p[0], fc.p[1], fc.p[2] }, fn = Vec3{ fc.n[0], fc.n[1], fc.n[2] }.Normalized();
					double       front = -1e9;
					for (std::size_t i = 0; i + 2 < m.p.size(); i += 3) {
						const Vec3 q{ m.p[i] - g_head.origin[0], m.p[i + 1] - g_head.origin[1], m.p[i + 2] - g_head.origin[2] };
						const auto row = [&](int r) { return he::kUnit * (g_frame.m[r][0] * q.x + g_frame.m[r][1] * q.y + g_frame.m[r][2] * q.z); };
						const Vec3 h{ row(0), row(1), row(2) };
						const Vec3   d = h - fp;
						const double depth = d.Dot(fn), lat = (d - fn * depth).Length();
						if (lat < wide * 0.6) {
							front = std::max(front, depth);
						}
					}
					// (deeper than 3 cm in its middle is a hollow, the Dwarven warhammer's tube of a face: its rim does)
					g_faceReach[k] = base + (front > -0.03 ? std::max(0.0, -front) : 0.0);
				}
				if (g_head.faces.empty()) {
					spdlog::info("{}: no faces found to dress - the game's own is kept", g_job.name);
					RE::SendHUDMessage::ShowHUDMessage(Tr("Hearthedging found nothing on this head to dress: the game's own improvement is kept.").c_str());
					CloseWork();
					return;
				}
				auto b = std::make_unique<he::Blunt>(g_head, skill, static_cast<std::uint64_t>(g_clock * 1000) + 3);
				g_bt = b.get();
				g_work = std::move(b);
			} else {
				g_blade = he::DetectBlade(m, g_job.kind, g_frame, &g_log);
				if (const float st = Config::EdgeStart(g_job.model); st >= 0.0f && !g_blade.edges.empty()) {
					// the edge ran onto the grip: start it where the INI (or what we know of the game's own) says
					const double y0 = g_blade.y0, y1 = g_blade.y1, ny0 = y0 + (y1 - y0) * st;
					for (auto& ed : g_blade.edges) {
						double nx[he::kSamples];
						for (int i = 0; i < he::kSamples; ++i) {
							const double y = Lerp(ny0, y1, static_cast<double>(i) / (he::kSamples - 1)), f = (y - y0) / (y1 - y0) * (he::kSamples - 1);
							const int    k = std::min(he::kSamples - 2, static_cast<int>(f));
							nx[i] = Lerp(ed.x[k], ed.x[k + 1], f - k);
						}
						std::copy(nx, nx + he::kSamples, ed.x);
					}
					g_blade.y0 = ny0;
					g_log += fmt::format("edge start set to {:.0f}% of the way up\n", st * 100.0f);
				}
				if (g_blade.edges.empty()) {
					spdlog::info("{}: {}", g_job.name, g_log);
					RE::SendHUDMessage::ShowHUDMessage(Tr("This edge can't be worked at the grindstone (it runs across the head): the game's own improvement is kept.").c_str());
					CloseWork();
					return;
				}
				auto b = std::make_unique<he::Blade>(g_blade, skill, static_cast<std::uint64_t>(g_clock * 1000) + 5);
				g_bl = b.get();
				g_work = std::move(b);
			}
			spdlog::info("{}: {}", g_job.name, g_log);
			g_phase = Config::Get().ask ? Phase::Ask : Phase::Working;
			g_phaseAt = g_clock;
			if (g_phase == Phase::Working) {
				GameSound::Play(GameSound::kOpen, 0.8f * kPV);
			}
		}

		void Turn()
		{
			if (!g_work || g_work->Count() < 2 || g_trans) {
				return;
			}
			g_fromPos = g_pos;
			g_fromRot = ToQuat(g_rot);
			g_work->Turn();
			g_trans = true;
			g_transT = 0.0;
			GameSound::Play(GameSound::kTake, 0.8f * kPV);  // (the preview's clank)
			HintKey(g_bt ? "other-face" : "other-edge", true);
		}

		void Finish()
		{
			if (g_phase != Phase::Working || !g_work) {
				return;
			}
			g_result = g_work->Finish();
			g_phase = Phase::Reading;
			g_readAt = g_clock;
			g_lmb = g_rmb = false;
			HintKey("read", true);
			// what it's worth: the game's own, a tier more for a full job (past Legendary, more again), a tier less if blued
			const auto& cfg = Config::Get();
			float       delta = 0.0f;
			if (g_result.full && !g_result.blued) {
				delta = TierOf(g_job.h1) >= 5 ? cfg.beyondLegendary : cfg.tierStep;
			} else if (g_result.blued) {
				delta = -cfg.tierStep;
			}
			g_newHealth = std::max(1.0f, g_job.h1 + delta);
			g_xpGive = cfg.handXP * static_cast<float>(std::clamp(g_result.overall, 0.0, 1.0)) * g_job.xpGame;
			g_lvlGive = cfg.levelXP * static_cast<float>(std::clamp(g_result.overall, 0.0, 1.0));
		}

		void Apply()
		{
			if (g_applied) {
				return;
			}
			g_applied = true;
			GiveSmithXP(g_xpGive);  // the work by hand earns its own Smithing, as the game's improvement does
			GiveLevelXP(g_lvlGive);  // and toward the character's next level
			if (std::abs(g_newHealth - g_job.h1) < 0.0005f || !g_job.xl) {
				return;
			}
			// still in the pack, as it was? (its extra data list is the one the game improved)
			bool found = false;
			EachWeaponList([&](RE::TESBoundObject* a_o, RE::ExtraDataList* a_xl) { found |= a_o == g_job.weap && a_xl == g_job.xl; });
			if (!found) {
				spdlog::warn("{} is no longer in the pack as it was: nothing changed", g_job.name);
				return;
			}
			if (auto* h = g_job.xl->GetByType<RE::ExtraHealth>()) {
				h->health = g_newHealth;
			} else {
				g_job.xl->Add(new RE::ExtraHealth(g_newHealth));
			}
			Snapshot();
			spdlog::info("{}: {:.2f} -> {:.2f} ({})", g_job.name, g_job.h1, g_newHealth, TierName(TierOf(g_newHealth)));
		}

		// ---------------------------------------------------------------- the sparks
		void SpawnSparks(double a_dt)
		{
			if (!g_work) {
				return;
			}
			const auto& sp = g_work->sparks;
			const double omega = g_work->stone.omega;
			const double more = Config::Get().sparks;  // (the settings: how many fly)
			if (sp.rate > 0.0 && more > 0.0) {
				const double n = sp.rate * a_dt * more + Rnd(0, 1);
				const Vec3   at = Cc() + (g_bt ? Vec3{ U(g_bt->slide), 0, 0 } : Vec3{});
				for (int k = 0; k < static_cast<int>(n) && g_sparks.size() < 1400; ++k) {
					Spark s;
					const double ang = Gauss() * sp.spread + (sp.kind == 2 ? 0.3 : 0.05);
					Vec3         d = RotateAbout(MV(), { 1, 0, 0 }, ang);
					d.x += Gauss() * 0.12;
					d = d.Normalized();
					s.v = d * U(omega * he::Stone::kRadius * Rnd(1.4, 2.6));
					s.p = at + Vec3{ Rnd(-0.6, 0.6) * kHW * 0.4, 0, 0 };
					switch (sp.kind) {
					case 2:  // too steep: short and red
						s.col[0] = 1.0f, s.col[1] = 0.22f, s.col[2] = 0.06f, s.life = Rnd(0.08, 0.22);
						break;
					case 3:  // too shallow: few and dull
						s.col[0] = 0.75f, s.col[1] = 0.35f, s.col[2] = 0.14f, s.life = Rnd(0.15, 0.35);
						break;
					case 1:  // done here: golden
						s.col[0] = 1.0f, s.col[1] = 0.55f, s.col[2] = 0.08f, s.life = Rnd(0.2, 0.45);
						break;
					default:  // biting: a long bright tail
						s.col[0] = 1.0f, s.col[1] = 0.93f, s.col[2] = 0.78f, s.life = Rnd(0.35, 0.85);
						break;
					}
					g_sparks.push_back(s);
				}
			}
			if (sp.mud > 0.0) {
				const double n = sp.mud * a_dt + Rnd(0, 1) * g_work->stone.wet;
				for (int k = 0; k < static_cast<int>(n) && g_sparks.size() < 1600; ++k) {
					Spark s;
					Vec3  d = RotateAbout(MV(), { 1, 0, 0 }, Gauss() * 0.25 + 0.05);
					d.x += Gauss() * 0.15;
					s.v = d.Normalized() * U(omega * he::Stone::kRadius * Rnd(0.8, 1.6));
					s.p = Cc();
					s.mud = true;
					s.col[0] = 0.16f, s.col[1] = 0.14f, s.col[2] = 0.12f, s.col[3] = 0.8f;
					s.life = Rnd(0.3, 0.6);
					g_sparks.push_back(s);
				}
			}
			const double g = U(9.8);
			for (auto& s : g_sparks) {
				s.age += a_dt;
				s.v.z -= g * a_dt * (s.mud ? 1.0 : 0.55);
				s.v = s.v * std::exp(-a_dt * (s.mud ? 0.6 : 1.4));
				s.p += s.v * a_dt;
				if (s.p.z < 0.2 && s.v.z < 0) {  // the floor
					s.p.z = 0.2;
					s.v.z *= -0.3;
					s.v.x *= 0.5, s.v.y *= 0.5;
				}
			}
			g_sparks.erase(std::remove_if(g_sparks.begin(), g_sparks.end(), [](const Spark& s) { return s.age >= s.life; }), g_sparks.end());
		}

		void DrawSparks()
		{
			std::vector<Render3D::Sprite> out;
			out.reserve(g_sparks.size() + 1);
			for (const auto& s : g_sparks) {
				Render3D::Sprite sp;
				const double k = 1.0 - s.age / s.life;
				sp.pos[0] = static_cast<float>(s.p.x), sp.pos[1] = static_cast<float>(s.p.y), sp.pos[2] = static_cast<float>(s.p.z);
				sp.kind = s.mud ? Render3D::Sprite::Kind::Smoke : Render3D::Sprite::Kind::Streak;
				sp.size = s.mud ? 0.25f : 0.09f;
				// a streak along its flight, its head where it is and its tail where it was 0.019 s ago, 2.4 pixels wide
				// (the preview's)
				float ax = 0, ay = 0, bx = 0, by = 0;
				const Vec3 tail = s.p - s.v * 0.019;
				if (!s.mud && Scene::Project(s.p, ax, ay) && Scene::Project(tail, bx, by)) {
					const Vec3  mid = (s.p + tail) * 0.5;
					const float dx = ax - bx, dy = ay - by, len = std::sqrt(dx * dx + dy * dy);
					const float ppu = std::max(0.01f, Scene::PixelsPerUnit(mid));
					sp.pos[0] = static_cast<float>(mid.x), sp.pos[1] = static_cast<float>(mid.y), sp.pos[2] = static_cast<float>(mid.z);
					sp.size = 1.2f * (std::max)(1.0f, g_ui) / ppu;
					sp.rot = std::atan2(-dx, -dy);
					sp.stretch = std::max(1.0f, len / (2.4f * (std::max)(1.0f, g_ui)));
				}
				const float a = static_cast<float>(s.mud ? k * 0.7 : std::pow(k, 0.6));
				sp.color[0] = s.col[0] * (s.mud ? 1.0f : 3.0f), sp.color[1] = s.col[1] * (s.mud ? 1.0f : 3.0f), sp.color[2] = s.col[2] * (s.mud ? 1.0f : 3.0f), sp.color[3] = a;
				out.push_back(sp);
			}
			smithy::Fire(out);
			Scene::SetSprites(std::move(out));
		}

		// ---------------------------------------------------------------- the grindstone moving
		void AnimateWheel()
		{
			if (!g_work) {
				return;
			}
			const double th = g_work->stone.theta, s = std::sin(th), c = std::cos(th);
			if (P.wheel >= 0) {
				const M3 R = AxisAngle({ 1, 0, 0 }, -th);  // the top of the stone runs away from you, as the game's
				Scene::Place(P.wheel, kWheelPivot - R * kWheelPivot, ToQuat(R), 1.0f);
			}
			if (P.link >= 0) {
				const Vec3 pin{ kLinkRest.x, kWheelPivot.y - kPinR * s, kWheelPivot.z - kPinR * c };
				const M3   R = AxisAngle({ 1, 0, 0 }, std::asin(Clamp(kPinR * s / kRod, -1, 1)));
				Scene::Place(P.link, pin - R * kLinkRest, ToQuat(R), 1.0f);
			}
			if (P.pedal >= 0) {
				const double dh = kPinR * (1 - c) + (kRod - std::sqrt(kRod * kRod - kPinR * kPinR * s * s));
				const M3     R = AxisAngle({ 1, 0, 0 }, std::asin(Clamp(dh / kPedalD, -1, 1)));
				Scene::Place(P.pedal, kPedalPivot - R * kPedalPivot, ToQuat(R), 1.0f);
			}
			// a wet stone darkens
			if (P.wheel >= 0) {
				auto&       lk = Scene::LookOf(P.wheel);
				const float w = static_cast<float>(1.0 - 0.42 * g_work->stone.wet);
				lk.tint[0] = lk.tint[1] = lk.tint[2] = w;
			}
		}

		// the steel's colour along the edge in hand: its heat (and where it's blued, blue for good)
		void TemperLook()
		{
			if (P.weapon < 0 || !g_work) {
				return;
			}
			auto& lk = Scene::LookOf(P.weapon);
			if (!HeatColours()) {
				lk.cookMode = 0;
				lk.emissive[0] = lk.emissive[1] = lk.emissive[2] = 0.0f;
				return;
			}
			if (g_bl) {
				const int e = g_bl->edge;
				lk.cookMode = 3;
				for (int b = 0; b < 12; ++b) {
					const int i0 = b * he::kSpots / 12, i1 = (b + 1) * he::kSpots / 12;
					double    h = 0;
					for (int i = i0; i < i1; ++i) {
						h = std::max(h, std::max(g_bl->heat[e][i], g_bl->lost[e][i] > 0.5 ? 0.9 : 0.0));
					}
					lk.cook[b] = static_cast<float>(h);
				}
				// along the blade, heel to tip, in the scene
				const Vec3 a = g_pos + g_rot * EdgePoint(e, 0.0), b = g_pos + g_rot * EdgePoint(e, 1.0), d = b - a;
				const double l2 = std::max(1e-6, d.Dot(d));
				lk.cookAxis[0] = static_cast<float>(d.x / l2), lk.cookAxis[1] = static_cast<float>(d.y / l2), lk.cookAxis[2] = static_cast<float>(d.z / l2);
				lk.cookRef[0] = static_cast<float>(a.x), lk.cookRef[1] = static_cast<float>(a.y), lk.cookRef[2] = static_cast<float>(a.z);
				// only near the edge, however it curves: the edge as 12 points in the blade's own plane, and the 3 cm the
				// colour fades over going in from it
				const Vec3 out = (g_rot * Vec3{ static_cast<double>(g_blade.edges[e].sign), 0, 0 }).Normalized();
				lk.spot[0] = static_cast<float>(out.x), lk.spot[1] = static_cast<float>(out.y), lk.spot[2] = static_cast<float>(out.z), lk.spot[3] = static_cast<float>(U(0.03));
				{
					const Vec3 ex = g_rot * Vec3{ 1, 0, 0 }, ey = g_rot * Vec3{ 0, 1, 0 };
					lk.edge[0] = static_cast<float>(g_pos.x), lk.edge[1] = static_cast<float>(g_pos.y), lk.edge[2] = static_cast<float>(g_pos.z), lk.edge[3] = 12.0f;
					lk.edge[4] = static_cast<float>(ex.x), lk.edge[5] = static_cast<float>(ex.y), lk.edge[6] = static_cast<float>(ex.z);
					lk.edge[8] = static_cast<float>(ey.x), lk.edge[9] = static_cast<float>(ey.y), lk.edge[10] = static_cast<float>(ey.z);
					for (int j = 0; j < 12; ++j) {
						const Vec3 p = EdgePoint(e, j / 11.0);  // (the blade's own frame: x across, y along)
						lk.edge[12 + j * 2] = static_cast<float>(p.x);
						lk.edge[13 + j * 2] = static_cast<float>(p.y);
					}
				}
				lk.emissive[0] = lk.emissive[1] = lk.emissive[2] = 0.0f;  // (no flashing)
			} else if (g_bt) {
				// each face its own patch, coloured by its own heat (the preview's): not the haft, not the rest of the head
				lk.cookMode = 3;
				for (auto& v : lk.cook) {
					v = 0.0f;
				}
				const int n = std::min<int>(8, static_cast<int>(std::min(g_bt->faces.size(), g_head.faces.size())));
				for (int k = 0; k < n; ++k) {
					const auto& st = g_bt->faces[k];
					const auto& fc = g_head.faces[k];
					lk.cook[k] = static_cast<float>((st.lost ? 0.9 : st.heat) * 0.8);
					const bool flange = fc.type == "flange";
					const Vec3 p = g_pos + g_rot * Vec3{ U(fc.p[0]), U(fc.p[1]), U(fc.p[2]) };
					const Vec3 nn = (g_rot * Vec3{ fc.n[0], fc.n[1], fc.n[2] }).Normalized();
					float*     o = lk.faces + k * 8;
					o[0] = static_cast<float>(p.x), o[1] = static_cast<float>(p.y), o[2] = static_cast<float>(p.z);
					o[3] = static_cast<float>(U(k < static_cast<int>(g_faceReach.size()) ? g_faceReach[k] : (flange ? 0.016 : 0.012)));
					o[4] = static_cast<float>(nn.x), o[5] = static_cast<float>(nn.y), o[6] = static_cast<float>(nn.z);
					o[7] = static_cast<float>(U(flange ? 0.09 : 0.06) * (flange ? 1.0 : -1.0));
				}
				lk.cookAxis[0] = lk.cookAxis[1] = lk.cookAxis[2] = 0.0f;
				lk.spot[3] = 0.0f;
				lk.edge[3] = static_cast<float>(-n);
				// a face coming up bright flashes
				double fl = 0;
				for (const auto& g : g_bt->faces) {
					fl = std::max(fl, g.flash);
				}
				(void)fl;
				lk.emissive[0] = lk.emissive[1] = lk.emissive[2] = 0.0f;  // (no flashing)
			}
		}

		// ---------------------------------------------------------------- each frame
		// the sounds, as the preview plays them: the game's grindstone loops (the pedal while you pump, the grind while
		// it bites), the blade's shing when an edge comes keen, the ring of a face, the fail when it blues
		void Sounds()
		{
			if (!g_work) {
				return;
			}
			const auto&  st = g_work->stone;
			const double sp = Clamp(st.omega / he::Stone::kSpin, 0, 1.3);
			const bool   treadle = (g_phase == Phase::Working || g_phase == Phase::Ask) && Overlay::KeyHeld(0x39);
			GameSound::Loop("pedal", GameSound::kPedal, kPV * static_cast<float>(treadle ? 0.7 : std::min(0.25, sp * 0.25)), static_cast<float>(Clamp(0.6 + 0.45 * sp, 0.5, 1.2)));
			const double grind = g_work->contact ? g_work->press * std::min(1.0, st.SpeedFactor()) : 0.0;
			GameSound::Loop("grind", GameSound::kGrind, kPV * static_cast<float>(grind), static_cast<float>(Clamp(0.75 + 0.3 * sp, 0.6, 1.2)));
			const auto& ev = g_work->ev;
			if (ev.spotDone) {
				g_flash = std::max(g_flash, 0.6);  // (the preview: a glint where it came keen)
			}
			if (ev.edgeDone) {
				GameSound::Play(GameSound::kShing, 0.9f * kPV);
				g_flash = 1.0;
				g_shake = std::max(g_shake, 0.75);
			}
			if (ev.faceDone) {
				Audio::Play({ "ting_0", kPV, 0.45f });
				GameSound::Play(GameSound::kTake, 0.5f * kPV, 0.9f);
				g_shake = std::max(g_shake, 0.6);
			}
			if (ev.blued) {
				static double s_failAt = -10.0;
				if (g_clock - s_failAt > 3.0) {
					GameSound::Play(GameSound::kFail, 0.6f * kPV);
					s_failAt = g_clock;
				}
				HintKey("lost", true);
			}
		}

		void Hints()
		{
			if (!g_work) {
				return;
			}
			const double since = g_clock - g_phaseAt;
			if (since > 0.4 && !g_seen.count("start")) {
				HintKey("start", true);
			}
			if (since > 7.0 && !g_pressedOnce) {
				HintOnce("idle");
			}
			if (g_work->contact) {
				HintOnce(g_bt ? "grind-blunt" : "grind");
				if (g_work->stone.omega < 3 && g_work->press > 0.5) {
					HintKey("slow");
				}
			}
			if (g_work->HeatHere() > 0.5) {
				HintKey("warm");
			}
		}

		void Step(double a_dt)
		{
			if (!g_work) {
				return;
			}
			he::Input in;
			in.mx = g_mx, in.my = g_my;
			const bool working = g_phase == Phase::Working && !g_help && !g_confirm && !g_trans && g_inspect < 0.05 && !g_inspectHold;
			in.press = working ? (g_lmb ? 1.0 : g_rmb ? 0.3 : 0.0) : 0.0;
			g_pressedOnce |= in.press > 0.0;
			g_flash *= std::exp(-a_dt * 3.2);
			in.treadle = (g_phase == Phase::Working || g_phase == Phase::Ask) && Overlay::KeyHeld(0x39);
			in.water = g_phase == Phase::Working && Overlay::KeyHeld(0x11);
			// a few small steps a frame: the edge's spots are narrow
			for (int k = 0; k < 3; ++k) {
				g_work->Step(a_dt / 3.0, in);
				SpawnSparks(a_dt / 3.0);
				Sounds();
			}
			g_sparkRate = Lerp(g_sparkRate, g_work->sparks.rate, Ease(20, a_dt));
			if (g_phase == Phase::Working) {
				if (g_work->ev.wantTurn && !g_trans) {
					Turn();
				}
				if (g_work->ev.allDone) {
					HintKey(g_bt ? "all-done-blunt" : "all-done", true);
					Finish();
				}
				Hints();
			}
		}

		void Look(double a_dt)
		{
			if (!g_work) {
				return;
			}
			AnimateWheel();
			// the weapon: at the stone (or held up to look at), easing between edges and faces
			const double lift = (0.012 + (g_work->pressT > 0 ? 0.0 : 0.008)) * (1.0 - g_work->press) + (g_work->contact && g_work->stone.omega < 2.5 ? Rnd(0, 0.0015) : 0.0);
			Vec3 p;
			M3   r;
			if (g_bl) {
				BladePose(g_bl->u, g_bl->alpha, lift, p, r);
			} else {
				HeadPose(g_bt->slide, g_bt->tilt, lift, p, r);
			}
			if (g_work->contact) {
				p.z += Rnd(-1, 1) * U(0.0004) * g_work->press;
			}
			const bool held = g_phase == Phase::Reading || g_phase == Phase::Result || (g_inspectHold && g_bl && g_phase == Phase::Working);
			g_inspect = Lerp(g_inspect, held && !g_trans ? 1.0 : 0.0, Ease(7, a_dt));
			if (g_inspect > 0.001) {
				Vec3 ip;
				M3   ir;
				InspectPose(ip, ir);
				const double k = Smooth(0, 1, g_inspect);
				p = p + (ip - p) * k;
				const Quat q = Quat::Nlerp(ToQuat(r), ToQuat(ir), k);
				// back to a matrix
				const Vec3 X = q.Rotate({ 1, 0, 0 }), Y = q.Rotate({ 0, 1, 0 }), Z = q.Rotate({ 0, 0, 1 });
				r = M3::Cols(X, Y, Z);
			}
			if (g_trans) {
				g_transT += a_dt / 0.5;
				const double k = Smooth(0, 1, g_transT);
				Vec3         tp = g_fromPos + (p - g_fromPos) * k;
				tp.z += std::sin(kPi * std::min(1.0, g_transT)) * U(0.14);
				const Quat q = Quat::Nlerp(g_fromRot, ToQuat(r), k);
				g_pos = tp;
				const Vec3 X = q.Rotate({ 1, 0, 0 }), Y = q.Rotate({ 0, 1, 0 }), Z = q.Rotate({ 0, 0, 1 });
				g_rot = M3::Cols(X, Y, Z);
				if (g_transT >= 1.0) {
					g_trans = false;
				}
			} else {
				g_pos = p;
				g_rot = r;
			}
			PlaceWeapon(g_pos, g_rot);
			TemperLook();
			{
				// a lantern hung over the stone, so the steel shows whatever the hour
				const Vec3 lamp{ 0.35, 1.45, 0.75 };
				smithy::Place(Config::Get().lantern ? &lamp : nullptr);
			}
			{
				auto items = smithy::Items();
				Scene::SetMeshes(std::move(items));
			}
			DrawSparks();
			// the camera: a little toward the work while it bites, and a shudder from the stone
			g_push = Lerp(g_push, g_work->contact ? 1.0 : 0.0, Ease(g_work->contact ? 1.2 : 0.8, a_dt));
			const double pushK = 0.2 * Smooth(0, 1, g_push) * (1.0 - g_inspect);
			const double sh = (g_work->contact ? g_work->press * std::min(1.0, g_work->stone.omega / 7.3) * 0.08 : 0.0) + g_shake * 0.5;
			g_shake *= std::exp(-a_dt * 6);
			const auto& v = kViews[g_view];
			Vec3        eye = v.eye + (Cc() - v.eye) * pushK, look = v.look + (Cc() - v.look) * pushK * 1.6;
			eye.x += std::sin(g_clock * 0.31) * 0.4 + Rnd(-1, 1) * sh;
			eye.y += std::sin(g_clock * 0.47) * 0.3 + Rnd(-1, 1) * sh;
			look.z += Rnd(-1, 1) * sh * 0.5;
			Scene::SetEye(eye, look, 38.0f);
		}

		// ---------------------------------------------------------------- input
		void ProcessActs()
		{
			std::vector<Act> acts;
			{
				std::lock_guard lk(g_actMtx);
				acts.swap(g_acts);
			}
			for (const auto a : acts) {
				switch (a) {
				case Act::ByHand:
					if (g_phase == Phase::Ask) {
						g_phase = Phase::Working;
						g_phaseAt = g_clock;
						GameSound::Play(GameSound::kOpen, 0.8f * kPV);
						spdlog::info("{} {} by hand", IsBow() ? "Restringing" : "Sharpening", g_job.name);
					}
					break;
				case Act::Quick:
					if (g_phase == Phase::Ask) {
						spdlog::info("Quick: the game's own {} is kept", g_job.name);
						CloseWork();
						return;
					}
					break;
				case Act::Abandon:
					if (g_phase == Phase::Working) {
						g_confirm = true;
					}
					break;
				case Act::AbandonYes:
					spdlog::info("Stopped: the game's own {} is kept", g_job.name);
					CloseWork();
					return;
				case Act::AbandonNo:
					g_confirm = false;
					break;
				case Act::Done:
					if (g_phase == Phase::Result) {
						Apply();
						CloseWork();
						return;
					}
					if (g_phase == Phase::Working && IsBow()) {
						bow::Finish();  // (finished early: it's judged as it stands)
					} else if (g_phase == Phase::Working && g_work && g_work->Sharpness() > 0.0) {
						Finish();  // (finished early: it's judged as it stands)
					}
					break;
				case Act::Help:
					break;  // (no help card: the preview's hints say it)
					break;
				case Act::Turn:
					if (g_phase == Phase::Working) {
						Turn();
					}
					break;
				case Act::View:
					g_view = 1 - g_view;
					break;
				case Act::Again:  // keep working: back to the stone (nothing is set until Finished)
					if (g_phase == Phase::Result) {
						g_phase = Phase::Working;
						g_phaseAt = g_clock;
						if (IsBow()) {
							bow::Again();
						}
					}
					break;
				}
			}
		}

		void HandleInput()
		{
			float mx = 0, my = 0, W = 1, H = 1;
			Overlay::MousePos(mx, my);
			Overlay::ScreenSize(W, H);
			g_mx = Clamp(mx / std::max(1.0f, W), 0.0, 1.0);
			g_my = Clamp(my / std::max(1.0f, H), 0.0, 1.0);
			for (const auto& pr : Overlay::TakePresses()) {
				if (pr.onUi && pr.down) {
					continue;
				}
				if (pr.button == 0) {
					g_lmb = pr.down;
				} else if (pr.button == 1) {
					g_rmb = pr.down;
				}
			}
			if (!Overlay::ButtonHeld(0)) {
				g_lmb = false;
			}
			if (!Overlay::ButtonHeld(1)) {
				g_rmb = false;
			}
			g_inspectHold = Overlay::KeyHeld(0x10);  // Q: look at the edge
			for (const int k : Overlay::TakeKeys()) {
				if (IsBow() && bow::Key(k)) {
					continue;
				}
				if (k == Config::Get().turnKey || k == Overlay::kPadTurnKey) {  // F, or the key chosen in the settings
					if (!IsBow()) {
						Post(Act::Turn);
					}
					continue;
				}
				switch (k) {
				case 0x2E:  // C
					Post(Act::View);
					break;
				case 0x1C:  // Enter
					Post(g_phase == Phase::Ask ? Act::ByHand : g_confirm ? Act::AbandonYes : Act::Done);
					break;
				case 0x0F:  // Tab
				case 0x01:  // Esc
					if (g_help) {
						g_help = false;
					} else if (g_phase == Phase::Ask) {
						Post(Act::Quick);
					} else if (g_confirm) {
						Post(Act::AbandonNo);
					} else if (g_phase == Phase::Working) {
						Post(Act::Abandon);
					} else if (g_phase == Phase::Result) {
						Post(Act::Done);
					}
					break;
				default:
					break;
				}
			}
		}

		// ---------------------------------------------------------------- the interface: the preview's HUD, 1:1
		// soot black, bone-white text, one ember orange; Barlow Condensed; thin-ruled bands that fade at their ends
		ImU32 kInkC = IM_COL32(235, 229, 214, 255);
		ImU32 kDimC = IM_COL32(166, 159, 143, 255);
		ImU32 kEmber = IM_COL32(255, 179, 90, 255);
		ImU32 kOk = IM_COL32(159, 211, 138, 255);
		ImU32 kBad = IM_COL32(255, 122, 92, 255);
		constexpr ImU32 kGoodT = IM_COL32(191, 240, 168, 255);
		constexpr ImU32 kBadT = IM_COL32(255, 106, 76, 255);
		ImU32 kLegend = IM_COL32(232, 207, 122, 255);
		// the interface style (UiLook): its colours over the mod's own each frame
		const UiLook::Palette kOwnPal{ IM_COL32(235, 229, 214, 255), IM_COL32(166, 159, 143, 255), IM_COL32(255, 179, 90, 255), IM_COL32(159, 211, 138, 255), IM_COL32(255, 122, 92, 255), IM_COL32(232, 207, 122, 255) };
		void ApplyLook()
		{
			UiLook::Palette p;
			UiLook::Apply(Config::Get().uiStyle, p, kOwnPal);
			kInkC = p.ink, kDimC = p.dim, kEmber = p.ember, kOk = p.ok, kBad = p.bad, kLegend = p.legend;
			const Ui::Fonts& src = UiLook::Diary() ? Ui::FL : Ui::FM;  // (Dear Diary: the light condensed type)
			F.g13 = src.g13, F.g14 = src.g14, F.g15 = src.g15, F.g15b = src.g15b, F.g16 = src.g16, F.g17 = src.g17;
			F.g18 = src.g18, F.g19 = src.g19, F.g21 = src.g21, F.g30 = src.g30, F.g34 = src.g34, F.g46 = src.g46;
		}
		constexpr ImU32 kSure = IM_COL32(207, 224, 176, 255);

		// a black band that fades at its ends, hairlines above and below that fade too (Skyrim's menu framing)
		void Band(ImDrawList* a_dl, ImVec2 a_a, ImVec2 a_b)
		{
			{  // (the style's own: a full-width band is a card, or the strip along the bottom; a narrower one a box)
				const ImVec2 ds = ImGui::GetIO().DisplaySize;
				if (a_b.x - a_a.x >= ds.x * 0.98f ? UiLook::Surface(a_dl, a_a, a_b, a_b.y < ds.y - 1.0f, S(1)) : UiLook::Box(a_dl, a_a, a_b, S(1))) {
					return;
				}
			}
			const float w = a_b.x - a_a.x, e = w * 0.14f;
			const ImU32 c0 = IM_COL32(0, 0, 0, 0), c1 = IM_COL32(0, 0, 0, 199);
			a_dl->AddRectFilledMultiColor(a_a, ImVec2(a_a.x + e, a_b.y), c0, c1, c1, c0);
			a_dl->AddRectFilled(ImVec2(a_a.x + e, a_a.y), ImVec2(a_b.x - e, a_b.y), c1);
			a_dl->AddRectFilledMultiColor(ImVec2(a_b.x - e, a_a.y), a_b, c1, c0, c0, c1);
			const ImU32 l0 = IM_COL32(235, 229, 214, 0), l1 = IM_COL32(235, 229, 214, 153);
			for (const float y : { a_a.y, a_b.y - 1.0f }) {
				const float h = (std::max)(1.0f, g_ui);
				a_dl->AddRectFilledMultiColor(ImVec2(a_a.x, y), ImVec2(a_a.x + w * 0.22f, y + h), l0, l1, l1, l0);
				a_dl->AddRectFilled(ImVec2(a_a.x + w * 0.22f, y), ImVec2(a_b.x - w * 0.22f, y + h), l1);
				a_dl->AddRectFilledMultiColor(ImVec2(a_b.x - w * 0.22f, y), ImVec2(a_b.x, y + h), l1, l0, l0, l1);
			}
		}

		// text with a soft dark shadow under it (the preview's text-shadow)
		void ShText(ImDrawList* a_dl, ImFont* a_f, ImVec2 a_p, ImU32 a_c, const std::string& a_s)
		{
			a_dl->AddText(a_f, a_f->FontSize, ImVec2(a_p.x, a_p.y + S(2)), IM_COL32(0, 0, 0, 170), a_s.c_str());
			a_dl->AddText(a_f, a_f->FontSize, a_p, a_c, a_s.c_str());
		}
		float TW(ImFont* a_f, const std::string& a_s) { return a_f->CalcTextSizeA(a_f->FontSize, FLT_MAX, 0.0f, a_s.c_str()).x; }

		// a line with <em>...</em> (ember) and <b>...</b> (a colour of its own) runs, centred
		void RichC(ImDrawList* a_dl, ImFont* a_f, float a_cx, float a_y, ImU32 a_c, ImU32 a_em, const std::string& a_s, bool a_shadow = true)
		{
			struct Run
			{
				std::string t;
				ImU32       c;
			};
			std::vector<Run> runs;
			std::size_t      i = 0;
			ImU32            cur = a_c;
			std::string      buf;
			while (i < a_s.size()) {
				if (a_s.compare(i, 4, "<em>") == 0 || a_s.compare(i, 3, "<b>") == 0) {
					runs.push_back({ buf, cur });
					buf.clear();
					cur = a_em;
					i += a_s[i + 1] == 'e' ? 4 : 3;
				} else if (a_s.compare(i, 5, "</em>") == 0 || a_s.compare(i, 4, "</b>") == 0) {
					runs.push_back({ buf, cur });
					buf.clear();
					cur = a_c;
					i += a_s[i + 2] == 'e' ? 5 : 4;
				} else {
					buf += a_s[i++];
				}
			}
			runs.push_back({ buf, cur });
			float w = 0;
			for (const auto& r : runs) {
				w += TW(a_f, r.t);
			}
			float x = a_cx - w * 0.5f;
			for (const auto& r : runs) {
				if (a_shadow) {
					ShText(a_dl, a_f, ImVec2(x, a_y), r.c, r.t);
				} else {
					a_dl->AddText(a_f, a_f->FontSize, ImVec2(x, a_y), r.c, r.t.c_str());
				}
				x += TW(a_f, r.t);
			}
		}

		// a bar: dark, a hairline border, filled with a colour (or the heat's gradient)
		void BarP(ImDrawList* a_dl, float a_x, float a_y, float a_w, float a_h, float a_v, ImU32 a_fill, bool a_heat = false)
		{
			a_dl->AddRectFilled(ImVec2(a_x, a_y), ImVec2(a_x + a_w, a_y + a_h), UiLook::Track(1.0f));
			const float fw = a_w * std::clamp(a_v, 0.0f, 1.0f);
			if (a_heat) {
				// #8a8a8a, #e8cf7a 50%, #b86a2a 66%, #7c4a9a 80%, #4f74c8 - shown up to the fill
				const float  stops[5] = { 0.0f, 0.5f, 0.66f, 0.8f, 1.0f };
				const ImU32  cols[5] = { IM_COL32(138, 138, 138, 255), IM_COL32(232, 207, 122, 255), IM_COL32(184, 106, 42, 255), IM_COL32(124, 74, 154, 255), IM_COL32(79, 116, 200, 255) };
				for (int k = 0; k < 4; ++k) {
					const float x0 = a_x + a_w * stops[k], x1 = a_x + a_w * stops[k + 1];
					const float cx1 = (std::min)(x1, a_x + fw);
					if (cx1 <= x0) {
						break;
					}
					const float t = (cx1 - x0) / (x1 - x0);
					const ImVec4 c0 = ImGui::ColorConvertU32ToFloat4(cols[k]), c1v = ImGui::ColorConvertU32ToFloat4(cols[k + 1]);
					const ImU32  c1 = ImGui::ColorConvertFloat4ToU32(ImVec4(c0.x + (c1v.x - c0.x) * t, c0.y + (c1v.y - c0.y) * t, c0.z + (c1v.z - c0.z) * t, 1.0f));
					a_dl->AddRectFilledMultiColor(ImVec2(x0, a_y), ImVec2(cx1, a_y + a_h), cols[k], c1, c1, cols[k]);
				}
			} else if (fw > 0.5f) {
				a_dl->AddRectFilled(ImVec2(a_x, a_y), ImVec2(a_x + fw, a_y + a_h), a_fill);
			}
			a_dl->AddRect(ImVec2(a_x, a_y), ImVec2(a_x + a_w, a_y + a_h), UiLook::TrackEdge(1.0f));
		}

		// ---- #ang: the angle (blades) or the square (heads), up top; not for Epic and Legendary work
		void Gauge(float W, float /*H*/)
		{
			if (!g_work || g_work->skill >= 4) {
				return;
			}
			const float a = static_cast<float>(1.0 - g_inspect);
			if (a < 0.02f) {
				return;
			}
			auto*       dl = ImGui::GetBackgroundDrawList();
			const bool  pad = Overlay::UsingPad();
			const float w = (std::min)(S(460), W * 0.9f), x0 = W * 0.5f - w * 0.5f, y0 = S(70);
			const float h = S(8) + F.g34->FontSize * 1.05f + S(8) + S(22) + S(4) + F.g17->FontSize * 1.45f + S(10);
			Band(dl, ImVec2(x0, y0), ImVec2(x0 + w, y0 + h));
			std::string t, sub;
			ImU32       tc;
			double      needle, z0, zw;
			const double er = g_work->angleErr;
			if (g_bt) {
				const double te = er, ab = std::abs(te);
				const bool   spike = g_bt->face < static_cast<int>(g_head.faces.size()) && g_head.faces[g_bt->face].type == "spike";
				t = ab <= 2 ? (spike ? Tr("Flat to the stone") : Tr("Square to the stone")) : ab <= 5 ? (te > 0 ? Tr("Tipping forward") : Tr("Tipping back"))
				    : (spike ? Tr("Off its side: you're blunting the spike") : Tr("Rocking: you're rounding the face"));
				tc = ab <= 2 ? kGoodT : ab <= 5 ? kEmber : kBadT;
				sub = ab > 2 ? (te > 0 ? Tr(pad ? "push the stick up" : "move the mouse up") : Tr(pad ? "push the stick down" : "move the mouse down"))
				    : g_work->contact ? (g_bt->faces[g_bt->face].done ? (spike ? Tr("orange sparks: this side is sharp") : Tr("orange sparks: this face is dressed"))
				                                                      : (spike ? Tr("white sparks: sharpening the spike, keep its side flat") : Tr("white sparks: grinding the dents out, hold it square")))
				                      : (spike ? Tr("press the spike's side to the stone") : Tr("press the face to the stone"));
				needle = Clamp((te + 15) / 30, 0, 1), z0 = 13.0 / 30, zw = 4.0 / 30;
			} else {
				t = er > 8 ? Tr("Too steep") : er < -8 ? Tr("Too shallow") : er > 4 ? Tr("A little steep") : er < -4 ? Tr("A little shallow") : Tr("Good angle");
				tc = std::abs(er) <= 4 ? kGoodT : std::abs(er) <= 8 ? kEmber : kBadT;
				const int    ci = static_cast<int>(Clamp(std::round(g_bl->u * he::kSpots - 0.5), 0, he::kSpots - 1));
				const bool   done = g_bl->Keen(g_bl->edge, ci) > 0.93;
				sub = er > 4 ? Tr(pad ? "push the stick down" : "move the mouse down") : er < -4 ? Tr(pad ? "push the stick up" : "move the mouse up")
				             : g_work->contact ? (done ? Tr("orange sparks: this spot is sharp, move along") : Tr("white sparks: sharpening, keep the blade moving"))
				                               : Tr("press the blade to the stone");
				const double av = g_bl->alpha / kDeg;
				needle = Clamp((av - 4) / 41, 0, 1), z0 = (g_blade.ideal - 4 - 4) / 41, zw = 8.0 / 41;
			}
			float y = y0 + S(8);
			RichC(dl, F.g34, W * 0.5f, y, Alpha(tc, a), Alpha(tc, a), t);
			y += F.g34->FontSize * 1.05f + S(8);
			// the gauge: an end label either side of the track
			const float ew = S(52), gap = S(10), tx0 = x0 + S(18) + ew + gap, tx1 = x0 + w - S(18) - ew - gap, th = S(12);
			dl->AddText(F.g14, F.g14->FontSize, ImVec2(x0 + S(18), y + (th - F.g14->FontSize) * 0.5f), Alpha(kDimC, a), Tr(g_bt ? "tilted back" : "shallow").c_str());
			dl->AddText(F.g14, F.g14->FontSize, ImVec2(tx1 + gap, y + (th - F.g14->FontSize) * 0.5f), Alpha(kDimC, a), Tr(g_bt ? "tilted fwd" : "steep").c_str());
			dl->AddRectFilled(ImVec2(tx0, y), ImVec2(tx1, y + th), IM_COL32(0, 0, 0, static_cast<int>(140 * a)));
			dl->AddRectFilled(ImVec2(tx0 + (tx1 - tx0) * static_cast<float>(z0), y), ImVec2(tx0 + (tx1 - tx0) * static_cast<float>(z0 + zw), y + th), IM_COL32(159, 211, 138, static_cast<int>(140 * a)));
			dl->AddRect(ImVec2(tx0, y), ImVec2(tx1, y + th), IM_COL32(255, 255, 255, static_cast<int>(51 * a)));
			const float nx = tx0 + (tx1 - tx0) * static_cast<float>(needle);
			dl->AddRectFilled(ImVec2(nx - S(3), y - S(6)), ImVec2(nx + S(3), y + th + S(6)), IM_COL32(0, 0, 0, static_cast<int>(90 * a)));
			dl->AddRectFilled(ImVec2(nx - S(2), y - S(6)), ImVec2(nx + S(2), y + th + S(6)), Alpha(IM_COL32(255, 255, 255, 255), a));
			y += th + S(4) + S(8);
			RichC(dl, F.g17, W * 0.5f, y, Alpha(kInkC, a), Alpha(kInkC, a), sub);
		}

		// a share as a whole per cent: 100 only once it's truly done (a last dull spot left reads 99, not a rounded 100)
		int Pct(double a_v, bool a_done)
		{
			const int p = static_cast<int>(std::round(a_v * 100));
			return a_done ? 100 : std::min(p, 99);
		}

		// ---- #cond: the bottom panel
		float g_panelTop = 0.0f;
		void Panel(float W, float H)
		{
			if (!g_work) {
				return;
			}
			auto*       dl = ImGui::GetBackgroundDrawList();
			const bool  legend = g_work->skill >= 4;
			const float w = (std::min)(S(460), W * 0.86f), x0 = W * 0.5f - w * 0.5f, padX = S(16);
			const float rowH = S(7) + S(20) + S(7), subH = S(20);
			const int   subs = 2 + (legend ? 1 : 0);
			const float h = S(10) + rowH * 2 + subH * subs + S(10), y0 = H - S(18) - h;
			g_panelTop = y0;
			Band(dl, ImVec2(x0, y0), ImVec2(x0 + w, y0 + h));
			float       y = y0 + S(10) + S(7);
			const float lx = x0 + padX, bx = lx + S(74) + S(10), vx = x0 + w - padX - S(60), bw = vx - S(10) - bx;
			const float k = static_cast<float>(g_work->Sharpness());
			dl->AddText(F.g15, F.g15->FontSize, ImVec2(lx, y + (S(20) - F.g15->FontSize) * 0.5f), kDimC, Tr(g_bt ? "Dressed" : "Sharpness").c_str());
			BarP(dl, bx, y + S(3), bw, S(14), k, kInkC);
			{
				const std::string v = fmt::format("{}%", Pct(k, g_work->AllDone()));
				dl->AddText(F.g15, F.g15->FontSize, ImVec2(vx + S(60) - TW(F.g15, v), y + (S(20) - F.g15->FontSize) * 0.5f), kInkC, v.c_str());
			}
			y += rowH;
			const double hm = g_work->HeatHere();
			const char*  hl = hm < 0.32 ? N_("cool") : hm < 0.5 ? N_("warm") : hm < 0.6 ? N_("straw") : hm < 0.72 ? N_("bronze") : hm < 0.84 ? N_("purple") : N_("blue");
			dl->AddText(F.g15, F.g15->FontSize, ImVec2(lx, y + (S(20) - F.g15->FontSize) * 0.5f), kDimC, Tr("Heat").c_str());
			BarP(dl, bx, y + S(5), bw, S(10), static_cast<float>(Clamp(hm / 0.86, 0, 1)), kInkC, true);
			{
				const std::string v = Tr(hl);
				dl->AddText(F.g15, F.g15->FontSize, ImVec2(vx + S(60) - TW(F.g15, v), y + (S(20) - F.g15->FontSize) * 0.5f), kInkC, v.c_str());
			}
			y += rowH;
			// each edge (face), and the key to turn
			std::string line;
			const bool  pad = Overlay::UsingPad();
			if (g_bl) {
				auto bl = [&](int i) {
					const double f = g_bl->BluedShare(i);
					return f > 0 ? TrF(" ({}% blued)", std::max(1, static_cast<int>(std::round(f * 100)))) : std::string();
				};
				if (g_bl->Count() > 1) {
					for (int i = 0; i < 2; ++i) {
						line += fmt::format("{}{}{}", i == g_bl->edge ? "\xe2\x96\xb8 " : "", TrF("Edge {}: {}%", i + 1, Pct(g_bl->MeanKeen(i), g_bl->EdgeDone(i))), bl(i));
						line += "   \xc2\xb7   ";
					}
					line += TrF("{} to turn the blade", pad ? Pad().y : Config::TurnKeyName());
				} else if (!bl(0).empty()) {
					line = Tr("Edge") + bl(0);
				}
			} else {
				for (int i = 0; i < g_bt->Count(); ++i) {
					const auto& f = g_bt->faces[i];
					const std::string nm = g_head.mace ? TrF("Flange {}", i + 1)
					                     : g_head.faces[i].type == "face" ? (g_bt->Count() > 1 && i > 0 && g_head.faces[0].type == "face" ? Tr("Back face") : Tr("Face"))
					                     : (i > 0 && g_head.faces[i - 1].type == "spike" ? Tr("Spike, other side") : Tr("Spike"));
					line += fmt::format("{}{}: {}{}", i == g_bt->face ? "\xe2\x96\xb8 " : "", nm, f.done ? std::string("\xe2\x9c\x93") : fmt::format("{}%", static_cast<int>(std::round(g_bt->Progress(i) * 100))),
						f.round > 0.2 ? Tr(" (rounded)") : "");
					line += "   \xc2\xb7   ";
				}
				line += g_bt->Count() > 1 ? TrF("{} for the next", pad ? Pad().y : Config::TurnKeyName()) : std::string();
			}
			RichC(dl, F.g14, W * 0.5f, y + (subH - F.g14->FontSize) * 0.5f, kDimC, kDimC, line, false);
			y += subH;
			// the edge check
			std::string chk;
			ImU32       cc = kSure;
			if (g_bt) {
				std::string what;
				if (g_head.mace) {
					what = TrF("{} flanges", g_head.faces.size());
				} else {
					for (std::size_t i = 0; i < g_head.faces.size(); ++i) {
						if (i > 0 && g_head.faces[i].type == "spike" && g_head.faces[i - 1].type == "spike") {
							continue;  // (a spike's two sides: one spike)
						}
						what += (i ? " + " : "") + Tr(g_head.faces[i].type == "face" ? "face" : "spike");
					}
				}
				chk = TrF("Head check: <b>{}</b> to dress", what);
			} else {
				const auto&       d = g_blade.decision;
				const std::string lab = d == "single" ? Tr("single-edged") : d == "axe" ? (g_blade.edges.size() > 1 ? Tr("double-bit axe") : Tr("axe")) : Tr("double-edged");
				const int         pct = static_cast<int>(std::round(g_blade.conf * 100));
				if (g_blade.conf >= 0.7) {
					chk = TrF("Edge check: <b>{}</b>", lab);
				} else {
					chk = TrF("Edge check: unsure ({}%), using <b>{}</b>", pct, lab);
					cc = kLegend;
				}
			}
			RichC(dl, F.g14, W * 0.5f, y + (subH - F.g14->FontSize) * 0.5f, IM_COL32(166, 159, 143, 204), cc, chk, false);
			y += subH;
			if (legend) {
				const char* l = g_work->Legendary() ? (g_bt ? N_("Legendary work: no guide, rock it even 3\xc2\xb0 and it rounds, and only a flawless head goes beyond.")
				                                           : N_("Legendary work: no angle guide, a narrower true angle, and the steel must never blue."))
				                                    : (g_bt ? N_("Epic work: no guide. Keep it square by feel.") : N_("Epic work: no angle guide. Read the sparks."));
				RichC(dl, F.g14, W * 0.5f, y + (subH - F.g14->FontSize) * 0.5f, kLegend, kLegend, Tr(l), false);
			}
		}

		// ---- #hint: just above the bottom panel
		void HintLine(float W, float /*H*/)
		{
			if (!Config::Get().hints || g_hint.empty()) {
				return;
			}
			const double age = g_clock - g_hintAt;
			if (age > 4.6) {
				return;
			}
			const float a = static_cast<float>(Clamp(age / 0.4, 0, 1) * Clamp((4.6 - age) / 0.4, 0, 1));
			auto*       dl = ImGui::GetBackgroundDrawList();
			const float y = (g_panelTop > 0 ? g_panelTop : ImGui::GetIO().DisplaySize.y - S(130)) - S(14) - F.g21->FontSize;
			RichC(dl, F.g21, W * 0.5f, y, Alpha(kInkC, a), Alpha(kEmber, a), g_hint);
		}

		// ---- #keys: bottom right, a column of what does what
		void KeyBar(float W, float H)
		{
			const bool pad = Overlay::UsingPad();
			// a line: words and keys mixed ("Spin the stone [Space] hold")
			std::vector<std::vector<std::pair<std::string, bool>>> lines;
			auto L = [&](std::initializer_list<std::pair<std::string, bool>> a_l) { lines.emplace_back(a_l); };
			if (g_phase == Phase::Working && IsBow()) {
				bow::KeyLines(lines);
			} else if (g_phase == Phase::Working) {
				if (pad) {
					L({ { Tr("Spin the stone"), false }, { Pad().a, true }, { Tr("hold"), false } });
					L({ { Tr(g_bt ? "Slide and rock the head" : "Slide and angle the blade"), false }, { Tr("Left stick"), true } });
					L({ { Tr("Press to the stone"), false }, { Pad().rt, true } });
					L({ { Tr(g_bt ? "Next face" : "Turn the blade over"), false }, { Pad().y, true } });
					L({ { Tr("Done"), false }, { Pad().menu, true }, { "\xc2\xb7 " + Tr("Stop"), false }, { Pad().b, true } });
				} else {
					L({ { Tr("Spin the stone"), false }, { "Space", true }, { Tr("hold"), false } });
					if (g_bt) {
						L({ { Tr("Slide and rock the head"), false }, { Tr("Mouse"), true }, { Tr("(up / down: keep it square)"), false } });
					} else {
						L({ { Tr("Slide and angle the blade"), false }, { Tr("Mouse"), true } });
					}
					L({ { Tr("Press to the stone"), false }, { "LMB", true } });
					L({ { Tr(g_bt ? "Next face" : "Turn the blade over"), false }, { Config::TurnKeyName(), true }, { "\xc2\xb7 " + Tr("View"), false }, { "C", true } });
					L({ { Tr("Done"), false }, { "Enter", true }, { "\xc2\xb7 " + Tr("Stop"), false }, { "Tab", true } });
				}
			}
			if (lines.empty()) {
				return;
			}
			auto*       dl = ImGui::GetForegroundDrawList();
			const float lh = S(22) + S(5), kh = S(22);
			float       y = H - S(18) - lh * lines.size() + S(5);
			for (const auto& ln : lines) {
				float w = 0;
				for (const auto& [t, key] : ln) {
					w += key ? (std::max)(S(24), TW(F.g13, t) + S(12)) + S(8) : TW(F.g15, t) + S(8);
				}
				float x = W - S(18) - w + S(8);
				for (const auto& [t, key] : ln) {
					if (key) {
						const float kw = (std::max)(S(24), TW(F.g13, t) + S(12));
						ImU32 ktc = IM_COL32(255, 255, 255, 255);
						if (!UiLook::KeyCap(dl, ImVec2(x, y), ImVec2(x + kw, y + kh), S(1), ktc)) {
							dl->AddRectFilled(ImVec2(x, y), ImVec2(x + kw, y + kh), IM_COL32(0, 0, 0, 115), S(3));
							dl->AddRect(ImVec2(x, y), ImVec2(x + kw, y + kh), IM_COL32(235, 229, 214, 140), S(3));
						}
						dl->AddText(F.g13, F.g13->FontSize, ImVec2(x + (kw - TW(F.g13, t)) * 0.5f, y + (kh - F.g13->FontSize) * 0.5f), ktc, t.c_str());
						x += kw + S(8);
					} else {
						ShText(dl, F.g15, ImVec2(x, y + (kh - F.g15->FontSize) * 0.5f), kInkC, t);
						x += TW(F.g15, t) + S(8);
					}
				}
				y += lh;
			}
		}

		// a button as the preview draws them: dark, a hairline border; the primary one ember
		bool Button(const char* a_id, const std::string& a_text, float a_x, float a_y, bool a_primary, float* a_w = nullptr)
		{
			const std::string a_label = UiLook::Caps(a_text);
			auto*       dl = ImGui::GetWindowDrawList();
			ImFont*     f = a_primary ? F.g19 : F.g15;
			const float w = TW(f, a_label) + (a_primary ? S(44) : S(28)), h = a_primary ? S(46) : S(40);
			if (a_w) {
				*a_w = w;
				return false;
			}
			bool       hov = false;
			const bool r = Clicked(a_id, ImVec2(a_x, a_y), ImVec2(a_x + w, a_y + h), &hov, true);
			ImU32 btc = kInkC;
			if (UiLook::ButtonFace(dl, ImVec2(a_x, a_y), ImVec2(a_x + w, a_y + h), a_primary, hov, S(1), btc, kInkC, kDimC)) {
			} else if (a_primary) {
				dl->AddRectFilledMultiColor(ImVec2(a_x, a_y), ImVec2(a_x + w, a_y + h), IM_COL32(58, 36, 20, 255), IM_COL32(58, 36, 20, 255), IM_COL32(34, 21, 12, 255), IM_COL32(34, 21, 12, 255));
				dl->AddRect(ImVec2(a_x, a_y), ImVec2(a_x + w, a_y + h), hov ? IM_COL32(220, 160, 100, 255) : IM_COL32(168, 112, 60, 255), S(2));
			} else {
				dl->AddRectFilled(ImVec2(a_x, a_y), ImVec2(a_x + w, a_y + h), IM_COL32(10, 9, 8, 168), S(2));
				dl->AddRect(ImVec2(a_x, a_y), ImVec2(a_x + w, a_y + h), hov ? IM_COL32(235, 229, 214, 153) : IM_COL32(235, 229, 214, 71), S(2));
			}
			dl->AddText(f, f->FontSize, ImVec2(a_x + (w - TW(f, a_label)) * 0.5f, a_y + (h - f->FontSize) * 0.5f), btc, a_label.c_str());
			return r;
		}
		// a row of buttons, centred: returns which was clicked (-1 none)
		int Buttons(const char* a_id, const std::vector<std::pair<std::string, bool>>& a_bs, float a_cx, float a_y)
		{
			float total = 0, w = 0;
			for (const auto& [t, p] : a_bs) {
				Button("", t, 0, 0, p, &w);
				total += w + S(10);
			}
			float x = a_cx - (total - S(10)) * 0.5f;
			int   hit = -1;
			for (std::size_t i = 0; i < a_bs.size(); ++i) {
				ImGui::PushID(a_id);
				ImGui::PushID(static_cast<int>(i));
				Button("", a_bs[i].first, 0, 0, a_bs[i].second, &w);
				const float h = a_bs[i].second ? S(46) : S(40);
				if (Button("b", a_bs[i].first, x, a_y + (S(46) - h) * 0.5f, a_bs[i].second)) {
					hit = static_cast<int>(i);
				}
				ImGui::PopID();
				ImGui::PopID();
				x += w + S(10);
			}
			return hit;
		}

		// the overlay behind a card: darkened toward the edges (the preview's radial)
		void Shade(ImDrawList* a_dl, float W, float H, float a_a)
		{
			const ImU32 c = IM_COL32(0, 0, 0, static_cast<int>(110 * a_a)), e = IM_COL32(0, 0, 0, static_cast<int>(180 * a_a));
			a_dl->AddRectFilled(ImVec2(0, 0), ImVec2(W, H), c);
			a_dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(W, H * 0.3f), e, e, IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0));
			a_dl->AddRectFilledMultiColor(ImVec2(0, H * 0.7f), ImVec2(W, H), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0), e, e);
		}

		// the ornament under a title: two rules fading in to a small diamond
		void Ornament(ImDrawList* a_dl, float a_cx, float a_y, float a_w)
		{
			if (UiLook::Ornament(a_dl, a_cx, a_y, a_w, S(1))) {
				return;
			}
			const ImU32 c0 = IM_COL32(235, 229, 214, 0), c1 = IM_COL32(235, 229, 214, 178);
			a_dl->AddRectFilledMultiColor(ImVec2(a_cx - a_w * 0.5f, a_y), ImVec2(a_cx - S(14), a_y + (std::max)(1.0f, g_ui)), c0, c1, c1, c0);
			a_dl->AddRectFilledMultiColor(ImVec2(a_cx + S(14), a_y), ImVec2(a_cx + a_w * 0.5f, a_y + (std::max)(1.0f, g_ui)), c1, c0, c0, c1);
			const float r = S(6.4f);
			a_dl->AddQuad(ImVec2(a_cx, a_y - r), ImVec2(a_cx + r, a_y), ImVec2(a_cx, a_y + r), ImVec2(a_cx - r, a_y), IM_COL32(235, 229, 214, 204), (std::max)(1.0f, g_ui));
		}

		// ---- Quick or by hand (a card in the result's style)
		void AskCard(float W, float H)
		{
			auto* bg = ImGui::GetBackgroundDrawList();
			Shade(bg, W, H, 1.0f);
			const float  h = S(260), y0 = H * 0.5f - h * 0.5f;
			const ImVec2 a(0, y0), b(W, y0 + h);
			BeginArea("##ask", a, ImVec2(W, h));
			auto* dl = ImGui::GetWindowDrawList();
			Band(dl, a, b);
			float y = y0 + S(34);
			RichC(dl, F.g18, W * 0.5f, y, kDimC, kDimC, Tr("Improved at the grindstone"), false);
			y += S(28);
			{
				const std::string t = Upper(g_job.name), tier = " (" + TierName(TierOf(g_job.h1)) + ")";
				const float       w = Measure(F.g46, t, 0.09f) + TW(F.g46, tier);
				Text(dl, F.g46, ImVec2(W * 0.5f - w * 0.5f, y), kInkC, t, 0.09f);
				dl->AddText(F.g46, F.g46->FontSize, ImVec2(W * 0.5f - w * 0.5f + Measure(F.g46, t, 0.09f), y), kEmber, tier.c_str());
			}
			y += F.g46->FontSize * 1.05f + S(14);
			Ornament(dl, W * 0.5f, y, (std::min)(S(520), W * 0.8f));
			y += S(20);
			RichC(dl, F.g15, W * 0.5f, y, IM_COL32(235, 229, 214, 217), kInkC,
				IsBow() ? Tr("<b>Restring it by hand:</b> <b>90% Overall</b> or more earns a tier above what your Smithing allows; under 90%, it stays. Overstressing the limb costs a tier.")
				: Tr(g_bt ? "<b>Dress it by hand:</b> <b>90% Overall</b> or more earns a tier above what your Smithing allows; under 90%, it stays. Blueing the steel costs a tier."
				          : "<b>Sharpen it by hand:</b> <b>90% Overall</b> or more earns a tier above what your Smithing allows; under 90%, it stays. Blueing the steel costs a tier."), false);
			y += S(36);
			switch (Buttons("ask", { { IsBow() ? Tr("Restring by Hand") : Tr(g_bt ? "Dress by Hand" : "Sharpen by Hand"), true }, { Tr("Quick (the game's own)"), false } }, W * 0.5f, y)) {
			case 0: Post(Act::ByHand); break;
			case 1: Post(Act::Quick); break;
			default: break;
			}
			ImGui::End();
		}

		void ConfirmBox(float W, float H)
		{
			auto* bg = ImGui::GetBackgroundDrawList();
			Shade(bg, W, H, 0.8f);
			const float  h = S(170), y0 = H * 0.42f - h * 0.5f;
			BeginArea("##confirm", ImVec2(0, y0), ImVec2(W, h));
			auto* dl = ImGui::GetWindowDrawList();
			Band(dl, ImVec2(0, y0), ImVec2(W, y0 + h));
			RichC(dl, F.g21, W * 0.5f, y0 + S(36), kInkC, kEmber, Tr("Stop? <em>The game's own improvement</em> is kept."));
			switch (Buttons("confirm", { { Tr("Stop"), false }, { Tr("Keep going"), true } }, W * 0.5f, y0 + S(92))) {
			case 0: Post(Act::AbandonYes); break;
			case 1: Post(Act::AbandonNo); break;
			default: break;
			}
			ImGui::End();
		}

		// ---- #res: the result, as the preview's card (a blade's, a head's or a bow's)
		struct Card
		{
			int                                       tierI = -1;  // the tier it ends at (-1 none)
			bool                                      past = false;  // beyond Legendary
			int                                       allowed = 0;  // what Smithing allows
			std::string                               rule, verdict, again;
			std::vector<std::pair<const char*, double>> rows;
			bool                                      full = false;
			double                                    overall = 0.0;  // what it's graded on: 90% or more, a tier up
		};
		void DrawCard(const Card& c, float W, float H)
		{
			auto*        bg = ImGui::GetBackgroundDrawList();
			const double t = g_clock - g_phaseAt;
			const float  a = static_cast<float>(Clamp(t / 0.6, 0.0, 1.0)), rise = S(18) * (1.0f - a);
			Shade(bg, W, H, a);
			const int   allowed = c.allowed, tierI = c.tierI;
			const bool  past = c.past;
			static constexpr int kDmg[6] = { 1, 3, 5, 7, 8, 10 };
			// the card's height: its parts stacked
			const int   rows = static_cast<int>(c.rows.size());
			const float h = S(34) + S(24) + F.g46->FontSize * 1.05f + S(26) + S(28) + S(34) + S(26) + S(34) + S(22) * ((rows + 1) / 2) * 1.25f + S(30) + S(56) + S(30) + S(36);
			const float y0 = H * 0.5f - h * 0.5f + rise;
			BeginArea("##res", ImVec2(0, y0), ImVec2(W, h));
			auto* dl = ImGui::GetWindowDrawList();
			Band(dl, ImVec2(0, y0), ImVec2(W, y0 + h));
			float y = y0 + S(34);
			RichC(dl, F.g18, W * 0.5f, y, Alpha(kDimC, a), Alpha(kDimC, a), Tr(tierI >= 0 ? "Weapon improved" : "No improvement"), false);
			y += S(24);
			{
				const std::string tt = Upper(g_job.name), tier = tierI >= 0 ? " (" + Tr(he::kTiers[tierI]) + ")" : "";
				const float       w = Measure(F.g46, tt, 0.09f) + TW(F.g46, tier);
				const float       x = W * 0.5f - w * 0.5f;
				Text(dl, F.g46, ImVec2(x, y), Alpha(kInkC, a), tt, 0.09f);
				if (!tier.empty()) {
					const float tx = x + Measure(F.g46, tt, 0.09f);
					dl->AddText(F.g46, F.g46->FontSize, ImVec2(tx, y), Alpha(IM_COL32(255, 255, 255, 255), a), tier.c_str());
				}
			}
			y += F.g46->FontSize * 1.05f + S(14);
			Ornament(dl, W * 0.5f, y, (std::min)(S(520), W * 0.8f));
			y += S(12);
			{
				std::string line = tierI >= 0 ? TrF("+{} damage", past ? 13 : kDmg[tierI]) : Tr("no bonus");
				if (g_xpGive >= 0.5f) {
					line += "  \xC2\xB7  " + TrF("+{} Smithing XP", static_cast<int>(std::round(g_xpGive)));
				}
				if (g_lvlGive >= 0.5f) {
					line += "  \xC2\xB7  " + TrF("+{} level XP", static_cast<int>(std::round(g_lvlGive)));
				}
				RichC(dl, F.g18, W * 0.5f, y, Alpha(kDimC, a), Alpha(kDimC, a), line, false);
			}
			y += S(28);
			// the ladder
			{
				float tw = 0;
				std::vector<std::string> names;
				for (int i = 0; i < 6; ++i) {
					names.push_back(Tr(he::kTiers[i]) + (past && i == 5 ? "+" : ""));
					tw += TW(F.g14, names.back()) + S(16) + S(4);
				}
				float x = W * 0.5f - (tw - S(4)) * 0.5f;
				for (int i = 0; i < 6; ++i) {
					const float bw = TW(F.g14, names[i]) + S(16), bh = F.g14->FontSize + S(6);
					const bool  hit = i == tierI, cap = i == allowed && !hit;
					ImU32 ctc = hit ? Alpha(IM_COL32(255, 255, 255, 255), a) : Alpha(kDimC, a);
					if (!UiLook::Chip(dl, ImVec2(x, y), ImVec2(x + bw, y + bh), hit, S(1), a, ctc, kDimC)) {
						if (hit) {
							dl->AddRectFilled(ImVec2(x, y), ImVec2(x + bw, y + bh), IM_COL32(255, 179, 90, static_cast<int>(36 * a)));
						}
						dl->AddRect(ImVec2(x, y), ImVec2(x + bw, y + bh), hit ? Alpha(kEmber, a) : IM_COL32(255, 255, 255, static_cast<int>(31 * a)));
					}
					if (cap) {
						dl->AddRect(ImVec2(x - S(2), y - S(2)), ImVec2(x + bw + S(2), y + bh + S(2)), IM_COL32(232, 207, 122, static_cast<int>(115 * a)));
					}
					dl->AddText(F.g14, F.g14->FontSize, ImVec2(x + S(8), y + S(3)), ctc, names[i].c_str());
					x += bw + S(4);
				}
			}
			y += S(34);
			RichC(dl, F.g15, W * 0.5f, y, Alpha(UiLook::g.soft, a), Alpha(kInkC, a), c.rule, false);
			y += S(26);
			RichC(dl, F.g19, W * 0.5f, y, Alpha(kInkC, a), Alpha(kInkC, a), c.verdict, false);
			y += S(34);
			// the stats: two columns of bars
			{
				const float gw = (std::min)(S(760), W * 0.8f), cw = (gw - S(34)) * 0.5f, gx = W * 0.5f - gw * 0.5f;
				for (std::size_t i = 0; i < c.rows.size(); ++i) {
					const float x = gx + (i % 2) * (cw + S(34)), ry = y + (i / 2) * S(27);
					const float vv = static_cast<float>(Clamp(c.rows[i].second, 0, 1));
					dl->AddText(F.g15, F.g15->FontSize, ImVec2(x, ry), Alpha(kDimC, a), Tr(c.rows[i].first).c_str());
					const ImU32 fc = vv > 0.8f ? kInkC : vv > 0.5f ? kEmber : kBad;
					BarP(dl, x + S(128), ry + S(5), cw - S(128) - S(70), S(10), vv * a, Alpha(fc, a));
					const std::string pv = fmt::format("{}%", static_cast<int>(std::round(vv * 100)));
					dl->AddText(F.g15, F.g15->FontSize, ImVec2(x + cw - TW(F.g15, pv), ry), Alpha(kInkC, a), pv.c_str());
				}
				y += S(27) * ((c.rows.size() + 1) / 2) + S(10);
			}
			// Overall: what it's graded on
			{
				const int         pc = static_cast<int>(std::round(Clamp(c.overall, 0, 1) * 100));
				const bool        up = pc >= 90;
				const std::string lab = Tr("Overall"), pv = fmt::format("{}%", pc), need = up ? Tr("a tier up") : Tr("90% for a tier up");
				const float       gap = S(14), w = TW(F.g21, lab) + gap + TW(F.g21, pv) + gap + TW(F.g15, need);
				float             x = W * 0.5f - w * 0.5f;
				dl->AddText(F.g21, F.g21->FontSize, ImVec2(x, y), Alpha(kDimC, a), lab.c_str());
				x += TW(F.g21, lab) + gap;
				dl->AddText(F.g21, F.g21->FontSize, ImVec2(x, y), Alpha(up ? kEmber : kInkC, a), pv.c_str());
				x += TW(F.g21, pv) + gap;
				dl->AddText(F.g15, F.g15->FontSize, ImVec2(x, y + (F.g21->FontSize - F.g15->FontSize) * 0.6f), Alpha(kDimC, a), need.c_str());
				y += S(36);
			}
			// the choices
			std::vector<std::pair<std::string, bool>> bs;
			if (!c.full) {
				bs.push_back({ c.again, true });
			}
			bs.push_back({ Tr("Finished"), c.full });
			const int hit = Buttons("res", bs, W * 0.5f, y);
			if (hit >= 0) {
				Post(!c.full && hit == 0 ? Act::Again : Act::Done);
			}
			ImGui::End();
		}

		void DrawResult(float W, float H)
		{
			const auto& r = g_result;
			Card        c;
			c.tierI = r.tier < 0 ? -1 : (std::min)(r.tier, 5);
			c.past = r.past;
			c.allowed = std::clamp(TierOf(g_job.h1), 0, 5);
			const std::string al = Tr(he::kTiers[c.allowed]);
			const int pc = static_cast<int>(std::round(r.overall * 100));
			if (r.full && !r.blued) {
				c.rule = TrF(g_bt ? "<b>Dressed by hand.</b> One tier above what your Smithing allows ({}){}." : "<b>Hand-honed.</b> One tier above what your Smithing allows ({}){}.", al, r.past ? Tr(", beyond Legendary") : "");
			} else if (r.blued) {
				c.rule = TrF("<b>Temper lost.</b> One tier below what your Smithing allows ({}).", al);
			} else {
				c.rule = TrF("Overall <b>{}%</b>: under 90%, it stays at what your Smithing allows (<b>{}</b>).", pc, al);
			}
			if (g_bt) {
				c.verdict = r.blued ? Tr("Too much heat: a face blued and lost its temper. It will dent again at the first hard blow.")
				          : r.sharpness >= 0.99 && r.flat >= 0.95 && r.over <= 0.3 ? Tr("Every face clean, flat and square. It will strike true.")
				          : r.flat < 0.85 ? Tr("Dressed, but rocked on the stone: the faces have rounded over and will glance off.")
				          : r.over > 0.3 ? Tr("Dressed, but ground on long after: the faces are worn back further than they needed.")
				          : r.sharpness < 0.6 ? Tr("Old dents remain. Keep each face on the stone until it comes up bright.") : Tr("Nearly there. A few dents remain.");
				c.rows = { { N_("Dressed"), r.sharpness }, { N_("Kept flat"), r.flat }, { N_("Temper kept"), 1.0 - r.lost }, { N_("Steel saved"), 1.0 - r.over } };
			} else {
				c.verdict = r.lost > 0.25 ? Tr("Too much heat. Long stretches blued and lost their temper, and that edge won't hold.")
				          : r.tier < 0 ? (r.keen < 0.25 ? Tr("No better than when you picked it up. The edge still glints all along its length.") : Tr("Not there yet. Keep working the whole length."))
				          : r.lost > 0.08 ? Tr("Keen in places, but the blued stretches won't hold. Mind the heat next time.")
				          : r.keen < 0.55 ? Tr("Only part of the way there. Keep working the whole length.")
				          : r.even < 0.7 ? Tr("Uneven. Some stretches bite and others slide. Draw the whole length evenly.")
				          : r.over > 0.3 ? Tr("Keen, but ground hard: more steel off than the edge needed. It won't take many more of these.")
				          : r.keen > 0.95 && r.keen < 0.99 ? Tr("Sharp, but the bevel isn't true in places: ground off the right angle, it won't hold its edge.")
				          : r.keen >= 0.99 ? Tr("The edge drinks the light. Not a glint from heel to tip.") : Tr("A good working edge. A few faint glints remain.");
				c.rows = { { N_("Keenness"), r.keen }, { N_("Evenness"), r.even }, { N_("Temper kept"), 1.0 - r.lost }, { N_("Steel saved"), 1.0 - r.over } };
			}
			c.again = Tr(g_bt ? "Keep working this head" : "Keep working this blade");
			c.full = r.full;
			c.overall = r.overall;
			DrawCard(c, W, H);
		}

		// ---- #top: the preview's Sound slider, in the corner (kept in the INI when you let go of it)
		bool g_soundDrag = false, g_soundHover = false;
		void SoundBar(float W, float /*H*/)
		{
			auto&       v = Config::Edit();
			ImFont*     f = F.g16;
			const std::string lab = Tr("Sound");
			const float sw = S(120), padX = S(14), gap = S(10), h = S(40);
			const float w = padX + TW(f, lab) + gap + sw + gap + TW(f, "100%") + padX;
			const float x0 = W - S(18) - w, y0 = S(16);
			BeginArea("##sound", ImVec2(x0, y0), ImVec2(w, h));
			auto* dl = ImGui::GetWindowDrawList();
			if (!UiLook::Box(dl, ImVec2(x0, y0), ImVec2(x0 + w, y0 + h), S(1))) {
				dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x0 + w, y0 + h), IM_COL32(10, 9, 8, 168), S(2));
				dl->AddRect(ImVec2(x0, y0), ImVec2(x0 + w, y0 + h), IM_COL32(235, 229, 214, 71), S(2));
			}
			dl->AddText(f, f->FontSize, ImVec2(x0 + padX, y0 + (h - f->FontSize) * 0.5f), kInkC, lab.c_str());
			const float bx0 = x0 + padX + TW(f, lab) + gap, bx1 = bx0 + sw, cy = y0 + h * 0.5f;
			ImGui::SetCursorScreenPos(ImVec2(bx0 - S(8), y0));
			ImGui::InvisibleButton("vol", ImVec2(sw + S(16), h));
			g_soundHover = ImGui::IsWindowHovered();
			const bool act = ImGui::IsItemActive();
			if (act) {
				v.master = std::clamp((ImGui::GetIO().MousePos.x - bx0) / sw, 0.0f, 1.0f);
				v.master = std::round(v.master * 100.0f) / 100.0f;
			}
			if (g_soundDrag && !act) {
				Config::Save();  // (let go: kept)
			}
			g_soundDrag = act;
			const float k = std::clamp(v.master, 0.0f, 1.0f);
			dl->AddRectFilled(ImVec2(bx0, cy - S(2)), ImVec2(bx1, cy + S(2)), IM_COL32(255, 255, 255, 40), S(2));
			dl->AddRectFilled(ImVec2(bx0, cy - S(2)), ImVec2(bx0 + sw * k, cy + S(2)), kEmber, S(2));
			dl->AddCircleFilled(ImVec2(bx0 + sw * k, cy), S(act ? 8 : 7), act || ImGui::IsItemHovered() ? IM_COL32(255, 255, 255, 255) : kEmber);
			const std::string pv = fmt::format("{}%", static_cast<int>(std::round(k * 100)));
			dl->AddText(f, f->FontSize, ImVec2(bx1 + gap, y0 + (h - f->FontSize) * 0.5f), kDimC, pv.c_str());
			ImGui::End();
		}

		void ToastLine(float W, float H)
		{
			const double age = g_clock - g_toastAt;
			if (g_toast.empty() || age > 3.5) {
				return;
			}
			const float a = static_cast<float>(Clamp((3.5 - age) / 0.5, 0.0, 1.0));
			RichC(ImGui::GetBackgroundDrawList(), F.g21, W * 0.5f, H * 0.2f, Alpha(kInkC, a), Alpha(kEmber, a), g_toast);
		}

		// what was found, drawn over the weapon (Debug: Overlay)
		void DebugMarks()
		{
			if (!Config::Get().debugOverlay || !g_work) {
				return;
			}
			auto* dl = ImGui::GetForegroundDrawList();
			if (g_bl) {
				for (int e = 0; e < g_bl->Count(); ++e) {
					float px = 0, py = 0;
					bool  have = false;
					for (int k = 0; k <= 32; ++k) {
						float sx = 0, sy = 0;
						if (Scene::Project(g_pos + g_rot * EdgePoint(e, k / 32.0), sx, sy)) {
							if (have) {
								dl->AddLine(ImVec2(px, py), ImVec2(sx, sy), e == g_bl->edge ? IM_COL32(255, 140, 40, 255) : IM_COL32(80, 200, 255, 255), 2.0f);
							}
							px = sx, py = sy, have = true;
						}
					}
				}
			}
			float cx = 0, cy = 0;
			if (Scene::Project(Cc(), cx, cy)) {
				dl->AddCircle(ImVec2(cx, cy), 6.0f, IM_COL32(255, 60, 60, 255));
			}
		}

#include "Bow.inl"
#include "Smithy.inl"
	}

	void OnDataLoaded()
	{
		Scene::Register();
		Scene::Preload({ kWheelModel });
		static MenuWatch s_watch;
		if (auto* ui = RE::UI::GetSingleton()) {
			ui->AddEventSink<RE::MenuOpenCloseEvent>(&s_watch);
			spdlog::info("[trace] Watching menus");
		} else {
			spdlog::warn("[trace] No interface to watch menus on: the grindstone won't be noticed");
		}
		static KeyTrace s_keys;
		if (auto* mgr = RE::BSInputDeviceManager::GetSingleton()) {
			mgr->AddEventSink<RE::InputEvent*>(&s_keys);
		}
		if (!he::DetectSelfTest()) {
			spdlog::warn("The edge finder's self-test failed: edges may be found wrongly");
		}
	}

	void OnGameLoaded()
	{
		std::lock_guard lk(g_mtx);
		if (Scene::IsOpen()) {
			CloseWork();
		}
		g_atWheel = false;
	}

	void Tick(float a_dt)
	{
		std::lock_guard lk(g_mtx);
		const double    dt = std::clamp(static_cast<double>(a_dt), 0.001, 0.05);
		const bool      paused = g_phase != Phase::Idle && (SteamOverlay::Open() || !Overlay::GameFocused());
		Audio::SetPaused(paused);
		if (paused) {
			Overlay::TakePresses();
			Overlay::TakeKeys();  // (typed into the Steam overlay, not here: a chat's Enter would answer a card once it closed)
			g_lmb = g_rmb = false;
			return;
		}
		g_clock += dt;
		ProcessActs();
		if (g_phase == Phase::Idle) {
			return;
		}
		// a fight: drop out, keeping the game's own
		if (auto* pc = RE::PlayerCharacter::GetSingleton(); pc && pc->IsInCombat() && g_phase != Phase::Result) {
			spdlog::info("In combat: left the grindstone, the game's own {} is kept", g_job.name);
			RE::SendHUDMessage::ShowHUDMessage(Tr("You're in a fight: the game's own improvement is kept.").c_str());
			CloseWork();
			return;
		}
		// nothing drawing it (another program owns the screen): close rather than hold the game with nothing to click
		static double s_undrawn = 0.0;
		s_undrawn = Overlay::SecondsSinceDrawn() > 1.0f ? s_undrawn + dt : 0.0;
		if (s_undrawn > 6.0) {
			s_undrawn = 0.0;
			spdlog::error("The grindstone couldn't draw for 6 s: closed, the game's own {} is kept", g_job.name);
			RE::SendHUDMessage::ShowHUDMessage(Tr("Hearthedging couldn't draw the grindstone here, so the game's own improvement was kept. See Hearthedging.log.").c_str());
			CloseWork();
			return;
		}
		if (g_phase == Phase::Loading) {
			g_loadT += dt;
			Overlay::TakePresses();
			Overlay::TakeKeys();
			Prepare();
			return;
		}
		HandleInput();
		if (IsBow()) {
			bow::Input();
			bow::Step(dt);
			bow::Look(dt);
			return;
		}
		Step(dt);
		if (g_phase == Phase::Reading) {
			const double k = g_clock - g_readAt;
			if (k >= 0.9 && k - dt < 0.9) {  // as the preview: the blade's shing, or the head's take and each face ringing in turn
				if (g_bt) {
					GameSound::Play(GameSound::kTake, 0.8f * kPV, 0.85f);
				} else {
					GameSound::Play(GameSound::kShing2, 0.9f * kPV);
				}
			}
			if (g_bt) {
				for (int i = 0; i < g_bt->Count(); ++i) {
					const double at = 0.9 + 0.45 + i * 0.26;
					if (k >= at && k - dt < at) {
						g_bt->faces[i].flash = 1.0;
						Audio::Play({ "ting_0", kPV, static_cast<float>(0.28 + 0.04 * i) });
					}
				}
			}
			if (k > 3.4) {
				g_phase = Phase::Result;
				g_phaseAt = g_clock;
				GameSound::Play(GameSound::kImprove, kPV);  // the smithing menu's chime
			}
		}
		Look(dt);
	}

	void Abort()
	{
		std::lock_guard lk(g_mtx);
		spdlog::error("The grindstone hit a problem and was closed; the game's own improvement is kept");
		CloseWork();
	}

	void SetupUi(float a_screenH) { Ui::Setup(a_screenH); }

	void DrawUi()
	{
		std::lock_guard lk(g_mtx);
		if (!Scene::IsOpen() || g_phase == Phase::Idle) {
			return;
		}
		Ui::LoadArt();
		ApplyLook();
		auto& io = ImGui::GetIO();
		io.MouseDrawCursor = false;
		const float W = io.DisplaySize.x, H = io.DisplaySize.y;
		switch (g_phase) {
		case Phase::Loading:
			TextC(ImGui::GetBackgroundDrawList(), F.sans, W * 0.5f, H * 0.5f, kGrey, IsBow() ? Tr("Reading the bow...") : Tr("Reading the blade..."), 0.04f, 0.8f);
			break;
		case Phase::Ask:
			AskCard(W, H);
			break;
		case Phase::Working:
		case Phase::Reading:
			if (IsBow()) {
				bow::Hud(W, H);
			} else {
				Gauge(W, H);
				Panel(W, H);
				HintLine(W, H);
			}
			if (g_confirm) {
				ConfirmBox(W, H);
			}
			break;
		case Phase::Result:
			if (IsBow()) {
				bow::Result(W, H);
			} else {
				DrawResult(W, H);
			}
			break;
		default:
			break;
		}
		if (g_phase != Phase::Loading) {
			SoundBar(W, H);
		}
		KeyBar(W, H);
		ToastLine(W, H);
		DebugMarks();
		if (!Overlay::GameCursorShown() && (g_phase != Phase::Working || IsBow() || g_soundHover || g_soundDrag)) {
			Ui::Cursor(UiLook::g.cursor);
		}
	}
}
