// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Comprehensive tests for sbf_ba — simple Boolean function Boolean algebra
// represented by BDDs (hbdd<Bool>).
// 200+ tests covering: construction, is_zero/is_one, BA operations,
// algebraic laws, splitter, normalize_sbf, and parse_sbf.

#include <algorithm>
#include <sstream>
#include <string>
#include <vector>

#include "test_init.h"
#include "test_Bool_helpers.h"
#include "boolean_algebras/sbf/sbf_ba.h"
#include "bounded_child.h"
#define TAU_FIXTURE_TAU_BV_SBF
#include "fixture_packs.h"

using namespace idni::tau_lang;

// --- helpers ---

static void init_bdd() { bdd_init<Bool>(); }

static sbf_ba sone()  { init_bdd(); return bdd_handle<Bool>::htrue;  }
static sbf_ba szero() { init_bdd(); return bdd_handle<Bool>::hfalse; }

// positive literal for variable v (v > 0)
static sbf_ba svar(int_t v) {
	init_bdd();
	return bdd_handle<Bool>::bit(true, lit_var(v));
}

// negative literal for variable v
static sbf_ba sneg(int_t v) {
	init_bdd();
	return bdd_handle<Bool>::bit(false, lit_var(v));
}

// positive literal of the variable named n
static sbf_ba snamed(const char* n) {
	init_bdd();
	return bdd_handle<Bool>::bit(true, lit_var(var_dict(n)));
}

// parse an sbf expression string and extract the sbf_ba value
static sbf_ba spar(const char* src) {
	auto r = parse_sbf<tau_ba<bv, sbf_ba>, bv, sbf_ba>(src);
	assert(r.has_value());
	return std::get<sbf_ba>(r.value().first);
}

// Each job runs in a new process of this suite, before main sets anything up,
// so it finds the bdd engine as a library user does before the first sbf
// parse.
namespace {

using setup_node = node<tau_ba<bv, sbf_ba>, bv, sbf_ba>;

std::optional<uint8_t> carrier_bits_job(const std::string&) {
	using desc = ba_descriptor<sbf_ba, setup_node>;
	tref one = desc::value_constant(0, 1);
	tref zero = desc::value_constant(0, 0);
	return static_cast<uint8_t>(one && zero && one != zero);
}

std::optional<uint8_t> splitter_one_job(const std::string&) {
	const sbf_ba s = sbf_splitter_one();
	return static_cast<uint8_t>(s && !is_sbf_zero(s) && !is_sbf_one(s));
}

[[maybe_unused]] const bool setup_jobs_registered = (
	register_bounded_child("sbf-carrier-bits", &carrier_bits_job),
	register_bounded_child("sbf-splitter-one", &splitter_one_job), true);

} // namespace

// ============================================================================
TEST_SUITE("sbf — configuration") {
// ============================================================================

TEST_CASE("the carrier bits need no sbf parse before them") {
	REQUIRE(bounded_children_available());
	auto out = run_bounded_child("sbf-carrier-bits", "", 60'000);
	REQUIRE(out.status == bounded_outcome::done);
	CHECK(out.value == 1);
}

TEST_CASE("the splitter of one needs no sbf parse before it") {
	REQUIRE(bounded_children_available());
	auto out = run_bounded_child("sbf-splitter-one", "", 60'000);
	REQUIRE(out.status == bounded_outcome::done);
	CHECK(out.value == 1);
}

} // TEST_SUITE configuration

// ============================================================================
TEST_SUITE("sbf — basic construction") {
// ============================================================================

TEST_CASE("one is not zero") {
	CHECK(sone() != szero());
}

TEST_CASE("one equals bool true") {
	CHECK(sone() == true);
}

TEST_CASE("zero equals bool false") {
	CHECK(szero() == false);
}

TEST_CASE("one is not bool false") {
	CHECK_FALSE(sone() == false);
}

TEST_CASE("zero is not bool true") {
	CHECK_FALSE(szero() == true);
}

TEST_CASE("htrue and htrue are equal") {
	CHECK(sone() == sone());
}

TEST_CASE("hfalse and hfalse are equal") {
	CHECK(szero() == szero());
}

TEST_CASE("positive variable is not zero") {
	CHECK(svar(1) != szero());
}

TEST_CASE("positive variable is not one") {
	CHECK(svar(1) != sone());
}

TEST_CASE("two positive variables with different ids are different") {
	CHECK(svar(1) != svar(2));
}

TEST_CASE("same variable id creates identical object") {
	CHECK(svar(3) == svar(3));
}

TEST_CASE("negative literal is not zero") {
	CHECK(sneg(1) != szero());
}

TEST_CASE("negative literal is not one") {
	CHECK(sneg(1) != sone());
}

TEST_CASE("positive and negative literals of same var are different") {
	CHECK(svar(1) != sneg(1));
}

TEST_CASE("variables with ids 1 through 5 are all distinct") {
	for (int_t i = 1; i <= 5; ++i)
		for (int_t j = i + 1; j <= 5; ++j)
			CHECK(svar(i) != svar(j));
}

TEST_CASE("negative literals with ids 1 through 5 are all distinct") {
	for (int_t i = 1; i <= 5; ++i)
		for (int_t j = i + 1; j <= 5; ++j)
			CHECK(sneg(i) != sneg(j));
}

} // TEST_SUITE basic construction

// ============================================================================
TEST_SUITE("sbf — is_sbf_zero / is_sbf_one") {
// ============================================================================

TEST_CASE("is_sbf_zero on zero") {
	CHECK(is_sbf_zero(szero()) == true);
}

TEST_CASE("is_sbf_one on one") {
	CHECK(is_sbf_one(sone()) == true);
}

TEST_CASE("is_sbf_zero on one") {
	CHECK(is_sbf_zero(sone()) == false);
}

TEST_CASE("is_sbf_one on zero") {
	CHECK(is_sbf_one(szero()) == false);
}

TEST_CASE("positive variable is not zero") {
	CHECK(is_sbf_zero(svar(1)) == false);
}

TEST_CASE("positive variable is not one") {
	CHECK(is_sbf_one(svar(1)) == false);
}

TEST_CASE("negative literal is not zero") {
	CHECK(is_sbf_zero(sneg(1)) == false);
}

TEST_CASE("negative literal is not one") {
	CHECK(is_sbf_one(sneg(1)) == false);
}

TEST_CASE("var & ~var is zero") {
	auto a = svar(1);
	CHECK(is_sbf_zero(a & ~a) == true);
}

TEST_CASE("var | ~var is one") {
	auto a = svar(1);
	CHECK(is_sbf_one(a | ~a) == true);
}

TEST_CASE("conjunction of two distinct vars is not zero") {
	CHECK(is_sbf_zero(svar(1) & svar(2)) == false);
}

TEST_CASE("conjunction of two distinct vars is not one") {
	CHECK(is_sbf_one(svar(1) & svar(2)) == false);
}

TEST_CASE("disjunction of two distinct vars is not zero") {
	CHECK(is_sbf_zero(svar(1) | svar(2)) == false);
}

TEST_CASE("disjunction of two distinct vars is not one") {
	CHECK(is_sbf_one(svar(1) | svar(2)) == false);
}

TEST_CASE("three-var conjunction is not zero") {
	CHECK(is_sbf_zero(svar(1) & svar(2) & svar(3)) == false);
}

TEST_CASE("var & ~var is zero via is_sbf_zero") {
	auto a = svar(4);
	auto b = sneg(4);
	CHECK(is_sbf_zero(a & b) == true);
}

TEST_CASE("is_sbf_zero on (zero & anything) is true") {
	CHECK(is_sbf_zero(szero() & svar(1)) == true);
}

TEST_CASE("is_sbf_one on (one | anything) is true") {
	CHECK(is_sbf_one(sone() | svar(1)) == true);
}

} // TEST_SUITE is_sbf_zero / is_sbf_one

// ============================================================================
TEST_SUITE("sbf — BA operations on constants") {
// ============================================================================

TEST_CASE("one & one = one") {
	CHECK((sone() & sone()) == true);
}

TEST_CASE("one & zero = zero") {
	CHECK((sone() & szero()) == false);
}

TEST_CASE("zero & one = zero") {
	CHECK((szero() & sone()) == false);
}

TEST_CASE("zero & zero = zero") {
	CHECK((szero() & szero()) == false);
}

TEST_CASE("one | one = one") {
	CHECK((sone() | sone()) == true);
}

TEST_CASE("one | zero = one") {
	CHECK((sone() | szero()) == true);
}

TEST_CASE("zero | one = one") {
	CHECK((szero() | sone()) == true);
}

TEST_CASE("zero | zero = zero") {
	CHECK((szero() | szero()) == false);
}

TEST_CASE("one ^ one = zero") {
	CHECK((sone() ^ sone()) == false);
}

TEST_CASE("one ^ zero = one") {
	CHECK((sone() ^ szero()) == true);
}

TEST_CASE("zero ^ one = one") {
	CHECK((szero() ^ sone()) == true);
}

TEST_CASE("zero ^ zero = zero") {
	CHECK((szero() ^ szero()) == false);
}

TEST_CASE("one + one = zero") {
	CHECK((sone() + sone()) == false);
}

TEST_CASE("one + zero = one") {
	CHECK((sone() + szero()) == true);
}

TEST_CASE("zero + one = one") {
	CHECK((szero() + sone()) == true);
}

TEST_CASE("zero + zero = zero") {
	CHECK((szero() + szero()) == false);
}

TEST_CASE("~one = zero") {
	CHECK((~sone()) == false);
}

TEST_CASE("~zero = one") {
	CHECK((~szero()) == true);
}

} // TEST_SUITE BA operations on constants

// ============================================================================
TEST_SUITE("sbf — BA operations on variables") {
// ============================================================================

TEST_CASE("var & zero = zero") {
	CHECK((svar(1) & szero()) == false);
}

TEST_CASE("var & one = var") {
	auto a = svar(1);
	CHECK((a & sone()) == a);
}

TEST_CASE("zero & var = zero") {
	CHECK((szero() & svar(1)) == false);
}

TEST_CASE("one & var = var") {
	auto a = svar(1);
	CHECK((sone() & a) == a);
}

TEST_CASE("var | zero = var") {
	auto a = svar(1);
	CHECK((a | szero()) == a);
}

TEST_CASE("var | one = one") {
	CHECK((svar(1) | sone()) == true);
}

TEST_CASE("zero | var = var") {
	auto a = svar(1);
	CHECK((szero() | a) == a);
}

TEST_CASE("one | var = one") {
	CHECK((sone() | svar(1)) == true);
}

TEST_CASE("var ^ zero = var") {
	auto a = svar(1);
	CHECK((a ^ szero()) == a);
}

TEST_CASE("var ^ one = ~var") {
	auto a = svar(1);
	CHECK((a ^ sone()) == ~a);
}

TEST_CASE("var ^ var = zero") {
	auto a = svar(1);
	CHECK((a ^ a) == false);
}

TEST_CASE("var & var = var (idempotency)") {
	auto a = svar(2);
	CHECK((a & a) == a);
}

TEST_CASE("var | var = var (idempotency)") {
	auto a = svar(2);
	CHECK((a | a) == a);
}

TEST_CASE("var & ~var = zero (complement law)") {
	auto a = svar(3);
	CHECK((a & ~a) == false);
}

TEST_CASE("var | ~var = one (complement law)") {
	auto a = svar(3);
	CHECK((a | ~a) == true);
}

TEST_CASE("double complement of variable") {
	auto a = svar(1);
	CHECK(~~a == a);
}

TEST_CASE("double complement of conjunction") {
	auto a = svar(1) & svar(2);
	CHECK(~~a == a);
}

TEST_CASE("triple complement equals single complement") {
	auto a = svar(1);
	CHECK(~~~a == ~a);
}

TEST_CASE("complement of negative literal") {
	auto neg = sneg(1);
	CHECK(~neg == svar(1));
}

TEST_CASE("var & ~var on second variable") {
	auto b = svar(2);
	CHECK((b & ~b) == false);
}

TEST_CASE("xor of distinct vars is not zero") {
	CHECK_FALSE(is_sbf_zero(svar(1) ^ svar(2)));
}

TEST_CASE("xor of distinct vars is not one") {
	CHECK_FALSE(is_sbf_one(svar(1) ^ svar(2)));
}

} // TEST_SUITE BA operations on variables

// ============================================================================
TEST_SUITE("sbf — algebraic laws") {
// ============================================================================

TEST_CASE("commutativity of and") {
	auto a = svar(1), b = svar(2);
	CHECK(is_sbf_zero((a & b) ^ (b & a)));
}

TEST_CASE("commutativity of or") {
	auto a = svar(1), b = svar(2);
	CHECK(is_sbf_zero((a | b) ^ (b | a)));
}

TEST_CASE("commutativity of xor") {
	auto a = svar(1), b = svar(2);
	CHECK(is_sbf_zero((a ^ b) ^ (b ^ a)));
}

TEST_CASE("associativity of and") {
	auto a = svar(1), b = svar(2), c = svar(3);
	CHECK(is_sbf_zero(((a & b) & c) ^ (a & (b & c))));
}

TEST_CASE("associativity of or") {
	auto a = svar(1), b = svar(2), c = svar(3);
	CHECK(is_sbf_zero(((a | b) | c) ^ (a | (b | c))));
}

TEST_CASE("De Morgan: ~(a & b) = ~a | ~b") {
	auto a = svar(1), b = svar(2);
	CHECK(is_sbf_zero(~(a & b) ^ (~a | ~b)));
}

TEST_CASE("De Morgan: ~(a | b) = ~a & ~b") {
	auto a = svar(1), b = svar(2);
	CHECK(is_sbf_zero(~(a | b) ^ (~a & ~b)));
}

TEST_CASE("absorption: a & (a | b) = a") {
	auto a = svar(1), b = svar(2);
	CHECK(is_sbf_zero((a & (a | b)) ^ a));
}

TEST_CASE("absorption: a | (a & b) = a") {
	auto a = svar(1), b = svar(2);
	CHECK(is_sbf_zero((a | (a & b)) ^ a));
}

TEST_CASE("distributivity: a & (b | c) = (a & b) | (a & c)") {
	auto a = svar(1), b = svar(2), c = svar(3);
	CHECK(is_sbf_zero((a & (b | c)) ^ ((a & b) | (a & c))));
}

TEST_CASE("distributivity: a | (b & c) = (a | b) & (a | c)") {
	auto a = svar(1), b = svar(2), c = svar(3);
	CHECK(is_sbf_zero((a | (b & c)) ^ ((a | b) & (a | c))));
}

TEST_CASE("De Morgan three vars: ~(a & b & c) = ~a | ~b | ~c") {
	auto a = svar(1), b = svar(2), c = svar(3);
	CHECK(is_sbf_zero(~(a & b & c) ^ (~a | ~b | ~c)));
}

TEST_CASE("De Morgan three vars: ~(a | b | c) = ~a & ~b & ~c") {
	auto a = svar(1), b = svar(2), c = svar(3);
	CHECK(is_sbf_zero(~(a | b | c) ^ (~a & ~b & ~c)));
}

TEST_CASE("zero is identity for or") {
	auto a = svar(1) & svar(2);
	CHECK(is_sbf_zero((a | szero()) ^ a));
}

TEST_CASE("one is identity for and") {
	auto a = svar(1) & svar(2);
	CHECK(is_sbf_zero((a & sone()) ^ a));
}

TEST_CASE("zero absorbs in and") {
	auto a = svar(1) | svar(2);
	CHECK((a & szero()) == false);
}

TEST_CASE("one absorbs in or") {
	auto a = svar(1) & svar(2);
	CHECK((a | sone()) == true);
}

TEST_CASE("a ^ a = zero") {
	auto a = svar(1) | (svar(2) & svar(3));
	CHECK((a ^ a) == false);
}

TEST_CASE("a ^ zero = a") {
	auto a = svar(1) | svar(2);
	CHECK(is_sbf_zero((a ^ szero()) ^ a));
}

TEST_CASE("a ^ one = ~a") {
	auto a = svar(1) & svar(2);
	CHECK(is_sbf_zero((a ^ sone()) ^ ~a));
}

TEST_CASE("a ^ ~a = one") {
	auto a = svar(1) | svar(2);
	CHECK((a ^ ~a) == true);
}

TEST_CASE("complement of zero is one") {
	CHECK(~szero() == sone());
}

TEST_CASE("complement of one is zero") {
	CHECK(~sone() == szero());
}

TEST_CASE("boolean identity: a & (b | ~b) = a") {
	auto a = svar(1), b = svar(2);
	CHECK(is_sbf_zero((a & (b | ~b)) ^ a));
}

TEST_CASE("boolean identity: a | (b & ~b) = a") {
	auto a = svar(1), b = svar(2);
	CHECK(is_sbf_zero((a | (b & ~b)) ^ a));
}

TEST_CASE("four-variable absorption chain") {
	auto a = svar(1), b = svar(2), c = svar(3), d = svar(4);
	auto lhs = a & b & (a | c) & (b | d);
	auto rhs = a & b;
	CHECK(is_sbf_zero(lhs ^ rhs));
}

TEST_CASE("idempotency on complex expression") {
	auto x = (svar(1) | svar(2)) & (svar(2) | svar(3));
	CHECK(is_sbf_zero((x & x) ^ x));
	CHECK(is_sbf_zero((x | x) ^ x));
}

} // TEST_SUITE algebraic laws

// ============================================================================
TEST_SUITE("sbf — splitter") {
// ============================================================================

TEST_CASE("sbf_splitter_one is not zero") {
	init_bdd();
	CHECK(is_sbf_zero(sbf_splitter_one()) == false);
}

TEST_CASE("sbf_splitter on one with upper type is not zero") {
	init_bdd();
	auto s = sbf_splitter(sone(), splitter_type::upper);
	CHECK(is_sbf_zero(s) == false);
}

TEST_CASE("sbf_splitter on one with lower type is not zero") {
	init_bdd();
	auto s = sbf_splitter(sone(), splitter_type::lower);
	CHECK(is_sbf_zero(s) == false);
}

TEST_CASE("sbf_splitter on one with middle type is not zero") {
	init_bdd();
	auto s = sbf_splitter(sone(), splitter_type::middle);
	CHECK(is_sbf_zero(s) == false);
}

TEST_CASE("splitter upper: 3-clause disjunction removes last clause") {
	init_bdd();
	auto a1 = bdd_handle<Bool>::bit(true, 1);
	auto a2 = bdd_handle<Bool>::bit(true, 2);
	auto a3 = bdd_handle<Bool>::bit(true, 3);
	auto d1 = a1 | a2 | a3;
	CHECK(sbf_splitter(d1, splitter_type::upper) == (a1 | a2));
}

TEST_CASE("splitter upper: negative 3-clause disjunction removes last clause") {
	init_bdd();
	auto a1 = bdd_handle<Bool>::bit(false, 1);
	auto a2 = bdd_handle<Bool>::bit(false, 2);
	auto a3 = bdd_handle<Bool>::bit(false, 3);
	auto d1 = a1 | a2 | a3;
	CHECK(sbf_splitter(d1, splitter_type::upper) == (a1 | a2));
}

TEST_CASE("splitter upper: single DNF clause gets refined") {
	// by the atom x<k> of the least k that names no atom of the clause
	auto d1 = snamed("p") & snamed("q") & snamed("r");
	CHECK(sbf_splitter(d1, splitter_type::upper) == (d1 & snamed("x1")));
}

TEST_CASE("splitter result is not equal to original for multi-clause expression") {
	init_bdd();
	auto a1 = bdd_handle<Bool>::bit(true, 1);
	auto a2 = bdd_handle<Bool>::bit(true, 2);
	auto a3 = bdd_handle<Bool>::bit(true, 3);
	auto d1 = a1 | a2 | a3;
	auto s = sbf_splitter(d1, splitter_type::upper);
	CHECK(s != d1);
}

TEST_CASE("splitter result is contained in original (splitter <= original)") {
	init_bdd();
	auto a1 = bdd_handle<Bool>::bit(true, 1);
	auto a2 = bdd_handle<Bool>::bit(true, 2);
	auto a3 = bdd_handle<Bool>::bit(true, 3);
	auto d1 = a1 | a2 | a3;
	auto s = sbf_splitter(d1, splitter_type::upper);
	// s <= d1 iff s & ~d1 == 0
	CHECK(is_sbf_zero(s & ~d1));
}

TEST_CASE("sbf_splitter_one is the atom x1") {
	CHECK(sbf_splitter_one() == snamed("x1"));
	CHECK(sbf_splitter_one() == sbf_splitter(sone(), splitter_type::bad));
}

TEST_CASE("two-clause disjunction: splitter is a single clause") {
	init_bdd();
	auto a1 = bdd_handle<Bool>::bit(true, 1);
	auto a2 = bdd_handle<Bool>::bit(true, 2);
	auto d = a1 | a2;
	auto s = sbf_splitter(d, splitter_type::upper);
	CHECK(is_sbf_zero(s) == false);
	CHECK(is_sbf_zero(s & ~d) == true);
}

// The atom a splitter adds is named by the value's names: x<k> for the
// least k that names no atom of the value, whatever ids the names have.
TEST_CASE("the new atom skips the x names of the value") {
	auto x1 = snamed("x1"), x2 = snamed("x2"), x3 = snamed("x3");
	auto p = snamed("p");
	CHECK(sbf_fresh_split(p) == (p & x1));
	CHECK(sbf_fresh_split(x1 & ~p) == (x1 & ~p & x2));
	CHECK(sbf_fresh_split(x2 | x3) == ((x2 | x3) & x1));
	auto v = x1 | (x2 & x3);
	CHECK(sbf_fresh_split(v) == (v & snamed("x4")));
}

TEST_CASE("the new atom does not follow the order of the ids") {
	// x13 is seen before x12 here, so its id is the smaller one
	auto x13 = snamed("x13");
	auto x12 = snamed("x12");
	CHECK(sbf_fresh_split(x12 & ~x13) == (x12 & ~x13 & snamed("x1")));
}

TEST_CASE("every splitter type adds the named atom to a single clause") {
	auto c = snamed("p") & ~snamed("q");
	for (auto st : { splitter_type::lower, splitter_type::middle,
		splitter_type::upper, splitter_type::bad })
	{
		CHECK(sbf_splitter(c, st) == (c & snamed("x1")));
		CHECK(sbf_splitter(sone(), st) == snamed("x1"));
		CHECK(is_sbf_zero(sbf_splitter(szero(), st)));
	}
}

} // TEST_SUITE splitter

// ============================================================================
TEST_SUITE("sbf — normalize_sbf") {
// ============================================================================

TEST_CASE("normalize_sbf of zero is zero") {
	CHECK(normalize_sbf(szero()) == szero());
}

TEST_CASE("normalize_sbf of one is one") {
	CHECK(normalize_sbf(sone()) == sone());
}

TEST_CASE("normalize_sbf of variable is identity") {
	auto a = svar(1);
	CHECK(normalize_sbf(a) == a);
}

TEST_CASE("normalize_sbf of conjunction is identity") {
	auto a = svar(1) & svar(2);
	CHECK(normalize_sbf(a) == a);
}

TEST_CASE("normalize_sbf of disjunction is identity") {
	auto a = svar(1) | svar(2);
	CHECK(normalize_sbf(a) == a);
}

TEST_CASE("normalize_sbf of complement is identity") {
	auto a = ~svar(1);
	CHECK(normalize_sbf(a) == a);
}

TEST_CASE("normalize_sbf of complex expression is identity") {
	auto a = (svar(1) | svar(2)) & (~svar(3) | svar(4));
	CHECK(normalize_sbf(a) == a);
}

TEST_CASE("normalize_sbf of negated literal is identity") {
	auto a = sneg(2);
	CHECK(normalize_sbf(a) == a);
}

} // TEST_SUITE normalize_sbf

// ============================================================================
TEST_SUITE("sbf — parse_sbf") {
// ============================================================================

TEST_CASE("parse true constant") {
	auto r = spar("1");
	CHECK(is_sbf_one(r));
}

TEST_CASE("parse false constant") {
	auto r = spar("0");
	CHECK(is_sbf_zero(r));
}

TEST_CASE("parse negation of true") {
	CHECK(is_sbf_zero(spar("1'")));
}

TEST_CASE("parse negation of false") {
	CHECK(is_sbf_one(spar("0'")));
}

TEST_CASE("parse double negation of true") {
	CHECK(is_sbf_one(spar("1''")));
}

TEST_CASE("parse double negation of false") {
	CHECK(is_sbf_zero(spar("0''")));
}

TEST_CASE("parse triple negation of true") {
	CHECK(is_sbf_zero(spar("1'''")));
}

TEST_CASE("parse and of true and false") {
	CHECK(is_sbf_zero(spar("1 0")));
}

TEST_CASE("parse and of true and true") {
	CHECK(is_sbf_one(spar("1 1")));
}

TEST_CASE("parse or of false and false") {
	CHECK(is_sbf_zero(spar("0|0")));
}

TEST_CASE("parse or of false and true") {
	CHECK(is_sbf_one(spar("0|1")));
}

TEST_CASE("parse xor of true and true") {
	CHECK(is_sbf_zero(spar("1^1")));
}

TEST_CASE("parse xor of true and false") {
	CHECK(is_sbf_one(spar("1^0")));
}

TEST_CASE("parse xor via + syntax") {
	CHECK(is_sbf_zero(spar("1+1")));
	CHECK(is_sbf_one(spar("1+0")));
}

TEST_CASE("parse variable") {
	auto r = spar("p");
	CHECK(is_sbf_zero(r) == false);
	CHECK(is_sbf_one(r) == false);
}

TEST_CASE("parse negated variable") {
	auto p = spar("p");
	auto p_neg = spar("p'");
	CHECK(is_sbf_zero(p & p_neg));
}

TEST_CASE("parse variable and true") {
	auto p = spar("p");
	CHECK(spar("p 1") == p);
}

TEST_CASE("parse variable and false") {
	CHECK(is_sbf_zero(spar("p 0")));
}

TEST_CASE("parse variable or true") {
	CHECK(is_sbf_one(spar("p|1")));
}

TEST_CASE("parse variable or false") {
	auto p = spar("p");
	CHECK(spar("p|0") == p);
}

TEST_CASE("parse two distinct variables and") {
	auto pq = spar("p q");
	CHECK(is_sbf_zero(pq) == false);
	CHECK(is_sbf_one(pq) == false);
}

TEST_CASE("parse two distinct variables or") {
	auto por = spar("p|q");
	CHECK(is_sbf_zero(por) == false);
}

TEST_CASE("parse complement law through parser") {
	CHECK(is_sbf_one(spar("p|p'")));
}

TEST_CASE("parse and complement law through parser") {
	CHECK(is_sbf_zero(spar("p p'")));
}

TEST_CASE("parse variable xor with self") {
	CHECK(is_sbf_zero(spar("p^p")));
}

TEST_CASE("parse variable xor negation equals one") {
	CHECK(is_sbf_one(spar("p^p'")));
}

TEST_CASE("parse precedence: and over or") {
	// 1|0&0 should parse as 1|(0&0) = 1|0 = 1
	CHECK(is_sbf_one(spar("1|0&0")));
	CHECK(is_sbf_one(spar("1|(0&0)")));
	CHECK(is_sbf_zero(spar("(1|0)&0")));
}

TEST_CASE("parse De Morgan via parser: ~(p&q) == p'|q'") {
	auto lhs = spar("(p q)'");
	auto rhs = spar("p'|q'");
	CHECK(is_sbf_zero(lhs ^ rhs));
}

TEST_CASE("parse complex expression produces non-trivial result") {
	auto r = spar("z' | x b (1'^(a b) | 0+c | a) ^ d | d^e&1");
	CHECK(is_sbf_zero(r) == false);
	CHECK(is_sbf_one(r) == false);
}

TEST_CASE("parsed same-string results are equal") {
	CHECK(spar("p q | r'") == spar("p q | r'"));
}

TEST_CASE("parsed and constructed one are equal") {
	CHECK(spar("1") == sone());
}

TEST_CASE("parsed and constructed zero are equal") {
	CHECK(spar("0") == szero());
}

} // TEST_SUITE parse_sbf

// A conjunction of n distinct variables is a bdd n levels deep, and its
// conjunction with a later variable, its quantification and its DNF each walk
// every level; none may take a stack frame per level.
TEST_CASE("a conjunction of 200000 variables is walked without recursion") {
	const int_t n = 200000;
	// built from the last variable down, so each step adds one node on top
	sbf_ba chain = sone();
	for (int_t k = n; k >= 1; --k) chain = svar(k) & chain;
	// the new variable comes after every variable of the chain
	const sbf_ba longer = chain & svar(n + 1);
	CHECK(!is_sbf_zero(longer));
	CHECK(longer != chain);
	CHECK(is_sbf_zero(longer & sneg(n + 1)));
	CHECK(longer->ex(n + 1) == chain);
	CHECK(is_sbf_zero(longer->all(n + 1)));
	const auto clauses = longer->dnf();
	REQUIRE(clauses.size() == 1);
	CHECK(clauses.begin()->second.size() == static_cast<size_t>(n + 1));
}

// A conjunction of n distinct named variables, the earliest named first in the
// order of the BDD.
static sbf_ba snamed_chain(const std::string& prefix, int_t n) {
	std::vector<sbf_ba> vars;
	for (int_t k = 1; k <= n; ++k)
		vars.push_back(snamed((prefix + std::to_string(k)).c_str()));
	sbf_ba chain = sone();
	for (int_t k = n; k >= 1; --k) chain = vars[static_cast<size_t>(k - 1)] & chain;
	return chain;
}

// The constant a user reads and prints is a BDD as deep as it has variables:
// printing it counts its clauses and, past bdd_print_dnf_clauses, writes it in
// Shannon form, a parenthesis deeper per variable.
TEST_CASE("a constant of 200000 variables prints without recursion") {
	const int_t n = 200000;
	const sbf_ba chain = snamed_chain("dp", n);
	{
		// one clause: the names of its variables, sorted, then a count
		std::ostringstream os;
		os << chain;
		const std::string s = os.str();
		CHECK(std::count(s.begin(), s.end(), ' ') == n - 1);
		CHECK(s.find("dp1 ") == 0);
	}
	// below the chain, the parity of ten later variables, of 512 clauses
	sbf_ba parity = szero();
	for (int k = 0; k < 10; ++k)
		parity = parity ^ snamed(("dq" + std::to_string(k)).c_str());
	const sbf_ba f = chain & parity;
	CHECK(f->dnf_clauses(bdd_print_dnf_clauses + 1) > bdd_print_dnf_clauses);
	std::ostringstream os;
	os << f;
	const std::string s = os.str();
	CHECK(s.find("dp1 (") == 0);
	CHECK(s.find("...") == std::string::npos);
	CHECK(std::count(s.begin(), s.end(), '(')
		== std::count(s.begin(), s.end(), ')'));
	CHECK(std::count(s.begin(), s.end(), '(') >= n);
}

// (a1 ^ b1) & ... & (an ^ bn) has three nodes for each pair but the last, and
// its text writes the rest out twice at each of them: 2^(n-1) times in all.
TEST_CASE("a constant prints whole however long its text is") {
	const int n = 19;
	sbf_ba f = sone();
	for (int k = 1; k <= n; ++k) {
		const sbf_ba a = snamed(("pa" + std::to_string(k)).c_str());
		f = f & (a ^ snamed(("pb" + std::to_string(k)).c_str()));
	}
	std::ostringstream os;
	os << f;
	const std::string s = os.str();
	CHECK(s.find("...") == std::string::npos);
	CHECK(std::count(s.begin(), s.end(), '^') == 1 << (n - 1));
	CHECK(std::count(s.begin(), s.end(), '|') == (1 << (n - 1)) - 1);
	CHECK(std::count(s.begin(), s.end(), '(')
		== std::count(s.begin(), s.end(), ')'));
}

// The walk of a parse tree of sbf: a source nests as deep as it is long, and
// the walk of its tree must not take a stack frame per operand. The tree is
// built by hand, as the parser's shaped tree has it (a wrapper `sbf` node over
// the operator, whose operands are wrappers in turn).
TEST_CASE("sbf_eval_node reads a parse tree nested 200000 deep") {
	init_bdd();
	using P = sbf_parser;
	auto node = [](P::nonterminal nt, auto... children) {
		return P::tree::get(
			P::pnode(P::instance().literal(nt), { 0, 0 }),
			children...);
	};
	auto wrap = [&](tref op) { return node(P::sbf, op); };
	const size_t deep = 200000;
	// the first of the cases: a negation, a conjunction with one on the
	// right, a disjunction with zero on the left, an exclusive disjunction
	// with one on the right; value is what the tree evaluates to
	tref f = wrap(node(P::zero));
	bool value = false;
	for (size_t i = 0; i != deep; ++i) switch (i % 4) {
		case 0:
			f = wrap(node(P::negation, f));
			value = !value;
			break;
		case 1:
			f = wrap(node(P::conjunction, f, wrap(node(P::one))));
			break;
		case 2:
			f = wrap(node(P::disjunction, wrap(node(P::zero)), f));
			break;
		default:
			f = wrap(node(P::exclusive_disjunction, f,
				wrap(node(P::one))));
			value = !value;
			break;
	}
	auto r = sbf_eval_node(P::tree::traverser(f));
	REQUIRE(r.has_value());
	CHECK(r.value() == (value ? sone() : szero()));
	// the same operators over named variables, short enough to read: the
	// walk visits the operands in the order of the text
	CHECK(spar("(a & b | c') ^ d") == ((snamed("a") & snamed("b")
		| ~snamed("c")) ^ snamed("d")));
}

// The control: the same walks over a short chain keep their answers.
TEST_CASE("a conjunction of three variables keeps its quantifications") {
	const sbf_ba chain = svar(1) & svar(2) & svar(3);
	const sbf_ba longer = chain & svar(4);
	CHECK(!is_sbf_zero(longer));
	CHECK(is_sbf_zero(longer & sneg(4)));
	CHECK(longer->ex(4) == chain);
	CHECK(is_sbf_zero(longer->all(4)));
	CHECK(longer->ex(2) == (svar(1) & svar(3) & svar(4)));
	const auto clauses = longer->dnf();
	REQUIRE(clauses.size() == 1);
	CHECK(clauses.begin()->second.size() == 4);
}
