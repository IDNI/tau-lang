// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__REPL_HISTORY_FILE_H__
#define __IDNI__TAU__REPL_HISTORY_FILE_H__

#include <cstddef>
#include <deque>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

namespace idni::tau_lang {

/// The number of entries the REPL history file keeps.
inline constexpr size_t repl_history_max_entries = 1000;

/// Keeps the newest `max_entries` entries of the REPL history file at `path`
/// (one entry per non-empty line, as idni::repl_history writes them) and
/// drops the older ones. The file is rewritten through a temporary file
/// beside it, so a failed write leaves it as it was. Returns whether the file
/// was rewritten; a missing file, or one within the limit, is left alone.
inline bool trim_history_file(const std::string& path, size_t max_entries) {
	namespace fs = std::filesystem;
	std::error_code ec;
	if (!fs::is_regular_file(path, ec)) return false;
	std::deque<std::string> kept;
	size_t total = 0;
	{
		std::ifstream in(path);
		if (!in) return false;
		std::string line;
		while (std::getline(in, line)) {
			if (line.empty()) continue;
			++total;
			kept.push_back(std::move(line));
			if (kept.size() > max_entries) kept.pop_front();
		}
	}
	if (total <= max_entries) return false;
	const std::string tmp = path + ".tmp";
	{
		std::ofstream out(tmp, std::ios::trunc);
		for (const auto& l : kept) out << l << '\n';
		if (!out) {
			out.close();
			fs::remove(tmp, ec);
			return false;
		}
	}
	fs::rename(tmp, path, ec);
	if (ec) {
		fs::remove(tmp, ec);
		return false;
	}
	return true;
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__REPL_HISTORY_FILE_H__
