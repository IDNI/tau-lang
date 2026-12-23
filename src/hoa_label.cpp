// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The larger functions of hoa_label.h, compiled once.

#include "hoa_label.h"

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

namespace detail {

bool normalise_cube(cube& c) {
	std::sort(c.begin(), c.end(), [](const lit& a, const lit& b) {
		return a.ap != b.ap ? a.ap < b.ap : (int)a.pos < (int)b.pos;
	});
	cube out;
	for (const auto& l : c) {
		if (!out.empty() && out.back().ap == l.ap) {
			if (out.back().pos != l.pos) return false;  // p & !p
			continue;                                   // duplicate
		}
		out.push_back(l);
	}
	c.swap(out);
	return true;
}

dnf dnf_and(const dnf& a, const dnf& b) {
	dnf r;
	for (const auto& ca : a)
		for (const auto& cb : b) {
			poll_limits();
			cube m = ca;
			m.insert(m.end(), cb.begin(), cb.end());
			if (normalise_cube(m)) r.push_back(std::move(m));
		}
	return r;
}

dnf dnf_not(const dnf& a) {
	dnf r{ cube{} };
	for (const auto& c : a) {
		if (c.empty()) return dnf{};   // ¬true
		dnf d;
		for (const auto& l : c) d.push_back(cube{ lit{ l.ap, !l.pos } });
		r = dnf_and(r, d);
	}
	return r;
}

} // namespace detail


dnf to_dnf(const expr& e) {
	using namespace detail;
	// Every node is the operand of one node at most (read() builds a tree),
	// so an operand's DNF is freed once its parent has used it: only the
	// DNFs still waiting for their parent are alive, not those of all nodes.
	return fold<dnf>(e, [&](const node& n, std::vector<dnf>& v) -> dnf {
		switch (n.k) {
		case kind::tt:   return dnf{ cube{} };
		case kind::ff:   return dnf{};
		case kind::ap:   return dnf{ cube{ lit{ n.ap, true } } };
		case kind::neg: {
			dnf r = dnf_not(v[n.lhs]);
			release(v[n.lhs]);
			return r;
		}
		case kind::conj: {
			dnf r = dnf_and(v[n.lhs], v[n.rhs]);
			release(v[n.lhs]), release(v[n.rhs]);
			return r;
		}
		case kind::disj:
			return dnf_or(std::move(v[n.lhs]), std::move(v[n.rhs]));
		}
		return dnf{};
	});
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
