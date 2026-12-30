// nattest - connecting through home routers (roadmap N2.1 and N2.2, first part), ROM-free.
//   * connection codes and STUN messages;
//   * UPnP port mapping against a test router (SSDP + HTTP + SOAP) run inside this program;
//   * hole punching through simulated routers (full cone, restricted, port restricted,
//     symmetric), every pair, host and player each behind their own; plus a host whose port
//     is forwarded (what UPnP gives), joined without the player's code.
// Linux only: the simulated routers use the addresses 127.0.1.x and 127.0.2.1 of the loopback.
#include "nat.h"
#include "netplay.h"
#include "chat.h"
#include <functional>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#include <fcntl.h>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

static int g_run = 0, g_fail = 0;
#define CHECK(c, what) do { g_run++; if (c) printf("ok   %s\n", what); else { g_fail++; printf("FAIL %s\n", what); } } while (0)

#ifdef __APPLE__
// macOS (CI VMs especially) oversleeps short waits by several ms, which adds up at every
// simulated router hop and spoils the timing checks; wait by yielding instead (R6.4)
static void sleep_ms(int ms)
{
	auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
	while (std::chrono::steady_clock::now() < end) std::this_thread::yield();
}
#else
static void sleep_ms(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
#endif
static u32 ip4(int a, int b, int c, int d) { return u32(a) << 24 | u32(b) << 16 | u32(c) << 8 | u32(d); }

static int udp_bind(u32 ip, u16 port)
{
	int s = socket(AF_INET, SOCK_DGRAM, 0);
	fcntl(s, F_SETFL, fcntl(s, F_GETFL) | O_NONBLOCK);
	sockaddr_in a{};
	a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(ip); a.sin_port = htons(port);
	if (bind(s, (sockaddr *)&a, sizeof a) != 0) { perror("bind"); exit(2); }
	return s;
}
static net_addr local_of(int s) { sockaddr_in a{}; socklen_t l = sizeof a; getsockname(s, (sockaddr *)&a, &l); return { ntohl(a.sin_addr.s_addr), ntohs(a.sin_port) }; }
static void send_to(int s, const net_addr &to, const void *d, size_t n)
{
	sockaddr_in a{}; a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(to.ip); a.sin_port = htons(to.port);
	sendto(s, d, n, 0, (sockaddr *)&a, sizeof a);
}
static int recv_from(int s, net_addr &from, u8 *d, size_t cap)
{
	sockaddr_in a{}; socklen_t l = sizeof a;
	int n = int(recvfrom(s, d, cap, 0, (sockaddr *)&a, &l));
	if (n >= 0) { from.ip = ntohl(a.sin_addr.s_addr); from.port = ntohs(a.sin_port); }
	return n;
}

// ---------------------------------------------------------------- a simulated home router
enum nat_kind { full_cone, restricted, port_restricted, symmetric };
static const char *kind_name[] = { "full cone", "restricted", "port restricted", "symmetric" };

struct nat_box
{
	nat_kind kind;
	u32 pub;
	int inside;                       // where the computers behind it send (with the destination in front)
	struct mapping { net_addr in, dest; int fd; std::set<u64> sent_to; bool open = false; };
	std::vector<mapping> maps;
	// N2.4: every packet leaving through this router waits delay_ms, plus 0..spread_ms at random
	int delay_ms = 0, spread_ms = 0;
	u32 rng = 99;
	struct held { u32 due; int fd; net_addr to; std::vector<u8> d; };
	std::vector<held> queue;
	bool down = false;                // R7.7: the network is gone (a phone left this Wi-Fi): nothing passes
	nat_box(nat_kind k, u32 public_ip) : kind(k), pub(public_ip) { inside = udp_bind(ip4(127, 0, 0, 1), 0); }
	~nat_box() { close(inside); for (auto &m : maps) close(m.fd); }
	net_addr inside_addr() const { return local_of(inside); }
	// a port forward, as UPnP makes: public port -> computer, anyone may send
	net_addr forward(const net_addr &computer, u16 port)
	{
		mapping m; m.in = computer; m.fd = udp_bind(pub, port); m.open = true;
		maps.push_back(m);
		return local_of(m.fd);
	}
	static u64 key(const net_addr &a) { return u64(a.ip) << 16 | a.port; }
	void pump()
	{
		u8 b[4096];
		net_addr from;
		int n;
		if (down)
		{
			while (recv_from(inside, from, b, sizeof b) >= 0) {}
			for (auto &m : maps) while (recv_from(m.fd, from, b, sizeof b) >= 0) {}
			return;
		}
		while ((n = recv_from(inside, from, b, sizeof b)) >= 6)
		{
			net_addr to{ u32(b[0]) << 24 | u32(b[1]) << 16 | u32(b[2]) << 8 | b[3], u16(b[4] << 8 | b[5]) };
			mapping *m = nullptr;
			for (auto &x : maps) if (x.in == from && x.open) { m = &x; break; }       // a forward is used for replies too
			if (!m) for (auto &x : maps) if (x.in == from && (kind != symmetric || x.dest == to)) { m = &x; break; }
			if (!m) { mapping x; x.in = from; x.dest = to; x.fd = udp_bind(pub, 0); maps.push_back(x); m = &maps.back(); }
			m->sent_to.insert(key(to));
			if (!delay_ms && !spread_ms) { send_to(m->fd, to, b + 6, size_t(n - 6)); continue; }
			rng = rng * 1103515245u + 12345u;
			u32 extra = spread_ms ? (rng >> 8) % u32(spread_ms + 1) : 0;
			queue.push_back({ net_now_ms() + u32(delay_ms) + extra, m->fd, to, std::vector<u8>(b + 6, b + n) });
		}
		for (size_t i = 0; i < queue.size();)
			if (int(net_now_ms() - queue[i].due) >= 0) { send_to(queue[i].fd, queue[i].to, queue[i].d.data(), queue[i].d.size()); queue.erase(queue.begin() + long(i)); }
			else i++;
		for (auto &m : maps)
			while ((n = recv_from(m.fd, from, b + 6, sizeof b - 6)) >= 0)
			{
				bool pass = m.open || kind == full_cone;
				if (!pass && kind == restricted) for (u64 k : m.sent_to) pass = pass || u32(k >> 16) == from.ip;
				if (!pass) pass = m.sent_to.count(key(from)) != 0;
				if (!pass) continue;
				b[0] = u8(from.ip >> 24); b[1] = u8(from.ip >> 16); b[2] = u8(from.ip >> 8); b[3] = u8(from.ip); b[4] = u8(from.port >> 8); b[5] = u8(from.port);
				send_to(inside, m.in, b, size_t(n + 6));
			}
	}
};

// the public STUN server
struct stun_server
{
	int fd;
	stun_server() { fd = udp_bind(ip4(127, 0, 2, 1), 0); }
	~stun_server() { close(fd); }
	net_addr addr() const { return local_of(fd); }
	void pump()
	{
		u8 b[2048]; net_addr from; int n;
		while ((n = recv_from(fd, from, b, sizeof b)) >= 0)
		{
			auto r = stun_response(b, n, from);
			if (!r.empty()) send_to(fd, from, r.data(), r.size());
		}
	}
};

// host behind router h, player behind router c: the host shows its code (STUN), the player
// joins with it and shows theirs, the host lets them in by it
static bool punch(nat_kind hk, nat_kind ck, bool forwarded = false)
{
	stun_server st;
	nat_box hn(hk, ip4(127, 0, 1, 1)), cn(ck, ip4(127, 0, 1, 2));
	netplay host, cl;
	std::string err;
	if (!host.host(0, err)) { printf("host: %s\n", err.c_str()); return false; }
	host.socket().via = hn.inside_addr();
	net_addr host_code;
	auto pump = [&] { st.pump(); hn.pump(); cn.pump(); host.poll(); if (cl.active()) cl.poll(); };
	auto until = [&](auto done, int ms) { auto t0 = net_now_ms(); while (!done() && net_now_ms() - t0 < u32(ms)) { pump(); sleep_ms(2); } return done(); };
	if (forwarded)
	{
		// a port forward on the host's router; the host reads its own port to ask for it
		host.stun_begin(st.addr());
		until([&] { return host.stun_status() == netplay::stun_state::found; }, 3000);
		net_addr inside = hn.maps.empty() ? net_addr{} : hn.maps[0].in;
		host_code = hn.forward(inside, 0);
	}
	else
	{
		host.stun_begin(st.addr());
		if (!until([&] { return host.stun_status() == netplay::stun_state::found; }, 4000)) { printf("  host STUN failed\n"); return false; }
		host_code = host.public_addr();
	}
	if (!cl.join(net_code(host_code), 0, err)) { printf("join: %s\n", err.c_str()); return false; }
	cl.socket().via = cn.inside_addr();
	if (!forwarded)
	{
		cl.stun_begin(st.addr());
		if (!until([&] { return cl.stun_status() == netplay::stun_state::found; }, 4000)) { printf("  player STUN failed\n"); return false; }
		net_addr cc;
		if (!net_code_parse(net_code(cl.public_addr()), cc)) return false;
		host.invite(cc);
	}
	bool ok = until([&] { return cl.active() && cl.local_slot() == 1 && host.players() == 2; }, 6000);
	if (ok) { until([&] { return false; }, 1500); ok = cl.active() && host.players() == 2; }   // and it stays up
	host.stop(); cl.stop();
	return ok;
}

// host and player behind the SAME router, which does not send packets for its own public
// address back inside: the player joins with the host's code and finds it on the home network
// (127.0.0.1 is the home network in the simulator). lan = false: the search is pointed nowhere.
static bool same_router(bool lan, bool other_host = false)
{
	stun_server st;
	nat_box nb(port_restricted, ip4(127, 0, 1, 1));
	netplay host, cl;
	std::string err;
	if (!host.host(0, err)) return false;
	host.socket().via = nb.inside_addr();
	auto pump = [&] { st.pump(); nb.pump(); host.poll(); if (cl.active()) cl.poll(); };
	auto until = [&](auto done, int ms) { auto t0 = net_now_ms(); while (!done() && net_now_ms() - t0 < u32(ms)) { pump(); sleep_ms(2); } return done(); };
	host.stun_begin(st.addr());
	if (!until([&] { return host.stun_status() == netplay::stun_state::found; }, 4000)) return false;
	net_addr code = host.public_addr();
	if (other_host) code.ip = ip4(127, 0, 1, 9);   // a code of another home with the same router here
	if (!cl.join(net_code(code), 0, err)) return false;
	cl.socket().via = nb.inside_addr();
	cl.lan_probe_to = { net_addr{ ip4(127, 0, 0, 1), lan ? host.socket().local_port() : u16(1) } };
	cl.stun_begin(st.addr());
	bool ok = until([&] { return cl.active() && cl.local_slot() == 1 && host.players() == 2; }, 3000);
	if (ok) { until([&] { return false; }, 1000); ok = cl.active() && host.players() == 2 && cl.found_on_lan(); }
	host.stop(); cl.stop();
	return ok;
}

// Peer relay (N2.3): host and player both behind symmetric routers, which cannot connect
// directly; a member behind a full cone router relays. The three play 300 frames of lockstep
// (no game: the inputs and hashes only) and the relay's forwarding is capped.
struct relay_result { bool joined = false, relayed = false, shown = false, played = false, capped = false, report = false; };
static relay_result relay_play()
{
	relay_result res;
	stun_server st;
	nat_box hn(symmetric, ip4(127, 0, 1, 1)), rn(full_cone, ip4(127, 0, 1, 2)), cn(symmetric, ip4(127, 0, 1, 3));
	netplay host, rl, cl;
	std::string err;
	if (!host.host(0, err)) return res;
	host.socket().via = hn.inside_addr();
	auto pump = [&] { st.pump(); hn.pump(); rn.pump(); cn.pump(); host.poll(); if (rl.active()) rl.poll(); if (cl.active()) cl.poll(); };
	auto until = [&](auto done, int ms) { auto t0 = net_now_ms(); while (!done() && net_now_ms() - t0 < u32(ms)) { pump(); sleep_ms(2); } return done(); };
	host.stun_begin(st.addr());
	if (!until([&] { return host.stun_status() == netplay::stun_state::found; }, 4000)) return res;
	// the member: joins by the host's code, the host lets it in by its code
	if (!rl.join(net_code(host.public_addr()), 0, err)) return res;
	rl.socket().via = rn.inside_addr();
	rl.stun_begin(st.addr());
	if (!until([&] { return rl.stun_status() == netplay::stun_state::found; }, 4000)) return res;
	host.invite(rl.public_addr());
	if (!until([&] { return rl.local_slot() == 1 && host.players() == 2; }, 6000)) { printf("  member did not join\n"); return res; }
	until([&] { return false; }, 300);
	net_addr relay = host.relay_candidate();
	if (!relay.port) { printf("  no relay candidate\n"); return res; }
	// the player: the longer code (host, then member)
	std::string code = net_code(host.public_addr()) + "-" + net_code(relay);
	if (!cl.join(code, 0, err)) return res;
	cl.relay_after_ms = 1500;
	cl.socket().via = cn.inside_addr();
	cl.stun_begin(st.addr());
	if (!until([&] { return cl.stun_status() == netplay::stun_state::found; }, 4000)) return res;
	host.invite(cl.public_addr());
	res.joined = until([&] { return cl.active() && cl.local_slot() == 2 && host.players() == 3; }, 8000);
	res.relayed = cl.relayed() && rl.relayed_bytes() > 0;
	until([&] { return false; }, 2500);
	for (auto &l : host.links()) res.report = res.report || (l.slot == 2 && l.relayed && l.through == 1);
	for (auto &l : cl.links()) res.report = res.report && (l.slot != 1 || l.via_host);
	res.report = res.report && cl.connection(false) == netplay::conn_type::strict && cl.links().size() == 2;
	for (auto &l : host.peer_list()) res.shown = res.shown || l.find("through J2") != std::string::npos;
	if (!res.joined) { host.stop(); rl.stop(); cl.stop(); return res; }
	// lockstep through the relay
	host.host_start("relaytest", 1, dip_settings(), std::vector<u8>(64, 7), 4);
	bool ready = until([&] { return rl.start_received() && cl.start_received(); }, 8000);
	rl.client_ready(true, ""); cl.client_ready(true, "");
	ready = ready && until([&] { return host.all_ready(); }, 8000);
	if (ready)
	{
		netplay *all[3] = { &host, &rl, &cl };
		auto t0 = net_now_ms();
		cabinet_inputs::player in{};
		while (net_now_ms() - t0 < 20000)
		{
			pump();
			bool done = true;
			for (netplay *n : all)
			{
				if (n->frame() < 300 && n->can_run()) { n->frame_inputs(in); n->frame_done(n->frame() * 2654435761u); }
				done = done && n->frame() >= 300;
			}
			if (done) break;
			sleep_ms(1);
		}
		res.played = host.frame() >= 300 && rl.frame() >= 300 && cl.frame() >= 300 && !host.desynced() && !rl.desynced() && !cl.desynced() && cl.relayed();
	}
	// a flood through the member is capped at RELAY_BYTES_PER_S
	{
		int raw = udp_bind(ip4(127, 0, 0, 1), 0);
		u32 before = rl.relayed_bytes();
		std::vector<u8> pkt{ u8('X'), 0x4a, 4 };
		net_addr h = host.public_addr();
		for (int sft = 24; sft >= 0; sft -= 8) pkt.push_back(u8(h.ip >> sft));
		pkt.push_back(u8(h.port >> 8)); pkt.push_back(u8(h.port));
		pkt.push_back('z'); pkt.push_back(0x4a);
		pkt.resize(pkt.size() + 1000, 0);
		for (int i = 0; i < 200; i++) { send_to(raw, relay, pkt.data(), pkt.size()); if (i % 20 == 0) pump(); }
		until([&] { return false; }, 300);
		u32 sent = rl.relayed_bytes() - before;
		res.capped = sent > 0 && sent <= netplay::RELAY_BYTES_PER_S + 4096;
		printf("  flood: 200 KB sent to the member, %u bytes forwarded\n", sent);
		close(raw);
	}
	host.stop(); rl.stop(); cl.stop();
	return res;
}

// R7.7: a game in which one side moves to another network (a phone from Wi-Fi to mobile data):
// mid-game its packets start leaving through another router with another public address.
// who = 1: the player moves (the host's router lets anyone in: full cone); who = 0: the host moves.
struct move_result { bool joined = false, played = false; int moves = 0; };
static move_result move_play(int who)
{
	move_result res;
	stun_server st;
	nat_box hn(who == 1 ? full_cone : restricted, ip4(127, 0, 1, 1)), cn(who == 1 ? restricted : full_cone, ip4(127, 0, 1, 2));
	nat_box moved(restricted, ip4(127, 0, 1, 4));
	netplay host, cl;
	std::string err;
	if (!host.host(0, err)) return res;
	host.socket().via = hn.inside_addr();
	auto pump = [&] { st.pump(); hn.pump(); cn.pump(); moved.pump(); host.poll(); if (cl.active()) cl.poll(); };
	auto until = [&](auto done, int ms) { auto t0 = net_now_ms(); while (!done() && net_now_ms() - t0 < u32(ms)) { pump(); sleep_ms(2); } return done(); };
	host.stun_begin(st.addr());
	if (!until([&] { return host.stun_status() == netplay::stun_state::found; }, 4000)) return res;
	if (!cl.join(net_code(host.public_addr()), 0, err)) return res;
	cl.socket().via = cn.inside_addr();
	cl.stun_begin(st.addr());
	if (!until([&] { return cl.stun_status() == netplay::stun_state::found; }, 4000)) return res;
	host.invite(cl.public_addr());
	res.joined = until([&] { return cl.active() && cl.local_slot() == 1 && host.players() == 2; }, 6000);
	if (!res.joined) return res;
	host.host_start("movetest", 1, dip_settings(), std::vector<u8>(64, 7), 4);
	bool ready = until([&] { return cl.start_received(); }, 8000);
	cl.client_ready(true, "");
	ready = ready && until([&] { return host.all_ready(); }, 8000);
	if (!ready) return res;
	netplay *all[2] = { &host, &cl };
	cabinet_inputs::player in{};
	bool switched = false;
	auto t0 = net_now_ms();
	while (net_now_ms() - t0 < 30000)
	{
		pump();
		bool done = true;
		for (netplay *n : all)
		{
			if (n->frame() < 600 && n->can_run()) { n->frame_inputs(in); n->frame_done(n->frame() * 2654435761u); }
			done = done && n->frame() >= 600;
		}
		if (!switched && host.frame() >= 200 && cl.frame() >= 200)
		{
			(who == 1 ? cl : host).socket().via = moved.inside_addr();   // the new network
			(who == 1 ? cn : hn).down = true;                            // and the old one is gone
			switched = true;
		}
		if (done || !host.active() || !cl.active()) break;
		sleep_ms(1);
	}
	res.moves = host.moves() + cl.moves();
	res.played = switched && host.active() && cl.active() && host.frame() >= 600 && cl.frame() >= 600 && !host.desynced() && !cl.desynced();
	printf("  %s moved at frame 200: %s, frames %u / %u, found again %d time(s)\n", who == 1 ? "the player" : "the host",
	       res.played ? "the game went on" : "the game stopped", host.frame(), cl.frame(), res.moves);
	host.stop(); cl.stop();
	return res;
}

// The connection report (N2.4): host behind hk, player behind ck, each router delaying what
// leaves it by its delay (and spread). Waits until the reports settled, then reads them.
struct report_result { netplay::conn_type host = netplay::conn_type::unknown, player = netplay::conn_type::unknown, host_fw = netplay::conn_type::unknown; int ping_h = 0, ping_c = 0, jit_c = 0; bool direct = false; };
static report_result report(nat_kind hk, nat_kind ck, int hdelay, int cdelay, int spread)
{
	report_result res;
	stun_server st;
	nat_box hn(hk, ip4(127, 0, 1, 1)), cn(ck, ip4(127, 0, 1, 2));
	hn.delay_ms = hdelay; cn.delay_ms = cdelay; cn.spread_ms = spread;
	netplay host, cl;
	std::string err;
	if (!host.host(0, err)) return res;
	host.socket().via = hn.inside_addr();
	auto pump = [&] { st.pump(); hn.pump(); cn.pump(); host.poll(); if (cl.active()) cl.poll(); };
	auto until = [&](auto done, int ms) { auto t0 = net_now_ms(); while (!done() && net_now_ms() - t0 < u32(ms)) { pump(); sleep_ms(1); } return done(); };
	host.stun_begin(st.addr());
	if (!until([&] { return host.stun_status() == netplay::stun_state::found; }, 4000)) return res;
	if (!cl.join(net_code(host.public_addr()), 0, err)) return res;
	cl.socket().via = cn.inside_addr();
	cl.stun_begin(st.addr());
	if (!until([&] { return cl.stun_status() == netplay::stun_state::found; }, 4000)) return res;
	host.invite(cl.public_addr());
	if (!until([&] { return cl.local_slot() == 1 && host.players() == 2; }, 6000)) { host.stop(); cl.stop(); return res; }
	until([&] { return false; }, 4000);     // reports every second, pings settle
	res.host = host.connection(false);
	res.host_fw = host.connection(true);
	res.player = cl.connection(false);
	auto hl = host.links(), cll = cl.links();
	if (!hl.empty()) res.ping_h = hl[0].ping;
	if (!cll.empty()) { res.ping_c = cll[0].ping; res.jit_c = cll[0].jitter; res.direct = !cll[0].relayed; }
	host.stop(); cl.stop();
	return res;
}

// Mesh (N2.5): four peers behind full cone routers that delay what leaves them: the host and
// player 3 by 40 ms, players 2 and 4 by 5 ms. Unpaced lockstep with an input delay of 4 frames
// runs as fast as the inputs arrive, so the time per 4 frames is the latency that limits it:
// with the mesh the worst direct pair (40 ms), through the host the sum (40 + 40 ms).
struct mesh_result { bool setup = false, ok = false; double ms_per4 = 0; u32 mesh_frames = 0; };
static mesh_result mesh_run(bool mesh)
{
	mesh_result res;
	stun_server st;
	const int delays[4] = { 40, 5, 40, 5 };
	std::vector<std::unique_ptr<nat_box>> box;
	for (int i = 0; i < 4; i++) { box.emplace_back(new nat_box(full_cone, ip4(127, 0, 1, u8(1 + i)))); box.back()->delay_ms = delays[i]; }
	netplay np[4];
	for (auto &n : np) n.mesh = mesh;
	std::string err;
	if (!np[0].host(0, err)) return res;
	np[0].socket().via = box[0]->inside_addr();
	auto pump = [&] { st.pump(); for (auto &b : box) b->pump(); for (auto &n : np) if (n.active()) n.poll(); };
	auto until = [&](auto done, int ms) { auto t0 = net_now_ms(); while (!done() && net_now_ms() - t0 < u32(ms)) { pump(); sleep_ms(1); } return done(); };
	np[0].stun_begin(st.addr());
	if (!until([&] { return np[0].stun_status() == netplay::stun_state::found; }, 4000)) return res;
	for (int i = 1; i < 4; i++)
	{
		if (!np[i].join(net_code(np[0].public_addr()), 0, err)) return res;
		np[i].socket().via = box[size_t(i)]->inside_addr();
		if (!until([&] { return np[i].local_slot() == i && np[0].players() == i + 1; }, 6000)) { printf("  player %d did not join\n", i + 1); return res; }
	}
	np[0].host_start("meshtest", 1, dip_settings(), std::vector<u8>(64, 7), 4);
	if (!until([&] { return np[1].start_received() && np[2].start_received() && np[3].start_received(); }, 8000)) return res;
	for (int i = 1; i < 4; i++) np[i].client_ready(true, "");
	if (!until([&] { return np[0].all_ready(); }, 8000)) return res;
	res.setup = true;
	cabinet_inputs::player in{};
	auto t0 = net_now_ms();
	u32 t100 = 0;
	const u32 N = 300;
	while (net_now_ms() - t0 < 30000)
	{
		pump();
		bool done = true;
		for (int i = 0; i < 4; i++)
		{
			netplay &n = np[i];
			if (n.frame() < N && n.can_run())
			{
				in.shoot = ((n.frame() + u32(i)) % 7) == 0;   // different inputs per player and frame
				cabinet_inputs ci = n.frame_inputs(in);
				u32 mix = 0;
				for (int q = 0; q < 4; q++) mix = mix * 31 + u32(ci.p[q].shoot);
				n.frame_done(n.frame() * 2654435761u + mix);   // a hash of the merged inputs: a wrong merge is a desync
			}
			done = done && n.frame() >= N;
		}
		if (!t100 && np[1].frame() >= 100) t100 = net_now_ms();
		if (done) break;
		sleep_ms(1);
	}
	bool desync = false;
	for (auto &n : np) desync = desync || n.desynced();
	res.ok = np[1].frame() >= N && np[3].frame() >= N && !desync;
	res.ms_per4 = t100 ? double(net_now_ms() - t100) / double(N - 100) * 4.0 : 0;   // after the start settled
	for (int i = 1; i < 4; i++) res.mesh_frames += np[i].mesh_frames();
	for (auto &n : np) n.stop();
	return res;
}

// IPv6 (N2.2): no router in the simulator, the loopback ::1. how: 0 = the address typed,
// 1 = a code with both parts (IPv6 right, IPv4 to a closed port), 2 = both (IPv6 to a closed
// port, IPv4 right). Returns whether it joined; v6 says over which.
static bool ipv6_join(int how, bool &v6)
{
	netplay host, cl;
	std::string err;
	v6 = false;
	if (!host.host(0, err) || !host.socket().has_ipv6()) return false;
	u16 port = host.socket().local_port();
	net_addr six{}, four{ ip4(127, 0, 0, 1), port }, closed4{ ip4(127, 0, 0, 1), 1 };
	six.v6 = true; six.a6[15] = 1; six.port = port;
	net_addr closed6 = six; closed6.port = 1;
	bool joined = how == 0 ? cl.join("[::1]", port, err) : cl.join(how == 1 ? net_code_pair(closed4, six) : net_code_pair(four, closed6), 0, err);
	if (!joined) { printf("  join: %s\n", err.c_str()); return false; }
	auto t0 = net_now_ms();
	while (!(cl.active() && cl.local_slot() == 1) && net_now_ms() - t0 < 4000) { host.poll(); cl.poll(); sleep_ms(2); }
	for (int i = 0; i < 300; i++) { host.poll(); if (cl.active()) cl.poll(); sleep_ms(2); }
	bool ok = cl.active() && cl.local_slot() == 1 && host.players() == 2;
	auto pl = host.peer_list();
	v6 = ok && !pl.empty() && pl[0].find('[') != std::string::npos;
	host.stop(); cl.stop();
	return ok;
}

// ---------------------------------------------------------------- a test router for UPnP
struct test_igd
{
	int ssdp, http;
	std::atomic<bool> quit{ false };
	std::thread th;
	std::vector<std::string> actions;   // "AddPortMapping lease=3600 port=7845 proto=UDP client=..."
	std::mutex mx;
	bool permanent_only = false, no_service = false;
	static std::string tagv(const std::string &x, const std::string &t)
	{
		size_t a = x.find("<" + t + ">"); if (a == std::string::npos) return "";
		a += t.size() + 2; return x.substr(a, x.find("</" + t + ">", a) - a);
	}
	test_igd()
	{
		ssdp = udp_bind(ip4(127, 0, 0, 1), 0);
		http = socket(AF_INET, SOCK_STREAM, 0);
		int one = 1; setsockopt(http, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
		sockaddr_in a{}; a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(ip4(127, 0, 0, 1)); a.sin_port = 0;
		bind(http, (sockaddr *)&a, sizeof a); listen(http, 8);
		fcntl(http, F_SETFL, fcntl(http, F_GETFL) | O_NONBLOCK);
		th = std::thread([this] { run(); });
	}
	~test_igd() { quit = true; th.join(); close(ssdp); close(http); }
	std::string ssdp_target() const { auto a = local_of(ssdp); return "127.0.0.1:" + std::to_string(a.port); }
	void run()
	{
		u16 hp = local_of(http).port;
		while (!quit)
		{
			u8 b[2048]; net_addr from; int n;
			while ((n = recv_from(ssdp, from, b, sizeof b - 1)) > 0)
			{
				std::string r = "HTTP/1.1 200 OK\r\nST: urn:schemas-upnp-org:device:InternetGatewayDevice:1\r\nLOCATION: http://127.0.0.1:" + std::to_string(hp) + "/desc.xml\r\n\r\n";
				send_to(ssdp, from, r.data(), r.size());			}
			int c = accept(http, nullptr, nullptr);
			if (c < 0) { sleep_ms(2); continue; }
			fcntl(c, F_SETFL, fcntl(c, F_GETFL) & ~O_NONBLOCK);
			timeval tv{ 1, 0 }; setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
			std::string req; char buf[4096];
			while (true)
			{
				int k = int(::recv(c, buf, sizeof buf, 0)); if (k <= 0) break; req.append(buf, size_t(k));
				size_t he = req.find("\r\n\r\n"); if (he == std::string::npos) continue;
				size_t cl = req.find("Content-Length: "); size_t len = cl == std::string::npos ? 0 : size_t(atoi(req.c_str() + cl + 16));
				if (req.size() >= he + 4 + len) break;
			}
			std::string body, status = "200 OK";
			if (req.compare(0, 4, "GET ") == 0)
				body = no_service ? "<root><device><serviceList></serviceList></device></root>"
				                  : "<?xml version=\"1.0\"?><root><device><deviceList><device><serviceList><service>"
				                    "<serviceType>urn:schemas-upnp-org:service:WANIPConnection:1</serviceType>"
				                    "<controlURL>/ctl/IPConn</controlURL></service></serviceList></device></deviceList></device></root>";
			else
			{
				size_t sa = req.find("SOAPAction: \""); std::string act = req.substr(req.find('#', sa) + 1); act = act.substr(0, act.find('"'));
				std::string line = act;
				if (act == "AddPortMapping")
				{
					std::string lease = tagv(req, "NewLeaseDuration");
					line += " lease=" + lease + " port=" + tagv(req, "NewExternalPort") + " in=" + tagv(req, "NewInternalPort") + " proto=" + tagv(req, "NewProtocol") + " client=" + tagv(req, "NewInternalClient");
					if (permanent_only && lease != "0") { status = "500 Internal Server Error"; body = "<s:Envelope><s:Body><s:Fault><detail><UPnPError><errorCode>725</errorCode></UPnPError></detail></s:Fault></s:Body></s:Envelope>"; }
				}
				if (act == "DeletePortMapping") line += " port=" + tagv(req, "NewExternalPort");
				if (act == "GetExternalIPAddress") body = "<s:Envelope><s:Body><u:GetExternalIPAddressResponse><NewExternalIPAddress>203.0.113.7</NewExternalIPAddress></u:GetExternalIPAddressResponse></s:Body></s:Envelope>";
				std::lock_guard<std::mutex> l(mx); actions.push_back(line);
			}
			std::string resp = "HTTP/1.1 " + status + "\r\nContent-Type: text/xml\r\nContent-Length: " + std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n" + body;
			::send(c, resp.data(), resp.size(), 0);
			close(c);
		}
	}
	std::vector<std::string> log() { std::lock_guard<std::mutex> l(mx); return actions; }
};

// ---------------------------------------------------------------- a test router for PCP / NAT-PMP
// Answers on a UDP port as a router's port 5351 does. pcp: answers PCP MAP; otherwise it
// answers PCP with NAT-PMP's "unsupported version" and takes NAT-PMP. Logs each request.
struct test_pmp
{
	int sock;
	bool pcp = true;
	std::atomic<bool> quit{ false };
	std::thread th;
	std::vector<std::string> reqs;      // "PCP MAP port=7845 life=3600", "PMP MAP port=7845 life=0", "PMP ADDR"
	std::mutex mx;
	test_pmp() { sock = udp_bind(ip4(127, 0, 0, 1), 0); th = std::thread([this] { run(); }); }
	~test_pmp() { quit = true; th.join(); close(sock); }
	std::string target() const { return "127.0.0.1:" + std::to_string(local_of(sock).port); }
	static u32 r32(const u8 *p) { return u32(p[0]) << 24 | u32(p[1]) << 16 | u32(p[2]) << 8 | p[3]; }
	static void w32(u8 *p, u32 v) { p[0] = u8(v >> 24); p[1] = u8(v >> 16); p[2] = u8(v >> 8); p[3] = u8(v); }
	void run()
	{
		while (!quit)
		{
			u8 b[1100]; net_addr from;
			int n = recv_from(sock, from, b, sizeof b);
			if (n <= 0) { sleep_ms(2); continue; }
			std::string line;
			std::vector<u8> out;
			if (n >= 60 && b[0] == 2 && b[1] == 1)
			{
				u16 port = u16(b[40] << 8 | b[41]);
				u32 life = r32(b + 4);
				line = "PCP MAP port=" + std::to_string(port) + " life=" + std::to_string(life);
				if (pcp)
				{
					out.assign(60, 0);
					out[0] = 2; out[1] = 0x81; out[3] = 0;
					w32(&out[4], life ? 7200 : 0);
					std::memcpy(&out[24], b + 24, 12);   // the nonce
					out[36] = 17;
					out[40] = b[40]; out[41] = b[41]; out[42] = b[42]; out[43] = b[43];
					out[54] = out[55] = 0xff;
					out[56] = 203; out[57] = 0; out[58] = 113; out[59] = 9;
				}
				else { out.assign(8, 0); out[1] = 0x81; out[3] = 1; }   // version 0, unsupported version
			}
			else if (n >= 2 && b[0] == 0 && b[1] == 0 && !pcp)
			{
				line = "PMP ADDR";
				out.assign(12, 0); out[1] = 128; out[8] = 198; out[9] = 51; out[10] = 100; out[11] = 77;
			}
			else if (n >= 12 && b[0] == 0 && b[1] == 1 && !pcp)
			{
				u16 port = u16(b[4] << 8 | b[5]);
				u32 life = r32(b + 8);
				line = "PMP MAP port=" + std::to_string(port) + " life=" + std::to_string(life);
				out.assign(16, 0); out[1] = 129;
				out[8] = b[4]; out[9] = b[5]; out[10] = b[6]; out[11] = b[7];
				w32(&out[12], life ? 7200 : 0);
			}
			else line = "? " + std::to_string(n) + " bytes";
			{ std::lock_guard<std::mutex> l(mx); reqs.push_back(line); }
			if (!out.empty()) send_to(sock, from, out.data(), out.size());		}
	}
	std::vector<std::string> log() { std::lock_guard<std::mutex> l(mx); return reqs; }
};

static bool wait_state(upnp_mapper &m, int ms)
{
	for (int t = 0; t < ms && m.status() == upnp_mapper::state::working; t += 10) sleep_ms(10);
	return m.status() != upnp_mapper::state::working;
}

// ---- players who leave during the game ----
// Tables of lockstep players with loss and lag, all run at once. Some leave at a frame, saying so
// or falling silent; those who stay must play the same inputs in every frame up to the last one,
// the leaver's own up to some frame and then the computer's mark (CPU_SEAT), as on a seat nobody
// ever had.
struct leave_table
{
	const char *name;
	int n;
	std::vector<std::pair<int, u32>> leave;     // seat, frame
	bool silent;
	bool expect_end = false;                    // the ones left are the ones cut off: their game ends
	netplay np[4];
	std::vector<u64> ran[4];
	bool out[4] = {}, ok = false, ready = false;
	static constexpr u32 N = 700;
	// others: the tables started before this one, kept alive meanwhile
	bool start(const std::function<void()> &others)
	{
		std::string err;
		if (!np[0].host(0, err)) return false;
		for (int i = 1; i < n; i++)
		{
			if (!np[i].join("127.0.0.1", np[0].socket().local_port(), err)) return false;
			auto t0 = net_now_ms();
			while (!(np[i].local_slot() == i && np[0].players() == i + 1) && net_now_ms() - t0 < 4000) { others(); for (int k = 0; k <= i; k++) np[k].poll(); sleep_ms(1); }
			if (np[i].local_slot() != i || np[0].players() != i + 1) printf("    %s: P%d did not get in (place %d, %d in the lobby, \"%s\")\n", name, i + 1, np[i].local_slot(), np[0].players(), np[i].error().c_str());
		}
		np[0].host_start("leavetest", 1, dip_settings(), std::vector<u8>(64, 7), 4);
		auto t0 = net_now_ms();
		bool said[4] = {};
		while (!np[0].all_ready() && net_now_ms() - t0 < 8000)
		{
			others();
			for (int k = 0; k < n; k++) { np[k].poll(); if (k && !said[k] && np[k].start_received()) { np[k].client_ready(true, ""); said[k] = true; } }
			sleep_ms(1);
		}
		for (int k = 0; k < n; k++) { np[k].socket().loss = 0.05; np[k].socket().lag_ms = 5 + 5 * k; np[k].socket().jitter_ms = 8; }
		return ready = np[0].all_ready();
	}
	// (a leaver's last few inputs may be lost with it: 12 frames are allowed)
	static u16 press(int s, u32 f) { return u16(1 + (f * 7 + u32(s) * 3) % 100); }   // never 0
	bool step()        // true: finished
	{
		bool done = true;
		for (int i = 0; i < n; i++)
		{
			if (out[i]) continue;
			for (auto &l : leave) if (l.first == i && np[i].frame() >= l.second) { out[i] = true; if (!silent) np[i].stop(); }
			if (out[i]) continue;
			np[i].poll();
			if (!np[i].active()) { out[i] = true; continue; }
			// about four times the speed of the game
			if (ran[i].size() < N && np[i].can_run() && net_now_ms() - last[i] >= 4)
			{
				last[i] = net_now_ms();
				cabinet_inputs::player p{};
				net_unpack_input(press(i, np[i].frame() + u32(np[i].delay())), p);
				cabinet_inputs in = np[i].frame_inputs(p);
				u64 m = 0;
				for (int s = 0; s < 4; s++) m |= u64(net_pack_input(in.p[s])) << (16 * s);
				ran[i].push_back(m);
				np[i].frame_done(u32(m) * 31 + u32(m >> 32));
			}
			done = done && ran[i].size() >= N;
		}
		return done;
	}
	u32 last[4] = {};
	void judge()
	{
		int ref = -1;
		bool same = true, clean = true;
		for (int i = 0; i < n; i++)
		{
			bool left = false;
			for (auto &l : leave) left = left || l.first == i;
			if (left) continue;
			if (expect_end) { clean = clean && !np[i].active() && ran[i].size() < N; ref = i; continue; }
			if (ran[i].size() < N || np[i].desynced() || np[i].here() != n - int(leave.size())) { clean = false; printf("    %s: P%d frames %zu desync %d here %d \"%s\"\n", name, i + 1, ran[i].size(), np[i].desynced(), np[i].here(), np[i].error().c_str()); }
			if (ref < 0) ref = i;
			same = same && ran[i] == ran[ref];
		}
		if (ref < 0) { ok = false; return; }
		bool inputs = true;
		std::string ends;
		for (int s = n; s < 4 && !expect_end; s++)
			for (u32 f = 4; f < ran[ref].size(); f++) inputs = inputs && u16(ran[ref][f] >> (16 * s)) == CPU_SEAT;
		for (int s = 0; s < n && !expect_end; s++)
		{
			u32 last_f = 0, left_at = N;
			for (auto &l : leave) if (l.first == s) left_at = l.second;
			bool stopped = false;
			for (u32 f = 4; f < ran[ref].size(); f++)
			{
				u16 v = u16(ran[ref][f] >> (16 * s));
				const bool cpu = v == CPU_SEAT;
				if (!cpu) last_f = f;
				if (cpu) stopped = true;
				inputs = inputs && (cpu ? f + 12 >= left_at : v == press(s, f)) && !(stopped && !cpu);
			}
			if (left_at < N) ends += " P" + std::to_string(s + 1) + " to frame " + std::to_string(last_f);
			else inputs = inputs && last_f == N - 1;
		}
		ok = ready && clean && same && inputs;
		printf("  %-48s %s%s%s%s%s\n", name, ok ? "ok" : "WRONG", clean ? "" : " (did not finish as it should)", same ? "" : " (different inputs)", inputs ? "" : " (wrong inputs)", ends.c_str());
	}
	leave_table(const char *nm, int players, std::vector<std::pair<int, u32>> l, bool quiet, bool ends = false) : name(nm), n(players), leave(std::move(l)), silent(quiet), expect_end(ends) {}
};
static bool leave_all()
{
	std::vector<std::unique_ptr<leave_table>> t;
	auto add = [&](const char *n, int p, std::vector<std::pair<int, u32>> l, bool quiet, bool ends = false) { t.emplace_back(new leave_table(n, p, std::move(l), quiet, ends)); };
	add("2 players, player 2 quits", 2, { { 1, 150 } }, false);
	add("2 players, the host quits", 2, { { 0, 150 } }, false);
	add("3 players, player 2 quits", 3, { { 1, 150 } }, false);
	add("3 players, the host quits", 3, { { 0, 150 } }, false);
	add("4 players, player 3 quits", 4, { { 2, 150 } }, false);
	add("4 players, the host quits", 4, { { 0, 150 } }, false);
	add("4 players, host then the next host quit", 4, { { 0, 150 }, { 1, 300 } }, false);
	add("4 players, host and player 2 quit together", 4, { { 0, 150 }, { 1, 150 } }, false);
	add("4 players, the next host quits 5 frames later", 4, { { 0, 150 }, { 1, 155 } }, false);
	add("4 players, the next host quits 12 frames later", 4, { { 0, 150 }, { 1, 162 } }, false);
	add("4 players, the next host quits 25 frames later", 4, { { 0, 150 }, { 1, 175 } }, false);
	add("4 players, three hosts quit in a row", 4, { { 0, 150 }, { 1, 160 }, { 2, 170 } }, false);
	add("4 players, players 2 and 4 quit together", 4, { { 1, 150 }, { 3, 150 } }, false);
	add("4 players, player 4 loses the network", 4, { { 3, 150 } }, true);
	add("4 players, the host loses the network", 4, { { 0, 150 } }, true);
	add("2 players, the host goes silent: it ends", 2, { { 0, 150 } }, true, true);
	bool ok = true;
	for (size_t i = 0; i < t.size(); i++)
		ok = t[i]->start([&] { for (size_t j = 0; j < i; j++) for (int k = 0; k < t[j]->n; k++) t[j]->np[k].poll(); }) && ok;
	auto t0 = net_now_ms();
	while (net_now_ms() - t0 < 35000)
	{
		bool done = true;
		for (auto &x : t) done = x->step() && done;
		if (done) break;
		sleep_ms(1);
	}
	for (auto &x : t) { x->judge(); ok = ok && x->ok; }
	return ok;
}

// ---- the lobby that stays, seats, and joining a game that runs ----
// The "game" of a table is a running hash of every merged input, which is also the state that
// a newcomer gets: whoever has other inputs in any frame ends with another hash (and the desync
// check says so).
struct lobby_table
{
	std::vector<std::unique_ptr<netplay>> np;
	std::vector<u32> acc, target;
	double loss = 0;
	net_addr ha;
	lobby_table() { add(); std::string err; np[0]->host(0, err); ha = { ip4(127, 0, 0, 1), np[0]->socket().local_port() }; }
	~lobby_table() { for (auto &n : np) n->stop(); }
	void add() { np.emplace_back(new netplay); acc.push_back(1); np.back()->set_nickname("N" + std::to_string(np.size() - 1)); }
	int join()
	{
		add();
		std::string err;
		np.back()->join(net_code(ha), 0, err);
		return int(np.size()) - 1;
	}
	void step(size_t i, u32 upto)
	{
		netplay &n = *np[i];
		if (n.start_received())
		{
			const std::vector<u8> st = n.start_state();
			acc[i] = st.size() >= 4 ? u32(st[0]) | u32(st[1]) << 8 | u32(st[2]) << 16 | u32(st[3]) << 24 : 1;
			if (refuse == int(i)) n.client_ready(false, "no such game"); else n.client_ready(true, "");
			return;
		}
		while (n.frame() < upto && n.can_run())
		{
			cabinet_inputs::player mine{};
			mine.left = ((n.frame() + u32(i) * 7) / 5) % 2 != 0;
			mine.shoot = (n.frame() * u32(3 + i)) % 11 == 0;
			mine.turbo = true;                             // seen in every frame of a seat with somebody in it
			cabinet_inputs in = n.frame_inputs(mine);
			for (int s = 0; s < 4; s++) { acc[i] = acc[i] * 2654435761u + net_pack_input(in.p[s]) + 1; if (i == 0) turbo[s] = in.p[s].turbo; }
			n.frame_done(acc[i]);
			if (n.frame() % 4 == 0) break;                 // let packets through between
		}
	}
	bool turbo[4] = {};
	int refuse = -1;
	void pump(u32 upto)
	{
		for (size_t i = 0; i < np.size(); i++) if (np[i]->active()) np[i]->poll();
		if (np[0]->wants_state())
		{
			// longer than one window of chunks, and it must arrive whole
			std::vector<u8> st(90 * 1024, 5);
			for (int i = 0; i < 4; i++) st[size_t(i)] = u8(acc[0] >> (8 * i));
			np[0]->give_state(np[0]->frame(), st);
		}
		for (size_t i = 0; i < np.size(); i++) if (np[i]->active()) step(i, upto);
	}
	template <class F> bool until(F done, int ms, u32 upto = 0)
	{
		auto t0 = net_now_ms();
		while (!done() && net_now_ms() - t0 < u32(ms)) { pump(upto); sleep_ms(1); }
		return done();
	}
	bool all_at(u32 f) { for (auto &n : np) if (n->active() && n->stage() == netplay::phase::running && n->frame() < f) return false; return true; }
	bool same(u32 f) { for (size_t i = 0; i < np.size(); i++) if (np[i]->active() && (np[i]->desynced() || np[i]->frame() != f || acc[i] != acc[0])) return false; return true; }
	void start() { for (auto &a : acc) a = 1; np[0]->host_start("lobbytest", 7, dip_settings(), std::vector<u8>(64, 3), 4, "a mod"); }
	void lossy(double l) { for (auto &n : np) { n->socket().loss = l; n->socket().lag_ms = 8; n->socket().jitter_ms = 6; } }
};

// N6.1: the chat, in the lobby and during a game
static void chat_tests()
{
	lobby_table t;
	netplay &h = *t.np[0];
	t.join(); t.join(); t.join();
	bool ok = t.until([&] { return h.players() == 4 && t.np[3]->place(3).on; }, 4000);
	std::vector<std::vector<netplay::chat_msg>> got(8);
	auto take = [&] { for (size_t i = 0; i < t.np.size(); i++) for (auto &m : t.np[i]->take_chat()) got[i].push_back(m); };
	auto all = [&](size_t n) { take(); for (size_t i = 0; i < t.np.size(); i++) if (t.np[i]->active() && got[i].size() < n) return false; return true; };
	auto wipe = [&] { for (auto &g : got) g.clear(); };
	auto alike = [&] { for (size_t i = 0; i < t.np.size(); i++) if (t.np[i]->active()) { if (got[i].size() != got[0].size()) return false; for (size_t k = 0; k < got[0].size(); k++) if (got[i][k].text != got[0][k].text || got[i][k].name != got[0][k].name) return false; } return true; };

	h.say("hello"); t.np[2]->say("  hi \t there\x01\xc3\xa9 "); t.np[1]->say(std::string(300, 'x'));
	ok = t.until([&] { return all(3); }, 3000) && ok;
	bool one = alike(), named = false, mine = false;
	for (auto &m : got[3]) { if (m.text == "hi there" && m.name == "N2" && m.place == 2 && !m.me) named = true; }
	for (auto &m : got[2]) if (m.me && m.text == "hi there") mine = true;
	size_t longest = 0;
	for (auto &m : got[0]) longest = std::max(longest, m.text.size());
	CHECK(ok && one && named && mine && longest == 100, "chat: in the lobby a message reaches everybody, the sender too, with the name; control characters are dropped, 100 characters at most");
	CHECK(!h.say(" \n ") && !t.np[1]->say(""), "chat: an empty message is not sent");

	// a third of the packets lost: once each, in one order
	wipe();
	t.lossy(0.33);
	int said = 0;
	for (int k = 0; k < 4; k++) for (size_t i = 0; i < 4; i++) said += t.np[i]->say("m" + std::to_string(i) + std::to_string(k));
	ok = t.until([&] { return all(16); }, 15000);
	t.until([] { return false; }, 500);
	take();
	bool order = true;
	for (size_t i = 0; i < 4; i++)
	{
		int next = 0;
		for (auto &m : got[3]) if (m.text[1] == char('0' + i)) order = order && m.text[2] == char('0' + next++);
	}
	CHECK(ok && said == 16 && got[0].size() == 16 && alike() && order, "chat: with a third of the packets lost each message comes once, whole, in the same order for everybody");
	t.lossy(0);

	// too many at once
	wipe();
	t.until([] { return false; }, 5200);
	int took = 0;
	for (int k = 0; k < 50; k++) took += t.np[1]->say("flood " + std::to_string(k));
	int more = 0;
	t.until([&] { take(); more += t.np[1]->say("again"); return false; }, 2000);
	const size_t flood = got[0].size();
	CHECK(took == netplay::CHAT_QUEUE && flood >= 5 && flood <= 8, ("chat: a flood is held back to a few at once, then one a second (" + std::to_string(flood) + " in 2 s)").c_str());
	t.until([&] { take(); return false; }, 5500);

	// during a game: watchers too, and the game stays the same for everybody
	wipe();
	t.start();
	ok = t.until([&] { return h.frame() >= 60 && t.all_at(60); }, 9000, 60);
	const int w = t.join();
	ok = ok && t.until([&] { return t.np[size_t(w)]->watching(); }, 6000, 400);
	take(); wipe();
	t.np[1]->say("in the game"); t.np[size_t(w)]->say("nice shot");
	ok = t.until([&] { return all(2); }, 3000, 400) && ok;
	ok = t.until([&] { return h.frame() >= 400 && t.all_at(400); }, 9000, 400) && ok;
	bool seat = false;
	for (auto &m : got[0]) if (m.text == "nice shot") seat = m.place >= netplay::SEATS && m.name == "N4";
	CHECK(ok && alike() && seat && t.same(400), "chat: during a game players and watchers read each other, and the game stays the same for all");

	// the host quits while somebody says something: it still arrives, once, from the new host
	wipe();
	h.stop();
	t.np[2]->say("still here?");
	netplay &p1 = *t.np[1];
	ok = t.until([&] { take(); return p1.role() == netplay::mode::host && !got[1].empty() && !got[2].empty() && !got[3].empty() && !got[4].empty(); }, 9000, 700);
	p1.say("yes");
	ok = t.until([&] { take(); return got[1].size() == 2 && got[2].size() == 2 && got[3].size() == 2 && got[4].size() == 2; }, 4000, 800) && ok;
	CHECK(ok && got[3][0].text == "still here?" && got[3][0].name == "N2" && got[4][1].text == "yes", "chat: when the host quits, the chat goes on through the new one and nothing said is lost");

	// from another program: no crash, nothing shown
	wipe();
	{
		udp_socket s; std::string err; s.open(0, err);
		const net_addr to = { ip4(127, 0, 0, 1), p1.socket().local_port() };
		std::vector<u8> b(200, 0xff);
		b[0] = 'T'; b[1] = 0x4a;
		for (int n = 10; n <= 200; n += 5) s.send(to, b.data(), size_t(n));
		p1.say("fine");
		ok = t.until([&] { take(); return got[1].size() == 1; }, 2000, 800);
		t.until([&] { take(); return false; }, 200, 800);
		CHECK(ok && got[1].size() == 1, "chat: a stranger's packets are ignored");
	}
	CHECK(chat::masked("Fuck this shitty Bitch") == "**** this ****ty *****" && chat::masked("Scunthorpe, swank, Dick, assist, flagrant") == "Scunthorpe, swank, Dick, assist, flagrant" && chat::masked("FAG!") == "***!",
	      "chat: the word filter masks rude words and leaves ordinary words and names that contain one");
	const auto wr = chat::wrap("one two three " + std::string(12, 'y'), 9);
	CHECK(wr.size() == 4 && wr[0] == "one two" && wr[1] == "three" && wr[2] == std::string(9, 'y') && chat::wrap("", 9).empty(), "chat: long lines are broken at spaces, longer words anywhere");
}

static void lobby_tests()
{
	{
		lobby_table t;
		netplay &h = *t.np[0];
		t.join(); t.join(); t.join();
		netplay &a = *t.np[1], &b = *t.np[2], &c = *t.np[3];
		bool ok = t.until([&] { return h.players() == 4 && c.players() == 4 && a.place(3).on; }, 4000);
		CHECK(ok && a.name_of(0) == "N0" && b.place(0).host, "lobby: four people, each sees who is in which place");
		h.want_place(5);
		ok = t.until([&] { return a.place(5).host && !a.place(0).on; }, 2000);
		const int as = a.local_slot();
		a.want_place(0);
		ok = ok && t.until([&] { return a.local_slot() == 0; }, 2000);
		b.want_place(0);                         // taken: b stays
		t.until([&] { return !b.wanting(); }, 2000);
		CHECK(ok && as != 0 && a.local_slot() == 0 && b.local_slot() != 0, "lobby: a free place is taken by who asks first, a taken one is not");
		const int bs = b.local_slot();
		h.move(bs, 0);
		ok = t.until([&] { return b.local_slot() == 0 && a.local_slot() == bs; }, 2000);
		CHECK(ok, "lobby: the host moves people, two change places");
		h.want_place(2);
		if (h.local_slot() != 2) { h.move(h.local_slot(), 2); }
		t.start();
		ok = t.until([&] { return t.all_at(200) && h.frame() == 200; }, 9000, 200);
		CHECK(ok && t.same(200) && h.local_slot() == 2 && b.local_slot() == 0, "lobby: a game with the host as player 3 and somebody else as player 1 plays the same on all four");
		h.end_round();
		ok = t.until([&] { for (auto &n : t.np) if (n->stage() != netplay::phase::lobby) return false; return true; }, 3000);
		CHECK(ok && h.players() == 4 && a.active(), "lobby: after the game everybody is back in it");
		h.start_vote(0b1110); 
		t.until([&] { return a.vote_on() && b.vote_on() && c.vote_on(); }, 2000);
		h.vote(1); a.vote(3); b.vote(3); c.vote(0);          // 0 is not offered
		ok = t.until([&] { return h.place(a.local_slot()).vote == 4 && h.place(b.local_slot()).vote == 4; }, 2000) && h.vote_on();
		c.vote(1); 
		t.until([&] { return !h.vote_on(); }, 3000);
		const int tie = h.lobby_game();
		t.until([&] { return !a.vote_on() && !b.vote_on() && !c.vote_on(); }, 2000);
		h.start_vote(0b1110);
		t.until([&] { return a.vote_on() && b.vote_on() && c.vote_on(); }, 2000);
		h.vote(1); a.vote(3); b.vote(3); c.vote(2);
		ok = t.until([&] { return !h.vote_on() && a.lobby_game() == 3; }, 3000) && ok;
		CHECK(ok && (tie == 1 || tie == 3), "lobby: a vote ends when everybody has voted; the most voted game wins, a tie by lot");
		t.start();
		ok = t.until([&] { return t.all_at(120) && h.frame() == 120; }, 9000, 120);
		CHECK(ok && t.same(120), "lobby: a second game with the same people, in time with each other");
		h.kick(c.local_slot());
		ok = t.until([&] { return !c.active() && h.players() == 3; }, 2000, 200);
		const std::string why = c.error();
		ok = ok && t.until([&] { return h.frame() == 200 && t.all_at(200); }, 5000, 200) && t.same(200);
		std::string err;
		c.join(net_code(t.ha), 0, err);
		t.until([&] { return !c.active(); }, 3000);
		CHECK(ok && why.find("removed you") != std::string::npos && !c.active() && h.players() == 3, "lobby: the host removes a player during the game, the others play on, and the removed one cannot come back");
	}
	// joining a game that runs; with loss, and with the host playing or only watching
	for (int k = 0; k < 4; k++)
	{
		lobby_table t;
		netplay &h = *t.np[0];
		t.join(); 
		if (k == 2) t.join();
		bool ok = t.until([&] { return h.players() == int(t.np.size()); }, 4000);
		if (k == 2) { h.want_place(4); t.until([&] { return t.np[1]->place(4).host; }, 2000); }
		t.start();
		ok = ok && t.until([&] { return h.frame() >= 100; }, 9000, 100);
		const int n = t.join();
		netplay &w = *t.np[size_t(n)];
		if (k == 1) t.lossy(0.05);
		if (k == 3) t.lossy(0.25);        // the news of the seat comes after its first frame
		ok = ok && t.until([&] { return w.watching() && h.frame() >= 300 && t.all_at(300); }, 9000, 300);
		CHECK(ok && t.same(300) && w.start_frame() >= 90 && !h.gone(1), k == 2 ? "joining a running game whose host watches: the newcomer sees the same game" : "joining a running game with the code: the newcomer watches the same game");
		w.want_place(netplay::ANY_SEAT);
		ok = t.until([&] { return h.frame() >= 700 && t.all_at(700); }, 20000, 700);
		const int s = w.local_slot();
		if (!ok || !t.same(700) || !w.seated() || h.held(9999))
		{
			printf("     reached %d, same %d, seated %d (%d), held %d; frames", ok, t.same(700), w.seated(), s, h.held(9999));
			for (auto &p : t.np) printf(" %u%s", p->frame(), p->active() ? "" : (" (" + p->error() + ")").c_str());
			printf("\n");
		}
		CHECK(ok && t.same(700) && w.seated() && t.turbo[s] && !h.held(9999), k == 1 ? "joining: it takes a free seat and plays, with lost and late packets" : k == 3 ? "joining: it takes a free seat and plays, with a quarter of the packets lost" : "joining: it takes a free seat and plays, everybody with the same inputs");
		if (k != 0) continue;
		// it leaves, another one comes and gets that seat; then the host quits and the game goes on
		w.stop();
		t.until([&] { return h.gone(s); }, 3000, 720);
		const int m = t.join();
		netplay &x = *t.np[size_t(m)];
		t.until([&] { return x.watching(); }, 6000, 900);
		x.want_place(s);
		ok = t.until([&] { return h.frame() >= 1200 && t.all_at(1200); }, 20000, 1200);
		CHECK(ok && t.same(1200) && x.local_slot() == s && t.turbo[s], "joining: a seat somebody left is taken by the next one, again the same game");
		const int v = t.join();
		t.until([&] { return t.np[size_t(v)]->watching() && t.all_at(1300); }, 9000, 1300);
		h.stop();
		t.acc[0] = 0;
		netplay &p1 = *t.np[1], &vw = *t.np[size_t(v)];
		ok = t.until([&] { return p1.frame() >= 1700 && x.frame() >= 1700 && vw.frame() >= 1700; }, 12000, 1700);
		CHECK(ok && p1.role() == netplay::mode::host && t.acc[1] == t.acc[size_t(m)] && t.acc[1] == t.acc[size_t(v)] && !x.desynced() && !vw.desynced(), "joining: the host quits, a player takes over, and who watches still sees the same game");
		p1.end_round();
		ok = t.until([&] { return x.stage() == netplay::phase::lobby && vw.stage() == netplay::phase::lobby && vw.place(p1.local_slot()).host; }, 3000);
		CHECK(ok && p1.players() == 3, "lobby: the new host's lobby goes on after the game");
	}
	chat_tests();
	{
		lobby_table t;
		netplay &h = *t.np[0];
		t.join(); t.join();
		t.until([&] { return h.players() == 3; }, 4000);
		t.refuse = 1;
		t.start();
		bool ok = t.until([&] { return h.frame() >= 200 && t.np[2]->frame() >= 200; }, 9000, 200);
		CHECK(ok && t.acc[0] == t.acc[2] && t.np[1]->active() && t.np[1]->stage() == netplay::phase::lobby && h.here() == 2, "lobby: who cannot load the game waits in the lobby, the others play");
		for (int i = 0; i < 6; i++) { t.join(); }
		t.until([&] { return h.players() == 8 && !t.np.back()->active(); }, 5000, 200);
		CHECK(h.players() == 8 && !t.np.back()->active() && t.np.back()->error().find("full") != std::string::npos, "lobby: eight people, the ninth is told that it is full");
	}
}

int main(int argc, char **argv)
{
	if (argc > 1 && !strcmp(argv[1], "--leave")) return leave_all() ? 0 : 1;   // only the players who leave, to repeat it
	if (argc > 1 && !strcmp(argv[1], "--lobby")) { lobby_tests(); return g_fail ? 1 : 0; }   // only the lobby and joining
	// nattest --stun host:port : ask a real STUN server through a netplay socket and print the code
	if (argc == 3 && std::string(argv[1]) == "--stun")
	{
		std::string sv = argv[2], err;
		size_t c = sv.rfind(':');
		net_addr a;
		if (!udp_socket::resolve(sv.substr(0, c), u16(atoi(sv.c_str() + c + 1)), a, err)) { printf("%s\n", err.c_str()); return 1; }
		netplay np;
		if (!np.host(0, err)) { printf("%s\n", err.c_str()); return 1; }
		np.stun_begin(a);
		for (int t = 0; t < 400 && np.stun_status() == netplay::stun_state::asking; t++) { np.poll(); sleep_ms(10); }
		if (np.stun_status() != netplay::stun_state::found) { printf("no answer from %s\n", sv.c_str()); return 1; }
		printf("public %s  code %s\n", net_addr_str(np.public_addr()).c_str(), net_code(np.public_addr()).c_str());
		return 0;
	}
	// ---- the router (R6.4: also on macOS, which has no /proc/net/route) ----
	if (getenv("NATTEST_EXPECT_GATEWAY"))
	{
		u32 g = default_gateway();
		printf("  default gateway: %u.%u.%u.%u\n", g >> 24, g >> 16 & 255, g >> 8 & 255, g & 255);
		CHECK(g != 0 && (g >> 24) != 127, "router: the default gateway is found (where NAT-PMP and PCP are asked)");
	}
	// ---- codes ----
	{
		bool rt = true;
		for (net_addr a : { net_addr{ ip4(203, 0, 113, 7), 7845 }, net_addr{ 0xffffffffu, 65535 }, net_addr{ ip4(1, 2, 3, 4), 1 } })
		{
			net_addr b;
			std::string c = net_code_full(a);
			rt = rt && c.size() == 11 && c[5] == '-' && net_code_parse(c, b) && b == a;
		}
		CHECK(rt, "codes: an address and port make an 11-character code (ABCDE-FGHJK) and back");
		{
			bool sh = true;
			int wrong = 0;
			for (net_addr s : { net_addr{ ip4(203, 0, 113, 7), 7845 }, net_addr{ 0xffffffffu, 7845 }, net_addr{ ip4(1, 2, 3, 4), 7845 } })
			{
				net_addr b;
				std::string c = net_code(s);
				sh = sh && c.size() == 8 && c[3] == '-' && net_code_parse(c, b) && b == s;
				for (size_t i = 0; i < c.size(); i++)
					for (char x : std::string("0123456789ABCDEFGHJKMNPQRSTVWXYZ")) { std::string t = c; if (t[i] == '-' || t[i] == x) continue; t[i] = x; wrong += net_code_parse(t, b); }
			}
			CHECK(sh && net_code({ ip4(203, 0, 113, 7), 7846 }).size() == 11, "codes: on the usual port 7 letters are enough (ABC-DEFG), on another it takes 10");
			CHECK(wrong < 3 * 7 * 31 / 5, ("codes: most single typing mistakes in a short code are noticed (" + std::to_string(3 * 7 * 31 - wrong) + " of " + std::to_string(3 * 7 * 31) + ")").c_str());
			// the usual port, opened by hand in the router, when the code names another one
			netplay h, g;
			std::string err;
			bool in = h.host(netplay::DEFAULT_PORT, err) && g.join(net_code({ ip4(127, 0, 0, 1), 9 }), 0, err);
			for (int i = 0; in && i < 2500 && g.local_slot() < 0; i++) { h.poll(); g.poll(); sleep_ms(2); }
			CHECK(in && g.local_slot() == 1 && h.players() == 2, "codes: the usual port is tried too, for a host who opened it by hand");
			g.stop(); h.stop();
		}
		net_addr a{ ip4(203, 0, 113, 7), 7845 }, b;
		std::string c = net_code_full(a), low = c;
		for (auto &ch : low) ch = char(tolower(ch));
		low.erase(5, 1);
		CHECK(net_code_parse(low, b) && b == a, "codes: lower case and no dash are accepted");
		CHECK(!net_code_parse("10.0.0.1", b) && !net_code_parse("ABCDE-FGHJ", b) && !net_code_parse("ABCDE-FGHJKM", b) && !net_code_parse("ABCDE-FGHJU", b) && !net_code_parse("", b),
		      "codes: an IP address, too short, too long, or a letter not used (U) is not a code");
		CHECK(net_ip_private(ip4(10, 207, 86, 55)) && net_ip_private(ip4(192, 168, 1, 2)) && net_ip_private(ip4(172, 20, 0, 1)) && net_ip_private(ip4(100, 70, 1, 1)) &&
		      !net_ip_private(ip4(203, 0, 113, 7)) && !net_ip_private(ip4(172, 32, 0, 1)) && !net_ip_private(ip4(100, 128, 0, 1)),
		      "addresses: private and carrier-NAT ranges are told from public ones");
	}
	// ---- IPv6 codes (N2.2) ----
	{
		net_addr six{}, back{}, four{ ip4(203, 0, 113, 7), 7845 }, a4{}, a6{};
		const u8 g[16] = { 0x20, 0x01, 0x0d, 0xb8, 0x12, 0x34, 0, 0, 0, 0, 0, 0, 0xab, 0xcd, 0x00, 0x01 };
		six.v6 = true; memcpy(six.a6, g, 16); six.port = 7845;
		std::string c = net_code(six);
		CHECK(c.size() == 34 && net_code_parse(c, back) && back == six && net_addr_str(back) == "[2001:db8:1234::abcd:1]:7845",
		      "IPv6 codes: an IPv6 address and port make a 29-character code and back");
		std::string pc = net_code_pair(four, six);
		CHECK(pc.size() == 46 && pc.substr(0, 11) == net_code_full(four) && net_code_parse(pc, a4, &a6) && a4 == four && a6 == six,
		      "IPv6 codes: a code with both starts with the IPv4 code; both parts come back");
		net_addr ll = six; ll.a6[0] = 0xfe; ll.a6[1] = 0x80;
		CHECK(!net_code_parse(net_code(ll), back) && net_code_pair(four, net_addr{}) == net_code(four),
		      "IPv6 codes: a link-local address is not a code; without IPv6 the code is the IPv4 one");
		net_addr r;
		CHECK(udp_socket::resolve("[2001:db8::1]", 9, r, c) && r.v6 && r.a6[0] == 0x20 && r.a6[15] == 1 && r.port == 9 && udp_socket::resolve("::1", 9, r, c) && r.v6,
		      "IPv6 addresses: typed with or without brackets");
	}
	// ---- STUN messages ----
	{
		u8 tx[12] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12 }, other[12] = {}, req[20];
		stun_request(req, tx);
		net_addr seen{ ip4(198, 51, 100, 23), 40001 }, got;
		auto r = stun_response(req, 20, seen);
		CHECK(stun_parse(r.data(), int(r.size()), tx, got) && got == seen, "STUN: the address in a binding response (XOR-MAPPED-ADDRESS) is read");
		CHECK(!stun_parse(r.data(), int(r.size()), other, got) && !stun_parse(r.data(), 19, tx, got), "STUN: an answer to another request, or a short one, is ignored");
		// a plain MAPPED-ADDRESS (old servers)
		std::vector<u8> m = r;
		m[21] = 0x01;
		m[26] = u8(seen.port >> 8); m[27] = u8(seen.port); m[28] = 198; m[29] = 51; m[30] = 100; m[31] = 23;
		CHECK(stun_parse(m.data(), int(m.size()), tx, got) && got == seen, "STUN: MAPPED-ADDRESS from older servers is read too");
	}
	// ---- UPnP ----
	{
		test_igd r;
		upnp_mapper m;
		m.ssdp_target = r.ssdp_target();
		m.start(7845);
		wait_state(m, 6000);
		auto lg = r.log();
		if (m.status() != upnp_mapper::state::mapped) { printf("  upnp: %s\n", m.error().c_str()); for (auto &l : lg) printf("  router: %s\n", l.c_str()); }
		bool add = false;
		for (auto &l : lg) add = add || (l.find("AddPortMapping lease=3600 port=7845 in=7845 proto=UDP client=127.0.0.1") == 0);
		CHECK(m.status() == upnp_mapper::state::mapped && m.external_ip() == "203.0.113.7" && add, "UPnP: the router is found, UDP 7845 is forwarded to this computer, and its public address read");
		m.stop();
		lg = r.log();
		CHECK(!lg.empty() && lg.back() == "DeletePortMapping port=7845", "UPnP: the forward is removed when hosting stops");
	}
	{
		test_igd r;
		r.permanent_only = true;
		upnp_mapper m;
		m.ssdp_target = r.ssdp_target();
		m.start(7845);
		wait_state(m, 6000);
		auto lg = r.log();
		CHECK(m.status() == upnp_mapper::state::mapped && lg.size() >= 2 && lg[1].find("lease=0") != std::string::npos, "UPnP: a router that only takes permanent forwards (error 725) gets one");
		m.stop();
	}
	{
		test_igd r;
		r.no_service = true;
		int dead = udp_bind(ip4(127, 0, 0, 1), 0);
		const std::string nobody = "127.0.0.1:" + std::to_string(local_of(dead).port);
		upnp_mapper m;
		m.ssdp_target = r.ssdp_target();
		m.pmp_target = nobody;               // and no PCP or NAT-PMP either
		m.start(7845);
		wait_state(m, 9000);
		CHECK(m.status() == upnp_mapper::state::failed && m.error().find("does not offer") != std::string::npos, "UPnP: a device without port mapping is reported, not used");
		upnp_mapper none;
		none.ssdp_target = nobody;
		none.pmp_target = nobody;
		auto t0 = net_now_ms();
		none.start(7845);
		wait_state(none, 10000);
		CHECK(none.status() == upnp_mapper::state::failed && none.error().find("no router") != std::string::npos && none.error().find("PCP or NAT-PMP") != std::string::npos && net_now_ms() - t0 < 6000,
		      "with no router answering UPnP, PCP or NAT-PMP it gives up within 6 seconds");
		close(dead);
	}
	// ---- PCP and NAT-PMP, when there is no UPnP ----
	{
		int dead = udp_bind(ip4(127, 0, 0, 1), 0);
		const std::string nobody = "127.0.0.1:" + std::to_string(local_of(dead).port);
		{
			test_pmp r;
			upnp_mapper m;
			m.ssdp_target = nobody; m.pmp_target = r.target();
			m.start(7845);
			wait_state(m, 9000);
			auto lg = r.log();
			if (m.status() != upnp_mapper::state::mapped) { printf("  pcp: %s\n", m.error().c_str()); for (auto &l : lg) printf("  router: %s\n", l.c_str()); }
			CHECK(m.status() == upnp_mapper::state::mapped && m.method() == "PCP" && m.external_ip() == "203.0.113.9" && !lg.empty() && lg[0] == "PCP MAP port=7845 life=3600",
			      "PCP: a router without UPnP forwards UDP 7845 by PCP, and its public address is read");
			m.stop();
			lg = r.log();
			CHECK(!lg.empty() && lg.back() == "PCP MAP port=7845 life=0", "PCP: the forward is removed (lifetime 0) when hosting stops");
		}
		{
			test_pmp r;
			r.pcp = false;
			upnp_mapper m;
			m.ssdp_target = nobody; m.pmp_target = r.target();
			m.start(7845);
			wait_state(m, 9000);
			auto lg = r.log();
			if (m.status() != upnp_mapper::state::mapped) { printf("  nat-pmp: %s\n", m.error().c_str()); for (auto &l : lg) printf("  router: %s\n", l.c_str()); }
			bool asked = false;
			for (auto &l : lg) asked = asked || l == "PMP MAP port=7845 life=3600";
			CHECK(m.status() == upnp_mapper::state::mapped && m.method() == "NAT-PMP" && m.external_ip() == "198.51.100.77" && asked,
			      "NAT-PMP: a router that answers PCP with \"unsupported version\" gets NAT-PMP, and its public address is read");
			m.stop();
			lg = r.log();
			CHECK(!lg.empty() && lg.back() == "PMP MAP port=7845 life=0", "NAT-PMP: the forward is removed (lifetime 0) when hosting stops");
		}
		{
			test_igd u;
			test_pmp r;
			upnp_mapper m;
			m.ssdp_target = u.ssdp_target(); m.pmp_target = r.target();
			m.start(7845);
			wait_state(m, 9000);
			CHECK(m.status() == upnp_mapper::state::mapped && m.method() == "UPnP" && r.log().empty(), "UPnP comes first: with a UPnP router PCP is not asked");
			m.stop();
		}
		close(dead);
	}
	// ---- hole punching, every pair of routers ----
	{
		printf("  host \\ player        full cone   restricted  port restr. symmetric\n");
		bool expected = true;
		for (int h = 0; h < 4; h++)
		{
			printf("  %-20s", kind_name[h]);
			for (int c = 0; c < 4; c++)
			{
				bool ok = punch(nat_kind(h), nat_kind(c));
				// a symmetric router gives each destination its own port, so the other side
				// can only reach it if its own router lets in any port of that address
				bool want = !((h == symmetric && c >= port_restricted) || (c == symmetric && h >= port_restricted));
				expected = expected && ok == want;
				printf(" %-11s", ok ? (want ? "connects" : "CONNECTS?") : (want ? "FAILS!" : "no (exp.)"));
				fflush(stdout);
			}
			printf("\n");
		}
		CHECK(expected, "punching: 12 of 16 router pairs connect by codes; the 4 that cannot (symmetric with port restricted or symmetric) do not");
		bool fw = true;
		for (int c = 0; c < 4; c++) fw = fw && punch(port_restricted, nat_kind(c), true);
		CHECK(fw, "forwarded port (as UPnP makes): a player behind any router joins with the host's code alone");
	}
	// ---- both behind one router ----
	CHECK(!same_router(false), "same router: without the home-network search the host's code does not connect (the router does not loop back)");
	CHECK(same_router(true), "same router: the player sees its public address equals the host's, finds the host on the home network, and joins");
	CHECK(!same_router(true, true), "same router: a code with another public address does not start the search");
	// ---- connection report (N2.4) ----
	{
		using ct = netplay::conn_type;
		report_result a = report(restricted, symmetric, 20, 30, 0);
		printf("  restricted host, symmetric player, 20 + 30 ms: host %s, player %s, ping %d / %d ms, jitter %d ms\n",
		       netplay::conn_name(a.host), netplay::conn_name(a.player), a.ping_h, a.ping_c, a.jit_c);
		CHECK(a.host == ct::moderate && a.player == ct::strict && a.host_fw == ct::open,
		      "report: a restricted router is moderate, a symmetric one strict, a forwarded port open");
		// GitHub's Mac runners (Apple Silicon and Intel) add delay and jitter of their own (5 to 90 ms of jitter with or
		// without the spread, pings past 75 ms at times), so there the timing means little:
		// NATTEST_LOOSE_TIMING=1 keeps only a wide bound on the ping and skips the jitter comparison
		const bool loose = getenv("NATTEST_LOOSE_TIMING") != nullptr;
		const int ping_max = loose ? 150 : 75;
		CHECK(a.ping_h >= 48 && a.ping_h <= ping_max && a.ping_c >= 48 && a.ping_c <= ping_max && a.direct,
		      "report: both see a ping of the two routers' delays (20 + 30 ms) and a direct path");
		report_result b = report(full_cone, restricted, 10, 10, 30);
		printf("  full cone host, restricted player, 10 + 10 ms, 0..30 ms spread: host %s, player %s, ping %d ms, jitter %d ms (and %d without spread)\n",
		       netplay::conn_name(b.host), netplay::conn_name(b.player), b.ping_c, b.jit_c, a.jit_c);
		CHECK(b.host == ct::moderate && b.player == ct::moderate && (loose || (b.jit_c >= 4 && b.jit_c <= 30 && a.jit_c <= 4)),
		      "report: cone routers are moderate; jitter follows the spread the router adds (about 10 ms for 0..30) and is near 0 without");
		if (loose) printf("  (NATTEST_LOOSE_TIMING: the jitter is printed, not compared, and pings up to 150 ms pass; this machine's own noise is as large)\n");
	}
	// ---- platforms in the lobby (R8.1) ----
	{
		// four players, each saying another platform: everyone sees every seat's
		netplay h, c[3];
		std::string err;
		h.claimed_platform = netplay::plat_android;
		h.set_nickname("  Host\tName  ");          // cleaned to "HostName"
		c[0].set_nickname("Rich");
		c[2].set_nickname("A name far longer than sixteen");
		const netplay::platform_id said[3] = { netplay::plat_windows, netplay::plat_linux, netplay::plat_macos };
		bool ok = h.host(0, err);
		net_addr ha{ ip4(127, 0, 0, 1), h.socket().local_port() };
		for (int i = 0; ok && i < 3; i++) { c[i].claimed_platform = said[i]; ok = c[i].join(net_code(ha), 0, err); }
		auto pump = [&] { h.poll(); for (auto &x : c) if (x.active()) x.poll(); };
		auto t0 = net_now_ms();
		auto all = [&]
		{
			for (auto *n : { &h, &c[0], &c[1], &c[2] })
				if (n->platform_of(0) != netplay::plat_android || n->platform_of(1) == 0 || n->platform_of(2) == 0 || n->platform_of(3) == 0) return false;
			return true;
		};
		while (ok && !all() && net_now_ms() - t0 < 6000) { pump(); sleep_ms(2); }
		bool seen = ok && all();
		std::string line;
		for (int s = 0; s < 4; s++) line += std::string(s ? ", " : "") + "P" + std::to_string(s + 1) + " " + netplay::platform_name(c[2].platform_of(s));
		printf("  as player 4 sees them: %s\n", line.c_str());
		bool distinct = seen;
		for (int s = 1; s < 4 && seen; s++) for (int t = s + 1; t < 4; t++) distinct = distinct && h.platform_of(s) != h.platform_of(t);
		CHECK(seen && distinct, "platforms: four players on Android, Windows, Linux and macOS each see every seat's platform in the lobby (R8.1)");
		auto names = [&]
		{
			for (auto *n : { &h, &c[0], &c[1], &c[2] })
				if (n->name_of(0) != "HostName" || n->name_of(1) != "Rich" || n->name_of(2) != "Player 3" || n->name_of(3) != "A name far longe") return false;
			return true;
		};
		t0 = net_now_ms();
		while (ok && !names() && net_now_ms() - t0 < 3000) { pump(); sleep_ms(2); }
		printf("  names as player 2 sees them: %s, %s, %s, %s\n", c[0].name_of(0).c_str(), c[0].name_of(1).c_str(), c[0].name_of(2).c_str(), c[0].name_of(3).c_str());
		CHECK(names(), "nicknames: every player sees every seat's nickname, cleaned and cut to 16 characters, and \"Player n\" for a seat without one");
		h.stop(); for (auto &x : c) x.stop();
	}
	lobby_tests();
	// ---- players who leave ----
	CHECK(leave_all(), "leaving: the others play on with the same inputs, whoever leaves (the host too) and however");
	// ---- a network change mid-game (R7.7) ----
	{
		move_result p = move_play(1), h = move_play(0);
		CHECK(p.joined && p.played && p.moves >= 1, "network change: a player whose address changes mid-game is found again and the game goes on, in step");
		CHECK(h.joined && h.played && h.moves >= 1, "network change: so is a host whose address changes");
	}
	// ---- mesh (N2.5) ----
	{
		// joining four peers through the simulated routers can miss in a busy WSL; only a
		// setup that failed is tried again (up to three times), never a slow or wrong game
		auto run = [](bool m) { mesh_result r; for (int t = 0; t < 3 && !r.setup; t++) r = mesh_run(m); return r; };
		mesh_result hub = run(false), mesh = run(true);
		printf("  four peers, 40/5/40/5 ms: through the host %.0f ms per 4 frames, with the mesh %.0f ms (%u frames merged by players)\n", hub.ms_per4, mesh.ms_per4, mesh.mesh_frames);
		CHECK(hub.ok && mesh.ok, "mesh: four players play 300 frames of lockstep without a desync, with and without the mesh");
		// the Mac runners' own delay (NATTEST_LOOSE_TIMING) can push the mesh past 60 ms:
		// there it only has to be clearly faster than through the host
		const bool loose_mesh = getenv("NATTEST_LOOSE_TIMING") != nullptr;
		CHECK(mesh.ms_per4 >= 30 && (loose_mesh ? mesh.ms_per4 < hub.ms_per4 - 15 : mesh.ms_per4 <= 60) && hub.ms_per4 >= 70 && mesh.mesh_frames > 0,
		      "mesh: the delay follows the worst direct pair (40 ms), not the sum through the host (80 ms)");
	}
	// ---- peer relay (N2.3) ----
	{
		relay_result r = relay_play();
		CHECK(r.joined && r.relayed, "relay: a player behind a symmetric router joins a host behind one through a member behind a full cone router");
		CHECK(r.shown, "relay: the host's player list says the player comes through J2");
		CHECK(r.report, "report: the host sees the player relayed by player 2; the relayed player is strict and sees player 2 through the host");
		CHECK(r.played, "relay: the three play 300 frames of lockstep without a desync");
		CHECK(r.capped, "relay: what a member forwards for one player is capped (64 KB a second)");
	}
	// ---- IPv6 (N2.2) ----
	{
		netplay probe;
		std::string err;
		if (probe.host(0, err) && probe.socket().has_ipv6())
		{
			probe.stop();
			bool v6 = false;
			CHECK(ipv6_join(0, v6) && v6, "IPv6: a player joins by the host's IPv6 address");
			CHECK(ipv6_join(1, v6) && v6, "IPv6: with a code with both, IPv6 is tried first and used");
			CHECK(ipv6_join(2, v6) && !v6, "IPv6: when IPv6 does not answer the player goes on to IPv4, and the host counts them once");
		}
		else printf("skip IPv6: this computer has no IPv6 (not even ::1)\n");
	}
	printf("\n%d checks, %d failed\n", g_run, g_fail);
	return g_fail ? 1 : 0;
}
