// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"

using tau_api = api<node_t>;

namespace {

// Sweeps at every step for one case, and restores the trigger it found also
// when a REQUIRE ends the case.
struct sweep_at_every_step {
	size_t min_size = interpreter<node_t>::gc_min_size;
	double growth = interpreter<node_t>::gc_growth_factor;
	sweep_at_every_step() {
		tau_api::set_gc_min_size(0);
		tau_api::set_gc_growth_factor(1.0);
	}
	~sweep_at_every_step() {
		tau_api::set_gc_min_size(min_size);
		tau_api::set_gc_growth_factor(growth);
	}
	sweep_at_every_step(const sweep_at_every_step&) = delete;
	sweep_at_every_step& operator=(const sweep_at_every_step&) = delete;
};

} // namespace

TEST_SUITE("Tau API - reset") {

	TEST_CASE("frees the nodes nothing holds") {
		tau_api::reset();
		const size_t base = tau_api::tref_count();
		REQUIRE( tau_api::get_formula("(a = 0 && b = 0) || (c != 0 && d = 0)")
			.has_value() );
		REQUIRE( tau_api::get_term("(p & q) | (r & s) | (t' & u)")
			.has_value() );
		const size_t grown = tau_api::tref_count();
		REQUIRE( grown > base );
		CHECK( tau_api::reset() > 0 );
		CHECK( tau_api::tref_count() < grown );
	}

	TEST_CASE("a second reset has nothing left to free") {
		tau_api::reset();
		CHECK( tau_api::reset() == 0 );
	}

	TEST_CASE("a value held as htref survives") {
		auto h = tau_api::geth_term("(x & y) | z'");
		REQUIRE( h.has_value() );
		const std::string before = tau_api::to_str(h.value());
		tau_api::reset();
		CHECK( tau_api::to_str(h.value()) == before );
	}

	TEST_CASE("drops the definitions") {
		REQUIRE( tau_api::get_definition("P(x) := x > 0").has_value() );
		REQUIRE( definitions<node_t>::instance().size() > 0 );
		tau_api::reset();
		CHECK( definitions<node_t>::instance().size() == 0 );
	}

	TEST_CASE("the engine answers the same after a reset") {
		const std::string fm = "ex x, y (x = 0 && (y != 0 || x != 0))";
		auto first = tau_api::sat(fm);
		REQUIRE( first.has_value() );
		tau_api::reset();
		auto second = tau_api::sat(fm);
		REQUIRE( second.has_value() );
		CHECK( first.value() == second.value() );
	}

#ifdef TAU_PACK_HAS_BA_SBF
	// Each round builds a term BDD over two atoms no earlier round used,
	// as a quantified query does, reads its free variables and gives it a
	// BDD_ID, then drops everything. A reset must take the store of term
	// BDDs and the tree back to where the first reset left them, or every
	// distinct query keeps memory for the life of the process.
	TEST_CASE("a reset frees the term BDDs and atoms nothing holds") {
		using bdd = tau_term_bdd<node_t>;
		using handle = term_handle<node_t>;
		// The store of term BDD nodes: bdd::node_count(x) counts the
		// nodes one diagram reaches, and hides the store's own count.
		using store = bintree<tau_bdd_node<node_t>>;
		const size_t type = sbf_type_id<node_t>();
		auto var = [&](const std::string& name) {
			return tau::build_variable(name, type);
		};
		tau_api::reset();
		const size_t bdd_nodes = store::node_count();
		const size_t tau_nodes = tau_api::tref_count();
		for (size_t i = 0; i != 16; ++i) {
			{
				handle disposable(bdd::add(var("rd" + std::to_string(i)),
					bdd::T, bdd::add(var("re" + std::to_string(i)))));
				REQUIRE( handle::get_free_tau_vars(
					disposable.get().b).size() == 2 );
				REQUIRE( handle::convert_to_tau_node(disposable, type)
					!= nullptr );
			}
			REQUIRE( store::node_count() > bdd_nodes );
			tau_api::reset();
			CHECK( store::node_count() == bdd_nodes );
			CHECK( tau_api::tref_count() <= tau_nodes );
		}
	}

	// Control: a diagram a handle holds keeps its nodes, its atoms and its
	// free variables through the same resets, and T and F stay apart.
	TEST_CASE("a term BDD a handle holds survives a reset") {
		using bdd = tau_term_bdd<node_t>;
		using handle = term_handle<node_t>;
		const size_t type = sbf_type_id<node_t>();
		auto var = [&](const std::string& name) {
			return tau::build_variable(name, type);
		};
		handle held(bdd::bdd_not(
			bdd::add(var("rh"), bdd::add(var("rk")), bdd::F)));
		const std::string expected =
			tau::get(held.to_tau_term(type)).to_str();
		REQUIRE( handle::get_free_tau_vars(held.get().b).size() == 2 );
		for (size_t i = 0; i != 4; ++i) {
			bdd::add(var("rt" + std::to_string(i)));
			tau_api::reset();
			CHECK( tau::get(held.to_tau_term(type)).to_str() == expected );
			const auto& vars = handle::get_free_tau_vars(held.get().b);
			REQUIRE( vars.size() == 2 );
			CHECK( std::find(vars.begin(), vars.end(), var("rh"))
				!= vars.end() );
			CHECK( std::find(vars.begin(), vars.end(), var("rk"))
				!= vars.end() );
			CHECK( bdd::bdd_not(bdd::T) == bdd::F );
			CHECK( bdd::T != bdd::F );
		}
	}

	TEST_CASE("a stream may be retyped and a spec run after a reset") {
		{
			auto first = tau_api::get_interpreter("G(o7[t]:sbf = i7[t]:sbf).");
			REQUIRE( first.has_value() );
		}
		tau_api::reset();
		auto i = tau_api::get_interpreter("G(o7[t]:tau = o7[t]:tau).");
		REQUIRE( i.has_value() );
		auto again = tau_api::get_interpreter("G(o8[t]:sbf = i8[t]:sbf).");
		REQUIRE( again.has_value() );
		auto maybe_inputs = tau_api::get_inputs_for_step(again.value());
		REQUIRE( maybe_inputs.has_value() );
		std::map<stream_at, std::string> assigned;
		for (const auto& at : maybe_inputs.value()) assigned[at] = "1";
		CHECK( tau_api::step(again.value(), assigned).has_value() );
	}

	// The node store is shared, so a sweep one interpreter starts keeps the
	// nodes another holds.
	TEST_CASE("two interpreters revised by one rule survive a sweep") {
		sweep_at_every_step sweep;
		const std::string spec = "always (((!(i0[t] = 0)) ? (u[t] = i0[t] && "
			"o0[t] = 0) : o0[t] = 1) && (o5[t]:sbf = o5[t]:sbf)).";
		const std::string rule = "always o2[t]:sbf = i1[t]:sbf.";
		auto first = tau_api::get_interpreter(spec);
		auto second = tau_api::get_interpreter(spec);
		REQUIRE( first.has_value() );
		REQUIRE( second.has_value() );
		auto run = [](auto& i, const std::string& i0) {
			auto inputs = tau_api::get_inputs_for_step(i);
			REQUIRE( inputs.has_value() );
			std::map<stream_at, std::string> assigned;
			for (const auto& at : inputs.value())
				assigned[at] = at.name == "i0" ? i0 : "1";
			auto out = tau_api::step(i, assigned);
			REQUIRE( out.has_value() );
			std::map<std::string, std::string> named;
			for (const auto& [at, v] : out.value()) named[at.name] = v;
			return named;
		};
		run(first.value(), rule);
		run(second.value(), rule);
		CHECK( run(first.value(), "F")["o2"] == "1" );
		CHECK( run(second.value(), "F")["o2"] == "1" );
	}

	// Each interpreter of the spec mints constants of its own (the
	// splitter's fresh `split` names), so a pool that keeps them grows with
	// every interpreter the process builds.
	TEST_CASE("a dropped interpreter leaves no constant in the pool") {
		sweep_at_every_step sweep;
		const std::string spec = "always (((!(i0[t] = 0)) ? (u[t] = i0[t] && "
			"o0[t] = 0) : o0[t] = 1) && (o5[t]:sbf = o5[t]:sbf)).";
		const std::string rule = "always o2[t]:sbf = i1[t]:sbf.";
		auto step = [](auto& i, const std::string& i0) {
			auto inputs = tau_api::get_inputs_for_step(i);
			REQUIRE( inputs.has_value() );
			std::map<stream_at, std::string> assigned;
			for (const auto& at : inputs.value())
				assigned[at] = at.name == "i0" ? i0 : "1";
			REQUIRE( tau_api::step(i, assigned).has_value() );
		};
		size_t constants = 0, nodes = 0;
		for (size_t n = 1; n <= 30; ++n) {
			auto i = tau_api::get_interpreter(spec);
			REQUIRE( i.has_value() );
			step(i.value(), rule);
			step(i.value(), "F");
			step(i.value(), "F");
			if (n == 5) {
				constants = ba_constants<node_t>::size();
				nodes = tau_api::tref_count();
			}
		}
		CHECK( ba_constants<node_t>::size() <= constants );
		CHECK( tau_api::tref_count() <= nodes );
	}

	TEST_CASE("released tells whether a reset came after the interpreter") {
		auto i = tau_api::get_interpreter("G(o9[t]:sbf = i9[t]:sbf).");
		REQUIRE( i.has_value() );
		CHECK_FALSE( tau_api::released(i.value()) );
		tau_api::reset();
		CHECK( tau_api::released(i.value()) );
	}

	// A second call only sets the BDDs up again: the type names the first
	// one registered still parse.
	TEST_CASE("tau_init may be called again") {
		REQUIRE( tau_init<node_t>().has_value() );
		CHECK( tau_api::get_formula("x:sbf = 0").has_value() );
	}
#endif // TAU_PACK_HAS_BA_SBF
}
