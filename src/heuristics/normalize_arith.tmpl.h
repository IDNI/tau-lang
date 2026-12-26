// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__HEURISTICS__NORMALIZE_ARITH_TMPL_H__
#define __IDNI__TAU__HEURISTICS__NORMALIZE_ARITH_TMPL_H__

#include <algorithm>
#include <cstdint>
#include <deque>
#include <iterator>
#include <limits>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "normalize_arith.h" // Only for IDE resolution, not really needed.

namespace idni::tau_lang {

// Declared here as well: this header may be read ahead of the normal-form
// headers that define it.
template <NodeType node> tref fuse_constants(tref fm);

namespace normalize_arith_detail {

using monomial = arith_monomial;
using summand = arith_summand;
using form = arith_form;
using signed_form = arith_signed_form;

template <NodeType node>
bool monomial_less(const monomial& a, const monomial& b) {
	return std::ranges::lexicographical_compare(a, b, subtree_less<node>{});
}

/// @p f times @p k; a summand whose coefficient vanishes drops.
inline form scaled(const form& f, const modular_word& k) {
	form r(f.constant * k);
	for (const summand& s : f.terms)
		if (modular_word c = s.c * k; !c.is_zero())
			r.terms.push_back({ s.m, std::move(c) });
	return r;
}

/// The complement bridge: `f'` is `-f - 1`.
inline form complement(const form& f) {
	const modular_word one(f.constant.width(), 1);
	form r = scaled(f, -one);
	r.constant = r.constant - one;
	return r;
}

/// A value to try for an atom: a polynomial in y modulo y^16 + y^5 + y^3 + y + 1,
/// its coefficients words, that of 1 first. Modulo 2 these are a field of 2^16
/// elements. With words alone a product of many sums is nearly always 0 in `bv[8]`,
/// since half of all words are even; here it seldom is.
using trial_value = std::vector<modular_word>;

inline trial_value trial_product(const trial_value& a, const trial_value& b) {
	const size_t n = a.size();
	trial_value r(2 * n - 1, modular_word(a[0].width()));
	for (size_t i = 0; i < n; ++i) for (size_t j = 0; j < n; ++j)
		r[i + j] = r[i + j] + a[i] * b[j];
	for (size_t i = r.size(); i-- > n;)
		for (size_t power : { 0u, 1u, 3u, 5u })
			r[i - n + power] = r[i - n + power] - r[i];
	r.resize(n, r[0]);
	return r;
}

/// The value of @p f where the atom `a` has the value @p value_of(a).
inline trial_value trial_of(const form& f, const auto& value_of) {
	const modular_word zero(f.constant.width());
	auto number = [&zero](const modular_word& c) {
		trial_value v(16, zero);
		v[0] = c;
		return v;
	};
	trial_value sum = number(f.constant);
	for (const summand& s : f.terms) {
		poll_limits();
		trial_value product = number(s.c);
		for (tref a : s.m) product = trial_product(product, value_of(a));
		for (size_t i = 0; i < sum.size(); ++i) sum[i] = sum[i] + product[i];
	}
	return sum;
}

/// @p f where the first factor @p atom of each monomial is multiplied out, @p sum
/// being its form.
template <NodeType node>
form multiplied_out(const form& f, tref atom, const form& sum) {
	form r(f.constant);
	for (const summand& s : f.terms) {
		poll_limits();
		const auto at = std::ranges::find_if(s.m, [atom](tref a) {
			return tree<node>::subtree_equals(a, atom); });
		if (at == s.m.end()) {
			r.terms.push_back(s);
			continue;
		}
		monomial rest(s.m.begin(), at);
		rest.insert(rest.end(), std::next(at), s.m.end());
		for (const summand& t : sum.terms) {
			monomial m;
			m.reserve(rest.size() + t.m.size());
			std::ranges::merge(rest, t.m, std::back_inserter(m),
				subtree_less<node>{});
			r.terms.push_back({ std::move(m), s.c * t.c });
		}
		const modular_word c = s.c * sum.constant;
		if (rest.empty()) r.constant = r.constant + c;
		else r.terms.push_back({ std::move(rest), c });
	}
	const signed_form parts[] = { { &r, false } };
	return arith_form_sum<node>(parts);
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

/// The term @p t of width 1 with every arithmetic operator as the Boolean one
/// it is on {0, 1}, the zero-divisor values included. A node of another type
/// is not entered.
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
		if (op.is(tau::bf_mul) || op.is(tau::bf_min))
			return build_bf_and<node>(op.first(), op.second());
		if (op.is(tau::bf_max))
			return build_bf_or<node>(op.first(), op.second());
		if (op.is(tau::bf_shl) || op.is(tau::bf_shr) || op.is(tau::bf_mod))
			return build_bf_and<node>(op.first(),
				build_bf_neg<node>(op.second()));
		if (op.is(tau::bf_div))
			return build_bf_or<node>(op.first(),
				build_bf_neg<node>(op.second()));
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
	/// The sums of any type met as factors of a product, each with its form. One
	/// that is an atom of another's form stands before it.
	std::vector<std::pair<tref, const form*>> sums;
	/// The forms of children read as constants or atoms, not as nodes of
	/// the form's own type; a deque keeps references to them stable.
	std::deque<form> loose;
	std::unordered_map<size_t, size_t> widths;

	explicit pass(const SimplifyBoolean& s) : simplify_boolean(s) {}

	size_t width_of(size_t type) {
		if (type == 0) return 0;
		auto [it, fresh] = widths.try_emplace(type, 0);
		if (fresh) it->second = pack_type_has_arith_ops<node>(type)
			? pack_modular_width<node>(type) : 0;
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
					return record(scaled(
						child_form(op.first(), type),
						one.shl(*k)));
				}
			break;
		default: break;
		}
		// An atom over its spelled arguments; the hooks may fold an
		// arithmetic operator on constants, so the rebuilt node is read back,
		// and a meet, join or ring sum of constants alone is fused.
		const tref op_out = is_arith_form_operator<node>(nt)
			? rebuilt(op.get()) : out(op.get());
		const tref a = op_out == op.get() ? tau::trim_right_sibling(n)
			: tau::get(x.value, op_out);
		if (!is_arith_boolean_operator<node>(nt))
			return record(read(a, type));
		if (is_constant_operation(tau::get(a)))
			if (const tref f = fuse_constants<node>(a); f != a)
				return record(read(f, type));
		booleans.emplace(n, a);
	}

	/// Whether @p x is a `&`, `|` or `^` whose arguments are all typed BA
	/// constants.
	static bool is_constant_operation(const tau& x) {
		const tau& op = x[0];
		if (!op.is(tau::bf_and) && !op.is(tau::bf_or) && !op.is(tau::bf_xor))
			return false;
		auto constant = [](const tau& c) {
			return c.child_is(tau::ba_constant) && c[0].get_ba_type() > 0;
		};
		return constant(op[0]) && constant(op[1]);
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
		if (a.terms.empty()) return scaled(b, a.constant);
		if (b.terms.empty()) return scaled(a, b.constant);
		const modular_word one(width_of(type), 1);
		auto factor = [&](const form& f, tref c) {
			if (f.terms.size() == 1 && f.constant.is_zero())
				return f.terms[0];
			sums.emplace_back(out(c), &f);
			return summand{ { sums.back().first }, one };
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

	/// The value of @p f, a form of this pass, when it is the same for all values
	/// of the atoms that are no sums, as that of `(a + 1) * b - a * b - b`: the
	/// constant left when every product of sums is multiplied out.
	std::optional<modular_word> constant_value(const form& f) const {
		if (f.terms.empty()) return f.constant;
		if (sums.empty() || !has_one_value_at_points(f)) return std::nullopt;
		form r = f;
		for (const auto& entry : sums | std::views::reverse) {
			const tref atom = entry.first;
			auto has_it = [atom](const summand& s) {
				return std::ranges::any_of(s.m, [atom](tref a) {
					return tau::subtree_equals(a, atom); });
			};
			while (std::ranges::any_of(r.terms, has_it))
				r = multiplied_out<node>(r, atom, *entry.second);
		}
		if (!r.terms.empty()) return std::nullopt;
		return r.constant;
	}

	/// Whether @p f has one value at two points, the same ones in every run. If
	/// not, it is no constant, and multiplying it out, which can take long, is
	/// spared: `(a1 + b1) * ... * (a40 + b40) = 5` would be 2^40 summands.
	bool has_one_value_at_points(const form& f) const {
		const size_t width = f.constant.width();
		uint64_t state = 0;
		auto word = [&state, width] {
			// splitmix64
			uint64_t z = (state += 0x9e3779b97f4a7c15ull);
			z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
			z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
			return modular_word(width, z ^ (z >> 31));
		};
		auto value = [&] {
			subtree_unordered_map<node, trial_value> values;
			auto value_of = [&](tref a) -> const trial_value& {
				trial_value& v = values[a];
				while (v.size() < 16) v.push_back(word());
				return v;
			};
			for (const auto& [atom, sum] : sums)
				if (sum->constant.width() == width) values.insert_or_assign(
					atom, trial_of(*sum, value_of));
			return trial_of(f, value_of);
		};
		const trial_value first = value();
		return first == value();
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

	tref spell(info& i) {
		if (i.spelled == nullptr) {
			i.spelled = arith_form_term<node>(i.f, i.type);
			spelled_forms.emplace(i.spelled, &i.f);
		}
		return i.spelled;
	}
};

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
	const size_t type = x.get_ba_type();
	const size_t width = pack_modular_width<node>(type);
	if (width == 0) return t;
	return memo(t, [&]() -> tref {
		if (!pack_type_has_arith_ops<node>(type)) return simplify_boolean(t);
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
	DBG(assert(type && pack_modular_width<node>(type) >= 2
		&& pack_type_has_arith_ops<node>(type));)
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
	if (width < 2 || !pack_type_has_arith_ops<node>(type))
		return { lone(l), lone(r), std::nullopt };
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
	if (const auto c = p.constant_value(d))
		return { nullptr, nullptr, c->is_zero() };
	const modular_word one(width, 1);
	if (const auto s = std::ranges::find_if(d.terms,
		[](const summand& m) { return !m.c.is_half(); });
		s != d.terms.end() && !s->c.le_half()) d = scaled(d, -one);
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

#endif // __IDNI__TAU__HEURISTICS__NORMALIZE_ARITH_TMPL_H__
