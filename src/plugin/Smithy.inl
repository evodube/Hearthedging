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
		Prop({ "clutter\\blacksmith\\blacksmithforge01\\blacksmithforge01.nif", "clutter\\blacksmith\\blacksmithforge01.nif" }, { -1.9, 0, -4.6 }, ry(0.35));
		Prop({ "clutter\\blacksmith\\blacksmithanvil01.nif" }, { -1.55, 0, -1.6 }, ry(0.75));
		Prop({ "clutter\\blacksmith\\blacksmithnovicehammer01.nif" }, { -1.42, 0.865, -1.7 }, QAxis({ 1, 0, 0 }, kPi / 2) * QAxis({ 0, 0, 1 }, 0.4));
		Prop({ "clutter\\blacksmith\\blacksmithnovicetongs01.nif" }, { -1.7, 0.852, -1.53 }, ry(1.2));
		Prop({ "clutter\\blacksmith\\blacksmithworkbench01.nif" }, { 1.55, 0, -1.65 }, ry(-0.5));
		Prop({ "clutter\\bucket01.nif" }, { -0.5, 0, 0.42 }, ry(0.3));
		(void)none;
	}

	// the floor, the wall and its posts: made once the textures are there
	void MakeItems()
	{
		if (!g_items.empty()) {
			return;
		}
		auto* dirt = Scene::Texture("textures\\landscape\\dirt02.dds");
		auto* dirtN = Scene::Texture("textures\\landscape\\dirt02_n.dds");
		auto* wall = Scene::Texture("textures\\architecture\\farmhouse\\stonewall01.dds");
		auto* wallN = Scene::Texture("textures\\architecture\\farmhouse\\stonewall01_n.dds");
		auto* post = Scene::Texture("textures\\architecture\\farmhouse\\woodpost02.dds");
		auto* postN = Scene::Texture("textures\\architecture\\farmhouse\\woodpost02_n.dds");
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
			bow::Mesh m;  // the stone wall behind the forge
			bow::Box(m, { Quat{}, { -1.2, 1.6, -6.6 } }, { 11, 3.2, 0.6 });
			auto it = bow::MeshItem(std::move(m), 101, wall, wallN, 0xffffff, 6, 0.02);
			it.uv[0] = 4.0f, it.uv[1] = 1.3f;
			g_items.push_back(std::move(it));
		}
		{
			bow::Mesh m;  // and its posts
			for (double x : { -4.4, 2.2 }) {
				bow::Box(m, { Quat{}, { x, 1.8, -6.0 } }, { 0.28, 3.6, 0.28 });
			}
			g_items.push_back(bow::MeshItem(std::move(m), 102, post, postN, 0xffffff, 8, 0.03));
		}
		if (!dirt) {
			g_items.clear();  // (the textures aren't there yet: again next frame)
		}
	}

	double Lin(int a_c) { return std::pow(a_c / 255.0, 2.2); }

	// The place and its light, each frame: the backdrop and fog, the forge's fire (the key light throwing the shadows,
	// from behind and to the left, low; its glow a flickering point light), a cold night fill, and a lantern if asked
	void Place(const V* a_lamp)
	{
		MakeItems();
		Render3D::Frame f;
		f.own = true;
		f.fog = static_cast<float>(0.085 * he::kUnit);  // the preview's FogExp2 (0.085 a metre)
		const V toKey = DirLab(V{ -1.9, 1.35, -4.3 } - V{ 0, 0.6, 0 }).Normalized();
		f.keyDir[0] = static_cast<float>(toKey.x), f.keyDir[1] = static_cast<float>(toKey.y), f.keyDir[2] = static_cast<float>(toKey.z);
		const double flick = 0.92 + 0.08 * std::sin(g_clock * 7.3) * std::sin(g_clock * 3.1 + 1.0);
		const double kk = 1.25 * flick;
		f.keyColor[0] = static_cast<float>(Lin(0xff) * kk), f.keyColor[1] = static_cast<float>(Lin(0x8a) * kk), f.keyColor[2] = static_cast<float>(Lin(0x3c) * kk);
		f.sky[0] = static_cast<float>(Lin(0x3b) * 0.9), f.sky[1] = static_cast<float>(Lin(0x47) * 0.9), f.sky[2] = static_cast<float>(Lin(0x66) * 0.9);
		f.ground[0] = static_cast<float>(Lin(0x1c) * 0.6), f.ground[1] = static_cast<float>(Lin(0x14) * 0.6), f.ground[2] = static_cast<float>(Lin(0x0e) * 0.6);
		if (a_lamp) {
			const V l = ToLab(*a_lamp);
			f.lamp[0] = static_cast<float>(l.x), f.lamp[1] = static_cast<float>(l.y), f.lamp[2] = static_cast<float>(l.z), f.lamp[3] = static_cast<float>(4.0 / he::kUnit);
			f.lampColor[0] = static_cast<float>(Lin(0xff) * 1.6), f.lampColor[1] = static_cast<float>(Lin(0xc8) * 1.6), f.lampColor[2] = static_cast<float>(Lin(0x96) * 1.6);
		}
		Scene::SetPlace(f);
		Scene::SetFire(ToLab(kFire), 1.0f);
		Scene::SetFireColor(1.2f, 0.24f, 0.04f, static_cast<float>(10.0 / he::kUnit));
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
