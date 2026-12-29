// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The operators of float[e,p] over their bits (heuristics/float_lowering.h).
// The orders and the tests are built once over two variables, whose lowered
// formula is then asked for every pair of constant patterns.
// The expected truths are those of the operations of floating_point/float_core.h, which
// test_float_core.cpp compares with an exact reference.

#include "numeric_oracle/lowering.h"

#include <sstream>
#include <type_traits>
#include <string>
#include <vector>

#include "boolean_algebras/bv/float/float_words.h"

namespace {

// (the names format, numbers and round are also the standard library's)
namespace fc = idni::tau_lang::float_core;
using fmt = fc::format;
using nums = fc::numbers;
using fc::operation;
using word = nums::word;

constexpr fmt formats[]{ { 3, 2 }, { 3, 3 } };

tref constant(const word& w, size_t type) {
	return terms::constant(float_lowering_detail::value_of(w), type);
}

tref lowered(tref fm) {
	auto r = lower_bv_readings<node_t>(fm);
	REQUIRE( r.has_value() );
	return tau::reget(r.value());
}

/// Whether @p fm holds an order or a test of floating-point values.
bool holds_float_atom(tref fm) {
	return tau::get(fm).find_top([](tref x) {
		return reads_float<node_t>(tau::get(x)); }) != nullptr;
}

// A comparison folds to T or F, an arithmetic expression to a typed word.
template <typename Expected>
void check_all(tref fm, const operands& vars, const fmt& f, Expected expected) {
	const size_t n = f.width(), size = size_t{ 1 } << n;
	size_t wrong = 0;
	for (size_t i = 0; i < size; ++i) for (size_t j = 0; j < size; ++j) {
		const auto a = nums::number(n, i), b = nums::number(n, j);
		const auto got = vars.at(fm, constant(a, vars.type), constant(b, vars.type));
		const auto value = expected(a, b);
		tref want;
		if constexpr (std::is_same_v<decltype(value), const bool>)
			want = value ? tau::_T() : tau::_F();
		else want = constant(value, vars.type);
		if (got == want) continue;
		++wrong;
		INFO("float[" << f.e << "," << f.p << "] x=" << i << " y=" << j
			<< " expected " << tau::get(want).to_str() << " got "
			<< (got ? tau::get(got).to_str() : "<null>"));
		CHECK( got == want );
	}
	CHECK( wrong == 0 );
}

} // namespace

TEST_SUITE("configuration") {

	TEST_CASE("bdd_init") { bdd_init<Bool>(); }
}

TEST_SUITE("floating-point operators over bits") {

	TEST_CASE("orders") {
		for (const fmt& f : formats) {
			INFO("float[" << f.e << "," << f.p << "]");
			const fc::core<nums> k(f);
			const operands vars{ float_type_id<node_t>(f) };
			struct order { size_t nt; bool swapped, negated; };
			for (const order& o : std::vector<order>{
				{ tau::bf_lt, false, false }, { tau::bf_nlt, false, true },
				{ tau::bf_gt, true, false }, { tau::bf_ngt, true, true },
				{ tau::bf_lteq, true, true }, { tau::bf_nlteq, true, false },
				{ tau::bf_gteq, false, true },
				{ tau::bf_ngteq, false, false } })
			{
				CAPTURE(o.nt);
				tref fm = lowered(terms::raw(o.nt, { vars.x, vars.y }, 0, false, 0, tau::wff));
				CHECK_FALSE( holds_float_atom(fm) );
				check_all(fm, vars, f, [&](const word& a, const word& b) {
					return nums::ult(k.order_code(o.swapped ? b : a),
						k.order_code(o.swapped ? a : b)) != o.negated;
				});
			}
		}
	}

	TEST_CASE("tests") {
		for (const fmt& f : formats) {
			INFO("float[" << f.e << "," << f.p << "]");
			const operands vars{ float_type_id<node_t>(f) };
			for (const auto& op : fc::named_operations) {
				if (!op.is_test) continue;
				fc::call c;
				c.op = op.op;
				CAPTURE(std::string(op.name));
				trefs args{ vars.x };
				if (op.operands == 2) args.push_back(vars.y);
				tref fm = lowered(terms::raw(tau::bf_float_test, args,
					0, false, c.pack(), tau::wff));
				c.of = f;
				CHECK_FALSE( holds_float_atom(fm) );
				check_all(fm, vars, f, [&](const word& a, const word& b) {
					return fc::holds<nums>(c, { a, b }); });
			}
		}
	}

	TEST_CASE("the numbers an integer type holds") {
		for (const fmt& f : formats) for (size_t w : { 1u, 2u, 3u, 4u, 9u })
			for (bool is_signed : { false, true })
		{
			INFO("float[" << f.e << "," << f.p << "]");
			CAPTURE(w);
			CAPTURE(is_signed);
			const size_t type = float_type_id<node_t>(f);
			const auto x = tau::build_bf_variable("x", type);
			const operands vars{ type, x, x };
			tref fm = lowered(float_cast_guard<node_t>(vars.x, is_signed
				? int_type_id<node_t>(w) : bv_type_id<node_t>(w)));
			fc::call c;
			c.op = is_signed ? operation::fits_signed
				: operation::fits_unsigned;
			c.of = f, c.width = w;
			check_all(fm, vars, f, [&](const word& a, const word&) {
				return fc::holds<nums>(c, { a }); });
		}
	}

	TEST_CASE("a call folds to the value of the core") {
		const fmt f{ 3, 2 };
		const operands vars{ float_type_id<node_t>(f) };
		for (auto [nt, op] : std::vector<std::pair<size_t, operation>>{
			{ tau::bf_add, operation::add }, { tau::bf_sub, operation::sub },
			{ tau::bf_mul, operation::mul }, { tau::bf_div, operation::div },
			{ tau::bf_min, operation::min }, { tau::bf_max, operation::max } })
			for (fc::rounding mode : { fc::rounding::even, fc::rounding::up })
		{
			CAPTURE(nt);
			CAPTURE(static_cast<int>(mode));
			rounding_mode_scope in_force(mode);
			tref t = lowered(terms::raw(nt, { vars.x, vars.y }, vars.type));
			CHECK( terms::type_of(t) == vars.type );
			// The mode belongs to the tree even after another mode is set.
			rounding_mode_scope later(fc::rounding::down);
			const fc::call c{ .op = op, .mode = mode, .of = f };
			check_all(t, vars, f, [&](const word& a, const word& b) {
				return fc::evaluate<nums>(c, { a, b });
			});
		}
	}

	TEST_CASE("a lowered tree is a fixed point and prints as written") {
		print_read_back_types_scope read_back;
		for (const char* text : { "x < { 1.5 }:f32", "x+y = { 0.1 }:f32",
			"x/y < sqrt(x:f32)", "fma(x, y, z) = { nan }:f32",
			"isnan(x:f16)", "flt(x:f16, y)", "feq(x:f16, y)",
			"bits(x:f32) = { 5 }:bv[32]", "(f64) x:f32 = y",
			"(int[8]) x:f32 = y", "(f16) x:int[3] = y",
			"(f16) x:bv[3] < { 2.0 }:f16" })
		{
			CAPTURE(text);
			tref fm = parse_wff_or_fail(text);
			CHECK_FALSE( holds_float_atom(fm) );
			CHECK( lowered(fm) == fm );
			// typed again, in both modes, it is the same tree
			for (bool off : { false, true }) {
				overflow_mode_scope mode(off);
				CAPTURE(off);
				CHECK( infer_ba_types<node_t>(fm).first == fm );
			}
			// read again, the text gives the same tree
			const std::string shown = tau::get(fm).to_str();
			CAPTURE(shown);
			CHECK( parse_wff_or_fail(shown.c_str()) == fm );
			// and so does the text of the tree as it is held
			print_all_types_scope all_types;
			std::ostringstream held;
			tau::get(fm).print(held, true);
			CAPTURE(held.str());
			// (the parts of a comparison may come in another order)
			using raiser = float_lowering_detail::float_raiser<node_t>;
			CHECK( raiser::canonical(parse_wff_or_fail(held.str().c_str()))
				== raiser::canonical(fm) );
		}
	}
}

TEST_SUITE("a normal form over floating-point values") {

	TEST_CASE("comparisons and tests print as they are written") {
		print_read_back_types_scope read_back;
		for (auto [text, shown] : std::vector<
			std::pair<const char*, std::string>>{
			{ "x:f32 < y", "x:f32 < y" }, { "isnan(x:f16)", "isnan(x:f16)" },
			{ "x:f32 + y = z", "z:f32 = x+y" } })
		{
			CAPTURE(text);
			tref fm = parse_wff_or_fail(text);
			auto n = normalize_non_temp<node_t>(fm);
			REQUIRE( n.has_value() );
			CHECK( tau::get(n.value()).to_str() == shown );
		}
	}
}

TEST_SUITE("refusals of floating-point terms") {

	TEST_CASE("operators and operands") {
		check_reading("x:f32 = 1", false);
		check_reading("x:f32 % y:f32 = 0", false);
		check_reading("x:f32 << {1} = 0", false);
		check_reading("x:f32 < y:f64", false);
		check_reading("x:f32 = y:bv[32]", false);
		check_reading("sqrt(x:bv[8]) = 0", false);
		check_reading("isnan(x:int[8])", false);
		check_reading("frombits(x:bv[16]):f32 = 0", false);
		check_reading("x:float[2,2] = 0", false);
		check_reading("x:f32 = {1e40}", false);
		check_reading("x:f32 = {1e38}", true);
		check_reading("frombits(x:bv[32]):f32 = 0", true);
	}
}
