// Hearthforge - forge by hand at Skyrim's forge.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
#include "Config.h"
#include "Ini.h"

namespace Config
{
	namespace
	{
		Values    g_values;
		Ini::File g_ini{ "Hearthforge.ini" };  // (read and written as a file: see Ini.h)

		std::string Trim(std::string s)
		{
			if (const auto c = s.find_first_of(";#"); c != std::string::npos) {
				s.resize(c);
			}
			while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) {
				s.pop_back();
			}
			while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) {
				s.erase(s.begin());
			}
			return s;
		}
		std::string Str(const char* a_section, const char* a_key, const char* a_def) { return Trim(g_ini.Get(a_section, a_key, a_def)); }
		float Float(const char* a_section, const char* a_key, float a_def)
		{
			const auto s = Str(a_section, a_key, "");
			if (s.empty()) {
				return a_def;
			}
			try {
				return std::stof(s);
			} catch (...) {
				return a_def;
			}
		}
		bool Bool(const char* a_section, const char* a_key, bool a_def)
		{
			const auto s = Str(a_section, a_key, "");
			if (s.empty()) {
				return a_def;
			}
			return s == "1" || _stricmp(s.c_str(), "true") == 0 || _stricmp(s.c_str(), "on") == 0;
		}
		std::string Lower(std::string s)
		{
			std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			return s;
		}
	}

	const Values& Get() { return g_values; }
	Values&       Edit() { return g_values; }

	float Bonus(int a_q)
	{
		const auto& v = g_values;
		switch (a_q) {
		case 0: return v.tempered ? 0.0f : v.crude;  // (tempering can't go below the game's own: a Crude piece is the plain weapon)
		case 2: return v.fine;
		case 3: return v.superb;
		case 4: return v.masterwork;
		default: return 0.0f;
		}
	}

	hf::Metal MetalOf(const std::vector<std::string>& a_keywords, bool& a_known)
	{
		for (const auto& k : a_keywords) {
			if (const auto it = g_values.metals.find(Lower(k)); it != g_values.metals.end()) {
				a_known = true;
				return it->second;
			}
		}
		a_known = false;
		return {};  // (steel, no known keyword)
	}

	void Save()
	{
		const auto& v = g_values;
		std::vector<std::tuple<std::string, std::string, std::string>> puts;
		auto put = [&puts](const char* a_section, const char* a_key, const std::string& a_value) { puts.emplace_back(a_section, a_key, a_value); };
		auto f = [](float a_v) { return fmt::format("{:.2f}", a_v); };
		auto b = [](bool a_v) { return std::string(a_v ? "1" : "0"); };
		put("General", "Enabled", b(v.enabled));
		put("General", "Ask", b(v.ask));
		put("General", "QuickExit", b(v.quickExit));
		put("General", "Weapons", b(v.weapons));
		put("Rewards", "Crude", f(v.crude));
		put("Rewards", "Fine", f(v.fine));
		put("Rewards", "Superb", f(v.superb));
		put("Rewards", "Masterwork", f(v.masterwork));
		put("Rewards", "RankCap", b(v.rankCap));
		put("Rewards", "Experience", f(v.xp));
		put("Rewards", "LevelExperience", f(v.levelXp));
		put("Rewards", "Name", v.nameFormat);
		put("Rewards", "Tempered", b(v.tempered));
		put("Play", "MouseSpeed", f(v.mouseSpeed));
		put("Play", "StickSpeed", f(v.stickSpeed));
		put("Play", "UiScale", f(v.uiScale));
		put("Play", "Sound", b(v.sound));
		put("Play", "Master", f(v.master));
		for (int k = 0; k < kKinds; ++k) {
			std::string key = kSoundKinds[k];
			key[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(key[0])));
			put("Sound", key.c_str(), f(v.kinds[k]));
		}
		put("Play", "Hints", b(v.hints));
		put("Play", "Rumble", b(v.rumble));
		put("Play", "ControllerButtons", v.padStyle == 1 ? "PlayStation" : "Xbox");
		put("Look", "Interface", v.uiStyle == 1 ? "DearDiary" : v.uiStyle == 2 ? "Skyrim" : v.uiStyle == 3 ? "SkyUI" : "Forged");
		put("Look", "Light", v.light == 1 ? "Day" : v.light == 2 ? "Night" : "Game");
		put("Look", "Glow", f(v.glow));
		put("Look", "Zoom", f(v.zoom));
		put("Debug", "LogInput", b(v.logInput));
		const bool ok = g_ini.Change([&puts](Ini::File::Edit& a_e) {
			for (const auto& [sec, key, val] : puts) {
				a_e.Set(sec, key, val);
			}
		});
		if (ok) {
			spdlog::info("Settings saved to {}", Ini::File::Text(g_ini.Path()));
		} else {
			spdlog::error("Settings NOT saved: {}", g_ini.LastError());
		}
	}

	void Load()
	{
		g_ini.Load();
		auto& v = g_values;
		v = Values{};
		v.enabled = Bool("General", "Enabled", v.enabled);
		v.ask = Bool("General", "Ask", v.ask);
		v.quickExit = Bool("General", "QuickExit", v.quickExit);
		v.weapons = Bool("General", "Weapons", v.weapons);
		v.crude = std::clamp(Float("Rewards", "Crude", v.crude), -50.0f, 0.0f);
		v.fine = std::clamp(Float("Rewards", "Fine", v.fine), 0.0f, 100.0f);
		v.superb = std::clamp(Float("Rewards", "Superb", v.superb), 0.0f, 100.0f);
		v.masterwork = std::clamp(Float("Rewards", "Masterwork", v.masterwork), 0.0f, 100.0f);
		v.rankCap = Bool("Rewards", "RankCap", v.rankCap);
		v.xp = std::clamp(Float("Rewards", "Experience", v.xp), 0.0f, 5.0f);
		v.levelXp = std::clamp(Float("Rewards", "LevelExperience", v.levelXp), 0.0f, 5.0f);
		v.tempered = Bool("Rewards", "Tempered", v.tempered);
		if (auto n = Str("Rewards", "Name", ""); n.find("{name}") != std::string::npos) {
			v.nameFormat = n;
		}
		v.mouseSpeed = std::clamp(Float("Play", "MouseSpeed", v.mouseSpeed), 0.1f, 5.0f);
		v.stickSpeed = std::clamp(Float("Play", "StickSpeed", v.stickSpeed), 0.2f, 3.0f);
		v.uiScale = std::clamp(Float("Play", "UiScale", v.uiScale), 0.5f, 2.0f);
		v.sound = Bool("Play", "Sound", v.sound);
		v.master = std::clamp(Float("Play", "Master", v.master), 0.0f, 1.0f);
		for (int k = 0; k < kKinds; ++k) {
			std::string key = kSoundKinds[k];
			key[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(key[0])));
			v.kinds[k] = std::clamp(Float("Sound", key.c_str(), v.kinds[k]), 0.0f, 1.0f);
		}
		v.hints = Bool("Play", "Hints", v.hints);
		v.rumble = Bool("Play", "Rumble", v.rumble);
		{
			const auto pad = Str("Play", "ControllerButtons", "Xbox");
			v.padStyle = _stricmp(pad.c_str(), "PlayStation") == 0 || _stricmp(pad.c_str(), "PS") == 0 ? 1 : 0;
		}
		{
			const auto s = Str("Look", "Interface", "Forged");
			v.uiStyle = _stricmp(s.c_str(), "DearDiary") == 0 || _stricmp(s.c_str(), "Dear Diary") == 0 ? 1 : _stricmp(s.c_str(), "Skyrim") == 0 ? 2 : _stricmp(s.c_str(), "SkyUI") == 0 ? 3 : 0;
		}
		{
			const auto l = Str("Look", "Light", "Game");
			v.light = _stricmp(l.c_str(), "Day") == 0 ? 1 : _stricmp(l.c_str(), "Night") == 0 ? 2 : 0;
		}
		v.glow = std::clamp(Float("Look", "Glow", v.glow), 0.0f, 2.0f);
		v.zoom = std::clamp(Float("Look", "Zoom", v.zoom), 0.5f, 2.0f);
		v.logInput = Bool("Debug", "LogInput", v.logInput);
		// the metals: the built-in table, then the INI's own ("Keyword = name, working heat low, high, how fast it heats,
		// how fast it cools": WeapMaterialMithril = mithril, 0.62, 0.84, 0.9, 0.9)
		v.metals.clear();
		for (const auto& row : hf::BuiltinMetals()) {
			v.metals[Lower(row.keyword)] = row.metal;
		}
		int added = 0;
		for (const auto& [key, val] : g_ini.Section("Metals")) {
			std::vector<std::string> parts;
			std::string              cur;
			for (char c : Trim(val) + ",") {
				if (c == ',') {
					parts.push_back(Trim(cur));
					cur.clear();
				} else {
					cur += c;
				}
			}
			if (parts.size() < 5) {
				spdlog::warn("[Metals] {}: wants a name and four numbers (\"{}\")", key, val);
				continue;
			}
			try {
				hf::Metal m;
				m.name = parts[0];
				m.lo = std::clamp(std::stod(parts[1]), 0.4, 0.9);
				m.hi = std::clamp(std::stod(parts[2]), m.lo + 0.06, 0.95);
				m.heat = std::clamp(std::stod(parts[3]), 0.3, 3.0);
				m.cool = std::clamp(std::stod(parts[4]), 0.3, 3.0);
				v.metals[Lower(Trim(key))] = m;
				++added;
			} catch (...) {
				spdlog::warn("[Metals] {}: couldn't read \"{}\"", key, val);
			}
		}
		spdlog::info("Settings: {}, ask {}, weapons {}; {} metals ({} from the INI); rewards {:.0f}/{:.0f}/{:.0f}/{:.0f}%", v.enabled ? "on" : "off (the game's own forge)", v.ask,
			v.weapons, v.metals.size(), added, v.crude, v.fine, v.superb, v.masterwork);
	}
}
