// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md
//
// Compositional decision of a conjunction (ltl-compositional): the parts of
// a conjunction that share no output are decided, and run, one by one.

#ifndef __IDNI__TAU__LTL_ABA_COMPOSITIONAL_TMPL_H__
#define __IDNI__TAU__LTL_ABA_COMPOSITIONAL_TMPL_H__

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "ltl_aba"

namespace idni::tau_lang {

// The names in @p fm that stand for one value through the whole
// specification: its uninterpreted constants, its free variables and the
// named constants of a dense order. nullopt when a constant holds an
// uninterpreted constant inside, which no part can be told apart by.
template <NodeType node>
static std::optional<std::set<std::string>> rigid_names(tref fm) {
	using tau = tree<node>;
	std::set<std::string> names;
	for (tref u : tau::get(fm).select_all(is_uconst<node>))
		names.insert(tau::get(u).to_str());
	for (tref v : tau::get(fm).get_free_vars())
		if (!tau::get(v).child_is(tau::io_var))
			names.insert(tau::get(v).to_str());
	for (tref c : tau::get(fm).select_all(is<node, tau::ba_constant>)) {
		const size_t type = tau::get(c).get_ba_type();
		// a literal of such a type holds no name, whatever its text is
		if (pack_type_is_equality_only<node>(type)) continue;
		const std::string text = tau::get(c).to_str();
		if (text.find("<") != std::string::npos
			&& text.find(":") != std::string::npos) return std::nullopt;
		if (!pack_type_is_dense_order<node>(type)) continue;
		// its named endpoints, read from the value: {[0,+inf)} names
		// none, and {a} and {[a,+inf)} both name a
		auto named = pack_constant_names<node>(type, c);
		if (!named) return std::nullopt;
		names.insert(named->begin(), named->end());
	}
	return names;
}

// The numeral of the time constraint @p c.
template <NodeType node>
static int64_t numeral_of_time(tref c) {
	using tau = tree<node>;
	const auto& t = tau::get(c);
	return get_payload_int<node>(t[0][0].is(tau::num) ? t[0][0] : t[0][1]);
}

// Whether @p fm, made of time constraints without a temporal operator, fails
// at every late step.
template <NodeType node>
static bool fails_late(tref fm) {
	using tau = tree<node>;
	const use_hooks_guard<node> simplified(true);
	const trefs all = tau::get(fm).select_top(is<node, tau::constraint>);
	int64_t late = 0;
	for (tref c : all) late = std::max(late, numeral_of_time<node>(c) + 2);
	if (late > std::numeric_limits<int_t>::max()) return false;
	subtree_map<node, tref> m;
	for (tref c : all) m[c] = tau::trim(ctn_holds_at<node>(c,
		static_cast<int_t>(late)) ? tau::_T() : tau::_F());
	return tau::get(rewriter::replace<node>(fm, m)).equals_F();
}

// The conjuncts of @p fm, the body of an `always`, in order. A disjunction of
// time constraints and one more operand gives those of the operand, each under
// the constraints and @p time: `[t > 1] -> (A && B)`, as the start at step 0
// writes a body that looks back, says `([t > 1] -> A) && ([t > 1] -> B)`. A
// conjunct that reads fixed steps or constants alone says the same at every step,
// so it has no constraint where a late step asks it.
template <NodeType node>
static void conjuncts_under_time(tref fm, const trefs& time, trefs& out) {
	using tau = tree<node>;
	using quantifiers_over_time_detail::chain_operands;
	use_hooks_guard<node> as_written(false);
	// no frame per link: a body can be a conjunction of very many rules
	for (trefs todo{ fm }; !todo.empty(); ) {
		poll_limits();
		const tref n = todo.back();
		todo.pop_back();
		const auto& t = tau::get(n);
		trefs all;
		if (t.child_is(tau::wff_parenthesis) || t.child_is(tau::wff_and))
			all = t[0].get_children();
		else if (t.child_is(tau::wff_neg)) {
			chain_operands<node>(n, tau::wff_and, all);
			if (all.size() < 2) all.clear();
		}
		if (!all.empty()) {
			todo.insert(todo.end(), all.rbegin(), all.rend());
			continue;
		}
		trefs any, rest, constraints = time;
		if (t.child_is(tau::wff_or)) any = get_dnf_wff_clauses<node>(n);
		else chain_operands<node>(n, tau::wff_or, any);
		for (tref c : any) {
			const auto& x = tau::get(c);
			const bool on_time = x.find_top(is<node, tau::constraint>)
				&& !x.find_top(is<node, tau::variable>)
				&& !x.find_top(is_temporal_quantifier<node>);
			(on_time ? constraints : rest).push_back(c);
		}
		if (any.size() > 1 && rest.size() == 1) {
			conjuncts_under_time<node>(rest[0], constraints, out);
			continue;
		}
		const trefs reads = t.select_top(is_child<node, tau::io_var>);
		const bool fixed = std::ranges::all_of(reads, is_io_initial<node>)
			&& !t.find_top(is<node, tau::constraint>);
		if (time.empty() || (fixed && !ltl_finite_reading()
			&& std::ranges::all_of(time, fails_late<node>)))
		{
			out.push_back(n);
			continue;
		}
		tref whole = time.front();
		for (size_t i = 1; i < time.size(); ++i)
			whole = tau::build_wff_or(whole, time[i]);
		out.push_back(tau::build_wff_or(whole, n));
	}
}

/** @internal @copydoc ltl_output_groups @endinternal */
template <NodeType node>
trefs ltl_output_groups(tref fm) {
	using tau = tree<node>;
	if (!fm || tau::get(fm).find_top(is<node, tau::ref>)) return {};
	auto peel = [](tref n) {
		while (tau::get(n).child_is(tau::wff_parenthesis))
			n = tau::get(n)[0].first();
		return n;
	};
	auto io_vars = [](tref n) {
		return tau::get(n).select_top(is_child<node, tau::io_var>);
	};
	// The clauses, as ltl_skeleton_with_testers splits them.
	trefs clauses;
	// Walked with an explicit stack, in order: the merged always body nests
	// one wff_and per rule, and a recursive walk would overflow the call
	// stack on a long one (as for collect_top_and_conjuncts).
	for (trefs todo{ fm }; !todo.empty(); ) {
		poll_limits();
		tref n = todo.back();
		todo.pop_back();
		if (const auto& t = tau::get(n); t.child_is(tau::wff_and)) {
			todo.push_back(t[0].second());
			todo.push_back(t[0].first());
		} else clauses.push_back(n);
	}
	auto is_always = [&](tref clause) {
		return tau::get(peel(clause)).child_is(tau::wff_always);
	};
	auto reads_step = [](tref n) {
		return tau::get(n).find_top(is<node, tau::constraint>) != nullptr;
	};
	// The always clauses form one always part, which the whole formula
	// starts where the skeleton starts their conjunction: at the latest
	// start of any of them, and so does a conjunct with no temporal
	// operator (README "Lookback initialization"). The parts take that
	// start, whatever rule gives it (skeleton_clause_start).
	int_t start = 0;
	for (tref clause : clauses) if (is_always(clause))
		start = std::max(start, skeleton_clause_start<node>(clause));
	// A piece is a clause, or a conjunct of the body of an always clause,
	// which then starts with the always part.
	struct piece { tref fm; bool in_always; };
	std::vector<piece> pieces;
	for (tref clause : clauses) {
		// A clause outside any temporal operator reads fixed steps only,
		// which hold at every step or at none. One that also reads the
		// step in a time constraint would be asked from step 0 as a part
		// of its own, with no stream to start it with the always part:
		// the conjunction is decided whole.
		if (!tau::get(clause).find_top(is_temporal_quantifier<node>)) {
			for (tref v : io_vars(clause))
				if (!is_io_initial<node>(v)) return {};
			if (start > 0 && reads_step(clause)) return {};
		}
		if (!is_always(clause)) {
			pieces.push_back({ clause, false });
			continue;
		}
		// the body's conjuncts, in order, with no frame per link
		for (trefs todo{ tau::get(peel(clause))[0].first() };
			!todo.empty(); )
		{
			poll_limits();
			tref n = todo.back();
			todo.pop_back();
			if (const auto& b = tau::get(peel(n)); b.child_is(tau::wff_and)) {
				todo.push_back(b[0].second());
				todo.push_back(b[0].first());
			} else pieces.push_back({ n, true });
		}
	}
	// The pieces joined by a shared output or a shared constant; inputs and
	// the warm-up marker of pin_written_warm_ups join none.
	std::vector<size_t> parent(pieces.size());
	std::iota(parent.begin(), parent.end(), 0);
	auto find = [&](size_t i) {
		while (parent[i] != i) i = parent[i] = parent[parent[i]];
		return i;
	};
	std::map<std::string, size_t> owner;
	std::vector<bool> marker_only(pieces.size(), false);
	for (size_t i = 0; i < pieces.size(); ++i) {
		bool marker_read = false, other_read = false;
		for (tref v : io_vars(pieces[i].fm)) {
			const std::string name = get_var_name<node>(v);
			if (name == "o__warmup") { marker_read = true; continue; }
			other_read = true;
			if (tau::get(v).is_input_variable()) continue;
			auto [it, fresh] = owner.emplace(name, i);
			if (!fresh) parent[find(i)] = find(it->second);
		}
		// a piece that is the marker alone gives way to the anchor below
		marker_only[i] = pieces[i].in_always && marker_read && !other_read;
		const auto rigid = rigid_names<node>(pieces[i].fm);
		if (!rigid) return {};
		for (const auto& name : *rigid) {
			// a key no stream has
			auto [it, fresh] = owner.emplace(" " + name, i);
			if (!fresh) parent[find(i)] = find(it->second);
		}
	}
	std::map<size_t, std::vector<size_t>> groups;
	for (size_t i = 0; i < pieces.size(); ++i)
		if (!marker_only[i]) groups[find(i)].push_back(i);
	if (groups.size() < 2) return {};
	use_hooks_guard<node> hooks_off(false);
	auto conjunction = [](const trefs& fms) {
		tref c = fms.front();
		for (size_t i = 1; i < fms.size(); ++i)
			c = tau::build_wff_and(c, fms[i]);
		return c;
	};
	trefs out;
	for (const auto& [_, members] : groups) {
		trefs part;
		for (size_t i : members) {
			const piece& p = pieces[i];
			if (!p.in_always) { part.push_back(p.fm); continue; }
			// A piece starts with the always part: the anchor of its
			// lookback on one of its streams starts it there. A piece
			// with no stream at a relative step has none to anchor.
			// Reading fixed steps only, it holds at every step or at
			// none. Reading the step in a time constraint, it would be
			// asked from step 0, where `[t >= 1]` fails though the
			// always part starts later: the conjunction is decided whole.
			// The Tau fixpoints fold the anchor, so a part they decide
			// has its warm-up pinned first (decide_ltl_aba_realizable).
			tref b = p.fm;
			if (body_max_lookback<node>(b) < start) {
				if (tref a = lookback_anchor<node>(b, start))
					b = tau::build_wff_and(b, a);
				else if (tau::get(b).find_top(is<node, tau::constraint>))
					return {};
			}
			part.push_back(tau::build_wff_always(b));
		}
		out.push_back(conjunction(part));
	}
	return out;
}

// The time constraint @p c, asked at the steps from + every * s, as one on s.
template <NodeType node>
static tref constraint_on_copy(tref c, int64_t from, int64_t every) {
	using tau = tree<node>;
	const int64_t n = numeral_of_time<node>(c);
	// what c says changes at the steps n and n + 1 only
	const int64_t at = n < from ? 0 : (n - from) / every;
	const int64_t first = std::max<int64_t>(at - 1, 0), last = at + 2;
	auto holds = [&](int64_t s) { return ctn_holds_at<node>(c,
		static_cast<int_t>(std::min<int64_t>(from + every * s,
			std::numeric_limits<int_t>::max()))); };
	const bool before = holds(first), after = holds(last);
	int64_t change = first;
	while (change <= last && holds(change) == before) ++change;
	if (change > last) return before ? tau::_T() : tau::_F();
	const tref time = tau::get(tau::ctnvar, "t");
	const tref step = tau::get_num(static_cast<uint64_t>(change));
	if (before == after) return before
		? tau::build_wff_ctn_neq(time, step)
		: tau::build_wff_ctn_eq(time, step);
	return after ? tau::build_wff_ctn_gteq(time, step)
		: tau::build_wff_ctn_lt(time, step);
}

/** @internal @copydoc ltl_copies_over_time @endinternal */
template <NodeType node>
trefs ltl_copies_over_time(tref fm) {
	using tau = tree<node>;
	if (!fm || ltl_finite_reading() || ltl_skeleton_without_warm_up
		|| has_past_operators<node>(fm)
		|| tau::get(fm).find_top(is<node, tau::ref>)) return {};
	// a value that all steps share joins them
	if (const auto rigid = rigid_names<node>(fm); !rigid || !rigid->empty())
		return {};
	auto io_vars = [](tref n) {
		return tau::get(n).select_top(is_child<node, tau::io_var>); };
	for (tref v : io_vars(fm)) {
		const std::string name = get_var_name<node>(v);
		if (is_ltl_guard_stream(name) || is_program_set_stream(name)
			|| name == "o__warmup" || forward_offset<node>(v) > 0
			|| (is_io_initial<node>(v)
				&& get_io_time_point<node>(v) < 0)) return {};
	}
	// The statements: `always` over a conjunct of a body, whose latest read is
	// `latest` steps back, asked from step `from` on, where the body starts;
	// or one that reads fixed steps alone. The conjuncts one by one, as the
	// distances that count are those between steps read together.
	const use_hooks_guard<node> as_written(false);
	struct statement { tref body; bool always; int_t latest, from; };
	std::vector<statement> statements;
	int_t every = 0;
	for (trefs todo{ fm }; !todo.empty(); ) {
		poll_limits();
		const tref n = todo.back();
		todo.pop_back();
		const auto& t = tau::get(n);
		if (t.child_is(tau::wff_parenthesis)) {
			todo.push_back(t[0].first());
			continue;
		}
		if (t.child_is(tau::wff_and)) {
			for (tref c : t[0].get_children()) todo.push_back(c);
			continue;
		}
		bool always = t.child_is(tau::wff_always);
		tref body = always ? t[0].first() : n;
		if (t.child_is(tau::wff_neg)) {
			tref no = t[0].first();
			while (tau::get(no).child_is(tau::wff_parenthesis))
				no = tau::get(no)[0].first();
			const auto& x = tau::get(no);
			if (x.child_is(tau::wff_neg)) {
				todo.push_back(x[0].first());
				continue;
			}
			// the statements of `!(A || B)` start where it does
			if (x.child_is(tau::wff_or)) {
				for (tref c : x[0].get_children()) {
					if (body_max_lookback<node>(c)
						!= body_max_lookback<node>(no)) return {};
					todo.push_back(tau::build_wff_neg(c));
				}
				continue;
			}
			if (x.child_is(tau::wff_sometimes)) always = true,
				body = tau::build_wff_neg(x[0].first());
		}
		if (has_temporal_operator<node>(body)) return {};
		// a time constraint alone is asked at the first step
		if (!always && tau::get(body).find_top(is<node, tau::constraint>))
			return {};
		const int_t start = body_max_lookback<node>(body);
		trefs conjuncts;
		conjuncts_under_time<node>(body, {}, conjuncts);
		for (tref c : conjuncts) {
			std::set<int_t> back;
			bool fixed = false;
			for (tref v : io_vars(c))
				if (is_io_initial<node>(v)) fixed = true;
				else back.insert(get_io_var_shift<node>(v));
			const bool timed = tau::get(c).find_top(
				is<node, tau::constraint>) != nullptr;
			// what reads fixed steps alone says the same at every step
			if (fixed ? !back.empty() || timed : !always) return {};
			const int_t latest = back.empty() ? 0 : *back.begin();
			for (int_t k : back) every = std::gcd(every, k - latest);
			const int_t deepest = back.empty() ? 0 : *back.rbegin();
			statements.push_back({ c, always && !fixed, latest,
				!fixed && start > deepest ? start : 0 });
		}
	}
	if (every < 2) return {};
	// the copy that a statement over fixed steps belongs to
	std::vector<int_t> copy_of(statements.size(), -1);
	for (size_t i = 0; i < statements.size(); ++i) {
		if (statements[i].always) continue;
		for (tref v : io_vars(statements[i].body)) {
			const int_t copy = get_io_time_point<node>(v) % every;
			if (copy_of[i] >= 0 && copy_of[i] != copy) return {};
			copy_of[i] = copy;
		}
	}
	auto on_copy = [&](const statement& x, int_t copy) {
		subtree_map<node, tref> m;
		for (tref c : tau::get(x.body).select_top(
			is<node, tau::constraint>))
				m[c] = tau::trim(constraint_on_copy<node>(c,
					int64_t{ copy } + x.latest, every));
		for (tref v : io_vars(x.body)) {
			const size_t type = find_ba_type<node>(v);
			const std::string& name = get_var_name<node>(v);
			const bool in = is_input_stream<node>(v);
			if (is_io_initial<node>(v)) {
				const int_t at = get_io_time_point<node>(v) / every;
				m[v] = tau::trim(in
					? tau::build_in_var_at_n(name, at, type)
					: tau::build_out_var_at_n(name, at, type));
				continue;
			}
			const int_t back = (get_io_var_shift<node>(v) - x.latest)
				/ every;
			const tref read = back == 0 ? (in
				? tau::build_in_var_at_t(build_var_name<node>(name), type)
				: tau::build_out_var_at_t(build_var_name<node>(name),
					type)) : (in
				? tau::build_in_var_at_t_minus(name,
					static_cast<size_t>(back), type)
				: tau::build_out_var_at_t_minus(name,
					static_cast<size_t>(back), type));
			m[v] = tau::trim(read);
		}
		tref body = m.empty() ? x.body
			: rewriter::replace<node>(x.body, m);
		// the start of the body, where the conjunct would start earlier
		if (x.from) body = tau::build_wff_or(constraint_on_copy<node>(
			tau::trim(tau::build_wff_ctn_lt(tau::get(tau::ctnvar, "t"),
				tau::get_num(static_cast<uint64_t>(x.from)))),
			int64_t{ copy } + x.latest, every), body);
		return x.always ? tau::build_wff_always(body) : body;
	};
	// Copies differ in their time constraints and fixed steps only: what
	// a constraint says of copy after copy changes where its numeral stands,
	// and the copies in between are the same.
	std::set<int_t> kinds{ 0 };
	auto changes_at = [&](int64_t step) {
		for (int64_t i = -1; i <= 2; ++i) kinds.insert(static_cast<int_t>(
			((step + i) % every + every) % every));
	};
	for (size_t i = 0; i < statements.size(); ++i) {
		const auto& x = statements[i];
		if (copy_of[i] >= 0) changes_at(copy_of[i]);
		if (x.from) changes_at(int64_t{ x.from } - x.latest);
		for (tref c : tau::get(x.body).select_top(is<node, tau::constraint>))
			changes_at(numeral_of_time<node>(c) - x.latest);
	}
	trefs copies;
	subtree_set<node> seen;
	for (int_t copy : kinds) {
		poll_limits();
		trefs of;
		for (size_t i = 0; i < statements.size(); ++i)
			if (statements[i].always || copy_of[i] < 0
				|| copy_of[i] == copy)
				of.push_back(on_copy(statements[i], copy));
		const tref whole = tau::build_wff_and(of);
		if (seen.insert(whole).second) copies.push_back(whole);
	}
	LOG_DEBUG << "Steps " << every << " apart alone read each other: "
		<< copies.size() << " kinds of copies";
	return copies;
}

// Whether @p fm reads a stream of points of a dense order. The data game tells
// apart every order its points can stand in, and points that no comparison
// joins stand in all of them: their number grows faster than exponentially.
template <NodeType node>
bool reads_ordered_points(tref fm) {
	using tau = tree<node>;
	return tau::get(fm).find_top([](tref n) {
		return is_child<node, tau::io_var>(n)
			&& pack_type_is_non_aba_omcat<node>(tau::get(n).get_ba_type());
	}) != nullptr;
}

/** @internal @copydoc ltl_played_parts @endinternal */
template <NodeType node>
trefs ltl_played_parts(tref fm) {
	using tau = tree<node>;
	auto writes = [](tref part) {
		return std::ranges::any_of(tau::get(part).select_top(
			is_child<node, tau::io_var>), [](tref v) {
				return !tau::get(v).is_input_variable(); });
	};
	trefs games, rest;
	for (tref part : ltl_output_groups<node>(fm))
		((realizability_has_game_operators<node>(part)
				|| reads_ordered_points<node>(part)) && writes(part)
			? games : rest).push_back(part);
	if (games.size() < 2) return {};
	use_hooks_guard<node> hooks_off(false);
	for (tref part : rest)
		games.front() = tau::build_wff_and(games.front(), part);
	return games;
}

/** @internal @copydoc ltl_parts_first @endinternal */
template <NodeType node>
bool ltl_parts_first(tref fm) {
	using tau = tree<node>;
	if (ltl_compositional_param || reads_ordered_points<node>(fm)) return true;
	std::set<std::string> positions;
	for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>))
		positions.insert(tau::get(v).to_str());
	return positions.size() > ltl_split_verdict_above;
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__LTL_ABA_COMPOSITIONAL_TMPL_H__
