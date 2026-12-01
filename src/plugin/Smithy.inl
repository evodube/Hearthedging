// Hearthedging - sharpen by hand at Skyrim's grindstone.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
//
// The smithy round the grindstone at night, as the preview's: a dirt floor, a stone wall and its posts behind, the
// forge glowing back to the left (its fire the light that throws the shadows), the anvil, the bench and a bucket, the
// dark closing in. The game's own meshes and textures; the floor, wall and posts made here.
//
// Included inside Grind.cpp's anonymous namespace, after Bow.inl (its mesh helpers and the preview's world).

namespace smithy
{
	using bow::V;
	using bow::ToLab;
	using bow::kQA;
	using bow::kQC;
	using bow::QAxis;
	using bow::DirLab;

	std::vector<Render3D::Item> g_items;  // the floor, the wall, the posts (made once)
	const std::vector<Render3D::Item>& Items() { return g_items; }
	std::vector<Scene::Id>      g_props;
	const V                     kFire{ -1.9, 0.95, -4.6 };  // the forge's fire (the preview's world)

	Scene::Id Prop(std::initializer_list<const char*> a_paths, const V& a_pos, const Quat& a_q)
	{
		for (const char* p : a_paths) {
			const auto id = Scene::Add(p);
			if (id >= 0) {
				Scene::Place(id, ToLab(a_pos), kQA * a_q * kQC, 1.0f);
				g_props.push_back(id);
				return id;
			}
		}
		return -1;
	}

	void Build()
	{
		g_props.clear();
		g_items.clear();
		const Quat none{};
		auto       ry = [](double a) { return QAxis({ 0, 1, 0 }, a); };
		// the forge without its own fire, smoke and shading over the coals (ours burns in their place), or its bellows and
		// their rope, pulleys and handle
		if (const auto id = Prop({ "clutter\\blacksmith\\blacksmithforge01\\blacksmithforge01.nif", "clutter\\blacksmith\\blacksmithforge01.nif" }, { -1.9, 0, -4.6 }, ry(0.35)); id >= 0) {
			Scene::HideShapes(id, { "fire", "ember", "flame", "smoke", "glow", "fx", "bellows", "coal", "shading", "warp", "rope", "pulley", "handle" });
		}
		Prop({ "clutter\\blacksmith\\blacksmithanvil01.nif" }, { -1.55, 0, -1.6 }, ry(0.75));
		Prop({ "clutter\\blacksmith\\blacksmithnovicehammer01.nif" }, { -1.42, 0.865, -1.7 }, QAxis({ 1, 0, 0 }, kPi / 2) * QAxis({ 0, 0, 1 }, 0.4));
		Prop({ "clutter\\blacksmith\\blacksmithnovicetongs01.nif" }, { -1.7, 0.852, -1.53 }, ry(1.2));
		Prop({ "clutter\\blacksmith\\blacksmithworkbench01.nif" }, { 1.55, 0, -1.65 }, ry(-0.5));
		(void)none;
	}

	// the sky's two looks: by day blue overhead, paler to the horizon, with clouds; by night deep blue and stars. The
	// clouds lie on a layer high overhead, seen in perspective (smaller and closer together toward the horizon), so the
	// texture runs once round the dome: across, all the way round; down, from overhead to the horizon
	ID3D11ShaderResourceView *g_skyDay = nullptr, *g_skyNight = nullptr;
	double Hash2(int i, int j)
	{
		std::uint32_t n = static_cast<std::uint32_t>(i) * 374761393u + static_cast<std::uint32_t>(j) * 668265263u;
		n = (n ^ (n >> 13)) * 1274126177u;
		return ((n ^ (n >> 16)) & 0xFFFF) / 65535.0;
	}
	double Noise2(double x, double y)
	{
		const int    xi = static_cast<int>(std::floor(x)), yi = static_cast<int>(std::floor(y));
		const double fx = x - xi, fy = y - yi, u = fx * fx * (3 - 2 * fx), v = fy * fy * (3 - 2 * fy);
		return Lerp(Lerp(Hash2(xi, yi), Hash2(xi + 1, yi), u), Lerp(Hash2(xi, yi + 1), Hash2(xi + 1, yi + 1), u), v);
	}
	double Fbm(double x, double y)
	{
		double c = 0, amp = 0.5, f = 1;
		for (int o = 0; o < 6; ++o) {
			c += Noise2(x * f + o * 17.3, y * f - o * 9.1) * amp;
			amp *= 0.5, f *= 2.03;
		}
		return c;
	}
	void MakeSky()
	{
		if (g_skyDay && g_skyNight) {
			return;
		}
		const int                 W = 1024, H = 256;
		std::vector<std::uint8_t> day(W * H * 4), night(W * H * 4);
		std::mt19937              rr(3);
		std::uniform_real_distribution<double> U01(0, 1);
		for (int y = 0; y < H; ++y) {
			const double v = (y + 0.5) / H;               // 0 overhead .. 1 the horizon
			const double el = (1.0 - v) * kPi / 2;         // its height above the horizon
			const double dist = 1.0 / std::max(std::tan(el), 0.04);  // how far off the cloud layer is, seen there
			const double haze = Smooth(0.82, 1.0, v);      // the clouds thin into the haze at the horizon
			const double k = std::pow(v, 1.5);
			for (int x = 0; x < W; ++x) {
				const double az = (x + 0.5) / W * 2 * kPi;
				const double px = std::cos(az) * dist * 2.2, py = std::sin(az) * dist * 2.2;
				const double c = Fbm(px + 40.0, py + 40.0);
				const double cover = Smooth(0.47, 0.68, c) * (1.0 - haze);
				const double dense = Smooth(0.6, 0.85, c);
				const double dz[3] = { 0.22, 0.42, 0.76 }, dh[3] = { 0.70, 0.78, 0.86 };
				const double nz[3] = { 0.012, 0.018, 0.045 }, nh[3] = { 0.045, 0.055, 0.085 };
				for (int ch = 0; ch < 3; ++ch) {
					const double sky = dz[ch] + (dh[ch] - dz[ch]) * k;
					const double cloud = (ch == 2 ? 0.97 : 0.95) * (1.0 - 0.28 * dense);  // white tops, greyer where thick
					day[(y * W + x) * 4 + ch] = bow::C8(sky + (cloud - sky) * cover);
					const double n = nz[ch] + (nh[ch] - nz[ch]) * k;
					night[(y * W + x) * 4 + ch] = bow::C8(n + (0.06 - n) * cover * 0.6);
				}
				day[(y * W + x) * 4 + 3] = night[(y * W + x) * 4 + 3] = 255;
			}
		}
		for (int i = 0; i < 1400; ++i) {  // stars, fewer toward the horizon
			const int    x = static_cast<int>(U01(rr) * W), y = static_cast<int>(std::pow(U01(rr), 1.4) * H * 0.9);
			const double b = 0.35 + U01(rr) * 0.65;
			for (int ch = 0; ch < 3; ++ch) {
				auto& px = night[(y * W + x) * 4 + ch];
				px = std::max(px, bow::C8(b * (ch == 2 ? 1.0 : 0.9)));
			}
		}
		if (!g_skyDay) {
			g_skyDay = Render3D::MakeTexture(W, H, day);
		}
		if (!g_skyNight) {
			g_skyNight = Render3D::MakeTexture(W, H, night);
		}
	}

	// the floor, the walls and the sky: made once the textures are there
	void MakeItems()
	{
		if (!g_items.empty()) {
			return;
		}
		auto* dirt = Scene::Texture("textures\\landscape\\dirt02.dds");
		auto* dirtN = Scene::Texture("textures\\landscape\\dirt02_n.dds");
		auto* wall = Scene::Texture("textures\\architecture\\farmhouse\\stonewall01.dds");
		auto* wallN = Scene::Texture("textures\\architecture\\farmhouse\\stonewall01_n.dds");
		{
			bow::Mesh m;  // the floor: 40 m across, the dirt repeated 18 times
			const Quat q{};
			const int  b0 = m.base();
			for (int k = 0; k < 4; ++k) {
				const double x = (k == 1 || k == 2) ? 20 : -20, z = k >= 2 ? 20 : -20;
				m.Vert({ x, 0, z }, { 0, 1, 0 }, { 1, 0, 0 }, (x + 20) / 40 * 18, (z + 20) / 40 * 18);
			}
			m.Tri(b0, b0 + 2, b0 + 1);
			m.Tri(b0, b0 + 3, b0 + 2);
			(void)q;
			auto it = bow::MeshItem(std::move(m), 100, dirt, dirtN, 0xffffff, 6, 0.0);
			it.shadow = false;
			g_items.push_back(std::move(it));
		}
		{
			// the stone wall behind the forge, carried round: a yard closed in on every side (the stones as the preview's,
			// about 4 courses to every 11 m along and 1.3 up its height)
			struct Wall
			{
				V    at, size;
				bool alongX;
			};
			const Wall walls[4] = { { { 0.0, 1.6, -6.6 }, { 20.6, 3.2, 0.6 }, true }, { { 0.0, 1.6, 10.0 }, { 20.6, 3.2, 0.6 }, true },
				{ { -10.0, 1.6, 1.7 }, { 0.6, 3.2, 17.2 }, false }, { { 10.0, 1.6, 1.7 }, { 0.6, 3.2, 17.2 }, false } };
			int key = 101;
			for (const auto& w : walls) {
				bow::Mesh m;
				bow::Box(m, { Quat{}, w.at }, w.size);
				auto it = bow::MeshItem(std::move(m), key++, wall, wallN, 0xffffff, 6, 0.02);
				const double len = w.alongX ? w.size.x : w.size.z;
				// (a box's long faces run x then y along a wall across, y then z along one down the side)
				it.uv[0] = static_cast<float>(w.alongX ? len * 4.0 / 11.0 : 1.3);
				it.uv[1] = static_cast<float>(w.alongX ? 1.3 : len * 4.0 / 11.0);
				g_items.push_back(std::move(it));
			}
		}
		{
			// the sky over it: a dome, its colour by the hour (day: blue, paler at the horizon, clouds; night: dark)
			MakeSky();
			if (g_skyDay && g_skyNight) {
				bow::Mesh  m;
				const int  rings = 24, segs = 64;
				const double Rd = 34.0;
				const int  b0 = m.base();
				for (int j = 0; j <= rings; ++j) {
					const double el = static_cast<double>(j) / rings * kPi / 2 - 0.08;
					for (int i = 0; i <= segs; ++i) {
						const double az = static_cast<double>(i) / segs * 2 * kPi;
						const V      d{ std::cos(el) * std::cos(az), std::sin(el), std::cos(el) * std::sin(az) };
						m.Vert(V{ 0, 0, 0 } + d * Rd, -d, { -std::sin(az), 0, std::cos(az) }, static_cast<double>(i) / segs, 1.0 - std::max(0.0, el) / (kPi / 2));
					}
				}
				for (int j = 0; j < rings; ++j) {
					for (int i = 0; i < segs; ++i) {
						const int a = b0 + j * (segs + 1) + i, b = a + segs + 1;
						m.Tri(a, b, a + 1);
						m.Tri(b, b + 1, a + 1);
					}
				}
				auto it = bow::MeshItem(std::move(m), 120, g_skyDay, nullptr, 0xffffff, 1, 0.0);
				it.unlit = true;
				it.shadow = false;
				it.lift[3] = 0.0f;
				g_items.push_back(std::move(it));
			}
		}
		if (!dirt || !g_skyDay || !g_skyNight) {
			g_items.clear();  // (the textures aren't there yet: again next frame)
		}
	}

	double Lin(int a_c) { return std::pow(a_c / 255.0, 2.2); }

	// The place and its light, each frame, by the game's own time of day: by night the preview's (the forge's fire the
	// light that throws the shadows, from behind and to the left, low; a cold night fill; the dark closing in), by day
	// the sun across the sky and a daylit haze, dawn and dusk between. A lantern too, if asked.
	// the hour the smithy is lit by: the game's own, or always day or always night (the settings)
	double Hour()
	{
		switch (Config::Get().light) {
		case 1:
			return 13.0;
		case 2:
			return 23.0;
		default:
			{
				auto* cal = RE::Calendar::GetSingleton();
				return cal ? cal->GetHour() : 12.0;
			}
		}
	}
	double Day()
	{
		const double h = Hour();
		return Smooth(5.0, 8.0, h) * (1.0 - Smooth(17.5, 20.5, h));
	}
	void Place(const V* a_lamp)
	{
		MakeItems();
		Render3D::Frame f;
		f.own = true;
		const double hour = Hour(), day = Day();
		auto mix = [day](double a, double b) { return static_cast<float>(a + (b - a) * day); };
		// the backdrop and the fog: night's dark, the day's pale haze
		const double nightBg[3] = { 0.024, 0.031, 0.043 }, dayBg[3] = { 0.58, 0.66, 0.74 };
		const double nightFog[3] = { Lin(0x06), Lin(0x08), Lin(0x0b) }, dayFog[3] = { 0.30, 0.38, 0.48 };
		for (int k = 0; k < 3; ++k) {
			f.backdrop[k] = mix(nightBg[k], dayBg[k]);
			f.fogColor[k] = mix(nightFog[k], dayFog[k]);
		}
		f.fog = static_cast<float>((0.085 + (0.035 - 0.085) * day) * he::kUnit);  // the preview's FogExp2 (0.085 a metre), thinner by day
		// the key light: the forge's fire by night, the sun by day (east in the morning, west in the evening)
		const V      fireDir = DirLab(V{ -1.9, 1.35, -4.3 } - V{ 0, 0.6, 0 }).Normalized();
		const double t = std::clamp((hour - 6.0) / 12.0, 0.0, 1.0) * kPi;
		const V      sunDir = V{ -std::cos(t) * 0.8, 0.45, std::sin(t) * 1.1 + 0.25 }.Normalized();
		const V      toKey = (fireDir * (1 - day) + sunDir * day).Normalized();
		f.keyDir[0] = static_cast<float>(toKey.x), f.keyDir[1] = static_cast<float>(toKey.y), f.keyDir[2] = static_cast<float>(toKey.z);
		const double flick = 0.92 + 0.08 * std::sin(g_clock * 7.3) * std::sin(g_clock * 3.1 + 1.0);
		const double kk = 1.25 * flick, low = 1.0 - std::abs(std::cos(t)) * 0.45;  // (a low sun warmer and dimmer)
		const double fire[3] = { Lin(0xff) * kk, Lin(0x8a) * kk, Lin(0x3c) * kk }, sun[3] = { 1.65 * low, 1.52 * low * low, 1.32 * low * low * low };
		const double nSky[3] = { Lin(0x3b) * 0.9, Lin(0x47) * 0.9, Lin(0x66) * 0.9 }, dSky[3] = { 0.42, 0.5, 0.62 };
		const double nGnd[3] = { Lin(0x1c) * 0.6, Lin(0x14) * 0.6, Lin(0x0e) * 0.6 }, dGnd[3] = { 0.16, 0.13, 0.1 };
		for (int k = 0; k < 3; ++k) {
			f.keyColor[k] = mix(fire[k], sun[k]);
			f.sky[k] = mix(nSky[k], dSky[k]);
			f.ground[k] = mix(nGnd[k], dGnd[k]);
		}
		if (a_lamp) {
			const V l = ToLab(*a_lamp);
			const double lk = 1.6 * (1.0 - 0.6 * day);
			f.lamp[0] = static_cast<float>(l.x), f.lamp[1] = static_cast<float>(l.y), f.lamp[2] = static_cast<float>(l.z), f.lamp[3] = static_cast<float>(4.0 / he::kUnit);
			f.lampColor[0] = static_cast<float>(Lin(0xff) * lk), f.lampColor[1] = static_cast<float>(Lin(0xc8) * lk), f.lampColor[2] = static_cast<float>(Lin(0x96) * lk);
		}
		Scene::SetPlace(f);
		for (auto& it : g_items) {
			if (it.unlit) {
				// the day's sky by day (dimmer and warmer toward dawn and dusk), the night's by night
				const bool d = day >= 0.35;
				it.diffuse = d ? g_skyDay : g_skyNight;
				const double k = d ? Smooth(0.35, 1.0, day) : 1.0;
				it.tint[0] = static_cast<float>(d ? 0.55 + 0.45 * k : 1.0);
				it.tint[1] = static_cast<float>(d ? 0.42 + 0.58 * k : 1.0);
				it.tint[2] = static_cast<float>(d ? 0.36 + 0.64 * k : 1.0);
			}
		}
		Scene::SetFire(ToLab(kFire), 1.0f);
		const float fk = static_cast<float>(1.0 - 0.5 * day);
		Scene::SetFireColor(1.2f * fk, 0.24f * fk, 0.04f * fk, static_cast<float>(10.0 / he::kUnit));
	}

	// the forge's fire: flames licking over the coals, a glow, embers rising
	void Fire(std::vector<Render3D::Sprite>& a_out)
	{
		static std::mt19937 rr(5);
		std::uniform_real_distribution<double> U01(0, 1);
		const V bed = ToLab(V{ -1.9, 0.82, -4.6 });
		for (int i = 0; i < 7; ++i) {
			Render3D::Sprite s;
			const double a = i * 0.9, r = 0.12 / he::kUnit * (i % 3) / 2.0;
			s.pos[0] = static_cast<float>(bed.x + std::cos(a) * r), s.pos[1] = static_cast<float>(bed.y + std::sin(a) * r), s.pos[2] = static_cast<float>(bed.z);
			s.size = static_cast<float>(0.13 / he::kUnit);
			s.stretch = 1.6f;
			s.color[0] = 1.0f, s.color[1] = 0.8f, s.color[2] = 0.6f, s.color[3] = 0.9f;
			s.kind = Render3D::Sprite::Kind::Flame;
			s.seed = static_cast<float>(i * 1.7);
			a_out.push_back(s);
		}
		Render3D::Sprite g;
		g.pos[0] = static_cast<float>(bed.x), g.pos[1] = static_cast<float>(bed.y), g.pos[2] = static_cast<float>(bed.z + 0.1 / he::kUnit);
		g.size = static_cast<float>(0.9 / he::kUnit);
		g.color[0] = 1.0f, g.color[1] = 0.45f, g.color[2] = 0.15f, g.color[3] = 0.55f;
		g.kind = Render3D::Sprite::Kind::Glow;
		a_out.push_back(g);
		for (int i = 0; i < 10; ++i) {  // embers drifting up out of it
			const double ph = std::fmod(g_clock * 0.35 + i * 0.137, 1.0);
			Render3D::Sprite e;
			e.pos[0] = static_cast<float>(bed.x + std::sin(i * 2.3 + g_clock) * 0.15 / he::kUnit);
			e.pos[1] = static_cast<float>(bed.y + std::cos(i * 1.7) * 0.12 / he::kUnit);
			e.pos[2] = static_cast<float>(bed.z + ph * 1.1 / he::kUnit);
			e.size = static_cast<float>(0.006 / he::kUnit);
			e.color[0] = 1.0f, e.color[1] = 0.5f, e.color[2] = 0.12f, e.color[3] = static_cast<float>(1.0 - ph);
			e.kind = Render3D::Sprite::Kind::Ember;
			a_out.push_back(e);
		}
		(void)U01;
	}
}
