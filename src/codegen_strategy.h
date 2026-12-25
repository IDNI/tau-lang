// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The runtime shape of a compiled Mealy strategy, and how to walk it.
//
// A generated header can stand alone. Keep this to the standard library.
//
// Guard convention: an edge's `guard` holds three runs of entries, in this
// order:
//   - one per input AP, in the order the emitting program_desc lists its
//     inputs;
//   - one per step guard `__step_ge<k>`, in the order of
//     program_desc::step_guard_ks: true from step k on, which step()
//     computes from the program's own step count;
//   - one per FLAG-kind output field, in the order program_desc lists its
//     outputs (a witness-kind output has no slot here — its value is a
//     per-edge C++ expression baked into source, not table data; see
//     cpp_codegen.h's program_desc/edge_desc).
// `strategy_step` matches only the first `num_inputs` entries, the inputs
// and the step guards, against the caller-supplied `ap[]` — the remaining
// entries are read by the caller, from the returned edge, to assign flag
// outputs. -1 = must be false, 0 = don't care, +1 = must be true (matching)
// or is-assigned (output slots).

#ifndef __IDNI__TAU__CODEGEN_STRATEGY_H__
#define __IDNI__TAU__CODEGEN_STRATEGY_H__

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace idni::tau_lang::codegen {

/// @brief One outgoing transition from some state.
struct edge {
	/// Input and step-guard match entries, then flag-output slots (see the
	/// file comment).
	std::vector<std::int8_t> guard;  // see file comment for the layout
	/// Index of the state the transition leads to.
	std::size_t dst = 0;
};

/// @brief A full Mealy strategy: which state to start in, and each state's edges.
struct strategy {
	/// Number of states; `edges` has one entry per state.
	std::size_t num_states = 0;
	/// Index of the state a run starts in.
	std::size_t initial_state = 0;
	/// Number of leading `guard` entries that are matched against `ap[]`,
	/// the inputs and the step guards; the rest are flag-output assignment
	/// slots. Needed because `edge` carries both kinds of entry in one
	/// array and `strategy_step` cannot otherwise tell them apart without
	/// naming the source spec's I/O split.
	std::size_t num_inputs = 0;
	std::vector<std::vector<edge>> edges;  // edges[src] = outgoing edges
	/// Atomic-proposition names in guard order (inputs, step guards, then
	/// flag outputs). Empty means "unset"; revise() only compares this
	/// against the program's own aps when it is non-empty.
	std::vector<std::string> aps;
};

// Only slots after the indexed prefix are stored. With one edge per
// valuation in every state, the row is the edge index and Rows is zero.
template <std::size_t Bits, std::size_t Inputs, std::size_t Slots,
	std::size_t Rows, std::size_t Count>
struct fixed_strategy {
	struct transition {
		std::array<std::int8_t, Slots> guard;
		std::size_t dst;
	};
	std::size_t num_states;
	struct {
		std::size_t first[Rows + 1];
		transition data[Count ? Count : 1];

		// For incremental initialization seed each end with its row's start.
		struct cursor {
			transition* data;
			std::size_t& end;
			constexpr void push_back(transition e) { data[end++] = e; }
		};
		constexpr cursor operator[](std::size_t i) {
			return {data, first[i + 1]};
		}
	} edges;
};

template <class Edge>
inline const Edge* first_match(const Edge* row, std::size_t count,
	std::size_t inputs, const bool* ap)
{
	for (std::size_t k = 0; k < count; ++k) {
		const auto& g = row[k].guard;
		std::size_t i = 0;
		for (; i < inputs && i < g.size(); ++i)
			if ((g[i] == 1 && !ap[i]) || (g[i] == -1 && ap[i])) break;
		if (i == inputs || i == g.size()) return row + k;
	}
	return nullptr;
}

template <std::size_t Bits, std::size_t Inputs, std::size_t Slots,
	std::size_t Rows, std::size_t Count>
inline auto strategy_step(
	const fixed_strategy<Bits, Inputs, Slots, Rows, Count>& s,
	std::size_t src, const bool* ap) -> decltype(&s.edges.data[0])
{
	if (src >= s.num_states) return nullptr;
	std::size_t row = src << Bits;
	for (std::size_t i = 0; i < Bits; ++i) row |= std::size_t(ap[i]) << i;
	const auto& t = s.edges;
	if constexpr (Rows == 0) return t.data + row;
	else return first_match(t.data + t.first[row],
		t.first[row + 1] - t.first[row], Inputs - Bits, Bits ? ap + Bits : ap);
}

/**
 * @brief The first outgoing edge of @p src whose input guard entries are all
 * consistent with @p ap.
 *
 * Only the leading `min(s.num_inputs, guard.size())` entries are compared
 * (0 = don't care, so a shorter or all-zero guard always matches); edges are
 * tried in their stored order.
 * @param s The strategy to step.
 * @param src The current state index.
 * @param ap Input valuation in guard order; at least `s.num_inputs` valid
 * entries.
 * @return The matching edge, or nullptr when @p src is out of range or no
 * edge matches. A complete synthesized strategy always matches; a revised
 * (PWR) one is checked by `revise()` for its shape only, not proven
 * complete.
 */
inline const edge* strategy_step(const strategy& s, std::size_t src, const bool* ap) {
	if (src >= s.edges.size()) return nullptr;
	const auto& row = s.edges[src];
	return first_match(row.data(), row.size(), s.num_inputs, ap);
}

} // namespace idni::tau_lang::codegen

#endif // __IDNI__TAU__CODEGEN_STRATEGY_H__
