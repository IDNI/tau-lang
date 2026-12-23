// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"

bool check(std::string sample, std::string expected = "") {
	expected = expected.empty() ? sample : expected;
	std::stringstream ss;
	tau::get_options opts = {
		.reget_with_hooks = false
	};
	tref parsed = tau::get(sample, opts).value_or(nullptr);
	if (parsed == nullptr) {
		std::cout << "Parse failed: " << sample << "\n";
		return false;
	}
	tau::get(parsed).print(ss);
	bool result = ss.str() == (expected.empty() ? sample : expected);
	if (!result) {
		std::cout << "Input:    " << sample << "\n";
		std::cout << "Expected: " << expected << "\n";
		std::cout << "Got:      " << ss.str() << "\n";
	}
	return result;
}

TEST_SUITE("pretty printer") {

	TEST_CASE("pretty print identical to input") {
		vector<string> identical = {
			"x = 1.",
			"ab = 0.",
			"x|ba != 1.",
			"x^ba != 0.",
			"(a|b)x = 0.",
		};

		for (auto& sample : identical)
			CHECK( check(sample) );
	}

	TEST_CASE("pretty print different from input") {
		vector<std::pair<string, string>> different = {
			{ "(x) = 1.", "x = 1." },
			{ "all x all y xy = 0.", "all b2, b1 b2 b1 = 0." },
		};

		for (auto& [sample, expected] : different)
			CHECK( check(sample, expected) );
	}

	// get_max_var_name_b_id ran an unguarded std::stoi over every
	// variable named b<digits>.  The grammar allows arbitrarily long digit
	// runs, so `b9999999999` is legal input; stoi threw std::out_of_range
	// and nothing on the print path caught it.  get_max_var_name_b_id runs
	// at the top of every print, so any echo of such a formula died.
	// find_biggest_var_id already carried this guard; this copy did not.
	TEST_CASE("b<out-of-range digits> variable name does not throw when printed") {
		tau::get_options opts = {
			.reget_with_hooks = false
		};
		tref fm = tau::get("b9999999999 = 0.", opts).value_or(nullptr);
		REQUIRE( fm != nullptr );
		std::stringstream ss;
		tau::get(fm).print(ss);
		CHECK( ss.str().find("b9999999999") != std::string::npos );
	}

	// A bound variable is printed as b<id + offset>, the offset clearing
	// every free b<n>. An id that does not fit int_t, or that the offset
	// pushes past it, prints as b<int_t maximum> instead of throwing.
	TEST_CASE("bound variable id past int_t prints saturated") {
		tau::get_options opts = {
			.reget_with_hooks = false
		};
		const std::string max = std::to_string(
			std::numeric_limits<int_t>::max());
		for (const std::string id : { "99999999999", max.c_str() }) {
			tref fm = tau::get("all x x = b5.", opts).value_or(nullptr);
			REQUIRE( fm != nullptr );
			for (tref v : tau::get(fm).select_all(
					is<node_t, tau::variable>))
				// the parser already numbered x as bound variable 1
				if (is_bound_var_name(get_var_name<node_t>(v)))
					fm = tau::get(fm).replace(v, tau::build_variable(
						id, tau::get(v).get_ba_type()));
			std::stringstream ss;
			tau::get(fm).print(ss);
			CHECK( ss.str() == "all b" + max + " b" + max + " = b5." );
		}
	}

	// Round-trips through the operator arms of tree::print that no other
	// test reaches: order comparisons, bv arithmetic/shifts, the negated
	// gate operators, casts, bf quantifiers and time constraints. The
	// negated gate operators (!& !| !^) only parse on bv-typed operands.
	TEST_CASE("operator and quantifier arms round-trip") {
		vector<string> identical = {
			"x != y.",
			"x <= y.",
			"x !<= y.",
			"x > y.",
			"x !> y.",
			"x >= y.",
			"x !>= y.",
			"x < y.",
			"x !< y.",
		};
		for (auto& sample : identical)
			CHECK( check(sample) );
		// the printer drops variable type annotations and operator
		// whitespace on bv terms, keeps the cast, re-annotates io
		// variables with their inferred :tau type, and prints the
		// canonical numeric id of every bound variable -- functional
		// quantifiers included, since they share one id space with
		// all/ex (canonize_quantifier_ids)
		vector<std::pair<string, string>> different = {
			{ "fall p px = 0.", "fall b1 b1 x = 0." },
			{ "fex p px = 0.",  "fex b1 b1 x = 0." },
			{ "x:bv[8] + y:bv[8] = 0.",  "x+y = 0." },
			{ "x:bv[8] - y:bv[8] = 0.",  "x-y = 0." },
			{ "x:bv[8] * y:bv[8] = 0.",  "x*y = 0." },
			{ "x:bv[8] / y:bv[8] = 0.",  "x/y = 0." },
			{ "x:bv[8] % y:bv[8] = 0.",  "x%y = 0." },
			{ "x:bv[8] << y:bv[8] = 0.", "x<<y = 0." },
			{ "x:bv[8] >> y:bv[8] = 0.", "x>>y = 0." },
			{ "x:bv[8] !& y:bv[8] = 0.", "x!&y = 0." },
			{ "x:bv[8] !| y:bv[8] = 0.", "x!|y = 0." },
			{ "x:bv[8] !^ y:bv[8] = 0.", "x!^y = 0." },
			{ "(bv[16]) x:bv[8] = 0.",   "(bv[16]) x:bv[8] = 0." },
			{ "min(x:bv[8], y:bv[8]) = 0.", "min(x, y) = 0." },
			{ "max(x:bv[8], y:bv[8]) = 0.", "max(x, y) = 0." },
			{ "always ([t < 3] -> o1[t] = 0).",
				"always ([t < 3] -> o1[t]:tau = 0)." },
			{ "always ([t != 0] -> o1[t] = 0).",
				"always ([t != 0] -> o1[t]:tau = 0)." },
			{ "always ([t >= 1] -> o1[t] = 0).",
				"always ([t >= 1] -> o1[t]:tau = 0)." },
			{ "always ([t > 1] -> o1[t] = 0).",
				"always ([t > 1] -> o1[t]:tau = 0)." },
			{ "always ([t <= 1] -> o1[t] = 0).",
				"always ([t <= 1] -> o1[t]:tau = 0)." },
			{ "always ([t = 1] -> o1[t] = 0).",
				"always ([t = 1] -> o1[t]:tau = 0)." },
		};
		for (auto& [sample, expected] : different)
			CHECK( check(sample, expected) );
		// Operators of one precedence level chain left to right in the
		// grammar (`a + b - c` is `(a + b) - c`), so a right operand of
		// the same level must keep its parentheses and a left one must
		// not; the printed text must re-parse to the same tree.
		vector<std::pair<string, string>> chained = {
			{ "(x:bv[8] + y:bv[8]) - z:bv[8] = 0.", "x+y-z = 0." },
			{ "x:bv[8] + (y:bv[8] - z:bv[8]) = 0.", "x+(y-z) = 0." },
			{ "x:bv[8] - (y:bv[8] - z:bv[8]) = 0.", "x-(y-z) = 0." },
			{ "(x:bv[8] - y:bv[8]) - z:bv[8] = 0.", "x-y-z = 0." },
			{ "x:bv[8] * (y:bv[8] / z:bv[8]) = 0.", "x*(y/z) = 0." },
			{ "(x:bv[8] * y:bv[8]) / z:bv[8] = 0.", "x*y/z = 0." },
			{ "x:bv[8] / (y:bv[8] % z:bv[8]) = 0.", "x/(y%z) = 0." },
			{ "x:bv[8] >> (y:bv[8] << z:bv[8]) = 0.", "x>>(y<<z) = 0." },
			{ "(x:bv[8] >> y:bv[8]) << z:bv[8] = 0.", "x>>y<<z = 0." },
		};
		for (auto& [sample, expected] : chained)
			CHECK( check(sample, expected) );
		// nested bf quantifiers merge into a comma list, like all/ex
		CHECK( check("fall p fall q pqx = 0.", "fall b2, b1 b2 b1 x = 0.") );
		CHECK( check("fex p fex q pqx = 0.", "fex b2, b1 b2 b1 x = 0.") );
	}

	// A quantifier chain ends at a separator that is no operator: the
	// branches of a conditional must each print their own `ex`, not
	// continue the list of the previous branch with ", ".
	TEST_CASE("quantifiers in conditional branches do not chain") {
		std::stringstream ss;
		tau::get_options opts = { .reget_with_hooks = false };
		tref parsed = tau::get("(ex x T) ? (ex y T) : F.", opts)
			.value_or(nullptr);
		REQUIRE( parsed != nullptr );
		tau::get(parsed).print(ss);
		const std::string out = ss.str();
		CHECK( out.find("? ,") == std::string::npos );
		const size_t first = out.find("ex ");
		REQUIRE( first != std::string::npos );
		CHECK( out.find("ex ", first + 1) != std::string::npos );
	}

	// Each level names the one before twice, so written out the formula has over a
	// million nodes; its text names each level once.
	TEST_CASE("a formula with repeated parts prints as definitions") {
		auto zero = [](const std::string& name) {
			return tau::build_bf_eq_0(tau::get(tau::bf,
				build_variable<node_t>(name, sbf_type_id<node_t>())));
		};
		// a stream keeps its step in a definition
		tref fm = tau::build_wff_and(zero("x"), tau::build_bf_eq_0(
			tau::build_out_var_at_t(build_var_name<node_t>("o1"),
				sbf_type_id<node_t>())));
		for (int i = 0; i < 20; ++i) {
			const std::string n = std::to_string(i);
			fm = tau::build_wff_or(tau::build_wff_and(fm, zero("y" + n)),
				tau::build_wff_and(fm, zero("z" + n)));
		}
		const std::string text = tau::get(fm).to_str();
		CHECK( text.starts_with("part1(") );
		CHECK( text.size() < 100000 );
		tau::get_options opts = { .reget_with_hooks = false };
		CHECK( text.find("::") == std::string::npos );
		CHECK( text.find("untyped") == std::string::npos );
		CHECK( text.find("o1[t]") != std::string::npos );
		CHECK( text.find("o1[arg") == std::string::npos );
		CHECK( tau::get(text + ".", opts).value_or(nullptr) != nullptr );
		// beside a read of an earlier step a definition reads no stream
		const std::string back = tau::get(tau::build_wff_and(fm,
			tau::build_bf_eq_0(tau::build_out_var_at_t_minus(
				build_var_name<node_t>("o1"), 1,
				sbf_type_id<node_t>())))).to_str();
		CHECK( back.starts_with("part1(") );
		CHECK( back.find("o1[t-1]") != std::string::npos );
		const size_t main = back.rfind("). ");
		REQUIRE( main != std::string::npos );
		CHECK( back.substr(0, main).find("o1[t") == std::string::npos );
		CHECK( tau::get(back + ".", opts).value_or(nullptr) != nullptr );
	}
}
