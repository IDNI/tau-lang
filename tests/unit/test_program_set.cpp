// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The program-set compiler (src/program_set.h): the shape of the compiled
// specification of each kind of expression, the normal form, the refused
// literals, the term reader, and the warm-up the hidden streams give no
// clause.

#include "test_init.h"
#include "test_tau_helpers.h"

using namespace idni::tau_lang;

namespace {

using expr = program_set_expr<node_t>;

expr set_of(const char* spec) { return expr::literal(spec_or_fail(spec)); }

program_set_compiled<node_t> compiled_or_fail(const expr& e) {
	auto r = compile_program_set<node_t>(e);
	REQUIRE( r.has_value() );
	return r.value();
}

std::string text(tref fm) { return tau::get(fm).to_str(); }

bool has_symmetric_difference_in(const expr& e) {
	if (e.op == expr::kind::symmetric_difference) return true;
	for (const auto& a : e.args)
		if (has_symmetric_difference_in(a)) return true;
	return false;
}

bool contains(const std::string& s, const std::string& part) {
	return s.find(part) != std::string::npos;
}

size_t count(const std::string& s, const std::string& part) {
	size_t n = 0;
	for (size_t p = s.find(part); p != std::string::npos;
		p = s.find(part, p + part.size())) ++n;
	return n;
}

// The skeleton of @p fm, as ltl_skeleton_with_testers builds it, with the
// warm-up variants it adds collected as solve_ltl_aba collects them.
std::string skeleton_of(tref fm) {
	auto atoms = extract_data_atoms<node_t>(fm);
	std::vector<std::pair<tref, std::string>> added;
	skeleton_added_props<node_t> = &added;
	auto r = ltl_skeleton_with_testers<node_t>(fm, atoms);
	skeleton_added_props<node_t> = nullptr;
	REQUIRE( r.has_value() );
	return r.value().first;
}

} // namespace

TEST_SUITE("program_set compile") {

	TEST_CASE("an input-free expression is the Boolean combination of its literals") {
		auto c = compiled_or_fail(expr::intersection(
			set_of("always o1[t]:sbf = 1."),
			expr::complement(set_of("always o1[t]:sbf = 0."))));
		CHECK( c.input_free );
		CHECK( c.hidden.empty() );
		CHECK( c.negatives.empty() );
		CHECK( c.inputs.empty() );
		CHECK_FALSE( has_program_set_stream<node_t>(c.formula) );
	}

	// The universe of programs is fixed (one Boolean algebra for tau, 21
	// Dec 2026): two complements in one intersection ask for two input
	// paths, which an input no literal reads gives. The compilation adds
	// such a carrier input, so the expression is no longer input-free and
	// the two complements of an output test meet.
	TEST_CASE("two complements of input-free literals get a carrier input") {
		auto c = compiled_or_fail(expr::intersection(
			expr::complement(set_of("o1[0]:sbf = 1.")),
			expr::complement(set_of("o1[0]:sbf != 1."))));
		CHECK_FALSE( c.input_free );
		REQUIRE( c.universe_inputs.size() >= 1 );
		CHECK( c.universe_inputs[0].rfind("w_ps_u", 0) == 0 );
		CHECK( c.negatives.size() == 2 );
	}
	// control: one complement needs one path, and stays input-free
	TEST_CASE("one complement of an input-free literal gets no carrier input") {
		auto c = compiled_or_fail(expr::intersection(
			set_of("always o1[t]:sbf = 1."),
			expr::complement(set_of("o1[0]:sbf != 1."))));
		CHECK( c.universe_inputs.empty() );
	}

	TEST_CASE("a complement over an input gets one prediction stream per input") {
		auto c = compiled_or_fail(expr::complement(
			set_of("always o1[t]:sbf = i1[t]:sbf.")));
		CHECK_FALSE( c.input_free );
		REQUIRE( c.inputs.size() == 1 );
		CHECK( c.inputs[0].first == "i1" );
		REQUIRE( c.hidden.size() == 1 );
		CHECK( c.hidden[0].first == "w_ps0_d_i1" );
		CHECK( c.hidden[0].second == c.inputs[0].second );
		REQUIRE( c.negatives.size() == 1 );
		CHECK( c.negatives[0].lookback == 0 );
		CHECK( c.negatives[0].predictions
			== std::vector<std::string>{ "w_ps0_d_i1" } );
		CHECK( c.selectors.empty() );
		CHECK( has_program_set_stream<node_t>(c.formula) );
		// the prediction is followed from step 0 on
		CHECK( contains(text(c.formula), "w_ps0_d_i1[t-1]") );
		CHECK_FALSE( contains(text(c.formula), "w_ps0_d_i1[t-2]") );
	}

	TEST_CASE("a complemented literal of lookback l pins the l inputs before the step") {
		auto c = compiled_or_fail(expr::complement(
			set_of("always o1[t]:sbf = i1[t-2]:sbf.")));
		REQUIRE( c.negatives.size() == 1 );
		CHECK( c.negatives[0].lookback == 2 );
		const std::string s = text(c.formula);
		CHECK( contains(s, "w_ps0_d_i1[t-1]") );
		CHECK( contains(s, "w_ps0_d_i1[t-2]") );
		CHECK( contains(s, "w_ps0_d_i1[t-3]") );
		CHECK_FALSE( contains(s, "w_ps0_d_i1[t-4]") );
	}

	TEST_CASE("every input of the expression gets a prediction in each complement") {
		auto c = compiled_or_fail(expr::intersection(
			set_of("always o1[t]:sbf = i2[t]:sbf."),
			expr::complement(set_of("always o1[t]:sbf = i1[t]:sbf."))));
		REQUIRE( c.inputs.size() == 2 );
		REQUIRE( c.negatives.size() == 1 );
		CHECK( c.negatives[0].predictions.size() == 2 );
		CHECK( c.hidden.size() == 2 );
	}

	TEST_CASE("a union gets one constant selector read before the step") {
		auto c = compiled_or_fail(expr::set_union(
			set_of("always o1[t]:sbf = 1."),
			set_of("always o1[t]:sbf = i1[t]:sbf.")));
		REQUIRE( c.selectors.size() == 1 );
		CHECK( c.selectors[0] == "w_ps0_b" );
		REQUIRE( c.hidden.size() == 1 );
		CHECK( c.hidden[0].first == "w_ps0_b" );
		CHECK( c.negatives.empty() );
		const std::string s = text(c.formula);
		CHECK( contains(s, "w_ps0_b[t-1]") );
		CHECK( contains(s, "w_ps0_b[t]") );
	}

	TEST_CASE("the complement of an intersection is a union of complements") {
		auto c = compiled_or_fail(expr::complement(expr::intersection(
			set_of("always o1[t]:sbf = i1[t]:sbf."),
			set_of("always o1[t]:sbf = 1."))));
		CHECK( c.negatives.size() == 2 );
		CHECK( c.selectors.size() == 1 );
		CHECK( c.hidden.size() == 3 );
	}

	TEST_CASE("a double complement is the literal") {
		auto c = compiled_or_fail(expr::complement(expr::complement(
			set_of("always o1[t]:sbf = i1[t]:sbf."))));
		CHECK( c.negatives.empty() );
		CHECK( c.hidden.empty() );
	}

	// No implicit always: a bare conjunct that reads t beside a future
	// operator is refused, not scoped by always.
	TEST_CASE("a bare conjunct beside a future operator is refused") {
		CHECK( tau::get(std::string("o1[t]:sbf = i1[t]:sbf && "
			"sometimes o1[t]:sbf = 1.")).value_or(nullptr) == nullptr );
	}
}

TEST_SUITE("program_set symmetric difference") {

	// Expanded into `(a & b') | (a' & b)` at each level, a chain of 24
	// terms holds 2^24 occurrences of its literals; compiled over the
	// membership of each distinct literal it holds three.
	TEST_CASE("a chain of ^ holds one bit and one prediction set per distinct literal") {
		const expr lits[3] = {
			set_of("always o1[t]:sbf = i1[t]:sbf."),
			set_of("always o1[t]:sbf = 0."),
			set_of("always o1[t]:sbf = 1.") };
		expr chain = lits[0];
		for (size_t i = 1; i < 24; ++i)
			chain = expr::symmetric_difference(std::move(chain), lits[i % 3]);
		auto c = compiled_or_fail(chain);
		CHECK( c.memberships.size() == 3 );
		CHECK( c.negatives.size() == 3 );
		CHECK( c.selectors.empty() );
		// a prediction set holds i1 and the two inputs that tell the
		// paths of three complements apart
		CHECK( c.universe_inputs.size() == 2 );
		CHECK( c.hidden.size() == 3 + 3 * 3 );
	}

	TEST_CASE("an intersection falls into parts that share no output") {
		auto parts = [](const expr& e) {
			return api_detail::program_set_independent_parts<node_t>(e)
				.size();
		};
		auto outside = [](const char* spec) {
			return expr::complement(set_of(spec)); };
		const expr a = outside("always o1[t]:sbf = i1[t]:sbf."),
			b = outside("always o1[t]:sbf = 0."),
			c = outside("sometimes o2[t]:sbf = i1[t]:sbf."),
			d = set_of("always o3[t]:sbf = 0.");
		// they share the input i1 only
		CHECK( parts(expr::intersection(a, c)) == 2 );
		CHECK( parts(expr::intersection(expr::intersection(a, c),
			expr::intersection(b, d))) == 3 );
		// o1 is written by both
		CHECK( parts(expr::intersection(a, b)) == 0 );
		CHECK( parts(a) == 0 );
		// a union is split into intersections first
		CHECK( parts(expr::set_union(a, c)) == 0 );
		// one value of the constant for both
		CHECK( parts(expr::intersection(
			set_of("always o1[t]:sbf = <:c>:sbf."),
			set_of("always o2[t]:sbf = <:c>:sbf."))) == 0 );
		CHECK( parts(expr::intersection(
			set_of("always o1[t]:sbf = <:c>:sbf."),
			set_of("always o2[t]:sbf = <:d>:sbf."))) == 2 );
	}

	// The value of a run that takes a part of its last value at every step
	// gets one literal more each time: only that one is a new question, also
	// where the number of complements passes a power of two and the whole
	// reads one universe input more.
	TEST_CASE("a part decided before is not decided again") {
		std::map<tref, bool> known;
		const program_set_detail::set_verdict_memo memo{
			[&](tref fm) -> std::optional<bool> {
				auto it = known.find(fm);
				if (it == known.end()) return std::nullopt;
				return it->second;
			},
			[&](tref fm, bool nonempty) { known[fm] = nonempty; } };
		auto part = [](size_t i) {
			const std::string o = "o" + std::to_string(i + 1);
			return expr::complement(set_of(("always " + o
				+ "[t]:sbf = " + (i % 2 ? "i1[t]:sbf." : "0."))
				.c_str()));
		};
		auto nonempty = [](const expr& e) {
			auto v = api<node_t>::program_set_realizable(e);
			REQUIRE( v.has_value() );
			return v.value();
		};
		expr e = part(0);
		for (size_t n = 2; n <= 6; ++n) {
			e = expr::intersection(std::move(e), part(n - 1));
			const size_t before = program_set_detail::set_parts_decided;
			{
				program_set_detail::set_verdict_memo_scope scope(&memo);
				CHECK( nonempty(e) );
			}
			CHECK( program_set_detail::set_parts_decided - before
				== (n == 2 ? 2 : 1) );
		}
		// an empty part empties the intersection, remembered or not
		e = expr::intersection(std::move(e), set_of(
			"(always o9[t]:sbf = 0) && (sometimes o9[t]:sbf = 1)."));
		{
			program_set_detail::set_verdict_memo_scope scope(&memo);
			CHECK_FALSE( nonempty(e) );
			CHECK_FALSE( nonempty(e) );
		}
		// without a memo every part is decided
		const size_t before = program_set_detail::set_parts_decided;
		CHECK_FALSE( nonempty(e) );
		CHECK( program_set_detail::set_parts_decided - before >= 1 );
		// inside a self-check, too, whose verdicts are not checked: none
		// is taken from the memo and none is left there
		const size_t left = known.size();
		const size_t asked = program_set_detail::set_parts_decided;
		{
			const self_check_scope checking;
			program_set_detail::set_verdict_memo_scope scope(&memo);
			CHECK( nonempty(expr::intersection(part(0), part(6))) );
		}
		CHECK( program_set_detail::set_parts_decided - asked == 2 );
		CHECK( known.size() == left );
	}

	// The memos of verdicts are emptied when this changes.
	TEST_CASE("a verdict found without the self-check is not one with it") {
		const uint64_t unchecked = verdict_budget_fingerprint<node_t>();
		const size_t steps = std::exchange(ltl_self_check_steps_param,
			ltl_self_check_steps_param + 4);
		CHECK( verdict_budget_fingerprint<node_t>() != unchecked );
		ltl_self_check_steps_param = steps;
		CHECK( verdict_budget_fingerprint<node_t>() == unchecked );
	}

	// A program breaks each complement on an input path of its own, so an
	// intersection is nonempty when it is with each complement alone.
	TEST_CASE("complements that share an output are decided one by one"
		* doctest::skip(!ltlsynt_available()))
	{
		auto outside = [](const char* spec) {
			return expr::complement(set_of(spec)); };
		auto split = [](const expr& e) {
			return api_detail::program_set_single_complements<node_t>(e)
				.size(); };
		// the answer of the parts, and of the whole as one game
		auto nonempty = [](const expr& e) {
			program_set_detail::floating_literals_scope floating;
			auto v = api<node_t>::program_set_realizable(e);
			REQUIRE( v.has_value() );
			auto whole = api<node_t>::program_set_compile(e);
			REQUIRE( whole.has_value() );
			auto w = api<node_t>::decide_realizable(whole.value().formula);
			REQUIRE( w.has_value() );
			CHECK( v.value() == w.value() );
			return v.value();
		};
		// every trace is in one of the two, and a program that writes
		// 0 on one input path and 1 on another is in neither
		expr e = expr::intersection(outside("always o1[t]:sbf = 0."),
			outside("sometimes o1[t]:sbf != 0."));
		CHECK( split(e) == 2 );
		CHECK( nonempty(e) );
		// it has to keep the plain literal on both of them
		CHECK( nonempty(expr::intersection(
			set_of("always (o1[t]:sbf = 0 || o1[t]:sbf = 1)."), e)) );
		expr f = expr::intersection(set_of("always o1[t]:sbf = 0."), e);
		CHECK( split(f) == 2 );
		CHECK_FALSE( nonempty(f) );
		// a copy of the input breaks both
		CHECK( nonempty(expr::intersection(
			set_of("always o1[t]:sbf = i1[t]:sbf."), expr::intersection(
				outside("o1[0]:sbf = 0."),
				outside("sometimes i1[t]:sbf != 0.")))) );
		// one complement, a union: nothing to split
		CHECK( split(outside("always o1[t]:sbf = 0.")) == 0 );
		CHECK( split(expr::complement(e)) == 0 );
		// a value before step 0 is chosen before any input is read
		e = expr::intersection(outside("o1[-1]:sbf = 0."),
			outside("o1[-1]:sbf != 0."));
		CHECK( split(e) == 0 );
		CHECK_FALSE( nonempty(e) );
		// and so is the one a read back asks for at step 0
		e = expr::intersection(
			outside("always ([t < 1] -> o1[t-1]:sbf = 0)."),
			outside("always ([t < 1] -> o1[t-1]:sbf != 0)."));
		CHECK( split(e) == 0 );
		CHECK_FALSE( nonempty(e) );
		// but one that a single complement reads is free for the other
		e = expr::intersection(
			outside("always ([t < 1] -> o1[t-1]:sbf = 0)."),
			outside("always ([t < 1] -> o2[t-1]:sbf = 0)."));
		CHECK( split(e) == 2 );
		CHECK( nonempty(e) );
		// a plain literal belongs to every part
		CHECK( split(expr::intersection(set_of(
			"always ([t < 1] -> o1[t]:sbf = o1[t-1]:sbf)."),
			expr::intersection(outside("o1[0]:sbf = 0."),
				outside("o1[0]:sbf != 0.")))) == 0 );
		// so is a constant
		CHECK( split(expr::intersection(
			outside("always o1[t]:sbf = <:c>:sbf."),
			outside("always o1[t]:sbf = 0."))) == 0 );
		{
			const std::string saved = ltl_semantics_param;
			struct restore { const std::string& s; ~restore() {
				ltl_semantics_param = s; } } r{ saved };
			ltl_semantics_param = "finite";
			CHECK( split(expr::intersection(
				outside("always o1[t]:sbf = 0."),
				outside("sometimes o1[t]:sbf != 0."))) == 0 );
		}
	}

	TEST_CASE("an expression is decided with each literal written once") {
		const expr a = set_of("always o1[t]:sbf = i1[t]:sbf."),
			b = set_of("always o2[t]:sbf = 0.");
		// a & (a & b)' is a & b'
		auto e = program_set_detail::with_fewer_literals<node_t>(
			expr::intersection(a, expr::complement(
				expr::intersection(a, b))));
		REQUIRE( e.has_value() );
		CHECK( e->op == expr::kind::intersection );
		CHECK( compiled_or_fail(*e).negatives.size() == 1 );
		CHECK( !program_set_detail::with_fewer_literals<node_t>(
			expr::intersection(a, expr::complement(b))).has_value() );
		// a ^ a is empty
		e = program_set_detail::with_fewer_literals<node_t>(
			expr::symmetric_difference(a, a));
		REQUIRE( e.has_value() );
		CHECK( tau::get(e->spec).equals_F() );
	}

	TEST_CASE("the inputs of the universe are inputs, not outputs") {
		for (const char* name : { "w_ps_u0", "w_ps_u12", "w_psup3__u1" })
			CHECK( is_universe_input_name(name) );
		// a prediction of an input is an output, whatever its name
		for (const char* name : { "w_ps_u", "w_ps0_d_w_ps_u0", "w_ps0_b",
			"w_ps1_d_x_u0", "w_psup3_0_d_i1", "w_psup__u0", "i1", "o_u0" })
				CHECK( !is_universe_input_name(name) );
		// and they stay so in the specification the decision reads
		auto c = compiled_or_fail(expr::intersection(
			expr::complement(set_of("always o1[t]:sbf = 0.")),
			expr::complement(set_of("always o1[t]:sbf = 1."))));
		REQUIRE( c.universe_inputs.size() == 1 );
		auto target = api<node_t>::realizability_target(c.formula);
		REQUIRE( target.has_value() );
		size_t reads = 0;
		for (tref v : tau::get(target.value()).select_all(
			is<node_t, tau::io_var>))
			if (get_var_name<node_t>(v) == c.universe_inputs[0]) {
				++reads;
				CHECK( io_var_direction<node_t>(v) == 1 );
			}
		CHECK( reads > 0 );
	}

	TEST_CASE("the same literal at two places is one literal") {
		auto c = compiled_or_fail(expr::symmetric_difference(
			expr::intersection(set_of("always o1[t]:sbf = i1[t]:sbf."),
				set_of("always o1[t]:sbf = 0.")),
			set_of("always o1[t]:sbf = i1[t]:sbf.")));
		CHECK( c.memberships.size() == 2 );
		CHECK( c.negatives.size() == 2 );
	}

	TEST_CASE("an input-free symmetric difference has no hidden stream") {
		auto c = compiled_or_fail(expr::symmetric_difference(
			set_of("always o1[t]:sbf = 1."),
			set_of("always o1[t]:sbf = 0.")));
		CHECK( c.input_free );
		CHECK( c.hidden.empty() );
		CHECK( c.memberships.empty() );
	}

	TEST_CASE("the normal form keeps a complement on one operand") {
		auto n = nnf_program_set<node_t>(expr::complement(
			expr::symmetric_difference(
				set_of("always o1[t]:sbf = 1."),
				set_of("always o1[t]:sbf = 0."))));
		REQUIRE( n.op == expr::kind::symmetric_difference );
		CHECK( n.args[0].op == expr::kind::complement );
		CHECK( n.args[1].op == expr::kind::literal );
	}

	// Decided whole, `(a | b) ^ a` gave no verdict: it is split as
	// `((a | b) & a') | ((a' & b') & a)`, whose parts are decided alone.
	TEST_CASE("a symmetric difference is split into the intersections of its expansion") {
		const expr a = set_of("always o1[t]:sbf = i1[t]:sbf.");
		const expr b = set_of("always o1[t]:sbf = 0.");
		auto parts = program_set_intersections<node_t>(
			expr::symmetric_difference(expr::set_union(a, b), a),
			program_set_max_disjuncts_param);
		REQUIRE( parts.size() == 3 );
		for (const auto& p : parts) {
			CHECK( p.op == expr::kind::intersection );
			CHECK_FALSE( has_symmetric_difference_in(p) );
		}
	}

	TEST_CASE("repeated memberships cancel before a decision of a long chain") {
		const expr a = set_of("always o1[t]:sbf = i1[t]:sbf.");
		const expr b = set_of("always o1[t]:sbf = 0.");
		const expr c = set_of("always o1[t]:sbf = 1.");
		auto reduce = program_set_detail::cancel_repeated_literals<node_t>;
		auto diff = expr::symmetric_difference;
		auto two = reduce(diff(diff(a, b), diff(c, b)));
		REQUIRE(two.has_value());
		REQUIRE(two->op == expr::kind::symmetric_difference);
		CHECK(two->args[0].spec == a.spec);
		CHECK(two->args[1].spec == c.spec);
		auto none = reduce(diff(a, a));
		REQUIRE(none.has_value());
		CHECK(tau::get(none->spec).equals_F());
		auto all = reduce(expr::complement(diff(a, a)));
		REQUIRE(all.has_value());
		CHECK(tau::get(all->spec).equals_T());
		auto neg = reduce(diff(a, expr::complement(diff(a, b))));
		REQUIRE(neg.has_value());
		REQUIRE(neg->op == expr::kind::complement);
		CHECK(neg->args[0].spec == b.spec);
		CHECK_FALSE(reduce(diff(expr::set_union(a, b), a)).has_value());
		auto mixed = reduce(expr::intersection(
			expr::set_union(diff(a, a), b), diff(diff(b, c), b)));
		REQUIRE(mixed.has_value());
		REQUIRE(mixed->op == expr::kind::intersection);
		const auto& left = mixed->args[0];
		REQUIRE(left.op == expr::kind::set_union);
		REQUIRE(left.args[0].op == expr::kind::literal);
		CHECK(tau::get(left.args[0].spec).equals_F());
		CHECK(left.args[1].spec == b.spec);
		CHECK(mixed->args[1].spec == c.spec);
		// the outer A fixes A's bit in every surviving program:
		// (A ^ B) & A is A & B', and A itself is kept
		auto fixed = reduce(expr::intersection(diff(a, b), a));
		REQUIRE(fixed.has_value());
		REQUIRE(fixed->op == expr::kind::intersection);
		REQUIRE(fixed->args[0].op == expr::kind::complement);
		CHECK(fixed->args[0].args[0].spec == b.spec);
		REQUIRE(fixed->args[1].op == expr::kind::literal);
		CHECK(fixed->args[1].spec == a.spec);
		// control: a union fixes no bit, so nothing is substituted
		CHECK_FALSE(reduce(expr::set_union(diff(a, b), a)).has_value());
	}

	// control: a chain of 24 terms has 2^23 parts, past the most there
	// are, and is decided whole
	TEST_CASE("a long chain of ^ is not split") {
		const expr lits[3] = {
			set_of("always o1[t]:sbf = i1[t]:sbf."),
			set_of("always o1[t]:sbf = 0."),
			set_of("always o1[t]:sbf = 1.") };
		expr chain = lits[0];
		for (size_t i = 1; i < 24; ++i)
			chain = expr::symmetric_difference(std::move(chain), lits[i % 3]);
		CHECK( program_set_intersections<node_t>(chain,
			program_set_max_disjuncts_param).empty() );
	}
}

TEST_SUITE("program_set refusals") {

	// A constant of type tau that a literal holds is a closed value, which
	// the literal compares with a stream as a specification does: the
	// literal is compiled with the constant kept, not refused (476496f85),
	// and the constant's own stream o1 is no stream of the set.
	TEST_CASE("a literal holding a tau constant is compiled, not refused") {
		auto c = compiled_or_fail(
			set_of("always o2[t]:tau = { always o1[t]:sbf = 1 }:tau."));
		CHECK( c.input_free );
		CHECK( contains(text(c.formula), "{ always o1[t]:sbf = 1 }") );
	}

	TEST_CASE("a literal reading a hidden stream is refused") {
		auto c = compiled_or_fail(expr::complement(
			set_of("always o1[t]:sbf = i1[t]:sbf.")));
		auto r = compile_program_set<node_t>(expr::literal(c.formula));
		CHECK_FALSE( r.has_value() );
	}
}

TEST_SUITE("program_set of a term") {

	// The term is parsed with the hooks off, so it is compiled as written.
	tref term_or_fail(const char* s) {
		use_hooks_guard<node_t> hooks_off(false);
		tref t = tau::get(s, parse_bf()).value_or(nullptr);
		REQUIRE( t );
		return t;
	}

	TEST_CASE("& is the intersection, ' the complement") {
		auto r = program_set_of_term<node_t>(term_or_fail(
			"{ always o1[t]:sbf = i1[t]:sbf }:tau & { always o1[t]:sbf = 0 }:tau'"));
		REQUIRE( r.has_value() );
		const auto& e = r.value();
		REQUIRE( e.op == expr::kind::intersection );
		REQUIRE( e.args.size() == 2 );
		CHECK( e.args[0].op == expr::kind::literal );
		CHECK( e.args[1].op == expr::kind::complement );
		auto c = compiled_or_fail(e);
		CHECK( c.negatives.size() == 1 );
	}

	TEST_CASE("| is the union and ^ the symmetric difference") {
		auto u = program_set_of_term<node_t>(term_or_fail(
			"{ always o1[t]:sbf = 1 }:tau | { always o1[t]:sbf = 0 }:tau"));
		REQUIRE( u.has_value() );
		CHECK( u.value().op == expr::kind::set_union );
		auto x = program_set_of_term<node_t>(term_or_fail(
			"{ always o1[t]:sbf = 1 }:tau ^ { always o1[t]:sbf = 0 }:tau"));
		REQUIRE( x.has_value() );
		// a node of its own, whose operands are held once
		CHECK( x.value().op == expr::kind::symmetric_difference );
		REQUIRE( x.value().args.size() == 2 );
		CHECK( x.value().args[0].op == expr::kind::literal );
		CHECK( x.value().args[1].op == expr::kind::literal );
	}

	// The reading of a long chain of terms builds no node of the tree
	// store, whose polls would reach the limits of the command: the
	// reading itself stops it at the limit.
	TEST_CASE("a chain of ^ ends at the limit of the command") {
		const char* chain =
			"{ always o1[t]:sbf = 1 }:tau ^ { always o1[t]:sbf = 0 }:tau"
			" ^ { always o1[t]:sbf = i1[t]:sbf }:tau"
			" ^ { always o1[t]:sbf = i2[t]:sbf }:tau";
		const size_t saved = time_limit_param;
		time_limit_param = 1;
		limit_kind reached = limit_kind::none;
		{
			limits_scope command;
			// a command whose time limit has passed
			limits().deadline = limits_state::clock::now();
			try { program_set_of_term<node_t>(term_or_fail(chain)); }
			catch (const limit_reached& e) { reached = e.kind; }
		}
		time_limit_param = saved;
		CHECK( reached == limit_kind::time );
	}

	// the control: within the limits the chain is read as before
	TEST_CASE("a chain of ^ within the limits is read") {
		auto r = program_set_of_term<node_t>(term_or_fail(
			"{ always o1[t]:sbf = 1 }:tau ^ { always o1[t]:sbf = 0 }:tau"
			" ^ { always o1[t]:sbf = i1[t]:sbf }:tau"));
		REQUIRE( r.has_value() );
		CHECK( r.value().op == expr::kind::symmetric_difference );
	}

	TEST_CASE("a term of another type is refused") {
		auto r = program_set_of_term<node_t>(term_or_fail("{ x }:sbf & { y }:sbf"));
		CHECK_FALSE( r.has_value() );
	}
}

TEST_SUITE("program_set warm-up") {

	// A lag on a prediction stream is a value the system chose before the
	// step: the clause that follows the prediction starts at step 0.
	TEST_CASE("a lag on a hidden stream gives no warm-up") {
		auto c = compiled_or_fail(expr::complement(
			set_of("always o1[t]:sbf = i1[t]:sbf.")));
		CHECK( body_max_lookback<node_t>(c.formula) == 0 );
		const std::string skel = skeleton_of(c.formula);
		CHECK_FALSE( contains(skel, "X(") );
		CHECK_FALSE( contains(skel, "__step_ge") );
	}

	// The clause is the disjunction of the guard's failure, `!G`, and the
	// literal's, `F`, each shifted by the literal's lookback of 1. What the
	// literal asks at step 0 is a comparison at a fixed step, whose step
	// counter has an X of its own.
	TEST_CASE("the warm-up of a complemented literal is the literal's own") {
		auto c = compiled_or_fail(expr::complement(
			set_of("always o1[t]:sbf = i1[t-1]:sbf.")));
		CHECK( body_max_lookback<node_t>(c.formula) == 1 );
		const std::string skel = skeleton_of(c.formula);
		CAPTURE(skel);
		CHECK( count(skel, "X(!G(") == 1 );
		CHECK( count(skel, "X(F(") == 1 );
		CHECK_FALSE( contains(skel, "X(X(") );
		CHECK_FALSE( contains(skel, "__step_ge2") );
	}

	TEST_CASE("the selector of a union gives no warm-up") {
		auto c = compiled_or_fail(expr::set_union(
			set_of("always o1[t]:sbf = 1."),
			set_of("always o1[t]:sbf = i1[t]:sbf.")));
		CHECK( body_max_lookback<node_t>(c.formula) == 0 );
		CHECK_FALSE( contains(skeleton_of(c.formula), "X(") );
	}
}
