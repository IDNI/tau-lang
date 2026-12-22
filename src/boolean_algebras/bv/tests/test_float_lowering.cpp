// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The operators of float[e,p] over their bits (heuristics/float_lowering.h).
// The orders and the tests are built once over two variables, whose lowered
// formula is then asked for every pair of patterns, and once over constants.
// The expected truths are those of the operations of floating_point/float_core.h, which
// test_float_core.cpp compares with an exact reference.

#include "test_init.h"
#include "test_tau_helpers.h"

#include <sstream>
#include <string>
#include <vector>

#include "boolean_algebras/bv/bv_ba.h"
#include "boolean_algebras/bv/float/float_words.h"

namespace {

// (the names format, numbers and round are also the standard library's)
namespace fc = idni::tau_lang::float_core;
using fmt = fc::format;
using nums = fc::numbers;
using fc::operation;
using tau_t = tree<node_t>;
using terms = bv_lowering_detail::terms<node_t>;
using word = nums::word;

const std::vector<fmt> formats{ { 3, 2 }, { 3, 3 } };

std::string digits(size_t v, size_t n) {
	std::string bits;
	for (size_t i = n; i-- > 0; ) bits += (v >> i) & 1 ? '1' : '0';
	return bits;
}

tref constant(const word& w, size_t type) {
	return terms::constant(float_lowering_detail::value_of(w), type);
}

/// The formula @p fm with the variables @p x and @p y replaced.
tref at(tref fm, tref x, tref a, tref y, tref b) {
	subtree_map<node_t, tref> values{ { x, a }, { y, b } };
	return tau_t::reget(rewriter::replace<node_t>(fm, values));
}

/// The node @p nt of data @p data over @p x, as it is written.
tref written(size_t nt, size_t data, const trefs& x, size_t type,
	size_t outer)
{
	return float_lowering_detail::float_raiser<node_t>::raw(nt, data, x, type,
		outer);
}

tref lowered(tref fm) {
	auto r = lower_bv_readings<node_t>(fm);
	REQUIRE( r.has_value() );
	return tau_t::reget(r.value());
}

/// Whether @p fm holds an order or a test of floating-point values.
bool holds_float_atom(tref fm) {
	return tau_t::get(fm).find_top([](tref x) {
		return reads_float<node_t>(tau_t::get(x)); }) != nullptr;
}

/// Whether x is before y, or the same, in the total order.
bool before(const fc::core<nums>& k, const word& x, const word& y) {
	return nums::ult(k.order_code(x), k.order_code(y));
}

/// Asks @p fm, over x and y, for every pair of patterns of @p f.
template <typename Truth>
void check_all(tref fm, tref x, tref y, const fmt& f, Truth truth) {
	const size_t type = float_type_id<node_t>(f), n = f.width();
	size_t wrong = 0;
	for (size_t i = 0; i < size_t{ 1 } << n; ++i)
		for (size_t j = 0; j < size_t{ 1 } << n; ++j) {
			const word a = nums::of_digits(digits(i, n));
			const word b = nums::of_digits(digits(j, n));
			tref v = at(fm, x, constant(a, type), y, constant(b, type));
			wrong += v != (truth(a, b) ? tau_t::_T() : tau_t::_F());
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
			const fc::core<nums> k(f);
			const size_t type = float_type_id<node_t>(f);
			tref x = tau_t::build_bf_variable("x", type);
			tref y = tau_t::build_bf_variable("y", type);
			struct order { size_t nt; bool swapped, negated; };
			for (const order& o : std::vector<order>{
				{ tau_t::bf_lt, false, false }, { tau_t::bf_nlt, false, true },
				{ tau_t::bf_gt, true, false }, { tau_t::bf_ngt, true, true },
				{ tau_t::bf_lteq, true, true }, { tau_t::bf_nlteq, true, false },
				{ tau_t::bf_gteq, false, true },
				{ tau_t::bf_ngteq, false, false } })
			{
				tref fm = lowered(written(o.nt, 0, { x, y }, 0, tau_t::wff));
				CAPTURE(o.nt);
				CHECK_FALSE( holds_float_atom(fm) );
				check_all(fm, x, y, f, [&](const word& a, const word& b) {
					return before(k, o.swapped ? b : a, o.swapped ? a : b)
						!= o.negated; });
			}
		}
	}

	TEST_CASE("tests") {
		for (const fmt& f : formats) {
			const size_t type = float_type_id<node_t>(f);
			tref x = tau_t::build_bf_variable("x", type);
			tref y = tau_t::build_bf_variable("y", type);
			for (const auto& op : fc::named_operations) {
				if (!op.is_test) continue;
				fc::call c;
				c.op = op.op;
				trefs operands{ x };
				if (op.operands == 2) operands.push_back(y);
				tref fm = lowered(written(tau_t::bf_float_test, c.pack(),
					operands, 0, tau_t::wff));
				c.of = f;
				CAPTURE(std::string(op.name));
				CHECK_FALSE( holds_float_atom(fm) );
				check_all(fm, x, y, f, [&](const word& a, const word& b) {
					return fc::holds<nums>(c, { a, b }); });
			}
		}
	}

	TEST_CASE("the numbers an integer type holds") {
		for (const fmt& f : formats) for (size_t w :
			std::vector<size_t>{ 1, 2, 3, 4, 9 })
			for (bool is_signed : { false, true })
		{
			const size_t type = float_type_id<node_t>(f);
			tref x = tau_t::build_bf_variable("x", type);
			tref fm = lowered(float_cast_guard<node_t>(x, is_signed
				? int_type_id<node_t>(w) : bv_type_id<node_t>(w)));
			fc::call c;
			c.op = is_signed ? operation::fits_signed
				: operation::fits_unsigned;
			c.of = f, c.width = w;
			CAPTURE(w);
			CAPTURE(is_signed);
			check_all(fm, x, x, f, [&](const word& a, const word&) {
				return fc::holds<nums>(c, { a }); });
		}
	}

	TEST_CASE("a call folds to the value of the core") {
		const fmt f{ 3, 2 };
		const size_t type = float_type_id<node_t>(f);
		tref x = tau_t::build_bf_variable("x", type);
		tref y = tau_t::build_bf_variable("y", type);
		for (auto [nt, op] : std::vector<std::pair<size_t, operation>>{
			{ tau_t::bf_add, operation::add }, { tau_t::bf_sub, operation::sub },
			{ tau_t::bf_mul, operation::mul }, { tau_t::bf_div, operation::div },
			{ tau_t::bf_min, operation::min }, { tau_t::bf_max, operation::max } })
			for (fc::rounding mode : { fc::rounding::even, fc::rounding::up })
		{
			rounding_mode_scope in_force(mode);
			tref t = lowered(written(nt, 0, { x, y }, type, tau_t::bf));
			CHECK( terms::type_of(t) == type );
			// the mode is in the tree: a later one changes nothing
			rounding_mode_scope later(fc::rounding::down);
			fc::call c;
			c.op = op, c.of = f, c.mode = mode;
			size_t wrong = 0;
			for (size_t i = 0; i < 32; ++i) for (size_t j = 0; j < 32; ++j) {
				const word a = nums::of_digits(digits(i, 5));
				const word b = nums::of_digits(digits(j, 5));
				wrong += at(t, x, constant(a, type), y, constant(b, type))
					!= constant(fc::evaluate<nums>(c, { a, b }), type);
			}
			CHECK( wrong == 0 );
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
			tref fm = parse_wff_or_fail(text);
			REQUIRE( fm );
			CAPTURE(text);
			CHECK_FALSE( holds_float_atom(fm) );
			CHECK( lowered(fm) == fm );
			// typed again, in both modes, it is the same tree
			for (bool off : { false, true }) {
				overflow_mode_scope mode(off);
				CAPTURE(off);
				CHECK( infer_ba_types<node_t>(fm).first == fm );
			}
			// read again, the text gives the same tree
			const std::string shown = tau_t::get(fm).to_str();
			CAPTURE(shown);
			CHECK( parse_wff_or_fail(shown.c_str()) == fm );
			// and so does the text of the tree as it is held
			print_all_types_scope all_types;
			std::ostringstream held;
			tau_t::get(fm).print(held, true);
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
			tref fm = parse_wff_or_fail(text);
			REQUIRE( fm );
			auto n = normalize_non_temp<node_t>(fm);
			REQUIRE( n.has_value() );
			CHECK( tau_t::get(n.value()).to_str() == shown );
		}
	}
}

TEST_SUITE("refusals of floating-point terms") {

	auto refused = [](const char* text) {
		auto r = tau_t::get(std::string(text), [] {
			typename tau_t::get_options o;
			o.parse.start = tau_t::wff;
			return o;
		}());
		return !r.has_value() || r.value() == nullptr;
	};

	TEST_CASE("operators and operands") {
		CHECK( refused("x:f32 = 1") );
		CHECK( refused("x:f32 % y:f32 = 0") );
		CHECK( refused("x:f32 << {1} = 0") );
		CHECK( refused("x:f32 < y:f64") );
		CHECK( refused("x:f32 = y:bv[32]") );
		CHECK( refused("sqrt(x:bv[8]) = 0") );
		CHECK( refused("isnan(x:int[8])") );
		CHECK( refused("frombits(x:bv[16]):f32 = 0") );
		CHECK( refused("x:float[2,2] = 0") );
		CHECK( refused("x:f32 = {1e40}") );
		CHECK_FALSE( refused("x:f32 = {1e38}") );
		CHECK_FALSE( refused("frombits(x:bv[32]):f32 = 0") );
	}
}
