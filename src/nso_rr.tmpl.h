// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__NSO_RR_TMPL_H__
#define __IDNI__TAU__NSO_RR_TMPL_H__

#include <array>
#include <bit>
#include <limits>
#include <map>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "nso_rr.h"
#include "backends/bdds/data_bdd.h"
#include "bounded_call.h"
#include "early_time.h"
#include "execution.h"
#include "scoped_value.h"
#include "boolean_algebras/ba_pack_traits.h"
#include "heuristics/normalize_arith.h"
#include "second_order/so_written.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "nso_rr"

namespace idni::tau_lang {

/** @internal @copydoc rule_apply_counts @endinternal */
template <NodeType node>
std::unordered_map<std::string, size_t>& rule_apply_counts() {
	static std::unordered_map<std::string, size_t> m;
	return m;
}

/** @internal @copydoc rule_hit_counts @endinternal */
template <NodeType node>
std::unordered_map<std::string, size_t>& rule_hit_counts() {
	static std::unordered_map<std::string, size_t> m;
	return m;
}

// The name of @p r that keys the rule counts, printed once per
// rule between two flushes (flush_rule_counts): printing it at every
// application took about half the time of a fixed point search that
// applies a few dozen rules hundreds of thousands of times.
template <NodeType node>
std::map<rewriter::rule, std::string>& rule_count_names() {
	static std::map<rewriter::rule, std::string> m;
	return m;
}

inline bool is_missing_sample(const std::string& name);

// A rule that with_missing_samples wrote anew is named by its head. Its body is no text
// that anybody typed, and with its calls written out it shares its parts: it can be longer
// on paper than anything can print.
template <NodeType node>
const std::string& rule_count_name(const rewriter::rule& r) {
	using tau = tree<node>;
	auto& names = rule_count_names<node>();
	auto it = names.find(r);
	if (it == names.end()) {
		const bool anew = tau::get(r.second->get()).find_top([](tref v) {
			return is_child<node, tau::io_var>(v)
				&& is_missing_sample(get_var_name<node>(v)); });
		it = names.emplace(r, anew ? TAU_TO_STR(r.first->get()) : to_str<node>(r)).first;
	}
	return it->second;
}

/** @internal @copydoc flush_rule_counts @endinternal */
template <NodeType node>
void flush_rule_counts(report& rep) {
	auto& applies = rule_apply_counts<node>();
	auto& hits = rule_hit_counts<node>();
	for (auto& [name, count] : applies)
		rep.count(name + " applications", count);
	for (auto& [name, count] : hits)
		rep.count(name + " hits", count);
	applies.clear();
	hits.clear();
	rule_count_names<node>().clear();
}

// An index of a head or of a call: a number, a variable less a number (the
// variable itself is less 0), a place that a call leaves empty, or something else,
// an uninterpreted constant.
struct call_index {
	enum kind_t { number, relative, empty, other } kind = other;
	int_t value = 0;   // the number, what is taken off the variable, or left_out
	uint64_t name = 0; // of the variable, or of the constant
	auto operator<=>(const call_index&) const = default;

	static constexpr int_t left_out = -1; // of an empty place, less than any index
};

// The indexes of the reference @p ref, in their order. The variables that a
// head binds are captures (transform_ref_args_to_captures).
template <NodeType node>
std::vector<call_index> indexes_of_ref(tref ref) {
	using tau = tree<node>;
	using tt = tau::traverser;
	std::vector<call_index> out;
	for (auto offset : (tt(ref) | tau::offsets || tau::offset)()) {
		const auto& t = offset[0];
		call_index i;
		if (t.is_integer()) i = { call_index::number, t.get_integer(), 0 };
		else if (t.is(tau::capture))
			i = { call_index::relative, 0, t.data() };
		else if (t.is(tau::shift) && t[0].is(tau::capture))
			i = { call_index::relative, get_payload_int<node>(t[1]),
				t[0].data() };
		else if (t.is(tau::empty_index)) i = { call_index::empty, call_index::left_out, 0 };
		else if (t.has_child()) i.name = t[0].data();
		out.push_back(i);
	}
	return out;
}

// Whether the call @p n itself leaves a place of its index empty, as y[n,](x) does: it
// asks for the fixed point over that index. A call in its arguments has places of its own.
template <NodeType node>
bool has_empty_place(tref n) {
	using tau = tree<node>;
	const tref ref = unwrap_to_ref<node>(n);
	const tref at = ref ? typename tau::traverser(ref) | tau::offsets
		| tau::traverser::ref : nullptr;
	return at && tau::get(at).find_top(is<node, tau::empty_index>);
}

// The place of the index that the fixed point of the call @p n goes over: its first empty
// one, or the only one of a call without brackets.
template <NodeType node>
size_t place_of_rounds(tref n) {
	const auto at = indexes_of_ref<node>(unwrap_to_ref<node>(n));
	return static_cast<size_t>(std::ranges::find(at, call_index::empty, &call_index::kind)
		- at.begin());
}

// The rules @p rs with the rules of each head signature ordered most specific
// first, each signature's rules kept in the places they had among the other
// rules. A head comes first when it has fewer index variables (`f[0]` before
// `f[n]`, `f[n,n]` before `f[n,m]`), then when its arguments hold more of a
// pattern: more nodes other than parameters, plus one for each repeated use of
// a parameter (`p(0)` before `p(x)`, `h(x, x)` before `h(x, y)`). So a head
// comes before every head it is an instance of. Ties keep the order of the
// definitions.
// expansion_rules gives each call to the first of the rules that takes it, so
// of two heads that fit a call the more specific one applies, whatever the
// order in which they were defined.
template <NodeType node>
rewriter::rules order_rules_most_specific_first(const rewriter::rules& rs) {
	using tau = tree<node>;
	using tt = tau::traverser;
	// (index variables, pattern size of the arguments)
	std::vector<std::pair<size_t, size_t>> key(rs.size());
	std::map<rr_sig, std::vector<size_t>> places;
	for (size_t i = 0; i < rs.size(); ++i) {
		tref h = unwrap_to_ref<node>(rs[i].first->get());
		if (!h) continue;
		places[get_rr_sig<node>(h)].push_back(i);
		std::set<uint64_t> indexes;
		for (const auto& o : (tt(h) | tau::offsets || tau::offset)())
			if (o[0].is(tau::capture)) indexes.insert(o[0].data());
		key[i].first = indexes.size();
		// Every node counts except the first occurrence of each parameter.
		std::set<size_t> parameters;
		auto count = [&](auto& self, tref m) -> void {
			const auto& t = tau::get(m);
			++key[i].second;
			if (t.is(tau::capture)) parameters.insert(static_cast<size_t>(t.data()));
			else for (tref c : t.children()) self(self, c);
		};
		for (tref a : second_order::call_arguments<node>(h)) count(count, a);
		key[i].second -= parameters.size();
	}
	rewriter::rules out = rs;
	for (const auto& [sig, at] : places) {
		if (at.size() < 2) continue;
		std::vector<size_t> order = at;
		std::ranges::stable_sort(order, [&key](size_t a, size_t b) {
			if (key[a].first != key[b].first)
				return key[a].first < key[b].first;
			return key[a].second > key[b].second;
		});
		for (size_t k = 0; k < at.size(); ++k) out[at[k]] = rs[order[k]];
	}
	return out;
}

// Whether @p n is a call of a definition: a formula or a term that wraps a
// reference. The application of a quantified function is none.
template <NodeType node>
bool is_definition_call(tref n) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	return (t.is(tau::wff) || t.is(tau::bf)) && t.has_child()
		&& wraps_definition_call<node>(t.first());
}

// The signature of the call @p n of a definition, or none.
template <NodeType node>
std::optional<rr_sig> definition_call_signature(tref n) {
	tref ref = is_definition_call<node>(n) ? unwrap_to_ref<node>(n) : nullptr;
	if (!ref) return {};
	return get_rr_sig<node>(ref);
}

// Free names of a replacement. A capture can stand for the child of a bf
// wrapper. get_free_vars expects the wrapper itself.
template <NodeType node>
std::set<uint64_t> replacement_names(tref n) {
	using tau = tree<node>;
	std::set<uint64_t> names;
	auto collect = [&](tref v) {
		const auto& t = tau::get(v);
		if (t.is(tau::variable) && t.child_is(tau::var_name))
			names.insert(t[0].data());
	};
	use_hooks_guard<node> off(false);
	auto visit = [&](tref m) {
		const auto& t = tau::get(m);
		if (t.is(tau::offsets)) return false;
		if (is_functional_quantifier<node>(m)) {
			tref term = tau::get(tau::bf, m);
			for (tref v : get_free_vars<node>(term)) collect(v);
			return false;
		}
		if (t.is(tau::variable)) {
			collect(m);
			return false;
		}
		if (!t.is(tau::bf) && !t.is(tau::wff)) return true;
		for (tref v : get_free_vars<node>(m)) collect(v);
		return false;
	};
	pre_order<node>(n).visit_unique(visit);
	return names;
}

// A binder in a definition must leave the actual arguments free. A
// binder around the call must leave free names in the definition free.
// Do not change a closed argument merely because a name elsewhere in
// the formula coincides with a binder.
template <NodeType node>
tref avoid_functional_capture(tref root, const std::set<uint64_t>& avoid,
	auto inserts)
{
	using tau = tree<node>;
	if (avoid.empty()) return root;
	auto named = [](tref m) {
		const auto& t = tau::get(m);
		return t.is(tau::variable) && t.child_is(tau::var_name);
	};
	// Internal names cannot be written by a later definition. The
	// printer assigns them readable spellings. Use a local sequence.
	std::set<uint64_t> used;
	size_t next = 0;
	auto fresh = [&]() {
		if (!next) {
			used = avoid;
			for (tref v : tau::get(root).select_all(is<node, tau::var_name>))
				used.insert(tau::get(v).data());
		}
		for (;;) {
			tref v = build_var_name<node>("_bf_" + std::to_string(++next));
			if (used.insert(tau::get(v).data()).second) return v;
		}
	};
	use_hooks_guard<node> off(false);
	auto scope = [&](tref m) {
		const auto& t = tau::get(m);
		if (!is_functional_quantifier<node>(m) || !named(t.first())) return m;
		const auto name = t[0][0].data();
		if (!avoid.contains(name) || !inserts(t, name)) return m;
		tref replacement = fresh();
		auto descend = [&](tref c) {
			const auto& u = tau::get(c);
			if (u.is(tau::offsets) || u.is(tau::io_var)) return false;
			return c == m || !is_functional_quantifier<node>(c)
				|| !named(u.first()) || u[0][0].data() != name;
		};
		auto rename = [&](tref c) {
			const auto& u = tau::get(c);
			if (!named(c) || u[0].data() != name) return c;
			trefs ch = u.get_children();
			ch[0] = replacement;
			return tau::get(u.value, ch);
		};
		return pre_order<node>(m).apply_unique_until_change(rename, descend);
	};
	return post_order<node>(root).apply_unique(scope);
}

// @p body with @p env substituted, as the evaluation builds it at a call.
// An expansion read with the hooks off (the time check of a specification)
// builds the index n-1 of a recursive call as written, and then no call
// ever reaches the base case: each index n-1 that the substitution made
// constant is folded as the shift hook folds it, and a negative one (the
// rule does not apply) gives nullptr, as with the hooks on. An argument without
// a variable or a call gets its value, `{2} - {1}` the value {1}. No other node
// is folded: no read is dropped.
template <NodeType node>
tref instantiate_body(tref body, const subtree_map<node, tref>& env) {
	using tau = tree<node>;
	tref result = rewriter::replace<node>(body, env);
	if (!result || tau::use_hooks) return result;
	auto constant = [](tref n) {
		const auto& t = tau::get(n);
		if (t.is(tau::ref_arg)) return t.get_ba_type() != tau_type_id<node>()
			&& !t.find_top(is<node>({ tau::variable, tau::capture,
				tau::ref }));
		return t.is(tau::shift) && (t.child_is(tau::integer)
			|| t.child_is(tau::num));
	};
	subtree_map<node, tref> folded;
	for (tref s : tau::get(result).select_top(constant)) {
		tref f;
		{
			use_hooks_guard<node> hooks_on(true);
			f = tau::reget(s);
		}
		if (!f) return nullptr;
		if (f != s) folded.emplace(s, f);
	}
	return folded.empty() ? result : rewriter::replace<node>(result, folded);
}

// -----------------------------------------------------------------------------
// Which rule takes a call

// What the arguments of a call say to a rule whose head has the shape of the
// call.
enum class rule_fit {
	no,    // the head repeats a parameter at arguments that differ
	takes, // the call is the rule's
	waits, // told once the calls in the arguments are written out
	open   // the arguments are equal for some values of theirs and not for all, or
	       // a letter of the head stands at a constant, `f[<:c>](x)`
};

// Whether the arguments of each of @p pairs, at which a head repeats a parameter, are
// equal: for every value of what they read (true), for none (false), or for
// some (no value). A head `h(x, x)` takes the call where they are equal, by
// their meaning and not by their text: a call is short for its body, so
// `h(f(0), 0)` is `h(0, 0)` under `f(z) := z`, and a text would tell the two
// apart, or would depend on what is written out first. When every comparison
// can be written, @p guard gets their conjunction. In normalizer.tmpl.h.
template <NodeType node>
std::optional<bool> arguments_equal(
	const std::vector<std::pair<tref, tref>>& pairs, tref* guard);

template <NodeType node>
static tref with_call_part(tref call, tref part);
template <NodeType node>
tref with_arguments(tref call, auto&& value);

// The rules of an expansion, by the calls they take.
//
// rule_of compares all matching heads by specificity. Check the name,
// types, usable indexes and equality in value of repeated parameters.
// The first definition wins a tie between distinct matching heads
// (order_rules_most_specific_first).
template <NodeType node>
struct expansion_rules {
	using tau = tree<node>;

	// What `r[n](x, y) := r[n-1](y, x)` says: only its own call, @ref step below, at
	// arguments that no index, call or binder stands in. N steps are N times one map of
	// the arguments, and the body for 2k steps is the one for k put into itself.
	struct repeated_map {
		tref index;               // the letter of the head
		int_t step;
		std::vector<int_t> others; // the numbers that have a rule of their own
		mutable std::vector<htref> bodies{}; // for 1, 2, 4, ... steps, as asked for
	};

	// a rule, whether its body binds a function variable, and the names free
	// in the body: what a substitution has to keep apart
	struct entry {
		rewriter::rule rule;
		bool binds;
		std::set<uint64_t> free_names;
		std::optional<repeated_map> repeats = {};

		explicit entry(const rewriter::rule& r) : rule(r) {
			const auto& body = tau::get(r.second->get());
			binds = body.find_top(is_functional_quantifier<node>) != nullptr;
			if (body.find_top(is<node, tau::variable>))
				free_names = replacement_names<node>(r.second->get());
		}
	};

	// The rule that takes a call, and its body at the arguments.
	struct taker {
		rule_fit fit = rule_fit::no;
		size_t rule = 0;
		tref body = nullptr;
	};

	explicit expansion_rules(const rewriter::rules& rs)
		: ordered(order_rules_most_specific_first<node>(rs))
	{
		rules.reserve(ordered.size());
		for (const auto& r : ordered) {
			const size_t i = rules.size();
			rules.emplace_back(r);
			partial |= holds_partial_cast<node>(r.second->get());
			tref h = unwrap_to_ref<node>(r.first->get());
			if (!h) { anywhere.push_back(i); continue; }
			const rr_sig sig = get_rr_sig<node>(h);
			by_call[sig].push_back(i);
			// A call without an index of a relation that has one asks for
			// its fixed point, unless a definition without an index stands
			// beside it, which was stated later (definition_places). Of
			// relations of one name that differ in the number of their
			// indexes the one with the fewest is meant.
			if (sig.offset_arity == 0) continue;
			indexed = true;
			rr_sig call = sig;
			call.offset_arity = 0;
			auto [it, fresh] = fixed_points.emplace(call, sig);
			if (!fresh && sig.offset_arity < it->second.offset_arity)
				it->second = sig;
		}
		std::erase_if(fixed_points, [this](const auto& f) {
			return by_call.contains(f.first); });
		for (entry& e : rules) find_repeated_map(e);
	}

	// The rules that may take @p n: those of its name, number of indexes and
	// number of arguments. A fixed point is calculated and not written out.
	const std::vector<size_t>& candidates(tref n) const {
		const auto sig = definition_call_signature<node>(n);
		if (!sig || (sig->offset_arity && has_empty_place<node>(n))) return anywhere;
		const auto it = by_call.find(*sig);
		return it == by_call.end() ? anywhere : it->second;
	}

	// The relation whose fixed point the call @p n asks for: one without an index, or with
	// an empty place in it. nullptr for any other call.
	const rr_sig* fixed_point(tref n) const {
		const rr_sig sig = get_rr_sig<node>(n);
		if (!sig.offset_arity) {
			const auto it = fixed_points.find(sig);
			return it == fixed_points.end() ? nullptr : &it->second;
		}
		const auto it = has_empty_place<node>(n) ? by_call.find(sig) : by_call.end();
		return it == by_call.end() ? nullptr : &it->first;
	}

	// The reference in the head of the rule @p i, or nullptr where that wraps none.
	tref head_of(size_t i) const { return unwrap_to_ref<node>(rules[i].rule.first->get()); }

	bool holds_fpcall(tref fm) const {
		return indexed && tau::get(fm).find_top([this](tref n) {
			return is<node, tau::ref>(n) && fixed_point(n); });
	}

	using slot = std::pair<rr_sig, size_t>;
	// The parameters whose value can matter. One that stands in an argument of a call does
	// only where that place is one of them, and so on through the calls between. Head tests,
	// indexes and unresolved calls count as uses. @p tested gets those of them that a head
	// can test, also behind calls inside the arguments of a call.
	std::set<slot> observed_arguments(std::set<slot>* tested = nullptr) const {
		// A place where a parameter stands, with the arguments around it, the outermost first.
		// A call without an index is written out: what stands in it is a use by itself.
		struct argument { slot of; bool indexed; };
		struct place { slot parameter; std::vector<argument> through; };
		std::vector<place> places;
		std::vector<slot> heads;
		for (const auto& [head, body] : ordered) {
			poll_limits();
			const tref h = unwrap_to_ref<node>(head->get());
			if (!h) continue;
			const rr_sig sig = get_rr_sig<node>(h);
			if (!sig.arg_arity) continue;
			const auto params = second_order::call_arguments<node>(h);
			std::map<uint64_t, size_t> positions;
			bool pattern = false;
			for (size_t j = 0; j < params.size(); ++j) {
				const auto& a = tau::get(params[j]);
				if (!a.child_is(tau::capture)) {
					pattern = true;
					heads.emplace_back(sig, j);
					continue;
				}
				if (auto [at, fresh] = positions.emplace(a[0].data(), j); !fresh) {
					heads.emplace_back(sig, at->second);
					heads.emplace_back(sig, j);
				}
			}
			// A pattern can use any parameter. Only its own position
			// and repeated parameters are tested by the head.
			if (pattern) for (size_t j = 0; j < sig.arg_arity; ++j) places.push_back({ { sig, j }, {} });
			auto note = [&](tref n, const std::vector<argument>& through) {
				if (n) for (tref x : tau::get(n).select_top(is<node, tau::capture>))
					if (auto i = positions.find(tau::get(x).data()); i != positions.end())
						places.push_back({ { sig, i->second }, through });
			};
			note(tau::get(h).find_top(is<node, tau::offsets>), {});
			std::vector<std::pair<tref, std::vector<argument>>> parts{ { body->get(), {} } };
			while (!parts.empty()) {
				const auto [part, through] = std::move(parts.back());
				parts.pop_back();
				for (tref n : tau::get(part).select_top([](tref x) {
					return is<node, tau::capture>(x) || is_definition_call<node>(x); })) {
					if (is<node, tau::capture>(n)) {
						note(n, through);
						continue;
					}
					const tref ref = unwrap_to_ref<node>(n);
					const rr_sig* rounds = ref ? fixed_point(ref) : nullptr;
					const auto to = rounds ? std::optional<rr_sig>(*rounds)
						: definition_call_signature<node>(n);
					const bool known = to && by_call.contains(*to);
					const bool indexed = known && to->offset_arity;
					note(indexed ? tau::get(ref).find_top(is<node, tau::offsets>) : n, through);
					if (!ref) continue;
					if (indexed) for (tref c : tau::get(ref).get_children())
						if (is<node, tau::fp_fallback>(c)) note(c, through);
					const auto args = second_order::call_arguments<node>(ref);
					for (size_t j = 0; j < args.size(); ++j) {
						parts.emplace_back(args[j], through);
						if (known) parts.back().second.push_back({ { *to, j }, indexed });
					}
				}
			}
		}
		// Everything that the steps @p from lead to, one after the other, from what is @p pending.
		auto reached = [](std::vector<slot> pending, auto&& from) {
			std::set<slot> found;
			while (!pending.empty()) {
				poll_limits();
				const slot at = pending.back();
				pending.pop_back();
				if (found.insert(at).second) from(at, pending);
			}
			return found;
		};
		std::map<slot, std::vector<size_t>> around;
		std::vector<size_t> closed(places.size());
		std::vector<slot> open = heads;
		for (size_t i = 0; i < places.size(); ++i) {
			std::set<slot> through;
			for (const auto& a : places[i].through) if (a.indexed) through.insert(a.of);
			for (const slot& s : through) around[s].push_back(i);
			if (!(closed[i] = through.size())) open.push_back(places[i].parameter);
		}
		const std::set<slot> used = reached(std::move(open), [&](const slot& at, auto& pending) {
			for (size_t i : around[at])
				if (!--closed[i]) pending.push_back(places[i].parameter);
		});
		if (tested) {
			// A head tests the value of the argument, so what stands in it counts, unless a
			// call between ignores its place or one around them all is never asked for.
			std::map<slot, std::vector<slot>> tests;
			for (const auto& [parameter, through] : places)
				if (std::ranges::all_of(through, [&](const argument& a) {
					return used.contains(a.of); }))
						for (const auto& a : through) tests[a.of].push_back(parameter);
			*tested = reached(std::move(heads), [&](const slot& at, auto& pending) {
				const auto& next = tests[at];
				pending.insert(pending.end(), next.begin(), next.end());
			});
		}
		return used;
	}

	// Substitution uses the child of a bf. Equality compares the whole
	// typed arguments, even when a parameter also names an index.
	struct match {
		subtree_map<node, tref> env;
		std::vector<std::pair<tref, tref>> equated;

		bool has_shape(tref p, tref n) {
			subtree_map<node, tref> argument;
			return has_shape(p, n, argument);
		}

		bool has_shape(tref p, tref n, subtree_map<node, tref>& argument) {
			const auto& pt = tau::get(p);
			const auto& nt = tau::get(n);
			if (!(pt.value == nt.value)
				|| pt.children_size() != nt.children_size()) return false;
			for (size_t i = 0; i != pt.children_size(); ++i) {
				tref pc = pt.child(i), nc = nt.child(i);
				const auto& c = tau::get(pc);
				if (c.is(tau::capture)) {
					auto [it, fresh] = env.emplace(pc, nc);
					const bool same = fresh || tau::subtree_equals(it->second, nc);
					if (pt.is(tau::bf)) {
						auto [first, added] = argument.emplace(pc, n);
						if (!same && !added) equated.emplace_back(first->second, n);
					} else if (!same) return false;
					else if (tau::get(nc).find_top(is<node, tau::uconst_name>))
						equated.emplace_back(pc, nc);
				} else if (!tau::subtree_equals(pc, nc)) {
					// Internal rewrite rules can have a closed term in the head.
					if (pt.is(tau::ref_arg) && c.is(tau::bf)
						&& c.value == tau::get(nc).value
						&& !c.find_top(is<node, tau::capture>))
							equated.emplace_back(pc, nc);
					else if (!has_shape(pc, nc, argument)) return false;
				}
			}
			return true;
		}
	};

	// The rule that takes @p call, or why none does yet: `waits` and `open` name
	// the first rule that the arguments leave in doubt. @p build gives the body of
	// a rule for what its variables stand for, or nullptr at an index from which it
	// would step back below 0, where the rule says nothing. A round
	// (@p branches) can keep the head tests in the value, in priority
	// order, if a head covers the remaining tuples.
	template <typename build_t>
	taker rule_of(tref call, const std::vector<size_t>& choices, build_t&& build,
		const std::function<tref(tref)>& value = {},
		std::vector<size_t>* branches = nullptr) const
	{
		std::vector<std::pair<tref, tref>> cases;
		for (size_t i : choices) {
			match m;
			if (!m.has_shape(rules[i].rule.first->get(), call)) continue;
			tref body = build(rules[i], m.env);
			if (!body) continue;
			// A repeated parameter compares values. The body above still
			// gets the arguments as written, including all their reads.
			if (!m.equated.empty() && value) for (auto& [a, b] : m.equated) {
				a = value(a);
				b = value(b);
			}
			tref guard = nullptr;
			const rule_fit fit = fits(m.equated, branches ? &guard : nullptr);
			if (fit == rule_fit::no) continue;
			if (fit == rule_fit::open && guard) {
				branches->push_back(i);
				if (tau::get(call).is(tau::bf)) {
					// A test in the result algebra can stay under its
					// binders. With several atoms, bitwise agreement
					// need not mean equality of the two arguments.
					const size_t type = tau::get(body).get_ba_type();
					if (!tau::use_hooks || !(pack_type_is_two_element<node>(type)
						|| pack_modular_width<node>(type) == 1)) return { fit, i, body };
					guard = tau::_1(type);
					for (const auto& [a, b] : m.equated) {
						if (tau::get(a).get_ba_type() != type
							|| tau::get(b).get_ba_type() != type) return { fit, i, body };
						guard = tau::build_bf_and(guard,
							tau::build_bf_neg(tau::build_bf_xor(a, b)));
					}
				}
				cases.emplace_back(guard, body);
				continue;
			}
			if (fit == rule_fit::takes)
				for (const auto& [guard, yes] : cases | std::views::reverse)
					body = tau::get(call).is(tau::wff)
						? tau::build_wff_conditional(guard, yes, body)
						: tau::build_bf_or(tau::build_bf_and(guard, yes),
							tau::build_bf_and(tau::build_bf_neg(guard), body));
			return { fit, i, body };
		}
		if (!cases.empty()) return { rule_fit::open, branches->front() };
		return {};
	}
	// Which rule takes @p call. The body is built only to see whether the
	// rule has one at the index of the call: its bound variables are not kept
	// apart from those of the arguments, so it is given to nobody.
	taker taker_of(tref call) const {
		taker x = rule_of(call, candidates(call), [](const entry& e, const auto& env) {
			return instantiate_body<node>(e.rule.second->get(), env); });
		x.body = nullptr;
		return x;
	}
	rule_fit fit_of(tref call) const { return taker_of(call).fit; }

	// Fix just the indexes. Arguments still belong to the caller,
	// so the body keeps its parameters even at a known number.
	taker at_index(tref call) const {
		const tref index = tau::get(unwrap_to_ref<node>(call)).find_top(is<node, tau::offsets>);
		if (!index || tau::get(index).find_top(is<node>({ tau::capture, tau::empty_index })))
			return { rule_fit::open };
		return rule_of(call, candidates(call), [](const auto& e, const auto& env) {
			subtree_map<node, tref> numbers;
			const auto& head = tau::get(e.rule.first->get());
			for (tref at : head.select_top(is<node, tau::offsets>))
				for (tref n : tau::get(at).select_all(is<node, tau::capture>))
					numbers.emplace(n, env.at(n));
			use_hooks_guard<node> hooks_off(false);
			return instantiate_body<node>(e.rule.second->get(), numbers);
		});
	}

	// The body of the rule @p e, at the index in @p env, for as many steps at once as a
	// power of two takes without passing a number that has a rule of its own. nullptr
	// where that is one step only, or none is known to end them.
	tref body_for_steps(const entry& e, const subtree_map<node, tref>& env) const {
		if (!e.repeats || !tau::use_hooks || pack_widening_active<node>()) return nullptr;
		const auto at = env.find(e.repeats->index);
		if (at == env.end() || !tau::get(at->second).is_integer()) return nullptr;
		const int_t from = tau::get(at->second).get_integer(), step = e.repeats->step;
		int_t steps = 0;
		for (int_t to : e.repeats->others) if (to < from && (from - to) % step == 0)
			steps = steps ? std::min(steps, (from - to) / step) : (from - to) / step;
		if (steps < 2) return nullptr;
		auto& bodies = e.repeats->bodies;
		if (bodies.empty()) bodies.push_back(e.rule.second);
		while (steps >> bodies.size()) {
			check_limits();
			bodies.push_back(tau::geth(twice(e, bodies.back()->get(),
				step * (int_t{ 1 } << bodies.size()))));
		}
		return bodies[static_cast<size_t>(std::bit_width(
			static_cast<size_t>(steps))) - 1]->get();
	}

	// Whether @p argument holds no call that still gets a value, and no
	// parameter of the rule whose body it stands in.
	bool is_written_out(tref argument) const {
		return !tau::get(argument).find_top([this](tref n) {
			if (tau::get(n).is(tau::capture)) return true;
			return is_definition_call<node>(n) && (fixed_point(n)
				|| fit_of(n) != rule_fit::no);
		});
	}

	bool partial = false, indexed = false; // whether a rule has an index
	std::vector<entry> rules; // the most specific first
	rewriter::rules ordered;  // the same, as the key of a cache
	std::unordered_map<rr_sig, std::vector<size_t>> by_call;
	std::vector<size_t> anywhere; // heads that wrap no reference
	// The indexed relation whose fixed point a call without an index asks for,
	// by the signature of the call. A call with an empty place names its own (fixed_point).
	std::unordered_map<rr_sig, rr_sig> fixed_points;

private:
	// Whether the rule @p e repeats a map: the one rule of its relation for all numbers
	// but some, and nothing but its own call further down.
	void find_repeated_map(entry& e) {
		const tref head = e.rule.first->get(), body = e.rule.second->get();
		const tref own = unwrap_to_ref<node>(head), call = unwrap_to_ref<node>(body);
		if (!own || !call || has_fallback<node>(call) || holds_partial_cast<node>(body))
			return;
		const rr_sig sig = get_rr_sig<node>(own);
		if (sig.offset_arity != 1 || get_rr_sig<node>(call) != sig) return;
		const call_index letter = indexes_of_ref<node>(own).front();
		const call_index below = indexes_of_ref<node>(call).front();
		if (letter.kind != call_index::relative || letter.value || below.value < 1
			|| below.kind != call_index::relative || below.name != letter.name) return;
		std::vector<int_t> numbers;
		const std::vector<size_t>& cases = by_call.at(sig);
		for (size_t i : cases) {
			const call_index at = indexes_of_ref<node>(head_of(i)).front();
			if (at.kind == call_index::number) numbers.push_back(at.value);
			else if (&rules[i] != &e) return;
		}
		if (numbers.empty()) return;
		match m;
		if (!m.has_shape(head, body) || m.env.size() != sig.arg_arity + 1) return;
		const tref n = tau::get(tau::get(own).find_top(is<node, tau::offset>)).first();
		for (const auto& [parameter, argument] : m.env)
			if (!tau::subtree_equals(parameter, n)
				&& tau::get(argument).find_top([n](tref x) {
					return is<node>(x, { tau::ref, tau::application })
						|| is_functional_quantifier<node>(x)
						|| tau::subtree_equals(x, n); })) return;
		e.repeats = repeated_map{ n, below.value, std::move(numbers) };
	}

	// The body @p body of the rule @p e for some steps put into itself, @p below the index
	// of the head. Sums are folded, x + {1} twice is x + {2}. A product of letters is not:
	// the 2^n factors of x * x put n times into itself are n shared nodes. Nor is a term
	// that would lose a letter, as x * {2} does after 16 steps in 16 bits: the call may
	// put a read there, and a comparison without its step has no value.
	static tref twice(const entry& e, tref body, int_t below) {
		const auto letter = is<node>({ tau::capture, tau::variable });
		auto multiplies = [&letter](tref x) {
			const auto& t = tau::get(x);
			return t.is(tau::bf_mul) && t[0].find_top(letter) && t[1].find_top(letter);
		};
		auto folded = [&](tref argument, size_t) {
			const auto& t = tau::get(argument);
			if (t.find_top(multiplies)) return argument;
			const tref f = normalize_arith<node>(argument, [](tref x) { return x; });
			return tau::get(f).select_top(letter).size() == t.select_top(letter).size()
				? f : argument;
		};
		match m;
		m.has_shape(e.rule.first->get(), body);
		const tref index = e.repeats->index;
		m.env.erase(index);
		const tref call = with_arguments<node>(
			rewriter::replace<node>(body, m.env), folded);
		return with_call_part<node>(call, tau::get(tau::offsets, tau::get(tau::offset,
			tau::get(tau::shift, index, tau::get_num(static_cast<uint64_t>(below))))));
	}

	rule_fit fits(std::vector<std::pair<tref, tref>>& pairs, tref* guard) const {
		if (pairs.empty()) return rule_fit::takes;
		bool unknown_index = false;
		const auto waiting = std::erase_if(pairs, [&](const auto& pair) {
			unknown_index |= tau::get(pair.first).is(tau::capture);
			return !is_written_out(pair.first) || !is_written_out(pair.second);
		});
		// A contradiction decides even with arguments still to come.
		const auto equal = arguments_equal<node>(pairs,
			waiting || unknown_index ? nullptr : guard);
		if (equal == false) return rule_fit::no;
		if (unknown_index) return rule_fit::open;
		if (waiting) return rule_fit::waits;
		return equal ? rule_fit::takes : rule_fit::open;
	}
};

// The expansion_rules of @p rs.
template <NodeType node>
std::shared_ptr<const expansion_rules<node>> rules_of(const rewriter::rules& rs) {
	using table_t = std::shared_ptr<const expansion_rules<node>>;
#ifdef TAU_CACHE
	// callers (the bit blasting rules of a width, say) apply the same rule set
	// over and over: make its table once
	using cache_t = std::map<rewriter::rules, table_t>;
	static cache_t& cache = tree<node>::template create_cache<cache_t>();
	if (auto it = cache.find(rs); it != cache.end()) return it->second;
#endif // TAU_CACHE
	table_t table = std::make_shared<const expansion_rules<node>>(rs);
#ifdef TAU_CACHE
	cache.emplace(rs, table);
#endif // TAU_CACHE
	return table;
}

// What one round of an expansion made of a formula.
struct expansion_round {
	// the formula with each call that a rule takes replaced by the body of the
	// rule, or the formula itself where no rule takes a call
	tref fm = nullptr;
	// whether a rule took a call, also one whose body is the call again
	bool took = false;
	// the first call whose arguments leave open which rule takes it, if any
	tref open = nullptr;
	// the rules that a call was held against, and those that took one
	std::vector<size_t> tried, hit;

	void finish() {
		for (auto* of : { &tried, &hit }) {
			std::ranges::sort(*of);
			of->erase(std::ranges::unique(*of).begin(), of->end());
		}
	}

	template <NodeType node>
	void count(const expansion_rules<node>& rules) const {
		if (!rule_counting) return;
		for (size_t i : tried) ++rule_apply_counts<node>()[
			rule_count_name<node>(rules.rules[i].rule)];
		for (size_t i : hit) ++rule_hit_counts<node>()[
			rule_count_name<node>(rules.rules[i].rule)];
	}

	void for_each_tref(const auto& f) const {
		f(fm);
		if (open) f(open);
	}
};

// A substitution can leave a constant under a binder. Construction alone
// keeps the binder, since a caller can still need the formula as written.
template <NodeType node>
inline tref fold_constant_scope(tref fm) {
	if (!is_child_quantifier<node>(fm)) return fm;
	const tref body = tree<node>::get(fm)[0].second();
	const auto& t = tree<node>::get(body);
	return t.equals_T() || t.equals_F() ? body : fm;
}

// One round: every call of @p subject is held against the rules once, those in
// the arguments of another first.
template <NodeType node>
struct expansion_pass {
	using tau = tree<node>;
	using entry = typename expansion_rules<node>::entry;
	const expansion_rules<node>& rules;
	expansion_round& round;
	subtree_map<node, tref> changes;
	// the names a body brought in free, by the call it was brought in for
	subtree_map<node, std::set<uint64_t>> brought;
	// whether a binder of the subject can catch one
	bool binders = false;
	// whether a node could not be built again: the formula is left as it is
	bool failed = false;
	// each body with its bound variables out of the way (body_apart)
	std::map<const entry*, tref> bodies;
	int_t largest_id = 0;
	// What is known of a call beside the rules: no value leaves it to them. Its value
	// is the body of @p value, whose head stands at @p as; without one the call stays.
	struct told {
		const entry* value = nullptr;
		tref as = nullptr;
	};
	std::function<std::optional<told>(tref call)> tell;
	// When writing out calls the construction hooks are off.
	std::function<tref(tref)> argument_value;

	expansion_pass(const expansion_rules<node>& rules, expansion_round& round)
		: rules(rules), round(round) {}

	// @p subject with every call that a rule takes replaced.
	tref operator()(tref subject) {
		largest_id = find_biggest_var_id<node>(subject);
		binders = tau::get(subject).find_top(is_functional_quantifier<node>)
			!= nullptr;
		tref result = walk(subject);
		if (brought.empty()) return result;
		// A signature alone says nothing about which rule took a call.
		// Record what was brought in during the ordinary pass, then repeat
		// it only if a binder of the subject stands over a free name of a
		// definition. Never try to recover a captured name from the
		// simplified result.
		std::set<uint64_t> names;
		for (const auto& [_, free] : brought)
			names.insert(free.begin(), free.end());
		tref apart = avoid_functional_capture<node>(subject, names,
			[this](const tau& t, uint64_t name) {
				return t.find_top([&](tref c) {
					auto it = brought.find(c);
					return it != brought.end()
						&& it->second.contains(name);
				}) != nullptr;
			});
		if (apart == subject) return result;
		binders = false;
		return walk(apart);
	}

	// The rule that takes the call @p call alone, and its body there. Calls taken by
	// one pass get the bound variables of a rule under the same ids.
	typename expansion_rules<node>::taker rule_of(tref call, bool record = false,
		std::vector<size_t>* branches = nullptr) {
		largest_id = std::max(largest_id, find_biggest_var_id<node>(call));
		return take(call, rules.candidates(call), record, [this](const entry& e,
			const auto& env) { return instantiate_body<node>(body_apart(e, env), env); },
			branches);
	}

private:
	typename expansion_rules<node>::taker take(tref call,
		const std::vector<size_t>& choices, bool record, auto&& build,
		std::vector<size_t>* branches = nullptr)
	{
		const auto taken = rules.rule_of(call, choices, build, argument_value, branches);
		if (record) {
			round.tried.insert(round.tried.end(), choices.begin(), choices.end());
			if (taken.fit == rule_fit::takes) {
				if (branches) round.hit.insert(round.hit.end(), branches->begin(), branches->end());
				round.hit.push_back(taken.rule);
			}
		}
		return taken;
	}

	tref walk(tref root) {
		changes.clear();
		brought.clear();
		auto visit = [this](tref m) { return replace(m); };
		post_order<node>(root).search_unique(visit);
		return get_cached<node>(root, changes);
	}

	bool replace(tref m) {
		if (changes.contains(m)) return true;
		const auto& t = tau::get(m);
		trefs ch;
		for (tref c : t.children()) ch.push_back(get_cached<node>(c, changes));
		// tau::get would also give an untyped parent the type of its child
		tref rebuilt = lcrs_tree<node>::get(t.value, ch);
		if (!rebuilt) {
			failed = true;
			return false;
		}
		if (tau::use_hooks && t.is(tau::wff))
			rebuilt = fold_constant_scope<node>(rebuilt);
		changes[m] = rebuilt;
		subtree_map<node, tref> at;
		tref body = nullptr;
		const entry* by = nullptr;
		auto build = [&](const entry& rule, auto& env) {
			// a value that is told can stand at a step between
			body = tell ? nullptr : rules.body_for_steps(rule, env);
			if (!body) body = body_apart(rule, env);
			tref result = instantiate_body<node>(body, env);
			if (binders && !rule.free_names.empty()) at = std::move(env);
			return result;
		};
		if (const auto known = tell && is_definition_call<node>(rebuilt)
			? tell(rebuilt) : std::nullopt)
		{
			by = known->value;
			if (!by) return true;
			typename expansion_rules<node>::match match;
			if (!match.has_shape(by->rule.first->get(), known->as)) return true;
			changes[m] = build(*by, match.env);
		} else {
			const auto& candidates = rules.candidates(rebuilt);
			if (candidates.empty()) return true;
			// An argument just expanded can require a domain check at
			// this call before the body moves or discards the argument.
			if (rules.partial && !tau::subtree_equals(m, rebuilt)) return true;
			const auto taken = take(rebuilt, candidates, true, build);
			if (taken.fit == rule_fit::open && !round.open)
				round.open = rebuilt;
			if (taken.fit != rule_fit::takes) return true;
			by = &rules.rules[taken.rule];
			changes[m] = taken.body;
		}
		round.took = true;
		if (binders && !by->free_names.empty()) {
			auto names = brought_names(body, at, changes[m], by->free_names);
			if (!names.empty()) brought.emplace(m, std::move(names));
		}
		return true;
	}

	// The body of @p rule to put @p env in. A definition body carries
	// bound-variable ids numbered per formula (canonize_quantifier_ids), so
	// the body's `ex 1` and a call site's `all 1` are the same name: splicing
	// the body in as it stands would capture the argument. Its ids are moved
	// above every id in use (the result is renumbered once the expansion has
	// settled), and a binder of a function variable that an argument holds is
	// renamed.
	tref body_apart(const entry& rule, const subtree_map<node, tref>& env) {
		auto [it, fresh] = bodies.try_emplace(&rule, rule.rule.second->get());
		if (fresh)
			if (const int_t own = find_biggest_var_id<node>(it->second)) {
				it->second = shift_bound_var_ids<node>(it->second,
					largest_id);
				largest_id += own;
			}
		if (!rule.binds) return it->second;
		std::set<uint64_t> names;
		subtree_map<node, std::set<uint64_t>> by_parameter;
		for (auto [param, arg] : env) {
			auto ns = replacement_names<node>(arg);
			names.insert(ns.begin(), ns.end());
			by_parameter.emplace(param, std::move(ns));
		}
		return avoid_functional_capture<node>(it->second, names,
			[&](const tau& t, uint64_t name) {
				return t.find_top([&](tref c) {
					if (!tau::get(c).is(tau::capture)) return false;
					auto it = by_parameter.find(c);
					return it != by_parameter.end()
						&& it->second.contains(name);
				}) != nullptr;
			});
	}

	// The names of @p free_names that @p result, the body @p body at @p env,
	// holds from the body. A name from an argument may also occur free in the
	// definition. Separate those occurrences before construction can fold
	// y ^ y to 0. Mark only the argument, so a surviving y is from the body.
	// For k(b,a) := (b & (a ^ y)) | b', k(0,y) needs no renaming
	// and k(1,y) does. Neither a list of actual arguments nor the
	// simplified result alone distinguishes these cases.
	static std::set<uint64_t> brought_names(tref body,
		const subtree_map<node, tref>& env, tref result,
		const std::set<uint64_t>& free_names)
	{
		subtree_map<node, tref> probe;
		{
			use_hooks_guard<node> off(false);
			auto mark = [&](tref m) {
				const auto& t = tau::get(m);
				if (!t.is(tau::variable) || !t.child_is(tau::var_name)
					|| !free_names.contains(t[0].data())) return m;
				trefs ch = t.get_children();
				ch[0] = build_var_name<node>("_bf_arg_" + std::to_string(t[0].data()));
				return tau::get(t.value, ch);
			};
			auto visit = [](tref m) {
				const auto& t = tau::get(m);
				return !t.is(tau::offsets) && !t.is(tau::io_var);
			};
			for (const auto& [param, arg] : env) {
				tref marked = pre_order<node>(arg)
					.apply_unique_until_change(mark, visit);
				if (marked == arg) continue;
				if (probe.empty()) probe = env;
				probe[param] = marked;
			}
		}
		if (!probe.empty()) {
			result = rewriter::replace<node>(body, probe);
			if (!result) return free_names;
		}
		std::set<uint64_t> names = replacement_names<node>(result);
		std::erase_if(names, [&free_names](uint64_t name) {
			return !free_names.contains(name); });
		return names;
	}
};

// Replace a symbol, an index list or an argument list on this call
// alone. A nested call in an argument or fallback can have the same part.
template <NodeType node>
static tref with_call_part(tref call, tref part) {
	using tau = tree<node>;
	const auto& ref = tau::get(unwrap_to_ref<node>(call));
	trefs ch = ref.get_children();
	const auto at = std::ranges::find_if(ch, [type = tau::get(part).get_type()](tref c) {
		return tau::get(c).is(type); });
	if (at != ch.end()) *at = part;
	else ch.insert(ch.begin() + 1, part); // an index behind the name that has none
	const subtree_map<node, tref> changes{
		{ ref.get(), tau::get(ref.value, ch, ref.right_sibling()) } };
	return rewriter::replace<node>(call, changes);
}

// The wrapped reference @p call with each argument replaced by what @p value gives
// for it and its type, or nullptr where that is one.
template <NodeType node>
tref with_arguments(tref call, auto&& value) {
	using tau = tree<node>;
	using tt = tau::traverser;
	tref args = tt(call) | tt::only_child | tau::ref | tau::ref_args | tt::ref;
	if (!args) return call;
	trefs values;
	for (size_t k = 0; k != tau::get(args).children_size(); ++k) {
		const auto& arg = tau::get(args)[k];
		tref v = value(arg.first(), arg.get_ba_type());
		if (!v) return nullptr;
		values.push_back(build_ref_arg<node>(arg.get(), v));
	}
	return with_call_part<node>(call, tau::get(tau::ref_args, values));
}

// One round of the expansion of @p n by @p rules (expansion_pass).
template <NodeType node>
expansion_round expand_once(const expansion_rules<node>& rules, tref n) {
	using tau = tree<node>;
	expansion_round round;
	round.fm = n;
	// most formulas hold no call
	if (rules.rules.empty() || (rules.anywhere.empty()
		&& !tau::get(n).find_top(is_definition_call<node>))) return round;
#ifdef TAU_CACHE
	// The round builds nodes by ordinary construction, whose hooks fold, those of
	// an algebra that can widen a value too: identical arguments put into x = y
	// make it T only when the caller enables hooks.
	using cache_t = std::map<std::tuple<rewriter::rules, tref, bool, bool>,
		expansion_round>;
	static cache_t& cache = tau::template create_cache<cache_t>();
	const std::tuple<rewriter::rules, tref, bool, bool> key{ rules.ordered, n,
		pack_widening_active<node>(), tau::use_hooks };
	if (auto it = cache.find(key); it != cache.end()) {
		it->second.count(rules);
		return it->second;
	}
#endif // TAU_CACHE
	{
		expansion_pass<node> pass(rules, round);
		// A round in which no rule takes a call leaves the formula as it
		// was: the pass only builds its nodes again.
		tref result = pass(n);
		if (pass.failed) round.took = false;
		if (round.took) round.fm = result;
	}
	round.finish();
	round.count(rules);
	if (round.took) for (size_t i : round.hit)
		LOG_DEBUG << "Rule " << LOG_RULE(rules.rules[i].rule)
			<< " took a call of " << LOG_FM(n);
#ifdef TAU_CACHE
	// a call left open where its arguments were not compared in time is
	// held against the rules again
	if (time_budget_exhausted().empty()) cache.emplace(key, round);
#endif // TAU_CACHE
	return round;
}

/** @internal @copydoc nso_rr_apply(const rewriter::rules&, tref) @endinternal */
template <NodeType node>
tref nso_rr_apply(const rewriter::rules& rs, tref n) {
	return rs.empty() ? n : expand_once<node>(*rules_of<node>(rs), n).fm;
}

/** @internal @copydoc nso_rr_apply(const rewriter::rule&, const tref&) @endinternal */
template <NodeType node>
tref nso_rr_apply(const rewriter::rule& r, const tref& n) {
	return nso_rr_apply<node>(rewriter::rules{ r }, n);
}

// The error at @p call, of which the arguments or a constant index leave open which
// rule takes it (rule_fit::open).
template <NodeType node>
result<tref> rule_depends_on_values(tref call) {
	using tau = tree<node>;
	result<tref> r;
	const tref indexes = tau::get(call).find_top(is<node, tau::offsets>);
	if (indexes && tau::get(indexes).find_top(is<node, tau::uconst_name>))
		return r.with_error(code::unsupported_operation,
			"the index of this call is a constant whose value is not known, "
			"so no rule of its definition is taken for it; write the index "
			"as a number, as in f[3](x)",
			{{label::value, truncate_for_message(TAU_TO_STR(call))}});
	return r.with_error(code::unsupported_operation,
		"which definition rule applies to this call depends on the "
		"values of its arguments: a head of its definition repeats a "
		"parameter and takes the call where the two arguments are "
		"equal, and these are equal for some values only; write the "
		"heads with distinct parameters only and put the case split in "
		"the body (h(x, y) := (x = y && ...) || (x != y && ...))",
		{{label::value, truncate_for_message(TAU_TO_STR(call))}});
}

template <NodeType node>
result<tref> expand_until_settled(const expansion_rules<node>& rules, tref fm,
	bool keep_open = false);

// A term has no conditional on a formula. Carry the choice to the
// enclosing formula, sharing the guard across calls and nested rounds.
struct term_branch { tref guard, yes = nullptr; };

// What the rounds hold of comparisons that lack a sample. Where a recursive
// call brings independent copies of one, which reads @p read, one free
// variable selects the two bounds of each row (with_round_bounds).
struct missing_in_rounds {
	tref variable = nullptr, read = nullptr;
	// what stands for each missing sample, by its name: the comparison as written and its
	// furthest read, which can be one of a function it calls (with_missing_samples)
	struct comparison { tref written, read; };
	const std::map<std::string, comparison>* comparisons = nullptr;
	// Where the start marks the comparisons that it leaves open: when rounds are one that
	// hang on some, each by the number of the stream that stands for it (rounds_are_one)
	std::vector<std::vector<rounds_at_steps>>* choices = nullptr;
	// set where the rounds hang on a formula of which only the ends are known (kept_between)
	bool* between_ends = nullptr;
};

// The prefix of the stream that says whether rounds are one, and the term it stands in.
inline constexpr const char* rounds_are_one = "o__zero_rounds_are_one_";

// Whether the stream @p name is a missing sample (with_missing_samples), and whether
// it stands for a formula that holds what is known at a step without the sample, too.
inline bool stands_beside_known(const std::string& name) {
	return name.starts_with(std::string(zero_open_mark_prefix) + "known_");
}
inline bool is_missing_sample(const std::string& name) {
	return stands_beside_known(name)
		|| name.starts_with(std::string(zero_open_mark_prefix) + "round_");
}

template <NodeType node> struct recurrence_values;
template <NodeType node> tref build_enumerated_main_step(tref form, size_t i, size_t arity);
template <NodeType node> result<bool> are_rounds_equal(tref v, tref w);
template <NodeType node>
static result<rr<node>> with_definitions_in_bodies_expanded(
	const rr<node>& nso_rr, const expansion_rules<node>& rules);

// A trace check uses the rules before folding. A call lifted out of a
// rule can receive its reads only once its text is back in that rule.
struct round_text {
	const rewriter::rules* rules = nullptr;
	bool for_rule = false;
};

template <NodeType node>
struct fixed_point_transformer {
	using tau = tree<node>;
	using tt = tau::traverser;
	using type = typename node::type;

	fixed_point_transformer(const rr<node>& defs)
		: defs(defs), rules(rules_of<node>(defs.rec_relations)) {}

	round_text writing;
	std::vector<term_branch>* path = nullptr;
	missing_in_rounds missing;
	tref only = nullptr; // the one call to value, or nullptr for each
	tref question = nullptr; // only the outer search can use its comparisons
	tref asked = nullptr;    // the call of the question that is valued now
	// Whether one of `changes` answers only the comparisons of the question.
	mutable bool observed = false;

	// A fixed list of arguments, or the columns of a word, gives
	// parameters of the ordinary loop search. A map over an infinite
	// algebra applied to earlier rows can supply new parameters forever.
	// In that case prove the observed comparisons invariant by induction.
	// The first round that answers the question, or none for the search.
	result<std::optional<size_t>> operator_rounds(const rr<node>& reached, tref form,
		const rr_sig& sig) const
	{
		result<std::optional<size_t>> r;
		auto has_image = [](const auto& rule) {
			return cached_find_top<node>(rule.second->get(),
				[](tref n) { return second_order::is_constant_operator<node>(n); });
		};
		if (std::ranges::none_of(reached.rec_relations, has_image))
			return r.with_value(std::nullopt);
		auto fixed = [](tref a) {
			return second_order::detail::rigid_map<node>::fixed_argument(
				a, std::set<std::string>{}, [](const std::string&) { return false; }, false);
		};
		// put_in_fixed_points calculates a nested search at fixed
		// arguments on its own. If its arguments change with this
		// round, it can still supply a new image at each step.
		auto in_round = [&](tref body) {
			std::vector<rr_sig> calls;
			for (tref ref : tau::get(body).select_all(is<node, tau::ref>)) {
				const rr_sig call = get_rr_sig<node>(ref);
				if (!call.offset_arity && rules->fixed_point(ref)
					&& std::ranges::all_of(second_order::call_arguments<node>(ref), fixed))
					continue;
				calls.push_back(call);
			}
			return calls;
		};
		auto steps = rules_reached<node>({ sig }, reached.rec_relations, in_round);
		// Fixed arguments have finitely many images, and a recurrence
		// without an operator has finitely many rows on them.
		auto recurs = [&](auto& self, tref a) -> bool {
			subtree_map<node, tref> values;
			for (tref c : tau::get(a).select_top(is_child<node, tau::bf_ref>)) {
				const tref ref = tau::get(c)[0].first();
				if (!second_order::is_constant_operator<node>(ref) && std::ranges::any_of(
						rules_reached<node>({ get_rr_sig<node>(ref) }, steps, in_round),
						has_image)) return false;
				if (!std::ranges::all_of(second_order::call_arguments<node>(ref),
					[&](tref arg) { return self(self, arg); })) return false;
				values.emplace(c, tau::build_bf_uconst("", "@value", tau::get(c).get_ba_type()));
			}
			return fixed(values.empty() ? a : rewriter::replace<node>(a, values));
		};
		auto changing = [&](tref x) {
			using maps = second_order::detail::constant_operator_pass<node>;
			if (!second_order::is_constant_operator<node>(x)) return false;
			const auto args = second_order::call_arguments<node>(x);
			const auto& zero = tau::get(args[1]);
			const tref domain = maps::annotation(zero.first(), zero.get_ba_type());
			return !maps::atom_count({ .base = domain }) && !recurs(recurs, args.front());
		};
		auto changing_image = [&](const rewriter::rules& rs) -> tref {
			for (const auto& rule : rs)
				if (tref x = tau::get(rule.second->get()).find_top(changing)) return x;
			return nullptr;
		};
		tref image = changing_image(steps);
		if (!image) return r.with_value(std::nullopt);
		// A helper can apply its operator to the previous row, or
		// always to the same constant. Inspect its actual use.
		if (std::ranges::any_of(steps, [](const auto& rule) {
			return !get_rr_sig<node>(rule.first->get()).offset_arity; })) {
			TAU_TRY(auto expanded, with_definitions_in_bodies_expanded<node>(
				rr<node>(steps, tau::geth(form)), *rules));
			steps = rules_reached<node>({ sig }, expanded.rec_relations, in_round);
			image = changing_image(steps);
			if (!image) return r.with_value(std::nullopt);
		}
		auto refuse = [&] {
			const auto& name = tau::get(image)[0].get_string();
			return r.with_error(code::unsupported_operation, "Tau cannot prove that the "
				"rounds or their comparisons settle, nor that the constant operator "
				+ name.substr(name.find('<')) + " has only finitely many arguments in them. "
				"Give the call an index", {{label::value, truncate_for_message(TAU_TO_STR(form))}});
		};
		// One autonomous step on each tuple. Compare the heads and
		// the recursive calls at independent parameters, even when
		// the question supplies two equal arguments.
		if (!tau::get(form).is(tau::bf) || sig.offset_arity != 1
			|| steps.size() != 2) return refuse();
		for (const auto& [head, body] : steps) {
			const tref ref = unwrap_to_ref<node>(head->get());
			if (!ref || get_rr_sig<node>(ref) != sig || !takes_any_arguments<node>(ref))
				return refuse();
			const auto at = indexes_of_ref<node>(ref).front();
			if (at.kind == call_index::number && !at.value) continue;
			if (at.kind != call_index::relative || at.value) return refuse();
			// The index can select the previous row, never enter a value.
			for (tref part : tau::get(body->get()).select_top(
				is<node>({ tau::offsets, tau::capture })))
				if (tau::get(part).is(tau::capture) && tau::get(part).data() == at.name)
					return refuse();
			for (tref c : tau::get(body->get()).select_all(is<node, tau::ref>)) {
				if (second_order::is_constant_operator<node>(c)) continue;
				if (get_rr_sig<node>(c) != sig || indexes_of_ref<node>(c).front()
					!= call_index{ call_index::relative, 1, at.name }) return refuse();
			}
		}
		// The grammar of signature names excludes '@'. These parameters
		// are local to the proof and cannot alias a user's constant.
		const size_t id = tau::get(form).get_ba_type();
		const tref x = tau::build_bf_uconst("", "@row", id);
		const tref y = tau::build_bf_uconst("", "@next", id);
		tref instance = tau::_T();
		size_t position = 0;
		const tref open = with_arguments<node>(form, [&](tref actual, size_t arg_type) {
			tref arg = tau::build_bf_uconst("", "@parameter" + std::to_string(++position), arg_type);
			if (fixed(actual))
				instance = tau::build_wff_and(instance, tau::build_bf_eq(arg, actual));
			return arg;
		});
		const tref prev = build_enumerated_main_step<node>(open, 0, 1);
		const tref next = build_enumerated_main_step<node>(open, 1, 1);
		expansion_round round;
		const auto table = rules_of<node>(steps);
		expansion_pass<node> pass(*table, round);
		const auto start = pass.rule_of(prev), step = pass.rule_of(next);
		if (start.fit != rule_fit::takes || step.fit != rule_fit::takes
			|| start.rule == step.rule) return refuse();
		auto apply = [&](tref arg) { return rewriter::replace<node>(step.body, prev, arg); };
		const tref seed = start.body, fx = apply(x), fy = apply(y);
		auto opaque = [](tref n) {
			return is<node, tau::ref>(n) && !second_order::is_constant_operator<node>(n);
		};
		for (tref value : { seed, fx }) {
			if (tau::get(value).find_top(opaque)
				|| second_order::detail::operator_syntax<node>::can_lack_value(value, true))
				return refuse();
		}
		// The operator law is a premise even for sat. Only the uses
		// in the user's question go into the requested solution.
		const scoped_value<second_order::hemi_graphs*> quiet{ second_order::asked_hemis, nullptr };
		auto prove = [&](tref condition) -> result<bool> {
			result<bool> r;
			tref proof = tau::build_wff_imply(tau::build_bf_eq(y, fx), condition);
			TAU_TRY(proof, second_order::name_operator_images<node>(proof));
			TAU_TRY(proof, second_order::operator_domain<node>(proof, true));
			return are_rounds_equal<node>(tau::reget(proof), tau::_T());
		};
		// A use through another call, even inside a comparison, needs
		// the value itself. In that case prove F(F(s)) = F(s) for the
		// entire row. Nothing about the caller enters this proof.
		auto here = [&](tref n) { return tau::subtree_equals(n, asked); };
		trefs tests;
		if (question && asked && !tau::get(question).find_top_until(here, is_atomic_fm<node>))
			for (tref atom : tau::get(question).select_top(is_atomic_fm<node>)) {
				if (!tau::get(atom).find_top(here)) continue;
				const tref test = rewriter::replace<node>(atom, asked, y);
				if (tau::get(test).find_top(opaque)
					|| second_order::detail::operator_syntax<node>::can_lack_value(test, true)) {
					tests.clear();
					break;
				}
				tests.push_back(atom);
			}
		const tref initial = tau::build_bf_eq(x, seed);
		if (!tests.empty()) {
			// y = F(x). At x = seed the pair must be ordered in one
			// direction. Preserve that order on each step (ruling out a
			// nonconstant cycle), and preserve each test from y to F(y).
			auto below = [](tref a, tref b) {
				return tau::build_bf_eq_0(tau::build_bf_and(a, tau::build_bf_neg(b))); };
			const tref up = tau::build_wff_and(below(seed, x), below(x, y));
			const tref down = tau::build_wff_and(below(x, seed), below(y, x));
			const tref ordered = tau::build_wff_or(up, down);
			tref proof = tau::build_wff_and(tau::build_wff_imply(initial, ordered),
				tau::build_wff_and(tau::build_wff_imply(up, below(y, fy)),
					tau::build_wff_imply(down, below(fy, y))));
			auto agree = [&](tref value) {
				tref same = tau::_T();
				for (tref atom : tests)
					same = tau::build_wff_and(same, tau::build_wff_equiv(
						rewriter::replace<node>(atom, asked, y),
						rewriter::replace<node>(atom, asked, value)));
				return tau::build_wff_imply(instance, same);
			};
			proof = tau::build_wff_and(proof, tau::build_wff_imply(ordered, agree(fy)));
			TAU_TRY(bool holds, prove(proof));
			if (holds) {
				observed = true;
				// If even the first step preserves the observations, the seed
				// answers them without introducing an unnecessary free image.
				const bool from_seed = prove(tau::build_wff_imply(initial, agree(seed)))
					.value_or(false);
				return r.with_value(size_t{ from_seed ? 0u : 1u });
			}
		}
		// A fixed successor need not be comparable to the seed.
		TAU_TRY(bool settles, prove(tau::build_wff_imply(initial, tau::build_bf_eq(y, fy))));
		if (!settles) return refuse();
		return r.with_value(size_t{ 1 });
	}

	// @p original is the call to write out if a round is selected.
	// @p outer: the search that one of whose calls is @p form, moved by a round of it
	result<tref> calculate(tref form, type nt, size_t arity, tref fallback,
		std::optional<rr_sig> call_sig, tref original,
		recurrence_values<node>* outer = nullptr) const;

	// The wrapper says whether the result is a formula or a term.
	// A failure stops the traversal and leaves its cause in outcome.
	tref operator()(tref n) {
		if (!is_definition_call<node>(n)) return n;
		if (only && !tau::subtree_equals(n, only)) return n;
		if (auto it = changes.find(n); it != changes.end())
			return it->second;
		const tref ref = tau::get(n).first();
		const auto* sig = rules->fixed_point(ref);
		if (!sig) return n;
		const auto kind = tau::get(n).get_type();
		tref call = expand_arguments(n);
		if (!call) return nullptr;
		// In finite mode expand_arguments may have folded a read in an argument.
		const tref original = ltl_finite_routing() ? n : call;
		const scoped_value now(asked, n);
		auto fp = outcome.merge_take(calculate(call, kind, sig->offset_arity,
			get_fallback(kind, ref), *sig, writing.rules ? original : nullptr));
		if (!fp) return nullptr;
		LOG_DEBUG << "Fixed point call " << LOG_FM(n) << " calculated: "
			<< LOG_FM(*fp);
		return changes.emplace(n, *fp).first->second;
	}

	// The fixpoint call @p n with the calls in its arguments expanded, or
	// nullptr with the cause in `outcome`. The enumeration reads only the
	// rules the called relation reaches (rules_reached_by_call) and reads any
	// other call as opaque, so the arguments of `q(f(x))` need their values
	// before, and so does a constant that calls a definition; a call no rule
	// rewrites stays as it is. A call that reaches a
	// relation whose value depends on itself stays opaque too
	// (reaches_circular_value), and n is then as written.
	tref expand_arguments(tref n) {
		tref args = tt(n) | tt::only_child | tau::ref | tau::ref_args
			| tt::ref;
		if (!args || !tau::get(args).find_top(is<node, tau::ref>)
			|| reaches_circular_value(args)) return n;
		const scoped_value each(only, nullptr);
		// The comparisons of the question say nothing of a call in an argument.
		const bool apart = question && observed;
		const scoped_value inside(question, nullptr);
		if (apart) std::swap(changes, in_arguments);
		const tref call = with_arguments<node>(n,
			[this](tref arg, size_t) { return expand_term(arg); });
		if (apart) std::swap(changes, in_arguments);
		return call;
	}

	// @p term with its calls expanded, the fixpoint calls first, as
	// nso_rr_apply expands a formula: a value can bring in a fixpoint call
	// again (`f(x) := h(x)` for `h[n](x) := ...`), so both go on until none is
	// left or the term repeats. nullptr on a failure.
	tref expand_term(tref term) {
		// Only terms with a fixed point call enter seen.
		std::unordered_set<tref> seen;
		for (;;) {
			check_limits();
			if (!seen.empty() || rules->holds_fpcall(term)) {
				if (!rewriter::post_order_traverser<node,
					fixed_point_transformer<node>,
					decltype(all)>(*this, all)(term))
						return nullptr;
				term = rewriter::replace<node>(term, changes);
			}
			auto value = outcome.merge_take(
				expand_until_settled<node>(*rules, term));
			if (!value) return nullptr;
			term = *value;
			if (!rules->holds_fpcall(term) || !seen.insert(term).second)
				return term;
		}
	}

	// Whether a call in @p args reaches, through the definitions, a relation
	// whose rules make a fixpoint call that comes back to the relation
	// (`h[n](x) := q(h(x))`). The value of h(x) then holds q(h(x)), whose
	// argument needs the value of h(x): the expansion of the arguments would
	// call itself without end. Through any other calls each fixpoint call
	// leads to relations that never come back to it, so it ends.
	bool reaches_circular_value(tref args) const {
		const auto reached = rules_reached<node>(calls_in<node>(args),
			defs.rec_relations);
		return std::ranges::any_of(reached, [&](const rewriter::rule& rule) {
			const rr_sig own = get_rr_sig<node>(rule.first->get());
			auto comes_back = [&](tref call) {
				// A call with an empty place is no fixed point of another relation:
				// the rounds that ask for it give it its value.
				const rr_sig sig = get_rr_sig<node>(call);
				return !sig.offset_arity && rules->fixed_point(call) && std::ranges::any_of(
					rules_reached<node>({ sig }, reached),
					[&own](const rewriter::rule& r) { return
						get_rr_sig<node>(r.first->get()) == own; });
			};
			return std::ranges::any_of(tau::get(rule.second->get())
				.select_all(is<node, tau::ref>), comes_back);
		});
	}

	// The value calculate_fixed_point returns when the enumeration loops:
	// the ref's own `fallback` clause if it carries one, else F for
	// predicate (wff) calls and the typed 0 for function (bf) calls.
	tref get_fallback(type nt, tref ref) {
		auto fallback = tt(ref) | tau::ref | tau::fp_fallback;
		if (!fallback) return nt == tau::wff
		// TODO: Review getting type from ref
			? tau::_F() : tau::_0(find_ba_type<node>(ref));
		return fallback | tt::only_child | tt::ref;
	}

	// Calculated fixpoint per call node, for the caller to substitute.
	subtree_map<node, tref> changes;
	subtree_map<node, tref> in_arguments; // the same, once `observed`
	// The reports of the fixpoint calculations, and the cause of a failure.
	result<tref> outcome;
	// The recurrence relation the calls are calculated against.
	const rr<node>& defs;
	// Its rules, by the calls they take and the fixed points they give.
	std::shared_ptr<const expansion_rules<node>> rules;
};

// @p fm with each call in @p values replaced by its value. What stands in it for a missing
// comparison, and for the question whether the rounds are one, becomes a mark
// (zero_open_mark), at each written call another one: two calls are two comparisons, and the
// copies in one value are one.
template <NodeType node>
static tref with_marks_of_each_call(tref fm, const subtree_map<node, tref>& values,
	const missing_in_rounds& missing)
{
	using tau = tree<node>;
	auto marked = [&missing](tref value) {
		std::map<std::string, std::string> names; // of the marks, by what they stand for
		// Such a term is 0 where the comparison holds, and the mark is 1.
		auto renamed = [&](auto& self, tref f) -> tref {
			subtree_map<node, tref> marks;
			for (tref b : tau::get(f).select_all(is<node, tau::bf>)) {
				if (!tau::get(b).child_is(tau::variable)
					|| !is_child<node, tau::io_var>(tau::get(b).first())) continue;
				const tref v = tau::get(b).first();
				const std::string& said = get_var_name<node>(v);
				const bool rounds = said.starts_with(rounds_are_one);
				if (!rounds && !is_missing_sample(said)) continue;
				auto it = names.find(said);
				if (it == names.end()) {
					zero_open_mark mark;
					mark.way = 0;
					mark.at_each_step = true;
					if (rounds) {
						mark.rounds = missing.choices->at(std::stoul(
							said.substr(std::string_view(rounds_are_one).size())));
						// the furthest read names it, and two comparisons say why
						std::set<std::string> shown;
						for (auto& at : mark.rounds) {
							at.one = tau::geth(self(self, at.one->get()));
							for (tref own : tau::get(at.one->get()).select_top(is_open_mark<node>)) {
								const auto& place = zero_open_marks.at(std::stoul(
									get_var_name<node>(own).substr(
										std::string_view(zero_open_mark_prefix).size())));
								if (place.lookback > mark.lookback) {
									mark.read = place.read;
									mark.lookback = place.lookback;
								}
								if (shown.size() < 2 && shown.insert(place.name).second)
									mark.comparison += (shown.size() > 1 ? " and " : "")
										+ place.comparison;
							}
						}
					} else {
						const auto& [written, read] = missing.comparisons->at(said);
						mark.read = TAU_TO_STR(read);
						mark.lookback = lookback_of_trace<node>(read);
						mark.comparison = truncate_for_message(TAU_TO_STR(written));
					}
					mark.name = std::string(zero_open_mark_prefix)
						+ std::to_string(zero_open_marks.size());
					it = names.emplace(said, mark.name).first;
					zero_open_marks.push_back(std::move(mark));
				}
				marks.emplace(b, tau::build_bf_neg(tau::get(tau::get(b).value,
					trefs{ read_of_output<node>(v, it->second) })));
			}
			return marks.empty() ? f : rewriter::replace<node>(f, marks);
		};
		return renamed(renamed, value);
	};
	subtree_unordered_map<node, bool> known;
	auto holds_call = [&](auto& self, tref n) -> bool {
		if (auto it = known.find(n); it != known.end()) return it->second;
		const bool holds = values.contains(n) || std::ranges::any_of(
			tau::get(n).get_children(), [&](tref c) { return self(self, c); });
		return known.emplace(n, holds).first->second;
	};
	auto written = [&](auto& self, tref n) -> tref {
		poll_limits();
		if (const auto it = values.find(n); it != values.end()) return marked(it->second);
		if (!holds_call(holds_call, n)) return n;
		return rewrite_children<node>(n, [&](tref c, size_t) { return self(self, c); });
	};
	return written(written, fm);
}

// When writing out the text for the trace checks, leave selected rounds
// with reads of other steps as indexed calls for the writer. With @p only
// that call alone gets its value.
template <NodeType node>
result<tref> replace_fixed_points(const rr<node>& nso_rr, round_text writing,
	missing_in_rounds missing = {}, tref only = nullptr)
{
	using tau = tree<node>;
	result<tref> r;
	LOG_TRACE << "calculate_all_fixed_points/nso_rr: " << LOG_RR(nso_rr);
	TAU_TRY(bool valid, is_valid<node>(nso_rr));
	if (!valid)
		return r.with_error(code::type_error,
			"the recurrence relation is not valid");
	const tref main = nso_rr.main->get();
	std::vector<term_branch> path;
	for (;;) {
		check_limits();
		fixed_point_transformer<node> fpt(nso_rr);
		fpt.writing = writing;
		fpt.question = main;
		fpt.path = &path;
		fpt.missing = missing;
		fpt.only = only;
		tref value = rewriter::post_order_traverser<node, decltype(fpt),
			decltype(all)>(fpt, all)(main);
		r.merge(std::move(fpt.outcome));
		if (r.has_error()) return r;
		if (!value) return r.with_error(code::internal_error,
			"fixed point calculation did not reach a fixed point");
		if (!fpt.changes.empty()) {
			value = missing.choices
				? with_marks_of_each_call<node>(value, fpt.changes, missing)
				: rewriter::replace<node>(value, fpt.changes);
			LOG_DEBUG << "Fixed point calls replaced by their fixed points: "
				<< LOG_FM(value);
		}
		// Each guard mentions only constants, so it can be read outside
		// every binder. A bare term must keep its call when the answer varies.
		while (!path.empty() && path.back().yes) {
			const auto [guard, yes] = path.back();
			path.pop_back();
			if (tau::subtree_equals(yes, value)) continue;
			if (!tau::get(main).is(tau::wff) || (tau::get(main).child_is(tau::wff_ref)
				&& tau::get(main)[0].child_is(tau::bf))) return r.with_value(main);
			value = tau::build_wff_conditional(guard, yes, value);
		}
		if (path.empty()) {
			LOG_TRACE << "calculate_all_fixed_points/new_main: " << LOG_FM(value);
			return r.with_value(value);
		}
		path.back().yes = value;
	}
}

/** @internal @copydoc calculate_all_fixed_points @endinternal */
template <NodeType node>
result<tref> calculate_all_fixed_points(const rr<node>& nso_rr) {
	return replace_fixed_points<node>(nso_rr, {});
}

/** @internal @copydoc transform_ref_args_to_captures @endinternal */
template <NodeType node>
rr<node> transform_ref_args_to_captures(const rr<node>& nso_rr) {
	using tau = tree<node>;
	LOG_TRACE << "transform_ref_args_to_captures/nso_rr: " << LOG_RR(nso_rr);
	// An uninterpreted constant is a symbol of the signature and a stream
	// read at a fixed step one value of the run, never a parameter: in a
	// head, an offset or a shift each matches only itself. A read at a step
	// relative to t (`h(o2[t])`) stays a parameter.
	auto matches_itself = [](tref var) {
		const auto& v = tau::get(var);
		return v.child_is(tau::uconst_name)
			|| (v.child_is(tau::io_var) && is_io_initial<node>(var));
	};
	auto capture = [](const tau& var) { return tau::get(node(tau::capture, var[0].data())); };
	auto transformer = [&](tref n) -> tref {
		const auto& t = tau::get(n);
		if (!(t.is(tau::offset) || t.is(tau::shift)) || !t[0].is(tau::variable)
			|| matches_itself(t.first())) return n;
		tref index = capture(t[0]);
		return t.is(tau::offset) ? tau::get(tau::offset, index)
			: tau::get(tau::shift, { index, t[0].right_sibling() });
	};
	subtree_set<node> head_vars;
	bool collecting = false;
	tref param = nullptr; // one parameter when a binder can hide it
	auto def_transformer = [&](tref n) -> tref {
		const auto& t = tau::get(n);
		const bool arg = t.is(tau::ref_arg);
		if (!arg && !t.is(tau::bf)) return n;
		const tref term = arg ? t.first() : n;
		const auto& bf = tau::get(term);
		if (!bf.child_is(tau::variable) || matches_itself(bf.first())) return n;
		// In p(a) := ex c q(c), the c passed to q is a value.
		if (collecting) head_vars.insert(term);
		else if (param ? !tau::subtree_equals(term, param) : !head_vars.contains(term))
			return n;
		const auto type = bf[0].get_ba_type();
		const tref hole = tau::get_typed(tau::bf, capture(bf[0]), type);
		return arg ? build_ref_arg<node>(n, hole) : hole;
	};
	auto visit = [](tref n) { return !is_io_var<node>(n); };
	// A fex or fall of the body that binds the name of param hides param
	// below it: there the name is the bound variable, which keeps it. The
	// variables of ex and all are numbered before this (as by
	// canonize_quantifier_ids), so they never have a parameter's name.
	auto visit_free = [&](tref n) {
		return visit(n) && !(is_functional_quantifier<node>(n)
			&& tau::subtree_equals(tau::trim(n), tau::trim(param)));
	};
	auto transform = [&](const htref& h, bool def = false) {
		tref n = pre_order<node>(h->get())
				.apply_unique_until_change(transformer, visit);
		if (def && !collecting
			&& tau::get(n).find_top(is_functional_quantifier<node>))
		{
			// One walk per head variable, each stopped at the binders
			// of its own name. A term shared by both sides of such a
			// binder is converted outside it and kept inside, since the
			// walk does not enter the binder.
			for (tref p : head_vars) {
				param = p;
				n = pre_order<node>(n)
					.apply_unique_until_change(def_transformer,
						visit_free);
			}
			param = nullptr;
		} else if (def) n = pre_order<node>(n)
				.apply_unique_until_change(def_transformer, visit);
		return n == h->get() ? h : tau::geth(n);
	};
	rr<node> ret(nso_rr);
	for (auto& [head, body] : ret.rec_relations) {
		head_vars.clear();
		collecting = true;
		head = transform(head, true);
		collecting = false;
		body = transform(body, true);
	}
	ret.main = transform(nso_rr.main);
	LOG_TRACE << "transform_ref_args_to_captures/ret: " << LOG_RR(ret);
	return ret;
}

// The names of the definitions @p fm calls, each once and in the order of
// their first call ("f, g"), or empty when it calls none.
template <NodeType node>
std::string called_definition_names(tref fm) {
	using tau = tree<node>;
	std::vector<std::string> names;
	for (tref ref : tau::get(fm).select_all(is<node, tau::ref>)) {
		const std::string& name = dict(
			get_rr_sig<node>(ref).name);
		if (std::ranges::find(names, name) == names.end())
			names.push_back(name);
	}
	std::string out;
	for (const auto& name : names) {
		if (!out.empty()) out += ", ";
		out += name;
	}
	return out;
}

// @p fm with each double negation, of a formula (`!!p`) or of a term
// (`x''`), taken out: the form by which a definition expansion tells whether
// it came back to a form it had. The construction hooks fold a double
// negation as it is built, but an expansion can run with them off, as the
// time check of a specification inspects it (check_spec_time): there a
// definition that negates its own call (`f(x) := !f(x)`) never builds the
// same tree twice, it only stacks negations, `f(y)`, `!f(y)`, `!!f(y)`, ...
// Up to `!!p = p` and `x'' = x`, which hold in every Boolean algebra, it is
// back at `f(y)` after two rounds, as it is with the hooks on. The form is
// only compared, never returned.
template <NodeType node>
tref without_double_negations(tref fm) {
	using tau = tree<node>;
	using tt = tau::traverser;
	// the operand of @p n when @p n is a double negation, or nullptr
	auto operand = [](tref n) -> tref {
		const auto& t = tau::get(n);
		if (t.is(tau::wff)) return tt(n) | tau::wff_neg | tau::wff
			| tau::wff_neg | tau::wff | tt::ref;
		if (t.is(tau::bf)) return tt(n) | tau::bf_neg | tau::bf
			| tau::bf_neg | tau::bf | tt::ref;
		return nullptr;
	};
	// with the hooks on there is none: the tree is not rebuilt then
	if (!fm || !tau::get(fm).find_top([&](tref n) {
		return operand(n) != nullptr; })) return fm;
	use_hooks_guard<node> hooks_off(false);
	// bottom up, so the operand of a negation is reduced before it is
	// looked at: `!!!p` is `!p`
	auto reduce = [&](tref n) -> tref {
		tref o = operand(n);
		return o ? o : n;
	};
	return post_order<node>(fm).apply_unique(reduce);
}

// @p fm with each chain of one connective that is idempotent, `&&` and `||`
// of formulas and `&` and `|` of terms, joining each of its operands once,
// in the order they first come; a chain without a repeated operand is left
// as it is. `p && p = p` and `x & x = x` hold in every Boolean algebra, as
// `!!p = p` does. A definition that conjoins its own call with another part
// (`g(x) := g(x) & x`) adds an operand the chain holds already in every
// round, `g(y) & y`, `(g(y) & y) & y`, ..., which the construction hooks do
// not fold where the chain nests, so it never builds the same tree twice.
// Up to idempotence it is back at `g(y) & y` after one round. Like
// without_double_negations, the form is only compared, never returned.
template <NodeType node>
tref without_repeated_operands(tref fm) {
	using tau = tree<node>;
	// the connective of @p n when it is one of an idempotent chain
	auto chain = [](tref n) -> const tau* {
		const auto& t = tau::get(n);
		if (!(t.is(tau::wff) || t.is(tau::bf)) || !t.has_child())
			return nullptr;
		const auto& c = t[0];
		return c.is(tau::wff_and) || c.is(tau::wff_or)
			|| c.is(tau::bf_and) || c.is(tau::bf_or) ? &c : nullptr;
	};
	if (!fm || !tau::get(fm).find_top([&](tref n) {
		return chain(n) != nullptr; })) return fm;
	use_hooks_guard<node> hooks_off(false);
	// bottom up, so a chain below an operand is reduced first
	auto reduce = [&](tref n) -> tref {
		const tau* op = chain(n);
		if (!op) return n;
		// the operands of the chain from the left, each once; an
		// operand is compared without its right sibling
		trefs operands, todo{ n };
		bool repeated = false;
		while (!todo.empty()) {
			tref x = todo.back();
			todo.pop_back();
			if (const tau* xo = chain(x);
				xo && xo->value.nt == op->value.nt)
			{
				const trefs ch = xo->get_children();
				for (auto it = ch.rbegin(); it != ch.rend(); ++it)
					todo.push_back(*it);
				continue;
			}
			tref y = tau::trim_right_sibling(x);
			if (std::ranges::find(operands, y) != operands.end())
				repeated = true;
			else operands.push_back(y);
		}
		if (!repeated || operands.empty()) return n;
		const auto& t = tau::get(n);
		tref out = operands[0];
		for (size_t i = 1; i < operands.size(); ++i)
			out = tau::get(t.value,
				tau::get(op->value, trefs{ out, operands[i] }));
		return out;
	};
	return post_order<node>(fm).apply_unique(reduce);
}

// The form by which a definition expansion tells whether it came back to a
// form it had: @p fm up to double negations (without_double_negations) and
// repeated operands of an idempotent chain (without_repeated_operands).
template <NodeType node>
tref expansion_state(tref fm) {
	return without_repeated_operands<node>(
		without_double_negations<node>(fm));
}

// The error of a definition expansion that comes back to @p at, a form it had
// before: a call in it leads to itself. It names the definitions @p at calls and
// @p at itself. With @p renamed the arguments are the same but for the names of
// bound variables: `p(x) := x = {0} || ex y (y < x && p(y))` has a value at {1}, but
// no text.
template <NodeType node>
result<tref> definition_expansion_cycles(tref at, bool renamed = false) {
	result<tref> r;
	const std::string_view msg = renamed
		? "a call of a definition comes back to itself with another "
			"bound variable in its arguments, so writing it out has "
			"no end"
		: "a call of a definition comes back to itself with the same "
			"arguments, so it has no value";
	const std::string value = truncate_for_message(TAU_TO_STR(at));
	if (std::string names = called_definition_names<node>(at);
		!names.empty())
			return r.with_error(code::invalid_argument, msg,
				{{label::name, truncate_for_message(names)},
				 {label::value, value}});
	return r.with_error(code::invalid_argument, msg,
		{{label::value, value}});
}

/** @internal @copydoc refuse_value_as_formula @endinternal */
template <NodeType node>
result<tref> refuse_value_as_formula(tref fm, bool whole) {
	using tau = tree<node>;
	result<tref> r;
	if (!fm) return r.with_value(fm);
	auto wraps = [](const tau& t) {
		return t.is(tau::wff) || t.is(tau::wff_ref);
	};
	tref root = fm;
	while (wraps(tau::get(root)) && tau::get(root).has_child())
		root = tau::get(root).first();
	if (tau::get(root).is(tau::bf)) {
		if (!whole) return r.with_value(fm);
		return r.with_error(code::invalid_argument,
			no_formula_message<node>(root));
	}
	// the nodes whose operands are formulas; the last child of a quantifier
	auto takes_formulas = [&wraps](const tau& t) {
		return wraps(t) || is_connective(t.value.nt)
			|| t.is(tau::wff_ex) || t.is(tau::wff_all)
			|| is_temporal_quantifier<node>(t.get());
	};
	auto value_in = [&takes_formulas](tref n) -> tref {
		const auto& t = tau::get(n);
		if (!takes_formulas(t)) return nullptr;
		if (t.is(tau::wff_ex) || t.is(tau::wff_all)) {
			const tref body = t.child(t.children_size() - 1);
			return tau::get(body).is(tau::bf) ? body : nullptr;
		}
		for (tref c : t.children()) if (tau::get(c).is(tau::bf)) return c;
		return nullptr;
	};
	if (tref at = tau::get(root).find_top([&value_in](tref n) {
		return value_in(n) != nullptr; }))
			return r.with_error(code::invalid_argument,
				no_formula_message<node>(value_in(at)));
	return r.with_value(fm);
}

// The error of the call @p ref, which no definition takes, with @p note behind it.
template <NodeType node>
static result<tref> no_definition_applies(tref ref, const std::string& note) {
	result<tref> r;
	return r.with_error(code::not_found, messages::no_definition + note,
		{{ label::value, truncate_for_message(TAU_TO_STR(ref)) }});
}

// A value cannot be supplied by a family of formulas. A body that is
// itself a call can still be either. Resolve the family as at a typed call.
template <NodeType node>
static result<tref> refuse_formula_as_value(tref fm, const rewriter::rules& rules) {
	using tau = tree<node>;
	result<tref> r;
	if (!fm || !tau::get(fm).find_top(is<node, tau::bf_ref>)) return r.with_value(fm);
	rewriter::rules in_force = rules;
	add_given_definitions<node>(in_force,
		definitions<node>::instance().get_sym_defs());
	std::map<rr_sig, bool> formulas;
	for (const auto& [head, body] : in_force) {
		const tref h = unwrap_to_ref<node>(head->get());
		if (!h) continue;
		const tref b = body->get();
		formulas.try_emplace(get_rr_sig<node>(h), true).first->second
			&= tau::get(b).is(tau::wff) && !unwrap_to_ref<node>(b);
	}
	auto stands_as_value = [&formulas](tref n) {
		if (!tau::get(n).is(tau::bf_ref) || !wraps_definition_call<node>(n)) return false;
		const auto it = find_called(formulas, get_rr_sig<node>(n));
		return it != formulas.end() && it->second;
	};
	const tref at = tau::get(fm).find_top(stands_as_value);
	if (!at) return r.with_value(fm);
	return no_definition_applies<node>(tau::get(at).first(), "; its definition is "
		"a formula, true or false, and the call stands where a value is expected");
}

/** @internal @copydoc refuse_unresolved_calls(tref) @endinternal */
template <NodeType node>
result<tref> refuse_unresolved_calls(tref fm) {
	return refuse_unresolved_calls<node>(fm, rewriter::rules{});
}

/** @internal @copydoc refuse_unresolved_calls(tref, const rewriter::rules&) @endinternal */
template <NodeType node>
result<tref> refuse_unresolved_calls(tref fm, const rewriter::rules& rules) {
	using tau = tree<node>;
	result<tref> r;
	// Definitions of the call's name that take another number of
	// arguments, among the rules given and the session's (most callers
	// pass none, the definitions being applied already): the call gives
	// the wrong number. A tuple argument is passed as one argument per
	// member (adt_flatten), so with one in the call the count is not the
	// one the user wrote: say so.
	auto advice = [&rules](tref ref, bool as_value) -> std::string {
		const rr_sig sig = get_rr_sig<node>(ref);
		std::set<size_t> takes;
		// A head of the right arity leaves the call for another reason.
		auto matches = [&](const htref& h) {
			const tref head = unwrap_to_ref<node>(h->get());
			if (!head) return false;
			const rr_sig other = get_rr_sig<node>(head);
			if (other.name != sig.name) return false;
			if (other.arg_arity == sig.arg_arity) return true;
			takes.insert(other.arg_arity);
			return false;
		};
		for (const auto& rule : rules) if (matches(rule.first)) return {};
		if (const auto* heads = definitions<node>::instance().get_definition_heads();
			heads && std::ranges::any_of(*heads, matches)) return {};
		// Only a value with no definition of its name can be a
		// function application written as a definition call.
		if (takes.empty()) {
			return as_value && second_order::function_call_name<node>(ref)
				? function_call_advice<node>(ref) : std::string();
		}
		std::string n;
		for (size_t k : takes)
			n += (n.empty() ? "" : " or ") + std::to_string(k);
		std::string note = "; a definition of this name takes " + n
			+ " argument(s), the call gives "
			+ std::to_string(sig.arg_arity);
		const bool member = std::ranges::any_of(
			tau::get(ref).select_all(is<node, tau::var_name>),
			[](tref v) { return tau::get(v).get_string().find('.')
				!= std::string::npos; });
		if (member) note += " (a tuple argument is passed as one "
			"argument per member)";
		return note;
	};
	// Follow unindexed calls for direct or indirect recursion. Indexed
	// expansion checks its own dependencies.
	auto needs_itself = [&rules](tref ref) {
		auto family = [](rr_sig s) { s.offset_arity = 0; return s; };
		const rr_sig sig = get_rr_sig<node>(ref);
		if (sig.offset_arity) return false;
		std::multimap<rr_sig, tref> bodies;
		auto see = [&](const rewriter::rules& defs) {
			for (const auto& [h_tree, body] : defs)
				if (tref head = unwrap_to_ref<node>(h_tree->get()); head)
					bodies.emplace(family(get_rr_sig<node>(head)),
						body->get());
		};
		see(rules);
		see(definitions<node>::instance().get_sym_defs());
		std::set<rr_sig> seen{ sig };
		for (std::vector<rr_sig> todo{ sig }; !todo.empty(); ) {
			const auto [from, to] = bodies.equal_range(todo.back());
			todo.pop_back();
			for (auto it = from; it != to; ++it)
				for (tref c : tau::get(it->second).select_all(
					is<node, tau::ref>))
				{
					const rr_sig called = get_rr_sig<node>(c);
					if (called == sig) return true;
					if (seen.insert(family(called)).second)
						todo.push_back(family(called));
				}
		}
		return false;
	};
	auto refuse = [&](tref ref, bool as_value) {
		if (needs_itself(ref)) return r.with_error(code::not_found,
			"unresolved function or predicate symbol: its definition "
			"needs the value that it defines; a definition calls itself "
			"with an index, as q[n]() calls q[n-1](), and q[0]() starts it",
			{{ label::value, truncate_for_message(TAU_TO_STR(ref)) }});
		return no_definition_applies<node>(ref, advice(ref, as_value));
	};
	TAU_TRY(fm, refuse_value_as_formula<node>(fm, false));
	TAU_TRY(fm, refuse_formula_as_value<node>(fm, rules));
	tref first = fm ? tau::get(fm).find_top(is<node, tau::ref>) : nullptr;
	if (!first) return r.with_value(fm);
	if (rules.empty()) return refuse(first, tau::get(fm).find_top(
		[first](tref n) { return tau::get(n).is(tau::bf_ref)
			&& tau::get(n).first() == first; }) != nullptr);
	// the rules and the calls as nso_rr_apply matches them
	const rr<node> captured = transform_ref_args_to_captures<node>(
		rr<node>(rules, tau::geth(fm)));
	auto is_call = is_definition_call<node>;
	const auto table = rules_of<node>(captured.rec_relations);
	for (tref call : tau::get(captured.main->get()).select_all(is_call)) {
		tref ref = unwrap_to_ref<node>(call);
		if (ref && table->fit_of(call) == rule_fit::no)
			return refuse(ref, tau::get(call).is(tau::bf));
	}
	return r.with_value(fm);
}

template <NodeType node>
bool has_partial_body(const rewriter::rules& rules) {
	return std::ranges::any_of(rules, [](const rewriter::rule& rule) {
		return holds_partial_cast<node>(rule.second->get());
	});
}

// The call @p c with its bound variables numbered in the order they appear in it:
// with `p(x) := ex y p(y)` each round asks the same call.
template <NodeType node>
tref bound_by_order(tref c) {
	using tau = tree<node>;
	subtree_map<node, tref> numbered;
	for (tref v : tau::get(c).select_all(is<node, tau::variable>))
		if (is_bound_var_name(get_var_name<node>(v)))
			numbered.try_emplace(v, tau::build_variable(
				std::to_string(numbered.size()),
				tau::get(v).get_ba_type()));
	return rewriter::replace<node>(c, numbered);
}

/**
 * @internal
 * @brief Applies @p rules round by round until no rule takes a call.
 *
 *  A formula that comes back to an earlier state after a round, also after
 *  one alone (`a(x) := a(x).`), is a cycle. It is no result: the formula
 *  reached would still hold unexpanded calls, which looks like a real answer
 *  to every caller, so it is an error that blames the definitions, as in
 *  expand_defs_until_settled. Also report calls that recur in a growing
 *  formula, such as `p(x) := ex y p(y)`, and unresolved rule choices
 *  (rule_fit::open) unless @p keep_open permits the latter. Expansion can
 *  continue indefinitely. A configured time or memory limit can stop it.
 * @tparam node Tree node type.
 * @param rules The rules of the expansion.
 * @param fm Formula to expand.
 * @param keep_open Whether a call that the arguments leave open stays: in the
 * body of a definition, whose parameters get their values later.
 * @return The formula reached, or an error report if the expansion cycles.
 * @throws limit_reached when a limit of the command is reached first.
 * @endinternal
 */
template <NodeType node>
result<tref> expand_until_settled(const expansion_rules<node>& rules, tref fm,
	bool keep_open)
{
	result<tref> r;
	// the start belongs to the states: coming back to it is a cycle; the
	// states are compared up to double negations, which the expansion
	// builds and does not fold with the hooks off, and up to repeated
	// operands of a chain (expansion_state)
	std::unordered_set<tref> visited{ expansion_state<node>(fm) };
	subtree_map<node, tref> asked; // the calls of all rounds, each as it came first
	size_t idle = 0;               // the rounds in a row without a new one
	for (;;) {
		check_limits();
		const expansion_round round = expand_once<node>(rules, fm);
		if (!round.took) {
			if (round.open && !keep_open)
				return rule_depends_on_values<node>(round.open);
			return r.with_value(fm);
		}
		fm = round.fm;
		if (rules.partial && tree<node>::get(fm).is(tree<node>::wff)
			&& holds_partial_cast<node>(fm)) {
			TAU_TRY(fm, guard_partial_casts<node>(fm));
		}
		if (!visited.insert(expansion_state<node>(fm)).second)
			return definition_expansion_cycles<node>(fm);
		const trefs calls = tree<node>::get(fm).select_top([&rules](tref n) {
			return !rules.candidates(n).empty(); });
		if (calls.empty()) continue;
		const size_t known = asked.size();
		bool renamed = false;
		for (tref c : calls) {
			const tref state = expansion_state<node>(c);
			renamed |= !tree<node>::subtree_equals(state, asked.try_emplace(
				bound_by_order<node>(state), state).first->second);
		}
		idle = asked.size() == known ? idle + 1 : 0;
		if (idle > asked.size())
			return definition_expansion_cycles<node>(calls.front(), renamed);
	}
}

// An error when an index in the formula @p fm, with captures, is a letter.
template <NodeType node>
result<void> refuse_letter_index(tref fm) {
	using tau = tree<node>;
	result<void> r;
	for (tref at : tau::get(fm).select_all(is<node, tau::offsets>))
		if (tau::get(at).find_top(is<node, tau::capture>))
			return r.with_error(code::type_error,
				"an index in a formula is a number, as in f[3](x): a "
				"letter counts only in a definition, which binds it "
				"in its head", {{label::value,
				truncate_for_message(TAU_TO_STR(at))}});
	return r.with_value();
}

// Every indexed body denotes a condition or a value at one step. Check the
// definitions together, before substitution or folding can discard a call.
// In particular, adding a plain definition can close a path from an older
// indexed rule. A program constant supplies a value of its own.
template <NodeType node>
result<void> validate_recurrence_bodies(const rewriter::rules& rules) {
	using tau = tree<node>;
	result<void> r;
	auto indexed = [](tref head) {
		tref h = unwrap_to_ref<node>(head);
		return h && get_rr_sig<node>(h).offset_arity != 0;
	};
	if (std::ranges::none_of(rules, [&](const auto& rule) {
		return indexed(rule.first->get()); })) return r.with_value();
	for (const auto& [head, _] : rules) if (has_empty_place<node>(head->get()))
		return r.with_error(code::parse_error, "a place of the index is empty in the head "
			+ truncate_for_message(TAU_TO_STR(head)) + ". Only a call leaves an index "
			"out. Write a letter there, or a number");

	auto refuse = [&](tref head, tref through, tref op) {
		const auto& t = tau::get(op);
		// Once p and historically p are parsed as T S p and !(T S !p).
		const char* name = t.is(tau::wff_always) ? "always (G)"
			: t.is(tau::wff_sometimes) ? "sometimes (F)"
			: t.is(tau::wff_until) ? "until (U)"
			: t.is(tau::wff_release) ? "release (R)"
			: t.is(tau::wff_weak_until) ? "weak until (W)"
			: t.is(tau::wff_since) ? "since (S, including once and historically)"
			: "trigger (T, including historically as F T p)";
		std::string msg = std::string("temporal operator ") + name
			+ " in indexed rule " + truncate_for_message(TAU_TO_STR(head));
		if (through != head)
			msg += " through " + truncate_for_message(TAU_TO_STR(through));
		return r.with_error(code::parse_error, msg
			+ ". Put the operator in a definition without an index outside "
			"the recurrence, or around the call.");
	};
	subtree_map<node, tref> operators;
	for (const auto& [head, body] : rules)
		for (tref op : tau::get(body->get()).select_top([](tref n) {
			return tau::get(n).is_ba_constant() || is_temporal_quantifier<node>(n);
		})) if (is_temporal_quantifier<node>(op)) {
			if (indexed(head->get())) return refuse(head->get(), head->get(), op);
			operators.emplace(body->get(), op);
			break;
		}
	if (operators.empty()) return r.with_value();

	// Use the same family selection as expansion, including shadowing by
	// argument count and the choice between plain and fixed point calls.
	auto calls = [](tref body) {
		std::vector<rr_sig> out;
		auto visit = [&](tref n) {
			poll_limits();
			const auto& t = tau::get(n);
			if (t.is_ba_constant()) return false;
			if (t.is(tau::ref) && !second_order::is_application<node>(n))
				out.push_back(get_rr_sig<node>(n));
			return true;
		};
		pre_order<node>(body).visit_unique(visit);
		return out;
	};
	for (const auto& [head, body] : rules) if (indexed(head->get()))
		for (const auto& [h, b] : rules_reached<node>(calls(body->get()), rules, calls))
			if (auto it = operators.find(b->get()); it != operators.end())
				return refuse(head->get(), h->get(), it->second);
	return r.with_value();
}

// An error when the head of one of @p rules has a shifted index, as `g[n-1](x)`.
template <NodeType node>
result<void> refuse_shifted_head(const rewriter::rules& rules) {
	using tau = tree<node>;
	using tt = tau::traverser;
	result<void> r;
	for (const auto& [head, _] : rules)
		if (tref h = unwrap_to_ref<node>(head->get()); h && (tt(h)
			| tau::offsets || tau::offset || tau::shift).size())
			return r.with_error(code::type_error,
				"a recurrence relation head contains an offset shift",
				{{label::value, truncate_for_message(
					TAU_TO_STR(head->get()))}});
	return r.with_value();
}

// The text of a formula with its calls written out: each replaced by the body of
// the rule that takes it, as by hand, with nothing folded, so that no read is
// dropped. T, or 0 for a value, stands for a call that has no say and no text:
// `p({7})` once the text is `T || p({7})`, where p calls itself.
//
// A copy of the formula tells the calls without a say. It is folded while the calls
// are written out in rounds, the outermost first, and a call that is gone from it has
// no say. A call that keeps its say and comes back to itself has no text: an error, as
// in expand_until_settled. A call whose arguments tell no rule yet waits for the calls
// in them. One without a rule stays, with the calls in its arguments written out, and
// so does one that asks for a fixed point.
template <NodeType node>
struct call_writer {
	using tau = tree<node>;
	using tt = tau::traverser;

	// @p circles says whether a call to be written out can come back to itself
	call_writer(const expansion_rules<node>& rules, bool circles)
		: rules(rules), circles(circles)
	{
		for (const auto& rule : rules.rules) free_names.insert(
			rule.free_names.begin(), rule.free_names.end());
	}

	result<tref> operator()(tref fm) {
		result<tref> r;
		use_hooks_guard<node> hooks_off(false);
		fm = binders_apart(fm);
		int_t largest_id = find_biggest_var_id<node>(fm);
		// what stands for the calls that the round before brought in
		std::vector<subtree_map<node, tref>> rounds;
		tref copy = folded(fm, false);
		// Count consecutive rounds without a new state. Check for a cycle when
		// that count exceeds the number of known states.
		size_t idle = 0;
		for (trefs todo = calls(fm); !todo.empty(); ) {
			subtree_set<node> say = set_of(calls(copy));
			const size_t known = states.size();
			auto& texts = rounds.emplace_back();
			subtree_map<node, tref> values; // the texts, folded
			trefs brought;
			expansion_round round;
			expansion_pass<node> pass(rules, round);
			pass.argument_value = [this](tref a) { return folded(a, false); };
			pass.largest_id = largest_id;
			for (tref c : todo) {
				check_limits();
				if (texts.contains(c) || left.contains(c)) continue;
				if (say.contains(c)) {
					const tref asked =
						expansion_state<node>(folded(c, true));
					const tref before = states.try_emplace(
						bound_by_order<node>(asked), asked).first->second;
					if (idle > states.size()) {
						endless_with_say.insert(c);
						copy = folded(copy, false);
						if (say = set_of(calls(copy)); say.contains(c))
							return definition_expansion_cycles<node>(c,
								!tau::subtree_equals(asked, before));
					}
				}
				const tref text = step(c, say, pass);
				texts.emplace(c, text);
				if (!finite) values.emplace(c, folded(text, false));
				std::ranges::copy(calls(text), std::back_inserter(brought));
			}
			largest_id = pass.largest_id;
			idle = states.size() == known ? idle + 1 : 0;
			// Over finite traces fold the inserted bodies with their
			// context, so each comparison keeps the steps it reads.
			copy = folded(rewriter::replace<node>(copy,
				finite ? texts : values), false);
			todo = std::move(brought);
		}
		if (tref c = tau::get(copy).find_top([this](tref n) {
			return rules.fit_of(n) == rule_fit::open; }); c)
				return rule_depends_on_values<node>(c);
		for (size_t k = rounds.size(); k-- > 0; ) {
			auto put = [&](tref n) {
				return rewriter::replace<node>(n, rounds[k]); };
			if (k == 0) fm = put(fm);
			else for (auto& [_, text] : rounds[k - 1]) text = put(text);
		}
		return r.with_value(fm);
	}

private:
	const expansion_rules<node>& rules;
	const bool circles;
	subtree_map<node, bool> endless; // by the call, whether it can come back
	std::set<uint64_t> free_names; // of the bodies
	// Whether a comparison can read a step that does not exist. What reads another
	// step is folded only beside T or F then.
	const bool finite = ltl_finite_routing() && !reads_as_written;
	// the calls written out, folded, by what they are with their bound variables
	// numbered in order (bound_by_order)
	subtree_map<node, tref> states;
	subtree_set<node> left;   // the calls without a rule
	// the calls with a say that come back to themselves, and so have no text
	subtree_set<node> endless_with_say;

	bool is_call(tref n) const { return !rules.candidates(n).empty(); }

	// the outermost calls of @p n
	trefs calls(tref n) const {
		return tau::get(n).select_top([this](tref m) { return is_call(m); });
	}

	// @p n with no binder of a function around a call that has the name of a free
	// variable of a body
	tref binders_apart(tref n) const {
		return avoid_functional_capture<node>(n, free_names,
			[this](const tau& t, uint64_t) {
				return !calls(t.get()).empty(); });
	}

	// Whether @p t is a comparison with a call in it, which may stand for a read before
	// step 0: `f(1) = f(1)` is T once the calls are written out, and not before. It is T
	// at once where f(1) comes back to itself: no text of it holds a read.
	bool compares_a_call(const tau& t) const {
		return t.is(tau::wff) && is_atomic_fm<node>(t.get())
			&& std::ranges::any_of(calls(t.get()), [this](tref c) {
				return !endless_with_say.contains(c); });
	}

	// The hook runs on the wff. Its operator holds the folded operands.
	static bool beside_constant(const tau& t) {
		if (t.is(tau::wff)) for (tref a : t[0].children())
			if (tau::get(a).equals_T() || tau::get(a).equals_F()) return true;
		return false;
	}

	// @p n folded, @p inside its calls as well
	tref folded(tref n, bool inside) const {
		auto enter = [&](tref m) { return inside || !is_call(m); };
		auto fold = [this, n](tref m, tref original) {
			const auto& t = tau::get(m);
			use_hooks_guard<node> hooks(!compares_a_call(t) && (!finite
				|| beside_constant(t) || !reads_other_steps<node>(original, { n })));
			return tau::get(t.value, t.get_children());
		};
		if (!finite) {
			auto value = [&](tref m) { return fold(m, m); };
			return post_order<node>(n).apply_unique(value, enter);
		}
		// Only the original occurs in its binding. The folded children
		// tell whether a constant already decides the connective.
		subtree_map<node, tref> changes;
		auto visit = [&](tref m) {
			const tref rebuilt = rewrite_children<node>(m,
				[&](tref c, size_t) { return get_cached<node>(c, changes); });
			changes.emplace(m, fold(rebuilt, m));
			return true;
		};
		post_order<node>(n).search_unique(visit, enter);
		return get_cached<node>(n, changes);
	}

	static subtree_set<node> set_of(const trefs& ns) {
		return subtree_set<node>(ns.begin(), ns.end());
	}

	// Whether a call of @p sig comes back by way of a head that repeats a parameter, so
	// that its arguments tell whether it does.
	bool told_by_arguments(const rr_sig& sig) const {
		auto any_head = [this](const rr_sig& from, auto&& holds) {
			return std::ranges::any_of(rules_reached<node>(
				std::vector<rr_sig>{ from }, rules.ordered),
				[&](const rewriter::rule& rule) { return holds(
					unwrap_to_ref<node>(rule.first->get())); });
		};
		return any_head(sig, [&](tref h) { return !takes_any_arguments<node>(h)
			&& any_head(get_rr_sig<node>(h), [&](tref back) {
				return get_rr_sig<node>(back) == sig; }); });
	}

	// The value of the argument @p a, or nullptr where it is not known.
	tref known_value(tref a) const {
		if (tau::get(a).find_top(is<node>({ tau::variable, tau::capture,
			tau::ref }))) return nullptr;
		const tref v = folded(a, true);
		const auto& t = tau::get(v);
		// two texts of one program are not told to be one value here
		return t.get_ba_type() != tau_type_id<node>() || t.equals_0()
			|| t.equals_1() ? v : nullptr;
	}

	// Whether writing out @p c may have no end. Where names and indexes leave it
	// open, the rules are followed that take the call and those in its body, round
	// by round: more rounds than different calls have met one of these again. Calls
	// differ in their rule, their indexes and, where the arguments tell, the values
	// known of these.
	bool can_come_back(tref c, expansion_pass<node>& pass) {
		if (!circles) return false;
		const auto [it, fresh] = endless.try_emplace(c, false);
		if (!fresh) return it->second;
		auto by_name = [this](tref b) { return calls_can_come_back<node>(
			rr<node>(rules.ordered, tau::geth(b))); };
		if (!by_name(c)) return false;
		std::set<std::pair<size_t, trefs>> met;
		trefs walked;
		size_t rounds = 0;
		for (trefs now{ c }; !now.empty(); ++rounds) {
			check_limits();
			if (rounds > met.size()) return it->second = true;
			std::set<std::pair<size_t, trefs>> here;
			trefs next;
			for (tref b : now) {
				const auto taken = pass.rule_of(b);
				if (taken.fit != rule_fit::takes) {
					if (by_name(b)) return it->second = true;
					continue;
				}
				const tref ref = unwrap_to_ref<node>(b);
				const tref at = tt(ref) | tau::offsets | tt::ref;
				trefs known{ at ? tau::trim_right_sibling(at) : at };
				if (told_by_arguments(get_rr_sig<node>(ref)))
					for (tref a : second_order::call_arguments<node>(ref))
						known.push_back(known_value(a));
				if (!here.emplace(taken.rule, known).second) continue;
				met.emplace(taken.rule, known);
				walked.push_back(b);
				std::ranges::copy(calls(taken.body), std::back_inserter(next));
			}
			now = std::move(next);
		}
		for (tref b : walked) endless.try_emplace(b, false);
		return false;
	}

	// What a round puts in place of the call @p c: the body of the rule that takes
	// it, or @p c with a step made in its arguments where these tell no rule yet.
	// @p say holds the calls beside @p c that have a say.
	tref step(tref c, const subtree_set<node>& say, expansion_pass<node>& pass) {
		if (left.contains(c)) return c;
		const auto& t = tau::get(c);
		auto nothing = [&t] { return t.is(tau::wff) ? tau::_T()
			: tau::_0(t.get_ba_type()); };
		const bool has_say = say.contains(c);
		if (!has_say && can_come_back(c, pass)) return nothing();
		if (const auto taken = pass.rule_of(c); taken.fit == rule_fit::takes)
			return binders_apart(taken.body);
		subtree_map<node, tref> steps;
		for (tref a : second_order::call_arguments<node>(unwrap_to_ref<node>(c))) {
			const subtree_set<node> kept = set_of(calls(folded(a, false)));
			for (tref b : calls(a)) steps.emplace(b, step(b, kept, pass));
		}
		const tref text = rewriter::replace<node>(c, steps);
		if (!tau::subtree_equals(text, c)) return text;
		if (!has_say) return nothing();
		left.insert(c);
		return c;
	}
};

// @p defs with its binders numbered: a body is kept apart from an argument by the
// numbers, and a text that is being read still has the names it was typed with.
template <NodeType node>
static rr<node> binders_numbered(rr<node> defs) {
	auto number = [](htref& h) {
		h = tree<node>::geth(canonize_quantifier_ids<node>(h->get())); };
	for (auto& [_, body] : defs.rec_relations) number(body);
	number(defs.main);
	return defs;
}

// The main formula of @p defs with its calls written out by the rules (call_writer).
template <NodeType node>
result<tref> calls_written_out(rr<node> defs) {
	result<tref> r;
	TAU_TRY_VOID(validate_recurrence_bodies<node>(defs.rec_relations));
	defs = transform_ref_args_to_captures<node>(
		binders_numbered<node>(std::move(defs)));
	TAU_TRY_VOID(refuse_shifted_head<node>(
		rules_reached_from_main<node>(defs).rec_relations));
	const bool circles = calls_can_come_back<node>(defs);
	// a letter steps down for ever, `f[n]` to `f[n-1]`
	if (circles) TAU_TRY_VOID(refuse_letter_index<node>(defs.main->get()));
	const auto rules = rules_of<node>(defs.rec_relations);
	TAU_TRY(tref text, call_writer<node>(*rules, circles)(defs.main->get()));
	return r.with_value(canonize_quantifier_ids<node>(text));
}

// The one of the reads @p a and @p b, each nullptr for none, that lies further back.
template <NodeType node>
static tref further_back(tref a, tref b) {
	return b && lookback_of_trace<node>(b) > (a ? lookback_of_trace<node>(a) : 0) ? b : a;
}

// The clock of a comparison comes from its furthest read.
template <NodeType node>
static tref furthest_read_back(tref c) {
	using tau = tree<node>;
	tref read = nullptr;
	for (tref v : tau::get(c).select_top(is_child<node, tau::io_var>))
		read = further_back<node>(read, v);
	return read ? tau::trim_right_sibling(read) : nullptr;
}

// What is known of the formulas that join comparisons and clocks by connectives alone.
// Before the step where its read exists a comparison is true or false on its own at each
// place where it is written. So is a formula of comparisons that all read equally far back:
// it has each place once. A formula that many calls bring is short as a tree that shares
// its parts, and each part is read once here.
template <NodeType node>
struct missing_parts {
	using tau = tree<node>;
	struct part {
		int_t back;    // how far back its furthest read lies
		bool missing;  // whether each comparison in it lacks a sample until then
		bool closed;   // whether it says the same for all arguments
		size_t places; // how many largest parts that are `missing` it holds, up to `most`
	};
	static constexpr size_t most = std::numeric_limits<size_t>::max() / 2;

	// That of @p n; nothing where another operator stands in it.
	std::optional<part> of(tref n) {
		if (!is<node, tau::wff>(n)) return {};
		if (auto it = known.find(n); it != known.end()) return it->second;
		poll_limits();
		const auto f = find(n);
		known.emplace(n, f);
		return f;
	}

	// The largest parts of @p n that are `missing`, by how far back they lie, where one of
	// them stands in it more than once; else none.
	std::map<int_t, trefs> repeated(tref n) {
		std::map<int_t, trefs> backs;
		size_t once = 0;
		auto enter = [&](tref x) {
			const auto f = of(x);
			if (!f || !f->missing) return true;
			backs[f->back].push_back(x);
			++once;
			return false;
		};
		pre_order<node>(n).visit_unique(enter);
		return of(n)->places > once ? backs : std::map<int_t, trefs>{};
	}

private:
	subtree_map<node, std::optional<part>> known;

	static bool is_closed(tref n) {
		return !tau::get(n).find_top(is<node, tau::capture>)
			&& std::ranges::all_of(get_free_vars<node>(n), [](tref v) {
				return is_child<node, tau::io_var>(v)
					|| is_child<node, tau::uconst_name>(v); });
	}

	std::optional<part> find(tref n) {
		const auto& t = tau::get(n);
		if (t.child_is(tau::constraint) || t.equals_T() || t.equals_F()
			|| is_read_comparison<node>(n))
		{
			// a function has reads of its own, by its rules
			if (t.find_top(is<node, tau::ref>)) return {};
			const int_t back = furthest_read_back<node>(n)
				? get_deepest_lookback<node>(n) : 0;
			return part{ back, back > 0, is_closed(n), back > 0 ? size_t{ 1 } : 0 };
		}
		const auto& op = t[0];
		if (!is_connective(op.value.nt)) return {};
		part all{ 0, true, true, 0 };
		for (size_t i = 0; i < op.children_size(); ++i) {
			const auto f = of(op.child(i));
			if (!f) return {};
			all.missing = all.missing && f->missing && (i == 0 || f->back == all.back);
			all.back = std::max(all.back, f->back);
			all.closed = all.closed && f->closed;
			all.places = std::min(all.places + f->places, most);
		}
		// what is known at a step where a sample is missing counts with its value there
		if (!all.missing && !all.closed) return {};
		if (all.missing) all.places = 1;
		return all;
	}
};

// What a formula of comparisons and clocks can say where the reads @p open lack their
// samples, each comparison with a truth of its own at each place: a set of formulas in what
// is known there. `(A && P) || (B && Q)` can say F, P, Q and `P || Q`. open_ends has the
// least and the greatest of them. A part that stands in it many times is asked once.
template <NodeType node>
struct open_values {
	using tau = tree<node>;
	using id = data_bdd::id;
	explicit open_values(const subtree_set<node>& open) : open(open) {}

	const std::set<id>& of(tref f) {
		if (auto it = done.find(f); it != done.end()) return it->second;
		std::set<id> all;
		const auto& t = tau::get(op_of<node>(f));
		if (t.is(tau::wff_t)) all = { data_bdd::T };
		else if (t.is(tau::wff_f)) all = { data_bdd::F };
		else if (is_connective(t.value.nt)) {
			std::vector<id> of_operand;
			auto each = [&](auto& self) -> void {
				if (of_operand.size() == t.children_size()) {
					poll_limits();
					all.insert(connective_value(t.value.nt, diagrams,
						[&](size_t i) { return of_operand[i]; }));
					return;
				}
				for (id x : of(t.child(of_operand.size()))) {
					of_operand.push_back(x);
					self(self);
					of_operand.pop_back();
				}
			};
			each(each);
		} else if (t.find_top([&](tref n) { return open.contains(n); }))
			all = { data_bdd::F, data_bdd::T };
		else {
			const auto [it, fresh] = numbers.emplace(f, known.size());
			if (fresh) known.push_back(f);
			all = { diagrams.var(static_cast<uint32_t>(it->second)) };
		}
		return done.emplace(f, std::move(all)).first->second;
	}

	tref as_formula(id x) {
		if (x == data_bdd::T) return tau::_T();
		if (x == data_bdd::F) return tau::_F();
		if (auto it = texts.find(x); it != texts.end()) return it->second;
		const auto [var, lo, hi] = diagrams.nodes[x];
		const tref yes = as_formula(hi), no = as_formula(lo);
		use_hooks_guard<node> hooks_on(true);
		return texts.emplace(x,
			tau::build_wff_conditional(known[var], yes, no)).first->second;
	}

private:
	const subtree_set<node>& open;
	data_bdd diagrams{ data_bdd::max_ids };
	subtree_map<node, std::set<id>> done;
	subtree_map<node, size_t> numbers; // of what is known, as in `known`
	trefs known;
	std::map<id, tref> texts;
};

// A condition on a parameter needs a typed variable. A forwarded read
// also needs its clock until the selected text has its captures back.
// The inner search compares the whole relation. An argument that still
// needs the outer index can wait with the other actual parameters.
template <NodeType node>
static auto parameter_names(trefs params, const subtree_map<node, tref>& passed = {},
	tref round = nullptr) {
	using tau = tree<node>;
	subtree_map<node, tref> names, back;
	if (round)
		for (tref a : second_order::call_arguments<node>(unwrap_to_ref<node>(round)))
			for (tref at : tau::get(a).select_top(is<node, tau::offsets>))
				if (tau::get(at).find_top(is<node, tau::capture>)) {
					params.push_back(a);
					break;
				}
	for (tref b : params) {
		const auto& t = tau::get(b);
		if (!t.is(tau::bf) || names.contains(b)) continue;
		if (!round && !t.child_is(tau::capture)) continue;
		const auto it = t.child_is(tau::capture) ? passed.find(t.first()) : passed.end();
		const std::string name = "parameter " + std::to_string(names.size());
		const tref read = it == passed.end() ? nullptr : furthest_read_back<node>(it->second);
		const tref v = read ? tau::build_out_var_at_t_minus(name,
			static_cast<size_t>(lookback_of_trace<node>(read)),
			t.get_ba_type(), get_var_name<node>(time_of_read<node>(read)))
			: tau::build_bf_variable(name, t.get_ba_type());
		names.emplace(b, v);
		back.emplace(v, b);
	}
	return std::pair{ std::move(names), std::move(back) };
}

// The inner search is over all arguments. Only the selected text belongs
// to this rule. Give forwarded parameters distinct names until it is
// written out. A call that needs the outer index must wait for its round.
template <NodeType node>
static result<tref> with_fixed_points(tref n, const rr<node>& original,
	const expansion_rules<node>& defs, const subtree_map<node, tref>& passed,
	std::optional<rr_sig> finite_rule = {})
{
	using tau = tree<node>;
	result<tref> r;
	if (fixed_point_transformer<node>(original).reaches_circular_value(n))
		return r.with_value(nullptr);
	const auto [names, back] = parameter_names<node>(
		tau::get(n).select_top(is_child<node, tau::capture>), passed, finite_rule ? n : nullptr);
	const tref named = rewriter::replace<node>(n, names);
	tref text;
	if (finite_rule) {
		if (tau::get(named).find_top(is<node, tau::capture>)) return r.with_value(nullptr);
		// Check the original edges, including calls inside the named arguments.
		const auto inner = rules_reached<node>(calls_in<node>(n), original.rec_relations);
		// Calls back into this family are part of the state the outer
		// search compares. Otherwise the inner search has fewer rules.
		for (const auto& [head, _] : inner)
			if (get_rr_sig<node>(head->get()) == *finite_rule) return r.with_value(nullptr);
		TAU_TRY(text, expand_calls<node>(rr<node>(inner, tau::geth(named)), true,
			tau::facts_place::refused, true));
	} else {
		TAU_TRY(text, calls_and_fixed_points_written_out<node>(
			rr<node>(original.rec_relations, tau::geth(named))));
	}
	return r.with_value(defs.holds_fpcall(text) ? nullptr
		: rewriter::replace<node>(text, back));
}

// Stands behind the name of a relation where its rules are written for the reads that a
// call passes to them (with_missing_samples). No name that is typed holds a blank.
inline constexpr const char* passed_reads_suffix = " with reads ";

// Before folding, guard each comparison by its clock. A separate
// stream for each place preserves its choice before that clock. With
// @p joined, a formula of such comparisons has one stream (missing_parts),
// and one that a formula with more in it repeats keeps both ends between
// clocks, and between the ends one truth, or with @p exact a choice of what it can
// say (open_values). A growing recursive substitution keeps only its clocks and
// reports the read in @p uncertain. @p comparisons has what each stands for. With @p mark
// the start marks it, by a stream of two values.
// A comparison reads what a function reads that it calls. At the index of the round this can
// be another rule in each round, so a relation with the heads and the calls of the function
// says at which steps its samples exist.
template <NodeType node>
struct with_missing_samples {
	using tau = tree<node>;

	const rewriter::rules& rules;
	subtree_map<node, tref>& reads;
	std::map<std::string, missing_in_rounds::comparison>& comparisons;
	const bool joined, exact;
	const rr<node>& original;
	tref& uncertain;
	const bool mark;

	result<rewriter::rules> operator()() {
		use_hooks_guard<node> hooks_off(false);
		rewriter::rules out = rules;
		for (auto& [_, body] : out) if (tau::get(body->get()).is(tau::wff))
			body = tau::geth(written(body->get()));
		// a variant can ask for more of them
		for (size_t i = 0; i < todo.size(); ++i) out.push_back(variant(todo[i]));
		passed.clear();
		if (!behind.empty()) for (const auto& [head, body] : rules) {
			if (!tau::get(body->get()).is(tau::bf) || !get_rr_sig<node>(head->get()).offset_arity
				|| !read_behind(head->get())) continue;
			const htref own = tau::geth(samples_of(head->get()));
			const tref there = steps_there(body->get());
			out.emplace_back(own, tau::geth(there ? there : tau::_T()));
			// at an index where the rule would step below 0 the function itself has no value
			out.emplace_back(own, tau::geth(tau::_T()));
		}
		return said.with_value(std::move(out));
	}

	const std::shared_ptr<const expansion_rules<node>> defs = rules_of<node>(rules);
	const std::set<std::pair<rr_sig, size_t>> used = defs->observed_arguments();
	result<rewriter::rules> said{}; // with what the inner searches report
	missing_parts<node> parts{};
	// Keep the executable call intact. Only the index and observed arguments distinguish
	// the comparisons brought by this occurrence: the rule @p rule is written once more
	// for the reads that @p call passes to it, under the name @p symbol.
	struct request { size_t rule; tref symbol, call, body; };
	std::vector<request> todo{};
	std::map<trefs, tref> variants{};   // the names, by the call and its arguments
	subtree_map<node, tref> passed{};   // the arguments of the rule that is written now
	std::map<rr_sig, tref> behind{};    // by read_behind

	static tref clock(tref read) {
		return step_clock<node>(tau::ctn_gteq, get_var_name<node>(time_of_read<node>(read)),
			static_cast<size_t>(lookback_of_trace<node>(read)));
	}

	// a truth for @p c at the steps where it lacks its sample @p read
	tref sample(tref c, tref read, bool beside_known = false) {
		const auto time = get_var_name<node>(time_of_read<node>(read));
		const auto back = static_cast<size_t>(lookback_of_trace<node>(read));
		const std::string name = std::string(zero_open_mark_prefix)
			+ (beside_known ? "known_" : "round_") + std::to_string(reads.size());
		const tref own = tau::build_out_var_at_t_minus(name, back, mark
			? get_ba_type_id<node>(bool_carrier_type<node>())
			: tau::get(read).get_ba_type(), time);
		reads.emplace(tau::get(own).first(), read);
		comparisons.emplace(name, missing_in_rounds::comparison{ c, read });
		return tau::build_bf_eq_0(own);
	}

	// @p there: the steps where @p c has its samples, all of them from @p read on
	tref kept(tref c, tref read, tref there) {
		return tau::build_wff_conditional(there, c, sample(c, read)); }

	// One of the formulas @p values, chosen by truths of their own at the steps before the
	// clock of @p n. A message names each by one of @p parts, those of @p n that read as far
	// back as it does. @p choices has the truths made so far for @p n.
	tref one_of(open_values<node>& values, std::span<const data_bdd::id> ways,
		tref n, const trefs& last_parts, trefs& choices, size_t k = 0)
	{
		if (ways.size() == 1) return values.as_formula(ways.front());
		if (k == choices.size()) {
			const tref c = last_parts[std::min(k, last_parts.size() - 1)];
			choices.push_back(tau::build_wff_conditional(clock(furthest_read_back<node>(n)),
				tau::_T(), sample(c, furthest_read_back<node>(c))));
		}
		const size_t half = ways.size() / 2;
		const tref choice = choices[k];
		const tref yes = one_of(values, ways.subspan(half), n, last_parts, choices, k + 1);
		return tau::build_wff_conditional(choice, yes,
			one_of(values, ways.first(half), n, last_parts, choices, k + 1));
	}

	// @p n, which has the parts @p backs that lack a sample, by how far back they lie
	tref kept_between(tref n, const std::map<int_t, trefs>& backs) {
		const tref read = furthest_read_back<node>(n);
		const auto time = get_var_name<node>(time_of_read<node>(read));
		auto from = [&time](int_t k) { return step_clock<node>(tau::ctn_gteq, time, k); };
		tref least = tau::_F(), most = from(backs.rbegin()->first), between = tau::_F();
		trefs choices;
		int_t there = 0; // samples up to so far back exist
		for (const auto& [back, _] : backs) {
			subtree_set<node> open;
			for (tref v : tau::get(n).select_all(is_child<node, tau::io_var>))
				if (lookback_of_trace<node>(v) > there) open.insert(v);
			tref here;
			{
				use_hooks_guard<node> hooks_on(true);
				std::map<tref, open_ends<node>> done;
				const auto ends = open_ends<node>::of(n, open, done);
				here = tau::build_wff_neg(from(back));
				if (there) here = tau::build_wff_and(from(there), here);
				least = tau::build_wff_or(least, tau::build_wff_and(here,
					ends.least.template as_formula<node>()));
				most = tau::build_wff_or(most, tau::build_wff_and(here,
					ends.greatest.template as_formula<node>()));
			}
			if (exact) {
				open_values<node> values{ open };
				const auto& all = values.of(n);
				const std::vector<data_bdd::id> ways(all.begin(), all.end());
				between = tau::build_wff_or(between, tau::build_wff_and(here,
					one_of(values, ways, n, backs.rbegin()->second, choices)));
			}
			there = back;
		}
		return tau::build_wff_or(least, tau::build_wff_and(most, tau::build_wff_conditional(
			clock(read), n, exact ? between : sample(n, read, true))));
	}

	// The furthest read of the rules that the function call @p call reaches.
	tref read_behind(tref call) {
		const auto [it, fresh] = behind.try_emplace(get_rr_sig<node>(call), nullptr);
		if (fresh) for (const auto& [_, body] : rules_reached<node>({ it->first }, rules))
			it->second = further_back<node>(it->second,
				furthest_read_back<node>(body->get()));
		return it->second;
	}

	// The furthest read of @p n with those of the functions it calls.
	tref furthest(tref n) {
		tref read = furthest_read_back<node>(n);
		for (tref call : tau::get(n).select_all(is<node, tau::bf_ref>))
			read = further_back<node>(read, read_behind(call));
		return read;
	}

	// the relation that says whether the samples of the function call @p call exist
	static tref samples_of(tref call) {
		const auto& ref = tau::get(unwrap_to_ref<node>(call));
		return build_wff_ref<node>(unwrap_to_ref<node>(with_call_part<node>(call,
			tau::get(tau::sym, "samples of " + ref[0].get_string()))));
	}

	// The steps where each sample exists that @p n reads, or nullptr where it reads none.
	tref steps_there(tref n) {
		tref read = furthest_read_back<node>(n), there = nullptr;
		for (tref x : tau::get(n).select_all(is<node, tau::capture>))
			if (const auto it = passed.find(x); it != passed.end())
				read = further_back<node>(read, furthest(it->second));
		for (tref call : tau::get(n).select_all(is<node, tau::bf_ref>)) {
			const tref own = read_behind(call);
			if (!own) continue;
			if (!get_rr_sig<node>(call).offset_arity || has_empty_place<node>(call)) {
				read = further_back<node>(read, own);
				continue;
			}
			const tref say = samples_of(call);
			there = there ? tau::build_wff_and(there, say) : say;
		}
		if (!read) return there;
		return there ? tau::build_wff_and(clock(read), there) : clock(read);
	}

	// @p n with the arguments of the rule that is written now
	tref instance(tref n) const {
		return passed.empty() ? n : rewriter::replace<node>(n, passed); }

	// @p n with a truth for each comparison at the steps where it lacks its sample
	tref written(tref n) {
		poll_limits();
		if (is_definition_call<node>(n) && tau::get(n).is(tau::wff)) return written_call(n);
		if (const auto f = joined && passed.empty() ? parts.of(n) : std::nullopt) {
			if (f->missing) {
				const tref read = furthest_read_back<node>(n);
				return kept(n, read, clock(read));
			}
			if (const auto backs = parts.repeated(n); !backs.empty())
				return kept_between(n, backs);
		}
		if (!is_read_comparison<node>(n)) return written_inside(n);
		// The reads of a function belong to the comparison that calls it,
		// also where its value folds. Without a value the round says why.
		if (defs->holds_fpcall(n) && std::ranges::any_of(rules_reached<node>(
			calls_in<node>(n), original.rec_relations), [](const auto& rule) {
				return get_deepest_lookback<node>(rule.second->get()) > 0; }))
			if (auto text = with_fixed_points<node>(n, original, *defs, passed); text.has_value())
				if (tref whole = *said.merge_take(std::move(text)))
					return written(whole);
		const tref read = furthest(instance(n));
		return read ? kept(n, read, steps_there(n)) : n;
	}

	tref written_inside(tref n) {
		return rewrite_children<node>(n, [this](tref c, size_t) { return written(c); }); }

	// The call @p n of a relation. Where a read is passed to a rule with an index, the call
	// goes to the rule written for that read (variant).
	tref written_call(tref n) {
		const tref ref = unwrap_to_ref<node>(n);
		const rr_sig sig = get_rr_sig<node>(ref);
		const auto [call, composed] = observed_call(n);
		const tref read = furthest(call);
		if (!read) return written_inside(n);
		if (!sig.offset_arity && defs->fixed_point(ref)) {
			const auto text = said.merge_take(with_fixed_points<node>(n, original, *defs, passed));
			return text && *text ? written(*text) : n;
		}
		if (!defs->by_call.contains(sig)) return n;
		trefs key{ tau::trim_right_sibling(n), tau::trim_right_sibling(call) };
		// A recursive composition can have infinitely many texts.
		// Its clocks still determine the bounds.
		if (composed && calls_can_come_back<node>(rr<node>(rules, tau::geth(n)))) {
			uncertain = read;
			key.pop_back();
			for (tref a : second_order::call_arguments<node>(unwrap_to_ref<node>(call)))
				key.push_back(furthest(a));
		}
		const auto [it, fresh] = variants.try_emplace(std::move(key), nullptr);
		if (fresh) {
			const auto taken = defs->at_index(n);
			if (taken.fit == rule_fit::no) return n;
			it->second = tau::get(tau::sym, tau::get(ref)[0].get_string()
				+ passed_reads_suffix + std::to_string(variants.size()));
			if (taken.fit == rule_fit::takes)
				todo.push_back({ taken.rule, it->second, call, taken.body });
			else
				for (size_t i : defs->by_call.at(sig))
					todo.push_back({ i, it->second, call, defs->ordered[i].second->get() });
		}
		return it->second ? with_call_part<node>(n, it->second) : n;
	}

	// The call @p n with its arguments, those that no rule looks at as 0, and whether
	// another one is made of an argument of the rule that is written now.
	std::pair<tref, bool> observed_call(tref n) const {
		const tref ref = unwrap_to_ref<node>(n);
		const rr_sig sig = get_rr_sig<node>(ref);
		const tref call = instance(n);
		if (!sig.offset_arity || !defs->by_call.contains(sig)) return { call, false };
		const auto args = second_order::call_arguments<node>(ref);
		bool composed = false;
		size_t j = 0;
		const tref kept = with_arguments<node>(call, [&](tref v, size_t type) {
			const size_t k = j++;
			if (!used.contains({ sig, k })) return tau::_0(type);
			const auto& a = tau::get(args[k]);
			composed = composed || (!passed.empty() && !a.child_is(tau::capture)
				&& a.find_top([this](tref x) { return passed.contains(x); }));
			return v;
		});
		return { kept, composed };
	}

	// The rule that @p asked wants, with the reads of its call.
	rewriter::rule variant(const request& asked) {
		const auto [k, symbol, call, body] = asked; // `todo` can grow meanwhile
		const tref head = defs->ordered[k].first->get();
		const auto params = second_order::call_arguments<node>(unwrap_to_ref<node>(head));
		const auto args = second_order::call_arguments<node>(unwrap_to_ref<node>(call));
		passed.clear();
		for (size_t j = 0; j < params.size(); ++j) {
			if (!tau::get(params[j]).child_is(tau::capture)) continue;
			tref& term = passed[tau::get(params[j]).first()];
			if (!term || further_back<node>(furthest(term), furthest(args[j]))
				!= furthest(term)) term = tau::get(args[j]).first();
		}
		return { tau::geth(with_call_part<node>(head, symbol)), tau::geth(written(body)) };
	}
};

// Where a round holds one comparison: whether at any place (@p count, the number of the
// places where they were counted, 2 for any more than one), and whether the round grows
// (1) or falls (-1) with the comparison at each of them. An argument is read in a condition
// that is joined to one of them (@p joined), or that one of them has to meet (@p met).
struct comparison_places {
	int count = 0, way = 0;
	bool joined = false, met = false;
	bool operator==(const comparison_places&) const = default;

	// at the place @p at of a body, for a call that is given no argument of the
	// round unless @p given
	comparison_places in(const comparison_places& at, bool given = true) const {
		const bool falls = at.way < 0;
		return { count, way * at.way, at.joined || (given && (falls ? met : joined)),
			at.met || (given && (falls ? joined : met)) };
	}
	comparison_places with(const comparison_places& o) const {
		if (!o.count) return *this;
		if (!count) return o;
		return { std::max(count, o.count), way == o.way ? way : 0,
			joined || o.joined, met || o.met };
	}
	// Whether one truth value for all places gives each round that values of their
	// own give: a round that grows with each place, or falls with each, and is the
	// same at all arguments but for conditions of one of the two kinds. In
	// `(x = 0 && A) || (x != 0 && A)` both kinds stand beside A, and x tells which
	// of the two counts.
	bool are_one() const { return count < 2 || (way && !(joined && met)); }
};

// Whether a letter stands in the index of the call @p ref, which can be any number yet.
template <NodeType node>
static bool letter_in_index(tref ref) {
	using tau = tree<node>;
	const tref index = tau::get(ref).find_top(is<node, tau::offsets>);
	return index && tau::get(index).find_top(is<node, tau::capture>);
}

// The formula @p fm with the calls at written numbers that reach a read of an earlier step
// as the rules @p rules say them there: each brings comparisons of its own. @p fm itself
// where such a call can come back. With @p terms_only only terms are written out: a term
// belongs to the comparison that reads it.
template <NodeType node>
static tref calls_at_numbers_written_out(const expansion_rules<node>& rules, tref fm,
	bool terms_only = false)
{
	using tau = tree<node>;
	auto at_number = [terms_only](tref n) {
		if (!is_definition_call<node>(n) || (terms_only && !is<node, tau::bf>(n))) return false;
		const tref ref = unwrap_to_ref<node>(n);
		return tau::get(ref).find_top(is<node, tau::offsets>)
			&& !letter_in_index<node>(ref) && !has_empty_place<node>(ref);
	};
	for (tref call : tau::get(fm).select_top(at_number)) if (
		calls_can_come_back<node>(rr<node>(rules.ordered, tau::geth(call)))) return fm;
	auto reads_back = [&](tref call) {
		// Forwarded reads already have an indexed body. Keep its call
		// boundary so that two uses can still take independent ends.
		if (furthest_read_back<node>(call)) return is<node, tau::bf>(call);
		return std::ranges::any_of(
			rules_reached_from_main<node>(
				rr<node>(rules.ordered, tau::geth(call))).rec_relations,
			[](const rewriter::rule& rule) {
				return get_deepest_lookback<node>(rule.second->get()) > 0; });
	};
	int_t largest_id = find_biggest_var_id<node>(fm);
	auto body = [&](tref n) -> tref {
		while (at_number(n) && reads_back(n)) {
			poll_limits();
			expansion_round round;
			expansion_pass<node> pass(rules, round);
			pass.largest_id = largest_id;
			std::vector<size_t> branches;
			const auto taken = pass.rule_of(n, false, &branches);
			if (taken.fit != rule_fit::takes) break;
			largest_id = pass.largest_id;
			n = taken.body;
		}
		return n;
	};
	return canonize_quantifier_ids<node>(pre_order<node>(fm).apply_unique(body));
}

// The rules @p rules with the calls at written numbers in their bodies written out, those
// that can lack a sample. Any other says at each step what its text says, however long
// that is: q[32] under `q[n]() := q[n-1]() && q[n-2]()`. Where the arguments of a call
// choose its rule, the bodies stand under conditions on them.
template <NodeType node>
static rewriter::rules with_calls_at_numbers_written_out(rewriter::rules rules) {
	using tau = tree<node>;
	use_hooks_guard<node> hooks_off(false); // a comparison with the read stays whole
	const auto by = rules_of<node>(rules);
	for (auto& [head, body] : rules) {
		const tref ref = unwrap_to_ref<node>(head->get());
		const auto [named, parameter] = parameter_names<node>(
			ref ? second_order::call_arguments<node>(ref) : trefs{});
		body = tau::geth(rewriter::replace<node>(calls_at_numbers_written_out<node>(*by,
			rewriter::replace<node>(body->get(), named)), parameter));
	}
	return rules;
}

// The name @p name of a relation as it was typed (passed_reads_suffix).
inline std::string name_as_typed(const std::string& name) {
	return name.substr(0, name.find(passed_reads_suffix)); }

inline rr_sig relation_as_typed(rr_sig sig) {
	const std::string name = dict(sig.name), typed = name_as_typed(name);
	if (typed.size() != name.size()) sig.name = dict(typed);
	return sig;
}

// What the bodies of the rules hold, each at its place there and with the steps where the
// clocks around it leave it a say: the missing samples as with_missing_samples writes them,
// and the calls.
template <NodeType node>
struct bodies_with_samples {
	using tau = tree<node>;
	using step_set = early_time_detail::step_set;

	struct place { tref own; comparison_places at; step_set say; };
	struct called {
		rr_sig to;
		std::vector<size_t> taken; // the bodies that can stand for it
		comparison_places at;
		bool given; // whether it is given an argument of the body
		bool back;  // whether it leads back to the relation of the body at a letter
		step_set say;
	};
	struct content {
		bool takes_any = true;
		std::vector<place> samples;
		std::vector<called> calls;
	};

	const expansion_rules<node>& rules;
	// Those of the rules, by their numbers, and after them each one at a number that a call
	// has in its index. `q[5]` under `q[n]() := q[n-2]()` calls q[3] and q[1], and never q[0].
	std::vector<content> bodies;

	bodies_with_samples(const expansion_rules<node>& rules, const subtree_map<node, tref>& reads)
		: rules(rules), reads(reads), at_number(rules.rules.size())
	{
		for (const auto& [own, _] : reads) deepest = std::max(deepest, missing_until(own));
		for (const auto& e : rules.rules) texts.push_back(e.rule.second->get());
		for (size_t i = 0; i < texts.size(); ++i) {
			poll_limits();
			content& x = bodies.emplace_back();
			const tref head = is_rule(i) ? rules.head_of(i) : nullptr;
			if (head) x.takes_any = takes_any_arguments<node>(head);
			const rr_sig own = head ? get_rr_sig<node>(head) : rr_sig{};
			// clear() would cost what the largest body took
			decltype(readings)().swap(readings);
			read(x, texts[i], { 1, 1 }, step_set::all(), head ? &own : nullptr);
		}
	}

	// whether the body @p k is that of a rule, and not one at a number
	bool is_rule(size_t k) const { return k < rules.rules.size(); }

	static size_t missing_until(tref own) {
		return static_cast<size_t>(get_io_var_shift<node>(own)); }

	// the relation whose rounds the call @p ref asks for, or its own
	rr_sig asked_by(tref ref) const {
		const rr_sig* rounds = rules.fixed_point(ref);
		return rounds ? *rounds : get_rr_sig<node>(ref);
	}
	std::vector<size_t> taken_by(const rr_sig& sig) const {
		const auto it = rules.by_call.find(sig);
		return it == rules.by_call.end() ? std::vector<size_t>{} : it->second;
	}

	// A call is read at the step of its caller, so each step stands alone, and places
	// that count at different steps are not beside each other. What counts changes only
	// where one of the sets begins or ends.
	std::set<size_t> steps() const {
		std::set<size_t> all;
		auto ends_of = [&all](const step_set& say) {
			for (const auto& [first, last] : say.iv) {
				all.insert(first);
				if (last != early_time_never) all.insert(last + 1);
			}
		};
		for (const content& body : bodies) {
			for (const auto& x : body.samples) ends_of(x.say);
			for (const auto& c : body.calls) ends_of(c.say);
		}
		return all;
	}

private:
	const subtree_map<node, tref>& reads;
	size_t deepest = 0;
	trefs texts; // of the bodies
	std::vector<subtree_map<node, size_t>> at_number; // by the rule and the index
	subtree_unordered_map<node, bool> known;    // by reads_argument
	std::map<rr_sig, std::set<rr_sig>> reached; // the relations that a call can reach
	// Where the parts of a body were read, and how often. With its calls written out a body
	// shares them: q[40] under `q[n]() := q[n-1]() && q[n-2]()` holds q[0] more than a hundred
	// million times. The places are counted up to two, so a third reading of a part at the
	// same place and steps says nothing new.
	struct reading { comparison_places at; step_set say; int times; };
	subtree_unordered_map<node, std::vector<reading>> readings;

	bool was_read_twice(tref n, const comparison_places& at, const step_set& say) {
		auto& of = readings[n];
		for (reading& x : of) if (x.at == at && x.say.iv == say.iv) return ++x.times > 2;
		of.push_back({ at, say, 1 });
		return false;
	}

	// The missing sample of the comparison A that @p t holds as with_missing_samples
	// writes it: `[t >= k] && A || ![t >= k] && own = 0` (build_wff_conditional).
	tref sample_of(const tau& t) const {
		if (!t.is(tau::wff_or)) return nullptr;
		const auto& missing = t[1][0];
		if (!missing.is(tau::wff_and) || !missing[1].child_is(tau::bf_eq)) return nullptr;
		const tref own = missing[1][0][0].first();
		return reads.contains(own) ? own : nullptr;
	}

	// Whether @p n reads an argument of its rule, or a variable bound around it, at a step
	// where a sample is missing: no index, and no comparison that lacks one there too.
	bool reads_argument(tref n) {
		const auto [it, fresh] = known.try_emplace(n, false);
		if (!fresh) return it->second;
		bool found = false;
		subtree_set<node> bound;
		auto enter = [&](tref x) {
			const auto& t = tau::get(x);
			if (t.is(tau::offsets) || t.is(tau::constraint)) return false;
			if (tref own = sample_of(t); own && missing_until(own) == deepest) return false;
			if (is_logical_or_functional_quant<node>(x)) bound.insert(t.first());
			if (t.is(tau::variable)) {
				found = found || (!t.child_is(tau::io_var)
					&& !t.child_is(tau::uconst_name) && !bound.contains(x));
				return false;
			}
			found = found || t.is(tau::capture);
			return !found;
		};
		pre_order<node>(n).visit_unique(enter);
		return it->second = found;
	}

	bool leads_to(const rr_sig& call, const rr_sig& to) {
		const auto [it, fresh] = reached.try_emplace(call);
		if (fresh) for (const auto& rule : rules_reached<node>({ call }, rules.ordered))
			it->second.insert(relation_as_typed(get_rr_sig<node>(rule.first->get())));
		return it->second.contains(relation_as_typed(to));
	}

	std::vector<size_t> bodies_of(tref call) {
		const tref ref = unwrap_to_ref<node>(call);
		const auto taken = rules.at_index(call);
		if (taken.fit != rule_fit::takes) return taken_by(asked_by(ref));
		const tref index = tau::get(ref).find_top(is<node, tau::offsets>);
		const auto [it, fresh] = at_number[taken.rule].emplace(index, texts.size());
		if (fresh) texts.push_back(taken.body);
		return { it->second };
	}

	// Adds to @p x what stands in the part @p n of its body. @p say: the steps where the
	// truth of @p n counts for the body, one of @p own, or nullptr for a body at a number,
	// where no letter is left.
	void read(content& x, tref n, const comparison_places& at, const step_set& say,
		const rr_sig* own)
	{
		const auto& t = tau::get(n);
		if (tref sample = sample_of(t)) {
			if (say.min() < missing_until(sample)) x.samples.push_back({ sample, at, say });
		} else if (is_definition_call<node>(n)) {
			const tref ref = unwrap_to_ref<node>(n);
			const rr_sig to = asked_by(ref);
			x.calls.push_back({ relation_as_typed(to), bodies_of(n), at, reads_argument(ref),
				own && letter_in_index<node>(ref) && leads_to(to, *own), say });
		} else if (t.has_child() && !was_read_twice(n, at, say))
			for (size_t i = 0; i < t.children_size(); ++i)
		{
			comparison_places beside{ 1, operand_way(t.value.nt, i) };
			for (size_t j = 0; j < t.children_size(); ++j)
				if (j != i && is<node, tau::wff>(t.child(j))
					&& reads_argument(t.child(j)))
				{
					// in a condition of three both kinds stand beside a branch
					beside.met = t.is(tau::wff_and) || t.is(tau::wff_conditional);
					beside.joined = !t.is(tau::wff_and);
				}
			read(x, t.child(i), beside.in(at),
				early_time_detail::matters_at<node>(t, i, say), own);
		}
	}
};

// The relations whose rounds go on side by side, as those from r[0] and from r[1] do
// under `r[n]() := r[n-2]()`, or those of relations that take turns, each with the
// relations in whose rounds they stand. Under `r[n]() := r[n-1]() && r[n-2]()` none goes
// on beside the others.
template <NodeType node>
struct rounds_side_by_side {
	using tau = tree<node>;

	std::vector<std::pair<rr_sig, std::set<rr_sig>>> found;

	// those of the fixed points that @p main asks for
	rounds_side_by_side(const expansion_rules<node>& rules, tref main) : rules(rules) {
		for (tref call : tau::get(main).select_all(is<node, tau::ref>))
			if (const rr_sig* rounds = rules.fixed_point(call)) follow(*rounds);
	}

private:
	const expansion_rules<node>& rules;
	std::vector<rr_sig> path;
	std::set<rr_sig> entered;

	tref body_of(size_t k) const { return rules.rules[k].rule.second->get(); }

	// Whether each index of the call @p ref is that of the head of the rule @p k, or one
	// less: the rounds stand in one row then. After `r[n, 0]() := r[n-1, 1]()` or
	// `r[n, k, m]() := r[n-1, m, k]()` they go on side by side.
	bool in_one_row(size_t k, tref ref) const {
		return std::ranges::equal(indexes_of_ref<node>(ref),
			indexes_of_ref<node>(rules.head_of(k)),
			[](const call_index& next, const call_index& own) {
				return next == own || (own.kind == call_index::relative
					&& next == call_index{ own.kind, own.value + 1, own.name });
			});
	}

	// Whether each round of the rule @p k holds the round before it at the same arguments,
	// joined by `&&` with all the rest or by `||`. Whatever the bases say, such rounds only
	// fall or only grow.
	bool holds_the_round_before(size_t k) const {
		const tref head = rules.head_of(k);
		auto is_the_round_before = [&](tref part) {
			const tref ref = is_definition_call<node>(part)
				? unwrap_to_ref<node>(part) : nullptr;
			return ref && get_rr_sig<node>(ref) == get_rr_sig<node>(head)
				&& in_one_row(k, ref) && std::ranges::equal(
					second_order::call_arguments<node>(ref),
					second_order::call_arguments<node>(head),
					[](tref a, tref b) { return tau::subtree_equals(a, b); });
		};
		bool found = false;
		for (const auto joined : { tau::wff_and, tau::wff_or }) {
			auto enter = [&](tref n) {
				const auto& t = tau::get(n);
				if (!found && (t.is(joined) || t.child_is(joined))) return true;
				found = found || is_the_round_before(n);
				return false;
			};
			// each part once, also where the text holds it often
			pre_order<node>(body_of(k)).visit_unique(enter);
		}
		return found;
	}

	// Whether no rule of the relations @p round calls one of them at a letter without
	// holding the round before.
	bool stand_in_one_row(const std::vector<rr_sig>& round) const {
		auto goes_on = [&](tref ref) { return letter_in_index<node>(ref)
			&& std::ranges::contains(round, get_rr_sig<node>(ref)); };
		return std::ranges::all_of(round, [&](const rr_sig& x) {
			return std::ranges::all_of(rules.by_call.find(x)->second, [&](size_t k) {
				return std::ranges::none_of(tau::get(body_of(k)).select_all(
					is<node, tau::ref>), goes_on) || holds_the_round_before(k); }); });
	}

	void follow(const rr_sig& sig) {
		const auto it = rules.by_call.find(sig);
		if (it == rules.by_call.end() || !entered.insert(sig).second) return;
		path.push_back(sig);
		for (size_t k : it->second)
			for (tref ref : tau::get(body_of(k)).select_all(is<node, tau::ref>))
		{
			const rr_sig to = get_rr_sig<node>(ref);
			if (!to.offset_arity || !letter_in_index<node>(ref)) continue;
			const auto from = std::ranges::find(path, to);
			if (from == path.end()) follow(to);
			else if (!(to == sig && in_one_row(k, ref)) && !stand_in_one_row({ from, path.end() }))
			{
				auto& within = found.emplace_back(to, std::set<rr_sig>{}).second;
				for (const rr_sig& x : std::ranges::subrange(path.begin(), from + 1))
					within.insert(relation_as_typed(x));
			}
		}
		path.pop_back();
	}
};

// The rules that take what is left by one before them that takes some arguments only,
// as `r[1](x, x)` does, at an index that both can have. Behind `r[1](x, y)`, which takes
// all the others, nothing is left at 1 for `r[n](x, y)`.
template <NodeType node>
static std::vector<bool> rules_that_take_the_rest(const expansion_rules<node>& rules) {
	std::vector<bool> takes_the_rest(rules.rules.size());
	std::map<rr_sig, std::vector<size_t>> open; // those that leave some, by relation
	for (size_t k = 0; k < rules.rules.size(); ++k) {
		const tref head = rules.head_of(k);
		if (!head) continue;
		const auto own = indexes_of_ref<node>(head);
		// whether this rule can have an index of the rule @p j, or with @p each has them all
		auto meets = [&](size_t j, bool each) {
			return std::ranges::equal(own, indexes_of_ref<node>(rules.head_of(j)),
				[&](const call_index& x, const call_index& other) {
					const bool letter = x.kind == call_index::relative;
					// A letter that stands there twice is none: `r[n, n]` asks for an
					// equal index as `r[n, 0]` asks for 0.
					return (each ? letter && std::ranges::count(own, x) == 1
							: letter || other.kind == call_index::relative)
						|| (!letter && x == other); });
		};
		std::vector<size_t>& before = open[get_rr_sig<node>(head)];
		takes_the_rest[k] = std::ranges::any_of(before,
			[&](size_t j) { return meets(j, false); });
		if (!takes_any_arguments<node>(head)) before.push_back(k);
		else std::erase_if(before, [&](size_t j) { return meets(j, true); });
	}
	return takes_the_rest;
}

// The places of one comparison in the rounds, at a step @p step where its sample @p own is
// missing.
template <NodeType node>
struct places_at_step {
	using tau = tree<node>;
	using content = bodies_with_samples<node>::content;
	using called = bodies_with_samples<node>::called;
	using place = bodies_with_samples<node>::place;

	places_at_step(const bodies_with_samples<node>& all,
		const std::vector<bool>& takes_the_rest, tref own, size_t step)
		: all(all), takes_the_rest(takes_the_rest), own(own), step(step),
			at_a_number(all.bodies.size()), stands(all.bodies.size())
	{
		for (bool more = true; more; ) {
			poll_limits();
			more = false;
			counted.clear();
			// a body at a number mostly stands before those it calls
			for (size_t k = stands.size(); k-- > 0; ) {
				if (!all.is_rule(k)) {
					const int there = in_body(k, {});
					more = more || there != at_a_number[k];
					at_a_number[k] = there;
				}
				comparison_places x;
				for (const place& s : all.bodies[k].samples) if (holds_it(s)) x = x.with(s.at);
				for (const called& c : all.bodies[k].calls)
					if (early_time_detail::has_step(c.say, step))
						x = x.with(at(c.taken).in(c.at, c.given));
				more = more || x != stands[k];
				stands[k] = x;
			}
		}
	}

	// Whether the call @p ref asks for rounds in which the copies need choices of their own.
	// The rounds are compared at every step, whatever clock stands beside the call.
	bool are_apart(tref ref) {
		const rr_sig sig = get_rr_sig<node>(ref), rounds = all.asked_by(ref);
		if (!all.rules.fixed_point(ref)) return false;
		const auto taken = all.taken_by(rounds);
		comparison_places x = at(taken).in({ 1, 1 }, sig.arg_arity != 0);
		x.count = copies(taken, { relation_as_typed(rounds) });
		return !x.are_one();
	}

	// Whether the rounds of @p sig have it twice when those of @p within are being written.
	bool brought_twice(const rr_sig& sig, const std::set<rr_sig>& within) {
		return copies(all.taken_by(sig), within) > 1;
	}

private:
	const bodies_with_samples<node>& all;
	const std::vector<bool>& takes_the_rest;
	const tref own;
	const size_t step;
	std::vector<int> at_a_number; // in_body for the bodies at a number
	// Where the comparison stands in each body with the calls written out
	std::vector<comparison_places> stands;
	std::map<std::pair<std::vector<size_t>, std::set<rr_sig>>, int> counted; // by copies

	bool holds_it(const place& x) const {
		return tau::subtree_equals(x.own, own) && early_time_detail::has_step(x.say, step);
	}

	// The same for a call that can take the bodies @p taken. The arguments choose among
	// those of several rules as the condition of a `? :` does.
	comparison_places at(const std::vector<size_t>& taken) const {
		comparison_places x;
		for (size_t k : taken) x = x.with(stands[k]);
		return taken.size() > 1 && std::ranges::any_of(taken, [&](size_t k) {
			return !all.bodies[k].takes_any; }) ? x.in({ 1, 1, true, true }) : x;
	}

	// At how many places (2 for any more than one) the body @p k has the comparison when
	// its calls are written out. @p within has the relations whose rounds are being
	// written: a call that leads back to one of them writes nothing anew. For the bodies
	// at a number, which can call each other in a long chain, at_a_number has it.
	int in_body(size_t k, const std::set<rr_sig>& within) {
		const content& body = all.bodies[k];
		int sum = std::ranges::any_of(body.samples, [this](const place& x) { return holds_it(x); });
		for (const called& c : body.calls) {
			if (!early_time_detail::has_step(c.say, step)
				|| (c.back && within.contains(c.to))) continue;
			if (c.taken.size() == 1 && !all.is_rule(c.taken.front())) {
				sum += at_a_number[c.taken.front()];
				continue;
			}
			std::set<rr_sig> next{ c.to };
			if (c.back) next.insert(within.begin(), within.end());
			sum += copies(c.taken, next);
		}
		return std::min(sum, 2);
	}

	// The same for a round with the rules @p taken of one relation, that one in @p within
	// too. A round that goes back to earlier ones holds what all its rules say, and so
	// does one that holds the bodies of several (rules_that_take_the_rest).
	int copies(const std::vector<size_t>& taken, const std::set<rr_sig>& within) {
		const auto [it, fresh] = counted.try_emplace(std::pair{ taken, within }, 0);
		if (!fresh) return it->second;
		poll_limits();
		const bool goes_back = std::ranges::any_of(taken, [this](size_t k) {
			return std::ranges::any_of(all.bodies[k].calls, [this](const called& c) {
				return c.back && early_time_detail::has_step(c.say, step); }); });
		int sum = 0;
		for (size_t k : taken) {
			const int there = in_body(k, within);
			sum = goes_back || (taken.size() > 1 && takes_the_rest[k])
				? sum + there : std::max(sum, there);
		}
		return it->second = std::min(sum, 2);
	}
};

// The first read whose copies need separate choices, or nullptr.
// Collect all such marks when @p separate is supplied.
// A call is short for its text. So a comparison of a rule that two calls reach is written
// more than once, and each has a truth value of its own at a missing sample. A call with a
// letter in its index that leads back to a relation whose round is being written is no such
// call: the rounds repeat what the rules say, and the copies of one comparison have one
// truth. In `p[n]() := q[n]() && !q[n]()` the calls lead to rounds of another relation, and
// each brings a comparison. The rules @p rules have one truth for all of them
// (with_missing_samples, @p reads), which is right where they are one to the round
// (comparison_places::are_one). Of rounds that go on side by side only one may have it.
// A place where a clock tells the truth at each step that lacks the sample, as in
// `[t < 1] || A`, is none.
template <NodeType node>
static tref read_of_several_comparisons(const expansion_rules<node>& rules,
	const subtree_map<node, tref>& reads, tref main, subtree_set<node>* separate)
{
	using tau = tree<node>;
	const bodies_with_samples<node> all(rules, reads);
	const std::set<size_t> steps = all.steps();
	const rounds_side_by_side<node> beside(rules, main);
	const std::vector<bool> takes_the_rest = rules_that_take_the_rest<node>(rules);
	const trefs main_calls = tau::get(main).select_all(is<node, tau::ref>);
	tref first = nullptr;
	for (size_t i = 0; i < rules.rules.size(); ++i)
		for (const auto& sample : all.bodies[i].samples)
			for (size_t step : steps)
	{
		if (step >= all.missing_until(sample.own)) break;
		if (!early_time_detail::has_step(sample.say, step)) continue;
		places_at_step<node> places(all, takes_the_rest, sample.own, step);
		// Of rounds that go on side by side each copy has a truth, whatever they do with it.
		if (std::ranges::none_of(main_calls, [&](tref ref) { return places.are_apart(ref); })
			&& std::ranges::none_of(beside.found, [&](const auto& x) {
				return places.brought_twice(x.first, x.second); })) continue;
		if (!first) first = reads.at(sample.own);
		if (!separate) return first;
		separate->insert(sample.own);
		break;
	}
	return first;
}

// The rules of @p nso_rr that its main formula reaches, with the calls in their
// bodies of definitions without an index expanded by @p rules, the rules of
// @p nso_rr with captures: an argument is then in the comparisons that read it.
// So are the calls of a rule at a written index whose body calls nothing.
// A call of which the parameters leave open which rule takes it stays: it is
// told where the parameters have their values. The result has captures.
template <NodeType node>
static result<rr<node>> with_definitions_in_bodies_expanded(
	const rr<node>& nso_rr, const expansion_rules<node>& rules)
{
	using tau = tree<node>;
	result<rr<node>> r;
	auto calls = [](const rewriter::rule& rule) {
		return tau::get(rule.second->get()).find_top(is<node, tau::ref>) != nullptr; };
	auto index_of = [](const rewriter::rule& rule) {
		return tau::get(rule.first->get()).find_top(is<node, tau::offsets>); };
	rewriter::rules plain;
	for (const auto& rule : rules.ordered) {
		const rr_sig sig = get_rr_sig<node>(tau::trim(rule.first->get()));
		const tref index = index_of(rule);
		if (sig.offset_arity == 0 ? !rules.fixed_point(rule.first->get())
			: !tau::get(index).find_top(is<node, tau::capture>)
				// the arguments tell which rule at this index takes a call
				&& std::ranges::none_of(rules.candidates(rule.first->get()), [&](size_t i) {
					const auto& other = rules.ordered[i];
					return calls(other) && tau::subtree_equals(index_of(other), index); }))
			plain.push_back(rule);
	}
	const auto by_plain = rules_of<node>(plain);
	rr<node> out = rules_reached_from_main<node>(nso_rr);
	use_hooks_guard<node> hooks_off(false); // a comparison with the read stays whole
	for (auto& [head, body] : out.rec_relations) {
		TAU_TRY(tref expanded, expand_until_settled<node>(*by_plain,
			body->get(), true));
		if (tau::get(expanded).find_top(is<node, tau::bf_ref>))
			expanded = calls_at_numbers_written_out<node>(rules, expanded, true);
		if (expanded != body->get())
			body = tau::geth(canonize_quantifier_ids<node>(expanded));
	}
	return r.with_value(transform_ref_args_to_captures<node>(out));
}

// Carry the least and greatest truth of each rule together. Each
// occurrence of a call gets both ends, so opposite uses need not make
// the same choice. A comparison is open only on the missing side of
// its clock (with_missing_samples). The writer still has the original
// rules for the text selected by the search.
template <NodeType node>
static rewriter::rules with_round_bounds(const rewriter::rules& rules,
	const subtree_set<node>& open, missing_in_rounds& missing)
{
	using tau = tree<node>;
	using ends = open_ends<node>;
	use_hooks_guard<node> hooks_off(false);
	const tref bit = tau::build_bf_variable("which end of the round",
		get_ba_type_id<node>(bool_carrier_type<node>()));
	missing.variable = bit;
	const tref choose = tau::build_bf_eq_0(bit);
	const auto defs = rules_of<node>(rules);
	auto at_end = [](tref call, bool high) {
		const auto& ref = tau::get(unwrap_to_ref<node>(call));
		return with_call_part<node>(call, tau::get(tau::sym,
			(high ? "upper " : "lower ") + ref[0].get_string()));
	};
	// Use precisely the operand nodes that open_ends visits, including
	// through parentheses. Its memo keys include the right sibling.
	std::map<tref, ends> done;
	auto of = [&](auto& self, tref f) -> ends {
		if (auto it = done.find(f); it != done.end()) return it->second;
		poll_limits();
		const tref op = op_of<node>(f);
		if (op && tau::get(op).is(tau::wff_ref)) {
			const tref call = tau::get(tau::wff, op);
			// A nested fixed point selects its own round first.
			if (is_definition_call<node>(call) && !defs->candidates(call).empty())
				return done.emplace(f, ends::formulas(
					at_end(call, false), at_end(call, true))).first->second;
		}
		for (tref c : tau::get(op ? op : f).children())
			if (tau::get(c).is(tau::wff)) self(self, c);
		return ends::of(f, open, done);
	};
	rewriter::rules out;
	for (const auto& [head, body] : rules) {
		if (!tau::get(body->get()).is(tau::wff)) {
			out.emplace_back(head, body);
			continue;
		}
		const auto pair = of(of, body->get());
		const tref low = pair.least.template as_formula<node>();
		const tref high = pair.greatest.template as_formula<node>();
		out.emplace_back(head, tau::geth(tau::subtree_equals(low, high) ? low
			: tau::build_wff_conditional(choose, high, low)));
		out.emplace_back(tau::geth(at_end(head->get(), false)), tau::geth(low));
		out.emplace_back(tau::geth(at_end(head->get(), true)), tau::geth(high));
	}
	return out;
}

// As calls_written_out, for a formula over infinite traces, with the value in place of
// each call that asks for a fixed point, one that a body or a value brings in too. The
// fixed points come first, as in the evaluation: a call beside one can have no say
// then. A call that needs its own value stays, and the evaluation says so. With @p mark
// the text is started at step 0 with a mark for each comparison left open, and a value
// that hangs on some holds these marks (with_marks_of_each_call).
template <NodeType node>
result<tref> calls_and_fixed_points_written_out(rr<node> defs, bool mark) {
	using tau = tree<node>;
	result<tref> r;
	const text_of_its_own_scope own;
	// infinite traces, also on a line that sets them where the session has finite ones
	const ltl_semantics_scope decision, reading;
	defs = binders_numbered<node>(std::move(defs));
	const auto rules = rules_of<node>(defs.rec_relations);
	bool exact = false; // what lacks a sample beside what is known (open_values)
	for (std::unordered_set<tref> seen;;) {
		check_limits();
		if (rules->holds_fpcall(defs.main->get())) {
			rr<node> rounds = transform_ref_args_to_captures<node>(defs);
			subtree_map<node, tref> reads;
			std::map<std::string, missing_in_rounds::comparison> comparisons;
			std::vector<std::vector<rounds_at_steps>> choices;
			missing_in_rounds missing;
			tref only = nullptr; // the call that gets its value now, or nullptr for each
			bool between_ends = false;
			auto read_of_several = [&](const rewriter::rules& said, bool joined,
				subtree_set<node>* separate = nullptr) -> result<bool> {
				result<bool> r;
				reads.clear();
				comparisons.clear();
				missing = {};
				missing.comparisons = &comparisons;
				missing.between_ends = &between_ends;
				if (mark) missing.choices = &choices;
				TAU_TRY(rounds.rec_relations, (with_missing_samples<node>{ said, reads,
					comparisons, joined, exact, defs, missing.read, mark }()));
				if (reads.empty()) return r.with_value(false);
				if (!missing.read) missing.read = read_of_several_comparisons<node>(
					*rules_of<node>(rounds.rec_relations), reads,
					only ? only : defs.main->get(), separate);
				else if (separate) for (const auto& [sample, _] : reads) separate->insert(sample);
				return r.with_value(missing.read != nullptr);
			};
			// a constant reads the past before its start, and an update the steps played
			if (!tau_constant_shift && !tau_value_shift && !missing_in_update
				&& !reads_before_start_are_past && std::ranges::any_of(
					rounds.rec_relations, [](const rewriter::rule& rule) {
						return get_deepest_lookback<node>(rule.second->get()) > 0; }))
			{
				// a read that a rule gives to a definition is in its comparisons
				TAU_TRY(rounds, with_definitions_in_bodies_expanded<node>(
					defs, *rules_of<node>(rounds.rec_relations)));
				const auto as_called = std::move(rounds.rec_relations);
				subtree_set<node> separate;
				auto bring_several = [&](const rewriter::rules& said) -> result<bool> {
					result<bool> r;
					separate.clear();
					TAU_TRY(bool several, read_of_several(said, false));
					// Written out, each comparison that a call at a number brings has a
					// truth value of its own, as those written in the rules have.
					if (several) {
						TAU_TRY(several, read_of_several(
							with_calls_at_numbers_written_out<node>(said), true, &separate));
					}
					return r.with_value(several);
				};
				TAU_TRY(bool several, bring_several(as_called));
				// The copies that one call brings say nothing of another call: each gets
				// its value for itself then, one in the arguments of another before it.
				const trefs calls = !several ? trefs{}
					: tau::get(rounds.main->get()).select_all([&](tref n) {
						return is_definition_call<node>(n)
							&& rules->fixed_point(n); });
				if (calls.size() > 1) {
					only = *std::ranges::find_if(calls, [&](tref call) {
						return std::ranges::none_of(second_order::call_arguments<node>(
							unwrap_to_ref<node>(call)), [&](tref arg) {
								return rules->holds_fpcall(arg); }); });
					TAU_TRY(several, bring_several(rules_reached<node>(
						calls_in<node>(only), as_called)));
				}
				// Of the copies that the recursion brings again and again only bounds
				// are known.
				if (several) rounds.rec_relations = with_round_bounds<node>(
					rounds.rec_relations, separate, missing);
			}
			// The start check needs the selected round as written,
			// even when the arguments select its rule.
			auto value = replace_fixed_points<node>(rounds, { &rounds.rec_relations }, missing, only);
			if (between_ends && !exact && value.has_error()) {
				exact = true;
				continue;
			}
			TAU_TRY(tref main, std::move(value));
			if (tref bit = missing.variable)
				main = tau::get(main).substitute(bit, tau::_0(tau::get(bit).get_ba_type()));
			if (!reads.empty() && !mark) main = rewriter::replace<node>(main, reads);
			defs.main = tau::geth(main);
			if (only && seen.insert(expansion_state<node>(main)).second) continue;
		}
		TAU_TRY(tref text, calls_written_out<node>(defs));
		if (!rules->holds_fpcall(text)
			|| !seen.insert(expansion_state<node>(text)).second)
				return r.with_value(text);
		defs.main = tau::geth(text);
	}
}

// The rules of a recurrence as its fixed points are calculated with them over finite
// traces: each formula with the constraints of its comparisons (guard_reads_outside_trace),
// since every round of the calculation folds.
//
// The search starts with independent parameters. Only a read introduced by a rule
// can travel to another rule during the search. An indexed function can read
// different arguments in different rounds, so the relations beside it say which
// ones it reads and when its samples exist. The writer puts the caller's arguments
// into the selected text before its comparisons get their trace constraints.
template <NodeType node>
struct rules_over_finite {
	using tau = tree<node>;
	using slot = typename expansion_rules<node>::slot;
	using reader = std::function<samples_read(tref)>;

	explicit rules_over_finite(const rewriter::rules& typed)
		: rules(rules_of<node>(typed)), used(rules->observed_arguments(&tested)), always(used)
	{
		for (const auto& [head, body] : rules->ordered) // a value has no constraints
			if (tau::get(body->get()).is(tau::bf)) add(head->get(), body->get());
		// an argument is always read where each rule reads it, at once or through a call that
		// always reads its own
		for (size_t last = 0; last != always.size(); ) {
			last = always.size();
			for (const auto& [head, body] : written) {
				const tref ref = unwrap_to_ref<node>(head->get());
				const rr_sig sig = get_rr_sig<node>(ref);
				const auto params = second_order::call_arguments<node>(ref);
				for (size_t j = 0; j != params.size(); ++j)
					if (always.contains({ sig, j }) && !tau::get(
						reads_parameter(body->get(), params[j])).equals_T())
							always.erase({ sig, j });
			}
		}
		todo.clear(), beside.clear(); // no formula asked for these yet
	}

	rewriter::rules written; // for the formulas given so far
	// A call that is given such a read where a head repeats a parameter.
	tref chosen_by = nullptr;

	// Queue the predicates whose rounds the main formula asks for.
	result<tref> operator()(tref fm) {
		result<tref> r;
		use_hooks_guard<node> hooks_off(false);
		auto start = [this, fm](tref n) { return named(n, {}, fm); };
		fm = post_order<node>(fm).apply_unique(start);
		trace_guards<node> guards;
		guards.with_calls = true;
		guards.reads = [this](tref n) { return reads_in(n); };
		guards.call = [this](tref n, const reader& reads) { return named(n, reads); };
		// the rules written now ask for more of them
		for (; done != todo.size(); ++done) {
			const request asked = todo[done];
			const std::vector<size_t>& cases = rules->by_call.at(asked.sig);
			for (size_t i : cases) {
				poll_limits();
				const tref head = rules->ordered[i].first->get();
				const tref own = with_call_part<node>(head, asked.symbol);
				tref body = rules->ordered[i].second->get();
				if (asked.says) {
					add(as_relation(own), asked.says(head, body));
					// at an index where the rule would step below 0 the function
					// itself has no value
					if (asked.sig.offset_arity) add(as_relation(own), tau::_T());
					continue;
				}
				const auto params = second_order::call_arguments<node>(
					unwrap_to_ref<node>(head));
				for (size_t j = 0; j != params.size(); ++j)
					passed[tau::get(params[j]).first()] = asked.passed[j];
				TAU_TRY(body, comparisons_over_finite<node>(body, guards));
				add(own, body);
				passed.clear();
			}
		}
		return r.with_value(fm);
	}

private:
	const std::shared_ptr<const expansion_rules<node>> rules;
	std::set<slot> tested; // arguments that can select a rule
	const std::set<slot> used;
	std::set<slot> always; // read by every rule
	subtree_map<node, samples_read> passed{}; // to the rule that is written now

	// The rules to be written under `symbol` for those of `sig`: of a relation with the reads
	// in its arguments, or beside a function what `says` has for each head and body.
	struct request {
		rr_sig sig;
		tref symbol;
		std::vector<samples_read> passed;
		std::function<tref(tref, tref)> says;
	};
	std::vector<request> todo{};
	size_t done = 0;
	// Two reads passed at one step with one mark are the same, whatever the streams.
	using steps_passed = std::vector<std::array<std::set<tref>, 4>>;
	std::map<std::pair<rr_sig, steps_passed>, tref> variants{};
	std::set<std::pair<std::string, rr_sig>> beside{};

	// Reads of another step in the rules that a definition reaches.
	struct doings { bool plain = false, starred = false; };
	std::map<rr_sig, doings> known{};

	const doings& doings_of(const rr_sig& sig) {
		const auto [it, fresh] = known.try_emplace(sig);
		if (fresh) for (const auto& [_, body] : rules_reached<node>({ sig }, rules->ordered)) {
			doings& all = it->second;
			for (tref v : reads_of<node>(body->get())) if (can_leave_trace<node>(v))
				(is_weak_read<node>(v) ? all.starred : all.plain) = true;
		}
		return it->second;
	}

	void add(tref head, tref body) {
		use_hooks_guard<node> hooks_on(true);
		written.emplace_back(tau::geth(head), tau::geth(tau::reget(body)));
	}

	// The definition that the call @p n takes its rules from, if it is one.
	std::optional<rr_sig> called(tref n) const {
		if (!is_definition_call<node>(n)) return {};
		const tref ref = unwrap_to_ref<node>(n);
		if (const rr_sig* rounds = rules->fixed_point(ref)) return *rounds;
		const rr_sig sig = get_rr_sig<node>(ref);
		if (!rules->by_call.contains(sig)) return {};
		return sig;
	}

	// The call @p n under the name of its rules for the reads in its arguments.
	// No reader at the root: the arguments cannot guard the rounds. A head
	// that tests a missing value would still have to choose a rule.
	tref named(tref n, const reader& reads, tref within = nullptr) {
		const auto sig = called(n);
		if (!sig || (!reads && !rules->fixed_point(unwrap_to_ref<node>(n)))) return n;
		std::vector<samples_read> of;
		for (tref a : second_order::call_arguments<node>(unwrap_to_ref<node>(n))) {
			const slot at{ *sig, of.size() };
			of.push_back(reads && used.contains(at) ? reads(a) : samples_read{});
			if (tested.contains(at) && (reads ? !of.back().none()
				: reads_other_steps<node>(a, { within, n })))
				chosen_by = n;
		}
		return tau::get(n).is(tau::wff) ? variant(n, *sig, of) : n;
	}

	// That call, for the reads @p of. Where a function is called at the index of the round,
	// the round knows whether its samples exist, and no other rule can ask it. So the call
	// goes to the rules for samples that exist, or to those for samples that do not.
	tref variant(tref n, const rr_sig& sig, const std::vector<samples_read>& of) {
		steps_passed key;
		for (size_t j = 0; j != of.size(); ++j) {
			for (auto kind : { &samples_read::plain, &samples_read::starred })
				for (tref x : of[j].*kind) if (tau::get(x).find_top(is<node, tau::capture>)) {
					auto there = of, lacking = of;
					std::erase(there[j].*kind, x);
					lacking[j].*kind = { tau::_F() };
					return tau::build_wff_or(
						tau::build_wff_and(x, variant(n, sig, there)),
						tau::build_wff_and(tau::build_wff_neg(x),
							variant(n, sig, lacking)));
				}
			auto& at = key.emplace_back();
			for (tref v : of[j].reads) at[is_weak_read<node>(v)].insert(
				tau::trim_right_sibling(step_of_read<node>(v)));
			at[2].insert(of[j].plain.begin(), of[j].plain.end());
			at[3].insert(of[j].starred.begin(), of[j].starred.end());
		}
		const auto [it, fresh] = variants.try_emplace({ sig, std::move(key) }, nullptr);
		if (fresh) {
			std::string name = dict(sig.name);
			if (std::ranges::any_of(todo, [&sig](const request& q) {
				return !q.says && q.sig == sig; }))
					name += passed_reads_suffix + std::to_string(variants.size());
			it->second = tau::get(tau::sym, name);
			todo.push_back({ sig, it->second, of, nullptr });
		}
		return with_call_part<node>(n, it->second);
	}

	static tref as_relation(tref call) { return build_wff_ref<node>(unwrap_to_ref<node>(call)); }

	// The relation named @p what beside the function @p sig, at the indexes of its call @p n.
	// It is given the arguments only where a rule looks at them.
	tref relation_beside(tref n, const rr_sig& sig, const std::string& what,
		std::function<tref(tref, tref)> says)
	{
		const tref symbol = tau::get(tau::sym, what + " " + dict(sig.name));
		if (beside.emplace(what, sig).second)
			todo.push_back({ sig, symbol, {}, std::move(says) });
		size_t j = 0;
		n = with_arguments<node>(n, [&](tref a, size_t type) {
			return tested.contains({ sig, j++ }) ? a : tau::_0(type); });
		return as_relation(with_call_part<node>(n, symbol));
	}

	// whether the function @p sig reads its argument @p j where @p n calls it
	tref argument_read(tref n, const rr_sig& sig, size_t j) {
		if (always.contains({ sig, j })) return tau::_T();
		return relation_beside(n, sig, "argument " + std::to_string(j + 1) + " read by",
			[this, j](tref head, tref body) { return reads_parameter(body, second_order
				::call_arguments<node>(unwrap_to_ref<node>(head))[j]); });
	}

	// Where the value of the term @p n reads the parameter @p p of its rule.
	tref reads_parameter(tref n, tref p) {
		trefs where;
		auto visit = [&](tref x) {
			if (tau::get(x).is(tau::capture)) {
				if (tau::subtree_equals(x, tau::get(p).first())) where = { tau::_T() };
				return false;
			}
			const auto sig = called(x);
			if (!sig) return true;
			const auto args = second_order::call_arguments<node>(unwrap_to_ref<node>(x));
			for (size_t j = 0; j != args.size(); ++j) if (used.contains({ *sig, j })) {
				const tref inside = reads_parameter(args[j], p);
				if (!tau::get(inside).equals_F()) where.push_back(
					both(argument_read(x, *sig, j), inside));
			}
			return false;
		};
		pre_order<node>(n).visit_unique(visit);
		tref any = tau::_F();
		for (tref x : where) any = tau::get(x).equals_T() || tau::get(any).equals_F() ? x
			: tau::get(any).equals_T() ? any : tau::build_wff_or(any, x);
		return any;
	}
	static tref both(tref a, tref b) {
		return tau::get(a).equals_T() ? b : tau::get(b).equals_T() ? a
			: tau::build_wff_and(a, b); }

	// The samples @p of where @p condition holds. A condition is asked once, so that a rule
	// that passes its argument on through a function has finitely many texts.
	static samples_read only_where(tref condition, const samples_read& of) {
		auto under = [condition](tref x) {
			if (tau::get(condition).equals_T()) return x;
			for (tref y = x; tau::get(y).child_is(tau::wff_imply); y = tau::get(y)[0].second())
				if (tau::subtree_equals(tau::get(y)[0].first(), condition)) return x;
			return tau::build_wff_imply(condition, x);
		};
		samples_read out;
		for (const bool starred : { false, true }) {
			trefs& to = starred ? out.starred : out.plain;
			if (const tref there = samples_there({ of.reads }, starred)) to.push_back(under(there));
			for (tref x : starred ? of.starred : of.plain) to.push_back(under(x));
		}
		return out;
	}

	// trace_guards::reads
	samples_read reads_in(tref n) {
		samples_read out;
		auto visit = [&](tref x) {
			if (is_child<node, tau::io_var>(x)) {
				if (can_leave_trace<node>(x)) out.also({ { x } });
				return false;
			}
			if (tau::get(x).is(tau::capture)) {
				if (const auto it = passed.find(x); it != passed.end()) out.also(it->second);
				return false;
			}
			const auto sig = called(x);
			if (!sig) return true;
			auto says = [this](bool starred) { return [this, starred](tref, tref body) {
				const tref there = samples_there(reads_in(body), starred);
				return there ? there : tau::_T(); }; };
			if (doings_of(*sig).plain) out.also({ {},
				{ relation_beside(x, *sig, "plain steps of", says(false)) } });
			if (doings_of(*sig).starred) out.also({ {}, {},
				{ relation_beside(x, *sig, "starred steps of", says(true)) } });
			const auto args = second_order::call_arguments<node>(unwrap_to_ref<node>(x));
			for (size_t j = 0; j != args.size(); ++j) if (used.contains({ *sig, j })) {
				const samples_read of = reads_in(args[j]);
				if (of.none()) continue;
				if (tested.contains({ *sig, j })) chosen_by = x;
				const tref read = argument_read(x, *sig, j);
				out.also(tau::get(read).equals_T() ? of : only_where(read, of));
			}
			return false;
		};
		pre_order<node>(n).visit_unique(visit);
		return out;
	}

	// That the samples @p of read by a plain read, or by a @p starred one, exist. nullptr
	// for none.
	static tref samples_there(const samples_read& of, bool starred) {
		const comparison_steps<node> needs(of, {}, {});
		return needs.present(starred ? needs.starred : needs.plain);
	}
};

// @p fm with the names of relations as they were typed (passed_reads_suffix).
template <NodeType node>
static tref names_as_typed(tref fm) {
	using tau = tree<node>;
	subtree_map<node, tref> typed;
	for (tref s : tau::get(fm).select_all(is<node, tau::sym>))
		if (const std::string name = tau::get(s).get_string(), own = name_as_typed(name);
			own != name) typed.emplace(s, tau::get(tau::sym, own));
	return typed.empty() ? fm : rewriter::replace<node>(fm, typed);
}

/** @internal @copydoc expand_calls @endinternal */
template <NodeType node>
result<tref> expand_calls(const rr<node>& nso_rr, bool finite,
	typename tree<node>::facts_place place, bool for_rule)
{
	using tau = tree<node>;
	result<tref> r;
	// A read in an argument belongs to the comparison in the body. Keep
	// both as written until that comparison gets its trace constraint.
	const bool keep_reads = finite && calls_definition<node>(nso_rr.main->get())
		&& (for_rule || reads_other_steps<node>(nso_rr.main->get())
			|| std::ranges::any_of(nso_rr.rec_relations,
				[](const rewriter::rule& rule) {
					return reads_other_steps<node>(rule.second->get()); }));
	use_hooks_guard<node> hooks(tau::use_hooks && !keep_reads
		&& !has_partial_body<node>(nso_rr.rec_relations));
	std::optional<rr<node>> resolved;
	// At this depth a declaration may be entirely inside a called
	// rule. Read the reached bodies before substitution can erase a use.
	if (std::ranges::any_of(nso_rr.rec_relations,
		[](const rewriter::rule& rule) {
			return tau::get(rule.second->get()).find_top([](tref x) {
				if (is_uconst<node>(x)) return tau::get(x).get_string().contains("(@");
				if (const auto* s = second_order::detail::ref_symbol<node>(x);
					s && (second_order::is_adjacent_call(*s)
						|| second_order::is_constant_operator(*s))) return true;
				tref v = second_order::is_application<node>(x)
					? second_order::applied_variable<node>(x) : nullptr;
				return v && tau::get(v).child_is(tau::uconst_name);
			}) != nullptr;
		}))
	{
		use_hooks_guard<node> off(false);
		const auto reached = definitions_reached<node>(calls_in<node>(nso_rr.main->get()),
			heads_and_bodies<node>(nso_rr.rec_relations));
		trefs parts{ nso_rr.main->get() };
		for (size_t i : reached) parts.push_back(nso_rr.rec_relations[i].second->get());
		second_order::detail::constant_operator_pass<node> p;
		const tref together = tau::get(tau::cli, parts);
		p.read_kinds(together, true);
		if (p.error) return r.with_error(code::type_error, *p.error);
		const bool words = std::ranges::any_of(p.constants, [](const auto& entry) {
			return entry.second.atoms != 0; }) && rules_of<node>(
				nso_rr.rec_relations)->holds_fpcall(together);
		if (p.has_adjacent || words) {
			resolved.emplace(nso_rr);
			p.defer_facts = true;
			auto adjacent = [&](tref x) { return p.resolve_adjacent(x); };
			auto column = [&](tref x) { return p.word_image(x); };
			auto resolve = [&](htref& h) {
				tref body = h->get();
				if (p.has_adjacent) body = post_order<node>(body).apply_unique(adjacent);
				// Resolution can wrap the application in a complement.
				if (words) body = post_order<node>(body).apply_unique(column);
				h = tau::geth(body);
			};
			resolve(resolved->main);
			for (size_t i : reached) resolve(resolved->rec_relations[i].second);
			if (p.error) return r.with_error(code::type_error, *p.error);
		}
	}
	const auto& source = resolved ? *resolved : nso_rr;
	rr<node> rr_ = transform_ref_args_to_captures<node>(source);
	const auto rules = rules_of<node>(rr_.rec_relations);
	std::optional<rules_over_finite<node>> finite_rules;
	// A fixed point in a rule has its own choice of round or fallback.
	// Write it before collecting reads in that rule. A call left open
	// still belongs to the calculation, which knows whether it is needed.
	auto prepare = [&](rewriter::rules typed) {
		if (keep_reads) for (auto& [head, body] : typed) {
			if (!rules->holds_fpcall(body->get())) continue;
			subtree_map<node, tref> selected;
			for (tref call : tau::get(body->get()).select_top([&](tref x) {
				return is_definition_call<node>(x) && rules->fixed_point(x); }))
			{
				auto text = with_fixed_points<node>(call, source, *rules, {},
					get_rr_sig<node>(head->get()));
				if (text.has_value() && text.value())
					selected.emplace(call, text.value());
			}
			// Number the inserted binders together with the ones
			// around the call, once they are back in the same scope.
			if (!selected.empty()) body = tau::geth(canonize_quantifier_ids<node>(
				rewriter::replace<node>(body->get(), selected)));
		}
		finite_rules.emplace(typed);
	};
	bool expanded = false; // whether they hold the text of the definitions they call
	// the fixed points of the calls in @p fm put in their place
	auto calculate = [&](tref fm) -> result<tref> {
		result<tref> r;
		if (!finite || !rules->holds_fpcall(fm)) return calculate_all_fixed_points<
			node>(rr<node>(rr_.rec_relations, tau::geth(fm)));
		if (!finite_rules) prepare(rr_.rec_relations);
		TAU_TRY(tref named, (*finite_rules)(fm));
		if (finite_rules->chosen_by && !expanded) {
			expanded = true;
			TAU_TRY(auto text, with_definitions_in_bodies_expanded<node>(source, *rules));
			prepare(std::move(text.rec_relations));
			TAU_TRY(named, (*finite_rules)(fm));
		}
		if (tref call = finite_rules->chosen_by) return r.with_error(
			code::unsupported_operation, "over finite traces a value of another step "
			"(x[t-1], x[t+1]) need not exist, and which definition rule applies to this call "
			"depends on it: a head of its definition repeats a parameter; write the heads "
			"with distinct parameters only and put the case split in the body "
			"(h(x, y) := (x = y && ...) || (x != y && ...))",
			{{label::value, truncate_for_message(TAU_TO_STR(names_as_typed<node>(call)))}});
		TAU_TRY(tref value, replace_fixed_points<node>(
			rr<node>(finite_rules->written, tau::geth(named)),
			{ keep_reads ? &rr_.rec_relations : nullptr, for_rule }));
		return r.with_value(names_as_typed<node>(value));
	};
	// Only the writer can fold a copy while keeping the reads in the text.
	// Partial conversions need their domain checks between rounds.
	const bool write = keep_reads && !rules->partial;
	const bool circles = write && calls_can_come_back<node>(rr_);
	auto expand = [&](tref fm) {
		return r.measure("apply_rec_relations", [&] {
			return write ? call_writer<node>(*rules, circles)(fm)
				: expand_until_settled<node>(*rules, fm);
		});
	};
	tref typed = rr_.main->get();
	// What the definitions in an argument read is read where the argument is.
	if (keep_reads && rules->holds_fpcall(typed)) {
		TAU_TRY(typed, expand(typed));
		typed = canonize_quantifier_ids<node>(typed);
	}
	TAU_TRY(tref main, r.measure("calculate_fixed_points", [&] {
		return calculate(typed);
	}));
	TAU_TRY(tref new_main, expand(main));
	// The fixpoint pass above saw only the calls written in the main
	// formula. A call that a definition body brings in (`p(y) := h(y)` for
	// `h[n](x) := ...`) leaves its index out, so no rule takes it and the
	// expansion leaves it as an opaque call. Calculate such calls now and
	// expand what their values bring in, until no call is left to
	// calculate or a formula repeats (expansion_state): the steps of
	// `q[n]() := q() && x = 0` ask for the fixed point of q, so its value
	// holds the call again with one more operand each time.
	{
		std::unordered_set<tref> seen{ expansion_state<node>(new_main) };
		while (rules->holds_fpcall(new_main)) {
			check_limits();
			// the fixpoint calculation expects canonical ids
			if (new_main != main)
				new_main = canonize_quantifier_ids<node>(new_main);
			TAU_TRY(tref again, r.measure("calculate_fixed_points", [&] {
				return calculate(new_main);
			}));
			if (again == new_main || !seen.insert(
				expansion_state<node>(again)).second) break;
			TAU_TRY(new_main, expand(again));
			seen.insert(expansion_state<node>(new_main));
		}
	}
	// The enclosing rule still has to supply its parameters and the
	// bindings around the call. Guard and eliminate operators there,
	// while their arguments can still be traced to those reads.
	if (for_rule) return r.with_value(new_main);
	// An operator takes the reads in its argument out of the comparison that it
	// stands in. Over finite traces they decide the comparison where a step does
	// not exist, so its constraint is written first.
	if (finite && tau::get(new_main).find_top(
		second_order::is_operator_call<node>))
	{
		trace_guards<node> guards;
		guards.with_calls = true; // the calls are those of the operators
		TAU_TRY(new_main, guard_reads_outside_trace<node>(new_main, guards));
	}
	// before anything reads the formula: a route that meets a call gives up
	TAU_TRY(new_main, second_order::define_steps<node>(new_main));
	TAU_TRY(new_main, second_order::eliminate_operators<node>(new_main, place));
	TAU_TRY_VOID(second_order::operators_apart<node>(new_main));
	// The expanded bodies came in with their ids shifted out of the way
	// (expansion_pass). Renumber so the formula leaves with the
	// canonical numbering every other pass assumes: within a scope the
	// outer quantifier holds the larger id.
	if (new_main != main)
		new_main = canonize_quantifier_ids<node>(new_main);
	return r.with_value(new_main);
}

// Only a whole question can choose a constant operator. Starting its
// statements at zero is independent of that choice.
template <NodeType node>
static result<tref> expand_and_delay(const rr<node>& nso_rr, bool run,
	typename tree<node>::facts_place place = tree<node>::facts_place::refused)
{
	using tau = tree<node>;
	result<tref> r;
	LOG_TRACE << "nso_rr_apply/nso_rr: " << LOG_RR(nso_rr);
	LOG_DEBUG << "Applying the recurrence relations of the spec: "
		<< LOG_RR(nso_rr);
	const bool finite = ltl_finite_routing() && !reads_as_written;
	const bool calls = calls_definition<node>(nso_rr.main->get());
	TAU_TRY(tref new_main, expand_calls<node>(nso_rr, finite, place));
	TAU_TRY(new_main, refuse_value_as_formula<node>(new_main, false));
	TAU_TRY(new_main, refuse_formula_as_value<node>(new_main,
		nso_rr.rec_relations));
	// the constraints of a formula read under `ltl-semantics finite`, over
	// the traces read now
	if (!ltl_finite_reading()) new_main = end_guards_held<node>(new_main);
	// A specification read whole that states definitions keeps them, and
	// the formulas that call them, as written (shift_forward_references),
	// and a function body is never shifted: the expanded formula is delayed
	// now, under the trace semantics in force, as a command delays a
	// formula it expands. A future operator the expansion brought in
	// scopes its bare conjuncts as `always` first, as at parse
	// (shift_forward_references_of_wff), so the formula gets the answer of
	// the same formula written in place. A command line that defers the
	// delay to a later command keeps the formula as it is.
	if (!defer_past_forward_shift && !ltl_finite_reading()
		&& (max_forward_offset<node>(new_main) > 0
			|| (calls && has_weak_read<node>(new_main))))
	{
		// asked here and not at the parse: every call is expanded, one
		// of a recurrence too, and has the types of the formula
		if (run && !ltl_finite_routing()) {
			const decided_by_negation_scope negated(validity_asked);
			TAU_TRY(new_main, delay_and_start<node>(new_main));
		}
		// as the start at step 0 does for a formula written in place
		// (start_reads_at_zero); the statements of a constant and of an
		// update keep their starts by time constraints
		if (tau::get(new_main).is(tau::wff) && !tau_constant_shift
			&& !tau_value_shift && !missing_in_update
			&& get_deepest_lookback<node>(new_main) == 0)
				new_main = negations_moved_in<node>(new_main,
					validity_asked);
		TAU_TRY(new_main, shift_forward_references<node>(new_main));
	}
	if (reads_as_written) new_main = strip_weak_marks<node>(new_main);
	// A constant of type tau can have been read over infinite traces, whose
	// reads before step 0 have no constraint. A call left is of a definition
	// that is not here: the formula waits for it as typed.
	if (finite && !defer_past_forward_shift
		&& !calls_definition<node>(new_main))
	{
		trace_guards<node> guards;
		guards.past_end = guards.warn = calls;
		// a definition read over infinite traces; those of a session that
		// keeps its definitions as typed are none
		std::set<rr_sig> of_session;
		if (const auto& registry = definitions<node>::instance();
			calls && registry.as_typed)
			for (const auto& rule : registry.get_sym_defs())
				if (tref h = unwrap_to_ref<node>(rule.first->get()))
					of_session.insert(get_rr_sig<node>(h));
		guards.refuse_orders_over_bits = calls && !nso_rr.as_typed
			&& std::ranges::any_of(nso_rr.rec_relations,
				[&of_session](const rewriter::rule& rule) {
					tref h = unwrap_to_ref<node>(rule.first->get());
					return !(h && of_session.contains(
							get_rr_sig<node>(h)))
						&& tau::get(rule.second->get()).find_top(
							pack_is_lowered_comparison<node>)
								!= nullptr; });
		TAU_TRY(new_main, comparisons_over_finite<node>(new_main, guards));
		if (calls && tau::use_hooks) new_main = tau::reget(new_main);
	} else if (!finite) {
		// a definition read over finite traces, or a starred read that
		// nothing shifted
		if (tau::get(new_main).find_top(pack_lowers<node>)) {
			TAU_TRY(new_main, pack_lower_readings<node>(new_main));
		}
		if (calls) new_main = conditions_unmarked<node>(new_main);
	}
	LOG_DEBUG << "Main formula with every definition expanded: "
		<< LOG_FM(new_main);
	LOG_TRACE << "nso_rr_apply/new_main: " << LOG_FM(new_main);
	return r.with_assert_check_value(new_main);
}

/** @internal @copydoc nso_rr_apply(const rr<node>&) @endinternal */
template <NodeType node>
result<tref> nso_rr_apply(const rr<node>& nso_rr) {
	return expand_and_delay<node>(nso_rr, false);
}

/** @internal @copydoc nso_rr_apply_to_run @endinternal */
template <NodeType node>
result<tref> nso_rr_apply_to_run(const rr<node>& nso_rr, bool start_at_zero) {
	using place = typename tree<node>::facts_place;
	// A decision inside a value or an update does not own its choices.
	const bool operand = tau_constant_body_depth || tau_constant_shift
		|| tau_value_shift || program_set_decision_depth || missing_in_update;
	return expand_and_delay<node>(nso_rr, start_at_zero,
		operand ? place::refused : validity_asked ? place::premise : place::conjunct);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__NSO_RR_TMPL_H__
