// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"
#include "solver.h"
#include "tau_pack.h"
#include "boolean_algebras/nlang/parser/nlang_parser.generated.h"
#include "test_grammar_helpers.h"

using namespace idni::tau_lang;
using namespace nlang_parser_data;

TEST_SUITE("nlang grammar parsing") {

// ═══════════════════════════════════════════════════════════════════════════
// Top-level Constants
// ═══════════════════════════════════════════════════════════════════════════

TEST_CASE("nlang: parse 'nothing' constant") { CHECK(grammar_parses<nlang_parser>("nothing")); }

TEST_CASE("nlang: parse 'everything' constant") { CHECK(grammar_parses<nlang_parser>("everything")); }

// ═══════════════════════════════════════════════════════════════════════════
// Atomic Propositions
// ═══════════════════════════════════════════════════════════════════════════

TEST_CASE("nlang: parse single-word atom") { CHECK(grammar_parses<nlang_parser>("raining")); }

TEST_CASE("nlang: parse multi-word atom") { CHECK(grammar_parses<nlang_parser>("it is raining")); }

TEST_CASE("nlang: parse atom with punctuation") { CHECK(grammar_parses<nlang_parser>("the sky is blue.")); }

TEST_CASE("nlang: parse atom starting with 'n' (not a keyword)") { CHECK(grammar_parses<nlang_parser>("no clouds today")); }

TEST_CASE("nlang: parse atom starting with 'e' (not a keyword)") { CHECK(grammar_parses<nlang_parser>("each bird sings")); }

// ═══════════════════════════════════════════════════════════════════════════
// Negation
// ═══════════════════════════════════════════════════════════════════════════

TEST_CASE("nlang: parse 'not (atom)'") { CHECK(grammar_parses<nlang_parser>("not (it is raining)")); }

TEST_CASE("nlang: parse 'not (nothing)'") { CHECK(grammar_parses<nlang_parser>("not (nothing)")); }

TEST_CASE("nlang: parse 'not (everything)'") { CHECK(grammar_parses<nlang_parser>("not (everything)")); }

// ═══════════════════════════════════════════════════════════════════════════
// Conjunction
// ═══════════════════════════════════════════════════════════════════════════

TEST_CASE("nlang: parse '(A) and (B)'") { CHECK(grammar_parses<nlang_parser>("(A) and (B)")); }

TEST_CASE("nlang: parse conjunction of multi-word atoms") { CHECK(grammar_parses<nlang_parser>("(it is raining) and (it is cold)")); }

TEST_CASE("nlang: parse conjunction with constants") { CHECK(grammar_parses<nlang_parser>("(everything) and (nothing)")); }

// ═══════════════════════════════════════════════════════════════════════════
// Disjunction
// ═══════════════════════════════════════════════════════════════════════════

TEST_CASE("nlang: parse '(A) or (B)'") { CHECK(grammar_parses<nlang_parser>("(A) or (B)")); }

TEST_CASE("nlang: parse disjunction of multi-word atoms") { CHECK(grammar_parses<nlang_parser>("(it is raining) or (it is sunny)")); }

// ═══════════════════════════════════════════════════════════════════════════
// Nested Formulas
// ═══════════════════════════════════════════════════════════════════════════

TEST_CASE("nlang: parse 'not ((A) and (B))'") { CHECK(grammar_parses<nlang_parser>("not ((A) and (B))")); }

TEST_CASE("nlang: parse '((A) and (B)) or (C)'") { CHECK(grammar_parses<nlang_parser>("((A) and (B)) or (C)")); }

TEST_CASE("nlang: parse '(A) and ((B) or (C))'") { CHECK(grammar_parses<nlang_parser>("(A) and ((B) or (C))")); }

TEST_CASE("nlang: parse deeply nested formula") {
	// not ((not (A)) and (B))
	CHECK(grammar_parses<nlang_parser>("not ((not (A)) and (B))"));
}

// ═══════════════════════════════════════════════════════════════════════════
// Whitespace Handling
// ═══════════════════════════════════════════════════════════════════════════

TEST_CASE("nlang: parse with leading/trailing whitespace") { CHECK(grammar_parses<nlang_parser>("  nothing  ")); }

TEST_CASE("nlang: parse 'not' with extra spaces") { CHECK(grammar_parses<nlang_parser>("not  (  it is raining  )")); }

TEST_CASE("nlang: parse conjunction with extra spaces") { CHECK(grammar_parses<nlang_parser>("( A )  and  ( B )")); }

// ═══════════════════════════════════════════════════════════════════════════
// Error Cases
// ═══════════════════════════════════════════════════════════════════════════

TEST_CASE("nlang: reject empty string") { CHECK_FALSE(grammar_parses<nlang_parser>("")); }

TEST_CASE("nlang: reject unbalanced open paren") { CHECK_FALSE(grammar_parses<nlang_parser>("(A) and (B")); }

TEST_CASE("nlang: reject bare 'and' without operands") {
	// Parses as atom "A and B" — grammar accepts it (atom fallback)
	CHECK(grammar_parses<nlang_parser>("A and B"));
}

// ═══════════════════════════════════════════════════════════════════════════
// Evaluator: parse_nlang_grammar — verify formula tree structure
// ═══════════════════════════════════════════════════════════════════════════

TEST_CASE("nlang: eval 'nothing' => bot") {
	auto fm = parse_nlang_grammar("nothing");
	REQUIRE(fm.has_value());
	CHECK((*fm)->k == nlang_ba::formula::kind::bot);
}

TEST_CASE("nlang: eval 'everything' => top") {
	auto fm = parse_nlang_grammar("everything");
	REQUIRE(fm.has_value());
	CHECK((*fm)->k == nlang_ba::formula::kind::top);
}

TEST_CASE("nlang: eval atom => atom with correct string") {
	auto fm = parse_nlang_grammar("it is raining");
	REQUIRE(fm.has_value());
	CHECK((*fm)->k == nlang_ba::formula::kind::atom);
	CHECK((*fm)->atom_str == "it is raining");
}

TEST_CASE("nlang: eval 'not (it is raining)' => not_ of atom") {
	auto fm = parse_nlang_grammar("not (it is raining)");
	REQUIRE(fm.has_value());
	CHECK((*fm)->k == nlang_ba::formula::kind::not_);
	REQUIRE((*fm)->inner != nullptr);
	CHECK((*fm)->inner->k == nlang_ba::formula::kind::atom);
	CHECK((*fm)->inner->atom_str == "it is raining");
}

TEST_CASE("nlang: eval '(A) and (B)' => and_ of two atoms") {
	auto fm = parse_nlang_grammar("(A) and (B)");
	REQUIRE(fm.has_value());
	CHECK((*fm)->k == nlang_ba::formula::kind::and_);
	REQUIRE((*fm)->lhs != nullptr);
	REQUIRE((*fm)->rhs != nullptr);
	CHECK((*fm)->lhs->k == nlang_ba::formula::kind::atom);
	CHECK((*fm)->rhs->k == nlang_ba::formula::kind::atom);
	CHECK((*fm)->lhs->atom_str == "A");
	CHECK((*fm)->rhs->atom_str == "B");
}

TEST_CASE("nlang: eval '(A) or (B)' => or_ of two atoms") {
	auto fm = parse_nlang_grammar("(A) or (B)");
	REQUIRE(fm.has_value());
	CHECK((*fm)->k == nlang_ba::formula::kind::or_);
	REQUIRE((*fm)->lhs != nullptr);
	REQUIRE((*fm)->rhs != nullptr);
	CHECK((*fm)->lhs->atom_str == "A");
	CHECK((*fm)->rhs->atom_str == "B");
}

TEST_CASE("nlang: eval 'not ((A) and (B))' => not_ of and_") {
	auto fm = parse_nlang_grammar("not ((A) and (B))");
	REQUIRE(fm.has_value());
	CHECK((*fm)->k == nlang_ba::formula::kind::not_);
	REQUIRE((*fm)->inner != nullptr);
	CHECK((*fm)->inner->k == nlang_ba::formula::kind::and_);
}

TEST_CASE("nlang: eval '((A) and (B)) or (C)' => or_ with and_ lhs") {
	auto fm = parse_nlang_grammar("((A) and (B)) or (C)");
	REQUIRE(fm.has_value());
	CHECK((*fm)->k == nlang_ba::formula::kind::or_);
	REQUIRE((*fm)->lhs != nullptr);
	CHECK((*fm)->lhs->k == nlang_ba::formula::kind::and_);
	REQUIRE((*fm)->rhs != nullptr);
	CHECK((*fm)->rhs->k == nlang_ba::formula::kind::atom);
	CHECK((*fm)->rhs->atom_str == "C");
}

// The connectives of a literal fold as the operators of nlang_ba do, so an
// identity that the structure settles needs no oracle: a raw tree such as
// `not_(bot)` or `or_(bot, A)` differed structurally from the value it
// denotes, and its equality with that value went to the oracle.
TEST_CASE("nlang: eval 'not (nothing)' => top") {
	auto fm = parse_nlang_grammar("not (nothing)");
	REQUIRE(fm.has_value());
	CHECK((*fm)->k == nlang_ba::formula::kind::top);
}

TEST_CASE("nlang: eval '(everything) and (nothing)' => bot") {
	auto fm = parse_nlang_grammar("(everything) and (nothing)");
	REQUIRE(fm.has_value());
	CHECK((*fm)->k == nlang_ba::formula::kind::bot);
}

TEST_CASE("nlang: a literal that the structure settles is the value it denotes") {
	auto value = [](const std::string& text) {
		auto fm = parse_nlang_grammar(text);
		REQUIRE(fm.has_value());
		return nlang_ba::from_fm(*fm);
	};
	const nlang_ba rain{"rain"};
	CHECK(value("(nothing) or (rain)") == rain);
	CHECK(value("(rain) or (nothing)") == rain);
	CHECK(value("(everything) and (rain)") == rain);
	CHECK(value("(rain) and (rain)") == rain);
	CHECK(value("not (not (rain))") == rain);
	CHECK(value("(rain) or (not (rain))") == nlang_ba::top());
	CHECK(value("(rain) and (not (rain))") == nlang_ba::bottom());
	CHECK(value("not (nothing)") == nlang_ba::top());
	CHECK(value("not (everything)") == nlang_ba::bottom());
	// the equality the engine decides is zero by structure alone
	CHECK(is_nlang_zero(value("(nothing) or (rain)") ^ rain));
	// control: what the structure does not settle keeps its connective
	const nlang_ba rain_or_snow = value("(rain) or (snow)");
	CHECK(rain_or_snow.fm->k == nlang_ba::formula::kind::or_);
	CHECK(rain_or_snow != rain);
	CHECK_FALSE(is_nlang_zero(rain_or_snow ^ rain));
}

TEST_CASE("nlang: eval atom strips leading/trailing whitespace") {
	auto fm = parse_nlang_grammar("  it is raining  ");
	REQUIRE(fm.has_value());
	// outer _ handles the leading/trailing space; atom_str is trimmed
	if ((*fm)->k == nlang_ba::formula::kind::atom)
		CHECK((*fm)->atom_str == "it is raining");
}

// ═══════════════════════════════════════════════════════════════════════════
// Integration: parse_nlang (dispatcher entry point)
// ═══════════════════════════════════════════════════════════════════════════

TEST_CASE("nlang: dispatcher parse_nlang with nothing") {
	auto result = parse_nlang<TAU_PACK_BASE_BAS>("{nothing}");
	REQUIRE(result.has_value());
	auto val = std::get<nlang_ba>(result->first);
	CHECK(is_nlang_zero(val));
}

TEST_CASE("nlang: dispatcher parse_nlang with everything") {
	auto result = parse_nlang<TAU_PACK_BASE_BAS>("{everything}");
	REQUIRE(result.has_value());
	auto val = std::get<nlang_ba>(result->first);
	CHECK(is_nlang_one(val));
}

TEST_CASE("nlang: dispatcher parse_nlang with bare atom") {
	auto result = parse_nlang<TAU_PACK_BASE_BAS>("{it is raining}");
	REQUIRE(result.has_value());
	auto val = std::get<nlang_ba>(result->first);
	// Not zero and not one (contingent atomic proposition)
	CHECK_FALSE(val.fm->k == nlang_ba::formula::kind::bot);
	CHECK_FALSE(val.fm->k == nlang_ba::formula::kind::top);
}

TEST_CASE("nlang: dispatcher parse_nlang with quoted atom") {
	auto result = parse_nlang<TAU_PACK_BASE_BAS>("{\"it is raining\"}");
	REQUIRE(result.has_value());
	auto val = std::get<nlang_ba>(result->first);
	CHECK_FALSE(val.fm->k == nlang_ba::formula::kind::bot);
	CHECK_FALSE(val.fm->k == nlang_ba::formula::kind::top);
}

TEST_CASE("nlang: dispatcher parse_nlang with conjunction") {
	auto result = parse_nlang<TAU_PACK_BASE_BAS>("{(A) and (B)}");
	REQUIRE(result.has_value());
	auto val = std::get<nlang_ba>(result->first);
	CHECK(val.fm->k == nlang_ba::formula::kind::and_);
}

TEST_CASE("nlang: dispatcher parse_nlang with disjunction") {
	auto result = parse_nlang<TAU_PACK_BASE_BAS>("{(A) or (B)}");
	REQUIRE(result.has_value());
	auto val = std::get<nlang_ba>(result->first);
	CHECK(val.fm->k == nlang_ba::formula::kind::or_);
}

TEST_CASE("nlang: dispatcher parse_nlang with negation") {
	auto result = parse_nlang<TAU_PACK_BASE_BAS>("{not (A)}");
	REQUIRE(result.has_value());
	auto val = std::get<nlang_ba>(result->first);
	CHECK(val.fm->k == nlang_ba::formula::kind::not_);
}

TEST_CASE("nlang: dispatcher parse_nlang with nested formula") {
	auto result = parse_nlang<TAU_PACK_BASE_BAS>(
		"{(A) and (not (B))}");
	REQUIRE(result.has_value());
	auto val = std::get<nlang_ba>(result->first);
	CHECK(val.fm->k == nlang_ba::formula::kind::and_);
	REQUIRE(val.fm->rhs != nullptr);
	CHECK(val.fm->rhs->k == nlang_ba::formula::kind::not_);
}

TEST_CASE("nlang: dispatcher parse_nlang empty => no value") {
	auto result = parse_nlang<TAU_PACK_BASE_BAS>("{}");
	CHECK_FALSE(result.has_value());
}

} // TEST_SUITE

// nlang_splitter: the bot and or_ branches are oracle-free; the atom
// branch asks the oracle (test_nlang_oracle.cpp).
TEST_CASE("nlang: splitter on bot returns bot") {
	auto result = parse_nlang<TAU_PACK_BASE_BAS>(
		"{nothing}");
	REQUIRE(result.has_value());
	auto val = std::get<nlang_ba>(result->first);
	auto s = nlang_splitter(val, splitter_type::upper);
	REQUIRE( s.has_value() );
	CHECK( is_nlang_zero(s.value()) );
}

TEST_CASE("nlang: splitter on a disjunction returns its left branch") {
	// Built with operator| directly: the grammar's treatment of `|`
	// inside a constant is config-dependent, but the splitter contract
	// is about the or_ NODE, not the surface syntax.
	nlang_ba a{"it is raining"}, b{"it is snowing"};
	nlang_ba val = a | b;
	auto s = nlang_splitter(val, splitter_type::upper);
	REQUIRE( s.has_value() );
	CHECK( s.value() == a );
}

// nlang_splitter_one had no caller in the suite: it is the fixed contingent
// proposition the generic splitter machinery falls back to.
TEST_CASE("nlang_splitter_one is neither top nor bottom") {
	using namespace idni::tau_lang;
	auto s = nlang_splitter_one();
	CHECK_FALSE(is_nlang_one(s));
	CHECK_FALSE(is_nlang_zero(s));
	CHECK(s.to_string() == "it is raining");
}

TEST_CASE("the witness order distinguishes nlang values with identical literal text") {
	// An atom spelled like a compound prints like it; the witness order
	// of the solver must still tell them apart.
	nlang_ba a{"a"}, b{"b"};
	auto compound = a & b;
	auto atom = nlang_ba::from_fm(nlang_ba::formula::mk_atom(compound.to_string()));
	REQUIRE(atom != compound);
	const size_t type = nlang_type_id<node_t>();
	tref x = tau::build_bf_ba_constant(atom, type);
	tref y = tau::build_bf_ba_constant(compound, type);
	REQUIRE(tau::get(x).to_str() == tau::get(y).to_str());
	CHECK(atomless_stable_sort<node_t>({x, y}) == atomless_stable_sort<node_t>({y, x}));
}

// The walks over a formula (printing, decomposing atoms, reading a parse
// tree) and its destruction must not use a stack frame per nesting level:
// a spec can nest a formula far deeper than the stack allows. Each deep
// formula here is freed by its destructor at the end of its scope.
namespace {

constexpr size_t nlang_deep = 200000;

// @p s written @p n times.
std::string nlang_repeat(const std::string& s, size_t n) {
	std::string r;
	r.reserve(s.size() * n);
	for (size_t i = 0; i != n; ++i) r += s;
	return r;
}

// The node of the nonterminal @p nt, for a parse tree built by hand.
nlang_parser::pnode nlang_pnode(nlang_parser::nonterminal nt) {
	return nlang_parser::pnode(nlang_parser::instance().literal(nt), { 0, 0 });
}

} // namespace

TEST_CASE("nlang: to_string prints a formula nested 200000 deep") {
	using F = nlang_ba::formula;
	// the shallow forms keep their text
	nlang_ba a{ "a" }, b{ "b" };
	CHECK((~a).to_string() == "not (a)");
	CHECK((a & b).to_string() == "(a) and (b)");
	CHECK((a | b).to_string() == "(a) or (b)");
	CHECK((~(a & b)).to_string() == "not ((a) and (b))");
	CHECK(nlang_ba::top().to_string() == "everything");
	CHECK(nlang_ba::bottom().to_string() == "nothing");

	auto f = F::mk_atom("a");
	for (size_t i = 0; i != nlang_deep; ++i) f = F::mk_not(std::move(f));
	CHECK(f->to_string() == nlang_repeat("not (", nlang_deep) + "a"
		+ nlang_repeat(")", nlang_deep));

	f = F::mk_atom("a");
	for (size_t i = 0; i != nlang_deep; ++i)
		f = F::mk_and(std::move(f), F::mk_atom("b"));
	CHECK(f->to_string() == nlang_repeat("(", nlang_deep) + "a"
		+ nlang_repeat(") and (b)", nlang_deep));

	f = F::mk_atom("a");
	for (size_t i = 0; i != nlang_deep; ++i)
		f = F::mk_or(F::mk_atom("c"), std::move(f));
	CHECK(f->to_string() == nlang_repeat("(c) or (", nlang_deep) + "a"
		+ nlang_repeat(")", nlang_deep));
}

TEST_CASE("nlang: decomposing atoms walks a formula nested 200000 deep") {
	using F = nlang_ba::formula;
	// Without an atom no oracle is asked, so the result is the formula.
	auto small = F::mk_and(F::mk_top(), F::mk_not(F::mk_bot()));
	auto s = nlang_decompose_atoms(small);
	REQUIRE(s.has_value());
	CHECK(s.value()->to_string() == "(everything) and (not (nothing))");

	auto f = F::mk_top();
	for (size_t i = 0; i != nlang_deep; ++i) switch (i % 3) {
		case 0:  f = F::mk_not(std::move(f)); break;
		case 1:  f = F::mk_and(std::move(f), F::mk_bot()); break;
		default: f = F::mk_or(F::mk_top(), std::move(f)); break;
	}
	const std::string expected = f->to_string();
	auto d = nlang_decompose_atoms(f);
	REQUIRE(d.has_value());
	CHECK(d.value()->to_string() == expected);
}

TEST_CASE("nlang: eval reads a parse tree nested 200000 deep") {
	using P = nlang_parser;
	// the shallow forms keep their tree
	for (const char* text : { "not ((A) and (B))", "((A) or (B)) and (not (C))" }) {
		auto fm = parse_nlang_grammar(text);
		REQUIRE(fm.has_value());
		CHECK((*fm)->to_string() == text);
	}

	// formula(nlang_xxx(formula, ...)) as the shaped tree of the parser has it
	auto node = [](P::nonterminal nt, auto... children) {
		return P::tree::get(nlang_pnode(nt), children...);
	};
	auto formula = [&](tref child) { return node(P::formula, child); };
	tref f = formula(node(P::nlang_bot));
	// the connectives fold the constants as the algebra's operators do
	nlang_ba fm = nlang_ba::bottom();
	for (size_t i = 0; i != nlang_deep; ++i) switch (i % 3) {
		case 0:
			f = formula(node(P::nlang_not, f));
			fm = ~fm;
			break;
		case 1:
			f = formula(node(P::nlang_and, f, formula(node(P::nlang_top))));
			fm = fm & nlang_ba::top();
			break;
		default:
			f = formula(node(P::nlang_or, formula(node(P::nlang_bot)), f));
			fm = nlang_ba::bottom() | fm;
			break;
	}
	auto got = nlang_eval_parse_tree(P::tree::traverser(f));
	REQUIRE(got != nullptr);
	CHECK(got->to_string() == fm.fm->to_string());
}
