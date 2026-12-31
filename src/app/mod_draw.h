// mod_draw.h - draws the Lua mods' overlay (nba.text, nba.rect, nba.line, nba.image; roadmap 1.6) on the
// frontend overlay canvas, which has the game's own size, so game-screen pixels map 1:1. The
// scripts count from the left edge of the 4:3 picture; left: where that is in a wider one.
// age: how many frames the picture is behind the memory a script reads in on_frame: 2 for the
// board's own, 1 for the wide view's, which is taken before it is scanned out (2 when the game
// did not draw in the last frame). pan: how far the
// wide view's camera is to the right of the game's (it stops earlier at the ends of the court).
#pragma once
#include "mods.h"
#include "ui/canvas.h"
#include <cmath>
#include <cstdlib>

inline void draw_mod_overlay(canvas &cv, const std::vector<mod_draw> &list, int left = 0, int age = 2, int pan = 0, int crop = 0, int top = 0)
{
	auto plot = [&](int x, int y, u32 c) {
		if (x < 0 || y < 0 || x >= cv.w || y >= cv.h) return;
		int a = int(c >> 24);
		if (a >= 255) cv.px[size_t(y) * size_t(cv.w) + size_t(x)] = c;
		else if (a > 0) cv.blend(x, y, 1, 1, c | 0xff000000u, a);
	};
	for (mod_draw d : list)
	{
		if (d.age && d.age != age) continue;
		d.x += left - int(std::lround(double(d.depth) * pan));
		if (crop)
		{
			// a closer view starts at the game's row `top`; what is not in the arena stays where the
			// game's own text does (wide_view::hud_drop)
			const int up = d.y < 48 ? 0 : d.y >= 174 ? crop : crop / 2;
			d.y -= d.depth != 0 ? top : up;
			if (d.type == mod_draw::line) d.y2 -= d.depth2 != 0 ? top : up;
		}
		if (d.type == mod_draw::line) d.x2 += left - int(std::lround(double(d.depth2) * pan));
		int a = int(d.color >> 24);
		switch (d.type)
		{
			case mod_draw::text: cv.text(d.x, d.y, d.s, d.color | 0xff000000u, d.scale); break;
			case mod_draw::fill:
				if (a >= 255) cv.fill(d.x, d.y, d.x2, d.y2, d.color);
				else cv.blend(d.x, d.y, d.x2, d.y2, d.color | 0xff000000u, a);
				break;
			case mod_draw::rect:
				if (d.x2 <= 0 || d.y2 <= 0) break;
				for (int x = d.x; x < d.x + d.x2; x++) { plot(x, d.y, d.color); plot(x, d.y + d.y2 - 1, d.color); }
				for (int y = d.y + 1; y < d.y + d.y2 - 1; y++) { plot(d.x, y, d.color); plot(d.x + d.x2 - 1, y, d.color); }
				break;
			case mod_draw::image:
				if (d.pic)
					for (int y = 0; y < d.pic->h; y++)
						for (int x = 0; x < d.pic->w; x++) plot(d.x + x, d.y + y, d.pic->at(x, y));
				break;
			case mod_draw::line:
			{
				int x = d.x, y = d.y, dx = std::abs(d.x2 - d.x), dy = -std::abs(d.y2 - d.y);
				int sx = d.x < d.x2 ? 1 : -1, sy = d.y < d.y2 ? 1 : -1, err = dx + dy;
				for (int n = 0; n < 4096; n++)
				{
					plot(x, y, d.color);
					if (x == d.x2 && y == d.y2) break;
					int e2 = 2 * err;
					if (e2 >= dy) { err += dy; x += sx; }
					if (e2 <= dx) { err += dx; y += sy; }
				}
				break;
			}
		}
	}
}
