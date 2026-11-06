// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file isolate.tmpl.h
 * @brief Template implementations for isolate.h. isolate.h says what the
 * reading means; the comments here say how it is built.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__ELIMINATE__ISOLATE_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__ELIMINATE__ISOLATE_TMPL_H__

#include <algorithm>
#include <tuple>

namespace idni::tau_lang::anti_prenexing {

namespace isolate_detail {

/// READ(@p s), a side of @p type of width @p width: the form, in @p own
/// when it is built here; nullptr when a plain side has no form.
template <NodeType node>
const arith_form* read_side(tref s, size_t type, size_t width,
	std::optional<arith_form>& own)
{
	using tau = tree<node>;
	using bdd = tau_term_bdd<node>;
	using th = term_handle<node>;
	s = tau::trim_right_sibling(s);
	const modular_word one(width, 1);
	if (th::is_bdd_backed(s)) {
		const typename bdd::ref r = th::convert_to_handle(s).get();
		DBG(assert(!bdd::leaf(r));)
		const typename bdd::ref hi = bdd::child(r, true);
		const typename bdd::ref lo = bdd::child(r, false);
		own.emplace(modular_word(width));
		if ((hi == bdd::T && lo == bdd::F) || (hi == bdd::F && lo == bdd::T)) {
			const tref v = bdd::get_var(r);
			const bool complement = hi == bdd::F;
			own->terms.push_back({ { tau::get_typed(tau::bf, v,
				tau::get(v).get_ba_type()) }, complement ? -one : one });
			if (complement) own->constant = -one;
		} else own->terms.push_back({ { s }, one });
		return &*own;
	}
	if (const auto bits = pack_modular_bits<node>(type, s))
		return &own.emplace(modular_word::from_bits(*bits));
	return arith_form_of<node>(s);
}

/// The key of the Boolean atom @p a of @p type: its BDD under the global
/// order, through `term_of` and its memo; nullptr for an atom of another
/// shape.
template <NodeType node>
tref boolean_key(tref a, size_t type) {
	using tau = tree<node>;
	if (term_handle<node>::is_bdd_backed(a)) return a;
	const tau& op = tau::get(a)[0];
	if (!op.is(tau::bf_and) && !op.is(tau::bf_or) && !op.is(tau::bf_xor)
		&& !op.is(tau::bf_neg)) return nullptr;
	return term_of<node>(tau::get(tau::wff, tau::get(tau::bf_eq, a,
		tau::_0(type))), regime::backed);
}

} // namespace isolate_detail

template <NodeType node>
arith_reading<node>::arith_reading(tref c, const block& X) {
	using tau = tree<node>;
	using namespace isolate_detail;
	block xs = fv_intersect<node>(c, X);
	if (xs.empty()) return;
	std::ranges::sort(xs, subtree_less<node>{});
	auto all_of_them = [&](occurrence_kind k) {
		for (tref x : xs) occ.push_back({ x, k });
	};
	if (!is_literal<node>(c)) {
		all_of_them(occurrence_kind::unread);
		return;
	}
	neg = is_negated_atom<node>(c);
	const tau& t = tau::get(atom_of<node>(c));
	if (t.child_is(tau::bf_eq)) kind = literal::equation;
	else if (t.child_is(tau::bf_lt)) kind = literal::order;
	auto unreadable = [&] {
		kind = literal::none;
		all_of_them(occurrence_kind::unreadable);
	};
	if (kind == literal::none) {
		unreadable();
		return;
	}
	const tref l = t[0].first(), r = t[0].second();
	size_t type = tau::get(l).get_ba_type();
	if (type == 0) type = tau::get(r).get_ba_type();
	const size_t width = type ? pack_modular_width<node>(type) : 0;
	if (width < 2) {
		unreadable();
		return;
	}
	shared = { read_side<node>(l, type, width, own[0]),
		read_side<node>(r, type, width, own[1]) };
	if (!shared[0] || !shared[1]) {
		unreadable();
		return;
	}
	if (kind == literal::equation) {
		const arith_signed_form parts[] = { { shared[0], false },
			{ shared[1], true } };
		arith_form p = arith_form_sum<node>(parts);
		own[0].emplace(std::move(p));
		own[1].reset();
		shared = {};
	}
	auto in_block = [&xs](tref v) {
		return std::ranges::binary_search(xs, v, subtree_less<node>{}); };

	// Each variable of the block met in an atom, at its monomial.
	enum class role : unsigned char { alone, slot, other };
	struct hit {
		tref x;
		unsigned char side;
		size_t index;
		role how;
		bool hidden;
		tref key;
	};
	std::vector<hit> hits;
	trefs met;
	const unsigned char sides = kind == literal::equation ? 1 : 2;
	for (unsigned char s = 0; s < sides; ++s) {
		const arith_form& f = form(s);
		for (size_t i = 0; i < f.terms.size(); ++i) {
			const arith_monomial& m = f.terms[i].m;
			for (tref a : m) {
				if (tau::get(a).child_is(tau::variable)) {
					if (const tref v = tau::trim(a); in_block(v))
						hits.push_back({ v, s, i, m.size() == 1
							? role::alone : role::other, false,
							nullptr });
					continue;
				}
				met.clear();
				for (tref v : get_free_vars<node>(a))
					if (in_block(v)) met.push_back(v);
				if (met.empty()) continue;
				const tref key = boolean_key<node>(a, type);
				for (tref v : met) {
					const bool hidden = key && std::ranges::binary_search(
						leaf_fv<node>(key), v, subtree_less<node>{});
					hits.push_back({ v, s, i, key && !hidden
						&& m.size() == 1 ? role::slot : role::other,
						hidden, key });
				}
			}
		}
	}
	auto by_place = [](const hit& a, const hit& b) {
		if (subtree_less<node>{}(a.x, b.x)) return true;
		if (subtree_less<node>{}(b.x, a.x)) return false;
		return std::tie(a.side, a.index) < std::tie(b.side, b.index);
	};
	std::ranges::sort(hits, by_place);
	// One occurrence per variable and form: a lone hit is read by its role,
	// two hits in one form are unreadable.
	for (auto i = hits.begin(); i != hits.end();) {
		auto j = std::next(i);
		bool hidden = i->hidden;
		for (; j != hits.end() && j->side == i->side
			&& tau::subtree_equals(j->x, i->x); ++j)
				hidden = hidden || j->hidden;
		occurrence o{ i->x, occurrence_kind::unreadable, i->side, hidden };
		if (j == std::next(i)) {
			if (i->how == role::slot)
				o.kind = occurrence_kind::slot, o.key = i->key;
			else if (i->how == role::alone && (kind == literal::equation
				|| form(i->side).terms[i->index].c.valuation() == 0))
					o.kind = kind == literal::equation
						? occurrence_kind::ring_linear
						: occurrence_kind::affine;
			if (o.kind != occurrence_kind::unreadable) o.index = i->index;
		}
		occ.push_back(o);
		i = j;
	}
}

template <NodeType node>
std::span<const occurrence> arith_reading<node>::of(tref x) const {
	const auto r = std::ranges::equal_range(occ, x, subtree_less<node>{},
		&occurrence::x);
	return { r.begin(), r.end() };
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__ELIMINATE__ISOLATE_TMPL_H__
