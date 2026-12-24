// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// hooks_bf.tmpl.h - BF hooks: helpers, primitives, term ops, CTE.
// Definitions of the `get_hook` members declared in hooks.h that rewrite
// terms (`bf` nodes) and fold `0`, `1` and a syntactically zero or one
// constant.

#ifndef __IDNI__TAU__HOOKS_BF_TMPL_H__
#define __IDNI__TAU__HOOKS_BF_TMPL_H__

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "hooks"

namespace idni::tau_lang {

namespace hooks_detail {

/// @brief @p BA's term hooks retype the constant of a cast:
/// `term_cast(symbol, ba_type)`.
template <typename node_t, typename BA>
concept ba_has_term_cast_hook = requires(tref symbol, size_t ba_type) {
	ba_term_hooks<BA, node_t>::term_cast(symbol, ba_type); };

/**
 * @brief Cast @p symbol to @p ba_type through the BA owning that type.
 *
 * @param symbol The raw `bf` node built for the cast.
 * @param ba_type Target BA type id.
 * @return The owner's cast result; nullptr when no BA owns the type or none
 * defines the hook, so the caller keeps the symbol it already built. An
 * owner that declines the cast returns @p symbol itself, which is the same
 * answer.
 */
template <typename node_t>
tref try_term_cast(tref symbol, size_t ba_type) {
	return pack_owner_apply<node_t>(ba_type, [&]<typename BA>()
		-> std::optional<tref> {
			if constexpr (ba_has_term_cast_hook<node_t, BA>)
				return ba_term_hooks<BA, node_t>::term_cast(
					symbol, ba_type);
			return std::nullopt;
		}).value_or(nullptr);
}

/**
 * @brief Whether the BA owning @p ba_type defines its own cast hook.
 *
 * Such a BA decides every cast to its types itself: for bitvectors a cast
 * to the operand's own width can be a boundary, as in `(bv[8]) (x * y)`
 * under widening, where the product inside wraps and the sum outside does
 * not.
 */
template <typename node_t>
bool owner_casts(size_t ba_type) {
	return pack_owner_apply<node_t>(ba_type, []<typename BA>()
		-> std::optional<bool> {
			return ba_has_term_cast_hook<node_t, BA>;
		}).value_or(false);
}

/**
 * @brief Whether a fold whose value depends on the width the term is
 * computed at (a complement, the top element) waits, for a term of type
 * @p ba_type: its owner widens arithmetic to a width not known yet
 * (`pack_widening_holds_folds`).
 */
template <typename node_t>
bool width_folds_wait(size_t ba_type) {
	return pack_widening_holds_folds<node_t>(ba_type);
}

/**
 * @brief Whether a fold that reads the top element of the type as a bound
 * of @p x, or that drops @p x, waits: @p x needs more bits than its type
 * until its owner's widening runs (`pack_widening_exceeds_type`).
 */
template <typename node_t>
bool exceeds_type(const tree<node_t>& x) {
	return pack_widening_exceeds_type<node_t>(x.get_ba_type(), x.get());
}

} // namespace hooks_detail

#ifdef HOOK_LOGGING_ENABLED
// Trace-logs the node a hook built (null when it built none).
template <NodeType node>
void hook_result(tref ret) {
	LOG_TRACE << "hook_result/ret: " << LOG_VAL(ret);
}
#endif // HOOK_LOGGING_ENABLED

template <NodeType node>
tref get_hook<node>::operator()(const node& v, const tref* ch, size_t len,
	tref r)
{
	HOOK_LOGGING(if (v.nt==tau::bf || v.nt==tau::wff || v.nt==tau::shift)
		log("- HOOK    -", v, ch, len, r, true);)
	tref ret = nullptr;
	if      (v.nt == tau::bf)          ret = term( v, ch, len, r);
	else if (v.nt == tau::wff)         ret = wff(  v, ch, len, r);
	else if (v.nt == tau::shift)       ret = shift(v, ch, len, r);
	else return tau::get_raw(v, ch, len, r);

	HOOK_LOGGING(hook_result<node>(ret);)
	return ret;
}

#ifdef HOOK_LOGGING_ENABLED
// Trace-logs the node type and the children a hook is called with.
template <NodeType node>
void get_hook<node>::log([[maybe_unused]] const char* msg, const node& v,
	const tref* ch, size_t len, [[maybe_unused]] tref r,
	bool track_each_call)
{
	if (!track_each_call) return;
	LOG_TRACE << "log/v: " << LOG_NT(v.nt);
	LOG_TRACE << "log/ch: " << LOG_VAL(trefs(ch, ch + len));
}
// Trace-logs that a hook rewrite rule fired, naming the rule.
inline void applied(const std::string& rule) {
	LOG_TRACE << "applied/rule: " << LOG_RULE_COLOR << rule << TC.CLEAR();
}
#endif // HOOK_LOGGING_ENABLED

template <NodeType node>
const tree<node>& get_hook<node>::arg1(const tref* ch) {
	return tau::get(ch[0])[0][0];
}

template <NodeType node>
const tree<node>& get_hook<node>::arg2(const tref* ch) {
	return tau::get(ch[0])[1][0];
}

template <NodeType node>
const tree<node>& get_hook<node>::arg3(const tref* ch) {
	return tau::get(ch[0])[2][0];
}

template <NodeType node>
const tree<node>& get_hook<node>::arg1_fm(const tref* ch) {
	return tau::get(ch[0])[0];
}

template <NodeType node>
const tree<node>& get_hook<node>::arg2_fm(const tref* ch) {
	return tau::get(ch[0])[1];
}

template <NodeType node>
const tree<node>& get_hook<node>::arg3_fm(const tref* ch) {
	return tau::get(ch[0])[2];
}

template <NodeType node>
tref get_hook<node>::grandchild(const tree<node>& t, size_t a, size_t b) {
	for (tref c : t.children()) {
		if (!tau::get(c).is(a)) continue;
		for (tref g : tau::get(c).children())
			if (tau::get(g).is(b)) return g;
		return nullptr;
	}
	return nullptr;
}

template <NodeType node>
bool get_hook<node>::operand_types_clash(const tref* ch) {
	const size_t type_l = arg1(ch).get_ba_type();
	const size_t type_r = arg2(ch).get_ba_type();
	return type_l != type_r && type_l > 0 && type_r > 0;
}

template <NodeType node>
const tree<node>& get_hook<node>::logic_operator(const tref* ch) {
	return tau::get(ch[0]);
}

template <NodeType node>
const tree<node>& get_hook<node>::quantifier(const tref* ch) {
	return tau::get(ch[0]);
}

template <NodeType node>
const tree<node>& get_hook<node>::quantified_formula(const tref* ch) {
	return tau::get(ch[0])[0];
}

template <NodeType node>
tref get_hook<node>::_cte_typed(typename node::type nt, size_t ba_type,
	tref r)
{
	HOOK_LOGGING(LOG_TRACE << "_cte_typed/ba_type: " << LOG_BA_TYPE(ba_type);)
	tref x = tau::get_raw(node::ba_typed(nt, ba_type), 0, 0);
	return tau::get_raw(node::ba_typed(tau::bf, ba_type), &x, 1, r);
}

template <NodeType node>
tref get_hook<node>::_0_typed(size_t ba_type, tref r) {
	return _cte_typed(tau::bf_f, ba_type, r);
}

template <NodeType node>
tref get_hook<node>::_1_typed(size_t ba_type, tref r) {
	return _cte_typed(tau::bf_t, ba_type, r);
}

// The constant `nt` typed by the arguments: their common type, or the one
// typed side when the other is untyped (0). The callers' operand_types_clash
// guard leaves no other case.
template <NodeType node>
tref get_hook<node>::_cte(typename node::type nt, const tref* ch, tref r) {
	const size_t type_l = arg1(ch).get_ba_type();
	return _cte_typed(nt, type_l > 0 ? type_l : arg2(ch).get_ba_type(), r);
}

template <NodeType node>
tref get_hook<node>::_0(const tref* ch, tref r) {
	return _cte(tau::bf_f, ch, r);
}

template <NodeType node>
tref get_hook<node>::_1(const tref* ch, tref r) {
	return _cte(tau::bf_t, ch, r);
}

template <NodeType node>
tref get_hook<node>::term(const node& v, const tref* ch, size_t len, tref r) {
	HOOK_LOGGING(log("term", v, ch, len, r);)
	HOOK_LOGGING(if (len != 1) LOG_DEBUG
		<< "Term hook expects one child, got: "
		<< LOG_VAL(trefs(ch, ch + len));)
	DBG(assert(len == 1);)
	switch (tau::get(ch[0]).get_type()) {
	case tau::bf_or:       return term_or(v, ch, len, r);
	case tau::bf_and:      return term_and(v, ch, len, r);
	case tau::bf_neg:      return term_neg(v, ch, len, r);
	case tau::bf_xor:      return term_xor(v, ch, len, r);
	case tau::bf_cast:     return term_cast(v, ch, len, r);
	case tau::ba_constant: return cte(v, ch, len, r);
	default: break;
	}
	// Term is currently untyped
	if (v.ba_type == 0) return tau::get_raw(v, ch, len, r);
	// Simplifications for bitvector symbols
	return node::ba::simplify_symbol(tau::get_raw(v, ch, len, r));
}

template <NodeType node>
tref get_hook<node>::term_or(const node& v, const tref* ch, size_t len, tref r){
	HOOK_LOGGING(log("term_or", v, ch, len, r);)
	// Two concrete types are a type error: no rule drops either operand.
	if (operand_types_clash(ch)) {
		HOOK_LOGGING(applied("X | Y of two types := X | Y.");)
		return tau::get_raw(v, ch, len, r);
	}
	DBG(assert(len == 1));


	// RULE(UNBINDED, UNBINDED_SUBEXPRESSIONS, NODE)
	// if (unbound_subexpressions(ch)) return tau::get_raw(v, ch, len, r);
	if (arg1(ch).is(tau::bf_t) && arg2(ch).is(tau::bf_t)) {
		HOOK_LOGGING(applied("1 | 1 := 1.");)
		return _1(ch, r); }
	if (arg1(ch).is(tau::bf_f) && arg2(ch).is(tau::bf_f)) {
		HOOK_LOGGING(applied("0 | 0 := 0.");)
		return _0(ch, r);
	}
	//RULE(BF_SIMPLIFY_ONE_02, "1 | 0 := 1.")
	if (arg1(ch).is(tau::bf_t) && arg2(ch).is(tau::bf_f)) {
		HOOK_LOGGING(applied("1 | 0 := 1.");)
		return _1(ch, r);
	}
	//RULE(BF_SIMPLIFY_ONE_03, "0 | 1 := 1.")
	if (arg1(ch).is(tau::bf_f) && arg2(ch).is(tau::bf_t)) {
		HOOK_LOGGING(applied("0 | 1 := 1.");)
		return _1(ch, r);
	}
	// Under widening the typed 1 bounds X only when X fits its type.
	//RULE(BF_SIMPLIFY_ONE_0, "1 | $X := 1.")
	if (arg1(ch).is(tau::bf_t)
		&& !hooks_detail::exceeds_type<node>(arg2_fm(ch)))
	{
		HOOK_LOGGING(applied("1 | $X := 1.");)
		return tau::get(arg1_fm(ch).get(), r);
	}
	//RULE(BF_SIMPLIFY_ONE_1, "$X | 1 := 1.")
	if (arg2(ch).is(tau::bf_t)
		&& !hooks_detail::exceeds_type<node>(arg1_fm(ch)))
	{
		HOOK_LOGGING(applied("$X | 1 := 1.");)
		return tau::get(arg2_fm(ch).get(), r);
	}
	//RULE(BF_SIMPLIFY_ZERO_2, "0 | $X := $X.")
	if (arg1(ch).is(tau::bf_f)) {
		HOOK_LOGGING(applied("0 | $X := $X.");)
		return tau::get(arg2_fm(ch).get(), r);
	}
	//RULE(BF_SIMPLIFY_ZERO_3, "$X | 0 := $X.")
	if (arg2(ch).is(tau::bf_f)) {
		HOOK_LOGGING(applied("$X | 0 := $X.");)
		return tau::get(arg1_fm(ch).get(), r);
	}
	//RULE(BF_SIMPLIFY_SELF_1, "$X | $X := $X.")
	if (arg1_fm(ch) == arg2_fm(ch)) {
		HOOK_LOGGING(applied("$X | $X := $X.");)
		return tau::get(arg1_fm(ch).get(), r);
	}
	// Under widening the complement and the top are of a width not known
	// yet.
	//RULE(BF_SIMPLIFY_SELF_3, "$X | $X' := 1.")
	if (const tref negated = grandchild(arg2_fm(ch), tau::bf_neg, tau::bf);
			negated && tau::get(negated) == arg1_fm(ch)
			&& !hooks_detail::width_folds_wait<node>(v.ba_type))
	{
		HOOK_LOGGING(applied("$X | $X' := 1.");)
		return _1_typed(tau::get(negated).get_ba_type(), r);
	}
	//RULE(BF_SIMPLIFY_SELF_5, "$X' | $X := 1.")
	if (const tref negated = grandchild(arg1_fm(ch), tau::bf_neg, tau::bf);
			negated && tau::get(negated) == arg2_fm(ch)
			&& !hooks_detail::width_folds_wait<node>(v.ba_type))
	{
		HOOK_LOGGING(applied("$X' | $X := 1.");)
		return _1_typed(tau::get(negated).get_ba_type(), r);
	}
	return tau::get_raw(v, ch, len, r);
}

template <NodeType node>
tref get_hook<node>::term_and(const node& v, const tref* ch, size_t len, tref r)
{
	HOOK_LOGGING(log("term_and", v, ch, len, r);)
	// Two concrete types are a type error: no rule drops either operand.
	if (operand_types_clash(ch)) {
		HOOK_LOGGING(applied("X & Y of two types := X & Y.");)
		return tau::get_raw(v, ch, len, r);
	}
	DBG(assert(len == 1));


	// RULE(UNBINDED, UNBINDED_SUBEXPRESSIONS, NODE)
	// if (unbound_subexpressions(ch)) return tau::get_raw(v, ch, len, r);
	//RULE(BF_SIMPLIFY_ONE_00, "1 & 1 := 1.")
	if (arg1(ch).is(tau::bf_t) && arg2(ch).is(tau::bf_t)) {
		HOOK_LOGGING(applied("1 & 1 := 1.");)
		return _1(ch, r);
	}
	//RULE(BF_SIMPLIFY_ONE_01, "0 & 0 := 0.")
	if (arg1(ch).is(tau::bf_f) && arg2(ch).is(tau::bf_f)) {
		HOOK_LOGGING(applied("0 & 0 := 0.");)
		return _0(ch, r);
	}
	//RULE(BF_SIMPLIFY_ONE_02, "1 & 0 := 0.")
	if (arg1(ch).is(tau::bf_t) && arg2(ch).is(tau::bf_f)) {
		HOOK_LOGGING(applied("1 & 0 := 0.");)
		return _0(ch, r);
	}
	//RULE(BF_SIMPLIFY_ONE_03, "0 & 1 := 0.")
	if (arg1(ch).is(tau::bf_f) && arg2(ch).is(tau::bf_t)) {
		HOOK_LOGGING(applied("0 & 1 := 0.");)
		return _0(ch, r);
	}
	// Under widening the typed 1 bounds X, and X can be dropped, only when
	// X fits its type.
	//RULE(BF_SIMPLIFY_ONE_2, "1 & $X := $X.")
	if (arg1(ch).is(tau::bf_t)
		&& !hooks_detail::exceeds_type<node>(arg2_fm(ch)))
	{
		HOOK_LOGGING(applied("1 & $X := $X.");)
		return tau::get(arg2_fm(ch).get(), r);
	}
	//RULE(BF_SIMPLIFY_ONE_3, "$X & 1 := $X.")
	if (arg2(ch).is(tau::bf_t)
		&& !hooks_detail::exceeds_type<node>(arg1_fm(ch)))
	{
		HOOK_LOGGING(applied("$X & 1 := $X.");)
		return tau::get(arg1_fm(ch).get(), r);
	}
	//RULE(BF_SIMPLIFY_ZERO_0, "0 & $X := 0.")
	if (arg1(ch).is(tau::bf_f)
		&& !hooks_detail::exceeds_type<node>(arg2_fm(ch)))
	{
		HOOK_LOGGING(applied("0 & $X := 0.");)
		return tau::get(arg1_fm(ch).get(), r);
	}
	//RULE(BF_SIMPLIFY_ZERO_1, "$X & 0 := 0.")
	if (arg2(ch).is(tau::bf_f)
		&& !hooks_detail::exceeds_type<node>(arg1_fm(ch)))
	{
		HOOK_LOGGING(applied("$X & 0 := 0.");)
		return tau::get(arg2_fm(ch).get(), r);
	}
	//RULE(BF_SIMPLIFY_SELF_0, "$X & $X := $X.")
	if (arg1_fm(ch) == arg2_fm(ch)) {
		HOOK_LOGGING(applied("$X & $X := $X.");)
		return tau::get(arg1_fm(ch).get(), r);
	}
	//RULE(BF_SIMPLIFY_SELF_2, "$X & $X' := 0.")
	if (const tref negated = grandchild(arg2_fm(ch), tau::bf_neg, tau::bf);
			negated && tau::get(negated) == arg1_fm(ch)
			&& !hooks_detail::exceeds_type<node>(arg1_fm(ch)))
	{
		HOOK_LOGGING(applied("$X & $X' := 0.");)
		return _0_typed(tau::get(negated).get_ba_type(), r);
	}
	//RULE(BF_SIMPLIFY_SELF_4, "$X' & $X := 0.")
	if (const tref negated = grandchild(arg1_fm(ch), tau::bf_neg, tau::bf);
			negated && tau::get(negated) == arg2_fm(ch)
			&& !hooks_detail::exceeds_type<node>(arg2_fm(ch)))
	{
		HOOK_LOGGING(applied("$X' & $X := 0.");)
		return _0_typed(tau::get(negated).get_ba_type(), r);
	}
	return tau::get_raw(v, ch, len, r);
}

template <NodeType node>
tref get_hook<node>::term_neg(const node& v, const tref* ch, size_t len, tref r)
{
	HOOK_LOGGING(log("term_neg", v, ch, len, r);)
	DBG(assert(len == 1));
	// Under widening a complement is taken at a width not known yet.
	const bool width_waits = hooks_detail::width_folds_wait<node>(v.ba_type);
	//RULE(BF_SIMPLIFY_ONE_4, "1' := 0.")
	if (const tref neg_one = grandchild(logic_operator(ch),
		tau::bf, tau::bf_t);
		neg_one && logic_operator(ch).is(tau::bf_neg) && !width_waits)
	{
		HOOK_LOGGING(applied("1' := 0.");)
		size_t type = tau::get(neg_one).get_ba_type();
		return _0_typed(type, r);
	}
	//RULE(BF_SIMPLIFY_ZERO_4, "0' := 1.")
	if (const tref neg_zero = grandchild(logic_operator(ch),
		tau::bf, tau::bf_f);
		neg_zero && logic_operator(ch).is(tau::bf_neg) && !width_waits)
	{
		HOOK_LOGGING(applied("0' := 1.");)
		size_t type = tau::get(neg_zero).get_ba_type();
		return _1_typed(type, r);
	}
	//RULE(BF_ELIM_DOUBLE_NEGATION_0, "$X'' :=  $X.")
	if (const tref double_neg = grandchild(logic_operator(ch),
		tau::bf, tau::bf_neg);
		double_neg && logic_operator(ch).is(tau::bf_neg))
	{
		HOOK_LOGGING(applied("$X'' :=  $X.");)
		return tau::get(tau::get(double_neg).first(), r);
	}
	return tau::get_raw(v, ch, len, r);
}

template <NodeType node>
tref get_hook<node>::term_xor(const node& v, const tref* ch, size_t len, tref r)
{
	HOOK_LOGGING(log("term_xor", v, ch, len, r);)
	// Two concrete types are a type error: no rule drops either operand.
	if (operand_types_clash(ch)) {
		HOOK_LOGGING(applied("X ^ Y of two types := X ^ Y.");)
		return tau::get_raw(v, ch, len, r);
	}
	DBG(assert(len == 1));


	// RULE(UNBINDED, UNBINDED_SUBEXPRESSIONS, NODE)
	// if (unbound_subexpressions(ch)) return tau::get_raw(v, ch, len, r);
	//RULE(BF_SIMPLIFY_ONE_00, "1 ^ 1 := 0.")
	if (arg1(ch).is(tau::bf_t) && arg2(ch).is(tau::bf_t)) {
		HOOK_LOGGING(applied("1 ^ 1 := 0.");)
		return _0(ch, r);
	}
	//RULE(BF_SIMPLIFY_ONE_01, "0 ^ 0 := 0.")
	if (arg1(ch).is(tau::bf_f) && arg2(ch).is(tau::bf_f)) {
		HOOK_LOGGING(applied("0 ^ 0 := 0.");)
		return _0(ch, r);
	}
	//RULE(BF_SIMPLIFY_ONE_02, "1 ^ 0 := 1.")
	if (arg1(ch).is(tau::bf_t) && arg2(ch).is(tau::bf_f)) {
		HOOK_LOGGING(applied("1 ^ 0 := 1.");)
		return _1(ch, r);
	}
	//RULE(BF_SIMPLIFY_ONE_03, "0 ^ 1 := 1.")
	if (arg1(ch).is(tau::bf_f) && arg2(ch).is(tau::bf_t)) {
		HOOK_LOGGING(applied("0 ^ 1 := 1.");)
		return _1(ch, r);
	}
	// Under widening the complement and the top are of a width not known
	// yet, and X can be dropped only when it fits its type.
	const bool width_waits = hooks_detail::width_folds_wait<node>(v.ba_type);
	//RULE(BF_SIMPLIFY_ONE_N, "1 ^ $X := $X'.")
	if (arg1(ch).is(tau::bf_t) && !width_waits) {
		HOOK_LOGGING(applied("1 ^ $X := $X'.");)
		return tau::get(tau::build_bf_neg(arg2_fm(ch).get()), r);
	}
	//RULE(BF_SIMPLIFY_ONE_N, "$X ^ 1 := $X'.")
	if (arg2(ch).is(tau::bf_t) && !width_waits) {
		HOOK_LOGGING(applied("$X ^ 1 := $X'.");)
		return tau::get(tau::build_bf_neg(arg1_fm(ch).get()), r);
	}
	//RULE(BF_SIMPLIFY_ZERO_N, "0 ^ $X := $X.")
	if (arg1(ch).is(tau::bf_f)) {
		HOOK_LOGGING(applied("0 ^ $X := $X.");)
		return tau::get(arg2_fm(ch).get(), r);
	}
	//RULE(BF_SIMPLIFY_ZERO_N, "$X ^ 0 := $X.")
	if (arg2(ch).is(tau::bf_f)) {
		HOOK_LOGGING(applied("$X ^ 0 := $X.");)
		return tau::get(arg1_fm(ch).get(), r);
	}
	//RULE(BF_SIMPLIFY_SELF_N, "$X ^ $X := 0.")
	if (arg1_fm(ch) == arg2_fm(ch)
		&& !hooks_detail::exceeds_type<node>(arg1_fm(ch)))
	{
		HOOK_LOGGING(applied("$X ^ $X := 0.");)
		return _0(ch, r);
	}
	//RULE(BF_SIMPLIFY_SELF_2, "$X ^ $X' := 1.")
	if (const tref negated = grandchild(arg2_fm(ch), tau::bf_neg, tau::bf);
			negated && tau::get(negated) == arg1_fm(ch)
			&& !width_waits)
	{
		HOOK_LOGGING(applied("$X ^ $X' := 1.");)
		return _1(ch, r);
	}
	//RULE(BF_SIMPLIFY_SELF_2, "$X' ^ $X := 1.")
	if (const tref negated = grandchild(arg1_fm(ch), tau::bf_neg, tau::bf);
			negated && tau::get(negated) == arg2_fm(ch)
			&& !width_waits)
	{
		HOOK_LOGGING(applied("$X' ^ $X := 1.");)
		return _1(ch, r);
	}
	return tau::get_raw(v, ch, len, r);
}

// Simplify a cast: a cast to the type its operand already has is the operand,
// in every type whose BA has no cast hook of its own; (T) constant ->
// constant of type T, through the BA owning T; an untyped target or a
// declined cast keeps the raw node.
template <NodeType node>
tref get_hook<node>::term_cast(const node& v, const tref* ch, size_t len, tref r) {
	HOOK_LOGGING(log("term_cast", v, ch, len, r);)
	DBG(assert(len == 1);)

	// Get the target type from the bf_cast node (ch[0])
	size_t target_type_id = tau::get(ch[0]).get_ba_type();
	if (target_type_id == 0) {
		return tau::get_raw(v, ch, len, r);
	}

	// (T) x:T := x, the operand being the cast's bf child, unless the BA
	// owning T casts on its own (owner_casts)
	if (tref operand = tau::get(ch[0]).first(); operand
		&& tau::get(operand).is(tau::bf)
		&& tau::get(operand).get_ba_type() == target_type_id
		&& !hooks_detail::owner_casts<node>(target_type_id))
	{
		HOOK_LOGGING(applied("(T) $X:T := $X.");)
		return tau::get(operand, r);
	}

	// Build the raw symbol first
	tref symbol = tau::get_raw(v, ch, len, r);

	// Let the BA owning the target type do the cast, if it offers one
	if (tref cast = hooks_detail::try_term_cast<node>(symbol, target_type_id))
		return cast;

	return symbol;
}

// Replace a typed constant that is syntactically zero or one by the typed
// `bf_f` / `bf_t`; any other node is built raw.
template <NodeType node>
tref get_hook<node>::cte(const node& v, const tref* ch, size_t len, tref right){
	HOOK_LOGGING(log("cte", v, ch, len, right);)
	if (len == 1 && tau::get(ch[0]).is_ba_constant()) {
		const auto& l = tau::get(ch[0]);
		if (size_t typed = l.get_ba_type(); (!l.has_child()) && typed > 0) {
			// read in the pool: these hooks run on every constant
			const auto c = l.get_ba_constant_shared();
			if (node::ba::is_syntactic_zero(*c)) {
				HOOK_LOGGING(applied("is_syntactic_zero");)
				return tau::get(tau::get(tau::bf, tau::get_raw(
						node::ba_typed(tau::bf_f, typed))), right);
			} else if (node::ba::is_syntactic_one(*c)) {
				HOOK_LOGGING(applied("is_syntactic_one");)
				return tau::get(tau::get(tau::bf, tau::get_raw(
						node::ba_typed(tau::bf_t, typed))), right);
			}
		}
	}
	return tau::get_raw(v, ch, len, right);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__HOOKS_BF_TMPL_H__
