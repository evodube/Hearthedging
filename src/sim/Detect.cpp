// Hearthedging - sharpen by hand at Skyrim's grindstone.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
#include "Detect.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <string>

namespace he
{
	namespace
	{
		const double kNaN = std::numeric_limits<double>::quiet_NaN();
		bool         Ok(double a_v) { return !std::isnan(a_v); }
		double       Clamp(double a_x, double a_lo, double a_hi) { return a_x < a_lo ? a_lo : (a_x > a_hi ? a_hi : a_x); }

		double Percentile(std::vector<double> a_v, double a_pct)
		{
			a_v.erase(std::remove_if(a_v.begin(), a_v.end(), [](double x) { return !Ok(x); }), a_v.end());
			if (a_v.empty()) {
				return kNaN;
			}
			std::sort(a_v.begin(), a_v.end());
			const double f = a_pct / 100.0 * (a_v.size() - 1);
			const std::size_t i = static_cast<std::size_t>(f);
			return i + 1 < a_v.size() ? a_v[i] + (a_v[i + 1] - a_v[i]) * (f - i) : a_v[i];
		}
		double Median(const std::vector<double>& a_v) { return Percentile(a_v, 50.0); }

		// the points in the canonical frame (model units, not yet metres)
		struct Cloud
		{
			std::vector<double> x, y, z;
			const std::vector<int>* tri = nullptr;
			std::size_t n() const { return x.size(); }
			double ymin() const { return *std::min_element(y.begin(), y.end()); }
			double ymax() const { return *std::max_element(y.begin(), y.end()); }
		};

		Cloud Transform(const Mesh& a_m, const double (&a_r)[3][3])
		{
			Cloud c;
			const std::size_t n = a_m.Count();
			c.x.resize(n), c.y.resize(n), c.z.resize(n);
			for (std::size_t i = 0; i < n; ++i) {
				const double* p = &a_m.p[i * 3];
				c.x[i] = a_r[0][0] * p[0] + a_r[0][1] * p[1] + a_r[0][2] * p[2];
				c.y[i] = a_r[1][0] * p[0] + a_r[1][1] * p[1] + a_r[1][2] * p[2];
				c.z[i] = a_r[2][0] * p[0] + a_r[2][1] * p[1] + a_r[2][2] * p[2];
			}
			c.tri = &a_m.tri;
			return c;
		}

		// the blade's outline at height y: where its triangles cross it, leftmost and rightmost
		std::pair<double, double> Section(const Cloud& a_c, double a_y)
		{
			double lo = std::numeric_limits<double>::infinity(), hi = -lo;
			const auto& t = *a_c.tri;
			for (std::size_t k = 0; k + 2 < t.size(); k += 3) {
				for (int e = 0; e < 3; ++e) {
					const int i = t[k + e], j = t[k + (e + 1) % 3];
					const double y1 = a_c.y[i], y2 = a_c.y[j];
					if ((y1 - a_y) * (y2 - a_y) < 0) {
						const double f = (a_y - y1) / (y2 - y1), x = a_c.x[i] + (a_c.x[j] - a_c.x[i]) * f;
						lo = std::min(lo, x), hi = std::max(hi, x);
					}
				}
			}
			return lo <= hi ? std::make_pair(lo, hi) : std::make_pair(kNaN, kNaN);
		}

		// and how thick it is there (z): a grip is round, as thick as it's wide; a blade is flat
		double Thickness(const Cloud& a_c, double a_y)
		{
			double lo = std::numeric_limits<double>::infinity(), hi = -lo;
			const auto& t = *a_c.tri;
			for (std::size_t k = 0; k + 2 < t.size(); k += 3) {
				for (int e = 0; e < 3; ++e) {
					const int i = t[k + e], j = t[k + (e + 1) % 3];
					const double y1 = a_c.y[i], y2 = a_c.y[j];
					if ((y1 - a_y) * (y2 - a_y) < 0) {
						const double f = (a_y - y1) / (y2 - y1), z = a_c.z[i] + (a_c.z[j] - a_c.z[i]) * f;
						lo = std::min(lo, z), hi = std::max(hi, z);
					}
				}
			}
			return lo <= hi ? hi - lo : kNaN;
		}

		// how sharp a side of the blade is at y: how thick it is a few millimetres in from its outline, over those millimetres
		// (an edge comes to a line, under 1; a grip, a wrap or a collar is as thick as it's wide there, 2 and more). a_side +1
		// the +x side, -1 the -x side
		double Sharpness(const Cloud& a_c, double a_y, int a_side)
		{
			std::vector<std::array<double, 4>> seg;
			const auto& t = *a_c.tri;
			double lo = std::numeric_limits<double>::infinity(), hi = -lo;
			for (std::size_t k = 0; k + 2 < t.size(); k += 3) {
				double pt[2][2];
				int    n = 0;
				for (int e = 0; e < 3 && n < 2; ++e) {
					const int i = t[k + e], j = t[k + (e + 1) % 3];
					const double y1 = a_c.y[i], y2 = a_c.y[j];
					if ((y1 - a_y) * (y2 - a_y) < 0) {
						const double f = (a_y - y1) / (y2 - y1);
						pt[n][0] = a_c.x[i] + (a_c.x[j] - a_c.x[i]) * f, pt[n][1] = a_c.z[i] + (a_c.z[j] - a_c.z[i]) * f;
						++n;
					}
				}
				if (n == 2) {
					seg.push_back({ pt[0][0], pt[0][1], pt[1][0], pt[1][1] });
					lo = std::min({ lo, pt[0][0], pt[1][0] }), hi = std::max({ hi, pt[0][0], pt[1][0] });
				}
			}
			if (seg.empty()) {
				return kNaN;
			}
			const double b = std::min(0.003 / kUnit, (hi - lo) * 0.25), xc = a_side > 0 ? hi - b : lo + b;
			double       zlo = std::numeric_limits<double>::infinity(), zhi = -zlo;
			for (const auto& s : seg) {
				if ((s[0] - xc) * (s[2] - xc) <= 0 && s[0] != s[2]) {
					const double z = s[1] + (s[3] - s[1]) * (xc - s[0]) / (s[2] - s[0]);
					zlo = std::min(zlo, z), zhi = std::max(zhi, z);
				}
			}
			return zlo <= zhi && b > 0 ? (zhi - zlo) / b : kNaN;
		}

		std::vector<double> Linspace(double a_a, double a_b, int a_n)
		{
			std::vector<double> v(a_n);
			for (int i = 0; i < a_n; ++i) {
				v[i] = a_n > 1 ? a_a + (a_b - a_a) * i / (a_n - 1) : a_a;
			}
			return v;
		}

		// gaps (no section) filled from their neighbours
		bool FillGaps(std::vector<double>& a_v)
		{
			std::vector<int> ok;
			for (int i = 0; i < static_cast<int>(a_v.size()); ++i) {
				if (Ok(a_v[i])) {
					ok.push_back(i);
				}
			}
			if (ok.size() < 2) {
				return false;
			}
			for (int i = 0; i < static_cast<int>(a_v.size()); ++i) {
				if (Ok(a_v[i])) {
					continue;
				}
				auto it = std::lower_bound(ok.begin(), ok.end(), i);
				if (it == ok.begin()) {
					a_v[i] = a_v[ok.front()];
				} else if (it == ok.end()) {
					a_v[i] = a_v[ok.back()];
				} else {
					const int b = *it, a = *(it - 1);
					a_v[i] = a_v[a] + (a_v[b] - a_v[a]) * (i - a) / static_cast<double>(b - a);
				}
			}
			return true;
		}

		struct Raw  // a detection in model units
		{
			double              y0 = 0, y1 = 0, zc = 0;
			std::vector<int>    sign;
			std::vector<std::vector<double>> x;  // per edge, kSamples
			bool                ok = false;
		};

		void Profile(const Cloud& a_c, double a_y0, double a_y1, std::vector<double>& a_lo, std::vector<double>& a_hi)
		{
			const auto yy = Linspace(a_y0, a_y1, kSamples);
			a_lo.resize(kSamples), a_hi.resize(kSamples);
			for (int i = 0; i < kSamples; ++i) {
				const auto s = Section(a_c, yy[i]);
				a_lo[i] = s.first, a_hi[i] = s.second;
			}
			FillGaps(a_lo), FillGaps(a_hi);
		}

		double ZMiddle(const Cloud& a_c, double a_from)
		{
			double lo = std::numeric_limits<double>::infinity(), hi = -lo;
			for (std::size_t i = 0; i < a_c.n(); ++i) {
				if (a_c.y[i] > a_from) {
					lo = std::min(lo, a_c.z[i]), hi = std::max(hi, a_c.z[i]);
				}
			}
			return lo <= hi ? (lo + hi) / 2 : 0.0;
		}

		Raw BladeEdges(const Cloud& a_c, int a_ne)
		{
			Raw r;
			const double y0 = a_c.ymin(), y1 = a_c.ymax(), L = y1 - y0;
			const auto   ys = Linspace(y0 + L * 0.01, y1 - L * 0.005, 200);
			std::vector<double> w(ys.size());
			for (std::size_t i = 0; i < ys.size(); ++i) {
				const auto s = Section(a_c, ys[i]);
				w[i] = s.second - s.first;
			}
			// the guard: the widest point in the lower part
			int g = 0;
			double gw = -1;
			for (std::size_t i = 0; i < ys.size(); ++i) {
				if (ys[i] < y0 + L * 0.45 && Ok(w[i]) && w[i] > gw) {
					gw = w[i], g = static_cast<int>(i);
				}
			}
			int start = -1;
			for (int i = g; i < static_cast<int>(ys.size()); ++i) {
				if (Ok(w[i]) && w[i] < gw * 0.6) {
					start = i;
					break;
				}
			}
			if (start < 0 || ys[start] - ys[g] > L * 0.12) {
				// not narrowing soon past the widest point: a disc of a guard (Dawnbreaker's sun), one that tapers into
				// the blade (the Daedric dagger's), no guard at all and the wrapped grip the widest (the Shiv), or a wide
				// blade (Dwarven). The blade starts where it's first about as wide as it is a little further on (an eighth
				// to a quarter of the weapon's length past the widest point); failing that, just past the guard
				start = -1;
				std::vector<double> mid;
				for (std::size_t i = 0; i < ys.size(); ++i) {
					if (ys[i] >= ys[g] + L * 0.12 && ys[i] <= ys[g] + L * 0.25 && Ok(w[i])) {
						mid.push_back(w[i]);
					}
				}
				if (!mid.empty()) {
					std::nth_element(mid.begin(), mid.begin() + mid.size() / 2, mid.end());
					const double wb = mid[mid.size() / 2];
					for (int i = g; i < static_cast<int>(ys.size()) && ys[i] < ys[g] + L * 0.25; ++i) {
						if (Ok(w[i]) && w[i] <= wb * 1.35) {
							start = i;
							break;
						}
					}
				}
				const int justPast = std::min(static_cast<int>(ys.size()) - 1, g + std::max(2, static_cast<int>(ys.size() * 0.03)));
				start = start < 0 ? justPast : std::max(start, justPast);
			}
			if (ys[g] < y0 + L * 0.2) {  // the widest point down at the end: a pommel wider than the guard (the Nordic
			                              // dagger's hook), and the grip after it taken for where the blade starts. Past
			                              // the grip (round: as thick as it's wide; a blade is flat. Not elsewhere: an
			                              // Ebony blade is nearly as thick near its heel)
				const int n = static_cast<int>(ys.size());
				while (start + 1 < n && ys[start] < y0 + L * 0.45 && Ok(w[start]) && w[start] > 0) {
					const double th = Thickness(a_c, ys[start]);
					if (!(Ok(th) && th > w[start] * 0.7)) {
						break;
					}
					++start;
				}
			}
			{  // a second guard past the first: a leather-wrapped ricasso ending in langets (the Steel Greatsword). The edge
			   // starts past them, not on the leather
				const int n = static_cast<int>(ys.size());
				int       pk = -1;
				double    pw = 0.0;
				for (int i = start; i < n && ys[i] < ys[start] + L * 0.22; ++i) {
					if (Ok(w[i]) && w[i] > pw) {
						pw = w[i], pk = i;
					}
				}
				if (pk > start && Ok(w[start]) && pw > w[start] * 1.8) {
					for (int i = pk; i < n; ++i) {
						if (Ok(w[i]) && w[i] < pw * 0.6) {
							start = i;
							break;
						}
					}
				}
			}
			r.y0 = ys[start] + L * 0.01;
			r.y1 = y1 - L * 0.004;
			std::vector<double> lo, hi;
			Profile(a_c, r.y0, r.y1, lo, hi);
			r.zc = ZMiddle(a_c, r.y0);
			r.sign = { 1, -1 };
			r.x = { hi, lo };
			if (a_ne == 1) {
				r.sign.resize(1), r.x.resize(1);
			}
			r.ok = true;
			return r;
		}

		struct AxeInfo
		{
			double hx = 0.0;     // the haft's middle (x)
			double ratio = 0.0;  // how far the bit reaches over how long it is (past 3: the edge runs across the head)
		};

		Raw AxeEdges(const Cloud& a_c, bool a_single, AxeInfo& a_info)
		{
			Raw r;
			const double y0 = a_c.ymin(), y1 = a_c.ymax(), L = y1 - y0;
			const auto   ys = Linspace(y0, y1, 240);
			std::vector<double> lo(ys.size()), hi(ys.size()), w(ys.size()), mid(ys.size());
			for (std::size_t i = 0; i < ys.size(); ++i) {
				const auto s = Section(a_c, ys[i]);
				lo[i] = s.first, hi[i] = s.second, w[i] = hi[i] - lo[i], mid[i] = (lo[i] + hi[i]) / 2;
			}
			const double hw = Percentile(w, 25);
			if (!Ok(hw)) {
				return r;
			}
			std::vector<double> mids;
			for (std::size_t i = 0; i < ys.size(); ++i) {
				if (Ok(w[i]) && w[i] < hw * 1.5) {
					mids.push_back(mid[i]);
				}
			}
			const double hx = Median(mids);
			// the head: the continuous wide stretch round the widest point (a wrapped haft can be wide too)
			int k = 0;
			double kw = -1;
			for (std::size_t i = 0; i < ys.size(); ++i) {
				if (Ok(w[i]) && w[i] > kw) {
					kw = w[i], k = static_cast<int>(i);
				}
			}
			auto head = [&](int i) { return Ok(w[i]) && w[i] > hw * 2.5; };
			int  a0 = k, b0 = k;
			while (a0 > 0 && head(a0 - 1)) {
				--a0;
			}
			while (b0 + 1 < static_cast<int>(ys.size()) && head(b0 + 1)) {
				++b0;
			}
			double reachP = -1e30, reachN = -1e30;
			for (int i = a0; i <= b0; ++i) {
				if (Ok(hi[i])) {
					reachP = std::max(reachP, hi[i] - hx);
				}
				if (Ok(lo[i])) {
					reachN = std::max(reachN, hx - lo[i]);
				}
			}
			double spanLo[2]{ 1e30, 1e30 }, spanHi[2]{ -1e30, -1e30 };
			for (int sgI = 0; sgI < 2; ++sgI) {
				const int    sg = sgI ? -1 : 1;
				const double reach = sg > 0 ? reachP : reachN;
				for (int i = a0; i <= b0; ++i) {
					const double v = sg > 0 ? hi[i] : lo[i];
					if (Ok(v) && (v - hx) * sg > reach * 0.6) {
						spanLo[sgI] = std::min(spanLo[sgI], ys[i]);
						spanHi[sgI] = std::max(spanHi[sgI], ys[i]);
					}
				}
				if (spanLo[sgI] > spanHi[sgI]) {
					spanLo[sgI] = spanHi[sgI] = 0;
				}
			}
			const double blen[2]{ spanHi[0] - spanLo[0], spanHi[1] - spanLo[1] };
			const int    mainI = reachP * blen[0] >= reachN * blen[1] ? 0 : 1, other = 1 - mainI;
			const double reachM = mainI == 0 ? reachP : reachN, reachO = mainI == 0 ? reachN : reachP;
			std::vector<int> bits{ mainI };
			if (!a_single && reachO >= 0.8 * reachM && blen[other] >= 0.6 * blen[mainI]) {
				bits.push_back(other);
			}
			r.y0 = 1e30, r.y1 = -1e30;
			for (int b : bits) {
				r.y0 = std::min(r.y0, spanLo[b]), r.y1 = std::max(r.y1, spanHi[b]);
			}
			if (!(r.y1 > r.y0)) {
				return r;
			}
			std::vector<double> plo, phi;
			Profile(a_c, r.y0, r.y1, plo, phi);
			for (int b : bits) {
				r.sign.push_back(b == 0 ? 1 : -1);
				r.x.push_back(b == 0 ? phi : plo);
			}
			r.zc = ZMiddle(a_c, r.y0 - L * 0.02);
			a_info.hx = hx;
			double far = 0;
			for (int i = 0; i < kSamples; ++i) {
				far = std::max(far, (r.x[0][i] - hx) * r.sign[0]);
			}
			a_info.ratio = far / std::max(1e-9, r.y1 - r.y0);
			r.ok = true;
			return r;
		}

		// how thick the metal is just inside each side's outline, against the whole blade's thickness: an edge is thin,
		// a spine thick; and how jagged the side is (a spine is smooth)
		struct SideMetric
		{
			int    sign = 1;
			double thin = 0.0, kink = 0.0;
		};
		std::vector<SideMetric> Metrics(const Cloud& a_c, const Raw& a_r)
		{
			const auto yy = Linspace(a_r.y0, a_r.y1, kSamples);
			std::vector<double> width(kSamples);
			double maxW = 1e-6;
			for (int i = 0; i < kSamples; ++i) {
				const auto s = Section(a_c, yy[i]);
				width[i] = Ok(s.first) ? s.second - s.first : 0.0;
				maxW = std::max(maxW, width[i]);
			}
			double zlo = 1e30, zhi = -1e30;
			for (std::size_t i = 0; i < a_c.n(); ++i) {
				if (a_c.y[i] > a_r.y0 && a_c.y[i] < a_r.y1) {
					zlo = std::min(zlo, a_c.z[i]), zhi = std::max(zhi, a_c.z[i]);
				}
			}
			const double T = std::max(1e-9, zhi - zlo), dy = (yy.back() - yy.front()) / kSamples * 1.2;
			std::vector<SideMetric> out;
			for (std::size_t e = 0; e < a_r.x.size(); ++e) {
				const int sg = a_r.sign[e];
				std::vector<double> t;
				for (int i = 3; i < kSamples - 3; ++i) {
					const double band = std::max(width[i] * 0.10, 1e-3), x = a_r.x[e][i];
					double lo = 1e30, hi = -1e30;
					int    cnt = 0;
					for (std::size_t p = 0; p < a_c.n(); ++p) {
						const double d = (x - a_c.x[p]) * sg;
						if (std::abs(a_c.y[p] - yy[i]) < dy && d >= -1e-4 && d < band) {
							lo = std::min(lo, a_c.z[p]), hi = std::max(hi, a_c.z[p]), ++cnt;
						}
					}
					t.push_back(cnt >= 2 ? (hi - lo) / T : kNaN);
				}
				double jump = 0;
				for (int i = 1; i + 1 < kSamples; ++i) {
					jump = std::max(jump, std::abs(a_r.x[e][i + 1] - 2 * a_r.x[e][i] + a_r.x[e][i - 1]));
				}
				SideMetric m;
				m.sign = sg;
				m.thin = Ok(Median(t)) ? Median(t) : 0.0;
				m.kink = jump / maxW;
				out.push_back(m);
			}
			return out;
		}

		double Band(double a_v, double a_lo, double a_hi) { return Clamp(std::abs(a_v - a_lo) / std::max(std::abs(a_hi - a_lo), 1e-6), 0.0, 1.0); }

		void Canonical(const Mesh& a_m, double (&a_r)[3][3])
		{
			double lo[3]{ 1e30, 1e30, 1e30 }, hi[3]{ -1e30, -1e30, -1e30 };
			for (std::size_t i = 0; i < a_m.Count(); ++i) {
				for (int k = 0; k < 3; ++k) {
					lo[k] = std::min(lo[k], a_m.p[i * 3 + k]), hi[k] = std::max(hi[k], a_m.p[i * 3 + k]);
				}
			}
			int order[3]{ 0, 1, 2 };
			std::sort(order, order + 3, [&](int a, int b) { return hi[a] - lo[a] < hi[b] - lo[b]; });  // thin, mid, long
			const int zi = order[0], xi = order[1], yi = order[2];
			for (auto& row : a_r) {
				row[0] = row[1] = row[2] = 0;
			}
			a_r[0][xi] = 1, a_r[1][yi] = 1, a_r[2][zi] = 1;
			// keep it right-handed
			const double det = a_r[0][0] * (a_r[1][1] * a_r[2][2] - a_r[1][2] * a_r[2][1]) - a_r[0][1] * (a_r[1][0] * a_r[2][2] - a_r[1][2] * a_r[2][0]) +
			                   a_r[0][2] * (a_r[1][0] * a_r[2][1] - a_r[1][1] * a_r[2][0]);
			if (det < 0) {
				for (auto& v : a_r[0]) {
					v = -v;
				}
			}
		}
		void FlipXY(double (&a_r)[3][3])
		{
			for (int k = 0; k < 3; ++k) {
				a_r[0][k] = -a_r[0][k], a_r[1][k] = -a_r[1][k];
			}
		}
	}

	namespace
	{
		// Where the maker put blood on the edge is on the blade. When it starts well past where the edge was found to,
		// and the edge there is sharp, and what lies below it is blunt (a leather wrap, a collar, a long grip, a ricasso: a
		// replacer greatsword's leather between its guard and its langets), the blade starts where it stops being sharp,
		// walking down from the blood. Each on its own misleads (blood spills onto guards; some blades are modelled
		// blunt at the heel); together they agree only when the edge really ran onto the hilt
		template <class F>
		void BloodStart(const Cloud& a_c, const Mesh& a_m, const double (&a_r)[3][3], Raw& a_raw, F&& a_log)
		{
			if (a_m.blood.size() < 9 || !a_raw.ok) {
				return;
			}
			double b0 = std::numeric_limits<double>::infinity(), b1 = -b0;
			for (std::size_t i = 0; i + 2 < a_m.blood.size(); i += 3) {
				const double* p = &a_m.blood[i];
				const double  y = a_r[1][0] * p[0] + a_r[1][1] * p[1] + a_r[1][2] * p[2];
				b0 = std::min(b0, y), b1 = std::max(b1, y);
			}
			const double y0 = a_raw.y0, y1 = a_raw.y1;
			if (!(b0 > y0 + 0.02 / kUnit) || b0 >= y1 || b1 < y0 + (y1 - y0) * 0.6) {
				return;  // not well past it, or not a blade's worth of blood
			}
			const double wy0 = a_c.ymin(), wy1 = a_c.ymax(), L = wy1 - wy0;
			const auto   ys = Linspace(wy0 + L * 0.01, wy1 - L * 0.01, 160);
			const int    n = static_cast<int>(ys.size());
			auto         median = [](std::vector<double> v) {
                std::vector<double> ok;
                for (double x : v) {
                    if (Ok(x)) {
                        ok.push_back(x);
                    }
                }
                return ok.empty() ? kNaN : Median(ok);
			};
			std::vector<double> sh[2];
			for (int s = 0; s < 2; ++s) {
				sh[s].resize(n);
				for (int i = 0; i < n; ++i) {
					sh[s][i] = Sharpness(a_c, ys[i], s == 0 ? 1 : -1);
				}
			}
			auto bladeMedian = [&](int s, double from) {
				std::vector<double> v;
				for (int i = 0; i < n; ++i) {
					if (ys[i] > from && ys[i] < from + (y1 - from) * 0.6) {
						v.push_back(sh[s][i]);
					}
				}
				return median(v);
			};
			// walk down from the blood on each side that's an edge (a spine isn't sharp anywhere)
			double nw = std::numeric_limits<double>::infinity();
			for (int s = 0; s < 2; ++s) {
				const double bm = bladeMedian(s, b0);
				if (!(bm < 1.5)) {
					continue;
				}
				const double thr = std::max(1.2, 2.5 * bm);
				int          i = static_cast<int>(std::lower_bound(ys.begin(), ys.end(), b0) - ys.begin());
				i = std::min(i, n - 1);
				int last = i, miss = 0;
				while (i > 0 && ys[i - 1] >= y0) {
					--i;
					if (!Ok(sh[s][i]) || sh[s][i] > thr) {
						if (++miss > 1) {
							break;
						}
					} else {
						last = i, miss = 0;
					}
				}
				nw = std::min(nw, ys[last]);
			}
			if (!(nw > y0 + 0.01 / kUnit) || !std::isfinite(nw)) {
				return;
			}
			// and what's below it is blunt, on every side that's an edge
			int sides = 0;
			for (int s = 0; s < 2; ++s) {
				const double bm = bladeMedian(s, nw);
				if (!(bm < 1.5)) {
					continue;
				}
				std::vector<double> up;
				for (int i = 0; i < n; ++i) {
					if (ys[i] >= (y0 + nw) / 2 && ys[i] < nw) {
						up.push_back(sh[s][i]);
					}
				}
				const double um = median(up);
				if (!(um >= std::max(1.8, 3.0 * bm))) {
					return;
				}
				++sides;
			}
			if (!sides) {
				return;
			}
			std::vector<double> lo, hi;
			Profile(a_c, nw, y1, lo, hi);
			a_raw.y0 = nw;
			a_raw.x = { hi, lo };
			a_raw.zc = ZMiddle(a_c, nw);
			a_log("the edge ran onto the hilt: it starts where the blade is sharp, " + std::to_string(static_cast<int>((nw - y0) * kUnit * 100)) + " cm further up (where its blood starts)");
		}
	}

	void Frame::Apply(const double* a_in, double* a_out) const
	{
		for (int r = 0; r < 3; ++r) {
			a_out[r] = scale * (m[r][0] * a_in[0] + m[r][1] * a_in[1] + m[r][2] * a_in[2]);
		}
	}

	BladeShape DetectBlade(const Mesh& a_mesh, Kind a_kind, Frame& a_frame, std::string* a_log)
	{
		BladeShape out;
		out.kind = a_kind;
		out.ideal = IdealAngle(a_kind);
		auto log = [&](const std::string& a_s) { if (a_log) { *a_log += a_s + "\n"; } };
		if (a_mesh.Count() < 8 || a_mesh.tri.size() < 9) {
			log("too few vertices to read");
			out.decision = "skip";
			return out;
		}
		double R[3][3];
		Canonical(a_mesh, R);
		Cloud c = Transform(a_mesh, R);
		const bool axe = a_kind == Kind::WarAxe || a_kind == Kind::Battleaxe;
		{
			const double y0 = c.ymin(), y1 = c.ymax(), L = y1 - y0;
			const auto   ys = Linspace(y0 + L * 0.01, y1 - L * 0.01, 120);
			std::vector<double> w(ys.size());
			for (std::size_t i = 0; i < ys.size(); ++i) {
				const auto s = Section(c, ys[i]);
				w[i] = s.second - s.first;
			}
			if (axe) {
				const double hw = Percentile(w, 25);
				double sy = 0;
				int    n = 0;
				for (std::size_t i = 0; i < ys.size(); ++i) {
					if (Ok(w[i]) && w[i] > hw * 2.5) {
						sy += ys[i], ++n;
					}
				}
				if (n < 3) {
					log("axe: no head wider than its haft");
					out.decision = "skip";
					return out;
				}
				if (sy / n < (y0 + y1) / 2) {  // the head toward +y
					FlipXY(R);
				}
			} else {
				int    g = 0;
				double gw = -1;
				for (std::size_t i = 0; i < ys.size(); ++i) {
					if (Ok(w[i]) && w[i] > gw) {
						gw = w[i], g = static_cast<int>(i);
					}
				}
				if (ys[g] > (y0 + y1) / 2) {  // the guard at the top: turn it so the tip is +y
					FlipXY(R);
				}
			}
			c = Transform(a_mesh, R);
		}

		Raw         r;
		AxeInfo     ai;
		std::string decision = "double";
		double      conf = 1.0;
		if (axe) {
			r = AxeEdges(c, false, ai);
			if (!r.ok) {
				out.decision = "skip";
				log("axe: couldn't find its bit");
				return out;
			}
			if (ai.ratio > 3.0) {
				decision = "skip", conf = Band(ai.ratio, 3.0, 4.5);
				log("axe: its edge runs across the head, not along it");
			} else {
				decision = "axe", conf = ai.ratio <= 1.3 ? 1.0 : 0.35;
			}
		} else {
			Raw both = BladeEdges(c, 2);
			BloodStart(c, a_mesh, R, both, log);
			auto m = Metrics(c, both);
			if (m.size() == 2) {
				const SideMetric& a = m[0].thin >= m[1].thin ? m[0] : m[1];  // the thicker side: maybe a spine
				const SideMetric& b = m[0].thin >= m[1].thin ? m[1] : m[0];
				if (a.thin >= 0.5 && a.kink < 0.15 && b.thin < 0.2) {
					decision = "single", conf = std::min(Band(a.thin, 0.5, 0.6), Band(a.kink, 0.15, 0.08));
					if (conf < 0.6) {
						decision = "double";
						log("one side looks like a spine, but not surely: both edges");
					}
				} else if (a.thin >= 0.33 && a.kink < 0.15) {
					decision = "double", conf = 0.4;
				} else {
					conf = a.thin < 0.33 ? 1.0 : Band(a.kink, 0.15, 0.3);
				}
				r = both;
				if (decision == "single") {  // keep the thin side: that's the edge
					const int keep = m[0].thin <= m[1].thin ? 0 : 1;
					r.sign = { both.sign[keep] };
					r.x = { both.x[keep] };
				}
			} else {
				r = both;
			}
		}
		out.decision = decision;
		out.conf = conf;
		a_frame.scale = kUnit;
		for (int i = 0; i < 3; ++i) {
			for (int k = 0; k < 3; ++k) {
				a_frame.m[i][k] = R[i][k];
			}
		}
		if (decision == "skip") {
			return out;
		}
		out.y0 = r.y0 * kUnit, out.y1 = r.y1 * kUnit, out.zc = r.zc * kUnit;
		for (std::size_t e = 0; e < r.x.size(); ++e) {
			BladeShape::Edge ed;
			ed.sign = r.sign[e];
			for (int i = 0; i < kSamples; ++i) {
				ed.x[i] = r.x[e][i] * kUnit;
			}
			out.edges.push_back(ed);
		}
		if (a_log) {
			*a_log += "edges " + std::to_string(out.edges.size()) + " (" + decision + ", sure " + std::to_string(static_cast<int>(conf * 100)) + "%), " +
			          std::to_string(static_cast<int>((out.y1 - out.y0) * 100)) + " cm long\n";
		}
		return out;
	}

	BluntShape DetectBlunt(const Mesh& a_mesh, Kind a_kind, Frame& a_frame, std::string* a_log)
	{
		BluntShape out;
		out.mace = a_kind == Kind::Mace;
		const std::size_t n = a_mesh.Count();
		if (n < 8) {
			return out;
		}
		// Skyrim's weapons run along +y, the head up
		double lo = 1e30, hi = -1e30;
		for (std::size_t i = 0; i < n; ++i) {
			lo = std::min(lo, a_mesh.p[i * 3 + 1]), hi = std::max(hi, a_mesh.p[i * 3 + 1]);
		}
		const double L = hi - lo;
		std::vector<double> mx, mz;
		for (std::size_t i = 0; i < n; ++i) {
			const double t = a_mesh.p[i * 3 + 1];
			if (t > lo + 0.2 * L && t < lo + 0.6 * L) {
				mx.push_back(a_mesh.p[i * 3]), mz.push_back(a_mesh.p[i * 3 + 2]);
			}
		}
		if (mx.size() < 3) {
			for (std::size_t i = 0; i < n; ++i) {
				if (a_mesh.p[i * 3 + 1] < lo + 0.8 * L) {
					mx.push_back(a_mesh.p[i * 3]), mz.push_back(a_mesh.p[i * 3 + 2]);
				}
			}
		}
		const double hcx = Median(mx), hcz = Median(mz);
		std::vector<double> r(n), t(n);
		std::vector<double> rmid;
		for (std::size_t i = 0; i < n; ++i) {
			t[i] = a_mesh.p[i * 3 + 1] - lo;
			r[i] = std::hypot(a_mesh.p[i * 3] - hcx, a_mesh.p[i * 3 + 2] - hcz);
			if (t[i] > 0.2 * L && t[i] < 0.6 * L) {
				rmid.push_back(r[i]);
			}
		}
		const double haftR = std::max(rmid.empty() ? 1.0 : Percentile(rmid, 75), 1.0);
		double       hy0 = 1e30, hy1 = -1e30;
		for (std::size_t i = 0; i < n; ++i) {
			if (t[i] > 0.45 * L && r[i] > haftR * 1.8) {
				hy0 = std::min(hy0, t[i]);
			}
			hy1 = std::max(hy1, t[i]);
		}
		if (hy0 > hy1) {
			hy0 = 0.7 * L;
		}
		// the head's long way, across: its principal horizontal direction
		double sxx = 0, sxz = 0, szz = 0, cx = 0, cz = 0;
		int    hn = 0;
		for (std::size_t i = 0; i < n; ++i) {
			if (t[i] >= hy0 - 0.5) {
				cx += a_mesh.p[i * 3] - hcx, cz += a_mesh.p[i * 3 + 2] - hcz, ++hn;
			}
		}
		cx /= std::max(1, hn), cz /= std::max(1, hn);
		for (std::size_t i = 0; i < n; ++i) {
			if (t[i] >= hy0 - 0.5) {
				const double dx = a_mesh.p[i * 3] - hcx - cx, dz = a_mesh.p[i * 3 + 2] - hcz - cz;
				sxx += dx * dx, sxz += dx * dz, szz += dz * dz;
			}
		}
		const double ang = 0.5 * std::atan2(2 * sxz, sxx - szz), ca = std::cos(ang), sa = std::sin(ang);
		// frame: x = (ca, 0, sa), y = up, z = x cross y... keep right-handed: z = (-sa, 0, ca)
		double R[3][3]{ { ca, 0, sa }, { 0, 1, 0 }, { -sa, 0, ca } };
		std::vector<double> qx(n), qy(n), qz(n);
		for (std::size_t i = 0; i < n; ++i) {
			const double px = a_mesh.p[i * 3] - hcx, pz = a_mesh.p[i * 3 + 2] - hcz;
			qx[i] = (R[0][0] * px + R[0][2] * pz) * kUnit;
			qy[i] = t[i] * kUnit;
			qz[i] = (R[2][0] * px + R[2][2] * pz) * kUnit;
		}
		const double HY0 = hy0 * kUnit;
		std::vector<std::size_t> head;
		for (std::size_t i = 0; i < n; ++i) {
			if (qy[i] >= HY0 - 0.007) {
				head.push_back(i);
			}
		}
		if (!out.mace) {
			// a warhammer: its two ends along x, a broad face or a tapering spike
			for (int sg : { 1, -1 }) {
				double ext = -1e30;
				for (auto i : head) {
					ext = std::max(ext, qx[i] * sg);
				}
				double by = 0, bz = 0, ylo = 1e30, yhi = -1e30, zlo = 1e30, zhi = -1e30, sy = 1e30, sY = -1e30, sz = 1e30, sZ = -1e30;
				int    bn = 0, sn = 0;
				for (auto i : head) {
					if (qx[i] * sg > ext - 0.012) {
						by += qy[i], bz += qz[i], ++bn, ylo = std::min(ylo, qy[i]), yhi = std::max(yhi, qy[i]), zlo = std::min(zlo, qz[i]), zhi = std::max(zhi, qz[i]);
					}
					if (qx[i] * sg > ext * 0.82) {
						++sn, sy = std::min(sy, qy[i]), sY = std::max(sY, qy[i]), sz = std::min(sz, qz[i]), sZ = std::max(sZ, qz[i]);
					}
				}
				const double area = sn > 2 ? (sY - sy) * (sZ - sz) : 0.0;
				BluntShape::Face f;
				f.p[0] = ext * sg, f.p[1] = bn ? by / bn : HY0, f.p[2] = bn ? bz / bn : 0;
				f.n[0] = sg;
				f.size = std::max(yhi - ylo, zhi - zlo);
				f.type = area > 1.2e-3 ? "face" : "point";  // a face is still broad just behind its end; a spike tapers
				if (f.type == "point") {
					// a spike (a blade, a pick): how long it runs back to the head, and how steeply it tapers. It's
					// sharpened laid on its side at that angle, as an edge is, not pressed square as a face
					double len = 0.0, base = 0.0;
					for (double d = 0.01; d <= 0.25; d += 0.005) {
						double y0 = 1e30, y1 = -1e30, z0 = 1e30, z1 = -1e30;
						int    c = 0;
						for (auto i : head) {
							if (std::abs(qx[i] * sg - (ext - d)) < 0.004) {
								y0 = std::min(y0, qy[i]), y1 = std::max(y1, qy[i]), z0 = std::min(z0, qz[i]), z1 = std::max(z1, qz[i]), ++c;
							}
						}
						if (c < 2) {
							continue;
						}
						const double w = std::max(y1 - y0, z1 - z0);
						if (w > 0.05) {
							len = d, base = std::min(w, 0.06);
							break;
						}
					}
					if (len <= 0.0) {
						len = 0.08, base = 0.03;
					}
					f.length = std::clamp(len, 0.03, 0.2);
					const double th = std::clamp(std::atan(base * 0.5 / f.length) * 57.29577951308232, 6.0, 25.0);
					// ground on its two sides, as a blade's two bevels: each side's flank, halfway along, laid flat to the
					// stone. Held with its side to the stone (the spike along the stone's rim), tipped by its taper
					// halfway along: where the metal is there (a pick curves), else between its tip and its root
					const double xm = ext - f.length * 0.5;
					double       my0 = 1e30, my1 = -1e30, mz0 = 1e30, mz1 = -1e30;
					int          mc = 0;
					for (auto i : head) {
						if (std::abs(qx[i] * sg - xm) < 0.015) {
							my0 = std::min(my0, qy[i]), my1 = std::max(my1, qy[i]), mz0 = std::min(mz0, qz[i]), mz1 = std::max(mz1, qz[i]), ++mc;
						}
					}
					for (int s : { 1, -1 }) {
						BluntShape::Face k;
						k.type = "spike";
						k.length = f.length;
						k.p[0] = xm * sg;
						k.p[1] = mc >= 3 ? (my0 + my1) * 0.5 : f.p[1];
						k.p[2] = mc >= 3 ? (mz0 + mz1) * 0.5 + s * std::max((mz1 - mz0) * 0.5, 0.006) : f.p[2] + s * base * 0.25;
						k.n[2] = s;
						k.angle = -s * sg * th;  // the tilt that lays this flank flat (the head held with dir +1; times dir)
						k.size = f.length;
						out.faces.push_back(k);
					}
					continue;
				}
				out.faces.push_back(f);
			}
			std::stable_sort(out.faces.begin(), out.faces.end(), [](const auto& a, const auto& b) { return a.type == "face" && b.type != "face"; });  // (a spike's two sides stay together)
		} else {
			// a mace: one flange per arm, at the arm's tip (peaks of the head's outline round the haft)
			constexpr int NB = 72;
			std::vector<int>    bin(head.size());
			std::vector<double> prof(NB, 0.0);
			for (std::size_t k = 0; k < head.size(); ++k) {
				const auto i = head[k];
				const double a = std::atan2(qz[i], qx[i]);
				bin[k] = (static_cast<int>((a + 3.14159265358979) / (2 * 3.14159265358979) * NB) % NB + NB) % NB;
				prof[bin[k]] = std::max(prof[bin[k]], std::hypot(qx[i], qz[i]));
			}
			std::vector<double> sm(NB);
			for (int k = 0; k < NB; ++k) {
				sm[k] = std::max({ prof[(k + NB - 1) % NB], prof[k], prof[(k + 1) % NB] });
			}
			const double top = *std::max_element(sm.begin(), sm.end()), med = Median(sm);
			std::vector<int> pk;
			for (int k = 0; k < NB; ++k) {
				bool peak = true;
				for (int j = -6; j <= 6; ++j) {
					peak = peak && sm[k] >= sm[(k + j + NB) % NB];
				}
				if (peak && sm[k] > 0.72 * top && sm[k] > med * 1.08) {
					pk.push_back(k);
				}
			}
			std::sort(pk.begin(), pk.end(), [&](int a, int b) { return sm[a] > sm[b]; });
			std::vector<int> keep;
			for (int k : pk) {
				bool far = true;
				for (int j : keep) {
					const int d = std::abs(k - j);
					far = far && std::min(d, NB - d) > 6;
				}
				if (far) {
					keep.push_back(k);
				}
			}
			std::sort(keep.begin(), keep.end());
			for (int k : keep) {
				double best = -1, tx = 0, ty = 0, tz = 0;
				for (std::size_t m = 0; m < head.size(); ++m) {
					const int d = std::abs(bin[m] - k);
					if (std::min(d, NB - d) <= 1) {
						const auto i = head[m];
						const double rr = std::hypot(qx[i], qz[i]);
						if (rr > best) {
							best = rr, tx = qx[i], ty = qy[i], tz = qz[i];
						}
					}
				}
				double by = 0, ylo = 1e30, yhi = -1e30;
				int    bn = 0;
				for (std::size_t m = 0; m < head.size(); ++m) {
					const int d = std::abs(bin[m] - k);
					const auto i = head[m];
					if (std::min(d, NB - d) <= 1 && std::hypot(qx[i], qz[i]) > best - 0.012) {
						by += qy[i], ++bn, ylo = std::min(ylo, qy[i]), yhi = std::max(yhi, qy[i]);
					}
				}
				BluntShape::Face f;
				const double a = std::atan2(tz, tx);
				f.p[0] = tx, f.p[1] = bn ? by / bn : ty, f.p[2] = tz;
				f.n[0] = std::cos(a), f.n[2] = std::sin(a);
				f.size = bn ? yhi - ylo : 0.0;
				f.type = "flange";
				out.faces.push_back(f);
			}
		}
		out.hy0 = HY0, out.hy1 = hy1 * kUnit, out.haftR = haftR * kUnit;
		out.origin[0] = hcx, out.origin[1] = lo, out.origin[2] = hcz;
		// the frame: head frame (metres) = scale * R * (model - haft middle); the plugin keeps the offset itself
		a_frame.scale = kUnit;
		for (int i = 0; i < 3; ++i) {
			for (int k = 0; k < 3; ++k) {
				a_frame.m[i][k] = R[i][k];
			}
		}
		if (a_log) {
			*a_log += std::string(out.mace ? "mace: " : "warhammer: ") + std::to_string(out.faces.size()) + " faces\n";
		}
		return out;
	}

	// ------------------------------------------------------------------ made-up meshes to try the finders on
	namespace
	{
		// a prism through levels: each level a y and a ring of (x, z) points (same count)
		void Loft(Mesh& a_m, const std::vector<std::pair<double, std::vector<std::pair<double, double>>>>& a_levels)
		{
			const int base = static_cast<int>(a_m.Count()), k = static_cast<int>(a_levels[0].second.size());
			for (const auto& [y, ring] : a_levels) {
				for (const auto& [x, z] : ring) {
					a_m.p.insert(a_m.p.end(), { x, y, z });
				}
			}
			for (int l = 0; l + 1 < static_cast<int>(a_levels.size()); ++l) {
				for (int j = 0; j < k; ++j) {
					const int a = base + l * k + j, b = base + l * k + (j + 1) % k, c = a + k, d = b + k;
					a_m.tri.insert(a_m.tri.end(), { a, b, c, b, d, c });
				}
			}
		}
		std::vector<std::pair<double, double>> Diamond(double a_w, double a_t) { return { { a_w, 0 }, { 0, a_t }, { -a_w, 0 }, { 0, -a_t } }; }
		std::vector<std::pair<double, double>> Box(double a_w, double a_t) { return { { a_w, a_t }, { -a_w, a_t }, { -a_w, -a_t }, { a_w, -a_t } }; }
	}

	bool DetectSelfTest()
	{
		bool ok = true;
		{  // a sword: handle, guard, a long diamond blade (game units, along +y)
			Mesh m;
			Loft(m, { { 0, Box(1.5, 1.5) }, { 12, Box(1.5, 1.5) } });
			Loft(m, { { 12, Box(9, 1.8) }, { 14, Box(9, 1.8) } });
			Loft(m, { { 14, Diamond(3, 0.6) }, { 40, Diamond(2.8, 0.55) }, { 60, Diamond(1.6, 0.4) }, { 64, Diamond(0.05, 0.05) } });
			Frame      f;
			std::string log;
			const auto s = DetectBlade(m, Kind::Sword, f, &log);
			ok = ok && s.edges.size() == 2 && s.y0 > 13.5 * kUnit && s.y1 < 64.5 * kUnit && s.decision == "double";
		}
		{  // a war axe: a haft and a wide head near the top, flat
			Mesh m;
			Loft(m, { { 0, Box(1, 1) }, { 40, Box(1, 1) } });
			Loft(m, { { 32, Box(1, 1) }, { 33, { { 1, 0.8 }, { -1, 0.8 }, { -1, -0.8 }, { 10, -0.2 } } }, { 39, { { 1, 0.8 }, { -1, 0.8 }, { -1, -0.8 }, { 11, -0.2 } } }, { 40, Box(1, 1) } });
			Frame      f;
			std::string log;
			const auto s = DetectBlade(m, Kind::WarAxe, f, &log);
			ok = ok && !s.edges.empty() && s.decision == "axe";
		}
		{  // a mace: four flanges round the top of a haft
			Mesh m;
			Loft(m, { { 0, Box(1, 1) }, { 40, Box(1, 1) } });
			for (int k = 0; k < 4; ++k) {
				const double a = k * 3.14159265 / 2, c = std::cos(a), s = std::sin(a);
				Loft(m, { { 32, { { c * 1, s * 1 }, { c * 5 - s * 0.3, s * 5 + c * 0.3 }, { c * 5 + s * 0.3, s * 5 - c * 0.3 } } },
							{ 40, { { c * 1, s * 1 }, { c * 5 - s * 0.3, s * 5 + c * 0.3 }, { c * 5 + s * 0.3, s * 5 - c * 0.3 } } } });
			}
			Frame f;
			const auto h = DetectBlunt(m, Kind::Mace, f);
			ok = ok && h.faces.size() == 4;
		}
		return ok;
	}
}
