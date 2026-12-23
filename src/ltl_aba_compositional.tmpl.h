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
