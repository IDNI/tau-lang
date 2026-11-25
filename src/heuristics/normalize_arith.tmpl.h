// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include <algorithm>
#include <cstdint>
#include <deque>
#include <iterator>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "normalize_arith.h" // Only for IDE resolution, not really needed.

namespace idni::tau_lang {

inline arith_form arith_form_scaled(const arith_form& f,
	const modular_word& k)
{
	arith_form r(f.constant * k);
	for (const arith_summand& s : f.terms)
		if (modular_word c = s.c * k; !c.is_zero())
			r.terms.push_back({ s.m, std::move(c) });
	return r;
}

namespace normalize_arith_detail {

using monomial = arith_monomial;
using summand = arith_summand;
using form = arith_form;
using signed_form = arith_signed_form;

template <NodeType node>
bool monomial_less(const monomial& a, const monomial& b) {
	return std::ranges::lexicographical_compare(a, b, subtree_less<node>{});
}

/// The complement bridge: `f'` is `-f - 1`.
inline form complement(const form& f) {
	const modular_word one(f.constant.width(), 1);
	form r = arith_form_scaled(f, -one);
	r.constant = r.constant - one;
	return r;
}

/// The form of one summand alone.
inline form of_summand(summand s) {
	form r(modular_word(s.c.width()));
	r.terms.push_back(std::move(s));
	return r;
}

/// The value of a constant form as a shift amount, saturated; nullopt when
/// the form has a monomial.
inline std::optional<size_t> shift_amount(const form& k) {
	if (!k.terms.empty()) return std::nullopt;
	const std::string bits = k.constant.to_bits();
	const size_t first = bits.find('1');
	if (first == std::string::npos) return 0;
	if (bits.size() - first > 64) return std::numeric_limits<size_t>::max();
	uint64_t w = 0;
	bits_to_words(std::string_view(bits).substr(first), std::span(&w, 1));
	return w > std::numeric_limits<size_t>::max()
		? std::numeric_limits<size_t>::max() : size_t(w);
}

/// The term @p t of width 1 with `+` and `-` as `^` and `*` as `&`, which
/// they are modulo 2. A node of another type is not entered.
template <NodeType node>
tref width_1_boolean(tref t) {
	using tau = tree<node>;
	const size_t type = tau::get(t).get_ba_type();
	auto own = [type](const tau& x) {
		return x.is(tau::bf) && x.get_ba_type() == type; };
	auto enter = [&own](tref n) {
		const tau& x = tau::get(n);
		return !x.is(tau::bf) || own(x);
	};
	auto up = [&own](tref n) -> tref {
		const tau& x = tau::get(n);
		if (!own(x)) return n;
		const tau& op = x[0];
		if (op.is(tau::bf_add) || op.is(tau::bf_sub))
			return build_bf_xor<node>(op.first(), op.second());
		if (op.is(tau::bf_mul))
			return build_bf_and<node>(op.first(), op.second());
		return n;
	};
	return pre_order<node>(t).apply_unique_pure(identity, enter, up);
}

/// One NORMALIZE_ARITH pass over one term.
template <NodeType node, typename SimplifyBoolean>
struct pass {
	using tau = tree<node>;

	/// An arithmetic node met by the pass: its form, of its type, and its
	/// lone-term spelling once asked for.
	struct info {
		form f;
		size_t type;
		tref spelled = nullptr;
	};

	const SimplifyBoolean& simplify_boolean;
	/// Every node of an arithmetic type of width at least 2 met so far,
	/// but for a sum not yet asked for and a Boolean term not yet asked for
	/// as an atom.
	subtree_unordered_map<node, info> forms;
	/// Every Boolean term met so far, rebuilt over its arguments, a Boolean
	/// one unkeyed: only a term asked for outside a Boolean term is keyed.
	subtree_unordered_map<node, tref> booleans;
	/// Every other node met so far whose spelling differs from it.
	subtree_unordered_map<node, tref> changed;
	/// The spellings built so far, read back as their forms when a rebuilt
	/// atom comes out as one of them.
	subtree_unordered_map<node, const form*> spelled_forms;
	/// The forms of children read as constants or atoms, not as nodes of
	/// the form's own type; a deque keeps references to them stable.
	std::deque<form> loose;
	std::unordered_map<size_t, size_t> widths;

	explicit pass(const SimplifyBoolean& s) : simplify_boolean(s) {}

	size_t width_of(size_t type) {
		if (type == 0) return 0;
		auto [it, fresh] = widths.try_emplace(type, 0);
		if (fresh) it->second = pack_modular_width<node>(type);
		return it->second;
	}

	void read_tree(tref t) {
		auto visit = [this](tref n) { return enter(n); };
		auto up = [this](tref n) { finish(n); };
		pre_order<node>(t).visit_unique(visit, all, up);
	}

	tref run(tref t) {
		read_tree(t);
		return out(t);
	}

	/// AF(@p t) of @p type, its atoms spelled.
	form& form_of(tref t, size_t type) {
		read_tree(t);
		return child_form(t, type);
	}

	/// Whether to descend into @p n. A leaf of an arithmetic type and a
	/// term of another type are finished here.
	bool enter(tref n) {
		const tau& x = tau::get(n);
		if (!x.is(tau::bf)) return true;
		const size_t type = x.get_ba_type();
		const size_t w = width_of(type);
		if (w == 0) return false;
		if (w == 1) {
			changed.emplace(n, simplify_boolean(width_1_boolean<node>(
				tau::trim_right_sibling(n))));
			return false;
		}
		// A node a tree read earlier in this pass already holds.
		if (forms.contains(n) || booleans.contains(n)) return false;
		const tau& op = x[0];
		if (op.is(tau::variable) || op.is_ba_constant()
			|| op.is(tau::bf_t) || op.is(tau::bf_f))
		{
			forms.emplace(n, info{ read(n, type), type });
			return false;
		}
		return true;
	}

	void finish(tref n) {
		const tau& x = tau::get(n);
		if (!x.is(tau::bf)) {
			if (is_arith_form_operator<node>(x.get_type())) return;
			if (const tref r = rebuilt(n); r != n) changed.emplace(n, r);
			return;
		}
		const size_t type = x.get_ba_type();
		const tau& op = x[0];
		const size_t nt = op.get_type();
		auto record = [&](form f) {
			forms.emplace(n, info{ std::move(f), type });
		};
		switch (nt) {
		// Read with its whole chain once its form is asked for (find_info).
		case tau::bf_add: case tau::bf_sub: return;
		case tau::bf_mul:
			return record(product(op.first(), op.second(), type));
		case tau::bf_neg:
			return record(complement(child_form(op.first(), type)));
		case tau::bf_shl:
			if (const info* i = find_info(op.second()))
				if (const auto k = shift_amount(i->f)) {
					const modular_word one(width_of(type), 1);
					return record(arith_form_scaled(
						child_form(op.first(), type),
						one.shl(*k)));
				}
			break;
		default: break;
		}
		// An atom over its spelled arguments; the hooks may fold the
		// rebuilt node, so it is read back.
		const tref op_out = is_arith_form_operator<node>(nt)
			? rebuilt(op.get()) : out(op.get());
		const tref a = op_out == op.get() ? tau::trim_right_sibling(n)
			: tau::get(x.value, op_out);
		if (is_arith_boolean_operator<node>(nt)) booleans.emplace(n, a);
		else record(read(a, type));
	}

	static bool is_sum(const tau& x) {
		return x.is(tau::bf)
			&& (x[0].is(tau::bf_add) || x[0].is(tau::bf_sub));
	}

	/// The info of the arithmetic node @p c, a sum or a Boolean term keyed
	/// on this first request; nullptr for a node of no arithmetic type.
	info* find_info(tref c) {
		if (const auto it = forms.find(c); it != forms.end())
			return &it->second;
		if (const tau& x = tau::get(c); is_sum(x))
			if (const size_t type = x.get_ba_type(); width_of(type) >= 2)
				return &forms.emplace(c, info{ read_sum(c, type),
					type }).first->second;
		const auto it = booleans.find(c);
		if (it == booleans.end()) return nullptr;
		const size_t type = tau::get(c).get_ba_type();
		return &forms.emplace(c, info{ read(simplify_boolean(it->second),
			type), type }).first->second;
	}

	/// AF of the sum @p n of @p type: the maximal chain of `+` and `-` of
	/// @p type below it is read at once. A chain node met twice is a summand
	/// of its own, so the chain is not read once per path through it.
	form read_sum(tref n, size_t type) {
		std::vector<signed_form> parts;
		std::vector<bool> minus;
		subtree_unordered_set<node> seen;
		auto in_chain = [&](tref c) {
			const tau& x = tau::get(c);
			return is_sum(x) && x.get_ba_type() == type
				&& !forms.contains(c) && seen.insert(c).second;
		};
		auto visit = [&](tref c, tref parent) {
			if (parent && tau::get(parent).is(tau::bf)) return true;
			bool m = false;
			if (parent) {
				const tau& p = tau::get(parent);
				m = minus.back()
					!= (p.is(tau::bf_sub) && c == p.second());
				if (!in_chain(c)) {
					parts.push_back({ &child_form(c, type), m });
					return false;
				}
			}
			minus.push_back(m);
			return true;
		};
		auto up = [&](tref c) {
			if (tau::get(c).is(tau::bf)) minus.pop_back();
		};
		pre_order<node>(n).visit(visit, all, up);
		return arith_form_sum<node>(parts);
	}

	/// AF of the product of the children @p l and @p r: a constant factor
	/// distributes, two single monomials multiply, and any other factor is
	/// an atom of the product.
	form product(tref l, tref r, size_t type) {
		const form& a = child_form(l, type);
		const form& b = child_form(r, type);
		if (a.terms.empty()) return arith_form_scaled(b, a.constant);
		if (b.terms.empty()) return arith_form_scaled(a, b.constant);
		const modular_word one(width_of(type), 1);
		auto factor = [&](const form& f, tref c) {
			return f.terms.size() == 1 && f.constant.is_zero()
				? f.terms[0] : summand{ { out(c) }, one };
		};
		const summand fa = factor(a, l), fb = factor(b, r);
		form p(modular_word(width_of(type)));
		if (modular_word c = fa.c * fb.c; !c.is_zero()) {
			monomial m;
			m.reserve(fa.m.size() + fb.m.size());
			std::ranges::merge(fa.m, fb.m, std::back_inserter(m),
				subtree_less<node>{});
			p.terms.push_back({ std::move(m), std::move(c) });
		}
		return p;
	}

	/// The form of the child @p c of a node of @p type.
	form& child_form(tref c, size_t type) {
		if (info* i = find_info(c); i && i->type == type)
			return i->f;
		return loose.emplace_back(read(out(c), type));
	}

	/// The node @p r of @p type read back: a constant, a spelling of this
	/// pass, or else an atom.
	form read(tref r, size_t type) {
		r = tau::trim_right_sibling(r);
		if (auto bits = pack_modular_bits<node>(type, r))
			return form(modular_word::from_bits(*bits));
		if (const auto it = spelled_forms.find(r);
			it != spelled_forms.end()) return *it->second;
		const size_t w = width_of(type);
		return of_summand({ { r }, modular_word(w, 1) });
	}

	/// What @p c becomes in its parent.
	tref out(tref c) {
		if (info* i = find_info(c)) return spell(*i);
		if (const auto it = changed.find(c); it != changed.end())
			return it->second;
		return c;
	}

	/// @p x over its children's spellings, a Boolean term below a Boolean
	/// operator unkeyed; @p x itself when none differs.
	tref rebuilt(tref x) {
		const tau& t = tau::get(x);
		const bool in_boolean =
			is_arith_boolean_operator<node>(t.get_type());
		trefs ch;
		bool dirty = false;
		for (tref c : t.children()) {
			const auto it = in_boolean ? booleans.find(c)
				: booleans.end();
			const tref o = it != booleans.end() ? it->second : out(c);
			if (!dirty && tau::subtree_equals(o, c)) continue;
			if (!dirty) {
				dirty = true;
				for (tref d : t.children()) {
					if (d == c) break;
					ch.push_back(d);
				}
			}
			ch.push_back(o);
		}
		return dirty ? tau::get(t.value, ch.data(), ch.size()) : x;
	}

	/// The spelling of @p i, from its form after LATTICE PAIRS; the form
	/// before stays the node's form for its parents.
	tref spell(info& i) {
		if (i.spelled == nullptr) {
			const form* f = &i.f;
			if (std::optional<form> g = unpaired(i.f, i.type))
				f = &loose.emplace_back(std::move(*g));
			i.spelled = arith_form_term<node>(*f, i.type);
			spelled_forms.emplace(i.spelled, f);
		}
		return i.spelled;
	}

	/// LATTICE PAIRS: @p f of @p type rewritten in rounds until it holds
	/// no pair; nullopt when it holds none. A round brings in forms of
	/// operands only, so the rounds end within the lattice nesting depth.
	std::optional<form> unpaired(const form& f, size_t type) {
		std::optional<form> r = pair_round(f, type);
		if (!r) return r;
		while (std::optional<form> next = pair_round(*r, type))
			r = std::move(next);
		return r;
	}

	/// One round of LATTICE PAIRS: every linear `k × max(a, b)` of @p f
	/// beside a linear `min(a, b)`, operands up to their order, becomes
	/// `k × (AF(a) + AF(b) − min(a, b))`, the min the pair's first in
	/// content order; nullopt when @p f holds no pair.
	std::optional<form> pair_round(const form& f, size_t type) {
		// A linear lattice monomial, its operands in content order.
		struct lattice { tref lo, hi; size_t i; };
		auto key_less = [](const lattice& x, const lattice& y) {
			if (x.lo != y.lo) return subtree_less<node>{}(x.lo, y.lo);
			return subtree_less<node>{}(x.hi, y.hi);
		};
		std::vector<lattice> mins, maxs;
		for (size_t i = 0; i < f.terms.size(); ++i) {
			if (f.terms[i].m.size() != 1) continue;
			const auto m = arith_lattice_of<node>(f.terms[i].m[0], type);
			if (!m) continue;
			const bool swap = subtree_less<node>{}(m->b, m->a);
			(m->is_min ? mins : maxs).push_back({ swap ? m->b : m->a,
				swap ? m->a : m->b, i });
		}
		if (mins.empty() || maxs.empty()) return std::nullopt;
		// Stable, so that of two equal keys the first in content order
		// stays first.
		std::ranges::stable_sort(mins, key_less);
		std::vector<bool> paired(f.terms.size(), false);
		std::vector<form> pairs;
		for (const lattice& x : maxs) {
			const auto it = std::ranges::lower_bound(mins, x, key_less);
			if (it == mins.end() || key_less(x, *it)) continue;
			paired[x.i] = true;
			const form ab[] = { read(x.lo, type), read(x.hi, type),
				of_summand({ f.terms[it->i].m,
					-modular_word(width_of(type), 1) }) };
			const signed_form parts[] = { { &ab[0], false },
				{ &ab[1], false }, { &ab[2], false } };
			pairs.push_back(arith_form_scaled(arith_form_sum<node>(parts),
				f.terms[x.i].c));
		}
		if (pairs.empty()) return std::nullopt;
		form rest(f.constant);
		for (size_t i = 0; i < f.terms.size(); ++i)
			if (!paired[i]) rest.terms.push_back(f.terms[i]);
		std::vector<signed_form> parts{ { &rest, false } };
		for (const form& p : pairs) parts.push_back({ &p, false });
		return arith_form_sum<node>(parts);
	}
};

/// The LATTICE EQUATIONS on `p = 0`, @p p of @p type read up to its sign;
/// an equation they make goes to @p equation, and @p operand reads the form
/// of an operand. Nullopt when none applies.
template <NodeType node>
std::optional<arith_equation> lattice_equation(const form& p, size_t type,
	const auto& equation, const auto& operand)
{
	const size_t width = p.constant.width();
	const modular_word one(width, 1), top = -one;
	auto unit = [&](const summand& s) {
		return s.m.size() == 1 && (s.c == one || s.c == top);
	};
	auto lattice = [type](const summand& s) {
		return arith_lattice_of<node>(s.m[0], type); };
	// `max(s, t) − min(s, t)` is `0` exactly when `s = t`.
	if (p.terms.size() == 2 && p.constant.is_zero() && unit(p.terms[0])
		&& p.terms[1].c == -p.terms[0].c && p.terms[1].m.size() == 1)
		if (const auto x = lattice(p.terms[0]), y = lattice(p.terms[1]);
			x && y && x->is_min != y->is_min && x->same_operands(*y))
				return equation(x->a, x->b);
	auto value = [type](tref t) -> std::optional<modular_word> {
		const auto bits = pack_modular_bits<node>(type, t);
		if (!bits) return std::nullopt;
		return modular_word::from_bits(*bits);
	};
	if (p.terms.size() == 1 && unit(p.terms[0]))
		if (const auto m = lattice(p.terms[0])) {
			tref s = m->a;
			auto c = value(m->b);
			if (!c) s = m->b, c = value(m->a);
			// `p = ±(μ − d)`; `min(s, c)` lies in `[0, c]` and is `s` below
			// `c`, `max(s, c)` lies in `[c, 2ⁿ − 1]` and is `s` above `c`.
			const modular_word d = p.terms[0].c == one ? -p.constant
				: p.constant;
			if (c && (m->is_min ? *c < d : d < *c))
				return arith_equation{ nullptr, nullptr, false };
			if (c && (m->is_min ? d < *c : *c < d)) return equation(s,
				pack_modular_constant<node>(type, d.to_bits()));
			if (c && (m->is_min ? c->is_zero() : *c == top))
				return arith_equation{ nullptr, nullptr, true };
		}
	// `p = c·μ − c·AF(s)`, `c = ±1`: `min(s, t) = s` is `s ≤ t`, and
	// `max(s, t) = s` is `t ≤ s`.
	for (size_t i = 0; i < p.terms.size(); ++i) {
		if (!unit(p.terms[i])) continue;
		const auto m = lattice(p.terms[i]);
		if (!m) continue;
		const modular_word& c = p.terms[i].c;
		for (tref s : { m->a, m->b }) {
			const form af = operand(s);
			if (af.terms.size() + 1 != p.terms.size()
				|| p.constant != -(c * af.constant)) continue;
			bool same = true;
			for (size_t j = 0, k = 0; same && j < p.terms.size(); ++j) {
				if (j == i) continue;
				const summand& r = af.terms[k++];
				same = p.terms[j].c == -(c * r.c) && std::ranges::equal(
					p.terms[j].m, r.m, tree<node>::subtree_equals);
			}
			if (!same) continue;
			const tref t = s == m->a ? m->b : m->a;
			return m->is_min ? arith_equation{ t, s, std::nullopt, true }
				: arith_equation{ s, t, std::nullopt, true };
		}
	}
	return std::nullopt;
}

} // namespace normalize_arith_detail

template <NodeType node>
bool is_arith_form_operator(size_t nt) {
	using tau = tree<node>;
	return nt == tau::bf_add || nt == tau::bf_sub || nt == tau::bf_mul
		|| nt == tau::bf_neg || nt == tau::bf_shl;
}

template <NodeType node>
bool is_arith_boolean_operator(size_t nt) {
	using tau = tree<node>;
	return nt == tau::bf_and || nt == tau::bf_or || nt == tau::bf_xor
		|| nt == tau::bf_nand || nt == tau::bf_nor || nt == tau::bf_xnor;
}

template <NodeType node>
std::optional<arith_lattice> arith_lattice_of(tref t, size_t type) {
	using tau = tree<node>;
	const tau& x = tau::get(t);
	if (!x.is(tau::bf) || x.get_ba_type() != type) return std::nullopt;
	const bool is_min = x.child_is(tau::bf_min);
	if (!is_min && !x.child_is(tau::bf_max)) return std::nullopt;
	return arith_lattice{ is_min, tau::trim_right_sibling(x[0].first()),
		tau::trim_right_sibling(x[0].second()) };
}

template <NodeType node>
tref arith_form_term(const arith_form& f, size_t type) {
	using namespace normalize_arith_detail;
	const modular_word one(f.constant.width(), 1);
	auto constant = [type](const modular_word& c) {
		const tref k = pack_modular_constant<node>(type, c.to_bits());
		DBG(assert(k != nullptr);)
		return k;
	};
	auto monomial = [&](const summand& s, const modular_word& c) {
		tref acc = c == one ? nullptr : constant(c);
		for (tref atom : s.m)
			acc = acc ? build_bf_mul<node>(acc, atom) : atom;
		return acc;
	};
	if (f.terms.empty()) return constant(f.constant);
	const modular_word minus_one = -one;
	if (f.terms.size() == 1 && f.terms[0].m.size() == 1
		&& f.terms[0].c == minus_one && f.constant == minus_one)
			return build_bf_neg<node>(f.terms[0].m[0]);
	tref acc = nullptr;
	for (const summand& s : f.terms) if (s.c.le_half()) {
		const tref m = monomial(s, s.c);
		acc = acc ? build_bf_add<node>(acc, m) : m;
	}
	const bool constant_leads = acc == nullptr;
	if (constant_leads) acc = constant(f.constant);
	for (const summand& s : f.terms) if (!s.c.le_half())
		acc = build_bf_sub<node>(acc, monomial(s, -s.c));
	if (!constant_leads && !f.constant.is_zero())
		acc = f.constant.le_half()
			? build_bf_add<node>(acc, constant(f.constant))
			: build_bf_sub<node>(acc, constant(-f.constant));
	return acc;
}

template <NodeType node>
arith_form arith_form_sum(std::span<const arith_signed_form> parts) {
	using namespace normalize_arith_detail;
	form r(modular_word(parts.front().f->constant.width()));
	size_t n = 0;
	for (const signed_form& p : parts) n += p.f->terms.size();
	r.terms.reserve(n);
	for (const auto& [f, minus] : parts) {
		r.constant = minus ? r.constant - f->constant
			: r.constant + f->constant;
		for (const summand& s : f->terms)
			r.terms.push_back({ s.m, minus ? -s.c : s.c });
	}
	std::ranges::sort(r.terms, monomial_less<node>, &summand::m);
	auto kept = r.terms.begin();
	for (auto i = r.terms.begin(); i != r.terms.end();) {
		modular_word c = i->c;
		auto j = std::next(i);
		for (; j != r.terms.end() && !monomial_less<node>(i->m, j->m); ++j)
			c = c + j->c;
		if (!c.is_zero()) {
			if (kept != i) kept->m = std::move(i->m);
			kept++->c = std::move(c);
		}
		i = j;
	}
	r.terms.erase(kept, r.terms.end());
	return r;
}

template <NodeType node, typename SimplifyBoolean, typename Memo>
tref normalize_arith(tref t, const SimplifyBoolean& simplify_boolean,
	const Memo& memo)
{
	using tau = tree<node>;
	// every node is built through the construction hooks
	DBG(assert(tau::use_hooks);)
	t = tau::trim_right_sibling(t);
	const tau& x = tau::get(t);
	if (!x.is(tau::bf) || x.get_ba_type() == 0) return t;
	const size_t width = pack_modular_width<node>(x.get_ba_type());
	if (width == 0) return t;
	return memo(t, [&]() -> tref {
		if (width == 1) return simplify_boolean(
			normalize_arith_detail::width_1_boolean<node>(t));
		return normalize_arith_detail::pass<node, SimplifyBoolean>(
			simplify_boolean).run(t);
	});
}

template <NodeType node, typename SimplifyBoolean>
arith_form normalize_arith_form(tref t,
	const SimplifyBoolean& simplify_boolean)
{
	using tau = tree<node>;
	// every node is built through the construction hooks
	DBG(assert(tau::use_hooks);)
	t = tau::trim_right_sibling(t);
	const size_t type = tau::get(t).get_ba_type();
	DBG(assert(type && pack_modular_width<node>(type) >= 2);)
	// The pass ends here, so its form is moved out rather than copied.
	normalize_arith_detail::pass<node, SimplifyBoolean> p(simplify_boolean);
	return std::move(p.form_of(t, type));
}

template <NodeType node, typename SimplifyBoolean, typename Memo>
arith_equation normalize_arith_equation(tref l, tref r,
	const SimplifyBoolean& simplify_boolean, const Memo& memo)
{
	using tau = tree<node>;
	using namespace normalize_arith_detail;
	// every node is built through the construction hooks
	DBG(assert(tau::use_hooks);)
	l = tau::trim_right_sibling(l), r = tau::trim_right_sibling(r);
	auto lone = [&](tref t) {
		return normalize_arith<node>(t, simplify_boolean, memo); };
	size_t type = tau::get(l).get_ba_type();
	if (type == 0) type = tau::get(r).get_ba_type();
	const size_t width = type ? pack_modular_width<node>(type) : 0;
	if (width < 2) return { lone(l), lone(r), std::nullopt };
	auto pinned = [](tref v, tref other) {
		return tau::get(v).child_is(tau::variable)
			&& !std::ranges::binary_search(get_free_vars<node>(other),
				tau::trim(v), subtree_less<node>{});
	};
	const bool pl = pinned(l, r), pr = pinned(r, l);
	if (pl && pr) return subtree_less<node>{}(r, l)
		? arith_equation{ r, l, std::nullopt }
		: arith_equation{ l, r, std::nullopt };
	if (pl) return { l, lone(r), std::nullopt };
	if (pr) return { r, lone(l), std::nullopt };
	pass<node, SimplifyBoolean> p(simplify_boolean);
	const form& fl = p.form_of(l, type);
	const signed_form parts[] = { { &fl, false },
		{ &p.form_of(r, type), true } };
	form d = arith_form_sum<node>(parts);
	const modular_word one(width, 1);
	if (auto e = lattice_equation<node>(d, type, [&](tref a, tref b) {
		return normalize_arith_equation<node>(a, b, simplify_boolean,
			memo); }, [&](tref o) { return p.read(o, type); })) return *e;
	if (std::optional<form> g = p.unpaired(d, type)) d = std::move(*g);
	if (d.terms.empty())
		return { nullptr, nullptr, d.constant.is_zero() };
	if (const auto s = std::ranges::find_if(d.terms,
		[](const summand& m) { return !m.c.is_half(); });
		s != d.terms.end() && !s->c.le_half()) d = arith_form_scaled(d, -one);
	size_t v = width;
	for (const summand& s : d.terms) v = std::min(v, s.c.valuation());
	if (d.constant.valuation() < v) return { nullptr, nullptr, false };
	form left{ modular_word(width) }, right{ -d.constant };
	for (summand& s : d.terms) {
		if (s.c.le_half()) left.terms.push_back(std::move(s));
		else right.terms.push_back({ std::move(s.m), -s.c });
	}
	return { arith_form_term<node>(left, type),
		arith_form_term<node>(right, type), std::nullopt };
}

} // namespace idni::tau_lang
