// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include <cctype> // isalpha/isalnum used below
#include <limits>
#include "qlt.h"
#include "boolean_algebras/exact_rational.h"

namespace idni::tau_lang {

const char* const qlt_not_a_point_message = "A qlt constant holds one "
	"rational. Use qint for sets of [a,b) intervals, or compare the point "
	"with the endpoints.";

// The refusal of top, bot and bottom, and of a set with one of them as an
// end. They name the greatest and the least element of a Boolean algebra; a
// qlt value is a point of a dense order, which has neither. Nothing here may
// advise a form that is refused itself: `{top}:qlt`, or a comparison with
// top.
static const char* const qlt_no_top_message = "A qlt constant holds one "
	"rational. The type qlt is not a Boolean algebra, so it has no top and "
	"no bottom. Use qint for sets of rationals, where top is all of them and "
	"bot is none.";

// The refusal of a set with an infinite end or part: a comparison with an
// infinity is refused too (`{inf}:qlt`), so it is not advised.
static const char* const qlt_no_infinity_message = "A qlt constant holds one "
	"rational, and an infinity is none. Use qint for sets of rationals, rays "
	"among them.";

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

// The greatest integer not above p/q, q > 0.
static big_int qlt_floor_div(const big_int& p, const big_int& q) {
	big_int f = p / q;
	if (p.sign() < 0 && !(p % q).is_zero()) f -= 1;
	return f;
}

std::optional<qlt_rational> qlt_rational::simplest_between(
	const qlt_rational& o) const
{
	if (!is_finite() || !o.is_finite() || !(*this < o)) return std::nullopt;
	// lo = lp/lq < hi = hp/hq, denominators positive. Each round either
	// finds an integer strictly inside, or writes the gap as f + 1/y with
	// y strictly between 1/(hi - f) and 1/(lo - f) and goes on with y: the
	// partial quotients of the continued fraction, as in Euclid's
	// algorithm, kept unreduced until the end.
	big_int lp = p, lq = q, hp = o.p, hq = o.q;
	std::vector<big_int> parts;
	big_int last;
	for (bool top = true;; top = false) {
		const big_int f = qlt_floor_div(lp, lq);
		const big_int f1 = f + 1;
		if (f1 * hq < hp) {
			// integers lie strictly inside; at the top the one nearest
			// to 0, inside a quotient (always positive) the least
			if (top && f.sign() < 0) {
				big_int t = qlt_floor_div(hp, hq);
				if (t * hq == hp) t -= 1;
				last = t.sign() < 0 ? t : big_int(0);
			} else last = f1;
			break;
		}
		parts.push_back(f);
		const big_int lr = lp - f * lq; // lo - f = lr/lq in [0, 1)
		const big_int hr = hp - f * hq; // hi - f = hr/hq in (0, 1]
		if (lr.is_zero()) {
			// y above hq/hr only: the least integer above it
			last = qlt_floor_div(hq, hr) + 1;
			break;
		}
		// y strictly between hq/hr and lq/lr
		big_int nlp = hq, nlq = hr, nhp = lq, nhq = lr;
		lp = std::move(nlp), lq = std::move(nlq);
		hp = std::move(nhp), hq = std::move(nhq);
	}
	big_int P = std::move(last), Q = 1;
	for (auto it = parts.rbegin(); it != parts.rend(); ++it) {
		big_int np = *it * P + Q;
		Q = std::move(P);
		P = std::move(np);
	}
	return qlt_rational(std::move(P), std::move(Q));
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

bool qlt_rational::parse(const std::string& s, qlt_rational& out) {
	std::string t(exact_rational::trim(s));

	// The spellings of qint. A spelling missing here would be read as a name
	// below: were `{infinity}:qlt` a named point, `sat {infinity}:qlt < {0}:qlt`
	// would be T.
	if (t == "+inf" || t == "inf" || t == "+infinity" || t == "infinity")
		{ out = make_pos_inf(); return true; }
	if (t == "-inf" || t == "-infinity")
		{ out = make_neg_inf(); return true; }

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
	auto f = exact_rational::parse_big_number(t);
	if (!f) return false;
	out = qlt_rational(std::move(f->first), std::move(f->second));
	return true;
}

// The greatest integer not above r (r.q > 0).
static qlt_rational qlt_floor_int(const qlt_rational& r) {
	return qlt_rational(qlt_floor_div(r.p, r.q), 1);
}

std::optional<qlt_rational> qlt_pick_point(
	const std::optional<qlt_rational>& lo,
	const std::optional<qlt_rational>& hi,
	const std::vector<qlt_rational>& used)
{
	// only numeric bounds: a named point or an infinity has no place.
	// A named point in use is refused too: its value is not known, so no
	// pick is known to differ from it (c may be 0).
	if ((lo && !lo->is_finite()) || (hi && !hi->is_finite()))
		return std::nullopt;
	for (const auto& u : used) if (u.is_sym()) return std::nullopt;
	auto is_used = [&](const qlt_rational& r) {
		return std::find(used.begin(), used.end(), r) != used.end();
	};
	auto inside = [&](const qlt_rational& r) {
		return (!lo || *lo < r) && (!hi || r < *hi);
	};
	qlt_rational c = lo
		? qlt_floor_int(*lo).add(qlt_rational(1, 1))
		: hi ? qlt_floor_int(*hi).add(qlt_rational(hi->q == 1 ? -1 : 0, 1))
		: qlt_rational(0, 1);
	const qlt_rational step(lo || !hi ? 1 : -1, 1);
	for (size_t i = 0; i <= used.size() && inside(c); ++i, c = c.add(step))
		if (!is_used(c)) return c;
	// An unbounded side has a free integer among the first ones past it;
	// bounded on both sides, take the simplest rational of the gap, and
	// when it is in use the simplest of each part beside it, breadth
	// first. Each value in use splits one gap, so at most 2 |used| + 1
	// gaps are looked at.
	if (!lo || !hi) return std::nullopt;
	std::vector<std::pair<qlt_rational, qlt_rational>> gaps{ { *lo, *hi } };
	for (size_t k = 0; k < gaps.size(); ++k) {
		const auto [a, b] = gaps[k];
		auto m = a.simplest_between(b);
		if (!m) continue;
		if (!is_used(*m)) return m;
		gaps.push_back({ a, *m });
		gaps.push_back({ *m, b });
	}
	return std::nullopt;
}


// --- semantic endpoint comparison ---

// `qlt_rational::operator<` is a canonical total order used for sorting,
// hashing and canonical forms: it places named constants after +inf.  That is
// NOT the order of Q.  A named constant denotes an unknown rational, so the
// only decidable facts about it are that it lies strictly between -inf and
// +inf and that it equals itself; its position relative to a specific
// rational, or to a differently-named constant, is unknown.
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

std::strong_ordering qlt::operator<=>(const qlt& o) const {
	if (*this == o) return std::strong_ordering::equal;
	return *this < o ? std::strong_ordering::less : std::strong_ordering::greater;
}

// --- parsing helpers ---

// The words the grammar reads as a set and never as the name of a point:
// `{top}:qlt` is refused, so no message may advise writing it.
static bool qlt_reserved_word(const std::string& name) {
	return name == "top" || name == "bot" || name == "bottom";
}

// Whether the parse node @p x holds top, bot or bottom: the keyword of a
// qlt_top or qlt_bot node, or a singleton or an end spelled so. The nodes
// say it, not the text: a keyword keeps no terminals (the grammar trims
// them), and the terminals of a union run together (`top | 1/0` reads
// `top1/0`).
static bool qlt_holds_set_word(const qlt_parser::tree::traverser& x) {
	using tt = qlt_parser::tree::traverser;
	using type = qlt_parser::nonterminal;
	const auto nt = x | tt::nonterminal;
	if (nt == type::qlt_top || nt == type::qlt_bot) return true;
	if (nt == type::singleton || nt == type::endpoint)
		return qlt_reserved_word(std::string(x | tt::terminals));
	for (const auto& c : (x | tt::children)())
		if (qlt_holds_set_word(c)) return true;
	return false;
}

// Whether the parse node @p x holds an infinity: a singleton or an end that
// reads as +inf or -inf, or the name minf, which is kept for one.
static bool qlt_holds_infinity(const qlt_parser::tree::traverser& x) {
	using tt = qlt_parser::tree::traverser;
	using type = qlt_parser::nonterminal;
	const auto nt = x | tt::nonterminal;
	if (nt == type::singleton || nt == type::endpoint) {
		qlt_rational v;
		return qlt_rational::parse(std::string(x | tt::terminals), v)
			&& (v.is_pos_inf() || v.is_neg_inf()
				|| (v.is_sym() && v.sym == "minf"));
	}
	for (const auto& c : (x | tt::children)())
		if (qlt_holds_infinity(c)) return true;
	return false;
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
		// minf is kept for an infinity, as inf is one: a name minf
		// now would change its meaning if infinities are ever added
		if (val.is_pos_inf() || val.is_neg_inf()
			|| (val.is_sym() && val.sym == "minf"))
			return v.with_error(code::parse_error,
				"An infinity is not a qlt singleton",
				{{label::value, s}});
		return v.with_value(qlt{std::move(val)});
	};

	switch (nt) {
	case type::qlt_singleton: {
		auto children = (n | tt::children)();
		if (children.empty())
			return r.with_error(code::parse_error, "Empty qlt singleton");
		return eval_singleton(children[0]);
	}

	// A qlt value is one rational: the grammar still reads the set forms
	// of the earlier language, so that they are refused with a hint.
	case type::qlt_interval: {
		// a closed interval of one point, [2,2], names that point:
		// refused too (interval syntax is for qint), saying how to
		// write the point, unless that writing is refused itself
		// ([top,top]: `{top}:qlt` is a set word, not a name)
		// the interval node holds its two endpoints and the label of
		// its brackets (interval_cc for [a, b])
		auto iv = n | tt::only_child;
		std::vector<tt> ends;
		bool closed = false;
		for (const auto& c : (iv | tt::children)()) {
			const auto cnt = c | tt::nonterminal;
			if (cnt == type::endpoint) ends.push_back(c);
			else if (cnt == type::interval_cc) closed = true;
		}
		// an end that is top, bot or bottom: neither the point nor a
		// comparison with the ends can be advised
		for (const auto& e : ends) {
			qlt_rational v;
			if (qlt_rational::parse(e | tt::terminals, v)
				&& v.is_sym() && qlt_reserved_word(v.sym))
				return r.with_error(code::parse_error,
					qlt_no_top_message);
		}
		// an infinite end: a comparison with it is refused as well
		if (qlt_holds_infinity(n))
			return r.with_error(code::parse_error,
				qlt_no_infinity_message);
		if (closed) {
			qlt_rational a, b;
			if (ends.size() == 2
				&& qlt_rational::parse(ends[0] | tt::terminals, a)
				&& qlt_rational::parse(ends[1] | tt::terminals, b)
				&& a == b && (a.is_finite()
					|| (a.is_sym() && a.sym != "minf")))
			{
				const std::string pt = a.to_string();
				return r.with_error(code::parse_error,
					"A qlt constant holds one rational: write "
					"the point as {" + pt + "}:qlt. Interval "
					"syntax is for sets of the type qint.");
			}
		}
		return r.with_error(code::parse_error, qlt_not_a_point_message);
	}
	// top, bot and bottom are elements of a Boolean algebra, and qlt is
	// none: they stay refused (infinities, if they are ever added, are
	// spelled inf and minf, not top and bot)
	case type::qlt_top:
	case type::qlt_bot:
		return r.with_error(code::parse_error, qlt_no_top_message);
	case type::qlt_union:
		// a union with top, bot or bottom in it: comparing the point with
		// its parts is no advice either
		return r.with_error(code::parse_error, qlt_holds_set_word(n)
			? qlt_no_top_message : qlt_holds_infinity(n)
			? qlt_no_infinity_message : qlt_not_a_point_message);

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

} // namespace idni::tau_lang
