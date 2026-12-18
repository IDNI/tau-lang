// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef IDNI_TAU_BV_GUARDED_ORDER_H
#define IDNI_TAU_BV_GUARDED_ORDER_H

#include "boolean_algebras/bv/bv_ba.h"
#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace idni::tau_lang::bv_guarded_detail {

// A nonempty past is an exclusive upper bound. The empty string
// represents the end of the domain, including for 4096-bit inputs.
struct interval {
	std::string first, past;
	bool contains(std::string_view x) const {
		return first <= x && (past.empty() || x < past);
	}
	bool restrict_to(size_t mask, const std::string& c) {
		using bv_case_split_detail::succ;
		if (mask == 4) {
			auto next = succ(c);
			if (!next) return false;
			if (first < *next) first = std::move(*next);
		}
		if ((mask == 2 || mask == 6) && first < c) first = c;
		if (mask == 1 || mask == 2 || mask == 3) {
			auto end = mask == 1 ? c : succ(c).value_or("");
			if (!end.empty() && (past.empty() || end < past)) past = std::move(end);
		}
		return contains(first);
	}
};

// Every directed cycle of weak orders forces a single common value.
// A strict edge inside that component rules out a solution.
struct vertex {
	interval range;
	std::set<std::string_view> excluded;
	std::vector<vertex*> next;
	std::vector<std::pair<vertex*, bool>> incoming;
	size_t cursor = 0, component = 0;
	bool seen = false;

	void precedes(vertex& y, bool strict) {
		next.push_back(&y);
		y.incoming.emplace_back(this, strict);
	}
};

using graph = std::map<size_t, vertex>;

// First pass of Kosaraju's algorithm. A long dependency path must not
// consume the C++ call stack.
inline std::vector<vertex*> finish_order(graph& g) {
	std::vector<vertex*> stack, finished;
	for (auto& [_, root] : g) {
		if (root.seen) continue;
		root.seen = true;
		stack.push_back(&root);
		while (!stack.empty()) {
			auto x = stack.back();
			if (x->cursor == x->next.size()) {
				finished.push_back(x);
				stack.pop_back();
			} else {
				auto child = x->next[x->cursor++];
				if (child->seen) continue;
				child->seen = true;
				stack.push_back(child);
			}
		}
	}
	return finished;
}

// Consume a fresh graph once. In reverse finish order every external
// predecessor has already received its least possible value.
inline bool least_values(graph& g) {
	auto order = finish_order(g);
	std::vector<vertex*> members;
	std::set<std::string_view> excluded;
	size_t component = 0;
	for (auto it = order.rbegin(); it != order.rend(); ++it) {
		auto root = *it;
		if (root->component) continue;
		root->component = ++component;
		members.assign(1, root);
		excluded.clear();
		auto low = root->range.first;
		for (size_t j = 0; j < members.size(); ++j) {
			auto x = members[j];
			low = std::max(low, x->range.first);
			excluded.insert(x->excluded.begin(), x->excluded.end());
			for (auto [p, strict] : x->incoming) {
				if (!p->component) {
					p->component = component;
					members.push_back(p);
				}
				if (p->component == component) {
					if (strict) return false;
					continue;
				}
				low = std::max(low, p->range.first);
				if (strict && low == p->range.first) {
					auto next = bv_case_split_detail::succ(low);
					if (!next) return false;
					low = std::move(*next);
				}
			}
		}
		while (excluded.contains(low)) {
			auto next = bv_case_split_detail::succ(low);
			if (!next) return false;
			low = std::move(*next);
		}
		for (auto x : members) {
			if (!x->range.contains(low)) return false;
			x->range.first = low;
		}
	}
	return true;
}

} // namespace idni::tau_lang::bv_guarded_detail

#endif
