// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include <cctype> // isalpha/isalnum used below
#include <limits>
#include "qlt.h"
#include "boolean_algebras/exact_rational.h"

namespace idni::tau_lang {

// --- qlt_rational ---

void qlt_rational::normalise() {
	if (is_sym()) return; // symbolic: no reduction
	if (q.sign() < 0) p = -p, q = -q;
	// gcd is 0 only for 0/0, which is not a rational
	if (big_int g = gcd(p, q); g > 1) p /= g, q /= g;
}

bool qlt_rational::operator==(const qlt_rational& o) const {
	if (is_sym() || o.is_sym()) return sym == o.sym;
	if (pos_inf || o.pos_inf) return pos_inf && o.pos_inf;
	if (neg_inf || o.neg_inf) return neg_inf && o.neg_inf;
	return p == o.p && q == o.q;
}

bool qlt_rational::operator<(const qlt_rational& o) const {
	// Both symbolic: lex
	if (is_sym() && o.is_sym()) return sym < o.sym;
	// Symbolic > everything non-symbolic
	if (is_sym())   return false;
	if (o.is_sym()) return true;
	// Both non-symbolic
	if (neg_inf) return !o.neg_inf;
	if (o.pos_inf) return !pos_inf;
	if (pos_inf || o.neg_inf) return false;
	// q and o.q are positive
	if (q == o.q) return p < o.p;
	return p * o.q < o.p * q;
}

qlt_rational qlt_rational::midpoint(const qlt_rational& o) const {
	return qlt_rational(p * o.q + o.p * q, 2 * q * o.q);
}

namespace {

// The greatest integer not above p/q, q > 0.
big_int floor_of_fraction(const big_int& p, const big_int& q) {
	auto [f, r] = divmod(p, q);
	if (r.sign() < 0) f -= 1;
	return f;
}

// The fraction of least denominator strictly between lo and hi, lo < hi. An
// integer strictly inside is that fraction, the nearest to 0 when there are
// several. With none, both ends lie in [f, f + 1] for f = floor(lo), and the
// fraction is f + 1/y for the simplest y between 1/(hi - f) and 1/(lo - f):
// the continued fraction of the gap, which ends as Euclid's algorithm does.
qlt_rational simplest_fraction(const qlt_rational& lo, const qlt_rational& hi)
{
	const big_int f = floor_of_fraction(lo.p, lo.q);
	if ((f + 1) * hi.q < hi.p) {
		// the integers f + 1, ..., top lie inside
		big_int top = floor_of_fraction(hi.p, hi.q);
		if (top * hi.q == hi.p) top -= 1;
		return qlt_rational(f.sign() >= 0 ? f + 1
			: top.sign() < 0 ? top : big_int(0), 1);
	}
	const big_int lo_part = lo.p - f * lo.q;   // over lo.q, in [0, 1)
	const big_int hi_part = hi.p - f * hi.q;   // over hi.q, in (0, 1]
	const qlt_rational y_lo(hi.q, hi_part);
	const qlt_rational y = lo_part.sign() == 0
		? qlt_rational(floor_of_fraction(y_lo.p, y_lo.q) + 1, 1)
		: simplest_fraction(y_lo, qlt_rational(lo.q, lo_part));
	return qlt_rational(f * y.p + y.q, y.p);
}

} // namespace

std::optional<qlt_rational> qlt_rational::simplest_between(
	const qlt_rational& o) const
{
	if (!is_finite() || !o.is_finite() || !(*this < o)) return std::nullopt;
	return simplest_fraction(*this, o);
}

qlt_rational qlt_rational::between(const qlt_rational& o) const {
	if (auto s = simplest_between(o); s) return *s;
	return midpoint(o);
}

qlt_rational qlt_rational::add(const qlt_rational& o) const {
	if (q == o.q) return qlt_rational(p + o.p, q);
	return qlt_rational(p * o.q + o.p * q, q * o.q);
}

std::string qlt_rational::to_string() const {
	if (!sym.empty()) return sym;
	if (pos_inf) return "+inf";
	if (neg_inf) return "-inf";
	if (q == 1) return p.to_string();
	return p.to_string() + "/" + q.to_string();
}

// The largest exponent a decimal literal may carry (`1e10000`): its value
// is exact, and a larger one would build numbers of more digits than any
// specification needs.
static constexpr long long qlt_max_exponent = 10000;

// A decimal number with an optional sign, fraction and exponent, exactly:
// "12", "+3", "-1.5", ".5", "5.", "2e-3", "1.25E+2"; nullopt for any other
// text or an exponent beyond qlt_max_exponent.
static std::optional<std::pair<big_int, big_int>> qlt_parse_decimal(
	std::string_view t)
{
	size_t i = 0;
	bool negative = false;
	if (i < t.size() && (t[i] == '+' || t[i] == '-'))
		negative = t[i++] == '-';
	std::string digits;
	long long scale = 0; // digits after the point
	bool dot = false;
	for (; i < t.size(); ++i) {
		const char c = t[i];
		if (c == '.') {
			if (dot) return std::nullopt;
			dot = true;
		} else if (c >= '0' && c <= '9') {
			digits.push_back(c);
			if (dot) ++scale;
		} else break;
	}
	if (digits.empty()) return std::nullopt;
	long long exp = 0;
	if (i < t.size() && (t[i] == 'e' || t[i] == 'E')) {
		++i;
		bool eneg = false;
		if (i < t.size() && (t[i] == '+' || t[i] == '-'))
			eneg = t[i++] == '-';
		if (i == t.size()) return std::nullopt;
		for (; i < t.size(); ++i) {
			if (t[i] < '0' || t[i] > '9') return std::nullopt;
			exp = exp * 10 + (t[i] - '0');
			if (exp > qlt_max_exponent) return std::nullopt;
		}
		if (eneg) exp = -exp;
	}
	if (i != t.size()) return std::nullopt;
	big_int num = *big_int::from_string(digits), den = 1;
	if (negative) num = -num;
	const long long shift = exp - scale;
	if (shift > 0) num *= big_int::pow(10, (unsigned) shift);
	else den = big_int::pow(10, (unsigned) -shift);
	return std::make_pair(std::move(num), std::move(den));
}

bool qlt_rational::parse(const std::string& s, qlt_rational& out) {
	std::string t(exact_rational::trim(s));

	if (t == "+inf" || t == "inf") { out = make_pos_inf(); return true; }
	if (t == "-inf") { out = make_neg_inf(); return true; }

	// Named uninterpreted constant: identifier that is not a number
	if (!t.empty() && (std::isalpha((unsigned char)t[0]) || t[0] == '_')) {
		bool ok = true;
		for (char c : t)
			if (!std::isalnum((unsigned char)c) && c != '_') { ok = false; break; }
		if (ok) { out = make_sym(t); return true; }
	}

	// A qlt fraction takes a positive denominator only.
	if (auto sides = exact_rational::split_fraction(t);
		sides && !sides->second.empty() && sides->second[0] == '-')
		return false;
	// A decimal number, or a fraction a/b of two
	auto sides = exact_rational::split_fraction(t);
	auto a = qlt_parse_decimal(sides ? sides->first : std::string_view(t));
	if (!a) return false;
	if (!sides) {
		out = qlt_rational(std::move(a->first), std::move(a->second));
		return true;
	}
	auto b = qlt_parse_decimal(sides->second);
	if (!b || b->first.is_zero()) return false;
	out = qlt_rational(a->first * b->second, a->second * b->first);
	return true;
}

// --- semantic endpoint comparison ---

// `qlt_rational::operator<` is a canonical total order used for sorting,
// hashing and canonical forms: it places named constants after +inf.  That is
// NOT the order of Q.  A named constant denotes an unknown rational, so the
// only decidable facts about it are that it lies strictly between -inf and
// +inf and that it equals itself; its position relative to a specific
// rational, or to a differently-named constant, is unknown.
//
// Reading the canonical order as semantic would make `{c} & ~{c}` come out
// as `(c, +inf)`: `qlt_hi_min({c,CLOSED}, {+inf,OPEN})` would answer `+inf`
// because `c < +inf` is false canonically.
std::partial_ordering qlt_sem_cmp(const qlt_rational& a, const qlt_rational& b)
{
	if (a == b) return std::partial_ordering::equivalent;
	if (a.is_sym()) {
		if (b.is_neg_inf()) return std::partial_ordering::greater;
		if (b.is_pos_inf()) return std::partial_ordering::less;
		// vs a specific rational or another named constant
		return std::partial_ordering::unordered;
	}
	if (b.is_sym()) {
		if (a.is_neg_inf()) return std::partial_ordering::less;
		if (a.is_pos_inf()) return std::partial_ordering::greater;
		return std::partial_ordering::unordered;
	}
	// Both non-symbolic: the canonical order is the semantic one.
	return a < b ? std::partial_ordering::less
		     : std::partial_ordering::greater;
}

// --- interval helpers ---

// Does piece p contain point val (for overlap testing)?
// Pieces are intervals, so we check lo <= x < hi (or lo < x <= hi, etc.)
// For overlap detection we check if two intervals overlap at all.
// Intervals [a1,b1) and [a2,b2) overlap iff a1 < b2 and a2 < b1 (for half-open).
// For general bounds, intervals overlap iff not (b1 < a2 or b2 < a1).

// Returns: does the interval "include" point x as its left end?
// i.e., is x above the lo boundary?
// If either is a named constant the ordering is unknown → return false (conservative).
bool qlt_above_lo(const qlt_endpoint& lo, const qlt_rational& x) {
	if (lo.val.is_sym() || x.is_sym()) return false;
	if (lo.val.is_neg_inf()) return true;
	if (lo.bound == qlt_bound::CLOSED) return x >= lo.val;
	return x > lo.val;
}

bool qlt_below_hi(const qlt_endpoint& hi, const qlt_rational& x) {
	if (hi.val.is_sym() || x.is_sym()) return false;
	if (hi.val.is_pos_inf()) return true;
	if (hi.bound == qlt_bound::CLOSED) return x <= hi.val;
	return x < hi.val;
}

// Compare two endpoints as upper bounds: which is smaller?
// Returns true if a is semantically below b, or they sit at the same value but
// a is "tighter" (open < closed at the same point).  An undecidable comparison
// (symbolic endpoint) is not "less".
bool qlt_hi_less(const qlt_endpoint& a, const qlt_endpoint& b) {
	auto c = qlt_sem_cmp(a.val, b.val);
	if (c == std::partial_ordering::less)    return true;
	if (c == std::partial_ordering::greater) return false;
	if (c == std::partial_ordering::unordered) return false; // unknown
	// same val: OPEN upper < CLOSED upper (open endpoint excludes the point, so it's "lower")
	if (a.val.is_pos_inf()) return false;
	return (int)a.bound < (int)b.bound; // OPEN(0) < CLOSED(1)
}

// The lower endpoint that is further right (for intersection lower).
// `nullopt` when the two values are not semantically comparable.
std::optional<qlt_endpoint> qlt_lo_max(const qlt_endpoint& a, const qlt_endpoint& b) {
	auto c = qlt_sem_cmp(a.val, b.val);
	if (c == std::partial_ordering::unordered) return std::nullopt;
	if (c == std::partial_ordering::less)      return b;
	if (c == std::partial_ordering::greater)   return a;
	if (a.val.is_neg_inf()) return a;
	// same value: OPEN is more restrictive (excludes the point)
	return (a.bound == qlt_bound::OPEN) ? a : b;
}

// The upper endpoint that is further left (for intersection upper).
// `nullopt` when the two values are not semantically comparable.
std::optional<qlt_endpoint> qlt_hi_min(const qlt_endpoint& a, const qlt_endpoint& b) {
	auto c = qlt_sem_cmp(a.val, b.val);
	if (c == std::partial_ordering::unordered) return std::nullopt;
	if (c == std::partial_ordering::less)      return a;
	if (c == std::partial_ordering::greater)   return b;
	if (a.val.is_pos_inf()) return a;
	// same value: OPEN is more restrictive
	return (a.bound == qlt_bound::OPEN) ? a : b;
}

// The upper endpoint that is further right (for union upper)
qlt_endpoint qlt_hi_max(const qlt_endpoint& a, const qlt_endpoint& b) {
	if (qlt_hi_less(a, b)) return b;
	return a;
}

// Is interval empty? (lo >= hi in the sense that lo endpoint >= hi endpoint)
// When the two endpoints are not comparable (symbolic) the emptiness is
// unknown, and the piece is kept: this algebra over-approximates undecidable
// cases, because dropping a piece would turn a satisfiable constraint such as
// `x = {c} && 0 <= x <= 1` into a wrong UNSAT.
bool qlt_piece_emptiness_undecidable(const qlt_piece& p) {
	return qlt_sem_cmp(p.lo.val, p.hi.val) == std::partial_ordering::unordered;
}

bool qlt_piece_empty(const qlt_piece& p) {
	auto c = qlt_sem_cmp(p.lo.val, p.hi.val);
	if (c == std::partial_ordering::greater)   return true;
	if (c == std::partial_ordering::unordered) return false; // assume non-empty
	if (c == std::partial_ordering::equivalent) {
		// [c, c] with the same name is a valid singleton, as is [x, x];
		// an open bound at either end makes it empty, and ±inf is never
		// a member of the interval.
		if (p.lo.val.is_pos_inf() || p.lo.val.is_neg_inf()) return true;
		return !(p.lo.bound == qlt_bound::CLOSED && p.hi.bound == qlt_bound::CLOSED);
	}
	return false;
}

// Do two intervals overlap (share at least one point)?
// An undecidable endpoint comparison is not an overlap: `normalise` only
// merges pieces it can merge exactly, and leaving two pieces unmerged keeps
// the union exact (only the canonical form is lost).
bool qlt_pieces_overlap(const qlt_piece& a, const qlt_piece& b) {
	auto hi_above_lo = [](const qlt_endpoint& hi, const qlt_endpoint& lo) -> bool {
		auto c = qlt_sem_cmp(hi.val, lo.val);
		if (c == std::partial_ordering::less)      return false;
		if (c == std::partial_ordering::greater)   return true;
		if (c == std::partial_ordering::unordered) return false;
		if (hi.val.is_pos_inf() || hi.val.is_neg_inf()) return false;
		return hi.bound == qlt_bound::CLOSED && lo.bound == qlt_bound::CLOSED;
	};
	return hi_above_lo(a.hi, b.lo) && hi_above_lo(b.hi, a.lo);
}

// Are two intervals "adjacent" (touching but not overlapping)?
// Two pieces touching at the *same* named constant are adjacent -- that is
// what makes `{c} | ~{c}` collapse to top.
bool qlt_pieces_adjacent(const qlt_piece& a, const qlt_piece& b) {
	if (a.hi.val != b.lo.val) return false;
	if (a.hi.val.is_pos_inf() || a.hi.val.is_neg_inf()) return false;
	return (a.hi.bound == qlt_bound::OPEN && b.lo.bound == qlt_bound::CLOSED)
		|| (a.hi.bound == qlt_bound::CLOSED && b.lo.bound == qlt_bound::OPEN)
		|| (a.hi.bound == qlt_bound::CLOSED && b.lo.bound == qlt_bound::CLOSED);
}

// May the two pieces be merged into one?  Overlapping or adjacent is not
// enough: the merged piece takes min(lo) and max(hi), so both of those have to
// be decidable too.  `(-inf,0)` and `(-inf,c)` do overlap, but their union is
// `(-inf, max(0,c))`, which is not representable -- merging them would silently
// drop one of the two upper bounds.
bool qlt_pieces_mergeable(const qlt_piece& a, const qlt_piece& b) {
	if (!qlt_pieces_overlap(a, b) && !qlt_pieces_adjacent(a, b)) return false;
	return qlt_sem_cmp(a.lo.val, b.lo.val) != std::partial_ordering::unordered
		&& qlt_sem_cmp(a.hi.val, b.hi.val) != std::partial_ordering::unordered;
}

// Merge two mergeable (see qlt_pieces_mergeable) intervals
qlt_piece qlt_merge(const qlt_piece& a, const qlt_piece& b) {
	// lower bound = min(a.lo, b.lo)
	qlt_endpoint lo, hi;
	auto c = qlt_sem_cmp(a.lo.val, b.lo.val);
	if (c == std::partial_ordering::less) lo = a.lo;
	else if (c == std::partial_ordering::greater) lo = b.lo;
	else {
		// same val: CLOSED is more inclusive
		lo.val = a.lo.val;
		lo.bound = (a.lo.bound == qlt_bound::CLOSED || b.lo.bound == qlt_bound::CLOSED)
			? qlt_bound::CLOSED : qlt_bound::OPEN;
	}
	// upper bound = max(a.hi, b.hi)
	hi = qlt_hi_max(a.hi, b.hi);
	return qlt_piece{lo, hi};
}

// Intersection of two pieces; nullopt when the result is empty.
//
// When every endpoint comparison is decidable this is exact: [max(lo), min(hi)].
// When it is not -- a named constant against a specific rational, or two
// different names -- there is no representable exact answer, and the three
// available choices are not equal:
//   * inventing a mixed endpoint pair (`{c} & [0,1]` = `[c,1]`) yields a
//     set that is a subset of neither operand: always wrong;
//   * dropping the piece under-approximates, which would make
//     `x = {c} && 0 <= x <= 1` report UNSAT even though it holds for
//     c in [0,1] -- a silently wrong verdict;
//   * keeping one whole operand over-approximates (A & B is a subset of A), the
//     same conservative direction `qlt_piece_empty` already takes for symbolic
//     endpoints.
// We take the third.  The operand kept is the symbolic one -- it is the more
// specific description of the two, so `{c} & [0,1]` = `{c}`, the correct
// over-approximation of "{c} if c in [0,1], else bot".  If both are symbolic
// we keep the canonically smaller piece so that `&` stays commutative.
// Nothing decidable is lost by this: `({c} & [0,1]) & ~{c}` still collapses to
// bot through the exact equal-name path.
//
// Over-approximation is not closed under complement: an exact `operator~` of
// an over-approximated set under-approximates. `~({c} & [0,1])` computed as
// `~{c}` = `(-inf,c) | (c,+inf)` would make `x = {c} && ~({c} & [0,1])`
// collapse to bot -- a wrong UNSAT -- whereas the true complement is all of
// Q when c is outside [0,1]. The value therefore carries an `inexact` flag
// (qlt::inexact): `operator&` sets it whenever this branch fires (or a
// produced piece has undecidable emptiness), `|` and `&` propagate it, and
// `operator~` answers an inexact `top` for an inexact operand, which keeps
// every derived value an over-approximation. The result is one-sided: never a
// wrong UNSAT, possibly a wrong SAT on undecidable comparisons -- the same
// direction `qlt_piece_empty` already takes. Exact treatment needs case
// splits (or a constraint store), which this representation cannot express.
std::optional<qlt_piece> qlt_piece_intersect(const qlt_piece& a, const qlt_piece& b)
{
	auto lo = qlt_lo_max(a.lo, b.lo);
	auto hi = qlt_hi_min(a.hi, b.hi);
	if (lo && hi) {
		qlt_piece p{*lo, *hi};
		if (qlt_piece_empty(p)) return std::nullopt;
		return p;
	}
	const bool a_sym = a.lo.val.is_sym() || a.hi.val.is_sym();
	const bool b_sym = b.lo.val.is_sym() || b.hi.val.is_sym();
	// An undecidable comparison always involves a symbolic endpoint, so at
	// least one of the two flags is set here.
	if (a_sym && !b_sym) return a;
	if (b_sym && !a_sym) return b;
	if (a.lo.val != b.lo.val) return (a.lo.val < b.lo.val) ? a : b;
	return (a.hi.val < b.hi.val) ? a : b;
}

// --- qlt ---

qlt qlt::top() {
	qlt_piece p;
	p.lo = qlt_endpoint{ qlt_rational::make_neg_inf(), qlt_bound::OPEN };
	p.hi = qlt_endpoint{ qlt_rational::make_pos_inf(), qlt_bound::OPEN };
	return qlt{{ p }};
}

bool qlt::is_full() const {
	return pieces.size() == 1
		&& pieces[0].lo.val.is_neg_inf()
		&& pieces[0].hi.val.is_pos_inf();
}

bool qlt::operator<(const qlt& o) const {
	if (pieces.size() != o.pieces.size())
		return pieces.size() < o.pieces.size();
	for (size_t i = 0; i < pieces.size(); ++i) {
		if (pieces[i].lo.val != o.pieces[i].lo.val)
			return pieces[i].lo.val < o.pieces[i].lo.val;
		if (pieces[i].lo.bound != o.pieces[i].lo.bound)
			return (int)pieces[i].lo.bound < (int)o.pieces[i].lo.bound;
		if (pieces[i].hi.val != o.pieces[i].hi.val)
			return pieces[i].hi.val < o.pieces[i].hi.val;
		if (pieces[i].hi.bound != o.pieces[i].hi.bound)
			return (int)pieces[i].hi.bound < (int)o.pieces[i].hi.bound;
	}
	return false;
}

std::strong_ordering qlt::operator<=>(const qlt& o) const {
	if (*this == o) return std::strong_ordering::equal;
	return *this < o ? std::strong_ordering::less : std::strong_ordering::greater;
}

qlt qlt::operator|(const qlt& o) const {
	std::vector<qlt_piece> ps;
	ps.reserve(pieces.size() + o.pieces.size());
	for (auto& p : pieces) ps.push_back(p);
	for (auto& p : o.pieces) ps.push_back(p);
	qlt r = normalise(std::move(ps));
	r.inexact = r.inexact || inexact || o.inexact;
	return r;
}

qlt qlt::operator&(const qlt& o) const {
	// Pairwise rather than the usual sorted merge-sweep: the sweep advances
	// by comparing upper endpoints, and with symbolic endpoints that
	// comparison can be undecidable, so it would skip pairs and silently
	// drop pieces (`({c} | {d}) & [0,1]` would lose `{d}`).  Both operands
	// hold a handful of pieces, so the quadratic pass costs nothing, and
	// `normalise` restores sortedness and merges what is mergeable.
	std::vector<qlt_piece> result;
	result.reserve(pieces.size() * o.pieces.size());
	bool approx = inexact || o.inexact;
	for (const auto& p : pieces)
		for (const auto& q : o.pieces)
			if (auto r = qlt_piece_intersect(p, q); r) {
				// The over-approximating branch of qlt_piece_intersect
				// returns a whole operand; an exact intersection is
				// the pointwise max/min of the endpoints, so any
				// result that is not that (or whose emptiness is
				// undecidable) marks the value inexact.
				const bool exact_lo = qlt_lo_max(p.lo, q.lo).has_value();
				const bool exact_hi = qlt_hi_min(p.hi, q.hi).has_value();
				if (!exact_lo || !exact_hi
					|| qlt_piece_emptiness_undecidable(*r))
					approx = true;
				result.push_back(*r);
			}
	qlt res = normalise(std::move(result));
	res.inexact = res.inexact || approx;
	return res;
}

bool qlt_pieces_unordered(const qlt& q) {
	for (const auto& p : q.pieces)
		if (qlt_piece_emptiness_undecidable(p)) return true;
	for (size_t i = 0; i + 1 < q.pieces.size(); ++i)
		if (qlt_sem_cmp(q.pieces[i].hi.val, q.pieces[i + 1].lo.val)
			== std::partial_ordering::unordered) return true;
	return false;
}

qlt qlt::operator~() const {
	if (pieces.empty()) return top();
	// Complementing an over-approximation exactly would under-approximate
	// (see qlt_piece_intersect); `top` is the smallest over-approximation
	// of the complement this representation can state. So are the gaps
	// between pieces whose order is unknown.
	if (inexact || qlt_pieces_unordered(*this)) {
		qlt t = top();
		t.inexact = true;
		return t;
	}
	std::vector<qlt_piece> result;
	// Start from -inf
	qlt_endpoint cur{ qlt_rational::make_neg_inf(), qlt_bound::OPEN };
	for (auto& p : pieces) {
		// gap from cur to p.lo
		qlt_endpoint new_hi{ p.lo.val,
			p.lo.bound == qlt_bound::CLOSED ? qlt_bound::OPEN : qlt_bound::CLOSED };
		qlt_piece gap{cur, new_hi};
		if (!qlt_piece_empty(gap)) result.push_back(gap);
		// next cur = just after p.hi
		cur = qlt_endpoint{ p.hi.val,
			p.hi.bound == qlt_bound::CLOSED ? qlt_bound::OPEN : qlt_bound::CLOSED };
	}
	// gap from last piece to +inf
	qlt_endpoint end{ qlt_rational::make_pos_inf(), qlt_bound::OPEN };
	qlt_piece tail{cur, end};
	if (!qlt_piece_empty(tail)) result.push_back(tail);
	return qlt{std::move(result)};
}

qlt qlt::operator^(const qlt& o) const {
	return (*this | o) & ~(*this & o);
}

std::string qlt::to_string() const {
	if (pieces.empty()) return "bot";
	if (is_full()) return "top";
	std::string s;
	for (size_t i = 0; i < pieces.size(); ++i) {
		if (i > 0) s += " | ";
		const auto& lo = pieces[i].lo;
		const auto& hi = pieces[i].hi;
		// Display singleton [c, c] (specific or symbolic) as just "c"
		if (lo.bound == qlt_bound::CLOSED && hi.bound == qlt_bound::CLOSED
		    && lo.val == hi.val && (lo.val.is_finite() || lo.val.is_sym()))
		{
			s += lo.val.to_string();
		} else {
			s += (lo.bound == qlt_bound::CLOSED ? "[" : "(");
			s += lo.val.to_string() + ", " + hi.val.to_string();
			s += (hi.bound == qlt_bound::CLOSED ? "]" : ")");
		}
	}
	return s;
}

// Build a normalised (sorted, merged) list from an unsorted set of pieces
qlt qlt::normalise(std::vector<qlt_piece> ps) {
	if (ps.empty()) return {};
	// remove empty pieces
	ps.erase(std::remove_if(ps.begin(), ps.end(), qlt_piece_empty), ps.end());
	if (ps.empty()) return {};
	// Sort by lower bound, in the canonical order.  The upper bound is a
	// tie-break rather than an afterthought: it makes the order total, so
	// structurally identical pieces always end up adjacent and get merged
	// below even when several pieces share a lower endpoint.
	std::sort(ps.begin(), ps.end(), [](const qlt_piece& a, const qlt_piece& b) {
		if (a.lo.val != b.lo.val) return a.lo.val < b.lo.val;
		// CLOSED lower bound comes first (further left)
		if (a.lo.bound != b.lo.bound)
			return (int)a.lo.bound > (int)b.lo.bound; // CLOSED=1 > OPEN=0
		if (a.hi.val != b.hi.val) return a.hi.val < b.hi.val;
		// OPEN upper bound comes first (further left)
		return (int)a.hi.bound < (int)b.hi.bound;
	});
	std::vector<qlt_piece> norm;
	norm.push_back(ps[0]);
	for (size_t k = 1; k < ps.size(); ++k) {
		auto& last = norm.back();
		// Structurally identical pieces always merge (that is what makes
		// `{c} | {c}` idempotent); beyond that only pieces whose union is
		// representable do -- see qlt_pieces_mergeable.
		if (last == ps[k] || qlt_pieces_mergeable(last, ps[k])) {
			last = qlt_merge(last, ps[k]);
		} else {
			norm.push_back(ps[k]);
		}
	}
	return qlt{std::move(norm)};
}

// --- parsing helpers ---

result<qlt> qlt_eval_interval(
	const qlt_parser::tree::traverser& interval_node)
{
	result<qlt> r;
	using tt = qlt_parser::tree::traverser;
	using type = qlt_parser::nonterminal;

	auto children = (interval_node | tt::children)();

	std::vector<std::string> endpoints;
	qlt_bound lo_b = qlt_bound::OPEN, hi_b = qlt_bound::OPEN;
	bool found_bracket = false;

	for (auto& child : children) {
		auto child_nt = child | tt::nonterminal;
		if      (child_nt == type::interval_cc) { lo_b = qlt_bound::CLOSED; hi_b = qlt_bound::CLOSED; found_bracket = true; }
		else if (child_nt == type::interval_co) { lo_b = qlt_bound::CLOSED; hi_b = qlt_bound::OPEN;   found_bracket = true; }
		else if (child_nt == type::interval_oc) { lo_b = qlt_bound::OPEN;   hi_b = qlt_bound::CLOSED; found_bracket = true; }
		else if (child_nt == type::interval_oo) { lo_b = qlt_bound::OPEN;   hi_b = qlt_bound::OPEN;   found_bracket = true; }
		else {
			auto ep = child | tt::terminals;
			if (!ep.empty()) endpoints.push_back(ep);
		}
	}

	if (endpoints.size() < 2 || !found_bracket)
		return r.with_error(code::parse_error,
			"qlt interval needs a bracket and two endpoints");

	qlt_rational lo_r, hi_r;
	for (size_t i = 0; i < 2; ++i)
		if (!qlt_rational::parse(endpoints[i], i ? hi_r : lo_r))
			return r.with_error(code::parse_error,
				"Not a rational or a name in a qlt interval",
				{{label::value, endpoints[i]}});

	// An infinity is never a member, so its bound is open whatever the
	// bracket: [-inf, 0] and (-inf, 0] are one constant.
	if (lo_r.is_neg_inf() || lo_r.is_pos_inf()) lo_b = qlt_bound::OPEN;
	if (hi_r.is_neg_inf() || hi_r.is_pos_inf()) hi_b = qlt_bound::OPEN;

	// Two rationals are ordered, and so is a name against itself: (c,c),
	// [c,c) and (c,c] are empty whatever c is. Two different names, or a
	// name and a rational, are ordered only by their values.
	const bool ordered = (!lo_r.is_sym() && !hi_r.is_sym())
		|| (lo_r.is_sym() && hi_r.is_sym() && lo_r == hi_r);
	if (ordered
		&& (hi_r < lo_r || (lo_r == hi_r && !(lo_b == qlt_bound::CLOSED
			&& hi_b == qlt_bound::CLOSED))))
		return r.with_error(code::parse_error,
			"Empty qlt interval",
			{{label::value, endpoints[0] + ", " + endpoints[1]}});

	return r.with_value(qlt{{ { qlt_endpoint{lo_r, lo_b},
		qlt_endpoint{hi_r, hi_b} } }});
}

result<qlt> qlt_eval_parse_tree(
	const qlt_parser::tree::traverser& t)
{
	using tt = qlt_parser::tree::traverser;
	using type = qlt_parser::nonterminal;

	result<qlt> r;
	auto n  = t | tt::only_child;
	auto nt = n | tt::nonterminal;

	auto eval_singleton = [](const tt& singleton) -> result<qlt> {
		result<qlt> v;
		auto s = singleton | tt::terminals;
		qlt_rational val;
		if (!qlt_rational::parse(s, val))
			return v.with_error(code::parse_error,
				"Not a rational or a name as a qlt singleton",
				{{label::value, s}});
		if (val.is_pos_inf() || val.is_neg_inf())
			return v.with_error(code::parse_error,
				"An infinity is not a qlt singleton",
				{{label::value, s}});
		return v.with_value(qlt{{ {
			qlt_endpoint{val, qlt_bound::CLOSED},
			qlt_endpoint{val, qlt_bound::CLOSED}
		}}});
	};

	switch (nt) {
	case type::qlt_top:
		return r.with_value(qlt::top());

	case type::qlt_bot:
		return r.with_value(qlt::bottom());

	case type::qlt_singleton: {
		auto children = (n | tt::children)();
		if (children.empty())
			return r.with_error(code::parse_error, "Empty qlt singleton");
		return eval_singleton(children[0]);
	}

	case type::qlt_interval: {
		auto children = (n | tt::children)();
		if (children.empty())
			return r.with_error(code::parse_error, "Empty qlt interval");
		return qlt_eval_interval(children[0]);
	}

	case type::qlt_union: {
		// qlt_union children = [interval or singleton, qlt]
		auto children = (n | tt::children)();
		if (children.size() < 2)
			return r.with_error(code::parse_error,
				"qlt union needs two operands");

		// A leading `top` or `bot` is the keyword it is at the tail of a
		// union, not a name.
		const bool singleton = (children[0] | tt::nonterminal) == type::singleton;
		const std::string first = singleton
			? std::string(children[0] | tt::terminals) : std::string();
		if (first == "top") return r.with_value(qlt::top());
		if (first == "bot" || first == "bottom")
			return qlt_eval_parse_tree(children[1]);
		TAU_TRY(auto left, singleton ? eval_singleton(children[0])
			: qlt_eval_interval(children[0]));
		TAU_TRY(auto right, qlt_eval_parse_tree(children[1]));

		return r.with_value(left | right);
	}

	default:
		return r.with_error(code::internal_error,
			"Unknown qlt node type",
			{{label::value, qlt_parser::instance().name(nt)}});
	}
}

// --- stream output ---

std::ostream& operator<<(std::ostream& os, const qlt& q) {
	return os << q.to_string();
}

// --- free functions expected by the dispatcher ---

bool is_qlt_zero(const qlt& x) { return x.is_empty(); }
bool is_qlt_one(const qlt& x) { return x.is_full(); }
qlt normalize_qlt(const qlt& x) { return x; }
tref simplify_qlt_symbol(tref sym) { return sym; }
tref simplify_qlt_term(tref t) { return t; }

qlt qlt_splitter(const qlt& x, splitter_type /*st*/) {
	if (x.is_empty()) return qlt::bottom();
	// An over-approximation holds points outside its value, so no cut of
	// it is known to lie inside that value: x is the only element known
	// to be below itself.
	if (x.inexact) return x;
	const auto& p = x.pieces[0];

	auto lo_val = p.lo.val;
	auto hi_val = p.hi.val;
	// A named endpoint ranges over all of Q, so no rational is known to lie
	// on its inner side: the piece is the only part known to be inside x.
	if (lo_val.is_sym() || hi_val.is_sym()) return qlt{{ p }};

	if (lo_val.is_neg_inf() && hi_val.is_pos_inf()) {
		// Full piece — return (-1, 0)
		return qlt{{ { qlt_endpoint{qlt_rational(-1,1), qlt_bound::OPEN},
		                  qlt_endpoint{qlt_rational(0,1),  qlt_bound::OPEN} } }};
	}

	if (lo_val.is_neg_inf()) {
		// Take (-inf, hi - 1)
		auto mid = hi_val.add(qlt_rational(-1, 1));
		return qlt{{ { qlt_endpoint{qlt_rational::make_neg_inf(), qlt_bound::OPEN},
		                  qlt_endpoint{mid, qlt_bound::OPEN} } }};
	}

	if (hi_val.is_pos_inf()) {
		// Take [lo, lo + 1)
		auto mid = lo_val.add(qlt_rational(1, 1));
		return qlt{{ { p.lo,
		                  qlt_endpoint{mid, qlt_bound::OPEN} } }};
	}

	// Both finite: use midpoint
	auto mid = lo_val.midpoint(hi_val);
	// If lo == mid or mid == hi (degenerate), just return the piece
	if (mid <= lo_val || mid >= hi_val)
		return qlt{{ p }};

	return qlt{{ { p.lo, qlt_endpoint{mid, qlt_bound::OPEN} } }};
}

qlt qlt_splitter_one() {
	// A fixed non-zero, non-full element: (0, 1)
	return qlt{{ { qlt_endpoint{qlt_rational(0,1), qlt_bound::OPEN},
	                  qlt_endpoint{qlt_rational(1,1), qlt_bound::OPEN} } }};
}

} // namespace idni::tau_lang
