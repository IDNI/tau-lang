// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"
#ifdef DEBUG // in release it is included with tau.h
#	include "solver.h"
#endif
#include "test_integration-solver_helper.h"


TEST_SUITE("solve_inequality_system") {

	bool test_solve_inequality_system(const std::vector<std::string>& inequalities) {
		return ::test_solve_inequality_system(inequalities,
			node_t::ba::splitter_one(tau_type<node_t>()));
	}

	bool test_unsat_inequality_system(const std::vector<std::string>& inequalities) {
		auto built = build_inequality_system(inequalities);
		if (!built.has_value()) return true; // already unsat before reaching the solver
		solver_options options = {
			.splitter_one = node_t::ba::splitter_one(tau_type<node_t>()),
			.mode = solver_mode::general,
			.type_id = get_ba_type_id<node_t>(tau_type<node_t>())
		};
		auto sol_r = solve_inequality_system<node_t>(built.value(), options);
		return sol_r.has_value() && !sol_r.value().has_value();
	}

	// Shaped like atomless2's step-1 system: two free variables, disequal to
	// constants and to each other. Must solve without enumerating the
	// odometer's candidate space; only completion/correctness is asserted.
	TEST_CASE("two free vars, disequal to T/F and to each other") {
		CHECK( test_solve_inequality_system({
			"o1[t]:tau != {T.}:tau.",
			"o1[t]:tau != {F.}:tau.",
			"o2[t]:tau != {T.}:tau.",
			"o2[t]:tau != {F.}:tau.",
			"o1[t]:tau != o2[t]:tau.",
		}) );
	}

	// Extends "one free var, two c1 targets nested in a competing c0" (below)
	// to three competing c1 targets, stressing atomless_choose_value's ladder
	// so later rows are more likely to reach the witness pool. Durable
	// contract only: solves, and substitution verifies.
	TEST_CASE("one free var, three c1 targets nested in a competing c0") {
		CHECK( test_solve_inequality_system({
			"(o1[t]:tau & {o5[t] = o6[t].}:tau) != {F.}:tau.",
			"(o1[t]:tau & {o7[t] = o8[t].}:tau) != {F.}:tau.",
			"(o1[t]:tau & {o9[t] = o10[t].}:tau) != {F.}:tau.",
			"(o1[t]:tau & {o5[t] = o6[t] || o7[t] = o8[t] "
				"|| o9[t] = o10[t].}:tau) "
				"!= {o5[t] = o6[t] || o7[t] = o8[t] "
				"|| o9[t] = o10[t].}:tau.",
		}) );
	}

	TEST_CASE("one free var, disequal to both T and F") {
		CHECK( test_solve_inequality_system({
			"o1[t]:tau != {T.}:tau.",
			"o1[t]:tau != {F.}:tau.",
		}) );
	}

	// Nested-critical shape atomless_choose_value's disjoint-representatives
	// construction must split for: two rows need x to hit distinct halves of
	// a third row's forbidden territory, so a naive union leaves no room
	// without splitting.
	TEST_CASE("one free var, two c1 targets nested in a competing c0") {
		CHECK( test_solve_inequality_system({
			"(o1[t]:tau & {o5[t] = o6[t].}:tau) != {F.}:tau.",
			"(o1[t]:tau & {o7[t] = o8[t].}:tau) != {F.}:tau.",
			"(o1[t]:tau & {o5[t] = o6[t] || o7[t] = o8[t].}:tau) "
				"!= {o5[t] = o6[t] || o7[t] = o8[t].}:tau.",
		}) );
	}

	TEST_CASE("unsat: one inequality is identically zero") {
		CHECK( test_unsat_inequality_system({
			"o1[t]:tau != {T.}:tau.",
			"o1[t]:tau != o1[t]:tau.",
		}) );
	}

	// Regression: solve_inequality_system_atomless's row extraction must
	// canonicalize each bf_neq atom to g != 0, g = l + r -- a caller isn't
	// guaranteed to hand it that shape (table_step_provider.tmpl.h's
	// ocltl_direct_decode_edge feeds verbatim-orientation atoms). Built
	// with tree builders, not a spec-text round-trip.
	tref tau_var_operand(const std::string& name) {
		using tau = tree<node_t>;
		tref eq = get_nso_rr<node_t>(
			tau::get(name + " != {T.}:tau.").value_or(nullptr)).value().main->get();
		tref neq_node = tau::get(eq).first();
		return tau::get(neq_node).first();
	}

	bool check_atomless_solution(const inequality_system<node_t>& sys,
			const solution<node_t>& sol) {
		bool ok = true;
		for (tref eq : sys) ok = ok && check_solution<node_t>(eq, sol);
		return ok;
	}

	TEST_CASE("verbatim atom, zero on the left: not spuriously unsat") {
		using tau = tree<node_t>;
		size_t type_id = get_ba_type_id<node_t>(tau_type<node_t>());
		tref x = tau_var_operand("o1[t]:tau");
		tref a = tau_var_operand("o2[t]:tau");
		tref b = tau_var_operand("o3[t]:tau");
		inequality_system<node_t> sys;
		sys.insert(tau::build_bf_neq(tau::_0(type_id), x)); // 0 != x
		sys.insert(tau::build_bf_neq(x, a));                // x != o2[t]
		sys.insert(tau::build_bf_neq(x, b));                // x != o3[t]
		solver_options options = {
			.splitter_one = node_t::ba::splitter_one(tau_type<node_t>()),
			.mode = solver_mode::general,
			.type_id = type_id
		};
		auto solution_r = solve_inequality_system_atomless<node_t>(sys, options);
		REQUIRE( solution_r.has_value() );
		auto solution = std::move(solution_r).value();
		REQUIRE( solution.has_value() );
		CHECK( check_atomless_solution(sys, solution.value()) );
	}

	TEST_CASE("verbatim atom, x != 1: witness actually satisfies it") {
		using tau = tree<node_t>;
		size_t type_id = get_ba_type_id<node_t>(tau_type<node_t>());
		tref x = tau_var_operand("o1[t]:tau");
		inequality_system<node_t> sys;
		sys.insert(tau::build_bf_neq(x, tau::_1(type_id))); // x != 1
		solver_options options = {
			.splitter_one = node_t::ba::splitter_one(tau_type<node_t>()),
			.mode = solver_mode::general,
			.type_id = type_id
		};
		auto solution_r = solve_inequality_system_atomless<node_t>(sys, options);
		REQUIRE( solution_r.has_value() );
		auto solution = std::move(solution_r).value();
		REQUIRE( solution.has_value() );
		CHECK( check_atomless_solution(sys, solution.value()) );
	}

	TEST_CASE("verbatim atom, general two-sided l != r: witness actually satisfies it") {
		using tau = tree<node_t>;
		size_t type_id = get_ba_type_id<node_t>(tau_type<node_t>());
		tref x = tau_var_operand("o1[t]:tau");
		tref y = tau_var_operand("o2[t]:tau");
		inequality_system<node_t> sys;
		sys.insert(tau::build_bf_neq(x, tau::_1(type_id))); // x != 1
		sys.insert(tau::build_bf_neq(x, tau::_0(type_id))); // x != 0
		sys.insert(tau::build_bf_neq(y, tau::_1(type_id))); // y != 1
		sys.insert(tau::build_bf_neq(y, tau::_0(type_id))); // y != 0
		sys.insert(tau::build_bf_neq(x, y));                // x != y, both non-trivial
		solver_options options = {
			.splitter_one = node_t::ba::splitter_one(tau_type<node_t>()),
			.mode = solver_mode::general,
			.type_id = type_id
		};
		auto solution_r = solve_inequality_system_atomless<node_t>(sys, options);
		REQUIRE( solution_r.has_value() );
		auto solution = std::move(solution_r).value();
		REQUIRE( solution.has_value() );
		CHECK( check_atomless_solution(sys, solution.value()) );
	}

	// Regression: every solved value must be a genuine, serializable BA
	// constant, never a bare free uconst leaked from atomless_choose_
	// value's witness pool. check_solution alone wouldn't catch this (it
	// tolerates a witness-carrying value); the interpreter instead hands
	// solutions straight to serialize_constant, which fails silently on a
	// bare uconst.
	TEST_CASE("solved values are serializable ba constants, not bare witnesses") {
		auto built = build_inequality_system({
			"o1[t]:tau != {T.}:tau.",
			"o1[t]:tau != {F.}:tau.",
			"o2[t]:tau != {T.}:tau.",
			"o2[t]:tau != {F.}:tau.",
			"o1[t]:tau != o2[t]:tau.",
		});
		REQUIRE( built.has_value() );
		const inequality_system<node_t>& system = built.value();
		solver_options options = {
			.splitter_one = node_t::ba::splitter_one(tau_type<node_t>()),
			.mode = solver_mode::general,
			.type_id = find_ba_type<node_t>(*system.begin())
		};
		auto solution_r = solve_inequality_system<node_t>(system, options);
		REQUIRE( solution_r.has_value() );
		auto solution = std::move(solution_r).value();
		REQUIRE( solution.has_value() );
		CHECK( solution.value().size() == 2 );
		for (const auto& [var, value] : solution.value()) {
			std::stringstream ss;
			auto ser = serialize_constant<node_t>(ss, value,
				find_ba_type<node_t>(var));
			bool serialized_ok = ser.has_value() && ser.value();
			CHECK( serialized_ok );
		}
	}

	// Regression: solve_inequality_system_atomless's returned solution keys
	// must compare subtree_equals to the vars as they appear in the input
	// system, not merely by node identity -- table_step_provider.tmpl.h's
	// ocltl_direct_decode_edge relies on this.
	TEST_CASE("solve_inequality_system_atomless: solution keys match the "
	          "input system's own variable nodes") {
		using tau = tree<node_t>;
		size_t type_id = get_ba_type_id<node_t>(tau_type<node_t>());
		tref x = tau_var_operand("o1[t]:tau");
		inequality_system<node_t> sys;
		sys.insert(tau::build_bf_neq(x, tau::_1(type_id)));
		sys.insert(tau::build_bf_neq(x, tau::_0(type_id)));
		solver_options options = {
			.splitter_one = node_t::ba::splitter_one(tau_type<node_t>()),
			.mode = solver_mode::general,
			.type_id = type_id
		};
		auto solution_r = solve_inequality_system_atomless<node_t>(sys, options);
		REQUIRE( solution_r.has_value() );
		auto solution = std::move(solution_r).value();
		REQUIRE( solution.has_value() );
		REQUIRE( solution.value().size() == 1 );
		tref key = solution.value().begin()->first;
		CHECK( tau::subtree_equals(key, x) );
	}

	// A typed zero on the LEFT of a raw bf_xor must reduce like any other
	// zero: 0 XOR x = x. Built with build_bf_xor directly, bypassing
	// operator^'s trivial-case shortcut, to exercise the reducer itself.
	TEST_CASE("reduction: typed zero XOR var reduces to var") {
		using tau = tree<node_t>;
		size_t type_id = get_ba_type_id<node_t>(tau_type<node_t>());
		tref x = tau_var_operand("o1[t]:tau");
		tref zero = tau::_0(type_id);
		tref raw_xor = tau::build_bf_xor(zero, x);
		tref reduced = bf_reduce_canonical<node_t>()(raw_xor).value();
		tref expected = bf_reduce_canonical<node_t>()(x).value();
		CHECK( tau::get(reduced) == tau::get(expected) );
	}

	// Ledger contract: a witness excluding a value ledger_commit_witness
	// pinned is found and satisfies the whole system.
	TEST_CASE("ledger: fast path witness avoids a committed value") {
		using tau = tree<node_t>;
		size_t type_id = get_ba_type_id<node_t>(tau_type<node_t>());
		fresh_element_ledger ledger;
		tref committed = tau_var_operand("{o5[t] = o6[t].}:tau");
		REQUIRE( ledger_commit_witness<node_t>(ledger, committed, type_id).has_value() );
		tref x = tau_var_operand("o1[t]:tau");
		inequality_system<node_t> sys;
		sys.insert(tau::build_bf_neq(x, tau::_1(type_id)));
		sys.insert(tau::build_bf_neq(x, tau::_0(type_id)));
		sys.insert(tau::build_bf_neq(x, committed));
		solver_options options = {
			.splitter_one = node_t::ba::splitter_one(tau_type<node_t>()),
			.mode = solver_mode::general,
			.type_id = type_id,
			.ledger = &ledger
		};
		auto solution_r = solve_inequality_system_atomless<node_t>(sys, options);
		REQUIRE( solution_r.has_value() );
		auto solution = std::move(solution_r).value();
		REQUIRE( solution.has_value() );
		CHECK( check_atomless_solution(sys, solution.value()) );
	}

	// register_committed keeps the history a generator is disjoint from only
	// in DEBUG builds (consult() is the one reader); a release run must not
	// copy every earlier commit on each commit, which is quadratic in the
	// length of the run in time and memory.
	TEST_CASE("ledger: commits keep no per-commit copy of the history") {
		fresh_element_ledger ledger;
		const size_t n = 600;
		std::vector<tref> values;
		for (size_t i = 0; i < n; ++i)
			values.push_back(tau_var_operand("o" + std::to_string(i + 1) + "[t]:tau"));
		for (size_t i = 0; i < n; ++i) {
			// control: indices, membership and lookup are unchanged
			REQUIRE( ledger.register_committed(values[i]) == i );
			REQUIRE( ledger.is_committed(values[i]) );
			REQUIRE( ledger.committed_generator(values[i]) == std::optional<size_t>(i) );
		}
		CHECK( ledger.generators.size() == n );
		CHECK( ledger.committed_index.size() == n );
		size_t kept = 0;
		for (const auto& g : ledger.generators) kept += g.disjoint_from.size();
#ifdef DEBUG
		CHECK( kept == n * (n - 1) / 2 );
#else
		CHECK( kept == 0 );
#endif
	}

	// Committing the same tau constant twice, as the data game does when two
	// outputs take the value of one input, leaves the fresh region as the
	// first commit made it; recomputing it did not finish on this constant.
	TEST_CASE("ledger: committing a value twice") {
		using tau = tree<node_t>;
		size_t type_id = get_ba_type_id<node_t>(tau_type<node_t>());
		tref eq = get_nso_rr<node_t>(tau::get("o9[t]:tau = {<:y> = 0 "
			"&& <:x> != 0 && <:z> != 0 || <:y> != 0 && <:x> != 0 || <:x> = 0 "
			"&& <:z> != 0}:tau.").value_or(nullptr)).value().main->get();
		tref v = tau::get(tau::get(eq).first()).second();
		fresh_element_ledger ledger;
		REQUIRE( ledger_commit_witness<node_t>(ledger, v, type_id).has_value() );
		REQUIRE( ledger.fresh_regions.contains(type_id) );
		tref region = ledger.fresh_regions.at(type_id)->get();
		REQUIRE( ledger_commit_witness<node_t>(ledger, v, type_id).has_value() );
		CHECK( ledger.fresh_regions.at(type_id)->get() == region );
	}

	// The region a commit leaves, and the one a second commit of the same
	// value computes from it (as without the ledger's repeat check), stay
	// small DNFs; the second did not finish when the first kept repeated
	// and absorbed disjuncts.
	TEST_CASE("ledger: the region of a repeated commit stays small") {
		using tau = tree<node_t>;
		// The ledger keeps the values a run commits; inside a run the
		// value read from an input keeps the reading of its constants
		// (run_values_scope), as the interpreter's step has it.
		run_values_scope in_a_step;
		size_t type_id = get_ba_type_id<node_t>(tau_type<node_t>());
		tref eq = get_nso_rr<node_t>(tau::get("o9[t]:tau = {<:y> = 0 "
			"&& <:x> != 0 && <:z> != 0 || <:y> != 0 && <:x> != 0 || <:x> = 0 "
			"&& <:z> != 0}:tau.").value_or(nullptr)).value().main->get();
		tref v = tau::get(tau::get(eq).first()).second();
		auto exclude = [&](tref region) {
			return bf_reduce_canonical<node_t>()(
				(tau::get(region) & ~tau::get(v)).get()).value();
		};
		tref once = exclude(tau::_1(type_id));
		REQUIRE( generated_constant_size<node_t>(once) < 60 );
		tref twice = exclude(once);
		CHECK( generated_constant_size<node_t>(twice) < 60 );
	}

	// A value committed as an sbf output, as a step with outputs of two types
	// does.
	tref sbf_value(const std::string& constant) {
		using tau = tree<node_t>;
		tref eq = get_nso_rr<node_t>(tau::get("o7[t]:sbf = " + constant
			+ ":sbf.").value_or(nullptr)).value().main->get();
		return tau::get(tau::get(eq).first()).second();
	}

	// Restores max_constant_size when a test case leaves.
	struct max_constant_size_guard {
		size_t saved = max_constant_size;
		~max_constant_size_guard() { max_constant_size = saved; }
	};

	TEST_CASE("ledger: a commit of another type leaves the region of a type alone") {
		size_t type_id = get_ba_type_id<node_t>(tau_type<node_t>());
		size_t sbf_id = sbf_type_id<node_t>();
		REQUIRE( type_id != sbf_id );
		fresh_element_ledger ledger;
		REQUIRE( ledger_commit_witness<node_t>(ledger,
			tau_var_operand("{o5[t] = o6[t].}:tau"), type_id).has_value() );
		REQUIRE( ledger.fresh_regions.contains(type_id) );
		tref region = ledger.fresh_regions.at(type_id)->get();
		REQUIRE( ledger_commit_witness<node_t>(ledger, sbf_value("{a}"),
			sbf_id).has_value() );
		CHECK( ledger.fresh_regions.at(type_id)->get() == region );
		REQUIRE( ledger.fresh_regions.contains(sbf_id) );
		for (const auto& [type, h] : ledger.fresh_regions)
			CHECK( find_ba_type<node_t>(h->get()) == type );
	}

	// The fast path of the tau type still mints a tau witness, distinct from
	// the committed tau value, after an sbf value was committed.
	TEST_CASE("ledger: fast path witness after a commit of another type") {
		using tau = tree<node_t>;
		size_t type_id = get_ba_type_id<node_t>(tau_type<node_t>());
		size_t sbf_id = sbf_type_id<node_t>();
		fresh_element_ledger ledger;
		tref committed = tau_var_operand("{o5[t] = o6[t].}:tau");
		REQUIRE( ledger_commit_witness<node_t>(ledger, committed, type_id).has_value() );
		REQUIRE( ledger_commit_witness<node_t>(ledger, sbf_value("{a}"),
			sbf_id).has_value() );
		tref x = tau_var_operand("o1[t]:tau");
		inequality_system<node_t> sys;
		sys.insert(tau::build_bf_neq(x, tau::_1(type_id)));
		sys.insert(tau::build_bf_neq(x, tau::_0(type_id)));
		sys.insert(tau::build_bf_neq(x, committed));
		solver_options options = {
			.splitter_one = node_t::ba::splitter_one(tau_type<node_t>()),
			.mode = solver_mode::general,
			.type_id = type_id,
			.ledger = &ledger
		};
		auto solution_r = solve_inequality_system_atomless<node_t>(sys, options);
		REQUIRE( solution_r.has_value() );
		auto solution = std::move(solution_r).value();
		REQUIRE( solution.has_value() );
		for (const auto& [_, v] : solution.value())
			CHECK( find_ba_type<node_t>(v) == type_id );
		CHECK( check_atomless_solution(sys, solution.value()) );
	}

	// A region past max_constant_size stops the tracking of its own type
	// only: a later commit of another type still starts a region.
	TEST_CASE("ledger: exhausting one type leaves another type tracked") {
		max_constant_size_guard guard;
		size_t type_id = get_ba_type_id<node_t>(tau_type<node_t>());
		size_t sbf_id = sbf_type_id<node_t>();
		fresh_element_ledger ledger;
		max_constant_size = 1;
		REQUIRE( ledger_commit_witness<node_t>(ledger,
			tau_var_operand("{o5[t] = o6[t].}:tau"), type_id).has_value() );
		REQUIRE( ledger.exhausted.contains(type_id) );
		CHECK_FALSE( ledger.fresh_regions.contains(type_id) );
		max_constant_size = guard.saved;
		REQUIRE( ledger_commit_witness<node_t>(ledger, sbf_value("{a}"),
			sbf_id).has_value() );
		CHECK_FALSE( ledger.exhausted.contains(sbf_id) );
		CHECK( ledger.fresh_regions.contains(sbf_id) );
		CHECK( ledger.exhausted.contains(type_id) );
	}

	// max_constant_size is 0 by default, which bounds nothing: no region is
	// dropped for its size, so the values of later steps do not depend on it.
	TEST_CASE("ledger: at the default max_constant_size a region stays tracked") {
		REQUIRE( max_constant_size == 0 );
		size_t type_id = get_ba_type_id<node_t>(tau_type<node_t>());
		size_t sbf_id = sbf_type_id<node_t>();
		fresh_element_ledger ledger;
		REQUIRE( ledger_commit_witness<node_t>(ledger,
			tau_var_operand("{G (o5[t] = o6[t]).}:tau"), type_id).has_value() );
		CHECK( ledger.fresh_regions.contains(type_id) );
		REQUIRE( ledger_commit_witness<node_t>(ledger, sbf_value("{a}"),
			sbf_id).has_value() );
		CHECK( ledger.fresh_regions.contains(sbf_id) );
		CHECK( ledger.fresh_regions.contains(type_id) );
		CHECK( ledger.exhausted.empty() );
	}

	// At the default the fast path mints a witness, and it avoids the
	// committed value.
	TEST_CASE("ledger: fast path witness at the default max_constant_size") {
		using tau = tree<node_t>;
		REQUIRE( max_constant_size == 0 );
		size_t type_id = get_ba_type_id<node_t>(tau_type<node_t>());
		fresh_element_ledger ledger;
		tref committed = tau_var_operand("{G (o5[t] = o6[t]).}:tau");
		REQUIRE( ledger_commit_witness<node_t>(ledger, committed, type_id).has_value() );
		tref x = tau_var_operand("o1[t]:tau");
		inequality_system<node_t> sys;
		sys.insert(tau::build_bf_neq(x, tau::_1(type_id)));
		sys.insert(tau::build_bf_neq(x, tau::_0(type_id)));
		sys.insert(tau::build_bf_neq(x, committed));
		solver_options options = {
			.splitter_one = node_t::ba::splitter_one(tau_type<node_t>()),
			.mode = solver_mode::general,
			.type_id = type_id,
			.ledger = &ledger
		};
		auto solution_r = solve_inequality_system_atomless<node_t>(sys, options);
		REQUIRE( solution_r.has_value() );
		auto solution = std::move(solution_r).value();
		REQUIRE( solution.has_value() );
		CHECK( check_atomless_solution(sys, solution.value()) );
	}

	// At the default the general path builds the value: set to 1,
	// max_constant_size made it give up, solve answering that no solution
	// was found within the budget.
	TEST_CASE("atomless witness at the default max_constant_size") {
		using tau = tree<node_t>;
		REQUIRE( max_constant_size == 0 );
		size_t type_id = get_ba_type_id<node_t>(tau_type<node_t>());
		tref x = tau_var_operand("o1[t]:tau");
		tref y = tau_var_operand("o2[t]:tau");
		inequality_system<node_t> sys;
		sys.insert(tau::build_bf_neq(x, tau::_0(type_id)));
		sys.insert(tau::build_bf_neq(x, tau::_1(type_id)));
		sys.insert(tau::build_bf_neq(x, y));
		sys.insert(tau::build_bf_neq(y, tau_var_operand(
			"{G (o5[t] = o6[t]).}:tau")));
		solver_options options = {
			.splitter_one = node_t::ba::splitter_one(tau_type<node_t>()),
			.mode = solver_mode::general,
			.type_id = type_id
		};
		auto solution_r = solve_inequality_system_atomless<node_t>(sys, options);
		REQUIRE( solution_r.has_value() );
		auto solution = std::move(solution_r).value();
		REQUIRE( solution.has_value() );
		CHECK( check_atomless_solution(sys, solution.value()) );
	}

	// Ledger contract: three successive calls sharing a ledger each exclude
	// every earlier call's witness, pinning cross-call distinctness and its
	// transitivity across the third call.
	TEST_CASE("ledger: cross-call distinctness pins transitivity across "
	          "three calls") {
		using tau = tree<node_t>;
		size_t type_id = get_ba_type_id<node_t>(tau_type<node_t>());
		fresh_element_ledger ledger;
		solver_options options = {
			.splitter_one = node_t::ba::splitter_one(tau_type<node_t>()),
			.mode = solver_mode::general,
			.type_id = type_id,
			.ledger = &ledger
		};

		tref x1 = tau_var_operand("o1[t]:tau");
		inequality_system<node_t> sys1;
		sys1.insert(tau::build_bf_neq(x1, tau::_1(type_id)));
		sys1.insert(tau::build_bf_neq(x1, tau::_0(type_id)));
		auto sol1_r = solve_inequality_system_atomless<node_t>(sys1, options);
		REQUIRE( sol1_r.has_value() );
		auto sol1 = std::move(sol1_r).value();
		REQUIRE( sol1.has_value() );
		REQUIRE( sol1->size() == 1 );
		tref w1 = sol1->begin()->second;
		CHECK( check_atomless_solution(sys1, sol1.value()) );
		REQUIRE( ledger_commit_witness<node_t>(ledger, w1, type_id).has_value() );

		tref x2 = tau_var_operand("o2[t]:tau");
		inequality_system<node_t> sys2;
		sys2.insert(tau::build_bf_neq(x2, tau::_1(type_id)));
		sys2.insert(tau::build_bf_neq(x2, tau::_0(type_id)));
		sys2.insert(tau::build_bf_neq(x2, w1));
		auto sol2_r = solve_inequality_system_atomless<node_t>(sys2, options);
		REQUIRE( sol2_r.has_value() );
		auto sol2 = std::move(sol2_r).value();
		REQUIRE( sol2.has_value() );
		tref w2 = sol2->begin()->second;
		CHECK( check_atomless_solution(sys2, sol2.value()) );
		REQUIRE( ledger_commit_witness<node_t>(ledger, w2, type_id).has_value() );

		tref x3 = tau_var_operand("o3[t]:tau");
		inequality_system<node_t> sys3;
		sys3.insert(tau::build_bf_neq(x3, tau::_1(type_id)));
		sys3.insert(tau::build_bf_neq(x3, tau::_0(type_id)));
		sys3.insert(tau::build_bf_neq(x3, w1));
		sys3.insert(tau::build_bf_neq(x3, w2));
		auto sol3_r = solve_inequality_system_atomless<node_t>(sys3, options);
		REQUIRE( sol3_r.has_value() );
		auto sol3 = std::move(sol3_r).value();
		REQUIRE( sol3.has_value() );
		CHECK( check_atomless_solution(sys3, sol3.value()) );
	}

	// External (non-ledger) constants are still verified, and excluding a
	// constant and its complement -- a genuine region collapse, a & ~a = 0
	// -- forces a fallback to the ladder rather than an unsound witness.
	TEST_CASE("ledger: external exclusions verified; region collapse falls "
	          "back") {
		using tau = tree<node_t>;
		size_t type_id = get_ba_type_id<node_t>(tau_type<node_t>());
		fresh_element_ledger ledger;
		solver_options options = {
			.splitter_one = node_t::ba::splitter_one(tau_type<node_t>()),
			.mode = solver_mode::general,
			.type_id = type_id,
			.ledger = &ledger
		};

		tref a = tau_var_operand("{o5[t] = o6[t].}:tau");
		tref x = tau_var_operand("o1[t]:tau");
		inequality_system<node_t> sys;
		sys.insert(tau::build_bf_neq(x, tau::_1(type_id)));
		sys.insert(tau::build_bf_neq(x, tau::_0(type_id)));
		sys.insert(tau::build_bf_neq(x, a));
		auto sol_r = solve_inequality_system_atomless<node_t>(sys, options);
		REQUIRE( sol_r.has_value() );
		auto sol = std::move(sol_r).value();
		REQUIRE( sol.has_value() );
		CHECK( check_atomless_solution(sys, sol.value()) );

		tref not_a = bf_reduce_canonical<node_t>()((~tau::get(a)).get()).value();
		tref y = tau_var_operand("o2[t]:tau");
		inequality_system<node_t> sys2;
		sys2.insert(tau::build_bf_neq(y, tau::_1(type_id)));
		sys2.insert(tau::build_bf_neq(y, tau::_0(type_id)));
		sys2.insert(tau::build_bf_neq(y, a));
		sys2.insert(tau::build_bf_neq(y, not_a));
		auto sol2_r = solve_inequality_system_atomless<node_t>(sys2, options);
		REQUIRE( sol2_r.has_value() );
		auto sol2 = std::move(sol2_r).value();
		REQUIRE( sol2.has_value() );
		CHECK( check_atomless_solution(sys2, sol2.value()) );
	}

	// Non-exclusion-shaped rows decline the ledger fast path (not this row
	// shape) and still solve correctly via the disjoint-representatives
	// ladder, ledger set or not.
	TEST_CASE("ledger set but system not exclusion-shaped: ladder still "
	          "solves") {
		auto built = build_inequality_system({
			"(o1[t]:tau & {o5[t] = o6[t].}:tau) != {F.}:tau.",
			"(o1[t]:tau & {o7[t] = o8[t].}:tau) != {F.}:tau.",
			"(o1[t]:tau & {o5[t] = o6[t] || o7[t] = o8[t].}:tau) "
				"!= {o5[t] = o6[t] || o7[t] = o8[t].}:tau.",
		});
		REQUIRE( built.has_value() );
		const inequality_system<node_t>& system = built.value();
		fresh_element_ledger ledger;
		solver_options options = {
			.splitter_one = node_t::ba::splitter_one(tau_type<node_t>()),
			.mode = solver_mode::general,
			.type_id = find_ba_type<node_t>(*system.begin()),
			.ledger = &ledger
		};
		auto solution_r = solve_inequality_system_atomless<node_t>(system, options);
		REQUIRE( solution_r.has_value() );
		auto solution = std::move(solution_r).value();
		REQUIRE( solution.has_value() );
		for (tref eq : system) CHECK( check_solution<node_t>(eq, solution.value()) );
	}
}

// A value given up for passing max_constant_size leaves the answer open: solve
// fails with the budget's code::solver_error, never with a candidate as the
// extreme and never with the code::unsat of a system without solutions alone.
TEST_SUITE("solve past max_constant_size") {

	// Restores max_constant_size when a test case leaves.
	struct max_constant_size_guard {
		size_t saved = max_constant_size;
		~max_constant_size_guard() { max_constant_size = saved; }
	};

	// Below {a b} the first clause has solutions ({a b c}, and so on down),
	// so there is no minimum; above {a b'} there is no maximum.
	const std::string below
		= "x:sbf != 0 && x:sbf != {a}:sbf || x:sbf = {a b}:sbf.";
	const std::string above
		= "x:sbf != 1 && x:sbf != {a}:sbf || x:sbf = {a b'}:sbf.";
	const std::string some = "x:sbf != 0 && x:sbf != 1 && x:sbf != {a}:sbf.";

	void check_budget_error(const std::string& system, solver_mode mode) {
		auto s = test_solve_result(system,
			test_solve_options(sbf_type<node_t>(), mode));
		const std::string text = report_text_of(s);
		INFO( text );
		CHECK_FALSE( s.has_value() );
		CHECK( report_has_code(s.report(), code::solver_error) );
		CHECK( text.find("passed the constant size budget")
			!= std::string::npos );
	}

	TEST_CASE("minimum and maximum past the budget are the budget error") {
		max_constant_size_guard guard;
		for (size_t budget : { size_t{ 1 }, size_t{ 3 } }) {
			CAPTURE( budget );
			max_constant_size = budget;
			check_budget_error(below, solver_mode::minimum);
			check_budget_error(above, solver_mode::maximum);
		}
	}

	TEST_CASE("general mode past the budget is the budget error") {
		max_constant_size_guard guard;
		max_constant_size = 1;
		check_budget_error(some, solver_mode::general);
	}

	TEST_CASE("without the budget: no minimum, no maximum, a solution") {
		max_constant_size_guard guard;
		max_constant_size = 0;
		CHECK( test_no_extreme_min(below, sbf_type<node_t>()) );
		CHECK( test_no_extreme_max(above, sbf_type<node_t>()) );
		CHECK( test_solve(some, sbf_type<node_t>()) );
	}
}
