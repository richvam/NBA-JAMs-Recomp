// double_tap.h - one button for turbo pressed twice quickly (W7.5). No SDL in here: dribbletest
// plays the games with it.
#pragma once

// The dribble move (A_DRIBBLE in controls.h): one press for turbo pressed twice quickly, which the games take, from
// a player who has the ball and turbo left, as elbows, and in Hangtime on the run as a spin.
// They want the second press 1 to 8 ticks after the first.
class double_tap
{
public:
	// once a frame: is the button held, and is turbo itself; gives what turbo is this frame
	bool step(bool held, bool turbo)
	{
		static constexpr bool seq[] = { false, false, true, true, false, false, true, true, true };
		if (held && !m_held && m_at < 0) m_at = m_last ? 0 : 2;      // a held turbo is let go first
		m_held = held;
		if (m_at >= 0)
		{
			turbo = seq[m_at];
			if (++m_at == int(sizeof(seq) / sizeof(seq[0]))) m_at = -1;
		}
		return m_last = turbo;
	}
private:
	int m_at = -1;
	bool m_held = false, m_last = false;
};
