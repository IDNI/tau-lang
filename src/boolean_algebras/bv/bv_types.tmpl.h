// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__BV_TYPES_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__BV_TYPES_TMPL_H__

namespace idni::tau_lang {

/** @brief Memo tag of is_bv_type_family, for the unsigned types `bv[n]`. */
struct bv_family_name;
/** @brief Memo tag of is_int_type_family. */
struct int_family_name;

/** @internal @copydoc bv_type @endinternal */
template<NodeType node>
tref bv_type(size_t bitwidth) {
	using tau = tree<node>;

	// A width outside the unsigned-short range is a caller bug; the node
	// payload stores the width at full width, and get_bv_width checks it
	// again when a spec supplies the number.
	DBG(assert(bitwidth >= 1 && bitwidth <= 0xffff);)
	tref subtype = tau::get(tau::subtype, tau::get_num(bitwidth));
	tref type = tau::get(node(tau::type, dict("bv")), subtype);
	return tau::get(tau::typed, type);
}

/** @internal @copydoc bv_type_id @endinternal */
template<NodeType node>
size_t bv_type_id(size_t bitwidth) {
	return ba_types<node>::id(bv_type<node>(bitwidth));
}

/** @internal @copydoc int_type @endinternal */
template<NodeType node>
tref int_type(size_t bitwidth) {
	using tau = tree<node>;

	DBG(assert(bitwidth >= 1 && bitwidth <= 0xffff);)
	tref subtype = tau::get(tau::subtype, tau::get_num(bitwidth));
	tref type = tau::get(node(tau::type, dict("int")), subtype);
	return tau::get(tau::typed, type);
}

/** @internal @copydoc int_type_id @endinternal */
template<NodeType node>
size_t int_type_id(size_t bitwidth) {
	return ba_types<node>::id(int_type<node>(bitwidth));
}

/** @internal @copydoc is_int_type_family(tref) @endinternal */
template<NodeType node>
bool is_int_type_family(tref t) {
	return ba_types_detail::type_tree_name_is<int_family_name, node>(t, "int");
}

/** @internal @copydoc is_int_type_family(size_t) @endinternal */
template<NodeType node>
bool is_int_type_family(size_t ba_type_id) {
	return ba_types_detail::type_tree_name_is<int_family_name, node>(
		ba_type_id, "int");
}

/** @internal @copydoc is_bv_type_family(tref) @endinternal */
template<NodeType node>
bool is_bv_type_family(tref t) {
	return ba_types_detail::type_tree_name_is<bv_family_name, node>(t, "bv")
		|| is_int_type_family<node>(t);
}

/** @internal @copydoc is_bv_type_family(size_t) @endinternal */
template<NodeType node>
bool is_bv_type_family(size_t ba_type_id) {
	return ba_types_detail::type_tree_name_is<bv_family_name, node>(
			ba_type_id, "bv")
		|| is_int_type_family<node>(ba_type_id);
}

/** @internal @copydoc bv_type_id_like @endinternal */
template<NodeType node>
size_t bv_type_id_like(size_t ba_type_id, size_t bitwidth) {
	return is_int_type_family<node>(ba_type_id)
		? int_type_id<node>(bitwidth) : bv_type_id<node>(bitwidth);
}

/** @internal @copydoc is_tref_bv_type_family @endinternal */
template<NodeType node>
bool is_tref_bv_type_family(tref t) {
	using tau = tree<node>;
	return is_bv_type_family<node>(tau::get(t).get_ba_type());
}

/** @internal @copydoc get_bv_width(tref) @endinternal */
template <NodeType node>
result<size_t> get_bv_width(tref t) {
	using tau = tree<node>;
	using tt = tau::traverser;

	tref num = tt(t) | tau::type | tau::subtype | tau::num | tt::ref;
	if (!num) {
		result<size_t> r;
		return r.with_assert_check_error(code::type_error,
			"get_bv_width: bv type has no explicit bitwidth");
	}
	// Check after reading the full payload: narrowing first would turn an
	// out-of-range width into a plausible in-range one.
	const uint64_t width = tau::get(num).get_num();
	if (width < 1 || width > 0xffff) {
		result<size_t> r;
		return r.with_error(code::invalid_argument,
			"a bitvector width is a number from 1 to 65535",
			{{label::size, static_cast<int_t>(width)}});
	}
	return result<size_t>{static_cast<size_t>(width)};
}

/** @internal @copydoc get_bv_width(size_t) @endinternal */
template <NodeType node>
result<size_t> get_bv_width(size_t ba_type_id) {
	result<size_t> r;
	TAU_TRY(tref t, ba_types<node>::type_tree(ba_type_id));
	return get_bv_width<node>(t);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__BV_TYPES_TMPL_H__
