// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_bool_only_helpers.h"

#include <algorithm>

// The following test suites represent correct sentences of a tau nso_rr or
// library and as such must be parsed correctly and satisfy the structural checks
// we perform on the parsed nso_rr (as the rest of the code assumes such structure).

// TODO (LOW) why "$X := { : src_code } bf_and { bool : src_code }." is parsed
//
// improperly? bf | ba_constant | ...
//
// Check if still hapopens after the latest changes to the grammar.

tt get_main(const char* sample) {
	tau::get_options opts = { .reget_with_hooks = false };
	return tt(tau::get(sample, opts).value_or(nullptr)) | tau::spec | tau::main;
}

tt get_bf(const char* sample) {
	tau::get_options opts = {
		.parse = { .start = tau::bf },
		.reget_with_hooks = false
	};
	return tt(tau::get(sample, opts).value_or(nullptr));

}

tt get_rec_relation(const char* sample) {
	tau::get_options opts = {
		.reget_with_hooks = false
	};
	tref n = tau::get(sample, opts).value_or(nullptr);
	return tt(n) | tau::spec | tau::definitions | tau::rec_relation;
}


TEST_SUITE("parsing only main") {

	TEST_CASE("nso_rr main") {
		const char* sample = " Z = 0 .";
		CHECK( get_main(sample).has_value() );
	}
}

TEST_SUITE("parsing basic wff nso_rr") {

	TEST_CASE("nso_rr wff_rec_relation y1") {
		const char* sample =
			"g[0](Y) := T."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr wff_rec_relation y3") {
		const char* sample =
			"g[N](Y) := T."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr wff_rec_relation y5") {
		const char* sample =
			"g[N - 1](Y) := T."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr wff_rec_relation y6") {
		const char* sample =
			"h[0](Y) := T."
			"g[0](Y) := h[0](Y)."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr wff_rec_relation y8") {
		const char* sample =
			"h[0](Y) := T."
			"g[0](Y) := h[N](Y)."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr wff_rec_relation y10") {
		const char* sample =
			"h[0](Y) := T."
			"g[0](Y) := h[N - 1](Y)."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}
}

TEST_SUITE("parsing basic bf nso_rr") {

	TEST_CASE("nso_rr bf_rec_relation y1") {
		const char* sample =
			"g[0](Y):tau := 1."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr bf_rec_relation y3") {
		const char* sample =
			"g[N](Y):tau := 1."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr bf_rec_relation y5") {
		const char* sample =
			"g[N - 1](Y):tau := 1."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr bf_rec_relation y6") {
		const char* sample =
			"h[0](Y):tau := 1."
			"g[0](Y):tau := h[0](Y)."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr bf_rec_relation y8") {
		const char* sample =
			"h[0](Y):tau := 1."
			"g[0](Y):tau := h[N](Y)."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr bf_rec_relation y10") {
		const char* sample =
			"h[0](Y):tau := 1."
			"g[0](Y):tau := h[N - 1](Y)."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}
}

TEST_SUITE("parsing basic wff nso_rr in main") {

	TEST_CASE("nso_rr wff_rec_relation in main y1") {
		const char* sample =
			"g[0](Y) := T."
			"g[0](Y).";
		CHECK( get_main(sample).has_value() );
	}

	TEST_CASE("nso_rr wff_rec_relation in main y3") {
		const char* sample =
			"g[0](Y) := T."
			"g[N](Y).";
		CHECK( get_main(sample).has_value() );
	}

	TEST_CASE("nso_rr wff_rec_relation in main y5") {
		const char* sample =
			"g[0](Y) := T."
			"g[N - 1](Y).";
		CHECK( get_main(sample).has_value() );
	}
}

TEST_SUITE("parsing basic bf nso_rr in main") {

	TEST_CASE("nso_rr bf_rec_relation in main y1") {
		const char* sample =
			"(g[0, 0](Y) = 0:tau).";
		CHECK( get_main(sample).has_value() );
	}

	TEST_CASE("nso_rr bf_rec_relation in main y3") {
		const char* sample =
			"(g[N, 0](Y) = 0:tau).";
		CHECK( get_main(sample).has_value() );
	}

	TEST_CASE("nso_rr bf_rec_relation in main y5") {
		const char* sample =
			"(g[N - 1](Y) = 0:tau).";
		CHECK( get_main(sample).has_value() );
	}

}

TEST_SUITE("parsing basic wff nso_rr (2d): 1th var check") {

	TEST_CASE("nso_rr wff_rec_relation y1") {
		const char* sample =
			"g[0, 0](Y) := T."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr wff_rec_relation y3") {
		const char* sample =
			"g[N, 0](Y) := T."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr wff_rec_relation y5") {
		const char* sample =
			"g[N - 1, 0](Y) := T."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr wff_rec_relation y6") {
		const char* sample =
			"h[0](Y)    := T."
			"g[0, 0](Y) := h[0](Y)."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr wff_rec_relation y8") {
		const char* sample =
			"h[0](Y)    := T."
			"g[0, 0](Y) := h[N](Y)."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr wff_rec_relation y10") {
		const char* sample =
			"h[0](Y)    := T."
			"g[0, 0](Y) := h[N - 1](Y)."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}
}

TEST_SUITE("parsing basic bf nso_rr (2d): 1th var check") {

	TEST_CASE("nso_rr bf_rec_relation y1") {
		const char* sample =
			"g[0, 0](Y):tau := 1."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr bf_rec_relation y3") {
		const char* sample =
			"g[N, 0](Y):tau := 1."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr bf_rec_relation y5") {
		const char* sample =
			"g[N - 1, 0](Y):tau := 1."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr bf_rec_relation y6") {
		const char* sample =
			"h[0](Y):tau    := 1."
			"g[0, 0](Y):tau := h[0](Y)."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr bf_rec_relation y8") {
		const char* sample =
			"h[0](Y):tau    := 1."
			"g[0, 0](Y):tau := h[N](Y)."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}

	TEST_CASE("nso_rr bf_rec_relation y10") {
		const char* sample =
			"h[0](Y):tau    := 1."
			"g[0, 0](Y):tau := h[N - 1](Y)."
			"T.";
		CHECK( get_rec_relation(sample).has_value() );
	}
}

TEST_SUITE("parsing inputs") {

	TEST_CASE("fix lookback") {
		const char* sample = "( i1[0] = 0 ).";
		CHECK( get_main(sample).has_value() );
	}

	TEST_CASE("capture lookback") {
		const char* sample = "( i1[n] = 0 ).";
		CHECK( get_main(sample).has_value() );
	}

	TEST_CASE("variable lookback") {
		const char* sample = "( i1[t] = 0 ).";
		CHECK( get_main(sample).has_value() );
	}

	TEST_CASE("shift capture lookback") {
		const char* sample = "( i1[n - 1] = 0 ).";
		CHECK( get_main(sample).has_value() );
	}

	TEST_CASE("shift variable lookback") {
		const char* sample = "( i1[t - 1] = 0 ).";
		CHECK( get_main(sample).has_value() );
	}
}

TEST_SUITE("parsing outputs") {

	TEST_CASE("fix lookback") {
		const char* sample = "( o1[0] = 0 ).";
		CHECK( get_main(sample).has_value() );
	}

	TEST_CASE("capture lookback") {
		const char* sample = "( o1[n] = 0 ).";
		CHECK( get_main(sample).has_value() );
	}

	TEST_CASE("variable lookback") {
		const char* sample = "( o1[t] = 0 ).";
		CHECK( get_main(sample).has_value() );
	}

	TEST_CASE("shift capture lookback") {
		const char* sample = "( o1[n - 1] = 0 ).";
		CHECK( get_main(sample).has_value() );
	}

	TEST_CASE("shift variable lookback") {
		const char* sample = "( o1[t - 1] = 0 ).";
		CHECK( get_main(sample).has_value() );
	}
}

TEST_SUITE("parsing wwf formulas ") {

	TEST_CASE("!") {
		const char* sample = "! ( Z = 0 ).";
		auto neg_formula = get_main(sample) | tau::wff | tau::wff_neg;
		CHECK( neg_formula.has_value() );
	}

	TEST_CASE("&&") {
		const char* sample = "( Z = 0 ) && ( X = 0 ).";
		auto and_formula = get_main(sample) | tau::wff | tau::wff_and;
		CHECK( and_formula.has_value() );
	}

	TEST_CASE("||") {
		const char* sample = "( Z = 0 ) || ( X = 0 ).";
		auto or_formula = get_main(sample) | tau::wff | tau::wff_or;
		CHECK( or_formula.has_value() );
	}

	TEST_CASE("^^") {
		const char* sample = "( Z = 0 ) ^^ ( X = 0 ).";
		auto xor_formula = get_main(sample) | tau::wff | tau::wff_xor;
		CHECK( xor_formula.has_value() );
	}

	TEST_CASE("?") {
		const char* sample = "$X ? $Y : $Z.";
		auto cond_formula = get_main(sample) | tau::wff | tau::wff_conditional;
		CHECK( cond_formula.has_value() );
	}

	TEST_CASE("= 0") {
		const char* sample = " Z = 0 .";
		auto eq_formula = get_main(sample) | tau::wff | tau::bf_eq;
		CHECK( eq_formula.has_value() );
	}

	TEST_CASE("!= 0") {
		const char* sample = " Z != 0 .";
		auto neq_formula = get_main(sample) | tau::wff | tau::bf_neq;
		CHECK( neq_formula.has_value() );
	}

	TEST_CASE("<") {
		const char* sample = " X < Y .";
		auto lt_formula = get_main(sample) | tau::wff | tau::bf_lt;
		CHECK( lt_formula.has_value() );
	}

	TEST_CASE("<=") {
		const char* sample = " X <= Y .";
		auto lteq_formula = get_main(sample) | tau::wff | tau::bf_lteq;
		CHECK( lteq_formula.has_value() );
	}

	TEST_CASE(">") {
		const char* sample = "X > Y.";
		auto gt_formula = get_main(sample) | tau::wff | tau::bf_gt;
		CHECK( gt_formula.has_value() );
	}

	TEST_CASE("all") {
		const char* sample =
			"all Z ( Z = 0 ) .";
		auto all_formula = get_main(sample) | tau::wff 	| tau::wff_all;
		CHECK( all_formula.has_value() );
	}

	TEST_CASE("ex") {
		const char* sample =
			"ex Z ( Z = 0 ) .";
		auto ex_formula = get_main(sample) | tau::wff 	| tau::wff_ex;
		CHECK( ex_formula.has_value() );
	}
}

TEST_SUITE("parsing bf formulas ") {

	TEST_CASE("fall") {
		const char* sample =
			"fall x, y x & y";
		auto fall_formula = get_bf(sample) | tau::bf_fall;
		CHECK( fall_formula.has_value() );
	}

	TEST_CASE("fex") {
		const char* sample =
			"fex x, y x | y";
		auto fex_formula = get_bf(sample) | tau::bf_fex;
		CHECK( fex_formula.has_value() );
	}
}

TEST_SUITE("regression/disallow T and F as variables") {

	TEST_CASE("T is not a variable") {
		const char* sample =
			"T = 0.";
		auto src = tau::get(sample).value_or(nullptr);
		CHECK( src == nullptr );
	}

	TEST_CASE("F is not a variable") {
		const char* sample =
			"F = 0.";
		auto src = tau::get(sample).value_or(nullptr);
		CHECK( src == nullptr );
	}

}

TEST_SUITE("regression/oversized numeric literals") {

	// TT1-1: the `digits` terminal was converted with a bare
	// `std::stoul(ptr.get_terminals())`. Nothing on the parse path caught
	// the `std::out_of_range` it throws for a literal above 2^64-1, so
	// such an input terminated the process.
	//
	// This case is a regression guard, not a reproduction: the throw was
	// never observed through this carrier. It pins the contract the fix
	// establishes -- an out-of-range literal is a parse failure and never
	// an exception escaping tree<node>::get().
	TEST_CASE("a literal above 2^64-1 fails the parse instead of throwing") {
		const char* sample =
			"g[99999999999999999999999999](Y) := T."
			"T.";
		CHECK( tau::get(sample).value_or(nullptr) == nullptr );
	}

	// TT1-1: node::data is a 54-bit bitfield, so a literal in
	// [2^54, 2^64) was accepted by stoul and then silently truncated by
	// the node constructor. 2^54 truncates to 0, which is why this used to
	// parse successfully -- as the *wrong* definition `g[0](Y) := T.`
	TEST_CASE("a literal that does not fit node::data fails the parse") {
		const char* sample =
			"g[18014398509481984](Y) := T." // 2^54
			"T.";
		CHECK( tau::get(sample).value_or(nullptr) == nullptr );
	}

	// Node data is read back as size_t. On wasm32 that has 32 bits, and
	// 2^32 read into it wrapped to 0, so the spec parsed as `g[0](Y) := T.`
	// On a 64-bit target 2^32 fits and the case has nothing to check.
	TEST_CASE("a literal that does not fit size_t fails the parse"
		* doctest::skip(sizeof(size_t) >= 8))
	{
		const char* sample =
			"g[4294967296](Y) := T." // 2^32
			"T.";
		CHECK( tau::get(sample).value_or(nullptr) == nullptr );
	}

	// ...while an ordinary literal must keep parsing.
	//
	// The exact boundary (2^54-1, the largest value node::data holds) is
	// deliberately not asserted here: an offset that large is already
	// rejected further down the spec machinery, independently of this
	// range check, so it cannot distinguish the two behaviours.
	TEST_CASE("an ordinary literal still parses") {
		const char* sample =
			"g[3](Y) := T."
			"T.";
		CHECK( tau::get(sample).value_or(nullptr) != nullptr );
	}
}

TEST_SUITE("regression/get_options reused across calls") {

	// tree<node>::get(const std::string&, get_options&).value_or(nullptr) pointed
	// options.parse.dynamic_ctx at a function-local fallback container
	// without resetting it before returning. A caller reusing one
	// get_options lvalue for a second call then read a dangling pointer
	// and segfaulted instead of taking the null-dynamic_ctx fallback path
	// again.
	TEST_CASE("one shared get_options lvalue survives two calls") {
		tau::get_options opts = {
			.parse = { .start = tau::wff },
			.infer_ba_types = false, .reget_with_hooks = false
		};
		tref a = tau::get("T", opts).value_or(nullptr);
		tref b = tau::get("F", opts).value_or(nullptr);
		CHECK( a != nullptr );
		CHECK( b != nullptr );
		CHECK( opts.parse.dynamic_ctx == nullptr );
	}
}

TEST_SUITE("tree::get from a stream, a file and a parse result") {

	static bool has_main(tref n) {
		return (tt(n) | tau::spec | tau::main).has_value();
	}

	TEST_CASE("a spec read from a stream") {
		std::istringstream is("x = 0.");
		auto r = tau::get(is, tau::get_options{});
		REQUIRE( r.has_value() );
		CHECK( has_main(r.value()) );
	}

	TEST_CASE("a spec read from a file") {
		auto file = tau_test_tmp("from_parser") / "spec.tau";
		{
			std::ofstream os(file);
			os << "x = 0.";
		}
		auto r = tau::get_from_file(file.string(), tau::get_options{});
		REQUIRE( r.has_value() );
		CHECK( has_main(r.value()) );
	}

	TEST_CASE("a parse result and its shaped tree") {
		const std::string src = "x = 0.";
		auto presult = tau_parser::instance().parse(src.c_str(), src.size());
		REQUIRE( presult.found );
		auto r = tau::get(presult, tau::get_options{});
		REQUIRE( r.has_value() );
		CHECK( has_main(r.value()) );
		const auto& pt = tau_parser::tree::get(presult.get_shaped_tree2());
		auto r2 = tau::get(pt, tau::get_options{});
		REQUIRE( r2.has_value() );
		CHECK( has_main(r2.value()) );
	}
}

// A term reads as the precedence of its operators groups it (README,
// "Precedence of term operations"), whatever operators stand beside them.
TEST_SUITE("parsing chains of term operators") {

	// The levels from the loosest to the tightest. Up to !& an operator
	// groups to the left, from | on to the right. A space is a conjunction.
	static const std::vector<std::vector<std::string>> levels{
		{ ">>", "<<" }, { "+", "-" }, { "%", "*", "/" }, { "!|" },
		{ "!^" }, { "!&" }, { "|" }, { "^" }, { "&", " " } };
	static constexpr size_t left_levels = 6;

	static size_t level_of(const std::string& op) {
		size_t l = 0;
		while (std::ranges::find(levels[l], op) == levels[l].end()) ++l;
		return l;
	}

	static std::string operand(size_t i) {
		return std::string(1, static_cast<char>('a' + i));
	}

	static std::string chain(const std::vector<std::string>& ops) {
		std::string s = operand(0);
		for (size_t i = 0; i < ops.size(); ++i)
			s += (ops[i] == " " ? " " : " " + ops[i] + " ") + operand(i + 1);
		return s;
	}

	// The operands from @p b to @p e, each operator in its parentheses.
	static std::string grouped(const std::vector<std::string>& ops,
		size_t b, size_t e)
	{
		if (b == e) return operand(b);
		size_t at = b;
		for (size_t i = b + 1; i < e; ++i) {
			const size_t l = level_of(ops[i]), m = level_of(ops[at]);
			if (l < m || (l == m && l < left_levels)) at = i;
		}
		return "(" + grouped(ops, b, at) + (ops[at] == " " ? " "
			: " " + ops[at] + " ") + grouped(ops, at + 1, e) + ")";
	}

	static tref read(const std::string& src, size_t start) {
		return tau::get(src, tau::get_options{
			.parse = { .start = start },
			.infer_ba_types = false,
			.reget_with_hooks = false }).value_or(nullptr);
	}

	static bool same(const std::string& a, const std::string& b,
		size_t start = tau::bf)
	{
		tref l = read(a, start), r = read(b, start);
		INFO(a << "  as  " << b);
		REQUIRE( l != nullptr );
		REQUIRE( r != nullptr );
		return tau::get(l) == tau::get(r);
	}

	static void check_chain(const std::vector<std::string>& ops) {
		const std::string written = chain(ops),
			as = grouped(ops, 0, ops.size());
		INFO(written);
		CHECK( same(written, as) );
		CHECK( same(written + " = 0.", as + " = 0.", tau::spec) );
	}

	TEST_CASE("three operators of any levels") {
		const std::vector<std::string> ops{ ">>", "+", "*", "!|", "!^",
			"!&", "|", "^", "&", " " };
		for (const auto& a : ops) for (const auto& b : ops)
			for (const auto& c : ops) check_chain({ a, b, c });
	}

	// a + b + c * d * e is (a + b) + ((c * d) * e): a chain of one level goes
	// on after two operators of a looser one.
	TEST_CASE("two operators of a level before two of a tighter one") {
		for (size_t l = 0; l < left_levels; ++l)
			for (size_t m = l + 1; m < levels.size(); ++m)
				for (const auto& a : levels[l])
					for (const auto& b : levels[l])
						for (const auto& c : levels[m])
							for (const auto& d : levels[m])
								check_chain({ a, b, c, d });
	}

	TEST_CASE("two operators of a level before two of any tighter ones") {
		for (size_t l = 0; l < left_levels; ++l)
			for (size_t m = l + 1; m < levels.size(); ++m)
				for (size_t n = l + 1; n < levels.size(); ++n)
					check_chain({ levels[l].front(), levels[l].back(),
						levels[m].back(), levels[n].front() });
	}

	// the body of a quantified term goes on as far as it can, but not past
	// an operator of the level it is an operand of
	TEST_CASE("a quantified term in a chain") {
		CHECK( same("a | fex x b | c", "a | (fex x (b | c))") );
		CHECK( same("a + fex x b | c", "a + (fex x (b | c))") );
		CHECK( same("a + fex x b + c", "(a + (fex x b)) + c") );
		CHECK( same("a & fex x b | c", "(a & (fex x b)) | c") );
		CHECK( same("fex x a + b | c", "fex x (a + (b | c))") );
		CHECK( same("a + fex x b + c & d & e",
			"(a + (fex x b)) + (c & (d & e))") );
		CHECK( same("a - fall x b - c ^ d & e",
			"(a - (fall x b)) - (c ^ (d & e))") );
	}

	// a quantified term, a call with a fallback and a cast of one take all
	// that follows, up to the next operator of their level, and so does what
	// ends with one
	TEST_CASE("an open term before two tighter operators") {
		const auto with = [](std::string s, const std::string& b) {
			return s.replace(s.find('b'), 1, b);
		};
		for (const std::string open : { "fex x b", "f(x) fallback b",
			"(tau) fex x b", "c'f(x) fallback b", "d | fex x b" })
		for (size_t l = 0; l < left_levels; ++l)
			for (size_t m = l + 1; m < levels.size(); ++m)
				for (size_t n = l + 1; n < levels.size(); ++n)
		{
			const std::vector<std::string> ops{ levels[l].front(),
				levels[l].back(), levels[m].back(), levels[n].front() };
			const std::string written = with(chain(ops), open);
			INFO(written);
			CHECK( same(written, with(grouped(ops, 0, ops.size()),
				"(" + open + ")")) );
		}
	}

	TEST_CASE("an open term ends at an operator of a looser level too") {
		CHECK( same("a * fex x b - c", "(a * (fex x b)) - c") );
		CHECK( same("a - b * f(x) fallback c - d",
			"(a - (b * (f(x) fallback c))) - d") );
		CHECK( same("a - b | fex x c - d e | f",
			"(a - (b | (fex x c))) - ((d e) | f)") );
	}

	// "end of file" instead would make the REPL wait for the rest of a line
	// that nothing can complete
	TEST_CASE("a syntax error after an operator is reported in its place") {
		auto r = tau::get("a - (tau) xy:tau", tau::get_options{
			.parse = { .start = tau::bf } });
		REQUIRE( !r.has_value() );
		std::ostringstream message;
		r.print(message);
		INFO(message.str());
		CHECK( message.str().find("Unexpected ':' at 1:13")
			!= std::string::npos );
	}

	TEST_CASE("what a juxtaposition, a complement and a cast bind") {
		CHECK( same("a b' | c d", "(a (b')) | (c d)") );
		CHECK( same("ab | c", "(a b) | c") );
		CHECK( same("f(a) b + c", "((f(a)) b) + c") );
		CHECK( same("a + b + (tau) c d e", "(a + b) + (((tau) c) (d e))") );
		CHECK( same("a + min(b, c | d) * e", "a + ((min(b, (c | d))) * e)") );
	}
}
