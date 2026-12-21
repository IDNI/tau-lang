// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file isolate.tmpl.h
 * @brief Template implementations for isolate.h. isolate.h says what the
 * reading means; the comments here say how it is built.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__ELIMINATE__ISOLATE_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__ELIMINATE__ISOLATE_TMPL_H__

#include <algorithm>
#include <functional>
#include <iterator>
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
			else if (i->how == role::alone)
				o.kind = kind == literal::equation
					? occurrence_kind::ring_linear
					: form(i->side).terms[i->index].c.valuation() == 0
					? occurrence_kind::affine : occurrence_kind::scaled;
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

/// Do the summands @p a and @p b, each a `form_rest` or a form's terms,
/// match one for one, the constants aside; with @p negated, `a`'s
/// coefficients those of `b` negated?
template <NodeType node, typename A, typename B>
bool same_summands(const A& a, const B& b, bool negated = false) {
	if (a.size() != b.size()) return false;
	for (size_t j = 0; j < a.size(); ++j)
		if (a[j].c != (negated ? -b[j].c : b[j].c)
			|| !std::ranges::equal(a[j].m, b[j].m,
			tree<node>::subtree_equals)) return false;
	return true;
}

/// Do @p oa in @p a and @p ob in @p b read one form, its side ignored: the
/// same slot, or the same coefficient and rest?
template <NodeType node>
bool same_form(const read_conjunct<node>& a, const occurrence& oa,
	const read_conjunct<node>& b, const occurrence& ob)
{
	if (oa.kind != ob.kind) return false;
	if (oa.kind == occurrence_kind::slot)
		return tree<node>::subtree_equals(oa.key, ob.key);
	const form_rest ra = a.r.rest(oa), rb = b.r.rest(ob);
	return a.r.coefficient(oa) == b.r.coefficient(ob)
		&& ra.constant() == rb.constant() && same_summands<node>(ra, rb);
}

/// Is the term @p s the variable @p x itself?
template <NodeType node>
bool is_bare(tref s, tref x) {
	using tau = tree<node>;
	return tau::get(s).child_is(tau::variable)
		&& tau::subtree_equals(tau::trim(s), x);
}

/// The occurrence guard of a substitution whose every key holds @p x: a term
/// key turns off the library's variable fast paths.
template <NodeType node>
auto holding(tref x) {
	return [x](tref m) {
		const tree<node>& t = tree<node>::get(m);
		return (!t.is(tree<node>::bf) && !t.is(tree<node>::wff))
			|| free_in<node>(m, x);
	};
}

/// The summand `c·x` of @p f, `c` odd, when it is the one summand holding
/// @p x: @p f is then a bijection of the type in `x`.
template <NodeType node>
std::optional<size_t> bijective_summand(const arith_form& f, tref x) {
	std::optional<size_t> at;
	for (size_t j = 0; j < f.terms.size(); ++j) {
		const arith_monomial& m = f.terms[j].m;
		if (std::ranges::none_of(m, [x](tref a) {
			return free_in<node>(a, x); })) continue;
		if (at || m.size() != 1 || !is_bare<node>(m[0], x)
			|| f.terms[j].c.valuation() != 0) return std::nullopt;
		at = j;
	}
	return at;
}

/// Is @p p an OPERAND of a range term over @p x: `x` itself, or ONE
/// BIJECTION of the type in `x`, a form `bijective_summand` reads or the
/// ring sum `x + r`, `r` free of `x`?
template <NodeType node>
bool range_operand(tref p, tref x) {
	using tau = tree<node>;
	if (is_bare<node>(p, x)) return true;
	const tau& t = tau::get(p)[0];
	if (t.is(tau::bf_xor)) {
		const tref a = tau::trim_right_sibling(t.first());
		const tref b = tau::trim_right_sibling(t.second());
		return is_bare<node>(a, x) ? !free_in<node>(b, x)
			: is_bare<node>(b, x) && !free_in<node>(a, x);
	}
	const arith_form* f = arith_form_of<node>(p);
	return f && bijective_summand<node>(*f, x).has_value();
}

/// Does the form @p f hold the variable @p x bare in a monomial?
template <NodeType node>
bool holds_bare(const arith_form& f, tref x) {
	return std::ranges::any_of(f.terms, [x](const arith_summand& s) {
		return std::ranges::any_of(s.m, [x](tref a) {
			return is_bare<node>(a, x); });
	});
}

/// How a term moves as `x` grows, for THE DIRECTION: `constant` when it is
/// free of `x`, `none` when it is not monotone by the syntactic test.
enum class trend : unsigned char { constant, increasing, decreasing, none };

/// The trend of a term growing with two terms of trends @p a and @p b, as
/// `min` and `max` do.
inline trend meet(trend a, trend b) {
	if (a == trend::constant) return b;
	if (b == trend::constant || a == b) return a;
	return trend::none;
}

inline trend reversed(trend a) {
	return a == trend::increasing ? trend::decreasing
		: a == trend::decreasing ? trend::increasing : a;
}

/// LOCAL's certificates: the plain order bounds of `x`, lower and upper,
/// and the ANCHORS the trends read so far rested on.
struct local_anchors {
	/// A plain order bound: the form of its end, its index among the plain
	/// bounds of its side, and whether it is strict.
	struct bound {
		const arith_form* end;
		size_t at;
		bool strict;
	};
	std::vector<bound> lowers, uppers;
	/// LOCAL BY RANGE's test: has the form a STATIC RANGE with `x` at its
	/// bounds' `lo` and `hi` as asked, else at the type's ends? Unset, none.
	std::function<bool(const arith_form&, bool below, bool above)> one_copy;
	/// The bound `at` of a side certified a difference, at its end as written
	/// or `after` strictness; with no `at`, LOCAL BY RANGE read the side's
	/// constant meet.
	struct anchor {
		bool below;
		std::optional<size_t> at;
		bool after = false;
	};
	std::vector<anchor> anchors;
	/// A trend rested on a monus or on LOCAL BY RANGE's sum.
	bool summed = false;
};

template <NodeType node>
trend form_trend(const arith_form& f, tref x, local_anchors& a);

/// THE DIRECTION's test on the plain term @p t in @p x, @p a as for
/// `form_trend`.
template <NodeType node>
trend term_trend(tref t, tref x, local_anchors& a) {
	using tau = tree<node>;
	t = tau::trim_right_sibling(t);
	if (!free_in<node>(t, x)) return trend::constant;
	if (is_bare<node>(t, x)) return trend::increasing;
	const tau& n = tau::get(t);
	if (!n.is(tau::bf) || term_handle<node>::is_bdd_backed(t))
		return trend::none;
	const tau& op = n[0];
	if (op.is(tau::bf_min) || op.is(tau::bf_max))
		return meet(term_trend<node>(op.first(), x, a),
			term_trend<node>(op.second(), x, a));
	if (op.is(tau::bf_shr) || op.is(tau::bf_div)) {
		const auto bits = pack_modular_bits<node>(n.get_ba_type(),
			tau::trim_right_sibling(op.second()));
		// `x / 0` takes the algebra's convention.
		if (!bits || (op.is(tau::bf_div)
			&& modular_word::from_bits(*bits).is_zero())) return trend::none;
		return term_trend<node>(op.first(), x, a);
	}
	if (!is_arith_form_operator<node>(op.get_type())) return trend::none;
	const arith_form* f = arith_form_of<node>(t);
	return f ? form_trend<node>(*f, x, a) : trend::none;
}

/// The trend of the monus `s ∸ t` the whole form @p f is; nothing when it
/// is none.
template <NodeType node>
std::optional<trend> monus_trend(const arith_form& f, tref x,
	local_anchors& a)
{
	const std::optional<form_row> r = monus_of<node>(f);
	if (!r) return std::nullopt;
	a.summed = true;
	return meet(term_trend<node>(r->a, x, a),
		reversed(term_trend<node>(r->b, x, a)));
}

/// LOCAL: the form @p f as `x − r` over the end `r` of a lower bound in
/// @p a, increasing from `r` up, or as `r − x` over an upper bound's end,
/// decreasing up to `r`, each bound that certifies it an anchor of @p a;
/// nothing otherwise.
template <NodeType node>
std::optional<trend> local_trend(const arith_form& f, tref x,
	local_anchors& a)
{
	const modular_word one(f.constant.width(), 1);
	const auto at = std::ranges::find_if(f.terms, [x](const arith_summand& s)
		{ return s.m.size() == 1 && is_bare<node>(s.m[0], x); });
	if (at == f.terms.end()) return std::nullopt;
	const bool below = at->c == one;
	if (!below && at->c != -one) return std::nullopt;
	const form_rest rest{ &f, static_cast<size_t>(at - f.terms.begin()) };
	const size_t before = a.anchors.size();
	// The rest is `−AF(r)` over a lower end, `AF(r)` over an upper one; after
	// strictness `r` is `ℓ ⊞ 1` or `υ ⊟ 1`, the rest one less either way.
	for (const local_anchors::bound& b : below ? a.lowers : a.uppers) {
		if (!same_summands<node>(rest, b.end->terms, below)) continue;
		const modular_word k = below ? -b.end->constant : b.end->constant;
		if (rest.constant() == k) a.anchors.push_back({ below, b.at });
		else if (b.strict && rest.constant() == k - one)
			a.anchors.push_back({ below, b.at, true });
	}
	if (a.anchors.size() == before) return std::nullopt;
	return below ? trend::increasing : trend::decreasing;
}

/// LOCAL BY RANGE: the form @p f as `c·T` and a rest free of `x`, `T` one
/// atom with a trend, in one copy with `x` at `[0, F]`, else between its
/// bounds, whose side @p a records; nothing otherwise.
template <NodeType node>
std::optional<trend> range_trend(const arith_form& f, tref x,
	local_anchors& a)
{
	if (!a.one_copy) return std::nullopt;
	const arith_summand* at = nullptr;
	for (const arith_summand& s : f.terms) {
		if (std::ranges::none_of(s.m, [x](tref m) {
			return free_in<node>(m, x); })) continue;
		if (at || s.m.size() != 1) return std::nullopt;
		at = &s;
	}
	// `2ⁿ⁻¹` is its own negative: a row term may read it with either sign.
	if (at->c.is_half()) return std::nullopt;
	const trend t = term_trend<node>(at->m[0], x, a);
	if (t != trend::increasing && t != trend::decreasing) return std::nullopt;
	for (const auto& [below, above] : { std::pair{ false, false },
		std::pair{ false, true }, std::pair{ true, false },
		std::pair{ true, true } })
		if (a.one_copy(f, below, above)) {
			if (below) a.anchors.push_back({ true, std::nullopt });
			if (above) a.anchors.push_back({ false, std::nullopt });
			a.summed = true;
			return at->c.le_half() ? t : reversed(t);
		}
	return std::nullopt;
}

/// THE DIRECTION's test on a term read as its form @p f: one atom, its
/// complement `−T − 1`, a monus with no rest, LOCAL's form over a
/// certificate of @p a, the complement of either, or LOCAL BY RANGE's; @p a
/// records the anchors.
template <NodeType node>
trend form_trend(const arith_form& f, tref x, local_anchors& a) {
	if (std::ranges::none_of(f.terms, [x](const arith_summand& s) {
		return std::ranges::any_of(s.m, [x](tref a) {
			return free_in<node>(a, x); }); })) return trend::constant;
	const modular_word one(f.constant.width(), 1);
	if (f.terms.size() == 1 && f.terms[0].m.size() == 1) {
		const arith_summand& s = f.terms[0];
		if (s.c == one && f.constant.is_zero())
			return term_trend<node>(s.m[0], x, a);
		if (s.c == -one && f.constant == -one)
			return reversed(term_trend<node>(s.m[0], x, a));
	}
	if (const std::optional<trend> t = monus_trend<node>(f, x, a)) return *t;
	if (const std::optional<trend> t = local_trend<node>(f, x, a)) return *t;
	arith_form c = arith_form_scaled(f, -one);
	c.constant = c.constant - one;
	if (const std::optional<trend> t = monus_trend<node>(c, x, a))
		return reversed(*t);
	if (const std::optional<trend> t = local_trend<node>(c, x, a))
		return reversed(*t);
	return range_trend<node>(f, x, a).value_or(trend::none);
}

/// THE DIRECTION of a literal in `x`: DOWN when the values of `x` it holds
/// at are closed downward, UP when closed upward.
enum class direction : unsigned char { down, up };

/// THE DIRECTION of the literal read by @p r in @p x, @p a as for
/// `form_trend`; nothing when it has none. An equation's difference `p` is
/// read up to its sign as `T = 0`.
template <NodeType node>
std::optional<direction> literal_direction(const arith_reading<node>& r,
	tref x, local_anchors& a)
{
	trend t = trend::none;
	if (r.is_order_atom()) t = meet(form_trend<node>(r.form(0), x, a),
		reversed(form_trend<node>(r.form(1), x, a)));
	else if (r.is_equation()) {
		const arith_form& p = r.form(0);
		const size_t anchors = a.anchors.size();
		const bool summed = a.summed;
		t = form_trend<node>(p, x, a);
		if (t == trend::none) {
			// `−p` rests on its own certificates.
			a.anchors.resize(anchors);
			a.summed = summed;
			t = form_trend<node>(arith_form_scaled(p,
				-modular_word(p.constant.width(), 1)), x, a);
		}
	}
	if (t != trend::increasing && t != trend::decreasing) return std::nullopt;
	return (t == trend::increasing) != r.negated() ? direction::down
		: direction::up;
}

/// THE PAIR TEST of an atom built from the literals @p a and @p b: @p a
/// with @p x replaced by the term @p t of @p b's variables.
template <NodeType node>
bool merge_admitted(tref a, tref b, tref x, tref t) {
	return width_admitted(std::max(get_free_vars<node>(a).size(),
		get_free_vars<node>(b).size()), detail::rewritten_width<node>(a, x, t));
}

/// `u·m + e ≤ 2ⁿ − 1` over the integers.
inline bool fits_word(const modular_word& u, const modular_word& m,
	const modular_word& e)
{
	const std::optional<modular_word> p = u.mul_exact(m);
	return p && !(*p + e < *p);
}

/// `a·b`, `SIZE_MAX` where it would overflow.
inline size_t saturating_product(size_t a, size_t b) {
	return a && b > SIZE_MAX / a ? SIZE_MAX : a * b;
}

/// §7 THE ARCS of one variable, read once for WINDOW FM, ANCHORED ENDS
/// and TEST POINTS: each arc `b·x ⊟ s ≤ d` as its start, length and `b`,
/// its literals, the guards, the holders that are no arc holder, and for
/// THE PAIR TEST each arc's widest literal and the variables of its literals
/// but the variable.
struct arc_reading {
	std::vector<std::pair<arith_form, arith_form>> arc;
	/// Each arc's literals: the one its start is read from, then a merged
	/// pair's other one, `SIZE_MAX` for an arc of one literal.
	std::vector<std::array<size_t, 2>> literals;
	/// The holders that are no arc holder, in content order.
	std::vector<size_t> others;
	/// A merged pair of non-constant length: its arc and the arcs of its two
	/// ends alone, in content order. ANCHORED ENDS alone reads them.
	struct split_pair {
		size_t arc;
		std::array<std::pair<arith_form, arith_form>, 2> ends;
	};
	/// The split pairs, by arc.
	std::vector<split_pair> split;
	/// Each arc's `b`.
	std::vector<modular_word> coefficient;
	trefs guards;
	std::vector<size_t> wide;
	std::vector<trefs> vars;
	/// An arc read from a disequation.
	bool diseq = false;
	/// An arc with `b ≠ 1`: TEST POINTS declines it.
	bool non_unit = false;

	/// THE PAIR TEST of the arcs @p a and @p b.
	template <NodeType node>
	bool admits(size_t a, size_t b) const {
		// The size of the union of the two sorted sets.
		const trefs& va = vars[a];
		const trefs& vb = vars[b];
		size_t n = va.size() + vb.size();
		for (size_t p = 0, q = 0; p < va.size() && q < vb.size();)
			if (subtree_less<node>{}(va[p], vb[q])) ++p;
			else if (subtree_less<node>{}(vb[q], va[p])) ++q;
			else --n, ++p, ++q;
		return width_admitted(std::max(wide[a], wide[b]), n);
	}
};

/// A STATIC RANGE `[lo, hi]`, `lo ≤ hi` unsigned: every value its term takes
/// where the part's literal conjuncts hold.
struct static_range {
	modular_word lo, hi;
	bool operator==(const static_range&) const = default;
};

/// A bound of `FM_BOUNDS`: `term < x` or `¬(x < term)` when `lower`,
/// `x < term` or `¬(term < x)` otherwise; `strict` for `<` unnegated.
struct fm_bound {
	tref term;
	bool lower;
	bool strict;
};

/// How an END was read: an order atom as WRITTEN, a disequation excluding
/// `0` or `2ⁿ − 1` of a form as that form's BOUNDARY end, an order atom READ
/// THROUGH A SPELLING on the form `x`, or on a SIDE's form other than `x`.
enum class end_spelling : unsigned char { written, boundary, spelled, side };

/// An END: the literal `conjunct` bounds a form of `x` by a term free of
/// `x`, the bound's `term`, none for a side end; `at` is the occurrence of
/// `x` there, whose form a written or side end bounds.
struct form_end : fm_bound {
	size_t conjunct;
	occurrence at;
	/// Its GROUP, an index into the variable's groups.
	size_t group;
	end_spelling read;
	/// The other side as a form where it is no side of the atom: a BOUNDARY
	/// end's constant, a spelled end's complement of a side or difference of
	/// the two rests.
	std::optional<arith_form> other;
};

/// A GROUP: the ends on one form `a·x + w`, compared by `same_form`. For
/// COUNT a BOUND GROUP of its written ends, `k = v(a)`: `lo` is the largest
/// `L(ℓ) + [ℓ strict]` over its lower ends, `hi` the least `H(υ) − [υ
/// strict]` over its upper ends, the trivial ends included; `dead` when an
/// end leaves no room.
struct end_group {
	/// The end its form is read from, its first written or side end; none
	/// for the form `x`, which `on_x` finds.
	std::optional<size_t> representative;
	/// It holds a written end, so COUNT reads it.
	bool written;
	size_t valuation;
	modular_word lo, hi;
	bool lower_term = false, upper_term = false, dead = false;
};

/// The ENDS of one variable's literals, in holder order, the ends of one
/// literal adjacent, its RUN; and their GROUPS, `on_x` the group of the
/// form `x` itself.
struct var_ends {
	std::vector<form_end> ends;
	std::vector<end_group> groups;
	std::optional<size_t> on_x;

	/// The run of the conjunct @p k, which starts at @p at when it has one;
	/// @p at moves past it.
	std::span<const form_end> run(size_t& at, size_t k) const {
		const size_t from = at;
		while (at < ends.size() && ends[at].conjunct == k) ++at;
		return std::span(ends).subspan(from, at - from);
	}
	/// The end of the run @p r in the group @p g, if any.
	static const form_end* end_in(std::span<const form_end> r,
		std::optional<size_t> g)
	{
		const auto b = std::ranges::find_if(r, [g](const form_end& n) {
			return g == n.group; });
		return b == r.end() ? nullptr : &*b;
	}
	/// The run @p r may bound a range term's operand: it holds an end that is
	/// not scaled, no side end and no BOUNDARY end off the form `x`.
	bool may_bound(std::span<const form_end> r) const {
		return std::ranges::any_of(r, [this](const form_end& n) {
			return n.read != end_spelling::side
				&& n.at.kind != occurrence_kind::scaled
				&& (n.read != end_spelling::boundary || on_x == n.group); });
	}
};

/// An END read off two sides: the end as a form, lower or upper, strict or
/// not.
struct side_bound {
	arith_form end;
	bool lower, strict;
};

/// The END the order atom `α < β`, negated when @p neg, its sides holding
/// `x` with the coefficients @p c, gives the form of its side @p s,
/// `c_s ≠ 0`: the other side when it is free of `x`, else, one coefficient
/// on both, `α ⊟ β` on the left and `β ⊟ α ⊟ 1` on the right, where `x`
/// cancels; nothing for two coefficients.
template <NodeType node>
std::optional<side_bound> end_on_side(const std::array<modular_word, 2>& c,
	const arith_form& alpha, const arith_form& beta, unsigned char s, bool neg)
{
	const bool lower = (s == 0) == neg;
	if (c[1 - s].is_zero()) return side_bound{ s ? alpha : beta, lower, !neg };
	if (c[0] != c[1]) return std::nullopt;
	const arith_signed_form parts[] = { { &alpha, s == 1 },
		{ &beta, s == 0 } };
	arith_form d = arith_form_sum<node>(parts);
	if (s == 1) d.constant = d.constant - modular_word(d.constant.width(), 1);
	return side_bound{ std::move(d), lower, !neg };
}

/// A @p lower or upper end, @p strict or not, its other side @p end, joins
/// COUNT's bound group @p g.
inline void add_end(end_group& g, bool lower, bool strict,
	const arith_form& end)
{
	modular_word at = end.constant;
	const modular_word one(at.width(), 1), top = -one;
	if (!end.terms.empty()) {
		// A lower term is at most `2ⁿ − 2^τ`, `τ` counting its constant; an
		// upper term `2^τ·t + c` at least `c mod 2^τ`.
		size_t tau = lower ? at.valuation() : at.width();
		for (const arith_summand& s : end.terms)
			tau = std::min(tau, s.c.valuation());
		at = lower ? -one.shl(tau) : at - at.shr(tau).shl(tau);
		(lower ? g.lower_term : g.upper_term) = true;
	}
	// A strict end takes one off after `L` or `H`, never before: moved by
	// one first, `x < z` would leave room at `z = 0`.
	if (lower) {
		if (strict && at == top) g.dead = true;
		else if (strict) at = at + one;
		if (g.lo < at) g.lo = std::move(at);
	} else {
		if (strict && at.is_zero()) g.dead = true;
		else if (strict) at = at - one;
		if (at < g.hi) g.hi = std::move(at);
	}
}

/// The moves `ISOLATE_PART` may make: ALL, or the SAFE ones, which bring in
/// no new multiplier and no mask; RANGE RENAME is among them.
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
	/// COUNT fires: every occurrence in a ring-linear disequation or a bound
	/// group — with a pivot also in a literal reading `x` at its valuation or
	/// above — and its test passes at the threshold `count_below`, every
	/// literal of valuation below it to drop; the width when none is set
	/// aside.
	bool count = true;
	size_t count_below = 0;
	/// FM, THE MONOTONE MOVE on bounds alone: every literal holding `x` has an
	/// end in `fm_group`: the form `x`'s, else one of odd coefficient of the
	/// first order atom with ends in content order, its left side's first.
	bool fm = true;
	/// Unset when `fm` fails, and when no literal holds the variable.
	std::optional<size_t> fm_group;
	/// Every occurrence a slot or a Boolean side.
	bool boolean_only = true;
	/// RANGE RENAME's reading: every occurrence unread, unreadable, or in a
	/// literal with an end that may bound a range term's operand, neither
	/// scaled, a side end nor a BOUNDARY end off the form `x`.
	bool range_read = true;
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
		/// Its ends and groups, cached until the holders change; `facts`
		/// reads them, the bounds' readers without the facts.
		var_ends ends;
		bool in_X = true, tried = false, dirty = true, ends_stale = true;
		/// RANGE RENAME's test, cached until the holders change: `facts`
		/// clears `dirty`, so the cache has a flag of its own.
		bool renamable = false, rename_stale = true;
		/// Its STATIC RANGE from the sources, read by FOLD, and whether a
		/// holder changed since.
		std::optional<static_range> range;
		bool range_stale = true;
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
	/// The ENDS of the variable @p i in holder order and their GROUPS, read
	/// again after a change of its holders.
	const var_ends& ends_of(size_t i);
	/// The run of ENDS the literal @p k gives the variable whose occurrences
	/// in it are @p os, each into its group in @p ve: the end as written, or
	/// the two side ends, then the end on the form `x` read through a
	/// spelling where it has none.
	void read_end(size_t k, std::span<const occurrence> os, var_ends& ve);
	/// The BOUNDARY ends the ring-linear disequation @p k, @p o its
	/// occurrence, gives the groups in @p ve an order atom opened, but the
	/// form `x`'s, in group order.
	void read_boundary(size_t k, const occurrence& o, var_ends& ve);
	/// The ends the order atom @p k, @p os its occurrences, affine or scaled,
	/// one on each side, gives the forms of its sides when they hold `x`
	/// with one coefficient, left then right, into @p ve.
	void read_sides(size_t k, std::span<const occurrence> os, var_ends& ve);
	/// The end on the form `x` the order atom @p k reads through a spelling,
	/// @p os its occurrences, affine or scaled, if any, into @p ve.
	void read_spelled(size_t k, std::span<const occurrence> os,
		var_ends& ve);
	/// The group in @p ve of the form of @p o in the literal @p k, `x` itself
	/// when @p x_form, opened for the end @p ve takes next when it has none.
	size_t group_of(size_t k, const occurrence& o, bool x_form, var_ends& ve);
	/// The other side of the end @p n as a form.
	const arith_form& other_side(const form_end& n) const {
		return n.other ? *n.other : cs[n.conjunct].r.form(1 - n.at.side);
	}
	/// COUNT's threshold `k₀` over the disequation valuations @p diseqs and
	/// the bound @p groups, from @p start, the width or a pivot's valuation:
	/// the first that passes the test, or nothing.
	std::optional<size_t> count_threshold(std::span<const size_t> diseqs,
		std::span<const end_group> groups, size_t start) const;
	/// COUNT's test at the threshold @p k0, @p levels the groups' valuations,
	/// largest first.
	bool count_passes(size_t k0, std::span<const size_t> diseqs,
		std::span<const end_group> groups,
		std::span<const size_t> levels) const;
	const var_facts& facts(size_t i);
	std::optional<size_t> pivot();
	void push(read_conjunct<node>&& e);
	/// Is @p m a conjunct the part does not hold yet? It holds it from now.
	bool fresh(tref m);
	void add(tref m);
	void drop(size_t k);
	/// The conjunct @p k rewritten into @p m.
	void replace(size_t k, tref m);
	/// `x ← 0` in the conjunct @p k, whose form cancels @p x.
	void cancel(size_t k, tref x);
	void count(size_t i);
	/// `FM_BOUNDS(lowers, uppers)`, its atoms unsimplified: PAIR over every
	/// lower and upper when both sides hold one, else LONE.
	trefs fm_bounds(std::span<const fm_bound> lowers,
		std::span<const fm_bound> uppers);
	/// The end of the bound @p b after strictness, `ℓ ⊞ 1` for a strict
	/// lower and `υ ⊟ 1` for a strict upper, a constant one folded.
	tref end_of(const fm_bound& b);
	/// THE MONOTONE MOVE's reading of a variable: its bounds, the ends in FM's
	/// group, else on the form `x`; its other literals, all of one DIRECTION,
	/// none under FM; per literal its instances' ends, clamped by its anchors.
	struct monotone_reading {
		std::vector<fm_bound> lowers, uppers;
		std::vector<const form_end*> lower_at, upper_at;
		std::vector<size_t> literals;
		std::vector<trefs> ends;
		bool up = false;
	};
	/// The reading of the variable @p i, or nothing when a holder has no end in
	/// the reading's group and no direction, when both directions occur, or
	/// when an instance fails the width rule.
	std::optional<monotone_reading> read_monotone(size_t i);
	/// THE MONOTONE MOVE on the variable @p i; false, nothing touched, when
	/// it declines.
	bool monotone_move(size_t i);
	/// `ISOLATE_VARIABLE`: a pivot failing RE_CHECK takes SOLVE alone, the
	/// mask aside.
	void isolate_variable(size_t i);
	/// RANGE RENAME of one variable as its test builds it: the range term
	/// `g`; the range bound, nullptr where the mapped ends imply it; and
	/// through bounds the conjuncts it replaces and the atoms it adds.
	struct range_move {
		tref g = nullptr, bound = nullptr;
		std::vector<size_t> replaced;
		trefs atoms;
		/// A FORM-LEVEL range term: its row, `g` its lattice or shift atom
		/// and `t` that atom's other operand; each literal equation's new
		/// difference, by conjunct in holder order, and each maximal sum's
		/// new form.
		std::optional<form_row::kind> row;
		tref t = nullptr;
		std::vector<std::pair<size_t, arith_form>> differences;
		std::vector<std::pair<tref, arith_form>> sums;
	};
	/// RANGE RENAME's test on the variable @p i, its move built in @p mv
	/// before any conjunct is touched; false when the move does not apply.
	bool range_term(size_t i, range_move& mv);
	/// FORM-LEVEL RANGE TERMS' test on the variable @p i, its holders
	/// @p others outside the plain bounds, into @p mv and @p binders.
	bool form_term(size_t i, std::span<const size_t> others, range_move& mv,
		trefs& binders);
	/// Does every occurrence of @p x in @p n lie in a maximal sum holding a
	/// form-level range term of @p mv's row? Each sum met goes into @p mv,
	/// the first fixing the row; @p binders as for `inside_range_term`.
	bool form_inside(tref n, tref x, range_move& mv, trefs& binders);
	/// The new form of @p f, which holds the monomial @p x, when its
	/// monomials holding it are exactly the two of @p mv's row; the first
	/// fixes the row.
	std::optional<arith_form> form_copy(const arith_form& f, tref x,
		range_move& mv) const;
	/// THROUGH BOUNDS, the part of `range_term` past `g`: the holders whose
	/// runs start at the indices @p bounds, each by its end on the operand's
	/// form, mapped through `g` into @p mv, the variable's other holders
	/// @p others; false when one has no such end, when it stands back or
	/// declines.
	bool through_bounds(size_t i, std::span<const size_t> bounds,
		std::span<const size_t> others, range_move& mv);
	/// RANGE RENAME of the variable @p i, when it applies; true when it
	/// fired and replaced a copy of its range term.
	bool range_rename(size_t i);
	/// THE PAIR RULE's reading of the pair `x`, `y`: the variable the copies
	/// of `min(x, y)` become, the first in content order, the one the copies
	/// of `max(x, y)` become, and every copy met, keyed to its variable.
	struct pair_reading {
		tref x, y, first, second;
		subtree_map<node, tref> copies;
	};
	/// Does every occurrence of `x` and `y` in @p n lie inside a copy of
	/// `min(x, y)` or `max(x, y)`, or in a sum whose form holds them as `k·x`
	/// and `k·y`, the same `k`? Each copy met goes into @p r.
	bool pair_inside(tref n, pair_reading& r);
	/// `pair_inside` of the form @p f, its monomials `x` and `y` read here.
	bool pair_form(const arith_form& f, pair_reading& r);
	/// THE PAIR RULE at the variable @p i, when it applies.
	void pair_rename(size_t i);
	/// A ROW of SPLIT MIN/MAX: a literal one whole side of which, read on
	/// its form, is the lattice term `mu`, in conjunctive polarity, or with
	/// `lift` THE LIFT ROW, a side `c·μ + R`.
	struct split_row {
		tref mu;
		arith_lattice m;
		/// An order atom's: `μ` left of `<` once a complement `μ′` has
		/// moved to the other side, and whether it had to.
		bool left = false, complement = false;
		/// An equation's: `μ = 0`, else `μ = F`.
		bool zero = false;
		/// The side read.
		unsigned char side = 0;
		/// THE LIFT ROW's `c` and `R`, plainly spelled: each half's side is
		/// `c·AF(arm) + R`.
		std::optional<std::pair<modular_word, arith_form>> lift = std::nullopt;
	};
	/// The row of the order atom @p e on its side @p s, or of the equation
	/// @p e; nothing when @p e is no row there.
	std::optional<split_row> row_of(const read_conjunct<node>& e,
		unsigned char s) const;
	/// The DISTANCE `|s − t|` the whole form @p f is, `mu` its `min(s, t)`.
	std::optional<split_row> distance_of(const arith_form& f) const;
	/// THE ABS ROW of the order atom @p e: `¬(d < |s − t|)` or
	/// `|s − t| < k`, `k` a nonzero constant, `mu` the `min(s, t)` of the
	/// side; nothing when @p e is neither.
	std::optional<split_row> abs_row_of(const read_conjunct<node>& e) const;
	/// THE LIFT ROW of the order atom @p e on its side @p s, at its first
	/// lattice summand whose row @p accept takes; nothing when none.
	template <typename Accept>
	std::optional<split_row> lift_row_of(const read_conjunct<node>& e,
		unsigned char s, const Accept& accept);
	/// What SPLIT MIN/MAX leaves of one literal: its first row, the halves
	/// it ends as with their readings, the LIFT ROWS among its splits, and
	/// `unsat` when a half is `F`.
	struct split_leaves {
		std::optional<split_row> first;
		std::vector<read_conjunct<node>> out;
		size_t lifts = 0;
		bool unsat = false;
	};
	/// SPLIT MIN/MAX of @p e at the pivot @p p into @p l, each half that is
	/// again a row split in turn, a protected operand's term kept when
	/// @p protect, THE LIFT ROW read when @p lift; it stops once a LIFT ROW
	/// is among the splits and the halves pass `lift_arms_max`. False when
	/// @p e is no row in the scope.
	bool split_into(const read_conjunct<node>& e, std::optional<size_t> p,
		bool protect, bool lift, split_leaves& l);
	/// The literals SPLIT MIN/MAX leaves of @p e, as `split_into`, by its
	/// plain rows alone past `lift_arms_max`; nothing when it is no row.
	std::optional<split_leaves> split_of(const read_conjunct<node>& e,
		std::optional<size_t> p, bool protect);
	/// SPLIT MIN/MAX at the pivot @p p, of its holders whose lattice term
	/// holds it; without @p p, after the loop, of every literal whose
	/// lattice term holds a variable of the block.
	void split_min_max(std::optional<size_t> p);
	/// SPLIT MIN/MAX of the conjunct @p k, when it is a row in the scope.
	void split_literal(size_t k, std::optional<size_t> p);
	/// The range of the RANGE TERM @p n over @p x, its operand `x` or a
	/// bijection in it (`range_operand`), as a bound on `x`, unsimplified;
	/// nullptr when @p n is no range term of `x`.
	tref range_bound(tref n, tref x);
	/// Does every occurrence of @p x in @p n lie inside a copy of the range
	/// term @p g? The first range term met becomes @p g, its range @p bound;
	/// @p binders gets the variable of every binder above an occurrence.
	bool inside_range_term(tref n, tref x, tref& g, tref& bound,
		trefs& binders);
	void rename(size_t i);
	void rename_affine(size_t i, size_t k, const occurrence& o);
	void rename_slot(size_t i, tref s, bool in_order);
	/// §7 the guard on SOLVE: does @p g, the conjunct @p k its pin, admit
	/// the rewrite of every atom mentioning the variable @p i in its holders
	/// that are binder units, or with @p units false in its other holders?
	bool admitted(size_t i, size_t k, const width_guard<node>& g, bool units);
	/// A LATTICE WITNESS that passes THE ARM-WISE TEST: its lattice term and
	/// the receiving literals written as two halves, in holder order; every
	/// other receiving literal is written whole.
	struct arm_rows {
		arith_lattice m;
		std::vector<size_t> halves;
	};
	/// THE ARM-WISE TEST of SOLVE's pin @p g on the variable @p i, the
	/// conjunct @p k its equation; nothing when its witness is no lattice
	/// witness or a receiving literal fails it.
	std::optional<arm_rows> arm_wise(size_t i, size_t k,
		const width_guard<node>& g);
	/// SOLVE with `v = 0` on the equation @p o in the conjunct @p k; false,
	/// nothing touched, when the guard on SOLVE refuses it.
	bool solve(size_t i, size_t k, const occurrence& o);
	/// SOLVE with `v > 0`: the MULTIPLE in the literals reading the variable
	/// @p i at the pivot's valuation or above, then PROP 3 when the pivot
	/// alone holds it; true when it left the block.
	bool multiple(size_t i);
	/// SOLVE with `v > 0`: the mask; false as for `solve`.
	bool solve_mask(size_t i, size_t k, const occurrence& o, size_t v);
	/// CONVERT every ring-linear disequation of the variable @p i whose
	/// valuation is below @p below.
	void convert(size_t i, size_t below);
	/// CONVERT's disequation for @p o in the conjunct @p k.
	tref converted(size_t k, const occurrence& o);
	/// The final pass: THE MONOTONE MOVE, WINDOW FM, ANCHORED ENDS, then
	/// ENUMERATE or TEST POINTS, the one of fewer cases, on each LAST
	/// candidate.
	void last_moves();
	/// The end @p u of a bound after strictness: `u ⊞ 1` for a strict lower,
	/// `u ⊟ 1` for a strict upper.
	arith_form bound(arith_form u, bool lower, bool strict) const;
	/// The side `a·x ⊞ t` in `[lo, hi]` as the arc `b·x ⊟ s ≤ d`, `b` the
	/// lesser of `a` and `⊟a`: its start `s` and length `d`.
	std::pair<arith_form, arith_form> arc_of(const modular_word& a,
		const arith_form& t, const arith_form& lo,
		const arith_form& hi) const;
	/// THE ARCS of the variable @p i, its guards built; with @p mixed the
	/// holders that are no arc holder go to `others`, else nothing comes back
	/// at the first one.
	std::optional<arc_reading> read_arcs(size_t i, bool mixed);
	/// WINDOW FM on the variable @p i, its arcs @p r; false, nothing
	/// touched, when it declines or a holder is no arc holder.
	bool pair_atoms(size_t i, const arc_reading& r);
	/// ANCHORED ENDS on the variable @p i, its arcs @p r with their split
	/// pairs; false as for `pair_atoms`.
	bool anchored_ends(size_t i, const arc_reading& r);
	/// `[0, 2ⁿ − 1]`, the range that decides nothing.
	static_range full() const { return { modular_word(width), top }; }
	/// The HULL of the arms of @p m, `[min(lo s, lo t), max(hi s, hi t)]`.
	static_range hull(const arith_lattice& m);
	/// The STATIC RANGE of the form @p f, `var(v)` that of the variable `v`:
	/// THE ROW TERM first, then THE FORM RULE; nothing when its interval
	/// passes one copy of `[0, 2ⁿ)`. With @p fixed, its atom is read as its
	/// own summand at its range, no row term read through it.
	template <typename Var>
	std::optional<static_range> form_range(const arith_form& f,
		const Var& var,
		const std::pair<tref, static_range>* fixed = nullptr) const;
	/// The STATIC RANGE of the atom @p a, by its operator.
	template <typename Var>
	static_range atom_range(tref a, const Var& var) const;
	/// The STATIC RANGE of the term @p t, read on its form.
	template <typename Var>
	static_range term_range(tref t, const Var& var) const;
	/// The ends on the form `x` of the variable @p i met, the conjunct
	/// @p skip left out: with @p ends each end read as a term, else only the
	/// constant ones; `upper` when one of them is an upper bound, `empty`
	/// when they leave no value.
	struct bound_meet {
		static_range range;
		bool upper = false, empty = false;
	};
	bound_meet meet_bounds(size_t i, std::optional<size_t> skip, bool ends);
	/// The end @p n as `meet_bounds` reads it: the `lo` of a lower end after
	/// strictness, the `hi` of an upper one, its other side read with every
	/// variable at the type's range; nothing when it leaves no value.
	std::optional<modular_word> end_bound(const form_end& n);
	/// The STATIC RANGE of the variable @p v: a block variable's from its
	/// sources, met again when a holder changed since FOLD; else `[0, F]`.
	static_range var_range(tref v);
	/// FOLD's answer on the literal conjunct @p k: its truth value when its
	/// sides' ranges decide it, read from the other literal conjuncts.
	std::optional<bool> decided(size_t k);
	/// FOLD over the literals built since the last one and the holders of
	/// each variable whose range changed.
	void fold();
	/// The values `[lo, hi]` ENUMERATE takes, `empty` when the constant
	/// bounds leave none.
	struct enum_values {
		modular_word lo, hi;
		bool empty;
	};
	/// ENUMERATE's count on the constant bounds of the variable @p i as they
	/// stand: nothing without a constant upper bound or past `enum_max`
	/// values.
	std::optional<enum_values> enumerable(size_t i);
	/// ENUMERATE on the last variable @p i over its @p values; false,
	/// nothing touched, when a binder unit holds it.
	bool enumerate(size_t i, const enum_values& values);
	/// The disjunction over @p values of the instances `x ← v` of the
	/// holders of the last variable @p i that read it, each SIMPLIFIED: one
	/// that folds to `T` makes it `T`, one that folds to `F` drops.
	tref instances(size_t i, std::span<const tref> values);
	/// TEST POINTS' reading of the plain form @p f: its FORMS in @p x into
	/// @p out, each `min` or `max` summand holding `x` read at a form of
	/// either operand, @p atom handed the forms of the two operands of each
	/// such summand, at any depth. False when `x` lies elsewhere, a form
	/// holds it with a coefficient other than `0`, `1` or `−1`, or a term
	/// has more than `test_points_max` forms.
	template <typename Atom>
	bool forms_of(const arith_form& f, tref x, std::vector<arith_form>& out,
		const Atom& atom) const;
	/// TEST POINTS' reading of a variable: its candidates, each arc's own
	/// start among them, per candidate and arc the arc atom of a merged pair
	/// that writes it, nullptr where the arc writes its instances, and the
	/// CASES, the product over the candidates of their atoms.
	struct points_reading {
		trefs candidates;
		std::vector<size_t> own;
		std::vector<trefs> atoms;
		size_t cases = 1;
	};
	/// TEST POINTS' reading of the last variable @p i, its arcs @p r; nothing
	/// when the move declines, every width tested.
	std::optional<points_reading> read_points(size_t i, const arc_reading& r);
	/// TEST POINTS on the last variable @p i as @p p reads it over @p r.
	void test_points(size_t i, const arc_reading& r, const points_reading& p);
	/// The last variable @p i leaves the block for the conjuncts @p out:
	/// each holder whose form cancels it takes `x ← 0`, the others drop.
	void replace_holders(size_t i, const trefs& out);

	block xs;  ///< the part's variables in content order
	move_set moves;
	size_t type, width;
	modular_word one, top;
	std::map<modular_word, tref> constants;
	std::vector<read_conjunct<node>> cs;
	std::vector<variable> vs;
	size_t live = 0;
	bool unsat = false, moved = false, unsafe_fired = false;
	/// The conjuncts FOLD has tried, by index: the rest are built since.
	size_t fold_seen = 0;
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
	std::ranges::sort(xs, subtree_less<node>{});
	cs.reserve(conjuncts.size());
	for (tref m : conjuncts)
		push(read_conjunct<node>(tree<node>::trim_right_sibling(m), xs));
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
void part_isolation<node>::push(read_conjunct<node>&& e) {
	const size_t k = cs.size();
	cs.push_back(std::move(e));
	++live;
	for (tref v : cs.back().r.vars()) {
		variable& x = vs[index(v)];
		x.holders.push_back(k);
		x.dirty = x.ends_stale = x.rename_stale = x.range_stale = true;
	}
}

template <NodeType node>
void part_isolation<node>::add(tref m) {
	using tau = tree<node>;
	m = tau::trim_right_sibling(m);
	if (tau::get(m).equals_T()) return;
	if (tau::get(m).equals_F()) {
		unsat = true;
		return;
	}
	if (fresh(m)) push(read_conjunct<node>(m, xs));
}

template <NodeType node>
bool part_isolation<node>::fresh(tref m) {
	if (!present) {
		present.emplace();
		for (const read_conjunct<node>& e : cs) if (e.c) present->insert(e.c);
	}
	return present->insert(m).second;
}

template <NodeType node>
void part_isolation<node>::drop(size_t k) {
	read_conjunct<node>& e = cs[k];
	for (tref v : e.r.vars()) {
		variable& x = vs[index(v)];
		x.dirty = x.ends_stale = x.rename_stale = x.range_stale = true;
	}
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
void part_isolation<node>::cancel(size_t k, tref x) {
	replace(k, subst_var<node>(cs[k].c, x, constant(modular_word(width)),
		regime::backed));
}

template <NodeType node>
const var_ends& part_isolation<node>::ends_of(size_t i) {
	variable& v = vs[i];
	if (!v.ends_stale) return v.ends;
	v.ends_stale = false;
	var_ends& ve = v.ends;
	ve.ends.clear();
	ve.groups.clear();
	ve.on_x.reset();
	// A disequation joins a group an order atom opened, so it is read after
	// them all.
	std::vector<std::pair<size_t, const occurrence*>> diseqs;
	for (size_t k : v.holders) {
		if (!cs[k].c) continue;
		const std::span<const occurrence> os = cs[k].r.of(xs[i]);
		read_end(k, os, ve);
		if (os.size() == 1 && os[0].kind == occurrence_kind::ring_linear
			&& cs[k].r.negated()) diseqs.emplace_back(k, &os[0]);
	}
	const size_t read = ve.ends.size();
	for (const auto& [k, o] : diseqs) read_boundary(k, *o, ve);
	if (ve.ends.size() == read) return ve;
	// Back in holder order, each literal's run adjacent; a group's
	// representative, its first end that is no BOUNDARY end, moves with it.
	std::ranges::inplace_merge(ve.ends, ve.ends.begin()
		+ static_cast<std::ptrdiff_t>(read), {}, &form_end::conjunct);
	std::vector<bool> seen(ve.groups.size());
	for (size_t e = 0; e < ve.ends.size(); ++e)
		if (const form_end& n = ve.ends[e]; n.read != end_spelling::boundary
			&& ve.groups[n.group].representative && !seen[n.group])
				seen[n.group] = true, ve.groups[n.group].representative = e;
	return ve;
}

template <NodeType node>
void part_isolation<node>::read_boundary(size_t k, const occurrence& o,
	var_ends& ve)
{
	const arith_reading<node>& r = cs[k].r;
	const modular_word& a = r.coefficient(o);
	const form_rest q = r.rest(o);
	for (size_t h = 0, n = ve.groups.size(); h < n; ++h) {
		const std::optional<size_t> f = ve.groups[h].representative;
		if (!f) continue;
		const form_end& b = ve.ends[*f];
		const arith_reading<node>& g = cs[b.conjunct].r;
		const modular_word& c = g.coefficient(b.at);
		const form_rest w = g.rest(b.at);
		// `a·x + q` is `c·x + w` less `w − q`, or its negation plus `q + w`.
		const bool same = a == c && same_summands<node>(q, w);
		if (!same && !(a == -c && same_summands<node>(q, w, true))) continue;
		modular_word e = same ? w.constant() - q.constant()
			: q.constant() + w.constant();
		if (!e.is_zero() && e != top) continue;
		const bool lower = e.is_zero();
		ve.ends.push_back({ { constant(e), lower, true }, k, o, h,
			end_spelling::boundary, arith_form(std::move(e)) });
	}
}

template <NodeType node>
void part_isolation<node>::read_end(size_t k, std::span<const occurrence> os,
	var_ends& ve)
{
	using enum occurrence_kind;
	const read_conjunct<node>& e = cs[k];
	const bool order = e.order && (os.size() == 1 || os.size() == 2)
		&& std::ranges::all_of(os, [](const occurrence& o) {
			return o.kind == affine || o.kind == scaled; });
	if (os.size() != 1) {
		if (order) read_sides(k, os, ve);
		return;
	}
	const occurrence& o = os[0];
	if (!order && (o.kind != ring_linear || !e.r.negated())) return;
	const modular_word& a = e.r.coefficient(o);
	const form_rest rest = e.r.rest(o);
	form_end end{ {}, k, o, 0, end_spelling::written, std::nullopt };
	if (order) {
		const bool left = o.side == 0, neg = e.r.negated();
		end.term = e.sides[left ? 1 : 0];
		end.lower = left == neg;
		end.strict = !neg;
	} else {
		if ((a != one && a != top) || rest.size() != 0) return;
		modular_word at = a == one ? -rest.constant() : rest.constant();
		if (!at.is_zero() && at != top) return;
		end.lower = at.is_zero();
		end.strict = true;
		end.read = end_spelling::boundary;
		end.term = constant(at);
		end.other.emplace(std::move(at));
	}
	const bool x_form = !order || (a == one && rest.size() == 0
		&& rest.constant().is_zero());
	end.group = group_of(k, o, x_form, ve);
	end_group& group = ve.groups[end.group];
	if (end.read == end_spelling::written) {
		group.written = true;
		add_end(group, end.lower, end.strict, other_side(end));
	}
	ve.ends.push_back(std::move(end));
	if (order && !x_form) read_spelled(k, os, ve);
}

template <NodeType node>
size_t part_isolation<node>::group_of(size_t k, const occurrence& o,
	bool x_form, var_ends& ve)
{
	const read_conjunct<node>& e = cs[k];
	if (x_form && ve.on_x) return *ve.on_x;
	for (size_t h = 0; h < ve.groups.size() && !x_form; ++h)
		if (const std::optional<size_t> f = ve.groups[h].representative) {
			const form_end& b = ve.ends[*f];
			if (same_form<node>(cs[b.conjunct], b.at, e, o)) return h;
		}
	const size_t g = ve.groups.size();
	ve.groups.push_back({ x_form ? std::nullopt : std::optional(
		ve.ends.size()), false, x_form ? 0 : e.r.coefficient(o).valuation(),
		modular_word(width), top });
	if (x_form) ve.on_x = g;
	return g;
}

template <NodeType node>
void part_isolation<node>::read_sides(size_t k,
	std::span<const occurrence> os, var_ends& ve)
{
	const arith_reading<node>& r = cs[k].r;
	std::array<const occurrence*, 2> at{};
	for (const occurrence& o : os) at[o.side] = &o;
	const std::array<modular_word, 2> c{ r.coefficient(*at[0]),
		r.coefficient(*at[1]) };
	if (c[0] != c[1]) return;
	bool on_x = false;
	for (unsigned char s = 0; s < 2; ++s) {
		const form_rest rest = r.rest(*at[s]);
		const bool x_form = c[s] == one && rest.size() == 0
			&& rest.constant().is_zero();
		// Both sides the form `x`: `x < x` has one truth value, one end.
		if (x_form && on_x) continue;
		side_bound b = *end_on_side<node>(c, r.form(0), r.form(1), s,
			r.negated());
		form_end end{ { nullptr, b.lower, b.strict }, k, *at[s],
			group_of(k, *at[s], x_form, ve),
			x_form ? end_spelling::spelled : end_spelling::side,
			std::nullopt };
		// An end on `x` carries its term, spelled plainly; the arcs make a
		// side end's form plain themselves.
		if (x_form) {
			end.other.emplace(scaled(form_rest{ &b.end, b.end.terms.size() },
				one));
			end.term = arith_form_term<node>(*end.other, type);
		} else end.other.emplace(std::move(b.end));
		on_x = on_x || x_form;
		ve.ends.push_back(std::move(end));
	}
	if (!on_x) read_spelled(k, os, ve);
}

template <NodeType node>
void part_isolation<node>::read_spelled(size_t k,
	std::span<const occurrence> os, var_ends& ve)
{
	const read_conjunct<node>& e = cs[k];
	const arith_reading<node>& r = e.r;
	// Each side's coefficient of `x` and rest, the whole side where it holds
	// none.
	std::array<modular_word, 2> c{ modular_word(width), modular_word(width) };
	std::array<form_rest, 2> w{ form_rest{ &r.form(0), r.form(0).terms.size() },
		form_rest{ &r.form(1), r.form(1).terms.size() } };
	for (const occurrence& o : os) c[o.side] = r.coefficient(o),
		w[o.side] = r.rest(o);
	// The sides of the six spellings of `α < β`, each `p·α + q·β`, less one
	// with `minus`: `α`, `β`, `α ⊟ β`, `β ⊟ α ⊟ 1`, `β′`, `α′`.
	struct side { int p, q; bool minus; };
	static constexpr std::array<side, 6> sides{ { { 1, 0, false },
		{ 0, 1, false }, { 1, -1, false }, { -1, 1, true }, { 0, -1, true },
		{ -1, 0, true } } };
	// Each spelling but the written one, `α < β`, by its two sides.
	static constexpr std::array<std::pair<size_t, size_t>, 5> spellings{ {
		{ 0, 2 }, { 3, 1 }, { 4, 5 }, { 3, 5 }, { 4, 2 } } };
	auto times = [this](int p, const modular_word& a) {
		return p > 0 ? a : p < 0 ? -a : modular_word(width); };
	auto coefficient = [&](size_t f) {
		return times(sides[f].p, c[0]) + times(sides[f].q, c[1]); };
	// The rest `p·w₀ + q·w₁` is `0`; `p = −q` when both are set.
	auto no_rest = [&](const side& f) {
		if (!(times(f.p, w[0].constant()) + times(f.q, w[1].constant())
			== (f.minus ? one : modular_word(width)))) return false;
		if (f.p && f.q) return same_summands<node>(w[0], w[1]);
		return (f.p ? w[0] : w[1]).size() == 0;
	};
	for (const auto& [l, rt] : spellings) for (const bool left : { true, false }) {
		const size_t f = left ? l : rt, g = left ? rt : l;
		if (coefficient(f) != one || !coefficient(g).is_zero()
			|| !no_rest(sides[f])) continue;
		const bool neg = r.negated();
		form_end end{ { nullptr, left == neg, !neg }, k, os[0], 0,
			end_spelling::spelled, std::nullopt };
		// The free side as written, its complement, or the difference of the
		// rests, `x` on both sides.
		if (g < 2) end.term = e.sides[g];
		else if (g > 3) {
			const unsigned char j = g == 4 ? 1 : 0;
			end.term = build_bf_neg<node>(e.sides[j]);
			arith_form m = arith_form_scaled(r.form(j), top);
			m.constant = m.constant - one;
			end.other.emplace(std::move(m));
		} else {
			// `x` on both sides, one coefficient: a side's end.
			const arith_form d = end_on_side<node>(c, r.form(0), r.form(1),
				g == 2 ? 0 : 1, neg)->end;
			end.other.emplace(scaled(form_rest{ &d, d.terms.size() }, one));
			end.term = arith_form_term<node>(*end.other, type);
		}
		end.group = group_of(k, os[0], true, ve);
		ve.ends.push_back(std::move(end));
		return;
	}
}

template <NodeType node>
bool part_isolation<node>::count_passes(size_t k0,
	std::span<const size_t> diseqs, std::span<const end_group> groups,
	std::span<const size_t> levels) const
{
	// `δ`, `U`, `W` and `μ_I` are kept minus one, so that 2ⁿ fits the word.
	modular_word mu_d(width);
	for (size_t k : diseqs) {
		if (k >= k0) continue;
		modular_word next = mu_d + one.shl(k);
		if (next < mu_d) return false;
		mu_d = std::move(next);
	}
	modular_word p(width);
	size_t prev = k0;
	for (size_t kappa : levels) {
		if (kappa >= k0) continue;
		const modular_word u = one.shl(prev - kappa) - one;
		modular_word gap(width);
		for (const end_group& g : groups) {
			if (!g.written || g.valuation > kappa) continue;
			if (g.dead || (g.lower_term && g.upper_term) || g.hi < g.lo)
				return false;
			const size_t s = g.valuation + width - prev;
			const modular_word m = one.shl(s) - one;
			const modular_word d = g.hi - g.lo;
			if (d < m) return false;
			const modular_word q = (d - m).shr(s);
			if (!(q < u)) continue;
			modular_word next = gap + (u - q);
			if (next < gap || u < next) return false;
			gap = std::move(next);
		}
		const modular_word w = u - gap;
		p = p * w + p + w;
		prev = kappa;
	}
	return !(p.shl(prev) + (one.shl(prev) - one) < mu_d);
}

template <NodeType node>
std::optional<size_t> part_isolation<node>::count_threshold(
	std::span<const size_t> diseqs, std::span<const end_group> groups,
	size_t start) const
{
	auto largest_first = [](std::vector<size_t>& s) {
		std::ranges::sort(s, std::greater{});
		s.erase(std::unique(s.begin(), s.end()), s.end());
	};
	std::vector<size_t> levels, vals;
	for (const end_group& g : groups)
		if (g.written) levels.push_back(g.valuation);
	for (size_t k : diseqs) if (k < start) vals.push_back(k);
	for (size_t k : levels) if (k < start) vals.push_back(k);
	largest_first(levels);
	largest_first(vals);
	// Every literal holding `x` cancels it: `x` leaves with nothing counted.
	// Beside a pivot, nothing below it to drop is no move.
	if (vals.empty()) return start == width ? std::optional(width)
		: std::nullopt;
	// The retry: the literals of the largest valuation below `k₀` set aside.
	for (size_t t = 0, k0 = start; t < vals.size(); k0 = vals[t++])
		if (count_passes(k0, diseqs, groups, levels)) return k0;
	return std::nullopt;
}

template <NodeType node>
const var_facts& part_isolation<node>::facts(size_t i) {
	using enum occurrence_kind;
	variable& v = vs[i];
	if (!v.dirty) return v.facts;
	v.dirty = false;
	std::erase_if(v.holders, [this](size_t k) { return cs[k].c == nullptr; });
	const tref x = xs[i];
	var_facts f;
	const var_ends& ve = ends_of(i);
	size_t next = 0;
	std::vector<size_t> diseqs;
	// The least valuation of an order atom holding `x` on both sides.
	size_t both = SIZE_MAX;
	// Per group, the literals holding `x` with an end in it, and the last.
	size_t literals = 0;
	std::vector<std::pair<size_t, size_t>> in_group(ve.groups.size(),
		{ 0, SIZE_MAX });
	// The ends of the first order atom with ends in content order: every
	// group FM may take besides the form `x`'s holds one of them.
	std::optional<size_t> first;
	std::span<const form_end> first_run;
	auto in = [x](const trefs& s) {
		return std::ranges::binary_search(s, x, subtree_less<node>{}); };
	for (size_t k : v.holders) {
		const read_conjunct<node>& e = cs[k];
		f.candidate = f.candidate || in(e.cand);
		f.in_order = f.in_order || in(e.ordered);
		const std::span<const occurrence> os = e.r.of(x);
		const std::span<const form_end> run = ve.run(next, k);
		if (!os.empty()) ++literals;
		for (const form_end& n : run)
			if (auto& [hits, last] = in_group[n.group]; last != k)
				++hits, last = k;
		if (!run.empty() && run.front().read != end_spelling::boundary
			&& (!first || subtree_less<node>{}(e.c, cs[*first].c)))
				first = k, first_run = run;
		const bool operand = ve.may_bound(run);
		for (const occurrence& o : os) {
			if (o.kind != ring_linear) f.ring_linear = false;
			if (o.kind != slot && o.kind != boolean_side)
				f.boolean_only = false;
			if (o.kind != unread && o.kind != unreadable && !operand)
				f.range_read = false;
			// COUNT's literals; an order atom holding `x` on one side alone
			// is a written end of a bound group, on both sides it has two
			// occurrences. An equation, and such an atom, are read only at a
			// pivot's valuation or above, set aside.
			if (f.count) {
				if (o.kind == ring_linear) {
					if (e.r.negated()) diseqs.push_back(
						e.r.coefficient(o).valuation());
				} else if ((o.kind == affine || o.kind == scaled)
					&& os.size() == 2)
						both = std::min(both,
							e.r.coefficient(o).valuation());
				else if (o.kind != affine && o.kind != scaled)
					f.count = false;
			}
			switch (o.kind) {
			case unread:
				f.read = false;
				break;
			case unreadable: case scaled:
				f.re_check = f.read = false;
				break;
			case boolean_side:
				break;
			case ring_linear: {
				const size_t val = e.r.coefficient(o).valuation();
				f.least = std::min(f.least, val);
				if (!e.r.negated() && (!f.equation || val < f.valuation
					|| (val == f.valuation && subtree_less<node>{}(e.c,
						cs[*f.equation].c))))
					f.equation = k, f.equation_at = o, f.valuation = val;
				break;
			}
			case affine: case slot:
				if (!f.held) f.held = k, f.held_at = o;
				else if (!same_form<node>(cs[*f.held], f.held_at, e, o))
					f.re_check = false;
				break;
			}
		}
	}
	auto common = [&](size_t g) { return in_group[g].first == literals; };
	if (ve.on_x && common(*ve.on_x)) f.fm_group = ve.on_x;
	else for (const form_end& n : first_run)
		if (ve.groups[n.group].valuation == 0 && common(n.group)) {
			f.fm_group = n.group;
			break;
		}
	f.fm = literals == 0 || f.fm_group;
	if (f.count) {
		const size_t start = f.equation ? f.valuation : width;
		const std::optional<size_t> k0 = both < start ? std::nullopt
			: count_threshold(diseqs, ve.groups, start);
		f.count = k0.has_value();
		if (k0) f.count_below = *k0;
	}
	return v.facts = f;
}

template <NodeType node>
std::optional<size_t> part_isolation<node>::pivot() {
	// The ring-linear candidates first, by least valuation, then the rest
	// passing RE_CHECK, then those failing it: solved early, one of those can
	// strand a sibling. Ties in content order, the order of `xs`.
	std::optional<size_t> best;
	std::pair<unsigned, size_t> rank{};
	for (size_t i = 0; i < vs.size(); ++i) {
		if (!vs[i].in_X || vs[i].tried) continue;
		const var_facts& f = facts(i);
		if (!f.candidate) continue;
		const std::pair<unsigned, size_t> r{ f.ring_linear ? 0u
			: f.re_check ? 1u : 2u, f.ring_linear ? f.least : 0 };
		if (!best || r < rank) best = i, rank = r;
	}
	return best;
}

// COUNT runs right after `facts` compacted the pivot's holders, and what it
// adds is free of the pivot, so its holder list stays as it is.
// Every other move rewrites into conjuncts that may hold the pivot again, so
// it walks a copy of the list.

template <NodeType node>
void part_isolation<node>::count(size_t i) {
	const tref x = xs[i];
	const size_t below = vs[i].facts.count_below;
	// With literals set aside `x` stays, so a literal cancelling it stays too.
	const bool whole = below == width;
	for (size_t k : vs[i].holders) {
		const std::span<const occurrence> os = cs[k].r.of(x);
		if (os.empty()) {
			if (whole) cancel(k, x);
		} else if (cs[k].r.coefficient(os[0]).valuation() < below) drop(k);
		if (unsat) return;
	}
	if (whole) vs[i].in_X = false;
	moved = true;
}

template <NodeType node>
trefs part_isolation<node>::fm_bounds(std::span<const fm_bound> lowers,
	std::span<const fm_bound> uppers)
{
	auto lt = [](tref l, tref r) { return build_bf_lt<node>(l, r); };
	trefs out;
	if (lowers.empty() || uppers.empty()) {
		// LONE: a non-strict bound alone is T.
		for (const fm_bound& l : lowers)
			if (l.strict) out.push_back(lt(l.term, constant(top)));
		for (const fm_bound& u : uppers)
			if (u.strict) out.push_back(lt(constant(modular_word(width)),
				u.term));
		return out;
	}
	const tref one_k = constant(one);
	for (const fm_bound& l : lowers) for (const fm_bound& u : uppers) {
		if (!l.strict && !u.strict) {
			out.push_back(build_wff_neg<node>(lt(u.term, l.term)));
			continue;
		}
		out.push_back(lt(l.term, u.term));
		// `ℓ < υ` guards the wrap of `ℓ ⊞ 1`.
		if (l.strict && u.strict)
			out.push_back(lt(build_bf_add<node>(l.term, one_k), u.term));
	}
	return out;
}

template <NodeType node>
tref part_isolation<node>::end_of(const fm_bound& b) {
	if (!b.strict) return b.term;
	if (const auto bits = pack_modular_bits<node>(type, b.term)) {
		const modular_word c = modular_word::from_bits(*bits);
		return constant(b.lower ? c + one : c - one);
	}
	return b.lower ? build_bf_add<node>(b.term, constant(one))
		: build_bf_sub<node>(b.term, constant(one));
}

template <NodeType node>
auto part_isolation<node>::read_monotone(size_t i)
	-> std::optional<monotone_reading>
{
	using tau = tree<node>;
	const tref x = xs[i];
	monotone_reading r;
	local_anchors a;
	// LOCAL BY RANGE: `x` at the meet of its bounds, read once when asked.
	std::optional<bound_meet> own;
	a.one_copy = [&](const arith_form& f, bool below, bool above) {
		if (below || above) {
			if (!own) own = meet_bounds(i, std::nullopt, true);
			if (own->empty || (below && own->range.lo.is_zero())
				|| (above && own->range.hi == top)) return false;
		}
		const static_range at{ below ? own->range.lo : modular_word(width),
			above ? own->range.hi : top };
		return form_range(f, [&](tref v) {
			return tau::subtree_equals(v, x) ? at : var_range(v);
		}).has_value();
	};
	// FM reads its group, the form `x`'s or one odd form's; beside a literal
	// with a direction the bounds are on the form `x`.
	const var_facts& f = facts(i);
	const var_ends& ve = ends_of(i);
	const std::optional<size_t> group = f.fm ? f.fm_group : ve.on_x;
	size_t next = 0;
	for (size_t k : vs[i].holders) {
		const std::span<const form_end> run = ve.run(next, k);
		// A literal whose form cancels `x` takes `x ← 0`.
		if (cs[k].c == nullptr || cs[k].r.of(x).empty()) continue;
		// A literal with an end in the group is a bound: asked for a
		// direction, it could rest on its own bound.
		const form_end* b = var_ends::end_in(run, group);
		if (!b) {
			r.literals.push_back(k);
			continue;
		}
		std::vector<fm_bound>& bs = b->lower ? r.lowers : r.uppers;
		(b->lower ? a.lowers : a.uppers).push_back({ &other_side(*b),
			bs.size(), b->strict });
		bs.push_back(*b);
		// A side end carries its form alone.
		if (!b->term) {
			const arith_form& d = other_side(*b);
			bs.back().term = arith_form_term<node>(scaled(form_rest{ &d,
				d.terms.size() }, one), type);
		}
		(b->lower ? r.lower_at : r.upper_at).push_back(b);
	}
	if (r.literals.empty()) return r;
	// Read after every bound: LOCAL's certificates are bounds.
	std::optional<direction> dir;
	std::vector<std::vector<local_anchors::anchor>> anchors;
	for (size_t k : r.literals) {
		a.anchors.clear();
		const std::optional<direction> d =
			literal_direction<node>(cs[k].r, x, a);
		if (!d || (dir && *d != *dir)) return std::nullopt;
		dir = d;
		anchors.push_back(std::move(a.anchors));
	}
	r.up = *dir == direction::up;
	// DOWN literals are taken at the lower ends, UP ones at the upper ends.
	const bool below = !r.up;
	const std::vector<fm_bound>& side = r.up ? r.uppers : r.lowers;
	const std::vector<const form_end*>& at = r.up ? r.upper_at : r.lower_at;
	// With no bound on its side, the instance is at the type's end, the
	// terminal, against which the hooks fold `min` and `max`.
	trefs ends;
	for (const fm_bound& b : side) ends.push_back(end_of(b));
	if (ends.empty()) ends.push_back(r.up ? tau::_1(type) : tau::_0(type));
	auto on_side = [below](const local_anchors::anchor& n) {
		return n.below == below; };
	auto end_at = [&](const local_anchors::anchor& n) {
		return n.after ? ends[*n.at] : side[*n.at].term; };
	// LOCAL BY RANGE's anchor end at the end of each bound: the constant
	// meet where that end lies past it, else none.
	trefs meets;
	if (std::ranges::any_of(anchors, [&](const auto& ns) {
		return std::ranges::any_of(ns, [&](const local_anchors::anchor& n) {
			return on_side(n) && !n.at; }); }))
		for (const form_end* b : at) {
			const modular_word c = *end_bound(*b);
			const modular_word& m = below ? own->range.lo : own->range.hi;
			meets.push_back((below ? c < m : m < c) ? constant(m) : nullptr);
		}
	// A literal anchored on this side has its direction from its anchor ends
	// there on: each end is CLAMPED by them, the end's own left out.
	for (size_t j = 0; j < r.literals.size(); ++j) {
		trefs& inst = r.ends.emplace_back(ends);
		for (size_t b = 0; b < side.size(); ++b) {
			auto own_end = [&](tref t) {
				return std::ranges::any_of(anchors[j],
					[&](const local_anchors::anchor& n) {
						return on_side(n) && n.at == b
							&& tau::subtree_equals(end_at(n), t); });
			};
			trefs clamps;
			for (const local_anchors::anchor& n : anchors[j]) {
				if (!on_side(n) || n.at == b) continue;
				const tref t = n.at ? end_at(n) : meets[b];
				if (t == nullptr || own_end(t) || std::ranges::any_of(clamps,
					[t](tref c) { return tau::subtree_equals(c, t); }))
					continue;
				clamps.push_back(t);
				inst[b] = r.up ? build_bf_min<node>(inst[b], t)
					: build_bf_max<node>(inst[b], t);
			}
		}
	}
	// THE WIDTH RULE on each instance, which merges a literal and a bound.
	// A pair atom compares two ends as they stand, nesting neither.
	for (size_t b = 0; b < side.size(); ++b)
		for (size_t j = 0; j < r.literals.size(); ++j)
			if (!merge_admitted<node>(cs[r.literals[j]].c,
				cs[at[b]->conjunct].c, x, r.ends[j][b])) return std::nullopt;
	return r;
}

template <NodeType node>
bool part_isolation<node>::monotone_move(size_t i) {
	const std::optional<monotone_reading> r = read_monotone(i);
	if (!r) return false;
	const tref x = xs[i];
	trefs out;
	for (tref a : fm_bounds(r->lowers, r->uppers))
		out.push_back(simplify_atom<node>(a, regime::backed));
	// One conjunct per instance: a joined one reads its variables as unread.
	for (size_t b = 0; !r->ends.empty() && b < r->ends.front().size(); ++b)
		for (size_t j = 0; j < r->literals.size(); ++j)
			out.push_back(subst_var<node>(cs[r->literals[j]].c, x,
				r->ends[j][b], regime::backed));
	replace_holders(i, out);
	return true;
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
auto part_isolation<node>::arm_wise(size_t i, size_t k,
	const width_guard<node>& g) -> std::optional<arm_rows>
{
	using tau = tree<node>;
	const tref x = xs[i];
	const std::optional<arith_lattice> m = arith_lattice_of<node>(g.t, type);
	if (!m) return std::nullopt;
	const width_guard<node> gs(x, m->a), gt(x, m->b);
	if (!gs.affine || !gt.affine) return std::nullopt;
	// THE WIDTH GUARD's rule on the literal `c` rewritten by `p`'s witness.
	auto fits = [x](tref c, const width_guard<node>& p) {
		return !p.arithmetic || width_admitted(get_free_vars<node>(c).size(),
			detail::rewritten_width<node>(c, x, p.t));
	};
	// No bound anchors a direction: LOCAL BY RANGE reads `x` at `[0, F]`,
	// then at the hull of the arms, which holds `μ` and both arms.
	local_anchors a;
	std::optional<static_range> at_hull;
	auto in_copy = [&](const arith_form& f, const static_range& at) {
		return form_range(f, [&](tref v) {
			return tau::subtree_equals(v, x) ? at : var_range(v);
		}).has_value();
	};
	a.one_copy = [&](const arith_form& f, bool below, bool above) {
		if (below || above) return false;
		if (in_copy(f, full())) return true;
		if (!at_hull) at_hull = hull(*m);
		return *at_hull != full() && in_copy(f, *at_hull);
	};
	auto bare = [x](const arith_form& f, const modular_word& c) {
		return f.terms.size() == 1 && f.terms[0].m.size() == 1
			&& f.terms[0].c == c && is_bare<node>(f.terms[0].m[0], x);
	};
	const direction spread = m->is_min ? direction::up : direction::down;
	arm_rows r{ *m, {} };
	for (size_t h : vs[i].holders) {
		const read_conjunct<node>& e = cs[h];
		if (e.c == nullptr || h == k) continue;
		if (!e.r.is_order_atom() && !e.r.is_equation()) return std::nullopt;
		const std::span<const occurrence> os = e.r.of(x);
		// A WHOLE SIDE: `x` or `x′` against a side free of `x`, or a BOUNDARY
		// equation; any other ring-linear equation has no direction.
		bool whole = os.empty();
		if (!whole && e.order) {
			const arith_form& f = e.r.form(os[0].side);
			whole = os.size() == 1 && ((bare(f, one) && f.constant.is_zero())
				|| (bare(f, top) && f.constant == top));
		} else if (!whole && os[0].kind == occurrence_kind::ring_linear) {
			const arith_form& p = e.r.form(0);
			const bool up = bare(p, one);
			if (!up && !bare(p, top)) return std::nullopt;
			const modular_word at = up ? -p.constant : p.constant;
			if (!at.is_zero() && at != top) return std::nullopt;
			whole = true;
		}
		if (!whole) {
			a.summed = false;
			const std::optional<direction> d =
				literal_direction<node>(e.r, x, a);
			if (!d) return std::nullopt;
			if (*d == spread) {
				if (!fits(e.c, gs) || !fits(e.c, gt)) return std::nullopt;
				r.halves.push_back(h);
				continue;
			}
			// KEPT WHOLE: no `⊞` on the path to `x`.
			if (a.summed) return std::nullopt;
		}
		if (!fits(e.c, g)) return std::nullopt;
	}
	return r;
}

template <NodeType node>
bool part_isolation<node>::solve(size_t i, size_t k, const occurrence& o) {
	const tref x = xs[i];
	const modular_word a = cs[k].r.coefficient(o);
	const tref w = arith_form_term<node>(scaled(cs[k].r.rest(o),
		-a.inverse()), type);
	const width_guard<node> g(x, w);
	if (!admitted(i, k, g, true)) return false;
	const bool unit = a == one || a == top;
	const std::optional<arm_rows> rows = unit && !g.affine
		? arm_wise(i, k, g) : std::nullopt;
	// The ALL pass leaves the part's own atoms unguarded, so a SOLVE that
	// the SAFE pass would refuse there is an unsafe move.
	const bool safe = unit && (rows || admitted(i, k, g, false));
	if (!safe && moves == move_set::safe) return false;
	if (!safe) unsafe_fired = true;
	// The one-point rule: `e`'s image is `T`.
	const std::vector<size_t> hs = vs[i].holders;
	drop(k);
	size_t next = 0;
	for (size_t h : hs) {
		const tref c = cs[h].c;
		if (c == nullptr) continue;
		if (rows && next < rows->halves.size() && rows->halves[next] == h) {
			++next;
			drop(h);
			for (tref arm : { rows->m.a, rows->m.b }) {
				add(subst_var<node>(c, x, arm, regime::backed));
				if (unsat) return true;
			}
			continue;
		}
		replace(h, subst_var<node>(c, x, w, regime::backed));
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
		replace(h, subst_var<node>(cs[h].c, x, mask, regime::backed));
		if (unsat) return true;
	}
	unsafe_fired = moved = true;
	return true;
}

template <NodeType node>
bool part_isolation<node>::multiple(size_t i) {
	using kind = occurrence_kind;
	const tref x = xs[i];
	const var_facts& f = facts(i);
	const size_t k = *f.equation, v = f.valuation;
	const read_conjunct<node>& e = cs[k];
	const modular_word a = e.r.coefficient(f.equation_at);
	// Copied out: a rewrite below may move the readings.
	const arith_form q = scaled(e.r.rest(f.equation_at), one);
	const form_rest whole_q{ &q, q.terms.size() };
	const tref t = arith_form_term<node>(q, type);
	const modular_word ui = a.shr(v).inverse(), mod = one.shl(width - v);
	// `−(c ≫ v)·u⁻¹` is fixed modulo `2ⁿ⁻ᵛ` alone and every representative
	// is exact under `e`: the one of least magnitude keeps the term small.
	auto multiplier = [&](const modular_word& c) {
		const modular_word m = -(c.shr(v) * ui);
		const modular_word r = m - m.shr(width - v).shl(width - v);
		return one.shl(width - v - 1) < r ? r - mod : r;
	};
	auto term = [this](const arith_form& s) {
		return arith_form_term<node>(s, type); };
	// Each rewritten literal with its image, and the holders whose form
	// cancels `x`; any other occurrence is the RESIDUE.
	std::vector<std::pair<size_t, tref>> images;
	trefs rewritten;
	std::vector<size_t> cancelled;
	bool residue = false;
	for (size_t h : vs[i].holders) {
		if (h == k) continue;
		const read_conjunct<node>& c = cs[h];
		const std::span<const occurrence> os = c.r.of(x);
		if (os.empty()) {
			cancelled.push_back(h);
			continue;
		}
		std::array<tref, 2> sides = c.sides;
		bool hit = false;
		for (const occurrence& o : os) {
			if ((o.kind != kind::ring_linear && o.kind != kind::scaled)
				|| c.r.coefficient(o).valuation() < v)
			{
				residue = true;
				continue;
			}
			hit = true;
			const arith_form mq = scaled(whole_q,
				multiplier(c.r.coefficient(o)));
			const arith_form rest = scaled(c.r.rest(o), one);
			const arith_signed_form parts[] = { { &mq, false },
				{ &rest, false } };
			sides[o.side] = term(arith_form_sum<node>(parts));
		}
		if (!hit) continue;
		// An equation's form is its difference, spelled against `0`.
		tref m = c.order ? build_bf_lt<node>(sides[0], sides[1])
			: build_bf_eq<node>(sides[0], constant(modular_word(width)));
		if (c.r.negated()) m = build_wff_neg<node>(m);
		rewritten.push_back(atom_of<node>(c.c));
		images.emplace_back(h, simplify_atom<node>(m, regime::backed));
	}
	if (!images.empty()) {
		// A mixed order atom keeps `x`, one variable the guard's width does
		// not count; with a residue the SAFE pass takes no multiple anyway.
		const modular_word p = one.shl(v);
		const bool safe = !residue && (a == p || a == -p)
			&& width_guard<node>(x, t).admits(rewritten);
		if (!safe && moves == move_set::safe) return false;
		if (!safe) unsafe_fired = true;
		for (const auto& [h, m] : images) {
			replace(h, m);
			if (unsat) return true;
		}
	}
	if (residue) return false;
	// PROP 3: `∃x.e` is `2ⁿ⁻ᵛ·q = 0`, or `t·M_v = 0` for a plain Boolean
	// `q` or `−q`, whose low zero bits are those of `q`.
	auto plain = [](tref s) {
		return !holds_anywhere<node>(s, is_non_boolean_term<node>); };
	tref b = plain(t) ? t : nullptr;
	if (!b) {
		const tref n = term(scaled(whole_q, top));
		if (plain(n)) b = n;
	}
	const tref exists = simplify_atom<node>(build_bf_eq<node>(b
		? build_bf_and<node>(b, low(v))
		: term(scaled(whole_q, mod)), constant(modular_word(width))),
		regime::backed);
	for (size_t h : cancelled) {
		cancel(h, x);
		if (unsat) return true;
	}
	drop(k);
	add(exists);
	vs[i].in_X = false;
	moved = true;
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
	const std::vector<size_t> hs = vs[i].holders;
	for (size_t h : hs) {
		replace(h, subst_var<node>(cs[h].c, x, t, regime::backed));
		if (unsat) return;
	}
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
	for (size_t h : hs) {
		if (cs[h].c == nullptr) continue;
		if (cancels(h)) cancel(h, x);
		else replace(h, simplify_atom<node>(rewriter::replace<node>(
			cs[h].c, image), regime::backed));
		if (unsat) return;
	}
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
tref part_isolation<node>::range_bound(tref n, tref x) {
	using tau = tree<node>;
	const tau& t = tau::get(n);
	if (!t.is(tau::bf)) return nullptr;
	const tau& a = t[0];
	const bool min = a.is(tau::bf_min), max = a.is(tau::bf_max);
	if (!min && !max && !a.is(tau::bf_shr) && !a.is(tau::bf_div)
		&& !a.is(tau::bf_mod)) return nullptr;
	const tref l = tau::trim_right_sibling(a.first());
	const tref r = tau::trim_right_sibling(a.second());
	auto not_lt = [](tref u, tref w) {
		return build_wff_neg<node>(build_bf_lt<node>(u, w)); };
	if (min || max) {
		const bool left = free_in<node>(l, x);
		if (left == free_in<node>(r, x)
			|| !range_operand<node>(left ? l : r, x)) return nullptr;
		const tref t2 = left ? r : l;
		return min ? not_lt(t2, term_of_var(x)) : not_lt(term_of_var(x), t2);
	}
	if (!free_in<node>(l, x) || !range_operand<node>(l, x)) return nullptr;
	const auto bits = pack_modular_bits<node>(type, r);
	if (!bits) return nullptr;
	const tref xt = term_of_var(x);
	// The ends are built from constants, for the hooks to fold.
	if (a.is(tau::bf_shr))
		return not_lt(build_bf_shr<node>(constant(top), r), xt);
	// `x / 0` and `x % 0` take the algebra's convention.
	if (modular_word::from_bits(*bits).is_zero()) return nullptr;
	if (a.is(tau::bf_div))
		return not_lt(build_bf_div<node>(constant(top), r), xt);
	return build_bf_lt<node>(xt, r);
}

template <NodeType node>
bool part_isolation<node>::inside_range_term(tref n, tref x, tref& g,
	tref& bound, trefs& binders)
{
	using tau = tree<node>;
	using th = term_handle<node>;
	bool inside = true;
	// A backed term holds `x` as a decision variable, which is bare, or in
	// its leaves, each walked the same way.
	auto in_bdd = [&](bref r, bool leaf) {
		return inside = leaf ? inside_range_term(bdd::get_var_term(r), x, g,
			bound, binders) : !tau::subtree_equals(bdd::get_var(r), x);
	};
	auto visit = [&](tref m) {
		if (!inside) return false;
		const tau& t = tau::get(m);
		if (t.is(tau::variable)) {
			inside = !tau::subtree_equals(m, x);
			return false;
		}
		// Entered only when its body holds `x`, so a binder elsewhere in the
		// conjunct is never recorded.
		if (is_logical_or_functional_quant<node>(m))
			binders.push_back(tau::trim_right_sibling(t.first()));
		if (!t.is(tau::bf) && !t.is(tau::wff)) return true;
		if (!free_in<node>(m, x)) return false;
		if (!t.is(tau::bf)) return true;
		if (g ? tau::subtree_equals(m, g)
			: (bound = range_bound(m, x)) != nullptr)
		{
			if (!g) g = tau::trim_right_sibling(m);
			return false;
		}
		if (!th::is_bdd_backed(m)) return true;
		bdd::visit_nodes(th::convert_to_handle(m).get(), in_bdd);
		return false;
	};
	pre_order<node>(n).visit_unique(visit);
	return inside;
}

template <NodeType node>
bool part_isolation<node>::range_term(size_t i, range_move& mv) {
	if (!facts(i).range_read) return false;
	const tref x = xs[i];
	const var_ends& ve = ends_of(i);
	// The runs that may bound the operand, read once `g` is known.
	std::vector<size_t> bounds, others;
	size_t next = 0;
	for (size_t k : vs[i].holders) {
		const size_t start = next;
		if (ve.may_bound(ve.run(next, k))) bounds.push_back(start);
		else others.push_back(k);
	}
	mv = {};
	trefs binders;
	if (!std::ranges::all_of(others, [&](size_t k) {
			return inside_range_term(cs[k].c, x, mv.g, mv.bound, binders); })
		|| mv.g == nullptr)
	{
		mv = {};
		binders.clear();
		if (!form_term(i, others, mv, binders)) return false;
	}
	// A binder above a copy of `g` binding a variable of `g` would let the
	// bound take that variable out of its scope. Tested once `g` is fixed.
	if (std::ranges::any_of(get_free_vars<node>(mv.g), [&binders](tref v) {
		return std::ranges::any_of(binders, [v](tref b) {
			return tree<node>::subtree_equals(b, v); }); })) return false;
	// `t ∸ x` and `|x − E|` are not monotone in `x`.
	if (!bounds.empty() && mv.row && (*mv.row == form_row::kind::abs
		|| tau::get(mv.g)[0].is(tau::bf_max))) return false;
	return bounds.empty() || through_bounds(i, bounds, others, mv);
}

template <NodeType node>
bool part_isolation<node>::form_term(size_t i, std::span<const size_t> others,
	range_move& mv, trefs& binders)
{
	using tau = tree<node>;
	using kind = form_row::kind;
	const tref x = xs[i];
	for (size_t k : others) {
		const read_conjunct<node>& e = cs[k];
		// A literal equation is read on its difference, across `=`.
		if (e.r.is_equation() && holds_bare<node>(e.r.form(0), x)) {
			std::optional<arith_form> f = form_copy(e.r.form(0), x, mv);
			if (!f) return false;
			mv.differences.emplace_back(k, std::move(*f));
			continue;
		}
		if (!form_inside(e.c, x, mv, binders)) return false;
	}
	if (!mv.row) return false;
	const tref xt = term_of_var(x);
	auto not_lt = [](tref u, tref w) {
		return build_wff_neg<node>(build_bf_lt<node>(u, w)); };
	// The range of the renamed `x`, built through the hooks.
	switch (*mv.row) {
	case kind::monus:
		mv.bound = not_lt(tau::get(mv.g)[0].is(tau::bf_max) ? mv.t
			: build_bf_neg<node>(mv.t), xt);
		break;
	case kind::shift:
		mv.bound = not_lt(build_bf_sub<node>(constant(top),
			build_bf_shr<node>(constant(top), mv.t)), xt);
		break;
	case kind::abs:
		mv.bound = not_lt(build_bf_max<node>(mv.t,
			build_bf_neg<node>(mv.t)), xt);
		break;
	}
	return true;
}

template <NodeType node>
bool part_isolation<node>::form_inside(tref n, tref x, range_move& mv,
	trefs& binders)
{
	using tau = tree<node>;
	using th = term_handle<node>;
	bool inside = true;
	auto in_bdd = [&](bref r, bool leaf) {
		return inside = leaf ? form_inside(bdd::get_var_term(r), x, mv,
			binders) : !tau::subtree_equals(bdd::get_var(r), x);
	};
	auto visit = [&](tref m) {
		if (!inside) return false;
		const tau& t = tau::get(m);
		if (t.is(tau::variable)) {
			inside = !tau::subtree_equals(m, x);
			return false;
		}
		if (is_logical_or_functional_quant<node>(m))
			binders.push_back(tau::trim_right_sibling(t.first()));
		if (!t.is(tau::bf) && !t.is(tau::wff)) return true;
		if (!free_in<node>(m, x)) return false;
		if (!t.is(tau::bf)) return true;
		if (th::is_bdd_backed(m)) {
			bdd::visit_nodes(th::convert_to_handle(m).get(), in_bdd);
			return false;
		}
		if (!is_arith_form_operator<node>(t[0].get_type())) return true;
		// The topmost sum holding the monomial `x`; below one holding `x`
		// only inside its atoms the walk goes on.
		const arith_form* f = arith_form_of<node>(m);
		if (!f || !holds_bare<node>(*f, x)) return true;
		std::optional<arith_form> nf = form_copy(*f, x, mv);
		if (!nf) inside = false;
		else mv.sums.emplace_back(tau::trim_right_sibling(m), std::move(*nf));
		return false;
	};
	pre_order<node>(n).visit_unique(visit);
	return inside;
}

template <NodeType node>
std::optional<arith_form> part_isolation<node>::form_copy(const arith_form& f,
	tref x, range_move& mv) const
{
	using tau = tree<node>;
	// The monomial `x` and the one other monomial holding `x`.
	std::optional<size_t> bare, at;
	for (size_t j = 0; j < f.terms.size(); ++j) {
		const arith_monomial& m = f.terms[j].m;
		if (std::ranges::none_of(m, [x](tref a) { return free_in<node>(a, x); }))
			continue;
		if (!bare && m.size() == 1 && is_bare<node>(m[0], x)) bare = j;
		else if (!at) at = j;
		else return std::nullopt;
	}
	if (!bare || !at) return std::nullopt;
	const arith_summand& sx = f.terms[*bare];
	const tref l = f.terms[*at].m[0];
	const bool max = tau::get(l).child_is(tau::bf_max);
	const modular_word k = max ? -sx.c : sx.c;
	std::optional<form_row> r = form_row_of<node>(f, *at, sx.m[0], k);
	if (!r) return std::nullopt;
	const tref t = is_bare<node>(r->a, x) ? r->b : r->a;
	if (free_in<node>(t, x) || std::ranges::any_of(r->rest.terms,
		[x](const arith_summand& s) {
			return std::ranges::any_of(s.m, [x](tref a) {
				return free_in<node>(a, x); }); })) return std::nullopt;
	// Every form shows one row, its operator and its operand.
	if (!mv.row) mv.row = r->row, mv.g = tau::trim_right_sibling(l), mv.t = t;
	else if (*mv.row != r->row || max != tau::get(mv.g).child_is(tau::bf_max)
		|| !tau::subtree_equals(t, mv.t)) return std::nullopt;
	arith_form kx{ modular_word(width) };
	kx.terms.push_back({ sx.m, k });
	const arith_signed_form parts[] = { { &r->rest, false }, { &kx, false } };
	return arith_form_sum<node>(parts);
}

template <NodeType node>
bool part_isolation<node>::through_bounds(size_t i,
	std::span<const size_t> bounds, std::span<const size_t> others,
	range_move& mv)
{
	using tau = tree<node>;
	const tref x = xs[i], g = mv.g;
	const tau& op = tau::get(g)[0];
	// A form-level row maps through `x ⊟ g`, with no conjunctive side.
	const bool form = mv.row.has_value();
	const bool min = !form && op.is(tau::bf_min);
	const bool max = !form && op.is(tau::bf_max);
	// `x % c` is not monotone.
	if (op.is(tau::bf_mod)) return false;
	// STAND-BACK: the split takes `g` out, a whole side leaving `x` in plain
	// bounds, with no lattice end.
	auto split_reads = [&](size_t k) {
		const read_conjunct<node>& e = cs[k];
		if (e.r.is_equation()) {
			const std::optional<split_row> r = row_of(e, 0);
			return r && tau::subtree_equals(r->mu, g);
		}
		if (!e.r.is_order_atom()) return false;
		for (unsigned char s = 0; s < 2; ++s)
			if (const std::optional<split_row> r = row_of(e, s);
				r && tau::subtree_equals(r->mu, g))
					return !free_in<node>(e.sides[1 - s], x);
		// THE LIFT ROW at `g`, where the split takes it first, its cap
		// included.
		if (!lift_arms_max) return false;
		const std::optional<split_leaves> l = split_of(e, i, false);
		return l && l->first->lift && tau::subtree_equals(l->first->mu, g)
			&& !free_in<node>(e.sides[1 - l->first->side], x);
	};
	if ((min || max) && std::ranges::all_of(others, split_reads))
		return false;
	// And where THE MONOTONE MOVE applies with a literal with a direction,
	// its width rule included: it leaves the same atoms without the range
	// bound's pair.
	if (const std::optional<monotone_reading> m = read_monotone(i);
		m && !m->literals.empty()) return false;
	const tref l = tau::trim_right_sibling(op.first());
	const tref r = tau::trim_right_sibling(op.second());
	const bool left = free_in<node>(l, x);
	// The operand: `x`, bounded as FM reads it, or a bijection, bounded by
	// order literals on its form; a ring sum's are not read.
	const tref p = left ? l : r;
	std::optional<form_rest> on;
	if (!is_bare<node>(p, x)) {
		const arith_form* f = arith_form_of<node>(p);
		const std::optional<size_t> at = f
			? bijective_summand<node>(*f, x) : std::nullopt;
		if (!at) return false;
		on = form_rest{ f, *at };
	}
	// `g[p ← e]`, built through the hooks, which fold constants.
	auto mapped = [&](tref e) {
		const tref m = tau::get(tau::bf, tau::get(op.value.nt, left ? e : l,
			left ? r : e));
		return form ? build_bf_sub<node>(e, m) : m;
	};
	auto value = [this](tref t) -> std::optional<modular_word> {
		const auto bits = pack_modular_bits<node>(type, t);
		if (!bits) return std::nullopt;
		return modular_word::from_bits(*bits);
	};
	auto lt = [](tref u, tref w) { return build_bf_lt<node>(u, w); };
	auto not_lt = [&lt](tref u, tref w) {
		return build_wff_neg<node>(lt(u, w)); };
	const tref xt = term_of_var(x);
	const size_t g_width = get_free_vars<node>(g).size();
	// The group of the operand's form, compared as `same_form` compares.
	const var_ends& ve = ends_of(i);
	std::optional<size_t> on_p = on ? std::nullopt : ve.on_x;
	for (size_t h = 0; on && h < ve.groups.size() && !on_p; ++h)
		if (const std::optional<size_t> f = ve.groups[h].representative;
			f && ve.groups[h].written) {
			const form_end& b = ve.ends[*f];
			const form_rest rest = cs[b.conjunct].r.rest(b.at);
			if (cs[b.conjunct].r.coefficient(b.at) == on->f->terms[on->skip].c
				&& rest.constant() == on->constant()
				&& same_summands<node>(rest, *on)) on_p = h;
		}
	std::vector<fm_bound> lowers, uppers, lone_lowers, lone_uppers;
	bool kept = false, enum_cost = false;
	for (size_t j : bounds) {
		// A bijection is bounded by order literals on its form alone.
		const std::span<const form_end> run = ve.run(j, ve.ends[j].conjunct);
		const auto n = std::ranges::find_if(run, [&](const form_end& m) {
			return on_p == m.group
				&& (!on || m.read == end_spelling::written); });
		if (n == run.end()) return false;
		const form_end& b = *n;
		const size_t k = b.conjunct;
		(b.lower ? lowers : uppers).push_back(b);
		const tref m = mapped(end_of(b));
		const bool folded = value(m).has_value();
		// On the conjunctive side `x ≤ min(υ*, t)` is `x ≤ υ* ∧ x ≤ t`.
		if (!folded && (b.lower ? max : min)) {
			kept = true;
			// A bound on a bijection is rewritten with `x` for the operand.
			if (on) {
				mv.replaced.push_back(k);
				mv.atoms.push_back(b.lower
					? b.strict ? lt(b.term, xt) : not_lt(xt, b.term)
					: b.strict ? lt(xt, b.term) : not_lt(b.term, xt));
			}
			continue;
		}
		if (!folded) {
			const tref c = cs[k].c;
			if (!width_admitted(std::max(get_free_vars<node>(c).size(),
				g_width), detail::rewritten_width<node>(c, x, g)))
					return false;
			enum_cost = enum_cost || value(b.term).has_value();
		}
		mv.replaced.push_back(k);
		mv.atoms.push_back(b.lower ? not_lt(xt, m) : not_lt(m, xt));
		(b.lower ? lone_lowers : lone_uppers).push_back(b);
	}
	if (enum_cost && enumerable(i)) return false;
	const bool pairs = !lowers.empty() && !uppers.empty();
	const trefs guards = pairs ? fm_bounds(lowers, uppers)
		: fm_bounds(lone_lowers, lone_uppers);
	mv.atoms.insert(mv.atoms.end(), guards.begin(), guards.end());
	// The range bound lies on the conjunctive side of `min` and `max`, on
	// the upper one of `≫` and `/`; a mapped end there implies it.
	if (!(max ? lowers : uppers).empty() && !kept) mv.bound = nullptr;
	return true;
}

template <NodeType node>
bool part_isolation<node>::range_rename(size_t i) {
	using tau = tree<node>;
	range_move mv;
	if (!range_term(i, mv)) return false;
	const tref x = xs[i];
	for (size_t k : mv.replaced) drop(k);
	moved = true;
	const tref xt = term_of_var(x);
	const typename tau::descent_guard guard = holding<node>(x);
	const std::vector<size_t> hs = vs[i].holders;
	auto term = [this](const arith_form& f) {
		return arith_form_term<node>(scaled({ &f, f.terms.size() }, one),
			type);
	};
	subtree_map<node, tref> image;
	for (const auto& [n, f] : mv.sums) image.emplace(n, term(f));
	auto d = mv.differences.begin();
	bool progress = false;
	for (size_t h : hs) {
		if (cs[h].c == nullptr) continue;
		tref m;
		if (d != mv.differences.end() && d->first == h) {
			// As THE MULTIPLE rebuilds its literals.
			m = build_bf_eq<node>(term(d++->second),
				constant(modular_word(width)));
			if (cs[h].r.negated()) m = build_wff_neg<node>(m);
			m = simplify_atom<node>(m, regime::backed);
		} else m = mv.row
			? subst_term<node>(cs[h].c, image, regime::backed, guard)
			: subst_term<node>(cs[h].c, mv.g, xt, regime::backed, guard);
		progress = progress || !tau::subtree_equals(m, cs[h].c);
		replace(h, m);
		if (unsat) return true;
	}
	// In the same move: COUNT, run next, must not count over the uncut
	// domain.
	if (mv.bound) mv.atoms.push_back(mv.bound);
	for (tref a : mv.atoms) {
		add(simplify_atom<node>(a, regime::backed));
		if (unsat) break;
	}
	// The repeat at the turn ends only while each firing removes a copy.
	return progress;
}

template <NodeType node>
bool part_isolation<node>::pair_inside(tref n, pair_reading& r) {
	using tau = tree<node>;
	using th = term_handle<node>;
	bool inside = true;
	auto neither = [&r](tref v) {
		return !tau::subtree_equals(v, r.x) && !tau::subtree_equals(v, r.y);
	};
	auto in_bdd = [&](bref b, bool leaf) {
		return inside = leaf ? pair_inside(bdd::get_var_term(b), r)
			: neither(bdd::get_var(b));
	};
	auto visit = [&](tref m) {
		if (!inside) return false;
		const tau& t = tau::get(m);
		if (t.is(tau::variable)) {
			inside = neither(m);
			return false;
		}
		if (!t.is(tau::bf) && !t.is(tau::wff)) return true;
		if (!free_in<node>(m, r.x) && !free_in<node>(m, r.y)) return false;
		if (!t.is(tau::bf)) return true;
		if (const std::optional<arith_lattice> l = arith_lattice_of<node>(m,
			type); l && ((is_bare<node>(l->a, r.x) && is_bare<node>(l->b, r.y))
				|| (is_bare<node>(l->a, r.y) && is_bare<node>(l->b, r.x))))
		{
			r.copies.emplace(tau::trim_right_sibling(m),
				l->is_min ? r.first : r.second);
			return false;
		}
		if (th::is_bdd_backed(m)) {
			bdd::visit_nodes(th::convert_to_handle(m).get(), in_bdd);
			return false;
		}
		// A maximal sum is read on its form.
		if (t[0].is(tau::bf_add) || t[0].is(tau::bf_sub)) {
			const arith_form* f = arith_form_of<node>(m);
			inside = f && pair_form(*f, r);
			return false;
		}
		return true;
	};
	pre_order<node>(n).visit_unique(visit);
	return inside;
}

template <NodeType node>
bool part_isolation<node>::pair_form(const arith_form& f, pair_reading& r) {
	std::optional<modular_word> kx, ky;
	for (const arith_summand& s : f.terms)
		for (tref a : s.m) {
			const bool is_x = is_bare<node>(a, r.x);
			if (is_x || is_bare<node>(a, r.y)) {
				if (s.m.size() != 1) return false;
				(is_x ? kx : ky) = s.c;
			} else if (!pair_inside(a, r)) return false;
		}
	// `k·x + k·y` is a function of `{min(x, y), max(x, y)}`.
	return kx == ky;
}

template <NodeType node>
void part_isolation<node>::pair_rename(size_t i) {
	using tau = tree<node>;
	const tref x = xs[i];
	// The partner `y`: the other operand of the first copy met.
	std::optional<size_t> partner;
	auto copy = [&](tref m) {
		const std::optional<arith_lattice> l = arith_lattice_of<node>(m, type);
		if (!l) return false;
		const tref o = is_bare<node>(l->a, x) ? l->b
			: is_bare<node>(l->b, x) ? l->a : nullptr;
		if (o == nullptr || !tau::get(o).child_is(tau::variable)) return false;
		const tref y = tau::trim(o);
		const size_t j = index(y);
		if (j == xs.size() || j == i || !tau::subtree_equals(xs[j], y)
			|| !vs[j].in_X) return false;
		partner = j;
		return true;
	};
	for (size_t k : vs[i].holders)
		if (cs[k].c && holds_anywhere<node>(cs[k].c, copy)) break;
	if (!partner) return;
	const size_t j = *partner;
	pair_reading r{ x, xs[j], term_of_var(xs[std::min(i, j)]),
		term_of_var(xs[std::max(i, j)]), {} };
	std::vector<size_t> hs;
	std::ranges::set_union(vs[i].holders, vs[j].holders,
		std::back_inserter(hs));
	for (size_t k : hs) {
		const read_conjunct<node>& e = cs[k];
		if (e.c == nullptr) continue;
		if (!e.r.is_equation()) {
			if (!pair_inside(e.c, r)) return;
			continue;
		}
		// A literal equation reads on its difference `p`; `x = y` is one as
		// a whole, which LATTICE EQUATIONS make of `max(x, y) = min(x, y)`.
		const arith_form& p = e.r.form(0);
		const bool same = p.terms.size() == 2 && p.constant.is_zero()
			&& (p.terms[0].c == one || p.terms[0].c == top)
			&& p.terms[1].c == -p.terms[0].c
			&& p.terms[0].m.size() == 1 && p.terms[1].m.size() == 1
			&& ((is_bare<node>(p.terms[0].m[0], r.x)
					&& is_bare<node>(p.terms[1].m[0], r.y))
				|| (is_bare<node>(p.terms[0].m[0], r.y)
					&& is_bare<node>(p.terms[1].m[0], r.x)));
		if (!same && !pair_form(p, r)) return;
	}
	moved = true;
	const typename tau::descent_guard guard = holding<node>(x);
	for (size_t h : hs) {
		if (cs[h].c == nullptr) continue;
		replace(h, subst_term<node>(cs[h].c, r.copies, regime::backed,
			guard));
		if (unsat) return;
	}
	add(simplify_atom<node>(build_wff_neg<node>(build_bf_lt<node>(r.second,
		r.first)), regime::backed));
}

template <NodeType node>
std::optional<typename part_isolation<node>::split_row>
	part_isolation<node>::row_of(const read_conjunct<node>& e,
		unsigned char s) const
{
	const bool neg = e.r.negated();
	const arith_form& f = e.r.form(e.r.is_order_atom() ? s : 0);
	// `f` as one lattice atom of coefficient `c`.
	auto lattice = [&](const modular_word& c) -> std::optional<split_row> {
		if (f.terms.size() != 1 || f.terms[0].m.size() != 1
			|| f.terms[0].c != c) return std::nullopt;
		const tref mu = f.terms[0].m[0];
		const std::optional<arith_lattice> m = arith_lattice_of<node>(mu,
			type);
		if (!m) return std::nullopt;
		return split_row{ mu, *m };
	};
	if (e.r.is_order_atom()) {
		// `μ′ < u` is `u′ < μ`, and `u < μ′` is `μ < u′`.
		const bool complement = f.constant == top;
		if (!complement && !f.constant.is_zero()) return std::nullopt;
		std::optional<split_row> r = lattice(complement ? top : one);
		if (!r) return r;
		r->complement = complement;
		r->left = (s == 0) != complement;
		r->side = s;
		if (r->m.is_min != (r->left == neg)) return std::nullopt;
		return r;
	}
	// `p = c·μ + d` is `μ = −d/c`, `c = ±1`.
	const bool minus = f.terms.size() == 1 && f.terms[0].c == top;
	std::optional<split_row> r = lattice(minus ? top : one);
	if (!r) return r;
	const modular_word at = minus ? f.constant : -f.constant;
	r->zero = at.is_zero();
	if ((!r->zero && at != top) || r->m.is_min != (r->zero == neg))
		return std::nullopt;
	return r;
}

template <NodeType node>
std::optional<typename part_isolation<node>::split_row>
	part_isolation<node>::distance_of(const arith_form& f) const
{
	const modular_word minus_two = -(one + one);
	for (size_t j = 0; j < f.terms.size(); ++j) {
		const arith_summand& a = f.terms[j];
		if (a.m.size() != 1 || a.c != minus_two) continue;
		const std::optional<arith_lattice> m = arith_lattice_of<node>(a.m[0],
			type);
		if (!m || !m->is_min) continue;
		const std::optional<form_row> r = form_row_of<node>(f, j, m->a, one);
		if (r && r->row == form_row::kind::abs && r->rest.terms.empty()
			&& r->rest.constant.is_zero()) return split_row{ a.m[0], *m };
	}
	return std::nullopt;
}

template <NodeType node>
std::optional<typename part_isolation<node>::split_row>
	part_isolation<node>::abs_row_of(const read_conjunct<node>& e) const
{
	if (!e.r.is_order_atom()) return std::nullopt;
	const bool neg = e.r.negated();
	if (!neg) {
		const arith_form& k = e.r.form(1);
		if (!k.terms.empty() || k.constant.is_zero()) return std::nullopt;
	}
	return distance_of(e.r.form(neg ? 1 : 0));
}

template <NodeType node>
template <typename Accept>
std::optional<typename part_isolation<node>::split_row>
	part_isolation<node>::lift_row_of(const read_conjunct<node>& e,
		unsigned char s, const Accept& accept)
{
	const arith_form& f = e.r.form(s);
	// A monus has a direction, and a distance is THE ABS ROW's.
	if (monus_of<node>(f) || distance_of(f)) return std::nullopt;
	const bool left = s == 0, neg = e.r.negated();
	auto var = [this](tref v) { return var_range(v); };
	for (size_t j = 0; j < f.terms.size(); ++j) {
		const arith_summand& a = f.terms[j];
		if (a.m.size() != 1) continue;
		const std::optional<arith_lattice> m = arith_lattice_of<node>(a.m[0],
			type);
		// `c × μ` orders its arms as `μ` does for `c ≤ 2ⁿ⁻¹`, reversed above.
		if (!m || (m->is_min == a.c.le_half()) != (left == neg)) continue;
		split_row r{ a.m[0], *m, left };
		r.side = s;
		if (!accept(r)) continue;
		// The certificate covers the arms: `μ` read at their hull.
		const std::pair<tref, static_range> at{ a.m[0], hull(*m) };
		if (!form_range(f, var, &at)) continue;
		r.lift.emplace(a.c, scaled(form_rest{ &f, j }, one));
		return r;
	}
	return std::nullopt;
}

template <NodeType node>
bool part_isolation<node>::split_into(const read_conjunct<node>& e,
	std::optional<size_t> p, bool protect, bool lift, split_leaves& l)
{
	using tau = tree<node>;
	if (e.c == nullptr || (!e.r.is_order_atom() && !e.r.is_equation()))
		return false;
	const bool neg = e.r.negated();
	auto in_scope = [&](tref mu) {
		if (p) return free_in<node>(mu, xs[*p]);
		return std::ranges::any_of(e.r.vars(), [this, mu](tref v) {
			return vs[index(v)].in_X && free_in<node>(mu, v); });
	};
	// A bare operand `y` of the block, untried, whose RANGE RENAME the split
	// would cost: the term is then `y`'s range term.
	auto protects = [&](const arith_lattice& m) {
		if (!p || !protect) return false;
		for (tref s : { m.a, m.b }) {
			if (!tau::get(s).child_is(tau::variable)) continue;
			const tref y = tau::trim(s);
			const size_t j = index(y);
			if (j == xs.size() || !tau::subtree_equals(xs[j], y)) continue;
			variable& v = vs[j];
			if (!v.in_X || v.tried) continue;
			if (v.rename_stale) {
				range_move mv;
				v.renamable = range_term(j, mv);
				v.rename_stale = false;
			}
			if (v.renamable) return true;
		}
		return false;
	};
	auto taken = [&](const split_row& r) {
		return in_scope(r.mu) && !protects(r.m); };
	auto lt = [](tref l, tref r) { return build_bf_lt<node>(l, r); };
	std::optional<split_row> row;
	trefs halves;
	if (e.r.is_order_atom()) {
		for (unsigned char s = 0; s < 2 && !row; ++s)
			if (std::optional<split_row> r = row_of(e, s); r && taken(*r))
				row = std::move(r);
		bool abs = false;
		if (!row) {
			row = abs_row_of(e);
			abs = row && taken(*row);
			if (!abs) row.reset();
		}
		for (unsigned char s = 0; s < 2 && lift && !row; ++s)
			row = lift_row_of(e, s, taken);
		if (!row) return false;
		if (abs) {
			const tref d = neg ? e.sides[0]
				: constant(e.r.form(1).constant - one);
			// `|s − t| ≤ d` is `s ∸ d ≤ t ∧ t ∸ d ≤ s`.
			for (auto [s, t] : { std::pair{ row->m.a, row->m.b },
				std::pair{ row->m.b, row->m.a } })
					halves.push_back(build_wff_neg<node>(lt(t,
						build_bf_sub<node>(s, build_bf_min<node>(s, d)))));
		} else {
			const tref u = row->complement
				? build_bf_neg<node>(e.sides[1 - row->side])
				: e.sides[1 - row->side];
			for (tref arm : { row->m.a, row->m.b }) {
				tref side = arm;
				if (row->lift) {
					const arith_form ca = arith_form_scaled(
						*arith_form_of<node>(arm), row->lift->first);
					const arith_signed_form parts[] = { { &ca, false },
						{ &row->lift->second, false } };
					side = arith_form_term<node>(arith_form_sum<node>(parts),
						type);
				}
				const tref a = row->left ? lt(side, u) : lt(u, side);
				halves.push_back(neg ? build_wff_neg<node>(a) : a);
			}
		}
	} else {
		row = row_of(e, 0);
		// The pins `max(s, t) = 0` and `min(s, t) = F` take no protection.
		if (!row || !in_scope(row->mu) || (neg && protects(row->m)))
			return false;
		// The order atoms BOUNDARY spells into the equation rows' halves.
		const tref zero_k = constant(modular_word(width));
		const tref top_k = constant(top);
		for (tref arm : { row->m.a, row->m.b })
			halves.push_back(row->zero
				? neg ? lt(zero_k, arm) : lt(arm, constant(one))
				: neg ? lt(arm, top_k)
				: build_wff_neg<node>(lt(arm, top_k)));
	}
	l.lifts += row->lift.has_value();
	if (!l.first) l.first = std::move(row);
	for (tref h : halves) {
		const tref m = tau::trim_right_sibling(simplify_atom<node>(h,
			regime::backed));
		if (tau::get(m).equals_T()) continue;
		if (tau::get(m).equals_F()) {
			l.unsat = true;
			return true;
		}
		read_conjunct<node> d(m, xs);
		if (!split_into(d, p, protect, lift, l)) l.out.push_back(std::move(d));
		if (l.unsat || (l.lifts && l.out.size() > lift_arms_max)) return true;
	}
	return true;
}

template <NodeType node>
auto part_isolation<node>::split_of(const read_conjunct<node>& e,
	std::optional<size_t> p, bool protect) -> std::optional<split_leaves>
{
	split_leaves l;
	if (!split_into(e, p, protect, lift_arms_max > 0, l)) return std::nullopt;
	if (l.unsat || !l.lifts || l.out.size() <= lift_arms_max) return l;
	l = split_leaves{};
	if (!split_into(e, p, protect, false, l)) return std::nullopt;
	return l;
}

template <NodeType node>
void part_isolation<node>::split_literal(size_t k, std::optional<size_t> p) {
	std::optional<split_leaves> l = split_of(cs[k], p, true);
	if (!l) return;
	drop(k);
	moved = true;
	if (l->unsat) {
		unsat = true;
		return;
	}
	for (read_conjunct<node>& d : l->out) if (fresh(d.c)) push(std::move(d));
}

template <NodeType node>
void part_isolation<node>::split_min_max(std::optional<size_t> p) {
	// Each literal's halves are split with it: those pushed at the end are
	// not walked again, and nothing here compacts the pivot's holders.
	if (p) for (size_t j = 0, n = vs[*p].holders.size(); j < n && !unsat; ++j)
		split_literal(vs[*p].holders[j], p);
	else for (size_t k = 0, n = cs.size(); k < n && !unsat; ++k)
		split_literal(k, p);
}

template <NodeType node>
void part_isolation<node>::isolate_variable(size_t i) {
	const bool all = moves == move_set::all;
	// FM, THE MONOTONE MOVE on bounds alone, on its own condition, ahead of
	// RENAME, which would re-spell a bound read through a spelling.
	if (facts(i).fm) {
		monotone_move(i);
		return;
	}
	bool checked = facts(i).re_check;
	if (all && checked) rename(i);
	if (unsat) return;
	var_facts f = facts(i);
	bool refused = false;
	if (f.equation) {
		const modular_word& a = cs[*f.equation].r.coefficient(f.equation_at);
		// The one-point rule needs no reading of the other occurrences:
		// `q` is free of `x`, two hits in one form being unreadable.
		if (f.valuation == 0 && (all || a == one || a == top)) {
			if (solve(i, *f.equation, f.equation_at)) return;
			refused = true;
		} else if (f.valuation > 0) {
			// COUNT reads every occurrence by its own test; the multiple
			// and PROP 3 only those they replace.
			if (f.count) count(i);
			if (unsat || multiple(i)) return;
			// The residue path reads the facts the multiple left.
			f = facts(i);
			checked = f.re_check;
			if (all && checked && !f.in_order)
				refused = !solve_mask(i, *f.equation, f.equation_at,
					f.valuation);
		}
	}
	if (checked && all && (!f.equation || refused)) convert(i, SIZE_MAX);
	// THE MONOTONE MOVE, FM included, whose condition RENAME's re-spelling
	// and CONVERT's BOUNDARY disequations can give; then WINDOW FM and
	// ANCHORED ENDS. Their own conditions stand in for RE_CHECK.
	if (unsat || monotone_move(i) || !window_fm_atoms_max) return;
	if (const std::optional<arc_reading> r = read_arcs(i, false);
		r && !pair_atoms(i, *r)) anchored_ends(i, *r);
}

template <NodeType node>
void part_isolation<node>::replace_holders(size_t i, const trefs& out) {
	const tref x = xs[i];
	vs[i].in_X = false;
	moved = true;
	const std::vector<size_t> hs = vs[i].holders;
	for (size_t h : hs) {
		if (cs[h].c == nullptr) continue;
		if (cs[h].r.of(x).empty()) cancel(h, x);
		else drop(h);
		if (unsat) return;
	}
	for (tref m : out) {
		add(m);
		if (unsat) return;
	}
}

template <NodeType node>
arith_form part_isolation<node>::bound(arith_form u, bool lower, bool strict)
	const
{
	if (strict) u.constant = u.constant + (lower ? one : top);
	return u;
}

template <NodeType node>
std::pair<arith_form, arith_form> part_isolation<node>::arc_of(
	const modular_word& a, const arith_form& t, const arith_form& lo,
	const arith_form& hi) const
{
	auto minus = [](const arith_form& p, const arith_form& q) {
		const arith_signed_form parts[] = { { &p, false }, { &q, true } };
		return arith_form_sum<node>(parts);
	};
	return { a == std::min(a, -a) ? minus(lo, t) : minus(t, hi),
		minus(hi, lo) };
}

template <NodeType node>
std::optional<arc_reading> part_isolation<node>::read_arcs(size_t i,
	bool mixed)
{
	using tau = tree<node>;
	using kind = occurrence_kind;
	const tref x = xs[i];
	const var_ends& ve = ends_of(i);
	// Per group, whether it holds a written upper end and a written lower.
	std::vector<std::array<bool, 2>> written(ve.groups.size());
	for (const form_end& n : ve.ends)
		if (n.read == end_spelling::written) written[n.group][n.lower] = true;
	auto partnered = [&written](const form_end& n) {
		return written[n.group][!n.lower]; };
	// Each holder with the end it enters by, if any, in content order: the
	// first pair of a group merges. `x` on both sides, its run starting with
	// its left and right side end, takes the side whose group holds a
	// written end of the other kind, the left first, else the left; read on
	// the groups alone, the choice does not hang on the order of the holders.
	std::vector<std::pair<size_t, const form_end*>> hs;
	size_t next = 0;
	for (size_t k : vs[i].holders) {
		const std::span<const form_end> run = ve.run(next, k);
		if (!cs[k].c) continue;
		const form_end* n = nullptr;
		if (cs[k].r.of(x).size() == 2 && !run.empty())
			n = &run[run.size() > 1 && !partnered(run[0])
				&& partnered(run[1])];
		else if (!run.empty() && run.front().read == end_spelling::written)
			n = &run.front();
		hs.emplace_back(k, n);
	}
	std::ranges::sort(hs, [this](const auto& a, const auto& b) {
		return subtree_less<node>{}(cs[a.first].c, cs[b.first].c); });
	// An arc's literals: an end, a merged lower and upper, each by its place
	// in `hs`, or a disequation.
	struct input {
		std::optional<size_t> lower, upper;
		size_t other = SIZE_MAX;
	};
	std::vector<input> in;
	std::vector<size_t> diseqs;
	arc_reading r;
	// Each group's first arc, which a pair merges into.
	std::vector<std::optional<size_t>> merged(ve.groups.size());
	for (size_t h = 0; h < hs.size(); ++h) {
		const auto [k, n] = hs[h];
		const read_conjunct<node>& e = cs[k];
		const std::span<const occurrence> os = e.r.of(x);
		if (os.empty()) continue;
		if (n) {
			std::optional<size_t>& g = merged[n->group];
			if (g && !(n->lower ? in[*g].lower : in[*g].upper))
				(n->lower ? in[*g].lower : in[*g].upper) = h;
			else {
				if (!g) g = in.size();
				in.push_back(n->lower ? input{ h, std::nullopt }
					: input{ std::nullopt, h });
			}
		} else if (os.size() == 1 && os[0].kind == kind::ring_linear
			&& e.r.negated() && e.r.coefficient(os[0]).valuation() == 0)
				diseqs.push_back(k);
		else if (mixed) r.others.push_back(k);
		else return std::nullopt;
	}
	for (size_t k : diseqs) in.push_back({ std::nullopt, std::nullopt, k });
	const arith_form zero{ modular_word(width) }, full{ top };
	auto plus = [](arith_form f, const modular_word& c) {
		f.constant = f.constant + c;
		return f;
	};
	auto term = [this](const arith_form& f) {
		return arith_form_term<node>(f, type); };
	auto emit = [&r](tref a) {
		r.guards.push_back(simplify_atom<node>(a, regime::backed)); };
	auto differs = [&](const arith_form& f, const modular_word& c) {
		emit(build_wff_neg<node>(build_bf_eq<node>(term(f), constant(c))));
	};
	// An end's other side after strictness, its guard emitted: a strict end
	// at the last value leaves none, which no arc spells.
	auto arc_end = [&](size_t h) {
		const form_end& n = *hs[h].second;
		const arith_form& f = other_side(n);
		arith_form u = scaled(form_rest{ &f, f.terms.size() }, one);
		if (n.strict) differs(u, n.lower ? top : modular_word(width));
		return bound(std::move(u), n.lower, n.strict);
	};
	r.arc.reserve(in.size());
	r.coefficient.reserve(in.size());
	r.literals.reserve(in.size());
	for (const input& h : in) {
		if (h.other == SIZE_MAX) {
			const form_end& n = *hs[h.lower ? *h.lower : *h.upper].second;
			const arith_form lo = h.lower ? arc_end(*h.lower) : zero;
			const arith_form hi = h.upper ? arc_end(*h.upper) : full;
			if (h.lower && h.upper) emit(build_wff_neg<node>(
				build_bf_lt<node>(term(hi), term(lo))));
			const read_conjunct<node>& e = cs[n.conjunct];
			const modular_word& a = e.r.coefficient(n.at);
			const arith_form t = scaled(e.r.rest(n.at), one);
			modular_word b = std::min(a, -a);
			// The start is the lower end's on `x ⊞ t`, the upper end's on
			// `t ⊟ x`.
			std::optional<size_t> first = h.lower, second = h.upper;
			if (!first || (second && a != b)) std::swap(first, second);
			r.literals.push_back({ hs[*first].first,
				second ? hs[*second].first : SIZE_MAX });
			r.arc.push_back(arc_of(a, t, lo, hi));
			r.non_unit = r.non_unit || b != one;
			r.coefficient.push_back(std::move(b));
			if (h.lower && h.upper && !r.arc.back().second.terms.empty()) {
				arc_reading::split_pair s{ r.arc.size() - 1,
					{ arc_of(a, t, lo, full), arc_of(a, t, zero, hi) } };
				if (*h.upper < *h.lower) std::swap(s.ends[0], s.ends[1]);
				r.split.push_back(std::move(s));
			}
			continue;
		}
		// Every value but `τ = −a⁻¹·q`.
		const read_conjunct<node>& e = cs[h.other];
		const occurrence& o = e.r.of(x)[0];
		r.diseq = true;
		r.literals.push_back({ h.other, SIZE_MAX });
		r.arc.emplace_back(plus(scaled(e.r.rest(o),
			-e.r.coefficient(o).inverse()), one), arith_form(top - one));
		r.coefficient.push_back(one);
	}
	// The pair test's sets, read off the cached sets.
	r.vars.resize(in.size());
	r.wide.assign(in.size(), 0);
	for (size_t a = 0; a < in.size(); ++a) {
		for (size_t k : r.literals[a]) {
			if (k == SIZE_MAX) continue;
			const trefs& fv = get_free_vars<node>(cs[k].c);
			r.wide[a] = std::max(r.wide[a], fv.size());
			for (tref v : fv)
				if (!tau::subtree_equals(v, x)) r.vars[a].push_back(v);
		}
		std::ranges::sort(r.vars[a], subtree_less<node>{});
		r.vars[a].erase(std::unique(r.vars[a].begin(), r.vars[a].end(),
			tau::subtree_equals), r.vars[a].end());
	}
	return r;
}

template <NodeType node>
bool part_isolation<node>::pair_atoms(size_t i, const arc_reading& r) {
	if (!window_fm_atoms_max || r.diseq || !r.others.empty()) return false;
	const size_t k = r.arc.size();
	const std::vector<modular_word>& b = r.coefficient;
	std::vector<modular_word> d;
	d.reserve(k);
	for (const auto& a : r.arc) {
		if (!a.second.terms.empty()) return false;
		d.push_back(a.second.constant);
	}
	// Two arcs, `j` a unit arc, always meet when `dᵢ ≥ bᵢ − 1` and
	// `bᵢ·dⱼ + dᵢ ≥ 2ⁿ − 1`: the guards alone, no pair atom to test.
	if (k == 2) {
		const size_t j = b[1] == one ? 1 : 0, s = 1 - j;
		if (b[j] == one && !(d[s] < b[s] - one)
			&& (!fits_word(b[s], d[j], d[s]) || b[s] * d[j] + d[s] == top))
		{
			replace_holders(i, r.guards);
			return true;
		}
	}
	// The window, a unit arc of least length `c`; `d ≥ b − 1` and
	// one arc at most with `b > 1`, else a remainder or a floor; at most
	// `2ⁿ − 1` each `bᵢ·c + dᵢ` and, off the window, `bᵢ·(c + dⱼ) + dᵢ`.
	auto window_fits = [&] {
		std::optional<size_t> w;
		for (size_t a = 0; a < k; ++a)
			if (b[a] == one && (!w || d[a] < d[*w])) w = a;
		if (!w) return false;
		const modular_word& c = d[*w];
		for (size_t a = 0; a < k; ++a) {
			if (a == *w) continue;
			if (d[a] < b[a] - one || !fits_word(b[a], c, d[a])) return false;
			for (size_t q = a + 1; q < k; ++q) {
				if (q == *w) continue;
				if (b[a] != one && b[q] != one) return false;
				const size_t j = b[q] == one ? q : a, s = j == q ? a : q;
				const modular_word m = c + d[j];
				if (m < c || !fits_word(b[s], m, d[s])) return false;
			}
		}
		return true;
	};
	if (!window_fits()) return false;
	// Each pair atom `¬(c < f)` as `f` and `c`. An atom on `P ⊞ k₁` merges
	// one on `P ⊞ k₂` when together they hold at most 2ⁿ + 1 points: as arcs
	// of `P` they then meet in one arc or none.
	std::vector<std::pair<arith_form, modular_word>> atoms;
	bool empty = false;
	auto merged = [&empty](std::pair<arith_form, modular_word>& e,
		const arith_form& f, const modular_word& c)
	{
		if (!same_summands<node>(e.first.terms, f.terms)
			|| e.second + c < c) return false;
		// The new arc's start, from the start of `e`.
		const modular_word off = e.first.constant - f.constant;
		if (!(e.second < off)) {
			e.second = std::min(e.second - off, c);
			e.first.constant = f.constant;
		} else if (!(c < -off)) e.second = std::min(e.second, off + c);
		else empty = true;
		return true;
	};
	for (size_t a = 0; a < k && !empty; ++a)
		for (size_t q = a + 1; q < k && !empty; ++q) {
			if (!r.admits<node>(a, q)) return false;
			// `bᵢ × sⱼ ⊟ sᵢ ⊞ bᵢ·dⱼ ≤ bᵢ·dⱼ + dᵢ`, `j` a unit arc, the
			// later one of two.
			const size_t j = b[q] == one ? q : a, s = j == q ? a : q;
			const modular_word& bi = b[s];
			const arith_form& sj = r.arc[j].first;
			std::optional<arith_form> scaled_sj;
			if (bi != one) scaled_sj = scaled(form_rest{ &sj,
				sj.terms.size() }, bi);
			const arith_signed_form parts[] = {
				{ scaled_sj ? &*scaled_sj : &sj, false },
				{ &r.arc[s].first, true } };
			arith_form f = arith_form_sum<node>(parts);
			const modular_word bd = bi * d[j];
			f.constant = f.constant + bd;
			// The static conditions keep `bᵢ·dⱼ + dᵢ` from wrapping; at
			// `2ⁿ − 1` the atom is `T`.
			const modular_word c = bd + d[s];
			if (c == top) continue;
			if (f.terms.empty()) {
				empty = c < f.constant;
				continue;
			}
			if (std::ranges::any_of(atoms, [&](auto& e) {
				return merged(e, f, c); })) continue;
			if (atoms.size() == window_fm_atoms_max) return false;
			atoms.emplace_back(std::move(f), c);
		}
	if (empty) {
		replace_holders(i, { _F<node>() });
		return true;
	}
	trefs out = r.guards;
	for (const auto& [f, c] : atoms)
		out.push_back(simplify_atom<node>(build_wff_neg<node>(
			build_bf_lt<node>(constant(c), arith_form_term<node>(f, type))),
			regime::backed));
	replace_holders(i, out);
	return true;
}

template <NodeType node>
bool part_isolation<node>::anchored_ends(size_t i, const arc_reading& r) {
	if (!window_fm_atoms_max || r.diseq || !r.others.empty()) return false;
	using arc = std::pair<arith_form, arith_form>;
	// Each arc and its `b`, a split pair as the arcs of its two ends.
	std::vector<std::pair<const arc*, const modular_word*>> as;
	auto split = r.split.begin();
	for (size_t a = 0; a < r.arc.size(); ++a)
		if (split != r.split.end() && split->arc == a) {
			for (const arc& e : split->ends)
				as.emplace_back(&e, &r.coefficient[a]);
			++split;
		} else as.emplace_back(&r.arc[a], &r.coefficient[a]);
	std::optional<size_t> w;
	for (size_t a = 0; a < as.size(); ++a)
		if (*as[a].second == one && as[a].first->second.terms.empty()
			&& (!w || as[a].first->second.constant
				< as[*w].first->second.constant)) w = a;
	if (!w) return false;
	const arith_form& sw = as[*w].first->first;
	const modular_word& c = as[*w].first->second.constant;
	bool start = true, end = true;
	for (size_t a = 0; a < as.size() && (start || end); ++a) {
		if (a == *w) continue;
		const auto& [s, d] = *as[a].first;
		const modular_word& b = *as[a].second;
		std::optional<arith_form> bsw;
		if (b != one) bsw = scaled(form_rest{ &sw, sw.terms.size() }, b);
		const arith_signed_form parts[] = { { bsw ? &*bsw : &sw, false },
			{ &s, true } };
		// `bⱼ × s_w ⊟ sⱼ`, and from it `sⱼ ⊞ dⱼ ⊟ bⱼ × s_w ⊟ bⱼ·c`.
		const arith_form k = arith_form_sum<node>(parts);
		const arith_signed_form back[] = { { &d, false }, { &k, true } };
		arith_form e = arith_form_sum<node>(back);
		e.constant = e.constant - b * c;
		start = start && k.terms.empty() && fits_word(b, c, k.constant);
		end = end && e.terms.empty() && fits_word(b, c, e.constant);
	}
	if (!start && !end) return false;
	// Anchored both ways, both ends are exact: the end, one fixed choice.
	arith_form p = sw;
	if (end) p.constant = p.constant + c;
	const tref x = xs[i], t = arith_form_term<node>(p, type);
	// One conjunct per literal: a joined one would read its variables as
	// unread and strand a sibling.
	trefs out;
	for (size_t h : vs[i].holders)
		if (cs[h].c && !cs[h].r.of(x).empty())
			out.push_back(subst_var<node>(cs[h].c, x, t, regime::backed));
	replace_holders(i, out);
	return true;
}

template <NodeType node>
template <typename Var>
std::optional<static_range> part_isolation<node>::form_range(
	const arith_form& f, const Var& var,
	const std::pair<tref, static_range>* fixed) const
{
	using tau = tree<node>;
	using kind = form_row::kind;
	auto is_fixed = [fixed](const arith_summand& s) {
		return fixed && s.m.size() == 1
			&& tau::subtree_equals(s.m[0], fixed->first);
	};
	// THE ROW TERM: the first FORM ROW the form holds every summand of.
	std::optional<form_row> row;
	modular_word k(width);
	for (size_t j = 0; j < f.terms.size() && !row; ++j) {
		const arith_summand& l = f.terms[j];
		if (l.m.size() != 1 || !tau::get(l.m[0]).is(tau::bf)) continue;
		const tau& op = tau::get(l.m[0])[0];
		const bool min = op.is(tau::bf_min), shift = op.is(tau::bf_shr);
		if (!min && !shift && !op.is(tau::bf_max)) continue;
		const tref a = tau::trim_right_sibling(op.first());
		const tref b = tau::trim_right_sibling(op.second());
		// Each operand with the `k` its row needs; ABS has two, `2k = −c`.
		const modular_word kc = op.is(tau::bf_max) ? l.c : -l.c;
		std::array<std::pair<tref, modular_word>, 4> tries{ {
			{ a, kc }, { b, kc }, { a, kc }, { a, kc } } };
		size_t n = shift ? 1 : 2;
		if (min && l.c.valuation() > 0) {
			tries[n++].second = kc.shr(1);
			tries[n++].second = kc.shr(1) + one.shl(width - 1);
		}
		for (size_t t = 0; t < n && !row; ++t) {
			std::optional<form_row> r = form_row_of<node>(f, j,
				tries[t].first, tries[t].second);
			if (!r) continue;
			// Every summand of `k·AF(s)`, and of `k·AF(t)` for ABS, cancels.
			size_t held = 1 + arith_form_of<node>(tries[t].first)->terms.size();
			if (r->row == kind::abs)
				held += arith_form_of<node>(r->b)->terms.size();
			if (r->rest.terms.size() + held != f.terms.size()
				|| (fixed && std::ranges::none_of(r->rest.terms, is_fixed)))
					continue;
			row = std::move(r);
			k = tries[t].second;
		}
	}
	// THE FORM RULE: the lower end `lo` and the span `w`, each coefficient
	// at its representative of least magnitude.
	const arith_form& rest = row ? row->rest : f;
	modular_word lo = rest.constant, w(width);
	bool fits = true;
	auto add = [&](const modular_word& c, const static_range& r) {
		const bool low = c.le_half();
		lo = lo + c * (low ? r.lo : r.hi);
		const std::optional<modular_word> p = (low ? c : -c).mul_exact(
			r.hi - r.lo);
		if (!p || *p + w < w) fits = false;
		else w = *p + w;
	};
	if (row) {
		const static_range s = term_range(row->a, var);
		auto monus = [](const modular_word& u, const modular_word& v) {
			return v < u ? u - v : modular_word(u.width()); };
		if (row->row == kind::shift) {
			const size_t j = *normalize_arith_detail::shift_amount(
				*arith_form_of<node>(row->b));
			add(k, { s.lo - s.lo.shr(j), s.hi - s.hi.shr(j) });
		} else {
			const static_range t = term_range(row->b, var);
			if (row->row == kind::monus)
				add(k, { monus(s.lo, t.hi), monus(s.hi, t.lo) });
			else add(k, { std::max(monus(s.lo, t.hi), monus(t.lo, s.hi)),
				std::max(monus(s.hi, t.lo), monus(t.hi, s.lo)) });
		}
	}
	for (size_t j = 0; j < rest.terms.size() && fits; ++j)
		add(rest.terms[j].c, is_fixed(rest.terms[j]) ? fixed->second
			: rest.terms[j].m.size() == 1
			? atom_range(rest.terms[j].m[0], var) : full());
	const modular_word hi = lo + w;
	if (!fits || hi < lo) return std::nullopt;
	return static_range{ lo, hi };
}

template <NodeType node>
template <typename Var>
static_range part_isolation<node>::atom_range(tref a, const Var& var) const {
	using tau = tree<node>;
	const tau& t = tau::get(a);
	if (t.child_is(tau::variable)) return var(tau::trim(a));
	if (!t.is(tau::bf) || term_handle<node>::is_bdd_backed(a)) return full();
	if (const std::optional<arith_lattice> l = arith_lattice_of<node>(a, type)) {
		const static_range p = term_range(l->a, var);
		const static_range q = term_range(l->b, var);
		if (l->is_min)
			return { std::min(p.lo, q.lo), std::min(p.hi, q.hi) };
		return { std::max(p.lo, q.lo), std::max(p.hi, q.hi) };
	}
	const tau& op = t[0];
	const bool shr = op.is(tau::bf_shr), div = op.is(tau::bf_div);
	if (!shr && !div && !op.is(tau::bf_mod)) return full();
	// `p / 0` and `p % 0` take the algebra's convention.
	const arith_form* c = arith_form_of<node>(op.second());
	if (!c || !c->terms.empty() || (!shr && c->constant.is_zero()))
		return full();
	const static_range p = term_range(op.first(), var);
	if (shr) {
		const size_t j = *normalize_arith_detail::shift_amount(*c);
		return { p.lo.shr(j), p.hi.shr(j) };
	}
	if (div) return { p.lo / c->constant, p.hi / c->constant };
	return { modular_word(width), std::min(p.hi, c->constant - one) };
}

template <NodeType node>
template <typename Var>
static_range part_isolation<node>::term_range(tref t, const Var& var) const {
	t = tree<node>::trim_right_sibling(t);
	if (term_handle<node>::is_bdd_backed(t)) return full();
	const arith_form* f = arith_form_of<node>(t);
	return f ? form_range(*f, var).value_or(full()) : full();
}

template <NodeType node>
auto part_isolation<node>::meet_bounds(size_t i, std::optional<size_t> skip,
	bool ends) -> bound_meet
{
	const var_ends& ve = ends_of(i);
	bound_meet m{ full() };
	for (const form_end& b : ve.ends) {
		if (ve.on_x != b.group || skip == b.conjunct
			|| (!ends && !other_side(b).terms.empty())) continue;
		m.upper = m.upper || !b.lower;
		const std::optional<modular_word> c = end_bound(b);
		if (!c) m.empty = true;
		else if (b.lower && m.range.lo < *c) m.range.lo = *c;
		else if (!b.lower && *c < m.range.hi) m.range.hi = *c;
	}
	m.empty = m.empty || m.range.hi < m.range.lo;
	return m;
}

template <NodeType node>
std::optional<modular_word> part_isolation<node>::end_bound(
	const form_end& n)
{
	const static_range end = form_range(other_side(n),
		[this](tref) { return full(); }).value_or(full());
	if (n.lower) {
		if (!n.strict) return end.lo;
		if (end.lo == top) return std::nullopt;
		return end.lo + one;
	}
	if (!n.strict) return end.hi;
	if (end.hi.is_zero()) return std::nullopt;
	return end.hi - one;
}

template <NodeType node>
static_range part_isolation<node>::var_range(tref v) {
	const size_t j = index(v);
	if (j == xs.size() || !tree<node>::subtree_equals(xs[j], v)) return full();
	if (!vs[j].range_stale) return vs[j].range.value_or(full());
	const bound_meet m = meet_bounds(j, std::nullopt, true);
	return m.empty ? full() : m.range;
}

template <NodeType node>
static_range part_isolation<node>::hull(const arith_lattice& m) {
	auto var = [this](tref v) { return var_range(v); };
	const static_range ps = term_range(m.a, var), qs = term_range(m.b, var);
	return { std::min(ps.lo, qs.lo), std::max(ps.hi, qs.hi) };
}

template <NodeType node>
std::optional<bool> part_isolation<node>::decided(size_t k) {
	using tau = tree<node>;
	const read_conjunct<node>& e = cs[k];
	if (!e.r.is_order_atom() && !e.r.is_equation()) return std::nullopt;
	// Never by a range it supplies itself: where the literal is a source, its
	// variable takes the range the other literals give.
	std::vector<std::pair<size_t, static_range>> own;
	// The literal's ends on the form of a variable read through a spelling.
	std::vector<std::pair<size_t, const form_end*>> spelled;
	for (tref v : e.r.vars()) {
		const size_t j = index(v);
		const var_ends& ve = ends_of(j);
		const auto b = std::ranges::find_if(ve.ends, [&](const form_end& n) {
			return n.conjunct == k && ve.on_x == n.group; });
		if (b == ve.ends.end()) continue;
		if (b->read == end_spelling::spelled) spelled.emplace_back(j, &*b);
		const bound_meet m = meet_bounds(j, k, true);
		// The others hold every source but this one, so they cross no sooner.
		DBG(assert(!m.empty);)
		own.emplace_back(j, m.range);
	}
	auto var = [&](tref v) {
		const size_t j = index(v);
		if (j == xs.size() || !tau::subtree_equals(xs[j], v)) return full();
		for (const auto& [i, r] : own) if (i == j) return r;
		return vs[j].range.value_or(full());
	};
	bool truth;
	if (e.r.is_order_atom()) {
		const static_range l = form_range(e.r.form(0), var).value_or(full());
		const static_range r = form_range(e.r.form(1), var).value_or(full());
		if (l.hi < r.lo) truth = true;
		else if (!(l.lo < r.hi)) truth = false;
		else {
			// A spelled end is the literal: `ℓ < x`, `ℓ ≤ x`, `x < υ` or
			// `x ≤ υ`, the negation already in it.
			for (const auto& [j, b] : spelled) {
				const static_range x = var(xs[j]);
				const static_range t = form_range(other_side(*b), var)
					.value_or(full());
				const static_range& below = b->lower ? t : x;
				const static_range& above = b->lower ? x : t;
				if (b->strict ? below.hi < above.lo : !(above.lo < below.hi))
					return true;
				if (b->strict ? !(below.lo < above.hi) : above.hi < below.lo)
					return false;
			}
			return std::nullopt;
		}
	} else {
		// An equation reads its difference `p`: `T` at `{0}`, `F` without `0`.
		const static_range p = form_range(e.r.form(0), var).value_or(full());
		if (!p.lo.is_zero()) truth = false;
		else if (p.hi.is_zero()) truth = true;
		else return std::nullopt;
	}
	return truth != e.r.negated();
}

template <NodeType node>
void part_isolation<node>::fold() {
	std::vector<size_t> tries;
	for (size_t k = fold_seen; k < cs.size(); ++k) tries.push_back(k);
	fold_seen = cs.size();
	for (size_t i = 0; i < vs.size(); ++i) {
		variable& v = vs[i];
		if (!v.range_stale) continue;
		v.range_stale = false;
		const bound_meet m = meet_bounds(i, std::nullopt, true);
		if (m.empty) {
			unsat = moved = true;
			return;
		}
		if (v.range == m.range) continue;
		v.range = m.range;
		tries.insert(tries.end(), v.holders.begin(), v.holders.end());
	}
	std::ranges::sort(tries);
	tries.erase(std::unique(tries.begin(), tries.end()), tries.end());
	std::erase_if(tries, [this](size_t k) { return cs[k].c == nullptr; });
	std::ranges::sort(tries, [this](size_t a, size_t b) {
		return subtree_less<node>{}(cs[a].c, cs[b].c); });
	// One at a time: a dropped source leaves the table before the next is
	// tried. A literal decided `T` was implied by the other sources, so the
	// ranges the table holds stay as they are.
	for (size_t k : tries) {
		const std::optional<bool> d = decided(k);
		if (!d) continue;
		moved = true;
		if (!*d) {
			unsat = true;
			return;
		}
		drop(k);
	}
}

template <NodeType node>
auto part_isolation<node>::enumerable(size_t i)
	-> std::optional<enum_values>
{
	if (!enum_max) return std::nullopt;
	const bound_meet m = meet_bounds(i, std::nullopt, false);
	if (!m.upper) return std::nullopt;
	if (m.empty) return enum_values{ modular_word(width), modular_word(width),
		true };
	enum_values r{ m.range.lo, m.range.hi, false };
	// At most `enum_max` values the bounds allow: all of a type that has no
	// more, else `hi ⊟ lo < enum_max` as words, which cannot overflow.
	if (!(width < 64 && (uint64_t{1} << width) <= enum_max)
		&& !(r.hi - r.lo < modular_word(width, enum_max)))
			return std::nullopt;
	return r;
}

template <NodeType node>
bool part_isolation<node>::enumerate(size_t i, const enum_values& values) {
	const tref x = xs[i];
	// Each instance would copy a unit holding `x`, nested or not.
	auto unit_of_x = [x](tref m) {
		return is_child_quantifier<node>(m) && free_in<node>(m, x); };
	for (size_t k : vs[i].holders)
		if (!is_literal<node>(cs[k].c) && holds_anywhere<node>(cs[k].c,
			unit_of_x)) return false;
	trefs at;
	if (!values.empty) for (modular_word j = values.lo;; j = j + one) {
		at.push_back(constant(j));
		if (j == values.hi) break;
	}
	replace_holders(i, { instances(i, at) });
	return true;
}

template <NodeType node>
tref part_isolation<node>::instances(size_t i, std::span<const tref> values) {
	using tau = tree<node>;
	const tref x = xs[i];
	std::vector<size_t> body;
	for (size_t k : vs[i].holders)
		if (!cs[k].r.of(x).empty()) body.push_back(k);
	trefs disjuncts, instance;
	for (tref v : values) {
		instance.clear();
		for (size_t k : body) instance.push_back(subst_var<node>(cs[k].c, x,
			v, regime::backed));
		const tref r = simplified_and_join<node>(instance);
		if (tau::get(r).equals_T()) return r;
		if (!tau::get(r).equals_F()) disjuncts.push_back(r);
	}
	return simplified_or_join<node>(disjuncts);
}

template <NodeType node>
template <typename Atom>
bool part_isolation<node>::forms_of(const arith_form& f, tref x,
	std::vector<arith_form>& out, const Atom& atom) const
{
	// The summands but the lattice ones holding `x`, in their order.
	arith_form base(f.constant);
	std::vector<std::pair<modular_word, arith_lattice>> lattice;
	for (const arith_summand& s : f.terms) {
		if ((s.m.size() == 1 && is_bare<node>(s.m[0], x))
			|| std::ranges::none_of(s.m, [x](tref a) {
				return free_in<node>(a, x); }))
		{
			base.terms.push_back(s);
			continue;
		}
		std::optional<arith_lattice> m;
		if (s.m.size() == 1) m = arith_lattice_of<node>(s.m[0], type);
		if (!m) return false;
		lattice.emplace_back(s.c, *m);
	}
	out.assign(1, std::move(base));
	std::array<std::vector<arith_form>, 2> ops;
	std::vector<arith_form> next;
	for (const auto& [c, m] : lattice) {
		for (size_t j = 0; j < 2; ++j) {
			const arith_form* g = arith_form_of<node>(j ? m.b : m.a);
			if (!g || !forms_of(*g, x, ops[j], atom)) return false;
		}
		if (!atom(ops[0], ops[1])) return false;
		next.clear();
		for (const arith_form& o : out) for (const auto& op : ops)
			for (const arith_form& p : op) {
				const arith_form cp = arith_form_scaled(p, c);
				const arith_signed_form parts[] = { { &o, false },
					{ &cp, false } };
				next.push_back(arith_form_sum<node>(parts));
				if (next.size() > test_points_max) return false;
			}
		out.swap(next);
	}
	return std::ranges::all_of(out, [&](const arith_form& g) {
		return std::ranges::all_of(g.terms, [&](const arith_summand& s) {
			return s.m.size() != 1 || !is_bare<node>(s.m[0], x)
				|| s.c == one || s.c == top;
		});
	});
}

template <NodeType node>
auto part_isolation<node>::read_points(size_t i, const arc_reading& r)
	-> std::optional<points_reading>
{
	using tau = tree<node>;
	if (!test_points_max || r.non_unit) return std::nullopt;
	// That equation is SOLVE's: a SOLVE its guard refused must not come
	// back through the laxer pair test.
	if (const var_facts& f = facts(i); f.equation && f.valuation == 0)
		return std::nullopt;
	const tref x = xs[i];
	const arith_form zero{ modular_word(width) }, full{ top };
	// The coefficient of `x` in a form, `0` when it holds none, and the
	// form without it.
	auto unit = [&](const arith_form& f) {
		std::pair<modular_word, arith_form> u{ modular_word(width),
			arith_form(f.constant) };
		for (const arith_summand& s : f.terms)
			if (s.m.size() == 1 && is_bare<node>(s.m[0], x)) u.first = s.c;
			else u.second.terms.push_back(s);
		return u;
	};
	// The start of `P < Q`, or of `¬(P < Q)`, as the arcs read the end it
	// gives the form holding `x`, the left one when both do; nothing when
	// neither form holds `x` or, setting `opposite`, when they hold it with
	// two coefficients.
	bool opposite = false;
	auto start = [&](const arith_form& P, const arith_form& Q, bool neg)
		-> std::optional<arith_form>
	{
		const auto [a, t] = unit(P);
		const auto [b, u] = unit(Q);
		if (a.is_zero() && b.is_zero()) return std::nullopt;
		const unsigned char s = a.is_zero();
		std::optional<side_bound> n = end_on_side<node>({ a, b }, P, Q, s,
			neg);
		if (!n) {
			opposite = true;
			return std::nullopt;
		}
		const arith_form e = bound(std::move(n->end), n->lower, n->strict);
		return arc_of(s ? b : a, s ? u : t, n->lower ? e : zero,
			n->lower ? full : e).first;
	};
	// `p = 0`, or its negation: the one value, or every other one.
	auto root = [&](const arith_form& p, bool neg)
		-> std::optional<arith_form>
	{
		const auto [a, t] = unit(p);
		if (a.is_zero()) return std::nullopt;
		return arc_of(a, t, neg ? arith_form(one) : zero, neg ? full : zero)
			.first;
	};
	// The distinct candidates, counted as they are collected, each with its
	// form and the conjunct it was first read from.
	points_reading p;
	subtree_unordered_map<node, size_t> seen;
	std::vector<arith_form> forms;
	std::vector<size_t> source;
	auto add = [&](const arith_form& s, size_t k) {
		// The terminal, against which the hooks fold `min` and `max`.
		const tref c = s.terms.empty() && s.constant.is_zero()
			? tau::_0(type) : arith_form_term<node>(s, type);
		const auto [at, fresh] = seen.try_emplace(c, p.candidates.size());
		if (fresh) {
			p.candidates.push_back(c);
			forms.push_back(s);
			source.push_back(k);
		}
		return at->second;
	};
	auto collect = [&](const std::optional<arith_form>& s, size_t k) {
		if (opposite) return false;
		if (s) add(*s, k);
		return p.candidates.size() <= test_points_max;
	};
	p.own.reserve(r.arc.size());
	for (size_t a = 0; a < r.arc.size(); ++a) {
		p.own.push_back(add(r.arc[a].first, r.literals[a][0]));
		if (p.candidates.size() > test_points_max) return std::nullopt;
	}
	std::array<std::vector<arith_form>, 2> sides;
	for (size_t k : r.others) {
		const read_conjunct<node>& e = cs[k];
		if (!e.r.is_order_atom() && !e.r.is_equation()) return std::nullopt;
		auto breakpoints = [&](const std::vector<arith_form>& ps,
			const std::vector<arith_form>& qs)
		{
			for (const arith_form& P : ps) for (const arith_form& Q : qs)
				for (const bool neg : { false, true })
					if (!collect(start(P, Q, neg), k)) return false;
			return true;
		};
		const unsigned char n = e.r.is_equation() ? 1 : 2;
		for (unsigned char s = 0; s < n; ++s) {
			const arith_form& f = e.r.form(s);
			if (!forms_of(scaled(form_rest{ &f, f.terms.size() }, one), x,
				sides[s], breakpoints)) return std::nullopt;
		}
		const bool neg = e.r.negated();
		if (n == 1) {
			for (const arith_form& d : sides[0])
				if (!collect(root(d, neg), k)) return std::nullopt;
		} else for (const arith_form& P : sides[0])
			for (const arith_form& Q : sides[1])
				if (!collect(start(P, Q, neg), k)) return std::nullopt;
	}
	// Without a candidate nothing shows that some value is common.
	if (p.candidates.empty()) return std::nullopt;
	// THE WIDTH RULE: every instance passes THE PAIR TEST against the literal
	// its candidate was read from; a merged pair writes its arc atom where
	// the atom passes against its two literals and that one.
	auto term = [this](const arith_form& f) {
		return arith_form_term<node>(f, type); };
	auto width_of = [this](size_t k) {
		return get_free_vars<node>(cs[k].c).size(); };
	p.atoms.assign(p.candidates.size(), trefs(r.arc.size(), nullptr));
	for (size_t c = 0; c < p.candidates.size(); ++c) {
		const tref t = p.candidates[c];
		auto instance = [&](size_t k) {
			return merge_admitted<node>(cs[k].c, cs[source[c]].c, x, t); };
		size_t atoms = r.others.size();
		for (size_t a = 0; a < r.arc.size(); ++a) {
			if (p.own[a] == c) continue;
			const auto [k, m] = r.literals[a];
			if (m == SIZE_MAX) {
				if (!instance(k)) return std::nullopt;
				++atoms;
				continue;
			}
			const arith_signed_form parts[] = { { &forms[c], false },
				{ &r.arc[a].first, true } };
			const tref atom = simplify_atom<node>(build_wff_neg<node>(
				build_bf_lt<node>(term(r.arc[a].second),
					term(arith_form_sum<node>(parts)))), regime::backed);
			if (width_admitted(std::max({ width_of(k), width_of(m),
				width_of(source[c]) }), get_free_vars<node>(atom).size()))
			{
				p.atoms[c][a] = atom;
				++atoms;
			} else if (instance(k) && instance(m)) atoms += 2;
			else return std::nullopt;
		}
		for (size_t k : r.others)
			if (!instance(k)) return std::nullopt;
		p.cases = saturating_product(p.cases, atoms);
	}
	return p;
}

template <NodeType node>
void part_isolation<node>::test_points(size_t i, const arc_reading& r,
	const points_reading& p)
{
	using tau = tree<node>;
	const tref x = xs[i];
	trefs disjuncts, conj;
	for (size_t c = 0; c < p.candidates.size(); ++c) {
		conj.clear();
		auto instance = [&](size_t k) {
			conj.push_back(subst_var<node>(cs[k].c, x, p.candidates[c],
				regime::backed));
		};
		for (size_t a = 0; a < r.arc.size(); ++a) {
			if (p.own[a] == c) continue;
			if (p.atoms[c][a]) conj.push_back(p.atoms[c][a]);
			else for (size_t k : r.literals[a]) if (k != SIZE_MAX) instance(k);
		}
		for (size_t k : r.others) instance(k);
		const tref d = simplified_and_join<node>(conj);
		if (tau::get(d).equals_T()) {
			replace_holders(i, r.guards);
			return;
		}
		if (!tau::get(d).equals_F()) disjuncts.push_back(d);
	}
	trefs out = r.guards;
	out.push_back(simplified_or_join<node>(disjuncts));
	replace_holders(i, out);
}

template <NodeType node>
void part_isolation<node>::last_moves() {
	for (size_t i = 0; i < vs.size() && !unsat; ++i) {
		if (!vs[i].in_X || !facts(i).candidate) continue;
		// LAST: no holder holds another variable of the block, so what the
		// moves emit is free of the block.
		if (!std::ranges::all_of(vs[i].holders, [this](size_t k) {
			return cs[k].r.vars().size() == 1; })) continue;
		if (monotone_move(i)) continue;
		std::optional<arc_reading> r;
		if (window_fm_atoms_max || test_points_max) {
			r = read_arcs(i, test_points_max != 0);
			if (r && (pair_atoms(i, *r) || anchored_ends(i, *r))) continue;
		}
		std::optional<points_reading> p;
		if (r) p = read_points(i, *r);
		// The one of fewer cases under an enclosing `∀`, ENUMERATE on a tie:
		// its `v` instances hold the `h` literals that hold another variable.
		if (const std::optional<enum_values> v = enumerable(i)) {
			size_t cases = 1;
			if (p) {
				const tref x = xs[i];
				const auto h = static_cast<size_t>(std::ranges::count_if(
					vs[i].holders, [&](size_t k) {
						return cs[k].c && !cs[k].r.of(x).empty()
							&& get_free_vars<node>(cs[k].c).size() > 1;
					}));
				if (!v->empty) for (modular_word j = v->lo;; j = j + one) {
					cases = saturating_product(cases, h);
					if (j == v->hi) break;
				}
			}
			if ((!p || cases <= p->cases) && enumerate(i, *v)) continue;
		}
		if (p) test_points(i, *r, *p);
	}
}

template <NodeType node>
std::optional<tref> part_isolation<node>::run() {
	for (;;) {
		fold();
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
		if (!p) {
			split_min_max(std::nullopt);
			if (!unsat) fold();
			if (!unsat) last_moves();
			break;
		}
		vs[*p].tried = true;
		// Each firing takes one operator above `x` out of every copy.
		while (!unsat && range_rename(*p)) {}
		if (unsat) break;
		pair_rename(*p);
		if (unsat) break;
		split_min_max(p);
		if (unsat) break;
		isolate_variable(*p);
		if (unsat) break;
	}
	if (!moved) return std::nullopt;
	if (unsat) return _F<node>();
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
	const std::vector<part<node>> ps = parts<node>(conjuncts, X);
	std::vector<std::optional<tref>> rs(ps.size());
	bool moved = false;
	for (size_t i = 0; i < ps.size(); ++i) {
		if (!takes_part<node>(ps[i], xs)) continue;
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

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__ELIMINATE__ISOLATE_TMPL_H__
