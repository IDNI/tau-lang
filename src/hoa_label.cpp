// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The larger functions of hoa_label.h, compiled once.

#include "hoa_label.h"
#include "product_walk.h"

namespace idni::tau_lang::hoa_label {

std::optional<expr> read(std::string_view text) {
	using namespace detail;
	expr e;
	std::vector<char> ops;      // pending '!', '&', '|' and '('
	std::vector<size_t> vals;   // nodes not yet an operand of another
	auto apply = [&](char op) {
		node n;
		n.rhs = vals.back();
		if (op == '!') {
			n.k = kind::neg, n.lhs = n.rhs, n.rhs = 0;
			vals.back() = e.nodes.size();
		} else {
			vals.pop_back();
			n.k = op == '&' ? kind::conj : kind::disj;
			n.lhs = vals.back();
			vals.back() = e.nodes.size();
		}
		e.nodes.push_back(n);
	};
	// an operand is complete: the negations in front of it bind first
	auto operand_done = [&] {
		while (!ops.empty() && ops.back() == '!') apply('!'), ops.pop_back();
	};
	auto leaf = [&](node n) {
		vals.push_back(e.nodes.size());
		e.nodes.push_back(n);
		operand_done();
	};
	bool operand = true; // an operand is expected next
	size_t i = 0;
	while (i < text.size()) {
		char c = text[i];
		if (blank(c)) { ++i; continue; }
		if (operand) {
			if (c == 't' || c == 'f') {
				leaf({ c == 't' ? kind::tt : kind::ff, 0, 0, 0 });
				++i, operand = false;
			} else if (digit(c)) {
				size_t b = i, ap = 0;
				while (i < text.size() && digit(text[i]))
					ap = ap * 10 + static_cast<size_t>(text[i++] - '0');
				if (i - b > max_index_digits) return std::nullopt;
				leaf({ kind::ap, ap, 0, 0 });
				operand = false;
			} else if (c == '!' || c == '(') ops.push_back(c), ++i;
			else return std::nullopt;
			continue;
		}
		if (c == '&' || c == '|') {
			// '&' binds tighter than '|'; both group to the left
			while (!ops.empty() && (ops.back() == '&'
				|| (c == '|' && ops.back() == '|')))
					apply(ops.back()), ops.pop_back();
			ops.push_back(c), ++i, operand = true;
		} else if (c == ')') {
			while (!ops.empty() && ops.back() != '(')
				apply(ops.back()), ops.pop_back();
			if (ops.empty()) return std::nullopt;
			ops.pop_back(), ++i;
			operand_done();
		} else return std::nullopt;
	}
	if (e.nodes.empty() && ops.empty()) {
		e.nodes.push_back({ kind::tt, 0, 0, 0 });
		return e;
	}
	if (operand) return std::nullopt;
	while (!ops.empty()) {
		if (ops.back() == '(') return std::nullopt;
		apply(ops.back()), ops.pop_back();
	}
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
	const cube_test& dead;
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
			if (!dead || !dead(held)) return product_step::taken;
			by = SIZE_MAX;
			return product_step::refused;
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

bool for_each_cube(const expr& e, const cube_test& whole, const cube_test& dead)
{
	label_product product{ e, whole, dead };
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
