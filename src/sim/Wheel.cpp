// Hearthedging - sharpen by hand at Skyrim's grindstone.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
#include "Wheel.h"

#include <algorithm>
#include <cmath>

namespace he
{
	namespace
	{
		constexpr double kDeg = 3.14159265358979323846 / 180.0;
		double Clamp(double a_x, double a_lo, double a_hi) { return a_x < a_lo ? a_lo : (a_x > a_hi ? a_hi : a_x); }
		double Lerp(double a_a, double a_b, double a_t) { return a_a + (a_b - a_a) * a_t; }
		double Ease(double a_rate, double a_dt) { return 1.0 - std::exp(-a_dt * a_rate); }
		double Smooth(double a_lo, double a_hi, double a_x)
		{
			const double t = Clamp((a_x - a_lo) / (a_hi - a_lo), 0.0, 1.0);
			return t * t * (3.0 - 2.0 * t);
		}
	}

	double Rng::U()
	{
		s ^= s << 13;
		s ^= s >> 7;
		s ^= s << 17;
		return static_cast<double>(s >> 11) * (1.0 / 9007199254740992.0);
	}
	double Rng::Gauss()
	{
		const double a = std::max(1e-12, U()), b = U();
		return std::sqrt(-2.0 * std::log(a)) * std::cos(2.0 * 3.14159265358979323846 * b);
	}

	const char* KindName(Kind a_k)
	{
		switch (a_k) {
		case Kind::Dagger: return "dagger";
		case Kind::Sword: return "sword";
		case Kind::Greatsword: return "greatsword";
		case Kind::WarAxe: return "war axe";
		case Kind::Battleaxe: return "battleaxe";
		case Kind::Mace: return "mace";
		case Kind::Warhammer: return "warhammer";
		case Kind::Bow: return "bow";
		case Kind::Crossbow: return "crossbow";
		default: return "other";
		}
	}
	bool IsBlade(Kind a_k) { return a_k == Kind::Dagger || a_k == Kind::Sword || a_k == Kind::Greatsword || a_k == Kind::WarAxe || a_k == Kind::Battleaxe; }
	bool IsBlunt(Kind a_k) { return a_k == Kind::Mace || a_k == Kind::Warhammer; }
	double IdealAngle(Kind a_k)
	{
		switch (a_k) {
		case Kind::Dagger: return 18.0;
		case Kind::Greatsword: return 22.0;
		case Kind::WarAxe: return 25.0;
		case Kind::Battleaxe: return 27.0;
		default: return 20.0;
		}
	}

	// ------------------------------------------------------------------ the stone
	double Stone::Band() const
	{
		if (omega < kBandLo) {
			return Smooth(kBandLo - 1.2, kBandLo, omega);
		}
		if (omega > kBandHi) {
			return 1.0 - Smooth(kBandHi, kBandHi + 0.9, omega);
		}
		return 1.0;
	}
	double Stone::SpeedFactor() const { return Clamp(omega / kSpin, 0.0, 1.25); }
	void   Stone::Step(double a_dt, bool a_treadle, double a_drag, bool a_water)
	{
		double acc = a_treadle ? (7.4 - omega) * 1.6 + 0.22 * omega : 0.0;
		acc -= 0.22 * omega + a_drag + 0.05;
		omega = std::max(0.0, omega + acc * a_dt);
		const double before = theta;
		theta += omega * a_dt;
		const double turn = 2.0 * 3.14159265358979323846;
		if (std::floor(before / turn) != std::floor(theta / turn)) {
			++turns;
		}
		wet = Clamp(wet + (a_water ? a_dt * 0.9 : -a_dt * 0.07), 0.0, 1.0);
	}

	double BladeShape::EdgeX(int a_e, double a_u) const
	{
		const auto& xs = edges[a_e].x;
		const double f = Clamp(a_u, 0.0, 1.0) * (kSamples - 1);
		const int    i = std::min(kSamples - 2, static_cast<int>(f));
		return Lerp(xs[i], xs[i + 1], f - i);
	}

	// ------------------------------------------------------------------ the grade
	Result Grade(int a_allowed, bool a_full, bool a_blued)
	{
		Result r;
		r.allowed = a_allowed;
		r.full = a_full;
		r.blued = a_blued;
		r.tier = a_allowed + (a_full && !a_blued ? 1 : 0) - (a_blued ? 1 : 0);
		r.past = r.tier > 5;
		if (r.tier < 0) {
			r.tier = -1;
		}
		return r;
	}

	// ------------------------------------------------------------------ blades
	Blade::Blade(const BladeShape& a_shape, int a_skill, std::uint64_t a_seed) :
		shape(a_shape)
	{
		skill = a_skill;
		rng.s = a_seed * 0x9E3779B97F4A7C15ull + 1;
		alpha = shape.ideal * kDeg;
		for (int e = 0; e < 2; ++e) {
			const double ph = rng.R(0, 9);
			for (int i = 0; i < kSpots; ++i) {
				const double u = static_cast<double>(i) / kSpots;
				pA[e][i] = 0.14 + 0.1 * std::sin(u * 7 + ph) + rng.R(-0.04, 0.04);
			}
			for (int k = 0; k < 2; ++k) {  // a couple of nicks
				const int c = static_cast<int>(rng.R(3, kSpots - 4));
				for (int j = -1; j <= 1; ++j) {
					pA[e][c + j] *= 0.15;
				}
			}
			for (int i = 0; i < kSpots; ++i) {
				pA0[e][i] = pA[e][i];
			}
		}
	}

	// An edge is the two bevels meeting. Ground at the wrong angle it still comes to an apex, but the wrong one: too steep
	// and it's blunt, too shallow and it's thin and folds. Keen only so far, till it's ground again at the right angle
	// (more steel off). Within the tolerance it's true
	double Blade::Geometry(int a_e, int a_i) const
	{
		const double t0 = Legendary() ? 3.0 : 5.0, x = std::max(0.0, std::abs(bev[a_e][a_i]) - t0);
		return 1.0 - 0.3 * std::min(1.0, x / 10.0);
	}
	double Blade::Keen(int a_e, int a_i) const
	{
		return std::pow(Clamp(std::min(pA[a_e][a_i], 1.0), 0.0, 1.0), 1.3) * Geometry(a_e, a_i);
	}
	double Blade::MeanKeen(int a_e) const
	{
		double s = 0.0;
		for (int i = 0; i < kSpots; ++i) {
			s += Keen(a_e, i);
		}
		return s / kSpots;
	}
	bool Blade::EdgeDone(int a_e) const
	{
		for (int i = 0; i < kSpots; ++i) {
			if (Keen(a_e, i) < 0.985) {
				return false;
			}
		}
		return true;
	}
	double Blade::BluedShare(int a_e) const
	{
		double s = 0.0;
		for (int i = 0; i < kSpots; ++i) {
			s += lost[a_e][i];
		}
		return s / kSpots;
	}
	double Blade::Sharpness() const
	{
		const int n = Count();
		if (n == 0) {
			return 0.0;
		}
		double k = 0.0;
		for (int e = 0; e < n; ++e) {
			k += MeanKeen(e);
		}
		return k / n;
	}
	double Blade::HeatHere() const
	{
		double m = 0.0;
		for (int i = 0; i < kSpots; ++i) {
			m = std::max(m, heat[edge][i]);
		}
		return m;
	}
	bool Blade::AllDone() const
	{
		if (Count() == 0) {
			return false;
		}
		for (int e = 0; e < Count(); ++e) {
			if (!EdgeDone(e)) {
				return false;
			}
		}
		return true;
	}
	void Blade::Turn()
	{
		if (Count() > 1) {
			edge = 1 - edge;
		}
	}

	void Blade::Step(double a_dt, const Input& a_in)
	{
		ev = {};
		sparks = {};
		const int E = Count();
		const double mu = Clamp((a_in.mx - 0.12) / 0.76, 0.0, 1.0);  // the middle three quarters of the screen: heel to tip
		uT = Clamp(dir < 0 ? mu : 1.0 - mu, 0.01, 0.99);
		u = Lerp(u, uT, Ease(14, a_dt));
		alpha = Lerp(alpha, (4.0 + (1.0 - a_in.my) * 41.0) * kDeg, Ease(12, a_dt));
		pressT = E ? a_in.press : 0.0;
		press = Lerp(press, pressT, Ease(16, a_dt));
		const bool feather = pressT > 0 && pressT < 0.5;

		const int turns0 = stone.turns;
		stone.Step(a_dt, a_in.treadle, press * (contact ? 0.5 : 0.0), a_in.water);
		ev.thunk = stone.turns != turns0;
		const double sf = stone.SpeedFactor();
		angleErr = (alpha - shape.ideal * kDeg) / kDeg;
		contact = press > 0.08 && stone.omega > 0.4;
		if (E == 0) {
			return;
		}

		const double len = std::max(0.05, shape.Length()), wl = 2.0 * Stone::kHalfWidth / len, sig = std::max(0.02, wl / 2.2);
		const double rate = 0.12 * len / (2.0 * Stone::kHalfWidth), hrate = (0.05 + 0.7 * rate) * (Legendary() ? 1.35 : 1.0);
		const int    e = edge;
		if (contact) {
			const double er = angleErr, tol = Legendary() ? 5.0 : 8.0, aq = std::exp(-std::pow(er / (Legendary() ? 4.5 : 7.0), 2));
			const double chatter = stone.omega < 2.5 ? (stone.omega / 2.5) * rng.R(0.3, 1.2) : 1.0, fastH = stone.omega > 9.3 ? 1.6 : 1.0;
			for (int i = 0; i < kSpots; ++i) {
				const double ui = (i + 0.5) / kSpots, g = std::exp(-0.5 * std::pow((ui - u) / sig, 2));
				if (g < 0.01) {
					continue;
				}
				const double base = g * press * sf * chatter * a_dt, gr = base * rate * aq * 0.6;
				double&      pk = pA[e][i];
				pk = std::min(1.1, pk + gr * (pk > 1 ? 0.2 : 1.0));
				if (er > tol) {
					pk = std::max(0.0, pk - base * rate * 0.25 * std::min(1.0, (er - tol) / 8.0));  // too steep: the edge rolls over
				}
				if (!doneMask[e][i] && Keen(e, i) >= 0.985) {
					doneMask[e][i] = true;
					ev.spotDone = true;
					ev.spotU = ui;
				}
				const double w = base * rate * 0.6;
				wear[e][i] += w;
				bev[e][i] += (er - bev[e][i]) * std::min(1.0, w / 0.15);  // the edge takes the angle it's ground at now
				heat[e][i] += base * hrate * fastH * (0.5 + 0.5 * sf);
			}
		}
		// the heat spreads along the edge and the air (and water) takes it
		for (int k = 0; k < E; ++k) {
			double nh[kSpots];
			for (int i = 0; i < kSpots; ++i) {
				const double l = heat[k][std::max(0, i - 1)], r = heat[k][std::min(kSpots - 1, i + 1)];
				nh[i] = heat[k][i] + ((l + r) * 0.5 - heat[k][i]) * std::min(1.0, 1.6 * a_dt) -
				        heat[k][i] * (0.2 + 0.55 * stone.wet * (k == e ? 1.0 : 0.3)) * a_dt;
				nh[i] = Clamp(nh[i], 0.0, 1.05);
				if (nh[i] > 0.86 && !lost[k][i]) {
					lost[k][i] = 1.0;
					ev.blued = true;
				}
			}
			std::copy(nh, nh + kSpots, heat[k]);
		}
		if (!edgeDoneOnce[e] && EdgeDone(e)) {
			edgeDoneOnce[e] = true;
			ev.edgeDone = true;
		}
		ev.allDone = pressT == 0 && AllDone();
		if (E > 1 && EdgeDone(e) && !EdgeDone(1 - e) && pressT == 0 && HeatHere() <= 0.3) {
			ev.wantTurn = true;
		}
		// the sparks: a long bright tail when it bites, short red ones too steep, few and dull too flat
		if (contact && stone.omega > 1.2) {
			const double tol = Legendary() ? 5.0 : 8.0, er = angleErr;
			const bool   shallow = er < -tol, steep = er > tol;
			const int    ci = static_cast<int>(Clamp(std::round(u * kSpots - 0.5), 0, kSpots - 1));
			const bool   done = Keen(e, ci) > 0.93;
			sparks.rate = 950.0 * press * std::min(1.4, sf) * (shallow ? 0.18 : (done && !steep ? 0.3 : 1.0)) * (feather ? 0.5 : 1.0);
			sparks.kind = steep ? 2 : shallow ? 3 : done ? 1 : 0;
			sparks.spread = (5.0 + std::abs(er) * 0.9 + (stone.omega > 9.3 ? 10.0 : 0.0)) * kDeg;
			sparks.mud = 260.0 * press * sf * stone.wet;
		}
	}

	Result Blade::Finish() const
	{
		double lostAll = 0.0;
		for (int e = 0; e < Count(); ++e) {
			lostAll += BluedShare(e);
		}
		lostAll /= std::max(1, Count());
		const bool  edged = AllDone();
		const bool  blued = lostAll > 0.08;
		std::string legMiss;
		if (Legendary() && edged && !blued && lostAll > 0.0) {
			legMiss = "a touch of blue on the edge";  // Legendary: not one spot may have blued
		}
		// keenness: each spot's, its edge's angle counted. Steel saved: what was ground away past what each spot needed to
		// come keen from how dull it came (overgrinding, and grinding again what a wrong angle or a rolled edge spoiled).
		// Evenness: the finished bevel, the same along the edge (as much off everywhere, at the same angle), not just
		// every spot keen at the end
		double keen = 0, ex = 0, exx = 0, bv = 0, bvv = 0;
		int    n = 0;
		for (int e = 0; e < Count(); ++e) {
			for (int i = 0; i < kSpots; ++i) {
				const double x = wear[e][i] - std::max(0.0, 1.0 - std::min(pA0[e][i], 1.0));
				keen += Keen(e, i), ex += x, exx += x * x, bv += bev[e][i], bvv += bev[e][i] * bev[e][i], ++n;
			}
		}
		double even = 1.0, saved = 1.0;
		if (n) {
			keen /= n;
			const double exM = ex / n, exSd = std::sqrt(std::max(0.0, exx / n - exM * exM));
			const double bvM = bv / n, bvSd = std::sqrt(std::max(0.0, bvv / n - bvM * bvM));
			saved = 1.0 - std::clamp((exM - 0.5) / 2.5, 0.0, 1.0);
			even = 1.0 - std::clamp((exSd - 0.6) / 2.0 + std::max(0.0, bvSd - 1.0) / 4.0, 0.0, 1.0);
		}
		// a full job: every spot keen (its edge true), evenly, without grinding steel away. Legendary asks more of both
		const double evenMin = Legendary() ? 0.8 : 0.7, savedMin = Legendary() ? 0.8 : 0.7;
		std::string  short_;
		if (edged && legMiss.empty() && !blued) {
			short_ = even < evenMin ? "uneven: more ground off some stretches than others" : saved < savedMin ? "too much steel ground away" : "";
		}
		Result r = Grade(skill, edged && legMiss.empty() && short_.empty(), blued);
		r.sharpness = Sharpness();
		r.keen = keen;
		r.even = even;
		r.over = 1.0 - saved;
		r.shortOf = short_;
		r.lost = lostAll;
		r.legMiss = legMiss;
		return r;
	}

	// ------------------------------------------------------------------ maces and warhammers
	Blunt::Blunt(const BluntShape& a_shape, int a_skill, std::uint64_t a_seed) :
		shape(a_shape)
	{
		skill = a_skill;
		rng.s = a_seed * 0x9E3779B97F4A7C15ull + 7;
		for (std::size_t k = 0; k < shape.faces.size(); ++k) {
			State s;
			s.dent = s.dent0 = rng.R(0.45, 0.9);
			faces.push_back(s);
		}
	}
	double Blunt::Progress(int a_k) const
	{
		const auto& f = faces[a_k];
		return f.done ? 1.0 : Clamp(1.0 - f.dent / f.dent0, 0.0, 1.0);
	}
	double Blunt::Sharpness() const
	{
		if (faces.empty()) {
			return 0.0;
		}
		double k = 0.0;
		for (int i = 0; i < Count(); ++i) {
			k += Progress(i);
		}
		return k / Count();
	}
	double Blunt::Flat() const
	{
		if (faces.empty()) {
			return 1.0;
		}
		double r = 0.0;
		for (const auto& f : faces) {
			r += f.round;
		}
		return 1.0 - r / faces.size();
	}
	double Blunt::HeatHere() const { return faces.empty() ? 0.0 : faces[face].heat; }
	bool   Blunt::AllDone() const
	{
		if (faces.empty()) {
			return false;
		}
		for (const auto& f : faces) {
			if (!f.done) {
				return false;
			}
		}
		return true;
	}
	void Blunt::Turn()
	{
		const int n = Count();
		if (n < 2) {
			return;
		}
		int k = face;
		for (int i = 0; i < n; ++i) {  // the next face still to dress (or simply the next)
			k = (k + 1) % n;
			if (!faces[k].done) {
				face = k;
				return;
			}
		}
		face = (face + 1) % n;
	}

	void Blunt::Step(double a_dt, const Input& a_in)
	{
		ev = {};
		sparks = {};
		// up and down rocks the face on the stone (level is square), left and right slides it across
		tilt = Lerp(tilt, (a_in.my - 0.5) * 30.0 * kDeg, Ease(12, a_dt));
		slide = Lerp(slide, (a_in.mx - 0.5) * 2.0 * Stone::kHalfWidth * 0.6, Ease(12, a_dt));
		pressT = faces.empty() ? 0.0 : a_in.press;
		press = Lerp(press, pressT, Ease(16, a_dt));
		const int turns0 = stone.turns;
		stone.Step(a_dt, a_in.treadle, press * (contact ? 0.6 : 0.0), a_in.water);
		ev.thunk = stone.turns != turns0;
		const double sf = stone.SpeedFactor(), te = std::abs(tilt) / kDeg, rockT = Legendary() ? 3.0 : 5.0;
		angleErr = tilt / kDeg;
		contact = press > 0.08 && stone.omega > 0.4;
		if (faces.empty()) {
			return;
		}
		auto& f = faces[face];
		if (contact) {
			const double aq = std::exp(-std::pow(te / 4.0, 2));
			const double chatter = stone.omega < 2.5 ? (stone.omega / 2.5) * rng.R(0.3, 1.2) : 1.0, base = press * sf * chatter * a_dt;
			if (!f.done) {
				f.dent = std::max(0.0, f.dent - base * 0.2 * aq * (f.lost ? 0.6 : 1.0));
			} else {
				f.wear += base * 0.2;  // ground on after it came up bright: steel off it that it didn't need
			}
			if (te > rockT) {
				f.round = std::min(1.0, f.round + base * 0.07 * std::min(1.0, (te - rockT) / 8.0));  // rocked: the face rounds over
			}
			f.heat += base * (0.15 + (stone.omega > 9.3 ? 0.12 : 0.0)) * (Legendary() ? 1.3 : 1.0);
			if (!f.done && f.dent <= 0.02) {
				f.done = true;
				f.flash = 1.0;
				ev.faceDone = true;
			}
		}
		for (int k = 0; k < Count(); ++k) {
			auto& g = faces[k];
			g.heat = Clamp(g.heat - g.heat * (0.22 + 0.55 * stone.wet * (k == face ? 1.0 : 0.3)) * a_dt, 0.0, 1.05);
			if (g.heat > 0.86 && !g.lost) {
				g.lost = true;
				ev.blued = true;
			}
			g.flash = std::max(0.0, g.flash - a_dt * 1.8);
		}
		ev.allDone = pressT == 0 && AllDone();
		if (Count() > 1 && f.done && pressT == 0 && !AllDone()) {
			ev.wantTurn = true;
		}
		if (contact && stone.omega > 1.2) {
			const bool rocked = te > rockT;
			sparks.rate = 900.0 * press * std::min(1.4, sf) * (f.done ? 0.3 : 1.0);
			sparks.kind = rocked ? 2 : f.done ? 1 : 0;
			sparks.spread = (6.0 + te * 0.9) * kDeg;
			sparks.mud = 260.0 * press * sf * stone.wet;
		}
	}

	Result Blunt::Finish() const
	{
		double lost = 0.0;
		for (const auto& f : faces) {
			lost += f.lost ? 1.0 : 0.0;
		}
		lost /= std::max<std::size_t>(1, faces.size());
		const double flat = Flat();
		// steel saved: worn off each face after it came up bright (a tilt only slows the dressing; rocking it rounds the
		// face, counted in how flat it stayed)
		double ex = 0.0;
		for (const auto& f : faces) {
			ex += f.wear;
		}
		ex /= std::max<std::size_t>(1, faces.size());
		const double saved = 1.0 - std::clamp((ex - 0.8) / 2.0, 0.0, 1.0);
		const bool   flatOk = AllDone() && flat > (Legendary() ? 0.95 : 0.85), savedOk = saved >= (Legendary() ? 0.8 : 0.7);
		Result       r = Grade(skill, flatOk && savedOk, lost > 0.0);
		r.sharpness = Sharpness();
		r.flat = flat;
		r.lost = lost;
		r.over = 1.0 - saved;
		if (flatOk && !savedOk && lost <= 0.0) {
			r.shortOf = "the faces worn back further than they needed";
		}
		return r;
	}
}
