// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Spot subprocess backend: everything that shells out to ltlsynt, autfilt,
// ltlfilt or ltl2tgba lives here. A generic LTL API over strings -- no tau tree
// type crosses into this file, so it needs nothing from normalizer.h or
// the pack, and an out-of-tree consumer can use it with libTAU alone. The
// implementation is spot.cpp.
//
// The exit-code convention of each tool is decided once, inside
// `spawn_capture`, at the moment the exit code exists: no caller of the
// public surface below ever branches on a raw process exit code.

#ifndef __IDNI__TAU__BACKENDS__SPOT_H__
#define __IDNI__TAU__BACKENDS__SPOT_H__

#include <functional>
#include <string>
#include <vector>

#include "spawn_capture.h"
#include "tau_diagnostics.h"

namespace idni::tau_lang {

/// How ltlsynt builds and simplifies a strategy. An empty field keeps the
/// default of ltlsynt.
struct synthesis_options {
	/// `--algo=`: ds, ps, lar, lar.old or acd; sd is asked as acd, with a
	/// warning (sd_not_asked_warning).
	std::string algo;
	/// `--decompose=`: yes or no.
	std::string decompose;
	/// `--simplify=`: no, bisim, bwoa, sat, bisim-sat or bwoa-sat.
	std::string simplify;
	/// `--semantics=Moore`: the outputs of a step are chosen before its
	/// inputs are seen. Mealy otherwise.
	bool moore = false;
	/// `--aiger --verify`: the strategy as an AIGER circuit, which Spot
	/// checks against the formula and follows with `Circuit was verified`;
	/// `synthesize` requires that note and removes it.
	bool aiger = false;
	/// `--verify`: Spot checks the strategy against the formula and follows
	/// it with `/*Strategy was verified*/`; `synthesize` requires that note
	/// and removes it.
	bool verify = false;
	/// Check the strategy against the formula here (strategy_satisfies),
	/// conjunct by conjunct. A strategy that does not satisfy it is asked
	/// again with the other constructions (`--algo=`), within the same
	/// `timeout_sec`. When none gives one that does, the verdict is
	/// REALIZABLE with no strategy (an empty `hoa`) and a warning that
	/// names the constructions rejected; it is an internal error only when
	/// a construction other than sd answered UNREALIZABLE. Not applied
	/// with `aiger` or `verify`, where ltlsynt checks for itself.
	bool check = false;
	/// `--unobservable-ins=`: inputs the strategy does not see. It reads the
	/// other inputs only and must win whatever values these take. Only the
	/// names listed here are hidden, whatever the names of the inputs.
	std::vector<std::string> unobservable_ins = {};
};

/// Verdict of an `ltlsynt` synthesis call. `hoa` is non-empty only when
/// `realizable` is true; it is empty with `realizable` true only when
/// `synthesis_options::check` rejected the strategy of every construction,
/// and a caller that needs a strategy then refuses the formula.
struct synthesis_verdict {
	bool realizable;
	std::string hoa;
};

/// Whether every run of the strategy @p hoa satisfies @p formula, both in
/// Spot's syntax. For `A -> (C1 & ... & Cm)` no run may satisfy `A & !Ci`
/// for any i, and each of these is translated on its own (`ltlfilt --lbt`
/// to split, `ltl2tgba`, `autfilt --intersect`): the property `ltlsynt
/// --verify` checks, at a fraction of its cost on large formulas, where
/// the automaton of the whole negated formula is far larger than the
/// strategy.
///
/// A run is any infinite path of the graph of @p hoa, since that is what
/// Tau executes: the check is made on the states and edges Tau reads from
/// @p hoa (hoa_scan::scan), written out with trivial acceptance, so a run
/// the condition of @p hoa would reject counts too.
/// ltlsynt prints its strategies with `Acceptance: 0 t`, where this changes
/// nothing.
///
/// @param formula LTL formula, on one line.
/// @param hoa The strategy as ltlsynt prints it.
/// @param timeout_sec Cap on the whole check, `<= 0` for none: each tool
/// gets what the ones before it left.
/// @return Whether the strategy satisfies the formula, or an error when the
/// check could not be made.
result<bool> strategy_satisfies(const std::string& formula,
	const std::string& hoa, int timeout_sec);

/// Whether the strategy @p hoa answers every input at every reachable
/// state: with its outputs @p outs projected away (`autfilt --remove-ap`,
/// existential) it is complete over the inputs. strategy_satisfies judges
/// the runs a strategy has; a state without a transition for some input
/// has no run for it, so a strategy can satisfy its formula and still have
/// no answer to a legal input.
/// As in strategy_satisfies, the check is made on the states and edges Tau
/// reads from @p hoa. Its outputs (those of @p outs it declares) reach
/// autfilt under short names of its own, in as many calls as their list
/// needs to fit a command line, so neither the number of outputs nor the
/// length of their names keeps the check from running.
/// @param hoa The strategy as ltlsynt prints it.
/// @param outs The output propositions.
/// @param timeout_sec Cap on the whole check, `<= 0` for none: each tool
/// gets what the ones before it left.
/// @return Whether every reachable state answers every input, or an error
/// when the check could not be made.
result<bool> strategy_answers_every_input(const std::string& hoa,
	const std::vector<std::string>& outs, int timeout_sec);

/// Run ltlsynt on a propositional LTL formula in Spot syntax over the given
/// input/output proposition names and return its verdict.
///
/// An error result means no verdict was produced at all -- ltlsynt not on
/// PATH, the time limit of the request (`timeout_sec`) reached, a
/// usage/internal error, or output carrying neither a REALIZABLE nor an
/// UNREALIZABLE line -- and must never be read as a definitive
/// UNREALIZABLE. The formula goes to
/// ltlsynt through a temporary file. When the construction asked
/// (`opts.algo`, empty for lar, the default) gives up on the formula
/// because it needs more acceptance sets than Spot allows, which ltlsynt
/// says on stderr, the formula is asked
/// again with `--algo=acd`, then `--algo=ps`, then `--algo=ds`, and the
/// first verdict is the answer, with a warning when the construction was
/// asked for. When `opts.decompose` turned the decomposition off and every
/// construction gives up, each is asked again with `--decompose=yes`, and
/// a verdict so found carries a warning. When every call gives up, the
/// call is refused (`code::solver_error` with `label::limit`, the limit
/// ltlsynt printed): the limit is one of how Spot was built
/// (`--enable-max-accsets`), and the error names it. A call that exits
/// with no verdict otherwise, while decomposing, is asked once more with
/// `--decompose=no` (Spot 2.16.3 fails so on some formulas); any other
/// failure is not asked again. `--global-equivalence=no` goes with every
/// call: up to 2.16.3 that simplification answers UNREALIZABLE for some
/// realizable formulas. `--algo=sd` is asked as
/// `--algo=acd`, with a warning: Spot 2.16.3 answers UNREALIZABLE with it
/// for some realizable formulas.
///
/// @param formula LTL formula in Spot syntax.
/// @param ins Input proposition names (`--ins=`, omitted when empty); those
/// of `opts.unobservable_ins` go as `--unobservable-ins=` instead.
/// @param outs Output proposition names (`--outs=`, omitted when empty).
/// When the lists exceed a command line, the propositions of the lists go
/// to ltlsynt under short names (`i<k>` for an input, `o<k>` for an output,
/// `u<k>` for a hidden input) in the formula and the lists, and the
/// strategy (its HOA `AP:` item, or the symbol table of an AIGER circuit)
/// comes back under the names given here. Of the short lists the longer of
/// `--ins=` and `--outs=` is left out, and only the shorter goes; ltlsynt is
/// not started, and the result is an error, only when that one is empty or
/// does not fit either, which takes some twenty thousand propositions of
/// each kind.
/// @param timeout_sec Wall-clock limit in seconds of the whole call, set by
/// its caller, `<= 0` for none: the probes of ltlsynt (check_ltlsynt), every
/// ltlsynt call (the constructions asked again, and with `opts.check` every
/// construction) and every tool of a check share it, each with a watchdog
/// of what the ones before it left. Once it is spent, also in the middle of
/// a check, the call is an error that says the time limit of the request
/// was reached and carries `label::timeout`. Inside a command they share
/// its time limit too (global_limits.h): past its deadline no tool starts,
/// and the command reaches that limit.
/// @param opts The non-empty fields go to ltlsynt as `--algo=`,
/// `--decompose=` and `--simplify=`, `moore` as `--semantics=Moore` and
/// `aiger` as `--aiger --verify`.
/// @return The verdict, with the strategy HOA when realizable (none when
/// `opts.check` rejected every strategy, see synthesis_options), or an error
/// (`code::solver_error`) when no verdict was produced, or when `aiger` or
/// `verify` asked for a verification and a realizable strategy lacks its
/// note.
result<synthesis_verdict> synthesize(const std::string& formula,
	const std::vector<std::string>& ins,
	const std::vector<std::string>& outs, int timeout_sec,
	const synthesis_options& opts = {});

/// The verdict of ltlsynt alone, `ltlsynt --realizability`, without a strategy:
/// @p meanwhile is work of the caller while ltlsynt runs, which can end it
/// (spawn_options::meanwhile). It is not called when ltlsynt does not start.
/// Asked once, with no other construction after one that gave up: this is the
/// second of two ways to a verdict, and the first goes on without it. `algo`,
/// `decompose`, `simplify` and `unobservable_ins` of @p opts are read.
/// @return Whether @p formula is realizable, or an error when ltlsynt gave no
/// verdict or was ended.
result<bool> realizability(const std::string& formula,
	const std::vector<std::string>& ins,
	const std::vector<std::string>& outs, const synthesis_options& opts,
	const std::function<bool(const std::function<bool()>&)>& meanwhile);

/// Run `ltlsynt --print-game-hoa` and return the raw game-HOA text. A
/// caller that needs a parsed game (the data game) parses this text itself --
/// the game structure is tau-lang's, not this backend's. Same
/// no-verdict-is-an-error contract as `synthesize`. A non-empty `algo` is
/// passed as `--algo=`. The game is printed with `--polarity=no`,
/// `--decompose=no`, `--global-equivalence=no` and `--bypass=no`, so it is
/// the single, unsimplified arena over every proposition, with the exact
/// letter language of the formula. The inputs of @p unobservable_ins go as
/// `--unobservable-ins=`, as in `synthesize`; the printed game leaves them
/// out. A construction that gives up on the formula for want of acceptance
/// sets is replaced as in `synthesize`, with a warning, and refused as there
/// when every one gives up (never decomposed), and `sd` is asked as
/// `acd`, as there: Spot 2.16.3 builds with it, for some realizable
/// formulas, a game the environment wins. @p timeout_sec bounds the whole
/// call as in `synthesize`: the probes of ltlsynt and every construction
/// asked share it.
result<std::string> synthesize_game(const std::string& formula,
	const std::vector<std::string>& ins,
	const std::vector<std::string>& outs, int timeout_sec,
	const std::string& algo = {},
	const std::vector<std::string>& unobservable_ins = {});

/// Run `autfilt --dot` on HOA text (written to a temporary file) and return
/// the rendered dot text; an error when autfilt is missing, times out
/// (`timeout_sec <= 0` disables the watchdog) or exits non-zero.
result<std::string> to_dot(const std::string& hoa_text, int timeout_sec);

/// Run `ltlfilt -r -F` on a formula (written to a temporary file) and report
/// whether it printed "1": the simplifications of -r reduce `q | !q` across
/// clauses, which the basic rewriting alone leaves. A caller using this as an
/// optimization fast path treats any error the same as "not proven".
result<bool> is_tautology(const std::string& formula, int timeout_sec);

/// Run `ltlfilt --from-ltlf=<alive>` on an LTLf formula (written to a
/// temporary file) and return the LTL formula it prints: @p alive holds on
/// a prefix of the trace, the finite trace the formula is read over, and
/// never again after it. An error when ltlfilt is missing, times out
/// (`timeout_sec <= 0` disables the watchdog), exits non-zero or prints
/// nothing.
result<std::string> from_ltlf(const std::string& formula,
	const std::string& alive, int timeout_sec);

/// is_tautology over several formulas in one `ltlfilt -r -F` run, one formula
/// per line: element i is true iff formula i printed "1". An error when
/// ltlfilt is missing, times out or prints a line count other than the
/// number of formulas.
result<std::vector<bool>> are_tautologies(
	const std::vector<std::string>& formulas, int timeout_sec);

/// True iff this build can spawn ltlsynt: always false under Emscripten (no
/// process model), else whether `ltlsynt --version` starts, under a
/// watchdog of @p timeout_sec seconds (`<= 0` for none). The answer is kept
/// until `spot-bin` names another folder. Reuses `spawn_capture`'s own
/// lookup and not-found detection, so the two can never disagree about
/// whether ltlsynt is reachable.
bool available(int timeout_sec);

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BACKENDS__SPOT_H__
