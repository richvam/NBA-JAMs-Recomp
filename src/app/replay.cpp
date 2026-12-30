// replay.cpp - see replay.h
#include "replay.h"
#include "miniz.h"
#include <algorithm>
#include <cmath>

namespace
{
const uint8_t kMagic[4] = { 'N', 'J', 'R', 'P' };
const uint32_t kFormat = 2;                       // 1 was a save state and inputs, never released
const uint32_t kMaxRaw = 256u << 20;

uint16_t pack(const cabinet_inputs::player &p)
{
	return uint16_t(p.up | p.down << 1 | p.left << 2 | p.right << 3 | p.shoot << 4 | p.pass << 5 | p.turbo << 6 | p.start << 7 | p.coin << 8 | p.cpu << 9);
}

void unpack(unsigned v, cabinet_inputs::player &p)
{
	p.up = v & 1; p.down = v >> 1 & 1; p.left = v >> 2 & 1; p.right = v >> 3 & 1; p.shoot = v >> 4 & 1;
	p.pass = v >> 5 & 1; p.turbo = v >> 6 & 1; p.start = v >> 7 & 1; p.coin = v >> 8 & 1; p.cpu = v >> 9 & 1;
}

struct writer
{
	std::vector<uint8_t> b;
	void num(uint64_t v, int n) { for (int i = 0; i < n; i++) b.push_back(uint8_t(v >> (8 * i))); }
	void bytes(const std::vector<uint8_t> &v) { num(v.size(), 4); b.insert(b.end(), v.begin(), v.end()); }
	void str(const std::string &s) { num(s.size(), 4); b.insert(b.end(), s.begin(), s.end()); }
};

struct reader
{
	const uint8_t *p;
	size_t left;
	bool ok = true;
	bool need(size_t n) { if (n > left) ok = false; return ok; }
	uint64_t num(int n)
	{
		if (!need(size_t(n))) return 0;
		uint64_t v = 0;
		for (int i = 0; i < n; i++) v |= uint64_t(p[i]) << (8 * i);
		p += n; left -= size_t(n);
		return v;
	}
	std::string str()
	{
		size_t n = size_t(num(4));
		if (!need(n)) return {};
		std::string s(reinterpret_cast<const char *>(p), n);
		p += n; left -= n;
		return s;
	}
	std::vector<uint8_t> bytes()
	{
		size_t n = size_t(num(4));
		if (!need(n)) return {};
		std::vector<uint8_t> v(p, p + n);
		p += n; left -= n;
		return v;
	}
};

size_t checks_for(uint32_t frames) { return (size_t(frames) + replay::kCheckEvery - 1) / replay::kCheckEvery; }
} // namespace

void replay::record(const cabinet_inputs &in, bool reset, const arcade_machine &m)
{
	if (count() % kCheckEvery == 0) checks.push_back(m.state_hash());
	add(in, reset);
}

void replay::record(const cabinet_inputs &in, bool reset, uint32_t hash_before)
{
	if (count() % kCheckEvery == 0) checks.push_back(hash_before);
	add(in, reset);
}

void replay::add(const cabinet_inputs &in, bool reset)
{
	for (const auto &p : in.p) { uint16_t v = pack(p); frames.push_back(uint8_t(v)); frames.push_back(uint8_t(v >> 8)); }
	frames.push_back(uint8_t(in.service | in.test << 1 | in.volume_up << 2 | in.volume_down << 3 | reset << 4));
}

cabinet_inputs replay::at(uint32_t frame, bool &reset) const
{
	cabinet_inputs in{};
	reset = false;
	if (frame >= count()) return in;
	const uint8_t *f = &frames[size_t(frame) * kFrameBytes];
	for (int s = 0; s < 4; s++) unpack(unsigned(f[2 * s] | f[2 * s + 1] << 8), in.p[s]);
	in.service = f[8] & 1; in.test = f[8] >> 1 & 1; in.volume_up = f[8] >> 2 & 1; in.volume_down = f[8] >> 3 & 1;
	reset = f[8] >> 4 & 1;
	return in;
}

std::vector<replay::held> replay::history(int pad, uint32_t before, size_t max_rows) const
{
	std::vector<held> rows;
	if (pad < 0 || pad > 3) return rows;
	before = std::min(before, count());
	const uint32_t last = before > 33000 ? before - 33000 : 0;
	for (uint32_t f = before; f-- > last;)
	{
		cabinet_inputs::player p{};
		const uint8_t *b = &frames[size_t(f) * kFrameBytes + size_t(pad) * 2];
		unpack(unsigned(b[0] | b[1] << 8), p);
		const int x = int(p.right) - int(p.left), y = int(p.down) - int(p.up);
		if (rows.empty() || rows.back().x != x || rows.back().y != y || rows.back().shoot != p.shoot || rows.back().pass != p.pass || rows.back().turbo != p.turbo)
		{
			if (rows.size() >= max_rows) break;
			rows.push_back({ 0, x, y, p.shoot, p.pass, p.turbo });
		}
		rows.back().frames++;
	}
	return rows;
}

void replay::cut(uint32_t frames_kept, size_t answers_kept)
{
	frames.resize(std::min(frames.size(), size_t(frames_kept) * kFrameBytes));
	checks.resize(std::min(checks.size(), checks_for(count())));
	answers.resize(std::min(answers.size(), answers_kept));
	while (!names.empty() && names.back().frame > frames_kept) names.pop_back();
}

void replay::note_name(int seat, const std::string &name)
{
	if (seat < 0 || seat > 3 || names.size() >= 1000 || name_at(seat, count()) == name) return;
	names.push_back({ count(), uint8_t(seat), name.substr(0, 40) });
}

std::string replay::name_at(int seat, uint32_t frame) const
{
	std::string n;
	for (const seat_name &s : names) if (s.seat == seat && s.frame <= frame) n = s.name;
	return n;
}

std::vector<uint8_t> replay::encode() const
{
	writer body;
	body.num(uint64_t(dips.free_play | dips.four_players << 1 | dips.video_clips << 2 | dips.powerup_test << 3 | dips.test_switch << 4 | 1 << 5), 1);   // bit 5: Hangtime ran with the four-players switch
	body.num(uint64_t(dips.country), 1);
	body.num(seed, 4);
	body.bytes(nvram);
	body.bytes(frames);
	body.num(checks.size(), 4);
	for (uint32_t c : checks) body.num(c, 4);
	body.num(end_hash, 4);
	body.num(answers.size(), 4);
	for (const mod_answer &a : answers) { body.num(a.ok, 1); body.str(a.text); }
	if (!names.empty())
	{
		body.num(names.size(), 4);
		for (const seat_name &s : names) { body.num(s.frame, 4); body.num(s.seat, 1); body.str(s.name); }
	}
	if (body.b.size() > kMaxRaw) return {};

	writer w;
	w.b.assign(kMagic, kMagic + 4);
	w.num(kFormat, 4);
	w.str(build); w.str(game); w.str(mods);
	w.num(uint64_t(started_at), 8);
	w.num(players, 1); w.num(online, 1);
	w.num(fingerprint, 4);
	w.num(count(), 4);
	mz_ulong n = mz_compressBound(mz_ulong(body.b.size()));
	std::vector<uint8_t> z(n);
	if (mz_compress2(z.data(), &n, body.b.data(), mz_ulong(body.b.size()), 6) != MZ_OK) return {};
	z.resize(n);
	w.num(body.b.size(), 4);
	w.bytes(z);
	w.num(mz_crc32(MZ_CRC32_INIT, w.b.data(), w.b.size()), 4);
	return w.b;
}

bool replay::decode(const std::vector<uint8_t> &file, replay &out, std::string &err, bool header_only)
{
	if (file.size() < 12 || !std::equal(kMagic, kMagic + 4, file.begin())) { err = "it is not a replay file"; return false; }
	if (file.size() > kMaxFile) { err = "it is too large"; return false; }
	reader r{ file.data() + 4, file.size() - 8 };
	if (r.num(4) != kFormat) { err = "it was made by a version with another replay format"; return false; }
	reader tail{ file.data() + file.size() - 4, 4 };
	if (tail.num(4) != mz_crc32(MZ_CRC32_INIT, file.data(), file.size() - 4)) { err = "the file is damaged or incomplete"; return false; }
	err = "the file is damaged";
	replay rp;
	rp.build = r.str(); rp.game = r.str(); rp.mods = r.str();
	rp.started_at = int64_t(r.num(8));
	rp.players = uint8_t(r.num(1)); rp.online = r.num(1) != 0;
	rp.fingerprint = uint32_t(r.num(4));
	rp.length = uint32_t(r.num(4));
	if (!r.ok) return false;
	if (header_only) { err.clear(); out = std::move(rp); return true; }

	// zlib cannot shrink anything to less than about a thousandth: a size beyond that is not believed
	const uint64_t raw_size = r.num(4);
	const std::vector<uint8_t> z = r.bytes();
	if (!r.ok || r.left || raw_size > kMaxRaw || raw_size > uint64_t(z.size()) * 1100 + 1024) return false;
	std::vector<uint8_t> raw(size_t(raw_size) + 1);
	mz_ulong got = mz_ulong(raw_size);
	if (mz_uncompress(raw.data(), &got, z.data(), mz_ulong(z.size())) != MZ_OK || got != raw_size) return false;
	reader b{ raw.data(), size_t(raw_size) };
	const unsigned sw = unsigned(b.num(1));
	rp.dips.free_play = sw & 1; rp.dips.four_players = sw >> 1 & 1; rp.dips.video_clips = sw >> 2 & 1;
	rp.dips.powerup_test = sw >> 3 & 1; rp.dips.test_switch = sw >> 4 & 1;
	// before that bit Hangtime always ran as the two-player cabinet, whatever the switch said
	if (!(sw >> 5 & 1) && (rp.game == "nbahangt" || rp.game == "nbamht")) rp.dips.four_players = false;
	rp.dips.country = std::min(int(b.num(1)), 2);
	rp.seed = uint32_t(b.num(4));
	rp.nvram = b.bytes();
	rp.frames = b.bytes();
	const size_t nc = size_t(b.num(4));
	if (!b.need(nc * 4)) return false;
	for (size_t i = 0; i < nc; i++) rp.checks.push_back(uint32_t(b.num(4)));
	rp.end_hash = uint32_t(b.num(4));
	const size_t na = size_t(b.num(4));
	if (!b.need(na * 5)) return false;                       // each is at least 5 bytes
	for (size_t i = 0; i < na && b.ok; i++) { mod_answer a; a.ok = b.num(1) != 0; a.text = b.str(); rp.answers.push_back(std::move(a)); }
	if (b.ok && b.left)
	{
		const size_t nn = size_t(b.num(4));
		if (nn > 1000) return false;
		for (size_t i = 0; i < nn && b.ok; i++) { seat_name s; s.frame = uint32_t(b.num(4)); s.seat = uint8_t(b.num(1)); s.name = b.str(); if (s.seat > 3 || s.name.size() > 40) return false; rp.names.push_back(std::move(s)); }
	}
	if (!b.ok || b.left || rp.frames.size() % kFrameBytes || rp.count() != rp.length || !rp.count() || rp.checks.size() != checks_for(rp.count())) return false;
	err.clear();
	out = std::move(rp);
	return true;
}

// ---------------------------------------------------------------- playing
bool replay_player::begin(replay rp, arcade_machine &m, mod_manager &mods, size_t max_marks)
{
	end();
	m_rp = std::move(rp);
	m_mach = &m;
	m_mods = &mods;
	m_max_marks = std::max<size_t>(max_marks, 4);
	return !m_rp.checks.empty() && m.state_hash() == m_rp.checks[0];
}

void replay_player::end()
{
	*this = replay_player();
}

void replay_player::check()
{
	const size_t k = m_pos / replay::kCheckEvery;
	if (m_pos % replay::kCheckEvery || k < m_seen.size()) return;    // seen on the way before
	const uint32_t h = m_mach->state_hash();
	m_seen.push_back(h);
	if (m_drift < 0 && k < m_rp.checks.size() && h != m_rp.checks[k]) m_drift = m_pos;
}

void replay_player::add_mark()
{
	if (m_pos % replay::kCheckEvery || !m_no_marks.empty()) return;
	auto at = std::lower_bound(m_marks.begin(), m_marks.end(), m_pos, [](const mark &a, uint32_t f) { return a.frame < f; });
	if (at != m_marks.end() && at->frame == m_pos) return;
	mark k;
	k.frame = m_pos;
	k.answers = m_mods->outside().at;
	if (!m_mach->save_state_to(k.mach)) { m_no_marks = m_mach->state_error(); return; }
	if (!m_mods->save_state(k.scripts, m_no_marks)) { if (m_no_marks.empty()) m_no_marks = "a Lua mod's state cannot be saved"; return; }
	m_no_marks.clear();
	m_marks.insert(at, std::move(k));
	if (m_marks.size() <= m_max_marks) return;
	// one too many: drop the one missed least, where the gap left is small for its distance
	// from here (never the first, which is the way back to the start)
	size_t worst = 1;
	double least = 1e300;
	for (size_t i = 1; i + 1 < m_marks.size(); i++)
	{
		const double gap = double(m_marks[i + 1].frame) - double(m_marks[i - 1].frame);
		const double score = gap / (std::fabs(double(m_marks[i].frame) - double(m_pos)) + 600.0);
		if (score < least) { least = score; worst = i; }
	}
	m_marks.erase(m_marks.begin() + long(worst));
}

bool replay_player::step()
{
	if (!m_mach || at_end()) return false;
	add_mark();
	bool reset = false;
	cabinet_inputs in = m_rp.at(m_pos, reset);
	if (reset) m_mach->reset();              // as while recording: before the frame's check
	check();
	cabinet_inputs none{};
	m_mods->apply_presses(none);             // the mods' own presses are in the recording: only counted down
	m_mods->take_inputs(in);
	m_mach->set_inputs(in);
	m_mach->run_frame();
	m_mods->frame();
	m_pos++;
	if (at_end() && m_drift < 0 && m_mach->state_hash() != m_rp.end_hash) m_drift = m_pos;
	return true;
}

bool replay_player::seek(uint32_t frame, std::string &why)
{
	if (!m_mach) return false;
	frame = std::min(frame, count());
	if (frame < m_pos)
	{
		const mark *from = nullptr;
		for (const mark &k : m_marks) if (k.frame <= frame) from = &k;
		if (!from) { why = m_no_marks.empty() ? "there is no way back from here" : m_no_marks; return false; }
		bool mach_ok = true;
		if (!m_mods->load_state(from->scripts, why, [&] { mach_ok = m_mach->load_state(from->mach); return mach_ok; }))
		{
			if (!mach_ok) why = m_mach->state_error();
			return false;
		}
		m_mods->outside().at = from->answers;
		m_pos = from->frame;
	}
	m_target = frame;
	m_seeking = m_pos < m_target;
	return true;
}

bool replay_player::seek_step()
{
	if (!m_seeking) return false;
	const bool ran = step();
	m_seeking = ran && m_pos < m_target;
	return ran;
}

bool replay_player::hold(std::string &why)
{
	m_has_held = false;
	if (!m_mach || m_seeking) { why = "the replay is on its way to another place"; return false; }
	mark k;
	k.frame = m_pos;
	k.answers = m_mods->outside().at;
	if (!m_mach->save_state_to(k.mach)) { why = m_mach->state_error(); return false; }
	if (!m_mods->save_state(k.scripts, why)) { if (why.empty()) why = "a Lua mod's state cannot be saved"; return false; }
	m_held = std::move(k);
	m_has_held = true;
	return true;
}

bool replay_player::back_to_held(std::string &why)
{
	if (!m_mach || !m_has_held) { why = "there is no way back"; return false; }
	bool mach_ok = true;
	if (!m_mods->load_state(m_held.scripts, why, [&] { mach_ok = m_mach->load_state(m_held.mach); return mach_ok; }))
	{
		if (!mach_ok) why = m_mach->state_error();
		return false;
	}
	mod_outside &o = m_mods->outside();      // the mods get the recorded answers again
	o.mode = mod_outside::play;
	o.list = m_rp.answers;
	o.at = m_held.answers;
	m_pos = m_held.frame;
	m_target = m_pos;
	m_seeking = false;
	return true;
}

replay replay_player::up_to_here() const
{
	replay r = m_rp;
	r.checks = m_seen;                       // as it ran here, which another version may have done differently
	r.cut(m_pos, m_mods->outside().at);
	return r;
}
