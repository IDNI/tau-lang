// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include <algorithm>
#include <ostream>
#include <vector>

#include "qint.h"
#include "global_limits.h"
#include "boolean_algebras/exact_rational.h"

namespace idni::tau_lang {

// =============================================================================
// qint_rational — exact endpoints
// =============================================================================

namespace {

// The exact rational num/den in lowest terms, or nullopt when den is 0.
std::optional<qint_rational> make_rational(big_int num, big_int den) {
	if (den.is_zero()) return std::nullopt;
	if (den.sign() < 0) num = -num, den = -den;
	// gcd is 0 only for 0/0, excluded above
	if (big_int g = gcd(num, den); g > 1) num /= g, den /= g;
	qint_rational r;
	r.p = std::move(num), r.q = std::move(den);
	return r;
}

// The exact rational num/den in lowest terms; den is not 0.
qint_rational exact(big_int num, big_int den) {
	return *make_rational(std::move(num), std::move(den));
}

// a + b for finite a and an integer b, exactly.
qint_rational add_int(const qint_rational& a, long long b) {
	return exact(a.p + big_int(b) * a.q, a.q);
}

// The midpoint of two finite rationals, exactly.
qint_rational midpoint(const qint_rational& a, const qint_rational& b) {
	return exact(a.p * b.q + b.p * a.q, 2 * a.q * b.q);
}

} // namespace

std::optional<qint_rational> qint_rational::fraction(big_int num,
	big_int den)
{
	return make_rational(std::move(num), std::move(den));
}

std::strong_ordering qint_rational::operator<=>(
	const qint_rational& o) const
{
	if (is_inf() || o.is_inf()) {
		// -inf < finite < +inf; an infinity's p is its sign
		const int a = is_inf() ? p.sign() : 0;
		const int b = o.is_inf() ? o.p.sign() : 0;
		return a <=> b;
	}
	// q and o.q are positive
	if (q == o.q) return p <=> o.p;
	return p * o.q <=> o.p * q;
}

// =============================================================================
// qint_detail — endpoint parsing and formatting
// =============================================================================

namespace qint_detail {

bool parse_endpoint(const std::string& s, qint_rational& out) {
	auto t = exact_rational::trim(s);
	if (t.empty()) return false;

	if (t == "+inf" || t == "inf" || t == "+infinity" || t == "infinity")
		{ out = qint_rational::pos_inf(); return true; }
	if (t == "-inf" || t == "-infinity")
		{ out = qint_rational::neg_inf(); return true; }

	auto f = exact_rational::parse_big_number(t);
	if (!f) return false;
	out = exact(std::move(f->first), std::move(f->second));
	return true;
}

std::string endpoint_to_string(const qint_rational& v) {
	if (v.is_inf()) return v.p.sign() > 0 ? "+inf" : "-inf";
	if (v.q == 1) return v.p.to_string();
	const std::string fraction = v.p.to_string() + "/" + v.q.to_string();
	// A denominator of the form 2^a 5^b terminates in decimal.
	big_int d = v.q;
	size_t twos = 0, fives = 0;
	while ((d % 2).is_zero()) d /= 2, ++twos;
	while ((d % 5).is_zero()) d /= 5, ++fives;
	if (d != 1) return fraction;
	// p / (2^twos 5^fives) == p 2^(digits-twos) 5^(digits-fives) / 10^digits
	const size_t digits = std::max(twos, fives);
	const big_int scaled = v.p * big_int::pow(2, (unsigned) (digits - twos))
		* big_int::pow(5, (unsigned) (digits - fives));
	// A decimal of more digits than a 64-bit literal held prints as the
	// shorter fraction, as it did then; both read back exactly.
	const big_int mag = abs(scaled);
	if (mag > big_int::pow(2, 123)) return fraction;
	return exact_rational::place_decimal_point(mag.to_string(), digits,
		scaled.sign() < 0);
}

} // namespace qint_detail

// =============================================================================
// qint — member function implementations
// =============================================================================

qint qint::bottom() { return {}; }

qint qint::top() {
	return qint{{ {qint_rational::neg_inf(), qint_rational::pos_inf()} }};
}

bool qint::is_full() const noexcept {
	if (intervals.size() != 1) return false;
	auto it = intervals.begin();
	return it->first.is_neg_inf() && it->second.is_pos_inf();
}

bool qint::operator==(const qint& o) const {
	return intervals == o.intervals;
}
bool qint::operator!=(const qint& o) const { return !(*this == o); }
bool qint::operator==(bool b)        const noexcept { return b ? is_full() : is_empty(); }
bool qint::operator!=(bool b)        const noexcept { return !(*this == b); }

bool qint::operator<(const qint& o) const {
	return intervals < o.intervals;
}

std::strong_ordering qint::operator<=>(const qint& o) const {
	if (*this == o) return std::strong_ordering::equal;
	return *this < o ? std::strong_ordering::less : std::strong_ordering::greater;
}

qint qint::operator|(const qint& o) const {
	auto merged = intervals;
	for (auto& [lo, hi] : o.intervals) {
		auto it = merged.find(lo);
		if (it != merged.end()) it->second = std::max(it->second, hi);
		else merged[lo] = hi;
	}
	return normalize_map(std::move(merged));
}

qint qint::operator&(const qint& o) const {
	std::map<qint_rational, qint_rational> result;
	auto i = intervals.begin(), j = o.intervals.begin();
	while (i != intervals.end() && j != o.intervals.end()) {
		qint_rational lo = std::max(i->first,  j->first);
		qint_rational hi = std::min(i->second, j->second);
		if (lo < hi) result[lo] = hi;
		if      (i->second < j->second) ++i;
		else if (j->second < i->second) ++j;
		else { ++i; ++j; }
	}
	return qint{std::move(result)};
}

qint qint::operator~() const {
	if (intervals.empty()) return top();
	std::map<qint_rational, qint_rational> result;
	qint_rational cur = qint_rational::neg_inf();
	for (auto& [lo, hi] : intervals) {
		if (cur < lo) result[cur] = lo;
		cur = hi;
	}
	if (!cur.is_pos_inf()) result[cur] = qint_rational::pos_inf();
	return qint{std::move(result)};
}

qint qint::operator^(const qint& o) const {
	return (*this | o) & ~(*this & o);
}

std::string qint::to_string() const {
	if (intervals.empty()) return "bot";
	if (is_full()) return "top";
	std::string s;
	bool first = true;
	for (auto& [lo, hi] : intervals) {
		if (!first) s += " | ";
		first = false;
		s += "[" + qint_detail::endpoint_to_string(lo)
		   + ", " + qint_detail::endpoint_to_string(hi) + ")";
	}
	return s;
}

qint qint::normalize_map(std::map<qint_rational, qint_rational> m) {
	if (m.empty()) return {};
	std::map<qint_rational, qint_rational> result;
	qint_rational cur_lo = m.begin()->first, cur_hi = m.begin()->second;
	for (auto it = std::next(m.begin()); it != m.end(); ++it) {
		if (it->first <= cur_hi) { cur_hi = std::max(cur_hi, it->second); }
		else { result[cur_lo] = cur_hi; cur_lo = it->first; cur_hi = it->second; }
	}
	result[cur_lo] = cur_hi;
	return qint{std::move(result)};
}

// =============================================================================
// Stream output and free functions
// =============================================================================

std::ostream& operator<<(std::ostream& os, const qint& d) {
	return os << d.to_string();
}

bool is_qint_zero(const qint& x) { return x.is_empty(); }
bool is_qint_one (const qint& x) { return x.is_full(); }
qint normalize_qint(const qint& x) { return x; }
tref simplify_qint_symbol(tref sym) { return sym; }
tref simplify_qint_term(tref t) { return t; }

qint qint_splitter(const qint& x, splitter_type /*st*/) {
	if (x.is_empty()) return qint::bottom();
	const auto& [lo, hi] = *x.intervals.begin();
	if (lo.is_inf() && hi.is_inf()) return qint{{ {lo, qint_rational(0)} }};
	if (lo.is_inf()) return qint{{ {lo, add_int(hi, -1)} }};
	if (hi.is_inf()) return qint{{ {lo, add_int(lo, 1)} }};
	return qint{{ {lo, midpoint(lo, hi)} }};
}

qint qint_splitter_one() {
	return qint{{ {qint_rational(0), exact(1, 2)} }};
}

// =============================================================================
// Parse tree evaluation
// =============================================================================

result<qint> qint_eval_interval(
	const qint_parser::tree::traverser& interval_node)
{
	using tt = qint_parser::tree::traverser;
	result<qint> r;
	auto interval_children = (interval_node | tt::children)();

	std::vector<std::string> endpoints;
	for (auto& child : interval_children) {
		auto ep = child | tt::terminals;
		if (!ep.empty()) endpoints.push_back(ep);
	}

	if (endpoints.size() < 2)
		return r.with_error(code::parse_error,
			"qint interval needs two endpoints");

	qint_rational lo, hi;
	for (size_t i = 0; i < 2; ++i)
		if (!qint_detail::parse_endpoint(endpoints[i], i ? hi : lo))
			return r.with_error(code::parse_error,
				"Not a rational in a qint interval",
				{{label::value, endpoints[i]}});

	if (!(lo < hi))
		return r.with_error(code::parse_error, "Empty qint interval",
			{{label::value, endpoints[0] + ", " + endpoints[1]}});

	return r.with_value(qint{{ {lo, hi} }});
}

result<qint> qint_eval_parse_tree(
	const qint_parser::tree::traverser& t)
{
	using tt = qint_parser::tree::traverser;
	using type = qint_parser::nonterminal;

	result<qint> r;
	auto n  = t | tt::only_child;
	auto nt = n | tt::nonterminal;

	switch (nt) {
	case type::qint_top:
		return r.with_value(qint::top());

	case type::qint_bot:
		return r.with_value(qint::bottom());

	case type::qint_interval: {
		auto children = (n | tt::children)();
		if (children.empty())
			return r.with_error(code::parse_error, "Empty qint interval");
		return qint_eval_interval(children[0]);
	}

	case type::qint_union: {
		// The grammar nests a union to the right, once per piece. Walk
		// the chain here instead of recursing on it: the depth is the
		// literal's, and a union per level would copy the tail each time.
		// qint_union children = [interval, qint]
		std::map<qint_rational, qint_rational> merged;
		auto add = [&merged](const qint& q) {
			for (auto& [lo, hi] : q.intervals) {
				auto [it, fresh] = merged.try_emplace(lo, hi);
				if (!fresh) it->second = std::max(it->second, hi);
			}
		};
		auto cur = n;
		while (true) {
			poll_limits();
			auto children = (cur | tt::children)();
			if (children.size() < 2)
				return r.with_error(code::parse_error,
					"qint union needs two operands");
			TAU_TRY(auto piece, qint_eval_interval(children[0]));
			add(piece);
			auto next = children[1] | tt::only_child;
			if ((next | tt::nonterminal) != type::qint_union) {
				TAU_TRY(auto last, qint_eval_parse_tree(children[1]));
				add(last);
				break;
			}
			cur = next;
		}
		return r.with_value(qint::normalize_map(std::move(merged)));
	}

	default:
		return r.with_error(code::internal_error,
			"Unknown qint node type",
			{{label::value, qint_parser::instance().name(nt)}});
	}
}

std::uint64_t qint_hash(const qint& d) noexcept {
	// a part that fits a long long hashes as the 64-bit endpoints did, so
	// the orders that follow hashes stay as they were
	auto part = [](const big_int& v) -> std::uint64_t {
		return v.fits_long_long() ? (std::uint64_t) v.to_long_long()
			: v.hash();
	};
	std::uint64_t seed = d.intervals.size();
	for (auto& [lo, hi] : d.intervals)
		idni::hash_combine(seed, part(lo.p), part(lo.q), part(hi.p),
			part(hi.q));
	return seed;
}

} // namespace idni::tau_lang

// =============================================================================
// std::hash<qint> specialization
// =============================================================================

size_t std::hash<idni::tau_lang::qint>::operator()(
	const idni::tau_lang::qint& d) const noexcept
{
	return static_cast<size_t>(idni::tau_lang::qint_hash(d));
}
