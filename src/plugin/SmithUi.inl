// Hearthforge - forge by hand at Skyrim's forge.
// Copyright (C) 2026 evodube. GPL-3.0 (LICENSE.txt).
//
// What's drawn over the smithy, as the preview's: the gauge up top (the heat, its working band, the pass's pips), the
// hint and the three bars along the bottom, the keys bottom right, the live mark's ring, the pointer; the cards (Quick or
// by hand, abandon, the result). Included inside Smith.cpp's anonymous namespace.

// the work's own lines (the hints, the gauge, the verdict's rows), translated: with gaps, the line and what fills it apart
std::string Said(const std::string& a_s)
{
	return hf::Say(a_s, [](const std::string& a_p) { return Tr(a_p); });
}

float g_cardTop = -1.0f;  // the result card's top (pixels): the blade is shown above it

// what's being forged, for the cards: a blade, or the weapon its head is
std::string WorkNoun()
{
	if (!g_work || !g_work->head()) {
		return g_spear ? Tr("spearhead") : Tr("blade");
	}
	switch (g_work->family()) {
	case hf::HeadSpec::Family::Mace: return g_work->pick() ? Tr("pick") : Tr("mace");
	case hf::HeadSpec::Family::Hammer: return Tr("warhammer");
	default: return Tr("axe");
	}
}

// ---- the interface styles: Forged (its own: a bronze-rimmed iron plate, smoke-black bands), Dear Diary (near-black pages
// in thin bronze frames with bracket corners, warm peach text in light condensed type, the chosen thing dark red), Skyrim
// (the game's own: smoke-black bands with white hairlines that fade, off-white type, no frames)
enum class Look
{
	Forged,
	Diary,
	Skyrim,
	SkyUI
};
struct Style
{
	Look  look = Look::Forged;
	ImU32 soft = IM_COL32(235, 229, 214, 204);  // text a little under the ink (the cards' small print)
	ImU32 bright = IM_COL32(255, 255, 255, 255);  // what's picked out in it
	ImU32 info = IM_COL32(143, 195, 255, 255);
	ImU32 rim = IM_COL32(201, 164, 107, 140);   // a frame's edge
	ImU32 rimLo = IM_COL32(201, 164, 107, 51);  // the line inside it
	ImU32 mark = IM_COL32(255, 228, 170, 255);  // the live mark's ring
	ImU32 ring = IM_COL32(255, 255, 255, 255);  // the pointer's
	ImU32 pip = IM_COL32(232, 207, 122, 255);   // the pass's diamonds
	bool  caps = false;                         // buttons in capitals
};
Style g_st;

void ApplyStyle()
{
	const int s = std::clamp(Config::Get().uiStyle, 0, 3);
	g_st = {};
	if (s == 1) {  // Dear Diary (uranreactor's Dear Diary Dark Mode, warm text)
		g_st.look = Look::Diary;
		kInkC = IM_COL32(231, 200, 166, 255), kDimC = IM_COL32(184, 152, 122, 255), kEmber = IM_COL32(251, 227, 198, 255);
		kOk = IM_COL32(76, 187, 76, 255), kBad = IM_COL32(200, 73, 58, 255), kLegend = IM_COL32(217, 165, 78, 255);
		g_st.soft = IM_COL32(231, 200, 166, 215), g_st.bright = IM_COL32(255, 240, 220, 255), g_st.info = IM_COL32(143, 176, 207, 255);
		g_st.rim = IM_COL32(138, 100, 70, 255), g_st.rimLo = IM_COL32(160, 118, 84, 82);
		g_st.mark = IM_COL32(251, 227, 198, 255), g_st.ring = IM_COL32(251, 227, 198, 255), g_st.pip = IM_COL32(184, 40, 28, 255);
		g_st.caps = true;
	} else if (s == 2) {  // Skyrim: the game's own
		g_st.look = Look::Skyrim;
		kInkC = IM_COL32(241, 238, 232, 255), kDimC = IM_COL32(158, 155, 150, 255), kEmber = IM_COL32(255, 255, 255, 255);
		kOk = IM_COL32(140, 196, 128, 255), kBad = IM_COL32(214, 96, 80, 255), kLegend = IM_COL32(214, 199, 160, 255);
		g_st.soft = IM_COL32(220, 217, 210, 210), g_st.bright = IM_COL32(255, 255, 255, 255), g_st.info = IM_COL32(150, 186, 220, 255);
		g_st.rim = IM_COL32(235, 229, 214, 90), g_st.rimLo = IM_COL32(235, 229, 214, 30);
		g_st.mark = IM_COL32(255, 255, 255, 255), g_st.pip = IM_COL32(241, 238, 232, 255);
		g_st.caps = true;
	} else if (s == 3) {  // SkyUI: flat black panels in a thin grey line, white type, grey labels, the chosen one a light bar
		g_st.look = Look::SkyUI;
		kInkC = IM_COL32(236, 236, 236, 255), kDimC = IM_COL32(150, 150, 150, 255), kEmber = IM_COL32(255, 255, 255, 255);
		kOk = IM_COL32(118, 196, 96, 255), kBad = IM_COL32(214, 82, 72, 255), kLegend = IM_COL32(210, 192, 140, 255);
		g_st.soft = IM_COL32(205, 205, 205, 230), g_st.bright = IM_COL32(255, 255, 255, 255), g_st.info = IM_COL32(140, 184, 224, 255);
		g_st.rim = IM_COL32(255, 255, 255, 64), g_st.rimLo = IM_COL32(255, 255, 255, 24);
		g_st.mark = IM_COL32(255, 255, 255, 255), g_st.pip = IM_COL32(236, 236, 236, 255);
		g_st.caps = true;
	} else {
		kInkC = IM_COL32(235, 229, 214, 255), kDimC = IM_COL32(166, 159, 143, 255), kEmber = IM_COL32(255, 179, 90, 255);
		kOk = IM_COL32(159, 211, 138, 255), kBad = IM_COL32(255, 122, 92, 255), kLegend = IM_COL32(232, 207, 122, 255);
	}
}
bool Diary() { return g_st.look == Look::Diary; }
bool SkyUi() { return g_st.look == Look::SkyUI; }

// SkyUI's panel: flat near-black, a thin grey line round it, square corners, a darker line along its top
void FlatPanel(ImDrawList* dl, ImVec2 a, ImVec2 b, float a_alpha = 1.0f)
{
	const float line = (std::max)(1.0f, S(1));
	dl->AddRectFilled(a, b, Alpha(IM_COL32(0, 0, 0, 205), a_alpha));
	dl->AddRect(a, b, Alpha(g_st.rim, a_alpha), 0.0f, 0, line);
	dl->AddRectFilled(ImVec2(a.x + line, a.y + line), ImVec2(b.x - line, a.y + line + S(2)), Alpha(IM_COL32(255, 255, 255, 14), a_alpha));
}

// Dear Diary's page: near-black, lighter at the top, a thin bronze frame with a black gap and a faint bronze line inside it,
// bronze bracket corners with a dark red dot at each bend, a soft shadow under it
void DiaryPage(ImDrawList* dl, ImVec2 a, ImVec2 b, float a_alpha = 1.0f)
{
	const float line = (std::max)(1.0f, S(1));
	for (int k = 4; k >= 1; --k) {
		dl->AddRectFilled(ImVec2(a.x - S(3) * k, a.y + S(2) * k), ImVec2(b.x + S(3) * k, b.y + S(5) * k), Alpha(IM_COL32(0, 0, 0, 40), a_alpha));
	}
	dl->AddRectFilledMultiColor(a, b, Alpha(IM_COL32(26, 24, 23, 240), a_alpha), Alpha(IM_COL32(26, 24, 23, 240), a_alpha), Alpha(IM_COL32(8, 8, 8, 240), a_alpha),
		Alpha(IM_COL32(8, 8, 8, 240), a_alpha));
	dl->AddRect(ImVec2(a.x - line, a.y - line), ImVec2(b.x + line, b.y + line), Alpha(IM_COL32(0, 0, 0, 255), a_alpha), S(2), 0, line);
	dl->AddRect(a, b, Alpha(IM_COL32(59, 43, 31, 255), a_alpha), S(2), 0, line);
	dl->AddRect(ImVec2(a.x + S(4), a.y + S(4)), ImVec2(b.x - S(4), b.y - S(4)), Alpha(g_st.rimLo, a_alpha), 0.0f, 0, line);
	// the bracket corners
	const float L = S(16), i = S(7), t = (std::max)(1.0f, S(1.4f));
	const ImU32 br = Alpha(IM_COL32(154, 114, 80, 255), a_alpha), dot = Alpha(IM_COL32(163, 36, 26, 255), a_alpha);
	const ImVec2 cs[4] = { ImVec2(a.x + i, a.y + i), ImVec2(b.x - i, a.y + i), ImVec2(a.x + i, b.y - i), ImVec2(b.x - i, b.y - i) };
	const float  sx[4] = { 1, -1, 1, -1 }, sy[4] = { 1, 1, -1, -1 };
	for (int k = 0; k < 4; ++k) {
		const ImVec2 c = cs[k];
		dl->AddLine(c, ImVec2(c.x + L * sx[k], c.y), br, t);
		dl->AddLine(c, ImVec2(c.x, c.y + L * sy[k]), br, t);
		dl->AddCircleFilled(c, S(1.8f), dot);
	}
}

// a black band that fades at its ends, hairlines above and below that fade too (the preview's .band)
void Band(ImDrawList* a_dl, ImVec2 a_a, ImVec2 a_b)
{
	const float w = a_b.x - a_a.x, e = w * 0.18f;
	const ImU32 c0 = IM_COL32(0, 0, 0, 0), c1 = IM_COL32(0, 0, 0, 204);
	a_dl->AddRectFilledMultiColor(a_a, ImVec2(a_a.x + e, a_b.y), c0, c1, c1, c0);
	a_dl->AddRectFilled(ImVec2(a_a.x + e, a_a.y), ImVec2(a_b.x - e, a_b.y), c1);
	a_dl->AddRectFilledMultiColor(ImVec2(a_b.x - e, a_a.y), a_b, c1, c0, c0, c1);
	const ImU32 l0 = IM_COL32(235, 229, 214, 0), l1 = IM_COL32(235, 229, 214, 153);
	const float x0 = a_a.x + w * 0.12f, x1 = a_b.x - w * 0.12f, xm = (x0 + x1) * 0.5f, h = (std::max)(1.0f, g_ui);
	for (const float y : { a_a.y, a_b.y - h }) {
		a_dl->AddRectFilledMultiColor(ImVec2(x0, y), ImVec2(xm, y + h), l0, l1, l1, l0);
		a_dl->AddRectFilledMultiColor(ImVec2(xm, y), ImVec2(x1, y + h), l1, l0, l0, l1);
	}
}
// what the cards and the bottom strip stand on, by the style: the band (Forged, Skyrim), or a framed page (Dear Diary)
void Surface(ImDrawList* a_dl, ImVec2 a_a, ImVec2 a_b, bool a_card)
{
	if (SkyUi()) {  // a centred panel for a card; for the strip, the full width with a line along its top, as SkyUI's bottom bar
		if (a_card) {
			const float w = (std::min)(a_b.x - a_a.x - S(24), S(880)), cx = (a_a.x + a_b.x) * 0.5f;
			FlatPanel(a_dl, ImVec2(cx - w * 0.5f, a_a.y), ImVec2(cx + w * 0.5f, a_b.y));
		} else {
			a_dl->AddRectFilledMultiColor(a_a, a_b, IM_COL32(0, 0, 0, 150), IM_COL32(0, 0, 0, 150), IM_COL32(0, 0, 0, 220), IM_COL32(0, 0, 0, 220));
			a_dl->AddRectFilled(a_a, ImVec2(a_b.x, a_a.y + (std::max)(1.0f, S(1))), g_st.rim);
		}
		return;
	}
	if (!Diary()) {
		Band(a_dl, a_a, a_b);
		return;
	}
	const float full = a_b.x - a_a.x, w = (std::min)(full - S(24), a_card ? S(900) : S(1060)), cx = (a_a.x + a_b.x) * 0.5f;
	const float bot = a_card ? a_b.y : a_b.y - S(10);
	DiaryPage(a_dl, ImVec2(cx - w * 0.5f, a_a.y), ImVec2(cx + w * 0.5f, bot));
}
void ShText(ImDrawList* a_dl, ImFont* a_f, ImVec2 a_p, ImU32 a_c, const std::string& a_s)
{
	a_dl->AddText(a_f, a_f->FontSize, ImVec2(a_p.x, a_p.y + S(2)), IM_COL32(0, 0, 0, static_cast<int>(170 * ((a_c >> 24) & 255) / 255)), a_s.c_str());
	a_dl->AddText(a_f, a_f->FontSize, a_p, a_c, a_s.c_str());
}
float TW(ImFont* a_f, const std::string& a_s) { return a_f->CalcTextSizeA(a_f->FontSize, FLT_MAX, 0.0f, a_s.c_str()).x; }
// a line with <b>...</b> runs in a colour of its own, centred
void RichC(ImDrawList* a_dl, ImFont* a_f, float a_cx, float a_y, ImU32 a_c, ImU32 a_em, const std::string& a_s, bool a_shadow = true)
{
	struct Run
	{
		std::string t;
		ImU32       c;
	};
	std::vector<Run> runs;
	std::size_t      i = 0;
	ImU32            cur = a_c;
	std::string      buf;
	while (i < a_s.size()) {
		if (a_s.compare(i, 3, "<b>") == 0) {
			runs.push_back({ buf, cur });
			buf.clear();
			cur = a_em;
			i += 3;
		} else if (a_s.compare(i, 4, "</b>") == 0) {
			runs.push_back({ buf, cur });
			buf.clear();
			cur = a_c;
			i += 4;
		} else {
			buf += a_s[i++];
		}
	}
	runs.push_back({ buf, cur });
	float w = 0;
	for (const auto& r : runs) {
		w += TW(a_f, r.t);
	}
	float x = a_cx - w * 0.5f;
	for (const auto& r : runs) {
		if (a_shadow) {
			ShText(a_dl, a_f, ImVec2(x, a_y), r.c, r.t);
		} else {
			a_dl->AddText(a_f, a_f->FontSize, ImVec2(x, a_y), r.c, r.t.c_str());
		}
		x += TW(a_f, r.t);
	}
}
// a bar as the preview's: its label and value above, a thin track
void Bar(ImDrawList* dl, float x, float y, float w, const std::string& a_label, double v, ImU32 fill, float a = 1.0f)
{
	ImFont* f = F.g15;
	dl->AddText(f, f->FontSize, ImVec2(x, y), Alpha(kDimC, a), a_label.c_str());
	const std::string pv = fmt::format("{}%", static_cast<int>(std::round(Clamp(v) * 100)));
	dl->AddText(f, f->FontSize, ImVec2(x + w - TW(f, pv), y), Alpha(kInkC, a), pv.c_str());
	const float ty = y + f->FontSize * 1.45f, th = S(8);
	const bool diary = Diary();
	dl->AddRectFilled(ImVec2(x, ty), ImVec2(x + w, ty + th), diary ? IM_COL32(5, 5, 5, static_cast<int>(230 * a)) : IM_COL32(255, 255, 255, static_cast<int>(18 * a)));
	if (v > 0.002) {
		dl->AddRectFilled(ImVec2(x, ty), ImVec2(x + w * static_cast<float>(Clamp(v)), ty + th), Alpha(fill, a));
	}
	dl->AddRect(ImVec2(x - 1, ty - 1), ImVec2(x + w + 1, ty + th + 1), diary ? IM_COL32(74, 54, 38, static_cast<int>(255 * a)) : IM_COL32(255, 255, 255, static_cast<int>((g_st.look == Look::Skyrim || SkyUi() ? 40 : 31) * a)));
}
void Pip(ImDrawList* dl, ImVec2 c, float r, ImU32 col, bool fill, bool dotIn = false)
{
	const ImVec2 p[4] = { ImVec2(c.x, c.y - r), ImVec2(c.x + r, c.y), ImVec2(c.x, c.y + r), ImVec2(c.x - r, c.y) };
	if (fill) {
		dl->AddQuadFilled(p[0], p[1], p[2], p[3], col);
	} else {
		dl->AddQuad(p[0], p[1], p[2], p[3], col, (std::max)(1.0f, S(1.4f)));
	}
	if (dotIn) {
		dl->AddQuadFilled(ImVec2(c.x, c.y - r * 0.45f), ImVec2(c.x + r * 0.45f, c.y), ImVec2(c.x, c.y + r * 0.45f), ImVec2(c.x - r * 0.45f, c.y), col);
	}
}

// the gauge's strip: steel's colours by heat (black, dull red, cherry, orange, yellow, white), or the quench's (cold blue
// grey to hot)
// the strip's colours: the heat (black through dull red, cherry, orange and yellow to white), or the quench's
struct HeatStop
{
	float t;
	int   r, g, b;
};
const HeatStop kHeatStops[] = { { 0.0f, 20, 18, 16 }, { 0.3f, 40, 14, 8 }, { 0.44f, 110, 18, 6 }, { 0.58f, 190, 40, 10 }, { 0.72f, 240, 110, 20 }, { 0.86f, 255, 200, 80 }, { 1.0f, 255, 245, 220 } };
const HeatStop kQuenchStops[] = { { 0.0f, 26, 42, 51 }, { 0.3f, 43, 45, 46 }, { 0.7f, 90, 26, 10 }, { 1.0f, 163, 48, 12 } };
ImU32 HeatCol(float t, bool a_quench = false, float a_dim = 0.0f)
{
	const HeatStop* s = a_quench ? kQuenchStops : kHeatStops;
	const int       n = a_quench ? 4 : 7;
	t = std::clamp(t, 0.0f, 1.0f);
	int i = 0;
	while (i + 2 < n && t > s[i + 1].t) {
		++i;
	}
	const float k = std::clamp((t - s[i].t) / (s[i + 1].t - s[i].t), 0.0f, 1.0f);
	float       c[3] = { s[i].r + (s[i + 1].r - s[i].r) * k, s[i].g + (s[i + 1].g - s[i].g) * k, s[i].b + (s[i + 1].b - s[i].b) * k };
	const float d[3] = { 10, 8, 6 };  // (past the needle: darkened toward the plate's iron)
	for (int j = 0; j < 3; ++j) {
		c[j] += (d[j] - c[j]) * a_dim;
	}
	return IM_COL32(static_cast<int>(c[0]), static_cast<int>(c[1]), static_cast<int>(c[2]), 255);
}
// text at a size of its own (not its font's), letter-spaced
float TextSz(ImDrawList* dl, ImFont* f, float sz, ImVec2 p, ImU32 c, const std::string& s, float track, bool draw = true)
{
	float       x = p.x;
	const char* q = s.c_str();
	const char* end = q + s.size();
	while (q < end) {
		const unsigned char ch = static_cast<unsigned char>(*q);
		const int           len = ch < 0x80 ? 1 : ch < 0xE0 ? 2 : ch < 0xF0 ? 3 : 4;
		const char*         e = (std::min)(q + len, end);
		if (draw) {
			dl->AddText(f, sz, ImVec2(x, p.y), c, q, e);
		}
		x += f->CalcTextSizeA(sz, FLT_MAX, 0.0f, q, e).x + track * sz;
		q = e;
	}
	return x - p.x - (s.empty() ? 0.0f : track * sz);
}
// a rounded bar of the strip's colours, in thin columns (each its colour along it), darkened past the needle
void GradBar(ImDrawList* dl, float x0, float y, float x1, float h, float r, float a_cut, bool a_quench)
{
	const float step = (std::max)(1.0f, S(2));
	for (float x = x0; x < x1; x += step) {
		const float xb = (std::min)(x1, x + step), xm = (x + xb) * 0.5f;
		float       dy = 0.0f;
		const float d = xm < x0 + r ? x0 + r - xm : xm > x1 - r ? xm - (x1 - r) : 0.0f;
		if (d > 0.0f) {
			dy = r - std::sqrt((std::max)(0.0f, r * r - d * d));
		}
		const float dim = xm > a_cut ? 0.66f : 0.0f;
		const ImU32 ca = HeatCol((x - x0) / (x1 - x0), a_quench, dim), cb = HeatCol((xb - x0) / (x1 - x0), a_quench, dim);
		dl->AddRectFilledMultiColor(ImVec2(x, y + dy), ImVec2(xb, y + h - dy), ca, cb, cb, ca);
	}
}

// ---- the gauge, up top: a forged plate (the user's pick of the previews). Its title and the metal's colour by
// name; the bar, its band to work it in bracketed and labelled, the needle; the pass and what it means now
void Gauge(float W, float /*H*/)
{
	const auto  h = g_work->hud();
	auto*       dl = ImGui::GetBackgroundDrawList();
	const float w = (std::min)(S(540), W * 0.9f), x0 = W * 0.5f - w * 0.5f, y0 = S(34);
	ImFont*     fl = F.g15b;
	ImFont*     fn = F.g30;
	ImFont*     fs = F.g17;
	ImFont*     fz = F.g13;
	const float nameSz = S(25), padT = S(12), padX = S(24), padB = S(14);
	const float row1 = nameSz * 1.2f, barGap = S(30), barH = S(16), row3Gap = S(16), row3 = fs->FontSize * 1.25f;
	const float ph = padT + row1 + barGap + barH + row3Gap + row3 + padB;
	const ImVec2 a(x0, y0), b(x0 + w, y0 + ph);
	const float  line = (std::max)(1.0f, S(1));
	// the plate: a soft shadow under it, dark iron, a bronze edge and a fainter line inside that
	// (Dear Diary: its framed page; Skyrim: the game's own band, its ends fading)
	if (Diary()) {
		DiaryPage(dl, a, b);
	} else if (SkyUi()) {
		FlatPanel(dl, a, b);
	} else if (g_st.look == Look::Skyrim) {
		Band(dl, ImVec2(a.x - S(60), a.y), ImVec2(b.x + S(60), b.y));
	} else {
		for (int k = 3; k >= 1; --k) {
			dl->AddRectFilled(ImVec2(a.x - S(2) * k, a.y + S(2) * k), ImVec2(b.x + S(2) * k, b.y + S(4) * k), IM_COL32(0, 0, 0, 34));
		}
		dl->AddRectFilled(a, b, IM_COL32(12, 10, 8, 219));
		dl->AddRect(a, b, IM_COL32(201, 164, 107, 140), 0.0f, 0, line);
		dl->AddRect(ImVec2(a.x + S(4), a.y + S(4)), ImVec2(b.x - S(4), b.y - S(4)), IM_COL32(201, 164, 107, 51), 0.0f, 0, line);
	}
	// the title, and the metal's colour by name (lit in its own colour)
	float y = y0 + padT;
	Text(dl, fl, ImVec2(x0 + padX, y + row1 - fl->FontSize * 1.15f), kDimC, Upper(Tr(h.title)), 0.24f);
	std::string nm = Tr(h.heatName);
	if (const auto c = nm.find(':'); c != std::string::npos) {
		nm.resize(c);  // ("White: it's burning": the colour alone; what it means is below)
	}
	nm = Upper(nm);
	const ImU32  hc = HeatCol(static_cast<float>(h.heat));
	const float  nw = TextSz(dl, fn, nameSz, ImVec2(0, 0), 0, nm, 0.06f, false);
	const ImVec2 np(x0 + w - padX - nw, y + (row1 - nameSz) * 0.5f);
	for (int k = 0; k < 8; ++k) {
		const float an = k * 0.785398f;
		TextSz(dl, fn, nameSz, ImVec2(np.x + std::cos(an) * S(3), np.y + std::sin(an) * S(3)), Alpha(hc, 0.09f), nm, 0.06f);
	}
	TextSz(dl, fn, nameSz, np, hc, nm, 0.06f);
	y += row1 + barGap;
	// the bar: the strip's colours, dark past the needle, in a bronze rim
	const float bx0 = x0 + padX, bx1 = x0 + w - padX, r = barH * 0.5f;
	const float nx = bx0 + (bx1 - bx0) * static_cast<float>(Clamp(h.n));
	GradBar(dl, bx0, y, bx1, barH, SkyUi() ? 0.0f : r, nx, h.quench);
	dl->AddRect(ImVec2(bx0, y), ImVec2(bx1, y + barH), g_st.look == Look::Forged ? IM_COL32(201, 164, 107, 115) : g_st.rim, SkyUi() ? 0.0f : r, 0, line);
	// the band to work it in: bracketed over and under the bar, and what it's for
	if (h.z1 > h.z0) {
		const float zx0 = bx0 + (bx1 - bx0) * static_cast<float>(h.z0), zx1 = bx0 + (bx1 - bx0) * static_cast<float>(h.z1);
		const float t = (std::max)(1.5f, S(2));
		const float yt = y - S(8), yb = y + barH + S(8);
		dl->AddRectFilled(ImVec2(zx0, yt), ImVec2(zx1, yt + t), kOk);
		dl->AddRectFilled(ImVec2(zx0, yt), ImVec2(zx0 + t, y - S(3)), kOk);
		dl->AddRectFilled(ImVec2(zx1 - t, yt), ImVec2(zx1, y - S(3)), kOk);
		dl->AddRectFilled(ImVec2(zx0, yb - t), ImVec2(zx1, yb), kOk);
		dl->AddRectFilled(ImVec2(zx0, y + barH + S(3)), ImVec2(zx0 + t, yb), kOk);
		dl->AddRectFilled(ImVec2(zx1 - t, y + barH + S(3)), ImVec2(zx1, yb), kOk);
		const std::string zl = Upper(Tr(h.zoneLabel));
		const float       zw = TextSz(dl, fz, fz->FontSize, ImVec2(0, 0), 0, zl, 0.22f, false);
		TextSz(dl, fz, fz->FontSize, ImVec2((zx0 + zx1) * 0.5f - zw * 0.5f, y - S(24)), kOk, zl, 0.22f);
	}
	// the needle: a white line through the bar, a mark over it pointing down, a little glow
	dl->AddRectFilled(ImVec2(nx - S(3), y - S(6)), ImVec2(nx + S(3), y + barH + S(6)), IM_COL32(255, 255, 255, 50));
	dl->AddRectFilled(ImVec2(nx - S(1), y - S(6)), ImVec2(nx + S(1), y + barH + S(6)), IM_COL32(255, 255, 255, 255));
	dl->AddTriangleFilled(ImVec2(nx - S(6), y - S(11)), ImVec2(nx + S(6), y - S(11)), ImVec2(nx, y - S(4)), IM_COL32(255, 255, 255, 255));
	y += barH + row3Gap;
	// the pass (diamonds: done, this one, still to come), and what it means now
	const bool  passes = !h.quench && !g_work->forQuench();
	const float cy = y + row3 * 0.5f;
	if (passes) {
		const int         p = (std::min)(g_work->pass(), 2);
		const std::string pl = Upper(TrF("Pass {} of {}", p + 1, 3));
		const float       pw = Text(dl, F.g14, ImVec2(x0 + padX, cy - F.g14->FontSize * 0.55f), kDimC, pl, 0.14f);
		float             px = x0 + padX + pw + S(12);
		for (int i = 0; i < 3; ++i) {
			Pip(dl, ImVec2(px, cy), S(5), i <= p ? g_st.pip : kDimC, i < p, i == p);
			px += S(14);
		}
	}
	const std::string st = Said(h.status);
	const ImU32       sc = ColourOf(h.subColour);
	dl->AddText(fs, fs->FontSize, ImVec2(x0 + w - padX - TW(fs, st), cy - fs->FontSize * 0.55f), sc, st.c_str());
}

// ---- the hint and the three bars, along the bottom
void Panel(float W, float H)
{
	const auto  h = g_work->hud();
	auto*       dl = ImGui::GetBackgroundDrawList();
	ImFont*     fh = F.g18;
	const float barW = (std::min)(S(220), W * 0.27f), gap = std::clamp(W * 0.03f, S(12), S(34));
	const float barH = F.g15->FontSize * 1.45f + S(8);
	const float ph = S(12) + fh->FontSize * 1.5f + S(8) + barH + S(16), y0 = H - ph;
	Surface(dl, ImVec2(0, y0), ImVec2(W, H), false);
	if (Config::Get().hints) {
		RichC(dl, fh, W * 0.5f, y0 + S(12) + (fh->FontSize * 1.5f - fh->FontSize) * 0.5f, kInkC, kEmber, Said(h.hint));
	}
	const float y = y0 + S(12) + fh->FontSize * 1.5f + S(8);
	float       x = W * 0.5f - (barW * 3 + gap * 2) * 0.5f;
	Bar(dl, x, y, barW, Tr("SHAPE"), h.shape, kLegend);
	x += barW + gap;
	Bar(dl, x, y, barW, Tr("STEEL"), h.steel, kOk);
	x += barW + gap;
	Bar(dl, x, y, barW, Tr("BLOWS"), h.blows, kEmber);
}

// ---- the keys: bottom right, what does what
void Keys(float W, float H)
{
	if (g_phase != Phase::Working || g_confirm) {
		return;
	}
	const bool  pad = Overlay::UsingPad(), ps = Config::Get().padStyle == 1;
	const char* rt = ps ? "R2" : "RT";
	const char* x = ps ? "Cross" : "A";
	std::vector<std::pair<std::string, std::string>> k;  // what, key
	switch (g_work->phase()) {
	case hf::Phase::Heat:
		k.push_back({ Tr("Bellows, in deeper"), pad ? std::string(rt) : Tr("Hold") });
		k.push_back({ g_work->forQuench() ? Tr("To the trough") : Tr("To the anvil"), pad ? std::string(x) : Tr("Space") });
		break;
	case hf::Phase::Forge:
		k.push_back({ Tr("Aim"), pad ? (ps ? Tr("Left stick") : std::string("LS")) : Tr("Mouse") });
		k.push_back({ Tr("Strike"), pad ? std::string(rt) : Tr("Click") });
		k.push_back({ Tr("Back to the fire"), pad ? std::string(x) : Tr("Space") });
		break;
	case hf::Phase::Quench:
		k.push_back({ Tr("Plunge"), pad ? std::string(rt) : Tr("Hold") });
		k.push_back({ Tr("Keep it moving"), pad ? (ps ? Tr("Left stick") : std::string("LS")) + " \xe2\x86\x95" : Tr("Mouse \xe2\x86\x95") });
		k.push_back({ Tr("Draw it out"), Tr("Let go") });
		break;
	default:
		break;
	}
	k.push_back({ Tr("Look"), pad ? (ps ? Tr("L2 + stick") : Tr("LT + stick")) : Tr("Right-drag") });
	k.push_back({ Tr("Abandon"), pad ? (ps ? "Circle" : "B") : "Esc" });
	k.push_back({ Tr("Sound"), pad ? (ps ? "Share" : "View") : "M" });
	auto*       dl = ImGui::GetForegroundDrawList();
	ImFont*     ft = F.g15;
	ImFont*     fk = F.g13;
	const float kh = fk->FontSize + S(4), lh = kh + S(6);
	const float panelH = S(12) + F.g18->FontSize * 1.5f + S(8) + F.g15->FontSize * 1.45f + S(8) + S(16);
	float       y = H - panelH - S(18) - lh * k.size();
	for (auto [what, key] : k) {
		if (g_st.caps) {
			key = Upper(key);
		}
		const float kw = (std::max)(S(26), TW(fk, key) + S(14));
		const float x1 = W - S(18), kx = x1 - kw;
		if (SkyUi()) {  // SkyUI's key: a filled dark grey cap, white on it
			dl->AddRectFilled(ImVec2(kx, y), ImVec2(x1, y + kh), IM_COL32(52, 52, 52, 235), S(3));
			dl->AddRect(ImVec2(kx, y), ImVec2(x1, y + kh), IM_COL32(255, 255, 255, 40), S(3));
		} else if (Diary()) {  // a rounded bronze outline, the key in the warm text
			dl->AddRectFilled(ImVec2(kx, y), ImVec2(x1, y + kh), IM_COL32(5, 5, 5, 170), S(5));
			dl->AddRect(ImVec2(kx, y), ImVec2(x1, y + kh), g_st.rim, S(5));
		} else {
			dl->AddRectFilled(ImVec2(kx, y), ImVec2(x1, y + kh), IM_COL32(0, 0, 0, 115), S(3));
			dl->AddRect(ImVec2(kx, y), ImVec2(x1, y + kh), IM_COL32(235, 229, 214, 140), S(3));
		}
		dl->AddText(fk, fk->FontSize, ImVec2(kx + (kw - TW(fk, key)) * 0.5f, y + (kh - fk->FontSize) * 0.5f), Diary() ? kInkC : IM_COL32(255, 255, 255, 255), key.c_str());
		ShText(dl, ft, ImVec2(kx - S(8) - TW(ft, what), y + (kh - ft->FontSize) * 0.5f), kDimC, what);
		y += lh;
	}
}

// ---- the live mark: a glowing diamond ring on the work (over everything, as the preview's), pulsing
void Mark()
{
	V      at, n;
	double r = 0;
	if (!g_work || !g_work->markShown(at, n, r)) {
		return;
	}
	float cx, cy, ex, ey;
	const Vec3 c = ToLab(at);
	// its ring's size on the screen: the ring's radius along the work, projected
	const V    side = (std::abs(n.y) < 0.9 ? n.Cross({ 0, 1, 0 }) : n.Cross({ 1, 0, 0 })).Normalized();
	if (!Scene::Project(c, cx, cy) || !Scene::Project(ToLab(at + side * r), ex, ey)) {
		return;
	}
	const float rr = (std::max)(S(7), std::hypot(ex - cx, ey - cy)) * static_cast<float>(1 + 0.08 * std::sin(g_clock * 6));
	const float a = static_cast<float>(0.75 + 0.25 * std::sin(g_clock * 6));
	auto*       dl = ImGui::GetBackgroundDrawList();
	const ImU32 col = Alpha(g_st.mark, a);
	const ImVec2 p[4] = { ImVec2(cx, cy - rr), ImVec2(cx + rr, cy), ImVec2(cx, cy + rr), ImVec2(cx - rr, cy) };
	dl->AddQuad(p[0], p[1], p[2], p[3], IM_COL32(0, 0, 0, static_cast<int>(90 * a)), (std::max)(2.0f, S(4)));
	dl->AddQuad(p[0], p[1], p[2], p[3], col, (std::max)(1.5f, rr * 0.28f));
	const float d = rr * 0.36f;
	dl->AddQuadFilled(ImVec2(cx, cy - d), ImVec2(cx + d, cy), ImVec2(cx, cy + d), ImVec2(cx - d, cy), col);
}

// ---- the pointer: a ring that fills as the hammer comes up (at the anvil), plain otherwise
void Crosshair()
{
	float mx = 0, my = 0;
	Overlay::MousePos(mx, my);
	auto*       dl = ImGui::GetForegroundDrawList();
	const float r = S(13);
	const bool  forge = g_work && g_work->phase() == hf::Phase::Forge;
	const float rd = forge ? static_cast<float>(g_work->ready()) : 1.0f;
	dl->AddCircle(ImVec2(mx, my), r, IM_COL32(0, 0, 0, 110), 40, S(4));
	dl->PathArcTo(ImVec2(mx, my), r, -kPi / 2, -kPi / 2 + 2 * kPi * rd, 40);
	dl->PathStroke(forge && rd >= 1 ? g_st.ring : Alpha(g_st.ring, 0.6f), 0, S(2));
	dl->AddCircleFilled(ImVec2(mx, my), S(2), Alpha(g_st.ring, 0.9f));
}

// a button as the preview's: dark, a hairline border; the main one ember-brown
bool Button(const char* a_id, const std::string& a_text, float a_x, float a_y, bool a_main, float* a_w = nullptr)
{
	const std::string a_label = g_st.caps ? Upper(a_text) : a_text;
	ImFont*     f = F.g19;
	const float w = (std::max)(S(170), TW(f, a_label) + S(28)), h = S(46);
	if (a_w) {
		*a_w = w;
		return false;
	}
	auto*      dl = ImGui::GetWindowDrawList();
	bool       hov = false;
	const bool r = Clicked(a_id, ImVec2(a_x, a_y), ImVec2(a_x + w, a_y + h), &hov, true);
	ImU32 tc = kInkC;
	const ImVec2 a(a_x, a_y), b(a_x + w, a_y + h);
	if (Diary()) {  // dark with a bronze-brown edge; the main one dark red
		if (a_main) {
			dl->AddRectFilledMultiColor(a, b, hov ? IM_COL32(163, 36, 26, 255) : IM_COL32(138, 28, 18, 255), hov ? IM_COL32(163, 36, 26, 255) : IM_COL32(138, 28, 18, 255),
				hov ? IM_COL32(106, 19, 12, 255) : IM_COL32(86, 15, 10, 255), hov ? IM_COL32(106, 19, 12, 255) : IM_COL32(86, 15, 10, 255));
			dl->AddRect(a, b, IM_COL32(176, 86, 60, 255), S(3));
			tc = IM_COL32(251, 227, 198, 255);
		} else {
			dl->AddRectFilledMultiColor(a, b, IM_COL32(23, 19, 19, 255), IM_COL32(23, 19, 19, 255), IM_COL32(11, 9, 9, 255), IM_COL32(11, 9, 9, 255));
			dl->AddRect(a, b, hov ? IM_COL32(196, 148, 106, 255) : IM_COL32(90, 66, 48, 255), S(3));
			tc = hov ? g_st.bright : kInkC;
		}
	} else if (SkyUi()) {  // flat: a thin grey line, lit under the pointer as SkyUI's chosen row, the main one a little lighter
		dl->AddRectFilled(a, b, hov ? IM_COL32(255, 255, 255, 40) : a_main ? IM_COL32(255, 255, 255, 16) : IM_COL32(0, 0, 0, 160));
		dl->AddRect(a, b, hov ? IM_COL32(255, 255, 255, 140) : g_st.rim);
		tc = hov || a_main ? g_st.bright : kInkC;
	} else if (g_st.look == Look::Skyrim) {  // the game's: words on the band, the one under the pointer lit, a faint band behind it
		if (hov) {
			const ImU32 c0 = IM_COL32(255, 255, 255, 0), c1 = IM_COL32(255, 255, 255, 26);
			dl->AddRectFilledMultiColor(a, ImVec2((a.x + b.x) * 0.5f, b.y), c0, c1, c1, c0);
			dl->AddRectFilledMultiColor(ImVec2((a.x + b.x) * 0.5f, a.y), b, c1, c0, c0, c1);
			FadeRule(dl, a.x, b.x, b.y - 1, 0.5f);
		}
		tc = hov ? g_st.bright : a_main ? kInkC : kDimC;
	} else {
		if (a_main) {
			dl->AddRectFilledMultiColor(a, b, IM_COL32(58, 36, 20, 255), IM_COL32(58, 36, 20, 255), IM_COL32(34, 21, 12, 255), IM_COL32(34, 21, 12, 255));
			dl->AddRect(a, b, hov ? IM_COL32(220, 160, 100, 255) : IM_COL32(168, 112, 60, 255), S(2));
		} else {
			dl->AddRectFilled(a, b, IM_COL32(10, 9, 8, 168), S(2));
			dl->AddRect(a, b, hov ? IM_COL32(235, 229, 214, 153) : IM_COL32(235, 229, 214, 71), S(2));
		}
	}
	dl->AddText(f, f->FontSize, ImVec2(a_x + (w - TW(f, a_label)) * 0.5f, a_y + (h - f->FontSize) * 0.5f), tc, a_label.c_str());
	return r;
}
int Buttons(const char* a_id, const std::vector<std::pair<std::string, bool>>& a_bs, float a_cx, float a_y)
{
	float total = 0, w = 0;
	for (const auto& [t, p] : a_bs) {
		Button("", t, 0, 0, p, &w);
		total += w + S(12);
	}
	float x = a_cx - (total - S(12)) * 0.5f;
	int   hit = -1;
	for (std::size_t i = 0; i < a_bs.size(); ++i) {
		ImGui::PushID(a_id);
		ImGui::PushID(static_cast<int>(i));
		Button("", a_bs[i].first, 0, 0, a_bs[i].second, &w);
		if (Button("b", a_bs[i].first, x, a_y, a_bs[i].second)) {
			hit = static_cast<int>(i);
		}
		ImGui::PopID();
		ImGui::PopID();
		x += w + S(12);
	}
	return hit;
}
void Ornament(ImDrawList* a_dl, float a_cx, float a_y, float a_w)
{
	if (Diary()) {  // a knotted double bronze rule: a dark red diamond in a bronze edge, chevrons and two lines out from it
		const float h = (std::max)(1.0f, g_ui), r = S(4.5f), gap = r + S(12);
		const ImU32 c1 = g_st.rim, c0 = Alpha(g_st.rim, 0.0f);
		for (const float d : { -S(1.5f), S(1.5f) }) {
			a_dl->AddRectFilledMultiColor(ImVec2(a_cx - a_w * 0.5f, a_y + d), ImVec2(a_cx - gap, a_y + d + h), c0, c1, c1, c0);
			a_dl->AddRectFilledMultiColor(ImVec2(a_cx + gap, a_y + d), ImVec2(a_cx + a_w * 0.5f, a_y + d + h), c1, c0, c0, c1);
		}
		for (const float sd : { -1.0f, 1.0f }) {  // the chevrons, pointing in
			for (const float o : { S(6), S(11) }) {
				const float x = a_cx + sd * (r + o);
				a_dl->AddLine(ImVec2(x + sd * S(3), a_y - S(4)), ImVec2(x, a_y), c1, h * 1.3f);
				a_dl->AddLine(ImVec2(x, a_y), ImVec2(x + sd * S(3), a_y + S(4)), c1, h * 1.3f);
			}
		}
		a_dl->AddQuadFilled(ImVec2(a_cx, a_y - r), ImVec2(a_cx + r, a_y), ImVec2(a_cx, a_y + r), ImVec2(a_cx - r, a_y), IM_COL32(163, 36, 26, 255));
		a_dl->AddQuad(ImVec2(a_cx, a_y - r), ImVec2(a_cx + r, a_y), ImVec2(a_cx, a_y + r), ImVec2(a_cx - r, a_y), IM_COL32(196, 148, 106, 255), h);
		return;
	}
	if (SkyUi()) {  // a plain grey line, SkyUI's row divider
		a_dl->AddRectFilled(ImVec2(a_cx - a_w * 0.5f, a_y), ImVec2(a_cx + a_w * 0.5f, a_y + (std::max)(1.0f, g_ui)), IM_COL32(255, 255, 255, 46));
		return;
	}
	if (g_st.look == Look::Skyrim) {  // the game's: a hairline that fades at both ends
		FadeRule(a_dl, a_cx - a_w * 0.5f, a_cx + a_w * 0.5f, a_y, 0.62f);
		return;
	}
	const ImU32 c0 = IM_COL32(235, 229, 214, 0), c1 = IM_COL32(235, 229, 214, 178);
	const float h = (std::max)(1.0f, g_ui);
	a_dl->AddRectFilledMultiColor(ImVec2(a_cx - a_w * 0.5f, a_y), ImVec2(a_cx, a_y + h), c0, c1, c1, c0);
	a_dl->AddRectFilledMultiColor(ImVec2(a_cx, a_y), ImVec2(a_cx + a_w * 0.5f, a_y + h), c1, c0, c0, c1);
	const float r = S(5.6f);
	a_dl->AddQuadFilled(ImVec2(a_cx, a_y - r), ImVec2(a_cx + r, a_y), ImVec2(a_cx, a_y + r), ImVec2(a_cx - r, a_y), IM_COL32(0, 0, 0, 255));
	a_dl->AddQuad(ImVec2(a_cx, a_y - r), ImVec2(a_cx + r, a_y), ImVec2(a_cx, a_y + r), ImVec2(a_cx - r, a_y), kInkC, (std::max)(1.0f, g_ui));
}

std::string StatName() { return Tr("Damage"); }
std::string StatText(double a_v) { return fmt::format("{:.0f}", a_v); }

// ---- Quick or by hand (the preview's opening card)
void AskCard(float W, float H)
{
	const float h = S(28) + F.g18->FontSize * 1.45f + F.g46->FontSize * 1.05f + S(12) + S(12) + S(12) + F.g21->FontSize * 1.4f + S(14) + F.g18->FontSize * 1.45f + S(10) +
	                F.g16->FontSize * 1.45f + S(18) + S(46) + S(30);
	const float y0 = H * 0.5f - h * 0.5f;
	BeginArea("##ask", ImVec2(0, y0), ImVec2(W, h));
	auto* dl = ImGui::GetWindowDrawList();
	Surface(dl, ImVec2(0, y0), ImVec2(W, y0 + h), true);
	float y = y0 + S(28);
	RichC(dl, F.g18, W * 0.5f, y, kDimC, kDimC, Tr("Blacksmith Forge"), false);
	y += F.g18->FontSize * 1.45f;
	const std::string t = Tr("FORGE");
	Text(dl, F.g46, ImVec2(W * 0.5f - Measure(F.g46, t, 0.09f) * 0.5f, y), kInkC, t, 0.09f);
	y += F.g46->FontSize * 1.05f + S(12);
	Ornament(dl, W * 0.5f, y + S(6), (std::min)(S(520), W * 0.8f));
	y += S(24);
	RichC(dl, F.g21, W * 0.5f, y, kInkC, kInkC, g_job.name, false);
	y += F.g21->FontSize * 1.4f + S(14) - S(10);
	RichC(dl, F.g18, W * 0.5f, y, kDimC, kInkC, fmt::format("{}: <b>{}</b> \xc2\xb7 {}", StatName(), StatText(g_job.stat0), Tr(g_work->metal().name)), false);
	y += F.g18->FontSize * 1.45f + S(10);
	const auto& c = Config::Get();
	RichC(dl, F.g16, W * 0.5f, y, g_st.soft, g_st.bright,
		TrF("<b>By hand:</b> a Fine {} is {:+.0f}%, Superb {:+.0f}%, Masterwork {:+.0f}%; a Crude one {:+.0f}%. Quick keeps the forge's own.", WorkNoun(), c.fine,
			c.superb, c.masterwork, c.crude),
		false);
	y += F.g16->FontSize * 1.45f;
	if (c.rankCap) {  // how far their rank lets them go
		RichC(dl, F.g16, W * 0.5f, y, g_st.soft, g_st.bright,
			TrF("Your Smithing ({}) makes you a {} smith: you can forge up to <b>{}</b>.", g_smithing, Tr(hf::kQualities[SmithRank(g_smithing)]), Tr(hf::kQualities[g_work->qualityCap()])), false);
		y += F.g16->FontSize * 1.45f;
	}
	y += S(18);
	switch (Buttons("ask", { { Tr("Quick"), false }, { Tr("Forge by Hand"), true } }, W * 0.5f, y)) {
	case 0: Post(Act::Quick); break;
	case 1: Post(Act::ByHand); break;
	default: break;
	}
	ImGui::End();
}

void ConfirmBox(float W, float H)
{
	auto* bg = ImGui::GetBackgroundDrawList();
	bg->AddRectFilled(ImVec2(0, 0), ImVec2(W, H), IM_COL32(0, 0, 0, 90));
	const float h = S(170), y0 = H * 0.42f - h * 0.5f;
	BeginArea("##confirm", ImVec2(0, y0), ImVec2(W, h));
	auto* dl = ImGui::GetWindowDrawList();
	Surface(dl, ImVec2(0, y0), ImVec2(W, y0 + h), true);
	RichC(dl, F.g21, W * 0.5f, y0 + S(36), kInkC, kEmber, Tr("Abandon the work? <b>The forge's own item</b> is kept."));
	switch (Buttons("confirm", { { Tr("Abandon"), false }, { Tr("Keep going"), true } }, W * 0.5f, y0 + S(92))) {
	case 0: Post(Act::AbandonYes); break;
	case 1: Post(Act::AbandonNo); break;
	default: break;
	}
	ImGui::End();
}

// ---- the result card (the preview's #res): low on the screen, the blade held up above it
void ResultCard(float W, float H)
{
	const auto&  c = g_work->card();
	const double t = g_clock - g_phaseAt;
	const float  a = static_cast<float>(Clamp(t / 0.6)), rise = S(18) * (1.0f - a);
	const int    qi = c.qi;
	const double v0 = g_job.stat0, v1 = Named::StatAt(g_job.obj, Config::Bonus(qi));
	const int    rows = static_cast<int>(c.rows.size());
	const float  rowH = F.g15->FontSize * 1.45f + S(8) + S(8);
	const float  h = S(22) + F.g18->FontSize * 1.45f + F.g34->FontSize * 1.05f + S(20) + F.g18->FontSize * 1.45f + S(6) + F.g15->FontSize + S(10) + S(10) + F.g16->FontSize * 1.45f + S(6) +
	                F.g19->FontSize * 1.45f + S(10) + rowH * ((rows + 1) / 2) + S(12) + S(46) + S(22);
	const float y0 = H - h - S(16) + rise;
	g_cardTop = y0;
	BeginArea("##res", ImVec2(0, y0), ImVec2(W, h));
	auto* dl = ImGui::GetWindowDrawList();
	Surface(dl, ImVec2(0, y0), ImVec2(W, y0 + h), true);
	float y = y0 + S(22);
	RichC(dl, F.g18, W * 0.5f, y, Alpha(kDimC, a), Alpha(kDimC, a), Tr("Forged by hand"), false);
	y += F.g18->FontSize * 1.45f;
	{
		const std::string tt = Upper(g_job.name), q = " (" + Tr(hf::kQualities[qi]) + ")";
		const float       w = Measure(F.g34, tt, 0.09f) + TW(F.g34, q);
		const float       x = W * 0.5f - w * 0.5f;
		Text(dl, F.g34, ImVec2(x, y), Alpha(kInkC, a), tt, 0.09f);
		dl->AddText(F.g34, F.g34->FontSize, ImVec2(x + Measure(F.g34, tt, 0.09f), y), Alpha(g_st.bright, a), q.c_str());
	}
	y += F.g34->FontSize * 1.05f + S(10);
	Ornament(dl, W * 0.5f, y, (std::min)(S(520), W * 0.8f));
	y += S(10);
	{
		const ImU32       em = std::abs(v1 - v0) < 0.5 ? kInkC : v1 > v0 ? kOk : kBad;
		const std::string eff = std::abs(v1 - v0) < 0.5 ? fmt::format("{}: <b>{}</b>", StatName(), StatText(v1))
		                                                : fmt::format("{}: {} \xe2\x86\x92 <b>{}</b>", StatName(), StatText(v0), StatText(v1));
		RichC(dl, F.g18, W * 0.5f, y, Alpha(kDimC, a), Alpha(em, a), eff + (qi != 1 ? "  \xc2\xb7  " + g_resultName : ""), false);
	}
	y += F.g18->FontSize * 1.45f + S(6);
	{  // the ladder
		std::vector<std::string> names;
		float                    tw = 0;
		for (int i = 0; i < 5; ++i) {
			const float m = Config::Bonus(i);
			names.push_back(Tr(hf::kQualities[i]) + (m != 0 ? fmt::format(" {:+.0f}%", m) : ""));
			tw += TW(F.g15, names.back()) + S(18) + S(4);
		}
		float x = W * 0.5f - (tw - S(4)) * 0.5f;
		for (int i = 0; i < 5; ++i) {
			const float bw = TW(F.g15, names[i]) + S(18), bh = F.g15->FontSize + S(4);
			const bool  hit = i == qi;
			if (SkyUi()) {  // the grade it came out: SkyUI's chosen-row bar; the others plain
				if (hit) {
					dl->AddRectFilled(ImVec2(x, y), ImVec2(x + bw, y + bh), IM_COL32(255, 255, 255, static_cast<int>(46 * a)));
				}
			} else if (Diary()) {  // the grade it came out: dark red in a red-bronze edge; the others in a dark well
				if (hit) {
					dl->AddRectFilledMultiColor(ImVec2(x, y), ImVec2(x + bw, y + bh), Alpha(IM_COL32(122, 24, 16, 255), a), Alpha(IM_COL32(122, 24, 16, 255), a),
						Alpha(IM_COL32(78, 14, 9, 255), a), Alpha(IM_COL32(78, 14, 9, 255), a));
				} else {
					dl->AddRectFilled(ImVec2(x, y), ImVec2(x + bw, y + bh), Alpha(IM_COL32(5, 5, 5, 200), a));
				}
				dl->AddRect(ImVec2(x, y), ImVec2(x + bw, y + bh), Alpha(hit ? IM_COL32(160, 64, 44, 255) : IM_COL32(74, 54, 38, 255), a), S(2));
			} else {
				if (hit) {
					dl->AddRectFilled(ImVec2(x, y), ImVec2(x + bw, y + bh), g_st.look == Look::Skyrim ? IM_COL32(255, 255, 255, static_cast<int>(22 * a)) : IM_COL32(255, 179, 90, static_cast<int>(36 * a)));
				}
				dl->AddRect(ImVec2(x, y), ImVec2(x + bw, y + bh), hit ? Alpha(g_st.look == Look::Skyrim ? IM_COL32(255, 255, 255, 200) : kEmber, a) : IM_COL32(255, 255, 255, static_cast<int>(31 * a)));
			}
			dl->AddText(F.g15, F.g15->FontSize, ImVec2(x + S(9), y + S(2)), hit ? Alpha(g_st.bright, a) : Alpha(kDimC, a), names[i].c_str());
			x += bw + S(4);
		}
	}
	y += F.g15->FontSize + S(10) + S(10);
	RichC(dl, F.g16, W * 0.5f, y, Alpha(g_st.soft, a), Alpha(g_st.bright, a),
		TrF("Overall <b>{}%</b> \xc2\xb7 70% Fine \xc2\xb7 85% Superb \xc2\xb7 94% Masterwork \xc2\xb7 under 45% Crude", static_cast<int>(std::round(c.overall * 100))), false);
	y += F.g16->FontSize * 1.45f + S(6);
	if (c.earned >= 0) {  // held to their rank
		RichC(dl, F.g16, W * 0.5f, y, Alpha(g_st.soft, a), Alpha(kEmber, a),
			TrF("The work was <b>{}</b>, but your Smithing ({}) makes it no better than {}.", Tr(hf::kQualities[c.earned]), g_smithing, Tr(hf::kQualities[c.qi])), false);
		y += F.g16->FontSize * 1.45f + S(4);
	}
	RichC(dl, F.g19, W * 0.5f, y, Alpha(kInkC, a), Alpha(kInkC, a), Tr(c.verdict), false);
	y += F.g19->FontSize * 1.45f + S(10);
	{  // the stats: two columns of bars
		const float        cw = (std::min)(S(240), (W * 0.9f - S(30)) * 0.5f), gx = W * 0.5f - (cw * 2 + S(30)) * 0.5f;
		for (int i = 0; i < rows; ++i) {
			const ImU32 col = i == 0 ? kLegend : i == 1 ? kOk : i == 2 ? kEmber : i == 4 ? g_st.info : kInkC;
			Bar(dl, gx + (i % 2) * (cw + S(30)), y + (i / 2) * rowH, cw, Said(c.rows[i].first), c.rows[i].second * a, col, a);
		}
		y += rowH * ((rows + 1) / 2) + S(12) - S(8);
	}
	switch (Buttons("res", { { Tr("Forge another"), true }, { Tr("Finished"), false } }, W * 0.5f, y)) {
	case 0: Post(Act::Again); break;
	case 1: Post(Act::Finished); break;
	default: break;
	}
	ImGui::End();
}

void ToastLine(float W, float H)
{
	if (g_toastT <= 0 || g_toast.empty()) {
		return;
	}
	// the preview's: 44 px, letter-spaced 0.06 em, upper case, centred on 38% down, one line with a soft dark shadow under it
	// (text-shadow 0 2px 14px #000), faded in and out over 0.35 s
	const float a = static_cast<float>(Clamp((1.6 - g_toastT) / 0.35) * Clamp(g_toastT / 0.35));
	auto*       dl = ImGui::GetForegroundDrawList();
	ImFont*     f = F.g46 ? F.g46 : F.g34;
	const std::string t = Upper(Said(g_toast));
	const float w = Measure(f, t, 0.06f) - 0.06f * f->FontSize;
	const ImVec2 at(W * 0.5f - w * 0.5f, H * 0.38f - f->FontSize * 0.5f);
	for (const float r : { S(11), S(7), S(3.5f) }) {  // the shadow: dark, soft, a little below
		Glow(dl, f, ImVec2(at.x, at.y + S(2)), Alpha(IM_COL32(0, 0, 0, 255), 0.07f * a), t, 0.06f, r);
	}
	Text(dl, f, at, Alpha(kInkC, a), t, 0.06f);
}

void DrawAll()
{
	Ui::LoadArt();
	ApplyStyle();
	// (Dear Diary: the light condensed type, for this frame's drawing)
	const Ui::Fonts keep = F;
	if (Diary()) {
		F.g13 = Ui::FL.g13, F.g14 = Ui::FL.g14, F.g15 = Ui::FL.g15, F.g15b = Ui::FL.g15b, F.g16 = Ui::FL.g16, F.g17 = Ui::FL.g17;
		F.g18 = Ui::FL.g18, F.g19 = Ui::FL.g19, F.g21 = Ui::FL.g21, F.g30 = Ui::FL.g30, F.g34 = Ui::FL.g34, F.g46 = Ui::FL.g46;
	}
	auto& io = ImGui::GetIO();
	io.MouseDrawCursor = false;
	const float W = io.DisplaySize.x, H = io.DisplaySize.y;
	switch (g_phase) {
	case Phase::Loading:
		TextC(ImGui::GetBackgroundDrawList(), F.g16, W * 0.5f, H - S(40), kDimC, Tr("Lighting the forge..."));
		break;
	case Phase::Ask:
		AskCard(W, H);
		break;
	case Phase::Working:
		if (g_work) {
			Mark();
			Gauge(W, H);
			Panel(W, H);
			Keys(W, H);
			ToastLine(W, H);
		}
		if (g_confirm) {
			ConfirmBox(W, H);
		}
		break;
	case Phase::Result:
		ResultCard(W, H);
		if (g_cardTop > 0) {  // the finished blade turns in the hand
			const std::string t = Overlay::UsingPad() ? Tr("LT + stick to turn it") : Tr("Drag to turn it");
			TextC(ImGui::GetForegroundDrawList(), F.g15, W * 0.5f, g_cardTop - S(26), kDimC, t, 0.04f, 0.6f);
		}
		break;
	default:
		break;
	}
	// while it's worked, the preview's ring (the game's cursor hidden); the cards, the game's own cursor (or ours with a controller)
	// (the ring drawn all the while it's worked, steady, whatever the game's cursor is doing; and never ImGui's own arrow, which
	// it would draw too, over ours: we draw every pointer ourselves)
	const bool working = g_phase == Phase::Working && !g_confirm;
	Overlay::HideGameCursor(working);
	if (working) {
		Crosshair();
	} else if (!Overlay::GameCursorShown()) {
		Diary() ? Ui::Cursor(IM_COL32(231, 200, 166, 245)) : Ui::Cursor();
	}
	ImGui::SetMouseCursor(ImGuiMouseCursor_None);
	F = keep;
}
