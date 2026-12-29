// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The identities rewrite_past_over_future applies (src/ltl_aba.h), each
// checked against the testers. With every input read as an output, `valid`
// decides a formula with past operators exactly, so `valid (a) <-> (b)` with
// the rewrite off is the oracle of `a ≡ b`: it reads the past operators of a
// through their testers and b as written. Streams o1, i1 and i2, type sbf.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "ltl_aba.h"
#include <sstream>

using namespace idni::tau_lang;

namespace {

const std::optional<bool> T = true, F = false;

struct rewrite_off {
	rewrite_off() { ltl_past_over_future_rewrite = false; }
	~rewrite_off() { ltl_past_over_future_rewrite = true; }
};

// The main formula of @p s, a formula without its closing dot.
tref fm(const std::string& s) {
	tref f = spec_main(s + ".");
	REQUIRE( f );
	return f;
}

// Whether a past operator over a future operand remains in @p f.
bool has_past_over_future(tref f) {
	return tau::get(f).find_top([](tref n) {
		const auto& t = tau::get(n);
		return (t.child_is(tau::wff_since) || t.child_is(tau::wff_trigger))
			&& past_operands_read_future<node_t>(t[0]); }) != nullptr;
}

// `valid (a) <-> (b)`, the past operators read through their testers.
std::optional<bool> equivalent(tref a, tref b) {
	rewrite_off off;
	auto r = api<node_t>::valid(tau::build_wff_equiv(a, b));
	if (!r.has_value()) {
		std::ostringstream why;
		r.report().print(idni::diagnostics::sinks{
			.error = &why, .warning = &why, .info = {} },
			term::colors(false));
		MESSAGE( why.str() );
		return std::nullopt;
	}
	return r.value();
}

// The rewrite of @p original removes every past operator over a future
// operand, keeps the language of @p original, and is @p expected.
void check_identity(const char* original, const char* expected) {
	tref o = fm(original);
	tref r = rewrite_past_over_future<node_t>(o, true);
	CHECK( r != o );
	CHECK( !has_past_over_future(r) );
	CHECK( equivalent(o, r) == T );
	CHECK( equivalent(r, fm(expected)) == T );
}

// No identity covers @p original: the rewrite keeps a past operator over a
// future operand, for the testers.
void check_kept(const char* original) {
	tref o = fm(original);
	tref r = rewrite_past_over_future<node_t>(o, true);
	CHECK( has_past_over_future(r) );
}

// past_apart_from_future leaves no past operator over a future operand in
// @p original and keeps its value at every step.
void check_apart(const char* original) {
	tref o = fm(original);
	tref r = past_apart_from_future<node_t>(o);
	CAPTURE( original );
	CHECK( has_past_over_future(o) );
	CHECK( !has_past_over_future(r) );
	CHECK( equivalent(tau::build_wff_always(tau::build_wff_equiv(o, r)),
		tau::_T()) == T );
}

// The formula @p s as the parser gives it, its implications kept: the
// preparation of a specification rewrites `->` and `<-` into disjunctions.
tref raw_fm(const std::string& s) {
	tref f = tau::get(s, tau::get_options{
		.parse = { .start = tau::wff } }).value_or(nullptr);
	REQUIRE( f );
	return f;
}

// The operand of `O ψ`, which the parser gives as `T S ψ`, at the root of @p f.
tref once_operand(tref f) { return tau::get(f)[0].second(); }

// The operand of `H ψ`, which the parser gives as `!(T S !ψ)`, at the root
// of @p f.
tref historically_operand(tref f) {
	tref since = tau::get(f)[0].first();
	return tau::get(tau::get(since)[0].second())[0].first();
}

// @p f without the double negations at its root.
tref without_double_negation(tref f) {
	while (tau::get(f).child_is(tau::wff_neg)) {
		tref inner = tau::get(f)[0].first();
		if (!tau::get(inner).child_is(tau::wff_neg)) break;
		f = tau::get(inner)[0].first();
	}
	return f;
}

} // namespace

#define POF_CASE(name) TEST_CASE(name * doctest::skip(!ltlsynt_available()))

TEST_SUITE("past over future: the oracle") {

	POF_CASE("the oracle tells formulas apart") {
		CHECK( equivalent(fm("O (G (i1[t]:sbf = 1))"),
			fm("F (i1[t]:sbf = 1)")) == F );
		CHECK( equivalent(fm("G ((o1[t]:sbf = 1) -> O (F (i1[t]:sbf = 1)))"),
			fm("G ((o1[t]:sbf = 1) -> F (i1[t]:sbf = 1))")) == F );
	}
}

// φ S ψ ≡ ψ for persistent ψ, φ T ψ ≡ ψ for antipersistent ψ, at every step
TEST_SUITE("past over future: persistent and antipersistent operands") {

	POF_CASE("O (G χ) is G χ") {
		check_identity("O (G (i1[t]:sbf = 1))", "G (i1[t]:sbf = 1)");
	}
	POF_CASE("H (F χ) is F χ") {
		check_identity("H (F (i1[t]:sbf = 1))", "F (i1[t]:sbf = 1)");
	}
	POF_CASE("φ S (G χ) is G χ for any φ") {
		check_identity("(o1[t]:sbf = 1) S (G (i1[t]:sbf = 1))",
			"G (i1[t]:sbf = 1)");
		check_identity("(i2[t]:sbf = 1) S (G (i1[t]:sbf = o1[t]:sbf))",
			"G (i1[t]:sbf = o1[t]:sbf)");
	}
	POF_CASE("φ T (F χ) is F χ for any φ") {
		check_identity("(o1[t]:sbf = 1) T (F (i1[t]:sbf = 1))",
			"F (i1[t]:sbf = 1)");
	}
	POF_CASE("F of a persistent operand is persistent") {
		check_identity("O (F (G (i1[t]:sbf = 1)))", "F (G (i1[t]:sbf = 1))");
	}
	POF_CASE("G of an antipersistent operand is antipersistent") {
		check_identity("H (G (F (i1[t]:sbf = 1)))", "G (F (i1[t]:sbf = 1))");
	}
	POF_CASE("a Boolean combination of persistent operands is persistent") {
		check_identity("O ((G (i1[t]:sbf = 1)) || (G (o1[t]:sbf = 0)))",
			"(G (i1[t]:sbf = 1)) || (G (o1[t]:sbf = 0))");
		check_identity("O ((G (i1[t]:sbf = 1)) && (F (G (i2[t]:sbf = 0))))",
			"(G (i1[t]:sbf = 1)) && (F (G (i2[t]:sbf = 0)))");
	}
	POF_CASE("the identity holds under a future operator") {
		check_identity("G ((o1[t]:sbf = 1) -> O (G (i1[t]:sbf = i2[t]:sbf)))",
			"G ((o1[t]:sbf = 1) -> G (i1[t]:sbf = i2[t]:sbf))");
		check_identity("F (O (G (i1[t]:sbf = 1)))", "F (G (i1[t]:sbf = 1))");
		check_identity("(i2[t]:sbf = 1) W (O (G (i1[t]:sbf = 1)))",
			"(i2[t]:sbf = 1) W (G (i1[t]:sbf = 1))");
		check_identity("G ((i2[t]:sbf = 1) -> H (F (o1[t]:sbf = i1[t]:sbf)))",
			"G ((i2[t]:sbf = 1) -> F (o1[t]:sbf = i1[t]:sbf))");
	}
	POF_CASE("nested past operators are removed inside out") {
		check_identity("O (O (G (i1[t]:sbf = 1)))", "G (i1[t]:sbf = 1)");
		check_identity("H ((o1[t]:sbf = 1) T (F (i1[t]:sbf = 1)))",
			"F (i1[t]:sbf = 1)");
	}
}

// at step 0 a past operator is its operand: there is no step before it
TEST_SUITE("past over future: the root is step 0") {

	POF_CASE("O (F χ) at the root is F χ") {
		check_identity("O (F (i1[t]:sbf = 1))", "F (i1[t]:sbf = 1)");
	}
	POF_CASE("H (G χ) at the root is G χ") {
		check_identity("H (G (i1[t]:sbf = 1))", "G (i1[t]:sbf = 1)");
	}
	POF_CASE("φ S ψ and φ T ψ at the root are ψ") {
		check_identity("(o1[t]:sbf = 1) S (F (i1[t]:sbf = 1))",
			"F (i1[t]:sbf = 1)");
		check_identity("(o1[t]:sbf = 1) T (G (i1[t]:sbf = 1))",
			"G (i1[t]:sbf = 1)");
	}
	POF_CASE("under the root-level connectives") {
		check_identity("(G (o1[t]:sbf = 1)) || (O (F (i1[t]:sbf = 1)))",
			"(G (o1[t]:sbf = 1)) || (F (i1[t]:sbf = 1))");
		check_identity("!(O (F (i1[t]:sbf = 1)))", "!(F (i1[t]:sbf = 1))");
		check_identity("(F (o1[t]:sbf = 1)) && (H (G (i1[t]:sbf = 1)))",
			"(F (o1[t]:sbf = 1)) && (G (i1[t]:sbf = 1))");
	}
}

// G(β || O ψ) ≡ β W ψ and G(β || !O ψ) ≡ G(ψ -> G β), from step 0
TEST_SUITE("past over future: separation under a root-level always") {

	POF_CASE("G(α -> O ψ) is (!α) W ψ") {
		check_identity("G ((o1[t]:sbf = 1) -> O (F (i1[t]:sbf = 1)))",
			"(!(o1[t]:sbf = 1)) W (F (i1[t]:sbf = 1))");
		check_identity("G ((o1[t]:sbf = 1) -> O (F (i1[t]:sbf = 1)))",
			"(F (o1[t]:sbf = 1)) -> (F (i1[t]:sbf = 1))");
	}
	POF_CASE("G(α -> H ψ) is G((F α) -> ψ)") {
		check_identity("G ((i2[t]:sbf = 1) -> H (G (i1[t]:sbf = 1)))",
			"G ((F (i2[t]:sbf = 1)) -> G (i1[t]:sbf = 1))");
	}
	POF_CASE("G(O ψ -> β) is G(ψ -> G β)") {
		check_identity("G ((O (F (i1[t]:sbf = 1))) -> (o1[t]:sbf = 1))",
			"G ((F (i1[t]:sbf = 1)) -> G (o1[t]:sbf = 1))");
	}
	POF_CASE("G(H ψ -> β) is β W !ψ") {
		check_identity("G ((H (G (i1[t]:sbf = 1))) -> (o1[t]:sbf = 1))",
			"(o1[t]:sbf = 1) W (!(G (i1[t]:sbf = 1)))");
	}
	POF_CASE("β is the disjunction of the other disjuncts") {
		check_identity(
			"G ((o1[t]:sbf = 1) -> ((i2[t]:sbf = 1) || O (F (i1[t]:sbf = 1))))",
			"((!(o1[t]:sbf = 1)) || (i2[t]:sbf = 1)) W (F (i1[t]:sbf = 1))");
		check_identity(
			"G (((o1[t]:sbf = 1) || (i2[t]:sbf = 1)) -> O (F (i1[t]:sbf = 1)))",
			"(!((o1[t]:sbf = 1) || (i2[t]:sbf = 1))) W (F (i1[t]:sbf = 1))");
	}
	POF_CASE("with no other disjunct") {
		check_identity("G (O (F (i1[t]:sbf = 1)))", "F (i1[t]:sbf = 1)");
		check_identity("G (!(O (F (i1[t]:sbf = 1))))", "G (!(F (i1[t]:sbf = 1)))");
	}
	POF_CASE("a conjunction under the always is split") {
		check_identity(
			"G (((o1[t]:sbf = 1) -> O (F (i1[t]:sbf = 1))) && (o1[t]:sbf = i2[t]:sbf))",
			"((!(o1[t]:sbf = 1)) W (F (i1[t]:sbf = 1))) && (G (o1[t]:sbf = i2[t]:sbf))");
	}
}

// the implications as the parser gives them, before the preparation of a
// specification turns them into disjunctions
TEST_SUITE("past over future: implications") {

	POF_CASE("an implication of an antipersistent and a persistent operand is persistent") {
		tref o = raw_fm("O ((F (i1[t]:sbf = 1)) -> (G (o1[t]:sbf = 1)))");
		CHECK( rewrite_past_over_future<node_t>(o, false) == once_operand(o) );
		o = raw_fm("O ((G (o1[t]:sbf = 1)) <- (F (i1[t]:sbf = 1)))");
		CHECK( rewrite_past_over_future<node_t>(o, false) == once_operand(o) );
	}
	POF_CASE("an implication of a persistent and an antipersistent operand is antipersistent") {
		tref o = raw_fm("H ((G (o1[t]:sbf = 1)) -> (F (i1[t]:sbf = 1)))");
		CHECK( without_double_negation(rewrite_past_over_future<node_t>(o, false))
			== historically_operand(o) );
		o = raw_fm("H ((F (i1[t]:sbf = 1)) <- (G (o1[t]:sbf = 1)))");
		CHECK( without_double_negation(rewrite_past_over_future<node_t>(o, false))
			== historically_operand(o) );
	}
	POF_CASE("an implication under a root-level always is read as its disjunction") {
		for (const char* s : {
			"G ((o1[t]:sbf = 1) -> O (F (i1[t]:sbf = 1)))",
			"G ((O (F (i1[t]:sbf = 1))) <- (o1[t]:sbf = 1))" })
		{
			tref r = rewrite_past_over_future<node_t>(raw_fm(s), true);
			CHECK( !has_past_over_future(r) );
			CHECK( tau::get(r).child_is(tau::wff_weak_until) );
		}
	}
}

TEST_SUITE("past over future: shapes no identity covers") {

	POF_CASE("O (F χ) under a weak until is kept") {
		check_kept("(o1[t]:sbf = 1) W (O (F (i1[t]:sbf = 1)))");
	}
	POF_CASE("a since whose right side is a once is that once") {
		tref o = fm("G ((o1[t]:sbf = 1) W ((i2[t]:sbf = 1) S (O (F (i1[t]:sbf = 1)))))");
		CHECK( rewrite_past_over_future<node_t>(o, true)
			== fm("G ((o1[t]:sbf = 1) W (O (F (i1[t]:sbf = 1))))") );
	}
	POF_CASE("a since with a condition under an always is kept") {
		check_kept("G ((o1[t]:sbf = 1) -> ((i2[t]:sbf = 1) S (F (i1[t]:sbf = 1))))");
	}
	POF_CASE("two past operators under one always are kept") {
		check_kept("G ((O (F (i1[t]:sbf = 1))) || (O (F (i2[t]:sbf = 1))))");
	}
	POF_CASE("a past operator over a future-free operand is not touched") {
		tref o = fm("G ((o1[t]:sbf = 1) -> O (i1[t]:sbf = 1))");
		CHECK( rewrite_past_over_future<node_t>(o, true) == o );
	}
}

TEST_SUITE("past apart from the future: the same value at every step") {

	POF_CASE("the oracle tells two formulas apart that agree at step 0") {
		CHECK( equivalent(fm("G ((O ((o1[t]:sbf = 1) && (F (i1[t]:sbf = 1))))"
			" <-> ((o1[t]:sbf = 1) && (F (i1[t]:sbf = 1))))"),
			tau::_T()) == F );
	}
	POF_CASE("goals inside once") {
		check_apart("O ((o1[t]:sbf = 1) && (F (i1[t]:sbf = 1)))");
		check_apart("O ((F (i1[t]:sbf = 1)) && (F (i2[t]:sbf = 1)))");
	}
	POF_CASE("what holds from the step on inside once") {
		check_apart("O ((o1[t]:sbf = 1) && (G (i1[t]:sbf = 1)))");
	}
	POF_CASE("a goal inside a since with a condition") {
		check_apart("(o1[t]:sbf = 1) S ((i2[t]:sbf = 1) && (F (i1[t]:sbf = 1)))");
	}
	POF_CASE("a condition over the future") {
		check_apart("(G (i1[t]:sbf = 1)) S (o1[t]:sbf = 1)");
	}
	POF_CASE("one goal on both sides of a since") {
		check_apart("(F (i1[t]:sbf = 1)) S (O ((o1[t]:sbf = 1) && (F (i1[t]:sbf = 1))))");
		check_apart("(F (i1[t]:sbf = 1)) S ((i2[t]:sbf = 1)"
			" && (O ((o1[t]:sbf = 1) && (F (i1[t]:sbf = 1)))))");
	}
	POF_CASE("what holds from the step on, on the left of a since") {
		check_apart("(G (i1[t]:sbf = 1)) S (F (o1[t]:sbf = 1))");
		check_apart("(G (i1[t]:sbf = 1)) S ((F (o1[t]:sbf = 1)) && (F (i2[t]:sbf = 1)))");
		check_apart("((o1[t]:sbf = 1) && (G (i1[t]:sbf = 1)) && (F (i2[t]:sbf = 1)))"
			" S ((i2[t]:sbf = 0) && (F (o1[t]:sbf = 0)))");
	}
	POF_CASE("goals that come again and again, on either side of a since") {
		check_apart("O ((o1[t]:sbf = 1)"
			" && (G ((F (i1[t]:sbf = 1)) && (F (i2[t]:sbf = 1)))))");
		check_apart("(G (F (i1[t]:sbf = 1))) S (o1[t]:sbf = 1)");
		check_apart("(o1[t]:sbf = 1) S ((G (F (i1[t]:sbf = 1)))"
			" && ((i2[t]:sbf = 1) || (F (i2[t]:sbf = 0))))");
	}
	POF_CASE("historically, and an equivalence") {
		check_apart("H ((o1[t]:sbf = 1) || (F (i1[t]:sbf = 1)))");
		check_apart("O ((o1[t]:sbf = 1) <-> (G (i1[t]:sbf = 1)))");
	}
	POF_CASE("one past operator inside another") {
		check_apart("O ((i2[t]:sbf = 1) && (O ((o1[t]:sbf = 1) && (F (i1[t]:sbf = 1)))))");
	}
	POF_CASE("an until, and one inside another") {
		check_apart("O ((o1[t]:sbf = 1) U (i1[t]:sbf = 1))");
		check_apart("(o1[t]:sbf = 1) S ((i2[t]:sbf = 1) W ((o1[t]:sbf = 0) U (i1[t]:sbf = 1)))");
		check_apart("(o1[t]:sbf = 1) S ((i2[t]:sbf = 1) U (G (i1[t]:sbf = 1)))");
	}
	POF_CASE("a release, and one inside another") {
		check_apart("O ((o1[t]:sbf = 1) R (i1[t]:sbf = 1))");
		check_apart("(o1[t]:sbf = 1) S ((o1[t]:sbf = 0)"
			" && ((i2[t]:sbf = 1) R ((o1[t]:sbf = 1) R (i1[t]:sbf = 1))))");
		check_apart("H ((o1[t]:sbf = 1) U ((i2[t]:sbf = 1) U (i1[t]:sbf = 1)))");
		check_apart("H ((o1[t]:sbf = 0) || ((o1[t]:sbf = 1) U (i1[t]:sbf = 1)))");
	}
	POF_CASE("what no rule reaches stays, and so does a formula without it") {
		for (const char* s : {
			"O ((i2[t]:sbf = 1) && ((o1[t]:sbf = 1) U (i1[t]:sbf = 1)))",
			"O (((o1[t]:sbf = 1) R (i1[t]:sbf = 1)) && (F (i2[t]:sbf = 1)))",
			"O (((o1[t]:sbf = 1) || (F (i1[t]:sbf = 1)))"
				" && ((i2[t]:sbf = 1) || (G (i1[t]:sbf = 0))))",
			"((o1[t]:sbf = 1) || (G (i1[t]:sbf = 1))) S (F (i2[t]:sbf = 1))",
			"G ((o1[t]:sbf = 1) -> O (i1[t]:sbf = 1))" })
		{
			tref o = fm(s);
			CHECK( past_apart_from_future<node_t>(o) == o );
		}
	}
}
