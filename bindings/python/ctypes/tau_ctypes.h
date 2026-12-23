// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// C API for Python/ctypes bindings (Q40-API2).
// Exposes LTL(ABA) realizability checking and Mealy machine synthesis.

#ifndef TAU_LTL_C_API_H
#define TAU_LTL_C_API_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Any thread may call any entry point; the engine runs one call at a time.
// The last error and every string a call returns belong to the calling
// thread: a returned string stays valid until that thread's next call into
// this library, whatever other threads call meanwhile.
// An entry point that fails answers its error value (below) and leaves the
// reason in tau_lang_last_error(); one without a return value leaves the
// reason only. When the engine failed to initialize (a bad value of a TAU_*
// environment variable), every entry point but tau_lang_last_error() fails
// so, and does nothing.

// Return codes for tau_lang_decide.
#define TAU_LTL_REALIZABLE    0
#define TAU_LTL_UNREALIZABLE  1
#define TAU_LTL_PARSE_ERROR   2
#define TAU_LTL_INTERNAL_ERR  3

// Error codes for tau_lang_synthesize (negative = error).
#define TAU_LTL_SYNTH_UNREALIZABLE -1
#define TAU_LTL_SYNTH_PARSE_ERROR  -2
#define TAU_LTL_SYNTH_INTERNAL_ERR -3

// Decide realizability of an LTL(ABA) formula.
// The input string must be a complete tau specification ending with '.'.
// Returns one of the TAU_LTL_* constants above.
int tau_lang_decide(const char* formula);

// A short, human-readable hint for the failure of the calling thread's last
// call, empty after a success.
const char* tau_lang_last_error(void);

// ---------------------------------------------------------------------------
// Mealy machine synthesis and step-by-step execution
// ---------------------------------------------------------------------------

// Synthesize a Mealy machine from an LTL(ABA) formula.
// The formula must end with '.'.
// Returns an opaque handle (>0) on success, or a negative TAU_LTL_SYNTH_*
// error code on failure. Use tau_lang_last_error() for details.
int64_t tau_lang_synthesize(const char* formula);

// Advance the Mealy machine one step.
// input_json: JSON object with input variable assignments,
//   e.g. {"i1": "{1/2}:qlt"}.  Pass "{}" or NULL for no-input specs.
//   A name written twice is malformed input.
// Returns a JSON string with the output assignments and the step count,
//   e.g. {"outputs": {"o1": "{3/4}:qlt"}, "state": 1}.
// Returns NULL on error (check tau_lang_last_error()).
const char* tau_lang_mealy_step(int64_t handle, const char* input_json);

// Query the output variable names for a synthesized interpreter.
// Returns a JSON array of output variable names, e.g. ["o1", "o2"].
// This is static metadata (same for all states); it does NOT return
// state-dependent admissible values — use mealy_step() to test whether
// a particular input assignment produces a valid output.
// Returns NULL on error.
const char* tau_lang_mealy_output_vars(int64_t handle);

// Query the input variable names needed for the next step.
// Returns a JSON array of input variable names, e.g. ["i1"].
// Returns NULL on error.
const char* tau_lang_mealy_input_vars(int64_t handle);

// Query the current time step index.
// Returns the time_point (>=0), or -1 on error.
// Note: this is the step counter, not the internal automaton state node.
int64_t tau_lang_mealy_state(int64_t handle);

// Release resources for a synthesized machine.
void tau_lang_mealy_free(int64_t handle);

// Return the engine to a fresh state: release every synthesized machine
// (their handles become invalid), drop the definitions, empty the caches and
// free every tree node nothing holds. Returns the number of nodes freed, or
// -1 on error.
int64_t tau_lang_reset(void);

// ---------------------------------------------------------------------------
// Runtime limits
// ---------------------------------------------------------------------------

// A numeric runtime limit, named as the C++ api setter and getter without
// their set_/get_ prefix (time_limit, memory_limit, ...);
// tau_lang_limit_names() lists them. The value read back is the one in
// force: the one set, else the TAU_* environment variable of the option it
// sets (TAU_LTL_REFINEMENT_ROUNDS for ltl_max_refinement_rounds), else its
// default; 0 means unlimited where the setter reads it so.
// Returns 0, or -1 when no limit has that name.
int tau_lang_set_limit(const char* name, uint64_t value);
// Writes the value in force to *value and returns 0, or returns -1 when no
// limit has that name.
int tau_lang_get_limit(const char* name, uint64_t* value);
// JSON array of the limit names, or NULL on error.
const char* tau_lang_limit_names(void);

// The limits that are not a count. The getters answer NaN and NULL on error.
void tau_lang_set_gc_growth_factor(double factor);
double tau_lang_get_gc_growth_factor(void);
// "A", "B", "D" or "auto", in any case; "" and any other word read as "auto".
void tau_lang_set_ltl_algorithm(const char* algorithm);
const char* tau_lang_get_ltl_algorithm(void);

// ---------------------------------------------------------------------------
// Options
// ---------------------------------------------------------------------------

// Every option of the engine, core and of the algebras, by the name it has on
// the command line (time-limit, bv-bitblast-qf-max-nodes,
// ba-decision-pins); tau_lang_option_names() lists them. The value is the text
// the command line takes (a number, on/off, a word) and the text read back is
// the one in force: the one set, else the option's TAU_* environment
// variable, else its default.
// Sets option @p name from @p text and returns 0, or returns -1 with the
// reason in tau_lang_last_error() when no option has that name or the text is
// not a value of it; a refused text leaves the option as it was.
int tau_lang_set_option(const char* name, const char* text);
// The text option @p name reads, or NULL with the reason in
// tau_lang_last_error() when no option has that name.
const char* tau_lang_get_option(const char* name);
// JSON array of the option names, or NULL on error.
const char* tau_lang_option_names(void);

#ifdef __cplusplus
} // extern "C"
#endif

#endif // TAU_LTL_C_API_H
