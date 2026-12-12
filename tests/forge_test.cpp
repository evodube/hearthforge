// Hearthforge - the forging's rules played by script: a smith who heats to the working heat, strikes every mark true
// when the hammer is up, quenches at cherry red and draws it out as the hissing dies, and one who doesn't.
// g++ -std=c++20 -O2 -Isrc/sim tests/forge_test.cpp src/sim/Forge.cpp -o forge_test && ./forge_test [meshes...]
// (each mesh a text file: "blade y0 y1 zc" or "armor slot", then the parts: count, then each "nv ni hasNormals" and its
// positions, normals and indices)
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

	// a plate: a curved sheet 40 x 50 cm, bulging up 8 cm, a little thickness
	std::vector<Part> SyntheticPlate()
	{
		Part      p;
		const int nx = 16, ny = 20;
		for (int s = 0; s < 2; ++s) {
			for (int j = 0; j <= ny; ++j) {
				for (int i = 0; i <= nx; ++i) {
					const double x = -0.2 + 0.4 * i / nx, z = -0.25 + 0.5 * j / ny, y = 0.08 * (1 - (x * x) / 0.04) - s * 0.004;
					p.pos.insert(p.pos.end(), { static_cast<float>(x), static_cast<float>(y), static_cast<float>(z) });
					p.nrm.insert(p.nrm.end(), { 0.0f, s ? -1.0f : 1.0f, 0.0f });
				}
			}
		}
		const std::uint32_t L = (nx + 1) * (ny + 1);
		for (std::uint32_t s = 0; s < 2; ++s) {
			for (int j = 0; j < ny; ++j) {
				for (int i = 0; i < nx; ++i) {
					const std::uint32_t a = s * L + j * (nx + 1) + i, b = a + 1, c = a + nx + 1, d = c + 1;
					if (s == 0) {
						p.idx.insert(p.idx.end(), { a, c, b, b, c, d });
					} else {
						p.idx.insert(p.idx.end(), { a, b, c, b, d, c });
					}
				}
			}
		}
		return { p };
	}

	bool Load(const char* a_path, std::string& a_kind, double (&a_args)[3], std::vector<Part>& a_parts)
	{
		std::ifstream f(a_path);
		if (!f) {
			return false;
		}
		std::string line;
		std::getline(f, line);
		std::istringstream h(line);
		h >> a_kind >> a_args[0] >> a_args[1] >> a_args[2];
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

	void Run(const char* a_name, bool a_armor, std::vector<Part> a_parts, double y0, double y1, double zc, int slot)
	{
		std::printf("%s\n", a_name);
		for (int good = 1; good >= 0; --good) {
			Forge w;
			Metal steel;
			steel.name = "steel";
			const bool built = a_armor ? w.BuildArmor(a_parts, slot, steel) : w.BuildBlade(a_parts, y0, y1, zc, steel);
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
			for (const auto& [n, v] : c.rows) {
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
			for (std::size_t pi = 0; pi < w.parts().size() && !a_armor; ++pi) {
				for (std::size_t v = 0; v < w.parts()[pi].pos.size(); ++v) {
					err = std::max(err, static_cast<double>(std::abs(w.now()[pi][v] - w.parts()[pi].pos[v])));
				}
			}
			if (!a_armor && w.phase() == Phase::Result) {
				Check(err < 1e-4, "finished, the blade is the game's own mesh again");
			}
		}
	}
}

int main(int argc, char** argv)
{
	Run("synthetic blade", false, SyntheticBlade(), 0.0, 0.8, 0.0, 0);
	Run("synthetic plate", true, SyntheticPlate(), 0, 0, 0, 32);
	for (int i = 1; i < argc; ++i) {
		std::string       kind;
		double            a[3]{};
		std::vector<Part> parts;
		if (!Load(argv[i], kind, a, parts)) {
			std::printf("%s: can't read\n", argv[i]);
			continue;
		}
		Run(argv[i], kind == "armor", std::move(parts), a[0], a[1], a[2], static_cast<int>(a[0]));
	}
	std::printf(g_fail ? "%d FAILED\n" : "all passed\n", g_fail);
	return g_fail ? 1 : 0;
}
