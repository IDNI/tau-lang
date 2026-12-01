// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

namespace idni::tau_lang {

/** @internal @copydoc reads_current_step @endinternal */
template <NodeType node>
bool reads_current_step(tref fm) {
	using tau = tree<node>;
	return tau::get(fm).find_top([](tref n) {
		const tau& t = tau::get(n);
		return t.is(tau::constraint)
			|| (t.is(tau::offset) && !t[0].is_integer());
	}) != nullptr;
}

/** @internal @copydoc replace_at_current_step(tref, const subtree_map<node, tref>&) @endinternal */
template <NodeType node>
tref replace_at_current_step(tref fm, const subtree_map<node, tref>& changes) {
	using tau = tree<node>;
	subtree_map<node, tref> anywhere;
	for (const auto& [key, value] : changes)
		if (!reads_current_step<node>(key)) anywhere.emplace(key, value);
	if (anywhere.size() == changes.size()
		|| !tau::get(fm).find_top(is_temporal_quantifier<node>))
		return rewriter::replace<node>(fm, changes);
	// Every key outside the temporal operators, then the keys that read no
	// relative step below them as well.
	auto outside_temporal = [](tref n) {
		return !is_temporal_quantifier<node>(n);
	};
	fm = rewriter::replace_if<node>(fm, changes, outside_temporal);
	return anywhere.empty() ? fm : rewriter::replace<node>(fm, anywhere);
}

/** @internal @copydoc replace_at_current_step(tref, tref, tref) @endinternal */
template <NodeType node>
tref replace_at_current_step(tref fm, tref what, tref with) {
	using tau = tree<node>;
	if (!reads_current_step<node>(what)
		|| !tau::get(fm).find_top(is_temporal_quantifier<node>))
		return rewriter::replace<node>(fm, what, with);
	auto outside_temporal = [](tref n) {
		return !is_temporal_quantifier<node>(n);
	};
	return rewriter::replace_if<node>(fm, what, with, outside_temporal);
}

} // namespace idni::tau_lang
