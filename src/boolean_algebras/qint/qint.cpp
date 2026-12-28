// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include <algorithm>
#include <ostream>
#include <vector>

#include "qint.h"
#include "global_limits.h"
#include "boolean_algebras/exact_rational.h"

namespace idni::tau_lang {

bool qint_detail::parse_endpoint(const std::string& s, qint_rational& out) {
	auto t = exact_rational::trim(s);
	if (int sign = exact_rational::infinity_sign(t)) {
		out = sign > 0 ? qint_rational::pos_inf() : qint_rational::neg_inf();
		return true;
	}
	auto f = exact_rational::parse_big_number(t);
	if (!f) return false;
	out = *qint_rational::fraction(std::move(f->first), std::move(f->second));
	return true;
}

std::string qint_rational::to_string() const {
	return text(notation::short_decimal, infinity());
}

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
		s += "[" + lo.to_string() + ", " + hi.to_string() + ")";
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

qint qint_splitter(const qint& x, splitter_type /*st*/) {
	if (x.is_empty()) return qint::bottom();
	const auto& [lo, hi] = *x.intervals.begin();
	if (lo.is_inf() && hi.is_inf()) return qint{{ {lo, qint_rational(0)} }};
	if (!lo.is_inf() && !hi.is_inf()) return qint{{ {lo, lo.midpoint(hi)} }};
	// Shifting by one leaves the fraction reduced.
	auto cut = lo.is_inf() ? hi : lo;
	if (lo.is_inf()) cut.p -= cut.q;
	else cut.p += cut.q;
	return qint{{ {lo, std::move(cut)} }};
}

qint qint_splitter_one() {
	return qint{{ {qint_rational(0), *qint_rational::fraction(1, 2)} }};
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
		// qint_union children = [interval, ..., interval, qint_last]: the
		// grammar lists the pieces of a union, the last one any literal
		// but a union.
		std::map<qint_rational, qint_rational> merged;
		auto add = [&merged](const qint& q) {
			for (auto& [lo, hi] : q.intervals) {
				auto [it, fresh] = merged.try_emplace(lo, hi);
				if (!fresh) it->second = std::max(it->second, hi);
			}
		};
		auto children = (n | tt::children)();
		if (children.size() < 2)
			return r.with_error(code::parse_error,
				"qint union needs two operands");
		for (size_t i = 0; i + 1 < children.size(); ++i) {
			poll_limits();
			TAU_TRY(auto piece, qint_eval_interval(children[i]));
			add(piece);
		}
		poll_limits();
		TAU_TRY(auto last, qint_eval_parse_tree(children.back()));
		add(last);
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
