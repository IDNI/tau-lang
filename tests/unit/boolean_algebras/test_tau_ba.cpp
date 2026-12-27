// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Comprehensive tests for tau_ba — the temporal Boolean algebra wrapper.
// Covers: construction, is_zero/is_one, BA operators (~, &, |, ^/+),
// Boolean algebra laws, normalize_tau, syntactic checks, equality,
// splitter, is_tau_closed, parse_tau, operator<<, and LTL integration.

#include <sstream>
#include "test_init.h"
#include "test_tau_helpers.h"
#include "boolean_algebras/tau/tau_ba.h"

using namespace idni::tau_lang;

// inner_bas: the base BAs for tau_ba (without tau_ba itself).
// tau_ba<inner_bas> is the outermost tau_ba type in the test pack.
#include "tau_pack.h"
#define inner_bas TAU_PACK_BASE_BAS
using test_ba = tau_ba<inner_bas>;

// ── helpers ───────────────────────────────────────────────────────────────────

// A case below names its variables with more than one character; the default
// grammar reads those as a product of single-character variables.
struct multi_char_vars {
	multi_char_vars() { api<node_t>::set_charvar(false); }
	~multi_char_vars() { api<node_t>::set_charvar(true); }
};

// Wrap the canonical T tree as a tau_ba (one)
static test_ba tau_one() { return test_ba(tau::geth(tau::_T())); }
// Wrap the canonical F tree as a tau_ba (zero)
static test_ba tau_zero() { return test_ba(tau::geth(tau::_F())); }

// Parse a tau spec string and return the resulting tau_ba.
static test_ba from_spec(const char* s) {
	auto nso = get_nso_rr(s);
	assert(nso.has_value());
	return test_ba(nso.value().rec_relations, nso.value().main);
}

// ============================================================================
TEST_SUITE("tau_ba — construction") {
// ============================================================================

TEST_CASE("default constructor produces an empty nso_rr") {
	test_ba b;
	CHECK(b.nso_rr.main == nullptr);
	CHECK(b.nso_rr.rec_relations.empty());
}

TEST_CASE("the empty element is zero") {
	test_ba b;
	auto zero = b.is_zero();
	REQUIRE(zero.has_value());
	CHECK(zero.value());
	auto one = b.is_one();
	REQUIRE(one.has_value());
	CHECK_FALSE(one.value());
}

TEST_CASE("construct from htref of T") {
	auto b = test_ba(tau::geth(tau::_T()));
	CHECK(is_tau_syntactic_one(b));
}

TEST_CASE("construct from htref of F") {
	auto b = test_ba(tau::geth(tau::_F()));
	CHECK(is_tau_syntactic_zero(b));
}

TEST_CASE("construct from tref of T") {
	auto b = test_ba(tau::_T());
	CHECK(is_tau_syntactic_one(b));
}

TEST_CASE("construct from tref of F") {
	auto b = test_ba(tau::_F());
	CHECK(is_tau_syntactic_zero(b));
}

TEST_CASE("construct with empty rec_relations and htref of T") {
	rewriter::rules rrs;
	auto b = test_ba(rrs, tau::geth(tau::_T()));
	CHECK(is_tau_syntactic_one(b));
}

TEST_CASE("construct with empty rec_relations and htref of F") {
	rewriter::rules rrs;
	auto b = test_ba(rrs, tau::geth(tau::_F()));
	CHECK(is_tau_syntactic_zero(b));
}

TEST_CASE("construct with empty rec_relations and tref of T") {
	rewriter::rules rrs;
	auto b = test_ba(rrs, tau::_T());
	CHECK(is_tau_syntactic_one(b));
}

TEST_CASE("construct with empty rec_relations and tref of F") {
	rewriter::rules rrs;
	auto b = test_ba(rrs, tau::_F());
	CHECK(is_tau_syntactic_zero(b));
}

TEST_CASE("two tau_one() calls produce equal tau_ba objects") {
	CHECK(tau_one() == tau_one());
}

TEST_CASE("two tau_zero() calls produce equal tau_ba objects") {
	CHECK(tau_zero() == tau_zero());
}

TEST_CASE("tau_one and tau_zero are distinct") {
	CHECK_FALSE(tau_one() == tau_zero());
}

} // TEST_SUITE construction

// ============================================================================
TEST_SUITE("tau_ba — is_zero / is_one (semantic)") {
// ============================================================================

TEST_CASE("T is one") {
	CHECK(tau_one().is_one().value() == true);
}

TEST_CASE("T is not zero") {
	CHECK(tau_one().is_zero().value() == false);
}

TEST_CASE("F is zero") {
	CHECK(tau_zero().is_zero().value() == true);
}

TEST_CASE("F is not one") {
	CHECK(tau_zero().is_one().value() == false);
}

TEST_CASE("T equals true") {
	CHECK(tau_one() == true);
}

TEST_CASE("T does not equal false") {
	CHECK(tau_one() != false);
}

TEST_CASE("F equals false") {
	CHECK(tau_zero() == false);
}

TEST_CASE("F does not equal true") {
	CHECK(tau_zero() != true);
}

TEST_CASE("bool == tau_ba: true == T") {
	CHECK(true == tau_one());
}

TEST_CASE("bool == tau_ba: false == F") {
	CHECK(false == tau_zero());
}

TEST_CASE("bool != tau_ba: false != T") {
	CHECK(false != tau_one());
}

TEST_CASE("bool != tau_ba: true != F") {
	CHECK(true != tau_zero());
}

// A constant that carries recurrence relations is decided through
// the uncached branch of cached_tau_ba_predicate (its key would be the
// main formula alone, which does not identify the constant).
// The fixpoint search of this element needs a second step, and with a time
// budget spent it stops there, so is_zero() fails.
struct undecided_zero {
	time_budget_handled scope;
	undecided_zero() { note_time_budget_exhausted("test budget"); }
	test_ba element() const {
		return from_spec("always o1[t]:sbf = o1[t-1]:sbf'"
			" && o2[t]:sbf = o1[t-2]:sbf.");
	}
};

TEST_CASE("an undecided element equals neither truth value") {
	undecided_zero budget;
	const test_ba x = budget.element();
	REQUIRE(x.is_zero().has_error());
	CHECK_FALSE(x == false);
	CHECK_FALSE(false == x);
	CHECK(x != false);
	CHECK(false != x);
	CHECK_FALSE(x == true);
	CHECK(x != true);
}

TEST_CASE("a tree of an undecided constant reports the failed decision") {
	undecided_zero budget;
	// built raw: the constant hook is not what this case is about
	tref leaf = tau::get_ba_constant(
		typename tau::constant(budget.element()), tau_type<node_t>());
	const auto& t = tau::get(tau::get_raw(node_t(tau::bf), &leaf, 1));
	CHECK(decide_zero(t).has_error());
	CHECK_FALSE(is_zero(t));
	CHECK_FALSE(t == false);
	// the syntactic constants are decided without asking the algebra
	CHECK(decide_zero(tau::get(tau::_F())).value());
	CHECK(decide_one(tau::get(tau::_T())).value());
	CHECK_FALSE(decide_one(tau::get(tau::_F())).value());
}

TEST_CASE("a constant with recurrence relations is decided uncached") {
	auto nso_rr = get_nso_rr("f[0](x) := T. f[n](x) := f[n-1](x). f(y).");
	REQUIRE(nso_rr.has_value());
	REQUIRE(!nso_rr.value().rec_relations.empty());
	test_ba spec(nso_rr.value().rec_relations, nso_rr.value().main);
	CHECK( spec.is_one().value() );
	CHECK_FALSE( spec.is_zero().value() );
}

} // TEST_SUITE is_zero / is_one

// ============================================================================
TEST_SUITE("tau_ba — complement (NOT)") {
// ============================================================================

TEST_CASE("complement of T is zero") {
	auto c = ~tau_one();
	CHECK(c.is_zero().value() == true);
}

TEST_CASE("complement of F is one") {
	auto c = ~tau_zero();
	CHECK(c.is_one().value() == true);
}

TEST_CASE("complement of T is syntactically F") {
	auto c = ~tau_one();
	CHECK(is_tau_syntactic_zero(c));
}

TEST_CASE("complement of F is syntactically T") {
	auto c = ~tau_zero();
	CHECK(is_tau_syntactic_one(c));
}

TEST_CASE("double complement of T is T") {
	auto cc = ~~tau_one();
	CHECK(is_tau_syntactic_one(cc));
}

TEST_CASE("double complement of F is F") {
	auto cc = ~~tau_zero();
	CHECK(is_tau_syntactic_zero(cc));
}

TEST_CASE("double complement is one for T") {
	CHECK((~~tau_one()).is_one().value() == true);
}

TEST_CASE("double complement is zero for F") {
	CHECK((~~tau_zero()).is_zero().value() == true);
}

TEST_CASE("triple complement of T is syntactically F") {
	auto ccc = ~~~tau_one();
	CHECK(is_tau_syntactic_zero(ccc));
}

TEST_CASE("triple complement of F is syntactically T") {
	auto ccc = ~~~tau_zero();
	CHECK(is_tau_syntactic_one(ccc));
}

} // TEST_SUITE complement

// ============================================================================
TEST_SUITE("tau_ba — AND operator") {
// ============================================================================

TEST_CASE("T & T is one") {
	CHECK((tau_one() & tau_one()).is_one().value() == true);
}

TEST_CASE("T & F is zero") {
	CHECK((tau_one() & tau_zero()).is_zero().value() == true);
}

TEST_CASE("F & T is zero") {
	CHECK((tau_zero() & tau_one()).is_zero().value() == true);
}

TEST_CASE("F & F is zero") {
	CHECK((tau_zero() & tau_zero()).is_zero().value() == true);
}

TEST_CASE("T & T is syntactically one after normalize_tau") {
	auto r = normalize_tau(tau_one() & tau_one());
	REQUIRE(r.has_value());
	CHECK(is_tau_syntactic_one(r.value()));
}

TEST_CASE("T & F is syntactically zero after normalize_tau") {
	auto r = normalize_tau(tau_one() & tau_zero());
	REQUIRE(r.has_value());
	CHECK(is_tau_syntactic_zero(r.value()));
}

TEST_CASE("F & F is syntactically zero after normalize_tau") {
	auto r = normalize_tau(tau_zero() & tau_zero());
	REQUIRE(r.has_value());
	CHECK(is_tau_syntactic_zero(r.value()));
}

TEST_CASE("A & ~A is zero (complement law)") {
	auto a = tau_one();
	CHECK((a & ~a).is_zero().value() == true);
}

TEST_CASE("F & ~F is zero") {
	auto a = tau_zero();
	CHECK((a & ~a).is_zero().value() == true);
}

} // TEST_SUITE AND

// ============================================================================
TEST_SUITE("tau_ba — OR operator") {
// ============================================================================

TEST_CASE("T | T is one") {
	CHECK((tau_one() | tau_one()).is_one().value() == true);
}

TEST_CASE("T | F is one") {
	CHECK((tau_one() | tau_zero()).is_one().value() == true);
}

TEST_CASE("F | T is one") {
	CHECK((tau_zero() | tau_one()).is_one().value() == true);
}

TEST_CASE("F | F is zero") {
	CHECK((tau_zero() | tau_zero()).is_zero().value() == true);
}

TEST_CASE("T | T is syntactically one after normalize_tau") {
	auto r = normalize_tau(tau_one() | tau_one());
	REQUIRE(r.has_value());
	CHECK(is_tau_syntactic_one(r.value()));
}

TEST_CASE("F | F is syntactically zero after normalize_tau") {
	auto r = normalize_tau(tau_zero() | tau_zero());
	REQUIRE(r.has_value());
	CHECK(is_tau_syntactic_zero(r.value()));
}

TEST_CASE("A | ~A is one (complement law)") {
	auto a = tau_one();
	CHECK((a | ~a).is_one().value() == true);
}

TEST_CASE("F | ~F is one") {
	auto a = tau_zero();
	CHECK((a | ~a).is_one().value() == true);
}

} // TEST_SUITE OR

// ============================================================================
TEST_SUITE("tau_ba — XOR / addition operators") {
// ============================================================================

TEST_CASE("T ^ T is zero") {
	CHECK((tau_one() ^ tau_one()).is_zero().value() == true);
}

TEST_CASE("T ^ F is one") {
	CHECK((tau_one() ^ tau_zero()).is_one().value() == true);
}

TEST_CASE("F ^ T is one") {
	CHECK((tau_zero() ^ tau_one()).is_one().value() == true);
}

TEST_CASE("F ^ F is zero") {
	CHECK((tau_zero() ^ tau_zero()).is_zero().value() == true);
}

TEST_CASE("+ operator is the same as ^ operator") {
	auto a = tau_one();
	auto b = tau_zero();
	CHECK((a + b).is_one().value() == (a ^ b).is_one().value());
	CHECK((a + b).is_zero().value() == (a ^ b).is_zero().value());
}

TEST_CASE("T + T is zero") {
	CHECK((tau_one() + tau_one()).is_zero().value() == true);
}

TEST_CASE("T + F is one") {
	CHECK((tau_one() + tau_zero()).is_one().value() == true);
}

TEST_CASE("A ^ A is zero (XOR self-cancellation)") {
	auto a = tau_one();
	CHECK((a ^ a).is_zero().value() == true);
}

TEST_CASE("F ^ F is syntactically zero after normalize_tau") {
	auto r = normalize_tau(tau_zero() ^ tau_zero());
	REQUIRE(r.has_value());
	CHECK(is_tau_syntactic_zero(r.value()));
}

} // TEST_SUITE XOR / addition

// ============================================================================
TEST_SUITE("tau_ba — Boolean algebra laws") {
// ============================================================================

TEST_CASE("idempotency of AND: T & T = T") {
	auto a = tau_one();
	CHECK((a & a).is_one().value() == true);
}

TEST_CASE("idempotency of AND: F & F = F") {
	auto a = tau_zero();
	CHECK((a & a).is_zero().value() == true);
}

TEST_CASE("idempotency of OR: T | T = T") {
	auto a = tau_one();
	CHECK((a | a).is_one().value() == true);
}

TEST_CASE("idempotency of OR: F | F = F") {
	auto a = tau_zero();
	CHECK((a | a).is_zero().value() == true);
}

TEST_CASE("De Morgan: ~(T & T) = ~T | ~T") {
	auto a = tau_one();
	auto b = tau_one();
	CHECK((~(a & b)).is_zero().value() == (~a | ~b).is_zero().value());
}

TEST_CASE("De Morgan: ~(T | F) = ~T & ~F") {
	auto a = tau_one();
	auto b = tau_zero();
	CHECK((~(a | b)).is_zero().value() == (~a & ~b).is_zero().value());
}

TEST_CASE("complement law: A & ~A = F") {
	auto a = tau_one();
	auto ca = ~a;
	CHECK((a & ca).is_zero().value() == true);
}

TEST_CASE("complement law: A | ~A = T") {
	auto a = tau_one();
	auto ca = ~a;
	CHECK((a | ca).is_one().value() == true);
}

TEST_CASE("complement law for F: F & ~F = F") {
	auto a = tau_zero();
	auto ca = ~a;
	CHECK((a & ca).is_zero().value() == true);
}

TEST_CASE("complement law for F: F | ~F = T") {
	auto a = tau_zero();
	auto ca = ~a;
	CHECK((a | ca).is_one().value() == true);
}

TEST_CASE("absorption: T & (T | F) = T") {
	auto a = tau_one();
	auto b = tau_zero();
	CHECK((a & (a | b)).is_one().value() == true);
}

TEST_CASE("absorption: F | (F & T) = F") {
	auto a = tau_zero();
	auto b = tau_one();
	CHECK((a | (a & b)).is_zero().value() == true);
}

} // TEST_SUITE Boolean algebra laws

// ============================================================================
// The operators return the element a term reduces to, and decide the meet
// and the join of two mains that are each other's negation, without running
// a decision procedure.
TEST_SUITE("tau_ba — reduced terms and complementary mains") {
// ============================================================================

static test_ba from_wff(const char* s) { return test_ba(parse_wff_or_fail(s)); }

TEST_CASE("complementary mains meet in zero") {
	auto a = from_wff("always o1[t]:sbf = 0");
	auto b = from_wff("sometimes o1[t]:sbf != 0");
	CHECK( is_tau_syntactic_zero(a & b) );
	CHECK( is_tau_syntactic_zero(test_ba::lift(a) & test_ba::lift(b)) );
}

TEST_CASE("complementary mains of two formulas join in one") {
	auto a = from_wff("always o1[t]:sbf = 0");
	auto b = from_wff("sometimes o1[t]:sbf != 0");
	CHECK( is_tau_syntactic_one(a | b) );
	CHECK( is_tau_syntactic_one(a + b) );
}

TEST_CASE("mains under different recurrence relations are not complementary") {
	auto a = from_spec("g(x) := x = 0. always o1[t]:sbf = 0.");
	auto b = from_wff("sometimes o1[t]:sbf != 0");
	REQUIRE_FALSE( a.nso_rr.rec_relations.empty() );
	auto c = a & b;
	CHECK_FALSE( is_tau_syntactic_zero(c) );
	CHECK( matches_tree_mod_and_or(c.nso_rr.main->get(),
		tau::build_wff_and(a.nso_rr.main->get(), b.nso_rr.main->get())) );
}

TEST_CASE("a formula and its complement reduce to zero and one") {
	auto x = from_wff("always o1[t]:sbf = i1[t]:sbf");
	CHECK( is_tau_syntactic_zero(x & ~x) );
	CHECK( is_tau_syntactic_one(x | ~x) );
}

// A set keeps the expression it was built with, and the decision reads it.
TEST_CASE("a set and its complement are decided zero and one"
	* doctest::skip(!ltlsynt_available()))
{
	auto x = test_ba::lift(from_wff("always o1[t]:sbf = i1[t]:sbf"));
	REQUIRE( (~x).term );
	auto meet = (x & ~x).is_zero();
	REQUIRE( meet.has_value() );
	CHECK( meet.value() );
	auto join = (x | ~x).is_one();
	REQUIRE( join.has_value() );
	CHECK( join.value() );
}

TEST_CASE("a double complement is the element") {
	auto x = test_ba::lift(from_wff("always o1[t]:sbf = i1[t]:sbf"));
	auto xx = ~~x;
	CHECK( xx == x );
	CHECK_FALSE( xx.term );
}

TEST_CASE("a union over an input is not one by its mains") {
	auto a = test_ba::lift(from_wff("always o1[t]:sbf = i1[t]:sbf"));
	auto b = test_ba::lift(from_wff("sometimes o1[t]:sbf != i1[t]:sbf"));
	auto u = a | b;
	CHECK( u.term );
	CHECK_FALSE( is_tau_syntactic_one(u) );
	// one main is the other's negation; the term over the input decides
	auto n = test_ba::lift(from_wff("!(always o1[t]:sbf = i1[t]:sbf)"));
	auto v = a | n;
	REQUIRE( v.term );
	CHECK_FALSE( is_tau_syntactic_one(v) );
}

} // TEST_SUITE reduced terms and complementary mains

// ============================================================================
TEST_SUITE("tau_ba — normalize_tau") {
// ============================================================================

TEST_CASE("normalize_tau of T is syntactically T") {
	auto r = normalize_tau(tau_one());
	REQUIRE(r.has_value());
	CHECK(is_tau_syntactic_one(r.value()));
}

TEST_CASE("normalize_tau of F is syntactically F") {
	auto r = normalize_tau(tau_zero());
	REQUIRE(r.has_value());
	CHECK(is_tau_syntactic_zero(r.value()));
}

TEST_CASE("normalize_tau of ~T is syntactically F") {
	auto r = normalize_tau(~tau_one());
	REQUIRE(r.has_value());
	CHECK(is_tau_syntactic_zero(r.value()));
}

TEST_CASE("normalize_tau of ~F is syntactically T") {
	auto r = normalize_tau(~tau_zero());
	REQUIRE(r.has_value());
	CHECK(is_tau_syntactic_one(r.value()));
}

TEST_CASE("normalize_tau of T | F is syntactically T") {
	auto r = normalize_tau(tau_one() | tau_zero());
	REQUIRE(r.has_value());
	CHECK(is_tau_syntactic_one(r.value()));
}

} // TEST_SUITE normalize_tau

// ============================================================================
TEST_SUITE("tau_ba — syntactic checks") {
// ============================================================================

TEST_CASE("is_tau_syntactic_one: T is syntactically one") {
	CHECK(is_tau_syntactic_one(tau_one()));
}

TEST_CASE("is_tau_syntactic_one: F is not syntactically one") {
	CHECK_FALSE(is_tau_syntactic_one(tau_zero()));
}

TEST_CASE("is_tau_syntactic_zero: F is syntactically zero") {
	CHECK(is_tau_syntactic_zero(tau_zero()));
}

TEST_CASE("is_tau_syntactic_zero: T is not syntactically zero") {
	CHECK_FALSE(is_tau_syntactic_zero(tau_one()));
}

TEST_CASE("~T is syntactically zero") {
	CHECK(is_tau_syntactic_zero(~tau_one()));
}

TEST_CASE("~F is syntactically one") {
	CHECK(is_tau_syntactic_one(~tau_zero()));
}

TEST_CASE("T & F is syntactically zero (operator& short-circuits)") {
	// build_wff_and short-circuits: T & F → F directly, no normalize_tau needed
	CHECK(is_tau_syntactic_zero(tau_one() & tau_zero()));
}

} // TEST_SUITE syntactic checks

// ============================================================================
TEST_SUITE("tau_ba — equality / inequality operators") {
// ============================================================================

TEST_CASE("T != F") {
	CHECK(tau_one() != tau_zero());
}

TEST_CASE("F != T") {
	CHECK(tau_zero() != tau_one());
}

} // TEST_SUITE equality / inequality

// ============================================================================
TEST_SUITE("tau_ba — splitter") {
// ============================================================================

TEST_CASE("splitter of F is zero") {
	// lower splitter is not yet implemented; upper has the same semantics here
	auto s = splitter(tau_zero(), splitter_type::upper);
	REQUIRE(s.has_value());
	CHECK(s.value().is_zero().value() == true);
}

TEST_CASE("splitter of T with upper type is non-zero") {
	auto s = splitter(tau_one(), splitter_type::upper);
	REQUIRE(s.has_value());
	CHECK(s.value().is_zero().value() == false);
}

TEST_CASE("splitter of T with upper type is non-one") {
	auto s = splitter(tau_one(), splitter_type::upper);
	REQUIRE(s.has_value());
	CHECK(s.value().is_one().value() == false);
}

TEST_CASE("tau_splitter_one is non-zero") {
	auto s = tau_splitter_one<inner_bas>();
	CHECK(s.is_zero().value() == false);
}

TEST_CASE("tau_splitter_one is non-one") {
	auto s = tau_splitter_one<inner_bas>();
	CHECK(s.is_one().value() == false);
}

TEST_CASE("tau_splitter_one complement is non-zero") {
	auto s = tau_splitter_one<inner_bas>();
	auto other = tau_one() & ~s;
	CHECK(other.is_zero().value() == false);
}

TEST_CASE("splitter result is sub-element of T") {
	// lower splitter is not yet implemented; upper has the same semantics here
	auto s = splitter(tau_one(), splitter_type::upper);
	REQUIRE(s.has_value());
	// s <= T, so s & ~T = s & F = F
	CHECK((s.value() & ~tau_one()).is_zero().value() == true);
}

} // TEST_SUITE splitter

// ============================================================================
TEST_SUITE("tau_ba — is_tau_closed") {
// ============================================================================

TEST_CASE("T is closed") {
	CHECK(is_tau_closed(tau_one()).value());
}

TEST_CASE("F is closed") {
	CHECK(is_tau_closed(tau_zero()).value());
}

TEST_CASE("~T is closed") {
	CHECK(is_tau_closed(~tau_one()).value());
}

TEST_CASE("~F is closed") {
	CHECK(is_tau_closed(~tau_zero()).value());
}

TEST_CASE("T & F is closed") {
	CHECK(is_tau_closed(tau_one() & tau_zero()).value());
}

TEST_CASE("T | F is closed") {
	CHECK(is_tau_closed(tau_one() | tau_zero()).value());
}

TEST_CASE("T ^ F is closed") {
	CHECK(is_tau_closed(tau_one() ^ tau_zero()).value());
}

TEST_CASE("formula from spec with output var is closed") {
	auto b = from_spec("G (o1[t]:tau = {T.}:tau).");
	CHECK(is_tau_closed(b).value());
}

} // TEST_SUITE is_tau_closed

// ============================================================================
TEST_SUITE("tau_ba — parse_tau") {
// ============================================================================

TEST_CASE("parse T. succeeds") {
	auto r = parse_tau<inner_bas>("T.");
	CHECK(r.has_value());
}

TEST_CASE("parse T. is syntactically one") {
	auto r = parse_tau<inner_bas>("T.");
	REQUIRE(r.has_value());
	auto b = std::get<test_ba>(r->first);
	CHECK(is_tau_syntactic_one(b));
}

TEST_CASE("parse F. succeeds") {
	auto r = parse_tau<inner_bas>("F.");
	CHECK(r.has_value());
}

TEST_CASE("parse F. is syntactically zero") {
	auto r = parse_tau<inner_bas>("F.");
	REQUIRE(r.has_value());
	auto b = std::get<test_ba>(r->first);
	CHECK(is_tau_syntactic_zero(b));
}

TEST_CASE("parse empty string returns nullopt") {
	auto r = parse_tau<inner_bas>("");
	CHECK(!r.has_value());
}

TEST_CASE("parse tau spec with output var succeeds") {	auto r = parse_tau<inner_bas>("G (o1[t]:tau = {T.}:tau).");
	CHECK(r.has_value());
}

TEST_CASE("parse tau spec produces correct type tag") {	auto r = parse_tau<inner_bas>("T.");
	REQUIRE(r.has_value());
	CHECK(r->second != nullptr);
}

TEST_CASE("parse T. is_one()") {
	auto r = parse_tau<inner_bas>("T.");
	REQUIRE(r.has_value());
	auto b = std::get<test_ba>(r->first);
	CHECK(b.is_one().value() == true);
}

TEST_CASE("parse F. is_zero()") {
	auto r = parse_tau<inner_bas>("F.");
	REQUIRE(r.has_value());
	auto b = std::get<test_ba>(r->first);
	CHECK(b.is_zero().value() == true);
}

TEST_CASE("parse realizable tau spec is not zero") {	auto r = parse_tau<inner_bas>("G (o1[t]:tau = {T.}:tau).");
	REQUIRE(r.has_value());
	auto b = std::get<test_ba>(r->first);
	CHECK(b.is_zero().value() == false);
}

} // TEST_SUITE parse_tau

// ============================================================================
TEST_SUITE("tau_ba — operator<<") {
// ============================================================================

TEST_CASE("printing T produces non-empty string") {
	std::ostringstream ss;
	ss << tau_one();
	CHECK(!ss.str().empty());
}

TEST_CASE("printing F produces non-empty string") {
	std::ostringstream ss;
	ss << tau_zero();
	CHECK(!ss.str().empty());
}

TEST_CASE("printing T contains T marker") {
	std::ostringstream ss;
	ss << tau_one();
	CHECK(ss.str().find('T') != std::string::npos);
}

TEST_CASE("printing F contains F marker") {
	std::ostringstream ss;
	ss << tau_zero();
	CHECK(ss.str().find('F') != std::string::npos);
}

TEST_CASE("T and F print differently") {
	std::ostringstream ss1, ss2;
	ss1 << tau_one();
	ss2 << tau_zero();
	CHECK(ss1.str() != ss2.str());
}

} // TEST_SUITE operator<<

// ============================================================================
TEST_SUITE("tau_ba — LTL integration") {
// ============================================================================

TEST_CASE("parse and check: T spec is one") {	auto b = from_spec("T.");
	CHECK(b.is_one().value() == true);
}

TEST_CASE("parse and check: F spec is zero") {	auto b = from_spec("F.");
	CHECK(b.is_zero().value() == true);
}

TEST_CASE("G(o1=T) is not zero (realizable)") {	auto b = from_spec("G (o1[t]:tau = {T.}:tau).");
	CHECK(b.is_zero().value() == false);
}

TEST_CASE("G(o1=F) is not zero (realizable)") {	auto b = from_spec("G (o1[t]:tau = {F.}:tau).");
	CHECK(b.is_zero().value() == false);
}

TEST_CASE("F(o1=T) is not zero (realizable)" * doctest::skip(!ltlsynt_available())) {	auto b = from_spec("F (o1[t]:tau = {T.}:tau).");
	CHECK(b.is_zero().value() == false);
}

TEST_CASE("G(o1=T) is not one (not universally valid)") {	auto b = from_spec("G (o1[t]:tau = {T.}:tau).");
	CHECK(b.is_one().value() == false);
}

TEST_CASE("G(o1=T) & G(o1!=T) is zero (contradiction)") {	auto sat = from_spec("G (o1[t]:tau = {T.}:tau).");
	auto unsat = from_spec("G (o1[t]:tau != {T.}:tau).");
	CHECK((sat & unsat).is_zero().value() == true);
}

TEST_CASE("G(o1=T) | G(o1=F) is not zero") {	auto a = from_spec("G (o1[t]:tau = {T.}:tau).");
	auto b = from_spec("G (o1[t]:tau = {F.}:tau).");
	CHECK((a | b).is_zero().value() == false);
}

TEST_CASE("tau_ba conjunction with trigger is identity") {	auto a = from_spec("G (o1[t]:tau = {T.}:tau).");
	auto and_T = a & tau_one();
	CHECK(and_T.is_zero().value() == a.is_zero().value());
}

TEST_CASE("tau_ba disjunction with F is identity") {	auto a = from_spec("G (o1[t]:tau = {T.}:tau).");
	auto or_F = a | tau_zero();
	CHECK(or_F.is_zero().value() == a.is_zero().value());
}

TEST_CASE("tau_ba and trigger does not change one-ness") {	auto a = from_spec("G (o1[t]:tau = {T.}:tau).");
	auto and_T = a & tau_one();
	CHECK(and_T.is_one().value() == a.is_one().value());
}

TEST_CASE("G(o1=T) | ~G(o1=T) is one") {	auto a = from_spec("G (o1[t]:tau = {T.}:tau).");
	CHECK((a | ~a).is_one().value() == true);
}

TEST_CASE("G(o1=T) & ~G(o1=T) is zero") {	auto a = from_spec("G (o1[t]:tau = {T.}:tau).");
	CHECK((a & ~a).is_zero().value() == true);
}

TEST_CASE("G(o1=T) ^ G(o1=T) is zero") {	auto a = from_spec("G (o1[t]:tau = {T.}:tau).");
	CHECK((a ^ a).is_zero().value() == true);
}

} // TEST_SUITE LTL integration

// ============================================================================
// GitHub #92 (residue b): the decision caches of is_zero/is_one are keyed on
// tree identity and filtered after every sweep, so a decided row whose key
// tree nothing held was dropped and the constant re-decided at the next
// step. The keys of decided rows are now pinned with a handle, bounded by
// ba_decision_pins; with the cap at 0 the old behaviour is back.
TEST_SUITE("tau_ba — decision rows survive the sweep") {
// ============================================================================

// The interpreter's per-step sweep (interpreter::maybe_gc) keeps only what
// definitions and the term-BDD store still reference, plus any pinned
// handle, and drops the rest. do_gc() above keeps nothing, so it cannot
// stand in here.
static void sweep() {
	std::unordered_set<tref> keep;
	definitions<node_t>::instance().collect_live_refs(keep);
	tau_term_bdd<node_t>::collect_live_refs(keep);
	tau::gc(keep);
}

TEST_CASE("a pinned key is found again after a sweep") {
	const size_t saved = ba_decision_pins;
	ba_decision_pins = 4096;
	const size_t m0 = tau_ba_predicate_misses;
	{
		tref fm = tau::get("(x:sbf = 0) && (y:sbf = 1)", parse_wff()).value_or(nullptr);
		REQUIRE( fm != nullptr );
		test_ba a(fm);
		CHECK_FALSE( a.is_zero().value() );
	}
	CHECK( tau_ba_predicate_misses == m0 + 1 );
	sweep();
	{
		tref fm = tau::get("(x:sbf = 0) && (y:sbf = 1)", parse_wff()).value_or(nullptr);
		REQUIRE( fm != nullptr );
		test_ba b(fm);
		CHECK_FALSE( b.is_zero().value() );
	}
	CHECK( tau_ba_predicate_misses == m0 + 1 );
	ba_decision_pins = saved;
}

TEST_CASE("with the cap at 0 the row is lost at the sweep") {
	const size_t saved = ba_decision_pins;
	ba_decision_pins = 0;
	const size_t m0 = tau_ba_predicate_misses;
	{
		tref fm = tau::get("(z:sbf = 0) && (w:sbf = 1)", parse_wff()).value_or(nullptr);
		REQUIRE( fm != nullptr );
		test_ba a(fm);
		CHECK_FALSE( a.is_zero().value() );
	}
	CHECK( tau_ba_predicate_misses == m0 + 1 );
	sweep();
	{
		tref fm = tau::get("(z:sbf = 0) && (w:sbf = 1)", parse_wff()).value_or(nullptr);
		REQUIRE( fm != nullptr );
		test_ba b(fm);
		CHECK_FALSE( b.is_zero().value() );
	}
	CHECK( tau_ba_predicate_misses == m0 + 2 );
	ba_decision_pins = saved;
}

// Setting the cap releases the pins above it at once, not at the next
// decision: the row pinned under the old cap is lost at the next sweep.
TEST_CASE("setting the cap to 0 by its option releases the pins held") {
	const size_t saved = ba_decision_pins;
	ba_decision_pins = 4096;
	const size_t m0 = tau_ba_predicate_misses;
	{
		tref fm = tau::get("(p:sbf = 0) && (q:sbf = 1)", parse_wff()).value_or(nullptr);
		REQUIRE( fm != nullptr );
		test_ba a(fm);
		CHECK_FALSE( a.is_zero().value() );
	}
	CHECK( tau_ba_predicate_misses == m0 + 1 );
	{
		option_text_guard pins_off("ba-decision-pins", "0");
		sweep();
	}
	{
		tref fm = tau::get("(p:sbf = 0) && (q:sbf = 1)", parse_wff()).value_or(nullptr);
		REQUIRE( fm != nullptr );
		test_ba b(fm);
		CHECK_FALSE( b.is_zero().value() );
	}
	CHECK( tau_ba_predicate_misses == m0 + 2 );
	ba_decision_pins = saved;
}

TEST_CASE("setting the cap to 0 through the api releases the pins held") {
	const size_t saved = ba_decision_pins;
	ba_decision_pins = 4096;
	const size_t m0 = tau_ba_predicate_misses;
	{
		tref fm = tau::get("(r:sbf = 0) && (s:sbf = 1)", parse_wff()).value_or(nullptr);
		REQUIRE( fm != nullptr );
		test_ba a(fm);
		CHECK_FALSE( a.is_zero().value() );
	}
	CHECK( tau_ba_predicate_misses == m0 + 1 );
	api<node_t>::set_ba_decision_pins(0);
	sweep();
	api<node_t>::set_ba_decision_pins(4096);
	{
		tref fm = tau::get("(r:sbf = 0) && (s:sbf = 1)", parse_wff()).value_or(nullptr);
		REQUIRE( fm != nullptr );
		test_ba b(fm);
		CHECK_FALSE( b.is_zero().value() );
	}
	CHECK( tau_ba_predicate_misses == m0 + 2 );
	ba_decision_pins = saved;
}

} // TEST_SUITE decision rows survive the sweep

// ============================================================================
// A normalization that ran while a bdd node table was full computed on
// placeholder bdds: it must not be memoized, or the next unit of work would
// be answered from it once the table is usable again.
TEST_SUITE("tau_ba — no memo on a full bdd node table") {
// ============================================================================

using decision_cache = tau_lang::detail::tau_decision_cache<typename test_ba::node>;

// Unsat (v & w = 0 while both are 1), so its normal form is literally F.
static test_ba unsat_constant(const char* v, const char* w) {
	std::string src = std::string("(") + v + ":sbf & " + w + ":sbf = 0) && ("
		+ v + ":sbf = 1) && (" + w + ":sbf = 1)";
	tref fm = tau::get(src, parse_wff()).value_or(nullptr);
	assert(fm != nullptr);
	return test_ba(fm);
}

TEST_CASE("normalize_tau memoizes nothing while the flag is up") {
	auto a = unsat_constant("k1", "k2");
	auto& memo = decision_cache::normalize_memo();
	REQUIRE( memo.find(a.nso_rr.main->get()) == memo.end() );
	bdd_node_table_exhausted = true;
	(void) normalize_tau(a);
	CHECK( memo.find(a.nso_rr.main->get()) == memo.end() );
	CHECK( take_bdd_node_table_exhausted<typename test_ba::node>() );
	auto r = normalize_tau(a);
	REQUIRE( r.has_value() );
	CHECK( is_tau_syntactic_zero(r.value()) );
	CHECK( memo.find(a.nso_rr.main->get()) != memo.end() );
}

TEST_CASE("normalize_for_splitter memoizes nothing while the flag is up") {
	auto a = unsat_constant("k3", "k4");
	auto& memo = decision_cache::splitter_normalize_memo();
	REQUIRE( memo.find(a.nso_rr.main->get()) == memo.end() );
	bdd_node_table_exhausted = true;
	(void) normalize_for_splitter<typename test_ba::node>(a.nso_rr);
	CHECK( memo.find(a.nso_rr.main->get()) == memo.end() );
	CHECK( take_bdd_node_table_exhausted<typename test_ba::node>() );
	auto r = normalize_for_splitter<typename test_ba::node>(a.nso_rr);
	REQUIRE( r.has_value() );
	CHECK( r.value() != nullptr );
	CHECK( memo.find(a.nso_rr.main->get()) != memo.end() );
}

} // TEST_SUITE no memo on a full bdd node table

// ============================================================================
// The complement and the conjunction of Tau constants keep a DNF without
// repeated or absorbed disjuncts, and their decisions skip the paths that
// hold a literal and its negation.
TEST_SUITE("tau_ba — simplified normal forms") {
// ============================================================================

static size_t disjuncts(const test_ba& b) {
	return get_dnf_wff_clauses<node_t>(b.nso_rr.main->get()).size();
}

static std::vector<std::string> paths(const std::string& src) {
	std::vector<std::string> out;
	tref fm = parse_wff_or_fail(src);
	REQUIRE( has_static_paths<node_t>(fm) );
	for_each_static_path<node_t>(fm, [&](tref p) {
		out.push_back(tau::get(p).to_str());
		return true;
	});
	return out;
}

TEST_CASE("repeated conjuncts and disjuncts are dropped") {
	trefs out = simplify_dnf_clauses<node_t>({
		parse_wff_or_fail("<:a> = 0 && <:b> = 0 && <:a> = 0"),
		parse_wff_or_fail("<:b> = 0 && <:a> = 0"),
		parse_wff_or_fail("<:c> = 0") });
	REQUIRE( out.size() == 2 );
	CHECK( get_cnf_wff_clauses<node_t>(out[0]).size() == 2 );
}

TEST_CASE("a disjunct holding another one is dropped") {
	trefs out = simplify_dnf_clauses<node_t>({
		parse_wff_or_fail("<:a> = 0 && <:b> != 0"), parse_wff_or_fail("<:b> != 0") });
	REQUIRE( out.size() == 1 );
	CHECK( tau::get(out[0]).to_str() == "<:b> != 0" );
}

// o2[t-1] makes the first disjunct start one step later than the second.
TEST_CASE("a disjunct with an io variable absorbs nothing") {
	trefs out = simplify_dnf_clauses<node_t>({
		parse_wff_or_fail("o1[t] = 0 && o2[t-1] = 0"), parse_wff_or_fail("o1[t] = 0") });
	CHECK( out.size() == 2 );
}

// The formula @p src with its clauses reduced over their single statements.
static tref over_units(const std::string& src) {
	return statement_units<node_t>{}.reduce(parse_wff_or_fail(src)).value();
}

TEST_CASE("clauses that differ in one statement or literal are joined") {
	auto reduced = [](const std::string& src) {
		return tau::get(over_units(src)).to_str();
	};
	CHECK( reduced("(always (o1[t] = 0 && <:a> = 0))"
		" || (always (o1[t] = 0 && <:a> != 0))") == "always o1[t]:tau = 0" );
	// a sometimes statement is the negation of an always one
	CHECK( reduced("(always (o1[t] = 0 && o2[t] = 0))"
		" || (always o1[t] = 0) && (sometimes o2[t] != 0)")
		== "always o1[t]:tau = 0" );
	// only a literal is dropped where the other clause says more
	CHECK( reduced("(always (o1[t] = 0 && <:a> = 0))"
		" || (always (o1[t] = 0 && o2[t] = 0 && <:a> != 0))")
		== "always (o1[t]:tau = 0 && <:a> = 0)"
			" || always (o1[t]:tau = 0 && o2[t]:tau = 0)" );
	CHECK( reduced("(always (o1[t] = 0 && o2[t] = 0))"
		" || (sometimes o1[t] != 0) || (sometimes o2[t] != 0)") == "T" );
	CHECK( reduced("(always (o1[t] = 0 && <:a> = 0))"
		" && (sometimes (o1[t] != 0 || <:a> != 0))") == "F" );
}

TEST_CASE("what has no temporal variable leaves its statement") {
	// sometimes (o1[t] != 0 || <:a> = 0) holds where <:a> = 0
	CHECK( tau::get(over_units("(always <:a> = 0)"
		" && (sometimes (o1[t] != 0 || <:a> = 0))")).to_str()
		== "always <:a> = 0" );
	// always (o1[t] = 0 || <:a> = 0) is always o1[t] = 0 where <:a> != 0
	CHECK( tau::get(over_units("(always <:a> != 0)"
		" && (always (o1[t] = 0 || <:a> = 0))")).to_str()
		== "always (<:a> != 0 && o1[t]:tau = 0)" );
}

// Each of the nine statements holds where o1 is not always 0, so the product
// of their paths has two and not 2^9.
TEST_CASE("a product of statements drops the paths another one covers") {
	std::string shared;
	for (char c = 'a'; c <= 'i'; ++c)
		shared += std::string(c == 'a' ? "" : " && ")
			+ "(sometimes (o1[t] != 0 || <:" + c + "> = 0))";
	const trefs clauses = get_dnf_wff_clauses<node_t>(over_units(shared));
	REQUIRE( clauses.size() == 2 );
	CHECK( tau::get(clauses[0]).to_str() == "F o1[t]:tau != 0" );
}

TEST_CASE("a formula its units do not shorten stays as it is") {
	for (const char* src : {
		"(always o1[t] = 0) || (always (o2[t] = 0 && <:a> = 0))",
		// 4 clauses of 2 statements each
		"((always o1[t] = 0) || (always o2[t] = 0))"
			" && ((always o3[t] = 0) || (always o4[t] = 0))",
		// always over a disjunction of streams is one unit
		"(always (o1[t] = 0 || o2[t] = 0)) && (sometimes o1[t] != 0)" })
	{
		tref fm = parse_wff_or_fail(src);
		CHECK( statement_units<node_t>{}.reduce(fm).value() == fm );
	}
	// 3^6 paths, none of which covers another
	std::string many;
	for (int i = 0; i < 6; ++i) {
		many += i ? " && (" : "(";
		for (int j = 0; j < 3; ++j) many += (j ? " || (always o"
			: "(always o") + std::to_string(3 * i + j + 1)
			+ "[t] = 0)";
		many += ")";
	}
	tref fm = parse_wff_or_fail(many);
	CHECK( statement_units<node_t>{}.reduce(fm).value() == fm );
}

// The first clause starts at step 1, at its lookback, so it leaves o1[0] free;
// the join of the two, always o1[t] = 0, would not.
TEST_CASE("clauses with a lookback are not joined") {
	auto simplified = [](const char* spec) {
		return get_dnf_wff_clauses<node_t>(
			simp_tau_unsat_valid<node_t>(spec_or_fail(spec)).value())
				.size();
	};
	CHECK( simplified("(always (o1[t] = 0 && o2[t-1] = 0))"
		" || (always o1[t] = 0) && (sometimes o2[t-1] != 0).") == 2 );
	CHECK( simplified("(always (o1[t] = 0 && o2[t] = 0))"
		" || (always o1[t] = 0) && (sometimes o2[t] != 0).") == 1 );
}

TEST_CASE("no path holds a literal and its negation") {
	auto ps = paths("(<:a> = 0 || <:b> = 0) && (<:a> != 0 || <:c> = 0)");
	CHECK( ps.size() == 3 );
	for (const auto& p : ps)
		CHECK_FALSE( (p.find("<:a> = 0") != std::string::npos
			&& p.find("<:a> != 0") != std::string::npos) );
}

TEST_CASE("a disjunction a path already satisfies is not split") {
	auto ps = paths("<:b> = 0 && (<:a> = 0 || <:b> = 0)");
	REQUIRE( ps.size() == 1 );
	CHECK( ps[0] == "<:b> = 0" );
}

TEST_CASE("a formula with an io variable is not static") {
	CHECK_FALSE( has_static_paths<node_t>(parse_wff_or_fail("o1[t] = 0 || <:a> = 0")) );
	CHECK_FALSE( has_static_paths<node_t>(parse_wff_or_fail("always <:a> = 0")) );
}

TEST_CASE("the complement of a constant over three constants") {
	test_ba v(parse_wff_or_fail("<:y> = 0 && <:x> != 0 && <:z> != 0 "
		"|| <:y> != 0 && <:x> != 0 || <:x> = 0 && <:z> != 0"));
	auto cr = normalize_tau(~v);
	REQUIRE( cr.has_value() );
	test_ba c = cr.value();
	CHECK( disjuncts(c) == 2 );
	auto dr = normalize_tau(c & ~v);
	REQUIRE( dr.has_value() );
	test_ba d = dr.value();
	CHECK( disjuncts(d) == 2 );
	CHECK( (d & v).is_zero().value() );
	CHECK( (d | v).is_one().value() );
}

// Every minterm over four constants: valid, while the negation has 4^16
// paths before the contradictory ones are cut.
TEST_CASE("a valid DNF of minterms is one") {
	std::string src;
	for (int m = 0; m < 16; ++m) {
		if (m) src += " || ";
		for (int k = 0; k < 4; ++k)
			src += std::string(k ? " && " : "") + "<:m" +
				std::to_string(k) + ">" +
				((m >> k) & 1 ? " = 0" : " != 0");
	}
	test_ba v(parse_wff_or_fail(src));
	CHECK( v.is_one().value() );
	CHECK_FALSE( v.is_zero().value() );
}

// The conjuncts of the always bodies of @p fm, and its other conjuncts.
static trefs spec_conjuncts(tref fm) {
	trefs out;
	for (tref c : get_cnf_wff_clauses<node_t>(fm))
		if (tau::get(c).child_is(tau::wff_always))
			for (tref b : get_cnf_wff_clauses<node_t>(tau::trim2(c)))
				out.push_back(b);
		else out.push_back(c);
	return out;
}

static bool has_repeat(const trefs& v) {
	for (size_t i = 0; i < v.size(); ++i)
		for (size_t j = i + 1; j < v.size(); ++j)
			if (tau::subtree_equals(v[i], v[j])) return true;
	return false;
}

// A spec and the one it grew into share their clauses; their conjunction
// holds each once, where a copy multiplied the paths of its decisions.
TEST_CASE("the conjunction of two specs keeps a shared clause once") {
	auto a = from_spec("always (o1[t]:sbf != i1[t]:sbf).");
	auto b = from_spec("always (o1[t]:sbf != i1[t]:sbf "
		"&& o2[t]:sbf != 0).");
	tref m = (a & b).nso_rr.main->get();
	CHECK_FALSE( has_repeat(spec_conjuncts(m)) );
	CHECK( tau::get(m).to_str().find("o2[t]") != std::string::npos );
}

TEST_CASE("repeated conjuncts of a spec are dropped, the first kept") {
	tref fm = parse_wff_or_fail("always (o1[t]:sbf != 0 && o2[t]:sbf != 0) "
		"&& always (o2[t]:sbf != 0 && o3[t]:sbf != 0 && o1[t]:sbf != 0 "
		"&& o3[t]:sbf != 0) && o4[0]:sbf != 0 && o4[0]:sbf != 0", false);
	trefs cs = spec_conjuncts(drop_repeated_conjuncts<node_t>(fm));
	REQUIRE( cs.size() == 4 );
	CHECK( tau::subtree_equals(cs[0],
		parse_wff_or_fail("o1[t]:sbf != 0", false)) );
	CHECK( tau::subtree_equals(cs[2],
		parse_wff_or_fail("o3[t]:sbf != 0", false)) );
	CHECK( tau::subtree_equals(cs[3],
		parse_wff_or_fail("o4[0]:sbf != 0", false)) );
}

// The first body starts at step 1 (o2[t-1]); the second asks o1[0] != 0
// as well, so it stays.
TEST_CASE("a clause of an always body that reads less far back stays") {
	tref fm = parse_wff_or_fail("always (o1[t]:sbf != 0 "
		"&& o2[t-1]:sbf != 0) && always (o1[t]:sbf != 0)", false);
	CHECK( drop_repeated_conjuncts<node_t>(fm) == fm );
}

} // TEST_SUITE simplified normal forms

// The splitter and normalize memos of detail::tau_decision_cache are GC
// caches keyed by the constant's main tref: a row whose key tree nothing
// holds is dropped at the next collect, and a row pinned by a handle
// survives with its value tree. These cases drive a real sweep (do_gc()
// keeps nothing) for each.
TEST_SUITE("tau_ba — normalize memos drop with their keys") {
// ============================================================================

// The row key a constant maps to in the memos.
static tref key_of(const test_ba& a) {
	return a.nso_rr.main->get();
}

TEST_CASE("a dead splitter normalize row is dropped by a collect") {
	multi_char_vars vars;
	auto& memo = tau_lang::detail::tau_decision_cache<node_t>::splitter_normalize_memo();
	{
		tref fm = tau::get("(gm98_dx:sbf = 0) && (gm98_dy:sbf = 1)",
			parse_wff()).value_or(nullptr);
		REQUIRE( fm != nullptr );
		test_ba a(fm);
		auto normed = normalize_for_splitter<node_t>(a.nso_rr);
		REQUIRE( normed.has_value() );
		CHECK( memo.count(key_of(a)) == 1 );
	}
	do_gc();
	{
		tref fm = tau::get("(gm98_dx:sbf = 0) && (gm98_dy:sbf = 1)",
			parse_wff()).value_or(nullptr);
		REQUIRE( fm != nullptr );
		test_ba probe(fm);
		CHECK( memo.count(key_of(probe)) == 0 );
	}
}

TEST_CASE("a live splitter normalize row survives a collect") {
	multi_char_vars vars;
	auto& memo = tau_lang::detail::tau_decision_cache<node_t>::splitter_normalize_memo();
	htref hold;
	tref first = nullptr;
	{
		tref fm = tau::get("(gm98_lx:sbf = 0) && (gm98_ly:sbf = 1)",
			parse_wff()).value_or(nullptr);
		REQUIRE( fm != nullptr );
		test_ba a(fm);
		hold = a.nso_rr.main;
		auto normed = normalize_for_splitter<node_t>(a.nso_rr);
		REQUIRE( normed.has_value() );
		first = normed.value();
		REQUIRE( first != nullptr );
		CHECK( memo.count(key_of(a)) == 1 );
	}
	do_gc();
	test_ba b(hold);
	CHECK( memo.count(key_of(b)) == 1 );
	auto again = normalize_for_splitter<node_t>(b.nso_rr);
	REQUIRE( again.has_value() );
	CHECK( again.value() == first );
}

TEST_CASE("a dead normalize_tau row is dropped by a collect") {
	multi_char_vars vars;
	auto& memo = tau_lang::detail::tau_decision_cache<node_t>::normalize_memo();
	{
		tref fm = tau::get("(gm98_nx:sbf = 0) && (gm98_ny:sbf = 1)",
			parse_wff()).value_or(nullptr);
		REQUIRE( fm != nullptr );
		test_ba a(fm);
		auto normed = normalize_tau(a);
		REQUIRE( normed.has_value() );
		CHECK( memo.count(key_of(a)) == 1 );
	}
	do_gc();
	{
		tref fm = tau::get("(gm98_nx:sbf = 0) && (gm98_ny:sbf = 1)",
			parse_wff()).value_or(nullptr);
		REQUIRE( fm != nullptr );
		test_ba probe(fm);
		CHECK( memo.count(key_of(probe)) == 0 );
	}
}

TEST_CASE("a live normalize_tau row survives a collect") {
	multi_char_vars vars;
	auto& memo = tau_lang::detail::tau_decision_cache<node_t>::normalize_memo();
	htref hold;
	tref first = nullptr;
	{
		tref fm = tau::get("(gm98_mx:sbf = 0) && (gm98_my:sbf = 1)",
			parse_wff()).value_or(nullptr);
		REQUIRE( fm != nullptr );
		test_ba a(fm);
		hold = a.nso_rr.main;
		auto normed = normalize_tau(a);
		REQUIRE( normed.has_value() );
		first = normed.value().nso_rr.main->get();
		REQUIRE( first != nullptr );
		CHECK( memo.count(key_of(a)) == 1 );
	}
	do_gc();
	test_ba b(hold);
	CHECK( memo.count(key_of(b)) == 1 );
	auto again = normalize_tau(b);
	REQUIRE( again.has_value() );
	CHECK( again.value().nso_rr.main->get() == first );
}

} // TEST_SUITE normalize memos drop with their keys

// ============================================================================
TEST_SUITE("tau_ba — memos are kept per finite/infinite routing") {
// ============================================================================

// Under `ltl-semantics finite` a constant is read over finite traces at
// command level and over infinite ones inside an LTL decision
// (ltl_finite_routing). `always o[t-1] = 1` starts at step 1, so with
// `o[0] = 0` it is unsatisfiable over infinite traces, while a finite trace
// may end at step 0, before the lookback is enforced. An ltl_semantics_scope
// makes the code below run as it does inside a decision. The streams of the
// cases differ, so that no case finds a memo another one filled.
struct finite_semantics {
	std::string saved = ltl_semantics_param;
	finite_semantics() { ltl_semantics_param = "finite"; }
	~finite_semantics() { ltl_semantics_param = saved; }
};

static test_ba lookback_constant(const char* stream) {
	return from_spec((std::string(stream) + "[0]:sbf = 0 && always "
		+ stream + "[t-1]:sbf = 1.").c_str());
}

TEST_CASE("is_zero: the verdict of a decision does not answer at command level"
	* doctest::skip(!ltlsynt_available()))
{
	const test_ba k = lookback_constant("o71");
	finite_semantics finite;
	{
		ltl_semantics_scope decision;
		auto inside = k.is_zero();
		REQUIRE(inside.has_value());
		CHECK(inside.value());
	}
	auto outside = k.is_zero();
	REQUIRE(outside.has_value());
	CHECK_FALSE(outside.value());
}

TEST_CASE("is_zero: the verdict at command level does not answer in a decision"
	* doctest::skip(!ltlsynt_available()))
{
	const test_ba k = lookback_constant("o72");
	finite_semantics finite;
	auto outside = k.is_zero();
	REQUIRE(outside.has_value());
	CHECK_FALSE(outside.value());
	ltl_semantics_scope decision;
	auto inside = k.is_zero();
	REQUIRE(inside.has_value());
	CHECK(inside.value());
}

TEST_CASE("normalize_tau: the normal form of a decision does not answer at "
	"command level" * doctest::skip(!ltlsynt_available()))
{
	const test_ba k = lookback_constant("o73");
	finite_semantics finite;
	{
		ltl_semantics_scope decision;
		auto inside = normalize_tau(k);
		REQUIRE(inside.has_value());
		CHECK(is_tau_syntactic_zero(inside.value()));
	}
	auto outside = normalize_tau(k);
	REQUIRE(outside.has_value());
	CHECK_FALSE(is_tau_syntactic_zero(outside.value()));
}

} // TEST_SUITE memos per routing
