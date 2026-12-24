// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

namespace idni::tau_lang {

/** @internal @copydoc reads_current_step @endinternal */
template <NodeType node>
bool reads_current_step(tref fm) {
	using tau = tree<node>;
	return depends_on_step<node>(fm)
		|| tau::get(fm).find_top(is<node, tau::constraint>) != nullptr;
}

/** @internal @copydoc replace_at_current_step @endinternal */
template <NodeType node>
tref replace_at_current_step(tref fm, tref what, tref with) {
	using tau = tree<node>;
	// The key first: it is one atom, and only for one that reads at the
	// current step do the operators of the formula matter.
	if (!reads_current_step<node>(what)
		|| !tau::get(fm).find_top(is_temporal_quantifier<node>))
		return rewriter::replace<node>(fm, what, with);
	// replace_if does not enter a subtree whose root fails the predicate.
	auto at_this_step = [](tref n) {
		return !is_temporal_quantifier<node>(n);
	};
	return rewriter::replace_if<node>(fm, what, with, at_this_step);
}

} // namespace idni::tau_lang
