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
		const View kViews[2] = { { { 14.0, 32.67, 86.8 }, { -3.5, 108.3, 42.0 } }, { { 0.0, 48.05, 71.4 }, { 0.0, 102.7, 50.4 } } };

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
			std::string        name, model;
			he::Kind           kind = he::Kind::Other;
		};
		Job g_job;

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

		// input
		bool   g_lmb = false, g_rmb = false;
		bool   g_help = false, g_confirm = false;
		double g_mx = 0.5, g_my = 0.55;

		// the outcome
		he::Result g_result;
		float      g_newHealth = 1.0f;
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
			View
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

		void Snapshot()
		{
			g_snap.clear();
			EachWeaponList([](RE::TESBoundObject* a_o, RE::ExtraDataList* a_xl) { g_snap[{ a_o, a_xl }] = HealthOf(a_xl); });
		}

		void OpenWork();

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
			Snapshot();
			found.kind = KindOf(found.weap);
			found.name = found.weap->GetName() ? found.weap->GetName() : "";
			found.model = found.weap->GetModel() ? found.weap->GetModel() : "";
			spdlog::info("The grindstone improved {} ({}) from {:.2f} to {:.2f} ({})", found.name, he::KindName(found.kind), found.h0, found.h1, TierName(TierOf(found.h1)));
			if (found.kind == he::Kind::Other || found.kind == he::Kind::Bow || found.kind == he::Kind::Crossbow || found.model.empty()) {
				spdlog::info("  not something sharpened at the stone here: the game's own is kept");
				return;
			}
			g_job = found;
			OpenWork();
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
				if (AtGrindstone()) {
					std::lock_guard lk(g_mtx);
					Snapshot();
					g_atWheel = true;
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
				return;
			}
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
			}).detach();
		}

		class MenuWatch final : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_e, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
			{
				if (a_e && std::string_view(a_e->menuName.c_str()) == RE::CraftingMenu::MENU_NAME) {
					if (a_e->opening) {
						g_inCrafting = true;
						g_atWheel = false;
						StartWatcher();
					} else {
						g_inCrafting = false;
						g_atWheel = false;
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
				Scene::HideShapes(P.weapon, { "scb", "scabbard", "blood", "sheath" });
				Scene::Hide(P.weapon, true);
			}
			Scene::SetFire({ -70.0, 40.0, 80.0 }, 0.55f);
			Scene::SetShadowBox({ 0.0, 90.0, 0.0 }, 60.0f, 70.0f);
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
			for (int it = 0; it < 3; ++it) {
				double pen = 0.0;
				for (int k = 0; k <= 64; ++k) {
					const Vec3 q = R * EdgePoint(e, k / 64.0) + a_pos;
					if (std::abs(q.x - kC0.x) > kHW * 1.02) {
						continue;
					}
					pen = std::max(pen, kR - std::hypot(q.y - kC0.y, q.z - kC0.z));
				}
				if (pen <= 1e-4) {
					break;
				}
				a_pos += Uv * (pen + 0.015);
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
			a_pos = Cc() - p + kNV * U(a_lift);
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
			ShowCrafting(false);
			Scene::Open();
			BuildScene();
			g_clock = 0.0;
			g_phase = Phase::Loading;
			g_loadT = 0.0;
			g_applied = false;
			g_toast.clear();
			g_hint.clear();
			g_hintCD.clear();
			g_trans = false;
			g_inspect = 0.0;
			g_push = 0.0;
			const auto& v = kViews[g_view];
			Scene::SetEye(v.eye, v.look, 38.0f, true);
			Audio::Ready();
		}

		// Once the weapon's mesh is in: what to work on it (no edge or face found: the game's own is kept)
		void Prepare()
		{
			std::vector<double> pos;
			std::vector<int>    tri;
			if (!Scene::Geometry(P.weapon, pos, tri)) {
				if (g_loadT > 4.0) {
					spdlog::warn("{}: its mesh never came back from the graphics card - the game's own improvement is kept", g_job.name);
					RE::SendHUDMessage::ShowHUDMessage("Hearthedging couldn't read this weapon's mesh: the game's own improvement is kept.");
					CloseWork();
				}
				return;
			}
			he::Mesh m;
			m.p = std::move(pos);
			m.tri = std::move(tri);
			g_log.clear();
			const int skill = std::max(0, TierOf(g_job.h1));
			if (he::IsBlunt(g_job.kind)) {
				g_head = he::DetectBlunt(m, g_job.kind, g_frame, &g_log);
				g_headOrigin = Vec3{ g_head.origin[0], g_head.origin[1], g_head.origin[2] };
				if (g_head.faces.empty()) {
					spdlog::info("{}: no faces found to dress - the game's own is kept", g_job.name);
					RE::SendHUDMessage::ShowHUDMessage("Hearthedging found nothing on this head to dress: the game's own improvement is kept.");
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
					RE::SendHUDMessage::ShowHUDMessage("This edge can't be worked at the grindstone (it runs across the head): the game's own improvement is kept.");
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
				Audio::Play({ "ui_equip", 0.8f });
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
			GameSound::Play(GameSound::kTake, 0.45f, 1.1f);
			Hint("turn", g_bt ? Tr("The head turns to the next face.") : Tr("The blade turns over to its other edge."), true);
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
			Hint("read", Tr("Held up to the firelight."), true);
			// what it's worth: the game's own, a tier more for a full job (past Legendary, more again), a tier less if blued
			const auto& cfg = Config::Get();
			float       delta = 0.0f;
			if (g_result.full && !g_result.blued) {
				delta = TierOf(g_job.h1) >= 5 ? cfg.beyondLegendary : cfg.tierStep;
			} else if (g_result.blued) {
				delta = -cfg.tierStep;
			}
			g_newHealth = std::max(1.0f, g_job.h1 + delta);
		}

		void Apply()
		{
			if (g_applied) {
				return;
			}
			g_applied = true;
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
			if (sp.rate > 0.0) {
				const double n = sp.rate * a_dt + Rnd(0, 1);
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
				sp.kind = s.mud ? Render3D::Sprite::Kind::Smoke : Render3D::Sprite::Kind::Ember;
				sp.size = s.mud ? 0.25f : 0.09f;
				// streaked along its flight, as the eye sees it
				float ax = 0, ay = 0, bx = 0, by = 0;
				const Vec3 tail = s.p - s.v * 0.012;
				if (!s.mud && Scene::Project(s.p, ax, ay) && Scene::Project(tail, bx, by)) {
					const float dx = ax - bx, dy = ay - by, len = std::sqrt(dx * dx + dy * dy);
					sp.rot = std::atan2(dx, -dy);
					sp.stretch = std::clamp(1.0f + len / std::max(1.0f, Scene::PixelsPerUnit(s.p) * sp.size * 2.0f), 1.0f, 14.0f);
				}
				const float a = static_cast<float>(s.mud ? k * 0.7 : std::pow(k, 0.6));
				sp.color[0] = s.col[0] * (s.mud ? 1.0f : 3.0f), sp.color[1] = s.col[1] * (s.mud ? 1.0f : 3.0f), sp.color[2] = s.col[2] * (s.mud ? 1.0f : 3.0f), sp.color[3] = a;
				out.push_back(sp);
			}
			// the glow where it bites
			if (g_sparkRate > 1.0) {
				Render3D::Sprite gl;
				const Vec3 c = Cc();
				gl.pos[0] = static_cast<float>(c.x), gl.pos[1] = static_cast<float>(c.y), gl.pos[2] = static_cast<float>(c.z);
				gl.kind = Render3D::Sprite::Kind::Glow;
				gl.size = 2.2f;
				gl.color[0] = 1.0f, gl.color[1] = 0.65f, gl.color[2] = 0.3f, gl.color[3] = static_cast<float>(std::min(1.0, g_sparkRate / 900.0) * 0.6);
				out.push_back(gl);
			}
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
				lk.emissive[0] = lk.emissive[1] = lk.emissive[2] = 0.0f;
			} else if (g_bt) {
				const auto& f = g_bt->faces[g_bt->face];
				const double h = f.lost ? 0.9 : f.heat;
				lk.cookMode = 3;
				for (auto& v : lk.cook) {
					v = static_cast<float>(h * 0.8);
				}
				lk.cookAxis[0] = lk.cookAxis[1] = lk.cookAxis[2] = 0.0f;  // (all along: one band)
				// a face coming up bright flashes
				double fl = 0;
				for (const auto& g : g_bt->faces) {
					fl = std::max(fl, g.flash);
				}
				lk.emissive[0] = static_cast<float>(fl * 0.6), lk.emissive[1] = static_cast<float>(fl * 0.45), lk.emissive[2] = static_cast<float>(fl * 0.25);
			}
		}

		// ---------------------------------------------------------------- each frame
		void Sounds()
		{
			if (!g_work) {
				return;
			}
			const auto&  st = g_work->stone;
			const double sf = st.SpeedFactor();
			GameSound::Loop("pedal", GameSound::kPedal, static_cast<float>(st.omega > 0.5 ? std::min(1.0, st.omega / 7.3) * 0.7 : 0.0), static_cast<float>(0.7 + 0.4 * sf));
			GameSound::Loop("grind", GameSound::kGrind, static_cast<float>(g_work->contact ? g_work->press * std::min(1.0, sf) : 0.0), static_cast<float>(0.85 + 0.3 * sf));
			const auto& ev = g_work->ev;
			if (ev.thunk) {
				Audio::Take("thunk_", 0.25f);
			}
			if (ev.spotDone) {
				Audio::Take("ting_", 0.35f);
			}
			if (ev.edgeDone) {
				GameSound::Play(GameSound::kShing, 0.7f);
				g_shake = std::max(g_shake, 0.4);
			}
			if (ev.faceDone) {
				Audio::Take("ting_", 0.45f);
				GameSound::Play(GameSound::kTake, 0.5f, 0.9f);
				g_shake = std::max(g_shake, 0.3);
			}
			if (ev.blued) {
				GameSound::Play(GameSound::kFail, 0.6f);
				Hint("lost", g_bt ? Tr("Blued. That face has lost its temper: it will dent again at the first hard blow.")
				                  : Tr("Blued. That stretch has lost its temper: it will still take an edge, but won't hold it."), true);
			}
		}

		void Hints()
		{
			if (!g_work) {
				return;
			}
			const auto& st = g_work->stone;
			if (st.omega < 0.5 && g_clock - g_phaseAt > 0.6) {
				Hint("start", Tr("Hold Space to pump the treadle and spin the stone."));
			}
			if (st.omega > 9.3) {
				Hint("fast", Tr("The wheel is racing and the steel heats fast. Ease off the treadle."));
			}
			if (g_work->HeatHere() > 0.5) {
				Hint("warm", g_bt ? Tr("The face is turning straw-coloured. Lift it off, or pour water on the stone (W).")
				                  : Tr("The steel is turning straw-coloured. Keep the blade moving, or pour water on the stone (W)."));
			}
			if (g_work->contact && st.omega < 3.0 && g_work->press > 0.5) {
				Hint("slow", Tr("The stone has slowed. Keep pumping the treadle."));
			}
			if (g_work->contact) {
				if (g_bl) {
					const double tol = g_work->Legendary() ? 5.0 : 8.0;
					if (g_work->angleErr > tol) {
						Hint("steep", Tr("Too steep. Short red sparks mean you're rolling the edge over."));
					} else if (g_work->angleErr < -tol) {
						Hint("shallow", Tr("Too flat. You're scratching the face and missing the edge."));
					} else {
						Hint("good", Tr("That's the angle: a long golden tail of sparks."));
					}
				} else if (std::abs(g_work->angleErr) > (g_work->Legendary() ? 3.0 : 5.0)) {
					Hint("rock", Tr("Rocked on the stone: the face is rounding over. Keep it square."));
				}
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
					Hint("done", g_bt ? Tr("Every face dressed.") : Tr("Every edge is keen. Let's see it in the firelight."), true);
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
						Audio::Play({ "ui_equip", 0.8f });
						spdlog::info("Sharpening {} by hand", g_job.name);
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
						CloseWork();
						return;
					}
					if (g_phase == Phase::Working && g_work && g_work->Sharpness() > 0.0) {
						Finish();  // (finished early: it's judged as it stands)
					}
					break;
				case Act::Help:
					g_help = !g_help;
					break;
				case Act::Turn:
					if (g_phase == Phase::Working) {
						Turn();
					}
					break;
				case Act::View:
					g_view = 1 - g_view;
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
				switch (k) {
				case 0x21:  // F
					Post(Act::Turn);
					break;
				case 0x23:  // H
					Post(Act::Help);
					break;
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

		// ---------------------------------------------------------------- the interface
		struct PadNames
		{
			const char *a, *b, *x, *y, *lb, *rb, *lt, *rt, *back;
		};
		const PadNames& Pad()
		{
			static const PadNames kXbox{ "A", "B", "X", "Y", "LB", "RB", "LT", "RT", "View" };
			static const PadNames kPs{ "Cross", "Circle", "Square", "Triangle", "L1", "R1", "L2", "R2", "Share" };
			return Config::Get().padStyle == 1 ? kPs : kXbox;
		}
		std::string PadWords(std::string a_s)
		{
			if (!Overlay::UsingPad()) {
				return a_s;
			}
			const auto& p = Pad();
			auto        swap = [&](const std::string& from, const std::string& to) {
                for (std::size_t at = a_s.find(from); at != std::string::npos; at = a_s.find(from, at + to.size())) {
                    a_s.replace(at, from.size(), to);
                }
			};
			swap("Hold Space", TrF("Hold {}", p.a));
			swap("(W)", fmt::format("({})", p.rb));
			swap("Space", p.a);
			return a_s;
		}

		bool MenuBtnInk(const char* a_id, const std::string& a_label, float a_cx, float a_y)
		{
			auto*       dl = ImGui::GetWindowDrawList();
			const float w = Measure(F.bookSC, a_label, 0.04f) + S(40), h = F.bookSC->FontSize + S(8);
			bool        hov = false;
			const bool  r = Clicked(a_id, ImVec2(a_cx - w * 0.5f, a_y), ImVec2(a_cx + w * 0.5f, a_y + h), &hov, true);
			const ImU32 c = hov ? kRubric : kInk;
			if (hov) {
				Diamond(dl, ImVec2(a_cx - w * 0.5f + S(6), a_y + h * 0.5f), S(4), kRubric, 0);
				Diamond(dl, ImVec2(a_cx + w * 0.5f - S(6), a_y + h * 0.5f), S(4), kRubric, 0);
			}
			TextC(dl, F.bookSC, a_cx, a_y + S(3), c, a_label, 0.04f);
			return r;
		}

		void AskCard(float W, float H)
		{
			const float  w = S(540), h = S(300);
			const ImVec2 pos(W * 0.5f - w * 0.5f, H * 0.5f - h * 0.5f);
			BeginArea("##ask", pos, ImVec2(w, h));
			auto* dl = ImGui::GetWindowDrawList();
			Sheet(dl, pos, ImVec2(w, h), 1);
			float y = pos.y + S(28);
			TextC(dl, F.bookSC, pos.x + w * 0.5f, y, kInk, g_job.name);
			y += S(42);
			TextC(dl, F.bookIt, pos.x + w * 0.5f, y, kInkSoft, TrF("Improved at the grindstone: {}", TierName(TierOf(g_job.h1))));
			y += S(40);
			FadeRule(dl, pos.x + S(40), pos.x + w - S(40), y, 0.5f, kInkSoft);
			y += S(22);
			if (MenuBtnInk("hand", Tr(g_bt ? "Dress it by Hand" : "Sharpen by Hand"), pos.x + w * 0.5f, y)) {
				Post(Act::ByHand);
			}
			y += S(46);
			if (MenuBtnInk("quick", Tr("Quick (the game's own)"), pos.x + w * 0.5f, y)) {
				Post(Act::Quick);
			}
			y += S(46);
			TextC(dl, F.bookIt, pos.x + w * 0.5f, y, Alpha(kInkSoft, 0.8f), Tr("By hand: a flawless job earns a tier above. Blueing the steel costs one."));
			ImGui::End();
		}

		void Bar(ImDrawList* a_dl, float a_x, float a_y, float a_w, float a_h, float a_v, ImU32 a_col)
		{
			a_dl->AddRectFilled(ImVec2(a_x, a_y), ImVec2(a_x + a_w, a_y + a_h), IM_COL32(0, 0, 0, 120), S(2));
			a_dl->AddRectFilled(ImVec2(a_x, a_y), ImVec2(a_x + a_w * std::clamp(a_v, 0.0f, 1.0f), a_y + a_h), a_col, S(2));
			a_dl->AddRect(ImVec2(a_x, a_y), ImVec2(a_x + a_w, a_y + a_h), IM_COL32(255, 255, 255, 50), S(2));
		}

		// the bottom panel: how far along, the heat, each edge (face), the Legendary note
		void Panel(float W, float H)
		{
			if (!g_work) {
				return;
			}
			auto*       dl = ImGui::GetBackgroundDrawList();
			const bool  legend = g_work->skill >= 4;
			const float w = S(480), x = W * 0.5f - w * 0.5f;
			const int   lines = 2 + (legend ? 1 : 0);
			const float h = S(18) + S(30) * 2 + S(24) * lines;
			const float y0 = H - S(24) - h;
			Shadow(dl, ImVec2(x - S(16), y0 - S(8)), ImVec2(x + w + S(16), y0 + h + S(8)), S(12), 0.6f);
			float       y = y0 + S(8);
			const float k = static_cast<float>(g_work->Sharpness());
			Text(dl, F.sans, ImVec2(x, y), kGrey, Upper(Tr(g_bt ? "Dressed" : "Sharpness")), 0.12f);
			Bar(dl, x + S(120), y + S(4), w - S(180), S(12), k, IM_COL32(236, 230, 214, 230));
			Text(dl, F.sans, ImVec2(x + w - S(50), y), kWhite, fmt::format("{}%", static_cast<int>(std::round(k * 100))), 0.0f);
			y += S(30);
			const double hm = g_work->HeatHere();
			const char*  hl = hm < 0.32 ? N_("cool") : hm < 0.5 ? N_("warm") : hm < 0.6 ? N_("straw") : hm < 0.72 ? N_("bronze") : hm < 0.84 ? N_("purple") : N_("blue");
			Text(dl, F.sans, ImVec2(x, y), kGrey, Upper(Tr("Heat")), 0.12f);
			const ImU32 hc = hm < 0.5 ? IM_COL32(200, 160, 110, 220) : hm < 0.72 ? IM_COL32(220, 140, 60, 230) : IM_COL32(120, 140, 230, 230);
			Bar(dl, x + S(120), y + S(4), w - S(180), S(12), static_cast<float>(hm / 0.86), hc);
			Text(dl, F.sans, ImVec2(x + w - S(50), y), kWhite, Tr(hl), 0.0f);
			y += S(30);
			std::string line;
			if (g_bl) {
				for (int e = 0; e < g_bl->Count(); ++e) {
					const double bl = g_bl->BluedShare(e);
					if (!line.empty()) {
						line += "   ·   ";
					}
					line += fmt::format("{}{} {}: {}%", e == g_bl->edge && g_bl->Count() > 1 ? "> " : "", Tr("Edge"), g_bl->Count() > 1 ? std::to_string(e + 1) : "",
						static_cast<int>(std::round(g_bl->MeanKeen(e) * 100)));
					if (bl > 0) {
						line += TrF(" ({}% blued)", std::max(1, static_cast<int>(std::round(bl * 100))));
					}
				}
				if (g_bl->Count() > 1) {
					line += "   ·   " + PadWords(TrF("{} to turn the blade", Overlay::UsingPad() ? Pad().y : "F"));
				}
			} else {
				for (int i = 0; i < g_bt->Count(); ++i) {
					const auto& f = g_bt->faces[i];
					if (!line.empty()) {
						line += "   ·   ";
					}
					const std::string nm = g_head.mace ? TrF("Flange {}", i + 1) : g_head.faces[i].type == "face" ? (i == 0 ? Tr("Face") : Tr("Back face")) : Tr("Spike");
					line += fmt::format("{}{}: {}{}", i == g_bt->face ? "> " : "", nm, f.done ? Tr("done") : fmt::format("{}%", static_cast<int>(std::round(g_bt->Progress(i) * 100))),
						f.round > 0.2 ? Tr(" (rounded)") : "");
				}
				if (g_bt->Count() > 1) {
					line += "   ·   " + TrF("{} for the next", Overlay::UsingPad() ? Pad().y : "F");
				}
			}
			TextC(dl, F.tiny, W * 0.5f, y, kGrey, line);
			y += S(24);
			TextC(dl, F.tiny, W * 0.5f, y, IM_COL32(200, 190, 170, 200), Tr(g_bt ? "Head check: " : "Edge check: ") + g_log.substr(0, g_log.find('\n')));
			if (legend) {
				y += S(24);
				const char* l = g_work->Legendary() ? (g_bt ? N_("Legendary work: no guide, rock it even 3° and it rounds, and only a flawless head goes beyond.")
				                                           : N_("Legendary work: no angle guide, a narrower true angle, and the steel must never blue."))
				                                    : (g_bt ? N_("Epic work: no guide. Keep it square by feel.") : N_("Epic work: no angle guide. Read the sparks."));
				TextC(dl, F.tiny, W * 0.5f, y, IM_COL32(232, 207, 122, 255), Tr(l));
			}
		}

		// the angle (blades) or the square (heads), up top: hidden for Epic and Legendary work
		void Gauge(float W, float /*H*/)
		{
			if (!g_work || g_work->skill >= 4 || g_inspect > 0.5) {
				return;
			}
			auto*        dl = ImGui::GetBackgroundDrawList();
			const double er = g_work->angleErr;
			const double tol = g_bt ? 5.0 : 8.0, good = g_bt ? 2.0 : 4.0;
			const char*  t = g_bt ? (std::abs(er) <= good ? N_("Square to the stone") : std::abs(er) <= tol ? N_("A little rocked") : N_("Rocked: rounding it over"))
			                      : (er > tol ? N_("Too steep") : er < -tol ? N_("Too shallow") : er > good ? N_("A little steep") : er < -good ? N_("A little shallow") : N_("Good angle"));
			const ImU32 col = std::abs(er) <= good ? IM_COL32(176, 214, 150, 255) : std::abs(er) <= tol ? IM_COL32(232, 207, 122, 255) : IM_COL32(224, 128, 100, 255);
			const float y = S(40), w = S(300);
			Shadow(dl, ImVec2(W * 0.5f - w * 0.5f - S(30), y - S(10)), ImVec2(W * 0.5f + w * 0.5f + S(30), y + S(84)), S(12), 0.55f);
			TextC(dl, F.titleMid, W * 0.5f, y, col, Tr(t), 0.02f, 0.8f);
			const float by = y + F.titleMid->FontSize + S(10), bx = W * 0.5f - w * 0.5f;
			dl->AddRectFilled(ImVec2(bx, by), ImVec2(bx + w, by + S(8)), IM_COL32(0, 0, 0, 130), S(2));
			const float span = 25.0f;  // degrees either side
			const float gz0 = static_cast<float>(0.5 - good / span / 2), gz1 = static_cast<float>(0.5 + good / span / 2);
			dl->AddRectFilled(ImVec2(bx + w * gz0, by), ImVec2(bx + w * gz1, by + S(8)), IM_COL32(120, 170, 100, 200));
			const float nx = bx + w * static_cast<float>(Clamp(0.5 + er / span / 2, 0.0, 1.0));
			dl->AddRectFilled(ImVec2(nx - S(1.5f), by - S(4)), ImVec2(nx + S(1.5f), by + S(12)), kWhite);
			Text(dl, F.tiny, ImVec2(bx - S(70), by - S(4)), kDim, Tr(g_bt ? "tilted back" : "shallow"));
			Text(dl, F.tiny, ImVec2(bx + w + S(10), by - S(4)), kDim, Tr(g_bt ? "tilted fwd" : "steep"));
			TextC(dl, F.tiny, W * 0.5f, by + S(16), kGrey, PadWords(Tr(g_work->contact ? "" : g_bt ? "press the face to the stone" : "press the blade to the stone")));
		}

		void HintLine(float W, float H)
		{
			if (!Config::Get().hints || g_hint.empty() || g_clock - g_hintAt > 4.2) {
				return;
			}
			auto*       dl = ImGui::GetBackgroundDrawList();
			const auto  h = PadWords(g_hint);
			const float tw = Measure(F.sans, h, 0.02f);
			// just above the bottom panel, however tall it's grown
			const float y = H - S(24) - (S(18) + S(30) * 2 + S(24) * (g_work && g_work->skill >= 4 ? 3 : 2)) - S(44);
			Shadow(dl, ImVec2(W * 0.5f - tw * 0.5f - S(30), y - S(8)), ImVec2(W * 0.5f + tw * 0.5f + S(30), y + F.sans->FontSize + S(8)), S(12), 0.55f);
			TextC(dl, F.sans, W * 0.5f, y, kWhite, h, 0.02f, 0.8f);
		}

		void KeyBar(float W, float H)
		{
			const bool pad = Overlay::UsingPad();
			struct Key
			{
				std::string key;
				const char* label;
				Act         act;
				bool        click;
			};
			std::vector<Key> keys;
			if (g_phase == Phase::Working) {
				keys.push_back({ pad ? Pad().a : "Space", N_("Pump the treadle (hold)"), Act::Help, false });
				keys.push_back({ pad ? Pad().rt : "LMB", g_bt ? N_("Press the face to the stone") : N_("Press the blade to the stone"), Act::Help, false });
				if (g_bl) {
					keys.push_back({ pad ? Pad().lt : "RMB", N_("Feather-light"), Act::Help, false });
				}
				keys.push_back({ pad ? Pad().rb : "W", N_("Water on the stone (hold)"), Act::Help, false });
				if (g_work && g_work->Count() > 1) {
					keys.push_back({ pad ? Pad().y : "F", g_bt ? N_("Next face") : N_("Turn the blade"), Act::Turn, true });
				}
				keys.push_back({ pad ? "Up" : "C", N_("View"), Act::View, true });
				keys.push_back({ pad ? Pad().x : "H", N_("How to"), Act::Help, true });
				keys.push_back({ "Enter", N_("Done"), Act::Done, true });
				keys.push_back({ pad ? Pad().b : "Tab", N_("Stop"), Act::Abandon, true });
			} else if (g_phase == Phase::Ask) {
				keys.push_back({ "Enter", g_bt ? N_("Dress by hand") : N_("Sharpen by hand"), Act::ByHand, true });
				keys.push_back({ pad ? Pad().b : "Tab", N_("Quick"), Act::Quick, true });
			} else if (g_phase == Phase::Result) {
				keys.push_back({ "Enter", N_("Done"), Act::Done, true });
			}
			if (keys.empty()) {
				return;
			}
			const float rowH = S(30), bottom = H - S(24), right = W - S(30);
			float       maxw = 0;
			for (const auto& k : keys) {
				maxw = std::max(maxw, Measure(F.sans, Upper(Tr(k.label)), 0.1f));
			}
			const float  boxW = maxw + S(80), top = bottom - rowH * keys.size();
			const ImVec2 area(right - boxW - S(20), top - S(10));
			BeginArea("##keys", area, ImVec2(W - area.x, H - area.y));
			auto* dl = ImGui::GetWindowDrawList();
			dl->AddRectFilledMultiColor(area, ImVec2(W, H), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 150), IM_COL32(0, 0, 0, 150), IM_COL32(0, 0, 0, 0));
			float y = top;
			for (std::size_t i = 0; i < keys.size(); ++i) {
				const auto& k = keys[i];
				bool        hov = false;
				ImGui::PushID(static_cast<int>(i));
				if (k.click && Clicked("key", ImVec2(right - boxW, y), ImVec2(right, y + rowH - S(4)), &hov)) {
					Post(k.act);
				}
				ImGui::PopID();
				const ImU32  col = hov ? kWhite : kGrey;
				const float  kw = std::max(S(26), Measure(F.sansSemi, k.key, 0.04f) + S(10));
				const float  lw = Measure(F.sans, Upper(Tr(k.label)), 0.1f);
				const ImVec2 ka(right - kw, y), kb(right, y + S(24));
				dl->AddRectFilled(ka, kb, IM_COL32(0, 0, 0, 90), S(4));
				dl->AddRect(ka, kb, col, S(4), 0, 1.5f * g_ui);
				TextC(dl, F.sansSemi, ka.x + kw * 0.5f, ka.y + (S(24) - F.sansSemi->FontSize) * 0.5f, col, k.key, 0.04f);
				Text(dl, F.sans, ImVec2(ka.x - S(10) - lw, ka.y + (S(24) - F.sans->FontSize) * 0.5f), col, Upper(Tr(k.label)), 0.1f, 0.7f);
				y += rowH;
			}
			ImGui::End();
		}

		void ConfirmBox(float W, float H)
		{
			const float  w = S(460), h = S(170);
			const ImVec2 a(W * 0.5f - w * 0.5f, H * 0.42f - h * 0.5f);
			BeginArea("##confirm", a, ImVec2(w, h));
			auto* dl = ImGui::GetWindowDrawList();
			MsgBox(dl, a, ImVec2(a.x + w, a.y + h));
			TextC(dl, F.sans, W * 0.5f, a.y + S(30), kWhite, Tr("Stop? The game's own improvement is kept."), 0.02f);
			switch (MenuButtons("confirm", { { Tr("Stop"), false }, { Tr("Keep going"), false } }, W * 0.5f, a.y + S(100))) {
			case 0: Post(Act::AbandonYes); break;
			case 1: Post(Act::AbandonNo); break;
			default: break;
			}
			ImGui::End();
		}

		void HelpBox(float W)
		{
			const float  w = S(620);
			const ImVec2 pos(W * 0.5f - w * 0.5f, S(120));
			std::vector<std::string> lines;
			if (g_bt) {
				lines = { Tr("Pump the treadle (hold Space) to keep the stone in the green: it sings."), Tr("Hold the left button to press the face in hand to the stone."),
					Tr("Move the mouse up and down to rock it; keep it square (level), or the face rounds over."), Tr("Left and right slides it across the stone."),
					Tr("Each face comes up bright when its dents are gone; F turns to the next. Too long on one face heats it: lift off, or pour water (hold W).") };
			} else {
				lines = { Tr("Pump the treadle (hold Space) to keep the stone in the green: it sings."), Tr("Hold the left button to press the edge to the stone (the right button: feather-light)."),
					Tr("Left and right draws the blade along the stone, heel to tip. Up and down sets the angle: a long golden tail of sparks is right, short red ones too steep."),
					Tr("Work the whole edge until every stretch is keen; F turns the blade over to its other edge."), Tr("Lingering heats the steel: straw, bronze, purple, then blue, and blued steel won't hold an edge. Keep moving, or pour water (hold W)."),
					Tr("Hold Q to look along the edge.") };
			}
			float h = S(70);
			for (const auto& l : lines) {
				h += F.hand->CalcTextSizeA(F.hand->FontSize, FLT_MAX, w - S(60), PadWords(l).c_str()).y + S(10);
			}
			BeginArea("##help", pos, ImVec2(w, h));
			auto* dl = ImGui::GetWindowDrawList();
			Sheet(dl, pos, ImVec2(w, h), 1);
			float y = pos.y + S(22);
			TextC(dl, F.bookSC, pos.x + w * 0.5f, y, kInk, Tr(g_bt ? "Dressing a head" : "Sharpening"));
			y += S(42);
			for (const auto& l : lines) {
				y += Para(dl, F.hand, pos.x + S(30), y, w - S(60), kInkSoft, PadWords(l)) + S(10);
			}
			ImGui::End();
		}

		void DrawResult(float W, float H)
		{
			auto* bg = ImGui::GetBackgroundDrawList();
			Vignette(bg, W, H);
			const double t = g_clock - g_phaseAt;
			const float  a = static_cast<float>(Clamp(t / 0.6, 0.0, 1.0));
			const int    tier = TierOf(g_newHealth);
			const bool   up = g_newHealth > g_job.h1 + 0.0005f, down = g_newHealth < g_job.h1 - 0.0005f;
			const ImU32  col = up ? kGold : down ? IM_COL32(230, 170, 150, 255) : kWhite;
			const auto   title = Upper(g_result.past && up ? Tr("Beyond Legendary") : TierName(tier));
			const float  ty = S(70);
			if (up) {
				Glow(bg, F.title, ImVec2(W * 0.5f - Measure(F.title, title, 0.12f) * 0.5f, ty), Alpha(kGold, 0.08f * a), title, 0.12f, S(8));
			}
			TextC(bg, F.title, W * 0.5f, ty, Alpha(col, a), title, 0.12f, 0.9f * a);
			DiamondRule(bg, W * 0.5f, ty + F.title->FontSize + S(12), S(520));
			TextC(bg, F.menu, W * 0.5f, ty + F.title->FontSize + S(26), Alpha(kGrey, a), Upper(g_job.name), 0.2f, 0.8f);
			std::string rule;
			const std::string allowed = TierName(TierOf(g_job.h1));
			if (up) {
				rule = g_result.past ? TrF("Hand-honed: beyond Legendary, past what the game's grindstone gives ({}).", allowed)
				                     : TrF("Hand-honed: one tier above what your Smithing allows ({}).", allowed);
			} else if (down) {
				rule = TrF("Temper lost: one tier below what your Smithing allows ({}).", allowed);
			} else if (!g_result.legMiss.empty()) {
				rule = TrF("Not quite Legendary: every edge is keen, but {}. Legendary work has to be flawless to go beyond.", Tr(g_result.legMiss));
			} else {
				rule = TrF("Your Smithing allows {}. Bring every edge (every face) to 100% without blueing it to go one tier higher.", allowed);
			}
			TextC(bg, F.sans, W * 0.5f, ty + F.title->FontSize + S(64), Alpha(kWhite, a), rule, 0.03f, 0.8f);
			// the card
			struct Row
			{
				const char* label;
				double      v;
			};
			std::vector<Row> rows;
			if (g_bt) {
				rows = { { N_("Dressed"), g_result.sharpness }, { N_("Kept flat"), g_result.flat }, { N_("Temper kept"), 1.0 - g_result.lost } };
			} else {
				rows = { { N_("Keen"), g_result.sharpness }, { N_("Temper kept"), 1.0 - g_result.lost } };
			}
			const float  w = S(440), rowH = S(34), h = S(80) + rowH * rows.size();
			const ImVec2 pos(W - w - S(40), H * 0.5f - h * 0.5f);
			BeginArea("##verdict", pos, ImVec2(w, h));
			auto* dl = ImGui::GetWindowDrawList();
			Sheet(dl, pos, ImVec2(w, h), 1);
			float y = pos.y + S(24);
			TextC(dl, F.bookSC, pos.x + w * 0.5f, y, kInk, Tr("How it went"));
			y += S(46);
			for (const auto& r : rows) {
				const ImU32 c = r.v >= 0.95 ? kGreenInk : r.v >= 0.6 ? kInk : kRubric;
				Text(dl, F.bookSCsm, ImVec2(pos.x + S(30), y + S(4)), kRubric, Tr(r.label), 0.04f);
				const std::string v = fmt::format("{}%", static_cast<int>(std::round(Clamp(r.v, 0, 1) * 100)));
				Text(dl, F.hand, ImVec2(pos.x + w - S(30) - Measure(F.hand, v, 0), y), c, v);
				y += rowH;
			}
			ImGui::End();
			BeginArea("##done", ImVec2(W * 0.5f - S(160), H - S(90)), ImVec2(S(320), S(60)));
			if (MenuButton("done", Tr("Done"), W * 0.5f, H - S(80))) {
				Post(Act::Done);
			}
			ImGui::End();
		}

		void ToastLine(float W, float H)
		{
			const double age = g_clock - g_toastAt;
			if (g_toast.empty() || age > 3.5) {
				return;
			}
			const float a = static_cast<float>(Clamp((3.5 - age) / 0.5, 0.0, 1.0));
			TextC(ImGui::GetBackgroundDrawList(), F.toast, W * 0.5f, H * 0.2f, Alpha(kWhite, a), PadWords(g_toast), 0.04f, 0.9f * a);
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
	}

	void OnDataLoaded()
	{
		Scene::Register();
		Scene::Preload({ kWheelModel });
		static MenuWatch s_watch;
		if (auto* ui = RE::UI::GetSingleton()) {
			ui->AddEventSink<RE::MenuOpenCloseEvent>(&s_watch);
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
			RE::SendHUDMessage::ShowHUDMessage("You're in a fight: the game's own improvement is kept.");
			CloseWork();
			return;
		}
		// nothing drawing it (another program owns the screen): close rather than hold the game with nothing to click
		static double s_undrawn = 0.0;
		s_undrawn = Overlay::SecondsSinceDrawn() > 1.0f ? s_undrawn + dt : 0.0;
		if (s_undrawn > 6.0) {
			s_undrawn = 0.0;
			spdlog::error("The grindstone couldn't draw for 6 s: closed, the game's own {} is kept", g_job.name);
			RE::SendHUDMessage::ShowHUDMessage("Hearthedging couldn't draw the grindstone here, so the game's own improvement was kept. See Hearthedging.log.");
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
		Step(dt);
		if (g_phase == Phase::Reading && g_clock - g_readAt > 3.4) {
			Apply();
			g_phase = Phase::Result;
			g_phaseAt = g_clock;
			const bool up = g_newHealth > g_job.h1 + 0.0005f;
			GameSound::Play(up ? GameSound::kShing2 : GameSound::kTake, 0.8f);
			if (up) {
				Audio::Take("ting_", 0.5f);
			}
		}
		if (g_phase == Phase::Reading && g_bt) {
			// each face flashes and rings in turn
			const double k = g_clock - g_readAt - 0.45;
			for (int i = 0; i < g_bt->Count(); ++i) {
				const double at = i * 0.26;
				if (k >= at && k - dt < at) {
					g_bt->faces[i].flash = 1.0;
					Audio::Take("ting_", 0.3f);
				}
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
		auto& io = ImGui::GetIO();
		io.MouseDrawCursor = false;
		const float W = io.DisplaySize.x, H = io.DisplaySize.y;
		switch (g_phase) {
		case Phase::Loading:
			TextC(ImGui::GetBackgroundDrawList(), F.sans, W * 0.5f, H * 0.5f, kGrey, Tr("Reading the blade..."), 0.04f, 0.8f);
			break;
		case Phase::Ask:
			AskCard(W, H);
			break;
		case Phase::Working:
		case Phase::Reading:
			Gauge(W, H);
			Panel(W, H);
			HintLine(W, H);
			if (g_confirm) {
				ConfirmBox(W, H);
			}
			if (g_help) {
				HelpBox(W);
			}
			break;
		case Phase::Result:
			DrawResult(W, H);
			break;
		default:
			break;
		}
		KeyBar(W, H);
		ToastLine(W, H);
		DebugMarks();
		if (!Overlay::GameCursorShown() && g_phase != Phase::Working) {
			Ui::Cursor();
		}
	}
}
