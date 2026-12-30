// chat.h - the text of the online chat (roadmap N6): what a message may hold, and the word
// filter. The transport is in netplay (packet 'T'), the lobby panel in ui/screens, the lines
// over the game in main.cpp.
#pragma once
#include <cctype>
#include <cstring>
#include <string>
#include <vector>

namespace chat
{
constexpr size_t MAX_LEN = 100;

// printable ASCII, single spaces, none at the ends, at most MAX_LEN: whatever another computer
// sends is shown as plain text in one style
inline std::string clean(const std::string &s)
{
	std::string o;
	for (unsigned char c : s)
	{
		if (c == '\t' || c == '\n' || c == '\r') c = ' ';
		if (c < 32 || c > 126) continue;
		if (c == ' ' && (o.empty() || o.back() == ' ')) continue;
		if (o.size() >= MAX_LEN) break;
		o.push_back(char(c));
	}
	while (!o.empty() && o.back() == ' ') o.pop_back();
	return o;
}

// rude words as ****. A short English list: some anywhere in a word, most only at its start,
// so that ordinary words and names which happen to contain one stay as they are
inline std::string masked(std::string s)
{
	enum where { anywhere, start, whole };
	static const struct { const char *w; where at; } bad[] = {
		{ "fuck", anywhere }, { "nigger", anywhere }, { "nigga", anywhere }, { "faggot", anywhere }, { "asshole", anywhere },
		{ "shit", start }, { "bitch", start }, { "cunt", start }, { "bastard", start }, { "whore", start }, { "slut", start },
		{ "twat", start }, { "wank", start }, { "retard", start }, { "fag", whole }, { "fags", whole } };
	std::string low = s;
	for (char &c : low) c = char(std::tolower((unsigned char)c));
	auto letter = [&](size_t i) { return i < low.size() && std::isalpha((unsigned char)low[i]); };
	for (auto &b : bad)
	{
		const size_t n = std::strlen(b.w);
		for (size_t at = low.find(b.w); at != std::string::npos; at = low.find(b.w, at + 1))
		{
			if (b.at != anywhere && at && letter(at - 1)) continue;
			if (b.at == whole && letter(at + n)) continue;
			for (size_t k = 0; k < n; k++) s[at + k] = '*';
		}
	}
	return s;
}

// lines of at most `cols` characters, broken at spaces where there are any
inline std::vector<std::string> wrap(std::string s, size_t cols)
{
	std::vector<std::string> out;
	if (cols < 4) cols = 4;
	while (s.size() > cols)
	{
		size_t cut = s.rfind(' ', cols);
		if (cut == std::string::npos || cut == 0) cut = cols;
		out.push_back(s.substr(0, cut));
		s.erase(0, cut);
		while (!s.empty() && s[0] == ' ') s.erase(0, 1);
	}
	if (!s.empty()) out.push_back(s);
	return out;
}
}
