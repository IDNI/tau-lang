// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file qlt_options.h
 * @brief The option set of the qlt algebra and the binding of each option to
 * its field.
 *
 * qlt_descriptor.tmpl.h includes this file. Its `declared_options()` gives
 * @ref qlt_option_set, which the pack declares, and its `bind_options()`
 * calls @ref qlt_bind_options.
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__QLT__QLT_OPTIONS_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__QLT__QLT_OPTIONS_H__

#include <cstddef>

#include "utility/options.h"
#include "option_codecs.h"
#include "tau_diagnostics.h"
#include "tau_tree.h"
#include "boolean_algebras/qlt/qlt.h"

namespace idni::tau_lang {

/// The options of qlt. Each name carries the type prefix, so the command
/// line, the REPL and the environment use one name.
inline const option_set qlt_option_set{ {
	{ "qlt-t3-cap", "qlt", std::size_t{ qlt_t3_encoding_cap },
		"cap the data atoms the qlt T3 encoding of the semantic revision "
		"(pwr-semantic) accepts before fast mode revises instead (at most "
		"30; 0 = 30)" },
	{ "qlt-const-output-max", "qlt", std::size_t{ qlt_const_output_max },
		"no effect: the data game decides qlt, and nothing enumerates "
		"constant outputs" },
	{ "qlt-cells-budget", "qlt", std::size_t{ qlt_cells_budget },
		"no effect: a qlt decision by cells visits every cell it needs "
		"and stops only at the time or memory limit" },
	{ "qlt-cells-max-params", "qlt", std::size_t{ qlt_cells_max_params },
		"no effect: a qlt decision by cells ranges over any number of "
		"free variables and named endpoints" },
} };

/// Binds each option of @ref qlt_option_set to its field. A cap changes
/// which verdicts qlt reaches, so a write empties the tree caches.
template <NodeType node>
result<void> qlt_bind_options(options_repository& repo) {
	result<void> r;
	const option_hook hook = ba_option_hook([] {
		tree<node>::clear_caches(); });
	// 0 reads 30 (qlt_t3_encoding_cap_effective); a value above 30 is
	// refused rather than run as 30, so the value `get` shows is the one
	// in force.
	TAU_TRY_VOID(repo.bind("qlt-t3-cap", qlt_t3_encoding_cap,
		ranged_count_codec{ 0, 30 }, hook));
	TAU_TRY_VOID(repo.bind("qlt-const-output-max", qlt_const_output_max,
		hook));
	TAU_TRY_VOID(repo.bind("qlt-cells-budget", qlt_cells_budget, hook));
	TAU_TRY_VOID(repo.bind("qlt-cells-max-params", qlt_cells_max_params,
		hook));
	return r;
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__QLT__QLT_OPTIONS_H__
