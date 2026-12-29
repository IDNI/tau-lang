// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "repl_history_file.h"
#include "utility/repl_history.h"

#include <fstream>
#include <random>
#include <string>
#include <vector>

using namespace idni::tau_lang;

namespace {

// A fresh directory under the platform temp directory, removed at exit.
std::filesystem::path scratch_dir() {
	namespace fs = std::filesystem;
	static std::mt19937_64 rng{ std::random_device{}() };
	struct cleanup {
		std::vector<fs::path> dirs;
		~cleanup() { std::error_code ec; for (auto& d : dirs) fs::remove_all(d, ec); }
	};
	static cleanup made;
	fs::path dir;
	do dir = fs::temp_directory_path() / ("tau_test_history_" + std::to_string(rng()));
	while (!fs::create_directory(dir));
	made.dirs.push_back(dir);
	return dir;
}

void write_lines(const std::filesystem::path& p, size_t from, size_t to) {
	std::ofstream out(p, std::ios::app);
	for (size_t i = from; i < to; ++i) out << "entry " << i << '\n';
}

std::vector<std::string> read_lines(const std::filesystem::path& p) {
	std::vector<std::string> lines;
	std::ifstream in(p);
	for (std::string l; std::getline(in, l); ) lines.push_back(l);
	return lines;
}

} // namespace

TEST_SUITE("repl history file") {

	TEST_CASE("a file over the limit keeps its newest entries") {
		const auto p = scratch_dir() / ".tau_history";
		write_lines(p, 0, 1500);
		CHECK( trim_history_file(p.string(), 1000) );
		const auto lines = read_lines(p);
		REQUIRE( lines.size() == 1000 );
		CHECK( lines.front() == "entry 500" );
		CHECK( lines.back() == "entry 1499" );
		CHECK_FALSE( std::filesystem::exists(p.string() + ".tmp") );
		idni::repl_history h({ .file = p.string() });
		CHECK( h.size() == 1000 );
	}

	TEST_CASE("a symbolic link to the history is kept and its target trimmed") {
		namespace fs = std::filesystem;
		const auto dir = scratch_dir();
		const auto real = dir / "real_history";
		const auto link = dir / ".tau_history";
		write_lines(real, 0, 1500);
		std::error_code ec;
		fs::create_symlink(real, link, ec);
		if (ec) return; // symbolic links are not available here
		CHECK( trim_history_file(link.string(), 1000) );
		CHECK( fs::is_symlink(link) );
		const auto lines = read_lines(real);
		REQUIRE( lines.size() == 1000 );
		CHECK( lines.front() == "entry 500" );
		CHECK( lines.back() == "entry 1499" );
	}

	TEST_CASE("the permissions of the history file are kept") {
		namespace fs = std::filesystem;
		const auto p = scratch_dir() / ".tau_history";
		write_lines(p, 0, 1500);
		const auto owner_only = fs::perms::owner_read | fs::perms::owner_write;
		fs::permissions(p, owner_only, fs::perm_options::replace);
		// Windows holds no more of them than whether a file can be written
		const auto before = fs::status(p).permissions();
#ifndef _WIN32
		REQUIRE( before == owner_only );
#endif
		CHECK( trim_history_file(p.string(), 1000) );
		CHECK( fs::status(p).permissions() == before );
	}

	TEST_CASE("an existing temporary file is not overwritten") {
		const auto p = scratch_dir() / ".tau_history";
		write_lines(p, 0, 1500);
		const auto tmp = p.string() + ".tmp";
		{ std::ofstream out(tmp); out << "unrelated\n"; }
		CHECK( trim_history_file(p.string(), 1000) );
		const auto other = read_lines(tmp);
		REQUIRE( other.size() == 1 );
		CHECK( other.front() == "unrelated" );
		CHECK( read_lines(p).size() == 1000 );
	}

	TEST_CASE("a file within the limit is left alone") {
		const auto p = scratch_dir() / ".tau_history";
		write_lines(p, 0, 10);
		{ std::ofstream out(p, std::ios::app); out << '\n'; }
		const auto before = std::filesystem::file_size(p);
		CHECK_FALSE( trim_history_file(p.string(), 10) );
		CHECK( std::filesystem::file_size(p) == before );
	}

	TEST_CASE("a missing file is not created") {
		const auto p = scratch_dir() / ".tau_history";
		CHECK_FALSE( trim_history_file(p.string(), 1000) );
		CHECK_FALSE( std::filesystem::exists(p) );
	}

	TEST_CASE("a history with no file path reads and writes nothing") {
		const auto dir = scratch_dir();
		const auto cwd = std::filesystem::current_path();
		std::filesystem::current_path(dir);
		{
			idni::repl_history h({ .file = "" });
			CHECK( h.empty() );
			h.store("sat T.");
			CHECK( h.size() == 1 );
		}
		std::filesystem::current_path(cwd);
		CHECK( std::filesystem::is_empty(dir) );
	}
}
