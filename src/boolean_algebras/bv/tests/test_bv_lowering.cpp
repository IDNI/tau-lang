// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The operators of int[n] written with those of bv[n]
// (heuristics/bv_lowering.h), against integers computed here: every operator
// is built once over two variables, so by its lowered shape, and once over
// two constants, so by folding, for every pair of values of the widths up to
// 4. The expected values are plain integers, never Tau's.

#include "numeric_oracle/lowering.h"

#include <cstdint>
#include <algorithm>
#include <type_traits>
#include <optional>
#include <string>

namespace {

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
		const auto& t = tau::get(f);
		if (t.equals_T()) return true;
		if (t.equals_F()) return false;
		return std::nullopt;
	};
	if (auto b = known(fm)) return b;
	auto r = normalize_non_temp<node_t>(fm);
	return r.has_value() && r.value() ? known(r.value()) : std::nullopt;
}

// A closed term left by the hooks can still normalize to the number.
void check_number(const char* path, tref t, int64_t want) {
	CAPTURE(path);
	if (auto v = number(t)) {
		CHECK( *v == want );
		return;
	}
	INFO(tau::get(t).to_str() << " expected " << want);
	CHECK( truth(tau::build_bf_eq(t, constant(want, terms::type_of(t)))) == true );
}

using integer = int64_t;
template <typename Result>
struct operation {
	size_t nt;
	Result (*value)(integer, integer);
};

constexpr operation<integer> operations[] = {
	{ tau::bf_min, [](integer a, integer b) { return std::min(a, b); } },
	{ tau::bf_max, [](integer a, integer b) { return std::max(a, b); } },
	// Signed division truncates toward zero. At zero use bvsdiv and bvsrem.
	{ tau::bf_div, [](integer a, integer b) { return b ? a / b : a < 0 ? 1 : -1; } },
	{ tau::bf_mod, [](integer a, integer b) { return b ? a % b : a; } },
	{ tau::bf_shr, [](integer a, integer b) { return a >> b; } },
};

/// Whether some operator of @p t has a signed operand its value depends on.
bool holds_signed_operator(tref t) {
	return tau::get(t).find_top([](tref x) {
		return bv_lowering_detail::reads_sign<node_t>(tau::get(x));
	}) != nullptr;
}

/// The operator @p nt over @p a and @p b as it is written, not lowered.
tref written(size_t nt, tref a, tref b, size_t type) {
	return terms::raw(nt, { a, b }, type);
}

tref written_comparison(size_t nt, tref a, tref b) {
	use_hooks_guard<node_t> hooks_off(false);
	return terms::compare(nt, a, b);
}

// Build each symbolic form once. Only a shift requires a nonnegative count.
template <typename Result, size_t N>
void check_pairs(const operation<Result> (&items)[N]) {
	constexpr bool comparison = std::is_same_v<Result, bool>;
	for (size_t n = 1; n <= 4; ++n) {
		const operands vars{ int_type_id<node_t>(n) };
		const int64_t half = int64_t{ 1 } << (n - 1);
		CAPTURE(n);
		for (const auto& item : items) {
			const auto nt = item.nt;
			CAPTURE(nt);
			auto build = [&](tref a, tref b) {
				return tau::reget(comparison ? written_comparison(nt, a, b)
					: written(nt, a, b, vars.type));
			};
			const auto symbolic = build(vars.x, vars.y);
			CHECK_FALSE( holds_signed_operator(symbolic) );
			if constexpr (!comparison) CHECK( terms::type_of(symbolic) == vars.type );
			for (int64_t a = -half; a < half; ++a)
				for (int64_t b = nt == tau::bf_shr ? 0 : -half; b < half; ++b) {
					CAPTURE(a);
					CAPTURE(b);
					const auto ca = constant(a, vars.type), cb = constant(b, vars.type);
					const auto want = item.value(a, b);
					const auto got = vars.at(symbolic, ca, cb);
					if constexpr (comparison) {
						// two numbers are compared at once
						const auto& folded = tau::get(build(ca, cb));
						CHECK( truth(got) == want );
						INFO(folded.to_str() << " expected " << want);
						CHECK( (want ? folded.equals_T() : folded.equals_F()) );
					} else {
						const auto value = wrap(want, n);
						check_number("two variables", got, value);
						check_number("two constants", build(ca, cb), value);
						// a written second operand has shapes of its own
						check_number("constant rhs", vars.at(build(vars.x, cb), ca, cb), value);
					}
				}
		}
	}
}

} // namespace

TEST_SUITE("configuration") {

	TEST_CASE("bdd_init") { bdd_init<Bool>(); }
}

TEST_SUITE("signed operators over unsigned operands") {

	TEST_CASE("operators") { check_pairs(operations); }

	TEST_CASE("comparisons") {
		constexpr operation<bool> relations[] = {
			{ tau::bf_lt, [](integer a, integer b) { return a < b; } },
			{ tau::bf_nlt, [](integer a, integer b) { return a >= b; } },
			{ tau::bf_lteq, [](integer a, integer b) { return a <= b; } },
			{ tau::bf_nlteq, [](integer a, integer b) { return a > b; } },
			{ tau::bf_gt, [](integer a, integer b) { return a > b; } },
			{ tau::bf_ngt, [](integer a, integer b) { return a <= b; } },
			{ tau::bf_gteq, [](integer a, integer b) { return a >= b; } },
			{ tau::bf_ngteq, [](integer a, integer b) { return a < b; } },
		};
		check_pairs(relations);
	}

	TEST_CASE("casts keep the number in a wider type, the bits in another") {
		for (size_t n = 1; n <= 4; ++n)
			for (size_t w = 1; w <= 6; ++w)
				for (bool to_signed : { true, false }) {
					const size_t type = int_type_id<node_t>(n);
					const size_t target = to_signed ? int_type_id<node_t>(w)
						: bv_type_id<node_t>(w);
					const operands vars{ type };
					CAPTURE(n);
					CAPTURE(w);
					CAPTURE(to_signed);
					tref c = build_bf_cast<node_t>(vars.x, target);
					CHECK_FALSE( holds_signed_operator(c) );
					const int64_t half = int64_t{ 1 } << (n - 1);
					for (int64_t a = -half; a < half; ++a) {
						tref ca = constant(a, type);
						CAPTURE(a);
						const int64_t want = wrap(a, w, to_signed);
						CHECK( number(vars.at(c, ca, ca)) == want );
						CHECK( number(build_bf_cast<node_t>(ca, target))
							== want );
					}
				}
	}

	TEST_CASE("a cast there and back is the term") {
		const size_t i4 = int_type_id<node_t>(4), b4 = bv_type_id<node_t>(4);
		tref x = tau::build_bf_variable("x", i4);
		tref y = tau::build_bf_variable("y", b4);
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
			CAPTURE(text);
			tref fm = parse_wff_or_fail(text);
			CHECK_FALSE( holds_signed_operator(fm) );
			auto again = lower_bv_readings<node_t>(fm);
			REQUIRE( again.has_value() );
			CHECK( again.value() == fm );
			CHECK( tau::reget(fm) == fm );
			// typing a typed tree again leaves it as it is
			CHECK( tau::reget(infer_ba_types<node_t>(fm).first) == fm );
		}
	}

	TEST_CASE("raising gives back what was written") {
		// What is raised need not be the term that was lowered (x % -2 and
		// x % 2 are lowered alike), but it says the same.
		auto reads_back = [](tref lowered) {
			return tau::reget(raise_bv_readings<node_t>(lowered))
				== lowered; };
		for (size_t n = 2; n <= 5; ++n) {
			const size_t type = int_type_id<node_t>(n);
			CAPTURE(n);
			const operands vars{ type };
			const auto x = vars.x, y = vars.y;
			for (const auto& o : operations) {
				if (o.nt == tau::bf_shr) continue; // its amount is a bv
				tref w = written(o.nt, x, y, type);
				CAPTURE(o.nt);
				CHECK( raise_bv_readings<node_t>(tau::reget(w)) == w );
				tref c = written(o.nt, x, constant(-2, type), type);
				CHECK( reads_back(tau::reget(c)) );
			}
			tref shift = written(tau::bf_shr, x, constant(1, type), type);
			CHECK( raise_bv_readings<node_t>(tau::reget(shift)) == shift );
			tref less = written_comparison(tau::bf_lt, x, y);
			const tref lowered = tau::reget(less);
			CHECK( reads_back(lowered) );
			CHECK( tau::get(raise_bv_readings<node_t>(lowered))
				.child_is(tau::bf_lt) );
			// an engine can give the arithmetic back without its marks
			using raiser = bv_lowering_detail::raiser<node_t>;
			const tref unmarked = raise_bv_readings<node_t>(
				raiser::plain(lowered));
			CHECK( tau::get(unmarked).child_is(tau::bf_lt) );
			CHECK( tau::reget(unmarked) == lowered );
		}
	}

	TEST_CASE("results print signed operators and numbers") {
		print_read_back_types_scope read_back;
		auto shown = [](const char* text) {
			tref fm = parse_wff_or_fail(text);
			return fm ? tau::get(fm).to_str() : std::string();
		};
		CHECK( shown("x:int[4] < {-3}:int[4]") == "x < { -3 }:int[4]" );
		CHECK( shown("x:int[4] = {-1}:int[4]").ends_with(
			" = { -1 }:int[4]") );
		CHECK( shown("(bv[4]) x:int[4] < {5}:bv[4]")
			== "(bv[4]) x:int[4] < { 5 }:bv[4]" );
	}
}

TEST_SUITE("refusals") {

	TEST_CASE("a bare 1, a signed amount, abs of an unsigned value") {
		check_reading("x:int[4] = 1", false);
		check_reading("x:int[4] >> y:int[4] = 0", false);
		check_reading("abs(x:bv[4]) = 0", false);
		check_reading("x:int[4] < y:bv[4]", false);
		check_reading("x:int[4] >> y:bv[4] = 0", true);
		check_reading("x:bv[4] = 1", true);
	}
}
