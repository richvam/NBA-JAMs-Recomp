// photo_cam.h - the camera of photo mode (roadmap W7.2): a flat picture that is moved and zoomed.
// Pure arithmetic: no SDL and no OpenGL in here, so it is tested without a display.
#pragma once
#include "view.h"
#include <algorithm>
#include <cmath>

struct photo_cam
{
	// 400 columns by 254 lines are a 4:3 picture: a column is this much of a line's height wide
	static constexpr double COLUMN = 254.0 * 4.0 / 3.0 / 400.0;
	static constexpr double NEAREST = 48;      // lines in the window when zoomed all the way in

	int w = 400, h = 254;                      // the picture
	double x = 200, y = 127;                   // the point in the middle of the window, in the picture's pixels
	double lines = 254;                        // how many lines the window is high: fewer is nearer

	double line_px(int wh) const { return wh / lines; }              // window pixels a line
	double column_px(int wh) const { return line_px(wh) * COLUMN; }  // and a column

	// far enough to see all of the picture
	double farthest(int ww, int wh) const { return std::max(double(h), w * COLUMN * wh / std::max(1, ww)); }

	// the window stays inside the picture; where the picture is smaller than the window, it is centred
	void clamp(int ww, int wh)
	{
		lines = std::clamp(lines, NEAREST, farthest(ww, wh));
		auto keep = [](double at, double half, double size) { return half * 2 >= size ? size / 2 : std::clamp(at, half, size - half); };
		x = keep(x, ww / column_px(wh) / 2, w);
		y = keep(y, lines / 2, h);
	}

	// by that many window pixels
	void move(double dx, double dy, int ww, int wh)
	{
		x += dx / column_px(wh);
		y += dy / line_px(wh);
		clamp(ww, wh);
	}

	// factor above 1: nearer. What is at (px, py) in the window stays there
	void zoom(double factor, double px, double py, int ww, int wh)
	{
		const double ax = x + (px - ww / 2.0) / column_px(wh), ay = y + (py - wh / 2.0) / line_px(wh);
		lines = std::clamp(lines / factor, NEAREST, farthest(ww, wh));
		x = ax - (px - ww / 2.0) / column_px(wh);
		y = ay - (py - wh / 2.0) / line_px(wh);
		clamp(ww, wh);
	}

	// the part of the picture to draw, in whole pixels, and where it goes. Its edge pixels can
	// reach a little past the window, so that the picture moves smoothly
	struct part { int x, y, w, h; view_rect to; };
	part crop(int ww, int wh) const
	{
		const double cx = column_px(wh), ly = line_px(wh);
		const double left = x - ww / cx / 2, top = y - lines / 2;
		part p;
		p.x = std::clamp(int(std::floor(left + 1e-9)), 0, w - 1);
		p.y = std::clamp(int(std::floor(top + 1e-9)), 0, h - 1);
		p.w = std::clamp(int(std::ceil(left + ww / cx - 1e-9)), p.x + 1, w) - p.x;
		p.h = std::clamp(int(std::ceil(top + lines - 1e-9)), p.y + 1, h) - p.y;
		p.to.x = int(std::lround((p.x - left) * cx));
		p.to.y = int(std::lround((p.y - top) * ly));
		p.to.w = std::max(1, int(std::lround((p.x + p.w - left) * cx)) - p.to.x);
		p.to.h = std::max(1, int(std::lround((p.y + p.h - top) * ly)) - p.to.y);
		return p;
	}
};
