// rollback_machine.h - the running game as rollback_sync sees it (roadmap N9.2): the machine
// and its Lua mods, saved, loaded and run together. Used by the app and by nettest.
//
// A script runs once per run of a frame, as offline: its buttons (nba.press) are added on every
// computer to the inputs the network brought, since every computer runs the same scripts on the
// same state. What leaves the game (saved files, messages) waits in the mod_manager until the
// frame is final, and only final frames are recorded for the replay.
#pragma once
#include "machine.h"
#include "mods.h"
#include "netplay.h"
#include "replay.h"
#include "rollback.h"

class rollback_machine : public rollback_game
{
public:
	// before frame 0, with the game and the scripts started
	// (first: or before this frame, with the state from before it loaded)
	void start(arcade_machine &m, mod_manager &mods, u32 first = 0)
	{
		m_mach = &m;
		m_mods = &mods;
		m_final = first;
		m_final_hash = m.state_hash();
	}
	bool save(rollback_state &out) override
	{
		if (!m_mach->save_state_to(out.machine)) { m_why = m_mach->state_error(); return false; }
		m_mods->rb_save(out.scripts);
		return true;
	}
	bool load(const rollback_state &in) override
	{
		if (!m_mach->load_state(in.machine)) { m_why = m_mach->state_error(); return false; }
		if (!m_mods->rb_load(in.scripts)) { m_why = "the Lua mods' state did not load"; return false; }
		return true;
	}
	void advance(u64 inputs, bool resim) override
	{
		cabinet_inputs in{};
		for (int s = 0; s < 4; s++) net_unpack_input(u16(inputs >> (16 * s)), in.p[s]);
		m_mods->apply_presses(in);
		m_ran[m_mods->frame_count() % rollback_sync::RING] = in;
		m_mods->take_inputs(in);
		m_mach->set_inputs(in);
		m_mach->run_frame();
		m_mods->frame();
		if (resim) { m_dropped.clear(); m_mach->take_audio(m_dropped); }   // it was played when the frame first ran
	}
	u32 hash() override { return m_mach->state_hash(); }

	// after every correct() or advance(): the frames that became final go into the recording
	// (null: none), and what the scripts did outside the game in them is done
	void confirm(const rollback_sync &rb, replay *rec)
	{
		for (; m_final < rb.confirmed(); m_final++)
		{
			if (rec) rec->record(m_ran[m_final % rollback_sync::RING], false, m_final_hash);
			m_final_hash = rb.hash_of(m_final);
		}
		m_mods->rb_confirm(m_final);
	}
	u32 final_hash() const { return m_final_hash; }          // the state after the last final frame
	const std::string &why() const { return m_why; }         // why a save or load failed

private:
	arcade_machine *m_mach = nullptr;
	mod_manager *m_mods = nullptr;
	std::vector<float> m_dropped;
	cabinet_inputs m_ran[rollback_sync::RING];
	u32 m_final = 0, m_final_hash = 0;
	std::string m_why;
};
