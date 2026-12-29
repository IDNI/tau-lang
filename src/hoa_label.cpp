// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The larger functions of hoa_label.h, compiled once.

#include "hoa_label.h"
#include "product_walk.h"

namespace idni::tau_lang::hoa_label {

std::optional<expr> read(std::string_view text) {
	using namespace detail;
	expr e;
	std::vector<char> ops;      // pending '!', '&', '|' and '('
	// A completed operand ends at the last node. Only a binary operator
	// needs to remember a left operand while its right one is read.
	std::vector<size_t> left;
	auto finish = [&](char next) {
		while (!ops.empty() && ops.back() != '(') {
			// Negations bind first. '&' binds tighter than '|', both group left.
			const char op = ops.back();
			if (op == '|' && next == '&') break;
			ops.pop_back();
			const size_t last = e.nodes.size() - 1;
			if (op == '!') e.nodes.push_back({ kind::neg, 0, last });
			else {
				e.nodes.push_back({ op == '&' ? kind::conj : kind::disj,
					0, left.back(), last });
				left.pop_back();
			}
		}
	};
	bool operand = true; // an operand is expected next
	size_t i = 0;
	while (i < text.size()) {
		const char c = text[i++];
		if (blank(c)) continue;
		if (operand) {
			if (c == '!' || c == '(') { ops.push_back(c); continue; }
			if (c == 't' || c == 'f')
				e.nodes.push_back({ c == 't' ? kind::tt : kind::ff });
			else if (digit(c)) {
				size_t b = i - 1, ap = static_cast<size_t>(c - '0');
				while (i < text.size() && digit(text[i]))
					ap = ap * 10 + static_cast<size_t>(text[i++] - '0');
				if (i - b > max_index_digits) return std::nullopt;
				e.nodes.push_back({ kind::ap, ap });
			} else return std::nullopt;
			operand = false;
			continue;
		}
		if (c == '&' || c == '|') {
			finish(c);
			left.push_back(e.nodes.size() - 1);
			ops.push_back(c);
			operand = true;
		} else if (c == ')') {
			finish(c);
			if (ops.empty()) return std::nullopt;
			ops.pop_back();
		} else return std::nullopt;
	}
	if (e.nodes.empty() && ops.empty()) {
		e.nodes.push_back({ kind::tt });
		return e;
	}
	if (operand) return std::nullopt;
	finish(')');
	if (!ops.empty()) return std::nullopt;
	return e;
}

size_t ap_bound(const expr& e) {
	size_t b = 0;
	for (const node& n : e.nodes)
		if (n.k == kind::ap) b = std::max(b, n.ap + 1);
	return b;
}

namespace {

/// A node of a label under an even number of negations, or an odd one.
struct signed_node { size_t node; bool pos; };

/// The cube for_each_product() is reading.
struct label_product {
	const expr& e;
	const cube_test& found;
	cube held = {};
	/// The APs of `held` in the order they joined it, each with the number of
	/// choices that brought it.
	std::vector<std::pair<size_t, size_t>> joined = {};

	product_step read(signed_node at, size_t& by, signed_node& first,
		signed_node& second)
	{
		const node* n = &e.nodes[at.node];
		for (; n->k == kind::neg; n = &e.nodes[at.node])
			at = { n->lhs, !at.pos };
		if (n->k == kind::conj || n->k == kind::disj) {
			first = { n->lhs, at.pos }, second = { n->rhs, at.pos };
			return (n->k == kind::conj) == at.pos
				? product_step::both : product_step::either;
		}
		if (n->k != kind::ap) return (n->k == kind::tt) == at.pos
			? product_step::taken : product_step::refused;
		const auto [it, fresh] = held.try_emplace(n->ap, at.pos);
		if (fresh) {
			joined.emplace_back(n->ap, by);
			return product_step::taken;
		}
		if (it->second == at.pos) return product_step::taken;
		by = std::max(by, std::ranges::find(joined, n->ap,
			&std::pair<size_t, size_t>::first)->second);
		return product_step::refused;
	}
	size_t size() const { return joined.size(); }
	void keep(size_t n) {
		for (; joined.size() > n; joined.pop_back())
			held.erase(joined.back().first);
	}
	bool whole() { return found(held); }
};

} // namespace

bool for_each_cube(const expr& e, const cube_test& whole) {
	label_product product{ e, whole };
	return for_each_product(signed_node{ e.nodes.size() - 1, true }, product);
}

std::optional<std::vector<std::vector<sop_lit>>> sum_of_products(
	const expr& e)
{
	std::vector<std::vector<sop_lit>> out;
	auto literal = [&](size_t i, std::vector<sop_lit>& p) {
		const node* n = &e.nodes[i];
		bool pos = true;
		if (n->k == kind::neg) pos = false, n = &e.nodes[n->lhs];
		if (n->k != kind::tt && n->k != kind::ff && n->k != kind::ap)
			return false;
		p.push_back({ n->k, n->ap, pos });
		return true;
	};
	std::vector<size_t> todo{ e.nodes.size() - 1 }, products;
	while (!todo.empty()) {
		size_t i = todo.back();
		todo.pop_back();
		if (e.nodes[i].k == kind::disj)
			todo.push_back(e.nodes[i].rhs), todo.push_back(e.nodes[i].lhs);
		else products.push_back(i);
	}
	for (size_t i : products) {
		std::vector<sop_lit> p;
		std::vector<size_t> lits{ i };
		while (!lits.empty()) {
			size_t k = lits.back();
			lits.pop_back();
			if (e.nodes[k].k == kind::conj)
				lits.push_back(e.nodes[k].rhs),
				lits.push_back(e.nodes[k].lhs);
			else if (!literal(k, p)) return std::nullopt;
		}
		out.push_back(std::move(p));
	}
	return out;
}

} // namespace idni::tau_lang::hoa_label
