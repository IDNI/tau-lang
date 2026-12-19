// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// hooks_bf.tmpl.h - BF hooks: helpers, primitives, term ops, CTE.
// Definitions of the `get_hook` members declared in hooks.h that rewrite
// terms (`bf` nodes) and fold constants.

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

// Return a bare wff(wff_t) / wff(wff_f) node with the given right
// sibling.  Unlike tau::_T()/tau::_F(), these have nonterminal wff(15)
// so the rewriter and hook assertions accept them.
template <NodeType node>
static tref bare_wff_T(tref r) {
	using tau = tree<node>;
	return tau::get(tau::get(tau::wff, tau::_T_trimmed()), r);
}
template <NodeType node>
static tref bare_wff_F(tref r) {
	using tau = tree<node>;
	return tau::get(tau::get(tau::wff, tau::_F_trimmed()), r);
}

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

	// Note: hash-wrapped T/F nodes (_T()/_F()) may have
	// non-standard nonterminals (e.g. 450 instead of wff=15).
	// These are semantically correct singleton constants.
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
// typed side when the other is untyped (0). Two distinct concrete types keep
// the raw node.
template <NodeType node>
tref get_hook<node>::_cte(typename node::type nt, const node& v,
	const tref* ch, size_t len, tref r)
{
	HOOK_LOGGING(log("_cte", v, ch, len, r);)
	size_t type_l = arg1(ch).get_ba_type(), type_r = arg2(ch).get_ba_type();
	if (type_l == type_r)                return _cte_typed(nt, type_l, r);
	if (type_l >  0      && type_r == 0) return _cte_typed(nt, type_l, r);
	if (type_l == 0      && type_r >  0) return _cte_typed(nt, type_r, r);
	return tau::get_raw(v, ch, len, r);
}

template <NodeType node>
tref get_hook<node>::_0(const node& v, const tref* ch, size_t len, tref r) {
	return _cte(tau::bf_f, v, ch, len, r);
}

template <NodeType node>
tref get_hook<node>::_1(const node& v, const tref* ch, size_t len, tref r) {
	return _cte(tau::bf_t, v, ch, len, r);
}

// @p truth, unless both sides carry distinct concrete BA types: then the
// raw node.
template <NodeType node>
tref get_hook<node>::_truth(tref truth, const node& v, const tref* ch,
	size_t len, tref r)
{
	HOOK_LOGGING(log("_truth", v, ch, len, r);)
	auto type_l = arg1(ch).get_ba_type(), type_r = arg2(ch).get_ba_type();
	if (!(type_l != type_r && type_l > 0 && type_r > 0))
		return tau::get(truth, r);
	return tau::get_raw(v, ch, len, r);
}

template <NodeType node>
tref get_hook<node>::_F(const node& v, const tref* ch, size_t len, tref r) {
	return _truth(tau::_F(), v, ch, len, r);
}

template <NodeType node>
tref get_hook<node>::_T(const node& v, const tref* ch, size_t len, tref r) {
	return _truth(tau::_T(), v, ch, len, r);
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
	DBG(assert(len == 1));


	// RULE(UNBINDED, UNBINDED_SUBEXPRESSIONS, NODE)
	// if (unbound_subexpressions(ch)) return tau::get_raw(v, ch, len, r);
	if (arg1(ch).is(tau::bf_t) && arg2(ch).is(tau::bf_t)) {
		HOOK_LOGGING(applied("1 | 1 := 1.");)
		return _1(v, ch, len, r); }
	if (arg1(ch).is(tau::bf_f) && arg2(ch).is(tau::bf_f)) {
		HOOK_LOGGING(applied("0 | 0 := 0.");)
		return _0(v, ch, len, r);
	}
	//RULE(BF_SIMPLIFY_ONE_02, "1 | 0 := 1.")
	if (arg1(ch).is(tau::bf_t) && arg2(ch).is(tau::bf_f)) {
		HOOK_LOGGING(applied("1 | 0 := 1.");)
		return _1(v, ch, len, r);
	}
	//RULE(BF_SIMPLIFY_ONE_03, "0 | 1 := 1.")
	if (arg1(ch).is(tau::bf_f) && arg2(ch).is(tau::bf_t)) {
		HOOK_LOGGING(applied("0 | 1 := 1.");)
		return _1(v, ch, len, r);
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
	//RULE(BF_CALLBACK_OR, "{ $X } | { $Y } := bf_or_cb $X $Y.")
	if (arg1(ch).is_ba_constant() && arg2(ch).is_ba_constant()
		&& arg1(ch).get_ba_type() > 0 && arg2(ch).get_ba_type() > 0)
	{
		HOOK_LOGGING(applied("{ $X } | { $Y } := bf_or_cb $X $Y.");)
		return cte_binary(v, ch, len, r,
			[](const auto& a, const auto& b) { return a | b; });
	}
	// Under widening the complement and the top are of a width not known
	// yet.
	//RULE(BF_SIMPLIFY_SELF_3, "$X | $X' := 1.")
	if (auto negated = arg2_fm(ch)() | tau::bf_neg | tau::bf;
			negated && negated.value_tree() == arg1_fm(ch)
			&& !hooks_detail::width_folds_wait<node>(v.ba_type))
	{
		HOOK_LOGGING(applied("$X | $X' := 1.");)
		return _1_typed(negated.value_tree().get_ba_type(), r);
	}
	//RULE(BF_SIMPLIFY_SELF_5, "$X' | $X := 1.")
	if (auto negated = arg1_fm(ch)() | tau::bf_neg | tau::bf;
			negated && negated.value_tree() == arg2_fm(ch)
			&& !hooks_detail::width_folds_wait<node>(v.ba_type))
	{
		HOOK_LOGGING(applied("$X' | $X := 1.");)
		return _1_typed(negated.value_tree().get_ba_type(), r);
	}
	return tau::get_raw(v, ch, len, r);
}

template <NodeType node>
tref get_hook<node>::term_and(const node& v, const tref* ch, size_t len, tref r)
{
	HOOK_LOGGING(log("term_and", v, ch, len, r);)
	DBG(assert(len == 1));


	// RULE(UNBINDED, UNBINDED_SUBEXPRESSIONS, NODE)
	// if (unbound_subexpressions(ch)) return tau::get_raw(v, ch, len, r);
	//RULE(BF_SIMPLIFY_ONE_00, "1 & 1 := 1.")
	if (arg1(ch).is(tau::bf_t) && arg2(ch).is(tau::bf_t)) {
		HOOK_LOGGING(applied("1 & 1 := 1.");)
		return _1(v, ch, len, r);
	}
	//RULE(BF_SIMPLIFY_ONE_01, "0 & 0 := 0.")
	if (arg1(ch).is(tau::bf_f) && arg2(ch).is(tau::bf_f)) {
		HOOK_LOGGING(applied("0 & 0 := 0.");)
		return _0(v, ch, len, r);
	}
	//RULE(BF_SIMPLIFY_ONE_02, "1 & 0 := 0.")
	if (arg1(ch).is(tau::bf_t) && arg2(ch).is(tau::bf_f)) {
		HOOK_LOGGING(applied("1 & 0 := 0.");)
		return _0(v, ch, len, r);
	}
	//RULE(BF_SIMPLIFY_ONE_03, "0 & 1 := 0.")
	if (arg1(ch).is(tau::bf_f) && arg2(ch).is(tau::bf_t)) {
		HOOK_LOGGING(applied("0 & 1 := 0.");)
		return _0(v, ch, len, r);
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
	//RULE(BF_CALLBACK_AND, "{ $X } & { $Y } := bf_and_cb $X $Y.")
	if (arg1(ch).is_ba_constant() && arg2(ch).is_ba_constant()
		&& arg1(ch).get_ba_type() > 0 && arg2(ch).get_ba_type() > 0)
	{
		HOOK_LOGGING(applied("{ $X } & { $Y } := bf_and_cb $X $Y.");)
		return cte_binary(v, ch, len, r,
			[](const auto& a, const auto& b) { return a & b; });
	}
	//RULE(BF_SIMPLIFY_SELF_2, "$X & $X' := 0.")
	if (auto negated = arg2_fm(ch)() | tau::bf_neg | tau::bf;
			negated && negated.value_tree() == arg1_fm(ch)
			&& !hooks_detail::exceeds_type<node>(arg1_fm(ch)))
	{
		HOOK_LOGGING(applied("$X & $X' := 0.");)
		return _0_typed(negated.value_tree().get_ba_type(), r);
	}
	//RULE(BF_SIMPLIFY_SELF_4, "$X' & $X := 0.")
	if (auto negated = arg1_fm(ch)() | tau::bf_neg | tau::bf;
			negated && negated.value_tree() == arg2_fm(ch)
			&& !hooks_detail::exceeds_type<node>(arg2_fm(ch)))
	{
		HOOK_LOGGING(applied("$X' & $X := 0.");)
		return _0_typed(negated.value_tree().get_ba_type(), r);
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
	if (auto neg_one = logic_operator(ch)() | tau::bf | tau::bf_t;
		neg_one && logic_operator(ch).is(tau::bf_neg) && !width_waits)
	{
		HOOK_LOGGING(applied("1' := 0.");)
		size_t type = neg_one.value_tree().get_ba_type();
		return _0_typed(type, r);
	}
	//RULE(BF_SIMPLIFY_ZERO_4, "0' := 1.")
	if (auto neg_zero = logic_operator(ch)() | tau::bf | tau::bf_f;
		neg_zero && logic_operator(ch).is(tau::bf_neg) && !width_waits)
	{
		HOOK_LOGGING(applied("0' := 1.");)
		size_t type = neg_zero.value_tree().get_ba_type();
		return _1_typed(type, r);
	}
	//RULE(BF_ELIM_DOUBLE_NEGATION_0, "$X'' :=  $X.")
	if (auto double_neg = logic_operator(ch)() | tau::bf | tau::bf_neg;
		double_neg && logic_operator(ch).is(tau::bf_neg))
	{
		HOOK_LOGGING(applied("$X'' :=  $X.");)
		return tau::get(double_neg.value_tree().first(), r);
	}
	//RULE "{c}' := ~c": constant negation folds like or/and/xor
	// do, so the `{c} = 1 ::= T or F` wff rules see a folded constant.
	//
	// A tau-type constant, or a set of programs, is exempt: cte_neg
	// normalizes through the wrapped spec's full solve pass, while a
	// `{...}:tau` constant holds what was written. tau_ba::operator~ keeps
	// a negated tau_ba canonical on its own.
	if (arg1(ch).is_ba_constant() && arg1(ch).get_ba_type() > 0
		&& !is_spec_type<node>(arg1(ch).get_ba_type()) && !width_waits) {
		HOOK_LOGGING(applied("{ $X }' := bf_neg_cb $X.");)
		return cte_neg(v, ch, len, r);
	}
	return tau::get_raw(v, ch, len, r);
}

template <NodeType node>
tref get_hook<node>::term_xor(const node& v, const tref* ch, size_t len, tref r)
{
	HOOK_LOGGING(log("term_xor", v, ch, len, r);)
	DBG(assert(len == 1));


	// RULE(UNBINDED, UNBINDED_SUBEXPRESSIONS, NODE)
	// if (unbound_subexpressions(ch)) return tau::get_raw(v, ch, len, r);
	//RULE(BF_SIMPLIFY_ONE_00, "1 ^ 1 := 0.")
	if (arg1(ch).is(tau::bf_t) && arg2(ch).is(tau::bf_t)) {
		HOOK_LOGGING(applied("1 ^ 1 := 0.");)
		return _0(v, ch, len, r);
	}
	//RULE(BF_SIMPLIFY_ONE_01, "0 ^ 0 := 0.")
	if (arg1(ch).is(tau::bf_f) && arg2(ch).is(tau::bf_f)) {
		HOOK_LOGGING(applied("0 ^ 0 := 0.");)
		return _0(v, ch, len, r);
	}
	//RULE(BF_SIMPLIFY_ONE_02, "1 ^ 0 := 1.")
	if (arg1(ch).is(tau::bf_t) && arg2(ch).is(tau::bf_f)) {
		HOOK_LOGGING(applied("1 ^ 0 := 1.");)
		return _1(v, ch, len, r);
	}
	//RULE(BF_SIMPLIFY_ONE_03, "0 ^ 1 := 1.")
	if (arg1(ch).is(tau::bf_f) && arg2(ch).is(tau::bf_t)) {
		HOOK_LOGGING(applied("0 ^ 1 := 1.");)
		return _1(v, ch, len, r);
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
		return _0(v, ch, len, r);
	}
	//RULE(BF_SIMPLIFY_SELF_2, "$X ^ $X' := 1.")
	if (auto negated = arg2_fm(ch)() | tau::bf_neg | tau::bf;
			negated && negated.value_tree() == arg1_fm(ch) && !width_waits)
	{
		HOOK_LOGGING(applied("$X ^ $X' := 1.");)
		return _1(v, ch, len, r);
	}
	//RULE(BF_SIMPLIFY_SELF_2, "$X' ^ $X := 1.")
	if (auto negated = arg1_fm(ch)() | tau::bf_neg | tau::bf;
			negated && negated.value_tree() == arg2_fm(ch) && !width_waits)
	{
		HOOK_LOGGING(applied("$X' ^ $X := 1.");)
		return _1(v, ch, len, r);
	}
	//RULE(BF_CALLBACK_XOR, "{ $X } ^ { $Y } := bf_xor_cb $X $Y.")
	if (arg1(ch).is_ba_constant() && arg2(ch).is_ba_constant()
		&& arg1(ch).get_ba_type() > 0 && arg2(ch).get_ba_type() > 0)
	{
		HOOK_LOGGING(applied("{ $X } ^ { $Y } := bf_xor_cb $X $Y.");)
		return cte_binary(v, ch, len, r,
			[](const auto& a, const auto& b) { return a ^ b; });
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

// Fold the constant @p c, built from the operand constants, to one
// normalized constant of type @p type; for a non-aba omega-categorical type
// (qlt) the raw node is kept instead.
template <NodeType node>
tref get_hook<node>::cte_fold(const node& v, const tref* ch, size_t len,
	tref right, const typename node::constant& c, size_t type)
{
	// A BA whose operations can intern non-canonically (e.g. bv: ~l builds a
	// symbolic bvnot Term that would intern separately from the equal VALUE,
	// {5}' vs {250}) needs normalizing right here: this hook folds at raw
	// construction time, before any caller that only parses a bf (never
	// running the normalizer's normalize_ba pass) would see it
	// canonicalized. node::ba::normalize is the same pack-generic,
	// BA-naming-free dispatcher normalize_ba() itself uses, so core still
	// names no BA. A constant that does not normalize is folded as it is;
	// the report waits for the next boundary.
	auto nr = node::ba::normalize(c);
	if (!nr.has_value()) note_pending_failure(std::move(nr));
	auto n = nr.has_value() ? nr.value() : c;
	// The points of an order that is no Boolean algebra (qlt) are never
	// folded into a set: the operation stays a term, which the type check
	// refuses where it is written and elimination reads where it is built.
	if (pack_type_is_non_aba_omcat<node>(type))
		return tau::get_raw(v, ch, len, right);
	return build_bf_ba_constant<node>(n, type, right);
}

// Fold `{l} op {r}` to one constant of the typed side's type; same contract
// as `cte_fold`.
template <NodeType node>
template <typename Op>
tref get_hook<node>::cte_binary(const node& v, const tref* ch, size_t len,
	tref right, Op op)
{
	HOOK_LOGGING(log("cte_binary", v, ch, len, right);)
	auto type_l = arg1(ch).get_ba_type();
	auto type_r = arg2(ch).get_ba_type();
	// A formula and a set of programs are not folded: type inference
	// reports the mix on the raw node.
	if (type_l && type_r && type_l != type_r
		&& (is_program_set_type<node>(type_l)
			|| is_program_set_type<node>(type_r)))
		return tau::get_raw(v, ch, len, right);
	auto type = type_l ? type_l : type_r;
	// a point type (qlt) has no Boolean operation: nothing is computed
	if (pack_type_is_non_aba_omcat<node>(type))
		return tau::get_raw(v, ch, len, right);
	return cte_fold(v, ch, len, right, op(*arg1(ch).get_ba_constant_shared(),
		*arg2(ch).get_ba_constant_shared()), type);
}

// Fold `{l}'` to one constant of l's type; same contract as `cte_fold`.
template <NodeType node>
tref get_hook<node>::cte_neg(const node& v, const tref* ch, size_t len,
	tref right)
{
	HOOK_LOGGING(log("cte_neg", v, ch, len, right);)
	if (pack_type_is_non_aba_omcat<node>(arg1(ch).get_ba_type()))
		return tau::get_raw(v, ch, len, right);
	return cte_fold(v, ch, len, right, ~*arg1(ch).get_ba_constant_shared(),
		arg1(ch).get_ba_type());
}

} // namespace idni::tau_lang
