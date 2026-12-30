// wunit.h - Midway Wolf-unit (NBA Hangtime / Maximum Hangtime).
// Memory map, I/O and serial PIC follow MAME midwunit.cpp / midwunit_m.cpp /
// midwayic.cpp (BSD-3-Clause).
#pragma once
#include "machine.h"
#include "midway_video.h"
#include "dcs.h"
#include "tunit.h"   // tms34010_cpu

struct wunit_roms
{
	std::vector<u8> program;  // 0x100000 bytes, interleaved little-endian words
	std::vector<u8> gfx;      // up to 0x2000000 bytes (3 banks of 8MB)
	std::vector<u16> dcs;     // DCS data ROM, one ROM byte per word
};

class wunit_machine : public arcade_machine, private mem_bus
{
public:
	explicit wunit_machine(wunit_roms roms, int pic_upper = 528);
	~wunit_machine() override;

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
	u32 pc() const override { return m_maincpu.state_pc(); }
	u32 state_hash() const override { return fnv1a(m_ram.data(), m_ram.size() * 2); }
	std::vector<u8> *program_rom() override { return &m_roms.program; }
	const std::vector<u8> *gfx_rom() const override { return &m_roms.gfx; }
	bool gfx_add(size_t byte_off, const u8 *d, size_t n) override { return m_video.add_gfx(byte_off, d, n); }
	size_t gfx_capacity() const override { return m_video.gfx_capacity(); }
	u32 gfx_image_addr(size_t byte_off) const override { return m_video.gfx_image_addr(byte_off); }
	u16 peek16(u32 a) override { return read16(a & ~15u, 0xffff); }
	void watch_pc(u32 pc, std::function<void()> cb) override { m_maincpu.m_watch_pc = cb ? pc : ~offs_t(0); m_maincpu.m_watch_cb = std::move(cb); }
	void show_frame(const std::vector<u32> &px) override { if (px.size() == m_frame.size()) std::copy(px.begin(), px.end(), m_frame.begin()); }
	void observe_dma(std::function<void(const u16 *regs)> cb) override { m_video.on_dma = std::move(cb); }
	void wide_blit(const u16 regs[18], u16 *target, int pitch) override { m_video.blit_to(regs, target, pitch); }
	const u32 *pens() const override { return m_pens; }
	void poke16(u32 a, u16 v) override { write16(a & ~15u, v, 0xffff); }
	bool save_state_to(std::vector<u8> &out) override;
	bool load_state(const std::vector<u8> &d) override;
	u32 fingerprint() const override
	{
		u32 h = fnv1a(m_roms.program.data(), m_roms.program.size());
		return fnv1a(m_roms.dcs.data(), m_roms.dcs.size() * 2, h);
	}
	cpu_device *maincpu() override { return &m_maincpu; }
	cpu_device *soundcpu() override { return &m_dcs.cpu(); }
	void set_sound_only(bool on) override { m_maincpu.set_input_line(INPUT_LINE_HALT, on ? ASSERT_LINE : CLEAR_LINE); }
	void sound_command(u8 b) override { m_dcs.data_w(b); }

private:
	u64 read(offs_t addr, u64 mem_mask) override;
	void write(offs_t addr, u64 data, u64 mem_mask) override;
	u16 read16(offs_t a, u16 mask);
	void write16(offs_t a, u16 data, u16 mask);
	void capture_frame();
	void io(state_io &s);

	// serial PIC simulation (MAME midway_serial_pic_device)
	void pic_generate(int upper);
	u8 pic_read() { m_pic_status = 1; return m_pic_buff; }
	void pic_write(u8 data);
	void pic_reset_w(int state) { if (state) { m_pic_idx = 0; m_pic_status = 0; m_pic_buff = 0; } }

	running_machine m_machine;
	tms34010_cpu m_maincpu;
	midtunit_video_device m_video;
	dcs_audio m_dcs;
	audio_mixer m_mixer;
	wunit_roms m_roms;

	std::vector<u16> m_ram;      // 0x40000 words
	std::vector<u16> m_nvram;    // 0x6000 words
	std::vector<u16> m_palram;   // 0x8000 words
	u32 m_pens[0x8000];
	u16 m_iodata[8] = {};
	u16 m_ports[4] = { 0xffff, 0xffff, 0x7f7d, 0xffff };  // IN0, IN1, DSW, IN2
	int m_cmos_write_enable = 0;

	u8 m_pic_data[16] = {};
	u8 m_pic_buff = 0, m_pic_idx = 0, m_pic_status = 0;
	int m_pic_upper;

	std::vector<u32> m_frame;
	std::vector<u8> m_rom_orig;    // the program ROM as loaded
	int m_vis_w = 400, m_vis_h = 254;
	u64 m_frames = 0;
};
