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
// process.
TEST_SUITE("verdicts refuse what run refuses") {

	TEST_CASE("a reserved stream name gets the error of run"
		* doctest::skip(!ltlsynt_available()))
	{
		for (const std::string text : {
			// the safety route
			"G(o__ltl_s1[t]:bv[1] = i161[t]:bv[1])",
			// the game
			"G F(o__ltl_s1[t]:bv[1] = i161[t-1]:bv[1])" })
		{
			CAPTURE(text);
			run_refuses(text, reserved("o__ltl_s1"));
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
				refused(verdict, reserved("o__ltl_s1"));
			}
			for (bool realizability : { true, false }) {
				CAPTURE(realizability);
				refused(api<node_t>::unsat_core(fm.value(), realizability),
					reserved("o__ltl_s1"));
			}
		}
	}

	// The C++ run of a formula refuses it before it builds a program, so
	// it needs no solver.
	TEST_CASE("the C++ run of a formula gets the error of run") {
		auto fm = api<node_t>::get_formula(
			"G(o__ltl_s1[t]:bv[1] = i161[t]:bv[1])");
		REQUIRE(fm.has_value());
		io_context<node_t> ctx;
		refused(run<node_t>(fm.value(), ctx, 1), reserved("o__ltl_s1"));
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

	// sat refuses an open formula, as `run` does. Before: a T that no
	// program could check.
	TEST_CASE("sat refuses a free variable") {
		auto fm = api<node_t>::get_formula("G(o166[t]:sbf = x)");
		REQUIRE(fm.has_value());
		auto r = api<node_t>::sat(fm.value());
		const std::string printed = report_of(r.report());
		INFO(printed);
		CHECK_FALSE(r.has_value());
		CHECK(report_has_code(r.report(), code::invalid_argument));
		CHECK(printed.find("x is a free variable: write <:x>")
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

	// valid decides the negation of its input. The input is checked once,
	// as written; the negation is Tau's own. The until holds on a trace
	// of two steps with o170 = 1 at step 1, so its negation is not valid. The formula is
	// read over finite traces.
	TEST_CASE("a name Tau generates is no name of the user's"
		* doctest::skip(!ltlsynt_available()))
	{
		const std::string saved_semantics = ltl_semantics_param;
		struct restore { std::string s; ~restore() {
			ltl_semantics_param = s; } } restore_semantics{ saved_semantics };
		ltl_semantics_param = "finite";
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
			"G(o__ltl_s1[t]:bv[1] = {1}:bv[1])";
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
// at the current step is bound by H around the call.
TEST_CASE("a fixpoint call reads the body of the family it names") {
	using t = tree<node_t>;
	using tt = t::traverser;
	// H may enclose the call. Inside the indexed rule it is a syntax error.
	auto temporal = api<node_t>::get_spec_as_written(
		"h[0](x:sbf) := x = 0. h[n](x:sbf) := H (o197[t]:sbf = x) "
		"&& h[n-1](x). h(0:sbf).");
	CHECK_FALSE(temporal.has_value());
	const char* text = "h[0](x:sbf) := x = 0. h[n](x:sbf) := o197[t]:sbf = x "
		"&& h[n-1](x). H (h(0:sbf)).";
	auto spec = api<node_t>::get_spec_as_written(text);
	REQUIRE_MESSAGE(spec.has_value(), spec.report());
	tref root = spec.value();
	if (t::get(root).is(t::start)) root = t::get(root).first();
	const trefs defs = t::get(root).select_top(is<node_t, t::rec_relation>);
	tref main = tt(root) | t::main | tt::first | tt::ref;
	REQUIRE(main != nullptr);
	CHECK(implicit_always_conjuncts<node_t>(main, defs).size() == 1);
	auto unbound = api<node_t>::get_spec_as_written(
		"h[0](x:sbf) := x = 0. h[n](x:sbf) := o197[t]:sbf = x "
		"&& h[n-1](x). h(0:sbf).");
	CHECK_FALSE(unbound.has_value());
}

// README, Lookback initialization. Each specification has several faults at once; the first refused one is reported. On the all-zero trace only the missing comparison at 0 can change
// the last clause. An absolute negative step, in contrast, is never played.
TEST_CASE("a specification keeps its first refusal at each entry point") {
	using a = api<node_t>;
	const std::string t = "o201[t]:bv[1] = 0", r = "G(o__ltl_s1[t]:bv[1] = 0)",
		v = "G(o202[t]:bv[1] = y:bv[1])", n = "G(o203[-1]:bv[1] = 0)",
		l = "G(o204[t-1]:bv[1] = 0)";
	const std::string clauses[] = { t, r, v, n, l };
	// The columns name the original diagnostic, before any folding.
	struct question {
		int left, right;
		char formula, program, text_formula, text_program, file, added, tree, bit, update;
	};
	for (const question& q : std::vector<question>{
		{0,0, 'T','T','T','T','T','T','T','T','T'},
		{1,1, 'R','R','R','R','R','R','-','R','-'},
		{2,2, 'Q','V','Q','V','V','V','V','V','U'},
		{3,3, 'N','N','N','N','N','N','N','N','A'},
		{4,4, 'L','L','L','L','L','L','L','S','B'},
		{0,1, 'R','R','T','T','T','T','T','T','T'},
		{0,2, 'T','T','T','T','T','T','T','T','T'},
		{0,3, 'T','T','T','T','T','T','T','T','T'},
		{0,4, 'T','T','T','T','T','T','T','T','T'},
		{1,2, 'R','R','R','R','V','V','V','V','U'},
		{1,3, 'R','R','R','R','R','R','N','R','A'},
		{1,4, 'R','R','R','R','R','R','R','S','B'},
		{2,3, 'N','N','N','N','V','V','V','V','U'},
		{2,4, 'Q','V','Q','Q','Q','V','V','S','U'},
		{3,4, 'N','N','N','N','N','N','N','S','A'} })
	{
		definitions_scope<node_t> session;
		a::reset_definitions();
		std::string text = "(" + clauses[q.left] + ")";
		if (q.left != q.right) text += " && (" + clauses[q.right] + ")";
		CAPTURE(text);
		auto first = [](const char* entry, const auto& answer, char expected) {
			CAPTURE(entry);
			INFO(report_of(answer.report()));
			if (expected == '-') { CHECK(answer.has_value()); return; }
			CHECK_FALSE(answer.has_value());
			const auto d = diagnostics_of(answer.report());
			REQUIRE_FALSE(d.empty());
			const auto& [tag, message] = d.front();
			if (expected == 'V') return refused(answer, free_y());
			if (expected == 'R') return refused(answer, reserved("o__ltl_s1"));
			if (expected == 'Q') return refused(answer, {{code::invalid_argument,
				"y is a free variable: write <:y> for an uninterpreted constant, "
				"which has one value for the whole trace, or quantify it inside "
				"the temporal operator, as in `always (ex y ...)`."}});
			if (expected == 'T') {
				CHECK(tag == code::invalid_argument);
				CHECK(message.starts_with("Specification is too open. Time t occurs "
					"outside a temporal operator. Write G (...) around the formula "
					"or use an absolute step"));
				return; // a text decision may include the second parser's report
			}
			CHECK(d.size() == 1);
			if (expected == 'N') {
				CHECK(tag == code::invalid_argument);
				CHECK(message.starts_with("the stream position o203[-1]"));
				CHECK(message.ends_with(" is before step 0, which no run plays"));
				return;
			}
			if (expected == 'U' || expected == 'A' || expected == 'B') {
				CHECK(tag == code::invalid_argument);
				CHECK(message.starts_with(expected == 'U' ? "the formula has a free variable"
					: expected == 'A' ? "the formula can depend on o203 at step 0, whose value was not given"
					: "the formula can depend on o204 at step 0, whose value was not given"));
				return;
			}
			CHECK(tag == code::unsupported_operation);
			CHECK(message.starts_with("the read o204[t-1]"));
			CHECK(message.find(expected == 'L' ? "the formula can depend on it"
				: "the statement can depend on it") != std::string::npos);
			CHECK(message.find("Cover the read with a time constraint, as in "
				"[t > 0] -> ...") != std::string::npos);
		};
		auto verdicts = [&](const auto& input, const auto& core, char f, char p) {
			first("sat", a::sat(input), f);
			first("unsat", a::unsat(input), f);
			first("valid", a::valid(input), f);
			first("valid_spec", a::valid_spec(input), f);
			first("realizable", a::realizable(input), p);
			first("unrealizable", a::unrealizable(input), p);
			first("sat core", a::unsat_core(core, false), f);
			first("realizability core", a::unsat_core(core, true), p);
		};
		const std::string file = text + ".";
		verdicts(text, file, q.text_formula, q.text_program);
		first("file", a::get_interpreter(file), q.file);
		tau_spec<node_t> parsed;
		REQUIRE(parsed.parse(file));
		first("parsed", a::get_interpreter(parsed), q.file);
		first("bits", a::bit_spec(file), q.bit);
		first("aiger", a::aiger(file), q.bit);
		// The supplied step gives neither o203 nor o204 a value.
		first("after", a::realizable_after(text, "i208[0]:bv[1] = 0"), q.update);

		auto fm = a::get_formula(text);
		REQUIRE_MESSAGE(fm.has_value(), report_of(fm.report()));
		verdicts(fm.value(), fm.value(), q.formula, q.program);
		tau_spec<node_t> added;
		REQUIRE(added.add(fm.value()));
		first("added", a::get_interpreter(added), q.added);
		first("tree", a::get_interpreter(fm.value()), q.tree);
		first("run", run<node_t>(fm.value(), io_context<node_t>{}, 1), q.added);

		auto initial = a::get_interpreter("always T.");
		REQUIRE(initial.has_value());
		auto& i = initial.value();
		auto revision = [&](const auto& answer) {
			INFO(report_of(answer.report()));
			if (q.update == 'T') return first("revision", answer, 'T');
			REQUIRE(answer.has_value());
			if (q.update == '-') {
				CHECK_FALSE(a::last_update(i).reason.has_value());
				return;
			}
			CHECK(a::last_update(i).reason == (q.update == 'U'
				? update_refusal::free_variable : update_refusal::history));
			const auto said = report_of(answer.report());
			if (q.update == 'U') CHECK(said.find(free_y().front().second
				+ " The update is not applied.") != std::string::npos);
			if (q.update == 'A') CHECK(said.find("the update reads o203 at step -1")
				!= std::string::npos);
			if (q.update == 'B') CHECK(said.find("the update reads o204 at step -1, "
				"which does not exist") != std::string::npos);
			CHECK(a::spec_revision(i) == 0);
		};
		revision(a::can_extend(i, text));
		revision(a::preview(i, text));
		revision(a::update(i, text));
	}
}

TEST_CASE("only a choice that changes the whole specification prevents a start"
	* doctest::skip(!ltlsynt_available()))
{
	using a = api<node_t>;
	definitions_scope<node_t> session;
	a::reset_definitions();
	// Either the guard covers step zero or the other statement already
	// requires the consequent. The constant-zero trace meets both specs.
	for (const std::string text : {
		"G([t > 0] -> o204[t-1]:bv[1] = 0)",
		"G(o204[t]:bv[1] = 0) && G(o204[t-1]:bv[1] = 1 -> o204[t]:bv[1] = 0)" })
	{
		CAPTURE(text);
		auto sat = a::sat(text), plays = a::realizable(text);
		REQUIRE(sat.has_value());
		CHECK(sat.value());
		REQUIRE(plays.has_value());
		CHECK(plays.value());
		CHECK(a::get_interpreter(text + ".").has_value());
	}
	// After step zero one of these comparisons always holds. At zero
	// they have independent choices and can both fail.
	const std::string two = "G(o204[t-1]:bv[1] = 0 || o204[t-1]:bv[1] != 0)";
	auto refused_read = [](const auto& answer) {
		CHECK_FALSE(answer.has_value());
		CHECK(report_of(answer.report()).find("the formula can depend on it")
			!= std::string::npos);
	};
	refused_read(a::sat(two));
	refused_read(a::realizable(two));
	refused_read(a::get_interpreter(two + "."));
}

TEST_CASE("a run reports each written warning once before folding"
	* doctest::skip(!ltlsynt_available()))
{
	using a = api<node_t>;
	const std::string dead = "G([t < 0] -> o205[t]:bv[1] = 1)";
	const std::string past = "H(o207[t]:bv[1] = 0)";
	const std::string next = "G(X o206[t]:bv[1] = 1)";
	// A refused run still gives the warnings that precede the refusal.
	for (const auto& text : { dead, past, next, dead + " && " + past,
		dead + " && " + next, past + " && " + next }) {
		CAPTURE(text);
		auto answer = a::get_interpreter(text + ".");
		INFO(report_of(answer.report()));
		std::vector<std::string> expected;
		if (text.contains(dead)) expected.emplace_back("this time constraint never holds");
		if (text.contains(next)) expected.emplace_back("X is not an operator");
		if (text.contains(past)) expected.emplace_back("a part with no future temporal operator");
		if (text.contains(next)) expected.emplace_back("X is a free variable");
		const auto said = diagnostics_of(answer.report());
		REQUIRE(said.size() == expected.size());
		for (size_t j = 0; j < said.size(); ++j)
			CHECK(said[j].second.starts_with(expected[j]));
	}
}
