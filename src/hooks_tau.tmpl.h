// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// hooks_tau.tmpl.h - Tau-specific hooks: temporal and path operators,
// conditional, implication, equivalence, order comparisons, interval, shift.

#ifndef __IDNI__TAU__HOOKS_TAU_TMPL_H__
#define __IDNI__TAU__HOOKS_TAU_TMPL_H__

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "hooks"

namespace idni::tau_lang {


/** @internal @copydoc get_hook::unary_cte @endinternal */
template <NodeType node>
tref get_hook<node>::unary_cte(const tref* ch, bool keeps) {
	if (arg1(ch).is(tau::wff_t)) {
		HOOK_LOGGING(applied(keeps ? "op T ::= T." : "op T ::= F.");)
		return keeps ? tau::_T() : tau::_F();
	}
	if (arg1(ch).is(tau::wff_f)) {
		HOOK_LOGGING(applied(keeps ? "op F ::= F." : "op F ::= T.");)
		return keeps ? tau::_F() : tau::_T();
	}
	return nullptr;
}

// Whether @p f has the same value at every step of every trace: it reads no
// stream, no time point, no definition (which may read either), no
// temporal operator, and no variable but an uninterpreted constant. An
// uninterpreted constant is rigid: one value for the whole query. An
// ordinary variable or a capture is not: a substitution or a rule can put
// a stream in its place (`i (T U (x:sbf = 1)) [x:sbf/o1[t]:sbf]`).
template <NodeType node>
bool is_rigid_wff(tref f) {
	using tau = tree<node>;
	return !tau::get(f).find_top([](tref n) {
		const auto& t = tau::get(n);
		return t.is(tau::io_var) || t.is(tau::constraint)
			|| t.is(tau::ref) || t.is(tau::capture)
			|| (t.is(tau::variable) && !t.child_is(tau::uconst_name))
			|| is_temporal_quantifier<node>(n);
	});
}

// Whether @p f may read the current step outside every temporal operator:
// a stream at a relative step, a time constraint, or a definition, capture
// or variable that can bring one (a call's body, a substitution). Fixed
// steps and the reads under a temporal operator are bound.
template <NodeType node>
static bool may_read_open_step(tref f) {
	using tau = tree<node>;
	return tau::get(f).find_top_until([](tref n) {
		const auto& t = tau::get(n);
		if (t.is(tau::constraint) || t.is(tau::ref) || t.is(tau::capture))
			return true;
		if (t.is(tau::variable) && !t.child_is(tau::io_var)
			&& !t.child_is(tau::uconst_name)) return true;
		if (!t.is(tau::io_var)) return false;
		const tref off = t.child(1);
		return !off || !tau::get(off).has_child()
			|| !tau::get(off)[0].is_integer();
	}, [](tref n) {
		return is_temporal_quantifier<node>(n)
			|| tau::get(n).is(tau::ba_constant);
	}) != nullptr;
}

/** @internal @copydoc get_hook::wff_unary_cte @endinternal */
template <NodeType node>
tref get_hook<node>::wff_unary_cte(const node& v, const tref* ch, size_t len,
	tref r)
{
	HOOK_LOGGING(log("wff_unary_cte", v, ch, len, r);)
	//RULE(WFF_SIMPLIFY_ONE_5, "always T ::= T.")
	//RULE(WFF_SIMPLIFY_ZERO_5, "always F ::= F.")
	//RULE(WFF_SIMPLIFY_ONE_6, "sometimes T ::= T.")
	//RULE(WFF_SIMPLIFY_ZERO_6, "sometimes F ::= F.")
	if (tref c = unary_cte(ch, true)) return c;
	return tau::get_raw(v, ch, len, r);
}

/** @internal @copydoc get_hook::wff_binary_temporal @endinternal */
// Constant-operand laws that need no other temporal operator on the result.
// `F U ψ`, `T R ψ` and `F W ψ` are ψ at the current step, but they stay: a
// bare ψ that reads the step outside every temporal operator is refused
// from the user. `F S ψ` and `T T ψ` equal ψ at every step, and fold to it
// only when ψ reads no step outside its own temporal operators
// (may_read_open_step): a hook does not see whether the operator stands
// under another temporal operator, and at the top level `F S o1[t] = 1` is
// a statement of step 0 (o1[0] = 1), while a bare `o1[t] = 1` there reads
// t outside every temporal operator and is refused. Kept as written, the
// operator means exactly what it says at every level.
template <NodeType node>
tref get_hook<node>::wff_binary_temporal(const node& v, const tref* ch,
	size_t len, tref r)
{
	HOOK_LOGGING(log("wff_binary_temporal", v, ch, len, r);)
	const auto nt = logic_operator(ch).get_type();
	const bool l_t = arg1(ch).is(tau::wff_t), l_f = arg1(ch).is(tau::wff_f);
	const bool r_t = arg2(ch).is(tau::wff_t), r_f = arg2(ch).is(tau::wff_f);
	auto rhs = [&]() { return tau::get(arg2_fm(ch).get(), r); };
	// Rigid operands have one value at every step: `φ U ψ`, `φ R ψ`,
	// `φ S ψ` and `φ T ψ` are ψ, and `φ W ψ` is `φ || ψ`. So a game never
	// sees a constant's test as a temporal goal (`T U (<:c>:qlt = {2}:qlt)`
	// is `<:c>:qlt = {2}:qlt`).
	if (is_rigid_wff<node>(arg1_fm(ch).get())
		&& is_rigid_wff<node>(arg2_fm(ch).get()))
		return nt == tau::wff_weak_until
			? tau::get(tau::build_wff_or(arg1_fm(ch).get(),
				arg2_fm(ch).get()), r)
			: rhs();
	switch (nt) {
	case tau::wff_until:      // φ U T = T, φ U F = F
	case tau::wff_release:    // φ R T = T, φ R F = F
	case tau::wff_since:      // φ S T = T, φ S F = F
	case tau::wff_trigger:    // φ T T = T, φ T F = F
		if (r_t) return tau::_T();
		if (r_f) return tau::_F();
		// F S ψ = ψ, T T ψ = ψ, where the fold keeps every read bound
		if (((nt == tau::wff_since && l_f)
			|| (nt == tau::wff_trigger && l_t))
			&& !may_read_open_step<node>(arg2_fm(ch).get()))
				return rhs();
		break;
	case tau::wff_weak_until: // φ W T = T, T W ψ = T
		if (r_t || l_t) return tau::_T();
		break;
	default: break;
	}
	return tau::get_raw(v, ch, len, r);
}

/** @internal @copydoc get_hook::wff_conditional @endinternal */
template <NodeType node>
tref get_hook<node>::wff_conditional(
		[[maybe_unused]] const node& v,
		[[maybe_unused]] const tref* ch,
		[[maybe_unused]] size_t len,
		[[maybe_unused]] tref r) {
	HOOK_LOGGING(log("wff_conditional", v, ch, len, r);)
	//RULE(WFF_CONDITIONAL_SIMPLIFY_0, "F ? $X : $Y ::= $Y.")
	if (arg1(ch).is(tau::wff_f)) {
		HOOK_LOGGING(applied("F ? $X : $Y ::= $Y.");)
		return tau::get(arg3_fm(ch).get(), r);
	}
	//RULE(WFF_CONDITIONAL_SIMPLIFY_1, "T ? $X : $Y ::= $X.")
	if (arg1(ch).is(tau::wff_t)) {
		HOOK_LOGGING(applied("T ? $X : $Y ::= $X.");)
		return tau::get(arg2_fm(ch).get(), r);
	}
	//RULE(WFF_CONDITIONAL_SIMPLIFY_4, "$X ? $Y : $Y ::= $Y.")
	if (arg2_fm(ch) == arg3_fm(ch)) {
		HOOK_LOGGING(applied("$X ? $Y : $Y ::= $Y.");)
		return tau::get(arg3_fm(ch).get(), r);
	}
	return tau::get(tau::build_wff_conditional(
			arg1_fm(ch).get(), arg2_fm(ch).get(), arg3_fm(ch).get()), r);
}

/** @internal @copydoc get_hook::imply @endinternal */
template <NodeType node>
tref get_hook<node>::imply(const tree<node>& ante, const tree<node>& cons,
	tref r)
{
	//RULE(WFF_IMPLY_SIMPLIFY_0, "F -> $X ::= T.")
	if (ante[0].is(tau::wff_f)) {
		HOOK_LOGGING(applied("F -> $X ::= T.");)
		return tau::_T();
	}
	//RULE(WFF_IMPLY_SIMPLIFY_1, "T -> $X ::= $X.")
	if (ante[0].is(tau::wff_t)) {
		HOOK_LOGGING(applied("T -> $X ::= $X.");)
		return tau::get(cons.get(), r);
	}
	//RULE(WFF_IMPLY_SIMPLIFY_2, "$X -> F ::= ! $X.")
	if (cons[0].is(tau::wff_f)) {
		HOOK_LOGGING(applied("$X -> F ::= ! $X.");)
		return tau::get(tau::build_wff_neg(ante.get()), r);
	}
	//RULE(WFF_IMPLY_SIMPLIFY_3, "$X -> T ::= T.")
	if (cons[0].is(tau::wff_t)) {
		HOOK_LOGGING(applied("$X -> T ::= T.");)
		return tau::_T();
	}
	//RULE(WFF_IMPLY_SIMPLIFY_4, "$X -> $X ::= T.")
	if (ante == cons) {
		HOOK_LOGGING(applied("$X -> $X ::= T.");)
		return tau::_T();
	}
	return tau::get(tau::build_wff_imply(ante.get(), cons.get()), r);
}

/** @internal @copydoc get_hook::wff_imply @endinternal */
template <NodeType node>
tref get_hook<node>::wff_imply([[maybe_unused]] const node& v, const tref* ch,
	[[maybe_unused]] size_t len, tref r)
{
	HOOK_LOGGING(log("wff_imply", v, ch, len, r);)
	return imply(arg1_fm(ch), arg2_fm(ch), r);
}

/** @internal @copydoc get_hook::wff_rimply @endinternal */
template <NodeType node>
tref get_hook<node>::wff_rimply([[maybe_unused]] const node& v, const tref* ch,
	[[maybe_unused]] size_t len, tref r)
{
	HOOK_LOGGING(log("wff_rimply", v, ch, len, r);)
	// `$X <- $Y` is `$Y -> $X`.
	return imply(arg2_fm(ch), arg1_fm(ch), r);
}

/** @internal @copydoc get_hook::wff_equiv @endinternal */
template <NodeType node>
tref get_hook<node>::wff_equiv([[maybe_unused]] const node& v, const tref* ch,
	[[maybe_unused]] size_t len, [[maybe_unused]] tref r)
{
	HOOK_LOGGING(log("wff_equiv", v, ch, len, r);)
	//RULE(WFF_EQUIV_SIMPLIFY_0, "F <-> $X ::= ! $X.")
	if (arg1(ch).is(tau::wff_f)) {
		HOOK_LOGGING(applied("F <-> $X ::= ! $X.");)
		return tau::get(tau::build_wff_neg(arg2_fm(ch).get()), r);
	}
	//RULE(WFF_EQUIV_SIMPLIFY_1, "T <-> $X ::= $X.")
	if (arg1(ch).is(tau::wff_t)) {
		HOOK_LOGGING(applied("T <-> $X ::= $X.");)
		return tau::get(arg2_fm(ch).get(), r);
	}
	//RULE(WFF_EQUIV_SIMPLIFY_2, "$X <-> F ::= ! $X.")
	if (arg2(ch).is(tau::wff_f)) {
		HOOK_LOGGING(applied("$X <-> F ::= ! $X.");)
		return tau::get(tau::build_wff_neg(arg1_fm(ch).get()), r);
	}
	//RULE(WFF_EQUIV_SIMPLIFY_3, "$X <-> T ::= $X.")
	if (arg2(ch).is(tau::wff_t)) {
		HOOK_LOGGING(applied("$X <-> T ::= $X.");)
		return tau::get(arg1_fm(ch).get(), r);
	}
	//RULE(WFF_EQUIV_SIMPLIFY_4, "$X <-> $X ::= T.")
	if (arg1_fm(ch) == arg2_fm(ch)) {
		HOOK_LOGGING(applied("$X <-> $X ::= T.");)
		return tau::_T();
	}
	//RULE(WFF_EQUIV_SIMPLIFY_5, "$X <-> ! $X ::= F.")
	if (const tref negated = grandchild(arg2_fm(ch), tau::wff_neg, tau::wff);
		negated && tau::get(negated) == arg1_fm(ch)) {
		HOOK_LOGGING(applied("$X <-> ! $X ::= F.");)
		return tau::_F();
	}
	//RULE(WFF_EQUIV_SIMPLIFY_6, "! $X <-> $X ::= F.")
	if (const tref negated = grandchild(arg1_fm(ch), tau::wff_neg, tau::wff);
		negated && tau::get(negated) == arg2_fm(ch)) {
		HOOK_LOGGING(applied("! $X <-> $X ::= F.");)
		return tau::_F();
	}
	// A chain of `<->` and `^^`, flattened (hooks_detail::parity_rewrite):
	// the expansion reads both operands twice, so a flat chain of n
	// operands would otherwise expand to about 2^n leaves.
	if (auto p = hooks_detail::parity_rewrite<node>(arg1_fm(ch).get(),
		arg2_fm(ch).get(), true))
	{
		HOOK_LOGGING(applied("$X <-> $Y ::= parity of the chain.");)
		return tau::get(*p, r);
	}
	return tau::get(tau::build_wff_equiv(arg1_fm(ch).get(), arg2_fm(ch).get()), r);
}

namespace hooks_detail {

/// The rules of one order comparison `a op b`.
struct order_rules {
	const char* hook;           ///< the hook name, for the hook log
	const char* sym;            ///< the operator, for the hook log
	order_fold pair[2][2];      ///< both operands 0 or 1: [a is 1][b is 1]
	order_fold lhs[2];          ///< only a is 0 or 1: [a is 1]
	order_fold rhs[2];          ///< only b is 0 or 1: [b is 1]
	order_fold self;            ///< `x op x`
	bool self_needs_total;      ///< `self` holds only where the order is total
	// The Boolean-lattice definition of the operator: `a <= b` is
	// `a & b' = 0`, `a < b` is that and `a != b`; `negated` takes the
	// complement, `swapped` reads `b op a`.
	bool strict, negated, swapped;
};

// With 0 the bottom and 1 the top, a comparison with one constant operand is
// T, F or an equation of the other operand, and `a op b` gives what its
// mirror `b op' a` gives.
// A comparison with one constant side never becomes `!=` here: the anti-prenex
// rebuilds such atoms, and its negation normal form admits no `bf_neq`
// (anti_prenex/normalisers/nnf.h).
constexpr order_rules order_rules_of(order_op op) {
	using enum order_fold;
	switch (op) {
	case order_op::lt: return { "wff_lt", "<",
		{ { F, T }, { F, F } }, { neq0, F }, { F, neg_neq0 }, F, false,
		true, false, false };
	case order_op::nlt: return { "wff_nlt", "!<",
		{ { T, F }, { T, T } }, { eq0, T }, { T, neg_eq0 }, T, false,
		true, true, false };
	case order_op::lteq: return { "wff_lteq", "<=",
		{ { T, T }, { F, T } }, { T, neg_eq0 }, { eq0, T }, T, true,
		false, false, false };
	case order_op::nlteq: return { "wff_nlteq", "!<=",
		{ { F, F }, { T, F } }, { F, neg_neq0 }, { neq0, F }, F, true,
		false, true, false };
	case order_op::gt: return { "wff_gt", ">",
		{ { F, F }, { T, F } }, { F, neg_neq0 }, { neq0, F }, F, false,
		true, false, true };
	case order_op::ngt: return { "wff_ngt", "!>",
		{ { T, T }, { F, T } }, { T, neg_eq0 }, { eq0, T }, T, false,
		true, true, true };
	case order_op::gteq: return { "wff_gteq", ">=",
		{ { T, F }, { T, T } }, { eq0, T }, { T, neg_eq0 }, T, true,
		false, false, true };
	case order_op::ngteq: return { "wff_ngteq", "!>=",
		{ { F, T }, { F, F } }, { neq0, F }, { F, neg_neq0 }, F, true,
		false, true, true };
	}
	return {};
}

#define TAU_HOOKS_ORDER_OPS(X) \
	X(lt) X(nlt) X(lteq) X(nlteq) X(gt) X(ngt) X(gteq) X(ngteq)

/// `try_wff_<op>` of the order comparison @p op: the owner's fold, nullopt
/// when none folds.
template <order_op op, typename node_t>
std::optional<tref> try_wff_order(const tref* ch, tref r, size_t ba_type) {
#define TAU_HOOKS_ORDER_TRY(name) if constexpr (op == order_op::name) \
		return try_wff_##name<node_t>(ch, r, ba_type); else
	TAU_HOOKS_ORDER_OPS(TAU_HOOKS_ORDER_TRY)
	return std::nullopt;
#undef TAU_HOOKS_ORDER_TRY
}

/// `pack_ba_type_has_wff_<op>_hook` of the order comparison @p op: whether
/// the owner of @p ba_type defines the operator at all.
template <order_op op, typename node_t>
bool has_wff_order_hook(size_t ba_type) {
#define TAU_HOOKS_ORDER_HAS(name) if constexpr (op == order_op::name) \
		return pack_ba_type_has_wff_##name##_hook<node_t>(ba_type); else
	TAU_HOOKS_ORDER_OPS(TAU_HOOKS_ORDER_HAS)
	return false;
#undef TAU_HOOKS_ORDER_HAS
}

#undef TAU_HOOKS_ORDER_OPS

#ifdef HOOK_LOGGING_ENABLED
// The rule an order hook applied, as `0 < 1 ::= T.`; k1 / k2 are 0 or 1 for a
// constant operand, -1 for `$X`.
inline std::string order_rule_text(const order_rules& R, int k1, int k2,
	order_fold f)
{
	auto side = [](int k) { return k < 0 ? std::string("$X")
		: std::string(k ? "1" : "0"); };
	static const char* folds[] = { "", "T", "F", "$X = 0", "$X != 0",
		"$X' = 0", "$X' != 0" };
	return side(k1) + " " + R.sym + " " + (k1 < 0 && k2 < 0 ? "$X"
		: side(k2)) + " ::= " + folds[static_cast<int>(f)] + ".";
}
#endif // HOOK_LOGGING_ENABLED

} // namespace hooks_detail

/** @internal @copydoc get_hook::order_fold_to @endinternal */
template <NodeType node>
tref get_hook<node>::order_fold_to(hooks_detail::order_fold f, const tau& x,
	const tref* ch, tref r)
{
	using enum hooks_detail::order_fold;
	switch (f) {
	case none: return nullptr;
	case T: return tau::_T();
	case F: return tau::_F();
	default: break;
	}
	// Rewriting an order comparison into a complement equality holds only
	// where < is a Boolean lattice order, not where it is a linear one.
	if (pack_type_is_non_aba_omcat<node>(arg1_fm(ch).get_ba_type())
		|| pack_type_is_non_aba_omcat<node>(arg2_fm(ch).get_ba_type()))
		return nullptr;
	const bool neq = f == neq0 || f == neg_neq0;
	if (neq && !x[0].is_ba_constant()) return nullptr;
	// A constant inexact for its owner may leave the `!=` atom undecided.
	if (f == neg_neq0) {
		if (x[0].get_ba_type() == 0) return nullptr;
		const auto c = x[0].get_ba_constant();
		if (!folds_exactly<node>(c)) return nullptr;
		auto is_one = node::ba::is_one(c);
		if (!is_one.has_value()) return nullptr;
		return is_one.value() ? tau::_F() : tau::_T();
	}
	const tref t = f == neg_eq0 ? tau::build_bf_neg(x.get()) : x.get();
	if (!neq) return tau::get(tau::build_bf_eq_0(t), r);
	const tau& d = tau::get(tau::build_bf_neq_0(t));
	return d.equals_T() || d.equals_F() ? d.get() : nullptr;
}

/** @internal @copydoc get_hook::wff_order @endinternal */
template <NodeType node>
template <hooks_detail::order_op op>
tref get_hook<node>::wff_order(const node& v, const tref* ch, size_t len, tref r) {
	using namespace hooks_detail;
	static constexpr order_rules R = order_rules_of(op);
	HOOK_LOGGING(log(R.hook, v, ch, len, r);)
	if (tref order = pending_order<node>(ch[0]))
		return tau::get_raw(v, &order, 1, r);
	// Two concrete types are a type error: no rule decides or rewrites it.
	if (operand_types_clash(ch)) {
		HOOK_LOGGING(applied("X " + std::string(R.sym)
			+ " Y of two types ::= X " + R.sym + " Y.");)
		return tau::get_raw(v, ch, len, r);
	}
	const tau& a1 = arg1(ch);
	const tau& a2 = arg2(ch);
	// 0 against 0 is the same in every type, any other order is not
	if (orders_wait_for_types && !(a1.is(tau::bf_f) && a2.is(tau::bf_f))
		&& compares_untyped_terms<node>(ch[0]))
			return tau::get_raw(v, ch, len, r);
	// Of a type whose order reads its bits as signed numbers, neither the
	// bottom nor the top is an end: the owner decides every comparison.
	const bool ends = pack_ends_order<node>(arg1_fm(ch).get_ba_type())
		&& pack_ends_order<node>(arg2_fm(ch).get_ba_type());
	int k1 = !ends ? -1 : a1.is(tau::bf_f) ? 0 : a1.is(tau::bf_t) ? 1 : -1;
	int k2 = !ends ? -1 : a2.is(tau::bf_f) ? 0 : a2.is(tau::bf_t) ? 1 : -1;
	if (k1 >= 0 && k2 >= 0) {
		HOOK_LOGGING(applied(order_rule_text(R, k1, k2, R.pair[k1][k2]));)
		return R.pair[k1][k2] == order_fold::T ? tau::_T() : tau::_F();
	}
	// For the points of an order that is no Boolean algebra (qlt) the
	// typed 0 and 1 are the rationals 0 and 1, no ends: `x <= 1` is no
	// Boolean law there (two ends compare as the rationals do, above).
	if ((k1 >= 0) != (k2 >= 0)
		&& (pack_type_is_non_aba_omcat<node>(arg1_fm(ch).get_ba_type())
		|| pack_type_is_non_aba_omcat<node>(arg2_fm(ch).get_ba_type())))
		k1 = k2 = -1;
	// Under widening the typed 1 is the top of the declared type, not of the
	// width a term that needs more bits is compared at.
	if ((k1 == 1 || k2 == 1)
		&& hooks_detail::exceeds_type<node>(k1 >= 0 ? arg2_fm(ch) : arg1_fm(ch)))
		k1 = k2 = -1;
	if (k1 >= 0 || k2 >= 0) {
		const order_fold f = k1 >= 0 ? R.lhs[k1] : R.rhs[k2];
		const tau& x = k1 >= 0 ? arg2_fm(ch) : arg1_fm(ch);
		if (tref res = order_fold_to(f, x, ch, r)) {
			HOOK_LOGGING(applied(order_rule_text(R, k1, k2, f));)
			return res;
		}
	}
	if (R.self != order_fold::none && arg1_fm(ch) == arg2_fm(ch)
		&& (!R.self_needs_total
			|| order_is_total<node>(arg1_fm(ch).get(), arg2_fm(ch).get())))
	{
		HOOK_LOGGING(applied(order_rule_text(R, -1, -1, R.self));)
		return R.self == order_fold::T ? tau::_T() : tau::_F();
	}
	// The owning BA may define the operator differently
	const size_t cmp_ba = comparison_ba_type<node>(arg1_fm(ch), arg2_fm(ch));
	if (auto hook_r = try_wff_order<op, node>(ch, r, cmp_ba)) {
		HOOK_LOGGING(applied("Using the BA's own definition for "
			+ std::string(R.sym) + ".");)
		return *hook_r;
	}
	if (has_wff_order_hook<op, node>(cmp_ba))
		return tau::get_raw(v, ch, len, r);
	// The Boolean-lattice definition: `a <= b` is `a & b' = 0`.
	tref a = arg1_fm(ch).get(), b = arg2_fm(ch).get();
	if (R.swapped) std::swap(a, b);
	tref diff = build_bf_and<node>(a, build_bf_neg<node>(b));
	tref res;
	if (!R.strict) res = R.negated ? build_bf_neq_0<node>(diff)
		: build_bf_eq_0<node>(diff);
	else res = R.negated
		? build_wff_or<node>(build_bf_neq_0<node>(diff),
			build_bf_eq<node>(a, b))
		: build_wff_and<node>(build_bf_eq_0<node>(diff),
			build_bf_neq<node>(a, b));
	return tau::get(res, r);
}

/** @internal @copydoc get_hook::wff_interval @endinternal */
template <NodeType node>
tref get_hook<node>::wff_interval([[maybe_unused]] const node& v, const tref* ch,
	[[maybe_unused]] size_t len, [[maybe_unused]] tref r)
{
	HOOK_LOGGING(log("wff_interval", v, ch, len, r);)
	if (tref order = pending_order<node>(ch[0]))
		return tau::get_raw(v, &order, 1, r);
	// whole until it has a type: its sides are widened together (below)
	if (orders_wait_for_types && compares_untyped_terms<node>(ch[0]))
		return tau::get_raw(v, ch, len, r);

	tref x = arg1_fm(ch).get(), y = arg2_fm(ch).get(), z = arg3_fm(ch).get();
	// To a BA that widens its arithmetic an interval is one atom, whose
	// three sides are computed at one width, the widest any of them needs.
	// Split first and widened afterwards, each comparison would take its
	// own width and the middle term two values: in
	// `{2}:bv[2] <= 0 - {3} <= {3} + {3}` the subtraction wraps to 1 at
	// the two bits of the lower comparison and to 5 at the three bits of
	// the upper one, where one atom of three bits reads 2 <= 5 <= 6. So
	// the sides are widened here, together, and the split is of the
	// widened sides. They come back as they are when no side needs more
	// bits, and are not touched while no widening is on.
	if (idni::tau_lang::pack_widening_active<node>()) {
		// A side that calls a definition has no width until the call is
		// expanded, and the widening sees through no call. Split now, the
		// two comparisons would be widened apart once it is: with
		// `g(x:bv[2]) := x:bv[2].`, `g({2}:bv[2]) <= 0 - {3} <= {3} + {3}`
		// read the subtraction at two bits on one side and at three on
		// the other. So the interval stays whole; the expansion of the
		// call builds it again, and this hook widens it then.
		for (tref side : { x, y, z })
			if (tau::get(side).find_top(is<node, tau::bf_ref>) != nullptr)
				return tau::get_raw(v, ch, len, r);
		auto wide = idni::tau_lang::pack_widen_arithmetic<node>(ch[0]);
		// The sides need more bits than the BA's cap admits: the interval
		// stays whole, and the widening of the normalizer reports the cap
		// on it. Either comparison alone could be folded away or fit.
		if (!wide.has_value() || wide.value() == nullptr)
			return tau::get_raw(v, ch, len, r);
		const tau& w = tau::get(wide.value());
		if (w.is(tau::bf_interval))
			x = w.child(0), y = w.child(1), z = w.child(2);
	}
	// Every type reads `x <= y <= z` as `x <= y && y <= z`
	return tau::get(tau::build_bf_interval(x, y, z), r);
}

/** @internal @copydoc get_hook::shift @endinternal */
// Folds `n - k` over constants to the integer n - k; keeps a variable or
// capture offset raw, and returns nullptr when n < k: the rewriter reads a
// null instantiated body as "this rule does not apply", so a recurrence
// step that would reach a negative index is not taken. A negative n (a
// call written at a negative index, p[-1](y), matched by p[n]) is below
// every k: the rule does not apply there either, and the call is left for
// the semantic check, which names the negative index.
template <NodeType node>
tref get_hook<node>::shift(const node& v, const tref* ch, size_t len, tref r) {
	HOOK_LOGGING(log("shift", v, ch, len, r);)
	DBG(assert(len == 2);)
	// apply numerical simplifications
	// This node must have two children
	// The first node is either p::variable, p::capture, p::num or p::integer
	// The second node must be p::num
	const auto& c0 = tau::get(ch[0]);
	// A shift of a shift, (x - a) - b, is x - (a + b): a rule p[n] that
	// matches a call at x - a (a definition body's p[n-1](y), written out
	// by p[n](y) := p[n-1](y) for the time check) puts it in for its n.
	if (c0.is(tau::shift) && c0.children_size() == 2
		&& tau::get(c0.child(1)).is(tau::num)
		&& tau::get(ch[1]).is(tau::num))
	{
		return tau::get(v, { c0.child(0), tau::get_num(
			tau::get(c0.child(1)).get_num()
				+ tau::get(ch[1]).get_num()) }, r);
	}
	if (!c0.is(tau::integer) && !c0.is(tau::num)) {
		DBG(assert(c0.is(tau::variable) || c0.is(tau::capture));)
		return tau::get_raw(v, ch, len, r);
	}
	const int_t left = c0.is(tau::integer) ? c0.get_integer()
		: get_payload_int<node>(c0);
	if (left < 0) return nullptr; // a negative time point
	int_t right = -1;
	if (tau::get(ch[1]).is(tau::num))
		right = get_payload_int<node>(tau::get(ch[1]));
	DBG(assert(right >= 0);)
	if (left >= right) return tau::get(tau::get_integer(left - right), r);
	return nullptr; // a negative time point: the rule does not apply
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__HOOKS_TAU_TMPL_H__
