// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

namespace idni::tau_lang {

/** @internal @copydoc ocltl_decode_witness @endinternal */
template <typename BA, typename Node>
requires ocltl_atomless_ba<BA, Node>
result<BA> ocltl_decode_witness(const std::vector<BA>& a,
	const std::vector<ocltl_target_atom>& atoms, splitter_type st)
{
	using desc = ba_descriptor<BA, Node>;
	result<BA> r;
	TAU_TRY(auto mask, ocltl_build_target_mask(a.size(), atoms));
	TAU_TRY(BA b, (ocltl_witness_wide<BA, Node>(a, mask, st)));
	const BA unit = ocltl_unit<BA, Node>();
	for (const auto& c : atoms) {
		if (c.asserted) continue;
		std::optional<BA> v;
		if (c.coord != ocltl_target_none) v.emplace(a[c.coord]);
		else v.emplace(c.const_is_one ? unit : ~unit);
		TAU_TRY(bool equal, desc::is_zero((b & ~*v) | (~b & *v)));
		if (equal)
			return r.with_error(code::solver_error, "the decoded value "
				"meets a \"!=\" atom of its D-pattern");
	}
	return r.with_value(std::move(b));
}

} // namespace idni::tau_lang
