// file_dialog.cpp - see file_dialog.h
#include "file_dialog.h"
#include <chrono>
#include <vector>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commdlg.h>
#elif !defined(__ANDROID__)
#include <cstdlib>
#include <sys/wait.h>
#include <unistd.h>
#endif

void file_dialog::open(const std::string &title, const std::string &what, const std::string &ext) { start(false, title, what, ext, ""); }
void file_dialog::save(const std::string &title, const std::string &what, const std::string &ext, const std::string &name) { start(true, title, what, ext, name); }

void file_dialog::start(bool saving, const std::string &title, const std::string &what, const std::string &ext, const std::string &name)
{
	if (active()) return;
#ifdef _WIN32
	// owned by the program's window, so on its thread: it runs its own message loop until closed
	std::promise<outcome> p;
	p.set_value(run(saving, title, what, ext, name));
	m_job = p.get_future();
#else
	m_job = std::async(std::launch::async, run, saving, title, what, ext, name);
#endif
}

file_dialog::answer file_dialog::poll(std::string &path)
{
	if (!active()) return answer::cancelled;
	if (m_job.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return answer::waiting;
	const outcome o = m_job.get();
	path = o.path;
	return o.a;
}

#ifdef _WIN32
static std::wstring wide(const std::string &s)
{
	std::wstring w(size_t(MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0)), L'\0');
	MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), int(w.size()));
	return w;
}

file_dialog::outcome file_dialog::run(bool saving, const std::string &title, const std::string &what, const std::string &ext, const std::string &name)
{
	const std::wstring t = wide(title), e = wide(ext), filter = wide(what) + L" (*." + e + L")" + L'\0' + L"*." + e + L'\0' + L'\0';
	std::vector<wchar_t> file(32768, 0);
	const std::wstring n = wide(name);
	std::copy(n.begin(), n.end(), file.begin());
	OPENFILENAMEW o{};
	o.lStructSize = sizeof o;
	o.hwndOwner = GetActiveWindow();
	o.lpstrFilter = filter.c_str();
	o.lpstrFile = file.data();
	o.nMaxFile = DWORD(file.size());
	o.lpstrTitle = t.c_str();
	o.lpstrDefExt = e.c_str();
	o.Flags = OFN_NOCHANGEDIR | OFN_HIDEREADONLY | (saving ? OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST : OFN_FILEMUSTEXIST);
	if (!(saving ? GetSaveFileNameW(&o) : GetOpenFileNameW(&o)))
		return { CommDlgExtendedError() ? answer::unavailable : answer::cancelled, "" };
	const int len = WideCharToMultiByte(CP_UTF8, 0, file.data(), -1, nullptr, 0, nullptr, nullptr);
	std::string out(size_t(len > 0 ? len : 1), '\0');
	WideCharToMultiByte(CP_UTF8, 0, file.data(), -1, out.data(), len, nullptr, nullptr);
	out.resize(out.size() - 1);
	return { answer::chosen, out };
}
#elif defined(__ANDROID__)
file_dialog::outcome file_dialog::run(bool, const std::string &, const std::string &, const std::string &, const std::string &) { return { answer::unavailable, "" }; }
#else
// Runs a program without a shell (a file name is only ever an argument) and takes its first
// line of output. 127: it is not installed.
static int run_program(const std::vector<std::string> &args, std::string &line)
{
	std::vector<char *> av;
	for (const std::string &a : args) av.push_back(const_cast<char *>(a.c_str()));
	av.push_back(nullptr);
	int fd[2];
	if (pipe(fd) != 0) return 127;
	const pid_t pid = fork();
	if (pid < 0) { close(fd[0]); close(fd[1]); return 127; }
	if (pid == 0)
	{
		dup2(fd[1], 1);
		close(fd[0]); close(fd[1]);
		execvp(av[0], av.data());
		_exit(127);
	}
	close(fd[1]);
	line.clear();
	char b[512];
	for (ssize_t n; (n = read(fd[0], b, sizeof b)) > 0;) line.append(b, size_t(n));
	close(fd[0]);
	int st = 0;
	waitpid(pid, &st, 0);
	line = line.substr(0, line.find('\n'));
	return WIFEXITED(st) ? WEXITSTATUS(st) : 126;
}

file_dialog::outcome file_dialog::run(bool saving, const std::string &title, const std::string &what, const std::string &ext, const std::string &name)
{
	std::string path;
	int rc = 127;
#ifdef __APPLE__
	(void)what;
	if (saving) rc = run_program({ "osascript", "-e", "on run a", "-e", "POSIX path of (choose file name with prompt (item 1 of a) default name (item 2 of a))", "-e", "end run", title, name }, path);
	else rc = run_program({ "osascript", "-e", "on run a", "-e", "POSIX path of (choose file with prompt (item 1 of a))", "-e", "end run", title }, path);
#else
	const std::string pattern = "*." + ext;
	if (saving) rc = run_program({ "zenity", "--file-selection", "--save", "--confirm-overwrite", "--title=" + title, "--filename=" + name, "--file-filter=" + what + " | " + pattern }, path);
	else rc = run_program({ "zenity", "--file-selection", "--title=" + title, "--file-filter=" + what + " | " + pattern }, path);
	if (rc == 127)
	{
		const char *home = getenv("HOME");
		const std::string dir = home ? home : "/";
		rc = run_program({ "kdialog", "--title", title, saving ? "--getsavefilename" : "--getopenfilename", saving ? dir + "/" + name : dir, pattern + " | " + what }, path);
	}
#endif
	if (rc == 127) return { answer::unavailable, "" };
	if (rc != 0 || path.empty()) return { answer::cancelled, "" };
	if (saving && (path.size() <= ext.size() || path.substr(path.size() - ext.size() - 1) != "." + ext)) path += "." + ext;
	return { answer::chosen, path };
}
#endif
