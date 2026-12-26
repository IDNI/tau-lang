// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file isolate.tmpl.h
 * @brief Template implementations for isolate.h. isolate.h says what the
 * reading means; the comments here say how it is built.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__ELIMINATE__ISOLATE_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__ELIMINATE__ISOLATE_TMPL_H__
#include "isolate.h"

#include <algorithm>
#include <map>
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
/// shape. An atom a form reads keyed is Boolean (`is_arith_boolean_operator`)
/// or, spelled by `simplify_term`, a complement.
template <NodeType node>
tref boolean_key(tref a, size_t type) {
	using tau = tree<node>;
	if (term_handle<node>::is_bdd_backed(a)) return a;
	const tau& op = tau::get(a)[0];
	if (!is_arith_boolean_operator<node>(op.get_type())
		&& !op.is(tau::bf_neg)) return nullptr;
	return term_of<node>(tau::get(tau::wff, tau::get(tau::bf_eq, a,
		tau::_0(type))), regime::backed);
}

/// The conjunct @p m with each leaf of the sides of its equations passed
/// through `fuse_constants` (§7), the BDD rebuilt over the fused leaves as
/// `spell_arithmetic_leaves` rebuilds it; @p m itself when no leaf changes.
template <NodeType node>
tref fuse_leaves(tref m) {
	using tau = tree<node>;
	using bdd = tau_term_bdd<node>;
	using th = term_handle<node>;
	auto side = [](tref s, size_t type) {
		const typename bdd::ref b = terms_detail::bdd_of<node>(s);
		auto fuse = [](tref leaf) { return fuse_constants<node>(leaf); };
		const typename bdd::ref f = bdd::map_leaves(b, fuse);
		if (f == b) return s;
		return th::convert_to_tau_node_or_term(th(f), type);
	};
	auto f = [&side](tref n) -> tref {
		const tau& t = tau::get(n);
		if (!t.is(tau::wff) || !t.child_is(tau::bf_eq)) return n;
		const size_t type = find_ba_type<node>(n);
		const tref l = tau::trim_right_sibling(t[0].first());
		const tref r = tau::trim_right_sibling(t[0].second());
		const tref l2 = side(l, type), r2 = side(r, type);
		if (l2 == l && r2 == r) return n;
		return build_bf_eq<node>(l2, r2);
	};
	return pre_order<node>(m).apply_unique(f, while_is_formula<node>);
}

} // namespace isolate_detail

template <NodeType node>
arith_reading<node>::arith_reading(tref c, const block& X) {
	using tau = tree<node>;
	using namespace isolate_detail;
	fv = fv_intersect<node>(c, X);
	if (fv.empty()) return;
	std::ranges::sort(fv, subtree_less<node>{});
	const block& xs = fv;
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
	if (width < 2 || !pack_type_has_arith_ops<node>(type)) {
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

	// Each variable of the block met in an atom, at its monomial. A stored
	// BDD among the atoms is a whole side, so `side` is a Boolean side.
	enum class role : unsigned char { alone, slot, side, other };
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
				const bool side = term_handle<node>::is_bdd_backed(a);
				for (tref v : met) {
					const bool hidden = key && std::ranges::binary_search(
						leaf_fv<node>(key), v, subtree_less<node>{});
					const role how = !key || hidden || m.size() != 1
						? role::other : side ? role::side : role::slot;
					hits.push_back({ v, s, i, how, hidden, key });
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
	// One occurrence per variable and form: a lone hit is read by its role;
	// two hits in one form are unreadable, but for the two sides of one
	// equation, both Boolean sides.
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
			else if (i->how == role::side)
				o.kind = occurrence_kind::boolean_side, o.key = i->key;
			else if (i->how == role::alone && (kind == literal::equation
				|| form(i->side).terms[i->index].c.valuation() == 0))
					o.kind = kind == literal::equation
						? occurrence_kind::ring_linear
						: occurrence_kind::affine;
		} else if (std::distance(i, j) == 2 && i->how == role::side
			&& std::next(i)->how == role::side)
		{
			o.kind = occurrence_kind::boolean_side;
			o.key = i->key, o.second_key = std::next(i)->key;
		}
		if (o.kind != occurrence_kind::unreadable) o.index = i->index;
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

// --- ISOLATE_ARITHMETIC ------------------------------------------------------------

namespace isolate_detail {

/// The CANDIDATES the atom @p a makes of the sorted block @p xs, each handed
/// to `hit(v, order)`, `order` set in an order atom; false once `hit` said
/// stop. Cached sets alone: an order atom's free variables, an equation
/// side's leaf variables, the variables under its arithmetic.
template <NodeType node, typename Hit>
bool atom_candidates(tref a, const block& xs, const Hit& hit) {
	using tau = tree<node>;
	auto each = [&](const trefs& vars, bool order) {
		for (tref v : vars)
			if (std::ranges::binary_search(xs, v, subtree_less<node>{})
				&& !hit(v, order)) return false;
		return true;
	};
	if (is_order_atom<node>(a)) return each(get_free_vars<node>(a), true);
	if (!is_child<node>(a, tau::bf_eq)) return true;
	const tau& t = tau::get(a)[0];
	return each(leaf_fv<node>(tau::trim_right_sibling(t.first())), false)
		&& each(leaf_fv<node>(tau::trim_right_sibling(t.second())), false);
}

/// `atom_candidates` over every atom of the conjunct @p c: a literal's, a
/// negative tree's (`atoms`), and any other conjunct's reached through ∧ ∨ ¬
/// and its binders, its terms never entered.
template <NodeType node, typename Hit>
bool visit_candidates(tref c, const block& xs, const Hit& hit) {
	if (is_literal<node>(c))
		return atom_candidates<node>(atom_of<node>(c), xs, hit);
	if (is_negative_tree<node>(c)) {
		for (tref a : atoms<node>(c))
			if (!atom_candidates<node>(a, xs, hit)) return false;
		return true;
	}
	bool go = true;
	auto check = [&](tref m) {
		return !is_atomic_fm<node>(m)
			|| (go = atom_candidates<node>(m, xs, hit));
	};
	auto up = [](tref) {};
	pre_order<node>(c).search_unique(check, is_formula_skeleton<node>, up);
	return go;
}

/// Does @p c make a variable of the sorted block @p xs a CANDIDATE?
template <NodeType node>
bool has_candidate(tref c, const block& xs) {
	return !visit_candidates<node>(c, xs, [](tref, bool) { return false; });
}

/// One conjunct of a part with its reading; `c` is nullptr once dropped.
template <NodeType node>
struct read_conjunct {
	tref c;
	/// A literal's sides; nullptr for any other conjunct.
	std::array<tref, 2> sides{};
	bool order = false;
	arith_reading<node> r;
	/// Its CANDIDATES, and those of them in an order atom, sorted.
	trefs cand, ordered;

	read_conjunct(tref m, const block& xs) : c(m), r(m, xs) {
		using tau = tree<node>;
		visit_candidates<node>(m, xs, [this](tref v, bool o) {
			cand.push_back(v);
			if (o) ordered.push_back(v);
			return true;
		});
		for (trefs* s : { &cand, &ordered }) {
			std::ranges::sort(*s, subtree_less<node>{});
			s->erase(std::unique(s->begin(), s->end(),
				tau::subtree_equals), s->end());
		}
		if (!is_literal<node>(m)) return;
		const tref a = atom_of<node>(m);
		order = is_order_atom<node>(a);
		sides = { tau::trim_right_sibling(tau::get(a)[0].first()),
			tau::trim_right_sibling(tau::get(a)[0].second()) };
	}
};

/// A bound of `FM_BOUNDS`: `term < x` or `¬(x < term)` when `lower`,
/// `x < term` or `¬(term < x)` otherwise; `strict` for `<` unnegated.
struct fm_bound {
	tref term;
	bool lower;
	bool strict;
};

/// The moves `ISOLATE_PART` may make: ALL, or the SAFE ones, which bring in
/// no new multiplier and no mask.
enum class move_set : unsigned char { all, safe };

/// What the stored occurrences say of one variable of a part.
struct var_facts {
	bool candidate = false;
	/// The variable is in an order atom, a tree's or a unit's included.
	bool in_order = false;
	/// No occurrence is unread or unreadable.
	bool read = true;
	/// Every occurrence read and ring-linear, `least` the least valuation.
	bool ring_linear = true;
	size_t least = SIZE_MAX;
	bool re_check = true;
	bool count = true;
	bool fm = true;
	/// Every occurrence a slot or a Boolean side.
	bool boolean_only = true;
	/// SOLVE's equation: a ring-linear one of least valuation, first in
	/// content order; its conjunct, occurrence and valuation.
	std::optional<size_t> equation;
	occurrence equation_at{};
	size_t valuation = SIZE_MAX;
	/// RE_CHECK's one affine form or slot: its conjunct and occurrence.
	std::optional<size_t> held;
	occurrence held_at{};
};

/// `ISOLATE_PART` over the conjuncts of one part.
template <NodeType node>
class part_isolation {
public:
	part_isolation(const trefs& conjuncts, const block& Xp, move_set moves);
	/// The part's formula when a move fired, else nothing.
	std::optional<tref> run();
	/// An unsafe move fired: one SAFE skips, a SOLVE its guard would refuse
	/// included.
	bool unsafe() const { return unsafe_fired; }
	/// §7 the transaction's test, after `run`: every conjunct holding a
	/// variable still in the block is PURE RELATIVE TO it, a binder unit
	/// read as the router's split reads it and holding no CANDIDATE.
	bool fully_pure();

private:
	using bdd = tau_term_bdd<node>;
	using bref = typename bdd::ref;
	struct variable {
		/// The conjuncts holding it; dropped ones until its next scan.
		std::vector<size_t> holders;
		var_facts facts;
		bool in_X = true, tried = false, dirty = true;
	};

	size_t index(tref x) const {
		return static_cast<size_t>(std::ranges::lower_bound(xs, x,
			subtree_less<node>{}) - xs.begin());
	}
	/// The constant @p c of the type, built once per part.
	tref constant(const modular_word& c);
	/// `M_k`, the `k` low bits.
	tref low(size_t k) { return constant(one.shl(k) - one); }
	/// The variable @p x as a term of the type.
	tref term_of_var(tref x) const {
		return tree<node>::get_typed(tree<node>::bf, x, type);
	}
	/// The term of the BDD @p r of the type, stored when it branches.
	tref term_of_bdd(bref r) const {
		return term_handle<node>::convert_to_tau_node_or_term(
			term_handle<node>(r), type);
	}
	/// `k·q`: under an arithmetic operator a term is plain, so a Boolean
	/// side among @p q's atoms is spelled plainly.
	arith_form scaled(const form_rest& q, const modular_word& k) const;
	/// `t` and `R` of the ring-linear `a·x + q` of @p o in @p e, `v(a) > 0`:
	/// the lone-term spellings of `q` and of `−u⁻¹·(t ≫ v)`, `a = 2ᵛ·u`.
	std::pair<tref, tref> quotient(const read_conjunct<node>& e,
		const occurrence& o);
	/// The bound @p o is in @p e, if it is one.
	std::optional<fm_bound> bound_of(const read_conjunct<node>& e,
		const occurrence& o);
	const var_facts& facts(size_t i);
	std::optional<size_t> pivot();
	void push(tref m);
	void add(tref m);
	void drop(size_t k);
	/// The conjunct @p k rewritten into @p m.
	void replace(size_t k, tref m);
	/// The conjuncts @p hs rewritten at once into `image_of(h)`, for a
	/// substitution: an image is a conjunct already there only beside others
	/// that are rewritten, never beside one that still waits for its own.
	void replace_all(const std::vector<size_t>& hs,
		const std::function<tref(size_t)>& image_of);
	/// `x ← 0` in the conjunct @p k, whose form cancels @p x.
	void cancel(size_t k, tref x);
	void count(size_t i);
	void fm(size_t i);
	/// `ISOLATE_VARIABLE`; the pivot passed RE_CHECK.
	void isolate_variable(size_t i);
	void rename(size_t i);
	void rename_affine(size_t i, size_t k, const occurrence& o);
	void rename_slot(size_t i, tref s, bool in_order);
	/// §7 the guard on SOLVE: does @p g, the conjunct @p k its pin, admit
	/// the rewrite of every atom mentioning the variable @p i in its holders
	/// that are binder units, or with @p units false in its other holders?
	bool admitted(size_t i, size_t k, const width_guard<node>& g, bool units);
	/// SOLVE with `v = 0` on the equation @p o in the conjunct @p k; false,
	/// nothing touched, when the guard on SOLVE refuses it.
	bool solve(size_t i, size_t k, const occurrence& o);
	/// SOLVE with `v > 0`: the mask; false as for `solve`.
	bool solve_mask(size_t i, size_t k, const occurrence& o, size_t v);
	/// CONVERT every ring-linear disequation of the variable @p i whose
	/// valuation is below @p below.
	void convert(size_t i, size_t below);
	/// CONVERT's disequation for @p o in the conjunct @p k.
	tref converted(size_t k, const occurrence& o);

	block xs;  ///< the part's variables in content order
	move_set moves;
	size_t type, width;
	modular_word one, top;
	std::map<modular_word, tref> constants;
	std::vector<read_conjunct<node>> cs;
	std::vector<variable> vs;
	size_t live = 0;
	bool unsat = false, moved = false, unsafe_fired = false;
	/// The live conjuncts, filled when a move first builds one: a built
	/// atom already present is not read twice.
	std::optional<subtree_unordered_set<node>> present;
};

template <NodeType node>
part_isolation<node>::part_isolation(const trefs& conjuncts, const block& Xp,
	move_set moves) : xs(Xp), moves(moves),
	type(tree<node>::get(Xp.front()).get_ba_type()),
	width(pack_modular_width<node>(type)), one(width, 1), top(-one),
	vs(Xp.size())
{
	using tau = tree<node>;
	std::ranges::sort(xs, subtree_less<node>{});
	cs.reserve(conjuncts.size());
	for (tref m : conjuncts) {
		m = fuse_leaves<node>(tau::trim_right_sibling(m));
		if (tau::get(m).equals_T()) continue;
		// `run` hands back the part only after a move, so `F` counts as one.
		if (tau::get(m).equals_F()) {
			unsat = moved = true;
			return;
		}
		push(m);
	}
}

template <NodeType node>
tref part_isolation<node>::constant(const modular_word& c) {
	auto [it, fresh] = constants.try_emplace(c, nullptr);
	if (fresh) it->second = pack_modular_constant<node>(type, c.to_bits());
	return it->second;
}

template <NodeType node>
arith_form part_isolation<node>::scaled(const form_rest& q,
	const modular_word& k) const
{
	using th = term_handle<node>;
	arith_form r(q.constant() * k);
	for (size_t j = 0; j < q.size(); ++j) {
		modular_word c = q[j].c * k;
		if (c.is_zero()) continue;
		arith_monomial m = q[j].m;
		for (tref& a : m) if (th::is_bdd_backed(a))
			a = th::convert_to_handle(a).to_tau_term(type);
		r.terms.push_back({ std::move(m), std::move(c) });
	}
	return r;
}

template <NodeType node>
std::pair<tref, tref> part_isolation<node>::quotient(
	const read_conjunct<node>& e, const occurrence& o)
{
	const modular_word& a = e.r.coefficient(o);
	const size_t v = a.valuation();
	const form_rest q = e.r.rest(o);
	const tref t = arith_form_term<node>(scaled(q, one), type);
	// `a = 2ᵛ·u` fixes `u` modulo `2ⁿ⁻ᵛ` alone, all `R` is read at.
	const modular_word k = -a.shr(v).inverse();
	arith_form r{ modular_word(width) };
	if (q.size() == 0) r.constant = q.constant().shr(v) * k;
	else r.terms.push_back({ { build_bf_shr<node>(t,
		constant(modular_word(width, v))) }, k });
	return { t, arith_form_term<node>(r, type) };
}

template <NodeType node>
void part_isolation<node>::push(tref m) {
	const size_t k = cs.size();
	cs.emplace_back(m, xs);
	++live;
	for (tref v : cs.back().r.vars()) {
		variable& x = vs[index(v)];
		x.holders.push_back(k);
		x.dirty = true;
	}
}

template <NodeType node>
void part_isolation<node>::add(tref m) {
	using tau = tree<node>;
	m = fuse_leaves<node>(tau::trim_right_sibling(m));
	if (tau::get(m).equals_T()) return;
	if (tau::get(m).equals_F()) {
		unsat = true;
		return;
	}
	if (!present) {
		present.emplace();
		for (const read_conjunct<node>& e : cs) if (e.c) present->insert(e.c);
	}
	if (!present->insert(m).second) return;
	push(m);
}

template <NodeType node>
void part_isolation<node>::drop(size_t k) {
	read_conjunct<node>& e = cs[k];
	for (tref v : e.r.vars()) vs[index(v)].dirty = true;
	if (present) present->erase(e.c);
	e.c = nullptr;
	--live;
}

template <NodeType node>
void part_isolation<node>::replace(size_t k, tref m) {
	if (tree<node>::subtree_equals(m, cs[k].c)) return;
	drop(k);
	add(m);
	moved = true;
}

template <NodeType node>
void part_isolation<node>::replace_all(const std::vector<size_t>& hs,
	const std::function<tref(size_t)>& image_of)
{
	std::vector<size_t> changed;
	trefs images;
	for (size_t h : hs) {
		if (cs[h].c == nullptr) continue;
		const tref m = image_of(h);
		if (tree<node>::subtree_equals(m, cs[h].c)) continue;
		changed.push_back(h);
		images.push_back(m);
	}
	if (changed.empty()) return;
	moved = true; // before an image that is F ends it
	for (size_t h : changed) drop(h);
	for (tref m : images) {
		add(m);
		if (unsat) return;
	}
}

template <NodeType node>
void part_isolation<node>::cancel(size_t k, tref x) {
	replace(k, subst_var<node>(cs[k].c, x, constant(modular_word(width)),
		regime::backed));
}

template <NodeType node>
std::optional<fm_bound> part_isolation<node>::bound_of(
	const read_conjunct<node>& e, const occurrence& o)
{
	const modular_word& a = e.r.coefficient(o);
	const form_rest rest = e.r.rest(o);
	if (rest.size() != 0) return std::nullopt;
	if (e.order) {
		// One side is x itself.
		if (a != one || !rest.constant().is_zero()) return std::nullopt;
		const bool left = o.side == 0, neg = e.r.negated();
		return fm_bound{ e.sides[left ? 1 : 0], left == neg, !neg };
	}
	// `¬(x = 0)` and `¬(x = 2ⁿ − 1)`, the BOUNDARY spellings of `0 < x` and
	// `x < 2ⁿ − 1`.
	if (o.kind != occurrence_kind::ring_linear || !e.r.negated()
		|| (a != one && a != top)) return std::nullopt;
	const modular_word at = a == one ? -rest.constant() : rest.constant();
	if (at.is_zero()) return fm_bound{ constant(at), true, true };
	if (at != top) return std::nullopt;
	return fm_bound{ constant(top), false, true };
}

template <NodeType node>
const var_facts& part_isolation<node>::facts(size_t i) {
	using tau = tree<node>;
	using enum occurrence_kind;
	variable& v = vs[i];
	if (!v.dirty) return v.facts;
	v.dirty = false;
	std::erase_if(v.holders, [this](size_t k) { return cs[k].c == nullptr; });
	const tref x = xs[i];
	var_facts f;
	// COUNT's `Σ 2^v(aⱼ)`, which stays below 2ⁿ exactly when no addition
	// wraps.
	modular_word sum(width);
	auto same_form = [](const read_conjunct<node>& a, const occurrence& oa,
		const read_conjunct<node>& b, const occurrence& ob)
	{
		if (oa.kind != ob.kind) return false;
		if (oa.kind == slot) return tau::subtree_equals(oa.key, ob.key);
		const form_rest ra = a.r.rest(oa), rb = b.r.rest(ob);
		if (a.r.coefficient(oa) != b.r.coefficient(ob)
			|| ra.size() != rb.size() || ra.constant() != rb.constant())
				return false;
		for (size_t j = 0; j < ra.size(); ++j)
			if (ra[j].c != rb[j].c || !std::ranges::equal(ra[j].m,
				rb[j].m, tau::subtree_equals)) return false;
		return true;
	};
	auto in = [x](const trefs& s) {
		return std::ranges::binary_search(s, x, subtree_less<node>{}); };
	for (size_t k : v.holders) {
		const read_conjunct<node>& e = cs[k];
		f.candidate = f.candidate || in(e.cand);
		f.in_order = f.in_order || in(e.ordered);
		const std::span<const occurrence> os = e.r.of(x);
		if (os.size() > 1) f.fm = false;
		for (const occurrence& o : os) {
			if (o.kind != ring_linear) f.ring_linear = f.count = false;
			if (o.kind != slot && o.kind != boolean_side)
				f.boolean_only = false;
			switch (o.kind) {
			case unread:
				f.fm = f.read = false;
				break;
			case unreadable:
				f.fm = f.re_check = f.read = false;
				break;
			case boolean_side:
				f.fm = false;
				break;
			case ring_linear: {
				const size_t val = e.r.coefficient(o).valuation();
				f.least = std::min(f.least, val);
				if (f.count && !e.r.negated()) f.count = false;
				else if (f.count) {
					modular_word next = sum + one.shl(val);
					if (next < sum) f.count = false;
					else sum = std::move(next);
				}
				f.fm = f.fm && bound_of(e, o).has_value();
				if (!e.r.negated() && (!f.equation || val < f.valuation
					|| (val == f.valuation && subtree_less<node>{}(e.c,
						cs[*f.equation].c))))
					f.equation = k, f.equation_at = o, f.valuation = val;
				break;
			}
			case affine: case slot:
				if (!f.held) f.held = k, f.held_at = o;
				else if (!same_form(cs[*f.held], f.held_at, e, o))
					f.re_check = false;
				f.fm = f.fm && o.kind == affine
					&& bound_of(e, o).has_value();
				break;
			}
		}
	}
	return v.facts = f;
}

template <NodeType node>
std::optional<size_t> part_isolation<node>::pivot() {
	// The ring-linear candidates first, by least valuation; ties in content
	// order, the order of `xs`.
	std::optional<size_t> best;
	std::pair<bool, size_t> rank{};
	for (size_t i = 0; i < vs.size(); ++i) {
		if (!vs[i].in_X || vs[i].tried) continue;
		const var_facts& f = facts(i);
		if (!f.candidate) continue;
		const std::pair<bool, size_t> r{ !f.ring_linear,
			f.ring_linear ? f.least : 0 };
		if (!best || r < rank) best = i, rank = r;
	}
	return best;
}

// COUNT and FM run right after `facts` compacted the pivot's holders, and
// what they add is free of the pivot, so its holder list stays as it is.
// Every other move rewrites into conjuncts that may hold the pivot again, so
// it walks a copy of the list.

template <NodeType node>
void part_isolation<node>::count(size_t i) {
	const tref x = xs[i];
	for (size_t k : vs[i].holders) {
		if (cs[k].r.of(x).empty()) cancel(k, x);
		else drop(k);
		if (unsat) return;
	}
	vs[i].in_X = false;
	moved = true;
}

template <NodeType node>
void part_isolation<node>::fm(size_t i) {
	const tref x = xs[i];
	std::vector<fm_bound> lowers, uppers;
	for (size_t k : vs[i].holders) {
		const std::span<const occurrence> os = cs[k].r.of(x);
		if (os.empty()) {
			cancel(k, x);
			if (unsat) return;
			continue;
		}
		const fm_bound b = *bound_of(cs[k], os[0]);
		(b.lower ? lowers : uppers).push_back(b);
		drop(k);
	}
	vs[i].in_X = false;
	moved = true;
	auto emit = [this](tref a) {
		add(simplify_atom<node>(a, regime::backed));
		return !unsat;
	};
	auto lt = [](tref l, tref r) { return build_bf_lt<node>(l, r); };
	if (lowers.empty() || uppers.empty()) {
		// LONE: a non-strict bound alone is T.
		for (const fm_bound& l : lowers)
			if (l.strict && !emit(lt(l.term, constant(top)))) return;
		for (const fm_bound& u : uppers)
			if (u.strict && !emit(lt(constant(modular_word(width)),
				u.term))) return;
	} else {
		const tref one_k = constant(one);
		for (const fm_bound& l : lowers) for (const fm_bound& u : uppers) {
			// `ℓ < υ` guards the wrap of `ℓ ⊞ 1`.
			const bool ok = !l.strict && !u.strict
				? emit(build_wff_neg<node>(lt(u.term, l.term)))
				: emit(lt(l.term, u.term)) && (!l.strict || !u.strict
					|| emit(lt(build_bf_add<node>(l.term, one_k),
						u.term)));
			if (!ok) return;
		}
	}
}

template <NodeType node>
bool part_isolation<node>::admitted(size_t i, size_t k,
	const width_guard<node>& g, bool units)
{
	if (!g.arithmetic) return true;
	for (size_t h : vs[i].holders) {
		const tref c = cs[h].c;
		if (c == nullptr || h == k || is_child_quantifier<node>(c) != units)
			continue;
		if (!g.admits(atoms_mentioning<node>(c, g.x))) return false;
	}
	return true;
}

template <NodeType node>
bool part_isolation<node>::solve(size_t i, size_t k, const occurrence& o) {
	const tref x = xs[i];
	const modular_word a = cs[k].r.coefficient(o);
	const tref w = arith_form_term<node>(scaled(cs[k].r.rest(o),
		-a.inverse()), type);
	const width_guard<node> g(x, w);
	if (!admitted(i, k, g, true)) return false;
	// The ALL pass leaves the part's own atoms unguarded, so a SOLVE that
	// the SAFE pass would refuse there is an unsafe move.
	const bool safe = (a == one || a == top) && admitted(i, k, g, false);
	if (!safe && moves == move_set::safe) return false;
	if (!safe) unsafe_fired = true;
	// The one-point rule: `e`'s image is `T`.
	const std::vector<size_t> hs = vs[i].holders;
	drop(k);
	for (size_t h : hs) {
		if (cs[h].c == nullptr) continue;
		replace(h, subst_var<node>(cs[h].c, x, w, regime::backed));
		if (unsat) return true;
	}
	vs[i].in_X = false;
	moved = true;
	return true;
}

template <NodeType node>
bool part_isolation<node>::solve_mask(size_t i, size_t k, const occurrence& o,
	size_t v)
{
	using enum occurrence_kind;
	const tref x = xs[i];
	const auto [t, R] = quotient(cs[k], o);
	const tref keep = low(width - v);
	const tref mask = build_bf_or<node>(build_bf_and<node>(R, keep),
		build_bf_and<node>(term_of_var(x), constant(top - one.shl(width - v)
			+ one)));
	// Only the ALL pass runs the mask, so the part's own atoms go unguarded.
	if (!admitted(i, k, width_guard<node>(x, mask), true)) return false;
	convert(i, v);
	if (unsat) return true;
	facts(i);
	const std::vector<size_t> hs = vs[i].holders;
	drop(k);
	add(simplify_atom<node>(build_bf_eq<node>(build_bf_and<node>(t, low(v)),
		constant(modular_word(width))), regime::backed));
	if (unsat) return true;
	for (size_t h : hs) {
		if (cs[h].c == nullptr) continue;
		// A ring-linear (dis)equation of valuation at least `v` reads the
		// mask as `R`, modulo 2ⁿ, and so loses `x` whole.
		const std::span<const occurrence> os = cs[h].r.of(x);
		const bool to_r = os.size() == 1 && os[0].kind == ring_linear
			&& cs[h].r.coefficient(os[0]).valuation() >= v;
		replace(h, subst_var<node>(cs[h].c, x, to_r ? R : mask,
			regime::backed));
		if (unsat) return true;
	}
	unsafe_fired = moved = true;
	return true;
}

template <NodeType node>
tref part_isolation<node>::converted(size_t k, const occurrence& o) {
	const read_conjunct<node>& e = cs[k];
	const modular_word& a = e.r.coefficient(o);
	const size_t v = a.valuation();
	const tref x = term_of_var(o.x);
	tref eq;
	if (v == 0) eq = build_bf_eq<node>(x, arith_form_term<node>(
		scaled(e.r.rest(o), -a.inverse()), type));
	else {
		const auto [t, R] = quotient(e, o);
		eq = build_bf_eq<node>(build_bf_or<node>(
			build_bf_and<node>(t, low(v)),
			build_bf_and<node>(build_bf_xor<node>(x, R),
				low(width - v))), constant(modular_word(width)));
	}
	return simplify_atom<node>(build_wff_neg<node>(eq), regime::backed);
}

template <NodeType node>
void part_isolation<node>::convert(size_t i, size_t below) {
	using enum occurrence_kind;
	const tref x = xs[i];
	facts(i);
	const std::vector<size_t> hs = vs[i].holders;
	for (size_t h : hs) {
		const read_conjunct<node>& e = cs[h];
		if (e.c == nullptr || !e.r.negated()) continue;
		const std::span<const occurrence> os = e.r.of(x);
		if (os.size() != 1 || os[0].kind != ring_linear
			|| e.r.coefficient(os[0]).valuation() >= below) continue;
		const tref m = converted(h, os[0]);
		if (tree<node>::subtree_equals(m, e.c)) continue;
		replace(h, m);
		unsafe_fired = true;
		if (unsat) return;
	}
}

template <NodeType node>
void part_isolation<node>::rename_affine(size_t i, size_t k,
	const occurrence& o)
{
	const tref x = xs[i];
	const modular_word c = cs[k].r.coefficient(o);
	const form_rest r = cs[k].r.rest(o);
	if (c == one && r.size() == 0 && r.constant().is_zero()) return;
	// `x ← c⁻¹·(x − r)`: `x ↦ c·x ⊞ r` is a bijection of the type.
	const modular_word ci = c.inverse();
	arith_form lone{ modular_word(width) };
	lone.terms.push_back({ { term_of_var(x) }, ci });
	const arith_form rest = scaled(r, -ci);
	const arith_signed_form parts[] = { { &lone, false }, { &rest, false } };
	const tref t = arith_form_term<node>(arith_form_sum<node>(parts), type);
	replace_all(vs[i].holders, [&](size_t h) {
		return subst_var<node>(cs[h].c, x, t, regime::backed); });
	if (unsat) return;
	unsafe_fired = true;
}

template <NodeType node>
void part_isolation<node>::rename_slot(size_t i, tref s, bool in_order) {
	using tau = tree<node>;
	using th = term_handle<node>;
	const tref x = xs[i];
	const bref sb = terms_detail::bdd_of<node>(s);
	const bref s0 = bdd::bdd_cofactor(sb, x, false);
	const bref s1 = bdd::bdd_cofactor(sb, x, true);
	// `d′`, the bits where `s` does not read `x`.
	const bref nd = bdd::bdd_not(bdd::bdd_xor(s0, s1));
	// The cube is no bound, so FM could not follow.
	if (in_order && nd != bdd::F) return;
	const bref xb = bdd::from_bit(x);
	const tref xt = term_of_var(x);
	// Every Boolean term holding `x` to its image: a Boolean side to
	// `f₀ + (x + s₀)·(f₀ + f₁ + d′)`, which is exact as `s = s₀ + x·d` and
	// `f` factors through `s`; a slot, whose image that is, to `x`.
	subtree_map<node, tref> image;
	subtree_unordered_set<node> walked;
	auto atom_of_form = [&](tref n) {
		const tau& t = tau::get(n);
		if (!t.is(tau::bf) || is_arith_form_operator<node>(t[0].get_type()))
			return true;
		// Any other atom holding `x` cancels between the sides in `p`, so
		// the literal's value does not read it.
		if (free_in<node>(n, x))
			if (const tref k = boolean_key<node>(n, type);
				k && tau::subtree_equals(k, s))
					image.emplace(tau::trim_right_sibling(n), xt);
		return false;
	};
	// A literal whose form cancels `x` is equivalent with `x ← 0` and is
	// cancelled instead: its atoms need not factor through `s`.
	const std::vector<size_t> hs = vs[i].holders;
	auto cancels = [&](size_t h) { return cs[h].r.of(x).empty(); };
	for (size_t h : hs) for (tref side : cs[h].sides) {
		if (side == nullptr || cancels(h) || !free_in<node>(side, x)
			|| !walked.insert(side).second) continue;
		if (!th::is_bdd_backed(side)) {
			pre_order<node>(side).visit_unique(atom_of_form);
			continue;
		}
		const bref f = th::convert_to_handle(side).get();
		const bref f0 = bdd::bdd_cofactor(f, x, false);
		const bref f1 = bdd::bdd_cofactor(f, x, true);
		const bref df = bdd::bdd_xor(f0, f1);
		if (bdd::bdd_and(df, nd) != bdd::F) return;
		image.emplace(side, term_of_bdd(bdd::bdd_xor(f0, bdd::bdd_and(
			bdd::bdd_xor(xb, s0), bdd::bdd_xor(df, nd)))));
	}
	replace_all(hs, [&](size_t h) {
		return cancels(h) ? subst_var<node>(cs[h].c, x,
				constant(modular_word(width)), regime::backed)
			: simplify_atom<node>(rewriter::replace<node>(
				cs[h].c, image), regime::backed); });
	if (unsat) return;
	// `s` takes exactly the values of the cube `x·d′ = s₀·s₁`.
	add(simplify_atom<node>(build_bf_eq<node>(term_of_bdd(bdd::bdd_and(xb,
		nd)), term_of_bdd(bdd::bdd_and(s0, s1))), regime::backed));
	unsafe_fired = true;
}

template <NodeType node>
void part_isolation<node>::rename(size_t i) {
	using enum occurrence_kind;
	const var_facts f = facts(i);
	if (!f.read || !f.held) return;
	if (f.held_at.kind == affine) rename_affine(i, *f.held, f.held_at);
	else if (f.boolean_only) rename_slot(i, f.held_at.key, f.in_order);
}

template <NodeType node>
void part_isolation<node>::isolate_variable(size_t i) {
	const bool all = moves == move_set::all;
	if (all) rename(i);
	if (unsat) return;
	const var_facts f = facts(i);
	bool refused = false;
	if (f.equation) {
		const modular_word& a = cs[*f.equation].r.coefficient(f.equation_at);
		if (f.valuation == 0 && (all || a == one || a == top)) {
			if (solve(i, *f.equation, f.equation_at)) return;
			refused = true;
		} else if (f.valuation > 0 && all && !f.in_order)
			refused = !solve_mask(i, *f.equation, f.equation_at,
				f.valuation);
	}
	if (all && (!f.equation || refused)) convert(i, SIZE_MAX);
	if (!unsat && facts(i).fm) fm(i);
}

template <NodeType node>
std::optional<tref> part_isolation<node>::run() {
	for (;;) {
		// COUNT first, on every candidate it takes: a substitution reaching
		// its disequations could spoil the count.
		for (bool fired = true; fired && !unsat;) {
			fired = false;
			for (size_t i = 0; i < vs.size() && !unsat; ++i)
				if (vs[i].in_X && facts(i).candidate && facts(i).count)
					count(i), fired = true;
		}
		if (unsat || live == 0) break;
		const std::optional<size_t> p = pivot();
		if (!p) break;
		vs[*p].tried = true;
		if (!facts(*p).re_check) continue;
		isolate_variable(*p);
		if (unsat) break;
	}
	if (unsat) return _F<node>();
	if (!moved) return std::nullopt;
	trefs out;
	out.reserve(live);
	for (const read_conjunct<node>& e : cs) if (e.c) out.push_back(e.c);
	return simplified_and_join<node>(out);
}

template <NodeType node>
bool part_isolation<node>::fully_pure() {
	if (unsat) return true;
	block rest;
	for (size_t i = 0; i < vs.size(); ++i)
		if (vs[i].in_X) rest.push_back(xs[i]);
	auto in_rest = [this](tref v) { return vs[index(v)].in_X; };
	for (const read_conjunct<node>& e : cs) {
		if (e.c == nullptr || std::ranges::none_of(e.r.vars(), in_rest))
			continue;
		// A unit is read whole by the split, so its arithmetic must hold no
		// block variable.
		if (!is_pure_formula<node>(e.c, nullptr, &rest)
			|| (is_child_quantifier<node>(e.c)
				&& std::ranges::any_of(e.cand, in_rest))) return false;
	}
	return true;
}

/// §7 the parts `ISOLATE_ARITHMETIC` declines: no candidate of the sorted
/// block @p xs, or not every form read at one width.
template <NodeType node>
bool takes_part(const part<node>& p, const block& xs) {
	using tau = tree<node>;
	if (p.vars.empty()) return false;
	const size_t type = tau::get(p.vars.front()).get_ba_type();
	if (pack_modular_width<node>(type) < 2
		|| !pack_type_has_arith_ops<node>(type)
		|| std::ranges::any_of(p.vars, [type](tref v) {
			return tau::get(v).get_ba_type() != type; })
		|| std::ranges::none_of(p.conjuncts, [&xs](tref m) {
			return has_candidate<node>(m, xs); }))
		return false;
	return std::ranges::none_of(p.conjuncts, [](tref m) {
		return holds_anywhere<node>(m, [](tref n) {
			return tau::get(n).is(tau::bf_cast); });
	});
}

/// The conjuncts of @p p after a `renamed_alone` that takes the last free
/// variable out of them; nothing where none does.
template <NodeType node>
std::optional<trefs> closed_by_rename(const part<node>& p) {
	auto is_closed = [&p](tref m) {
		return std::ranges::all_of(get_free_vars<node>(m), [&p](tref v) {
			return std::ranges::any_of(p.vars, [v](tref x) {
				return tree<node>::subtree_equals(x, v); }); });
	};
	if (std::ranges::all_of(p.conjuncts, is_closed)) return {};
	for (tref x : p.vars)
		if (auto r = renamed_alone<node>(p.conjuncts, x, regime::backed);
			r && std::ranges::all_of(*r, is_closed)) return r;
	return {};
}

/// The conjuncts of the joined @p r.
template <NodeType node>
trefs conjuncts_of(tref r) {
	using tau = tree<node>;
	if (tau::get(r).equals_T()) return {};
	if (is_child<node>(r, tau::wff_and)) return members<node>(r);
	return { r };
}

} // namespace isolate_detail

template <NodeType node>
std::optional<isolation<node>> isolate_arithmetic(const trefs& conjuncts,
	const block& X)
{
	using namespace isolate_detail;
	block xs = X;
	std::ranges::sort(xs, subtree_less<node>{});
	if (std::ranges::none_of(conjuncts, [&xs](tref m) {
		return has_candidate<node>(m, xs); })) return std::nullopt;
	std::vector<part<node>> ps = parts<node>(conjuncts, X);
	std::vector<std::optional<tref>> rs(ps.size());
	bool moved = false;
	for (size_t i = 0; i < ps.size(); ++i) {
		if (!takes_part<node>(ps[i], xs)) continue;
		if (auto r = closed_by_rename<node>(ps[i]))
			ps[i].conjuncts = std::move(*r), moved = true;
		part_isolation<node> all(ps[i].conjuncts, ps[i].vars, move_set::all);
		rs[i] = all.run();
		// THE TRANSACTION. With no unsafe move fired, a SOLVE the SAFE
		// pass's guard would refuse included, the SAFE pass would take the
		// same steps; else it reads the part as it entered.
		if (rs[i] && all.unsafe() && !all.fully_pure())
			rs[i] = part_isolation<node>(ps[i].conjuncts, ps[i].vars,
				move_set::safe).run();
		moved = moved || rs[i].has_value();
	}
	if (!moved) return std::nullopt;
	join_builder<node, true> indep, kept;
	for (size_t i = 0; i < ps.size(); ++i) {
		if (!rs[i]) for (tref m : ps[i].conjuncts) kept.insert(m);
		else for (tref m : conjuncts_of<node>(*rs[i]))
			(fv_meets<node>(m, ps[i].vars) ? kept : indep).insert(m);
		if (indep.decided() || kept.decided())
			return isolation<node>{ _F<node>(), {}, {} };
	}
	const tref k = kept.result();
	return isolation<node>{ indep.result(), conjuncts_of<node>(k),
		fv_intersect<node>(k, X) };
}

template <NodeType node>
std::optional<trefs> renamed_alone(const trefs& fms, tref x, regime rg) {
	using tau = tree<node>;
	x = tau::trim_right_sibling(x);
	const size_t type = tau::get(x).get_ba_type();
	// The one form, and the place of `x` in it.
	const arith_form* form = nullptr;
	size_t at = 0;
	trefs open;
	for (tref fm : fms) {
		// `r` must not come below a binder of one of its variables
		if (tau::get(fm).find_top(is_logical_or_functional_quant<node>))
			return {};
		for (tref s : tau::get(fm).select_top(is<node, tau::bf>))
			open.push_back(s);
	}
	subtree_unordered_set<node> seen;
	while (!open.empty()) {
		const tref s = tau::trim_right_sibling(open.back());
		open.pop_back();
		if (!free_in<node>(s, x) || !seen.insert(s).second) continue;
		const arith_form* f = term_handle<node>::is_bdd_backed(s)
			|| tau::get(s).get_ba_type() != type
				? nullptr : arith_form_of<node>(s);
		if (!f) return {};
		// `x` is a summand of `f` or stands below the operators in it.
		trefs in;
		size_t own = f->terms.size();
		for (size_t i = 0; i < f->terms.size(); ++i)
			for (tref a : f->terms[i].m) {
				if (!free_in<node>(a, x)) continue;
				const tau& op = tau::get(a)[0];
				if (op.is(tau::variable)) {
					if (f->terms[i].m.size() != 1
						|| f->terms[i].c.valuation() != 0) return {};
					own = i;
				} else for (tref n : op.get_children()) in.push_back(n);
			}
		open.insert(open.end(), in.begin(), in.end());
		if (own == f->terms.size()) continue;
		if (!in.empty()) return {};
		if (!form) form = f, at = own;
		const arith_signed_form both[] = { { form, false }, { f, true } };
		if (const arith_form d = arith_form_sum<node>(both);
			!d.terms.empty() || !d.constant.is_zero()) return {};
	}
	if (!form || (form->terms.size() == 1 && form->constant.is_zero()
		&& form->terms[at].c == modular_word(form->constant.width(), 1)))
			return {};
	// `c⁻¹·x − c⁻¹·r`
	const modular_word k = form->terms[at].c.inverse();
	arith_form t(-(form->constant * k));
	for (size_t i = 0; i < form->terms.size(); ++i)
		t.terms.push_back({ form->terms[i].m,
			i == at ? k : -(form->terms[i].c * k) });
	const tref by = arith_form_term<node>(t, type);
	trefs r;
	for (tref fm : fms) r.push_back(subst_var<node>(fm, x, by, rg));
	return r;
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__ELIMINATE__ISOLATE_TMPL_H__
