// Hearthforge - the forging's rules played by script: a smith who heats to the working heat, strikes every mark true
// when the hammer is up, quenches at cherry red and draws it out as the hissing dies, and one who doesn't.
// g++ -std=c++20 -O2 -Isrc/sim tests/forge_test.cpp src/sim/Forge.cpp -o forge_test && ./forge_test [meshes...]
// (each mesh a text file: "blade y0 y1 zc", or "head axe|hammer|mace y0 y1 haftR n a1..an" (an axe's bits' sides, a
// mace's flanges' angles), then the parts: count, then each "nv ni hasNormals" and its positions, normals and indices)
#include "Forge.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

using namespace hf;

namespace
{
	int g_fail = 0;
	void Check(bool a_ok, const char* a_what)
	{
		std::printf("  %s %s\n", a_ok ? "ok  " : "FAIL", a_what);
		g_fail += a_ok ? 0 : 1;
	}

	// a plain blade: a flat bar 0.8 m long, 4 cm wide, its point tapered, and a grip below y0
	std::vector<Part> SyntheticBlade()
	{
		Part p;
		const int along = 24;
		for (int i = 0; i <= along; ++i) {
			const double y = -0.2 + 1.0 * i / along, w = y < 0 ? 0.012 : y > 0.65 ? 0.02 * (0.8 - y) / 0.15 + 0.001 : 0.02;
			for (int s = -1; s <= 1; s += 2) {
				for (int z = -1; z <= 1; z += 2) {
					p.pos.insert(p.pos.end(), { static_cast<float>(s * w), static_cast<float>(y), static_cast<float>(z * 0.003) });
				}
			}
		}
		for (int i = 0; i < along; ++i) {
			const std::uint32_t a = i * 4, b = (i + 1) * 4;
			const std::uint32_t quads[4][4] = { { a + 0, a + 2, b + 2, b + 0 }, { a + 1, b + 1, b + 3, a + 3 }, { a + 0, b + 0, b + 1, a + 1 }, { a + 2, a + 3, b + 3, b + 2 } };
			for (const auto& q : quads) {
				p.idx.insert(p.idx.end(), { q[0], q[1], q[2], q[0], q[2], q[3] });
			}
		}
		return { p };
	}

	// a plain axe: a haft, an eye round it, and a bit out to -x that flares up and down and thins to its edge
	std::vector<Part> SyntheticAxe()
	{
		Part p;
		auto box = [&](double x0, double x1, double y0, double y1, double z) {
			const auto b = static_cast<std::uint32_t>(p.pos.size() / 3);
			for (double x : { x0, x1 }) {
				for (double y : { y0, y1 }) {
					for (double zz : { -z, z }) {
						p.pos.insert(p.pos.end(), { static_cast<float>(x), static_cast<float>(y), static_cast<float>(zz) });
					}
				}
			}
			const std::uint32_t q[6][4] = { { 0, 1, 3, 2 }, { 4, 6, 7, 5 }, { 0, 4, 5, 1 }, { 2, 3, 7, 6 }, { 0, 2, 6, 4 }, { 1, 5, 7, 3 } };
			for (const auto& f : q) {
				p.idx.insert(p.idx.end(), { b + f[0], b + f[1], b + f[2], b + f[0], b + f[2], b + f[3] });
			}
		};
		box(-0.014, 0.014, -0.45, 0.24, 0.014);  // the haft
		box(-0.026, 0.026, 0.1, 0.2, 0.022);     // the eye
		// the bit: sections out along -x, each a box's outline, joined
		const int    n = 8;
		const auto   b0 = static_cast<std::uint32_t>(p.pos.size() / 3);
		for (int i = 0; i <= n; ++i) {
			const double u = static_cast<double>(i) / n, x = -0.026 - 0.13 * u, h = 0.05 + 0.07 * u * u, t = 0.02 * (1 - u) + 0.0015;
			for (const auto& [y, z] : std::initializer_list<std::pair<double, double>>{ { 0.15 - h, -t }, { 0.15 + h, -t }, { 0.15 + h, t }, { 0.15 - h, t } }) {
				p.pos.insert(p.pos.end(), { static_cast<float>(x), static_cast<float>(y), static_cast<float>(z) });
			}
		}
		for (int i = 0; i < n; ++i) {
			for (std::uint32_t c = 0; c < 4; ++c) {
				const std::uint32_t a = b0 + i * 4 + c, b = b0 + i * 4 + (c + 1) % 4, d = a + 4, e = b + 4;
				p.idx.insert(p.idx.end(), { a, b, e, a, e, d });
			}
		}
		return { p };
	}

	bool Load(const char* a_path, std::string& a_kind, double (&a_args)[3], std::vector<Part>& a_parts, HeadSpec* a_head = nullptr)
	{
		std::ifstream f(a_path);
		if (!f) {
			return false;
		}
		std::string line;
		std::getline(f, line);
		std::istringstream h(line);
		h >> a_kind;
		if (a_kind == "head" && a_head) {
			std::string fam;
			int         n = 0;
			h >> fam >> a_head->y0 >> a_head->y1 >> a_head->haftR >> n;
			a_head->family = fam == "mace" || fam == "pick" ? HeadSpec::Family::Mace : fam == "hammer" ? HeadSpec::Family::Hammer : HeadSpec::Family::Axe;
			a_head->pick = fam == "pick";
			for (int i = 0; i < n; ++i) {
				double a = 0;
				h >> a;
				if (a_head->family == HeadSpec::Family::Mace) {
					a_head->flanges.push_back(a);
				} else {
					a_head->bits.push_back(static_cast<int>(a));
				}
			}
		} else {
			h >> a_args[0] >> a_args[1] >> a_args[2];
		}
		int n = 0;
		f >> n;
		for (int k = 0; k < n; ++k) {
			int nv, ni, hn;
			f >> nv >> ni >> hn;
			Part p;
			p.pos.resize(nv * 3);
			for (auto& v : p.pos) {
				f >> v;
			}
			if (hn) {
				p.nrm.resize(nv * 3);
				for (auto& v : p.nrm) {
					f >> v;
				}
			}
			p.idx.resize(ni);
			for (auto& v : p.idx) {
				f >> v;
			}
			a_parts.push_back(std::move(p));
		}
		return true;
	}

	// The smith. good: everything as the hints say; sloppy: works it too cool, strikes beside the marks, leaves it in the trough too long
	Card Play(Forge& w, bool good, int& a_blows, double& a_secs)
	{
		w.SetScreen(1920, 1080);
		w.Start();
		const double dt = 1.0 / 60;
		double       t = 0;
		int          blows = 0;
		bool         moved = false;
		int          qstate = 0;  // the quench: not yet in, held under, drawn out
		while (w.phase() != Phase::Result && t < 1200) {
			w.TakeEvents();
			switch (w.phase()) {
			case Phase::Heat:
				{
					const double mh = w.meanHeat(), lo = w.forQuench() ? kQuench[0] : w.metal().lo, hi = w.forQuench() ? kQuench[1] : w.metal().hi;
					const double want = good ? (w.forQuench() ? (lo + hi) / 2 : hi - 0.04) : lo - 0.08;
					if (!moved && mh < want) {
						w.Press();
					} else if (!moved) {
						w.Release();
						w.MoveOn();
						moved = true;
					}
					break;
				}
			case Phase::Forge:
				moved = false;
				if (w.ready() >= (good ? 0.999 : 0.5)) {
					const int k = w.activeMark();
					if (k >= 0) {
						double x, y;
						if (w.Project(w.markWorld(k), x, y)) {
							w.SetPointer(good ? x : x + 18, good ? y : y + 12);
							w.Press();
							++blows;
						}
					}
				}
				if ((good ? w.hud().n < w.metal().lo + 0.01 : w.hud().n < 0.46) && w.activeMark() >= 0) {
					w.MoveOn();  // back to the fire before it cools out of the working heat (the sloppy one: before it cracks)
				}
				break;
			case Phase::Quench:
				moved = false;
				{
					const double mh = w.meanHeat();
					const bool   under = w.quenchDepth() > 0.6;
					if (qstate == 0) {
						w.Press();
						qstate = 1;
					}
					// up and down, never side to side
					w.SetPointer(960, 540 + 40 * std::sin(t * 6));
					if (qstate == 1 && under && mh < (good ? 0.11 : 0.03)) {
						w.Release();
						qstate = 2;
					}
				}
				break;
			default:
				break;
			}
			w.Step(dt);
			t += dt;
		}
		if (w.phase() != Phase::Result) {
			std::printf("  stuck: phase %d, pass %d, heat %.2f, mark %d, depth %.2f\n", static_cast<int>(w.phase()), w.pass(), w.meanHeat(), w.activeMark(), w.quenchDepth());
		}
		a_blows = blows;
		a_secs = t;
		return w.card();
	}

	void Run(const char* a_name, std::vector<Part> a_parts, double y0, double y1, double zc, const HeadSpec* a_head = nullptr)
	{
		std::printf("%s\n", a_name);
		for (int good = 1; good >= 0; --good) {
			Forge w;
			Metal steel;
			steel.name = "steel";
			const bool built = a_head ? w.BuildHead(a_parts, *a_head, steel) : w.BuildBlade(a_parts, y0, y1, zc, steel);
			Check(built, "built");
			if (!built) {
				return;
			}
			if (good) {
				std::printf("  %s\n", w.Describe().c_str());
			}
			int    blows = 0;
			double secs = 0;
			const Card c = Play(w, good != 0, blows, secs);
			std::printf("  %s smith: %s, overall %.0f%%, %d blows, %d heats (par %d), %.0f s\n", good ? "good" : "sloppy", kQualities[c.qi], c.overall * 100, blows, w.heats(), w.par(), secs);
			for (const auto& [line, v] : c.rows) {
				const std::string n = Say(line, [](const std::string& a_p) { return a_p; });
				std::printf("      %-36s %3.0f%%\n", n.c_str(), v * 100);
			}
			if (good) {
				Check(w.phase() == Phase::Result, "finished");
			}
			if (good) {
				Check(c.qi >= 3, "the good smith's work is Superb or better");
			} else {
				Check(c.qi <= 2, "the sloppy smith's is no better than Fine");
			}
			// the reveal is the item itself, as it came
			double err = 0;
			for (std::size_t pi = 0; pi < w.parts().size(); ++pi) {
				for (std::size_t v = 0; v < w.parts()[pi].pos.size(); ++v) {
					err = std::max(err, static_cast<double>(std::abs(w.now()[pi][v] - w.parts()[pi].pos[v])));
				}
			}
			if (w.phase() == Phase::Result) {
				Check(err < 1e-4, "finished, it's the game's own mesh again");
			}
		}
	}
}

int main(int argc, char** argv)
{
	Run("synthetic blade", SyntheticBlade(), 0.0, 0.8, 0.0);
	{
		HeadSpec axe;
		axe.family = HeadSpec::Family::Axe, axe.y0 = 0.08, axe.y1 = 0.22, axe.bits = { -1 };
		Run("synthetic axe", SyntheticAxe(), 0, 0, 0, &axe);
	}
	for (int i = 1; i < argc; ++i) {
		std::string       kind;
		double            a[3]{};
		std::vector<Part> parts;
		HeadSpec          head;
		if (!Load(argv[i], kind, a, parts, &head)) {
			std::printf("%s: can't read\n", argv[i]);
			continue;
		}
		if (kind == "head") {
			Run(argv[i], std::move(parts), 0, 0, 0, &head);
		} else if (kind == "blade") {
			Run(argv[i], std::move(parts), a[0], a[1], a[2]);
		}  // (melee weapons only)
	}
	{  // every grade's tempering its own, and none the game's own levels, however often it's put right
		bool apart = true, same = true, near_ = true;
		for (int lv = 1; lv <= 60; ++lv) {
			const float        h = 1.0f + lv / 10.0f;
			std::vector<float> all{ h };
			for (int q = 2; q <= 4; ++q) {
				const float g = GradeHealth(h, q);
				all.push_back(g);
				near_ = near_ && g > h && (g - h) * 10.0f < 0.016f;
				for (int q2 = 2; q2 <= 4; ++q2) {
					same = same && GradeHealth(g, q2) == GradeHealth(h, q2);
				}
			}
			for (std::size_t i = 0; i < all.size(); ++i) {
				for (std::size_t j = 0; j < i; ++j) {
					apart = apart && all[i] != all[j];
				}
			}
		}
		Check(apart, "tempering: grades and the game's own never the same");
		Check(same, "tempering: put right again gives the same");
		Check(near_, "tempering: under 0.016 damage over the level");
		Check(GradeHealth(1.0f, 4) == 1.0f && GradeHealth(1.437f, 4) == 1.437f && GradeHealth(1.4f, 1) == 1.4f, "tempering: untempered, worn and plain ones left alone");
	}
	std::printf(g_fail ? "%d FAILED\n" : "all passed\n", g_fail);
	return g_fail ? 1 : 0;
}
