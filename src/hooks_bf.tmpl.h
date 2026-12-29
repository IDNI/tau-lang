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
tref get_hook<node>::_cte_typed(typename node::type nt, size_t ba_type,
	tref r)
{
	HOOK_LOGGING(LOG_TRACE << "_cte_typed/ba_type: " << LOG_BA_TYPE(ba_type);)
	tref x = tau::get_raw(node::ba_typed(nt, ba_type), 0, 0);
	return tau::get_raw(node::ba_typed(tau::bf, ba_type), &x, 1, r);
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
template <bool formula>
tref get_hook<node>::negates(const tau& neg, const tau& plain) {
	if constexpr (formula) if (two_time_bounds<node>(neg)
			&& two_time_bounds<node>(plain))
		return tau::get(tau::build_wff_neg(plain.get())) == neg
			? plain.get() : nullptr;
	if (!neg.child_is(formula ? tau::wff_neg : tau::bf_neg)) return nullptr;
	const auto& inner = neg[0][0];
	return inner == plain ? inner.get() : nullptr;
}

template <NodeType node>
tref get_hook<node>::term(const node& v, const tref* ch, size_t len, tref r) {
	HOOK_LOGGING(log("term", v, ch, len, r);)
	HOOK_LOGGING(if (len != 1) LOG_DEBUG
		<< "Term hook expects one child, got: "
		<< LOG_VAL(trefs(ch, ch + len));)
	DBG(assert(len == 1);)
	switch (tau::get(ch[0]).get_type()) {
	case tau::bf_or:       return term_binary<hooks_detail::join>(v, ch, len, r);
	case tau::bf_and:      return term_binary<hooks_detail::meet>(v, ch, len, r);
	case tau::bf_neg:      return term_neg(v, ch, len, r);
	case tau::bf_xor:      return term_binary<hooks_detail::parity>(v, ch, len, r);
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
template <auto op>
tref get_hook<node>::term_binary(const node& v, const tref* ch, size_t len, tref r) {
	using namespace hooks_detail;
	if (operand_types_clash(ch)) return tau::get_raw(v, ch, len, r);
	const tau& a = arg1_fm(ch);
	const tau& b = arg2_fm(ch);
	const bool a1 = a[0].is(tau::bf_t), b1 = b[0].is(tau::bf_t);
	const bool a0 = a[0].is(tau::bf_f), b0 = b[0].is(tau::bf_f);
	if ((a1 || a0) && (b1 || b0))
		return _cte(op(a1, b1) ? tau::bf_t : tau::bf_f, ch, r);

	// Under widening, dropping an expression or bounding it by the
	// declared top requires that it fit. Complement needs the final width.
	constexpr auto top = law(op, one, x);
	constexpr auto bottom = law(op, zero, x);
	constexpr auto self = law(op, x, x);
	constexpr auto opposite = law(op, x, nx);
	const bool waits = top == nx && width_folds_wait<node>(v.ba_type);
	if (a1 || b1) {
		const tau& other = a1 ? b : a;
		if constexpr (top == nx) {
			if (!waits) return tau::get(tau::build_bf_neg(other.get()), r);
		} else if (!exceeds_type<node>(other)) {
			// Keep the absorbing wrapper, including its original type.
			return tau::get(top == x ? other.get() : (a1 ? a : b).get(), r);
		}
	}
	if (a0 || b0) {
		if constexpr (bottom == x) return tau::get((a0 ? b : a).get(), r);
		else if (!exceeds_type<node>(a0 ? b : a))
			return tau::get((a0 ? a : b).get(), r);
	}
	if (a == b) {
		if constexpr (self == x) return tau::get(a.get(), r);
		else if (!exceeds_type<node>(a)) return _cte(tau::bf_f, ch, r);
	}

	const tref right = negates<false>(b, a);
	if (const tref inner = right ? right : negates<false>(a, b)) {
		if constexpr (opposite == zero) {
			if (!exceeds_type<node>(right ? a : b))
				return _cte_typed(tau::bf_f, tau::get(inner).get_ba_type(), r);
		} else if constexpr (top == nx) {
			if (!waits) return _cte(tau::bf_t, ch, r);
		} else if (!width_folds_wait<node>(v.ba_type))
			return _cte_typed(tau::bf_t, tau::get(inner).get_ba_type(), r);
	}
	return tau::get_raw(v, ch, len, r);
}

template <NodeType node>
tref get_hook<node>::term_neg(const node& v, const tref* ch, size_t len, tref r)
{
	HOOK_LOGGING(log("term_neg", v, ch, len, r);)
	DBG(assert(len == 1));
	const auto& inner = arg1(ch);
	if (inner.is(tau::bf_neg)) return tau::get(inner.first(), r);
	if ((inner.is(tau::bf_t) || inner.is(tau::bf_f))
		&& !hooks_detail::width_folds_wait<node>(v.ba_type))
		return _cte_typed(inner.is(tau::bf_t) ? tau::bf_f : tau::bf_t,
			inner.get_ba_type(), r);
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
