// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include <algorithm>
#include <chrono>
#include <functional>
#include <map>
#include <ranges>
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
// reads it at step s, where every position it reads is known. The reads are built with
// the hooks on, whatever the caller has, so that each has one spelling (shift_io_vars).
template <NodeType node>
tref read_from(tref f, int_t t, int_t s) {
	using tau = tree<node>;
	subtree_map<node, tref> m;
	std::optional<use_hooks_guard<node>> one_spelling(std::in_place, true);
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
	one_spelling.reset();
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
	// A predicate and its copies at other steps have variables beside each other
	// (place). A step that is read from a later one spells all its predicates
	// further back (instance): the variables of these, given at the end, would
	// stand far from those that the same reads have already.
	static constexpr uint32_t most_copies = 1 << 10;
	subtree_map<node, uint32_t> places_;
	std::vector<uint32_t> copies_;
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
	bool over_time_ = false; // for a trial of an order alone (nodes_of)
	size_t numbered_ = 0; // the formulas numbered while the table had room
	std::map<std::pair<int, bool>, int> clocked_;
	subtree_map<node, int> ids_;
	trefs read_;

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
	// @p f read as late as can be: the same for its copies at other steps
	static tref at_its_latest(tref f) {
		const int_t last = last_fixed_step<node>(f);
		if (last >= 0) f = read_from<node>(f, last, last);
		std::optional<int_t> least;
		for (tref v : tau::get(f).select_top(is_child<node, tau::io_var>)) {
			const int_t back = get_io_var_shift<node>(v);
			least = std::min(least.value_or(back), back);
		}
		return read_from<node>(f, least.value_or(0), 0);
	}
	// @p f spelled as its copies at other steps are (read_from). A read that was typed
	// prints the same and can be another tree, so it would be another predicate with a
	// place of its own.
	static tref as_a_copy(tref f) {
		return last_fixed_step<node>(f) < 0 ? read_from<node>(f, 0, 0) : f;
	}
	uint32_t new_place() {
		copies_.push_back(0);
		return static_cast<uint32_t>(copies_.size() - 1);
	}
	// The place of the predicate @p f, its negation, and their copies.
	uint32_t place(tref f) {
		tref k = at_its_latest(f);
		if (auto it = places_.find(k); it != places_.end()) return it->second;
		auto no = places_.find(at_its_latest(tau::build_wff_neg(f)));
		return places_.emplace(k, no != places_.end() ? no->second
			: new_place()).first->second;
	}
	uint32_t new_variable(uint32_t at) {
		if (copies_[at] == most_copies) at = new_place();
		return at * most_copies + copies_[at]++;
	}
	// a predicate, or the negation of one met before
	int atom(tref f) {
		if (tref copy = as_a_copy(f); !tau::subtree_equals(copy, f))
			return number(copy);
		tref no = tau::build_wff_neg(f);
		if (auto it = ids_.find(no); it != ids_.end())
			return neg(it->second);
		const uint32_t v = new_variable(place(f));
		read_.push_back(f);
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
		default:
			if (over_time_ && over_formulas(t)) return fold([&](int a, int b) {
				return disj(a, b); });
			return atom(f);
		}
	}
	int equiv(int a, int b) {
		return spell(functions_.iff(id(a), id(b)), connective::equiv, a, b);
	}
	int last_fixed_in(tref f) const {
		const int_t last = last_fixed_step<node>(f);
		return static_cast<int>(last < 0 ? -1 : last - from_);
	}
	static bool over_formulas(const tau& t) {
		return t.has_child()
			&& std::ranges::all_of(t.get_children(), is<node, tau::wff>); }
	// The nodes that what @p fms say together takes with the predicates @p read in the
	// order @p order. Where @p most are too few, SIZE_MAX less the formulas numbered
	// before: the further an order comes, the better. An operator over time counts as
	// what one of its operands says: a step of the game puts the rules around it together.
	static size_t nodes_of(const trefs& fms, const std::vector<trefs>& read,
		const std::vector<uint32_t>& order, int_t from, size_t most)
	{
		letters l(from, {});
		l.over_time_ = true;
		l.functions_.max_nodes = l.functions_.limit = most;
		for (uint32_t v : order) for (tref f : read[v]) l.number(f);
		int all = 1;
		for (tref f : fms) if (all = l.conj(all, l.number(f)); l.functions_.full)
			return SIZE_MAX - l.numbered_;
		return l.size();
	}
	// The most nodes of a trial.
	static constexpr size_t most_tried = size_t{ 1 } << 18;
	// Gives the predicates of @p fms the first places, in the order a formula has them
	// or with those that one part of it reads close to each other (close_order),
	// whichever has the smaller table. As it is written,
	// `(o4 <-> o1 || o2 || o3) && (o1 <-> a1) && (o2 <-> a2) && (o3 <-> a3)`
	// remembers all the outputs before it reads the first a. But with the a that every
	// case of `i = 1 ? (a && b1) : i = 2 ? (a && b2) : ...` reads moved to the middle of
	// the cases, it remembers each case before that. The time constraints come first: any
	// number of parts can read `[t > 0]`, which would draw all they read to one place.
	void number_close(const trefs& fms) {
		// the predicates of each place, the places as they are met; first the constraints
		std::vector<trefs> read(1);
		subtree_map<node, uint32_t> place_of;
		std::vector<std::vector<uint32_t>> parts;
		subtree_map<node, std::set<uint32_t>> known;
		auto of = [&](auto&& self, tref f) -> const std::set<uint32_t>& {
			if (auto it = known.find(f); it != known.end()) return it->second;
			std::set<uint32_t> all;
			const auto& t = tau::get(f)[0];
			const auto operands = t.get_children();
			if (operands.empty()) {}
			else if (t.is(tau::constraint)) read[0].push_back(f);
			else if (!std::ranges::all_of(operands, is<node, tau::wff>)) {
				auto it = place_of.find(at_its_latest(f));
				if (it == place_of.end()) it = place_of.find(
					at_its_latest(tau::build_wff_neg(f)));
				if (it == place_of.end()) {
					it = place_of.emplace(at_its_latest(f),
						static_cast<uint32_t>(read.size())).first;
					read.emplace_back();
				}
				all.insert(it->second);
				read[it->second].push_back(f);
			} else {
				// a chain of one connective is one part
				subtree_set<node> met;
				trefs todo(operands.rbegin(), operands.rend());
				while (!todo.empty()) {
					tref x = todo.back();
					todo.pop_back();
					if (!met.insert(x).second) continue;
					const auto& c = tau::get(x)[0];
					if (c.value.nt == t.value.nt && (c.is(tau::wff_and)
						|| c.is(tau::wff_or)))
					{
						for (tref y : c.get_children()
							| std::views::reverse) todo.push_back(y);
						continue;
					}
					const auto& one = self(self, x);
					all.insert(one.begin(), one.end());
				}
				if (all.size() > 1) parts.emplace_back(all.begin(), all.end());
			}
			return known.emplace(f, std::move(all)).first->second;
		};
		for (tref fm : fms) of(of, fm);
		std::vector<uint32_t> order(read.size());
		std::iota(order.begin(), order.end(), 0u);
		const auto close = close_order(static_cast<uint32_t>(read.size()), parts);
		// The two take turns with more and more room, so the trials cost a small
		// multiple of the smaller table.
		if (close != order) for (size_t most = 1 << 10; ; most *= 4) {
			const size_t as_read = nodes_of(fms, read, order, from_, most),
				beside = nodes_of(fms, read, close, from_, most);
			if (std::min(as_read, beside) > most && most < most_tried) continue;
			if (beside < as_read) order = close;
			break;
		}
		for (uint32_t v : order) for (tref f : read[v]) number(f);
	}
public:
	// The letters of the reduction of @p fms, whose steps count from @p from.
	letters(int_t from, const trefs& fms) : from_(from) { number_close(fms); }

	// the predicates in the order they were met
	const trefs& read() const { return read_; }

	int number(tref f) {
		if (tau::get(f).equals_F()) return 0;
		if (tau::get(f).equals_T()) return 1;
		if (auto it = ids_.find(f); it != ids_.end()) return it->second;
		const int l = number_new(f);
		ids_.emplace(f, l);
		numbered_ += !functions_.full;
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
		if (clock_ < 0) clock_ = spell(functions_.var(new_variable(new_place())),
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
	// bit i of a game that remembers what is asked in bits, @p back steps
	// before
	tref bit(int i, size_t back) const {
		const size_t type = get_ba_type_id<node>(bool_carrier_type<node>());
		const std::string name = "o__bit" + std::to_string(i);
		return tau::build_bf_eq(back
			? tau::build_out_var_at_t_minus(name, back, type)
			: tau::build_out_var_at_t(build_var_name<node>(name), type),
			build_bf_t_type<node>(type));
	}
	int remembered(int i, int l) {
		tref f = bit(i, 1);
		if (const auto read = functions_.support(id(l)); !read.empty())
			places_.try_emplace(at_its_latest(f),
				*read.rbegin() / most_copies);
		return number(f);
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
	size_t size() const { return functions_.nodes.size(); }
};

// The formulas as nodes of the reading (fixpoint_reading.h). The steps count
// from the step @p from of the formulas; `alive` is the hidden output of the
// guards of reads past the end (guard_reads_outside_trace), of the type @p type.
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

// The type of the hidden stream in @p fm, nullopt when the system of @p fm has
// none.
template <NodeType node>
std::optional<size_t> alive_type(tref fm) {
	using tau = tree<node>;
	tref v = tau::get(fm).find_top([](tref n) {
		return is_child<node, tau::io_var>(n) && !is_input_stream<node>(n)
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
	const subtree_map<node, tref>& played_;
	const int_t lookback_; // the deepest of the formulas
	// fixed steps so near to each other are read by one letter, even where
	// nothing looks back so far. The number is measured, no law, and further
	// ones were not tried: for eight rules, each about two steps that lie
	// eight apart, one letter for each rule took 1280 units of work, and
	// comparison by comparison 149000
	static constexpr int_t near_steps = 8;
	subtree_map<node, int> done_;
	const bool hooks_ = tau::use_hooks;

	int lower_new(tref n) {
		const bool temporal = has_temporal_operator<node>(n);
		bool over_fixed = false;
		if (!temporal && !played_.empty())
			n = rewriter::replace<node>(n, played_);
		if (!temporal) {
			// A formula over fixed positions says the same at every step. A
			// letter reads all its steps at the last of them, so that one
			// letter of `o1[10] = 0 && o1[2010] = 1` would have a window of
			// 2000 steps: it is read comparison by comparison. Where its
			// steps lie near to each other, or no further apart than the
			// formulas look back anyway, it is one letter: the reduction goes
			// through the cases of its letters, twice as many for each
			// `[t = 0] -> (o1[t] = 1 <-> i1[t] = 0)`, which is one about
			// step 0 where a rule looks back, and a window of a few steps
			// costs less in nearly all that was measured.
			bool moving = tau::get(n)
				.find_top(is<node, tau::constraint>) != nullptr;
			int_t first = std::numeric_limits<int_t>::max(), last = -1;
			for (tref v : tau::get(n).select_top(
					is_child<node, tau::io_var>))
				if (is_io_initial<node>(v)) {
					const int_t at = get_io_time_point<node>(v);
					first = std::min(first, at), last = std::max(last, at);
				} else moving = true;
			if (last < 0 || (!moving
				&& last - first <= std::max(lookback_, near_steps)))
				return moving ? f_.letter(l_.number(n))
					: f_.fixed(l_.number(n));
			over_fixed = !moving;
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
		default: return temporal ? -1 : over_fixed
			? f_.fixed(l_.number(n)) : f_.letter(l_.number(n));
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
	/// The comparisons of @p played stand for what they are given there; the
	/// formulas read back @p lookback steps at most.
	lowering(letters<node>& l, fixpoint_reduction<letters<node>>& f,
		const subtree_map<node, tref>& played, int_t lookback)
		: l_(l), f_(f), played_(played), lookback_(lookback) {}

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
		return clause(read.asked(n,
			t.child_is(tau::wff_always) ? warm_up : 0), n);
	}
};

template <NodeType node>
struct game {
	data_arena<node> arena;
	std::vector<std::pair<tref, std::string>> atoms;
	// the inputs it takes to have the value that is the worst for the
	// system at every step (values_played)
	std::set<std::string> at_worst = {};
};

// Sorts and names @p atoms, whose order is the order of the variables of the
// data game: the streams as the formula reads them, so that what one of its
// parts reads stays together, and each bit of @p bits (what sets it) as soon as
// the streams that set it are there. The size of the regions depends on it.
template <NodeType node>
void in_reading_order(std::vector<std::pair<tref, std::string>>& atoms,
	letters<node>& l, const std::map<int, int>& bits)
{
	using tau = tree<node>;
	auto streams = [](tref f) {
		std::set<std::string> names;
		for (tref v : tau::get(f).select_top(is_child<node, tau::io_var>))
			names.insert(get_var_name<node>(v));
		return names;
	};
	// what sets each bit: the streams, through other bits too, those it
	// reads itself, and the bits it reads
	struct set_by { std::set<std::string> through, own, bits; };
	std::map<std::string, set_by> waiting;
	for (const auto& [i, set] : bits) {
		const std::string bit = *streams(l.bit(i, 0)).begin();
		for (const auto& name : streams(l.formula(set)))
			(is_remembered_bit_name(name) ? waiting[bit].bits
				: waiting[bit].own).insert(name);
		waiting[bit].through = waiting[bit].own;
	}
	for (bool grows = true; grows; ) {
		grows = false;
		for (auto& [_, x] : waiting) for (const auto& b : x.bits)
			if (auto it = waiting.find(b); it != waiting.end())
				for (const auto& name : it->second.through)
					grows |= x.through.insert(name).second;
	}
	std::map<std::string, size_t> place;
	auto put_bit = [&](auto&& self, const std::string& bit) -> void {
		if (auto x = waiting.extract(bit)) {
			for (const auto& b : x.mapped().bits) self(self, b);
			place.emplace(bit, place.size());
		}
	};
	auto put = [&](const std::string& name) {
		if (!place.emplace(name, place.size()).second) return;
		std::vector<std::string> ready;
		for (const auto& [bit, x] : waiting)
			if (!x.own.empty() && std::ranges::all_of(x.through,
				[&](const auto& by) { return place.contains(by); }))
					ready.push_back(bit);
		for (const auto& bit : ready) put_bit(put_bit, bit);
	};
	for (tref f : l.read())
		for (tref v : tau::get(f).select_top(is_child<node, tau::io_var>))
			if (const std::string& name = get_var_name<node>(v);
				!is_remembered_bit_name(name)) put(name);
	auto last = [&](tref f) -> size_t {
		size_t at = 0;
		for (const auto& name : streams(f))
			if (auto it = place.find(name); it != place.end())
				at = std::max(at, it->second + 1);
			else return SIZE_MAX;
		return at;
	};
	std::vector<std::pair<size_t, tref>> sorted;
	for (const auto& [f, _] : atoms) sorted.emplace_back(last(f), f);
	std::ranges::stable_sort(sorted, {}, [](const auto& x) { return x.first; });
	for (size_t i = 0; i < atoms.size(); ++i)
		atoms[i] = { sorted[i].second, "p" + std::to_string(i) };
}

// The formulas of the letters on the edges of a game, and the atoms of the
// data game: every predicate such a formula reads, each once.
template <NodeType node>
class edge_labels {
	using tau = tree<node>;
	letters<node>& l_;
	std::vector<std::pair<tref, std::string>>& atoms_;
	std::map<int, tref> labels_;
	subtree_set<node> seen_;
public:
	edge_labels(letters<node>& l,
		std::vector<std::pair<tref, std::string>>& atoms)
		: l_(l), atoms_(atoms) {}
	// adds the predicates of a formula; they are named when all are there
	// (in_reading_order)
	void read(tref label) {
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
			} else atoms_.emplace_back(f, "");
		}
	}
	tref operator()(int label) {
		auto [it, fresh] = labels_.try_emplace(label, nullptr);
		if (fresh) {
			it->second = shift_io_vars<node>(l_.formula(label), 0);
			read(it->second);
		}
		return it->second;
	}
};

// The game of the reduction on the arena of the data game.
template <NodeType node>
game<node> game_on_formulas(const reduced_arena& a, letters<node>& l) {
	using tau = tree<node>;
	using chooser = typename data_arena<node>::chooser;
	game<node> out;
	edge_labels<node> labels(l, out.atoms);
	std::map<int, int> bits;
	for (const auto& x : a.v) for (const auto& [i, set] : x.bits)
		if (int& known = bits[i]; known <= 1) known = set;
	for (const auto& [i, set] : bits)
		labels(set), labels.read(l.bit(i, 0));
	for (const auto& x : a.v) {
		const size_t id = out.arena.v.size();
		const bool sink = id == reduced_arena::system_wins
			|| id == reduced_arena::environment_wins;
		auto& y = out.arena.v.emplace_back(typename data_arena<node>::vertex{
			x.system ? 1 : 0, x.priority, sink ? chooser::none
				: x.system ? chooser::outputs : chooser::inputs, {} });
		for (const auto& e : x.edges)
			y.edges.push_back({ labels(e.label), e.dst, x.system });
		if (x.bits.empty()) continue;
		trefs sets;
		for (const auto& [i, set] : x.bits)
			sets.push_back(tau::build_wff_equiv(l.bit(i, 0), labels(set)));
		tref all = tau::build_wff_and(sets);
		for (auto& e : y.edges) e.label = tau::build_wff_and(e.label, all);
	}
	in_reading_order<node>(out.atoms, l, bits);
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
	in_reading_order<node>(out.atoms, l, {});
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

// Whether one question of the closed formula @p q to an algebra can take long: it has a
// long operation (long_operations) on words of more than four bits. Read off the
// formula, so it is the same on every machine.
template <NodeType node>
bool can_take_long(tref q) {
	return !std::ranges::all_of(long_operations<node>(q), [](tref n) {
		const size_t width = pack_modular_width<node>(find_ba_type<node>(n));
		return width && width <= 4; });
}

// A number quantified over time that one value stands for. `ex n S(n)` picks n
// once, for every step, so `ex n always A(n)` is not `always ex n A(n)`: unless
// some value m does at each step all that any other does, A(n) -> A(m) whatever
// the streams are. `ex n S(n)` is then S(m), and each part A(m) of it is
// `ex n A(n)`, asked at its step alone: no value is written out, and the game
// remembers none. A limit above all outputs is such a number, the highest of its
// type. `all` is the dual. Whether there is an m is one question without time, for
// every type and any width. It holds with inputs, and for a program.
template <NodeType node>
class dominated_number {
	using tau = tree<node>;
	// a part without temporal operator, and whether S grows with it
	using part = std::pair<tref, bool>;
	tref var_;
	bool mixed_ = false; // a part stands where S may do both
	std::map<part, tref> done_;

	bool reads_it(tref n) const {
		return std::ranges::any_of(tau::get(n).get_free_vars(),
			[&](tref v) { return tau::subtree_equals(v, var_); });
	}
	// @p n with by(p) for each part p that reads the number
	tref each_part(tref n, bool grows, const auto& by) {
		if (mixed_ || !reads_it(n)) return n;
		if (auto it = done_.find({ n, grows }); it != done_.end())
			return it->second;
		tref out = n;
		if (!has_temporal_operator<node>(n)) out = by(n, grows);
		else {
			const auto& t = tau::get(n)[0];
			trefs of;
			switch (t.value.nt) {
			case tau::wff_parenthesis: case tau::wff_and: case tau::wff_or:
			case tau::wff_always: case tau::wff_sometimes:
			case tau::wff_until: case tau::wff_release:
			case tau::wff_weak_until: case tau::wff_once:
			case tau::wff_historically: case tau::wff_since:
			case tau::wff_trigger: case tau::wff_neg:
			case tau::wff_imply: case tau::wff_rimply:
			case tau::wff_ex: case tau::wff_all: break;
			default: mixed_ = true; return n;
			}
			for (size_t i = 0; i < t.children_size(); ++i) {
				const tref c = t.child(i);
				const bool turned = t.is(tau::wff_neg)
					|| (t.is(tau::wff_imply) && i == 0)
					|| (t.is(tau::wff_rimply) && i == 1);
				of.push_back(tau::get(c).is(tau::wff)
					? each_part(c, grows != turned, by) : c);
			}
			out = tau::get(tau::wff, tau::get(t.value, of));
		}
		return done_[{ n, grows }] = out;
	}
	static tref joined(const trefs& of) {
		return of.empty() ? tau::_T() : tau::build_wff_and(of);
	}
	// The conjuncts of @p n as it is written: the parts of `!(A || B)` would
	// start each at its own step.
	static void conjuncts_of(tref n, trefs& out) {
		const auto& t = tau::get(n);
		if (t.child_is(tau::wff_parenthesis) || t.child_is(tau::wff_and))
			for (tref c : t[0].get_children()) conjuncts_of(c, out);
		else out.push_back(n);
	}
	// @p n with `always A` for the `always` statements among its conjuncts
	// that start together: `(always A) && (always B)` is `always (A && B)`
	static tref always_together(tref n) {
		trefs all, out;
		conjuncts_of(n, all);
		std::map<int_t, trefs> bodies;
		for (tref c : all) {
			const auto& t = tau::get(c);
			if (t.child_is(tau::wff_always)
				&& !has_temporal_operator<node>(t[0].first()))
					bodies[body_max_lookback<node>(t[0].first())]
						.push_back(t[0].first());
			else out.push_back(c);
		}
		for (const auto& [_, of] : bodies)
			out.push_back(tau::build_wff_always(joined(of)));
		return joined(out);
	}
	// What the time constraints of @p n make of it at some step.
	static trefs at_steps(tref n) {
		std::set<int64_t> steps{ 0 };
		for (tref c : tau::get(n).select_top(is<node, tau::constraint>))
			for (int64_t i = -1; i <= 1; ++i)
				steps.insert(int64_t{ constraint_numeral<node>(c) } + i);
		trefs of;
		for (int64_t t : steps) if (t >= 0)
			of.push_back(constraints_at<node>(n, static_cast<int_t>(t)));
		return of;
	}
	explicit dominated_number(tref var) : var_(var) {}

	// `ex var scope` without the number; nullptr where no value stands for it
	template <typename R>
	tref without(tref scope, R& r) {
		scope = always_together(scope);
		// what it asks of the number alone holds for m, and need not be
		// done for a number it does not hold for
		trefs conjuncts, own;
		conjuncts_of(scope, conjuncts);
		for (tref c : conjuncts) if (reads_it(c)
			&& !has_temporal_operator<node>(c) && !tau::get(c).find_top(
				[](tref x) { return is_child<node, tau::io_var>(x)
					|| tau::get(x).is(tau::constraint); }))
						own.push_back(c);
		std::vector<part> parts;
		each_part(scope, true, [&](tref n, bool grows) {
			parts.emplace_back(n, grows);
			return n;
		});
		if (mixed_ || parts.empty()) return nullptr;
		const tref m = tau::build_variable(std::to_string(
			find_biggest_var_id<node>(scope) + 1),
			tau::get(var_).get_ba_type());
		auto of_m = [&](tref n) {
			return quantifiers_over_time_detail::put_value<node>(n, var_, m); };
		// chosen before the number: it may depend on them
		trefs before;
		for (tref v : tau::get(scope).get_free_vars())
			if (!tau::get(v).child_is(tau::io_var)
				&& !tau::subtree_equals(v, var_)) before.push_back(v);
		trefs does_all;
		for (const auto& [p, grows] : parts) for (tref n : at_steps(p)) {
			const tref does = grows ? tau::build_wff_imply(n, of_m(n))
				: tau::build_wff_imply(of_m(n), n);
			trefs any;
			for (tref v : tau::get(does).get_free_vars())
				if (!tau::subtree_equals(v, var_)
					&& !tau::subtree_equals(v, m)
					&& std::ranges::none_of(before, [&](tref b) {
						return tau::subtree_equals(v, b); }))
							any.push_back(v);
			does_all.push_back(any.empty() ? does
				: tau::build_wff_all_many(any, does));
		}
		const tref allowed = joined(own);
		tref question = tau::build_wff_ex(m, tau::build_wff_and(
			of_m(allowed), tau::build_wff_all(var_,
				tau::build_wff_imply(allowed, joined(does_all)))));
		if (!before.empty())
			question = tau::build_wff_all_many(before, question);
		// one that can take the algebra longer than the game takes is not
		// asked, on any machine
		if (can_take_long<node>(question)) return nullptr;
		time_budget_handled budget; // of a question, where the user set one
		const auto met = decided_satisfiability<node>(question, r);
		if (budget.ran_out() || !met || !*met) return nullptr;
		done_.clear();
		return each_part(scope, true, [&](tref n, bool grows) {
			return grows ? tau::build_wff_ex(var_,
					tau::build_wff_and(allowed, n))
				: tau::build_wff_all(var_,
					tau::build_wff_imply(allowed, n)); });
	}
public:
	/// @p fm without the quantifiers over time whose number one value stands for.
	/// Over finite traces its comparisons have their guards in the text
	/// (guard_reads_outside_trace). A guard is a comparison of the hidden stream or
	/// a time constraint like another, and the question asks A(n) -> A(m) for all its
	/// values, so what a comparison of a missing step is makes no difference.
	template <typename R>
	static tref eliminated(tref fm, R& r) {
		fm = commute_quantifiers_over_time<node>(fm);
		if (!tau::get(fm).find_top(is_quantifier_over_time<node>)
			|| has_weak_read<node>(fm)
			|| tau::get(fm).find_top([](tref n) {
				return tau::get(n).is(tau::ref)
					|| tau::get(n).is(tau::capture); })) return fm;
		// a name inside a constant, which the question cannot bind
		auto names = rigid_names<node>(fm);
		if (!names) return fm;
		for (tref v : tau::get(fm).get_free_vars())
			names->erase(tau::get(v).to_str());
		for (tref u : tau::get(fm).select_all(is_uconst<node>))
			names->erase(tau::get(u).to_str());
		if (!names->empty()) return fm;
		const use_hooks_guard<node> hooks(true);
		bool changed = false;
		auto without_number = [&](tref n) -> tref {
			if (!is_quantifier_over_time<node>(n)) return n;
			const auto& q = tau::get(n)[0];
			const bool all = q.is(tau::wff_all);
			const tref var = q.first();
			if (is_spec_type<node>(tau::get(var).get_ba_type())) return n;
			const tref out = dominated_number(var).without(all
				? to_nnf<node>(tau::build_wff_neg(q.second()))
				: q.second(), r);
			if (!out) return n;
			changed = true;
			LOG_DEBUG << "Fixpoint route: one value stands for the number "
				"of " << LOG_FM(n);
			return all ? to_nnf<node>(tau::build_wff_neg(out)) : out;
		};
		const tref out = post_order<node>(fm).apply_unique(without_number,
			while_is_formula<node>);
		return changed ? canonize_quantifier_ids<node>(out) : fm;
	}
};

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
	// A clause asked with a warm-up keeps its quantifier: the `always` below it
	// starts by its own reads, and as a statement of its own would start later.
	if (warm_up == 0)
		fm = dominated_number<node>::eliminated(fm, r);
	TAU_TRY(fm, eliminate_quantifiers_over_time<node>(fm));
	// There is no implicit always: a formula whose only temporal operators
	// are past ones is played as written, and holds at its start.
	if (!has_temporal_operator<node>(fm)) {
		// the algebra decides whether a constant of type tau is 0 or
		// equal to another, the pipeline what stands beside it
		if (finite && tau::get(fm).find_top([](tref n) {
			const auto& t = tau::get(n);
			return t.is_ba_constant()
				&& is_spec_type<node>(t.get_ba_type()); }))
			return left("a constant of type tau under no temporal operator");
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

// The comparisons of @p fm, asked from step 0, that one value of their stream
// decides, with what they are then: the value that is the worst for the system
// in all comparisons of an input, and with @p outputs the best in all of an
// output. The environment, or the system, may as well play it at every step, so
// with these comparisons decided the same player wins, and with some of them
// too: `G (i1[t] = 1 -> F (o1[t] = 1))` is won as `G F (o1[t] = 1)` is. With
// the inputs alone a program for that is one for @p fm. Such a comparison reads
// one step, no other stream, no constant of the specification and no variable,
// and stands where the formula grows with it or falls with it; over a @p finite
// trace it reads no step that may be past the end.
template <NodeType node, typename R>
subtree_map<node, tref> values_played(tref fm, bool outputs, bool finite, R& r) {
	using tau = tree<node>;
	struct comparison { tref fm; bool grows; };
	struct stream { tref read = nullptr; bool barred = false;
		std::vector<comparison> in; };
	std::map<std::string, stream> streams;
	std::set<std::pair<tref, int>> seen;
	auto leaf = [&](tref n, int way) {
		const auto& t = tau::get(n);
		const trefs reads = t.select_top(is_child<node, tau::io_var>);
		if (reads.empty()) return;
		const tref v = reads[0];
		const bool alone = way != 0
			&& !is_spec_type<node>(find_ba_type<node>(v))
			&& !(finite && (is_weak_read<node>(v)
				|| is_io_initial<node>(v) || forward_offset<node>(v) > 0))
			&& !is_ltl_guard_stream(get_var_name<node>(v))
			&& std::ranges::all_of(reads, [&](tref x) {
				return tau::subtree_equals(x, v); })
			&& std::ranges::all_of(t.select_top(is<node, tau::variable>),
				is_child<node, tau::io_var>)
			&& !t.find_top([](tref x) { return is_uconst<node>(x)
				|| tau::get(x).is(tau::ref)
				|| tau::get(x).is(tau::constraint); });
		for (tref x : reads) {
			stream& s = streams[get_var_name<node>(x)];
			if (!s.read) s.read = x;
			if (!alone) s.barred = true;
		}
		if (alone) streams[get_var_name<node>(v)].in.push_back(
			{ n, way > 0 });
	};
	// `way` is 1 where the formula grows with n, -1 where it falls with it, 0
	// where it may do both
	auto walk = [&](auto& self, tref n, int way) -> void {
		if (!seen.emplace(n, way).second) return;
		const auto& t = tau::get(n);
		if (!t.is(tau::wff) || !t.has_child()) return;
		const auto& o = t[0];
		auto operands = [&](auto way_of) {
			for (size_t i = 0; i < o.children_size(); ++i)
				if (tau::get(o.child(i)).is(tau::wff))
					self(self, o.child(i), way_of(i));
		};
		switch (o.value.nt) {
		case tau::wff_parenthesis: case tau::wff_and: case tau::wff_or:
		case tau::wff_always: case tau::wff_sometimes: case tau::wff_until:
		case tau::wff_release: case tau::wff_weak_until: case tau::wff_once:
		case tau::wff_historically: case tau::wff_since:
		case tau::wff_trigger: case tau::wff_all: case tau::wff_ex:
			return operands([&](size_t) { return way; });
		case tau::wff_neg: return operands([&](size_t) { return -way; });
		case tau::wff_imply: return operands([&](size_t i) {
			return i == 0 ? -way : way; });
		case tau::wff_rimply: return operands([&](size_t i) {
			return i == 1 ? -way : way; });
		case tau::wff_equiv: case tau::wff_xor:
			return operands([](size_t) { return 0; });
		case tau::wff_conditional: return operands([&](size_t i) {
			return i == 0 ? 0 : way; });
		default: return leaf(n, way);
		}
	};
	walk(walk, fm, 1);
	subtree_map<node, tref> values;
	for (const auto& [name, s] : streams) {
		const bool input = is_input_stream<node>(s.read);
		if (s.barred || (!input && !outputs)) continue;
		trefs says;
		for (const auto& c : s.in) {
			const tref read = tau::get(c.fm).find_top(
				is_child<node, tau::io_var>);
			const tref x = rewriter::replace<node>(c.fm,
				subtree_map<node, tref>{ { read, s.read } });
			says.push_back(c.grows == input ? tau::build_wff_neg(x) : x);
		}
		const auto some = decided_satisfiability<node>(
			tau::build_wff_and(says), r);
		if (some && *some) for (const auto& c : s.in)
			values[c.fm] = c.grows == input ? tau::_F() : tau::_T();
	}
	LOG_DEBUG << "Fixpoint route: comparisons one value of a stream decides "
		"for its player: " << values.size();
	return values;
}

// The game of @p fm as asked from @p start_time, its always statements from
// @p warm_up steps later at the earliest, when the route takes it. Over finite
// traces the game has the hidden stream that says where the trace ends. With
// @p step_vertices each step of a stretch that reads alike is a vertex of its
// own, as a machine needs it. With @p won, which says who wins a game, a game
// that takes long to make is left for one with the same winner, where every
// winning strategy wins @p fm too; such a one is asked for sooner when no
// @p program is to be read off, and before those the game that remembers what
// is asked in bits, which is played with at most the work given. With
// @p asks_only the game is empty: there is one. @p beside is another way to the
// winner, or a bound on the work, started when the first work does not make the
// game (fixpoint_reduction::game); when it is the first one through, there is
// no game.
template <NodeType node>
result<std::optional<game<node>>> game_of(tref fm, int_t start_time,
	int_t warm_up, bool step_vertices = false,
	const std::function<std::optional<bool>(const game<node>&, size_t)>&
		won = {},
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
		|| !fm || !tau::get(fm).is(tau::wff))
			return r.with_value(std::nullopt);
	const bool finite = ltl_finite_routing();
	if (finite && (start_time > 0 || warm_up > 0))
		return left("a finite trace asked from a later step");
	TAU_TRY(fm, widened<node>(fm));
	const infinite_traces_scope infinite;
	const bool_carrier_scope<node> carrier(fm);
	const char* why = nullptr;
	TAU_TRY(auto ready, readable<node>(fm, start_time, warm_up, finite, why));
	if (!ready.fm) return left(why);
	fm = ready.fm, warm_up = ready.warm_up;
	const size_t type = ready.type;
	const bool from_start = won && start_time == 0 && warm_up == 0
		&& !has_program_set_stream<node>(fm);
	// they stay in fm, whose clauses start at their deepest lookback
	const auto played = from_start && !program
		? values_played<node>(fm, true, finite, r)
		: subtree_map<node, tref>{};
	// The second round reads the fixed steps compared with a moving one
	// through held copies.
	for (bool held : { false, true }) {
		if ((why = unplayable<node>(fm, start_time, finite)))
			return left(why);
		letters<node> l(start_time, { fm });
		using reduction = fixpoint_reduction<letters<node>>;
		reduction f(l, 64, program ? reduction::program_work
			: ltl_route_verdict_work ? ltl_route_verdict_work
			: reduction::verdict_work);
		const int_t lookback = get_deepest_lookback<node>(fm);
		lowering<node> lower(l, f, played, lookback);
		auto clauses_of = [&](lowering<node>& lower) {
			written_formulas<node> formulas(start_time, type);
			typename lowering<node>::reading read(formulas, finite);
			auto clauses = lower.clauses(fm, warm_up, read);
			if (clauses && finite) {
				auto trace = lower.clause(read.trace());
				using expr = typename lowering<node>::clause_expr;
				clauses = expr{ expr::kind::all, -1,
					{ std::move(*clauses), std::move(*trace) } };
			}
			return clauses;
		};
		const auto clauses = clauses_of(lower);
		if (!clauses) return left("a temporal operator under a quantifier");
		if (asks_only && !finite && f.has_game(*clauses))
			return r.with_value(game<node>{});
		// for a program: the same formula where the environment plays the
		// values that are the worst for the system, with letters of its own
		std::optional<letters<node>> worst_l;
		std::optional<reduction> worst_f;
		std::optional<typename lowering<node>::clause_expr> worst;
		std::set<std::string> at_worst;
		bool by_worst = false;
		auto game_of_worst = [&](size_t work) -> std::optional<reduced_arena> {
			if (!from_start || !program) return std::nullopt;
			if (!worst_l) {
				worst_l.emplace(start_time, trefs{ fm });
				worst_f.emplace(*worst_l, 64, reduction::program_work);
				const auto inputs = values_played<node>(fm, false, finite, r);
				lowering<node> lower_worst(*worst_l, *worst_f, inputs,
					lookback);
				if (!inputs.empty()) worst = clauses_of(lower_worst);
				for (const auto& [c, _] : inputs)
					at_worst.insert(get_var_name<node>(tau::get(c)
						.find_top(is_child<node, tau::io_var>)));
			}
			if (!worst) return std::nullopt;
			auto a = worst_f->game_within(*worst, work);
			by_worst = a.has_value();
			return a;
		};
		// A program plays the bits as hidden outputs; its machine would have
		// a state for each of their values. An update is planned on the
		// formula's own game, whose depth is that of the formula.
		const bool bits = !program
			|| (!step_vertices && !ltl_revision_planned);
		bool answered = false;
		auto a = !won ? f.game(*clauses) : f.game(*clauses,
			[&](const reduced_arena& x) {
				return won(game_on_formulas<node>(x, l), 0); }, game_of_worst,
			bits ? reduction::small_game : reduction::no_limit,
			[&](const reduced_arena& x, size_t work) {
				return bits ? won(game_on_formulas<node>(x, l), work)
					: std::nullopt; },
			// a program follows the formula's own game where there is one,
			// and a finite trace has no other
			program, !finite,
			[&](const auto& rest) {
				return answered = beside && beside(rest); });
		if (answered) {
			LOG_DEBUG << "Fixpoint route: no game is made, what was asked "
				"beside it came first";
			return r.with_value(std::nullopt);
		}
		if (a) {
			if (step_vertices)
				a = step_by_step(*a, [] { check_limits(); });
			auto g = game_on_formulas<node>(*a, by_worst ? *worst_l : l);
			if (by_worst) g.at_worst = std::move(at_worst);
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

// Whether the system chooses all that @p fm speaks of, stream by stream and from
// step 0 on, as the question below reads it: no input, no constant chosen
// beforehand, no call, no value of type tau, no stream of the engine's own, no
// read before step 0 and none that a missing step makes true, and no past
// operator, which sees the first steps.
template <NodeType node>
bool of_outputs_alone(tref fm) {
	using tau = tree<node>;
	const auto& t = tau::get(fm);
	if (!t.is(tau::wff) || has_past_operators<node>(fm)
		|| has_weak_read<node>(fm) || t.find_top([](tref n) {
			const auto& x = tau::get(n);
			return x.is(tau::ref) || is_uconst<node>(n)
				|| ((x.is_ba_constant() || x.is(tau::variable))
					&& is_spec_type<node>(x.get_ba_type())); }))
		return false;
	const trefs reads = t.select_top(is_child<node, tau::io_var>);
	if (reads.empty()) return false;
	for (tref v : reads) {
		const std::string name = get_var_name<node>(v);
		if (io_var_direction<node>(tau::trim(v)) == 0
			|| is_input_stream<node>(v) || is_ltl_guard_stream(name)
			|| is_program_set_stream(name)
			|| (is_io_initial<node>(v)
				&& get_io_time_point<node>(v) < 0)) return false;
	}
	return std::ranges::all_of(t.get_free_vars(), [](tref v) {
		return tau::get(v).child_is(tau::io_var); });
}

// The question without time that a formula is where no `always` carries a value
// from one step to the next.
//
// The condition, on the formula in negation normal form with its quantifiers
// moved in where they commute. The system chooses all it reads, from step 0 on
// (of_outputs_alone), nothing is read ahead and no constant holds a name. It is
// a disjunction of such formulas, or `ex x` over one, or a conjunction of
// - rules: `always` over conjuncts that each read one step `t-k`, or none;
// - statements over fixed steps, also below an `always`, asked at late steps;
// - combinations by `&&`, `||`, `ex x` and `all x` of conditions on numbers
//   alone and of `sometimes` that hold no temporal operator, read no fixed step
//   and have time constraints, if any, that hold late;
// - `ex x` over such a conjunction, with an `always` in it: a number in front.
// Anything else gives nullptr here, and a game.
//
// The system wins such a formula exactly when its parts, asked one by one, hold;
// where a rule says less at an early step than late, only a yes is an answer.
// The trees have to say the same: one read is one tree
// (shift_io_vars and at_fixed spell them all), and each number in front is a
// variable of its own (in_front_), or a binder around a `sometimes` could bind
// it in the rules asked there.
//
// The parts:
// - each step owes what the `always` bodies say, its rules: `ex v rules(v)`;
// - a `sometimes` holds somewhere exactly when the steps it reads can have
//   values that meet it and the rules: `ex w (A(w) && rules(w))`. One that
//   stands in a disjunction or under a quantifier is replaced where it stands.
//   Where a rule
//   says less at an early step, as `[t > 3] -> ..` does, an early window may do
//   when no late one does: a yes is an answer then, a no is not;
// - the statements over fixed steps are one part, with the rules there.
// Quantifiers over time stay in front of the parts, or around a `sometimes`:
// `ex n always (o1[t] <= n && o1[t] >= { 3 })` is `ex n ex v (v <= n && v >=
// { 3 })`. Nothing is written out over the values of a type, and one `always`
// or several, in any order, are the same rules.
template <NodeType node>
class closed_question {
	using tau = tree<node>;
	// `rules_` are the `always` bodies, each reading one step, the current one
	trefs rules_, fixed_, sometimes_, in_front_;
	int64_t late_ = 0; // a step after every change of a time constraint
	int_t ids_ = 0; // of the numbers taken in front, above all of the sentence

	static trefs reads(tref n) {
		return tau::get(n).select_top(is_child<node, tau::io_var>);
	}
	static bool timed(tref n) {
		return tau::get(n).find_top(is<node, tau::constraint>) != nullptr;
	}
	static std::set<int_t> steps_back(tref n) {
		std::set<int_t> back;
		for (tref v : reads(n)) if (!is_io_initial<node>(v))
			back.insert(get_io_var_shift<node>(v));
		return back;
	}
	static bool reads_fixed(tref n) {
		return std::ranges::any_of(reads(n), [](tref v) {
			return is_io_initial<node>(v); });
	}
	// @p n with a value for each read
	static tref some(tref n) {
		const trefs vars = tau::get(n).get_free_vars();
		trefs of;
		for (tref v : vars) if (tau::get(v).child_is(tau::io_var))
			of.push_back(v);
		return of.empty() ? n : tau::build_wff_ex_many(of, n);
	}
	static tref all_of(const trefs& of) {
		return of.empty() ? tau::_T() : tau::build_wff_and(of);
	}
	// What the rules say of step @p step, in the reads of the current step.
	trefs rules_at(int64_t step) const {
		trefs of;
		for (tref x : rules_) of.push_back(constraints_at<node>(x,
			static_cast<int_t>(step)));
		return of;
	}
	// @p n, whose reads are of the current step or fixed, at step @p step.
	static tref at_fixed(tref n, int_t step) {
		subtree_map<node, tref> m;
		for (tref v : reads(n)) m[v] = tau::trim(
			tau::build_out_var_at_n(get_var_name<node>(v),
				is_io_initial<node>(v) ? get_io_time_point<node>(v)
					: step, find_ba_type<node>(v)));
		return m.empty() ? n : rewriter::replace<node>(n, m);
	}
	// Whether each time constraint in @p n, in negation normal form, makes n
	// weakest at a late step: then a window where n holds can lie late.
	bool weakest_late(tref n, bool yes = true) const {
		const auto& t = tau::get(n);
		if (!t.is(tau::wff) || !timed(n)) return true;
		if (t.child_is(tau::constraint)) return yes == ctn_holds_at<node>(
			t.first(), static_cast<int_t>(late_));
		if (t.child_is(tau::wff_neg))
			return weakest_late(t[0].first(), !yes);
		for (size_t nt : { size_t{ tau::wff_and }, size_t{ tau::wff_or },
			size_t{ tau::wff_parenthesis } }) if (t.child_is(nt))
				return std::ranges::all_of(t[0].get_children(),
					[&](tref c) { return weakest_late(c, yes); });
		return false;
	}
	// @p n, a `sometimes` or `always` free combination of them, with each
	// replaced by whether a window meets it and the rules; nullptr for
	// anything else.
	tref somewhere(tref n) const {
		const auto& t = tau::get(n);
		if (!has_temporal_operator<node>(n))
			return reads(n).empty() && !timed(n) ? n : nullptr;
		if (t.child_is(tau::wff_parenthesis)) return somewhere(t[0].first());
		if (t.child_is(tau::wff_and) || t.child_is(tau::wff_or)) {
			trefs of;
			for (tref c : t[0].get_children()) {
				of.push_back(somewhere(c));
				if (!of.back()) return nullptr;
			}
			return t.child_is(tau::wff_and) ? tau::build_wff_and(of)
				: tau::build_wff_or(of);
		}
		if (t.child_is(tau::wff_ex) || t.child_is(tau::wff_all)) {
			const tref body = somewhere(t[0].second());
			if (!body) return nullptr;
			return t.child_is(tau::wff_ex)
				? tau::build_wff_ex(t[0].first(), body)
				: tau::build_wff_all(t[0].first(), body);
		}
		if (!t.child_is(tau::wff_sometimes)) return nullptr;
		tref asked = t[0].first();
		while (tau::get(asked).child_is(tau::wff_parenthesis))
			asked = tau::get(asked)[0].first();
		// `sometimes sometimes A` is `sometimes A`
		if (tau::get(asked).child_is(tau::wff_sometimes))
			return somewhere(asked);
		if (has_temporal_operator<node>(asked) || reads_fixed(asked)
			|| !weakest_late(asked)) return nullptr;
		trefs window{ constraints_at<node>(asked,
			static_cast<int_t>(late_)) };
		for (int_t back : steps_back(asked)) for (tref x : rules_at(late_))
			window.push_back(shift_io_vars<node>(x, -back));
		return some(all_of(window));
	}
	// The conjunct @p c of a statement asked from step @p start on; false where
	// it carries a value on.
	bool says(tref c, bool always, int_t start) {
		const auto back = steps_back(c);
		if (reads_fixed(c) || !always) {
			// the same at every step
			if (!back.empty() || timed(c)) return false;
			fixed_.push_back(c);
			return true;
		}
		if (back.size() > 1) return false;
		const int_t at = back.empty() ? 0 : *back.begin();
		if (at < start) c = tau::build_wff_or(tau::build_wff_ctn_lt(
			tau::get(tau::ctnvar, "t"),
			tau::get_num(static_cast<uint64_t>(start))), c);
		// counted from the step it reads
		subtree_map<node, tref> m;
		for (tref x : tau::get(c).select_top(is<node, tau::constraint>))
			m[x] = tau::trim(constraint_on_copy<node>(x, at, 1));
		rules_.push_back(shift_io_vars<node>(m.empty() ? c
			: rewriter::replace<node>(c, m), at));
		return true;
	}
	// Sorts the conjuncts of @p n; false where one carries a value on, or is
	// none of the parts above.
	bool sort(tref n) {
		const auto& t = tau::get(n);
		if (t.child_is(tau::wff_parenthesis)) return sort(t[0].first());
		if (t.child_is(tau::wff_and)) return std::ranges::all_of(
			t[0].get_children(), [&](tref c) { return sort(c); });
		const bool always = t.child_is(tau::wff_always);
		if (always || !has_temporal_operator<node>(n)) {
			const tref body = always ? t[0].first() : n;
			// a time constraint alone is asked at the first step
			if (has_temporal_operator<node>(body)
				|| (!always && timed(body))) return false;
			const auto all = steps_back(body);
			const int_t start = all.empty() ? 0 : *all.rbegin();
			trefs of;
			conjuncts_under_time<node>(body, {}, of);
			return std::ranges::all_of(of, [&](tref c) {
				return says(c, always, start); });
		}
		// A value chosen for the rules is chosen in front of all parts. Two
		// binders beside each other may have one id: it gets a new one, or
		// the other would bind it in the rules asked there.
		if (t.child_is(tau::wff_ex) && tau::get(n).find_top(
			is_child<node, tau::wff_always>))
		{
			const tref var = t[0].first();
			in_front_.push_back(tau::build_variable(std::to_string(++ids_),
				tau::get(var).get_ba_type()));
			const subtree_map<node, tref> m{ { var, in_front_.back() } };
			auto shadows = [&var](tref x) {
				return is_logical_or_functional_quant<node>(x)
					&& tau::subtree_equals(tau::trim(x), var); };
			return sort(rewriter::replace_until<node, decltype(shadows)>(
				t[0].second(), m, shadows));
		}
		sometimes_.push_back(n);
		return true;
	}
	tref parts() {
		const trefs late = rules_at(late_);
		trefs of{ some(all_of(late)) };
		std::set<int_t> steps;
		for (tref x : fixed_) for (tref v : reads(x))
			steps.insert(get_io_time_point<node>(v));
		// The steps where a rule says something of its own: before, at and
		// after each numeral.
		std::set<int64_t> early{ 0 };
		for (tref x : rules_) for (tref c : tau::get(x).select_top(
			is<node, tau::constraint>))
				for (int64_t i = -1; i <= 1; ++i) early.insert(
					int64_t{ constraint_numeral<node>(c) } + i);
		for (int64_t step : early) if (step >= 0 && step < late_
			&& !steps.contains(static_cast<int_t>(step)))
				of.push_back(some(all_of(rules_at(step))));
		trefs window;
		for (tref x : fixed_) window.push_back(at_fixed(x, 0));
		for (int_t step : steps) for (tref x : rules_at(step))
			window.push_back(at_fixed(x, step));
		if (!window.empty()) of.push_back(some(all_of(window)));
		for (tref x : sometimes_) {
			of.push_back(somewhere(x));
			if (!of.back()) return nullptr;
		}
		tref whole = tau::build_wff_and(of);
		for (tref var : in_front_ | std::views::reverse)
			whole = tau::build_wff_ex(var, whole);
		return whole;
	}
	static tref of_normal_form(tref n, int64_t late, int_t ids, bool& exact) {
		const auto& t = tau::get(n);
		if (t.child_is(tau::wff_parenthesis))
			return of_normal_form(t[0].first(), late, ids, exact);
		// a run meets A || B, or `ex x A`, when one meets A for some x
		if (t.child_is(tau::wff_or)) {
			trefs of;
			for (tref c : t[0].get_children()) {
				of.push_back(of_normal_form(c, late, ids, exact));
				if (!of.back()) return nullptr;
			}
			return tau::build_wff_or(of);
		}
		if (t.child_is(tau::wff_ex) && has_temporal_operator<node>(n)) {
			const tref body = of_normal_form(t[0].second(), late, ids,
				exact);
			return body ? tau::build_wff_ex(t[0].first(), body) : nullptr;
		}
		closed_question q;
		q.late_ = late, q.ids_ = ids;
		if (!q.sort(n)) return nullptr;
		if (!q.sometimes_.empty()) exact &= std::ranges::all_of(q.rules_,
			[&](tref x) { return q.weakest_late(x); });
		return q.parts();
	}
public:
	/// The question that @p fm is, asked from step 0 over infinite traces;
	/// nullptr where it is none: with an input or a constant chosen
	/// beforehand, or where a value is carried on. @p exact is false where
	/// only a yes to the question is an answer.
	static tref of(tref fm, bool& exact) {
		if (!of_outputs_alone<node>(fm)) return nullptr;
		// a name inside a constant is one value for all parts
		if (const auto rigid = rigid_names<node>(fm);
			!rigid || !rigid->empty()) return nullptr;
		for (tref v : reads(fm)) if (!is_io_initial<node>(v)
			&& forward_offset<node>(v) > 0) return nullptr;
		// every read spelled one way: the rules and what they are asked
		// beside speak of the same value where they read the same step, and
		// a parsed `t` is another tree than a built one
		{
			// no hook folds what keeps the start of a statement
			const use_hooks_guard<node> as_written(false);
			fm = shift_io_vars<node>(fm, 0);
		}
		fm = to_nnf<node>(commute_quantifiers_over_time<node>(fm));
		const int64_t late = last_constraint_numeral<node>(fm)
			+ int64_t{ 2 } + body_max_lookback<node>(fm);
		if (late > std::numeric_limits<int_t>::max()) return nullptr;
		exact = true;
		return of_normal_form(fm, late, find_biggest_var_id<node>(fm), exact);
	}
};

// Whether the closed formula @p q holds, by its parts: a conjunction does not
// where one operand does not, also beside one the algebra leaves undecided, and
// it does only where all do. A disjunction is the dual. The operands that can take
// long are asked last.
template <NodeType node, typename R>
std::optional<bool> decided_by_parts(tref q, R& r) {
	using tau = tree<node>;
	const auto& t = tau::get(q);
	if (t.child_is(tau::wff_parenthesis))
		return decided_by_parts<node>(t[0].first(), r);
	const bool all = t.child_is(tau::wff_and);
	if (!all && !t.child_is(tau::wff_or)) {
		// a budget of a question that the user set and that runs out here is
		// none of the command
		time_budget_handled budget;
		const auto holds = decided_satisfiability<node>(q, r);
		return budget.ran_out() ? std::nullopt : holds;
	}
	trefs of = t[0].get_children();
	std::ranges::stable_partition(of, [](tref c) {
		return !can_take_long<node>(c); });
	std::optional<bool> out = all;
	for (tref c : of) {
		const auto holds = decided_by_parts<node>(c, r);
		if (holds && *holds != all) return holds;
		if (!holds) out = std::nullopt;
	}
	return out;
}

// The truth of the closed formula @p q by the algebra that decides it whole;
// nullopt where it speaks of several (one_closed_group) or stays undecided. Why it
// does, the regions of the game meet too, and report.
template <NodeType node>
std::optional<bool> closed_truth(tref q) {
	using tau = tree<node>;
	const auto& t = tau::get(q);
	if (t.equals_T()) return true;
	if (t.equals_F()) return false;
	const tref v = t.find_top(is<node, tau::variable>);
	if (!v || !one_closed_group<node>(q)
		|| !pack_type_decides_closed<node>(find_ba_type<node>(v)))
			return std::nullopt;
	return pack_decide_closed<node>(find_ba_type<node>(v), q)
		.value_or(std::nullopt);
}

// What the system has to meet at every step of @p fm, in the reads of the current
// step, where every step is played for itself; nullptr for any other formula. The
// `always` statements of such a one read no other step, constant or time.
template <NodeType node>
tref each_step_alone(tref fm) {
	using tau = tree<node>;
	if (has_past_operators<node>(fm) || has_weak_read<node>(fm)
		|| tau::get(fm).find_top([](tref n) {
			const auto& x = tau::get(n);
			return x.is(tau::ref) || x.is(tau::capture)
				|| x.is(tau::constraint) || is_uconst<node>(n)
				|| ((x.is_ba_constant() || x.is(tau::variable))
					&& is_spec_type<node>(x.get_ba_type())); }))
		return nullptr;
	for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>)) {
		const std::string name = get_var_name<node>(v);
		if (io_var_direction<node>(tau::trim(v)) == 0
			|| is_io_initial<node>(v) || forward_offset<node>(v) > 0
			|| get_io_var_shift<node>(v) != 0
			|| is_ltl_guard_stream(name) || is_program_set_stream(name))
				return nullptr;
	}
	trefs todo{ fm }, rules;
	while (!todo.empty()) {
		const auto& t = tau::get(todo.back());
		todo.pop_back();
		if (t.child_is(tau::wff_parenthesis) || t.child_is(tau::wff_and))
			for (tref c : t[0].get_children()) todo.push_back(c);
		// one read is one tree, as a binder takes it
		else if (t.child_is(tau::wff_always)
			&& !has_temporal_operator<node>(t[0].first()))
				rules.push_back(shift_io_vars<node>(t[0].first(), 0));
		else return nullptr;
	}
	return tau::build_wff_and(rules);
}

// The most comparisons the question below is split over: it is asked once for
// each of their truths.
inline constexpr size_t most_comparisons_split = 8;

// Who wins @p fm, true for the system, where every step is played for itself
// (each_step_alone); nullopt where it is not, or where the question stays
// undecided.
//
// The system has to meet A at each step after it has seen the inputs there, and
// what it answers changes nothing later. So `always A` is won exactly when `all i
// ex o A` holds, i the inputs of A and o its outputs. A comparison of inputs
// alone, whose values another algebra than that of the outputs holds, has its
// truth before an output is chosen, and the algebra of the outputs reads nothing
// of it but that. So the question is asked for each truth of these comparisons
// that some inputs give, and holds when all of those hold.
template <NodeType node, typename R>
std::optional<bool> decided_by_one_step(tref fm, R& r) {
	using tau = tree<node>;
	const tref step = each_step_alone<node>(fm);
	if (!step) return std::nullopt;
	std::optional<closed_group> own;
	for (tref v : tau::get(step).get_free_vars()) {
		if (!tau::get(v).child_is(tau::io_var)) return std::nullopt;
		if (!own && !is_input_stream<node>(v))
			own = closed_group_of<node>(find_ba_type<node>(v));
	}
	if (!own) return std::nullopt;
	subtree_set<node> beside;
	for (tref c : tau::get(step).select_top(is_aba_comparison<node>)) {
		const trefs vars = tau::get(c).select_top(is<node, tau::variable>);
		if (!vars.empty() && std::ranges::all_of(vars, [&](tref v) {
			return tau::get(v).child_is(tau::io_var)
				&& is_input_stream<node>(v)
				&& closed_group_of<node>(find_ba_type<node>(v)) != own;
		})) beside.insert(tau::trim_right_sibling(c));
	}
	if (beside.size() > most_comparisons_split) return std::nullopt;
	// It is asked without a bound: the first region of the game that would be played
	// without it holds the same question.
	time_budget_handled budget; // of a question, where the user set one
	std::optional<bool> won = true;
	for (size_t truths = 0; truths < size_t{ 1 } << beside.size(); ++truths) {
		subtree_map<node, tref> values;
		trefs given;
		for (tref c : beside) {
			const bool holds = (truths >> given.size() & 1) != 0;
			values[c] = holds ? tau::_T() : tau::_F();
			given.push_back(holds ? c : tau::build_wff_neg(c));
		}
		if (!given.empty()) {
			const auto met = decided_satisfiability<node>(
				tau::build_wff_and(given), r);
			if (!met) return std::nullopt;
			if (!*met) continue;
		}
		tref question = values.empty() ? step
			: rewriter::replace<node>(step, values);
		trefs ins, outs;
		for (tref v : tau::get(question).get_free_vars())
			(is_input_stream<node>(v) ? ins : outs).push_back(v);
		if (!outs.empty()) question = tau::build_wff_ex_many(outs, question);
		if (!ins.empty()) question = tau::build_wff_all_many(ins, question);
		LOG_DEBUG << "Fixpoint route: each step is played for itself, the "
			"question of one step: " << LOG_FM(question);
		const auto holds = closed_truth<node>(question);
		if (budget.ran_out()) return std::nullopt;
		if (holds == std::optional<bool>(false)) return false;
		if (!holds) won = std::nullopt;
	}
	return won;
}

// The work of the question whether a finite trace is ended in its first steps, as
// fixpoint_route_verdict_within counts it.
inline constexpr size_t ended_trace_work = size_t{ 1 } << 15;

// The report of a game of @p fm that failed, as a rejected candidate: the
// pipeline answers, and says itself what it finds missing.
template <NodeType node, typename T>
void reject_game(result<T>& r, const char* why, tref fm, report&& tried) {
	hide_superseded_unknowns(tried);
	hide_replaced_route_configuration(tried);
	append_rejected_candidate(r, why, tree<node>::get(fm).to_str(),
		std::move(tried));
}

// Who wins @p g, true for the system; nullopt when the data game does not tell
// with @p work, counted in steps of the reduction (0 is no bound). With @p formulas
// the regions may be formulas too, where one question to the algebra is not counted.
// @p undecided receives the report of a game that failed.
template <NodeType node>
std::optional<bool> winner_of(const game<node>& g, size_t work,
	bool needs_machine, bool formulas, std::optional<report>& undecided)
{
	// each step of the reduction is worth some of the play
	const data_game_work_scope most(work * 8);
	const infinite_traces_scope infinite;
	ltl_verdict_scope verdict_scope;
	ltl_undecided_checks_scope undecided_checks;
	auto v = solve_data_game_once<node>(std::string{}, g.atoms, {}, {},
		formulas, nullptr, nullptr, nullptr, false, false,
		!needs_machine, &g.arena);
	if (!v.has_value()) {
		if (!undecided) undecided.emplace();
		undecided->append(std::move(v).report());
		return std::nullopt;
	}
	return v.value() == data_game_verdict::realizable ? std::optional(true)
		: v.value() == data_game_verdict::unrealizable
			? std::optional(false) : std::nullopt;
}

// Plays the game of @p fm. With @p strategy, a verdict of realizable comes
// with the strategy there; with @p needs_machine too, with one that has a
// machine. @p played receives the game.
template <NodeType node>
result<fixpoint_verdict> play(tref fm, int_t start_time, int_t warm_up,
	std::shared_ptr<data_game_strategy<node>>* strategy, bool needs_machine,
	std::optional<game<node>>* played = nullptr);

// play() of a formula that is no question without time, or whose question has no
// answer yet.
template <NodeType node>
result<fixpoint_verdict> play_game(tref fm, int_t start_time, int_t warm_up,
	std::shared_ptr<data_game_strategy<node>>* strategy, bool needs_machine,
	std::optional<game<node>>* played, bool verdict_alone)
{
	result<fixpoint_verdict> r;
	// Steps that never meet in a comparison are games of their own, and the
	// window of each is that much smaller. A program would have to play them
	// in turn: for one the whole game is made.
	data_game_question one_step;
	if (verdict_alone && !ltl_finite_routing()) {
		TAU_TRY(tref written, widened<node>(fm));
		// asked by the game, and only where it would be left to regions
		// that keep their quantifiers
		one_step = [written, &r] {
			return decided_by_one_step<node>(written, r); };
		const trefs copies = ltl_copies_over_time<node>(fm);
		// lost where one copy is, also beside one that is left undecided,
		// and won only where all are
		fixpoint_verdict v = copies.empty() ? fixpoint_verdict::not_taken
			: fixpoint_verdict::realizable;
		std::string spent;
		bool own_bound = false;
		for (tref c : copies) {
			// a time limit that ends the questions of one copy says
			// nothing of the others
			time_budget_handled budget;
			TAU_TRY(fixpoint_verdict one,
				play<node>(c, 0, 0, nullptr, false));
			if (budget.ran_out()) {
				one = fixpoint_verdict::not_taken;
				if (spent.empty()) own_bound = budget.own_bound(),
					spent = time_budget_exhausted();
			}
			if (one != fixpoint_verdict::realizable) v = one;
			if (one == fixpoint_verdict::unrealizable) break;
		}
		if (v == fixpoint_verdict::not_taken && !spent.empty())
			note_time_budget_exhausted(std::move(spent), diag::report{},
				own_bound);
		if (v != fixpoint_verdict::not_taken) return r.with_value(v);
	}
	// Where every step is played for itself, all that meets the rules of a step is
	// a move of the winner, so the verdict is enough. A program takes the table of
	// the moves where that is small: three products o1[t] * i1[t] >= i1[t] of eight
	// bits take gigabytes in one.
	tref step = nullptr;
	if (strategy && !needs_machine && start_time == 0 && warm_up == 0) {
		TAU_TRY(tref written, widened<node>(fm));
		step = each_step_alone<node>(written);
	}
	auto by_steps = [&]() -> result<fixpoint_verdict> {
		*strategy = nullptr;
		auto won = play<node>(fm, 0, 0, nullptr, false);
		if (won.has_value() && won.value() == fixpoint_verdict::realizable)
			*strategy = strategy_of_step<node>(step);
		step = nullptr;
		return won;
	};
	if (step && !data_game_mealy_states) {
		TAU_TRY(const fixpoint_verdict won, by_steps());
		if (won != fixpoint_verdict::not_taken) return r.with_value(won);
	}
	std::optional<report> undecided;
	std::optional<bool> by_ltlsynt;
	// Over finite traces the system ends the trace, and most formulas are won in its
	// first steps, while the game of one that reads an input at step 3 follows a copy
	// of it from step 0 on. Others are lost, which the automaton of ltlsynt shows with
	// fewer positions than the game here has. So where a short try gives no winner,
	// two questions are asked beside the game. The first is the game of the formula on
	// a trace of one, two or three steps: a win there is one of the formula, a loss says
	// nothing. The second is the LTL pipeline with a bounded question. The game goes on
	// while ltlsynt runs, and both ways have one winner. The work is counted
	// and not timed: a clock chooses no answer.
	const bool finite_verdict = verdict_alone && ltl_finite_routing();
	std::optional<bool> beside_game;
	const size_t decision_depth = ltl_decision_depth;
	const bool finite_decision = ltl_finite_decision;
	// what the questions read, also where they are asked inside the making of the game
	struct as_asked {
		size_t depth;
		bool decision, route;
		~as_asked() { ltl_decision_depth = depth;
			ltl_finite_decision = decision;
			ltl_fixpoint_route_param = route; }
	};
	auto asked_as = [](size_t depth, bool decision, bool route) {
		return as_asked{ std::exchange(ltl_decision_depth, depth),
			std::exchange(ltl_finite_decision, decision),
			std::exchange(ltl_fixpoint_route_param, route) }; };
	bool ended_asked = !finite_verdict, pipeline_asked = !finite_verdict;
	auto ended_at_once = [&]() -> bool {
		if (std::exchange(ended_asked, true)) return false;
		using tau = tree<node>;
		const auto reading = asked_as(decision_depth, finite_decision, true);
		for (uint64_t last = 0; last < 3; ++last) {
			tref ended = nullptr;
			{
				const use_hooks_guard<node> as_written(false);
				ended = tau::build_wff_and(fm, tau::build_wff_always(
					tau::build_wff_ctn_lteq(
						tau::get(tau::ctnvar, "t"),
						tau::get_num(last))));
			}
			// a decision folds what it builds
			const use_hooks_guard<node> hooks(true);
			const auto v = fixpoint_route_verdict_within<node>(ended,
				ended_trace_work);
			if (!v.has_value() || v.value() != fixpoint_verdict::realizable)
				continue;
			count_ltl_route("a trace ended in its first steps");
			beside_game = true;
			return true;
		}
		return false;
	};
	// the decision that `ltl-fixpoint-route off` makes, with @p meanwhile beside it
	auto by_pipeline = [&](const std::function<
		bool(const std::function<bool()>&)>& meanwhile) -> bool
	{
		if (pipeline_asked) return false;
		// the game goes on as it stood
		const size_t depth = ltl_decision_depth;
		const bool decision = ltl_finite_decision;
		const auto reading = asked_as(decision_depth, finite_decision, false);
		const ltlsynt_question_scope small(ltlsynt_side_question);
		const data_game_work_scope quick(size_t{ 1 } << 20);
		const strategy_export_scope apart;
		const ltl_witness_suppressed_scope quiet(true);
		bool through = false;
		const std::function<bool(const std::function<bool()>&)> work =
			[&](const std::function<bool()>& ended) {
				const auto game_reading = asked_as(depth, decision, true);
				const use_hooks_guard<node> hooks(true);
				return through = through || meanwhile(ended); };
		const work_beside_tools_scope beside(work);
		auto v = decide_ltl_aba_realizable<node>(fm, 0, false);
		// ended for the work beside it, it has said nothing yet
		if (through) return false;
		pipeline_asked = true;
		if (!v.has_value()) return false;
		count_ltl_route("ltlsynt beside the direct fixpoints");
		beside_game = v.value();
		return true;
	};
	using rest_of_game = std::function<bool(const std::function<bool()>&)>;
	// A machine is read off the first codes alone: the formula regions give
	// none, and codes without bounds can take minutes where the strategy of
	// the abstraction is a machine already.
	auto made = game_of<node>(fm, start_time, warm_up, needs_machine,
		[&](const game<node>& g, size_t work) {
			return winner_of<node>(g, work, needs_machine,
				!needs_machine, undecided);
		}, false, strategy != nullptr,
		// A program comes from the game alone, so that it is the same each
		// time it is made. An output asked for beside the verdict is told
		// here too, not by ltlsynt, which reads fm over infinite traces.
		finite_verdict ? [&](const rest_of_game& rest) {
				return ended_at_once() || by_pipeline(rest); }
			: strategy || needs_machine || start_time > 0 || warm_up > 0
			|| ltl_finite_routing() || ltlsynt_outputs_asked()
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
	if (finite_verdict && !beside_game && made.has_value() && made.value()) {
		const game<node>& whole = *made.value();
		std::optional<report> tried;
		if ((beside_game = winner_of<node>(whole, size_t{ 1 } << 13, false,
			true, tried))) count_ltl_route("direct fixpoints");
		else if (!ended_at_once()) by_pipeline(
			[&](const std::function<bool()>& ended) {
				try {
					const question_answered_scope stop(ended);
					std::optional<report> left;
					beside_game = winner_of<node>(whole, 0, false,
						true, left);
				} catch (const question_answered&) {}
				return beside_game.has_value();
			});
	}
	if (beside_game) {
		auto _s = r.open("fixpoint_route");
		return r.with_value(*beside_game ? fixpoint_verdict::realizable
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
	if (played) *played = g;
	const infinite_traces_scope infinite;
	auto _s = r.open("fixpoint_route");
	ltl_verdict_scope verdict_scope;
	ltl_undecided_checks_scope undecided_checks;
	const data_game_question_scope asked(one_step);
	auto solve = [&] { return solve_data_game<node>(std::string{}, g->atoms,
		{}, {}, !needs_machine, strategy, nullptr, false, !needs_machine,
		&g->arena); };
	auto game = [&] {
		const data_game_work_scope small(step ? size_t{ 1 } << 20
			: data_game_most_work);
		return solve();
	}();
	if (step && (!game.has_value() || (!*strategy
		&& game.value() != data_game_verdict::unrealizable)))
	{
		TAU_TRY(const fixpoint_verdict won, by_steps());
		if (won != fixpoint_verdict::not_taken) return r.with_value(won);
		game = solve();
	}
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
	const bool playable = !strategy
		|| (*strategy && (!needs_machine || (*strategy)->view));
	if (v == data_game_verdict::realizable && playable) {
		count_ltl_route("direct fixpoints");
		return r.with_value(fixpoint_verdict::realizable);
	}
	if (strategy) *strategy = nullptr;
	LOG_DEBUG << "Fixpoint route: the data game leaves the game undecided "
		"or gives no strategy to play; the LTL pipeline decides";
	return r.with_value(fixpoint_verdict::not_taken);
}

template <NodeType node>
result<fixpoint_verdict> play(tref fm, int_t start_time, int_t warm_up,
	std::shared_ptr<data_game_strategy<node>>* strategy, bool needs_machine,
	std::optional<game<node>>* played)
{
	result<fixpoint_verdict> r;
	const bool verdict_alone = ltl_fixpoint_route_param && !strategy
		&& !needs_machine && !played && start_time == 0 && warm_up == 0
		&& !ltlsynt_outputs_asked();
	auto by_game = [&] { return play_game<node>(fm, start_time, warm_up,
		strategy, needs_machine, played, verdict_alone); };
	if (!verdict_alone || ltl_finite_routing()
		|| ltl_skeleton_without_warm_up) return by_game();
	// Where no step carries a value on there is no game, and a question without
	// time decides.
	TAU_TRY(tref written, widened<node>(fm));
	bool exact = true;
	const tref question = closed_question<node>::of(written, exact);
	if (!question) return by_game();
	LOG_DEBUG << "Fixpoint route: no step carries a value on, the question "
		"without time: " << LOG_FM(question);
	auto told = [&](std::optional<bool> met) {
		return met && (*met || exact); };
	auto verdict = [&](bool met) {
		count_ltl_route("a question without time");
		return std::move(r).with_value(met ? fixpoint_verdict::realizable
			: fixpoint_verdict::unrealizable);
	};
	if (!can_take_long<node>(question)) {
		const auto met = decided_by_parts<node>(question, r);
		return told(met) ? verdict(*met) : by_game();
	}
	// With a product of two terms that vary either way can be the long one, and no
	// count tells which. So a child process is asked the question while the game is
	// played here, and the first one through ends the other: both have one winner.
	std::optional<result<fixpoint_verdict>> game;
	auto won = [&] { return game && game->has_value()
		&& game->value() != fixpoint_verdict::not_taken; };
	auto ask = [&]() -> std::optional<bool> {
		report aside;
		return decided_by_parts<node>(question, aside);
	};
	if (!bounded_calls_available()) {
		game.emplace(by_game());
		if (won()) return std::move(*game);
		const auto met = ask();
		return told(met) ? verdict(*met) : std::move(*game);
	}
	const auto asked = run_bounded([&]() -> uint8_t {
		const auto met = ask();
		return met ? *met ? 1 : 0 : 2;
	}, no_bound_ms, [&](const std::function<bool()>& ended) {
		try {
			const question_answered_scope stop(ended);
			game.emplace(by_game());
		} catch (const question_answered&) { game.reset(); }
		return won();
	});
	if (won()) return std::move(*game);
	if (asked.status == bounded_outcome::done && asked.value < 2
		&& told(asked.value == 1)) return verdict(asked.value == 1);
	return game ? std::move(*game) : by_game();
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
		// every comparison is read as it stands
		const subtree_map<node, tref> none{};
		int_t lookback = 0;
		for (tref fm : fms) lookback = std::max(lookback,
			get_deepest_lookback<node>(fm));
		lowering<node> lower(l_, f, none, lookback);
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

inline trefs formulas_of(const std::vector<program_set_part>& parts) {
	trefs out;
	for (const auto& part : parts)
		for (const trefs* of : { &part.realized, &part.broken })
			out.insert(out.end(), of->begin(), of->end());
	return out;
}

// The game on the runs of the literals of @p parts (run_product.h); nullopt
// when a formula has no automaton here, which @p why then explains. The caller
// holds the scopes of the decision: infinite traces and the carrier.
template <NodeType node>
result<std::optional<game<node>>> game_on_runs(
	const std::vector<program_set_part>& parts, const char*& why)
{
	result<std::optional<game<node>>> r;
	letters<node> l(0, formulas_of(parts));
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
	return !ltl_fixpoint_route_param
		? "the direct fixpoint route is not asked"
		: ltlsynt_outputs_asked()
		? "a strategy is asked for, which a game on runs does not give"
		: ltl_finite_routing() ? "finite traces" : nullptr;
}

// Who wins a game on runs. No strategy is asked for: the system has chosen the
// inputs too, so its moves are no program.
template <NodeType node>
result<data_game_verdict> winner_on_runs(const game<node>& g) {
	return solve_data_game_once<node>(std::string{}, g.atoms, {}, {}, true,
		nullptr, nullptr, nullptr, false, false, true, &g.arena);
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
	result<std::optional<tref>> r;
	auto made = game_of<node>(fm, 0, 0);
	if (!made.has_value()) {
		reject_game<node>(r, "the game of the direct fixpoint route could "
			"not be built", fm, std::move(made).report());
		return r.with_value(std::nullopt);
	}
	const auto g = r.merge_take(std::move(made)).value();
	if (!g) return r.with_value(std::nullopt);
	// the game of a formula over finite traces is one over infinite traces
	// that hold their end (game_of), as in play
	const infinite_traces_scope infinite;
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
// all of them grows exponentially with the parts, and by how much depends on
// the order they are written in. @p fm alone where it has no such parts, and
// over finite traces, whose end the parts share. A verdict plays each part. With
// @p program, for what a run plays or prints, those of the run are played
// (ltl_played_parts), and a formula of few stream positions stays whole
// (ltl_parts_first).
template <NodeType node>
trefs games_of(tref fm, bool program) {
	trefs parts;
	if (fm && !ltl_compositional_part && !ltl_finite_routing()) {
		if (!program) parts = ltl_output_groups<node>(fm);
		else if (ltl_parts_first<node>(fm))
			parts = ltl_played_parts<node>(fm);
	}
	return parts.empty() ? trefs{ fm } : parts;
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

// The io variable @p v read @p later steps later (`x[t-k]` as `x[t-k+later]`,
// `x[n]` as `x[n+later]`), as a stream of the other player.
template <NodeType node>
tref read_by_other_player(tref v, int_t later) {
	using tau = tree<node>;
	const auto& at = tau::get(io_var_node<node>(v))[1][0];
	tref offset;
	if (is_io_initial<node>(v))
		offset = tau::get_integer(get_io_time_point<node>(v) + later);
	else {
		const bool shifted = at.is(tau::shift) || at.is(tau::fwd_shift);
		const tref t = shifted ? at.first() : at.get();
		const int_t k = forward_offset<node>(v)
			- get_io_var_shift<node>(v) + later;
		offset = k == 0 ? t : tau::get(k > 0 ? tau::fwd_shift
			: tau::shift, t, tau::get_num(
				static_cast<size_t>(k > 0 ? k : -k)));
	}
	return tau::trim(build_io_var_at<node>(is_input_stream<node>(v)
			? node::output_variable() : node::input_variable(),
		build_var_name<node>(get_var_name<node>(v)), offset,
		find_ba_type<node>(v)));
}

// @p fm with the inputs and the outputs swapped, each input read
// @p inputs_later steps later and each output @p outputs_later.
template <NodeType node>
tref swap_players(tref fm, int_t inputs_later, int_t outputs_later) {
	using tau = tree<node>;
	use_hooks_guard<node> hooks_off(false);
	subtree_map<node, tref> m;
	for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>))
		m[v] = read_by_other_player<node>(v, is_input_stream<node>(v)
			? inputs_later : outputs_later);
	return m.empty() ? fm : rewriter::replace<node>(fm, m);
}

// The specification of the environment against a clause @p fm asked at step
// @p from: the negation of @p fm with the players swapped. The environment
// picks the inputs of a step before it sees the outputs of that step, and a
// system reads the inputs of a step before it picks its outputs, so the outputs
// of @p fm come one step later: `o1[n]` is the input `o1[n+1]` here, and
// `i1[n]` the output `i1[n]`. What @p fm says of step t is asked at step t+1,
// where all it reads is known.
template <NodeType node>
tref environment_clause(tref fm, int_t from) {
	using tau = tree<node>;
	const auto& t = tau::get(fm);
	const bool always = t.child_is(tau::wff_always);
	const bool statement = always || t.child_is(tau::wff_sometimes);
	auto later = [](tref x) {
		return swap_players<node>(keep_past_ranges<node>(
			delay_part<node>(x, 1), 1, "t"), 0, 1);
	};
	tref no = tau::build_wff_neg(later(statement ? t[0].first() : fm));
	tref time = tau::get(tau::ctnvar, "t");
	tref start = tau::get_num(static_cast<uint64_t>(from) + 1);
	if (t.child_is(tau::wff_sometimes)) return tau::build_wff_always(
		tau::build_wff_or(tau::build_wff_ctn_lt(time, start), no));
	return tau::build_wff_sometimes(tau::build_wff_and(always
		? tau::build_wff_ctn_gteq(time, start)
		: tau::build_wff_ctn_eq(time, start), no));
}

// The specification of the environment against @p fm, asked from step 0, each
// clause at its own start (environment_clause). Over finite traces a clause is
// what the @p reading makes of it.
template <NodeType node>
tref environment_specification(tref fm,
	fixpoint_reading<written_formulas<node>>* reading = nullptr)
{
	using tau = tree<node>;
	const auto& t = tau::get(fm);
	if (t.child_is(tau::wff_parenthesis))
		return environment_specification<node>(t[0].first(), reading);
	trefs of;
	if (t.child_is(tau::wff_and) || t.child_is(tau::wff_or)) {
		for (tref c : t[0].get_children())
			of.push_back(environment_specification<node>(c, reading));
		return t.child_is(tau::wff_and) ? tau::build_wff_or(of)
			: tau::build_wff_and(of);
	}
	if (!reading) return environment_clause<node>(fm,
		skeleton_clause_start<node>(fm));
	const auto c = reading->asked(fm);
	return environment_clause<node>(c.formula, c.start);
}

// The same over finite traces, as a specification over infinite ones. The
// system of @p fm also says where the trace ends, with the hidden stream, an
// input here; one that does not end it has lost.
template <NodeType node>
tref environment_specification_over_finite_traces(tref fm) {
	using tau = tree<node>;
	const bool_carrier_scope<node> carrier(fm);
	const auto guards = alive_type<node>(fm);
	const size_t type = guards ? *guards
		: get_ba_type_id<node>(bool_carrier_type<node>());
	fm = ready_for_finite_traces<node>(fm, type);
	written_formulas<node> formulas(0, type);
	fixpoint_reading<written_formulas<node>> reading(formulas, true);
	const auto trace = reading.trace();
	return tau::build_wff_or(
		environment_clause<node>(trace.formula, trace.start),
		environment_specification<node>(fm, &reading));
}

// The game of the environment's specification @p other, made over finite traces
// when @p finite. A clause made over them says with a time constraint from which
// step on it is asked, and is asked at every step from there, also at one before
// its deepest lookback, where an infinite trace starts a clause.
template <NodeType node>
result<fixpoint_verdict> play_environment(tref other, bool finite,
	std::shared_ptr<data_game_strategy<node>>* strategy, bool needs_machine)
{
	const infinite_traces_scope infinite;
	struct starts_as_written {
		bool outer = ltl_skeleton_without_warm_up;
		~starts_as_written() { ltl_skeleton_without_warm_up = outer; }
	} starts;
	if (finite) ltl_skeleton_without_warm_up = true;
	return play<node>(other, 0, 0, strategy, needs_machine);
}

// What each proposition of the machine @p m stands for and what @p m takes
// the values before step 0 to be, as text, each formula through @p written.
template <NodeType node>
std::pair<ltlsynt_legend, std::vector<std::string>> machine_legend(
	const ltl_aba_solution<node>& m, const std::function<tref(tref)>& written)
{
	std::pair<ltlsynt_legend, std::vector<std::string>> out;
	for (const auto& [atom, prop] : m.atoms)
		out.first.emplace_back(prop, atom_text<node>(written(atom)));
	for (tref h : m.history)
		out.second.push_back(atom_text<node>(written(h)));
	return out;
}

// The machine @p m in HOA, spelled as ltlsynt spells a strategy, with the
// lines @p headers among its headers.
template <NodeType node>
std::string machine_hoa(const ltl_aba_solution<node>& m,
	const std::string& headers = {})
{
	const auto& a = m.aut;
	std::ostringstream out;
	out << "HOA: v1\nStates: " << a.num_states << "\nStart: "
		<< a.initial_state << "\nAP: " << a.aps.size();
	for (const auto& p : a.aps) out << " \"" << p << "\"";
	out << "\nacc-name: all\nAcceptance: 0 t\n"
		"properties: trans-labels explicit-labels state-acc\n"
		"controllable-AP:";
	// the propositions of the inputs come first
	for (size_t i = m.input_props.size(); i < a.aps.size(); ++i)
		out << " " << i;
	out << "\n" << headers << "--BODY--\n";
	for (size_t q = 0; q < a.edges.size(); ++q) {
		out << "State: " << q << "\n";
		for (const auto& e : a.edges[q])
			out << "[" << e.guard_label << "] " << e.dst << "\n";
	}
	out << "--END--\n";
	return out.str();
}

// A strategy to export: its machine in HOA. A header `tau-atom:` gives the
// comparison each proposition stands for, and `tau-before-start:` a value the
// machine takes for a step before step 0; HOA leaves headers that start with
// a small letter to the tool that writes them.
template <NodeType node>
std::string exported_strategy(const ltl_aba_solution<node>& m) {
	auto quoted = [](const std::string& s) {
		std::string q = "\"";
		for (char c : s) {
			if (c == '"' || c == '\\') q += '\\';
			q += c;
		}
		return q + "\"";
	};
	const auto [atoms, before] = machine_legend<node>(m,
		[](tref x) { return x; });
	std::string headers;
	for (const auto& [prop, text] : atoms)
		headers += "tau-atom: " + quoted(prop) + " " + quoted(text) + "\n";
	for (const auto& text : before)
		headers += "tau-before-start: " + quoted(text) + "\n";
	return machine_hoa<node>(m, headers);
}

// Shows the environment's strategy against @p fm, which is unrealizable: by
// determinacy it is a winning strategy for the specification of the
// environment, and the route plays that game. Where it gives none the reason
// takes its place, so that `ltl-witness` and `explain` never go silent.
template <NodeType node>
result<void> tell_counter_strategy(tref fm, int_t start_time, int_t warm_up) {
	using tau = tree<node>;
	result<void> r;
	static const std::string head =
		"=== ENV COUNTER-STRATEGY (UNREAL witness) ===\n";
	auto none = [&](const std::string& why) {
		env_counter_strategy_print(head + "none: " + why + "\n", false);
		report_env_counter_strategy(r.report(), false, why);
		return std::move(r).with_value();
	};
	// the formulas are taken as written; the game is played with the hooks,
	// which decide what values a type has
	std::optional<use_hooks_guard<node>> as_written(std::in_place, false);
	TAU_TRY(fm, eliminate_quantifiers_over_time<node>(fm));
	const trefs streams = tau::get(fm).select_top(
		is_child<node, tau::io_var>);
	if (std::ranges::none_of(streams, is_input_stream<node>)) {
		env_counter_strategy_print(head + "any inputs: the specification "
			"is unsatisfiable\n", true);
		report_counter_strategy_of_no_model(r.report());
		return r.with_value();
	}
	if (start_time > 0 || warm_up > 0 || ltl_played_from_later_step)
		return none("the specification is asked from a later step than 0");
	if (!ltl_finite_routing() && alive_type<node>(fm))
		return none("the specification was read over finite traces");
	if (tau::get(fm).find_top(is_uconst<node>))
		return none("the system chooses the uninterpreted constants of the "
			"specification, and what the environment plays depends on them");
	if (has_program_set_stream<node>(fm))
		return none("the specification is a set of programs, whose hidden "
			"streams have values the system chooses before step 0");
	if (last_fixed_step<node>(fm) >= std::numeric_limits<int_t>::max() - 1)
		return none("the game needs a step past the last one");
	const bool finite = ltl_finite_routing();
	tref other = finite ? environment_specification_over_finite_traces<node>(fm)
		: environment_specification<node>(fm);
	const infinite_traces_scope infinite;
	as_written.reset();
	LOG_DEBUG << "Specification of the environment: " << LOG_FM(other);
	std::shared_ptr<data_game_strategy<node>> strategy;
	TAU_TRY(const fixpoint_verdict v,
		play_environment<node>(other, finite, &strategy, true));
	if (v == fixpoint_verdict::unrealizable)
		return r.with_error(code::internal_error, "internal error: the "
			"system wins neither the game of the specification nor the "
			"environment the game against it",
			{{label::value, truncate_for_message(TAU_TO_STR(fm))}});
	if (v != fixpoint_verdict::realizable || !strategy || !strategy->view)
		return none("the data game gives no finite machine that plays the "
			"environment against this specification");
	// an input of the environment's game is an output one step later
	const auto [atoms, before] = machine_legend<node>(*strategy->view,
		[](tref x) { return swap_players<node>(x, -1, 0); });
	std::string text;
	for (const auto& [prop, atom] : atoms)
		text += "  " + prop + " := " + atom + "\n";
	for (const auto& b : before) text += "  before step 0: " + b + "\n";
	text += machine_hoa<node>(*strategy->view);
	env_counter_strategy_print(head + text + "\n", true);
	report_env_counter_strategy(r.report(), true, text);
	return r.with_value();
}

// Exports the strategies @p machines of a verdict realizable: at once, or
// with the decision around it (strategy_export_scope).
inline void export_machines(report& rep, std::vector<std::string>&& machines) {
	if (ltl_strategy_export_depth == 0) {
		export_strategies(rep, machines);
		return;
	}
	for (auto& m : machines)
		ltl_pending_strategy_exports.push_back(std::move(m));
}

// What a report says of a realizable part without a machine. The strategy may need
// more than finitely many values, or have a machine that the game does not build.
inline constexpr std::string_view strategy_without_machine =
	"the strategy is not exported: no finite machine was found for it";

// The label @p n of an edge, its atoms by the names @p name_of gives them.
template <NodeType node>
std::string label_text(tref n, const subtree_map<node, std::string>& name_of,
	bool inside = false)
{
	using tau = tree<node>;
	const auto& t = tau::get(n);
	if (t.equals_T()) return "T";
	if (t.equals_F()) return "F";
	if (auto it = name_of.find(n); it != name_of.end()) return it->second;
	if (t.child_is(tau::wff_parenthesis))
		return label_text<node>(t[0].first(), name_of, inside);
	if (t.child_is(tau::wff_neg))
		return "!" + label_text<node>(t[0].first(), name_of, true);
	const char* between = t.child_is(tau::wff_and) ? " && "
		: t.child_is(tau::wff_or) ? " || " : " <-> ";
	std::string out;
	for (tref c : t[0].get_children())
		out += (out.empty() ? "" : between)
			+ label_text<node>(c, name_of, true);
	return inside ? "(" + out + ")" : out;
}

// Prints the game @p g.
template <NodeType node>
void print_game(const game<node>& g, std::ostream& out) {
	subtree_map<node, std::string> name_of;
	out << "\nData atoms (" << g.atoms.size() << "):\n";
	for (const auto& [atom, name] : g.atoms) {
		name_of.emplace(atom, name);
		out << "  " << name << "  :=  " << atom_text<node>(atom) << "\n";
	}
	const auto& v = g.arena.v;
	out << "\nGame: " << v.size() << " positions, the play starts at "
		<< g.arena.init << "\nThe environment moves by the inputs, the system "
		"by the outputs. The system wins a\nplay when the highest priority "
		"met again and again is odd.\n";
	for (size_t i = 0; i < v.size(); ++i) {
		out << "  position " << i;
		if (i == reduced_arena::system_wins) {
			out << ": the system has won\n";
			continue;
		}
		if (i == reduced_arena::environment_wins) {
			out << ": the environment has won\n";
			continue;
		}
		out << (v[i].mover == 1 ? ", system" : ", environment")
			<< ", priority " << v[i].priority << ":\n";
		for (const auto& e : v[i].edges)
			out << "    --[" << label_text<node>(e.label, name_of)
				<< "]--> " << e.dst << "\n";
	}
}

// Prints the machine @p m of a winning strategy.
template <NodeType node>
void print_machine(const ltl_aba_solution<node>& m, std::ostream& out) {
	const auto [atoms, before] = machine_legend<node>(m,
		[](tref x) { return x; });
	out << "\nStrategy: " << m.aut.num_states << " state(s), initial state "
		<< m.aut.initial_state << "\n";
	for (const auto& [prop, text] : atoms)
		out << "  " << prop << "  :=  " << text << "\n";
	for (const auto& text : before)
		out << "  before step 0: " << text << "\n";
	for (size_t i = 0; i < m.aut.aps.size(); ++i)
		out << (i ? ", " : "  the guards number them: ") << i << " is "
			<< m.aut.aps[i];
	if (!m.aut.aps.empty()) out << "\n";
	for (size_t q = 0; q < m.aut.edges.size(); ++q) {
		out << "  state " << q << ":\n";
		for (const auto& e : m.aut.edges[q])
			out << "    --[" << e.guard_label << "]--> " << e.dst << "\n";
	}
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

/** @internal @copydoc without_dominated_numbers @endinternal */
template <NodeType node>
tref without_dominated_numbers(tref fm) {
	report asked;
	return fixpoint_route_detail::dominated_number<node>::eliminated(fm, asked);
}

/** @internal @copydoc fixpoint_route_verdict_within @endinternal */
template <NodeType node>
result<fixpoint_verdict> fixpoint_route_verdict_within(tref fm, size_t work) {
	result<fixpoint_verdict> r;
	LOG_TRACE << "fixpoint_route_verdict_within/fm: " << LOG_FM(fm);
	namespace fr = fixpoint_route_detail;
	using rest_of_game = std::function<bool(const std::function<bool()>&)>;
	const bool_carrier_scope<node> carrier(fm);
	std::optional<report> undecided;
	// A formula region is asked of the algebra whole, which no count ends, so a game
	// where that can take long is played on codes alone, which a full table ends. Where
	// a value is too wide for a code there is no answer.
	const bool formulas = long_operations<node>(fm).empty();
	// The reduction gives no work, which is no bound, for a game it takes to be
	// quickly played.
	auto won = [&](const fr::game<node>& g, size_t most) {
		return fr::winner_of<node>(g, most ? std::min(most, work) : work,
			false, formulas, undecided);
	};
	auto made = fr::game_of<node>(fm, 0, 0, false, won, false, false,
		[work](const rest_of_game& rest) {
			// asked once in 64 steps of the reduction (fixpoint_reduction)
			size_t asked = 0;
			return !rest([&] { return ++asked > work / 64; });
		});
	fixpoint_verdict v = fixpoint_verdict::not_taken;
	if (!made.has_value()) fr::reject_game<node>(r, "the game of the direct "
		"fixpoint route could not be built", fm, std::move(made).report());
	else if (const auto g = r.merge_take(std::move(made)).value())
		if (const auto wins = won(*g, work)) v = *wins
			? fixpoint_verdict::realizable : fixpoint_verdict::unrealizable;
	if (undecided) fr::reject_game<node>(r, "a game of the direct fixpoint "
		"route could not be decided", fm, std::move(*undecided));
	LOG_DEBUG << "Fixpoint route within " << work << " steps of work: "
		<< (v == fixpoint_verdict::not_taken ? "no verdict"
			: v == fixpoint_verdict::realizable ? "realizable"
			: "unrealizable");
	return r.with_value(v);
}

/** @internal @copydoc fixpoint_route_realizable @endinternal */
template <NodeType node>
result<fixpoint_verdict> fixpoint_route_realizable(tref fm,
	int_t start_time, int_t warm_up, bool output)
{
	result<fixpoint_verdict> r;
	LOG_TRACE << "fixpoint_route_realizable/fm: " << LOG_FM(fm);
	namespace fr = fixpoint_route_detail;
	// a decision around this one keeps them until it has its verdict
	const bool exported = strategy_export_asked()
		&& (output || ltl_strategy_export_depth > 0);
	const bool told = counter_strategy_asked()
		&& (output || ltl_witness_held);
	// a strategy shown is one of the games a run plays
	const bool shown = exported || told;
	const trefs games = fr::games_of<node>(fm, shown);
	const ltl_part_scope parts(games.size() > 1);
	fixpoint_verdict v = fixpoint_verdict::realizable;
	if (games.size() > 1) {
		LOG_DEBUG << "Fixpoint route: " << games.size()
			<< " parts sharing no output, each a game of its own";
		// no game is played when the pipeline decides one of the parts
		if (!fr::every_game_made<node>(games, shown, start_time, warm_up))
			v = fixpoint_verdict::not_taken;
	}
	std::vector<std::string> machines;
	// the conjunction is realizable exactly when every part is, so a lost part
	// decides it, also behind one the route leaves
	const bool played = v == fixpoint_verdict::realizable;
	bool left = !played;
	for (tref part : games) {
		if (!played || v == fixpoint_verdict::unrealizable) break;
		std::shared_ptr<data_game_strategy<node>> strategy;
		{
			const machine_chooses_scope chooses;
			TAU_TRY(v, fr::play<node>(part, start_time, warm_up,
				exported ? &strategy : nullptr, exported));
		}
		// the verdict does not need the machine asked for beside it
		if (exported && v == fixpoint_verdict::not_taken) {
			strategy = nullptr;
			TAU_TRY(v, fr::play<node>(part, start_time, warm_up, nullptr,
				false));
			if (v == fixpoint_verdict::realizable)
				r.warning(fr::strategy_without_machine);
		}
		if (strategy && strategy->view)
			machines.push_back(fr::exported_strategy<node>(
				*strategy->view));
		if (v == fixpoint_verdict::unrealizable && told)
			TAU_TRY_VOID(fr::tell_counter_strategy<node>(part, start_time,
				warm_up));
		left = left || v == fixpoint_verdict::not_taken;
	}
	if (left && v == fixpoint_verdict::realizable)
		v = fixpoint_verdict::not_taken;
	if (v == fixpoint_verdict::realizable)
		fr::export_machines(r.report(), std::move(machines));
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
	namespace fr = fixpoint_route_detail;
	std::optional<fr::game<node>> played;
	TAU_TRY(const fixpoint_verdict v, fr::play<node>(fm,
		0, 0, &strategy, needs_machine, &played));
	if (v == fixpoint_verdict::realizable && played
		&& !played->at_worst.empty())
	{
		std::string inputs;
		for (const auto& name : played->at_worst)
			inputs += (inputs.empty() ? "" : ", ") + name;
		LOG_INFO << "The program does not wait for " << inputs << ": it "
			"acts at every step as the worst value for it asks, since "
			"the game that follows these inputs is large";
	}
	if (v == fixpoint_verdict::unrealizable && counter_strategy_asked())
		TAU_TRY_VOID(fr::tell_counter_strategy<node>(fm, 0, 0));
	if (v == fixpoint_verdict::realizable && strategy_export_asked()) {
		if (strategy->view) fr::export_machines(r.report(),
			{ fr::exported_strategy<node>(*strategy->view) });
		else r.warning(fr::strategy_without_machine);
	}
	LOG_TRACE << "fixpoint_route_strategy/result: "
		<< fixpoint_route_detail::verdict_text(v);
	return r.with_value(v);
}

/** @internal @copydoc fixpoint_route_trace @endinternal */
template <NodeType node>
result<bool> fixpoint_route_trace(tref fm, std::ostream& out) {
	result<bool> r;
	LOG_TRACE << "fixpoint_route_trace/fm: " << LOG_FM(fm);
	namespace fr = fixpoint_route_detail;
	const trefs games = fr::games_of<node>(fm, true);
	const ltl_part_scope parts(games.size() > 1);
	bool traced = games.size() == 1 || fr::every_game_made<node>(games, true);
	std::ostringstream text;
	const machine_chooses_scope chooses;
	for (size_t i = 0; traced && i < games.size(); ++i) {
		if (games.size() > 1)
			text << (i ? "\n" : "") << "Part " << i + 1 << " of "
				<< games.size() << ", which share no output: "
				<< tree<node>::get(games[i]).to_str() << "\n";
		std::optional<fr::game<node>> played;
		std::shared_ptr<data_game_strategy<node>> strategy;
		TAU_TRY(fixpoint_verdict v, fr::play<node>(games[i], 0, 0,
			&strategy, true, &played));
		if (played && v == fixpoint_verdict::not_taken) {
			strategy = nullptr;
			TAU_TRY(v, fr::play<node>(games[i], 0, 0, nullptr, false));
		}
		traced = played && v != fixpoint_verdict::not_taken;
		if (!traced) break;
		fr::print_game<node>(*played, text);
		if (v == fixpoint_verdict::unrealizable)
			text << "\nThe environment wins\n";
		else if (strategy && strategy->view)
			fr::print_machine<node>(*strategy->view, text);
		else text << "\nThe system wins, by a strategy that no finite "
			"machine was found for\n";
	}
	if (traced) out << text.str();
	LOG_TRACE << "fixpoint_route_trace/result: " << LOG_VAL(traced);
	return r.with_value(traced);
}

/** @internal @copydoc fixpoint_route_constants @endinternal */
template <NodeType node>
result<std::optional<tref>> fixpoint_route_constants(tref fm, bool exact) {
	using tau = tree<node>;
	result<std::optional<tref>> r;
	LOG_TRACE << "fixpoint_route_constants/fm: " << LOG_FM(fm);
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
