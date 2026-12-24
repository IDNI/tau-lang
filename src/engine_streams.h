// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file engine_streams.h
 * @brief The names of the streams Tau makes for itself, and the refusal of
 * a text that names one of the hidden ones.
 *
 * Streams form one namespace: a stream named in a specification, in the
 * body of a constant of type tau or in a value Tau prints is one stream
 * (they must be: an update and the Boolean operations relate streams by
 * name, so a value must mean the same streams wherever it goes). Tau adds
 * streams of its own of two kinds.
 *
 * Streams that appear in a value Tau prints, which are ordinary output
 * streams that a user may name anywhere (a printed value typed back names
 * the same stream):
 * - `o__split<n>`: the output a split of a value of type tau tests when no
 *   stream the value reads gives a proper part
 *   (`{ always o__split<n>[t]:tau = 0 }:tau`, the tau algebra's splitter
 *   in tau_ba.tmpl.h, splitter.h); n is the least index no literal of the
 *   value reads, so the split is proper whatever else names the stream;
 * - `o__chk<n>`: the outputs of the values strictly between 0 and 1 that
 *   the self-check plays on an input of type tau (ltl_self_check.h).
 *
 * Hidden streams, which no value holds and no run prints, and which must
 * be fresh with respect to everything they are combined with:
 * - `w_ps...`: the hidden streams of a compiled value of type tau, used
 *   only to decide its realizability (program_set.h: predictions
 *   `w_ps<n>_d_<x>`, selectors `w_ps<n>_b`, memberships `w_ps<n>_m`, the
 *   inputs `w_ps_u<j>` of the fixed universe of programs, and a run's own
 *   union and complement updates `w_psup<n>_...`; a union's selector and
 *   membership bits of an update are hidden uninterpreted constants
 *   `<:_w_psup<n>_..._b>` instead, which no user text can name, and so is
 *   the value a stream had k steps before step 0, `<:_w_ps_d_<k>_<x>>`);
 * - `o__ltl_alive` (finite traces, ltl_aba_limits.h), and the data game's
 *   `o__code`, `o__code<n>`, `o__class` and `o__dg_before...`
 *   (ltl_aba_data_game.tmpl.h), and the bits `o__bit<n>` in which a game of
 *   the direct fixpoint route remembers what is asked
 *   (fixpoint_route.tmpl.h).
 * A user stream of a hidden name would be read by Tau as its own (a
 * universe input the run feeds itself, a selector shared with a compile).
 * The parse refuses a text that names one (tree::get,
 * tau_tree_from_parser.tmpl.h), where the stream is declared or read, in a
 * specification and in the body of a constant alike; Tau's own trees are
 * never parsed and need no exemption. A text Tau writes and parses itself
 * (a decision's built text) is parsed in an engine_stream_names_scope.
 *
 * The `w_ps` names were refused before this check where a command reads a
 * specification (`run` and the verdicts: is_reserved_stream_name and api's
 * reserved_stream_refusal) and where the REPL
 * declares a stream; the parse adds their declaration and their reading
 * in the body of a constant, and leaves a reading in a specification to
 * those checks, which report it beside the other errors of the
 * specification. The other reserved prefixes (`o__ltl_s`, `o__warmup`,
 * `w_`, ...) are checked there only.
 */

#ifndef __IDNI__TAU__ENGINE_STREAMS_H__
#define __IDNI__TAU__ENGINE_STREAMS_H__

#include <cstddef>
#include <string>
#include <string_view>

namespace idni::tau_lang {

/// The message of the refusal of a hidden stream Tau keeps for itself; its
/// first words are those of the refusal of the other reserved prefixes.
inline constexpr std::string_view engine_stream_name_refused =
	"Stream name uses a reserved internal prefix: Tau names the hidden "
	"streams it adds itself so (w_ps..., o__ltl_alive, o__code<n>, "
	"o__class, o__dg_before..., o__bit<n>); rename the stream";

/// Whether @p name is @p prefix followed by one or more digits.
inline bool is_numbered_stream_name(std::string_view name,
	std::string_view prefix)
{
	if (name.size() <= prefix.size() || !name.starts_with(prefix))
		return false;
	for (char c : name.substr(prefix.size()))
		if (c < '0' || c > '9') return false;
	return true;
}

/// Whether @p name is one of the hidden streams of a compiled value of type
/// tau, as is_program_set_stream (io_context.h) reads it.
inline bool is_program_set_stream_name(std::string_view name) {
	return name.size() > 4 && name.starts_with("w_ps");
}

/// Whether @p name is an input of the universe of programs that a compiled
/// value of type tau adds (program_set_compiled::universe_inputs):
/// `w_ps_u<j>`, or `w_psup<n>__u<j>` in an update a run compiled
/// (interpreter::update_specification). Every other hidden stream of such a
/// value is an output, a prediction `w_ps<n>_d_<x>` among them, whatever the
/// name of the input x it predicts.
inline bool is_universe_input_name(std::string_view name) {
	if (!name.starts_with("w_ps")) return false;
	name.remove_prefix(4);
	if (name.starts_with("up")) {
		const size_t end = name.find('_');
		if (end == std::string_view::npos || !is_numbered_stream_name(
			name.substr(0, end), "up")) return false;
		name.remove_prefix(end + 1);
	}
	return is_numbered_stream_name(name, "_u");
}

/// Whether @p name is a stream Tau makes for itself that a value it prints
/// can name (`o__split<n>`, `o__chk<n>`): an ordinary output stream, which
/// a user may name too (the file comment).
inline bool is_engine_printed_stream_name(std::string_view name) {
	return is_numbered_stream_name(name, "o__split")
		|| is_numbered_stream_name(name, "o__chk");
}

/// Whether @p name is one a run keeps for outputs of its own, which it plays at
/// every step and never writes: the state bits of an automaton, the hidden streams
/// `w_<...>` of a compiled program set, the bits of a step counter, the warm-up of a
/// clause, the `_e` and `_f` streams, and the marks `o__zero_<n>` of a read before
/// step 0 (zero_open_mark). A specification may not use one.
inline bool is_reserved_stream_name(const std::string& name) {
	return (name.size() > 8 && name.starts_with("o__ltl_s"))
		|| (name.size() > 8 && name.starts_with("o__zero_"))
		|| (name.size() > 9 && name.starts_with("o__ltl_ms"))
		|| (name.size() > 10 && name.starts_with("o__ltl_ctr"))
		|| name == "o__warmup"
		|| (name.size() > 2 && name.starts_with("w_"))
		|| (name.size() > 1 && (name.starts_with("_e")
			|| name.starts_with("_f")));
}

/// Whether @p name is a bit in which a game of the direct fixpoint route
/// remembers what is asked.
inline bool is_remembered_bit_name(std::string_view name) {
	return is_numbered_stream_name(name, "o__bit");
}

/// Whether @p name is a hidden stream Tau makes for itself (the file
/// comment), the hidden streams of a compiled value of type tau included.
inline bool is_engine_hidden_stream_name(std::string_view name) {
	return name == "o__ltl_alive"
		|| name == "o__code" || is_numbered_stream_name(name, "o__code")
		|| name == "o__class" || is_remembered_bit_name(name)
		|| (name.size() > 12 && name.starts_with("o__dg_before"))
		|| is_program_set_stream_name(name);
}

/// Whether @p name is a stream Tau makes for itself, of any family above.
inline bool is_engine_stream_name(std::string_view name) {
	return is_engine_printed_stream_name(name)
		|| is_engine_hidden_stream_name(name);
}

/// Depth of the engine_stream_names_scope in force on this thread.
inline thread_local size_t engine_stream_names_depth = 0;

/// While alive, the parse reads Tau's own hidden stream names in a text Tau
/// wrote itself (a decision's built text, ltl_aba_normalization.tmpl.h).
/// Never opened for a text a user gave.
struct engine_stream_names_scope {
	engine_stream_names_scope() { ++engine_stream_names_depth; }
	~engine_stream_names_scope() { --engine_stream_names_depth; }
	engine_stream_names_scope(const engine_stream_names_scope&) = delete;
	engine_stream_names_scope& operator=(const engine_stream_names_scope&)
		= delete;
};

/// Depth of the tau_constant_body_scope in force on this thread.
inline thread_local size_t tau_constant_body_depth = 0;

/// While alive, the parse reads the body of a constant of type tau
/// (parse_tau, tau_ba.tmpl.h): a specification of the programs in the set,
/// over the fixed universe of all streams, which a compile of the value
/// extends with its own `w_ps` streams.
struct tau_constant_body_scope {
	tau_constant_body_scope() { ++tau_constant_body_depth; }
	~tau_constant_body_scope() { --tau_constant_body_depth; }
	tau_constant_body_scope(const tau_constant_body_scope&) = delete;
	tau_constant_body_scope& operator=(const tau_constant_body_scope&)
		= delete;
};

/**
 * @brief Whether the parse refuses a text that names the stream @p name: a
 * hidden stream Tau makes for itself, unless Tau parses its own text
 * (engine_stream_names_scope). A stream that a value Tau prints names
 * (`o__split<n>`, `o__chk<n>`) is an ordinary output stream and never
 * refused. A hidden stream of a compiled value of type tau (`w_ps...`) is
 * refused where it is declared or read in the body of a constant of type
 * tau; read in a specification, it is refused by the checks of the
 * commands that read one (the file comment). The data game's and the
 * finite traces' hidden streams are refused wherever they are named.
 * @param name The stream's name as written.
 * @param declared Whether the text declares the stream (`:= in`/`:= out`).
 */
inline bool refuses_engine_stream_name(std::string_view name,
	bool declared)
{
	if (engine_stream_names_depth > 0) return false;
	if (is_program_set_stream_name(name))
		return declared || tau_constant_body_depth > 0;
	return is_engine_hidden_stream_name(name);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__ENGINE_STREAMS_H__
