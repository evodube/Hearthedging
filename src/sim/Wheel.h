// Hearthedging - sharpen by hand at Skyrim's grindstone.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
#pragma once

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

// The grindstone's rules: plain C++, no game code (tests/wheel_test.cpp plays it by script). Metres and seconds.
//
// The wheel turns while you pump the treadle; you hold a blade's edge to the stone and draw it along (the mouse left
// and right picks the spot, up and down the angle). Each spot along each edge goes from dull to keen; held at the wrong
// angle it rolls over, held too long the steel heats and blues (loses its temper). Maces and warhammers are dressed
// instead: each striking face held square to the stone until its dents are gone (rocking it rounds the face over).
//
// Your Smithing sets the tier, as the game's grindstone does. Every edge (or face) brought to 100% earns one tier above
// it; blueing the steel costs one. At Legendary the angle is narrower, the steel heats faster, and a 100% only counts
// with not one spot blued (and a head only with its faces kept truly flat).
namespace he
{
	struct Rng
	{
		std::uint64_t s = 0x9E3779B97F4A7C15ull;
		double        U();                  // 0..1
		double        R(double a_lo, double a_hi) { return a_lo + (a_hi - a_lo) * U(); }
		double        Gauss();
	};

	enum class Kind
	{
		Dagger,
		Sword,
		Greatsword,
		WarAxe,
		Battleaxe,
		Mace,
		Warhammer,
		Bow,
		Crossbow,
		Other
	};
	const char* KindName(Kind a_k);
	bool        IsBlade(Kind a_k);
	bool        IsBlunt(Kind a_k);
	double      IdealAngle(Kind a_k);  // degrees

	// The game's improvement levels, by their names
	inline constexpr const char* kTiers[6] = { "Fine", "Superior", "Exquisite", "Flawless", "Epic", "Legendary" };

	// ------------------------------------------------------------------ the stone
	struct Stone
	{
		static constexpr double kRadius = 0.22991;     // the vanilla wheel's stone (metres)
		static constexpr double kHalfWidth = 0.05426;
		static constexpr double kSpin = 7.3;           // rad/s: the stone's working speed
		static constexpr double kBandLo = 6.0, kBandHi = 8.6;  // the green: it sings

		double theta = 0.0, omega = 0.0;  // turned so far, speed
		double wet = 0.0;                 // water poured on (0..1)
		int    turns = 0;                 // whole turns (a thunk each)

		// how well the speed suits the work (1 in the green), and the speed as a fraction of the working speed
		double Band() const;
		double SpeedFactor() const;
		void   Step(double a_dt, bool a_treadle, double a_drag, bool a_water);
	};

	// ------------------------------------------------------------------ a blade's shape (Detect fills it)
	inline constexpr int kSpots = 32;   // spots along each edge
	inline constexpr int kSamples = 33; // edge profile samples, y0 .. y1

	struct BladeShape
	{
		Kind   kind = Kind::Sword;
		double ideal = 20.0;  // degrees
		double y0 = 0.0, y1 = 1.0, zc = 0.0;  // the sharpened stretch along the blade's long axis (metres, canonical)
		struct Edge
		{
			int    sign = 1;  // +x or -x
			double x[kSamples]{};
		};
		std::vector<Edge> edges;  // 1 or 2; none: it can't be worked here (an edge that runs across the head)
		std::string       decision = "double";  // double, single, axe, skip
		double            conf = 1.0;
		double            Length() const { return y1 - y0; }
		double            EdgeX(int a_e, double a_u) const;  // the edge's x at u (0 heel .. 1 tip)
	};

	// ------------------------------------------------------------------ the work in hand
	struct Input
	{
		double mx = 0.5, my = 0.55;  // the mouse (or stick), 0..1 across and down the screen
		double press = 0.0;          // 1 held to the stone, 0.3 feather-light (right button), 0 off it
		bool   treadle = false;      // pumping the treadle
		bool   water = false;        // pouring water on the stone
	};

	struct Events  // what happened this step, for sounds and flashes
	{
		bool   spotDone = false;  double spotU = 0.0;
		bool   edgeDone = false;
		bool   blued = false;
		bool   allDone = false;
		bool   faceDone = false;
		bool   thunk = false;
		bool   wantTurn = false;  // the edge (face) in hand is done and cool: turn to the next
	};

	struct Sparks  // how the sparks fly this step (the plugin draws them)
	{
		double rate = 0.0;   // per second
		int    kind = 0;     // 0 bright (biting), 1 golden (done), 2 short red (steep / rocked), 3 dull (shallow)
		double spread = 0.0; // radians
		double mud = 0.0;    // wet slurry per second
	};

	struct Result
	{
		int         allowed = 0;  // what the Smithing allows (0 Fine .. 5 Legendary)
		int         tier = 0;     // what it came out as (6: beyond Legendary); -1 none
		bool        full = false; // Overall 90% or more: a tier up
		double      overall = 0.0;    // the job as a whole: 60% how keen (dressed), 40% the rest (Overall())
		bool        blued = false;
		bool        past = false;
		double      sharpness = 0.0;  // 0..1 (dressed, for a head)
		double      flat = 1.0;       // heads: how flat the faces stayed
		double      lost = 0.0;       // the share of the edge blued
		double      keen = 0.0, even = 1.0, over = 0.0;  // blades: mean keenness, how even along the edge, steel ground away
	};

	class Work
	{
	public:
		virtual ~Work() = default;
		virtual void   Step(double a_dt, const Input& a_in) = 0;
		virtual double Sharpness() const = 0;  // 0..1 (the HUD's bar)
		virtual double HeatHere() const = 0;   // the hottest spot in hand, 0..1 (0.86 blues it)
		virtual bool   AllDone() const = 0;
		virtual Result Finish() const = 0;
		virtual void   Turn() = 0;  // F: the other edge (the next face)
		virtual int    Current() const = 0;
		virtual int    Count() const = 0;

		Stone  stone;
		Events ev;
		Sparks sparks;
		double press = 0.0, pressT = 0.0;
		bool   contact = false;
		double angleErr = 0.0;  // degrees: + steep / tilted forward, - shallow / back
		int    dir = -1;        // which way it lies across the stone (the tip, or the head's haft, toward -x or +x)
		int    skill = 3;       // 0 Fine .. 5 Legendary
		bool   Legendary() const { return skill >= 5; }
	protected:
		Rng rng;
	};

	class Blade final : public Work
	{
	public:
		Blade(const BladeShape& a_shape, int a_skill, std::uint64_t a_seed = 1);
		void   Step(double a_dt, const Input& a_in) override;
		double Sharpness() const override;
		double HeatHere() const override;
		bool   AllDone() const override;
		Result Finish() const override;
		void   Turn() override;
		int    Current() const override { return edge; }
		int    Count() const override { return static_cast<int>(shape.edges.size()); }

		double Keen(int a_e, int a_i) const;
		double Geometry(int a_e, int a_i) const;  // 1: its edge formed at the right angle; less, off it (keen only so far)
		double MeanKeen(int a_e) const;
		bool   EdgeDone(int a_e) const;
		double BluedShare(int a_e) const;

		BladeShape shape;
		int        edge = 0;
		double     u = 0.5, uT = 0.5;  // the spot on the stone (0 heel .. 1 tip)
		double     alpha = 0.38;     // radians: the angle held
		double     pA[2][kSpots]{};  // how keen (1 done, past 1 ground on)
		double     heat[2][kSpots]{};
		double     lost[2][kSpots]{};
		double     wear[2][kSpots]{};    // steel ground away (in keenness: what it took from dull to keen, at the right angle)
		double     pA0[2][kSpots]{};     // how keen it came (what it needed: 1 - this)
		double     bev[2][kSpots]{};     // the angle its edge was last formed at, off the right one (degrees)
		bool       doneMask[2][kSpots]{};
		bool       edgeDoneOnce[2]{};
	};

	struct BluntShape
	{
		bool mace = true;  // flanges round the head (else a warhammer's face and its back)
		struct Face
		{
			double      p[3]{}, n[3]{};  // where it is and which way it faces (metres, the head's frame)
			double      size = 0.0;
			std::string type = "flange";  // flange, face, spike (one side of a spike, or a pick's blade)
			double      angle = 0.0;      // a spike's side: the tilt (degrees, the head held with dir +1) that lays it flat; else 0 (square)
			double      length = 0.0;     // a spike: from its tip back to the head
		};
		std::vector<Face> faces;
		double            hy0 = 0.0, hy1 = 0.0, haftR = 0.0;
		double            origin[3]{};  // the head frame's origin in the model's own space (game units): the haft's middle, at its foot
	};

	class Blunt final : public Work
	{
	public:
		Blunt(const BluntShape& a_shape, int a_skill, std::uint64_t a_seed = 1);
		void   Step(double a_dt, const Input& a_in) override;
		double Sharpness() const override;
		double HeatHere() const override;
		bool   AllDone() const override;
		Result Finish() const override;
		void   Turn() override;
		int    Current() const override { return face; }
		int    Count() const override { return static_cast<int>(faces.size()); }

		struct State
		{
			double dent = 0.5, dent0 = 0.5, round = 0.0, heat = 0.0, wear = 0.0;
			bool   lost = false, done = false;
			double flash = 0.0;
		};
		double Progress(int a_k) const;
		double Flat() const;

		BluntShape         shape;
		std::vector<State> faces;
		int                face = 0;
		double             tilt = 0.0;   // radians
		double             slide = 0.0;  // metres across the stone
	};

	// The tier a result earns: Smithing's own (a_allowed), one higher for a full job, one lower if the steel blued
	Result Grade(int a_allowed, bool a_full, bool a_blued);
	// Overall: what it's graded on. Keenness (dressed) counts 60%, evenness (kept flat), temper kept and steel saved the
	// other 40% between them. 90% or more (as shown, rounded) is a tier up
	inline constexpr double kRankUp = 0.9;
	inline double Overall(double a_main, double a_b, double a_c, double a_d) { return 0.6 * a_main + 0.4 * (a_b + a_c + a_d) / 3.0; }
	inline bool   RanksUp(double a_overall) { return std::round(a_overall * 100.0) >= kRankUp * 100.0; }
}
