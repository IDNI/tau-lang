#!/usr/bin/env node

// Runtime budgets, engine switches and BA-declared options of the wasm
// library: every setter the module binds takes a value and leaves later
// verdicts intact, the budgets with a cheap observable effect show it, and
// the options an algebra declares about itself read back what was set.
// The names are the names of the api setters.
//
// Every count setter has a getter that reads back the value in force, and a
// budget is also observed through what it changes: the tree-node budget
// refuses a call, and the constant size budget stops a run. The constant size
// budget's workload is the one of
// test_repl-run_cmd-value_past_constant_size_budget.
//
// Needs no native binary. Without TAU_WASM_JS it loads the tau.js of the
// package it is copied into (<package>/tests), as `npm test` runs it.

const path = require('path');

const WASM_JS = process.env.TAU_WASM_JS
	|| path.join(__dirname, '..', 'tau.js');

let failed = false;
let checked = 0;

function check(cond, label) {
	checked++;
	if (cond) { console.log('OK   ' + label); }
	else { console.error('FAIL ' + label); failed = true; }
}

// The count setters and the value each is restored to afterwards: the
// shipped default, or 0 (unlimited / off) where that is the default.
const COUNT_SETTERS = {
	set_time_limit: 0, set_memory_limit: 0,
	set_block_max_splits: 0, set_block_max_rounds: 0, set_cqe_max_clauses: 0,
	set_lgrs_max_vars: 8, set_block_squeeze_cap: 0, set_max_def_passes: 0,
	set_max_enum_steps: 0, set_max_probe_steps: 10000,
	set_max_rewrite_rounds: 0,
	set_max_simplify_rounds: 0, set_gc_min_size: 256, set_tref_budget: 0,
	set_tref_budget_soft_percent: 75, set_spec_size_warn: 0,
	set_max_revision_alts: 0, set_revision_history_steps: 32,
	set_max_consistency_subsets: 4096,
	set_cache_bound: 4096, set_max_cover_products: 256,
	set_max_constant_size: 0,
	set_ltl_max_refinement_rounds: 64, set_bf_dependence_max_nodes: 65536,
	set_log_max_nodes: 10000,
	set_ba_decision_pins: 4096,
};

// The flag setters and their default.
const FLAG_SETTERS = {
	set_preprocessing: true, set_ba_component_factoring: true,
	set_pwr_semantic_fallback: false, set_step_definitional_propagation: true,
};

// The api setters of the ltlsynt route, and of the data game
// played on ltlsynt's game. This build has no process model, so ltlsynt
// never runs and these are not bound.
const NOT_BOUND = [
	'set_ltl_algorithm', 'set_ltl_hoa_max_states',
	'set_ltl_ctl_star_tableau_max_states',
	'set_ltl_self_check_steps', 'set_ltl_strategy_max_states',
	'set_ltl_fixed_step_split_max_bits', 'set_ltl_max_game_aps',
	'set_ltl_compositional', 'set_ltl_minimize_strategy',
	'set_ltl_verify_strategy',
	'set_ltl_window_max_paths',
	'set_ltl_max_observations', 'set_ltl_mealy_max_states',
	'set_ltl_mealy_max_edges',
	'set_compile_max_table_edges', 'set_compile_build_timeout',
];

function verdictsIntact(tau, label) {
	check(tau.sat('x = 0') === true && tau.sat('x = 0 && x = 1') === false,
		`sat still correct after ${label}`);
}

function runEverySetter(tau) {
	for (const [name, restore] of Object.entries(COUNT_SETTERS)) {
		const getter = 'get' + name.slice(3);
		check(typeof tau[name] === 'function', `${name} is bound`);
		check(typeof tau[getter] === 'function', `${getter} is bound`);
		check(tau[name](7) === undefined, `${name}(7) accepted`);
		check(tau[getter]() === 7, `${getter}() reads 7`);
		tau[name](restore);
		check(tau[getter]() === restore, `${getter}() reads ${restore} again`);
	}
	verdictsIntact(tau, 'every count setter');
	for (const [name, dflt] of Object.entries(FLAG_SETTERS)) {
		const getter = 'get' + name.slice(3);
		check(typeof tau[name] === 'function', `${name} is bound`);
		check(typeof tau[getter] === 'function', `${getter} is bound`);
		tau[name](!dflt);
		check(tau[getter]() === !dflt, `${getter}() reads ${!dflt}`);
		check(tau.sat('x = 0') === true, `sat("x = 0") with ${name}(${!dflt})`);
		tau[name](dflt);
		check(tau[getter]() === dflt, `${getter}() reads ${dflt} again`);
	}
	// The output switches read back what their setter sets.
	for (const name of ['charvar', 'indenting', 'highlighting', 'print_types',
			'colors']) {
		const set = tau['set_' + name], get = tau['get_' + name];
		check(typeof set === 'function' && typeof get === 'function',
			`set_${name} and get_${name} are bound`);
		const saved = get();
		set(!saved);
		check(get() === !saved, `get_${name}() reads ${!saved}`);
		set(saved);
		check(get() === saved, `get_${name}() reads ${saved} again`);
	}
	tau.set_gc_growth_factor(2.0);
	check(tau.get_gc_growth_factor() === 2.0, 'get_gc_growth_factor() reads 2');
	tau.set_gc_growth_factor(1.5);
	verdictsIntact(tau, 'every flag setter and set_gc_growth_factor');
	for (const name of NOT_BOUND) {
		check(tau[name] === undefined, `${name} is not bound (no ltlsynt)`);
		check(tau['get' + name.slice(3)] === undefined,
			`get${name.slice(3)} is not bound (no ltlsynt)`);
	}
	// ltl-guard-max-cubes is gone (a HOA label is read into all its cubes):
	// no setter or getter, and no option of the name.
	check(tau.set_ltl_guard_max_cubes === undefined
		&& tau.get_ltl_guard_max_cubes === undefined,
		'set_ltl_guard_max_cubes and get_ltl_guard_max_cubes are not bound');
	check(!tau.option_names().includes('ltl-guard-max-cubes')
		&& tau.set_option('ltl-guard-max-cubes', '3') === null
		&& tau.get_option('ltl-guard-max-cubes') === null,
		'ltl-guard-max-cubes is no option');
	// ltl-qe-max-vars is gone: no setter or getter, and no option of the name.
	check(tau.set_ltl_qe_max_vars === undefined
		&& tau.get_ltl_qe_max_vars === undefined,
		'set_ltl_qe_max_vars and get_ltl_qe_max_vars are not bound');
	check(!tau.option_names().includes('ltl-qe-max-vars')
		&& tau.set_option('ltl-qe-max-vars', '3') === null
		&& tau.get_option('ltl-qe-max-vars') === null,
		'ltl-qe-max-vars is no option');
	// ltl-data-fixpoint-rounds is gone: a data fixpoint has no round cap.
	check(!tau.option_names().includes('ltl-data-fixpoint-rounds')
		&& tau.set_option('ltl-data-fixpoint-rounds', '3') === null
		&& tau.get_option('ltl-data-fixpoint-rounds') === null,
		'ltl-data-fixpoint-rounds is no option');
}

function runTrefBudget(tau) {
	const live = tau.tref_count();
	check(typeof live === 'number' && live > 0, `tref_count() -> ${live}`);
	tau.set_tref_budget(1);
	const refused = tau.sat('x = 0');
	const why = tau.get_last_error();
	const noInterpreter = tau.interpreter_create('o[t] = i[t].');
	tau.set_tref_budget(0);
	check(refused === null && why.includes('memory budget exhausted'),
		`set_tref_budget(1) refuses sat: ${JSON.stringify(why)}`);
	check(noInterpreter === 0, 'set_tref_budget(1) refuses interpreter_create');
	check(tau.sat('x = 0') === true, 'set_tref_budget(0) lifts the refusal');
}

// set_colors decides whether a diagnostic carries ANSI escapes.
function runColors(tau) {
	const refusal = (colors) => {
		tau.set_colors(colors);
		tau.set_tref_budget(1);
		tau.sat('x = 0');
		const why = tau.get_last_error();
		tau.set_tref_budget(0);
		return why;
	};
	const plain = refusal(false);
	const colored = refusal(true);
	check(plain.includes('memory budget exhausted') && !plain.includes('\u001b'),
		'set_colors(false) leaves the diagnostic plain: '
			+ JSON.stringify(plain));
	check(colored.includes('\u001b'),
		'set_colors(true) colors the diagnostic');
}

// The severity takes the words of the CLI's -S, and refuses any other word
// instead of reading it as another level.
function runSeverity(tau) {
	for (const word of ['trace', 'debug', 'info', 'warning', 'error']) {
		check(tau.set_severity(word) === true, `set_severity('${word}')`);
		check(tau.get_severity() === word, `get_severity() reads '${word}'`);
	}
	check(tau.set_severity('loud') === false
		&& tau.get_last_error().includes('loud'),
		"set_severity('loud') is refused, naming the word");
	tau.set_severity('info');
}

function runFixpointSteps(tau) {
	const spec = 'always o1[t] = o1[t-2]';
	// The fixpoint search has no step cap of its own: no option names one,
	// and the search decides the specification.
	const names = tau.option_names();
	check(!names.includes('max-fixpoint-steps')
		&& !names.includes('max-flag-search-steps'),
		'option_names() names no temporal step cap');
	check(tau.sat(spec) === true, `sat decides ${JSON.stringify(spec)}`);
}

// Steps the run whose values grow with every step until a step fails;
// returns that step's diagnostic, or null when every step ran.
function growingRun(tau, steps) {
	const h = tau.interpreter_create('always (o1[t] != o1[t-1] && '
		+ 'o1[t] != 0 && o1[t] != 1 && o1[t] != i1[t]).');
	if (h === 0) return 'interpreter_create: ' + tau.get_last_error();
	try {
		for (let k = 0; k < steps; k++)
			if (tau.interpreter_step(h, { i1: '<:a> = 0' }) === null)
				return tau.get_last_error();
		return null;
	} finally { tau.interpreter_free(h); }
}

function runMaxConstantSize(tau) {
	check(tau.get_max_constant_size() === 0,
		`get_max_constant_size() -> ${tau.get_max_constant_size()} `
			+ '(default 0, unlimited)');
	tau.set_max_constant_size(300);
	check(tau.get_max_constant_size() === 300,
		'get_max_constant_size() reads 300 after set_max_constant_size(300)');
	tau.set_max_constant_size(0);
	check(tau.get_max_constant_size() === 0,
		'get_max_constant_size() reads 0 (unlimited) after '
			+ 'set_max_constant_size(0)');
	tau.set_max_constant_size(1);
	const capped = growingRun(tau, 3);
	tau.set_max_constant_size(0);
	check(capped !== null && capped.includes('constant size budget'),
		'set_max_constant_size(1) stops the growing run at the budget');
	check(growingRun(tau, 3) === null,
		'set_max_constant_size(0) runs three steps');
	check(tau.get_max_constant_size() === 0,
		'get_max_constant_size() restored');
}

function runOptions(tau) {
	const names = tau.option_names();
	check(Array.isArray(names) && names.includes('time-limit'),
		`option_names() -> ${JSON.stringify(names)}`);
	for (const name of names) {
		const t = tau.get_option(name);
		check(typeof t === 'string', `get_option(${name}) -> ${t}`);
		// the key reads back as set or unset, not as itself
		if (name === 'nlang-api-key') continue;
		check(tau.set_option(name, t) === t,
			`set_option(${name}, ${t}) keeps it`);
	}
	check(tau.set_option('nope-nothing', 'x') === null
		&& tau.get_last_error().length > 0,
		'set_option refuses an undeclared name');
	check(tau.get_option('nope-nothing') === null
		&& tau.get_last_error().length > 0,
		'get_option refuses an undeclared name');
	check(tau.set_option('time-limit', 'x') === null
		&& tau.get_last_error().length > 0,
		'set_option refuses a text that is no count');

	// 0 is a valid value of the cell budgets: it lifts the bound.
	for (const [count, v] of [['qlt-t3-cap', '5'], ['qlt-cells-budget', '0'],
		['qlt-cells-max-params', '3']]) {
		check(names.includes(count),
			`${count} is declared (qlt is in the pack)`);
		if (!names.includes(count)) continue;
		const saved = tau.get_option(count);
		check(tau.set_option(count, v) === v,
			`set_option(${count}, ${v}) -> ${v}`);
		check(tau.get_option(count) === v, `get_option(${count}) reads ${v}`);
		check(tau.set_option(count, saved) === saved,
			`set_option(${count}, ${saved}) restores it`);
		check(tau.get_option(count) === saved,
			`get_option(${count}) reads ${saved} again`);
	}
}

const tauModule = require(WASM_JS);
tauModule().then((tau) => {
	try {
		runEverySetter(tau);
		runTrefBudget(tau);
		runColors(tau);
		runSeverity(tau);
		runFixpointSteps(tau);
		runMaxConstantSize(tau);
		runOptions(tau);
	} catch (e) {
		console.error('EXCEPTION: ' + e.stack);
		failed = true;
	}

	console.log(`${checked} checks run.`);
	if (failed) {
		console.error('BUDGETS TEST FAILED');
		process.exit(1);
	}
	console.log('BUDGETS TEST PASSED');
}).catch((e) => {
	console.error('MODULE LOAD FAILED: ' + e.stack);
	process.exit(1);
});
