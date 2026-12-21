// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// A specification `run` refuses as the user's error, a stream named with a
// reserved internal prefix or a free variable, gets the same error from
// every command that gives a verdict on it: the same code, message and
// offending name. Before, `realizable` answered T, or, where the self-check
// ran, gave its internal error, as if Tau contradicted itself.
//
// The refusal is pinned for `run` and for each command alone, so that a
// diagnostic both lose is missed too. The input is checked once, as the user
// wrote it, in full: a name Tau generates later is no name of the user's,
// and a stream the user names like a program set's hidden one is refused.

#include "test_init.h"
#include "test_tau_helpers.h"

#include <sstream>
#include <string>
#include <utility>
#include <vector>

using namespace idni::tau_lang;

namespace {

// rep as printed.
std::string report_of(const report& rep) {
	std::ostringstream os;
	rep.print(os);
	return os.str();
}

using diagnostics = std::vector<std::pair<code, std::string>>;

// The errors and the warnings of rep, each with its code and its message and
// labels: all of them, so that a diagnostic lost by `run` and by a command
// alike still differs from the refusal pinned below.
diagnostics diagnostics_of(const report& rep) {
	diagnostics out;
	for (size_t k = 0; k < rep.nodes().size(); ++k) {
		const auto tag = rep.nodes()[k].tag;
		if (is_error(tag) || is_warning(tag))
			out.emplace_back(tag, rep.format_message(k));
	}
	return out;
}

// d, one diagnostic a line, for a failed check.
std::string text_of(const diagnostics& d) {
	std::string out;
	for (const auto& [c, message] : d)
		out += std::to_string(static_cast<unsigned>(c)) + " " + message
			+ "\n";
	return out;
}

// The refusal of a stream named name.
diagnostics reserved(const std::string& name) {
	return { { code::invalid_argument,
		"Stream name uses a reserved internal prefix (name=" + name + ")" } };
}

// The refusal of the free variable y.
diagnostics free_y() {
	return { { code::invalid_argument, "y is a free variable. A "
		"specification cannot have one: write <:y> for an uninterpreted "
		"constant, or bind y with a quantifier." } };
}

// `run` (get_interpreter of the spec text) refuses text with refusal.
void run_refuses(const std::string& text, const diagnostics& refusal) {
	auto program = api<node_t>::get_interpreter(text + ".");
	INFO(report_of(program.report()));
	INFO(text_of(diagnostics_of(program.report())));
	CHECK_FALSE(program.has_value());
	CHECK(diagnostics_of(program.report()) == refusal);
}

// verdict is no verdict, and refusal is all it says.
template <typename T>
void refused(const result<T>& verdict, const diagnostics& refusal) {
	INFO(report_of(verdict.report()));
	INFO(text_of(diagnostics_of(verdict.report())));
	CHECK_FALSE(verdict.has_value());
	CHECK(diagnostics_of(verdict.report()) == refusal);
}

} // namespace

TEST_CASE("a parsed subformula takes its time scope from its caller"
	* doctest::skip(!ltlsynt_available()))
{
	using a = api<node_t>;
	using t = tree<node_t>;
	const std::string part = "(o194[t]:sbf = 1) && F(o195[t]:sbf = 1)";
	const std::string rest = "G([t > 0] -> o194[t]:sbf = 0)";
	// Both outputs can be 1 at step zero, then o194 stays 0.
	auto direct = a::sat("F (" + part + ") && " + rest);
	REQUIRE(direct.has_value());
	REQUIRE(direct.value());
	auto suffix = a::get_formula(rest);
	REQUIRE(suffix.has_value());
	auto check = [&](tref body) {
		INFO(a::to_str(body));
		auto query = t::build_wff_and(
			t::build_wff_sometimes(body), suffix.value());
		auto answer = a::sat(query);
		INFO(report_of(answer.report()));
		REQUIRE(answer.has_value());
		CHECK(answer.value());
		auto alone = a::sat(body);
		CHECK_FALSE(alone.has_value());
		CHECK(report_of(alone.report()).find("too open") != std::string::npos);
	};
	for (bool mixed : {false, true}) {
		CAPTURE(mixed);
		auto body = mixed ? a::get_formula_or_term(part) : a::get_formula(part);
		REQUIRE(body.has_value());
		check(body.value());
		auto raw = mixed ? a::get_formula_or_term(part, false)
			: a::get_formula(part, false);
		REQUIRE(raw.has_value());
		auto inferred = a::infer(raw.value());
		INFO(report_of(inferred.report()));
		REQUIRE(inferred.has_value());
		check(inferred.value());
	}
	auto explicit_g = a::get_formula(
		"G(o194[t]:sbf = 1) && F(o195[t]:sbf = 1)");
	REQUIRE(explicit_g.has_value());
	auto strict = a::sat(t::build_wff_and(
		t::build_wff_sometimes(explicit_g.value()), suffix.value()));
	REQUIRE(strict.has_value());
	CHECK_FALSE(strict.value());
}

// The streams are named for this file: a stream's type holds for the whole
// process. o__warmup is a bv[1] stream here, the type of the marker Tau
// gives a kept warm-up: a user's o__warmup of another type, though refused,
// keeps its type for the process, and the marker then fails type inference.
TEST_SUITE("verdicts refuse what run refuses") {

	TEST_CASE("a reserved stream name gets the error of run"
		* doctest::skip(!ltlsynt_available()))
	{
		for (const std::string text : {
			// the safety route
			"G(o__warmup[t]:bv[1] = i161[t]:bv[1])",
			// the game
			"G F(o__warmup[t]:bv[1] = i161[t-1]:bv[1])" })
		{
			CAPTURE(text);
			run_refuses(text, reserved("o__warmup"));
			auto fm = api<node_t>::get_formula(text);
			REQUIRE(fm.has_value());
			for (const auto& [name, verdict] : {
				std::pair{ "realizable", api<node_t>::realizable(fm.value()) },
				std::pair{ "unrealizable",
					api<node_t>::unrealizable(fm.value()) },
				std::pair{ "sat", api<node_t>::sat(fm.value()) },
				std::pair{ "unsat", api<node_t>::unsat(fm.value()) },
				std::pair{ "valid", api<node_t>::valid(fm.value()) } })
			{
				CAPTURE(name);
				refused(verdict, reserved("o__warmup"));
			}
			for (bool realizability : { true, false }) {
				CAPTURE(realizability);
				refused(api<node_t>::unsat_core(fm.value(), realizability),
					reserved("o__warmup"));
			}
		}
	}

	// The C++ run of a formula refuses it before it builds a program, so
	// it needs no solver.
	TEST_CASE("the C++ run of a formula gets the error of run") {
		auto fm = api<node_t>::get_formula(
			"G(o__warmup[t]:bv[1] = i161[t]:bv[1])");
		REQUIRE(fm.has_value());
		io_context<node_t> ctx;
		refused(run<node_t>(fm.value(), ctx, 1), reserved("o__warmup"));
	}

	TEST_CASE("a free variable gets the error of run from realizable"
		* doctest::skip(!ltlsynt_available()))
	{
		for (const std::string text : {
			// the game
			"G(o162[t]:bv[2] = y:bv[2]) && G F(o163[t]:bv[2] = i162[t]:bv[2])",
			// the safety route
			"G(o164[t]:bv[2] = y:bv[2] + i164[t]:bv[2]) && "
				"G(o164[t]:bv[2] != i164[t]:bv[2])",
			// no stream: the whole-query solver
			"y:bv[2] = {1}:bv[2]" })
		{
			CAPTURE(text);
			run_refuses(text, free_y());
			auto fm = api<node_t>::get_formula(text);
			REQUIRE(fm.has_value());
			for (const auto& [name, verdict] : {
				std::pair{ "realizable", api<node_t>::realizable(fm.value()) },
				std::pair{ "unrealizable",
					api<node_t>::unrealizable(fm.value()) } })
			{
				CAPTURE(name);
				refused(verdict, free_y());
			}
			refused(api<node_t>::unsat_core(fm.value(), true), free_y());
		}
	}

	// The refusal does not wait for the self-check: with the check off,
	// realizable refuses as before. Before: T.
	TEST_CASE("the refusal does not depend on the self-check") {
		const std::string text = "G(o165[t]:bv[2] = y:bv[2] + "
			"i165[t]:bv[2]) && G(o165[t]:bv[2] != i165[t]:bv[2])";
		run_refuses(text, free_y());
		auto fm = api<node_t>::get_formula(text);
		REQUIRE(fm.has_value());
		const size_t saved = api<node_t>::get_ltl_self_check_steps();
		api<node_t>::set_ltl_self_check_steps(0);
		auto r = api<node_t>::realizable(fm.value());
		api<node_t>::set_ltl_self_check_steps(saved);
		refused(r, free_y());
	}

	// sat decides open formulas, and `run` refuses one: a T of sat has no
	// program to be checked on, so it stands with a warning, and is no
	// internal error. Before: the internal error of the check.
	TEST_CASE("sat answers on a free variable, unchecked") {
		auto fm = api<node_t>::get_formula("G(o166[t]:sbf = x)");
		REQUIRE(fm.has_value());
		auto r = api<node_t>::sat(fm.value());
		const std::string printed = report_of(r.report());
		INFO(printed);
		REQUIRE(r.has_value());
		CHECK(r.value());
		CHECK_FALSE(report_has_code(r.report(), code::internal_error));
		CHECK(printed.find("not checked on a run of its program")
			!= std::string::npos);
	}

	// Controls, the same before and after: an uninterpreted constant keeps
	// a specification closed, for `run` as for realizable. A variable that
	// normalization folds away is still free as written, where `run` looks
	// for one (review/ohad-prs, spec_free_variables), and is refused.
	TEST_CASE("what run takes, realizable decides") {
		run_refuses("G(o168[t]:sbf = 0) && z:sbf = z:sbf", { {
			code::invalid_argument, "z is a free variable. A "
			"specification cannot have one: write <:z> for an "
			"uninterpreted constant, or bind z with a quantifier." } });
		for (const std::string text : {
			"G(o167[t]:sbf = <:c>:sbf)" })
		{
			CAPTURE(text);
			auto program = api<node_t>::get_interpreter(text + ".");
			INFO(report_of(program.report()));
			CHECK(program.has_value());
			auto fm = api<node_t>::get_formula(text);
			REQUIRE(fm.has_value());
			auto r = api<node_t>::realizable(fm.value());
			INFO(report_of(r.report()));
			REQUIRE(r.has_value());
			CHECK(r.value());
		}
	}

	// valid decides the negation of its input, whose clause keeps its
	// warm-up with the marker o__warmup (pin_written_warm_ups). The input
	// is checked once, as written; the negation is Tau's own. Before: the
	// refusal of o__warmup, then UNKNOWN. The until holds at step 0 on a
	// trace with o170 = 1, so its negation is not valid. The formula is
	// read over finite traces, where its clause keeps the start at its
	// lookback and with it the warm-up: over infinite traces every
	// statement starts at step 0, and an until beside a read back is
	// refused there as not supported yet.
	TEST_CASE("a name Tau generates is no name of the user's"
		* doctest::skip(!ltlsynt_available()))
	{
		const std::string saved_semantics = ltl_semantics_param;
		struct restore { std::string s; ~restore() {
			ltl_semantics_param = s; } } restore_semantics{ saved_semantics };
		ltl_semantics_param = "finite";
		// as written, as the REPL reads it: the construction hooks would
		// fold the clause that keeps the warm-up
		const std::string text = "!((o169[t]:bv[2] = {1}:bv[2]) "
			"U ((o170[t]:bv[2] = {1}:bv[2]) "
			"&& o171[t-1]:bv[2] = o171[t-1]:bv[2]))";
		const size_t saved = api<node_t>::get_ltl_self_check_steps();
		for (size_t steps : { saved, size_t{ 0 } }) {
			CAPTURE(steps);
			api<node_t>::set_ltl_self_check_steps(steps);
			auto r = api<node_t>::valid(text);
			api<node_t>::set_ltl_self_check_steps(saved);
			INFO(report_of(r.report()));
			REQUIRE(r.has_value());
			CHECK_FALSE(r.value());
		}
	}

	// A program set's hidden streams are named w_ps...; a stream the user
	// names so is refused as `run` refuses it, and the rest of the
	// specification is checked as well. Before: the name exempted the
	// whole specification, and realizable answered T with the check off.
	TEST_CASE("a stream named like a program set's hidden one is refused") {
		const std::string text = "G(w_psfoo[t]:bv[2] = y:bv[2]) && "
			"G(o__warmup[t]:bv[1] = {1}:bv[1])";
		// `run` refuses the free variable y first (review/ohad-prs)
		run_refuses(text, free_y());
		auto fm = api<node_t>::get_formula(text);
		REQUIRE(fm.has_value());
		const size_t saved = api<node_t>::get_ltl_self_check_steps();
		for (size_t steps : { saved, size_t{ 0 } }) {
			CAPTURE(steps);
			api<node_t>::set_ltl_self_check_steps(steps);
			for (const auto& [name, verdict] : {
				std::pair{ "realizable", api<node_t>::realizable(fm.value()) },
				std::pair{ "sat", api<node_t>::sat(fm.value()) },
				std::pair{ "valid", api<node_t>::valid(fm.value()) } })
			{
				CAPTURE(name);
				refused(verdict, reserved("w_psfoo"));
			}
			for (bool realizability : { true, false }) {
				CAPTURE(realizability);
				refused(api<node_t>::unsat_core(fm.value(), realizability),
					reserved("w_psfoo"));
			}
			api<node_t>::set_ltl_self_check_steps(saved);
		}
	}

	// A specification is checked in full, as `run` reads a spec file: a
	// definition the main formula does not call is read too. Before: the
	// commands read the main formula only, and answered.
	TEST_CASE("a specification is checked in full, its definitions too") {
		const std::string text = "g(v:sbf) := o__ltl_s172[t]:sbf = v. "
			"G(o172[t]:sbf = 0)";
		run_refuses(text, reserved("o__ltl_s172"));
		auto spec = api<node_t>::get_spec_as_written(text + ".");
		REQUIRE(spec.has_value());
		for (const auto& [name, verdict] : {
			std::pair{ "realizable", api<node_t>::realizable(spec.value()) },
			std::pair{ "sat", api<node_t>::sat(spec.value()) },
			std::pair{ "valid", api<node_t>::valid(spec.value()) },
			std::pair{ "valid_spec",
				api<node_t>::valid_spec(spec.value()) } })
		{
			CAPTURE(name);
			refused(verdict, reserved("o__ltl_s172"));
		}
		for (bool realizability : { true, false }) {
			CAPTURE(realizability);
			refused(api<node_t>::unsat_core(spec.value(), realizability),
				reserved("o__ltl_s172"));
		}
	}

	// The free variables of a specification as written
	// (spec_free_variable_names): a call reaches the definitions of its
	// name and number of arguments, and of its number of offsets or, for
	// the fixpoint call `h(x)` of an indexed family h[n](x), of every one.
	// The verdict commands decide the specification afterwards and give
	// the same refusal for a variable they see, so this is asked alone.
	// Before: the body of a family called only by `h(x)` was not scanned,
	// and y was not reported.
	TEST_CASE("a fixpoint call reaches the family it names") {
		const std::string family = "h[0](x:sbf) := x = 0. "
			"h[n](x:sbf) := x = y:sbf && h[n-1](x). ";
		for (const std::string main : {
			"G(h(o196[t]:sbf))", "G(h[1](o196[t]:sbf))" })
		{
			CAPTURE(main);
			auto spec = api<node_t>::get_spec_as_written(
				family + main + ".");
			REQUIRE(spec.has_value());
			CHECK(spec_free_variable_names<node_t>(spec.value())
				== std::vector<std::string>{ "y" });
		}
	}

	// The AIGER export checks its input as written, before simplification
	// folds the reserved name away. Before: it gave the circuit.
	TEST_CASE("the AIGER export checks its input as written"
		* doctest::skip(!ltlsynt_available()))
	{
		const std::string text = "G((o__ltl_s173[t]:bv[1] = "
			"o__ltl_s173[t]:bv[1]) && o173[t]:bv[1] = i173[t]:bv[1])";
		run_refuses(text, reserved("o__ltl_s173"));
		refused(api<node_t>::aiger(text + "."), reserved("o__ltl_s173"));
		refused(api<node_t>::bit_spec(text + "."), reserved("o__ltl_s173"));
	}
}

TEST_CASE("a specification must bind its time variable") {
	using a = api<node_t>;
	auto check = [](const auto& result) {
		const auto message = report_of(result.report());
		INFO(message);
		CHECK_FALSE(result.has_value());
		CHECK(message.find("too open") != std::string::npos);
		CHECK(message.find("G (...)") != std::string::npos);
		CHECK(message.find("absolute step") != std::string::npos);
	};
	for (const std::string text : {
		"!(o191[t]:sbf = 0)", "[t > 2]",
		"T || (o191[t]:sbf = 0)",
		"(o191[t]:sbf = 0) && G(o191[t]:sbf = 0)",
		"(o191[t]:sbf = 0) || F(o192[t]:sbf = 0)" })
	{
		CAPTURE(text);
		check(a::sat(text));
		check(a::unsat(text));
		check(a::valid(text));
		check(a::realizable(text));
		check(a::get_interpreter(text + "."));
	}
	auto fm = a::get_formula("o191[t]:sbf = 0");
	REQUIRE(fm.has_value());
	check(a::sat(fm.value()));
	check(a::get_interpreter(fm.value()));
	// the C++ run of a formula reads no implicit always into it either:
	// get_formula gives each formula back as written
	for (const std::string text : {
		"o191[t]:sbf = 0", "!(o191[t]:sbf = 0)",
		"(o191[t]:sbf = 0) && G(o191[t]:sbf = 0)" })
	{
		CAPTURE(text);
		auto parsed = a::get_formula(text);
		REQUIRE(parsed.has_value());
		io_context<node_t> ctx;
		check(run<node_t>(parsed.value(), ctx, 1));
	}
	// a bare read in a disjunction with sometimes never reaches the C++
	// run: get_formula refuses it, as the REPL does
	{
		auto beside_sometimes = a::get_formula(
			"(o191[t]:sbf = 0) || F(o192[t]:sbf = 0)");
		INFO(report_of(beside_sometimes.report()));
		CHECK_FALSE(beside_sometimes.has_value());
	}
	check(a::aiger("o193[t-1]:bv[1] = 0."));
	for (const std::string text : {
		"p(x:sbf) := x = 0.\no191 : sbf := out console.\np(o191[t]).",
		"p(x:sbf) := x = 0.\no191 : sbf := out console.\np(o191[t]) && F(o191[t] = 0).",
		"p(x:sbf) := x = x.\no191 : sbf := out console.\np(o191[t]).",
		"p(x:sbf) := o191[t]:sbf = x.\no191 : sbf := out console.\np(0:sbf)." })
	{
		CAPTURE(text);
		check(a::sat(text));
		check(a::get_interpreter(text));
	}
	for (const std::string text : {
		"p(x:sbf) := G(x = 0).\no191 : sbf := out console.\np(o191[t]).",
		"p(x:sbf) := o191[t]:sbf = x.\no191 : sbf := out console.\nG (p(0:sbf))." })
	{
		CAPTURE(text);
		auto program = a::get_interpreter(text);
		INFO(report_of(program.report()));
		CHECK(program.has_value());
	}
	for (const std::string text : {
		"o191[0]:sbf = 0", "G(o191[t]:sbf = 0)",
		"F([t > 2] && o191[t]:sbf = 0)" })
	{
		CAPTURE(text);
		auto sat = a::sat(text);
		INFO(report_of(sat.report()));
		REQUIRE(sat.has_value());
		CHECK(sat.value());
	}
}

// A call of the fixpoint form `h(x)` reaches the family h[n](x) for
// implicit_always_conjuncts, as everywhere else: the stream its body reads
// at the current step makes the conjunct an implicit `always`. Before: the
// call was matched to the exact signature, which has an offset, and the
// body was not read. H can bind the read in the body or at the call.
TEST_CASE("a fixpoint call reads the body of the family it names") {
	using t = tree<node_t>;
	using tt = t::traverser;
	for (const char* text : {
		"h[0](x:sbf) := x = 0. h[n](x:sbf) := H (o197[t]:sbf = x) "
			"&& h[n-1](x). h(0:sbf).",
		"h[0](x:sbf) := x = 0. h[n](x:sbf) := o197[t]:sbf = x "
			"&& h[n-1](x). H (h(0:sbf))." })
	{
		CAPTURE(text);
		auto spec = api<node_t>::get_spec_as_written(text);
		REQUIRE_MESSAGE(spec.has_value(), spec.report());
		tref root = spec.value();
		if (t::get(root).is(t::start)) root = t::get(root).first();
		const trefs defs = t::get(root).select_top(is<node_t, t::rec_relation>);
		tref main = tt(root) | t::main | tt::first | tt::ref;
		REQUIRE(main != nullptr);
		CHECK(implicit_always_conjuncts<node_t>(main, defs).size() == 1);
	}
	auto unbound = api<node_t>::get_spec_as_written(
		"h[0](x:sbf) := x = 0. h[n](x:sbf) := o197[t]:sbf = x "
		"&& h[n-1](x). h(0:sbf).");
	CHECK_FALSE(unbound.has_value());
}
