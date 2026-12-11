// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_bool_only_helpers.h"
#include "execution.h"

namespace {

rewriter::rule swap_rule(tref from, tref to) {
	return { tau::geth(from), tau::geth(to) };
}

tref bf_var(const char* name) {
	return build_bf_variable<node_t>(name, tau_type_id<node_t>());
}

// Runs @p rewrite as a command with a time limit of 1 s and returns the
// limit it reached; none when it returned.
template <typename F>
limit_kind under_time_limit(F&& rewrite) {
	const size_t saved = time_limit_param;
	time_limit_param = 1;
	limit_kind reached = limit_kind::none;
	{
		limits_scope command;
		try { (void) rewrite(); }
		catch (const limit_reached& e) { reached = e.kind; }
	}
	time_limit_param = saved;
	return reached;
}

// Sets max-rewrite-rounds, which bounds nothing, for one scope: a rewrite
// that needs more rounds still reaches its fixpoint or the time limit.
struct rewrite_rounds_set {
	size_t saved = max_rewrite_rounds;
	explicit rewrite_rounds_set(size_t n) { max_rewrite_rounds = n; }
	~rewrite_rounds_set() { max_rewrite_rounds = saved; }
};

} // namespace

TEST_SUITE("execution: steps") {

	TEST_CASE("empty steps returns input unchanged") {
		tref x = bf_var("x");
		steps<node_t, step<node_t>> s(std::vector<step<node_t>>{});
		CHECK( s(x) == x );
	}

	TEST_CASE("applies libraries in order") {
		tref x = bf_var("x"), y = bf_var("y"), z = bf_var("z");
		step<node_t> x_to_y({ swap_rule(x, y) });
		step<node_t> y_to_z({ swap_rule(y, z) });
		steps<node_t, step<node_t>> s({ x_to_y, y_to_z });
		CHECK( s(x) == z );
	}
}

TEST_SUITE("execution: repeat_once") {

	TEST_CASE("applies each library exactly once") {
		tref x = bf_var("x"), y = bf_var("y");
		step<node_t> x_to_y({ swap_rule(x, y) });
		repeat_once<node_t, step<node_t>> once(x_to_y);
		CHECK( once(x) == y );
		// applying to an already-stable input does not oscillate back
		CHECK( once(y) == y );
	}
}

TEST_SUITE("execution: repeat_each") {

	TEST_CASE("repeats a single library until it stops changing") {
		tref x = bf_var("x"), y = bf_var("y"), z = bf_var("z");
		step<node_t> lib({ swap_rule(x, y), swap_rule(y, z) });
		repeat_each<node_t, step<node_t>> re(lib);
		auto res = re(x);
		REQUIRE( res.has_value() );
		CHECK( res.value() == z );
	}

	// x to y to z takes rounds past the first, and max-rewrite-rounds 1
	// stops none of them.
	TEST_CASE("max-rewrite-rounds does not stop a rewrite short of its fixpoint") {
		rewrite_rounds_set one(1);
		tref x = bf_var("x"), y = bf_var("y"), z = bf_var("z");
		step<node_t> x_to_y({ swap_rule(x, y) });
		step<node_t> y_to_z({ swap_rule(y, z) });
		repeat_each<node_t, step<node_t>> re(
			steps<node_t, step<node_t>>({ x_to_y, y_to_z }));
		auto res = re(x);
		REQUIRE( res.has_value() );
		CHECK( res.value() == z );
	}

	// `x -> x'` grows the formula every application and never repeats a
	// state, so it has no result: it runs until the time limit of the
	// command, and max-rewrite-rounds 1 does not end it sooner. Hooks stay
	// off: with them on, the double negation folds away and the rewrite
	// oscillates.
	TEST_CASE("ever-growing rewrite runs until the time limit") {
		use_hooks_guard<node_t> g(false);
		rewrite_rounds_set one(1);
		tref x = bf_var("x");
		step<node_t> grow({ swap_rule(x, build_bf_neg<node_t>(x)) });
		repeat_each<node_t, step<node_t>> re(grow);
		CHECK( under_time_limit([&] { return re(x); })
			== limit_kind::time );
	}
}

TEST_SUITE("execution: repeat_all") {

	// RR-2: repeat_all's visited set was declared but never used and the
	// whole sequence was applied twice per round, risking a hang on a
	// period-2+ oscillating sequence or an ever-growing rewrite. A pair of
	// mutually-inverse rules (x -> y, y -> x) does not reproduce this: a
	// full cycle composed within a single round always cancels back to
	// its start, so it never exercises the bug regardless of the fix.
	// Constructing a genuine round-level cycle needs a single
	// capture-based rule whose output keeps re-matching its own pattern
	// (e.g. swapping the operands of a commutative connective), which is
	// beyond what a simple regression test can safely and quickly set up.
	// repeat_all::operator() now guards both failure modes directly:
	// cycles via visited, and unbounded growth by the limits of the
	// command.
	TEST_CASE("reaches a fixpoint across the whole sequence") {
		tref x = bf_var("x"), y = bf_var("y"), z = bf_var("z");
		step<node_t> x_to_y({ swap_rule(x, y) });
		step<node_t> y_to_z({ swap_rule(y, z) });
		steps<node_t, step<node_t>> s({ x_to_y, y_to_z });
		repeat_all<node_t, step<node_t>> ra(s);
		auto res = ra(x);
		REQUIRE( res.has_value() );
		CHECK( res.value() == z );
	}

	// Regression test for issue 36. `x -> x'` rewrites the x inside its own
	// output, so every round produces a strictly larger formula and no
	// state is ever revisited: the visited-set cycle check cannot fire.
	// Such a rewrite has no result, and no half-rewritten formula may be
	// returned as one: it runs until a limit of the command, here the time
	// limit, and no step cap cuts it short: max-rewrite-rounds 1 bounds
	// nothing.
	//
	// Hooks have to be off for the whole case: with them on, the
	// construction hook folds each new double negation away, so the rewrite
	// oscillates between x and x' instead of growing and is caught by
	// visited -- the other failure mode, not this one.
	TEST_CASE("ever-growing rewrite runs until the time limit") {
		use_hooks_guard<node_t> g(false);
		rewrite_rounds_set one(1);
		tref x = bf_var("x");
		step<node_t> grow({ swap_rule(x, build_bf_neg<node_t>(x)) });
		repeat_all<node_t, step<node_t>> ra(grow);
		CHECK( under_time_limit([&] { return ra(x); })
			== limit_kind::time );
	}
}
