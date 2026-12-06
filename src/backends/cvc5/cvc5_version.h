// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The check that Tau runs with the cvc5 release it was compiled against.
// cvc5 keeps the soname libcvc5.so.1 across releases whose Kind numbers
// differ (in 1.3.1 BITVECTOR_NOT is 64, in 1.3.2 it is another kind), so the
// dynamic loader accepts another release without a word and every term built
// afterwards has the wrong kind. make_cvc5_term_manager (cvc5_version.cpp)
// compares the version the library reports with the one of the headers and
// stops the program with the message below when they differ.
//
// No cvc5 header here: the comparison is plain text, and its unit test
// (tests/unit/test_cvc5_version.cpp) needs no solver.

#ifndef __IDNI__TAU__BACKENDS__CVC5_VERSION_H__
#define __IDNI__TAU__BACKENDS__CVC5_VERSION_H__

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace idni::tau_lang {

/// The leading "major.minor.patch" of a cvc5 version string, such as "1.3.1"
/// or "1.3.2-dev.12.abcdef0"; nothing when the string does not start with
/// three dot-separated numbers.
inline std::optional<std::array<unsigned, 3>> parse_cvc5_version(
	std::string_view v)
{
	std::array<unsigned, 3> r{};
	size_t i = 0;
	for (size_t k = 0; k < 3; ++k) {
		if (k > 0) {
			if (i >= v.size() || v[i] != '.') return std::nullopt;
			++i;
		}
		const size_t start = i;
		unsigned n = 0;
		while (i < v.size() && v[i] >= '0' && v[i] <= '9') {
			if (i - start >= 6) return std::nullopt;
			n = n * 10 + static_cast<unsigned>(v[i] - '0');
			++i;
		}
		if (i == start) return std::nullopt;
		r[k] = n;
	}
	// "1.3.10" must not read as 1.3.1 followed by text
	if (i < v.size() && v[i] >= '0' && v[i] <= '9') return std::nullopt;
	return r;
}

/**
 * @brief Compare the cvc5 version Tau was built against with the one the
 * loaded library reports.
 * @param built The version of the cvc5 headers, from the cvc5 CMake package.
 * @param loaded What cvc5::Solver::getVersion() returns at run time.
 * @return An empty string when both name the same major.minor.patch;
 * otherwise the error to print, naming both versions and what to do.
 */
inline std::string cvc5_version_mismatch(std::string_view built,
	std::string_view loaded)
{
	const auto b = parse_cvc5_version(built);
	const auto l = parse_cvc5_version(loaded);
	if (b && l && *b == *l) return {};
	const std::string bs(built), ls(loaded);
	return "error: this program was built against cvc5 " + bs
		+ ", but the cvc5 library it loaded reports version "
		+ (ls.empty() ? std::string("(none)") : ls)
		+ ". cvc5 releases number their term kinds differently, so Tau"
		" cannot run with another release: its bitvector terms would be"
		" built with the wrong kinds. Make it load the cvc5 " + bs
		+ " library it was built with (the one installed beside Tau, or"
		" the one of the build's dependency store), or rebuild Tau against"
		" cvc5 " + ls + ". On Linux, `ldd` on the program shows which"
		" libcvc5 it loads; LD_LIBRARY_PATH or a system cvc5 can take the"
		" place of the right one.";
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BACKENDS__CVC5_VERSION_H__
