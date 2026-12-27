// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// What a family hands the harness: closed formulas, each with its expected
// answer, and for --validate its closed form's answer beside its reference
// model's, a brute force over plain integers that follows the same unrolling.
// The expected answer is the closed form's where the family has an exact one,
// else the reference model's. A family reads its knob values from the grid,
// which holds what the command line gave and otherwise the tier's defaults.
// A family with a parameter also gives parametric instances: one constant
// left free, the formula open in it, and the expected answer a condition on
// it over the values where the family's widths keep every sum from wrapping.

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
	char expected;         // 'T' or 'F'; '-' when parametric
	std::string formula;
	/// A parametric instance's free constant, empty for a closed one. It
	/// ranges over 0..top, which `range` states, empty for every value of
	/// its type; the formula holds exactly where `condition` does.
	std::string parameter{};
	unsigned long long top = 0;
	std::string range{};
	std::string condition{};
};

/// One point of the grid as --validate sees it; the width plays no part.
/// `claim` is the closed form's answer, `?` where it decides nothing. A
/// `shape` claim is an expected tendency, not a closed form: where it differs
/// from the reference model that is reported, not failed. For a parametric
/// instance, one value of its parameter, in `knobs`: `claim` is the
/// condition there, `tabulated` when the reference model gave it.
struct validation {
	bench::reading reading;
	std::string knobs;
	unsigned steps;
	char claim;
	char reference;
	bool shape = false;
	bool tabulated = false;
};

struct grid {
	tier level = tier::tiny;
	/// The parametric instances instead of the closed ones.
	bool parametric = false;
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

/// Family A1, thermostat; knobs `k` (rooms) and `edge` (the threshold the
/// R and S points sit at); parameter `hi`, the band's upper bound.
std::vector<instance> family_a1(const grid& g);
std::vector<validation> validate_a1(const grid& g);

/// Family A2, reservoir chain; knobs `k` (tanks) and `m` (the weak tank,
/// 0 for none); parameter `W`, the inflow's bound.
std::vector<instance> family_a2(const grid& g);
std::vector<validation> validate_a2(const grid& g);

/// Family A3, pursuit; knobs `k` (coordinates) and `metric` (0 the maximum
/// distance per coordinate, 1 the L1 distance for k = 2); parameter `D`,
/// the distance bound.
std::vector<instance> family_a3(const grid& g);
std::vector<validation> validate_a3(const grid& g);

/// Family B1, deadline scheduler; knobs `k` (clients), `d` (deadline) and
/// `R` (the request clamp); parameter `C`, the capacity.
std::vector<instance> family_b1(const grid& g);
std::vector<validation> validate_b1(const grid& g);

/// Family B2, inventory with lead time; knob `L` (the lead time);
/// parameter `Cap`, the stock's capacity.
std::vector<instance> family_b2(const grid& g);
std::vector<validation> validate_b2(const grid& g);

/// Family C1, sequence windows; knobs `k` (packets per step) and `state`
/// (1 for a receiver that keeps its expected number); parameter `W`, the
/// window. The width is a knob.
std::vector<instance> family_c1(const grid& g);
std::vector<validation> validate_c1(const grid& g);

/// Family D1, signal processing; knobs `sub` (1 to 5 for the sub-families
/// a to e), `D` (window or lag), `N` (CIC stages), `b` (input bits) and `k`
/// (the smoothing shift).
std::vector<instance> family_d1(const grid& g);
std::vector<validation> validate_d1(const grid& g);

/// Family D2, mixed bitwise and arithmetic expressions; knobs `m` (inputs),
/// `terms` (random terms), `coef` (0 small coefficients, 1 up to 2^(n-1))
/// and `seed`. The width is the one an identity is built for.
std::vector<instance> family_d2(const grid& g);
std::vector<validation> validate_d2(const grid& g);

/// Family M0, ledger core; knobs `k` (accounts) and `m` (transactions per
/// block).
std::vector<instance> family_m0(const grid& g);
std::vector<validation> validate_m0(const grid& g);

/// Family M1, spending caps; knobs `vest` (0 the window limit, 1 vesting),
/// `k` (accounts), `d` (window), `D` (deadline), `R` (the request clamp) and
/// `cliff` (the vesting cliff); parameter `L`, the window limit.
std::vector<instance> family_m1(const grid& g);
std::vector<validation> validate_m1(const grid& g);

/// Family M2, multisig quorum; knobs `k` (signers), `f` (byzantine
/// signers), `weights` (0 unit, 1 random), `seed` and `acc` (1 for
/// approvals that accumulate over the blocks, execution final); parameter
/// `q`, the quorum.
std::vector<instance> family_m2(const grid& g);
std::vector<validation> validate_m2(const grid& g);

/// Family M4, batch auction; knobs `k` (orders per side), `Q` (the
/// quantity clamp) and `carry` (1 for slots that keep an order while it is
/// open).
std::vector<instance> family_m4(const grid& g);
std::vector<validation> validate_m4(const grid& g);

} // namespace la_bench

#endif // __IDNI__TAU__LINEAR_ARITH_BENCH__FAMILIES_H__
