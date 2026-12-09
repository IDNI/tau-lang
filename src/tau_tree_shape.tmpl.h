// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include <shared_mutex>
#include <unordered_set>

#include "tau_tree.h"

namespace idni::tau_lang {

template <NodeType node>
tree_census tree<node>::census() {
	std::shared_lock lock(bintree<node>::mutex());
	tree_census c;
	std::unordered_set<tref> under;
	for (const auto& [n, _] : bintree<node>::M()) {
		++c.nodes;
		const size_t nt = n->value.nt;
		if (nt != wff && nt != bf) continue;
		if (nt == wff) ++c.wff;
		else ++c.bf;
		if (n->l) under.insert(n->l);
	}
	c.under_wrapper = under.size();
	return c;
}

} // namespace idni::tau_lang
