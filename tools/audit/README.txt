The controller-only audit (roadmap U7.1)
=======================================

Each .pad file is a script for `NBAJamRecomp --pad-script <file>`: a virtual controller
presses buttons as written and the keyboard is ignored, so anything that would still need
a key shows up as a FAIL line or a stuck run. The commands are described in
src/app/pad_script.h.

  a_noroms.pad   first start with no ROMs: every setting changed, quit
  b_flows.pad    with ROMs: a Lua mod, a button bound, News, About, a game, the pause
                 menu (held Start + Back, then Guide), quit to the game list, quit
  c_host.pad     online, the host: host, start, pause menu while the game goes on, leave
  c_join.pad     online, the other side: the host's address on the on-screen keyboard,
                 join, play, play on when the host leaves, leave
  e_deck.pad     the menus at 1280 x 800 (Steam Deck), then inside a TV's safe area
  g_first_run.pad  first start with no ROMs to a game (R3.2): Open my ROM folder, then
                 nbajam.zip dropped on the window (`drop ${ROMS}/nbajam.zip`, ROMS=<folder>
                 in the environment), one game ready, started
  h_lifecycle.pad, then h_resume.pad on the same data folder: the app put away during a
                 game (R7.5), quit as the system would, started again: the log says
                 "lifecycle: game resumed, ..., as kept"
  f_states.pad   save states (N1.4): with save_states=1 in the data folder's ini, Save in
                 slot 1, play on, Load; the log says "as saved"
  i_replay.pad   replays (N5.4): a game recorded, watched to its end ("as recorded"),
                 stepped, sought, exported
  i_replay_take.pad  REPLAY=<a .njr file> in the environment: dropped on the window,
                 watched, taken over for 15 s, tried again, back in the replay at the
                 same moment, taken over with no limit, the new recording watched
  k_nickname.pad the first time online, with no nickname in the data folder's ini: asked for
                 when hosting, Back and an empty one do not host, asked for once
  l_lobby_host.pad, l_lobby_join.pad, l_lobby_noroms.pad   at the same time, with a nickname
                 and last_host=127.0.0.1 in each ini: two games from one lobby; the third
                 has only nbajam.zip, so it waits out the first game and plays the second
  m_chat_host.pad, m_chat_join.pad   at the same time, set up as the lobby scripts: chat (N6) in
                 the lobby, over the game while the controller plays, and from the pause menu

run_audit.sh runs one under Xvfb (Linux build); run c_host and c_join (and the three l_lobby scripts) at the same time,
each with its own data folder. The scripts that need ROMs use NBA JAM, T.E. and Maximum
Hangtime positions in the game list, so a data folder with all five games is assumed.
Screenshots land in the data folder's screenshots/ and contain game pictures: keep them
out of the repository.
