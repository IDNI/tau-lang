// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include <functional>
#include <map>
#include <set>
#include <utility>

#include "backends/bdds/data_bdd.h"
#include "fixpoint_reading.h"
#include "fixpoint_reduction.h"
#include "fixpoint_route.h"
#include "run_product.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "fixpoint_route"

namespace idni::tau_lang {

namespace fixpoint_route_detail {

template <NodeType node>
bool has_temporal_operator(tref n) {
	using tau = tree<node>;
	return tau::get(n).find_top([](tref x) {
		return is_temporal_quantifier<node>(x)
			|| tau::get(x).is(tau::wff_once)
			|| tau::get(x).is(tau::wff_historically);
	}) != nullptr;
}

// The last fixed step @p f reads, -1 when it reads none.
template <NodeType node>
int_t last_fixed_step(tref f) {
	using tau = tree<node>;
	int_t last = -1;
	for (tref v : tau::get(f).select_top(is_child<node, tau::io_var>))
		if (is_io_initial<node>(v))
			last = std::max(last, get_io_time_point<node>(v));
	return last;
}

// The numeral of the time constraint @p c.
template <NodeType node>
int_t constraint_numeral(tref c) {
	using tau = tree<node>;
	const auto& t = tau::get(c);
	return (int_t) get_payload_int<node>(
		t[0][0].is(tau::num) ? t[0][0] : t[0][1]);
}

// The largest numeral of a time constraint of @p f, -1 when it has none.
template <NodeType node>
int_t last_constraint_numeral(tref f) {
	using tau = tree<node>;
	int_t last = -1;
	for (tref c : tau::get(f).select_all(is<node, tau::constraint>))
		last = std::max(last, constraint_numeral<node>(c));
	return last;
}

// @p f with its time constraints decided at step @p t.
template <NodeType node>
tref constraints_at(tref f, int_t t) {
	using tau = tree<node>;
	subtree_map<node, tref> values;
	for (tref c : tau::get(f).select_top(is<node, tau::constraint>))
		values.emplace(c, tau::trim(ctn_holds_at<node>(c, t)
			? tau::_T() : tau::_F()));
	return values.empty() ? f : rewriter::replace<node>(f, values);
}

// The instance at step @p t of @p f, which has no time constraint, read from
// step @p s >= t: a read x[t-k] is spelled x[t-(s-t+k)] and a read x[p] of a
// fixed step p <= s is spelled x[t-(s-p)], each stream on its side. The game
// reads it at step s, where every position it reads is known.
template <NodeType node>
tref read_from(tref f, int_t t, int_t s) {
	using tau = tree<node>;
	subtree_map<node, tref> m;
	for (tref v : tau::get(f).select_top(is_child<node, tau::io_var>)) {
		const int_t back = is_io_initial<node>(v)
			? s - get_io_time_point<node>(v)
			: get_io_var_shift<node>(v) + (s - t);
		DBG(assert(back >= 0);)
		const size_t tid = find_ba_type<node>(v);
		const std::string& name = get_var_name<node>(v);
		const bool in = is_input_stream<node>(v);
		m[v] = back == 0
			? tau::trim(in
				? tau::build_in_var_at_t(build_var_name<node>(name), tid)
				: tau::build_out_var_at_t(build_var_name<node>(name), tid))
			: tau::trim(in
				? tau::build_in_var_at_t_minus(name, (size_t)back, tid)
				: tau::build_out_var_at_t_minus(name, (size_t)back, tid));
	}
	return m.empty() ? f : rewriter::replace<node>(f, m);
}

// The letters of the reduction (fixpoint_reduction.h): formulas without
// temporal operator, by number. The number is the node of the formula as a
// Boolean function of its atoms, so formulas that the connectives alone make
// equal are one letter, written as the smallest formula met for it. The steps
// of the game count from the step @p from of the formulas, whose time
// constraints and fixed steps keep their own count; no formula reads a fixed
// step before @p from.
template <NodeType node>
class letters {
	using tau = tree<node>;
	const int_t from_;
	data_bdd functions_{ data_bdd::max_ids };
	uint32_t atoms_ = 0;
	enum class connective { none, neg, conj, disj, equiv };
	// a letter as a connective of letters written smaller, or as `f`; `f`
	// is built when it is asked for. One with the clock has no formula, and
	// is written with it only while no other spelling is known.
	struct spelling {
		connective k = connective::none;
		int a = 0, b = 0;
		size_t size = SIZE_MAX;
		tref f = nullptr;
		bool clock = true;
	};
	int_vector<spelling> spelled_{
		{ .size = 0, .f = tau::_F(), .clock = false },
		{ .size = 0, .f = tau::_T(), .clock = false } };
	int clock_ = -1;
	std::map<std::pair<int, bool>, int> clocked_;
	subtree_map<node, int> ids_;

	static data_bdd::id id(int l) { return static_cast<data_bdd::id>(l); }
	int spell(data_bdd::id n, const spelling& s) {
		const int l = static_cast<int>(n);
		if (n >= spelled_.size()) spelled_.resize(size_t{ n } + 1);
		if (std::pair(s.clock, s.size)
			< std::pair(spelled_[l].clock, spelled_[l].size))
				spelled_[l] = s;
		return l;
	}
	int spell(data_bdd::id n, connective k, int a, int b = 0) {
		constexpr size_t most = SIZE_MAX / 4;
		return spell(n, { k, a, b, std::min(most, spelled_[a].size
			+ (k == connective::neg ? 0 : spelled_[b].size) + 1),
			nullptr, spelled_[a].clock || spelled_[b].clock });
	}
	// a predicate, or the negation of one met before
	int atom(tref f) {
		tref no = tau::build_wff_neg(f);
		if (auto it = ids_.find(no); it != ids_.end())
			return neg(it->second);
		const uint32_t v = atoms_++;
		const int l = spell(functions_.var(v),
			{ .size = 1, .f = f, .clock = false });
		spell(functions_.var(v, false),
			{ .size = 1, .f = no, .clock = false });
		return l;
	}
	int number_new(tref f) {
		const auto& t = tau::get(f)[0];
		auto x = [&](size_t i) { return number(t.child(i)); };
		auto fold = [&](auto join) {
			int out = x(0);
			for (size_t i = 1; i < t.children_size(); ++i)
				out = join(out, x(i));
			return out;
		};
		switch (t.value.nt) {
		case tau::wff_parenthesis: return x(0);
		case tau::wff_neg: return neg(x(0));
		case tau::wff_and: return fold([&](int a, int b) {
			return conj(a, b); });
		case tau::wff_or: return fold([&](int a, int b) {
			return disj(a, b); });
		case tau::wff_imply: return disj(neg(x(0)), x(1));
		case tau::wff_rimply: return disj(x(0), neg(x(1)));
		case tau::wff_equiv: return equiv(x(0), x(1));
		case tau::wff_xor: return neg(equiv(x(0), x(1)));
		case tau::wff_conditional: {
			const int c = x(0);
			return disj(conj(c, x(1)), conj(neg(c), x(2)));
		}
		default: return atom(f);
		}
	}
	int equiv(int a, int b) {
		return spell(functions_.iff(id(a), id(b)), connective::equiv, a, b);
	}
	int last_fixed_in(tref f) const {
		const int_t last = last_fixed_step<node>(f);
		return static_cast<int>(last < 0 ? -1 : last - from_);
	}
public:
	explicit letters(int_t from) : from_(from) {}

	int number(tref f) {
		if (tau::get(f).equals_F()) return 0;
		if (tau::get(f).equals_T()) return 1;
		if (auto it = ids_.find(f); it != ids_.end()) return it->second;
		const int l = number_new(f);
		ids_.emplace(f, l);
		return l;
	}
	tref formula(int l) {
		if (spelled_[l].f) return spelled_[l].f;
		const spelling s = spelled_[l];
		tref a = formula(s.a);
		tref f = s.k == connective::neg ? tau::build_wff_neg(a)
			: s.k == connective::conj ? tau::build_wff_and(a, formula(s.b))
			: s.k == connective::disj ? tau::build_wff_or(a, formula(s.b))
			: tau::build_wff_equiv(a, formula(s.b));
		return spelled_[l].f = f;
	}

	int neg(int a) {
		return spell(functions_.neg(id(a)), connective::neg, a);
	}
	int conj(int a, int b) {
		return spell(functions_.conj(id(a), id(b)), connective::conj, a, b);
	}
	int disj(int a, int b) {
		return spell(functions_.disj(id(a), id(b)), connective::disj, a, b);
	}
	int first_steps(int l) {
		tref f = formula(l);
		return static_cast<int>(std::max({
			last_constraint_numeral<node>(f) + 1 - from_,
			int_t{ last_fixed_in(f) } + 1, body_max_lookback<node>(f) }));
	}
	void changes(int l, std::set<int>& at) {
		tref f = formula(l);
		auto named = [&](int_t step) {
			at.insert(static_cast<int>(step - from_));
			at.insert(static_cast<int>(step - from_ + 1));
		};
		for (tref v : tau::get(f).select_top(is_child<node, tau::io_var>))
			if (is_io_initial<node>(v)) named(get_io_time_point<node>(v));
		for (tref c : tau::get(f).select_all(is<node, tau::constraint>))
			named(constraint_numeral<node>(c));
	}
	int clock() {
		if (clock_ < 0) clock_ = spell(functions_.var(atoms_++),
			{ .size = 1, .clock = true });
		return clock_;
	}
	int clocked(int l, bool last) {
		if (l == clock_) return last;
		if (!spelled_[l].clock) return l;
		if (auto it = clocked_.find({ l, last }); it != clocked_.end())
			return it->second;
		const spelling s = spelled_[l];
		const int a = clocked(s.a, last);
		const int x = s.k == connective::neg ? neg(a)
			: s.k == connective::conj ? conj(a, clocked(s.b, last))
			: s.k == connective::disj ? disj(a, clocked(s.b, last))
			: equiv(a, clocked(s.b, last));
		return clocked_[{ l, last }] = x;
	}
	int last_fixed(int l, int t) {
		return last_fixed_in(constraints_at<node>(formula(l), from_ + t));
	}
	int instance(int l, int t, int at) {
		return number(read_from<node>(constraints_at<node>(formula(l),
			from_ + t), from_ + t, from_ + at));
	}
	int fixed_step(int l) {
		return std::max(last_fixed_in(formula(l)), 0);
	}
	int fixed_instance(int l) {
		const int_t at = from_ + fixed_step(l);
		return number(read_from<node>(formula(l), at, at));
	}
	void tick() const { check_limits(); }
};

// The formulas as nodes of the reading (fixpoint_reading.h). The steps count
// from the step @p from of the formulas; `alive` is the hidden output of the
// guards of reads past the end (guard_reads_past_end), of the type @p type.
template <NodeType tau_node>
class written_formulas {
	using tau = tree<tau_node>;
	const int_t from_;
	const size_t type_;
	const use_hooks_guard<tau_node> hooks_off_{ false };

	static tref bare(tref n) {
		while (tau::get(n).child_is(tau::wff_parenthesis))
			n = tau::get(n)[0].first();
		return n;
	}
	static bool is_quantified(tref n) {
		return tau::get(n).child_is(tau::wff_ex)
			|| tau::get(n).child_is(tau::wff_all);
	}
	static tref time() { return tau::get(tau::ctnvar, "t"); }
	tref step(int k) const {
		return tau::get_num(static_cast<uint64_t>(from_ + k));
	}
	tref holds(tref alive) const {
		return tau::build_bf_eq(alive,
			build_bf_t_type<tau_node>(type_));
	}
public:
	using node = tref;
	written_formulas(int_t from, size_t type) : from_(from), type_(type) {}

	reading_op op(tref n) const {
		switch (tau::get(bare(n))[0].value.nt) {
		case tau::wff_neg: return reading_op::neg;
		case tau::wff_and: return reading_op::conj;
		case tau::wff_or: return reading_op::disj;
		case tau::wff_imply: case tau::wff_rimply: return reading_op::imply;
		case tau::wff_equiv: case tau::wff_xor: return reading_op::equiv;
		case tau::wff_conditional: return reading_op::choice;
		case tau::wff_always: return reading_op::always;
		case tau::wff_sometimes: return reading_op::sometimes;
		case tau::wff_until: return reading_op::until;
		case tau::wff_weak_until: return reading_op::weak_until;
		case tau::wff_release: return reading_op::release;
		case tau::wff_since: case tau::wff_once: return reading_op::since;
		case tau::wff_trigger: case tau::wff_historically:
			return reading_op::trigger;
		default: return reading_op::literal;
		}
	}
	tref operand(tref n, int i) const {
		const auto& t = tau::get(bare(n))[0];
		const size_t k = static_cast<size_t>(i);
		switch (t.value.nt) {
		case tau::wff_and: case tau::wff_or: {
			if (i == 0 || t.children_size() == 2) return t.child(k);
			trefs rest;
			for (size_t j = 1; j < t.children_size(); ++j)
				rest.push_back(t.child(j));
			return t.is(tau::wff_and) ? tau::build_wff_and(rest)
				: tau::build_wff_or(rest);
		}
		case tau::wff_rimply: return t.child(1 - k);
		case tau::wff_xor:
			return i ? tau::build_wff_neg(t.child(1)) : t.child(0);
		case tau::wff_once: return i ? t.child(0) : tau::_T();
		case tau::wff_historically: return i ? t.child(0) : tau::_F();
		default: return t.child(k);
		}
	}
	tref neg(tref x) const { return tau::build_wff_neg(x); }
	tref conj(tref x, tref y) const { return tau::build_wff_and(x, y); }
	tref disj(tref x, tref y) const { return tau::build_wff_or(x, y); }
	tref temporal(reading_op k, tref x, tref y) const {
		switch (k) {
		case reading_op::always: return tau::build_wff_always(x);
		case reading_op::sometimes: return tau::build_wff_sometimes(x);
		case reading_op::until: return tau::build_wff_until(x, y);
		case reading_op::weak_until: return tau::build_wff_weak_until(x, y);
		case reading_op::release: return tau::build_wff_release(x, y);
		case reading_op::since: return tau::build_wff_since(x, y);
		default: return tau::build_wff_trigger(x, y);
		}
	}
	int start(tref n) const { return skeleton_clause_start<tau_node>(n); }
	int back(tref n) const {
		for (tref v : tau::get(n).select_top(is_child<tau_node, tau::io_var>))
			if (!is_io_initial<tau_node>(v))
				return body_max_lookback<tau_node>(n);
		return -1;
	}
	int ahead(tref n) const { return max_forward_offset<tau_node>(n); }
	// The comparisons under a quantifier have their guards, and the hidden
	// stream is one.
	reading_reach reach(tref n) const {
		reading_reach r;
		if (is_quantified(n)) return r;
		for (tref v : tau::get(n).select_top(
				is_child<tau_node, tau::io_var>))
		{
			if (is_ltl_guard_stream(get_var_name<tau_node>(v))) continue;
			const bool starred = is_weak_read<tau_node>(v);
			int& ahead = starred ? r.ahead_starred : r.ahead;
			int& fixed = starred ? r.fixed_starred : r.fixed;
			if (is_io_initial<tau_node>(v))
				fixed = std::max(fixed, get_io_time_point<tau_node>(v));
			else ahead = std::max(ahead, forward_offset<tau_node>(v));
		}
		return r;
	}
	tref later(tref n, int d) const {
		return strip_weak_marks<tau_node>(delay_part<tau_node>(n, d));
	}
	bool constant(tref n) const {
		return !fixed_literal_steps<tau_node>(n).empty()
			|| reads_no_stream_or_time<tau_node>(n);
	}
	tref before(int k) const { return tau::build_wff_ctn_lt(time(), step(k)); }
	tref at(int k) const { return tau::build_wff_ctn_eq(time(), step(k)); }
	tref alive(int d) const {
		return holds(d == 0 ? tau::build_out_var_at_t(
				build_var_name<tau_node>(ltl_alive_stream), type_)
			: tau::build_out_var_at_t_minus(
				std::string(ltl_alive_stream), (size_t) d, type_));
	}
	tref alive_at(int k) const {
		return holds(build_io_var_at<tau_node>(tau_node::output_variable(),
			build_var_name<tau_node>(ltl_alive_stream),
			tau::get_integer(k), type_));
	}
};

// The step from which on the time constraint @p c holds, when it holds from
// some step after the first one on and at none before.
template <NodeType node>
std::optional<int_t> holds_from(tref c) {
	const int_t n = constraint_numeral<node>(c);
	if (n == std::numeric_limits<int_t>::max()
		|| (n > 0 && ctn_holds_at<node>(c, n - 1))
		|| !ctn_holds_at<node>(c, n + 1)) return std::nullopt;
	if (!ctn_holds_at<node>(c, n)) return n + 1;
	return n > 0 ? std::optional<int_t>(n) : std::nullopt;
}

// @p fm over finite traces, ready to be read (fixpoint_reading.h): its
// comparisons that can read past the end are atomic, and `the trace reaches
// step k`, which the guards of a fixed read say as F([t >= k]), is the hidden
// stream at that step.
template <NodeType node>
tref ready_for_finite_traces(tref fm, const size_t type) {
	using tau = tree<node>;
	const written_formulas<node> of(0, type);
	subtree_map<node, tref> m;
	for (tref n : tau::get(fm).select_all([](tref n) {
		const auto& t = tau::get(n);
		return t.child_is(tau::wff_sometimes)
			&& tau::get(t[0].first()).child_is(tau::constraint); }))
		if (const auto k = holds_from<node>(
			tau::get(tau::get(n)[0].first()).first()))
				m[n] = of.alive_at(*k);
	if (!m.empty()) fm = rewriter::replace<node>(fm, m);
	return atomic_comparisons_outside_trace<node>(fm);
}

// The type of the hidden stream in @p fm, nullopt when it does not read it.
template <NodeType node>
std::optional<size_t> alive_type(tref fm) {
	using tau = tree<node>;
	tref v = tau::get(fm).find_top([](tref n) {
		return is_child<node, tau::io_var>(n)
			&& is_ltl_guard_stream(get_var_name<node>(n)); });
	return v ? std::optional<size_t>(find_ba_type<node>(v)) : std::nullopt;
}

// Decides as over infinite traces while it lives, inside a decision.
struct infinite_traces_scope {
	ltl_semantics_scope decision, reading;
};

// The formula of the reduction a wff says; -1 where a temporal operator
// stands under anything but the connectives and the temporal operators.
template <NodeType node>
class lowering {
	using tau = tree<node>;
	letters<node>& l_;
	fixpoint_reduction<letters<node>>& f_;
	subtree_map<node, int> done_;
	const bool hooks_ = tau::use_hooks;

	int lower_new(tref n) {
		const bool temporal = has_temporal_operator<node>(n);
		if (!temporal) {
			// a formula over fixed positions says the same at every step
			bool fixed = false, moving = tau::get(n)
				.find_top(is<node, tau::constraint>) != nullptr;
			for (tref v : tau::get(n).select_top(
					is_child<node, tau::io_var>))
				(is_io_initial<node>(v) ? fixed : moving) = true;
			if (!moving) return f_.fixed(l_.number(n));
			if (!fixed) return f_.letter(l_.number(n));
		}
		const auto& t = tau::get(n)[0];
		std::vector<int> x;
		auto operands = [&]() {
			for (tref c : t.get_children()) {
				x.push_back((*this)(c));
				if (x.back() < 0) return false;
			}
			return true;
		};
		switch (t.value.nt) {
		case tau::wff_parenthesis: case tau::wff_neg: case tau::wff_and:
		case tau::wff_or: case tau::wff_imply: case tau::wff_rimply:
		case tau::wff_equiv: case tau::wff_xor: case tau::wff_conditional:
		case tau::wff_always: case tau::wff_sometimes: case tau::wff_until:
		case tau::wff_release: case tau::wff_weak_until: case tau::wff_once:
		case tau::wff_historically: case tau::wff_since:
		case tau::wff_trigger:
			if (!operands()) return -1;
			break;
		default: return temporal ? -1 : f_.letter(l_.number(n));
		}
		auto same = [&](int a, int b) {
			return f_.disj(f_.conj(a, b), f_.conj(f_.neg(a), f_.neg(b)));
		};
		switch (t.value.nt) {
		case tau::wff_neg: return f_.neg(x[0]);
		case tau::wff_and: case tau::wff_or: {
			const bool all = t.is(tau::wff_and);
			int out = x[0];
			for (size_t i = 1; i < x.size(); ++i)
				out = all ? f_.conj(out, x[i]) : f_.disj(out, x[i]);
			return out;
		}
		case tau::wff_imply: return f_.disj(f_.neg(x[0]), x[1]);
		case tau::wff_rimply: return f_.disj(x[0], f_.neg(x[1]));
		case tau::wff_equiv: return same(x[0], x[1]);
		case tau::wff_xor: return same(x[0], f_.neg(x[1]));
		case tau::wff_conditional: return f_.disj(f_.conj(x[0], x[1]),
			f_.conj(f_.neg(x[0]), x[2]));
		case tau::wff_always: return f_.always(x[0]);
		case tau::wff_sometimes: return f_.sometimes(x[0]);
		case tau::wff_until: return f_.until(x[0], x[1]);
		case tau::wff_release: return f_.release(x[0], x[1]);
		case tau::wff_weak_until: return f_.weak_until(x[0], x[1]);
		case tau::wff_once: return f_.since(f_.letter(1), x[0]);
		case tau::wff_historically: return f_.trigger(f_.letter(0), x[0]);
		case tau::wff_since: return f_.since(x[0], x[1]);
		case tau::wff_trigger: return f_.trigger(x[0], x[1]);
		default: return x[0];
		}
	}
public:
	using clause_expr = fixpoint_reduction<letters<node>>::clause_expr;
	lowering(letters<node>& l, fixpoint_reduction<letters<node>>& f)
		: l_(l), f_(f) {}

	int operator()(tref n) {
		if (auto it = done_.find(n); it != done_.end()) return it->second;
		const int x = lower_new(n);
		done_.emplace(n, x);
		return x;
	}

	using reading = fixpoint_reading<written_formulas<node>>;
	// The clause @p c, which stands for @p written.
	std::optional<clause_expr> clause(const typename reading::clause& c,
		tref written = nullptr)
	{
		const use_hooks_guard<node> hooks(hooks_);
		const int x = (*this)(c.formula == written ? written
			: tau::reget(c.formula));
		if (x < 0) return std::nullopt;
		auto of = [&](tref n) { return (*this)(tau::reget(n)); };
		return clause_expr{ clause_expr::kind::clause, c.until
			? f_.clause_until(of(c.until->over), of(c.until->runs), x,
				c.start) : f_.clause(x, c.start) };
	}

	// The clauses of @p n, each asked at its own start, as the LTL
	// pipeline reads them (clause_start_of), and an always statement among
	// the top-level conjuncts at @p warm_up at the earliest.
	std::optional<clause_expr> clauses(tref n, int_t warm_up, reading& read) {
		using kind = clause_expr::kind;
		const auto& t = tau::get(n);
		if (t.child_is(tau::wff_parenthesis))
			return clauses(t[0].first(), warm_up, read);
		if (t.child_is(tau::wff_and) || t.child_is(tau::wff_or)) {
			clause_expr out{ t.child_is(tau::wff_and) ? kind::all
				: kind::any };
			for (tref c : t[0].get_children()) {
				auto x = clauses(c,
					t.child_is(tau::wff_and) ? warm_up : 0, read);
				if (!x) return std::nullopt;
				out.of.push_back(std::move(*x));
			}
			return out;
		}
		clause_expr out{ kind::all };
		for (const auto& c : read.clauses(n,
			t.child_is(tau::wff_always) ? warm_up : 0))
		{
			auto x = clause(c, n);
			if (!x) return std::nullopt;
			out.of.push_back(std::move(*x));
		}
		return out.of.size() == 1 ? out.of[0] : out;
	}
};

template <NodeType node>
struct game {
	data_arena<node> arena;
	std::vector<std::pair<tref, std::string>> atoms;
};

// The formulas of the letters on the edges of a game, and the atoms of the
// data game: every predicate such a formula reads, each once.
template <NodeType node>
class edge_labels {
	using tau = tree<node>;
	letters<node>& l_;
	std::vector<std::pair<tref, std::string>>& atoms_;
	std::map<int, tref> labels_;
	subtree_set<node> seen_;

	void atoms_in(tref label) {
		for (trefs todo{ label }; !todo.empty(); ) {
			tref f = todo.back();
			todo.pop_back();
			const auto& t = tau::get(f);
			if (t.equals_T() || t.equals_F() || !seen_.insert(f).second)
				continue;
			if (t.child_is(tau::wff_and) || t.child_is(tau::wff_or)
				|| t.child_is(tau::wff_neg)
				|| t.child_is(tau::wff_equiv)
				|| t.child_is(tau::wff_parenthesis))
			{
				for (tref c : t[0].get_children()) todo.push_back(c);
			} else atoms_.emplace_back(f,
				"p" + std::to_string(atoms_.size()));
		}
	}
public:
	edge_labels(letters<node>& l,
		std::vector<std::pair<tref, std::string>>& atoms)
		: l_(l), atoms_(atoms) {}
	tref operator()(int label) {
		auto [it, fresh] = labels_.try_emplace(label, nullptr);
		if (fresh) {
			it->second = shift_io_vars<node>(l_.formula(label), 0);
			atoms_in(it->second);
		}
		return it->second;
	}
};

// The game of the reduction on the arena of the data game.
template <NodeType node>
game<node> game_on_formulas(const reduced_arena& a, letters<node>& l) {
	using chooser = typename data_arena<node>::chooser;
	game<node> out;
	edge_labels<node> labels(l, out.atoms);
	for (const auto& x : a.v) {
		const size_t id = out.arena.v.size();
		const bool sink = id == reduced_arena::system_wins
			|| id == reduced_arena::environment_wins;
		auto& y = out.arena.v.emplace_back(typename data_arena<node>::vertex{
			x.system ? 1 : 0, x.priority, sink ? chooser::none
				: x.system ? chooser::outputs : chooser::inputs, {} });
		for (const auto& e : x.edges)
			y.edges.push_back({ labels(e.label), e.dst, x.system });
	}
	out.arena.init = a.init;
	for (const auto& [steps, plays] : a.layers)
		out.arena.layers.push_back({ steps, plays });
	out.arena.steady = a.steady;
	return out;
}

// The game of a set of programs on the arena of the data game.
template <NodeType node>
game<node> game_on_formulas(const run_game& g, letters<node>& l) {
	using chooser = typename data_arena<node>::chooser;
	using chooses = run_game::chooses;
	game<node> out;
	edge_labels<node> labels(l, out.atoms);
	for (const auto& x : g.v) {
		auto& y = out.arena.v.emplace_back(typename data_arena<node>::vertex{
			x.system ? 1 : 0, x.priority,
			x.what == chooses::nothing ? chooser::none
				: x.what == chooses::inputs ? chooser::inputs
				: chooser::outputs, {} });
		for (const auto& e : x.edges) y.edges.push_back(
			{ labels(e.label), e.dst, x.what == chooses::outputs });
	}
	out.arena.init = g.init;
	return out;
}

// Why no game of the data game reads the streams of @p fm as the route
// gives them from step @p start_time on, nullptr when one does. Over a
// @p finite trace the reading waits for a step read ahead.
// The hidden streams of a compiled value of type tau are streams like others:
// each has its direction, and the system chooses the values its outputs have
// before step 0, as a complement needs for the first input it predicts. A lag
// on one starts no statement later (body_max_lookback).
template <NodeType node>
const char* unplayable(tref fm, int_t start_time, bool finite) {
	using tau = tree<node>;
	// a call hides what its definition reads
	if (tau::get(fm).find_top(is<node, tau::ref>)) return "a call";
	// nobody plays a free variable that is no stream
	for (tref v : tau::get(fm).get_free_vars())
		if (!tau::get(v).child_is(tau::io_var)
			&& !tau::get(v).child_is(tau::uconst_name))
				return "a free variable";
	for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>)) {
		if (io_var_direction<node>(tau::trim(v)) == 0)
			return "a stream that is neither an input nor an output";
		if (is_io_initial<node>(v)) {
			if (get_io_time_point<node>(v) < start_time)
				return "a fixed step before the start";
		} else if (!finite && forward_offset<node>(v) > 0)
			return "a step read ahead";
	}
	return nullptr;
}

// @p fm with each always statement among its top-level conjuncts holding from
// step @p from on.
template <NodeType node>
tref always_statements_from(tref fm, int_t from) {
	using tau = tree<node>;
	const auto& t = tau::get(fm);
	if (t.child_is(tau::wff_parenthesis))
		return always_statements_from<node>(t[0].first(), from);
	if (t.child_is(tau::wff_and)) {
		trefs of;
		for (tref c : t[0].get_children())
			of.push_back(always_statements_from<node>(c, from));
		return tau::build_wff_and(of);
	}
	if (!t.child_is(tau::wff_always)) return fm;
	return tau::build_wff_always(tau::build_wff_or(
		tau::build_wff_ctn_lt(tau::get(tau::ctnvar, "t"),
			tau::get_num(static_cast<uint64_t>(from))), t[0].first()));
}

// The atoms are widened while the streams stand in them, as the normalizer
// widens them for the pipeline: an equation with one bare stream side stores
// its other side cut to the width of the stream, and the game puts values in
// the place of the streams.
template <NodeType node>
result<tref> widened(tref fm) {
	if (!pack_widening_active<node>()) return result<tref>{}.with_value(fm);
	return pack_widen_arithmetic<node>(fuse_constants<node>(fm));
}

// A formula as a game of the route reads it.
struct readable_formula {
	tref fm;
	int_t warm_up;
	bool finite;
	size_t type; // of the stream that says where a finite trace ends
};

// @p fm as a game reads it, asked from @p start_time, its always statements
// from @p warm_up steps later at the earliest; `fm` is nullptr when the route
// does not take it, and @p why then says why, if there is anything to say. The
// caller holds the scopes of the decision: infinite traces and the carrier.
template <NodeType node>
result<readable_formula> readable(tref fm, int_t start_time, int_t warm_up,
	bool finite, const char*& why)
{
	using tau = tree<node>;
	result<readable_formula> r;
	auto left = [&](const char* reason) {
		why = reason;
		return std::move(r).with_value({ nullptr, 0, finite, 0 });
	};
	TAU_TRY(fm, eliminate_quantifiers_over_time<node>(fm));
	// There is no implicit always: a formula whose only temporal operators
	// are past ones is played as written, and holds at its start.
	if (!has_temporal_operator<node>(fm)) {
		// such a constant is a set of programs over finite traces here,
		// and over infinite ones in a game
		if (finite && tau::get(fm).find_top([](tref n) {
			const auto& t = tau::get(n);
			return t.is_ba_constant()
				&& is_spec_type<node>(t.get_ba_type()); }))
			return left("a set of programs over finite traces");
		for (tref v : tau::get(fm).select_top(
				is_child<node, tau::io_var>))
			if (!is_io_initial<node>(v))
				return left("no temporal operator says when it holds");
	}
	const auto guards = alive_type<node>(fm);
	const size_t type = guards ? *guards : finite
		? get_ba_type_id<node>(bool_carrier_type<node>()) : 0;
	if (finite) fm = ready_for_finite_traces<node>(fm, type);
	else if (guards) {
		// read over finite traces and decided over infinite ones: every
		// step is in the trace
		const written_formulas<node> of(start_time, type);
		tref on = of.alive(0);
		fm = of.conj(fm, of.temporal(reading_op::always, on, on));
	}
	if (has_past_operators<node>(fm)) {
		if (start_time > 0 && !ltl_past_from_start_time)
			return left("a past operator over the steps before the start");
		if (warm_up > 0) {
			// a past operator sees the steps before the warm-up
			if (!ltl_past_from_start_time)
				fm = ask_root_past_at_step<node>(fm, std::max(warm_up,
					always_part_start<node>(fm)));
			fm = always_statements_from<node>(fm, start_time + warm_up);
			warm_up = 0;
		}
	}
	if (ltl_past_over_future_rewrite && !finite)
		fm = rewrite_past_over_future<node>(fm,
			start_time > 0 || !ltl_played_from_later_step);
	// The steps after the last fixed one that still look back at it.
	if (const int64_t last = last_fixed_step<node>(fm); last >= 0
		&& last + body_max_lookback<node>(fm) + 1
			> std::numeric_limits<int_t>::max())
				return left("a step past the last one Tau represents");
	// The values of a window as deep as the deepest lookback are all new
	// after as many steps, and stand still at the earliest after as many more.
	if (2 * int64_t{ body_max_lookback<node>(fm) } + 2
		> std::numeric_limits<int_t>::max())
			return left("a window past the last step Tau represents");
	return r.with_value({ fm, warm_up, finite, type });
}

// The game of @p fm as asked from @p start_time, its always statements from
// @p warm_up steps later at the earliest, when the route takes it. An output
// of ltlsynt asked for beside the verdict needs its call. Over finite traces
// the game has the hidden stream that says where the trace ends. With
// @p step_vertices each step of a stretch that reads alike is a vertex of its
// own, as a machine needs it. With @p won, which says who wins a game, a game
// that takes long to make is left for one with the same winner, where every
// winning strategy wins @p fm too; such a one is asked for sooner when no
// @p program is to be read off. With @p asks_only the game is empty: there is
// one. @p beside is another way to the winner, started when the first work does
// not make the game (fixpoint_reduction::game); when it is the first one
// through, there is no game.
template <NodeType node>
result<std::optional<game<node>>> game_of(tref fm, int_t start_time,
	int_t warm_up, bool step_vertices = false,
	const std::function<std::optional<bool>(const game<node>&)>& won = {},
	bool asks_only = false, bool program = false,
	const std::function<bool(const std::function<bool(
		const std::function<bool()>&)>&)>& beside = {})
{
	using tau = tree<node>;
	result<std::optional<game<node>>> r;
	auto left = [&](const char* why) {
		LOG_DEBUG << "Fixpoint route: the LTL pipeline decides: " << why;
		return std::move(r).with_value(std::nullopt);
	};
	if (!ltl_fixpoint_route_param || start_time < 0
		|| !fm || !tau::get(fm).is(tau::wff) || ltlsynt_outputs_asked())
			return r.with_value(std::nullopt);
	const bool finite = ltl_finite_routing();
	if (finite && start_time > 0)
		return left("a finite trace asked from a later step");
	// before the scope below: the constants of type tau that are merged on
	// the way are sets of programs over the traces the question is about
	TAU_TRY(fm, widened<node>(fm));
	const infinite_traces_scope infinite;
	const bool_carrier_scope<node> carrier(fm);
	const char* why = nullptr;
	TAU_TRY(auto ready, readable<node>(fm, start_time, warm_up, finite, why));
	if (!ready.fm) return left(why);
	fm = ready.fm, warm_up = ready.warm_up;
	const size_t type = ready.type;
	// The second round reads the fixed steps compared with a moving one
	// through held copies.
	for (bool held : { false, true }) {
		if ((why = unplayable<node>(fm, start_time, finite)))
			return left(why);
		letters<node> l(start_time);
		using reduction = fixpoint_reduction<letters<node>>;
		reduction f(l, 64, program ? reduction::program_work
			: ltl_route_verdict_work ? ltl_route_verdict_work
			: reduction::verdict_work);
		lowering<node> lower(l, f);
		std::optional<typename lowering<node>::clause_expr> clauses;
		{
			written_formulas<node> formulas(start_time, type);
			typename lowering<node>::reading read(formulas, finite);
			clauses = lower.clauses(fm, warm_up, read);
			if (clauses && finite) {
				auto trace = lower.clause(read.trace());
				using expr = typename lowering<node>::clause_expr;
				clauses = expr{ expr::kind::all, -1,
					{ std::move(*clauses), std::move(*trace) } };
			}
		}
		if (!clauses) return left("a temporal operator under a quantifier");
		if (asks_only && !finite && f.has_game(*clauses))
			return r.with_value(game<node>{});
		// the search reads infinite traces; finite ones have small games
		bool answered = false;
		auto a = !won || finite ? f.game(*clauses) : f.game(*clauses,
			[&](const reduced_arena& x) {
				return won(game_on_formulas<node>(x, l)); },
			[&](const auto& rest) {
				return answered = beside && beside(rest); });
		if (answered) {
			LOG_DEBUG << "Fixpoint route: ltlsynt answered before the game "
				"was made";
			return r.with_value(std::nullopt);
		}
		if (a) {
			if (step_vertices)
				a = step_by_step(*a, [] { check_limits(); });
			auto g = game_on_formulas<node>(*a, l);
			LOG_DEBUG << "Fixpoint route game: " << f.steps()
				<< " first steps, " << f.flags() << " flags, "
				<< g.arena.v.size() << " vertices, " << g.atoms.size()
				<< " atoms";
			return r.with_value(std::move(g));
		}
		if (held) return left(f.refused());
		// a held copy reads its fixed step also before the warm-up
		if (warm_up > 0) fm = always_statements_from<node>(fm,
			start_time + std::exchange(warm_up, 0));
		// over a finite trace a held copy is read ahead as the comparison is
		const bool reading = std::exchange(ltl_finite_decision, finite);
		auto copies = hold_fixed_steps_beside_relative<node>(fm);
		ltl_finite_decision = reading;
		TAU_TRY(fm, std::move(copies));
	}
	return r.with_value(std::nullopt);
}

// The report of a game of @p fm that failed, as a rejected candidate: the
// pipeline answers, and says itself what it finds missing.
template <NodeType node, typename T>
void reject_game(result<T>& r, const char* why, tref fm, report&& tried) {
	hide_superseded_unknowns(tried);
	hide_replaced_route_configuration(tried);
	append_rejected_candidate(r, why, tree<node>::get(fm).to_str(),
		std::move(tried));
}

// Plays the game of @p fm. With @p strategy, a verdict of realizable comes
// with the strategy there; with @p needs_machine too, with one that has a
// machine.
template <NodeType node>
result<fixpoint_verdict> play(tref fm, int_t start_time, int_t warm_up,
	std::shared_ptr<data_game_strategy<node>>* strategy, bool needs_machine)
{
	result<fixpoint_verdict> r;
	std::optional<report> undecided;
	std::optional<bool> by_ltlsynt;
	using rest_of_game = std::function<bool(const std::function<bool()>&)>;
	// A machine is read off the first codes alone: the formula regions give
	// none, and codes without bounds can take minutes where the strategy of
	// the abstraction is a machine already.
	auto made = game_of<node>(fm, start_time, warm_up, needs_machine,
		[&](const game<node>& g) -> std::optional<bool> {
			const infinite_traces_scope infinite;
			ltl_verdict_scope verdict_scope;
			ltl_undecided_checks_scope undecided_checks;
			auto v = solve_data_game_once<node>(std::string{}, g.atoms, {},
				{}, !needs_machine, nullptr, nullptr, nullptr, false, false,
				!needs_machine, &g.arena);
			if (!v.has_value()) {
				if (!undecided) undecided.emplace();
				undecided->append(std::move(v).report());
				return std::nullopt;
			}
			return v.value() == data_game_verdict::realizable
				? std::optional(true)
				: v.value() == data_game_verdict::unrealizable
				? std::optional(false) : std::nullopt;
		}, false, strategy != nullptr,
		// A program comes from the game alone, so that it is the same each
		// time it is made.
		strategy || needs_machine || start_time > 0 || warm_up > 0
			? std::function<bool(const rest_of_game&)>{}
			: [&](const rest_of_game& rest) {
				by_ltlsynt = ltlsynt_verdict_beside<node>(fm, rest);
				return by_ltlsynt.has_value();
			});
	if (by_ltlsynt) {
		auto _s = r.open("fixpoint_route");
		r.report().count("ltlsynt_calls", (size_t) 1);
		count_ltl_route("ltlsynt beside the direct fixpoints");
		return r.with_value(*by_ltlsynt ? fixpoint_verdict::realizable
			: fixpoint_verdict::unrealizable);
	}
	if (undecided)
		reject_game<node>(r, "a game near that of the direct fixpoint route "
			"could not be decided", fm, std::move(*undecided));
	if (!made.has_value()) {
		reject_game<node>(r, "the game of the direct fixpoint route could "
			"not be built", fm, std::move(made).report());
		return r.with_value(fixpoint_verdict::not_taken);
	}
	const auto g = r.merge_take(std::move(made)).value();
	if (!g) return r.with_value(fixpoint_verdict::not_taken);
	const infinite_traces_scope infinite;
	auto _s = r.open("fixpoint_route");
	ltl_verdict_scope verdict_scope;
	ltl_undecided_checks_scope undecided_checks;
	auto game = solve_data_game<node>(std::string{}, g->atoms, {}, {},
		!needs_machine, strategy, nullptr, false, !needs_machine,
		&g->arena);
	if (!game.has_value()) {
		if (strategy) *strategy = nullptr;
		reject_game<node>(r, "the game of the direct fixpoint route could "
			"not be decided", fm, std::move(game).report());
		return r.with_value(fixpoint_verdict::not_taken);
	}
	const data_game_verdict v = game.value();
	r.merge(std::move(game));
	if (v == data_game_verdict::unrealizable) {
		count_ltl_route("direct fixpoints");
		return r.with_value(fixpoint_verdict::unrealizable);
	}
	const bool played = !strategy
		|| (*strategy && (!needs_machine || (*strategy)->view));
	if (v == data_game_verdict::realizable && played) {
		count_ltl_route("direct fixpoints");
		return r.with_value(fixpoint_verdict::realizable);
	}
	if (strategy) *strategy = nullptr;
	LOG_DEBUG << "Fixpoint route: the data game leaves the game undecided "
		"or gives no strategy to play; the LTL pipeline decides";
	return r.with_value(fixpoint_verdict::not_taken);
}

// The automata of specifications over the same letters: the game of each, step
// by step, which reads a word in one way.
template <NodeType node>
class automata {
	using reduction = fixpoint_reduction<letters<node>>;
	using clause_expr = typename reduction::clause_expr;
	letters<node>& l_;
	std::vector<std::pair<trefs, reduced_arena>> made_;

	// The clauses of @p fm as the game of it alone asks them.
	result<std::optional<clause_expr>> clauses(tref fm, lowering<node>& lower,
		const char*& why)
	{
		result<std::optional<clause_expr>> r;
		TAU_TRY(tref wide, widened<node>(fm));
		TAU_TRY(auto ready, readable<node>(wide, 0, 0, false, why));
		if (!ready.fm) return r.with_value(std::nullopt);
		if ((why = unplayable<node>(ready.fm, 0, false)))
			return r.with_value(std::nullopt);
		written_formulas<node> formulas(0, ready.type);
		typename lowering<node>::reading read(formulas, false);
		auto out = lower.clauses(ready.fm, ready.warm_up, read);
		if (!out) why = "a temporal operator under a quantifier";
		return r.with_value(std::move(out));
	}
public:
	explicit automata(letters<node>& l) : l_(l) {}

	// The automaton of the runs that meet each of @p fms; nullopt when the
	// route has none, @p why then says why. The clauses are joined, not the
	// formulas: a formula of them all would start its always statements, and
	// the past operators beside them, at the deepest lookback among all.
	result<std::optional<reduced_arena>> operator()(const trefs& fms,
		const char*& why)
	{
		result<std::optional<reduced_arena>> r;
		for (const auto& [of, a] : made_)
			if (std::ranges::equal(of, fms, [](tref x, tref y) {
				return tree<node>::subtree_equals(x, y); }))
					return r.with_value(a);
		reduction f(l_);
		lowering<node> lower(l_, f);
		clause_expr all{ clause_expr::kind::all };
		for (tref fm : fms) {
			TAU_TRY(auto c, clauses(fm, lower, why));
			if (!c) return r.with_value(std::nullopt);
			all.of.push_back(std::move(*c));
		}
		// not a game with the same winner: every run counts
		auto a = f.game(all.of.size() == 1 ? all.of[0] : all);
		if (!a) {
			why = f.refused();
			return r.with_value(std::nullopt);
		}
		if (!a->layers.empty()) {
			size_t vertices = 0;
			for (const auto& layer : a->layers)
				vertices += static_cast<size_t>(layer.steps)
					* layer.plays.size();
			if (vertices > (size_t{ 1 } << 16)) {
				why = "a fixed step too far away for a vertex each step";
				return r.with_value(std::nullopt);
			}
			a = step_by_step(*a, [] { check_limits(); });
		}
		made_.emplace_back(fms, *a);
		return r.with_value(std::move(a));
	}
};

// The game on the runs of the literals of @p parts (run_product.h); nullopt
// when a formula has no automaton here, which @p why then explains. The caller
// holds the scopes of the decision: infinite traces and the carrier.
template <NodeType node>
result<std::optional<game<node>>> game_on_runs(
	const std::vector<program_set_part>& parts, const char*& why)
{
	result<std::optional<game<node>>> r;
	letters<node> l(0);
	automata<node> automaton(l);
	run_game_maker<letters<node>> make(l);
	for (const auto& part : parts) {
		TAU_TRY(auto a, automaton(part.realized, why));
		if (!a) return r.with_value(std::nullopt);
		std::vector<reduced_arena> breaks;
		for (tref f : part.broken) {
			TAU_TRY(auto b, automaton({ f }, why));
			if (!b) return r.with_value(std::nullopt);
			breaks.push_back(complement(std::move(*b)));
		}
		make.add(*a, breaks);
	}
	auto g = game_on_formulas<node>(make.made(), l);
	LOG_DEBUG << "Runs of a set of programs: " << parts.size()
		<< " intersections, a game of " << g.arena.v.size() << " vertices, "
		<< g.atoms.size() << " atoms";
	return r.with_value(std::move(g));
}

// Why no game on runs is asked for now, nullptr when one is.
inline const char* runs_not_asked() {
	return !ltl_fixpoint_route_param || ltlsynt_outputs_asked()
		? "the direct fixpoint route is not asked"
		: ltl_finite_routing() ? "finite traces" : nullptr;
}

// Who wins a game on runs. No strategy is asked for: the system has chosen the
// inputs too, so its moves are no program.
template <NodeType node>
result<data_game_verdict> winner_on_runs(const game<node>& g) {
	return solve_data_game_once<node>(std::string{}, g.atoms, {}, {}, true,
		nullptr, nullptr, nullptr, false, false, true, &g.arena);
}

inline trefs formulas_of(const std::vector<program_set_part>& parts) {
	trefs out;
	for (const auto& part : parts)
		for (const trefs* of : { &part.realized, &part.broken })
			out.insert(out.end(), of->begin(), of->end());
	return out;
}

// The values of the constants the system wins @p g for, F when for none, and
// nullopt when the game does not give them: not decided, no condition, or,
// unless @p exact, one that keeps a quantifier.
template <NodeType node>
result<std::optional<tref>> condition_of(const game<node>& g, bool exact) {
	using tau = tree<node>;
	result<std::optional<tref>> r;
	std::shared_ptr<data_game_strategy<node>> won;
	htref condition;
	auto v = r.merge_take(solve_data_game_once<node>(std::string{}, g.atoms,
		{}, {}, true, &won, &condition, nullptr, false, true, false,
		&g.arena));
	if (!v) return r;
	if (*v == data_game_verdict::undecided) return r.with_value(std::nullopt);
	if (*v == data_game_verdict::unrealizable) return r.with_value(tau::_F());
	tref values = nullptr;
	if (condition) values = condition->get();
	else { TAU_TRY(values, won_game_condition<node>(won.get(), exact)); }
	if (!values || (!exact && tau::get(values).find_top([](tref n) {
		const auto& t = tau::get(n);
		return t.child_is(tau::wff_ex) || t.child_is(tau::wff_all); })))
			return r.with_value(std::nullopt);
	return r.with_value(values);
}

// The values of the constants the game of @p fm is won for, and nullopt when
// it does not give them.
template <NodeType node>
result<std::optional<tref>> won_for(tref fm, bool exact) {
	using tau = tree<node>;
	result<std::optional<tref>> r;
	auto made = game_of<node>(fm, 0, 0);
	if (!made.has_value()) {
		reject_game<node>(r, "the game of the direct fixpoint route could "
			"not be built", fm, std::move(made).report());
		return r.with_value(std::nullopt);
	}
	const auto g = r.merge_take(std::move(made)).value();
	if (!g) return r.with_value(std::nullopt);
	auto _s = r.open("fixpoint_route");
	auto w = condition_of<node>(*g, exact);
	if (!w.has_value()) {
		reject_game<node>(r, "the game of the direct fixpoint route could "
			"not be decided", fm, std::move(w).report());
		return r.with_value(std::nullopt);
	}
	return r.with_value(r.merge_take(std::move(w)).value());
}

// The parts of @p fm that play a game each, one after the other: one game over
// all of them grows exponentially with the parts. @p fm alone where it has no
// such parts, and over finite traces, whose end the parts share. With
// @p program, for what a run plays or prints, a formula of few stream
// positions stays whole too (ltl_parts_first), as its run plays it.
template <NodeType node>
trefs games_of(tref fm, bool program) {
	if (fm && !ltl_compositional_part && !ltl_finite_routing()
		&& (!program || ltl_parts_first<node>(fm)))
		if (trefs parts = ltl_played_parts<node>(fm); !parts.empty())
			return parts;
	return { fm };
}

// Whether each of @p games has a game of the route, as far as the first work on
// it shows: that for a @p program, or the smaller one for a verdict, which
// ltlsynt can then give for a part with a large game.
template <NodeType node>
bool every_game_made(const trefs& games, bool program, int_t start_time = 0,
	int_t warm_up = 0)
{
	return std::ranges::all_of(games, [&](tref part) {
		// a failure is reported by the decision, which asks again
		const auto g = game_of<node>(part, start_time, warm_up, false, {},
			true, program);
		return g.has_value() && g.value().has_value();
	});
}

inline const char* verdict_text(fixpoint_verdict v) {
	return v == fixpoint_verdict::realizable ? "T"
		: v == fixpoint_verdict::unrealizable ? "F" : "not taken";
}

} // namespace fixpoint_route_detail

/** @internal @copydoc fixpoint_route_plays @endinternal */
template <NodeType node>
bool fixpoint_route_plays(tref fm) {
	// a run follows infinite traces
	if (ltl_finite_routing() || !realizability_has_game_operators<node>(fm))
		return false;
	namespace fr = fixpoint_route_detail;
	const trefs games = fr::games_of<node>(inputs_before_start_as_outputs<node>(
		flatten_always_conjuncts<node>(fm)), true);
	const ltl_part_scope parts(games.size() > 1);
	return fr::every_game_made<node>(games, true);
}

/** @internal @copydoc fixpoint_route_realizable @endinternal */
template <NodeType node>
result<fixpoint_verdict> fixpoint_route_realizable(tref fm,
	int_t start_time, int_t warm_up)
{
	result<fixpoint_verdict> r;
	LOG_TRACE << "fixpoint_route_realizable/fm: " << LOG_FM(fm);
	namespace fr = fixpoint_route_detail;
	const trefs games = fr::games_of<node>(fm, false);
	const ltl_part_scope parts(games.size() > 1);
	fixpoint_verdict v = fixpoint_verdict::realizable;
	if (games.size() > 1) {
		LOG_DEBUG << "Fixpoint route: " << games.size()
			<< " parts sharing no output, each a game of its own";
		// no game is played when the pipeline decides one of the parts
		if (!fr::every_game_made<node>(games, false, start_time, warm_up))
			v = fixpoint_verdict::not_taken;
	}
	// the conjunction is realizable exactly when every part is
	for (tref part : games) {
		if (v != fixpoint_verdict::realizable) break;
		TAU_TRY(v, fr::play<node>(part, start_time, warm_up, nullptr,
			false));
	}
	if (games.size() > 1 && v != fixpoint_verdict::not_taken)
		r.report().count("ltl_compositional_parts", games.size());
	LOG_TRACE << "fixpoint_route_realizable/result: "
		<< fixpoint_route_detail::verdict_text(v);
	return r.with_value(v);
}

/** @internal @copydoc fixpoint_route_nonempty @endinternal */
template <NodeType node>
result<fixpoint_verdict> fixpoint_route_nonempty(
	const std::vector<program_set_part>& parts)
{
	namespace fr = fixpoint_route_detail;
	result<fixpoint_verdict> r;
	const trefs formulas = fr::formulas_of(parts);
	if (formulas.empty()) return r.with_value(fixpoint_verdict::not_taken);
	for (tref f : formulas)
		LOG_TRACE << "fixpoint_route_nonempty/formulas: " << LOG_FM(f);
	auto left = [&](const char* why) {
		LOG_DEBUG << "Runs of a set of programs: another way decides: " << why;
		return std::move(r).with_value(fixpoint_verdict::not_taken);
	};
	const char* why = fr::runs_not_asked();
	if (why) return left(why);
	const fr::infinite_traces_scope infinite;
	const bool_carrier_scope<node> carrier(formulas);
	auto _s = r.open("runs_of_program_sets");
	TAU_TRY(auto g, fr::game_on_runs<node>(parts, why));
	if (!g) return left(why);
	ltl_verdict_scope verdict_scope;
	ltl_undecided_checks_scope undecided_checks;
	auto game = fr::winner_on_runs<node>(*g);
	if (!game.has_value()) {
		fr::reject_game<node>(r, "the game on the runs of a set of programs "
			"could not be decided", formulas[0], std::move(game).report());
		return r.with_value(fixpoint_verdict::not_taken);
	}
	const data_game_verdict v = game.value();
	r.merge(std::move(game));
	if (v == data_game_verdict::undecided)
		return left("the data game leaves the game undecided");
	count_ltl_route("runs of program sets");
	const auto out = v == data_game_verdict::realizable
		? fixpoint_verdict::realizable : fixpoint_verdict::unrealizable;
	LOG_TRACE << "fixpoint_route_nonempty/result: " << fr::verdict_text(out);
	return r.with_value(out);
}

/** @internal @copydoc fixpoint_route_nonempty_for @endinternal */
template <NodeType node>
result<std::optional<tref>> fixpoint_route_nonempty_for(
	const std::vector<program_set_part>& parts)
{
	namespace fr = fixpoint_route_detail;
	result<std::optional<tref>> r;
	auto left = [&](const char* why) {
		LOG_DEBUG << "Constants of a set of programs: another way decides: "
			<< why;
		return std::move(r).with_value(std::nullopt);
	};
	const char* why = fr::runs_not_asked();
	if (why) return left(why);
	const fr::infinite_traces_scope infinite;
	const trefs formulas = fr::formulas_of(parts);
	if (formulas.empty()) return r.with_value(std::nullopt);
	const bool_carrier_scope<node> carrier(formulas);
	auto _s = r.open("runs_of_program_sets");
	TAU_TRY(auto g, fr::game_on_runs<node>(parts, why));
	if (!g) return left(why);
	// The values come with the moves on the regions that hold the constants,
	// which are not played here. A game that reads no constant is won for all
	// values or for none, and its moves are not asked for (winner_on_runs).
	const bool reads = std::ranges::any_of(g->atoms, [](const auto& a) {
		return reads_constant<node>(a.first); });
	if (std::ranges::any_of(g->atoms, [](const auto& a) {
		return reads_constant_in_block<node>(a.first); }))
			return left("a value in it reads a constant");
	auto w = reads ? fr::condition_of<node>(*g, true)
		: fr::winner_on_runs<node>(*g).and_then([](data_game_verdict v) {
			return result<std::optional<tref>>{ v
				== data_game_verdict::undecided ? std::optional<tref>{}
				: v == data_game_verdict::realizable ? tree<node>::_T()
				: tree<node>::_F() }; });
	if (!w.has_value()) {
		fr::reject_game<node>(r, "the game on the runs of a set of programs "
			"gave no values of its constants", formulas[0],
			std::move(w).report());
		return r.with_value(std::nullopt);
	}
	return r.with_value(r.merge_take(std::move(w)).value());
}

/** @internal @copydoc fixpoint_route_strategy @endinternal */
template <NodeType node>
result<fixpoint_verdict> fixpoint_route_strategy(tref fm,
	std::shared_ptr<data_game_strategy<node>>& strategy, bool needs_machine)
{
	result<fixpoint_verdict> r;
	LOG_TRACE << "fixpoint_route_strategy/fm: " << LOG_FM(fm);
	strategy = nullptr;
	if (ltl_finite_routing()) return r.with_value(fixpoint_verdict::not_taken);
	TAU_TRY(const fixpoint_verdict v, fixpoint_route_detail::play<node>(fm,
		0, 0, &strategy, needs_machine));
	LOG_TRACE << "fixpoint_route_strategy/result: "
		<< fixpoint_route_detail::verdict_text(v);
	return r.with_value(v);
}

/** @internal @copydoc fixpoint_route_constants @endinternal */
template <NodeType node>
result<std::optional<tref>> fixpoint_route_constants(tref fm, bool exact) {
	using tau = tree<node>;
	result<std::optional<tref>> r;
	LOG_TRACE << "fixpoint_route_constants/fm: " << LOG_FM(fm);
	if (ltl_finite_routing()) return r.with_value(std::nullopt);
	namespace fr = fixpoint_route_detail;
	const trefs games = fr::games_of<node>(fm, true);
	const ltl_part_scope parts(games.size() > 1);
	std::optional<tref> values;
	// a value wins the conjunction exactly when it wins every part
	if (games.size() == 1 || fr::every_game_made<node>(games, true)) {
		values = tau::_T();
		for (tref part : games) {
			TAU_TRY(const auto won, fr::won_for<node>(part, exact));
			if (!won) { values = std::nullopt; break; }
			values = tau::build_wff_and(*values, *won);
			if (tau::get(*values).equals_F()) break;
		}
	}
	LOG_TRACE << "fixpoint_route_constants/result: "
		<< LOG_FM(values.value_or(nullptr));
	return r.with_value(values);
}

} // namespace idni::tau_lang
