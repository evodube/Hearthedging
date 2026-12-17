// Hearthedging - sharpen by hand at Skyrim's grindstone.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
//
// Restringing a bow or a crossbow: the preview's, as it plays there. Take the old string off (some fight back: frayed
// ones shed, stuck ones need wiggling free, rotten ones snap), hook the new one on and flex the limbs to seat it, set
// the brace height against the gauge by twisting the string, wax it, and serve its middle.
//
// The work is in the preview's own world (metres, y up; the grindstone's stone over the origin) and drawn in the lab's
// (game units, z up). The bow is the game's own mesh, bent on its own bones; the strings, the stand, the gauge, the
// wax and the thread are made here.
//
// Included inside Grind.cpp's anonymous namespace: it shares its interface, its job and its result.

namespace bow
{
	using V = Vec3;
	constexpr double kS = he::kUnit;  // metres per game unit
	constexpr int    kCN = 28;        // the cord's segments
	constexpr int    kWaxN = 32;
	constexpr int    kServeN = 16, kTurns = 3;
	constexpr double kPitch = 0.0029, kTau = 0.0008, kServeR = 0.12, kBowLift = 0.42;
	const V          kBowPos{ 0.55, 0.0, 1.3 };

	double Rnd01() { return Rnd(0.0, 1.0); }
	double SStep(double a_a, double a_b, double a_x) { return Smooth(a_a, a_b, a_x); }
	V      VLerp(const V& a, const V& b, double t) { return a + (b - a) * t; }
	double Dist(const V& a, const V& b) { return (a - b).Length(); }
	V      SetLen(const V& a_v, double a_l) { return a_v.Normalized() * a_l; }

	// ---------------------------------------------------------------- the preview's world and the lab's
	V    ToLab(const V& w) { return { w.x / kS, 97.07 - w.z / kS, w.y / kS }; }
	V    DirLab(const V& d) { return { d.x, -d.z, d.y }; }
	V    FromLab(const V& l) { return { l.x * kS, l.z * kS, (97.07 - l.y) * kS }; }
	// the mesh's own axes (z up) to the preview's (y up): a quarter turn about x
	const Quat kQC{ 0.70710678118654752, -0.70710678118654752, 0.0, 0.0 };
	const Quat kQA{ 0.70710678118654752, 0.70710678118654752, 0.0, 0.0 };  // the preview's to the lab's

	struct Xf  // a turn and a place
	{
		Quat q;
		V    p;
		V    Apply(const V& v) const { return q.Rotate(v) + p; }
		V    Unapply(const V& v) const { return q.InverseRotate(v - p); }
		Xf   operator*(const Xf& b) const { return { q * b.q, p + q.Rotate(b.p) }; }
	};
	Quat QAxis(const V& a_ax, double a_a)
	{
		const V      n = a_ax.Normalized();
		const double s = std::sin(a_a * 0.5);
		return { std::cos(a_a * 0.5), n.x * s, n.y * s, n.z * s };
	}
	Quat QFromUnit(const V& a_from, const V& a_to)  // three's setFromUnitVectors
	{
		double r = a_from.Dot(a_to) + 1.0;
		Quat   q;
		if (r < 1e-6) {
			r = 0;
			q = std::abs(a_from.x) > std::abs(a_from.z) ? Quat{ r, -a_from.y, a_from.x, 0 } : Quat{ r, 0, -a_from.z, a_from.y };
		} else {
			const V c = a_from.Cross(a_to);
			q = { r, c.x, c.y, c.z };
		}
		q.Normalize();
		return q;
	}
	Quat QBasis(const V& a_x, const V& a_y, const V& a_z)  // three's makeBasis: the columns
	{
		return ToQuat(M3::Cols(a_x, a_y, a_z));
	}

	// ---------------------------------------------------------------- a curve through points (three's CatmullRomCurve3,
	// centripetal), measured along its length as three measures it
	struct Curve
	{
		std::vector<V>              pts;
		mutable std::vector<double> lens;
		explicit Curve(std::vector<V> a_p) :
			pts(std::move(a_p)) {}
		V Point(double t) const
		{
			const int l = static_cast<int>(pts.size());
			if (l == 0) {
				return {};
			}
			if (l == 1) {
				return pts[0];
			}
			const double p = (l - 1) * t;
			int          ip = static_cast<int>(std::floor(p));
			double       w = p - ip;
			if (w == 0 && ip == l - 1) {
				ip = l - 2;
				w = 1;
			}
			ip = std::clamp(ip, 0, l - 2);
			const V p0 = ip > 0 ? pts[ip - 1] : pts[0] * 2.0 - pts[1];
			const V p1 = pts[ip], p2 = pts[ip + 1];
			const V p3 = ip + 2 < l ? pts[ip + 2] : pts[l - 1] * 2.0 - pts[l - 2];
			double  dt0 = std::pow((p1 - p0).LengthSq(), 0.25), dt1 = std::pow((p2 - p1).LengthSq(), 0.25), dt2 = std::pow((p3 - p2).LengthSq(), 0.25);
			if (dt1 < 1e-4) {
				dt1 = 1.0;
			}
			if (dt0 < 1e-4) {
				dt0 = dt1;
			}
			if (dt2 < 1e-4) {
				dt2 = dt1;
			}
			auto one = [&](double x0, double x1, double x2, double x3) {
				double t1 = (x1 - x0) / dt0 - (x2 - x0) / (dt0 + dt1) + (x2 - x1) / dt1;
				double t2 = (x2 - x1) / dt1 - (x3 - x1) / (dt1 + dt2) + (x3 - x2) / dt2;
				t1 *= dt1, t2 *= dt1;
				const double c0 = x1, c1 = t1, c2 = -3 * x1 + 3 * x2 - 2 * t1 - t2, c3 = 2 * x1 - 2 * x2 + t1 + t2;
				return c0 + c1 * w + c2 * w * w + c3 * w * w * w;
			};
			return { one(p0.x, p1.x, p2.x, p3.x), one(p0.y, p1.y, p2.y, p3.y), one(p0.z, p1.z, p2.z, p3.z) };
		}
		void Lengths() const
		{
			if (!lens.empty()) {
				return;
			}
			lens.resize(201);
			V last = Point(0);
			lens[0] = 0;
			for (int i = 1; i <= 200; ++i) {
				const V c = Point(i / 200.0);
				lens[i] = lens[i - 1] + Dist(c, last);
				last = c;
			}
		}
		double Length() const
		{
			Lengths();
			return lens.back();
		}
		double UtoT(double u) const
		{
			Lengths();
			const int    il = static_cast<int>(lens.size());
			const double target = u * lens.back();
			int          lo = 0, hi = il - 1, i = 0;
			while (lo <= hi) {
				i = lo + (hi - lo) / 2;
				const double c = lens[i] - target;
				if (c < 0) {
					lo = i + 1;
				} else if (c > 0) {
					hi = i - 1;
				} else {
					hi = i;
					break;
				}
			}
			i = std::max(0, hi);
			if (i >= il - 1 || lens[i] == target) {
				return std::min(1.0, static_cast<double>(i) / (il - 1));
			}
			const double seg = lens[i + 1] - lens[i];
			return (i + (seg > 0 ? (target - lens[i]) / seg : 0.0)) / (il - 1);
		}
		V              PointAt(double u) const { return Point(UtoT(u)); }
		std::vector<V> Spaced(int n) const
		{
			std::vector<V> out;
			for (int d = 0; d <= n; ++d) {
				out.push_back(PointAt(static_cast<double>(d) / n));
			}
			return out;
		}
		V Tangent(double t) const
		{
			const double t1 = std::max(0.0, t - 1e-4), t2 = std::min(1.0, t + 1e-4);
			return (Point(t2) - Point(t1)).Normalized();
		}
		V TangentAt(double u) const { return Tangent(UtoT(u)); }
	};

	// ---------------------------------------------------------------- the bow
	struct Bone
	{
		std::string name;
		int         parent = -1;
		V           p;
		Quat        q0, q;
	};
	struct Data
	{
		std::vector<Bone>                 bones;
		std::vector<Xf>                   W;  // each bone in the world, as posed
		std::vector<std::pair<int, Quat>> unbrace;
		int                               nockLo = -1, nockUp = -1;
		double                            strLen = 1.0, h0 = 0.1, deck = 0.0, minY = 0.0;
		bool                              xb = false;
		bool                              tipOff = false;
		V                                 tipLo, tipUp;  // the string's ends, in their nock bones' frames
		std::vector<V>                    verts;         // bind, in the holder's frame
		std::vector<int>                  dom;
		std::vector<int>                  stringBones;
		Xf                                root, holder;
		std::vector<V>                    tNif;  // each bone's bind place in the mesh's own space (game units)
		std::vector<Quat>                 qNif;
	};
	Data BW;
	bool g_ready = false;  // read in and set up

	int Bi(const char* a_n)
	{
		for (std::size_t i = 0; i < BW.bones.size(); ++i) {
			if (_stricmp(BW.bones[i].name.c_str(), a_n) == 0) {
				return static_cast<int>(i);
			}
		}
		return -1;
	}
	int BiHas(const char* a_part)
	{
		for (std::size_t i = 0; i < BW.bones.size(); ++i) {
			std::string n = BW.bones[i].name;
			if (n.find(a_part) != std::string::npos) {
				return static_cast<int>(i);
			}
		}
		return -1;
	}

	void UpdateW()
	{
		const std::size_t n = BW.bones.size();
		BW.W.assign(n, {});
		std::vector<int> done(n, 0);
		const Xf         base = BW.root * BW.holder;
		std::function<void(int)> go = [&](int i) {
			if (done[i]) {
				return;
			}
			const auto& b = BW.bones[i];
			Xf          par = base;
			if (b.parent >= 0 && b.parent != i) {
				go(b.parent);
				par = BW.W[b.parent];
			}
			BW.W[i] = par * Xf{ b.q, b.p };
			done[i] = 1;
		};
		for (std::size_t i = 0; i < n; ++i) {
			go(static_cast<int>(i));
		}
	}

	// b: 0 unstrung (the limbs relaxed), 1 braced (the game's own strung shape), more: bent further
	void PoseBow(double a_b)
	{
		for (auto& b : BW.bones) {
			b.q = b.q0;
		}
		for (const auto& [i, d] : BW.unbrace) {
			const double ang = 2.0 * std::acos(std::clamp(d.w, -1.0, 1.0));
			V            ax{ d.x, d.y, d.z };
			if (ax.Length() < 1e-9) {
				continue;
			}
			ax = ax.Normalized();
			BW.bones[i].q = BW.bones[i].q0 * QAxis(ax, ang * (1.0 - a_b));
		}
		UpdateW();
	}

	V Wp(int a_i) { return a_i >= 0 && a_i < static_cast<int>(BW.W.size()) ? BW.W[a_i].p : V{}; }
	V Wp(const char* a_n) { return Wp(Bi(a_n)); }

	// ---------------------------------------------------------------- the state (the preview's BS)
	enum class St
	{
		Remove,
		Brace,
		Height,
		Wax,
		Serve
	};
	enum class Ph
	{
		R1,
		R2,
		R3,
		F1,
		F2
	};
	enum class Flaw
	{
		Clean,
		Frayed,
		Stuck,
		Rotten
	};
	struct Circ
	{
		std::optional<double> cx, cy, a;
		double                w = 0;
	};
	struct Serve
	{
		double                wraps = 0;
		int                   gaps = 0, dir = 0;
		std::optional<double> a, cx, cy;
		double                w = 0, rub = 0;
		int                   laid[kServeN]{};  // 0 not laid, 1 tight, 2 gapped
		bool                  done = false;
	};
	struct State
	{
		int                   n0 = 14;
		std::optional<double> tw;
		Circ                  circ;
		Flaw                  flaw = Flaw::Clean;
		int                   wig = 0;
		Ph                    ph = Ph::R1;
		double                bv = 0;
		int                   grab = -1;
		St                    stage = St::Remove;
		bool                  old = true;
		double                dropT = -1;
		double                b = 1, slipT = 0, strain = 0;
		std::optional<double> bT = 1.0;
		int                   slips = 0;
		bool                  seated = false, locked = false, done = false;
		double                hErr = 0;
		std::optional<double> hErrSet;
		double                settle = 0, vib = 0, vibT = 0;
		bool                  twisted = false;  // the brace height: twisted at least once (it only sets itself after)
		double                wax[kWaxN]{};
		double                waxV = 0.5, waxLast = 0.5, waxVel = 0, waxSp = 0;
		std::optional<double> waxPrev, waxCnt;
		bool                  rubbing = false;
		double                base = 1.0;
		bool                  waitRelease = false, heldRaw = false, prevP = false;
		std::optional<V>      hand, handS, handLast;
		std::optional<V>      ringAt;
		double                ringR = 0, ringHot = 0;
		bool                  snapped = false;
		std::optional<double> wx;
		double                wTrav = 0;
		int                   wDir = 0;
		bool                  hook1 = false;
		double                hookU = 0;
		V                     hook0;
		bool                  recatch = false, caught = false, over = false;
		double                seatT = 0;
		std::optional<V>      laneA, laneB;
		double                span0 = 0;
		double                drift = 0, driftT = 0;
		std::string           slipWhy;
		std::optional<double> bStrung;
		double                strungT = 0;
		bool                  gAdjust = false, gGrab = false;
		std::optional<V>      gPos;
		double                twisting = 0;
		std::optional<double> toServe;
		std::optional<Serve>  serve;
		double                toShoot = 0;
		double                creakS = 0, rumT = 0;
		std::optional<std::pair<V, V>> camLock;
	};
	State BS;

	// the cord: a simulated string (verlet) with weight, swing and drape. Each loop is on a nock, in your hand, being
	// tugged, or free
	enum class At
	{
		None,
		Nock,
		Tug,
		Hand
	};
	struct End
	{
		At               at = At::None;
		V                p;
		std::optional<V> from;
	};
	struct Cord
	{
		std::array<V, kCN + 1> p, q;
		double                 seg = 0;
		bool                   old = false;
		End                    e0, eN;
		int                    broken = -1;
		double                 calm = 0, t = 0;
		End&                   end(int E) { return E == 0 ? e0 : eN; }
		const End&             end(int E) const { return E == 0 ? e0 : eN; }
	};
	std::optional<Cord> cord, spare;

	// the world's camera, as it was last placed (the preview's)
	struct Cam
	{
		V      pos, look;   // eased toward the view
		V      eye, at;     // as placed this frame (breathing, shaking)
		V      f, r, u;
		double th = 0.344, aspect = 16.0 / 9.0;
	} CAM;
	double g_shakeB = 0.0, g_simT = 0.0;
	bool   g_running = false;  // the preview's G.running

	void CamBasis()
	{
		CAM.f = (CAM.at - CAM.eye).Normalized();
		CAM.r = CAM.f.Cross({ 0, 1, 0 }).Normalized();
		CAM.u = CAM.r.Cross(CAM.f);
		float W = 1920, H = 1080;
		Overlay::ScreenSize(W, H);
		CAM.aspect = W / std::max(1.0f, H);
		const double fov = CAM.aspect < 1 ? 52.0 : 38.0;
		CAM.th = std::tan(fov / std::clamp(static_cast<double>(Config::Get().zoom), 0.5, 2.0) * kDeg * 0.5);
	}
	// the preview's screen: 0..1 across and down
	std::pair<double, double> W2S(const V& v)
	{
		const V      d = v - CAM.eye;
		const double z = std::max(1e-6, d.Dot(CAM.f));
		const double x = d.Dot(CAM.r) / (z * CAM.th * CAM.aspect), y = d.Dot(CAM.u) / (z * CAM.th);
		return { (x + 1) / 2, (1 - y) / 2 };
	}
	V    RayDir(double a_mx, double a_my) { return (CAM.f + CAM.r * ((a_mx * 2 - 1) * CAM.th * CAM.aspect) + CAM.u * ((1 - a_my * 2) * CAM.th)).Normalized(); }
	bool RayPlane(const V& a_n, const V& a_p, V& a_out)
	{
		const V      d = RayDir(g_mx, g_my);
		const double den = d.Dot(a_n);
		if (std::abs(den) < 1e-9) {
			return false;
		}
		const double t = (a_p - CAM.eye).Dot(a_n) / den;
		if (t < 0) {
			return false;
		}
		a_out = CAM.eye + d * t;
		return true;
	}
	double CamDist(const V& p) { return Dist(CAM.eye, p); }

	// ---------------------------------------------------------------- the sounds and the controller's rumble
	void Play(const char* a_path, double a_v, double a_rate = 1.0) { GameSound::Play(a_path, static_cast<float>(kPV * a_v), static_cast<float>(a_rate)); }
	void TickS(double a_f = 1.0, double a_v = 1.0) { Audio::Play({ "tick_0", static_cast<float>(kPV * a_v), static_cast<float>(a_f) }); }
	void Thrum(double a_v = 1.0) { Audio::Play({ "thrum_0", static_cast<float>(kPV * a_v) }); }
	void Rumble(double a_s, double a_w, double a_ms) { Overlay::Rumble(static_cast<float>(a_s), static_cast<float>(a_w), static_cast<float>(a_ms)); }
	void Loops(double a_cr, double a_crRate, double a_rub, double a_rubRate)
	{
		GameSound::Loop("creak", GameSound::kCreak, static_cast<float>(kPV * a_cr), static_cast<float>(a_crRate));
		GameSound::Loop("rub", GameSound::kGrind, static_cast<float>(kPV * a_rub), static_cast<float>(a_rubRate));
		GameSound::Loop("grind", GameSound::kGrind, 0.0f);
		GameSound::Loop("pedal", GameSound::kPedal, 0.0f);
	}

	// ---------------------------------------------------------------- the bow's shape
	V g_lo, g_up;  // the nocks (the preview's _lo, _up)
	void Nocks()
	{
		if (BW.tipOff) {
			g_lo = BW.W[BW.nockLo].Apply(BW.tipLo);
			g_up = BW.W[BW.nockUp].Apply(BW.tipUp);
		} else {
			g_lo = Wp(BW.nockLo);
			g_up = Wp(BW.nockUp);
		}
	}
	V NockAt(int E)
	{
		Nocks();
		return E == 0 ? g_lo : g_up;
	}
	V GripPoint() { return BW.xb ? (Wp("CrossBowBone_L01") + Wp("CrossBowBone_R01")) * 0.5 : Wp("Bow_MidBone"); }
	double BraceHeight()
	{
		Nocks();
		const V g = GripPoint(), d = (g_up - g_lo).Normalized();
		V       v = g - g_lo;
		v -= d * v.Dot(d);
		return v.Length();
	}
	std::vector<V> Spine()
	{
		static const std::array<const char*, 6> kBow{ "Bow_StringBone1", "Bow_LoBone2", "Bow_LoBone1", "Bow_UpBone1", "Bow_UpBone2", "Bow_StringBone2" };
		static const std::array<const char*, 6> kXb{ "StringL", "CrossBowBone_L02", "CrossBowBone_L01", "CrossBowBone_R01", "CrossBowBone_R02", "StringR" };
		std::vector<V>                          pts;
		for (const char* n : BW.xb ? kXb : kBow) {
			if (const int i = Bi(n); i >= 0) {
				pts.push_back(BW.W[i].p);
			}
		}
		if (pts.size() < 2) {
			Nocks();
			pts = { g_lo, g_up };
		}
		return Curve(pts).Spaced(60);
	}
	struct Ends
	{
		V lo, top;
	};
	Ends StringEnds()
	{
		Nocks();
		return { g_lo, g_up };
	}
	V StringMid()
	{
		Nocks();
		V m = VLerp(g_lo, g_up, 0.5);
		if (BW.deck > 0) {
			m += BW.root.q.Rotate({ 0, 0, 1 }) * BW.deck;
		}
		return m;
	}
	V TipOut(const std::vector<V>& sp, int E)
	{
		const std::size_t n = sp.size();
		return E == kCN ? (sp[n - 1] - sp[n - 4]).Normalized() : (sp[0] - sp[3]).Normalized();
	}
	struct SpTan
	{
		int i;
		V   dir;
	};
	SpTan SpineTangent(const std::vector<V>& sp, const V& p)
	{
		int    bi = 0;
		double bd = 1e30;
		for (std::size_t i = 0; i < sp.size(); ++i) {
			const double d = Dist(sp[i], p);
			if (d < bd) {
				bd = d;
				bi = static_cast<int>(i);
			}
		}
		const V a = sp[std::max(0, bi - 2)], b = sp[std::min(static_cast<int>(sp.size()) - 1, bi + 2)];
		return { bi, (b - a).Normalized() };
	}
	// a string shorter than its slack length runs straight; a slack one lies along the bow on the string side
	std::vector<V> DrapePts(const V& lo, const V& top, const std::vector<V>& sp, int n = 24)
	{
		const double L = BW.strLen, slack = Clamp((L - Dist(lo, top)) / (0.22 * L), 0, 1), w = SStep(0, 1, slack);
		std::vector<V> pts;
		std::function<V(double)> Q;
		if (w > 0.001) {
			const int iL = std::max(2, SpineTangent(sp, top).i);
			auto      S = [&sp, iL](double k) {
                const double f = k * iL;
                const int    a = static_cast<int>(std::floor(f)), b = std::min(a + 1, static_cast<int>(sp.size()) - 1);
                return VLerp(sp[a], sp[b], f - a);
			};
			const V s0 = S(0), s1 = S(1), ax = (top - lo).Normalized();
			V       side = VLerp(lo, top, 0.5) - S(0.5);
			side -= ax * side.Dot(ax);
			if (side.LengthSq() < 1e-8) {
				side = { 0, 0, 1 };
			}
			side = side.Normalized();
			Q = [=](double k) { return S(k) + (lo - s0) * (1 - k) + (top - s1) * k + side * (0.011 * std::sin(kPi * k)); };
		}
		for (int i = 0; i <= n; ++i) {
			const double k = static_cast<double>(i) / n;
			V            p = VLerp(lo, top, k);
			if (Q) {
				p = VLerp(p, Q(k), w);
			}
			pts.push_back(p);
		}
		return pts;
	}

	// the stand's two hoops are centred this far below the grip's bone (on its arm)
	constexpr double kHoopDrop = 0.035;
	// the brace gauge: a T-shaped rule held against the grip; the string should just touch the notch at its end
	struct GFrame
	{
		V g, v, d, face;
	};
	GFrame GaugeFrame()
	{
		Nocks();
		GFrame  F;
		F.g = GripPoint();
		F.d = (g_up - g_lo).Normalized();
		F.v = g_lo - F.g;
		F.v = (F.v - F.d * F.v.Dot(F.d)).Normalized();
		F.face = F.v.Cross(F.d).Normalized();
		if (F.face.Dot(CAM.eye - F.g) < 0) {
			F.face = -F.face;
		}
		F.g += F.face * (BW.xb ? BW.deck + 0.002 : 0.016);
		if (!BW.xb) {  // level with the middle of the stand's two hoops (3.5 cm below the grip's bone), slid along the bow:
		               // the brace height (to the string, square across) is the same anywhere along it
			F.g -= F.d * (kHoopDrop / std::max(0.3, F.d.y));
		}
		return F;
	}
	V GaugeHome() { return GaugeFrame().g; }
	V BraceTouch()
	{
		const auto F = GaugeFrame();
		return F.g + F.v * BW.h0;
	}
	V GaugeRest()
	{
		const auto F = GaugeFrame();
		return F.g + F.d * (BW.xb ? 0.1 : -0.13) + F.face * 0.01;
	}

	// ---------------------------------------------------------------- the cord
	double Leff() { return BW.strLen * (1 + kTau * (BS.n0 - BS.tw.value_or(BS.n0))); }  // twists shorten it

	Cord MakeCord(bool a_old, const V& a, const V& b)
	{
		Cord c;
		for (int i = 0; i <= kCN; ++i) {
			c.p[i] = VLerp(a, b, static_cast<double>(i) / kCN);
		}
		c.q = c.p;
		c.seg = (a_old ? BW.strLen : Leff()) / kCN;
		c.old = a_old;
		c.e0.at = c.eN.at = a_old ? At::Nock : At::None;
		return c;
	}

	std::optional<V> PinOf(const Cord& c, int E)
	{
		const auto& e = c.end(E);
		switch (e.at) {
		case At::Nock:
			return NockAt(E);
		case At::Tug:
			return e.p;
		case At::Hand:
			{
				V h = BS.handS ? *BS.handS : BS.hand ? *BS.hand : V{};
				if (e.from) {
					const double Lw = Leff();
					if (Dist(h, *e.from) > Lw) {
						h = *e.from + SetLen(h - *e.from, Lw);
					}
				}
				return h;
			}
		default:
			return std::nullopt;
		}
	}

	void StepCord(Cord& c, double dt, const std::vector<V>* sp)
	{
		if (c.calm > 0) {
			c.calm -= dt;
		}
		const double g = 9.8 * dt * dt, damp = std::pow(c.calm > 0 ? 0.0005 : BW.xb ? 0.006 : 0.04, dt), R2 = 0.014;
		const auto   pA = PinOf(c, 0), pB = PinOf(c, kCN);
		for (int i = 0; i <= kCN; ++i) {
			const V v = (c.p[i] - c.q[i]) * damp;
			c.q[i] = c.p[i];
			c.p[i] += v;
			c.p[i].y -= g;
		}
		for (int it = 0; it < 14; ++it) {
			if (pA) {
				c.p[0] = *pA;
			}
			if (pB) {
				c.p[kCN] = *pB;
			}
			for (int i = 0; i < kCN; ++i) {
				if (c.broken == i) {
					continue;
				}
				V&           a = c.p[i];
				V&           b = c.p[i + 1];
				const V      d = b - a;
				const double l = std::max(1e-6, d.Length()), k = (l - c.seg) / l;
				const double wa = (i == 0 && pA) ? 0 : 1, wb = (i + 1 == kCN && pB) ? 0 : 1, w = wa + wb;
				if (w == 0) {
					continue;
				}
				a += d * (k * wa / w);
				b -= d * (k * wb / w);
			}
			for (int i = 0; i < kCN - 1; ++i) {  // stiff waxed cord: it bends, but it doesn't flop
				if (c.broken == i || c.broken == i + 1) {
					continue;
				}
				V&           a = c.p[i];
				V&           b = c.p[i + 2];
				const V      d = b - a;
				const double l = std::max(1e-6, d.Length());
				if (l < c.seg * 1.96) {
					const double k = (l - c.seg * 1.96) / l * (BW.xb ? 0.6 : 0.4);
					a += d * k;
					b -= d * k;
				}
			}
		}
		if (pA) {
			c.p[0] = *pA;
		}
		if (pB) {
			c.p[kCN] = *pB;
		}
		if (pA && pB && c.broken < 0 && Dist(*pA, *pB) > c.seg * kCN * 0.995) {  // pulled taut: a straight line, not a spring
			for (int i = 0; i <= kCN; ++i) {
				c.p[i] = VLerp(*pA, *pB, static_cast<double>(i) / kCN);
				c.q[i] = c.p[i];
			}
			return;
		}
		for (int i = 0; i <= kCN; ++i) {
			V& p = c.p[i];
			if ((i == 0 && pA) || (i == kCN && pB)) {
				continue;
			}
			if (sp && !(c.e0.at == At::Nock && c.eN.at == At::Nock)) {  // drapes over the wood, not through it
				for (std::size_t j = 0; j < sp->size(); j += 2) {
					const V      d = p - (*sp)[j];
					const double l = d.Length();
					if (l < R2 && l > 1e-6) {
						p += d * ((R2 - l) / l);
					}
				}
			}
			if (p.y < 0.004) {  // rests on the floor
				p.y = 0.004;
				c.q[i].x = Lerp(c.q[i].x, p.x, 0.5);
				c.q[i].z = Lerp(c.q[i].z, p.z, 0.5);
			}
		}
	}

	double SpanAt(int k1, int k2, double b)
	{
		PoseBow(b);
		const double d = Dist(NockAt(k1), NockAt(k2));
		PoseBow(BS.b);
		return d;
	}
	double SpanB(int k1, int k2, double target)  // how far the limbs must bend so the tips are this far apart
	{
		double a = 0, c = 1.12;
		for (int i = 0; i < 16; ++i) {
			const double m = (a + c) / 2;
			PoseBow(m);
			if (Dist(NockAt(k1), NockAt(k2)) > target) {
				a = m;
			} else {
				c = m;
			}
		}
		PoseBow(BS.b);
		return (a + c) / 2;
	}

	struct Which
	{
		int off1, off2, on1, on2;
	};
	Which EndsWhich()  // which loop comes off first, and which goes on first
	{
		if (!BW.xb) {
			return { kCN, 0, 0, kCN };  // bow: top off first, then bottom; bottom on first, then top
		}
		Nocks();
		const bool loLeft = (g_lo - g_up).Dot(CAM.r) < 0;
		const int  L = loLeft ? 0 : kCN, R = loLeft ? kCN : 0;
		return { R, L, L, R };  // crossbow: right off first; left on first
	}

	V HandPoint()  // the cursor, carried into the scene on the plane of the string
	{
		Nocks();
		const V d = (g_up - g_lo).Normalized();
		V       n = CAM.f - d * CAM.f.Dot(d);
		n = n.Normalized();
		V out;
		if (RayPlane(n, g_lo, out)) {
			BS.handLast = out;
		}
		return BS.handLast ? *BS.handLast : g_lo;
	}

	// circling with the cursor: the centre follows your own hand, so any steady circle counts. The signed turn this
	// step (radians; clockwise on the screen is positive)
	double CircStep(Circ& c, double dt, bool press, double cx, double cy)
	{
		const double asp = CAM.aspect;
		if (!c.cx || !press) {
			c.cx = Lerp(c.cx.value_or(cx * asp), cx * asp, press ? 0 : 0.2);
			c.cy = Lerp(c.cy.value_or(cy), cy, press ? 0 : 0.2);
		} else {
			const double k = 1 - std::exp(-dt / 0.7);
			c.cx = Lerp(*c.cx, g_mx * asp, k);
			c.cy = Lerp(*c.cy, g_my, k);
		}
		const double dx = g_mx * asp - *c.cx, dy = g_my - *c.cy, rad = std::hypot(dx, dy), a = std::atan2(dy, dx);
		double       d = 0;
		if (press && rad > 0.02) {
			if (c.a) {
				d = a - *c.a;
				if (d > kPi) {
					d -= 2 * kPi;
				}
				if (d < -kPi) {
					d += 2 * kPi;
				}
				if (rad < 0.03 || std::abs(d) > 1.0) {
					d = 0;
				}
			}
			c.a = a;
			c.w = Lerp(c.w, std::abs(d) / dt / (2 * kPi), 1 - std::exp(-dt * 6));
		} else {
			c.a.reset();
			c.w = Lerp(c.w, 0, 1 - std::exp(-dt * 4));
		}
		return d;
	}

	// ---------------------------------------------------------------- fibres shed by a frayed string, crumbs of wax
	struct Bit
	{
		V      p, v;
		double life = 0;
	};
	std::vector<Bit> g_fibres, g_crumbs;
	void Shed(const V& p, int n, double sp = 0.3)
	{
		for (int k = 0; k < n; ++k) {
			if (g_fibres.size() >= 80) {
				g_fibres.erase(g_fibres.begin());
			}
			g_fibres.push_back({ p + V{ Rnd(-0.01, 0.01), Rnd(-0.01, 0.01), Rnd(-0.01, 0.01) }, { Rnd(-sp, sp), Rnd(0, sp), Rnd(-sp, sp) }, 2.5 });
		}
	}
	void StepBits(std::vector<Bit>& a_bits, double dt, double a_grav, double a_drag, double a_floor)
	{
		for (auto& b : a_bits) {
			if (b.life <= 0) {
				continue;
			}
			b.life -= dt;
			b.v.y -= a_grav * dt;
			if (a_drag > 0) {
				b.v *= std::exp(-dt * a_drag);
			}
			b.p += b.v * dt;
			if (b.p.y < a_floor) {
				b.p.y = a_floor;
				b.v = {};
			}
		}
		a_bits.erase(std::remove_if(a_bits.begin(), a_bits.end(), [](const Bit& b) { return b.life <= 0; }), a_bits.end());
	}

	// ---------------------------------------------------------------- setting it up from the game's mesh
	bool LEG();
	int  Skill() { return std::max(0, TierOf(g_job.h1)); }
	bool LEG() { return Skill() >= 5; }

	void FreshBow()
	{
		cord.reset();
		spare.reset();
		BS = State{};
		BS.n0 = 14 + static_cast<int>(std::floor(Rnd01() * 8));
		const double q = Rnd01();
		BS.flaw = q < 0.3 ? Flaw::Clean : q < 0.55 ? Flaw::Frayed : q < 0.8 ? Flaw::Stuck : Flaw::Rotten;
		BS.base = BW.xb ? 1.25 : 1.0;
		g_running = true;
		g_fibres.clear();
		g_crumbs.clear();
	}

	// From the mesh: its bones in the preview's world, how its limbs relax unstrung, where its string is tied
	bool Build(const Scene::SkinInfo& a_s, std::string& a_why)
	{
		BW = Data{};
		BW.xb = g_job.kind == he::Kind::Crossbow;
		const std::size_t n = a_s.names.size();
		for (std::size_t i = 0; i < n; ++i) {
			Bone b;
			b.name = a_s.names[i];
			b.parent = a_s.parent[i];
			b.p = kQC.Rotate(a_s.t[i]) * kS;
			b.q0 = kQC * a_s.q[i] * kQC.Conjugate();
			b.q = b.q0;
			BW.bones.push_back(b);
		}
		// each bone in the mesh's own space (game units), for the unstrung shape
		BW.tNif.assign(n, {});
		BW.qNif.assign(n, {});
		{
			std::vector<int>         done(n, 0);
			std::function<void(int)> go = [&](int i) {
				if (done[i]) {
					return;
				}
				const int pr = a_s.parent[i];
				if (pr >= 0 && pr != static_cast<int>(i)) {
					go(pr);
					BW.qNif[i] = BW.qNif[pr] * a_s.q[i];
					BW.tNif[i] = BW.tNif[pr] + BW.qNif[pr].Rotate(a_s.t[i]);
				} else {
					BW.qNif[i] = a_s.q[i];
					BW.tNif[i] = a_s.t[i];
				}
				done[i] = 1;
			};
			for (std::size_t i = 0; i < n; ++i) {
				go(static_cast<int>(i));
			}
		}
		auto rotZ = [](const V& v, double th) { return V{ v.x * std::cos(th) - v.y * std::sin(th), v.x * std::sin(th) + v.y * std::cos(th), v.z }; };
		auto limbQ = [&](int limb, double th) {
			// the limb's own turn (in its frame), carried into the preview's axes
			const Quat ql = BW.qNif[limb].Conjugate() * QAxis({ 0, 0, 1 }, th) * BW.qNif[limb];
			return kQC * ql * kQC.Conjugate();
		};
		if (!BW.xb) {
			const int lo = BiHas("StringBone1"), up = BiHas("StringBone2"), mid = BiHas("MidBone");
			if (lo < 0 || up < 0 || mid < 0) {
				a_why = "its bones aren't a bow's (no Bow_StringBone1/2, Bow_MidBone)";
				return false;
			}
			const V      nlo = BW.tNif[lo], nup = BW.tNif[up], m = BW.tNif[mid];
			const double sx = ((nlo + nup) * 0.5 - m).x;
			const double sside = sx > 0 ? 1.0 : sx < 0 ? -1.0 : -1.0;
			for (const auto& [limb, tipn, a] : { std::tuple{ "Bow_UpBone1", up, 0.16 }, std::tuple{ "Bow_UpBone2", up, 0.10 }, std::tuple{ "Bow_LoBone1", lo, 0.16 }, std::tuple{ "Bow_LoBone2", lo, 0.10 } }) {
				const int li = Bi(limb);
				if (li < 0) {
					continue;
				}
				const V      piv = BW.tNif[li], tip = BW.tNif[tipn];
				const double th = ((rotZ(tip - piv, a) - (tip - piv)).x * -sside > 0) ? a : -a;  // the tip away from the string
				BW.unbrace.push_back({ li, limbQ(li, th) });
			}
			BW.nockLo = lo;
			BW.nockUp = up;
			BW.strLen = Dist(nup, nlo) * kS;
		} else {
			const int L = Bi("StringL"), R = Bi("StringR");
			if (L < 0 || R < 0 || Bi("CrossBowBone_L01") < 0 || Bi("CrossBowBone_R01") < 0) {
				a_why = "its bones aren't a crossbow's (no StringL/R, CrossBowBone_L01/R01)";
				return false;
			}
			const V nl = BW.tNif[L], nr = BW.tNif[R];
			for (const auto& [limb, a] : { std::pair{ "CrossBowBone_R01", 0.10 }, std::pair{ "CrossBowBone_R02", 0.07 }, std::pair{ "CrossBowBone_L01", 0.10 }, std::pair{ "CrossBowBone_L02", 0.07 } }) {
				const int li = Bi(limb);
				if (li < 0) {
					continue;
				}
				const bool right = std::string(limb).find("_R") != std::string::npos;
				const V    other = right ? nl : nr, tipn = right ? nr : nl, piv = BW.tNif[li];
				auto       grow = [&](double th) { return Dist(piv + rotZ(tipn - piv, th), other); };
				const double th = grow(a) > grow(-a) ? a : -a;  // relax the prod: the tips spread apart
				BW.unbrace.push_back({ li, limbQ(li, th) });
			}
			BW.nockLo = L;
			BW.nockUp = R;
			BW.strLen = Dist(nr, nl) * kS;
		}
		for (std::size_t i = 0; i < n; ++i) {
			std::string nm = BW.bones[i].name;
			std::transform(nm.begin(), nm.end(), nm.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			if (nm.find("string") != std::string::npos) {
				BW.stringBones.push_back(static_cast<int>(i));
			}
		}
		for (const auto& v : a_s.verts) {
			BW.verts.push_back(kQC.Rotate(v) * kS);
		}
		BW.dom = a_s.dom;
		// the bow stands in the open in front of the grindstone, on a post; a crossbow on its butt, its deck toward you
		BW.root = { QAxis({ 0, 1, 0 }, 0.3), kBowPos };
		BW.holder = { QAxis({ 1, 0, 0 }, kPi / 2), {} };
		double lo = 1e30;
		for (const auto& v : BW.verts) {
			lo = std::min(lo, -v.z);
		}
		if (BW.xb) {
			BW.holder.q = BW.holder.q * QAxis({ 0, 0, 1 }, kPi);
		}
		BW.minY = lo;
		BW.root.p.y = BW.xb ? 1.0 : -lo + kBowLift;
		PoseBow(1);
		BW.tipOff = false;
		if (!BW.xb) {  // the string tied to the real tips of the limbs: the middle of the last few centimetres of wood
			const V lo2 = Wp(BW.nockLo), up = Wp(BW.nockUp), ax = (up - lo2).Normalized();
			const Xf  hw = BW.root * BW.holder;
			double    mn = 1e30, mx = -1e30;
			std::vector<std::pair<V, double>> pts;
			for (const auto& v : BW.verts) {
				const V w = hw.Apply(v);
				const double t = (w - lo2).Dot(ax);
				pts.push_back({ w, t });
				mn = std::min(mn, t);
				mx = std::max(mx, t);
			}
			auto tip = [&](double from, double to, V& out) {
				V   c;
				int k = 0;
				for (const auto& [p, t] : pts) {
					if (t >= from && t <= to) {
						c += p;
						++k;
					}
				}
				if (!k) {
					return false;
				}
				out = c * (1.0 / k);
				return true;
			};
			V tLo, tUp;
			if (tip(mn, mn + 0.035, tLo) && tip(mx - 0.035, mx, tUp)) {
				BW.tipOff = true;
				BW.tipLo = BW.W[BW.nockLo].Unapply(tLo);
				BW.tipUp = BW.W[BW.nockUp].Unapply(tUp);
				BW.strLen = Dist(tLo, tUp);
			}
		}
		BW.h0 = BraceHeight();
		BW.deck = 0;
		if (BW.xb) {  // how far the deck's top stands proud of the string line, at the middle: the string rides over it
			const V loL = BW.holder.Unapply(BW.root.Unapply(Wp(BW.nockLo)));
			double  top = 1e30;
			for (const auto& v : BW.verts) {
				if (std::abs(v.x) < 0.04 && std::abs(v.z - loL.z) < 0.02) {
					top = std::min(top, v.y);
				}
			}
			if (top < 1e29) {
				BW.deck = std::max(0.0, loL.y - top) + 0.003;
			}
		}
		if (BW.strLen < 0.05 || BW.h0 < 0.005) {
			a_why = fmt::format("its string couldn't be found (length {:.3f} m, brace {:.3f} m)", BW.strLen, BW.h0);
			return false;
		}
		spdlog::info("{}: {} bones, string {:.3f} m, brace height {:.3f} m{}, {} limb(s) relax unstrung", g_job.name, n, BW.strLen, BW.h0,
			BW.xb ? fmt::format(", deck {:.3f} m", BW.deck) : std::string(), BW.unbrace.size());
		FreshBow();
		return true;
	}

	// ---------------------------------------------------------------- the stages
	void Pluck()
	{
		if (!BS.seated) {
			return;
		}
		BS.vib = 1;
		BS.vibT = 0;
		Play(GameSound::kTwang, 0.7, BS.base * (0.9 + 0.5 * Clamp(BS.b - 0.9, -0.2, 0.4)));
	}
	void Twist(int a_dir, bool a_fine)
	{
		if (BS.stage != St::Height || !BS.gAdjust) {  // the gauge goes against the grip first, by your hand: twisting doesn't put it there
			return;
		}
		BS.twisted = true;
		BS.tw = Clamp(BS.tw.value_or(BS.n0) + a_dir * (a_fine ? 0.25 : 1.0), 0, BS.n0 + 12);
		BS.bT = SpanB(0, kCN, Leff());
		TickS(a_dir > 0 ? 0.8 : 0.6, 0.5);
	}
	void LockTune()  // set the brace height
	{
		if (BS.stage != St::Height || !BS.gAdjust) {  // (not before the gauge is against the grip)
			return;
		}
		BS.hErrSet = std::abs(BS.hErr);
		BS.locked = true;
		BS.stage = St::Wax;
		BS.waitRelease = true;
		Pluck();
		Play(GameSound::kBowDraw, 0.5);
	}
	void Seat()
	{
		BS.seated = true;
		BS.strungT = 0;
		BS.waitRelease = true;
		Play(GameSound::kNock, 0.9);
		Thrum(1);
		Play(GameSound::kTwang, 0.35, 0.6 * BS.base);
		Rumble(0.8, 0.6, 260);
		BS.vib = 0.6;
		BS.vibT = 0;
	}
	void StartServe()
	{
		BS.stage = St::Serve;
		BS.waitRelease = true;
		BS.serve = Serve{};
		Play(GameSound::kTake, 0.4, 1.3);
	}
	void Finish();

	void ServeStep(double dt, bool press, bool held)
	{
		auto&      sv = *BS.serve;
		const auto mid = W2S(StringMid());
		const double cx = mid.first, cy = mid.second, asp = CAM.aspect;
		// the centre of your circling follows your own hand (starting at the string), so any steady circle counts
		if (!sv.cx || !press) {
			sv.cx = Lerp(sv.cx.value_or(cx * asp), cx * asp, press ? 0 : 0.2);
			sv.cy = Lerp(sv.cy.value_or(cy), cy, press ? 0 : 0.2);
		} else {
			const double k = 1 - std::exp(-dt / 0.7);
			sv.cx = Lerp(*sv.cx, g_mx * asp, k);
			sv.cy = Lerp(*sv.cy, g_my, k);
		}
		const double dx = g_mx * asp - *sv.cx, dy = g_my - *sv.cy, rad = std::hypot(dx, dy), a = std::atan2(dy, dx);
		if (press && rad > 0.02) {
			if (sv.a) {
				double d = a - *sv.a;
				if (d > kPi) {
					d -= 2 * kPi;
				}
				if (d < -kPi) {
					d += 2 * kPi;
				}
				if (!sv.dir && std::abs(d) > 0.05) {
					sv.dir = d > 0 ? 1 : -1;
				}
				const double fwd = rad > 0.03 && std::abs(d) < 1.0 ? std::abs(d) : 0;  // either way round winds it on
				const int    before = static_cast<int>(std::floor(sv.wraps));
				sv.wraps = Clamp(sv.wraps + fwd / kPi, 0, kServeN);  // a wrap every half circle
				const int after = static_cast<int>(std::floor(sv.wraps));
				if (after > before) {
					const bool gap = sv.w > (LEG() ? 2.0 : 2.4);
					sv.laid[after - 1] = gap ? 2 : 1;
					if (gap) {
						++sv.gaps;
					}
					TickS(gap ? 0.55 : 0.9, 0.9);
					Rumble(0, gap ? 0.3 : 0.12, 30);
				} else if (after < before) {
					if (sv.laid[before - 1] == 2) {
						--sv.gaps;
					}
					sv.laid[before - 1] = 0;
				}
				sv.rub = Clamp(std::abs(d) / dt * 0.03, 0, 0.4);
			}
			sv.a = a;
		} else {
			sv.a.reset();
			sv.rub = 0;
			sv.w = Lerp(sv.w, 0, 1 - std::exp(-dt * 4));
		}
		if (sv.wraps >= kServeN && !sv.done) {
			sv.done = true;
			Play(GameSound::kNock, 0.5, 1.4);
			Thrum(0.5);
			Rumble(0.3, 0.4, 120);
			BS.toShoot = 0.8;
		}
		if (sv.done) {
			BS.toShoot -= dt;
			if (BS.toShoot <= 0 && !held && g_running) {
				Finish();
			}
		}
	}

	void BowStep(double dt)
	{
		if (!g_running) {
			Loops(0, 1, 0, 1);
			return;
		}
		const bool held = g_lmb;
		if (BS.waitRelease && !held) {
			BS.waitRelease = false;  // each step waits for you to let go before the next one takes input
		}
		const bool press = held && !BS.waitRelease;
		BS.heldRaw = held;
		BS.vibT += dt;
		BS.vib *= std::exp(-dt * 1.6);
		BS.slipT = std::max(0.0, BS.slipT - dt);
		if (BS.dropT >= 0) {
			BS.dropT += dt;
		}
		double creak = 0, crRate = 1, rub = 0;
		if (BS.stage == St::Brace && BS.seated) {  // strung: let it ring and settle; brace height once you've let go
			BS.strungT += dt;
			BS.b = Lerp(BS.b, BS.bStrung.value_or(1.0), 1 - std::exp(-dt * 6));
			if (!held) {
				BS.stage = St::Height;
				const double dir = Rnd01() < 0.5 ? -1 : 1;
				BS.tw = BS.n0 + dir * (4 + Rnd01() * 4);  // a new string never sits quite right
				BS.bT = SpanB(0, kCN, Leff());
				BS.b = *BS.bT;
				// and never so nearly right that it would set itself: well outside what counts as close enough
				for (int k = 0; k < 16; ++k) {
					PoseBow(BS.b);
					if (std::abs((BraceHeight() - BW.h0) / BW.h0) > 0.1) {
						break;
					}
					BS.tw = Clamp(*BS.tw + dir, 0, BS.n0 + 12);
					BS.bT = SpanB(0, kCN, Leff());
					BS.b = *BS.bT;
				}
				PoseBow(BS.b);
				BS.twisted = false;
				BS.settle = 0;
				BS.gAdjust = false;
				BS.circ = {};
			}
		} else if (BS.stage == St::Remove || BS.stage == St::Brace) {
			// all by hand: the cursor is your hand. Hold the left button on a loop to grab it; pull it out of its
			// nock's ring and it's off; bring a loop into a ring and it's on
			PoseBow(BS.b);
			const auto sp = Spine();
			const auto E = EndsWhich();
			const V    h = HandPoint();
			BS.hand = h;
			BS.handS = BS.handS ? VLerp(*BS.handS, h, 1 - std::exp(-dt * (BW.xb ? 10 : 16))) : h;
			const bool started = press && !BS.prevP;
			BS.prevP = press;
			if (!press) {
				BS.grab = -1;
			}
			auto       nearP = [&](const V& p) { return Dist(h, p) < CamDist(p) * 0.035; };
			double     bT = BS.stage == St::Remove && BS.ph == Ph::R1 ? 1 : 0;
			if (!cord && BS.ph == Ph::R1) {
				cord = MakeCord(true, NockAt(0), NockAt(kCN));
			}
			BS.ringAt.reset();
			BS.ringR = 0;
			BS.ringHot = 0;
			if (BS.ph == Ph::R1) {  // the old string's first loop. Some fight back
				const int    k = E.off1;
				const V      nk = NockAt(k);
				const double D = CamDist(nk) * (BS.flaw == Flaw::Frayed ? 0.02 : 0.024);
				if (started && nearP(nk)) {
					BS.grab = k;
					Play(GameSound::kNock, 0.25, 1.9);
					Rumble(0.1, 0.25, 50);
				}
				double tug = BS.grab == k ? Dist(h, nk) : 0;
				if (BS.flaw == Flaw::Stuck && BS.grab == k) {  // jammed in the nock: wiggle it side to side to work it loose
					const double ddx = g_mx - BS.wx.value_or(g_mx);
					BS.wx = g_mx;
					BS.wTrav += std::abs(ddx);
					const int sg = ddx > 0 ? 1 : ddx < 0 ? -1 : 0;
					if (ddx != 0 && sg != BS.wDir) {
						if (BS.wTrav > 0.012 && BS.wDir) {
							++BS.wig;
							TickS(0.6, 0.8);
							Play(GameSound::kCreak, 0.25, 1.4);
							Rumble(0.3, 0.2, 60);
						}
						BS.wDir = sg;
						BS.wTrav = 0;
					}
					if (BS.wig < 4) {
						tug = std::min(tug, D * 0.9);
					}
				}
				if (BS.grab == k) {
					cord->end(k) = { At::Tug, VLerp(nk, h, BS.flaw == Flaw::Stuck && BS.wig < 4 ? 0.2 : 0.45) };
				} else {
					cord->end(k) = { At::Nock };
				}
				bT = 1 + 0.16 * Clamp(tug / D, 0, 1);  // the limb bends toward your pull
				if (BS.flaw == Flaw::Frayed && BS.grab == k && Rnd01() < tug / D * 0.5) {
					Shed(cord->p[k], 1, 0.15);  // strands come away as you pull
				}
				BS.ringAt = nk;
				BS.ringR = D;
				BS.ringHot = BS.grab == k ? Clamp(tug / D, 0, 1) : nearP(nk) ? 0.3 : 0;
				if (BS.grab == k && tug > D * 0.6 && BS.flaw == Flaw::Rotten && cord->broken < 0) {  // rotten through: it snaps
					cord->broken = static_cast<int>(std::round(kCN * 0.45));
					cord->end(k) = { At::Hand };
					BS.ph = Ph::R2;
					BS.snapped = true;
					BS.bv -= 5;
					Play(GameSound::kTwang2, 0.8, 1.25);
					Play(GameSound::kFail, 0.3, 0.8);
					g_shakeB = 0.005;
					Rumble(0.9, 0.5, 180);
					Shed(cord->p[cord->broken], 24, 0.6);
				} else if (tug > D) {  // pops off; the limbs whip back
					cord->end(k) = { At::Hand };
					BS.ph = Ph::R2;
					BS.bv -= 4;
					Play(GameSound::kTwang2, 0.55, 0.7);
					Play(GameSound::kNock, 0.5, 1.3);
					g_shakeB = 0.004;
					Rumble(0.6, 0.4, 120);
					if (BS.flaw == Flaw::Frayed) {
						Shed(nk, 14, 0.4);
					}
				}
			} else if (BS.ph == Ph::R2) {  // one loop off; now the other
				const int    k1 = E.off1, k2 = E.off2;
				const V      nk = NockAt(k2);
				const double D = CamDist(nk) * 0.024;
				if (started) {
					if (nearP(cord->p[k1])) {
						BS.grab = k1;
					} else if (nearP(nk)) {
						BS.grab = k2;
					}
				}
				cord->end(k1) = BS.grab == k1 ? End{ At::Hand } : End{ At::None };
				const double tug = BS.grab == k2 ? Dist(h, nk) : 0;
				cord->end(k2) = BS.grab == k2 ? End{ At::Tug, VLerp(nk, h, 0.45) } : End{ At::Nock };
				BS.ringAt = nk;
				BS.ringR = D;
				BS.ringHot = BS.grab == k2 ? Clamp(tug / D, 0, 1) : nearP(nk) ? 0.3 : 0;
				if (tug > D) {
					cord->end(k2) = { At::Hand };
					BS.ph = Ph::R3;
					Play(GameSound::kNock, 0.6, 0.9);
					Rumble(0.4, 0.3, 90);
					if (BS.flaw == Flaw::Frayed) {
						Shed(nk, 10, 0.3);
					}
				}
			} else if (BS.ph == Ph::R3) {  // the old string's in your hand: let go and it drops
				cord->end(E.off2) = press ? End{ At::Hand } : End{ At::None };
				cord->end(E.off1) = { At::None };
				if (!press) {
					spare = cord;
					spare->t = 0;
					cord.reset();
					BS.old = false;
					BS.stage = St::Brace;
					BS.ph = Ph::F1;
					BS.dropT = 1;
					BS.circ = {};
				}
			} else if (BS.ph == Ph::F1) {  // the new string hangs from your hand by one loop
				if (!cord) {  // already hanging still from your hand: straight down, the rest lying on the floor
					cord = MakeCord(false, h, h);
					V side = CAM.r;
					side.y = 0;
					side = side.Normalized();
					for (int i = 0; i <= kCN; ++i) {
						const double d = i * cord->seg, drop = std::max(0.0, h.y - 0.004);
						V            v = h;
						if (d <= drop) {
							v.y -= d;
						} else {
							v.y = 0.004;
							v += side * (d - drop);
						}
						cord->p[i] = cord->q[i] = v;
					}
					if (E.on1 == kCN) {
						std::reverse(cord->p.begin(), cord->p.end());
						std::reverse(cord->q.begin(), cord->q.end());
					}
					cord->end(E.on1) = { At::Hand };
					cord->end(E.on2) = { At::None };
					for (int it = 0; it < 240; ++it) {
						StepCord(*cord, 1.0 / 180, &sp);
						cord->q = cord->p;
					}
					cord->calm = 0.8;
				}
				// hook it on: put the loop over the end of the tip, hold the left button, and draw it down into the nock
				const int    k = E.on1;
				const V      nk = NockAt(k);
				const double S = CamDist(nk) * 0.016;
				const V      out = TipOut(sp, k), tipEnd = nk + out * (BW.xb ? 0.015 : 0.025);
				const double D = CamDist(nk) * 0.03;
				cord->end(E.on2) = { At::None };
				if (!BS.hook1 && started && Dist(h, tipEnd) < S * 1.6) {
					BS.hook1 = true;
					BS.hookU = 0;
					BS.hook0 = h;
					Play(GameSound::kNock, 0.3, 1.7);
					TickS(0.8);
					Rumble(0.15, 0.3, 50);
				}
				if (BS.hook1) {
					const V      along = h - BS.hook0, dir = -out;
					const double lat = (along - dir * along.Dot(dir)).Length();
					if (!press || lat > S * 2.5) {  // let go, or pull sideways: it slides back off the tip
						BS.hook1 = false;
						if (BS.hookU > 0.15) {
							Play(GameSound::kTwang2, 0.3, 1.1);
						}
					} else {
						BS.hookU = Clamp(along.Dot(dir) / D, 0, 1);
						rub = 0.2 * Clamp(BS.hookU, 0, 1);
					}
				}
				cord->end(k) = BS.hook1 ? End{ At::Tug, VLerp(tipEnd, nk, BS.hookU) } : End{ At::Hand };
				BS.ringAt = BS.hook1 ? nk : tipEnd;
				BS.ringR = S;
				BS.ringHot = BS.hook1 ? 0.35 + 0.65 * BS.hookU : Clamp(1 - (Dist(h, tipEnd) - S) / (S * 3), 0, 1) * 0.7;
				if (BS.hook1 && BS.hookU >= 1) {
					BS.hook1 = false;
					cord->end(k) = { At::Nock };
					BS.ph = Ph::F2;
					BS.waitRelease = true;
					Play(GameSound::kNock, 0.75, 1.0);
					TickS(0.5, 1.2);
					Rumble(0.45, 0.5, 90);
				}
			} else if (BS.ph == Ph::F2) {
				// the string is only just long enough: catch the loop on the far tip, bend the limb with it, keep it in
				// line, and hold it while the loop slides down into the nock
				const int    k1 = E.on1, k2 = E.on2;
				const V      lo = NockAt(k1), nk = NockAt(k2);
				const double L = Leff(), over = std::max(0.0, BS.tw.value_or(BS.n0) - BS.n0), under = std::max(0.0, BS.n0 - BS.tw.value_or(BS.n0));
				const double S = CamDist(nk) * 0.018 * Clamp(1 + 0.04 * under - 0.05 * over, 0.55, 1.4);  // a short, over-twisted string fights harder
				const std::size_t ns = sp.size();
				const V      out = k2 == kCN ? (sp[ns - 1] - sp[ns - 4]).Normalized() : (sp[0] - sp[3]).Normalized(), tipEnd = nk + out * (BW.xb ? 0.015 : 0.025);
				if (BS.recatch && Dist(h, tipEnd) > S * 3.5) {
					BS.recatch = false;
				}
				if (!BS.caught && started && Dist(h, tipEnd) < S * 1.8) {
					BS.caught = true;
					BS.seatT = 0;
					Play(GameSound::kNock, 0.35, 1.6);
					TickS(0.8);
					Rumble(0.15, 0.3, 50);
				}
				bool seatedNow = false;
				if (BS.caught) {
					const V      ax = (tipEnd - lo).Normalized(), rel = h - lo;
					const double lat = (rel - ax * rel.Dot(ax)).Length();
					if (!BS.span0) {
						BS.span0 = SpanAt(k1, k2, 0);
					}
					BS.laneA = tipEnd;
					BS.laneB = tipEnd - ax * std::max(0.12, BS.span0 - L * 0.985 + 0.06);
					// it only slips for a reason you can see: you let go, or you dragged well out of line (or back off
					// the end) and stayed there. Drifting warns you first
					const double offEnd = Dist(h, lo) - (BS.span0 + 0.04), drift = std::max(lat - S * 3, offEnd);
					BS.drift = Clamp(drift / (S * 3), 0, 1.5);
					BS.driftT = drift > 0 ? BS.driftT + dt : std::max(0.0, BS.driftT - dt * 2);
					const char* why = !press ? "letgo" : (BS.drift >= 1.5 || BS.driftT > 0.6) ? (offEnd > lat - S * 3 ? "off" : "line") : nullptr;
					if (why) {
						BS.caught = false;
						BS.recatch = true;
						++BS.slips;
						BS.slipWhy = why;
						BS.drift = 0;
						BS.driftT = 0;
						Play(GameSound::kTwang2, 0.45, 0.75);
						g_shakeB = 0.002;
						BS.slipT = 1.6;
						Rumble(0.8, 0.3, 160);
					} else {
						bT = SpanB(k1, k2, Clamp(Dist(h, lo) + L * (0.003 + 0.0006 * over), L * 0.93, BS.span0));  // it fights you
						const double span = Dist(lo, nk);
						// and your hand has drawn the loop down that far: a bow whose limbs barely relax unstrung is
						// already about the string's length tip to tip, and would seat itself as soon as it was caught
						const bool   pulled = Dist(h, lo) <= L * 1.004 + 0.004;
						const bool   inWin = pulled && span <= L * 1.004 && span >= L * 0.988;
						BS.over = span < L * 0.988;
						BS.seatT = inWin ? BS.seatT + dt : std::max(0.0, BS.seatT - dt * 2);
						if (span < BW.strLen * 0.965) {
							BS.strain += dt * (BW.strLen * 0.965 - span) / BW.strLen * 40;
						}
						if (over > 4) {
							BS.strain += dt * (over - 4) * 0.012;  // over-twisted strings make you bend the limb past its strung shape
						}
						cord->end(k2) = { At::Tug, VLerp(nk, tipEnd, 1 - Clamp(BS.seatT / 0.5, 0, 1)) };  // the loop creeps down into the nock
						if (BS.seatT >= 0.5) {
							cord.reset();
							BS.bStrung = SpanB(k1, k2, L);
							BS.b = *BS.bStrung;
							BS.bv = 0;
							BS.caught = false;
							Seat();
							Loops(0, 1, 0, 1);
							seatedNow = true;
						}
					}
				}
				if (seatedNow) {
					return;
				}
				if (!BS.caught) {
					if (!BS.span0) {
						BS.span0 = SpanAt(k1, k2, 0);
					}
					cord->end(k2) = { At::Hand, {}, lo };
				}
				BS.ringAt = BS.caught ? nk : tipEnd;
				BS.ringR = S;
				BS.ringHot = BS.caught ? 0.35 + 0.65 * Clamp(BS.seatT / 0.5, 0, 1) : Clamp(1 - (Dist(h, tipEnd) - S) / (S * 4), 0, 1) * 0.6;
			}
			// the limbs are a spring: they follow the pull and bounce when let go
			const double prevB = BS.b;
			BS.bv += (70 * (bT - BS.b) - 15 * BS.bv) * dt;
			BS.b = Clamp(BS.b + BS.bv * dt, -0.15, 1.3);
			if (cord) {
				StepCord(*cord, dt, &sp);
			}
			BS.creakS = Lerp(BS.creakS, Clamp(std::abs(BS.b - prevB) / dt * 0.25, 0, 0.35), 1 - std::exp(-dt * 8));
			creak = BS.creakS;
			crRate = 0.8 + BS.b * 0.35;
			if (BS.caught || (BS.grab >= 0 && BS.ph == Ph::R1)) {  // the wood groans as it loads
				const double ld = Clamp(BS.b - (BS.ph == Ph::R1 ? 1 : 0), 0, 1.2);
				creak = std::max(creak, 0.08 + 0.22 * ld);
				crRate = 0.7 + 0.55 * ld;
				BS.rumT -= dt;
				if (BS.rumT <= 0) {
					BS.rumT = 0.12;
					Rumble(0.05 + 0.35 * ld, 0.08, 140);
				}
			}
		} else {
			if (BS.stage == St::Height) {
				// 1. pick up the wooden gauge and set it against the grip; 2. twist the string (circle clockwise to
				// shorten, anticlockwise to lengthen) until it just touches the notch
				const V h = HandPoint();
				BS.hand = h;
				const bool started = press && !BS.prevP;
				BS.prevP = press;
				if (!BS.gAdjust) {
					// judged on the screen: the gauge sits at the grip, not in the string's plane
					const V gp = GaugeHome(), rest = GaugeRest();
					auto    scrD = [&](const V& v) {
                        const auto [x, y] = W2S(v);
                        return std::hypot((x - g_mx) * CAM.aspect, y - g_my);
					};
					if (!BS.gGrab && started && scrD(BS.gPos.value_or(rest)) < 0.06) {
						BS.gGrab = true;
						Play(GameSound::kTake, 0.3, 1.5);
					}
					if (BS.gGrab && !press) {
						BS.gGrab = false;
					}
					if (BS.gGrab) {
						V o;
						if (RayPlane(CAM.f, gp, o)) {
							BS.gPos = o;
						}
					}
					if (!BS.gPos) {
						BS.gPos = rest;
					}
					if (BS.gGrab && scrD(gp) < 0.025) {
						BS.gAdjust = true;
						BS.gGrab = false;
						BS.waitRelease = true;
						BS.circ = {};
						Play(GameSound::kNock, 0.5, 0.7);
						TickS(0.5, 1);
						Rumble(0.3, 0.3, 70);
					}
				} else {
					const auto [cx, cy] = W2S(BW.xb ? StringMid() : BraceTouch());
					const double d = CircStep(BS.circ, dt, press, cx, cy);
					if (d != 0) {
						const double before = std::round(BS.tw.value_or(BS.n0) * 2);
						BS.tw = Clamp(BS.tw.value_or(BS.n0) + d / kPi, 0, BS.n0 + 12);
						BS.twisted = true;
						if (std::round(*BS.tw * 2) != before) {
							TickS(d > 0 ? 0.8 : 0.6, 0.5);
							Rumble(0, 0.08, 20);
						}
						BS.bT = SpanB(0, kCN, Leff());
						creak = Clamp(std::abs(d) / dt * 0.05, 0, 0.25);
						crRate = 1.5;
						BS.twisting = 0.25;
					}
					if (BS.twisting > 0) {
						BS.twisting -= dt;
						if (BS.twisting <= 0) {
							Pluck();  // stop twisting and the string sings: higher as it tightens
						}
					}
				}
				BS.b = Lerp(BS.b, BS.bT.value_or(BS.b), 1 - std::exp(-dt * 10));
				PoseBow(BS.b);
				BS.hErr = (BraceHeight() - BW.h0) / BW.h0;
				if (BS.gAdjust && BS.twisted && !held && std::abs(BS.hErr) <= 0.05) {  // close enough counts once you let go (and you've twisted it)
					BS.settle += dt;
					if (BS.settle > 1.1) {
						LockTune();
					}
				} else {
					BS.settle = 0;
				}
			} else if (BS.bT) {
				BS.b = Lerp(BS.b, *BS.bT, 1 - std::exp(-dt * 10));
			}
			if (BS.stage == St::Wax) {
				const double v = BW.xb ? Clamp((g_mx - 0.15) / 0.7, 0, 1) : Clamp((1 - g_my - 0.15) / 0.7, 0, 1);
				const double spd = std::abs(v - BS.waxLast) / std::max(dt, 1e-4);
				BS.waxLast = v;
				BS.waxV = Lerp(BS.waxV, v, 1 - std::exp(-dt * 18));
				BS.waxVel = Lerp(BS.waxVel, (v - BS.waxPrev.value_or(v)) / std::max(dt, 1e-4), 0.2);
				BS.waxPrev = v;
				BS.rubbing = press && spd > 0.15;
				BS.waxSp = spd;
				if (press) {  // every pass of the wax over a stretch gives it a sixth: up and down three times and it's done
					rub = Clamp(spd * 0.25, 0, 0.35);
					const double a = std::min(BS.waxCnt.value_or(v), v), b2 = std::max(BS.waxCnt.value_or(v), v);
					if (b2 > a) {
						for (int i = 0; i < kWaxN; ++i) {
							const double x = static_cast<double>(i) / (kWaxN - 1);
							if ((x > a || (a == 0 && x == 0)) && x <= b2) {
								BS.wax[i] = std::min(1.0, BS.wax[i] + 1.0 / 6 + 1e-4);
							}
						}
					}
					bool all = true;
					for (double w : BS.wax) {
						all &= w >= 0.999;
					}
					if (all && !BS.done) {
						BS.done = true;
						BS.toServe = 0.6;
					}
				}
				if (press) {
					BS.waxCnt = v;
				} else {
					BS.waxCnt.reset();
				}
				if (BS.toServe) {
					*BS.toServe -= dt;
					if (*BS.toServe <= 0) {
						BS.toServe.reset();
						StartServe();
					}
				}
			}
			if (BS.stage == St::Serve) {
				ServeStep(dt, press, held);
			}
		}
		if (BS.stage == St::Serve) {
			rub = 0;  // (serving: the ticks of the thread laid, nothing ground under them)
		}
		Loops(creak * 0.6, crRate, rub * 0.5, BS.stage == St::Serve ? 0.9 : 0.45);
	}

	// ---------------------------------------------------------------- the result
	struct Res
	{
		bool        full = false, over = false;
		int         tier = -1;  // the tier it ends at (-1 none; past 5 beyond Legendary)
		double      overall = 0;  // the five, evenly: 90% or more, a tier up
		double      fit = 0, height = 0, waxM = 0, served = 0, sound = 1;
		std::string verdict, rule;
	};
	Res g_res;

	double WaxMean()
	{
		double s = 0;
		for (double w : BS.wax) {
			s += w;
		}
		return s / kWaxN;
	}

	void Finish()
	{
		if (!g_running) {
			return;
		}
		g_running = false;
		g_lmb = g_rmb = false;
		Loops(0, 1, 0, 1);
		const double waxM = WaxMean();
		bool         waxAll = true;
		for (double w : BS.wax) {
			waxAll &= w >= 0.98;
		}
		const double hs = BS.hErrSet.value_or(1.0);
		const double fit = BS.seated ? Clamp(1 - 0.25 * BS.slips, 0, 1) : 0, height = BS.locked ? (hs <= 0.004 ? 1 : Clamp(1 - (hs - 0.004) / 0.06, 0, 1)) : 0, sound = 1 - Clamp(BS.strain, 0, 1);
		const bool   served = BS.serve && BS.serve->done;
		const double servedV = served ? Clamp(1 - BS.serve->gaps * 0.12, 0, 1) : BS.serve ? BS.serve->wraps / kServeN * 0.5 : 0;
		const double overall = BS.old ? 0.0 : (fit + height + waxM + servedV + sound) / 5.0;
		const bool   full = he::RanksUp(overall);
		const bool   perfect = !BS.old && BS.seated && BS.slips == 0 && BS.locked && hs <= (LEG() ? 0.012 : 0.022) && waxAll && served && BS.serve->gaps <= (LEG() ? 0 : 1);
		const bool   over = BS.strain > 0.5;
		const int    allowed = Skill(), idx = allowed + (full && !over ? 1 : 0) - (over ? 1 : 0);
		Res          r;
		r.full = full;
		r.over = over;
		r.tier = idx;
		r.fit = fit;
		r.height = height;
		r.waxM = waxM;
		r.served = servedV;
		r.overall = overall;
		r.sound = sound;
		const std::string al = Tr(he::kTiers[std::clamp(allowed, 0, 5)]);
		r.rule = full && !over ? TrF("<b>Restrung by hand.</b> One tier above what your Smithing allows ({}){}.", al, idx > 5 ? Tr(", beyond Legendary") : "")
		       : over          ? TrF("<b>Limb overstressed.</b> One tier below what your Smithing allows ({}).", al)
		                       : TrF("Overall <b>{}%</b>: under 90%, it stays at what your Smithing allows (<b>{}</b>).", static_cast<int>(std::round(overall * 100)), al);
		r.verdict = over      ? Tr("You bent it too far, too long. The limb has taken a set and will never cast quite true.")
		          : perfect   ? Tr("A fresh string, snug in both nocks, at just the right height, and waxed from loop to loop.")
		          : BS.old    ? Tr("The old string is still on. Nothing has changed.")
		          : !BS.seated ? Tr("The new string never seated. The bow is unstrung.")
		          : !BS.locked ? Tr("Strung, but the brace height was never set. It will cast, but not cleanly.")
		          : hs > (LEG() ? 0.012 : 0.02) ? (BS.hErr < 0 ? Tr("The string sits too low. It will slap your wrist.") : Tr("The string sits too high. You lose cast."))
		          : !waxAll ? Tr("Bare stretches on the new string will fray.")
		          : BS.slips > 0 ? Tr("A good string, but it took more than one try to seat.")
		                    : Tr("A good string, but the serving has gaps where the thread didn't lie close.");
		g_res = r;
		// what it's worth: the game's own, a tier more for a perfect restring (past Legendary, more again), a tier less
		// for an overstressed limb
		const auto& cfg = Config::Get();
		float       delta = 0.0f;
		if (full && !over) {
			delta = TierOf(g_job.h1) >= 5 ? cfg.beyondLegendary : cfg.tierStep;
		} else if (over) {
			delta = -cfg.tierStep;
		}
		g_newHealth = std::max(1.0f, g_job.h1 + delta);
		g_xpGive = cfg.handXP * static_cast<float>(std::clamp(overall, 0.0, 1.0)) * g_job.xpGame;
		g_lvlGive = cfg.levelXP * static_cast<float>(std::clamp(overall, 0.0, 1.0));
		g_phase = Phase::Result;
		g_phaseAt = g_clock;
		GameSound::Play(GameSound::kImprove, kPV);  // the smithing menu's chime
		spdlog::info("{}: restrung - fitted {:.0f}%, brace {:.0f}%, waxed {:.0f}%, served {:.0f}%, limb {:.0f}%{}{}", g_job.name, fit * 100, height * 100, waxM * 100,
			r.served * 100, sound * 100, full ? " (perfect)" : "", over ? " (overstressed)" : "");
	}

	// ---------------------------------------------------------------- the camera: the preview's bowView
	std::pair<V, V> View()
	{
		const Quat q = BW.root.q;
		auto       at = [&](double x, double y, double z) { return q.Rotate({ x, y, z }) + V{ kBowPos.x, 0, kBowPos.z }; };
		const St   st = BS.stage;
		const double ly = !BW.xb ? kBowLift - 0.02 : 0;
		if (!BW.xb && (st == St::Remove || (st == St::Brace && !BS.seated))) {  // working on the string: frame the end you're working on
			const V base = (at(0.05, 0.8 + ly, 4.2) - at(-0.1, 0.92 + ly, 0)).Normalized();
			// the whole bow in view, tip to tip, leaning toward the end you're working on
			auto make = [&](bool push) {
				Nocks();
				const V lo = g_lo, up = g_up, mid = VLerp(lo, up, 0.5);
				V       end = up;
				if (st == St::Remove) {
					end = BS.ph == Ph::R1 ? up : BS.ph == Ph::R2 ? lo : mid;
				} else if (!BS.seated && BS.ph == Ph::F1) {
					end = lo;
				}
				const V f = VLerp(mid, end, 0.25);
				double  d = std::max(2.6, 2.1 * BW.strLen);
				if (push || BS.seated) {
					d *= 0.92;
				}
				return std::pair<V, V>{ f + base * d, f };
			};
			if (!BS.heldRaw) {
				BS.camLock.reset();
			} else if (!BS.camLock) {
				BS.camLock = make(true);  // the camera holds still while your hand is on the string
			}
			return BS.camLock ? *BS.camLock : make(false);
		}
		if (st == St::Serve) {
			const V m = StringMid();
			V       base;
			if (BW.xb) {
				base = q.Rotate({ 0, 0.6, 0.8 }).Normalized();
			} else {
				V v = m - GripPoint();
				v.y = 0;
				v = v.Normalized();
				const V side = V{ 0, 1, 0 }.Cross(v);
				base = v + side * 0.45;
				base.y = 0.12;
				base = base.Normalized();  // from the string side, the riser behind it
			}
			return { m + base * (BW.xb ? 0.45 : 0.42), m };
		}
		if (BW.xb) {
			return st == St::Height ? std::pair<V, V>{ at(-0.05, 1.42, 0.62), at(-0.05, 1.25, 0) } : std::pair<V, V>{ at(0, 1.4, 1.05), at(0, 1.18, 0) };
		}
		if (st == St::Remove || st == St::Brace) {
			return { at(0.05, 0.8 + ly, 4.2), at(-0.1, 0.92 + ly, 0) };  // the whole bow, tip to tip
		}
		if (st == St::Height) {
			// on the grip, where the gauge goes, and the gauge lying by it: from a little above, square on
			const V g = GripPoint(), look = VLerp(g, VLerp(g, GaugeRest(), 0.5), 0.5);
			const V dir = (at(0.05, 0.98 + ly, 0.95) - at(-0.09, 0.9 + ly, 0)).Normalized();
			return { look + dir * 1.05, look };
		}
		if (st == St::Wax) {
			// the whole string in view, a little closer than the whole bow from afar
			Nocks();
			const V mid = VLerp(g_lo, g_up, 0.5);
			const V dir = (at(0.05, 0.8 + ly, 4.2) - at(-0.1, 0.92 + ly, 0)).Normalized();
			return { mid + dir * std::max(2.3, 1.75 * BW.strLen), mid };
		}
		return { at(0.05, 0.8 + ly, 4.2), at(-0.1, 0.92 + ly, 0) };
	}

	// ---------------------------------------------------------------- what's made in code: meshes in the lab
	struct Mesh
	{
		std::vector<std::uint8_t>  v;
		std::vector<std::uint16_t> i;
		std::uint16_t              base() const { return static_cast<std::uint16_t>(v.size() / Render3D::kOwnStride); }
		void                       Vert(const V& a_w, const V& a_n, const V& a_t, double a_u, double a_v)
		{
			// in the lab: the place, and the normal and tangent turned with it
			const V      p = ToLab(a_w), n = DirLab(a_n).Normalized(), t = DirLab(a_t).Normalized(), b = n.Cross(t);
			const float  pos[4] = { static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(p.z), static_cast<float>(b.x) };
			auto         half = [](float f) {
                std::uint32_t x;
                std::memcpy(&x, &f, 4);
                const std::uint32_t s = (x >> 16) & 0x8000;
                int                 e = static_cast<int>((x >> 23) & 0xFF) - 127 + 15;
                const std::uint32_t m = x & 0x7FFFFF;
                if (e <= 0) {
                    return static_cast<std::uint16_t>(s);
                }
                if (e >= 31) {
                    return static_cast<std::uint16_t>(s | 0x7BFF);
                }
                return static_cast<std::uint16_t>(s | (e << 10) | ((m + 0x1000) >> 13 & 0x3FF));
			};
			auto enc = [](double x) { return static_cast<std::uint8_t>(std::clamp((x * 0.5 + 0.5) * 255.0 + 0.5, 0.0, 255.0)); };
			const std::uint16_t uv[2] = { half(static_cast<float>(a_u)), half(static_cast<float>(a_v)) };
			const std::size_t   o = v.size();
			v.resize(o + Render3D::kOwnStride);
			std::memcpy(v.data() + o, pos, 16);
			std::memcpy(v.data() + o + 16, uv, 4);
			const std::uint8_t nn[4] = { enc(n.x), enc(n.y), enc(n.z), enc(b.y) }, tt[4] = { enc(t.x), enc(t.y), enc(t.z), enc(b.z) };
			std::memcpy(v.data() + o + 20, nn, 4);
			std::memcpy(v.data() + o + 24, tt, 4);
		}
		void Tri(int a, int b, int c)
		{
			i.push_back(static_cast<std::uint16_t>(a));
			i.push_back(static_cast<std::uint16_t>(b));
			i.push_back(static_cast<std::uint16_t>(c));
		}
		bool Full() const { return v.size() / Render3D::kOwnStride > 60000; }
	};
	V AnyPerp(const V& a)
	{
		const V o = std::abs(a.x) < 0.9 ? V{ 1, 0, 0 } : V{ 0, 1, 0 };
		return a.Cross(o).Normalized();
	}

	// a tube along points (three's TubeGeometry: 64 along, 8 round; frames carried along it), uv along it by its length
	void Tube(Mesh& m, const std::vector<V>& a_pts, double r, double a_uScale)
	{
		if (a_pts.size() < 2) {
			return;
		}
		const Curve c(a_pts);
		const int   segs = 64, rad = 8;
		std::vector<V> T(segs + 1), N(segs + 1), B(segs + 1), P(segs + 1);
		for (int i = 0; i <= segs; ++i) {
			T[i] = c.TangentAt(static_cast<double>(i) / segs);
			P[i] = c.PointAt(static_cast<double>(i) / segs);
		}
		{
			// the first normal: across the tangent's smallest axis (three's choice)
			const V t = T[0];
			V       ax = std::abs(t.x) <= std::abs(t.y) && std::abs(t.x) <= std::abs(t.z) ? V{ 1, 0, 0 } : std::abs(t.y) <= std::abs(t.z) ? V{ 0, 1, 0 } : V{ 0, 0, 1 };
			const V vec = t.Cross(ax).Normalized();
			N[0] = t.Cross(vec);
			B[0] = t.Cross(N[0]);
		}
		for (int i = 1; i <= segs; ++i) {
			N[i] = N[i - 1];
			const V vec = T[i - 1].Cross(T[i]);
			if (vec.Length() > 1e-9) {
				const double th = std::acos(std::clamp(T[i - 1].Dot(T[i]), -1.0, 1.0));
				N[i] = QAxis(vec.Normalized(), th).Rotate(N[i]);
			}
			B[i] = T[i].Cross(N[i]);
		}
		const int b0 = m.base();
		for (int i = 0; i <= segs; ++i) {
			for (int j = 0; j <= rad; ++j) {
				const double v = static_cast<double>(j) / rad * 2 * kPi, s = std::sin(v), co = -std::cos(v);
				const V      n = (N[i] * co + B[i] * s).Normalized();
				m.Vert(P[i] + n * r, n, T[i], static_cast<double>(i) / segs * a_uScale, static_cast<double>(j) / rad);
			}
		}
		for (int j = 1; j <= segs; ++j) {
			for (int i = 1; i <= rad; ++i) {
				const int a = b0 + (rad + 1) * (j - 1) + (i - 1), b = b0 + (rad + 1) * j + (i - 1), cc = b0 + (rad + 1) * j + i, d = b0 + (rad + 1) * (j - 1) + i;
				m.Tri(a, b, d);
				m.Tri(b, cc, d);
			}
		}
	}
	// a torus (three's: in its xy plane, round z), placed
	void Torus(Mesh& m, const Xf& a_at, double a_scale, double R, double r, int a_rad, int a_tub)
	{
		const int b0 = m.base();
		for (int j = 0; j <= a_rad; ++j) {
			for (int i = 0; i <= a_tub; ++i) {
				const double u = static_cast<double>(i) / a_tub * 2 * kPi, v = static_cast<double>(j) / a_rad * 2 * kPi;
				const V      p{ (R + r * std::cos(v)) * std::cos(u), (R + r * std::cos(v)) * std::sin(u), r * std::sin(v) };
				const V      c{ R * std::cos(u), R * std::sin(u), 0 };
				const V      n = (p - c).Normalized(), t{ -std::sin(u), std::cos(u), 0 };
				m.Vert(a_at.Apply(p * a_scale), a_at.q.Rotate(n), a_at.q.Rotate(t), static_cast<double>(i) / a_tub, static_cast<double>(j) / a_rad);
			}
		}
		for (int j = 1; j <= a_rad; ++j) {
			for (int i = 1; i <= a_tub; ++i) {
				const int a = b0 + (a_tub + 1) * j + i - 1, b = b0 + (a_tub + 1) * (j - 1) + i - 1, c = b0 + (a_tub + 1) * (j - 1) + i, d = b0 + (a_tub + 1) * j + i;
				m.Tri(a, b, d);
				m.Tri(b, c, d);
			}
		}
	}
	// a box (its sides each their own face), placed
	void Box(Mesh& m, const Xf& a_at, const V& a_size)
	{
		const V h = a_size * 0.5;
		const V axes[3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
		for (int ax = 0; ax < 3; ++ax) {
			for (int sgn = -1; sgn <= 1; sgn += 2) {
				const V n = axes[ax] * sgn, u = axes[(ax + 1) % 3], w = axes[(ax + 2) % 3];
				const double hn = ax == 0 ? h.x : ax == 1 ? h.y : h.z, hu = (ax + 1) % 3 == 0 ? h.x : (ax + 1) % 3 == 1 ? h.y : h.z, hw = (ax + 2) % 3 == 0 ? h.x : (ax + 2) % 3 == 1 ? h.y : h.z;
				const int    b0 = m.base();
				for (int k = 0; k < 4; ++k) {
					const double su = (k == 1 || k == 2) ? 1 : -1, sw = k >= 2 ? 1 : -1;
					const V      p = n * hn + u * (su * hu) + w * (sw * hw);
					m.Vert(a_at.Apply(p), a_at.q.Rotate(n), a_at.q.Rotate(u), (su + 1) * 0.5, (sw + 1) * 0.5);
				}
				if (sgn > 0) {
					m.Tri(b0, b0 + 1, b0 + 2);
					m.Tri(b0, b0 + 2, b0 + 3);
				} else {
					m.Tri(b0, b0 + 2, b0 + 1);
					m.Tri(b0, b0 + 3, b0 + 2);
				}
			}
		}
	}
	// a cylinder along y (three's), capped, placed
	void Cyl(Mesh& m, const Xf& a_at, double r, double h, int seg)
	{
		const int b0 = m.base();
		for (int k = 0; k <= 1; ++k) {
			for (int j = 0; j <= seg; ++j) {
				const double a = static_cast<double>(j) / seg * 2 * kPi;
				const V      n{ std::sin(a), 0, std::cos(a) };
				m.Vert(a_at.Apply({ r * n.x, (k ? -0.5 : 0.5) * h, r * n.z }), a_at.q.Rotate(n), a_at.q.Rotate({ 0, 1, 0 }), static_cast<double>(j) / seg, k);
			}
		}
		for (int j = 0; j < seg; ++j) {
			m.Tri(b0 + j, b0 + seg + 1 + j, b0 + j + 1);
			m.Tri(b0 + seg + 1 + j, b0 + seg + 2 + j, b0 + j + 1);
		}
		for (int k = 0; k <= 1; ++k) {
			const double y = (k ? -0.5 : 0.5) * h;
			const V      n{ 0, k ? -1.0 : 1.0, 0 };
			const int    c = m.base();
			m.Vert(a_at.Apply({ 0, y, 0 }), a_at.q.Rotate(n), a_at.q.Rotate({ 1, 0, 0 }), 0.5, 0.5);
			for (int j = 0; j <= seg; ++j) {
				const double a = static_cast<double>(j) / seg * 2 * kPi;
				m.Vert(a_at.Apply({ r * std::sin(a), y, r * std::cos(a) }), a_at.q.Rotate(n), a_at.q.Rotate({ 1, 0, 0 }), 0.5 + 0.5 * std::sin(a), 0.5 + 0.5 * std::cos(a));
			}
			for (int j = 0; j < seg; ++j) {
				if (k) {
					m.Tri(c, c + 2 + j, c + 1 + j);
				} else {
					m.Tri(c, c + 1 + j, c + 2 + j);
				}
			}
		}
	}

	// the wax: a hand-poured puck, a groove worn where the string runs through it (three's lathe, made uneven)
	struct LatheV
	{
		V p, n;
		double u, v;
	};
	std::vector<LatheV>        g_puck;
	std::vector<std::uint16_t> g_puckIdx;
	void MakePuck()
	{
		if (!g_puck.empty()) {
			return;
		}
		const double prof[8][2] = { { 0, -0.0075 }, { 0.017, -0.0075 }, { 0.0205, -0.0058 }, { 0.0222, -0.002 }, { 0.0222, 0.002 }, { 0.0205, 0.0058 }, { 0.017, 0.0075 }, { 0, 0.0075 } };
		const int    segs = 48, np = 8;
		for (int i = 0; i <= segs; ++i) {
			const double phi = static_cast<double>(i) / segs * 2 * kPi;
			for (int j = 0; j < np; ++j) {
				double       x = prof[j][0] * std::sin(phi), y = prof[j][1], z = prof[j][0] * std::cos(phi);
				const double nn = 1 + 0.035 * std::sin(std::atan2(z, x) * 7 + y * 300);  // an uneven rim
				if (y < -0.001) {
					y += 0.0045 * std::exp(-(x * x) / (2 * 0.0028 * 0.0028));  // the groove across the back
				}
				g_puck.push_back({ { x * nn, y, z * nn }, {}, static_cast<double>(i) / segs, static_cast<double>(j) / (np - 1) });
			}
		}
		for (int i = 0; i < segs; ++i) {
			for (int j = 0; j < np - 1; ++j) {
				const int a = j + i * np, b = j + (i + 1) * np, c = j + 1 + (i + 1) * np, d = j + 1 + i * np;
				for (int t : { a, b, d, c, d, b }) {
					g_puckIdx.push_back(static_cast<std::uint16_t>(t));
				}
			}
		}
		for (std::size_t t = 0; t + 2 < g_puckIdx.size(); t += 3) {
			auto&   A = g_puck[g_puckIdx[t]];
			auto&   B = g_puck[g_puckIdx[t + 1]];
			auto&   C = g_puck[g_puckIdx[t + 2]];
			const V fn = (C.p - B.p).Cross(A.p - B.p);
			A.n += fn, B.n += fn, C.n += fn;
		}
		for (auto& v : g_puck) {
			v.n = v.n.Normalized();
		}
	}

	// ---------------------------------------------------------------- textures made here
	struct Tex
	{
		ID3D11ShaderResourceView *fiber = nullptr, *fiberN = nullptr, *wax = nullptr, *wood = nullptr, *woodN = nullptr;
	} TX;
	std::uint8_t C8(double v) { return static_cast<std::uint8_t>(std::clamp(v, 0.0, 1.0) * 255.0 + 0.5); }
	void         MakeTextures()
	{
		if (!TX.fiber) {
			// twisted cord: four strands laid in a helix, each of fine fibres; on the diagonal, so it wraps into a twist
			const int        N = 64;
			std::vector<double> rgb(N * N * 3);
			std::mt19937     rr(7);
			std::uniform_real_distribution<double> U01(0, 1);
			const double     Wd = 64 * std::sqrt(2.0) / 4;
			struct Line
			{
				double y, slope, w, a;
				bool   light;
			};
			std::map<int, std::vector<Line>> lines;
			for (int k = -2; k < 12; ++k) {
				for (int f = 0; f < 14; ++f) {
					lines[k].push_back({ k * Wd + 1 + U01(rr) * (Wd - 2), (U01(rr) - 0.5) * 1.5 / 128, 0.4 + U01(rr) * 0.6, 0.12 + U01(rr) * 0.25, U01(rr) < 0.5 });
				}
			}
			auto hex = [](int h, double* o) { o[0] = ((h >> 16) & 255) / 255.0, o[1] = ((h >> 8) & 255) / 255.0, o[2] = (h & 255) / 255.0; };
			double stops[4][3];
			hex(0x5c4d38, stops[0]), hex(0xd9c7a4, stops[1]), hex(0xc4b08a, stops[2]), hex(0x4e4130, stops[3]);
			const double at[4] = { 0, 0.35, 0.6, 1 };
			std::vector<std::uint8_t> px(N * N * 4), pn(N * N * 4);
			std::vector<double>       lum(N * N);
			for (int y = 0; y < N; ++y) {
				for (int x = 0; x < N; ++x) {
					const double dx = x + 0.5 - 32, dy = y + 0.5 - 32, c = std::cos(kPi / 4), s = std::sin(kPi / 4);
					const double lx = dx * c - dy * s + 64, lyy = dx * s + dy * c + 64;
					const int    k = static_cast<int>(std::floor(lyy / Wd));
					const double t = (lyy - k * Wd) / Wd;
					double       col[3];
					int          si = 0;
					while (si < 2 && t > at[si + 1]) {
						++si;
					}
					const double f = Clamp((t - at[si]) / (at[si + 1] - at[si]), 0, 1);
					for (int ch = 0; ch < 3; ++ch) {
						col[ch] = stops[si][ch] + (stops[si + 1][ch] - stops[si][ch]) * f;
					}
					for (const auto& l : lines[k]) {
						const double cov = Clamp(l.w - std::abs(lyy - (l.y + l.slope * lx)) + 0.5, 0, 1) * l.a;
						const double lc[3] = { l.light ? 1.0 : 60 / 255.0, l.light ? 245 / 255.0 : 45 / 255.0, l.light ? 220 / 255.0 : 25 / 255.0 };
						for (int ch = 0; ch < 3; ++ch) {
							col[ch] += (lc[ch] - col[ch]) * cov;
						}
					}
					for (int ch = 0; ch < 3; ++ch) {
						px[(y * N + x) * 4 + ch] = C8(col[ch]);
					}
					px[(y * N + x) * 4 + 3] = 255;
					lum[y * N + x] = col[0] * 0.3 + col[1] * 0.55 + col[2] * 0.15;
				}
			}
			// its bumps as a normal map (the specular mask in alpha: none, it's dull cord)
			for (int y = 0; y < N; ++y) {
				for (int x = 0; x < N; ++x) {
					const double hx = lum[y * N + (x + 1) % N] - lum[y * N + (x + N - 1) % N], hy = lum[((y + 1) % N) * N + x] - lum[((y + N - 1) % N) * N + x];
					const V      n = V{ -hx * 2.4, -hy * 2.4, 1 }.Normalized();
					pn[(y * N + x) * 4] = C8(n.x * 0.5 + 0.5), pn[(y * N + x) * 4 + 1] = C8(n.y * 0.5 + 0.5), pn[(y * N + x) * 4 + 2] = C8(n.z * 0.5 + 0.5), pn[(y * N + x) * 4 + 3] = 20;
				}
			}
			TX.fiber = Render3D::MakeTexture(N, N, px);
			TX.fiberN = TX.fiber ? Render3D::MakeTexture(N, N, pn) : nullptr;
		}
		if (!TX.wax) {
			// mottled beeswax: honey, darker flecks, a pale bloom, a few specks of comb
			const int        N = 128;
			std::vector<double> c(N * N * 3);
			for (int y = 0; y < N; ++y) {
				for (int x = 0; x < N; ++x) {
					const double t = (x + y) / 254.0;
					const double a[3] = { 0xa8 / 255.0, 0x7a / 255.0, 0x2c / 255.0 }, b[3] = { 0x94 / 255.0, 0x6a / 255.0, 0x24 / 255.0 }, d[3] = { 0x7c / 255.0, 0x56 / 255.0, 0x1c / 255.0 };
					for (int ch = 0; ch < 3; ++ch) {
						c[(y * N + x) * 3 + ch] = t < 0.5 ? a[ch] + (b[ch] - a[ch]) * t * 2 : b[ch] + (d[ch] - b[ch]) * (t - 0.5) * 2;
					}
				}
			}
			std::mt19937                           rr(11);
			std::uniform_real_distribution<double> U01(0, 1);
			auto blend = [&](int x, int y, const double* col, double al) {
				x = (x + N) % N, y = (y + N) % N;
				for (int ch = 0; ch < 3; ++ch) {
					auto& v = c[(y * N + x) * 3 + ch];
					v += (col[ch] - v) * al;
				}
			};
			for (int i = 0; i < 260; ++i) {
				const bool   dark = U01(rr) < 0.6;
				const double col[3] = { dark ? 95 / 255.0 : 205 / 255.0, dark ? 60 / 255.0 : 165 / 255.0, dark ? 18 / 255.0 : 90 / 255.0 };
				const double al = U01(rr) * (dark ? 0.18 : 0.14), cx = U01(rr) * N, cy = U01(rr) * N, r = U01(rr) * 9 + 2 + 3;
				for (int y = static_cast<int>(cy - r * 1.5); y <= static_cast<int>(cy + r * 1.5); ++y) {
					for (int x = static_cast<int>(cx - r * 1.5); x <= static_cast<int>(cx + r * 1.5); ++x) {
						const double dd = std::hypot(x + 0.5 - cx, y + 0.5 - cy);
						blend(x, y, col, al * Clamp(1 - SStep(r * 0.55, r * 1.3, dd), 0, 1));  // soft, as the blur leaves it
					}
				}
			}
			for (int i = 0; i < 40; ++i) {
				const double col[3] = { 55 / 255.0, 35 / 255.0, 15 / 255.0 };
				blend(static_cast<int>(U01(rr) * N), static_cast<int>(U01(rr) * N), col, 0.25 + U01(rr) * 0.3);
			}
			std::vector<std::uint8_t> px(N * N * 4);
			for (int k = 0; k < N * N; ++k) {
				px[k * 4] = C8(c[k * 3]), px[k * 4 + 1] = C8(c[k * 3 + 1]), px[k * 4 + 2] = C8(c[k * 3 + 2]), px[k * 4 + 3] = 255;
			}
			TX.wax = Render3D::MakeTexture(N, N, px);
		}
		if (!TX.wood) {
			TX.wood = Scene::Texture("textures\\architecture\\farmhouse\\woodpost02.dds");
			TX.woodN = Scene::Texture("textures\\architecture\\farmhouse\\woodpost02_n.dds");
		}
	}

	// sRGB colour (as the preview's materials give it) to the light the shader works in
	double Lin(int a_c) { return std::pow(a_c / 255.0, 2.2); }
	Render3D::Item MeshItem(Mesh&& a_m, std::uint64_t a_key, ID3D11ShaderResourceView* a_tex, ID3D11ShaderResourceView* a_nrm, int a_tint, double a_gloss = 12, double a_spec = 0.06)
	{
		Render3D::Item it;
		it.desc = Render3D::kOwnDesc;
		it.vertexCount = static_cast<std::uint32_t>(a_m.v.size() / Render3D::kOwnStride);
		it.indexCount = static_cast<std::uint32_t>(a_m.i.size());
		it.dynVerts = std::make_shared<const std::vector<std::uint8_t>>(std::move(a_m.v));
		it.dynIdx = std::make_shared<const std::vector<std::uint16_t>>(std::move(a_m.i));
		it.dynKey = 0xB0B0000000ull + a_key;
		it.diffuse = a_tex;
		it.normal = a_nrm;
		it.tint[0] = static_cast<float>(Lin((a_tint >> 16) & 255));
		it.tint[1] = static_cast<float>(Lin((a_tint >> 8) & 255));
		it.tint[2] = static_cast<float>(Lin(a_tint & 255));
		if (!a_tex) {  // no texture: its colour as it is
			it.lift[0] = ((a_tint >> 16) & 255) / 255.0f, it.lift[1] = ((a_tint >> 8) & 255) / 255.0f, it.lift[2] = (a_tint & 255) / 255.0f, it.lift[3] = 1.0f;
		}
		it.rot[0] = it.rot[4] = it.rot[8] = 1.0f;
		it.scale = 1.0f;
		it.specScale = static_cast<float>(a_spec);
		it.gloss = static_cast<float>(a_gloss);
		it.name = "bow-made";
		return it;
	}

	// the string's ties round the tips: two turns of cord
	void Tie(Mesh& m, const V& pos, const V& dir, double sc)
	{
		const Quat q = QFromUnit({ 0, 0, 1 }, dir.Normalized());
		const double s = sc * (BW.xb ? 0.75 : 1);
		for (double z : { -0.0035, 0.0035 }) {
			Torus(m, { q, pos + q.Rotate({ 0, 0, z * s }) }, s, 0.0085, 0.0024, 6, 18);
		}
	}

	// ---------------------------------------------------------------- each frame: the bow bent, its strings and tools drawn
	std::vector<V> g_curve;  // the strung string, as drawn (the wax and the serving follow it)

	void Draw(double a_t)
	{
		MakeTextures();
		MakePuck();
		std::vector<Render3D::Item> items;
		const double tremble = BS.caught ? std::sin(a_t * 31) * 0.003 * BS.b : 0;  // a faint tremble while you hold it bent
		PoseBow(BS.b + tremble);
		// the bow itself: its bones, in its own space, for the scene to bend it by
		if (P.weapon >= 0) {
			std::vector<V>    t;
			std::vector<Quat> q;
			const Xf          hw = BW.root * BW.holder, inv{ hw.q.Conjugate(), hw.q.Conjugate().Rotate(-hw.p) };
			for (std::size_t i = 0; i < BW.bones.size(); ++i) {
				const Xf l = inv * BW.W[i];  // in the holder's frame (the preview's axes), then the mesh's
				t.push_back(kQC.Conjugate().Rotate(l.p) * (1.0 / kS));
				q.push_back(kQC.Conjugate() * l.q * kQC);
			}
			Scene::SetSkinPose(P.weapon, t, q);
			const Quat r = kQA * hw.q * kQC;
			Scene::Place(P.weapon, ToLab(hw.p), r, 1.0f);
			Scene::Hide(P.weapon, false);
		}
		const auto sp = Spine();
		auto       tipDir = [&](const V& p) { return SpineTangent(sp, p).dir; };
		// the cords: the spare one on the floor, the one in your hands, or the new one strung
		const double pitchNew = 0.012 / (1 + 0.035 * BS.tw.value_or(0.0));
		auto tubeOf = [&](const Cord& c, Mesh& m, double r, double pitch) {
			auto one = [&](std::vector<V> pts) {
				if (pts.size() == 2) {
					pts.insert(pts.begin() + 1, VLerp(pts[0], pts[1], 0.5));
				}
				if (pts.size() > 1) {
					Tube(m, pts, r, Curve(pts).Length() / pitch);
				}
			};
			if (c.broken < 0) {
				one({ c.p.begin(), c.p.end() });
			} else {
				one({ c.p.begin(), c.p.begin() + c.broken + 1 });
				one({ c.p.begin() + c.broken + 1, c.p.end() });
			}
		};
		Mesh oldM, newM, tieNew, tieOld;
		if (spare) {
			tubeOf(*spare, oldM, 0.0032, 0.012);
		}
		g_curve.clear();
		V strLo, strTop;
		if (cord) {
			auto c = *cord;
			if (BW.deck > 0 && c.e0.at == At::Nock && c.eN.at == At::Nock) {
				const V up = BW.root.q.Rotate({ 0, 0, 1 });
				for (int i = 0; i <= kCN; ++i) {
					const double k = static_cast<double>(i) / kCN;
					c.p[i] += up * (BW.deck * std::min({ 1.0, k / 0.3, (1 - k) / 0.3 }));
				}
			}
			if (c.old || c.broken >= 0) {
				tubeOf(c, oldM, 0.0032, 0.012);
			} else {
				Tube(newM, { c.p.begin(), c.p.end() }, 0.0034, Curve({ c.p.begin(), c.p.end() }).Length() / pitchNew);
			}
			strLo = c.p[0], strTop = c.p[kCN];
			auto loopTie = [&](Mesh& m, int i) {
				const At  at = c.end(i).at;
				const int j = i == 0 ? 1 : kCN - 1;
				const V   dir = at == At::Nock ? tipDir(c.p[i]) : (c.p[i] - c.p[j]).Normalized();
				Tie(m, c.p[i], dir, at == At::Nock ? 1 : 1.25);
			};
			Mesh& tm = c.old ? tieOld : tieNew;
			loopTie(tm, 0);
			loopTie(tm, kCN);
		} else if (!BS.old && BS.seated) {
			const auto   e = StringEnds();
			const double amp = BS.vib * 0.012 * std::cos(BS.vibT * 38);
			auto         pts = DrapePts(e.lo, e.top, sp);
			const V      side = BW.xb ? V{ 0, 1, 0 } : BW.root.q.Rotate({ 1, 0, 0 });
			for (std::size_t i = 0; i < pts.size(); ++i) {
				const double k = static_cast<double>(i) / (pts.size() - 1);
				pts[i] += side * (std::sin(kPi * k) * amp);
				if (BW.deck > 0) {
					pts[i] += BW.root.q.Rotate({ 0, 0, 1 }) * (BW.deck * std::min({ 1.0, k / 0.3, (1 - k) / 0.3 }));  // over the deck
				}
			}
			g_curve = pts;
			Tube(newM, pts, 0.0034, Curve(pts).Length() / pitchNew);
			Tie(tieNew, pts.front(), tipDir(pts.front()), 1);
			Tie(tieNew, pts.back(), tipDir(e.top), 1);
			strLo = pts.front(), strTop = pts.back();
		}
		// the new string's wax shows along it; the old cord is grimy and dry
		if (!newM.i.empty()) {
			auto it = MeshItem(std::move(newM), 1, TX.fiber, TX.fiberN, 0xffffff, 6, 0.0);
			const V a = ToLab(strLo), b = ToLab(strTop), d = b - a;
			const double l2 = std::max(1e-6, d.LengthSq());
			it.cookMode = 4;
			it.cookAxis[0] = static_cast<float>(d.x / l2), it.cookAxis[1] = static_cast<float>(d.y / l2), it.cookAxis[2] = static_cast<float>(d.z / l2);
			it.cookRef[0] = static_cast<float>(a.x), it.cookRef[1] = static_cast<float>(a.y), it.cookRef[2] = static_cast<float>(a.z);
			for (int j = 0; j < 12; ++j) {
				const double x = j / 11.0 * (kWaxN - 1);
				const int    i0 = std::min(kWaxN - 1, static_cast<int>(x)), i1 = std::min(kWaxN - 1, i0 + 1);
				it.cook[j] = static_cast<float>(Lerp(BS.wax[i0], BS.wax[i1], x - i0));
			}
			items.push_back(std::move(it));
		}
		if (!oldM.i.empty()) {
			items.push_back(MeshItem(std::move(oldM), 2, TX.fiber, TX.fiberN, 0x6e5a44, 4, 0.0));
		}
		if (!tieNew.i.empty()) {
			items.push_back(MeshItem(std::move(tieNew), 3, TX.fiber, TX.fiberN, 0xd8c8a8, 8, 0.02));
		}
		if (!tieOld.i.empty()) {
			items.push_back(MeshItem(std::move(tieOld), 4, TX.fiber, TX.fiberN, 0x6e5a44, 4, 0.0));
		}
		// the serving: tight turns of thread round the middle, each laid against the last; the bobbin swinging round
		if (BS.serve && (BS.stage == St::Serve || BS.serve->wraps > 0) && g_curve.size() > 1) {
			const Curve  cv(g_curve);
			const auto&  sv = *BS.serve;
			const double Ls = cv.Length(), dk = kPitch / Ls, total = kServeN * kTurns * dk;
			const int    n = static_cast<int>(std::floor(sv.wraps * kTurns));
			double       k = 0.5 - total / 2;
			Mesh         th, spool;
			for (int i = 0; i < n && i < kServeN * kTurns; ++i) {
				k += dk * (sv.laid[i / kTurns] == 2 ? 2.6 : 1);
				const double kk = std::min(k, 0.99);
				const V      p = cv.Point(kk), tg = cv.Tangent(kk);
				const Quat   q = QFromUnit({ 0, 0, 1 }, tg) * QAxis({ 0, 0, 1 }, i * 0.9);
				Torus(th, { q, p }, 1, 0.0040, 0.00145, 6, 14);
			}
			if (BS.stage == St::Serve && !sv.done) {  // the bobbin swings round the string as you circle
				const double kk = std::min(k + dk * 0.5, 0.99);
				const V      p = cv.Point(kk), tg = cv.Tangent(kk), r1 = V{ 0, 1, 0 }.Cross(tg).Normalized(), r2 = tg.Cross(r1).Normalized();
				const double ang = std::fmod(sv.wraps, 1.0) * kPi * 2 * (sv.dir ? sv.dir : 1);
				const V      off = r1 * (std::cos(ang) * 0.035) + r2 * (std::sin(ang) * 0.035);
				const Quat   bq = QFromUnit({ 0, 1, 0 }, tg);
				const V      bp = p + off;
				Cyl(spool, { bq, bp }, 0.0045, 0.022, 12);
				Cyl(spool, { bq, bp + bq.Rotate({ 0, 0.012, 0 }) }, 0.012, 0.003, 16);
				Cyl(spool, { bq, bp + bq.Rotate({ 0, -0.012, 0 }) }, 0.012, 0.003, 16);
				for (double r : { 0.0062, 0.0089 }) {
					for (double y = -0.0087; y <= 0.0088; y += 0.0029) {
						Torus(th, { bq * QAxis({ 1, 0, 0 }, kPi / 2), bp + bq.Rotate({ 0, y, 0 }) }, 1, r, 0.00145, 6, 18);
					}
				}
				// the thread running off the bobbin, as thick as the turns it lays
				const V a = p + off.Normalized() * 0.004, d = bp - a;
				Cyl(th, { QFromUnit({ 0, 1, 0 }, d.Normalized()), a + d * 0.5 }, 0.00145, d.Length(), 8);
			}
			if (!th.i.empty()) {
				auto it = MeshItem(std::move(th), 5, nullptr, nullptr, 0x2b2219, 14, 0.05);
				items.push_back(std::move(it));
			}
			if (!spool.i.empty()) {
				items.push_back(MeshItem(std::move(spool), 6, TX.wood, TX.woodN, 0xb89a7a, 10, 0.03));
			}
		}
		// the stand: a post on a foot behind the bow, an arm out to the grip, a leather strap round the grip
		if (!BW.xb) {
			Mesh       wood, leather;
			const V    g = Wp("Bow_MidBone"), lo = Wp(BW.nockLo), up = Wp(BW.nockUp), ax = (up - lo).Normalized();
			V          v = lo - g;
			v -= ax * v.Dot(ax);
			v.y = 0;
			v = v.Normalized();
			const V back = -v;
			V       Pp = g + back * 0.16;
			Pp.y = 0;
			const double ph = g.y + 0.06;
			Box(wood, { {}, { Pp.x, ph / 2, Pp.z } }, { 0.05, ph, 0.05 });
			const Quat fq = QAxis({ 0, 1, 0 }, std::atan2(back.x, back.z));
			Box(wood, { fq, { Pp.x, 0.0175, Pp.z } }, { 0.34, 0.035, 0.07 });
			Box(wood, { fq, { Pp.x, 0.0175, Pp.z } }, { 0.07, 0.035, 0.34 });
			const V A = g + back * 0.08;
			Box(wood, { QAxis({ 0, 1, 0 }, std::atan2(-back.z, back.x)), { A.x, g.y - kHoopDrop, A.z } }, { 0.16, 0.035, 0.03 });
			const Quat sq = QFromUnit({ 0, 0, 1 }, ax);
			for (double dy : { -0.035, 0.035 }) {  // (either side of the arm, centred on it)
				Torus(leather, { sq, { g.x, g.y - kHoopDrop + dy, g.z } }, 1, 0.026, 0.006, 8, 24);
			}
			items.push_back(MeshItem(std::move(wood), 7, TX.wood, TX.woodN, 0xb89a7a, 8, 0.03));
			items.push_back(MeshItem(std::move(leather), 8, nullptr, nullptr, 0x3b2616, 12, 0.05));
		}
		// the gauge: a real tool on the bench, there at every skill
		if (BS.stage == St::Height) {
			const auto F = GaugeFrame();
			const V    g = !BS.gAdjust ? BS.gPos.value_or(GaugeRest()) : F.g;
			const V    dd = F.d * (F.face.Dot(F.v.Cross(F.d)) < 0 ? -1.0 : 1.0);
			const Quat q = QBasis(F.v, dd, F.face);
			const double L = BW.h0;
			Mesh       wood, dark;
			Box(wood, { q, g + q.Rotate({ L / 2, 0, 0 }) }, { L, 0.016, 0.005 });
			Box(wood, { q, g + q.Rotate({ 0.006, 0, 0.001 }) }, { 0.012, 0.075, 0.009 });
			Box(dark, { q, g + q.Rotate({ L - 0.002, 0, 0 }) }, { 0.004, 0.017, 0.0058 });
			for (int i = 1; i < 6; ++i) {
				Box(dark, { q, g + q.Rotate({ L * i / 6, 0.005, 0 }) }, { 0.0012, i % 5 ? 0.006 : 0.01, 0.0056 });
			}
			items.push_back(MeshItem(std::move(wood), 9, TX.wood, TX.woodN, 0xd8c0a0, 14, 0.06));
			items.push_back(MeshItem(std::move(dark), 10, nullptr, nullptr, 0x2a1c12, 12, 0.05));
		}
		// the wax: the puck faces you, its groove along the string, pinched against it; it rocks as you rub
		if (BS.stage == St::Wax) {
			const auto e = StringEnds();
			const V    along = (e.top - e.lo).Normalized();
			V          face = BW.root.q.Rotate({ 0, 0, 1 });
			face = (face - along * face.Dot(along)).Normalized();
			const V    across = face.Cross(along);
			const Quat q = QBasis(across, face, along) * QAxis({ 0, 1, 0 }, Clamp(BS.waxVel * 0.1, -0.3, 0.3));
			V          pos = g_curve.size() > 1 ? Curve(g_curve).Point(BS.waxV) : VLerp(e.lo, e.top, BS.waxV);
			pos += face * 0.0062;
			Mesh m;
			for (const auto& v : g_puck) {
				m.Vert(q.Rotate(v.p) + pos, q.Rotate(v.n), q.Rotate(AnyPerp(v.n)), v.u, v.v);
			}
			m.i = g_puckIdx;
			items.push_back(MeshItem(std::move(m), 11, TX.wax, nullptr, 0xffffff, 18, 0.12));
			if (BS.rubbing) {
				for (int k = 0; k < std::min(3.0, BS.waxSp * 1.5); ++k) {
					if (g_crumbs.size() >= 90) {
						g_crumbs.erase(g_crumbs.begin());
					}
					g_crumbs.push_back({ pos + V{ Rnd(-0.01, 0.01), Rnd(-0.015, 0.015), Rnd(-0.004, 0.01) }, { Rnd(-0.12, 0.12), Rnd(0, 0.15), Rnd(0, 0.12) }, 1.4 });
				}
			}
		}
		for (const auto& it : smithy::Items()) {
			items.push_back(it);
		}
		Scene::SetMeshes(std::move(items));
		// fibres and crumbs: specks
		std::vector<Render3D::Sprite> sprites;
		int  nth = 0;
		auto speck = [&](const Bit& b, int col, double size) {
			Render3D::Sprite s;
			const V          l = ToLab(b.p);
			s.pos[0] = static_cast<float>(l.x), s.pos[1] = static_cast<float>(l.y), s.pos[2] = static_cast<float>(l.z);
			s.size = static_cast<float>(size / kS);
			s.color[0] = ((col >> 16) & 255) / 255.0f, s.color[1] = ((col >> 8) & 255) / 255.0f, s.color[2] = (col & 255) / 255.0f, s.color[3] = 1.0f;
			s.kind = Render3D::Sprite::Kind::Grain;
			s.seed = static_cast<float>(nth++ % 97);
			sprites.push_back(s);
		};
		for (const auto& b : g_fibres) {
			speck(b, 0x8c7656, 0.0012);
		}
		for (const auto& b : g_crumbs) {
			speck(b, 0xa8803a, 0.0014);
		}
		smithy::Fire(sprites);
		Scene::SetSprites(std::move(sprites));
		// a lantern hung by the workbench
		const V lamp = BW.root.q.Rotate({ 0.55, 1.5, 0.9 }) + V{ kBowPos.x, 0, kBowPos.z };
		smithy::Place(Config::Get().lantern ? &lamp : nullptr);
		Scene::SetShadowBox(ToLab(VLerp(kBowPos, BW.root.p, 0.5) + V{ 0, 0.6, 0 }), 100.0f, 100.0f);
	}

	// ---------------------------------------------------------------- the frame: steps, the camera, what's drawn
	void Step(double a_dt)
	{
		if (!g_ready) {
			return;
		}
		g_simT += a_dt;
		CamBasis();
		for (int k = 0; k < 3; ++k) {
			if (g_phase == Phase::Working) {
				BowStep(a_dt / 3);
			} else {
				Loops(0, 1, 0, 1);
			}
		}
		if (spare && spare->t < 6) {
			spare->t += a_dt;
			const auto sp = Spine();
			for (int i = 0; i < 3; ++i) {
				StepCord(*spare, a_dt / 3, &sp);
			}
		}
		StepBits(g_fibres, a_dt, 3, 3, 0.004);
		StepBits(g_crumbs, a_dt, 9.8, 0, 0.01);
		Overlay::RumbleTick();
	}

	void Look(double a_dt)
	{
		if (!g_ready) {
			return;
		}
		const auto [pos, look] = View();
		const double k = 1 - std::exp(-a_dt * 3);
		CAM.pos = VLerp(CAM.pos, pos, k);
		CAM.look = VLerp(CAM.look, look, k);
		const double sh = g_shakeB;
		g_shakeB *= std::exp(-a_dt * 6);
		CAM.eye = CAM.pos + V{ std::sin(g_simT * 0.31) * 0.006 + Rnd(-1, 1) * sh, std::sin(g_simT * 0.47) * 0.004 + Rnd(-1, 1) * sh, 0 };
		CAM.at = CAM.look + V{ 0, Rnd(-1, 1) * sh * 0.5, 0 };
		CamBasis();
		const double fov = CAM.aspect < 1 ? 52.0 : 38.0;
		Scene::SetEye(ToLab(CAM.eye), ToLab(CAM.at), static_cast<float>(fov), true);
		Draw(g_simT);
	}

	// ---------------------------------------------------------------- opening: the bow read in, then set up
	bool Running() { return g_running; }
	void Again() { g_running = true; }
	void Reset()
	{
		g_ready = false;
		g_running = false;
		g_res = {};
		cord.reset();
		spare.reset();
		g_fibres.clear();
		g_crumbs.clear();
		// the camera starts where the grindstone's does, and eases over to the bow
		CAM.pos = FromLab(kViews[0].eye);
		CAM.look = FromLab(kViews[0].look);
		CAM.eye = CAM.pos, CAM.at = CAM.look;
		CamBasis();
	}

	// true once it's set up; false while it's being read; a_fail when it can't be
	bool Prepare(bool& a_fail)
	{
		a_fail = false;
		Scene::SkinInfo si;
		if (P.weapon < 0 || !Scene::Skin(P.weapon, si)) {
			if (g_loadT > 6.0 || P.weapon < 0) {
				spdlog::warn("{}: its skinned mesh couldn't be read - the game's own improvement is kept", g_job.name);
				a_fail = true;
			}
			return false;
		}
		std::string why;
		if (!Build(si, why)) {
			spdlog::warn("{}: {} - the game's own improvement is kept", g_job.name, why);
			a_fail = true;
			return false;
		}
		Scene::DropBoneTris(P.weapon, BW.stringBones);  // its own string: ours is drawn in its place
		g_ready = true;
		g_simT = 0;
		return true;
	}

	// ---------------------------------------------------------------- the controls
	bool g_spaceWas = false;
	void Input()
	{
		const bool pad = Overlay::UsingPad();
		const bool space = Overlay::KeyHeld(0x39);
		if (space && !g_spaceWas && g_phase == Phase::Working && g_running) {
			if (pad) {
				Pluck();  // (the controller's A)
			} else if (BS.stage != St::Brace) {
				LockTune();
			}
		}
		g_spaceWas = space;
		const bool fine = Overlay::KeyHeld(0x2A) || Overlay::KeyHeld(0x36);
		if (const int w = Overlay::TakeWheel(); w && g_phase == Phase::Working && BS.stage == St::Height) {
			for (int i = 0; i < std::abs(w); ++i) {
				Twist(w > 0 ? 1 : -1, fine);
			}
		}
	}
	// a key the controller's grindstone keys don't use: true if it's the bow's
	bool Key(int a_k)
	{
		if (g_phase != Phase::Working || !g_running) {
			return false;
		}
		const bool fine = Overlay::KeyHeld(0x2A) || Overlay::KeyHeld(0x36);
		switch (a_k) {
		case 0x12:  // E
		case 0xC8:  // up
			Twist(1, fine);
			return true;
		case 0x2E:  // (the controller's up)
			if (Overlay::UsingPad()) {
				Twist(1, false);
			}
			return true;
		case 0x10:  // Q
		case 0xD0:  // down
			Twist(-1, fine);
			return true;
		case 0x21:  // F: set the brace height
		case Overlay::kPadTurnKey:  // (the controller's Y)
			LockTune();
			return true;
		default:
			return false;
		}
	}

	// ---------------------------------------------------------------- the interface: the preview's bow HUD
	void Hud(float W, float H)
	{
		if (!g_ready) {
			return;
		}
		auto*        dl = ImGui::GetBackgroundDrawList();
		const bool   legend = Skill() >= 4, pad = Overlay::UsingPad();
		const St     st = BS.stage;
		const double waxM = WaxMean();
		// what's working: the ring round the nock, the lane to pull along, the circle to trace
		{
			const float k = static_cast<float>(H / (2.0 * CAM.th));
			auto        px = [&](const V& p, float& x, float& y, float& perM) {
                const V      d = p - CAM.eye;
                const double z = d.Dot(CAM.f);
                if (z < 1e-3) {
                    return false;
                }
                const auto [sx, sy] = W2S(p);
                x = static_cast<float>(sx * W), y = static_cast<float>(sy * H), perM = static_cast<float>(k / z);
                return true;
			};
			if (cord && !legend) {
				if (BS.caught && BS.laneA && BS.laneB) {
					float ax, ay, am, bx, by, bm;
					if (px(*BS.laneA, ax, ay, am) && px(*BS.laneB, bx, by, bm)) {
						const ImU32  c = BS.drift > 0.05 ? IM_COL32(0xe0, 0x7a, 0x46, 153) : IM_COL32(0xf2, 0xe6, 0xc8, 153);
						const float  len = std::hypot(bx - ax, by - ay), dash = 0.012f * (am + bm) * 0.5f, gap = 0.009f * (am + bm) * 0.5f;
						for (float s = 0; s < len; s += dash + gap) {
							const float e = (std::min)(len, s + dash);
							dl->AddLine(ImVec2(ax + (bx - ax) * s / len, ay + (by - ay) * s / len), ImVec2(ax + (bx - ax) * e / len, ay + (by - ay) * e / len), c, (std::max)(1.0f, g_ui));
						}
					}
				}
				if (BS.ringAt) {
					float x, y, m;
					if (px(*BS.ringAt, x, y, m)) {
						const float  r = static_cast<float>(BS.ringR) * m, a = static_cast<float>(0.22 + 0.5 * BS.ringHot);
						const ImU32  c = BS.caught && BS.drift > 0.05 ? IM_COL32(0xe0, 0x7a, 0x46, 255) : BS.ringHot > 0.95 ? IM_COL32(0xa8, 0xe0, 0x7a, 255) : IM_COL32(0xf2, 0xe6, 0xc8, 255);
						dl->AddCircle(ImVec2(x, y), r * 0.965f, Alpha(c, a), 48, (std::max)(1.0f, r * 0.07f));
					}
				}
			}
			// the guide: a dashed circle round the middle of the string, a bead that follows your turns
			const bool twisting = st == St::Height && BS.gAdjust;
			const bool on = ((st == St::Serve && BS.serve && !BS.serve->done) || twisting) && !legend;
			if (on) {
				const auto [sx, sy] = W2S(st == St::Height && !BW.xb ? BraceTouch() : StringMid());
				const float  x = static_cast<float>(sx * W), y = static_cast<float>(sy * H), R = static_cast<float>(kServeR * H);
				const double w = twisting ? BS.circ.w : BS.serve->w;
				const auto   a = twisting ? BS.circ.a : BS.serve->a;
				const ImU32  c = w > (LEG() ? 2.0 : 2.4) ? IM_COL32(230, 120, 70, 242) : a ? IM_COL32(250, 240, 215, 242) : IM_COL32(250, 240, 215, 191);
				const int    n = 40;
				for (int i = 0; i < n; ++i) {
					const float a0 = i * 2 * static_cast<float>(kPi) / n, a1 = (i + 0.55f) * 2 * static_cast<float>(kPi) / n;
					const ImVec2 p0(x + std::cos(a0) * R, y + std::sin(a0) * R), p1(x + std::cos(a1) * R, y + std::sin(a1) * R);
					dl->AddLine(p0, p1, IM_COL32(0, 0, 0, 200), S(4));
					dl->AddLine(p0, p1, c, S(2));
				}
				const double ang = a ? *a : -kPi / 2;
				const ImVec2 b(x + static_cast<float>(std::cos(ang)) * R, y + static_cast<float>(std::sin(ang)) * R);
				dl->AddCircleFilled(b, S(8), IM_COL32(0, 0, 0, 110));
				dl->AddCircleFilled(b, S(6), IM_COL32(0xf2, 0xe6, 0xc8, 255));
			}
		}
		// #bowtop: the stage and what to do (not for Epic and Legendary work)
		if (!legend) {
			const char* title = st == St::Remove ? N_("Take off the old string") : st == St::Brace ? N_("Fit the new string") : st == St::Height ? N_("Set the brace height") : st == St::Wax ? N_("Wax the new string") : N_("Serve the centre");
			const bool  gaugeRow = !((st == St::Remove || st == St::Brace) || (st == St::Height && !BS.gAdjust));
			std::string bL, bR, sub;
			double      z0 = 0, zw = 0, needle = 0;
			const bool  held0 = BS.heldRaw;
			const char* whereOff1 = BW.xb ? N_("right") : N_("top");
			const char* whereOff2 = BW.xb ? N_("left") : N_("bottom");
			const char* whereOn1 = BW.xb ? N_("left") : N_("bottom");
			const char* whereOn2 = BW.xb ? N_("right") : N_("top");
			const std::string grab = pad ? TrF("hold {} on it", Pad().rt) : Tr("hold the left button on it");
			if (st == St::Brace && BS.seated) {
				sub = Tr("Strung. Let go to carry on.");
			} else if (st == St::Remove || st == St::Brace) {
				switch (BS.ph) {
				case Ph::R1:
					sub = BS.grab >= 0 ? (BS.flaw == Flaw::Stuck && BS.wig < 4 ? Tr("It\xe2\x80\x99s stuck fast in the nock. Wiggle it side to side to work it loose") + (BS.wig ? fmt::format(" ({}/4)", BS.wig) : std::string()) + "."
					                       : BS.flaw == Flaw::Frayed ? Tr("Frayed and shedding. Pull it out of the ring.") : Tr("Pull it out of the ring."))
					                   : TrF("Grab the old string\xe2\x80\x99s {} loop ({}) and pull it out of the ring.", Tr(whereOff1), grab);
					break;
				case Ph::R2:
					sub = BS.grab >= 0 && BS.grab == EndsWhich().off2 ? Tr("Out of the ring and it\xe2\x80\x99s off.")
					                                                  : (BS.snapped ? Tr("It snapped, rotten through. ") : std::string()) + TrF("Now grab the {} loop and pull it out of its ring.", Tr(whereOff2));
					break;
				case Ph::R3:
					sub = Tr("Let go to drop the old string.");
					break;
				case Ph::F1:
					sub = BS.hook1 ? Tr("Keep holding and draw it down the tip into the nock.")
					               : TrF("The new string hangs from your hand. Put its loop over the end of the {} tip, then {} and draw it down into the nock.", Tr(whereOn1),
										 pad ? TrF("hold {}", Pad().rt) : Tr("hold the left button"));
					break;
				case Ph::F2:
					if (BS.caught) {
						sub = BS.drift > 0.05 ? Tr("It\xe2\x80\x99s slipping! Bring it back onto the dashed line.")
						    : BS.over         ? Tr("Too far. Ease off a little.")
						    : BS.seatT > 0    ? Tr("Hold it there, steady\xe2\x80\xa6")
						                      : TrF("Caught. Pull it {}. It\xe2\x80\x99s stiff. Pull along the dashed line.", BW.xb ? Tr("in toward the middle") : Tr("down toward the grip"));
					} else if (BS.slipT > 0) {
						sub = BS.slipWhy == "letgo" ? Tr("You let go, so it sprang off the tip. Catch it again and keep holding.")
						    : BS.slipWhy == "line"  ? Tr("It slipped: you pulled too far out of line. Catch it again and pull along the dashed line.")
						    : BS.slipWhy == "off"   ? Tr("It slipped back off the end of the tip. Catch it again.")
						                            : Tr("It slipped off the tip. Catch it again.");
					} else {
						sub = TrF("Now carry the other loop to the {} tip. Put it over the end, then {} and pull it {} to flex the {}.", Tr(whereOn2),
							pad ? TrF("hold {}", Pad().rt) : Tr("hold the left button"), BW.xb ? Tr("in toward the middle") : Tr("down toward the grip"), BW.xb ? Tr("prod") : Tr("bow"));
					}
					break;
				}
			} else if (st == St::Serve && BS.serve) {
				const auto& sv = *BS.serve;
				needle = sv.wraps / kServeN;
				bL = Tr("bare"), bR = Tr("served");
				sub = sv.done ? (sv.gaps ? (sv.gaps > 1 ? TrF("Served, with {} loose turns.", sv.gaps) : Tr("Served, with 1 loose turn.")) : Tr("Served tight."))
				    : sv.w > (LEG() ? 2.0 : 2.4) ? Tr("Too fast. The turns are gapping.")
				    : sv.wraps > 0               ? Tr("Keep circling, steady.")
				    : pad                        ? TrF("Hold {} and circle the stick round the dashed ring to wind the thread on.", Pad().rt)
				                                 : Tr("Hold the left button and trace the dashed ring round the middle of the string to wind the thread on. Steady, not fast.");
			} else if (st == St::Height) {
				z0 = 0.35, zw = 0.30, needle = Clamp(0.5 + BS.hErr * 3, 0, 1);
				bL = Tr("too low"), bR = Tr("too high");
				const std::string drag = pad ? TrF("hold {} and circle the stick", Pad().rt) : Tr("hold the left button and circle");
				const int         off = static_cast<int>(std::round(std::abs(BS.hErr) * 100));
				sub = !BS.gAdjust ? (BS.gGrab ? Tr("Set it against the grip.") : Tr("Pick up the bracing gauge (hold the left button on it) and set it against the grip."))
				    : std::abs(BS.hErr) <= 0.05
				        ? (std::abs(BS.hErr) <= 0.006 && !LEG() ? (held0 ? Tr("Right on the notch. Let go to set it.") : Tr("Right on the notch. Setting it\xe2\x80\xa6"))
				           : held0 ? (LEG() ? Tr("Close. Let go to set it, or keep twisting to get it closer.") : TrF("Close ({}% off). Let go to set it, or keep twisting to get it closer.", off))
				                   : TrF("Close enough. Setting it at {}% off\xe2\x80\xa6", off))
				    : BS.hErr < 0 ? TrF("Too low: {} clockwise to twist the string shorter, until it touches the notch.", drag)
				                  : TrF("Too high: {} anticlockwise to take twists out, back to the notch.", drag);
			} else {
				needle = waxM;
				bL = Tr("bare"), bR = Tr("waxed");
				sub = BW.xb ? Tr("Hold and rub the wax back and forth along the whole string.") : Tr("Hold and rub the wax up and down the whole string.");
			}
			if (BS.waitRelease && BS.heldRaw) {
				sub = Tr("Done. Let go to carry on.");
			}
			const float w = (std::min)(S(460), W * 0.9f), x0 = W * 0.5f - w * 0.5f, y0 = S(70);
			const float h = S(8) + F.g30->FontSize * 1.2f + (gaugeRow ? S(8) + S(12) + S(4) : 0.0f) + S(4) + F.g17->FontSize * 1.45f * 2 + S(10);
			Band(dl, ImVec2(x0, y0), ImVec2(x0 + w, y0 + h));
			float y = y0 + S(8);
			RichC(dl, F.g30, W * 0.5f, y, kInkC, kInkC, Tr(title));
			y += F.g30->FontSize * 1.2f;
			if (gaugeRow) {
				y += S(8);
				const float ew = S(52), gap = S(10), tx0 = x0 + S(18) + ew + gap, tx1 = x0 + w - S(18) - ew - gap, th = S(12);
				dl->AddText(F.g14, F.g14->FontSize, ImVec2(x0 + S(18), y + (th - F.g14->FontSize) * 0.5f), kDimC, bL.c_str());
				dl->AddText(F.g14, F.g14->FontSize, ImVec2(tx1 + gap, y + (th - F.g14->FontSize) * 0.5f), kDimC, bR.c_str());
				dl->AddRectFilled(ImVec2(tx0, y), ImVec2(tx1, y + th), IM_COL32(0, 0, 0, 140));
				if (zw > 0) {
					dl->AddRectFilled(ImVec2(tx0 + (tx1 - tx0) * static_cast<float>(z0), y), ImVec2(tx0 + (tx1 - tx0) * static_cast<float>(z0 + zw), y + th), IM_COL32(159, 211, 138, 140));
				}
				dl->AddRect(ImVec2(tx0, y), ImVec2(tx1, y + th), IM_COL32(255, 255, 255, 51));
				const float nx = tx0 + (tx1 - tx0) * static_cast<float>(Clamp(needle, 0, 1));
				dl->AddRectFilled(ImVec2(nx - S(3), y - S(6)), ImVec2(nx + S(3), y + th + S(6)), IM_COL32(0, 0, 0, 90));
				dl->AddRectFilled(ImVec2(nx - S(2), y - S(6)), ImVec2(nx + S(2), y + th + S(6)), IM_COL32(255, 255, 255, 255));
				y += th + S(4);
			}
			y += S(4);
			// the line under it: wrapped to the band, centred
			{
				const float       wrap = w - S(36);
				std::vector<std::string> lines;
				std::string       cur, word;
				std::istringstream ss(sub);
				while (ss >> word) {
					const std::string t = cur.empty() ? word : cur + " " + word;
					if (TW(F.g17, t) > wrap && !cur.empty()) {
						lines.push_back(cur);
						cur = word;
					} else {
						cur = t;
					}
				}
				if (!cur.empty()) {
					lines.push_back(cur);
				}
				for (const auto& l : lines) {
					RichC(dl, F.g17, W * 0.5f, y, Alpha(kInkC, 0.9f), Alpha(kInkC, 0.9f), l);
					y += F.g17->FontSize * 1.45f;
				}
			}
		}
		// #bowcond: the steps, the wax, the limb
		{
			const float w = (std::min)(S(460), W * 0.86f), x0 = W * 0.5f - w * 0.5f, padX = S(16);
			const float rowH = S(7) + S(20) + S(7), stepsH = F.g16->FontSize * 1.45f + S(6), subH = S(20);
			const float h = S(10) + stepsH + rowH * 2 + (legend ? subH + S(4) : 0.0f) + S(10), y0 = H - S(18) - h;
			g_panelTop = y0;
			Band(dl, ImVec2(x0, y0), ImVec2(x0 + w, y0 + h));
			float y = y0 + S(10);
			{
				struct Stp
				{
					const char* l;
					bool        ok, cur;
				};
				const Stp steps[5] = { { N_("Remove"), !BS.old, st == St::Remove }, { N_("Fit"), BS.seated, st == St::Brace }, { N_("Brace height"), BS.locked, st == St::Height },
					{ N_("Wax"), BS.done, st == St::Wax }, { N_("Serve"), BS.serve && BS.serve->done, st == St::Serve } };
				std::vector<std::pair<std::string, ImU32>> parts;
				float total = 0;
				for (int i = 0; i < 5; ++i) {
					const auto&       s = steps[i];
					const std::string t = fmt::format("{}. {}{}", i + 1, Tr(s.l), s.ok ? " \xe2\x9c\x93" : "");
					parts.push_back({ t, s.ok ? IM_COL32(0xcf, 0xe0, 0xb0, 255) : s.cur ? kInkC : Alpha(kInkC, 0.6f) });
					total += TW(F.g16, t) + (i ? S(14) : 0.0f);
				}
				float x = W * 0.5f - total * 0.5f;
				for (const auto& [t, c] : parts) {
					ShText(dl, F.g16, ImVec2(x, y), c, t);
					x += TW(F.g16, t) + S(14);
				}
				y += stepsH;
			}
			y += S(7);
			const float lx = x0 + padX, bx = lx + S(74) + S(10), vx = x0 + w - padX - S(60), bw = vx - S(10) - bx;
			dl->AddText(F.g15, F.g15->FontSize, ImVec2(lx, y + (S(20) - F.g15->FontSize) * 0.5f), kDimC, Tr("Wax").c_str());
			BarP(dl, bx, y + S(3), bw, S(14), static_cast<float>(waxM), kInkC);
			{
				const std::string v = fmt::format("{}%", static_cast<int>(std::round(waxM * 100)));
				dl->AddText(F.g15, F.g15->FontSize, ImVec2(vx + S(60) - TW(F.g15, v), y + (S(20) - F.g15->FontSize) * 0.5f), kInkC, v.c_str());
			}
			y += rowH;
			dl->AddText(F.g15, F.g15->FontSize, ImVec2(lx, y + (S(20) - F.g15->FontSize) * 0.5f), kDimC, Tr("Limb").c_str());
			{
				// the strain: a bar filled grey, through gold, to burnt orange
				const float yy = y + S(5), hh = S(10), fv = static_cast<float>(Clamp(BS.strain, 0, 1));
				dl->AddRectFilled(ImVec2(bx, yy), ImVec2(bx + bw, yy + hh), IM_COL32(255, 255, 255, 18));
				const float fw = bw * fv;
				if (fw > 0.5f) {
					const ImU32 c0 = IM_COL32(0x8a, 0x8a, 0x8a, 255), c1 = IM_COL32(0xe8, 0xcf, 0x7a, 255), c2 = IM_COL32(0xb8, 0x6a, 0x2a, 255);
					dl->AddRectFilledMultiColor(ImVec2(bx, yy), ImVec2(bx + fw * 0.5f, yy + hh), c0, c1, c1, c0);
					dl->AddRectFilledMultiColor(ImVec2(bx + fw * 0.5f, yy), ImVec2(bx + fw, yy + hh), c1, c2, c2, c1);
				}
				dl->AddRect(ImVec2(bx, yy), ImVec2(bx + bw, yy + hh), IM_COL32(255, 255, 255, 31));
				const std::string v = Tr(BS.strain < 0.15 ? N_("sound") : BS.strain < 0.5 ? N_("stressed") : N_("overstressed"));
				dl->AddText(F.g15, F.g15->FontSize, ImVec2(vx + S(60) - TW(F.g15, v), y + (S(20) - F.g15->FontSize) * 0.5f), kInkC, v.c_str());
			}
			y += rowH;
			if (legend) {
				const char* l = st == St::Height ? (!BS.gAdjust ? N_("Legendary work: no guides. Set the gauge against the grip.") : N_("Legendary work: no guides. Twist until the string touches the notch."))
				                                 : N_("Legendary work: no guide. Feel the bend.");
				RichC(dl, F.g14, W * 0.5f, y + S(4), kLegend, kLegend, Tr(l), false);
			}
		}
	}

	// the keys, bottom right (the preview's)
	void KeyLines(std::vector<std::vector<std::pair<std::string, bool>>>& a_lines)
	{
		auto       L = [&](std::initializer_list<std::pair<std::string, bool>> l) { a_lines.emplace_back(l); };
		const bool pad = Overlay::UsingPad();
		if (pad) {
			L({ { Tr("Grab a loop"), false }, { Pad().rt, true }, { Tr("(hold)") + " \xc2\xb7 " + Tr("Your hand"), false }, { Tr("Left stick"), true } });
			L({ { Tr("Out of the ring = off, into the ring = on"), false } });
			L({ { Tr("Brace height"), false }, { Pad().rt, true }, { Tr("+ circle the stick"), false } });
			L({ { Tr("Rub the wax"), false }, { Pad().rt, true }, { Tr("+ stick") + " \xc2\xb7 " + Tr("Done"), false }, { Pad().menu, true }, { "\xc2\xb7 " + Tr("Stop"), false }, { Pad().b, true } });
		} else {
			L({ { Tr("Grab a loop: hold"), false }, { "LMB", true }, { Tr("on it") + " \xc2\xb7 " + Tr("Out of the ring = off, into the ring = on"), false } });
			L({ { Tr("Brace height: circle"), false }, { "LMB", true }, { Tr("clockwise = shorter, anticlockwise = longer"), false } });
			L({ { Tr("Rub the wax"), false }, { "LMB", true }, { (BW.xb ? Tr("+ drag left and right") : Tr("+ drag up and down")) + " \xc2\xb7 " + Tr("Done"), false }, { "Enter", true },
				{ "\xc2\xb7 " + Tr("Stop"), false }, { "Tab", true } });
		}
	}

	// ---- #res: the bow's result, on the same card as the blade's
	void Result(float W, float H)
	{
		Card c;
		const auto& r = g_res;
		const int   idx = r.tier;
		c.tierI = idx < 0 ? -1 : (std::min)(idx, 5);
		c.past = idx > 5;
		c.allowed = std::clamp(Skill(), 0, 5);
		c.rule = r.rule;
		c.verdict = r.verdict;
		c.rows = { { N_("Fitted"), r.fit }, { N_("Brace height"), r.height }, { N_("Waxed"), r.waxM }, { N_("Served"), r.served }, { N_("Limb kept sound"), r.sound } };
		c.again = Tr("Keep working this bow");
		c.full = r.full;
		c.overall = r.overall;
		DrawCard(c, W, H);
	}
}
