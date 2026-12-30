// paths.cpp - see paths.h
#include "paths.h"
#include <filesystem>
#include <fstream>
#include <set>
#include <cstdint>
#include <cstdio>

namespace fs = std::filesystem;

static fs::path P(const std::string &s) { return fs::path(std::u8string(s.begin(), s.end())); }
static std::string S(const fs::path &p) { auto u = p.u8string(); return std::string(u.begin(), u.end()); }

app_paths resolve_paths(const std::string &exe_dir, const std::string &user_dir, const char *env_override)
{
	app_paths p;
	p.exe_dir = exe_dir.empty() ? "." : exe_dir;
	std::error_code ec;
	if (env_override && *env_override)
	{
		p.data_dir = env_override;
		p.overridden = true;
		return p;
	}
	if (fs::exists(P(p.exe_dir) / "portable.txt", ec) || user_dir.empty())
	{
		// no per-user folder available: behave as a portable copy rather than fail
		p.data_dir = p.exe_dir;
		p.portable = true;
		return p;
	}
	p.data_dir = user_dir;
	return p;
}

const std::vector<std::string> &user_data_items()
{
	static const std::vector<std::string> items = {
		"nbajam_recomp.ini", "mods.ini", "saves", "screenshots", "controller_profiles", "replays", "mods", "roms", "data", "overlays", "bezel.png",
	};
	return items;
}

// Does this folder hold something a user made or brought? The read-me files and scripts
// that ship in the package do not count on their own.
static bool has_user_content(const fs::path &dir)
{
	std::error_code ec;
	if (fs::exists(dir / "nbajam_recomp.ini", ec) || fs::exists(dir / "mods.ini", ec)) return true;
	for (const char *d : { "saves", "screenshots", "controller_profiles", "replays", "data" })
		if (fs::is_directory(dir / d, ec) && !fs::is_empty(dir / d, ec)) return true;
	if (fs::is_directory(dir / "roms", ec))
		for (auto it = fs::directory_iterator(dir / "roms", ec); !ec && it != fs::directory_iterator(); it.increment(ec))
			if (it->path().filename() != "README.txt" && it->path().filename() != "LEEME_README.txt") return true;   // read-me of this and of older packages
	return false;
}

bool legacy_setup_present(const app_paths &p)
{
	if (p.portable || p.overridden) return false;
	std::error_code ec;
	if (fs::equivalent(P(p.exe_dir), P(p.data_dir), ec)) return false;
	return has_user_content(P(p.exe_dir)) && !has_user_content(P(p.data_dir));
}

// copy src over dst without replacing anything that is already there; true if all of src
// now exists under dst
static bool copy_tree(const fs::path &src, const fs::path &dst)
{
	std::error_code ec;
	if (!fs::is_directory(src, ec))
	{
		fs::create_directories(dst.parent_path(), ec);
		if (fs::exists(dst, ec)) return true;
		return fs::copy_file(src, dst, ec) && fs::file_size(dst, ec) == fs::file_size(src, ec);
	}
	fs::create_directories(dst, ec);
	bool ok = true;
	for (auto it = fs::directory_iterator(src, ec); !ec && it != fs::directory_iterator(); it.increment(ec))
		ok = copy_tree(it->path(), dst / it->path().filename()) && ok;
	return ok && !ec;
}

std::vector<std::string> migrate_legacy_setup(const app_paths &p, std::vector<std::string> *log)
{
	std::vector<std::string> failed;
	std::error_code ec;
	fs::path from = P(p.exe_dir), to = P(p.data_dir);
	fs::create_directories(to, ec);
	for (const auto &name : user_data_items())
	{
		fs::path a = from / name, b = to / name;
		if (!fs::exists(a, ec)) continue;
		bool moved = false;
		if (!fs::exists(b, ec))
		{
			fs::rename(a, b, ec);          // instant on the same drive, also for a large roms/
			moved = !ec;
		}
		if (!moved)
		{
			// another drive, or the target already has this folder: copy what is missing,
			// and remove the original only when everything arrived
			if (copy_tree(a, b)) { fs::remove_all(a, ec); moved = !fs::exists(a, ec); if (!moved && log) log->push_back(name + ": copied; the original could not be removed"); moved = true; }
		}
		if (log) log->push_back(name + (moved ? ": moved" : ": NOT moved"));
		if (!moved) failed.push_back(name);
	}
	return failed;
}

bool make_portable(const app_paths &p)
{
	std::ofstream f(P(p.exe_dir) / "portable.txt");
	f << "This file makes NBA JAM Recomp keep its settings, saves, mods and roms in this folder.\n"
	     "Delete it to use the per-user folder instead.\n";
	if (!f) return false;
	// the per-user folder was only created to offer it: do not leave it behind empty
	std::error_code ec;
	if (fs::is_directory(P(p.data_dir), ec) && fs::is_empty(P(p.data_dir), ec)) fs::remove(P(p.data_dir), ec);
	return true;
}

// 64-bit FNV-1a of a file with carriage returns left out (tools/shipped_history.py); 0 if unreadable
uint64_t shipped_hash(const std::string &path)
{
	std::ifstream f(P(path), std::ios::binary);
	if (!f) return 0;
	uint64_t h = 0xcbf29ce484222325ull;
	char buf[4096];
	while (f.read(buf, sizeof buf) || f.gcount() > 0)
	{
		for (std::streamsize i = 0; i < f.gcount(); i++)
		{
			unsigned char const b = static_cast<unsigned char>(buf[i]);
			if (b == 13) continue;
			h = (h ^ b) * 0x100000001b3ull;
		}
		if (!f) break;
	}
	return h;
}

// mods/shipped_history.lst: every version of the shipped scripts a release carried. A user's
// copy that matches one of them was never edited, so a newer shipped version may replace it.
static std::set<std::string> shipped_history(const fs::path &mods)
{
	std::set<std::string> out;
	std::ifstream f(mods / "shipped_history.lst");
	for (std::string line; std::getline(f, line);)
	{
		if (line.empty() || line[0] == '#') continue;
		if (!line.empty() && line.back() == '\r') line.pop_back();
		out.insert(line);
	}
	return out;
}

static std::string hex16(uint64_t h)
{
	char b[17];
	snprintf(b, sizeof b, "%016llx", static_cast<unsigned long long>(h));
	return b;
}

// Scripts that later versions no longer ship. One that nobody edited (its hash is on the list) is
// removed, also from a portable copy that was updated by unpacking over it; an edited one stays.
static void remove_retired_scripts(const app_paths &p)
{
	static const char *const kRetired[] = { "shootaround.lua" };   // part of practice.lua
	std::error_code ec;
	const fs::path shipped = P(p.exe_dir) / "mods", mods = P(p.data_dir) / "mods";
	std::set<std::string> history;
	for (const char *n : kRetired)
	{
		if (!fs::is_regular_file(mods / n, ec)) continue;
		if (history.empty()) history = shipped_history(shipped);
		if (history.count(std::string(n) + " " + hex16(shipped_hash(S(mods / n))))) fs::remove(mods / n, ec);
	}
}

// src in place of the file dst. Not fs::copy_file with overwrite_existing: MinGW's C++ library
// refuses that on Windows ("File exists"). A copy beside dst takes its name once it is complete,
// so dst is never left half written.
static bool replace_file(const fs::path &src, const fs::path &dst, std::error_code &ec)
{
	fs::path tmp = dst;
	tmp += ".new";
	std::error_code ignore;
	fs::remove(tmp, ignore);
	if (fs::copy_file(src, tmp, ec)) fs::rename(tmp, dst, ec);
	if (ec) fs::remove(tmp, ignore);
	return !ec;
}

void seed_data_dir(const app_paths &p, std::vector<std::string> *log)
{
	remove_retired_scripts(p);
	if (p.portable) return;
	std::error_code ec;
	fs::path from = P(p.exe_dir), to = P(p.data_dir);
	if (fs::equivalent(from, to, ec)) return;
	fs::create_directories(to / "roms", ec);
	fs::create_directories(to / "mods", ec);
	// shipped scripts and read-me files: copied when the user has none of that name, and
	// replaced by a newer shipped version only when the user's copy is an earlier shipped
	// version (on mods/shipped_history.lst): a script the user edited is never overwritten
	fs::create_directories(to / "overlays", ec);
	const std::set<std::string> history = shipped_history(from / "mods");
	auto replace = [&](const fs::path &src, const fs::path &dst, const std::string &rel) {
		std::error_code e;
		bool const ok = replace_file(src, dst, e);
		if (log && !ok) log->push_back("mods/" + rel + " could not be updated: " + e.message());
		return ok;
	};
	auto update = [&](const fs::path &src, const fs::path &dst, const std::string &rel) {
		if (!fs::exists(dst, ec)) { fs::copy_file(src, dst, ec); return; }
		uint64_t const have = shipped_hash(S(dst)), now = shipped_hash(S(src));
		if (have && now && have != now && history.count(rel + " " + hex16(have)))
			if (replace(src, dst, rel) && log) log->push_back("mods/" + rel + " updated");
	};
	for (const char *d : { "mods", "roms", "overlays" })
	{
		if (!fs::is_directory(from / d, ec)) continue;
		for (auto it = fs::directory_iterator(from / d, ec); !ec && it != fs::directory_iterator(); it.increment(ec))
		{
			std::string ext = S(it->path().extension());
			if (!it->is_regular_file(ec) || (ext != ".lua" && ext != ".txt" && ext != ".png" && ext != ".cfg")) continue;
			fs::path dst = to / d / it->path().filename();
			if (std::string(d) == "mods") update(it->path(), dst, S(it->path().filename()));
			else if (!fs::exists(dst, ec)) fs::copy_file(it->path(), dst, ec);
		}
	}	// the mods' shared files and symbol tables (roadmap 1.1, 1.2): libraries only when the
	// user has none of that name; symbol tables are the program's data, so always the shipped one
	for (const char *d : { "lib", "sym" })
	{
		fs::path src = from / "mods" / d;
		if (!fs::is_directory(src, ec)) continue;
		fs::create_directories(to / "mods" / d, ec);
		for (auto it = fs::directory_iterator(src, ec); !ec && it != fs::directory_iterator(); it.increment(ec))
		{
			if (!it->is_regular_file(ec) || S(it->path().extension()) != ".lua") continue;
			fs::path dst = to / "mods" / d / it->path().filename();
			const std::string name = S(it->path().filename());
			if (std::string(d) == "sym")
			{
				if (!fs::exists(dst, ec) || shipped_hash(S(dst)) != shipped_hash(S(it->path()))) replace(it->path(), dst, "sym/" + name);
			}
			else update(it->path(), dst, "lib/" + name);
		}
	}
}
