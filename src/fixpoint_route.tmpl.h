// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <functional>
#include <map>
#include <ranges>
#include <set>
#include <type_traits>
#include <utility>

#include "backends/bdds/data_bdd.h"
#include "engine_streams.h"
#include "fixpoint_reading.h"
#include "fixpoint_reduction.h"
#include "fixpoint_route.h"
#include "independent_parts.h"
#include "output_preferences.h"
#include "print_syntax.h"
#include "run_product.h"
#include "utility/options.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "fixpoint_route"

namespace idni::tau_lang {

namespace fixpoint_route_detail {

// Fold an n-ary connective in written order, both for letters and for
// formulas. The other connectives take their operands in that same order.
inline int number_connective(size_t nt, size_t count, auto& algebra, auto of) {
	using tau = tau_parser;
	if (nt == tau::wff_parenthesis) return of(0);
	if (nt != tau::wff_and && nt != tau::wff_or)
		return connective_value(nt, algebra, of);
	int out = of(0);
	for (size_t i = 1; i < count; ++i)
		out = nt == tau::wff_and ? algebra.conj(out, of(i))
			: algebra.disj(out, of(i));
	return out;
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
	// a letter as a connective of letters written smaller, or as `f`; `f`
	// is built when it is asked for. One with the clock has no formula, and
	// is written with it only while no other spelling is known.
	struct spelling {
		tau_parser::nonterminal k{};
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
	const char* order_ = nullptr; // order_taken()
	std::map<std::pair<int, bool>, int> clocked_;
	subtree_map<node, int> ids_;
	subtree_map<node, int> bits_; // the letter saying a two-valued read is 1
	trefs read_;

	static data_bdd::id id(int l) { return static_cast<data_bdd::id>(l); }
	int spell(data_bdd::id n, const spelling& s) {
		if (functions_.full) return 0;
		const int l = static_cast<int>(n);
		if (n >= spelled_.size()) spelled_.resize(size_t{ n } + 1);
		if (std::pair(s.clock, s.size)
			< std::pair(spelled_[l].clock, spelled_[l].size))
				spelled_[l] = s;
		return l;
	}
	int spell(data_bdd::id n, tau_parser::nonterminal k, int a, int b = 0) {
		constexpr size_t most = SIZE_MAX / 4;
		return spell(n, { k, a, b, std::min(most, spelled_[a].size
			+ (k == tau::wff_neg ? 0 : spelled_[b].size) + 1),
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
	static uint32_t place(tref f, subtree_map<node, uint32_t>& places,
		auto fresh, bool remember_alias = false)
	{
		const tref k = at_its_latest(f);
		if (auto it = places.find(k); it != places.end()) return it->second;
		auto no = places.find(at_its_latest(tau::build_wff_neg(f)));
		if (no != places.end() && !remember_alias) return no->second;
		return places.emplace(k, no != places.end() ? no->second : fresh())
			.first->second;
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
		// The two equations on a bit are opposite letters, also when a
		// rule uses one spelling and a goal uses the other. Only a bare
		// read has its declared width independently of widening.
		tref bit = nullptr;
		bool one = false, equal, flip;
		if (const auto sides = code_equality<node>(f, equal, flip))
			for (size_t i = 0; i < 2; ++i) {
				const tref v = (*sides)[i].var;
				const int b = (*sides)[1 - i].constant;
				if (!v || b < 0) continue;
				const size_t type = find_ba_type<node>(v);
				if (!type || !(pack_type_is_two_element<node>(type)
					|| pack_modular_width<node>(type) == 1)) continue;
				bit = v, one = (b == 1) == equal;
				if (auto it = bits_.find(bit); it != bits_.end())
					return one ? it->second : neg(it->second);
				break;
			}
		const uint32_t v = new_variable(place(f, places_,
			[&] { return new_place(); }, true));
		const int l = spell(functions_.var(v),
			{ .size = 1, .f = f, .clock = false });
		if (functions_.full) return 0;
		const int opposite = spell(functions_.var(v, false),
			{ .size = 1, .f = no, .clock = false });
		if (bit && !functions_.full) bits_.emplace(bit, one ? l : opposite);
		read_.push_back(f);
		return l;
	}
	int number_new(tref f) {
		const auto& t = tau::get(f)[0];
		auto x = [&](size_t i) { return number(t.child(i)); };
		if (t.is(tau::wff_parenthesis) || is_connective(t.value.nt))
			return number_connective(t.value.nt, t.children_size(), *this, x);
		if (over_time_ && over_formulas(t))
			return number_connective(tau::wff_or, t.children_size(), *this, x);
		return atom(f);
	}
	// Numbers @p fs, a predicate with its copies and the time constraints met before
	// each, in one place. With a place of its own each constraint of
	// `([t = 0] -> o1[t] = o2[5]) && ([t = 1] -> o1[t] = o2[6]) && ...` would stand
	// before or after all these copies, and the table would double with each.
	void number_together(const trefs& fs) {
		const uint32_t at = new_place();
		for (tref f : fs) places_.try_emplace(at_its_latest(f), at), number(f);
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
		for (uint32_t v : order) l.number_together(read[v]);
		int all = 1;
		for (tref f : fms) if (all = l.conj(all, l.number(f)); l.functions_.full)
			return SIZE_MAX - l.numbered_;
		return l.size();
	}
	// The most nodes of a trial.
	static constexpr size_t most_tried = size_t{ 1 } << 18;
	// Gives the predicates of @p fms the first places, in the one of three orders that has
	// the smallest table: as a formula has them, with those that one part of it reads close
	// to each other (close_order), and so with those that most parts read before all others.
	// As it is written,
	// `(o4 <-> o1 || o2 || o3) && (o1 <-> a1) && (o2 <-> a2) && (o3 <-> a3)`
	// remembers all the outputs before it reads the first a. But with the a that every
	// case of `i = 1 ? (a && b1) : i = 2 ? (a && b2) : ...` reads moved to the middle of
	// the cases, it remembers each case before that. A time constraint draws nothing to
	// itself, since any number of parts can read `[t > 0]`: it stands with the predicate
	// met after it. Before all of them it would not do: `([t = 0] -> a) && ([t = 1] -> b)
	// && ...` remembers every constraint before it reads the first predicate. The inputs
	// that choose an entry of a table have no place close to all the entries, which read
	// them all: they stand before them. The outputs in `(o1 <-> a1) && ... && (p ->
	// o1 || o2 || ...) && (q -> o1 || o2 || ...) && ...` do not: all of them would be
	// remembered before the first a.
	void number_close(const trefs& fms) {
		// the predicates of each place, the places as they are met, and the constraints
		// met since the last predicate
		std::vector<trefs> read;
		trefs waiting;
		subtree_map<node, uint32_t> place_of;
		std::vector<std::vector<uint32_t>> parts;
		subtree_map<node, std::set<uint32_t>> known;
		auto of = [&](auto&& self, tref f) -> const std::set<uint32_t>& {
			if (auto it = known.find(f); it != known.end()) return it->second;
			std::set<uint32_t> all;
			const auto& t = tau::get(f)[0];
			const auto operands = t.get_children();
			if (operands.empty()) {}
			else if (t.is(tau::constraint)) waiting.push_back(f);
			else if (!std::ranges::all_of(operands, is<node, tau::wff>)) {
				const auto i = place(f, place_of, [&] {
					read.emplace_back();
					return static_cast<uint32_t>(read.size() - 1);
				});
				all.insert(i);
				trefs& here = read[i];
				waiting.push_back(f);
				here.insert(here.end(), waiting.begin(), waiting.end());
				waiting.clear();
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
		if (!waiting.empty()) read.push_back(std::move(waiting));
		const auto n = static_cast<uint32_t>(read.size());
		// the orders to try, each with its counter
		std::vector<std::pair<std::vector<uint32_t>, const char*>> orders;
		orders.emplace_back(std::vector<uint32_t>(n), "ltl_order_as_read");
		std::iota(orders[0].first.begin(), orders[0].first.end(), 0u);
		auto also = [&](std::vector<uint32_t> order, const char* counter) {
			if (std::ranges::none_of(orders, [&](const auto& x) { return x.first == order; }))
				orders.emplace_back(std::move(order), counter); };
		also(close_order(n, parts), "ltl_order_by_parts");
		std::vector<size_t> readers(n);
		for (const auto& p : parts) for (uint32_t v : p) ++readers[v];
		auto read_by_most = [&, all = parts.size()](uint32_t v) {
			return 2 * readers[v] > all; };
		for (auto& p : parts) std::erase_if(p, read_by_most);
		std::erase_if(parts, [](const auto& p) { return p.empty(); });
		auto rest_close = close_order(n, parts);
		std::ranges::stable_partition(rest_close, read_by_most);
		also(std::move(rest_close), "ltl_order_shared_first");
		// They take turns with more and more room, so the trials cost a small
		// multiple of the smallest table.
		size_t best = 0;
		if (orders.size() > 1) for (size_t most = 1 << 10; ; most *= 4) {
			size_t least = SIZE_MAX;
			best = 0;
			for (size_t i = 0; i < orders.size(); ++i)
				if (const size_t nodes = nodes_of(fms, read, orders[i].first, from_, most);
					nodes < least) least = nodes, best = i;
			if (least > most && most < most_tried) continue;
			order_ = orders[best].second;
			break;
		}
		for (uint32_t v : orders[best].first) number_together(read[v]);
	}
public:
	// The letters of the reduction of @p fms, whose steps count from @p from.
	letters(int_t from, const trefs& fms) : from_(from) { number_close(fms); }

	// The counter of the order that number_close took, nullptr where there was but one.
	const char* order_taken() const { return order_; }

	// the predicates in the order they were met
	const trefs& read() const { return read_; }

	int number(tref f) {
		if (tau::get(f).equals_F()) return 0;
		if (tau::get(f).equals_T()) return 1;
		if (auto it = ids_.find(f); it != ids_.end()) return it->second;
		if (functions_.full) return 0;
		const int l = number_new(f);
		if (functions_.full) return 0;
		ids_.emplace(f, l);
		++numbered_;
		return l;
	}
	tref formula(int l) {
		if (spelled_[l].f) return spelled_[l].f;
		const spelling s = spelled_[l];
		struct written : formula_algebra<node> {
			static tref neg(tref x) { return tau::build_wff_neg(x); }
			static tref iff(tref x, tref y) { return tau::build_wff_equiv(x, y); }
		};
		const tref f = connective_value(s.k, written{},
			[&](size_t i) { return formula(i ? s.b : s.a); });
		return spelled_[l].f = f;
	}

	int neg(int a) {
		return spell(functions_.neg(id(a)), tau::wff_neg, a);
	}
	int conj(int a, int b) {
		return spell(functions_.conj(id(a), id(b)), tau::wff_and, a, b);
	}
	int disj(int a, int b) {
		return spell(functions_.disj(id(a), id(b)), tau::wff_or, a, b);
	}
	int iff(int a, int b) {
		return spell(functions_.iff(id(a), id(b)), tau::wff_equiv, a, b);
	}
	int changes(int l, std::set<int>& at, bool fixed) {
		tref f = formula(l);
		int steady = fixed ? 1 : body_max_lookback<node>(f);
		for (tref v : tau::get(f).select_top(is_child<node, tau::io_var>))
			if (is_io_initial<node>(v)) {
				const int t = get_io_time_point<node>(v) - from_;
				at.insert({ t, t + 1 });
				steady = std::max(steady, t + 1);
			}
		for (tref c : tau::get(f).select_all(is<node, tau::constraint>))
			for (int_t s : constraint_changes<node>(c)) {
				at.insert(s - from_);
				if (!fixed) steady = std::max(steady, s - from_);
			}
		return steady;
	}
	int clock() {
		if (clock_ >= 0) return clock_;
		const int l = spell(functions_.var(new_variable(new_place())),
			{ .size = 1, .clock = true });
		return functions_.full ? l : clock_ = l;
	}
	int clocked(int l, bool last) {
		if (l == clock_) return last;
		if (!spelled_[l].clock) return l;
		if (auto it = clocked_.find({ l, last }); it != clocked_.end())
			return it->second;
		const spelling s = spelled_[l];
		const int x = connective_value(s.k, *this,
			[&](size_t i) { return clocked(i ? s.b : s.a, last); });
		return functions_.full ? x : clocked_[{ l, last }] = x;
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
	// One step back and no more: a deeper game would ask the run for older
	// samples, and without them its loss would not refute a revision.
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
	void grow_at_most(size_t n) {
		functions_.grow_at_most(std::min(n, functions_.room())); }
	bool full() const { return functions_.full; }
	void grow_freely() { functions_.grow_freely(), functions_.full = false; }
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

	reading_op op(tref n) const { return kind(tau::get(bare(n))[0].value.nt); }
	static reading_op kind(size_t nt) {
		switch (nt) {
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
	bool moves(tref n) const {
		return std::ranges::any_of(tau::get(n).select_top(
			is_child<tau_node, tau::io_var>), [](tref v) {
				return !is_io_initial<tau_node>(v); });
	}
	int ahead(tref n) const { return max_forward_offset<tau_node>(n); }
	tref later(tref n, int d) const {
		return delay_part<tau_node>(n, d);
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

// For a question without time, one step for each stretch between two changes.
template <NodeType node>
std::set<int64_t> constraint_steps(const auto& formulas) {
	using tau = tree<node>;
	std::set<int64_t> steps{ 0 };
	for (tref f : formulas) for (tref c : tau::get(f).select_top(
		is<node, tau::constraint>)) {
		poll_limits();
		const auto at = constraint_changes<node>(c);
		steps.insert(at.begin(), at.end());
	}
	return steps;
}

// The step from which on the time constraint @p c holds, when it holds from
// some step after the first one on and at none before.
template <NodeType node>
std::optional<int_t> holds_from(tref c) {
	const auto at = constraint_changes<node>(c);
	return at.size() == 1 && ctn_holds_at<node>(c, at[0])
		? std::optional<int_t>(at[0]) : std::nullopt;
}

// @p fm over finite traces, ready to be read (fixpoint_reading.h): `the trace
// reaches step k`, which the guards of a fixed read say as F([t >= k]), is the
// hidden stream at that step.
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
	return m.empty() ? fm : rewriter::replace<node>(fm, m);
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
	const int_t prefix_; // steps played before an infinite clause starts
	// fixed steps so near to each other are read by one letter, even where
	// nothing looks back so far. The number is measured, no law, and further
	// ones were not tried: for eight rules, each about two steps that lie
	// eight apart, one letter for each rule took 1280 units of work, and
	// comparison by comparison 149000
	static constexpr int_t near_steps = 8;
	subtree_map<node, int> done_;
	const bool hooks_ = tau::use_hooks;

	int lower_new(tref n) {
		const bool temporal = zero_has_temporal<node>(n);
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
		const auto k = written_formulas<node>::kind(t.value.nt);
		if (k == reading_op::literal && !t.is(tau::wff_parenthesis))
			return temporal ? -1 : over_fixed
				? f_.fixed(l_.number(n)) : f_.letter(l_.number(n));
		// Lower every child before joining any two: the numbers set the
		// order of the game, including for reverse implication and xor.
		std::vector<int> x;
		x.reserve(t.children_size());
		for (tref c : t.get_children()) {
			x.push_back((*this)(c));
			if (x.back() < 0) return -1;
		}
		switch (k) {
		case reading_op::always: return f_.always(x[0]);
		case reading_op::sometimes: return f_.sometimes(x[0]);
		case reading_op::until: return f_.until(x[0], x[1]);
		case reading_op::weak_until: return f_.weak_until(x[0], x[1]);
		case reading_op::release: return f_.release(x[0], x[1]);
		case reading_op::since: return x.size() == 1
			? f_.since(f_.letter(1), x[0]) : f_.since(x[0], x[1]);
		case reading_op::trigger: return x.size() == 1
			? f_.trigger(f_.letter(0), x[0]) : f_.trigger(x[0], x[1]);
		default: return number_connective(t.value.nt, x.size(), f_,
			[&](size_t i) { return x[i]; });
		}
	}
public:
	using clause_expr = fixpoint_reduction<letters<node>>::clause_expr;
	/// The comparisons of @p played stand for what they are given there; the
	/// formulas read back @p lookback steps at most.
	lowering(letters<node>& l, fixpoint_reduction<letters<node>>& f,
		const subtree_map<node, tref>& played, int_t lookback, int_t prefix = 0)
		: l_(l), f_(f), played_(played), lookback_(lookback), prefix_(prefix) {}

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
				c.start) : f_.clause(x, c.start + prefix_) };
	}

	// The clauses of @p n.
	std::optional<clause_expr> clauses(tref n, reading& read) {
		using kind = clause_expr::kind;
		const auto& t = tau::get(n);
		if (t.child_is(tau::wff_parenthesis))
			return clauses(t[0].first(), read);
		if (t.child_is(tau::wff_and) || t.child_is(tau::wff_or)) {
			clause_expr out{ t.child_is(tau::wff_and) ? kind::all
				: kind::any };
			for (tref c : t[0].get_children()) {
				auto x = clauses(c, read);
				if (!x) return std::nullopt;
				out.of.push_back(std::move(*x));
			}
			return out;
		}
		return clause(read.asked(n), n);
	}
};

template <NodeType node>
struct game {
	data_arena<node> arena;
	std::vector<std::pair<tref, std::string>> atoms;
	// the inputs it takes to have the value that is the worst for the
	// system at every step (values_played)
	std::set<std::string> at_worst = {};
	const char* order = nullptr; // letters::order_taken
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
	// what sets each bit: the streams, through other bits too, those it
	// reads itself, and the bits it reads
	struct set_by { std::set<std::string> through, own, bits; };
	std::map<std::string, set_by> waiting;
	for (const auto& [i, set] : bits) {
		const std::string bit = *atom_io_var_names<node>(l.bit(i, 0)).begin();
		for (const auto& name : atom_io_var_names<node>(l.formula(set)))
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
		for (const auto& name : atom_io_var_names<node>(f))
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

// The atoms are widened while the streams stand in them, as the normalizer
// widens them for the pipeline: an equation with one bare stream side stores
// its other side cut to the width of the stream, and the game puts values in
// the place of the streams.
template <NodeType node>
result<tref> widened(tref fm) {
	if (!pack_widening_active<node>()) return result<tref>{}.with_value(fm);
	return pack_widen_arithmetic<node>(fuse_constants<node>(fm));
}

// The operands of a formula operator, with the direction in which the
// whole formula changes with each one. A quantifier also has a binder.
template <NodeType node>
bool each_operand(const tree<node>& t, int way, auto visit) {
	using tau = tree<node>;
	if (!is_connective(t.value.nt) && !is_temporal_quantifier<node>(t.get())
		&& !is<node>(t.get(), { tau::wff_parenthesis, tau::wff_once,
			tau::wff_historically, tau::wff_all, tau::wff_ex })) return false;
	for (size_t i = 0; i < t.children_size(); ++i)
		visit(t.child(i), way * operand_way(t.value.nt, i));
	return true;
}

// Conjuncts as written. The one-step strategy takes the last rule first.
template <NodeType node, bool Reverse = false>
bool each_conjunct(tref fm, auto visit) {
	using tau = tree<node>;
	trefs todo{ fm };
	while (!todo.empty()) {
		const tref n = todo.back();
		todo.pop_back();
		const auto& t = tau::get(n);
		if (t.child_is(tau::wff_parenthesis)) todo.push_back(t[0].first());
		else if (t.child_is(tau::wff_and)) {
			const auto cs = t[0].get_children();
			if constexpr (Reverse) todo.insert(todo.end(), cs.begin(), cs.end());
			else todo.insert(todo.end(), cs.rbegin(), cs.rend());
		} else if (!visit(n)) return false;
	}
	return true;
}

// Join the bodies of plain always statements. A one-step game requires
// every conjunct to be such a rule, with one spelling for every read.
template <NodeType node, bool OneStep>
tref always_together(tref fm) {
	using tau = tree<node>;
	trefs bodies, rest;
	if (!each_conjunct<node, OneStep>(fm, [&](tref c) {
		const auto& t = tau::get(c);
		if (t.child_is(tau::wff_always) && !zero_has_temporal<node>(t[0].first()))
			bodies.push_back(OneStep ? shift_io_vars<node>(t[0].first(), 0)
				: t[0].first());
		else if (OneStep) return false;
		else rest.push_back(c);
		return true;
	})) return nullptr;
	if constexpr (OneStep) return tau::build_wff_and(bodies);
	if (!bodies.empty())
		rest.push_back(tau::build_wff_always(tau::build_wff_and(bodies)));
	return tau::build_wff_and(rest);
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
		poll_limits();
		if (mixed_ || !reads_it(n)) return n;
		if (auto it = done_.find({ n, grows }); it != done_.end())
			return it->second;
		tref out = n;
		if (!zero_has_temporal<node>(n)) out = by(n, grows);
		else {
			const auto& t = tau::get(n)[0];
			trefs of;
			// Equivalence, xor and the test of a conditional have both signs.
			if (!operand_way(t.value.nt, 0) || !each_operand<node>(t,
				grows ? 1 : -1, [&](tref c, int way) {
					of.push_back(tau::get(c).is(tau::wff)
						? each_part(c, way > 0, by) : c);
				})) return mixed_ = true, n;
			out = tau::get(tau::wff, tau::get(t.value, of));
		}
		return done_[{ n, grows }] = out;
	}
	explicit dominated_number(tref var) : var_(var) {}

	// `ex var scope` without the number; nullptr where no value stands for it
	template <typename R>
	tref without(tref scope, R& r) {
		scope = always_together<node, false>(scope);
		// what it asks of the number alone holds for m, and need not be
		// done for a number it does not hold for
		trefs own;
		each_conjunct<node>(scope, [&](tref c) {
			if (reads_it(c) && !zero_has_temporal<node>(c) && !tau::get(c).find_top(
				[](tref x) { return is_child<node, tau::io_var>(x)
					|| tau::get(x).is(tau::constraint); })) own.push_back(c);
			return true;
		});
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
		for (const auto& [p, grows] : parts)
		for (int64_t t : constraint_steps<node>(std::array{ p })) {
			const tref n = constraints_at<node>(p, static_cast<int_t>(t));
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
		const tref allowed = tau::build_wff_and(own);
		tref question = tau::build_wff_ex(m, tau::build_wff_and(
			of_m(allowed), tau::build_wff_all(var_,
				tau::build_wff_imply(allowed, tau::build_wff_and(does_all)))));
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
		if (!tau::get(fm).find_top(is_quantifier_over_time<node>)
			|| has_weak_read<node>(fm)
			|| tau::get(fm).find_top([](tref n) {
				return tau::get(n).is(tau::ref)
					|| tau::get(n).is(tau::capture); })) return fm;
		// A dense-order endpoint that this question cannot bind.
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
	size_t type; // of the stream that says where a finite trace ends
};

// @p fm as a game reads it, asked from @p start_time; `fm` is nullptr when the
// route does not take it, and @p why then says why, if there is anything to say.
// The caller holds the scopes of the decision: infinite traces and the carrier.
template <NodeType node>
result<readable_formula> readable(tref fm, int_t start_time, bool finite,
	const char*& why)
{
	using tau = tree<node>;
	result<readable_formula> r;
	auto left = [&](const char* reason) {
		why = reason;
		return std::move(r).with_value({ nullptr, 0 });
	};
	TAU_TRY(auto binders, temporal_binders<node>::prepare(fm,
		start_time == 0 && !finite));
	fm = binders.fm;
	// There is no implicit always: a formula whose only temporal operators
	// are past ones is played as written, and holds at its start.
	if (!zero_has_temporal<node>(fm)) {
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
	if (start_time > 0 && !ltl_past_from_start_time
		&& has_past_operators<node>(fm))
			return left("a past operator over the steps before the start");
	if (ltl_past_over_future_rewrite && !finite)
		fm = rewrite_past_over_future<node>(fm,
			start_time > 0 || !ltl_played_from_later_step);
	// The steps after the last fixed one that still look back at it.
	const int_t back = body_max_lookback<node>(fm);
	if (const int64_t last = last_fixed_step<node>(fm); last >= 0
		&& last + back >= std::numeric_limits<int_t>::max())
				return left("a step past the last one Tau represents");
	// The values of a window as deep as the deepest lookback are all new
	// after as many steps, and stand still at the earliest after as many more.
	if (back > (std::numeric_limits<int_t>::max() - 2) / 2)
			return left("a window past the last step Tau represents");
	return r.with_value({ fm, type });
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
		if (!each_operand<node>(t[0], way, [&](tref c, int sign) {
			if (tau::get(c).is(tau::wff)) self(self, c, sign);
		})) leaf(n, way);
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

using rest_of_game = std::function<bool(const std::function<bool()>&)>;

// The game of @p fm as asked from @p start_time, when the route takes it. Over finite
// traces the game has the hidden stream that says where the trace ends. With
// @p step_vertices each step of a stretch that reads alike is a vertex of its
// own, as a machine needs it. With @p won, which says who wins a game, a game
// that takes long to make is left for one with the same winner, where every
// winning strategy wins @p fm too; such a one is asked for sooner when no
// @p program is to be read off, and before those the game that remembers what
// is asked in bits, which is played with at most the work given. With
// @p asks_only the game is empty: there is one. If the first work does not
// make the game, @p beside can decide a finite trace or stop a bounded
// reduction (fixpoint_route_verdict_within). In either case it returns true
// and there is no game.
template <NodeType node>
result<std::optional<game<node>>> game_of(tref fm, int_t start_time,
	bool step_vertices = false,
	const std::function<std::optional<bool>(const game<node>&, size_t)>&
		won = {},
	bool asks_only = false, bool program = false,
	const std::function<bool(const rest_of_game&)>& beside = {})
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
	if (finite && start_time > 0)
		return left("a finite trace asked from a later step");
	TAU_TRY(fm, widened<node>(fm));
	const infinite_traces_scope infinite;
	const bool_carrier_scope<node> carrier(fm);
	const char* why = nullptr;
	TAU_TRY(auto ready, readable<node>(fm, start_time, finite, why));
	if (!ready.fm) return left(why);
	fm = ready.fm;
	const size_t type = ready.type;
	// A revision counts from zero too. Its earlier inputs cannot be
	// replaced by the worst inputs for the program.
	const bool from_start = won && start_time == 0
		&& !data_game_start_scope<node>::given()
		&& !has_program_set_stream<node>(fm);
	const auto played = from_start && !program
		? values_played<node>(fm, true, finite, r)
		: subtree_map<node, tref>{};
	// The second round reads the fixed steps compared with a moving one
	// through held copies.
	for (bool held : { false, true }) {
		if ((why = unplayable<node>(fm, start_time, finite)))
			return left(why);
		// Revision can ask about the running rule before supplying the
		// played window. Let its relative reads see one possible play of
		// that window. The clauses still start at the requested step.
		// A game with the actual window must use that window as given.
		const int_t prefix = start_time && !program && !data_game_start_scope<node>::given()
			? std::min(start_time, body_max_lookback<node>(fm)) : 0;
		letters<node> l(start_time - prefix, { fm });
		using reduction = fixpoint_reduction<letters<node>>;
		reduction f(l, 64, program ? reduction::program_work
			: ltl_route_verdict_work ? ltl_route_verdict_work
			: reduction::verdict_work);
		// The second round holds what more steps ask of a fixed one. The 8 is a
		// choice: 12 steps are quick here, 16 are not.
		if (!held) f.most_waiting = 8;
		const int_t lookback = get_deepest_lookback<node>(fm);
		lowering<node> lower(l, f, played, lookback, prefix);
		auto clauses_of = [&](lowering<node>& lower) {
			written_formulas<node> formulas(start_time, type);
			typename lowering<node>::reading read(formulas, finite);
			auto clauses = lower.clauses(fm, read);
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
		// A machine would have a state for each value of the hidden bits.
		// A revision needs the formula's own depth to play a winning
		// strategy. Where its own game is not made in a second round
		// either, a loss in the game with bits refutes it.
		const bool ask_bits = !program || !step_vertices;
		const bool play_bits = ask_bits && (!program || !ltl_revision_planned);
		bool answered = false;
		auto a = !won ? f.game(*clauses) : f.game(*clauses,
			[&](const reduced_arena& x) {
				return won(game_on_formulas<node>(x, l), 0); }, game_of_worst,
			play_bits ? reduction::small_game : reduction::no_limit,
			[&](const reduced_arena& x, size_t work) -> std::optional<bool> {
				if (!ask_bits || (!play_bits && work <= reduction::program_work))
					return std::nullopt;
				const auto wins = won(game_on_formulas<node>(x, l), work);
				if (!play_bits && wins == true) return std::nullopt;
				return wins;
			},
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
			g.order = (by_worst ? *worst_l : l).order_taken();
			if (!asks_only)
				TAU_LOG_METHOD << "Fixpoint route data game: " << f.steps()
					<< " first steps, " << f.flags() << " flags ("
					<< f.following_flags() << " where no rule applies), "
					<< g.arena.v.size() << " vertices, " << g.atoms.size()
					<< " atoms";
			return r.with_value(std::move(g));
		}
		if (held) return left(f.refused());
		// A comparison that waits for a fixed step is read later, with its
		// statement. So a later start is written into the statement: else it
		// would be asked at the steps before the start too.
		if (start_time > 0) {
			subtree_map<node, tref> later;
			for (tref s : tau::get(fm).select_top(
				is_child_temporal_quantifier<node>))
					if (tref x = statement_from<node>(s, start_time,
						std::identity{})) later.emplace(s, x);
			fm = rewriter::replace<node>(fm, later);
		}
		// over a finite trace a held copy is read ahead as the comparison is
		const bool reading = std::exchange(ltl_finite_decision, finite);
		auto copies = hold_fixed_steps_beside_relative<node>(fm);
		ltl_finite_decision = reading;
		TAU_TRY(fm, std::move(copies));
	}
	return r.with_value(std::nullopt);
}

// Whether the closed question takes the reads of @p fm: outputs at a step t-k or at a
// fixed step from 0 on, never ahead, at least one read, and with @p inputs inputs too.
// With @p one_step, whether a game of one step takes them: outputs and inputs at the
// current step only. Both refuse past operators, weak reads, definition calls,
// uninterpreted constants, specification-typed values, reads of no direction and hidden
// streams; a game of one step also refuses captures and time constraints.
template <NodeType node>
bool plain_reads(tref fm, bool one_step, bool inputs = false) {
	using tau = tree<node>;
	const auto& t = tau::get(fm);
	if (has_past_operators<node>(fm) || has_weak_read<node>(fm)
		|| t.find_top([&](tref n) {
			const auto& x = tau::get(n);
			return x.is(tau::ref) || is_uconst<node>(n)
				|| (one_step && (x.is(tau::capture) || x.is(tau::constraint)))
				|| ((x.is_ba_constant() || x.is(tau::variable))
					&& is_spec_type<node>(x.get_ba_type())); })) return false;
	const trefs reads = t.select_top(is_child<node, tau::io_var>);
	for (tref v : reads) {
		const std::string name = get_var_name<node>(v);
		if (io_var_direction<node>(tau::trim(v)) == 0
			|| is_ltl_guard_stream(name) || is_program_set_stream(name))
				return false;
		if (one_step) {
			if (is_io_initial<node>(v) || forward_offset<node>(v) > 0
				|| get_io_var_shift<node>(v) != 0) return false;
		} else if ((!inputs && is_input_stream<node>(v)) || (is_io_initial<node>(v)
			? get_io_time_point<node>(v) < 0 : forward_offset<node>(v) > 0))
				return false;
	}
	return one_step || !reads.empty();
}

// Bind the free reads of a step. An input, when present, is chosen first.
// Numbers quantified outside a window remain free here.
template <NodeType node>
tref close_step(tref n, bool inputs = false) {
	using tau = tree<node>;
	trefs ins, outs;
	for (tref v : tau::get(n).get_free_vars())
		if (tau::get(v).child_is(tau::io_var))
			(inputs && is_input_stream<node>(v) ? ins : outs).push_back(v);
	if (!outs.empty()) n = tau::build_wff_ex_many(outs, n);
	return ins.empty() ? n : tau::build_wff_all_many(ins, n);
}

// The conjuncts of @p fm without the quantifiers `ex` around an `always`: a value
// chosen for all steps is chosen in front of all parts. Two binders beside each
// other may have one id: the variable gets a new one, above @p ids, or the other
// would bind it in a part asked there.
template <NodeType node>
tref chosen_in_front(tref fm, trefs& chosen, int_t& ids) {
	using tau = tree<node>;
	const size_t before = chosen.size();
	trefs of;
	each_conjunct<node>(fm, [&](tref c) {
		const auto& t = tau::get(c);
		if (t.child_is(tau::wff_ex)
			&& t.find_top(is_child<node, tau::wff_always>))
		{
			const tref var = t[0].first();
			chosen.push_back(tau::build_variable(std::to_string(++ids),
				tau::get(var).get_ba_type()));
			const subtree_map<node, tref> m{ { var, chosen.back() } };
			auto shadows = [&var](tref x) {
				return is_logical_or_functional_quant<node>(x)
					&& tau::subtree_equals(tau::trim(x), var); };
			c = chosen_in_front<node>(rewriter::replace_until<node,
				decltype(shadows)>(t[0].second(), m, shadows), chosen, ids);
		}
		of.push_back(c);
		return true;
	});
	return chosen.size() == before ? fm : tau::build_wff_and(of);
}

// The question without time that a formula is where no `always` carries a value
// from one step to the next.
//
// The condition, on the formula in negation normal form with its quantifiers
// moved in where they commute. The system chooses all it reads, from step 0 on
// (plain_reads), nothing is read ahead and no point has a named endpoint. It is
// a disjunction of such formulas, or `ex x` over one, or a conjunction of
// - rules: `always` over conjuncts that each read one step `t-k`, or none;
// - statements over fixed steps, also below an `always`, asked at late steps;
// - combinations by `&&`, `||`, `ex x` and `all x` of conditions on numbers
//   alone and of `sometimes` that hold no temporal operator, read no fixed step
//   and have time constraints, if any, that hold late, and `always` over these;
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
// - what can hold at one late step can hold again and again, for each of the
//   countably many values in turn: `always sometimes A` asks what `sometimes A`
//   does. `sometimes always A` is a rule from some step on, and none of these;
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
	int_t late_ = 0; // a step after every change of a time constraint

	static trefs reads(tref n) {
		return tau::get(n).select_top(is_child<node, tau::io_var>);
	}
	static bool timed(tref n) {
		return tau::get(n).find_top(is<node, tau::constraint>) != nullptr;
	}
	struct positions { std::set<int_t> back; bool fixed = false; };
	static positions steps_of(tref n) {
		positions at;
		for (tref v : reads(n))
			if (is_io_initial<node>(v)) at.fixed = true;
			else at.back.insert(get_io_var_shift<node>(v));
		return at;
	}
	static tref some(const trefs& of) {
		return close_step<node>(tau::build_wff_and(of));
	}
	// What the rules say of step @p step, in the reads of the current step.
	trefs rules_at(int_t step) const {
		trefs of;
		for (tref x : rules_) of.push_back(constraints_at<node>(x, step));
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
		if (t.child_is(tau::constraint))
			return yes == ctn_holds_at<node>(t.first(), late_);
		if (t.child_is(tau::wff_neg))
			return weakest_late(t[0].first(), !yes);
		for (size_t nt : { size_t{ tau::wff_and }, size_t{ tau::wff_or },
			size_t{ tau::wff_sometimes }, size_t{ tau::wff_parenthesis } })
			if (t.child_is(nt))
				return std::ranges::all_of(t[0].get_children(),
					[&](tref c) { return weakest_late(c, yes); });
		return false;
	}
	// Disjunctions and existential choices can be asked one part at a
	// time. Once the rules are known, so can conjunctions and universal
	// choices of events, each with its own window. nullptr for a part that
	// is no such question.
	static tref question(tref n, bool events, auto ask, auto part) {
		const auto& t = tau::get(n);
		if (events && !zero_has_temporal<node>(n))
			return reads(n).empty() && !timed(n) ? n : nullptr;
		if (t.child_is(tau::wff_parenthesis)) return ask(t[0].first());
		if (t.child_is(tau::wff_or) || (events && t.child_is(tau::wff_and))) {
			trefs of;
			for (tref c : t[0].get_children()) {
				of.push_back(ask(c));
				if (!of.back()) return nullptr;
			}
			return t.child_is(tau::wff_and) ? tau::build_wff_and(of)
				: tau::build_wff_or(of);
		}
		if ((t.child_is(tau::wff_ex) && (events || zero_has_temporal<node>(n)))
			|| (events && t.child_is(tau::wff_all))) {
			const tref body = ask(t[0].second());
			if (!body) return nullptr;
			return t.child_is(tau::wff_ex) ? tau::build_wff_ex(t[0].first(), body)
				: tau::build_wff_all(t[0].first(), body);
		}
		return part();
	}
	tref somewhere(tref n, const trefs& late) const {
		return question(n, true, [&](tref c) { return somewhere(c, late); },
			[&] { return event_window(n, late); });
	}
	tref event_window(tref n, const trefs& late) const {
		const auto& t = tau::get(n);
		if (t.child_is(tau::wff_always)) return somewhere(t[0].first(), late);
		if (!t.child_is(tau::wff_sometimes)) return nullptr;
		tref asked = t[0].first();
		while (tau::get(asked).child_is(tau::wff_parenthesis))
			asked = tau::get(asked)[0].first();
		if (!weakest_late(asked)) return nullptr;
		asked = constraints_at<node>(asked, late_);
		// This fragment allows a witness arbitrarily late. Here we can ask for
		// `sometimes A`. On a given trace the two formulas can disagree.
		if (zero_has_temporal<node>(asked)) return somewhere(asked, late);
		const auto [lags, fixed] = steps_of(asked);
		if (fixed) return nullptr;
		trefs window{ asked };
		for (int_t back : lags) for (tref x : late)
			window.push_back(shift_io_vars<node>(x, -back));
		return some(window);
	}
	// The conjunct @p c of a statement; false where it carries a value on.
	bool says(tref c, bool always) {
		const auto [back, fixed] = steps_of(c);
		if (fixed || !always) {
			// the same at every step
			if (!back.empty() || timed(c)) return false;
			fixed_.push_back(c);
			return true;
		}
		if (back.size() > 1) return false;
		const int_t at = back.empty() ? 0 : *back.begin();
		// counted from the step it reads, which is none before step 0
		if (!holds_before<node>(c, at)) return false;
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
		if (t.child_is(tau::wff_parenthesis) || t.child_is(tau::wff_and))
			return each_conjunct<node>(n, [&](tref c) { return sort(c); });
		const bool always = t.child_is(tau::wff_always);
		if (always || !zero_has_temporal<node>(n)) {
			const tref body = always ? t[0].first() : n;
			if (zero_has_temporal<node>(body))
				return each_conjunct<node>(body, [&](tref c) {
					const tref each = tau::build_wff_always(c);
					if (!zero_has_temporal<node>(c)) return sort(each);
					sometimes_.push_back(each);
					return true;
				});
			// a time constraint alone is asked at the first step
			if (!always && timed(body)) return false;
			trefs of;
			conjuncts_under_time<node>(body, {}, of);
			return std::ranges::all_of(of, [&](tref c) {
				return says(c, always); });
		}
		sometimes_.push_back(n);
		return true;
	}
	tref parts() {
		const trefs late = rules_at(late_);
		trefs of{ some(late) };
		std::set<int_t> steps;
		for (tref x : fixed_) for (tref v : reads(x))
			steps.insert(get_io_time_point<node>(v));
		for (int64_t step : constraint_steps<node>(rules_)) if (step < late_
			&& !steps.contains(static_cast<int_t>(step)))
				of.push_back(some(rules_at(static_cast<int_t>(step))));
		trefs window;
		for (tref x : fixed_) window.push_back(at_fixed(x, 0));
		for (int_t step : steps) for (tref x : rules_at(step))
			window.push_back(at_fixed(x, step));
		if (!window.empty()) of.push_back(some(window));
		for (tref x : sometimes_) {
			of.push_back(somewhere(x, late));
			if (!of.back()) return nullptr;
		}
		tref whole = tau::build_wff_and(of);
		for (tref var : in_front_ | std::views::reverse)
			whole = tau::build_wff_ex(var, whole);
		return whole;
	}
	static tref of_normal_form(tref n, int_t late, int_t ids, bool& exact) {
		return question(n, false, [&](tref c) {
			return of_normal_form(c, late, ids, exact);
		}, [&]() -> tref {
			closed_question q;
			q.late_ = late;
			if (!q.sort(chosen_in_front<node>(n, q.in_front_, ids)))
				return nullptr;
			if (!q.sometimes_.empty()) exact &= std::ranges::all_of(q.rules_,
				[&](tref x) { return q.weakest_late(x); });
			return q.parts();
		});
	}
public:
	/// The question that @p fm is, asked from step 0 over infinite traces;
	/// nullptr where it is none: with an input or a constant chosen
	/// beforehand, or where a value is carried on. @p exact is false where
	/// only a yes to the question is an answer.
	static tref of(tref fm, bool& exact) {
		if (!plain_reads<node>(fm, false)) return nullptr;
		// every read spelled one way: the rules and what they are asked
		// beside speak of the same value where they read the same step, and
		// a parsed `t` is another tree than a built one
		{
			// no hook folds what keeps the start of a statement
			const use_hooks_guard<node> as_written(false);
			fm = shift_io_vars<node>(fm, 0);
		}
		fm = to_nnf<node>(temporal_binders<node>::scoped(fm).fm);
		const int64_t late = last_constraint_change<node>(fm)
			+ int64_t{ 2 } + body_max_lookback<node>(fm);
		if (late > std::numeric_limits<int_t>::max()) return nullptr;
		exact = true;
		return of_normal_form(fm, static_cast<int_t>(late),
			find_biggest_var_id<node>(fm), exact);
	}
};

// The question without time that a statement over fixed steps alone is, with inputs
// among its reads: the steps are bound one inside the other (bound_by_steps). No other
// step is asked for anything, so its answer is the verdict. An `always` around such a
// statement says the same. nullptr where a read moves with time, or where @p fm holds a
// time constraint or another operator over time.
template <NodeType node>
tref fixed_steps_in_turn(tref fm) {
	using tau = tree<node>;
	if (!plain_reads<node>(fm, false, true)) return nullptr;
	trefs said;
	const std::function<bool(tref)> sort = [&](tref c) {
		const auto& t = tau::get(c);
		if (t.child_is(tau::wff_always))
			return each_conjunct<node>(t[0].first(), sort);
		if (zero_has_temporal<node>(c) || t.find_top([](tref n) {
			return is<node, tau::constraint>(n)
				|| (is_child<node, tau::io_var>(n) && !is_io_initial<node>(n));
		})) return false;
		said.push_back(c);
		return true;
	};
	if (!each_conjunct<node>(fm, sort)) return nullptr;
	const auto bound = bound_by_steps<node>(said, [](tref f) {
		return result<tref>{}.with_value(f); });
	return bound.has_value() ? bound.value() : nullptr;
}

// On infinite traces with current-step reads only, test `ex x always A(x)`
// as `ex x all i ex o A(x)` with inputs i and outputs o. Test eligible
// disjuncts separately. This route supplies a verdict only. Return nullptr
// outside this fragment.
template <NodeType node>
tref one_value_for_all_steps(tref fm) {
	using tau = tree<node>;
	if (!plain_reads<node>(fm, true)) return nullptr;
	fm = to_nnf<node>(temporal_binders<node>::scoped(fm).fm);
	int_t ids = find_biggest_var_id<node>(fm);
	bool any = false;
	trefs of;
	for (tref part : get_leaves<node>(fm, tau::wff_or)) {
		trefs chosen;
		const tref step = always_together<node, true>(
			chosen_in_front<node>(part, chosen, ids));
		if (!step) return nullptr;
		any |= !chosen.empty();
		of.push_back(tau::build_wff_ex_many(chosen,
			close_step<node>(step, true)));
	}
	return any ? tau::build_wff_or(of) : nullptr;
}

// Whether a verdict asked from @p start_time may come from a question without time:
// nothing is asked beside it that only a game gives.
inline bool verdict_without_game(int_t start_time) {
	return ltl_fixpoint_route_param && start_time == 0 && !ltlsynt_outputs_asked();
}

// The closure is normalized once, including the partition in ANTI_PRENEX.
// Substitution can fold the final cast of a widened product.
template <NodeType node, typename R>
std::optional<bool> decide_question(tref q, R& r) {
	[[maybe_unused]] pack_own_width_scopes<node> widths;
	time_budget_handled budget;
	const auto holds = decided_satisfiability<node>(q, r);
	return budget.ran_out() ? std::nullopt : holds;
}

// What the system has to meet at every step of @p fm, in the reads of the current
// step, where every step is played for itself; nullptr for any other formula. The
// `always` statements of such a one read no other step, constant or time.
template <NodeType node>
tref each_step_alone(tref fm) {
	return plain_reads<node>(fm, true) ? always_together<node, true>(fm) : nullptr;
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
// alone over an algebra that no output has values of has its truth before an
// output is chosen, and the algebras of the outputs read nothing of it but
// that. So the question is asked for each truth of these comparisons
// that some inputs give, and holds when all of those hold. One of these inputs can
// stand in another comparison too, beside a variable that is bound there. Then the
// question of a truth is for the inputs that give it.
template <NodeType node, typename R>
std::optional<bool> decided_by_one_step(tref fm, R& r) {
	using tau = tree<node>;
	const tref step = each_step_alone<node>(fm);
	if (!step) return std::nullopt;
	std::vector<std::optional<closed_group>> played; // of the outputs
	for (tref v : tau::get(step).get_free_vars()) {
		if (!tau::get(v).child_is(tau::io_var)) return std::nullopt;
		if (is_input_stream<node>(v)) continue;
		played.push_back(closed_group_of<node>(find_ba_type<node>(v)));
		if (!played.back()) return std::nullopt;
	}
	if (played.empty()) return std::nullopt;
	subtree_set<node> beside;
	for (tref c : tau::get(step).select_top(is_aba_comparison<node>)) {
		const trefs vars = tau::get(c).select_top(is<node, tau::variable>);
		if (!vars.empty() && std::ranges::all_of(vars, [&](tref v) {
			return tau::get(v).child_is(tau::io_var)
				&& is_input_stream<node>(v)
				&& !std::ranges::contains(played,
					closed_group_of<node>(find_ba_type<node>(v)));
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
		const trefs left = tau::get(question).get_free_vars();
		if (std::ranges::any_of(given, [&left](tref c) {
			return std::ranges::any_of(tau::get(c).get_free_vars(), [&left](tref v) {
				return subtree_vec_contains<node>(left, v); }); }))
			question = tau::build_wff_imply(tau::build_wff_and(given), question);
		question = close_step<node>(question, true);
		LOG_DEBUG << "Fixpoint route: each step is played for itself, the "
			"question of one step: " << LOG_FM(question);
		const auto holds = decide_question<node>(question, r);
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

// A failed construction is a rejected candidate, wherever the game was asked.
template <NodeType node, typename T>
std::optional<game<node>> take_game(result<T>& r, tref fm,
	result<std::optional<game<node>>>&& made)
{
	if (made.has_value()) return r.merge_take(std::move(made)).value();
	reject_game<node>(r, "the game of the direct fixpoint route could "
		"not be built", fm, std::move(made).report());
	return std::nullopt;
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
	// The atoms are widened already. A value in the place of a stream can fold
	// a cast, and its atom would be widened again.
	[[maybe_unused]] pack_own_width_scopes<node> widths;
	auto v = solve_data_game<node>(std::string{}, g.atoms, {}, {},
		formulas, nullptr, nullptr, false, !needs_machine, &g.arena);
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
// machine. @p played receives the game. With @p unfinished, for a caller that has
// another way to a program, the reduction gets its first round of games alone: where
// that makes no game, @p unfinished is set and nothing is decided.
template <NodeType node>
result<fixpoint_verdict> play(tref fm, int_t start_time,
	std::shared_ptr<data_game_strategy<node>>* strategy, bool needs_machine,
	std::optional<game<node>>* played = nullptr, bool* unfinished = nullptr);

// play() of a formula that is no question without time, or whose question has no
// answer yet. A trial of a stronger invariant gets only the first code
// table. Its loss or a win without the requested moves settles nothing.
template <NodeType node>
result<fixpoint_verdict> play_game(tref fm, int_t start_time,
	std::shared_ptr<data_game_strategy<node>>* strategy, bool needs_machine,
	std::optional<game<node>>* played, bool verdict_alone, bool trial = false,
	bool* unfinished = nullptr)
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
				play<node>(c, 0, nullptr, false));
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
	const bool formulas = !needs_machine && !trial;
	if (strategy && formulas && start_time == 0) {
		TAU_TRY(tref written, widened<node>(fm));
		step = each_step_alone<node>(written);
	}
	const bool steps_alone = step != nullptr;
	auto by_steps = [&]() -> result<fixpoint_verdict> {
		*strategy = nullptr;
		auto won = play<node>(fm, 0, nullptr, false);
		if (won.has_value() && won.value() == fixpoint_verdict::realizable)
			*strategy = strategy_of_step<node>(step);
		if (*strategy) r.report().count("ltl_steps_alone", size_t{ 1 });
		step = nullptr;
		return won;
	};
	if (step && !data_game_mealy_states) {
		TAU_TRY(const fixpoint_verdict won, by_steps());
		if (won != fixpoint_verdict::not_taken) return r.with_value(won);
	}
	std::optional<report> undecided;
	// The system chooses the end of a finite trace. A win within the first
	// few steps suffices, but a loss there says nothing about longer traces.
	// The pipeline can show a loss on a smaller automaton. Its size bounds
	// leave the tools' time open, so the game continues while they run.
	std::optional<bool> beside_game;
	const size_t decision_depth = ltl_decision_depth;
	const bool finite_decision = ltl_finite_decision;
	// what the questions read, also where they are asked inside the making of the game
	struct as_asked {
		scoped_value<size_t> depth;
		scoped_value<bool> decision, route;
	};
	auto asked_as = [](size_t depth, bool decision, bool route) {
		return as_asked{ { ltl_decision_depth, depth },
			{ ltl_finite_decision, decision },
			{ ltl_fixpoint_route_param, route } }; };
	bool ended_asked = false, pipeline_asked = false;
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
	auto by_pipeline = [&](const rest_of_game& meanwhile) -> bool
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
		const rest_of_game work = [&](const std::function<bool()>& ended) {
				const auto game_reading = asked_as(depth, decision, true);
				const use_hooks_guard<node> hooks(true);
				return through = through || meanwhile(ended); };
		const work_beside_tools_scope beside(work);
		auto v = decide_ltl_aba_realizable<node>(fm, 0, false);
		// ended for the work beside it, it has said nothing yet
		if (through) return false;
		pipeline_asked = true;
		if (!v.has_value()) return false;
		TAU_LOG_METHOD << "ltlsynt decided alongside the direct fixpoints";
		count_ltl_route("ltlsynt beside the direct fixpoints");
		beside_game = v.value();
		return true;
	};
	std::function<bool(const rest_of_game&)> finite_verdict, stops;
	if (unfinished) stops = [&](const rest_of_game&) { return *unfinished = true; };
	if (verdict_alone && ltl_finite_routing())
		finite_verdict = [&](const rest_of_game& rest) {
			return ended_at_once() || by_pipeline(rest);
		};
	// A machine is read off the first codes alone: the formula regions give
	// none, and codes without bounds can take minutes where the strategy of
	// the abstraction is a machine already.
	auto made = game_of<node>(fm, start_time, needs_machine,
		[&](const game<node>& g, size_t work) {
			return winner_of<node>(g, work, needs_machine,
				formulas, undecided);
		}, false, strategy != nullptr, unfinished ? stops : finite_verdict);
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
	auto g = take_game<node>(r, fm, std::move(made));
	if (!g) return r.with_value(fixpoint_verdict::not_taken);
	// a value that only equality tells apart is chosen by the rules of its output
	if (strategy && tree<node>::get(fm).find_top([](tref n) {
		return is_aba_comparison<node>(n)
			&& pack_type_is_equality_only<node>(find_ba_type<node>(n)); }))
				g->arena.rules = clauses_of_specification<node>(fm);
	if (played && !trial) *played = g;
	const infinite_traces_scope infinite;
	auto _s = r.open("fixpoint_route");
	ltl_verdict_scope verdict_scope;
	const data_game_question_scope asked(one_step);
	auto solve = [&] {
		[[maybe_unused]] pack_own_width_scopes<node> widths;
		return solve_data_game<node>(std::string{}, g->atoms,
			{}, {}, formulas, strategy, nullptr, false, formulas,
			&g->arena);
	};
	auto game = [&] {
		const data_game_work_scope small(trial
			? 8 * fixpoint_reduction<letters<node>>::verdict_work
			: step ? size_t{ 1 } << 20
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
	if ((!trial && v == data_game_verdict::unrealizable)
		|| (v == data_game_verdict::realizable && (!strategy
			|| (*strategy && (!needs_machine || (*strategy)->view))))) {
		// Counted here, so that a game that gives way to another program leaves nothing.
		if (strategy && *strategy) {
			if (g->order) r.report().count(g->order, size_t{ 1 });
			if (steps_alone) r.report().count("ltl_steps_by_game", size_t{ 1 });
			if (trial) r.report().count("ltl_waits_end_at_once", size_t{ 1 });
		}
		if (trial && played) *played = std::move(g);
		count_ltl_route("direct fixpoints");
		return r.with_value(v == data_game_verdict::realizable
			? fixpoint_verdict::realizable : fixpoint_verdict::unrealizable);
	}
	if (strategy) *strategy = nullptr;
	if (trial) return r.with_value(fixpoint_verdict::not_taken);
	LOG_DEBUG << "Fixpoint route: the data game leaves the game undecided "
		"or gives no strategy to play; the LTL pipeline decides";
	return r.with_value(fixpoint_verdict::not_taken);
}

// Whether the user bounds the time of one question to an algebra.
inline bool algebra_questions_timed() {
	auto& options = idni::options();
	return options.find("bv-solve-timeout")
		&& options.get<size_t>("bv-solve-timeout");
}

// Whether the LTL pipeline may be asked too while the game of @p fm is not decided. An
// oracle is asked once, and says what it takes for granted. A question that ran out of
// its time is an error, whichever way asked it. A bounded question ends by its own
// count, and one of a run starts from what was played.
template <NodeType node>
bool pipeline_may_be_asked(tref fm) {
	using tau = tree<node>;
	return !algebra_questions_timed() && !data_game_most_work && !ltl_revision_planned
		&& !ltl_played_from_later_step && !data_game_start_scope<node>::given()
		&& !tau::get(fm).find_top([](tref n) {
			const size_t type = tau::get(n).get_ba_type();
			return pack_type_uses_oracle<node>(type)
				|| pack_type_output_always_satisfiable<node>(type); });
}

// The verdict of @p by_game, which plays the game of @p fm over infinite traces, or of
// the LTL pipeline, whichever ends first. Neither is the faster one on every formula,
// and the formula does not show which. The game is played alone for its first work, then
// from the start again while a child process decides @p fm as `ltl-fixpoint-route off`
// does. The child holds up nothing here, and its messages are not shown. Without an
// answer of it the game goes on as if it were alone.
template <NodeType node>
result<fixpoint_verdict> by_game_or_pipeline(tref fm,
	const std::function<result<fixpoint_verdict>()>& by_game)
{
	// Set in the child alone. The pipeline asks clauses of the direct route again, the
	// whole formula among them, and each would start a child of its own.
	static bool in_the_child = false;
	if (in_the_child || !bounded_calls_available() || !pipeline_may_be_asked<node>(fm))
		return by_game();
	auto first = first_of(by_game, [](const result<fixpoint_verdict>& game) {
		return game.has_value() && game.value() != fixpoint_verdict::not_taken; },
		ltl_game_alone_checks, [&]() -> uint8_t {
			logging::error();
			in_the_child = true;
			ltl_fixpoint_route_param = false;
			// Asked here because a tool that hangs never says that it is there.
			if (!ltlsynt_available()) throw no_bounded_answer{};
			const auto v = is_ltl_aba_realizable<node>(
				formula_for_pipeline<node>(fm), 0, false);
			if (!v.has_value()) throw no_bounded_answer{};
			return v.value();
		});
	if (first.here) return std::move(*first.here);
	TAU_LOG_METHOD << "The LTL pipeline decided beside the direct fixpoints";
	count_ltl_route("the pipeline beside the direct fixpoints");
	return result<fixpoint_verdict>(first.beside ? fixpoint_verdict::realizable
		: fixpoint_verdict::unrealizable);
}

// Pending waits can have more subsets than the first construction can
// visit. In a positive position meeting the goal now suffices for both
// p U q and F q. Only try the result if one step can be played repeatedly.
template <NodeType node>
tref immediate_invariant(tref fm) {
	using tau = tree<node>;
	using reduction = fixpoint_reduction<letters<node>>;
	if (ltl_played_from_later_step || ltl_revision_planned || data_game_most_work
		|| data_game_start_scope<node>::given() || !output_prefer_param.empty())
		return nullptr;
	size_t waits = 0;
	auto count = [&](tref n) {
		if (is<node>(n, { tau::wff_until, tau::wff_sometimes })) ++waits; };
	pre_order<node>(fm).visit_unique(all, visit_wff<node>, count);
	constexpr size_t bits = std::bit_width(reduction::program_work);
	if (waits < bits || !plain_reads<node>(fm, true)
		|| tau::get(fm).find_top(is_logical_or_functional_quant<node>)
		|| unplayable<node>(fm, 0, false)) return nullptr;
	// Choosing a program must not depend on a timed algebra question.
	if (algebra_questions_timed()) return nullptr;
	for (tref c : tau::get(fm).select_top(is_aba_comparison<node>)) {
		check_limits();
		bool equal, flip;
		const auto sides = code_equality<node>(c, equal, flip);
		if (!sides || flip || (*sides)[0].point || (*sides)[1].point) return nullptr;
		const tref var = (*sides)[0].var ? (*sides)[0].var : (*sides)[1].var;
		if (!var) return nullptr;
		const auto type = find_ba_type<node>(var);
		if (pack_type_uses_oracle<node>(type) || pack_type_is_equality_only<node>(type)
			|| !(pack_type_is_two_element<node>(type)
				|| pack_modular_width<node>(type) == 1
				|| pack_type_is_atomless<node>(type))) return nullptr;
	}
	auto keep = [](tref n) { return n; };
	auto positive = [](tref n) {
		return is<node>(n, { tau::wff, tau::wff_parenthesis, tau::wff_and,
			tau::wff_or, tau::wff_always, tau::wff_until, tau::wff_sometimes }); };
	auto now = [](tref n) {
		const auto& x = tau::get(n);
		if (x.child_is(tau::wff_until)) return x[0].second();
		if (x.child_is(tau::wff_sometimes)) return x[0].first();
		return n;
	};
	const tref earlier = pre_order<node>(to_nnf<node>(fm))
		.apply_unique_pure(keep, positive, now);
	const tref step = always_together<node, true>(earlier);
	return step ? tau::build_wff_always(step) : nullptr;
}

// Both availability and play ask for the same program. Only the stronger
// invariant needs a bounded trial. The game of distant events would carry
// their values over all intervening steps.
template <NodeType node>
std::pair<tref, bool> program_question(tref fm, int_t start_time) {
	if (verdict_without_game(start_time) && !ltl_finite_routing()) {
		tref there = nullptr;
		events_at_one_step<node>(fm, &there);
		if (there) return { there, false };
		if (const tref now = immediate_invariant<node>(fm)) return { now, true };
	}
	return { fm, false };
}

template <NodeType node>
result<fixpoint_verdict> play(tref fm, int_t start_time,
	std::shared_ptr<data_game_strategy<node>>* strategy, bool needs_machine,
	std::optional<game<node>>* played, bool* unfinished)
{
	result<fixpoint_verdict> r;
	if (strategy) if (const auto [there, trial] = program_question<node>(fm, start_time);
		there != fm)
	{
		TAU_TRY(const fixpoint_verdict v, play_game<node>(there, start_time,
			strategy, needs_machine, played, false, trial));
		if (v == fixpoint_verdict::realizable) return r.with_value(v);
	}
	const bool verdict_alone = !strategy && !needs_machine && !played
		&& verdict_without_game(start_time);
	auto whole_game = [&] { return play_game<node>(fm, start_time,
		strategy, needs_machine, played, verdict_alone, false, unfinished); };
	if (!verdict_alone || ltl_finite_routing()) return whole_game();
	auto by_game = [&] { return by_game_or_pipeline<node>(fm, whole_game); };
	auto verdict = [&](bool met) {
		TAU_LOG_METHOD << "Fixpoint route decided by a question without time";
		count_ltl_route("a question without time");
		return std::move(r).with_value(met ? fixpoint_verdict::realizable
			: fixpoint_verdict::unrealizable);
	};
	// a game would carry a value over all steps between two far apart
	if (const auto met = events_at_one_step<node>(fm)) return verdict(*met);
	// Where no step carries a value on there is no game, and a question without
	// time decides.
	TAU_TRY(tref written, widened<node>(fm));
	bool exact = true;
	const tref question = temporal_binders<node>::question_without_time(written, exact);
	if (!question) return by_game();
	LOG_DEBUG << "Fixpoint route: no step carries a value on, the question "
		"without time: " << LOG_FM(question);
	auto told = [&](std::optional<bool> met) {
		return met && (*met || exact); };
	if (!can_take_long<node>(question)) {
		const auto met = decide_question<node>(question, r);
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
		return decide_question<node>(question, aside);
	};
	if (!bounded_calls_available()) {
		game.emplace(by_game());
		if (won()) return std::move(*game);
		const auto met = ask();
		return told(met) ? verdict(*met) : std::move(*game);
	}
	const auto asked = run_bounded([&]() -> uint8_t {
		const auto met = ask();
		// what decides nothing does not end the game here
		if (!told(met)) throw no_bounded_answer{};
		return *met;
	}, no_bound_ms, [&](const std::function<bool()>& ended) {
		try {
			const question_answered_scope stop(ended);
			game.emplace(by_game());
		} catch (const question_answered&) { game.reset(); }
		return won();
	});
	if (won()) return std::move(*game);
	if (asked.status == bounded_outcome::done) return verdict(asked.value);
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
		TAU_TRY(auto ready, readable<node>(wide, 0, false, why));
		if (!ready.fm) return r.with_value(std::nullopt);
		if ((why = unplayable<node>(ready.fm, 0, false)))
			return r.with_value(std::nullopt);
		written_formulas<node> formulas(0, ready.type);
		typename lowering<node>::reading read(formulas, false);
		auto out = lower.clauses(ready.fm, read);
		if (!out) why = "a temporal operator under a quantifier";
		return r.with_value(std::move(out));
	}
public:
	explicit automata(letters<node>& l) : l_(l) {}

	// The automaton of the runs that meet each of @p fms; nullopt when the
	// route has none, @p why then says why.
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

// The game on the runs of the literals of @p parts (run_product.h); nullopt
// when a formula has no automaton here, which @p why then explains. The caller
// holds the scopes of the decision: infinite traces and the carrier.
template <NodeType node>
result<std::optional<game<node>>> game_on_runs(
	const std::vector<program_set_part>& parts, const trefs& formulas,
	const char*& why)
{
	result<std::optional<game<node>>> r;
	letters<node> l(0, formulas);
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
	TAU_LOG_METHOD << "Runs of a set of programs: " << parts.size()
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
	// as in winner_of
	[[maybe_unused]] pack_own_width_scopes<node> widths;
	return solve_data_game<node>(std::string{}, g.atoms, {}, {}, true,
		nullptr, nullptr, false, true, &g.arena);
}

// The values of the constants the system wins @p g for, F when for none, and
// nullopt when the game does not give them: not decided, or no condition.
template <NodeType node>
result<std::optional<tref>> condition_of(const game<node>& g) {
	using tau = tree<node>;
	result<std::optional<tref>> r;
	std::shared_ptr<data_game_strategy<node>> won;
	htref condition;
	auto v = r.merge_take([&] {
		// as in winner_of
		[[maybe_unused]] pack_own_width_scopes<node> widths;
		return solve_data_game<node>(std::string{}, g.atoms, {}, {}, true,
			&won, nullptr, false, false, &g.arena, &condition);
	}());
	if (!v) return r;
	if (*v == data_game_verdict::undecided) return r.with_value(std::nullopt);
	if (*v == data_game_verdict::unrealizable) return r.with_value(tau::_F());
	tref values = nullptr;
	if (condition) values = condition->get();
	else { TAU_TRY(values, won_game_condition<node>(won.get())); }
	return r.with_value(values ? std::optional(values) : std::nullopt);
}

// Who wins @p g for every value of the constants; nullopt when that hangs on them,
// or when the codes do not tell with the work of a trial.
template <NodeType node>
std::optional<bool> winner_for_every_value(const game<node>& g) {
	const data_game_work_scope trial(
		8 * fixpoint_reduction<letters<node>>::verdict_work);
	// what this trial leaves open says nothing of the question
	time_budget_handled budget;
	// as in winner_of
	[[maybe_unused]] pack_own_width_scopes<node> widths;
	htref condition;
	const auto v = solve_data_game<node>(std::string{}, g.atoms, {}, {},
		false, nullptr, nullptr, false, false, &g.arena, &condition);
	if (!v.has_value() || v.value() == data_game_verdict::undecided)
		return std::nullopt;
	if (v.value() == data_game_verdict::unrealizable) return false;
	const bool every = condition ? tree<node>::get(condition).equals_T()
		: std::ranges::none_of(g.atoms, [](const auto& a) {
			return reads_constant<node>(a.first); });
	return every ? std::optional(true) : std::nullopt;
}

// The values of the constants the game of @p fm is won for, and nullopt when
// it does not give them.
template <NodeType node>
result<std::optional<tref>> won_for(tref fm) {
	result<std::optional<tref>> r;
	// The game of @p fm itself can have a vertex for each set of goals met. It is
	// needed only where the winner hangs on the constants: a stronger formula won
	// for every value, or a weaker one won for none, is won for the same values.
	const auto g = take_game<node>(r, fm, game_of<node>(fm, 0, false,
		[](const game<node>& x, size_t) {
			return winner_for_every_value<node>(x); }));
	if (!g) return r.with_value(std::nullopt);
	// the game of a formula over finite traces is one over infinite traces
	// that hold their end (game_of), as in play
	const infinite_traces_scope infinite;
	auto _s = r.open("fixpoint_route");
	auto w = condition_of<node>(*g);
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

// Check each part with the first work allowed for a @p program or a verdict.
// A verdict needs no game where one step or a question without time decides.
template <NodeType node>
bool every_game_made(const trefs& games, bool program, int_t start_time = 0) {
	return std::ranges::all_of(games, [&](tref part) {
		bool exact = true;
		if (!program && verdict_without_game(start_time)
			&& (events_at_one_step<node>(part)
				|| temporal_binders<node>::question_without_time(part, exact)))
					return true;
		// a failure is reported by the decision, which asks again
		const auto g = game_of<node>(program
			? program_question<node>(part, start_time).first : part,
			start_time, false, {}, true, program);
		return g.has_value() && g.value().has_value();
	});
}

// The io variable @p v read @p later steps later (`x[t-k]` as `x[t-k+later]`,
// `x[n]` as `x[n+later]`), as a stream of the other player.
template <NodeType node>
tref read_by_other_player(tref v, int_t later) {
	using tau = tree<node>;
	const tref offset = is_io_initial<node>(v)
		? tau::get_integer(get_io_time_point<node>(v) + later)
		: step_after<node>(time_of_read<node>(v), steps_ahead<node>(v) + later);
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

// The specification of the environment against @p fm, asked from step 0
// (environment_clause). Over finite traces a clause is what the @p reading makes
// of it.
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
	if (!reading) return environment_clause<node>(fm, 0);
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

// What each proposition of the machine @p m stands for and what @p m takes
// the values before step 0 to be, as text, each formula through @p written,
// which gives nullptr for a value not worth a line.
template <NodeType node>
std::pair<ltlsynt_legend, std::vector<std::string>> machine_legend(
	const ltl_aba_solution<node>& m, const std::function<tref(tref)>& written)
{
	std::pair<ltlsynt_legend, std::vector<std::string>> out;
	for (const auto& [atom, prop] : m.atoms)
		out.first.emplace_back(prop, atom_text<node>(written(atom)));
	for (tref h : m.history) if (const tref told = written(h))
		out.second.push_back(atom_text<node>(told));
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
result<void> tell_counter_strategy(tref fm, int_t start_time) {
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
	TAU_TRY(auto binders, temporal_binders<node>::prepare(fm, start_time == 0));
	fm = binders.fm;
	const trefs streams = tau::get(fm).select_top(
		is_child<node, tau::io_var>);
	if (std::ranges::none_of(streams, is_input_stream<node>)) {
		env_counter_strategy_print(head + "any inputs: the specification "
			"is unsatisfiable\n", true);
		report_counter_strategy_of_no_model(r.report());
		return r.with_value();
	}
	if (start_time > 0 || ltl_played_from_later_step)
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
	tref other = ltl_finite_routing()
		? environment_specification_over_finite_traces<node>(fm)
		: environment_specification<node>(fm);
	const infinite_traces_scope infinite;
	as_written.reset();
	LOG_DEBUG << "Specification of the environment: " << LOG_FM(other);
	std::shared_ptr<data_game_strategy<node>> strategy;
	TAU_TRY(const fixpoint_verdict v,
		play<node>(other, 0, &strategy, true));
	if (v == fixpoint_verdict::unrealizable)
		return r.with_error(code::internal_error, "internal error: the "
			"system wins neither the game of the specification nor the "
			"environment the game against it",
			{{label::value, truncate_for_message(TAU_TO_STR(fm))}});
	if (v != fixpoint_verdict::realizable || !strategy || !strategy->view)
		return none("the data game gives no finite machine that plays the "
			"environment against this specification");
	// An input of the environment's game is an output one step later. Its
	// hidden streams are what it remembers, and they are told as memory#1 and
	// so on. A value before step 0 is told where a comparison reads it.
	std::map<std::string, std::string> memory;
	std::map<std::string, int_t> reach;
	const auto [atoms, before] = machine_legend<node>(*strategy->view,
		[&](tref x) -> tref {
			const use_hooks_guard<node> hooks_off(false);
			x = swap_players<node>(x, -1, 0);
			const trefs reads = tau::get(x).select_top(
				is_child<node, tau::io_var>);
			subtree_map<node, tref> names;
			bool told = reads.empty();
			for (tref v : reads) {
				const std::string name = get_var_name<node>(v);
				int_t& back = reach[name];
				if (is_io_initial<node>(v))
					told |= -get_io_time_point<node>(v) <= back;
				else told = true,
					back = std::max(back, get_io_var_shift<node>(v));
				if (is_reserved_stream_name(name)
					|| is_remembered_bit_name(name))
						names[get_var_name_node<node>(v)] = build_var_name<node>(
							memory.try_emplace(name, "memory#" + std::to_string(
								memory.size() + 1)).first->second);
			}
			if (!told) return nullptr;
			return names.empty() ? x : rewriter::replace<node>(x, names);
		});
	std::string text;
	for (const auto& [prop, atom] : atoms)
		text += "  " + prop + " := " + atom + "\n";
	for (const auto& [_, name] : memory)
		text += "  " + name + " is what the environment remembers\n";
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

// The names of the atoms in one answer: an atom keeps the name it got first, and a new
// one gets the next, so a name means one atom in all games and strategies shown.
struct atom_names {
	std::map<std::string, std::string> of_text;
	const std::string& operator()(const std::string& text) {
		return of_text.emplace(text, "p" + std::to_string(of_text.size()))
			.first->second;
	}
};

// Prints the game @p g.
template <NodeType node>
void print_game(const game<node>& g, atom_names& names, std::ostream& out) {
	subtree_map<node, std::string> name_of;
	out << "\nData atoms (" << g.atoms.size() << "):\n";
	for (const auto& [atom, _] : g.atoms) {
		const std::string text = atom_text<node>(atom);
		name_of.emplace(atom, names(text));
		out << "  " << names(text) << "  :=  " << text << "\n";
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
void print_machine(const ltl_aba_solution<node>& m, atom_names& names,
	std::ostream& out)
{
	const auto [atoms, before] = machine_legend<node>(m,
		[](tref x) { return x; });
	std::map<std::string, std::string> of_prop;
	out << "\nStrategy: " << m.aut.num_states << " state(s), initial state "
		<< m.aut.initial_state << "\n";
	for (const auto& [prop, text] : atoms) {
		of_prop[prop] = names(text);
		out << "  " << names(text) << "  :=  " << text << "\n";
	}
	for (const auto& text : before)
		out << "  before step 0: " << text << "\n";
	for (size_t i = 0; i < m.aut.aps.size(); ++i)
		out << (i ? ", " : "  the guards number them: ") << i << " is "
			<< of_prop[m.aut.aps[i]];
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

// The question without time that @p fm is, asked from step 0 over infinite traces;
// nullptr where it is none. @p exact is as in closed_question::of.
template <NodeType node>
tref temporal_binders<node>::question_without_time(tref fm, bool& exact) {
	using namespace fixpoint_route_detail;
	if (!tree<node>::get(fm).is(tree<node>::wff)) return nullptr;
	// A free variable or a named endpoint has one value for all parts.
	if (const auto rigid = rigid_names<node>(fm); !rigid || !rigid->empty())
		return nullptr;
	// The reads change under the binders, the widths of the atoms stay.
	[[maybe_unused]] pack_own_width_scopes<node> widths;
	if (const tref question = closed_question<node>::of(fm, exact))
		return question;
	exact = true;
	if (const tref question = fixed_steps_in_turn<node>(fm)) return question;
	return one_value_for_all_steps<node>(fm);
}

namespace quantifiers_over_time_detail {

// What @p test, `all` (or `ex`) over one or two places, says at their corners: a part of
// what it says (dually one of its ways), enough to name a value. A block of more places
// is read by parts_reader::at_step.
template <NodeType node>
trefs corners_of_few(tref test) {
	using tau = tree<node>;
	const auto kind = tau::get(test)[0].get_type();
	size_t places = 0;
	for (tref b = test; tau::get(b).child_is(kind); b = tau::get(b)[0].second()) {
		const size_t type = tau::get(b)[0].first_tree().get_ba_type();
		if (++places > 2 || is_untyped<node>(type)
			|| pack_type_is_non_aba_omcat<node>(type)
			|| pack_type_is_equality_only<node>(type)) return {};
	}
	const use_hooks_guard<node> fold(true);
	trefs rows{ test };
	for (; places > 0; --places) {
		trefs next;
		for (tref row : rows) {
			// a place that nothing reads any more has gone
			if (!tau::get(row).child_is(kind)) {
				next.push_back(row);
				continue;
			}
			const tref place = tau::get(row)[0].first();
			const tref body = tau::get(row)[0].second();
			const size_t type = tau::get(place).get_ba_type();
			for (tref corner : { tau::_0(type), tau::_1(type) })
				next.push_back(put_value<node>(body, place, tau::trim(corner)));
		}
		rows = std::move(next);
	}
	return rows;
}

// The one value that @p tests, which hold together, leave @p var, nullptr where they
// leave a choice. Boolean equations say e(var) = 0 for one term e, so var lies between
// e(0) and e(1)'. That leaves at most one value, e(0), exactly when e(0) | e(1) = 1, and
// none where e(0) & e(1) != 0: the tests stay in the body and say so with e(0) in them.
// With @p differs the tests are `!=`, one of which holds, and var is the value
// for which all fail. A value that reads what @p scope binds cannot go there.
template <NodeType node>
tref only_value_left(const trefs& tests, tref var, bool differs, tref scope) {
	using tau = tree<node>;
	const size_t type = tau::get(var).get_ba_type();
	const use_hooks_guard<node> fold(true);
	// the members of a union that do not read var say nothing of it
	const joins_fn by_var = [var](tref v) {
		return joining{ tau::subtree_equals(v, var) ? size_t{1} : size_t{0}, 0 }; };
	tref e = nullptr;
	for (tref test : tests) {
		const bool no = tau::get(test).child_is(tau::wff_neg);
		const tau& atom = no ? tau::get(test)[0][0] : tau::get(test);
		if (!atom.child_is(differs != no ? tau::bf_neq : tau::bf_eq)
			|| !occurs_free<node>(var, atom.get())
			|| find_ba_type<node>(atom[0].first()) != type) continue;
		const tref eq = tau::build_bf_eq(atom[0].first(), atom[0].second());
		if (!tau::get(eq).child_is(tau::bf_eq)
			|| !independent_parts_detail::has_parts<node>(eq, type)) continue;
		for (tref p : equation_parts<node>(eq, by_var)) {
			if (!occurs_free<node>(var, p)) continue;
			const auto& sides = tau::get(p)[0];
			const tref apart = tau::build_bf_xor(sides.first(), sides.second());
			e = e ? tau::build_bf_or(e, apart) : apart;
		}
	}
	// e is a Boolean polynomial of var where only Boolean operations stand above it
	if (!e || occurs_below<node>(var, e, [](tref n) {
		const tau& t = tau::get(n);
		return t.is(tau::bf) && t.has_child() && !t.child_is(tau::variable)
			&& !t.child_is(tau::bf_parenthesis)
			&& !is_boolean_operation<node>(t.first()); })) return nullptr;
	const tref least = put_value<node>(e, var, tau::trim(tau::_0(type)));
	const auto same = term_boole_decomposition<node>(tau::build_bf_or(least,
		put_value<node>(e, var, tau::trim(tau::_1(type)))));
	return same.has_value() && tau::get(same.value()).equals_1()
		&& can_replace<node>(least, var, scope) ? least : nullptr;
}

} // namespace quantifiers_over_time_detail

// A decision or a program reads the started formula. Only at the root
// of an infinite trace does a clock name an unconditional witness step.
// Keep the original test too: it may require the same value at other steps.
template <NodeType node>
result<temporal_binders<node>> temporal_binders<node>::prepare(tref fm, bool at_zero) {
	using tau = tree<node>;
	using namespace quantifiers_over_time_detail;
	result<temporal_binders> r;
	auto fixed = [](tref n) -> tref {
		poll_limits();
		if (!is_quantifier_over_time<node>(n)) return n;
		const auto& q = tau::get(n)[0];
		const bool all = q.is(tau::wff_all);
		const tref var = q.first(), body = q.second();
		const size_t together = all ? tau::wff_or : tau::wff_and;
		trefs parts, asked;
		chain_operands<node>(body, together, parts);
		for (tref part : parts) {
			if (!tau::get(part).child_is(all ? tau::wff_sometimes
				: tau::wff_always)) continue;
			for (tref p : operands_at_every_step<node>(tau::trim2(part), all)) {
				if (has_temporal<node>(p) || !occurs_free<node>(var, p)) continue;
				const value_reads<node> reads(p);
				if (!reads.shifted && !reads.call && !reads.plain && !reads.weak)
					asked.push_back(p);
			}
		}
		// The conditions of p at step k. A value can be forced by one row of a
		// universally addressed equation (dually a disjunction for all). Only
		// use this to find the witness. Keep the entire original scope.
		auto tests_at = [&](tref p, int64_t k, trefs& tests) {
			check_limits();
			const auto x = zero_at<node>(p, static_cast<int_t>(k));
			if (x.kind != zero_value::formula_v) return;
			size_t i = tests.size();
			chain_operands<node>(x.fm, together, tests);
			for (; i < tests.size(); ++i) {
				const tref test = tests[i];
				if (!tau::get(test).child_is(all ? tau::wff_ex : tau::wff_all)) continue;
				independent_parts_detail::corner_parts<node> corners;
				independent_parts_detail::parts_reader<node>::at_step(test, corners);
				if (corners.rows.empty()) corners.rows = corners_of_few<node>(test);
				for (tref row : corners.rows) chain_operands<node>(row, together, tests);
			}
		};
		auto put = [&](tref v) {
			return v && !value_reads<node>(v).changes()
				? put_value<node>(body, var, tau::trim(v)) : nullptr;
		};
		// Clocks are constant between changes. A data guard left by zero_at still
		// guards the equation, so no value is read from it.
		for (tref p : asked) for (int64_t k
			: fixpoint_route_detail::constraint_steps<node>(std::array{ p }))
		{
			if (k > last_time_point) break;
			trefs tests;
			tests_at(p, k, tests);
			for (tref test : tests)
				if (tref out = put(value_of<node>(test, var, all, body))) return out;
		}
		// Where no condition alone says `var = s`, all of one step together can.
		if (!asked.empty()) for (int64_t k
			: fixpoint_route_detail::constraint_steps<node>(asked))
		{
			if (k > last_time_point) break;
			trefs tests;
			for (tref p : asked) tests_at(p, k, tests);
			if (tref out = put(only_value_left<node>(tests, var, all, body))) return out;
		}
		return n;
	};
	auto b = scoped(fm);
	const bool start = at_zero && !ltl_finite_reading()
		&& !ltl_played_from_later_step && !ltl_past_from_start_time;
	while (b.remaining || b.finite) {
		check_limits();
		tref out = b.fm;
		if (start && !holds_open_mark<node>(out)
			&& !tau::get(out).find_top(is<node, tau::ref>))
			out = post_order<node>(out).apply_unique(fixed, at_step_zero);
		out = without_dominated_numbers<node>(out);
		// Each successful move removes a binder across time. Revisit
		// outer choices exposed by an inner one before listing values.
		if (out == b.fm) {
			if (!b.finite) break;
			TAU_TRY(out, b.expanded());
		}
		b = scoped(out);
	}
	return r.with_value(b);
}

template <NodeType node>
template <typename T>
result<T> temporal_binders<node>::refuse(result<T>& r) const {
	using tau = tree<node>;
	const auto& q = tau::get(remaining)[0];
	const tref var = q.first(), body = q.second();
	const auto& t = tau::get(body);
	tref op = t.find_top([var](tref n) {
		return is_temporal_quantifier<node>(n)
			&& quantifiers_over_time_detail::occurs_free<node>(var, n); });
	if (!op) op = t.find_top(is_temporal_quantifier<node>);
	const auto nt = tau::get(op).value.nt;
	const std::string name = std::string(print_syntax::of(q.value.nt).sign)
		+ TAU_TO_STR(var) + " over " + (nt == tau::wff_always ? "always"
			: nt == tau::wff_sometimes ? "sometimes"
			: std::string(print_syntax::of(nt).sign));
	auto& rep = r.report();
	const auto text = truncate_for_message(TAU_TO_STR(remaining));
	std::vector<diag::attr_in> attrs;
	attrs.emplace_back(label::name, std::string_view(name));
	attrs.emplace_back(label::value, std::string_view(text));
	rep.push_node(code::unsupported_operation,
		rep.intern_dynamic(messages::quantifier_around_time), temporal_binder_reason, attrs);
	rep.pop_node();
	return std::move(r);
}

/** @internal @copydoc fixpoint_route_verdict_within @endinternal */
template <NodeType node>
result<fixpoint_verdict> fixpoint_route_verdict_within(tref fm, size_t work) {
	result<fixpoint_verdict> r;
	LOG_TRACE << "fixpoint_route_verdict_within/fm: " << LOG_FM(fm);
	namespace fr = fixpoint_route_detail;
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
	auto made = fr::game_of<node>(fm, 0, false, won, false, false,
		[work](const fr::rest_of_game& rest) {
			// asked once in 64 steps of the reduction (fixpoint_reduction)
			size_t asked = 0;
			return !rest([&] { return ++asked > work / 64; });
		});
	fixpoint_verdict v = fixpoint_verdict::not_taken;
	if (const auto g = fr::take_game<node>(r, fm, std::move(made)))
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
	int_t start_time, bool output)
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
	// a verdict takes a read before step 0 as the constant it is in the pipeline
	if (!shown) fm = output_reads_before_start_as_constants<node>(fm);
	trefs games = fr::games_of<node>(fm, shown);
	// one lost part decides the conjunction, so the quick ones go first
	if (!shown) std::ranges::stable_partition(games, [](tref part) {
		return !can_take_long<node>(part); });
	const ltl_part_scope parts(games.size() > 1);
	fixpoint_verdict v = fixpoint_verdict::realizable;
	if (games.size() > 1) {
		TAU_LOG_METHOD << "Fixpoint route: " << games.size()
			<< " parts sharing no output, each a game of its own";
		// no game is played when the pipeline decides one of the parts
		if (!fr::every_game_made<node>(games, shown, start_time))
			v = fixpoint_verdict::not_taken;
	}
	std::vector<std::string> machines;
	// the conjunction is realizable exactly when every part is, so a lost part
	// decides it, also behind one the route leaves
	if (v == fixpoint_verdict::realizable) for (tref part : games) {
		fixpoint_verdict one;
		std::shared_ptr<data_game_strategy<node>> strategy;
		{
			const machine_chooses_scope chooses;
			TAU_TRY(one, fr::play<node>(part, start_time,
				exported ? &strategy : nullptr, exported));
		}
		// the verdict does not need the machine asked for beside it
		if (exported && one == fixpoint_verdict::not_taken) {
			strategy = nullptr;
			TAU_TRY(one, fr::play<node>(part, start_time, nullptr, false));
			if (one == fixpoint_verdict::realizable)
				r.warning(fr::strategy_without_machine);
		}
		if (strategy && strategy->view)
			machines.push_back(fr::exported_strategy<node>(
				*strategy->view));
		if (one != fixpoint_verdict::realizable) v = one;
		if (v == fixpoint_verdict::unrealizable) {
			if (told)
				TAU_TRY_VOID(fr::tell_counter_strategy<node>(part, start_time));
			break;
		}
	}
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
	auto left = [&](const char* why) {
		LOG_DEBUG << "Runs of a set of programs: another way decides: " << why;
		return std::move(r).with_value(fixpoint_verdict::not_taken);
	};
	trefs formulas;
	for (const auto& part : parts)
		for (const trefs* of : { &part.realized, &part.broken })
			formulas.insert(formulas.end(), of->begin(), of->end());
	if (formulas.empty()) return r.with_value(fixpoint_verdict::not_taken);
	for (tref f : formulas)
		LOG_TRACE << "fixpoint_route_nonempty/formulas: " << LOG_FM(f);
	const char* why = fr::runs_not_asked();
	if (why) return left(why);
	const fr::infinite_traces_scope infinite;
	const bool_carrier_scope<node> carrier(formulas);
	auto _s = r.open("runs_of_program_sets");
	TAU_TRY(auto g, fr::game_on_runs<node>(parts, formulas, why));
	if (!g) return left(why);
	ltl_verdict_scope scope;
	auto w = fr::winner_on_runs<node>(*g);
	if (!w.has_value()) {
		fr::reject_game<node>(r, "the game on the runs of a set of programs "
			"could not be decided", formulas[0], std::move(w).report());
		return r.with_value(fixpoint_verdict::not_taken);
	}
	const auto v = r.merge_take(std::move(w)).value();
	if (v == data_game_verdict::undecided)
		return left("the data game leaves the game undecided");
	count_ltl_route("runs of program sets");
	const auto out = v == data_game_verdict::realizable
		? fixpoint_verdict::realizable : fixpoint_verdict::unrealizable;
	LOG_TRACE << "fixpoint_route_nonempty/result: " << fr::verdict_text(out);
	return r.with_value(out);
}

/** @internal @copydoc fixpoint_route_strategy @endinternal */
template <NodeType node>
result<fixpoint_verdict> fixpoint_route_strategy(tref fm,
	std::shared_ptr<data_game_strategy<node>>& strategy, bool needs_machine,
	bool* unfinished)
{
	result<fixpoint_verdict> r;
	LOG_TRACE << "fixpoint_route_strategy/fm: " << LOG_FM(fm);
	strategy = nullptr;
	if (ltl_finite_routing()) return r.with_value(fixpoint_verdict::not_taken);
	namespace fr = fixpoint_route_detail;
	// The option says who makes a game of the temporal operators. Plain `always`
	// statements have none: their program comes from here whatever it says, and
	// needs no ltlsynt.
	const scoped_value asked{ ltl_fixpoint_route_param, ltl_fixpoint_route_param
		|| !realizability_has_game_operators<node>(fm) };
	std::optional<fr::game<node>> played;
	if (unfinished && !fr::pipeline_may_be_asked<node>(fm)) unfinished = nullptr;
	TAU_TRY(const fixpoint_verdict v, fr::play<node>(fm,
		0, &strategy, needs_machine, &played, unfinished));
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
		TAU_TRY_VOID(fr::tell_counter_strategy<node>(fm, 0));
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
	fr::atom_names names;
	const machine_chooses_scope chooses;
	for (size_t i = 0; traced && i < games.size(); ++i) {
		if (games.size() > 1)
			text << (i ? "\n" : "") << "Part " << i + 1 << " of "
				<< games.size() << ", which share no output: "
				<< tree<node>::get(games[i]).to_str() << "\n";
		std::optional<fr::game<node>> played;
		std::shared_ptr<data_game_strategy<node>> strategy;
		TAU_TRY(fixpoint_verdict v, fr::play<node>(games[i], 0,
			&strategy, true, &played));
		if (played && v == fixpoint_verdict::not_taken) {
			strategy = nullptr;
			TAU_TRY(v, fr::play<node>(games[i], 0, nullptr, false));
		}
		traced = played && v != fixpoint_verdict::not_taken;
		if (!traced) break;
		fr::print_game<node>(*played, names, text);
		if (v == fixpoint_verdict::unrealizable)
			text << "\nThe environment wins\n";
		else if (strategy && strategy->view)
			fr::print_machine<node>(*strategy->view, names, text);
		else text << "\nThe system wins, by a strategy that no finite "
			"machine was found for\n";
	}
	if (traced) out << text.str();
	LOG_TRACE << "fixpoint_route_trace/result: " << LOG_VAL(traced);
	return r.with_value(traced);
}

/** @internal @copydoc fixpoint_route_constants @endinternal */
template <NodeType node>
result<std::optional<tref>> fixpoint_route_constants(tref fm) {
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
			TAU_TRY(const auto won, fr::won_for<node>(part));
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
