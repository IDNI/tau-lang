// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// hooks_wff.tmpl.h - WFF hooks: logical ops, equality, containment
// Split from hooks.tmpl.h for readability.

#ifndef __IDNI__TAU__HOOKS_WFF_TMPL_H__
#define __IDNI__TAU__HOOKS_WFF_TMPL_H__

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "hooks"

namespace idni::tau_lang {

namespace hooks_detail {

/**
 * Defines `try_wff_<name><node>(ch, r, ba_type)` for one comparison operator:
 * asks the BA owning `ba_type` to fold the comparison, nullopt when none does.
 *
 * Nullopt covers three cases the caller cannot tell apart here -- no owner, an
 * owner without this hook, and an owner that declined -- so a caller needing
 * the third asks `pack_ba_type_has_<mem>_hook` as well.
 */
#define TAU_HOOKS_DEFINE_WFF_TRY(name, mem) \
	template <typename node_t> \
	std::optional<tref> try_wff_##name(const tref* ch, tref r, \
		size_t ba_type) \
	{ \
		return pack_owner_apply<node_t>(ba_type, [&]<typename BA>() \
			-> std::optional<tref> { \
				if constexpr (ba_has_##mem##_hook_v<node_t, BA>) \
					if (tref out = ba_wff_hooks<BA, node_t>::mem( \
						ch, r)) return out; \
				return std::nullopt; \
			}); \
	}

TAU_HOOKS_DEFINE_WFF_TRY(lt, wff_lt)
TAU_HOOKS_DEFINE_WFF_TRY(nlt, wff_nlt)
TAU_HOOKS_DEFINE_WFF_TRY(lteq, wff_lteq)
TAU_HOOKS_DEFINE_WFF_TRY(nlteq, wff_nlteq)
TAU_HOOKS_DEFINE_WFF_TRY(gt, wff_gt)
TAU_HOOKS_DEFINE_WFF_TRY(ngt, wff_ngt)
TAU_HOOKS_DEFINE_WFF_TRY(gteq, wff_gteq)
TAU_HOOKS_DEFINE_WFF_TRY(ngteq, wff_ngteq)
TAU_HOOKS_DEFINE_WFF_TRY(eq, wff_eq)
TAU_HOOKS_DEFINE_WFF_TRY(neq, wff_neq)

#undef TAU_HOOKS_DEFINE_WFF_TRY

} // namespace hooks_detail

/**
 * @brief The type whose BA answers for the comparison `a1 op a2`.
 *
 * A free capture on the left may still be untyped. Use the type on the
 * right in that case, so a bitvector comparison keeps its unsigned order.
 * A non-aba omega-categorical BA still answers from either side.
 * @param a1 Left operand.
 * @param a2 Right operand.
 * @return The type id of the operand that determines the comparison.
 */
template <NodeType node>
static size_t comparison_ba_type(const tree<node>& a1, const tree<node>& a2) {
	const size_t tl = a1.get_ba_type();
	if (pack_type_is_non_aba_omcat<node>(tl)) return tl;
	const size_t tr = a2.get_ba_type();
	if (!tl || tl == untyped_type_id<node>()) return tr;
	return pack_type_is_non_aba_omcat<node>(tr) ? tr : tl;
}

// The case split of the comparison @p atom on the first constant it reads
// that is 0 or 1 by a condition P on the uninterpreted constants
// (ba_has_one_condition): `(P && atom[1]) || (!P && atom[0])`. Nullopt when
// the comparison reads no such constant; a failed condition leaves the
// comparison as it is, with the report. A constant that is not converted yet (BA
// constant id 0) says nothing here: the comparison is built again with its value.
template <NodeType node>
static std::optional<tref> split_on_two_valued_constant(tref atom) {
	using tau = tree<node>;
	for (tref b : tau::get(atom).select_all(
		is_child<node, tau::ba_constant>))
	{
		const auto& c = tau::get(b)[0];
		if (!c.get_ba_constant_id()) continue;
		auto oc = std::visit([](const auto& a)
			-> result<std::optional<tref>>
		{
			using BA = std::decay_t<decltype(a)>;
			if constexpr (ba_has_one_condition<node, BA>)
				return ba_descriptor<BA, node>::one_condition(a);
			else return result<std::optional<tref>>{
				std::optional<tref>{} };
		}, *c.get_ba_constant_shared());
		if (!oc.has_value()) {
			note_pending_failure(std::move(oc));
			continue;
		}
		tref p = oc.value().value_or(nullptr);
		if (!p) continue;
		const size_t type = tau::get(b).get_ba_type();
		tref one = rewriter::replace<node>(atom, b, tau::_1(type));
		tref zero = rewriter::replace<node>(atom, b, tau::_0(type));
		return tau::build_wff_or(tau::build_wff_and(p, one),
			tau::build_wff_and(tau::build_wff_neg(p), zero));
	}
	return std::nullopt;
}

// split_on_two_valued_constant of the comparison being built, when one of
// its operands holds a constant.
template <NodeType node>
std::optional<tref> split_comparison(const node& v, const tref* ch,
	size_t len)
{
	using tau = tree<node>;
	auto has_constant = [](tref t) {
		return tau::get(t).find_top(is_child<node, tau::ba_constant>)
			!= nullptr; };
	const auto& op = tau::get(ch[0]);
	if (op.children_size() < 2 || !(has_constant(op.first())
		|| has_constant(op.second()))) return std::nullopt;
	return split_on_two_valued_constant<node>(
		tau::get_raw(v, ch, len));
}

/** @internal @copydoc get_hook::wff @endinternal */
template <NodeType node>
tref get_hook<node>::wff(const node& v, const tref* ch, size_t len, tref r) {
	HOOK_LOGGING(log("wff", v, ch, len, r);)
	using enum hooks_detail::order_op;
	switch (logic_operator(ch).get_type()) {
	case tau::wff_and:          return wff_junction<hooks_detail::meet>(v, ch, len, r);
	case tau::wff_or:           return wff_junction<hooks_detail::join>(v, ch, len, r);
	case tau::wff_neg:          return wff_neg(v, ch, len, r);
	case tau::wff_xor:          return wff_parity<hooks_detail::parity>(ch, r);
	case tau::constraint:       return wff_ctn(v, ch, len, r);
	case tau::bf_eq:            return wff_equality(v, ch, len, r, true);
	case tau::bf_neq:           return wff_equality(v, ch, len, r, false);
	case tau::wff_sometimes:
	case tau::wff_always:       return wff_unary_cte(v, ch, len, r);
	case tau::wff_until:
	case tau::wff_release:
	case tau::wff_weak_until:
	case tau::wff_since:
	case tau::wff_trigger:      return wff_binary_temporal(v, ch, len, r);
	case tau::wff_conditional:  return wff_conditional(v, ch, len, r);
	case tau::wff_imply:        return imply(arg1_fm(ch), arg2_fm(ch), r);
	case tau::wff_rimply:       return imply(arg2_fm(ch), arg1_fm(ch), r);
	case tau::wff_equiv:        return wff_parity<hooks_detail::equiv>(ch, r);
	case tau::bf_lt:            return wff_order<lt>(v, ch, len, r);
	case tau::bf_nlt:           return wff_order<nlt>(v, ch, len, r);
	case tau::bf_lteq:          return wff_order<lteq>(v, ch, len, r);
	case tau::bf_nlteq:         return wff_order<nlteq>(v, ch, len, r);
	case tau::bf_gt:            return wff_order<gt>(v, ch, len, r);
	case tau::bf_ngt:           return wff_order<ngt>(v, ch, len, r);
	case tau::bf_gteq:          return wff_order<gteq>(v, ch, len, r);
	case tau::bf_ngteq:         return wff_order<ngteq>(v, ch, len, r);
	case tau::bf_interval:      return wff_interval(v, ch, len, r);
	default: return tau::get_raw(v, ch, len, r);
	}
}

// A conjunction needs its bounds true together, a disjunction needs
// them false together to fail. Keep the tightest side of each clock's
// range in its original spelling. Only open the join being built: even
// a bound on the same clock under a temporal operator is another step.
template <NodeType node>
static tref join_time_bounds(tref lhs, tref rhs, bool conj) {
	using tau = tree<node>;
	const auto join = conj ? tau::wff_and : tau::wff_or;
	// A link of the chain can stand beside many other operands.
	// Remember whether it contributes a bound so two ordinary joins
	// need no flattening. The cache key includes the connective.
	auto has_bound = [join](auto& self, tref n) -> bool {
		const auto& t = tau::get(n);
		if (!t.child_is(join)) return t.child_is(tau::constraint);
#ifdef TAU_CACHE
		return cached<node, bool>(n, [&] {
			return self(self, t[0].first()) || self(self, t[0].second());
		});
#else
		// Without memoization leave the spine to the iterative get_leaves.
		(void)self;
		return true;
#endif
	};
	// Ask both as they are built, so the next link has both answers
	// cached whether the chain grows to the left or to the right.
	const bool left = has_bound(has_bound, lhs);
	const bool right = has_bound(has_bound, rhs);
	if (!left || !right) return nullptr;

	trefs parts;
	get_leaves<node>(lhs, join, parts);
	get_leaves<node>(rhs, join, parts);
	struct side { uint64_t cut; size_t pos; };
	subtree_map<node, std::array<std::optional<side>, 2>> ranges;
	bool changed = false;
	for (size_t i = 0; i < parts.size(); ++i) {
		const auto t = time_bound_of<node>(parts[i]);
		if (!t) continue;
		const bool upper = t->upper == conj;
		auto& range = ranges[t->clock];
		auto& same = range[upper];
		if (same) {
			changed = true;
			if (!tighter(upper, t->cut <=> same->cut)) {
				parts[i] = nullptr;
				continue;
			}
			parts[same->pos] = nullptr;
		}
		same = side{ t->cut, i };
		if (range[0] && range[1]) {
			const auto lo = range[0]->cut, hi = range[1]->cut;
			if (range_crosses(hi <=> lo, true))
				return conj ? tau::_F() : tau::_T();
		}
	}
	if (!changed) return nullptr;
	std::erase(parts, nullptr);
	return conj ? tau::build_wff_and(parts) : tau::build_wff_or(parts);
}

template <NodeType node>
template <hooks_detail::unary result>
tref get_hook<node>::wff_fold(const tau& a, tref r) {
	using namespace hooks_detail;
	if constexpr (result == zero) return tau::_F();
	else if constexpr (result == one) return tau::_T();
	else if constexpr (result == x) return tau::get(a.get(), r);
	else return tau::get(tau::build_wff_neg(a.get()), r);
}

template <NodeType node>
template <auto op>
tref get_hook<node>::wff_junction(const node& v, const tref* ch, size_t len, tref r) {
	using namespace hooks_detail;
	constexpr bool conj = law(op, one, x) == x;
	constexpr auto unit = conj ? tau::wff_t : tau::wff_f;
	constexpr auto absorber = conj ? tau::wff_f : tau::wff_t;
	const tau& a = arg1_fm(ch);
	const tau& b = arg2_fm(ch);
	const tref bound = wff_fold<law(op, x, nx)>(a, r);
	if (a.child_is(absorber) || b.child_is(absorber)) return bound;
	if (a.child_is(unit))
		return b.child_is(unit) ? (conj ? tau::_T() : tau::_F())
			: tau::get(b.get(), r);
	if (b.child_is(unit) || a == b) return wff_fold<law(op, x, x)>(a, r);
	if (negates<true>(a, b) || negates<true>(b, a)) return bound;
	if (tref folded = join_time_bounds<node>(a.get(), b.get(), conj))
		return tau::get(folded, r);
	return tau::get_raw(v, ch, len, r);
}

// Moving the numeral to the right reverses direction, keeping strictness.
template <NodeType node>
inline typename node::type mirror_constraint(typename node::type op) {
	using tau = tree<node>;
	switch (op) {
	case tau::ctn_gt:   return tau::ctn_lt;
	case tau::ctn_gteq: return tau::ctn_lteq;
	case tau::ctn_lt:   return tau::ctn_gt;
	case tau::ctn_lteq: return tau::ctn_gteq;
	default: return op;
	}
}

/** @internal @copydoc get_hook::ctn_neg @endinternal */
template <NodeType node>
tref get_hook<node>::ctn_neg(const tree<node>& n) {
	const auto& c = n[0][0];
	const bool reversed = c[0].is(tau::num);
	const tref var = c.child(reversed), num = c.child(!reversed);
	switch (reversed ? mirror_constraint<node>(c.get_type()) : c.get_type()) {
	case tau::ctn_neq:  return tau::build_wff_ctn_eq(var, num);
	case tau::ctn_eq:   return tau::build_wff_ctn_neq(var, num);
	case tau::ctn_gteq: return tau::build_wff_ctn_lt(var, num);
	case tau::ctn_gt:   return tau::build_wff_ctn_lteq(var, num);
	case tau::ctn_lteq: return tau::build_wff_ctn_gt(var, num);
	case tau::ctn_lt:   return tau::build_wff_ctn_gteq(var, num);
	default: return build_wff_neg<node>(n.get());
	}
}

/** @internal @copydoc get_hook::wff_neg @endinternal */
template <NodeType node>
tref get_hook<node>::wff_neg(const node& v, const tref* ch, size_t len, tref r) {
	HOOK_LOGGING(log("wff_neg", v, ch, len, r);)
	DBG(assert(len == 1));
	//RULE(WFF_SIMPLIFY_ONE_4, " ! T ::= F.")
	//RULE(WFF_SIMPLIFY_ZERO_4, "! F ::= T.")
	if (tref c = unary_cte(ch, false)) return c;
	if (arg1(ch).is(tau::wff_neg)) return tau::get(arg1(ch).first(), r);
	if (arg1(ch).is(tau::constraint)) {
		HOOK_LOGGING(applied("! [a op b] ::=  [a op' b].");)
		return tau::get(ctn_neg(arg1_fm(ch)), r);
	}
	return tau::get_raw(v, ch, len, r);
}

namespace hooks_detail {

// A chain of `<->` and `^^` read as one exclusive or: the formula is the
// exclusive or of `atoms`, negated when `odd`. On two truth values `^^` is
// associative and commutative, `a <-> b` is `!(a ^^ b)`, `!a` is `a ^^ T`
// and `a ^^ a` is `F`, so the operands can be counted modulo 2 in any order.
struct parity_chain {
	trefs atoms;
	bool odd = false;
	bool nested = false; ///< an operand was itself a `<->` or a `^^`
};

// The operands `u`, `v` of @p x when @p x is the node that
// build_wff_equiv(u, v) (@p equiv) or build_wff_xor(u, v) builds: the
// expansion `(!u || v) && (!v || u)` or `(!u && v) || (!v && u)` names them
// as the second operands of its sides, and the expansion of these is built
// again and must be @p x itself. Nullopt when @p x is anything else.
template <typename node_t>
std::optional<std::pair<tref, tref>> parity_operands(tref x, bool equiv) {
	using tau = tree<node_t>;
	const auto& t = tau::get(x);
	if (!t.is(tau::wff) || t.children_size() != 1) return std::nullopt;
	const auto& op = t[0];
	if (!op.is(equiv ? tau::wff_and : tau::wff_or)
		|| op.children_size() != 2) return std::nullopt;
	auto second = [equiv](const tau& side) -> tref {
		if (!side.is(tau::wff) || side.children_size() != 1)
			return nullptr;
		const auto& s = side[0];
		if (!s.is(equiv ? tau::wff_or : tau::wff_and)
			|| s.children_size() != 2 || !s[1].is(tau::wff))
			return nullptr;
		return s[1].get();
	};
	tref v = second(op[0]), u = second(op[1]);
	if (!u || !v) return std::nullopt;
	tref again = equiv ? tau::build_wff_equiv(u, v)
		: tau::build_wff_xor(u, v);
	if (!(tau::get(again) == t)) return std::nullopt;
	return std::pair<tref, tref>{ u, v };
}

// Adds @p x to @p c: T and F as constants, `!y` as y negated, a `<->` or
// `^^` (as parity_operands finds it) as its two operands, anything else as
// one operand.
template <typename node_t>
void collect_parity(tref x, parity_chain& c) {
	using tau = tree<node_t>;
	const auto& t = tau::get(x);
	if (t.equals_T()) { c.odd = !c.odd; return; }
	if (t.equals_F()) return;
	if (t.is(tau::wff) && t.children_size() == 1 && t[0].is(tau::wff_neg)
		&& t[0].children_size() == 1 && t[0][0].is(tau::wff))
	{
		c.odd = !c.odd;
		collect_parity<node_t>(t[0][0].get(), c);
		return;
	}
	for (bool equiv : { true, false })
		if (auto uv = parity_operands<node_t>(x, equiv)) {
			c.nested = true;
			if (equiv) c.odd = !c.odd;
			collect_parity<node_t>(uv->first, c);
			collect_parity<node_t>(uv->second, c);
			return;
		}
	c.atoms.push_back(x);
}

// The exclusive or of atoms[lo, hi), split in halves so that the expansion,
// which reads each operand twice, grows with the square of the operand
// count and not exponentially.
template <typename node_t>
tref build_parity(const trefs& atoms, size_t lo, size_t hi) {
	if (hi - lo == 1) return atoms[lo];
	const size_t mid = lo + (hi - lo) / 2;
	return tree<node_t>::build_wff_xor(
		hooks_detail::build_parity<node_t>(atoms, lo, mid),
		hooks_detail::build_parity<node_t>(atoms, mid, hi));
}

// Two spellings of an equation in a Boolean algebra. Compare their
// differences without changing the spelling of an atom that survives.
template <typename node_t>
bool same_equation(tref l, tref r) {
	using tau = tree<node_t>;
	const auto& a = tau::get(l);
	const auto& b = tau::get(r);
	if (!((a.child_is(tau::bf_eq) && b.child_is(tau::bf_eq))
		|| (a.child_is(tau::bf_neq) && b.child_is(tau::bf_neq)))) return false;
	const size_t type = a[0][0].get_ba_type();
	if (!type || a[0][1].get_ba_type() != type || b[0][0].get_ba_type() != type
		|| b[0][1].get_ba_type() != type || !(pack_type_is_atomless<node_t>(type)
			|| pack_type_is_two_element<node_t>(type))) return false;
	auto difference = [](const tau& eq) {
		return eq[1].equals_0() ? eq.first()
			: tau::build_bf_xor(eq.first(), eq.second());
	};
	return tau::subtree_equals(difference(a[0]), difference(b[0]));
}

// `l <-> r` (@p equiv) or `l ^^ r` when either operand is itself a chain of
// `<->` and `^^`: the chain flattened to its operands, the negations and
// the constants counted in one parity bit, the operands that occur twice
// dropped in pairs, and the rest rebuilt as a balanced chain. Two equal
// equations cancel even on their own. Nullopt leaves the operands as given.
template <typename node_t>
std::optional<tref> parity_rewrite(tref l, tref r, bool equiv) {
	using tau = tree<node_t>;
	parity_chain c;
	c.odd = equiv; // `l <-> r` is `!(l ^^ r)`
	hooks_detail::collect_parity<node_t>(l, c);
	hooks_detail::collect_parity<node_t>(r, c);
	if (c.atoms.size() == 2 && same_equation<node_t>(c.atoms[0], c.atoms[1]))
		return c.odd ? tau::_T() : tau::_F();
	if (!c.nested) return std::nullopt;
	trefs kept;
	bool cancelled = false;
	for (tref a : c.atoms) {
		auto it = std::find_if(kept.begin(), kept.end(), [a](tref k) {
			return tau::get(k) == tau::get(a); });
		if (it == kept.end()) kept.push_back(a);
		else {
			kept.erase(it);
			cancelled = true;
		}
	}
	if (!cancelled && kept.size() < 4) return std::nullopt;
	if (kept.empty()) return c.odd ? tau::_T()
		: tau::_F();
	if (kept.size() == 1) return c.odd ? tau::build_wff_neg(kept[0])
		: kept[0];
	const size_t mid = kept.size() / 2;
	tref lhs = hooks_detail::build_parity<node_t>(kept, 0, mid);
	tref rhs = hooks_detail::build_parity<node_t>(kept, mid, kept.size());
	return c.odd ? tau::build_wff_equiv(lhs, rhs)
		: tau::build_wff_xor(lhs, rhs);
}

} // namespace hooks_detail

/** @internal @copydoc get_hook::wff_parity @endinternal */
template <NodeType node>
template <auto op>
tref get_hook<node>::wff_parity(const tref* ch, tref r) {
	using namespace hooks_detail;
	constexpr auto with_f = law(op, zero, x);
	constexpr auto with_t = law(op, one, x);
	constexpr bool equivalence = with_t == x;
	const tau& a = arg1_fm(ch);
	const tau& b = arg2_fm(ch);
	// A bound fold carries r, a self fold returns a bare truth constant.
	// In particular F ^^ F keeps its left operand and T ^^ T gives bare F.
	if constexpr (equivalence) {
		if (a[0].is(tau::wff_f)) return wff_fold<with_f>(b, r);
		if (a[0].is(tau::wff_t)) return wff_fold<with_t>(b, r);
		if (b[0].is(tau::wff_f)) return wff_fold<with_f>(a, r);
		if (b[0].is(tau::wff_t)) return wff_fold<with_t>(a, r);
	} else {
		if (b[0].is(tau::wff_f)) return wff_fold<with_f>(a, r);
		if (a[0].is(tau::wff_f)) return wff_fold<with_f>(b, r);
	}
	if (a == b) return wff_fold<law(op, x, x)>(a, r);
	if (negates<true>(b, a) || negates<true>(a, b))
		return wff_fold<law(op, x, nx)>(a, r);
	if constexpr (!equivalence) {
		if (b[0].is(tau::wff_t)) return wff_fold<with_t>(a, r);
		if (a[0].is(tau::wff_t)) return wff_fold<with_t>(b, r);
	}
	if (auto p = parity_rewrite<node>(a.get(), b.get(), equivalence))
		return tau::get(*p, r);
	return tau::get(equivalence ? tau::build_wff_equiv(a.get(), b.get())
		: tau::build_wff_xor(a.get(), b.get()), r);
}

/** @internal @copydoc get_hook::wff_ctn @endinternal */
template <NodeType node>
tref get_hook<node>::wff_ctn(const node& v, const tref* ch, size_t len, tref r) {
	HOOK_LOGGING(log("wff_ctn", v, ch, len, r);)
	tref n = tau::get_raw(v, ch, len, r);
	const auto& c = tau::get(n)[0][0];
	const auto op = c.get_type();
	const bool reversed = c[0].is(tau::num);
	if (!reversed && op != tau::ctn_eq && op != tau::ctn_neq) return n;
	const tref ctnvar = c.child(reversed), num = c.child(!reversed);
	switch (op) {
	case tau::ctn_eq: return tau::get(tau::build_wff_and(
				tau::build_wff_ctn_lteq(ctnvar, num),
				tau::build_wff_ctn_gteq(ctnvar, num)), r);
	case tau::ctn_neq: return tau::get(tau::build_wff_or(
				tau::build_wff_ctn_lt(ctnvar, num),
				tau::build_wff_ctn_gt(ctnvar, num)), r);
	default: return tau::get(build_wff_constraint<node>(
		mirror_constraint<node>(op), ctnvar, num), r);
	}
}

// The condition on the uninterpreted constants under which the constant @p c
// is zero (ba_has_zero_condition): nullopt when its value reads none.
template <NodeType node>
static result<std::optional<tref>> constant_zero_condition(const auto& c) {
	return std::visit([](const auto& a) -> result<std::optional<tref>> {
		using BA = std::decay_t<decltype(a)>;
		if constexpr (ba_has_zero_condition<node, BA>)
			return ba_descriptor<BA, node>::zero_condition(a);
		else return result<std::optional<tref>>{
			std::optional<tref>{} };
	}, c);
}

/** @internal @copydoc get_hook::wff_equality @endinternal */
template <NodeType node>
tref get_hook<node>::wff_equality(const node& v, const tref* ch, size_t len,
	tref r, const bool eq)
{
	HOOK_LOGGING(log(eq ? "wff_eq" : "wff_neq", v, ch, len, r);)
	// Two concrete types are a type error: no rule decides or rewrites it.
	if (operand_types_clash(ch)) {
		HOOK_LOGGING(applied("X = Y of two types ::= X = Y.");)
		return tau::get_raw(v, ch, len, r);
	}
	// A constant that is 0 or 1 by a condition on the uninterpreted
	// constants: the case split on that condition.
	if (auto split = split_comparison<node>(v, ch, len))
		return tau::get(*split, r);

	const auto& a = arg1(ch);
	const auto& b = arg2(ch);
	// what the comparison says where its sides are equal, or are not
	auto when = [eq](bool equal) {
		return equal == eq ? tau::_T() : tau::_F(); };
	// the comparison of @p x with 0
	auto with_0 = [eq](tref x) {
		return eq ? tau::build_bf_eq_0(x) : tau::build_bf_neq_0(x); };
	auto is_bound = [](const tau& x) {
		return x.is(tau::bf_t) || x.is(tau::bf_f); };
	// whether the type of @p x is a Boolean algebra: a point of an order that
	// is none (qlt) has no complement and no xor, and the owner's hook below
	// compares it
	auto of_algebra = [](const tau& x) {
		return x.is_ba_constant() && x.get_ba_type() > 0
			&& !pack_type_is_non_aba_omcat<node>(x.get_ba_type()); };

	//RULE(BF_EQ_SIMPLIFY, "0 = 0 ::= T.", "1 = 1 ::= T.", "0 = 1 ::= F.", "1 = 0 ::= F.")
	if (is_bound(a) && is_bound(b)) {
		HOOK_LOGGING(applied("0 or 1 = 0 or 1 ::= T or F.");)
		return when(a.is(tau::bf_t) == b.is(tau::bf_t));
	}
	//RULE(BF_DEF_SIMPLIFY_N, "{c} = 0 ::= T or F")
	if (b.is(tau::bf_f) && of_algebra(a)) {
		HOOK_LOGGING(applied("{c} = 0 ::= T or F");)
		const auto c = a.get_ba_constant();
		// A constant reading an uninterpreted constant is zero under a
		// condition on its value, which takes the place of the atom; a
		// condition that cannot be given leaves the atom, with the report.
		auto zc = constant_zero_condition<node>(c);
		if (!zc.has_value()) {
			note_pending_failure(std::move(zc));
			return tau::get_raw(v, ch, len, r);
		}
		if (tref cond = zc.value().value_or(nullptr); cond)
			return tau::get(eq ? cond : tau::build_wff_neg(cond), r);
		// An undecided constant leaves the atom, and a reason its answer must
		// give with the report (note_pending_undecided_reason); another failure
		// is reported by the decision that reaches the atom.
		auto is_zero = node::ba::is_zero(c);
		if (!is_zero.has_value()) {
			note_pending_undecided_reason(std::move(is_zero));
			return tau::get_raw(v, ch, len, r);
		}
		return when(is_zero.value());
	}
	//RULE(BF_DEF_SIMPLIFY_N, "{c} = 1 ::= T or F")
	// As `{c}' = 0`: the complement of c is empty. Over tau `'` is the
	// complement of a set of programs (tau_ba::operator~), so this is
	// "every program realizes c", for a literal the validity of its
	// specification (tau_ba::is_one); never the realizability of the
	// negated formula.
	if (b.is(tau::bf_t) && of_algebra(a)) {
		HOOK_LOGGING(applied("{c} = 1 ::= T or F");)
		const auto c = a.get_ba_constant();
		if (folds_exactly<node>(c))
			if (auto is_one = node::ba::is_one(c); is_one.has_value())
				return when(is_one.value());
		return tau::get(with_0(tau::build_bf_neg(arg1_fm(ch).get())), r);
	}

	// Rule {c} = {d} ::= {c} + {d} = 0
	// Over tau `+` is the symmetric difference of sets of programs
	// (tau_ba::operator+), so this is "the same programs realize c and d",
	// not the realizability of the exclusive or of their formulas.
	if (b.is_ba_constant() && a.get_ba_type() == b.get_ba_type()
		&& of_algebra(a))
	{
		// Identical operands are decided by the syntactic rules.
		if (arg1_fm(ch) != arg2_fm(ch)) {
			const auto k = a.get_ba_constant() ^ b.get_ba_constant();
			if (folds_exactly<node>(k))
				if (auto is_zero = node::ba::is_zero(k);
					is_zero.has_value())
				{
					HOOK_LOGGING(applied("{c} = {d} ::= T or F");)
					return when(is_zero.value());
				}
		}
		HOOK_LOGGING(applied("{c} = {d} ::= {c} + {d} = 0");)
		return tau::get(with_0(build_bf_xor<node>(
			arg1_fm(ch).get(), arg2_fm(ch).get())), r);
	}

	// The owning BA may decide the comparison
	const size_t type = comparison_ba_type<node>(arg1_fm(ch), arg2_fm(ch));
	if (auto hook_r = eq ? hooks_detail::try_wff_eq<node>(ch, r, type)
		: hooks_detail::try_wff_neq<node>(ch, r, type)) {
		HOOK_LOGGING(applied("Using the BA's own definition for = or !=.");)
		return *hook_r;
	}

	// Rule X = X ::= T
	if (arg1_fm(ch) == arg2_fm(ch)) {
		HOOK_LOGGING(applied("X = X ::= T");)
		return when(true);
	}
	// Rule X = X' ::= F
	if (a.is(tau::bf_neg) ? a[0] == arg2_fm(ch)
		: b.is(tau::bf_neg) && b[0] == arg1_fm(ch)) {
		HOOK_LOGGING(applied("X = X' ::= F");)
		return when(false);
	}
	// 1/0 = X ::= X = 1/0
	if (is_bound(a)) {
		HOOK_LOGGING(applied("1/0 = X ::= X = 1/0");)
		const tref x = arg2_fm(ch).get(), bound = arg1_fm(ch).get();
		return tau::get(eq ? tau::build_bf_eq(x, bound)
			: tau::build_bf_neq(x, bound), r);
	}
	return tau::get_raw(v, ch, len, r);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__HOOKS_WFF_TMPL_H__
