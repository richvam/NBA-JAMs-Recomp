// netplay.h - online play for NBA JAM Recomp.
//
// Deterministic lockstep with input delay over UDP, star topology:
//   * up to eight people are in the host's lobby, each in a place: places 0..3 are the game's
//     seats (players 1..4), the others wait or watch. Anybody can be in any place, the host too;
//   * the lobby stays between games: the host starts one, ends it, and everybody is back in it;
//   * who joins while a game runs gets the game as it stands and watches; a free seat is taken
//     in the middle of the game, from a frame that the host names and every player confirms;
//   * every peer runs the same emulation from power-on with the same NVRAM and DIPs;
//   * each peer samples its local input for frame f+delay while running frame f;
//   * clients send their inputs to the host, the host merges them and broadcasts the
//     merged input of every frame; nobody runs frame f before it has the merged input.
// Packets carry redundant history so lost datagrams are recovered by the next one.
// State hashes are exchanged every 30 frames to detect desyncs.
//
// Rollback (roadmap N9.2) uses the same packets: the host chooses it for the table, and then
// every peer runs ahead of the merged inputs with guesses (rollback.h) and treats the merged
// inputs as the confirmation of what it ran. A frame counts as done for this class (frame(),
// frame_done(), the hashes) only once it is confirmed.
#pragma once
#include "machine.h"
#include <cstdint>
#include <map>
#include <string>
#include <vector>

u16 net_pack_input(const cabinet_inputs::player &p);
void net_unpack_input(u16 v, cabinet_inputs::player &p);
constexpr u16 CPU_SEAT = 1 << 9;               // cabinet_inputs::player::cpu, packed

// An IPv4 address (ip) or, when v6 is set, the IPv6 address in a6 (roadmap N2.2)
struct net_addr
{
	u32 ip = 0; u16 port = 0;
	bool v6 = false; u8 a6[16] = {};
	bool operator==(const net_addr &o) const;
	bool operator!=(const net_addr &o) const { return !(*this == o); }
};
std::string net_addr_str(const net_addr &a);       // "1.2.3.4:5" or "[2001:db8::1]:5"
std::vector<std::string> net_local_ipv4();
bool net_local_ipv6(net_addr &out);                  // this computer's public (global) IPv6 address, port 0

class udp_socket
{
public:
	~udp_socket() { close(); }
	// port 0 = any; bind_ip 0 = every interface, and then an IPv6 socket on the same port too
	// when the computer has IPv6 (packets to and from IPv6 addresses go through it)
	bool open(u16 port, std::string &err, u32 bind_ip = 0);
	bool has_ipv6() const { return m_fd6 >= 0; }
	void close();
	bool is_open() const { return m_fd >= 0; }
	void send(const net_addr &to, const void *data, size_t len);
	int recv(net_addr &from, void *data, size_t cap);   // -1 when nothing pending
	static bool resolve(const std::string &host, u16 port, net_addr &out, std::string &err);
	u16 local_port() const;
	double loss = 0.0;                             // test hook: drop this fraction of sends
	// test hook (netstudy, nettest LAG=): hold each send for lag_ms plus up to jitter_ms
	// (random), as a long or unsteady path would; held packets leave on a later send or recv
	int lag_ms = 0, jitter_ms = 0;
	// test hook (the NAT simulator in nattest): when set, every packet goes to `via` with the
	// real destination in front (6 bytes), and packets from `via` carry the real source.
	// Packets to 127.0.0.1 go straight there: in the simulator that is the home network.
	net_addr via;
private:
	long long m_fd = -1, m_fd6 = -1;
	u32 m_lossrng = 12345;
	struct held { u32 due; net_addr to; std::vector<u8> b; };
	std::vector<held> m_held;
	void release_held();
};

class netplay
{
public:
	enum class mode { off, host, client };
	enum class phase { lobby, transfer, running, ended };
	static constexpr int MAX_HIST = 32;

	netplay();
	~netplay();

	bool host(u16 port, std::string &err);
	bool join(const std::string &host, u16 port, std::string &err);   // host: an address, a name or a connection code (port ignored then)
	void stop(const char *reason = nullptr);      // sends BYE

	void poll();                                  // receive + periodic sends; call every loop iteration

	static constexpr u16 DEFAULT_PORT = 7845;
	static constexpr int SEATS = 4, PLACES = 12, PEOPLE = 8;   // more places than people: who leaves a seat always finds one

	mode role() const { return m_mode; }
	phase stage() const { return m_phase; }
	bool active() const { return m_mode != mode::off; }
	int local_slot() const { return m_slot; }
	int players() const { return m_nplayers; }     // people in the lobby, in seats or not
	bool seated() const { return m_slot >= 0 && m_slot < SEATS; }        // plays; otherwise waits or watches
	bool watching() const { return m_phase == phase::running && !seated(); }

	// --- the lobby ---
	// who is in each place, as the host tells it (0..3: the game's seats)
	struct person
	{
		bool on = false, in_game = false, host = false;
		std::string name;
		u8 platform = 0, vote = 0;       // vote: the game chosen + 1, 0 none yet
		u32 games = 0;                   // the games it has ROMs for, bit = game_list() index
	};
	const person &place(int i) const { return m_people[i < 0 || i >= PLACES ? PLACES - 1 : i]; }
	int host_slot() const { return m_host_slot; }
	bool game_on() const { return m_game_on; }                 // a game is running at the table
	void set_games(u32 mask) { m_games = mask; }               // the games this computer has
	void set_lobby_game(int g) { m_lobby_game = g; }           // host: the next game
	int lobby_game() const { return m_lobby_game; }
	// a place in the lobby, or a free seat of the running game (ANY_SEAT: the first one). First
	// come, first served; the host's own request takes effect at once
	static constexpr int ANY_SEAT = 254;
	void want_place(int place);
	bool wanting() const { return m_wish != 255; }
	bool move(int from, int to);                               // host, lobby: these two change places
	bool kick(int place);                                      // host: out, and it cannot come back to this lobby
	// host: everybody chooses one of these games; the most chosen one is the next (a tie: by lot)
	void start_vote(u32 mask, u32 seconds = 30);
	void end_vote();                                           // host: count now
	void vote(int game);
	bool vote_on() const { return m_vote_id != 0; }
	u32 vote_games() const { return m_vote_mask; }
	int vote_seconds() const { return m_vote_left; }
	void end_round();                                          // host: the game is over, everybody back to the lobby

	// --- chat (roadmap N6.1) ---
	// In the lobby and during a game, for everybody in the lobby. Messages go to the host, which
	// puts them in one order and passes them on with the name it knows the sender by. They have
	// packets of their own ('T'), sent again until confirmed, so they arrive once, in order and
	// whole, and nothing about them can hold up or change the game. The host takes CHAT_BURST
	// messages at once from one person, then one a second; the rest wait at the sender.
	static constexpr int CHAT_BURST = 5, CHAT_QUEUE = 5;
	struct chat_msg { int place = 0; bool me = false; std::string name, text; };
	bool say(const std::string &text);             // false: not sent (nothing in it, or too many still on the way)
	std::vector<chat_msg> take_chat() { auto v = std::move(m_chat_in); m_chat_in.clear(); return v; }   // new ones, one's own too

	// --- joining a game that runs ---
	// host: somebody waits for the game as it stands: give_state() with a save state from before
	// frame `f`, which every player has confirmed; refuse_state() when there is none
	bool wants_state() const;
	void give_state(u32 f, const std::vector<u8> &state);
	void refuse_state(const std::string &why);
	bool reload() const { return m_mode == mode::client && m_phase == phase::transfer && !m_client_ready_sent; }   // player: another start while one was loaded
	u32 start_frame() const { return m_base; }                 // player: the first frame to run
	std::vector<u8> start_state() const;                       // empty: from power on
	// A seat was taken: from this frame on it has a player's inputs. A rollback forgets what it
	// took for granted about the seat from there on.
	struct seat_change { int slot; u32 from; };
	std::vector<seat_change> take_seat_changes() { auto v = std::move(m_seat_changes); m_seat_changes.clear(); return v; }
	// this frame's input may not be given yet: not everybody knows of a seat taken from here on
	bool held(u32 f) const { return m_hold && f >= m_hold; }
	// --- a player leaves during the game ---
	// The others play on, the seat with nothing pressed. Everybody must stop using the leaver's
	// inputs at the same frame, and with the mesh each may have heard a different last one: the
	// host asks every player what it has ('G'), takes all of it ('g') and names the first frame
	// without inputs. When the host leaves, the player in the lowest seat left becomes the host
	// and does the same for the old host's seat.
	// A seat nobody ever had counts as left before frame 0.
	bool gone(int slot) const { return slot >= 0 && slot < SEATS && m_gone[slot].on; }
	int here() const;                              // players: seats taken, and not left
	bool joined() const { return m_joined; }       // came in as a player, even if it is the host by now
	std::vector<std::string> take_notices() { auto v = std::move(m_notices); m_notices.clear(); return v; }   // to show
	std::vector<std::string> peer_list() const;   // host: one line per connected client
	// R8.1: what each seat plays on (0 unknown, then Windows, Linux, macOS, Android), as the
	// players said when joining; the host sends the list to everyone in the lobby
	enum platform_id : u8 { plat_unknown = 0, plat_windows, plat_linux, plat_macos, plat_android };
	static platform_id this_platform();
	static const char *platform_name(int p);
	int platform_of(int slot) const { return slot >= 0 && slot < PLACES ? m_people[slot].platform : 0; }
	// tests: what this side says it plays on (a test plays every platform from one computer)
	platform_id claimed_platform = this_platform();
	// Nicknames: what each player chose to be called (Online menu). Sent with the hello; the
	// host shares every seat's name with the lobby. Empty: "Player n".
	static constexpr size_t NICK_MAX = 16;
	static std::string clean_name(const std::string &s);   // printable ASCII, trimmed, at most NICK_MAX
	void set_nickname(const std::string &n) { m_nick = clean_name(n); }
	const std::string &nickname() const { return m_nick; }
	std::string name_of(int slot) const;             // the seat's nickname, or "Player n"
	// where netplay writes the events worth having in a bug report (the program's log file);
	// null: nowhere (the tests)
	void (*on_log)(const char *line) = nullptr;
	std::string error() const { return m_error; }
	int ping_ms() const { return m_ping; }
	// the round trip to the farthest player (a player: to the host; the host: its slowest player)
	int rtt_ms() const { int r = m_ping; for (auto &p : m_peers) r = std::max(r, m_mode == mode::host ? p.ping : 0); return r; }
	bool desynced() const { return m_desync; }

	// --- host: start the session (game must be loaded locally) ---
	// mods: the Lua mods the clients must run (mod_manager::net_description; roadmap 1.7)
	enum class netcode : u8 { lockstep = 0, rollback = 1 };
	void host_start(const std::string &game_id, u32 fingerprint, const dip_settings &dips, const std::vector<u8> &nvram, int delay, const std::string &mods = "", netcode code = netcode::lockstep);
	netcode code() const { return m_code; }               // the table's, as the host chose it
	static const char *netcode_name(netcode c) { return c == netcode::rollback ? "rollback" : "lockstep"; }
	void set_lobby_mods(const std::string &names) { m_lobby_mods = names; }   // host: shown in the players' lobby
	const std::string &lobby_mods() const { return m_lobby_mods; }
	bool all_ready() const;                       // host: every client confirmed

	// --- client: the start description, once fully received ---
	bool start_received() const { return m_phase == phase::transfer && m_got_start && m_chunks_ok == m_nchunks; }
	std::string start_game_id() const { return m_game_id; }
	u32 start_fingerprint() const { return m_fp; }
	const dip_settings &start_dips() const { return m_dips; }
	std::vector<u8> start_nvram() const { return std::vector<u8>(m_nv.begin(), m_nv.begin() + long(std::min<size_t>(m_nvlen, m_nv.size()))); }
	std::string start_mods() const { return std::string(m_nv.begin() + long(std::min(m_nvlen, m_nv.size())), m_nv.begin() + long(std::min(m_nvlen + m_modslen, m_nv.size()))); }
	void client_ready(bool ok, const std::string &why);   // after loading the game; false: this game goes on without us

	// --- running ---
	int delay() const { return m_delay; }
	u32 frame() const { return m_frame; }
	bool can_run() const;                          // merged input for m_frame available
	cabinet_inputs frame_inputs(const cabinet_inputs::player &local_now); // records local input for frame+delay, returns merged input of frame
	void frame_done(u32 hash);                     // after running the frame
	u32 stall_ms() const;
	int buffered() const;                          // merged frames ready beyond the current one

	// --- running, rollback (N9.2) ---
	// The rollback loop records its own input for a frame of its choosing (head + delay),
	// reads every input it knows (its own, the others' sent straight to it or merged by the
	// host), and calls frame_done(hash) for frame() once that frame is confirmed: when
	// can_run() and the rollback has run it with these inputs.
	void set_local_input(u32 f, const cabinet_inputs::player &p);
	bool slot_input(int slot, u32 f, u16 &v) const;
	u64 merged_input(u32 f) const;                 // the merged input of frame f (0 if not in)
	void flush();                                  // send the inputs now instead of at the next poll

	udp_socket &socket() { return m_sock; }

	// --- reaching players behind routers (roadmap N2.2, first part) ---
	// STUN through the game socket: the address and port the internet sees for it. Asked
	// again every 20 s while waiting, which also keeps the router's mapping open.
	void stun_begin(const net_addr &server);
	enum class stun_state { off, asking, found, failed };
	stun_state stun_status() const { return m_stun; }
	net_addr public_addr() const { return m_public; }
	// host: send to a player's address (from their code) for 60 s so the host's router lets
	// their packets in; the player's own packets to the host do the same on their side
	void invite(const net_addr &player);
	int invites() const { return int(m_invites.size()); }
	// Both behind one router: most routers do not send packets for their own public address
	// back inside. When the player's public address equals the host's, the player asks on the
	// home network (broadcast) for the host with that public address and switches to the
	// address that answers. The host answers for its STUN address and for also_public().
	void also_public(u32 ip) { m_also_public = ip; }
	bool found_on_lan() const { return m_lan_found; }
	std::vector<net_addr> lan_probe_to;           // test hook: where to ask instead of the broadcast

	// --- peer relay (roadmap N2.3) ---
	// A player who cannot reach the host directly goes through a member who can reach both.
	// The host names one in a longer code (its own code, then the member's); a player who
	// joined with it and has no answer after relay_after_ms sends through that member, who
	// forwards both ways (at most RELAY_BYTES_PER_S each way per player). When the host lets
	// a player in by code, every member sends to that player too, so their routers let it in.
	static constexpr u32 RELAY_BYTES_PER_S = 64 * 1024;
	net_addr relay_candidate() const;             // host: the member to name, or none (ip and port 0)
	bool relayed() const { return m_relay_on; }  // player: talking to the host through a member
	u32 relayed_bytes() const { return m_relayed; }   // member: bytes forwarded for others
	// R7.7: how often a player (or the host) was found again at a new address, as when a
	// phone moves from Wi-Fi to mobile data during a game
	int moves() const { return m_moves; }
	u32 relay_after_ms = 3000;

	// --- mesh for four players (roadmap N2.5) ---
	// During the game every player also sends its inputs straight to the others (the host
	// tells each where the others are, every 500 ms; relayed players are left out). A player
	// with every input for a frame merges it itself; the host's merge still comes as before,
	// so a pair that cannot reach each other falls back to the host as hub.
	bool mesh = true;
	u32 mesh_frames() const { return m_mesh_frames; }   // player: frames merged here before the host's merge came

	// --- connection report (roadmap N2.4) ---
	// open: the port is forwarded (UPnP, PCP, NAT-PMP), or no router changes the address
	// (port_forwarded: the caller knows), or IPv6; moderate: a router that keeps one port for
	// every destination; strict: one that gives each destination its own port (another player
	// sees another port than STUN did), or relayed. Each side learns how the other sees it from
	// an 'o' packet every second; the host's also carries every player's ping and jitter.
	enum class conn_type { unknown, open, moderate, strict };
	conn_type connection(bool port_forwarded) const;
	static const char *conn_name(conn_type t);
	struct link_info
	{
		int slot = 0, ping = 0, jitter = 0;   // ms
		bool relayed = false, v6 = false;
		int through = -1;                     // host: the member relaying it
		bool via_host = false;                // player: another player, through the host
	};
	std::vector<link_info> links() const;     // host: one per player; player: the host, then the others
	net_addr seen_as() const { return m_seen_as; }

private:
	struct peer
	{
		net_addr addr;
		int slot = 0;
		enum class at { lobby, loading, playing } stage = at::lobby;
		bool ready = false;
		u32 last_seen = 0;
		u32 echo = 0;            // last timestamp received from it
		u32 echo_at = 0;         // local time when it arrived
		u32 acked_merged = 0;    // client: merged frames received below this (exclusive)
		std::vector<u8> chunks;  // loading: the chunks it has, a bit each
		std::vector<u32> sent;   //          when each was last sent
		u16 load = 0;            // the last load it was given
		u32 base = 0;            // the frame its game starts at
		std::vector<u8> data;    // what it loads (session data, then the state)
		u32 statelen = 0;
		bool start_acked = false;
		u8 no_round = 0;         // the game it could not load
		u8 seat_ack = 0;         // the newest seat change it knows of
		u8 wish = 255, wish_seq = 0, vote_id = 0, vote = 0;
		u32 games = 0;
		int ping = 0, jitter = 0, last_rtt = 0;
		u8 platform = 0;         // R8.1: as it said in its hello
		std::string name;        // its nickname, from its hello
		u32 chat_got = 0;        // chat: its newest message taken
		u32 chat_has = 0;        //       the newest of the lobby's messages it has confirmed
		u32 chat_t = 0;          //       when it was last sent any
		double chat_may = CHAT_BURST;   // how many more it may say now
		u32 chat_may_t = 0;
	};
	person m_people[PLACES];
	std::string m_nick;
	u32 m_games = 0, m_vote_mask = 0, m_vote_until = 0;
	int m_lobby_game = -1, m_vote_left = 0;
	u8 m_vote_id = 0, m_vote_n = 0, m_my_vote = 0;
	bool m_game_on = false;
	u8 m_wish = 255, m_wish_seq = 0;         // the place we ask for
	std::vector<net_addr> m_banned;
	u8 m_round = 0;                          // the game, counted: packets of the one before are told apart
	u16 m_load = 0, m_skip_load = 0;         // host: the last load given out; player: the one it is in, and the last one it is done with
	bool m_refused = false;
	u32 m_base = 0;
	size_t m_modslen = 0;
	u32 m_punch_t = 0;
	std::vector<seat_change> m_seat_changes;
	u8 m_seat_seq = 0;
	u32 m_hold = 0;                          // host: no input from this frame on until everybody knows of the seat (0: none)
	void reset_round();
	void sit_out(peer &p, const std::string &why);
	void put_local(u32 f, u16 v);
	void update_people();
	u32 m_people_t = 0;
	void back_to_lobby();                    // player
	int free_place(int from) const;
	bool taken(int place) const;
	void grant(int seat, int place);         // host, in the game
	void leave_seat(int slot, const std::string &how);
	void tick_wishes();
	void put_seats(std::vector<u8> &b) const;
	void begin_inputs(u32 base);
	void send_refusal(u32 now);
	void reset_state();
	void log(const std::string &line) const;
	void handle(const net_addr &from, const u8 *p, int n);
	void send_raw(const net_addr &to, const std::vector<u8> &b);
	void tick_host(u32 now);
	void tick_client(u32 now);
	void try_merge();
	u16 input_of(int slot, u32 f) const;
	// end: the first frame without inputs, once final. Host: waiting: the seats still to answer; settled: this
	// host has every input anybody has of the seat (a new host asks again, even for a seat with a final end)
	struct gone_t { bool on = false, final = false; u32 end = 0; u8 waiting = 0; net_addr was; bool settled = false; };
	gone_t m_gone[4];
	// who has the seat now has it from this frame on (0: from the start); between the end of the
	// one before and this frame nothing is pressed. gen: how often it was taken during the game
	struct taken_t { u32 from = 0, old_end = 0; u8 gen = 0; } m_taken[4];
	std::vector<std::string> m_notices;
	std::vector<chat_msg> m_chat_in;
	struct chat_line { u32 n = 0; int place = 0; std::string name, text; u32 t = 0; };
	std::vector<chat_line> m_chat_log;              // host: what everybody is to get, the newest CHAT_KEEP
	std::vector<chat_line> m_chat_out;              // player: said and not confirmed yet
	static constexpr size_t CHAT_KEEP = 64;
	u32 m_chat_n = 0, m_chat_id = 0;                // the newest message of the lobby (host: given out, player: received); our own count
	double m_chat_may = CHAT_BURST;                 // host: for its own messages
	u32 m_chat_may_t = 0;
	static bool chat_allow(double &may, u32 &t, u32 now);
	void chat_add(int place, const std::string &text, u32 now);   // host
	void chat_send(peer &p, u32 now);
	void chat_packet(peer &p, const u8 *body, int len, u32 now);
	void tick_chat(u32 now);
	bool m_joined = false;
	int m_host_slot = 0;
	bool m_host_left = false, m_host_bye = false;   // player: the host is gone; it said so
	bool m_unsure = false;                          // took over from a silent host and nobody has answered yet
	u32 m_host_left_t = 0;
	u8 m_passed = 0;                                // player: seats that did not take over in time; they may still be there
	u8 m_said_bye = 0;                              // player: seats that said goodbye to us, not only to the host
	u8 live_mask() const;
	void lose(int slot, const std::string &how);    // host
	void settle();                                  // host: fix the end of the seats everybody answered for
	void host_gone(bool bye, u32 now);              // player
	void become_host(u32 now);
	void put_gone_answer(std::vector<u8> &b, u32 base) const;
	bool has_input(int slot, u32 f) const;

	udp_socket m_sock;
	net_addr m_stun_server, m_public;
	stun_state m_stun = stun_state::off;
	u8 m_stun_tx[12] = {};
	u32 m_stun_t = 0, m_stun_tries = 0;
	struct invite_t { net_addr to; u32 until; };
	std::vector<invite_t> m_invites;
	void tick_stun(u32 now);
	bool m_try_usual = false;      // client: the usual port is tried too (the code names another)
	net_addr m_target;             // client: the address joined (from the code)
	std::vector<std::pair<int, net_addr>> m_roster;   // client: the other players reached directly
	u32 m_roster_t = 0, m_mesh_frames = 0;
	bool local_merge_ok(u32 f) const;
	void send_direct(const net_addr &to);
	bool mesh_packet(const net_addr &from, const u8 *p, int n);
	net_addr m_seen_as;            // our address as the other side sees it (host: the first player to say)
	std::vector<link_info> m_host_links;   // client: the host's links to every player
	u32 m_report_t = 0;
	int m_jitter = 0, m_last_rtt = 0;
	static void sample(int &ping, int &jitter, int &last, int rtt);
	net_addr m_relay;              // client: the member named in the code
	bool m_relay_on = false;
	u32 m_join_t = 0, m_relayed = 0;
	std::vector<std::pair<net_addr, net_addr>> m_routes;   // host: player -> the member relaying it
	struct flow { net_addr other; u32 t0, bytes; };
	std::vector<flow> m_flows;                     // member: bytes relayed this second, per player
	bool relay_packet(const net_addr &from, const u8 *p, int n);
	bool relay_budget(const net_addr &other, size_t bytes);
	net_addr m_target6;            // client: the host's IPv6 address from a code with both, tried first
	u32 m_target6_t = 0;
	u32 m_also_public = 0, m_lan_t = 0;
	bool m_lan_found = false;
	mode m_mode = mode::off;
	phase m_phase = phase::lobby;
	std::string m_error;
	int m_slot = 0, m_nplayers = 1;
	std::vector<peer> m_peers;               // host: clients; client: [0] = host
	u32 m_last_tick = 0, m_hello_t = 0, m_start_t = 0;
	int m_ping = 0;

	// session description
	bool m_got_start = false;
	std::string m_game_id;
	u32 m_fp = 0;
	// R7.7: the session key (the host makes it, a player gets it in the welcome). A side that
	// has heard nothing for MOVED_AFTER_MS sends 'R' (its seat and the key) from wherever it
	// is now; the other side takes the new address when the key matches.
	u32 m_key = 0, m_moved_t = 0;
	int m_moves = 0;
	void send_moved(const net_addr &to, int slot, u32 now);
	void send_too_late(const net_addr &to, u32 now);   // to a player the others went on without
	dip_settings m_dips;
	std::vector<u8> m_nv;          // the NVRAM, then the mods description (m_nvlen bytes of NVRAM)
	size_t m_nvlen = 0;
	std::string m_lobby_mods;
	int m_nchunks = 0, m_chunks_ok = 0;
	void send_load(peer &p, u32 now, const std::vector<u8> &hdr);
	void give_load(peer &p, u32 base, const std::vector<u8> *state);
	std::vector<bool> m_chunk_have;
	bool m_client_ready_sent = false, m_client_ok = false;
	std::string m_client_why;
	int m_delay = 4;
	netcode m_code = netcode::lockstep;

	// lockstep
	u32 m_frame = 0;                         // next frame to run
	std::map<u32, u16> m_in[4];              // per-slot inputs by frame (host: all slots; client: own)
	std::map<u32, u64> m_merged;             // merged inputs (4 x 16 bits)
	u32 m_merged_upto = 0;                   // frames [0, m_merged_upto) merged (host)
	u32 m_stall_since = 0;
	std::map<u32, u32> m_hash;               // own hashes
	bool m_desync = false;
};

u32 net_now_ms();
