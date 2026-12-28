// lua_arena.h - the memory of one Lua script, kept in blocks that can be copied (roadmap N9.2).
//
// Under rollback every script's state is saved each frame and put back when a guess was wrong.
// lua_state.ipp (save states) walks all a script's values, which is slow and cannot keep what
// was made during the game (functions). Here the script's interpreter gets all its
// memory from this arena, so its whole state is these blocks: a save copies them and a load
// copies them back to the same addresses. Only within one run of the program, of course.
// save/load must not be called while the script runs (nothing of it is then on the C stack).
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <new>
#include <vector>

class lua_arena
{
public:
	lua_arena() = default;
	lua_arena(const lua_arena &) = delete;
	lua_arena &operator=(const lua_arena &) = delete;

	// a lua_Alloc: ud is the arena
	static void *alloc(void *ud, void *ptr, size_t osize, size_t nsize)
	{
		lua_arena &a = *static_cast<lua_arena *>(ud);
		if (!ptr) return nsize ? a.take(nsize) : nullptr;
		if (!nsize) { a.give(ptr, osize); return nullptr; }
		if (class_of(osize) == class_of(nsize)) return ptr;
		void *n = a.take(nsize);
		if (!n) return nullptr;
		std::memcpy(n, ptr, std::min(osize, nsize));
		a.give(ptr, osize);
		return n;
	}

	size_t save_size() const
	{
		size_t n = sizeof(m_h);
		for (const block &b : m_blocks) n += sizeof(size_t) + b.used;
		return n;
	}
	uint8_t *save(uint8_t *to) const       // save_size() bytes; returns the end
	{
		header h = m_h;
		h.blocks = m_blocks.size();
		std::memcpy(to, &h, sizeof h); to += sizeof h;
		for (const block &b : m_blocks)
		{
			std::memcpy(to, &b.used, sizeof b.used); to += sizeof b.used;
			std::memcpy(to, b.mem.get(), b.used); to += b.used;
		}
		return to;
	}
	// false: not a state of this arena (nothing is then changed). Blocks added since are freed.
	bool load(const uint8_t *&from, const uint8_t *end)
	{
		header h;
		if (size_t(end - from) < sizeof h) return false;
		std::memcpy(&h, from, sizeof h);
		if (h.blocks > m_blocks.size()) return false;
		const uint8_t *p = from + sizeof h;
		for (size_t i = 0; i < h.blocks; i++)
		{
			size_t used;
			if (size_t(end - p) < sizeof used) return false;
			std::memcpy(&used, p, sizeof used); p += sizeof used;
			if (used > m_blocks[i].size || size_t(end - p) < used) return false;
			p += used;
		}
		p = from + sizeof h;
		for (size_t i = 0; i < h.blocks; i++)
		{
			std::memcpy(&m_blocks[i].used, p, sizeof(size_t)); p += sizeof(size_t);
			std::memcpy(m_blocks[i].mem.get(), p, m_blocks[i].used); p += m_blocks[i].used;
		}
		m_blocks.resize(h.blocks);
		m_h = h;
		from = p;
		return true;
	}

private:
	static constexpr size_t BLOCK = 256 * 1024;
	static constexpr int SMALL = 64;                 // classes of 16, 32 ... 1024 bytes, then powers of two
	static constexpr int CLASSES = SMALL + 32;
	struct block { std::unique_ptr<uint8_t[]> mem; size_t size = 0, used = 0; };
	struct header { size_t blocks = 0, cur = 0; void *free[CLASSES] = {}; } m_h;   // free: lists through the free pieces
	std::vector<block> m_blocks;

	static int class_of(size_t n)
	{
		if (n <= 1024) return n ? int((n - 1) / 16) : 0;
		int c = SMALL;
		for (size_t s = 2048; s < n; s *= 2) c++;
		return c;
	}
	static size_t class_size(int c) { return c < SMALL ? size_t(c + 1) * 16 : size_t(2048) << (c - SMALL); }

	void *take(size_t n)
	{
		if (n > (size_t(1) << 30)) return nullptr;
		const int c = class_of(n);
		if (void *p = m_h.free[c]) { std::memcpy(&m_h.free[c], p, sizeof(void *)); return p; }
		const size_t s = class_size(c);
		if (s > BLOCK / 4) return add(s, s);            // a block of its own
		if (m_blocks.empty() || m_blocks[m_h.cur].size != BLOCK || m_blocks[m_h.cur].used + s > BLOCK)
		{
			void *p = add(BLOCK, s);
			if (p) m_h.cur = m_blocks.size() - 1;
			return p;
		}
		block &b = m_blocks[m_h.cur];
		void *p = b.mem.get() + b.used;
		b.used += s;
		return p;
	}
	void *add(size_t size, size_t used)
	{
		block b;
		b.mem.reset(new (std::nothrow) uint8_t[size]());
		if (!b.mem) return nullptr;
		b.size = size; b.used = used;
		m_blocks.push_back(std::move(b));
		return m_blocks.back().mem.get();
	}
	void give(void *p, size_t n)
	{
		const int c = class_of(n);
		std::memcpy(p, &m_h.free[c], sizeof(void *));
		m_h.free[c] = p;
	}
};
