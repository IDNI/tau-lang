// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The operators of int[n] written with those of bv[n]
// (heuristics/bv_lowering.h), against integers computed here: every operator
// is built once over two variables, so by its lowered shape, and once over
// two constants, so by folding, for every pair of values of the widths up to
// 4. The expected values are plain integers, never Tau's.

#include "test_init.h"
#include "test_tau_helpers.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "boolean_algebras/bv/bv_ba.h"

namespace {

using tau_t = tree<node_t>;
using terms = bv_lowering_detail::terms<node_t>;
using descriptor = ba_descriptor<bv, node_t>;

/// The value of the type of @p n bits congruent to @p v modulo 2^n.
int64_t wrap(int64_t v, size_t n, bool is_signed = true) {
	const int64_t size = int64_t{ 1 } << n;
	v = ((v % size) + size) % size;
	return is_signed && v >= size / 2 ? v - size : v;
}

tref constant(int64_t v, size_t type) {
	const size_t n = terms::width(type);
	const int64_t u = wrap(v, n, false);
	std::string bits;
	for (size_t i = n; i-- > 0; ) bits += (u >> i) & 1 ? '1' : '0';
	return descriptor::modular_constant(type, bits);
}

/// The number the constant term @p t denotes in its type.
std::optional<int64_t> number(tref t) {
	const size_t type = terms::type_of(t);
	auto bits = descriptor::modular_bits(type, t);
	if (!bits) return std::nullopt;
	int64_t u = 0;
	for (char c : *bits) u = 2 * u + (c == '1');
	return wrap(u, bits->size(), is_int_type_family<node_t>(type));
}

/// The truth of the closed formula @p fm. The construction leaves some of
/// them to the normalizer, such as the complement of a constant equal to 0.
std::optional<bool> truth(tref fm) {
	auto known = [](tref f) -> std::optional<bool> {
		const auto& t = tau_t::get(f);
		if (t.equals_T()) return true;
		if (t.equals_F()) return false;
		return std::nullopt;
	};
	if (auto b = known(fm)) return b;
	auto r = normalize_non_temp<node_t>(fm);
	return r.has_value() && r.value() ? known(r.value()) : std::nullopt;
}

/// Whether the closed term @p t is the number @p want in its type.
bool is_number(tref t, int64_t want) {
	if (auto v = number(t)) return *v == want;
	return truth(tau_t::build_bf_eq(t, constant(want, terms::type_of(t))))
		== true;
}

/// @p t with the variables @p x and @p y replaced by @p a and @p b.
tref at(tref t, tref x, tref a, tref y, tref b) {
	subtree_map<node_t, tref> values{ { x, a }, { y, b } };
	return tau_t::reget(rewriter::replace<node_t>(t, values));
}

struct operation {
	size_t nt;
	std::function<int64_t(int64_t, int64_t)> value;
	/// Whether the pair of operands is asked.
	std::function<bool(int64_t, int64_t)> asked;
};

const std::vector<operation>& operations() {
	auto all = [](int64_t, int64_t) { return true; };
	auto count = [](int64_t, int64_t b) { return b >= 0; };
	static const std::vector<operation> ops{
		{ tau_t::bf_min, [](int64_t a, int64_t b) {
			return a < b ? a : b; }, all },
		{ tau_t::bf_max, [](int64_t a, int64_t b) {
			return a > b ? a : b; }, all },
		// C++ rounds toward zero, as `/` does; a zero divisor has the value
		// of bvsdiv and bvsrem
		{ tau_t::bf_div, [](int64_t a, int64_t b) {
			return b ? a / b : a < 0 ? 1 : -1; }, all },
		{ tau_t::bf_mod, [](int64_t a, int64_t b) {
			return b ? a % b : a; }, all },
		{ tau_t::bf_shr, [](int64_t a, int64_t b) {
			return a >> b; }, count },
	};
	return ops;
}

/// Whether some operator of @p t has a signed operand its value depends on.
bool holds_signed_operator(tref t) {
	return tau_t::get(t).find_top([](tref x) {
		return bv_lowering_detail::reads_sign<node_t>(tau_t::get(x));
	}) != nullptr;
}

/// The operator @p nt over @p a and @p b as it is written, not lowered.
tref written(size_t nt, tref a, tref b, size_t type) {
	use_hooks_guard<node_t> hooks_off(false);
	return terms::op(nt, { a, b }, type, false);
}

tref written_comparison(size_t nt, tref a, tref b) {
	use_hooks_guard<node_t> hooks_off(false);
	return tau_t::get(tau_t::wff,
		tau_t::get(static_cast<node_t::type>(nt), a, b));
}

} // namespace

TEST_SUITE("configuration") {

	TEST_CASE("bdd_init") { bdd_init<Bool>(); }
}

TEST_SUITE("signed operators over unsigned operands") {

	TEST_CASE("operators") {
		for (size_t n = 1; n <= 4; ++n) {
			const size_t type = int_type_id<node_t>(n);
			tref x = tau_t::build_bf_variable("x", type);
			tref y = tau_t::build_bf_variable("y", type);
			const int64_t half = int64_t{ 1 } << (n - 1);
			for (const auto& o : operations()) {
				tref symbolic = tau_t::reget(written(o.nt, x, y, type));
				CHECK_FALSE( holds_signed_operator(symbolic) );
				CHECK( terms::type_of(symbolic) == type );
				for (int64_t a = -half; a < half; ++a)
					for (int64_t b = -half; b < half; ++b) {
						if (!o.asked(a, b)) continue;
						tref ca = constant(a, type), cb = constant(b, type);
						const int64_t want = wrap(o.value(a, b), n);
						CAPTURE(n);
						CAPTURE(o.nt);
						CAPTURE(a);
						CAPTURE(b);
						CHECK( is_number(at(symbolic, x, ca, y, cb), want) );
						CHECK( is_number(tau_t::reget(written(o.nt, ca, cb,
							type)), want) );
						// a written second operand has shapes of its own
						tref half_way = tau_t::reget(
							written(o.nt, x, cb, type));
						CHECK( is_number(at(half_way, x, ca, y, cb), want) );
					}
			}
		}
	}

	TEST_CASE("comparisons") {
		using rel = std::function<bool(int64_t, int64_t)>;
		const std::vector<std::pair<size_t, rel>> relations{
			{ tau_t::bf_lt, [](int64_t a, int64_t b) { return a < b; } },
			{ tau_t::bf_nlt, [](int64_t a, int64_t b) { return a >= b; } },
			{ tau_t::bf_lteq, [](int64_t a, int64_t b) { return a <= b; } },
			{ tau_t::bf_nlteq, [](int64_t a, int64_t b) { return a > b; } },
			{ tau_t::bf_gt, [](int64_t a, int64_t b) { return a > b; } },
			{ tau_t::bf_ngt, [](int64_t a, int64_t b) { return a <= b; } },
			{ tau_t::bf_gteq, [](int64_t a, int64_t b) { return a >= b; } },
			{ tau_t::bf_ngteq, [](int64_t a, int64_t b) { return a < b; } },
		};
		for (size_t n = 1; n <= 4; ++n) {
			const size_t type = int_type_id<node_t>(n);
			tref x = tau_t::build_bf_variable("x", type);
			tref y = tau_t::build_bf_variable("y", type);
			const int64_t half = int64_t{ 1 } << (n - 1);
			for (const auto& [nt, holds] : relations) {
				tref symbolic = tau_t::reget(written_comparison(nt, x, y));
				CHECK_FALSE( holds_signed_operator(symbolic) );
				for (int64_t a = -half; a < half; ++a)
					for (int64_t b = -half; b < half; ++b) {
						tref ca = constant(a, type), cb = constant(b, type);
						tref got = at(symbolic, x, ca, y, cb);
						// two numbers are compared at once
						const auto& folded = tau_t::get(tau_t::reget(
							written_comparison(nt, ca, cb)));
						CAPTURE(n);
						CAPTURE(nt);
						CAPTURE(a);
						CAPTURE(b);
						CHECK( truth(got) == holds(a, b) );
						CHECK( (holds(a, b) ? folded.equals_T()
							: folded.equals_F()) );
					}
			}
		}
	}

	TEST_CASE("casts keep the number in a wider type, the bits in another") {
		for (size_t n = 1; n <= 4; ++n)
			for (size_t w = 1; w <= 6; ++w)
				for (bool to_signed : { true, false }) {
					const size_t type = int_type_id<node_t>(n);
					const size_t target = to_signed ? int_type_id<node_t>(w)
						: bv_type_id<node_t>(w);
					tref x = tau_t::build_bf_variable("x", type);
					tref y = tau_t::build_bf_variable("y", type);
					tref c = build_bf_cast<node_t>(x, target);
					CHECK_FALSE( holds_signed_operator(c) );
					const int64_t half = int64_t{ 1 } << (n - 1);
					for (int64_t a = -half; a < half; ++a) {
						tref ca = constant(a, type);
						CAPTURE(n);
						CAPTURE(w);
						CAPTURE(a);
						const int64_t want = wrap(a, w, to_signed);
						CHECK( number(at(c, x, ca, y, ca)) == want );
						CHECK( number(build_bf_cast<node_t>(ca, target))
							== want );
					}
				}
	}

	TEST_CASE("a cast there and back is the term") {
		const size_t i4 = int_type_id<node_t>(4), b4 = bv_type_id<node_t>(4);
		tref x = tau_t::build_bf_variable("x", i4);
		tref y = tau_t::build_bf_variable("y", b4);
		CHECK( build_bf_cast<node_t>(build_bf_cast<node_t>(x, b4), i4) == x );
		CHECK( build_bf_cast<node_t>(build_bf_cast<node_t>(y, i4), b4) == y );
	}
}

TEST_SUITE("lowering and its inverse") {

	TEST_CASE("a lowered tree is a fixed point") {
		for (const char* text : { "x:int[4] < y:int[4]",
			"min(x:int[4], y:int[4]) = {-3}:int[4]",
			"x:int[4] / y:int[4] = x % y", "x:int[4] >> {2} = y:int[4]",
			"(int[8]) x:int[4] = y:int[8]", "abs(x:int[4]) = neg(y:int[4])",
			"x:int[4] <= y:int[4] <= z:int[4]" })
		{
			tref fm = parse_wff_or_fail(text);
			REQUIRE( fm != nullptr );
			CAPTURE(text);
			CHECK_FALSE( holds_signed_operator(fm) );
			auto again = lower_bv_readings<node_t>(fm);
			REQUIRE( again.has_value() );
			CHECK( again.value() == fm );
			CHECK( tau_t::reget(fm) == fm );
			// typing a typed tree again leaves it as it is
			CHECK( tau_t::reget(infer_ba_types<node_t>(fm).first) == fm );
		}
	}

	TEST_CASE("raising gives back what was written") {
		// What is raised need not be the term that was lowered (x % -2 and
		// x % 2 are lowered alike), but it says the same.
		auto reads_back = [](tref lowered) {
			return tau_t::reget(raise_bv_readings<node_t>(lowered))
				== lowered; };
		for (size_t n = 2; n <= 5; ++n) {
			const size_t type = int_type_id<node_t>(n);
			tref x = tau_t::build_bf_variable("x", type);
			tref y = tau_t::build_bf_variable("y", type);
			for (const auto& o : operations()) {
				if (o.nt == tau_t::bf_shr) continue; // its amount is a bv
				tref w = written(o.nt, x, y, type);
				CAPTURE(n);
				CAPTURE(o.nt);
				CHECK( raise_bv_readings<node_t>(tau_t::reget(w)) == w );
				tref c = written(o.nt, x, constant(-2, type), type);
				CHECK( reads_back(tau_t::reget(c)) );
			}
			tref shift = written(tau_t::bf_shr, x, constant(1, type), type);
			CHECK( raise_bv_readings<node_t>(tau_t::reget(shift)) == shift );
			tref less = written_comparison(tau_t::bf_lt, x, y);
			const tref lowered = tau_t::reget(less);
			CHECK( reads_back(lowered) );
			CHECK( tau_t::get(raise_bv_readings<node_t>(lowered))
				.child_is(tau_t::bf_lt) );
			// an engine can give the arithmetic back without its marks
			using raiser = bv_lowering_detail::raiser<node_t>;
			const tref unmarked = raise_bv_readings<node_t>(
				raiser::plain(lowered));
			CHECK( tau_t::get(unmarked).child_is(tau_t::bf_lt) );
			CHECK( tau_t::reget(unmarked) == lowered );
		}
	}

	TEST_CASE("results print signed operators and numbers") {
		print_read_back_types_scope read_back;
		auto shown = [](const char* text) {
			tref fm = parse_wff_or_fail(text);
			return fm ? tau_t::get(fm).to_str() : std::string();
		};
		CHECK( shown("x:int[4] < {-3}:int[4]") == "x < { -3 }:int[4]" );
		CHECK( shown("x:int[4] = {-1}:int[4]").ends_with(
			" = { -1 }:int[4]") );
		CHECK( shown("(bv[4]) x:int[4] < {5}:bv[4]")
			== "(bv[4]) x:int[4] < { 5 }:bv[4]" );
	}
}

TEST_SUITE("refusals") {

	auto refused = [](const char* text) {
		auto r = tau_t::get(std::string(text), [] {
			typename tau_t::get_options o;
			o.parse.start = tau_t::wff;
			return o;
		}());
		return !r.has_value() || r.value() == nullptr;
	};

	TEST_CASE("a bare 1, a signed amount, abs of an unsigned value") {
		CHECK( refused("x:int[4] = 1") );
		CHECK( refused("x:int[4] >> y:int[4] = 0") );
		CHECK( refused("abs(x:bv[4]) = 0") );
		CHECK( refused("x:int[4] < y:bv[4]") );
		CHECK_FALSE( refused("x:int[4] >> y:bv[4] = 0") );
		CHECK_FALSE( refused("x:bv[4] = 1") );
	}
}
