// Hearthedging - the grindstone's rules played by script: careful and careless smiths at Exquisite and at Legendary.
// g++ -std=c++20 -O2 -o build/wheel_test tests/wheel_test.cpp src/sim/Wheel.cpp src/sim/Detect.cpp && ./build/wheel_test
#include "../src/sim/Detect.h"
#include "../src/sim/Wheel.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

using namespace he;

namespace
{
	int g_fail = 0;
	void Check(bool a_ok, const char* a_what)
	{
		std::printf("%s  %s\n", a_ok ? "ok  " : "FAIL", a_what);
		if (!a_ok) {
			++g_fail;
		}
	}

	BladeShape Sword(double a_len, Kind a_kind = Kind::Sword, int a_edges = 2)
	{
		BladeShape s;
		s.kind = a_kind;
		s.ideal = IdealAngle(a_kind);
		s.y0 = 0.0;
		s.y1 = a_len;
		for (int e = 0; e < a_edges; ++e) {
			BladeShape::Edge ed;
			ed.sign = e ? -1 : 1;
			for (int i = 0; i < kSamples; ++i) {
				ed.x[i] = ed.sign * 0.025 * (1.0 - std::pow(static_cast<double>(i) / (kSamples - 1), 4));
			}
			s.edges.push_back(ed);
		}
		return s;
	}

	// A smith who sweeps the whole edge at a set error from the right angle, in bursts, cooling with water if asked
	Result Sharpen(const BladeShape& a_s, int a_skill, double a_angleOff, bool a_water, double a_amp = 0.45, double a_maxSecs = 400)
	{
		Blade b(a_s, a_skill, 3);
		Input in;
		in.treadle = true;
		const double my = 1.0 - ((a_s.ideal + a_angleOff + 0.5 - 4.0) / 41.0);
		double       t = 0.0;
		const double dt = 1.0 / 120.0;
		while (t < a_maxSecs) {
			const double cyc = std::fmod(t, 7.0);
			in.press = cyc < 3.0 ? 1.0 : 0.0;
			in.water = a_water && cyc >= 3.0;
			in.mx = 0.5 + a_amp * std::sin(t * 2.0 * 3.14159265 / 2.4);
			in.my = my;
			b.Step(dt, in);
			if (b.ev.wantTurn) {
				b.Turn();
			}
			if (b.ev.allDone) {
				break;
			}
			t += dt;
		}
		return b.Finish();
	}

	// A careful sweep with a twist: a_firstOff degrees off for the first a_firstSecs, and a_after seconds of grinding on
	// after the edge is done
	Result SharpenThen(int a_skill, double a_firstOff, double a_firstSecs, double a_after)
	{
		Blade b(Sword(0.8), a_skill, 3);
		Input in;
		in.treadle = true;
		const double dt = 1.0 / 120.0;
		double       t = 0.0, doneAt = -1.0;
		while (t < 600) {
			const double cyc = std::fmod(t, 7.0), a = b.shape.ideal + (t < a_firstSecs ? a_firstOff : 0.0);
			in.press = cyc < 3.0 ? 1.0 : 0.0;
			in.water = cyc >= 3.0;
			in.mx = 0.5 + 0.45 * std::sin(t * 2.0 * 3.14159265 / 2.4);
			in.my = 1.0 - ((a + 0.5 - 4.0) / 41.0);
			b.Step(dt, in);
			if (b.ev.wantTurn) {
				b.Turn();
			}
			if (b.AllDone() && doneAt < 0) {
				doneAt = t;
			}
			if (doneAt >= 0 && t >= doneAt + a_after && in.press == 0.0) {
				break;
			}
			t += dt;
		}
		return b.Finish();
	}

	BluntShape Head(int a_faces)
	{
		BluntShape h;
		h.mace = a_faces > 2;
		for (int k = 0; k < a_faces; ++k) {
			BluntShape::Face f;
			const double a = 2.0 * 3.14159265 * k / a_faces;
			f.n[0] = std::cos(a), f.n[2] = std::sin(a);
			f.p[0] = 0.06 * f.n[0], f.p[1] = 0.4, f.p[2] = 0.06 * f.n[2];
			h.faces.push_back(f);
		}
		return h;
	}

	Result Dress(int a_faces, int a_skill, double a_my)
	{
		Blunt b(Head(a_faces), a_skill, 5);
		Input in;
		in.treadle = true;
		in.my = a_my;
		const double dt = 1.0 / 120.0;
		for (double t = 0; t < 300; t += dt) {
			in.press = std::fmod(t, 10.0) < 9.3 ? 1.0 : 0.0;
			b.Step(dt, in);
			if (b.ev.wantTurn) {
				b.Turn();
			}
			if (b.ev.allDone) {
				break;
			}
		}
		return b.Finish();
	}
}

int main()
{
	// blades
	auto r = Sharpen(Sword(0.8), 3, 0.0, false);
	Check(r.full && r.tier == 4, "careful sword at Exquisite: 100%, one tier up (Flawless)");
	r = Sharpen(Sword(0.8), 3, 6.0, false, 0.45, 600);
	Check(r.tier >= 3, "6 degrees off at Exquisite still gets there or keeps the tier");
	r = Sharpen(Sword(0.8), 5, 0.0, true);
	Check(r.full && r.past, "careful sword at Legendary, cooled with water: beyond Legendary");
	r = Sharpen(Sword(0.8), 5, 6.0, true, 0.45, 300);
	Check(!r.full && r.sharpness < 0.6, "6 degrees off at Legendary stalls");
	r = Sharpen(Sword(1.15, Kind::Greatsword), 3, 0.0, false);
	Check(r.full, "careful greatsword at Exquisite: 100%");
	r = Sharpen(Sword(1.15, Kind::Greatsword), 3, 0.0, false, 0.36, 300);
	Check(r.full, "greatsword: the whole edge is reached without the screen's edges");
	r = Sharpen(Sword(0.25, Kind::WarAxe, 1), 5, 0.0, true);
	Check(r.full && r.past, "war axe (one edge) at Legendary: beyond");

	// Overall (90% for a tier up): keenness 60%, evenness, temper and steel saved the rest. Every spot keen at the end
	// isn't enough on its own: ground on, or the bevel never true, and it falls short
	r = SharpenThen(3, 0.0, 0.0, 60.0);
	Check(!r.full && r.tier == 3 && r.overall < 0.9, "ground on a minute after it's done at Exquisite: keen, but under 90% Overall");
	r = SharpenThen(3, 10.0, 30.0, 0.0);
	Check(r.full && r.overall < 0.95, "begun 10 degrees steep, then put right: a tier up, though the steel and evenness show it");
	r = Sharpen(Sword(0.8), 3, 6.0, false, 0.45, 300);
	Check(!r.full, "6 degrees off at Exquisite: the bevel's never true, so never 90%");
	Check(!RanksUp(Overall(0.8, 1, 1, 1)) && RanksUp(Overall(0.9, 0.9, 0.9, 0.9)) && RanksUp(0.896) && !RanksUp(0.894), "Overall: keenness counts 60%; 80% keen isn't enough however clean the rest; 90% as shown");

	// overheating: held still, pressed hard, no water
	{
		Blade b(Sword(0.8), 3, 9);
		Input in;
		in.treadle = true;
		in.press = 1.0;
		in.mx = 0.5;
		in.my = 1.0 - ((20.0 + 0.5 - 4.0) / 41.0);
		for (double t = 0; t < 40; t += 1.0 / 120.0) {
			b.Step(1.0 / 120.0, in);
		}
		Check(b.BluedShare(0) > 0.0, "held in one place it blues");
		const auto f = b.Finish();
		Check(!f.full, "a blued, unfinished edge isn't full");
	}

	// heads
	r = Dress(4, 3, 0.5);
	Check(r.full && r.tier == 4, "mace held square at Exquisite: one tier up");
	r = Dress(4, 5, 0.5);
	Check(r.full && r.past, "mace held square at Legendary: beyond");
	r = Dress(4, 3, 0.633);
	Check(r.full, "mace rocked 4 degrees at Exquisite: fine");
	r = Dress(2, 3, 0.5);
	Check(r.full, "warhammer's two faces");

	// the grade
	Check(Grade(5, true, false).past, "Legendary + full goes beyond");
	Check(Grade(0, false, true).tier == -1, "Fine + blued: no improvement");

	// detection on synthetic meshes
	Check(DetectSelfTest(), "edge and face finders on made-up meshes");

	std::printf(g_fail ? "\n%d FAILED\n" : "\nall passed\n", g_fail);
	return g_fail ? 1 : 0;
}
