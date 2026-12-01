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

	// the sky's two looks: by day blue overhead, paler to the horizon, with soft clouds; by night deep blue and stars
	ID3D11ShaderResourceView *g_skyDay = nullptr, *g_skyNight = nullptr;
	double Noise2(double x, double y, int per)
	{
		auto h = [per](int i, int j) {
			i = ((i % per) + per) % per;
			std::uint32_t n = static_cast<std::uint32_t>(i * 374761393 + j * 668265263);
			n = (n ^ (n >> 13)) * 1274126177u;
			return ((n ^ (n >> 16)) & 0xFFFF) / 65535.0;
		};
		const int    xi = static_cast<int>(std::floor(x)), yi = static_cast<int>(std::floor(y));
		const double fx = x - xi, fy = y - yi, u = fx * fx * (3 - 2 * fx), v = fy * fy * (3 - 2 * fy);
		return Lerp(Lerp(h(xi, yi), h(xi + 1, yi), u), Lerp(h(xi, yi + 1), h(xi + 1, yi + 1), u), v);
	}
	void MakeSky()
	{
		if (g_skyDay && g_skyNight) {
			return;
		}
		const int                 W = 256, H = 128;
		std::vector<std::uint8_t> day(W * H * 4), night(W * H * 4);
		std::mt19937              rr(3);
		std::uniform_real_distribution<double> U01(0, 1);
		for (int y = 0; y < H; ++y) {
			const double v = static_cast<double>(y) / (H - 1);  // 0 overhead .. 1 the horizon
			for (int x = 0; x < W; ++x) {
				double c = 0, amp = 0.5, f = 4;
				for (int o = 0; o < 5; ++o) {
					c += Noise2(x / static_cast<double>(W) * f, y / static_cast<double>(H) * f * 0.5, static_cast<int>(f)) * amp;
					amp *= 0.5, f *= 2;
				}
				const double cloud = Smooth(0.5, 0.78, c) * Smooth(0.0, 0.35, v) * (1.0 - Smooth(0.8, 1.0, v));
				const double dz[3] = { 0.27, 0.45, 0.74 }, dh[3] = { 0.73, 0.80, 0.86 };
				const double nz[3] = { 0.015, 0.02, 0.05 }, nh[3] = { 0.05, 0.06, 0.09 };
				const double k = std::pow(v, 1.6);
				for (int ch = 0; ch < 3; ++ch) {
					const double d = dz[ch] + (dh[ch] - dz[ch]) * k;
					day[(y * W + x) * 4 + ch] = bow::C8(d + (0.95 - d) * cloud * 0.85);
					const double n = nz[ch] + (nh[ch] - nz[ch]) * k;
					night[(y * W + x) * 4 + ch] = bow::C8(n + (0.07 - n) * cloud * 0.5);
				}
				day[(y * W + x) * 4 + 3] = night[(y * W + x) * 4 + 3] = 255;
			}
		}
		for (int i = 0; i < 380; ++i) {  // stars, fewer toward the horizon
			const int x = static_cast<int>(U01(rr) * W), y = static_cast<int>(std::pow(U01(rr), 1.6) * H * 0.85);
			const double b = 0.4 + U01(rr) * 0.6;
			for (int ch = 0; ch < 3; ++ch) {
				night[(y * W + x) * 4 + ch] = bow::C8(b * (ch == 2 ? 1.0 : 0.92));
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
				const int  rings = 16, segs = 48;
				const double Rd = 34.0;
				const int  b0 = m.base();
				for (int j = 0; j <= rings; ++j) {
					const double el = static_cast<double>(j) / rings * kPi / 2 - 0.08;
					for (int i = 0; i <= segs; ++i) {
						const double az = static_cast<double>(i) / segs * 2 * kPi;
						const V      d{ std::cos(el) * std::cos(az), std::sin(el), std::cos(el) * std::sin(az) };
						m.Vert(V{ 0, 0, 0 } + d * Rd, -d, { -std::sin(az), 0, std::cos(az) }, static_cast<double>(i) / segs * 2.0, 1.0 - static_cast<double>(j) / rings);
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
	double Day()
	{
		auto*        cal = RE::Calendar::GetSingleton();
		const double h = cal ? cal->GetHour() : 12.0;
		return Smooth(5.0, 8.0, h) * (1.0 - Smooth(17.5, 20.5, h));
	}
	void Place(const V* a_lamp)
	{
		MakeItems();
		Render3D::Frame f;
		f.own = true;
		auto*        cal = RE::Calendar::GetSingleton();
		const double hour = cal ? cal->GetHour() : 12.0, day = Day();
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
