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
	case tau::wff_and:          return wff_and(v, ch, len, r);
	case tau::wff_or:           return wff_or(v, ch, len, r);
	case tau::wff_neg:          return wff_neg(v, ch, len, r);
	case tau::wff_xor:          return wff_xor(v, ch, len, r);
	case tau::constraint:       return wff_ctn(v, ch, len, r);
	case tau::bf_eq:            return wff_eq(v, ch, len, r);
	case tau::bf_neq:           return wff_neq(v, ch, len, r);
	case tau::wff_sometimes:
	case tau::wff_always:       return wff_unary_cte(v, ch, len, r);
	case tau::wff_until:
	case tau::wff_release:
	case tau::wff_weak_until:
	case tau::wff_since:
	case tau::wff_trigger:      return wff_binary_temporal(v, ch, len, r);
	case tau::wff_conditional:  return wff_conditional(v, ch, len, r);
	case tau::wff_imply:        return wff_imply(v, ch, len, r);
	case tau::wff_rimply:       return wff_rimply(v, ch, len, r);
	case tau::wff_equiv:        return wff_equiv(v, ch, len, r);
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

/** @internal @copydoc get_hook::wff_and @endinternal */
template <NodeType node>
tref get_hook<node>::wff_and(const node& v, const tref* ch, size_t len, tref r) {
	HOOK_LOGGING(log("wff_and", v, ch, len, r);)
	auto lhs = arg1_fm(ch).get();
	auto rhs = arg2_fm(ch).get();
	bool lhs_is_T = (lhs == tau::_T()) || arg1_fm(ch).equals_T();
	bool rhs_is_T = (rhs == tau::_T()) || arg2_fm(ch).equals_T();
	bool lhs_is_F = (lhs == tau::_F()) || arg1_fm(ch).equals_F();
	bool rhs_is_F = (rhs == tau::_F()) || arg2_fm(ch).equals_F();
	//RULE(WFF_SIMPLIFY_ONE_2, "T && $X ::= $X.")
	if (lhs_is_T) {
		HOOK_LOGGING(applied("T && $X ::= $X.");)
		if (rhs_is_T) return tau::_T();
		if (rhs_is_F) return tau::_F();
		return tau::get(rhs, r);
	}
	//RULE(WFF_SIMPLIFY_ONE_3, "$X && T ::= $X.")
	if (rhs_is_T) {
		HOOK_LOGGING(applied("$X && T ::= $X.");)
		if (lhs_is_F) return tau::_F();
		return tau::get(lhs, r);
	}
	//RULE(WFF_SIMPLIFY_ZERO_0, "F && $X ::= F.")
	if (lhs_is_F) {
		HOOK_LOGGING(applied("F && $X ::= F.");)
		return tau::_F();
	}
	//RULE(WFF_SIMPLIFY_ZERO_1, "$X && F ::= F.")
	if (rhs_is_F) {
		HOOK_LOGGING(applied("$X && F ::= F.");)
		return tau::_F();
	}
	//RULE(WFF_SIMPLIFY_SELF_0, "$X && $X ::= $X.")
	if (arg1_fm(ch) == arg2_fm(ch)) {
		HOOK_LOGGING(applied("$X && $X ::= $X.");)
		return tau::get(arg1_fm(ch).get(), r);
	}
	//RULE(WFF_SIMPLIFY_SELF_2, "$X && ! $X ::= F.")
	if (const tref negated = grandchild(arg2_fm(ch), tau::wff_neg, tau::wff);
		negated && tau::get(negated) == arg1_fm(ch))
	{
		HOOK_LOGGING(applied("$X && ! $X ::= F.");)
		return tau::_F();
	}
	//RULE(WFF_SIMPLIFY_SELF_4, "!$X && $X ::= F.")
	if (const tref negated = grandchild(arg1_fm(ch), tau::wff_neg, tau::wff);
		negated && tau::get(negated) == arg2_fm(ch))
	{
		HOOK_LOGGING(applied("!$X && $X ::= F.");)
		return tau::_F();
	}
	//RULE(BF_EQ_AND_SIMPLIFY_0, "$X != 0 && $X = 0 ::= F.")
	//RULE(BF_EQ_AND_SIMPLIFY_1, "$X = 0 && $X != 0 ::= F.")
	if (tref folded = join_time_bounds<node>(lhs, rhs, true))
		return tau::get(folded, r);
	return tau::get_raw(v, ch, len, r);
}

/** @internal @copydoc get_hook::wff_or @endinternal */
template <NodeType node>
tref get_hook<node>::wff_or(const node& v, const tref* ch, size_t len, tref r) {
	HOOK_LOGGING(log("wff_or", v, ch, len, r);)
	auto lhs = arg1_fm(ch).get();
	auto rhs = arg2_fm(ch).get();
	bool lhs_is_T = (lhs == tau::_T()) || arg1_fm(ch).equals_T();
	bool rhs_is_T = (rhs == tau::_T()) || arg2_fm(ch).equals_T();
	bool lhs_is_F = (lhs == tau::_F()) || arg1_fm(ch).equals_F();
	bool rhs_is_F = (rhs == tau::_F()) || arg2_fm(ch).equals_F();
	//RULE(WFF_SIMPLIFY_ONE_0, "T || $X ::= T.")
	if (lhs_is_T) {
		HOOK_LOGGING(applied("T || $X ::= T.");)
		return tau::_T();
	}
	//RULE(WFF_SIMPLIFY_ONE_1, "$X || T ::= T.")
	if (rhs_is_T) {
		HOOK_LOGGING(applied("$X || T ::= T.");)
		return tau::_T();
	}
	//RULE(WFF_SIMPLIFY_ZERO_2, "F || $X ::= $X.")
	if (lhs_is_F) {
		HOOK_LOGGING(applied("F || $X ::= $X.");)
		if (rhs_is_T) return tau::_T();
		if (rhs_is_F) return tau::_F();
		return tau::get(rhs, r);
	}
	//RULE(WFF_SIMPLIFY_ZERO_3, "$X || F ::= $X.")
	if (rhs_is_F) {
		HOOK_LOGGING(applied("$X || F ::= $X.");)
		if (lhs_is_T) return tau::_T();
		return tau::get(lhs, r);
	}
	//RULE(WFF_SIMPLIFY_SELF_1, "$X || $X ::= $X.")
	if (arg1_fm(ch) == arg2_fm(ch)) {
		HOOK_LOGGING(applied("$X || $X ::= $X.");)
		return tau::get(arg1_fm(ch).get(), r);
	}
	//RULE(WFF_SIMPLIFY_SELF_3, "$X || ! $X ::= T.")
	if (const tref negated = grandchild(arg2_fm(ch), tau::wff_neg, tau::wff);
			negated && tau::get(negated) == arg1_fm(ch))
	{
		HOOK_LOGGING(applied("$X || ! $X ::= T.");)
		return tau::_T();
	}
	//RULE(WFF_SIMPLIFY_SELF_5, "!$X || $X ::= T.")
	if (const tref negated = grandchild(arg1_fm(ch), tau::wff_neg, tau::wff);
			negated && tau::get(negated) == arg2_fm(ch))
	{
		HOOK_LOGGING(applied("!$X || $X ::= T.");)
		return tau::_T();
	}
	//RULE(BF_EQ_OR_SIMPLIFY_0, "$X != 0 || $X = 0 ::= T.")
	//RULE(BF_EQ_OR_SIMPLIFY_1, "$X = 0 || $X != 0 ::= T.")
	if (tref folded = join_time_bounds<node>(lhs, rhs, false))
		return tau::get(folded, r);
	return tau::get_raw(v, ch, len, r);
}

/** @internal @copydoc get_hook::ctn_neg @endinternal */
template <NodeType node>
tref get_hook<node>::ctn_neg(const tree<node>& n) {
	auto num    = n.find_top(is<node, tau::num>);
	auto ctnvar = n.find_top(is<node, tau::ctnvar>);
	auto op = n[0][0].get_type();
	switch (op) {
		//RULE(BF_PUSH_NEGATION_INWARDS_2, "($X != $Y)' := $X = $Y.")
	case tau::ctn_neq:
		HOOK_LOGGING(applied("($X != $Y)' := $X = $Y.");)
		return tau::build_wff_ctn_eq(ctnvar, num);
		//RULE(BF_PUSH_NEGATION_INWARDS_3, "($X = $Y)' := $X != $Y.")
	case tau::ctn_eq:
		HOOK_LOGGING(applied("($X = $Y)' := $X != $Y.");)
		return tau::build_wff_ctn_neq(ctnvar, num);
		//RULE(BF_PUSH_NEGATION_INWARDS_4, "($X >= $Y)' := $X < $Y.")
	case tau::ctn_gteq:
		HOOK_LOGGING(applied("($X >= $Y)' := $X < $Y.");)
		return tau::build_wff_ctn_lt(ctnvar, num);
		//RULE(BF_PUSH_NEGATION_INWARDS_5, "($X > $Y)' := $X <= $Y.")
	case tau::ctn_gt:
		HOOK_LOGGING(applied("($X > $Y)' := $X <= $Y.");)
		return tau::build_wff_ctn_lteq(ctnvar, num);
		//RULE(BF_PUSH_NEGATION_INWARDS_6, "($X <= $Y)' := $X > $Y.")
	case tau::ctn_lteq:
		HOOK_LOGGING(applied("($X <= $Y)' := $X > $Y.");)
		return tau::build_wff_ctn_gt(ctnvar, num);
		//RULE(BF_PUSH_NEGATION_INWARDS_7, "($X < $Y)' := $X >= $Y.")
	case tau::ctn_lt:
		HOOK_LOGGING(applied("($X < $Y)' := $X >= $Y.");)
		return tau::build_wff_ctn_gteq(ctnvar, num);
	default: return build_wff_neg<node>(n.get());
	}
	return nullptr;
}

/** @internal @copydoc get_hook::wff_neg @endinternal */
template <NodeType node>
tref get_hook<node>::wff_neg(const node& v, const tref* ch, size_t len, tref r) {
	HOOK_LOGGING(log("wff_neg", v, ch, len, r);)
	DBG(assert(len == 1));
	//RULE(WFF_SIMPLIFY_ONE_4, " ! T ::= F.")
	//RULE(WFF_SIMPLIFY_ZERO_4, "! F ::= T.")
	if (tref c = unary_cte(ch, false)) return c;
	//RULE(WFF_ELIM_DOUBLE_NEGATION_0, "! ! $X ::=  $X.")
	if (const tref double_neg = grandchild(arg1_fm(ch),
		tau::wff_neg, tau::wff);
		double_neg) {
		HOOK_LOGGING(applied("! ! $X ::=  $X.");)
		return tau::get(double_neg, r);
	}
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

/** @internal @copydoc get_hook::wff_xor @endinternal */
template <NodeType node>
tref get_hook<node>::wff_xor([[maybe_unused]] const node& v, const tref* ch,
	[[maybe_unused]] size_t len, [[maybe_unused]] tref r)
{
	HOOK_LOGGING(log("wff_xor", v, ch, len, r);)
	//RULE(BF_XOR_SIMPLIFY_0, "$X ^ F ::= $X.")
	if (arg2(ch).is(tau::wff_f)) {
		HOOK_LOGGING(applied("$X ^ F ::= $X.");)
		return tau::get(arg1_fm(ch).get(), r);
	}
	//RULE(BF_XOR_SIMPLIFY_1, "F ^ $X ::= $X.")
	if (arg1(ch).is(tau::wff_f)) {
		HOOK_LOGGING(applied("F ^ $X ::= $X.");)
		return tau::get(arg2_fm(ch).get(), r);
	}
	//RULE(BF_XOR_SIMPLIFY_2, "$X ^ $X ::= F.")
	if (arg1_fm(ch) == arg2_fm(ch)) {
		HOOK_LOGGING(applied("$X ^ $X ::= F.");)
		return tau::_F();
	}
	//RULE(BF_XOR_SIMPLIFY_3, "$X ^ ! $X ::= T.")
	if (const tref negated = grandchild(arg2_fm(ch), tau::wff_neg, tau::wff);
			negated && tau::get(negated) == arg1_fm(ch))
	{
		HOOK_LOGGING(applied("$X ^ ! $X ::= T.");)
		return tau::_T();
	}
	//RULE(BF_XOR_SIMPLIFY_4, "! $X ^ $X ::= T.")
	if (const tref negated = grandchild(arg1_fm(ch), tau::wff_neg, tau::wff);
			negated && tau::get(negated) == arg2_fm(ch))
	{
		HOOK_LOGGING(applied("! $X ^ $X ::= T.");)
		return tau::_T();
	}
	//RULE(BF_XOR_SIMPLIFY_5, "$X ^ T ::= ! $X.")
	if (arg2(ch).is(tau::wff_t)) {
		HOOK_LOGGING(applied("$X ^ T ::= ! $X.");)
		return tau::get(tau::build_wff_neg(arg1_fm(ch).get()), r);
	}
	//RULE(BF_XOR_SIMPLIFY_6, "T ^ $X ::= ! $X.")
	if (arg1(ch).is(tau::wff_t)) {
		HOOK_LOGGING(applied("T ^ $X ::= ! $X.");)
		return tau::get(tau::build_wff_neg(arg2_fm(ch).get()), r);
	}
	// A chain of `^^` and `<->`, flattened (hooks_detail::parity_rewrite).
	if (auto p = hooks_detail::parity_rewrite<node>(arg1_fm(ch).get(),
		arg2_fm(ch).get(), false))
	{
		HOOK_LOGGING(applied("$X ^^ $Y ::= parity of the chain.");)
		return tau::get(*p, r);
	}
	return tau::get(tau::build_wff_xor(arg1_fm(ch).get(), arg2_fm(ch).get()), r);
}

/** @internal @copydoc get_hook::wff_ctn @endinternal */
template <NodeType node>
tref get_hook<node>::wff_ctn(const node& v, const tref* ch, size_t len, tref r) {
	HOOK_LOGGING(log("wff_ctn", v, ch, len, r);)
	tref n = tau::get_raw(v, ch, len, r);
	const auto& t = tau::get(n);
	tref num    = t.find_top(is<node, tau::num>);
	tref ctnvar = t.find_top(is<node, tau::ctnvar>);
	size_t op = t[0][0].get_type();
	// `k > t` becomes `t < k`: the negation rules of ctn_neg and the flag
	// rule of transform_ctn_to_streams read the numeral on the right.
	if (t[0][0][0].is(tau::num)) switch (op) {
	case tau::ctn_gteq:
		return tau::get(tau::build_wff_ctn_lteq(ctnvar, num), r);
	case tau::ctn_gt:
		return tau::get(tau::build_wff_ctn_lt(ctnvar, num), r);
	case tau::ctn_lteq:
		return tau::get(tau::build_wff_ctn_gteq(ctnvar, num), r);
	case tau::ctn_lt:
		return tau::get(tau::build_wff_ctn_gt(ctnvar, num), r);
	}
	switch (op) {
	case tau::ctn_eq: return tau::get(tau::build_wff_and(
				tau::build_wff_ctn_lteq(ctnvar, num),
				tau::build_wff_ctn_gteq(ctnvar, num)), r);
	case tau::ctn_neq: return tau::get(tau::build_wff_or(
				tau::build_wff_ctn_lt(ctnvar, num),
				tau::build_wff_ctn_gt(ctnvar, num)), r);
	}
	return n;
}

/** @internal @copydoc get_hook::wff_eq @endinternal */
template <NodeType node>
tref get_hook<node>::wff_eq(const node& v, const tref* ch, size_t len, tref r) {
	HOOK_LOGGING(log("wff_eq", v, ch, len, r);)
	// Two concrete types are a type error: no rule decides or rewrites it.
	if (operand_types_clash(ch)) {
		HOOK_LOGGING(applied("X = Y of two types ::= X = Y.");)
		return tau::get_raw(v, ch, len, r);
	}
	// A constant that is 0 or 1 by a condition on the uninterpreted
	// constants: the case split on that condition.
	if (auto split = split_comparison<node>(v, ch, len))
		return tau::get(*split, r);

	//RULE(BF_EQ_SIMPLIFY_0, "1 = 0 ::= F.")
	if (arg1(ch).is(tau::bf_t) && arg2(ch).is(tau::bf_f)) {
		HOOK_LOGGING(applied("1 = 0 ::= F.");)
		return tau::_F();
	}
	//RULE(BF_EQ_SIMPLIFY_1, "0 = 0 ::= T.")
	if (arg1(ch).is(tau::bf_f) && arg2(ch).is(tau::bf_f)) {
		HOOK_LOGGING(applied("0 = 0 ::= T.");)
		return tau::_T();
	}
	//RULE(BF_DEF_SIMPLIFY_0, "0 = 1")
	if (arg1(ch).is(tau::bf_f) && arg2(ch).is(tau::bf_t)) {
		HOOK_LOGGING(applied("0 = 1 ::= F.");)
		return tau::_F();
	}
	//RULE(BF_DEF_SIMPLIFY_1, "1 = 1")
	if (arg1(ch).is(tau::bf_t) && arg2(ch).is(tau::bf_t)) {
		HOOK_LOGGING(applied("1 = 1 ::= T.");)
		return tau::_T();
	}
	//RULE(BF_DEF_SIMPLIFY_N, "{c} = 0 ::= T or F"): this should never happen
	if (arg1(ch).is_ba_constant() && arg1(ch).get_ba_type() > 0
		&& arg2(ch).is(tau::bf_f)
		&& !pack_type_is_non_aba_omcat<node>(arg1(ch).get_ba_type()))
	{
		HOOK_LOGGING(applied("{c} = 0 ::= T or F");)
		return wff_eq_cte(v, ch, len, r);
	}
	//RULE(BF_DEF_SIMPLIFY_N, "{c} = 1 ::= T or F")
	// As `{c}' = 0`: the complement of c is empty. Over tau `'` is the
	// complement of a set of programs (tau_ba::operator~), so this is
	// "every program realizes c", for a literal the validity of its
	// specification (tau_ba::is_one); never the realizability of the
	// negated formula.
	if (arg1(ch).is_ba_constant() && arg1(ch).get_ba_type() > 0
		&& arg2(ch).is(tau::bf_t)
		&& !pack_type_is_non_aba_omcat<node>(arg1(ch).get_ba_type()))
	{
		HOOK_LOGGING(applied("{c} = 1 ::= T or F");)
		const auto c = arg1(ch).get_ba_constant();
		if (folds_exactly<node>(c))
			if (auto is_one = node::ba::is_one(c); is_one.has_value())
				return is_one.value() ? tau::_T() : tau::_F();
		// An inexact or undecided constant leaves the atom: its owner's
		// hook or the normalization that reaches it decides it.
		return tau::get(tau::build_bf_eq_0(tau::build_bf_neg(
			arg1_fm(ch).get())), r);
	}

	// Rule {c} = {d} ::= {c} + {d} = 0
	// (not for the points of an order that is no Boolean algebra, qlt:
	// they have no xor, and the owner's hook below compares them). Over
	// tau `+` is the symmetric difference of sets of programs
	// (tau_ba::operator+), so this is "the same programs realize c and d",
	// not the realizability of the exclusive or of their formulas.
	if (arg1(ch).is_ba_constant() && arg2(ch).is_ba_constant())
		if (size_t t = arg1(ch).get_ba_type();
			t > 0 && t == arg2(ch).get_ba_type()
			&& !pack_type_is_non_aba_omcat<node>(t)) {
			// Identical operands are decided by the syntactic rules.
			if (arg1_fm(ch) != arg2_fm(ch)) {
				const auto k = arg1(ch).get_ba_constant()
					^ arg2(ch).get_ba_constant();
				if (folds_exactly<node>(k))
					if (auto is_zero = node::ba::is_zero(k);
						is_zero.has_value())
					{
						HOOK_LOGGING(applied("{c} = {d} ::= T or F");)
						return is_zero.value()
							? tau::_T() : tau::_F();
					}
			}
			HOOK_LOGGING(applied("{c} = {d} ::= {c} + {d} = 0");)
			return tau::get(tau::build_bf_eq_0(
				build_bf_xor<node>(
					arg1_fm(ch).get(), arg2_fm(ch).get())), r);
			}

	// The owning BA may decide the equation
	if (auto hook_r = hooks_detail::try_wff_eq<node>(ch, r,
		comparison_ba_type<node>(arg1_fm(ch), arg2_fm(ch)))) {
		HOOK_LOGGING(applied("Using the BA's own definition for =.");)
		return *hook_r;
	}

	// Rule X = X ::= T
	if (arg1_fm(ch) == arg2_fm(ch)) {
		HOOK_LOGGING(applied("X = X ::= T");)
		return tau::_T();
	}

	//Rule X = X' ::= F
	if (arg1(ch).is(tau::bf_neg)) {
		if (arg1(ch)[0] == arg2_fm(ch)) {
			HOOK_LOGGING(applied("X' = X ::= F");)
			return tau::_F();
		}
	} else if (arg2(ch).is(tau::bf_neg)) {
		if (arg2(ch)[0] == arg1_fm(ch)) {
			HOOK_LOGGING(applied("X = X' ::= F");)
			return tau::_F();
		}
	}

	//1/0 = X ::= X = 1/0
	if (arg1(ch).is(tau::bf_t) || arg1(ch).is(tau::bf_f)) {
		HOOK_LOGGING(applied("1/0 = X ::= X = 1/0");)
		return tau::get(tau::build_bf_eq(arg2_fm(ch).get(),
			arg1_fm(ch).get()), r);
	}

	return tau::get_raw(v, ch, len, r);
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

/** @internal @copydoc get_hook::wff_eq_cte @endinternal */
template <NodeType node>
tref get_hook<node>::wff_eq_cte(const node& v, const tref* ch, size_t len, tref r) {
	HOOK_LOGGING(log("wff_eq_cte", v, ch, len, r);)
	auto l = tt(ch[0]) | tau::bf | tau::ba_constant;
	if (!l) return tau::get_raw(v, ch, len, r);
	// A constant reading an uninterpreted constant is zero under a
	// condition on its value, which takes the place of the atom; a
	// condition that cannot be given leaves the atom, with the report.
	auto zc = constant_zero_condition<node>(l | tt::ba_constant);
	if (!zc.has_value()) {
		note_pending_failure(std::move(zc));
		return tau::get_raw(v, ch, len, r);
	}
	if (tref cond = zc.value().value_or(nullptr); cond)
		return tau::get(cond, r);
	// An undecided constant leaves the atom, and a reason its answer must
	// give with the report (note_pending_undecided_reason); another failure
	// is reported by the decision that reaches the atom.
	auto is_zero = node::ba::is_zero(l | tt::ba_constant);
	if (!is_zero.has_value()) {
		note_pending_undecided_reason(std::move(is_zero));
		return tau::get_raw(v, ch, len, r);
	}
	return is_zero.value() ? tau::_T() : tau::_F();
}

/** @internal @copydoc get_hook::wff_neq @endinternal */
template <NodeType node>
tref get_hook<node>::wff_neq(const node& v, const tref* ch, size_t len, tref r) {
	HOOK_LOGGING(log("wff_neq", v, ch, len, r);)
	// Two concrete types are a type error: no rule decides or rewrites it.
	if (operand_types_clash(ch)) {
		HOOK_LOGGING(applied("X != Y of two types ::= X != Y.");)
		return tau::get_raw(v, ch, len, r);
	}
	// A constant that is 0 or 1 by a condition on the uninterpreted
	// constants: the case split on that condition.
	if (auto split = split_comparison<node>(v, ch, len))
		return tau::get(*split, r);

	//RULE(BF_NEQ_SIMPLIFY_0, "0 != 0 ::= F.")
	if (arg1(ch).is(tau::bf_f) && arg2(ch).is(tau::bf_f)) {
		HOOK_LOGGING(applied("0 != 0 ::= F.");)
		return tau::_F();
	}
	//RULE(BF_NEQ_SIMPLIFY_1, "1 != 0 ::= T.")
	if (arg1(ch).is(tau::bf_t) && arg2(ch).is(tau::bf_f)) {
		HOOK_LOGGING(applied("1 != 0 ::= T.");)
		return tau::_T();
	}
	//RULE(BF_NEQ_SIMPLIFY_2, "0 != 1 ::= T.")
	if (arg1(ch).is(tau::bf_f) && arg2(ch).is(tau::bf_t)) {
		HOOK_LOGGING(applied("0 != 1 ::= T.");)
		return tau::_T();
	}
	//RULE(BF_NEQ_SIMPLIFY_3, "1 != 1 ::= F.")
	if (arg1(ch).is(tau::bf_t) && arg2(ch).is(tau::bf_t)) {
		HOOK_LOGGING(applied("1 != 1 ::= F.");)
		return tau::_F();
	}
	//RULE(BF_DEF_SIMPLIFY_N, "{c} != 0 ::= T or F")
	if (arg1(ch).is_ba_constant() && arg1(ch).get_ba_type() > 0
		&& arg2(ch).is(tau::bf_f)
		&& !pack_type_is_non_aba_omcat<node>(arg1(ch).get_ba_type()))
	{
		HOOK_LOGGING(applied("{c} != 0 ::= T or F");)
		return wff_neq_cte(v, ch, len, r);
	}
	//RULE(BF_DEF_SIMPLIFY_N, "{c} != 1 ::= T or F")
	// As `{c}' != 0`, with the set complement over tau (see `{c} = 1`).
	if (arg1(ch).is_ba_constant() && arg1(ch).get_ba_type() > 0
		&& arg2(ch).is(tau::bf_t)
		&& !pack_type_is_non_aba_omcat<node>(arg1(ch).get_ba_type()))
	{
		HOOK_LOGGING(applied("{c} != 1 ::= T or F");)
		const auto c = arg1(ch).get_ba_constant();
		if (folds_exactly<node>(c))
			if (auto is_one = node::ba::is_one(c); is_one.has_value())
				return is_one.value() ? tau::_F() : tau::_T();
		// An inexact or undecided constant leaves the atom: its owner's
		// hook or the normalization that reaches it decides it.
		return tau::get(tau::build_bf_neq_0(tau::build_bf_neg(
			arg1_fm(ch).get())), r);
	}

	// Rule {c} != {d} ::= {c} + {d} != 0
	// (not for the points of an order that is no Boolean algebra, qlt:
	// they have no xor, and the owner's hook below compares them), with
	// the symmetric difference of sets over tau (see `{c} = {d}`).
	if (arg1(ch).is_ba_constant() && arg2(ch).is_ba_constant())
		if (size_t t = arg1(ch).get_ba_type();
			t > 0 && t == arg2(ch).get_ba_type()
			&& !pack_type_is_non_aba_omcat<node>(t)) {
			// Identical operands are decided by the syntactic rules.
			if (arg1_fm(ch) != arg2_fm(ch)) {
				const auto k = arg1(ch).get_ba_constant()
					^ arg2(ch).get_ba_constant();
				if (folds_exactly<node>(k))
					if (auto is_zero = node::ba::is_zero(k);
						is_zero.has_value())
					{
						HOOK_LOGGING(applied("{c} != {d} ::= T or F");)
						return is_zero.value()
							? tau::_F() : tau::_T();
					}
			}
			HOOK_LOGGING(applied("{c} != {d} ::= {c} + {d} != 0");)
			return tau::get(tau::build_bf_neq_0(
				build_bf_xor<node>(
					arg1_fm(ch).get(), arg2_fm(ch).get())), r);
		}

	// The owning BA may decide the disequation
	if (auto hook_r = hooks_detail::try_wff_neq<node>(ch, r,
		comparison_ba_type<node>(arg1_fm(ch), arg2_fm(ch)))) {
		HOOK_LOGGING(applied("Using the BA's own definition for !=.");)
		return *hook_r;
	}

	//Rule X != X ::= F
	if (arg1_fm(ch) == arg2_fm(ch)) {
		HOOK_LOGGING(applied("X != X ::= F");)
		return tau::_F();
	}

	//Rule X != X' ::= T
	if (arg1(ch).is(tau::bf_neg)) {
		if (arg1(ch)[0] == arg2_fm(ch)) {
			HOOK_LOGGING(applied("X' != X ::= T");)
			return tau::_T();
		}
	} else if (arg2(ch).is(tau::bf_neg)) {
		if (arg2(ch)[0] == arg1_fm(ch)) {
			HOOK_LOGGING(applied("X != X' ::= T");)
			return tau::_T();
		}
	}

	//1/0 != X ::= X != 1/0
	if (arg1(ch).is(tau::bf_t) || arg1(ch).is(tau::bf_f)) {
		HOOK_LOGGING(applied("1/0 != X ::= X != 1/0");)
		return tau::get(tau::build_bf_neq(arg2_fm(ch).get(),
			arg1_fm(ch).get()), r);
	}

	return tau::get_raw(v, ch, len, r);
}

/** @internal @copydoc get_hook::wff_neq_cte @endinternal */
template <NodeType node>
tref get_hook<node>::wff_neq_cte(const node& v, const tref* ch, size_t len, tref r) {
	HOOK_LOGGING(log("wff_neq_cte", v, ch, len, r);)
	auto l = tt(ch[0]) | tau::bf | tau::ba_constant;
	if (!l.has_value()) return tau::get_raw(v, ch, len, r);
	// A constant reading an uninterpreted constant is zero under a
	// condition on its value, which takes the place of the atom; a
	// condition that cannot be given leaves the atom, with the report.
	auto zc = constant_zero_condition<node>(l | tt::ba_constant);
	if (!zc.has_value()) {
		note_pending_failure(std::move(zc));
		return tau::get_raw(v, ch, len, r);
	}
	if (tref cond = zc.value().value_or(nullptr); cond)
		return tau::get(tau::build_wff_neg(cond), r);
	// An undecided constant leaves the atom, and a reason its answer must
	// give with the report (note_pending_undecided_reason); another failure
	// is reported by the decision that reaches the atom.
	auto is_zero = node::ba::is_zero(l | tt::ba_constant);
	if (!is_zero.has_value()) {
		note_pending_undecided_reason(std::move(is_zero));
		return tau::get_raw(v, ch, len, r);
	}
	return is_zero.value() ? tau::_F() : tau::_T();
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__HOOKS_WFF_TMPL_H__
