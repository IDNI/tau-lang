#!/usr/bin/env python3
"""
Test script checking the runtime budgets and engine switches the binding
exposes: every setter accepts a value, the tree-node budget refuses a call,
a call past its memory limit answers that limit, the options the two limits
replace are gone, and every option reads back by name what was set.
"""

import sys

import tau_loader as tau

# The search of the memory limit case is over bv[128].
HAS_BV = any(n.startswith("bv-") for n in tau.option_names())

COUNT_SETTERS = (
	"set_time_limit", "set_memory_limit",
	"set_block_max_splits", "set_block_max_rounds", "set_cqe_max_clauses",
	"set_lgrs_max_vars", "set_block_squeeze_cap", "set_max_def_passes",
	"set_max_enum_steps",
	"set_max_probe_steps", "set_max_rewrite_rounds",
	"set_max_simplify_rounds", "set_gc_min_size", "set_spec_size_warn",
	"set_revision_history_steps",
	"set_max_consistency_subsets",
	"set_cache_bound", "set_max_cover_products",
	"set_ltl_ctl_star_tableau_max_states",
	"set_ltl_max_refinement_rounds",
	"set_ltl_self_check_steps",
	"set_ltl_strategy_max_states", "set_ltl_fixed_step_split_max_bits",
	"set_ltl_max_game_aps",
	"set_ltl_window_max_paths", "set_program_set_max_disjuncts",
	"set_ba_decision_pins", "set_ltl_max_observations",
	"set_ltl_mealy_max_states", "set_ltl_mealy_max_edges",
	"set_compile_max_table_edges", "set_compile_build_timeout",
	"set_bf_dependence_max_nodes", "set_max_blast_reentry_depth",
	"set_log_max_nodes",
)

# The shipped default of each count setter, restored after the round trip.
COUNT_DEFAULTS = {
	"set_lgrs_max_vars": 8, "set_max_probe_steps": 0,
	"set_gc_min_size": 256,
	"set_revision_history_steps": 32,
	"set_max_consistency_subsets": 0, "set_cache_bound": 4096,
	"set_max_cover_products": 0,
	"set_ltl_ctl_star_tableau_max_states": 64,
	"set_ltl_max_refinement_rounds": 0,
	"set_ltl_self_check_steps": 64,
	"set_ltl_strategy_max_states": 0,
	"set_ltl_fixed_step_split_max_bits": 2,
	"set_ltl_max_game_aps": 30,
	"set_ltl_window_max_paths": 0, "set_ba_decision_pins": 4096,
	"set_program_set_max_disjuncts": 64,
	"set_ltl_max_observations": 0, "set_ltl_mealy_max_states": 0,
	"set_ltl_mealy_max_edges": 0, "set_compile_max_table_edges": 400,
	"set_compile_build_timeout": 0,
	"set_bf_dependence_max_nodes": 65536,
	"set_log_max_nodes": 10000,
}

FLAG_SETTERS = {
	"set_preprocessing": True, "set_ba_component_factoring": True,
	"set_pwr_semantic_fallback": False,
	"set_step_definitional_propagation": True,
}

SPEC = "always o1[t] = i1[t]."

def verdict(r):
	assert r, f"no verdict: {r.report.errors}"
	return r.value

def test_every_setter_takes_a_value():
	for name in COUNT_SETTERS:
		setter = getattr(tau, name)
		getter = getattr(tau, "get_" + name[4:])
		assert setter(7) is None, name
		assert getter() == 7, name
		restore = COUNT_DEFAULTS.get(name, 0)
		setter(restore)
		assert getter() == restore, name
	for name, default in FLAG_SETTERS.items():
		getattr(tau, name)(not default)
		getattr(tau, name)(default)
	tau.set_gc_growth_factor(2.0)
	assert tau.get_gc_growth_factor() == 2.0
	tau.set_gc_growth_factor(1.5)
	tau.set_ltl_algorithm("B")
	assert tau.get_ltl_algorithm() == "B"
	tau.set_ltl_algorithm("")
	assert tau.get_ltl_algorithm() == "auto"
	assert not hasattr(tau, "set_ltl_parameters")
	assert tau.get_ltl_propositions() == "hybrid"
	assert tau.set_ltl_propositions("atoms")
	assert tau.get_ltl_propositions() == "atoms"
	assert not tau.set_ltl_propositions("terms")
	assert tau.get_ltl_propositions() == "atoms"
	assert tau.set_ltl_propositions("subformulas")
	assert tau.get_option("ltl-propositions").value == "subformulas"
	assert tau.set_ltl_propositions("hybrid")
	assert verdict(tau.sat(SPEC)) is True

# tref-budget and tref-budget-soft are gone: the tree store counts under the
# memory limit. No setter or getter, no option of the names, and a call
# answers whatever the size of the store.
def test_tref_budget_is_gone():
	assert tau.tref_count() > 0
	for name in ("set_tref_budget", "get_tref_budget",
			"set_tref_budget_soft_percent", "get_tref_budget_soft_percent"):
		assert not hasattr(tau, name), name
	for option in ("tref-budget", "tref-budget-soft"):
		refused = tau.set_option(option, "1")
		assert not refused and refused.report.has_error, repr(refused)
		assert not tau.get_option(option)
		assert option not in tau.option_names()
	assert verdict(tau.sat(SPEC)) is True

# Two 128-bit outputs below 2^64 whose product is the prime 2^127 - 1: no
# solver refutes this in a reasonable time, and the search grows by many
# megabytes a second, so a call past 16 MB answers that limit. The next
# call, under the same limit, answers as before. Streams of their own: the
# type of a stream holds for every later call of the process, and SPEC's o1
# is a tau stream.
_W = "bv[128]"
_HALF = "{18446744073709551616}:" + _W
FACTORS = (f"always (o5[t]:{_W} * o6[t]:{_W} = "
	f"{{170141183460469231731687303715884105727}}:{_W}"
	f" && o5[t]:{_W} > {{1}}:{_W} && o6[t]:{_W} > {{1}}:{_W}"
	f" && o5[t]:{_W} < {_HALF} && o6[t]:{_W} < {_HALF}).")

# A time limit too, so that a search that grew less than thought fails the
# test at once instead of running on. The library on Windows starts no
# process of its own for a question, and cvc5 in the process stops at no
# limit: the test is for the platforms that fork.
def test_memory_limit_is_answered():
	if sys.platform == "win32" or not HAS_BV:
		return
	tau.set_memory_limit(16)
	tau.set_time_limit(30)
	try:
		r = tau.sat(FACTORS)
		after = tau.sat(SPEC)
	finally:
		tau.set_memory_limit(0)
		tau.set_time_limit(0)
	assert not r, f"a verdict: {r.value!r}"
	assert any("memory limit reached" in e for e in r.report.errors), \
		r.report.errors
	assert not any("UNKNOWN" in e for e in r.report.errors), \
		r.report.errors
	assert verdict(after) is True

# The options the two limits replace are gone, as unknown options.
def test_removed_options_are_unknown():
	for name in ("ltl-timeout", "ltl-closed-regions-timeout",
			"ltl-data-game-max-nodes", "ltl-data-game-max-memo",
			"ltl-data-game-max-combinations", "ltl-data-fixpoint-rounds"):
		assert not tau.get_option(name), name
		assert not tau.set_option(name, "1"), name
		assert not hasattr(tau, "set_" + name.replace("-", "_")), name
	assert not hasattr(tau, "set_ltl_timeout_sec")
	assert verdict(tau.get_option("time-limit")) == "0"
	assert verdict(tau.get_option("memory-limit")) == "0"

# Options that capped a result without being a time or memory limit are
# gone: the size of the values the solver builds, the revision
# alternatives a run keeps, and the states of an ltlsynt strategy.
def test_result_caps_are_unknown():
	for name in ("max-constant-size", "max-revision-alts",
			"ltl-hoa-max-states"):
		assert not tau.get_option(name), name
		assert not tau.set_option(name, "1"), name
		assert not hasattr(tau, "set_" + name.replace("-", "_")), name
		assert not hasattr(tau, "get_" + name.replace("-", "_")), name

def test_nlang_text_options(names):
	if "nlang-model" not in names:
		return
	assert verdict(tau.set_option("nlang-model", "my-model-1")) \
		== "my-model-1"
	assert verdict(tau.get_option("nlang-model")) == "my-model-1"
	assert verdict(tau.set_option("nlang-endpoint",
		"http://localhost:8080/v1")) == "http://localhost:8080/v1"
	assert verdict(tau.set_option("nlang-provider", "anthropic")) \
		== "anthropic"
	refused = tau.set_option("nlang-provider", "nobody")
	assert not refused and refused.report.has_error, repr(refused)
	assert verdict(tau.get_option("nlang-provider")) == "anthropic"
	# the key is never read back
	assert verdict(tau.set_option("nlang-api-key", "sk-secret")) == "set"
	assert verdict(tau.get_option("nlang-api-key")) == "set"
	assert not tau.set_option("nlang-max-tokens", "x")
	assert verdict(tau.set_option("nlang-max-tokens", "512")) == "512"
	for name in ("nlang-model", "nlang-endpoint", "nlang-provider",
			"nlang-api-key"):
		assert tau.set_option(name, "")

def test_options():
	names = tau.option_names()
	assert "time-limit" in names, names
	for name in names:
		t = tau.get_option(name)
		assert isinstance(verdict(t), str), f"{name}: {t!r}"
	unknown = tau.set_option("nope-nothing", "x")
	assert not unknown and unknown.report.has_error, repr(unknown)
	assert not tau.get_option("nope-nothing")
	test_nlang_text_options(names)
	if "bv-definitional-elimination" not in names:
		return
	assert verdict(tau.set_option("bv-definitional-elimination", "off")) \
		== "false"
	assert verdict(tau.set_option("bv-definitional-elimination", "on")) \
		== "true"
	saved = verdict(tau.get_option("bv-defelim-max-atoms"))
	assert verdict(tau.set_option("bv-defelim-max-atoms", "5")) == "5"
	assert verdict(tau.set_option("bv-defelim-max-atoms", saved)) == saved

# ltl-guard-max-cubes is gone (a HOA label is read into all its cubes): no
# setter or getter, and no option of the name.
def test_ltl_guard_max_cubes_is_gone():
	for name in ("set_ltl_guard_max_cubes", "get_ltl_guard_max_cubes"):
		assert not hasattr(tau, name), name
	refused = tau.set_option("ltl-guard-max-cubes", "3")
	assert not refused and refused.report.has_error, repr(refused)
	assert not tau.get_option("ltl-guard-max-cubes")
	assert "ltl-guard-max-cubes" not in tau.option_names()

# ltl-qe-max-vars is gone: no setter or getter, and no option of the name.
def test_ltl_qe_max_vars_is_gone():
	for name in ("set_ltl_qe_max_vars", "get_ltl_qe_max_vars"):
		assert not hasattr(tau, name), name
	refused = tau.set_option("ltl-qe-max-vars", "3")
	assert not refused and refused.report.has_error, repr(refused)
	assert not tau.get_option("ltl-qe-max-vars")
	assert "ltl-qe-max-vars" not in tau.option_names()

def main():
	test_every_setter_takes_a_value()
	test_tref_budget_is_gone()
	test_memory_limit_is_answered()
	test_removed_options_are_unknown()
	test_options()
	test_ltl_guard_max_cubes_is_gone()
	test_ltl_qe_max_vars_is_gone()
	print("Test passed!")

if __name__ == "__main__":
	main()
