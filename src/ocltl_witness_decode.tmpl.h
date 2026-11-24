// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__OCLTL_WITNESS_DECODE_TMPL_H__
#define __IDNI__TAU__OCLTL_WITNESS_DECODE_TMPL_H__

namespace idni::tau_lang {

/** @internal @copydoc ocltl_decode_witness @endinternal */
template <typename BA, typename Node>
requires ocltl_atomless_ba<BA, Node>
result<BA> ocltl_decode_witness(const std::vector<BA>& a,
	const std::vector<ocltl_target_atom>& atoms, splitter_type st)
{
	return ocltl_witness_wide<BA, Node>(a,
		ocltl_build_target_mask(a.size(), atoms), st);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__OCLTL_WITNESS_DECODE_TMPL_H__
