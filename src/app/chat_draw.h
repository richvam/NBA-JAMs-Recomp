// chat_draw.h - the online chat over the game, as in Fightcade: at the bottom left of the
// picture without a box, "Name: text", the name in a colour of its own and the text in white.
// Drawn into a picture of the window's size, so it is sharp and no video filter touches it.
#pragma once
#include "chat_font.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace chat
{
struct line { std::string name; uint32_t color = 0xffffff; std::string text; float alpha = 1.0f; };   // color: 0xRRGGBB

// easy to read on the court and on black, and to tell apart
constexpr uint32_t kColors[] = { 0x5fb8ff, 0x4be08a, 0xffd24a, 0xff8ca0, 0xd98cff, 0x5fe3e0, 0xc3e05a, 0xf0b8ff };
constexpr uint32_t kSystem = 0xff7a2a;      // the program's own lines ("System")
constexpr int kColorCount = int(sizeof kColors / sizeof kColors[0]);

inline float text_width(const std::string &s, float em)
{
	float w = 0;
	for (unsigned char c : s) if (c >= 32 && c < 127) w += float(chat_font::glyphs[c - 32].advance) / 16.0f;
	return w * em / float(chat_font::EM);
}

// broken at spaces, a word longer than a line anywhere; the first line has `used` less room
inline std::vector<std::string> wrap_width(const std::string &s, float em, float full, float used = 0)
{
	float w = full - used;
	std::vector<std::string> out;
	std::string cur;
	size_t i = 0;
	while (i < s.size())
	{
		size_t e = s.find(' ', i);
		if (e == std::string::npos) e = s.size();
		std::string word = s.substr(i, e - i);
		if (!cur.empty() && text_width(cur + " " + word, em) > w) { out.push_back(cur); cur.clear(); w = full; }
		if (cur.empty())
			while (word.size() > 1 && text_width(word, em) > w)
			{
				size_t n = word.size();
				while (n > 1 && text_width(word.substr(0, n), em) > w) n--;
				out.push_back(word.substr(0, n));
				word.erase(0, n);
				w = full;
			}
		cur += (cur.empty() ? "" : " ") + word;
		i = e + 1;
	}
	if (!cur.empty() || out.empty()) out.push_back(cur);
	return out;
}

namespace detail
{
inline void blend(std::vector<uint8_t> &px, int w, int h, int x, int y, uint32_t rgb, float a)
{
	if (x < 0 || y < 0 || x >= w || y >= h || a <= 0.004f) return;
	uint8_t *d = &px[(size_t(y) * size_t(w) + size_t(x)) * 4];
	const float da = float(d[3]) / 255.0f, oa = a + da * (1 - a);
	for (int k = 0; k < 3; k++) d[k] = uint8_t(std::lround((float((rgb >> (16 - 8 * k)) & 255) * a + float(d[k]) * da * (1 - a)) / oa));
	d[3] = uint8_t(std::lround(oa * 255.0f));
}

inline float grey(const chat_font::glyph &g, int x, int y)
{
	if (x < 0 || y < 0 || x >= g.w || y >= g.h) return 0;
	const int i = y * g.w + x;
	const uint8_t b = chat_font::pixels[g.at + i / 2];
	return float(i & 1 ? b & 15 : b >> 4) / 15.0f;
}

// how much of the output pixel at (x, y), relative to the pen on the baseline, is ink
inline float ink(const chat_font::glyph &g, float x, float y, float step)
{
	float sum = 0;
	constexpr int N = 3;
	for (int j = 0; j < N; j++)
		for (int i = 0; i < N; i++)
		{
			const float sx = (x + (float(i) + 0.5f) / N) * step - float(g.x) - 0.5f, sy = (y + (float(j) + 0.5f) / N) * step - float(g.y) - 0.5f;
			const int ix = int(std::floor(sx)), iy = int(std::floor(sy));
			const float fx = sx - float(ix), fy = sy - float(iy);
			sum += (grey(g, ix, iy) * (1 - fx) + grey(g, ix + 1, iy) * fx) * (1 - fy) + (grey(g, ix, iy + 1) * (1 - fx) + grey(g, ix + 1, iy + 1) * fx) * fy;
		}
	return sum / (N * N);
}
}

// text with its baseline at y, in one colour, with a dark edge so that it shows on any picture
inline void draw_text(std::vector<uint8_t> &px, int w, int h, float x, int y, const std::string &s, float em, uint32_t rgb, float alpha)
{
	const float step = float(chat_font::EM) / em;
	const int edge = std::max(1, int(std::lround(em / 14.0f)));
	for (int pass = 0; pass < 2; pass++)
	{
		float pen = x;
		for (unsigned char c : s)
		{
			if (c < 32 || c > 126) continue;
			const chat_font::glyph &g = chat_font::glyphs[c - 32];
			const int px0 = int(std::floor(pen)), x0 = int(std::floor(float(g.x) / step)) - 1, x1 = int(std::ceil(float(g.x + g.w) / step)) + 2,
			          y0 = int(std::floor(float(g.y) / step)) - 1, y1 = int(std::ceil(float(g.y + g.h) / step)) + 2;
			const float frac = pen - float(px0);
			if (g.w)
				for (int yy = y0; yy < y1; yy++)
					for (int xx = x0; xx < x1; xx++)
					{
						const float a = detail::ink(g, float(xx) - frac, float(yy), step);
						if (a <= 0.004f) continue;
						if (pass) detail::blend(px, w, h, px0 + xx, y + yy, rgb, a * alpha);
						else
							for (int dy = -edge; dy <= edge; dy++)
								for (int dx = -edge; dx <= edge; dx++) if (dx || dy) detail::blend(px, w, h, px0 + xx + dx, y + yy + dy, 0x000000, a * alpha * 0.45f);
					}
			pen += float(g.advance) / 16.0f / step;
		}
	}
}

// The newest line last, at the bottom of the game's picture (box, in pixels of px); a long
// message goes on under its name, over at most half the picture (more on a narrow one).
// px: RGBA, w x h, drawn over what is there. Returns the number of rows drawn; what does not
// fit in `most` rows is left out, the oldest first.
struct box { int x, y, w, h; };
inline int draw(std::vector<uint8_t> &px, int w, int h, const box &b, const std::vector<line> &lines, int most = 8)
{
	if (lines.empty() || b.w < 80 || b.h < 60) return 0;
	const int pitch = std::max(12, int(std::lround(float(b.h) * 0.032f)));
	const float em = float(pitch) * 0.78f, left = float(b.x) + em * 0.4f, room = std::min(float(b.w) - em, std::max(float(b.w) * 0.5f, em * 24));
	int row = 0;
	for (size_t i = lines.size(); i-- > 0;)
	{
		const line &l = lines[i];
		const std::string who = l.name + ":";
		const float first = text_width(who + " ", em);
		const std::vector<std::string> t = wrap_width(l.text, em, room, first);
		const int n = int(t.size());
		if (row && row + n > most) break;
		for (int k = 0; k < n; k++)
		{
			const int y = b.y + b.h - int(em * 0.6f) - (row + n - 1 - k) * pitch;
			if (!k) draw_text(px, w, h, left, y, who, em, l.color, l.alpha);
			draw_text(px, w, h, k ? left : left + first, y, t[size_t(k)], em, 0xffffff, l.alpha);
		}
		row += n;
	}
	return row;
}
}
