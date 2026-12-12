// gl_present.cpp - see gl_present.h
#include "gl_present.h"
#include "shaders.h"
#include <algorithm>
#include <cstring>
#include <vector>

// minimal GL definitions (no system GL headers needed)
typedef unsigned int GLenum;
typedef unsigned int GLuint;
typedef int GLint;
typedef int GLsizei;
typedef float GLfloat;
typedef char GLchar;
typedef unsigned char GLboolean;
typedef void GLvoid;
#ifndef APIENTRY
#ifdef _WIN32
#define APIENTRY __stdcall
#else
#define APIENTRY
#endif
#endif
#define GL_TEXTURE_2D 0x0DE1
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_TEXTURE_WRAP_S 0x2802
#define GL_TEXTURE_WRAP_T 0x2803
#define GL_LINEAR 0x2601
#define GL_CLAMP_TO_EDGE 0x812F
#define GL_RGBA 0x1908
#define GL_RGBA8 0x8058
#define GL_BGRA 0x80E1
#define GL_UNSIGNED_BYTE 0x1401
#define GL_UNSIGNED_INT_8_8_8_8_REV 0x8367
#define GL_FLOAT 0x1406
#define GL_TRIANGLE_STRIP 0x0005
#define GL_COLOR_BUFFER_BIT 0x00004000
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_VERTEX_SHADER 0x8B31
#define GL_COMPILE_STATUS 0x8B81
#define GL_LINK_STATUS 0x8B82
#define GL_UNPACK_ALIGNMENT 0x0CF5
#define GL_UNPACK_ROW_LENGTH 0x0CF2
#define GL_TEXTURE0 0x84C0
#define GL_BLEND 0x0BE2
#define GL_SRC_ALPHA 0x0302
#define GL_ONE_MINUS_SRC_ALPHA 0x0303
#define GL_TIME_ELAPSED 0x88BF
#define GL_QUERY_RESULT 0x8866
#define GL_QUERY_RESULT_AVAILABLE 0x8867
typedef unsigned long long GLuint64;
// timer queries (GL 3.3 / ARB_timer_query); optional: without them the shader guard is off
typedef void (APIENTRY *PFN_glGenQueries)(GLsizei, GLuint *);
typedef void (APIENTRY *PFN_glDeleteQueries)(GLsizei, const GLuint *);
typedef void (APIENTRY *PFN_glBeginQuery)(GLenum, GLuint);
typedef void (APIENTRY *PFN_glEndQuery)(GLenum);
typedef void (APIENTRY *PFN_glGetQueryObjectiv)(GLuint, GLenum, GLint *);
typedef void (APIENTRY *PFN_glGetQueryObjectui64v)(GLuint, GLenum, GLuint64 *);
static PFN_glGenQueries q_gen;
static PFN_glDeleteQueries q_del;
static PFN_glBeginQuery q_begin;
static PFN_glEndQuery q_end;
static PFN_glGetQueryObjectiv q_geti;
static PFN_glGetQueryObjectui64v q_get64;

#define GLFUNCS \
	F(void, glGenTextures, (GLsizei, GLuint *)) \
	F(void, glDeleteTextures, (GLsizei, const GLuint *)) \
	F(void, glBindTexture, (GLenum, GLuint)) \
	F(void, glTexParameteri, (GLenum, GLenum, GLint)) \
	F(void, glTexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const GLvoid *)) \
	F(void, glTexSubImage2D, (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const GLvoid *)) \
	F(void, glPixelStorei, (GLenum, GLint)) \
	F(void, glViewport, (GLint, GLint, GLsizei, GLsizei)) \
	F(void, glClearColor, (GLfloat, GLfloat, GLfloat, GLfloat)) \
	F(void, glClear, (GLenum)) \
	F(void, glDrawArrays, (GLenum, GLint, GLsizei)) \
	F(GLenum, glGetError, (void)) \
	F(GLuint, glCreateShader, (GLenum)) \
	F(void, glShaderSource, (GLuint, GLsizei, const GLchar *const *, const GLint *)) \
	F(void, glCompileShader, (GLuint)) \
	F(void, glGetShaderiv, (GLuint, GLenum, GLint *)) \
	F(void, glGetShaderInfoLog, (GLuint, GLsizei, GLsizei *, GLchar *)) \
	F(void, glDeleteShader, (GLuint)) \
	F(GLuint, glCreateProgram, (void)) \
	F(void, glAttachShader, (GLuint, GLuint)) \
	F(void, glBindAttribLocation, (GLuint, GLuint, const GLchar *)) \
	F(void, glLinkProgram, (GLuint)) \
	F(void, glGetProgramiv, (GLuint, GLenum, GLint *)) \
	F(void, glGetProgramInfoLog, (GLuint, GLsizei, GLsizei *, GLchar *)) \
	F(void, glDeleteProgram, (GLuint)) \
	F(void, glUseProgram, (GLuint)) \
	F(GLint, glGetUniformLocation, (GLuint, const GLchar *)) \
	F(void, glUniform1i, (GLint, GLint)) \
	F(void, glUniform1f, (GLint, GLfloat)) \
	F(void, glUniform2f, (GLint, GLfloat, GLfloat)) \
	F(void, glVertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const GLvoid *)) \
	F(void, glEnableVertexAttribArray, (GLuint)) \
	F(void, glActiveTexture, (GLenum)) \
	F(void, glReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, GLvoid *)) \
	F(void, glEnable, (GLenum)) \
	F(void, glDisable, (GLenum)) \
	F(void, glBlendFunc, (GLenum, GLenum))

#define F(ret, name, args) typedef ret (APIENTRY *PFN_##name) args; static PFN_##name p_##name;
GLFUNCS
#undef F

static bool load_gl(std::string &err)
{
#define F(ret, name, args) p_##name = (PFN_##name)SDL_GL_GetProcAddress(#name); if (!p_##name) { err = "OpenGL function missing: " #name; return false; }
	GLFUNCS
#undef F
	return true;
}

static GLuint compile(GLenum type, const std::string &src, std::string &err)
{
	GLuint s = p_glCreateShader(type);
	const char *c = src.c_str();
	p_glShaderSource(s, 1, &c, nullptr);
	p_glCompileShader(s);
	GLint ok = 0;
	p_glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
	if (!ok)
	{
		char log[2048] = {};
		p_glGetShaderInfoLog(s, sizeof(log) - 1, nullptr, log);
		err = log;
		p_glDeleteShader(s);
		return 0;
	}
	return s;
}

bool gl_presenter::init(SDL_Window *win, std::string &err)
{
	m_win = win;
	m_ctx = SDL_GL_CreateContext(win);
	if (!m_ctx) { err = SDL_GetError(); return false; }
	SDL_GL_MakeCurrent(win, m_ctx);
	if (!load_gl(err)) { shutdown(); return false; }
	SDL_GL_SetSwapInterval(0);      // the game paces itself (~54.7 Hz)
	q_gen = (PFN_glGenQueries)SDL_GL_GetProcAddress("glGenQueries");
	q_del = (PFN_glDeleteQueries)SDL_GL_GetProcAddress("glDeleteQueries");
	q_begin = (PFN_glBeginQuery)SDL_GL_GetProcAddress("glBeginQuery");
	q_end = (PFN_glEndQuery)SDL_GL_GetProcAddress("glEndQuery");
	q_geti = (PFN_glGetQueryObjectiv)SDL_GL_GetProcAddress("glGetQueryObjectiv");
	q_get64 = (PFN_glGetQueryObjectui64v)SDL_GL_GetProcAddress("glGetQueryObjectui64v");
	bool ext = SDL_GL_ExtensionSupported("GL_ARB_timer_query") || SDL_GL_ExtensionSupported("GL_EXT_timer_query");
	// OpenGL ES (phones, R7.6): the same queries under EXT names
	if (!ext && SDL_GL_ExtensionSupported("GL_EXT_disjoint_timer_query"))
	{
		ext = true;
		q_gen = (PFN_glGenQueries)SDL_GL_GetProcAddress("glGenQueriesEXT");
		q_del = (PFN_glDeleteQueries)SDL_GL_GetProcAddress("glDeleteQueriesEXT");
		q_begin = (PFN_glBeginQuery)SDL_GL_GetProcAddress("glBeginQueryEXT");
		q_end = (PFN_glEndQuery)SDL_GL_GetProcAddress("glEndQueryEXT");
		q_geti = (PFN_glGetQueryObjectiv)SDL_GL_GetProcAddress("glGetQueryObjectivEXT");
		q_get64 = (PFN_glGetQueryObjectui64v)SDL_GL_GetProcAddress("glGetQueryObjectui64vEXT");
	}
	m_timing = q_gen && q_del && q_begin && q_end && q_geti && q_get64 && ext;
	SDL_Log("OpenGL: GPU timing %s", m_timing ? "on" : "not available (the shader guard is off)");
	if (m_timing)
	{
		q_gen(4, m_query);
		p_glGetError();
	}

	// desktop GL 2.1 takes GLSL 1.10; GLES/ANGLE contexts take GLSL ES 1.00
	const char *versions[2] = { "#version 110\n", "#version 100\n" };
	int vi = 0;
	for (int i = 0; i <= kNumShaders + 1; i++)  // the last two are the side-fill blur and the overlay
	{
		const shader_def def = i < kNumShaders ? kShaders[i] : i == kNumShaders ? shader_def{ "side fill", kSideBlur } : shader_def{ "overlay", kOverlay };
		std::string e;
		GLuint v = 0, f = 0;
		for (; vi < 2; vi++)
		{
			v = compile(GL_VERTEX_SHADER, std::string(versions[vi]) + kVertexShader, e);
			f = v ? compile(GL_FRAGMENT_SHADER, std::string(versions[vi]) + kFragHeader + def.src, e) : 0;
			if (v && f) break;
			if (v) p_glDeleteShader(v);
			v = 0;
		}
		if (!v || !f) { err = std::string("shader '") + def.name + "': " + e; shutdown(); return false; }
		GLuint p = p_glCreateProgram();
		p_glAttachShader(p, v);
		p_glAttachShader(p, f);
		p_glBindAttribLocation(p, 0, "a_pos");
		p_glBindAttribLocation(p, 1, "a_uv");
		p_glLinkProgram(p);
		p_glDeleteShader(v);
		p_glDeleteShader(f);
		GLint ok = 0;
		p_glGetProgramiv(p, GL_LINK_STATUS, &ok);
		if (!ok)
		{
			char log[2048] = {};
			p_glGetProgramInfoLog(p, sizeof(log) - 1, nullptr, log);
			err = std::string("shader '") + def.name + "': " + log;
			p_glDeleteProgram(p);
			shutdown();
			return false;
		}
		if (i < kNumShaders) m_prog[m_nprog++] = p; else if (i == kNumShaders) m_blur = p; else m_ovprog = p;
	}
	p_glGenTextures(1, &m_tex);
	m_ok = true;
	return true;
}

void gl_presenter::shutdown()
{
	if (m_ctx)
	{
		if (m_timing && q_del) q_del(4, m_query);
		m_timing = false;
		if (p_glDeleteProgram) for (int i = 0; i < m_nprog; i++) p_glDeleteProgram(m_prog[i]);
		if (m_tex && p_glDeleteTextures) p_glDeleteTextures(1, &m_tex);
		if (m_bezel && p_glDeleteTextures) p_glDeleteTextures(1, &m_bezel);
		if (m_blur && p_glDeleteProgram) p_glDeleteProgram(m_blur);
		if (m_ovprog && p_glDeleteProgram) p_glDeleteProgram(m_ovprog);
		SDL_GL_DeleteContext(m_ctx);
	}
	m_ctx = nullptr;
	m_nprog = 0;
	m_tex = 0;
	m_bezel = m_blur = m_ovprog = 0;
	m_tw = m_th = 0;
	m_ok = false;
}

void gl_presenter::present(const uint32_t *px, int w, int h, int shader, const view_rect &view, float scan_strength, bool swap_now, int side_fill)
{
	if (!m_ok) return;
	shader = std::clamp(shader, 0, m_nprog - 1);
	p_glActiveTexture(GL_TEXTURE0);
	p_glBindTexture(GL_TEXTURE_2D, m_tex);
	p_glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
	// ARGB8888 -> RGBA bytes (GL_BGRA isn't available on GLES/ANGLE contexts)
	static std::vector<uint32_t> conv;
	conv.resize(size_t(w) * h);
	for (size_t i = 0; i < conv.size(); i++)
	{
		uint32_t v = px[i];
		conv[i] = 0xff000000u | (v & 0x0000ff00u) | ((v >> 16) & 0xffu) | ((v & 0xffu) << 16);
	}
	if (w != m_tw || h != m_th)
	{
		p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		p_glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, conv.data());
		m_tw = w; m_th = h;
	}
	else
		p_glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, conv.data());

	int ww, wh;
	SDL_GL_GetDrawableSize(m_win, &ww, &wh);
	int x = view.x, y = view.y, dw = view.w, dh = view.h;
	// GPU time: read the oldest query that is ready (never waiting for one), start this frame's
	if (m_timing)
	{
		for (int i = 1; i <= 4; i++)
		{
			int const k = (m_qi + i) % 4;
			if (!m_query_used[k]) continue;
			GLint ready = 0;
			q_geti(m_query[k], GL_QUERY_RESULT_AVAILABLE, &ready);
			if (!ready) continue;
			GLuint64 ns = 0;
			q_get64(m_query[k], GL_QUERY_RESULT, &ns);
			m_gpu_ms = double(ns) / 1e6;
			m_query_used[k] = false;
		}
		if (m_query_used[m_qi]) m_timing_skip = true;   // all four still in flight: skip timing this frame
		else { q_begin(GL_TIME_ELAPSED, m_query[m_qi]); m_timing_skip = false; }
	}
	p_glViewport(0, 0, ww, wh);
	p_glClearColor(0, 0, 0, 1);
	p_glClear(GL_COLOR_BUFFER_BIT);
	static const float quad[] = { -1, -1, 0, 1, 1, -1, 1, 1, -1, 1, 0, 0, 1, 1, 1, 0 };
	// the overlay frames a 4:3 picture; a wider picture (a menu, Widescreen, Stretch) would be covered by it
	bool const framed = side_fill == 2 && m_bezel && dh > 0 && dw * 3 <= dh * 4 + 3;
	if (framed && !m_ov_alpha) draw_overlay(ww, wh);    // an opaque image goes behind the picture
	if ((dw < ww || dh < wh) && side_fill == 1)
	{
		// behind the picture, over the whole window
		GLuint bp = m_blur;
		p_glUseProgram(bp);
		float q[16];
		memcpy(q, quad, sizeof(q));
		{
			// enlarge the picture until it covers the window, cutting what sticks out
			float pa = float(dw) / float(dh), wa = float(ww) / float(wh);
			float ku = wa > pa ? 1.0f : wa / pa, kv = wa > pa ? pa / wa : 1.0f;
			for (int i = 0; i < 4; i++) { q[i * 4 + 2] = 0.5f + (q[i * 4 + 2] - 0.5f) * ku; q[i * 4 + 3] = 0.5f + (q[i * 4 + 3] - 0.5f) * kv; }
		}
		p_glUniform1i(p_glGetUniformLocation(bp, "u_tex"), 0);
		p_glUniform2f(p_glGetUniformLocation(bp, "u_src"), float(w), float(h));
		p_glUniform2f(p_glGetUniformLocation(bp, "u_out"), float(ww), float(wh));
		p_glUniform2f(p_glGetUniformLocation(bp, "u_origin"), 0.0f, 0.0f);
		p_glUniform1f(p_glGetUniformLocation(bp, "u_opt"), 0.30f);
		p_glUniform1f(p_glGetUniformLocation(bp, "u_smooth"), 1.0f);
		p_glVertexAttribPointer(0, 2, GL_FLOAT, 0, 16, q);
		p_glVertexAttribPointer(1, 2, GL_FLOAT, 0, 16, q + 2);
		p_glEnableVertexAttribArray(0);
		p_glEnableVertexAttribArray(1);
		p_glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
		p_glBindTexture(GL_TEXTURE_2D, m_tex);
	}
	p_glViewport(x, wh - y - dh, dw, dh);

	GLuint p = m_prog[shader];
	p_glUseProgram(p);
	p_glUniform1i(p_glGetUniformLocation(p, "u_tex"), 0);
	p_glUniform2f(p_glGetUniformLocation(p, "u_src"), float(w), float(h));
	p_glUniform2f(p_glGetUniformLocation(p, "u_out"), float(dw), float(dh));
	float opt = shader == 2 ? scan_strength : shader == 4 ? 1.0f : 0.0f;
	p_glUniform1f(p_glGetUniformLocation(p, "u_opt"), opt);
	p_glUniform1f(p_glGetUniformLocation(p, "u_smooth"), view.smooth ? 1.0f : 0.0f);
	p_glUniform2f(p_glGetUniformLocation(p, "u_origin"), float(x), float(wh - y - dh));
	p_glVertexAttribPointer(0, 2, GL_FLOAT, 0, 16, quad);
	p_glVertexAttribPointer(1, 2, GL_FLOAT, 0, 16, quad + 2);
	p_glEnableVertexAttribArray(0);
	p_glEnableVertexAttribArray(1);
	p_glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	if (framed && m_ov_alpha) draw_overlay(ww, wh);     // a border with an opening goes over it
	if (m_hud_on && m_hud) draw_hud(ww, wh);                               // the touch controls, over everything
	if (m_timing && !m_timing_skip)
	{
		q_end(GL_TIME_ELAPSED);
		m_query_used[m_qi] = true;
		m_qi = (m_qi + 1) % 4;
	}
	if (swap_now) SDL_GL_SwapWindow(m_win);
}

void gl_presenter::overlay_rect(int win_w, int win_h, int img_w, int img_h, int &x, int &w)
{
	// the height of the window, its own shape, centred (wider than the window: the sides are cut)
	w = img_h > 0 ? int(double(img_w) * win_h / img_h + 0.5) : win_w;
	x = (win_w - w) / 2;
}

void gl_presenter::draw_overlay(int ww, int wh)
{
	int ox, ow;
	overlay_rect(ww, wh, m_ov_w, m_ov_h, ox, ow);
	p_glViewport(ox, 0, ow, wh);
	p_glBindTexture(GL_TEXTURE_2D, m_bezel);
	p_glUseProgram(m_ovprog);
	p_glUniform1i(p_glGetUniformLocation(m_ovprog, "u_tex"), 0);
	p_glUniform1f(p_glGetUniformLocation(m_ovprog, "u_opt"), m_ov_alpha ? m_ov_opacity : 1.0f);
	static const float q[] = { -1, -1, 0, 1, 1, -1, 1, 1, -1, 1, 0, 0, 1, 1, 1, 0 };
	p_glVertexAttribPointer(0, 2, GL_FLOAT, 0, 16, q);
	p_glVertexAttribPointer(1, 2, GL_FLOAT, 0, 16, q + 2);
	p_glEnableVertexAttribArray(0);
	p_glEnableVertexAttribArray(1);
	if (m_ov_alpha) { p_glEnable(GL_BLEND); p_glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); }
	p_glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	if (m_ov_alpha) p_glDisable(GL_BLEND);
	p_glBindTexture(GL_TEXTURE_2D, m_tex);
}

void gl_presenter::draw_hud(int ww, int wh)
{
	p_glViewport(0, 0, ww, wh);
	p_glBindTexture(GL_TEXTURE_2D, m_hud);
	p_glUseProgram(m_ovprog);
	p_glUniform1i(p_glGetUniformLocation(m_ovprog, "u_tex"), 0);
	p_glUniform1f(p_glGetUniformLocation(m_ovprog, "u_opt"), 1.0f);
	static const float q[] = { -1, -1, 0, 1, 1, -1, 1, 1, -1, 1, 0, 0, 1, 1, 1, 0 };
	p_glVertexAttribPointer(0, 2, GL_FLOAT, 0, 16, q);
	p_glVertexAttribPointer(1, 2, GL_FLOAT, 0, 16, q + 2);
	p_glEnableVertexAttribArray(0);
	p_glEnableVertexAttribArray(1);
	p_glEnable(GL_BLEND);
	p_glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	p_glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	p_glDisable(GL_BLEND);
	p_glBindTexture(GL_TEXTURE_2D, m_tex);
}

void gl_presenter::set_hud(const uint8_t *rgba, int w, int h)
{
	if (!m_ok) return;
	if (!rgba || w <= 0 || h <= 0)
	{
		if (m_hud) p_glDeleteTextures(1, &m_hud);
		m_hud = 0;
		return;
	}
	if (!m_hud) p_glGenTextures(1, &m_hud);
	p_glActiveTexture(GL_TEXTURE0);
	p_glBindTexture(GL_TEXTURE_2D, m_hud);
	p_glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	p_glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
	if (m_tex) p_glBindTexture(GL_TEXTURE_2D, m_tex);
}

void gl_presenter::set_overlay(const uint8_t *rgba, int w, int h)
{
	if (!m_ok) return;
	if (!rgba || w <= 0 || h <= 0)
	{
		if (m_bezel) p_glDeleteTextures(1, &m_bezel);
		m_bezel = 0;
		return;
	}
	m_ov_w = w; m_ov_h = h;
	m_ov_alpha = false;
	for (size_t i = 3; i < size_t(w) * h * 4 && !m_ov_alpha; i += 4) m_ov_alpha = rgba[i] != 255;
	if (!m_bezel) p_glGenTextures(1, &m_bezel);
	p_glActiveTexture(GL_TEXTURE0);
	p_glBindTexture(GL_TEXTURE_2D, m_bezel);
	p_glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	p_glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
	if (m_tex) p_glBindTexture(GL_TEXTURE_2D, m_tex);
}

void gl_presenter::swap() { if (m_ok) SDL_GL_SwapWindow(m_win); }

void gl_presenter::drawable_size(int &w, int &h) const
{
	w = h = 0;
	if (m_win) SDL_GL_GetDrawableSize(m_win, &w, &h);
}

bool gl_presenter::capture(std::vector<uint8_t> &rgb, int &w, int &h)
{
	if (!m_ok) return false;
	drawable_size(w, h);
	if (w <= 0 || h <= 0) return false;
	std::vector<uint8_t> rgba(size_t(w) * h * 4);
	p_glPixelStorei(0x0D05 /* GL_PACK_ALIGNMENT */, 1);
	p_glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
	rgb.resize(size_t(w) * h * 3);
	for (int y = 0; y < h; y++)                  // GL rows run bottom to top
		for (int x = 0; x < w; x++)
		{
			const uint8_t *s = &rgba[(size_t(h - 1 - y) * w + x) * 4];
			uint8_t *d = &rgb[(size_t(y) * w + x) * 3];
			d[0] = s[0]; d[1] = s[1]; d[2] = s[2];
		}
	return true;
}

bool gl_presenter::set_vsync(bool on)
{
	if (!m_ctx) return false;
	if (!on) return SDL_GL_SetSwapInterval(0) == 0;
	// adaptive: a late frame tears instead of waiting a whole refresh
	if (SDL_GL_SetSwapInterval(-1) == 0) return true;
	return SDL_GL_SetSwapInterval(1) == 0;
}
