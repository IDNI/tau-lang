// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Issue #141: sat / unsat / valid of a formula that normalization cannot
// decide must give no verdict (an UNKNOWN error), never T or F -- a negative
// fallback made `sat` of a satisfiable formula F and `valid` of its
// falsifiable negation T. The shapes reported there, a qlt order chain and
// the functional quantifiers fex / fall, are decided outright, over a
// Boolean body and over bitvector arithmetic.

#include "test_init.h"
#include "test_tau_helpers.h"

#include <sstream>

#include "heuristics/simplify_using_equality.h"

using tau_api = api<node_t>;

namespace {

// The verdict of @p cmd applied to @p fm: T, F, or nullopt for no verdict.
std::optional<bool> verdict(const std::string& cmd, const std::string& fm) {
	auto r = cmd == "sat" ? tau_api::sat(fm)
		: cmd == "unsat" ? tau_api::unsat(fm)
		: tau_api::valid(fm);
	if (!r.has_value()) return std::nullopt;
	return r.value();
}

void check_verdict(const std::string& cmd, const std::string& fm,
	bool expected)
{
	CAPTURE(cmd);
	CAPTURE(fm);
	auto v = verdict(cmd, fm);
	REQUIRE(v.has_value());
	CHECK(*v == expected);
}

// Whether @p cmd applied to @p fm gives no verdict and says so with the
// UNKNOWN error (code::solver_error): a parse error, a refused budget or an
// internal error alone is no UNKNOWN.
bool unknown_verdict(const std::string& cmd, const std::string& fm) {
	auto r = cmd == "sat" ? tau_api::sat(fm)
		: cmd == "unsat" ? tau_api::unsat(fm)
		: tau_api::valid(fm);
	return !r.has_value() && report_has_code(r.report(), code::solver_error);
}

// The nodes of @p rep whose message is @p msg.
size_t nodes_named(const report& rep, std::string_view msg) {
	size_t n = 0;
	for (const auto& nd : rep.nodes()) if (rep.str(nd.key) == msg) ++n;
	return n;
}

// @p cs as their numbers ("13 14" for unsat, solver_error), which a failed
// check prints.
std::string codes(std::initializer_list<code> cs) {
	std::string s;
	for (code c : cs) {
		if (!s.empty()) s += ' ';
		s += std::to_string(static_cast<unsigned>(c));
	}
	return s;
}

// The codes of the errors of @p rep, in report order, as codes() writes them.
std::string error_codes(const report& rep) {
	std::string s;
	for (const auto& nd : rep.nodes()) {
		if (!diag::is_error(nd.tag)) continue;
		if (!s.empty()) s += ' ';
		s += std::to_string(static_cast<unsigned>(nd.tag));
	}
	return s;
}

// The message of the last error of @p rep, "" when it has none.
std::string last_error_message(const report& rep) {
	std::string msg;
	for (const auto& nd : rep.nodes())
		if (diag::is_error(nd.tag)) msg = rep.str(nd.key);
	return msg;
}

// Whether a node of @p rep with message @p msg names a candidate.
bool names_candidate(const report& rep, std::string_view msg) {
	for (const auto& nd : rep.nodes())
		if (rep.str(nd.key) == msg
			&& node_attr_text(rep, nd, tau_lang::label::value)) return true;
	return false;
}

#if defined(TAU_PACK_HAS_BA_BV) && defined(TAU_PACK_HAS_BA_SBF) \
	&& defined(TAU_PACK_HAS_BA_QLT)
// Two formulas normalization leaves undecided: a tau block that reads a qlt
// constant and an sbf constant at every step under a path quantifier, whose
// condition no decision computes (the path E picks is not held to one value
// of the sbf constant, and no other route holds a qlt constant rigid).
const std::string undecided_a =
	"({ E(G(i1[t]:qlt > <:c>:qlt && i3[t]:sbf & <:d>:sbf = 0)) }:tau != 0)";
const std::string undecided_b =
	"({ E(G(i2[t]:qlt > <:e>:qlt && i4[t]:sbf & <:f>:sbf = 0)) }:tau != 0)";
#endif // TAU_PACK_HAS_BA_BV && TAU_PACK_HAS_BA_SBF && TAU_PACK_HAS_BA_QLT

#ifdef TAU_PACK_HAS_BA_QLT
// Rationals between two named points, which sat reads as some value of each
// point: c < d (e < f) leaves room for u (w).
const std::string between_a = "(ex u:qlt (u > {c}:qlt && u < {d}:qlt))";
const std::string between_b = "(ex w:qlt (w > {e}:qlt && w < {f}:qlt))";
#endif // TAU_PACK_HAS_BA_QLT

} // namespace

#ifdef TAU_PACK_HAS_BA_QLT
TEST_SUITE("a rational between two named points is decided") {

	TEST_CASE("sat, unsat and valid give the verdict of c < d") {
		check_verdict("sat", between_a, true);
		check_verdict("unsat", between_a, false);
		check_verdict("valid", "!(" + between_a + ")", false);
		check_verdict("sat", between_a + " || " + between_b, true);
		check_verdict("valid", between_a + " && " + between_b, false);
		check_verdict("sat", "{c}:qlt >= {d}:qlt && " + between_a, false);
	}

	TEST_CASE("a satisfiable spec between two named points has an empty core")
	{
		auto core = tau_api::unsat_core(between_a + ".", false);
		REQUIRE(core.has_value());
		CHECK(core.value().empty());
	}
}
#endif // TAU_PACK_HAS_BA_QLT

#if defined(TAU_PACK_HAS_BA_BV) && defined(TAU_PACK_HAS_BA_SBF) \
	&& defined(TAU_PACK_HAS_BA_QLT)
TEST_SUITE("an undecided formula gives no verdict (issue #141)") {

	TEST_CASE("sat, unsat and valid report UNKNOWN") {
		const std::string fm = undecided_a;
		CHECK(unknown_verdict("sat", fm));
		CHECK(unknown_verdict("unsat", fm));
		CHECK(unknown_verdict("valid", "!(" + fm + ")"));
	}

	// One satisfiable disjunct decides the disjunction.
	TEST_CASE("a satisfiable disjunct outweighs an undecided one") {
		check_verdict("sat", undecided_a + " || z = 0", true);
	}

	// Two undecided disjuncts and no satisfiable one: no verdict, and the
	// report holds both.
	TEST_CASE("two undecided disjuncts give no verdict") {
		auto r = tau_api::sat(undecided_a + " || " + undecided_b);
		CHECK(!r.has_value());
		// both undecided paths are in the report
		CHECK(nodes_named(r.report(), "the path has no verdict") == 2);
		CHECK(!verdict("sat", "(always (o1[t]:bv[4] = 0 && "
			+ undecided_a + ")) || (always (o2[t]:bv[4] = 0 && "
			+ undecided_b + "))").has_value());
	}

	// valid of a conjunction asks is_tau_impl about the negation, a
	// disjunction of two undecided disjuncts.
	TEST_CASE("valid of two undecided conjuncts gives no verdict") {
		auto r = tau_api::valid(undecided_a + " && " + undecided_b);
		CHECK(!r.has_value());
		CHECK(report_has_code(r.report(), code::solver_error));
	}

	// The negated equivalence splits into disjuncts that are all undecided.
	TEST_CASE("equivalence with an undecided side gives no verdict") {
		auto f1 = tau_api::get_formula(undecided_a);
		auto f2 = tau_api::get_formula("z = 0");
		REQUIRE(f1.has_value());
		REQUIRE(f2.has_value());
		auto r = are_tau_equivalent<node_t>(f1.value(), f2.value());
		CHECK(!r.has_value());
		CHECK(report_has_code(r.report(), code::solver_error));
		// control: the same formula is equivalent to itself
		auto same = are_tau_equivalent<node_t>(f1.value(), f1.value());
		REQUIRE(same.has_value());
		CHECK(same.value());
	}

	// An undecided step of an always run is no verdict, not a refutation.
	TEST_CASE("an undecided always run gives no verdict") {
		CHECK(!verdict("sat", "always (o1[t]:bv[4] = 0 && "
			+ undecided_a + ")").has_value());
		// control: the decidable run
		check_verdict("sat", "always o1[t]:bv[4] + o2[t] = 0", true);
	}

	// Lowering the log level to debug does not change the verdict of an
	// undecided formula.
	TEST_CASE("debug logging leaves the undecided verdict unchanged") {
		const auto level = logging::level();
		logging::debug();
		auto r = tau_api::sat(undecided_a);
		logging::set_filter(level);
		CHECK(!r.has_value());
	}
}

TEST_SUITE("unsat_core of undecided and edge-case inputs") {

	std::string core_str(const trefs& core) {
		std::string s;
		for (tref c : core) s += tau_api::to_str(c) + "; ";
		return s;
	}

	std::string core_str(const std::vector<std::string>& core) {
		std::string s;
		for (const auto& c : core) s += c + "; ";
		return s;
	}

	std::string report_str(const auto& r) {
		std::ostringstream os;
		os << r.report();
		return os.str();
	}

	TEST_CASE("a null or non-formula input is an invalid argument") {
		auto n = tau_api::unsat_core(tref(nullptr), false);
		CHECK(!n.has_value());
		CHECK(report_has_code(n.report(), code::invalid_argument));
		auto term = tau_api::get_formula_or_term("x & y");
		REQUIRE(term.has_value());
		auto t = tau_api::unsat_core(term.value(), false);
		CHECK(!t.has_value());
		CHECK(report_has_code(t.report(), code::invalid_argument));
		// `x & y` takes the default type tau; a closed term of type tau
		// is decided as its set of programs (21 Dec 2026), but this one
		// has free variables and is still refused, by name or as no
		// formula
		const std::string text = report_str(t);
		CHECK((text.find("Invalid formula") != std::string::npos
			|| text.find(tau_lang::messages::tau_term_is_no_specification)
				!= std::string::npos));
	}

	// A bare formula, not a spec root, is its own main formula; with
	// realizability off the core is an unsatisfiable subset.
	TEST_CASE("the core of a bare unsatisfiable formula") {
		auto fm = tau_api::get_formula(
			"x & y = 1 && w = 0 && x | y = 0");
		REQUIRE(fm.has_value());
		auto core = tau_api::unsat_core(fm.value(), false);
		REQUIRE(core.has_value());
		CAPTURE(core_str(core.value()));
		CHECK(core.value().size() == 2);
		auto none = tau_api::unsat_core(
			tau_api::get_formula("x = 0 && y = 1").value(), false);
		REQUIRE(none.has_value());
		CHECK(none.value().empty());
	}

	// Parenthesized conjuncts and an always nested in an always split into
	// the same conjuncts as their flat form.
	TEST_CASE("parenthesized and nested always conjuncts") {
		auto core = tau_api::unsat_core(
			"(always o1[t] & o2[t] = 1 && always o3[t] = 0)"
			" && always (always o1[t] | o2[t] = 0 && o4[t] = 0).",
			false);
		REQUIRE(core.has_value());
		CAPTURE(core_str(core.value()));
		CHECK(core.value().size() == 2);
	}

	// A sub-check without a verdict keeps its conjunct and warns; the
	// conflicting pair is still found.
	TEST_CASE("an undecided sub-check keeps its conjunct and warns") {
		for (bool realizability : { false, true }) {
			CAPTURE(realizability);
			// a specification has no free variable: realizability reads
			// uninterpreted constants
			auto core = realizability
				? tau_api::unsat_core("<:a> & <:b> = 1 && <:a> | <:b> = 0"
					" && " + undecided_a + ".", true)
				: tau_api::unsat_core("a & b = 1 && a | b = 0"
					" && " + undecided_a + ".", false);
			REQUIRE(core.has_value());
			CAPTURE(core_str(core.value()));
			CHECK(core.value() == (realizability
				? std::vector<std::string>{ "<:a><:b> = 1", "<:a>|<:b> = 0" }
				: std::vector<std::string>{ "ab = 1", "a|b = 0" }));
			CHECK(report_str(core).find("no verdict for a subset")
				!= std::string::npos);
			CHECK(names_candidate(core.report(),
				"the subset of conjuncts has no verdict"));
		}
	}

	// No verdict for the whole spec is an error, not an empty core: the
	// error of the decision, passed on with no line of the core's own. The
	// decision names why it has none: the block under the path quantifier
	// reads the constants, and the path E picks is not held to one value.
	TEST_CASE("an undecided spec has no core") {
		for (bool realizability : { false, true }) {
			CAPTURE(realizability);
			auto core = tau_api::unsat_core(undecided_a + ".",
				realizability);
			CHECK(!core.has_value());
			CHECK(report_has_code(core.report(), code::solver_error));
			const std::string text = report_str(core);
			CAPTURE(text);
			CHECK(text.find("a path quantifier reads it, and the path it "
				"picks is not held to one value") != std::string::npos);
			CHECK(text.find("has no core") == std::string::npos);
		}
	}
}
#endif // TAU_PACK_HAS_BA_BV && TAU_PACK_HAS_BA_SBF && TAU_PACK_HAS_BA_QLT

TEST_SUITE("functional quantifiers are evaluated (issue #141)") {

	TEST_CASE("fex is the join over the bound variable") {
		check_verdict("sat", "(fex x (y & x)) = 0", true);
		check_verdict("valid", "(fex x (y & x)) != 0", false);
		check_verdict("valid", "(fex x (y & x)) = y", true);
		check_verdict("valid", "(fex x x) = 1", true);
		check_verdict("valid", "(fex x (x & x')) = 0", true);
		// control: y = 0 witnesses the first query
		check_verdict("sat", "y = 0", true);
	}

	TEST_CASE("fall is the meet over the bound variable") {
		check_verdict("sat", "(fall x (y | x)) = 0", true);
		check_verdict("valid", "(fall x (y | x)) = y", true);
		check_verdict("valid", "(fall x x) = 0", true);
		check_verdict("unsat", "(fall x (y | x)) != y", true);
	}

	TEST_CASE("nested functional quantifiers") {
		check_verdict("valid", "(fex x (fall z (x | z))) = 1", true);
		check_verdict("valid", "(fall x (fex z (x & z))) = 0", true);
	}

#ifdef TAU_PACK_HAS_BA_BV
	// Over bitvector arithmetic, bit i of fex x f is 1 when some value of x
	// makes bit i of f 1, and bit i of fall x f when every value does.
	TEST_CASE("over bitvector arithmetic") {
		// x + y takes every value as x does: the join is 1, the meet 0
		check_verdict("sat", "(fex x (x + y:bv[4])) = 0", false);
		check_verdict("unsat", "(fex x (x + y:bv[4])) = 0", true);
		check_verdict("valid", "(fex x (x + y:bv[4])) != 0", true);
		check_verdict("valid", "(fall x (x + y:bv[4])) = 0", true);
		// x * w is 0 for every x exactly when w is 0
		check_verdict("sat", "(fex x (x * w:bv[4])) = 0", true);
		check_verdict("valid", "(fex x (x * w:bv[4])) = 0", false);
		check_verdict("valid", "(fex x (x * w:bv[4])) = 0 -> w = 0",
			true);
		// the two formulas the undecided suite used before: decided
		check_verdict("sat", "(fex x (x + y:bv[4])) = 0"
			" || (fex x (x * w:bv[4])) = 1", true);
		check_verdict("valid", "(fex x (x + y:bv[4])) = 0"
			" && (fex x (x * w:bv[4])) = 1", false);
	}
#endif // TAU_PACK_HAS_BA_BV
}

#ifdef TAU_PACK_HAS_BA_QLT
TEST_SUITE("qlt order chains are decided (issue #141)") {

	const std::string chain = "x2:qlt < x1:qlt && x1:qlt < x3:qlt"
		" && x2:qlt < x3:qlt";

	TEST_CASE("the reported chain and its negation") {
		check_verdict("sat", chain, true);
		check_verdict("unsat", chain, false);
		check_verdict("valid", "!(" + chain + ")", false);
	}

	TEST_CASE("the reported chain under its witness") {
		check_verdict("sat", chain + " && x2:qlt = {0}:qlt"
			" && x1:qlt = {1}:qlt && x3:qlt = {2}:qlt", true);
	}

	TEST_CASE("a seven-inequality chain") {
		check_verdict("sat", "a:qlt < b:qlt && b:qlt < c:qlt"
			" && c:qlt < d:qlt && d:qlt < e:qlt && e:qlt < f:qlt"
			" && f:qlt < g:qlt && g:qlt < h:qlt", true);
	}

	TEST_CASE("renamed chain (control)") {
		check_verdict("sat", "x:qlt < y:qlt && y:qlt < z:qlt"
			" && x:qlt < z:qlt", true);
	}

	// A cycle is unsatisfiable: Fourier-Motzkin on the middle variable
	// leaves the contradictory pair.
	TEST_CASE("inconsistent cycles are unsatisfiable") {
		check_verdict("sat", "x:qlt < y:qlt && y:qlt < z:qlt"
			" && z:qlt < x:qlt", false);
		check_verdict("sat", "x2:qlt < x1:qlt && x1:qlt < x3:qlt"
			" && x3:qlt < x2:qlt", false);
		check_verdict("sat", "x:qlt < y:qlt && y:qlt < z:qlt"
			" && z:qlt <= x:qlt", false);
		// control: a non-strict cycle holds with all three equal
		check_verdict("sat", "x:qlt <= y:qlt && y:qlt <= z:qlt"
			" && z:qlt <= x:qlt", true);
	}

	// Density: `ex z (x < z && z < y)` is `x < y`.
	TEST_CASE("a two-sided symbolic bound is eliminated") {
		check_verdict("valid", "ex z (x:qlt < z && z < y:qlt)", false);
		check_verdict("sat", "!(ex z (x:qlt < z && z < y:qlt))", true);
		check_verdict("valid", "all x all y (x:qlt < y:qlt"
			" -> ex z (x < z && z < y))", true);
		check_verdict("valid", "all x all y (x:qlt <= y:qlt"
			" -> ex z (x < z && z < y))", false);
		check_verdict("sat", "ex z (x:qlt < z && z < y:qlt)"
			" && y:qlt < x:qlt", false);
	}

	// A symbolic disequality can empty a variable the other constraints pin
	// to one point.
	TEST_CASE("a disequality can empty a pinned variable") {
		check_verdict("sat", "a:qlt <= v:qlt && v:qlt <= a:qlt"
			" && v:qlt != a:qlt", false);
		check_verdict("sat", "all a (ex v ({1}:qlt <= v && v <= {1}:qlt"
			" && v != a:qlt))", false);
		// control: an open interval survives one removed point
		check_verdict("sat", "all a (ex v (v:qlt > {1}:qlt"
			" && v != a:qlt))", true);
	}
}
#endif // TAU_PACK_HAS_BA_QLT

// A tau constant whose recurrence relations are not well founded makes the
// canonical reduction of a term holding it fail. The failure reaches the
// caller of the reduction and of the solver entry points built on it, as an
// error; it is not a null tree.
TEST_SUITE("canonical reduction of a tau constant that does not normalize") {

	// The constant is built with the construction hooks off, which would
	// otherwise decide it (and fold the failed decision to a verdict)
	// before the reduction sees it.
	struct failing_constant {
		using tau = tree<node_t>;
		// The failed normalizations of the constant inside work with no
		// report channel wait in pending_report; left there, the next
		// operation boundary (another case's get_interpreter) takes them
		// as its own errors. Declared first, so it drains last.
		struct pending_guard {
			~pending_guard() { take_pending_report(); }
		} pending;
		size_t type = get_ba_type_id<node_t>(tau_type<node_t>());
		use_hooks_guard<node_t> hooks_off{false};
		tref constant_bf = nullptr;
		tref bf = nullptr;
		failing_constant() {
			// f[n] and g[n] depend on each other at the same index
			auto spec = get_nso_rr("f[n](x) := g[n](x). "
				"g[n](x) := f[n](x). f[0](x) := x & x'. "
				"g[0](x) := x & x'. f(1) = 0.");
			REQUIRE(spec.has_value());
			node_t::constant c = tau_ba<TAU_PACK_BASE_BAS>(
				spec.value().rec_relations, spec.value().main);
			constant_bf = tau::get(tau::bf,
				tau::get_ba_constant(c, type));
			bf = tau::build_bf_and(constant_bf,
				tau::get(tau::bf, tau::build_variable("a", type)));
		}
	};

	TEST_CASE("bf_reduce_canonical reports the failure") {
		failing_constant k;
		auto r = bf_reduce_canonical<node_t>()(k.bf);
		CHECK(!r.has_value());
		CHECK(report_has_code(r.report(), code::type_error));
	}

	TEST_CASE("find_solution and var_free_holds report the failure") {
		failing_constant k;
		tref eq = tree<node_t>::build_bf_eq_0(k.bf);
		auto s = find_solution<node_t>(eq);
		CHECK(!s.has_value());
		CHECK(report_has_code(s.report(), code::type_error));
		auto h = var_free_holds<node_t>(eq);
		CHECK(!h.has_value());
		CHECK(report_has_code(h.report(), code::type_error));
	}

	// An undecided constant is neither zero nor one: the atoms the
	// construction hooks fold from a constant stay as they are.
	TEST_CASE("an undecided constant is not folded to zero by the hooks") {
		using tau = tree<node_t>;
		failing_constant k;
		use_hooks_guard<node_t> hooks_on(true);
		tref eq = tau::build_bf_eq_0(k.constant_bf);
		CHECK(!tau::get(eq).equals_T());
		CHECK(!tau::get(eq).equals_F());
		tref neq = tau::build_bf_neq_0(k.constant_bf);
		CHECK(!tau::get(neq).equals_T());
		CHECK(!tau::get(neq).equals_F());
	}

	// Each disjunct of a disjunction opens a scope of its own. A disjunct
	// that fails to simplify stops the pushes, and the disjuncts after it
	// must not pop what was never pushed: the failure is the only error.
	TEST_CASE("a failed disjunct leaves no scope stack error") {
		using tau = tree<node_t>;
		failing_constant k;
		tref bad = tau::build_bf_eq_0(k.bf);
		tref x0 = get_nso_rr("x = 0.").value().main->get();
		tref y0 = get_nso_rr("y = 0.").value().main->get();
		for (tref fm : { tau::build_wff_or(bad, tau::build_wff_or(x0, y0)),
				tau::build_wff_or(tau::build_wff_or(x0, bad), y0),
				tau::build_wff_or(tau::build_wff_or(x0, y0), bad) }) {
			auto r = simplify_using_equality<node_t>(fm);
			CHECK(!r.has_value());
			CHECK(report_has_code(r.report(), code::type_error));
			CHECK(!report_has_code(r.report(), code::internal_error));
		}
	}

	// control: the same disjunction without the failing atom is simplified
	TEST_CASE("a disjunction without a failing atom is still simplified") {
		using tau = tree<node_t>;
		tref x0 = get_nso_rr("x = 0.").value().main->get();
		tref y0 = get_nso_rr("y = 0.").value().main->get();
		tref z0 = get_nso_rr("z = 0.").value().main->get();
		auto r = simplify_using_equality<node_t>(
			tau::build_wff_or(x0, tau::build_wff_or(y0, z0)));
		REQUIRE(r.has_value());
		CHECK(!report_has_code(r.report(), code::internal_error));
		CHECK(are_nso_equivalent<node_t>(r.value(),
			tau::build_wff_or(x0, tau::build_wff_or(y0, z0))).value());
	}

	// The construction of a typed constant folds only a literal zero or one.
	TEST_CASE("an undecided constant keeps its typed node on construction") {
		using tau = tree<node_t>;
		failing_constant k;
		use_hooks_guard<node_t> hooks_on(true);
		tref c = tau::get(tau::bf, tau::get(k.constant_bf).first());
		CHECK(!tau::get(c).equals_0());
		CHECK(!tau::get(c).equals_1());
	}
}

// `run` (api::get_interpreter) answers unsat only when every route and every
// clause of the specification was refuted. A check that gave up, or a
// refusal, leaves the specification undecided: that failure is the answer,
// and no error of the result has code unsat, which a host reads as a
// refutation. Each case names its own streams: the types of a stream stay
// registered for the rest of the process.
TEST_SUITE("a run that is not refuted is not unsat") {

	// The parts of a clause, as check_clause_parts checks them in order:
	// each check succeeds, refutes its part (code unsat) or fails without
	// refuting it (code solver_error, as a check that gives up). They need
	// no formula whose check gives up.
	enum class part_check { ok, refutes, gives_up };

	struct parts_run {
		std::optional<report> failure;
		std::vector<size_t> kept;
		std::vector<size_t> checked;
	};

	parts_run run_parts(const std::vector<part_check>& checks) {
		std::vector<size_t> index(checks.size());
		for (size_t k = 0; k < index.size(); ++k) index[k] = k;
		parts_run out;
		out.failure = check_clause_parts(index,
			[&](size_t k) {
				out.checked.push_back(k);
				result<size_t> r;
				switch (checks[k]) {
				case part_check::ok: return r.with_value(k);
				case part_check::refutes: return r.with_error(
					code::unsat, "part " + std::to_string(k) + " refuted");
				default: return r.with_error(code::solver_error,
					"part " + std::to_string(k) + " gave up");
				}
			},
			[&](result<size_t>&& kept) { out.kept.push_back(kept.value()); },
			[](size_t k) { return "part " + std::to_string(k); });
		return out;
	}

	const std::string set_aside
		= "the specification part did not decide its clause";

	TEST_CASE("check_clause_parts: a refuting part after a part that gave "
		"up decides the clause, and keeps that part as a warning")
	{
		auto r = run_parts({ part_check::gives_up, part_check::refutes });
		REQUIRE(r.failure.has_value());
		CHECK(report_fails_only_with(*r.failure, code::unsat));
		CHECK(error_codes(*r.failure) == codes({ code::unsat }));
		CHECK(nodes_named(*r.failure, set_aside) == 1);
		CHECK(nodes_named(*r.failure, "part 0 gave up") == 1);
	}

	TEST_CASE("check_clause_parts: a refuting part first decides the clause, "
		"and no later part is checked")
	{
		auto r = run_parts({ part_check::refutes, part_check::gives_up });
		REQUIRE(r.failure.has_value());
		CHECK(error_codes(*r.failure) == codes({ code::unsat }));
		CHECK(nodes_named(*r.failure, set_aside) == 0);
		CHECK(r.checked == std::vector<size_t>{ 0 });
	}

	TEST_CASE("check_clause_parts: parts that gave up leave the clause "
		"unrefuted; the first one stands for it, last")
	{
		auto r = run_parts({ part_check::ok, part_check::gives_up,
			part_check::ok, part_check::gives_up });
		REQUIRE(r.failure.has_value());
		CHECK(error_codes(*r.failure) == codes({ code::solver_error }));
		CHECK(last_error_message(*r.failure) == "part 1 gave up");
		// the other one is kept as a warning
		CHECK(nodes_named(*r.failure, set_aside) == 1);
		CHECK(nodes_named(*r.failure, "part 3 gave up") == 1);
		// every part is checked, and none after a failure is kept
		CHECK(r.checked == std::vector<size_t>{ 0, 1, 2, 3 });
		CHECK(r.kept == std::vector<size_t>{ 0 });
	}

	TEST_CASE("check_clause_parts: executable parts are all kept, in order") {
		auto r = run_parts({ part_check::ok, part_check::ok,
			part_check::ok });
		CHECK(!r.failure.has_value());
		CHECK(r.kept == std::vector<size_t>{ 0, 1, 2 });
	}

#ifdef TAU_PACK_HAS_BA_BV
	// A finite decision: x + c takes every value of bv[4] as x does, so
	// x + c = 0 fails for some x whatever c is, and the clause is refuted.
	// (fex x (x + c)) = 0, the join of the same values, is false for every
	// c alike; normalization leaves that form undecided, so no case here
	// pins its answer.
	TEST_CASE("a clause refuted over every value of a bv[4] is unsat") {
		auto i = tau_api::get_interpreter(
			"always (all x (x + o12[t]:bv[4]) = 0).");
		CHECK(!i.has_value());
		CHECK(report_fails_only_with(i.report(), code::unsat));
		CHECK(last_error_message(i.report())
			== "Tau specification is unsat");
	}

	// The only clause asks a bitvector question that passes the time
	// budget the user set (bv-solve-timeout): the check stops there, and
	// the run has no verdict. The answer is that limit, named last, and no
	// error unsat.
	TEST_CASE("a clause stopped at the bv time budget is not refuted"
		* doctest::skip(!bounded_calls_available()
			&& !bounded_children_available()))
	{
		option_text_guard budget("bv-solve-timeout", "3");
		auto i = tau_api::get_interpreter("always ([t > 0] -> (((o82[t]:bv[32] "
			"* o82[t]:bv[32]) <= o81[t-1]:bv[32]) && ((o81[t]:bv[32] "
			"+ o82[t]:bv[32]) < (o81[t-1]:bv[32] + o82[t-1]:bv[32])))).");
		CHECK(!i.has_value());
		const std::string errors = error_codes(i.report());
		CAPTURE(errors);
		CHECK(!report_has_code(i.report(), code::unsat));
		CHECK(report_has_code(i.report(), code::solver_error));
		CHECK(last_error_message(i.report())
			== "bitvector time limit reached (bv-solve-timeout, 3 s)");
		// what the limit left undecided says UNKNOWN in the report, but
		// not where it is printed: the answer is the limit
		std::ostringstream printed;
		i.report().print_pending(printed);
		CAPTURE(printed.str());
		CHECK(printed.str().find("UNKNOWN") == std::string::npos);
	}

#ifdef TAU_PACK_HAS_BA_SBF
	// A part that refutes the clause (the input may be 1) decides it whatever
	// the order of the parts, which the names of the streams decide: unsat,
	// and no other error beside it. With `o16` and `i16` the part whose
	// implication is undecided comes first; the run stopped there and said
	// unsat with that part's errors beside it.
	TEST_CASE("a refuting part decides the clause after an undecided part") {
		auto i = tau_api::get_interpreter(
			"always ((fex x (x + o16[t]:bv[4])) = 0 && i16[t]:sbf = 0).");
		CHECK(!i.has_value());
		CHECK(report_fails_only_with(i.report(), code::unsat));
	}

	// control: with `o13` and `i13` the refuting part comes first
	TEST_CASE("a refuting part decides the clause before an undecided part") {
		auto i = tau_api::get_interpreter(
			"always ((fex x (x + o13[t]:bv[4])) = 0 && i13[t]:sbf = 0).");
		CHECK(!i.has_value());
		CHECK(report_fails_only_with(i.report(), code::unsat));
	}
#endif // TAU_PACK_HAS_BA_SBF
#endif // TAU_PACK_HAS_BA_BV

#ifdef TAU_PACK_HAS_BA_SBF
	// control: a refuted specification is unsat, and unsat alone
	TEST_CASE("a refuted specification is unsat") {
		auto i = tau_api::get_interpreter(
			"always (([t > 0] -> o31[t]:sbf != o31[t-1]:sbf) && o31[t]:sbf = i31[t]:sbf).");
		CHECK(!i.has_value());
		CHECK(report_fails_only_with(i.report(), code::unsat));
	}

	// A refutation nested in a failure that did not decide it refutes
	// nothing: a check that said "No solution found" with code unsat, and
	// then that a solver error stopped it, gave up.
	TEST_CASE("a give-up holding a nested refutation is not refuted") {
		report gave_up;
		gave_up.error(code::unsat, tau_lang::messages::no_solution_found,
			{});
		gave_up.error(code::solver_error, "the solver stopped", {});
		CHECK(!report_refutes(gave_up));
		report refuted;
		refuted.error(code::unsat, tau_lang::messages::no_solution_found,
			{});
		CHECK(report_refutes(refuted));
	}

	// The value of an uninterpreted constant is chosen before the run
	// (choose_constant_values). This condition keeps it from 0 and from
	// seven atoms; the run was refused for it (UNKNOWN, solver_error),
	// though a value meets it. It now takes the least value in the
	// canonical order of sbf values over a .. g: the union of the rows of
	// their truth table that leaves out the most significant rows, here
	// the last row alone, a' b' c' d' e' f' g', which is neither 0 nor an
	// atom. There is no cap on the atoms the least value is looked for
	// over.
	TEST_CASE("a constant that reads many atoms takes its least value") {
		auto i = tau_api::get_interpreter("always (o71[t]:sbf = <:c71> "
			"&& <:c71> != 0 && <:c71> != {a}:sbf && <:c71> != {b}:sbf "
			"&& <:c71> != {c}:sbf && <:c71> != {d}:sbf "
			"&& <:c71> != {e}:sbf && <:c71> != {f}:sbf "
			"&& <:c71> != {g}:sbf).");
		CHECK(i.has_value());
		tref cond = spec_main("<:c71>:sbf != 0 && <:c71>:sbf != {a}:sbf "
			"&& <:c71>:sbf != {b}:sbf && <:c71>:sbf != {c}:sbf "
			"&& <:c71>:sbf != {d}:sbf && <:c71>:sbf != {e}:sbf "
			"&& <:c71>:sbf != {f}:sbf && <:c71>:sbf != {g}:sbf.");
		REQUIRE(cond != nullptr);
		auto chosen = choose_constant_values<node_t>(cond, trefs{});
		REQUIRE(chosen.has_value());
		REQUIRE(chosen.value().size() == 1);
		const std::string v = tau_api::to_str(
			chosen.value()[0].second->get());
		CAPTURE(v);
		CHECK(v.find("a' b' c' d' e' f' g'") != std::string::npos);
	}

	// A condition on a constant that no value meets, though it is not
	// written F (no normalizer ran on it): the choice decided that no
	// values meet it, a refutation, so its error has code unsat. It was
	// refused with code solver_error, as if the choice had given up.
	TEST_CASE("a condition no value of a constant meets refutes the "
		"choice")
	{
		tref some = spec_main("<:c72>:sbf & {a}:sbf != 0.");
		tref none = spec_main("<:c72>:sbf = 0.");
		REQUIRE(some != nullptr);
		REQUIRE(none != nullptr);
		tref cond = tree<node_t>::build_wff_and(some, none);
		REQUIRE(!tree<node_t>::get(cond).equals_F());
		auto chosen = choose_constant_values<node_t>(cond, trefs{});
		CHECK(!chosen.has_value());
		CHECK(error_codes(chosen.report()) == codes({ code::unsat }));
		CHECK(report_refutes(chosen.report()));
	}
#endif // TAU_PACK_HAS_BA_SBF

#ifdef TAU_PACK_HAS_BA_QLT
	// A qlt constant takes the simplest point of the cells the endpoints of
	// its condition cut Q into. Above 1 and other than 2 that is 3.
	TEST_CASE("a qlt constant takes the simplest point its condition "
		"allows")
	{
		tref cond = spec_main("<:c74>:qlt > {1}:qlt "
			"&& <:c74>:qlt != {2}:qlt.");
		REQUIRE(cond != nullptr);
		auto chosen = choose_constant_values<node_t>(cond, trefs{});
		REQUIRE(chosen.has_value());
		REQUIRE(chosen.value().size() == 1);
		tref v = chosen.value()[0].second->get();
		const size_t q = tau::get(v).get_ba_type();
		const qlt_rational three(3, 1);
		tref want = tau::get(tau::bf, tau::get_ba_constant(
			typename node_t::constant(qlt{ { { { three, qlt_bound::CLOSED },
				{ three, qlt_bound::CLOSED } } } }), q));
		CHECK(pack_dense_order_compare<node_t>(q, v, want) == 0);
	}

	// Type inference turns every named point into the constant symbol it
	// is, so the cells of a condition are always listed. An endpoint left
	// named breaks that, and is an internal error: it was refused with code
	// solver_error and the words "UNKNOWN: ... could not be listed", as if
	// the choice had given up on a supported question.
	TEST_CASE("an unlisted dense order is an internal error, not UNKNOWN") {
		tref cond = spec_main("<:c73>:qlt > {1}:qlt "
			"&& <:c73>:qlt != {2}:qlt.");
		REQUIRE(cond != nullptr);
		// {2} becomes the named point {a}, behind inference's back
		const qlt_rational two(2, 1), a = qlt_rational::make_sym("a");
		const qlt at_two{ { { { two, qlt_bound::CLOSED },
			{ two, qlt_bound::CLOSED } } } };
		subtree_map<node_t, tref> named;
		for (tref k : tau::get(cond).select_all(
			is<node_t, tau::ba_constant>))
		{
			auto v = tau::get(k).get_ba_constant();
			if (std::holds_alternative<qlt>(v) && std::get<qlt>(v) == at_two)
				named.emplace(k, tau::get_ba_constant(
					typename node_t::constant(qlt{ { { { a,
						qlt_bound::CLOSED }, { a, qlt_bound::CLOSED } } } }),
					tau::get(k).get_ba_type()));
		}
		REQUIRE(named.size() == 1);
		cond = rewriter::replace<node_t>(cond, named);
		auto chosen = choose_constant_values<node_t>(cond, trefs{});
		CHECK(!chosen.has_value());
		CHECK(!report_has_code(chosen.report(), code::solver_error));
		CHECK(error_codes(chosen.report())
			== codes({ code::internal_error }));
	}
#endif // TAU_PACK_HAS_BA_QLT

#ifdef TAU_PACK_HAS_BA_BV
	// The system owns the tester of a past operator whose operand reads the
	// future (F) of an input, so it would have to predict the input: a game
	// it loses proves nothing, and `realizable` leaves the spec undecided.
	// Writing 1 at every step keeps the first disjunct. The run said "it is
	// unrealizable", with code unsat. The formula reads the operator negated,
	// so the system's tester need only stay at or above it
	// (append_tester_constraints) and predicts nothing: the strategy that
	// writes 1 is synthesised, and nothing says unsat.
	TEST_CASE("a lost game whose tester predicts an input is no refutation"
		* doctest::skip(!ltlsynt_available()))
	{
		auto i = tau_api::get_interpreter("always ((o62[t]:bv[1] = 1) "
			"|| !((i63[t]:bv[1] = 1) S ((i62[t]:bv[1] = 1) "
			"&& F(i63[t]:bv[1] = 1)))).");
		CHECK(i.has_value());
		CHECK(!report_has_code(i.report(), code::unsat));
	}
#endif // TAU_PACK_HAS_BA_BV

#ifdef TAU_PACK_HAS_BA_SBF
	// The LTL route synthesised no strategy and did not show that none
	// exists: the answer keeps the code of why. It added "no strategy was
	// synthesised" with code unsat.
	TEST_CASE("an LTL run refused under the finite semantics") {
		option_text_guard semantics("ltl-semantics", "finite");
		auto i = tau_api::get_interpreter(
			"always (sometimes o41[t]:sbf = 1).");
		CHECK(!i.has_value());
		CHECK(report_fails_only_with(i.report(), code::invalid_argument));
		// the refusal itself, not another invalid argument
		CHECK(nodes_named(i.report(), "ltl-semantics finite decides a "
			"specification over finite traces only; a run or a program "
			"follows it over infinite traces, so it needs ltl-semantics "
			"infinite") == 1);
	}
#endif // TAU_PACK_HAS_BA_SBF

	TEST_CASE("an LTL run of a shape the skeleton has no proposition for") {
		auto i = tau_api::get_interpreter(
			"always (all x (sometimes i51[t] = x)).");
		CHECK(!i.has_value());
		CHECK(report_fails_only_with(i.report(),
			code::unsupported_operation));
		// the skeleton's refusal itself, not another unsupported operation
		CHECK(nodes_named(i.report(), "the LTL skeleton has no proposition "
			"for a data quantifier `all` over streams under a temporal "
			"operator; "
			"realizability could not be decided") == 1);
	}

#ifdef TAU_PACK_HAS_BA_BV
	// An undecided disjunct beside a refuted one leaves the spec undecided,
	// in either order: the refutation of the other clause is a warning, and
	// the answer is the give-up at the time budget the user set for a
	// bitvector question (bv-solve-timeout). The spec reads no input, so
	// the safety pipeline decides each disjunct alone.
	TEST_CASE("an undecided disjunct beside a refuted one is not refuted"
		* doctest::skip(!bounded_calls_available()
			&& !bounded_children_available()))
	{
		option_text_guard budget("bv-solve-timeout", "3");
		const std::string undecided = "(always (((o102[t+1]:bv[32] "
			"* o102[t+1]:bv[32]) <= o101[t]:bv[32]) && ((o101[t+1]:bv[32] "
			"+ o102[t+1]:bv[32]) < (o101[t]:bv[32] + o102[t]:bv[32]))))";
		const std::string refuted = "(always (o103[t+1]:bv[8] = {0}:bv[8] "
			"&& o103[t+1]:bv[8] != o103[t]:bv[8]))";
		for (const std::string& spec : { undecided + " || " + refuted,
			refuted + " || " + undecided })
		{
			CAPTURE(spec);
			auto i = tau_api::get_interpreter(spec + ".");
			CHECK(!i.has_value());
			const std::string errors = error_codes(i.report());
			CAPTURE(errors);
			CHECK(!report_has_code(i.report(), code::unsat));
			CHECK(report_has_code(i.report(), code::solver_error));
		}
	}

	// A clause whose two parts both stop at the bv time budget: the report
	// of the first part stands for the clause, and the other part's report
	// is kept beside it, as a candidate that did not decide the clause. It
	// was dropped.
	TEST_CASE("each failed part of a clause is in its report"
		* doctest::skip(!bounded_calls_available()
			&& !bounded_children_available()))
	{
		option_text_guard budget("bv-solve-timeout", "3");
		auto part = [](const std::string& a, const std::string& b) {
			return "always ([t > 0] -> (((" + b + "[t]:bv[32] * " + b + "[t]:bv[32]) "
				"<= " + a + "[t-1]:bv[32]) && ((" + a + "[t]:bv[32] + "
				+ b + "[t]:bv[32]) < (" + a + "[t-1]:bv[32] + " + b
				+ "[t-1]:bv[32]))))";
		};
		auto i = tau_api::get_interpreter(part("o111", "o112") + " && "
			+ part("o114", "o115") + ".");
		CHECK(!i.has_value());
		const std::string errors = error_codes(i.report());
		CAPTURE(errors);
		CHECK(!report_has_code(i.report(), code::unsat));
		CHECK(report_has_code(i.report(), code::solver_error));
		const std::string why
			= "the specification part did not decide its clause";
		CHECK(nodes_named(i.report(), why) == 1);
		CHECK(names_candidate(i.report(), why));
	}
#endif // TAU_PACK_HAS_BA_BV
}
