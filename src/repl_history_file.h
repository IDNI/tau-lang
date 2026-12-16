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
/// beside it, so a failed read or write leaves it as it was. A symbolic link
/// is followed, so the file it points to is the one rewritten and the link
/// stays, and the file keeps its permissions. Returns whether the file was
/// rewritten; a missing file, or one within the limit, is left alone.
inline bool trim_history_file(const std::string& history_path,
	size_t max_entries)
{
	namespace fs = std::filesystem;
	std::error_code ec;
	if (!fs::is_regular_file(history_path, ec)) return false;
	const fs::path target = fs::canonical(history_path, ec);
	if (ec) return false;
	const std::string path = target.string();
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
		// a read error ends the loop like end of file: do not rewrite
		// the history from a partial read
		if (in.bad()) return false;
	}
	if (total <= max_entries) return false;
	const auto perms = fs::status(target, ec).permissions();
	if (ec) return false;
	// never overwrite a file that is already there
	std::string tmp = path + ".tmp";
	for (size_t n = 1; fs::exists(tmp, ec) || ec; ++n) {
		if (n > 100) return false;
		ec.clear();
		tmp = path + ".tmp" + std::to_string(n);
	}
	{
		std::ofstream out(tmp, std::ios::trunc);
		if (!out) return false;
		// the history can hold secrets: restrict before writing
		fs::permissions(tmp, perms, ec);
		for (const auto& l : kept) out << l << '\n';
		// flush and close here: the buffered tail is written now, and
		// a failure of that write must be seen before the rename
		out.close();
		if (!out || ec) {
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
