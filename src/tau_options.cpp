// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// every limit the table reads is declared before tau_options.h (api.tmpl.h)
#include "tau.h"
#include "api.h"

namespace idni::tau_lang {

// Defined here once: as an inline variable every unit that includes the header
// compiled the table and its start-up code. It is still filled before main().
const option_set tau_core_option_set{ {
	// limits
	{ "time-limit", "limits", std::size_t{ time_limit_param },
		"seconds a command may take; past them it answers that its time "
		"limit is reached (0 = none)" },
	{ "update-time-limit", "limits", std::size_t{ update_time_limit_param },
		"seconds an update of a run may take; one that takes longer is "
		"refused, and the run goes on (0 = none)" },
	{ "memory-limit", "limits", std::size_t{ memory_limit_param },
		"megabytes a command may add to what tau holds, the processes "
		"it runs counted whole; past them it answers that its memory "
		"limit is reached (0 = none)" },
	// solver
	{ "block-max-splits", "solver",
		zero_is_unlimited_codec{}.to_value(block_boole_max_splits),
		"cap per-block Boole-decomposition splits in anti-prenexing "
		"(0 = unlimited) (no effect)" },
	{ "block-max-rounds", "solver",
		zero_is_unlimited_codec{}.to_value(block_max_rounds),
		"cap anti-prenexing quantifier-block driver rounds "
		"(0 = unlimited) (no effect)" },
	{ "cqe-max-clauses", "solver",
		zero_is_unlimited_codec{}.to_value(cqe_max_clauses),
		"cap the DNF clauses complete quantifier elimination may "
		"distribute one scope into (0 = unlimited) (no effect)" },
	{ "lgrs-max-vars", "solver",
		zero_is_unlimited_codec{}.to_value(lgrs_max_vars),
		"hand a pure-equality bitvector system with more distinct "
		"variables than this to the solver instead of solving it "
		"algebraically per width (0 = unlimited)" },
	{ "block-squeeze-cap", "solver", std::size_t{ block_squeeze_cap },
		"skip block squeezing above this operand-set size "
		"(0 = unlimited) (no effect)" },
	{ "max-def-passes", "solver", std::size_t{ max_def_passes },
		"no effect (time-limit and memory-limit bound the work)" },
	{ "max-probe-steps", "solver", std::size_t{ max_probe_steps },
		"no effect (time-limit and memory-limit bound the work)" },
	{ "max-enum-steps", "solver", std::size_t{ max_enum_steps },
		"no effect (time-limit and memory-limit bound the work)" },
	{ "max-rewrite-rounds", "solver", std::size_t{ max_rewrite_rounds },
		"no effect (time-limit and memory-limit bound the work)" },
	{ "normalize-timeout", "solver",
		std::size_t{ anti_prenexing::time_limit_sec },
		"seconds one quantifier elimination may take, whoever asks for "
		"it (a normalization, qelim, the API); a quantifier left then "
		"makes a normalization answer UNKNOWN (0 = no limit)" },
	{ "lean-decide-crosscheck", "solver", false,
		"re-decide the lean constant tests through the full "
		"normalization and report a disagreement" },
	// ltl
	{ "max-consistency-subsets", "ltl",
		std::size_t{ max_consistency_subsets_param },
		"no effect: the k-ary consistency subset checks per atom group "
		"are not capped; only the time or memory limit stops them" },
	{ "max-cover-products", "ltl", std::size_t{ max_cover_products_param },
		"no effect: the ABA oracle's mixed-type coverage expansion is "
		"not capped; only the time or memory limit stops it" },
	{ "ltl-alg", "ltl", std::string("auto"),
		"DEPRECATED, to be removed: auto is the default routing; A, B "
		"and D have no effect" },
	{ "ltl-refinement-rounds", "ltl",
		std::size_t{ ltl_max_refinement_rounds_param },
		"no effect: the ABA-oracle refinement of a realizability check "
		"is not capped; only the time or memory limit stops it" },
	{ "ltl-self-check-steps", "ltl",
		std::size_t{ ltl_self_check_steps_param },
		"steps of the run of the program that checks a realizable or "
		"satisfiable verdict; a violated clause, a run that stops before "
		"them, or a program that cannot be built is an internal error, "
		"but for a verdict decided on the parts that share no output, "
		"whose whole program run refuses: then the program of "
		"each part is run, and the verdict stands with a warning; "
		"a formula that looks back as many steps or more is not checked, "
		"with a warning (0 = no check, the default; the tests run "
		"with 64)" },
	{ "ltl-compositional", "ltl", bool{ ltl_compositional_param },
		"decide and run the parts of a conjunction that share no output "
		"each for itself (off by default)" },
	{ "overflow-warnings", "ltl", bool{ overflow_warnings_param },
		"warn after a realizability check where a run reaches an "
		"operation without an exact value: a division by 0, and with "
		"bv-widening a subtraction below 0 or a shift that loses bits "
		"(on by default)" },
	{ "ltl-window-max-paths", "ltl",
		std::size_t{ ltl_window_max_paths_param },
		"no effect: the strategy paths the multi-step window oracle "
		"examines per check are not capped" },
	{ "program-set-max-disjuncts", "ltl",
		std::size_t{ program_set_max_disjuncts_param },
		"most intersections a program-set expression with a union is "
		"decided as, one by one; past it the expression is decided as one "
		"specification (0 = never split)" },
	{ "ltl-max-observations", "ltl",
		std::size_t{ ltl_max_observations_param },
		"no effect: the observation props whose impossible joint values "
		"the synthesis skeleton assumes away are not capped; only the "
		"time or memory limit stops it" },
	{ "ltl-mealy-max-states", "ltl",
		std::size_t{ data_game_mealy_max_states },
		"no effect: the Mealy view of a program's strategy is not "
		"bounded; only the memory or time limit stops it" },
	{ "ltl-mealy-max-edges", "ltl", std::size_t{ data_game_mealy_max_edges },
		"no effect: the Mealy view of a program's strategy is not "
		"bounded; only the memory or time limit stops it" },
	{ "ltl-witness", "ltl", false,
		"on UNREALIZABLE, print the environment's winning strategy "
		"(HOA) to stderr" },
	{ "ltl-export-strategy", "ltl", std::string(),
		"print the winning strategy to stderr: hoa or dot "
		"(empty = off)" },
	{ "ltl-export-strategy-file", "ltl", std::string(),
		"also write the winning strategy (HOA) to this file "
		"(empty = off)" },
	{ "phi-delta-crosscheck", "ltl", false,
		"no effect: the closed form of Phi_Delta it compared against the "
		"solver is removed" },
	{ "spot-bin", "ltl", std::string(),
		"directory searched for ltlsynt, autfilt, ltlfilt and ltl2tgba before "
		"PATH (empty = off)" },
	{ "ltl-simplification", "ltl", std::string(),
		"ltlsynt --simplify: no, bisim, bwoa, sat, bisim-sat or "
		"bwoa-sat; none means no (empty = the ltlsynt default)" },
	{ "ltl-synth-algo", "ltl", std::string(),
		"ltlsynt --algo of a verdict: ds, ps, lar, lar.old or acd (sd is "
		"asked as acd); the data game tries it first (empty = the ltlsynt "
		"default)" },
	{ "ltl-decompose", "ltl", std::string(),
		"ltlsynt --decompose of a verdict: yes or no "
		"(empty = the ltlsynt default)" },
	{ "ltl-minimize-strategy", "ltl", false,
		"merge the bisimilar states of each strategy ltlsynt returns" },
	{ "ltl-verify-strategy", "ltl", false,
		"check each strategy ltlsynt returns against its formula, and "
		"ask its other constructions when it does not satisfy it" },
	{ "ltl-strategy-max-states", "ltl",
		std::size_t{ ltl_strategy_max_states_param },
		"most states of a strategy; above it ltlsynt is asked again with "
		"--simplify=bwoa-sat, and a strategy still above it is used, with "
		"a warning (0 = no bound)" },
	{ "ltl-fixed-step-split-max-bits", "ltl",
		std::size_t{ ltl_fixed_step_split_max_bits_param },
		"over finite traces only: widest bitvector whose later fixed "
		"step, compared with step t inside since or trigger, is split "
		"into its values; a wider one, and any other type, reads a held "
		"copy there, as every fixed step does over infinite traces (0 = "
		"never split, at most "
		+ std::to_string(ltl_fixed_step_split_bits_cap) + ")" },
	{ "ltl-max-game-aps", "ltl",
		std::size_t{ ltl_max_game_aps_param },
		"no effect: the product game it capped is gone (at most 30, "
		"0 = 30)" },
	{ "ltl-semantics", "ltl", std::string("infinite"),
		"read a temporal formula over infinite traces or over the "
		"finite traces of LTLf, whose end the system chooses: "
		"infinite or finite" },
	{ "ltl-propositions", "ltl", std::string("hybrid"),
		"what one proposition of an LTL skeleton stands for: a "
		"comparison over a stream, a data subformula, or a data "
		"subformula split into its comparisons when another proposition "
		"holds one of them: atoms, subformulas or hybrid" },
	{ "ltl-safety-route", "ltl", std::string("fixpoints"),
		"how sat decides a safety formula: by the Tau fixpoints, the "
		"game deciding what they leave open, or by the game alone: "
		"fixpoints or game" },
	{ "ltl-fixpoint-route", "ltl", bool{ ltl_fixpoint_route_param },
		"decide and run a temporal formula by the game of its direct "
		"fixpoint reduction where it has one, without ltlsynt "
		"(on by default)" },
	{ "program-set-route", "ltl", std::string("streams"),
		"how an expression over values of type tau is found empty or not: by "
		"one specification with hidden streams, by a game on the runs of its "
		"specifications, or by both, a difference being an error: streams, "
		"runs or both" },
	{ "ltl-falling-quantity", "ltl", bool{ ltl_falling_quantity_param },
		"end the game of a quantity that only falls or only grows in "
		"one step instead of one for each of its values "
		"(off by default)" },
	// gc
	{ "gc-min-size", "gc", std::size_t{ 256 },
		"tree-node count floor before gc may trigger" },
	{ "gc-growth-factor", "gc", std::string("1.5"),
		"gc triggers when node count grows by this factor since last "
		"sweep (<= 0 disables the growth-triggered sweeps)" },
	// run
	{ "preprocessing", "run", bool{ preprocessing },
		"BA preprocessing, e.g. bv predicate blasting (no effect)" },
	{ "pwr-semantic", "run", bool{ pwr_semantic_fallback },
		"DEPRECATED, no effect: the default fast-mode pointwise "
		"revision revises" },
	{ "step-definitional-propagation", "run", true,
		"propagate the constants a step formula determines before its "
		"paths are enumerated" },
	{ "spec-size-warn", "run", std::size_t{ 0 },
		"warn when an updated specification exceeds this many "
		"characters (0 = off)" },
	{ "output-prefer", "run", std::string(),
		"soft output preferences of each step, stream=value or "
		"stream=prev, comma separated, first strongest (empty = none)" },
	{ "revision-by-rule", "run", false,
		"an update takes the place of the rules of the outputs it speaks "
		"of, and the rules of the others hold on, in a specification that "
		"defines its outputs one after the other (off: rules that share "
		"outputs give way together)" },
	{ "revision-history-steps", "run", std::size_t{ 32 },
		"played steps a run keeps for its revisions; an update that "
		"reads an older step performs no update (0 = every step)" },
	{ "revision-by-rules", "run", true,
		"keep updates that look at no later step in order and find at "
		"each step what is left of them (off: the revision operator "
		"writes their alternatives out)" },
	{ "cache-bound", "run", std::size_t{ cache_bound },
		"bound the synthesis caches and the verdict memos keyed on a "
		"start time, FIFO eviction (0 = unbounded)" },
	{ "compile-max-table-edges", "run",
		std::size_t{ compile_max_table_edges },
		"most edges of a Mealy view gen/compile carries as a table "
		"instead of solving as the program runs (0 = none)" },
	{ "compile-build-timeout", "run", std::size_t{ compile_build_timeout },
		"no effect: the cmake build of compile is not bounded by a "
		"timeout of its own; only the time or memory limit stops it" },
	{ "bf-dependence-max-nodes", "run",
		std::size_t{ bf_dependence_max_nodes },
		"cap the BDD nodes built to tell whether a Boolean function "
		"depends on a variable (0 = unlimited)" },
	{ "log-max-nodes", "run", std::size_t{ log_max_nodes },
		"most nodes of a formula a debug or trace line prints; a larger "
		"one prints as its size (0 = unlimited)" },
} };

} // namespace idni::tau_lang
