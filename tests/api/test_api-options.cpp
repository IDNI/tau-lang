// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"

#include <algorithm>
#include <string>
#include <vector>

using tau_api = api<node_t>;

namespace {

// Sets the flag to the opposite of its value and back, through @p set, and
// reads each value through @p get.
bool flips(void (*set)(bool), bool (*get)()) {
	const bool saved = get();
	set(!saved);
	const bool flipped = get();
	set(saved);
	return flipped == !saved && get() == saved;
}

} // namespace

TEST_SUITE("Tau API - options by name") {

	// The grammar is made once. What asks for it before tau_init makes it
	// without the options given there, and each start pays for the scan.
	TEST_CASE("the grammar is made with the options of the start") {
		CHECK( !tau_parser::instance().get_grammar().opt().regular_scan );
	}

	TEST_CASE("set_option writes a flag and get_option reads it back") {
		const bool saved = tau_api::get_ltl_compositional();
		REQUIRE( tau_api::set_option("ltl-compositional", "true")
			.has_value() );
		CHECK( tau_api::get_ltl_compositional() );
		CHECK( tau_api::get_option("ltl-compositional").value() == "true" );
		REQUIRE( tau_api::set_option("ltl-compositional", "false")
			.has_value() );
		CHECK( !tau_api::get_ltl_compositional() );
		CHECK( tau_api::get_option("ltl-compositional").value()
			== "false" );
		tau_api::set_ltl_compositional(saved);
	}

	TEST_CASE("set_option reads a count as the option reads it") {
		const size_t saved = tau_api::get_max_enum_steps();
		REQUIRE( tau_api::set_option("max-enum-steps", "7").has_value() );
		CHECK( tau_api::get_max_enum_steps() == 7 );
		CHECK( tau_api::get_option("max-enum-steps").value() == "7" );
		tau_api::set_max_enum_steps(saved);
	}

	TEST_CASE("a value the option refuses is an error and keeps the value") {
		REQUIRE( tau_api::set_option("ltl-alg", "A").has_value() );
		CHECK( !tau_api::set_option("ltl-alg", "Z").has_value() );
		CHECK( tau_api::get_option("ltl-alg").value() == "A" );
		CHECK( tau_api::set_option("ltl-alg", "auto").has_value() );
	}

	TEST_CASE("an unknown name is an error") {
		CHECK( !tau_api::set_option("no-such-option", "1").has_value() );
		CHECK( !tau_api::get_option("no-such-option").has_value() );
	}

	TEST_CASE("option_names gives every option, and each reads back") {
		const auto names = tau_api::option_names();
		auto has = [&](const char* n) {
			return std::ranges::find(names, std::string(n)) != names.end();
		};
		CHECK( has("time-limit") );
		CHECK( has("ltl-alg") );
		CHECK( has("cache-bound") );
		for (const auto& name : names) {
			CAPTURE(name);
			CHECK( tau_api::get_option(name).has_value() );
		}
	}
}

TEST_SUITE("Tau API - switches read back") {

	TEST_CASE("each flag getter reads what its setter sets") {
		CHECK( flips(&tau_api::set_charvar, &tau_api::get_charvar) );
		CHECK( flips(&tau_api::set_preprocessing,
			&tau_api::get_preprocessing) );
		CHECK( flips(&tau_api::set_pwr_semantic_fallback,
			&tau_api::get_pwr_semantic_fallback) );
		CHECK( flips(&tau_api::set_ltl_compositional,
			&tau_api::get_ltl_compositional) );
		CHECK( flips(&tau_api::set_ltl_minimize_strategy,
			&tau_api::get_ltl_minimize_strategy) );
		CHECK( flips(&tau_api::set_ltl_verify_strategy,
			&tau_api::get_ltl_verify_strategy) );
		CHECK( flips(&tau_api::set_step_definitional_propagation,
			&tau_api::get_step_definitional_propagation) );
		CHECK( flips(&tau_api::set_indenting, &tau_api::get_indenting) );
		CHECK( flips(&tau_api::set_highlighting,
			&tau_api::get_highlighting) );
		CHECK( flips(&tau_api::set_print_types, &tau_api::get_print_types) );
		CHECK( flips(&tau_api::set_colors, &tau_api::get_colors) );
		CHECK( flips(&tau_api::set_ba_component_factoring,
			&tau_api::get_ba_component_factoring) );
	}

	TEST_CASE("a placement reads back, and an out-of-range one as the "
		"default")
	{
		const int pp = tau_api::get_preprocess_placement();
		tau_api::set_preprocess_placement(2);
		CHECK( tau_api::get_preprocess_placement() == 2 );
		tau_api::set_preprocess_placement(99);
		CHECK( tau_api::get_preprocess_placement() == 0 );
		tau_api::set_preprocess_placement(pp);

		const int pm = tau_api::get_preprocess_method();
		tau_api::set_preprocess_method(1);
		CHECK( tau_api::get_preprocess_method() == 1 );
		tau_api::set_preprocess_method(-1);
		CHECK( tau_api::get_preprocess_method() == 0 );
		tau_api::set_preprocess_method(pm);

		const int sp = tau_api::get_solver_placement();
		tau_api::set_solver_placement(2);
		CHECK( tau_api::get_solver_placement() == 2 );
		tau_api::set_solver_placement(sp);

		const int co = tau_api::get_cvc5_options();
		tau_api::set_cvc5_options(0);
		CHECK( tau_api::get_cvc5_options() == 0 );
		tau_api::set_cvc5_options(co);
		CHECK( tau_api::get_cvc5_options() == co );
	}

	TEST_CASE("the severity reads back") {
		const auto saved = tau_api::get_severity();
		tau_api::set_severity(boost::log::trivial::warning);
		CHECK( tau_api::get_severity() == boost::log::trivial::warning );
		tau_api::set_severity(saved);
		CHECK( tau_api::get_severity() == saved );
	}

	TEST_CASE("print_types prints the type of a variable") {
		const bool saved = tau_api::get_print_types();
		auto fm = tau_api::get_formula("x:sbf = 0");
		REQUIRE( fm.has_value() );
		tau_api::set_print_types(true);
		const std::string typed = tau_api::to_str(fm.value());
		tau_api::set_print_types(false);
		const std::string plain = tau_api::to_str(fm.value());
		tau_api::set_print_types(saved);
		CHECK( typed.find(":sbf") != std::string::npos );
		CHECK( typed != plain );
	}

	// With print-types off, the text shown to the user (the REPL's results)
	// types the atom `x = 0` over sbf, which read back alone is tau. to_str
	// is also a sort and dedup key, and outside that scope it keeps the
	// untyped text, so the orders of the normal forms do not change.
	TEST_CASE("only the text for the user prints the type a read back needs") {
		const bool saved = tau_api::get_print_types();
		tau_api::set_print_types(false);
		auto fm = tau_api::get_formula("x:sbf = 0");
		REQUIRE( fm.has_value() );
		const std::string key = tau_api::to_str(fm.value());
		std::string shown;
		{
			print_read_back_types_scope read_back;
			shown = tau_api::to_str(fm.value());
		}
		CHECK( key.find(":sbf") == std::string::npos );
		CHECK( shown.find("x:sbf") != std::string::npos );
		CHECK( tau_api::to_str(fm.value()) == key );
		// control: over tau there is no type to print
		auto tau_fm = tau_api::get_formula("x = 0");
		REQUIRE( tau_fm.has_value() );
		const std::string tau_key = tau_api::to_str(tau_fm.value());
		std::string tau_shown;
		{
			print_read_back_types_scope read_back;
			tau_shown = tau_api::to_str(tau_fm.value());
		}
		CHECK( tau_shown == tau_key );
		tau_api::set_print_types(saved);
	}
}
