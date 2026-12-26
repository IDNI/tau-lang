// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include <sstream>

#include "test_init.h"
#include "test_bool_only_helpers.h"
#include "nso_rr.h"

TEST_SUITE("nso_rr unit tests") {

	TEST_CASE("nso_rr_apply: simple fixed-point loop unfolds") {
		const char* sample =
			"g[n](x) := !g[n-1](x)."
			"g[0](x) := T."
			"g(x).";

		auto maybe = get_nso_rr(sample);
		CHECK( maybe.has_value() );
		auto rr = maybe.value();

		// apply recurrence relations
		auto applied = nso_rr_apply<node_t>(rr);

		CHECK( applied.has_value() );
		// the result should be a wff (boolean formula) at its root
		CHECK( tau::get(applied.value()).is(tau::wff) );
	}

	TEST_CASE("nso_rr_apply: transform ref args to captures and substitute") {
		// A recurrence that uses a variable as a ref-arg should be transformed
		// so that variables in ref args become captures. This exercises the
		// transform_ref_args_to_captures / apply substitution path.
		const char* sample =
			"f(Y) := Y = 0."  // body uses variable Y
			"f(x).";

		auto maybe = get_nso_rr(sample);
		CHECK( maybe.has_value() );
		auto rr = maybe.value();

		auto applied = nso_rr_apply<node_t>(rr);
		CHECK( applied.has_value() );

		// The applied main should contain a bf (boolean formula) reference or body
		CHECK( ((tt(applied.value()) | tau::bf).has_value()
			|| (tt(applied.value()) | tau::bf_eq).has_value()) );
	}

	// The expansion of a spec's local definitions used to stop on the first
	// state it saw twice and return it, whether that was a fixpoint or a
	// cycle. Definitions that call each other in a circle left a call in
	// the formula that looked like an expanded one, an opaque atom to every
	// later step. Such a cycle is an error that blames the definitions.
	TEST_CASE("nso_rr_apply: circular definitions are refused") {
		auto maybe = get_nso_rr(
			"a136(x) := b136(x)."
			"b136(x) := a136(x)."
			"a136(y).");
		REQUIRE( maybe.has_value() );
		auto applied = nso_rr_apply<node_t>(maybe.value());
		CHECK( !applied.has_value() );
	}

	TEST_CASE("nso_rr_apply: an identity rule cycles only at a matching call") {
		for (bool matching : { true, false }) {
			auto maybe = get_nso_rr(matching
				? "self136(x) := self136(x). self136(y)."
				: "self136(x) := self136(x). other136(y).");
			REQUIRE( maybe.has_value() );
			auto applied = nso_rr_apply<node_t>(maybe.value());
			CHECK( applied.has_value() == !matching );
		}
	}

	// A cycle of two rounds: the call and its negation alternate, as the
	// construction hook folds the double negation away.
	TEST_CASE("nso_rr_apply: a cycle through the negation is refused") {
		use_hooks_guard<node_t> g(true);
		auto maybe = get_nso_rr(
			"f136(x) := !f136(x)."
			"f136(y).");
		REQUIRE( maybe.has_value() );
		auto applied = nso_rr_apply<node_t>(maybe.value());
		CHECK( !applied.has_value() );
	}

	// The same cycle with the hooks off, as the time check of a
	// specification expands it: the double negations stay in the tree, so
	// no tree repeats, and the expansion is a cycle up to `!!p = p` only.
	TEST_CASE("nso_rr_apply: a cycle through the negation is refused "
		"with the hooks off")
	{
		auto maybe = get_nso_rr(
			"f136(x) := !f136(x)."
			"f136(y).");
		REQUIRE( maybe.has_value() );
		use_hooks_guard<node_t> g(false);
		auto applied = nso_rr_apply<node_t>(maybe.value());
		REQUIRE( !applied.has_value() );
		std::ostringstream message;
		applied.print(message);
		CHECK( message.str().find("comes back to itself") != std::string::npos );
	}

	// Control: with the hooks off, a double negation that two definitions
	// build is no cycle, and the expansion ends.
	TEST_CASE("nso_rr_apply: a double negation through two definitions "
		"still expands with the hooks off")
	{
		auto maybe = get_nso_rr(
			"g136(x) := !h136(x)."
			"h136(x) := !(x = 0)."
			"g136(y).");
		REQUIRE( maybe.has_value() );
		use_hooks_guard<node_t> g(false);
		auto applied = nso_rr_apply<node_t>(maybe.value());
		REQUIRE( applied.has_value() );
		CHECK( tau::get(applied.value()).find_top(
			is<node_t, tau::ref>) == nullptr );
	}

	// A recurrence expanded with the hooks off, as the time check of a
	// specification expands it, reaches its base rule: the index n - 1 of
	// q137[2] is 1, not the shift 2 - 1, which no rule but q137[n] matches
	// and which grew by one shift each round without end.
	TEST_CASE("nso_rr_apply: a recurrence reaches its base rule with the "
		"hooks off")
	{
		auto maybe = get_nso_rr(
			"q137[n](x) := q137[n-1](x)."
			"q137[0](x) := x = 0."
			"q137[2](y).");
		REQUIRE( maybe.has_value() );
		use_hooks_guard<node_t> g(false);
		auto applied = nso_rr_apply<node_t>(maybe.value());
		REQUIRE( applied.has_value() );
		CHECK( tau::get(applied.value()).find_top(
			is<node_t, tau::ref>) == nullptr );
	}

	// The shift hook folds a shift of a shift, (n - 1) - 1, to n - 2, with
	// the hooks off as with them on: a rule p[n] matching a call at n - 1
	// (a definition body's call, written out for the time check) builds
	// one. A Devel build asserted that the operand is a variable.
	TEST_CASE("shift hook: a shift of a shift is one shift") {
		for (bool hooks : { true, false }) {
			use_hooks_guard<node_t> g(hooks);
			tref inner = tau::build_shift(std::string("n"), 1);
			tref s = tau::get(tau::shift, { inner, tau::get_num(1) });
			REQUIRE( s != nullptr );
			REQUIRE( tau::get(s).is(tau::shift) );
			CHECK( tau::get(s)[0].is(tau::variable) );
			CHECK( tau::get(s)[1].get_num() == 2 );
		}
	}

	// A negative integer index (a call written p[-1](y), matched by p[n])
	// less a number is below 0: no rule step, as 0 - 1 is. It asserted in
	// a Devel build on the integer operand.
	TEST_CASE("shift hook: a negative index less a number is no index") {
		for (bool hooks : { true, false }) {
			use_hooks_guard<node_t> g(hooks);
			CHECK( tau::get(tau::shift, { tau::get_integer(-1),
				tau::get_num(1) }) == nullptr );
			CHECK( tau::get(tau::shift, { tau::get_integer(0),
				tau::get_num(1) }) == nullptr );
			tref one = tau::get(tau::shift, { tau::get_integer(2),
				tau::get_num(1) });
			REQUIRE( one != nullptr );
			CHECK( tau::get(one).is(tau::integer) );
			CHECK( tau::get(one).get_integer() == 1 );
		}
	}

	// Control: a chain of definitions that ends in a body is expanded.
	TEST_CASE("nso_rr_apply: a chain of definitions still expands") {
		auto maybe = get_nso_rr(
			"c136(x) := d136(x)."
			"d136(x) := x = 0."
			"c136(y).");
		REQUIRE( maybe.has_value() );
		auto applied = nso_rr_apply<node_t>(maybe.value());
		REQUIRE( applied.has_value() );
		CHECK( tau::get(applied.value()).find_top(
			is<node_t, tau::ref>) == nullptr );
	}
}

struct rule_counting_guard {
	bool previous;
	rule_counting_guard() : previous(rule_counting) { rule_counting = true; }
	~rule_counting_guard() { rule_counting = previous; }
};

// nso_rr_apply(rules, n) skips a definition whose head signature occurs
// nowhere in the formula. A definition reached only through another
// definition's body must still fire, whichever order the rules come in.
TEST_SUITE("definition expansion skips absent heads (#135)") {

	// Applies @p spec's definitions with rule counting on and returns
	// the expanded main plus the per-rule application counts.
	static std::pair<tref, std::unordered_map<std::string, size_t>>
		apply_counted(const rr<node_t>& spec)
	{
		rule_apply_counts<node_t>().clear();
		rule_hit_counts<node_t>().clear();
		auto applied = [&] {
			rule_counting_guard counting;
			return nso_rr_apply<node_t>(spec);
		}();
		auto counts = rule_apply_counts<node_t>();
		rule_apply_counts<node_t>().clear();
		rule_hit_counts<node_t>().clear();
		REQUIRE( applied.has_value() );
		return { applied.value(), counts };
	}

	static std::pair<tref, std::unordered_map<std::string, size_t>>
		apply_counted(const char* sample)
	{
		auto maybe = get_nso_rr(sample);
		REQUIRE( maybe.has_value() );
		return apply_counted(maybe.value());
	}

	TEST_CASE("counting survives a nested expansion and a time limit") {
		auto spec = get_nso_rr("counter(x) := x = 0. counter(y).");
		REQUIRE(spec.has_value());
		struct restore_state {
			bool saved = rule_counting;
			uint32_t polls = limits_countdown;
			~restore_state() {
				rule_counting = saved;
				limits_countdown = polls;
			}
		} restore;
		rule_counting = true;
		apply_counted(spec.value());
		const bool nested = rule_counting;
		rule_counting = false;
		limit_kind reached = limit_kind::none;
		{
			// Expire after parsing so the exception leaves the
			// counted part of the helper.
			limits_scope command;
			limits().deadline = limits_state::clock::now();
			limits_countdown = 1;
			try { apply_counted(spec.value()); }
			catch (const limit_reached& e) { reached = e.kind; }
		}
		const bool after_limit = rule_counting;
		CHECK(nested);
		CHECK(reached == limit_kind::time);
		CHECK_FALSE(after_limit);
	}

	static bool applied_rule_named(
		const std::unordered_map<std::string, size_t>& counts,
		const std::string& head)
	{
		for (const auto& [name, count] : counts)
			if (name.starts_with(head) && count) return true;
		return false;
	}

	static bool has_ref(tref n) {
		return tau::get(n).find_top(is<node_t, tau::ref>) != nullptr;
	}

	TEST_CASE("a definition whose head is absent is never attempted") {
		auto [fm, counts] = apply_counted(
			"k135a(x) := x = 0."
			"u135a(x) := x = 1."
			"k135a(y).");
		CHECK( !has_ref(fm) );
		CHECK( applied_rule_named(counts, "k135a(") );
		CHECK( !applied_rule_named(counts, "u135a(") );
	}

	TEST_CASE("a head introduced by an earlier rule still fires") {
		// g135b calls h135b; h135b comes later in rule order, so it
		// becomes eligible in the same round g135b is expanded.
		auto [fm, counts] = apply_counted(
			"g135b(x) := h135b(x)."
			"h135b(x) := x = 0."
			"g135b(y).");
		CHECK( !has_ref(fm) );
		CHECK( applied_rule_named(counts, "h135b(") );
	}

	TEST_CASE("a head introduced by a later rule fires next round") {
		auto [fm, counts] = apply_counted(
			"h135c(x) := x = 0."
			"m135c(x) := h135c(x)."
			"g135c(x) := m135c(x)."
			"g135c(y).");
		CHECK( !has_ref(fm) );
	}

	TEST_CASE("arities of one symbol are told apart") {
		auto [fm, counts] = apply_counted(
			"f135d(x) := x = 0."
			"f135d(x, y) := x = y."
			"f135d(z, w).");
		CHECK( !has_ref(fm) );
		// only the binary head occurs, so the unary one is skipped
		size_t unary = 0, binary = 0;
		for (const auto& [name, count] : counts) {
			if (!name.starts_with("f135d(")) continue;
			(name.find(',') < name.find(":=") ? binary : unary)
								+= count;
		}
		CHECK( binary > 0 );
		CHECK( unary == 0 );
	}

	TEST_CASE("recurrences with offsets still unfold") {
		auto [fm, counts] = apply_counted(
			"r135e[n](x) := !r135e[n-1](x)."
			"r135e[0](x) := x = 0."
			"r135e[2](y).");
		CHECK( !has_ref(fm) );
	}
}

// A call has one rule, which its name, its indexes and its arguments tell
// (expansion_rules::rule_of), whatever the order of the rules and whatever
// round brings the call in.
TEST_SUITE("the rule of a call") {

	// The call and the rules of @p sample as an expansion reads them.
	static std::pair<rr<node_t>, std::shared_ptr<const expansion_rules<node_t>>>
		read(const std::string& sample)
	{
		auto spec = get_nso_rr(sample.c_str());
		REQUIRE_MESSAGE(spec.has_value(), sample);
		auto rr = transform_ref_args_to_captures<node_t>(spec.value());
		return { rr, rules_of<node_t>(rr.rec_relations) };
	}

	static rule_fit fit_of(const std::string& sample) {
		const auto [rr, rules] = read(sample);
		return rules->fit_of(rr.main->get());
	}

	// The expanded formula of @p sample, or nullptr when it is refused.
	static tref expanded(const std::string& sample) {
		auto spec = get_nso_rr(sample.c_str());
		REQUIRE_MESSAGE(spec.has_value(), sample);
		auto applied = nso_rr_apply<node_t>(spec.value());
		return applied.has_value() ? applied.value() : nullptr;
	}

	TEST_CASE("a repeated parameter takes equal arguments") {
		const std::string h = "hv(x,x) := T. hv(x,y) := F. ";
		CHECK(tau::get(expanded(h + "hv(0,0).")).equals_T());
		CHECK(tau::get(expanded(h + "hv(0,1).")).equals_F());
		// equal, and different, for every value of a
		CHECK(tau::get(expanded(h + "hv(a, a | a).")).equals_T());
		CHECK(tau::get(expanded(h + "hv(a, a').")).equals_F());
		CHECK(tau::get(expanded(h + "hv(a & b, b & a).")).equals_T());
		// some values only
		CHECK(expanded(h + "hv(a, b).") == nullptr);
		CHECK(expanded(h + "hv(a, 0).") == nullptr);
		// so may be two uninterpreted constants, and a call of a name
		// that is not defined
		CHECK(expanded(h + "hv(<:c>, <:d>).") == nullptr);
		CHECK(expanded(h + "hv(uv(0), 0).") == nullptr);
		CHECK(tau::get(expanded(h + "hv(uv(0), uv(0)).")).equals_T());
	}

	// A call is short for its body, so the arguments are the bodies, whichever
	// rules come first.
	TEST_CASE("calls in the arguments are written out first") {
		const std::vector<std::string> rules{ "ho(x,x) := T. ",
			"ho(x,y) := F. ", "fo(z) := go(z). ", "go(z) := z. " };
		std::vector<size_t> order{ 0, 1, 2, 3 };
		do {
			std::string sample;
			for (size_t i : order) sample += rules[i];
			CAPTURE(sample);
			CHECK(tau::get(expanded(sample + "ho(fo(0),0).")).equals_T());
			CHECK(tau::get(expanded(sample + "ho(fo(1),0).")).equals_F());
			CHECK(tau::get(expanded(sample + "ho(fo(a),a).")).equals_T());
		} while (std::ranges::next_permutation(order).found);
	}

	// A fixed point in the argument has its value before the rule is told, in
	// the formula and in a body.
	TEST_CASE("a fixed point in an argument is calculated first") {
		const std::string rules = "hp(x,x) := T. hp(x,y) := F. "
			"cp[0](x) := 0. cp[n](x) := cp[n-1](x). "
			"pp(y) := hp(cp(y), 0). ";
		CHECK(tau::get(expanded(rules + "hp(cp(1), 0).")).equals_T());
		CHECK(tau::get(expanded(rules + "pp(1).")).equals_T());
		CHECK(tau::get(expanded(rules + "hp(cp(1), 1).")).equals_F());
	}

	TEST_CASE("a definition hands equal arguments on") {
		const std::string rules = "hq(x,x) := T. hq(x,y) := F. "
			"qq(x) := hq(x,x). rq(x,y) := hq(x,y). ";
		CHECK(tau::get(expanded(rules + "all y qq(y).")).equals_T());
		CHECK(tau::get(expanded(rules + "all y rq(y,y).")).equals_T());
		CHECK(tau::get(expanded(rules + "all y ex z rq(y,y').")).equals_F());
		CHECK(expanded(rules + "all y rq(y,0).") == nullptr);
	}

	TEST_CASE("what the arguments leave in doubt is told") {
		const std::string h = "hw(x,x) := T. hw(x,y) := F. "
			"fw(z) := z. cw[0](x) := 0. cw[n](x) := cw[n-1](x). ";
		CHECK(fit_of(h + "hw(0,0).") == rule_fit::takes);
		CHECK(fit_of(h + "hw(fw(0),0).") == rule_fit::waits);
		CHECK(fit_of(h + "hw(cw(0),0).") == rule_fit::waits);
		CHECK(fit_of(h + "hw(a,b).") == rule_fit::open);
		// whatever the call in both is
		CHECK(fit_of(h + "hw(fw(a),fw(a)).") == rule_fit::takes);
		CHECK(fit_of("kw(x) := T. uw(0).") == rule_fit::no);
	}

	// Of the rules of one name the more specific one is asked first: fewer
	// index variables, then more parameters repeated, then the first defined.
	TEST_CASE("the more specific rule is asked first") {
		CHECK(tau::get(expanded("ea(x,x,y) := T. ea(x,y,y) := F. "
			"ea(x,y,z) := F. ea(0,0,0).")).equals_T());
		CHECK(tau::get(expanded("eb(x,y,y) := F. eb(x,x,y) := T. "
			"eb(x,y,z) := T. eb(0,0,0).")).equals_F());
		CHECK(tau::get(expanded("ec(x,y,z) := F. ec(x,x,y) := F. "
			"ec(x,x,x) := T. ec(1,1,1).")).equals_T());
		// ed[2] at 2, brought in by a body, has its own rule
		for (const char* sample : {
			"ed[2](x) := F. edb(x) := ed[2](x). ed[n](x) := T. edb(y).",
			"ed[n](x) := T. edb(x) := ed[2](x). ed[2](x) := F. edb(y)." })
				CHECK(tau::get(expanded(sample)).equals_F());
	}

	// The step back of a body below index 0 is no body: the next rule is asked.
	TEST_CASE("a rule says nothing where it steps back below 0") {
		const std::string rules = "ef[n](x,x) := ef[n-2](x,x). "
			"ef[n](x,y) := T. ";
		CHECK(tau::get(expanded(rules + "ef[1](0,0).")).equals_T());
		CHECK(tau::get(expanded(rules + "ef[4](0,0).")).equals_T());
	}

	TEST_CASE("a round leaves a formula without a rule as it is") {
		const auto [rr, rules] = read("eg(x) := x = 0. ug(a) && b = 0.");
		const auto round = expand_once<node_t>(*rules, rr.main->get());
		CHECK_FALSE(round.took);
		CHECK(round.fm == rr.main->get());
	}
}

TEST_SUITE("rule counting") {

	TEST_CASE("normalizer: rule_counting gates count nodes in the report") {
		auto with_flag = get_nso_rr(
			"q[m](y) := !q[m-1](y)."
			"q[0](y) := F."
			"q(y).");
		REQUIRE( with_flag.has_value() );
		auto counted = [&] {
			rule_counting_guard counting;
			return normalizer<node_t>(with_flag.value());
		}();
		CHECK( counted.has_value() );
		CHECK( report_has_code(counted.report(), code::info_count) );

		auto without_flag = get_nso_rr(
			"p[k](z) := !p[k-1](z)."
			"p[0](z) := T."
			"p(z).");
		REQUIRE( without_flag.has_value() );
		auto uncounted = normalizer<node_t>(without_flag.value());
		CHECK( uncounted.has_value() );
		CHECK( !report_has_code(uncounted.report(), code::info_count) );
	}

	// The second expansion of the same formula is answered from the
	// caches, and must count the same applications and hits as the first.
	TEST_CASE("an expansion answered from the cache counts the same") {
		auto spec = get_nso_rr(
			"c16a(x) := c16b(x)."
			"c16b(x) := x = 0."
			"c16a(y).");
		REQUIRE( spec.has_value() );
		using counts_t = std::unordered_map<std::string, size_t>;
		auto count_expansion = [&]() -> std::pair<counts_t, counts_t> {
			rule_apply_counts<node_t>().clear();
			rule_hit_counts<node_t>().clear();
			auto applied = [&] {
				rule_counting_guard counting;
				return nso_rr_apply<node_t>(spec.value());
			}();
			CHECK( applied.has_value() );
			std::pair<counts_t, counts_t> counts{
				rule_apply_counts<node_t>(), rule_hit_counts<node_t>() };
			rule_apply_counts<node_t>().clear();
			rule_hit_counts<node_t>().clear();
			return counts;
		};
		auto first = count_expansion();
		auto second = count_expansion();
		CHECK( !first.first.empty() );
		CHECK( !first.second.empty() );
		CHECK( second.first == first.first );
		CHECK( second.second == first.second );
	}
}

TEST_SUITE("calculate_all_fixed_points") {

	// A call with several indexes follows its first, the others at 0:
	// g16m[i, 0](Y) is Y = 0 at every i.
	TEST_CASE("a multi-index call follows its first index") {
		auto spec = get_nso_rr(
			"g16m[0, 0](Y) := Y = 0."
			"g16m[n, 0](Y) := g16m[n - 1, 0](Y)."
			"g16m(Y).");
		REQUIRE( spec.has_value() );
		auto res = calculate_all_fixed_points<node_t>(
			transform_ref_args_to_captures<node_t>(spec.value()));
		REQUIRE( res.has_value() );
		CHECK( !tau::get(res.value()).find_top(is<node_t, tau::ref>) );
		CHECK( tau::get(res.value()).to_str() == "Y = 0" );
	}

	// A call a rule makes may have an index other than its first that
	// moves with the step: g16s[i, 0] reads g16s[0, i-1], which no rule
	// rewrites for i > 1 (g16s[n, m] would read index -1 of it). The value
	// of the call depends on it, so the definitions leave it open: an
	// error that names that call, not a refusal of the shape (and not
	// Y = 0, the value at 0 and 1, which a state compared at index 0
	// would give).
	TEST_CASE("a multi-index call whose second index moves names its cause") {
		auto spec = get_nso_rr(
			"g16s[0, 0](Y) := Y = 0."
			"g16s[n, m](Y) := g16s[m, n - 1](Y)."
			"g16s(Y).");
		REQUIRE( spec.has_value() );
		auto res = calculate_all_fixed_points<node_t>(
			transform_ref_args_to_captures<node_t>(spec.value()));
		CHECK( !res.has_value() );
		CHECK( report_has_code(res.report(), code::type_error) );
		CHECK( !report_has_code(res.report(),
			code::unsupported_operation) );
	}

	// With a rule for every g16u[0, m] the call is defined: g16u[i, 0]
	// reads g16u[0, i-1], which is Y = 0, so Y = 0 at every i.
	TEST_CASE("a multi-index call whose second index moves is followed") {
		auto spec = get_nso_rr(
			"g16u[0, m](Y) := Y = 0."
			"g16u[n, m](Y) := g16u[m, n - 1](Y)."
			"g16u(Y).");
		REQUIRE( spec.has_value() );
		auto res = calculate_all_fixed_points<node_t>(
			transform_ref_args_to_captures<node_t>(spec.value()));
		REQUIRE( res.has_value() );
		CHECK( !tau::get(res.value()).find_top(is<node_t, tau::ref>) );
		CHECK( tau::get(res.value()).to_str() == "Y = 0" );
	}

	// Both indexes move, at different lags: g16v[i, i] reads
	// !g16v[i, i-1], which reads !g16v[i-1, i-1], so g16v[i, i] is Y = 0
	// at every i and g16v[i, i-1] is its negation.
	TEST_CASE("a multi-index call whose indexes move apart is followed") {
		auto spec = get_nso_rr(
			"g16v[0, m](Y) := Y = 0."
			"g16v[n, m](Y) := !g16v[m, n - 1](Y)."
			"f16v[n](Y) := g16v[n, n](Y)."
			"f16v(Y).");
		REQUIRE( spec.has_value() );
		auto res = calculate_all_fixed_points<node_t>(
			transform_ref_args_to_captures<node_t>(spec.value()));
		REQUIRE( res.has_value() );
		CHECK( !tau::get(res.value()).find_top(is<node_t, tau::ref>) );
		CHECK( tau::get(res.value()).to_str() == "Y = 0" );
	}

	// A call of a relation that only index 0 defines, read one step back:
	// f16w[1] reads u16w[0], which is T, and f16w[2] reads u16w[1], which
	// the definitions leave open. An error, not the T of f16w[0] and
	// f16w[1], which a state compared from index 0 gave.
	TEST_CASE("an open call read past a fixed-index rule is an error") {
		auto spec = get_nso_rr(
			"f16w[0](Y) := T."
			"f16w[n](Y) := f16w[n - 1](Y) && u16w[n - 1](Y)."
			"u16w[0](Y) := T."
			"f16w(Y).");
		REQUIRE( spec.has_value() );
		auto res = calculate_all_fixed_points<node_t>(
			transform_ref_args_to_captures<node_t>(spec.value()));
		CHECK( !res.has_value() );
		CHECK( report_has_code(res.report(), code::type_error) );
	}

	// A fixpoint call that only a definition body brings in is not in the
	// main formula when the fixpoint pass runs. nso_rr_apply computes it
	// after the expansion, so the spec reads like the call written in main.
	TEST_CASE("a fixpoint call brought in by a definition body is computed") {
		auto spec = get_nso_rr(
			"g17b[0](Y) := Y = 0."
			"g17b[n](Y) := g17b[n - 1](Y)."
			"p17b(Y) := g17b(Y)."
			"p17b(Z).");
		REQUIRE( spec.has_value() );
		auto res = nso_rr_apply<node_t>(spec.value());
		REQUIRE( res.has_value() );
		CHECK( !tau::get(res.value()).find_top(is<node_t, tau::ref>) );
		CHECK( tau::get(res.value()).to_str() == "Z = 0" );
	}

	// Control: the call written in main gives the same formula.
	TEST_CASE("a fixpoint call written in main is computed as before") {
		auto spec = get_nso_rr(
			"g17c[0](Y) := Y = 0."
			"g17c[n](Y) := g17c[n - 1](Y)."
			"g17c(Z).");
		REQUIRE( spec.has_value() );
		auto res = nso_rr_apply<node_t>(spec.value());
		REQUIRE( res.has_value() );
		CHECK( !tau::get(res.value()).find_top(is<node_t, tau::ref>) );
		CHECK( tau::get(res.value()).to_str() == "Z = 0" );
	}
}

// GitHub #80: std::hash<rr<node>> used to hash the htref handles' addresses
// (via std::hash<shared_ptr>), while rr::operator== compares tree content. A
// handle is a weak-cached shared_ptr (bintree::geth), so once the last owner of
// a handle drops, the next geth of the same tree allocates a fresh htree at a
// new address and the same formula hashed differently run to run -- the source
// of the decomposition-effort/witness nondeterminism seen in #76/#89.
TEST_SUITE("rr hash agrees with equality (#80)") {

	static size_t hash_of(const rr<node_t>& r) {
		return std::hash<rr<node_t>>{}(r);
	}

	TEST_CASE("same content through a fresh handle hashes the same") {
		const char* sample = "g(x) := x = 0. g(y).";
		auto first = get_nso_rr(sample).value();
		size_t h1 = hash_of(first);
		tref main_ref = first.main->get();
		// Drop every handle so the weak cache entries expire ...
		first = rr<node_t>{};
		// ... and let a decoy handle take the freed allocation so the
		// re-parse below is forced onto a different address.
		htref decoy = tau::geth(_T<node_t>());
		auto second = get_nso_rr(sample).value();
		// Hash-consing gives the same tree back; only the handle is new.
		CHECK( second.main->get() == main_ref );
		CHECK( second == get_nso_rr(sample).value() );
		CHECK( hash_of(second) == h1 );
	}

	TEST_CASE("different content hashes differently") {
		auto a = get_nso_rr("x = 0.").value();
		auto b = get_nso_rr("x = 1.").value();
		CHECK( a != b );
		CHECK( hash_of(a) != hash_of(b) );
	}
}

TEST_SUITE("rr_sig printing") {

	TEST_CASE("a signature prints as name[offsets]/arguments") {
		rr_sig s{ dict(std::string("printed_sig")), 2, 1 };
		std::ostringstream os;
		os << s;
		CHECK( os.str() == "printed_sig[2]/1" );
	}
}

TEST_SUITE("definition priority") {

	// A definition takes only variables as its arguments: a head holding
	// a constant defines its predicate case by case, and such cases can
	// conflict when used or describe no function at all.
	TEST_CASE("a definition head holding a constant is refused") {
		for (const char* sample : {
			"p(0) := F. p(x) := T. p(1).",
			"p({1}:bool) := T. p(y:bool).",
			"p(o1[0]) := T. p(o1[0]).",
			"p(x') := T. p(y).",
			"p[n](0) := T. p[0](1)." }) {
			CAPTURE(sample);
			auto parsed = tau::get(std::string(sample));
			CHECK( !parsed.has_value() );
			CHECK( report_has_code(parsed.report(),
				code::invalid_argument) );
		}
		// control: the condition in the body, a typed parameter, and a
		// recurrence whose cases are told apart by their index. The call
		// of the typed parameter takes a constant: a specification with a
		// free variable is refused as such.
		for (const char* sample : {
			"p(x) := x != 0. p(1).",
			"p(x:bool) := x = 0. p(0:bool).",
			"p[0](x) := F. p[n](x) := T. p[1](x)." }) {
			CAPTURE(sample);
			auto parsed = tau::get(std::string(sample));
			CHECK_MESSAGE(parsed.has_value(), parsed.report());
		}
	}

	TEST_CASE("a rule that returns its call still takes precedence") {
		for (const char* sample : {
			"p[0](x) := p[0](x). p[n](x) := T. p[0](1).",
			"p[n](x) := F. p[0](x) := p[0](x). p[0](1).",
			"p(x,x) := p(x,x). p(x,y) := F. p(1,1)." }) {
			CAPTURE(sample);
			auto spec = get_nso_rr(sample);
			REQUIRE(spec.has_value());
			auto rr = transform_ref_args_to_captures<node_t>(spec.value());
			const auto rules = rules_of<node_t>(rr.rec_relations);
			REQUIRE(rules->rules.size() == 2);
			tref call = rr.main->get();
			expansion_round alone;
			const auto taken = expansion_pass<node_t>(*rules, alone)
				.rule_of(call);
			CHECK(taken.fit == rule_fit::takes);
			CHECK(taken.rule == 0);
			// Keep the call for the solver to diagnose. The other
			// rule cannot turn this cycle into a truth value.
			const auto round = expand_once<node_t>(*rules, call);
			CHECK(round.took);
			CHECK(round.fm == call);
		}
	}

	// A caller that applies one rule set over and over (the bit blasting
	// rules of a width) asks for its order every time: the order is
	// remembered, and a remembered order is the order computed.
	TEST_CASE("the order of a rule set asked again is the same order"
		* doctest::timeout(120))
	{
		auto spec = get_nso_rr("p[n](x) := T. p[0](x) := F. q(x,y) := F. "
			"q(x,x) := T. p[0](1).");
		REQUIRE(spec.has_value());
		auto rr = transform_ref_args_to_captures<node_t>(spec.value());
		auto first = order_rules_most_specific_first<node_t>(
			rr.rec_relations);
		REQUIRE(first.size() == 4);
		// the more specific head first, in the place of its signature
		CHECK(first[0] == rr.rec_relations[1]);
		CHECK(first[1] == rr.rec_relations[0]);
		CHECK(first[2] == rr.rec_relations[3]);
		CHECK(first[3] == rr.rec_relations[2]);
		for (size_t i = 0; i < 5000; ++i)
			REQUIRE(order_rules_most_specific_first<node_t>(
				rr.rec_relations) == first);
		// control: rules already in order, and a single rule, keep theirs
		rewriter::rules sorted = first;
		CHECK(order_rules_most_specific_first<node_t>(sorted) == sorted);
		rewriter::rules one{ first[0] };
		CHECK(order_rules_most_specific_first<node_t>(one) == one);
	}

	TEST_CASE("a failed repeated capture cannot claim an untyped call") {
		auto spec = get_nso_rr("h(x,x) := T. h(x,y) := F. h(0,1).");
		REQUIRE(spec.has_value());
		auto rr = transform_ref_args_to_captures<node_t>(spec.value());
		REQUIRE(rr.rec_relations.size() == 2);
		// At the tree API a typed reference may sit below a raw
		// wrapper. Rebuilding that wrapper through tau::get with
		// hooks on would give it the type of its child.
		auto raw = [](tref n) {
			tref ref = unwrap_to_ref<node_t>(n);
			REQUIRE(ref != nullptr);
			use_hooks_guard<node_t> off(false);
			return tau::get(tau::bf, tau::get_typed(tau::bf_ref,
				ref, tau_type_id<node_t>()));
		};
		tref call = raw(rr.main->get());
		tref body = build_bf_variable<node_t>("z", tau_type_id<node_t>());
		rewriter::rules rules;
		for (const auto& r : rr.rec_relations)
			rules.emplace_back(tau::geth(raw(r.first->get())), tau::geth(body));
		use_hooks_guard<node_t> on(true);
		REQUIRE(tau::get(call).get_ba_type() == 0);
		CHECK(nso_rr_apply<node_t>(rules[0], call) == call);
		CHECK(nso_rr_apply<node_t>(rules[1], call) == body);
		CHECK(nso_rr_apply<node_t>(rules, call) == body);
		CHECK(nso_rr_apply<node_t>(
			rewriter::rules{ rules[1], rules[0] }, call) == body);
	}
}

TEST_SUITE("definition expansion and construction hooks") {

	// Substitution makes the two operands identical. With hooks on the
	// comparison folds to T. A reader that explicitly disables hooks
	// still needs the equality and its original stream read.
	static void check_expansion_modes(const char* source, bool single,
		bool first_fold)
	{
		CAPTURE(source);
		auto spec = get_nso_rr(source);
		REQUIRE(spec.has_value());
		auto prepared = transform_ref_args_to_captures<node_t>(spec.value());
		const auto& rules = prepared.rec_relations;
		REQUIRE(rules.size() == 1);
		tref main = prepared.main->get();
		for (bool fold : {first_fold, !first_fold, first_fold}) {
			CAPTURE(fold);
			use_hooks_guard<node_t> mode(fold);
			tref result = single ? nso_rr_apply<node_t>(rules.front(), main)
				: nso_rr_apply<node_t>(rules, main);
			REQUIRE(result != nullptr);
			const auto& t = tau::get(result);
			CHECK(t.find_top(is<node_t, tau::ref>) == nullptr);
			CHECK((t.find_top(is<node_t, tau::bf_eq>) != nullptr) == !fold);
			CHECK((t.find_top(is<node_t, tau::io_var>) != nullptr) == !fold);
		}
	}

	TEST_CASE("single rule preserves the requested mode in either order") {
		check_expansion_modes(
			"m1(x,y) := x = y. G m1(o1[t-1],o1[t-1]).", true, true);
		check_expansion_modes(
			"m2(x,y) := x = y. G m2(o2[t-1],o2[t-1]).", true, false);
	}

	TEST_CASE("rule sequence preserves the requested mode in either order") {
		check_expansion_modes(
			"mc3(x,y) := x = y. G mc3(o3[t-1],o3[t-1]).", false, true);
		check_expansion_modes(
			"m4(x,y) := x = y. G m4(o4[t-1],o4[t-1]).", false, false);
	}
}

// A call is short for its body, so the text of a formula with calls is the one that
// writes each body in place of its call. Nothing in it is folded. A call that has no say
// and no text that ends gets no body (call_writer).
TEST_SUITE("the text of a formula with calls") {

	static result<tref> written(const std::string& sample) {
		use_hooks_guard<node_t> hooks_off(false);
		auto spec = get_nso_rr(sample.c_str());
		REQUIRE_MESSAGE(spec.has_value(), sample);
		return calls_written_out<node_t>(spec.value());
	}

	// The text of @p sample as it prints, or "refused". A formula without
	// calls is its own text.
	static std::string text(const std::string& sample) {
		const auto fm = written(sample);
		return fm.has_value() ? tau::get(fm.value()).to_str() : "refused";
	}

	// What is said instead of a text of @p sample.
	static std::string refusal(const std::string& sample) {
		const auto fm = written(sample);
		REQUIRE_FALSE(fm.has_value());
		std::ostringstream message;
		fm.print(message);
		return message.str();
	}

	static bool can_come_back(const std::string& sample) {
		auto spec = get_nso_rr(sample.c_str());
		REQUIRE_MESSAGE(spec.has_value(), sample);
		return calls_can_come_back<node_t>(spec.value());
	}

	TEST_CASE("a body stands in place of its call, and nothing is folded") {
		CHECK(text("pa(x) := T. all y pa(y).") == text("all y T."));
		CHECK(text("pa(x) := x = 0 || x = x. pa(y).")
			== text("y = 0 || y = y."));
		CHECK(text("fa(x) := x'. pb(x) := x = 0. pb(fa(y)).")
			== text("y' = 0."));
		CHECK(text("ga[0](x) := x = 0. ga[n](x) := x = 1 || ga[n-1](x). "
			"ga[2](y).") == text("y = 1 || (y = 1 || y = 0)."));
		// the z of the body is not the z around the call
		CHECK(text("pc(x) := ex z z != x. all z pc(z).")
			== text("all z ex w w != z."));
	}

	TEST_CASE("a call without a say gets its body where the text has an end") {
		const std::string d = "pd(x) := x = 1. pe(x, y) := x = 0 || pd(y). "
			"fd(x) := x'. ";
		CHECK(text(d + "pe(0, y).") == text("0 = 0 || y = 1."));
		CHECK(text(d + "0 = 1 && pe(0, y).")
			== text("0 = 1 && (0 = 0 || y = 1)."));
		CHECK(text(d + "fd(y) = fd(y).") == text("y' = y'."));
		CHECK(text(d + "pd(0) && !pd(fd(y)).")
			== text("0 = 1 && !(y' = 1)."));
		CHECK(text("gd[0](x) := x = 0. gd[n](x) := x = 1 || gd[n-1](x). "
			"0 = 0 || gd[2](y).")
				== text("0 = 0 || (y = 1 || (y = 1 || y = 0))."));
		// the definition calls one whose text has no end
		CHECK(text(d + "la(x) := la(x'). pl(x) := pd(x) && la(x). "
			"0 = 0 || pl(y).") == text("0 = 0 || T."));
		// the rule that comes back takes another call
		const std::string s = "sa(x, x) := x = 0. sa(x, y) := sa(x, y). "
			"sb(x) := sa(x, x). ";
		CHECK(text(s + "0 = 0 || sa(y, y).") == text("0 = 0 || y = 0."));
		CHECK(text(s + "0 = 0 || sb(y).") == text("0 = 0 || y = 0."));
		CHECK(text(s + "0 = 0 || sa(0, 1).") == text("0 = 0 || T."));
		// a rule is met again with other values: (0, 1, 0, 0), (1, 0, 0, 1)
		// and (0, 0, 1, 0)
		const std::string q = "sc(x, x, y, z) := x = 0. "
			"sc(x, y, z, w) := sc(y, z, w, w'). ";
		CHECK(text(q + "0 = 0 || sc(0, 1, 0, 0).") == text("0 = 0 || 0 = 0."));
		// with the same ones, and with one that no value is known of
		CHECK(text("se(x, x) := x = 0. se(x, y) := se(x'', y''). "
			"0 = 0 || se(0, 1).") == text("0 = 0 || T."));
		CHECK(text("sf(x, x, y) := x = 0. sf(x, y, z) := sf(x, y, z'). "
			"0 = 0 || sf(0, 1, v).") == text("0 = 0 || T."));
	}

	TEST_CASE("a call without a say gets no body where the text has no end") {
		const std::string l = "la(x) := la(x'). ra(x) := x = 1. ";
		CHECK(text(l + "ra(0) && la(y).") == text("0 = 1 && T."));
		CHECK(text(l + "ra(0) || la(y).") == "refused");
		// the body does not hold the first argument
		CHECK(text("lb(x) := lb(x)'. ub(x, y) := y = 0. ub(lb(z), 0).")
			== text("0 = 0."));
		// the first body says it, whatever the call in it does
		CHECK(text("lc(x) := lc(x) && x = 1. lc(0).")
			== text("T && 0 = 1."));
	}

	TEST_CASE("a call that comes back to itself has no text") {
		for (const char* sample : { "ld(x) := ld(x). ld(y).",
			"ld(x) := !ld(x). ld(y).", "ld(x) := ld(x'). ld(y).",
			"ld(x) := ld(x) && x = 0. ld(y).",
			"ld(x) := le(x) || x = 0. le(x) := ld(x) && x = 1. ld(y).",
			"ld(x) := ld(x). ex y ld(y)." })
		{
			CAPTURE(sample);
			CHECK(refusal(sample).find("with the same arguments, "
				"so it has no value") != std::string::npos);
		}
		// the same but for the name of a bound variable
		for (const char* sample : { "ld(x) := ex z ld(z). ld(y).",
			"ld(x) := x = 1 || (ex z (z != x && ld(z))). ld(y)." })
		{
			CAPTURE(sample);
			CHECK(refusal(sample).find("with another bound variable "
				"in its arguments, so writing it out has no end")
					!= std::string::npos);
		}
	}

	TEST_CASE("the arguments of a call tell its rule once they are written out") {
		const std::string h = "ha(x, x) := T. ha(x, y) := F. fb(z) := z. ";
		CHECK(text(h + "ha(fb(0), 0).") == text("T."));
		CHECK(text(h + "ha(fb(1), 0).") == text("F."));
		CHECK(text(h + "ha(fb(y), 0).") == "refused");
		CHECK(text(h + "0 = 1 && ha(y, 0).") == text("0 = 1 && T."));
		// the loop falls away in the argument, and the rule is told then
		CHECK(text(h + "lf(x) := lf(x)'. ha(0 & lf(y), 0).") == text("T."));
		// Equality selects the rule by value, but x keeps its text.
		CHECK(text("hb(x,x) := x = 0. hb(x,y) := F. hb(0 & z, 0).")
			== text("0 & z = 0."));
		// in the argument of another call as well
		CHECK(text("hc(x, x) := x. hc(x, y) := y. hc(hc(y, 0), 0) = 0.")
			== "refused");
	}

	// Each call waits for the one in its argument, however deep they stand.
	TEST_CASE("calls that nest in their arguments") {
		std::string calls = "0";
		for (size_t i = 0; i < 40; ++i) calls = "hd(" + calls + ", 0)";
		CHECK(text("hd(x, x) := x. hd(x, y) := x'. " + calls + " = 0.")
			== text("0 = 0."));
	}

	TEST_CASE("a call that asks for a fixed point stays") {
		CHECK(text("gb[0](x) := x. gb[n](x) := gb[n-1](x). fc(x) := x'. "
			"gb(fc(y)) = 0.") == text("gb(y') = 0."));
	}

	// Each round has a call per index, however often the bodies make it.
	TEST_CASE("calls that two bodies share are written out once") {
		CHECK(written("fd[n](x) := ex y (fd[n-1](y) && fd[n-2](y)). "
			"fd[0](x) := x = 0. fd[1](x) := x = 1. fd[40](0).")
				.has_value());
	}

	TEST_CASE("names and indexes tell which calls can come back") {
		CHECK(can_come_back("pd(x) := x = 0 || pd(x'). pd(0)."));
		CHECK(can_come_back("pd(x) := x = 0 || pd(x'). qd(x) := pd(x). qd(0)."));
		CHECK(can_come_back("gc[n](x) := gc[n](x'). gc[3](0)."));
		CHECK(can_come_back("gc[n](x) := pe(x). pe(x) := gc[0](x'). gc[1](0)."));
		CHECK(can_come_back("hb(x, x) := hb(x, x). hb(0, 1)."));
		// a letter for an index has no smallest value
		CHECK(can_come_back("gc[n](x) := gc[n-1](x). gc[k](0)."));
		CHECK_FALSE(can_come_back("gc[n](x) := x = 0 || gc[n-1](x). gc[3](0)."));
		CHECK_FALSE(can_come_back("gc[n](x) := gc[n-1](x). gc[0](x) := x = 0. "
			"qe(x) := gc[2](x). qe(0)."));
	}
}
