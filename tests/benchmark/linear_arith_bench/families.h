// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// What a family hands the harness: closed formulas, each with the answer of
// the family's closed form, and for --validate the closed form's answer beside
// its reference model's, a brute force over plain integers that follows the
// same unrolling. A family reads its knob values from the grid, which holds
// what the command line gave and otherwise the tier's defaults.

#ifndef __IDNI__TAU__LINEAR_ARITH_BENCH__FAMILIES_H__
#define __IDNI__TAU__LINEAR_ARITH_BENCH__FAMILIES_H__

#include "common/program.h"

#include <algorithm>
#include <map>
#include <string>
#include <vector>

namespace la_bench {

enum class tier { tiny, small };

struct instance {
	bench::reading reading;
	std::string knobs;     // `name=value` pairs joined by `;`
	unsigned width;
	unsigned steps;        // the horizon T: steps 0..T
	char expected;         // 'T' or 'F'
	std::string formula;
};

/// One point of the grid as --validate sees it; the width plays no part.
struct validation {
	bench::reading reading;
	std::string knobs;
	unsigned steps;
	char closed_form;
	char reference;
};

struct grid {
	tier level = tier::tiny;
	std::vector<bench::reading> readings{ bench::reading::R,
		bench::reading::S, bench::reading::V };
	/// `width` and `steps` from --widths and --steps, the rest from --knob.
	std::map<std::string, std::vector<unsigned>> given;

	std::vector<unsigned> values(const std::string& knob,
		const std::vector<unsigned>& tiny,
		const std::vector<unsigned>& small) const
	{
		if (auto it = given.find(knob); it != given.end()) return it->second;
		return level == tier::tiny ? tiny : small;
	}
	bool wants(bench::reading r) const {
		return std::ranges::count(readings, r) > 0;
	}
};

/// Family A2, reservoir chain; knobs `k` (tanks) and `m` (the weak tank,
/// 0 for none).
std::vector<instance> family_a2(const grid& g);
std::vector<validation> validate_a2(const grid& g);

} // namespace la_bench

#endif // __IDNI__TAU__LINEAR_ARITH_BENCH__FAMILIES_H__
