// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file ltl_aba_result.h
 * @brief The strategy automaton of an LTL(ABA) solution and its HOA parser.
 *
 * Separate from ltl_aba.h, which reaches normalizer.h.
 *
 * Include tau_tree.h before this file. It deliberately includes nothing of its
 * own beyond the standard library, because it is reachable from inside
 * tau_tree.h's own include chain, where an include guard it had already set
 * would leave its declarations missing.
 */

#ifndef __IDNI__TAU__LTL_ABA_RESULT_H__
#define __IDNI__TAU__LTL_ABA_RESULT_H__

#include <optional>
#include <string>
#include <vector>

namespace idni::tau_lang {

/** @brief One transition of a strategy automaton as Spot's HOA spells it. */
struct hoa_edge {
	std::string guard_label;  // Boolean formula over AP indices, e.g. "0&!1"
	size_t dst = 0;
	bool accepting = false;   // true if this edge carries an acceptance mark
};

/** @brief A strategy automaton parsed out of Spot's HOA output. */
struct hoa_automaton {
	size_t num_states = 0;
	size_t initial_state = 0;
	std::vector<std::string> aps;       // atomic proposition names
	std::vector<std::vector<hoa_edge>> edges; // edges[src] = outgoing edges
	std::vector<bool> state_accepting;  // true if state has acceptance mark
};

// `result` (the idni::tau_lang alias for idni::diagnostics::result) must
// already be visible wherever this header is included -- tau_diagnostics.h
// is safe to include ahead of this file (it reaches nothing beyond the
// standard library itself), unlike normalizer.h.
/**
 * @brief Parse the HOA text of a strategy automaton printed by Spot.
 * @param hoa_text the HOA output of `ltlsynt` or `autfilt`
 * @return the automaton, or the `parse_error` of `hoa_scan::scan` under an
 * `internal_error`: the text is not a HOA automaton, a line it reads is
 * malformed, a body line is neither a state nor an edge with a label, or
 * its state count is above the length of the text.
 */
result<hoa_automaton> parse_hoa(const std::string& hoa_text);

/**
 * @brief The machine @p aut in Graphviz dot. A comment names the propositions
 * its labels number.
 */
std::string mealy_dot(const hoa_automaton& aut);

/** @brief Defined in ltl_aba_normalization.tmpl.h; incomplete is enough here. */
template <NodeType node>
struct ltl_aba_solution;

} // namespace idni::tau_lang

#endif // __IDNI__TAU__LTL_ABA_RESULT_H__
