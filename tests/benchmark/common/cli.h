// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The command line and the CSV words both benchmarks share. A parser of a
// value throws std::invalid_argument naming the flag; a main turns that into
// usage::fail, so every bad command line ends the same way.

#ifndef __IDNI__TAU__BENCHMARK__COMMON__CLI_H__
#define __IDNI__TAU__BENCHMARK__COMMON__CLI_H__

#include "runner.h"

#include <cstdlib>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace bench {

struct knob {
	std::string name;
	std::string meaning;
};

/// A benchmark's help: its name, its options text and the knobs of its
/// families, any type with `id` and `knobs`.
template <typename Family>
struct usage {
	const char* program;
	const char* options;
	const std::vector<Family>& families;

	void print(std::ostream& os) const {
		os << options;
		for (const Family& f : families) {
			os << "Family " << f.id << " knobs:";
			const char* sep = " ";
			for (const knob& k : f.knobs) {
				os << sep << k.name << " (" << k.meaning << ')';
				sep = ", ";
			}
			os << '\n';
		}
	}
	/// The message and the help on stderr, then exit code 2.
	[[noreturn]] void fail(const std::string& msg) const {
		std::cerr << program << ": " << msg << "\n\n";
		print(std::cerr);
		std::exit(2);
	}
};

unsigned to_unsigned(const std::string& s, const std::string& flag);
double to_seconds(const std::string& s, const std::string& flag);
/// The items of a comma-separated list; throws on an empty one.
std::vector<std::string> to_items(const std::string& s,
	const std::string& flag);
std::vector<unsigned> to_list(const std::string& s, const std::string& flag);

/// The families named in `list`, every family for an empty one.
template <typename Family>
std::vector<const Family*> select_families(const std::string& list,
	const std::vector<Family>& families)
{
	std::vector<const Family*> out;
	if (list.empty()) {
		for (const Family& f : families) out.push_back(&f);
		return out;
	}
	for (const std::string& id : to_items(list, "--family")) {
		const Family* found = nullptr;
		for (const Family& f : families) if (id == f.id) found = &f;
		if (!found) throw std::invalid_argument(
			"unknown family '" + id + "'");
		out.push_back(found);
	}
	return out;
}

/// Throws unless each given knob but `width` and `steps` belongs to some
/// selected family.
template <typename Family>
void check_knobs(const std::map<std::string, std::vector<unsigned>>& given,
	const std::vector<const Family*>& selected)
{
	for (const auto& [name, values] : given) {
		if (name == "width" || name == "steps") continue;
		bool known = false;
		for (const Family* f : selected)
			for (const knob& k : f->knobs) known |= k.name == name;
		if (!known) throw std::invalid_argument(
			"no selected family has the knob '" + name + "'");
	}
}

std::string csv_safe(std::string s);

/// A child's answer, or how it ended without one.
std::string word(const child_run& r);

/// The engine's run judged against `expected`. `oracle` is the solver's word
/// on the same formula, `-` when it was not asked; a T or F there that
/// disagrees makes the row GENERATOR?, and the engine is not judged.
std::string outcome(const std::string& oracle, const child_run& engine,
	char expected);

/// Every value outcome() returns, in the order of a summary line.
inline const char* const outcomes[] = { "correct", "WRONG", "undecided",
	"timeout", "parse-timeout", "out-of-memory", "GENERATOR?", "error" };

} // namespace bench

#endif // __IDNI__TAU__BENCHMARK__COMMON__CLI_H__
