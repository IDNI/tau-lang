// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Comprehensive tests for qlt — the dense linear order (Q, <).
// Covers: qlt_rational arithmetic/parsing, interval helpers (piece_empty,
// overlap, adjacent, merge), BA operations (|, &, ~, ^), normalisation,
// splitter, is_zero/is_one, and to_string.
// Parser and LTL integration are tested separately in test_qlt_grammar.cpp
// and test_qlt_oracle.cpp.

#include "test_init.h"
#include "boolean_algebras/qlt/qlt.h"

using namespace idni::tau_lang;

// ─── helpers ──────────────────────────────────────────────────────────────────

static qlt make_interval(
	qlt_rational lo, qlt_bound lo_b,
	qlt_rational hi, qlt_bound hi_b)
{
	qlt_piece p;
	p.lo = qlt_endpoint{lo, lo_b};
	p.hi = qlt_endpoint{hi, hi_b};
	return qlt{{p}};
}

static qlt oo(long long a, long long b) { // (a, b)
	return make_interval(
		qlt_rational(a, 1), qlt_bound::OPEN,
		qlt_rational(b, 1), qlt_bound::OPEN);
}
static qlt cc(long long a, long long b) { // [a, b]
	return make_interval(
		qlt_rational(a, 1), qlt_bound::CLOSED,
		qlt_rational(b, 1), qlt_bound::CLOSED);
}
static qlt co(long long a, long long b) { // [a, b)
	return make_interval(
		qlt_rational(a, 1), qlt_bound::CLOSED,
		qlt_rational(b, 1), qlt_bound::OPEN);
}
static qlt oc(long long a, long long b) { // (a, b]
	return make_interval(
		qlt_rational(a, 1), qlt_bound::OPEN,
		qlt_rational(b, 1), qlt_bound::CLOSED);
}
static qlt neg_inf_open(long long b) { // (-inf, b)
	return make_interval(
		qlt_rational::make_neg_inf(), qlt_bound::OPEN,
		qlt_rational(b, 1),           qlt_bound::OPEN);
}
static qlt open_pos_inf(long long a) { // (a, +inf)
	return make_interval(
		qlt_rational(a, 1),            qlt_bound::OPEN,
		qlt_rational::make_pos_inf(),  qlt_bound::OPEN);
}
static qlt closed_pos_inf(long long a) { // [a, +inf)
	return make_interval(
		qlt_rational(a, 1),            qlt_bound::CLOSED,
		qlt_rational::make_pos_inf(),  qlt_bound::OPEN);
}
static qlt sym_singleton(const std::string& name) { // {c} = [c, c]
	return make_interval(
		qlt_rational::make_sym(name), qlt_bound::CLOSED,
		qlt_rational::make_sym(name), qlt_bound::CLOSED);
}

// ─── qlt_rational ─────────────────────────────────────────────────────────────

TEST_SUITE("qlt_rational — construction and properties") {

TEST_CASE("default is 0/1") {
	qlt_rational r;
	CHECK(r.p == 0);
	CHECK(r.q == 1);
	CHECK(r.is_finite());
}

TEST_CASE("integer construction") {
	qlt_rational r(7, 1);
	CHECK(r.p == 7);
	CHECK(r.q == 1);
	CHECK(r.is_finite());
}

TEST_CASE("fraction normalisation: 2/4 → 1/2") {
	qlt_rational r(2, 4);
	CHECK(r.p == 1);
	CHECK(r.q == 2);
}

TEST_CASE("fraction normalisation: -6/9 → -2/3") {
	qlt_rational r(-6, 9);
	CHECK(r.p == -2);
	CHECK(r.q == 3);
}

TEST_CASE("negative denominator flips sign: 3/-4 → -3/4") {
	qlt_rational r(3, -4);
	CHECK(r.p == -3);
	CHECK(r.q == 4);
}

TEST_CASE("zero is 0/1 after normalisation") {
	qlt_rational r(0, 5);
	CHECK(r.p == 0);
	CHECK(r.q == 1);
}

TEST_CASE("pos_inf factory") {
	auto r = qlt_rational::make_pos_inf();
	CHECK(r.is_pos_inf());
	CHECK(!r.is_neg_inf());
	CHECK(!r.is_finite());
	CHECK(!r.is_sym());
}

TEST_CASE("neg_inf factory") {
	auto r = qlt_rational::make_neg_inf();
	CHECK(r.is_neg_inf());
	CHECK(!r.is_pos_inf());
	CHECK(!r.is_finite());
}

TEST_CASE("sym factory") {
	auto r = qlt_rational::make_sym("alpha");
	CHECK(r.is_sym());
	CHECK(r.sym == "alpha");
	CHECK(!r.is_finite());
	CHECK(!r.is_pos_inf());
	CHECK(!r.is_neg_inf());
}

TEST_CASE("equality of equal fractions") {
	CHECK(qlt_rational(1, 2) == qlt_rational(2, 4));
}

TEST_CASE("inequality of different fractions") {
	CHECK(qlt_rational(1, 3) != qlt_rational(1, 4));
}

TEST_CASE("pos_inf equals pos_inf") {
	CHECK(qlt_rational::make_pos_inf() == qlt_rational::make_pos_inf());
}

TEST_CASE("neg_inf equals neg_inf") {
	CHECK(qlt_rational::make_neg_inf() == qlt_rational::make_neg_inf());
}

TEST_CASE("pos_inf != neg_inf") {
	CHECK(qlt_rational::make_pos_inf() != qlt_rational::make_neg_inf());
}

TEST_CASE("sym equality by name") {
	CHECK(qlt_rational::make_sym("a") == qlt_rational::make_sym("a"));
	CHECK(qlt_rational::make_sym("a") != qlt_rational::make_sym("b"));
}

TEST_CASE("ordering: -inf < 0") {
	CHECK(qlt_rational::make_neg_inf() < qlt_rational(0, 1));
}

TEST_CASE("ordering: 0 < +inf") {
	CHECK(qlt_rational(0, 1) < qlt_rational::make_pos_inf());
}

TEST_CASE("ordering: -inf < +inf") {
	CHECK(qlt_rational::make_neg_inf() < qlt_rational::make_pos_inf());
}

TEST_CASE("ordering: 1/3 < 1/2") {
	CHECK(qlt_rational(1, 3) < qlt_rational(1, 2));
}

TEST_CASE("ordering: -1 < 0 < 1") {
	CHECK(qlt_rational(-1, 1) < qlt_rational(0, 1));
	CHECK(qlt_rational(0, 1)  < qlt_rational(1, 1));
}

TEST_CASE("ordering: sym > +inf") {
	CHECK(qlt_rational::make_pos_inf() < qlt_rational::make_sym("x"));
}

TEST_CASE("ordering: sym lex order") {
	CHECK(qlt_rational::make_sym("a") < qlt_rational::make_sym("b"));
	CHECK(!(qlt_rational::make_sym("b") < qlt_rational::make_sym("a")));
}

TEST_CASE("ordering: reflexive <=") {
	qlt_rational r(3, 7);
	CHECK(r <= r);
	CHECK(r >= r);
}

TEST_CASE("midpoint of 0 and 1 is 1/2") {
	qlt_rational a(0, 1), b(1, 1);
	auto m = a.midpoint(b);
	CHECK(m == qlt_rational(1, 2));
}

TEST_CASE("midpoint of -1 and 1 is 0") {
	qlt_rational a(-1, 1), b(1, 1);
	auto m = a.midpoint(b);
	CHECK(m == qlt_rational(0, 1));
}

TEST_CASE("midpoint of 1/3 and 2/3 is 1/2") {
	qlt_rational a(1, 3), b(2, 3);
	auto m = a.midpoint(b);
	CHECK(m == qlt_rational(1, 2));
}

TEST_CASE("midpoint: exact where the denominator passes long long") {
	constexpr long long max = std::numeric_limits<long long>::max();
	constexpr long long min = std::numeric_limits<long long>::min();
	// (1/a + 1/b) / 2 = (a + b) / 2ab, with ab past long long
	CHECK(qlt_rational(1, 4000000009).midpoint(qlt_rational(1, 4000000007))
		== qlt_rational(4000000008, big_int(4000000009) * 4000000007));
	CHECK(qlt_rational(1, 4000000009).midpoint(qlt_rational(1, 4000000007))
		.to_string() == "4000000008/16000000064000000063");
	CHECK(qlt_rational(min, 1).midpoint(qlt_rational(max, 1))
		== qlt_rational(-1, 2));
}

TEST_CASE("simplest_between: an integer of the gap, the nearest to 0") {
	auto s = [](qlt_rational a, qlt_rational b) { return a.simplest_between(b); };
	CHECK(*s({ 0, 1 }, { 5, 1 }) == qlt_rational(1, 1));
	CHECK(*s({ -7, 2 }, { 9, 2 }) == qlt_rational(0, 1));
	CHECK(*s({ -9, 2 }, { -3, 2 }) == qlt_rational(-2, 1));
	CHECK(*s({ 4, 1 }, { 6, 1 }) == qlt_rational(5, 1));
	CHECK(*s({ -6, 1 }, { -4, 1 }) == qlt_rational(-5, 1));
}

TEST_CASE("simplest_between: the least denominator when no integer lies there") {
	auto s = [](qlt_rational a, qlt_rational b) { return a.simplest_between(b); };
	CHECK(*s({ 0, 1 }, { 1, 1 }) == qlt_rational(1, 2));
	CHECK(*s({ 1, 2 }, { 1, 1 }) == qlt_rational(2, 3));
	CHECK(*s({ 1, 3 }, { 2, 3 }) == qlt_rational(1, 2));
	CHECK(*s({ 9, 2 }, { 5, 1 }) == qlt_rational(14, 3));
	CHECK(*s({ 3, 10 }, { 1, 3 }) == qlt_rational(4, 13));
	CHECK(*s({ -2, 3 }, { -1, 2 }) == qlt_rational(-3, 5));
	CHECK(*s({ -1, 1 }, { -1, 2 }) == qlt_rational(-2, 3));
}

TEST_CASE("simplest_between: nothing between equal or reversed ends") {
	CHECK_FALSE(qlt_rational(1, 2).simplest_between(qlt_rational(1, 2)));
	CHECK_FALSE(qlt_rational(1, 1).simplest_between(qlt_rational(0, 1)));
	CHECK_FALSE(qlt_rational(0, 1).simplest_between(
		qlt_rational::make_pos_inf()));
}

TEST_CASE("simplest_between: it lies inside, and no smaller denominator does") {
	// every gap between fractions of denominator up to 12 in [-2, 2]
	std::vector<qlt_rational> pts;
	for (long long q = 1; q <= 12; ++q)
		for (long long p = -2 * q; p <= 2 * q; ++p)
			pts.emplace_back(p, q);
	for (const auto& a : pts) for (const auto& b : pts) {
		if (!(a < b)) continue;
		auto m = a.simplest_between(b);
		REQUIRE(m);
		CHECK(a < *m);
		CHECK(*m < b);
		for (long long q = 1; big_int(q) < m->q; ++q)
			for (long long p = -2 * q; p <= 2 * q; ++p) {
				const qlt_rational r(p, q);
				CHECK_FALSE((a < r && r < b));
			}
	}
}

TEST_CASE("simplest_between: a gap narrowed a thousand times stays small") {
	const qlt_rational hi(5, 1);
	qlt_rational lo(0, 1);
	for (int i = 0; i < 1000; ++i) {
		auto m = lo.simplest_between(hi);
		REQUIRE(m);
		CHECK(lo < *m);
		CHECK(*m < hi);
		lo = *m;
	}
	CHECK(lo.q <= 1000);
}

TEST_CASE("simplest_between: past long long, exactly") {
	const qlt_rational a(1, 4000000009), b(1, 4000000007);
	CHECK(*a.simplest_between(b) == qlt_rational(1, 4000000008));
	// neighbours whose mediant, the simplest fraction between them, has
	// the denominator 2^63 + 1
	const qlt_rational c(1, 4611686018427387905LL), d(1, 4611686018427387904LL);
	auto m = c.simplest_between(d);
	REQUIRE(m);
	CHECK(m->to_string() == "2/9223372036854775809");
}

TEST_CASE("simplest_between: a deep continued fraction is fast") {
	// consecutive ratios of Fibonacci numbers of about 300 digits: the
	// gap's continued fraction has some 1400 partial quotients
	big_int f0 = 0, f1 = 1;
	for (int i = 0; i < 1440; ++i) { big_int t = f0 + f1; f0 = f1; f1 = t; }
	big_int f2 = f0 + f1;
	const qlt_rational a(f0, f1), b(f1, f2);
	const qlt_rational& lo = a < b ? a : b;
	const qlt_rational& hi = a < b ? b : a;
	auto m = lo.simplest_between(hi);
	REQUIRE(m);
	CHECK(lo < *m);
	CHECK(*m < hi);
}

TEST_CASE("add: 1/3 + 1/6 = 1/2") {
	qlt_rational a(1, 3), b(1, 6);
	auto s = a.add(b);
	CHECK(s == qlt_rational(1, 2));
}

TEST_CASE("add: exact past long long") {
	constexpr long long max = std::numeric_limits<long long>::max();
	constexpr long long min = std::numeric_limits<long long>::min();
	CHECK(qlt_rational(max, 1).add(qlt_rational(1, 1)).to_string()
		== "9223372036854775808");
	CHECK(qlt_rational(min, 1).add(qlt_rational(-1, 1)).to_string()
		== "-9223372036854775809");
	CHECK(qlt_rational(max, 1).add(qlt_rational(-1, 1))
		== qlt_rational(max - 1, 1));
	CHECK(qlt_rational(1, max).add(qlt_rational(1, max))
		== qlt_rational(2, max));
	// a value past long long and back
	CHECK(qlt_rational(max, 1).add(qlt_rational(max, 1))
		.add(qlt_rational(-max, 1)) == qlt_rational(max, 1));
}

// Halving toward 2 from above, as a strategy that keeps a value strictly
// decreasing and above 2 does: past step 62 the denominator passes long long.
TEST_CASE("midpoint: a long chain of halvings stays exact and ordered") {
	const qlt_rational two(2, 1);
	qlt_rational x(3, 1);
	for (int k = 1; k <= 200; ++k) {
		const qlt_rational y = two.midpoint(x);
		CHECK(two < y);
		CHECK(y < x);
		x = y;
	}
	// 2 + 1/2^200
	CHECK(x == two.add(qlt_rational(1, big_int::pow(2, 200))));
}

TEST_CASE("to_string: integer") {
	CHECK(qlt_rational(5, 1).to_string() == "5");
}

TEST_CASE("to_string: negative integer") {
	CHECK(qlt_rational(-3, 1).to_string() == "-3");
}

TEST_CASE("to_string: fraction") {
	CHECK(qlt_rational(1, 3).to_string() == "1/3");
}

TEST_CASE("to_string: +inf") {
	CHECK(qlt_rational::make_pos_inf().to_string() == "+inf");
}

TEST_CASE("to_string: -inf") {
	CHECK(qlt_rational::make_neg_inf().to_string() == "-inf");
}

TEST_CASE("to_string: sym") {
	CHECK(qlt_rational::make_sym("c").to_string() == "c");
}

TEST_CASE("parse: integer zero") {
	qlt_rational r;
	CHECK(qlt_rational::parse("0", r));
	CHECK(r == qlt_rational(0, 1));
}

TEST_CASE("parse: positive integer") {
	qlt_rational r;
	CHECK(qlt_rational::parse("42", r));
	CHECK(r == qlt_rational(42, 1));
}

TEST_CASE("parse: negative integer") {
	qlt_rational r;
	CHECK(qlt_rational::parse("-7", r));
	CHECK(r == qlt_rational(-7, 1));
}

TEST_CASE("parse: fraction 3/5") {
	qlt_rational r;
	CHECK(qlt_rational::parse("3/5", r));
	CHECK(r == qlt_rational(3, 5));
}

TEST_CASE("parse: decimal 0.5") {
	qlt_rational r;
	CHECK(qlt_rational::parse("0.5", r));
	CHECK(r == qlt_rational(1, 2));
}

TEST_CASE("parse: decimal 1.25") {
	qlt_rational r;
	CHECK(qlt_rational::parse("1.25", r));
	CHECK(r == qlt_rational(5, 4));
}

TEST_CASE("parse: +inf") {
	qlt_rational r;
	CHECK(qlt_rational::parse("+inf", r));
	CHECK(r.is_pos_inf());
}

TEST_CASE("parse: -inf") {
	qlt_rational r;
	CHECK(qlt_rational::parse("-inf", r));
	CHECK(r.is_neg_inf());
}

TEST_CASE("parse: bare inf") {
	qlt_rational r;
	CHECK(qlt_rational::parse("inf", r));
	CHECK(r.is_pos_inf());
}

TEST_CASE("parse: identifier → sym") {
	qlt_rational r;
	CHECK(qlt_rational::parse("myconst", r));
	CHECK(r.is_sym());
	CHECK(r.sym == "myconst");
}

TEST_CASE("parse: identifier with underscore") {
	qlt_rational r;
	CHECK(qlt_rational::parse("x_1", r));
	CHECK(r.is_sym());
}

TEST_CASE("parse: whitespace stripped") {
	qlt_rational r;
	CHECK(qlt_rational::parse("  3 ", r));
	CHECK(r == qlt_rational(3, 1));
}

TEST_CASE("parse: invalid string returns false") {
	qlt_rational r;
	CHECK(!qlt_rational::parse("3.1.4", r));
}

TEST_CASE("parse: a decimal past long long is exact") {
	qlt_rational r;
	CHECK(qlt_rational::parse("9223372036854775807.5", r));
	CHECK(r.to_string() == "18446744073709551615/2");
	CHECK(qlt_rational::parse("-9223372036854775807.5", r));
	CHECK(r.to_string() == "-18446744073709551615/2");
	CHECK(qlt_rational::parse("9223372036854775808.", r));
	CHECK(r.to_string() == "9223372036854775808");
	CHECK(qlt_rational::parse("-9223372036854775808.1", r));
	CHECK(r.to_string() == "-92233720368547758081/10");
	CHECK(qlt_rational::parse("0.000000000000000000000000000001", r));
	CHECK(r.to_string() == "1/1000000000000000000000000000000");
	CHECK(qlt_rational::parse("123456789012345678901234567890/11", r));
	CHECK(r.to_string() == "123456789012345678901234567890/11");
	CHECK(qlt_rational::parse("1e30", r));
	CHECK(r.to_string() == "1000000000000000000000000000000");
	CHECK(qlt_rational::parse("-2.5e-20", r));
	CHECK(r.to_string() == "-1/40000000000000000000");
	// a fraction of two decimals
	CHECK(qlt_rational::parse("1e20/3e-5", r));
	CHECK(r.to_string() == "10000000000000000000000000/3");
}

TEST_CASE("parse: an exponent has any size") {
	qlt_rational r;
	CHECK(qlt_rational::parse("1e10001", r));
	CHECK(r.to_string() == "1" + std::string(10001, '0'));
	CHECK(qlt_rational::parse("1e-10001", r));
	CHECK(r.to_string() == "1/1" + std::string(10001, '0'));
	CHECK(qlt_rational::parse("0e99999999999999999999", r));
	CHECK(r == qlt_rational(0, 1));
	CHECK(!qlt_rational::parse("1e99999999999999999999x", r));
	// no memory holds these digits
	CHECK_THROWS_AS(qlt_rational::parse("1e99999999999999999999", r),
		std::bad_alloc);
}

TEST_CASE("parse: a decimal at the ends of long long") {
	constexpr long long max = std::numeric_limits<long long>::max();
	constexpr long long min = std::numeric_limits<long long>::min();
	qlt_rational r;
	CHECK(qlt_rational::parse("9223372036854775807.0", r));
	CHECK(r == qlt_rational(max, 1));
	CHECK(qlt_rational::parse("-9223372036854775808.", r));
	CHECK(r == qlt_rational(min, 1));
	// The unreduced numerator 2^63 does not fit; 2^62/5 does.
	CHECK(qlt_rational::parse("922337203685477580.8", r));
	CHECK(r == qlt_rational(max / 2 + 1, 5));
}

// qint reads its endpoints with the same exact reader.
TEST_CASE("parse: an exponent and a decimal side of a fraction") {
	qlt_rational r;
	CHECK(qlt_rational::parse("2e-3", r));
	CHECK(r == qlt_rational(1, 500));
	CHECK(qlt_rational::parse("+1.25E+2", r));
	CHECK(r == qlt_rational(125, 1));
	CHECK(qlt_rational::parse("0.5/3", r));
	CHECK(r == qlt_rational(1, 6));
	CHECK(qlt_rational::parse("1 / 2", r));
	CHECK(r == qlt_rational(1, 2));
}

TEST_CASE("parse: a fraction needs a positive denominator") {
	qlt_rational r;
	CHECK(!qlt_rational::parse("3/-4", r));
	CHECK(!qlt_rational::parse("3/0", r));
	CHECK(qlt_rational::parse("-3/4", r));
	CHECK(r == qlt_rational(-3, 4));
}

} // TEST_SUITE qlt_rational

// ─── piece helpers ────────────────────────────────────────────────────────────

TEST_SUITE("qlt piece helpers") {

TEST_CASE("qlt_piece_empty: open singleton (1,1) is empty") {
	qlt_piece p;
	p.lo = qlt_endpoint{qlt_rational(1, 1), qlt_bound::OPEN};
	p.hi = qlt_endpoint{qlt_rational(1, 1), qlt_bound::OPEN};
	CHECK(qlt_piece_empty(p));
}

TEST_CASE("qlt_piece_empty: half-open [1,1) is empty") {
	qlt_piece p;
	p.lo = qlt_endpoint{qlt_rational(1, 1), qlt_bound::CLOSED};
	p.hi = qlt_endpoint{qlt_rational(1, 1), qlt_bound::OPEN};
	CHECK(qlt_piece_empty(p));
}

TEST_CASE("qlt_piece_empty: closed singleton [1,1] is non-empty") {
	qlt_piece p;
	p.lo = qlt_endpoint{qlt_rational(1, 1), qlt_bound::CLOSED};
	p.hi = qlt_endpoint{qlt_rational(1, 1), qlt_bound::CLOSED};
	CHECK(!qlt_piece_empty(p));
}

TEST_CASE("qlt_piece_empty: inverted interval lo > hi is empty") {
	qlt_piece p;
	p.lo = qlt_endpoint{qlt_rational(2, 1), qlt_bound::OPEN};
	p.hi = qlt_endpoint{qlt_rational(1, 1), qlt_bound::OPEN};
	CHECK(qlt_piece_empty(p));
}

TEST_CASE("qlt_piece_empty: open interval (0,1) is non-empty") {
	qlt_piece p;
	p.lo = qlt_endpoint{qlt_rational(0, 1), qlt_bound::OPEN};
	p.hi = qlt_endpoint{qlt_rational(1, 1), qlt_bound::OPEN};
	CHECK(!qlt_piece_empty(p));
}

TEST_CASE("qlt_piece_empty: symbolic closed singleton [c,c] is non-empty") {
	qlt_piece p;
	p.lo = qlt_endpoint{qlt_rational::make_sym("c"), qlt_bound::CLOSED};
	p.hi = qlt_endpoint{qlt_rational::make_sym("c"), qlt_bound::CLOSED};
	CHECK(!qlt_piece_empty(p));
}

TEST_CASE("qlt_piece_empty: symbolic open singleton (c,c) is empty") {
	qlt_piece p;
	p.lo = qlt_endpoint{qlt_rational::make_sym("c"), qlt_bound::OPEN};
	p.hi = qlt_endpoint{qlt_rational::make_sym("c"), qlt_bound::OPEN};
	CHECK(qlt_piece_empty(p));
}

TEST_CASE("qlt_pieces_overlap: (0,2) and (1,3) overlap") {
	qlt_piece a, b;
	a.lo = {qlt_rational(0,1), qlt_bound::OPEN};
	a.hi = {qlt_rational(2,1), qlt_bound::OPEN};
	b.lo = {qlt_rational(1,1), qlt_bound::OPEN};
	b.hi = {qlt_rational(3,1), qlt_bound::OPEN};
	CHECK(qlt_pieces_overlap(a, b));
}

TEST_CASE("qlt_pieces_overlap: (0,1) and (2,3) do not overlap") {
	qlt_piece a, b;
	a.lo = {qlt_rational(0,1), qlt_bound::OPEN};
	a.hi = {qlt_rational(1,1), qlt_bound::OPEN};
	b.lo = {qlt_rational(2,1), qlt_bound::OPEN};
	b.hi = {qlt_rational(3,1), qlt_bound::OPEN};
	CHECK(!qlt_pieces_overlap(a, b));
}

TEST_CASE("qlt_pieces_overlap: touching open ends (0,1) and (1,2) do not overlap") {
	qlt_piece a, b;
	a.lo = {qlt_rational(0,1), qlt_bound::OPEN};
	a.hi = {qlt_rational(1,1), qlt_bound::OPEN};
	b.lo = {qlt_rational(1,1), qlt_bound::OPEN};
	b.hi = {qlt_rational(2,1), qlt_bound::OPEN};
	CHECK(!qlt_pieces_overlap(a, b));
}

TEST_CASE("qlt_pieces_overlap: [0,1] and [1,2] overlap at 1") {
	qlt_piece a, b;
	a.lo = {qlt_rational(0,1), qlt_bound::CLOSED};
	a.hi = {qlt_rational(1,1), qlt_bound::CLOSED};
	b.lo = {qlt_rational(1,1), qlt_bound::CLOSED};
	b.hi = {qlt_rational(2,1), qlt_bound::CLOSED};
	CHECK(qlt_pieces_overlap(a, b));
}

TEST_CASE("qlt_pieces_adjacent: (0,1) and [1,2) are adjacent") {
	qlt_piece a, b;
	a.lo = {qlt_rational(0,1), qlt_bound::OPEN};
	a.hi = {qlt_rational(1,1), qlt_bound::OPEN};
	b.lo = {qlt_rational(1,1), qlt_bound::CLOSED};
	b.hi = {qlt_rational(2,1), qlt_bound::OPEN};
	CHECK(qlt_pieces_adjacent(a, b));
}

TEST_CASE("qlt_pieces_adjacent: (0,1) and (2,3) are not adjacent") {
	qlt_piece a, b;
	a.lo = {qlt_rational(0,1), qlt_bound::OPEN};
	a.hi = {qlt_rational(1,1), qlt_bound::OPEN};
	b.lo = {qlt_rational(2,1), qlt_bound::OPEN};
	b.hi = {qlt_rational(3,1), qlt_bound::OPEN};
	CHECK(!qlt_pieces_adjacent(a, b));
}

TEST_CASE("qlt_merge: merge (0,1) and (1/2,2) → (0,2)") {
	qlt_piece a, b;
	a.lo = {qlt_rational(0,1), qlt_bound::OPEN};
	a.hi = {qlt_rational(1,1), qlt_bound::OPEN};
	b.lo = {qlt_rational(1,2), qlt_bound::OPEN};
	b.hi = {qlt_rational(2,1), qlt_bound::OPEN};
	auto m = qlt_merge(a, b);
	CHECK(m.lo.val == qlt_rational(0, 1));
	CHECK(m.hi.val == qlt_rational(2, 1));
	CHECK(m.lo.bound == qlt_bound::OPEN);
	CHECK(m.hi.bound == qlt_bound::OPEN);
}

TEST_CASE("qlt_merge: merge [0,1] and [1,2] → [0,2]") {
	qlt_piece a, b;
	a.lo = {qlt_rational(0,1), qlt_bound::CLOSED};
	a.hi = {qlt_rational(1,1), qlt_bound::CLOSED};
	b.lo = {qlt_rational(1,1), qlt_bound::CLOSED};
	b.hi = {qlt_rational(2,1), qlt_bound::CLOSED};
	auto m = qlt_merge(a, b);
	CHECK(m.lo.val == qlt_rational(0, 1));
	CHECK(m.hi.val == qlt_rational(2, 1));
	CHECK(m.lo.bound == qlt_bound::CLOSED);
	CHECK(m.hi.bound == qlt_bound::CLOSED);
}

} // TEST_SUITE piece helpers

// ─── basic construction ───────────────────────────────────────────────────────

TEST_SUITE("qlt — basic construction") {

TEST_CASE("bottom is empty") {
	auto bot = qlt::bottom();
	CHECK(bot.is_empty());
	CHECK(!bot.is_full());
	CHECK(bot == false);
	CHECK(bot != true);
}

TEST_CASE("top is full") {
	auto top = qlt::top();
	CHECK(top.is_full());
	CHECK(!top.is_empty());
	CHECK(top == true);
	CHECK(top != false);
}

TEST_CASE("bottom to_string is 'bot'") {
	CHECK(qlt::bottom().to_string() == "bot");
}

TEST_CASE("top to_string is 'top'") {
	CHECK(qlt::top().to_string() == "top");
}

TEST_CASE("bottom != top") {
	CHECK(qlt::bottom() != qlt::top());
}

TEST_CASE("single open interval (0,1) is neither empty nor full") {
	auto a = oo(0, 1);
	CHECK(!a.is_empty());
	CHECK(!a.is_full());
	CHECK(a.pieces.size() == 1);
}

TEST_CASE("single closed interval [0,1] is non-empty") {
	auto a = cc(0, 1);
	CHECK(!a.is_empty());
	CHECK(a.pieces.size() == 1);
	CHECK(a.pieces[0].lo.bound == qlt_bound::CLOSED);
	CHECK(a.pieces[0].hi.bound == qlt_bound::CLOSED);
}

TEST_CASE("singleton [2,2] has one piece") {
	auto a = cc(2, 2);
	CHECK(a.pieces.size() == 1);
	CHECK(a.pieces[0].lo.val == qlt_rational(2, 1));
	CHECK(a.pieces[0].hi.val == qlt_rational(2, 1));
}

TEST_CASE("equality of identical intervals") {
	CHECK(oo(0, 1) == oo(0, 1));
	CHECK(co(0, 1) == co(0, 1));
	CHECK(cc(0, 1) == cc(0, 1));
}

TEST_CASE("inequality of different bound types at same endpoints") {
	CHECK(oo(0, 1) != co(0, 1));
	CHECK(oo(0, 1) != oc(0, 1));
	CHECK(oo(0, 1) != cc(0, 1));
}

TEST_CASE("operator< provides strict total order") {
	auto a = oo(0, 1);
	auto b = oo(0, 2);
	bool a_lt_b = (a < b);
	bool b_lt_a = (b < a);
	CHECK((a_lt_b || b_lt_a)); // at least one of the two must hold
	CHECK(!(a < a));
}

TEST_CASE("operator< orders by piece count, then endpoint values and bounds") {
	const qlt two = oo(0, 1) | oo(2, 3);
	REQUIRE(two.pieces.size() == 2);
	CHECK(oo(0, 1) < two);
	CHECK(!(two < oo(0, 1)));
	CHECK(oo(0, 5) < oo(1, 5));
	CHECK(!(oo(1, 5) < oo(0, 5)));
	CHECK(oo(0, 5) < co(0, 5));
	CHECK(!(co(0, 5) < oo(0, 5)));
	CHECK(oo(0, 5) < oc(0, 5));
	CHECK(!(oc(0, 5) < oo(0, 5)));
}

TEST_CASE("operator<=> yields equal for identical qlt") {
	auto a = co(0, 1);
	CHECK((a <=> a) == std::strong_ordering::equal);
}

TEST_CASE("operator<=> yields less/greater for distinct qlt") {
	auto a = oo(0, 1);
	auto b = oo(0, 2);
	if (a < b) CHECK((a <=> b) == std::strong_ordering::less);
	else       CHECK((b <=> a) == std::strong_ordering::less);
}

TEST_CASE("to_string: open interval (0, 1)") {
	auto a = oo(0, 1);
	CHECK(a.to_string() == "(0, 1)");
}

TEST_CASE("to_string: closed interval [0, 1]") {
	auto a = cc(0, 1);
	CHECK(a.to_string() == "[0, 1]");
}

TEST_CASE("to_string: half-open [0, 1)") {
	auto a = co(0, 1);
	CHECK(a.to_string() == "[0, 1)");
}

TEST_CASE("to_string: singleton [3, 3] displays as '3'") {
	auto a = cc(3, 3);
	CHECK(a.to_string() == "3");
}

TEST_CASE("to_string: fraction singleton [1/2, 1/2] displays as '1/2'") {
	auto a = make_interval(
		qlt_rational(1, 2), qlt_bound::CLOSED,
		qlt_rational(1, 2), qlt_bound::CLOSED);
	CHECK(a.to_string() == "1/2");
}

} // TEST_SUITE basic construction

// ─── BA operations ────────────────────────────────────────────────────────────

TEST_SUITE("qlt — BA operations") {

TEST_CASE("union with bot is identity") {
	auto a = oo(0, 1);
	CHECK((a | qlt::bottom()) == a);
	CHECK((qlt::bottom() | a) == a);
}

TEST_CASE("union with top absorbs") {
	auto a = oo(0, 1);
	CHECK((a | qlt::top()) == qlt::top());
	CHECK((qlt::top() | a) == qlt::top());
}

TEST_CASE("intersection with top is identity") {
	auto a = oo(0, 1);
	CHECK((a & qlt::top()) == a);
	CHECK((qlt::top() & a) == a);
}

TEST_CASE("intersection with bot absorbs") {
	auto a = oo(0, 1);
	CHECK((a & qlt::bottom()) == qlt::bottom());
	CHECK((qlt::bottom() & a) == qlt::bottom());
}

TEST_CASE("complement of bot is top") {
	CHECK(~qlt::bottom() == qlt::top());
}

TEST_CASE("complement of top is bot") {
	CHECK(~qlt::top() == qlt::bottom());
}

TEST_CASE("double complement is identity: top") {
	CHECK(~~qlt::top() == qlt::top());
}

TEST_CASE("double complement is identity: bot") {
	CHECK(~~qlt::bottom() == qlt::bottom());
}

TEST_CASE("double complement is identity: open interval") {
	auto a = oo(0, 1);
	CHECK(~~a == a);
}

TEST_CASE("double complement is identity: closed interval") {
	auto a = cc(0, 1);
	CHECK(~~a == a);
}

TEST_CASE("complement law: A & ~A = bot") {
	auto a = oo(0, 1);
	CHECK((a & ~a) == qlt::bottom());
}

TEST_CASE("complement law: A | ~A = top") {
	auto a = oo(0, 1);
	CHECK((a | ~a) == qlt::top());
}

TEST_CASE("complement of (0,1) is (-inf,0] | [1,+inf)") {
	auto a = oo(0, 1);
	auto c = ~a;
	CHECK(c.pieces.size() == 2);
	CHECK(c.pieces[0].lo.val.is_neg_inf());
	CHECK(c.pieces[0].hi.val == qlt_rational(0, 1));
	CHECK(c.pieces[0].hi.bound == qlt_bound::CLOSED);
	CHECK(c.pieces[1].lo.val == qlt_rational(1, 1));
	CHECK(c.pieces[1].lo.bound == qlt_bound::CLOSED);
	CHECK(c.pieces[1].hi.val.is_pos_inf());
}

TEST_CASE("complement of [0,1] is (-inf,0) | (1,+inf)") {
	auto a = cc(0, 1);
	auto c = ~a;
	CHECK(c.pieces.size() == 2);
	CHECK(c.pieces[0].hi.bound == qlt_bound::OPEN);
	CHECK(c.pieces[1].lo.bound == qlt_bound::OPEN);
}

TEST_CASE("complement of (-inf,0) is [0,+inf)") {
	auto a = neg_inf_open(0);
	auto c = ~a;
	CHECK(c.pieces.size() == 1);
	CHECK(c.pieces[0].lo.val == qlt_rational(0, 1));
	CHECK(c.pieces[0].lo.bound == qlt_bound::CLOSED);
	CHECK(c.pieces[0].hi.val.is_pos_inf());
}

TEST_CASE("complement of [0,+inf) is (-inf,0)") {
	auto a = closed_pos_inf(0);
	auto c = ~a;
	CHECK(c.pieces.size() == 1);
	CHECK(c.pieces[0].lo.val.is_neg_inf());
	CHECK(c.pieces[0].hi.val == qlt_rational(0, 1));
	CHECK(c.pieces[0].hi.bound == qlt_bound::OPEN);
}

TEST_CASE("idempotence: A & A = A") {
	auto a = oo(0, 1);
	CHECK((a & a) == a);
}

TEST_CASE("idempotence: A | A = A") {
	auto a = oo(0, 1);
	CHECK((a | a) == a);
}

TEST_CASE("intersection of disjoint intervals is bot") {
	auto a = oo(0, 1);
	auto b = oo(2, 3);
	CHECK((a & b) == qlt::bottom());
}

TEST_CASE("intersection of overlapping intervals") {
	auto a = oo(0, 2);
	auto b = oo(1, 3);
	auto r = a & b;
	CHECK(r.pieces.size() == 1);
	CHECK(r.pieces[0].lo.val == qlt_rational(1, 1));
	CHECK(r.pieces[0].hi.val == qlt_rational(2, 1));
}

TEST_CASE("intersection of touching open/closed: (0,1] & [1,2) = {1}") {
	auto a = oc(0, 1); // (0, 1]
	auto b = co(1, 2); // [1, 2)
	auto r = a & b;
	CHECK(r.pieces.size() == 1);
	CHECK(r.pieces[0].lo.val == qlt_rational(1, 1));
	CHECK(r.pieces[0].hi.val == qlt_rational(1, 1));
	CHECK(r.pieces[0].lo.bound == qlt_bound::CLOSED);
	CHECK(r.pieces[0].hi.bound == qlt_bound::CLOSED);
}

TEST_CASE("intersection of touching open ends (0,1) & (1,2) is empty") {
	auto a = oo(0, 1);
	auto b = oo(1, 2);
	CHECK((a & b) == qlt::bottom());
}

TEST_CASE("union of adjacent [0,1) and [1,2) merges to [0,2)") {
	auto a = co(0, 1);
	auto b = co(1, 2);
	auto r = a | b;
	CHECK(r.pieces.size() == 1);
	CHECK(r.pieces[0].lo.val == qlt_rational(0, 1));
	CHECK(r.pieces[0].hi.val == qlt_rational(2, 1));
}

TEST_CASE("union of overlapping (0,2) and (1,3) merges to (0,3)") {
	auto a = oo(0, 2);
	auto b = oo(1, 3);
	auto r = a | b;
	CHECK(r.pieces.size() == 1);
	CHECK(r.pieces[0].lo.val == qlt_rational(0, 1));
	CHECK(r.pieces[0].hi.val == qlt_rational(3, 1));
}

TEST_CASE("union of disjoint intervals keeps both pieces") {
	auto a = oo(0, 1);
	auto b = oo(2, 3);
	auto r = a | b;
	CHECK(r.pieces.size() == 2);
}

TEST_CASE("symmetric difference: A ^ A = bot") {
	auto a = oo(0, 1);
	CHECK((a ^ a) == qlt::bottom());
}

TEST_CASE("symmetric difference: A ^ bot = A") {
	auto a = oo(0, 1);
	CHECK((a ^ qlt::bottom()) == a);
}

TEST_CASE("symmetric difference: A ^ top = ~A") {
	auto a = oo(0, 1);
	CHECK((a ^ qlt::top()) == ~a);
}

TEST_CASE("commutativity of union") {
	auto a = oo(0, 1);
	auto b = oo(2, 3);
	CHECK((a | b) == (b | a));
}

TEST_CASE("commutativity of intersection") {
	auto a = oo(0, 2);
	auto b = oo(1, 3);
	CHECK((a & b) == (b & a));
}

TEST_CASE("associativity of union") {
	auto a = oo(0, 1);
	auto b = oo(1, 2);
	auto c = oo(2, 3);
	CHECK(((a | b) | c) == (a | (b | c)));
}

TEST_CASE("associativity of intersection") {
	auto a = oo(0, 3);
	auto b = oo(1, 4);
	auto c = oo(0, 2);
	CHECK(((a & b) & c) == (a & (b & c)));
}

TEST_CASE("De Morgan: ~(A | B) = ~A & ~B") {
	auto a = oo(0, 1);
	auto b = oo(2, 3);
	CHECK((~(a | b)) == (~a & ~b));
}

TEST_CASE("De Morgan: ~(A & B) = ~A | ~B") {
	auto a = oo(0, 2);
	auto b = oo(1, 3);
	CHECK((~(a & b)) == (~a | ~b));
}

TEST_CASE("absorption: A & (A | B) = A") {
	auto a = oo(0, 1);
	auto b = oo(2, 3);
	CHECK((a & (a | b)) == a);
}

TEST_CASE("absorption: A | (A & B) = A") {
	auto a = oo(0, 3);
	auto b = oo(1, 2);
	CHECK((a | (a & b)) == a);
}

TEST_CASE("distributivity: A & (B | C) = (A & B) | (A & C)") {
	auto a = oo(0, 4);
	auto b = oo(1, 2);
	auto c = oo(3, 5);
	CHECK((a & (b | c)) == ((a & b) | (a & c)));
}

TEST_CASE("distributivity: A | (B & C) = (A | B) & (A | C)") {
	auto a = oo(0, 1);
	auto b = oo(0, 3);
	auto c = oo(-1, 2);
	CHECK((a | (b & c)) == ((a | b) & (a | c)));
}

TEST_CASE("bot & bot = bot") {
	CHECK((qlt::bottom() & qlt::bottom()) == qlt::bottom());
}

TEST_CASE("top | top = top") {
	CHECK((qlt::top() | qlt::top()) == qlt::top());
}

TEST_CASE("bot | bot = bot") {
	CHECK((qlt::bottom() | qlt::bottom()) == qlt::bottom());
}

TEST_CASE("top & top = top") {
	CHECK((qlt::top() & qlt::top()) == qlt::top());
}

TEST_CASE("triple negation equals single negation") {
	auto a = oo(0, 1);
	CHECK((~~~a) == (~a));
}

TEST_CASE("intersection sub-interval: (0,1) & (0,1/2) = (0,1/2)") {
	auto a = oo(0, 1);
	auto b = make_interval(
		qlt_rational(0, 1), qlt_bound::OPEN,
		qlt_rational(1, 2), qlt_bound::OPEN);
	auto r = a & b;
	CHECK(r == b);
}

TEST_CASE("union absorbs sub-interval: (0,2) | (0,1) = (0,2)") {
	auto a = oo(0, 2);
	auto b = oo(0, 1);
	CHECK((a | b) == a);
}

} // TEST_SUITE BA operations

// ─── BA operations on symbolic (named-constant) endpoints ────────────────────
//
// A named constant `c` denotes an unknown rational.  `qlt_rational::operator<`
// is a *canonical* order (it sorts syms after +inf) and must never be read as
// the semantic order of Q.  Semantically only three things are known about a
// named constant: it is above -inf, below +inf, and equal to itself.  Those
// three are decided exactly.  Anything else -- `c` against a specific
// rational, or against a differently-named constant -- is genuinely unknown,
// and there the algebra over-approximates: the piece is kept whole (the same
// convention `qlt_piece_empty` already documents with "different symbolic
// endpoints: assume non-empty").  Over-approximating is the safe direction
// here because these values feed satisfiability verdicts: dropping the piece
// would turn `x = {c} && 0 <= x <= 1` into a wrong UNSAT.
//
// What must never happen is the third option the old code took: inventing a
// mixed endpoint pair such as `[c,1]`, which is a subset of neither operand.

TEST_SUITE("qlt — BA operations with symbolic endpoints") {

// [c, d] & [c, e]: the upper ends do not compare, so one operand is kept
// whole, the same whichever comes first, and the result is inexact.
TEST_CASE("pieces sharing a symbolic lower end meet in the canonically smaller") {
	const auto c = qlt_rational::make_sym("c");
	const qlt a = make_interval(c, qlt_bound::CLOSED,
		qlt_rational::make_sym("d"), qlt_bound::CLOSED);
	const qlt b = make_interval(c, qlt_bound::CLOSED,
		qlt_rational::make_sym("e"), qlt_bound::CLOSED);
	const qlt m = a & b;
	CHECK(m == (b & a));
	CHECK(m.inexact);
	REQUIRE(m.pieces.size() == 1);
	CHECK(m.pieces[0].hi.val == qlt_rational::make_sym("d"));
}

TEST_CASE("complement of {c} is (-inf,c) | (c,+inf)") {
	auto a = sym_singleton("c");
	auto n = ~a;
	CHECK(n.pieces.size() == 2);
	CHECK(n.pieces[0].lo.val.is_neg_inf());
	CHECK(n.pieces[0].hi.val == qlt_rational::make_sym("c"));
	CHECK(n.pieces[0].hi.bound == qlt_bound::OPEN);
	CHECK(n.pieces[1].lo.val == qlt_rational::make_sym("c"));
	CHECK(n.pieces[1].lo.bound == qlt_bound::OPEN);
	CHECK(n.pieces[1].hi.val.is_pos_inf());
}

TEST_CASE("complement law: {c} & ~{c} = bot") {
	auto a = sym_singleton("c");
	CHECK((a & ~a) == qlt::bottom());
}

TEST_CASE("complement law: {c} | ~{c} = top") {
	auto a = sym_singleton("c");
	CHECK((a | ~a) == qlt::top());
}

TEST_CASE("idempotence: {c} | {c} = {c}") {
	auto a = sym_singleton("c");
	auto r = a | a;
	CHECK(r.pieces.size() == 1);
	CHECK(r == a);
}

TEST_CASE("idempotence: {c} & {c} = {c}") {
	auto a = sym_singleton("c");
	CHECK((a & a) == a);
}

TEST_CASE("{c} & top = {c}") {
	auto a = sym_singleton("c");
	CHECK((a & qlt::top()) == a);
	CHECK((qlt::top() & a) == a);
}

TEST_CASE("{c} | top = top") {
	auto a = sym_singleton("c");
	CHECK((a | qlt::top()) == qlt::top());
}

TEST_CASE("{c} & bot = bot") {
	auto a = sym_singleton("c");
	CHECK((a & qlt::bottom()) == qlt::bottom());
}

// The position of `c` relative to 0 and 1 is unknown, so the intersection is
// undecidable and is over-approximated by the symbolic piece kept whole --
// the correct over-approximation of "{c} if c in [0,1], else bot".  It must
// be neither bot (that would make `x = {c} && 0 <= x <= 1` wrongly UNSAT) nor
// the bogus `[c,1]` (a subset of neither operand).
TEST_CASE("{c} & [0,1] over-approximates to {c}") {
	auto a = sym_singleton("c");
	CHECK((a & cc(0, 1)) == a);
	CHECK((cc(0, 1) & a) == a);
}

// The equal-sym path is exact, so the undecidable over-approximation above
// does not leak into a case that is decidable.
// The over-approximating intersection marks its result inexact, and the
// complement of an inexact value is `top`: `x = {c} && ~({c} & [0,1])` must
// stay satisfiable (c outside [0,1] is a model), where the exact complement
// `~{c}` used to decide it UNSAT.
TEST_CASE("{c} & [0,1] is marked inexact, {c} itself is not") {
	auto a = sym_singleton("c");
	CHECK(!a.inexact);
	CHECK((a & cc(0, 1)).inexact);
	CHECK((cc(0, 1) & a).inexact);
	CHECK(!(a & a).inexact);
	CHECK(!(cc(0, 1) & cc(0, 2)).inexact);
}

TEST_CASE("complement of an inexact value is top") {
	auto a = sym_singleton("c");
	auto approx = a & cc(0, 1);
	CHECK((~approx) == qlt::top());
	CHECK((~approx).inexact);
}

TEST_CASE("{c} & ~({c} & [0,1]) stays non-empty") {
	auto a = sym_singleton("c");
	auto r = a & ~(a & cc(0, 1));
	CHECK(r != qlt::bottom());
	CHECK(r == a);
}

TEST_CASE("inexactness propagates through | and &") {
	auto a = sym_singleton("c");
	auto d = sym_singleton("d");
	auto approx = a & cc(0, 1);
	CHECK((approx | d).inexact);
	CHECK((d | approx).inexact);
	CHECK((approx & cc(0, 5)).inexact);
	CHECK(!(d | cc(0, 1)).inexact);
}

TEST_CASE("({c} & [0,1]) & ~{c} is still bot") {
	auto a = sym_singleton("c");
	CHECK(((a & cc(0, 1)) & ~a) == qlt::bottom());
}

TEST_CASE("{c} & {d} with different names stays non-empty and commutes") {
	auto a = sym_singleton("c");
	auto b = sym_singleton("d");
	CHECK((a & b) != qlt::bottom());
	CHECK((a & b) == (b & a));
	CHECK((a & b).pieces.size() == 1);
}

// Union cannot merge pieces whose relative order is unknown; keeping both is
// the correct set, only the canonical form is lost.
TEST_CASE("{c} | [0,1] keeps both pieces") {
	auto a = sym_singleton("c");
	auto r = a | cc(0, 1);
	CHECK(r.pieces.size() == 2);
}

// ({c} | {d}) & [0,1] loses {d} if the intersection walks the two piece lists
// as a sorted merge-sweep: the sweep advances on an upper-endpoint comparison
// that is undecidable here.
TEST_CASE("no symbolic piece is lost by the intersection") {
	auto a = sym_singleton("c") | sym_singleton("d");
	REQUIRE(a.pieces.size() == 2);
	auto r = a & cc(0, 1);
	CHECK(r.pieces.size() == 2);
	CHECK(r == a);
}

TEST_CASE("qlt_sem_cmp: the canonical order is not the semantic order") {
	auto c = qlt_rational::make_sym("c");
	// canonical: a sym sorts after +inf; semantic: a sym is below +inf
	CHECK(qlt_rational::make_pos_inf() < c);
	CHECK(qlt_sem_cmp(c, qlt_rational::make_pos_inf())
		== std::partial_ordering::less);
	CHECK(qlt_sem_cmp(qlt_rational::make_pos_inf(), c)
		== std::partial_ordering::greater);
	CHECK(qlt_sem_cmp(c, qlt_rational::make_neg_inf())
		== std::partial_ordering::greater);
	CHECK(qlt_sem_cmp(qlt_rational::make_neg_inf(), c)
		== std::partial_ordering::less);
	CHECK(qlt_sem_cmp(c, c) == std::partial_ordering::equivalent);
	CHECK(qlt_sem_cmp(c, qlt_rational::make_sym("d"))
		== std::partial_ordering::unordered);
	CHECK(qlt_sem_cmp(c, qlt_rational(0, 1))
		== std::partial_ordering::unordered);
	CHECK(qlt_sem_cmp(qlt_rational(0, 1), c)
		== std::partial_ordering::unordered);
	// non-symbolic values keep the old, exact behaviour
	CHECK(qlt_sem_cmp(qlt_rational(0, 1), qlt_rational(1, 1))
		== std::partial_ordering::less);
	CHECK(qlt_sem_cmp(qlt_rational(1, 1), qlt_rational(1, 1))
		== std::partial_ordering::equivalent);
	CHECK(qlt_sem_cmp(qlt_rational::make_neg_inf(), qlt_rational::make_pos_inf())
		== std::partial_ordering::less);
}

TEST_CASE("qlt_hi_min: a symbolic upper bound is below +inf") {
	qlt_endpoint s{qlt_rational::make_sym("c"), qlt_bound::CLOSED};
	qlt_endpoint pi{qlt_rational::make_pos_inf(), qlt_bound::OPEN};
	auto r = qlt_hi_min(s, pi);
	REQUIRE(r.has_value());
	CHECK(r->val == qlt_rational::make_sym("c"));
	auto r2 = qlt_hi_min(pi, s);
	REQUIRE(r2.has_value());
	CHECK(r2->val == qlt_rational::make_sym("c"));
}

TEST_CASE("qlt_lo_max: a symbolic lower bound is above -inf") {
	qlt_endpoint s{qlt_rational::make_sym("c"), qlt_bound::CLOSED};
	qlt_endpoint ni{qlt_rational::make_neg_inf(), qlt_bound::OPEN};
	auto r = qlt_lo_max(s, ni);
	REQUIRE(r.has_value());
	CHECK(r->val == qlt_rational::make_sym("c"));
	auto r2 = qlt_lo_max(ni, s);
	REQUIRE(r2.has_value());
	CHECK(r2->val == qlt_rational::make_sym("c"));
}

TEST_CASE("qlt_hi_min / qlt_lo_max report undecidable comparisons") {
	qlt_endpoint s{qlt_rational::make_sym("c"), qlt_bound::CLOSED};
	qlt_endpoint d{qlt_rational::make_sym("d"), qlt_bound::CLOSED};
	qlt_endpoint one{qlt_rational(1, 1), qlt_bound::CLOSED};
	CHECK(!qlt_hi_min(s, one).has_value());
	CHECK(!qlt_lo_max(s, one).has_value());
	CHECK(!qlt_hi_min(s, d).has_value());
	CHECK(!qlt_lo_max(s, d).has_value());
	CHECK(!qlt_hi_min(one, s).has_value());
	CHECK(!qlt_lo_max(one, s).has_value());
	// the decidable cases still answer
	CHECK(qlt_lo_max(s, s).has_value());
	CHECK(qlt_hi_min(s, s).has_value());
}

// (-inf,0) and (-inf,c) do overlap, but their union is (-inf, max(0,c)),
// which is not representable: merging them would drop one upper bound.
TEST_CASE("qlt_pieces_mergeable: overlap is not enough") {
	qlt_piece a{qlt_endpoint{qlt_rational::make_neg_inf(), qlt_bound::OPEN},
		    qlt_endpoint{qlt_rational(0, 1), qlt_bound::OPEN}};
	qlt_piece b{qlt_endpoint{qlt_rational::make_neg_inf(), qlt_bound::OPEN},
		    qlt_endpoint{qlt_rational::make_sym("c"), qlt_bound::OPEN}};
	CHECK(qlt_pieces_overlap(a, b));
	CHECK(!qlt_pieces_mergeable(a, b));
	auto r = neg_inf_open(0) | qlt{{b}};
	CHECK(r.pieces.size() == 2);
}

// Pieces touching at the same named constant are adjacent; that is what makes
// {c} | ~{c} collapse to top.
TEST_CASE("qlt_pieces_adjacent: touching at the same named constant") {
	qlt_piece a{qlt_endpoint{qlt_rational::make_neg_inf(), qlt_bound::OPEN},
		    qlt_endpoint{qlt_rational::make_sym("c"), qlt_bound::OPEN}};
	qlt_piece b{qlt_endpoint{qlt_rational::make_sym("c"), qlt_bound::CLOSED},
		    qlt_endpoint{qlt_rational::make_sym("c"), qlt_bound::CLOSED}};
	CHECK(qlt_pieces_adjacent(a, b));
	CHECK(qlt_pieces_mergeable(a, b));
	// but not at two different names
	qlt_piece d{qlt_endpoint{qlt_rational::make_sym("d"), qlt_bound::CLOSED},
		    qlt_endpoint{qlt_rational::make_sym("d"), qlt_bound::CLOSED}};
	CHECK(!qlt_pieces_adjacent(a, d));
	CHECK(!qlt_pieces_mergeable(a, d));
}

} // TEST_SUITE BA operations with symbolic endpoints

// ─── is_zero / is_one ─────────────────────────────────────────────────────────

TEST_SUITE("qlt — is_zero / is_one") {

TEST_CASE("bot is zero") {
	CHECK(is_qlt_zero(qlt::bottom()));
}

TEST_CASE("top is one") {
	CHECK(is_qlt_one(qlt::top()));
}

TEST_CASE("top is not zero") {
	CHECK(!is_qlt_zero(qlt::top()));
}

TEST_CASE("bot is not one") {
	CHECK(!is_qlt_one(qlt::bottom()));
}

TEST_CASE("single open interval is not zero") {
	CHECK(!is_qlt_zero(oo(0, 1)));
}

TEST_CASE("single open interval is not one") {
	CHECK(!is_qlt_one(oo(0, 1)));
}

TEST_CASE("A & ~A is zero") {
	auto a = oo(0, 1);
	CHECK(is_qlt_zero(a & ~a));
}

TEST_CASE("A | ~A is one") {
	auto a = oo(0, 1);
	CHECK(is_qlt_one(a | ~a));
}

TEST_CASE("disjoint union is not zero") {
	auto a = oo(0, 1) | oo(2, 3);
	CHECK(!is_qlt_zero(a));
}

TEST_CASE("disjoint union is not one") {
	auto a = oo(0, 1) | oo(2, 3);
	CHECK(!is_qlt_one(a));
}

TEST_CASE("(-inf,+inf) is one") {
	CHECK(is_qlt_one(make_interval(
		qlt_rational::make_neg_inf(), qlt_bound::OPEN,
		qlt_rational::make_pos_inf(), qlt_bound::OPEN)));
}

TEST_CASE("normalize_qlt is identity") {
	auto a = oo(0, 1);
	CHECK(normalize_qlt(a) == a);
	CHECK(normalize_qlt(qlt::top()) == qlt::top());
	CHECK(normalize_qlt(qlt::bottom()) == qlt::bottom());
}

} // TEST_SUITE is_zero / is_one

// ─── splitter ─────────────────────────────────────────────────────────────────

TEST_SUITE("qlt — splitter") {

TEST_CASE("splitter of bot is bot") {
	auto s = qlt_splitter(qlt::bottom(), splitter_type::upper);
	CHECK(s == qlt::bottom());
}

TEST_CASE("splitter of top is non-empty") {
	auto s = qlt_splitter(qlt::top(), splitter_type::upper);
	CHECK(!s.is_empty());
}

TEST_CASE("splitter of top is strict sub-element of top") {
	auto s = qlt_splitter(qlt::top(), splitter_type::upper);
	CHECK(s != qlt::top());
}

TEST_CASE("splitter of (0,1) is non-empty") {
	auto a = oo(0, 1);
	auto s = qlt_splitter(a, splitter_type::upper);
	CHECK(!s.is_empty());
}

TEST_CASE("splitter of (0,1) is a strict sub-element") {
	auto a = oo(0, 1);
	auto s = qlt_splitter(a, splitter_type::upper);
	CHECK(s != a);
	// s must be a sub-interval: s & a == s
	CHECK((s & a) == s);
}

TEST_CASE("splitter of an inexact value is the value itself") {
	auto a = oo(0, 1);
	a.inexact = true;
	auto s = qlt_splitter(a, splitter_type::upper);
	CHECK(s == a);
	CHECK(s.inexact);
}

TEST_CASE("splitter of closed singleton [5,5] is non-empty") {
	auto a = cc(5, 5);
	auto s = qlt_splitter(a, splitter_type::upper);
	CHECK(!s.is_empty());
}

TEST_CASE("splitter of (-inf,0) is non-empty and sub-element") {
	auto a = neg_inf_open(0);
	auto s = qlt_splitter(a, splitter_type::upper);
	CHECK(!s.is_empty());
	CHECK((s & a) == s);
}

// Splitter on a symbolic piece. The element is degenerate (a
// singleton), so the qlt_splitter contract (qlt.h) allows returning it unchanged -- but
// it must stay non-empty and contained.
TEST_CASE("splitter of symbolic singleton [c,c] is non-empty and contained") {
	auto a = sym_singleton("c");
	auto s = qlt_splitter(a, splitter_type::upper);
	CHECK(!s.is_empty());
	CHECK((s | a) == a);
}

// A named endpoint ranges over all of Q, so no specific rational is known to
// lie on its side: the only part of the piece known to be inside is the piece.
TEST_CASE("splitter of a piece with a named endpoint returns the piece") {
	const auto c = qlt_rational::make_sym("c");
	const auto neg = qlt_rational::make_neg_inf();
	const auto pos = qlt_rational::make_pos_inf();
	for (const auto& a : {
		make_interval(neg, qlt_bound::OPEN, c, qlt_bound::OPEN),
		make_interval(c, qlt_bound::CLOSED, pos, qlt_bound::OPEN),
		make_interval(c, qlt_bound::OPEN, pos, qlt_bound::OPEN),
		make_interval(qlt_rational(-5, 1), qlt_bound::OPEN,
			c, qlt_bound::OPEN),
		make_interval(c, qlt_bound::OPEN,
			qlt_rational(5, 1), qlt_bound::OPEN) })
	{
		CAPTURE(a.to_string());
		CHECK(qlt_splitter(a, splitter_type::upper) == a);
	}
}

TEST_CASE("splitter of (0,+inf) is non-empty and sub-element") {
	auto a = open_pos_inf(0);
	auto s = qlt_splitter(a, splitter_type::upper);
	CHECK(!s.is_empty());
	CHECK((s & a) == s);
}

TEST_CASE("splitter_one is non-empty") {
	auto s = qlt_splitter_one();
	CHECK(!s.is_empty());
}

TEST_CASE("splitter_one is not top") {
	CHECK(qlt_splitter_one() != qlt::top());
}

// A qlt value is one rational: splitter_one is the point 1/2, which the
// pool takes as a value (it was the set (0, 1)).
TEST_CASE("splitter_one is the point 1/2") {
	auto s = qlt_splitter_one();
	CHECK(tau_constant_is_value(s));
	auto p = qlt_point_of(s);
	REQUIRE(p.has_value());
	CHECK(*p == qlt_rational(1, 2));
}

TEST_CASE("splitter of two-piece union uses first piece") {
	auto a = oo(0, 1) | oo(2, 3);
	auto s = qlt_splitter(a, splitter_type::upper);
	CHECK(!s.is_empty());
	CHECK((s & a) == s); // s is a sub-element
}

} // TEST_SUITE splitter

// ─── normalisation ────────────────────────────────────────────────────────────

TEST_SUITE("qlt — normalisation") {

TEST_CASE("union of three overlapping intervals normalises to one") {
	auto a = oo(0, 2);
	auto b = oo(1, 3);
	auto c = oo(2, 4);
	auto r = a | b | c;
	CHECK(r.pieces.size() == 1);
	CHECK(r.pieces[0].lo.val == qlt_rational(0, 1));
	CHECK(r.pieces[0].hi.val == qlt_rational(4, 1));
}

TEST_CASE("union of three disjoint intervals keeps three pieces") {
	auto a = oo(0, 1);
	auto b = oo(2, 3);
	auto c = oo(4, 5);
	auto r = a | b | c;
	CHECK(r.pieces.size() == 3);
}

TEST_CASE("union of reversed order pieces normalises (sorted)") {
	// b | a: even though b.lo > a.lo, result should be sorted
	auto a = oo(0, 1);
	auto b = oo(2, 3);
	auto r = b | a;
	CHECK(r.pieces.size() == 2);
	CHECK(r.pieces[0].lo.val < r.pieces[1].lo.val);
}

TEST_CASE("union of adjacent half-opens [0,1) and [1,2) collapses to [0,2)") {
	auto a = co(0, 1);
	auto b = co(1, 2);
	auto r = a | b;
	CHECK(r.pieces.size() == 1);
	CHECK(r.pieces[0].lo.bound == qlt_bound::CLOSED);
	CHECK(r.pieces[0].hi.bound == qlt_bound::OPEN);
	CHECK(r.pieces[0].lo.val == qlt_rational(0, 1));
	CHECK(r.pieces[0].hi.val == qlt_rational(2, 1));
}

TEST_CASE("complement of union equals intersection of complements") {
	auto a = oo(0, 1);
	auto b = oo(2, 3);
	CHECK(~(a | b) == (~a & ~b));
}

TEST_CASE("union with self is idempotent after normalisation") {
	auto a = oo(0, 1) | oo(2, 3);
	CHECK((a | a) == a);
}

TEST_CASE("intersection distributes over union after normalisation") {
	auto a = oo(0, 5);
	auto b = oo(1, 2);
	auto c = oo(3, 4);
	auto lhs = a & (b | c);
	auto rhs = (a & b) | (a & c);
	CHECK(lhs == rhs);
}

TEST_CASE("to_string of union of two intervals") {
	auto a = oo(0, 1) | oo(2, 3);
	auto s = a.to_string();
	// Should contain two interval representations separated by " | "
	CHECK(s.find(" | ") != std::string::npos);
}

TEST_CASE("to_string of single piece with -inf endpoint") {
	auto a = neg_inf_open(0);
	auto s = a.to_string();
	CHECK(s.find("-inf") != std::string::npos);
}

TEST_CASE("to_string of single piece with +inf endpoint") {
	auto a = open_pos_inf(0);
	auto s = a.to_string();
	CHECK(s.find("+inf") != std::string::npos);
}

} // TEST_SUITE normalisation

// ─── hash ──────────────────────────────────────────────────────────────────────

TEST_SUITE("qlt — hash") {

TEST_CASE("equal qlt values have equal hashes") {
	auto h = std::hash<qlt>{};
	CHECK(h(oo(0, 1)) == h(oo(0, 1)));
}

TEST_CASE("equal qlt_rational values have equal hashes") {
	auto h = std::hash<qlt_rational>{};
	CHECK(h(qlt_rational(1, 2)) == h(qlt_rational(2, 4)));
}

TEST_CASE("pos_inf and neg_inf have different hashes") {
	auto h = std::hash<qlt_rational>{};
	CHECK(h(qlt_rational::make_pos_inf()) != h(qlt_rational::make_neg_inf()));
}

TEST_CASE("bot and top have different hashes") {
	auto h = std::hash<qlt>{};
	CHECK(h(qlt::bottom()) != h(qlt::top()));
}

} // TEST_SUITE hash

// Endpoint membership helpers and the identity simplifiers had no caller in
// the suite (coverage 2026-09-16).
TEST_SUITE("qlt endpoint helpers") {
	static qlt_rational r(long long p, long long q = 1) { return qlt_rational(p, q); }
	TEST_CASE("qlt_above_lo: closed vs open lower bounds and -inf") {
		qlt_endpoint closed{ r(1), qlt_bound::CLOSED };
		qlt_endpoint open{ r(1), qlt_bound::OPEN };
		CHECK(qlt_above_lo(closed, r(1)));
		CHECK_FALSE(qlt_above_lo(open, r(1)));
		CHECK(qlt_above_lo(open, r(3, 2)));
		CHECK_FALSE(qlt_above_lo(closed, r(0)));
		qlt_endpoint ninf{ qlt_rational::make_neg_inf(), qlt_bound::OPEN };
		CHECK(qlt_above_lo(ninf, r(-1000)));
		// A symbolic endpoint or value is undecidable: reported as not above.
		qlt_endpoint sym{ qlt_rational::make_sym("c"), qlt_bound::CLOSED };
		CHECK_FALSE(qlt_above_lo(sym, r(0)));
		CHECK_FALSE(qlt_above_lo(closed, qlt_rational::make_sym("c")));
	}
	TEST_CASE("qlt_below_hi: closed vs open upper bounds and +inf") {
		qlt_endpoint closed{ r(1), qlt_bound::CLOSED };
		qlt_endpoint open{ r(1), qlt_bound::OPEN };
		CHECK(qlt_below_hi(closed, r(1)));
		CHECK_FALSE(qlt_below_hi(open, r(1)));
		CHECK(qlt_below_hi(open, r(1, 2)));
		CHECK_FALSE(qlt_below_hi(closed, r(2)));
		qlt_endpoint pinf{ qlt_rational::make_pos_inf(), qlt_bound::OPEN };
		CHECK(qlt_below_hi(pinf, r(1000)));
		qlt_endpoint sym{ qlt_rational::make_sym("c"), qlt_bound::CLOSED };
		CHECK_FALSE(qlt_below_hi(sym, r(0)));
	}
}

// ─── qlt_point_of ─────────────────────────────────────────────────────────────

TEST_SUITE("qlt_point_of") {
	TEST_CASE("a closed finite point is read as its rational") {
		auto x = qlt_point_of(cc(3, 3));
		REQUIRE(x.has_value());
		CHECK(*x == qlt_rational(3, 1));
	}
	TEST_CASE("an interval, a union, the empty set and a named point are no point") {
		CHECK_FALSE(qlt_point_of(cc(0, 1)).has_value());
		CHECK_FALSE(qlt_point_of(cc(0, 0) | cc(2, 2)).has_value());
		CHECK_FALSE(qlt_point_of(qlt::bottom()).has_value());
		CHECK_FALSE(qlt_point_of(qlt::top()).has_value());
		CHECK_FALSE(qlt_point_of(sym_singleton("c")).has_value());
	}
	TEST_CASE("an open bound is no point") {
		auto half = make_interval(qlt_rational(3, 1), qlt_bound::OPEN,
			qlt_rational(3, 1), qlt_bound::CLOSED);
		CHECK_FALSE(qlt_point_of(half).has_value());
		auto other = make_interval(qlt_rational(3, 1), qlt_bound::CLOSED,
			qlt_rational(3, 1), qlt_bound::OPEN);
		CHECK_FALSE(qlt_point_of(other).has_value());
	}
	// ~({a} | {0}) cannot order its pieces, so it is an inexact top; its
	// meet with {3} is held as the point 3 but is empty when a is 3.
	TEST_CASE("an inexact single point is no point") {
		auto approx = (~(sym_singleton("a") | cc(0, 0))) & cc(3, 3);
		REQUIRE(approx.inexact);
		REQUIRE(approx == cc(3, 3));
		CHECK_FALSE(qlt_point_of(approx).has_value());
	}
}

// ─── qlt_order_holds ──────────────────────────────────────────────────────────

TEST_SUITE("qlt_order_holds") {
	static qlt named_lo(const std::string& name, long long hi) { // (name, hi)
		return make_interval(qlt_rational::make_sym(name), qlt_bound::OPEN,
			qlt_rational(hi, 1), qlt_bound::OPEN);
	}
	TEST_CASE("ordered finite sides decide") {
		qlt_order_side a{ 0, cc(0, 1) }, b{ 0, cc(2, 2) };
		CHECK(qlt_order_holds(a, b, true) == std::optional<bool>(true));
		CHECK(qlt_order_holds(b, a, true) == std::optional<bool>(false));
	}
	// The canonical order puts the named pieces after [0,10], so the last
	// piece ends at 3 while the set reaches 10: reading the outermost pieces
	// decides `< {5}` true.
	TEST_CASE("a side whose pieces have no known order is undetermined") {
		qlt q = cc(0, 10) | named_lo("a", 1) | named_lo("b", 2)
			| named_lo("c", 3);
		REQUIRE(qlt_pieces_unordered(q));
		qlt_order_side a{ 0, q }, b{ 0, cc(5, 5) };
		CHECK_FALSE(qlt_order_holds(a, b, true).has_value());
		CHECK_FALSE(qlt_order_holds(a, b, false).has_value());
		CHECK_FALSE(qlt_order_holds(b, a, true).has_value());
	}
	TEST_CASE("an inexact side is undetermined") {
		auto approx = (~(sym_singleton("a") | cc(0, 0))) & cc(3, 3);
		qlt_order_side a{ 0, approx }, b{ 0, cc(2, 2) };
		CHECK_FALSE(qlt_order_holds(a, b, true).has_value());
		CHECK_FALSE(qlt_order_holds(b, a, true).has_value());
	}
}
