// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__NSO_RR_TMPL_H__
#define __IDNI__TAU__NSO_RR_TMPL_H__

#include "nso_rr.h"
#include "execution.h"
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

/** @internal @copydoc earlier_rule_checks @endinternal */
template <NodeType node>
earlier_rule_check_counts& earlier_rule_checks() {
	static earlier_rule_check_counts c;
	return c;
}

// The printable form of @p r that keys the rule counts, printed once per
// rule between two flushes (flush_rule_counts): printing it at every
// application took about half the time of a fixed point search that
// applies a few dozen rules hundreds of thousands of times.
template <NodeType node>
std::map<rewriter::rule, std::string>& rule_count_names() {
	static std::map<rewriter::rule, std::string> m;
	return m;
}
template <NodeType node>
const std::string& rule_count_name(const rewriter::rule& r) {
	auto& names = rule_count_names<node>();
	auto it = names.find(r);
	if (it == names.end()) it = names.emplace(r, to_str<node>(r)).first;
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

// Returns @p r with its body's bound variables renamed clear of every
// variable id of @p n, those inside its BDD-backed terms included, so that
// applying it cannot capture an argument taken from @p n. A body without
// bound variables (the common case) is returned as is, without scanning @p n.
template <NodeType node>
rewriter::rule alpha_shift_rule_body(const rewriter::rule& r, tref n) {
	using tau = tree<node>;
	tref body = r.second->get();
	if (find_biggest_var_id<node>(body) == 0) return r;
	tref shifted = shift_bound_var_ids<node>(body,
		find_biggest_var_id<node>(n));
	if (shifted == body) return r;
	return { r.first, tau::geth(shifted) };
}

// Follow pattern_matcher2::match, including its shortcut for equal
// subtrees. With no environment this is just a cheap filter. With an
// initially empty environment it also checks repeated captures and
// records the bindings for substitution. Discard them on failure.
// Read descendants through the matcher's changes. When checking a
// priority decision the root itself still denotes the original call.
template <NodeType node>
bool may_match(tref p, tref n, const subtree_map<node, tref>* changes,
	bool n_as_is = false, subtree_map<node, tref>* env = nullptr)
{
	using tau = tree<node>;
	const auto& pt = tau::get(p);
	if (pt.is(node::type::capture)) {
		if (!env) return true;
		auto [it, inserted] = env->emplace(p, n);
		return inserted || tau::subtree_equals(it->second, n);
	}
	const auto& nt = tau::get(changes && !n_as_is
		? get_cached<node>(n, *changes) : n);
	if (!(pt.value == nt.value)) return false;
	auto n_it = nt.children().begin();
	for (tref pc : pt.children()) {
		if (n_it == nt.children().end()
			|| (!tau::subtree_equals(pc, *n_it)
				&& !may_match<node>(pc, *n_it, changes, false, env)))
			return false;
		++n_it;
	}
	return n_it == nt.children().end();
}

// Free names of a replacement. The matcher can bind a capture to the
// child of a bf wrapper. get_free_vars expects the wrapper itself.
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
// the formula coincides with a binder. A literal head matches by text.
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
// rule does not apply) gives nullptr, as with the hooks on. No other node
// is folded: no read is dropped.
template <NodeType node>
tref instantiate_body(tref body, const subtree_map<node, tref>& env) {
	using tau = tree<node>;
	tref result = rewriter::replace<node>(body, env);
	if (!result || tau::use_hooks) return result;
	auto constant_shift = [](tref n) {
		const auto& t = tau::get(n);
		return t.is(tau::shift) && (t.child_is(tau::integer)
			|| t.child_is(tau::num));
	};
	subtree_map<node, tref> folded;
	for (tref s : tau::get(result).select_top(constant_shift)) {
		const auto& t = tau::get(s);
		tref f;
		{
			use_hooks_guard<node> hooks_on(true);
			f = tau::get(t.value, t.get_children());
		}
		if (!f) return nullptr;
		folded.emplace(s, f);
	}
	return folded.empty() ? result : rewriter::replace<node>(result, folded);
}

// Use the actual substitution at each call. For an ordinary definition
// with no binder and no free names the parser still does all the work.
template <NodeType node, typename IsCapture>
struct definition_matcher : rewriter::pattern_matcher2<node, IsCapture> {
	using tau = tree<node>;
	const rewriter::rule& rule;
	bool binds;
	std::set<uint64_t> free_names;
	subtree_map<node, std::set<uint64_t>> inserted;
	using base = rewriter::pattern_matcher2<node, IsCapture>;
	definition_matcher(const rewriter::rule& r, const IsCapture& capture)
		: base(r, capture), rule(r), binds(tau::get(r.second->get())
			.find_top(is_functional_quantifier<node>) != nullptr) {
		if (tau::get(r.second->get()).find_top(is<node, tau::variable>))
			free_names = replacement_names<node>(r.second->get());
	}
	// A call whose body cannot be built (a shift below index zero) is
	// no match at that call only. The parser's matcher would return
	// false there, which ends the whole traversal and drops every
	// rewrite this rule made elsewhere in the formula.
	bool operator()(tref m) {
		if (this->changes.contains(m)
			|| !may_match<node>(rule.first->get(), m, &this->changes, true))
			return base::operator()(m);
		subtree_map<node, tref> env;
		if (!may_match<node>(rule.first->get(), m, &this->changes, true, &env))
			return base::operator()(m);
		tref body = binds ? prepare_body(env) : rule.second->get();
		tref result = instantiate_body<node>(body, env);
		if (!result) {
			// Rebuild m from its children, as the parser's matcher
			// does when nothing matches.
			const auto& t = tau::get(m);
			trefs ch;
			for (tref c : t.children())
				ch.push_back(idni::get_cached<node>(c, this->changes));
			tref rebuilt = lcrs_tree<node>::get(t.value, ch);
			if (!rebuilt) return false;
			this->changes[m] = rebuilt;
			return true;
		}
		if (!free_names.empty()) {
			auto names = inserted_names(body, env, result);
			if (!names.empty()) inserted.emplace(m, std::move(names));
		}
		this->changes[m] = result;
		return true;
	}
	// A name from an argument may also occur free in the definition.
	// Separate those occurrences before construction can fold y ^ y
	// to 0. Mark only the argument, so a surviving y is from the body.
	// For k(b,a) := (b & (a ^ y)) | b', k(0,y) needs no renaming
	// and k(1,y) does. Neither a list of actual arguments nor the
	// simplified result alone distinguishes these cases.
	std::set<uint64_t> inserted_names(tref body,
		const subtree_map<node, tref>& env, tref result) const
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
		return replacement_names<node>(result);
	}
	tref prepare_body(const subtree_map<node, tref>& env) const {
		std::set<uint64_t> names;
		subtree_map<node, std::set<uint64_t>> by_parameter;
		for (auto [param, arg] : env) {
			auto ns = replacement_names<node>(arg);
			names.insert(ns.begin(), ns.end());
			by_parameter.emplace(param, std::move(ns));
		}
		return avoid_functional_capture<node>(rule.second->get(), names,
			[&](const tau& t, uint64_t name) {
				return t.find_top([&](tref c) {
					if (!tau::get(c).is(tau::capture)) return false;
					auto it = by_parameter.find(c);
					return it != by_parameter.end() && it->second.contains(name);
				}) != nullptr;
			});
	}
	// A signature alone says nothing about which rule fired. Record
	// actual insertions during the ordinary pass, then retry only if
	// one lies under a binder of a free name in the definition. Never
	// try to recover a captured name from the simplified result.
	tref apply(tref n, auto& visitor) {
		if (!free_names.empty()
			&& !tau::get(n).find_top(is_functional_quantifier<node>))
			free_names.clear();
		post_order<node>(n).search_unique(visitor);
		if (inserted.empty()) return this->replace_root(n);
		tref subject = avoid_functional_capture<node>(n, free_names,
			[&](const tau& t, uint64_t name) {
				return t.find_top([&](tref c) {
					auto it = inserted.find(c);
					return it != inserted.end() && it->second.contains(name);
				}) != nullptr;
			});
		if (subject == n) return this->replace_root(n);
		this->changes.clear();
		inserted.clear();
		free_names.clear();
		post_order<node>(subject).search_unique(visitor);
		tref result = this->replace_root(subject);
		return result == subject ? n : result;
	}
};

/** @internal @copydoc nso_rr_apply(const rewriter::rule&, const tref&) @endinternal */
template <NodeType node>
tref nso_rr_apply(const rewriter::rule& r, const tref& n) {
	static const auto is_capture = [](const tref& n) {
		return tree<node>::get(n).is(node::type::capture);
	};
	auto count_rule_application = [&r, &n](tref nn) {
		const std::string& name = rule_count_name<node>(r);
		++rule_apply_counts<node>()[name];
		if (n != nn) ++rule_hit_counts<node>()[name];
	};

#ifdef TAU_CACHE
	// apply_rule below rebuilds nodes via ordinary construction, which runs
	// a widening-capable BA's own construction-time folding hooks -- key on
	// pack_widening_active so a stale entry built under one setting is not
	// replayed after the setting flips. Construction hooks also matter
	// independently of widening: substituting identical arguments in
	// x = y folds it to T only when the caller enables hooks.
	using cache_t = std::map<std::tuple<rewriter::rule, tref, bool, int>,
		tref>;
	static cache_t& cache = tree<node>::template create_cache<cache_t>();
	const bool widening = pack_widening_active<node>();
	const int hooks = hooks_state<node>();
	if (auto it = cache.find({r, n, widening, hooks}); it != cache.end()) {
		if (rule_counting) count_rule_application(it->second);
		return it->second;
	}
#endif // TAU_CACHE

	// A definition body carries bound-variable ids numbered per formula
	// (canonize_quantifier_ids), so the body's `ex 1` and a call site's
	// `all 1` are the same name: splicing the body in as it stands would
	// capture the argument. Move the body's ids above every id n uses.
	// Recomputed per application -- an expansion earlier in the same round
	// may itself have introduced shifted ids. The result is renumbered once
	// the expansion has settled, in the rr overload below.
	const rewriter::rule ar = alpha_shift_rule_body<node>(r, n);
	definition_matcher<node, decltype(is_capture)> matcher(ar, is_capture);
	tref nn = matcher.apply(n, matcher);
	if (rule_counting) count_rule_application(nn);
	if (n != nn) {
		LOG_DEBUG << "Rule " << LOG_RULE(r) << " rewrote " << LOG_FM(n)
			<< " to " << LOG_FM(nn);
	}

#ifdef TAU_CACHE
	cache[{r, n, widening, hooks}] = nn;
#endif // TAU_CACHE

	return nn;
}

// An earlier rule owns the call if its head matches and its body
// can be built (a shift below index zero can fail). Even a body that
// returns the call itself takes precedence over a less specific rule.
template <NodeType node>
bool rule_rewrites_at(const rewriter::rule& r, tref n,
	const subtree_map<node, tref>* changes = nullptr)
{
	subtree_map<node, tref> env;
	return may_match<node>(r.first->get(), n, changes, true, &env)
		&& instantiate_body<node>(r.second->get(), env) != nullptr;
}

// nso_rr_apply(rs[i], n), except at a call that one of the rules rs[j], j in
// @p earlier, rewrites: that call is theirs and is left as it is. The check
// is made on the call as the rule sees it, after the calls in its arguments
// were rewritten, so a call whose arguments only now match an earlier head
// is left too.
template <NodeType node>
tref nso_rr_apply_unless_earlier(const rewriter::rules& rs, size_t i,
	const std::vector<size_t>& earlier, tref n)
{
	using tau = tree<node>;
	static const auto is_capture = [](const tref& c) {
		return tau::get(c).is(node::type::capture);
	};
#ifdef TAU_CACHE
	// The result depends on the rule, on the earlier rules that can own a
	// call (by their text, not their indices: the same rules meet the same
	// n in other lists too), and on the settings nso_rr_apply(rule, n)
	// keys on, for the same reasons.
	using cache_t = std::map<std::tuple<rewriter::rule, rewriter::rules,
		tref, bool, int>, tref>;
	static cache_t& cache = tree<node>::template create_cache<cache_t>();
	const bool widening = pack_widening_active<node>();
	const int hooks = hooks_state<node>();
	rewriter::rules earlier_rules;
	earlier_rules.reserve(earlier.size());
	for (size_t j : earlier) earlier_rules.push_back(rs[j]);
	// A hit would skip the counting below and the head checks counted in
	// own_call; while rules are counted the application runs again.
	if (!rule_counting)
		if (auto it = cache.find({rs[i], earlier_rules, n, widening, hooks});
			it != cache.end())
			return it->second;
#endif // TAU_CACHE
	const rewriter::rule ar = alpha_shift_rule_body<node>(rs[i], n);
	auto own_call = [&](tref call, const subtree_map<node, tref>& changes) {
		// Test every candidate on the call the matcher saw. Replacing
		// captures in the head would run construction hooks again.
		for (size_t j : earlier) {
			if (!may_match<node>(rs[j].first->get(), call, &changes, true))
				continue;
			if (rule_counting) ++earlier_rule_checks<node>().heads;
			if (rule_rewrites_at<node>(rs[j], call, &changes))
				return false;
		}
		return true;
	};
	// The post-order matcher of rewriter::apply_rule, with a match at a
	// call that is not the rule's own undone (the node is rebuilt from its
	// children, as the matcher does when nothing matches). A false from the
	// matcher ends the traversal, as in apply_rule.
	struct guarded {
		definition_matcher<node, decltype(is_capture)> base;
		decltype(own_call)& own;
		tref head;
		bool operator()(tref m) {
			// The matcher tries the head on m itself (m is not in its
			// changes then; when it is, the matcher does nothing). When
			// the head cannot match m, the matcher only rebuilds m from
			// its children and there is no match to check: most nodes
			// of a formula leave here, at their first node that
			// differs from the head, as in rewriter::apply_rule.
			if (!may_match<node>(head, m, &base.changes, true))
				return base(m);
			if (base.changes.contains(m)) return true;
			if (!base(m)) return false;
			const auto it = base.changes.find(m);
			if (it == base.changes.end()) return true;
			if (rule_counting) ++earlier_rule_checks<node>().nodes;
			const auto& t = tau::get(m);
			trefs ch;
			for (tref c : t.children())
				ch.push_back(get_cached<node>(c, base.changes));
			// Match the parser's fallback exactly. tau::get can also
			// propagate a child type into an untyped parent.
			tref rebuilt = lcrs_tree<node>::get(t.value, ch);
			if (it->second != rebuilt && !own(m, base.changes)) {
				base.inserted.erase(m);
				it->second = rebuilt;
			}
			return true;
		}
	} matcher{ { ar, is_capture }, own_call, ar.first->get() };
	tref nn = matcher.base.apply(n, matcher);
	if (rule_counting) {
		const std::string& name = rule_count_name<node>(rs[i]);
		++rule_apply_counts<node>()[name];
		if (n != nn) ++rule_hit_counts<node>()[name];
	}
	if (n != nn) {
		LOG_DEBUG << "Rule " << LOG_RULE(rs[i]) << " rewrote " << LOG_FM(n)
			<< " to " << LOG_FM(nn);
	}
#ifdef TAU_CACHE
	cache[{rs[i], std::move(earlier_rules), n, widening, hooks}] = nn;
#endif // TAU_CACHE
	return nn;
}

/** @internal @copydoc nso_rr_apply(const rewriter::rules&, tref) @endinternal */
template <NodeType node>
tref nso_rr_apply(const rewriter::rules& rs, tref n) {
#ifdef TAU_CACHE
	// A hit bypasses the single-rule cache. Use both settings here too.
	using cache_t = std::map<std::tuple<rewriter::rules, tref, bool, int>,
		tref>;
	static cache_t& cache = tree<node>::template create_cache<cache_t>();
	const bool widening = pack_widening_active<node>();
	const int hooks = hooks_state<node>();
	// A hit here would skip every rule application below; while rules
	// are counted, the applications run and hit their own cache instead.
	if (!rule_counting)
		if (auto it = cache.find({rs, n, widening, hooks}); it != cache.end())
			return it->second;
#endif // TAU_CACHE

	if (rs.empty()) return n;
	using tau = tree<node>;
	// A definition head has captures only inside its offsets and
	// arguments, so it matches only where its reference signature occurs:
	// skip a rule whose head signature is absent instead of traversing the
	// formula for nothing. `present` only has to be a superset of the
	// signatures in `nn`; a hit can add only those of the rule body. A head
	// that wraps no reference is never skipped.
	std::unordered_set<rr_sig> present;
	auto add_sigs = [&present](tref m) {
		for (tref ref : tau::get(m).select_all(is<node, tau::ref>))
			present.insert(get_rr_sig<node>(ref));
	};
	add_sigs(n);
	// A call belongs to the first rule of the list whose head rewrites it;
	// the rules of one head signature come most specific first
	// (order_rules_most_specific_first). So a rule leaves alone a call that
	// an earlier rule of its signature rewrites. Such a call can show up
	// after that rule's turn: a body brings it in, or a rewrite of its
	// arguments makes it match. It is rewritten in the next round.
	std::unordered_map<rr_sig, std::vector<size_t>> earlier;
	tref nn = n;
	for (size_t i = 0; i < rs.size(); ++i) {
		const auto& r = rs[i];
		std::vector<size_t>* same = nullptr;
		if (tref h = unwrap_to_ref<node>(r.first->get())) {
			const rr_sig s = get_rr_sig<node>(h);
			same = &earlier[s];
			if (!present.contains(s)) { same->push_back(i); continue; }
		}
		tref next = same && !same->empty()
			? nso_rr_apply_unless_earlier<node>(rs, i, *same, nn)
			: nso_rr_apply<node>(r, nn);
		if (same) same->push_back(i);
		if (next != nn) nn = next, add_sigs(r.second->get());
	}

#ifdef TAU_CACHE
	cache[{rs, n, widening, hooks}] = nn;
#endif // TAU_CACHE
	return nn;
}

template <NodeType node>
result<tref> apply_rules_until_repeat(const rewriter::rules& rules, tref fm);

// Bottom-up tree transformer that finds fixpoint calls in a formula (an
// offset-free reference to a recurrence defined with offsets, e.g. `g(y)`
// for `g[n](x) := ...`), runs calculate_fixed_point on each, and records
// the results in `changes` for the caller to substitute. Non-call nodes
// are returned as they are. Applied by calculate_all_fixed_points below
// over a spec's main formula.
template <NodeType node>
struct fixed_point_transformer {
	using tau = tree<node>;
	using tt = tau::traverser;
	using type = typename node::type;

	// Keeps a copy of @p defs and builds its fixpoint-call table.
	fixed_point_transformer(const rr<node>& defs)
		: defs(defs), fpcalls(find_fpcalls(defs)) {}

	// Visitor step: when @p n is a wff- or bf-wrapped reference whose
	// signature names a fixpoint call (see find_fpcalls), calculate the
	// fixpoint in @p n's own world (wff or bf, from the wrapper) and
	// memoize it in `changes`; otherwise return @p n as is (the caller
	// substitutes `changes` afterwards). A call of a relation with several
	// indexes follows its first index, the others at 0
	// (build_enumerated_main_step). Returns nullptr on a failed fixpoint
	// calculation, which aborts the traversal; the cause is in `outcome`.
	tref operator()(tref n) {
		const auto& t = tau::get(n);
		if (!t.has_child()) return n;
		if (auto it = changes.find(n); it != changes.end())
			return it->second;
		tref ref = t.first();
		bool is_ref = (t.is(tau::wff) && is<node, tau::wff_ref>(ref))
			|| (t.is(tau::bf) && is<node, tau::bf_ref>(ref)
				&& !tau::get(ref).child_is(tau::application));
		if (!is_ref) return n;
		auto sig = get_rr_sig<node>(ref);
		if (auto fpopt = fpcall(sig); fpopt) { // is fp call
			auto offset_arity = fpopt.value().offset_arity;
			auto typ = t.get_type();
			tref call = expand_arguments(n);
			if (!call) return nullptr;
			// calculate_fixed_point narrows `defs` to the rules
			// this call reaches, via call_sig.
			auto fp = outcome.merge_take(calculate_fixed_point<node>(
				defs, call, typ, offset_arity,
				get_fallback(typ, ref), fpopt.value()));
			if (!fp) return nullptr;
			LOG_DEBUG << "Fixed point call " << LOG_FM(n) << " calculated: "
				<< LOG_FM(*fp);
			return changes.emplace(n, *fp).first->second;
		}
		// `changes` is only ever keyed by the wrapping parent nodes, so a
		// non-call reference needs no propagation.
		return n;
	}

	// The fixpoint call @p n with the calls in its arguments expanded, or
	// nullptr with the cause in `outcome`. The enumeration reads only the
	// rules the called relation reaches (rules_reached_by_call) and reads any
	// other call as opaque, so the arguments of `q(f(x))` need their values
	// before; a call no rule rewrites stays as it is. A call that reaches a
	// relation whose value depends on itself stays opaque too
	// (reaches_circular_value), and n is then as written.
	tref expand_arguments(tref n) {
		tref args = tt(n) | tt::only_child | tau::ref | tau::ref_args
			| tt::ref;
		if (!args || !tau::get(args).find_top(is<node, tau::ref>)
			|| reaches_circular_value(args)) return n;
		trefs expanded;
		for (size_t k = 0; k != tau::get(args).children_size(); ++k) {
			const auto& arg = tau::get(args)[k];
			tref value = expand_term(arg.first());
			if (!value) return nullptr;
			expanded.push_back(tau::get_typed(tau::ref_arg, value,
				arg.get_ba_type()));
		}
		subtree_map<node, tref> with_values{
			{ args, tau::get(tau::ref_args, expanded) }};
		return rewriter::replace<node>(n, with_values);
	}

	// @p term with its calls expanded, the fixpoint calls first, as
	// nso_rr_apply expands a formula: a value can bring in a fixpoint call
	// again (`f(x) := h(x)` for `h[n](x) := ...`), so both go on until none is
	// left or the term repeats. nullptr on a failure.
	tref expand_term(tref term) {
		std::unordered_set<tref> seen;
		for (;;) {
			check_limits();
			if (holds_fpcall(term)) {
				if (!rewriter::post_order_traverser<node,
					fixed_point_transformer<node>,
					decltype(all)>(*this, all)(term))
						return nullptr;
				term = rewriter::replace<node>(term, changes);
			}
			auto value = outcome.merge_take(
				apply_rules_until_repeat<node>(
					defs.rec_relations, term));
			if (!value) return nullptr;
			term = *value;
			if (!holds_fpcall(term) || !seen.insert(term).second)
				return term;
		}
	}

	// Whether a call in @p args reaches, through the definitions, a relation
	// whose rules make a fixpoint call that comes back to the relation
	// (`h[n](x) := q(h(x))`). The value of h(x) then holds q(h(x)), whose
	// argument needs the value of h(x): the expansion of the arguments would
	// call itself without end. Through any other calls each fixpoint call
	// leads to relations that never come back to it, so it ends.
	bool reaches_circular_value(tref args) {
		if (!reach_circular) {
			// the relations the rules of each relation call, a fixpoint
			// call as a call of the relation it calculates
			std::map<rr_sig, std::set<rr_sig>> calls, by_value;
			for (const auto& [head, body] : defs.rec_relations) {
				tref h = unwrap_to_ref<node>(head->get());
				if (!h) continue;
				const rr_sig s = get_rr_sig<node>(h);
				for (tref rf : tau::get(body->get()).select_all(
					is<node, tau::ref>))
				{
					const rr_sig c = called_relation(rf);
					calls[s].insert(c);
					if (fpcall(get_rr_sig<node>(rf)))
						by_value[s].insert(c);
				}
			}
			auto reached_from = [&calls](const rr_sig& s) {
				std::set<rr_sig> seen{ s };
				std::vector<rr_sig> todo{ s };
				while (!todo.empty()) {
					const auto it = calls.find(todo.back());
					todo.pop_back();
					if (it == calls.end()) continue;
					for (const auto& c : it->second)
						if (seen.insert(c).second)
							todo.push_back(c);
				}
				return seen;
			};
			std::set<rr_sig> circular;
			for (const auto& [s, values] : by_value)
				for (const auto& v : values)
					if (reached_from(v).contains(s))
						circular.insert(s);
			reach_circular.emplace();
			if (!circular.empty()) for (const auto& [s, _] : calls)
				if (std::ranges::any_of(reached_from(s),
					[&circular](const rr_sig& c) {
						return circular.contains(c); }))
							reach_circular->insert(s);
		}
		return !reach_circular->empty() && std::ranges::any_of(
			tau::get(args).select_all(is<node, tau::ref>),
			[this](tref rf) {
				return reach_circular->contains(called_relation(rf));
			});
	}

	// The relation the call @p rf takes its value from: for a fixpoint call
	// the indexed one it calculates.
	rr_sig called_relation(tref rf) const {
		const rr_sig s = get_rr_sig<node>(rf);
		return fpcall(s).value_or(s);
	}

	// Whether @p fm holds a call the fixpoint pass calculates.
	bool holds_fpcall(tref fm) const {
		for (tref ref : tau::get(fm).select_all(is<node, tau::ref>))
			if (fpcalls.contains(get_rr_sig<node>(ref))) return true;
		return false;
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

	// Builds the fixpoint-call table from the definitions: for every
	// rule head with a nonzero offset arity, maps the OFFSET-FREE
	// signature (same name and argument arity, offset arity 0) to the
	// indexed one -- that offset-free form is how a fixpoint call is
	// written. When several offset arities share a name, the least one
	// wins (see the in-body TODO).
	std::unordered_map<rr_sig, rr_sig> find_fpcalls(const rr<node>& defs) {
		std::unordered_map<rr_sig, rr_sig> fpcalls;
		for (const auto& [head, _] : defs.rec_relations) {
			rr_sig sig = get_rr_sig<node>(tau::trim(head->get()));
			// TODO (LOW) decide how to call fp calculation for various
			// offset arity rels with otherwise same signature.
			// We currently call the rel with the least offset arity.
			// Should we provide a way how to specify exact relation to call?
			if (sig.offset_arity > 0) {
				rr_sig fp_sig(sig);
				fp_sig.offset_arity = 0;
				if (auto fp_exists = fpcall(fp_sig); fp_exists) {
					if (sig.offset_arity < fp_exists.value().offset_arity)
						fpcalls[fp_sig] = sig;
				} else {
					fpcalls.emplace(fp_sig, sig);
				}
			}
		}
		LOG_DEBUG << "Fixed point calls, call signature := indexed "
			"definition: " << LOG_VAL(fpcalls);
		return fpcalls;
	}

	// Returns the indexed signature the fixpoint call @p fp_sig calculates,
	// or no value when @p fp_sig is not a fixpoint call.
	std::optional<rr_sig> fpcall(const rr_sig& fp_sig) const {
		if (auto it = fpcalls.find(fp_sig); it != fpcalls.end())
			return { it->second };
		return {};
	}

	// Calculated fixpoint per call node, for the caller to substitute.
	subtree_map<node, tref> changes;
	// The reports of the fixpoint calculations, and the cause of a failure.
	result<tref> outcome;
	// The recurrence relation the calls are calculated against.
	rr<node> defs;
	// Offset-free call signature -> indexed definition signature.
	std::unordered_map<rr_sig, rr_sig> fpcalls;
	// The relations that reach one whose value depends on itself, once
	// asked for (reaches_circular_value).
	std::optional<std::set<rr_sig>> reach_circular;
};

/** @internal @copydoc calculate_all_fixed_points @endinternal */
template <NodeType node>
result<tref> calculate_all_fixed_points(const rr<node>& nso_rr) {
	result<tref> r;
	LOG_TRACE << "calculate_all_fixed_points/nso_rr: " << LOG_RR(nso_rr);
	TAU_TRY(bool valid, is_valid<node>(nso_rr));
	if (!valid)
		return r.with_error(code::type_error,
			"the recurrence relation is not valid");
	// transform fp calculation calls by calculation results
	fixed_point_transformer<node> fpt(nso_rr);
	tref new_main = rewriter::post_order_traverser<node, decltype(fpt),
		decltype(all)>(fpt, all)(nso_rr.main->get());
	r.merge(std::move(fpt.outcome));
	if (!new_main) {
		if (r.has_error()) return r;
		return r.with_error(code::internal_error,
			"fixed point calculation did not reach a fixed point");
	}
	if (fpt.changes.size()) {
		new_main = rewriter::replace<node>(new_main, fpt.changes);
		LOG_DEBUG << "Fixed point calls replaced by their fixed points: "
			<< LOG_FM(new_main);
	}
	LOG_TRACE << "calculate_all_fixed_points/new_main: " << LOG_FM(new_main);
	return r.with_value(new_main);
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
	auto transformer = [&matches_itself](tref n) -> tref {
		const auto& t = tau::get(n);
		if (t.is(tau::offset) && t[0].is(tau::variable)
			&& !matches_itself(t.first()))
			return tau::get(tau::offset,
				tau::get(node(tau::capture, t[0][0].data())));
		if (t.is(tau::shift) && t[0].is(tau::variable)
			&& !matches_itself(t.first()))
			return tau::get(tau::shift, {
				tau::get(node(tau::capture, t[0][0].data())),
				t[0].right_sibling() });
		return n;
	};
	subtree_set<node> head_vars;
	bool collecting = false;
	// The head variable whose occurrences a walk of a body turns into
	// captures; nullptr while the walk takes every head variable at once.
	tref param = nullptr;
	auto is_param = [&](tref var) {
		return param ? tau::subtree_equals(var, param)
			: head_vars.contains(var);
	};
	auto def_transformer = [&](tref n) -> tref {
		const auto& t = tau::get(n);
		if (t.is(tau::ref_arg) && t[0][0].is(tau::variable)
			&& !matches_itself(t[0].first()))
		{
			// If we collect head variables, save it; in a body
			// only a variable the head declared is a pattern hole
			// -- a bound variable of the body handed to a nested
			// call (`p(a) := ex c q(c)`) is a value, and turning
			// it into a capture would leave an unbound capture in
			// the expansion.
			if (collecting) head_vars.insert(tau::trim(n));
			else if (!is_param(tau::trim(n))) return n;
			auto type = t[0][0].get_ba_type();
			return tau::get_typed(tau::ref_arg,
				tau::get_typed(tau::bf,
					tau::get(node(tau::capture,	t[0][0][0].data()))
				, type)
			, type);
		}
		if (t.is(tau::bf) && t[0].is(tau::variable)
			&& !matches_itself(t.first()))
		{
			// A variable under a compound argument of the head (the x
			// of `f(x') := x`) is a pattern hole too, so the body reads
			// it as one; in a body only a head variable is.
			if (collecting) head_vars.insert(n);
			else if (!is_param(n)) return n;
			auto type = t[0].get_ba_type();
			return tau::get_typed(tau::bf,
				tau::get(node(tau::capture,	t[0][0].data())), type);
		}
		return n;
	};
	// We need to skip IO stream variables
	auto visit = [](tref n) {
		if (is_io_var<node>(n)) return false;
		return true;
	};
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
		if (n != h->get()) return tau::geth(n);
		return h;
	};
	rr<node> ret(nso_rr);
	for (auto& r : ret.rec_relations) {
		head_vars.clear();
		collecting = true;
		r .first = transform(r.first, true);
		collecting = false;
		// Only convert vars to capture that appear in the head of the definition
		r.second = transform(r.second, true);
	}
	ret.main = transform(nso_rr.main);
	LOG_TRACE << "transform_ref_args_to_captures/ret: " << LOG_RR(ret);
	return ret;
}

// The argument terms of a call or a definition head.
template <NodeType node>
trefs ref_arg_terms(tref ref) {
	using tau = tree<node>;
	trefs args;
	const auto& t = tau::get(ref);
	for (size_t i = 0; i < t.children_size(); ++i)
		if (const auto& c = t[i]; c.is(tau::ref_args))
			for (size_t j = 0; j < c.children_size(); ++j)
				args.push_back(c[j].first());
	return args;
}

// The rules @p rs with the rules of each head signature ordered most specific
// first, each signature's rules kept in the places they had among the other
// rules. A head comes first when it has fewer relative indices (`f[0]` before
// `f[n]`: an initial condition before its recurrence), then when its
// arguments hold more of a pattern: more nodes other than parameters, plus
// one for each repeated use of a parameter (`p(0)` before `p(x)`, `h(x, x)`
// before `h(x, y)`). So a head comes before every head it is an instance of:
// an instance binds a relative index to a number, which lowers the first
// count, or a parameter of the arguments to a term or to another parameter,
// which raises the second. Ties keep the order of the definitions.
// nso_rr_apply(rules) gives each call to the first of the rules whose head
// rewrites it, so of two heads that match a call the more specific one
// applies, whatever the order in which they were defined.
template <NodeType node>
rewriter::rules order_rules_most_specific_first(const rewriter::rules& rs) {
	using tau = tree<node>;
	using tt = tau::traverser;
#ifdef TAU_CACHE
	// The order depends on nothing but the rules, and callers apply the same
	// rule set over and over: do the walk over the heads once per rule set.
	using cache_t = std::map<rewriter::rules, rewriter::rules>;
	static cache_t& cache = tau::template create_cache<cache_t>();
	if (auto it = cache.find(rs); it != cache.end()) return it->second;
#endif // TAU_CACHE
	// (relative indices, pattern size of the arguments)
	std::vector<std::pair<size_t, size_t>> key(rs.size());
	std::map<rr_sig, std::vector<size_t>> places;
	for (size_t i = 0; i < rs.size(); ++i) {
		tref h = unwrap_to_ref<node>(rs[i].first->get());
		if (!h) continue;
		places[get_rr_sig<node>(h)].push_back(i);
		for (const auto& o : (tt(h) | tau::offsets || tau::offset)())
			if (o[0].get_type() == tau::capture) ++key[i].first;
		std::map<size_t, size_t> uses;
		std::function<void(tref)> count = [&](tref m) {
			const auto& t = tau::get(m);
			if (t.is(tau::capture)) {
				++uses[static_cast<size_t>(t.data())];
				return;
			}
			++key[i].second;
			for (tref c : t.children()) count(c);
		};
		for (tref a : ref_arg_terms<node>(h)) count(a);
		for (const auto& u : uses) key[i].second += u.second - 1;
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
#ifdef TAU_CACHE
	cache.emplace(rs, out);
#endif // TAU_CACHE
	return out;
}

// The first call in @p fm whose definition rule depends on the values of its
// arguments, not on their text, or nullptr.
//
// A definition head holds parameters (README, "Functions and predicates"),
// but a parameter may be repeated (`h(x, x) := T`); a written head holding a
// constant or a compound term is refused where it is defined
// (definition_head_non_parameter), and is still handled here for rules built
// otherwise. The rewriter matches such a head by the text of the call:
// `h(a, a)` matches `h(x, x)`, while `h(a, b)` matches only the catch-all
// `h(x, y)`, although it is `h(a, a)` for a = b.
// So a call whose argument at such a position is not a constant (it holds a
// variable, bound or free, or a stream read) cannot choose its rule by its
// text, and is reported here, to be refused rather than committed to the
// rule its text happens to match. So is a call of another definition that
// passes such an argument on to such a position: the normalizer of `sat`
// and `valid` expands the registered definitions only after it has
// eliminated the quantifiers, when a bound argument no longer shows its
// binder. Calls with constant arguments and names whose heads hold only
// distinct parameters are matched as before. A name is its symbol and its
// number of arguments, so that a fixpoint call `h(z)` of a recurrence
// `h[n](x)` counts as a call of it.
template <NodeType node>
tref undecided_call(const rewriter::rules& rules, tref fm) {
	using tau = tree<node>;
	using name_key = std::pair<size_t, size_t>;
	auto key_of = [](tref ref) {
		const rr_sig s = get_rr_sig<node>(ref);
		return name_key{ s.name, s.arg_arity };
	};
	// the argument terms of a call or a head
	auto args_of = [](tref ref) { return ref_arg_terms<node>(ref); };
	auto capture_of = [](tref arg) -> tref {
		const auto& t = tau::get(arg);
		if (t.is(tau::capture)) return arg;
		return t.has_child() && t[0].is(tau::capture) ? t.first() : nullptr;
	};
	// a term holding a variable (bound or free), a stream read or a
	// parameter; an uninterpreted constant names one object
	// whether a term holds a free variable (a variable of the formula
	// around it, bound there or not), a stream read or a parameter, by
	// scope: a variable bound inside the term itself (`fex x x`) is no
	// value the term depends on, a variable of the same name outside that
	// binder is (`z & (fex z z)`); an uninterpreted constant names one
	// object
	std::function<bool(tref, std::set<std::string>&, bool)> has_free =
		[&](tref n, std::set<std::string>& bound, bool params) -> bool
	{
		const auto& t = tau::get(n);
		if (t.is(tau::capture)) return params;
		if (t.is(tau::variable)) {
			if (t.find_top(is<node, tau::uconst_name>)) return false;
			if (t.child_is(tau::io_var)) return true;
			return !bound.contains(get_var_name<node>(n));
		}
		if (t.is(tau::bf_fex) || t.is(tau::bf_fall)) {
			std::vector<std::string> added;
			for (size_t i = 0; i + 1 < t.children_size(); ++i)
				for (tref v : t[i].select_all(is<node, tau::variable>))
					if (auto nm = get_var_name<node>(v);
						bound.insert(nm).second) added.push_back(nm);
			const bool r = has_free(t.child(t.children_size() - 1),
				bound, params);
			for (const auto& nm : added) bound.erase(nm);
			return r;
		}
		for (size_t i = 0; i < t.children_size(); ++i)
			if (has_free(t.child(i), bound, params)) return true;
		return false;
	};
	auto symbolic = [&has_free](tref a, bool params = true) {
		std::set<std::string> bound;
		return has_free(a, bound, params);
	};
	// two closed arguments a head can tell apart or match by their text:
	// the same text, or no term binder and no operator in either (`fall x x`
	// is 0 under another text; function calls and constants are matched by
	// their text, as the definitions are on the base)
	auto term_binder = [](tref a) {
		return tau::get(a).find_top([](tref n) {
			const auto& t = tau::get(n);
			return t.is(tau::bf_fex) || t.is(tau::bf_fall)
				|| second_order::is_step_call<node>(n); }) != nullptr;
	};
	auto holds_operator = [](tref a) {
		return tau::get(a).find_top(second_order::is_step_call<node>)
			!= nullptr;
	};
	auto by_text = [&](tref a, tref b) {
		return tau::subtree_equals(a, b)
			|| (!term_binder(a) && !term_binder(b));
	};
	// the heads of each name, and the argument positions at which a head
	// holds something other than a parameter seen once
	std::map<name_key, std::vector<trefs>> heads;
	std::map<name_key, std::set<size_t>> patterned;
	for (const auto& rule : rules) {
		tref ref = unwrap_to_ref<node>(rule.first->get());
		if (!ref) continue;
		const name_key k = key_of(ref);
		trefs hargs = args_of(ref);
		std::map<size_t, size_t> first_at;
		for (size_t i = 0; i < hargs.size(); ++i) {
			tref c = capture_of(hargs[i]);
			if (!c) { patterned[k].insert(i); continue; }
			auto [it, fresh] = first_at.emplace(tau::get(c).data(), i);
			if (!fresh) patterned[k].insert({ it->second, i });
		}
		heads[k].push_back(std::move(hargs));
	}
	if (patterned.empty()) return nullptr;
	// the positions whose parameter a rule passes on, inside an argument,
	// to a position in `tainted` of another call, closed under that
	std::map<name_key, std::set<size_t>> tainted = patterned, passed;
	// whether a call of name @p k with arguments @p cargs depends on the
	// values of its arguments (@p params: whether a parameter counts)
	auto undecided = [&](const name_key& k, const trefs& cargs,
		bool params) -> bool
	{
		if (auto it = passed.find(k); it != passed.end())
			for (size_t j : it->second)
				if (j < cargs.size() && symbolic(cargs[j], params))
					return true;
		if (!patterned.contains(k)) return false;
		// a head decides the call by its text when each of its
		// arguments is a parameter seen once, a parameter repeated over
		// arguments it tells apart or matches by their text, or a
		// constant met by an argument it tells apart or matches so
		for (const trefs& hargs : heads[k]) {
			if (hargs.size() != cargs.size()) continue;
			std::map<size_t, tref> bound;
			for (size_t j = 0; j < cargs.size(); ++j) {
				tref a = cargs[j];
				const bool open = symbolic(a, params);
				if (tref c = capture_of(hargs[j])) {
					auto [b, fresh] = bound.emplace(
						tau::get(c).data(), a);
					if (fresh || tau::subtree_equals(b->second, a))
						continue;
					if (open || symbolic(b->second, params))
						return true;
					// of no use to wait for the parameters: the text of
					// an operator never shows its value
					if (holds_operator(a) || holds_operator(b->second))
						return true;
					// a parameter: decided where the body is expanded
					if (symbolic(a) || symbolic(b->second)) continue;
					if (!by_text(a, b->second)) return true;
				} else if (open || (!symbolic(a) && !by_text(a, hargs[j])))
					return true;
			}
		}
		return false;
	};
	// the names a call of which is undecided whatever its arguments: a
	// rule body calls such a head with a variable of the body (`q(x) :=
	// all y p(y)`), which the rewriting reaches within one round and the
	// fixpoints without any check, or calls such a name
	std::set<name_key> always;
	for (bool changed = true; changed; ) {
		changed = false;
		for (const auto& rule : rules) {
			tref ref = unwrap_to_ref<node>(rule.first->get());
			if (!ref) continue;
			const name_key k = key_of(ref);
			const trefs hargs = args_of(ref);
			for (tref call : tau::get(rule.second->get()).select_all(
				is<node, tau::ref>))
			{
				const name_key ck = key_of(call);
				const trefs cargs = args_of(call);
				if (!always.contains(k) && (always.contains(ck)
					|| undecided(ck, cargs, false)))
				{
					always.insert(k);
					changed = true;
				}
				auto it = tainted.find(ck);
				if (it == tainted.end()) continue;
				const std::set<size_t> at = it->second;
				for (size_t j : at) {
					if (j >= cargs.size()) continue;
					for (size_t i = 0; i < hargs.size(); ++i) {
						tref c = capture_of(hargs[i]);
						if (!c) continue;
						const auto id = tau::get(c).data();
						if (!tau::get(cargs[j]).find_top(
							[id](tref n) {
								const auto& t = tau::get(n);
								return t.is(tau::capture)
									&& t.data() == id;
							})) continue;
						if (tainted[k].insert(i).second)
							changed = true;
						if (passed[k].insert(i).second)
							changed = true;
					}
				}
			}
		}
	}
	for (tref w : tau::get(fm).select_all([](tref n) {
		const auto& t = tau::get(n);
		return (t.is(tau::wff) && t.child_is(tau::wff_ref))
			|| (t.is(tau::bf) && t.child_is(tau::bf_ref)); }))
	{
		tref ref = unwrap_to_ref<node>(w);
		if (!ref) continue;
		const name_key k = key_of(ref);
		if (always.contains(k) || undecided(k, args_of(ref), true))
			return w;
	}
	return nullptr;
}

// @p fm, or an error naming its first call whose definition rule depends on
// the values of its arguments (undecided_call).
template <NodeType node>
result<tref> refuse_undecided_calls(const rewriter::rules& rules, tref fm) {
	result<tref> r;
	if (tref w = undecided_call<node>(rules, fm))
		return r.with_error(code::unsupported_operation,
			"which definition rule applies to this call depends on the "
			"values of its arguments, which are not constants: a "
			"definition it uses has a head that repeats a parameter, "
			"and such a head is "
			"matched by the text of the arguments; write the heads with "
			"distinct parameters only and put the case split in the body "
			"(h(x, y) := (x = y && ...) || (x != y && ...))",
			{{label::value, truncate_for_message(TAU_TO_STR(w))}});
	return r.with_value(fm);
}

// The names of the definitions @p fm calls, each once and in the order of
// their first call ("f, g"), or empty when it calls none.
template <NodeType node>
std::string called_definition_names(tref fm) {
	using tau = tree<node>;
	std::vector<std::string> names;
	for (tref ref : tau::get(fm).select_all(is<node, tau::ref>)) {
		const std::string& name = rr_dict_name(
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

// The error of a definition expansion that comes back to @p at, a form it
// had reached before. Every step of the expansion is a function of the form
// it starts from, so from there it goes round the same forms for ever: the
// definitions do not terminate for this argument. That is a fault of the
// definitions the user wrote, not a give-up of Tau, so it is a user error
// (code::invalid_argument) that names the definitions @p at calls and @p at
// itself.
template <NodeType node>
result<tref> definition_expansion_cycles(tref at) {
	result<tref> r;
	static constexpr std::string_view msg =
		"definition expansion oscillates without reaching a normal "
		"form: unfolding the definitions comes back to a form it "
		"reached before, so they do not terminate for this argument";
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
		return wraps(t) || t.is(tau::wff_neg) || t.is(tau::wff_and)
			|| t.is(tau::wff_or) || t.is(tau::wff_xor)
			|| t.is(tau::wff_imply) || t.is(tau::wff_rimply)
			|| t.is(tau::wff_equiv) || t.is(tau::wff_conditional)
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
	auto arity_note = [&rules](tref ref) -> std::string {
		const rr_sig sig = get_rr_sig<node>(ref);
		std::set<size_t> takes;
		bool own_arity = false;
		auto see_head = [&](tref h_tree) {
			const tref head = unwrap_to_ref<node>(h_tree);
			if (!head) return;
			const rr_sig h = get_rr_sig<node>(head);
			if (h.name != sig.name) return;
			if (h.arg_arity == sig.arg_arity) own_arity = true;
			else takes.insert(h.arg_arity);
		};
		for (const auto& rule : rules) see_head(rule.first->get());
		if (const auto* heads =
			definitions<node>::instance().get_definition_heads())
			for (const auto& h : *heads) see_head(h->get());
		// a definition with the call's own number of arguments is refused
		// for another reason (its offsets, a rule that does not rewrite):
		// the count is not why
		if (own_arity) return {};
		if (takes.empty()) return {};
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
	// The call stands as a value and the definitions of its name and number
	// of arguments are formulas, true or false: `p(y) = 0` for
	// `p(x) := x = 0`.
	auto kind_note = [&rules](tref ref) -> std::string {
		const rr_sig sig = get_rr_sig<node>(ref);
		bool formula = false, value = false;
		auto see = [&](const rewriter::rules& defs) {
			for (const auto& [h_tree, body] : defs) {
				const tref head = unwrap_to_ref<node>(h_tree->get());
				if (!head) continue;
				const rr_sig h = get_rr_sig<node>(head);
				if (h.name != sig.name || h.arg_arity != sig.arg_arity)
					continue;
				(tau::get(body->get()).is(tau::wff) ? formula : value)
					= true;
			}
		};
		see(rules);
		see(definitions<node>::instance().get_sym_defs());
		if (!formula || value) return {};
		return "; its definition is a formula, true or false, and the call "
			"stands where a value is expected";
	};
	// A value applied by a name that has no definition at all can be meant as
	// a function: say how it is written. A predicate, a call with an index or a
	// fallback, and one without arguments can only be defined.
	auto function_note = [&rules](tref ref) -> std::string {
		const rr_sig sig = get_rr_sig<node>(ref);
		if (sig.offset_arity || sig.arg_arity == 0 || has_fallback<node>(ref))
			return {};
		auto same_name = [&sig](const htref& h) {
			const tref head = unwrap_to_ref<node>(h->get());
			return head && get_rr_sig<node>(head).name == sig.name;
		};
		if (std::ranges::any_of(rules, [&](const rewriter::rule& rule) {
			return same_name(rule.first); })) return {};
		if (const auto* heads =
			definitions<node>::instance().get_definition_heads();
			heads && std::ranges::any_of(*heads, same_name)) return {};
		const std::string f = tau::get(ref)[0].get_string();
		std::string note = ". Define " + f;
		// a quantifier takes a name of several letters under charvar off
		const bool now = is_readable_var_name(f, pretty_printer_charvar);
		if (now || is_readable_var_name(f, false)) note += ", or let a "
			"quantifier bind it as a function, with ex " + f + " or all "
			+ f + (now ? "" : " under charvar off");
		return note + "; only solve takes a free function";
	};
	// Whether the definitions of a call without an index ask for that call again,
	// themselves or through others: a call with an index asks for a step before.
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
		std::string note = arity_note(ref);
		if (note.empty() && as_value) note = kind_note(ref);
		if (note.empty() && as_value) note = function_note(ref);
		return r.with_error(code::not_found, "unresolved function or "
			"predicate symbol: no definition applies to it" + note,
			{{ label::value, truncate_for_message(TAU_TO_STR(ref)) }});
	};
	TAU_TRY(fm, refuse_value_as_formula<node>(fm, false));
	tref first = fm ? tau::get(fm).find_top(is<node, tau::ref>) : nullptr;
	if (!first) return r.with_value(fm);
	if (rules.empty()) return refuse(first, tau::get(fm).find_top(
		[first](tref n) { return tau::get(n).is(tau::bf_ref)
			&& tau::get(n).first() == first; }) != nullptr);
	// the rules and the calls as nso_rr_apply matches them
	const rr<node> captured = transform_ref_args_to_captures<node>(
		rr<node>(rules, tau::geth(fm)));
	auto is_call = [](tref n) {
		const auto& t = tau::get(n);
		return (t.is(tau::wff) && t.child_is(tau::wff_ref))
			|| (t.is(tau::bf) && t.child_is(tau::bf_ref));
	};
	for (tref call : tau::get(captured.main->get()).select_all(is_call)) {
		tref ref = unwrap_to_ref<node>(call);
		if (!ref) continue;
		const rr_sig sig = get_rr_sig<node>(ref);
		// a rule of the call's head rewrites it (an offset-free call of an
		// indexed family is its fixpoint call)
		const bool applies = std::ranges::any_of(captured.rec_relations,
			[&](const rewriter::rule& rule) {
				tref head = unwrap_to_ref<node>(rule.first->get());
				if (!head) return false;
				const rr_sig h = get_rr_sig<node>(head);
				return h.name == sig.name && h.arg_arity == sig.arg_arity
					&& (h.offset_arity == sig.offset_arity
						|| sig.offset_arity == 0)
					&& tau::get(nso_rr_apply<node>(rule, call))
						!= tau::get(call);
			});
		if (!applies) return refuse(ref, tau::get(call).is(tau::bf));
	}
	return r.with_value(fm);
}

template <NodeType node>
bool has_partial_body(const rewriter::rules& rules) {
	return std::ranges::any_of(rules, [](const rewriter::rule& rule) {
		return holds_partial_cast<node>(rule.second->get());
	});
}

// Expand arguments before the predicate can move them under a negation
// or discard them. Keep the cases of each head together, in priority order.
template <NodeType node>
tref expand_arguments_first(const std::unordered_map<rr_sig, rewriter::rules>& cases,
	tref fm)
{
	using tau = tree<node>;
	tref next = fm;
	std::unordered_set<rr_sig> tried;
	for (auto kind : { tau::bf_ref, tau::wff_ref }) {
		auto expand = [&](tref n) {
			const auto& t = tau::get(n);
			if (!t.is(kind) || !t.child_is(tau::ref)) return true;
			auto sig = get_rr_sig<node>(t.first());
			if (!tried.insert(sig).second) return true;
			if (auto it = cases.find(sig); it != cases.end())
				next = nso_rr_apply<node>(it->second, fm);
			return next == fm;
		};
		post_order<node>(fm).search_unique(expand);
		if (next != fm) break;
	}
	return next;
}

/**
 * @internal
 * @brief Applies @p rules round by round until the formula stops changing.
 *
 *  A round that leaves the formula as it was is a fixpoint, unless a rule
 *  still rewrites it: the rules of the round then led back to the start
 *  (`a(x) := b(x). b(x) := a(x).`). A formula that comes back to an earlier
 *  state after a change is a cycle of two rounds or more. Neither is a
 *  result: the formula reached would still hold unexpanded calls, which
 *  looks like a real answer to every caller, so both are an error that
 *  blames the definitions, as in expand_defs_until_settled. An expansion
 *  that keeps growing never repeats a state: it runs until a limit of the
 *  command is reached (global_limits.h).
 * @tparam node Tree node type.
 * @param rules The rules of the expansion.
 * @param fm Formula to expand.
 * @return The formula reached, or an error report if the expansion cycles.
 * @throws limit_reached when a limit of the command is reached first.
 * @endinternal
 */
template <NodeType node>
result<tref> apply_rules_until_repeat(const rewriter::rules& rules, tref fm) {
	using tau = tree<node>;
	result<tref> r;
	// the start belongs to the states: coming back to it is a cycle; the
	// states are compared up to double negations, which the expansion
	// builds and does not fold with the hooks off, and up to repeated
	// operands of a chain (expansion_state)
	std::unordered_set<tref> visited{ expansion_state<node>(fm) };
	// A rule rewrites a call, the reference its head wraps: a formula with
	// no call left is expanded, as in expand_defs_until_settled. A rule
	// applied to it can still rebuild it (its traversal builds the nodes
	// again, the construction hooks included), which is no expansion: read
	// as one, that rebuild was refused as a cycle (`qz(p.a)`, whose fixed
	// point leaves `p.a = 0`). Only when every head wraps a reference.
	const bool heads_are_calls = std::ranges::all_of(rules,
		[](const rewriter::rule& rule) {
			return unwrap_to_ref<node>(rule.first->get()) != nullptr; });
	std::unordered_map<rr_sig, rewriter::rules> cases;
	if (heads_are_calls && has_partial_body<node>(rules))
		for (const auto& rule : rules)
			cases[get_rr_sig<node>(unwrap_to_ref<node>(rule.first->get()))]
				.push_back(rule);
	auto expanded = [&](tref f) {
		return heads_are_calls
			&& !tree<node>::get(f).find_top(is<node, tree<node>::ref>);
	};
	for (;;) {
		check_limits();
		if (expanded(fm)) return r.with_value(fm);
		TAU_TRY(fm, refuse_undecided_calls<node>(rules, fm));
		tref next = cases.empty() ? nso_rr_apply<node>(rules, fm)
			: expand_arguments_first<node>(cases, fm);
		if (next == fm) {
			// A cycle closing within one round leaves fm as it was
			// too: a rule that still rewrites it tells it apart. As in
			// nso_rr_apply(rules, fm), a rule whose head signature
			// occurs nowhere in fm cannot rewrite it and is not tried
			// (a head that wraps no reference always is).
			std::unordered_set<rr_sig> present;
			for (tref ref : tau::get(fm).select_all(is<node, tau::ref>))
				present.insert(get_rr_sig<node>(ref));
			for (const auto& rule : rules) {
				if (tref h = unwrap_to_ref<node>(rule.first->get());
					h && !present.contains(get_rr_sig<node>(h)))
						continue;
				if (nso_rr_apply<node>(rule, fm) != fm)
					return definition_expansion_cycles<node>(fm);
				// An identity rule matches and returns exactly its call.
				// Check the match too, since another case of the same
				// family may have a different index or argument.
				if (tau::subtree_equals(rule.first->get(), rule.second->get())
					&& unwrap_to_ref<node>(rule.first->get())
					&& tau::get(fm).find_top([&](tref n) {
						return rule_rewrites_at<node>(rule, n);
					})) return definition_expansion_cycles<node>(fm);
			}
			return r.with_value(fm);
		}
		fm = next;
		if (!cases.empty() && tau::get(fm).is(tau::wff)
			&& holds_partial_cast<node>(fm)) {
			TAU_TRY(fm, guard_partial_casts<node>(fm));
		}
		if (expanded(fm)) return r.with_value(fm);
		if (!visited.insert(expansion_state<node>(fm)).second)
			return definition_expansion_cycles<node>(fm);
	}
}

// The rules @p rules as the fixed points are calculated with them over finite
// traces: each formula with the constraints of its comparisons
// (guard_reads_outside_trace), since every round of the calculation folds.
template <NodeType node>
static result<rewriter::rules> rules_over_finite(const rewriter::rules& rules)
{
	using tau = tree<node>;
	result<rewriter::rules> r;
	trace_guards<node> guards;
	guards.with_calls = true;
	rewriter::rules out;
	for (const auto& [head, body] : rules) {
		tref b = body->get();
		if (tau::get(b).is(tau::wff)) {
			TAU_TRY(b, comparisons_over_finite<node>(b, guards));
		}
		use_hooks_guard<node> hooks_on(true);
		out.emplace_back(head, tau::geth(tau::reget(b)));
	}
	return r.with_value(std::move(out));
}

// The rules of @p nso_rr that its main formula reaches, with the calls in their
// bodies of definitions without an index expanded by @p rules, the rules of
// @p nso_rr with captures: an argument is then in the comparisons that read it.
// @p fpcalls: fixed_point_transformer. The result has captures.
template <NodeType node>
static result<rr<node>> with_definitions_in_bodies_expanded(
	const rr<node>& nso_rr, const rewriter::rules& rules,
	const std::unordered_map<rr_sig, rr_sig>& fpcalls)
{
	using tau = tree<node>;
	result<rr<node>> r;
	rewriter::rules plain;
	for (const auto& rule : rules) {
		const rr_sig sig = get_rr_sig<node>(tau::trim(rule.first->get()));
		if (sig.offset_arity == 0 && !fpcalls.contains(sig))
			plain.push_back(rule);
	}
	rr<node> out = rules_reached_from_main<node>(nso_rr);
	for (auto& [head, body] : out.rec_relations) {
		TAU_TRY(tref expanded, apply_rules_until_repeat<node>(plain, body->get()));
		if (expanded != body->get())
			body = tau::geth(canonize_quantifier_ids<node>(expanded));
	}
	out = transform_ref_args_to_captures<node>(out);
	out.rec_relations = order_rules_most_specific_first<node>(
		out.rec_relations);
	return r.with_value(std::move(out));
}

// The first call in @p fm that asks the fixed point of a recurrence of
// @p nso_rr for a value of another step, or nullptr. A comparison in the
// recurrence that reads that value is decided by whether the step exists, and
// shows only once the calls are expanded; the calculation has folded it by then.
// @p fpcalls: fixed_point_transformer.
template <NodeType node>
static tref fixed_point_of_other_step(const rr<node>& nso_rr,
	const std::unordered_map<rr_sig, rr_sig>& fpcalls, tref fm)
{
	using tau = tree<node>;
	// a value reads what the definitions read that it calls: `f(1)` with
	// `f(y) := o1[t+1] & y`
	auto reads_other = [&nso_rr](tref value) {
		return reads_other_steps<node>(value) || std::ranges::any_of(
			tau::get(value).select_all(is<node, tau::ref>),
			[&nso_rr](tref c) {
				if (second_order::is_application<node>(c)) return false;
				const auto reached = rules_reached_by_call<node>(
					nso_rr, get_rr_sig<node>(c));
				return std::ranges::any_of(reached.rec_relations,
					[](const rewriter::rule& rule) {
						return reads_other_steps<node>(
							rule.second->get()); });
			});
	};
	auto takes_other_step = [&reads_other](tref call) {
		if (second_order::is_application<node>(call)) return false;
		return std::ranges::any_of(ref_arg_terms<node>(call), reads_other);
	};
	// The calls in @p text that are given the value of an operator at another
	// step. The argument is a name then, and what is read for it stands beside the
	// call (names_operator_value).
	auto given_values = [&reads_other](tref text) {
		subtree_set<node> out;
		if (!tau::get(text).find_top(names_operator_value<node>)) return out;
		std::vector<std::string> names; // of such values, in scope
		size_t scope = 0, scopes = 0;
		std::set<std::pair<tref, size_t>> seen;
		auto uses_one = [&names](tref n) {
			return std::ranges::any_of(names, [n](const std::string& name) {
				return comparison_reads<node>::uses(n, name); }); };
		std::function<void(tref)> walk = [&](tref n) {
			if (!seen.emplace(n, scope).second) return;
			const auto& t = tau::get(n);
			if (names_operator_value<node>(n)) {
				const auto& both = tau::get(t[0].second())[0];
				const bool other = reads_other(both.first())
					|| uses_one(both.first());
				const size_t outer = scope;
				if (other) {
					names.push_back(get_var_name<node>(t[0].first()));
					scope = ++scopes;
				}
				walk(both.second());
				if (other) names.pop_back(), scope = outer;
				return;
			}
			if (t.is(tau::ref) && !second_order::is_application<node>(n)
				&& !second_order::is_operator_call<node>(n) && uses_one(n))
					out.insert(tau::trim_right_sibling(n));
			for (tref c : t.children()) walk(c);
		};
		walk(text);
		return out;
	};
	const auto given = given_values(fm);
	for (tref call : tau::get(fm).select_all(is<node, tau::ref>)) {
		auto it = fpcalls.find(get_rr_sig<node>(call));
		if (it == fpcalls.end()) continue;
		bool takes = takes_other_step(call)
			|| given.contains(tau::trim_right_sibling(call));
		for (const auto& rule : rules_reached_by_call<node>(nso_rr,
			it->second).rec_relations)
		{
			const auto& body = tau::get(rule.second->get());
			takes = takes || std::ranges::any_of(body.select_all(
					is<node, tau::ref>), takes_other_step)
				|| !given_values(body.get()).empty()
				|| (body.is(tau::bf)
					&& reads_other_steps<node>(body.get()));
		}
		if (takes) return call;
	}
	return nullptr;
}

// Whether @p n compares terms that have no type by an order.
template <NodeType node>
bool orders_untyped_terms(tref n) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	if (!t.is(tau::wff) || !t.has_child()) return false;
	switch (t[0].value.nt) {
	case tau::bf_lt: case tau::bf_nlt: case tau::bf_lteq: case tau::bf_nlteq:
	case tau::bf_gt: case tau::bf_ngt: case tau::bf_gteq: case tau::bf_ngteq:
	case tau::bf_interval: return compares_untyped_terms<node>(t[0].get());
	default: return false;
	}
}

// The first `<=`, `>=` or interval between terms without a type that reads another
// step in a rule the fixed points called in @p fm reach, or nullptr. Where the step
// does not exist it is true between numbers, whose `<=` is the negation of `>`, and
// false in a Boolean algebra; the calculation has to know which before it folds.
// @p fpcalls: fixed_point_transformer.
template <NodeType node>
static tref untyped_order_of_other_step(const rr<node>& nso_rr,
	const std::unordered_map<rr_sig, rr_sig>& fpcalls, tref fm)
{
	using tau = tree<node>;
	auto depends = [](tref n) {
		if (!orders_untyped_terms<node>(n)) return false;
		const auto& op = tau::get(n)[0];
		return !op.is(tau::bf_lt) && !op.is(tau::bf_nlt)
			&& !op.is(tau::bf_gt) && !op.is(tau::bf_ngt)
			&& reads_other_steps<node>(n);
	};
	for (tref call : tau::get(fm).select_all(is<node, tau::ref>)) {
		auto it = fpcalls.find(get_rr_sig<node>(call));
		if (it == fpcalls.end()) continue;
		for (const auto& rule : rules_reached_by_call<node>(nso_rr,
			it->second).rec_relations)
				if (tref order = tau::get(rule.second->get())
					.find_top(depends)) return order;
	}
	return nullptr;
}

/** @internal @copydoc expand_calls @endinternal */
template <NodeType node>
result<tref> expand_calls(const rr<node>& nso_rr, bool finite) {
	using tau = tree<node>;
	result<tref> r;
	rr<node> rr_ = transform_ref_args_to_captures<node>(nso_rr);
	rr_.rec_relations = order_rules_most_specific_first<node>(
		rr_.rec_relations);
	// the calls the fixpoint pass computes, by their offset-free signature
	const fixed_point_transformer<node> fpt(rr_);
	const auto& fpcalls = fpt.fpcalls;
	auto has_fpcall = [&fpt](tref fm) { return fpt.holds_fpcall(fm); };
	// the rules as calculated with over finite traces, and before their
	// comparisons are constrained
	std::optional<rewriter::rules> finite_rules;
	std::optional<rr<node>> expanded;
	// the fixed points of the calls in @p fm put in their place
	auto calculate = [&](tref fm) -> result<tref> {
		result<tref> r;
		if (!finite || !has_fpcall(fm)) return calculate_all_fixed_points<
			node>(rr<node>(rr_.rec_relations, tau::geth(fm)));
		if (!expanded && fixed_point_of_other_step<node>(rr_, fpcalls, fm)) {
			TAU_TRY(expanded, with_definitions_in_bodies_expanded<node>(
				nso_rr, rr_.rec_relations, fpcalls));
			finite_rules.reset();
		}
		if (tref call = expanded ? fixed_point_of_other_step<node>(
			*expanded, fpcalls, fm) : nullptr; call)
				return r.with_error(code::unsupported_operation,
					"over finite traces the fixed point of a "
					"recurrence is not computed yet for a value of "
					"another step (x[t-1], x[t+1]), which need not "
					"exist: write the value to a stream and call the "
					"recurrence with that stream",
					{{label::value, truncate_for_message(
						TAU_TO_STR(call))}});
		if (tref order = !bodies_typed_next ? nullptr
			: untyped_order_of_other_step<node>(
				expanded ? *expanded : rr_, fpcalls, fm); order)
				return r.with_error(code::unsupported_operation,
					"over finite traces the fixed point of a "
					"recurrence is not computed yet for an order "
					"without a type that reads another step (x[t-1], "
					"x[t+1]): what it says where the step does not "
					"exist depends on the type: write the types in "
					"the definition",
					{{label::value, truncate_for_message(
						TAU_TO_STR(order))}});
		if (!finite_rules) {
			TAU_TRY(finite_rules, rules_over_finite<node>(
				(expanded ? *expanded : rr_).rec_relations));
		}
		return calculate_all_fixed_points<node>(
			rr<node>(*finite_rules, tau::geth(fm)));
	};
	// before the fixpoints, which expand their calls rule by rule
	{
		TAU_TRY(tref checked, refuse_undecided_calls<node>(
			rr_.rec_relations, rr_.main->get()));
		(void)checked;
	}
	TAU_TRY(tref main, r.measure("calculate_fixed_points", [&] {
		return calculate(rr_.main->get());
	}));
	// Substitute function and recurrence relation definitions.
	TAU_TRY(tref new_main, r.measure("apply_rec_relations", [&] {
		return apply_rules_until_repeat<node>(rr_.rec_relations, main);
	}));
	// The fixpoint pass above saw only the calls written in the main
	// formula. A call that a definition body brings in (`p(y) := h(y)` for
	// `h[n](x) := ...`) is offset-free, so no rule head matches it and the
	// expansion leaves it as an opaque call. Calculate such calls now and
	// expand what their values bring in, until no call is left to
	// calculate, or a formula repeats: a relation whose rule asks for its
	// own fixed point (`q[n]() := q() && x = 0`) brings the same call in
	// again with one more operand each time, and the call stays as written.
	{
		std::unordered_set<tref> seen{ expansion_state<node>(new_main) };
		while (has_fpcall(new_main)) {
			check_limits();
			// the fixpoint calculation expects canonical ids
			if (new_main != main)
				new_main = canonize_quantifier_ids<node>(new_main);
			TAU_TRY(tref again, r.measure("calculate_fixed_points", [&] {
				return calculate(new_main);
			}));
			if (again == new_main || !seen.insert(
				expansion_state<node>(again)).second) break;
			TAU_TRY(new_main, r.measure("apply_rec_relations", [&] {
				return apply_rules_until_repeat<node>(
					rr_.rec_relations, again);
			}));
			seen.insert(expansion_state<node>(new_main));
		}
	}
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
	TAU_TRY(new_main, second_order::eliminate_operators<node>(new_main));
	TAU_TRY_VOID(second_order::operators_apart<node>(new_main));
	// The expanded bodies came in with their ids shifted out of the way
	// (alpha_shift_rule_body). Renumber so the formula leaves with the
	// canonical numbering every other pass assumes: within a scope the
	// outer quantifier holds the larger id.
	if (new_main != main)
		new_main = canonize_quantifier_ids<node>(new_main);
	return r.with_value(new_main);
}

// nso_rr_apply(nso_rr), or with @p run nso_rr_apply_to_run(nso_rr): they
// differ in how the expanded formula is delayed.
template <NodeType node>
static result<tref> expand_and_delay(const rr<node>& nso_rr, bool run) {
	using tau = tree<node>;
	result<tref> r;
	LOG_TRACE << "nso_rr_apply/nso_rr: " << LOG_RR(nso_rr);
	LOG_DEBUG << "Applying the recurrence relations of the spec: "
		<< LOG_RR(nso_rr);
	const bool finite = ltl_finite_routing() && !reads_as_written;
	const bool calls = calls_definition<node>(nso_rr.main->get());
	// Over finite traces a comparison is decided first by whether the steps it
	// reads exist, and an argument is a read of the comparison it stands in
	// (`p(o1[t-1])` with `p(x) := x = x`): where one reads another step, nothing
	// is folded before the calls are expanded and the constraints written.
	const bool waits = finite && calls
		&& (reads_other_steps<node>(nso_rr.main->get())
			|| std::ranges::any_of(nso_rr.rec_relations,
				[](const rewriter::rule& rule) {
					return reads_other_steps<node>(
						rule.second->get()); }));
	tref new_main = nullptr;
	{
		std::optional<use_hooks_guard<node>> hooks_off;
		if (waits || has_partial_body<node>(nso_rr.rec_relations))
			hooks_off.emplace(false);
		TAU_TRY(new_main, expand_calls<node>(nso_rr, finite));
	}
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
	// A body without types is typed next (applied_bodies_typed), and only then
	// are its comparisons constrained and its starred reads decided.
	const bool typed_next = bodies_typed_next
		&& !calls_definition<node>(new_main)
		&& tau::get(new_main).find_top(is_untyped_term<node>);
	const bool starred_next = typed_next && !reads_as_written
		&& !ltl_finite_reading() && has_weak_read<node>(new_main);
	if (!defer_past_forward_shift && !ltl_finite_reading() && !starred_next
		&& (max_forward_offset<node>(new_main) > 0
			|| (calls && has_weak_read<node>(new_main))))
	{
		// asked here and not at the parse: every call is expanded, one
		// of a recurrence too, and has the types of the formula
		if (run && !ltl_finite_routing()) {
			TAU_TRY(new_main, keep_rule_steps_for_updates<node>(new_main));
		}
		// as the start at step 0 does for a formula written in place
		// (start_reads_at_zero); the statements of a constant and of an
		// update keep their starts by time constraints
		if (tau::get(new_main).is(tau::wff) && !tau_constant_shift
			&& !tau_value_shift && !missing_in_update
			&& zero_lookback<node>(new_main) == 0)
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
		if (typed_next) {
			if (guards.refuse_orders_over_bits && !r.merge_ok(
				refuse_orders_over_bits<node>(new_main))) return r;
		} else {
			TAU_TRY(new_main, comparisons_over_finite<node>(new_main,
				guards));
			if (calls && tau::use_hooks)
				new_main = tau::reget(new_main);
		}
	} else if (!finite && !starred_next) {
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
result<tref> nso_rr_apply_to_run(const rr<node>& nso_rr) {
	return expand_and_delay<node>(nso_rr, true);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__NSO_RR_TMPL_H__
