#!/usr/bin/env node

// Parity test for the D5 wasm embind surface: every query runs through
// both the wasm module and a native `tau` CLI built from this same source
// tree with the default pack, and the two results are diffed. The wasm
// default pack skips the algebras whose packages are nondistributable
// (bv and hsb: cvc5 links GMP) and nlang (curl has no wasm port), so the
// queries use only what both packs hold. Exits non-zero on any
// divergence, so it can gate CI.
//
// tau.node.js is the quick load smoke test; this is the deeper one, added
// after a bug (sat() returning false for every well-formed formula, valid()
// able to abort) survived because nothing exercised the string API against
// known-good ground truth.
//
// The native binary path comes from TAU_NATIVE_BIN, defaulting to
// build/release/tau (see native.js). It must exist and run --
// silently skipping it would recreate the exact blind spot this test
// exists to close.
//
// Query material is drawn from tests/api/test_api-string_api.cpp and the
// tests/repl/commands/*.cmake suites, restricted to formulas that name no
// BA outside sbf,tau (matching tests/repl/tau_repl_pack.cmake's own gating)
// so results are meaningful against this pack.
//
// Normalizations applied (formatting only -- see each helper in native.js):
//  - ANSI color codes and the debug build's parse-tree/context dump are
//    stripped; only the REPL's final "%N: <result>" history line is read.
//  - sat/unsat/valid/realizable/unrealizable: native prints "T"/"F",
//    the wasm binding returns a JS boolean.
//  - to_str/get_spec: compared against the native "whatis" command, not bare
//    REPL evaluation -- whatis parses through the same
//    get_spec_or_term/get_formula_or_term path (full spec grammar first,
//    IO streams type-resolved) that the string API uses, where bare REPL
//    evaluation does neither. get_spec's trailing '.' (full spec grammar)
//    is stripped for comparison since whatis's history line does not carry
//    one. get_spec_or_term simplifies by default, so only inputs already
//    in their simplified/canonical form are used here: an input like
//    "x = 0 || x = 0" would legitimately print differently (a real
//    simplification, not a formatting quirk) and is exercised instead
//    under normalize, whose own native command applies the same pass.
//  - solve: native's "solution: { x := VALUE }" block is parsed into
//    { x: VALUE }. VALUE matches api<node>::solve(string)'s output verbatim
//    -- both give the declared type's own literal (tau's "F"/"T"), from
//    serialize_solution (api.tmpl.string.h) reusing the same find_ba_type /
//    serialize_constant core helpers as the REPL's solution printer
//    (print_solver_cmd_solution, repl_evaluator.tmpl.h). The one difference
//    left is presentational: the REPL additionally wraps the atomic
//    true/false constant as "{ F }:tau"/"{ T }:tau" for console display, a
//    decoration the API's map has no type-name slot for, so native.js's
//    stripAtomicWrap strips only that wrapper -- it never touches the
//    literal spelling, so a regression back to the generic "0"/"1" would
//    still fail here.
//  - malformed input: only unambiguous syntax errors (e.g. an unbalanced
//    paren) are cross-checked against native. A truncated-but-parseable
//    fragment like "o[t] =" is NOT, because the interactive REPL's
//    multi-line continuation reads more input and can complete it into a
//    valid formula -- a difference in how the two interfaces frame "one
//    query", not in what either computes. The empty string is likewise
//    not comparable via a single -e/echo invocation. Both are still
//    checked against the wasm module's own contract (null/false/true).
//  - interpreter: native ground truth comes from the REPL's
//    "run N steps" command against an explicit input file, reading the
//    resulting "o[K] := VALUE" lines -- a different code path than
//    interpreter_create/Step, but the same interpreter semantics.

const os = require('os');
const path = require('path');
const native = require('./native');

const WASM_JS = process.env.TAU_WASM_JS
	|| path.join(__dirname, '..', '..', '..', 'build', 'release-wasm', 'tau.js');
const SCRATCH_DIR = process.env.TAU_PARITY_SCRATCH_DIR || os.tmpdir();

let failed = false;
let checked = 0;

function check(cond, label) {
	checked++;
	if (cond) { console.log('OK   ' + label); }
	else { console.error('FAIL ' + label); failed = true; }
}

function diverges(label, wasmVal, nativeVal) {
	check(wasmVal === nativeVal, `${label}: wasm=${JSON.stringify(wasmVal)} `
		+ `native=${JSON.stringify(nativeVal)}`);
}

// A fresh split variable's numeric suffix comes from a process-lifetime
// counter (get_new_uninterpreted_constant, splitter.tmpl.h): the wasm
// module is one long-lived instance across this whole run, while each
// native query is its own subprocess, so the two counters never line up.
// Compare structure, not that arbitrary spelling.
function normalizeSplitVars(s) {
	return s === null ? null : s.replace(/\bsplit\d+\b/g, 'split');
}

function diffSolve(label, wasmSol, nativeSol) {
	const same = normalizeSplitVars(JSON.stringify(wasmSol))
		=== normalizeSplitVars(JSON.stringify(nativeSol));
	check(same, `${label}: wasm=${JSON.stringify(wasmSol)} `
		+ `native=${JSON.stringify(nativeSol)}`);
}

// wasm get_spec()/to_str() append the full-spec grammar's trailing '.',
// with indenting on, a newline ahead of it; whatis's history line carries
// neither, native.lastResult already having trimmed its trailing
// whitespace.
function stripTrailingPeriod(s) {
	return s === null ? null : s.replace(/\.$/, '').replace(/\s+$/, '');
}

// -- sat / unsat / valid --------------------------------------------------
// [formula, expected sat, expected unsat, expected valid] (null = not
// asserted for that predicate here, still cross-checked where present). The
// variables are bound by closed().

const BOOL_CASES = [
	['T', true, false, true],
	['F', false, true, false],
	['X = 0', true, false, false],
	['X != 0', true, false, false],
	['X = 0 || Y = 0', true, false, null],
	['X = 0 && X != 0', false, true, null],
	['x=0 || !x=0', true, false, true],
	['T || F', null, null, true],
	['(x = 0) -> (y = 0)', null, null, false],
	['!((x = 0) -> (y = 0))', null, null, false],
	['(T -> x = 0) <-> (x = 0)', null, null, true],
	['((x = 0) -> F) <-> (!(x = 0))', null, null, true],
	['(x < y) <-> ((x & y\') = 0 && x != y)', null, null, true],
	['(x <= y) <-> ((x & y\') = 0)', null, null, true],
	['(G (o1[t] != 0)) && (G (o2[t] != 0))', true, false, null],
	['(G (o1[t] = 0)) && (G (o1[t] = 1))', false, true, null],
	['! ((G (o1[t] = 0)) && (G (o1[t] = 1)))', true, false, null],
	['(G (o1[t] = 0)) ^^ (G (o1[t] = 1))', true, false, null],
];

// A null expectation leaves the verdict open, not the answer: two sides
// that both fail agree without deciding anything.
function checkVerdict(predicate, formula, wasmVal, nativeVal, expected) {
	const label = `${predicate}(${JSON.stringify(formula)})`;
	diverges(label, wasmVal, nativeVal);
	if (expected !== null) check(wasmVal === expected,
		`${label} === ${expected} (expected)`);
	else check(wasmVal !== null || nativeVal !== null,
		`${label} answered on one side at least`);
}

// The formula with its variables x, y, X, Y bound: a decision takes no free
// variable, so valid asks for all of their values and sat and unsat for some.
function closed(predicate, formula) {
	const names = ['x', 'y', 'X', 'Y'].filter(
		(n) => new RegExp(`(^|[^A-Za-z0-9_])${n}([^A-Za-z0-9_]|$)`).test(formula));
	return names.length === 0 ? formula
		: `${predicate === 'valid' ? 'all' : 'ex'} ${names.join(', ')} (${formula})`;
}

function runBoolCases(tau) {
	for (const [formula, expSat, expUnsat, expValid] of BOOL_CASES)
		for (const [predicate, expected] of [['sat', expSat],
			['unsat', expUnsat], ['valid', expValid]])
		{
			const f = closed(predicate, formula);
			checkVerdict(predicate, f, tau[predicate](f),
				native.nativeBool(predicate, f), expected);
		}
}

// -- normalize_formula -------------------------------------------------------
// [formula, expected normalized text]

const NORMALIZE_CASES = [
	["X & X' = 0", 'T'],
	['x = 0 || x = 0', 'x = 0'],
	['F -> x = 0', 'T'],
	['(x = 0) -> T', 'T'],
	['(x = 0) -> (x = 0)', 'T'],
	['(x = 0) <-> !(x = 0)', 'F'],
	['x < x', 'F'],
	['x <= x', 'T'],
	['ex x x=0', 'T'],
	['ex x,y xy=0', 'T'],
	['all x x!=0', 'F'],
	['all x ex y x=y', 'T'],
];

function runNormalizeCases(tau) {
	for (const [formula, expected] of NORMALIZE_CASES) {
		const wasmNorm = tau.normalize_formula(formula);
		const nativeNorm = native.nativeNormalize(formula);
		diverges(`normalize_formula(${JSON.stringify(formula)})`,
			wasmNorm, nativeNorm);
		check(wasmNorm === expected,
			`normalize_formula(${JSON.stringify(formula)}) === `
			+ `${JSON.stringify(expected)} (expected)`);
	}
}

// -- to_str / get_spec (via whatis) -------------------------------------------
// Bare formulas/terms already in canonical form (see file header).

const TOSTR_CASES = [
	'x = 0',
	"x & y' = 1",
	'(G (o1[t] != 0)) && (G (o2[t] != 0))',
];

const GETSPEC_CASES = [
	'o[t] = i[t].',
	'o[t] = i[t] && o[t-1] = i[t-1].',
];

function runToStrCases(tau) {
	for (const expr of TOSTR_CASES) {
		const wasmStr = stripTrailingPeriod(tau.to_str(expr));
		const nativeStr = native.nativeWhatis(expr);
		diverges(`to_str(${JSON.stringify(expr)})`, wasmStr, nativeStr);
	}
}

function runGetSpecCases(tau) {
	for (const spec of GETSPEC_CASES) {
		const wasmSpec = stripTrailingPeriod(tau.get_spec(spec));
		const nativeSpec = native.nativeWhatis(spec);
		diverges(`get_spec(${JSON.stringify(spec)})`, wasmSpec, nativeSpec);
	}
}

// -- solve --------------------------------------------------------------

const SOLVE_CASES = [
	['x = 0', 'general'],
	['x != 0', 'maximum'],
	['x != 0', 'minimum'],
	['x != 0 && x != 1', 'general'],
	['x = 0 && x != 0', 'general'],
];

function runSolveCases(tau) {
	for (const [formula, mode] of SOLVE_CASES) {
		const wasmSol = tau.solve(formula, mode);
		const nativeSol = native.nativeSolve(formula, mode);
		diffSolve(`solve(${JSON.stringify(formula)}, ${mode})`,
			wasmSol, nativeSol);
	}
}

// -- settings: set_indenting is the one setting with an observable, directly
// comparable textual effect (native's -I flag); the rest are exercised for
// crash-safety and to confirm they don't corrupt later results.

function runSettingsCases(tau) {
	const expr = '(G (o1[t] != 0)) && (G (o2[t] != 0))';
	tau.set_indenting(true);
	const wasmIndented = stripTrailingPeriod(tau.to_str(expr));
	tau.set_indenting(false);
	const nativeText = native.lastResult(native.runRepl(`whatis ${expr}`, ['-I']));
	diverges('set_indenting(true) -> to_str', wasmIndented, nativeText);

	tau.set_charvar(true);
	tau.set_preprocessing(true);
	tau.set_highlighting(false);
	tau.set_severity('error');
	check(tau.sat('ex x x = 0') === true,
		'sat still correct after touching every setting');
}

// -- malformed input ------------------------------------------------------

function runMalformedCases(tau) {
	const badSyntax = 'x ) ( invalid !!!';
	check(tau.get_spec(badSyntax) === null, 'get_spec rejects bad syntax');
	check(tau.to_str(badSyntax) === null, 'to_str rejects bad syntax');
	check(tau.normalize_formula(badSyntax) === null,
		'normalize_formula rejects bad syntax');
	// Unparseable input yields no verdict: null, as the native REPL gives
	// no T or F (nativeBool below).
	check(tau.sat(badSyntax) === null, 'sat rejects bad syntax');
	check(tau.unsat(badSyntax) === null, 'unsat rejects bad syntax');
	check(tau.valid(badSyntax) === null, 'valid rejects bad syntax');
	check(tau.solve(badSyntax, 'general') === null,
		'solve rejects bad syntax');
	// A mode word that is none of the three is refused, not read as general.
	for (const word of ['maximun', 'max', '']) {
		check(tau.solve('x != 0', word) === null
			&& tau.get_last_error() !== '',
			`solve rejects the mode word ${JSON.stringify(word)}`);
	}
	// Control: the three words keep their answers.
	for (const word of ['general', 'maximum', 'minimum']) {
		check(tau.solve('x = 0', word) !== null,
			`solve still answers in mode ${word}`);
	}
	const nativeRejected = native.nativeBool('sat', badSyntax);
	check(nativeRejected === null, 'native also rejects bad syntax '
		+ `(sat returned ${JSON.stringify(nativeRejected)})`);

	// Not cross-checked against native -- see file header.
	check(tau.get_spec('') === null, 'get_spec rejects empty input');
	check(tau.sat('') === null, 'sat rejects empty input');
}

// -- interpreter ------------------------------------------------------------

function runInterpreterCases(tau) {
	const spec = 'always o[t] = i[t].';
	const inputValues = ['F', 'T', 'F'];

	const handle = tau.interpreter_create(spec);
	check(handle > 0, `interpreter_create(${JSON.stringify(spec)})`);
	const wasmOutputs = [];
	for (const v of inputValues) {
		const inputVars = tau.interpreter_input_vars(handle);
		const inputs = {};
		for (const name of inputVars) inputs[name] = `${v}.`;
		const out = tau.interpreter_step(handle, inputs);
		check(out !== null, `interpreter_step produced output for input ${v}`);
		wasmOutputs.push(out.outputs.o);
	}
	tau.interpreter_free(handle);

	// A freed handle answers null and says why.
	check(tau.interpreter_step(handle, {}) === null
		&& tau.get_last_error() !== '',
		'interpreter_step on a freed handle sets the last error');
	check(tau.interpreter_input_vars(handle) === null
		&& tau.get_last_error() !== '',
		'interpreter_input_vars on a freed handle sets the last error');

	// A stream named state stays apart from the step count.
	const named = tau.interpreter_create(
		'state : tau := out console. always state[t] = i[t].');
	check(named > 0, 'interpreter_create with an output named state');
	const namedOut = tau.interpreter_step(named, { i: 'T.' });
	check(namedOut !== null && namedOut.outputs.state === 'T'
		&& namedOut.state === 1, 'an output named state keeps its value');

	// reset releases every machine: a handle answers null and says why.
	check(tau.reset() > 0, 'reset frees nodes');
	check(tau.interpreter_step(named, { i: 'T.' }) === null
		&& tau.get_last_error() !== '',
		'interpreter_step after reset sets the last error');

	const nativeOutputs = native.nativeInterpreterRun(spec, inputValues, SCRATCH_DIR);
	check(JSON.stringify(wasmOutputs) === JSON.stringify(nativeOutputs),
		`interpreter step sequence: wasm=${JSON.stringify(wasmOutputs)} `
		+ `native=${JSON.stringify(nativeOutputs)}`);
	check(JSON.stringify(wasmOutputs) === JSON.stringify(['F', 'T', 'F']),
		'interpreter output sequence matches '
		+ `tests/api/test_api-string_api.cpp: ${JSON.stringify(wasmOutputs)}`);
}

// ---------------------------------------------------------------------------

native.checkNativeBinary();
console.log(`Using native binary: ${native.NATIVE_BIN}`);

const tauModule = require(WASM_JS);
tauModule().then((tau) => {
	try {
		runBoolCases(tau);
		runNormalizeCases(tau);
		runToStrCases(tau);
		runGetSpecCases(tau);
		runSolveCases(tau);
		runSettingsCases(tau);
		runMalformedCases(tau);
		runInterpreterCases(tau);
	} catch (e) {
		console.error('EXCEPTION: ' + e.stack);
		failed = true;
	}

	console.log(`${checked} checks run.`);
	if (failed) {
		console.error('PARITY TEST FAILED');
		process.exit(1);
	}
	console.log('PARITY TEST PASSED');
}).catch((e) => {
	console.error('MODULE LOAD FAILED: ' + e.stack);
	process.exit(1);
});
