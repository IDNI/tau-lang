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

// --- ISOLATE_ARITHMETIC ------------------------------------------------------------

namespace isolate_detail {

/// Can the conjunct @p c make a variable of @p X a CANDIDATE? A literal
/// alone: an order atom holding one, or an equation with a side that is no
/// stored BDD holding one, a leaf, so the variable sits under its operator.
template <NodeType node>
bool candidate_literal(tref c, const block& X) {
	using tau = tree<node>;
	if (!is_literal<node>(c)) return false;
	const tref a = atom_of<node>(c);
	if (is_order_atom<node>(a)) return fv_meets<node>(a, X);
	if (!is_child<node>(a, tau::bf_eq)) return false;
	auto in_leaf = [&X](tref s) {
		s = tau::trim_right_sibling(s);
		return !term_handle<node>::is_bdd_backed(s) && fv_meets<node>(s, X);
	};
	return in_leaf(tau::get(a)[0].first()) || in_leaf(tau::get(a)[0].second());
}

/// One conjunct of a part with its reading; `c` is nullptr once dropped.
template <NodeType node>
struct read_conjunct {
	tref c;
	/// A literal's sides; nullptr for any other conjunct.
	std::array<tref, 2> sides{};
	bool order = false;
	arith_reading<node> r;

	read_conjunct(tref m, const block& X) : c(m), r(m, X) {
		using tau = tree<node>;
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

/// What the stored occurrences say of one variable of a part.
struct var_facts {
	bool candidate = false;
	/// Every occurrence read and ring-linear, `least` the least valuation.
	bool ring_linear = true;
	size_t least = SIZE_MAX;
	bool re_check = true;
	bool count = true;
	bool fm = true;
};

/// `ISOLATE_PART` with COUNT and FM over the conjuncts of one part.
template <NodeType node>
class part_isolation {
public:
	part_isolation(const trefs& conjuncts, const block& Xp);
	/// The part's formula when a move fired, else nothing.
	std::optional<tref> run();

private:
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
	/// `0` and `2ⁿ − 1`, built once.
	tref zero_k() {
		if (zero == nullptr) zero = pack_modular_constant<node>(type,
			modular_word(width).to_bits());
		return zero;
	}
	tref top_k() {
		if (all_ones == nullptr) all_ones = pack_modular_constant<node>(
			type, top.to_bits());
		return all_ones;
	}
	/// The bound @p o is in @p e, if it is one.
	std::optional<fm_bound> bound_of(const read_conjunct<node>& e,
		const occurrence& o);
	const var_facts& facts(size_t i);
	std::optional<size_t> pivot();
	void push(tref m);
	void add(tref m);
	void drop(size_t k);
	/// `x ← 0` in the conjunct @p k, whose form cancels @p x.
	void cancel(size_t k, tref x);
	void count(size_t i);
	void fm(size_t i);

	block xs;  ///< the part's variables in content order
	size_t type, width;
	modular_word one, top;
	tref zero = nullptr, all_ones = nullptr;
	std::vector<read_conjunct<node>> cs;
	std::vector<variable> vs;
	size_t live = 0;
	bool unsat = false;
	/// The live conjuncts, filled when a move first builds one: a built
	/// atom already present is not read twice.
	std::optional<subtree_unordered_set<node>> present;
};

template <NodeType node>
part_isolation<node>::part_isolation(const trefs& conjuncts, const block& Xp)
	: xs(Xp), type(tree<node>::get(Xp.front()).get_ba_type()),
	width(pack_modular_width<node>(type)), one(width, 1), top(-one),
	vs(Xp.size())
{
	std::ranges::sort(xs, subtree_less<node>{});
	cs.reserve(conjuncts.size());
	for (tref m : conjuncts) push(tree<node>::trim_right_sibling(m));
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
	m = tau::trim_right_sibling(m);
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
void part_isolation<node>::cancel(size_t k, tref x) {
	const tref m = cs[k].c;
	drop(k);
	add(subst_var<node>(m, x, zero_k(), regime::backed));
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
	if (at.is_zero()) return fm_bound{ zero_k(), true, true };
	if (at != top) return std::nullopt;
	return fm_bound{ top_k(), false, true };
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
	// RE_CHECK's one affine form or slot.
	const read_conjunct<node>* held = nullptr;
	const occurrence* first = nullptr;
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
	for (size_t k : v.holders) {
		const read_conjunct<node>& e = cs[k];
		if (e.sides[0] && !f.candidate)
			f.candidate = e.order || std::ranges::any_of(e.sides,
				[x](tref s) {
					return !term_handle<node>::is_bdd_backed(s)
						&& free_in<node>(s, x); });
		const std::span<const occurrence> os = e.r.of(x);
		if (os.size() > 1) f.fm = false;
		for (const occurrence& o : os) {
			if (o.kind != ring_linear) f.ring_linear = f.count = false;
			switch (o.kind) {
			case unread:
				f.fm = false;
				break;
			case unreadable:
				f.fm = f.re_check = false;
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
				break;
			}
			case affine: case slot:
				if (held == nullptr) held = &e, first = &o;
				else if (!same_form(*held, *first, e, o))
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

template <NodeType node>
void part_isolation<node>::count(size_t i) {
	const tref x = xs[i];
	for (size_t k : vs[i].holders) {
		if (cs[k].r.of(x).empty()) cancel(k, x);
		else drop(k);
		if (unsat) return;
	}
	vs[i].in_X = false;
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
	auto emit = [this](tref a) {
		add(simplify_atom<node>(a, regime::backed));
		return !unsat;
	};
	auto lt = [](tref l, tref r) { return build_bf_lt<node>(l, r); };
	if (lowers.empty() || uppers.empty()) {
		// LONE: a non-strict bound alone is T.
		for (const fm_bound& l : lowers)
			if (l.strict && !emit(lt(l.term, top_k()))) return;
		for (const fm_bound& u : uppers)
			if (u.strict && !emit(lt(zero_k(), u.term))) return;
	} else {
		const tref one_k = pack_modular_constant<node>(type, one.to_bits());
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
std::optional<tref> part_isolation<node>::run() {
	bool moved = false;
	for (;;) {
		// COUNT first, on every candidate it takes: a substitution reaching
		// its disequations could spoil the count.
		for (bool fired = true; fired && !unsat;) {
			fired = false;
			for (size_t i = 0; i < vs.size() && !unsat; ++i)
				if (vs[i].in_X && facts(i).candidate && facts(i).count)
					count(i), fired = moved = true;
		}
		if (unsat || live == 0) break;
		const std::optional<size_t> p = pivot();
		if (!p) break;
		vs[*p].tried = true;
		if (!facts(*p).re_check || !facts(*p).fm) continue;
		fm(*p);
		moved = true;
		if (unsat) break;
	}
	if (!moved) return std::nullopt;
	if (unsat) return _F<node>();
	trefs out;
	out.reserve(live);
	for (const read_conjunct<node>& e : cs) if (e.c) out.push_back(e.c);
	return simplified_and_join<node>(out);
}

/// §7 the parts `ISOLATE_ARITHMETIC` declines: no candidate, or not every
/// form read at one width.
template <NodeType node>
bool takes_part(const part<node>& p) {
	using tau = tree<node>;
	if (p.vars.empty()) return false;
	const size_t type = tau::get(p.vars.front()).get_ba_type();
	if (pack_modular_width<node>(type) < 2
		|| std::ranges::any_of(p.vars, [type](tref v) {
			return tau::get(v).get_ba_type() != type; })
		|| std::ranges::none_of(p.conjuncts, [&p](tref m) {
			return candidate_literal<node>(m, p.vars); }))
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
	if (std::ranges::none_of(conjuncts, [&X](tref m) {
		return candidate_literal<node>(m, X); })) return std::nullopt;
	const std::vector<part<node>> ps = parts<node>(conjuncts, X);
	std::vector<std::optional<tref>> rs(ps.size());
	bool moved = false;
	for (size_t i = 0; i < ps.size(); ++i)
		if (takes_part<node>(ps[i]) && (rs[i] = part_isolation<node>(
			ps[i].conjuncts, ps[i].vars).run())) moved = true;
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
