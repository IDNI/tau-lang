// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file run_to_end.h
 * @brief The run of a specification file and of a generated program, with
 * what both print around it.
 */

#ifndef __IDNI__TAU__RUN_TO_END_H__
#define __IDNI__TAU__RUN_TO_END_H__

#include <functional>
#include <iostream>
#include <utility>

#include "api.h"
#include "tau_diagnostics.h"

namespace idni::tau_lang {

/// @brief A run and its report. The warnings of the setup print before the
/// first step and those of a step at the step. With `--benchmarks` the timings
/// of all of it, from the construction on, print at the end.
template <NodeType node>
struct run_to_end {
	explicit run_to_end(bool with_benchmarks) : benchmarks(with_benchmarks),
		root(rep.open_if(with_benchmarks, "run")) {}

	/// Runs the interpreter in @p made, with @p quit_on_idle until no input is
	/// left. Returns the exit code.
	int play(result<interpreter<node>> made, bool quit_on_idle) {
		if (!made.has_value()) {
			prepare_for_print(made.report());
			made.print_pending(std::cerr);
			rep.append(std::move(made).report());
			return finish(1);
		}
		auto& interp = made.value();
		const idni::diagnostics::sinks warnings{
			.error = {}, .warning = &std::cerr, .info = {} };
		made.report().print(warnings);
		rep.append(std::move(made).report());
		std::function<void(report&&)> step_report;
		if (benchmarks) step_report = [&](report&& step) {
			step.print_pending(warnings);
			rep.append(std::move(step));
		};
		auto ran = api<node>::run(interp, quit_on_idle, step_report);
		prepare_for_print(ran.report());
		if (!ran.has_value()) ran.print_pending(std::cerr);
		const bool ok = ran.has_value() && ran.value();
		rep.append(std::move(ran).report());
		if (ok && quit_on_idle) TAU_LOG_INFO
			<< "No more inputs provided. Terminating.";
		return finish(ok ? 0 : 1);
	}

	/// Prints the timings and gives @p code back.
	int finish(int code) {
		// print() rejects a report with open scopes
		root.close();
		if (!benchmarks) return code;
		// plain text: the global colors would corrupt a piped stream
		const bool was_enabled = idni::TC.enabled;
		idni::TC.disable();
		rep.print(std::cerr);
		idni::TC.set(was_enabled);
		return code;
	}

	const bool benchmarks;
	report rep;
private:
	report::scope_guard root;
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__RUN_TO_END_H__
