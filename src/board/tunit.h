// tunit.h - Midway T-unit (NBA Jam / TE / SE). Memory map and protection follow
// MAME midtunit.cpp / midtunit_m.cpp (BSD-3-Clause).
#pragma once
#include "machine.h"
#include "midway_video.h"
#include "williams_adpcm.h"
#include "cpu/tms34010/tms34010.h"

struct tunit_roms
{
	std::vector<u8> program;  // 0x100000 bytes, little-endian words (uj12 low / ug12 high interleaved)
	std::vector<u8> gfx;      // 0xc00000 bytes
	std::vector<u8> snd_u3;   // 0x20000
	std::vector<u8> snd_u12;  // 0x80000
	std::vector<u8> snd_u13;  // 0x80000
};

// exposes a few internals of MAME's core for diagnostics
class tms34010_cpu : public tms34010_device
{
public:
	using tms34010_device::tms34010_device;
	u32 state_pc() const { return m_pc; }
	u32 reg(int n) const { return u32(m_regs[n].reg); }
};

enum class tunit_protection { nbajam, nbajamte };

class tunit_machine : public arcade_machine, private mem_bus
{
public:
	tunit_machine(tunit_roms roms, tunit_protection prot);
	~tunit_machine() override;

	void reset() override;
	void run_frame() override;
	int width() const override { return m_vis_w; }
	int height() const override { return m_vis_h; }
	const u32 *frame() const override { return m_frame.data(); }
	double refresh_hz() const override;
	void set_inputs(const cabinet_inputs &in) override;
	void set_dips(const dip_settings &d) override;
	void take_audio(std::vector<float> &out) override;
	std::vector<u8> nvram() const override;
	void set_nvram(const std::vector<u8> &d) override;
	std::string status() const override;
	u32 pc() const override;
	u32 state_hash() const override { return fnv1a(m_ram.data(), m_ram.size() * 2); }
	std::vector<u8> *program_rom() override { return &m_roms.program; }
	const std::vector<u8> *gfx_rom() const override { return &m_roms.gfx; }
	bool gfx_add(size_t byte_off, const u8 *d, size_t n) override { return m_video.add_gfx(byte_off, d, n); }
	size_t gfx_capacity() const override { return m_video.gfx_capacity(); }
	u32 gfx_image_addr(size_t byte_off) const override { return m_video.gfx_image_addr(byte_off); }
	cpu_device *maincpu() override { return &m_maincpu; }
	u16 peek16(u32 a) override { return read16(a & ~15u, 0xffff); }
	void watch_pc(u32 pc, std::function<void()> cb) override { m_maincpu.m_watch_pc = cb ? pc : ~offs_t(0); m_maincpu.m_watch_cb = std::move(cb); }
	void show_frame(const std::vector<u32> &px) override { if (px.size() == m_frame.size()) std::copy(px.begin(), px.end(), m_frame.begin()); }
	void observe_dma(std::function<void(const u16 *regs)> cb) override { m_video.on_dma = std::move(cb); }
	void wide_blit(const u16 regs[18], u16 *target, int pitch) override { m_video.blit_to(regs, target, pitch); }
	const u32 *pens() const override { return m_pens; }
	void poke16(u32 a, u16 v) override { write16(a & ~15u, v, 0xffff); }
	void set_sound_only(bool on) override { m_maincpu.set_input_line(INPUT_LINE_HALT, on ? ASSERT_LINE : CLEAR_LINE); }
	void sound_command(u8 b) override { m_sound.reset_write(0); m_sound.write(b); }
	bool save_state_to(std::vector<u8> &out) override;
	bool load_state(const std::vector<u8> &d) override;
	u32 fingerprint() const override
	{
		u32 h = fnv1a(m_roms.program.data(), m_roms.program.size());
		h = fnv1a(m_roms.snd_u3.data(), m_roms.snd_u3.size(), h);
		h = fnv1a(m_roms.snd_u12.data(), m_roms.snd_u12.size(), h);
		return fnv1a(m_roms.snd_u13.data(), m_roms.snd_u13.size(), h);
	}

private:
	// mem_bus for the TMS34010 (bit addresses)
	u64 read(offs_t addr, u64 mem_mask) override;
	void write(offs_t addr, u64 data, u64 mem_mask) override;
	u16 read16(offs_t a, u16 mask);
	void write16(offs_t a, u16 data, u16 mask);

	u16 nbajam_prot_r();
	void nbajam_prot_w(offs_t offset, u16 data);
	void capture_frame();
	void io(state_io &s);

	running_machine m_machine;
	tms34010_cpu m_maincpu;
	midtunit_video_device m_video;
	williams_adpcm_sound m_sound;
	audio_mixer m_mixer;
	tunit_roms m_roms;
	tunit_protection m_prot;

	std::vector<u16> m_ram;        // 0x40000 words
	std::vector<u16> m_nvram;      // 0x2000 words
	std::vector<u16> m_palram;     // 0x8000 words
	u32 m_pens[0x8000];
	u16 m_in0 = 0xffff, m_in1 = 0xffff, m_in2 = 0xffff, m_dsw = 0x7ffd;
	int m_fake_sound_state = 0;
	u16 m_prot_queue[5] = {};
	int m_prot_index = 0;
	const u32 *m_prot_table = nullptr;

	std::vector<u32> m_frame;
	std::vector<u8> m_rom_orig;    // the program ROM as loaded
	int m_vis_w = 400, m_vis_h = 254;
	u64 m_frames = 0;
};
