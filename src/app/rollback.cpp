// rollback.cpp - see rollback.h
#include "rollback.h"
#include <algorithm>

void rollback_sync::start(int nplayers, int local_slot, int max_predict, u32 first)
{
	m_n = std::clamp(nplayers, 1, 4);
	m_local = local_slot;
	m_max_predict = std::clamp(max_predict, 1, MAX_PREDICT);
	m_head = m_confirmed = m_first = first;
	m_dirty = ~0u;
	m_failed = false;
	m_vacant = 0;
	for (auto &row : m_in_frame) std::fill(std::begin(row), std::end(row), ~0u);
	for (auto &row : m_in) std::fill(std::begin(row), std::end(row), u16(0));
	std::fill(std::begin(m_latest), std::end(m_latest), first);
	std::fill(std::begin(m_used), std::end(m_used), u64(0));
	std::fill(std::begin(m_hash), std::end(m_hash), 0u);
	m_stats = stats_t();
}

bool rollback_sync::has_input(int slot, u32 f) const
{
	return slot >= 0 && slot < 4 && m_in_frame[slot][f % RING] == f;
}

void rollback_sync::set_input(int slot, u32 f, u16 v)
{
	if (slot < 0 || slot >= m_n) return;
	if (f < m_confirmed || f - m_confirmed >= u32(RING) - 2) return;   // final already, or too far ahead to keep
	if (has_input(slot, f)) return;                                     // inputs never change once known
	m_in[slot][f % RING] = v;
	m_in_frame[slot][f % RING] = f;
	m_latest[slot] = std::max(m_latest[slot], f + 1);
	if (f < m_head)
	{
		if (u16(m_used[f % RING] >> (16 * slot)) != v) m_stats.mispredicted++;
		m_dirty = std::min(m_dirty, f);
	}
}

void rollback_sync::forget(int slot, u32 from)
{
	if (slot < 0 || slot >= m_n) return;
	from = std::max(from, m_confirmed);
	for (u32 f = from; f < m_confirmed + u32(RING); f++) if (has_input(slot, f)) m_in_frame[slot][f % RING] = ~0u;
	m_latest[slot] = std::min(m_latest[slot], from);
}

bool rollback_sync::at_confirmed(rollback_game &g, const std::function<bool()> &done)
{
	if (m_confirmed == m_head) return done();
	rollback_state now;
	if (!g.save(now)) return false;
	if (!g.load(state_before(m_confirmed))) { m_failed = true; return false; }
	const bool ok = done();
	if (!g.load(now)) m_failed = true;
	return ok && !m_failed;
}

u64 rollback_sync::predict(u32 f) const
{
	u64 m = 0;
	for (int s = 0; s < m_n; s++)
	{
		u16 v = 0;
		if (has_input(s, f)) v = m_in[s][f % RING];
		else
		{
			// GGPO's guess: the player still holds what they held last
			u32 back = m_latest[s] > m_first && m_latest[s] - 1 < f ? m_latest[s] - 1 : f;
			for (int k = 0; k < RING - 2; k++)
			{
				if (has_input(s, back)) { v = m_in[s][back % RING]; break; }
				if (back <= m_first) break;
				back--;
			}
		}
		m |= u64(v) << (16 * s);
	}
	return m;
}

void rollback_sync::run(rollback_game &g, u32 f, bool resim)
{
	if (!g.save(state_before(f))) { m_failed = true; return; }
	u64 in = predict(f);
	m_used[f % RING] = in;
	g.advance(in, resim);
	m_hash[f % RING] = g.hash();
}

int rollback_sync::correct(rollback_game &g)
{
	int ran = 0;
	if (m_failed) return 0;
	if (m_dirty < m_head)
	{
		u32 from = m_dirty;
		while (from < m_head && predict(from) == m_used[from % RING]) from++;
		if (from < m_head)
		{
			u32 depth = m_head - from;
			if (!g.load(state_before(from))) { m_failed = true; return 0; }
			for (u32 f = from; f < m_head && !m_failed; f++) run(g, f, true);
			if (m_failed) return 0;
			ran = int(depth);
			m_stats.rollbacks++;
			m_stats.resim_frames += depth;
			m_stats.max_depth = std::max(m_stats.max_depth, depth);
			m_stats.depth_hist[std::min<u32>(depth, MAX_PREDICT + 1)]++;
		}
	}
	m_dirty = ~0u;
	while (m_confirmed < m_head)
	{
		bool all = true;
		for (int s = 0; s < m_n && all; s++) all = has_input(s, m_confirmed);
		if (!all) break;
		m_confirmed++;
	}
	return ran;
}

bool rollback_sync::advance(rollback_game &g)
{
	correct(g);
	if (m_failed) return false;
	if (!can_advance()) { m_stats.stalls++; return false; }
	for (int s = 0; s < m_n; s++) if (s != m_local && !has_input(s, m_head)) m_stats.predicted++;
	run(g, m_head, false);
	if (m_failed) return false;
	m_head++;
	m_stats.frames++;
	correct(g);   // only moves the confirmed frontier: nothing is dirty
	return true;
}

u32 rollback_sync::latest_remote() const
{
	u32 lo = ~0u;
	for (int s = 0; s < m_n; s++) if (s != m_local && !(m_vacant >> s & 1)) lo = std::min(lo, m_latest[s]);
	return lo == ~0u ? m_latest[std::max(m_local, 0)] : lo;
}

int rollback_sync::frame_advantage(int half_rtt_frames) const
{
	// both sides sample their own input `delay` frames ahead, so the newest inputs compare directly
	if (m_local < 0) return 0;
	long long local = m_latest[m_local], remote = (long long)latest_remote() + half_rtt_frames;
	return int(local - remote);
}
