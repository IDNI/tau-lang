// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The check that Tau runs with the cvc5 release it was compiled against.
// cvc5 keeps the soname libcvc5.so.1 across releases whose Kind numbers
// differ, so the dynamic loader accepts another release without a word and
// terms built afterwards can get the wrong kind: a Tau built against 1.3.1
// that loads 1.3.2 aborts on bitvector terms with "invalid kind
// 'BITVECTOR_OR'".
//
// The check runs while static objects are initialised, so it stops every
// use of a program linked with cvc5 (also --version, and the import of the
// Python module), not only bitvector commands: such an installation is
// broken, and a stop at once names the cause. make_cvc5_term_manager (cvc5_version.cpp)
// compares the version the library reports with the one of the headers and
// stops the program with the message below when they differ.
//
// No cvc5 header here: the comparison is plain text, and its unit test
// (tests/unit/test_cvc5_version.cpp) needs no solver.

#ifndef __IDNI__TAU__BACKENDS__CVC5_VERSION_H__
#define __IDNI__TAU__BACKENDS__CVC5_VERSION_H__

#include <array>
#include <charconv>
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
	for (size_t i = 0; i < r.size(); ++i) {
		if (v.empty() || (i && v.front() != '.')) return std::nullopt;
		if (i) v.remove_prefix(1);
		// Read at most one digit beyond the six allowed per component.
		const auto part = v.substr(0, 7);
		const auto [end, ec] = std::from_chars(part.data(),
			part.data() + part.size(), r[i]);
		if (ec != std::errc{} || end - part.data() > 6) return std::nullopt;
		v.remove_prefix(static_cast<size_t>(end - part.data()));
	}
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
	const std::string bs(built);
	const std::string ls = loaded.empty() ? "(none)" : std::string(loaded);
	return "error: this program was built against cvc5 " + bs
		+ ", but the cvc5 library it loaded reports version " + ls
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
