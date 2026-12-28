// file_dialog.h - the system's own Open and Save windows, on Windows, macOS and Linux
// (SDL2 has none). The choice comes back through poll(), so the program keeps drawing
// where the window belongs to another process. Android has its own way (NBAJamActivity).
#pragma once
#include <future>
#include <string>

class file_dialog
{
public:
	enum class answer { waiting, chosen, cancelled, unavailable };   // unavailable: this system has no such window
	// ext: without the dot
	void open(const std::string &title, const std::string &what, const std::string &ext);
	void save(const std::string &title, const std::string &what, const std::string &ext, const std::string &name);
	bool active() const { return m_job.valid(); }
	answer poll(std::string &path);          // path: UTF-8, when chosen
private:
	struct outcome { answer a = answer::cancelled; std::string path; };
	static outcome run(bool saving, const std::string &title, const std::string &what, const std::string &ext, const std::string &name);
	void start(bool saving, const std::string &title, const std::string &what, const std::string &ext, const std::string &name);
	std::future<outcome> m_job;
};
