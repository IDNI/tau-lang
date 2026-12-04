// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

namespace idni::tau_lang {

namespace replace_at_current_step_detail {

/// What one node says about the reach of a formula that holds it.
template <NodeType node>
value_reach reach_of_node(const tree<node>& t) {
	using tau = tree<node>;
	if (t.is(tau::constraint) || t.is(tau::wff_A) || t.is(tau::wff_E))
		return value_reach::one_step;
	if (t.is(tau::offset))
		return t.has_child() && t[0].is_integer()
			? value_reach::one_path : value_reach::one_step;
	// A stream term built without an offset (the two-argument
	// build_in_var and build_out_var) names no step, so nothing says it
	// has one value at every step.
	if (t.is(tau::io_var))
		return t.child(1) ? value_reach::one_path : value_reach::one_step;
	// A reference stands for a body that is not in the formula. One whose
	// definition is known is expanded before these passes, so one that is
	// still here has none yet, and a later one may read a stream at the
	// current step: `k() := o1[t]`.
	if (t.is(tau::wff_ref) || t.is(tau::bf_ref))
		return value_reach::one_step;
	return value_reach::every_path;
}

/// reach_of_value with the reach of every subtree it walks kept in
/// @p known, so a subtree that several keys share is walked once.
template <NodeType node>
value_reach reach_of_value(tref fm,
	std::unordered_map<tref, value_reach>& known)
{
	using tau = tree<node>;
	trefs todo{ fm };
	while (!todo.empty()) {
		const tref n = todo.back();
		if (known.contains(n)) { todo.pop_back(); continue; }
		const tau& t = tau::get(n);
		value_reach reach = reach_of_node<node>(t);
		bool children_known = true;
		// Nothing below a node of the shortest reach changes it.
		if (reach != value_reach::one_step)
			for (tref c : t.children()) {
				if (auto it = known.find(c); it != known.end())
					reach = std::max(reach, it->second);
				else todo.push_back(c), children_known = false;
			}
		if (!children_known) continue;
		known.emplace(n, reach);
		todo.pop_back();
	}
	return known.at(fm);
}

/// The operators of a formula by how far from the current step they read
/// their operand. Ordered: a later enumerator reads further away.
enum class reads_elsewhere {
	nowhere, ///< not an operator that reads elsewhere
	steps,   ///< at other steps of the path: G, F, U, R, W, S, T
	paths,   ///< on other paths from the current state: A, E
	games    ///< in another game: the semantic negation
};

template <NodeType node>
reads_elsewhere reads_elsewhere_of(tref n) {
	using tau = tree<node>;
	const tau& t = tau::get(n);
	if (t.is(tau::wff_semantic_neg)) return reads_elsewhere::games;
	if (t.is(tau::wff_A) || t.is(tau::wff_E)) return reads_elsewhere::paths;
	return is_temporal_quantifier<node>(n) ? reads_elsewhere::steps
		: reads_elsewhere::nowhere;
}

/// The operator of @p fm that reads furthest away, found in one walk.
template <NodeType node>
reads_elsewhere furthest_reader(tref fm) {
	reads_elsewhere furthest = reads_elsewhere::nowhere;
	auto scan = [&furthest](tref n) {
		furthest = std::max(furthest, reads_elsewhere_of<node>(n));
		return furthest != reads_elsewhere::games;
	};
	pre_order<node>(fm).search_unique(scan);
	return furthest;
}

} // namespace replace_at_current_step_detail

/** @internal @copydoc reach_of_value @endinternal */
template <NodeType node>
value_reach reach_of_value(tref fm) {
	std::unordered_map<tref, value_reach> known;
	return replace_at_current_step_detail::reach_of_value<node>(fm, known);
}

/** @internal @copydoc reads_current_step @endinternal */
template <NodeType node>
bool reads_current_step(tref fm) {
	return reach_of_value<node>(fm) == value_reach::one_step;
}

/** @internal @copydoc replace_at_current_step(tref, const subtree_map<node, tref>&) @endinternal */
template <NodeType node>
tref replace_at_current_step(tref fm, const subtree_map<node, tref>& changes) {
	namespace impl = replace_at_current_step_detail;
	using impl::reads_elsewhere;
	// The formula first: with no operator that reads elsewhere, the common
	// case, no key is classified at all.
	if (changes.empty()) return rewriter::replace<node>(fm, changes);
	const reads_elsewhere furthest = impl::furthest_reader<node>(fm);
	if (furthest == reads_elsewhere::nowhere)
		return rewriter::replace<node>(fm, changes);
	subtree_map<node, tref> path_keys, rigid_keys;
	std::unordered_map<tref, value_reach> known;
	for (const auto& [key, value] : changes)
		switch (impl::reach_of_value<node>(key, known)) {
		case value_reach::every_path: rigid_keys.emplace(key, value); break;
		case value_reach::one_path: path_keys.emplace(key, value); break;
		case value_reach::one_step: break;
		}
	// The parts of the formula a value carries to: replace_if does not
	// enter a subtree whose root fails the predicate.
	auto at_this_step = [](tref n) {
		return !is_temporal_quantifier<node>(n);
	};
	auto on_this_path = [](tref n) {
		return impl::reads_elsewhere_of<node>(n) < reads_elsewhere::paths;
	};
	auto in_this_game = [](tref n) {
		return impl::reads_elsewhere_of<node>(n) < reads_elsewhere::games;
	};
	// Every key outside the temporal operators. The wider passes below
	// cover that part for the keys they take.
	if (path_keys.size() + rigid_keys.size() != changes.size())
		fm = rewriter::replace_if<node>(fm, changes, at_this_step);
	if (furthest == reads_elsewhere::steps) {
		// One path and one game: what holds at every step of the path
		// holds below every operator.
		path_keys.insert(rigid_keys.begin(), rigid_keys.end());
		return path_keys.empty() ? fm
			: rewriter::replace<node>(fm, path_keys);
	}
	// Below the temporal operators of this path, but not below a path
	// quantifier, where another path has its own stream values, nor below
	// a semantic negation.
	if (!path_keys.empty())
		fm = rewriter::replace_if<node>(fm, path_keys, on_this_path);
	// What reads no stream also below the path quantifiers: a variable and
	// an uninterpreted constant have one value on every path. Not below a
	// semantic negation: its operand is decided as its own game, which
	// chooses them anew.
	if (!rigid_keys.empty())
		fm = rewriter::replace_if<node>(fm, rigid_keys, in_this_game);
	return fm;
}

/** @internal @copydoc replace_at_current_step(tref, tref, tref) @endinternal */
template <NodeType node>
tref replace_at_current_step(tref fm, tref what, tref with) {
	namespace impl = replace_at_current_step_detail;
	using impl::reads_elsewhere;
	using tau = tree<node>;
	auto at_this_step = [](tref n) {
		return !is_temporal_quantifier<node>(n);
	};
	auto on_this_path = [](tref n) {
		return impl::reads_elsewhere_of<node>(n) < reads_elsewhere::paths;
	};
	auto in_this_game = [](tref n) {
		return impl::reads_elsewhere_of<node>(n) < reads_elsewhere::games;
	};
	// Whether fm holds an operator that reads further away than `within`
	// allows.
	auto leaves = [fm](const auto& within) {
		return tau::get(fm).find_top([&within](tref n) {
			return !within(n); }) != nullptr;
	};
	// The key first: it is one atom, and its reach says which operators
	// of the formula matter.
	switch (reach_of_value<node>(what)) {
	case value_reach::one_step:
		if (!leaves(at_this_step)) break;
		return rewriter::replace_if<node>(fm, what, with, at_this_step);
	case value_reach::one_path:
		if (!leaves(on_this_path)) break;
		return rewriter::replace_if<node>(fm, what, with, on_this_path);
	case value_reach::every_path:
		if (!leaves(in_this_game)) break;
		return rewriter::replace_if<node>(fm, what, with, in_this_game);
	}
	return rewriter::replace<node>(fm, what, with);
}

} // namespace idni::tau_lang
