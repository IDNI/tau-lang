// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__INTERPRETER_TMPL_H__
#define __IDNI__TAU__INTERPRETER_TMPL_H__

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <limits>
#include <set>
#include <sstream>
#include <chrono>
#include <string>
#ifdef __linux__
#include <malloc.h>
#endif

#include "atomless_decode.h"
#include "ba_types.h"
#include "pointwise_revision.h"
#include "revision_rules.h"
#include "tau_bdd.h"
#include "utility/term.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "interpreter"

namespace idni::tau_lang {

// -----------------------------------------------------------------------------
// interpreter IO (read/write and rebuild_inputs/rebuild_outputs)
// -----------------------------------------------------------------------------

// The stream API addresses rows by size_t; a formula time point is int_t.
// A negative point (a lookback) has no stream row, so it is a caller bug.
inline size_t stream_pos(int_t t) {
	DBG(assert(t >= 0);)
	return static_cast<size_t>(t);
}

// `adt_tuple_reader`/`adt_tuple_writer` (io_context.h) take sole
// ownership of their physical stream through a `unique_ptr` constructor
// parameter, because they hold onto it for the whole group's lifetime and
// nothing else may reach the same object through a second handle. Two of
// rebuild_inputs'/rebuild_outputs' own physical-stream sources -- a
// caller-supplied remap (`ctx.input_remaps`/`output_remaps`, always
// `shared_ptr`-typed so a caller can keep its own handle to the object it
// registered) and `ctx.console_input_factory` (`shared_ptr`-typed for the
// same reason, and because e.g. the REPL's `repl_pending_input_stream` is
// found again later by scanning for the awaiting stream through that same
// shared_ptr) -- can only ever hand back a `shared_ptr`, never a
// `unique_ptr`: the returned object may be a `make_shared` allocation (whose
// storage cannot legally be released into a `delete`-based `unique_ptr`)
// and/or may still be referenced elsewhere. These adapters bridge the two:
// each is itself exclusively owned (handed to the reader/writer as a plain
// `unique_ptr`) and simply forwards every call to the `shared_ptr` instance
// it holds, so the underlying object's own sharing/lifetime semantics (e.g.
// `vector_input_stream::rebuild()` sharing its values/cursor across
// `rebuild_inputs` calls) are unaffected.
struct adt_shared_physical_input_stream : serialized_constant_input_stream {
	std::shared_ptr<serialized_constant_input_stream> inner;
	explicit adt_shared_physical_input_stream(
		std::shared_ptr<serialized_constant_input_stream> inner)
		: inner(std::move(inner)) {}
	std::shared_ptr<serialized_constant_input_stream> rebuild() override {
		return inner->rebuild();
	}
	std::optional<std::string> get() override { return inner->get(); }
	std::optional<std::string> get(size_t time_point) override {
		return inner->get(time_point);
	}
	void reject(size_t time_point) override { inner->reject(time_point); }
	bool asks_again() const override { return inner->asks_again(); }
};

struct adt_shared_physical_output_stream : serialized_constant_output_stream {
	std::shared_ptr<serialized_constant_output_stream> inner;
	explicit adt_shared_physical_output_stream(
		std::shared_ptr<serialized_constant_output_stream> inner)
		: inner(std::move(inner)) {}
	std::shared_ptr<serialized_constant_output_stream> rebuild() override {
		return inner->rebuild();
	}
	bool put(const std::string& value) override { return inner->put(value); }
	bool put(const std::string& value, size_t time_point) override {
		return inner->put(value, time_point);
	}
	bool prepare_deferred() override { return inner->prepare_deferred(); }
	bool commit_deferred() override { return inner->commit_deferred(); }
	void abandon_deferred() override { inner->abandon_deferred(); }
};

// The stream that the writer of a tuple writes, without the bridges above: kept
// from one plan to the next, it would get one more with each update.
inline std::shared_ptr<serialized_constant_output_stream> physical_output(
	std::shared_ptr<serialized_constant_output_stream> stream)
{
	while (auto shared = std::dynamic_pointer_cast<
		adt_shared_physical_output_stream>(stream)) stream = shared->inner;
	return stream;
}

/** @internal @copydoc physical_input @endinternal */
template <NodeType node>
std::shared_ptr<serialized_constant_input_stream> physical_input(
	std::shared_ptr<serialized_constant_input_stream> stream)
{
	while (stream) {
		if (auto member = std::dynamic_pointer_cast<
			adt_member_input_stream<node>>(stream))
				stream = member->reader->physical_stream();
		else if (auto shared = std::dynamic_pointer_cast<
			adt_shared_physical_input_stream>(stream))
				stream = shared->inner;
		else break;
	}
	return stream;
}

/** @internal @copydoc find_repl_pending_input @endinternal */
template <NodeType node>
std::shared_ptr<repl_pending_input_stream> find_repl_pending_input(
	const std::shared_ptr<serialized_constant_input_stream>& stream)
{
	return std::dynamic_pointer_cast<repl_pending_input_stream>(
		physical_input<node>(stream));
}

/** @internal @copydoc find_file_input @endinternal */
template <NodeType node>
std::shared_ptr<file_input_stream> find_file_input(
	const std::shared_ptr<serialized_constant_input_stream>& stream)
{
	return std::dynamic_pointer_cast<file_input_stream>(
		physical_input<node>(stream));
}

template <NodeType node>
tref block_reading_constant(tref fm,
	const std::vector<std::string>* names = nullptr);
template <NodeType node>
tref constant_through_a_definition(tref as_written, tref value,
	const std::vector<std::string>& run_names);
template <NodeType node>
trefs constants_deep(tref fm);
template <NodeType node>
static std::pair<std::string, size_t> uconst_name_and_type(tref n);

// The constants of @p text, an input as written or an update, that the run
// does not hold (not in @p held), when a `{ }` block of @p text reads one of
// them; empty otherwise. With @p finite_only, empty also where one of them has a
// type of infinitely many values.
template <NodeType node>
std::vector<std::string> constants_not_held(tref text,
	const std::vector<std::string>& held, bool finite_only = false)
{
	std::vector<std::string> unheld;
	if (!text) return unheld;
	for (tref c : constants_deep<node>(text)) {
		const auto [name, type] = uconst_name_and_type<node>(c);
		if (name.empty()
			|| std::ranges::find(held, name) != held.end()) continue;
		const size_t width = pack_modular_width<node>(type);
		if (finite_only && !is_bool_type<node>(type) && (width == 0
			|| width >= std::numeric_limits<size_t>::digits)) return {};
		if (std::ranges::find(unheld, name) == unheld.end())
			unheld.push_back(name);
	}
	if (unheld.empty() || !block_reading_constant<node>(text, &unheld))
		return {};
	return unheld;
}

// constants_not_held where each of them has a type of finitely many values
// (bool, a bitvector of fewer than 64 bits: the values tau_zero_condition
// reads one by one). An update read from such an input chooses the constants
// with the conditions its blocks place on them (plan_update).
template <NodeType node>
std::vector<std::string> constants_read_by_condition(tref text,
	const std::vector<std::string>& held)
{
	return constants_not_held<node>(text, held, true);
}

// The tau-typed input @p line as the user wrote it: its specification
// (local definitions and main formula) with no construction hook run.
// Parsed as an input it is folded, and what the folding decided is gone.
// nullptr when the stream is not tau-typed, when the line has no `<` (it
// names no uninterpreted constant, so nobody asks), or does not parse.
template <NodeType node>
static tref input_text_as_written(const std::string& line, size_t type,
	bool names_no_constant = false)
{
	if constexpr (pack_has_tau_ba_v<node>) {
		if (!is_tau_type<node>(type) || (!names_no_constant
			&& line.find('<') == std::string::npos)) return nullptr;
		// `{ v }:tau` is the value v
		auto braced = split_braced_constant(line);
		tau_spec<node> written;
		written.keep_as_written();
		if (!written.parse(braced ? braced->first : line)) return nullptr;
		auto w = written.get();
		return w.has_value() ? w.value() : nullptr;
	}
	return nullptr;
}

// The uninterpreted constant that @p value is when it is a named point of a
// point type (README, type qlt: `{c}:qlt`, or `c` read on a qlt stream, is
// the constant `<:c>:qlt`), as the `bf` over the typed name that a formula
// holds it as (constants_as_symbols builds the same name); nullptr for any
// other value, a rational among them.
template <NodeType node>
static tref named_point_of(tref value) {
	using tau = tree<node>;
	if (!value || !tau::get(value).is(tau::bf)
		|| !tau::get(value).has_child()) return nullptr;
	tref c = tau::trim(value);
	if (!tau::get(c).is_ba_constant()) return nullptr;
	const size_t type = tau::get(c).get_ba_type();
	if (!type || !pack_type_is_dense_order<node>(type)) return nullptr;
	auto name = pack_constant_symbol<node>(type, c);
	if (!name) return nullptr;
	return tau::get_typed(tau::bf,
		tau::trim(tau::build_bf_uconst("", *name, type)), type);
}

// The value @p values holds for the constant @p point, matched by its name
// and type; nullptr when it holds none.
template <NodeType node>
static tref value_of_constant(tref point, const assignment<node>& values) {
	const auto key = uconst_name_and_type<node>(point);
	if (key.first.empty()) return nullptr;
	for (const auto& [c, v] : values)
		if (uconst_name_and_type<node>(c) == key) return v;
	return nullptr;
}

// The run's values of the points that `output-prefer` values name, while
// interpreter::step has its provider solve the step: such a preference
// reads the run's value of its point there (output_preference_atoms). A
// point the run cannot read has no value here, and its preference is
// dropped (step() warns). Empty outside a step.
// A function-local thread_local: two thread_local variable templates with
// dynamic initialisation in one translation unit make GCC emit one guard
// twice.
template <NodeType node>
inline assignment<node>& output_prefer_constants() {
	static thread_local assignment<node> values{};
	return values;
}

template <NodeType node>
struct output_prefer_constants_scope {
	assignment<node> outer;
	explicit output_prefer_constants_scope(assignment<node> values)
		: outer(std::move(output_prefer_constants<node>()))
	{
		output_prefer_constants<node>() = std::move(values);
	}
	output_prefer_constants_scope(const output_prefer_constants_scope&)
		= delete;
	output_prefer_constants_scope& operator=(
		const output_prefer_constants_scope&) = delete;
	~output_prefer_constants_scope() {
		output_prefer_constants<node>() = std::move(outer);
	}
};

/** @internal @copydoc interpreter::read @endinternal */
template <NodeType node>
result<std::pair<std::optional<assignment<node>>, bool>> interpreter<node>::read(
	const trefs& in_vars, int_t time_step)
{
	using read_result = std::pair<std::optional<assignment<node>>, bool>;
	result<read_result> r;

	LOG_TRACE << "read/in_vars: " << LOG_VAL(in_vars);
	LOG_TRACE << "read/time_step: " << time_step;

	trefs sorted_in_vars = in_vars;
	std::ranges::sort(sorted_in_vars, constant_io_comp<node>);
	// The files before the console, so that no typed value goes to a step for
	// which a file has no row; among those that are typed the names decide.
	std::ranges::stable_partition(sorted_in_vars, [&](tref v) {
		const auto it = inputs.find(canonize<node>(v));
		return it != inputs.end() && it->second
			&& !it->second->asks_again();
	});
	// // For formatting, get the maximal length of an output stream name with type information
	// int_t max_length = 0;
	// for (tref var : in_vars)
	// 	max_length = std::max(max_length, (int_t)TAU_TO_STR(var).length());
	assignment<node> value;
	failed_read_stream.clear();
	for (tref var : sorted_in_vars) {
		tref vn = canonize<node>(var);

		// Skip output stream variables
		if (tau::get(var).is_output_variable())
			continue;
		// Skip input stream variables with time point greater time_step
		if (get_io_time_point<node>(tau::trim(var)) > time_step)
			continue;
		// named until its value is taken: any failure below is this
		// stream's
		failed_read_stream = get_var_name<node>(var);

		auto it = inputs.find(vn);
		if (it == inputs.end())  {
			return r.with_assert_check_error(code::invalid_input_stream,
				"failed to find the input stream for the stream",
				{{label::name, get_var_name<node>(var)}});
		}
		// Query with the parameter, not the member: a lookback pre-read
		// with time_step != time_point must read its own step.
		auto maybe_line = it->second->get(stream_pos(time_step)); // get a value from input stream
		if (!maybe_line.has_value()) {
			// the cause a stream left behind, since get() has no channel:
			// a row that holds no value is no failure to read
			report cause = take_pending_report();
			const bool no_value = report_has_code(cause, code::parse_error)
				&& !report_has_code(cause, code::io_error);
			r.error(no_value ? code::parse_error : code::io_error,
				"failed to read from the input stream",
				{{label::name, get_var_name<node>(var)}});
			r.append(std::move(cause));
			return r;
		}
		std::string line = maybe_line.value();
		missing_in_update_scope update_text(
			missing_in_update_from(var, line, time_step + 1));

		if (line.empty()) { // no more inputs
			LOG_DEBUG << "Empty input line for " << LOG_FM(var)
				<< ": the input ends, values read so far: " << LOG_VAL(value);
			ended_stream = std::move(failed_read_stream);
			failed_read_stream.clear();
			return r.with_assert_check_value(read_result{ value, true });
		}
		// Whatever refuses the value also rejects it on the stream: a step
		// entered again would read it again otherwise.
		size_t type = ctx.type_of(vn);
		if (type == 0) {
			it->second->reject(stream_pos(time_step));
			return r.with_assert_check_error(code::missing_type_information,
				"failed to find the type for the stream",
				{{label::name, get_var_name<node>(var)}});
		}
		// A `{ }` block inside a tau-typed input that reads a constant of
		// the run is read at the value the run chose: the input is built
		// from its text with the values in it (below,
		// input_definitions_at_the_values). Parsed from the line, the block
		// would be decided with the constant free. It is refused only when
		// that cannot be built.
		// the input as written, when the run has constants it could name
		tref as_written = nullptr;
		const std::vector<std::string> names = held_constant_names();
		if (!names.empty())
			as_written = input_text_as_written<node>(line, type);
		// A constant of the run's text that the input names and that has
		// no value yet (construction folded it away before the run was set
		// up, so no part of the specification reads it) takes its type's
		// default now, the value setup gives a constant no part
		// constrains, so that the input reads it.
		if (as_written)
			for (tref c : constants_deep<node>(as_written))
				if (!r.merge_take(value_text_constant(c))) {
					it->second->reject(stream_pos(time_step));
					return r;
				}
		tref block = block_reading_constant<node>(as_written, &names);
		// The constants the input names, in its local definitions too: a
		// name is one constant of one type, and a constant the
		// specification reads has a value before an input may name it.
		// The input is refused and asked for again; the run goes on.
		if (as_written)
			if (auto readable = check_input_constants(as_written);
				!readable.has_value())
			{
				it->second->reject(stream_pos(time_step));
				r.merge(std::move(readable));
				return r;
			}
		// A `{ }` block of the input that reads a constant the run does not
		// hold (one an update brings, or a label of the input) is replaced
		// by the condition it places on the constant, as a block of the
		// specification is. Construction does so where the block stands
		// alone in a comparison, and with_conditions_on_constants where it
		// is joined with others. The condition stays inside
		// the input's value, and an update read from it chooses the value
		// with it (plan_update). The read is lifted out of any
		// run_values_scope, inside which the block would be decided with
		// the constant free. A condition that is not given refuses the
		// input (condition_refused), with its cause: the block left as an
		// atom would be decided free later. An input whose blocks read a
		// constant of the run too is lifted only where it is built at the
		// run's values (input_definitions_at_the_values): free, that
		// constant's blocks would be asked for a condition of their own.
		tref written = as_written ? as_written
			: input_text_as_written<node>(line, type);
		const std::vector<std::string> by_condition =
			constants_read_by_condition<node>(written, names);
		const std::vector<std::string> unheld
			= constants_not_held<node>(written, names);
		report condition_failure;
		auto read_by_condition = [&](bool lifted, auto build) {
			if (!lifted || unheld.empty()) return build();
			report before = take_pending_report();
			auto out = [&] { run_values_lift lift; return build(); }();
			report during = take_pending_report();
			note_pending_report(std::move(before));
			if (during.has_error())
				condition_failure.append(std::move(during));
			else note_pending_report(std::move(during));
			return out;
		};
		// The value with the conditions of the blocks that are joined with
		// others; as it is, and a failure, where one is not given.
		auto with_conditions = [&](tref v) {
			auto by_names = with_conditions_on_constants(v);
			if (by_names.has_value()) return by_names.value();
			condition_failure.append(std::move(by_names).report());
			return v;
		};
		// an input one of whose blocks was given no condition is refused,
		// and asked for again
		auto condition_refused = [&] {
			if (!condition_failure.has_error()) return false;
			it->second->reject(stream_pos(time_step));
			// a named point (`{c}:qlt`) is no constant in the text
			tref undecided = block_reading_constant<node>(written, &unheld);
			r.error(code::unsupported_operation,
				"a `{ }` block of the input reads an uninterpreted "
				"constant the run does not hold, and the condition the "
				"block places on its value could not be given; the "
				"input is refused",
				{{label::value, truncate_for_message(undecided
					? TAU_TO_STR(undecided) : line)},
				 {label::name, get_var_name<node>(var)}});
			r.append(std::move(condition_failure));
			return true;
		};
		auto cnst = r.merge_take(read_by_condition(!block, [&] {
			return ba_constants<node>::get_input(line,
				get_ba_type_tree<node>(type)); }));
		// A refused value is not read again when the step is entered
		// again (continue_running re-prompts for it): the next one is.
		if (!cnst) {
			r.append(std::move(condition_failure));
			it->second->reject(stream_pos(time_step));
			auto type_name = r.merge_take(get_ba_type_name<node>(type));
			const std::string form =
				pack_constant_form<node>(get_ba_type_tree<node>(type));
			return r.with_assert_check_error(code::parse_error,
				"failed to parse the input value for the stream"
					+ (form.empty() ? "" : ", which takes " + form),
				{{label::value, truncate_for_message(line)},
				 {label::name, get_var_name<node>(var)},
				 {label::type_name, type_name.value_or(std::string("INVALID"))},
				 {label::time_point,
					get_io_time_point<node>(tau::trim(var))}});
		}
		if (condition_refused()) return r;

		// a stream of the run the input annotates with another type
		// refuses the input, as it refuses an update, and the run goes on
		if (!r.merge_take(check_input_stream_types(line, type))) {
			it->second->reject(stream_pos(time_step));
			return r;
		}
		// Before the closure check, which reads the definitions
		// registered now. A value whose blocks were read by condition is
		// kept as read: read again, its blocks would be decided free.
		auto applied = by_condition.empty()
			? r.merge_take(input_with_definitions(line, std::move(*cnst)))
			: std::move(cnst);
		if (!applied) {
			it->second->reject(stream_pos(time_step));
			return r;
		}

		tref wrapped_const = build_bf_ba_constant<node>(
			applied->first, type);
		// A parsed value its type does not hold is refused, not read
		// as a null.
		if (!wrapped_const) {
			it->second->reject(stream_pos(time_step));
			return not_a_value_of_type<node>(r, type);
		}
		// a block that reads a constant of the run is built at the run's
		// values below
		if (!block) wrapped_const = with_conditions(wrapped_const);
		if (condition_refused()) return r;
		// A named point is the constant of its name, read at the run's
		// value when the step reads its inputs (read_input_constants). A
		// point the run cannot read (a name it has with another type, has
		// no value for, or has no constant of) is refused here, and the
		// input is asked for again; the run goes on.
		if (tref point = named_point_of<node>(wrapped_const))
			if (auto readable = named_point_value(point);
				!readable.has_value())
			{
				it->second->reject(stream_pos(time_step));
				r.merge(std::move(readable));
				return r;
			}

		// Check that the input is a closed formula
		const auto is_open = r.merge_take(
			has_open_tau_fm_in_constant<node>(wrapped_const));
		if (!is_open) {
			it->second->reject(stream_pos(time_step));
			return r;
		}
		if (*is_open) {
			LOG_DEBUG << "Input for " << LOG_FM(var)
				<< " is an open Tau formula, rejected: "
				<< LOG_FM(wrapped_const);
			it->second->reject(stream_pos(time_step));
			return r.with_assert_check_error(code::parse_error,
				"the input value is an open Tau formula",
				{{label::value, truncate_for_message(line)},
				 {label::name, get_var_name<node>(var)},
				 {label::time_point,
					get_io_time_point<node>(tau::trim(var))}});
		}
		// An input that reaches a constant of the run through a definition
		// of the session (`p(x:sbf) := x = <:c>:sbf.`, then the input
		// `p(1:sbf).`, or `p(1:sbf) && <:c>:sbf = <:c>:sbf.`): the call
		// stands for the definition's body only when the step applies the
		// definitions, after the run's values were put in the input, so the
		// body's constant would be read free (at c = 0 the input is F, and
		// it was read as T). It is read with the definitions the input
		// calls applied, their bodies at the run's values (below). A call
		// needs `(`; a text that names a constant but did not parse as
		// written is not judged.
		tref through = nullptr;
		if (line.find('(') != std::string::npos
			&& (as_written || line.find('<') == std::string::npos))
			through = constant_through_a_definition<node>(
				as_written, wrapped_const, names);
		// a text that names no constant is read as written too
		if (through && !as_written)
			as_written = input_text_as_written<node>(line, type, true);
		// A local definition, a `{ }` block or a definition of the session
		// that reads a constant of the run: the value with the run's
		// values in the text, its blocks and the definitions it calls.
		if (as_written)
			if (tref at_values = read_by_condition(true, [&] {
				return input_definitions_at_the_values(as_written,
					type); }))
			{
				// its main formula as written, for the streams it names
				tref main = tau::get(as_written).find_top(
					is<node, tau::main>);
				tref fm = main ? tau::trim(main) : nullptr;
				at_values = with_conditions(at_values);
				inputs_from_text_.emplace_back(tau::geth(at_values),
					tau::geth(fm ? fm : as_written));
				wrapped_const = at_values;
				block = through = nullptr;
			}
		if (condition_refused()) return r;
		// not built at the values (a constant the run has no value for,
		// or a text that does not build): refused, and asked for again
		if (block) {
			it->second->reject(stream_pos(time_step));
			return r.with_error(code::unsupported_operation,
				"a `{ }` block of the input reads an uninterpreted "
				"constant of the run, and the input could not be read "
				"at the value the run chose; the input is refused",
				{{label::value, truncate_for_message(TAU_TO_STR(block))},
				 {label::name, get_var_name<node>(var)}});
		}
		if (through) {
			it->second->reject(stream_pos(time_step));
			return r.with_error(code::unsupported_operation,
				"the input reads an uninterpreted constant of the "
				"run through a definition of the session, and could "
				"not be read at the value the run chose; the input is "
				"refused",
				{{label::value, TAU_TO_STR(through)},
				 {label::name, get_var_name<node>(var)}});
		}
		// A value built from its text with the run's constants in it keeps
		// a starred lookback as written.
		if constexpr (pack_has_tau_ba_v<node>)
			if (tref fm = is_tau_type<node>(type)
					? unpack_tau_constant<node>(wrapped_const) : nullptr;
				fm && tau::get(fm).find_top(is<node, tau::weak_mark>))
			{
				it->second->reject(stream_pos(time_step));
				return r.with_error(code::unsupported_operation,
					"a weak read before the current step (x[t-k*]) in an "
					"input that reads an uninterpreted constant of the run "
					"is not supported; the input is refused",
					{{label::value, truncate_for_message(line)},
					 {label::name, get_var_name<node>(var)}});
			}
		// the input's text as written, for the order of its values
		if (tref text = as_written ? as_written : written) {
			tref main = tau::get(text).find_top(is<node, tau::main>);
			inputs_texts_.emplace_back(tau::geth(wrapped_const),
				tau::geth(main ? tau::trim(main) : text));
		}
		record_offered_rule(get_var_name<node>(var),
			get_io_time_point<node>(tau::trim(var)), line,
			wrapped_const);
		value[var] = wrapped_const;
	}

	LOG_TRACE << "read/value: " << LOG_VAL(value);
	failed_read_stream.clear();
	return r.with_assert_check_value(read_result{ value, false });
}

/** @internal @copydoc interpreter::write @endinternal */
template <NodeType node>
result<bool> interpreter<node>::write(const assignment<node>& output_values) {
	result<bool> r;
	LOG_TRACE << "write/output_values: " << LOG_VAL(output_values);
	// outputs computed on a full bdd node table are unknown: none is written
	if (bdd_node_table_exhausted)
		return r.with_error(code::runtime_error,
			messages::bdd_node_table_exhausted);
	// Sort variables in output by time
	trefs io_vars;
	for (const auto& [var, _ ] : output_values) {
		if (!is_written_output(var)) continue;
		if (!tau::get(var)[0].child_is(tau::io_var))
			return r.with_error(code::invalid_argument,
				"write: the output key is not an io variable",
				{{label::value,
					truncate_for_message(TAU_TO_STR(var))}});
		io_vars.push_back(var);
	}
	std::ranges::sort(io_vars, constant_io_comp<node>);

	// // For formatting, get the maximal length of an output stream name with type information
	// int_t max_length = 0;
	// for (tref io_var : io_vars)
	// 	max_length = std::max(max_length, (int_t)TAU_TO_STR(io_var).length());
	// for each stream in out.streams, write the value from the solution
	for (tref io_var : io_vars) {
		// get the BA element associated with io_var_name
		tref vn = canonize<node>(io_var);
		assert(vn != nullptr);
		auto it = outputs.find(vn);
		if (it == outputs.end()) {
			return r.with_assert_check_error(code::invalid_output_stream,
				"failed to find the output stream for the stream",
				{{label::value, TAU_TO_STR(io_var)}});
		}
		std::stringstream ss;
		const bool highlighting = pretty_printer_highlighting;
		pretty_printer_highlighting = highlighting
			&& it->second->shows_highlighting();
		// a value is one row of a file, whatever the console shows:
		// indenting would break a tau value over several lines, which a
		// reader of the file takes for several values. The console keeps
		// its indentation, as it keeps its highlighting.
		const bool indenting = pretty_printer_indenting;
		pretty_printer_indenting = indenting
			&& it->second->shows_highlighting();
		auto ser = r.merge_take(serialize_constant<node>(ss,
			output_values.find(io_var)->second, ctx.type_of(vn)));
		pretty_printer_highlighting = highlighting;
		pretty_printer_indenting = indenting;
		if (!ser) return r;
		if (!*ser) {
			return r.with_assert_check_error(code::invalid_output_stream,
				messages::no_ba_element_assigned_to_output,
				{{label::value, TAU_TO_STR(io_var)}});
		}
		// write value to output stream
		LOG_DEBUG << "Write " << LOG_FM(io_var) << " := " << ss.str();
		if (!it->second->put(ss.str(),
			stream_pos(get_io_time_point<node>(tau::trim(io_var)))))
		{
			r.error(code::invalid_output_stream,
				"failed to write to the output stream",
				{{label::name, get_var_name<node>(vn)}});
			// the cause a stream left behind, since put() has no channel
			r.append(take_pending_report());
			return r;
		}
	}
	return r.with_assert_check_value(true);
}

// The shared body of rebuild_inputs and rebuild_outputs. The current maps
// are handed to build as the previous state it may reuse streams from (a
// fresh file_output_stream opens with truncation), and restored verbatim on
// failure so a rejected rebuild leaves the interpreter exactly as it was.
template <typename streams_t, typename sources_t>
result<bool> rebuild_streams(streams_t& streams, sources_t& sources,
	auto&& build)
{
	result<bool> r;
	streams_t previous_streams = std::move(streams);
	sources_t previous_sources = std::move(sources);
	streams.clear();
	sources.clear();
	streams_t new_streams;
	sources_t new_sources;
	if (auto built = r.merge_take(build(previous_streams, previous_sources,
		new_streams, new_sources)); !built)
	{
		streams = std::move(previous_streams);
		sources = std::move(previous_sources);
		return r;
	}
	streams = std::move(new_streams);
	sources = std::move(new_sources);
	return r.with_value(true);
}

// The reader of the file @p id: in a detached run (io_context::detached) one
// that has no values, and no file is opened.
template <NodeType node>
static result<std::shared_ptr<serialized_constant_input_stream>>
	open_input_file(const io_context<node>& ctx, size_t id)
{
	result<std::shared_ptr<serialized_constant_input_stream>> r;
	if (ctx.detached) return r.with_value(
		std::make_shared<vector_input_stream>(std::vector<std::string>{}));
	TAU_TRY(auto file, file_input_stream::make(dict(id)));
	return r.with_value(std::move(file));
}

// The writer of the file @p id, which open_deferred_outputs() opens; in a
// detached run one that keeps nothing.
template <NodeType node>
static result<std::shared_ptr<serialized_constant_output_stream>>
	open_output_file(const io_context<node>& ctx, size_t id)
{
	result<std::shared_ptr<serialized_constant_output_stream>> r;
	if (ctx.detached)
		return r.with_value(std::make_shared<silent_output_stream>());
	TAU_TRY(auto file, file_output_stream::make(dict(id), true));
	return r.with_value(std::move(file));
}

/** @internal @copydoc interpreter::rebuild_inputs @endinternal */
template<NodeType node>
result<bool> interpreter<node>::rebuild_inputs(
	const subtree_map<node, size_t>& current_inputs)
{
	return rebuild_streams(inputs, input_stream_sources,
		[&](auto&... args) {
			return build_inputs(current_inputs, args...);
		});
}

/** @internal @copydoc interpreter::build_inputs @endinternal */
template<NodeType node>
result<bool> interpreter<node>::build_inputs(
	const subtree_map<node, size_t>& current_inputs,
	const input_streams<node>& previous_inputs,
	const subtree_map<node, size_t>& previous_sources,
	input_streams<node>& out_inputs,
	subtree_map<node, size_t>& out_sources) const
{
	result<bool> r;
	// Reverse index from a flattened tuple member's own (canonized) io var
	// to the adt_stream_layout root it belongs to (ctx.adt_streams),
	// so a member below is routed to its group instead of getting a private
	// stream of its own. Rebuilt fresh each call -- cheap, a handful of
	// layouts/components -- rather than cached, since ctx.adt_streams can
	// change between calls to build_inputs (e.g. directly from
	// interpreter::update, or via rebuild_inputs at construction).
	subtree_map<node, size_t> adt_member_root; // member io var -> root_name_sid
	for (auto& [root_sid, layout] : ctx.adt_streams)
		if (layout.is_input)
			for (auto& c : layout.components)
				adt_member_root[c.io_var->get()] = root_sid;
	// Width of the label column the console prompts of this build share:
	// the longest name among the streams built for the console, so the
	// padding depends on this build's streams alone, not on what was
	// constructed earlier in the process.
	size_t label_width = 0;
	for (auto& [cv, sid] : current_inputs) {
		tref v = canonize<node>(cv);
		if (auto rit = adt_member_root.find(v); rit != adt_member_root.end())
		{
			if (ctx.adt_streams.at(rit->second).stream_id == 0)
				label_width = std::max(label_width,
					dict(rit->second).length());
		} else if (sid == 0) label_width = std::max(label_width,
			get_var_name<node>(v).length());
	}
	// One shared reader (and therefore one physical stream) per active
	// root, built the first time one of its members is seen below -- this
	// groups a root's members BEFORE its physical stream is instantiated,
	// so the physical stream is built exactly once per root rather than
	// once per member, regardless of current_inputs' iteration order.
	std::map<size_t, std::shared_ptr<adt_tuple_reader<node>>> adt_readers;

	// open the corresponding streams for input and store them in streams
	for (auto& [current_var, stream_id] : current_inputs) {
		tref var = canonize<node>(current_var);
		auto it = ctx.inputs.find(var);
		if (it == ctx.inputs.end()) {
			return r.with_error(code::invalid_input_stream,
				"no input stream is registered for the stream",
				{{label::name, get_var_name<node>(var)}});
		}
		std::string vn = get_var_name<node>(var);

		if (auto rit = adt_member_root.find(var);
			rit != adt_member_root.end())
		{
			size_t root_sid = rit->second;
			auto& layout = ctx.adt_streams.at(root_sid);
			auto reader_it = adt_readers.find(root_sid);
			if (reader_it == adt_readers.end()) {
				// Build the group's ONE physical stream, exactly the object
				// the non-ADT branch below would build for this stream_id/
				// direction, keyed by the ROOT's own name (not a member's
				// dotted name) so a caller-supplied remap addresses the
				// whole tuple stream.
				// Explicit if/else, not a ternary: the branches build
				// DIFFERENT concrete unique_ptr specializations (sibling
				// types with no common type of their own), so each must
				// convert to the base-typed `physical` on its own
				// assignment rather than needing a common type between them.
				std::string root_name = dict(root_sid);
				std::unique_ptr<serialized_constant_input_stream> physical;
				if (auto remap = ctx.input_remaps.find(root_name);
					remap != ctx.input_remaps.end())
				{
					// Continuity, as for a plain remap: the group's
					// previous physical stream, through a previous member
					// adapter of this root.
					std::shared_ptr<serialized_constant_input_stream>
						old_physical;
					for (auto& c : layout.components) {
						auto pv = previous_inputs.find(c.io_var->get());
						if (pv == previous_inputs.end()) continue;
						if (auto m = std::dynamic_pointer_cast<
							adt_member_input_stream<node>>(pv->second))
						{
							old_physical = physical_input<node>(m);
							break;
						}
					}
					physical = std::make_unique<
						adt_shared_physical_input_stream>(old_physical
							? std::move(old_physical)
							: remap->second->rebuild());
				}
				else if (layout.stream_id != 0) {
					// Same continuity rule as the plain file branch
					// below: reuse the group's previous physical file
					// stream, reachable through any previous member
					// adapter of this root. The reader itself is
					// rebuilt against the current layout; only the
					// physical stream (and its position) carries over.
					std::shared_ptr<serialized_constant_input_stream>
						old_physical;
					for (auto& c : layout.components) {
						auto ps = previous_sources.find(
								c.io_var->get());
						if (ps == previous_sources.end()
							|| ps->second != layout.stream_id)
								continue;
						auto pv = previous_inputs.find(
								c.io_var->get());
						if (pv == previous_inputs.end()) continue;
						if (auto m = std::dynamic_pointer_cast<
							adt_member_input_stream<node>>(
								pv->second))
						{
							old_physical = physical_input<node>(m);
							break;
						}
					}
					if (old_physical) physical = std::make_unique<
						adt_shared_physical_input_stream>(
							std::move(old_physical));
					else {
						auto f = r.merge_take(
							open_input_file(ctx,
								layout.stream_id));
						if (!f) return r;
						physical = std::make_unique<
							adt_shared_physical_input_stream>(
								std::move(*f));
					}
				}
				else if (ctx.console_input_factory)
					physical = std::make_unique<
						adt_shared_physical_input_stream>(
							ctx.console_input_factory(root_name));
				else
					physical = std::make_unique<console_prompt_input_stream>(
						root_name, label_width);
				reader_it = adt_readers.emplace(root_sid,
					std::make_shared<adt_tuple_reader<node>>(
						std::move(physical), layout)).first;
			}
			auto comp = std::ranges::find_if(layout.components,
				[&](const auto& c) { return c.io_var->get() == var; });
			DBG(assert(comp != layout.components.end());)
			auto adapter = std::make_shared<adt_member_input_stream<node>>();
			adapter->reader = reader_it->second;
			adapter->path = comp->path;
			out_inputs.emplace(var, std::move(adapter));
			if (auto remap = ctx.input_remaps.find(dict(root_sid));
				remap != ctx.input_remaps.end())
			{
				// a remapped reader of a file reads that file
				if (auto f = std::dynamic_pointer_cast<file_input_stream>(
					remap->second); f)
						out_sources[var] = dict(f->path());
			}
			else if (layout.stream_id != 0)
				out_sources[var] = layout.stream_id;
			continue;
		}

		if (auto it = ctx.input_remaps.find(vn); it != ctx.input_remaps.end()) {
			// Continuity across update rebuilds, as for a file below: a
			// variable that already read from its remapped stream keeps
			// that stream. rebuild() makes one for a variable new to the
			// run only: a file_input_stream's rebuild() opens its file
			// again at the first row.
			if (auto pv = previous_inputs.find(var);
				pv != previous_inputs.end())
				out_inputs.emplace(var, pv->second);
			else out_inputs.emplace(var, std::move(it->second->rebuild()));
			// The file a remapped file reader reads is its source, not
			// the declared one: an output opened over it would empty it.
			if (auto f = std::dynamic_pointer_cast<file_input_stream>(
				out_inputs.at(var)); f)
					out_sources[var] = dict(f->path());
		} else {
			if (stream_id == 0) out_inputs.emplace(var,
				ctx.console_input_factory
					? ctx.console_input_factory(vn)
					: std::make_shared<console_prompt_input_stream>(vn,
						label_width));
			else {
				// Continuity across update rebuilds: keep the
				// previous stream object when this variable already
				// read from the same file, instead of reopening it.
				auto ps = previous_sources.find(var);
				auto pv = previous_inputs.find(var);
				if (ps != previous_sources.end()
					&& ps->second == stream_id
					&& pv != previous_inputs.end())
					out_inputs.emplace(var, pv->second);
				else {
					auto f = r.merge_take(
						open_input_file(ctx, stream_id));
					if (!f) return r;
					out_inputs.emplace(var, std::move(*f));
				}
				out_sources[var] = stream_id;
			}
		}
	}
	return r.with_value(true);
}

/** @internal @copydoc interpreter::keep_written_outputs @endinternal */
template<NodeType node>
result<bool> interpreter<node>::keep_written_outputs(tref written,
	tref normalized)
{
	result<bool> r;
	if (!written || !normalized) return r.with_value(true);
	// A stream its declaration makes an input (`o5 := in console`) is an
	// input of the run, and no output it prints: the directions are those
	// of the streams of this run, as the normalized specification has them.
	auto is_out_var = [](tref n) {
		const tau& tn = tau::get(n);
		return tn.is(tau::variable)
			&& io_var_direction<node>(tn.child(0)) == 2
			&& !is_excluded_output(n);
	};
	subtree_map<node, size_t> still_named;
	for (tref v : tau::get(normalized).select_all(is_out_var))
		still_named.emplace(canonize<node>(v), 0);
	// Only the streams the normalization dropped: a stream of a clause not
	// selected stays closed. A stream inside a constant (`{ ... }`) is no
	// stream of this run.
	subtree_map<node, size_t> dropped;
	for (tref var_node : streams_as_written<node>(ctx, written)) {
		if (!is_out_var(var_node)) continue;
		tref var = canonize<node>(var_node);
		if (still_named.contains(var) || outputs.contains(var)
			|| dropped.contains(var)) continue;
		size_t type_id = tau::get(var_node).get_ba_type();
		if (type_id == 0) type_id = ctx.type_of(var);
		// no type, its own or a declared one: no stream the run can write
		if (type_id == 0) continue;
		ctx.take_type(var, type_id);
		auto it = ctx.outputs.find(var);
		if (it == ctx.outputs.end()) {
			ctx.add_output_console(get_var_name<node>(var), type_id);
			it = ctx.outputs.find(var);
		}
		LOG_DEBUG << "Output written in the specification and dropped by "
			"its normalization, kept: " << LOG_FM(var);
		dropped.emplace(var, it->second);
	}
	if (dropped.empty()) return r.with_value(true);
	// The outputs are built again all together, since they are written
	// together: the labels on the console share one width, and the writer of
	// a tuple writes it only when it was built with all of its members. An
	// open file, and a stream the caller gave, stays (build_outputs).
	subtree_map<node, size_t> all = std::move(dropped), ins;
	keep_run_streams(all, ins);
	return rebuild_outputs(all);
}

/** @internal @copydoc interpreter::rebuild_outputs @endinternal */
template<NodeType node>
result<bool> interpreter<node>::rebuild_outputs(
	const subtree_map<node, size_t>& current_outputs)
{
	auto r = rebuild_streams(outputs, output_stream_sources,
		[&](auto&... args) {
			return build_outputs(current_outputs, args...);
		});
	// build_outputs defers opening a file; an interpreter being built
	// starts with its output files emptied, as before, and reports one it
	// cannot open.
	if (!r.has_value()) return r;
	auto opened = open_deferred_outputs(outputs);
	if (!opened.has_value()) return opened;
	return r;
}

/** @internal @copydoc interpreter::open_deferred_outputs @endinternal */
template<NodeType node>
result<bool> interpreter<node>::open_deferred_outputs(
	output_streams<node>& outs)
{
	result<bool> r;
	std::vector<std::pair<tref, serialized_constant_output_stream*>> held;
	for (auto& [var, stream] : outs) {
		if (!stream) continue;
		if (!stream->prepare_deferred()) {
			for (auto& [_, s] : held) s->abandon_deferred();
			return r.with_error(code::io_error,
				"the file of an output stream could not be opened, "
				"so no file was emptied",
				{{label::name, get_var_name<node>(var)}});
		}
		held.emplace_back(var, stream.get());
	}
	// Emptying a held file fails only when neither resizing it nor
	// opening it again works; the files emptied before it stay empty.
	for (auto& [var, s] : held)
		if (!s->commit_deferred())
			return r.with_error(code::io_error,
				"the file of an output stream could not be emptied",
				{{label::name, get_var_name<node>(var)}});
	return r.with_value(true);
}

// A new writer for a remapped output stream. A remapped file writer is
// rebuilt deferred, as a declared file output is: its file is opened, and
// so emptied, only when the plan it belongs to commits
// (open_deferred_outputs), never for a plan that is dropped (a rejected
// candidate, can_extend). A file that cannot be opened (a directory, say)
// is an error of the plan: rebuilt the old way, the writer would open its
// file at once and fail only at its first value, after the plan had
// emptied the files of the other new outputs.
inline result<std::shared_ptr<serialized_constant_output_stream>>
	rebuild_remapped_output(
		const std::shared_ptr<serialized_constant_output_stream>& remap)
{
	result<std::shared_ptr<serialized_constant_output_stream>> r;
	if (auto f = std::dynamic_pointer_cast<file_output_stream>(remap); f) {
		auto d = r.merge_take(file_output_stream::make(f->path(), true));
		if (!d) return r;
		return r.with_value(std::move(*d));
	}
	return r.with_value(remap->rebuild());
}

/** @internal @copydoc interpreter::build_outputs @endinternal */
template<NodeType node>
result<bool> interpreter<node>::build_outputs(
	const subtree_map<node, size_t>& current_outputs,
	const output_streams<node>& previous_outputs,
	const subtree_map<node, size_t>& previous_sources,
	output_streams<node>& out_outputs,
	subtree_map<node, size_t>& out_sources,
	const subtree_map<node, size_t>* candidate_inputs) const
{
	result<bool> r;
	// Opening the output would truncate the input the run reads: an
	// active one, or one the update candidate adds (opened after the
	// outputs, so not in input_stream_sources yet).
	auto reads = [&](const subtree_map<node, size_t>& ins, size_t stream_id) {
		for (const auto& [_, in_id] : ins) {
			std::error_code ec;
			if (in_id == stream_id || std::filesystem::equivalent(
				dict(in_id), dict(stream_id), ec)) return true;
		}
		return false;
	};
	auto read_as_input = [&](size_t stream_id) {
		return reads(input_stream_sources, stream_id)
			|| (candidate_inputs && reads(*candidate_inputs, stream_id));
	};
	// Same grouping as build_inputs above, mirrored for the output side.
	// Called both from rebuild_outputs (construction) and directly from
	// interpreter::update, so this is rebuilt fresh each call rather than
	// cached -- ctx.adt_streams can change between calls.
	// A new file stream is built deferred: its file is opened, and so
	// emptied, by open_deferred_outputs when the plan it belongs to
	// commits (update(), construction), never for a plan that is dropped
	// (a rejected candidate, can_extend).
	subtree_map<node, size_t> adt_member_root; // member io var -> root_name_sid
	for (auto& [root_sid, layout] : ctx.adt_streams)
		if (!layout.is_input)
			for (auto& c : layout.components)
				adt_member_root[c.io_var->get()] = root_sid;
	// Width of the label column the console prompts of this build share:
	// the longest name among the streams built for the console, so the
	// padding depends on this build's streams alone, not on what was
	// constructed earlier in the process.
	// A remapped output (a table program's warm-up, `o__warmup`, kept in
	// a vector) and an excluded one print no label: a table interpreter
	// is given them with the console ones (make_table_interpreter), where
	// `run` leaves them out (collect_output_streams).
	size_t label_width = 0;
	for (auto& [cv, sid] : current_outputs) {
		tref v = canonize<node>(cv);
		if (auto rit = adt_member_root.find(v); rit != adt_member_root.end())
		{
			if (ctx.adt_streams.at(rit->second).stream_id == 0
				&& !ctx.output_remaps.contains(
					std::string(dict(rit->second))))
					label_width = std::max(label_width,
						dict(rit->second).length());
		} else if (sid == 0 && !is_excluded_output(v)
			&& !ctx.output_remaps.contains(get_var_name<node>(v)))
				label_width = std::max(label_width,
					get_var_name<node>(v).length());
	}
	std::map<size_t, std::shared_ptr<adt_tuple_writer<node>>> adt_writers;

	// open the corresponding streams for output and store them in streams
	for (auto& [current_var, stream_id] : current_outputs) {
		tref var = canonize<node>(current_var);
		auto it = ctx.outputs.find(var);
		if (it == ctx.outputs.end()) {
			return r.with_error(code::invalid_output_stream,
				"no output stream is registered for the stream",
				{{label::name, get_var_name<node>(var)}});
		}
		std::string vn = get_var_name<node>(var);

		if (auto rit = adt_member_root.find(var);
			rit != adt_member_root.end())
		{
			size_t root_sid = rit->second;
			auto& layout = ctx.adt_streams.at(root_sid);
			auto writer_it = adt_writers.find(root_sid);
			if (writer_it == adt_writers.end()) {
				std::string root_name = dict(root_sid);
				std::unique_ptr<serialized_constant_output_stream> physical;
				if (auto remap = ctx.output_remaps.find(root_name);
					remap != ctx.output_remaps.end())
				{
					// Continuity, as for the inputs.
					std::shared_ptr<serialized_constant_output_stream>
						old_physical;
					for (auto& c : layout.components) {
						auto pv = previous_outputs.find(c.io_var->get());
						if (pv == previous_outputs.end()) continue;
						if (auto m = std::dynamic_pointer_cast<
							adt_member_output_stream<node>>(pv->second))
						{
							old_physical = physical_output(
								m->writer->physical_stream());
							break;
						}
					}
					// A new writer of a file empties it when its plan
					// commits: the file must be none an input reads.
					if (!old_physical) {
						if (auto f = std::dynamic_pointer_cast<
							file_output_stream>(remap->second); f
							&& read_as_input(dict(f->path())))
								return r.with_error(
									code::invalid_output_stream,
									messages::input_and_output_on_one_file,
									{{label::name, f->path()}});
						auto fresh = r.merge_take(
							rebuild_remapped_output(remap->second));
						if (!fresh) return r;
						old_physical = std::move(*fresh);
					}
					physical = std::make_unique<
						adt_shared_physical_output_stream>(
							std::move(old_physical));
				}
				else if (layout.stream_id == 0
					&& ctx.console_output_factory)
					physical = std::make_unique<
						adt_shared_physical_output_stream>(
							ctx.console_output_factory(root_name));
				else if (layout.stream_id == 0)
					physical = std::make_unique<
						console_prompt_output_stream>(root_name,
							label_width);
				else {
					// Continuity: reuse the group's previous physical
					// file stream (see build_inputs' ADT branch).
					std::shared_ptr<serialized_constant_output_stream>
						old_physical;
					for (auto& c : layout.components) {
						auto ps = previous_sources.find(
								c.io_var->get());
						if (ps == previous_sources.end()
							|| ps->second != layout.stream_id)
								continue;
						auto pv = previous_outputs.find(
								c.io_var->get());
						if (pv == previous_outputs.end()) continue;
						if (auto m = std::dynamic_pointer_cast<
							adt_member_output_stream<node>>(
								pv->second))
						{
							old_physical = physical_output(
								m->writer->physical_stream());
							break;
						}
					}
					if (old_physical) physical = std::make_unique<
						adt_shared_physical_output_stream>(
							std::move(old_physical));
					else {
						if (read_as_input(layout.stream_id))
							return r.with_error(
								code::invalid_output_stream,
								messages::input_and_output_on_one_file,
								{{label::name, dict(layout.stream_id)}});
						auto f = r.merge_take(
							open_output_file(ctx,
								layout.stream_id));
						if (!f) return r;
						physical = std::make_unique<
							adt_shared_physical_output_stream>(
								std::move(*f));
					}
				}
				writer_it = adt_writers.emplace(root_sid,
					std::make_shared<adt_tuple_writer<node>>(
						std::move(physical), layout, current_outputs)).first;
			}
			auto comp = std::ranges::find_if(layout.components,
				[&](const auto& c) { return c.io_var->get() == var; });
			DBG(assert(comp != layout.components.end());)
			auto adapter = std::make_shared<adt_member_output_stream<node>>();
			adapter->writer = writer_it->second;
			adapter->path = comp->path;
			out_outputs.emplace(var, std::move(adapter));
			if (layout.stream_id != 0 && !ctx.output_remaps.contains(
					dict(root_sid)))
				out_sources[var] = layout.stream_id;
			continue;
		}

		if (auto it = ctx.output_remaps.find(vn); it != ctx.output_remaps.end()) {
			// Continuity, as for the inputs: a file_output_stream's
			// rebuild() opens, and so empties, its file again.
			if (auto pv = previous_outputs.find(var);
				pv != previous_outputs.end())
				out_outputs.emplace(var, pv->second);
			else {
				// A new writer of a file empties it when its plan
				// commits: the file must be none an input reads.
				if (auto f = std::dynamic_pointer_cast<file_output_stream>(
					it->second); f && read_as_input(dict(f->path())))
						return r.with_error(code::invalid_output_stream,
							messages::input_and_output_on_one_file,
							{{label::name, f->path()}});
				auto fresh = r.merge_take(
					rebuild_remapped_output(it->second));
				if (!fresh) return r;
				out_outputs.emplace(var, std::move(*fresh));
			}
		} else {
			if (stream_id == 0) out_outputs.emplace(var,
				ctx.console_output_factory
					? ctx.console_output_factory(vn)
					: std::make_shared<console_prompt_output_stream>(
						vn, label_width));
			else {
				// Continuity across update rebuilds: keep the
				// previous stream object when this variable already
				// wrote to the same file, instead of truncating it.
				auto ps = previous_sources.find(var);
				auto pv = previous_outputs.find(var);
				if (ps != previous_sources.end()
					&& ps->second == stream_id
					&& pv != previous_outputs.end())
					out_outputs.emplace(var, pv->second);
				else {
					if (read_as_input(stream_id))
						return r.with_error(
							code::invalid_output_stream,
							messages::input_and_output_on_one_file,
							{{label::name, dict(stream_id)}});
					auto f = r.merge_take(
						open_output_file(ctx, stream_id));
					if (!f) return r;
					out_outputs.emplace(var, std::move(*f));
				}
				out_sources[var] = stream_id;
			}
		}
	}
	return r.with_value(true);
}

// -----------------------------------------------------------------------------
// interpreter


/** @internal @copydoc interpreter::interpreter @endinternal */
template <NodeType node>
interpreter<node>::interpreter(
	std::vector<htrefs>& ubt_ctn, auto& original_spec, auto& output_partition,
	assignment<node>& memory,
	const io_context<node>& ctx)
{
	static_assert(sizeof(interpreter) == sizeof(interpreter_layout<node>),
		"a data member of the interpreter belongs in one of its groups "
		"(run_fixed ... run_streams), so that a copy of a run has it");
	this->ubt_ctn = std::move(ubt_ctn);
	this->original_spec = std::move(original_spec);
	this->memory = std::move(memory);
	this->ctx = ctx;
	this->output_partition = std::move(output_partition);
	compute_lookback_and_initial();
}

/** @internal @copydoc interpreter::interpreter(const interpreter&) @endinternal */
template <NodeType node>
interpreter<node>::interpreter(const interpreter& other)
	: live_registry<interpreter>(other), run_fixed<node>(other),
	run_revision<node>(other), run_step<node>(other),
	run_computed<node>(other), run_call<node>(other),
	run_streams<node>(other),
	provider_(other.provider_ ? other.provider_->clone() : nullptr) {}

/** @internal @copydoc interpreter::for_putting_back @endinternal */
template <NodeType node>
interpreter<node>::interpreter(const interpreter& run, for_putting_back)
	: run_revision<node>(run), run_step<node>(run), run_computed<node>(run),
	run_call<node>(run), run_streams<node>(run) {}

/** @internal @copydoc interpreter::whole_or_nothing @endinternal */
template <NodeType node>
interpreter<node>::whole_or_nothing::whole_or_nothing(interpreter& run,
	bool apart) : run(run), inside(run.unfinished_)
{
	if (inside && !apart) return;
	keeps_every_step = !revision_history_steps;
	ledger_reach = run.ledger_.reach();
	provider = run.provider_;
	if (provider) put_strategy_back = provider->place();
	{
		// taken out while the rest is copied
		struct aside_t {
			interpreter& run;
			const bool history_too;
			fresh_element_ledger ledger = std::move(run.ledger_);
			std::unordered_map<tref, tref> memo
				= std::move(run.tp_rewrite_memo_);
			run_history<node> history = history_too
				? std::move(run.history_) : run_history<node>{};
			void swap() {
				std::swap(ledger, run.ledger_);
				std::swap(memo, run.tp_rewrite_memo_);
				if (history_too) std::swap(history, run.history_);
			}
			~aside_t() { swap(); }
		} aside{ run, keeps_every_step };
		run.ledger_ = {};
		run.tp_rewrite_memo_.clear();
		if (keeps_every_step) run.history_.clear();
		before.emplace(interpreter(run, for_putting_back{}));
	}
	run.unfinished_ = true;
}

template <NodeType node>
interpreter<node>::whole_or_nothing::~whole_or_nothing() {
	if (!before) return;
	if (kept) { run.unfinished_ = inside; return; }
	// Everything is moved from here on: this also runs after a failed
	// allocation, where another one would end the process.
	// what the failed work says of itself
	before->input_ended = run.input_ended;
	before->ended_stream = std::move(run.ended_stream);
	before->failed_read_stream = std::move(run.failed_read_stream);
	before->announced_step_ = run.announced_step_;
	before->last_update = run.last_update.status == update_status::refused
		? run.last_update : update_result::nothing(before->spec_revision_);
	if (run.demote_failure_ && !run.far_timed_out_)
		before->demote_failure_ = std::move(run.demote_failure_);
	// what was not copied
	before->ledger_ = std::move(run.ledger_);
	before->ledger_.forget_since(std::move(ledger_reach));
	before->tp_rewrite_memo_ = std::move(run.tp_rewrite_memo_);
	before->tp_rewrite_memo_t_ = run.tp_rewrite_memo_t_;
	before->m_at_last_gc = run.m_at_last_gc;
	if (keeps_every_step) {
		before->history_ = std::move(run.history_);
		before->history_.forget_from(before->time_point);
	}
	static_cast<run_revision<node>&>(run) = std::move(*before);
	static_cast<run_step<node>&>(run) = std::move(*before);
	static_cast<run_computed<node>&>(run) = std::move(*before);
	static_cast<run_call<node>&>(run) = std::move(*before);
	static_cast<run_streams<node>&>(run) = std::move(*before);
	run.unfinished_ = inside;
	run.provider_ = std::move(provider);
	if (put_strategy_back) put_strategy_back();
}

/** @internal @copydoc work_on_update @endinternal */
template <NodeType node, typename F>
std::invoke_result_t<F> work_on_update(interpreter<node>& run,
	limits_state::clock::time_point began, F&& work)
{
	typename interpreter<node>::whole_or_nothing apart(run, true);
	return apart.keep_with(limited_update<node>(began,
		std::forward<F>(work)));
}

// The streams @p given by name, with the hidden ones of @p run, which a value
// of type tau is compiled with (register_compiled_streams) and nobody names.
template <typename remap_t>
static remap_t with_hidden_streams(remap_t given, const remap_t& run) {
	for (const auto& [name, stream] : run)
		if (is_program_set_stream(name)) given.emplace(name, stream);
	return given;
}

/** @internal @copydoc interpreter::detached @endinternal */
template <NodeType node>
result<interpreter<node>> interpreter<node>::detached(
	const input_streams_remap& input_remaps,
	const output_streams_remap& output_remaps) const
{
	result<interpreter> r;
	interpreter copy(*this);
	copy.ctx.detached = true;
	copy.ctx.input_remaps = with_hidden_streams(input_remaps,
		ctx.input_remaps);
	copy.ctx.output_remaps = with_hidden_streams(output_remaps,
		ctx.output_remaps);
	copy.ctx.console_input_factory = [](const std::string&) {
		return std::make_shared<vector_input_stream>(
			std::vector<std::string>{}); };
	copy.ctx.console_output_factory = [](const std::string&) {
		return std::make_shared<silent_output_stream>(); };
	subtree_map<node, size_t> outs, ins;
	keep_run_streams(outs, ins);
	static_cast<run_streams<node>&>(copy) = {};
	TAU_TRY([[maybe_unused]] bool read, copy.rebuild_inputs(ins));
	TAU_TRY([[maybe_unused]] bool written, copy.rebuild_outputs(outs));
	TAU_TRY([[maybe_unused]] bool opened,
		copy.open_deferred_outputs(copy.outputs));
	return r.with_value(std::move(copy));
}

/** @internal @copydoc interpreter::back_at @endinternal */
template <NodeType node>
result<interpreter<node>> interpreter<node>::back_at(const interpreter& state)
	const
{
	result<interpreter> r;
	if (state.origin_ != origin_) return r.with_error(code::invalid_argument,
		"the state is of another run: a run goes back only to a state of "
		"its own or of its clones");
	interpreter next(state);
	// where this run reads and writes, and what its host set, stays
	next.ctx.detached = ctx.detached;
	next.ctx.input_remaps = with_hidden_streams(ctx.input_remaps,
		state.ctx.input_remaps);
	next.ctx.output_remaps = with_hidden_streams(ctx.output_remaps,
		state.ctx.output_remaps);
	next.ctx.console_input_factory = ctx.console_input_factory;
	next.ctx.console_output_factory = ctx.console_output_factory;
	next.announce_no_output = announce_no_output;
	next.sweeps_near_memory_limit = sweeps_near_memory_limit;
	next.m_at_last_gc = m_at_last_gc;
	subtree_map<node, size_t> outs, ins;
	state.keep_run_streams(outs, ins);
	// the streams that stay: those of this run, then those of the state
	run_streams<node>& kept = next;
	kept = *this;
	if (!state.ctx.detached) {
		auto add = [](auto& to, const auto& from) {
			to.insert(from.begin(), from.end()); };
		// a stream goes with the file it was opened from
		for (const auto& [v, id] : state.input_stream_sources)
			if (!kept.inputs.contains(v))
				kept.input_stream_sources.emplace(v, id);
		for (const auto& [v, id] : state.output_stream_sources)
			if (!kept.outputs.contains(v))
				kept.output_stream_sources.emplace(v, id);
		add(kept.inputs, state.inputs);
		add(kept.outputs, state.outputs);
	}
	TAU_TRY([[maybe_unused]] bool read, next.rebuild_inputs(ins));
	TAU_TRY([[maybe_unused]] bool written, next.rebuild_outputs(outs));
	TAU_TRY([[maybe_unused]] bool opened,
		next.open_deferred_outputs(next.outputs));
	return r.with_value(std::move(next));
}

// Whether `rep`, the report of a failed check, refutes what was checked: it
// carries an error, and each error it carries has code unsat. A check that
// gave up (code solver_error), a refusal or an internal error is no
// refutation.
inline bool report_refutes(const report& rep) {
	bool found = false;
	for (const auto& n : rep.nodes()) {
		if (!diag::is_error(n.tag)) continue;
		if (n.tag != code::unsat) return false;
		found = true;
	}
	return found;
}

// The most steps a run without a number of steps goes on for unasked while they
// read no input: its first steps (interpreter::compute_lookback_and_initial), and
// those after its input ended while a typed value waits (interpreter::run_loop).
inline constexpr int_t unasked_steps = 100;

// The step a run at @p time_point that looks @p lookback steps back first
// decides its whole specification at: their sum, made in 64 bits, or
// last_time_point when the sum is past it. interpreter::step refuses every
// step once this is last_time_point, so no step reads the time point the
// cut sum stands for.
inline int_t run_reach(int_t time_point, int_t lookback) {
	return static_cast<int_t>(std::min(
		int64_t{ time_point } + lookback, last_time_point));
}

// The code of the last error of `rep`, the error of the failed call itself
// (the errors of its parts come before it); nullopt when it has none.
inline std::optional<code> last_error_code(const report& rep) {
	std::optional<code> last;
	for (const auto& n : rep.nodes())
		if (diag::is_error(n.tag)) last = n.tag;
	return last;
}

// Checks the parts of one clause in their order: `check` gives a result for
// a part, `keep` takes each result whose part is executed, and `name` writes
// a part for the report. Returns the report that stands for the clause when
// a part fails, nullopt when every part is executable.
//
// A part whose check failed without refuting it (it gave up, say) does not
// end the search for a part that refutes the clause: the parts come in an
// order the names of the streams decide, and whether the clause is refuted
// must not depend on it. After such a part, the others are checked only for
// a refutation and are not kept. The report of a part that refutes the
// clause stands for it; failing that, the report of the first part that
// failed. It comes last, after the report of each other failed part, kept
// as a rejected candidate whose errors are warnings: that part did not
// decide the clause.
template <typename Parts, typename Check, typename Keep, typename Name>
std::optional<report> check_clause_parts(Parts&& parts, Check&& check,
	Keep&& keep, Name&& name)
{
	report out;
	auto set_aside = [&out](std::string_view part, report&& rep) {
		append_rejected_candidate(out, "the specification part did not "
			"decide its clause", part, std::move(rep));
	};
	// the first part that failed without a refutation, and its report
	std::optional<std::pair<std::string, report>> unrefuted;
	for (auto&& part : parts) {
		auto checked = check(part);
		if (checked.has_value()) {
			if (!unrefuted) keep(std::move(checked));
			continue;
		}
		if (report_refutes(checked.report())) {
			if (unrefuted) set_aside(unrefuted->first,
				std::move(unrefuted->second));
			out.append(std::move(checked).report());
			return out;
		}
		if (unrefuted) set_aside(name(part), std::move(checked).report());
		else unrefuted.emplace(name(part), std::move(checked).report());
	}
	if (!unrefuted) return std::nullopt;
	out.append(std::move(unrefuted->second));
	return out;
}

// Whether a temporal part of `fm` reads a stream at a fixed step (o1[3]).
template <NodeType node>
static bool reads_fixed_step_in_temporal_part(tref fm) {
	using tau = tree<node>;
	auto temporal = [](tref n) {
		const auto& t = tau::get(n);
		if (!t.is(tau::wff) || !t.has_child()) return false;
		const auto nt = t[0].value.nt;
		return nt == tau::wff_always || nt == tau::wff_sometimes
			|| nt == tau::wff_until || nt == tau::wff_release
			|| nt == tau::wff_weak_until || nt == tau::wff_since
			|| nt == tau::wff_trigger;
	};
	for (tref part : tau::get(fm).select_top(temporal))
		for (tref v : tau::get(part).select_top(
			is_child<node, tau::io_var>))
			if (is_io_initial<node>(v)) return true;
	return false;
}

// Where @p x first occurs in the printed @p text: the order of the text.
// A form printed with its type is found without it too; npos when absent.
template <NodeType node>
static size_t text_position(const std::string& text, const std::string& x) {
	if (x.empty()) return std::string::npos;
	if (size_t p = text.find(x); p != std::string::npos) return p;
	if (size_t colon = x.rfind(':'); colon != std::string::npos
		&& colon > 0 && x.front() != '<')
		return text.find(x.substr(0, colon));
	return std::string::npos;
}

// How a constant of name @p name is printed: `<:c>`.
template <NodeType node>
static std::string constant_text(const std::string& name) {
	return name.starts_with(":") ? "<" + name + ">" : "<:" + name + ">";
}

// The nodes of @p root in the order of its text: a node before its
// children, the children from left to right. A tree read as written (no
// construction hook run) keeps each operand where the user wrote it, so
// this order is the order of the text. Nothing a session can influence
// enters it: no printed form, no order of atoms, no tree id. A `{ }` block
// is one node, which the walk does not enter.
template <NodeType node>
static void in_text_order(tref root, const auto& visit) {
	using tau = tree<node>;
	if (!root) return;
	trefs todo{ root };
	std::unordered_set<tref> seen;
	while (!todo.empty()) {
		tref n = todo.back();
		todo.pop_back();
		if (!seen.insert(n).second) continue;
		visit(n);
		const auto& t = tau::get(n);
		for (size_t i = t.children_size(); i-- > 0; )
			todo.push_back(t.child(i));
	}
}

// The names of the uninterpreted constants of @p fm in the order they are
// first written (in_text_order), added to @p names; a `{ }` block adds the
// names its formula reads where the block stands.
template <NodeType node>
void add_constants_in_text_order(tref fm,
	std::vector<std::string>& names)
{
	using tau = tree<node>;
	in_text_order<node>(fm, [&](tref n) {
		if (is_uconst<node>(n)) {
			std::string name = tau::get(n).get_string();
			if (std::ranges::find(names, name) == names.end())
				names.push_back(std::move(name));
			return;
		}
		if constexpr (pack_has_tau_ba_v<node>) {
			const auto& t = tau::get(n);
			if (t.is(tau::bf) && t.has_child()
				&& tau::get(tau::trim(n)).is_ba_constant())
				if (tref main = unpack_tau_constant<node>(n))
					add_constants_in_text_order<node>(main, names);
		}
	});
}

// The names of the uninterpreted constants of @p texts in the order they
// are first written (add_constants_in_text_order): the order a run prints
// the values it chose, so that the same input prints the same text. A name
// only a `{ }` block reads is among them: the specification reads it, and
// an input that names it is refused while the run has no value for it.
template <NodeType node>
static std::vector<std::string> constants_in_text_order(const trefs& texts) {
	std::vector<std::string> names;
	for (tref fm : texts) add_constants_in_text_order<node>(fm, names);
	return names;
}

template <NodeType node>
static std::vector<std::string> constants_in_text_order(tref fm) {
	return constants_in_text_order<node>(fm ? trefs{ fm } : trefs{});
}

// Prints `<:c> := v` for each of @p values, in the order of @p order (the
// constants as they occur in the text), a constant @p order does not name
// after the others, by its name.
template <NodeType node>
void print_chosen_constants(
	std::vector<std::pair<htref, htref>> values,
	const std::vector<std::string>& order)
{
	using tau = tree<node>;
	auto name_of = [](const htref& c) -> std::string {
		tref u = tau::get(c->get()).find_top(is_uconst<node>);
		return u ? tau::get(u).get_string() : std::string{};
	};
	auto rank = [&](const htref& c) {
		const std::string n = name_of(c);
		auto it = std::ranges::find(order, n);
		return std::pair{ (size_t)(it - order.begin()), n };
	};
	// the choice of a compiled update value is no constant of the user's
	// (is_hidden_choice_constant_name): never shown
	std::erase_if(values, [&](const auto& cv) {
		return is_hidden_choice_constant_name(name_of(cv.first)); });
	std::ranges::stable_sort(values, [&](const auto& a, const auto& b) {
		return rank(a.first) < rank(b.first); });
	for (const auto& [c, v] : values)
		LOG_INFO << TAU_TO_STR(c->get()) << " := " << TAU_TO_STR(v->get());
}

// Whether @p fm reads a hidden choice constant of a compiled update value
// (is_hidden_choice_constant_name).
template <NodeType node>
static bool has_hidden_choice_constant(tref fm) {
	using tau = tree<node>;
	return fm && tau::get(fm).find_top([](tref n) {
		return is_uconst<node>(n) && is_hidden_choice_constant_name(
			tau::get(n).get_string()); }) != nullptr;
}

// Whether @p fm reads a hidden stream of a compiled value of type tau
// (is_program_set_stream), one whose name starts with @p prefix when given.
template <NodeType node>
static bool reads_hidden_stream(tref fm, const std::string& prefix = {}) {
	using tau = tree<node>;
	return fm && tau::get(fm).find_top([&](tref n) {
		if (!tau::get(n).is(tau::variable)
			|| !tau::get(n).child_is(tau::io_var)) return false;
		const std::string& name = get_var_name<node>(n);
		if (!is_program_set_stream(name)) return false;
		if (prefix.empty()) return true;
		// the run's own compilation: `w_ps<k>_...` and `w_ps_u<j>`
		if (prefix == "w_ps") return !name.starts_with("w_psup");
		return name.starts_with(prefix);
	}) != nullptr;
}

// The written term whose hidden name @p name is: `w_psup<n>_` for the
// streams of an update's compilation and its hidden constants
// (`<:_w_psup<n>_...>`), `w_ps` for those of the run's own term
// (`<:_w_ps_d_...>` among them).
inline std::string hidden_prefix_of(std::string name) {
	if (name.starts_with(":")) name.erase(0, 1);
	if (name.starts_with("_")) name.erase(0, 1);
	if (!name.starts_with("w_psup")) return "w_ps";
	const size_t end = name.find('_', 6);
	return end == std::string::npos ? name + "_" : name.substr(0, end + 1);
}

// The written terms whose hidden streams (is_program_set_stream) or first
// predicted values (is_hidden_prediction_constant_name) @p fm reads.
template <NodeType node>
std::set<std::string> hidden_prefixes(tref fm) {
	using tau = tree<node>;
	std::set<std::string> out;
	if (!fm) return out;
	for (tref n : tau::get(fm).select_all([](tref n) {
		const auto& t = tau::get(n);
		return (t.is(tau::variable) && t.child_is(tau::io_var))
			|| is_uconst<node>(n); }))
	{
		if (is_uconst<node>(n)) {
			const std::string& name = tau::get(n).get_string();
			if (is_hidden_prediction_constant_name(name))
				out.insert(hidden_prefix_of(name));
			continue;
		}
		const std::string& name = get_var_name<node>(n);
		if (is_program_set_stream(name)) out.insert(hidden_prefix_of(name));
	}
	return out;
}

// The clauses of @p fm that read something hidden (hidden_prefixes), cut
// as this_as_written cuts them: a top-level conjunct, or `always b` for a
// conjunct b of the body of an always conjunct. Each stands alone, without its
// right sibling, so that a clause is one node wherever the conjunction has it:
// the callers look the clauses of one formula up among those of another.
template <NodeType node>
static std::set<tref> hidden_cut_clauses(tref fm) {
	using tau = tree<node>;
	std::set<tref> out;
	if (!fm) return out;
	trefs cs;
	::idni::tau_lang::gather_top_conjuncts<node>(fm, cs);
	for (tref c : cs) {
		if (hidden_prefixes<node>(c).empty()) continue;
		if (!tau::get(c).child_is(tau::wff_always)) {
			out.insert(tau::trim_right_sibling(c));
			continue;
		}
		trefs body;
		::idni::tau_lang::gather_top_conjuncts<node>(tau::trim2(c), body);
		for (tref b : body)
			if (!hidden_prefixes<node>(b).empty())
				out.insert(tau::build_wff_always(b));
	}
	return out;
}

// The clauses of @p fm that read nothing hidden (hidden_prefixes): a
// top-level conjunct, or `always b` for a conjunct b of the body of an
// always conjunct, so that the always clauses a revision joins into one
// body or splits are found one by one. Each stands alone, as above.
template <NodeType node>
static std::set<tref> visible_cut_clauses(tref fm) {
	using tau = tree<node>;
	std::set<tref> out;
	if (!fm) return out;
	trefs cs;
	::idni::tau_lang::gather_top_conjuncts<node>(fm, cs);
	for (tref c : cs) {
		if (!tau::get(c).child_is(tau::wff_always)) {
			if (hidden_prefixes<node>(c).empty())
				out.insert(tau::trim_right_sibling(c));
			continue;
		}
		trefs body;
		::idni::tau_lang::gather_top_conjuncts<node>(tau::trim2(c), body);
		for (tref b : body)
			if (hidden_prefixes<node>(b).empty())
				out.insert(tau::build_wff_always(b));
	}
	return out;
}

// Whether @p fm reads anything a compiled union or complement adds: a
// hidden stream or a hidden choice constant. Such a formula is never
// shown to the user (hidden_free_text).
template <NodeType node>
static bool reads_hidden(tref fm) {
	return reads_hidden_stream<node>(fm)
		|| has_hidden_choice_constant<node>(fm);
}

// The text of @p fm for a message: the formula itself, unless it reads
// a hidden stream or a hidden choice constant of a compiled union or
// complement, whose names only decide realizability and are never shown;
// then a description in its place.
template <NodeType node>
static std::string hidden_free_text(tref fm) {
	if (fm && reads_hidden<node>(fm))
		return "(a specification over the streams Tau adds to decide a "
			"union or complement value, not shown)";
	return TAU_TO_STR(fm);
}

// hidden_free_text, truncated for a label of a report.
template <NodeType node>
static std::string hidden_free_message(tref fm) {
	return truncate_for_message(hidden_free_text<node>(fm));
}

// The specification a data-game provider plays (defined with
// current_spec_fm).
template <NodeType node>
static tref provider_spec_fm(const std::shared_ptr<step_provider<node>>& p);

// Takes the streams named @p names out of @p ctx: their types, entries
// and remaps.
template <NodeType node>
static void unregister_named_streams(io_context<node>& ctx,
	const std::vector<std::string>& names)
{
	if (names.empty()) return;
	auto named = [&](const auto& kv) {
		return std::ranges::find(names,
			get_var_name<node>(kv.first->get())) != names.end();
	};
	std::erase_if(ctx.types, named);
	std::erase_if(ctx.inputs, named);
	std::erase_if(ctx.outputs, named);
	for (const auto& n : names) {
		ctx.input_remaps.erase(n);
		ctx.output_remaps.erase(n);
	}
}

// Makes the context of a run the session's while a call of the run works, and
// puts the session back after it. A call reads streams by name against the
// session: an update, a rule given to an input, the game solved again after a
// revision or a reset. They are the streams of the run, with its types, among
// them the hidden ones of the values of type tau it plays as compiled
// specifications (is_program_set_stream). So what a run does depends on
// nothing another run or question of the process did, and two runs can give one
// stream two types. Nothing happens inside another call of the same run, nor
// when the session has the streams of the run already.
template <NodeType node>
class run_session_scope {
public:
	explicit run_session_scope(const io_context<node>& run) {
		auto& defs = definitions<node>::instance();
		io_context<node>& session = *defs.get_io_context();
		auto same = [](const auto& a, const auto& b) {
			return a.size() == b.size() && std::equal(a.begin(), a.end(),
				b.begin(), [](const auto& x, const auto& y) {
					return x.first->get() == y.first->get()
						&& x.second == y.second; });
		};
		if (same(session.types, run.types)
			&& same(session.inputs, run.inputs)
			&& same(session.outputs, run.outputs)) return;
		put_back.emplace();
		session = run;
		defs.set_global_scope({});
	}
	run_session_scope(const run_session_scope&) = delete;
	run_session_scope& operator=(const run_session_scope&) = delete;
private:
	std::optional<definitions_scope<node>> put_back;
};

// @p fm with each constant of @p chosen at its value; @p read gets the
// constants @p fm held.
template <NodeType node>
tref read_chosen_constants(tref fm, const assignment<node>& chosen,
	std::vector<std::pair<tref, tref>>* read = nullptr)
{
	using tau = tree<node>;
	assignment<node> held;
	for (const auto& [c, v] : chosen) {
		tref constant = c;
		if (!tau::get(fm).find_top([&](tref n) {
			return tau::subtree_equals(n, constant); })) continue;
		held.emplace(c, v);
		if (read) read->emplace_back(c, v);
	}
	return held.empty() ? fm : rewriter::replace<node>(fm, held);
}

// The constants @p fm reads, as `bf` nodes, inside the tau constants it
// holds too, each once.
template <NodeType node>
trefs constants_deep(tref fm) {
	using tau = tree<node>;
	trefs out;
	auto add = [&](tref v) {
		if (std::ranges::none_of(out, [&](tref w) {
			return tau::subtree_equals(v, w); })) out.push_back(v);
	};
	for (tref b : tau::get(fm).select_all([](tref n) {
		const auto& t = tau::get(n);
		return t.is(tau::bf) && t.child_is(tau::variable)
			&& tau::get(tau::trim(n)).child_is(tau::uconst_name); }))
		add(b);
	if constexpr (pack_has_tau_ba_v<node>)
		for (tref b : tau::get(fm).select_all([](tref n) {
			const auto& t = tau::get(n);
			return t.is(tau::bf) && t.has_child()
				&& tau::get(tau::trim(n)).is_ba_constant(); }))
			if (tref main = unpack_tau_constant<node>(b))
				for (tref v : constants_deep<node>(main)) add(v);
	return out;
}

// Gives each stream the formulas @p fms name and @p ctx knows no type of the
// type it has in them: one namespace of streams, one type per stream, whether
// the formula, a constant of type tau or a declaration without a type names
// the stream first. The streams of the formulas themselves come first, then
// those of the constants of type tau in them, at any depth: a constant can
// name a stream of the run before the update it carries is played, and until
// then the stream has the type the constant was read with, as if that were
// written there. Constants read apart (a stored formula, a definition) can
// type one stream differently: then its type is left to the update played
// first. The types are checked where they meet (check_stream_types).
template <NodeType node>
static void take_stream_types(io_context<node>& ctx, const trefs& fms) {
	using tau = tree<node>;
	auto each_typed_stream = [&ctx](tref fm, auto&& f) {
		for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>)) {
			const size_t type = tau::get(v).get_ba_type();
			const std::string& name = get_var_name<node>(v);
			// the root of a tuple stream has no type of its own
			// (update_types)
			if (type && !is_reserved_stream_name(name)
				&& !ctx.adt_streams.contains(dict(name))) f(v, type);
		}
	};
	for (tref fm : fms) each_typed_stream(fm, [&](tref v, size_t type) {
		ctx.take_type(v, type); });
	if constexpr (pack_has_tau_ba_v<node>) {
		// 0 for a stream that two constants type differently
		subtree_map<node, size_t> held;
		std::set<tref> read;
		trefs todo = fms;
		while (!todo.empty()) {
			const tref fm = todo.back();
			todo.pop_back();
			for (tref b : tau::get(fm).select_all([](tref n) {
				const auto& t = tau::get(n);
				return t.is(tau::bf) && t.has_child()
					&& tau::get(tau::trim(n)).is_ba_constant(); }))
			{
				const tref main = read.insert(b).second
					? unpack_tau_constant<node>(b) : nullptr;
				if (!main) continue;
				each_typed_stream(main, [&](tref v, size_t type) {
					auto [it, fresh] = held.emplace(
						canonize<node>(v), type);
					if (!fresh && it->second != type) it->second = 0;
				});
				todo.push_back(main);
			}
		}
		for (const auto& [v, type] : held)
			if (type) ctx.take_type(v, type);
	}
}

// A constant of the run (named in @p run_names) that an input reaches
// through a definition of the session; nullptr when there is none.
// - A constant of the run its parsed value @p value names that its text as
//   written (@p as_written; nullptr when the text names no constant) does
//   not: a call brought it.
// - The definitions of the session it calls (in @p as_written, else in
//   @p value), inside its blocks too, and those they call in turn, matched
//   by name: one whose body names a constant of the run. A call in the
//   parsed value is not yet expanded (the step applies the definitions).
//   The input's own local definitions are not told apart from the
//   session's ones of the same name (such an input is refused).
template <NodeType node>
tref constant_through_a_definition(tref as_written, tref value,
	const std::vector<std::string>& run_names)
{
	using tau = tree<node>;
	if (run_names.empty()) return nullptr;
	auto name_of = [](tref c) {
		tref u = tau::get(c).find_top(is_uconst<node>);
		return u ? tau::get(u).get_string() : std::string{};
	};
	auto of_run = [&](const std::string& name) {
		return !name.empty() && std::ranges::find(run_names, name)
			!= run_names.end();
	};
	if (value) {
		std::vector<std::string> written;
		if (as_written)
			for (tref c : constants_deep<node>(as_written))
				written.push_back(name_of(c));
		for (tref c : constants_deep<node>(value))
			if (const std::string n = name_of(c); of_run(n)
				&& std::ranges::find(written, n) == written.end())
				return c;
	}
	const auto defs = definitions<node>::instance().get_sym_defs();
	if (defs.empty()) return nullptr;
	std::vector<size_t> called;
	trefs todo;
	if (tref start = as_written ? as_written : value) todo.push_back(start);
	while (!todo.empty()) {
		tref fm = todo.back();
		todo.pop_back();
		trefs refs = tau::get(fm).select_all(is<node, tau::ref>);
		if constexpr (pack_has_tau_ba_v<node>)
			for (tref b : tau::get(fm).select_all([](tref n) {
				const auto& t = tau::get(n);
				return t.is(tau::bf) && t.has_child()
					&& tau::get(tau::trim(n)).is_ba_constant(); }))
				if (tref main = unpack_tau_constant<node>(b))
					todo.push_back(main);
		for (tref ref : refs) {
			const size_t name = get_rr_sig<node>(ref).name;
			if (std::ranges::find(called, name) != called.end()) continue;
			called.push_back(name);
			for (const auto& [head, body] : defs) {
				// a session head is the rec_relation's first child,
				// `wff` > `wff_ref` > `ref` (or the bf form)
				tref h = head->get();
				while (h && !tau::get(h).is(tau::ref))
					h = tau::get(h).children_size() == 1
						? tau::get(h).first() : nullptr;
				if (!h || get_rr_sig<node>(h).name != name) continue;
				for (tref c : constants_deep<node>(body->get()))
					if (of_run(name_of(c))) return c;
				todo.push_back(body->get());
			}
		}
	}
	return nullptr;
}

// The tau constant @p b with @p main in place of its main formula and its
// own local definitions kept; nullptr when @p b holds no tau constant.
// Packed from the main alone, a call of a local definition lost its rule:
// the input `p(x:sbf) := T. p(<:c>:sbf).` read at <:c> := 0 was `p(0)`
// with no definition, and the step found no solution.
template <NodeType node>
static tref tau_constant_with_main(tref b, tref main) {
	using tau = tree<node>;
	const auto& c = tau::get(tau::trim(b));
	if (!c.is_ba_constant()) return nullptr;
	auto cst = c.get_ba_constant();
	std::optional<decltype(cst)> out;
	std::visit([&](const auto& x) {
		using BA = std::decay_t<decltype(x)>;
		if constexpr (is_tau_ba_v<BA>)
			out.emplace(std::in_place_type<BA>,
				BA(x.nso_rr.rec_relations, main));
	}, cst);
	if (!out) return nullptr;
	// the `bf` around a literal of an expression has no type of its own
	return build_bf_ba_constant<node>(*out,
		get_ba_type_id<node>(tau_type<node>()));
}

// The term of the tau constant @p b when its value is an expression over
// literals (tau_ba_detail::is_expression): a `bf` over the literals, as
// written; nullptr for a literal (the bare `1` or `0` of a term among
// them) and for anything else.
template <NodeType node>
static tref tau_expression_term(tref b) {
	using tau = tree<node>;
	tref c = tau::get(b).is(tau::bf) ? tau::trim(b) : b;
	if (!c || !tau::get(c).is_ba_constant()
		|| tau::get(c).get_ba_constant_id() == 0) return nullptr;
	tref term = nullptr;
	std::visit([&](const auto& x) {
		using BA = std::decay_t<decltype(x)>;
		if constexpr (is_tau_ba_v<BA>)
			if (x.is_term_form() && x.term && x.term->get())
				term = x.term->get();
	}, tau::get(c).get_ba_constant());
	// the bare constant `1` or `0` of a term is the literal T or F
	if (term) {
		const auto& t = tau::get(term);
		if (t.equals_1() || t.equals_0() || t.equals_T() || t.equals_F())
			return nullptr;
	}
	return term;
}

// The tau constant @p b, an expression (tau_expression_term), with @p term
// over literals in place of its own: one constant again, as every value of a
// run is, and not the term. nullptr when @p term is no such term.
template <NodeType node>
static tref tau_constant_with_term(tref b, tref term) {
	using tau = tree<node>;
	auto cst = tau::get(tau::trim(b)).get_ba_constant();
	std::optional<decltype(cst)> out;
	std::visit([&](const auto& x) {
		using BA = std::decay_t<decltype(x)>;
		if constexpr (is_tau_ba_v<BA>) {
			auto v = tau_with_term(x, term);
			if (v.has_value())
				out.emplace(std::in_place_type<BA>, v.value());
			else note_pending_failure(std::move(v));
		}
	}, cst);
	if (!out) return nullptr;
	return build_bf_ba_constant<node>(*out,
		get_ba_type_id<node>(tau_type<node>()));
}

// @p fm with each constant of @p chosen at its value, inside the tau
// constants (`{ }` blocks) it holds too: a block is a value of the run,
// and the run has one value of each constant. A block keeps its local
// definitions (tau_constant_with_main).
template <NodeType node>
tref read_chosen_constants_deep(tref fm,
	const assignment<node>& chosen)
{
	using tau = tree<node>;
	tref out = read_chosen_constants<node>(fm, chosen);
	if constexpr (pack_has_tau_ba_v<node>) {
		subtree_map<node, tref> changes;
		for (tref b : tau::get(out).select_all([](tref n) {
			const auto& t = tau::get(n);
			return t.is(tau::bf) && t.has_child()
				&& tau::get(tau::trim(n)).is_ba_constant(); }))
		{
			tref main = unpack_tau_constant<node>(b);
			if (!main) continue;
			// An expression (a union, a complement, ... of literals) is
			// read literal by literal, in its term: its main is only the
			// formula combination of its literals, another set, and a
			// constant with that main would be a literal.
			if (tref term = tau_expression_term<node>(b)) {
				tref inner = read_chosen_constants_deep<node>(term, chosen);
				if (inner == term) continue;
				if (tref with = tau_constant_with_term<node>(b, inner))
					changes.emplace(b, with);
				continue;
			}
			tref inner = read_chosen_constants_deep<node>(main, chosen);
			if (inner == main) continue;
			if (tref with = tau_constant_with_main<node>(b, inner))
				changes.emplace(b, with);
		}
		if (!changes.empty()) out = rewriter::replace<node>(out, changes);
	}
	return out;
}

template <NodeType node>
tref read_chosen_constants(tref fm,
	const std::vector<std::pair<htref, htref>>& chosen)
{
	assignment<node> values;
	for (const auto& [c, v] : chosen) values.emplace(c->get(), v->get());
	return read_chosen_constants<node>(fm, values);
}

// The value a constant of type @p tid gets when nothing asks for another:
// the type's own zero constant ({0} of a dense order, which has no Boolean
// bottom among its points), else its 0.
template <NodeType node>
static tref typed_default_constant(size_t tid) {
	if (tref z = pack_zero_constant<node>(tid)) return z;
	return build_bf_f_type<node>(tid);
}

// The constants @p fm reads, each once, as `bf` nodes over their typed
// names, in the order they first occur in @p fm.
template <NodeType node>
trefs constants_of(tref fm) {
	using tau = tree<node>;
	trefs out;
	if (!fm) return out;
	for (tref b : tau::get(fm).select_all([](tref n) {
		const auto& t = tau::get(n);
		return t.is(tau::bf) && t.child_is(tau::variable)
			&& tau::get(tau::trim(n)).child_is(tau::uconst_name); }))
		if (std::ranges::none_of(out, [&](tref c) {
			return tau::subtree_equals(c, b); })) out.push_back(b);
	return out;
}

// A tau constant (`{ }` block) of @p fm whose formula reads an
// uninterpreted constant, at any depth; nullptr when none does. With
// @p names, only a constant of one of these names counts.
template <NodeType node>
tref block_reading_constant(tref fm,
	const std::vector<std::string>* names)
{
	using tau = tree<node>;
	if (!fm) return nullptr;
	if constexpr (pack_has_tau_ba_v<node>) {
		auto counts = [&](tref n) {
			return is_uconst<node>(n) && (!names || std::ranges::find(
				*names, tau::get(n).get_string()) != names->end());
		};
		for (tref b : tau::get(fm).select_all([](tref n) {
			const auto& t = tau::get(n);
			return t.is(tau::bf) && t.has_child()
				&& tau::get(tau::trim(n)).is_ba_constant(); }))
		{
			tref main = unpack_tau_constant<node>(b);
			if (!main) continue;
			if (tau::get(main).find_top(counts)
				|| block_reading_constant<node>(main, names)) return b;
		}
	}
	return nullptr;
}

// The texts the values of the constants are chosen from, as the user wrote
// them and in the order written: the specification of the run before any
// construction hook or normalization read it (the REPL's run, a
// specification file, the API's string entry), for a history reference
// the commands the entry came from, for an update the update as given.
// Their order of constants and of written values makes the choice a
// function of the text, and a `{ }` block that reads a constant is still
// in them (block_reading_constant).
template <NodeType node>
inline thread_local trefs constant_choice_texts{};

template <NodeType node>
struct constant_choice_text_scope {
	trefs outer = constant_choice_texts<node>;
	// The text as the user wrote it wins: an outer scope (the caller that
	// has the specification before it is folded) is kept, and an inner
	// one only fills in when there is none.
	explicit constant_choice_text_scope(trefs texts, bool as_written = false) {
		std::erase(texts, nullptr);
		if (!texts.empty()
			&& (as_written || constant_choice_texts<node>.empty()))
			constant_choice_texts<node> = std::move(texts);
	}
	explicit constant_choice_text_scope(tref text, bool as_written = false)
		: constant_choice_text_scope(text ? trefs{ text } : trefs{},
			as_written) {}
	constant_choice_text_scope(const constant_choice_text_scope&) = delete;
	constant_choice_text_scope& operator=(
		const constant_choice_text_scope&) = delete;
	~constant_choice_text_scope() {
		constant_choice_texts<node> = std::move(outer);
	}
};

// The first `{ }` block of @p spec, the specification as it reaches the
// run, that still reads an uninterpreted constant; nullptr when none does.
// A block whose condition on its constants is given was replaced by that
// condition when its comparison was built (wff_eq, wff_neq:
// tau_one_condition, tau_zero_condition): it is gone from @p spec, the
// constants it read are read outside any block, and choose_constant_values
// reads the condition with the rest (`{ <:c>:sbf != 0 }:tau != 0` is
// `<:c>:sbf != 0`). A block that is left reads a constant whose condition is
// not given, one with streams that is nonempty for some values only: a
// value chosen without it could break the block's requirement.
// The constants are all those @p spec reads, inside its blocks too
// (constants_in_text_order), unlike the named-values branch's check of a
// block the run holds the constant of: here a constant is one symbol even
// when only blocks read it, and two left blocks that read it, each decided
// inside a step with the constant free (run_values_scope), could take it at
// two values.
template <NodeType node>
static tref block_left_reading_constant(tref spec) {
	const std::vector<std::string> names =
		constants_in_text_order<node>(spec);
	if (names.empty()) return nullptr;
	if (tref b = block_reading_constant<node>(spec, &names)) return b;
	return nullptr;
}

// THE ONE PLACE a run chooses the values of its uninterpreted constants:
// at setup from the condition the game is won for or some clause of a
// safety specification is executable under (make_interpreter), and for a
// part of a revision from its constraints (get_executable_spec).
//
// The values are the least model of @p cond (Ohad's suggestion, 3
// December: solve, not search; the rule for which model, 6 December, taken
// by default and open to him), lexicographic over the constants in the
// order they first appear in the text of the run as written
// (constant_choice_texts: the run as typed, the texts its history entries
// came from, or an update's own text), a constant the text does not show
// after them by its name. Each constant in turn takes the least value of
// its type with which @p cond stays satisfiable, given the values taken
// before it:
// - a bitvector: the least number (found by satisfiability of `c <= k`,
//   doubling k and then halving the interval; from 2^63 on, bit by bit
//   from the top, at any width);
// - a rational (a dense order): the simplest point (the least
//   denominator, then the least magnitude) of the values c can take with
//   the constants after it still free: the endpoints of the constants of
//   the condition cut the order into cells, every point of a cell gives the
//   condition the same truth, and the first cell's point, simplest first,
//   with which the condition stays satisfiable is that point
//   (pack_dense_order_candidates);
// - sbf, tau and every other type, which have no order of their values:
//   the type's zero; when the zero does not meet @p cond, the first value
//   in a fixed order that reads only the condition: the atoms of the
//   type's constants in it (sbf: their variables), else those constants,
//   sorted by their printed form, cut the type into rows (minterms), and
//   the values are ordered as their rows are read, first atom first, its
//   positive side first, a row left out before it is taken in. That order
//   extends the Boolean order, and over sbf's atoms it is the canonical
//   order of sbf values (sbf_canonical_compare). The first union of rows
//   that meets @p cond is taken; when none meets it, the rows are cut in
//   two by a splitter of each, and the first union of the cut rows is
//   taken. The rows are searched lazily, a block at a time, with no cap
//   on the atoms: the command's time and memory limits bound the work.
//   A value the solver gives is taken only when @p cond leaves the
//   constant that one value, which is then the least; where the search
//   does not decide and the value is not forced, the run is refused.
// A constant @p cond does not read takes the type's zero ({0} of a dense
// order). The values are then checked: @p cond with all of them in it
// must be true. No form a session prints or orders decides a value. Where
// Tau cannot decide whether a value meets @p cond, the run is refused
// (UNKNOWN), never given another value.
// When no values of the constants meet @p cond, the error has code unsat:
// a refutation. A solver that gives up passes its own error on, and a
// state the steps above rule out is an internal error; neither is unsat.
template <NodeType node>
result<std::vector<std::pair<htref, htref>>> choose_constant_values(
	tref cond, const trefs& constants)
{
	using tau = tree<node>;
	result<std::vector<std::pair<htref, htref>>> r;
	auto present = [](tref fm, tref c) {
		return fm && tau::get(fm).find_top([&](tref n) {
			return tau::subtree_equals(n, c); }) != nullptr;
	};
	auto name_of = [](tref c) {
		tref u = tau::get(c).find_top(is_uconst<node>);
		return u ? tau::get(u).get_string() : TAU_TO_STR(c);
	};
	// the name of @p c in a message: a hidden choice constant of a compiled
	// value of type tau is described, never named
	auto shown_name = [&](tref c) -> std::string {
		if (has_hidden_choice_constant<node>(c))
			return "(a value Tau chooses to decide a value of type tau, "
				"not shown)";
		return name_of(c);
	};
	trefs order;
	auto add = [&](tref c) {
		if (std::ranges::none_of(order, [&](tref o) {
			return tau::subtree_equals(o, c); })) order.push_back(c);
	};
	for (tref c : constants) add(c);
	for (tref c : constants_of<node>(cond)) add(c);
	// the constants in the order they first appear in the text, a constant
	// the text does not show after them, by its name
	const std::vector<std::string> text_order =
		constants_in_text_order<node>(constant_choice_texts<node>);
	auto rank = [&](tref c) {
		const std::string n = name_of(c);
		auto it = std::ranges::find(text_order, n);
		return std::pair{ (size_t)(it - text_order.begin()), n };
	};
	std::ranges::stable_sort(order, [&](tref x, tref y) {
		return rank(x) < rank(y); });
	auto as_bf = [](tref n) {
		return tau::get(n).is(tau::bf) ? n : tau::get(tau::bf, n);
	};
	const solver_options options = {
		.splitter_one = node::ba::splitter_one(tau_type<node>()),
		.mode = solver_mode::general
	};
	// The questions the normalizer left to the closed decision below: an
	// error of the refusal, a rejected candidate of the values chosen.
	report closed_why;
	bool closed_asked = false;
	// Whether @p fm is satisfiable; nullopt when Tau cannot decide it. A
	// quantifier the normalizer leaves standing (the condition of the data
	// game's regions that hold the constants rigid) is decided, closed over
	// the constants, by the owner of its type, as that game decided it.
	auto sat = [&](tref fm) -> std::optional<bool> {
		auto s = is_non_temp_nso_satisfiable<node>(fm);
		if (s.has_value()) return s.value();
		closed_asked = true;
		closed_why.append(std::move(s).report());
		return decide_closed_formula<node>(
			close_over_constants<node>(fm, true), closed_why);
	};
	// the questions the closed decision decided, after the normalizer
	// failed on them: rejected candidates of a decision
	auto fold_closed = [&] {
		if (!closed_asked) return;
		append_rejected_candidate(r, "the normalizer, which leaves a "
			"quantifier of the condition standing", hidden_free_text<node>(cond),
			std::move(closed_why));
		closed_why.clear();
		closed_asked = false;
	};
	auto with = [](tref fm, tref c, tref v) {
		return rewriter::replace<node>(fm,
			subtree_map<node, tref>{ { c, v } });
	};
	auto refused = [&](tref c, const std::string& why) {
		r.append(std::move(closed_why));
		return r.with_error(code::solver_error,
			"UNKNOWN: " + why + "; the run is refused",
			{{label::value, shown_name(c)}});
	};
	auto undecided = [&](tref c) {
		return refused(c, "whether a value of an uninterpreted constant "
			"meets the condition it is chosen from could not be decided");
	};
	// a bitvector type, by its name (`:bv[n]`, the colon is optional), or
	// one that reads its bits as signed numbers (`:int[n]`)
	auto is_bitvector = [](size_t tid) {
		auto n = get_ba_type_name<node>(tid);
		if (!n.has_value()) return false;
		std::string_view v = n.value();
		if (v.starts_with(":")) v.remove_prefix(1);
		return v.starts_with("bv") || v.starts_with("int[");
	};
	// the value of @p c in a model of @p fm that the solver gives;
	// nullptr, with the solver's report in @p why, when it gives none
	auto solved_value = [&](tref fm, tref c, report& why) -> tref {
		auto solved = solve<node>(fm, options);
		if (!solved.has_value()) {
			why = std::move(solved).report();
			return nullptr;
		}
		for (const auto& [k, v] : solved.value())
			if (tau::subtree_equals(as_bf(k), c)) return as_bf(v);
		// A model that leaves c out holds for every value of c, zero
		// among them; it is asked for only when zero does not meet fm.
		why.error(code::internal_error, "the solver's model of the "
			"condition has no value of the uninterpreted constant");
		return nullptr;
	};
	subtree_map<node, tref> model;
	tref cur = cond ? cond : tau::_T();
	if (!tau::get(cur).equals_T()) {
		auto some = sat(cur);
		if (!some) r.append(std::move(closed_why));
		if (!some) return r.with_error(code::solver_error,
			"UNKNOWN: whether some values of the uninterpreted constants "
			"meet the condition they are chosen from could not be "
			"decided; the run is refused");
		// decided: no values meet it, a refutation
		if (!*some) {
			fold_closed();
			return r.with_error(code::unsat,
				"no values of the uninterpreted constants meet the "
				"condition they are chosen from");
		}
	}
	// The least value of a constant of a type with no order of its own
	// (sbf, tau) is read over the generators of its type in cur: the atoms
	// of the type's constants there (pack_constant_atoms: sbf's variables),
	// else the constants themselves, sorted by their printed form, so that
	// they depend on cur alone, never on what the session saw before.
	// Their rows (minterms) are read first generator first, its positive
	// side first. There is no cap on the generators: the search below
	// reads the rows lazily, a block of rows at a time, and polls the
	// command's limits (check_limits), which bound its work.
	auto reduce = [&](tref t) -> tref {
		auto red = bf_reduce_canonical<node>()(t);
		if (red.has_value()) return red.value();
		closed_why.append(std::move(red).report());
		return nullptr;
	};
	auto generators = [&](size_t tid) {
		trefs gs;
		auto add_gen = [&](tref g) {
			if (std::ranges::none_of(gs, [&](tref o) {
				return tau::subtree_equals(o, g); })) gs.push_back(g);
		};
		for (tref k : tau::get(cur).select_all([&](tref n) {
			const auto& t = tau::get(n);
			if (!t.is(tau::bf) || !t.has_child()) return false;
			const auto& v = tau::get(tau::trim(n));
			return v.is_ba_constant() && v.get_ba_type() == tid; }))
		{
			if (auto atoms = pack_constant_atoms<node>(tid, k))
				for (tref a : *atoms) add_gen(a);
			else add_gen(k);
		}
		return atomless_stable_sort<node>(std::move(gs));
	};
	// A block of rows: the conjunction p of literals of the first j
	// generators, which holds the rows that extend it. The blocks of the
	// generators' tree, read left (positive) child first, hold the rows in
	// their order, each block a run of consecutive rows.
	using block = std::pair<tref, size_t>;
	// The first value of c, in the lexicographic order of the rows of
	// @p gs (a row left out before it is taken in), that is a union of
	// rows and meets cur; nullptr when no union of the rows meets cur;
	// nullopt when a question is undecided or a value does not reduce.
	// The order extends the Boolean order, so a least value is the first;
	// over sbf's atoms it is the canonical order of sbf values
	// (sbf_canonical_compare).
	//
	// A depth-first search over the blocks in their order, with
	// backtracking. A block is left out first (c & p = 0) when cur, with
	// the blocks decided before it, stays satisfiable without it; when
	// that branch has no completion, the block is taken in: a row (j =
	// gs.size()) as a whole (c' & p = 0), a larger block as not empty
	// (c & p != 0) and cut in two by its next generator, whose halves are
	// read in turn. The first branch that decides every block is the
	// least: the branches are tried in the lexicographic order of the
	// rows' choices (a block left out is the least choice of its rows; of
	// the others, those that leave out its left half come first), and a
	// branch is cut only when no value at all, a union of rows or not,
	// meets cur with its choices, so no union is lost. When every block
	// is decided, c is that union (the blocks cover 1), and the value
	// meets cur, which the satisfiability of each choice kept. Each
	// branch builds only its own blocks, never the whole set of rows.
	auto least_union = [&](tref c, size_t tid, const trefs& gs)
		-> std::optional<tref>
	{
		const size_t n = gs.size();
		auto off = [&](tref m) {
			return tau::build_bf_eq_0(tau::build_bf_and(c, m)); };
		auto on = [&](tref m) {
			return tau::build_bf_eq_0(tau::build_bf_and(
				tau::build_bf_neg(c), m)); };
		tref fixed = cur;
		tref v = tau::_0(tid);
		std::vector<block> pending{ { tau::_1(tid), 0 } };
		// a block left out, to be taken in when that has no completion
		struct choice {
			tref fixed, v;
			std::vector<block> pending;
			tref p;
			size_t j;
		};
		std::vector<choice> trail;
		// takes the block p of depth j in; false when no value meets cur
		// so, nullopt when that is undecided
		auto take_in = [&](tref p, size_t j) -> std::optional<bool> {
			if (j == n) {
				tref taken = tau::build_wff_and(fixed, on(p));
				auto ok = sat(taken);
				if (ok && *ok) {
					fixed = taken;
					v = tau::build_bf_or(v, p);
				}
				return ok;
			}
			// A block that every value meeting cur with the choices
			// holds whole (c' & p != 0 unsatisfiable) is taken in whole,
			// uncut: cut, no nonzero half of it could be left out, each
			// would be taken in, and so every row of it, with no choice
			// left to come back to; the value and the choices to come
			// back to are the same, with fewer questions.
			auto part = sat(tau::build_wff_and(fixed, tau::build_bf_neq_0(
				tau::build_bf_and(tau::build_bf_neg(c), p))));
			if (part && !*part) {
				v = tau::build_bf_or(v, p);
				return true;
			}
			tref some = tau::build_wff_and(fixed, tau::build_bf_neq_0(
				tau::build_bf_and(c, p)));
			auto ok = sat(some);
			if (ok && *ok) {
				fixed = some;
				// the right half after the left one
				pending.emplace_back(tau::build_bf_and(p,
					tau::build_bf_neg(gs[j])), j + 1);
				pending.emplace_back(tau::build_bf_and(p, gs[j]), j + 1);
			}
			return ok;
		};
		for (;;) {
			check_limits();
			if (pending.empty()) {
				if (tref reduced = reduce(v)) return reduced;
				return std::nullopt;
			}
			auto [b, j] = pending.back();
			pending.pop_back();
			tref p = reduce(b);
			if (!p) return std::nullopt;
			if (tau::get(p).equals_0()) continue;
			tref left_out = tau::build_wff_and(fixed, off(p));
			auto ok = sat(left_out);
			if (!ok) return std::nullopt;
			if (*ok) {
				trail.push_back({ fixed, v, pending, p, j });
				fixed = left_out;
				continue;
			}
			auto in = take_in(p, j);
			if (!in) return std::nullopt;
			// no value takes the block in either: back to the last block
			// left out, which is then taken in
			while (!*in) {
				check_limits();
				if (trail.empty()) return std::optional<tref>(nullptr);
				choice back = std::move(trail.back());
				trail.pop_back();
				fixed = back.fixed;
				v = back.v;
				pending = std::move(back.pending);
				in = take_in(back.p, back.j);
				if (!in) return std::nullopt;
			}
		}
	};
	// A splitter of each row of @p gs, joined: with it as one more
	// generator, every row is cut in two, and in an atomless type some
	// union of the cut rows meets a satisfiable cur (a value meets cur as
	// each value of the same part, empty, whole or cut, of each row does).
	// The rows are read in their order, a block that reduces to 0 not cut
	// further. nullptr when a row has no splitter or does not reduce.
	auto splitter_of_rows = [&](const trefs& gs, size_t tid) -> tref {
		tref s = tau::_0(tid);
		std::vector<block> pending{ { tau::_1(tid), 0 } };
		while (!pending.empty()) {
			check_limits();
			auto [b, j] = pending.back();
			pending.pop_back();
			tref m = reduce(b);
			if (!m) return nullptr;
			if (tau::get(m).equals_0()) continue;
			if (j < gs.size()) {
				pending.emplace_back(tau::build_bf_and(m,
					tau::build_bf_neg(gs[j])), j + 1);
				pending.emplace_back(tau::build_bf_and(m, gs[j]), j + 1);
				continue;
			}
			tref x = nullptr;
			if (tau::get(m).equals_1())
				x = node::ba::splitter_one(get_ba_type_tree<node>(tid));
			else {
				auto sp = atomless_bad_splitter<node>(m);
				if (!sp.has_value()) {
					closed_why.append(std::move(sp).report());
					return nullptr;
				}
				x = sp.value();
			}
			if (!x) return nullptr;
			s = tau::build_bf_or(s, x);
		}
		return reduce(s);
	};
	for (tref c : order) {
		const size_t tid = tau::get(c).get_ba_type();
		tref zero = typed_default_constant<node>(tid);
		tref value = nullptr;
		// whether the zero of the type meets the condition
		std::optional<bool> zero_meets = false;
		if (zero && present(cur, c)) zero_meets = sat(with(cur, c, zero));
		if (!zero_meets) return undecided(c);
		if (!present(cur, c)) value = zero;
		else if (is_bitvector(tid)) {
			// The least number: c <= lo is unsatisfiable, c <= hi is not.
			// The numbers are those of the bits read unsigned, in every
			// type over them: in int[n] the numbers from 0 up come first,
			// then the negative ones from the least.
			const auto unsigned_type = pack_type_of_reading<node>(tid, false,
				static_cast<unsigned short>(pack_modular_width<node>(tid)));
			auto as_bits = [&](tref x) {
				return unsigned_type && *unsigned_type != tid
					? build_bf_cast<node>(x, *unsigned_type) : x;
			};
			auto at_most_bound = [&](tref kv) -> std::optional<bool> {
				if (!kv) return std::nullopt;
				return sat(tau::build_wff_and(cur,
					tau::build_bf_lteq(as_bits(c), as_bits(kv))));
			};
			auto at_most = [&](size_t k) {
				return at_most_bound(pack_value_constant<node>(tid, k));
			};
			if (*zero_meets) value = zero;
			else {
				size_t lo = 0, hi = 1;
				bool wide = false;
				for (;;) {
					auto ok = at_most(hi);
					if (!ok) return refused(c, "the least value of a "
						"bitvector constant could not be found");
					if (*ok) break;
					lo = hi;
					if (hi > (SIZE_MAX >> 1)) { wide = true; break; }
					hi = hi * 2 + 1;
				}
				if (!wide) {
					while (hi - lo > 1) {
						const size_t mid = lo + (hi - lo) / 2;
						auto ok = at_most(mid);
						if (!ok) return refused(c, "the least value of "
							"a bitvector constant could not be found");
						(*ok ? hi : lo) = mid;
					}
					value = pack_value_constant<node>(tid, hi);
				} else {
					// 2^63 or more: bit by bit from the top, each bound
					// written in hexadecimal (`#x`), at any width. Bit i
					// of the least value is clear when c <= (the bits
					// found above i, bit i clear, every bit below set).
					const size_t w = pack_modular_width<node>(tid);
					auto bound = [&](const std::vector<bool>& bits)
						-> tref
					{
						std::string hex;
						for (size_t d = (bits.size() + 3) / 4; d-- > 0; ) {
							unsigned x = 0;
							for (size_t j = 0; j < 4; ++j)
								if (4 * d + j < bits.size()
									&& bits[4 * d + j]) x |= 1u << j;
							if (hex.empty() && x == 0 && d > 0) continue;
							hex += "0123456789abcdef"[x];
						}
						auto k = tau::get_ba_constant("#x" + hex,
							get_ba_type_tree<node>(tid));
						if (!k.has_value() || !k.value()) return nullptr;
						return as_bf(k.value());
					};
					// a bitvector type has a width
					if (!w) return r.with_error(code::internal_error,
						"a bitvector type of an uninterpreted constant "
						"has no width", {{label::value, shown_name(c)}});
					std::vector<bool> bits(w, false);
					for (size_t i = w; i-- > 0; ) {
						std::vector<bool> b = bits;
						for (size_t j = 0; j < i; ++j) b[j] = true;
						auto ok = at_most_bound(bound(b));
						if (!ok) return refused(c, "the least value of "
							"a bitvector constant could not be found");
						if (!*ok) bits[i] = true;
					}
					value = bound(bits);
				}
			}
		} else if (pack_type_is_dense_order<node>(tid)) {
			// the simplest point of the values c can take, the constants
			// after it still free: the first candidate, simplest first,
			// with which the condition stays satisfiable. Every cell is
			// listed: only an endpoint left named or inexact, which type
			// inference rules out (a named point is a constant symbol by
			// then), or a dense order without a lister gives no list.
			auto candidates = pack_dense_order_candidates<node>(tid, cur);
			if (!candidates) return r.with_error(code::internal_error,
				"the points a constant of a dense order can take were "
				"not listed", {{label::value, shown_name(c)}});
			for (tref p : *candidates) {
				auto ok = sat(with(cur, c, p));
				if (!ok) return undecided(c);
				if (*ok) { value = p; break; }
			}
		} else if (*zero_meets) value = zero;
		else if (pack_type_is_equality_only<node>(tid)) {
			// the least point with which the condition stays satisfiable,
			// the constants after it still free: a point no constant of the
			// condition names does as well as any other such point, and the
			// least of them is listed
			trefs points = equality_points<node>(tid, { cur });
			std::ranges::stable_sort(points, [](tref a, tref b) {
				return atomless_value_order<node>(
					tau::get(a)[0].get_ba_constant(),
					tau::get(b)[0].get_ba_constant()) < 0; });
			for (tref p : points) {
				auto ok = sat(with(cur, c, p));
				if (!ok) return undecided(c);
				if (*ok) { value = p; break; }
			}
		} else {
			// no order of the type's own. A value the solver gives is
			// taken first when cur leaves c no other: then it is the only
			// value that meets cur, so the least. Otherwise the first
			// value of the order of the rows of the generators that is a
			// union of rows and meets cur; when no union meets it, the
			// first over the rows cut in two by a splitter of each. Any
			// other value the solver gives is not known to be the least
			// and is never taken. cur is satisfiable (checked above, and
			// kept so by each value taken), so a solver that gives no
			// value of c gave up: its own error is passed on, never as a
			// refutation (a model without c is an internal error,
			// solved_value).
			report why;
			tref v = solved_value(cur, c, why);
			std::optional<bool> other = true;
			if (v) other = sat(tau::build_wff_and(cur,
				tau::build_bf_neq(c, v)));
			if (v && other && !*other) value = v;
			else if (const trefs gs = generators(tid);
				std::optional<tref> least = least_union(c, tid, gs))
			{
				value = *least;
				if (!value) {
					// no union of the rows meets cur: the rows cut in two
					// by a splitter of each, and values between them let
					// in
					trefs split = gs;
					tref sp = splitter_of_rows(gs, tid);
					if (!sp) return undecided(c);
					split.push_back(sp);
					auto cut = least_union(c, tid, split);
					if (!cut) return undecided(c);
					value = *cut;
				}
				// some union of the cut rows meets the satisfiable cur
				// (splitter_of_rows): none is a state the steps above
				// rule out
				if (!value) {
					r.append(std::move(why));
					return r.with_error(code::internal_error, "no "
						"value of the order of an uninterpreted "
						"constant's values meets the condition it is "
						"chosen from, which some value meets",
						{{label::value, shown_name(c)}});
				}
			} else {
				// the search did not decide, and no value is known to be
				// the least
				if (v) return undecided(c);
				demote_errors_with_code(why, code::unsat);
				const code failed = last_error_code(why)
					.value_or(code::solver_error);
				r.append(std::move(why));
				return r.with_error(failed, "Tau's solver gives no "
					"value of an uninterpreted constant for the "
					"condition it is chosen from, which some value "
					"meets, and the least value of the constant "
					"could not be decided", {{label::value,
					name_of(c)}});
			}
		}
		std::optional<bool> meets = false;
		if (value) meets = sat(with(cur, c, value));
		if (!meets) return undecided(c);
		// cur is satisfiable (checked above, and kept so by each value
		// taken), and every branch above takes a value with which it
		// stays so: a value that does not meet cur, or none (no cell of
		// a dense order keeps it satisfiable), is a state the steps
		// above rule out.
		if (!*meets) return r.with_error(code::internal_error,
			"the value chosen for an uninterpreted constant does not "
			"meet the condition it is chosen from, which some value "
			"meets", {{label::value, shown_name(c)}});
		model.emplace(c, value);
		cur = with(cur, c, value);
	}
	std::vector<std::pair<htref, htref>> chosen;
	for (tref c : order) {
		if (!model.contains(c)) model.emplace(c,
			typed_default_constant<node>(tau::get(c).get_ba_type()));
		chosen.emplace_back(tau::geth(c), tau::geth(model.at(c)));
	}
	// the values together meet the condition
	if (cond && !tau::get(cond).equals_T()) {
		// the normalizer's truth, or the closed decision of the type of
		// the quantifiers it leaves standing
		report why;
		auto holds = decide_closed_formula<node>(
			rewriter::replace<node>(cond, model), why);
		// Each value kept the condition satisfiable, so it holds with all
		// of them: F breaks that, and a closed condition left undecided
		// means the deciders gave up.
		if (holds == std::optional<bool>{ false }) {
			r.append(std::move(closed_why));
			r.append(std::move(why));
			return r.with_error(code::internal_error,
				"the values chosen for the uninterpreted constants do not "
				"meet the condition they were chosen from");
		}
		// Each value was taken where sat decided the condition with it,
		// and the condition here is that one with every constant ground:
		// the normalizer's ground decision, or the same closed decider,
		// answers it. Only a time limit the user set stops it, which the
		// unit of work answers with; anything else breaks that invariant.
		if (!holds) {
			// a failure of the decision keeps its own code; only a
			// give-up with no error of its own breaks the invariant
			const auto root = last_error_code(why);
			r.append(std::move(closed_why));
			r.append(std::move(why));
			if (!time_budget_exhausted().empty())
				return r.with_error(code::solver_error, "the check that "
					"the values chosen for the uninterpreted constants "
					"meet the condition they were chosen from stopped at "
					"the time limit");
			if (root) return r.with_error(*root, "the check that the "
				"values chosen for the uninterpreted constants meet the "
				"condition they were chosen from failed");
			return r.with_error(code::internal_error, "the condition "
				"the uninterpreted constants were chosen from, with every "
				"chosen value in place, has no truth value, though each "
				"value kept it satisfiable");
		}
		if (why.has_error()) closed_asked = true;
		closed_why.append(std::move(why));
	}
	fold_closed();
	return r.with_value(std::move(chosen));
}

// The lookback of the always part of @p clause, a clause of a safety
// specification: each of its always statements starts there, also in a part
// of create_spec_partition that reads less far back.
template <NodeType node>
static int_t always_lookback_of_clause(tref clause) {
	using tau = tree<node>;
	trefs io_vars;
	for (tref aw : tau::get(clause).select_top(
		is_child<node, tau::wff_always>))
	{
		trefs vs = tau::get(aw).select_top(is_child<node, tau::io_var>);
		io_vars.insert(io_vars.end(), vs.begin(), vs.end());
	}
	return get_max_shift<node>(io_vars);
}

// The look back at which a run of @p clause starts, as its always part is
// written: what its executable forms cannot always tell.
//
// Every statement starts at step 0 (README "Lookback initialization"). A run
// holds `always B` with its reads ahead moved back, so step 0 of the text is
// step k for the deepest read back k of B. The executable forms can read less
// far back: they are asked with the later steps eliminated, and that takes
// `(o1 | o3) = 0` apart, or two equations together, after which a rule beside
// them can say nothing new. Without the rule `o1[t+1] = 0 || o4[t] = 1`,
//	always ((o1[t+1] = 0 || o4[t] = 1) && o5[t+2] = 0 && (o1[t+1] | o3[t+1]) = 0)
// reads one step back instead of two, and a run that took its start from there
// would ask o1[0] = 0 as well. pin_written_warm_ups marks what the normal form
// of the text loses, before there is an executable form.
//
// 0, so that the forms alone tell, in a run with the stream `u`: its first steps
// are written out (delay_alone_for_updates), and an update before a later start
// would be taken beside rules that are not asked yet. A lag on a program-set
// stream starts nothing later.
template <NodeType node>
static int_t written_start(tref clause) {
	using tau = tree<node>;
	int_t start = 0;
	for (tref v : tau::get(clause).select_top(is_child<node, tau::io_var>))
		if (get_var_name<node>(v) == "u") return 0;
	for (tref aw : tau::get(clause).select_top(
		is_child<node, tau::wff_always>))
		for (tref v : tau::get(aw).select_top(
			is_child<node, tau::io_var>))
			if (!is_program_set_stream(get_var_name<node>(v)))
				start = std::max(start, get_io_var_shift<node>(v));
	return start;
}

// The start time from which to read the uninterpreted constants of the
// executable form, with io variables @p io_vars, of a part of a clause whose
// always part reads @p aw_warm_up steps back: the executable is first asked
// at @p start_time plus the greater of its lookback and @p aw_warm_up.
template <NodeType node>
static int_t constants_start_time(const trefs& io_vars,
	const int_t start_time, const int_t aw_warm_up)
{
	return start_time + std::max<int_t>(0,
		aw_warm_up - get_max_shift<node>(io_vars));
}

// The body of the always statement of @p clause, a part of a clause whose
// always part reads @p aw_warm_up steps back, when the executable form of
// @p clause would read its time constraints a step late: when the body names
// a time constraint and neither it nor the clause reads a step before its
// own. nullptr otherwise. The transform turns each constraint into a flag
// stream whose rule reads the flag one step back, and shifts such a body back
// one step to meet it (always_to_unbounded_continuation), so the executable
// reads one step back. The interpreter starts every part at the deepest
// lookback of any (compute_lookback_and_initial), and that lag, which the
// clause is not written with, would start the run, and the run again at the
// step an update takes effect at, a step late: o1[0] free in
// `always (o1[t] = 1 && ([t > 2] -> o2[t] = 1))`, where a clause that reads no
// step before its own starts at step 0 (README, "Lookback initialization").
// get_executable_spec plays such a body as written instead, each constraint
// decided on the run's clock at each step (decide_time_constraints).
template <NodeType node>
static tref clock_read_body(tref clause, const int_t aw_warm_up) {
	using tau = tree<node>;
	if (aw_warm_up != 0) return nullptr;
	tref aw = tau::get(clause).find_top(is_child<node, tau::wff_always>);
	if (!aw || !tau::get(aw).find_top(is<node, tau::constraint>)
		|| get_max_shift<node>(tau::get(aw).select_top(
			is_child<node, tau::io_var>)) != 0) return nullptr;
	return tau::trim2(aw);
}

template <NodeType node>
static tref decide_time_constraints(tref f, const int_t t);

// What the steps of an always statement ask of each other
// (steps_that_decide): nothing is given when `all` is null.
struct deciding_steps {
	/// The conjunction of the steps that decide whether it can be kept.
	tref all = nullptr;
	/// What a step has to know of later ones: the fixed positions.
	tref fixed = nullptr;
};

// The steps that decide whether @p clause, an always statement with @p body as
// clock_read_body gives it, can be kept from @p start_time on, when each
// conjunct of the body reads its own step alone or fixed positions alone. A
// step then bears on another only through the fixed positions, so the
// statement can be kept exactly when these can be: each fixed position, and
// one step of each stretch over which the time constraints read alike, since
// two such steps ask the same. The constraints change only next to their
// numerals: `[t > 100000] -> o1[t] = 1` takes two steps, where the unbounded
// continuation has an initial value of a flag for every step up to the
// numeral. Nothing when @p clause holds more than the statement, or the body
// reads a later step, relates a fixed position to its own step, or nests a
// temporal operator.
template <NodeType node>
static result<deciding_steps> steps_that_decide(tref clause, tref body,
	const int_t start_time)
{
	using tau = tree<node>;
	result<deciding_steps> r;
	if (!tau::get(clause).child_is(tau::wff_always)
		|| tau::get(body).find_top(is_child_temporal_quantifier<node>))
			return r.with_value(deciding_steps{});
	std::set<int_t> fixed_steps;
	tref over_fixed = tau::_T();
	for (tref c : get_cnf_wff_clauses<node>(body)) {
		bool own = false, fixed = false;
		for (tref v : tau::get(c).select_top(is_child<node, tau::io_var>)) {
			if (is_io_initial<node>(v)) {
				fixed = true;
				const int_t at = get_io_time_point<node>(v);
				if (at >= start_time) fixed_steps.insert(at);
				continue;
			}
			const auto& at = tau::get(v)[0][1];
			if (at.children_size() != 1 || !at.child_is(tau::variable))
				return r.with_value(deciding_steps{});
			own = true;
		}
		if (own && fixed) return r.with_value(deciding_steps{});
		if (fixed) over_fixed = tau::build_wff_and(over_fixed, c);
	}
	std::set<int_t> steps = fixed_steps;
	steps.insert(start_time);
	for (tref c : tau::get(body).select_top(is<node, tau::constraint>)) {
		const auto& op = tau::get(c)[0];
		const int64_t k = get_payload_int<node>(
			op[0].is(tau::num) ? op[0] : op[1]);
		for (int64_t s : { k, k + 1 })
			if (s > start_time && s <= last_time_point)
				steps.insert(static_cast<int_t>(s));
	}
	const trefs io_vars = tau::get(body).select_top(
		is_child<node, tau::io_var>);
	std::set<tref> asked;
	deciding_steps d{ tau::_T(), tau::_T() };
	for (int_t s : steps) {
		const bool is_fixed = fixed_steps.contains(s);
		if (!asked.insert(decide_time_constraints<node>(body, s)).second
			&& !is_fixed) continue;
		TAU_TRY(tref step, fm_at_time_point<node>(body, io_vars, s));
		step = decide_time_constraints<node>(step, s);
		d.all = tau::build_wff_and(d.all, step);
		d.fixed = tau::build_wff_and(d.fixed, is_fixed ? step
			: decide_time_constraints<node>(over_fixed, s));
	}
	return r.with_value(d);
}

// The body to ask at each step alone in place of the executable form of
// @p clause, a part of a clause whose always part reads @p aw_warm_up steps
// back, built from @p start_time on; nullptr when it cannot be. An executable
// form looks ahead: it leaves out what a step could play and a later step
// has no solution after. Its price is a flag for each time constraint, with a
// value and an instance of the body for every step up to the numeral, all
// normalized as one formula and read by every step. No look ahead is needed
// where each step has a solution whatever was played before it and whatever
// its inputs are, as in every specification that defines its outputs one by
// one: `[t > 20] -> o3[t] = o9[t-20]` beside `o9[t] = i2[t]`. The time
// constraints then stay as written, decided at each step
// (decide_time_constraints), and the body is asked at that step only.
//
// Whether each step has one is asked once for each stretch over which the
// constraints read alike, which change only next to their numerals: the
// body at a step, with its inputs bound universally and its outputs, inside
// them, existentially, normalizes to T, free in what it reads of earlier
// steps.
//
// With `from_start` the first steps can be written out as conjuncts over
// fixed positions (start_reads_at_zero writes `o9[0] = i2[0]` ... up to the
// look back). Each is asked at its last position, so it is moved back under
// a time constraint, `[t < 20] -> o9[t] = i2[t]` for a run of them; the always
// part starts at the look back of its clause. A step must read no step before
// step 0. In a revision a conjunct over steps already played stays as it is,
// and one over a later step gives no body.
template <NodeType node>
static tref own_step_body(tref clause, const int_t start_time,
	const int_t aw_warm_up, const own_step_use use)
{
	using tau = tree<node>;
	if (use == own_step_use::none || !own_step_bodies) return nullptr;
	const bool from_start = use == own_step_use::from_start;
	trefs cs, fixed;
	tref body = nullptr;
	::idni::tau_lang::gather_top_conjuncts<node>(clause, cs);
	// a conjunct over fixed positions alone says the same at every step, so it
	// is one beside the always statement, also where a normal form has put it
	// inside
	auto over_fixed = [](tref c) {
		const trefs vs = tau::get(c).select_top(is_child<node, tau::io_var>);
		return !vs.empty() && std::ranges::all_of(vs, is_io_initial<node>)
			&& !tau::get(c).find_top(is<node, tau::constraint>);
	};
	for (tref c : cs)
		if (tau::get(c).child_is(tau::wff_always)) {
			trefs parts;
			::idni::tau_lang::gather_top_conjuncts<node>(
				tau::trim2(c), parts);
			for (tref p : parts)
				if (over_fixed(p)) fixed.push_back(p);
				else body = body ? tau::build_wff_and(body, p) : p;
		} else if (!tau::get(c).equals_T()) fixed.push_back(c);
	if (!body) return nullptr;
	// what is asked otherwise: a temporal operator inside, a quantifier, an
	// uninterpreted constant, a call, a value of type tau, a stream of Tau's
	// own (the state of a strategy)
	const size_t tau_tid = get_ba_type_id<node>(tau_type<node>());
	auto other = [tau_tid](tref n) {
		const auto& t = tau::get(n);
		if (is_child_temporal_quantifier<node>(n)
			|| is_logical_or_functional_quant<node>(n)
			|| is_uconst<node>(n) || t.is(tau::ref)
			|| t.is(tau::capture)) return true;
		if (t.is(tau::wff) && t.has_child()
			&& sat_needs_ltl_pipeline(t[0].value.nt)) return true;
		if (t.is(tau::ba_constant))
			return find_ba_type<node>(n) == tau_tid;
		return t.is(tau::variable) && t.child_is(tau::io_var)
			&& (t.get_ba_type() == tau_tid
				|| is_reserved_stream_name(get_var_name<node>(n)));
	};
	if (tau::get(body).find_top(other)) return nullptr;
	const trefs body_io = tau::get(body).select_top(
		is_child<node, tau::io_var>);
	// read as x[t] or x[t-k]
	for (tref v : body_io) {
		const auto& off = tau::get(v)[0][1];
		if (is_io_initial<node>(v) || off.children_size() != 1
			|| (!off[0].is(tau::shift) && !off[0].is(tau::variable)))
				return nullptr;
	}
	const int_t back = get_max_shift<node>(body_io);
	const int_t first = from_start ? std::max(back, aw_warm_up) : 0;
	auto numerals = [](tref f) {
		std::vector<int64_t> out;
		for (tref c : tau::get(f).select_top(is<node, tau::constraint>)) {
			const auto& op = tau::get(c)[0];
			out.push_back(get_payload_int<node>(
				op[0].is(tau::num) ? op[0] : op[1]));
		}
		return out;
	};
	int64_t reach = std::max(back, first);
	bool dated = first > 0;
	for (int64_t k : numerals(body)) {
		dated = true;
		reach = std::max(reach, k + 1 - start_time);
	}
	// the conjuncts over fixed positions by their last one, each moved to be
	// read at the current step, with the steps it is asked at
	const std::string clock = relative_time_variable<node>(body);
	std::vector<std::pair<tref, std::set<int_t>>> moved;
	trefs played;
	for (tref c : fixed) {
		const trefs vs = tau::get(c).select_top(is_child<node, tau::io_var>);
		if (vs.empty() || tau::get(c).find_top(other)
			|| tau::get(c).find_top(is<node, tau::constraint>)
			|| !std::ranges::all_of(vs, [](tref v) {
				return is_io_initial<node>(v); })) return nullptr;
		const auto [last, least] = far_position_range<node>(c);
		if (last < 0 || least < 0) return nullptr;
		if (!from_start) {
			if (last >= start_time) return nullptr;
			played.push_back(c);
			continue;
		}
		if (last - least > back || last >= last_time_point) return nullptr;
		subtree_map<node, tref> m;
		for (tref v : vs) {
			const int_t k = last - get_io_time_point<node>(v);
			// one stream is one variable in the body
			tref tv = pwr_time_of<node>(body, v);
			m.emplace(v, io_var_read_at<node>(v, k == 0 ? tv
				: tau::get(tau::shift, tv, tau::get_num(
					static_cast<uint64_t>(k)))));
		}
		tref at_t = rewriter::replace<node>(c, m);
		auto it = std::ranges::find_if(moved, [&](const auto& x) {
			return tau::subtree_equals(x.first, at_t); });
		if (it == moved.end()) {
			// each new one is a conjunct every step reads
			if (moved.size() >= 32) return nullptr;
			moved.emplace_back(at_t, std::set<int_t>{});
			it = std::prev(moved.end());
		}
		it->second.insert(last);
		reach = std::max(reach, int64_t{ last } + 1);
		dated = true;
	}
	if (!dated || reach < own_step_min_reach) return nullptr;
	auto before = [&](int_t n) { return tau::build_wff_ctn_lt(
		tau::get(tau::ctnvar, clock),
		tau::get_num(static_cast<uint64_t>(n))); };
	auto from = [&](int_t n) { return tau::build_wff_ctn_gteq(
		tau::get(tau::ctnvar, clock),
		tau::get_num(static_cast<uint64_t>(n))); };
	tref out = first > 0 ? tau::build_wff_or(before(first), body) : body;
	for (const auto& [f, at] : moved)
		for (auto it = at.begin(); it != at.end();) {
			// a run of steps, each the next of the one before
			const int_t lo = *it;
			int_t hi = lo;
			while (++it != at.end() && *it == hi + 1) ++hi;
			tref outside = from(hi + 1);
			if (lo > 0) outside = tau::build_wff_or(before(lo), outside);
			out = tau::build_wff_and(out, tau::build_wff_or(outside, f));
		}
	std::set<int_t> steps{ start_time };
	for (int64_t k : numerals(out)) for (int64_t s : { k, k + 1 })
		if (s > start_time && s <= last_time_point)
			steps.insert(static_cast<int_t>(s));
	subtree_set<node> asked;
	for (int_t s : steps) {
		check_limits();
		tref own = decide_time_constraints<node>(out, s);
		const trefs vs = tau::get(own).select_top(
			is_child<node, tau::io_var>);
		// s is the first step of its stretch
		if (from_start && get_max_shift<node>(vs) > s) return nullptr;
		if (!asked.insert(own).second) continue;
		auto at = fm_at_time_point<node>(own, vs, back);
		if (!at.has_value()) return nullptr;
		tref solved = nullptr;
		if (normalized_state<node>(quantify_free_at<node>(at.value(), back),
				solved) != schedule_step_outcome::ok
			|| !tau::get(solved).equals_T()) return nullptr;
	}
	for (tref c : played) out = tau::build_wff_and(out, c);
	return out;
}

// The condition on the uninterpreted constants under which @p part, a part
// of a clause of a safety specification whose always part reads
// @p aw_warm_up steps back, is executable from step 0: what
// get_executable_spec solves for the part. F when the part has no
// executable form for any values (it reduces to false, or reads a fixed
// step before 0). A transform or an elimination that gives up is an
// error, as in get_executable_spec, never F: the values are chosen from
// the conditions of all the clauses, and one left out would change them.
template <NodeType node>
static result<tref> constants_condition_of_part(tref part,
	const int_t aw_warm_up)
{
	using tau = tree<node>;
	result<tref> r;
	part = scope_bare_conjuncts_of_clause<node>(part);
	tref executable = nullptr;
	if (tref body = clock_read_body<node>(part, aw_warm_up)) {
		TAU_TRY([[maybe_unused]] tref resolved,
			refuse_unresolved_calls<node>(part));
		TAU_TRY(const deciding_steps steps, steps_that_decide<node>(
			part, body, 0));
		executable = steps.all;
	}
	if (!executable) {
		TAU_TRY_OR(executable, transform_to_execution<node>(part, 0, true,
			aw_warm_up), code::internal_error, "Specification part "
			"could not be transformed to an executable form");
	}
	if (!executable) return r.with_error(code::internal_error,
		"Specification part could not be transformed to an executable "
		"form");
	if (tau::get(executable).equals_F()) return r.with_value(tau::_F());
	trefs io_vars = tau::get(executable).select_top(
		is_child<node, tau::io_var>);
	for (tref io_var : io_vars)
		if (is_io_initial<node>(io_var)
			&& get_io_time_point<node>(io_var) < 0)
			return r.with_value(tau::_F());
	const int_t at = constants_start_time<node>(io_vars, 0, aw_warm_up);
	TAU_TRY(tref constraints, get_uninterpreted_constants_constraints<node>(
		executable, io_vars, at));
	if (!constraints) return r.with_error(code::internal_error,
		"the constraints on the uninterpreted constants of a "
		"specification part could not be built");
	return r.with_value(constraints);
}

// Whether @p fm, a formula the interpreter makes of the safety encoding of
// a strategy of @p states states, is too large to execute: deeper than
// ltl_executable_max_depth nodes or with a conjunction or disjunction wider
// than ltl_executable_max_width operands (strategy_formula_refused, which
// leaves the reason for strategy_too_large_message). Measured without
// recursion before each normalization of an encoding, which recurses over
// it, and after it, before the walks of its normal form.
template <NodeType node>
static bool encoding_too_large(tref fm, size_t states, const char* what) {
	return ::idni::tau_lang::strategy_formula_refused<node>(fm, states,
		ltl_executable_max_depth, ltl_executable_max_width, what);
}

// The message of a build or a step that failed because a strategy encoding
// is too large to execute, from @p rep, which holds the refusal
// (strategy_refusal_in); empty when it holds none.
inline std::string encoding_too_large_message(const report& rep) {
	const std::string why = ::idni::tau_lang::strategy_refusal_in(rep);
	if (why.empty()) return {};
	return why + std::string(::idni::tau_lang::strategy_too_large_marker);
}

// @p f with each io var whose stream name @p renamed maps renamed to the
// name it maps to (keep_flags_apart).
template <NodeType node>
tref rename_flag_streams(tref f,
	const std::map<std::string, std::string>& renamed)
{
	using tau = tree<node>;
	if (renamed.empty()) return f;
	subtree_map<node, tref> changes;
	for (tref v : tau::get(f).select_all([](tref n) {
		return tau::get(n).is(tau::io_var); }))
		if (auto it = renamed.find(get_var_name<node>(v));
			it != renamed.end())
		{
			const auto& t = tau::get(v);
			trefs ch{ build_var_name<node>(it->second) };
			for (size_t c = 1; c < t.children_size(); ++c)
				ch.push_back(t.child(c));
			changes.emplace(v, tau::get(t.value, ch));
		}
	return changes.empty() ? f : rewriter::replace<node>(f, changes);
}

// transform_to_execution names the flag streams it adds to a part from 0 in
// every call (`_f0`, `_e0`, ...: the streams whose name starts with `_`, as
// has_temporary_io_var reads them), and the step solves the parts one after
// the other over one memory: a flag two parts read is one stream there, held
// to the rules of both. Renames each flag of part @p k that another part of
// @p parts reads, in every alternative of the part alike, to a name no part
// reads; a part whose flags no other part reads keeps them.
// With @p renamed, the renames made are put there (old name to new name).
template <NodeType node>
void keep_flags_apart(std::vector<htrefs>& parts, size_t k,
	std::map<std::string, std::string>* renamed = nullptr)
{
	using tau = tree<node>;
	auto flags_of = [](const htrefs& part, std::set<std::string>& names) {
		for (const htref& h : part)
			for (tref v : tau::get(h->get()).select_top(
				is_child<node, tau::io_var>))
				if (const std::string& n = get_var_name<node>(v);
					!n.empty() && n.front() == '_') names.insert(n);
	};
	std::set<std::string> others, own;
	for (size_t j = 0; j < parts.size(); ++j)
		if (j != k) flags_of(parts[j], others);
	flags_of(parts[k], own);
	std::set<std::string> taken = others;
	taken.insert(own.begin(), own.end());
	std::map<std::string, std::string> fresh;
	for (const std::string& n : own) {
		if (!others.contains(n)) continue;
		size_t c = 0;
		while (taken.contains(n.substr(0, 2) + std::to_string(c))) ++c;
		const std::string to = n.substr(0, 2) + std::to_string(c);
		taken.insert(to);
		fresh.emplace(n, to);
	}
	if (renamed) *renamed = fresh;
	if (fresh.empty()) return;
	for (htref& h : parts[k]) {
		tref renamed_tree = rename_flag_streams<node>(h->get(), fresh);
		if (renamed_tree != h->get())
			h = tree<node>::geth(renamed_tree);
	}
	LOG_DEBUG << "Flag streams of the part renamed apart from the other "
		"parts: " << LOG_VAL(parts[k]);
}

/** @internal @copydoc interpreter::prepare_safety_clause @endinternal */
template <NodeType node>
result<interpreter<node>> interpreter<node>::prepare_safety_clause(
	tref clause, const io_context<node>& ctx_eff,
	std::vector<std::pair<htref, htref>> clause_constants,
	const std::optional<ltl_aba_solution<node>>& ltl_sol,
	const std::vector<std::string>& since_aux_anchor, bool& rejected)
{
	result<interpreter<node>> r;
	union_find_with_sets<decltype(stream_comp), node> output_partition(stream_comp);
	auto spec_partition = create_spec_partition(clause, output_partition);
	std::vector<htrefs> ubt_ctn;
	const int_t aw_warm_up =
		always_lookback_of_clause<node>(clause);
	// The first build of a part may take the run side of far fixed steps:
	// its walk is registered under the part's tree once keep_flags_apart
	// has renamed it (far_runs_).
	std::shared_ptr<const far_run<node>> last_far;
	tref last_clause = nullptr;
	far_registry registry;
	// the parts asked at each step alone (own_step_body)
	std::unordered_set<tref> own_ctns;
	bool own_steps = false;
	// the fixpoint lines of the part being built, printed once its flags
	// are renamed apart (or as built, when the part is not kept)
	std::optional<fixpoint_trace_hold> held;
	auto failure = check_clause_parts(spec_partition,
		[&](const auto& part) {
			tref clause_t = part.first->get();
			last_clause = clause_t;
			held.reset();
			held.emplace();
			return get_executable_spec(clause_t, 0, &clause_constants,
				aw_warm_up, &last_far, own_step_use::from_start,
				&own_steps);
		},
		[&](auto&& checked) {
			tref part = checked.value();
			r.merge(std::move(checked));
			ubt_ctn.push_back({ tree<node>::geth(part) });
			std::map<std::string, std::string> renamed;
			keep_flags_apart<node>(ubt_ctn, ubt_ctn.size() - 1, &renamed);
			if (held) held->release(renamed);
			held.reset();
			if (own_steps) own_ctns.insert(ubt_ctn.back()[0]->get());
			if (!last_far) return;
			auto entry = std::make_shared<far_entry>();
			entry->run = std::move(last_far);
			entry->clause = tree<node>::geth(last_clause);
			entry->w = aw_warm_up;
			entry->renames = std::move(renamed);
			tref key = ubt_ctn.back()[0]->get();
			for (tref v : tau::get(key).select_top(
				is_child<node, tau::io_var>))
			{
				entry->streams.insert(get_var_name<node>(v));
				entry->reads_input = entry->reads_input
					|| tau::get(v).is_input_variable();
			}
			entry->P = entry->run->P;
			entry->options = verdict_budget_fingerprint<node>();
			registry[key] = std::move(entry);
			last_far.reset();
		},
		[](const auto& part) { return TAU_TO_STR(part.first->get()); });
	held.reset();
	rejected = failure.has_value();
	if (failure) {
		r.append(std::move(*failure));
		return r;
	}
	// All parts of spec are realizable; each starts with a single
	// alternative (I1).
	std::vector<std::pair<htrefs, htref>> spec_parts;
	spec_parts.reserve(spec_partition.size());
	for (auto& [spec_part, out_rep] : spec_partition)
		spec_parts.emplace_back(htrefs{ spec_part }, out_rep);
	assignment<node> memory;
	auto i = interpreter{ ubt_ctn, spec_parts, output_partition,
		memory, ctx_eff };
	i.far_runs_ = std::move(registry);
	i.own_step_ctns_ = std::move(own_ctns);
	i.bool_carrier_ = get_ba_type_id<node>(bool_carrier_type<node>());
	i.constants_ = std::move(clause_constants);
	// A strategy plays from step 0, and so does the formula that says it.
	if (!ltl_sol) if (const int_t start = written_start<node>(clause);
		start > i.lookback)
	{
		LOG_DEBUG << "The executable forms read " << i.lookback
			<< " steps back and the always part " << start
			<< ", where the run starts";
		i.least_lookback = start;
		i.compute_lookback_and_initial();
	}

	// Cache the LTL synthesis solution (if any) for downstream
	// introspection of the Mealy strategy. Empty for pure-safety /
	// pure-past-LTL specs that bypassed solve_ltl_aba.
	i.cached_solution = ltl_sol;

	// LA-N3: anchor the inner-S auxiliaries of the pure-past
	// compile-away at t = formula_time_point - 1 (S(-1) = false).
	// Kept on the interpreter so reset() can re-seed.
	i.since_aux_anchor_ = since_aux_anchor;
	TAU_TRY_VOID(i.seed_since_aux_bits());

	// A multi-state Mealy strategy's G body (encode_mealy_as_safety)
	// is enforced from formula_time_point on; the warm-up steps before
	// it get a fixed-time entry that starts the machine in its initial
	// state and takes one transition per step. It is a bare ubt_ctn
	// part, which get_ubt_ctn_at instantiates per step (past times from
	// memory, future ones eliminated).
	if constexpr (pack_can_host_bool<node>())
	if (ltl_sol && ltl_sol->aut.num_states > 1
			&& i.formula_time_point >= 1) {
		// the binary state bits of encode_mealy_as_safety
		const std::vector<std::string> sv_names =
			::idni::tau_lang::mealy_state_bits(
				ltl_sol->aut.num_states);
		TAU_TRY(tref warmup, encode_mealy_warmup<node>(*ltl_sol,
			sv_names, i.formula_time_point));
		if (warmup)
		{
			// Every ubt_ctn part needs its original_spec
			// entry; the warm-up part is never revised, so it has
			// no representative.
			i.ubt_ctn.push_back(htrefs{
				tree<node>::geth(warmup) });
			i.original_spec.emplace_back(htrefs{
				tree<node>::geth(warmup) }, nullptr);
			i.compute_lookback_and_initial();
		}
	}

	return r.with_assert_check_value(std::move(i));
}

// On an infinite trace from zero, F(C(t) && o[t] = i[t]) holds
// exactly when o[k] = i[k] if C selects just k. The allowed clock
// comparisons are intervals. Their intersection contains only k iff
// it contains k but neither neighbor. A fixed comparison is invariant,
// so G of it has exactly the same traces and causal strategies. This
// avoids constructing a nested chain of k next operators for the game.
template <NodeType node>
static tref fixed_copy_event(tref fm) {
	using tau = tree<node>;
	if (ltl_finite_semantics() || !tau::get(fm).child_is(tau::wff_sometimes))
		return fm;
	tref copy = nullptr;
	trefs clocks;
	int_t k = 0;
	for (tref part : get_cnf_wff_clauses<node>(tau::trim2(fm))) {
		const auto& p = tau::get(part);
		if (p.child_is(tau::constraint)) {
			const auto& op = p[0][0];
			if (op.is(tau::ctn_neq)) return fm;
			// Intersect lower bounds. If zero is excluded, the first
			// possible step is the numeral or its successor. An empty
			// interval fails the membership test below. The selected
			// step need not occur literally, as in 4 < t < 6.
			if (!ctn_holds_at<node>(p.first(), 0)) {
				const int_t bound = get_payload_int<node>(
					op[0].is(tau::num) ? op[0] : op[1]);
				if (bound < 0 || bound >= last_time_point) return fm;
				const int_t first = ctn_holds_at<node>(p.first(), bound)
					? bound : bound + 1;
				k = std::max(k, first);
			}
			clocks.push_back(p.first());
		} else if (!copy && p.child_is(tau::bf_eq)) copy = part;
		else return fm;
	}
	if (!copy || clocks.empty() || k <= continuation_schedule_min_run
		|| k <= 0 || k >= last_time_point) return fm;
	auto holds = [&](int_t t) {
		return std::ranges::all_of(clocks, [t](tref c) {
			return ctn_holds_at<node>(c, t);
		});
	};
	if (!holds(k) || holds(k - 1) || holds(k + 1)) return fm;
	const auto& eq = tau::get(copy)[0];
	if (!((eq[0].is_input_variable() && eq[1].is_output_variable())
		|| (eq[1].is_input_variable() && eq[0].is_output_variable())))
		return fm;
	const trefs vars = tau::get(copy).select_top(is_child<node, tau::io_var>);
	if (vars.size() != 2) return fm;
	for (tref v : vars) {
		const auto& off = tau::get(v)[0][1];
		if (off.children_size() != 1 || !off.child_is(tau::variable)
			|| get_var_name<node>(off.first()) != "t"
			|| tau::get(v).get_ba_type() == get_ba_type_id<node>(tau_type<node>()))
			return fm;
	}
	auto at = fm_at_time_point<node>(copy, vars, k);
	if (!at.has_value()) return fm;
	return tau::build_wff_always(at.value());
}

/** @internal @copydoc interpreter::make_interpreter @endinternal */
template <NodeType node>
result<interpreter<node>>
	interpreter<node>::make_interpreter(tref spec,
		const io_context<node>& given)
{
	result<interpreter<node>> r;
	if (!spec) {
		return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
	}
	// every stream the specification or a constant in it names has a type
	// from the start of the run
	io_context<node> ctx = given;
	take_stream_types<node>(ctx, { spec });
	// A term of type tau is the set of programs it denotes, played below
	// as its compiled specification.
	// A `{ }` block of the specification that reads an uninterpreted
	// constant is replaced, when its comparison is built, by the condition
	// it places on the constant, which the run's choice of the values reads
	// with the rest. A block whose condition is not given is left
	// (block_left_reading_constant), and a value chosen without it could
	// break the block's requirement. Such a specification is played by the
	// game, as `realizable` decides it (block_route): the data game reads
	// the condition the block places on the constant as the condition of a
	// class (class_code), the values are chosen from those the game is won
	// for, and they are put into the blocks too, so the game played with
	// them decides the blocks with no constant left free. A value that
	// broke a block would leave that game lost, and the run without a
	// program, never one that breaks the specification.
	// (A program-set expression is a block itself; its parameters are
	// compiled, program_set.h.)
	const bool block_route = !tau::get(spec).is(tau::bf)
		&& block_left_reading_constant<node>(spec) != nullptr;
	// the order the constants occur in as written, the order their values
	// are printed in
	// the values of the constants are chosen from this text: the
	// specification as written when the caller gave it (the REPL's run),
	// else as it reaches here
	constant_choice_text_scope<node> choice_text(spec);
	const std::vector<std::string> constant_order =
		constants_in_text_order<node>(constant_choice_texts<node>);
	// the constants of that text, typed as written there
	std::vector<htref> text_constants;
	for (tref text : constant_choice_texts<node>)
		for (tref c : constants_deep<node>(text))
			text_constants.push_back(tau::geth(c));
	// Every io_var must carry its input/output classification before the
	// spec is stepped: transform_io_var refuses an unclassified one. The
	// spec entry points resolve against ctx before reaching here, but the
	// public run(tref, ctx) hands a bare-parsed formula straight in, so
	// classify here, where both paths meet. A tree the spec path already
	// resolved gets the same answer again: a registered stream still wins,
	// and the name heuristic is deterministic.
	spec = resolve_io_vars<node>(ctx, spec);
	spec = fixed_copy_event<node>(spec);
	LOG_TRACE << "make_interpreter/spec: " << LOG_FM(spec);
	// An update the run carries is read inside the run by its
	// normalization alone (tau_ba::run_update, run_update_scope).
	run_update_scope run_update_reading;
	// IN-R6: the hidden outputs of a compiled program-set expression
	// (below) are registered as internal output streams (reserved prefix
	// `w_`, excluded from printing via is_excluded_output) so
	// classification passes over rebuilt nodes keep treating them as
	// outputs, and the run is routed through the LTL pipeline
	// (witness_ltl_route), as the decision of its realizability is.
	bool witness_ltl_route = false;
	io_context<node> ctx_with_witnesses;
	// in the session until the run is built
	std::optional<run_session_scope<node>> session;
	// the run's term as written, which `this` and a printed specification
	// show in place of its compiled clauses (this_as_written)
	std::vector<std::pair<std::string, htref>> written_terms;
	// A term of type tau is a program-set expression (program_set.h): the
	// run plays its compiled specification, whose hidden prediction and
	// selector outputs are registered as internal outputs and never
	// printed (is_excluded_output).
	if (tau::get(spec).is(tau::bf)) {
		written_terms.emplace_back("w_ps", tree<node>::geth(spec));
		TAU_TRY(auto expr, program_set_of_term<node>(spec));
		// over the inputs the run declares, as its realizability
		TAU_TRY(auto compiled, compile_program_set<node>(expr,
			program_set_declared_inputs<node>(ctx)));
		LOG_DEBUG << "Program-set expression compiled for the run: "
			<< LOG_FM(compiled.formula);
		// The hidden outputs are solved and never printed; the inputs of
		// the universe of programs (`w_ps_u<j>`) are fed by the run
		// itself (universe_input_stream), never asked of the user.
		if (!compiled.hidden.empty()
			|| !compiled.universe_inputs.empty())
		{
			witness_ltl_route = true;
			ctx_with_witnesses = ctx;
			register_compiled_streams<node>(ctx_with_witnesses, compiled);
			session.emplace(ctx_with_witnesses);
		}
		spec = resolve_io_vars<node>(
			witness_ltl_route ? ctx_with_witnesses : ctx,
			compiled.formula);
	}
	// the hidden 0/1 streams of the run, in the carrier the spec's types
	// name; kept on the interpreter for the steps
	bool_carrier_scope<node> carrier(spec);
	const io_context<node>& ctx_eff =
		witness_ltl_route ? ctx_with_witnesses : ctx;
	// The values the run chose for the uninterpreted constants of a
	// specification the game plays (choose below), kept on the run.
	std::vector<std::pair<htref, htref>> game_constants;
	// The specification with its constants, before their values are put
	// in: a value can drop a stream from a formula (G(o1[t] & <:c> = 0) at
	// <:c> := 0 is T), and the run still writes and reads that stream.
	tref spec_with_constants = nullptr;
	// A spec whose temporal parts read a fixed step (o1[3] = 1) that the
	// safety pipeline below cannot execute goes, as written, through the
	// LTL pipeline instead: the step-counter encoding there turns the
	// fixed steps into obligations the synthesized strategy meets, which
	// is how `realizable` decides the spec.
	const tref spec_as_given = spec;
	// A specification without a goal is played by the game that decides it, as
	// one with a goal is. So nothing below takes it apart into steps.
	const bool rules_by_game = !realizability_has_game_operators<node>(spec)
		&& !witness_ltl_route && !block_route;
	bool counter_route = false;
	// A spec whose disjuncts the safety pipeline below would pick before
	// the inputs are known goes to the LTL pipeline too
	// (disjunction_needs_game).
	bool disjunction_route = false;
	// why the safety pipeline refused the spec, kept for the answer when
	// the LTL pipeline refuses it too
	std::vector<std::pair<tref, report>> safety_failures;
	// Folds the reports of the rejected clauses into r, demoted when
	// another route executes the spec.
	auto fold_rejected = [&r](std::vector<std::pair<tref, report>>& fails,
		bool demote)
	{
		for (auto& [rej_clause, rep] : fails) {
			append_rejected_candidate(r, "the specification clause has no "
				"executable candidate", TAU_TO_STR(rej_clause), std::move(rep),
				demote);
		}
		fails.clear();
	};
	// Folds the reports of the rejected clauses into r when no route
	// executes the spec, as the answer reads them. With `refuted` (the answer
	// is unsat), the refutations stay errors and the other failures, which
	// did not decide the answer, become warnings. Without it (no verdict),
	// the refutations become warnings and the other failures stay errors,
	// folded last, so that the answer is theirs: no error of code unsat is
	// then left to read as a refutation.
	auto fold_failures = [&](bool refuted,
		std::initializer_list<std::vector<std::pair<tref, report>>*> lists)
	{
		std::vector<std::pair<tref, report>> deciding;
		for (auto* fails : lists) {
			for (auto& f : *fails) {
				if (report_refutes(f.second) == refuted)
					deciding.push_back(std::move(f));
				else append_rejected_candidate(r, "the specification "
					"clause has no executable candidate",
					TAU_TO_STR(f.first), std::move(f.second), true);
			}
			fails->clear();
		}
		fold_rejected(deciding, false);
	};
	// The answer without a verdict, the error `msg` with code `c` after
	// the failures folded into r. No error of it reads as a refutation: a
	// refutation nested in a failure that did not decide the answer (the
	// solver found no model before a budget stopped it, say) becomes a
	// warning.
	auto no_verdict = [&r](code c, std::string_view msg) {
		demote_errors_with_code(r.report(), code::unsat);
		return r.with_assert_check_error(c, msg);
	};
	// Handle G(phi_A) && G(phi_B) with different BA types:
	// the normalizer merges them into G(phi_A && phi_B) which breaks on mixed
	// types.  Normalize each G formula independently then combine.
	if (!realizability_has_game_operators<node>(spec) && !witness_ltl_route
		&& !block_route && !rules_by_game)
	{
		auto get_g_body = [](tref c) -> tref {
			const auto& ct = tree<node>::get(c);
			if (!ct.has_child()) return nullptr;
			if (ct[0].value.nt == tree<node>::wff_always)
				return tree<node>::trim2(c);
			return nullptr;
		};
		auto get_ba_type_fm = [](tref body) -> size_t {
			size_t found = 0;
			tree<node>::get(body).find_top([&found](tref n) {
				size_t bt = tree<node>::get(n).value.ba_type;
				if (bt != 0) { found = bt; return true; }
				return false;
			});
			return found;
		};
		std::vector<tref> g_parts, other_parts;
		std::function<void(tref)> split_g = [&](tref n) {
			const auto& t = tree<node>::get(n);
			if (t.has_child() && t[0].value.nt == tree<node>::wff_and) {
				split_g(t[0].first());
				split_g(t[0].second());
			} else if (tref body = get_g_body(n); body)
				g_parts.push_back(n);
			else
				other_parts.push_back(n);
		};
		split_g(spec);
		if (g_parts.size() > 1) {
			size_t first_type = get_ba_type_fm(get_g_body(g_parts[0]));
			bool mixed = false;
			for (size_t i = 1; i < g_parts.size(); ++i)
				if (get_ba_type_fm(get_g_body(g_parts[i])) != first_type)
					{ mixed = true; break; }
			if (mixed) {
				LOG_DEBUG << "Always parts over different BA types, "
					"normalized one by one: " << LOG_VAL(g_parts);
				tref combined = tau::_T();
				for (tref g : g_parts) {
					TAU_TRY(tref ng, normalizer_keeping_parts<node>(g));
					combined = tau::build_wff_and(combined, ng);
				}
				for (tref o : other_parts) {
					TAU_TRY(tref no, normalizer<node>(o));
					combined = tau::build_wff_and(combined, no);
				}
				spec = combined;
				LOG_DEBUG << "Normalized spec: " << LOG_FM(spec);
				// The goto skips the disjunction check below, so make it
				// here: a disjunction over an input that the parts of
				// different types leave to the safety pipeline would have
				// each disjunct decided alone, before the inputs are known.
				if (disjunction_needs_game<node>(spec_as_given, spec)) {
					LOG_DEBUG << "A disjunct would be chosen before its "
						"inputs are known: the spec goes to the LTL "
						"pipeline";
					disjunction_route = true;
					spec = spec_as_given;
				}
				goto post_normalization;
			}
		}
	}
	// Find a satisfiable unbound continuation from spec.
	// Skip the safety-pipeline normalizer for a formula the game will
	// handle: ltl_to_safety_formula_full below applies its own LTL-specific
	// transform, so the general normalizer must not touch spec first.
	if (!realizability_has_game_operators<node>(spec) && !witness_ltl_route
		&& !block_route && !rules_by_game)
	{
		TAU_TRY(tref nr, normalizer_keeping_parts<node>(spec));
		spec = nr;
		LOG_DEBUG << "Normalized spec: " << LOG_FM(spec);
		if (disjunction_needs_game<node>(spec_as_given, spec)) {
			LOG_DEBUG << "A disjunct would be chosen before its inputs "
				"are known: the spec goes to the LTL pipeline";
			disjunction_route = true;
			spec = spec_as_given;
		}
	}
post_normalization:
	// Full LTL formulas (F/U/R/W) need a different execution strategy.
	// Convert the realizable LTL spec to an equivalent safety (always) formula
	// that the existing interpreter pipeline can execute step-by-step.
	//
	// We use the `_full` variant so that, when ltlsynt produces a strategy
	// automaton (multi-state or single-state Mealy), we can cache the
	// ltl_aba_solution on the interpreter for downstream introspection
	// (current_state, visualise_mealy_dot, determinise, boundary_traces).
	std::optional<ltl_aba_solution<node>> ltl_sol;
	std::vector<std::string> since_aux_anchor;
	if (realizability_has_game_operators<node>(spec) || witness_ltl_route
		|| counter_route || disjunction_route || block_route || rules_by_game)
	{
		// A specification with a part that no road decides has no strategy
		// of its own. With each such part false it is a specification that
		// implies it, whose program is one of it, and the program `realizable`
		// answers T for (with_undecided_parts_as). Every output the
		// specification names stays an output of the run.
		if (!witness_ltl_route && !block_route)
			for (size_t moves = 0; moves < 2; ++moves)
				if (const tref played = with_undecided_parts_as<node>(
					spec, false, moves); played)
		{
			// a value named at step 0 is played where the bounded question
			// of `realizable` finds that a program can name one
			if (moves) {
				const auto can = fixpoint_route_verdict_within<node>(
					played, undecided_question_work);
				if (!can.has_value()
					|| can.value() != fixpoint_verdict::realizable) break;
			}
			// Bounded as the question of `realizable` is
			// (is_ltl_aba_realizable). The data game may do more work: it
			// makes the program and not the verdict alone.
			auto i = [&] {
				const ltlsynt_question_scope small(ltlsynt_side_question);
				const data_game_work_scope quick(size_t{1} << 25);
				const undecided_parts_scope fewer(
					undecided_parts<node>(spec));
				return make_interpreter(played, given);
			}();
			if (i.has_value()) {
				LOG_DEBUG << "The run plays the specification with its "
					"undecided parts false: " << LOG_FM(played);
				auto kept = i.value().keep_written_outputs(spec, played);
				i.value().written_spec_ = tau::geth(spec_as_given);
				if (kept.has_value()) return i;
			}
		}
		// An uninterpreted constant is one value for the whole run, chosen
		// once, before the first input, as `realizable` decides it (README
		// "Variables and uninterpreted constants"). The run chooses the
		// values from those the game is won for (ltl_constants_condition)
		// and then plays the specification with the values in it: no
		// step chooses a constant again, and nothing of the constant is
		// left for a step to read. A constant a left `{ }` block reads
		// (block_route) is one of them: the game reads the condition the
		// block places on it, and its value is put into the block too.
		auto reads_constants = [&](tref fm) {
			return tau::get(fm).find_top(is_uconst<node>)
				|| (block_route && block_reading_constant<node>(fm));
		};
		if (game_constants.empty() && reads_constants(spec)) {
			auto cond_r = ltl_constants_condition<node>(spec);
			tref cond = cond_r.has_value() ? cond_r.value() : nullptr;
			if (!cond || tau::get(cond).equals_F()) {
				fold_rejected(safety_failures, false);
				append_rejected_candidate(r, "the game gives no values "
					"of the uninterpreted constants to run with",
					TAU_TO_STR(spec), std::move(cond_r).report());
				if (cond) return r.with_assert_check_error(code::unsat,
					"Tau specification is not executable: it is "
					"unrealizable, no choice of the uninterpreted "
					"constants and of output values keeps it for all "
					"inputs");
				return r.with_assert_check_error(code::solver_error,
					"UNKNOWN: the values of the uninterpreted constants, "
					"chosen once before the first step, could not be "
					"computed (neither the data game over formulas nor "
					"the strategy of the abstraction decides the "
					"specification), so it cannot be executed");
			}
			{
				report rep = std::move(cond_r).report();
				rep.demote_errors_to_warnings();
				r.append(std::move(rep));
			}
			// every constant of the specification gets a value; one the
			// condition leaves free gets its type's default
			TAU_TRY(game_constants, choose_constant_values<node>(cond,
				block_route ? constants_deep<node>(spec)
					: constants_of<node>(spec)));
		}
		// also when the step-counter route comes back with the
		// specification as given
		if (!game_constants.empty()) {
			if (!spec_with_constants) spec_with_constants = spec;
			subtree_map<node, tref> values;
			for (const auto& [c, v] : game_constants)
				values.emplace(c->get(), v->get());
			spec = block_route
				? read_chosen_constants_deep<node>(spec, values)
				: rewriter::replace<node>(spec, values);
			LOG_DEBUG << "The specification the run plays, with the "
				"values of its constants: " << LOG_FM(spec);
		}
		// choose_constant_values gives every constant of the
		// specification a value
		if (reads_constants(spec))
			return r.with_assert_check_error(code::internal_error,
				"an uninterpreted constant of the specification got no "
				"value before the first step");
		LOG_DEBUG << "LTL pipeline: synthesize a strategy and execute it "
			"as a safety formula: " << LOG_FM(spec);
		tref safety_spec;
		std::optional<ltl_aba_solution<node>> sol_opt;
		std::vector<std::string> unanchored_aux;
		std::shared_ptr<data_game_strategy<node>> data_strategy;
		bool unrealizable = false;
		// A specification with hidden outputs (a compiled program-set
		// expression) executed as a safety formula carries every hidden
		// output and can be too large to normalize, so the data game,
		// whose provider solves one move per step, is asked first. It
		// needs the game skeleton of the default path (no propositional
		// shortcut) and a synthesis even when the specification has no
		// future operator.
		std::optional<decltype(ltl_to_safety_formula_full<node>(spec,
			&data_strategy, counter_route, &unrealizable))> by_game;
		if (witness_ltl_route) {
			struct restore_synthesis {
				bool outer;
				~restore_synthesis() {
					ltl_propositional_synthesis = outer;
				}
			} restore{ ltl_propositional_synthesis };
			ltl_propositional_synthesis = false;
			auto tried = ltl_to_safety_formula_full<node>(spec,
				&data_strategy, true, &unrealizable);
			if (tried.has_value() && data_strategy) {
				LOG_DEBUG << "Hidden-output spec: the data game gives "
					"the strategy";
				by_game = std::move(tried);
			} else {
				data_strategy = nullptr;
				unrealizable = false;
				append_rejected_candidate(r, "the data game gives no "
					"strategy to play", TAU_TO_STR(spec),
					std::move(tried).report());
			}
		}
		// A run of data-game strategies: no spec part is solved.
		auto play_game = [&](std::shared_ptr<step_provider<node>> provider,
			std::optional<ltl_aba_solution<node>> view) -> decltype(r)
		{
			std::vector<htrefs> no_ctn;
			std::vector<std::pair<htrefs, htref>> no_spec;
			union_find_with_sets<decltype(stream_comp), node>
				no_partition(stream_comp);
			assignment<node> memory;
			auto i = interpreter{ no_ctn, no_spec, no_partition, memory,
				ctx_eff };
			i.bool_carrier_ = get_ba_type_id<node>(bool_carrier_type<node>());
			i.constants_ = game_constants;
			i.constant_order_ = constant_order;
			i.text_constants_ = text_constants;
			i.written_terms_ = written_terms;
			// the Mealy view, when the strategy plays one
			if (view) i.cached_solution = std::move(view);
			i.provider_ = std::move(provider);
			i.compute_lookback_and_initial();
			i.note_quoted_update_inputs(spec);
			subtree_map<node, size_t> output_streams, input_streams;
			if (auto collected = r.merge_take(
				i.collect_output_streams(spec, output_streams));
				!collected) return std::move(r);
			if (auto collected = r.merge_take(
				i.collect_input_streams(spec, input_streams));
				!collected) return std::move(r);
			if (spec_with_constants) {
				if (auto collected = r.merge_take(i.collect_output_streams(
					spec_with_constants, output_streams)); !collected)
						return std::move(r);
				if (auto collected = r.merge_take(i.collect_input_streams(
					spec_with_constants, input_streams)); !collected)
						return std::move(r);
			}
			// Inputs first: opening an output file truncates it, and a run
			// whose input is missing must leave it alone.
			if (auto rebuilt = r.merge_take(
				i.rebuild_inputs(input_streams)); !rebuilt)
					return std::move(r);
			if (auto rebuilt = r.merge_take(
				i.rebuild_outputs(output_streams)); !rebuilt)
					return std::move(r);
			fold_rejected(safety_failures, true);
			// the values, printed once the run is accepted
			print_chosen_constants<node>(i.constants_, constant_order);
			return r.with_assert_check_value(std::move(i));
		};
		// The parts of the specification that share no output
		// (ltl_output_groups), each with its own data-game strategy: empty
		// unless every part has one. The reports of the parts go to
		// part_reports, and a part without a strategy to failed_part.
		std::vector<report> part_reports;
		tref failed_part = nullptr;
		auto part_providers = [&]() {
			std::vector<std::shared_ptr<data_game_step_provider<node>>>
				providers;
			const trefs parts = ltl_played_parts<node>(spec);
			const ltl_part_scope part_scope;
			for (tref part : parts) {
				std::shared_ptr<data_game_strategy<node>> part_strategy;
				bool part_unrealizable = false;
				auto got = ltl_to_safety_formula_full<node>(part,
					&part_strategy, rules_by_game, &part_unrealizable);
				const bool made = got.has_value() && part_strategy;
				part_reports.push_back(std::move(got).report());
				if (!made) {
					failed_part = part;
					providers.clear();
					return providers;
				}
				providers.push_back(std::make_shared<
					data_game_step_provider<node>>(
						std::move(part_strategy), part));
			}
			return providers;
		};
		auto play_parts = [&](std::vector<std::shared_ptr<
			data_game_step_provider<node>>> providers)
		{
			LOG_DEBUG << "Each output group plays its own data-game "
				"strategy";
			for (report& rep : part_reports) r.append(std::move(rep));
			part_reports.clear();
			return play_game(std::make_shared<
				composite_step_provider<node>>(
					std::move(providers)), std::nullopt);
		};
		// ltl-compositional: the parts that share no output each play
		// their own data-game strategy, when every part has one. So does
		// a spec that reads more stream positions than a verdict decides
		// whole (ltl_split_verdict_above): one game over all the parts
		// grows exponentially with them. Below that the whole spec plays
		// first, and the parts play when it gives no strategy (below):
		// the route of the verdict (decide_ltl_aba_realizable), so the
		// self-check of a verdict runs this same program.
		const bool parts_first = ltl_parts_first<node>(spec);
		const bool may_split = !witness_ltl_route && !counter_route
			&& !disjunction_route;
		if (parts_first && may_split) {
			if (auto providers = part_providers(); !providers.empty())
				return play_parts(std::move(providers));
			if (failed_part) {
				report parts_rep;
				for (report& rep : part_reports)
					parts_rep.append(std::move(rep));
				append_rejected_candidate(r, "a part of the "
					"specification has no data-game strategy; it "
					"runs as a whole", TAU_TO_STR(failed_part),
					std::move(parts_rep));
			}
			part_reports.clear();
		}
		auto full = by_game ? std::move(*by_game)
			: ltl_to_safety_formula_full<node>(spec, &data_strategy,
				counter_route || disjunction_route || block_route
					|| rules_by_game,
				&unrealizable);
		// The whole spec gives no strategy: the parts are tried second, as
		// the verdict tries them, and play when each gives one. The whole
		// is then a rejected candidate; otherwise its answer stands, and
		// the reports of the parts are dropped.
		if (!parts_first && may_split
			&& (!full.has_value()
				|| (!data_strategy && !std::get<0>(full.value()))))
		{
			if (auto providers = part_providers(); !providers.empty()) {
				append_rejected_candidate(r, "the specification as one "
					"game has no strategy; its parts each play their "
					"own", TAU_TO_STR(spec), std::move(full).report());
				return play_parts(std::move(providers));
			}
			part_reports.clear();
		}
		if (!full.has_value()) {
			// No strategy refutes the spec only when it was shown
			// unrealizable on the way. Any other failure (a give-up, a
			// refusal) leaves it undecided: the answer keeps the code of
			// that failure, never unsat.
			if (!unrealizable) {
				// a refutation nested in the failure did not decide it
				demote_errors_with_code(full.report(), code::unsat);
				const code failed = last_error_code(full.report())
					.value_or(code::solver_error);
				// a strategy whose encoding is too large to execute
				// says so, with its size
				const std::string too_large = failed
					== code::out_of_range
					? encoding_too_large_message(full.report())
					: std::string{};
				fold_failures(false, { &safety_failures });
				r.merge(std::move(full));
				if (!too_large.empty()) return no_verdict(failed,
					"Tau specification is not executable: "
					+ too_large);
				return no_verdict(failed, "Tau specification is not "
					"executable: no strategy was synthesised (see "
					"`realizable`)");
			}
			fold_failures(true, { &safety_failures });
			r.merge(std::move(full));
			return r.with_assert_check_error(code::unsat,
				"Tau specification is not executable: no strategy "
				"was synthesised (see `realizable`)");
		}
		std::tie(safety_spec, sol_opt, unanchored_aux) =
			std::move(full.value());
		r.merge(std::move(full));
		// The data game decided the spec: its strategy chooses every
		// step's outputs.
		if (data_strategy) {
			LOG_DEBUG << "The data game decided the spec: its strategy "
				"chooses the outputs of every step";
			std::optional<ltl_aba_solution<node>> view;
			if (data_strategy->view) view = *data_strategy->view;
			return play_game(std::make_shared<
				data_game_step_provider<node>>(
					std::move(data_strategy), spec), std::move(view));
		}
		// unrealizable, undecided or not encodable as a safety formula;
		// `realizable` tells which
		if (!safety_spec
			&& (counter_route || disjunction_route || rules_by_game)) {
			// This route decides the spec as given: shown unrealizable,
			// it is refuted, whatever the safety pipeline left undecided.
			fold_failures(unrealizable, { &safety_failures });
			if (unrealizable) return r.with_assert_check_error(
				code::unsat, "Tau specification is unsat");
			return no_verdict(code::solver_error,
				"UNKNOWN: whether the Tau specification is "
				"realizable could not be decided, so it cannot "
				"be executed");
		}
		if (!safety_spec && unrealizable) {
			fold_failures(true, { &safety_failures });
			return r.with_assert_check_error(code::unsat,
				"Tau specification is not executable: it is "
				"unrealizable, no choice of output values keeps "
				"it for all inputs");
		}
		// not shown unrealizable: no verdict
		if (!safety_spec) {
			fold_failures(false, { &safety_failures });
			return no_verdict(code::solver_error,
				"Tau specification is not executable: no strategy "
				"was synthesised (see `realizable`)");
		}
		ltl_sol = std::move(sol_opt);
		since_aux_anchor = std::move(unanchored_aux);
		// Normalize the derived safety formula and recurse with it.
		// The encoding of a strategy was measured as it was built
		// (encode_mealy_as_safety), and is measured again before this
		// normalization, which recurses over it, and after it: its
		// normal form can be a longer chain, which the walks below
		// recurse over. One too large is refused with its size rather
		// than overflow the stack.
		const size_t states = ltl_sol ? ltl_sol->aut.num_states : 0;
		// A safety formula of the strategy that cannot run is no answer
		// while the data game on formulas over the same skeleton gives a
		// strategy to play: `failed`, why the formula cannot run, is then
		// a losing candidate.
		auto play_data_game_instead = [&](report& failed,
			std::string_view why) -> std::optional<decltype(r)>
		{
			if (!ltl_sol || ltl_sol->game_skeleton.empty())
				return std::nullopt;
			std::shared_ptr<data_game_strategy<node>> played;
			auto game = solve_data_game<node>(ltl_sol->game_skeleton,
				ltl_sol->atoms, ltl_sol->input_props,
				ltl_sol->output_props, true, &played);
			if (!played) {
				append_rejected_candidate(r, "the data game gives no "
					"strategy to play", TAU_TO_STR(spec),
					std::move(game).report());
				return std::nullopt;
			}
			LOG_DEBUG << "The safety formula of the strategy cannot run: "
				"the data game on formulas gives the strategy to play";
			append_rejected_candidate(r, why, TAU_TO_STR(safety_spec),
				std::move(failed));
			r.merge(std::move(game));
			std::optional<ltl_aba_solution<node>> view;
			if (played->view) view = *played->view;
			return play_game(std::make_shared<
				data_game_step_provider<node>>(std::move(played), spec),
				std::move(view));
		};
		auto refuse_encoding = [&]() -> decltype(r) {
			const std::string too_large =
				::idni::tau_lang::strategy_too_large_message();
			report refused;
			refused.error(code::out_of_range, too_large);
			if (auto played = play_data_game_instead(refused,
				"the safety formula of the strategy is too large to "
				"execute")) return std::move(*played);
			fold_failures(false, { &safety_failures });
			return no_verdict(code::out_of_range,
				"Tau specification is not executable: " + too_large);
		};
		if (ltl_sol && encoding_too_large<node>(safety_spec, states,
			"before the normalization the interpreter makes of it"))
				return refuse_encoding();
		auto normalized = normalizer<node>(safety_spec);
		if (!normalized.has_value()) {
			if (auto played = play_data_game_instead(normalized.report(),
				"the safety formula of the strategy does not normalize"))
					return std::move(*played);
			r.merge(std::move(normalized));
			return r;
		}
		const tref nr = normalized.value();
		r.merge(std::move(normalized));
		if (ltl_sol && encoding_too_large<node>(nr, states,
			"in the normal form the interpreter runs"))
				return refuse_encoding();
		spec = nr;
		LOG_DEBUG << "Safety formula of the synthesized strategy, "
			"normalized: " << LOG_FM(spec);
	}
	// One report per rejected clause, kept with the clause that lost it.
	// Folded into r on return: demoted to warnings if another clause
	// succeeds, kept as errors if none does.
	std::vector<std::pair<tref, report>> clause_failures;
	// For each spec clause, we check if it is executable
	// The first executable clause is run.
	trefs clauses_to_try;
	for (tref clause : expression_paths<node>(spec))
		clauses_to_try.push_back(clause);
	// The values of the constants must not depend on the order the clauses
	// are tried in: normalization leaves them in an order that follows the
	// session (its order of atoms), and no order of derived clauses is a
	// function of the text. So with several clauses the values are chosen
	// first, once for the whole specification, from the condition under
	// which SOME clause is executable (the disjunction over the clauses of
	// the conditions of their parts), by the one chooser, which solves it.
	// The clauses are then tried with these values in them;
	// which of the clauses executable at the SAME values runs is, as for a
	// specification without constants, the first normalization left.
	// (One clause: its parts choose below, each from its own condition;
	// parts that share a constant are one part.)
	std::vector<std::pair<htref, htref>> spec_constants = game_constants;
	if (clauses_to_try.size() > 1
		&& tau::get(spec).find_top(is_uconst<node>))
	{
		tref some_clause = tau::_F();
		for (tref clause : clauses_to_try) {
			union_find_with_sets<decltype(stream_comp), node> parts_of(
				stream_comp);
			const int_t aw_warm_up =
				always_lookback_of_clause<node>(clause);
			tref all_parts = tau::_T();
			for (auto& [part, out_rep] : create_spec_partition(clause,
				parts_of))
			{
				tref part_t = read_chosen_constants<node>(part->get(),
					game_constants);
				if (!tau::get(part_t).find_top(is_uconst<node>)) continue;
				TAU_TRY(tref part_cond, constants_condition_of_part<node>(
					part_t, aw_warm_up));
				all_parts = tau::build_wff_and(all_parts, part_cond);
				if (tau::get(all_parts).equals_F()) break;
			}
			some_clause = tau::build_wff_or(some_clause, all_parts);
			if (tau::get(some_clause).equals_T()) break;
		}
		LOG_DEBUG << "Condition on the uninterpreted constants under which "
			"some clause is executable: " << LOG_FM(some_clause);
		// No clause executable for any values: the clauses say why below.
		// The chooser refutes a condition that is not written F the same
		// way (code unsat), and the clauses then say why too; any other
		// failure of the chooser refuses the run with its reason.
		if (!tau::get(some_clause).equals_F()) {
			auto chosen = choose_constant_values<node>(some_clause,
				constants_of<node>(some_clause));
			if (!chosen.has_value() && report_refutes(chosen.report()))
				LOG_DEBUG << "No values of the uninterpreted constants "
					"make a clause executable: the clauses say why";
			else {
				auto values = r.merge_take(std::move(chosen));
				if (!values) return r;
				for (const auto& cv : *values)
					spec_constants.push_back(cv);
			}
		}
	}
	for (tref clause : clauses_to_try) {
		LOG_DEBUG << "Clause to make executable: " << LOG_FM(clause);
		bool rejected = false;
		auto prepared = prepare_safety_clause(clause, ctx_eff,
			spec_constants, ltl_sol, since_aux_anchor, rejected);
		if (rejected) {
			LOG_DEBUG << "Clause rejected, a part has no executable "
				"spec: " << LOG_FM(clause);
			clause_failures.emplace_back(clause, std::move(prepared).report());
			continue;
		}
		TAU_TRY(auto i, std::move(prepared));
		// Every constant of the specification gets its value before the
		// first step: a constant is one symbol of the signature, one value
		// for the whole run. One that no part reads any more (folded away
		// by normalization) takes its type's default, so that an input or
		// an update that names it reads that value.
		// (A constant the text names that construction folded away before
		// the specification reached here is no symbol of it: it takes the
		// same default when an input first names it, text_constants_.)
		{
			auto name_of = [](tref c) {
				tref u = tau::get(c).find_top(is_uconst<node>);
				return u ? tau::get(u).get_string() : std::string{};
			};
			std::vector<std::string> valued;
			for (const auto& cv : i.constants_)
				valued.push_back(name_of(cv.first->get()));
			trefs unvalued;
			for (tref c : constants_deep<node>(spec_as_given)) {
				const std::string n = name_of(c);
				if (n.empty() || std::ranges::find(valued, n)
					!= valued.end()) continue;
				valued.push_back(n);
				unvalued.push_back(c);
			}
			if (!unvalued.empty()) {
				TAU_TRY(auto defaults, choose_constant_values<node>(
					tau::_T(), unvalued));
				for (const auto& cv : defaults)
					i.constants_.push_back(cv);
			}
		}
		i.constant_order_ = constant_order;
		i.text_constants_ = text_constants;
		i.written_terms_ = written_terms;

		// rebuild io streams according to the SELECTED clause:
		// collecting from the whole spec would open (and truncate) file
		// outputs and prompt console inputs referenced only in
		// rejected clauses. update() already collects per chosen spec.
		subtree_map<node, size_t> output_streams;
		if (auto collected = r.merge_take(
			i.collect_output_streams(clause, output_streams));
			!collected) return r;
		i.note_quoted_update_inputs(clause);
		subtree_map<node, size_t> input_streams;
		if (auto collected = r.merge_take(
			i.collect_input_streams(clause, input_streams));
			!collected) return r;
		if (spec_with_constants) {
			if (auto collected = r.merge_take(i.collect_output_streams(
				spec_with_constants, output_streams)); !collected) return r;
			if (auto collected = r.merge_take(i.collect_input_streams(
				spec_with_constants, input_streams)); !collected) return r;
		}
		if (auto rebuilt = r.merge_take(
			i.rebuild_inputs(input_streams)); !rebuilt) return r;
		if (auto rebuilt = r.merge_take(
			i.rebuild_outputs(output_streams)); !rebuilt) return r;

		i.provider_ = std::make_shared<solve_step_provider<node>>();

		LOG_DEBUG << "Clause selected, executable parts: "
			<< LOG_VAL(i.ubt_ctn);

		// This clause won; the others' reports still fold in, demoted,
		// so the report keeps why they lost without the result reading
		// as a failure.
		fold_rejected(safety_failures, true);
		fold_rejected(clause_failures, true);
		print_chosen_constants<node>(i.constants_, constant_order);
		return r.with_assert_check_value(std::move(i));
	}
	if (!counter_route && !ltl_sol
		&& reads_fixed_step_in_temporal_part<node>(spec_as_given))
	{
		LOG_DEBUG << "No clause executable and a temporal part reads a "
			"fixed step: retry through the LTL pipeline";
		safety_failures = std::move(clause_failures);
		counter_route = true;
		spec = spec_as_given;
		goto post_normalization;
	}
	// The spec is unsat only when every clause was refuted, and so was each
	// one of the route tried before. A clause whose check gave up at a
	// limit, or failed otherwise, leaves the spec undecided: the answer is
	// then that failure, whose own error comes last.
	auto refuted = [](const std::vector<std::pair<tref, report>>& fails) {
		return std::ranges::all_of(fails, [](const auto& f) {
			return report_refutes(f.second); });
	};
	if (!refuted(safety_failures) || !refuted(clause_failures)) {
		LOG_DEBUG << "No clause of the spec is executable, and not every "
			"clause was refuted: no verdict";
		fold_failures(false, { &safety_failures, &clause_failures });
		// a refutation nested in a failure did not decide it
		demote_errors_with_code(r.report(), code::unsat);
		if (r.has_error()) return r;
		return r.with_assert_check_error(code::internal_error,
			"a clause of the specification was rejected without a reason");
	}
	// Given specification is not realizable. Every clause was refuted, so
	// none failed otherwise: a clause whose constants got no values (the
	// chooser's error, code::solver_error) is not refuted and was answered
	// above.
	LOG_DEBUG << "No clause of the spec is executable: the spec is unsat";
	fold_rejected(safety_failures, false);
	fold_rejected(clause_failures, false);
	return r.with_assert_check_error(code::unsat, "Tau specification is unsat");
}

/** @internal @copydoc interpreter::make_table_interpreter @endinternal */
template <NodeType node>
result<interpreter<node>>
	interpreter<node>::make_table_interpreter(
		const io_context<node>& ctx,
		std::shared_ptr<step_provider<node>> provider,
		int_t lookback, int_t highest_initial_pos,
		const trefs& live_probe_atoms,
		const std::vector<std::pair<tref, tref>>& constants)
{
	result<interpreter<node>> r;
	// Empty spec-side state: table mode has no normalized spec to derive
	// ubt_ctn / original_spec / output_partition from.
	std::vector<htrefs> empty_ubt_ctn;
	std::vector<std::pair<htrefs, htref>> empty_spec;
	union_find_with_sets<decltype(stream_comp), node> empty_partition(stream_comp);
	assignment<node> empty_memory;
	interpreter i{ empty_ubt_ctn, empty_spec, empty_partition, empty_memory, ctx };
	i.bool_carrier_ = get_ba_type_id<node>(bool_carrier_type<node>());
	// The raw ctor derived these (as 0) from the empty ubt_ctn above; a table
	// has no spec to derive them from, so they are baked in by the caller.
	i.lookback = lookback;
	i.highest_initial_pos = highest_initial_pos;
	// Mirrors compute_lookback_and_initial(): without this, formula_time_point
	// stays 0 and a step-0 lookback atom resolves to a negative, never-written
	// memory position instead of catching up first like the solve path does.
	i.formula_time_point = run_reach(i.time_point, lookback);
	i.provider_ = std::move(provider);
	i.live_probe_atoms.reserve(live_probe_atoms.size());
	for (tref a : live_probe_atoms)
		i.live_probe_atoms.push_back(tree<node>::geth(a));
	for (const auto& [c, v] : constants) {
		i.constants_.emplace_back(tree<node>::geth(c), tree<node>::geth(v));
		i.constant_order_.push_back(uconst_name_and_type<node>(c).first);
		i.text_constants_.push_back(tree<node>::geth(c));
	}

	subtree_map<node, size_t> current_inputs;
	for (const auto& [var, sid] : ctx.inputs) current_inputs[var->get()] = sid;
	if (auto rebuilt = r.merge_take(i.rebuild_inputs(current_inputs));
		!rebuilt) return r;

	subtree_map<node, size_t> current_outputs;
	for (const auto& [var, sid] : ctx.outputs) current_outputs[var->get()] = sid;
	if (auto rebuilt = r.merge_take(i.rebuild_outputs(current_outputs));
		!rebuilt) return r;

	print_chosen_constants<node>(i.constants_, i.constant_order_);
	return r.with_value(std::move(i));
}

/** @internal @copydoc interpreter::create_spec_partition @endinternal */
template <NodeType node>
std::vector<std::pair<htref, htref>>
interpreter<node>::create_spec_partition(tref spec, auto& output_partition) {
	// Get CNF clauses of DNF clause
	trefs clauses = get_cnf_wff_clauses<node>(spec);
	// Split each always statement into conjuncts again
	for (size_t i = 0; i < clauses.size(); ++i) {
		if (tau::get(clauses[i]).child_is(tau::wff_always)) {
			trefs aw_clauses;
			for (tref c : get_cnf_wff_clauses<node>(
				tau::trim2(clauses[i])))
				for (tref guarded : clauses_behind_guard<node>(c))
					aw_clauses.push_back(guarded);
			DBG(assert(!aw_clauses.empty()));
			clauses[i] = tau::build_wff_always(aw_clauses[0]);
			for (size_t j = 1; j < aw_clauses.size(); ++j) {
				clauses.push_back(
					tau::build_wff_always(aw_clauses[j]));
			}
		}
	}
	// Compute sets of output streams
	std::vector<std::pair<htref, htref>> partition;
	for (tref c : clauses) {
		const trefs ostreams = outputs_and_constants_of<node>(c);
		// Save collection of output streams into union find
		if (!ostreams.empty()) output_partition.insert(ostreams.front());
		for (size_t i = 1; i < ostreams.size(); ++i) {
			output_partition.merge(ostreams[i-1], ostreams[i]);
		}
		if (!ostreams.empty())
			partition.emplace_back(tree<node>::geth(c),
				tree<node>::geth(output_partition.find(ostreams.front())));
		else partition.emplace_back(tree<node>::geth(c), htref{});
	}
	for (size_t i = 0; i < partition.size(); ++i) {
		// If no output/uninterpreted constants are present, skip
		if (!partition[i].second) continue;
		for (size_t j = i+1; j < partition.size(); ++j) {
			// If no output/uninterpreted constants are present, skip
			if (!partition[j].second) continue;
			// Check overlap between output streams of clauses
			if (output_partition.connected(partition[i].second->get(), partition[j].second->get())) {
				// If there is an overlap, conjunct the spec parts
				partition[i].first = tree<node>::geth(tau::build_wff_and(
					partition[i].first->get(), partition[j].first->get()));
				// j is a bounded container index.
				erase_at(partition, j);
				--j;
			}
		}
		// Unsqueeze always statements again
		partition[i].first = tree<node>::geth(unsqueeze_always(partition[i].first->get()));
	}
	return partition;
}

// Disjunction of a part's ordered alternatives -- the part's semantic formula.
template <NodeType node>
static tref part_alts_fm(const htrefs& alts) {
	using tau = tree<node>;
	trefs fms;
	fms.reserve(alts.size());
	for (const htref& h : alts) fms.push_back(h->get());
	return tau::build_wff_or(fms);
}

// The semantic formula of a partitioned spec under I1: the conjunction over
// parts of the disjunction of each part's ordered alternatives. Only used
// for the packed `this` stream, telemetry and semantic checks -- never
// stored, so the alternatives themselves keep growing additively.
template <NodeType node>
static tref combined_spec_fm(
	const std::vector<std::pair<htrefs, htref>>& parts)
{
	using tau = tree<node>;
	trefs part_fms;
	part_fms.reserve(parts.size());
	for (const auto& [alts, _] : parts)
		part_fms.push_back(part_alts_fm<node>(alts));
	return tau::build_wff_and(part_fms);
}

// Defined here rather than beside the other interpreter members: the call to
// combined_spec_fm is not found by ADL, so it has to be declared above this
// point for two-phase lookup.
template <NodeType node>
tref interpreter<node>::spec_partition_fm(
	const std::vector<std::pair<htrefs, htref>>& parts)
{
	return unsqueeze_always(combined_spec_fm<node>(parts));
}

// True for an LTL state-variable name: Mealy "o__ltl_ms<i>__", S-operator
// "o__ltl_s<i>__" or step-counter "o__ltl_ctr...".
template <NodeType node>
static bool is_ltl_state_var_name(const std::string& name) {
	return (name.size() > 9 && name.compare(0, 9, "o__ltl_ms") == 0)
		|| (name.size() > 8 && name.compare(0, 8, "o__ltl_s") == 0)
		|| (name.size() > 10 && name.compare(0, 10, "o__ltl_ctr") == 0);
}

// True if any io_var inside `part` is one of those state variables.
template <NodeType node>
static bool mentions_ltl_state_var(tref part) {
	using tau = tree<node>;
	bool found = false;
	auto f = [&found](tref n) {
		if (found) return false;
		if (tau::get(n).is(tau::io_var)
			&& is_ltl_state_var_name<node>(
				get_var_name<node>(tau::trim(n))))
		{
			found = true;
			return false;
		}
		return true;
	};
	pre_order<node>(part).visit_unique(f);
	return found;
}

// True if any io_var inside `part` is the stream called `name`.
template <NodeType node>
static bool mentions_input_stream(tref part, const std::string& name) {
	using tau = tree<node>;
	bool found = false;
	auto f = [&](tref n) {
		if (found) return false;
		if (tau::get(n).is(tau::io_var)
			&& get_var_name<node>(tau::trim(n)) == name)
		{
			found = true;
			return false;
		}
		return true;
	};
	pre_order<node>(part).visit_unique(f);
	return found;
}

/**
 * @brief Definitional propagation of a step formula (GitHub #126).
 *
 * A guard that reads a value the same step's definitions determine is not
 * folded by the syntactic simplification, so `expression_paths` enumerates
 * one path per such guard. When `interpreter::definitional_propagation` is
 * on: normalize @p part_at_t once, substitute every top-level `o = c` with c
 * a constant and o no input, simplify, and repeat until no new constant
 * appears. A top-level `o = c` holds in every solution, so the result is
 * equivalent and its solutions, extended by @p propagated (bf(o) -> bf(c)),
 * are exactly the original ones. Returns @p part_at_t unchanged when the
 * switch is off.
 * @param part_at_t Step formula, phrased at the step's time point.
 * @param propagated Out: receives each substituted bf(o) -> bf(c).
 * @return The propagated formula (a round that does not normalize stops the
 * rounds, demoted in the report); an error when a constant does not
 * normalize or the simplification fails.
 */
template <NodeType node>
result<tref> propagate_step_definitions(tref part_at_t,
	subtree_map<node, tref>& propagated)
{
	using tau = tree<node>;
	result<tref> r;
	if (!interpreter<node>::definitional_propagation)
		return r.with_assert_check_value(part_at_t);
	// Every round substitutes at least one variable away, so the loop is
	// bounded by the variables of the formula.
	for (;;) {
		auto pn = normalize_non_temp<node>(part_at_t);
		if (!pn.has_value()) {
			// A normalization failure just stops further rounds; the
			// formula gathered so far is still a valid, weaker answer,
			// so this round's report rides along demoted.
			append_rejected_candidate(r, "the propagation round did "
				"not normalize", TAU_TO_STR(part_at_t), std::move(pn).report());
			break;
		}
		tref normed = pn.value();
		r.merge(std::move(pn));
		part_at_t = normed;
		subtree_map<node, tref> consts, defined;
		std::vector<tref> st{part_at_t};
		while (!st.empty()) {
			tref x = st.back(); st.pop_back();
			const tau& tx = tau::get(x);
			if (tx.is(tau::wff) && tx.child_is(tau::wff_and)) {
				st.push_back(tx[0].first()); st.push_back(tx[0].second());
				continue;
			}
			if (!(tx.is(tau::wff) && tx.child_is(tau::bf_eq))) continue;
			const tau& atom = tx[0];
			tref lbf = atom[0].get(), rbf = atom[1].get();
			const bool lc = tau::get(lbf)[0].is_ba_constant();
			const bool rc = tau::get(rbf)[0].is_ba_constant();
			if (lc == rc) continue;
			tref vbf = lc ? rbf : lbf;
			if (!tau::get(vbf).child_is(tau::variable)) continue;
			// An input is no definition: the step reads its value and
			// the spec only tests it. Substituted away, an input `i = c`
			// (an alternative `i2[t] = 7 && o1[t] = 7` of a revised part)
			// would hide the input from those the step reads
			// (appear_within_lookback), and the solver would return
			// i = c as a value to write.
			if (tau::get(vbf).is_input_variable()) continue;
			// The constant may still be an unevaluated term of the
			// algebra: fold it before it is substituted and reported.
			TAU_TRY(tref cbf, normalize_ba<node>(lc ? lbf : rbf));
			if (!consts.emplace(vbf, cbf).second) continue;
			propagated.emplace(vbf, cbf);
			// The definition holds by itself. Substituted into, it would
			// compare the constant with its own folded form, and two
			// spellings of an update that the run reads by its
			// normalization alone (tau_ba::run_update) are not known to
			// be equal.
			defined.emplace(x, tau::_T());
		}
		if (consts.empty()) break;
		tref replaced = rewriter::replace<node>(
			rewriter::replace<node>(part_at_t, defined), consts);
		if (replaced == part_at_t) break;
		TAU_TRY(part_at_t,
			syntactic_formula_simplification<node>(replaced));
	}
	return r.with_assert_check_value(part_at_t);
}

// The values `output-prefer` asks of the outputs `outs` (name, type) at
// `step`, in the order the option lists them: its value, or for `prev` the
// value `memory` holds for the output at the step before. A `prev` entry with
// no value in `memory` asks nothing.
template <NodeType node>
result<std::vector<std::pair<std::string, tref>>> preferred_outputs(
	const std::vector<std::pair<std::string, size_t>>& outs, int_t step,
	const assignment<node>& memory)
{
	result<std::vector<std::pair<std::string, tref>>> r;
	std::vector<std::pair<std::string, tref>> wishes;
	if (output_prefer_param.empty()) return r.with_value(std::move(wishes));
	auto prefs = parse_output_preferences(output_prefer_param);
	if (!prefs) return r.with_value(std::move(wishes));
	for (const auto& p : *prefs)
		for (const auto& [name, tid] : outs) {
			if (name != p.stream) continue;
			tref value = nullptr;
			if (p.value == "prev") {
				auto it = memory.find(build_out_var_at_n<node>(p.stream,
					step - 1, tid));
				if (it != memory.end()) value = it->second;
			} else {
				auto cnst = r.merge_take(ba_constants<node>::get_input(p.value,
					get_ba_type_tree<node>(tid)));
				if (!cnst) {
					auto type_name = r.merge_take(
						get_ba_type_name<node>(tid));
					return r.with_error(code::parse_error,
						"failed to parse the output-prefer value for the "
						"stream",
						{{label::value, truncate_for_message(p.value)},
						 {label::name, p.stream},
						 {label::type_name, type_name.value_or(
							std::string("INVALID"))}});
				}
				value = build_bf_ba_constant<node>(cnst->first, tid);
				// A parsed value its type does not hold is refused,
				// not dropped as a preference with no value.
				if (!value) return not_a_value_of_type<node>(r, tid);
				// A named point is the constant of its name, as in an
				// input: the run's value of it. A point the run cannot
				// read gives no value; interpreter::step has warned that
				// the preference is dropped.
				if (tref point = named_point_of<node>(value))
					value = value_of_constant<node>(point,
						output_prefer_constants<node>());
			}
			if (value) wishes.emplace_back(name, value);
		}
	return r.with_value(std::move(wishes));
}

// preferred_outputs of the outputs free in `fm` at `step`, as the atoms
// `o[step] = value`. `memory` keys its streams `offset` steps later than `fm`.
template <NodeType node>
result<trefs> output_preference_atoms(tref fm, int_t step,
	const assignment<node>& memory, int_t offset)
{
	using tau = tree<node>;
	result<trefs> r;
	if (output_prefer_param.empty()) return r.with_value(trefs{});
	std::vector<std::pair<std::string, size_t>> outs;
	for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>)) {
		if (tau::get(v).is_input_variable() || !is_io_initial<node>(v)
			|| get_io_time_point<node>(v) != step) continue;
		const std::pair out(get_var_name<node>(v), find_ba_type<node>(v));
		if (!std::ranges::contains(outs, out)) outs.push_back(out);
	}
	TAU_TRY(const auto wishes, preferred_outputs<node>(outs, step + offset,
		memory));
	trefs atoms;
	for (const auto& [name, value] : wishes) {
		const size_t tid = std::ranges::find(outs, name,
			&std::pair<std::string, size_t>::first)->second;
		atoms.push_back(build_bf_eq<node>(
			build_out_var_at_n<node>(name, step, tid), value));
	}
	return r.with_value(std::move(atoms));
}

// A solution of `fm` by `solve` that keeps the most `output-prefer` atoms it
// can, the earlier ones first: all of them, else each one in order that
// leaves the formula solvable. Every solution of `fm` is a move of the
// step, so a preference never decides whether the step solves.
template <NodeType node, typename Solve>
result<std::optional<solution<node>>> solve_preferring(tref fm,
	const trefs& atoms, Solve&& solve)
{
	using tau = tree<node>;
	result<std::optional<solution<node>>> r;
	if (!atoms.empty()) {
		trefs all{ fm };
		all.insert(all.end(), atoms.begin(), atoms.end());
		TAU_TRY(auto sol, solve(tau::build_wff_and(all)));
		if (sol) return r.with_value(std::move(sol));
	}
	if (atoms.size() > 1) {
		tref kept = fm;
		std::optional<solution<node>> best;
		for (tref a : atoms) {
			tref with = tau::build_wff_and(kept, a);
			TAU_TRY(auto s, solve(with));
			if (s) { kept = with; best = std::move(s); }
		}
		if (best) return r.with_value(std::move(best));
	}
	TAU_TRY(auto sol, solve(fm));
	return r.with_value(std::move(sol));
}

// What the comparisons of a specification say about its streams of
// equality-only types, from which the outputs of such a type are chosen
// (docs/design/strings.md, "Which string a program gives";
// code_strategy::pick_outputs is the rule in a game).
template <NodeType node>
struct compared_points {
	struct stream {
		std::string name;
		size_t tid = 0;
		bool input = false;
		int_t reach = 0;           // the deepest step back it is read at
		// the fixed steps a step that is not fixed is compared with
		std::set<int_t, std::greater<int_t>> fixed;
		// the first of the streams it is compared with, directly or
		// through others
		size_t tie = 0;
	};
	std::vector<stream> streams;   // the shorter name first
	// the points named, the least first, each with the `tie` of a stream it
	// is compared with; a constant <:c> is the value the run chose for it
	std::vector<std::pair<size_t, htref>> named;
};

// An output of an equality-only type at the step played.
template <NodeType node>
struct open_point {
	tref out = nullptr;    // a bf
	size_t tid = 0;
	// The points beside it, in the order copies are taken in: the ones the
	// specification names and the values at hand of the streams it is tied to
	// (compared_points::stream::tie).
	trefs beside;
	// every point of the type that is named or held in the window
	trefs held;
	// the outputs of the type chosen before it, each with whether it is tied
	std::vector<std::pair<tref, bool>> before;
	// the last part of the step that reads it, -1 for none
	int last = -1;
};

// The value @p x of the equality-only type @p tid as a constant, the typed 0
// and 1 as the points they stand for; nullptr for a term that is no constant.
template <NodeType node>
tref point_as_constant(size_t tid, tref x) {
	using tau = tree<node>;
	const auto& t = tau::get(x);
	tref zero = pack_fresh_point<node>(tid, {});
	if (t.equals_0()) return zero;
	if (t.equals_1()) return pack_fresh_point<node>(tid, { zero });
	return t.has_child() && t[0].is_ba_constant() ? x : nullptr;
}

template <NodeType node>
bool compares_points(tref n) {
	return is_aba_comparison<node>(n)
		&& pack_type_is_equality_only<node>(find_ba_type<node>(n));
}

// Reads the specification as it is kept, `parts` with their alternatives, and
// not its executable form, which also spells out the steps of a warm-up. The
// kept form spells out a first step that has rules of its own: `[t = 0] -> o1[t]
// != i1[t]` beside `[t > 0] -> ...` is `o1[0] != i1[0]`. A comparison of fixed
// steps alone counts as asked at the latest of them, so what o1 held at step 0
// does not stand beside the outputs of every later step. An update rewrites such
// a comparison for its last step, `[t != 4] || o1[t] = i1[2]`; then i1[2] does.
template <NodeType node>
compared_points<node> read_compared_points(
	const std::vector<std::pair<htrefs, htref>>& parts,
	const std::vector<std::pair<htref, htref>>& constants)
{
	using tau = tree<node>;
	compared_points<node> c;
	using key = std::tuple<size_t, std::string, size_t>;
	auto less = [](const auto& a, const auto& b) {
		return atomless_value_order<node>(
			tau::get(a.second->get())[0].get_ba_constant(),
			tau::get(b.second->get())[0].get_ba_constant()) < 0; };
	std::map<key, typename compared_points<node>::stream> streams;
	std::vector<std::vector<key>> together; // the streams of a comparison
	std::vector<std::pair<key, htref>> named;
	auto read = [&](tref n) {
		const size_t tid = find_ba_type<node>(n);
		std::vector<key> of;
		const trefs reads = tau::get(n).select_top(
			is_child<node, tau::io_var>);
		const bool at_fixed = std::ranges::all_of(reads,
			is_io_initial<node>);
		int_t latest = 0;
		if (at_fixed) for (tref v : reads)
			latest = std::max(latest, get_io_time_point<node>(v));
		for (tref v : reads) {
			const std::string name = get_var_name<node>(v);
			of.emplace_back(name.size(), name, tid);
			auto& x = streams[of.back()];
			x.name = name;
			x.tid = tid;
			x.input = tau::get(v).is_input_variable();
			if (!at_fixed && is_io_initial<node>(v))
				x.fixed.insert(get_io_time_point<node>(v));
			else x.reach = std::max(x.reach, at_fixed
				? latest - get_io_time_point<node>(v)
				: get_io_var_shift<node>(v));
		}
		if (of.empty()) return;
		for (size_t i = 0; i < 2; ++i) {
			tref side = tau::get(n)[0].child(i);
			for (const auto& [constant, value] : constants)
				if (tau::subtree_equals(constant->get(), side)) {
					side = value->get();
					break;
				}
			if (tref p = point_as_constant<node>(tid, side))
				named.emplace_back(of[0], tau::geth(p));
		}
		together.push_back(std::move(of));
	};
	for (const auto& [alternatives, _] : parts)
		for (const htref& fm : alternatives)
			for (tref n : tau::get(fm->get()).select_top(
				compares_points<node>)) read(n);
	std::map<key, size_t> index;
	for (auto& [k, x] : streams) {
		x.tie = c.streams.size();
		index.emplace(k, x.tie);
		c.streams.push_back(std::move(x));
	}
	for (const auto& of : together) for (const key& k : of) {
		const size_t a = c.streams[index[of[0]]].tie,
			b = c.streams[index[k]].tie;
		for (auto& x : c.streams)
			if (x.tie == a || x.tie == b) x.tie = std::min(a, b);
	}
	for (const auto& [k, p] : named)
		c.named.emplace_back(c.streams[index[k]].tie, p);
	std::ranges::stable_sort(c.named, less);
	return c;
}

// The outputs of equality-only types at step `time_point` that have no value
// in `memory` yet, in the order they are chosen, the shorter name first.
// `parts` has the alternatives of each part of the step, in the order the
// parts are solved.
template <NodeType node>
result<std::vector<open_point<node>>> open_points(
	const compared_points<node>& c, const std::vector<trefs>& parts,
	const assignment<node>& memory, int_t time_point,
	int_t formula_time_point)
{
	using tau = tree<node>;
	result<std::vector<open_point<node>>> r;
	std::vector<open_point<node>> points;
	if (c.streams.empty()) return r.with_value(std::move(points));
	auto at_step = [](const auto& x, int_t step) {
		return x.input ? build_in_var_at_n<node>(x.name, step, x.tid)
			: build_out_var_at_n<node>(x.name, step, x.tid); };
	// The values at hand, in the order copies are taken in after the named
	// points; `read` tells the ones the specification reads at this step.
	struct value { size_t stream; tref point; bool read; };
	std::vector<value> at_hand;
	auto add = [&](size_t i, int_t step, bool read) {
		const auto it = memory.find(at_step(c.streams[i], step));
		tref p = it == memory.end() ? nullptr
			: point_as_constant<node>(c.streams[i].tid, it->second);
		if (p) at_hand.push_back({ i, p, read });
	};
	int_t depth = 0;
	for (const auto& x : c.streams) depth = std::max(depth, x.reach);
	for (size_t i = 0; i < c.streams.size(); ++i)
		if (c.streams[i].input) add(i, time_point, true);
	for (size_t i = 0; i < c.streams.size(); ++i) {
		const auto& x = c.streams[i];
		auto steps = x.fixed;
		for (int_t k = 1; k <= depth; ++k) steps.insert(time_point - k);
		for (int_t step : steps)
			if (step >= 0 && step < time_point) add(i, step,
				time_point - step <= x.reach || x.fixed.contains(step));
	}
	subtree_map<node, int> last;
	for (size_t part = 0; part < parts.size(); ++part)
		for (tref alternative : parts[part]) {
			if (!tau::get(alternative).find_top(compares_points<node>))
				continue;
			TAU_TRY(tref at_t, update_to_time_point<node>(alternative,
				formula_time_point));
			for (tref n : tau::get(at_t).select_top(compares_points<node>))
				for (tref v : tau::get(n).select_top(
					is_child<node, tau::io_var>))
						last[tau::get(tau::bf, v)] = (int)part;
		}
	std::vector<size_t> chosen;
	for (size_t i = 0; i < c.streams.size(); ++i) {
		const auto& x = c.streams[i];
		if (x.input) continue;
		open_point<node> p;
		p.out = at_step(x, time_point);
		p.tid = x.tid;
		if (memory.find(p.out) != memory.end()) continue;
		if (auto it = last.find(p.out); it != last.end())
			p.last = it->second;
		for (const auto& [tie, point] : c.named) {
			if (find_ba_type<node>(point->get()) != x.tid) continue;
			p.held.push_back(point->get());
			if (tie == x.tie) p.beside.push_back(point->get());
		}
		for (const value& v : at_hand) {
			if (c.streams[v.stream].tid != x.tid) continue;
			p.held.push_back(v.point);
			if (v.read && c.streams[v.stream].tie == x.tie)
				p.beside.push_back(v.point);
		}
		for (size_t j : chosen)
			if (c.streams[j].tid == x.tid) p.before.emplace_back(
				at_step(c.streams[j], time_point),
				c.streams[j].tie == x.tie);
		chosen.push_back(i);
		points.push_back(std::move(p));
	}
	return r.with_value(std::move(points));
}

// A solution of `fm`, part `part` of a step, by `solve`, in which the outputs
// `points` that `fm` leaves open stand at the points their rule chooses, one
// output after the other: at the first one not beside it that a solution
// allows, else at the first one beside it. Two points that neither stand
// beside an output nor are the value of another output of the step differ in
// nothing, so the search among the former ends at the first of these. An
// output that this part and the later ones do not read at the step takes the
// first point not beside it: a later step may compare it. `propagated` and
// `memory` have the values the step has already.
template <NodeType node, typename Solve>
result<std::optional<solution<node>>> choose_points(tref fm, int part,
	const std::vector<open_point<node>>& points,
	const subtree_map<node, tref>& propagated,
	const assignment<node>& memory, Solve&& solve)
{
	using tau = tree<node>;
	result<std::optional<solution<node>>> r;
	std::optional<solution<node>> best;
	subtree_map<node, tref> chosen;
	auto value_of = [&](tref out) -> tref {
		if (auto it = chosen.find(out); it != chosen.end())
			return it->second;
		if (auto it = propagated.find(out); it != propagated.end())
			return it->second;
		auto it = memory.find(out);
		return it != memory.end() ? it->second : nullptr;
	};
	for (const auto& p : points) {
		if (value_of(p.out)) continue;
		trefs copies = p.beside, given;
		for (const auto& [out, tied] : p.before)
			if (tref v = value_of(out);
				v && (v = point_as_constant<node>(p.tid, v)))
			{
				given.push_back(v);
				if (tied) copies.push_back(v);
			}
		auto among = [](const trefs& those, tref x) {
			return std::ranges::any_of(those, [&](tref y) {
				return tau::subtree_equals(x, y); }); };
		// the points not beside it to try, in their order
		trefs tried, taken = p.held;
		tref zero = pack_fresh_point<node>(p.tid, {});
		for (tref x : { zero, pack_fresh_point<node>(p.tid, { zero }) }) {
			taken.push_back(x);
			if (!among(p.beside, x)
				&& (tried.empty() || among(given, tried.back())))
					tried.push_back(x);
		}
		while (tried.empty() || among(given, tried.back())) {
			tried.push_back(pack_fresh_point<node>(p.tid, taken));
			taken.push_back(tried.back());
		}
		if (!tau::get(fm).find_top([&](tref n) {
			return tau::get(n).is(tau::bf)
				&& tau::subtree_equals(n, p.out); }))
		{
			if (part >= p.last) chosen.emplace(p.out, tried[0]);
			continue;
		}
		tried.insert(tried.end(), copies.begin(), copies.end());
		for (tref x : tried) {
			tref with = tau::build_wff_and(fm, tau::build_bf_eq(p.out, x));
			auto solved = solve(with);
			if (!solved.has_value()) {
				append_rejected_candidate(r, "whether an output can stand "
					"at a point could not be decided", TAU_TO_STR(with),
					std::move(solved).report());
				continue;
			}
			std::optional<solution<node>> s = std::move(solved.value());
			r.merge(std::move(solved));
			if (!s) continue;
			best = std::move(s);
			fm = with;
			chosen.emplace(p.out, x);
			break;
		}
	}
	if (!best) {
		TAU_TRY(best, solve(fm));
		if (!best) return r.with_value(std::nullopt);
	}
	for (const auto& [out, value] : chosen) best->emplace(out, value);
	return r.with_value(std::move(best));
}

/**
 * @brief Solves `step_spec` by re-running the general solver each step.
 * @tparam node Tree node type.
 */
template <NodeType node>
struct solve_step_provider : step_provider<node> {
	/// For the next produce, set by the interpreter during an attempt of
	/// the run side (far_attempt_): which parts of its step_spec, by
	/// index, are a registered part's formula, and where the notes of
	/// their solves are set aside (far_only_notes). Null otherwise.
	const std::vector<bool>* far_parts = nullptr;
	report* far_notes = nullptr;
	/// The parts of the running specification, as the interpreter keeps them,
	/// and the values it chose for the constants, set for each of its steps;
	/// null for a formula solved on its own.
	const std::vector<std::pair<htrefs, htref>>* specification = nullptr;
	const std::vector<std::pair<htref, htref>>* constants = nullptr;
	/// What they say about the streams of equality-only types, and the parts
	/// and values it was read from.
	compared_points<node> compared;
	std::vector<std::pair<htrefs, htref>> read_from;
	std::vector<std::pair<htref, htref>> read_with;

	// it keeps nothing from step to step that a clone would not find again
	std::shared_ptr<step_provider<node>> clone() const override {
		return std::make_shared<solve_step_provider>();
	}

	result<std::optional<solution<node>>> produce(
		const trefs& step_spec, const assignment<node>& memory,
		int_t time_point, int_t formula_time_point) override
	{
		std::vector<trefs> parts;
		parts.reserve(step_spec.size());
		for (tref spec_part : step_spec) parts.push_back({ spec_part });
		std::vector<size_t> chosen;
		return produce_choosing(parts, memory, time_point,
			formula_time_point, chosen);
	}

	bool chooses_alternatives() const override { return true; }

	result<std::optional<solution<node>>> produce_choosing(
		const std::vector<trefs>& parts, const assignment<node>& memory,
		int_t time_point, int_t formula_time_point,
		std::vector<size_t>& chosen) override
	{
		using tau = tree<node>;
		using tt = tau::traverser;
		result<std::optional<solution<node>>> r;
		chosen.assign(parts.size(), 0);
		// Local, provider-private view of memory: needed so a later spec_part
		// solves against the earlier parts' committed values, exactly as the
		// shared `memory` did when this loop ran inline in step(). The
		// interpreter's real memory is only updated by step()'s commit block,
		// once this function returns.
		assignment<node> local_memory = memory;
		solution<node> result;
		// Solve all state-touching conjuncts jointly: the state code choice
		// and the transition rules constraining it live in separate conjuncts,
		// and solving those in order commits to a state with no backtracking.
		// A state part has one alternative (calculate_initial_spec, update).
		std::vector<trefs> solve_parts;
		std::vector<size_t> solve_part_index;
		solve_parts.reserve(parts.size());
		// whether each of solve_parts reads a registered part's formula
		std::vector<bool> solve_far;
		solve_far.reserve(parts.size());
		{
			trefs state_parts;
			bool state_far = false;
			for (size_t i = 0; i < parts.size(); ++i) {
				const bool far_off = far_parts && far_notes
					&& i < far_parts->size() && (*far_parts)[i];
				if (parts[i].size() == 1
					&& mentions_ltl_state_var<node>(parts[i][0]))
				{
					state_parts.push_back(parts[i][0]);
					state_far = state_far || far_off;
				} else {
					solve_parts.push_back(parts[i]);
					solve_part_index.push_back(i);
					solve_far.push_back(far_off);
				}
			}
			// State choice must be committed before conjuncts reading it.
			if (!state_parts.empty()) {
				solve_parts.insert(solve_parts.begin(), trefs{
					state_parts.size() == 1 ? state_parts.front()
						: tau::build_wff_and(state_parts) });
				solve_part_index.insert(solve_part_index.begin(),
					parts.size());
				solve_far.insert(solve_far.begin(), state_far);
			}
		}
		if (specification && (read_from != *specification
			|| read_with != *constants))
		{
			read_from = *specification;
			read_with = *constants;
			compared = read_compared_points<node>(read_from, read_with);
		}
		TAU_TRY(const auto points, open_points<node>(compared, solve_parts,
			memory, time_point, formula_time_point));
		for (size_t k = 0; k < solve_parts.size(); ++k) {
			const trefs& alts = solve_parts[k];
			// a question the step-by-step executables never lead to:
			// what it notes is the attempt's only
			std::optional<far_only_notes> aside;
			if (solve_far[k]) aside.emplace(*far_notes);
			std::optional<solution<node>> solved;
			if (alts.size() == 1) {
				TAU_TRY(solved, solve_spec_part(alts[0], local_memory,
					memory, time_point, formula_time_point, points,
					(int)k));
				if (!solved) return r.with_assert_check_value(std::nullopt);
			} else {
				// The first alternative that solves is the part's: one
				// that has no solution is a rejected candidate, and the
				// reason of the failure when none does. One that gave up
				// leaves the part undecided: a later one is not taken
				// in its place (first_solvable_alternative).
				std::vector<std::pair<tref, report>> rejected;
				for (size_t a = 0; a < alts.size() && !solved; ++a) {
					auto attempt = solve_spec_part(alts[a], local_memory,
						memory, time_point, formula_time_point, points,
						(int)k);
					if (!attempt.has_value()) {
						for (auto& [candidate, rep] : rejected)
							append_rejected_candidate(r, "the alternative "
								"did not solve under the current memory",
								TAU_TO_STR(candidate), std::move(rep),
								false);
						r.append(std::move(attempt).report());
						demote_errors_with_code(r.report(), code::unsat);
						const code failed = last_error_code(r.report())
							.value_or(code::solver_error);
						return r.with_error(failed, "whether an "
							"alternative of the specification part solves "
							"under the current memory could not be "
							"decided");
					}
					if (attempt.value()) {
						solved = std::move(attempt.value());
						r.merge(std::move(attempt));
						chosen[solve_part_index[k]] = a;
						LOG_DEBUG << "Part " << solve_part_index[k]
							<< ": alternative " << a << " solves under "
							"the current memory: " << LOG_FM(alts[a]);
					} else rejected.emplace_back(alts[a],
						std::move(attempt).report());
				}
				for (auto& [candidate, rep] : rejected)
					append_rejected_candidate(r, "the alternative did not "
						"solve under the current memory",
						TAU_TO_STR(candidate), std::move(rep),
						solved.has_value());
				if (!solved) return r.with_assert_check_error(code::unsat,
					"no alternative of the specification part solves "
					"under the current memory");
			}
			auto path_sol = std::move(*solved);
			for (const auto& [var, value] : path_sol) {
				// Unfiltered: step()'s commit block decides what of
				// this actually reaches the interpreter's memory/output.
				result.emplace(var, value);
				// Local continuation for subsequent spec_parts only.
				if (tt(var) | tau::variable | tau::io_var) {
					if (get_io_time_point<node>(tau::trim(var))
						<= time_point)
						local_memory.emplace(var, value);
				} else local_memory.emplace(var, value);
			}
		}
		return r.with_assert_check_value(std::move(result));
	}

private:
	// The solution of @p spec_part, one part of the step: its first path
	// that solves, with @p local_memory holding the earlier parts' values
	// and the outputs @p points of the step chosen by their rule, this being
	// its part @p part; nullopt when each path is refuted, an error when one
	// gave up.
	result<std::optional<solution<node>>> solve_spec_part(tref spec_part,
		const assignment<node>& local_memory,
		const assignment<node>& memory, int_t time_point,
		int_t formula_time_point,
		const std::vector<open_point<node>>& points, int part)
	{
		using tau = tree<node>;
		result<std::optional<solution<node>>> r;
		if (continuation_run_inject_note) {
			report injected;
			injected.warning("an injected note of a step question "
				+ std::to_string(++continuation_run_injected_notes));
			note_pending_report(std::move(injected));
		}
		// A state-bit constraint must reach the solver as a constraint. Its
		// atoms are plain Boolean-algebra facts once the carrier is a single
		// bit, and normalization answers those with T -- satisfiable, hence
		// true -- which throws away the very choice the encoding needs
		// committed, leaving the bits to the zero fill.
		const bool state_part = mentions_ltl_state_var<node>(spec_part);
		// The substitution commutes with path enumeration, and
		// enumerating the raw formula's paths first multiplies the
		// path count by the absolute run prefix that memory already
		// decides (GitHub #115).
		TAU_TRY(tref part_at_t, update_to_time_point<node>(spec_part,
			formula_time_point));
		TAU_TRY(part_at_t, syntactic_formula_simplification<node>(
			rewriter::replace<node>(part_at_t, local_memory)));
		// A state part is left to the solver as a constraint (above).
		subtree_map<node, tref> propagated;
		if (!state_part) {
			TAU_TRY(part_at_t, propagate_step_definitions<node>(
				part_at_t, propagated));
		}
		// A solution of one path of `f`. One report per rejected
		// path, kept with the path it was tried on, demoted so a
		// solved part does not read as a failure.
		auto solve_part = [&](tref f) -> decltype(r) {
			decltype(r) pr;
			std::vector<std::pair<tref, report>> path_diag;
			// whether a path gave up instead of having no solution
			bool gave_up = false;
			auto fold_path_diag = [&](bool demote = true) {
				for (auto& [candidate, rep] : path_diag) {
					append_rejected_candidate(pr,
						"the step path did not solve",
						TAU_TO_STR(candidate), std::move(rep),
						demote);
				}
				path_diag.clear();
			};
			for (tref path : expression_paths<node>(f)) {
				tref current = path;
				// Simplify after updating stream variables
				if (!state_part) {
					auto normalized = normalize_non_temp<node>(current);
					if (!normalized.has_value()) {
						gave_up = true;
						path_diag.emplace_back(current,
							std::move(normalized).report());
						continue;
					}
					tref normed = normalized.value();
					pr.merge(std::move(normalized));
					current = normed;
				}
				// The solver must never bind an input variable
				// directly; a leftover free input here means memory
				// substitution or future-time elimination in
				// get_ubt_ctn_at missed it.
				auto step_io_vars = tau::get(current).select_top(
							is_child<node, tau::io_var>);
				for (tref v : step_io_vars) {
					bool bad = !is_io_initial<node>(v)
						|| tau::get(v).is_input_variable()
						|| get_io_time_point<node>(v) > time_point;
					if (!bad) continue;
					fold_path_diag();
					return pr.with_error(code::internal_error,
						"an unsolved stream variable remained "
						"in the step formula at this time point",
						{{label::value,
							truncate_for_message(TAU_TO_STR(v))},
						 {label::time_point, time_point}});
				}
				auto path_solution = solution_with_max_update<node>(
					current, time_point);
				if (path_solution.has_value()) {
					auto path_sol = std::move(path_solution.value());
					pr.merge(std::move(path_solution));
					fold_path_diag();
					return pr.with_value(std::move(path_sol));
				}
				if (!report_refutes(path_solution.report()))
					gave_up = true;
				path_diag.emplace_back(current,
					std::move(path_solution).report());
			}
			// No path solves: the part has no solution only when
			// each path was refuted; a path that gave up leaves it
			// undecided, and its error stands.
			if (gave_up) {
				fold_path_diag(false);
				demote_errors_with_code(pr.report(), code::unsat);
				const code failed = last_error_code(pr.report())
					.value_or(code::solver_error);
				return pr.with_error(failed, "whether the step "
					"formula has a solution could not be decided");
			}
			fold_path_diag();
			return pr.with_value(std::nullopt);
		};
		TAU_TRY(trefs atoms, output_preference_atoms<node>(part_at_t,
			time_point, memory, 0));
		auto solve_chosen = [&](tref f) -> decltype(r) {
			if (points.empty()) return solve_part(f);
			return choose_points<node>(f, part, points, propagated,
				local_memory, solve_part);
		};
		TAU_TRY(auto solved, solve_preferring<node>(part_at_t, atoms,
			solve_chosen));
		if (!solved) return r.with_assert_check_value(std::nullopt);
		auto path_sol = std::move(*solved);
		for (const auto& [pv, pval] : propagated)
			if (!path_sol.contains(pv))
				path_sol.emplace(pv, pval);
		return r.with_assert_check_value(std::move(path_sol));
	}
};

// Whether @p value is a value a step can write: a constant, 0 or 1.
template <NodeType node>
static bool is_step_value(tref value) {
	using tau = tree<node>;
	const auto& t = tau::get(value);
	return t.is(tau::bf) && (t.child_is(tau::ba_constant)
		|| t.child_is(tau::bf_t) || t.child_is(tau::bf_f));
}

// The value of the term @p value without variables, as one constant. An
// equation `o2[2] = {x}'` gives o2[2] the term on its other side, which the
// hooks leave as it is written; the run writes, compares and keeps values.
// The operators of the algebra are applied to the constants, which leaves a
// value of type tau the term it is written as; arithmetic, a cast, or an
// operator the algebra does not apply exactly is asked of the solver. A term
// with a variable, or one the algebra gives no value, is returned as it is.
template <NodeType node>
result<tref> computed_step_value(tref value) {
	using tau = tree<node>;
	result<tref> r;
	if (!tau::get(value).is(tau::bf) || is_step_value<node>(value)
		|| !get_free_vars<node>(value).empty()) return r.with_value(value);
	value = fuse_constants<node>(value);
	if (is_step_value<node>(value)) return r.with_value(value);
	const size_t tid = find_ba_type<node>(value);
	tref var = tau::get(tau::bf, tau::build_variable(tid));
	auto solved = solve<node>(tau::build_bf_eq(var, value), solver_options{
		.splitter_one = node::ba::splitter_one(get_ba_type_tree<node>(tid)),
		.mode = solver_mode::general });
	if (solved.has_value())
		for (const auto& [v, c] : solved.value())
			if (tau::subtree_equals(v, var) && is_step_value<node>(c))
				value = c;
	report asked = std::move(solved).report();
	asked.demote_errors_to_warnings();
	r.append(std::move(asked));
	return r.with_value(value);
}

// The solution of a conjunction of equalities and disequalities
// between one variable and values, over atomless types for the
// disequalities, solved variable by variable in the order they first
// appear; nullopt when `fm` has another shape. The general solver
// can take long to find a value distinct from a few given ones.
// `found` keeps the values chosen at earlier steps, the latest last,
// and `ledger` keeps the fresh values of successive steps from
// growing.
template <NodeType node>
result<std::optional<solution<node>>> solve_equality_cube(tref fm,
	std::vector<htref>& found, fresh_element_ledger& ledger)
{
	using tau = tree<node>;
	result<std::optional<solution<node>>> r;
	trefs atoms;
	std::function<bool(tref)> flatten = [&](tref n) {
		const auto& x = tau::get(n);
		if (x.equals_T()) return true;
		if (!x.has_child()) return false;
		const auto nt = x[0].value.nt;
		if (nt == tau::wff_and) {
			for (size_t i = 0; i < x[0].children_size(); ++i)
				if (!flatten(x[0].child(i))) return false;
			return true;
		}
		if (nt != tau::bf_eq && nt != tau::bf_neq) return false;
		atoms.push_back(n);
		return true;
	};
	if (!flatten(fm)) return r.with_value(std::nullopt);
	trefs vars;
	for (tref a : atoms)
		for (tref v : get_free_vars<node>(a))
			if (std::none_of(vars.begin(), vars.end(), [&](tref w) {
				return tau::subtree_equals(v, w); }))
					vars.push_back(v);
	solution<node> sol;
	for (tref var : vars) {
		const size_t tid = find_ba_type<node>(var);
		tref value = nullptr;
		inequality_system<node> sys;
		for (tref a : atoms) {
			tref g = rewriter::replace<node>(a, sol);
			trefs fv = get_free_vars<node>(g);
			if (fv.size() != 1 || !tau::subtree_equals(fv[0], var))
				continue;
			const auto& x = tau::get(g);
			if (x[0].value.nt == tau::bf_eq) {
				tref other = tau::subtree_equals(
					tau::trim(x[0].first()), var)
					? x[0].second() : x[0].first();
				if (!tau::subtree_equals(tau::trim(
					x[0].first()), var) && !tau::subtree_equals(
					tau::trim(x[0].second()), var))
						return r.with_value(std::nullopt);
				TAU_TRY(value, computed_step_value<node>(other));
				if (!is_step_value<node>(value))
					return r.with_value(std::nullopt);
			} else sys.insert(g);
		}
		// A variable of an ordered type that is no Boolean algebra
		// takes a point of the order, which the owner's solver picks.
		const bool point = pack_type_is_non_aba_omcat<node>(tid);
		if (!value && !sys.empty() && point) {
			solver_options opts;
			opts.type_id = tid;
			TAU_TRY(auto got, omcat_solve_verified<node>(sys, opts));
			if (!got) return r.with_value(std::nullopt);
			for (const auto& [k, kv] : *got)
				if (tau::subtree_equals(tau::get(k).child_is(
					tau::variable) ? tau::get(k).first() : k, var))
						value = kv;
			if (!value) return r.with_value(std::nullopt);
		}
		// first a value found at an earlier step, the type's splitter
		// of 1 and its complement, or the complement of an excluded
		// value, which a Boolean algebra always has
		if (!value && !sys.empty()) {
			tref all = tau::_T();
			trefs candidates;
			for (auto it = found.rbegin(); it != found.rend(); ++it)
				if (tau::get((*it)->get()).get_ba_type() == tid)
					candidates.push_back((*it)->get());
			if (tref split = node::ba::splitter_one(
				get_ba_type_tree<node>(tid)))
			{
				candidates.push_back(split);
				TAU_TRY(tref neg_split, normalize_ba<node>(
					tau::build_bf_neg(split)));
				candidates.push_back(neg_split);
			}
			for (tref g : sys) {
				all = tau::build_wff_and(all, g);
				// a side of a widened atom is of the width the atom
				// runs at, and its complement no value of the type
				for (tref side : { tau::get(g)[0].first(),
					tau::get(g)[0].second() })
					if (const size_t st = tau::get(side).get_ba_type();
						get_free_vars<node>(side).empty()
						&& (st == 0 || st == tid))
					{
						TAU_TRY(tref neg_side, normalize_ba<node>(
							tau::build_bf_neg(side)));
						candidates.push_back(neg_side);
					}
			}
			for (tref c : candidates) {
				auto n = normalize_non_temp<node>(rewriter::replace<node>(
					all, tau::get(tau::bf, var), c));
				if (n.has_value()) {
					bool is_t = n.value()
						&& tau::get(n.value()).equals_T();
					r.merge(std::move(n));
					if (is_t) { value = c; break; }
				} else {
					// a candidate that did not normalize is a
					// rejected candidate
					report cand_rep = std::move(n).report();
					cand_rep.demote_errors_to_warnings();
					r.append(std::move(cand_rep));
				}
			}
		}
		if (!value && !sys.empty()) {
			if (!pack_type_is_atomless<node>(tid))
				return r.with_value(std::nullopt);
			solver_options opts;
			opts.type_id = tid;
			opts.splitter_one = node::ba::splitter_one(
				get_ba_type_tree<node>(tid));
			opts.ledger = &ledger;
			TAU_TRY(auto got, solve_inequality_system_atomless<node>(sys, opts));
			if (!got) return r.with_value(std::nullopt);
			for (const auto& [k, kv] : *got) {
				tref kvar = tau::get(k).child_is(tau::variable)
					? tau::get(k).first() : k;
				if (tau::subtree_equals(kvar, var)) value = kv;
			}
		}
		if (!value && point) value = pack_zero_constant<node>(tid);
		if (!value) value = build_bf_f_type<node>(tid);
		sol.emplace(tau::get(tau::bf, var), value);
	}
	auto n = normalize_non_temp<node>(rewriter::replace<node>(fm, sol));
	bool is_t = n.has_value() && n.value()
		&& tau::get(n.value()).equals_T();
	if (n.has_value()) r.merge(std::move(n));
	if (!is_t) return r.with_value(std::nullopt);
	for (const auto& [_, v] : sol) {
		TAU_TRY_VOID(ledger_commit_witness<node>(ledger, v,
			tau::get(v).get_ba_type()));
		if (std::none_of(found.begin(), found.end(), [&](const htref& h) {
			return tau::subtree_equals(h->get(), v); }))
				found.push_back(tree<node>::geth(v));
	}
	if (found.size() > 8) found.erase(found.begin());
	return r.with_value(std::move(sol));
}

// A solution of `fm`, a formula over the outputs of step `t`: first as an
// equality cube (solve_equality_cube), then path by path with the general
// solver; nullopt when it has none.
template <NodeType node>
result<std::optional<solution<node>>> solve_step_outputs_as_given(tref fm,
	int_t t, std::vector<htref>& found, fresh_element_ledger& ledger)
{
	using tau = tree<node>;
	result<std::optional<solution<node>>> r;
	TAU_TRY(auto d, solve_equality_cube<node>(fm, found, ledger));
	if (d) return r.with_value(std::move(d));
	TAU_TRY(tref n, normalize_non_temp<node>(fm));
	if (!n) return r.with_value(std::nullopt);
	// The paths that gave up rather than having no solution: when no
	// path solves, the formula has no solution only if there is none.
	// The paths are not ranked: every solution of any of them is a valid
	// move, and each one's maximal update is as good as another's
	// (solution_with_max_update), so a path that gave up does not stop the
	// search for one that solves.
	std::vector<std::pair<tref, report>> gave_up;
	for (tref path : expression_paths<node>(n)) {
		auto p = normalize_non_temp<node>(path);
		if (!p.has_value()) {
			gave_up.emplace_back(path, std::move(p).report());
			continue;
		}
		if (!p.value() || tau::get(p.value()).equals_F()) continue;
		tref path_fm = p.value();
		r.merge(std::move(p));
		auto sol = solution_with_max_update<node>(path_fm,
			std::max<int_t>(t, 0));
		if (sol.has_value()) {
			auto out = std::move(sol.value());
			r.merge(std::move(sol));
			for (auto& [candidate, rep] : gave_up)
				append_rejected_candidate(r, "the path could not be "
					"decided", TAU_TO_STR(candidate), std::move(rep));
			return r.with_value(std::move(out));
		}
		if (!report_refutes(sol.report())) {
			gave_up.emplace_back(path, std::move(sol).report());
			continue;
		}
		// a path with no solution stays a value: a rejected candidate
		append_rejected_candidate(r, "the path has no solution",
			TAU_TO_STR(path), std::move(sol).report());
	}
	if (gave_up.empty()) return r.with_value(std::nullopt);
	for (auto& [candidate, rep] : gave_up)
		append_rejected_candidate(r, "the path could not be decided",
			TAU_TO_STR(candidate), std::move(rep), false);
	demote_errors_with_code(r.report(), code::unsat);
	const code failed = last_error_code(r.report())
		.value_or(code::solver_error);
	return r.with_error(failed, "whether the step formula has a solution "
		"could not be decided");
}

// solve_step_outputs_as_given, keeping the `output-prefer` preferences it can;
// `memory` and `offset` are those of output_preference_atoms.
template <NodeType node>
result<std::optional<solution<node>>> solve_step_outputs(tref fm, int_t t,
	std::vector<htref>& found, fresh_element_ledger& ledger,
	const assignment<node>& memory, int_t offset)
{
	result<std::optional<solution<node>>> r;
	auto as_given = [&](tref f) {
		return solve_step_outputs_as_given<node>(f, t, found, ledger);
	};
	TAU_TRY(trefs atoms, output_preference_atoms<node>(fm, t, memory,
		offset));
	TAU_TRY(auto sol, solve_preferring<node>(fm, atoms, as_given));
	return r.with_value(std::move(sol));
}

/// Whether nothing a revised specification asks reads the stream of a name at
/// a step before the revision (data_game_step_provider::prior_values).
using unread_step = std::function<bool(const std::string&, int_t)>;

/**
 * @brief Plays a strategy of the data game: each step's outputs are the
 * ones the strategy chooses for the history in memory and the step's
 * inputs, found by the general solver.
 * @tparam node Tree node type.
 */
template <NodeType node>
struct data_game_step_provider : step_provider<node> {
	// The strategy played: the solved game, which clones share.
	std::shared_ptr<data_game_strategy<node>> strategy;
	// Where this player is in it.
	typename data_game_strategy<node>::place at;
	// The spec the strategy was solved for, its fixed steps and its time
	// constraints absolute (the game read both from `offset`); a revision
	// revises it.
	htref spec;
	// The absolute step the strategy's step 0 is: a revision re-solves
	// the game from the step it is made at.
	int_t offset = 0;

	// Plays `s`, solved for `fm` from the absolute step `start`.
	explicit data_game_step_provider(
		std::shared_ptr<data_game_strategy<node>> s, tref fm = nullptr,
		int_t start = 0)
		: strategy(std::move(s)), at(strategy->opening()),
		  spec(fm ? tree<node>::geth(fm) : nullptr), offset(start) {}

	std::shared_ptr<step_provider<node>> clone() const override {
		return std::make_shared<data_game_step_provider>(*this);
	}

	result<std::optional<solution<node>>> produce(const trefs&,
		const assignment<node>& memory, int_t time_point, int_t) override
	{
		result<std::optional<solution<node>>> r;
		// the first step after a reset carries what solving again reported
		r.append(std::move(reset_report));
		reset_report = {};
		// A refutation is unsat; any other failure keeps the code of its
		// own error (as make_interpreter answers), never unsat.
		if (unsolved_after_reset) {
			if (unrealizable_after_reset) return r.with_error(code::unsat,
				"after the reset, the revised specification is "
				"unrealizable from step 0");
			// a strategy whose encoding is too large to execute
			if (const std::string too_large
				= encoding_too_large_message(r.report());
				!too_large.empty()
				&& last_error_code(r.report()) == code::out_of_range)
					return r.with_error(code::out_of_range, "after the "
						"reset, the revised specification is not "
						"executable from step 0: " + too_large);
			return r.with_error(last_error_code(r.report())
					.value_or(code::solver_error),
				"after the reset, the data game does not decide the "
				"revised specification from step 0");
		}
		auto get = [&](const std::string& name, size_t tid, bool input,
			int_t time) -> tref
		{
			tref key = input
				? build_in_var_at_n<node>(name, time + offset, tid)
				: build_out_var_at_n<node>(name, time + offset, tid);
			auto it = memory.find(key);
			return it == memory.end() ? nullptr : it->second;
		};
		// the strategy keeps the preferences among its moves; a Mealy view
		// leaves them to the solver
		auto solve = [&](tref fm, int_t t) {
			return strategy->view ? solve_step_outputs<node>(fm, t, found,
				ledger, memory, offset)
				: solve_step_outputs_as_given<node>(fm, t, found, ledger);
		};
		const int_t t = (int_t)time_point - offset;
		std::vector<std::pair<std::string, size_t>> outs;
		for (const auto& x : strategy->streams)
			if (!x.input && !x.own) outs.emplace_back(x.name, x.tid);
		TAU_TRY(const auto wishes, preferred_outputs<node>(outs,
			(int_t)time_point, memory));
		TAU_TRY(auto out, strategy->step(at, get, t, solve, wishes));
		if (!offset) return r.with_value(
			std::optional<solution<node>>(std::move(out)));
		// the strategy keys the outputs by its own steps
		solution<node> moved;
		for (const auto& x : strategy->streams) {
			if (x.input) continue;
			auto it = out.find(build_out_var_at_n<node>(x.name, t, x.tid));
			if (it != out.end()) moved.emplace(build_out_var_at_n<node>(
				x.name, (int_t)time_point, x.tid), it->second);
		}
		return r.with_value(std::optional<solution<node>>(std::move(moved)));
	}

	// The values before `time_point` a strategy `next` over the same or
	// other streams starts from, prior[s][k-1] the value of its stream s
	// k steps before: from the first of `parts` that plays a stream of
	// that name and type, the values its strategy started from before its
	// first step, else from memory; 0 for a stream no part has and for a step
	// @p unread says nothing reads the stream at. nullopt when one is not
	// known.
	static std::optional<std::vector<std::vector<tref>>> prior_values_of(
		const std::vector<const data_game_step_provider*>& parts,
		const data_game_strategy<node>& next,
		const assignment<node>& memory, int_t time_point,
		const unread_step& unread)
	{
		std::vector<std::vector<tref>> prior(next.streams.size());
		for (size_t s = 0; s < next.streams.size(); ++s) {
			const auto& x = next.streams[s];
			const data_game_step_provider* player = nullptr;
			size_t player_index = 0;
			bool known = false;
			for (const auto* part : parts) {
				auto i = part->strategy->index.find(x.name);
				if (i == part->strategy->index.end()) continue;
				known = true;
				if (!player && part->strategy->streams[i->second].tid
					== x.tid) { player = part; player_index = i->second; }
			}
			for (size_t k = 1; k <= next.depth; ++k) {
				const int_t at = time_point - (int_t)k;
				tref v = player && at < player->offset
					? player->strategy->value_before(player->at,
						player_index, (size_t)(player->offset - at))
					: nullptr;
				// `next` can look back further than the strategy that
				// plays: the run has those steps from before it
				if (!v) {
					auto it = memory.find(x.input
						? build_in_var_at_n<node>(x.name, at, x.tid)
						: build_out_var_at_n<node>(x.name, at, x.tid));
					if (it != memory.end()) v = it->second;
				}
				// a stream the run never had has no value before the
				// revision; it takes 0 there, as value_of gives an
				// output no solution names: a point of a dense order, whose
				// typed 0 has no place among the others. No comparison of
				// the update depends on it (decide_missing_reads_)
				if (x.own) v = build_bf_f_type<node>(x.tid);
				else if (!v && (!known || unread(x.name, at)))
					v = input_before_start<node>(x.tid,
						pack_type_is_dense_order<node>(x.tid));
				if (!v) return std::nullopt;
				prior[s].push_back(v);
			}
		}
		return prior;
	}
	std::optional<std::vector<std::vector<tref>>> prior_values(
		const data_game_strategy<node>& next,
		const assignment<node>& memory, int_t time_point,
		const unread_step& unread) const
	{
		return prior_values_of({ this }, next, memory, time_point, unread);
	}

	// values chosen at earlier steps, the latest last
	std::vector<htref> found;
	// keeps the fresh values of successive steps from growing
	fresh_element_ledger ledger;

	std::optional<trefs> read_set(const trefs& vars) const override {
		auto names = strategy->reads(at);
		if (!names) return vars;
		trefs read;
		for (tref v : vars)
			if (names->contains(get_var_name<node>(v))) read.push_back(v);
		return read;
	}
	std::optional<size_t> strategy_state() const override {
		return strategy->state(at);
	}
	std::function<void()> place() override {
		return [this, was = at, kept = found,
			reach = ledger.reach()]() mutable {
				at = std::move(was);
				found = std::move(kept);
				ledger.forget_since(std::move(reach));
			};
	}
	int_t lookback() const override { return (int_t)strategy->depth; }
	// the raw atom trefs of the strategy's Mealy view, which nothing else
	// anchors
	void collect_live_refs(std::unordered_set<tref>& keep) const override {
		if (!strategy->view) return;
		for (const auto& [atom, _] : strategy->view->atoms)
			keep.insert(atom);
		keep.insert(strategy->view->history.begin(),
			strategy->view->history.end());
	}
	// memory keeps the values of the fixed steps a revision reads
	int_t highest_fixed_step() const override {
		if (!spec) return 0;
		return get_max_initial<node>(tree<node>::get(spec->get())
			.select_top(is_child<node, tree<node>::io_var>));
	}
	// A reset restarts the revised spec at step 0, its fixed steps where
	// it states them, so a strategy solved from a later step is solved
	// again. Set when that gives no strategy, and whether the game
	// refuted the spec rather than leaving it undecided.
	bool unsolved_after_reset = false;
	bool unrealizable_after_reset = false;
	// what solving it again reported
	report reset_report;
	// Only the interpreter can install a safety encoding. A standalone
	// provider has no partition or anchor memory of its own.
	using safety_encoding = std::tuple<tref,
		std::optional<ltl_aba_solution<node>>, std::vector<std::string>>;
	bool needs_restart() const {
		return spec && (offset || unsolved_after_reset);
	}
	void reset() override { (void)reset_from_start(needs_restart()); }
	std::optional<safety_encoding> reset_from_start(bool solve_from_start) {
		std::optional<safety_encoding> encoding;
		unsolved_after_reset = unrealizable_after_reset = false;
		reset_report = {};
		if (solve_from_start) {
			// the revised spec is solved again as plan_data_game_update
			// planned it: its data game first, also over an exact
			// abstraction (ltl_revision_planned)
			struct revision_scope {
				bool outer = ltl_revision_planned;
				~revision_scope() { ltl_revision_planned = outer; }
			} revision;
			ltl_revision_planned = true;
			std::shared_ptr<data_game_strategy<node>> next;
			bool unrealizable = false;
			auto full = ltl_to_safety_formula_full<node>(spec->get(),
				&next, true, &unrealizable);
			if (full.has_value() && next) strategy = std::move(next);
			else {
				if (full.has_value() && !unrealizable && std::get<0>(*full))
					encoding.emplace(std::move(*full));
				unsolved_after_reset = true;
				// The flag refutes the spec with or without a value, as
				// make_interpreter reads it. Without it, a refutation
				// nested in the failure did not decide the spec.
				unrealizable_after_reset = unrealizable;
				if (!unrealizable)
					demote_errors_with_code(full.report(), code::unsat);
			}
			reset_report = std::move(full).report();
		}
		offset = 0;
		found.clear();
		ledger = fresh_element_ledger{};
		if (!unsolved_after_reset) at = strategy->opening();
		return encoding;
	}
};

// ltl-compositional: the strategies of the parts of a spec that share no
// output, each played on the same inputs; every part chooses its own
// outputs.
template <NodeType node>
struct composite_step_provider : step_provider<node> {
	std::vector<std::shared_ptr<data_game_step_provider<node>>> parts;

	explicit composite_step_provider(
		std::vector<std::shared_ptr<data_game_step_provider<node>>> ps)
		: parts(std::move(ps)) {}

	std::shared_ptr<step_provider<node>> clone() const override {
		std::vector<std::shared_ptr<data_game_step_provider<node>>> ps;
		ps.reserve(parts.size());
		for (const auto& part : parts) ps.push_back(
			std::make_shared<data_game_step_provider<node>>(*part));
		return std::make_shared<composite_step_provider>(std::move(ps));
	}

	result<std::optional<solution<node>>> produce(const trefs& step_spec,
		const assignment<node>& memory, int_t time_point,
		int_t formula_time_point) override
	{
		result<std::optional<solution<node>>> r;
		solution<node> all;
		for (auto& part : parts) {
			TAU_TRY(auto out, part->produce(step_spec, memory, time_point,
				formula_time_point));
			if (!out) return r.with_value(std::nullopt);
			// the warm-up marker is the one output two parts share
			for (auto& [var, value] : *out) all.emplace(var, value);
		}
		return r.with_value(std::optional<solution<node>>(std::move(all)));
	}

	// The values before `time_point` of the streams of `next`, read as
	// data_game_step_provider::prior_values_of reads them over the parts.
	std::optional<std::vector<std::vector<tref>>> prior_values(
		const data_game_strategy<node>& next,
		const assignment<node>& memory, int_t time_point,
		const unread_step& unread) const
	{
		std::vector<const data_game_step_provider<node>*> ps;
		ps.reserve(parts.size());
		for (const auto& part : parts) ps.push_back(part.get());
		return data_game_step_provider<node>::prior_values_of(ps, next,
			memory, time_point, unread);
	}

	std::optional<trefs> read_set(const trefs& vars) const override {
		trefs read;
		std::unordered_set<tref> seen;
		for (const auto& part : parts) {
			auto some = part->read_set(vars);
			if (!some) return std::nullopt;
			for (tref v : *some) if (seen.insert(v).second) read.push_back(v);
		}
		return read;
	}
	int_t lookback() const override {
		int_t l = 0;
		for (const auto& part : parts) l = std::max(l, part->lookback());
		return l;
	}
	int_t highest_fixed_step() const override {
		int_t h = 0;
		for (const auto& part : parts)
			h = std::max(h, part->highest_fixed_step());
		return h;
	}
	void reset() override { for (auto& part : parts) part->reset(); }
	std::function<void()> place() override {
		std::vector<std::function<void()>> back;
		for (auto& part : parts) back.push_back(part->place());
		return [back = std::move(back)] {
			for (const auto& put_back : back) put_back(); };
	}
	void collect_live_refs(std::unordered_set<tref>& keep) const override {
		for (const auto& part : parts) part->collect_live_refs(keep);
	}
};

/** @internal @copydoc interpreter::chosen_constants @endinternal */
template <NodeType node>
assignment<node> interpreter<node>::chosen_constants() const {
	assignment<node> out;
	for (const auto& [c, v] : constants_) out.emplace(c->get(), v->get());
	return out;
}

/** @internal @copydoc interpreter::plays_data_game @endinternal */
template <NodeType node>
bool interpreter<node>::plays_data_game() const {
	return std::dynamic_pointer_cast<data_game_step_provider<node>>(
		provider_) != nullptr
		|| std::dynamic_pointer_cast<composite_step_provider<node>>(
			provider_) != nullptr;
}

// The value a step commits, whichever way found it: always one constant
// (computed_step_value).
// Canonicalize a step's committed witness value once, at commit time
// (normalize_ba), so later steps' lookback
// references decide/normalize a smaller equivalent tau constant instead of
// one that grows a little more with every step it passes through. Only
// tau-typed ba_constant values are touched -- everything else is left
// exactly as the solver produced it. `normalize_ba` only simplifies the
// value's normal form in the tau BA and renames no stream, the
// `o__split<n>` streams a split value tests included.
//
// A value of type tau is the set of programs that realize it, and it is
// committed as its normalization (normalize_tau), which is the same set:
// never T, F, the term `1` or `0`, or another value in its place because
// a test said they are equal.
// Which element a value equals is decided where it is read, by the zero
// test of the set (whether u is 0: is_update_value_zero).
template <NodeType node>
result<tref> canonicalize_committed_value(tref value) {
	using tau = tree<node>;
	result<tref> r;
	if (!tau::get(value).is(tau::bf)) return r.with_value(value);
	TAU_TRY(value, computed_step_value<node>(value));
	tref inner = tau::trim(value);
	if (!tau::get(inner).is_ba_constant()) return r.with_value(value);
	if (!is_tau_type<node>(tau::get(inner).get_ba_type()))
		return r.with_value(value);
	TAU_TRY(tref normalized, normalize_ba<node>(value));
	return r.with_value(normalized);
}

// The formula @p fm with the values of @p memory put in, as
// rewriter::replace builds it, except for the equations whose two sides
// both become tau constants. The hooks decide such an equation while the
// formula is rebuilt (`{c} = {d} ::= {c} + {d} = 0`): they fold the two
// constants into one, which normalizes the nested specifications, and test
// the result for zero. A grounded step constraint often holds the equation
// in a disjunct that another disjunct makes true, as in
// `i1[t] != {2} || u[t] = this[t]`, and then that work is thrown away.
//
// Such an equation is therefore put in unevaluated first, and the rebuilding
// simplifies its disjunction or conjunction around it as around any other
// atom. Each one still present afterwards is then built through the hooks,
// as replace would have built it. The result is equivalent to replace's,
// and no comparison of two tau constants is left undecided in it that
// replace would have decided.
template <NodeType node>
tref replace_deciding_tau_equations_last(tref fm,
	const assignment<node>& memory)
{
	using tau = tree<node>;
	// the side of an equation once the values are put in, when that is a
	// tau constant, written there or the value of a stream in memory
	auto tau_constant = [&memory](tref side) -> tref {
		if (auto it = memory.find(side); it != memory.end())
			side = it->second;
		const auto& t = tau::get(side);
		if (!t.is(tau::bf) || !t.has_child()) return nullptr;
		return t[0].is_ba_constant()
			&& is_tau_type<node>(t[0].get_ba_type()) ? side : nullptr;
	};
	// each such equation and its unevaluated form, of the same shape
	subtree_map<node, tref> unevaluated;
	subtree_set<node> held;
	for (tref eq : tau::get(fm).select_all(is_child<node, tau::bf_eq>)) {
		const auto& e = tau::get(eq)[0];
		tref a = tau_constant(e.first());
		tref b = tau_constant(e.second());
		// equal sides are T at once (X = X), and sides of two types
		// are no fold of constants
		if (!a || !b || tau::subtree_equals(a, b)
			|| tau::get(a)[0].get_ba_type()
				!= tau::get(b)[0].get_ba_type()) continue;
		const tref sides[2] = { a, b };
		tref raw_eq = tau::get_raw(e.value, sides, 2);
		tref raw = tau::get_raw(tau::get(eq).value, &raw_eq, 1);
		unevaluated.emplace(eq, raw);
		held.insert(raw);
	}
	if (held.empty()) return rewriter::replace<node>(fm, memory);
	// replace substitutes top down, so an equation is taken whole before
	// its sides would be
	subtree_map<node, tref> changes = memory;
	for (const auto& [eq, raw] : unevaluated) changes[eq] = raw;
	tref out = rewriter::replace<node>(fm, changes);
	subtree_map<node, tref> decided;
	for (tref n : tau::get(out).select_all([&held](tref m) {
			return held.contains(m); }))
	{
		const auto& e = tau::get(n)[0];
		decided.emplace(n, tau::build_bf_eq(e.first(), e.second()));
	}
	if (decided.empty()) return out;
	return rewriter::replace<node>(out, decided);
}

// The atomless decode of the coordinates `missing` (bf-wrapped) of the
// grounded `atoms`, in first-appearance order; nullopt unless every atom is
// an atomless disequality and the decode succeeds.
template <NodeType node>
result<std::optional<solution<node>>> ocltl_direct_decode_missing(
	const trefs& atoms, const trefs& missing, fresh_element_ledger& ledger)
{
	using tau = tree<node>;
	result<std::optional<solution<node>>> r;
	for (tref a : atoms) if (!atomless_disequality_shaped<node>(a))
		return r.with_value(std::nullopt);
	trefs coords;
	auto is_missing = [&](tref v) {
		for (tref m : missing) if (tau::subtree_equals(tau::trim(m), v)) return true;
		return false;
	};
	auto in_coords = [&](tref v) {
		for (tref c : coords) if (tau::subtree_equals(c, v)) return true;
		return false;
	};
	for (tref a : atoms)
		for (tref v : get_free_vars<node>(a))
			if (is_missing(v) && !in_coords(v)) coords.push_back(v);
	return atomless_decode_coordinates<node>(atoms, coords, ledger);
}

// The reads the value of u can come from (defined below, beside the other
// helpers of the update stream).
template <NodeType node>
std::set<std::pair<std::string, int_t>> update_carrying_reads(
	tref fm, int_t at);

// The tau streams of @p fm whose values flow into the update stream `u`:
// those sharing an atomic formula with `u`, and then with one of them, and
// so on. The streams named, `u` among them.
template <NodeType node>
static std::set<std::string> update_carrying_streams(tref fm) {
	using tau = tree<node>;
	std::set<std::string> carriers{ "u" };
	if (!fm) return carriers;
	const size_t tau_id = get_ba_type_id<node>(tau_type<node>());
	std::vector<std::set<std::string>> atoms;
	for (tref a : tau::get(fm).select_top(is_atomic_fm<node>)) {
		std::set<std::string> names;
		for (tref v : tau::get(a).select_top(is_child<node, tau::io_var>))
			if (tau::get(v).get_ba_type() == tau_id)
				names.insert(get_var_name<node>(v));
		if (names.size() > 1) atoms.push_back(std::move(names));
	}
	for (bool grew = true; grew; ) {
		grew = false;
		for (const auto& names : atoms)
			if (std::ranges::any_of(names, [&](const auto& n) {
				return carriers.contains(n); }))
				for (const auto& n : names)
					grew |= carriers.insert(n).second;
	}
	return carriers;
}

// Whether the value of the tau stream @p name at a step reaches the update
// stream `u` of @p fm at that step only: every atom reads the tau streams it
// flows through (update_carrying_streams) at the current step, or all of them at
// one fixed step, as the run writes its first steps where a rule looks back
// (`u[1] = i1[1]`).
template <NodeType node>
static bool reaches_update_at_its_step(tref fm, const std::string& name) {
	using tau = tree<node>;
	const std::set<std::string> carriers = update_carrying_streams<node>(fm);
	if (!fm || !carriers.contains(name)) return false;
	for (tref a : tau::get(fm).select_top(is_atomic_fm<node>)) {
		// the step the atom reads them at, the current one as nullopt
		std::optional<std::optional<int_t>> step;
		for (tref v : tau::get(a).select_top(is_child<node, tau::io_var>)) {
			if (!carriers.contains(get_var_name<node>(v))) continue;
			if (is_io_shift<node>(v)) return false;
			std::optional<int_t> at;
			if (is_io_initial<node>(v)) at = get_io_time_point<node>(v);
			if (step && *step != at) return false;
			step.emplace(at);
		}
	}
	return true;
}

/** @internal @copydoc interpreter::missing_in_update_from @endinternal */
template <NodeType node>
step_missing interpreter<node>::missing_in_update_from(tref var,
	const std::string& text, int_t start) const
{
	if constexpr (pack_has_tau_ba_v<node>)
		if (text.find('*') != std::string::npos
			&& is_tau_type<node>(ctx.type_of(canonize<node>(var)))
			&& reaches_update_at_its_step<node>(current_spec_fm(),
				get_var_name<node>(var)))
			return missing_in_update_at(start);
	return {};
}

/** @internal @copydoc interpreter::step(const assignment<node>&) @endinternal */
template <NodeType node>
result<typename interpreter<node>::step_result>
interpreter<node>::step(const assignment<node>& values)
{
	// The members the step writes before it commits whose effect travels
	// in its report: a step redone on the step-by-step executables
	// (far_attempt_) starts from them again, with the same values.
	struct written {
		std::vector<std::string> dropped_preferences;
		std::vector<std::pair<htref, htref>> as_written, from_text, texts;
		std::vector<size_t> chosen_alt;
	};
	std::optional<written> before;
	if (!far_runs_.empty()) before = written{ dropped_preferences_,
		inputs_as_written_, inputs_from_text_, inputs_texts_,
		chosen_alt_ };
	bool again = false;
	whole_or_nothing taken(*this);
	return taken.keep_with(far_attempt_<result<step_result>>(
		[&](bool* demote)
	{
		if (again && before) {
			dropped_preferences_ = before->dropped_preferences;
			inputs_as_written_ = before->as_written;
			inputs_from_text_ = before->from_text;
			inputs_texts_ = before->texts;
			chosen_alt_ = before->chosen_alt;
		}
		again = true;
		return step_attempt_(values, demote);
	}));
}

template <NodeType node>
result<typename interpreter<node>::step_result>
interpreter<node>::step_attempt_(const assignment<node>& values,
	bool* demote)
{
	// A `{ }` block a value of the step reads is decided as on devel, not
	// lifted into a condition on the constants it reads (run_values_scope):
	// the step's formula is the specification and its inputs at the values
	// the run chose, and a constant that is left (one an input names that
	// neither the run nor its specification holds, a label of the input)
	// must not become a free symbol the step's solver would try to write.
	run_values_scope run_values;
	// an update the run carries, as in make_interpreter
	run_update_scope run_update_reading;
	bool_carrier_scope<node> carrier(bool_carrier_);
	run_session_scope<node> session(ctx);
	result<step_result> r;
	// The errors below up to calculate_initial_spec, and those of reading
	// an input's constants, read no part: they are the step-by-step
	// executables' errors as well, and an attempt keeps them
	// (far_head_error_).
	// The step after the last time point Tau represents, or a step the
	// specification would be decided at past it (run_reach), is refused
	// before the step counter or the steps the specification reads would
	// wrap around to negative time points.
	if (time_point >= last_time_point
		|| formula_time_point >= last_time_point)
	{
		far_head_error_ = true;
		return r.with_error(code::unsupported_operation,
			"the run needs a time point past "
			+ std::to_string(last_time_point)
			+ ", the last one Tau represents, at step "
			+ std::to_string(time_point) + " with a lookback of "
			+ std::to_string(lookback));
	}
	LOG_TRACE << "step/values: " << LOG_VAL(values);
	// One report per rejected step-completion probe (fast-path decode,
	// zero-default check), kept with the candidate it was tried on.
	// Folded into r on return: demoted to warnings on a completed step,
	// kept as errors when the step itself fails.
	std::vector<std::pair<tref, report>> step_diag;
	// its failure keeps its own code: a give-up is not a broken invariant
	TAU_TRY(const bool initial_ok, calculate_initial_spec());
	if (!initial_ok) return r.with_assert_check_error(code::internal_error,
		"Failed to calculate initial spec");
	// Deferred from the previous step's tail -- see the note above its
	// return: sweeping there frees the just-returned output map's nodes.
	// `values` (this step's inputs) is a caller-built local the sweep
	// cannot see through collect_live_refs, so it is pinned explicitly.
	maybe_gc(&values);

	// An attempt that fails commits nothing: its writes to memory are undone,
	// so the attempt after it (far_attempt_) does not read them.
	struct memory_undo {
		assignment<node>& memory;
		std::vector<std::pair<tref, tref>> undo{}; // key, previous or null
		bool committed = false;
		void set(tref k, tref v) {
			auto it = memory.find(k);
			undo.emplace_back(k, it == memory.end() ? nullptr : it->second);
			memory[k] = v;
		}
		void emplace(tref k, tref v) {
			if (memory.emplace(k, v).second) undo.emplace_back(k, nullptr);
		}
		~memory_undo() {
			if (committed) return;
			for (auto it = undo.rbegin(); it != undo.rend(); ++it)
				if (it->second) memory[it->first] = it->second;
				else memory.erase(it->first);
		}
	} mem{ memory };
	// So is the move of its strategy (step_provider::place), and what the
	// step recorded of the fresh values it chose.
	struct strategy_undo {
		std::function<void()> put_back;
		fresh_element_ledger& ledger;
		const bool& committed;
		fresh_element_ledger::extent reach = ledger.reach();
		~strategy_undo() {
			if (committed) return;
			if (put_back) put_back();
			ledger.forget_since(std::move(reach));
		}
	} strategy{ provider_ ? provider_->place() : std::function<void()>{},
		ledger_, mem.committed };
	// The run's values of the points that `output-prefer` values name, for
	// output_preference_atoms while the step is solved. A preference reads
	// only a value the run has: one that names a point the run cannot read
	// (named_point_value) is dropped, with a warning the first time, and the
	// step goes on without it, as when the step cannot keep it.
	assignment<node> preferred_points;
	if (!output_prefer_param.empty())
		if (auto prefs = parse_output_preferences(output_prefer_param))
			for (const auto& p : *prefs) {
				if (p.value == "prev") continue;
				for (const auto& stream : outputs) {
					tref o = stream.first;
					if (get_var_name<node>(o) != p.stream) continue;
					const size_t tid = ctx.type_of(o);
					if (!tid || !pack_type_is_dense_order<node>(tid))
						continue;
					// a value the type does not parse is reported where the
					// preference is read (output_preference_atoms)
					auto cnst = ba_constants<node>::get_input(p.value,
						get_ba_type_tree<node>(tid));
					if (!cnst.has_value()) continue;
					tref point = named_point_of<node>(
						build_bf_ba_constant<node>(cnst.value().first, tid));
					if (!point) continue;
					auto read = named_point_value(point);
					if (read.has_value()) {
						preferred_points.emplace(point, read.value());
						continue;
					}
					const std::string entry = p.stream + "=" + p.value;
					if (std::ranges::find(dropped_preferences_, entry)
						!= dropped_preferences_.end()) continue;
					dropped_preferences_.push_back(entry);
					r.warning("an output-prefer value names a point the run "
						"cannot read; the preference is dropped",
						{{label::name, p.stream},
						 {label::value, truncate_for_message(p.value)}});
					report why = std::move(read).report();
					why.demote_errors_to_warnings();
					r.append(std::move(why));
				}
			}
	output_prefer_constants_scope<node> prefer_values(
		std::move(preferred_points));

	bool auto_continue = false;
	// A tau value read on a stream whose values flow into the update
	// stream u (update_carrying_streams) is an update the run carries
	// when it reads a step before the one it is read at
	// (tau_ba::run_update): the step reads it by its normalization alone,
	// writes it to u as it is, and the revision decides it with the run's
	// steps. Any other tau value is decided from step 0.
	std::optional<std::set<std::string>> carriers;
	auto carried = [&](tref var, tref value) -> tref {
		if constexpr (!pack_has_tau_ba_v<node>) return value;
		else {
			const auto& c = tau::get(tau::trim(value));
			if (!c.is_ba_constant() || ctx.type_of(var)
				!= get_ba_type_id<node>(tau_type<node>()))
				return value;
			if (!carriers) carriers =
				update_carrying_streams<node>(current_spec_fm());
			if (!carriers->contains(get_var_name<node>(tau::trim(var))))
				return value;
			auto marked = node::ba::as_run_update(c.get_ba_constant());
			if (!marked) return value;
			LOG_DEBUG << "An update the run carries: " << LOG_FM(var);
			return build_bf_ba_constant<node>(*marked,
				get_ba_type_id<node>(tau_type<node>()));
		}
	};
	// Save inputs in memory
	inputs_as_written_.clear();
	for (const auto& [var, value] : values) {
		assert(get_io_time_point<node>(tau::trim(var)) <= time_point);
		// If there is at least one input, continue automatically in execution
		auto_continue = true;
		// An input is read with the constants at the values the run chose
		// (one value for the whole run), also inside its `{ }` blocks.
		auto read_r = read_input_constants(value);
		if (!read_r.has_value()) far_head_error_ = true;
		TAU_TRY(tref read, std::move(read_r));
		mem.set(var, carried(var, read));
	}
	inputs_from_text_.clear();
	inputs_texts_.clear();

	bool has_this_stream = has_this_input_stream();
	// If the "this" input stream is present, write the current spec into it
	// The probes this feedback makes; select_alternatives replays those
	// the feedback did not change.
	solvable_picks fed_back_picks;
	if (has_this_stream) {
		if constexpr (!pack_has_tau_ba_v<node>) {
			return r.with_error(code::unsupported_operation,
				"the `this` stream needs the type tau, which this "
				"build does not have");
		} else {
			// IN-M2: feed back the spec this step will actually follow
			// (first solvable alternative per part), not the disjunction,
			// with the values the run has played in it.
			// A compiled value of type tau (a run of a term, an update
			// that is a union or a complement) is fed back as written:
			// its hidden streams only decide realizability and enter no
			// value (this_as_written).
			// The hidden choices of the last revision are read back as
			// constants first (with_choices_written): the value is the
			// union over them. A specification with no exact written
			// form stops the step with the reason. The printed
			// specification takes the same path (spec_as_shown).
			tref executed = r.merge_take(executed_spec_fm(true,
				&fed_back_picks)).value_or(nullptr);
			std::string why;
			tref packed = spec_as_shown(executed, why);
			if (!why.empty())
				return r.with_error(code::unsupported_operation,
					"the specification the run plays, read as `this`, "
					"has no exact written form: " + why);
			if (!packed)
				return r.with_error(code::internal_error,
					"could not pack the executed spec for `this`");
			// one element, as an input of type tau is read: a written
			// form over several terms is their intersection or union,
			// and the comparisons of the step take its value
			packed = fuse_constants<node>(packed);
			tref current_this_stream = build_in_var_at_n<node>(
				"this", time_point,
				get_ba_type_id<node>(tau_type<node>()));
			mem.set(current_this_stream, packed);
			LOG_DEBUG << "The executed spec is fed back as input "
				<< LOG_FM(current_this_stream);
		}
	}

	// What each part asks at this step. A part made of rules asks what the
	// newest rule that speaks says (rules_at_step_), once the inputs are
	// there; its place in step_spec holds the whole body, for the readers
	// that come before the inputs do.
	std::vector<trefs> with_rules;
	if (!rule_parts_.empty() || !choice_parts_.empty()) {
		for (size_t i = 0; i < step_spec.size() && i < ubt_ctn.size(); ++i)
			if (const auto* of = rules_of_(ubt_ctn[i])) {
				if (with_rules.empty()) with_rules = step_spec;
				TAU_TRY(tref says, rules_at_step_(*of, time_point,
					&memory));
				LOG_DEBUG << "Part " << i << ", its newest rule that "
					"speaks: " << LOG_FM(says);
				with_rules[i] = { says };
			} else if (const auto* open = choices_of_(ubt_ctn[i])) {
				if (with_rules.empty()) with_rules = step_spec;
				TAU_TRY(tref left, choices_at_step_(*open, time_point,
					&memory));
				LOG_DEBUG << "Part " << i << ", the choice its "
					"updates leave: " << LOG_FM(left);
				with_rules[i] = { left };
			}
	}
	const std::vector<trefs>& asked = with_rules.empty() ? step_spec
		: with_rules;

	solution<node> global;
	chosen_alt_.assign(step_spec.size(), 0);

	// I1 / IN-M2: each part runs its first solvable alternative under the
	// current memory. A provider that chooses the alternatives itself
	// solves each part once; for any other each part with several
	// alternatives is probed here and the provider is handed the chosen
	// ones. State-touching parts carry a single synthesized alternative
	// (see calculate_initial_spec/update), which solve_step_provider
	// solves jointly, before any part reading the resulting state.
	std::optional<solution<node>> produced;
	trefs flat_step_spec;
	flat_step_spec.reserve(step_spec.size());
	// The parts of the step spec that are a registered part's formula (its
	// window-sized formula in the warm-up, its run-side executable after
	// it): what a solve reading one of them notes is the attempt's only
	// (far_only_notes), kept with the attempt and dropped with it, as the
	// step-by-step executables never lead to that question.
	std::vector<bool> far_parts(step_spec.size(), false);
	bool far_spec = false;
	if (demote)
		for (size_t i = 0; i < far_parts.size() && i < ubt_ctn.size(); ++i)
			if (far_of_(ubt_ctn[i])) {
				far_parts[i] = true;
				far_spec = true;
			}
	// The default provider sets aside the notes of those parts alone;
	// another one, all the notes of its solve.
	auto* solver = dynamic_cast<solve_step_provider<node>*>(provider_.get());
	struct solver_scope {
		solve_step_provider<node>* provider;
		~solver_scope() {
			if (!provider) return;
			provider->specification = nullptr;
			provider->constants = nullptr;
			provider->far_parts = nullptr;
			provider->far_notes = nullptr;
		}
	} parts_scope{ solver };
	if (solver) {
		solver->specification = &original_spec;
		solver->constants = &constants_;
	}
	if (solver && far_spec) {
		solver->far_parts = &far_parts;
		solver->far_notes = &far_only_notes_;
	}
	// A part whose weaker alternatives were cut off is undecided when its
	// alternative has no solution, which only the probe tells
	// (first_solvable_alternative): such a step is probed.
	const bool step_cut = std::ranges::any_of(step_spec_cut_,
		[](const std::optional<report>& c) { return c.has_value(); });
	// A part whose rules ask something of this step before their last one, or
	// whose step goes by the age of its texts, is asked for it once the first
	// alternative with an answer is known (newest_first_).
	bool asks_later = false;
	for (size_t i = 0; i < step_spec.size(); ++i) {
		TAU_TRY(const auto asked, rules_asked_later_(i));
		asks_later = asks_later || !asked.empty() || (later_rules_
			&& i < later_rules_->texts.size()
			&& !later_rules_->texts[i].empty());
	}
	if (provider_->chooses_alternatives() && !step_cut && !asks_later) {
		auto sc = r.open("produce_step_solution");
		std::optional<far_only_notes> aside;
		if (far_spec && !solver) aside.emplace(far_only_notes_);
		std::vector<size_t> chosen;
		auto from_provider = r.merge_take(provider_->produce_choosing(
			asked, memory, time_point, formula_time_point, chosen));
		// a provider that failed (gave up, say) keeps its own error;
		// only its answer that no solution exists is unsat
		if (!from_provider) {
			if (r.has_error()) return r;
			return r.with_error(code::internal_error, "the step "
				"provider gave neither a solution nor an error");
		}
		produced = std::move(*from_provider);
		if (produced) {
			chosen_alt_ = std::move(chosen);
			for (size_t i = 0; i < asked.size(); ++i)
				flat_step_spec.push_back(asked[i][chosen_alt_[i]]);
			LOG_DEBUG << "Step " << time_point << " spec, the alternative "
				"of each part the provider chose: "
				<< LOG_VAL(flat_step_spec);
		}
	} else {
		{
			auto sc = r.open("select_alternatives");
			for (size_t part_idx = 0; part_idx < asked.size(); ++part_idx) {
				const trefs& part_alts = asked[part_idx];
				// A part with one alternative has nothing to choose: probing
				// it would solve it once more before the provider does. One
				// whose weaker alternatives were cut off is probed: when its
				// alternative has no solution, the part is undecided.
				const bool cut_off = part_idx < step_spec_cut_.size()
					&& step_spec_cut_[part_idx].has_value();
				if (part_alts.size() == 1 && !cut_off) {
					flat_step_spec.push_back(part_alts[0]);
					continue;
				}
				// The probe the `this` feedback made of this part is the
				// probe made here, unless the part reads `this`: the
				// feedback wrote the spec into memory after it. Replaying
				// it, with its report, spares solving every path of the
				// part's alternatives a second time.
				const bool replay = part_idx < fed_back_picks.size()
					&& fed_back_picks[part_idx].has_value();
				const bool reads_this = replay && std::ranges::any_of(
					part_alts, [](tref alt) {
						return mentions_input_stream<node>(alt, "this");
					});
				if (replay && !reads_this) {
					const size_t alt = fed_back_picks[part_idx]->alt;
					r.append(report(fed_back_picks[part_idx]->rep));
					chosen_alt_[part_idx] = alt;
					flat_step_spec.push_back(part_alts[alt]);
					continue;
				}
				// Only a refutation of every alternative is unsat; a probe
				// that gave up keeps its own error.
				auto pick_r = first_solvable_alternative(part_idx);
				const bool refuted = !pick_r.has_value()
					&& report_refutes(pick_r.report());
				auto pick = r.merge_take(std::move(pick_r))
					.value_or(std::nullopt);
				if (!pick) {
					if (!refuted && r.has_error()) return r;
					return r.with_assert_check_error(code::unsat, "Specification part has no "
						"solvable alternative under the current memory");
				}
				if (reads_this && *pick != fed_back_picks[part_idx]->alt)
					LOG_DEBUG << "Part " << part_idx << ": the step "
						"follows alternative " << *pick << ", `this` "
						"carries alternative "
						<< fed_back_picks[part_idx]->alt;
				chosen_alt_[part_idx] = *pick;
				flat_step_spec.push_back(part_alts[*pick]);
			}
			if (asks_later)
				for (size_t i = 0; i < flat_step_spec.size(); ++i) {
					TAU_TRY(flat_step_spec[i], newest_first_(
						i, flat_step_spec[i], chosen_alt_[i]));
				}
		}
		LOG_DEBUG << "Step " << time_point << " spec, what each part "
			"plays: " << LOG_VAL(flat_step_spec);
		auto sc = r.open("produce_step_solution");
		std::optional<far_only_notes> aside;
		if (far_spec && !solver) aside.emplace(far_only_notes_);
		auto from_provider = r.merge_take(provider_->produce(flat_step_spec,
			memory, time_point, formula_time_point));
		// a provider that failed (gave up, say) keeps its own error;
		// only its answer that no solution exists is unsat
		if (!from_provider) {
			if (r.has_error()) return r;
			return r.with_error(code::internal_error, "the step "
				"provider gave neither a solution nor an error");
		}
		produced = std::move(*from_provider);
	}
	if (!produced) {
		return r.with_assert_check_error(code::unsat, "Step provider found no solution for "
			"the current step specification");
	}
	LOG_DEBUG << "Solution of the step spec: " << LOG_VAL(*produced);
	for (const auto& [var, raw_value] : produced.value()) {
		TAU_TRY(tref value, canonicalize_committed_value<node>(raw_value));
		// Check if we are dealing with a stream variable
		if (tt(var) | tau::variable | tau::io_var) {
			assert(tau::get(value).is(tau::bf));
			// a negative time is a lookback coordinate before the run
			// started: not a value any step produced
			if (const int_t vt = get_io_time_point<node>(tau::trim(var));
				vt >= 0 && vt <= time_point)
			{
				mem.emplace(var, value);
				// Exclude temporary streams in solution
				if (!is_excluded_output(tau::trim(var)))
					global.emplace(var, value);
			}
		} else {
			mem.emplace(var, value);
			global.emplace(var, value);
		}
	}
	// Complete outputs using time_point and current solution. A provider's
	// own step_spec may not be the real per-instant ground constraint
	// during warm-up (get_ubt_ctn_at quantifies away not-yet-reached
	// coordinates, including the one this step is deciding), so a bare
	// "missing from global" reading of it can zero-default a coordinate
	// the spec forbids. ubt_ctn is empty in table mode, so this only
	// engages for the solve-based interpreter.
	trefs missing_outputs;
	for (const auto& [o, _] : outputs) {
		const size_t ctype = ctx.type_of(o);
		tref ot = build_out_var_at_n<node>(get_var_name_node<node>(o), time_point, ctype);
		if (!global.contains(ot)) missing_outputs.push_back(ot);
	}
	if (!missing_outputs.empty())
		LOG_DEBUG << "Outputs the solution leaves unset: "
			<< LOG_VAL(missing_outputs);
	// Automaton-driven specs thread their state code choice through
	// solve_step_provider's own state_part ordering; a flat direct
	// re-grounding of ubt_ctn here has no notion of that ordering, so this
	// fallback is scoped to pure-safety, lookback-only specs with no LTL
	// state of their own. The zeros of an automaton-driven spec are checked
	// against the step spec the provider solved instead (below).
	// A registered part names no LTL state (get_executable_spec): its
	// tree, as large as its far step, is not scanned.
	bool has_ltl_state = std::ranges::any_of(ubt_ctn, [this](const htrefs& part) {
		if (far_of_(part)) return false;
		return std::ranges::any_of(part, [](const htref& h) {
			return mentions_ltl_state_var<node>(h->get()); }); });
	// A give-up on a registered part's formula: the step is redone on the
	// step-by-step executables (far_attempt_).
	bool far_gave_up = false;
	// The direct decode conjoins ONE formula per part, so it only applies
	// while every part has exactly one alternative -- the pure-safety
	// lookback shape it is scoped to. A part-merged revision (multiple
	// alternatives) takes the general path below instead.
	bool single_alt = std::ranges::all_of(ubt_ctn,
		[](const htrefs& part) { return part.size() == 1; });
	tref direct_conj = nullptr;
	if (!missing_outputs.empty() && !ubt_ctn.empty() && !has_ltl_state
			&& single_alt) {
		auto sc = r.open("direct_decode_fast_path");
		trefs direct_parts, raw_atoms;
		direct_parts.reserve(ubt_ctn.size());
		// Flatten each h's top-level wff_and structure into individual,
		// still-symbolic-in-t atoms -- same shape unnest_nested_always uses
		// to flatten a G-body's own conjuncts.
		std::function<void(tref, trefs&)> flatten_and = [&](tref n, trefs& out) {
			const auto& tn = tau::get(n);
			if (tn.child_is(tau::wff_and)) {
				flatten_and(tn[0].first(), out);
				flatten_and(tn[0].second(), out);
			} else out.push_back(n);
		};
		// A normalization failure only forfeits this fast path -- the
		// zero-default and general-solve fallbacks below still run with
		// direct_conj left null.
		bool direct_decode_ok = true;
		for (size_t i = 0; i < ubt_ctn.size(); ++i) {
			const htrefs& part = ubt_ctn[i];
			// the rule that speaks at this step, looked up above
			const bool by_rules = i < asked.size() && by_lookup_(part);
			const htref h = by_rules ? tau::geth(asked[i].front())
				: part.front();
			// A registered part gives one atom that is no atomless
			// disequality, as its executable holds one (build_far_run):
			// the atom-by-atom decode applies in neither. Before
			// formula_time_point its constraint decides nothing here; up
			// to its last fixed position it is its window-sized formula,
			// with the same solutions at this step.
			const far_entry* far_off = far_of_(part);
			if (far_off) raw_atoms.push_back(tau::_T());
			else flatten_and(h->get(), raw_atoms);
			if (far_off && time_point < formula_time_point) continue;
			tref basis = h->get();
			// what the part's own question notes is the attempt's only
			std::optional<far_only_notes> aside;
			if (far_off && demote) aside.emplace(far_only_notes_);
			if (far_off && time_point < highest_initial_pos) {
				basis = far_injected_() ? nullptr
					: far_surrogate_(*far_off, time_point);
				if (!basis) {
					far_gave_up = true;
					direct_decode_ok = false;
					break;
				}
			}
			// The interpreter's own memoized member, not the free
			// template -- the member shadows it inside the class.
			auto ground_r = update_to_time_point(basis, time_point);
			if (far_off && !ground_r.has_value()) {
				far_gave_up = true;
				direct_decode_ok = false;
				break;
			}
			TAU_TRY(tref grounded, std::move(ground_r));
			grounded = tau_lang::replace_deciding_tau_equations_last<node>(
				grounded, memory);
			auto normalized = normalize_non_temp<node>(grounded);
			if (!normalized.has_value() && !far_runs_.empty())
				far_gave_up = true;
			if (!normalized.has_value()) {
				step_diag.emplace_back(grounded,
					std::move(normalized).report());
				direct_decode_ok = false; break;
			}
			tref normed = normalized.value();
			r.merge(std::move(normalized));
			direct_parts.push_back(normed);
		}
		if (direct_decode_ok) {
			// empty when every part is registered and left out above
			direct_conj = direct_parts.empty() ? tau::_T()
				: direct_parts.size() == 1 ? direct_parts.front()
				: tau::build_wff_and(direct_parts);
			LOG_DEBUG << "Step constraint grounded at " << time_point
				<< " under memory: " << LOG_FM(direct_conj);

			// Fast path first: bounded per-coordinate atomless decode, avoiding
			// the general solve()'s unbounded growth on a repeated disequality
			// system. Eligibility is checked on the raw, still-symbolic atom
			// (grounding is pure substitution and preserves the bf_neq shape,
			// but normalize_non_temp on direct_conj above can reshape it),
			// so the fast path grounds its own copy.
			if (std::ranges::all_of(raw_atoms,
					[](tref a) { return atomless_disequality_shaped<node>(a); })) {
				trefs grounded_atoms;
				grounded_atoms.reserve(raw_atoms.size());
				for (tref a : raw_atoms) {
					TAU_TRY(tref g,
						update_to_time_point(a, time_point));
					grounded_atoms.push_back(rewriter::replace<node>(g, memory));
				}
				TAU_TRY(auto fast, ocltl_direct_decode_missing<node>(grounded_atoms, missing_outputs, ledger_));
				LOG_DEBUG << "Missing outputs decoded atom by atom "
					"(fast path): " << LOG_VAL(fast);
				if (fast)
					for (tref mo : missing_outputs)
						if (auto it = fast->find(mo); it != fast->end()
							&& !global.contains(mo)) {
							TAU_TRY(tref value, canonicalize_committed_value<node>(it->second));
							mem.emplace(mo, value);
							global.emplace(mo, value);
						}
			}

			// Left missing on purpose: falls to the zero-default loop, not an
			// unconstrained solve, which could commit an early wrong witness
			// for a free out-of-window lookback var (e.g. o1[-1] before start).
		}
	}
	// A registered part's step formula gave up in the decode: the step goes
	// no further on it and is redone on the step-by-step executables.
	if (demote && far_gave_up && !far_runs_.empty()) {
		*demote = true;
		return r.with_error(code::solver_error, "a far part gave up on its "
			"window-sized step formula");
	}
	// The zero checks and the fallback solve below read the step spec or
	// direct_conj, which hold a registered part's formula when the step
	// spec does (far_parts): their notes are the attempt's only.
	std::optional<far_only_notes> conj_aside;
	if (far_spec) conj_aside.emplace(far_only_notes_);
	// Zero must run before the general solve, or a free lookback var could
	// get an early, wrong witness. During warm-up the clauses are not yet
	// active at this step, so zero is checked against the warm-up step
	// spec the provider solved, not against direct_conj.
	const bool in_warmup = time_point < formula_time_point;
	tref zero_check_conj = direct_conj;
	// Whether only the unset outputs the constraint reads are checked,
	// and the run's own state outputs are left out (see below).
	bool check_read_outputs_only = false;
	if (in_warmup) {
		zero_check_conj = flat_step_spec.empty() ? nullptr
			: tau_lang::replace_deciding_tau_equations_last<node>(
				flat_step_spec.size() == 1
				? flat_step_spec.front()
				: tau::build_wff_and(flat_step_spec), memory);
	} else if (!zero_check_conj && !flat_step_spec.empty()
		&& std::ranges::any_of(missing_outputs, [&](tref mo) {
			return !global.contains(mo)
				&& !is_excluded_output(tau::trim(mo)); }))
	{
		// Outside the shape the direct decode covers (an automaton
		// state, a revision's alternatives, a decode whose normalization
		// gave up), zero is checked against the step spec the provider
		// solved, grounded as the provider grounds it. A run with no step
		// spec (the strategy of a data game, a table) has no constraint
		// on the outputs its move leaves unset. A probe that gives up is
		// treated as on the other shapes: the zero is not committed, the
		// output goes to the fallback solve, and if that gives it no
		// value the step fails with the give-up's code. The grounding is
		// the one the provider made of the same parts at the same time
		// point, so a failure of it fails the step with its own code.
		// Cost: only a step that leaves unset an output that is not
		// excluded pays (the run's own state outputs never enter global,
		// so they are always unset, and are never probed): one grounding
		// of the step spec, then one normalization and one
		// satisfiability check of the whole grounded step spec per unset
		// output it reads (none for an output it does not read).
		auto sc = r.open("zero_check_step_spec");
		trefs grounded;
		grounded.reserve(flat_step_spec.size());
		for (tref part : flat_step_spec) {
			TAU_TRY(tref g, update_to_time_point(part,
				formula_time_point));
			grounded.push_back(g);
		}
		zero_check_conj = tau_lang::
			replace_deciding_tau_equations_last<node>(
				grounded.size() == 1 ? grounded.front()
				: tau::build_wff_and(grounded), memory);
		check_read_outputs_only = true;
	}
	trefs zero_default_missing;
	// The outputs whose zero check gave up rather than deciding, with the
	// code of that failure, and the code of a fallback solve that gave up:
	// an output left without a witness is then that failure, not unsat.
	std::vector<std::pair<tref, code>> zero_gave_up;
	std::optional<code> fallback_gave_up;
	bool fallback_refuted = false;
	// On the step spec: whether a zero committed with no check (an
	// excluded output's) was put in memory.
	// Later probes and the fallback solve substitute it, so a refusal
	// they find may come from that zero rather than from the spec.
	bool unchecked_zero_in_memory = false;
	// The zero of each output whose zero was refused.
	std::vector<std::pair<tref, tref>> refused_zeros;
	// Whether the fallback solve found a solution of the step's
	// constraint: an output it leaves without a value is then no
	// refutation.
	bool fallback_solved = false;
	{
	auto sc = r.open("zero_default_outputs");
	for (const auto& [o, _] : outputs) {
		const size_t ctype = ctx.type_of(o);
		tref ot = build_out_var_at_n<node>(get_var_name_node<node>(o), time_point, ctype);
		if (auto it = global.find(ot); it == global.end()) {
			tref zero_term = pack_zero_constant<node>(ctype);
			if (!zero_term) zero_term = tau::_0(ctype);
			// Only default to zero once verified consistent with the
			// step's ground constraint; error instead of silently
			// committing a default the spec forbids. On the step spec,
			// an output the constraint does not read cannot break it, and
			// a state output of the run (an excluded name) has the value
			// the provider put in memory, perhaps keyed by its
			// complement, which a zero probe would contradict.
			const bool check_zero = zero_check_conj
				&& (!check_read_outputs_only
					|| (!is_excluded_output(tau::trim(ot))
						&& tau_lang::contains<node>(
							zero_check_conj, ot)));
			bool default_ok = true;
			// An excluded output's zero is unchecked only where the step
			// constraint reads it: elsewhere it cannot take part in a
			// later refusal.
			const bool unchecked = check_read_outputs_only
				&& is_excluded_output(tau::trim(ot))
				&& zero_check_conj
				&& tau_lang::contains<node>(zero_check_conj, ot);
			if (check_zero) {
				assignment<node> probe = memory;
				probe[ot] = zero_term;
				report zero_default_diag;
				auto kept = tau_lang::probe_keeps_step_constraint<node>(
					zero_check_conj, probe);
				// An undecided probe commits nothing: the output
				// goes to the fallback solve, and its code is kept
				// for the case that gives it no value either.
				default_ok = kept.has_value() && kept.value();
				if (!kept.has_value())
					zero_gave_up.emplace_back(ot, last_error_code(
						kept.report())
						.value_or(code::solver_error));
				zero_default_diag.append(std::move(kept).report());
				if (!default_ok)
					step_diag.emplace_back(ot,
						std::move(zero_default_diag));
			}
			if (default_ok) {
				LOG_DEBUG << "Unset output defaults to zero: "
					<< LOG_FM(ot);
				if (unchecked && !memory.contains(ot))
					unchecked_zero_in_memory = true;
				mem.emplace(ot, zero_term);
				global.emplace(ot, zero_term);
			} else {
				zero_default_missing.push_back(ot);
				refused_zeros.emplace_back(ot, zero_term);
			}
		}
	}
	}
	if (!zero_default_missing.empty() && zero_check_conj) {
		auto sc = r.open("solve_zero_default_fallback");
		// With the zeros committed above: a solution of the constraint
		// without them could give a refused output a value that only
		// fits another value of the outputs already defaulted.
		zero_check_conj = rewriter::replace<node>(zero_check_conj, memory);
		LOG_DEBUG << "Zero violates the step constraint for "
			<< LOG_VAL(zero_default_missing) << ", solve it for them: "
			<< LOG_FM(zero_check_conj);
		auto fb_r = ::idni::tau_lang::solution_with_max_update<node>(
			zero_check_conj, time_point);
		if (fb_r.has_value()) {
			fallback_solved = true;
			auto fb = r.merge_take(std::move(fb_r));
			for (tref ot : zero_default_missing)
				if (auto it = fb->find(ot); it != fb->end()
					&& !global.contains(ot)) {
					// Canonicalize like the primary commit loop, or an
					// uncommon splitter value grows unbounded across steps.
					TAU_TRY(tref value, canonicalize_committed_value<node>(it->second));
					mem.emplace(ot, value);
					global.emplace(ot, value);
				}
		} else {
			// A fallback miss is not a step failure; the missing
			// witness is still caught, if it matters, further down,
			// where a fallback that gave up rather than finding no
			// solution keeps its code.
			if (report_refutes(fb_r.report())) fallback_refuted = true;
			else fallback_gave_up = last_error_code(fb_r.report())
				.value_or(code::solver_error);
			report rep = std::move(fb_r).report();
			rep.demote_errors_to_warnings();
			r.append(std::move(rep));
		}
	}
	conj_aside.reset();
	for (tref ot : zero_default_missing) {
		if (global.contains(ot)) continue;
		std::optional<code> own_gave_up;
		for (const auto& [o, c] : zero_gave_up)
			if (o == ot) { own_gave_up = c; break; }
		const missing_witness_verdict verdict = decide_missing_witness(
			own_gave_up, fallback_gave_up, fallback_refuted,
			fallback_solved, unchecked_zero_in_memory);
		// Only on the step spec: a zero committed there with no check
		// took part in the fallback solve (and perhaps in the probe that
		// refused this zero), so the missing value may come from that
		// zero and decides nothing. A zero this output's own probe
		// refused is then committed as before the check existed, with a
		// warning, rather than claim a refutation; unsat stays for a
		// refusal no unchecked zero took part in. A probe of this output
		// that gave up never commits its zero: the step fails below with
		// the probe's code.
		if (verdict.kind == missing_witness_verdict::commit_refused_zero) {
			auto it = std::ranges::find_if(refused_zeros,
				[&](const auto& p) { return p.first == ot; });
			assert(it != refused_zeros.end());
			r.warning("the zero committed for the unset output "
				+ TAU_TO_STR(ot) + " could not be checked against the "
				"step's constraints: a zero committed unchecked for "
				"another output took part in its check");
			mem.emplace(ot, it->second);
			global.emplace(ot, it->second);
			continue;
		}
		// The step itself fails, so the probes that forfeited stay errors.
		for (auto& [candidate, rep] : step_diag) {
			append_rejected_candidate(r, "the step-completion probe "
				"did not succeed", TAU_TO_STR(candidate), std::move(rep),
				false);
		}
		// A fallback or a zero check that gave up leaves the witness
		// undecided.
		if (verdict.kind == missing_witness_verdict::undecided)
			return r.with_assert_check_error(verdict.failure,
				"whether an output stream has a witness under the "
				"step's own constraints could not be decided");
		// The step's constraint has a solution, and zero is refuted for
		// this output under the values the step committed, yet the
		// solution gives it no value: the completion cannot go on, but
		// nothing is refuted.
		if (verdict.kind == missing_witness_verdict::no_value)
			return r.with_assert_check_error(verdict.failure,
				"the solution of the step's own constraints gives no "
				"value to an output stream that zero does not fit");
		// The step's constraint has no solution (the fallback refuted
		// it), or zero was refuted for this output: unsat.
		return r.with_assert_check_error(verdict.failure,
			"No valid witness for an output stream under the "
			"step's own constraints");
	}
	// A give-up while parts run on their window-sized formulas: nothing is
	// committed, and the step is redone on the step-by-step executables.
	if (demote && !far_runs_.empty() && (far_gave_up || !zero_gave_up.empty()
		|| fallback_gave_up || far_injected_()))
	{
		*demote = true;
		return r.with_error(code::solver_error, "a far part gave up on its "
			"window-sized step formula");
	}
	if (global.empty() && announce_no_output)
		LOG_INFO << "currently no output is specified";
	mem.committed = true;
	// update time_point and formula_time_point
	const int_t completed_time_point = time_point;
	if (time_point < formula_time_point) {
		// auto continue until lookback
		auto_continue = true;
		++time_point;
	} else {
		// auto continue until highest initial position, and through the
		// first steps of a spec with time constraints
		if (time_point < std::max(highest_initial_pos, first_steps_until_))
			auto_continue = true;
		++time_point;
		formula_time_point = time_point;
	}
	record_history(completed_time_point);
	// Before the memory of the step can be pruned: the goals it fulfils.
	record_fulfilled_goals(completed_time_point);
	prune_memory(completed_time_point);
	// NO maybe_gc() here: the caller consumes the returned output map
	// AFTER this return (run()'s write, api::step's serialization), and
	// prune_memory above may have evicted the completed step's entries --
	// the map's nodes' only remaining anchors. A sweep at this point frees
	// them under the caller's feet (seen as nondeterministic garbage keys
	// aborting write() on the qlt S-operator execution). The sweep runs at
	// the START of the next step instead; the returned map is pinned
	// through that sweep via last_outputs_ (IN-M1), so a host may keep
	// reading it while it feeds the next step.
	last_outputs_ = global;
	// The step completed; the forfeited probes' reports fold in demoted,
	// so the report keeps why they forfeited without the step reading as
	// failed.
	for (auto& [candidate, rep] : step_diag) {
		append_rejected_candidate(r, "the step-completion probe "
			"did not succeed", TAU_TO_STR(candidate), std::move(rep));
	}
	// The step has its values: why the paths and probes it rejected on
	// the way lost is for the debug log, not for the user.
	hide_rejected_candidates(r.report(), [&](const std::string& m) {
		LOG_DEBUG << "Rejected candidate of step "
			<< completed_time_point << ": " << m;
	});
	LOG_DEBUG << "Step " << completed_time_point << " done, continue "
		"without input: " << LOG_VAL(auto_continue);
	LOG_TRACE << "step/global: " << LOG_VAL(global);
	return r.with_assert_check_value(step_result{ global, auto_continue });
}

/** @internal @copydoc interpreter::step() @endinternal */
template <NodeType node>
result<typename interpreter<node>::step_result>
interpreter<node>::step()
{
	bool_carrier_scope<node> carrier(bool_carrier_);
	run_session_scope<node> session(ctx);
	result<step_result> r;
	// its failure keeps its own code: a give-up is not a broken invariant
	TAU_TRY(const bool initial_ok, calculate_initial_spec());
	if (!initial_ok) return r.with_assert_check_error(code::internal_error,
		"Failed to calculate initial spec");
	// what the step starts from is kept where nobody around has opened one
	whole_or_nothing taken(*this);
	if (announced_step_ != time_point) { // announce only once
		LOG_INFO << "Execution step: " << time_point << "\n";
		announced_step_ = time_point;
	}
	input_ended = false;
	ended_stream.clear();
	failed_read_stream.clear();
	// Get inputs for this step
	auto [step_inputs, _] = build_inputs_for_step(time_point);
	if (auto reads = provider_->read_set(step_inputs)) {
		// A provider keeps the streams its strategy reads. A stream a
		// quoted update reads before its own step is read at every step
		// too: the update takes it from the run's history.
		for (tref v : step_inputs)
			if (quoted_inputs_.contains(get_var_name<node>(v))
				&& std::ranges::none_of(*reads, [&](tref n) {
					return tau::get(n) == tau::get(v); }))
						reads->push_back(v);
		step_inputs = *reads;
	} else {
		TAU_TRY(step_inputs, appear_within_lookback(step_inputs));
	}
	// Get values for inputs which do not exceed time_point
	std::optional<std::pair<std::optional<assignment<node>>, bool>> read_v;
	{
		auto sc = r.open("read_step_inputs");
		read_v = r.merge_take(read(step_inputs, time_point));
	}
	// Hard error reading/parsing an input (its report is merged above):
	// stop like the quit case below, not a "successful", auto-continuing
	// empty step -- that made every caller's driver loop treat a read
	// error as ordinary progress and keep looping on it instead of
	// stopping. invalid_state, not io_error: a rejected input value is
	// the same "awaiting a valid value" state as the quit case, and lets
	// continue_running() re-prompt for it instead of ending the run.
	if (!read_v) {
		return r.with_assert_check_error(code::invalid_state, messages::failed_to_read_step_input);
	}
	auto& [values, is_quit] = *read_v;
	LOG_DEBUG << "Inputs read at step " << time_point << ": "
		<< LOG_VAL(values);
	// Empty input: clean end-of-inputs/quit signal
	if (is_quit) {
		input_ended = true;
		return r.with_assert_check_error(code::invalid_state, "no more input; the stream has ended");
	}
	if (!values.has_value()) {
		return r.with_assert_check_error(code::invalid_state, messages::failed_to_read_step_input);
	}

	TAU_TRY_OR(r, step(values.value()), code::internal_error,
		"Step did not produce a result");
	DBG(assert(r.is_well_formed());)
	taken.keep();
	return r;
}

/** @internal @copydoc interpreter::prune_memory @endinternal */
template <NodeType node>
void interpreter<node>::prune_memory(int_t completed_time_point) {
	// Once calculate_initial_spec() reaches final_system, step_spec is
	// fixed to ubt_ctn with its literal ("initial") time positions still
	// embedded, and every future step substitutes memory into it -- so
	// any entry at or below highest_initial_pos is read for the lifetime
	// of the interpreter and must never be evicted.
	//
	// Every other entry was produced by resolving a relative shift
	// (see update_to_time_point / fm_at_time_point), and those are only
	// ever read within [formula_time_point - lookback, formula_time_point]
	// (see update_to_time_point's use in step() and appear_within_lookback).
	// formula_time_point is non-decreasing, so once an entry's time point
	// falls below that window it can never be read by a future step
	// again -- it would ordinarily be safe to drop.
	//
	// However, run()'s driver calls update() *after* step() returns,
	// referencing completed_time_point (== old time_point) via a literal
	// shift such as `o2[-1]` (see run()'s use of `time_point - 1` and
	// is_memory_access_valid). That is a step later than this function
	// sees, so never evict the step that was just completed -- only
	// entries strictly older than it -- giving such a caller one full
	// step to reference it before it is gone.
	// Before formula_time_point a part a revision kept is asked at the next
	// step itself (part_at_), and the first steps of a part it built read
	// the steps before the revision as well (first_steps_of_body).
	int_t oldest_needed = std::min(
		std::min(formula_time_point, completed_time_point + 1) - lookback,
		completed_time_point);
	if (revision_start_ >= 0 && completed_time_point < formula_time_point)
		oldest_needed = std::min(oldest_needed, revision_reads_from_);
	std::erase_if(memory, [&](const auto& kv) {
		// IN-M5: a solution can key an aux bit by its complement
		// (o__ltl_s0__[t]', bf_neg-wrapped; see write()). Unwrap so
		// such entries age out like the stream entry they stand for,
		// instead of accumulating one per step for the run's lifetime.
		tref key = kv.first;
		while (tau::get(key).has_child()
			&& tau::get(key)[0].is(tau::bf_neg))
			key = tau::get(key)[0].first();
		tref v = tau::trim(key);
		// Leave non-stream entries (e.g. solved uninterpreted constants)
		// alone: they are not time-indexed and do not grow with time_point.
		if (!is_io_var<node>(v) || !is_io_initial<node>(v)) return false;
		int_t t = get_io_time_point<node>(v);
		if (t <= highest_initial_pos) return false;
		return t < oldest_needed;
	});
}

/** @internal @copydoc interpreter::record_history @endinternal */
template <NodeType node>
void interpreter<node>::record_history(int_t step) {
	for (const auto& [key, value] : memory) {
		// a key wrapped in a complement (an aux bit, see prune_memory)
		// is no stream value a formula reads
		tref v = tau::trim(key);
		if (!is_io_var<node>(v) || !is_io_initial<node>(v)
			|| get_io_time_point<node>(v) != step) continue;
		history_.record(get_var_name<node>(v), tau::get(v).get_ba_type(),
			tau::get(v).is_input_variable(), step, value);
	}
	// the run keeps its last revision_history_steps steps, from step
	// + 1 - revision_history_steps to step; the past operators of the
	// running specification are carried over the steps it drops first
	const size_t keep = revision_history_steps;
	if (keep && (size_t)step >= keep
		&& step + 1 - (int_t)keep > history_.kept_from())
	{
		carry_past_operators(step);
		history_.forget_before(step + 1 - (int_t)keep);
	}
}

/** @internal @copydoc interpreter::oldest_kept_step @endinternal */
template <NodeType node>
int_t interpreter<node>::oldest_kept_step() const {
	const size_t keep = history_.given ? 0 : revision_history_steps;
	int_t oldest = history_.kept_from();
	if (keep && (size_t)time_point > keep)
		oldest = std::max(oldest, time_point - (int_t)keep);
	return oldest;
}

/** @internal @copydoc interpreter::collect_live_refs @endinternal */
template <NodeType node>
void interpreter<node>::collect_live_refs(std::unordered_set<tref>& keep) const {
	// ubt_ctn, original_spec, and ctx.{types,inputs,outputs} hold htrefs
	// directly; bintree<node>::gc() preserves their nodes via M's
	// non-expired weak_ptr entries, no walk needed.
	for (const trefs& part_alts : step_spec)
		keep.insert(part_alts.begin(), part_alts.end());
	for (auto& [k, v] : memory)  { keep.insert(k); keep.insert(v); }
	// the fold of a registered part taken back reads this copy of memory
	for (auto& [k, v] : far_fold_memory_) { keep.insert(k); keep.insert(v); }
	for (auto& [k, _] : inputs)  keep.insert(k);
	for (auto& [k, _] : outputs) keep.insert(k);
	// IN-M1: the previous step's returned map (see step()'s lifetime
	// note) and the raw atom trefs of the cached Mealy solution, which
	// nothing else anchors.
	for (auto& [k, v] : last_outputs_) { keep.insert(k); keep.insert(v); }
	if (cached_solution) {
		for (const auto& [atom, _] : cached_solution->atoms)
			keep.insert(atom);
		keep.insert(cached_solution->history.begin(),
			cached_solution->history.end());
	}
	if (provider_) provider_->collect_live_refs(keep);
	output_partition.collect_live_refs(keep);
}

/** @internal @copydoc interpreter::maybe_gc @endinternal */
template <NodeType node>
void interpreter<node>::maybe_gc(const assignment<node>* pin) {
	const size_t m_pre = tau::m_size();
	// A store near the memory limit sweeps whatever the growth trigger
	// says, and even with gc disabled: the store counts under that limit,
	// and the alternative is a command stopped by the limit over nodes a
	// sweep would have freed. This is the one place a sweep can be forced,
	// because it is the one place the whole root set is known -- see
	// collect_live_refs below.
	if (!sweeps_near_memory_limit
		|| !tree_store_near_memory_limit<node>())
	{
		if (gc_growth_factor <= 0.0) return;
		// Floor: don't sweep until M is non-trivially large. Bounds peak
		// size for any workload (a sweep fires no later than
		// M = gc_min_size + growth).
		if (m_pre < gc_min_size) return;
		// Amortize: don't sweep unless M grew enough since the last sweep.
		if ((double)m_pre < gc_growth_factor * (double)m_at_last_gc)
			return;
	}

	const auto t0 = std::chrono::steady_clock::now();
	std::unordered_set<tref> keep;
	if (pin) for (const auto& [k, v] : *pin) {
		keep.insert(k);
		keep.insert(v);
	}
	// every interpreter of the process shares the store; one released by
	// api::reset holds nothing to keep
	live_registry<interpreter>::for_each([&](const interpreter& i) {
		if (i.resets_at_build == resets) i.collect_live_refs(keep);
	});
	definitions<node>::instance().collect_live_refs(keep);
	// The Tau-BDD store holds raw Tau trefs (variables) and is not swept
	// by bintree<node>::gc(), so its references must be pinned.
	tau_term_bdd<node>::collect_live_refs(keep);
	// ba_types::type_trees(), ubt_ctn, original_spec and the io_context
	// maps hold htrefs — gc() preserves their nodes via M's non-expired
	// weak_ptr entries, no explicit walk needed. Caches made with
	// tree<node>::create_cache<>() are filtered by gc_callbacks, and
	// (under TAU_CACHE) tau_term_bdd's operation tables are cleared by its
	// own gc_callback.
	bintree<node>::gc(keep);

	const size_t m_post = tau::m_size();
	// bintree<node>::gc() early-returns -- leaving keep holding only the
	// roots passed in above, not every survivor -- when nothing expired
	// or gc is disabled; M is untouched either way, so keep is
	// authoritative only when the sweep actually ran. keep is always a
	// subset of the post-gc survivor set (every entry pinned above is
	// reachable, hence retained), so keep.size() == m_post is not just a
	// proxy: a same-size subset of a finite set is the whole set, so
	// this equality holds exactly when keep IS the complete survivor
	// set -- a direct, self-checking test, sharper than comparing
	// m_post < m_pre.
	if (keep.size() == m_post) {
		// The step rewrite memo is a pure cache holding raw trefs that
		// collect_live_refs does not walk, so a completed sweep can
		// free an entry's key or value out from under it. Prune by
		// pointer only (tp_rewrite_memo_'s hash/equality are the
		// default pointer ones, no dereference) rather than clearing;
		// tp_rewrite_memo_t_ is left alone, the surviving entries are
		// still valid for that time point.
		live_registry<interpreter>::for_each([&](interpreter& i) {
			auto& memo = i.tp_rewrite_memo_;
			for (auto it = memo.begin(); it != memo.end(); )
				if (!keep.contains(it->first)
					|| !keep.contains(it->second))
					it = memo.erase(it);
				else ++it;
		});
		// the constants no survivor names
		ba_constants<node>::collect(keep);
	}
#ifdef __linux__
	// Return free heap pages to the OS so RSS reflects live allocation
	// rather than allocator fragmentation. Cheap (microseconds).
	malloc_trim(0);
#endif
	const auto dt_us = std::chrono::duration_cast<std::chrono::microseconds>(
		std::chrono::steady_clock::now() - t0).count();
	m_at_last_gc = m_post;
	LOG_DEBUG << "Garbage collected at step " << time_point << ": nodes "
		<< m_pre << " -> " << m_post << ", pinned " << keep.size()
		<< ", " << dt_us << " us";
}

// @p f with each time constraint (`[t > 3]`) decided at step @p t. A
// continuation kept as its always body, without the executability transform
// that turns the constraints into flag streams (compute_part_continuations),
// holds them as written, as does the executable of a part whose body reads
// no step before its own (clock_read_body), and the solver takes no time
// constraint.
template <NodeType node>
static tref decide_time_constraints(tref f, const int_t t) {
	using tau = tree<node>;
	subtree_map<node, tref> values;
	for (tref c : tau::get(f).select_top(is<node, tau::constraint>))
		values.emplace(c, tau::trim(ctn_holds_at<node>(c, t)
			? tau::_T() : tau::_F()));
	return values.empty() ? f : rewriter::replace<node>(f, values);
}

template <NodeType node>
static bool goal_body_nests_temporal(tref body);

// @p fm, a specification asked from step @p from on, with each time constraint
// of its always statements that is the same at every step from there on decided:
// `o1[t] = i2[t] || (i2[2] = 0 && [t = 2])` is `o1[t] = i2[t]` from step 3 on. What
// such a constraint guards is gone with it, a fixed step the run never read
// among it. A body that holds a past operator, which reads the steps before,
// stays, and so does one that would become F. So does, in a disjunction of
// statements, the alternatives of a rule or the sides of a choice, one that asks
// nothing any more: `(G a) || T` would be T, and the rule a gone. Its other
// statements are decided, so two that say the same from there on are one.
template <NodeType node>
static tref with_constraints_decided_from(tref fm, const int_t from) {
	using tau = tree<node>;
	auto decide = [&](auto&& self, tref st, const bool whole) -> tref {
		const auto& t = tau::get(st);
		if ((t.child_is(tau::wff_or) || t.child_is(tau::wff_and))
			&& t.find_top(is_child<node, tau::wff_always>))
		{
			tref l = self(self, t[0].first(), false);
			tref r = self(self, t[0].second(), false);
			if (l == t[0].first() && r == t[0].second()) return st;
			if (tau::subtree_equals(l, r)) return l;
			return t.child_is(tau::wff_or) ? tau::build_wff_or(l, r)
				: tau::build_wff_and(l, r);
		}
		if (!t.child_is(tau::wff_always)) return st;
		tref body = tau::trim2(st);
		if (tau::get(body).find_top([](tref n) {
			return is_child<node>(n, tau::wff_since)
				|| is_child<node>(n, tau::wff_trigger); })) return st;
		subtree_map<node, tref> values;
		for (tref c : tau::get(body).select_top(
			is<node, tau::constraint>))
		{
			// each kind is constant past its numeral
			const auto& ctn = tau::get(c);
			const int_t k = ctn[0][0].is(tau::num)
				? get_payload_int<node>(ctn[0][0])
				: get_payload_int<node>(ctn[0][1]);
			const bool holds = ctn_holds_at<node>(c, from);
			if ((k >= from && ctn_holds_at<node>(c, k) != holds)
				|| ctn_holds_at<node>(c, std::max(from, k) + 1) != holds)
					continue;
			values.emplace(c, tau::trim(holds ? tau::_T() : tau::_F()));
		}
		if (values.empty()) return st;
		use_hooks_guard<node> hooks_on(true);
		tref decided = tau::reget(rewriter::replace<node>(body, values));
		if (tau::get(decided).equals_F()
			|| (!whole && tau::get(decided).equals_T())) return st;
		return tau::build_wff_always(decided);
	};
	trefs statements;
	::idni::tau_lang::gather_top_conjuncts<node>(fm, statements);
	bool changed = false;
	for (tref& st : statements)
		if (tref d = decide(decide, st, true); d != st)
			st = d, changed = true;
	return changed ? build_wff_and<node>(statements) : fm;
}

// @p fm, a running specification about to be revised at step @p from, with each
// conjunct of an always statement that reads fixed steps only, not yet played,
// asked at the last step it names (pwr_fixed_at_their_step): `o1[4] = 0` as
// `[t != 4] || o1[t] = 0`, the same statement. Where a later update overrules it at
// its step, it is over with that step; as written it would be false at every step
// after it, and the rules beside it would never hold again. Nor does a value of
// that step still to be chosen let the run off those rules before it. With
// @p own_step a statement that reads an earlier step stays as it is here: the
// revision of its part writes it so itself, for all its alternatives alike
// (pointwise_revision).
template <NodeType node>
static tref fixed_steps_asked_until_played(tref fm, const int_t from,
	const bool own_step)
{
	using tau = tree<node>;
	subtree_map<node, tref> statements;
	for (tref aw : tau::get(fm).select_top(is_child<node, tau::wff_always>)) {
		tref body = tau::trim2(aw);
		if (goal_body_nests_temporal<node>(body)) continue;
		if (own_step && std::ranges::any_of(tau::get(body).select_top(
			is_child<node, tau::io_var>), [](tref v) {
				return !is_io_initial<node>(v)
					&& get_io_var_shift<node>(v) != 0; })) continue;
		if (tref at_step = pwr_fixed_at_their_step<node>(body, from);
			at_step != body)
				statements.emplace(aw, tau::build_wff_always(at_step));
	}
	return statements.empty() ? fm
		: rewriter::replace<node>(fm, statements);
}

// What the conjunct @p c of an always statement asks at step @p u: its time
// constraints decided there, and what they leave out gone.
template <NodeType node>
static tref asked_at_step(tref c, const int_t u) {
	use_hooks_guard<node> hooks_on(true);
	return tree<node>::reget(decide_time_constraints<node>(c, u));
}

template <NodeType node>
static tref bind_steps_from(tref fm, const int_t from);

// @p fm, a specification asked from step @p from on, with the first steps of each
// conjunct of its always statements that looks back written out at the values the
// run played (@p played puts them in): `o1[t] = i2[t-1]` from step 2 on, after i2[1] =
// 1, as `o1[2] = 1 && (o1[t] = i2[t-1] || [t < 3])`. The two say the same after that
// history. An input the run did not read then, as nothing depended on it, sets
// @p unknown. With @p for_every_value a conjunct that reads one is asked for every
// value of it, those of @p update first, as long as the outputs have an answer to
// all that is asked; the others are not asked at that step, and @p left_out holds
// them. In a choice between statements each side is written out by itself. With
// @p goals so is a goal: `F (o1[t] != o1[t-1])` from step 2 on, after
// o1[1] = 1, is `o1[2] != 1 || F (o1[t] != o1[t-1])`, whose first step the game would
// not count. nullptr when nothing looks back, a goal does without @p goals, a statement
// nests a temporal operator, the value of an output is missing, or a first step cannot
// hold with the values played, which sets @p cannot_hold. A goal that reads no step
// before @p from stays as it is.
template <NodeType node>
static tref first_steps_written_out(tref fm, tref update, const int_t from,
	const auto& played, const bool for_every_value, const bool goals,
	bool& unknown, trefs& left_out, bool& cannot_hold)
{
	using tau = tree<node>;
	auto lookback = [](tref n) {
		return get_max_shift<node>(tau::get(n).select_top(
			is_child<node, tau::io_var>));
	};
	auto conjuncts_of = [](tref n) {
		trefs cs;
		::idni::tau_lang::gather_top_conjuncts<node>(n, cs);
		return cs;
	};
	trefs of_update;
	for (tref st : conjuncts_of(update))
		if (tau::get(st).child_is(tau::wff_always))
			for (tref c : conjuncts_of(tau::trim2(st)))
				of_update.push_back(c);
	// a first step that reads a value the run does not have
	struct unknown_step { tref step, conjunct; size_t statement; };
	std::vector<unknown_step> unknown_steps;
	trefs statements = conjuncts_of(fm), asked;
	std::vector<trefs> bodies(statements.size());
	bool changed = false;
	// the statement @p st written out: a conjunct of the whole goes to
	// bodies[i], a part of a choice comes back
	auto write = [&](auto&& self, tref st, const size_t i, const bool whole)
		-> tref
	{
		if (lookback(st) == 0) return st;
		const auto& t = tau::get(st);
		if (t.child_is(tau::wff_and) || t.child_is(tau::wff_or)) {
			tref l = self(self, t[0].first(), i, false);
			tref r = l ? self(self, t[0].second(), i, false) : nullptr;
			if (!r) return nullptr;
			return t.child_is(tau::wff_and) ? tau::build_wff_and(l, r)
				: tau::build_wff_or(l, r);
		}
		// a goal whose time constraints let it read no step before
		// @p from, as those of a complement, stays as it is
		if (t.child_is(tau::wff_sometimes)) {
			tref body = tau::trim2(st);
			if (goal_body_nests_temporal<node>(body)) return nullptr;
			const int_t k = lookback(st);
			bool reads_before = false;
			for (int_t u = from; u < from + k; ++u)
				for (tref v : tau::get(asked_at_step<node>(body, u))
					.select_top(is_child<node, tau::io_var>))
						reads_before = reads_before
							|| get_io_var_shift<node>(v) > u - from;
			if (!reads_before) return st;
			if (!goals) return nullptr;
			changed = true;
			trefs met;
			for (int_t u = from; u < from + k; ++u) {
				auto at = tau_lang::update_to_time_point<node>(
					asked_at_step<node>(body, u), u);
				if (!at.has_value()) return nullptr;
				tref step = played(at.value());
				bool missing = false;
				for (tref v : tau::get(step).select_top(
					is_child<node, tau::io_var>))
				{
					if (!is_io_initial<node>(v)
						|| get_io_time_point<node>(v) >= from) continue;
					if (!tau::get(v).is_input_variable()) return nullptr;
					// met there only when it is for every value of an
					// input nobody knows
					step = build_wff_all<node>(v, step, false);
					missing = true;
				}
				if (missing) {
					auto n = normalize_non_temp<node>(step);
					if (!n.has_value() || tau::get(n.value()).find_top(
						is_quantifier<node>)) return nullptr;
					step = n.value();
				}
				if (tau::get(step).equals_T()) return step;
				if (!tau::get(step).equals_F()) met.push_back(step);
			}
			met.push_back(st);
			return tau::build_wff_or(met);
		}
		if (!t.child_is(tau::wff_always)) return nullptr;
		// the guards an earlier update left in a side of a choice are over:
		// they do not add up from update to update. A side of steps that
		// are all over is T then, and no statement any more.
		if (!whole) {
			st = with_constraints_decided_from<node>(st, from);
			if (lookback(st) == 0) return st;
			if (!tau::get(st).child_is(tau::wff_always)) return nullptr;
		}
		tref body = tau::trim2(st);
		if (goal_body_nests_temporal<node>(body)) return nullptr;
		trefs out;
		for (tref c : conjuncts_of(body)) {
			const int_t k = lookback(c);
			// one its time constraints leave out there says nothing then
			bool says = false;
			for (int_t u = from; !says && u < from + k; ++u)
				says = !tau::get(asked_at_step<node>(c, u)).equals_T();
			if (!says) { out.push_back(c); continue; }
			changed = true;
			for (int_t u = from; u < from + k; ++u) {
				const tref here = asked_at_step<node>(c, u);
				if (tau::get(here).equals_T()) continue;
				auto at = tau_lang::update_to_time_point<node>(here, u);
				if (!at.has_value()) return nullptr;
				tref step = played(at.value());
				if (tau::get(step).equals_T()) continue;
				if (tau::get(step).equals_F()) {
					cannot_hold = cannot_hold || whole;
					return whole ? nullptr : tau::_F();
				}
				bool missing = false;
				for (tref v : tau::get(step).select_top(
					is_child<node, tau::io_var>))
				{
					if (!is_io_initial<node>(v)
						|| get_io_time_point<node>(v) >= from) continue;
					if (!tau::get(v).is_input_variable()) return nullptr;
					step = build_wff_all<node>(v, step, false);
					missing = true;
				}
				if (missing) {
					auto n = normalize_non_temp<node>(step);
					if (!n.has_value() || tau::get(n.value()).find_top(
						is_quantifier<node>)) return nullptr;
					unknown = true;
					step = n.value();
					if (tau::get(step).equals_T()) continue;
					if (whole) {
						unknown_steps.push_back({ step, c, i });
						continue;
					}
					if (!for_every_value || tau::get(step).equals_F()) {
						left_out.push_back(c);
						continue;
					}
				}
				out.push_back(step);
				if (whole) asked.push_back(step);
			}
			out.push_back(tau::build_wff_or(c, tau::build_wff_ctn_lt(
				tau::get(tau::ctnvar, relative_time_variable<node>(body)),
				tau::get_num(static_cast<size_t>(from + k)))));
		}
		if (!whole) return tau::build_wff_always(build_wff_and<node>(out));
		bodies[i] = std::move(out);
		return st;
	};
	for (size_t i = 0; i < statements.size(); ++i) {
		statements[i] = write(write, statements[i], i, true);
		if (!statements[i]) return nullptr;
	}
	if (!changed) return nullptr;
	// whether the outputs can answer every input at the steps asked
	auto answered = [&](const trefs& steps) {
		if (steps.empty()) return true;
		auto n = normalize_non_temp<node>(bind_steps_from<node>(
			build_wff_and<node>(steps), from));
		return n.has_value() && tau::get(n.value()).equals_T();
	};
	std::stable_partition(unknown_steps.begin(), unknown_steps.end(),
		[&](const unknown_step& u) {
			return std::ranges::any_of(of_update, [&](tref c) {
				return tau::subtree_equals(c, u.conjunct); });
		});
	const bool answers = !unknown_steps.empty() && for_every_value
		&& answered(asked);
	for (const unknown_step& u : unknown_steps) {
		bool ask = for_every_value && !tau::get(u.step).equals_F();
		if (ask) {
			asked.push_back(u.step);
			if (answers && !answered(asked)) {
				ask = false;
				asked.pop_back();
			}
		}
		if (ask) bodies[u.statement].push_back(u.step);
		else left_out.push_back(u.conjunct);
	}
	for (size_t i = 0; i < statements.size(); ++i)
		if (!bodies[i].empty()) statements[i] = tau::build_wff_always(
			build_wff_and<node>(bodies[i]));
	return build_wff_and<node>(statements);
}

// @p fm, a specification revised at step @p from, with its always statements asked
// for every value of each input at a step before @p from from @p oldest on that they
// still read: the run did not read it when nothing depended on it, and nobody
// knows it now. Where it no longer matters, it is gone: `o1[t] = i1[t-1] || i1[2] = 0
// && [t < 4]` is `o1[t] = i1[t-1]`. A statement that nests a temporal operator, or
// where a quantifier would stay, is left as it is.
template <NodeType node>
static tref for_every_unread_input(tref fm, const int_t from,
	const int_t oldest)
{
	using tau = tree<node>;
	subtree_map<node, tref> statements;
	for (tref aw : tau::get(fm).select_top(is_child<node, tau::wff_always>)) {
		tref body = tau::trim2(aw);
		if (goal_body_nests_temporal<node>(body)) continue;
		trefs cs;
		::idni::tau_lang::gather_top_conjuncts<node>(body, cs);
		bool changed = false;
		for (tref& c : cs) {
			trefs unread;
			for (tref v : tau::get(c).select_top(
				is_child<node, tau::io_var>))
			{
				if (!is_io_initial<node>(v)
					|| !tau::get(v).is_input_variable()) continue;
				const int_t at = get_io_time_point<node>(v);
				if (at >= oldest && at < from
					&& std::ranges::find(unread, v) == unread.end())
						unread.push_back(v);
			}
			if (unread.empty()) continue;
			tref all = c;
			for (tref v : unread) all = build_wff_all<node>(v, all, false);
			auto n = normalize_non_temp<node>(all);
			if (!n.has_value()
				|| tau::get(n.value()).find_top(is_quantifier<node>))
					continue;
			c = n.value();
			changed = true;
		}
		if (changed) statements.emplace(aw, tau::build_wff_always(
			build_wff_and<node>(cs)));
	}
	return statements.empty() ? fm
		: rewriter::replace<node>(fm, statements);
}

// @p fm, a conjunction of statements, without the always statements every step
// keeps, whatever is played: T when no other statement is left, F when no step can
// keep one of them.
template <NodeType node>
static tref without_unasked_statements(tref fm) {
	using tau = tree<node>;
	trefs statements, asked;
	::idni::tau_lang::gather_top_conjuncts<node>(fm, statements);
	for (tref st : statements) {
		if (tau::get(st).equals_T()) continue;
		if (tau::get(st).child_is(tau::wff_always)
			&& !goal_body_nests_temporal<node>(tau::trim2(st)))
		{
			auto n = normalize_non_temp<node>(tau::trim2(st));
			if (n.has_value() && tau::get(n.value()).equals_T()) continue;
			if (n.has_value() && tau::get(n.value()).equals_F())
				return tau::_F();
		}
		asked.push_back(st);
	}
	return asked.size() == statements.size() ? fm
		: asked.empty() ? tau::_T() : build_wff_and<node>(asked);
}

// @p fm, a specification, with each side of a choice between its statements gone
// that holds an always statement no step can keep: `(G o1[t] = 1) || (G (o1[t] = 0 &&
// o1[t] = 1))` is `G o1[t] = 1`. A choice is kept or given up as a whole by an update,
// where one statement gives way at a step alone.
template <NodeType node>
static tref without_dead_sides(tref fm) {
	using tau = tree<node>;
	auto walk = [&](auto&& self, tref st) -> tref {
		const auto& t = tau::get(st);
		const bool conj = t.child_is(tau::wff_and);
		if (conj || t.child_is(tau::wff_or)) {
			tref l = self(self, t[0].first());
			tref r = self(self, t[0].second());
			const bool no_l = tau::get(l).equals_F();
			const bool no_r = tau::get(r).equals_F();
			if (conj ? no_l || no_r : no_l && no_r) return tau::_F();
			if (no_l) return r;
			if (no_r) return l;
			if (l == t[0].first() && r == t[0].second()) return st;
			return conj ? tau::build_wff_and(l, r)
				: tau::build_wff_or(l, r);
		}
		if (!t.child_is(tau::wff_always)) return st;
		tref body = tau::trim2(st);
		if (goal_body_nests_temporal<node>(body)) return st;
		auto n = normalize_non_temp<node>(body);
		return n.has_value() && tau::get(n.value()).equals_F()
			? tau::_F() : st;
	};
	trefs statements;
	::idni::tau_lang::gather_top_conjuncts<node>(fm, statements);
	bool changed = false;
	for (tref& st : statements) {
		if (!tau::get(st).child_is(tau::wff_or)
			|| !tau::get(st).find_top(is_child<node, tau::wff_always>))
				continue;
		if (tref s = walk(walk, st); s != st && !tau::get(s).equals_F())
			st = s, changed = true;
	}
	return changed ? build_wff_and<node>(statements) : fm;
}

// The step @p t of @p f, a continuation that holds its time constraints as
// written (decide_time_constraints), at a warm-up step @p t that reads @p f
// at the later step @p ut (get_ubt_ctn_at) where a constraint of @p f reads
// differently than at t; nullptr when none does. The time constraints of a
// running specification keep their steps (README, pointwise revision), also
// in the warm-up an update starts: beside an update with a lookback of 1 that
// takes effect at step 10, step 10 reads the continuation
// `[t = 10] -> o3[t] = 1` at step 11, where the constraint is false and
// o3[10] would be free. The executable form of a part asks such steps as the
// fixed positions of its run prefix; an always body kept as written, as
// compute_part_continuations keeps an alternative the transform refuted,
// has none. When the deepest lookback of @p f, read back from t, reaches a step
// before @p start, the step the specification took effect at, the step t of
// @p f is in its own warm-up: nullptr too, whichever of its io vars the
// constraint guards. A step of @p f that reads a past value the run did not
// keep, an input no earlier step read, cannot be asked as written: nullptr
// as well: the caller asks @p f at ut alone, as it asks any continuation
// (get_ubt_ctn_at), and never plays a weaker alternative in its place.
template <NodeType node>
static result<tref> written_clock_step(tref f, const int_t t,
	const int_t ut, const int_t start, const assignment<node>& memory)
{
	using tau = tree<node>;
	result<tref> r;
	if (ut == t) return r.with_value(nullptr);
	const trefs ctns = tau::get(f).select_top(is<node, tau::constraint>);
	if (std::ranges::none_of(ctns, [&](tref c) {
			return ctn_holds_at<node>(c, t)
				!= ctn_holds_at<node>(c, ut); }))
		return r.with_value(nullptr);
	const trefs io_vars = tau::get(f).select_top(
		is_child<node, tau::io_var>);
	if (int64_t{ t } - get_max_shift<node>(io_vars) < start)
		return r.with_value(nullptr);
	// the fixed positions of f, which its step at ut reads alike
	std::set<std::pair<std::string, int_t>> fixed;
	for (tref v : io_vars)
		if (is_io_initial<node>(v)) fixed.emplace(
			get_var_name<node>(v), get_io_time_point<node>(v));
	TAU_TRY(tref at_t, fm_at_time_point<node>(f, io_vars, t));
	at_t = decide_time_constraints<node>(at_t, t);
	for (tref v : tau::get(at_t).select_top(is_child<node, tau::io_var>)) {
		if (!is_io_initial<node>(v)) continue;
		const int_t pos = get_io_time_point<node>(v);
		if (pos >= t || fixed.contains({ get_var_name<node>(v), pos })
			|| memory.contains(tau::get(tau::bf, v))) continue;
		LOG_DEBUG << "Warm-up step " << t << ": a time constraint held "
			"as written reads differently at step " << ut << ", and "
			"its step " << t << " reads " << TAU_TO_STR(v) << ", which the "
			"run did not keep: it is asked at step " << ut << " alone";
		return r.with_value(nullptr);
	}
	LOG_DEBUG << "Warm-up step " << t << ": a time constraint held as "
		"written reads differently at step " << ut << ", its step " << t
		<< " is asked as well: " << LOG_FM(at_t);
	return r.with_value(at_t);
}

// The rules that carry the state of @p f, the executable form of an
// alternative, from the step before @p t to @p t, grounded at @p t: its
// top-level conjuncts that read only streams the executable keeps itself
// (is_reserved_stream_name: the flags of its time constraints and goals),
// each at a step relative to its own, one of them at @p t. A warm-up step
// that asks the alternative only at a later step quantifies its flags at
// that step away, and leaves the flag at @p t free without them: a flag of
// a time constraint set there wrongly would hold for good, and the clause
// it guards would never be asked. A rule is left out when @p f fixes one of
// its streams at @p t (that initial value is asked), when it reads a step
// before @p start, the step the part was built from (a flag of the same
// name before it is another part's), and when it reads an earlier step
// whose value @p memory does not hold and @p f does not fix. Their
// conjunction, or nullptr when none is left.
template <NodeType node>
static result<tref> state_rules_at(tref f, const int_t t, const int_t start,
	const assignment<node>& memory)
{
	using tau = tree<node>;
	result<tref> r;
	// the streams @p f fixes, with the steps it fixes them at
	std::set<std::pair<std::string, int_t>> fixed;
	std::set<std::string> fixed_at_t;
	for (tref v : tau::get(f).select_top(is_child<node, tau::io_var>)) {
		if (!is_io_initial<node>(v)) continue;
		const int_t at = get_io_time_point<node>(v);
		fixed.emplace(get_var_name<node>(v), at);
		if (at == t) fixed_at_t.insert(get_var_name<node>(v));
	}
	trefs cs, rules;
	::idni::tau_lang::gather_top_conjuncts<node>(f, cs);
	for (tref c : cs) {
		const trefs vs = tau::get(c).select_top(
			is_child<node, tau::io_var>);
		if (vs.empty() || !std::ranges::all_of(vs, [&](tref v) {
				const std::string& name = get_var_name<node>(v);
				return !is_io_initial<node>(v)
					&& is_reserved_stream_name(name)
					&& !fixed_at_t.contains(name); }))
			continue;
		TAU_TRY(tref at_t, update_to_time_point<node>(c, t));
		const trefs grounded = tau::get(at_t).select_top(
			is_child<node, tau::io_var>);
		if (std::ranges::none_of(grounded, [&](tref v) {
				return get_io_time_point<node>(v) == t; })
			|| std::ranges::any_of(grounded, [&](tref v) {
				const int_t at = get_io_time_point<node>(v);
				return at < start || at > t; }))
			continue;
		// every earlier step it reads is one the run kept, or one @p f
		// fixes, which the step asks beside it
		tref read = rewriter::replace<node>(at_t, memory);
		if (std::ranges::any_of(tau::get(read).select_top(
			is_child<node, tau::io_var>), [&](tref v) {
				const int_t at = get_io_time_point<node>(v);
				return at != t && !fixed.contains(
					{ get_var_name<node>(v), at }); }))
			continue;
		rules.push_back(at_t);
	}
	if (rules.empty()) return r.with_value(nullptr);
	return r.with_value(rules.size() == 1 ? rules.front()
		: tau::build_wff_and(rules));
}

// @p f asked at step @p u, before any grounding, with each comparison that
// reads a step before step 0 there written as false: neither an update
// (decide_missing_reads_) nor a specification (start_reads_at_zero) depends on
// one.
template <NodeType node>
static tref decide_reads_before_zero(tref f, const int_t u) {
	using tau = tree<node>;
	subtree_map<node, tref> decided;
	for (tref a : tau::get(f).select_top(is_atomic_fm<node>)) {
		if (std::ranges::any_of(
			tau::get(a).select_top(is_child<node, tau::io_var>),
			[&](tref v) { return !is_io_initial<node>(v)
				&& u - get_io_var_shift<node>(v) < 0; }))
					decided.emplace(a, tau::_F());
	}
	return decided.empty() ? f : rewriter::replace<node>(f, decided);
}

// @p f, a formula of fixed steps, asked for every value of the inputs before step
// @p t it reads and the run has no value of (@p values holds those it has): `o1[3] =
// o1[2]' && (o1[3] = i1[2] || o1[2] = i1[2])` with i1[2] never read and o1[2] = 0 is
// `o1[3] = 1`. @p f itself when it has them all, nullptr when it reads an output it has
// no value of, or when a quantifier stays.
template <NodeType node>
static tref for_every_missing_value(tref f, const int_t t,
	const assignment<node>& values)
{
	using tau = tree<node>;
	trefs missing;
	for (tref v : tau::get(f).select_top(is_child<node, tau::io_var>)) {
		if (get_io_time_point<node>(v) >= t
			|| values.contains(tau::get(tau::bf, v))) continue;
		if (!tau::get(v).is_input_variable()) return nullptr;
		missing.push_back(v);
	}
	if (missing.empty()) return f;
	tref all = rewriter::replace<node>(f, values);
	for (tref v : missing) all = build_wff_all<node>(v, all, false);
	auto n = normalize_non_temp<node>(all);
	return n.has_value()
		&& !tau::get(n.value()).find_top(is_quantifier<node>)
			? n.value() : nullptr;
}

// The conjuncts of @p body, an always body of a part a revision built from
// step @p start on, at the steps from @p start to @p ut - 1, each grounded at
// its step, its time constraints and its reads before step 0 decided there:
// what the part asks beside its executable form, which is asked from step
// @p ut on and reads no step before @p start. Of these, only those that read a
// stream at step @p t or later: one that reads played steps alone was asked
// when they were played. With @p played_too, those are given as well. With
// @p conditions, one about step @p t or later that reads steps before @p start alone
// is given too: nobody asked it when they were played, and it says whether the part
// can be kept here (`o1[t] = i1[t-1] && (i1[t-1] = 1 || [t != 2])` at step 2, from
// which the revision holds). A step
// before @p t is read at its value in @p values. A conjunct that reads there a
// value the run does not have (an input no step read, a step the run no longer
// keeps) is asked for every such value (for_every_missing_value), and left out at
// that step when no output fits them all. One that is false there whatever the
// values are is asked: the body does not play a step its time constraint leaves out.
// One that is false for want of a step before step 0 is left out: a tree made by a
// program is not given the guard that parsing a text writes (start_reads_at_zero).
template <NodeType node>
static result<trefs> first_steps_of_body(tref body, const int_t t,
	const int_t ut, const int_t start, const assignment<node>& values,
	const bool played_too = false, const bool conditions = false)
{
	using tau = tree<node>;
	result<trefs> r;
	trefs cs, asked;
	::idni::tau_lang::gather_top_conjuncts<node>(body, cs);
	for (tref c : cs) {
		if (tau::get(c).find_top(is_uconst<node>)
			|| tau::get(c).find_top([](tref n) {
				const auto& x = tau::get(n);
				return is_child_temporal_quantifier<node>(n)
					|| (x.has_child()
						&& sat_needs_ltl_pipeline(x[0].value.nt));
			})) continue;
		// how far back its last read is; one that reads none relative to
		// its step (a time constraint, a fixed step) is asked at each
		std::optional<int_t> last;
		for (tref v : tau::get(c).select_top(
			is_child<node, tau::io_var>))
		{
			if (is_io_initial<node>(v)) continue;
			const int_t shift = get_io_var_shift<node>(v);
			last = last ? std::min(*last, shift) : shift;
		}
		for (int_t u = played_too ? start : std::max(start, t); u < ut; ++u)
		{
			const int_t read = u - last.value_or(0);
			if (!played_too && read < t && !(conditions && read < start))
				continue;
			// its clocks first: a read before step 0 beside a time
			// constraint that is over is none of its reasons
			const tref at_step = tau::get(c).find_top(
				is<node, tau::constraint>) ? asked_at_step<node>(c, u) : c;
			const tref decided = decide_reads_before_zero<node>(at_step, u);
			TAU_TRY(tref at_u, update_to_time_point<node>(decided, u));
			if (tau::get(at_u).equals_T()) continue;
			tref for_all = for_every_missing_value<node>(at_u, t, values);
			if (!for_all || ((for_all != at_u || decided != at_step)
				&& tau::get(for_all).equals_F())) continue;
			asked.push_back(for_all);
		}
	}
	return r.with_value(std::move(asked));
}

// The bodies of the always statements conjoined at the top of @p alt.
template <NodeType node>
static trefs always_bodies_of(tref alt) {
	using tau = tree<node>;
	trefs cs, bodies;
	::idni::tau_lang::gather_top_conjuncts<node>(alt, cs);
	for (tref c : cs)
		if (tau::get(c).child_is(tau::wff_always))
			bodies.push_back(tau::trim2(c));
	return bodies;
}

// The names of the outputs @p fm reads.
template <NodeType node>
static std::set<std::string> output_names_of(tref fm) {
	using tau = tree<node>;
	std::set<std::string> names;
	for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>))
		if (tau::get(v).is_output_variable())
			names.insert(get_var_name<node>(v));
	return names;
}

// The rules of @p alt, an alternative of a specification or an update, as they
// are written (pwr_written_rules). With @p one_of_several they are asked only
// where the conjuncts beside the always statements hold, which tell the
// alternatives apart: `o6[0] = 1 && always B` beside `o6[0] = 0 && always C`. An
// alternative these refute gives none.
template <NodeType node>
static pwr_written_rules rules_as_written(tref alt, bool one_of_several,
	bool update)
{
	using tau = tree<node>;
	pwr_written_rules w;
	w.outputs = output_names_of<node>(alt);
	w.update = update;
	w.one_of_several = one_of_several;
	auto temporal = [](tref n) { return tau::get(n).find_top(
		is_child_temporal_quantifier<node>) != nullptr; };
	trefs cs, rules, beside;
	::idni::tau_lang::gather_top_conjuncts<node>(alt, cs);
	for (tref c : cs)
		if (tau::get(c).child_is(tau::wff_always)) {
			for (tref rule : get_cnf_wff_clauses<node>(tau::trim2(c)))
				if (!temporal(rule)
					&& !mentions_ltl_state_var<node>(rule)
					&& !tau::get(rule).find_top(is_uconst<node>))
						rules.push_back(rule);
				else w.others.merge(output_names_of<node>(rule));
		} else if (tau::get(c).equals_F()) return w;
		else if (!temporal(c)) beside.push_back(c);
		else if (!tau::get(c).child_is(tau::wff_sometimes)
			|| temporal(tau::trim2(c)))
				w.others.merge(output_names_of<node>(c));
	for (tref rule : rules) {
		if (one_of_several && !beside.empty())
			rule = tau::build_wff_and(build_wff_and<node>(beside), rule);
		w.rules.push_back(tau::geth(rule));
	}
	return w;
}

/** @internal @copydoc interpreter::far_of_ @endinternal */
template <NodeType node>
const typename interpreter<node>::far_entry* interpreter<node>::far_of_(
	const htrefs& part, const far_registry& reg) const
{
	if (part.size() != 1) return nullptr;
	auto it = reg.find(part[0]->get());
	return it == reg.end() ? nullptr : it->second.get();
}

template <NodeType node>
const typename interpreter<node>::far_entry* interpreter<node>::far_of_(
	const htrefs& part) const
{
	return far_of_(part, far_runs_);
}

/** @internal @copydoc interpreter::far_injected_ @endinternal */
template <NodeType node>
bool interpreter<node>::far_injected_() const {
	return continuation_run_inject_giveup >= 0 && !far_runs_.empty()
		&& time_point == continuation_run_inject_giveup;
}

/** @internal @copydoc interpreter::far_surrogate_ @endinternal */
template <NodeType node>
tref interpreter<node>::far_surrogate_(const far_entry& f, int_t t) const {
	tref z = f.run->surrogate(t);
	if (!z) return nullptr;
	++continuation_run_served;
	return rename_flag_streams<node>(z, f.renames);
}

// The least k of the reads `x[t-k]` of @p f when each of them reads a step
// before its own, k > 0, with no fixed position, weak read or time
// constraint. 0 for any other @p f.
template <NodeType node>
static int_t past_lookback(tref f) {
	using tau = tree<node>;
	const auto& t = tau::get(f);
	if (t.find_top(is<node, tau::constraint>)) return 0;
	int_t k = 0;
	for (tref v : t.select_top(is_child<node, tau::io_var>)) {
		if (is_io_initial<node>(v) || !is_io_shift<node>(v)
			|| is_weak_read<node>(v)) return 0;
		const int_t s = get_io_shift<node>(v);
		if (s <= 0) return 0;
		k = k == 0 ? s : std::min(k, s);
	}
	return k;
}

// @p f read @p k steps later: each read `x[t-j]` of it becomes `x[t-(j-k)]`.
// Every read of @p f looks back k steps at least (past_lookback).
template <NodeType node>
tref read_later(tref f, int_t k) {
	using tau = tree<node>;
	if (k <= 0) return f;
	subtree_map<node, tref> changes;
	for (tref v : tau::get(f).select_top(is_child<node, tau::io_var>)) {
		const size_t s = static_cast<size_t>(get_io_shift<node>(v) - k);
		const size_t type = tau::get(v).get_ba_type();
		tref name = get_var_name_node<node>(v);
		changes[v] = tau::trim(tau::get(v).is_input_variable()
			? (s == 0 ? build_in_var_at_t<node>(name, type)
				: build_in_var_at_t_minus<node>(name, s, type))
			: (s == 0 ? build_out_var_at_t<node>(name, type)
				: build_out_var_at_t_minus<node>(name, s, type)));
	}
	return rewriter::replace<node>(f, changes);
}

// The always body @p body of an alternative a step plays by it
// (compute_part_continuations), each of its conjuncts (those conjoined at
// its top; a disjunction is one) that reads only steps before its own read
// at the last step it reads: `o1[t-2] = i3[t-2]` as `o1[t] = i3[t]`. The
// executable form of an alternative asks such a clause at the step it reads,
// as the step after it depends on it; the body, which has no such form, would
// ask it only two steps after the values it reads were played, and never tie
// o1 to i3. Kept as it is when no conjunct changes. Only the conjuncts at the
// top are read later: the disjuncts of one may read different steps of one
// clause (`o1[t-1] = 0 || o1[t-2] = 0` is read as `o1[t] = 0 || o1[t-1] = 0`).
template <NodeType node>
static tref at_last_steps_read(tref body) {
	using tau = tree<node>;
	const auto& t = tau::get(body);
	if (t.child_is(tau::wff_and)) {
		tref a = at_last_steps_read<node>(t[0].first());
		tref b = at_last_steps_read<node>(t[0].second());
		if (a == t[0].first() && b == t[0].second()) return body;
		return tau::build_wff_and(a, b);
	}
	return read_later<node>(body, past_lookback<node>(body));
}

// @p fm, a grounded formula, with every stream it reads at step @p from or
// later bound: the inputs for every value, the outputs for some, each choice
// after the values of the steps before it.
template <NodeType node>
static tref bind_steps_from(tref fm, const int_t from) {
	using tau = tree<node>;
	auto io_vars = tau::get(fm).select_top(is_child<node, tau::io_var>);
	std::sort(io_vars.begin(), io_vars.end(), constant_io_comp<node>);
	// All io_vars in fm have to refer to constant time positions
	assert(std::all_of(io_vars.begin(), io_vars.end(),
		[](const auto& el) { return is_io_initial<node>(el); }));
	for (; !io_vars.empty(); io_vars.pop_back()) {
		tref v = io_vars.back();
		if (get_io_time_point<node>(v) < from) continue;
		fm = io_var_direction<node>(tau::get(v).child(0)) == 1
			? build_wff_all<node>(v, fm, false)
			: build_wff_ex<node>(v, fm, false);
	}
	return fm;
}

/** @internal @copydoc interpreter::revised_step_ @endinternal */
template <NodeType node>
result<tref> interpreter<node>::revised_step_(const htrefs& alts,
	const htrefs& ctns, const std::unordered_map<tref, tref>& by_body,
	size_t j, int_t t, int_t ut, int_t start,
	const assignment<node>& values) const
{
	result<tref> r;
	// An alternative played by its executable form: the form at step ut,
	// from which the part goes on for ever, and the clauses of the
	// steps before ut.
	auto by_form = [&](size_t k, bool rules) -> result<tref> {
		result<tref> r;
		tref ctn = ctns[k]->get();
		TAU_TRY(tref form, tau_lang::update_to_time_point<node>(ctn, ut));
		trefs asked{ form };
		// The state the form carries from step to step goes on at step
		// t: left free, the flag of a time constraint could switch the
		// clause it guards off for good.
		if (rules) {
			TAU_TRY(tref state, state_rules_at<node>(ctn, t, start,
				values));
			if (state) asked.push_back(state);
		}
		if (k < alts.size())
			for (tref body : always_bodies_of<node>(alts[k]->get())) {
				// where a condition does not hold, the alternatives after
				// this one play
				TAU_TRY(trefs cs, first_steps_of_body<node>(body, t,
					ut, start, values, false,
					rules && k + 1 < ctns.size()));
				asked.insert(asked.end(), cs.begin(), cs.end());
			}
		return r.with_value(asked.size() == 1 ? asked.front()
			: tau::build_wff_and(asked));
	};
	tref ctn = ctns[j]->get();
	auto played = by_body.find(ctn);
	if (played == by_body.end()) return by_form(j, true);
	// An alternative played by its always body holds for some inputs only
	// (compute_part_continuations). A step plays it where it has a solution
	// at the step, as every later step does, with the alternatives after it
	// that answer every input.
	tref body = played->second ? tau::get(ctn)[0].first() : ctn;
	// A clause that reads played steps alone is a condition here: the
	// alternative as written plays where it held, `o1[t-1] = 1` where o1 was 1,
	// and not where the run has no value to tell.
	{
		trefs cs;
		::idni::tau_lang::gather_top_conjuncts<node>(body, cs);
		for (tref c : cs) {
			// as in first_steps_of_body
			if (tau::get(c).find_top(is_uconst<node>)
				|| goal_body_nests_temporal<node>(c)) continue;
			// what its time constraints leave out there needs no value
			const tref here = asked_at_step<node>(c, t);
			if (tau::get(here).equals_T()) continue;
			TAU_TRY(tref at_t, tau_lang::update_to_time_point<node>(
				decide_reads_before_zero<node>(here, t), t));
			const trefs reads = tau::get(at_t).select_top(
				is_child<node, tau::io_var>);
			if (reads.empty() || std::ranges::any_of(reads, [&](tref v) {
				return get_io_time_point<node>(v) >= t; })) continue;
			if (std::ranges::any_of(reads, [&](tref v) {
				return !values.contains(tau::get(tau::bf, v)); }))
			{
				tref held = for_every_missing_value<node>(at_t, t,
					values);
				if (!held || !tau::get(held).equals_T())
					return r.with_value(tau::_F());
			}
		}
	}
	TAU_TRY(trefs asked, first_steps_of_body<node>(body, t, t + 1, t,
		values, true));
	tref fm = asked.empty() ? tau::_T() : asked.size() == 1
		? asked.front() : tau::build_wff_and(asked);
	if (played->second) {
		trefs after;
		for (size_t k = j + 1; k < ctns.size(); ++k) {
			if (by_body.contains(ctns[k]->get())) continue;
			TAU_TRY(tref later, by_form(k, false));
			after.push_back(later);
		}
		if (after.empty()) {
			TAU_TRY(tref later, tau_lang::update_to_time_point<node>(
				played->second, ut));
			after.push_back(later);
		}
		fm = tau::build_wff_and(fm, tau::build_wff_or(after));
	}
	return r.with_value(fm);
}

/** @internal @copydoc interpreter::stream_names_ @endinternal */
template <NodeType node>
std::set<std::string> interpreter<node>::stream_names_() const {
	std::set<std::string> names;
	for (const auto& [v, _] : inputs) names.insert(get_var_name<node>(v));
	for (const auto& [v, _] : outputs) names.insert(get_var_name<node>(v));
	return names;
}

/** @internal @copydoc interpreter::missing_in_update_at @endinternal */
template <NodeType node>
step_missing interpreter<node>::missing_in_update_at(int_t start,
	bool dropped) const
{
	using tau = tree<node>;
	// the oldest step the run keeps when it takes the update (record_history)
	int_t oldest = history_.kept_from();
	if (const size_t keep = history_.given ? 0 : revision_history_steps;
		keep && start > 0 && (size_t)start > keep)
			oldest = std::max(oldest, start - (int_t)keep);
	if (!dropped) oldest = 0;
	return { [this, start, oldest, had = stream_names_()](tref v, int_t j) {
		const std::string& name = get_var_name<node>(v);
		const int_t at = is_io_initial<node>(v)
			? start + get_io_time_point<node>(v)
			: start + j - get_io_var_shift<node>(v);
		if (at >= start || is_reserved_stream_name(name)) return false;
		if (at < 0) return true;
		if (!update_lookback_reads_run && !is_io_initial<node>(v))
			return true;
		// Before the step an update brought the stream at there is a value
		// only where the run had it earlier and an update in between took it
		// away: the history has that one. (Memory can hold a 0 for it that
		// no step played, update().)
		const auto since = stream_since_.find(name);
		const bool before = since != stream_since_.end()
			&& at < since->second;
		// (a fixed step the run dropped is refused by its number,
		// prepare_update_at_time_point)
		if (!before && had.contains(name)
			&& (at >= oldest || is_io_initial<node>(v))) return false;
		// a stream the run had before, or a step it no longer keeps: a value
		// it has all the same, as one the running specification looks back to
		size_t tid = tau::get(v).get_ba_type();
		if (!tid) tid = ctx.type_of(v);
		for (const bool input : { true, false })
			if ((!before && memory.contains(input
					? build_in_var_at_n<node>(name, at, tid)
					: build_out_var_at_n<node>(name, at, tid)))
				|| history_.value(name, tid, input, at)) return false;
		return true;
	}, start };
}

/** @internal @copydoc interpreter::refuse_missing_read_ @endinternal */
template <NodeType node>
void interpreter<node>::refuse_missing_read_(report& to,
	const decided_reads& reads)
{
	last_update.reason = update_refusal::history;
	const std::string shown = truncate_for_message(TAU_TO_STR(reads.read));
	if (!reads.dropped) {
		to.warning("the update reads a step that does not exist, one "
			"before step 0 or one before the run had the stream, and "
			"can depend on it there. Guard the read, as in "
			"[t > 0] -> ..., where t = 0 is the first step of the "
			"update, or star it, as in x[t-1*], which makes its "
			"comparison true there; no update was performed",
			{{label::value, shown}});
		return;
	}
	// the first step of the update from which the read falls on steps the run
	// keeps
	const int_t back = get_io_var_shift<node>(reads.read),
		oldest = oldest_kept_step(), from = oldest + back - time_point;
	to.warning("the update reads step " + std::to_string(time_point
		+ reads.step - back) + ", before step " + std::to_string(oldest)
		+ ", the oldest the run keeps (stream "
		+ get_var_name<node>(reads.read) + ", revision-history-steps "
		+ std::to_string(revision_history_steps) + "), and can depend on it: "
		"keep more steps from the start of the run, or guard the read, as in "
		"[t > " + std::to_string(from - 1) + "] -> ..., where t = 0 is the "
		"first step of the update; no update was performed",
		{{label::value, shown}});
}

/** @internal @copydoc interpreter::decide_missing_reads_ @endinternal */
template <NodeType node>
typename interpreter<node>::decided_reads
	interpreter<node>::decide_missing_reads_(tref update,
		const bool dropped) const
{
	using tau = tree<node>;
	// a step older than the ones the run keeps, whether or not its history
	// still holds it (prepare_update_at_time_point), which the memory does
	// not keep for the running specification either
	auto is_dropped = [&, oldest = oldest_kept_step()](tref v, int_t j) {
		if (!dropped || is_io_initial<node>(v)) return false;
		const int_t at = time_point + j - get_io_var_shift<node>(v);
		const std::string& name = get_var_name<node>(v);
		if (at < 0 || at >= oldest || is_reserved_stream_name(name))
			return false;
		size_t tid = tau::get(v).get_ba_type();
		if (!tid) tid = ctx.type_of(v);
		const bool input = tau::get(v).is_input_variable();
		return !memory.contains(input
			? build_in_var_at_n<node>(name, at, tid)
			: build_out_var_at_n<node>(name, at, tid));
	};
	const step_missing missing([&is_dropped,
		none = missing_in_update_at(time_point, dropped)](tref v, int_t j)
	{ return none(v, j) || is_dropped(v, j); }, time_point);
	auto temporal = [](tref n) {
		const auto& x = tau::get(n);
		return is_child_temporal_quantifier<node>(n)
			|| (x.has_child() && sat_needs_ltl_pipeline(x[0].value.nt));
	};
	// whether the comparison @p a reads a step that does not exist, or one
	// the run no longer keeps, at step @p j of the update; no part of the update depends on it there (below),
	// and it is written as false
	auto false_at = [&](tref a, const int_t j) {
		return std::ranges::any_of(
			tau::get(a).select_top(is_child<node, tau::io_var>),
			[&](tref v) { return !is_io_initial<node>(v)
				&& missing(v, j); });
	};
	auto lookback = [](tref a) {
		int_t k = 0;
		for (tref v : tau::get(a).select_top(is_child<node, tau::io_var>))
			if (!is_io_initial<node>(v))
				k = std::max(k, get_io_var_shift<node>(v));
		return k;
	};
	// `[t != j]` for each step j of @p steps, `[t > n]` where they are the
	// steps up to n but for the steps of @p open
	auto outside = [](const std::string& t, const std::set<int_t>& steps,
		const std::set<int_t>& open)
	{
		auto constraint = [&](auto op, int_t n) {
			return tau::get(tau::wff, tau::get(tau::constraint,
				tau::get(op, { tau::get(tau::ctnvar, t),
					tau::get_num(static_cast<size_t>(n)) })));
		};
		bool up_to = true;
		for (int_t j = 0; up_to && j < *steps.rbegin(); ++j)
			up_to = steps.contains(j) || open.contains(j);
		if (up_to) return constraint(tau::ctn_gt, *steps.rbegin());
		trefs each;
		for (int_t j : steps) each.push_back(constraint(tau::ctn_neq, j));
		return each.size() == 1 ? each.front() : tau::build_wff_and(each);
	};
	// The comparison @p a, false at the steps false_at gives. @p body is the
	// statement body around it when it has no temporal operator, else null: a
	// step its time constraints leave out needs none.
	auto decided = [&](tref a, tref body) -> tref {
		std::set<int_t> f, open;
		const bool constrained = body
			&& tau::get(body).find_top(is<node, tau::constraint>);
		for (int_t j = 0, k = lookback(a); j < k; ++j) {
			if (!false_at(a, j)) continue;
			if (constrained && !tau::get(decide_time_constraints<node>(
				body, j)).find_top([&](tref n) {
					return tau::subtree_equals(n, a); })) open.insert(j);
			else f.insert(j);
		}
		return f.empty() ? a : tau::build_wff_and(outside(
			relative_time_variable<node>(body ? body : a), f, open), a);
	};
	auto without_missing = [&](tref fm, tref body) {
		subtree_map<node, tref> m;
		for (tref a : tau::get(fm).select_top(is_atomic_fm<node>))
			if (lookback(a))
				if (tref d = decided(a, body); d != a) m.emplace(a, d);
		return m.empty() ? fm : rewriter::replace<node>(fm, m);
	};
	// A part without temporal operators that such a comparison decides at a
	// step leaves the update without a meaning there. `G F B` and `F G B` do
	// not depend on B at finitely many steps.
	auto tail_only = [](tref n) {
		for (const auto [outer, inner] : {
			std::pair{ tau::wff_always, tau::wff_sometimes },
			std::pair{ tau::wff_sometimes, tau::wff_always } })
		{
			if (!is_child<node>(n, outer)) continue;
			tref in = zero_op<node>(tau::get(n)[0].first());
			if (in && tau::get(in).is(inner)
				&& !zero_has_temporal<node>(tau::get(in).first()))
					return true;
		}
		return false;
	};
	// Each part counts at the steps the update can ask it at: a time
	// constraint around a temporal operator leaves steps out for the parts
	// below it too (early_time_detail::walk).
	{
		using early_time_detail::step_set;
		decided_reads open;
		auto part = [&](tref n, const step_set& asked) {
			if (open.read || tail_only(n)) return false;
			if (zero_has_temporal<node>(n)) return true;
			for (int_t j = 0, k = zero_lookback<node>(n); j < k; ++j) {
				if (!early_time_detail::has_step(asked,
					static_cast<size_t>(j))) continue;
				if (const auto x = zero_at<node>(n, j, false, true,
					&missing); x.kind == zero_value::open_v)
				{
					open.read = x.read;
					open.step = static_cast<int_t>(x.step);
					open.dropped = is_dropped(x.read, open.step);
					break;
				}
			}
			return false;
		};
		auto read = [](tref, size_t) {};
		early_time_detail::walk<node>(update, step_set::all(), false, read,
			part, true);
		if (open.read) return open;
	}
	// An always statement of the update that its time constraints make false
	// at a step before its lookback, as `always ([t >= 2] && o[t-2] = 1)` at
	// step 0, has no program: the update is F. The revision reads such a
	// statement from its lookback on where the run has no value of the step.
	trefs statements;
	::idni::tau_lang::gather_top_conjuncts<node>(update, statements);
	for (tref st : statements) {
		if (!is_child<node>(st, tau::wff_always)) continue;
		tref body = tau::get(st)[0].first();
		if (zero_has_temporal<node>(body)) continue;
		for (int_t j = 0, k = zero_lookback<node>(body); j < k; ++j)
			if (zero_at<node>(body, j, false, true, &missing).kind
				== zero_value::f_v) return { .update = tau::_F() };
	}
	subtree_map<node, tref> m;
	for (tref st : tau::get(update).select_top([&](tref n) {
		return is_atomic_fm<node>(n) || ((is_child<node>(n, tau::wff_always)
				|| is_child<node>(n, tau::wff_sometimes))
			&& !tau::get(tau::get(n)[0].first()).find_top(temporal)); }))
	{
		tref out = st;
		if (is_atomic_fm<node>(st)) out = without_missing(st, nullptr);
		else {
			tref body = tau::get(st)[0].first();
			if (tref b = without_missing(body, body); b != body)
				out = is_child<node>(st, tau::wff_always)
					? tau::build_wff_always(b)
					: tau::build_wff_sometimes(b);
		}
		if (out != st) m.emplace(st, out);
	}
	return { .update = m.empty() ? update
		: rewriter::replace<node>(update, m) };
}

/** @internal @copydoc interpreter::values_before_ @endinternal */
template <NodeType node>
result<assignment<node>> interpreter<node>::values_before_(
	const htrefs& alts, int_t ut) const
{
	result<assignment<node>> r;
	assignment<node> values;
	for (const htref& alt : alts)
		for (tref body : always_bodies_of<node>(alt->get()))
			for (int_t u = time_point; u < ut; ++u) {
				TAU_TRY(tref at_u, tau_lang::update_to_time_point<node>(
					body, u));
				for (tref v : tau::get(at_u).select_top(
					is_child<node, tau::io_var>))
				{
					const int_t at = get_io_time_point<node>(v);
					if (at < 0 || at >= time_point) continue;
					tref key = tau::get(tau::bf, v);
					if (memory.contains(key) || values.contains(key))
						continue;
					if (tref kept = history_.value(get_var_name<node>(v),
						tau::get(v).get_ba_type(),
						tau::get(v).is_input_variable(), at); kept)
							values.emplace(key, kept);
				}
			}
	return r.with_value(std::move(values));
}

/** @internal @copydoc interpreter::plays_from_here_ @endinternal */
template <NodeType node>
result<bool> interpreter<node>::plays_from_here_(const htrefs& alts,
	const htrefs& ctns, const std::unordered_map<tref, tref>& by_body,
	tref update, int_t ut, const assignment<node>& values) const
{
	result<bool> r;
	if (ut <= time_point || std::ranges::all_of(ctns, [&](const htref& c) {
			return by_body.contains(c->get()); }))
		return r.with_value(true);
	assignment<node> played = memory;
	for (const auto& [k, v] : values) played.emplace(k, v);
	// the update holds at each of its steps, one that reads played steps
	// alone included
	trefs of_update;
	for (tref body : always_bodies_of<node>(update)) {
		TAU_TRY(trefs cs, first_steps_of_body<node>(body, time_point, ut,
			time_point, played, true));
		of_update.insert(of_update.end(), cs.begin(), cs.end());
	}
	for (size_t j = 0; j < ctns.size(); ++j) {
		if (by_body.contains(ctns[j]->get())) continue;
		TAU_TRY(tref asked, revised_step_(alts, ctns, by_body, j,
			time_point, ut, time_point, played));
		if (!of_update.empty()) asked = tau::build_wff_and(asked,
			tau::build_wff_and(of_update));
		asked = rewriter::replace<node>(asked, played);
		TAU_TRY(tref decided, normalize_non_temp<node>(
			bind_steps_from<node>(asked, time_point)));
		LOG_DEBUG << "The alternative played from step " << time_point
			<< " on, reading the values the run played, is "
			<< LOG_FM(decided);
		if (tau::get(decided).equals_T()) return r.with_value(true);
		if (!tau::get(decided).equals_F())
			return r.with_error(code::solver_error,
				"whether the revised specification has a program from "
				"the values the run played could not be decided",
				{{label::value, truncate_for_message(
					TAU_TO_STR(decided))}});
	}
	return r.with_value(false);
}

/** @internal @copydoc interpreter::alternative_plays_ @endinternal */
template <NodeType node>
result<bool> interpreter<node>::alternative_plays_(tref alt, tref update,
	int_t aw_warm_up, htrefs* continuations) const
{
	result<bool> r;
	if (tau::get(alt).equals_F()) return r.with_value(false);
	const std::string text = hidden_free_text<node>(alt);
	auto gives_way = [&](report&& why) {
		append_rejected_candidate(r, "the running rule does not hold with the "
			"update at every step", text, std::move(why));
		return r.with_value(false);
	};
	htrefs alts{ tau::geth(alt) }, ctns;
	auto chosen = constants_;
	std::vector<std::optional<std::pair<tref, tref>>> by_body;
	// the fixpoint lines a revision prints are those of the alternatives it
	// returns
	fixpoint_trace_scope quiet(false);
	auto built = compute_part_continuations(alts, ctns, time_point, &chosen,
		aw_warm_up, &by_body);
	if (!built.has_value()) {
		if (report_refutes(built.report()))
			return gives_way(std::move(built).report());
		r.append(std::move(built).report());
		demote_errors_with_code(r.report(), code::unsat);
		if (r.has_error()) return r;
		return r.with_error(code::internal_error, "the check whether the "
			"running rule goes on with the update failed without an error of "
			"its own");
	}
	// played by its body, it holds for some inputs only
	if (std::ranges::any_of(by_body,
		[](const auto& b) { return b.has_value(); }))
			return gives_way(std::move(built).report());
	// the flags of the form are none of those the run holds values of
	std::vector<htrefs> parts = ubt_ctn;
	parts.push_back(std::move(ctns));
	keep_flags_apart<node>(parts, parts.size() - 1);
	const htrefs& form = parts.back();
	// The run asks the rules themselves at the first steps, as many as the
	// deepest of them reads back, also where the update and the executable
	// form read less.
	const int_t ut = whole_from_of(form, std::max(aw_warm_up,
		always_lookback_of_clause<node>(alt)));
	TAU_TRY(assignment<node> values, values_before_(alts, ut));
	auto plays = plays_from_here_(alts, form, {}, update, ut, values);
	if (plays.has_value() && !plays.value())
		return gives_way(std::move(plays).report());
	r.merge(std::move(built));
	TAU_TRY(bool kept, std::move(plays));
	LOG_DEBUG << "A program from the values the run played keeps the running "
		"rule at every step the update names: " << text;
	if (!kept || !continuations) return r.with_value(kept);
	// Played alone, with no alternative after it, @p alt also has to hold where
	// it reads played steps only: `o1[t] = o2[t-1]` beside `o1[t] = 1` asks for
	// a 1 that o2 played.
	tref whole = alts.empty() ? alt : alts.front()->get();
	TAU_TRY(const bool alone,
		plays_from_here_(alts, form, {}, whole, ut, values));
	if (alone) *continuations = form;
	return r.with_value(true);
}

/** @internal @copydoc interpreter::part_at_ @endinternal */
template <NodeType node>
result<trefs> interpreter<node>::part_at_(size_t part_idx, int_t t,
	int_t ut, std::optional<report>& cut, bool* demote)
{
	result<trefs> r;
	const htrefs& part = ubt_ctn[part_idx];
	// The step the part was built from, and the first step its executable
	// form is asked at: a part a revision kept is asked as it would be
	// without the revision.
	const int_t start = part_goal_start(part_idx);
	const part_steps steps = part_steps_of(part_idx);
	// Rules are asked at the step itself: each has an answer after every
	// past, so no later step is looked at.
	if (const auto* of = rules_of_(part)) {
		TAU_TRY(tref at_t, rules_at_step_(*of, t, nullptr));
		return r.with_value(trefs{ at_t });
	}
	if (const auto* of = choices_of_(part)) {
		TAU_TRY(tref at_t, choices_at_step_(*of, t, nullptr));
		return r.with_value(trefs{ at_t });
	}
	const bool registered = far_of_(part) != nullptr;
	if (!registered) ut = std::min(ut, std::max(t, steps.whole_from));
	// the first steps of a part a safety revision built
	const bool first_steps = !registered && steps.revised && ut > t;
	// A registered part is asked on its window-sized formula: the same
	// solutions as its executable under the values the run played. What
	// gives up there is the formula's, not the specification's: the
	// caller takes the step-by-step executable back and asks again.
	const far_entry* far_off = demote ? far_of_(part) : nullptr;
	auto give_up = [&]() {
		*demote = true;
		return r.with_value(trefs{});
	};
	trefs part_alts;
	part_alts.reserve(part.size());
	for (const auto& h : part) {
		tref basis = h->get();
		// An exhausted outer time budget bypasses the attempt. Do
		// not ask a continuation without the prefix its walk supplies.
		if (!demote) {
			if (const auto* f = far_of_(part); f && f->run->last_instance)
				basis = tau::build_wff_and(basis, rename_flag_streams<node>(
					f->run->omitted_prefix(), f->renames));
		}
		// a question the step-by-step executable never leads to: what
		// it notes is the attempt's only (far_attempt_)
		std::optional<far_only_notes> aside;
		if (far_off) aside.emplace(far_only_notes_);
		if (far_off) {
			basis = far_injected_() ? nullptr : far_surrogate_(*far_off, t);
			if (!basis) return give_up();
		}
		tref step_ubt_ctn = nullptr;
		if (first_steps) {
			static const htrefs none;
			TAU_TRY(step_ubt_ctn, revised_step_(
				part_idx < original_spec.size()
					&& original_spec[part_idx].first.size()
						== part.size()
					? original_spec[part_idx].first : none,
				part, body_played_, static_cast<size_t>(
					&h - part.data()), t, ut, start, memory));
			LOG_DEBUG << "Step " << t << " of a part a revision built from "
				"step " << start << ": its clauses at each step from it "
				"on, reading the values the run played, and its "
				"continuation at step " << ut << ": "
				<< LOG_FM(step_ubt_ctn);
		} else {
			auto grounded = update_to_time_point(basis, ut);
			if (far_off && !grounded.has_value()) return give_up();
			TAU_TRY(step_ubt_ctn, std::move(grounded));
			// a time constraint held as written that reads differently
			// at t than at ut: the step t of the continuation is asked
			// as well
			auto own = written_clock_step<node>(basis, t, ut, start,
				memory);
			if (far_off && !own.has_value()) return give_up();
			TAU_TRY(tref own_step, std::move(own));
			if (own_step) step_ubt_ctn = tau::build_wff_and(
				step_ubt_ctn, own_step);
		}
		step_ubt_ctn = bind_steps_from<node>(step_ubt_ctn, t + 1);

		// Eliminate added quantifiers (a failure is the normalizer's,
		// e.g. a bv-widening cap violation, already logged by the pass).
		auto normalized = normalize_non_temp<node>(step_ubt_ctn);
		if (far_off && (!normalized.has_value() || tau::get(normalized.value())
			.find_top(is_quantifier<node>))) return give_up();
		if (!normalized.has_value()) {
			LOG_DEBUG << "Alternative failed to normalize: "
				<< LOG_FM(step_ubt_ctn);
			report failed = std::move(normalized).report();
			demote_errors_with_code(failed, code::unsat);
			failed.error(last_error_code(failed)
					.value_or(code::solver_error),
				"a continuation alternative of the warm-up step could "
				"not be normalized",
				{{label::value, truncate_for_message(
					TAU_TO_STR(step_ubt_ctn))}});
			if (part_alts.empty()) {
				r.append(std::move(failed));
				return r;
			}
			cut = std::move(failed);
			break;
		}
		tref normed = normalized.value();
		r.merge(std::move(normalized));
		part_alts.push_back(normed);
	}
	return r.with_value(std::move(part_alts));
}

/** @internal @copydoc interpreter::get_ubt_ctn_at @endinternal */
template <NodeType node>
result<std::vector<trefs>> interpreter<node>::get_ubt_ctn_at(int_t t,
	bool* demote)
{
	result<std::vector<trefs>> r;
	LOG_TRACE << "get_ubt_ctn_at/t: " << t;

	const int_t ut = t < formula_time_point
					? formula_time_point : t;
	std::vector<trefs> upd_ubt_ctn;
	if (t >= std::max(highest_initial_pos, formula_time_point)) {
		for (const htrefs& part : ubt_ctn) {
			trefs part_alts;
			part_alts.reserve(part.size());
			for (const auto& h : part) {
				TAU_TRY(tref alt,
					update_to_time_point(h->get(), ut));
				part_alts.push_back(alt);
			}
			upd_ubt_ctn.push_back(std::move(part_alts));
		}
		LOG_TRACE << "get_ubt_ctn_at/upd_ubt_ctn: " << LOG_VAL(upd_ubt_ctn);
		step_spec_cut_.clear();
		return r.with_assert_check_value(std::move(upd_ubt_ctn));
	}
	LOG_DEBUG << "Warm-up step " << t << ": the continuation is shifted to "
		<< ut << ", io vars after " << t << " are quantified away "
		"(inputs universally, outputs existentially)";
	// An alternative whose quantifiers do not eliminate is undecided at
	// this step: dropping it would play a later alternative in its place,
	// and a part with none left is no refutation. The alternatives before
	// it are kept, and it and the weaker ones after it are cut off: a step
	// executes a kept one that solves, and when none does, the cut report
	// (step_spec_cut_) is its failure. When it is the first alternative of
	// its part, the step fails with it here (part_at_).
	// An alternative whose step t reads a value the run did not keep
	// (written_clock_step) is asked at ut alone, as a continuation with no
	// time constraint that changes between t and ut is: a step never plays
	// a weaker alternative in place of one it cannot decide.
	std::vector<std::optional<report>> cut(ubt_ctn.size());
	// Adjust ubt_ctn to time_point by eliminating inputs and outputs
	// which are greater than current time_point in a time-compatible fashion
	for (size_t part_idx = 0; part_idx < ubt_ctn.size(); ++part_idx) {
		TAU_TRY(trefs part_alts, part_at_(part_idx, t, ut, cut[part_idx],
			demote));
		if (demote && *demote) return r.with_value(std::vector<trefs>{});
		upd_ubt_ctn.push_back(std::move(part_alts));
	}
	LOG_TRACE << "get_ubt_ctn_at/upd_ubt_ctn: " << LOG_VAL(upd_ubt_ctn);
	step_spec_cut_ = std::move(cut);
	return r.with_assert_check_value(std::move(upd_ubt_ctn));
}

template <NodeType node>
void interpreter<node>::expand_far_parts_(std::vector<htrefs>& parts,
	const far_registry& which) const
{
	for (auto& part : parts) {
		const far_entry* f = far_of_(part, which);
		if (!f || !f->run->last_instance) continue;
		tref prefix = rename_flag_streams<node>(
			f->run->omitted_prefix(), f->renames);
		part.front() = tau::geth(tau::build_wff_and(
			part.front()->get(), prefix));
	}
}

/** @internal @copydoc interpreter::demote_far_parts_ @endinternal */
template <NodeType node>
result<void> interpreter<node>::demote_far_parts_(std::vector<htrefs>& parts,
	const far_registry& which, bool commit)
{
	result<void> r;
	if (!commit && demote_failure_) {
		r.append(report(*demote_failure_));
		return r;
	}
	if (which.empty()) return r.with_value();
	// At an update commit the step-by-step path builds nothing: what the
	// builds note and the bitvector time they run out of are dropped, and
	// a build that fails or runs out of time leaves every part as it is
	// (an executable equivalent to the one the build would give).
	std::optional<far_attempt_budget> commit_budget;
	if (commit) commit_budget.emplace();
	auto drop_commit_builds = [&]() {
		const bool out = commit_budget->ran_out();
		commit_budget->drop_budget();
		commit_budget->drop_pending();
		// what the builds cached may hold a missing answer
		if (out) tree<node>::clear_caches();
		return out;
	};
	// Every registered part at once, by its tree: an update may have moved
	// it to another index since it was registered.
	std::vector<std::pair<size_t, tref>> staged;
	{
		// the build of a part prints no fixpoint line mid-run
		fixpoint_trace_scope quiet(false);
		for (size_t i = 0; i < parts.size(); ++i) {
			const far_entry* f = far_of_(parts[i], which);
			if (!f) continue;
			if (f->options != verdict_budget_fingerprint<node>())
				LOG_DEBUG << "A far part is built step by step under "
					"options changed since its first build";
			tref clause = f->clause->get();
			result<tref> built;
			if (continuation_run_inject_demote_fail) {
				result<tref> injected;
				built = std::move(injected.with_error(code::solver_error,
					"the step-by-step build of the part was made to "
					"fail (test hook)"));
			} else built = get_executable_spec(clause, 0, nullptr, f->w);
			if (!built.has_value()) {
				if (commit) {
					drop_commit_builds();
					expand_far_parts_(parts, which);
					return r.with_value();
				}
				far_timed_out_ = !time_budget_exhausted().empty();
				report failed;
				failed.append(std::move(built).report());
				failed.error(last_error_code(failed)
						.value_or(code::solver_error),
					std::string(messages::far_run_rebuild_failed),
					{{label::name, truncate_for_message(
						TAU_TO_STR(clause))},
					 {label::value, std::to_string(time_point)}});
				demote_failure_ = failed;
				++continuation_run_demote_failed;
				r.append(std::move(failed));
				return r;
			}
			tref x = rename_flag_streams<node>(built.value(), f->renames);
			if (!commit) r.merge(std::move(built));
			staged.emplace_back(i, x);
		}
	}
	if (commit && drop_commit_builds()) {
		expand_far_parts_(parts, which);
		return r.with_value();
	}
	for (const auto& [i, x] : staged) parts[i] = htrefs{ tree<node>::geth(x) };
	++continuation_run_demoted;
	LOG_DEBUG << "Far parts built step by step: " << staged.size();
	if (commit) return r.with_value();
	far_runs_.clear();
	tp_rewrite_memo_.clear();
	if (final_system) {
		// the fold the switch made of these parts, from the memory it
		// read then
		for (const auto& [i, x] : staged)
			if (i < step_spec.size())
				step_spec[i] = { rewriter::replace<node>(x,
					far_fold_memory_) };
		far_fold_memory_.clear();
	} else if (step_spec_time_point_ == time_point
		&& step_spec.size() == parts.size())
	{
		// step_spec is current: only the parts taken back are asked again
		const int_t ut = time_point < formula_time_point
			? formula_time_point : time_point;
		if (step_spec_cut_.size() != parts.size())
			step_spec_cut_.resize(parts.size());
		for (const auto& [i, x] : staged) {
			std::optional<report> cut;
			auto alts = part_at_(i, time_point, ut, cut, nullptr);
			if (!alts.has_value()) {
				step_spec_time_point_ = -1;
				r.append(std::move(alts).report());
				return r;
			}
			step_spec[i] = alts.value();
			step_spec_cut_[i] = std::move(cut);
			r.merge(std::move(alts));
		}
	} else step_spec_time_point_ = -1;
	return r.with_value();
}

/** @internal @copydoc interpreter::far_attempt_ @endinternal */
template <NodeType node>
template <typename R, typename Body>
R interpreter<node>::far_attempt_(Body&& body) {
	if (far_runs_.empty()) return body(nullptr);
	if (demote_failure_) {
		R failed;
		failed.append(report(*demote_failure_));
		return failed;
	}
	// A bitvector time budget already run out: the step-by-step path runs
	// with it as it is, and the boundary of the unit of work reports it.
	// A shared deadline (tests): the step-by-step executables first.
	if (!time_budget_exhausted().empty()) return body(nullptr);
	if (shared_deadline()) {
		auto demoted = demote_far_parts_(ubt_ctn, far_runs_, false);
		if (!demoted.has_value()) {
			R failed;
			failed.append(std::move(demoted).report());
			return failed;
		}
		return body(nullptr);
	}
	bool demote = false, heads_timeout = false, budget_out = false;
	std::string timeout_message;
	report timeout_report, dropped;
	std::optional<R> kept;
	// The notes and the marks of an enclosing attempt wait while this one
	// runs, and are back when it ends, also when a limit unwinds it.
	struct outer_attempt {
		interpreter& self;
		report waiting_notes;
		bool waiting_head_error, waiting_attempting;
		bool back = false;
		void restore() {
			if (back) return;
			back = true;
			self.far_only_notes_ = std::move(waiting_notes);
			self.far_head_error_ = waiting_head_error;
			self.far_attempting_ = waiting_attempting;
		}
		~outer_attempt() { restore(); }
	} outer{ *this, std::exchange(far_only_notes_, report{}),
		std::exchange(far_head_error_, false),
		std::exchange(far_attempting_, true), false };
	const bool enclosing = outer.waiting_attempting;
	{
		far_attempt_budget fb;
		R attempt = body(&demote);
		report far_only = std::exchange(far_only_notes_, report{});
		const bool head_error = far_head_error_;
		outer.restore();
		// a kept attempt's notes of its window-sized questions: those of
		// the enclosing attempt when there is one, else pending
		auto keep_far_only = [&]() {
			if (enclosing) far_only_notes_.append(std::move(far_only));
			else note_pending_report(std::move(far_only));
		};
		const bool registered = !far_runs_.empty();
		// a failure of the step-by-step build a nested call took back:
		// its error and its time budget are the step-by-step path's
		if (registered && demote_failure_) {
			if (far_timed_out_ && fb.ran_out()) {
				timeout_message = take_time_budget_exhausted();
				timeout_report = take_time_budget_report();
				heads_timeout = true;
			}
			fb.keep_pending();
			keep_far_only();
			kept.emplace(std::move(attempt));
		} else if (registered && (demote || fb.ran_out()
			|| (!attempt.has_value() && !head_error
				&& !report_refutes(attempt.report()))))
		{
			// the notes of its window-sized questions go with it
			demote = true;
			budget_out = fb.ran_out();
			fb.drop_budget();
			fb.drop_pending();
			dropped = std::move(fb.dropped);
		} else {
			// no part left registered: a nested call took them back, and
			// what ran out since is the step-by-step path's; or an error
			// before any registered part was read, which is the
			// step-by-step path's as well
			if (fb.ran_out()) {
				timeout_message = take_time_budget_exhausted();
				timeout_report = take_time_budget_report();
				heads_timeout = true;
			}
			fb.keep_pending();
			keep_far_only();
			kept.emplace(std::move(attempt));
		}
	}
	if (heads_timeout) note_time_budget_exhausted(std::move(timeout_message),
		std::move(timeout_report));
	if (kept) return std::move(*kept);
	// what the attempt cached may hold a missing answer
	if (budget_out) tree<node>::clear_caches();
	auto demoted = demote_far_parts_(ubt_ctn, far_runs_, false);
	if (!demoted.has_value()) {
		R failed;
		failed.append(std::move(demoted).report());
		return failed;
	}
	const size_t pending_nodes = pending_report().nodes().size();
	R again = body(nullptr);
	if (again.has_value()) again.merge(std::move(demoted));
	restore_unrepeated(std::move(dropped), pending_nodes);
	return again;
}

/** @internal @copydoc interpreter::calculate_initial_spec @endinternal */
template <NodeType node>
result<bool> interpreter<node>::calculate_initial_spec() {
	// nothing to compute: no attempt
	if (final_system || step_spec_time_point_ == time_point) {
		result<bool> r;
		return r.with_assert_check_value(true);
	}
	// The step spec is solved inside the step's scopes (step_attempt_), and
	// it is built here from the run's memory, so it reads those values as
	// the step does: an input value whose block reads a constant
	// (`{ <:a> = 0 }`) put into a fixed-step instance (o1[2] = i1[1]) is
	// not split into the condition on the constant, which no value of the
	// step's own copy of the comparison could meet. step() and the api
	// reach this before any scope is open.
	run_values_scope run_values;
	run_update_scope run_update_reading;
	run_session_scope<node> session(ctx);
	whole_or_nothing computed(*this);
	return computed.keep_with(far_attempt_<result<bool>>(
		[this](bool* demote) {
			return calculate_initial_spec_attempt_(demote); }));
}

template <NodeType node>
result<bool> interpreter<node>::calculate_initial_spec_attempt_(
	bool* demote)
{
	result<bool> r;
	if (final_system) return r.with_assert_check_value(true);
	// Idempotent per time point: appear_within_lookback and step() both
	// call this for the same time_point, and it must not redo the
	// quantifier elimination in the initial segment twice.
	if (step_spec_time_point_ == time_point)
		return r.with_assert_check_value(true);

	// The bound is a non-negative step count; the max stays in int_t.
	const int_t initial_segment = std::max(highest_initial_pos, formula_time_point);
	// If time_point < initial_segment, recompute systems
	if (time_point < initial_segment) {
		auto got = get_ubt_ctn_at(time_point, demote);
		if (demote && *demote) return r.with_error(code::solver_error,
			"a far part gave up on its window-sized step formula");
		TAU_TRY(step_spec, std::move(got));
		step_spec_time_point_ = time_point;
		LOG_DEBUG << "Step " << time_point << " is before the end of the "
			"initial segment " << initial_segment << ", step spec: "
			<< LOG_VAL(step_spec);
	} else if (time_point == initial_segment) {
		// The continuation is used verbatim from here on. Its constant
		// time positions (the initial conditions and the run prefix that
		// bridges them to the relative body) are already fixed by memory,
		// so fold them now: every later step then enumerates the paths of
		// the relative body only (GitHub #115).
		// The registered parts' history up to their last fixed position,
		// as memory holds it now: a part taken back later is folded from
		// it, as here (demote_far_parts_).
		far_fold_memory_.clear();
		if (!far_runs_.empty()) {
			std::set<std::string> streams;
			int_t top = 0;
			for (const auto& [_, f] : far_runs_) {
				streams.insert(f->streams.begin(), f->streams.end());
				top = std::max(top, f->P);
			}
			for (const auto& [k, v] : memory) {
				// unwrapped from a complement as prune_memory does
				tref key = k;
				while (tau::get(key).has_child()
					&& tau::get(key)[0].is(tau::bf_neg))
					key = tau::get(key)[0].first();
				tref var = tau::trim(key);
				if (!is_io_var<node>(var) || !is_io_initial<node>(var)
					|| !streams.contains(get_var_name<node>(var))
					|| get_io_time_point<node>(var) > top) continue;
				far_fold_memory_.emplace(k, v);
			}
		}
		step_spec.clear();
		step_spec_cut_.clear();
		step_spec.reserve(ubt_ctn.size());
		for (const htrefs& part : ubt_ctn) {
			trefs part_alts;
			part_alts.reserve(part.size());
			for (const auto& h : part) part_alts.push_back(
				rewriter::replace<node>(h->get(), memory));
			step_spec.push_back(std::move(part_alts));
		}
		final_system = true;
		step_spec_time_point_ = time_point;
		LOG_DEBUG << "Initial segment ends at step " << time_point
			<< ": its values are folded in, the step spec is fixed: "
			<< LOG_VAL(step_spec);
	}
	return r.with_assert_check_value(true);
}

/** @internal @copydoc interpreter::has_this_input_stream @endinternal */
template <NodeType node>
bool interpreter<node>::has_this_input_stream() const {
	for (const auto& [var, _] : inputs)
		if (get_var_name<node>(var) == "this"
			&& ctx.type_of(var) == get_ba_type_id<node>(
							tau_type<node>()))
			return true;
	return false;
}

/** @internal @copydoc interpreter::build_inputs_for_step @endinternal */
template <NodeType node>
std::pair<trefs, bool> interpreter<node>::build_inputs_for_step(
	const int_t t)
{
	LOG_TRACE << "build_inputs_for_step/t: " << t;
	trefs step_inputs;
	bool has_this_stream = false;
	for (auto& [var, _] : inputs) {
		if (get_var_name<node>(var) == "this") {
			if (size_t vt = ctx.type_of(var);
				vt == get_ba_type_id<node>(tau_type<node>())) {
				has_this_stream = true;
				continue;
			}
		}
		step_inputs.emplace_back(build_in_var_at_n<node>(
			get_var_name_node<node>(var), t, ctx.type_of(var)));
	}
	LOG_TRACE << "build_inputs_for_step/step_inputs: " << LOG_VAL(step_inputs);
	return { step_inputs, has_this_stream };
}

// @p f with its time constraints moved onto a clock whose step 0 is step
// @p by of theirs: the step g of the new clock is the step g - by of the old,
// so `[t > c]` becomes `[t > c + by]`, and `[c > t]` `[c + by > t]`. An update
// moves onto the run's clock (by the step it takes effect at), and a revision
// onto its game's (by minus that step). A constraint whose numeral the move
// takes below 0 reads only steps past its numeral from step 0 on, where every
// kind of constraint is constant: it is that constant, T or F. With @p
// update, @p f is an update moved onto the run's clock: its constraints on
// run_time_variable are there already, and become constraints on `t`.
template <NodeType node>
tref shift_time_constraints(tref f, const int_t by,
	const bool update = false)
{
	using tau = tree<node>;
	if (!by && !update) return f;
	subtree_map<node, tref> moved;
	for (tref c : tau::get(f).select_top(is<node, tau::constraint>)) {
		const auto& rel = tau::get(c)[0];
		const bool num_left = rel[0].is(tau::num);
		if (update && rel[num_left ? 1 : 0].get_string()
			== run_time_variable)
		{
			tref t = tau::get(tau::ctnvar, "t");
			moved.emplace(c, tau::get(tau::constraint, tau::get(
				rel.get_type(), num_left ? trefs{ rel.first(), t }
					: trefs{ t, rel.second() })));
			continue;
		}
		const int_t k = get_payload_int<node>(num_left ? rel[0] : rel[1]);
		if (k + by < 0) {
			moved.emplace(c, tau::trim(ctn_holds_at<node>(c, k + 1)
				? tau::_T() : tau::_F()));
			continue;
		}
		tref num = tau::get_num(static_cast<uint64_t>(k + by));
		tref var = num_left ? rel.second() : rel.first();
		moved.emplace(c, tau::get(tau::constraint, tau::get(rel.get_type(),
			num_left ? trefs{ num, var } : trefs{ var, num })));
	}
	return moved.empty() ? f : rewriter::replace<node>(f, moved);
}

template <NodeType node>
static tref asked_from_step(tref fm, const int_t from);

template <NodeType node>
std::optional<std::string> moved_past_last_time_point(tref f, const int_t by);

// Two texts of always statements as a revision compares them
// (compared_after_every_past), and what the switch in them obeys, nullptr where
// they have none.
struct compared_texts { tref a, b, past; };

// @p a and @p b, two texts of always statements, written so that a decision over
// traces compares them at every step from @p from on, where a revision takes
// effect, and after every past, also one the run does not reach. `o1[t] = o1[t-1]`
// follows from `o1[t] = 1` along each trace, but after a past with o1 = 0 it asks
// for another value; taken for the same, it was lost to an update that set o1 = 0
// for one step.
//
// Both are asked from a step on that a switch chooses, an output of its own that
// stays on once it is: the steps before it are any past. Both also move onto a
// clock of their own, on which @p from is the first step with all the steps they
// look back to before it: written as `[t < from]`, a late start would take a flag at
// each step up to it. That clock has to hold every step that is read before @p from,
// the one the switch reads too, also where the run is younger than that: a statement
// is asked from its deepest read on, and one side would be asked at a step the other
// is not. A fixed step from @p from on is asked at that step, and one before those the
// clock keeps was played, and is a free value of its own.
//
// Where neither looks back or names a step, no past and no start makes a
// difference, and both stay as they are. A text that names a step so late that it
// has none on that clock is not compared: T beside F, which neither implies nor is
// the same.
template <NodeType node>
static compared_texts compared_after_every_past(tref a, tref b,
	const int_t from)
{
	using tau = tree<node>;
	auto names_step = [](tref n) {
		return is<node, tau::constraint>(n)
			|| (is_child<node, tau::io_var>(n) && is_io_initial<node>(n));
	};
	auto reads = [](tref fm) {
		return tau::get(fm).select_top(is_child<node, tau::io_var>); };
	auto same_at_every_step = [&](tref fm) {
		return !tau::get(fm).find_top(names_step)
			&& !has_past_operators<node>(fm)
			&& get_max_shift<node>(reads(fm)) == 0;
	};
	if (same_at_every_step(a) && same_at_every_step(b))
		return { a, b, nullptr };
	auto each_always = [](tref fm, const auto& change) {
		subtree_map<node, tref> changed;
		for (tref aw : tau::get(fm).select_top(
			is_child<node, tau::wff_always>))
				changed.emplace(aw, tau::build_wff_always(
					change(tau::trim2(aw))));
		return changed.empty() ? fm
			: rewriter::replace<node>(fm, changed);
	};
	auto at_their_step = [&](tref body) {
		return pwr_fixed_at_their_step<node>(body, from); };
	a = each_always(a, at_their_step), b = each_always(b, at_their_step);
	trefs io_vars = reads(a);
	const trefs of_b = reads(b);
	io_vars.insert(io_vars.end(), of_b.begin(), of_b.end());
	const int_t start = std::max<int_t>(1, get_max_shift<node>(io_vars));
	if (start > from && (moved_past_last_time_point<node>(a, start - from)
		|| moved_past_last_time_point<node>(b, start - from)))
			return { tau::_T(), tau::_F(), nullptr };
	std::set<std::string> names;
	for (tref v : io_vars) names.insert(get_var_name<node>(v));
	auto new_name = [&names](std::string name) {
		while (!names.insert(name).second) name += "_";
		return name;
	};
	std::map<std::pair<std::string, int_t>, std::string> played;
	subtree_map<node, tref> moved;
	for (tref v : io_vars) {
		if (!is_io_initial<node>(v)) continue;
		const int_t at = get_io_time_point<node>(v);
		const int_t here = at - from + start;
		const size_t type = tau::get(v).get_ba_type();
		if (here < 0) {
			std::string& name = played[{ get_var_name<node>(v), at }];
			if (name.empty()) name = new_name("o_at_"
				+ std::to_string(at) + "_" + get_var_name<node>(v));
			moved.emplace(v, tau::trim(
				build_out_var_at_n<node>(name, 0, type)));
		} else moved.emplace(v, tau::get(v).is_input_variable()
			? tau::trim(build_in_var_at_n<node>(
				get_var_name_node<node>(v), here, type))
			: tau::trim(build_out_var_at_n<node>(
				get_var_name_node<node>(v), here, type)));
	}
	const std::string on = new_name("o_from_here");
	const size_t bit = get_ba_type_id<node>(bool_carrier_type<node>());
	auto is_on = [&](size_t back, const std::string& t) {
		return tau::build_bf_eq(back
				? tau::build_out_var_at_t_minus(on, back, bit, t)
				: tau::build_out_var_at_t(
					build_var_name<node>(on), bit, t),
			build_bf_t_type<node>(bit));
	};
	auto once_on = [&](tref body) {
		return tau::build_wff_or(tau::build_wff_neg(
			is_on(0, relative_time_variable<node>(body))), body);
	};
	auto on_own_clock = [&](tref fm) {
		if (!moved.empty()) fm = rewriter::replace<node>(fm, moved);
		fm = shift_time_constraints<node>(fm, start - from);
		return asked_from_step<node>(each_always(fm, once_on), start);
	};
	tref stays_on = tau::build_wff_always(tau::build_wff_or(
		tau::build_wff_ctn_lteq(tau::get(tau::ctnvar, std::string("t")),
			tau::get_num(static_cast<size_t>(start))),
		tau::build_wff_or(tau::build_wff_neg(is_on(1, "t")),
			is_on(0, "t"))));
	return { on_own_clock(a), on_own_clock(b), stays_on };
}

// The refusal of moving @p f @p by steps later, as shift_time_constraints
// and shift_const_io_vars_in_fm do, when a fixed step or the numeral of a
// time constraint of @p f lands past the last time point Tau represents,
// where the sum would wrap around to a negative time point; nullopt when
// every one of them lands at or before it.
template <NodeType node>
std::optional<std::string> moved_past_last_time_point(tref f,
	const int_t by)
{
	using tau = tree<node>;
	int64_t furthest = -1;
	for (tref v : tau::get(f).select_top(is_child<node, tau::io_var>))
		if (is_io_initial<node>(v)) furthest = std::max(furthest,
			int64_t{ get_io_time_point<node>(v) });
	for (tref c : tau::get(f).select_top(is<node, tau::constraint>)) {
		const auto& rel = tau::get(c)[0];
		furthest = std::max(furthest, int64_t{ get_payload_int<node>(
			rel[0].is(tau::num) ? rel[0] : rel[1]) });
	}
	if (furthest < 0 || furthest + by <= last_time_point)
		return std::nullopt;
	return "the update needs time point " + std::to_string(furthest + by)
		+ ", past " + std::to_string(last_time_point)
		+ ", the last one Tau represents";
}

/** @internal @copydoc interpreter::update_to_time_point @endinternal */
template <NodeType node>
result<tref> interpreter<node>::update_to_time_point(
	tref f, const int_t t) {
	// update the f according to current time_point, i.e. for each
	// input/output var which has a shift, we replace it with the value
	// corresponding to the current time_point minus the shift.
	// Memoized per time point: within one t the rewrite of a formula is
	// a pure function, and step()/get_ubt_ctn_at re-request the same
	// trees (duplicated alternatives, repeated calls) many times.
	result<tref> r;
	if (t != tp_rewrite_memo_t_) {
		tp_rewrite_memo_.clear();
		tp_rewrite_memo_t_ = t;
	}
	if (auto it = tp_rewrite_memo_.find(f); it != tp_rewrite_memo_.end())
		return r.with_value(it->second);
	auto io_vars = tau::get(f).select_top(is_child<node, tau::io_var>);
	TAU_TRY(tref updated, fm_at_time_point<node>(f, io_vars, t));
	updated = decide_time_constraints<node>(updated, t);
	tp_rewrite_memo_.emplace(f, updated);
	return r.with_value(updated);
}

// Free-function counterpart: a step_provider (e.g. table_step_provider)
// has no interpreter instance to memoize against, so this stateless
// version performs the same time-point rewrite without `tp_rewrite_memo_`.
// interpreter::step and other members call the memoized member above via
// unqualified calls; external callers reach this one via the explicit
// `update_to_time_point<node>(...)` template-argument syntax.
template <NodeType node>
result<tref> update_to_time_point(tref f, const int_t t) {
	using tau = tree<node>;
	result<tref> r;
	auto io_vars = tau::get(f).select_top(is_child<node, tau::io_var>);
	TAU_TRY(tref updated, fm_at_time_point<node>(f, io_vars, t));
	return r.with_value(decide_time_constraints<node>(updated, t));
}

/** @internal @copydoc evaluate_atom @endinternal */
template <NodeType node>
result<bool> evaluate_atom(tref atom_ref, const assignment<node>& memory,
	int_t formula_time_point)
{
	using tau = tree<node>;
	result<bool> r;
	TAU_TRY(tref updated, update_to_time_point<node>(atom_ref,
		formula_time_point));
	tref current = rewriter::replace<node>(updated, memory);
	auto normalized = normalize_non_temp<node>(current);
	// A normalization failure means the atom's truth could not be
	// decided, not that it is false: merge the report undemoted and
	// fail the call, so a caller cannot mistake "unknown" for "false".
	if (!normalized.has_value()) {
		r.append(std::move(normalized).report());
		return r;
	}
	tref value = normalized.value();
	r.merge(std::move(normalized));
	// Every stream the atom reads has its value from memory, so the atom
	// is ground, and a ground atom of a supported type normalizes to T or
	// F: a residue breaks that, and is no truth value.
	if (!tau::get(value).equals_T() && !tau::get(value).equals_F())
		return r.with_error(code::internal_error, "a guard atom, with "
			"every stream it reads in place, does not reduce to T or F",
			{{label::value, truncate_for_message(TAU_TO_STR(value))}});
	return r.with_assert_check_value(tau::get(value).equals_T());
}

/** @internal @copydoc probe_keeps_step_constraint @endinternal */
template <NodeType node>
result<bool> probe_keeps_step_constraint(tref constraint,
	const assignment<node>& probe)
{
	using tau = tree<node>;
	result<bool> r;
	TAU_TRY(tref check, normalize_non_temp<node>(
		rewriter::replace<node>(constraint, probe)));
	if (tau::get(check).equals_T()) return r.with_assert_check_value(true);
	TAU_TRY(bool sat, is_non_temp_nso_satisfiable<node>(check));
	return r.with_assert_check_value(sat);
}

/** @internal @copydoc interpreter::is_memory_access_valid @endinternal */
template <NodeType node>
bool interpreter<node>::is_memory_access_valid(const auto& io_vars) const
{
	// Check for each constant time point accessing memory, if it is available
	for (tref io_var : io_vars) {
		if (is_io_initial<node>(io_var) &&
			get_io_time_point<node>(io_var) < time_point) {
			const auto& v = tau::get(tau::bf, io_var);
			if (!memory.contains(v)) return false;
		}
	}
	return true;
}

// The typed input variables read at a fixed time position inside the quoted
// `{ ... }:tau` constants of the atoms of @p fm that name the update stream u.
// The formula of such a quote is an update, and an update reads the steps the
// run played through its fixed positions, which count from the step it takes
// effect at (prepare_update_at_time_point): a position before 0 is a step
// before it. The formula of the quote is no part of the specification, so
// the variables of the specification do not name these streams.
template <NodeType node>
void quoted_update_input_reads(tref fm,
	std::vector<std::pair<tref, int_t>>& reads)
{
	using tau = tree<node>;
	auto is_u = [](tref n) {
		const tau& t = tau::get(n);
		return t.is(tau::variable) && t.child_is(tau::io_var)
			&& io_var_direction<node>(t.child(0)) == 2
			&& get_var_name<node>(n) == "u";
	};
	auto is_fixed_input = [](tref n) {
		const tau& t = tau::get(n);
		return t.is(tau::variable) && t.child_is(tau::io_var)
			&& io_var_direction<node>(t.child(0)) == 1
			&& is_io_initial<node>(n) && t.get_ba_type() != 0
			&& get_var_name<node>(n) != "this";
	};
	for (tref a : tau::get(fm).select_all(is_atomic_fm<node>)) {
		if (!tau::get(a).find_top(is_u)) continue;
		for (tref b : tau::get(a).select_all([](tref n) {
			const auto& t = tau::get(n);
			return t.is(tau::bf) && t.has_child()
				&& tau::get(tau::trim(n)).is_ba_constant(); }))
		{
			tref main = unpack_tau_constant<node>(b);
			if (!main) continue;
			for (tref v : tau::get(main).select_all(is_fixed_input))
				reads.emplace_back(v, get_io_time_point<node>(v));
			quoted_update_input_reads<node>(main, reads);
		}
	}
}

/** @internal @copydoc interpreter::note_quoted_update_inputs @endinternal */
template <NodeType node>
void interpreter<node>::note_quoted_update_inputs(tref fm) {
	std::vector<std::pair<tref, int_t>> reads;
	quoted_update_input_reads<node>(fm, reads);
	// a position from 0 on is read by the updated specification, at the
	// steps after the update, like any other of its inputs
	for (const auto& [v, pos] : reads)
		if (pos < 0) quoted_inputs_.insert(get_var_name<node>(v));
}

/** @internal @copydoc interpreter::compute_lookback_and_initial @endinternal */
template <NodeType node>
void interpreter<node>::compute_lookback_and_initial() {
	trefs io_vars;
	for (const htrefs& part : ubt_ctn) for (const auto& h : part) {
		const trefs current_io_vars = tau::get(h->get()).select_top(
			is_child<node, tau::io_var>);
		io_vars.insert(io_vars.end(),
			current_io_vars.begin(), current_io_vars.end());
	}
	lookback = std::max(least_lookback, get_max_shift<node>(io_vars));
	if (provider_) lookback = std::max(lookback, provider_->lookback());
	formula_time_point = run_reach(time_point, lookback);
	highest_initial_pos = get_max_initial<node>(io_vars);
	if (provider_) highest_initial_pos = std::max(highest_initial_pos,
		provider_->highest_fixed_step());
	if (time_point == 0) {
		// the last step at which a time constraint changes, its numeral or
		// the step after it
		int_t last_change = -1;
		bool goal = false;
		for (const htrefs& part : ubt_ctn) for (const auto& h : part) {
			goal = goal || mentions_ltl_state_var<node>(h->get());
			for (tref c : tau::get(h->get()).select_all(
				is<node, tau::constraint>))
				if (const int_t k = fixpoint_route_detail
					::constraint_numeral<node>(c); k < last_time_point)
						last_change = std::max(last_change, k
							+ (ctn_holds_at<node>(c, k)
							!= ctn_holds_at<node>(c, k + 1) ? 1 : 0));
		}
		first_steps_until_ = goal || last_change < 0 ? 0
			: run_reach(last_change, std::max<int_t>(1, lookback));
		if (first_steps_until_ > unasked_steps) first_steps_until_ = 0;
	}
	fixed_inputs_.clear();
	for (tref v : io_vars)
		if (is_io_initial<node>(v) && tau::get(v).is_input_variable())
			fixed_inputs_.emplace(get_var_name<node>(v),
				get_io_time_point<node>(v));
	quoted_inputs_.clear();
	for (const htrefs& part : ubt_ctn) for (const auto& h : part)
		note_quoted_update_inputs(h->get());
}

/** @internal @copydoc interpreter::get_executable_spec @endinternal */
template <NodeType node>
result<tref> interpreter<node>::get_executable_spec(
	tref& clause, const int_t start_time,
	std::vector<std::pair<htref, htref>>* chosen, const int_t aw_warm_up,
	std::shared_ptr<const far_run<node>>* far_off, const own_step_use own,
	bool* own_steps)
{
	result<tref> r;
	if (far_off) far_off->reset();
	if (own_steps) *own_steps = false;
	if (!clause) {
		return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
	}
	// a constant chosen before keeps its value: only the others are
	// solved below
	if (chosen && !chosen->empty())
		clause = read_chosen_constants<node>(clause, *chosen);
	// own_step_body sorts the conjuncts over fixed steps from the body by
	// itself, wherever they stand
	const tref unscoped = clause;
	clause = scope_bare_conjuncts_of_clause<node>(clause);
	LOG_TRACE << "get_executable_spec/clause: " << LOG_FM(clause);
	LOG_TRACE << "get_executable_spec/start_time: " << start_time;
	LOG_TRACE << "get_executable_spec/aw_warm_up: " << aw_warm_up;

	tref executable = nullptr;
	// A body whose time constraints the executable reads a step late
	// (clock_read_body) is played as written (below). Where a few steps
	// decide whether it can be kept (steps_that_decide), it needs no
	// executable.
	const tref body = clock_read_body<node>(clause, aw_warm_up);
	deciding_steps few;
	if (body) {
		TAU_TRY([[maybe_unused]] tref resolved,
			refuse_unresolved_calls<node>(clause));
		TAU_TRY(few, steps_that_decide<node>(clause, body, start_time));
		executable = few.all;
	}
	// A part with a solution at every step whatever was played before is
	// asked at each step alone. The attempt keeps to the budget and the
	// reports of one, as that of the run side below.
	bool alone = false;
	std::optional<report> own_notes;
	if (!executable && !body && own != own_step_use::none
		&& time_budget_exhausted().empty() && !shared_deadline())
	{
		far_attempt_budget fb;
		executable = own_step_body<node>(unscoped, start_time, aw_warm_up,
			own);
		const bool ran_out = fb.ran_out();
		if (ran_out) {
			fb.drop_budget();
			executable = nullptr;
		}
		alone = executable != nullptr;
		if (alone) {
			fb.keep_pending();
			++own_step_built;
			if (own_steps) *own_steps = true;
			print_fixpoint_info("Temporal normalization of G "
				"specification reached fixpoint after 0 steps, yielding "
				"the result: ", TAU_TO_STR(executable), true);
		} else {
			fb.drop_pending();
			if (!fb.dropped.nodes().empty())
				own_notes = std::move(fb.dropped);
			// what the attempt cached may hold a missing answer
			if (ran_out) tree<node>::clear_caches();
		}
	}
	const size_t noted_before = pending_report().nodes().size();
	// The run side of far fixed steps (build_far_run), for a first build
	// of a part with no uninterpreted constant, no tau-typed stream or
	// constant, no LTL state and a body the executable does not play as
	// written. A bitvector time budget that ran out in the attempt drops
	// it, as any other miss does: the step-by-step build below then runs
	// on the state it would have had.
	if (far_off && start_time == 0 && !executable
		&& continuation_run_mode != continuation_schedule_setting::off
		&& !tau::get(clause).find_top(is<node, tau::uconst_name>)
		&& !mentions_ltl_state_var<node>(clause)
		&& !body
		&& !tau::get(clause).find_top([](tref n) {
			const auto& t = tau::get(n);
			const size_t tau_tid = get_ba_type_id<node>(tau_type<node>());
			if (t.is(tau::ba_constant))
				return find_ba_type<node>(n) == tau_tid;
			return t.is(tau::variable) && t.child_is(tau::io_var)
				&& t.get_ba_type() == tau_tid;
		}))
	{
		if (!time_budget_exhausted().empty() || shared_deadline()) {
			++continuation_run_fallback[static_cast<size_t>(
				continuation_run_fallback_reason::bv_timeout)];
		} else {
			far_build<node> built;
			bool ran_out = false;
			report dropped;
			{
				far_attempt_budget fb;
				built = build_far_run_with_walk<node>(clause, start_time,
					aw_warm_up, true);
				// the constants condition of the step-by-step build is
				// the run's verdict when it is asked within the run
				if (built.executable && !fb.ran_out()) {
					const trefs xv = tau::get(built.executable)
						.select_top(is_child<node, tau::io_var>);
					const int64_t ucp = int64_t{ constants_start_time<node>(
						xv, start_time, aw_warm_up) }
						+ get_max_shift<node>(xv);
					if (ucp < built.run->s || ucp >= built.run->run_end) {
						++continuation_run_fallback[static_cast<size_t>(
							continuation_run_fallback_reason::uconst)];
						built = far_build<node>{};
					}
				}
				if (fb.ran_out()) {
					fb.drop_budget();
					fb.drop_pending();
					dropped = std::move(fb.dropped);
					built = far_build<node>{};
					ran_out = true;
				} else if (!built.executable) {
					fb.drop_pending();
					dropped = std::move(fb.dropped);
				} else fb.keep_pending();
			}
			if (ran_out) {
				++continuation_run_fallback[static_cast<size_t>(
					continuation_run_fallback_reason::bv_timeout)];
				// what the attempt cached may hold a missing answer
				tree<node>::clear_caches();
			}
			if (built.executable) {
				executable = built.executable;
				*far_off = built.run;
				print_fixpoint_info("Temporal normalization of G "
					"specification reached fixpoint after "
					+ std::to_string(built.steps) + " steps, yielding "
					"the result: ", TAU_TO_STR(executable), true);
			} else if (!dropped.nodes().empty()) {
				const size_t pending_nodes =
					pending_report().nodes().size();
				auto sc = r.open("transform_to_execution");
				TAU_TRY_OR(executable,
					transform_to_execution<node>(clause, start_time,
						true, aw_warm_up),
					code::internal_error, "Specification part could "
					"not be transformed to an executable form");
				restore_unrepeated(std::move(dropped), pending_nodes);
			}
		}
	}
	if (!executable) {
		auto sc = r.open("transform_to_execution");
		// The code below is given only to a malformed answer (no value
		// and no error), which refutes nothing: a refutation is the
		// value F (below).
		TAU_TRY_OR(executable,
			transform_to_execution<node>(clause, start_time, true,
				aw_warm_up),
			code::internal_error, "Specification part could not be "
			"transformed to an executable form");
	}
	if (own_notes) restore_unrepeated(std::move(*own_notes), noted_before);
	LOG_DEBUG << "Executable form of the part (transform_to_execution): "
		<< LOG_FM(executable);
	if (tau::get(executable).equals_F()) {
		return r.with_assert_check_error(code::unsat, "Specification part reduces to false");
	}
	// Make sure that no constant time position is smaller than 0
	trefs io_vars = tau::get(executable).select_top(
		is_child<node, tau::io_var>);
	for (tref io_var : io_vars) {
		if (is_io_initial<node>(io_var)
			&& get_io_time_point<node>(io_var) < 0)
		{
			return r.with_assert_check_error(code::invalid_argument,
				"Constant time position is smaller than 0");
		}
	}
	// compute model for uninterpreted constants and solve it
	const int_t at = constants_start_time<node>(io_vars, start_time,
		aw_warm_up);
	// The body played as written is played beside what its steps alone do
	// not ask: the fixed positions, where a few steps decide, and otherwise
	// the frame the executable asks at its first step, `at` plus its
	// lookback, the step the constants are read at below. That frame holds
	// the fixed positions, among them the steps at which the constraints
	// change (unrolled, with the initial values of their flags), and the
	// witness of a sometimes statement.
	tref first_frame = few.fixed;
	if (body && !few.all) {
		TAU_TRY(const int_t first, checked_time_point(
			int64_t{ get_max_shift<node>(io_vars) } + at));
		TAU_TRY(first_frame, fm_at_time_point<node>(executable, io_vars,
			first));
	}
	// A part built on the run side names no uninterpreted constant, and
	// its condition, asked at a step of its run, is the run's verdict:
	// true, as its walk found. So is that of a part asked at each step alone.
	tref constraints = tau::_T();
	if (!alone && (!far_off || !*far_off)) {
		TAU_TRY(constraints, get_uninterpreted_constants_constraints<node>(
			executable, io_vars, at));
	}
	if (tau::get(constraints).equals_F()) {
		return r.with_assert_check_error(code::unsat,
			"Uninterpreted-constant constraints are unsatisfiable");
	}
	if (few.all) print_fixpoint_info("Temporal normalization of G "
		"specification reached fixpoint after 0 steps, yielding the "
		"result: ", TAU_TO_STR(body), true);
	LOG_DEBUG << "Constraints on the uninterpreted constants: "
		<< LOG_FM(constraints);
	trefs body_constants;
	if (body) {
		// normalized, which folds the initial values of the flags: an
		// input the frame reads only behind a time constraint that is
		// false there is not asked
		TAU_TRY(tref frame, normalize_non_temp<node>(first_frame));
		executable = tau::build_wff_and(frame, body);
		// a constant the transform folded away may still be read by the
		// body: it gets its value for the run too
		body_constants = constants_of<node>(body);
		LOG_DEBUG << "The always body is played as written, its time "
			"constraints decided on the run's clock, beside what it "
			"asks of fixed steps: " << LOG_FM(executable);
	}
	if (!tau::get(constraints).equals_T() || !body_constants.empty()) {
		auto sc = r.open("solve_uninterpreted_constants");
		// The chooser's refutation (no values meet the constraints) is
		// unsat, as constraints written F are above; its refusal for any
		// other reason is kept as it is. It chooses the constants of the
		// condition and those of the body.
		TAU_TRY(auto values, choose_constant_values<node>(constraints,
			body_constants));
		subtree_map<node, tref> model;
		for (const auto& [c, v] : values) model.emplace(c->get(), v->get());

		if (chosen) for (const auto& [uc, v] : model)
			chosen->emplace_back(tau::geth(uc), tau::geth(v));
		else {
			LOG_INFO << "Tau specification part " << tau::get(clause) << " is executed setting ";
			std::vector<std::pair<htref, htref>> values;
			for (const auto& [uc, v] : model)
				values.emplace_back(tau::geth(uc), tau::geth(v));
			print_chosen_constants<node>(values,
				constants_in_text_order<node>(clause));
		}

		executable = rewriter::replace<node>(executable, model);
		clause = rewriter::replace<node>(clause, model);
		LOG_INFO << "Resulting Tau specification part: " << TAU_TO_STR(clause) << "\n";
	}
	LOG_TRACE << "get_executable_spec/executable: " << LOG_FM(executable);
	return r.with_assert_check_value(executable);
}

/** @internal @copydoc interpreter::compute_part_continuations @endinternal */
template <NodeType node>
result<bool> interpreter<node>::compute_part_continuations(htrefs& alts, htrefs& ctns,
	const int_t start_time, std::vector<std::pair<htref, htref>>* chosen,
	const int_t aw_warm_up,
	std::vector<std::optional<std::pair<tref, tref>>>* by_body)
{
	result<bool> r;
	LOG_TRACE << "compute_part_continuations/alts: " << LOG_VAL(alts);
	LOG_TRACE << "compute_part_continuations/start_time: " << start_time;
	LOG_TRACE << "compute_part_continuations/aw_warm_up: " << aw_warm_up;
	// Uninterpreted constants are solved per alternative here; a model is
	// baked into the alternative it was solved on, so each alternative
	// stays self-consistent even when the chosen values differ.
	//
	// Every alternative takes the executability transform, the middle ones
	// as the first and the last: each alternative is run through its
	// unbounded continuation (pointwise revision, "Over time"). Played by
	// its always body alone, an alternative could choose, at a step where
	// it solves, outputs from which no alternative of the part goes on,
	// the update included, and the run stopped at the next step.
	// An alternative kept with its always body (below) skips the check of
	// get_executable_spec for constant time positions below 0. Apply that
	// check here so a lookback-shifted alternative cannot slip through as
	// a continuation with an unresolvable negative position.
	auto has_negative_position = [](tref f) {
		for (tref v : tau::get(f).select_top(is_child<node, tau::io_var>))
			if (is_io_initial<node>(v) && get_io_time_point<node>(v) < 0)
				return true;
		return false;
	};
	// One alternative kept: its continuation, or its always body, which
	// the continuations of the alternatives after it guard (below). With
	// @c undecided, the body of a middle alternative whose check failed
	// without a refutation, and that check's report.
	struct kept_alt {
		htref alt;
		tref ctn;
		bool guarded;
		std::optional<report> undecided;
		// the sometimes statements of a refuted alternative played by
		// its always body (goal_playable), with its check's report
		trefs goals = {};
		std::optional<report> refuted = std::nullopt;
	};
	std::vector<kept_alt> entries;
	// The always statement of an alternative that may be played by its
	// always body: a pure always alternative (a sometimes clause needs the
	// eventuality machinery of the transform and uninterpreted constants
	// need its model baking), else nullptr.
	auto body_playable = [&](tref alt) -> tref {
		const tau& c = tau::get(alt);
		tref aw = c.find_top(is_child<node, tau::wff_always>);
		if (aw && !c.find_top(is_child<node, tau::wff_sometimes>)
			&& !c.find_top(is_uconst<node>)
			&& !has_negative_position(alt)) return aw;
		return nullptr;
	};
	// The step formula of an alternative played by its always statement
	// @p aw: @p alt with @p aw replaced by its body, each clause of which
	// that reads only steps before its own is read at the last step it
	// reads (at_last_steps_read): with no executable form to ask it where
	// it chooses its outputs, it would ask them only after they were
	// played.
	auto played_body = [](tref alt, tref aw) {
		return rewriter::replace<node>(alt, aw,
			at_last_steps_read<node>(tau::trim2(aw)));
	};
	// The entries of the alternative @p alt played by its always statement
	// @p aw. A clause of the body that reads earlier steps only can also be
	// a condition: `o1[t-1] = 0` beside `o1[t] = i2[t]'` is where a clause
	// of the update, `o1[t-1] = 1 -> o1[t] = i2[t]`, asks nothing. Read
	// later, as `o1[t] = 0`, it asks an output the alternative does not. So
	// where played_body has no solution at a step, the body as it is written
	// is asked next, before any weaker alternative.
	auto push_played = [&](const htref& alt, tref aw,
		std::optional<report> undecided)
	{
		tref later = played_body(alt->get(), aw);
		tref written = rewriter::replace<node>(alt->get(), aw,
			tau::trim2(aw));
		entries.push_back({ alt, later, true, std::move(undecided) });
		if (!tau::subtree_equals(later, written))
			entries.push_back({ alt, written, true, {} });
	};
	// The sometimes statements conjoined at the top of @p alt.
	auto goals_of = [](tref alt) {
		trefs found;
		std::function<void(tref)> collect = [&](tref n) {
			const auto& t = tau::get(n);
			if (t.child_is(tau::wff_and)) {
				collect(t[0].first());
				collect(t[0].second());
			} else if (t.child_is(tau::wff_sometimes)) found.push_back(n);
		};
		collect(alt);
		return found;
	};
	// The step formula of a refuted alternative with sometimes
	// statements, played by its always body like a pure always one where
	// the alternatives after it pursue its goals (below): the alternative
	// without its sometimes statements, its always statement replaced by
	// its body. Only when its always statement and its sometimes
	// statements are conjoined at its top, no body nests a temporal
	// operator, and it has no other temporal statement, no uninterpreted
	// constant and no position below 0; else nullptr.
	// The revision conjoins the update's goals with each alternative and
	// with each guard "the update where an alternative solves"
	// (pointwise_revision), so dropping such an alternative where it
	// holds for some inputs only played the next alternative with the
	// update there, not the revision of this one.
	auto goal_playable = [&](tref alt) -> tref {
		const tau& c = tau::get(alt);
		if (c.find_top(is_uconst<node>) || has_negative_position(alt))
			return nullptr;
		auto nests = [](tref body) {
			return tau::get(body).find_top(
				is_child_temporal_quantifier<node>) != nullptr;
		};
		tref aw = nullptr;
		bool goals = false, only = true;
		trefs step;
		std::function<void(tref)> walk = [&](tref n) {
			const auto& t = tau::get(n);
			if (t.child_is(tau::wff_and)) {
				walk(t[0].first());
				walk(t[0].second());
			} else if (t.child_is(tau::wff_always)) {
				if (aw || nests(t[0].first())) only = false;
				aw = n;
				step.push_back(at_last_steps_read<node>(
					t[0].first()));
			} else if (t.child_is(tau::wff_sometimes)) {
				if (nests(t[0].first())) only = false;
				goals = true;
			} else if (nests(n)) only = false;
			else step.push_back(n);
		};
		walk(alt);
		if (!only || !aw || !goals) return nullptr;
		return build_wff_and<node>(step);
	};
	// Whether @p f reads a flag stream the transform adds (`_f0`, `_e0`,
	// ...: the streams whose name starts with `_`).
	auto reads_flags = [](tref f) {
		for (tref v : tau::get(f).select_top(is_child<node, tau::io_var>))
			if (const std::string& n = get_var_name<node>(v);
				!n.empty() && n.front() == '_') return true;
		return false;
	};
	// One report per alternative get_executable_spec rejected, kept with
	// the alternative it was tried on. Demoted when another alternative
	// survives, kept as errors when none does.
	std::vector<std::pair<tref, report>> dropped;
	// The reports of the conditional alternatives kept although
	// get_executable_spec rejected them.
	std::vector<std::pair<tref, report>> conditional;
	auto append_conditional = [&]() {
		for (auto& [candidate, rep] : conditional)
			append_kept_conditional_alternative(r, TAU_TO_STR(candidate),
				std::move(rep), [](const std::string& m) {
					LOG_DEBUG << "Kept conditional alternative: " << m;
				});
		conditional.clear();
	};
	for (size_t idx = 0; idx < alts.size(); ++idx) {
		const htref& alt = alts[idx];
		// one written twice, as the two entries of push_played leave it,
		// plays nothing the first does not
		if (std::any_of(alts.begin(), alts.begin()
				+ static_cast<std::ptrdiff_t>(idx), [&](const htref& a) {
			return tau::subtree_equals(a->get(), alt->get()); })) continue;
		const bool followed = std::any_of(alts.begin()
			+ static_cast<std::ptrdiff_t>(idx + 1), alts.end(),
			[&](const htref& a) {
				return !tau::subtree_equals(a->get(), alt->get()); });
		const bool middle = idx != 0 && followed;
		tref clause_t = alt->get();
		// With @p chosen a constant solved in an earlier alternative is
		// read at its value here: one value for the whole run.
		auto ctn_r = get_executable_spec(clause_t, start_time, chosen,
			aw_warm_up, nullptr, own_step_use::revised);
		if (!ctn_r.has_value()) {
			// A middle alternative whose check failed without a
			// refutation (a timeout) is played by its always body, which
			// the continuations after it guard (below), as before every
			// alternative took the transform: the update does not fail
			// on it. With no continuation after it, it fails below.
			if (middle && !report_refutes(ctn_r.report())) {
				if (tref aw = body_playable(alt->get()); aw) {
					LOG_DEBUG << "Middle alternative undecided by the "
						"transform, its always body is its step formula: "
						<< LOG_FM(alt->get());
					push_played(alt, aw, std::move(ctn_r).report());
					continue;
				}
			}
			// Only a proof that the alternative fails for some input
			// lets it be kept as a preference below. A failed check
			// gives no reason to weaken this ordered revision.
			if (!report_refutes(ctn_r.report())) {
				for (auto& [candidate, rep] : dropped)
					append_rejected_candidate(r, "the alternative has no "
						"executable continuation", TAU_TO_STR(candidate),
						std::move(rep));
				append_conditional();
				r.append(std::move(ctn_r).report());
				demote_errors_with_code(r.report(), code::unsat);
				if (r.has_error()) return r;
				return r.with_error(code::internal_error,
					"a continuation check failed without a reason");
			}
			// The executability transform judges executability over all
			// input sequences, so it refutes an alternative that holds
			// only for some, which the revision keeps as a preference: it
			// plays at the steps where it has a solution (pointwise
			// revision, Overview). Its always body is its step formula,
			// guarded below. Restricted to pure always alternatives -- a
			// sometimes clause needs the eventuality machinery of the
			// transform and uninterpreted constants need its model
			// baking.
			if (tref aw = body_playable(alt->get()); aw) {
				LOG_DEBUG << "Alternative kept as a preference, its always "
					"body is its step formula: " << LOG_FM(alt->get());
				push_played(alt, aw, {});
				conditional.emplace_back(alt->get(),
					std::move(ctn_r).report());
				continue;
			}
			// Its goals are pursued by the continuations after it, which
			// its always body is conjoined with (below); kept only when
			// each of them carries every goal it has, else dropped there.
			if (tref step = goal_playable(alt->get()); step) {
				LOG_DEBUG << "Alternative with goals kept as a "
					"preference, its always body is its step formula: "
					<< LOG_FM(alt->get());
				entries.push_back({ alt, step, true, {},
					goals_of(alt->get()), std::move(ctn_r).report() });
				continue;
			}
			// A dead alternative can never fire in step(); keep
			// the part running on the others.
			LOG_DEBUG << "Non-executable alternative dropped: "
				<< LOG_FM(alt->get());
			dropped.emplace_back(alt->get(), std::move(ctn_r).report());
			continue;
		}
		// get_executable_spec may rewrite its tref& clause arg.
		tref ctn_v = ctn_r.value();
		// The transform names the flag streams it adds from 0 in every
		// call, and one memory holds them for every alternative of the
		// part: a flag a middle alternative wrote would be read, at the
		// next step, by another alternative under the same name and a
		// different meaning. A pure always middle alternative whose form
		// reads flags is played by its always body, guarded below, as
		// before every alternative took the transform; it adds no flag.
		if (middle && reads_flags(ctn_v))
			if (tref aw = body_playable(alt->get()); aw) {
				LOG_DEBUG << "Middle alternative with flag streams, its "
					"always body is its step formula: "
					<< LOG_FM(alt->get());
				r.merge(std::move(ctn_r));
				push_played(alt, aw, {});
				continue;
			}
		r.merge(std::move(ctn_r));
		entries.push_back({ tree<node>::geth(clause_t), ctn_v, false, {} });
		// The executable form of an alternative that looks back asks its
		// first steps by name, and its flags are written by the steps it
		// plays. Where a step has no solution for it, so another alternative
		// plays, it has none at any later step either: `o2[t] = o2[t-1]` with
		// an update that sets o2 to 1 now and then was gone after the first
		// time. Its body says what a step asks whatever was played before,
		// so that is asked next, before any weaker alternative.
		if (followed && (reads_flags(ctn_v) || get_max_shift<node>(
			tau::get(alt->get()).select_top(
				is_child<node, tau::io_var>)) > 0))
			if (tref aw = body_playable(alt->get()); aw)
				push_played(alt, aw, {});
	}
	if (entries.empty()) {
		for (auto& [candidate, rep] : dropped) {
			append_rejected_candidate(r, "the alternative has no executable "
				"continuation", TAU_TO_STR(candidate), std::move(rep), false);
		}
		return r.with_assert_check_error(code::unsat,
			"no alternative of the specification part has an "
			"executable continuation");
	}
	// An alternative played by its always body plays only where the
	// update still goes on: its body is conjoined with the disjunction of
	// the continuations the transform built for the alternatives after it.
	// A step it plays then leaves a state from which one of them answers
	// every input, so the update holds and can be answered at every step
	// (pointwise revision, Corollaries 2 and 3), and the step after it
	// never finds the part without a solvable alternative. A refuted one
	// with no such alternative after it keeps its body alone; an undecided
	// one fails the update with its report, as its check failed.
	// The disjunction is built from the last alternative backwards, each
	// one on the disjunction after it, so the step formulas share it.
	// When the alternative and every continuation after it read their own
	// step only (pwr_reads_its_step_only), a step leaves no state behind:
	// the continuations after it answer every input at the next step
	// whatever the step played, so the alternative plays every solution it
	// has, not only those a later one allows at the same step. Conjoined
	// there, the later one narrowed the alternative: the update alone,
	// played where the running alternative solves but not with the update,
	// took only the values of a weaker alternative with the update, less
	// than the revision operator gives at that step.
	// An alternative with goals (goal_playable) is conjoined with the
	// continuations after it, whatever they read, and kept only when each
	// of them has every goal it has: a step it plays is then a step of a
	// continuation that pursues them. Else it is dropped, as such an
	// alternative was before: its step formula stays nullptr.
	std::vector<tref> step_fms(entries.size(), nullptr);
	// the disjunction each entry played by its body is conjoined with
	std::vector<tref> later_of(entries.size(), nullptr);
	{
		tref later = nullptr;
		bool later_step_only = true;
		// the goals every continuation after the entry has
		trefs later_goals;
		for (size_t k = entries.size(); k-- > 0;) {
			kept_alt& e = entries[k];
			if (!e.guarded) {
				step_fms[k] = e.ctn;
				trefs goals = goals_of(e.alt->get());
				if (later) std::erase_if(later_goals, [&](tref g) {
					return std::ranges::none_of(goals, [&](tref h) {
						return tau::subtree_equals(g, h); });
				});
				else later_goals = std::move(goals);
				later = later ? tau::build_wff_or(e.ctn, later) : e.ctn;
				later_step_only = later_step_only
					&& pwr_reads_its_step_only<node>(e.ctn);
				continue;
			}
			if (!e.goals.empty()) {
				const bool pursued = later && std::ranges::all_of(
					e.goals, [&](tref g) {
						return std::ranges::any_of(later_goals,
							[&](tref h) {
								return tau::subtree_equals(g, h);
							});
					});
				if (!pursued) {
					LOG_DEBUG << "Alternative with goals the "
						"alternatives after it do not all pursue "
						"dropped: " << LOG_FM(e.alt->get());
					continue;
				}
				step_fms[k] = tau::build_wff_and(e.ctn, later);
				later_of[k] = later;
				LOG_DEBUG << "Step formula of the alternative with goals "
					"played by its always body: "
					<< LOG_FM(step_fms[k]);
				continue;
			}
			if (!later && e.undecided) {
				for (auto& [candidate, rep] : dropped)
					append_rejected_candidate(r, "the alternative has no "
						"executable continuation", TAU_TO_STR(candidate),
						std::move(rep));
				append_conditional();
				r.append(std::move(*e.undecided));
				demote_errors_with_code(r.report(), code::unsat);
				if (r.has_error()) return r;
				return r.with_error(code::internal_error,
					"a continuation check failed without a reason");
			}
			const bool stateless = later && later_step_only
				&& pwr_reads_its_step_only<node>(e.ctn);
			step_fms[k] = later && !stateless
				? tau::build_wff_and(e.ctn, later) : e.ctn;
			if (later && !stateless) later_of[k] = later;
			LOG_DEBUG << "Step formula of the alternative played by its "
				"always body: " << LOG_FM(step_fms[k]);
		}
	}
	htrefs kept;
	ctns.clear();
	if (by_body) by_body->clear();
	for (size_t k = 0; k < entries.size(); ++k) {
		if (entries[k].refuted) {
			(step_fms[k] ? conditional : dropped).emplace_back(
				entries[k].alt->get(), std::move(*entries[k].refuted));
			if (!step_fms[k]) continue;
		}
		kept.push_back(entries[k].alt);
		ctns.push_back(tree<node>::geth(step_fms[k]));
		if (by_body) by_body->push_back(entries[k].guarded
			? std::optional<std::pair<tref, tref>>(std::in_place,
				entries[k].ctn, later_of[k])
			: std::nullopt);
		if (entries[k].undecided)
			dropped.emplace_back(entries[k].alt->get(),
				std::move(*entries[k].undecided));
	}
	if (kept.empty()) {
		for (auto& [candidate, rep] : dropped) {
			append_rejected_candidate(r, "the alternative has no "
				"executable continuation", TAU_TO_STR(candidate),
				std::move(rep), false);
		}
		return r.with_assert_check_error(code::unsat,
			"no alternative of the specification part has an "
			"executable continuation");
	}
	for (auto& [candidate, rep] : dropped) {
		append_rejected_candidate(r, "the alternative has no executable "
			"continuation", TAU_TO_STR(candidate), std::move(rep));
	}
	append_conditional();
	alts = std::move(kept);
	LOG_TRACE << "compute_part_continuations/ctns: " << LOG_VAL(ctns);
	return r.with_assert_check_value(true);
}

// The I3/B10 semantic no-op checks in update()/pointwise_revision are
// optimizations -- skipping them is always sound. Their decided checks are
// restricted to arithmetic-free formulas (pwr_always_parts_imply reads an
// implied update off the formulas on any content) because
// is_tau_impl can hang even on SMALL mixed lookback bv
// pairs (observed on bv_stress_check inputs of ~100-200 chars).
template <NodeType node>
static bool pwr_contains_arith_content(tref f) {
	return tree<node>::get(f).find_top([](tref t) {
		return pack_type_has_arith_ops<node>(
			tree<node>::get(t).get_ba_type());
	}) != nullptr;
}

// Whether each step of a run that plays the alternatives @p alts from step
// @p played_from on meets @p clause, asked from step @p start on, or, with
// @p by, the steps the alternative @p by plays (defined with the revision
// below).
template <NodeType node>
result<bool> pwr_each_step_meets(const trefs& alts, tref clause,
	const int_t start, const int_t played_from, tref by = nullptr);

// The same question for rules with past operators as well.
template <NodeType node>
result<bool> pwr_rules_keep(const trefs& alts, tref clause,
	const int_t start, const int_t played_from, tref by = nullptr);

// Whether the body of a sometimes statement nests a temporal operator: no
// single step is a witness of it.
template <NodeType node>
static bool goal_body_nests_temporal(tref body) {
	using tau = tree<node>;
	return tau::get(body).find_top([](tref n) {
		const auto& t = tau::get(n);
		if (!t.is(tau::wff) || !t.has_child()) return false;
		const size_t nt = t[0].value.get_nt();
		return nt == tau::wff_always || nt == tau::wff_sometimes
			|| sat_needs_ltl_pipeline(nt);
	}) != nullptr;
}

// The always body @p body, asked from step @p from on, with each step from there on
// that it reads by its number read as the step of its own it is: `o1[3] = 1` as
// `[t != 3] || o1[t] = 1` (pwr_fixed_at_their_step). A conjunct that reads its own
// step too, `o1[t] = i1[t] || (i1[3] = 0 && [t = 3])`, is cut where one of its time
// constraints changes: `([t != 3] || o1[t] = i1[t] || i1[t] = 0) && ([t < 4] ||
// o1[t] = i1[t])`. nullptr when it reads such a step at another one.
template <NodeType node>
static tref named_steps_as_own(tref body, const int_t from) {
	using tau = tree<node>;
	auto named_from = [&](tref fm) {
		trefs named = tau::get(fm).select_top(is_child<node, tau::io_var>);
		std::erase_if(named, [&](tref v) { return !is_io_initial<node>(v)
			|| get_io_time_point<node>(v) < from; });
		return named;
	};
	if (named_from(body).empty()) return body;
	const std::string time = relative_time_var<node>(body);
	auto at = [&](auto build, const int_t n) {
		return build(tau::get(tau::ctnvar, time),
			tau::get_num(static_cast<uint64_t>(n)));
	};
	trefs cs, asked;
	::idni::tau_lang::gather_top_conjuncts<node>(
		pwr_fixed_at_their_step<node>(body, from), cs);
	for (tref c : cs) {
		const trefs named = named_from(c);
		if (named.empty()) {
			asked.push_back(c);
			continue;
		}
		// the first steps of the stretches each constraint is the same on, a
		// named step one of its own
		std::set<int_t> starts{ from };
		auto cut_at = [&](const int_t k) {
			if (k >= from) starts.insert({ k, k + 1 }); };
		for (tref v : named) cut_at(get_io_time_point<node>(v));
		for (tref x : tau::get(c).select_top(is<node, tau::constraint>)) {
			const auto& ctn = tau::get(x);
			cut_at(get_payload_int<node>(ctn[0][0].is(tau::num)
				? ctn[0][0] : ctn[0][1]));
		}
		for (auto it = starts.begin(); it != starts.end(); ++it) {
			const int_t first = *it;
			const auto next = std::next(it);
			const bool ends = next != starts.end();
			const bool one_step = ends && *next == first + 1;
			tref here = asked_at_step<node>(c, first);
			if (tau::get(here).equals_T()) continue;
			subtree_map<node, tref> own;
			for (tref v : named_from(here)) {
				if (!one_step || get_io_time_point<node>(v) != first)
					return nullptr;
				own.emplace(v, io_var_read_at<node>(v,
					pwr_time_of<node>(body, v)));
			}
			if (!own.empty()) here = rewriter::replace<node>(here, own);
			if (one_step) here = build_wff_or<node>(
				at(tau::build_wff_ctn_neq, first), here);
			else {
				if (ends) here = build_wff_or<node>(
					at(tau::build_wff_ctn_gt, *next - 1), here);
				if (first > from) here = build_wff_or<node>(
					at(tau::build_wff_ctn_lt, first), here);
			}
			asked.push_back(here);
		}
	}
	return asked.empty() ? tau::_T() : build_wff_and<node>(asked);
}

// Whether no step from @p from on can keep @p f, a step formula. Its time
// constraints are the same at every step past their numerals: where the normal
// form does not see it, they are decided at each step up to there, if those are
// not many.
template <NodeType node>
static bool holds_at_no_step_from(tref f, const int_t from) {
	using tau = tree<node>;
	auto never = [](tref g) {
		auto n = normalize_non_temp<node>(g);
		return n.has_value() && tau::get(n.value()).equals_F();
	};
	if (never(f)) return true;
	const trefs constraints = tau::get(f).select_top(
		is<node, tau::constraint>);
	if (constraints.empty()) return false;
	int_t last = from;
	for (tref c : constraints) {
		const auto& ctn = tau::get(c);
		const int_t k = ctn[0][0].is(tau::num)
			? get_payload_int<node>(ctn[0][0])
			: get_payload_int<node>(ctn[0][1]);
		last = std::max(last, k + 1);
	}
	if (last - from > 32) return false;
	for (int_t u = from; u <= last; ++u)
		if (!never(asked_at_step<node>(f, u))) return false;
	return true;
}

// The alternatives @p given of a part, of which a step plays the first that
// solves there, as one always statement asked from step @p from on, whose body
// says which plays: `b0 || (!s0 && b1) || ...`, s the inputs and the values
// played `ex o. b` a body has a solution for, o the outputs of the step
// (pwr_exists_current_outputs). As `(G b0) || (G b1)`, the formula of the part
// (part_alts_fm), a game could keep to b1 where the run plays b0. An alternative
// that is never played is left out: one an earlier one follows from, or one after
// those of which one has a solution at every step. What an alternative asks of a
// fixed step from @p from on, as after an update about the next step alone, it
// asks at that step (fixed_steps_asked_until_played, and named_steps_as_own where
// a conjunct reads its own step too). Several alternatives that look back are
// written so where one of them has a solution at every step, whatever was played:
// else a step the statement allows could be one with no way on, which only a plan
// of the whole sees. nullptr then, and when an alternative is no conjunction of
// always statements about steps, reads such a step at another one, or holds hidden
// streams or an uninterpreted constant, or when an s keeps a quantifier.
template <NodeType node>
static tref alternatives_as_one(const htrefs& given, const int_t from) {
	using tau = tree<node>;
	tref one = nullptr, none = nullptr;
	bool looks_back = false, one_solves = false;
	trefs played;
	for (size_t k = 0; k < given.size() && !one_solves; ++k) {
		trefs cs, bodies;
		::idni::tau_lang::gather_top_conjuncts<node>(
			with_constraints_decided_from<node>(
				fixed_steps_asked_until_played<node>(given[k]->get(),
					from, false), from), cs);
		for (tref c : cs) {
			if (tau::get(c).equals_T()) continue;
			if (!tau::get(c).child_is(tau::wff_always)) return nullptr;
			bodies.push_back(tau::trim2(c));
		}
		tref body = bodies.empty() ? tau::_T() : build_wff_and<node>(bodies);
		if (goal_body_nests_temporal<node>(body)
			|| !hidden_prefixes<node>(body).empty()
			|| tau::get(body).find_top(is_uconst<node>)
			|| tau::get(body).find_top(is<node, tau::fwd_shift>))
				return nullptr;
		body = named_steps_as_own<node>(body, from);
		if (!body) return nullptr;
		looks_back = looks_back || std::ranges::any_of(tau::get(body)
			.select_top(is_child<node, tau::io_var>), [](tref v) {
				return is_io_initial<node>(v)
					|| get_io_var_shift<node>(v) != 0; });
		if (std::ranges::any_of(played, [&](tref before) {
			return tau::subtree_equals(before, body)
				|| holds_at_no_step_from<node>(tau::build_wff_and(body,
					build_wff_neg<node>(before)), from); })) continue;
		played.push_back(body);
		one = one ? tau::build_wff_or(one, tau::build_wff_and(none, body))
			: body;
		if (k + 1 == given.size() && !looks_back) break;
		auto solves = pwr_exists_current_outputs<node>(body);
		if (!solves.has_value()) return nullptr;
		auto s = normalize_non_temp<node>(solves.value());
		if (!s.has_value()
			|| tau::get(s.value()).find_top(is_quantifier<node>))
				return nullptr;
		tref not_s = build_wff_neg<node>(s.value());
		none = none ? tau::build_wff_and(none, not_s) : not_s;
		one_solves = holds_at_no_step_from<node>(none, from);
	}
	if (!one || (looks_back && !one_solves && played.size() > 1))
		return nullptr;
	if (auto n = normalize_non_temp<node>(one); n.has_value()) one = n.value();
	return tau::build_wff_always(one);
}

// Whether the obligation of the sometimes statement @p st, issued at a step
// s, can differ from the same statement issued at a later step u, when no
// step from s to u-1 met it (goal_body_at). It cannot when the body nests
// no temporal operator and reads only the step it is taken at, besides
// played values (put in) and time constraints (on the clock of the run):
// then a step from u on is a witness of the one exactly when it is a
// witness of the other. A body that reads an earlier step (t-k) has no
// witness before s+k or u+k respectively; one that reads a fixed step not
// yet played may have a witness before u, decided later.
template <NodeType node>
static bool goal_depends_on_start(tref st) {
	using tau = tree<node>;
	tref body = tau::trim2(st);
	if (goal_body_nests_temporal<node>(body)) return true;
	trefs io_vars = tau::get(body).select_top(
		is_child<node, tau::io_var>);
	if (get_max_shift<node>(io_vars) > 0) return true;
	return std::ranges::any_of(io_vars, [](tref v) {
		return ::idni::tau_lang::is_io_initial<node>(v); });
}

// The body of the sometimes statement @p st taken at step @p j, for a goal
// counting from step @p start: its streams at step j and its time
// constraints evaluated at j. nullptr when the body nests a temporal
// operator, or when j is before @p start or the body reads a step before
// step 0. A goal that starts later came with an update, or was rebuilt by
// one, and reads the steps played before @p start as every statement of an
// update does; one that a stream has no value at is no witness
// (decide_goal_body).
// A lag on a program-set stream starts no goal later (body_max_lookback): the
// compiled complement of a tau value guards its reads of the step before by
// time constraints, and its first step reads the predicted constant instead.
template <NodeType node>
static tref goal_body_at(tref st, int_t j, int_t start) {
	using tau = tree<node>;
	if (j < start) return nullptr;
	tref body = tau::trim2(st);
	if (goal_body_nests_temporal<node>(body)) return nullptr;
	trefs visible;
	for (tref v : tau::get(body).select_top(is_child<node, tau::io_var>))
		if (!is_program_set_stream(get_var_name<node>(v)))
			visible.push_back(v);
	if (get_max_shift<node>(visible) > j) return nullptr;
	// the time constraints first: a read that one of them rules out at
	// step j is gone, and is not taken for a value never played
	subtree_map<node, tref> ctns;
	for (tref c : tau::get(body).select_top(is_child<node, tau::constraint>))
		ctns.emplace(c, ctn_holds_at<node>(tau::get(c).first(), j)
			? tau::_T() : tau::_F());
	if (!ctns.empty()) {
		use_hooks_guard<node> hooks_on(true);
		body = rewriter::replace<node>(body, ctns);
	}
	auto at = fm_at_time_point<node>(body, tau::get(body).select_top(
		is_child<node, tau::io_var>), j);
	return at.has_value() ? at.value() : nullptr;
}

// What a goal body taken at a step (goal_body_at) says after step @p j,
// with the values of @p memory put in: met (it normalizes to T), waiting
// (it still reads a stream at a fixed step after j, played later) or not
// met.
enum class goal_verdict { met, waiting, not_met };

template <NodeType node>
static std::pair<goal_verdict, tref> decide_goal_body(tref fm, int_t j,
	const assignment<node>& memory)
{
	using tau = tree<node>;
	fm = rewriter::replace<node>(fm, memory);
	trefs left = tau::get(fm).select_top(is_child<node, tau::io_var>);
	if (left.empty()) {
		auto n = normalize_non_temp<node>(fm);
		return { n.has_value() && n.value()
			&& tau::get(n.value()).equals_T()
				? goal_verdict::met : goal_verdict::not_met, fm };
	}
	// A stream at a fixed later step is played later; any other value
	// missing from memory never comes.
	for (tref v : left)
		if (::idni::tau_lang::is_io_initial<node>(v)
			&& ::idni::tau_lang::get_io_time_point<node>(v) > j)
				return { goal_verdict::waiting, fm };
	return { goal_verdict::not_met, fm };
}

/** @internal @copydoc interpreter::part_goal_start @endinternal */
template <NodeType node>
int_t interpreter<node>::part_goal_start(size_t i) const {
	return i < part_goal_start_.size() ? part_goal_start_[i] : 0;
}

/** @internal @copydoc interpreter::part_steps_of @endinternal */
template <NodeType node>
typename interpreter<node>::part_steps interpreter<node>::part_steps_of(
	size_t i) const
{
	if (i < part_steps_.size()) return part_steps_[i];
	// a part of the first build, asked at each step alone or from the
	// deepest look back of any on
	const bool alone = i < ubt_ctn.size() && !ubt_ctn[i].empty()
		&& std::ranges::all_of(ubt_ctn[i], [&](const htref& h) {
			return own_step_ctns_.contains(h->get()); });
	return part_steps{ alone ? 0 : formula_time_point, false,
		formula_time_point };
}

/** @internal @copydoc interpreter::running_part_of @endinternal */
template <NodeType node>
std::optional<size_t> interpreter<node>::running_part_of(
	const htrefs& ctn) const
{
	for (size_t k = 0; k < ubt_ctn.size(); ++k)
		if (std::ranges::equal(ctn, ubt_ctn[k], {},
			[](const htref& h) { return h->get(); },
			[](const htref& h) { return h->get(); }))
				return k;
	return std::nullopt;
}

/** @internal @copydoc interpreter::part_goal_start_of @endinternal */
template <NodeType node>
int_t interpreter<node>::part_goal_start_of(const htrefs& ctn) const {
	const auto k = running_part_of(ctn);
	return k ? part_goal_start(*k) : time_point;
}

/** @internal @copydoc interpreter::whole_from_of @endinternal */
template <NodeType node>
int_t interpreter<node>::whole_from_of(const htrefs& ctn, int_t warm_up) const {
	int_t reach = warm_up;
	for (const htref& h : ctn) reach = std::max(reach, get_max_shift<node>(
		tau::get(h->get()).select_top(is_child<node, tau::io_var>)));
	return run_reach(time_point, reach);
}

/** @internal @copydoc interpreter::running_goals @endinternal */
template <NodeType node>
std::vector<std::pair<tref, int_t>> interpreter<node>::running_goals() const {
	std::vector<std::pair<tref, int_t>> goals;
	auto add = [&](tref fm, int_t start) {
		trefs cs;
		::idni::tau_lang::gather_top_conjuncts<node>(fm, cs);
		// a disjunction is met by a goal it leaves the choice of
		for (tref c : cs) for (tref goal : get_dnf_wff_clauses<node>(c)) {
			if (!tau::get(goal).child_is(tau::wff_sometimes)) continue;
			std::pair<tref, int_t> g{ goal, start };
			if (std::ranges::find(goals, g) == goals.end())
				goals.push_back(g);
		}
	};
	if (auto dg = std::dynamic_pointer_cast<data_game_step_provider<node>>(
		provider_))
	{
		if (dg->spec) add(dg->spec->get(), dg->offset);
		return goals;
	}
	if (auto comp = std::dynamic_pointer_cast<
		composite_step_provider<node>>(provider_))
	{
		for (const auto& part : comp->parts)
			if (part && part->spec) add(part->spec->get(), part->offset);
		return goals;
	}
	for (size_t i = 0; i < original_spec.size(); ++i)
		for (const htref& alt : original_spec[i].first)
			add(alt->get(), part_goal_start(i));
	return goals;
}

/** @internal @copydoc interpreter::sync_goal_records @endinternal */
template <NodeType node>
void interpreter<node>::sync_goal_records() {
	std::vector<goal_record> kept;
	for (const auto& running : running_goals()) {
		const tref goal = running.first;
		const int_t start = running.second;
		// a record moved into `kept` above has no goal any more
		auto it = std::ranges::find_if(goal_records_,
			[&](const goal_record& g) {
				return g.goal && g.goal->get() == goal
					&& g.start == start; });
		if (it != goal_records_.end()) kept.push_back(std::move(*it));
		else kept.push_back({ tree<node>::geth(goal), start, false, {} });
	}
	goal_records_ = std::move(kept);
}

/** @internal @copydoc interpreter::goal_fulfilled @endinternal */
template <NodeType node>
bool interpreter<node>::goal_fulfilled(tref st, int_t start) const {
	for (const goal_record& g : goal_records_)
		if (g.met && g.goal && g.goal->get() == st && g.start == start)
			return true;
	return false;
}

/** @internal @copydoc interpreter::record_fulfilled_goals @endinternal */
template <NodeType node>
void interpreter<node>::record_fulfilled_goals(int_t completed_time_point) {
	const int_t j = completed_time_point;
	sync_goal_records();
	for (goal_record& g : goal_records_) {
		if (g.met) continue;
		// first the bodies that waited for a value played now
		std::vector<htref> still;
		for (const htref& w : g.waiting) {
			auto [verdict, fm] = ::idni::tau_lang::
				decide_goal_body<node>(w->get(), j, memory);
			if (verdict == goal_verdict::met) { g.met = true; break; }
			if (verdict == goal_verdict::waiting)
				still.push_back(tree<node>::geth(fm));
		}
		if (!g.met) {
			if (tref at = ::idni::tau_lang::goal_body_at<node>(
				g.goal->get(), j, g.start))
			{
				const auto decided = ::idni::tau_lang::
					decide_goal_body<node>(at, j, memory);
				const tref fm = decided.second;
				if (decided.first == goal_verdict::met) g.met = true;
				else if (decided.first == goal_verdict::waiting
					&& std::ranges::none_of(still,
						[&](const htref& h) {
							return h->get() == fm; }))
					still.push_back(tree<node>::geth(fm));
			}
		}
		if (g.met) {
			g.waiting.clear();
			LOG_DEBUG << "Goal met by step " << j << ": "
				<< LOG_FM(g.goal->get());
		} else g.waiting = std::move(still);
	}
}

/** @internal @copydoc interpreter::drop_fulfilled_goals @endinternal */
template <NodeType node>
tref interpreter<node>::drop_fulfilled_goals(tref alt, int_t start) const {
	if (std::ranges::none_of(goal_records_,
		[](const goal_record& g) { return g.met; })) return alt;
	trefs conjuncts, kept;
	::idni::tau_lang::gather_top_conjuncts<node>(alt, conjuncts);
	bool dropped = false;
	for (tref c : conjuncts) {
		if (std::ranges::any_of(get_dnf_wff_clauses<node>(c), [&](tref g) {
			return tau::get(g).child_is(tau::wff_sometimes)
				&& goal_fulfilled(g, start); }))
		{
			LOG_DEBUG << "Goal already met, dropped before the "
				"revision: " << LOG_FM(c);
			dropped = true;
			continue;
		}
		kept.push_back(c);
	}
	if (!dropped) return alt;
	return kept.empty() ? tau::_T() : build_wff_and<node>(kept);
}

/** @internal @copydoc interpreter::choose_constant_at_first_sight @endinternal */
template <NodeType node>
result<bool> interpreter<node>::choose_constant_at_first_sight(tref var) {
	using tau = tree<node>;
	result<bool> r;
	// NOT DECIDED YET: a constant the run meets first in an input
	// is chosen there, once, by choose_constant_values with no condition
	// (its typed default), and kept. This is the one place that choice
	// is made.
	TAU_TRY(auto brought, choose_constant_values<node>(tau::_T(),
		trefs{ tau::get(var).is(tau::bf) ? var : tau::get(tau::bf, var) }));
	for (const auto& cv : brought) constants_.push_back(cv);
	if (brought.empty()) return r.with_value(false);
	tref u = tau::get(var).find_top(is_uconst<node>);
	const std::string name = u ? tau::get(u).get_string() : std::string{};
	if (std::ranges::find(constant_order_, name) == constant_order_.end())
		constant_order_.push_back(name);
	LOG_INFO << "An input names an uninterpreted constant the run has not "
		"chosen; it is chosen now and kept:";
	print_chosen_constants<node>(brought, constant_order_);
	return r.with_value(true);
}

/** @internal @copydoc interpreter::value_text_constant @endinternal */
template <NodeType node>
result<bool> interpreter<node>::value_text_constant(tref c) {
	using tau = tree<node>;
	result<bool> r;
	tref u = tau::get(c).find_top(is_uconst<node>);
	if (!u) return r.with_value(false);
	const std::string name = tau::get(u).get_string();
	// one with a value already, of any type
	if (std::ranges::any_of(constants_, [&](const auto& cv) {
		tref k = tau::get(cv.first->get()).find_top(is_uconst<node>);
		return k && tau::get(k).get_string() == name; }))
		return r.with_value(false);
	// the constant as the run's text types it
	for (const htref& h : text_constants_) {
		tref k = tau::get(h->get()).find_top(is_uconst<node>);
		if (!k || tau::get(k).get_string() != name) continue;
		TAU_TRY(bool chosen, choose_constant_at_first_sight(h->get()));
		return r.with_value(chosen);
	}
	return r.with_value(false);
}

// The value of the type error for the constant @p c, which @p where types
// otherwise than the run, whose type for it is @p running:
// `<:c>:tau in the update, <:c>:sbf in the run`.
template <NodeType node>
std::string constant_types_text(tref c, size_t running,
	std::string_view where)
{
	auto type_name = [](size_t t) {
		auto n = get_ba_type_name<node>(t);
		return n.has_value() ? n.value() : std::string("none");
	};
	const auto [name, type] = uconst_name_and_type<node>(c);
	const std::string text = constant_text<node>(name);
	return text + type_name(type) + " in " + std::string(where) + ", "
		+ text + type_name(running) + " in the run";
}

/** @internal @copydoc interpreter::read_input_constants @endinternal */
template <NodeType node>
result<tref> interpreter<node>::read_input_constants(tref value) {
	using tau = tree<node>;
	result<tref> r;
	// A named point (`c` or `{c}:qlt` of a qlt stream) is the constant of
	// its name, one value in the run (README, type qlt): the input is the
	// value the run has chosen for it.
	if (tref point = named_point_of<node>(value))
		return named_point_value(point);
	if (!value || !tau::get(value).find_top([](tref n) {
		return tau::get(n).is_ba_constant(); }))
		return r.with_value(value);
	// a value read() built from the text of the input, with the run's
	// values in it already: its text as written is kept beside it
	for (const auto& [from_text, written] : inputs_from_text_)
		if (tau::subtree_equals(from_text->get(), value)) {
			if (tref m = unpack_tau_constant<node>(value))
				inputs_as_written_.emplace_back(tau::geth(m), written);
			return r.with_value(value);
		}
	// The checks below repeat check_input_constants on the value, for a
	// caller that hands step() its values without their text.
	// the constants the value names, inside its blocks too, in the order
	// of its text
	trefs named = constants_deep<node>(value);
	{
		const std::string text = TAU_TO_STR(value);
		auto key = [&](tref c) {
			tref u = tau::get(c).find_top(is_uconst<node>);
			const std::string n = u ? tau::get(u).get_string() : "";
			return std::pair{ text_position<node>(text,
				constant_text<node>(n)), n };
		};
		std::ranges::stable_sort(named, [&](tref x, tref y) {
			return key(x) < key(y); });
	}
	for (tref c : named) {
		const assignment<node> chosen = chosen_constants();
		if (std::ranges::any_of(chosen, [&](const auto& kv) {
			return tau::subtree_equals(kv.first, c); })) continue;
		tref u = tau::get(c).find_top(is_uconst<node>);
		const std::string name = u ? tau::get(u).get_string() : "";
		// A name is one constant of one type: an input that names a
		// constant of the run with another type is refused (one without
		// an annotation gets the default type tau).
		if (auto k = std::ranges::find_if(chosen, [&](const auto& kv) {
			return uconst_name_and_type<node>(kv.first).first == name; });
			k != chosen.end())
			return r.with_error(code::type_error,
				"the input names an uninterpreted constant the run has "
				"chosen, with another type than the run's; annotate the "
				"constant in the input with its type",
				{{label::value, constant_types_text<node>(c,
					uconst_name_and_type<node>(k->first).second,
					"the input")}});
		// A name of the run's text the run has no value for: no part of
		// the specification reads it (every constant a part reads is
		// chosen at setup), so it takes its type's default now, as setup
		// gives a constant no part constrains (value_text_constant).
		TAU_TRY(bool valued, value_text_constant(c));
		if (valued) continue;
		if (std::ranges::find(constant_order_, name)
			!= constant_order_.end())
			return r.with_error(code::unsupported_operation,
				"the input names an uninterpreted constant the "
				"specification reads, and the run has no value for it; "
				"the input is refused",
				{{label::value, TAU_TO_STR(c)}});
		// A name neither the run nor its specification has: devel reads
		// it as written, a label of the input, and 53 cases of the suites
		// pin that (inputs `<:x> = 0`, `<:y> = 0` copied as distinct
		// values). Choosing it here (choose_constant_at_first_sight, kept
		// until the rule is settled) would read them all as T. Until it
		// is settled, it is left as written.
		continue;
	}
	tref read = read_chosen_constants_deep<node>(value, chosen_constants());
	// the input as written, kept beside it: an update read at the run's
	// values can lose a stream it names, which the run keeps
	// (inputs_as_written_, plan_update)
	if (read != value) {
		tref m_read = unpack_tau_constant<node>(read);
		// a value the run's values make false is built as the bare 0,
		// no `{ }` block: it is the formula F
		if (!m_read && tau::get(read).equals_0()) m_read = tau::_F();
		tref m_value = unpack_tau_constant<node>(value);
		if (m_read && m_value) inputs_as_written_.emplace_back(
			tau::geth(m_read), tau::geth(m_value));
	}
	// the input's text as written, kept for the run (input_text_of): an
	// update the run reads takes the order of its values from it. Not
	// among inputs_as_written_, whose fallback gives an update the
	// streams of every input of its step.
	for (const auto& [built, text] : inputs_texts_) {
		if (!tau::subtree_equals(built->get(), value)) continue;
		tref m = unpack_tau_constant<node>(read);
		if (!m && tau::get(read).equals_0()) m = tau::_F();
		if (!m) break;
		// An input read again as the same formula from the same text
		// adds nothing (input_texts_of finds the first such pair): kept
		// once, so a run that reads the same input at every step does
		// not grow this list, nor the scan of every update, with its
		// length.
		if (std::ranges::none_of(run_input_texts_, [&](const auto& kept) {
			return tau::subtree_equals(kept.first->get(), m)
				&& tau::subtree_equals(kept.second->get(), text->get());
		})) run_input_texts_.emplace_back(tau::geth(m), text);
		break;
	}
	return r.with_value(read);
}

/** @internal @copydoc interpreter::input_texts_of @endinternal */
template <NodeType node>
trefs interpreter<node>::input_texts_of(tref fm) const {
	using tau = tree<node>;
	if (!fm) return {};
	for (const auto& [read, text] : run_input_texts_)
		if (tau::subtree_equals(read->get(), fm)) return { text->get() };
	// The update reaches here through the update stream: the value the
	// step wrote to u, which the solver built again (its parts in another
	// order, an always around them), so not the tree of the input it came
	// from. The input it came from has the same comparisons: the same kind
	// of atom over the same streams and constants, as many times. The
	// latest such input read is taken. (Taking every input that names one
	// of its constants let another input's text decide the order of its
	// values.)
	using shape = std::tuple<size_t, std::vector<std::string>,
		std::vector<std::string>>;
	auto shapes = [](tref f) {
		std::vector<shape> out;
		for (tref a : tau::get(f).select_all(is_atomic_fm<node>)) {
			std::vector<std::string> streams, consts;
			for (tref v : tau::get(a).select_all(
				is_child<node, tau::io_var>))
				streams.push_back(get_var_name<node>(v));
			for (tref u : tau::get(a).select_all(is_uconst<node>))
				consts.push_back(tau::get(u).get_string());
			std::ranges::sort(streams);
			std::ranges::sort(consts);
			out.emplace_back((size_t) tau::get(a).value.nt,
				std::move(streams), std::move(consts));
		}
		std::ranges::sort(out);
		return out;
	};
	if (const auto fm_shapes = shapes(fm); !fm_shapes.empty())
		for (auto it = run_input_texts_.rbegin();
			it != run_input_texts_.rend(); ++it)
			if (shapes(it->first->get()) == fm_shapes) {
				LOG_DEBUG << "The update's text: the input "
					<< LOG_FM(it->first->get());
				return { it->second->get() };
			}
	// A comparison the solver wrote through another one (`<:e> != <:d>`
	// beside `o3[t] = <:d>` as `o3[t] != <:e>`) matches no input: the update
	// then came from the rules offered on the inputs u read at its step.
	const auto reads = update_carrying_reads<node>(current_spec_fm(),
		time_point - 1);
	trefs carried;
	for (const offered_rule& o : offered_rules) {
		if (!reads.contains({ o.stream, o.step })) continue;
		tref m = unpack_tau_constant<node>(o.value->get());
		if (!m) continue;
		for (const auto& [read, text] : run_input_texts_)
			if (tau::subtree_equals(read->get(), m)) {
				carried.push_back(text->get());
				break;
			}
	}
	if (!carried.empty()) return carried;
	LOG_DEBUG << "No input has the comparisons of the update "
		<< LOG_FM(fm) << "; its constants take the order of the inputs "
		"that name them";
	// An update built from several inputs: the inputs that name one of its
	// constants are its sources, in the order they were read.
	std::set<std::string> names;
	for (tref u : tau::get(fm).select_all(is_uconst<node>))
		names.insert(tau::get(u).get_string());
	trefs out;
	if (names.empty()) return out;
	for (const auto& [_, text] : run_input_texts_)
		if (tau::get(text->get()).find_top([&](tref n) {
			return is_uconst<node>(n)
				&& names.contains(tau::get(n).get_string()); }))
			out.push_back(text->get());
	return out;
}

template <NodeType node>
static std::pair<std::string, size_t> uconst_name_and_type(tref n);

/** @internal @copydoc interpreter::check_input_constants @endinternal */
template <NodeType node>
result<bool> interpreter<node>::check_input_constants(tref as_written) const
{
	result<bool> r;
	if (!as_written) return r.with_value(true);
	const assignment<node> chosen = chosen_constants();
	for (tref c : constants_deep<node>(as_written)) {
		const auto [name, type] = uconst_name_and_type<node>(c);
		if (name.empty()) continue;
		bool same = false;
		std::optional<size_t> other;
		for (const auto& [k, _] : chosen) {
			const auto [kname, ktype] = uconst_name_and_type<node>(k);
			if (kname != name) continue;
			if (ktype == type) same = true;
			else other = ktype;
		}
		if (same) continue;
		if (other) return r.with_error(code::type_error,
			"the input names an uninterpreted constant the run has "
			"chosen, with another type than the run's; annotate the "
			"constant in the input with its type",
			{{label::value, constant_types_text<node>(c, *other,
				"the input")}});
		if (std::ranges::find(constant_order_, name)
			!= constant_order_.end())
			return r.with_error(code::unsupported_operation,
				"the input names an uninterpreted constant the "
				"specification reads, and the run has no value for it; "
				"the input is refused",
				{{label::value, TAU_TO_STR(c)}});
	}
	return r.with_value(true);
}

/** @internal @copydoc interpreter::named_point_value @endinternal */
template <NodeType node>
result<tref> interpreter<node>::named_point_value(tref point) const {
	result<tref> r;
	const auto key = uconst_name_and_type<node>(point);
	if (key.first.empty()) return r.with_error(code::internal_error,
		"a named point is no uninterpreted constant",
		{{label::value, TAU_TO_STR(point)}});
	// A name is one constant of one type, with one value in the run.
	bool other = false;
	for (const auto& [c, v] : constants_) {
		const auto [name, type] = uconst_name_and_type<node>(c->get());
		if (name != key.first) continue;
		if (type == key.second) return r.with_value(v->get());
		other = true;
	}
	if (other) return r.with_error(code::type_error,
		"the named point is an uninterpreted constant the run has with "
		"another type; a name is one constant of one type",
		{{label::value, TAU_TO_STR(point)}});
	// As for a tau input that names such a constant (read_input_constants):
	// a value chosen now could contradict what the run accepted.
	if (std::ranges::find(constant_order_, key.first)
		!= constant_order_.end())
		return r.with_error(code::unsupported_operation,
			"the named point is an uninterpreted constant the "
			"specification reads, and the run has no value for it",
			{{label::value, TAU_TO_STR(point)}});
	// A name the run has no constant of is not chosen here: whether a run
	// gives such a name a value when it first meets it is not settled
	// (choose_constant_at_first_sight), and a qlt value is one rational,
	// so the name cannot stay a label as in a tau input either.
	return r.with_error(code::invalid_argument,
		"the named point is no uninterpreted constant of the run; a run "
		"reads a named point at the value it has chosen for the constant "
		"of its name",
		{{label::value, TAU_TO_STR(point)}});
}

/** @internal @copydoc interpreter::check_stream_types @endinternal */
template <NodeType node>
result<bool> interpreter<node>::check_stream_types(tref typed,
	std::string_view where, const std::set<std::string>* only) const
{
	result<bool> r;
	auto type_name = [](size_t t) {
		auto n = get_ba_type_name<node>(t);
		return n.has_value() ? n.value() : std::string("none");
	};
	for (tref v : tau::get(typed).select_top(is_child<node, tau::io_var>)) {
		const size_t type = tau::get(v).get_ba_type();
		const size_t running = ctx.type_of(v);
		if (type == 0 || running == 0 || running == type) continue;
		const std::string name = get_var_name<node>(v);
		if (only && !only->contains(name)) continue;
		return r.with_error(code::type_error,
			"a stream has another type than the run gives it; annotate "
			"the stream with the run's type",
			{{label::value, name + type_name(type) + " in "
				+ std::string(where) + ", " + name + type_name(running)
				+ " in the run"}});
	}
	return r.with_value(true);
}

/** @internal @copydoc interpreter::check_input_stream_types @endinternal */
template <NodeType node>
result<bool> interpreter<node>::check_input_stream_types(
	const std::string& line, size_t type) const
{
	result<bool> r;
	if constexpr (pack_has_tau_ba_v<node>) {
		// a stream is written with its position in brackets
		if (!is_tau_type<node>(type)
			|| line.find('[') == std::string::npos)
			return r.with_value(true);
		// `{ v }:tau` is the value v
		auto braced = split_braced_constant(line);
		tref as_written = nullptr;
		typename tau::get_options opts{
			.parse = { .start = tau::spec_multiline },
			.reget_with_hooks = false,
			.definition_heads =
				definitions<node>::instance().get_definition_heads(),
			.as_written = &as_written };
		// The line has been read as a value of the stream already, and
		// that reading reports what is wrong with it: a line that is not
		// typed by itself has nothing more to check.
		auto typed = tau::get(braced ? braced->first : line, opts);
		if (!typed.has_value() || !typed.value()) {
			LOG_DEBUG << "Input not typed by itself, its streams are not "
				"checked: " << line;
			return r.with_value(true);
		}
		// One namespace of streams: a stream the line names without a
		// type anywhere is the run's stream, of the run's type, which
		// the reading of the value gave it (parse_tau); only a stream
		// the line annotates can name another type.
		std::set<std::string> annotated;
		if (as_written)
			for (tref v : tau::get(as_written).select_all([](tref x) {
				const auto& t = tau::get(x);
				return t.is(tau::variable) && t.child_is(tau::io_var); }))
				for (tref c : tau::get(v).children())
					if (tau::get(c).is(tau::typed))
						annotated.insert(get_var_name<node>(v));
		return check_stream_types(typed.value(), "the input",
			as_written ? &annotated : nullptr);
	}
	return r.with_value(true);
}

/** @internal @copydoc interpreter::held_constant_names @endinternal */
template <NodeType node>
std::vector<std::string> interpreter<node>::held_constant_names() const {
	std::vector<std::string> names = constant_order_;
	for (const auto& [c, _] : constants_)
		if (std::string name = uconst_name_and_type<node>(c->get()).first;
			!name.empty() && std::ranges::find(names, name) == names.end())
				names.push_back(std::move(name));
	return names;
}

/** @internal @copydoc interpreter::with_conditions_on_constants @endinternal */
template <NodeType node>
result<tref> interpreter<node>::with_conditions_on_constants(tref fm) const {
	using tau = tree<node>;
	result<tref> r;
	const std::vector<std::string> names
		= constants_not_held<node>(fm, held_constant_names());
	if (names.empty()) return r.with_value(fm);
	// Decided as outside a run: in a step the names are free in each
	// comparison, and two comparisons could read two values of one.
	run_values_lift outside;
	report before = take_pending_report();
	// A comparison or a quantified formula without a stream, a step or a
	// call has one truth value for the whole run, a condition on its names.
	auto has_one_truth = [](tref n) {
		const auto& t = tau::get(n);
		return (is_atomic_fm<node>(n) || (t.is(tau::wff)
				&& (t.child_is(tau::wff_ex) || t.child_is(tau::wff_all))))
			&& !t.find_top([](tref m) {
				const auto& x = tau::get(m);
				return is_io_var<node>(m) || is_temporal_quantifier<node>(m)
					|| x.is(tau::wff_once) || x.is(tau::wff_historically)
					|| x.is(tau::constraint) || x.is(tau::ref)
					|| x.is(tau::capture); })
			&& std::ranges::all_of(get_free_vars<node>(n), [](tref v) {
				return tau::get(v).child_is(tau::uconst_name); });
	};
	// a part whose condition is not given
	tref undecided = nullptr;
	auto read = [&](const auto& self, tref f) -> tref {
		if (undecided || !block_reading_constant<node>(f, &names)) return f;
		subtree_map<node, tref> changes;
		for (tref part : tau::get(f).select_top(has_one_truth)) {
			if (!block_reading_constant<node>(part, &names)) continue;
			auto condition = normalize_non_temp<node>(part);
			if (!condition.has_value() || block_reading_constant<node>(
				condition.value(), &names))
			{
				undecided = part;
				note_pending_failure(std::move(condition));
				return f;
			}
			changes.emplace(part, condition.value());
		}
		if (!changes.empty()) f = rewriter::replace<node>(f, changes);
		changes.clear();
		// a value is read as the formula that it is, at any depth
		for (tref b : tau::get(f).select_top(is_child<node, tau::ba_constant>))
			if (tref v = map_value_formulas<node>(b, [&](tref g) {
				return self(self, g); }); v != b) changes.emplace(b, v);
		return changes.empty() ? f : rewriter::replace<node>(f, changes);
	};
	tref given = read(read, fm);
	report during = take_pending_report();
	note_pending_report(std::move(before));
	if (!undecided) return r.with_value(given);
	r.append(std::move(during));
	return r.with_error(code::unsupported_operation, "the condition that a "
		"comparison of values places on an uninterpreted constant the run "
		"does not hold could not be given",
		{{label::value, truncate_for_message(TAU_TO_STR(undecided))}});
}

/** @internal @copydoc interpreter::input_with_definitions @endinternal */
template <NodeType node>
result<typename node::constant_with_type>
	interpreter<node>::input_with_definitions(const std::string& line,
		typename node::constant_with_type c) const
{
	using tau = tree<node>;
	result<typename node::constant_with_type> r;
	if constexpr (pack_has_tau_ba_v<node>) {
		tref main = node::ba::unpack_tau_ba(c.first);
		if (registered_definitions.empty() || !main
			|| !tau::get(main).find_top(is<node, tau::ref>))
				return r.with_value(std::move(c));
		// The value read again from its text, with its own definitions,
		// which registered_definitions_called leaves to it. The line was
		// read as a value already, and that reading reports what is wrong
		// with it: a text that does not read again is kept as it was.
		auto braced = split_braced_constant(line);
		const std::string text = braced ? braced->first : line;
		// What reads ahead, in the text or in a body it calls, is delayed
		// as the text of a value is.
		tau_constant_shift_scope value_shift(false);
		tau_spec<node> spec;
		spec.no_implicit_always_warning();
		if (!spec.parse(text)) return r.with_value(std::move(c));
		auto read = spec.get();
		if (!read.has_value() || !read.value())
			return r.with_value(std::move(c));
		tref root = read.value();
		if (tau::get(root).is(tau::start)
			&& tau::get(root).child_is(tau::spec))
				root = tau::get(root).first();
		const rewriter::rules called = registered_definitions_called<node>(
			root, registered_definitions);
		if (called.empty()) return r.with_value(std::move(c));
		// Joined to the value as its definitions, an untyped registered
		// head is typed with the calls, as a spec types its own
		// definitions (join_registered_definitions).
		tau_spec<node> with_called;
		with_called.no_implicit_always_warning();
		if (!with_called.parse(text)) return r.with_value(std::move(c));
		for (const auto& [head, body] : called)
			with_called.add(tau::get(tau::rec_relation, head->get(),
				body->get()));
		TAU_TRY(auto joined, with_called.get_nso_rr());
		// An indexed definition reaches its base case only when the hooks
		// fold the offset of each call (is_tau_closed).
		use_hooks_guard<node> hooks_on(true);
		TAU_TRY(tref applied, nso_rr_apply<node>(joined));
		if (auto packed = node::ba::pack_tau_ba(applied))
			return r.with_value(typename node::constant_with_type{
				std::move(*packed), c.second });
	}
	return r.with_value(std::move(c));
}

/** @internal @copydoc interpreter::input_definitions_at_the_values @endinternal */
template <NodeType node>
tref interpreter<node>::input_definitions_at_the_values(tref as_written,
	size_t type) const
{
	using tau = tree<node>;
	if constexpr (pack_has_tau_ba_v<node>) {
		const assignment<node> chosen = chosen_constants();
		if (!as_written || chosen.empty()) return nullptr;
		auto is_chosen = [&](tref c) {
			return std::ranges::any_of(chosen, [&](const auto& kv) {
				return tau::subtree_equals(kv.first, c); });
		};
		bool in_definition = false;
		for (tref def : tau::get(as_written).select_all(
			is<node, tau::rec_relation>))
			for (tref c : constants_deep<node>(def))
				if (is_chosen(c)) in_definition = true;
		std::vector<std::string> names;
		for (const auto& [c, _] : chosen)
			if (tref u = tau::get(c).find_top(is_uconst<node>))
				names.push_back(tau::get(u).get_string());
		// a `{ }` block that reads a chosen constant
		const bool in_block = block_reading_constant<node>(as_written,
			&names) != nullptr;
		// a definition of the session the input calls that reads one
		const bool in_session = constant_through_a_definition<node>(
			as_written, nullptr, names) != nullptr;
		if (!in_definition && !in_block && !in_session) return nullptr;
		// it reads ahead as the text of the value does (parse_tau,
		// input_with_definitions)
		tau_constant_shift_scope value_shift(false);
		tau_spec<node> at_values;
		if (!at_values.add(read_chosen_constants_deep<node>(as_written,
			chosen))) return nullptr;
		// The definitions of the session the input calls, each body at the
		// run's values, are typed and classified with it, as those of an
		// input that reads no constant are (input_with_definitions).
		if (in_session)
			for (const auto& [head, body] : registered_definitions_called<
				node>(as_written,
					definitions<node>::instance().get_sym_defs()))
				if (!at_values.add(tau::get(tau::rec_relation,
					head->get(), read_chosen_constants_deep<node>(
						body->get(), chosen)))) return nullptr;
		auto joined = at_values.get_nso_rr();
		if (!joined.has_value()) return nullptr;
		auto applied = nso_rr_apply<node>(joined.value());
		if (!applied.has_value() || !applied.value()) return nullptr;
		const tref value = read_chosen_constants_deep<node>(
			applied.value(), chosen);
		// A call left would be expanded later with the constant free: one
		// inside a `{ }` block, or of an indexed definition of the session
		// when the input defines another index of it. The caller refuses it.
		if (in_session && constant_through_a_definition<node>(value,
			nullptr, names)) return nullptr;
		auto packed = node::ba::pack_tau_ba(value);
		if (!packed) return nullptr;
		return build_bf_ba_constant<node>(*packed, type);
	}
	return nullptr;
}

/** @internal @copydoc interpreter::input_false_at_the_values @endinternal */
template <NodeType node>
tref interpreter<node>::input_false_at_the_values() const {
	using tau = tree<node>;
	for (const auto& [read, written] : inputs_as_written_)
		if (tau::get(read->get()).equals_F()
			&& tau::get(written->get()).find_top(
				is_child<node, tau::io_var>)) return written->get();
	return nullptr;
}

template <NodeType node>
tref interpreter<node>::input_as_written(tref fm) const {
	for (const auto& [read, written] : inputs_as_written_)
		if (tree<node>::subtree_equals(read->get(), fm))
			return written->get();
	// The update reaches here through the update stream, which may give
	// it in another but equal form: the inputs of this step as written,
	// all of them, name its streams.
	if (inputs_as_written_.empty()) return nullptr;
	trefs all;
	for (const auto& [_, written] : inputs_as_written_)
		all.push_back(written->get());
	return build_wff_and<node>(all);
}

/** @internal @copydoc interpreter::keep_run_streams @endinternal */
template <NodeType node>
void interpreter<node>::keep_run_streams(subtree_map<node, size_t>& outs,
	subtree_map<node, size_t>& ins) const
{
	// a console stream has no source: its id is the one of its context
	for (const auto& [v, _] : outputs)
		if (auto it = ctx.outputs.find(v); it != ctx.outputs.end())
			outs.emplace(v, it->second);
	for (const auto& [v, _] : inputs)
		if (auto it = ctx.inputs.find(v); it != ctx.inputs.end())
			ins.emplace(v, it->second);
}

// The name and type of an uninterpreted constant, given as a `bf` over it
// or as its variable; an empty name for anything else.
template <NodeType node>
static std::pair<std::string, size_t> uconst_name_and_type(tref n) {
	using tau = tree<node>;
	tref var = tau::get(n).is(tau::bf) ? tau::trim(n) : n;
	if (!var) return {};
	tref u = tau::get(var).find_top(is_uconst<node>);
	if (!u) return {};
	return { tau::get(u).get_string(), tau::get(var).get_ba_type() };
}

// The constants of @p fm that have the name of one the run has chosen
// (@p chosen) but another type, each with the type the run gave it. A name
// is one constant of one type: in one specification such a pair is a type
// error. An update gives a constant whose type it does not determine the
// default type, so this is how such a constant shows.
template <NodeType node>
static std::vector<std::pair<tref, size_t>> constants_of_other_type(
	tref fm, const assignment<node>& chosen)
{
	using tau = tree<node>;
	std::vector<std::pair<tref, size_t>> other;
	if (chosen.empty()) return other;
	auto is_constant = [](tref n) {
		const auto& t = tau::get(n);
		return t.is(tau::bf) && t.child_is(tau::variable)
			&& tau::get(tau::trim(n)).child_is(tau::uconst_name);
	};
	for (tref c : tau::get(fm).select_all(is_constant)) {
		const auto [name, type] = uconst_name_and_type<node>(c);
		if (name.empty()) continue;
		std::optional<size_t> same_name, same_type;
		for (const auto& [k, _] : chosen) {
			const auto [kname, ktype] = uconst_name_and_type<node>(k);
			if (kname != name) continue;
			if (ktype == type) same_type = ktype;
			else same_name = ktype;
		}
		if (same_name && !same_type
			&& std::ranges::none_of(other, [&](const auto& o) {
				return tau::subtree_equals(o.first, c); }))
			other.emplace_back(c, *same_name);
	}
	return other;
}

// The line an update gets for a constant it reads at the value the run
// chose.
template <NodeType node>
static void report_read_constants(auto& r,
	const std::vector<std::pair<tref, tref>>& read)
{
	for (const auto& [c, v] : read)
		r.info("the update reads an uninterpreted constant the run has "
			"chosen; a constant is one value for the whole run, so "
			"the update is read with that value",
			{{label::value, TAU_TO_STR(c) + " = " + TAU_TO_STR(v)}});
}

// Whether the body of an always or a sometimes statement of @p fm holds
// another always or sometimes: transform_to_execution refuses such a
// clause, so the clause loop of plan_update has no continuation for it and
// only the data game plays it.
template <NodeType node>
bool nests_always_or_sometimes(tref fm) {
	using tau = tree<node>;
	auto is_aw_or_st = [](tref n) {
		return is_child<node>(n, tau::wff_always)
			|| is_child<node>(n, tau::wff_sometimes);
	};
	for (tref s : tau::get(fm).select_top(is_aw_or_st))
		if (tau::get(tau::get(s)[0].first()).find_top(is_aw_or_st))
			return true;
	return false;
}

// Whether the statement @p c, under no temporal operator, reads streams at fixed
// steps only, as `o1[2] = 3` does.
template <NodeType node>
static bool is_fact_of_steps(tref c) {
	using tau = tree<node>;
	if (goal_body_nests_temporal<node>(c)
		|| tau::get(c).find_top(is<node, tau::constraint>)) return false;
	const trefs reads = tau::get(c).select_top(is_child<node, tau::io_var>);
	return !reads.empty() && std::ranges::all_of(reads, is_io_initial<node>);
}

// Whether @p fm is made of always statements that nest no temporal operator, and
// of facts about fixed steps. Only such an update can be made of rules
// (plan_by_rules_): a goal is left to the revision operator.
template <NodeType node>
static bool is_always_only(tref fm) {
	using tau = tree<node>;
	return std::ranges::all_of(get_cnf_wff_clauses<node>(fm), [](tref c) {
		return tau::get(c).child_is(tau::wff_always)
			? !goal_body_nests_temporal<node>(tau::trim2(c))
			: is_fact_of_steps<node>(c); });
}

// @p fm (is_always_only), asked from step @p from on, as always statements that name
// no fixed step where that can be said: `o1[4] = i1[2]` as `[t != 4] || o1[t] = i1[t-2]`,
// the same statement, asked at the last step it names. @p played gives the value of a
// stream at a step before @p from, or nullptr. A conjunct that reads a step without
// a value, or a later fixed step beside a relative one, stays as it is.
template <NodeType node>
static tref fixed_steps_as_lookback(tref fm, const int_t from,
	const auto& played)
{
	using tau = tree<node>;
	trefs statements, conjuncts;
	::idni::tau_lang::gather_top_conjuncts<node>(fm, statements);
	for (tref st : statements)
		::idni::tau_lang::gather_top_conjuncts<node>(
			tau::get(st).child_is(tau::wff_always) ? tau::trim2(st) : st,
			conjuncts);
	// the time variable of the reads beside it, as streams are compared as trees
	tref tv = nullptr;
	for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>)) {
		if (is_io_initial<node>(v)) continue;
		const auto& off = tau::get(io_var_node<node>(v))[1][0];
		tv = off.is(tau::shift) || off.is(tau::fwd_shift)
			? off.first() : off.get();
		break;
	}
	if (!tv) tv = build_variable<node>("t", untyped_type_id<node>());
	for (tref& c : conjuncts) {
		subtree_map<node, tref> values;
		bool missing = false;
		for (tref v : tau::get(c).select_top(is_child<node, tau::io_var>)) {
			if (!is_io_initial<node>(v)
				|| get_io_time_point<node>(v) >= from) continue;
			if (tref x = played(v)) values.emplace(tau::get(tau::bf, v), x);
			else missing = true;
		}
		if (missing) continue;
		if (!values.empty()) {
			use_hooks_guard<node> hooks_on(true);
			c = tau::reget(rewriter::replace<node>(c, values));
		}
		if (!is_fact_of_steps<node>(c)) continue;
		int_t last = 0;
		const trefs reads = tau::get(c).select_top(
			is_child<node, tau::io_var>);
		for (tref v : reads)
			last = std::max(last, get_io_time_point<node>(v));
		subtree_map<node, tref> back;
		for (tref v : reads) {
			const int_t k = last - get_io_time_point<node>(v);
			back.emplace(v, io_var_read_at<node>(v, k == 0 ? tv
				: tau::get(tau::shift, tv, tau::get_num(
					static_cast<uint64_t>(k)))));
		}
		c = build_wff_or<node>(tau::build_wff_ctn_neq(
			tau::get(tau::ctnvar, get_var_name<node>(tv)),
			tau::get_num(static_cast<uint64_t>(last))),
			rewriter::replace<node>(c, back));
	}
	return tau::build_wff_always(conjuncts.size() == 1 ? conjuncts.front()
		: build_wff_and<node>(conjuncts));
}

/** @internal @copydoc interpreter::rules_of_ @endinternal */
template <NodeType node>
const output_rules<node>* interpreter<node>::rules_of_(
	const htrefs& part) const
{
	if (part.size() != 1) return nullptr;
	auto it = rule_parts_.find(part[0]->get());
	return it == rule_parts_.end() ? nullptr : it->second.get();
}

/** @internal @copydoc interpreter::choices_of_ @endinternal */
template <NodeType node>
const output_choices<node>* interpreter<node>::choices_of_(
	const htrefs& part) const
{
	if (part.size() != 1) return nullptr;
	auto it = choice_parts_.find(part[0]->get());
	return it == choice_parts_.end() ? nullptr : it->second.get();
}

/** @internal @copydoc interpreter::kept_of_ @endinternal */
template <NodeType node>
const typename interpreter<node>::kept_together* interpreter<node>::kept_of_(
	const htrefs& part) const
{
	if (part.size() != 1) return nullptr;
	auto it = kept_parts_.find(part[0]->get());
	return it == kept_parts_.end() ? nullptr : it->second.get();
}

/** @internal @copydoc interpreter::said_by_ @endinternal */
template <NodeType node>
void interpreter<node>::said_by_(const htrefs& part,
	std::map<int_t, trefs>& said) const
{
	auto of_rules = [&](const output_rules<node>& of) {
		for (const auto& rule : of.rules)
			said[rule.said_at].push_back(rule.clause());
	};
	auto of_choices = [&](const output_choices<node>& of) {
		for (size_t k = 0; k < of.updates.size(); ++k)
			for (const htref& c : of.updates[k])
				said[of.said_at[k]].push_back(c->get());
	};
	if (const auto* of = rules_of_(part)) of_rules(*of);
	else if (const auto* of = choices_of_(part)) of_choices(*of);
	else if (const auto* of = kept_of_(part)) {
		for (const auto& rules : of->rules) of_rules(rules);
		for (const auto& g : of->choices) of_choices(g);
	}
}

/** @internal @copydoc interpreter::choices_at_step_ @endinternal */
template <NodeType node>
result<tref> interpreter<node>::choices_at_step_(
	const output_choices<node>& of, int_t t, const assignment<node>* values)
{
	result<tref> r;
	// The outputs are named at step 0 until the end: two steps that bring the
	// same inputs then ask the same question (choice_answers_).
	// Not where one of them is read at an earlier step, which can be step 0.
	const int_t named_at = std::ranges::any_of(of.outputs,
		[&](const htref& o) {
			return of.outputs_read.contains(of.name_of(o->get())); })
				? t : 0;
	trefs outs;
	subtree_map<node, tref> to_zero, to_t;
	for (const htref& o : of.outputs) {
		const tref v = tau::trim(o->get());
		const size_t type = tau::get(v).get_ba_type();
		tref name = get_var_name_node<node>(v);
		outs.push_back(build_out_var_at_n<node>(name, named_at, type));
		to_zero.emplace(o->get(), outs.back());
		to_t.emplace(outs.back(), build_out_var_at_n<node>(name, t, type));
	}
	bool known = values != nullptr;
	// what an update asks at the step
	auto asked = [&](const htrefs& clauses) {
		trefs cs;
		for (const htref& c : clauses) {
			tref here = asked_at_step<node>(c->get(), t);
			if (tau::get(here).equals_T()) continue;
			subtree_map<node, tref> put = to_zero;
			bool before_zero = false;
			for (tref v : tau::get(here).select_top(
				is_child<node, tau::io_var>))
			{
				tref key = tau::get(tau::bf, v);
				if (put.contains(key)) continue;
				const int_t at = t - get_io_var_shift<node>(v);
				if (at < 0) { before_zero = true; break; }
				tref name = get_var_name_node<node>(v);
				const size_t type = tau::get(v).get_ba_type();
				tref read = tau::get(v).is_input_variable()
					? build_in_var_at_n<node>(name, at, type)
					: build_out_var_at_n<node>(name, at, type);
				if (values)
					if (auto it = values->find(read);
						it != values->end())
							read = it->second;
				known = known && !tau::get(read).find_top(
					is_child<node, tau::io_var>);
				put.emplace(key, read);
			}
			if (before_zero) continue;
			use_hooks_guard<node> hooks_on(true);
			cs.push_back(tau::reget(rewriter::replace<node>(here, put)));
		}
		return cs.empty() ? tau::_T() : tau::build_wff_and(cs);
	};
	// what comes after one answer for every output has nothing left to say
	trefs asks;
	tref left = tau::_T();
	for (auto it = of.updates.rbegin(); it != of.updates.rend(); ++it) {
		tref fm = asked(*it);
		if (tau::get(fm).equals_T()) continue;
		if (known) {
			TAU_TRY(fm, normalize_non_temp<node>(fm));
			if (tau::get(fm).equals_T()) continue;
		}
		asks.push_back(fm);
		if (!known) continue;
		TAU_TRY(left, keep_older_(left, fm, outs));
		if (output_choices<node>::settled(
			get_cnf_wff_clauses<node>(left), outs).size() == outs.size())
				break;
	}
	if (!known) left = output_choices<node>::written_out(asks, outs);
	return r.with_value(rewriter::replace<node>(left, to_t));
}

/** @internal @copydoc interpreter::keep_older_ @endinternal */
template <NodeType node>
result<tref> interpreter<node>::keep_older_(tref newer, tref older,
	const trefs& outs)
{
	result<tref> r;
	auto& known = choice_answers_;
	if (known.step != time_point) {
		known.before = std::move(known.now);
		known.now.clear();
		known.step = time_point;
	}
	// Outputs that no clause ties together are asked apart: how many have to
	// change is then a question about a few of them.
	struct tied {
		std::set<size_t> outs;
		trefs newer, older;
	};
	std::vector<tied> sets;
	auto take = [&](tref fm, bool is_older) {
		for (tref c : get_cnf_wff_clauses<node>(fm)) {
			if (tau::get(c).equals_T()) continue;
			tied all;
			for (size_t i : output_choices<node>::spoken(c, outs))
				all.outs.insert(i);
			const std::set<size_t> named = all.outs;
			std::vector<tied> apart;
			for (tied& s : sets) {
				if (std::ranges::none_of(s.outs, [&](size_t i) {
					return named.contains(i); }))
				{
					apart.push_back(std::move(s));
					continue;
				}
				all.outs.insert(s.outs.begin(), s.outs.end());
				all.newer.insert(all.newer.end(), s.newer.begin(),
					s.newer.end());
				all.older.insert(all.older.end(), s.older.begin(),
					s.older.end());
			}
			(is_older ? all.older : all.newer).push_back(c);
			apart.push_back(std::move(all));
			sets = std::move(apart);
		}
	};
	take(newer, false);
	take(older, true);
	auto all_of = [](const trefs& cs) {
		return cs.empty() ? tau::_T() : cs.size() == 1 ? cs.front()
			: tau::build_wff_and(cs); };

	// what is left of one set
	auto keep = [&](tref above, tref below) -> result<tref> {
		result<tref> r;
		const std::pair question{ above, below };
		auto found = known.now.find(question);
		if (found == known.now.end())
			if (auto old = known.before.find(question);
				old != known.before.end())
					found = known.now.insert(*old).first;
		if (found != known.now.end())
			return r.with_value(found->second[2]->get());

		// both, where they have an answer; else the answers of the newer
		// after the fewest outputs are let go in the older
		trefs answers;
		auto ask = [&](tref fm) -> result<bool> {
			result<bool> r;
			TAU_TRY(tref both, normalize_non_temp<node>(
				tau::build_wff_and(above, fm)));
			TAU_TRY(const bool some,
				is_non_temp_nso_satisfiable<node>(both));
			if (some) answers.push_back(both);
			return r.with_value(some);
		};
		TAU_TRY(const bool fits, ask(below));
		if (!fits) {
			const auto named_above = output_choices<node>::spoken(above,
				outs);
			std::vector<size_t> about;
			for (size_t i : output_choices<node>::spoken(below, outs))
				if (std::ranges::find(named_above, i)
					!= named_above.end())
					about.push_back(i);
			std::vector<std::vector<size_t>> enough;
			std::vector<size_t> let_go;
			// every set of @p size of them, from position @p from on
			std::function<result<bool>(size_t, size_t)> choose =
				[&](size_t from, size_t size) -> result<bool>
			{
				result<bool> r;
				if (std::ranges::any_of(enough, [&](const auto& e) {
					return std::ranges::includes(let_go, e); }))
						return r.with_value(true);
				if (size == 0) {
					tref open = below;
					for (size_t i : let_go) open = tau::build_wff_ex(
						tau::trim(outs[i]), open);
					TAU_TRY(const bool some, ask(open));
					if (some) enough.push_back(let_go);
					return r.with_value(true);
				}
				for (size_t k = from; k + size <= about.size(); ++k) {
					let_go.push_back(about[k]);
					TAU_TRY([[maybe_unused]] const bool done,
						choose(k + 1, size - 1));
					let_go.pop_back();
				}
				return r.with_value(true);
			};
			for (size_t size = 1; size <= about.size(); ++size) {
				TAU_TRY([[maybe_unused]] const bool done,
					choose(0, size));
			}
		}
		// an update that has no answer asks nothing
		tref now = answers.empty() ? above : answers.front();
		for (size_t k = 1; k < answers.size(); ++k)
			now = tau::build_wff_or(now, answers[k]);
		known.now.emplace(question, std::array<htref, 3>{
			tau::geth(above), tau::geth(below), tau::geth(now) });
		return r.with_value(now);
	};
	trefs left;
	for (const tied& s : sets) {
		// nothing to ask where the newer leaves one answer, and where an
		// older that is one answer meets nothing
		if (s.older.empty() || (!s.outs.empty()
			&& output_choices<node>::settled(s.newer, outs).size()
				== s.outs.size()))
					left.push_back(all_of(s.newer));
		else if (s.newer.empty() && s.older.size() == 1
			&& output_choices<node>::settled(s.older, outs).size()
				== s.outs.size() && !s.outs.empty())
					left.push_back(s.older.front());
		else {
			TAU_TRY(tref kept, keep(all_of(s.newer), all_of(s.older)));
			if (!tau::get(kept).equals_T()) left.push_back(kept);
		}
	}
	return r.with_value(all_of(left));
}

/** @internal @copydoc interpreter::text_with_choices_ @endinternal */
template <NodeType node>
std::string interpreter<node>::text_with_choices_(
	std::vector<std::pair<htrefs, htref>> spec,
	const std::vector<htrefs>& ubt, const choices_registry& made,
	const std::function<tref(tref)>& shown) const
{
	std::string definitions, calls;
	size_t n = 0;
	const bool back = std::ranges::any_of(spec, [](const auto& part) {
		return std::ranges::any_of(part.first, [](const htref& alt) {
			return output_choices<node>::looks_back(alt->get()); }); });
	std::vector<std::pair<htrefs, htref>> others;
	for (size_t i = 0; i < spec.size(); ++i) {
		const output_choices<node>* of = nullptr;
		if (i < ubt.size() && ubt[i].size() == 1) {
			if (auto it = made.find(ubt[i][0]->get());
				it != made.end()) of = it->second.get();
			else of = choices_of_(ubt[i]);
		}
		std::string last;
		auto text = of ? of->definitions(n, last, back) : result<std::string>{};
		if (!of || !text.has_value()) {
			others.push_back(spec[i]);
			continue;
		}
		definitions += text.value();
		calls += " && always " + last;
	}
	if (others.empty()) return definitions + calls.substr(4);
	// several alternatives are an `||`, which binds weaker than the `&&` here
	auto [shared, text] = shared_to_str<node>(shown(spec_partition_fm(others)),
		back);
	return definitions + shared + "(" + text + ")" + calls;
}

/** @internal @copydoc interpreter::spec_text_ @endinternal */
template <NodeType node>
std::string interpreter<node>::spec_text_(const update_plan& plan,
	tref fm) const
{
	// the text of a choice written as one formula doubles with each update
	if (plan.choice_parts.empty() && choice_parts_.empty())
		return TAU_TO_STR(fm);
	return text_with_choices_(plan.spec, plan.ubt_ctn, plan.choice_parts,
		[](tref n) { return n; });
}

/** @internal @copydoc interpreter::rules_at_step_ @endinternal */
template <NodeType node>
result<tref> interpreter<node>::rules_at_step_(const output_rules<node>& of,
	int_t t, const assignment<node>* values,
	std::vector<std::pair<tref, tref>>* cases)
{
	result<tref> r;
	auto before_zero = [&](tref fm) {
		return std::ranges::any_of(tau::get(fm).select_top(
			is_child<node, tau::io_var>), [&](tref v) {
				return !is_io_initial<node>(v)
					&& t - get_io_var_shift<node>(v) < 0; });
	};
	// newest first, the rules whose condition is not decided
	std::vector<std::pair<tref, tref>> open;
	tref says = tau::_T();
	for (auto it = of.rules.rbegin(); it != of.rules.rend(); ++it) {
		tref when = asked_at_step<node>(it->when->get(), t);
		if (tau::get(when).equals_F() || before_zero(when)
			|| before_zero(it->says->get())) continue;
		if (!tau::get(when).equals_T()) {
			TAU_TRY(when, update_to_time_point(when, t));
			if (values) {
				use_hooks_guard<node> hooks_on(true);
				when = tau::reget(rewriter::replace<node>(when,
					*values));
			}
			if (!tau::get(when).equals_T() && !tau::get(when).equals_F()
				&& !tau::get(when).find_top(is_child<node, tau::io_var>))
			{
				TAU_TRY(when, normalize_non_temp<node>(when));
			}
			if (tau::get(when).equals_F()) continue;
		}
		TAU_TRY(tref there, update_to_time_point(it->says->get(), t));
		if (cases) cases->emplace_back(when, there);
		if (tau::get(when).equals_T()) {
			says = there;
			break;
		}
		open.emplace_back(when, there);
	}
	for (auto it = open.rbegin(); it != open.rend(); ++it)
		says = tau::build_wff_or(
			tau::build_wff_and(it->first, it->second),
			tau::build_wff_and(tau::build_wff_neg(it->first), says));
	return r.with_value(says);
}

/** @internal @copydoc interpreter::rules_ask_already_ @endinternal */
template <NodeType node>
result<bool> interpreter<node>::rules_ask_already_(
	const output_rules<node>& of, const output_rule<node>& rule)
{
	result<bool> r;
	// The steps to ask at. Two steps differ in the time constraints, each the
	// same at every step past its numeral, and in the reads before step 0;
	// what was played before a step is open.
	int_t back = 0;
	std::set<int_t> steps;
	auto reads = [&](const output_rule<node>& k) {
		for (tref fm : { k.when->get(), k.says->get() })
			back = std::max(back, get_max_shift<node>(
				tau::get(fm).select_top(is_child<node, tau::io_var>)));
		for (tref c : tau::get(k.when->get()).select_top(
			is<node, tau::constraint>))
		{
			const auto& ctn = tau::get(c);
			const int_t n = get_payload_int<node>(ctn[0][0].is(tau::num)
				? ctn[0][0] : ctn[0][1]);
			if (n >= time_point) steps.insert({ n, n + 1 });
		}
	};
	reads(rule);
	for (const auto& k : of.rules) reads(k);
	for (int_t u = time_point; u <= std::max(time_point, back); ++u)
		steps.insert(u);
	// @p rule by itself, for what it asks at a step
	output_rules<node> alone;
	alone.add(rule);
	for (const int_t u : steps) {
		TAU_TRY(tref asks, rules_at_step_(alone, u, nullptr));
		if (tau::get(asks).equals_T()) continue;
		TAU_TRY(tref says, update_to_time_point(rule.says->get(), u));
		TAU_TRY(tref where, update_to_time_point(
			asked_at_step<node>(rule.when->get(), u), u));
		// The values the condition gives its streams decide most
		// conditions of the running rules.
		assignment<node> given;
		for (tref c : get_cnf_wff_clauses<node>(where)) {
			if (!tau::get(c).child_is(tau::bf_eq)) continue;
			for (size_t side : { size_t{ 0 }, size_t{ 1 } }) {
				const tref v = tau::get(c)[0].child(side),
					term = tau::get(c)[0].child(1 - side);
				if (tau::get(v).child_is(tau::variable)
					&& tau::get(v)[0].child_is(tau::io_var)
					&& !tau::get(term).find_top(
						is_child<node, tau::io_var>))
				{
					given.emplace(v, term);
					break;
				}
			}
		}
		std::vector<std::pair<tref, tref>> cases;
		TAU_TRY(tref there, rules_at_step_(of, u, &given, &cases));
		// The newest rule that says another thing is asked about first: that
		// question does not grow with the list.
		{
			tref first = where;
			for (const auto& [when, other] : cases) {
				if (tau::subtree_equals(other, says)) {
					first = tau::build_wff_and(first,
						tau::build_wff_neg(when));
					continue;
				}
				first = tau::build_wff_and(tau::build_wff_and(first, when),
					tau::build_wff_and(other, tau::build_wff_neg(says)));
				auto differs = is_non_temp_nso_satisfiable<node>(first);
				// where it fails, the whole question decides
				if (differs.has_value() && differs.value()) {
					r.merge(std::move(differs));
					return r.with_value(false);
				}
				break;
			}
		}
		const tref differs = tau::build_wff_and(where,
			tau::build_wff_and(there, tau::build_wff_neg(says)));
		auto asked = is_non_temp_nso_satisfiable<node>(differs);
		if (!asked.has_value()) {
			append_rejected_candidate(r, "whether the running rules ask "
				"what a rule of the update does could not be decided",
				TAU_TO_STR(differs), std::move(asked).report());
			return r.with_value(false);
		}
		const bool sat = asked.value();
		r.merge(std::move(asked));
		if (sat) return r.with_value(false);
	}
	return r.with_value(true);
}

/** @internal @copydoc interpreter::rules_read_input_ @endinternal */
template <NodeType node>
bool interpreter<node>::rules_read_input_(const output_rules<node>& of,
	tref v, int_t t) const
{
	const std::string& name = get_var_name<node>(v);
	if (of.inputs_read.contains(name)) return true;
	if (!of.timed) return false;
	auto names = [&](tref fm, int_t shift) {
		return tau::get(fm).find_top([&](tref n) {
			return is_child<node, tau::io_var>(n)
				&& io_var_direction<node>(tau::trim(n)) == 1
				&& get_io_var_shift<node>(n) == shift
				&& get_var_name<node>(n) == name; }) != nullptr;
	};
	// a rule its time constraint leaves out at the step that reads the input
	// asks nothing of it
	for (const auto& rule : of.rules)
		for (int_t back = 0; back <= lookback; ++back) {
			if (!names(rule.when->get(), back)
				&& !names(rule.value->get(), back)) continue;
			const tref when = asked_at_step<node>(rule.when->get(),
				t + back);
			if (tau::get(when).equals_F()) continue;
			if (names(when, back) || names(rule.value->get(), back))
				return true;
		}
	return false;
}

/** @internal @copydoc interpreter::choices_read_input_ @endinternal */
template <NodeType node>
bool interpreter<node>::choices_read_input_(const output_choices<node>& of,
	tref v, int_t t) const
{
	const std::string& name = get_var_name<node>(v);
	if (!of.inputs_read.contains(name)) return false;
	for (const htrefs& update : of.updates)
		for (const htref& clause : update)
			for (int_t back = 0; back <= lookback; ++back) {
				auto names = [&](tref n) {
					return is_child<node, tau::io_var>(n)
						&& io_var_direction<node>(tau::trim(n)) == 1
						&& get_io_var_shift<node>(n) == back
						&& get_var_name<node>(n) == name;
				};
				// a time constraint can leave the clause out there
				if (tau::get(clause->get()).find_top(names)
					&& tau::get(asked_at_step<node>(clause->get(),
						t + back)).find_top(names)) return true;
			}
	return false;
}

/** @internal @copydoc interpreter::can_hold_from_here_ @endinternal */
template <NodeType node>
result<bool> interpreter<node>::can_hold_from_here_(tref fm) const {
	using tau = tree<node>;
	// Two steps differ in the time constraints only, each the same past its
	// numeral.
	result<bool> r;
	std::set<int_t> steps{ static_cast<int_t>(time_point) };
	for (tref c : tau::get(fm).select_top(is<node, tau::constraint>)) {
		const auto& ctn = tau::get(c);
		const int_t n = get_payload_int<node>(ctn[0][0].is(tau::num)
			? ctn[0][0] : ctn[0][1]);
		if (n >= time_point) steps.insert({ n, n + 1 });
	}
	trefs asked;
	for (const int_t u : steps) {
		tref there = asked_at_step<node>(fm, u);
		if (tau::get(there).equals_F()
			|| std::ranges::any_of(asked, [&](tref a) {
				return tau::subtree_equals(a, there); })) continue;
		asked.push_back(there);
		const int_t at = get_max_shift<node>(tau::get(there)
			.select_top(is_child<node, tau::io_var>));
		TAU_TRY(tref grounded, tau_lang::update_to_time_point<node>(
			there, at));
		TAU_TRY(const bool yes,
			is_non_temp_nso_satisfiable<node>(grounded));
		if (yes) return r.with_value(true);
	}
	return r.with_value(false);
}

/** @internal @copydoc interpreter::from_here_ @endinternal */
template <NodeType node>
tref interpreter<node>::from_here_(tref fm) const {
	using tau = tree<node>;
	if (!is_always_only<node>(fm)) return nullptr;
	return fixed_steps_as_lookback<node>(fm, time_point,
		[&](tref v) -> tref {
			if (auto it = memory.find(tau::get(tau::bf, v));
				it != memory.end()) return it->second;
			return history_.value(get_var_name<node>(v),
				tau::get(v).get_ba_type(),
				tau::get(v).is_input_variable(),
				get_io_time_point<node>(v));
		});
}

/** @internal @copydoc interpreter::read_rules_ @endinternal */
template <NodeType node>
result<std::optional<output_rules_reader<node>>>
	interpreter<node>::read_rules_(tref fm) const
{
	using tau = tree<node>;
	result<std::optional<output_rules_reader<node>>> r;
	if (!fm) return r.with_value(std::nullopt);
	const trefs bodies = always_bodies_of<node>(fm);
	if (bodies.empty()) return r.with_value(std::nullopt);
	output_rules_reader<node> rules(
		[this](tref asked) { return can_hold_from_here_(asked); },
		[](const std::string& name) { return is_reserved_stream_name(name)
			|| is_program_set_stream(name); }, time_point);
	TAU_TRY(const bool made_of_rules, rules.with_choices(bodies.size() == 1
		? bodies.front() : tau::build_wff_and(bodies)));
	if (!made_of_rules) return r.with_value(std::nullopt);
	return r.with_value(std::move(rules));
}

/** @internal @copydoc interpreter::renew_ages_ @endinternal */
template <NodeType node>
result<void> interpreter<node>::renew_ages_(
	const output_rules_reader<node>& said, update_plan& plan) const
{
	using tau = tree<node>;
	result<void> r;
	const int_t said_now = updates_taken_ + 1;
	auto said_again = [&](const std::string& name,
		const output_rule<node>& rule)
	{
		const auto of = said.read.find(name);
		return of != said.read.end() && std::ranges::any_of(
			of->second.rules, [&](const auto& now) {
				return now.same_as(rule); });
	};
	// what the update asks of a group of outputs, in the order in which
	// plan_by_rules_ writes it down
	auto asks_of = [&](const std::set<std::string>& names) {
		htrefs asks;
		for (const std::string& name : names)
			if (auto of = said.read.find(name); of != said.read.end())
				for (const auto& rule : of->second.rules)
					asks.push_back(tau::geth(rule.clause()));
		for (const auto& [about, cs] : said.choices)
			if (names.contains(*about.begin()))
				for (tref c : cs) asks.push_back(tau::geth(c));
		return asks;
	};
	if (original_spec.size() != ubt_ctn.size()) return r.with_value();
	for (const htrefs& part : plan.ubt_ctn) {
		const auto k = running_part_of(part);
		if (!k) continue;
		if (const auto* of = rules_of_(part)) {
			auto renewed = *of;
			const std::string& name = get_var_name<node>(
				of->stream->get());
			bool again = false;
			for (auto& rule : renewed.rules)
				if (said_again(name, rule))
					rule.said_at = said_now, again = true;
			// a list the plan made has its numbers
			if (again) plan.rule_parts.emplace(part.front()->get(),
				std::make_shared<const output_rules<node>>(
					std::move(renewed)));
			continue;
		}
		if (const auto* of = choices_of_(part)) {
			std::set<std::string> names;
			for (const htref& o : of->outputs)
				names.insert(of->name_of(o->get()));
			auto renewed = *of;
			if (renewed.again(asks_of(names), said_now))
				plan.choice_parts.emplace(part.front()->get(),
					std::make_shared<const output_choices<node>>(
						std::move(renewed)));
			continue;
		}
		if (const auto* of = kept_of_(part)) {
			auto renewed = *of;
			bool again = false;
			for (auto& rules : renewed.rules)
				for (auto& rule : rules.rules)
					if (said_again(get_var_name<node>(
						rules.stream->get()), rule))
							rule.said_at = said_now, again = true;
			for (auto& g : renewed.choices) {
				std::set<std::string> names;
				for (const htref& o : g.outputs)
					names.insert(g.name_of(o->get()));
				again = g.again(asks_of(names), said_now) || again;
			}
			if (again) plan.kept_parts.emplace(part.front()->get(),
				std::make_shared<const kept_together>(
					std::move(renewed)));
			continue;
		}
		// A part played by its text: its rules are read when an update
		// revises them (plan_by_rules_), and the numbers wait until then.
		const htrefs& alts = original_spec[*k].first;
		if (alts.size() != 1 || std::ranges::none_of(output_names_of<node>(
			alts.front()->get()), [&](const std::string& name) {
				return said.speaks_of(name); })) continue;
		TAU_TRY(const auto runs, read_rules_(from_here_(
			alts.front()->get())));
		if (!runs) continue;
		part_age age = *k < part_ages_.size() ? part_ages_[*k] : part_age{};
		auto renew = [&](htrefs clauses) {
			if (clauses.empty()) return;
			for (auto& [asked, at] : age.said_again)
				if (output_choices<node>::same(asked, clauses)) {
					at = said_now;
					return;
				}
			age.said_again.emplace_back(std::move(clauses), said_now);
		};
		for (const auto& [name, of] : runs->read)
			for (const auto& rule : of.rules)
				if (said_again(name, rule))
					renew({ tau::geth(rule.clause()) });
		for (const auto& [names, cs] : runs->choices) {
			htrefs clauses;
			for (tref c : cs) clauses.push_back(tau::geth(c));
			output_choices<node> of;
			of.add(clauses, age.said_at);
			renew(of.repeated(asks_of(names)));
		}
		plan.said_again.emplace(*k, std::move(age));
	}
	return r.with_value();
}

/** @internal @copydoc interpreter::plan_by_rules_ @endinternal */
template <NodeType node>
result<std::optional<typename interpreter<node>::update_plan>>
	interpreter<node>::plan_by_rules_(tref update, tref given)
{
	result<std::optional<update_plan>> r;
	const auto other_way = [&](const char* why) {
		LOG_DEBUG << "The update is not kept as rules: " << why;
		return r.with_value(std::nullopt);
	};
	auto satisfiable = [this](tref fm) { return can_hold_from_here_(fm); };
	auto reserved = [](const std::string& name) {
		return is_reserved_stream_name(name)
			|| is_program_set_stream(name); };
	using reader = output_rules_reader<node>;
	auto from_here = [this](tref fm) { return from_here_(fm); };
	if (original_spec.size() != ubt_ctn.size())
		return other_way("the parts are not those of the continuations");
	const tref asked = from_here(update);
	TAU_TRY(auto brought, read_rules_(asked));
	if (!brought) return other_way("it is not made of rules");
	if (brought->read.empty() && brought->choices.empty())
		return other_way("it speaks of no output");
	const int_t said_now = updates_taken_ + 1;
	for (auto& [_, of] : brought->read)
		for (auto& rule : of.rules) rule.said_at = said_now;

	// Every output that rules of the run or of the update speak of, with its
	// rules, and the place its part takes.
	std::map<std::string, output_rules<node>> now;
	// The groups of outputs that updates leave a choice.
	std::vector<output_choices<node>> groups;
	std::vector<std::vector<std::string>> in_place(original_spec.size());
	std::vector<bool> taken(original_spec.size(), false);
	// The outputs whose past is read by the rules that leave the list for the
	// update, and by those that take their place.
	std::map<std::string, std::set<std::string>> gone_reads;
	auto goes = [&](const std::string& name,
		const std::set<std::string>& its_reads) {
			gone_reads[name].insert(its_reads.begin(), its_reads.end()); };
	// what the first steps of the rules read before the update
	htrefs read_anew{ tau::geth(asked) };
	// A part is read where it speaks of an output the update speaks of, or of one
	// whose past a rule or a choice reads.
	std::set<std::string> outputs_read;
	bool more = true;
	auto reads = [&](const std::set<std::string>& names) {
		for (const std::string& name : names)
			more = outputs_read.insert(name).second || more;
	};
	auto wanted = [&](const std::string& name) {
		return brought->speaks_of(name) || outputs_read.contains(name); };
	for (const auto& [_, of] : brought->read) reads(of.outputs_read);
	for (const auto& [_, cs] : brought->choices) {
		output_choices<node> of;
		htrefs clauses;
		for (tref c : cs) clauses.push_back(tau::geth(c));
		of.add(clauses, said_now);
		reads(of.outputs_read);
	}
	while (more) {
	more = false;
	for (size_t i = 0; i < original_spec.size(); ++i) {
		if (taken[i]) continue;
		if (const auto* of = rules_of_(ubt_ctn[i])) {
			const std::string name = get_var_name<node>(
				of->stream->get());
			reads(of->outputs_read);
			taken[i] = true;
			in_place[i].push_back(name);
			// What the run has is the newest rule that speaks, at every
			// step: only the update can take something from it.
			now.emplace(name, *of).first->second.agree = true;
			continue;
		}
		if (const auto* of = kept_of_(ubt_ctn[i])) {
			std::vector<std::string> names;
			for (const auto& rules : of->rules)
				names.push_back(get_var_name<node>(rules.stream->get()));
			for (const auto& g : of->choices)
				for (const htref& o : g.outputs)
					names.push_back(g.name_of(o->get()));
			if (std::ranges::none_of(names, wanted)) continue;
			for (const auto& rules : of->rules) {
				reads(rules.outputs_read);
				now.emplace(get_var_name<node>(rules.stream->get()),
					rules).first->second.agree = true;
			}
			for (const auto& g : of->choices) {
				reads(g.outputs_read);
				groups.push_back(g);
			}
			taken[i] = true;
			in_place[i] = std::move(names);
			continue;
		}
		if (const auto* of = choices_of_(ubt_ctn[i])) {
			std::vector<std::string> names;
			for (const htref& o : of->outputs)
				names.push_back(of->name_of(o->get()));
			if (std::ranges::none_of(names, wanted)) continue;
			reads(of->outputs_read);
			taken[i] = true;
			in_place[i] = std::move(names);
			groups.push_back(*of);
			continue;
		}
		const auto& alts = original_spec[i].first;
		const bool named = std::ranges::any_of(alts, [&](const htref& alt) {
			return tau::get(alt->get()).find_top([&](tref n) {
				return is_child<node, tau::io_var>(n)
					&& io_var_direction<node>(tau::trim(n)) == 2
					&& (brought->speaks_of(get_var_name<node>(n))
						|| (get_io_var_shift<node>(n) == 0
							&& !is_io_initial<node>(n)
							&& wanted(get_var_name<node>(n))));
			}) != nullptr; });
		if (!named) continue;
		std::optional<reader> runs;
		tref runs_from_here = nullptr;
		if (alts.size() == 1) {
			runs_from_here = from_here(alts.front()->get());
			TAU_TRY(runs, read_rules_(runs_from_here));
		}
		// whatever a part that is not made of rules asks is over where the
		// update gives each output it names a value at every step
		std::set<std::string> outputs_named, past_of_part;
		bool over = !runs;
		for (const htref& alt : alts) {
			over = over && is_always_only<node>(alt->get());
			for (tref v : tau::get(alt->get()).select_top(
				is_child<node, tau::io_var>))
				if (io_var_direction<node>(tau::trim(v)) == 2) {
					outputs_named.insert(get_var_name<node>(v));
					if (!is_io_initial<node>(v)
						&& get_io_var_shift<node>(v) > 0)
							past_of_part.insert(get_var_name<node>(v));
				}
		}
		over = over && std::ranges::all_of(outputs_named,
			[&](const std::string& name) {
				auto it = brought->read.find(name);
				return it != brought->read.end()
					&& it->second.never_free; });
		if (over) {
			taken[i] = true;
			for (const std::string& name : outputs_named) {
				auto [it, fresh] = now.try_emplace(name);
				if (!fresh) return other_way("two parts speak of one "
					"output");
				it->second.stream = brought->read.at(name).stream;
				it->second.agree = true;
				in_place[i].push_back(name);
				goes(name, past_of_part);
				goes(name, brought->read.at(name).outputs_read);
			}
			continue;
		}
		if (alts.size() != 1) return other_way("a part it speaks of has "
			"several alternatives");
		if (!runs) return other_way("a part it speaks of is not made of "
			"rules");
		// one that starts later than the step to come, as a rule that reads
		// ahead does, asks nothing before its start
		if (const part_steps steps = part_steps_of(i); !steps.revised
			&& steps.whole_from > time_point) return other_way("a part it "
				"speaks of has not started");
		taken[i] = true;
		read_anew.push_back(tau::geth(runs_from_here));
		// one that a revision made holds what several updates said: it is as
		// new as the last of them
		const part_age age = i < part_ages_.size() ? part_ages_[i]
			: part_age{};
		auto said_at = [&](tref clause) {
			for (const auto& [again, at] : age.said_again)
				if (again.size() == 1 && tau::subtree_equals(
					again.front()->get(), clause)) return at;
			return age.said_at;
		};
		for (auto& [name, of] : runs->read) {
			for (auto& rule : of.rules) rule.said_at = said_at(rule.clause());
			in_place[i].push_back(name);
			reads(of.outputs_read);
			if (!now.emplace(name, std::move(of)).second)
				return other_way("two parts speak of one output");
		}
		for (const auto& [names, cs] : runs->choices) {
			in_place[i].insert(in_place[i].end(), names.begin(),
				names.end());
			htrefs clauses;
			for (tref c : cs) clauses.push_back(tau::geth(c));
			groups.emplace_back().add(clauses, age.said_at);
			for (const auto& [again, at] : age.said_again)
				groups.back().again(again, at);
			reads(groups.back().outputs_read);
		}
	}
	}
	std::set<std::string> changed;
	std::vector<std::string> added;
	// The rules before and after for the lines about the cost of the update.
	// More rules than these are not eliminated for a line that would be too
	// long to print.
	std::vector<std::pair<std::set<std::string>,
		typename update_plan::revised_part>> revised;
	static constexpr size_t most_rules_told = 8;
	auto give_way = [&](const std::set<std::string>& names, size_t rules,
		tref before, tref by, bool one_output)
	{
		typename update_plan::revised_part part;
		if (rules > most_rules_told) part.by_rule.emplace(1,
			rules_given_way{ .rules = names, .free = {} });
		else {
			part.before = { tau::geth(tau::build_wff_always(before)) };
			part.by = tau::geth(tau::build_wff_always(by));
			part.keeps_the_rest = !one_output;
		}
		revised.emplace_back(names, std::move(part));
	};

	// The outputs that a choice joins, each set with the updates about them, the
	// new one last. Which outputs stand together decides nothing: revising
	// two groups that share nothing as one gives the same.
	std::map<std::string, size_t> in_group;
	auto as_clause = [](const output_rule<node>& rule) {
		return tau::geth(rule.clause()); };
	{
		std::vector<std::set<std::string>> joined;
		auto join = [&](std::set<std::string> names) {
			std::erase_if(joined, [&](const auto& other) {
				if (std::ranges::none_of(other, [&](const auto& n) {
					return names.contains(n); })) return false;
				names.insert(other.begin(), other.end());
				return true;
			});
			joined.push_back(std::move(names));
		};
		for (const auto& g : groups) {
			std::set<std::string> names;
			for (const htref& o : g.outputs)
				names.insert(g.name_of(o->get()));
			join(std::move(names));
		}
		for (const auto& [names, _] : brought->choices) join(names);
		std::vector<output_choices<node>> next;
		for (const auto& names : joined) {
			output_choices<node> all;
			const bool spoken_of = std::ranges::any_of(names,
				[&](const auto& n) { return brought->speaks_of(n); });
			// all that was said of them, by the update that said it: which
			// of two gives way is a question of their age
			std::vector<std::pair<int_t, htrefs>> before_it;
			for (const auto& g : groups) {
				if (!names.contains(g.name_of(g.outputs.front()->get())))
					continue;
				for (size_t k = 0; k < g.updates.size(); ++k) {
					htrefs left;
					if (!spoken_of) left = g.updates[k];
					// what is asked of steps that are over leaves
					else for (const htref& c : g.updates[k])
						if (tref now_on = pwr_asked_from<node>(
							c->get(), time_point);
							!tau::get(now_on).equals_T())
								left.push_back(tau::geth(now_on));
					if (!left.empty()) before_it.emplace_back(
						g.said_at[k], std::move(left));
				}
			}
			htrefs asks;
			bool settles = true;
			for (const std::string& name : names) {
				if (auto it = now.find(name); it != now.end()) {
					for (const auto& rule : it->second.rules)
						before_it.emplace_back(rule.said_at,
							htrefs{ as_clause(rule) });
					now.erase(it);
				} else if (std::ranges::none_of(in_place,
					[&](const auto& place) {
						return std::ranges::find(place, name)
							!= place.end(); }))
						added.push_back(name);
				auto of = brought->read.find(name);
				settles = settles && of != brought->read.end()
					&& std::ranges::any_of(of->second.rules,
						[](const auto& rule) { return tau::get(
							rule.when->get()).equals_T(); });
				if (of != brought->read.end())
					for (const auto& rule : of->second.rules)
						asks.push_back(as_clause(rule));
			}
			all.add_in_order(std::move(before_it));
			// what the group asked before the update
			const size_t before = all.updates.size();
			const tref asked_before = before && before <= most_rules_told
				? all.body() : tau::_T();
			// an update that gives every output of the group its value at
			// every step ends the choice: it is made of rules again
			if (settles) {
				if (before) give_way(names, before, asked_before,
					all.all_of(all.named(asks)), false);
				for (const std::string& name : names) {
					now[name].stream = brought->read.at(name).stream;
					now[name].agree = true;
					changed.insert(name);
					goes(name, all.outputs_read);
					goes(name, brought->read.at(name).outputs_read);
				}
				continue;
			}
			for (const auto& [about, cs] : brought->choices)
				if (names.contains(*about.begin()))
					for (tref c : cs) asks.push_back(tau::geth(c));
			// what is left always holds the last update, also that of each
			// group joined here, so one that these imply says nothing new
			bool news = !asks.empty();
			if (news && !all.updates.empty()) {
				tref held = all.all_of(all.updates.back());
				for (const auto& g : groups)
					if (names.contains(g.name_of(
						g.outputs.front()->get())))
							held = tau::build_wff_and(held, all.all_of(
								all.named(g.updates.back())));
				TAU_TRY(news, satisfiable(tau::build_wff_and(held,
					tau::build_wff_neg(all.all_of(all.named(asks))))));
			}
			if (news && all.add(asks, said_now)) {
				changed.insert(names.begin(), names.end());
				if (before) give_way(names, before, asked_before,
					all.all_of(all.updates.back()), false);
			} else if (!asks.empty()) all.again(asks, said_now);
			for (const std::string& name : names)
				in_group.emplace(name, next.size());
			next.push_back(std::move(all));
		}
		groups = std::move(next);
	}
	LOG_DEBUG << "Groups of outputs with a choice: " << groups.size();
	for (auto& [name, of] : brought->read) {
		if (in_group.contains(name)) continue;
		auto [it, fresh] = now.try_emplace(name);
		if (fresh) {
			added.push_back(name);
			it->second.stream = of.stream;
		}
		if (it->second.timed) {
			// a rule for steps that are over leaves, and one that has begun
			// to speak at every step takes the place of those before it
			output_rules<node> left;
			left.stream = it->second.stream;
			left.agree = it->second.agree;
			left.never_free = it->second.never_free;
			for (auto rule : it->second.rules) {
				rule.when = tau::geth(pwr_asked_from<node>(
					rule.when->get(), time_point));
				if (!tau::get(rule.when->get()).equals_F()) left.add(rule);
			}
			it->second = std::move(left);
		}
		// a rule the running ones hold already would only make the list longer
		const output_rules<node> running = it->second;
		if (fresh) it->second.agree = true;
		// asked for where the answer is of use only (reads_choice below)
		bool agree = it->second.agree && std::ranges::any_of(brought->read,
			[](const auto& p) { return !p.second.outputs_read.empty(); });
		output_rules<node> together = running;
		for (const auto& rule : of.rules) {
			TAU_TRY(const bool held, rules_ask_already_(running, rule));
			if (held) {
				for (auto& old : it->second.rules)
					if (old.same_as(rule)) old.said_at = said_now;
				continue;
			}
			together.rules.push_back(rule);
			it->second.add(rule);
			changed.insert(name);
		}
		if (!changed.contains(name)) continue;
		if (!running.rules.empty()) give_way({ name }, running.rules.size(),
			running.body(), of.body(), true);
		if (agree) {
			TAU_TRY(agree, brought->all_agree(together,
				running.rules.size()));
		}
		it->second.agree = agree || fresh;
		if (!it->second.agree) {
			goes(name, running.outputs_read);
			goes(name, of.outputs_read);
		}
		// one that speaks at every step, by its cases together, takes the place
		// of the rules before it
		if (of.rules.size() < 2 || running.rules.empty()) continue;
		TAU_TRY(const bool whole, brought->speaks_always(of));
		if (!whole) continue;
		it->second = of;
		it->second.never_free = it->second.agree = true;
	}
	LOG_DEBUG << "Outputs whose rules the update changes: "
		<< changed.size();

	// A rule is played at each step where it fits what came after it, with no
	// look at later steps. The one exception: where a program keeps the update
	// and every rule for good, it is that program that runs. What it takes is a
	// choice at one step that decides whether a rule fits at a later one, so it
	// is asked only where a rule that this update can make give way reads, through
	// however many others, an output that is free at some step.
	reader ask(satisfiable, reserved, time_point);
	bool reads_choice = false;
	std::set<std::string> asked_about, looked_at;
	std::vector<std::string> open;
	// an output can read its own past
	auto look_at = [&](const std::string& name,
		const std::set<std::string>& its_reads)
	{
		asked_about.insert(name);
		for (const std::string& read : its_reads)
			if (looked_at.insert(read).second) open.push_back(read);
	};
	// Rules that were kept for good together may not be so with a change to one
	// of them, or no longer where they stay as they are.
	for (size_t i = 0; i < ubt_ctn.size(); ++i) {
		if (!taken[i] || !kept_of_(ubt_ctn[i])
			|| std::ranges::none_of(in_place[i], [&](const auto& n) {
				return changed.contains(n); })) continue;
		for (const std::string& name : in_place[i])
			if (auto g = in_group.find(name); g != in_group.end())
				look_at(name, groups[g->second].outputs_read);
			else {
				auto& of = now.at(name);
				of.agree = false;
				look_at(name, of.outputs_read);
			}
	}
	for (const auto& [name, of] : now) {
		for (const std::string& read : of.outputs_read)
			if (!now.contains(read) && !in_group.contains(read))
				return other_way("a rule reads an output that nothing "
					"else speaks of");
		if (!of.outputs_read.empty() && !of.agree)
			look_at(name, of.outputs_read);
	}
	for (const auto& [name, read] : gone_reads) {
		std::set<std::string> spoken_of;
		for (const std::string& o : read)
			if (now.contains(o) || in_group.contains(o)) spoken_of.insert(o);
			else reads_choice = true;
		if (!read.empty()) look_at(name, spoken_of);
	}
	for (const auto& g : groups) {
		for (const std::string& read : g.outputs_read)
			if (!now.contains(read) && !in_group.contains(read))
				return other_way("a choice reads an output that nothing "
					"else speaks of");
		if (!g.outputs_read.empty() && g.updates.size() > 1
			&& changed.contains(g.name_of(g.outputs.front()->get())))
				for (const htref& o : g.outputs)
					look_at(g.name_of(o->get()), g.outputs_read);
	}
	while (!open.empty()) {
		const std::string name = open.back();
		open.pop_back();
		if (auto g = in_group.find(name); g != in_group.end()) {
			// a counter is none, whatever it must not reach: with all
			// of it kept, its value is that of the steps before
			const auto& of = groups[g->second];
			// a clause that reads before step 0 asks nothing yet
			bool chosen = time_point < of.look_back();
			if (!chosen) {
				auto two = satisfiable(of.two_values(name));
				chosen = !two.has_value() || two.value();
				if (two.has_value()) r.merge(std::move(two));
				else append_rejected_candidate(r, "whether the "
					"updates leave an output a choice could "
					"not be decided", name,
					std::move(two).report());
			}
			reads_choice = reads_choice || chosen;
			look_at(name, of.outputs_read);
			continue;
		}
		auto& of = now.at(name);
		TAU_TRY(of.never_free, ask.speaks_always(of));
		reads_choice = reads_choice || !of.never_free;
		look_at(name, of.outputs_read);
	}
	// The outputs whose rules and choices a program keeps for good together, what
	// they ask, and its continuation.
	std::set<std::string> kept_names;
	htref kept_rules;
	htrefs kept_form;
	if (reads_choice && !changed.empty()) {
		// with an output goes all that shares a part or a choice with it
		std::set<std::string> together = asked_about;
		for (size_t before = 0; before != together.size(); ) {
			before = together.size();
			auto with_all = [&](const auto& names) {
				if (std::ranges::any_of(names, [&](const auto& n) {
					return together.contains(n); }))
						together.insert(names.begin(), names.end()); };
			for (size_t i = 0; i < original_spec.size(); ++i)
				if (taken[i]) with_all(in_place[i]);
			for (const auto& g : groups) {
				std::vector<std::string> names;
				for (const htref& o : g.outputs)
					names.push_back(g.name_of(o->get()));
				with_all(names);
			}
		}
		trefs all;
		for (const auto& [name, of] : brought->read) {
			if (!together.contains(name)) continue;
			for (const auto& rule : of.rules)
				all.push_back(as_clause(rule)->get());
		}
		for (const auto& [names, cs] : brought->choices)
			if (together.contains(*names.begin()))
				all.insert(all.end(), cs.begin(), cs.end());
		for (size_t i = 0; i < original_spec.size(); ++i) {
			if (!taken[i] || std::ranges::none_of(in_place[i],
				[&](const auto& n) { return together.contains(n); }))
					continue;
			if (original_spec[i].first.size() != 1) continue;
			// with what it asks of fixed steps
			tref part = from_here(original_spec[i].first.front()->get());
			if (!part) part = original_spec[i].first.front()->get();
			const trefs of_part = always_bodies_of<node>(part);
			all.insert(all.end(), of_part.begin(), of_part.end());
		}
		const htref asks = tau::geth(tau::build_wff_and(all));
		auto kept = [&]() -> result<bool> {
			result<bool> r;
			TAU_TRY(tref body, normalize_non_temp<node>(asks->get()));
			TAU_TRY(const bool plays, alternative_plays_(
				build_wff_always<node>(body), asked,
				always_lookback_of_clause<node>(asked), &kept_form));
			return r.with_value(plays);
		}();
		if (!kept.has_value()) {
			append_rejected_candidate(r, "whether a program keeps the update "
				"and every rule it reads for good could not be decided",
				hidden_free_text<node>(asked), std::move(kept).report());
			return other_way("whether every rule can be kept for good is "
				"not decided");
		}
		const bool plays = kept.value();
		r.merge(std::move(kept));
		if (plays && kept_form.size() != 1)
			return other_way("a program keeps every rule for good");
		if (plays) {
			LOG_DEBUG << "Outputs whose rules a program keeps for good "
				"together: " << together.size();
			kept_names = std::move(together);
			kept_rules = tau::geth(build_wff_always<node>(asks->get()));
			read_anew.push_back(kept_rules);
			// an output that only a rule which has left named is the part's
			// too, with no rule of its own
			for (tref v : tau::get(kept_rules->get()).select_top(
				is_child<node, tau::io_var>))
			{
				const std::string& name = get_var_name<node>(v);
				if (tau::get(v).is_input_variable()
					|| kept_names.contains(name)
					|| now.contains(name) || in_group.contains(name))
						continue;
				auto& of = now[name];
				of.stream = tau::geth(tau::trim2(v));
				of.agree = true;
				kept_names.insert(name);
			}
			// nothing gives way there
			std::erase_if(revised, [&](const auto& part) {
				return std::ranges::any_of(part.first,
					[&](const std::string& n) {
						return kept_names.contains(n); }); });
		}
	}

	// The values the first steps read before the update: a rule that reads one
	// the run does not have is asked for every such value, which the revision
	// operator does.
	const int_t back = always_lookback_of_clause<node>(asked);
	int_t reach = back;
	for (const htref& fm : read_anew) reach = std::max(reach,
		always_lookback_of_clause<node>(fm->get()));
	const int_t whole = run_reach(time_point, reach);
	TAU_TRY(assignment<node> before, values_before_(read_anew, whole));
	for (const htref& fm : read_anew)
		for (tref body : always_bodies_of<node>(fm->get()))
			for (int_t u = time_point; u < whole; ++u) {
				TAU_TRY(tref at_u, tau_lang::update_to_time_point<node>(
					decide_reads_before_zero<node>(
						asked_at_step<node>(body, u), u), u));
				for (tref v : tau::get(at_u).select_top(
					is_child<node, tau::io_var>))
				{
					tref key = tau::get(tau::bf, v);
					if (get_io_time_point<node>(v) < time_point
						&& !memory.contains(key)
						&& !before.contains(key))
						return other_way("it reads a value the run "
							"does not have");
				}
			}

	// Each output is a part of its own. The partition of the streams stays the
	// one the revision operator makes, which joins what a later update of
	// another form has to read together.
	union_find_with_sets<decltype(stream_comp), node> uf(stream_comp);
	create_spec_partition(update, uf);
	uf.merge(output_partition);
	std::vector<htrefs> parts;
	std::vector<std::pair<htrefs, htref>> spec;
	rules_registry rule_parts;
	choices_registry choice_parts;
	kept_registry kept_parts;
	if (kept_rules) create_spec_partition(kept_rules->get(), uf);
	std::set<size_t> placed;
	auto put = [&](const std::string& name) {
		if (kept_names.contains(name)) {
			if (!kept_parts.empty()) return;
			auto of = std::make_shared<kept_together>();
			std::set<size_t> of_groups;
			tref stream = nullptr;
			for (const std::string& n : kept_names)
				if (auto g = in_group.find(n); g != in_group.end()) {
					if (of_groups.insert(g->second).second)
						of->choices.push_back(groups[g->second]);
					stream = tau::trim2(tau::trim(groups[g->second]
						.outputs.front()->get()));
				} else {
					// also one without a rule left: the part speaks of it
					of->rules.push_back(now.at(n));
					stream = now.at(n).stream->get();
				}
			parts.push_back(kept_form);
			spec.emplace_back(htrefs{ kept_rules },
				tau::geth(uf.find(stream)));
			kept_parts.emplace(kept_form[0]->get(), std::move(of));
			return;
		}
		if (auto g = in_group.find(name); g != in_group.end()) {
			if (!placed.insert(g->second).second) return;
			auto& of = groups[g->second];
			const tref body = of.body();
			parts.push_back({ tau::geth(body) });
			spec.emplace_back(htrefs{ tau::geth(
					tau::build_wff_always(body)) },
				tau::geth(uf.find(tau::trim2(
					tau::trim(of.outputs.front()->get())))));
			choice_parts.emplace(body, std::make_shared<
				const output_choices<node>>(std::move(of)));
			return;
		}
		const auto& of = now.at(name);
		if (of.rules.empty()) return;
		const tref body = of.body();
		parts.push_back({ tau::geth(body) });
		spec.emplace_back(htrefs{ tau::geth(tau::build_wff_always(body)) },
			tau::geth(uf.find(of.stream->get())));
		rule_parts.emplace(body, std::make_shared<
			const output_rules<node>>(of));
	};
	for (size_t i = 0; i < original_spec.size(); ++i) {
		if (changed.empty() || !taken[i] || ((by_lookup_(ubt_ctn[i])
			|| kept_of_(ubt_ctn[i]))
			&& std::ranges::none_of(in_place[i], [&](const auto& name) {
				return changed.contains(name)
					|| kept_names.contains(name); })))
		{
			parts.push_back(ubt_ctn[i]);
			spec.push_back(original_spec[i]);
			continue;
		}
		for (const std::string& name : in_place[i]) put(name);
	}
	for (const std::string& name : added)
		if (changed.contains(name)) put(name);

	// the streams the run has stay open: only the update can bring one
	trefs streams{ update, given };
	if (tref written = input_as_written(given)) streams.push_back(written);
	TAU_TRY(auto opened, open_candidate_streams(streams));
	const tref revised_spec = spec_partition_fm(spec);
	LOG_DEBUG << "The update is kept as rules, updated spec: "
		<< LOG_FM(revised_spec);
	update_plan plan = make_update_plan(std::move(parts), std::move(spec),
		std::move(uf), std::move(opened), "");
	plan.constants = constants_;
	for (const auto& [key, _] : far_runs_)
		if (std::ranges::any_of(plan.ubt_ctn, [&](const htrefs& part) {
			return part.size() == 1 && part[0]->get() == key; }))
				plan.kept_far.insert(key);
	plan.rule_parts = std::move(rule_parts);
	plan.choice_parts = std::move(choice_parts);
	plan.kept_parts = std::move(kept_parts);
	plan.spec_str = spec_text_(plan, revised_spec);
	plan.keeps_run = changed.empty();
	for (auto& [_, part] : revised) plan.revised.push_back(std::move(part));
	// A part made of rules is played by them, with no look at later steps. What
	// the texts of the other parts ask of those goes on.
	plan.written_rules = written_rules_;
	pwr_written_rules again;
	again.update = true;
	again.said_at = said_now;
	trefs said;
	if (changed.empty()) for (tref body : always_bodies_of<node>(asked))
		for (tref c : get_cnf_wff_clauses<node>(body)) said.push_back(c);
	for (pwr_written_rules& w : plan.written_rules) {
		const size_t gone = std::erase_if(w.rules, [&](const htref& rule) {
			const auto names = output_names_of<node>(rule->get());
			if (!changed.empty()) return std::ranges::any_of(names,
				[&](const std::string& n) {
					return now.contains(n) || in_group.contains(n); });
			// Every part stays as it was, and what the update says of it
			// again is as new as the update.
			if (w.one_of_several || std::ranges::none_of(said, [&](tref c) {
				return tau::subtree_equals(c, rule->get()); })) return false;
			again.outputs.insert(names.begin(), names.end());
			again.rules.push_back(rule);
			return true;
		});
		if (gone) w.as_one.clear();
	}
	std::erase_if(plan.written_rules, [](const auto& w) {
		return w.rules.empty() && w.others.empty(); });
	if (!again.rules.empty())
		pwr_put_by_age(plan.written_rules, std::move(again));
	plan.warm_up = back;
	for (const auto& [k, v] : before)
		plan.values_before.emplace_back(tau::geth(k), tau::geth(v));
	TAU_TRY_VOID(renew_ages_(*brought, plan));
	return r.with_value(std::optional<update_plan>(std::move(plan)));
}

/** @internal @copydoc interpreter::plan_rules_beside_goals_ @endinternal */
template <NodeType node>
result<std::optional<typename interpreter<node>::update_plan>>
	interpreter<node>::plan_rules_beside_goals_(tref& update, tref given)
{
	result<std::optional<update_plan>> r;
	size_t paths = 0;
	for ([[maybe_unused]] tref c : expression_paths<node>(update))
		if (++paths > 1) return r.with_value(std::nullopt);
	union_find_with_sets<decltype(stream_comp), node> uf(stream_comp);
	const auto pieces = create_spec_partition(update, uf);
	uf.merge(output_partition);
	trefs rules, goals;
	bool revises_choice = false;
	for (const auto& [piece, about] : pieces) {
		auto shares_with = [&](const htref& other) {
			return about && other && uf.connected(about->get(), other->get());
		};
		const bool has_goal = !is_always_only<node>(piece->get());
		if (!about || has_goal || std::ranges::any_of(pieces,
			[&](const auto& other) {
				return !is_always_only<node>(other.first->get())
					&& shares_with(other.second); }))
		{
			goals.push_back(piece->get());
			continue;
		}
		rules.push_back(piece->get());
		for (size_t i = 0; i < ubt_ctn.size()
			&& i < original_spec.size(); ++i)
				revises_choice = revises_choice
					|| (choices_of_(ubt_ctn[i])
						&& shares_with(original_spec[i].second));
	}
	if (!revises_choice || goals.empty()) return r.with_value(std::nullopt);
	TAU_TRY(auto plan, plan_by_rules_(
		unsqueeze_always(build_wff_and<node>(rules)), given));
	// what says nothing new is left to the revision of the whole update
	if (!plan || plan->keeps_run) return r.with_value(std::nullopt);
	update = unsqueeze_always(build_wff_and<node>(goals));
	LOG_DEBUG << "The rules of the update are kept as rules, its goals go on "
		"alone: " << LOG_FM(update);
	return r.with_value(std::move(plan));
}

/** @internal @copydoc interpreter::put_together_ @endinternal */
template <NodeType node>
void interpreter<node>::put_together_(update_plan&& rules, update_plan& plan) {
	std::set<size_t> stay;
	for (const htrefs& part : rules.ubt_ctn)
		if (const auto k = running_part_of(part)) stay.insert(*k);
	std::vector<htrefs> parts;
	std::vector<std::pair<htrefs, htref>> spec;
	std::set<std::string> names;
	auto speaks_of = [&](const std::pair<htrefs, htref>& part) {
		for (const htref& alt : part.first)
			names.merge(output_names_of<node>(alt->get())); };
	for (size_t i = 0; i < plan.ubt_ctn.size(); ++i) {
		const auto k = running_part_of(plan.ubt_ctn[i]);
		if (k && !stay.contains(*k)) {
			speaks_of(plan.spec[i]);
			continue;
		}
		parts.push_back(std::move(plan.ubt_ctn[i]));
		spec.push_back(std::move(plan.spec[i]));
	}
	for (size_t i = 0; i < rules.ubt_ctn.size(); ++i) {
		if (running_part_of(rules.ubt_ctn[i])) continue;
		speaks_of(rules.spec[i]);
		parts.push_back(std::move(rules.ubt_ctn[i]));
		spec.push_back(std::move(rules.spec[i]));
	}
	plan.ubt_ctn = std::move(parts);
	plan.spec = std::move(spec);
	plan.partition.merge(rules.partition);
	plan.rule_parts.merge(rules.rule_parts);
	plan.choice_parts.merge(rules.choice_parts);
	plan.kept_parts.merge(rules.kept_parts);
	plan.said_again.merge(rules.said_again);
	for (auto& [read, value] : rules.values_before)
		if (std::ranges::none_of(plan.values_before, [&](const auto& v) {
			return tree<node>::subtree_equals(v.first->get(), read->get());
		})) plan.values_before.emplace_back(read, value);
	plan.revised.insert(plan.revised.begin(),
		std::make_move_iterator(rules.revised.begin()),
		std::make_move_iterator(rules.revised.end()));
	// as for an update that is made of rules (plan_by_rules_)
	plan.by_parts = plan.keeps_run = false;
	for (pwr_written_rules& w : plan.written_rules)
		if (std::erase_if(w.rules, [&](const htref& rule) {
			return std::ranges::any_of(output_names_of<node>(rule->get()),
				[&](const std::string& n) { return names.contains(n); });
		})) w.as_one.clear();
	std::erase_if(plan.written_rules, [](const auto& w) {
		return w.rules.empty() && w.others.empty(); });
	plan.spec_str = spec_text_(plan, spec_partition_fm(plan.spec));
}

/** @internal @copydoc interpreter::typed_in_the_run_ @endinternal */
template <NodeType node>
result<tref> interpreter<node>::typed_in_the_run_(tref update) {
	using tau = tree<node>;
	result<tref> r;
	if (std::ranges::any_of(tau::get(update).select_top(
		is_child<node, tau::io_var>),
		[](tref v) { return tau::get(v).get_ba_type() == 0; }))
	{
		const trefs streams = tau::get(update).select_top(
			is_child<node, tau::io_var>);
		std::set<std::string> typed_here;
		for (tref v : streams)
			if (tau::get(v).get_ba_type() != 0)
				typed_here.insert(get_var_name<node>(v));
		subtree_map<node, size_t> running;
		for (tref v : streams) {
			if (tau::get(v).get_ba_type() != 0
				|| typed_here.contains(get_var_name<node>(v)))
					continue;
			if (const size_t type = ctx.type_of(v))
				running.emplace(v, type);
		}
		tref typed = infer_ba_types<node>(update,
			running.empty() ? nullptr : &running,
			definitions<node>::instance().get_definition_heads(),
			{ .diagnostics = &r.report() }).first;
		if (!typed) {
			if (!r.report().has_error())
				r.error(code::type_error, "the update could not be typed",
					{{label::value,
						truncate_for_message(TAU_TO_STR(update))}});
			return r;
		}
		return r.with_value(typed);
	}
	return r.with_value(update);
}

/** @internal @copydoc interpreter::plan_update @endinternal */
template <NodeType node>
result<typename interpreter<node>::update_plan>
	interpreter<node>::plan_update(tref update)
{
	result<update_plan> r;
	LOG_TRACE << "plan_update/update: " << LOG_FM(update);
	// Revised, the played formula would lose what it implies: beside `always
	// (o2[t] = 0 || (all x F (o1[t] = x)))`, played as `always o2[t] = 0`, an
	// update to `always o2[t] = 1` leaves `all x F (o1[t] = x)` to be met.
	if (written_spec_)
		return r.with_error(code::unsupported_operation, "this run takes no "
			"update: its specification holds a quantifier around a temporal "
			"operator that is not decided, and the run plays a formula that "
			"implies the specification, so an update would revise that formula "
			"and lose what was written. Make a run of the revised "
			"specification instead");
	// A revised specification has no free variable either: the update is
	// rejected, as one no candidate accepts.
	if (auto names = spec_free_variables<node>(update); !names.empty()) {
		r.warning(spec_free_variables_message(names)
			+ " The update is not applied.");
		last_update.reason = update_refusal::free_variable;
		return r;
	}
	// One namespace of streams: a stream the update names without a type
	// anywhere is the run's stream of that name, and takes the type the
	// run (or a declaration of the session) gives it, as a stream a
	// constant of type tau names without a type does (parse_tau). A stream
	// the run has no type for gets the default type tau. A stream the
	// update types itself keeps that type; where the run types it
	// otherwise, that is a conflict (check_stream_types), and Tau does not
	// guess which type is meant.
	TAU_TRY(update, typed_in_the_run_(update));
	if (!r.merge_take(check_stream_types(update, "the update"))) return r;
	// the early-time rule (early_time.h), while its warnings are switched
	// on. A value on a tau stream is parsed before the run sees it, so a
	// forward reference in an update is seen as the lookback it was
	// shifted into.
	if (auto w = early_time_warning_if_on<node>(update); !w.empty())
		r.warning("the update: " + w);
	// an update that depends on a step that does not exist is refused, for
	// each of the ways an update is played
	{
		// beside a past operator the kept steps can settle what a dropped one
		// would say: asked once they are put in (plan_data_game_update)
		const decided_reads reads = decide_missing_reads_(update,
			!holds_past_operator<node>(update));
		if (reads.read) {
			refuse_missing_read_(r.report(), reads);
			return r;
		}
		if (reads.update != update) LOG_DEBUG << "Update with its reads "
			"of steps that do not exist decided: " << LOG_FM(reads.update);
		update = reads.update;
	}
	// read() has put the conditions an input places on the constants it
	// brings in its value; a formula handed to update() gets them here.
	{
		auto by_names = with_conditions_on_constants(update);
		if (!by_names.has_value()) {
			report why = std::move(by_names).report();
			why.demote_errors_to_warnings();
			r.append(std::move(why));
			r.warning("no update was performed");
			last_update.reason = update_refusal::constant;
			return r;
		}
		update = by_names.value();
	}
	// A constant is one value for the whole run, chosen once: the update
	// reads each constant the run has chosen at its value. An update that
	// agrees with the value is applied; one that contradicts it finds no
	// revision and is declined. Left as a name, the constant was solved
	// again with the update and the run went on with another value.
	const assignment<node> bound = chosen_constants();
	// The update as given: its streams are streams of the revised run even
	// where a value drops one from a formula.
	const tref update_as_given = update;
	// A constant the update brings is chosen from the update's own text
	// as written (its input before parsing folded it, whichever step it
	// came in), not from the run's text, which does not hold its values,
	// nor from the folded update, whose order of values follows the
	// session.
	trefs choice_texts = input_texts_of(update_as_given);
	choice_texts.push_back(update_as_given);
	// A `{ }` block of the update's text that reads a constant the update
	// brings, of finitely many values, was replaced when its input was
	// read by the condition it places on the constant
	// (constants_read_by_condition), which the update's choice of the
	// value reads with the rest. Any other such block is not known to
	// have given its condition (one of another type may have been decided
	// with the constant free): the value the update is planned with could
	// be chosen without it and break the block's requirement. Declined, as
	// an input whose block reads a constant of the run is refused (read).
	// So is an update as given that still holds such a block (one that
	// stands as a value, not compared with 0): no condition replaced it.
	{
		const std::vector<std::string> run_names = held_constant_names();
		std::vector<std::string> brought;
		for (tref t : choice_texts)
			for (tref c : constants_deep<node>(t))
				if (tref u = tau::get(c).find_top(is_uconst<node>)) {
					std::string n = tau::get(u).get_string();
					if (std::ranges::find(run_names, n) == run_names.end()
						&& std::ranges::find(brought, n) == brought.end())
						brought.push_back(std::move(n));
				}
		if (!brought.empty())
			for (tref t : choice_texts)
				if (tref block = block_reading_constant<node>(t, &brought);
					block && (t == update_as_given
						|| constants_read_by_condition<node>(t,
							run_names).empty()))
				{
					r.warning("a `{ }` block of the update reads an "
						"uninterpreted constant the update brings, which "
						"the block was decided without; no update was "
						"performed",
						{{label::value,
							truncate_for_message(TAU_TO_STR(block))}});
					last_update.reason = update_refusal::constant;
					return r;
				}
	}
	constant_choice_text_scope<node> choice_text(std::move(choice_texts),
		true);
	// A constant of the run named in the update with another type (one
	// without an annotation gets the default type tau) is a type error, as
	// a stream of another type is.
	if (auto other = constants_of_other_type<node>(update, bound);
		!other.empty())
	{
		for (const auto& [c, type] : other)
			r.error(code::type_error,
				"the update names an uninterpreted constant the run has "
				"chosen, with another type than the run's; annotate the "
				"constant in the update with its type",
				{{label::value, constant_types_text<node>(c, type,
					"the update")}});
		return r;
	}
	{
		std::vector<std::pair<tref, tref>> read;
		update = read_chosen_constants<node>(update, bound, &read);
		update = read_chosen_constants_deep<node>(update, bound);
		report_read_constants<node>(r, read);
		if (!read.empty()) LOG_DEBUG << "Update with the constants the run "
			"has chosen at their values: " << LOG_FM(update);
	}
	if (plays_data_game()) {
		auto by_game = plan_data_game_update(update_as_given);
		r.append(std::move(by_game).report());
		if (!by_game.has_value()) return r;
		return r.with_assert_check_value(std::move(by_game.value()));
	}
	// Rules that give outputs their values revise such rules by themselves.
	// The update prepared here is the one the revision operator reads below;
	// where preparing it fails, that operator prepares it again and reports.
	tref prepared = nullptr;
	if (revision_by_rules && !revision_by_rule
		&& is_always_only<node>(update))
	{
		const auto refusal = last_update.reason;
		auto at_step = prepare_update_at_time_point(update);
		if (at_step.has_value() && at_step.value()) {
			prepared = at_step.value();
			TAU_TRY(auto by_rules, plan_by_rules_(prepared,
				update_as_given));
			r.merge(std::move(at_step));
			if (by_rules) return r.with_assert_check_value(
				std::move(*by_rules));
		} else last_update.reason = refusal;
	}
	// TODO: shift spec time according to new lookback from update
	tref shifted_update = prepared;
	if (!prepared) {
		TAU_TRY(shifted_update, prepare_update_at_time_point(update));
	}
	if (!shifted_update) return r;
	LOG_DEBUG << "Update shifted to step " << time_point
		<< ", memory substituted, normalized: " << LOG_FM(shifted_update);
	// The clause loop below plays an update as a step formula; a U, R,
	// W, S or T in it (O and H read as S) has no step-by-step
	// continuation, so only the data game plays it. Neither has an update
	// with a temporal operator below a negation (one the normalizer left
	// as written): the loop reads the always and the sometimes statements
	// of a clause, and such an operator is none.
	// So is an update that reads a hidden choice constant of a compiled
	// union or symmetric difference (update_specification): the clause
	// loop takes the first path of the update that it can revise with,
	// whichever value of the constant that path assumes, while the data
	// game chooses the value from the candidates in their order of
	// preference, the running specification kept first.
	if (tau::get(shifted_update).find_top([](tref n) {
		const auto& t = tau::get(n);
		return t.has_child() && sat_needs_ltl_pipeline(t[0].value.nt);
	}) || !temporal_layer_is_positive<node>(shifted_update)
		|| nests_always_or_sometimes<node>(shifted_update)
		|| has_hidden_choice_constant<node>(shifted_update)) {
		LOG_DEBUG << "The update has a U, R, W, S or T, or a temporal "
			"operator below a negation: ask the data game of the "
			"revised spec";
		// keep what r holds already: the early-time warning and the
		// reports of prepare_update_at_time_point
		auto by_game = plan_data_game_update(update_as_given);
		r.append(std::move(by_game).report());
		if (!by_game.has_value()) return r;
		return r.with_assert_check_value(std::move(by_game.value()));
	}

	// The text of a choice says which answers its rules leave, not the rules.
	// The revision operator below could keep none of them where the update
	// rules those answers out.
	std::optional<update_plan> rules_beside;
	if (revision_by_rules && !revision_by_rule && !choice_parts_.empty()
		&& !is_always_only<node>(shifted_update))
	{
		TAU_TRY(rules_beside, plan_rules_beside_goals_(shifted_update,
			update_as_given));
	}

	// The constant time positions in original_spec need to be replaced by
	// present assignments from memory and already executed sometimes
	// statements need to be removed. This working copy does not depend on
	// the update clause, so compute it once for the whole clause loop.
	auto memory_spec = original_spec;
	auto with_memory = [&](tref fm, int_t start) {
		return read_chosen_constants<node>(rewriter::replace<node>(
			drop_fulfilled_goals(fm, start), memory), bound);
	};
	for (size_t i = 0; i < memory_spec.size(); ++i) {
		auto& alts = memory_spec[i].first;
		// the step the goals of this part count from
		const int_t start = part_goal_start(i);
		// update current spec part with memory
		// TODO: maybe update constant time positions to current time point in order to avoid loosing initial conditions on restarting updated specification
		// and with the constants at the values the run chose: the
		// revision decides with them (G(o1[t] = <:c>) at <:c> := 0 is
		// G(o1[t] = 0), which the update G(o1[t] = 1) replaces). The
		// streams a value drops are kept by the run (keep_run_streams).
		// A sometimes statement whose body already held is met: it is
		// no obligation of the revised spec, and testing it against the
		// update would drop the goals still pending with it. Matched
		// before the memory is put in, which can change the statement.
		for (htref& alt : alts)
			alt = tree<node>::geth(with_memory(alt->get(), start));
		LOG_DEBUG << "Running spec part with memory substituted: "
			<< LOG_VAL(alts);
	}

	// Keep the first failed decision. A weaker clause may follow a
	// refutation, but only a decision of the whole update may settle
	// the question left open by a failed check.
	std::vector<std::pair<tref, report>> update_failures;
	std::optional<std::pair<tref, report>> undecided;
	auto reject = [&](tref fm, report&& rep) {
		if (!undecided && !report_refutes(rep))
			undecided.emplace(fm, std::move(rep));
		else update_failures.emplace_back(fm, std::move(rep));
	};
	auto fold_failures = [&]() {
		if (undecided)
			append_rejected_candidate(r, "the update candidate could "
				"not be decided", TAU_TO_STR(undecided->first),
				std::move(undecided->second));
		for (auto& [candidate, rep] : update_failures) {
			append_rejected_candidate(r, "the update candidate was "
				"not accepted", TAU_TO_STR(candidate), std::move(rep));
		}
	};
	// Whether one of @p alts asks a goal that @p by does not.
	auto asks_a_goal_beside = [](const htrefs& alts, tref by) {
		trefs of_update;
		::idni::tau_lang::gather_top_conjuncts<node>(by, of_update);
		return std::ranges::any_of(alts, [&](const htref& alt) {
			trefs cs;
			::idni::tau_lang::gather_top_conjuncts<node>(alt->get(), cs);
			return std::ranges::any_of(cs, [&](tref c) {
				return tau::get(c).child_is(tau::wff_sometimes)
					&& std::ranges::none_of(of_update, [&](tref u) {
						return tau::subtree_equals(u, c); }); });
		});
	};
	// For each clause of update, check if we can do pointwise revision.
	// The revision gives way at the steps the running rules name as well
	// (pwr_free_where_named). Where that form cannot be decided, the clause is
	// planned again without those steps: the update holds as before, and the
	// run goes on.
	tref again = nullptr;
	const expression_paths<node> update_clauses(shifted_update);
	for (auto path = update_clauses.begin();
		again || path != update_clauses.end(); )
	{
		const bool cut_at_own_steps = !again;
		tref clause = again ? again : *path;
		if (cut_at_own_steps) ++path;
		again = nullptr;
		bool gives_way_at_own_steps = false;
		LOG_DEBUG << "Update clause to apply: " << LOG_FM(clause);
		auto current_spec = memory_spec;
		auto current_ubd_ctn = ubt_ctn;
		// The constants chosen once this clause is applied: those of the
		// run, and the ones the clause brings, each solved in the first
		// part and alternative that reads it.
		std::vector<std::pair<htref, htref>> chosen = constants_;
		// The two partitions are parallel by construction
		// (make_interpreter pairs every ubt_ctn entry, including the
		// Mealy initial-output part). Keep the check loud in both
		// builds -- a mismatch would silently pair parts with the
		// wrong continuations below.
		if (current_spec.size() != current_ubd_ctn.size()) {
			fold_failures();
			return r.with_assert_check_error(code::internal_error,
				"interpreter::update found the spec partition and "
				"the continuation partition out of step; refusing "
				"the update");
		}
		// The parts the clause revises and those it adds are decided
		// from the deepest lookback of its always statements, reading
		// no step before their start. Whether their first steps have a
		// solution with the values the run played is asked apart
		// (plays_from_here).
		const int_t aw_warm_up = always_lookback_of_clause<node>(clause);
		union_find_with_sets<decltype(stream_comp), node> uf(stream_comp);
		auto upd_partition = create_spec_partition(clause, uf);
		// Merge current output_partition into uf
		uf.merge(output_partition);
		// Merge now overlapping spec parts
		// B4: the continuation of a conjunction is not the conjunction
		// of continuations (sometimes-parts interact in
		// transform_to_execution), so merged parts are marked here and
		// their continuation recomputed below via get_executable_spec.
		std::vector<bool> part_merged(current_spec.size(), false);
		for (size_t i = 0; i < current_spec.size(); ++i) {
			// A part with no representative has no output stream
			// (or uninterpreted constant) to revise: it is an
			// input-only constraint, or the Mealy initial-output
			// part make_interpreter adds; it never merges
			// and never receives an update.
			if (!current_spec[i].second) continue;
			for (size_t j = i+1; j < current_spec.size(); ++j) {
				// If no output/uninterpreted constant present, skip
				if (!current_spec[j].second) continue;
				if (uf.connected(current_spec[i].second->get(), current_spec[j].second->get())) {
					// Merged part alternatives: the cross
					// product of both parts' alternatives
					// in lexicographic preference order --
					// (⋁A)∧(⋁B) with the stronger pairs
					// tried first. Structural duplicates
					// are dropped keeping the earliest
					// (strongest) position -- hash-consing
					// makes the built conjunction tref the
					// structural identity -- matching the
					// dedup pointwise_revision already
					// applies to its own result.
					htrefs merged;
					std::unordered_set<tref> seen;
					merged.reserve(current_spec[i].first.size()
						* current_spec[j].first.size());
					for (const htref& a : current_spec[i].first)
						for (const htref& b : current_spec[j].first) {
							// a∧a ≡ a: keep the pair flat
							tref m = a->get() == b->get()
								? a->get()
								: tau::build_wff_and(
									a->get(),
									b->get());
							if (seen.insert(m).second)
								merged.push_back(
									tree<node>::geth(m));
						}
					current_spec[i].first = std::move(merged);
					part_merged[i] = true;
					LOG_DEBUG << "Spec parts share an output with the "
						"update and are merged: "
						<< LOG_VAL(current_spec[i].first);
					// j is a bounded container index.
					erase_at(current_spec, j);
					erase_at(current_ubd_ctn, j);
					erase_at(part_merged, j);
					--j;
				}
			}
		}
		// Collect overlapping update parts
		// Initialize the collected updates for current spec parts
		trefs collected_updates(current_spec.size(), tau::_T());
		for (size_t i = 0; i < current_spec.size(); ++i) {
			// If no output/uninterpreted constant present, skip
			if (!current_spec[i].second) continue;
			for (size_t j = 0; j < upd_partition.size(); ++j) {
				// If no output/uninterpreted constant present, skip
				if (!upd_partition[j].second) continue;
				// Check if current spec part overlaps with current update part
				if (uf.connected(current_spec[i].second->get(), upd_partition[j].second->get())) {
					// Add current update part to update collection
					collected_updates[i] = tau::build_wff_and(collected_updates[i], upd_partition[j].first->get());
					// Now remove update part from upd_partition.
					erase_at(upd_partition, j);
					--j;
				}
			}
		}
		// Unsqueeze always statements in current_spec and collected_updates
		for (auto& [part_alts, _] : current_spec) {
			// Unsqueeze always parts in each alternative
			for (htref& alt : part_alts) alt = tree<node>::geth(
				unsqueeze_always(alt->get()));
		}
		for (tref& upd: collected_updates) {
			// Unsqueeze always parts in upd
			upd = unsqueeze_always(upd);
		}
		// Now do pointwise revision on each part of current spec with collected_updates
		std::unordered_set<tref> kept_far;
		// the continuations that play an alternative by its always body
		// (update_plan::body_played)
		std::unordered_map<tref, tref> body_played;
		// the parts the clause revises (update_plan::revised)
		std::vector<typename update_plan::revised_part> revised_parts;
		// the values of the steps before the revision that the first
		// steps of the parts it builds read (update_plan::values_before)
		assignment<node> values_before;
		// Whether the part with alternatives @p alts and continuations
		// @p ctns plays from the values the run played, @p by its part of
		// the update: the continuations are decided from a start of
		// their own, with no step before it.
		auto plays_from_here = [&](const htrefs& alts, const htrefs& ctns,
			tref by) -> result<bool>
		{
			result<bool> r;
			const int_t ut = whole_from_of(ctns, aw_warm_up);
			TAU_TRY(assignment<node> values, values_before_(alts, ut));
			for (const auto& [k, v] : values) values_before.emplace(k, v);
			return plays_from_here_(alts, ctns, body_played, by, ut,
				values);
		};
		// Whether @p plays, the answer of plays_from_here, lets the clause
		// stand; else it is rejected.
		auto accept_from_here = [&](tref by, result<bool>&& plays) {
			if (plays.has_value() && plays.value()) {
				r.merge(std::move(plays));
				return true;
			}
			report why = std::move(plays).report();
			if (!why.has_error()) why.error(code::unsat, "the update has "
				"no program from the values the run played before it");
			LOG_DEBUG << "The clause is rejected at step " << time_point
				<< ", reading the values the run played: " << LOG_FM(by);
			reject(by, std::move(why));
			return false;
		};
		// the outputs of the parts the update replaces as a whole
		std::set<std::string> replaced;
		// the outputs of the parts it writes anew, whose texts say no more
		// what is asked of steps that are over
		std::set<std::string> asked_from_now_on;
		bool update_valid = true;
		// Whether the clause rebuilds a part (a revision, a merge) or
		// adds one. When it does neither, every part stays as it was,
		// and the specification plays on as it did (update_plan).
		bool rebuilds = false;
		for (size_t i = 0; i < current_spec.size(); ++i) {
			// A part with no update keeps its spec; its continuations
			// only need recomputing when the part was merged (B4).
			bool need_recompute = part_merged[i];
			// the clause of the update the part is revised by
			tref revised_by = nullptr;
			std::set<std::string> outputs_before;
			for (const htref& alt : current_spec[i].first)
				outputs_before.merge(output_names_of<node>(alt->get()));
			if (!tau::get(collected_updates[i]).equals_T()) {
				LOG_DEBUG << "Pointwise revision of the part "
					<< LOG_FM(part_alts_fm<node>(current_spec[i].first))
					<< " by " << LOG_FM(collected_updates[i]);
				for (htref& alt : current_spec[i].first)
					alt = tree<node>::geth(
						fixed_steps_asked_until_played<node>(
							alt->get(), (int_t)time_point, true));
				std::optional<std::vector<rules_given_way>> by_rule;
				bool own_steps = cut_at_own_steps;
				auto revision_r = pointwise_revision(
					current_spec[i].first,
					collected_updates[i], time_point, true,
					&revised_by, aw_warm_up, true, &own_steps,
					&by_rule);
				if (own_steps) gives_way_at_own_steps = true;
				// An empty optional is a decided rejection. A missing
				// result or a failure report carries no such verdict.
				tref part = part_alts_fm<node>(current_spec[i].first);
				if (!revision_r.has_value() || revision_r.has_error()) {
					reject(part, std::move(revision_r).report());
					update_valid = false;
					break;
				}
				update_failures.emplace_back(part,
					std::move(revision_r).report());
				if (!revision_r.value()) {
					update_valid = false;
					break;
				}
				htrefs revision = std::move(*revision_r.value());
				LOG_DEBUG << "Revised part: " << LOG_VAL(revision);
				// The order of alternatives is observable: the first
				// one that can play the step wins. Equal disjunctions
				// can have different preferences. Compare each position
				// and skip the trace decision if the counts differ.
				const auto& previous = current_spec[i].first;
				bool unchanged = revision.size() == previous.size();
				bool same_text = unchanged;
				for (size_t k = 0; unchanged && k < revision.size(); ++k) {
					tref old_fm = previous[k]->get();
					tref new_fm = revision[k]->get();
					if (tau::subtree_equals(old_fm, new_fm)) continue;
					same_text = false;
					unchanged = false;
					// No semantic fallback on arithmetic (B11).
					auto arith = [](const htref& alt) { return
						pwr_contains_arith_content<node>(alt->get()); };
					if (std::ranges::any_of(previous, arith)
						|| std::ranges::any_of(revision, arith)) break;
					// The two are the same when, from this step on
					// and whatever was played before, a step the one
					// plays meets what only the other states. Equal
					// traces of the two from step 0 on are not
					// enough. Under `always o1[t] = 0` alone,
					// `always (o1[t] = 0 && (o1[t-2] = 0 || o2[t] = 1))`
					// has the same traces, but where o1 was 1 two
					// steps ago, before the first rule held, the
					// second one asks o2 = 1.
					auto meets = [&](const htrefs& list, tref played,
						tref asked)
					{
						trefs held, stated, others, alts;
						::idni::tau_lang::gather_top_conjuncts<node>(
							played, held);
						::idni::tau_lang::gather_top_conjuncts<node>(
							asked, stated);
						for (tref c : stated)
							if (std::ranges::none_of(held, [&](tref h) {
								return tau::subtree_equals(h, c); }))
								others.push_back(c);
						if (others.empty()) return true;
						for (const htref& alt : list)
							alts.push_back(alt->get());
						auto m = pwr_rules_keep<node>(alts,
							build_wff_and<node>(others), time_point,
							std::max<int_t>(time_point,
								formula_time_point), played);
						const bool met = m.has_value() && m.value();
						update_failures.emplace_back(new_fm,
							std::move(m).report());
						return met;
					};
					unchanged = meets(previous, old_fm, new_fm)
						&& meets(revision, new_fm, old_fm);
				}
				// A kept part plays on with its continuations, and its
				// goals keep counting from where they did (update());
				// the goals of the clause count from this step. Kept,
				// the part meets a goal of the clause only when that
				// goal is the same obligation from either step
				// (goal_depends_on_start). A goal that differs (it
				// reads an earlier step, say) and that the part holds
				// already, or that the part implies only in the
				// semantic fallback, rebuilds the part from this step:
				// one witness from here on then meets both. A part
				// whose always statements imply the goal (the revision
				// is the part, without the goal) meets it from any
				// step, and is kept.
				if (unchanged && part_goal_start_of(current_ubd_ctn[i])
					< (int_t)time_point)
				{
					trefs clause_cs, part_cs;
					::idni::tau_lang::gather_top_conjuncts<node>(
						collected_updates[i], clause_cs);
					for (const htref& alt : current_spec[i].first)
						::idni::tau_lang::gather_top_conjuncts<
							node>(alt->get(), part_cs);
					for (tref c : clause_cs) {
						if (!tau::get(c).child_is(
							tau::wff_sometimes)
							|| !goal_depends_on_start<node>(c))
								continue;
						if (!same_text || std::ranges::find(
							part_cs, c) != part_cs.end())
						{
							LOG_DEBUG << "The update issues "
								"again a pending goal that "
								"counts from its start: the "
								"part is rebuilt: "
								<< LOG_FM(c);
							unchanged = false;
							break;
						}
					}
				}
				if (!unchanged) {
					if (revised_by) revised_parts.push_back({
						current_spec[i].first, tau::geth(revised_by),
						revision.size() == 1 && tau::subtree_equals(
							revision[0]->get(), revised_by),
						revision.size() != previous.size(),
						/* keeps_the_rest */ false,
						std::move(by_rule) });
					if (std::ranges::all_of(revision, [&](const htref& alt) {
						return tau::subtree_equals(alt->get(),
							pwr_without_past_constraints<node>(
								alt->get(), (int_t)time_point)); }))
							asked_from_now_on.insert(
								outputs_before.begin(),
								outputs_before.end());
					current_spec[i].first =
						std::move(revision);
					need_recompute = true;
				} else LOG_DEBUG << "The revision leaves the part "
					"unchanged";
			}
			if (!need_recompute) {
				// a registered part kept as it was stays registered
				if (far_of_(current_ubd_ctn[i]))
					kept_far.insert(current_ubd_ctn[i][0]->get());
				continue;
			}
			rebuilds = true;
			// A part recomputed here holds a part of the clause: a
			// merge joins two parts only through one.
			auto build_part = [&]() -> bool {
				tref part_before_cpc = part_alts_fm<node>(
					current_spec[i].first);
				// its fixpoint lines name the flags as renamed below
				fixpoint_trace_hold held;
				std::vector<std::optional<std::pair<tref, tref>>>
					by_body;
				auto cpc_r = compute_part_continuations(
					current_spec[i].first, current_ubd_ctn[i],
					time_point, &chosen, aw_warm_up, &by_body);
				if (!cpc_r.has_value()) {
					reject(part_before_cpc, std::move(cpc_r).report());
					return false;
				}
				update_failures.emplace_back(part_before_cpc,
					std::move(cpc_r).report());
				std::map<std::string, std::string> renamed;
				keep_flags_apart<node>(current_ubd_ctn, i, &renamed);
				held.release(renamed);
				// as the flags are renamed: the body reads none, and
				// the disjunction after it is the second operand
				for (size_t k = 0; k < by_body.size()
					&& k < current_ubd_ctn[i].size(); ++k)
				{
					if (!by_body[k]) continue;
					tref c = current_ubd_ctn[i][k]->get();
					const auto& [body, after] = *by_body[k];
					if (!after) {
						if (tau::subtree_equals(c, body))
							body_played.emplace(c, nullptr);
						continue;
					}
					const auto& ct = tau::get(c);
					if (ct.child_is(tau::wff_and)
						&& tau::subtree_equals(ct[0].first(), body))
							body_played.emplace(c, ct[0].second());
				}
				return true;
			};
			if (!build_part()) {
				update_valid = false;
				break;
			}
			if (!revised_by) continue;
			// The values the run played may rule out, at the first
			// steps, a running specification that goes with the update
			// from a start of its own: the update alone then follows its
			// alternatives, and plays at the steps where none of them
			// solves. So it does where each alternative holds for some
			// inputs only: none of them answers every input, and a step
			// one of them plays could be the last with a solution.
			auto plays = plays_from_here(current_spec[i].first,
				current_ubd_ctn[i], revised_by);
			const bool none_answers = std::ranges::all_of(
				current_ubd_ctn[i], [&](const htref& c) {
					return body_played.contains(c->get()); });
			// The update alone would drop every running goal of the part,
			// and those values may rule out only some of them. The game of
			// the revised specification gives them up one by one.
			if (plays.has_value() && !plays.value()
				&& asks_a_goal_beside(current_spec[i].first, revised_by))
			{
				LOG_DEBUG << "The values the run played rule out the part "
					"with its goals: ask the data game which can stay";
				const auto refusal = last_update.reason;
				auto by_game = plan_data_game_update(update_as_given);
				if (by_game.has_value()) {
					fold_failures();
					r.merge(std::move(plays));
					r.append(std::move(by_game).report());
					return r.with_assert_check_value(
						std::move(by_game.value()));
				}
				last_update.reason = refusal;
				append_rejected_candidate(r, "the data game does not play "
					"the update with a goal of the running specification",
					TAU_TO_STR(update), std::move(by_game).report());
			}
			if (plays.has_value() && (!plays.value() || none_answers)
				&& std::ranges::none_of(current_spec[i].first,
					[&](const htref& alt) { return tau::subtree_equals(
						alt->get(), revised_by); }))
			{
				LOG_DEBUG << (plays.value()
					? "No alternative answers every input: "
					: "No program from the values the run played: ")
					<< "the update alone follows the alternatives";
				r.merge(std::move(plays));
				current_spec[i].first.push_back(tau::geth(revised_by));
				if (!build_part()) {
					update_valid = false;
					break;
				}
				plays = plays_from_here(current_spec[i].first,
					current_ubd_ctn[i], revised_by);
			}
			if (!accept_from_here(revised_by, std::move(plays))) {
				update_valid = false;
				break;
			}
			if (std::ranges::all_of(current_spec[i].first,
				[&](const htref& alt) { return tau::subtree_equals(
					alt->get(), revised_by); }))
						replaced.merge(outputs_before);
		}
		if (undecided && gives_way_at_own_steps) {
			LOG_DEBUG << "The revision that gives way at the steps the "
				"running rules name is not decided: once more without them";
			hide_superseded_unknowns(undecided->second);
			update_failures.push_back(std::move(*undecided));
			undecided.reset();
			again = clause;
			continue;
		}
		if (undecided) break;
		if (!update_valid) continue;
		// Here, all pointwise revisions were successful
		// We now add the remaining update parts left in upd_partition
		if (!upd_partition.empty()) rebuilds = true;
		for (auto& upd : upd_partition) {
			tref clause_t = upd.first->get();
			// its fixpoint lines name the flags as renamed below
			fixpoint_trace_hold held;
			auto new_ubd_ctn_r = get_executable_spec(clause_t, time_point,
				&chosen, aw_warm_up, nullptr, own_step_use::revised);
			upd.first = tree<node>::geth(clause_t);
			if (!new_ubd_ctn_r.has_value()) {
				LOG_DEBUG << "New update part is not executable: the "
					"clause is rejected: " << LOG_FM(clause_t);
				reject(clause_t, std::move(new_ubd_ctn_r).report());
				update_valid = false;
				break;
			}
			tref new_ubd = new_ubd_ctn_r.value();
			r.merge(std::move(new_ubd_ctn_r));
			LOG_DEBUG << "Update part shares no output with the spec, "
				"added as a new part: " << LOG_FM(clause_t);
			current_ubd_ctn.push_back(
				{ tree<node>::geth(new_ubd) });
			std::map<std::string, std::string> renamed;
			keep_flags_apart<node>(current_ubd_ctn,
				current_ubd_ctn.size() - 1, &renamed);
			held.release(renamed);
			current_spec.emplace_back(htrefs{ upd.first },
				upd.second);
			if (!accept_from_here(clause_t, plays_from_here(
				current_spec.back().first, current_ubd_ctn.back(),
				clause_t)))
			{
				update_valid = false;
				break;
			}
		}
		if (undecided) break;
		if (!update_valid) continue;
		// Here, all update parts were successful
		// The unbound continuation from start_time is possible for all parts,
		// so it is safe to swap the current spec by update_unbound.
		// This clause won. If a stream fails to open, stop here with
		// that error. No other clause may replace the winning one.
		fold_failures();
		trefs alts_of_spec;
		for (const auto& [part_alts, _] : current_spec)
			for (const htref& alt : part_alts)
				alts_of_spec.push_back(alt->get());
		// the update as given, and as written before the run's values
		// were put in its input: a stream it names stays the run's
		// (open_candidate_streams keeps the run's streams too)
		alts_of_spec.push_back(update_as_given);
		if (tref written = input_as_written(update_as_given))
			alts_of_spec.push_back(written);
		auto opened = open_candidate_streams(alts_of_spec);
		r.append(std::move(opened).report());
		if (!opened.has_value()) return r;
		tref updated_spec = spec_partition_fm(current_spec);
		LOG_DEBUG << "Update clause accepted, updated spec: "
			<< LOG_FM(updated_spec);
		update_plan plan = make_update_plan(std::move(current_ubd_ctn),
			std::move(current_spec), std::move(uf),
			std::move(opened.value()), "");
		plan.spec_str = spec_text_(plan, updated_spec);
		plan.constants = std::move(chosen);
		plan.kept_far = std::move(kept_far);
		plan.body_played = std::move(body_played);
		plan.by_parts = true;
		plan.revised = std::move(revised_parts);
		plan.written_rules = written_rules_;
		{
			// Before the first text every part is written down, but one that
			// is made of rules or choices (plan_by_rules_); such a part once
			// this update makes another one of it. What it asks can be newer
			// than texts that are here already, and one part can hold what
			// several updates said.
			const bool first = plan.written_rules.empty();
			std::map<int_t, trefs> said;
			for (size_t i = 0; i < memory_spec.size(); ++i) {
				if (i < ubt_ctn.size() && (by_lookup_(ubt_ctn[i])
					|| kept_of_(ubt_ctn[i])))
				{
					if (std::ranges::none_of(plan.ubt_ctn,
						[&](const htrefs& part) { return part.size() == 1
							&& part[0]->get() == ubt_ctn[i][0]->get(); }))
								said_by_(ubt_ctn[i], said);
					continue;
				}
				if (!first) continue;
				const auto& part_alts = memory_spec[i].first;
				for (const htref& alt : part_alts) {
					pwr_written_rules text = rules_as_written<node>(
						alt->get(), part_alts.size() > 1, false);
					if (i < part_ages_.size())
						text.said_at = part_ages_[i].said_at;
					pwr_put_by_age(plan.written_rules, std::move(text));
				}
				if (i < part_ages_.size() && part_alts.size() == 1)
					for (const auto& [asked, at] : part_ages_[i].said_again)
						for (const htref& c : asked)
							said[at].push_back(c->get());
			}
			for (const auto& [at, clauses] : said) {
				pwr_written_rules text = rules_as_written<node>(
					with_memory(tau::build_wff_always(
						build_wff_and<node>(clauses)), 0), false, at > 0);
				text.said_at = at;
				pwr_put_by_age(plan.written_rules, std::move(text));
			}
		}
		{
			// with the values chosen for the constants it brings
			pwr_written_rules newest = rules_as_written<node>(
				read_chosen_constants<node>(clause, plan.constants),
				false, true);
			newest.said_at = updates_taken_ + 1;
			// the same update once more keeps what was made of it
			if (!plan.written_rules.empty() && std::ranges::equal(
				plan.written_rules.front().rules, newest.rules, {},
				[](const htref& h) { return h->get(); },
				[](const htref& h) { return h->get(); }))
					newest.as_one = std::move(
						plan.written_rules.front().as_one);
			// A rule goes with its part, and one the update repeats is
			// asked with the update.
			// The rules of a part say what its text says: a run that starts
			// again (reset) plays both from step 0 on, and a rule that began
			// later there than the text has it would ask something else.
			for (pwr_written_rules& w : plan.written_rules) {
				for (htref& rule : w.rules)
					if (std::ranges::any_of(output_names_of<node>(
						rule->get()), [&](const std::string& n) {
							return asked_from_now_on.contains(n); }))
						rule = tau::geth(pwr_asked_from<node>(
							rule->get(), (int_t)time_point));
				const size_t gone = std::erase_if(w.rules,
					[&](const htref& rule) {
					return tau::get(rule->get()).equals_T()
						|| std::ranges::any_of(output_names_of<node>(
						rule->get()), [&](const std::string& n) {
							return replaced.contains(n); })
						|| std::ranges::any_of(newest.rules,
							[&](const htref& now) {
								return tau::subtree_equals(
									now->get(), rule->get()); });
				});
				if (gone) w.as_one.clear();
			}
			pwr_said_once<node>(plan.written_rules, (int_t)time_point);
			// what no text asks any more leaves the parts it touched
			for (const pwr_written_rules& w : plan.written_rules)
				if (w.update && w.rules.empty()) {
					newest.outputs.insert(
						w.outputs.begin(), w.outputs.end());
					newest.others.insert(
						w.others.begin(), w.others.end());
				}
			std::erase_if(plan.written_rules, [](const auto& w) {
				return w.update && w.rules.empty(); });
			pwr_put_by_age(plan.written_rules, std::move(newest));
		}
		plan.keeps_run = !rebuilds;
		plan.warm_up = aw_warm_up;
		for (const auto& [k, v] : values_before)
			plan.values_before.emplace_back(tau::geth(k), tau::geth(v));
		trefs at_every_step;
		for (tref body : always_bodies_of<node>(clause))
			at_every_step.push_back(build_wff_always<node>(body));
		if (!at_every_step.empty()) {
			TAU_TRY(const auto said, read_rules_(from_here_(
				tau::build_wff_and(at_every_step))));
			if (said) {
				TAU_TRY_VOID(renew_ages_(*said, plan));
			}
		}
		if (rules_beside) put_together_(std::move(*rules_beside), plan);
		return r.with_assert_check_value(std::move(plan));
	}
	// An update whose disjuncts no single clause of the safety pipeline
	// plays (the system picks one by the inputs) may still be played by
	// the data game of the revised specification.
	size_t update_paths = 0;
	for ([[maybe_unused]] tref c : expression_paths<node>(shifted_update))
		if (++update_paths > 1) break;
	// So may one left undecided that only adds outputs: it revises no running
	// rule, and the game reads the values the run played.
	const bool only_adds = undecided && std::ranges::none_of(
		tau::get(update).select_top(is_child<node, tau::io_var>),
		[&](tref v) { return !tau::get(v).is_input_variable()
			&& outputs.contains(canonize<node>(v)); });
	if (update_paths > 1 || only_adds
		|| realizability_has_game_operators<node>(shifted_update))
	{
		LOG_DEBUG << "No update clause accepted: ask the data game of the "
			"revised spec";
		auto by_game = plan_data_game_update(update_as_given);
		if (by_game.has_value() || by_game.report().has_error()) {
			fold_failures();
			r.append(std::move(by_game).report());
			if (!by_game.has_value()) return r;
			return r.with_assert_check_value(std::move(by_game.value()));
		}
		append_rejected_candidate(r, "the data game of the revised "
			"specification does not play the update either", TAU_TO_STR(update),
			std::move(by_game).report());
	}
	if (undecided) {
		auto [candidate, rep] = std::move(*undecided);
		undecided.reset();
		fold_failures();
		demote_errors_with_code(rep, code::unsat);
		const code failed = last_error_code(rep).value_or(code::solver_error);
		r.append(std::move(rep));
		return r.with_error(failed,
			"the updated specification could not be decided",
			{{label::value, truncate_for_message(TAU_TO_STR(candidate))}});
	}
	fold_failures();
	r.warning("the update is not accepted; no update was performed");
	return r;
}

// The union @p fm with the clauses that differ in a condition on fixed steps only as one
// clause: `(i3[4] = 0 && F A) || (o2[4] = 0 && F A)` as `G (i3[4] = 0 || o2[4] = 0) &&
// F A`, and `G (i3[4] = 0 && B) || G (o2[4] = 0 && B)` as `G (i3[4] = 0 || o2[4] = 0) &&
// G B`. Such a condition says the same at every step, so both sides ask the same. A value
// of type tau is written in the first form, whatever the text it was typed as.
// Not where a clause has a choice Tau adds for a union: its sides are sets of programs.
template <NodeType node>
static tref with_conditions_whole(tref fm) {
	using tau = tree<node>;
	if (!tau::get(fm).child_is(tau::wff_or)
		|| has_hidden_choice_constant<node>(fm)) return fm;
	struct clauses { tref first; trefs rest; tref condition; size_t count; };
	std::vector<clauses> groups;
	for (tref clause : get_dnf_wff_clauses<node>(fm)) {
		trefs conjuncts, rest;
		tref condition = tau::_T();
		auto add = [&](tref c, bool always) {
			if (is_fact_of_steps<node>(c)) condition = tau::build_wff_and(
				condition, c);
			else rest.push_back(always ? tau::build_wff_always(c) : c);
		};
		::idni::tau_lang::gather_top_conjuncts<node>(clause, conjuncts);
		for (tref c : conjuncts) {
			if (!tau::get(c).child_is(tau::wff_always)
				|| goal_body_nests_temporal<node>(tau::trim2(c)))
			{
				add(c, false);
				continue;
			}
			trefs bodies;
			::idni::tau_lang::gather_top_conjuncts<node>(
				tau::trim2(c), bodies);
			for (tref b : bodies) add(b, true);
		}
		auto holds = [](const trefs& fs, tref f) {
			return std::ranges::any_of(fs, [&](tref g) {
				return tau::subtree_equals(f, g); }); };
		auto it = std::ranges::find_if(groups, [&](const clauses& g) {
			return std::ranges::all_of(rest, [&](tref f) {
					return holds(g.rest, f); })
				&& std::ranges::all_of(g.rest, [&](tref f) {
					return holds(rest, f); }); });
		if (it == groups.end()) groups.push_back(
			{ clause, std::move(rest), condition, 1 });
		else {
			it->condition = tau::build_wff_or(it->condition, condition);
			++it->count;
		}
	}
	if (std::ranges::all_of(groups, [](const clauses& g) {
		return g.count == 1; })) return fm;
	tref joined = nullptr;
	for (const clauses& g : groups) {
		tref one = g.first;
		if (g.count > 1) {
			one = tau::build_wff_always(g.condition);
			for (tref f : g.rest) one = tau::build_wff_and(one, f);
		}
		joined = joined ? tau::build_wff_or(joined, one) : one;
	}
	return joined;
}

// @p fm, an update, with each condition on uninterpreted constants that stands
// beside its always and sometimes statements in an always statement: `G A && <:c> = 1`
// as `G A && G <:c> = 1`. A constant has one value for the whole run, so the two say
// the same. The revision of a running rule reads the always and the sometimes
// statements of an update only, and gave the constant the value that keeps the rule.
// So is a condition on fixed steps beside a goal, and it stays whole: the sides of
// `(i3[4] = 1 -> o2[4] = 0) && F A` would be two updates to try one by one, and no
// program can promise the first, i3[4] = 0. A normal form has these sides apart already
// (with_conditions_whole).
// Not for a choice Tau adds for a union, nor for an update of no such statement.
template <NodeType node>
static tref conditions_as_statements(tref fm) {
	using tau = tree<node>;
	const bool has_goal = !is_always_only<node>(fm);
	auto temporal = [](tref n) {
		return tau::get(n).find_top([](tref m) {
			const auto& t = tau::get(m);
			return is_child_temporal_quantifier<node>(m)
				|| (t.is(tau::wff) && t.has_child()
					&& sat_needs_ltl_pipeline(t[0].value.nt));
		}) != nullptr;
	};
	auto walk = [&](auto&& self, tref n) -> tref {
		const auto& t = tau::get(n);
		if (temporal(n)) {
			const bool conj = t.child_is(tau::wff_and);
			if (!conj && !t.child_is(tau::wff_or)) return n;
			tref l = self(self, t[0].first());
			tref r = self(self, t[0].second());
			if (l == t[0].first() && r == t[0].second()) return n;
			return conj ? tau::build_wff_and(l, r)
				: tau::build_wff_or(l, r);
		}
		const bool of_constants = t.find_top(is_uconst<node>)
			&& !has_hidden_choice_constant<node>(n)
			&& !t.find_top(is_child<node, tau::io_var>)
			&& !t.find_top(is<node, tau::constraint>);
		const bool of_steps = has_goal && is_fact_of_steps<node>(n)
			&& !has_hidden_choice_constant<node>(n);
		return of_constants || of_steps ? tau::build_wff_always(n) : n;
	};
	if (!temporal(fm)) return fm;
	fm = with_conditions_whole<node>(fm);
	return walk(walk, fm);
}

/** @internal @copydoc interpreter::prepare_update_at_time_point @endinternal */
template <NodeType node>
result<tref> interpreter<node>::prepare_update_at_time_point(tref update) {
	result<tref> r;
	const bool reads_past = holds_past_operator<node>(update);
	// an update that reduced to F
	if (tau::get(update).equals_F()) {
		r.warning("the update reduces to F; no update was performed");
		return r.with_value(nullptr);
	}
	// the constant time positions in update are seen relative to
	// time_point, i.e. time point 0 is shifted to time_point. So are its
	// time constraints: an update's clock counts the step it takes effect
	// at as 0, and the revised specification reads every constraint on the
	// run's clock, where the running parts keep theirs.
	// Each of those moves adds time_point to a fixed step or to the numeral
	// of a time constraint: a sum past the last time point Tau represents
	// is refused, where it would wrap around to a negative time point.
	if (auto past = moved_past_last_time_point<node>(update, time_point))
		return r.with_error(code::unsupported_operation, *past);
	update = shift_time_constraints<node>(update, time_point, true);
	trefs io_vars = tau::get(update).select_top(is_child<node, tau::io_var>);
	tref shifted = shift_const_io_vars_in_fm<node>(update, io_vars,
		time_point);
	if (tau::get(shifted).equals_F()) {
		r.warning("the constant time position is below 0; no update was performed");
		last_update.reason = update_refusal::history;
		return r.with_value(nullptr);
	}
	io_vars = tau::get(shifted).select_top(is_child<node, tau::io_var>);
	// The run keeps its last steps (revision_history_steps): a fixed step
	// older than them is a value the run does not have, as a step below 0
	// is, whether or not memory still holds that step for the running
	// specification.
	{
		const int_t oldest = oldest_kept_step();
		for (tref v : io_vars) {
			if (!is_io_initial<node>(v)) continue;
			const int_t pos = get_io_time_point<node>(v);
			if (pos >= oldest) continue;
			// name the stream, so the skip is traceable to the read
			r.warning("the update reads step " + std::to_string(pos)
				+ ", before step " + std::to_string(oldest)
				+ ", the oldest the run keeps (stream "
				+ get_var_name<node>(v) + ", revision-history-steps "
				+ std::to_string(revision_history_steps)
				+ "); no update was performed",
				{{label::value, TAU_TO_STR(v)}});
			last_update.reason = update_refusal::history;
			return r.with_value(nullptr);
		}
	}
	// Memory keeps only the rows the running specification still reads; a
	// fixed step before the current one that it dropped is read from the
	// run's history, which keeps the steps checked above.
	subtree_map<node, tref> recorded;
	for (tref v : io_vars) {
		if (!is_io_initial<node>(v)) continue;
		const int_t pos = get_io_time_point<node>(v);
		tref key = tau::get(tau::bf, v);
		if (pos >= time_point || memory.contains(key)) continue;
		if (tref x = history_.value(get_var_name<node>(v),
			tau::get(v).get_ba_type(), tau::get(v).is_input_variable(),
			pos))
				recorded.emplace(key, x);
	}
	if (!recorded.empty()) {
		shifted = rewriter::replace<node>(shifted, recorded);
		io_vars = tau::get(shifted).select_top(
			is_child<node, tau::io_var>);
	}
	if (!is_memory_access_valid(io_vars)) {
		last_update.reason = update_refusal::history;
		// Name the first value the run lacks, as the checks above name the
		// step they refuse: neither the history nor memory holds it (a
		// stream the run never had, or a step it did not record).
		for (tref v : io_vars) {
			if (!is_io_initial<node>(v)
				|| get_io_time_point<node>(v) >= time_point
				|| memory.contains(tau::get(tau::bf, v))) continue;
			r.warning("the update reads " + get_var_name<node>(v)
				+ " at step " + std::to_string(get_io_time_point<node>(v))
				+ ", a value the run does not have (neither its history "
				"nor its memory holds one); no update was performed",
				{{label::value, TAU_TO_STR(v)}});
			return r.with_value(nullptr);
		}
		r.warning("the update reads a value the run does not have; "
			"no update was performed");
		return r.with_value(nullptr);
	}
	TAU_TRY(tref prepared, normalizer_keeping_parts<node>(
		conditions_as_statements<node>(
			rewriter::replace<node>(shifted, memory))));
	// The values played settled the past operators of the update, for whose
	// sake the steps the run dropped were not asked for yet (plan_update).
	if (reads_past && oldest_kept_step() > 0
		&& !holds_past_operator<node>(prepared))
	{
		const int_t start = (int_t)time_point;
		const tref asked = shift_time_constraints<node>(prepared, -start);
		const decided_reads reads = decide_missing_reads_(asked);
		if (reads.read) {
			refuse_missing_read_(r.report(), reads);
			return r.with_value(nullptr);
		}
		if (reads.update != asked) prepared =
			shift_time_constraints<node>(reads.update, start);
	}
	return r.with_value(prepared);
}

// ── The run a revision reads ─────────────────────────────────────────────────
//
// A specification is anchored at step 0. An update floats: it holds from the
// step k it takes effect at, and a past operator in it reads the steps the
// run played before k, as its lookbacks do. The game of a revision starts at
// k, where its testers would read no step before, so fold_run_history reads
// those steps into the formula. `φ S ψ` holds at a step t >= k when ψ held at
// a step j <= t and φ at every step after j; with h the value of `φ S ψ` at
// k-1,
//   φ S ψ  =  (φ S ψ from k)  ||  (h && (H φ from k))
//   φ T ψ  =  (φ T ψ from k)  &&  (h || (O φ from k))
// where an operator "from k" reads no step before k, as the game plays it.
// An atom of the update that reads a sample the run does not have, a step
// before 0 or one the run did not keep, is unknown, as one that reads a step
// the run dropped: where the update depends on it, it is
// refused (read_history). In a running part it is false when it is `=`, `<`,
// `>` or an equation, and true when it negates one (`!=`, and `<=`, `>=` of
// an ordered type), and so is one over a hidden stream;
// a time constraint is read on the formula's own clock. The steps before k
// settle h unless an operand has a future operator (`O (i1 = 1 && G (i2 =
// 0))`): h is then a formula over the steps from k on, and the formula is
// split on it, (h && fm[h := T]) || (!h && fm[h := F]), on every such h,
// however many and inside another's value too. Such an h says what
// held at k at every later step: a future operator in it is written with
// past operators that count from k (`G a` as `H a && G a`), so a revision
// that keeps the formula and reads it at a later step reads the steps since
// k into it. A variable a quantifier binds is one value at every step: the
// value of its body at a step is read with it free and bound again, and a
// value h that reads it is refused, as the split would leave it free. The
// result reads no step before k through a past operator, so
// it starts at k as a specification starts at step 0. A running
// specification reads the steps since it started, which for one a revision
// installed is that revision's step: its past operators already read the
// steps before.
template <NodeType node>
struct fold_run_history {
	using tau = tree<node>;
	// The value of the stream of `v` (a variable node) at absolute step
	// `pos`, trimmed as memory substitutes it; nullptr when the run did
	// not keep it there.
	using sample_fn = std::function<tref(tref v, int_t pos)>;
	// The value a past operator was carried to (carry_past_operators),
	// read from `anchor`; nullopt when it was not.
	using carry_fn = std::function<std::optional<carried_past>(tref fm)>;
	// The truth of an atom that reads a sample the run does not have, at the
	// step it is read at; nullopt when it is unknown.
	using guess_fn = std::function<std::optional<bool>(tref atom, int_t j)>;

	// @p from: the first step the past operators read; @p first_step: the
	// step the formula is read from, its time constraints counting from
	// step 0; @p oldest_kept: the oldest step the run
	// keeps, a step from 0 to it being one it dropped; @p carried: the
	// values the run carried its past operators to; @p guessed: the truth
	// of the atoms that read a sample the run does not have (an update);
	// without it such an atom takes its edge_value.
	fold_run_history(int_t from, int_t first_step,
		sample_fn read, int_t oldest_kept = 0, carry_fn carried = {},
		guess_fn guessed = {})
		: anchor(from), start(first_step),
		  oldest(oldest_kept), sample(std::move(read)),
		  carry(std::move(carried)), guess(std::move(guessed)) {}

	// @p fm, read from `start` on, with the steps from `anchor` to `start`
	// read into its past operators; nullptr when those steps leave a value
	// it reads unknown, or when the store reaches the tree node budget
	// first (ran_out(); `failure` then names the budget). A value unknown
	// for a carry the budget kept so is read as unknown: the steps since
	// may still decide what reads it, and only a reading it leaves
	// undecided is undecided for the budget (budget_loss). The time and
	// memory limits of the command end the fold as they end any work: it
	// throws limit_reached, which the command's boundary answers.
	tref operator()(tref fm) {
		note_binders(fm);
		tref out = split(fm);
		// undecided because of such a value, or for no other reason the
		// fold met: no step the run dropped and no value it failed to read
		if (!out && !exhausted && !loss_reason.empty() && (undecided_by_loss
			|| (!dropped && failure.empty())))
				budget_loss = loss_reason;
		return exhausted ? nullptr : out;
	}

	// The value of @p fm, a formula with no future operator, at step
	// @p j < start: T or F, nullptr when unknown, or a formula over a
	// fixed step from start on; nullptr also when the tree node budget
	// was reached (stopped()).
	tref value_at(tref fm, int_t j) {
		if (stopped()) return nullptr;
		note_binders(fm);
		tref v = at(fm, j);
		return exhausted ? nullptr : v;
	}
	bool ran_out() const { return exhausted; }

	// The oldest step the fold read that the run dropped, if any: each
	// value that read one is unknown. dropped_stream names the stream
	// read at that step, for the warning that the revision is not made.
	std::optional<int_t> dropped;
	std::string dropped_stream;
	// The first read of a sample the run does not have that left a value
	// unknown, and the step it falls on; null when none did.
	tref missing_read = nullptr;
	int_t missing_step = 0;
	std::string failure;
	// When the reading is undecided because of a value the fold read from
	// a carry the tree node budget kept unknown (carried_past::
	// out_of_budget), the reason of the first such carry: the reading
	// reports that budget. Empty when no such value is read, or when the
	// steps since decide what reads it, or when the reading is undecided
	// whatever that value is.
	std::string budget_loss;
private:
	const int_t anchor, start, oldest;
	const sample_fn sample;
	const carry_fn carry;
	const guess_fn guess;
	bool exhausted = false;

	// Whether the fold has stopped; it checks before each case of its
	// split and each step it reads. It checks the limits of the command
	// there, which throw when one is reached: the tree store counts under
	// the memory limit, and the command's boundary answers it.
	bool stopped() {
		if (exhausted) return true;
		check_limits();
		return false;
	}
	std::map<std::pair<tref, int_t>, tref> at_memo;
	// the steps of a past operator known from `anchor` up to it, and of a
	// future one known from it down to `start` - 1
	std::map<tref, int_t> reach;
	std::map<std::pair<tref, bool>, tref> folded_memo;
	// the past operators whose value at start - 1 the last reading left
	// open and found no choice for, in the order met, each with that value
	std::vector<std::pair<tref, tref>> open;
	// the value a reading takes for such an operator, T or F
	std::map<tref, bool> choice;
	// inside the value of a past operator at start - 1
	int in_value = 0;
	// a value left open was met inside such a value: the values at the
	// steps before then depend on the choice, and a reading reads them
	// again
	bool inside = false;
	// the last reading took T for such a value it had no choice for
	bool unchosen_inside = false;
	// the variables a quantifier of the formula read binds. A tree node
	// is shared with its next sibling, so the variable a quantifier names
	// (followed by its body) and the same variable read in the body are
	// different nodes: they are compared as subtrees.
	subtree_set<node> binders;
	void note_binders(tref fm) {
		for (tref q : tau::get(fm).select_all(is_quantifier<node>))
			binders.insert(tau::get(q).first());
	}
	// whether @p f reads one of `binders` that no quantifier in it binds,
	// those in @p inner binding the node read; @p clean holds the nodes
	// found reading none with none bound around them
	bool reads_binder(tref f, std::vector<tref>& inner,
		std::set<tref>& clean) const
	{
		if (inner.empty() && clean.contains(f)) return false;
		if (binders.contains(f) && std::ranges::none_of(inner,
			[f](tref v) { return tau::subtree_equals(v, f); }))
				return true;
		const auto& t = tau::get(f);
		const bool q = is_quantifier<node>(f);
		if (q) inner.push_back(t.first());
		bool hit = false;
		for (size_t i = q ? 1 : 0; !hit && i < t.children_size(); ++i)
			hit = reads_binder(t.child(i), inner, clean);
		if (q) inner.pop_back();
		if (!hit && inner.empty()) clean.insert(f);
		return hit;
	}
	// the values at a step (keys of at_memo), and the readings (keys of
	// folded_memo), that are unknown because of a value read from a carry
	// the tree node budget kept unknown: one of the unknown values that
	// leave them undecided is such a value or another one of them
	std::set<std::pair<tref, int_t>> lost_at;
	std::set<std::pair<tref, bool>> lost_folded;
	// the reason of the first carry the budget kept unknown the fold read
	std::string loss_reason;
	// the last reading the fold made is undecided because of such a value
	bool undecided_by_loss = false;
	bool lost(tref x, int_t j) const { return lost_at.contains({ x, j }); }

	// @p x read from start on, split on the values it leaves open. With
	// h_1 ... h_n those values, x is the disjunction, over every choice c
	// of T or F for each, of h_1 = c_1 && ... && h_n = c_n && x[h := c],
	// read at start, where each h_i is read: 2^n disjuncts, with no bound
	// on n. A value met inside the value of another, which the reading
	// took as T there, is split on alone first, and the other is read
	// under each choice for it.
	tref split(tref x) {
		if (stopped()) return nullptr;
		tref body = reading(x);
		if (!body) undecided_by_loss = lost_folded.contains({ x, false });
		if (!body || open.empty()) return body;
		// the first value met was read before any other was taken as T
		const auto values = unchosen_inside
			? std::vector<std::pair<tref, tref>>{ open[0] } : open;
		const size_t n = values.size();
		trefs disjuncts;
		std::vector<bool> c(n, false);
		do {
			for (size_t i = 0; i < n; ++i) choice[values[i].first] = c[i];
			// a reading that chooses a value may meet another, the
			// value of an operator over it: split() splits that reading
			// again
			tref leaf = split(x);
			for (size_t i = 0; i < n; ++i) choice.erase(values[i].first);
			if (!leaf) return nullptr;
			tref lits = tau::_T();
			for (size_t i = 0; i < n; ++i)
				lits = tau::build_wff_and(lits, c[i] ? values[i].second
					: neg(values[i].second));
			disjuncts.push_back(tau::build_wff_and(lits, leaf));
		} while (next_choice(c));
		return tau::build_wff_or(disjuncts);
	}

	// the choice after @p c, its first value counting fastest from F to
	// T; false after the last
	static bool next_choice(std::vector<bool>& c) {
		for (size_t i = 0; i < c.size(); ++i) {
			if (!c[i]) {
				c[i] = true;
				return true;
			}
			c[i] = false;
		}
		return false;
	}

	// @p x read from start on, each value left open taken from `choice`,
	// or as T and kept in `open` when it has none
	tref reading(tref x) {
		folded_memo.clear();
		lost_folded.clear();
		if (inside) {
			at_memo.clear();
			reach.clear();
			lost_at.clear();
		}
		open.clear();
		unchosen_inside = false;
		return folded(x);
	}

	void fail(std::string why) {
		if (failure.empty()) failure = std::move(why);
	}
	static bool is_T(tref f) { return f && tau::get(f).equals_T(); }
	static bool is_F(tref f) { return f && tau::get(f).equals_F(); }
	static tref constant(tref f) {
		return is_T(f) ? tau::_T() : is_F(f) ? tau::_F() : f;
	}
	static tref neg(tref f) {
		if (is_T(f)) return tau::_F();
		if (is_F(f)) return tau::_T();
		if (tau::get(f).child_is(tau::wff_neg)) return tau::get(f)[0].first();
		return tau::build_wff_neg(f);
	}
	// three-valued: nullptr is unknown
	static tref and3(tref a, tref b) {
		if (is_F(a) || is_F(b)) return tau::_F();
		if (!a || !b) return nullptr;
		return tau::build_wff_and(a, b);
	}
	static tref or3(tref a, tref b) {
		if (is_T(a) || is_T(b)) return tau::_T();
		if (!a || !b) return nullptr;
		return tau::build_wff_or(a, b);
	}
	static tref neg3(tref a) { return a ? neg(a) : nullptr; }
	static bool is_temporal(size_t nt) {
		return nt == tau::wff_always || nt == tau::wff_sometimes
			|| nt == tau::wff_until || nt == tau::wff_release
			|| nt == tau::wff_weak_until || nt == tau::wff_since
			|| nt == tau::wff_trigger
			|| nt == tau::wff_once || nt == tau::wff_historically;
	}
	static bool has_temporal(tref f) {
		return tau::get(f).find_top([](tref n) {
			const auto& t = tau::get(n);
			return t.is(tau::wff) && t.has_child()
				&& is_temporal(t[0].get_type()); }) != nullptr;
	}
	// the same at every step: reads no step relative to it
	static bool same_at_every_step(tref f) {
		for (tref v : tau::get(f).select_top(is_child<node, tau::io_var>))
			if (!is_io_initial<node>(v)) return false;
		return !tau::get(f).find_top(is<node, tau::constraint>);
	}

	// The value of @p fm at step j < start, as a formula read at start:
	// T or F when the steps before start settle it, nullptr when unknown.
	tref at(tref fm, int_t j) {
		if (auto it = at_memo.find({ fm, j }); it != at_memo.end())
			return it->second;
		const auto& t = tau::get(fm);
		if (t.equals_T()) return tau::_T();
		if (t.equals_F()) return tau::_F();
		const size_t nt = t.is(tau::wff) && t.has_child()
			? t[0].get_type() : tau::nul;
		trefs kids;
		if (nt) for (size_t i = 0; i < t[0].children_size(); ++i)
			kids.push_back(t[0].child(i));
		tref v = nullptr;
		// whether v, unknown, is so because of a carry the budget kept
		// unknown: one of the unknown values it reads is (lost)
		bool by_loss = false;
		auto any_lost = [&](const trefs& xs) {
			return std::ranges::any_of(xs, [&](tref x) {
				return lost(x, j); });
		};
		// a time constraint first: where it settles the value no other
		// operand is read, and none is named as the one left unknown
		if (nt == tau::wff_and || nt == tau::wff_or)
			std::ranges::stable_partition(kids, [](tref c) {
				return tau::get(c).child_is(tau::constraint); });
		switch (nt) {
		case tau::wff_and:
			v = tau::_T();
			for (tref c : kids) if (!is_F(v)) v = and3(v, at(c, j));
			by_loss = any_lost(kids);
			break;
		case tau::wff_or:
			v = tau::_F();
			for (tref c : kids) if (!is_T(v)) v = or3(v, at(c, j));
			by_loss = any_lost(kids);
			break;
		case tau::wff_neg:
			v = neg3(at(kids[0], j));
			by_loss = any_lost(kids);
			break;
		case tau::wff_imply:
			v = or3(neg3(at(kids[0], j)), at(kids[1], j));
			by_loss = any_lost(kids);
			break;
		case tau::wff_rimply:
			v = or3(at(kids[0], j), neg3(at(kids[1], j)));
			by_loss = any_lost(kids);
			break;
		case tau::wff_equiv: case tau::wff_xor: {
			tref a = at(kids[0], j), b = at(kids[1], j);
			const bool eq = nt == tau::wff_equiv;
			if (!a || !b) v = nullptr;
			else if ((is_T(a) || is_F(a)) && (is_T(b) || is_F(b)))
				v = (is_T(a) == is_T(b)) == eq ? tau::_T() : tau::_F();
			else v = eq ? tau::build_wff_equiv(a, b)
				: tau::build_wff_xor(a, b);
			by_loss = any_lost(kids);
			break;
		}
		case tau::wff_conditional: {
			tref c = at(kids[0], j);
			tref a = is_F(c) ? nullptr : at(kids[1], j);
			tref b = is_T(c) ? nullptr : at(kids[2], j);
			if (is_T(c)) v = a;
			else if (is_F(c)) v = b;
			else if (a && b && a == b) v = a;
			else if (c && a && b) v = tau::build_wff_conditional(c, a, b);
			// the branch the condition rules out is not read
			by_loss = lost(kids[0], j) || (!is_F(c) && lost(kids[1], j))
				|| (!is_T(c) && lost(kids[2], j));
			break;
		}
		case tau::wff_since: case tau::wff_trigger:
			v = past_at(fm, nt == tau::wff_since, kids[0], kids[1], j);
			break;
		case tau::wff_sometimes: case tau::wff_always:
		case tau::wff_until: case tau::wff_weak_until:
		case tau::wff_release:
			v = future_at(fm, nt, kids, j);
			break;
		case tau::wff_ex: case tau::wff_all:
			v = has_temporal(fm) ? quantified_at(nt == tau::wff_ex,
				kids[0], kids[1], j) : state_at(fm, j);
			break;
		default:
			if (has_temporal(fm)) fail("an operator of an unknown "
				"kind reads the steps before");
			else v = state_at(fm, j);
		}
		v = constant(v);
		// past_at and future_at mark the values they reach themselves
		if (at_memo.emplace(std::make_pair(fm, j), v).second && !v
			&& by_loss) lost_at.emplace(fm, j);
		return v;
	}

	// `ex x φ` or `all x φ` at step j < start, φ with a temporal
	// operator. x is one value at every step, so the value of φ at j, read
	// with x left free, is bound by the quantifier again; the binder is
	// eliminated when no temporal operator is left in it.
	tref quantified_at(bool exists, tref var, tref body, int_t j) {
		tref b = at(body, j);
		if (!b || is_T(b) || is_F(b)) return b;
		// the variable read in the body is equal to the one the
		// quantifier names, not the same node (binders)
		if (!tau::get(b).find_top([&](tref n) {
			return tau::subtree_equals(n, var); }))
				return b;
		tref q = exists ? tau::build_wff_ex(var, b, false)
			: tau::build_wff_all(var, b, false);
		if (has_temporal(q)) return q;
		auto n = normalize_non_temp<node>(q);
		if (!n.has_value() || !n.value()) {
			fail("a quantifier read at a step before could not be "
				"decided");
			return nullptr;
		}
		return n.value();
	}

	// The value of an atom that reads a sample the run does not have, a
	// step before 0 or one the run did not keep, where none is guessed:
	// `=`, `<` and `>` are
	// false there, and `!=`, `!<` and `!>`, which negate them, true. An
	// order comparison that is still one in a formula belongs to a type
	// that orders its values itself (bv, qlt): one of a Boolean algebra is
	// an equation once built (get_hook::wff_order). So `<=` and `>=`,
	// which negate `>` and `<` there, are true, and `!<=` and `!>=` false.
	static tref edge_value(tref atom) {
		switch (tau::get(atom)[0].get_type()) {
		case tau::bf_neq: case tau::bf_nlt: case tau::bf_ngt:
		case tau::bf_lteq: case tau::bf_gteq:
			return tau::_T();
		default: return tau::_F();
		}
	}

	// A formula with no temporal operator at step j < start: a time
	// constraint is read at step j, an atom that reads a
	// sample the run does not have takes its edge_value, or the truth
	// guessed for it, unknown without one, and the other atoms read the
	// samples.
	tref state_at(tref fm, int_t j) {
		auto pos_of = [&](tref v) {
			return is_io_initial<node>(v) ? get_io_time_point<node>(v)
				: j - get_io_var_shift<node>(v);
		};
		auto missing = [&](tref v) {
			const int_t pos = pos_of(v);
			return pos < start && (pos < 0 || !sample(v, pos));
		};
		// a step the run dropped holds a value the fold does not know:
		// the formula is unknown there, whatever the steps kept say; so
		// is one that reads a sample the run does not have, of a stream
		// of the user, where the truth of such an atom is guessed and no
		// guess is given. An atom under a quantifier has none: its truth
		// can differ with the variable.
		bool unknown = false, guessed = false;
		for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>)) {
			const int_t pos = pos_of(v);
			if (pos >= start) continue;
			if (pos >= 0 && pos < oldest) {
				if (!dropped || pos < *dropped) {
					dropped = pos;
					dropped_stream = get_var_name<node>(v);
				}
				unknown = true;
			} else if (guess && missing(v)
				&& !is_reserved_stream_name(get_var_name<node>(v)))
			{
				if (!missing_read) {
					missing_read = v;
					missing_step = pos;
				}
				guessed = true;
			}
		}
		if (unknown) return nullptr;
		if (guessed) {
			const auto truth = is_atomic_fm<node>(fm) ? guess(fm, j)
				: std::nullopt;
			return !truth ? nullptr : *truth ? tau::_T() : tau::_F();
		}
		subtree_map<node, tref> edges;
		for (tref c : tau::get(fm).select_top([](tref n) {
			return tau::get(n).is(tau::wff)
				&& tau::get(n).child_is(tau::constraint); }))
				edges.emplace(c, ctn_holds_at<node>(tau::get(c).first(),
					j) ? tau::_T() : tau::_F());
		// `a <= x <= b` is two comparisons, each with its own reads
		for (tref c : tau::get(fm).select_top([](tref n) {
			return tau::get(n).is(tau::wff)
				&& tau::get(n).child_is(tau::bf_interval); }))
		{
			const auto& i = tau::get(c)[0];
			edges.emplace(c, tau::build_wff_and(
				tau::build_bf_lteq(i.first(), i.second()),
				tau::build_bf_lteq(i.second(), i.child(2))));
		}
		tref g = edges.empty() ? fm : rewriter::replace<node>(fm, edges);
		edges.clear();
		for (tref a : tau::get(g).select_top(is_atomic_fm<node>))
			if (std::ranges::any_of(tau::get(a).select_top(
				is_child<node, tau::io_var>), missing))
					edges.emplace(a, edge_value(a));
		if (!edges.empty()) g = rewriter::replace<node>(g, edges);
		subtree_map<node, tref> values;
		for (tref v : tau::get(g).select_top(is_child<node, tau::io_var>)) {
			const int_t pos = pos_of(v);
			if (pos >= start) continue;
			tref x = pos < 0 ? nullptr : sample(v, pos);
			if (!x) {
				fail("a formula that is no comparison reads "
					+ get_var_name<node>(v) + " at step "
					+ std::to_string(pos) + ", which the run "
					"did not keep");
				return nullptr;
			}
			values.emplace(v, x);
		}
		auto n = normalize_non_temp<node>(
			rewriter::replace<node>(g, values));
		if (!n.has_value() || !n.value()) {
			fail("an atom read at a step before could not be decided");
			return nullptr;
		}
		return n.value();
	}

	// `φ S ψ` (since) or `φ T ψ` at step j < start: from `anchor` on,
	// value(j) = ψ || (φ && value(j - 1)), and && for || under T. The
	// recurrence starts from the last step it reached, else from the
	// value the run carried the operator to (carry_past_operators) when
	// that is of a step from `anchor` to j, else from `anchor`.
	tref past_at(tref fm, bool since, tref phi, tref psi, int_t j) {
		tref prev = since ? tau::_F() : tau::_T();
		if (j < anchor) return prev;
		if (auto it = at_memo.find({ fm, j }); it != at_memo.end())
			return it->second;
		int_t from = anchor;
		// the last step before j the recurrence reached
		std::optional<int_t> r;
		if (auto it = reach.find(fm); it != reach.end() && it->second < j)
			r = it->second;
		std::optional<carried_past> c;
		if (carry) c = carry(fm);
		if (c && (c->step < anchor || c->step > j || (r && c->step <= *r)))
			c.reset();
		// prev is unknown because of a carry the budget kept unknown
		bool prev_lost = false;
		if (r && !c) {
			prev = at_memo.at({ fm, *r });
			prev_lost = lost(fm, *r);
			from = *r + 1;
		} else if (c) {
			prev = c->value == 1 ? tau::_T()
				: c->value == 0 ? tau::_F() : nullptr;
			if (!prev && c->out_of_budget) {
				// the tree node budget kept the run from carrying the
				// value over the steps it dropped: unknown, and the
				// steps since may still decide what it reads; the other
				// values are read on
				if (loss_reason.empty()) loss_reason = c->failure;
				prev_lost = true;
			} else if (!prev && !c->failure.empty()) fail(c->failure);
			at_memo.insert_or_assign(std::make_pair(fm, c->step), prev);
			if (prev_lost) lost_at.emplace(fm, c->step);
			else lost_at.erase(std::make_pair(fm, c->step));
			reached(fm, c->step);
			from = c->step + 1;
		}
		for (int_t i = from; i <= j; ++i) {
			if (stopped()) return nullptr;
			tref p = at(psi, i), f = at(phi, i);
			// the inner operation, then the outer one: each unknown
			// because of such a carry when one of the unknown values it
			// reads is
			tref inner = since ? and3(f, prev) : or3(f, prev);
			const bool inner_lost = !inner
				&& (lost(phi, i) || (!prev && prev_lost));
			prev = constant(since ? or3(p, inner) : and3(p, inner));
			prev_lost = !prev && (lost(psi, i) || inner_lost);
			if (at_memo.emplace(std::make_pair(fm, i), prev).second
				&& prev_lost) lost_at.emplace(fm, i);
			reached(fm, i);
		}
		return at_memo.at({ fm, j });
	}
	// the value of @p fm is known at step @p i: `reach` keeps the latest
	// such step, which a recurrence started from a carried value may have
	// passed already
	void reached(tref fm, int_t i) {
		auto [it, added] = reach.try_emplace(fm, i);
		if (!added) it->second = std::max(it->second, i);
	}

	// @p f, a future operator read from start, as a formula that says the
	// same at every step from start on: what it reads from start up to the
	// step through past operators that count from start, and the rest
	// through @p f read at the step,
	//   G a    =  H a && G a
	//   F a    =  O a || F a
	//   a U b  =  (O b && H (O b || a)) || (H a && a U b), and W alike
	//   a R b  =  b W (a && b)
	// where `O b && H (O b || a)` says that b held at a step since start
	// and a at every step before the first such one.
	static tref anchored(tref f) {
		const auto& t = tau::get(f);
		if (!t.is(tau::wff) || !t.has_child()) return f;
		const auto nt = t[0].get_type();
		auto O = [](tref x) { return tau::build_wff_since(tau::_T(), x); };
		auto H = [](tref x) {
			return neg(tau::build_wff_since(tau::_T(), neg(x)));
		};
		auto weak_until = [&](tref a, tref b) {
			return tau::build_wff_or(
				tau::build_wff_and(O(b), H(tau::build_wff_or(O(b), a))),
				tau::build_wff_and(H(a), f));
		};
		switch (nt) {
		case tau::wff_always:
			return tau::build_wff_and(H(t[0].first()), f);
		case tau::wff_sometimes:
			return tau::build_wff_or(O(t[0].first()), f);
		case tau::wff_until: case tau::wff_weak_until:
			return weak_until(t[0].first(), t[0].second());
		case tau::wff_release:
			return weak_until(t[0].second(), tau::build_wff_and(
				t[0].first(), t[0].second()));
		default: return f;
		}
	}

	// A future operator at step j < start, from the steps up to start - 1
	// and its value at start, written as anchored() writes it.
	tref future_at(tref fm, size_t nt, const trefs& kids, int_t j) {
		tref next = nullptr;
		// next is unknown because of a carry the budget kept unknown
		bool next_lost = false;
		int_t from = start - 1;
		if (auto it = reach.find(fm); it != reach.end()) {
			next = at_memo.at({ fm, it->second });
			next_lost = lost(fm, it->second);
			from = it->second - 1;
		} else {
			++in_value;
			next = folded(fm);
			--in_value;
			if (next) next = anchored(next);
			else next_lost = lost_folded.contains({ fm, true });
		}
		for (int_t i = from; i >= j; --i) {
			if (stopped()) return nullptr;
			tref a = at(kids[0], i);
			// the operation on a and next, then for R, U and W the outer
			// one on it and b: each unknown because of a carry the budget
			// kept unknown when one of the unknown values it reads is
			const bool conj = nt == tau::wff_always
				|| nt == tau::wff_until || nt == tau::wff_weak_until;
			tref v = conj ? and3(a, next) : or3(a, next);
			bool v_lost = !v && (lost(kids[0], i) || (!next && next_lost));
			if (nt != tau::wff_sometimes && nt != tau::wff_always) {
				tref b = at(kids[1], i);
				v = nt == tau::wff_release ? and3(b, v) : or3(b, v);
				v_lost = !v && (lost(kids[1], i) || v_lost);
			}
			next = constant(v);
			next_lost = v_lost;
			if (at_memo.emplace(std::make_pair(fm, i), next).second
				&& next_lost) lost_at.emplace(fm, i);
			reach[fm] = i;
		}
		return at_memo.at({ fm, j });
	}

	// @p fm read from start on.
	tref folded(tref fm) {
		if (!has_past_operators<node>(fm)) return fm;
		// one that fails inside a value may not fail outside it
		const auto key = std::make_pair(fm, in_value > 0);
		if (auto it = folded_memo.find(key); it != folded_memo.end())
			return it->second;
		bool by_loss = false;
		tref out = fold(fm, by_loss);
		folded_memo.emplace(key, out);
		if (!out && by_loss) lost_folded.insert(key);
		return out;
	}
	// @p by_loss: set when the reading is undecided because of a carry the
	// budget kept unknown (lost_folded)
	tref fold(tref fm, bool& by_loss) {
		const auto& t = tau::get(fm);
		if (!t.is(tau::wff) || !t.has_child()) return fm;
		const auto nt = t[0].get_type();
		trefs kids;
		for (size_t i = 0; i < t[0].children_size(); ++i)
			kids.push_back(t[0].child(i));
		trefs done;
		for (tref c : kids) {
			tref d = tau::get(c).is(tau::wff) ? folded(c) : c;
			if (!d) {
				by_loss = lost_folded.contains({ c, in_value > 0 });
				return nullptr;
			}
			done.push_back(d);
		}
		if (nt == tau::wff_since || nt == tau::wff_trigger) {
			const bool since = nt == tau::wff_since;
			tref h = past_at(fm, since, kids[0], kids[1], start - 1);
			if (!h) {
				by_loss = lost(fm, start - 1);
				return nullptr;
			}
			tref phi = done[0];
			tref from_here = since
				? tau::build_wff_since(phi, done[1])
				: tau::build_wff_trigger(phi, done[1]);
			if (since ? is_F(h) : is_T(h)) return from_here;
			if (!is_T(h) && !is_F(h) && !same_at_every_step(h)) {
				// the formula is split on h outside every quantifier,
				// where a variable one binds would stand free
				std::vector<tref> inner;
				std::set<tref> clean;
				if (!binders.empty() && reads_binder(h, inner, clean)) {
					fail("a value the steps before leave open reads "
						"a quantified variable");
					return nullptr;
				}
				if (in_value) inside = true;
				if (auto it = choice.find(fm); it != choice.end())
					h = it->second ? tau::_T() : tau::_F();
				else {
					if (in_value) unchosen_inside = true;
					size_t i = 0;
					while (i < open.size() && open[i].first != fm) ++i;
					if (i == open.size()) open.emplace_back(fm, h);
					h = tau::_T();
				}
			}
			// H φ and O φ from start
			tref tail = is_T(phi) ? tau::_T() : is_F(phi) ? tau::_F()
				: since ? neg(tau::build_wff_since(tau::_T(), neg(phi)))
				: tau::build_wff_since(tau::_T(), phi);
			return since
				? tau::build_wff_or(from_here, tau::build_wff_and(h, tail))
				: tau::build_wff_and(from_here, tau::build_wff_or(h, tail));
		}
		bool changed = false;
		for (size_t i = 0; i < kids.size(); ++i)
			if (done[i] != kids[i]) changed = true;
		if (!changed) return fm;
		switch (nt) {
		case tau::wff_and: return tau::build_wff_and(done);
		case tau::wff_or: return tau::build_wff_or(done);
		case tau::wff_neg: return neg(done[0]);
		case tau::wff_conditional:
			return tau::build_wff_conditional(done[0], done[1], done[2]);
		default:
			return tau::get(tau::wff, tau::get(nt, done.data(),
				done.size()));
		}
	}
};

/** @internal @copydoc interpreter::parts_read_by_revision @endinternal */
template <NodeType node>
std::vector<std::pair<tref, int_t>> interpreter<node>::parts_read_by_revision()
{
	// as plan_data_game_update reads them: the game's spec from the step
	// it started at, every part of a compositional run from its own, and
	// the specification of a safety run, with the constants chosen, from
	// step 0; none without a past operator
	std::vector<std::pair<tref, int_t>> parts;
	auto dg = std::dynamic_pointer_cast<data_game_step_provider<node>>(
		provider_);
	auto comp = std::dynamic_pointer_cast<composite_step_provider<node>>(
		provider_);
	if (dg) {
		if (dg->spec) parts.emplace_back(dg->spec->get(), dg->offset);
	} else if (comp) {
		for (const auto& part : comp->parts)
			parts.emplace_back(part->spec->get(), part->offset);
	} else if (std::ranges::any_of(original_spec, [](const auto& part) {
		return std::ranges::any_of(part.first, [](const htref& alt) {
			return has_past_operators<node>(alt->get()); }); }))
		// built only when a past operator is there to carry
		parts.emplace_back(read_chosen_constants<node>(
			spec_partition_fm(original_spec), chosen_constants()), 0);
	return parts;
}

/** @internal @copydoc interpreter::carry_past_operators @endinternal */
template <NodeType node>
void interpreter<node>::carry_past_operators(int_t step) {
	// a temporal operator other than S and T: its value at a step before
	// the one a revision reads from depends on that step
	auto other_temporal = [](tref n) {
		const auto& t = tau::get(n);
		if (!t.is(tau::wff) || !t.has_child()) return false;
		switch (t[0].get_type()) {
		case tau::wff_always: case tau::wff_sometimes:
		case tau::wff_until: case tau::wff_release:
		case tau::wff_weak_until:
		case tau::wff_once: case tau::wff_historically:
			return true;
		default: return false;
		}
	};
	auto is_past = [](tref n) {
		const auto& t = tau::get(n);
		return t.is(tau::wff) && t.has_child()
			&& (t[0].get_type() == tau::wff_since
				|| t[0].get_type() == tau::wff_trigger);
	};
	// the oldest step the run keeps once it drops the steps before, which
	// it does right after this carry (record_history)
	const int_t kept_from = std::max<int_t>(history_.kept_from(),
		revision_history_steps
			? step + 1 - (int_t)revision_history_steps : 0);
	decltype(past_carry_) next;
	for (const auto& part : parts_read_by_revision()) {
		const tref fm = part.first;
		const int_t anchor = part.second;
		if (!fm || step < anchor || !has_past_operators<node>(fm))
			continue;
		trefs ops;
		for (tref op : tau::get(fm).select_all(is_past))
			if (!tau::get(op).find_top(other_temporal)) ops.push_back(op);
		if (ops.empty()) continue;
		// what was carried before stays, for an operator not carried
		// further now: a revision reads the steps after it that the run
		// still keeps
		for (tref op : ops)
			if (auto it = past_carry_.find({ op, anchor });
				it != past_carry_.end()) next.insert(*it);
		fold_run_history<node> fold(anchor, step + 1,
			[&](tref v, int_t pos) -> tref {
				tref x = history_.value(get_var_name<node>(v),
					tau::get(v).get_ba_type(),
					tau::get(v).is_input_variable(), pos);
				return x ? tau::trim(x) : nullptr;
			}, history_.kept_from(),
			[&](tref op) -> std::optional<carried_past> {
				auto it = past_carry_.find({ op, anchor });
				if (it == past_carry_.end()) return std::nullopt;
				return it->second.second;
			});
		// each operator with its value, and whether the tree node budget
		// stopped the fold by the end of its reading: the operators read
		// before it did have their own value
		struct read_op { tref op, v; bool lost; };
		std::vector<read_op> values;
		for (tref op : ops) {
			tref v = fold.value_at(op, step);
			values.push_back({ op, v, fold.ran_out() });
		}
		// the reason a carry the budget kept unknown gave @p op, read
		// from it or from an operator inside it; nullptr when none did
		auto carried_loss = [&](tref op) -> const carried_past* {
			trefs within = tau::get(op).select_all(is_past);
			within.push_back(op);
			for (tref p : within)
				if (auto it = past_carry_.find({ p, anchor });
					it != past_carry_.end()
					&& it->second.second.out_of_budget)
						return &it->second.second;
			return nullptr;
		};
		// the operators the tree node budget kept the carry from reading:
		// unknown when it stopped the fold at or before them, or kept a
		// value they read unknown before (carried_loss); each with the
		// carry it had and the operators inside it
		const size_t n = values.size();
		std::vector<bool> unread(n, false);
		std::vector<std::optional<carried_past>> before(n);
		std::vector<std::vector<size_t>> inside(n);
		std::vector<std::string> why(n);
		for (size_t i = 0; i < n; ++i) {
			const auto& [op, v, lost] = values[i];
			if (auto it = next.find({ op, anchor }); it != next.end())
				before[i] = it->second.second;
			if (v) continue;
			const carried_past* loss = lost ? nullptr : carried_loss(op);
			if (!lost && !loss) continue;
			unread[i] = true;
			why[i] = loss ? loss->failure : "the run could not carry a "
				"past operator to step " + std::to_string(step)
				+ " before it dropped the steps before step "
				+ std::to_string(kept_from) + ": " + fold.failure;
		}
		// the operators inside each one, past them in `ops` or before it
		// when met first elsewhere (select_all visits a subtree once)
		if (std::find(unread.begin(), unread.end(), true) != unread.end())
			for (size_t i = 0; i < n; ++i)
				for (tref p : tau::get(values[i].op).select_all(is_past))
					for (size_t k = 0; k < n; ++k)
						if (k != i && values[k].op == p)
							inside[i].push_back(k);
		// such an operator keeps the carry it had, and so does each one
		// inside it, while the steps kept lead on from them; otherwise
		// it is kept unknown for that budget, which a revision that
		// needs it reports instead of the steps the run drops now
		const auto plan = plan_budget_carry(before, inside, unread,
			anchor, kept_from);
		for (size_t i = 0; i < n; ++i) {
			const tref op = values[i].op, v = values[i].v;
			if (plan[i] == budget_carry::keep) continue;
			if (plan[i] == budget_carry::lost) {
				next.insert_or_assign({ op, anchor },
					std::make_pair(tau::geth(op), carried_past{
						step, -1, std::move(why[i]), true }));
				continue;
			}
			carried_past c{ step, -1, {}, false };
			if (v && tau::get(v).equals_T()) c.value = 1;
			else if (v && tau::get(v).equals_F()) c.value = 0;
			// a formula over a fixed step not played yet, which a later
			// revision reads played
			else if (v) continue;
			// unknown: carried when the steps played leave it so, not
			// when a step the run dropped or one not played yet does
			else if (fold.dropped || std::ranges::any_of(tau::get(op)
				.select_top(is_child<node, tau::io_var>), [&](tref x) {
					return is_io_initial<node>(x)
						&& get_io_time_point<node>(x) > step; }))
				continue;
			else c.failure = fold.failure;
			next.insert_or_assign({ op, anchor },
				std::make_pair(tau::geth(op), std::move(c)));
		}
	}
	past_carry_ = std::move(next);
}

/** @internal @copydoc interpreter::read_history @endinternal */
template <NodeType node>
result<tref> interpreter<node>::read_history(tref fm, int_t anchor,
	bool update)
{
	result<tref> r;
	const int_t start = (int_t)time_point;
	if (!fm || start <= anchor || !has_past_operators<node>(fm))
		return r.with_value(fm);
	// a sample the run did not keep, of a stream it did not have yet or
	// an input a step did not read, is none, as one of a step before 0: an
	// atom of the update reading it is unknown, and one of a running part
	// takes its value at the edge of the run (fold_run_history::edge_value).
	// The update is refused when the value the revision reads is unknown
	// because of such a sample. A step
	// older than the ones the run keeps (revision_history_steps) is one
	// the run dropped: a value that reads it is unknown, unless the run
	// carried the past operator over it (carry_past_operators). When the
	// value the revision reads is unknown because of such a step, the
	// revision is not made.
	const int_t oldest = oldest_kept_step();
	using fold_t = fold_run_history<node>;
	auto reader = [&](typename fold_t::guess_fn guess) {
		return fold_t(anchor, start, [&](tref v, int_t pos) -> tref {
			tref x = history_.value(get_var_name<node>(v),
				tau::get(v).get_ba_type(),
				tau::get(v).is_input_variable(), pos);
			return x ? tau::trim(x) : nullptr;
		}, oldest, [&](tref op) -> std::optional<carried_past> {
			auto it = past_carry_.find({ op, anchor });
			if (it == past_carry_.end()) return std::nullopt;
			return it->second.second;
		}, std::move(guess));
	};
	// The atoms of the update that read a sample the run does not have,
	// each with the step it is read at, and the truth tried for each: bit i
	// of `tried` for the first `known` of them, the others unknown.
	std::vector<std::pair<tref, int_t>> atoms;
	size_t known = 0, tried = 0;
	auto guess = [&](tref a, int_t j) -> std::optional<bool> {
		const auto it = std::ranges::find(atoms, std::make_pair(a, j));
		const size_t i = static_cast<size_t>(it - atoms.begin());
		if (it == atoms.end()) atoms.emplace_back(a, j);
		if (i >= known) return std::nullopt;
		return (tried >> i & 1) != 0;
	};
	auto fold = update ? reader(guess) : reader({});
	tref out = fold(fm);
	// The update depends on such atoms when it reads differently with other
	// truth values of them: `(a && X) || X` is X whatever a is, though X is
	// open. More than max_tried atoms are taken to matter.
	static constexpr size_t max_tried = 4;
	while (!out && fold.missing_read && !fold.dropped && !fold.ran_out()
		&& fold.budget_loss.empty() && known < atoms.size()
		&& atoms.size() <= max_tried)
	{
		known = atoms.size();
		tref same = nullptr;
		bool agree = true;
		for (tried = 0; agree && tried < (size_t{ 1 } << known)
			&& atoms.size() == known; ++tried)
		{
			auto f = reader(guess);
			tref x = f(fm);
			agree = x && (!same || x == same);
			same = x;
		}
		// a truth value led to another such atom: tried with it as well
		if (atoms.size() > known) continue;
		if (agree) out = same;
	}
	// the tree node budget stopped the fold, or kept unknown a value
	// carried before (carry_past_operators) that leaves the reading
	// undecided: not one the steps since decide, so a reading undecided
	// for a step the run dropped alone reports that step
	const bool budget = fold.ran_out() || !fold.budget_loss.empty();
	// what a past operator of an update can say to read fewer steps
	static constexpr const char* guard = "guard the read inside the past "
		"operator, as in O([t >= 0] && ...), where t = 0 is the first step "
		"of the update";
	if (!out && fold.missing_read && !budget) {
		const std::string name = get_var_name<node>(fold.missing_read);
		const bool lookback = fold.missing_step < 0
			&& !is_io_initial<node>(fold.missing_read);
		r.warning("a past operator of the update depends on " + name
			+ " at step " + std::to_string(fold.missing_step)
			+ (fold.missing_step < 0 ? ", which does not exist: "
				: ", a value the run does not have: ") + guard
			+ (lookback ? ", or star it, as in " + name + "[t-"
				+ std::to_string(get_io_var_shift<node>(fold.missing_read))
				+ "*], which makes its comparison true there" : ""),
			{{label::value, TAU_TO_STR(fold.missing_read)}});
		last_update.reason = update_refusal::history;
		return r.with_value(nullptr);
	}
	if (!out && fold.dropped && !budget) {
		r.warning("the revision reads step "
			+ std::to_string(*fold.dropped) + ", before step "
			+ std::to_string(oldest) + ", the oldest the run keeps "
			"(stream " + fold.dropped_stream + ", revision-history-steps "
			+ std::to_string(revision_history_steps) + ")"
			+ (update ? std::string(": keep more steps from the start of "
				"the run, or ") + guard : std::string()),
			{{label::value, truncate_for_message(TAU_TO_STR(fm))}});
		if (update) last_update.reason = update_refusal::history;
		return r.with_value(nullptr);
	}
	if (!out) {
		// The tree node budget reached ends the update with that limit's
		// error, whatever the formula: the update is not dropped with a
		// warning while the run goes on under the old specification.
		if (budget)
			return r.with_error(code::runtime_error,
				"the revision cannot read the steps before it: "
					+ (fold.ran_out() ? fold.failure : fold.budget_loss),
				{{label::value, truncate_for_message(TAU_TO_STR(fm))}});
		// An undecided fold is not evidence that the requested step lies
		// outside the retained history.
		return r.with_error(code::solver_error,
			"the revision cannot read the steps before it: "
				+ fold.failure,
			{{label::value, truncate_for_message(TAU_TO_STR(fm))}});
	}
	if (out != fm) LOG_DEBUG << "The steps from " << anchor << " to "
		<< start << " read into " << LOG_FM(fm) << ": " << LOG_FM(out);
	return r.with_value(out);
}

// @p fm with the always statements of a specification that reads ahead asked
// from step @p from of the run on, in its text. Such a specification is
// written with its statements delayed: `always o1[t+2] = 1` is `always o1[t] =
// 1` started at step 2, and the run keeps the start beside the text. A revision
// that is planned before that step decides the text alone, from its own step on,
// so each conjunct gets the time constraint `[t <= from - 1]` as an
// alternative. One that has it, as those of a specification that looks back do
// (start_reads_at_zero), and one that reads fixed steps only stay as they are.
template <NodeType node>
static tref asked_from_step(tref fm, const int_t from) {
	using tau = tree<node>;
	auto relative = [](tref n) {
		return is<node, tau::constraint>(n)
			|| (is_child<node, tau::io_var>(n) && !is_io_initial<node>(n));
	};
	subtree_map<node, tref> started;
	for (tref aw : tau::get(fm).select_top(
		is_child<node, tau::wff_always>))
	{
		trefs cs;
		::idni::tau_lang::gather_top_conjuncts<node>(tau::trim2(aw), cs);
		for (tref& c : cs) {
			if (!tau::get(c).find_top(relative)) continue;
			const tref before = tau::build_wff_ctn_lteq(
				tau::get(tau::ctnvar, relative_time_variable<node>(c)),
				tau::get_num(static_cast<size_t>(from - 1)));
			trefs ds;
			for (trefs todo{ c }; !todo.empty(); ) {
				tref d = todo.back();
				todo.pop_back();
				if (tau::get(d).child_is(tau::wff_or)) {
					todo.push_back(tau::get(d)[0].second());
					todo.push_back(tau::get(d)[0].first());
				} else ds.push_back(d);
			}
			if (std::ranges::none_of(ds, [&](tref d) {
				return tau::subtree_equals(d, before); }))
					c = tau::build_wff_or(c, before);
		}
		started.emplace(aw, tau::build_wff_always(
			tau::build_wff_and(cs)));
	}
	return started.empty() ? fm : rewriter::replace<node>(fm, started);
}

/** @internal @copydoc interpreter::plan_data_game_update @endinternal */
template <NodeType node>
result<typename interpreter<node>::update_plan>
	interpreter<node>::plan_data_game_update(tref update)
{
	result<update_plan> r;
	LOG_TRACE << "plan_data_game_update/update: " << LOG_FM(update);
	auto dg = std::dynamic_pointer_cast<data_game_step_provider<node>>(
		provider_);
	auto comp = std::dynamic_pointer_cast<composite_step_provider<node>>(
		provider_);
	// a safety run whose update only a game can play (plan_update)
	const bool safety_run = !dg && !comp;
	if (!safety_run && (!dg || !dg->spec) && !comp) {
		r.warning("the running strategy cannot follow a revised "
			"specification; no update was performed");
		return r;
	}
	// A compositional run revises only the parts sharing an output with
	// the update; the others keep playing their strategies.
	std::vector<std::shared_ptr<data_game_step_provider<node>>> kept_parts;
	// The constants the run has chosen; a revision reads them at their
	// values. A run of the game played its specification with the values
	// in it already (make_interpreter); a safety run kept its parts as
	// written.
	const assignment<node> chosen = chosen_constants();
	// the fixed steps already played read their values: from memory,
	// else from the run's history. Memory keeps only the steps the
	// compiled specification reads (prune_memory), and a fixed step the
	// running specification reads can be one the compiled form does not;
	// the history keeps the value memory held for it when it was played.
	// A step neither holds stays unread, and the alternative that reads
	// it is not rebased (rebase). What a time constraint asked of a played
	// step alone is gone first (with_constraints_decided_from).
	auto played_value = [&](tref v) -> tref {
		const int_t tp = get_io_time_point<node>(v);
		const size_t type = tau::get(v).get_ba_type();
		const bool input = tau::get(v).is_input_variable();
		tref name = get_var_name_node<node>(v);
		auto it = memory.find(input
			? build_in_var_at_n<node>(name, tp, type)
			: build_out_var_at_n<node>(name, tp, type));
		if (it != memory.end()) return tau::trim(it->second);
		tref x = history_.value(get_var_name<node>(v), type, input, tp);
		return x ? tau::trim(x) : nullptr;
	};
	auto played = [&](tref fm) {
		fm = with_constraints_decided_from<node>(fm, (int_t)time_point);
		subtree_map<node, tref> values;
		for (tref v : tau::get(fm).select_top(
			is_child<node, tau::io_var>))
		{
			if (!is_io_initial<node>(v)) continue;
			if (get_io_time_point<node>(v) >= (int_t)time_point) continue;
			if (tref x = played_value(v)) values.emplace(v, x);
		}
		return rewriter::replace<node>(fm, values);
	};
	// A goal the run has met is no obligation of the revision, as in
	// plan_update (record_fulfilled_goals): matched before the constants
	// are read, which can change the statement.
	// A part the run has not begun to ask as a whole starts later than the
	// revision; its text does not say so (asked_from_step).
	// Whether a part keeps alternatives, of which a step plays the first that
	// solves, as `(G a) || (G b)`: alternatives_as_one says which part does not.
	bool alternatives_left = false;
	// per part of a safety run, its alternatives without the goals it has met
	std::vector<trefs> parts_to_carry;
	auto running_safety_spec = [&]() {
		auto spec = original_spec;
		for (size_t i = 0; i < spec.size(); ++i) {
			const part_steps steps = part_steps_of(i);
			for (htref& alt : spec[i].first) {
				tref fm = drop_fulfilled_goals(alt->get(),
					part_goal_start(i));
				if (!steps.revised && steps.starts > (int_t)time_point)
					fm = asked_from_step<node>(fm, steps.starts);
				alt = tree<node>::geth(fm);
			}
			trefs& carried = parts_to_carry.emplace_back();
			for (const htref& alt : spec[i].first)
				carried.push_back(read_chosen_constants<node>(
					alt->get(), chosen));
			if (spec[i].first.size() < 2) continue;
			// whether an alternative has a solution depends on the
			// values played
			htrefs now;
			for (const htref& alt : spec[i].first)
				now.push_back(tree<node>::geth(played(alt->get())));
			if (tref one = alternatives_as_one<node>(
				now, (int_t)time_point))
				spec[i].first = { tree<node>::geth(one) };
			else alternatives_left = true;
		}
		return read_chosen_constants<node>(spec_partition_fm(spec),
			chosen);
	};
	tref running_spec = dg
		? drop_fulfilled_goals(dg->spec->get(), dg->offset)
		: safety_run ? running_safety_spec() : tau::_T();
	tref all_parts = running_spec;
	// the parts revised, each with the step it started at
	std::vector<std::pair<tref, int_t>> started;
	if (dg) started.emplace_back(running_spec, dg->offset);
	else if (safety_run) started.emplace_back(running_spec, 0);
	if (comp) {
		std::set<std::string> update_outputs;
		for (tref v : tau::get(update).select_top(
			is_child<node, tau::io_var>))
				if (!tau::get(v).is_input_variable())
					update_outputs.insert(get_var_name<node>(v));
		trefs touched, every;
		for (const auto& part : comp->parts) {
			tref fm = part->spec->get();
			every.push_back(fm);
			const bool hit = std::ranges::any_of(tau::get(fm).select_top(
				is_child<node, tau::io_var>), [&](tref v) {
					return !tau::get(v).is_input_variable()
						&& update_outputs.contains(
							get_var_name<node>(v)); });
			if (hit) {
				// without the goals this part has met
				tref revised = drop_fulfilled_goals(fm, part->offset);
				touched.push_back(revised);
				started.emplace_back(revised, part->offset);
			} else kept_parts.push_back(part);
		}
		running_spec = build_wff_and<node>(touched);
		all_parts = build_wff_and<node>(every);
	}
	// the revised spec with the parts kept as they run
	auto whole = [&](tref alt) {
		if (kept_parts.empty()) return alt;
		trefs fms{ alt };
		for (const auto& part : kept_parts)
			fms.push_back(part->spec->get());
		return build_wff_and<node>(fms);
	};
	// The game builds values of every stream's type: a stream of the
	// update (typed in plan_update) must have the type of the running
	// stream of its name.
	{
		subtree_map<node, size_t> running_types;
		for (tref v : tau::get(all_parts).select_top(
			is_child<node, tau::io_var>))
				running_types.emplace(v, tau::get(v).get_ba_type());
		tref typed = infer_ba_types<node>(update, &running_types).first;
		if (!typed) {
			r.warning("the update gives a stream a type other than "
				"the running one; no update was performed");
			return r;
		}
		update = typed;
	}
	// a constant that took its type from a running stream just now reads
	// its value like the ones plan_update found
	{
		std::vector<std::pair<tref, tref>> read;
		update = read_chosen_constants<node>(update, chosen, &read);
		update = read_chosen_constants_deep<node>(update, chosen);
		report_read_constants<node>(r, read);
	}
	TAU_TRY(tref shifted_update, prepare_update_at_time_point(update));
	if (!shifted_update) return r;
	// The revision reads the run before it (fold_run_history): the update
	// the steps from 0, and a running part the steps since it started. Each
	// reads its time constraints on the run's clock: a running part's
	// count from step 0 (a revision keeps them there), and the update's
	// were moved there from the step it takes effect at
	// (prepare_update_at_time_point).
	{
		// the past operators of the running parts, carried to the step
		// just played, read no step the run dropped (read_history)
		if (time_point > 0
			&& (revision_history_steps || history_.kept_from() > 0))
				carry_past_operators((int_t)time_point - 1);
		bool unread = false;
		auto read = [&](tref fm, int_t anchor, bool of_update = false) {
			auto got = read_history(fm, anchor, of_update);
			tref out = got.has_value() ? got.value() : nullptr;
			r.append(std::move(got).report());
			if (!out) unread = true;
			return out;
		};
		trefs parts;
		for (const auto& [fm, anchor] : started)
			if (tref p = read(fm, anchor)) parts.push_back(p);
		tref read_update = read(shifted_update, 0, true);
		if (r.has_error()) return r;
		if (unread) {
			r.warning("the revision cannot read the steps of the run "
				"before it; no update was performed");
			last_update.reason = update_refusal::history;
			return r;
		}
		if (!started.empty()) running_spec = build_wff_and<node>(parts);
		if (read_update != shifted_update) {
			TAU_TRY(read_update,
				normalizer_keeping_parts<node>(read_update));
			LOG_DEBUG << "Update read with the steps before it: "
				<< LOG_FM(read_update);
			shifted_update = read_update;
		}
	}
	// What the revision decides now reads no step before this one
	// through a past operator, so it is decided as a specification is at
	// step 0 (is_ltl_aba_realizable).
	struct past_from_start_scope {
		bool outer = ltl_past_from_start_time;
		~past_from_start_scope() { ltl_past_from_start_time = outer; }
	} past_from_start;
	ltl_past_from_start_time = true;
	// A part with alternatives plays the first that solves. One that asks nothing
	// any more (`G o1[1] = 0`, once o1[1] = 0 is played) is met at every step, so
	// what comes before it is still what the part asks where it solves; as a
	// disjunction the two would ask nothing, and the part be gone.
	auto with_what_alternatives_ask = [&](tref fm) {
		trefs cs;
		::idni::tau_lang::gather_top_conjuncts<node>(fm, cs);
		bool changed = false;
		for (tref& c : cs) {
			if (!tau::get(c).child_is(tau::wff_or)
				|| !tau::get(c).find_top(is_child<node, tau::wff_always>)
				|| has_hidden_choice_constant<node>(c)) continue;
			trefs asking;
			bool met = false;
			for (tref alt : expression_paths<node>(c)) {
				tref now = without_unasked_statements<node>(played(alt));
				met = tau::get(now).equals_T();
				if (met) break;
				if (!tau::get(now).equals_F()) asking.push_back(now);
			}
			if (!met || asking.empty()) continue;
			c = tau::build_wff_or(asking);
			changed = true;
		}
		return changed ? build_wff_and<node>(cs) : fm;
	};
	if (alternatives_left)
		running_spec = with_what_alternatives_ask(running_spec);
	tref running = fixed_steps_asked_until_played<node>(
		without_dead_sides<node>(played(running_spec)),
		(int_t)time_point, false);
	// A part that still asks something of its outputs is in what the game is
	// given, or the update is refused: a rule is not dropped without a word.
	{
		auto output_names = [](tref fm) {
			std::set<std::string> names;
			for (tref v : tau::get(fm).select_top(
				is_child<node, tau::io_var>))
					if (!tau::get(v).is_input_variable())
						names.insert(get_var_name<node>(v));
			return names;
		};
		const std::set<std::string> given = output_names(running);
		for (const trefs& alternatives : parts_to_carry) {
			if (tau::get(running).equals_F()) break;
			// the first alternative that can still hold
			tref asks = nullptr;
			for (tref alt : alternatives) {
				tref now = without_unasked_statements<node>(played(alt));
				if (tau::get(now).equals_F()) continue;
				asks = now;
				break;
			}
			if (!asks || tau::get(asks).equals_T()) continue;
			const std::set<std::string> outputs = output_names(asks);
			if (outputs.empty() || std::ranges::any_of(outputs,
				[&](const std::string& o) { return given.contains(o); }))
					continue;
			// the steps before this one may have met it (past operators)
			auto read = read_history(asks, 0);
			if (read.has_value() && read.value()
				&& tau::get(without_unasked_statements<node>(
					played(read.value()))).equals_T()) continue;
			std::string names;
			for (const std::string& o : outputs)
				names += (names.empty() ? "" : ", ") + o;
			r.warning("the update would drop what the running "
				"specification asks of " + names
				+ "; no update was performed");
			return r;
		}
	}
	// As in plan_update, only the parts of the running spec that share an
	// output with the update are revised; the others, the definition of
	// the update stream among them, are kept as they run.
	// A choice between statements (`(F a) || (F b)`, as a complement of
	// type tau compiles to one, and as an earlier union
	// leaves one) is one conjunct with all its outputs: it is
	// kept, or revised, as a whole, and what stands beside it apart from it.
	// The alternatives left of a part of a safety run are one too, but the
	// first of them comes first (with_first_alternatives).
	tref revised_part = running, kept = tau::_T();
	{
		union_find_with_sets<decltype(stream_comp), node> uf(stream_comp);
		auto parts = create_spec_partition(running, uf);
		trefs update_reps;
		for (tref clause : expression_paths<node>(shifted_update))
			for (auto& [_, rep] : create_spec_partition(clause, uf))
				if (rep) update_reps.push_back(rep->get());
		trefs touched, untouched;
		for (auto& [part, rep] : parts) {
			const bool hit = rep && std::ranges::any_of(update_reps,
				[&](tref u) { return uf.connected(rep->get(), u); });
			(hit ? touched : untouched).push_back(part->get());
		}
		revised_part = unsqueeze_always(build_wff_and<node>(touched));
		kept = build_wff_and<node>(untouched);
	}
	LOG_DEBUG << "Running part revised by the update: "
		<< LOG_FM(revised_part) << ", part kept: " << LOG_FM(kept);
	std::vector<std::pair<tref, report>> failures;
	// The data game decides each candidate below, the running goals
	// included, and the candidates without them follow; deciding their
	// satisfiability first can take minutes.
	// With no running part sharing an output, the update is the revision
	// as it is: the game decides it, and the probes of a revision would
	// decide it clause by clause.
	const bool nothing_to_revise = tau::get(revised_part).equals_T();
	// The update clause the revision conjoins (the revision takes the
	// first clause that revises): its goals are the update's own.
	tref revised_clause = nothing_to_revise ? shifted_update : nullptr;
	auto revision_r = nothing_to_revise
		? result<std::optional<htrefs>>{}.with_value(
			htrefs{ tree<node>::geth(shifted_update) })
		: pointwise_revision(htrefs{ tree<node>::geth(revised_part) },
			shifted_update, time_point, false, &revised_clause, 0,
			false);
	if ((!revision_r.has_value() || revision_r.has_error())
		&& !report_refutes(revision_r.report()))
	{
		r.append(std::move(revision_r).report());
		demote_errors_with_code(r.report(), code::unsat);
		if (r.has_error()) return r;
		return r.with_error(code::internal_error,
			"the pointwise revision failed without a reason");
	}
	const bool revised = revision_r.has_value()
		&& revision_r.value().has_value();
	htrefs revision;
	if (revised) revision = std::move(*revision_r.value());
	// The parts the update does not touch join each candidate as they
	// run, once the candidate is built: a goal among them is no running
	// goal of the revised part that the fallback may give up.
	auto with_kept = [&](tref fm) {
		return tau::get(kept).equals_T() ? fm
			: unsqueeze_always(tau::build_wff_and(kept, fm));
	};
	// A revision that gives alternatives is no rejected candidate: its
	// report, the probes it rejected included, is the update's own.
	if (revised) r.append(std::move(revision_r).report());
	else failures.emplace_back(revised_part, std::move(revision_r).report());
	// The game counts the steps from the one the revision is made at: a
	// fixed step moves back by time_point, and one before it is refused.
	// So does every time constraint, which the candidate holds on the
	// run's clock: `[t > 3]` of a part running from step 0 is `[t > 1]`
	// in a game played from step 2.
	// the played step the last refused rebase read
	tref rebase_unread = nullptr;
	auto rebase = [&](tref fm) -> tref {
		subtree_map<node, tref> changes;
		for (tref v : tau::get(fm).select_top(
			is_child<node, tau::io_var>))
		{
			if (!is_io_initial<node>(v)) continue;
			const int_t tp = get_io_time_point<node>(v)
				- (int_t)time_point;
			if (tp < 0) { rebase_unread = v; return nullptr; }
			const size_t type = tau::get(v).get_ba_type();
			tref name = get_var_name_node<node>(v);
			changes.emplace(v, tau::trim(tau::get(v).is_input_variable()
				? build_in_var_at_n<node>(name, tp, type)
				: build_out_var_at_n<node>(name, tp, type)));
		}
		return shift_time_constraints<node>(
			rewriter::replace<node>(fm, changes), -(int_t)time_point);
	};
	// A step the run dropped that the update still reads once the steps the run
	// keeps are put into its past operators (plan_update asked every other
	// update before).
	if (holds_past_operator<node>(update) && oldest_kept_step() > 0)
		if (const decided_reads reads = decide_missing_reads_(
			shift_time_constraints<node>(shifted_update,
				-(int_t)time_point)); reads.read)
		{
			refuse_missing_read_(r.report(), reads);
			return r;
		}
	auto fold_failures = [&]() {
		for (auto& [candidate, rep] : failures) {
			append_rejected_candidate(r, "the update candidate was "
				"not accepted", hidden_free_text<node>(candidate),
				std::move(rep));
		}
	};
	// A stream that cannot be opened is an I/O error, neither a refutation
	// nor an undecided game: the candidate has a strategy, so a weaker
	// one, which plays only when a stronger one is refuted, does not take
	// its place, and the run does not go on under the specification the
	// update revises. The update fails with the error that names the
	// stream. safety_plan leaves the report of such a failure here.
	std::optional<report> unopened;
	auto refuse_unopened = [&](report&& opened) -> result<update_plan> {
		fold_failures();
		r.append(std::move(opened));
		return std::move(r);
	};
	// The candidates in order of preference: each alternative of the
	// revision, then, for one that keeps goals of the running
	// specification, the same alternative with the update's goals only.
	// The running goals give way only when the data game shows that the
	// alternative keeping them is unrealizable, and then one at a time:
	// the candidate without them also records its statements (base) and
	// the running goals in the order of the alternative (running), which
	// the loop below adds back, each one whose game is still won.
	struct candidate {
		tref fm;
		tref keeps_goals;
		bool last_resort;
		trefs base = {};
		trefs running = {};
		// the revision operator as one formula (below)
		bool operator_fm = false;
		// the running part with the whole of an update that is a choice,
		// asked before the revision by its clauses: one that is not
		// decided leaves those as they are
		bool whole_choice = false;
	};
	std::unordered_set<tref> refuted;
	// Whether some candidate was skipped without being refuted: no update
	// is then "undecided", not "unsat".
	bool undecided = false;
	std::vector<candidate> candidates;
	// Whether @p f is built with `&&` and `||` alone from step formulas and
	// from always and sometimes statements of step formulas.
	auto is_choice = [](tref f) {
		std::function<bool(tref)> walk = [&](tref n) {
			const auto& t = tau::get(n);
			if (t.child_is(tau::wff_and) || t.child_is(tau::wff_or))
				return walk(t[0].first()) && walk(t[0].second());
			if (t.child_is(tau::wff_always)
				|| t.child_is(tau::wff_sometimes))
					n = tau::trim2(n);
			return !goal_body_nests_temporal<node>(n);
		};
		return tau::get(f).child_is(tau::wff_or) && walk(f);
	};
	// The always and the sometimes statements of a conjunction of them
	// (the conjunctions nested in any way); false when a conjunct is of
	// another kind, such as a disjunction or an until, whose statements
	// are not the formula's own. With @p choices a disjunction of such
	// statements goes there. Any other conjunct about fixed steps or constants
	// only is an always statement (pwr_always_part).
	auto statements = [&](tref f, trefs& alws, trefs& sts,
		trefs* choices = nullptr)
	{
		bool only = true;
		std::function<void(tref)> walk = [&](tref n) {
			const auto& t = tau::get(n);
			if (t.child_is(tau::wff_and)) {
				walk(t[0].first());
				walk(t[0].second());
			} else if (t.child_is(tau::wff_always))
				alws.push_back(n);
			else if (t.child_is(tau::wff_sometimes))
				sts.push_back(n);
			else if (t.equals_T()) return;
			else if (t.equals_F()) only = false;
			else if (choices && is_choice(n)) choices->push_back(n);
			else if (!goal_body_nests_temporal<node>(n))
				alws.push_back(build_wff_always<node>(n));
			else only = false;
		};
		walk(f);
		return only;
	};
	// shared by the revisions of every update clause: a candidate one of
	// them already gave is not played again
	std::unordered_set<tref> seen;
	// The update clause a revision was made by, with the parts it does
	// not touch: the alternative pointwise_revision appends where the
	// update has no solution with the running part (its gate), which
	// drops the running part at every step, as the last resort does. An
	// undecided revision skips it as it skips the last resort (below).
	std::unordered_set<tref> update_alone;
	// The candidates of `alternatives`, the revision by the update clause
	// `clause`, in order.
	auto revision_candidates = [&](const htrefs& alternatives, tref clause) {
		std::vector<candidate> out;
		// The goals of the update clause the revision conjoined are its
		// direct sometimes statements; every eventuality in it, nested
		// ones such as the F of `G F p` included, is the update's own,
		// and any other goal of an alternative is a running one.
		trefs update_alws, update_goals, update_eventualities;
		const bool update_of_statements = clause
			&& statements(clause, update_alws, update_goals);
		if (update_of_statements)
			update_eventualities = tau::get(clause).select_top(
				is_child<node, tau::wff_sometimes>);
		auto add = [&](tref c, tref source, trefs base = {},
			trefs running = {})
		{
			if (c && seen.insert(c).second)
				out.push_back({ c, source, false, std::move(base),
					std::move(running) });
		};
		for (const htref& alt_h : alternatives)
			add(with_kept(alt_h->get()), nullptr);
		// Every always statement of the alternative with the update's
		// goals: built only when the alternative and the update clause
		// are conjunctions of always and sometimes statements, as a
		// statement under a disjunction or an F is none of theirs. Any
		// other alternative is tried intact only.
		if (update_of_statements) for (const htref& alt_h : alternatives) {
			tref alt = alt_h->get();
			trefs alws, sts;
			if (!statements(alt, alws, sts)) continue;
			// no running goal to give up
			if (std::ranges::all_of(sts, [&](tref s) {
				return std::ranges::find(update_eventualities, s)
					!= update_eventualities.end(); })) continue;
			trefs parts = alws;
			parts.insert(parts.end(), update_goals.begin(),
				update_goals.end());
			// the running goals, in the order of the alternative
			trefs running;
			for (tref st : sts)
				if (std::ranges::find(update_eventualities, st)
					== update_eventualities.end())
						running.push_back(st);
			if (!parts.empty())
				add(with_kept(build_wff_and<node>(parts)),
					with_kept(alt), parts, std::move(running));
		}
		return out;
	};
	candidates = revision_candidates(revision, revised_clause);
	// A running part with a choice between statements is revised path by path
	// (pointwise_revision). Where it holds with the update as it is, it is
	// kept so: a path asks more than the choice, and may be lost where the
	// choice is won.
	if (revised && !nothing_to_revise && revised_clause) {
		trefs alws, sts, choices;
		if (statements(revised_part, alws, sts, &choices)
			&& !choices.empty())
		{
			tref all = with_kept(drop_repeated_conjuncts<node>(
				build_wff_and<node>(revised_part, revised_clause)));
			if (seen.insert(all).second)
				candidates.insert(candidates.begin(),
					candidate{ all, nullptr, false });
		}
	}
	// The complement of a set compiles to a choice, "the inputs leave the path
	// the program predicts, or the set is broken on it". Its clauses revise one
	// by one, and a rule can hold with the whole of it and with no clause
	// alone: `o2[t] = o2[t-1]` from o2 = 1 is outside {G o2[t] = i2[t]'}, as it
	// breaks it where i2 is 1, but not on every input. So the running part with
	// the whole update comes first. The clauses of a disjunction the user wrote
	// keep their order, and the sides of a union their constant.
	auto has_side = [](tref n) {
		if (!is_uconst<node>(n)) return false;
		const auto name = tau::get(n).get_string();
		return is_hidden_choice_constant_name(name)
			&& !is_hidden_prediction_constant_name(name);
	};
	if (!nothing_to_revise && !tau::get(shifted_update).find_top(has_side)) {
		trefs cs;
		::idni::tau_lang::gather_top_conjuncts<node>(shifted_update, cs);
		if (std::ranges::any_of(cs, [&](tref c) {
			return tau::get(c).child_is(tau::wff_or)
				&& !hidden_prefixes<node>(c).empty(); }))
		{
			tref all = with_kept(drop_repeated_conjuncts<node>(
				unsqueeze_always(tau::build_wff_and(revised_part,
					shifted_update))));
			if (seen.insert(all).second)
				candidates.insert(candidates.begin(), candidate{ all,
					nullptr, false, {}, {}, false, true });
		}
	}
	// Last, the update with the parts it does not touch: when the data
	// game refutes every alternative of the revision by every update
	// clause, a realizable update is still applied.
	if (tref last = with_kept(shifted_update); seen.insert(last).second)
		candidates.push_back({ last, nullptr, true });
	// The game decides each candidate as a whole, so the alternatives of
	// the revision are no pointwise choice here: the conjunction with the
	// update, refuted for one input sequence, gave way to the update alone
	// at every step, and the running part was lost where it holds with the
	// update (the conjunction, when its game is won, is played: it is a
	// program of the revision). The revision as one formula, the
	// revision operator at every step,
	//   phi * psi = G(psi && ((ex o. phi && psi) -> phi)) && goals,
	// o the outputs of the step (pwr_revise_bodies), comes after the
	// conjunctions with the update and before the update alone. phi is the
	// always part of the revised running part and psi that of the update
	// clause, each the conjunction of its always statements, taken by the
	// groups that share an output as a run without a game has them, lookbacks
	// included (they read the values played); the goals are the update's,
	// first with the running ones, then without them (as for the other
	// candidates). Built for every update clause a revision is made by
	// (the first one below, a later one in revise_next) when both are
	// conjunctions of always and sometimes statements whose always bodies
	// are step formulas; any other form is revised by the temporal
	// procedure (pointwise_revision), whose result is the candidate. The
	// revision gives no guard here (pointwise_revision, step_guards): "the
	// update where the running part solves", decided as a whole, is the
	// update alone or one the inputs must keep, never a revision played
	// before the operator.
	// Where the running part holds a choice between statements, as a union leaves
	// one, the choice is asked like the goals: with them, or given up with them.
	// Before it is given up, each side of it is revised as a rule of its own, since
	// a program of the revised choice keeps to one side: one that the update goes
	// against at one step gives way there alone. Not the alternatives left of a
	// part, of which a step plays the first that solves.
	auto operator_candidates = [&](tref clause)
		-> result<std::vector<candidate>>
	{
		result<std::vector<candidate>> r;
		std::vector<candidate> chis;
		trefs p_alws, p_sts, p_choices, u_alws, u_sts;
		const bool of_statements = clause
			&& statements(revised_part, p_alws, p_sts, &p_choices)
			&& statements(clause, u_alws, u_sts)
			&& !(p_alws.empty() && p_choices.empty()) && !u_alws.empty();
		if (!of_statements) {
			LOG_DEBUG << "The running part or the update clause is no "
				"conjunction of always and sometimes statements: the "
				"revision is the temporal procedure's";
			return r.with_value(std::move(chis));
		}
		trefs ub;
		for (tref a : u_alws) ub.push_back(tau::trim2(a));
		const tref u_body = build_wff_and<node>(ub);
		// The operator of the always statements @p alws, its goals the
		// update's, with the running goals @p goals the update does not
		// issue itself and, as the next candidate, without them.
		using revised_t = std::pair<tref, tref>;
		auto revise = [&](const trefs& alws, const trefs& goals)
			-> result<revised_t>
		{
			result<revised_t> r;
			const revised_t no_operator{ nullptr, nullptr };
			trefs pb;
			for (tref a : alws) pb.push_back(tau::trim2(a));
			// the operator binds the outputs of one step: a body that
			// nests a temporal operator reads other steps through it
			if (pb.empty()
				|| std::ranges::any_of(pb, goal_body_nests_temporal<node>)
				|| std::ranges::any_of(ub, goal_body_nests_temporal<node>))
			{
				LOG_DEBUG << "No always body, or one that nests a temporal "
					"operator: the revision is the temporal procedure's";
				return r.with_value(no_operator);
			}
			auto chi_r = pwr_revise_bodies<node>(build_wff_and<node>(pb),
				u_body, time_point);
			tref chi_body = nullptr;
			if (chi_r.has_value()) {
				auto body_r = normalize_non_temp<node>(chi_r.value());
				if (body_r.has_value()) chi_body = body_r.value();
				r.append(std::move(body_r).report());
			}
			r.append(std::move(chi_r).report());
			if (!chi_body) {
				demote_errors_with_code(r.report(), code::unsat);
				if (r.has_error()) return r;
				return r.with_error(code::solver_error,
					"the revision of the running specification by the "
					"update could not be built",
					{{label::value, truncate_for_message(
						hidden_free_text<node>(clause))}});
			}
			if (tau::get(chi_body).equals_F())
				return r.with_value(no_operator);
			trefs running_goals;
			for (tref st : goals)
				if (std::ranges::find(u_sts, st) == u_sts.end())
					running_goals.push_back(st);
			tref with_update_goals = build_wff_and<node>(
				build_wff_always<node>(chi_body),
				build_wff_and<node>(u_sts));
			return r.with_value(revised_t{ running_goals.empty() ? nullptr
				: with_kept(build_wff_and<node>(with_update_goals,
					build_wff_and<node>(running_goals))),
				with_kept(with_update_goals) });
		};
		auto add = [&](tref fm) {
			if (fm && seen.insert(fm).second)
				chis.push_back({ fm, nullptr, false, {}, {}, true });
		};
		trefs goals = p_sts;
		goals.insert(goals.end(), p_choices.begin(), p_choices.end());
		TAU_TRY(const revised_t rules, revise(p_alws, goals));
		add(rules.first);
		if (!alternatives_left && !p_choices.empty()) {
			// the running part with a side of each choice, the first
			// sides first
			std::vector<std::pair<trefs, trefs>> parts{ { p_alws, p_sts } };
			for (tref choice : p_choices) {
				std::vector<std::pair<trefs, trefs>> next;
				for (const auto& [alws, sts] : parts)
					for (tref side : expression_paths<node>(choice)) {
						auto with = std::make_pair(alws, sts);
						if (next.size() < 8 && statements(side,
							with.first, with.second))
								next.push_back(std::move(with));
					}
				parts = std::move(next);
			}
			for (const auto& [alws, sts] : parts) {
				auto side = revise(alws, sts);
				if (side.has_value()) {
					add(side.value().first);
					add(side.value().second);
				}
				report rep = std::move(side).report();
				rep.demote_errors_to_warnings();
				r.append(std::move(rep));
			}
		}
		add(rules.second);
		return r.with_value(std::move(chis));
	};
	// Puts @p chis, the operator candidates of the update clause @p clause,
	// into @p list right after the conjunctions with that clause: before
	// the clause alone (as it is, or as the candidate without the running
	// goals of one that keeps them) or the last resort, else at the end.
	auto insert_operator = [&](std::vector<candidate>& list, tref clause,
		const std::vector<candidate>& chis)
	{
		const tref alone = with_kept(clause);
		auto at = std::ranges::find_if(list, [&](const candidate& c) {
			return c.last_resort || c.fm == alone
				|| c.keeps_goals == alone; });
		for (const candidate& c : chis)
			LOG_DEBUG << "The revision as one formula: " << LOG_FM(c.fm);
		list.insert(at, chis.begin(), chis.end());
	};
	// An operator that cannot be built is no candidate, as for a later
	// clause (revise_next): its report joins the rejected candidates, and
	// the other candidates are still decided. It is not refuted either,
	// so the revision is undecided: the update alone, which drops the
	// running part at every step, is skipped, and with no candidate won
	// the update could not be decided, not unsat.
	if (revised && !nothing_to_revise && revised_clause) {
		update_alone.insert(with_kept(revised_clause));
		auto chis = operator_candidates(revised_clause);
		if (chis.has_value()) {
			insert_operator(candidates, revised_clause, chis.value());
			r.append(std::move(chis).report());
		} else {
			failures.emplace_back(revised_clause,
				std::move(chis).report());
			undecided = true;
		}
	}
	// The update clauses after the one the revision conjoined, in the
	// order pointwise_revision reads them (the paths of the normalized
	// update): it revises by the first clause that gives a revision, so
	// these are the ones it did not try. None when the revision read the
	// update as a whole.
	trefs later_clauses;
	if (revised && revised_clause && !nothing_to_revise) {
		TAU_TRY(tref normalized,
			normalizer_keeping_parts<node>(shifted_update));
		trefs clauses;
		for (tref c : expression_paths<node>(normalized))
			clauses.push_back(c);
		auto at = std::ranges::find(clauses, revised_clause);
		if (at != clauses.end())
			later_clauses.assign(std::next(at), clauses.end());
	}
	// The operands of a union have no order, unlike the clauses of a
	// disjunction the user wrote: where the running part holds together
	// with any of them nothing of it gives way, so these conjunctions come
	// before every candidate of the clause above, of which one can give up
	// the running part at a step that clause names.
	if (has_hidden_choice_constant<node>(shifted_update)) {
		std::vector<candidate> together;
		for (tref c : later_clauses) {
			tref all = with_kept(unsqueeze_always(
				tau::build_wff_and(revised_part, c)));
			if (seen.insert(all).second)
				together.push_back({ all, nullptr, false });
		}
		candidates.insert(candidates.begin(),
			together.begin(), together.end());
	}
	size_t next_clause = 0;
	// the setting the revision above was made under, which the games
	// below change
	const bool revision_from_later_step = ltl_played_from_later_step;
	// When the data game has refuted every candidate so far, the revision
	// by the next update clause that gives one keeps the running parts the
	// update alone drops: its candidates go in at position `at`, before
	// the update alone. False when no clause gives more candidates, or
	// when the revision by a clause fails without refuting it (or its
	// operator cannot be built, and it gives no other candidate): the
	// update alone is then no fallback the revision would have reached,
	// and the search stops undecided.
	auto revise_next = [&](size_t at) {
		while (next_clause < later_clauses.size()) {
			tref c = later_clauses[next_clause++];
			LOG_DEBUG << "Every candidate of the revision was refuted; "
				"revising by the next update clause: " << LOG_FM(c);
			tref by = nullptr;
			auto next_r = [&] {
				struct restore_t {
					bool outer;
					~restore_t() { ltl_played_from_later_step = outer; }
				} restore{ ltl_played_from_later_step };
				ltl_played_from_later_step = revision_from_later_step;
				return pointwise_revision(
					htrefs{ tree<node>::geth(revised_part) }, c,
					time_point, false, &by, 0, false);
			}();
			if ((!next_r.has_value() || next_r.has_error())
				&& !report_refutes(next_r.report()))
			{
				failures.emplace_back(c, std::move(next_r).report());
				undecided = true;
				return false;
			}
			if (!next_r.has_value() || !next_r.value().has_value()) {
				failures.emplace_back(c, std::move(next_r).report());
				continue;
			}
			htrefs next_revision = std::move(*next_r.value());
			r.append(std::move(next_r).report());
			auto more = revision_candidates(next_revision, by ? by : c);
			update_alone.insert(with_kept(by ? by : c));
			// The operator by this clause, as by the first one. One
			// that cannot be built is no candidate; the clause's other
			// candidates still are. Not refuted, it leaves the revision
			// undecided, as above: no later clause is tried, and the
			// update alone is skipped.
			auto chis = operator_candidates(by ? by : c);
			if (chis.has_value()) {
				insert_operator(more, by ? by : c, chis.value());
				r.append(std::move(chis).report());
			} else {
				failures.emplace_back(c, std::move(chis).report());
				undecided = true;
			}
			if (more.empty()) {
				if (undecided) return false;
				continue;
			}
			candidates.insert(candidates.begin()
				+ static_cast<std::ptrdiff_t>(at),
				more.begin(), more.end());
			return true;
		}
		return false;
	};
	// A candidate the data game does not decide may still have a strategy
	// another route gives as a safety formula (the qlt synthesis of a
	// plain safety update, say): the run then executes that formula, from
	// the revision step on, as make_interpreter does. The formula counts
	// its fixed steps and its time constraints from the revision step,
	// like the game; the safety plan reads both on the run's clock.
	auto safety_plan = [&](tref alt, tref safety_fm,
		std::optional<ltl_aba_solution<node>>&& sol)
		-> std::optional<update_plan>
	{
		if (auto past = moved_past_last_time_point<node>(safety_fm,
			time_point))
		{
			report refused;
			refused.error(code::unsupported_operation, *past);
			failures.emplace_back(alt, std::move(refused));
			return std::nullopt;
		}
		safety_fm = shift_time_constraints<node>(safety_fm,
			(int_t)time_point);
		trefs fixed = tau::get(safety_fm).select_top(
			is_child<node, tau::io_var>);
		tref absolute = shift_const_io_vars_in_fm<node>(safety_fm, fixed,
			time_point);
		// The encoding of a strategy is measured before and after its
		// normalization, as make_interpreter measures the one it runs:
		// one too large to execute is refused with its size.
		const size_t states = sol ? sol->aut.num_states : 0;
		auto refuse_encoding = [&] {
			report too_large;
			too_large.error(code::out_of_range,
				::idni::tau_lang::strategy_too_large_message());
			failures.emplace_back(alt, std::move(too_large));
		};
		if (sol && encoding_too_large<node>(absolute, states,
			"before the normalization the interpreter makes of it"))
		{
			refuse_encoding();
			return std::nullopt;
		}
		auto normalized = normalizer<node>(absolute);
		if (!normalized.has_value()) {
			failures.emplace_back(alt, std::move(normalized).report());
			return std::nullopt;
		}
		tref spec = normalized.value();
		if (sol && encoding_too_large<node>(spec, states,
			"in the normal form the interpreter runs"))
		{
			refuse_encoding();
			return std::nullopt;
		}
		report normalized_rep = std::move(normalized).report();
		for (tref clause : expression_paths<node>(spec)) {
			union_find_with_sets<decltype(stream_comp), node> uf(
				stream_comp);
			auto partition = create_spec_partition(clause, uf);
			std::vector<htrefs> ubt;
			std::vector<std::pair<htrefs, htref>> parts;
			bool executable = true;
			const int_t aw_warm_up =
				always_lookback_of_clause<node>(clause);
			for (auto& [part, rep] : partition) {
				tref part_t = part->get();
				// its fixpoint lines name the flags as renamed below
				fixpoint_trace_hold held;
				auto ctn = get_executable_spec(part_t, time_point,
					nullptr, aw_warm_up);
				if (!ctn.has_value()) {
					failures.emplace_back(clause,
						std::move(ctn).report());
					executable = false;
					break;
				}
				ubt.push_back({ tree<node>::geth(ctn.value()) });
				std::map<std::string, std::string> renamed;
				keep_flags_apart<node>(ubt, ubt.size() - 1, &renamed);
				held.release(renamed);
				parts.emplace_back(htrefs{ part }, rep);
				r.merge(std::move(ctn));
			}
			if (!executable) continue;
			// the streams the update names as written: read at the run's
			// values of its constants it can have lost one
			trefs fms{ clause };
			if (tref written = input_as_written(update))
				fms.push_back(written);
			auto opened = open_candidate_streams(fms);
			if (!opened.has_value()) {
				unopened = std::move(opened).report();
				return std::nullopt;
			}
			r.append(std::move(opened).report());
			update_plan plan = make_update_plan(std::move(ubt),
				std::move(parts), std::move(uf), std::move(opened.value()),
				hidden_free_text<node>(clause));
			// A strategy with state starts in its initial state at the
			// revision step, as one of a specification starts at step 0
			// (make_interpreter): the steps before its G body applies,
			// as many as the lookback of the parts, get the fixed-time
			// warm-up that starts the machine and takes one transition
			// per step, moved from step 0 to the revision step. Its
			// state bits at the steps before the revision are never
			// read: the warm-up reads none before its first step, and
			// the G body reads them from its first step after it.
			if (states > 1) {
				report started_rep;
				bool started = false;
				if constexpr (pack_can_host_bool<node>()) {
					trefs io_vars;
					for (const htrefs& ubt_part : plan.ubt_ctn)
						for (const htref& ubt_alt : ubt_part) {
							trefs vs = tau::get(ubt_alt->get())
								.select_top(is_child<node,
									tau::io_var>);
							io_vars.insert(io_vars.end(),
								vs.begin(), vs.end());
						}
					const int_t warmup_steps =
						::idni::tau_lang::get_max_shift<node>(io_vars);
					if (warmup_steps >= 1) {
						auto warm = ::idni::tau_lang::
							encode_mealy_warmup<node>(*sol,
								::idni::tau_lang::mealy_state_bits(
									states), warmup_steps);
						tref warm_fm = warm.has_value()
							? warm.value() : nullptr;
						started_rep = std::move(warm).report();
						if (warm_fm) {
							warm_fm = shift_const_io_vars_in_fm<node>(
								warm_fm, tau::get(warm_fm).select_top(
									is_child<node, tau::io_var>),
								time_point);
							plan.ubt_ctn.push_back(htrefs{
								tree<node>::geth(warm_fm) });
							// never revised, so no representative
							plan.spec.emplace_back(htrefs{
								tree<node>::geth(warm_fm) }, nullptr);
							plan.strategy_start = (int_t)time_point;
							started = true;
						}
					}
				}
				if (!started) {
					if (!started_rep.has_error())
						started_rep.error(code::unsupported_operation,
							"the strategy of the revised specification "
							"has state, and its initial state cannot "
							"be fixed at the revision step");
					failures.emplace_back(alt, std::move(started_rep));
					return std::nullopt;
				}
				r.append(std::move(started_rep));
			}
			plan.provider = std::make_shared<solve_step_provider<node>>();
			plan.solution = std::move(sol);
			r.append(std::move(normalized_rep));
			return plan;
		}
		failures.emplace_back(alt, std::move(normalized_rep));
		return std::nullopt;
	};
	// Each game below plays its candidate from this step, as
	// pointwise_revision decides it: after step 0 without the identities
	// of the past rewrite that hold only at step 0.
	struct later_step_scope {
		bool outer = ltl_played_from_later_step;
		bool outer_revision = ltl_revision_planned;
		~later_step_scope() {
			ltl_played_from_later_step = outer;
			ltl_revision_planned = outer_revision;
		}
	} later_step;
	ltl_played_from_later_step = time_point > 0;
	ltl_revision_planned = true;
	// the first candidate whose data game is won
	// Each candidate, and the caller, find ctx as it was. The accepted
	// plan carries its own copy.
	const io_context<node> entry_ctx = ctx;
	struct restore_ctx {
		io_context<node>& to;
		const io_context<node>& from;
		~restore_ctx() { to = from; }
	} restore{ ctx, entry_ctx };
	// the step the run dropped is named once
	bool dropped_named = false;
	// The values the game reads before the revision step: from
	// memory, which keeps only the steps the running specification
	// reads, else from the run's history, as an update reads a
	// fixed step (prepare_update_at_time_point).
	auto played_before = [&](const data_game_strategy<node>& g) {
		assignment<node> m = memory;
		const int_t oldest = oldest_kept_step();
		for (const auto& x : g.streams)
			for (size_t k = 1; k <= g.depth; ++k) {
				const int_t at = (int_t)time_point - (int_t)k;
				if (at < oldest) break;
				tref key = x.input
					? build_in_var_at_n<node>(x.name, at, x.tid)
					: build_out_var_at_n<node>(x.name, at, x.tid);
				if (m.contains(key)) continue;
				if (tref v = history_.value(x.name, x.tid, x.input,
					at)) m.emplace(key, v);
			}
		return m;
	};
	// A safety run keeps the values it played, and a stream
	// absent from them at every step is new to the run.
	auto from_memory = [&](const data_game_strategy<node>& g,
		const assignment<node>& played, const unread_step& unread)
		-> std::optional<std::vector<std::vector<tref>>>
	{
		std::vector<std::vector<tref>> prior(g.streams.size());
		for (size_t s = 0; s < g.streams.size(); ++s) {
			const auto& x = g.streams[s];
			const bool known = std::ranges::any_of(played,
				[&](const auto& kv) {
					return get_var_name<node>(kv.first)
						== x.name; });
			for (size_t k = 1; k <= g.depth; ++k) {
				const int_t at = (int_t)time_point - (int_t)k;
				tref v = nullptr;
				if (at >= 0) {
					auto it = played.find(x.input
						? build_in_var_at_n<node>(x.name, at, x.tid)
						: build_out_var_at_n<node>(x.name, at, x.tid));
					if (it != played.end()) v = it->second;
				}
				if (x.own) v = build_bf_f_type<node>(x.tid);
				else if (!v && (!known || unread(x.name, at)))
					v = input_before_start<node>(x.tid,
						pack_type_is_dense_order<node>(x.tid));
				if (!v) return std::nullopt;
				prior[s].push_back(v);
			}
		}
		return prior;
	};
	// The values before the revision step the game @p g of the candidate
	// @p fm reads, @p fm on the game's clock. The game keeps every stream
	// for as many steps as the deepest read of any, so it names steps of a
	// stream that nothing asks for: further back than @p fm reads the stream
	// (a stream an earlier update added may not have had a value there), and
	// before step 0 when no statement of @p fm depends on a read of a step
	// that does not exist. They are 0. Without a value there the revised
	// specification would restart (below), and no rule of the run would be
	// asked for as many steps as the update looks back.
	auto prior_of = [&](const data_game_strategy<node>& g, tref fm) {
		const assignment<node> played = played_before(g);
		const bool zero_before_start = (int_t)g.depth > (int_t)time_point
			&& !decide_missing_reads_(fm).read;
		// the steps before this one @p fm reads each stream at: those a
		// conjunct of an always statement reads where its time constraints
		// ask it, else each as far back as the statement reads. A read ahead
		// moves the statement that holds it, so nothing is known then.
		std::set<std::string> names;
		std::set<std::pair<std::string, int_t>> read;
		bool ahead = false;
		for (tref v : tau::get(fm).select_all(
			is_child<node, tau::io_var>))
		{
			if (tau::get(v).find_top(is<node, tau::fwd_shift>))
				ahead = true;
			names.insert(get_var_name<node>(v));
		}
		auto io_vars_of = [](tref n) { return tau::get(n).select_all(
			is_child<node, tau::io_var>); };
		auto reads_of = [&](auto&& self, tref st) -> void {
			const auto& t = tau::get(st);
			if (t.child_is(tau::wff_and) || t.child_is(tau::wff_or)) {
				self(self, t[0].first());
				self(self, t[0].second());
				return;
			}
			if (!t.child_is(tau::wff_always)
				|| goal_body_nests_temporal<node>(tau::trim2(st)))
			{
				for (tref v : io_vars_of(st))
					for (int_t k = 1; k <= get_io_var_shift<node>(v); ++k)
						read.emplace(get_var_name<node>(v),
							(int_t)time_point - k);
				return;
			}
			trefs cs;
			::idni::tau_lang::gather_top_conjuncts<node>(
				tau::trim2(st), cs);
			for (tref c : cs)
				for (int_t u = 0; u < get_max_shift<node>(io_vars_of(c));
					++u)
						for (tref v : io_vars_of(
							asked_at_step<node>(c, u)))
								if (get_io_var_shift<node>(v) > u)
									read.emplace(get_var_name<node>(v),
										(int_t)time_point + u
										- get_io_var_shift<node>(v));
		};
		reads_of(reads_of, fm);
		const unread_step unread = [&](const std::string& name, int_t at) {
			if (at < 0 && zero_before_start) return true;
			return !ahead && names.contains(name)
				&& !read.contains({ name, at });
		};
		return comp ? comp->prior_values(g, played, (int_t)time_point,
				unread)
			: dg ? dg->prior_values(g, played, (int_t)time_point, unread)
			: from_memory(g, played, unread);
	};
	// Whether the game @p g of the candidate @p fm, started from the values
	// already played, could credit a running goal with a witness that reads a
	// step before step 0: the game reads the @c depth steps before the
	// revision step. A goal reads any step from there on, as the other
	// statements do, also when an update brought it. A goal the candidate does
	// not keep is counted too, which can only refuse. Beside a running
	// specification that has no obligation nothing is refused. Beside one that
	// has, an obligation that is no top-level sometimes statement, nor one a
	// top-level disjunction offers, is not followed here: it refuses.
	auto goal_reads_before_step_zero = [&](const data_game_strategy<node>& g,
		tref fm)
	{
		if (running_goals().empty() && (tau::get(running).equals_T()
			|| is_always_only<node>(running))) return false;
		if (realizability_has_game_operators<node>(update)
			|| sat_has_ltl_operators<node>(fm)) return true;
		trefs cs;
		::idni::tau_lang::gather_top_conjuncts<node>(fm, cs);
		size_t top = 0, all = 0;
		for (tref c : cs) for (tref goal : get_dnf_wff_clauses<node>(c))
			if (tau::get(goal).child_is(tau::wff_sometimes)) ++top;
		for ([[maybe_unused]] tref n : tau::get(fm).select_all(
			is_child<node, tau::wff_sometimes>)) ++all;
		if (top != all) return true;
		return !running_goals().empty()
			&& (int_t)time_point < (int_t)g.depth;
	};
	// Whether a candidate keeping running goals is won as the loop below
	// decides the candidate it plays: at step 0, its data game is won.
	// After step 0, it is won from the values already played (the game
	// without the warm-up of its lookbacks first, then, when its data game
	// from the revision step is won, the one with it), or that game is
	// won and the candidate reads a step the run has no value of and
	// restarts. A game lost from the revision step is decided from the
	// values played too: the warm-up asks no clause at a step whose
	// lookback reaches before the revision, so a pending goal that reads
	// a played step has no witness there, while the played values give
	// it one. So a goal the played values rule out is given up here, and
	// one they keep is kept, not decided in the candidate assembled from
	// the goals kept. A game lost from the revision step whose game from
	// the played values can read a step before step 0 for a running goal
	// is not decided from them (goal_reads_before_step_zero).
	// False also when the game does not decide it, or the candidate is
	// not one it decides directly (one that reads a fixed step the run has
	// no value of, or one that brings an uninterpreted constant). A goal it
	// keeps is then given up, as the candidate without the running goals
	// gives them all up.
	auto goal_game_won = [&](tref fm) {
		tref unread_before = rebase_unread;
		tref rebased = rebase(played(fm));
		rebase_unread = unread_before;
		if (!rebased) return false;
		if (ltl_past_over_future_rewrite)
			rebased = rewrite_past_over_future<node>(rebased, true);
		if (!constants_of<node>(rebased).empty()) return false;
		std::shared_ptr<data_game_strategy<node>> won;
		bool unrealizable = false;
		auto game = ltl_to_safety_formula_full<node>(rebased, &won, true,
			&unrealizable);
		const bool won_from_step = game.has_value() && won
			&& !unrealizable;
		if (time_point == 0) return won_from_step;
		if (won_from_step) {
			if (!prior_of(*won, rebased)) return true;
		} else if (!unrealizable) return false;
		std::shared_ptr<data_game_strategy<node>> continuous;
		bool lost = false;
		auto again = [&] {
			struct restore_t {
				bool warm_up;
				~restore_t() { ltl_skeleton_without_warm_up = warm_up; }
			} restore{ ltl_skeleton_without_warm_up };
			ltl_skeleton_without_warm_up = true;
			return ltl_to_safety_formula_full<node>(rebased, &continuous,
				true, &lost);
		}();
		bool started = false;
		if (!won_from_step && continuous
			&& goal_reads_before_step_zero(*continuous, rebased)) return false;
		if (again.has_value() && continuous)
			if (auto from = prior_of(*continuous, rebased); from) {
				auto from_played = continuous->start_from(*from);
				if (!from_played.has_value()) return false;
				started = from_played.value();
				lost = !started
					&& !past_testers_predict_inputs<node>(rebased);
			}
		if (started) return true;
		if (lost || !won_from_step) return false;
		auto prior = prior_of(*won, rebased);
		if (!prior) return true;
		auto with_warm_up = won->start_from(*prior);
		return with_warm_up.has_value() && with_warm_up.value();
	};
	// @p fm with the first alternative in the place of each `(G a) || (G b)`
	// among its conjuncts, as alternatives_left leaves them: a step plays the
	// first that solves, so where a holds from now on for every input, the run
	// plays it. As a choice of the game, b could be kept from now on. The
	// disjunction itself is asked after it. The sides of a union are chosen
	// by a constant and stay.
	auto with_first_alternatives = [&](tref fm) {
		trefs cs;
		::idni::tau_lang::gather_top_conjuncts<node>(fm, cs);
		bool changed = false;
		for (tref& c : cs) {
			if (!tau::get(c).child_is(tau::wff_or)
				|| !tau::get(c).find_top(is_child<node, tau::wff_always>)
				|| has_hidden_choice_constant<node>(c)) continue;
			for (tref first : expression_paths<node>(c)) {
				c = first;
				changed = true;
				break;
			}
		}
		return changed ? unsqueeze_always(build_wff_and<node>(cs)) : fm;
	};
	bool operator_refuted_noted = false;
	// Per candidate, the choices left of the bits it brings (the side of a
	// union, a membership): not those its game was lost with.
	subtree_map<node, tref> choices_left;
	// the update as a candidate holds it
	const tref update_asked = played(shifted_update);
	// the candidates first_steps_written_out gave
	std::unordered_set<tref> written_out;
	// the candidates such a form comes right after, and those of them that
	// come again after it
	std::unordered_set<tref> written_next, once_more;
	// what each of them does not ask at a first step
	std::unordered_map<tref, trefs> not_asked;
	// per candidate that looks back, its form that leaves out what reads an input
	// the run did not read: refuted, it refutes the candidate, whose own game
	// would start from values of its own and ask nothing at its first steps
	std::unordered_map<tref, tref> asks_less;
	for (size_t ci = 0;; ++ci) {
		// every candidate so far is refuted: the revision by the next
		// update clause comes before the update alone (an undecided
		// candidate stops the search, as it skips the update alone)
		if ((ci == candidates.size() || candidates[ci].last_resort)
			&& !undecided) revise_next(ci);
		if (ci >= candidates.size()) break;
		if (alternatives_left) {
			const tref choice = candidates[ci].fm;
			if (tref first = with_first_alternatives(choice);
				first != choice && seen.insert(first).second)
			{
				candidate c = candidates[ci];
				c.fm = first;
				c.base.clear();
				c.running.clear();
				if (update_alone.contains(choice)) update_alone.insert(first);
				if (written_out.contains(choice)) written_out.insert(first);
				candidates.insert(candidates.begin()
					+ static_cast<std::ptrdiff_t>(ci), std::move(c));
			}
		}
		// A candidate that looks back is asked again with its first steps
		// written out at the values played, right after it, so only when it
		// was refused: the game from the values already played is called
		// lost where some other history loses it. Where the run has no value
		// of an input it reads, that comes first: the candidate itself would
		// restart, and ask nothing at its first steps. What reads such an
		// input is asked for every value of it, then not at all.
		if (time_point > 0 && !written_out.contains(candidates[ci].fm)) {
			const tref looks_back = candidates[ci].fm;
			bool unknown = false, cannot_hold = false;
			auto write_out = [&](bool for_every_value) {
				trefs left_out;
				const tref asked = played(looks_back);
				// The values of the constants a candidate brings are
				// chosen for its game from this step, which does not
				// count a goal met by a step played before: there it is
				// written out. Without one that game is asked again from
				// the values played.
				tref written = first_steps_written_out<node>(
					asked, update_asked, (int_t)time_point,
					played, for_every_value,
					!constants_of<node>(asked).empty(), unknown,
					left_out, cannot_hold);
				if (written && unknown && !for_every_value)
					asks_less.emplace(looks_back, written);
				if (!written || !seen.insert(written).second) return;
				written_out.insert(written);
				if (!unknown) written_next.insert(looks_back);
				if (!left_out.empty())
					not_asked.emplace(written, std::move(left_out));
				candidate c = candidates[ci];
				c.fm = written;
				c.base.clear();
				c.running.clear();
				if (update_alone.contains(looks_back))
					update_alone.insert(written);
				candidates.insert(candidates.begin()
					+ static_cast<std::ptrdiff_t>(unknown ? ci : ci + 1),
					std::move(c));
			};
			write_out(false);
			if (cannot_hold) {
				r.info("the first steps of the revised specification "
					"cannot hold with the values already played; the "
					"alternative is skipped", {{label::value,
						hidden_free_message<node>(looks_back)}});
				refuted.insert(looks_back);
				continue;
			}
			if (unknown) write_out(true);
		}
		// a copy: a candidate may be inserted after this one
		const candidate cand = candidates[ci];
		tref given = cand.fm;
		if (auto it = asks_less.find(given); it != asks_less.end()
			&& refuted.contains(it->second))
		{
			r.info("the revised specification is refuted without what "
				"reads an input the run did not read; the alternative is "
				"skipped", {{label::value,
					hidden_free_message<node>(given)}});
			refuted.insert(given);
			continue;
		}
		// The revision operator as one formula, refuted: a
		// weaker candidate is no revision of the running part, and the
		// run says so. Only when no operator is left to try: none after
		// this candidate, and no later update clause to revise by, whose
		// operator may still be won.
		if (!operator_refuted_noted && !cand.operator_fm
			&& next_clause >= later_clauses.size()
			&& std::none_of(candidates.begin()
				+ static_cast<std::ptrdiff_t>(ci), candidates.end(),
				[](const candidate& c) { return c.operator_fm; })
			&& std::any_of(candidates.begin(), candidates.begin()
				+ static_cast<std::ptrdiff_t>(ci), [&](const candidate& c) {
					return c.operator_fm && refuted.contains(c.fm); }))
		{
			r.warning("the revision of the running specification by the "
				"update, update && ((ex [outputs] update && running) -> "
				"running) at every step, is unrealizable; a weaker "
				"candidate is tried",
				{{label::value, hidden_free_message<node>(given)}});
			operator_refuted_noted = true;
		}
		const tref keeps_goals = cand.keeps_goals;
		const bool last_resort = cand.last_resort;
		LOG_DEBUG << "Revised spec candidate for the data game: "
			<< LOG_FM(given);
		if ((last_resort || update_alone.contains(given)) && undecided) {
			r.info("an alternative of the revision is undecided, not "
				"refuted; the update alone is skipped",
				{{label::value, hidden_free_message<node>(given)}});
			continue;
		}
		if (keeps_goals && !refuted.contains(keeps_goals)) {
			r.info("the running goals are kept: the data game does not "
				"show that the revision keeping them is unrealizable; "
				"the alternative without them is skipped",
				{{label::value, hidden_free_message<node>(given)}});
			continue;
		}
		// The revision keeping every running goal is refuted. A goal the
		// update does not rule out need not give way with the one it
		// rules out: each running goal is added back, in the order of
		// the alternative, when the alternative with it and the goals
		// kept before it is won as this loop decides a candidate
		// (goal_game_won): from the revision step, and from the values
		// already played, so a goal those values rule out is given up
		// here, and the candidate of the goals kept is won from them as
		// well. Adding a goal only asks more of the system, so a goal
		// refused here is refused with any more goals too. With every
		// other goal kept, the last one would make the refuted revision
		// again. The candidate without any running goal follows, and is
		// tried when this one is refuted.
		if (cand.running.size() > 1) {
			trefs kept_goals;
			for (tref goal : cand.running) {
				if (kept_goals.size() + 1 == cand.running.size()) break;
				trefs parts = cand.base;
				parts.insert(parts.end(), kept_goals.begin(),
					kept_goals.end());
				parts.push_back(goal);
				if (goal_game_won(with_kept(build_wff_and<node>(parts))))
					kept_goals.push_back(goal);
				else LOG_DEBUG << "Running goal given up, the game of the "
					"revision keeping it is not won: " << LOG_FM(goal);
			}
			if (!kept_goals.empty()) {
				trefs parts = cand.base;
				parts.insert(parts.end(), kept_goals.begin(),
					kept_goals.end());
				tref with_goals = with_kept(build_wff_and<node>(parts));
				if (!refuted.contains(with_goals)) {
					candidates.insert(candidates.begin()
						+ static_cast<std::ptrdiff_t>(ci + 1),
						candidate{ given, with_goals, false, {}, {} });
					r.info("the revision keeping every running goal is "
						"refuted; the running goals whose game is still "
						"won from the values already played are kept",
						{{label::value, truncate_for_message(
							hidden_free_text<node>(with_goals))}});
					given = with_goals;
				}
			}
		}
		// The revision can write a fixed step already played into a
		// candidate: a rule that gives way at a step the update names is
		// asked there where the values played let it hold
		// (pwr_free_where_named), as `i2[1] = 1` for `o1[t] = i2[t-1]` at
		// step 2. It is read at its value, as in the running specification.
		tref alt = played(given);
		// alt with the values of the constants it brings put in, those of
		// the hidden choices (is_hidden_choice_constant_name) left as
		// constants: set when it brings one (this_as_written)
		tref alt_written = nullptr;
		// These alternatives have a fixed preference order. A later
		// occurrence of the update alone can be removed by deduplication,
		// so checking the last-resort marker alone is insufficient.
		const size_t first_report = failures.size();
		auto fail_candidate = [&](const char* why) -> result<update_plan> {
			code failed = code::solver_error;
			for (size_t i = 0; i < failures.size(); ++i) {
				auto& [candidate, rep] = failures[i];
				if (i < first_report) {
					append_rejected_candidate(r, "the update candidate "
						"was not accepted", hidden_free_text<node>(candidate),
						std::move(rep));
					continue;
				}
				demote_errors_with_code(rep, code::unsat);
				failed = last_error_code(rep).value_or(failed);
				r.append(std::move(rep));
			}
			return r.with_error(failed, std::string("the updated specification "
				"could not be decided because ") + why,
				{{label::value, hidden_free_message<node>(given)}});
		};
		// Whether a candidate that is not decided, for the reason @p why, is
		// passed over: the whole of a choice, asked before the revision
		// by its clauses, which would end the update without it as well.
		auto passed_over = [&](const char* why) {
			// the form with its first steps written out is next
			if (cand.whole_choice && !written_next.contains(given))
				r.info(std::string("the running "
				"specification with the whole update is not decided, ")
				+ why + "; the revision by the parts of the update follows",
				{{label::value, hidden_free_message<node>(given)}});
			return cand.whole_choice;
		};
		tref rebased = rebase(alt);
		if (!rebased) {
			// an input no step read as nothing depended on it
			if (tref known = for_every_unread_input<node>(alt,
				(int_t)time_point, oldest_kept_step()); known != alt)
			{
				alt = known;
				rebased = rebase(alt);
			}
		}
		if (!rebased) {
			// a step the run no longer keeps (revision_history_steps)
			// is named, as read_history names it
			if (rebase_unread && !dropped_named) {
				const int_t at = get_io_time_point<node>(rebase_unread);
				const int_t oldest = oldest_kept_step();
				if (at < oldest && !played_value(rebase_unread)) {
					dropped_named = true;
					r.warning("the revision reads step "
						+ std::to_string(at) + ", before step "
						+ std::to_string(oldest) + ", the oldest the run "
						"keeps (stream " + get_var_name<node>(rebase_unread)
						+ ", revision-history-steps "
						+ std::to_string(revision_history_steps) + ")",
						{{label::value,
							hidden_free_message<node>(alt)}});
				}
			}
			const char* const why = "the revised specification reads a "
				"fixed step already played";
			if (passed_over(why)) continue;
			return fail_candidate(why);
		}
		// The game plays the formula its decision decided: from this
		// step, as a specification from step 0, with the past operators
		// over future operands an identity removes rewritten away. A
		// lookback reads the values the run played before this step, and
		// no past operator reads a step before it, so the identities that
		// hold at step 0 hold here whatever the clause looks back to.
		if (ltl_past_over_future_rewrite)
			rebased = rewrite_past_over_future<node>(rebased, true);
		const char* const lost_with_chosen = "the game of the revision is lost "
			"with the values chosen for the uninterpreted constants it "
			"brings, and other values were not tried";
		auto is_choice_bit = [](tref c) {
			tref u = tau::get(c).find_top(is_uconst<node>);
			if (!u) return false;
			const auto name = tau::get(u).get_string();
			return is_hidden_choice_constant_name(name)
				&& !is_hidden_prediction_constant_name(name);
		};
		// A constant the candidate brings is one value for the rest of
		// the run, chosen once, now, as make_interpreter chooses those of
		// a run: from the values the game of the candidate, played from
		// this step, is won for (ltl_constants_condition), and the game
		// is then played with the values in it. The run keeps them
		// (plan.constants), so a later revision reads them at their
		// values. A game lost for every value refutes the candidate.
		std::vector<std::pair<htref, htref>> brought;
		if (const trefs fresh = constants_of<node>(rebased); !fresh.empty())
		{
			auto cond_r = ltl_constants_condition<node>(rebased);
			tref cond = cond_r.has_value() ? cond_r.value() : nullptr;
			if (cond && tau::get(cond).equals_F()) {
				failures.emplace_back(alt, std::move(cond_r).report());
				refuted.insert(given);
				r.info("no values of the uninterpreted constants the "
					"revision brings win its game from the revision step; "
					"the alternative is skipped",
					{{label::value, hidden_free_message<node>(alt)}});
				continue;
			}
			if (!cond) {
				failures.emplace_back(alt, std::move(cond_r).report());
				const char* const why = "neither the data game nor the "
					"strategy of the abstraction gives the values of the "
					"uninterpreted constants the revision brings";
				if (passed_over(why)) continue;
				return fail_candidate(why);
			}
			{
				report rep = std::move(cond_r).report();
				rep.demote_errors_to_warnings();
				r.append(std::move(rep));
			}
			auto left = choices_left.find(given);
			if (left != choices_left.end())
				cond = tau::build_wff_and(cond, left->second);
			auto values_r = choose_constant_values<node>(cond, fresh);
			// a constant that is no bit has values not tried
			if (left != choices_left.end() && !values_r.has_value()
				&& !std::ranges::all_of(fresh, is_choice_bit))
			{
				failures.emplace_back(alt, std::move(values_r).report());
				if (passed_over(lost_with_chosen)) continue;
				return fail_candidate(lost_with_chosen);
			}
			if (!values_r.has_value()) {
				// no values meet the condition: a refutation; any other
				// failure leaves the candidate undecided
				const bool none = last_error_code(values_r.report())
					== std::optional<code>(code::unsat);
				failures.emplace_back(alt, std::move(values_r).report());
				if (!none) {
					const char* const why = "the values of the "
						"uninterpreted constants the revision brings "
						"could not be chosen";
					if (passed_over(why)) continue;
					return fail_candidate(why);
				}
				refuted.insert(given);
				r.info("no values of the uninterpreted constants the "
					"revision brings meet the condition its game is won "
					"for; the alternative is skipped",
					{{label::value, hidden_free_message<node>(alt)}});
				continue;
			}
			brought = values_r.value();
			r.append(std::move(values_r).report());
			subtree_map<node, tref> values, visible_values;
			for (const auto& [c, v] : brought) {
				values.emplace(c->get(), v->get());
				tref u = tau::get(c->get()).find_top(is_uconst<node>);
				if (!u || !is_hidden_choice_constant_name(
					tau::get(u).get_string()))
						visible_values.emplace(c->get(), v->get());
			}
			rebased = rewriter::replace<node>(rebased, values);
			// the hidden choices are the program's, not the
			// specification's: `this` reads them as constants again
			if (visible_values.size() != values.size())
				alt_written = rewriter::replace<node>(alt,
					visible_values);
			alt = rewriter::replace<node>(alt, values);
			if (!constants_of<node>(rebased).empty())
				return r.with_assert_check_error(code::internal_error,
					"an uninterpreted constant the revision brings got "
					"no value");
			LOG_DEBUG << "The revised specification the game plays, with "
				"the values of the constants it brings: "
				<< LOG_FM(rebased);
		}
		// The values the candidate is played with, the ones the run had
		// chosen first: the constants of the run once it is applied.
		auto run_constants = [&] {
			std::vector<std::pair<htref, htref>> all = constants_;
			all.insert(all.end(), brought.begin(), brought.end());
			return all;
		};
		// The values brought were chosen from the game played from this
		// step, not from the values already played: a game lost with
		// them, there or for its values, refutes them only. The candidate
		// is then asked again with another choice of the bits it brings,
		// next, as it gives up no more of the running specification than
		// those after it. Other constants are not searched for.
		auto ask_with_another_choice = [&] {
			tref other = nullptr;
			for (const auto& [c, v] : brought) {
				if (!is_choice_bit(c->get())) continue;
				tref zero = tau::build_bf_eq_0(v->get());
				if (!tau::get(zero).equals_T()
					&& !tau::get(zero).equals_F()) return false;
				tref lit = tau::get(zero).equals_T()
					? tau::build_bf_neq_0(c->get())
					: tau::build_bf_eq_0(c->get());
				other = other ? tau::build_wff_or(other, lit) : lit;
			}
			if (!other) return false;
			auto [it, fresh] = choices_left.emplace(given, other);
			if (!fresh) it->second = tau::build_wff_and(it->second, other);
			candidate again = cand;
			again.fm = given;
			again.base.clear();
			again.running.clear();
			candidates.insert(candidates.begin()
				+ static_cast<std::ptrdiff_t>(ci + 1), std::move(again));
			return true;
		};
		std::shared_ptr<data_game_strategy<node>> next;
		bool unrealizable = false;
		auto full = [&] {
			return ltl_to_safety_formula_full<node>(rebased, &next, true,
				&unrealizable);
		}();
		const char* reason = "the data game found no strategy and did "
			"not refute the revision";
		if (full.has_value() && !next && !unrealizable) {
			auto [safety_fm, sol, aux] = std::move(full.value());
			// A strategy with state starts in its initial state at the
			// revision step (safety_plan). Its state bits are streams of
			// their own: a candidate that names a state stream of a
			// strategy the run played before would share them. The
			// anchors of past operators are seeded at step 0 only.
			const bool stateful = sol && sol->aut.num_states > 1;
			const bool names_state = stateful
				&& ::idni::tau_lang::mentions_ltl_state_var<node>(rebased);
			const bool from_step_zero = !aux.empty() || names_state;
			if (safety_fm && !aux.empty())
				reason = "the available strategy anchors past operators "
					"at step 0, and a revision does not replay step 0";
			else if (safety_fm && names_state)
				reason = "the revised specification names the state "
					"streams of a strategy, which the strategy with "
					"state found for it would also use";
			else if (safety_fm && comp)
				reason = "a compositional run requires a data game strategy";
			// a compositional run plays data-game strategies only
			if (safety_fm && !from_step_zero && !comp) {
				report full_rep = std::move(full).report();
				auto plan = safety_plan(alt, safety_fm, std::move(sol));
				if (unopened) return refuse_unopened(std::move(*unopened));
				if (plan) {
					if (!brought.empty()) plan->constants = run_constants();
					if (alt_written) {
						plan->played_choices = tree<node>::geth(alt);
						plan->written_choices =
							tree<node>::geth(alt_written);
					}
					plan->prepared_update =
						tree<node>::geth(shifted_update);
					LOG_DEBUG << "The data game does not decide the "
						"candidate, it runs as the safety formula "
						<< LOG_FM(safety_fm);
					fold_failures();
					r.append(std::move(full_rep));
					r.info("the data game does not decide the "
						"revised specification; it runs as a "
						"safety formula",
						{{label::value, truncate_for_message(
							hidden_free_text<node>(alt))}});
					return r.with_assert_check_value(
						std::move(*plan));
				}
				// Failing to start one synthesized witness does not
				// refute the candidate it was synthesized for. A
				// strategy too large to execute says so, with its size.
				const std::string too_large = failures.empty()
					? std::string{}
					: encoding_too_large_message(failures.back().second);
				failures.emplace_back(alt, std::move(full_rep));
				const std::string why = !too_large.empty() ? too_large
					: "the safety formula cannot run from the revision step";
				if (passed_over(why.c_str())) continue;
				return fail_candidate(why.c_str());
			}
		}
		// A game lost from the revision step is decided again from the
		// values already played, when the run has every value the game
		// without the warm-up of its lookbacks reads: a run of the data
		// game is revised from the values already played (pointwise
		// revision, "Over time"). The warm-up asks no clause at a step
		// whose lookback reaches before the revision, so a pending goal
		// that reads a played step has no witness there, and the game
		// with it can be lost while the played values give the goal one.
		// The game won from those values plays the candidate. Not when it
		// can read a step before step 0 for a running goal
		// (goal_reads_before_step_zero): the candidate is decided as
		// before, from the revision step.
		bool from_played = false;
		if (time_point > 0 && unrealizable && !next
			&& brought.empty())
		{
			std::shared_ptr<data_game_strategy<node>> continuous;
			bool lost = false;
			auto again = [&] {
				struct restore_t {
					bool warm_up, propositional;
					~restore_t() {
						ltl_skeleton_without_warm_up = warm_up;
						ltl_propositional_synthesis = propositional;
					}
				} restore{ ltl_skeleton_without_warm_up,
					ltl_propositional_synthesis };
				ltl_skeleton_without_warm_up = true;
				return ltl_to_safety_formula_full<node>(rebased,
					&continuous, true, &lost);
			}();
			if (again.has_value() && continuous
				&& !goal_reads_before_step_zero(*continuous, rebased))
				if (auto from = prior_of(*continuous, rebased); from) {
					TAU_TRY(from_played, continuous->start_from(*from));
				}
			if (from_played) {
				append_rejected_candidate(r, "the game of the revised "
					"specification with the warm-up of its lookbacks is "
					"lost from the revision step; it is won from the "
					"values already played", hidden_free_text<node>(alt),
					std::move(full).report());
				r.merge(std::move(again));
				next = std::move(continuous);
			}
		}
		if (!from_played && (!full.has_value() || !next)) {
			// a strategy whose encoding is too large to execute
			// (encode_mealy_as_safety) says so, with its size
			const std::string too_large = full.has_value()
				? std::string{} : encoding_too_large_message(full.report());
			failures.emplace_back(alt, std::move(full).report());
			if (unrealizable && !brought.empty()) {
				if (ask_with_another_choice()) continue;
				if (passed_over(lost_with_chosen)) continue;
				return fail_candidate(lost_with_chosen);
			}
			if (!unrealizable) {
				const std::string why = too_large.empty()
					? std::string(reason) : too_large;
				if (passed_over(why.c_str())) continue;
				return fail_candidate(why.c_str());
			}
			if (unrealizable) refuted.insert(given);
			else undecided = true;
			r.info(unrealizable
				? "the revised specification is unrealizable from "
					"the revision step; the alternative is skipped"
				: "the data game does not decide the revised "
					"specification; the alternative is skipped",
				{{label::value, hidden_free_message<node>(alt)}});
			continue;
		}
		if (!from_played) r.merge(std::move(full));
		if (auto it = not_asked.find(given); it != not_asked.end())
			r.info("a statement of the revised specification reads a step "
				"the run has no value of; it asks nothing at that step",
				{{label::value, truncate_for_message(hidden_free_text<node>(
					build_wff_and<node>(it->second)))}});
		// The revised specification holds from the revision step on, and
		// the game starts from the values already played: a candidate
		// whose game is lost from them is refuted, never played from
		// values of its own instead. Only when the run has no value of a
		// step the game reads does the revised specification restart.
		// A game won from those values above has started from them.
		if (time_point > 0 && !from_played) {
			// A step the game reads before the revision and the run has no
			// value of (one before step 0, or one older than the steps it
			// keeps): the revised specification restarts, as it does in a
			// safety run. The game with the warm-up of its lookbacks asks
			// no clause at a step whose lookback reaches before the
			// revision, and starts from values of its own.
			auto prior = prior_of(*next, rebased);
			if (!prior)
				r.info("the revised specification reads a step the run "
					"has no value of; it restarts, its game starting from "
					"values of its own",
					{{label::value, truncate_for_message(
						hidden_free_text<node>(alt))}});
			else {
				// The clauses read those values at the revision step and
				// hold there, so the game of a skeleton without the
				// warm-up of the lookbacks decides the alternative from
				// them: one it loses gives way to the next candidate.
				// When it leaves the alternative undecided, the game with
				// the warm-up, which asks less of the system, starts from
				// the same values: one it loses there is refuted too.
				std::shared_ptr<data_game_strategy<node>> continuous;
				bool lost = false;
				auto again = [&] {
					struct restore_t {
						bool warm_up, propositional;
						~restore_t() {
							ltl_skeleton_without_warm_up = warm_up;
							ltl_propositional_synthesis = propositional;
						}
					} restore{ ltl_skeleton_without_warm_up,
						ltl_propositional_synthesis };
					ltl_skeleton_without_warm_up = true;
					return ltl_to_safety_formula_full<node>(rebased,
						&continuous, true, &lost);
				}();
				// The builder suppresses a loss when a tester must
				// predict inputs. The same restriction applies to
				// a loss from this particular history.
				auto predictive_loss = [&]() {
					return past_testers_predict_inputs<node>(rebased);
				};
				bool started = false;
				if (again.has_value() && continuous)
					if (auto from = prior_of(*continuous, rebased); from) {
						TAU_TRY(started, continuous->start_from(*from));
						lost = !started && !predictive_loss();
					}
				if (started) {
					r.merge(std::move(again));
					next = std::move(continuous);
				} else if (lost) {
					failures.emplace_back(alt, std::move(again).report());
					if (!brought.empty()) {
						if (ask_with_another_choice()) continue;
						if (passed_over(lost_with_chosen)) continue;
						return fail_candidate(lost_with_chosen);
					}
					refuted.insert(given);
					r.info("the revised specification is not realizable "
						"from the values already played; the alternative "
						"is skipped",
						{{label::value, truncate_for_message(
							hidden_free_text<node>(alt))}});
					continue;
				} else if (written_next.contains(given)
					&& once_more.insert(given).second)
				{
					// The form with the first steps written out asks
					// them in both games. It is next; this one, whose
					// other game asks nothing at them, comes after it.
					candidate again_later = cand;
					again_later.base.clear();
					again_later.running.clear();
					candidates.insert(candidates.begin()
						+ static_cast<std::ptrdiff_t>(std::min(ci + 2,
							candidates.size())), std::move(again_later));
					continue;
				} else {
					// A strategy of that game too large to execute
					// (encode_mealy_as_safety) is refused with its size
					// and lands here too: a rejected candidate, whose
					// errors become warnings, and the strategy in hand
					// plays.
					append_rejected_candidate(r, "the game of the revised "
						"specification without the warm-up of its "
						"lookbacks does not decide it",
						hidden_free_text<node>(alt),
						std::move(again).report());
					TAU_TRY(started, next->start_from(*prior));
					if (!started) {
						if (predictive_loss()) {
							const char* const why = "a tester would have to "
								"predict future inputs";
							if (passed_over(why)) continue;
							return fail_candidate(why);
						}
						if (!brought.empty()) {
							if (ask_with_another_choice()) continue;
							if (passed_over(lost_with_chosen)) continue;
							return fail_candidate(lost_with_chosen);
						}
						refuted.insert(given);
						r.info("the data game of the revised "
							"specification is not won from the values "
							"already played; the alternative is skipped",
							{{label::value, truncate_for_message(
								hidden_free_text<node>(alt))}});
						continue;
					}
					if (!started)
						r.info("the data game of the revised "
							"specification is not won from the "
							"values already played; it starts "
							"from values of its own",
							{{label::value, truncate_for_message(
								hidden_free_text<node>(alt))}});
				}
			}
		}
		// A stream that cannot be opened fails the update (refuse_unopened).
		tref revised = whole(alt);
		// the streams the update names as written, as above
		trefs fms{ revised };
		if (tref written = input_as_written(update))
			fms.push_back(written);
		auto opened = open_candidate_streams(fms);
		if (!opened.has_value())
			return refuse_unopened(std::move(opened).report());
		r.append(std::move(opened).report());
		LOG_DEBUG << "Data game won, its strategy plays the revised spec: "
			<< LOG_FM(revised);
		fold_failures();
		std::optional<ltl_aba_solution<node>> view;
		if (next->view && !comp) view = *next->view;
		auto provider = std::make_shared<data_game_step_provider<node>>(
			std::move(next), alt, (int_t)time_point);
		union_find_with_sets<decltype(stream_comp), node> uf(stream_comp);
		update_plan plan = make_update_plan(std::vector<htrefs>{},
			std::vector<std::pair<htrefs, htref>>{}, std::move(uf),
			std::move(opened.value()),
			// the candidate prints as given
			TAU_TO_STR(whole(given)));
		if (!brought.empty()) plan.constants = run_constants();
		if (alt_written) {
			plan.played_choices = tree<node>::geth(alt);
			plan.written_choices = tree<node>::geth(alt_written);
		}
		plan.prepared_update = tree<node>::geth(shifted_update);
		if (const bool alone = last_resort || update_alone.contains(given);
			revised_clause && !nothing_to_revise
			&& (alone || cand.operator_fm))
				plan.revised.push_back({
					htrefs{ tree<node>::geth(revised_part) },
					tree<node>::geth(revised_clause), alone });
		if (comp) {
			auto parts = kept_parts;
			parts.push_back(std::move(provider));
			plan.provider = std::make_shared<
				composite_step_provider<node>>(std::move(parts));
		} else plan.provider = std::move(provider);
		plan.solution = std::move(view);
		return r.with_assert_check_value(std::move(plan));
	}
	fold_failures();
	if (undecided) {
		r.warning("the updated specification could not be decided; "
			"no update was performed");
		last_update.reason = update_refusal::failed;
	} else r.warning("the updated specification is unsat; no update was "
		"performed");
	return r;
}

/** @internal @copydoc interpreter::keep_written_rules @endinternal */
template <NodeType node>
void interpreter<node>::keep_written_rules(tref applied) {
	rules_written_.clear();
	trefs statements;
	::idni::tau_lang::gather_top_conjuncts<node>(applied, statements);
	for (tref s : statements) {
		const auto& t = tau::get(s);
		tref body = t.child_is(tau::wff_always) ? tau::trim2(s) : s;
		// a goal, or a statement that nests a temporal operator, is no
		// rule of a step
		if (t.equals_T() || tau::get(body).find_top(
			is_temporal_quantifier<node>)) continue;
		rules_written_.push_back({ tau::geth(body) });
	}
}

/** @internal @copydoc interpreter::written_rules_fm @endinternal */
template <NodeType node>
tref interpreter<node>::written_rules_fm() const {
	trefs bodies;
	for (const written_rule& rule : rules_written_) {
		tref body = rule.body->get();
		if (!rule.replaced.empty()) {
			// at the steps to come: those before are played
			const std::set<int_t> stretches = constraint_stretches<node>(
				trefs{ body }, time_point);
			tref tv = tau::get(tau::ctnvar, relative_time_var<node>(body));
			trefs kept;
			for (auto it = stretches.begin(); it != stretches.end(); ++it) {
				trefs own;
				for (tref c : get_cnf_wff_clauses<node>(
					body_in_stretch<node>(body, *it, time_point)))
						if (std::ranges::none_of(pwr_step_outputs<node>(c),
							[&](tref o) { return rule.replaced.contains(
								get_var_name<node>(o)); })) own.push_back(c);
				const auto next = std::next(it);
				kept.push_back(stretches.size() == 1
					? build_wff_and<node>(own) : build_wff_or<node>(
						build_wff_neg<node>(steps_condition<node>(tv, *it,
							next == stretches.end() ? nullptr : &*next)),
						build_wff_and<node>(own)));
			}
			body = build_wff_and<node>(kept);
		}
		bodies.push_back(body);
	}
	if (bodies.empty()) return nullptr;
	return rewriter::replace<node>(read_chosen_constants<node>(
		build_wff_and<node>(bodies), constants_), memory);
}

/** @internal @copydoc interpreter::revise_written_rules @endinternal */
template <NodeType node>
void interpreter<node>::revise_written_rules(const update_plan& plan) {
	// a plan of the data game does not say what it did to which part
	if (!plan.by_parts) { rules_written_.clear(); return; }
	auto names_of = [](tref fm, std::set<std::string>& names) {
		for (tref o : pwr_step_outputs<node>(fm))
			names.insert(get_var_name<node>(o)); };
	std::set<std::string> running, changed;
	if (tref fm = current_spec_fm()) names_of(fm, running);
	for (const auto& part : plan.revised) {
		for (const htref& alt : part.before) names_of(alt->get(), changed);
		names_of(part.by->get(), changed);
	}
	std::vector<written_rule> added;
	for (const auto& [alts, _] : plan.spec) {
		std::set<std::string> names;
		for (const htref& alt : alts) names_of(alt->get(), names);
		if (std::ranges::all_of(names, [&](const std::string& n) {
			return running.contains(n) && !changed.contains(n); }))
				continue;
		for (written_rule& rule : rules_written_)
			rule.replaced.insert(names.begin(), names.end());
		// A part revised rule by rule is made of rules as written. Any
		// other one is in its normal form, which defines a single output
		// by nothing else.
		const bool ruled = std::ranges::any_of(plan.revised,
			[&](const auto& part) {
				std::set<std::string> of_part;
				names_of(part.by->get(), of_part);
				return part.by_rule && std::ranges::any_of(of_part,
					[&](const std::string& n) {
						return names.contains(n); }); });
		if (alts.size() != 1 || (!ruled && names.size() > 1)) continue;
		if (tref aw = pwr_always_part<node>(alts[0]->get()))
			added.push_back({ tree<node>::geth(tau::trim2(aw)) });
	}
	for (written_rule& rule : added)
		rules_written_.push_back(std::move(rule));
}

/** @internal @copydoc interpreter::update_cost_text @endinternal */
template <NodeType node>
std::string interpreter<node>::update_cost_text(const update_plan& plan) const
{
	using tau = tree<node>;
	// a condition longer than this is not read at a glance
	static constexpr size_t longest_condition = 240;
	auto shown_name = [](const std::string& n) {
		return !is_reserved_stream_name(n) && !is_program_set_stream(n); };
	auto shown_names = [&](std::set<std::string> names) {
		std::erase_if(names, [&](const std::string& n) {
			return !shown_name(n); });
		return names;
	};
	auto body_of = [](tref clause) {
		tref aw = pwr_always_part<node>(clause);
		return aw ? tau::trim2(aw) : nullptr;
	};
	std::string text;
	std::set<std::string> given_way;
	auto condition = [](tref where) {
		std::string shown;
		if (where && !tau::get(where).equals_T()
			&& !reads_hidden<node>(where))
				shown = without_types(TAU_TO_STR(where));
		return shown.size() > longest_condition ? std::string() : shown;
	};
	for (const auto& part : plan.revised) {
		if (part.by_rule) {
			for (rules_given_way g : *part.by_rule) {
				g.rules = shown_names(std::move(g.rules));
				if (g.rules.empty()) continue;
				text += (text.empty() ? "" : "\n") + rule_replaced_text(g,
					condition(g.where), g.where
						&& tau::get(g.where).equals_T());
				given_way.insert(g.rules.begin(), g.rules.end());
			}
			continue;
		}
		trefs bodies;
		for (const htref& alt : part.before) {
			tref body = body_of(alt->get());
			bodies.push_back(body ? body : tau::_T());
		}
		tref by = body_of(part.by->get());
		if (!by) continue;
		rules_given_way g;
		if (part.replaced) {
			g.where = tau::_T();
			for (tref b : bodies) for (tref o : pwr_step_outputs<node>(b))
				g.rules.insert(get_var_name<node>(o));
			g.free = g.rules;
			for (tref o : pwr_step_outputs<node>(by))
				g.free.erase(get_var_name<node>(o));
		} else {
			// the update stands whatever becomes of its report
			auto found = rules_given_way_to<node>(bodies, by, time_point);
			if (!found.has_value()) continue;
			g = std::move(found.value());
			if (!g.where && !part.can_give_way) continue;
			if (part.keeps_the_rest) g.free.clear();
		}
		// Where the rules define their outputs one after the other, the
		// steps at which the part gives way are those at which one of its
		// rules would: the same condition, in the terms of the rules as
		// written, where that of the whole part can be too long to read.
		std::string where = condition(g.where);
		if (g.where && !tau::get(g.where).equals_T() && bodies.size() == 1)
			if (auto ruled = revise_rule_by_rule<node>(bodies[0], by,
				time_point, written_rules_fm()); ruled.has_value()
				&& ruled.value().body && !ruled.value().whole_first
				&& !ruled.value().given.empty())
			{
				tref any = tau::_F();
				for (const rules_given_way& x : ruled.value().given)
					any = build_wff_or<node>(any, x.where);
				const std::string shorter = condition(any);
				if (!shorter.empty() && (where.empty()
					|| shorter.size() < where.size())) where = shorter;
			}
		g.rules = shown_names(std::move(g.rules));
		g.free = shown_names(std::move(g.free));
		const std::string line = given_way_text(g, where,
			g.where && tau::get(g.where).equals_T());
		if (line.empty()) continue;
		text += (text.empty() ? "" : "\n") + line;
		given_way.insert(g.rules.begin(), g.rules.end());
	}
	if (text.empty()) return text;
	std::set<std::string> kept;
	if (tref running = current_spec_fm())
		for (tref o : pwr_step_outputs<node>(running))
			if (const std::string& n = get_var_name<node>(o);
				!given_way.contains(n)) kept.insert(n);
	kept = shown_names(std::move(kept));
	if (!kept.empty()) text += std::string("\nThe rule")
		+ (kept.size() == 1 ? "" : "s") + " of " + list_of_names(kept)
		+ (kept.size() == 1 ? " holds" : " hold") + " at every step.";
	return text;
}

/** @internal @copydoc interpreter::update @endinternal */
template <NodeType node>
result<bool> interpreter<node>::update(tref update) {
	bool_carrier_scope<node> carrier(bool_carrier_);
	// as in step(): the update is read at the run's values (plan_update)
	run_values_scope run_values;
	run_update_scope run_update_reading;
	LOG_TRACE << "update/update: " << LOG_FM(update);
	result<bool> r;
	whole_or_nothing applied(*this);
	last_update = update_result::refused(spec_revision_);
	// The hidden streams of the value of u compiled for this update
	// (update_specification) stay only if it is committed; those of a
	// compilation of another value are dropped now.
	const bool compiled_update = pending_update_
		&& pending_update_->get() == update;
	if (!compiled_update) drop_pending_hidden_streams();
	struct pending_scope {
		interpreter& i;
		bool committed = false;
		~pending_scope() {
			if (!committed) i.drop_pending_hidden_streams();
		}
	} pending{ *this };
	run_session_scope<node> session(ctx);
	// read before the plan changes the specification the update came from
	trefs update_texts = input_texts_of(update);
	auto plan = r.merge_take(plan_update(update));
	if (!plan) {
		// plan_update's report already carries the reason: an error (a
		// broken invariant, a stream the run types otherwise) leaves r
		// valueless; an ordinary rejection (warnings only) reports the
		// verdict false.
		note_refusal(r.report());
		if (!r.report().has_error()) {
			r = false;
			applied.keep();
		}
		return r;
	}
	// A compiled update shows, and is fed back as `this`, as written
	// (this_as_written): its term stands for the clauses that read its
	// hidden streams, which only decide realizability and are never shown.
	const bool term_added = compiled_update && pending_term_;
	// its literals' fixed steps and time constraints count from the step
	// it takes effect at (a prefix is never reused: a stale entry of an
	// update not committed is harmless)
	if (term_added) {
		written_terms_.emplace_back(pending_prefix_, pending_term_);
		written_term_steps_[pending_prefix_] = (int_t)time_point;
	}
	tref planned = plan->spec.empty()
		? provider_spec_fm<node>(plan->provider)
		: spec_partition_fm(plan->spec);
	// The planned specification with the hidden choices of this revision
	// as constants again (update_plan::written_choices), as `this` reads
	// it (this_as_written).
	tref written = planned;
	std::string choices_unreadable;
	if (planned && plan->played_choices && plan->written_choices) {
		subtree_map<node, tref> back;
		back.emplace(plan->played_choices->get(),
			plan->written_choices->get());
		written = rewriter::replace<node>(planned, back);
		if (written == planned) choices_unreadable = "the hidden choice "
			"the revision made is not found in the specification it "
			"plays, so the union over its values cannot be written";
	}
	// Whether each term of written_terms_ still stands for the clauses
	// that read its hidden streams (this_as_written): every such clause
	// of the planned specification must be one of the running
	// specification (as written, or with the values it played) or one of
	// the update as the revision read it, so kept whole by the revision.
	// The hidden choice constants stay constants in both forms
	// (with_played_values): the running specification as written holds
	// those of the last revision as constants (with_choices_written), and
	// the one the run plays holds their values (bound below).
	// One that is a running clause only with the first value of the path a
	// complement predicts put in is bound: the value of those clauses is
	// then that of the complement of `(x[0] = v) -> A`, not the term. Any
	// other combined a term's clauses with other clauses inside one
	// statement (the revision operator), whose
	// programs, the hidden outputs projected away, no written term gives.
	// The reasons name nothing hidden.
	std::map<std::string, std::string> unwritable;
	const tref old_raw = current_spec_fm();
	if (planned) {
		std::set<tref> whole, bound;
		auto add = [&](std::set<tref>& to, tref fm) {
			if (!fm) return;
			auto h = hidden_cut_clauses<node>(fm);
			to.insert(h.begin(), h.end());
			h = hidden_cut_clauses<node>(with_played_values(fm));
			to.insert(h.begin(), h.end());
		};
		add(whole, with_choices_written(old_raw));
		if (plan->prepared_update) add(whole, plan->prepared_update->get());
		add(bound, old_raw);
		for (tref h : hidden_cut_clauses<node>(written)) {
			if (whole.contains(h)) continue;
			const std::string why = bound.contains(h)
				? "a revision after the update fixed the first value of "
					"the input path its complement predicts, as the run "
					"chose it"
				: "a revision combined the statements of a union or "
					"complement value with other statements into one";
			for (const auto& prefix : hidden_prefixes<node>(h))
				unwritable.emplace(prefix, why);
		}
	}
	// this_as_written shows each term whole, its clauses that read
	// nothing hidden too: each of those must still be a clause of the
	// planned specification (as written, or with the values the run
	// played, or met by them), or the term shows a statement a revision
	// changed (an update of a stream the term constrains) beside the new
	// one. They are recorded when the term is first played
	// (written_term_clauses_), in the form the planned specification
	// holds them (the run's own: those of the specification it started
	// with), and looked for at every later revision while the
	// specification reads the term's hidden streams.
	std::vector<htref> term_clauses;
	const std::set<std::string> read_prefixes = hidden_prefixes<node>(written);
	if (planned && (term_added || !read_prefixes.empty())) {
		std::set<tref> now;
		for (tref fm : { written, with_played_values(written) })
			for (tref c : visible_cut_clauses<node>(fm)) now.insert(c);
		auto kept = [&](tref c) {
			if (now.contains(c)) return true;
			tref p = with_played_values(c);
			return now.contains(p) || tau::get(p).equals_T();
		};
		if (spec_revision_ == 0 && !written_term_clauses_.contains("w_ps")
			&& std::ranges::any_of(written_terms_, [](const auto& w) {
				return w.first == "w_ps"; }))
		{
			std::vector<htref> own;
			for (tref c : visible_cut_clauses<node>(old_raw))
				own.push_back(tree<node>::geth(c));
			written_term_clauses_.emplace("w_ps", std::move(own));
		}
		if (term_added && plan->prepared_update) {
			// the update's clauses with the values of the constants the
			// revision brought put in, as the candidate holds them
			assignment<node> brought_values;
			for (const auto& [c, v] : plan->constants) {
				tref u = tau::get(c->get()).find_top(is_uconst<node>);
				if (u && is_hidden_choice_constant_name(
					tau::get(u).get_string())) continue;
				brought_values.emplace(c->get(), v->get());
			}
			for (tref c : visible_cut_clauses<node>(
				plan->prepared_update->get()))
			{
				tref as_played = read_chosen_constants_deep<node>(c,
					brought_values);
				tref found = c;
				for (tref f : { c, as_played,
					with_played_values(as_played) })
					if (now.contains(f)) { found = f; break; }
				term_clauses.push_back(tree<node>::geth(found));
			}
		}
		for (const auto& prefix : read_prefixes) {
			if (term_added && prefix == pending_prefix_) continue;
			auto it = written_term_clauses_.find(prefix);
			if (it == written_term_clauses_.end()) continue;
			if (std::ranges::all_of(it->second, [&](const htref& c) {
				return kept(c->get()); })) continue;
			unwritable.emplace(prefix, "a revision changed a statement "
				"of a union or complement value after it took effect, "
				"and the value is shown as written");
		}
	}
	// What `this` reads (this_as_written) from the next step on, set now
	// so that the "Updated specification" line below is the
	// specification as `this` will show it (spec_as_shown): the terms that
	// no longer stand for their clauses, the clauses of the new term, the
	// hidden choices of this revision (those of an earlier one are bound
	// now).
	for (auto& [prefix, why] : unwritable)
		written_term_unwritable_.emplace(prefix, std::move(why));
	if (term_added)
		written_term_clauses_[pending_prefix_] = std::move(term_clauses);
	choices_written_.clear();
	if (plan->played_choices && plan->written_choices)
		choices_written_.emplace_back(plan->played_choices,
			plan->written_choices);
	choices_unwritable_ = std::move(choices_unreadable);
	// A data-game plan names the candidate as given, before the values of
	// the constants it brought were put in. A specification that reads a
	// hidden stream or a hidden choice (its choices as constants again)
	// shows as `this` will show it: the hidden choices open (the union
	// over a selector), a compiled term as written, or why it has no
	// exact written form; never a hidden name.
	std::string shown = plan->spec_str;
	if (planned && (reads_hidden<node>(with_choices_written(planned))
		|| shown.find("w_ps") != std::string::npos))
			shown = shown_spec_text(planned);
	// Growth telemetry: a growing revision otherwise shows only as a
	// slower interpreter.
	LOG_INFO << "Updated specification (" << shown.size()
		<< " chars): " << shown << "\n\n";
	if (logging::level() <= boost::log::trivial::info)
		if (const std::string cost = update_cost_text(*plan); !cost.empty())
			LOG_INFO << cost << "\n\n";
	if (spec_size_warn_threshold
		&& plan->spec_str.size() > spec_size_warn_threshold)
		LOG_WARNING << "Updated specification size "
			<< plan->spec_str.size() << " chars exceeds the "
			"spec-size-warn threshold "
			<< spec_size_warn_threshold << "\n";
	const bool changes = term_added || plan_changes_run(*plan);
	auto given = std::make_shared<const std::vector<given_statement<node>>>(
		given_after_(update, changes, term_added ? pending_term_ : htref{}));
	// The files of new outputs are held open, and only then emptied,
	// before anything changes (build_outputs defers them): a file that
	// cannot be opened leaves the interpreter and every file as they were,
	// and a plan that is dropped leaves the files.
	if (auto opened = open_deferred_outputs(plan->outputs);
		!opened.has_value())
	{
		r.merge(std::move(opened));
		return r;
	}
	// Commit: every component was validated by plan_update, so nothing
	// below can fail and leave the interpreter half-updated.
	if (plan->ctx) ctx = std::move(*plan->ctx);
	// the hidden streams of a compiled update stay registered
	pending.committed = true;
	pending_hidden_.clear();
	pending_update_.reset();
	pending_term_.reset();
	pending_prefix_.clear();
	// The goals of a part the revision rebuilt count from the step it
	// starts at; a part whose continuations it kept as they were plays
	// on, and its goals keep counting from where they did. The goals met
	// so far were dropped from the revised spec.
	{
		std::vector<int_t> starts;
		std::vector<part_steps> steps;
		std::vector<part_age> ages;
		for (const htrefs& part : plan->ubt_ctn) {
			const auto k = running_part_of(part);
			auto& age = ages.emplace_back();
			if (!k) age.said_at = updates_taken_ + 1;
			else if (auto it = plan->said_again.find(*k);
				it != plan->said_again.end()) age = std::move(it->second);
			else if (*k < part_ages_.size()) age = part_ages_[*k];
			starts.push_back(k ? part_goal_start(*k) : time_point);
			steps.push_back(k ? part_steps_of(*k) : part_steps{
				whole_from_of(part, plan->warm_up), true });
		}
		part_goal_start_ = std::move(starts);
		part_steps_ = std::move(steps);
		part_ages_ = std::move(ages);
	}
	// The registered parts the plan keeps stay registered; any other is
	// taken back to its step-by-step executable where the plan holds its
	// tree as it was, so no part runs on the run side without its walk.
	if (!far_runs_.empty()) {
		far_registry kept, dropped;
		for (auto& [key, entry] : far_runs_) {
			const bool keeps = !plan->provider
				&& plan->kept_far.contains(key)
				&& std::ranges::any_of(plan->ubt_ctn,
					[&](const htrefs& part) {
						return part.size() == 1
							&& part[0]->get() == key; });
			(keeps ? kept : dropped).emplace(key, entry);
		}
		if (!dropped.empty()) {
			auto demoted = demote_far_parts_(plan->ubt_ctn, dropped, true);
			r.merge(std::move(demoted));
		}
		far_runs_ = std::move(kept);
	}
	far_fold_memory_.clear();
	// The parts made of rules or of choices: those of the plan, and those it
	// kept.
	auto keep = [&](auto& running, const auto& made) {
		std::remove_reference_t<decltype(running)> kept;
		for (const htrefs& part : plan->ubt_ctn) {
			if (part.size() != 1) continue;
			const tref key = part[0]->get();
			if (auto it = made.find(key); it != made.end())
				kept.insert(*it);
			else if (auto old = running.find(key); old != running.end())
				kept.insert(*old);
		}
		running = std::move(kept);
	};
	keep(rule_parts_, plan->rule_parts);
	keep(choice_parts_, plan->choice_parts);
	keep(kept_parts_, plan->kept_parts);
	++updates_taken_;
	given_ = std::move(given);
	ubt_ctn = std::move(plan->ubt_ctn);
	revise_written_rules(*plan);
	original_spec = std::move(plan->spec);
	// The continuations played by an always body: those the plan built,
	// and those of the parts it kept as they were.
	{
		std::unordered_map<tref, tref> played;
		for (const htrefs& part : ubt_ctn)
			for (const htref& h : part) {
				tref c = h->get();
				if (auto it = plan->body_played.find(c);
					it != plan->body_played.end())
						played.emplace(c, it->second);
				else if (auto old = body_played_.find(c);
					old != body_played_.end())
						played.emplace(c, old->second);
			}
		body_played_ = std::move(played);
	}
	// and the parts it kept that are asked at each step alone
	if (!own_step_ctns_.empty()) {
		std::unordered_set<tref> kept;
		for (const htrefs& part : ubt_ctn) for (const htref& h : part)
			if (own_step_ctns_.contains(h->get())) kept.insert(h->get());
		own_step_ctns_ = std::move(kept);
	}
	// Rules that change no part are the newest text all the same: a rule that
	// implies them can say more than they do, and give way as a whole where they
	// need not. A plan of the data game has no texts.
	if (!plan->keeps_run || (!plan->written_rules.empty()
		&& plan->written_rules.front().said_at == updates_taken_
		&& !plan->written_rules.front().rules.empty()))
			written_rules_ = std::move(plan->written_rules);
	later_rules_.reset();
	// the constants the update brought, printed in the order of its text
	// (the texts its values were chosen from, plan_update)
	update_texts.push_back(update);
	for (const std::string& name
		: constants_in_text_order<node>(update_texts))
		if (std::ranges::find(constant_order_, name)
			== constant_order_.end()) constant_order_.push_back(name);
	if (!plan->constants.empty()) {
		std::vector<std::pair<htref, htref>> brought;
		for (const auto& cv : plan->constants)
			if (std::ranges::none_of(constants_, [&](const auto& old) {
				return tree<node>::subtree_equals(old.first->get(),
					cv.first->get()); })) brought.push_back(cv);
		print_chosen_constants<node>(brought, constant_order_);
		constants_ = std::move(plan->constants);
	}
	last_update = update_result::accepted(spec_revision_, changes);
	spec_revision_ = last_update.revision_after;
	// the streams of the run before this revision
	std::set<std::string> had;
	for (const auto& [v, _] : inputs) had.insert(get_var_name<node>(v));
	for (const auto& [v, _] : outputs) had.insert(get_var_name<node>(v));
	output_partition = std::move(plan->partition);
	outputs = std::move(plan->outputs);
	inputs = std::move(plan->inputs);
	for (const std::string& name : stream_names_())
		if (!had.contains(name))
			stream_since_.insert_or_assign(name, (int_t)time_point);

	output_stream_sources = std::move(plan->output_sources);
	input_stream_sources = std::move(plan->input_sources);
	// The systems for solver need to be recomputed at beginning of next step
	final_system = false;
	chosen_alt_.clear();
	// The cached step spec belongs to the previous specification.
	step_spec_time_point_ = -1;
	step_spec_cut_.clear();
	// From here on each part keeps the step it is asked from (part_steps_).
	if (!plan->keeps_run) least_lookback = 0;
	// A stream the run never had takes 0 at the steps before the revision,
	// a value no comparison of the update depends on (decide_missing_reads_).
	// A fixed step of the revised specification before it reads that
	// value as one the run played: the solver never chooses it, and no
	// later step prints a row of a step already played.
	for (const htrefs& part : ubt_ctn) for (const auto& h : part)
		for (tref v : tau::get(h->get()).select_top(
			is_child<node, tau::io_var>))
		{
			if (!is_io_initial<node>(v)) continue;
			const int_t pos = get_io_time_point<node>(v);
			if (pos < 0 || pos >= time_point) continue;
			const std::string& name = get_var_name<node>(v);
			if (had.contains(name) || is_reserved_stream_name(name))
				continue;
			tref key = tau::get(tau::bf, v);
			if (memory.contains(key)) continue;
			const size_t tid = tau::get(v).get_ba_type();
			if (history_.value(name, tid, tau::get(v).is_input_variable(),
				pos)) continue;
			memory.emplace(key, typed_default_constant<node>(tid));
		}
	// A run of the data game's strategy plays the one of the revised spec.
	if (plan->provider) {
		provider_ = std::move(plan->provider);
		cached_solution = std::move(plan->solution);
		cached_solution_stale_ = false;
		strategy_start_ = plan->strategy_start;
		revision_start_ = -1;
		part_steps_.clear();
		compute_lookback_and_initial();
		sync_goal_records();
		applied.keep();
		return r.with_assert_check_value(true);
	}
	// A part the revision built is asked from this step on, its first
	// steps reading the values the run played before it (part_at_); a part
	// it kept plays on as it did. An update the specification already
	// implies left every part as it was (keeps_run).
	const int_t running_formula_time_point = formula_time_point;
	if (!plan->keeps_run) {
		int_t reads_from = time_point;
		for (const auto& [k, v] : plan->values_before) {
			memory.emplace(k->get(), v->get());
			reads_from = std::min(reads_from, get_io_time_point<node>(
				tau::trim(k->get())));
		}
		// a part whose first steps go on still reads as far back
		if (revision_start_ >= 0 && time_point < formula_time_point)
			reads_from = std::min(reads_from, revision_reads_from_);
		revision_reads_from_ = reads_from;
		revision_start_ = time_point;
	}
	compute_lookback_and_initial();
	if (plan->keeps_run) formula_time_point = running_formula_time_point;
	else for (const part_steps& p : part_steps_)
		formula_time_point = std::max(formula_time_point, p.whole_from);
	sync_goal_records();
	// The synthesised strategy (if any) described the spec
	// before this revision; keep it for reset()'s re-seeding, but mark
	// it stale for the introspection API.
	if (cached_solution) cached_solution_stale_ = true;
	applied.keep();
	return r.with_assert_check_value(true);
}

/** @internal @copydoc interpreter::can_extend @endinternal */
template <NodeType node>
result<bool> interpreter<node>::can_extend(tref psi) {
	bool_carrier_scope<node> carrier(bool_carrier_);
	// the scopes of update(): plan_update decides under them
	run_values_scope run_values;
	run_update_scope run_update_reading;
	run_session_scope<node> session(ctx);
	// Dry-run update(): plan_update leaves the interpreter, its io context
	// included, unchanged (open_candidate_streams writes only into the
	// returned plan), so the two agree without a separate guard here.
	result<bool> r;
	last_update = update_result::nothing(spec_revision_);
	if (psi == nullptr) return r.with_assert_check_value(true);
	whole_or_nothing asked(*this);
	last_update = update_result::refused(spec_revision_);
	auto plan = r.merge_take(plan_update(psi));
	if (!plan) {
		note_refusal(r.report());
		if (!r.report().has_error()) r = false;
		return asked.keep_with(std::move(r));
	}
	asked.keep();
	last_update = update_result::accepted(spec_revision_,
		plan_changes_run(*plan));
	return r.with_assert_check_value(true);
}

/** @internal @copydoc interpreter::begin_after @endinternal */
template <NodeType node>
void interpreter<node>::begin_after(const assignment<node>& played,
	const int_t next)
{
	using tau = tree<node>;
	DBG(assert(time_point == 0 && memory.empty());)
	history_.given = true;
	// a column of the history starts at the first step it is told
	std::vector<std::pair<tref, tref>> in_order(played.begin(), played.end());
	std::ranges::stable_sort(in_order, {}, [](const auto& x) {
		return get_io_time_point<node>(tau::trim(x.first)); });
	for (const auto& [key, value] : in_order) {
		const tref v = tau::trim(key);
		memory.insert_or_assign(key, value);
		history_.record(get_var_name<node>(v), tau::get(v).get_ba_type(),
			tau::get(v).is_input_variable(), get_io_time_point<node>(v),
			value);
	}
	formula_time_point += next - time_point;
	time_point = next;
}

/** @internal @copydoc interpreter::preview @endinternal */
template <NodeType node>
result<update_preview<node>> interpreter<node>::preview(tref psi) {
	bool_carrier_scope<node> carrier(bool_carrier_);
	// as in update(): the two answer alike
	run_values_scope run_values;
	run_update_scope run_update_reading;
	run_session_scope<node> session(ctx);
	result<update_preview<node>> r;
	last_update = update_result::nothing(spec_revision_);
	auto told = [&](std::vector<lost_statement<node>> lost) {
		return r.with_value(update_preview<node>{ last_update,
			std::move(lost) }); };
	if (psi == nullptr) return told({});
	whole_or_nothing asked(*this);
	last_update = update_result::refused(spec_revision_);
	auto plan = r.merge_take(plan_update(psi));
	if (!plan) {
		note_refusal(r.report());
		if (r.report().has_error()) return r;
		asked.keep();
		return told({});
	}
	const bool changes = plan_changes_run(*plan);
	std::vector<lost_statement<node>> lost;
	if (changes) { TAU_TRY(lost, lost_statements_(*plan)); }
	last_update = update_result::accepted(spec_revision_, changes);
	asked.keep();
	return told(std::move(lost));
}

// The statement @p s, asked from step @p step on, as it shows. The marker of a
// warm-up that was written (pin_written_warm_ups) says that a statement starts
// later: a goal says that with a time constraint, and an always statement, whose
// start its reads tell, says nothing in its place.
template <NodeType node>
static tref without_warm_up_marker(tref s, const int_t step) {
	using tau = tree<node>;
	const bool every = tau::get(s).child_is(tau::wff_always);
	subtree_map<node, tref> shown;
	for (tref c : tau::get(s).select_top([](tref n) {
		return is_child<node, tau::bf_eq>(n)
			|| is_child<node, tau::bf_neq>(n); }))
	{
		tref v = tau::get(c).find_top(is_child<node, tau::io_var>);
		if (!v || get_var_name<node>(v) != "o__warmup") continue;
		const bool holds = tau::get(c).child_is(tau::bf_eq);
		if (every) {
			shown.emplace(c, holds ? tau::_T() : tau::_F());
			continue;
		}
		tref time = tau::get(tau::ctnvar, "t"), start = tau::get_num(
			static_cast<size_t>(step + (is_io_initial<node>(v) ? 0
				: std::max<int_t>(get_io_var_shift<node>(v), 0))));
		shown.emplace(c, holds ? tau::build_wff_ctn_gteq(time, start)
			: tau::build_wff_ctn_lt(time, start));
	}
	return shown.empty() ? s : rewriter::replace<node>(s, shown);
}

/** @internal @copydoc interpreter::statements_of_ @endinternal */
template <NodeType node>
std::vector<given_statement<node>> interpreter<node>::statements_of_(tref fm,
	const int_t step)
{
	using tau = tree<node>;
	std::vector<given_statement<node>> found;
	auto last_step = [](tref s) -> int_t {
		int_t last = -1;
		for (tref v : tau::get(s).select_top(is_child<node, tau::io_var>))
			if (is_io_initial<node>(v))
				last = std::max(last, get_io_time_point<node>(v));
		if (is_fact_of_steps<node>(s)) return last;
		if (!tau::get(s).child_is(tau::wff_always)
			|| goal_body_nests_temporal<node>(tau::trim2(s))) return -1;
		for (tref c : tau::get(s).select_top(is<node, tau::constraint>)) {
			const auto& ctn = tau::get(c);
			last = std::max(last, get_payload_int<node>(
				ctn[0][0].is(tau::num) ? ctn[0][0] : ctn[0][1]));
		}
		// every step past the numbers is the same
		return last >= 0 && tau::get(asked_at_step<node>(tau::trim2(s),
			last + 1)).equals_T() ? last : -1;
	};
	auto add = [&](tref s) {
		if (tau::get(s).equals_T() || std::ranges::any_of(found,
			[&](const given_statement<node>& g) {
				return tau::subtree_equals(g.formula->get(), s); })) return;
		tref shown = without_warm_up_marker<node>(s, step);
		if (tau::get(shown).equals_T()) return;
		found.push_back({ tau::geth(s), tau::geth(shown), step,
			last_step(s) });
	};
	trefs conjuncts;
	::idni::tau_lang::gather_top_conjuncts<node>(fm, conjuncts);
	for (tref c : conjuncts) {
		c = tau::trim_right_sibling(c);
		if (!tau::get(c).child_is(tau::wff_always)) { add(c); continue; }
		for (tref b : get_cnf_wff_clauses<node>(tau::trim2(c)))
			add(tau::build_wff_always(tau::trim_right_sibling(b)));
	}
	return found;
}

/** @internal @copydoc interpreter::statements_of_update_ @endinternal */
template <NodeType node>
std::vector<given_statement<node>> interpreter<node>::statements_of_update_(
	tref update)
{
	using tau = tree<node>;
	// as plan_update reads it, which has accepted it
	auto typed = typed_in_the_run_(update);
	if (typed.has_value()) update = typed.value();
	if (tref read = decide_missing_reads_(update,
		!holds_past_operator<node>(update)).update) update = read;
	update = shift_time_constraints<node>(update, time_point, true);
	const trefs reads = tau::get(update).select_top(
		is_child<node, tau::io_var>);
	return statements_of_(with_played_values(shift_const_io_vars_in_fm<node>(
		update, reads, time_point)), time_point);
}

// The output that the statement @p s gives a value under a condition, and the
// conditions, as `!(i1[t] = 1)` and o1 of `always (i1[t] = 1 -> o1[t] = 0)`; no name
// for any other statement.
template <NodeType node>
static std::pair<std::string, trefs> value_under_condition(tref s) {
	using tau = tree<node>;
	if (!tau::get(s).child_is(tau::wff_always)
		|| goal_body_nests_temporal<node>(tau::trim2(s))) return {};
	std::pair<std::string, trefs> found;
	for (tref d : get_dnf_wff_clauses<node>(tau::trim2(s))) {
		const trefs outs = select_output_vars<node>(d);
		if (outs.empty()) { found.second.push_back(d); continue; }
		if (!found.first.empty() || outs.size() != 1
			|| is_io_initial<node>(outs.front())
			|| !tau::get(d).child_is(tau::bf_eq)) return {};
		// the output by itself on one side
		const auto& equation = tau::get(d)[0];
		if (std::ranges::none_of(std::array{ equation.first(),
			equation.second() }, [](tref side) {
				return is_child<node, tau::io_var>(tau::trim(side)); }))
					return {};
		found.first = get_var_name<node>(outs.front());
	}
	return found;
}

/** @internal @copydoc interpreter::given_after_ @endinternal */
template <NodeType node>
std::vector<given_statement<node>> interpreter<node>::given_after_(
	tref update, const bool changes, const htref& term)
{
	using tau = tree<node>;
	// the outputs a statement names, read when it is compared
	auto shares_output = [](tref a, tref b) {
		std::set<std::string> names;
		for (tref v : select_output_vars<node>(a))
			names.insert(get_var_name<node>(v));
		return std::ranges::any_of(select_output_vars<node>(b),
			[&](tref v) { return names.contains(get_var_name<node>(v)); });
	};
	// Each statement with what it asks from this step on; the ones that read
	// otherwise than before, and those of the update, are compared below.
	std::vector<given_statement<node>> given;
	std::vector<bool> anew;
	for (auto& g : given_ ? *given_ : statements_of_(current_spec_fm(), 0)) {
		// one about steps that are over asks nothing any more
		if (g.last >= 0 && g.last < time_point) continue;
		tref now = with_constraints_decided_from<node>(g.formula->get(),
			time_point);
		if (tau::get(now).equals_T()) continue;
		anew.push_back(now != g.formula->get());
		given.push_back(g);
		if (anew.back()) given.back().formula = tau::geth(now);
	}
	auto brought = statements_of_update_(update);
	if (term && !brought.empty()) {
		trefs clauses;
		for (const auto& s : brought) clauses.push_back(s.formula->get());
		brought = { { tau::geth(tau::build_wff_and(clauses)), term,
			static_cast<int_t>(time_point), -1, true } };
	}
	const size_t before = given.size();
	for (auto& s : brought) {
		s.formula = tau::geth(with_constraints_decided_from<node>(
			s.formula->get(), time_point));
		given.push_back(std::move(s)), anew.push_back(true);
	}
	std::vector<bool> gone(given.size(), false);
	for (size_t j = 0; j < given.size(); ++j) {
		if (!anew[j]) continue;
		tref s = given[j].formula->get();
		const auto value = value_under_condition<node>(s);
		for (size_t i = 0; i < j && !gone[j]; ++i) {
			if (gone[i]) continue;
			tref old = given[i].formula->get();
			// each compilation of a term names its hidden streams anew
			if (tau::subtree_equals(old, s) || (given[i].of_term
				&& given[j].of_term && tau::subtree_equals(
					given[i].written->get(), given[j].written->get())))
			{
				// It holds since it was first given, unless a statement
				// between the two has a say about the same output.
				bool in_force = j >= before && !changes;
				if (!in_force) {
					in_force = true;
					for (size_t k = i + 1; k < j && in_force; ++k)
						in_force = gone[k] || !shares_output(
							given[k].formula->get(), s);
				}
				gone[in_force ? j : i] = true;
				continue;
			}
			// one that gives the output another value, under the same
			// condition or a wider one, takes the place of the older one
			if (value.first.empty() || i >= before) continue;
			const auto was = value_under_condition<node>(old);
			gone[i] = was.first == value.first
				&& std::ranges::all_of(value.second, [&](tref c) {
					return std::ranges::any_of(was.second, [&](tref d) {
						return tau::subtree_equals(c, d); }); });
		}
	}
	std::vector<given_statement<node>> kept;
	for (size_t i = 0; i < given.size(); ++i)
		if (!gone[i]) kept.push_back(std::move(given[i]));
	return kept;
}

/** @internal @copydoc interpreter::lost_statements_ @endinternal */
template <NodeType node>
result<std::vector<lost_statement<node>>> interpreter<node>::lost_statements_(
	const update_plan& plan)
{
	using tau = tree<node>;
	using part = std::pair<htrefs, htref>;
	using names = std::set<std::string>;
	result<std::vector<lost_statement<node>>> r;
	auto outputs_of = [](tref fm) {
		names found;
		for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>))
			if (tau::get(v).is_output_variable())
				found.insert(get_var_name<node>(v));
		return found;
	};
	auto meet = [](const names& a, const names& b) {
		return std::ranges::any_of(a, [&](const std::string& n) {
			return b.contains(n); });
	};
	// the goals that are met: nothing takes them back
	trefs met;
	for (const auto& [goal, start] : running_goals())
		if (goal_fulfilled(goal, start)) met.push_back(goal);
	auto still_asked = [&](tref fm) {
		if (met.empty()) return fm;
		trefs conjuncts;
		::idni::tau_lang::gather_top_conjuncts<node>(fm, conjuncts);
		std::erase_if(conjuncts, [&](tref c) {
			return std::ranges::any_of(get_dnf_wff_clauses<node>(c),
				[&](tref way) { return std::ranges::any_of(met,
					[&](tref g) { return tau::subtree_equals(
						way, g); }); }); });
		return conjuncts.empty() ? tau::_T() : tau::build_wff_and(conjuncts);
	};
	// A specification by its parts, with the outputs of each, whether it has a
	// goal, and what a step of some of them plays, by which they are.
	struct parts_played {
		std::vector<part> parts;
		std::vector<names> outs;
		std::vector<bool> goals;
		std::map<std::vector<size_t>, tref> steps;
	};
	auto by_parts = [&](const std::vector<part>& spec,
		const std::shared_ptr<step_provider<node>>& provider)
	{
		parts_played p{ spec, {}, {}, {} };
		// the data game keeps its specification in one piece
		if (spec.empty())
			if (tref fm = provider_spec_fm<node>(provider))
				p.parts.push_back({ htrefs{ tau::geth(fm) }, nullptr });
		for (part& alternatives : p.parts) {
			names outs;
			bool goal = false;
			for (htref& a : alternatives.first) {
				a = tau::geth(still_asked(a->get()));
				outs.merge(outputs_of(a->get()));
				goal = goal || (!tau::get(a->get()).equals_T()
					&& !is_always_only<node>(a->get()));
			}
			p.outs.push_back(std::move(outs));
			p.goals.push_back(goal);
		}
		return p;
	};
	parts_played today = by_parts(original_spec, provider_),
		after = by_parts(plan.spec, plan.provider);
	// the outputs of the parts that are not in both: no other statement loses
	names changed;
	auto add_changed = [&](const parts_played& a, const parts_played& b) {
		for (size_t i = 0; i < a.parts.size(); ++i)
			if (std::ranges::none_of(b.parts, [&](const part& other) {
				return std::ranges::equal(a.parts[i].first, other.first,
					[](const htref& x, const htref& y) {
						return tau::subtree_equals(x->get(), y->get());
					}); })) changed.insert(a.outs[i].begin(),
						a.outs[i].end());
	};
	add_changed(today, after), add_changed(after, today);
	auto parts_about = [&](const parts_played& p, const names& outs) {
		std::vector<size_t> about;
		for (size_t i = 0; i < p.parts.size(); ++i)
			if (meet(p.outs[i], outs)) about.push_back(i);
		return about;
	};
	auto has_goal = [](const parts_played& p, const std::vector<size_t>& about) {
		return std::ranges::any_of(about, [&](const size_t i) {
			return bool{ p.goals[i] }; }); };
	// What @p fm asks at a step, a goal that stands beside its always statements
	// left out; nullptr when that is no matter of one step, or names a fixed
	// step that stays one.
	auto asked_of = [&](tref fm) -> tref {
		if (tau::get(fm).equals_T()) return fm;
		if (!is_always_only<node>(fm)) {
			trefs statements;
			::idni::tau_lang::gather_top_conjuncts<node>(fm, statements);
			std::erase_if(statements, [](tref c) {
				return tau::get(c).child_is(tau::wff_sometimes); });
			if (statements.empty()) return tau::_T();
			fm = tau::build_wff_and(statements);
		}
		tref asked = from_here_(fm);
		if (!asked) return nullptr;
		tref body = tau::trim2(asked);
		return tau::get(body).find_top([](tref n) {
			return is_child<node, tau::io_var>(n)
				&& is_io_initial<node>(n); }) ? nullptr : body;
	};
	// What the parts @p about play at a step: of each, the first alternative that
	// has a solution there. nullptr when one of them is no matter of one step.
	auto step_of = [&](parts_played& p, const std::vector<size_t>& about)
		-> result<tref>
	{
		result<tref> r;
		if (auto it = p.steps.find(about); it != p.steps.end())
			return r.with_value(it->second);
		trefs played;
		for (const size_t i : about) {
			const htrefs& alternatives = p.parts[i].first;
			trefs ways;
			tref none_before = tau::_T();
			for (size_t k = 0; k < alternatives.size(); ++k) {
				tref body = asked_of(alternatives[k]->get());
				if (!body) {
					p.steps.emplace(about, nullptr);
					return r.with_value(nullptr);
				}
				ways.push_back(tau::build_wff_and(none_before, body));
				if (k + 1 == alternatives.size()) break;
				TAU_TRY(tref solves,
					pwr_exists_current_outputs<node>(body));
				none_before = tau::build_wff_and(none_before,
					tau::build_wff_neg(solves));
			}
			played.push_back(tau::build_wff_or(ways));
		}
		tref step = tau::build_wff_and(played);
		p.steps.emplace(about, step);
		return r.with_value(step);
	};
	// Whether the parts @p about imply @p s along every trace, for a goal.
	auto follows = [&](const parts_played& p, const std::vector<size_t>& about,
		tref s)
	{
		std::vector<part> those;
		for (const size_t i : about) those.push_back(p.parts[i]);
		tref implied;
		{
			use_hooks_guard<node> hooks_off(false);
			implied = inputs_as_outputs<node>(tau::build_wff_imply(
				with_played_values(spec_partition_fm(those)), s));
		}
		return is_tau_impl<node>(tau::_T(), implied);
	};
	// A union compiled from a term, for either side: a program of one side is a
	// program of the union. Once a step is played it is for the side the run has
	// chosen, as the steps can have left the other. The input path a complement
	// predicts stays the one the run has chosen.
	auto for_some_choice = [&](tref s, const bool either) {
		trefs ways{ s };
		for (const auto& [constant, value] : constants_) {
			tref c = constant->get();
			tref u = tau::get(c).find_top(is_uconst<node>);
			if (!u) continue;
			const std::string name = tau::get(u).get_string();
			if (!is_hidden_choice_constant_name(name)
				|| !tau::get(s).find_top([&](tref n) {
					return tau::subtree_equals(n, c); })) continue;
			const size_t type = tau::get(c).get_ba_type();
			const trefs values = !either
				|| is_hidden_prediction_constant_name(name)
				? trefs{ value->get() }
				: trefs{ tau::_0(type), tau::_1(type) };
			trefs next;
			for (tref way : ways) for (tref v : values)
				next.push_back(rewriter::replace<node>(way,
					subtree_map<node, tref>{ { c, v } }));
			ways = std::move(next);
		}
		return tau::build_wff_or(ways);
	};
	std::vector<lost_statement<node>> whole, more;
	const auto statements = given_ ? *given_
		: statements_of_(current_spec_fm(), 0);
	for (const auto& given : statements) {
		// at the values of the constants the run has chosen
		tref s = with_played_values(given.formula->get());
		const names outs = outputs_of(s);
		if (!meet(outs, changed)) continue;
		const auto before = parts_about(today, outs),
			then = parts_about(after, outs);
		// A goal is broken by no single step, and a term by none of its
		// clauses alone: such a statement is asked about along whole traces.
		if (given.of_term) s = for_some_choice(s, given.step >= time_point);
		tref asked = given.of_term || !is_always_only<node>(s) ? nullptr
			: asked_of(s), step_today = nullptr, step_after = nullptr;
		if (asked) {
			TAU_TRY(step_today, step_of(today, before));
			TAU_TRY(step_after, step_of(after, then));
		}
		if (!asked || !step_today || !step_after) {
			TAU_TRY(const bool holds, follows(today, before, s));
			if (!holds) continue;
			TAU_TRY(const bool stays, follows(after, then, s));
			if (!stays) whole.push_back({ given, true, nullptr });
			continue;
		}
		tref broken = tau::build_wff_neg(asked);
		tref lost = tau::build_wff_and(step_after, broken);
		TAU_TRY(const bool loses, can_hold_from_here_(lost));
		if (!loses) continue;
		// the goals beside the always statements can keep it all the same
		if (has_goal(after, then)) {
			TAU_TRY(const bool stays, follows(after, then, s));
			if (stays) continue;
		}
		TAU_TRY(tref where, pwr_exists_current_outputs<node>(lost));
		tref already = tau::build_wff_and(step_today, broken);
		TAU_TRY(bool lost_some, can_hold_from_here_(already));
		if (lost_some && has_goal(today, before)) {
			TAU_TRY(const bool holds, follows(today, before, s));
			lost_some = !holds;
		}
		if (lost_some) {
			TAU_TRY(tref there, pwr_exists_current_outputs<node>(already));
			TAU_TRY(where, normalize_non_temp<node>(tau::build_wff_and(
				where, tau::build_wff_neg(there))));
			TAU_TRY(const bool loses_more, can_hold_from_here_(where));
			if (!loses_more) continue;
		}
		(lost_some ? more : whole).push_back({ given, !lost_some,
			tau::geth(where) });
	}
	for (auto& m : more) whole.push_back(std::move(m));
	return r.with_value(std::move(whole));
}

/** @internal @copydoc interpreter::plan_changes_run @endinternal */
template <NodeType node>
bool interpreter<node>::plan_changes_run(const update_plan& plan) const {
	return !plan.keeps_run || plan.inputs.size() != inputs.size()
		|| plan.outputs.size() != outputs.size()
		|| plan.constants.size() != constants_.size();
}

/** @internal @copydoc interpreter::note_refusal @endinternal */
template <NodeType node>
void interpreter<node>::note_refusal(const report& rep) {
	if (last_update.reason || !rep.has_error()) return;
	last_update.reason = report_has_code(rep, code::type_error)
		? update_refusal::type : update_refusal::failed;
}

/** @internal @copydoc interpreter::record_offered_rule @endinternal */
template <NodeType node>
void interpreter<node>::record_offered_rule(const std::string& stream,
	int_t step, const std::string& line, tref value)
{
	using tau = tree<node>;
	// a later step reads no step older than these
	std::erase_if(offered_rules, [&](const offered_rule& o) {
		return o.step < time_point - lookback - 1
			|| (o.stream == stream && o.step == step); });
	if (!value || stream == "this" || tau::get(value).get_ba_type()
		!= get_ba_type_id<node>(tau_type<node>())) return;
	// A rule constrains streams; a plain value does not. The value of a
	// contradictory rule is 0, which names none: its text still does.
	const tref main = unpack_tau_constant<node>(value);
	if (line.find('[') == std::string::npos && !(main
		&& tau::get(main).find_top(is_child<node, tau::io_var>))) return;
	offered_rules.push_back({ stream, step, tau::geth(value) });
}

/** @internal @copydoc interpreter::rule_not_carried @endinternal */
template <NodeType node>
tref interpreter<node>::rule_not_carried() const {
	if (offered_rules.empty()) return nullptr;
	const auto reads = update_carrying_reads<node>(current_spec_fm(),
		time_point - 1);
	for (const offered_rule& o : offered_rules)
		if (reads.contains({ o.stream, o.step })) return o.value->get();
	return nullptr;
}

// The statements of a clause of the pointwise revision whose operator is
// @p nt (always or sometimes): its conjuncts with that operator. An operator below another temporal operator, as the F of
// `G (c -> F p)` or the G of `F G p`, is none: it stays in the body of the
// statement that holds it.
template <NodeType node>
static trefs pwr_statements(tref clause, size_t nt) {
	using tau = tree<node>;
	trefs found;
	std::function<void(tref)> collect = [&](tref n) {
		const auto& t = tau::get(n);
		if (t.child_is(tau::wff_and)) {
			collect(t[0].first());
			collect(t[0].second());
		} else if (t.child_is(nt)) found.push_back(n);
	};
	collect(clause);
	return found;
}

// The always part of a clause of the pointwise revision: its always
// statement, or, when the clause conjoins several (`G A && G B`, which the
// normalizer keeps apart when a body nests a temporal operator, as in
// `(G F A) && G B`), one always over the conjunction of their bodies, as
// sat and realizable read them. A conjunct with no temporal operator speaks of
// fixed steps or constants only, so it is asked at every step as well as once:
// `o1[3] = 1`, which the normalizer leaves bare beside a goal. nullptr when the
// clause has neither. The revision rebuilds each clause from this one always part
// and the sometimes clauses, so what is not in either is dropped.
template <NodeType node>
static tref pwr_always_part(tref clause) {
	using tau = tree<node>;
	trefs conjuncts, bodies;
	::idni::tau_lang::gather_top_conjuncts<node>(clause, conjuncts);
	tref always = nullptr;
	for (tref c : conjuncts) {
		if (tau::get(c).child_is(tau::wff_always)) {
			always = c;
			bodies.push_back(tau::trim2(c));
		} else if (!tau::get(c).equals_T()
			&& !goal_body_nests_temporal<node>(c)) bodies.push_back(c);
	}
	if (bodies.empty()) return nullptr;
	if (bodies.size() == 1 && always) return always;
	return build_wff_always<node>(build_wff_and<node>(bodies));
}

// Whether the conjunct @p s of an always body implies the conjunct @p k of
// another at every step, read off the two formulas: each disjunct of @p s
// that is no time constraint is a disjunct of @p k, and the steps where the
// time constraints among the disjuncts of @p s hold are steps where those
// of @p k hold. `(X || [t <= 0])` implies `(X || [t <= 2])`, the shape a
// clause of the spec takes when this[t] writes it back to u, its time
// constraints moved onto the run's clock.
template <NodeType node>
bool pwr_conjunct_implies(tref s, tref k) {
	using tau = tree<node>;
	namespace et = early_time_detail;
	if (tau::subtree_equals(s, k) || tau::get(k).equals_T()) return true;
	tref var = nullptr;
	bool one_var = true;
	auto split = [&](tref c, trefs& rest) {
		et::step_set steps = et::step_set::none();
		for (tref d : get_dnf_wff_clauses<node>(c)) {
			tref o = et::op_of<node>(d);
			if (!o || !tau::get(o).is(tau::constraint)) {
				rest.push_back(d);
				continue;
			}
			// one clock: every constraint names the same variable
			tref v = tau::get(o).find_top(is<node, tau::ctnvar>);
			if (!var) var = v;
			if (!v || !tau::subtree_equals(var, v)) one_var = false;
			steps = et::unite(steps, et::constraint_steps<node>(o));
		}
		return steps;
	};
	trefs s_rest, k_rest;
	const et::step_set s_steps = split(s, s_rest);
	const et::step_set k_steps = split(k, k_rest);
	if (!one_var || !et::intersect(s_steps,
		et::complement(k_steps)).iv.empty()) return false;
	return std::ranges::all_of(s_rest, [&](tref x) {
		return std::ranges::any_of(k_rest, [&](tref y) {
			return tau::subtree_equals(x, y); }); });
}

// Whether the always part of every alternative of @p alts implies the
// update clause @p clause, read off the formulas without a decision: the
// clause is made of always statements only, and each conjunct of its body
// is implied (pwr_conjunct_implies) by a conjunct of the alternative's
// body. The two bodies must read as far back and ahead (relative_reach):
// then they start and end at the same steps, and the implication at every
// step is one of the always statements. This check needs no solver, so it
// also covers the formulas with arithmetic, where the decided check of
// pointwise_revision is skipped (pwr_contains_arith_content): an update
// equal to the running spec, as u[t] = this[t] writes, leaves a bv spec as
// it is, instead of adding a copy of its guarded clauses at every step.
// The alternatives may be taken one by one here, though a run changes between
// them: each conjunct is compared at one step, so the step an alternative
// plays meets the clause by that alternative alone, whatever was played at
// the steps before it (as pwr_each_step_meets, which decides it).
template <NodeType node>
static bool pwr_always_parts_imply(const trefs& alts, tref clause) {
	using tau = tree<node>;
	if (alts.empty()) return false;
	trefs clause_cs;
	for (tref c : get_cnf_wff_clauses<node>(clause)) {
		if (!tau::get(c).child_is(tau::wff_always)) return false;
		for (tref b : get_cnf_wff_clauses<node>(tau::trim2(c)))
			clause_cs.push_back(b);
	}
	if (clause_cs.empty()) return false;
	const auto reach = relative_reach<node>(clause_cs);
	for (tref alt : alts) {
		tref aw = pwr_always_part<node>(alt);
		if (!aw) return false;
		const trefs body = get_cnf_wff_clauses<node>(tau::trim2(aw));
		if (relative_reach<node>(body) != reach) return false;
		for (tref k : clause_cs)
			if (std::ranges::none_of(body, [&](tref s) {
				return pwr_conjunct_implies<node>(s, k); }))
				return false;
	}
	return true;
}

// @p fm with its fixed steps and its time constraints moved @p by steps later,
// earlier when @p by is negative. nullopt when that takes a fixed step before
// step 0, or one past the last step Tau represents.
template <NodeType node>
static std::optional<tref> pwr_moved_in_time(tref fm, const int_t by) {
	using tau = tree<node>;
	if (moved_past_last_time_point<node>(fm, by)) return std::nullopt;
	subtree_map<node, tref> moved;
	for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>)) {
		if (!is_io_initial<node>(v)) continue;
		const int_t at = get_io_time_point<node>(v) + by;
		if (at < 0) return std::nullopt;
		const size_t type = tau::get(v).get_ba_type();
		tref name = get_var_name_node<node>(v);
		moved.emplace(v, tau::trim(tau::get(v).is_input_variable()
			? build_in_var_at_n<node>(name, at, type)
			: build_out_var_at_n<node>(name, at, type)));
	}
	return shift_time_constraints<node>(moved.empty() ? fm
		: rewriter::replace<node>(fm, moved), by);
}

// Whether each step of a run that plays the alternatives @p alts from step
// @p played_from on meets the update clause @p clause, asked from step
// @p start on, whatever was played before @p start. With @p by, one of the
// alternatives, an always statement of the clause is asked only at the steps
// that @p by plays.
//
// An implication between the two as formulas does not answer this:
//
// - The run changes between its alternatives from step to step. Each of
//   `always (i = 0 && o = 0)` and `always (i != 0 && o = 1)` implies
//   `always (i[t] = 0 || o[t] = o[t-1])`; a run that plays now the one and
//   now the other breaks it.
// - The steps before were played under other rules. `always o = 0` implies
//   `always (o[t-2] = 0 || p[t] = 1)` from step 0 on, but a run that has
//   just taken the first rule may have played o = 1 two steps ago.
// - What the specification did at its start is over. `always ([t <= 1] ->
//   o = 1)` implies `sometimes o = 1`, but not from step 2 on.
// - An always statement alone is decided from its deepest lookback on, and a
//   run asks its own rules from there too, but no clause of an update waits.
//   `always ([t > 1] -> o = 1 && p[t] = o[t-2])` implies `always o = 1` from
//   step 2 on, and an update at step 0 asks o = 1 at step 1.
// - An implication between always statements speaks of traces that never end.
//   A run can play a step that has no next one, where no alternative of a part
//   knows how to go on. `always ([t > 0] -> p[t] = o[t-1] && p[t] = 1)`
//   implies `always o = 1` over the endless traces. A run of it can play o = 0
//   and end; revised by `always o = 1`, it plays o = 1 and goes on.
//
// So the question is asked of one step: for any values at the steps before
// it, when one of the alternatives holds there, and one at each step before it
// that the clause reads and that lies in the run from @p played_from on, then
// the clause holds there. Nothing is taken from the steps after it. Both
// formulas are moved in time to where a trace has the step @p start after as
// many steps as they read back together. That also keeps the numerals of past
// steps in the time constraints small: the decision counts up to them, and one
// at step 1000 took it minutes.
//
// A goal is met at the first step whose lookback ends in the run of the clause
// (goal_body_at) and that the alternatives play: a run that does not come so
// far has ended with the goal or without it. An operator over other steps does
// not speak of one step: nothing is implied by an alternative that has one,
// nor a clause with one. Only the always parts of the alternatives are read:
// they allow no less than the whole, and the negated update next to the
// sometimes clauses of the specification can take the temporal decision
// minutes. False costs a copy of the clause in the specification, never its
// meaning.
template <NodeType node>
result<bool> pwr_each_step_meets(const trefs& alts, tref clause,
	const int_t start, const int_t played_from, tref by)
{
	using tau = tree<node>;
	result<bool> r;
	if (alts.empty()) return r.with_value(false);
	auto body_of = [](tref alt) {
		tref aw = pwr_always_part<node>(alt);
		return aw ? tau::trim2(aw) : tau::_T();
	};
	auto reads_other_steps = [](tref fm) {
		return tau::get(fm).find_top([](tref n) {
			const auto& t = tau::get(n);
			return is_temporal_quantifier<node>(n)
				|| t.is(tau::wff_once) || t.is(tau::wff_historically)
				|| t.is(tau::wff_since) || t.is(tau::wff_trigger);
		}) != nullptr;
	};
	trefs bodies, statements;
	for (tref alt : alts) bodies.push_back(body_of(alt));
	::idni::tau_lang::gather_top_conjuncts<node>(clause, statements);
	tref played = tau::build_wff_or(bodies);
	tref here = by ? body_of(by) : tau::_T();
	if (reads_other_steps(played)) return r.with_value(false);
	for (tref s : statements)
		if ((!tau::get(s).child_is(tau::wff_always)
			&& !tau::get(s).child_is(tau::wff_sometimes))
			|| reads_other_steps(tau::trim2(s)))
				return r.with_value(false);
	// the step of the traces that is the step start of the run, and the
	// first one that the alternatives play
	const int_t read_back = get_deepest_lookback<node>(clause);
	const int_t first = read_back + std::max(read_back,
		get_deepest_lookback<node>(played));
	const int_t first_played = first + played_from - start;
	auto moved = [&](tref fm) {
		return pwr_moved_in_time<node>(fm, first - start); };
	const auto played_then = moved(played), here_then = moved(here);
	if (!played_then || !here_then) return r.with_value(false);
	auto at = [](int_t step) {
		return tau::get_num(static_cast<uint64_t>(step)); };
	auto from = [&at](int_t step) {
		return step <= 0 ? tau::_T() : tau::build_wff_ctn_gteq(
			tau::get(tau::ctnvar, "t"), at(step));
	};
	// @p fm as it reads @p by steps earlier; its fixed steps stay
	auto earlier = [](tref fm, int_t by) {
		return shift_time_constraints<node>(shift_io_vars_in_fm<node>(fm,
			tau::get(fm).select_top(is_child<node, tau::io_var>), by), by);
	};
	trefs asked;
	tref fm;
	{
		use_hooks_guard<node> hooks_off(false);
		trefs steps;
		for (int_t i = 0; i <= read_back; ++i)
			steps.push_back(tau::build_wff_imply(from(first_played + i),
				earlier(*played_then, i)));
		tref played_there = tau::build_wff_and(steps);
		for (tref s : statements) {
			const auto body = moved(tau::trim2(s));
			if (!body) return r.with_value(false);
			tref where = tau::get(s).child_is(tau::wff_always)
				? tau::build_wff_and(from(first), *here_then)
				: tau::build_wff_ctn_eq(tau::get(tau::ctnvar, "t"),
					at(std::max(first_played, first
						+ get_deepest_lookback<node>(*body))));
			asked.push_back(tau::build_wff_imply(
				tau::build_wff_and(where, played_there), *body));
		}
		// the inputs are read as outputs: under universally read inputs,
		// a clause that differs from the specification only for some
		// input values would count as implied
		fm = inputs_as_outputs<node>(tau::build_wff_always(
			tau::build_wff_and(asked)));
	}
	return is_tau_impl<node>(tau::_T(), fm);
}

// Whether the alternatives @p alts keep the update clause @p clause by themselves
// from step @p start on, after every past: pwr_each_step_meets, or, for one
// alternative where a past operator stands on either side, the two texts from
// @p start on (compared_after_every_past). A past operator reads every step
// before, which no question about one step holds, and an update with one that is
// given twice would make the rules longer each time.
template <NodeType node>
result<bool> pwr_rules_keep(const trefs& alts, tref clause,
	const int_t start, const int_t played_from, tref by)
{
	using tau = tree<node>;
	if (alts.size() != 1 || (!has_past_operators<node>(clause)
		&& !has_past_operators<node>(alts.front())))
			return pwr_each_step_meets<node>(alts, clause, start,
				played_from, by);
	auto [rules, asked, past] = compared_after_every_past<node>(
		alts.front(), clause, start);
	tref implication;
	{
		use_hooks_guard<node> hooks_off(false);
		if (past) rules = tau::build_wff_and(rules, past);
		// under universally read inputs, a clause that differs from the
		// rules only for some input values would count as implied
		implication = inputs_as_outputs<node>(
			tau::build_wff_imply(rules, asked));
	}
	return is_tau_impl<node>(tau::_T(), implication);
}

// The operator, the list of alternatives and what is open:
// docs/design/revision.md.
/** @internal @copydoc interpreter::pointwise_revision @endinternal */
template <NodeType node>
result<std::optional<htrefs>> interpreter<node>::pointwise_revision(
	const htrefs& alts_in, tref update, const int_t start_time,
	bool check_goals, tref* revised_clause, const int_t aw_warm_up,
	bool step_guards, bool* own_steps,
	std::optional<std::vector<rules_given_way>>* by_rule)
{
	const bool cut_at_own_steps = !own_steps || *own_steps;
	if (own_steps) *own_steps = false;
	// the update clause the returned alternatives are revised by
	auto revised_by = [&](tref c) {
		if (revised_clause) *revised_clause = c;
	};
	revised_by(nullptr);
	bool_carrier_scope<node> carrier(bool_carrier_);
	result<std::optional<htrefs>> r;
	LOG_TRACE << "pointwise_revision/alts_in: " << LOG_VAL(alts_in);
	LOG_TRACE << "pointwise_revision/update: " << LOG_FM(update);
	LOG_TRACE << "pointwise_revision/start_time: " << start_time;
	LOG_TRACE << "pointwise_revision/aw_warm_up: " << aw_warm_up;
	// Split any temporally disjunctive alternative into adjacent
	// alternatives, so each carries a single temporal clause. This
	// dissolves the old first-clause-only handling of disjunctive specs --
	// preference among the pieces of a split alternative
	// is arbitrary but fixed. The alternatives are NOT run through the
	// temporal spec normalizer: an alternative only needs to be viable
	// for cooperating inputs (step() falls through to the next one
	// otherwise), while the temporal normalizer decides universal
	// executability over all inputs and would collapse exactly the
	// conditional alternatives the factored revision exists to keep.
	// Nested-temporal content (U/R/W/S/T operators) lies outside the
	// always/sometimes decomposition this factored revision performs --
	// feeding it through anyway made the U-of-U revision diverge (the
	// clause loop can neither classify nor discharge the nested untils).
	// Delegate such pairs to the full temporal algorithm
	// (pointwise_revision_temporal), one alternative at a
	// time; its single revised formula becomes that alternative.
	// A temporal operator below a negation (a formula the normalizer left
	// as written) lies outside that decomposition too: it is no always or
	// sometimes statement of its clause, and the clause loop would read it
	// as one. The full temporal algorithm keeps the update whole.
	auto has_nested_temporal = [](tref f) {
		if (!temporal_layer_is_positive<node>(f)) return true;
		return tree<node>::get(f).find_top([](tref m) {
			const auto& t = tree<node>::get(m);
			if (!t.is(tree<node>::wff) || !t.has_child())
				return false;
			const auto nt = t[0].value.nt;
			return nt == tree<node>::wff_until
			    || nt == tree<node>::wff_release
			    || nt == tree<node>::wff_weak_until
			    || nt == tree<node>::wff_since
			    || nt == tree<node>::wff_trigger;
		}) != nullptr;
	};
	{
		bool nested = has_nested_temporal(update);
		if (!nested) for (const htref& h : alts_in)
			if (has_nested_temporal(h->get())) {
				nested = true;
				break;
			}
		if (nested) {
			LOG_DEBUG << "Nested temporal operators: each alternative "
				"is revised by the full temporal algorithm";
			trefs out;
			// The checks ask from the clause's always warm-up, as the
			// factored path below does: a fixed read of the update
			// must not conflict at a step the always part never plays.
			for (const htref& h : alts_in) {
				TAU_TRY(tref rev, pointwise_revision_temporal<node>(
					h->get(), update, start_time, aw_warm_up));
				if (!rev) return r.with_error(code::internal_error,
					"temporal revision produced no formula");
				if (tau::get(rev).equals_F()) {
					LOG_DEBUG << "Alternative revised to F, dropped: "
						<< LOG_FM(h->get());
					continue;
				}
				out.push_back(rev);
			}
			if (out.empty())
				return r.with_assert_check_value(std::nullopt);
			// Same dedupe and cap as the factored path below.
			auto finalized = r.merge_take(finalize_alternatives(out));
			if (!finalized) return r;
			LOG_TRACE << "pointwise_revision/finalized: "
				<< LOG_VAL(*finalized);
			revised_by(update);
			return r.with_assert_check_value(
				std::optional<htrefs>(std::move(*finalized)));
		}
	}

	trefs alts;
	// the paths of alts_in as they are, for an update that changes nothing
	trefs unchanged;
	// Per path, the alternative of alts_in it is a path of: the part plays
	// its first alternative that solves, by any of its paths
	// (first_solvable_alternative).
	std::vector<size_t> alt_group;
	for (size_t g = 0; g < alts_in.size(); ++g)
		for (tref c : expression_paths<node>(alts_in[g]->get())) {
			if (!tau::get(c).equals_F()) unchanged.push_back(c);
			// a rule for a step that is over asks nothing more, and
			// alternatives that differ in such rules only are one
			c = pwr_without_past_constraints<node>(c, start_time);
			if (tau::get(c).equals_F() || std::any_of(
				alts.begin(), alts.end(), [&](tref e) {
					return tau::subtree_equals(e, c); }))
						continue;
			alts.push_back(c);
			alt_group.push_back(g);
		}
	auto to_htrefs = [](const trefs& v) {
		htrefs r;
		r.reserve(v.size());
		for (tref f : v) r.push_back(tree<node>::geth(f));
		return r;
	};
	TAU_TRY(update, normalizer_keeping_parts<node>(update));
	LOG_DEBUG << "Update normalized: " << LOG_FM(update);
	// If the update is T, nothing changes
	if (tau::get(update).equals_T()) {
		LOG_DEBUG << "The update is T: the alternatives stay unchanged";
		revised_by(update);
		return r.with_assert_check_value(std::optional<htrefs>(to_htrefs(unchanged)));
	}
	// One satisfiability memo per factored revision — the clause,
	// sometimes-conjunction and gate checks repeat identical hash-consed
	// (formula, start_time) queries, each a subprocess on temporal
	// content (see pointwise_revision.h for the delegated-path twin).
	pwr_sat_memo memo;
	for (tref clause : expression_paths<node>(update)) {
		tref upd_always = pwr_always_part<node>(clause);
		trefs upd_sometime = pwr_statements<node>(clause,
			tau::wff_sometimes);

		// Check if the update by itself is sat from current time point onwards
		// taking the memory into account
		TAU_TRY(bool clause_sat, pwr_memo_sat<node>(clause,
			start_time, &memo, aw_warm_up));
		if (!clause_sat) {
			LOG_DEBUG << "Update clause unsat from step " << start_time
				<< ", skipped: " << LOG_FM(clause);
			continue;
		}
		LOG_DEBUG << "Update clause to revise with: " << LOG_FM(clause);

		// An update already implied by the running spec is a no-op;
		// conjoining it anyway re-embeds it verbatim and feeds the
		// per-update growth. First the implication read
		// off the formulas: it needs no solver, and it is the only one
		// asked on arithmetic content.
		bool spec_implies_clause =
			pwr_always_parts_imply<node>(alts, clause);
		if (!spec_implies_clause
			&& std::ranges::none_of(alts, [](tref alt) {
				tref aw = pwr_always_part<node>(alt);
				return aw && pwr_contains_arith_content<node>(aw); })
			&& !pwr_contains_arith_content<node>(clause)) {
			auto impl = pwr_rules_keep<node>(alts, clause,
				start_time, std::max<int_t>(start_time,
					formula_time_point));
			if (impl.has_value()) {
				spec_implies_clause = impl.value();
				r.merge(std::move(impl));
			} else {
				append_rejected_candidate(r, "the implication used to skip "
					"an unchanged revision could not be checked",
					hidden_free_text<node>(clause), std::move(impl).report());
			}
		}
		// @p body as it is asked at the step the update takes effect at,
		// after the values played.
		auto at_first_step = [&](tref body) -> tref {
			body = decide_time_constraints<node>(body, start_time);
			subtree_map<node, tref> played;
			for (tref v : tau::get(body).select_top(
				is_child<node, tau::io_var>))
			{
				if (is_io_initial<node>(v)) continue;
				const int_t back = get_io_var_shift<node>(v);
				if (back > 0 && back <= start_time) played.emplace(v,
					io_var_read_at<node>(v,
						tau::get_integer(start_time - back)));
			}
			if (!played.empty())
				body = rewriter::replace<node>(body, played);
			return with_played_values(tau::reget(body));
		};
		// Whether some values of the steps before leave each always body of
		// @p list without a solution at a step where the update has one: at
		// its first step the values played, at a later one any values.
		// The run may reach none by itself, but a later update can take it
		// there, and this one still holds then. Its first step is asked for
		// itself, as a statement sent again is written with a later start,
		// `[t <= 2] || ...`, and asks nothing there.
		auto update_outlasts = [&](const trefs& list) -> result<bool> {
			result<bool> r;
			if (!step_guards || !upd_always || !upd_sometime.empty())
				return r.with_value(false);
			trefs others;
			for (tref e : list) {
				tref aw = pwr_always_part<node>(e);
				if (!aw || tau::subtree_equals(aw, upd_always))
					return r.with_value(false);
				others.push_back(tau::trim2(aw));
			}
			if (others.empty()) return r.with_value(false);
			for (const bool first : { false, true }) {
				auto asked = [&](tref body) {
					return pwr_exists_current_outputs<node>(first
						? at_first_step(body)
						: pwr_asked_from<node>(body, start_time + 1)); };
				trefs solve;
				for (tref body : others) {
					TAU_TRY(tref s, asked(body));
					solve.push_back(s);
				}
				TAU_TRY(tref mine, asked(tau::trim2(upd_always)));
				if (!pwr_has_no_solution<node>(build_wff_and<node>(mine,
					build_wff_neg<node>(tau::build_wff_or(solve)))))
						return r.with_value(true);
			}
			return r.with_value(false);
		};
		if (spec_implies_clause) {
			LOG_DEBUG << "Every step of the alternatives meets the update "
				"clause: they stay unchanged";
			TAU_TRY(bool outlasts, update_outlasts(unchanged));
			if (outlasts) unchanged.push_back(clause);
			revised_by(clause);
			return r.with_assert_check_value(
				std::optional<htrefs>(to_htrefs(unchanged)));
		}

		// TODO: call type inference algorithm in order to unify
		// types between current spec and update

		// Decompose each alternative into its always body and its
		// sometimes clauses.
		const size_t n = alts.size();
		trefs bodies(n, nullptr);
		std::vector<trefs> alt_sometimes(n);
		// The bodies that give way at the steps the update names, as they
		// are asked at every step: a caller that decides each alternative
		// as a whole tries them first.
		trefs whole(n, nullptr);
		bool any_always = false;
		for (size_t i = 0; i < n; ++i) {
			if (tref aw = pwr_always_part<node>(alts[i]); aw)
			{
				// A step the alternative fixes is asked at that step, as
				// one the run chooses: the alternative and the guard
				// after it (guard_entry) have to agree on where it solves.
				bodies[i] = step_guards ? pwr_fixed_at_their_step<node>(
					tau::trim2(aw), start_time) : tau::trim2(aw);
				any_always = true;
			}
			alt_sometimes[i] = pwr_statements<node>(alts[i],
				tau::wff_sometimes);
		}

		// Conjoin an alternative's own sometimes clauses when they
		// remain sat with it. Otherwise keep each one, in order, that
		// remains sat with the ones kept before it, and drop the rest
		// (the accumulated spec's eventualities give way to the
		// update, one at a time).
		auto with_spec_sometimes = [&](tref base,
			const trefs& sts) -> result<tref> {
			result<tref> r;
			if (sts.empty()) return r.with_value(base);
			tref with = build_wff_and<node>(base,
				build_wff_and<node>(sts));
			if (!check_goals) return r.with_value(with);
			TAU_TRY(bool sat, pwr_memo_sat<node>(with,
				start_time, &memo, aw_warm_up));
			if (sat || sts.size() == 1)
				return r.with_value(sat ? with : base);
			// Not all together: each goal is kept, in the order
			// of the alternative, when it remains satisfiable
			// with the ones kept before it, so a goal the update
			// rules out does not take the others with it.
			tref kept = base;
			for (tref st : sts) {
				tref cand = build_wff_and<node>(kept, st);
				TAU_TRY(bool ok, pwr_memo_sat<node>(cand,
					start_time, &memo, aw_warm_up));
				if (ok) kept = cand;
				else LOG_DEBUG << "Goal dropped, unsatisfiable "
					"with the revised alternative: "
					<< LOG_FM(st);
			}
			return r.with_value(kept);
		};

		trefs new_alts;
		if (!any_always) {
			LOG_DEBUG << "No alternative has an always part: the update "
				"clause replaces them, keeping their sometimes clauses";
			// No alternative carries an always part: the update
			// clause replaces the always-free spec, keeping each
			// alternative's sometimes clauses where possible.
			if (n == 0) new_alts.push_back(clause);
			for (size_t i = 0; i < n; ++i) {
				TAU_TRY(tref alt, with_spec_sometimes(
					clause, alt_sometimes[i]));
				new_alts.push_back(alt);
			}
		} else {
			// Each alternative's always body and the update's keep the
			// step they are written at: both hold at every step from the
			// one the update takes effect at, reading the steps before
			// it as the run played them (revised_step_).
			tref u_body = upd_always
				? tau::trim2(upd_always) : nullptr;
			// the bodies before the update joins them: their step
			// outputs are the ones the step chooses
			// (pwr_exists_current_outputs)
			const trefs own_bodies = bodies;
			// A part that defines its outputs one after the other is
			// revised rule by rule: what the update does not speak of
			// holds on, reading what the update made of the rest.
			if (revision_by_rule && n == 1 && bodies[0] && u_body
				&& alt_sometimes[0].empty() && upd_sometime.empty())
			{
				TAU_TRY(auto ruled, revise_rule_by_rule<node>(bodies[0],
					u_body, start_time, written_rules_fm()));
				tref all = ruled.body
					? build_wff_always<node>(ruled.body) : nullptr;
				bool plays = false;
				if (all) {
					TAU_TRY(plays, pwr_memo_sat<node>(all, start_time,
						&memo, aw_warm_up));
				}
				if (plays) {
					trefs ruled_alts;
					if (ruled.whole_first) {
						TAU_TRY(tref whole, normalize_non_temp<node>(
							build_wff_and<node>(bodies[0], u_body)));
						whole = build_wff_always<node>(whole);
						TAU_TRY(bool alive, is_tau_formula_sat<node>(
							inputs_as_outputs<node>(whole), start_time,
							false, aw_warm_up));
						if (alive) ruled_alts.push_back(whole);
					}
					ruled_alts.push_back(all);
					LOG_DEBUG << "The part is revised rule by rule: "
						<< LOG_FM(all);
					TAU_TRY(htrefs kept, finalize_alternatives(
						ruled_alts));
					if (by_rule) *by_rule = std::move(ruled.given);
					revised_by(clause);
					return r.with_assert_check_value(
						std::optional<htrefs>(std::move(kept)));
				}
			}
			// the alternatives that leave some steps to the next one
			// (pwr_free_where_named)
			std::vector<bool> leaves_steps(n, false);
			for (size_t i = 0; i < n; ++i) {
				if (!bodies[i]) {
					bodies[i] = u_body;
					continue;
				}
				// the update repeats the clauses it shares with
				// the spec: each is kept once
				// (at the steps the update names, only where the
				// body holds with it: pwr_free_where_named; at every
				// step when a program keeps it so, as a run can play
				// for a step ahead)
				if (u_body) {
					bool waits = false, own = step_guards && cut_at_own_steps;
					// a caller that decides each alternative as a whole
					// hands in all parts as one
					bool freed = step_guards;
					auto by_steps = step_guards
						? pwr_free_where_named<node>(bodies[i], u_body,
							start_time, true, i + 1 < n, &waits, &own)
						: pwr_by_groups<node>(bodies[i], u_body,
							[&](tref phi, tref psi) {
								bool here = cut_at_own_steps;
								auto k = pwr_free_where_named<node>(phi,
									psi, start_time, false, false,
									nullptr, &here);
								if (k.has_value() && !tau::subtree_equals(
									k.value(), phi))
										freed = true, own = own || here;
								return k;
							});
					if (own && own_steps) *own_steps = true;
					TAU_TRY(tref kept, std::move(by_steps));
					if (!freed) kept = bodies[i];
					leaves_steps[i] = waits;
					if (!tau::subtree_equals(kept, bodies[i])) {
						TAU_TRY(tref all, normalize_non_temp<node>(
							drop_repeated_conjuncts<node>(
								build_wff_and<node>(bodies[i], u_body))));
						if (step_guards) {
							TAU_TRY(bool plays, alternative_plays_(
								build_wff_and<node>(
									build_wff_always<node>(all),
									build_wff_and<node>(upd_sometime)),
								clause, aw_warm_up));
							if (plays) kept = bodies[i];
						} else whole[i] = all;
					}
					bodies[i] = drop_repeated_conjuncts<node>(
						build_wff_and<node>(kept, u_body));
				}
				// Pointwise (non-temporal) simplification
				// only; see the note on the alternative
				// flattening above.
				TAU_TRY(bodies[i], normalize_non_temp<node>(bodies[i]));
			}
			// Gate: is the plain conjunction of the update with
			// the part -- one always over the disjunction of the
			// bodies -- satisfiable?
			trefs live_bodies;
			for (tref b : bodies)
				if (b && !tau::get(b).equals_F())
					live_bodies.push_back(b);
			tref gate = build_wff_and<node>(build_wff_always<node>(
				tau::build_wff_or(live_bodies)),
				build_wff_and<node>(upd_sometime));
			TAU_TRY(bool plain_ok, pwr_memo_sat<node>(gate,
				start_time, &memo, aw_warm_up));
			LOG_DEBUG << "Gate, the update with the spec bodies, is "
				<< (plain_ok ? "sat: " : "unsat: ") << LOG_FM(gate);
			if (!plain_ok && !upd_always) {
				// Without an always part in the update there
				// is no weaker always to fall back on; the
				// accumulated spec is discarded.
				TAU_TRY(tref normalized,
					normalize_with_temp_simp<node>(clause));
				r.warning("the update contradicts the running "
					"specification and has no always part: it "
					"replaces the specification");
				revised_by(clause);
				return r.with_assert_check_value(
					std::optional<htrefs>(to_htrefs({ normalized })));
			}
			// Iterated revision, the operator at every step:
			// phi * psi = psi && ((ex o. phi && psi) -> phi). The
			// part plays its first alternative that solves, so at a
			// step the spec phi that the update psi revises is that
			// alternative A: the revision plays A && psi where that
			// solves, and psi alone where A solves but A && psi does
			// not, never a later alternative && psi there (which
			// kept an earlier update where it no longer held, or
			// dropped one that still held). So the alternatives
			// revised from A are followed by the guard "psi where A
			// solves" (psi && ex o. A, the outputs of A's step bound,
			// pwr_exists_current_outputs), before those revised from
			// the next alternative. Where no alternative solves, psi
			// alone plays (the gate below appends it; without it the
			// last guard plays there). Guards that add nothing are
			// dropped after the list is built (prune_revision below).
			// guard_entry[g]: the guard after the alternatives of
			// group g, nullptr for none
			std::vector<bool> is_guard;
			// the guard last built says where the alternative does not
			// fit; and whether one that no run keeps to for ever is in
			// the list, which needs the update alone after it
			bool narrowed = false, guard_for_steps = false;
			auto guard_entry = [&](size_t g) -> result<tref> {
				narrowed = false;
				result<tref> r;
				// a caller that decides each alternative as a whole
				// (the data game) takes no guard: see step_guards
				if (!u_body || !step_guards) return r.with_value(nullptr);
				trefs solves;
				for (size_t j = 0; j < n; ++j) {
					if (alt_group[j] != g) continue;
					if (!own_bodies[j]) {
						// no always part: it solves at every step
						solves = { tau::_T() };
						break;
					}
					TAU_TRY(tref s, pwr_exists_current_outputs<node>(
						own_bodies[j]));
					solves.push_back(s);
				}
				if (solves.empty()) return r.with_value(nullptr);
				// at every step, also where only the solver sees it: the
				// guard is the update alone then
				if (pwr_has_no_solution<node>(build_wff_neg<node>(
					tau::build_wff_or(solves)))) solves = { tau::_T() };
				TAU_TRY(tref body, normalize_non_temp<node>(
					drop_repeated_conjuncts<node>(build_wff_and<node>(
						tau::build_wff_or(solves), u_body))));
				// A conjunct that reads earlier outputs alone is where
				// the alternative solves, a condition; played, the guard
				// would ask it as a demand on the next output
				// (at_last_steps_read). Read as "and the two do not fit"
				// too, it leaves no step at which the update is silent.
				trefs conjuncts;
				::idni::tau_lang::gather_top_conjuncts<node>(body,
					conjuncts);
				if (upd_sometime.empty() && std::ranges::any_of(conjuncts,
					[](tref c) { return past_lookback<node>(c) > 0; }))
				{
					trefs fit;
					for (size_t j = 0; j < n; ++j) {
						if (alt_group[j] != g || !own_bodies[j]
							|| tau::get(bodies[j]).equals_F()) continue;
						TAU_TRY(tref f, pwr_exists_current_outputs<node>(
							bodies[j]));
						fit.push_back(f);
					}
					if (!fit.empty()) {
						TAU_TRY(body, normalize_non_temp<node>(
							build_wff_and<node>(body, build_wff_neg<node>(
								tau::build_wff_or(fit)))));
						narrowed = true;
					}
				}
				if (tau::get(body).equals_F())
					return r.with_value(nullptr);
				LOG_DEBUG << "The update where alternative " << g
					<< " solves but not with it: " << LOG_FM(body);
				return r.with_value(build_wff_and<node>(
					build_wff_always<node>(body),
					build_wff_and<node>(upd_sometime)));
			};
			auto push_guard = [&](size_t g) -> result<bool> {
				result<bool> r;
				TAU_TRY(tref guard, guard_entry(g));
				if (!guard) return r.with_value(false);
				auto live = is_tau_formula_sat<node>(
					inputs_as_outputs<node>(guard), start_time, false,
					aw_warm_up);
				if (!live.has_value()) {
					r.append(std::move(live).report());
					demote_errors_with_code(r.report(), code::unsat);
					if (r.has_error()) return r;
					return r.with_error(code::internal_error,
						"the check whether the update has an execution "
						"where an alternative solves failed without an "
						"error of its own");
				}
				const bool alive = live.value();
				r.merge(std::move(live));
				if (!alive && narrowed) guard_for_steps = true;
				if (alive || narrowed) {
					is_guard.resize(new_alts.size(), false);
					new_alts.push_back(guard);
					is_guard.push_back(true);
				}
				return r.with_value(alive || narrowed);
			};
			// The list stays bounded: an entry no step can reach is
			// dropped (finalize_alternatives drops the dead ones and the
			// repeated ones). Each rule drops only entries whose
			// dropping plays no step otherwise:
			// - with the update alone last, a guard after the last
			//   conjunction plays the update alone where the update
			//   alone would;
			// - after a guard that is the update alone (its alternative
			//   solves at every step), no entry is reached: each one
			//   implies the update;
			// - when every entry is an always body that reads its own
			//   step only (pwr_reads_its_step_only), an entry is played
			//   exactly where `ex o.` of its body holds and no earlier
			//   one's does, so one whose `ex o.` implies the
			//   disjunction of the earlier ones' is never played;
			// - in such a list, an entry adds nothing when the next one
			//   contains it and allows nothing more where the entry
			//   solves: the next one is then played there with the same
			//   solutions. What a list plays at a step is all that a
			//   later update reads of it, so nothing is lost after one
			//   either. A rule that says what an output is for every input
			//   so takes the place of the one before it, whose list would
			//   grow with each replacement. (An entry that looks back is
			//   played by its continuation, which keeps to the states it
			//   can go on from: there the entry can add something.)
			auto prune_revision = [&](const trefs& in,
				const std::vector<bool>& guard, bool alone_last)
				-> result<trefs>
			{
				result<trefs> r;
				std::vector<bool> keep(in.size(), true);
				if (alone_last && in.size() > 1) {
					size_t last_conj = in.size();
					for (size_t k = 0; k + 1 < in.size(); ++k)
						if (!guard[k]) last_conj = k;
					for (size_t k = 0; k + 1 < in.size(); ++k)
						if (guard[k] && (last_conj == in.size()
							|| k > last_conj)) keep[k] = false;
				}
				TAU_TRY(tref psi_only, normalize_non_temp<node>(u_body));
				for (size_t k = 0; k < in.size(); ++k) {
					if (!keep[k] || !guard[k]) continue;
					tref aw = pwr_always_part<node>(in[k]);
					if (!aw || !tau::subtree_equals(tau::trim2(aw),
						psi_only)) continue;
					LOG_DEBUG << "The update alone where every "
						"alternative solves: no later entry is "
						"reached: " << LOG_FM(in[k]);
					for (size_t j = k + 1; j < in.size(); ++j)
						keep[j] = false;
					break;
				}
				bool step_only = true;
				for (size_t k = 0; step_only && k < in.size(); ++k) {
					if (!keep[k]) continue;
					tref aw = pwr_always_part<node>(in[k]);
					step_only = aw && pwr_statements<node>(in[k],
						tau::wff_sometimes).empty()
						&& pwr_reads_its_step_only<node>(
							tau::trim2(aw));
				}
				if (step_only) {
					tref reach = nullptr;
					for (size_t k = 0; k < in.size(); ++k) {
						if (!keep[k]) continue;
						auto e = pwr_exists_current_outputs<node>(
							tau::trim2(pwr_always_part<node>(in[k])));
						if (!e.has_value()) break;
						tref ek = e.value();
						if (reach) {
							if (pwr_has_no_solution<node>(
								build_wff_and<node>(ek,
									build_wff_neg<node>(reach))))
							{
								LOG_DEBUG << "Revised alternative "
									"never reached, an earlier one "
									"solves wherever it does: "
									<< LOG_FM(in[k]);
								keep[k] = false;
								continue;
							}
							auto joined = normalize_non_temp<node>(
								build_wff_or<node>(reach, ek));
							if (!joined.has_value()) break;
							reach = joined.value();
						} else reach = ek;
					}
					tref next = nullptr;
					for (size_t k = in.size(); k-- > 0;) {
						if (!keep[k]) continue;
						tref body = tau::trim2(
							pwr_always_part<node>(in[k]));
						if (next && pwr_has_no_solution<node>(
							build_wff_and<node>(body,
								build_wff_neg<node>(next))))
						{
							TAU_TRY(tref solves,
								pwr_exists_current_outputs<node>(body));
							if (pwr_has_no_solution<node>(
								build_wff_and<node>(solves,
									build_wff_and<node>(next,
										build_wff_neg<node>(body)))))
							{
								LOG_DEBUG << "Revised alternative that "
									"adds nothing to the next one: "
									<< LOG_FM(in[k]);
								keep[k] = false;
								continue;
							}
						}
						next = body;
					}
				}
				trefs out;
				for (size_t k = 0; k < in.size(); ++k)
					if (keep[k]) out.push_back(in[k]);
				return r.with_value(std::move(out));
			};
			for (size_t i = 0; i < n; ++i) {
				if (i > 0 && alt_group[i] != alt_group[i - 1]) {
					auto pushed = push_guard(alt_group[i - 1]);
					if (!pushed.has_value()) {
						r.append(std::move(pushed).report());
						return r;
					}
					r.merge(std::move(pushed));
				}
				is_guard.resize(new_alts.size(), false);
				// Alternative without an always part under an
				// always-free update: it contributes no
				// conjoined body; the clause itself takes its
				// place.
				if (!bodies[i]) {
					TAU_TRY(tref alt,
						with_spec_sometimes(clause,
							alt_sometimes[i]));
					new_alts.push_back(alt);
					continue;
				}
				for (tref body : { whole[i], bodies[i] }) {
					// Dead alternative: the conjunction with the
					// update is pointwise unsatisfiable.
					if (!body || tau::get(body).equals_F()) continue;
					tref alt = build_wff_and<node>(
						build_wff_always<node>(body),
						build_wff_and<node>(upd_sometime));
					// Also dead, where a caller decides each alternative
					// as a whole or a goal is asked, when no input
					// sequence lets it hold over time (each step
					// solvable, the run not): a step would pick it while
					// it still solves one and then switch, and the next
					// alternative could put the goal off. One that needs
					// the inputs' cooperation stays, as the preferred
					// choice at the steps where they cooperate, and so
					// does one that leaves some steps to the next
					// alternative, which holds the update there. Where
					// each step picks its alternative (step_guards) one
					// with no such sequence stays too, unless the update
					// alone asks as much wherever it solves: the operator
					// keeps the body at each step where the two fit, and
					// the guard after it plays the update alone.
					if (!leaves_steps[i] || !upd_sometime.empty()
						|| !alt_sometimes[i].empty())
					{
						auto live = is_tau_formula_sat<node>(
							inputs_as_outputs<node>(alt), start_time,
							false, aw_warm_up);
						if (!live.has_value()) {
							r.append(std::move(live).report());
							demote_errors_with_code(r.report(), code::unsat);
							if (r.has_error()) return r;
							// a failed check carries the error of its
							// cause, a nested unsat aside
							return r.with_error(code::internal_error,
								"the check whether the alternative has an "
								"execution failed without an error of its "
								"own");
						}
						bool alive = live.value();
						r.merge(std::move(live));
						bool keeps_steps = false;
						if (!alive && step_guards && u_body
							&& upd_sometime.empty()
							&& alt_sometimes[i].empty())
						{
							TAU_TRY(tref fits,
								pwr_exists_current_outputs<node>(body));
							keeps_steps = !pwr_has_no_solution<node>(
								build_wff_and<node>(u_body,
									build_wff_and<node>(fits,
										build_wff_neg<node>(body))));
						}
						if (!alive && !keeps_steps) {
							LOG_DEBUG << "Alternative with no execution "
								"under any input dropped: " << LOG_FM(alt);
							continue;
						}
					}
					TAU_TRY(tref alt_kept,
						with_spec_sometimes(alt, alt_sometimes[i]));
					new_alts.push_back(alt_kept);
				}
			}
			is_guard.resize(new_alts.size(), false);
			// The one alternative the gate found satisfiable, which reads
			// no step played before the update, has a solution at every
			// step: no step reaches a guard after it.
			auto reads_no_played_step = [&](tref body) {
				for (tref v : tau::get(body).select_top(
					is_child<node, tau::io_var>))
						if (is_io_initial<node>(v)
							? get_io_time_point<node>(v) < start_time
							: get_io_var_shift<node>(v) != 0)
								return false;
				return true;
			};
			const bool always_solves = plain_ok && n == 1
				&& new_alts.size() == 1 && bodies[0]
				&& reads_no_played_step(bodies[0]);
			if (n > 0 && !always_solves) {
				auto pushed = push_guard(alt_group[n - 1]);
				if (!pushed.has_value()) {
					r.append(std::move(pushed).report());
					return r;
				}
				r.merge(std::move(pushed));
			}
			is_guard.resize(new_alts.size(), false);
			bool alone_last = !plain_ok || guard_for_steps;
			if (!alone_last && !always_solves) {
				TAU_TRY(alone_last, update_outlasts(new_alts));
			}
			if (alone_last) {
				// I1: instead of embedding the guarded
				// ¬∃outs.(S∧U) ∨ (S∧U) disjunction -- which
				// copies the whole accumulated spec into the
				// stored formula and doubles it per update --
				// the update clause is appended as a
				// last-resort alternative. step() trying the
				// alternatives in order implements the guard
				// operationally: the update-only alternative
				// fires exactly when no stronger alternative
				// has a solution at the current time point,
				// so the guard formula (and its embedded spec
				// copy) is never built at all.
				LOG_DEBUG << "The update clause is appended as the "
					"last-resort alternative";
				new_alts.push_back(clause);
				is_guard.push_back(false);
			}
			if (u_body) {
				is_guard.resize(new_alts.size(), false);
				TAU_TRY(new_alts, prune_revision(new_alts, is_guard,
					alone_last));
			}
		}
		auto final_alts = r.merge_take(finalize_alternatives(new_alts));
		if (!final_alts) return r;
		if (final_alts->empty()) continue;
		LOG_DEBUG << "Revised alternatives: " << LOG_VAL(*final_alts);
		// An update that names steps only says nothing about the steps after
		// them, so a part that is left with it alone has lost its rules. The data
		// game (no step_guards) may still take another candidate.
		if (step_guards && any_always && upd_always
			&& final_alts->size() == 1
			&& tau::subtree_equals(final_alts->front()->get(), clause))
		{
			trefs asked;
			::idni::tau_lang::gather_top_conjuncts<node>(
				tau::trim2(upd_always), asked);
			if (std::ranges::all_of(asked, [](tref c) {
				return is_fact_of_steps<node>(c) || !tau::get(c)
					.find_top(is_child<node, tau::io_var>); }))
				r.warning("the update contradicts the running "
					"specification and speaks of single steps "
					"and goals only: it replaces the "
					"specification");
		}
		revised_by(clause);
		return r.with_assert_check_value(
			std::optional<htrefs>(std::move(*final_alts)));
	}
	// No update clause yields a satisfiable revision
	LOG_DEBUG << "No update clause yields a satisfiable revision";
	return r.with_assert_check_value(std::nullopt);
}

/** @internal @copydoc interpreter::finalize_alternatives @endinternal */
template <NodeType node>
result<htrefs> interpreter<node>::finalize_alternatives(const trefs& alts) {
	result<htrefs> r;
	// Drop dead alternatives and duplicates (keeping the earliest,
	// i.e. strongest, position).
	trefs result;
	for (tref d : alts) {
		if (tau::get(d).equals_F()) continue;
		bool dup = false;
		for (tref prev : result)
			if (tau::subtree_equals(prev, d)) {
				dup = true;
				break;
			}
		if (!dup) result.push_back(d);
	}
	// Every preference tier is kept: no number of alternatives drops one,
	// since a dropped tier makes the run play another program. The time
	// and memory limits bound what keeping them costs.
	htrefs kept;
	kept.reserve(result.size());
	for (tref f : result) kept.push_back(tree<node>::geth(f));
	return r.with_value(std::move(kept));
}

// ── current_spec ──────────────────────────────────────────────────────────────

// The spec a run the data game plays keeps in its provider @p p, which has
// no spec partition: the conjunction of the parts' specs for a
// compositional run; nullptr when @p p keeps none.
template <NodeType node>
static tref provider_spec_fm(const std::shared_ptr<step_provider<node>>& p) {
	if (auto dg = std::dynamic_pointer_cast<
		data_game_step_provider<node>>(p); dg && dg->spec)
			return dg->spec->get();
	if (auto comp = std::dynamic_pointer_cast<
		composite_step_provider<node>>(p); comp)
	{
		trefs parts;
		for (const auto& part : comp->parts)
			if (part->spec) parts.push_back(part->spec->get());
		if (!parts.empty()) return build_wff_and<node>(parts);
	}
	return nullptr;
}

// @p fm with each start that a marker keeps (pin_written_warm_ups) said by a time
// constraint: the marker is a stream of Tau, which no text may name.
template <NodeType node>
static tref with_starts_written(tref fm) {
	using tau = tree<node>;
	subtree_map<node, tref> said;
	for (tref s : tau::get(fm).select_top(is_child_temporal_quantifier<node>))
	{
		tref shown = without_warm_up_marker<node>(s, 0);
		if (shown == s) continue;
		if (tau::get(s).child_is(tau::wff_always)) {
			int_t start = 0;
			for (tref v : tau::get(s).select_top(
				is_child<node, tau::io_var>))
					if (get_var_name<node>(v) == "o__warmup"
						&& !is_io_initial<node>(v))
							start = std::max<int_t>(start,
								get_io_var_shift<node>(v));
			shown = tau::build_wff_always(tau::build_wff_or(
				tau::build_wff_ctn_lt(tau::get(tau::ctnvar, "t"),
					tau::get_num(static_cast<size_t>(start))),
				tau::trim2(shown)));
		}
		said.emplace(s, shown);
	}
	return said.empty() ? fm : rewriter::replace<node>(fm, said);
}

/** @internal @copydoc interpreter::current_spec_fm @endinternal */
template <NodeType node>
tref interpreter<node>::current_spec_fm() const {
	// A data game keeps the specification in the provider. Its
	// partition is empty and would serialize as true.
	if (original_spec.empty())
		if (tref fm = provider_spec_fm<node>(provider_)) return fm;
	return spec_partition_fm(original_spec);
}

/** @internal @copydoc interpreter::current_spec @endinternal */
template <NodeType node>
std::string interpreter<node>::current_spec() const {
	// The running spec is the conjunction of all spec partition entries,
	// re-wrapped in always() (the `unsqueeze_always` invariant). This
	// matches what `update()` produces when it reports the post-revision
	// spec to the log.
	// The running spec substitutes the values played at its fixed steps
	// at every step, as the `this` stream quotes it; a fixed step the run
	// has played is reported with its value, not as still open.
	// The text is for the user and reads back: it prints the types its
	// text needs (print_read_back_types_scope), set once the formula is
	// built, as building it may order by the untyped text.
	// A specification that reads a hidden stream or a hidden choice of a
	// compiled union or complement (its last choices as constants again)
	// shows as `this` shows it (spec_as_shown): as written, or why it has
	// no exact written form; never a hidden name.
	if (written_spec_) {
		const tref given = with_played_values(
			with_starts_written<node>(written_spec_->get()));
		print_read_back_types_scope read_back;
		return TAU_TO_STR(given);
	}
	if (original_spec.empty()) {
		if (tref fm = provider_spec_fm<node>(provider_)) {
			if (reads_hidden<node>(with_choices_written(fm)))
				return shown_spec_text(fm);
			const tref played = with_played_values(fm);
			print_read_back_types_scope read_back;
			return TAU_TO_STR(played);
		}
		return "T.";
	}
	// IN-M2: a multi-alternative part is executed as its first solvable
	// alternative, so once a step has chosen, report the chosen ones.
	const tref chosen = chosen_spec_fm();
	if (reads_hidden<node>(with_choices_written(chosen)))
		return shown_spec_text(chosen);
	if (!choice_parts_.empty()) {
		// a part of several alternatives shows the chosen one
		auto spec = original_spec;
		for (size_t i = 0; i < spec.size(); ++i)
			if (spec[i].first.size() > 1 && i < chosen_alt_.size()
				&& step_spec.size() == spec.size()
				&& chosen_alt_[i] < spec[i].first.size())
					spec[i].first = { spec[i].first[chosen_alt_[i]] };
		print_read_back_types_scope read_back;
		return text_with_choices_(std::move(spec), ubt_ctn, {},
			[&](tref fm) {
				return unsqueeze_always(with_played_values(fm)); });
	}
	tref combined = unsqueeze_always(with_played_values(chosen));
	print_read_back_types_scope read_back;
	return TAU_TO_STR(combined);
}

/** @internal @copydoc interpreter::solves_at_step_ @endinternal */
template <NodeType node>
result<std::optional<bool>> interpreter<node>::solves_at_step_(tref fm,
	std::vector<std::pair<tref, report>>& probes)
{
	result<std::optional<bool>> r;
	bool gave_up = false;
	// The substitution commutes with path enumeration, and
	// enumerating the raw formula's paths first multiplies the
	// path count by the absolute run prefix that memory already
	// decides (GitHub #115).
	TAU_TRY(tref at_t, update_to_time_point(fm, formula_time_point));
	TAU_TRY(at_t, syntactic_formula_simplification<node>(
		rewriter::replace<node>(at_t, memory)));
	if (!mentions_ltl_state_var<node>(at_t)) {
		subtree_map<node, tref> propagated;
		TAU_TRY(at_t, propagate_step_definitions<node>(at_t, propagated));
	}
	// Probe each path; a failed probe only rules out this alternative.
	for (tref path : expression_paths<node>(at_t)) {
		auto normalized = normalize_non_temp<node>(path);
		if (!normalized.has_value()) {
			gave_up = true;
			probes.emplace_back(path, std::move(normalized).report());
			continue;
		}
		tref normed = normalized.value();
		r.merge(std::move(normalized));
		auto sol = solution_with_max_update(normed);
		if (sol.has_value()) {
			r.merge(std::move(sol));
			return r.with_value(std::optional<bool>(true));
		}
		if (!report_refutes(sol.report())) gave_up = true;
		probes.emplace_back(path, std::move(sol).report());
	}
	return r.with_value(gave_up ? std::nullopt : std::optional<bool>(false));
}

/** @internal @copydoc interpreter::whole_by_step_ @endinternal */
template <NodeType node>
result<std::vector<pwr_written_rules::whole>> interpreter<node>::whole_by_step_(
	const std::vector<pwr_stretch>& stretches)
{
	using whole = pwr_written_rules::whole;
	result<std::vector<whole>> r;
	std::vector<whole> later_first;
	// what step t is asked so that the rules hold from t + 1 on
	htref next = tau::geth(tau::_T());
	// the first step of the stretch at hand; its statement can start later,
	// at the first step it can look back from, and nothing is asked before
	int_t started = 0;
	auto add = [&](tref form, int_t from, int_t to) -> result<void> {
		result<void> r;
		whole one{ tau::geth(form), {}, from, to };
		// Each reads one step less, and the last none.
		while (time_budget_exhausted().empty()) {
			TAU_TRY(form, pwr_go_on_after<node>(form));
			if (!tau::get(form).find_top(is_child<node, tau::io_var>))
				break;
			one.go_on.push_back(tau::geth(form));
		}
		// one that ran out of time may be wrong
		if (!time_budget_exhausted().empty()) return r.with_value();
		next = one.go_on.empty() ? tau::geth(tau::_T()) : one.go_on.front();
		later_first.push_back(std::move(one));
		return r.with_value();
	};
	auto ask = [&](const auto& question, tref about) {
		auto asked = pwr_within_budget<node>(question);
		if (!asked) return;
		if (asked->has_value()) r.merge(std::move(*asked));
		else append_rejected_candidate(r, "what the rules of an update ask "
			"of the step before was not found", TAU_TO_STR(about),
			std::move(*asked).report());
	};
	const pwr_stretch& last = stretches.back();
	if (!tau::get(last.rules->get()).equals_T()) ask([&]() -> result<void> {
		result<void> r;
		tref clause = build_wff_always<node>(last.rules->get());
		const std::set<std::string> outputs = output_names_of<node>(clause);
		const int_t lookback = always_lookback_of_clause<node>(clause);
		fixpoint_trace_scope quiet(false);
		TAU_TRY(tref form, get_executable_spec(clause, 0, nullptr, lookback));
		// a stream the form adds has no value to read here
		if (!std::ranges::includes(outputs, output_names_of<node>(form)))
			return r.with_value();
		started = std::max(last.from, lookback);
		TAU_TRY_VOID(add(form, started, last.to));
		return r.with_value();
	}, last.rules->get());
	// Before the last stretch, each step from its end back: the rules there, and
	// what the step after it needs.
	if (stretches.size() > 1) ask([&]() -> result<void> {
		result<void> r;
		for (size_t i = stretches.size() - 1; i-- > 0; ) {
			const pwr_stretch& stretch = stretches[i];
			if (started > stretch.to + 1) return r.with_value();
			const tref rules = stretch.rules->get();
			started = std::max(stretch.from,
				always_lookback_of_clause<node>(
					build_wff_always<node>(rules)));
			for (int_t step = stretch.to; step >= started; --step) {
				TAU_TRY(tref form, normalize_non_temp<node>(
					tau::build_wff_and(rules, next->get())));
				// the rules cannot hold here whatever was played
				if (tau::get(form).equals_F()) return r.with_value();
				bool same = false;
				if (step < stretch.to) {
					TAU_TRY(same, are_nso_equivalent<node>(form,
						later_first.back().form->get()));
				}
				if (!time_budget_exhausted().empty())
					return r.with_value();
				if (same) {
					// and so at each step of the stretch before
					later_first.back().from = started;
					break;
				}
				TAU_TRY_VOID(add(form, step, step));
				if (!time_budget_exhausted().empty())
					return r.with_value();
			}
		}
		return r.with_value();
	}, stretches.front().rules->get());
	std::erase_if(later_first, [](const whole& one) {
		return one.go_on.empty(); });
	std::ranges::reverse(later_first);
	return r.with_value(std::move(later_first));
}

/** @internal @copydoc interpreter::ask_updates_whole_ @endinternal */
template <NodeType node>
result<void> interpreter<node>::ask_updates_whole_(pwr_later_rules& later,
	const std::vector<std::set<std::string>>& parts,
	const std::set<std::string>& by_age)
{
	result<void> r;
	if (later.rules.empty() && by_age.empty()) return r.with_value();
	constexpr int_t no_end = std::numeric_limits<int_t>::max();
	// the last text that asks something of a later step
	const size_t asks_later = later.rules.empty() ? 0
		: later.rules.back().age;
	const size_t oldest = by_age.empty() ? asks_later
		: written_rules_.size() - 1;
	std::vector<pwr_later_rules::rule> in_order;
	auto next = later.rules.begin();
	// The parts of the texts before the one at hand, the newest first, and per
	// number of steps when each of them holds for so long for certain
	// (pwr_held_part). What a text says beside its rules is a part without
	// rules, which never does.
	std::vector<pwr_rules_part> newer;
	std::map<int_t, std::vector<htref>> hold;
	for (size_t age = 0; age <= oldest; ++age) {
		pwr_written_rules& w = written_rules_[age];
		pwr_rules_part beside{ {}, w.others, age };
		std::vector<pwr_rules_part> own = pwr_parts_of_rules<node>(w,
			&beside.outputs);
		// each with the rules it is made of
		std::vector<std::pair<const pwr_written_rules::whole*,
			const pwr_rules_part*>> wholes;
		if (w.update || !by_age.empty()) {
			// the outputs an older text asks something of, or can
			std::set<std::string> older;
			for (const pwr_later_rules::rule& rule : later.rules)
				if (rule.age > age) {
					const auto& of = later.outputs[rule.group];
					older.insert(of.begin(), of.end());
				}
			for (size_t k = age + 1; k < asks_later; ++k)
				if (const pwr_written_rules& o = written_rules_[k];
					o.update) older.insert(
						o.outputs.begin(), o.outputs.end());
			const pwr_rules_part asked_before{ {}, older, age };
			for (const pwr_rules_part& p : own) {
				if (!p.meets(by_age) && (!w.update
					|| std::ranges::none_of(parts, [&](const auto& part) {
						return p.meets(part)
							&& asked_before.meets(part); }))) continue;
				auto made = w.as_one.find(p.outputs);
				if (made == w.as_one.end()) {
					TAU_TRY(auto by_step, whole_by_step_(
						pwr_stretches<node>(build_wff_and<node>(
							p.rules), time_point + 1)));
					made = w.as_one.emplace(p.outputs,
						std::move(by_step)).first;
				}
				for (const auto& one : made->second)
					wholes.emplace_back(&one, &p);
			}
		}
		for (const auto& [form, made_of] : wholes) {
			const pwr_written_rules::whole& one = *form;
			const trefs& its_rules = made_of->rules;
			const bool aged = made_of->meets(by_age);
			std::set<std::string> outputs;
			for (size_t k = 0; k < one.go_on.size(); ++k) {
				const int_t steps = static_cast<int_t>(k) + 1;
				const int_t from = std::max(int_t{0}, one.from - steps);
				const int_t to = one.to == no_end ? no_end
					: one.to - steps;
				if (to < time_point) continue;
				const tref go_on = one.go_on[k]->get();
				// what is asked, in the text's own place and after all
				// rules, and what the first is asked for beside
				tref asked = go_on, where = nullptr, last = nullptr;
				std::vector<htref>& certain = hold[steps];
				auto can_be_certain = [&](size_t n) {
					return !tau::get(certain[n]->get()).equals_F(); };
				auto held_at = [&](const std::vector<size_t>& positions) {
					std::vector<pwr_held_part> held;
					for (size_t n : positions) held.push_back(
						{ newer[n], certain[n]->get() });
					return held;
				};
				while (certain.size() < newer.size()) {
					const pwr_rules_part& part = newer[certain.size()];
					const auto against = pwr_parts_that_meet(newer,
						part.outputs, [&](size_t n) {
							return newer[n].age < part.age; });
					// one that no newer text speaks against holds, as the
					// update was accepted
					const bool alone = against.empty();
					const bool open = !part.rules.empty() && !alone
						&& std::ranges::all_of(against, can_be_certain);
					certain.push_back(tau::geth(alone
						&& !part.rules.empty() ? tau::_T() : tau::_F()));
					if (!open) continue;
					auto holds = pwr_within_budget<node>([&]() {
						return pwr_part_holds<node>(part,
							held_at(against), steps); });
					if (!holds) continue;
					if (!holds->has_value()) {
						append_rejected_candidate(r, "whether the rules "
							"of an update hold beside the newer ones "
							"was not found", TAU_TO_STR(
							build_wff_and<node>(part.rules)),
							std::move(*holds).report());
						continue;
					}
					certain.back() = tau::geth(holds->value());
					r.merge(std::move(*holds));
				}
				const auto meeting = held_at(pwr_parts_that_meet(newer,
					output_names_of<node>(one.form->get()),
					can_be_certain));
				if (!meeting.empty()) {
					// null where it was not found
					auto found = [&](const auto& question) -> tref {
						auto answer = pwr_within_budget<node>(question);
						if (!answer) return nullptr;
						if (!answer->has_value()) {
							append_rejected_candidate(r, "whether an "
								"update can go on beside the newer "
								"ones was not found", TAU_TO_STR(go_on),
								std::move(*answer).report());
							return nullptr;
						}
						tref fm = answer->value();
						r.merge(std::move(*answer));
						return fm;
					};
					tref beside = found([&]() {
						return pwr_go_on_beside<node>(go_on,
							one.form->get(), steps, meeting); });
					if (aged) {
						last = beside;
						where = found([&]() {
							return pwr_go_on_beside<node>(go_on,
								build_wff_and<node>(its_rules),
								steps, meeting); });
						// never where that cannot help
						if (!where || tau::get(where).equals_F())
							asked = nullptr;
						else if (tau::subtree_equals(where, go_on))
							where = nullptr;
					} else asked = beside;
				}
				auto ask = [&](tref fm, bool after_all) {
					std::set<std::string> speaks
						= output_names_of<node>(fm);
					if (speaks.empty()) return;
					outputs.merge(speaks);
					LOG_DEBUG << "Asked from step " << from
						<< (to == no_end ? " on"
							: " to " + std::to_string(to))
						<< (after_all ? ", after all rules" : "")
						<< ", so that an update goes on " << steps
						<< " steps later: " << LOG_FM(fm);
					in_order.push_back({ tau::geth(fm), age,
						later.values.size(), from, to,
						where && !after_all ? tau::geth(where)
							: htref(), after_all });
				};
				if (asked) ask(asked, false);
				if (last && !(asked && tau::subtree_equals(last, asked)))
					ask(last, true);
			}
			if (outputs.empty()) continue;
			later.values.emplace_back();
			later.outputs.push_back(std::move(outputs));
		}
		for (; next != later.rules.end() && next->age == age; ++next)
			in_order.push_back(std::move(*next));
		for (pwr_rules_part& part : own) {
			part.age = age;
			newer.push_back(std::move(part));
		}
		if (!beside.outputs.empty()) newer.push_back(std::move(beside));
	}
	later.rules = std::move(in_order);
	return r.with_value();
}

/** @internal @copydoc interpreter::rules_asked_later_ @endinternal */
template <NodeType node>
result<std::span<const size_t>> interpreter<node>::rules_asked_later_(
	size_t part)
{
	result<std::span<const size_t>> r;
	if (written_rules_.empty() || part >= ubt_ctn.size())
		return r.with_value(std::span<const size_t>());
	if (!later_rules_) {
		using later_rules = typename run_revision<node>::later_rules;
		auto later = std::make_shared<later_rules>();
		TAU_TRY(later->all, pwr_rules_asked_later<node>(written_rules_));
		std::set<std::string> updated;
		for (const pwr_written_rules& w : written_rules_)
			if (w.update) updated.insert(w.outputs.begin(),
				w.outputs.end());
		auto meet = [](const std::set<std::string>& a,
			const std::set<std::string>& b)
		{
			return std::ranges::any_of(a, [&](const std::string& n) {
				return b.contains(n); });
		};
		std::vector<std::set<std::string>> asking;
		std::vector<bool> asks;
		for (const htrefs& alts : ubt_ctn) {
			std::set<std::string> outs;
			bool state = false;
			for (const htref& h : alts) {
				outs.merge(output_names_of<node>(h->get()));
				state = state || mentions_ltl_state_var<node>(h->get());
			}
			asks.push_back(!state && meet(outs, updated)
				&& !far_of_(alts));
			if (asks.back()) asking.push_back(outs);
			later->outputs.push_back(std::move(outs));
		}
		std::set<std::string> by_age;
		for (size_t p = 0; p < asks.size(); ++p) {
			later->texts.push_back(asks[p] ? texts_by_age_(p,
				later->outputs[p]) : std::vector<typename later_rules::text>());
			if (!later->texts.back().empty()) by_age.insert(
				later->outputs[p].begin(), later->outputs[p].end());
		}
		TAU_TRY_VOID(ask_updates_whole_(later->all, asking, by_age));
		for (size_t p = 0; p < asks.size(); ++p) {
			std::vector<size_t> asked;
			if (asks[p])
				for (size_t k = 0; k < later->all.rules.size(); ++k)
					if (meet(later->all.outputs[
						later->all.rules[k].group], later->outputs[p]))
							asked.push_back(k);
			for (size_t k : asked)
				LOG_DEBUG << "Asked of part " << later->of_part.size()
					<< " before the last step of a rule: "
					<< LOG_FM(later->all.rules[k].asked->get());
			later->of_part.push_back(std::move(asked));
		}
		later_rules_ = std::move(later);
	}
	return r.with_value(std::span<const size_t>(later_rules_->of_part[part]));
}

/** @internal @copydoc interpreter::texts_by_age_ @endinternal */
template <NodeType node>
std::vector<typename run_revision<node>::later_rules::text>
interpreter<node>::texts_by_age_(size_t part,
	const std::set<std::string>& outs) const
{
	using text = typename run_revision<node>::later_rules::text;
	auto speaks_of_part = [&](const std::set<std::string>& names) {
		return std::ranges::any_of(names, [&](const std::string& n) {
			return outs.contains(n); });
	};
	if (part >= original_spec.size() || ubt_ctn[part].size() < 2
		|| original_spec[part].first.size() != ubt_ctn[part].size())
			return {};
	// How much of the old is kept beside a goal is not a question of age alone.
	for (const htref& alt : original_spec[part].first)
		if (tau::get(alt->get()).find_top(
			is_child<node, tau::wff_sometimes>)) return {};
	std::vector<text> texts;
	bool reads_earlier = false;
	for (size_t age = 0; age < written_rules_.size(); ++age) {
		const pwr_written_rules& w = written_rules_[age];
		if (speaks_of_part(w.others)) return {};
		text of{ age, {} };
		for (const htref& rule : w.rules) {
			if (!speaks_of_part(output_names_of<node>(rule->get())))
				continue;
			if (w.one_of_several) return {};
			for (tref v : tau::get(rule->get()).select_top(
				is_child<node, tau::io_var>))
					reads_earlier = reads_earlier
						|| (tau::get(v).is_output_variable()
							&& !is_io_initial<node>(v)
							&& pwr_steps_after_now<node>(v) < 0);
			of.rules.push_back(rule);
		}
		if (!of.rules.empty()) texts.push_back(std::move(of));
	}
	if (!reads_earlier) return {};
	return texts;
}

/** @internal @copydoc interpreter::newest_first_ @endinternal */
template <NodeType node>
result<tref> interpreter<node>::newest_first_(size_t part, tref chosen,
	size_t& alternative)
{
	result<tref> r;
	TAU_TRY(const std::span<const size_t> of_part, rules_asked_later_(part));
	const std::shared_ptr<const typename run_revision<node>::later_rules> later
		= later_rules_;
	if (!later || part >= later->outputs.size()) return r.with_value(chosen);
	const auto& texts = later->texts[part];
	const bool by_age = !texts.empty();
	std::vector<size_t> asked;
	for (const size_t k : of_part)
		if (const auto& rule = later->all.rules[k];
			rule.from <= time_point && time_point <= rule.to)
				asked.push_back(k);
	if (asked.empty() && !by_age) return r.with_value(chosen);
	const std::set<std::string>& outs = later->outputs[part];
	const trefs& alts = step_spec[part];
	std::vector<std::pair<tref, report>> probes;
	// whether the step has an answer to @p fm; nothing when not decided
	auto solves = [&](tref fm) -> result<std::optional<bool>> {
		result<std::optional<bool>> r;
		auto answer = pwr_within_budget<node>([&]() {
			return solves_at_step_(fm, probes); });
		if (!answer) return r.with_value(std::optional<bool>());
		TAU_TRY(const std::optional<bool> found, std::move(*answer));
		return r.with_value(found);
	};

	// What the texts ask of this step, each formula with its group: that of
	// pwr_later_rules, and for a rule of this step, and for what one text asks
	// of its group by itself, one of its own.
	struct item {
		tref asked;
		size_t group;
		// as pwr_later_rules::rule::where
		tref where = nullptr;
	};
	std::vector<item> items;
	// the group of pwr_later_rules whose later values such a group reads
	std::map<size_t, size_t> values_of;
	auto add = [&](tref rule, size_t group, const htref& where = nullptr)
		-> result<void>
	{
		result<void> r;
		TAU_TRY(tref at_t, tau_lang::update_to_time_point<node>(rule,
			time_point));
		at_t = rewriter::replace<node>(at_t, memory);
		if (tau::get(at_t).equals_T()) return r.with_value();
		tref where_at_t = nullptr;
		if (where) {
			TAU_TRY(where_at_t, tau_lang::update_to_time_point<node>(
				where->get(), time_point));
			where_at_t = rewriter::replace<node>(where_at_t, memory);
		}
		items.push_back({ at_t, group, where_at_t });
		return r.with_value();
	};
	{
		size_t own_group = later->all.values.size();
		auto next = texts.begin();
		auto rules_up_to = [&](size_t age) -> result<void> {
			result<void> r;
			for (; next != texts.end() && next->age <= age; ++next)
				for (const htref& rule : next->rules) {
					// a rule that looks back starts where the step it
					// reads is one of the run
					if (std::ranges::any_of(tau::get(rule->get())
						.select_top(is_child<node, tau::io_var>),
						[&](tref v) {
							return !is_io_initial<node>(v) && time_point
								+ pwr_steps_after_now<node>(v) < 0; }))
									continue;
					TAU_TRY_VOID(add(rule->get(), own_group++));
				}
			return r.with_value();
		};
		// per group and text, the group of what the text asks by itself
		std::map<std::pair<size_t, size_t>, size_t> by_itself;
		std::map<size_t, size_t> texts_of;
		for (const size_t k : asked) {
			const auto& rule = later->all.rules[k];
			if (rule.beside_newer) continue;
			TAU_TRY_VOID(rules_up_to(rule.age));
			size_t group = rule.group;
			if (by_age) {
				const auto [it, fresh] = by_itself.emplace(
					std::pair{ rule.group, rule.age }, own_group);
				if (fresh) {
					values_of.emplace(own_group++, rule.group);
					++texts_of[rule.group];
				}
				group = it->second;
			}
			TAU_TRY_VOID(add(rule.asked->get(), group, rule.where));
		}
		TAU_TRY_VOID(rules_up_to(std::numeric_limits<size_t>::max()));
		// Where texts have no answer together at a later step, the older of
		// them gives way there. Asked before the older rules of this step this
		// would take the step from one that has an answer beside all of them.
		if (by_age) for (const size_t k : asked)
			if (const auto& rule = later->all.rules[k];
				rule.beside_newer || texts_of[rule.group] > 1)
			{
				TAU_TRY_VOID(add(rule.asked->get(), rule.group));
			}
	}

	// The alternatives that can play, and what the step plays so far.
	const size_t end = by_age ? alts.size() : alternative + 1;
	tref plays = chosen;
	auto played_by = [&](size_t j, const trefs& kept) {
		trefs all{ by_age ? alts[j] : chosen };
		all.insert(all.end(), kept.begin(), kept.end());
		return build_wff_and<node>(all);
	};
	// the items that have an answer together, as positions
	std::vector<size_t> kept;
	// what the kept items of each group ask of this step
	std::map<size_t, tref> fits;
	// What this step is asked for with @p more beside the items kept, by group,
	// each of @p more by its stronger formula with @p where. F for a group that
	// has no answer; nothing when that was not found.
	auto fits_with = [&](std::span<const size_t> more, bool where)
		-> result<std::optional<std::map<size_t, tref>>>
	{
		result<std::optional<std::map<size_t, tref>>> r;
		std::map<size_t, trefs> touched;
		for (const size_t k : more) touched[items[k].group];
		for (const size_t k : kept)
			if (auto it = touched.find(items[k].group); it != touched.end())
				it->second.push_back(items[k].asked);
		for (const size_t k : more)
			touched[items[k].group].push_back(where && items[k].where
				? items[k].where : items[k].asked);
		auto with = fits;
		for (const auto& [g, rules] : touched) {
			tref fm = build_wff_and<node>(rules);
			// It chooses the outputs of this step only, those of this
			// part. The values after it are some values, and so is what
			// else is left: an input nothing depended on, which has no
			// value to read, or an output another part plays.
			trefs open;
			const auto of = values_of.find(g);
			if (const size_t values = of == values_of.end() ? g : of->second;
				values < later->all.values.size())
					for (const htref& x : later->all.values[values])
						open.push_back(x->get());
			for (tref v : tau::get(fm).select_top(
				is_child<node, tau::io_var>))
			{
				if (tau::get(v).is_output_variable()
					&& get_io_time_point<node>(v) == time_point
					&& outs.contains(get_var_name<node>(v))) continue;
				if (std::ranges::none_of(open, [&](tref o) {
					return tau::subtree_equals(o, v); }))
						open.push_back(v);
			}
			if (!open.empty()) fm = tau::build_wff_ex_many(open, fm);
			auto normalized = pwr_within_budget<node>([&]() {
				return normalize_non_temp<node>(fm); });
			if (!normalized) return r.with_value(std::nullopt);
			if (!normalized->has_value()) {
				probes.emplace_back(fm, std::move(*normalized).report());
				return r.with_value(std::nullopt);
			}
			fm = normalized->value();
			r.merge(std::move(*normalized));
			with[g] = fm;
			if (tau::get(fm).equals_F()) break;
		}
		return r.with_value(std::move(with));
	};
	// Whether the step has an answer to @p with, what fits_with gave, nothing
	// when that was not decided; and with one what it plays, by which
	// alternative.
	struct played {
		std::optional<bool> found;
		tref step;
		size_t alternative;
	};
	auto play = [&](const std::map<size_t, tref>& with) -> result<played> {
		result<played> r;
		trefs all;
		for (const auto& [_, fm] : with) {
			if (tau::get(fm).equals_F()) return r.with_value(
				played{ false, plays, alternative });
			if (!tau::get(fm).equals_T()) all.push_back(fm);
		}
		if (all.empty()) return r.with_value(
			played{ true, plays, alternative });
		std::optional<bool> found = false;
		for (size_t j = alternative; j < end; ++j) {
			tref step = played_by(j, all);
			TAU_TRY(const std::optional<bool> answer, solves(step));
			if (answer && *answer)
				return r.with_value(played{ true, step, j });
			if (!answer) found = std::nullopt;
		}
		return r.with_value(played{ found, plays, alternative });
	};
	// Whether the step has an answer to @p more beside the items kept, which
	// they then join; nothing when that was not decided. An alternative that
	// has none with the items kept has none with more of them.
	auto join = [&](std::span<const size_t> more)
		-> result<std::optional<bool>>
	{
		result<std::optional<bool>> r;
		const bool where = std::ranges::any_of(more, [&](size_t k) {
			return items[k].where != nullptr; });
		// with the stronger formulas first: they have an answer only where
		// the others have
		for (const bool stronger : { true, false }) {
			if (stronger && !where) continue;
			TAU_TRY(auto with, fits_with(more, stronger));
			if (!with) return r.with_value(std::nullopt);
			TAU_TRY(const played answer, play(*with));
			if (!answer.found || !*answer.found)
				return r.with_value(answer.found);
			if (stronger) continue;
			plays = answer.step;
			alternative = answer.alternative;
			fits = std::move(*with);
		}
		kept.insert(kept.end(), more.begin(), more.end());
		return r.with_value(std::optional<bool>(true));
	};
	// Asks for @p some, in their order: all at once, and where that has no
	// answer one half after the other, so that each rule is kept that has an
	// answer with the ones kept before it. With @p refuted it is known that
	// they have none together. Whether all of them were kept.
	std::function<result<bool>(std::span<const size_t>, bool)> ask
		= [&](std::span<const size_t> some, bool refuted) -> result<bool>
	{
		result<bool> r;
		std::optional<bool> together = false;
		if (!refuted) {
			TAU_TRY(together, join(some));
			if (together && *together) return r.with_value(true);
		}
		if (some.size() == 1) {
			tref rule = items[some.front()].asked;
			if (!together) r.warning("whether this step can prepare for a "
				"rule that is asked at the next steps could not be "
				"decided: it goes on without, and the rule may give way "
				"there (value=" + truncate_for_message(TAU_TO_STR(rule))
				+ ")");
			LOG_DEBUG << "Step " << time_point << ": gives way: "
				<< LOG_FM(rule);
			return r.with_value(false);
		}
		const size_t half = some.size() / 2;
		TAU_TRY(const bool first, ask(some.first(half), false));
		// what is kept of the first half can be less than was asked for with
		// the second one
		const bool all_of_it = first && std::ranges::none_of(
			some.first(half), [&](size_t k) {
				return items[k].where != nullptr; });
		TAU_TRY([[maybe_unused]] const bool second, ask(some.subspan(half),
			all_of_it && together.has_value()));
		return r.with_value(false);
	};
	if (!items.empty()) {
		std::vector<size_t> all(items.size());
		std::iota(all.begin(), all.end(), size_t{0});
		TAU_TRY([[maybe_unused]] const bool all_kept, ask(all, false));
	}
	for (auto& [candidate, rep] : probes)
		append_rejected_candidate(r, "what the rules ask has no answer at "
			"this step", TAU_TO_STR(candidate), std::move(rep));
	LOG_DEBUG << "Step " << time_point << ", part " << part << ": alternative "
		<< alternative << " with " << kept.size() << " of " << items.size()
		<< " questions of the texts: " << LOG_FM(plays);
	return r.with_value(plays);
}

/** @internal @copydoc interpreter::first_solvable_alternative @endinternal */
template <NodeType node>
result<std::optional<size_t>> interpreter<node>::first_solvable_alternative(
	size_t part)
{
	result<std::optional<size_t>> r;
	if (part >= step_spec.size()) return r.with_assert_check_value(std::nullopt);
	const trefs& part_alts = step_spec[part];
	// One report per rejected probe, kept with the path it was tried on.
	// A probe is a rejected candidate only once some alternative solves;
	// when none does, the probes' reports are the genuine reason and
	// stay errors.
	std::vector<std::pair<tref, report>> probe_diag;
	// A probe that gave up leaves its alternative undecided: a later one
	// is not taken in its place, and no alternative is refuted.
	auto fold_undecided = [&]() {
		for (auto& [candidate, rep] : probe_diag) {
			append_rejected_candidate(r, "the alternative's probe path "
				"did not solve", TAU_TO_STR(candidate), std::move(rep),
				false);
		}
		demote_errors_with_code(r.report(), code::unsat);
		return last_error_code(r.report()).value_or(code::solver_error);
	};
	for (size_t alt_idx = 0; alt_idx < part_alts.size(); ++alt_idx) {
		TAU_TRY(const std::optional<bool> solves,
			solves_at_step_(part_alts[alt_idx], probe_diag));
		if (!solves) {
			const code failed = fold_undecided();
			return r.with_error(failed, "whether an alternative of the "
				"specification part solves under the current memory "
				"could not be decided");
		}
		if (!*solves) continue;
		LOG_DEBUG << "Part " << part << ": alternative " << alt_idx
			<< " solves under the current memory: "
			<< LOG_FM(part_alts[alt_idx]);
		for (auto& [candidate, rep] : probe_diag) {
			append_rejected_candidate(r, "the alternative's probe path "
				"did not solve", TAU_TO_STR(candidate), std::move(rep));
		}
		return r.with_assert_check_value(alt_idx);
	}
	// No kept alternative solves, and the weaker ones that could not be
	// normalized at this warm-up step (get_ubt_ctn_at) are undecided.
	if (part < step_spec_cut_.size() && step_spec_cut_[part]) {
		r.append(report(*step_spec_cut_[part]));
		const code failed = fold_undecided();
		return r.with_error(failed, "whether an alternative of the "
			"specification part solves under the current memory "
			"could not be decided");
	}
	for (auto& [candidate, rep] : probe_diag) {
		append_rejected_candidate(r, "the alternative's probe path "
			"did not solve", TAU_TO_STR(candidate), std::move(rep), false);
	}
	return r.with_assert_check_error(code::unsat,
		"no alternative of the specification part solves under the "
		"current memory");
}

/** @internal @copydoc interpreter::executed_spec_fm @endinternal */
template <NodeType node>
result<tref> interpreter<node>::executed_spec_fm(bool use_memory,
	solvable_picks* picks)
{
	result<tref> r;
	// the strategy of a run of the data game plays its provider's spec
	if (original_spec.empty())
		if (tref fm = provider_spec_fm<node>(provider_))
			return r.with_assert_check_value(fm);
	if (!use_memory) return r.with_assert_check_value(chosen_spec_fm());
	// Parts are parallel between original_spec (alternatives) and
	// step_spec/ubt_ctn (their continuations, same order): a chosen
	// continuation index selects the spec alternative it came from.
	const bool aligned = step_spec.size() == original_spec.size();
	trefs part_fms;
	part_fms.reserve(original_spec.size());
	if (picks) picks->assign(original_spec.size(), std::nullopt);
	for (size_t i = 0; i < original_spec.size(); ++i) {
		const htrefs& alts = original_spec[i].first;
		std::optional<size_t> pick;
		if (alts.size() > 1 && aligned) {
			auto pick_r = first_solvable_alternative(i);
			pick = pick_r.has_value() ? pick_r.value() : std::nullopt;
			// Kept with its report, so that a caller that replays the
			// probe finds the report it would have got from probing.
			if (picks && pick)
				(*picks)[i] = solvable_pick{*pick, pick_r.report()};
			// Falling back to the disjunction below is this
			// call's own accepted answer for an unsolvable part,
			// so the probe's report rides along demoted into r.
			report rep = std::move(pick_r).report();
			rep.demote_errors_to_warnings();
			r.append(std::move(rep));
			if (pick && *pick < step_spec[i].size()) {
				TAU_TRY([[maybe_unused]] tref played, newest_first_(
					i, step_spec[i][*pick], *pick));
			}
		}
		if (pick && *pick < alts.size())
			part_fms.push_back(alts[*pick]->get());
		else part_fms.push_back(part_alts_fm<node>(alts));
	}
	return r.with_assert_check_value(tau::build_wff_and(part_fms));
}

// The use_memory=false arm of executed_spec_fm: reads chosen_alt_ only, so
// it is const and current_spec() const needs no const_cast to reach it.
template <NodeType node>
tref interpreter<node>::chosen_spec_fm() const {
	const bool aligned = step_spec.size() == original_spec.size();
	trefs part_fms;
	part_fms.reserve(original_spec.size());
	for (size_t i = 0; i < original_spec.size(); ++i) {
		const htrefs& alts = original_spec[i].first;
		std::optional<size_t> pick;
		if (alts.size() > 1 && aligned && i < chosen_alt_.size())
			pick = chosen_alt_[i];
		if (pick && *pick < alts.size())
			part_fms.push_back(alts[*pick]->get());
		else part_fms.push_back(part_alts_fm<node>(alts));
	}
	return tau::build_wff_and(part_fms);
}

/** @internal @copydoc interpreter::with_played_values @endinternal */
template <NodeType node>
tref interpreter<node>::with_played_values(tref fm) const {
	if (!fm) return fm;
	subtree_map<node, tref> played;
	// select_top does not enter a `{ }` block, whose steps are its own
	for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>)) {
		if (!is_io_initial<node>(v)) continue;
		const int_t pos = get_io_time_point<node>(v);
		// of time_point, memory holds the inputs the step has read
		if (pos > time_point) continue;
		tref key = tau::get(tau::bf, v);
		if (auto it = memory.find(key); it != memory.end())
			played.emplace(key, it->second);
		else if (tref x = history_.value(get_var_name<node>(v),
			tau::get(v).get_ba_type(), tau::get(v).is_input_variable(),
			pos)) played.emplace(key, x);
	}
	if (!played.empty()) fm = rewriter::replace<node>(fm, played);
	// The constants at the values the run chose, also inside its `{ }`
	// blocks, as every input is read (read_input_constants): a revision
	// stores its parts with them, the spec as first built keeps their
	// names, and the quote must not depend on whether a revision ran.
	// Not a hidden choice constant of a compiled union or complement: its
	// value is the program's choice, which the run plays with and no shown
	// or compared specification holds (with_choices_written put it back
	// as a constant, and this_as_written takes the union over it).
	assignment<node> chosen;
	for (const auto& [c, v] : constants_) {
		tref u = tau::get(c->get()).find_top(is_uconst<node>);
		if (u && is_hidden_choice_constant_name(tau::get(u).get_string()))
			continue;
		chosen.emplace(c->get(), v->get());
	}
	return read_chosen_constants_deep<node>(fm, chosen);
}

// ── reset ─────────────────────────────────────────────────────────────────────

/** @internal @copydoc interpreter::reset @endinternal */
template <NodeType node>
result<void> interpreter<node>::reset() {
	bool_carrier_scope<node> carrier(bool_carrier_);
	run_session_scope<node> session(ctx);
	// The warm-up of a strategy with state that a revision started is
	// fixed at the revision step (plan_data_game_update): from step 0 the
	// G body would read a state the machine never took. Nothing changes.
	if (strategy_start_ > 0) {
		result<void> refused;
		return refused.with_error(code::unsupported_operation,
			"reset cannot restart the strategy with state that a "
			"revision started at step " + std::to_string(strategy_start_)
			+ "; the run is left as it is");
	}
	auto clear_snapshot = [&]() {
		memory.clear();
		history_.clear();
		past_carry_.clear();
		// the revised specification is the one the run starts with
		given_.reset();
		time_point = 0;
		formula_time_point = 0;
		revision_start_ = -1;
		final_system = false;
		step_spec.clear();
		step_spec_cut_.clear();
		// The step-spec memo remembers the time point step_spec was built
		// for; with time_point back at 0 a stale memo of 0 would make the
		// next calculate_initial_spec return early on the EMPTY step_spec,
		// and the "complete outputs" fallback would then emit default-zero
		// outputs that poison every lookback read.
		step_spec_time_point_ = -1;
		announced_step_ = -1;
		chosen_alt_.clear();
		last_outputs_.clear();
		// These are made for the steps after the one they were made at.
		later_rules_.reset();
		for (pwr_written_rules& w : written_rules_) w.as_one.clear();
		// The run starts again: every goal counts from step 0.
		goal_records_.clear();
		part_goal_start_.clear();
		part_steps_.clear();
		stream_since_.clear();
		far_fold_memory_.clear();
		// what an attempt a limit unwound left of its own
		far_only_notes_ = report{};
		far_head_error_ = false;
		far_attempting_ = false;
		// A run that stopped because the step-by-step build of a far part
		// failed starts again on the step-by-step path alone: its parts
		// keep their executables, equivalent to that build, with no walk.
		// A run that did not stop keeps its registered parts: they are in
		// ubt_ctn from the new step 0 on.
		if (demote_failure_) {
			expand_far_parts_(ubt_ctn, far_runs_);
			demote_failure_.reset();
			far_timed_out_ = false;
			far_runs_.clear();
		}
	};
	using game_provider = data_game_step_provider<node>;
	using composite = composite_step_provider<node>;
	using game_ptr = std::shared_ptr<game_provider>;
	game_ptr restart;
	std::optional<typename game_provider::safety_encoding> encoding;
	// Prepare a revised strategy before changing the current snapshot.
	// A part that already starts at step zero can wait until commit.
	auto prepare = [&](const game_ptr& game, tref fm) {
		restart = std::make_shared<game_provider>(game->strategy, fm);
		encoding = restart->reset_from_start(true);
	};
	if (auto game = std::dynamic_pointer_cast<game_provider>(provider_);
		game && game->needs_restart())
		prepare(game, game->spec->get());
	else if (auto group = std::dynamic_pointer_cast<composite>(provider_)) {
		auto parts = group->parts;
		for (auto& part : parts) {
			if (!part->needs_restart()) continue;
			prepare(part, part->spec->get());
			if (encoding) {
				// A safety partition runs in the interpreter, never inside
				// one part. Rebuild the conjunction so every other output
				// group still contributes its obligations.
				if (parts.size() > 1) {
					prepare(part, provider_spec_fm<node>(provider_));
					if (!encoding && restart->unsolved_after_reset) {
						result<void> r;
						r.append(std::move(restart->reset_report));
						// a strategy too large to execute says so
						const std::string too_large =
							restart->unrealizable_after_reset ? std::string{}
							: encoding_too_large_message(r.report());
						return r.with_error(restart->unrealizable_after_reset
							? code::unsat : last_error_code(r.report())
								.value_or(code::solver_error),
							"cannot restart the revised output groups "
							"together" + (too_large.empty() ? std::string{}
								: ": " + too_large));
					}
				}
				break;
			}
			part = std::move(restart);
		}
		if (!restart) {
			for (size_t j = 0; j < parts.size(); ++j)
				if (parts[j] == group->parts[j]) parts[j]->reset();
			group->parts = std::move(parts);
		}
	} else if (provider_) provider_->reset();
	if (restart) {
		if (encoding) {
			// Synthesis gave an executable safety formula instead of a
			// strategy. The file positions and revision count still belong
			// to this run. Only the state used to execute it changes.
			result<void> r;
			r.append(std::move(restart->reset_report));
			auto& [safety, solution, anchors] = *encoding;
			// measured before and after its normalization, as
			// make_interpreter measures the encoding it runs
			const size_t states = solution ? solution->aut.num_states : 0;
			if (solution && encoding_too_large<node>(safety, states,
				"before the normalization the interpreter makes of it"))
					return r.with_error(code::out_of_range, "the "
						"revised specification cannot be executed after "
						"reset: " + ::idni::tau_lang::
							strategy_too_large_message());
			TAU_TRY(tref normalized, normalizer<node>(safety));
			if (solution && encoding_too_large<node>(normalized, states,
				"in the normal form the interpreter runs"))
					return r.with_error(code::out_of_range, "the "
						"revised specification cannot be executed after "
						"reset: " + ::idni::tau_lang::
							strategy_too_large_message());
			std::vector<std::pair<tref, report>> failures;
			for (tref clause : expression_paths<node>(normalized)) {
				bool rejected = false;
				auto prepared = prepare_safety_clause(clause, ctx,
					constants_, solution, anchors, rejected);
				if (rejected) {
					failures.emplace_back(clause, std::move(prepared).report());
					continue;
				}
				TAU_TRY(auto state, std::move(prepared));
				for (auto& [candidate, rep] : failures)
					append_rejected_candidate(r, "the safety clause has no "
						"executable continuation", TAU_TO_STR(candidate),
						std::move(rep));
				clear_snapshot();
				ubt_ctn = std::move(state.ubt_ctn);
				// its parts are built anew, none played by a body
				body_played_.clear();
				part_ages_.clear();
				written_rules_.clear();
				later_rules_.reset();
				far_runs_ = std::move(state.far_runs_);
				own_step_ctns_ = std::move(state.own_step_ctns_);
				original_spec = std::move(state.original_spec);
				output_partition = std::move(state.output_partition);
				memory = std::move(state.memory);
				cached_solution = std::move(state.cached_solution);
				cached_solution_stale_ = false;
				since_aux_anchor_ = std::move(state.since_aux_anchor_);
				provider_ = std::make_shared<solve_step_provider<node>>();
				least_lookback = state.least_lookback;
				compute_lookback_and_initial();
				return r.with_value();
			}
			for (auto& failure : failures) r.append(std::move(failure.second));
			demote_errors_with_code(r.report(), code::unsat);
			return r.with_error(last_error_code(r.report())
				.value_or(code::solver_error), "the safety formula of the "
				"revised specification cannot be executed after reset");
		}
		// the strategy plays the run: no part runs on its walk
		far_runs_.clear();
		if (!restart->unsolved_after_reset) {
			cached_solution.reset();
			if (restart->strategy->view)
				cached_solution = shared_optional<
					ltl_aba_solution<node>>(restart->strategy->view);
		}
		provider_ = std::move(restart);
	}
	clear_snapshot();
	// A new strategy can require a different lookback.
	compute_lookback_and_initial();
	// LA-N3: make_interpreter pre-populated `memory` with the inner-S
	// auxiliary anchors; a reset() that only cleared `memory` lost them.
	return seed_since_aux_bits();
}

/** @internal @copydoc interpreter::seed_aux_lookback_bits @endinternal */
template <NodeType node>
result<void> interpreter<node>::seed_aux_lookback_bits(
	const std::map<std::string, int>& bits)
{
	using tau = tree<node>;
	result<void> r;
	if (bits.empty() || formula_time_point < 1)
		return r.with_value();
	// The carrier type's symbolic true/false, matching build_state_bit_eq
	// and current_state()'s read-side check -- not a numeric constant,
	// which a one-bit carrier normalizes away (see build_state_bit_eq).
	const size_t carrier_tid = get_ba_type_id<node>(
		bool_carrier_type<node>());
	tref bv_one_val  = build_bf_t_type<node>(carrier_tid);
	tref bv_zero_val = build_bf_f_type<node>(carrier_tid);
	// The template variables must be the SPEC'S OWN interned io_var
	// nodes: a freshly parsed `name[t-1]` template can differ structurally
	// from the encoded formula's node (inference context), and then the
	// memory keys derived from it never substitute -- the solver
	// re-chooses the state bits freely at the first step and the state
	// system goes unsat a step later (seen on the qlt F execution,
	// Release). Harvest the lookback occurrences from ubt_ctn instead.
	std::map<std::string, tref> lookback_occ;
	for (const htrefs& part : ubt_ctn) for (const htref& h : part)
		for (tref v : tau::get(h->get()).select_top(
			is_child<node, tau::io_var>)) {
			// v is the `variable` node (transform_io_var's input);
			// the io_var child feeds the name/shift checks.
			tref iov = tau::trim(v);
			const std::string& n = get_var_name<node>(iov);
			if (!bits.contains(n)) continue;
			// Only the lookback ([t-1]) occurrence has the shape
			// transform_io_var expects for the seed key.
			if (is_io_initial<node>(iov)
				|| get_io_var_shift<node>(iov) != 1) continue;
			lookback_occ.emplace(n, v);
		}
	for (const auto& [name, bit] : bits) {
		auto it = lookback_occ.find(name);
		if (it == lookback_occ.end()) {
			// A bit with no shift-(-1) occurrence in the
			// executable spec cannot be seeded: its t = -1 value
			// would be the interpreter's default, not the
			// strategy's initial state, and the run would start
			// in another state. The Mealy encoding mentions every
			// bit at shift -1, so this is a broken contract.
			return r.with_error(code::internal_error,
				"no lookback occurrence of a state bit in the "
				"executable spec, though the Mealy encoding "
				"mentions every state bit at shift -1; the "
				"initial state of the strategy cannot be seeded",
				{{label::name, name}});
		}
		// transform_io_var(name[t-1], formula_time_point)
		// → name[t = formula_time_point - 1]  (= name[t=0])
		// This is the exact key update_to_time_point produces for the
		// lookback var when processing the G body.
		// bf-wrapped, matching the level the step's own solution
		// entries use: a bare variable-level key is shadowed by a
		// later bf-level entry during replace (the whole bf subtree
		// matches first), which let a step-0 solution override the
		// seeds with zeros.
		TAU_TRY(tref mem_key_var, transform_io_var<node>(
			it->second, formula_time_point));
		tref mem_key = tau::get(tau::bf, {mem_key_var});
		memory.emplace(mem_key, bit ? bv_one_val : bv_zero_val);
	}
	return r.with_assert_check_value();
}

/** @internal @copydoc interpreter::seed_since_aux_bits @endinternal */
template <NodeType node>
result<void> interpreter<node>::seed_since_aux_bits() {
	// LA-N3: every S auxiliary is anchored to 0 at the step before the
	// first enforced one — S(-1) = false, and since a T compiles to a
	// negated S, T(-1) = true is the same seed.
	std::map<std::string, int> bits;
	for (const std::string& n : since_aux_anchor_) bits.emplace(n, 0);
	return seed_aux_lookback_bits(bits);
}

// ── current_state ─────────────────────────────────────────────────────────────

/** @internal @copydoc interpreter::current_state @endinternal */
template <NodeType node>
result<size_t> interpreter<node>::current_state() const {
	bool_carrier_scope<node> carrier(bool_carrier_);
	result<size_t> r;
	// A provider playing a Mealy machine itself knows its state.
	if (provider_)
		if (auto q = provider_->strategy_state())
			return r.with_assert_check_value(*q);
	// If the spec needed Mealy synthesis (general LTL with future operators),
	// the strategy state is encoded in auxiliary bits `o__ltl_ms<i>__` that
	// hold it in binary, per `encode_mealy_as_safety`: decode them at the
	// most-recently committed time step.
	if (!cached_solution.has_value()
		|| cached_solution->aut.num_states <= 1) {
		// Pure-safety / pure-past-LTL / single-state strategy: no Mealy
		// state to extract. The interpreter's snapshot identity is
		// fully captured by (time_point, memory) via opaque audit hash;
		// for state ID purposes we report 0 (the only state).
		return r.with_assert_check_value(0);
	}

	const size_t k = cached_solution->aut.num_states;
	// At t=0 (no step yet committed), the encoding leaves the initial
	// state unpinned — any valid code satisfies it, and none is
	// distinguished. Report the HOA-declared initial_state in this case.
	// So too before the first step of a machine a revision started: the
	// state bits before it belong to no step of this machine.
	if (time_point == 0 || (int_t)time_point <= strategy_start_)
		return r.with_assert_check_value(cached_solution->aut.initial_state);

	// Read the bits at the most-recently committed step. `memory` holds
	// the full history; we look up time_point - 1 because time_point has
	// already advanced past the last commit.
	//
	// `mealy_state_literal` in encode_mealy_as_safety reads bit i as 1
	// when `o__ltl_ms<i>__[t]` is the carrier type's one and as 0 for any
	// other value, so the committed value is read the same way here.
	//
	// The bit is read semantically, not by formatting it: a value written as
	// `bf_t` of the carrier type is the one, and a value written as a
	// constant is asked whether it *is* the one. Comparing a serialization
	// against "1" only worked while the carrier's one happened to print that
	// way, which stops being true as soon as the carrier's width changes.
	const int_t lookup_t = time_point - 1;
	const std::vector<std::string> bits =
		::idni::tau_lang::mealy_state_bits(k);
	std::vector<std::optional<bool>> value(bits.size());
	for (const auto& [var, val] : memory) {
		tref trimmed = tau::trim(var);
		const std::string& name = get_var_name<node>(trimmed);
		auto it = std::ranges::find(bits, name);
		if (it == bits.end()) continue;
		// Not every memory entry matching the aux-name
		// pattern is a position-carrying io_var -- get_io_time_point
		// indexes [1][0] unguarded and aborts on any other shape, so
		// verify it first.
		tref ivn = io_var_node<node>(trimmed);
		if (!ivn || tau::get(ivn).children_size() < 2
			|| !tau::get(ivn)[1].has_child()) continue;
		if (get_io_time_point<node>(trimmed) != lookup_t) continue;
		const auto& v = tau::get(tau::trim(val));
		bool one = v.is(tau::bf_t);
		if (!one && v.is_ba_constant()) {
			TAU_TRY(one, node::ba::is_one(v.get_ba_constant()));
		}
		value[static_cast<size_t>(it - bits.begin())] = one;
	}
	// A bit with no value at that step is a broken contract: every step
	// at t >= 1 commits all the state bits, and reading the HOA initial
	// state instead would report a state the run is not in.
	size_t state = 0;
	for (size_t i = 0; i < bits.size(); ++i) {
		if (!value[i]) return r.with_error(code::internal_error,
			"the state bit " + bits[i] + " of the strategy has no "
			"value at time point " + std::to_string(lookup_t)
			+ ", though every committed step holds all state bits");
		if (*value[i]) state |= size_t{1} << i;
	}
	// mealy_valid_state forbids a code of no state at every step
	if (state >= k) return r.with_error(code::internal_error,
		"the state bits of the strategy name no state: code "
		+ std::to_string(state) + " of " + std::to_string(k) + " states");
	return r.with_assert_check_value(state);
}

// ── admissible_outputs ────────────────────────────────────────────────────────

/** @internal @copydoc interpreter::admissible_outputs @endinternal */
template <NodeType node>
result<std::vector<assignment<node>>>
interpreter<node>::admissible_outputs(size_t max_results)
{
	// a give-up on a registered part's formula is redone on the
	// step-by-step executables (far_attempt_)
	return far_attempt_<result<std::vector<assignment<node>>>>(
		[&](bool* demote) {
			return admissible_outputs_attempt_(max_results, demote); });
}

template <NodeType node>
result<std::vector<assignment<node>>>
interpreter<node>::admissible_outputs_attempt_(size_t max_results,
	bool* demote)
{
	bool_carrier_scope<node> carrier(bool_carrier_);
	run_session_scope<node> session(ctx);
	result<std::vector<assignment<node>>> r;
	std::vector<assignment<node>> results;
	// A per-part normalization is a best-effort simplification only (the
	// unnormalized form is a safe fallback). One report per part that
	// failed to normalize, kept with the part it was tried on. Folded
	// into r on return: demoted to warnings when enumeration finishes,
	// kept as errors alongside a genuine solver error.
	std::vector<std::pair<tref, report>> probe_diag;

	// Lazy initialisation: ensure step_spec is populated for time_point.
	// Mirrors what step() does at the top of its body.
	TAU_TRY(const bool initial_ok, calculate_initial_spec());
	if (!initial_ok) return r.with_assert_check_error(code::internal_error,
		"Failed to calculate initial spec");
	if (step_spec.empty()) {
		// A data game or table run keeps its constraints in its provider,
		// so step_spec is empty by construction. An empty answer would
		// claim no output is admissible; asking the provider for a step
		// here would advance the strategy's state.
		if (provider_ && !std::dynamic_pointer_cast<
			solve_step_provider<node>>(provider_))
		{
			return r.with_error(code::unsupported_operation,
				"the admissible outputs of a run played by a data "
				"game or a table are the strategy's choice at each "
				"step and cannot be listed; use step to get the "
				"strategy's output");
		}
		return r.with_assert_check_value(results);
	}

	// Build the working spec form from step_spec, also substituting memory
	// (mirrors step()'s line 515-520 update_to_time_point + replace).
	// We use memory-substituted, time-updated step_spec parts so that the
	// solver sees the same constraints step() would.
	tref current_form = tau::_T();
	for (size_t i = 0; i < step_spec.size(); ++i) {
		const trefs& part_alts = step_spec[i];
		// what the updates ask of the step, as step() asks it
		tref asked = nullptr;
		if (i < ubt_ctn.size()) {
			if (const auto* of = rules_of_(ubt_ctn[i])) {
				TAU_TRY(asked, rules_at_step_(*of, time_point, &memory));
			} else if (const auto* open = choices_of_(ubt_ctn[i])) {
				TAU_TRY(asked, choices_at_step_(*open, time_point,
					&memory));
			}
		}
		if (asked) {
			current_form = tau::build_wff_and(current_form,
				rewriter::replace<node>(asked, memory));
			continue;
		}
		// IN-M2: step() executes a part as its FIRST solvable
		// alternative under the current memory; the admissible set is
		// that alternative's. The disjunction is only the fallback
		// when none is solvable (the step would fail anyway).
		tref part = part_alts.size() == 1 ? part_alts[0] : nullptr;
		size_t pick = 0;
		if (!part) {
			auto pick_r = first_solvable_alternative(i);
			if (pick_r.has_value() && pick_r.value()) {
				pick = *pick_r.value();
				part = part_alts[pick];
			}
			// a probe that gave up decides no alternative: the
			// disjunction would admit outputs step() may not emit
			else if (!pick_r.has_value()
				&& !report_refutes(pick_r.report()))
			{
				r.merge(std::move(pick_r));
				return r;
			} else {
				// The disjunction fallback below is this
				// call's accepted answer for an unsolvable
				// part (IN-M2), so the probe's report rides
				// along demoted rather than failing the call.
				append_rejected_candidate(r, "the part had no "
					"solvable alternative",
					TAU_TO_STR(tau::build_wff_or(part_alts)),
					std::move(pick_r).report());
			}
		}
		if (part) {
			TAU_TRY(part, newest_first_(i, part, pick));
		} else part = tau::build_wff_or(part_alts);
		TAU_TRY(tref updated, update_to_time_point(part,
			formula_time_point));
		updated = rewriter::replace<node>(updated, memory);
		auto normalized = normalize_non_temp<node>(updated);
		if (normalized.has_value()) {
			tref normed = normalized.value();
			r.merge(std::move(normalized));
			updated = normed;
		} else if (demote && !far_runs_.empty()) {
			*demote = true;
			return r.with_error(code::solver_error, "a far part gave up "
				"on its window-sized step formula");
		} else probe_diag.emplace_back(updated,
			std::move(normalized).report());
		current_form = tau::build_wff_and(current_form, updated);
	}

	// Determine the BA type for blocking-clause _0 construction. We use
	// the type of any output variable as a representative — all output
	// vars in a single spec partition share the canonical splitter type.
	// Per-variable type is looked up via ctx.type_of(var) inside the loop.

	while (results.size() < max_results) {
		solver_options opts = {
			.splitter_one = node::ba::splitter_one(tau_type<node>()),
			.mode = solver_mode::general
		};
		auto solve_res = solve<node>(current_form, opts);
		if (!solve_res.has_value()
			&& report_fails_only_with(solve_res.report(), code::unsat))
		{
			// Enumeration exhaustion: solve() reports ordinary
			// code::unsat alone once the candidate space runs out (a
			// value given up for its size adds code::solver_error,
			// and the space may hold more). That is
			// the normal way this loop ends, not a solver failure, so
			// it folds in demoted -- like a rejected candidate --
			// instead of failing the call and discarding results.
			append_rejected_candidate(r, "no further solution over the "
				"current form", TAU_TO_STR(current_form),
				std::move(solve_res).report());
			break;
		}
		auto sol = r.merge_take(std::move(solve_res));
		if (!sol) {
			// Any other error means the solver genuinely failed; the
			// caller must be able to tell that apart from an
			// exhausted enumeration.
			for (auto& [candidate, rep] : probe_diag) {
				append_rejected_candidate(r, "the output part did "
					"not normalize", TAU_TO_STR(candidate), std::move(rep),
					false);
			}
			return r;
		}

		// Filter out aux/excluded outputs (o__ltl_ms*, o__ltl_s*, _e*, _f*)
		// per the codebase's is_excluded_output convention.
		assignment<node> filtered;
		for (const auto& [var, val] : *sol) {
			if (tt(var) | tau::variable | tau::io_var) {
				if (is_excluded_output(tau::trim(var))) continue;
			}
			filtered.emplace(var, val);
		}
		results.push_back(std::move(filtered));

		// Build blocking clause: ∨_i ((var_i ⊕ val_i) ≠ 0)
		// over all variables in the FULL solution (not the filtered one),
		// so we don't accept the same internal assignment again.
		tref block = tau::_F();
		bool block_has_term = false;
		for (const auto& [var, val] : *sol) {
			// a point of an order that is no Boolean algebra (qlt)
			// is excluded by its disequality: it has no xor
			tref neq;
			if (pack_type_is_non_aba_omcat<node>(
				find_ba_type<node>(var)))
				neq = tau::build_bf_neq(var, val);
			else {
				tref xored = build_bf_xor<node>(var, val);
				tref eq0 = tau::build_bf_eq_0(xored);
				neq = tau::build_wff_neg(eq0);
			}
			block = tau::build_wff_or(block, neq);
			block_has_term = true;
		}
		if (!block_has_term) break;  // empty solution; nothing to block
		current_form = tau::build_wff_and(current_form, block);
	}
	// Enumeration finished; the parts that failed to normalize still
	// fold in demoted, so the report keeps why without the call reading
	// as a failure.
	for (auto& [candidate, rep] : probe_diag) {
		append_rejected_candidate(r, "the output part did not normalize",
			TAU_TO_STR(candidate), std::move(rep));
	}
	return r.with_assert_check_value(std::move(results));
}

// ── accumulator_state ─────────────────────────────────────────────────────────

/** @internal @copydoc interpreter::accumulator_state @endinternal */
template <NodeType node>
result<std::string> interpreter<node>::accumulator_state(const std::string& name) const
{
	result<std::string> r;
	// Accumulators are spec-language variables realised as output
	// streams. Their committed values live in `memory` at the
	// most-recent time step.
	if (memory.empty()) return r.with_assert_check_value(std::string{});
	const int_t lookup_t = time_point > 0 ? time_point - 1 : 0;

	// Try both bare-name and `acc_<name>` conventions; spec authors may use
	// either prefix.
	const std::string candidates[] = {name, "acc_" + name};

	// A skipped entry is a rejected candidate only once another entry
	// serializes; when a matching entry exists but none serializes, type
	// inference's literal guarantee was broken, and that stays an error.
	std::vector<std::pair<tref, report>> skipped;
	for (const auto& candidate : candidates) {
		for (const auto& [var, val] : memory) {
			tref trimmed = tau::trim(var);
			if (get_var_name<node>(trimmed) != candidate) continue;
			if (get_io_time_point<node>(trimmed) != lookup_t)
				continue;
			std::stringstream ss;
			size_t ctype = ctx.type_of(trimmed);
			if (ctype == 0) continue;
			auto ser = serialize_constant<node>(ss, val, ctype);
			if (!ser.has_value() || !ser.value()) {
				skipped.emplace_back(var, std::move(ser).report());
				continue;
			}
			r.merge(std::move(ser));
			std::string s = ss.str();
			while (!s.empty() && (s.back() == ' ' || s.back() == '\n'))
				s.pop_back();
			for (auto& [candidate_var, rep] : skipped) {
				append_rejected_candidate(r, "the accumulator entry did "
					"not serialize", TAU_TO_STR(candidate_var), std::move(rep));
			}
			return r.with_assert_check_value(s);
		}
	}
	// No candidate matched memory at all: a genuinely absent accumulator,
	// same as the empty-memory case above.
	if (skipped.empty()) return r.with_assert_check_value(std::string{});
	// A matching entry existed for every skip below; none serialized,
	// which breaks type inference's literal guarantee. Kept as errors.
	for (auto& [candidate_var, rep] : skipped) {
		append_rejected_candidate(r, "the accumulator entry did not serialize",
			TAU_TO_STR(candidate_var), std::move(rep), false);
	}
	return r.with_assert_check_error(code::internal_error,
		"no matching accumulator entry serialized to a literal");
}

// ── visualise_mealy_dot ───────────────────────────────────────────────────────

/** @internal @copydoc interpreter::visualise_mealy_dot @endinternal */
template <NodeType node>
std::string interpreter<node>::visualise_mealy_dot() const {
	if (!cached_solution.has_value() || cached_solution_stale_) return "";
	return mealy_dot(cached_solution->aut);
}

// ── determinise ───────────────────────────────────────────────────────────────

/** @internal @copydoc interpreter::determinise @endinternal */
template <NodeType node>
hoa_automaton interpreter<node>::determinise() const {
	if (!cached_solution.has_value() || cached_solution_stale_)
		return hoa_automaton{};
	return cached_solution->aut;
}

// ── boundary_traces ───────────────────────────────────────────────────────────

/** @internal @copydoc interpreter::boundary_traces @endinternal */
template <NodeType node>
std::vector<std::vector<size_t>>
interpreter<node>::boundary_traces(int n, int max_length) const {
	if (n <= 0 || max_length <= 0) return {};
	if (!cached_solution.has_value() || cached_solution_stale_) return {};
	const auto& aut = cached_solution->aut;
	if (aut.num_states == 0) return {};
	// initial_state is untrusted elsewhere (make_interpreter range
	// checks it); an out-of-range value would overrun on_path.
	if (aut.initial_state >= aut.num_states) return {};

	// The distinct successors of each state in increasing order: the
	// depth-first search below then meets the simple paths from the
	// initial state in increasing lexicographic order, each prefix before
	// its extensions.
	std::vector<std::vector<size_t>> succ(aut.num_states);
	for (size_t u = 0; u < aut.num_states && u < aut.edges.size(); ++u) {
		for (const auto& e : aut.edges[u])
			if (e.dst < aut.num_states) succ[u].push_back(e.dst);
		std::ranges::sort(succ[u]);
		succ[u].erase(std::unique(succ[u].begin(), succ[u].end()),
			succ[u].end());
	}

	// The n best paths met so far, longest first, ties in lexicographic
	// order. A path met later is lexicographically larger than every kept
	// one, so it takes a place only by being strictly longer than the last,
	// and once the last is as long as a simple path can be, nothing later
	// takes a place and the search stops.
	const auto longest_first = [](const std::vector<size_t>& a,
		const std::vector<size_t>& b)
	{
		if (a.size() != b.size()) return a.size() > b.size();
		return a < b;
	};
	std::set<std::vector<size_t>, decltype(longest_first)>
		best(longest_first);
	const size_t keep = static_cast<size_t>(n);
	std::vector<size_t> path{ aut.initial_state };
	std::vector<bool> on_path(aut.num_states, false);
	on_path[aut.initial_state] = true;
	// The states a simple path ending in u can still add: those u reaches
	// without passing through the path.
	std::vector<size_t> seen_in(aut.num_states, 0), queue;
	size_t search = 0;
	const auto room = [&](size_t u) {
		++search;
		queue.assign(1, u);
		seen_in[u] = search;
		for (size_t q = 0; q < queue.size(); ++q)
			for (size_t v : succ[queue[q]])
				if (!on_path[v] && seen_in[v] != search)
					seen_in[v] = search, queue.push_back(v);
		return queue.size() - 1;
	};
	const size_t longest = std::min(static_cast<size_t>(max_length),
		1 + room(aut.initial_state));
	const auto offer = [&] {
		if (best.size() < keep) best.insert(path);
		else if (path.size() > std::prev(best.end())->size()) {
			best.erase(std::prev(best.end()));
			best.insert(path);
		}
		return best.size() == keep
			&& std::prev(best.end())->size() >= longest;
	};
	// next[k]: the index of the next successor of path[k] to try
	std::vector<size_t> next{ 0 };
	bool done = offer();
	while (!done && !path.empty()) {
		poll_limits();
		const size_t u = path.back();
		size_t i = next.back();
		// Once n paths are kept, an extension of the path takes a place
		// only by being longer than the shortest kept one: when no simple
		// path from u can make it so, nothing below u is searched.
		if (best.size() == keep && std::min(path.size() + room(u),
				static_cast<size_t>(max_length))
				<= std::prev(best.end())->size())
			i = succ[u].size();
		if (path.size() < longest)
			while (i < succ[u].size() && on_path[succ[u][i]]) ++i;
		if (path.size() < longest && i < succ[u].size()) {
			const size_t v = succ[u][i];
			next.back() = i + 1;
			path.push_back(v), next.push_back(0), on_path[v] = true;
			done = offer();
			continue;
		}
		on_path[u] = false;
		path.pop_back(), next.pop_back();
	}
	return std::vector<std::vector<size_t>>(best.begin(), best.end());
}

// ── commit_realiser ───────────────────────────────────────────────────────────

/** @internal @copydoc interpreter::commit_realiser @endinternal */
template <NodeType node>
void interpreter<node>::commit_realiser(const std::string& approval_hash) {
	committed_approval_hash = approval_hash;
}

// ── solution_with_max_update ──────────────────────────────────────────────────

/** @internal @copydoc interpreter::solution_with_max_update @endinternal */
template <NodeType node>
result<assignment<node>> interpreter<node>::solution_with_max_update(
	tref spec)
{
	bool_carrier_scope<node> carrier(bool_carrier_);
	// Thin wrapper: the real implementation is the free function below,
	// shared with solve_step_provider / table_step_provider, which have
	// no interpreter instance to read time_point from.
	return ::idni::tau_lang::solution_with_max_update<node>(spec, time_point);
}

// The formula @p fm with each value of type tau that was typed as the term `1` or
// `0` (tau_ba::term_constant) as the constant 1 or 0 of the tree. Such a value
// prints back as it was typed, and is another element than `T` or `F`, which it
// equals.
template <NodeType node>
tref typed_constants_as_bare(tref fm) {
	using tau = tree<node>;
	if constexpr (!pack_has_tau_ba_v<node>) return fm;
	else {
		subtree_map<node, tref> bare;
		for (tref b : tau::get(fm).select_top([](tref n) {
			const auto& t = tau::get(n);
			return t.is(tau::bf) && t.has_child() && t[0].is_ba_constant()
				&& t[0].get_ba_constant_id() != 0; }))
			std::visit([&](const auto& x) {
				using BA = std::decay_t<decltype(x)>;
				if constexpr (is_tau_ba_v<BA>) {
					if (!x.term || !x.term->get()) return;
					const auto& t = tau::get(x.term->get());
					const size_t type = tau::get(b).get_ba_type();
					if (t.child_is(tau::bf_t))
						bare.emplace(b, tau::_1(type));
					else if (t.child_is(tau::bf_f))
						bare.emplace(b, tau::_0(type));
				}
			}, tau::get(b)[0].get_ba_constant());
		return bare.empty() ? fm : rewriter::replace<node>(fm, bare);
	}
}

/** @internal @copydoc solution_with_max_update(tref, int_t) @endinternal */
template <NodeType node>
result<assignment<node>> solution_with_max_update(tref spec, int_t time_point)
{
	using tau = tree<node>;
	result<assignment<node>> r;
	if (!spec) {
		return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
	}
	solver_options options = {
		.splitter_one = node::ba::splitter_one(tau_type<node>()),
		.mode = solver_mode::general
	};
	tref u = build_out_var_at_n<node>("u", time_point,
		tau_type_id<node>());
	auto is_u_stream = [&u](const auto& n) {
		return n == u;
	};
	auto sc = r.open("solution_with_max_update");
	// The solver found no solution for `{ 0 } = x ^ { 1 } && y' = { 1 }` with the
	// values typed as 1 and 0, which has one: a refutation of a formula with
	// such values is asked again with the constants themselves, and the
	// second answer counts, a failure to decide as well.
	auto solved = [&options](tref f) {
		auto found = solve<node>(f, options);
		if (found.has_value() || !report_refutes(found.report()))
			return found;
		const tref bare = typed_constants_as_bare<node>(f);
		if (bare == f) return found;
		LOG_DEBUG << "No solution, asked again with the constants 1 and 0: "
			<< LOG_FM(bare);
		return solve<node>(bare, options);
	};
	// The paths of spec are not ranked among themselves: each one's own
	// maximal update is as good as another's (solve_step_outputs_as_given
	// reads paths alike). A path whose maximal update could not be decided
	// does not stop the search for another path's. The fallback below
	// gives an update that need not be maximal, so it runs only when no
	// path gave up.
	std::vector<std::pair<tref, report>> gave_up;
	for (tref path : expression_paths<node>(spec)) {
		// Find update stream in clause
		tref update = tau::get(path).find_top(is_u_stream);
		// If there is no update in clause
		if (!update) continue;

		// Obtain single f = 0 part of clause
		tref f = squeeze_positives<node>(path, tau_type_id<node>());
		// If no positive parts exists, the update cannot be maximized
		if (!f) continue;

		// Check that f is wide (not 0 and has more than one zero), otherwise continue
		TAU_TRY(f, bf_reduced_dnf<node>(f));
		if (tau::get(f).equals_0()) continue;
		tref f0 = rewriter::replace<node>(f, u, tau::_0(
			get_ba_type_id<node>(tau_type<node>())));
		tref f1 = rewriter::replace<node>(f, u, tau::_1(
			get_ba_type_id<node>(tau_type<node>())));
		TAU_TRY(tref f0_xor_f1,
			bf_reduced_dnf<node>(build_bf_xor<node>(f0, f1)));
		if (tau::get(f0_xor_f1).equals_0()
			|| tau::get(f0_xor_f1).equals_1()) continue;

		// Here we know that f is wide
		tref max_u = build_bf_neg<node>(f1);
		tref max_u_spec = rewriter::replace<node>(path, u, max_u);
		// A path with no solution is not terminal -- another path of
		// spec may still admit a maximal update, so its report rides
		// along demoted; only the final fallback below is terminal.
		auto sol_r = solved(max_u_spec);
		if (!sol_r.has_value()) {
			if (!report_refutes(sol_r.report())) {
				gave_up.emplace_back(path, std::move(sol_r).report());
				continue;
			}
			append_rejected_candidate(r, "the path admits no maximal update",
				TAU_TO_STR(path), std::move(sol_r).report());
			continue;
		}
		assignment<node> sol = std::move(sol_r.value());
		r.merge(std::move(sol_r));
		// Now we need to add solution for u[t]
		max_u = rewriter::replace<node>(max_u, sol);
		TAU_TRY(max_u, bf_reduced_dnf<node>(
			replace_free_vars_by<node>(max_u,
			tau::_0_trimmed(find_ba_type<node>(max_u)))));
		sol.emplace(u, max_u);
		for (auto& [candidate, rep] : gave_up)
			append_rejected_candidate(r, "whether the path admits a "
				"maximal update could not be decided",
				TAU_TO_STR(candidate), std::move(rep));
		return r.with_assert_check_value(std::move(sol));
	}
	if (!gave_up.empty()) {
		// The refutations of the paths are demoted as each one joins r,
		// not in r afterwards: sc is open, and rebuilding r would drop it.
		for (auto& [candidate, rep] : gave_up)
			append_gave_up_candidate(r, "whether the path admits a "
				"maximal update could not be decided",
				TAU_TO_STR(candidate), std::move(rep));
		const code failed = last_error_code(r.report())
			.value_or(code::solver_error);
		return r.with_error(failed, "whether the step formula admits a "
			"maximal update could not be decided");
	}
	// In case there is no maximal solution for u on any path of spec
	TAU_TRY_OR(r, solved(spec), code::unsat, "No update solution found");
	DBG(assert(r.is_well_formed());)
	return r;
}

/** @internal @copydoc interpreter::is_excluded_output @endinternal */
template <NodeType node>
bool interpreter<node>::is_excluded_output(tref var) {
	if (tau::get(var).is_input_variable()) return false;
	return is_reserved_stream_name(get_var_name<node>(var));
}

/** @internal @copydoc interpreter::is_written_output @endinternal */
template <NodeType node>
bool interpreter<node>::is_written_output(tref key) const {
	// A solution can key an aux state bit by its complement
	// (o__ltl_s0__[t]', seen on the qlt S-operator execution), a shape
	// neither get_var_name nor canonize reads.
	tref base = key;
	while (tau::get(base).has_child()
		&& tau::get(base)[0].is(tau::bf_neg))
		base = tau::get(base)[0].first();
	if (is_excluded_output(base)) return false;
	if (!tau::get(key)[0].child_is(tau::io_var)) return true;
	// collect_output_streams attaches a default console stream to every
	// output variable of the spec, so an excluded output can have one.
	tref vn = canonize<node>(key);
	if (is_excluded_output(vn)) return false;
	if (outputs.contains(vn)) return true;
	const std::string& name = get_var_name<node>(vn);
	return name.empty() || name.front() != '_';
}

/** @internal @copydoc interpreter::appear_within_lookback @endinternal */
template <NodeType node>
result<trefs> interpreter<node>::appear_within_lookback(const trefs& vars){
	// read with the run's values as the step reads them (as in
	// calculate_initial_spec): the step formula below is the one it solves
	run_values_scope run_values;
	run_update_scope run_update_reading;
	result<trefs> r;
	trefs appeared;
	// step_spec is read below for t == time_point; keep it current here too,
	// since callers (e.g. get_inputs_for_step) may reach this before step().
	TAU_TRY(bool initial_ok, calculate_initial_spec());
	if (!initial_ok) return r.with_value(appeared);
	// No input to look for (e.g. a spec without inputs): skip the scan,
	// which substitutes and simplifies every formula at every lookahead t.
	if (vars.empty()) return r.with_value(appeared);
	// Conjuncts of this step's formula that name none of `vars`: a part
	// with one alternative implies them, so a lookahead step may assume
	// them (the current step decides them before that step reads memory).
	trefs implied;
	// @p at is the step @p fm is asked at for step @p t.
	auto check = [&](tref fm, int_t t, int_t at, bool one_alt)
		-> result<bool>
	{
		result<bool> r;
		TAU_TRY(tref step_ubt_ctn, update_to_time_point(fm, at));
		// Exact: memory's values were committed before this step and
		// hold none of its inputs, and the simplification only recombines
		// existing subterms, so a var absent here cannot appear below.
		if (std::ranges::none_of(vars, [&](tref v) {
				return contains<node>(step_ubt_ctn, v); }))
			return r.with_value(true);
		step_ubt_ctn = rewriter::replace<node>(step_ubt_ctn, memory);
		if (t != time_point && !implied.empty())
			step_ubt_ctn = tau::build_wff_and(
				tau::build_wff_and(implied), step_ubt_ctn);
		TAU_TRY(step_ubt_ctn,
			syntactic_formula_simplification<node>(step_ubt_ctn));
		// The step propagates the definitions of a part the same way
		// before it solves it, so an input they make irrelevant is not
		// read: a stream read for some steps only is not read after them.
		if (!mentions_ltl_state_var<node>(fm)
			&& (t == time_point || !implied.empty()))
		{
			subtree_map<node, tref> propagated;
			TAU_TRY(step_ubt_ctn, propagate_step_definitions<node>(
				step_ubt_ctn, propagated));
		}
		if (t == time_point && one_alt)
			for (tref c : get_cnf_wff_clauses<node>(step_ubt_ctn))
				if (std::ranges::none_of(vars, [&](tref v) {
						return contains<node>(c, v); }))
					implied.push_back(c);
		for (tref v : vars) {
			if (contains<node>(step_ubt_ctn, v))
				if (std::ranges::find_if(
					appeared, [&v](const auto& n) {
						return tau::get(n) == tau::get(v);
					}) == appeared.end())
					appeared.emplace_back(v);
		}
		return r.with_value(true);
	};
	// Whether a part reads the fixed position @p v once the values the run
	// played are in place, as the parts are kept from the last fixed
	// position on (calculate_initial_spec). The program of a body that
	// names a time constraint holds its first steps as fixed positions, so
	// an input the specification reads at every step is one there too,
	// which the values played can leave unread: `i1[1]` in
	// `i1[1] = o1[0] || o2[0] = 1` after o2[0] = 1.
	auto still_read = [&](tref v) {
		const std::string& name = get_var_name<node>(v);
		const int_t at = get_io_time_point<node>(tau::trim(v));
		auto reads = [&](const htref& h) {
			for (tref w : tau::get(rewriter::replace<node>(h->get(),
				memory)).select_top(is_child<node, tau::io_var>))
					if (is_io_initial<node>(w)
						&& tau::get(w).is_input_variable()
						&& get_io_time_point<node>(w) == at
						&& get_var_name<node>(w) == name)
							return true;
			return false;
		};
		return std::ranges::any_of(ubt_ctn, [&](const htrefs& part) {
			return std::ranges::any_of(part, reads); });
	};
	// the inputs the rules of a part name
	for (tref v : vars)
		for (const htrefs& part : ubt_ctn) {
			const auto* rules = rules_of_(part);
			const auto* choices = choices_of_(part);
			if ((rules && rules_read_input_(*rules, v, time_point))
				|| (choices && choices_read_input_(*choices, v,
					time_point)))
			{
				appeared.emplace_back(v);
				break;
			}
		}
	// the first steps of a part a revision built can look back further than
	// its continuations do (revised_step_)
	int_t last = time_point + lookback;
	for (const part_steps& p : part_steps_)
		if (p.revised) last = std::max(last, p.whole_from);
	for (int_t t = time_point; t <= last; ++t) {
		// Every var already appeared (appeared never repeats one).
		if (appeared.size() == vars.size()) break;
		const int_t ut = std::max(t, formula_time_point);
		// This step's read set must come from the same tree, substituted
		// and simplified the same way, that step(values) hands the solver.
		// Lookahead steps keep the raw alternatives: no step formula yet.
		if (t == time_point) {
			// A fixed-position input is read at its step whatever the
			// step formula keeps, where a part reads it beside the values
			// the run played: a later step reads it from memory.
			for (tref v : vars)
				if (fixed_inputs_.contains({get_var_name<node>(v),
					get_io_time_point<node>(tau::trim(v))})
					&& std::ranges::none_of(appeared, [&](tref n) {
						return tau::get(n) == tau::get(v); })
					&& still_read(v))
						appeared.emplace_back(v);
			// A stream a quoted update reads before its own step is read
			// at every step: the update takes it from the run's history.
			for (tref v : vars)
				if (quoted_inputs_.contains(get_var_name<node>(v))
					&& std::ranges::none_of(appeared, [&](tref n) {
						return tau::get(n) == tau::get(v); }))
							appeared.emplace_back(v);
			for (size_t i = 0; i < step_spec.size(); ++i) {
				const trefs& part_alts = step_spec[i];
				if (i < ubt_ctn.size() && by_lookup_(ubt_ctn[i]))
					continue;
				for (tref spec_part : part_alts)
					if (!r.merge_take(check(spec_part, t, ut,
							part_alts.size() == 1))
							.value_or(false)) return r;
			}
		} else {
			for (size_t i = 0; i < ubt_ctn.size(); ++i) {
				const htrefs& part = ubt_ctn[i];
				// what a step looks up asks for no input of a later one
				if (by_lookup_(part)) continue;
				// A registered part is asked at a step before its last
				// fixed position on its window-sized formula, which tells
				// what the step will read (part_at_).
				if (const far_entry* far_off = far_of_(part)) {
					if (!far_off->reads_input) continue;
					tref z = t < highest_initial_pos
						? far_off->run->surrogate(t) : nullptr;
					if (z) {
						if (!r.merge_take(check(rename_flag_streams<
							node>(z, far_off->renames), t, ut, false))
								.value_or(false)) return r;
						continue;
					}
				}
				// the step part_at_ asks the part at
				const part_steps steps = part_steps_of(i);
				const int_t at = std::min(ut,
					std::max(t, steps.whole_from));
				for (const auto& h : part)
					if (!r.merge_take(check(h->get(), t, at, false))
							.value_or(false)) return r;
				// the clauses a first step of the part asks as well
				// (revised_step_)
				if (!steps.revised || at == t
					|| i >= original_spec.size()) continue;
				for (const auto& h : original_spec[i].first)
					for (tref body : always_bodies_of<node>(h->get()))
						if (!r.merge_take(check(body, t, t, false))
								.value_or(false)) return r;
			}
		}
		// Table mode leaves ubt_ctn empty and seeds live_probe_atoms
		// instead, so probe it at every t.
		for (const auto& h : live_probe_atoms)
			if (!r.merge_take(check(h->get(), t, ut, false))
					.value_or(false)) return r;
	}
	LOG_DEBUG << "Inputs the step spec reads within the lookback: "
		<< LOG_VAL(appeared);
	return r.with_value(appeared);
}

/** @internal @copydoc interpreter::unsqueeze_always @endinternal */
template <NodeType node>
tref interpreter<node>::unsqueeze_always(tref cnf_expression) {
	// Squeeze always statements again
	trefs clauses = get_cnf_wff_clauses<node>(cnf_expression);
	trefs aw_clauses;
	for (tref& c : clauses) {
		if (tau::get(c).child_is(tau::wff_always)) {
			aw_clauses.push_back(tau::trim2(c));
			c = tau::_T();
		}
	}
	// Fold the bodies VERBATIM, without re-aligning their lookbacks. The
	// clauses of one part come from a single always body that
	// create_spec_partition split per conjunct, so they already share
	// one time frame: `always (A(t) && B(t))` means A and B from the same
	// start point. Shifting the clause with the smaller lookback into the
	// past, `always (A(t-1) && B(t))`, would assert A one step BEFORE the
	// run starts and, with an initial condition on the state, constrain
	// an input the run never reads: a guarded latch such as
	// `(o1[0] = 0) && (i1[t] = 1 ? o1[t] = 1 : o1[t] = o1[t-1])` was
	// reported unsat (GitHub #100).
	tref aw_body = nullptr;
	for (tref b : aw_clauses)
		aw_body = aw_body ? tau::build_wff_and(aw_body, b) : b;
	// A spec joined from specs that share clauses (an `&` of two, a
	// revision conjoining an update with the clauses it keeps) holds
	// them several times; one always body holds each of them once, as
	// the decisions of the spec (the zero test of a `this` constant
	// among them) expand its clauses into paths.
	return drop_repeated_conjuncts<node>(tau::build_wff_and(
		tau::build_wff_always(aw_body ? aw_body : tau::_T()),
		tau::build_wff_and(clauses)));
}

/** @internal @copydoc unpack_tau_constant @endinternal */
template <NodeType node>
tref unpack_tau_constant(tref constant) {
	using tau = tree<node>;
	const auto& c = tree<node>::get(tau::trim(constant));
	if (!c.is_ba_constant()) return {};
	// An untyped constant not parsed yet (the `{7}` of an update before the
	// type of its stream is known) has no value in the pool: it is no
	// block, and its default value is no tau element to unpack.
	if (c.get_ba_constant_id() == 0) return {};
	tref main = node::ba::unpack_tau_ba(c.get_ba_constant());
	return main;
}

/** @internal @copydoc is_update_value_zero @endinternal */
template <NodeType node>
bool is_update_value_zero(tref value) {
	using tau = tree<node>;
	if (!value) return false;
	const tau& v = tau::get(value);
	if (v.equals_0() || v.equals_F()) return true;
	if constexpr (!pack_has_tau_ba_v<node>) return false;
	else {
		tref c = v.is(tau::bf) ? tau::trim(value) : value;
		if (!c || !tau::get(c).is_ba_constant()
			|| tau::get(c).get_ba_constant_id() == 0) return false;
		bool carried = false, tau_value = false;
		std::visit([&](const auto& x) {
			using BA = std::decay_t<decltype(x)>;
			if constexpr (is_tau_ba_v<BA>) {
				tau_value = true;
				carried = x.run_update;
			}
		}, tau::get(c).get_ba_constant());
		if (!tau_value || carried) return false;
		// the zero test of the set: no program realizes the value
		auto zero = normalize_non_temp<node>(tau::build_bf_eq_0(
			v.is(tau::bf) ? value : tau::get(tau::bf, c)));
		return zero.has_value() && zero.value()
			&& tau::get(zero.value()).equals_T();
	}
}

// The term @p term of type tau with the fixed steps and time constraints of
// each of its literals moved @p by steps later, as an update that takes
// effect at step @p by moves its own (prepare_update_at_time_point).
// nullptr when a literal cannot be packed again.
template <NodeType node>
static tref shift_written_term(tref term, int_t by) {
	using tau = tree<node>;
	if (!by || !term) return term;
	if constexpr (!pack_has_tau_ba_v<node>) return nullptr;
	else {
		const size_t tau_id = get_ba_type_id<node>(tau_type<node>());
		subtree_map<node, tref> moved;
		// (the type is that of the constant: a literal inside a term has
		// an untyped node around it)
		for (tref b : tau::get(term).select_top([&](tref n) {
			const auto& t = tau::get(n);
			return t.is(tau::bf) && t.has_child()
				&& t[0].is_ba_constant()
				&& t[0].get_ba_type() == tau_id; }))
		{
			// an expression is moved literal by literal: the formula
			// unpacked from it is the one of its literals combined,
			// another set (tau_expression_term)
			if (tref inner = tau_expression_term<node>(b)) {
				tref shifted = shift_written_term<node>(inner, by);
				if (!shifted) return nullptr;
				moved.emplace(b, shifted);
				continue;
			}
			tref spec = unpack_tau_constant<node>(b);
			if (!spec) continue;
			trefs io_vars = tau::get(spec).select_top(
				is_child<node, tau::io_var>);
			tref shifted = shift_time_constraints<node>(
				shift_const_io_vars_in_fm<node>(spec, io_vars, by), by,
				true);
			auto packed = node::ba::pack_tau_ba(shifted);
			if (!packed) return nullptr;
			moved.emplace(b, build_bf_ba_constant<node>(*packed, tau_id));
		}
		use_hooks_guard<node> hooks_off(false);
		return rewriter::replace<node>(term, moved);
	}
}

// The specification of the program-set expression @p e when it is a literal or
// a meet of literals, none complemented: `{A} & {B}` holds the programs that
// keep A and B, which is the specification `A && B`, each statement as it
// stands in its own literal. nullptr for any other expression.
template <NodeType node>
static tref meet_of_literals(const program_set_expr<node>& e) {
	using kind = typename program_set_expr<node>::kind;
	if (e.op == kind::literal) return e.spec;
	if (e.op != kind::intersection) return nullptr;
	trefs specs;
	for (const auto& operand : e.args) {
		tref spec = meet_of_literals<node>(operand);
		if (!spec) return nullptr;
		specs.push_back(spec);
	}
	return drop_repeated_conjuncts<node>(build_wff_and<node>(specs));
}

/** @internal @copydoc interpreter::with_steps_before @endinternal */
template <NodeType node>
result<tref> interpreter<node>::with_steps_before(tref value) {
	result<tref> r;
	subtree_map<node, tref> literals;
	for (tref b : tau::get(value).select_all([](tref n) {
		const auto& t = tau::get(n);
		return t.is(tau::bf) && t.has_child() && t[0].is_ba_constant(); }))
	{
		// a union or a complement is read literal by literal
		if (tref term = tau_expression_term<node>(b)) {
			TAU_TRY(tref read, with_steps_before(term));
			if (!read) return r.with_value(nullptr);
			if (read != term) literals.emplace(b, read);
			continue;
		}
		tref main = unpack_tau_constant<node>(b);
		if (!main) continue;
		subtree_map<node, tref> played;
		for (tref v : tau::get(main).select_top(
			is_child<node, tau::io_var>))
		{
			// 0 is the step the update takes effect at
			if (!is_io_initial<node>(v)
				|| get_io_time_point<node>(v) >= 0) continue;
			const int_t at = time_point + get_io_time_point<node>(v);
			const std::string& name = get_var_name<node>(v);
			const size_t type = ctx.type_of(canonize<node>(v));
			const bool in = tau::get(v).is_input_variable();
			tref x = nullptr;
			if (type && at >= oldest_kept_step()) {
				tref var = in ? build_in_var_at_n<node>(name, at, type)
					: build_out_var_at_n<node>(name, at, type);
				auto it = memory.find(var);
				x = it != memory.end() ? it->second
					: history_.value(name, type, in, at);
			}
			if (!x) {
				r.warning("the update reads " + name + " at step "
					+ std::to_string(at) + ", a value the run does not "
					"have; no update was performed",
					{{label::value, TAU_TO_STR(v)}});
				last_update = update_result::refused(spec_revision(),
					update_refusal::history);
				return r.with_value(nullptr);
			}
			played.emplace(tau::get(tau::bf, v), x);
		}
		if (played.empty()) continue;
		tref read = tau_constant_with_main<node>(b,
			rewriter::replace<node>(main, played));
		if (!read) return r.with_error(code::internal_error,
			"the steps an update reads before it could not be put in its "
			"specification", {{label::value, truncate_for_message(
				TAU_TO_STR(main))}});
		literals.emplace(b, read);
	}
	return r.with_value(literals.empty() ? value
		: rewriter::replace<node>(value, literals));
}

/** @internal @copydoc interpreter::update_specification @endinternal */
template <NodeType node>
result<tref> interpreter<node>::update_specification(tref value) {
	result<tref> r;
	// the streams of an earlier compilation whose update was not
	// committed (update() rejected it, or it was refused before)
	drop_pending_hidden_streams();
	if (!value) return r.with_value(nullptr);
	// A literal is the one specification it holds; the bare `1` or `0`
	// of a term is the literal T or F.
	if (!tau_expression_term<node>(value))
		return r.with_value(unpack_tau_constant<node>(value));
	TAU_TRY(auto expr, program_set_of_term<node>(value));
	// A meet of specifications, as `u[t] = i1[t] & i2[t]` makes of what two
	// say, is one, with nothing to compile.
	if (tref meet = meet_of_literals<node>(nnf_program_set<node>(expr)))
		return r.with_value(meet);
	// A union, a complement or a symmetric difference of specifications:
	// its programs are those of its compiled specification, over the
	// inputs of the running specification, the inputs a program of the
	// revised specification reads (`this`, which Tau writes, aside).
	// Its specifications are anchored at step 0 there, and an update reads
	// the steps the run played at negative positions: those get the values
	// they had, as in an update that is one specification
	// (prepare_update_at_time_point).
	TAU_TRY(tref read, with_steps_before(value));
	if (!read) return r.with_value(nullptr);
	if (read != value) { TAU_TRY(expr, program_set_of_term<node>(read)); }
	std::vector<std::pair<std::string, size_t>> inputs;
	auto is_in_var = [](tref n) {
		const auto& tn = tau::get(n);
		return tn.is(tau::variable)
			&& io_var_direction<node>(tn.child(0)) == 1;
	};
	if (tref running = current_spec_fm())
		for (tref v : tau::get(running).select_all(is_in_var)) {
			const std::string& name = get_var_name<node>(v);
			if (name == "this" || is_reserved_stream_name(name))
				continue;
			const size_t type = ctx.type_of(canonize<node>(v));
			if (!type || std::ranges::any_of(inputs, [&](const auto& p) {
				return p.first == name; })) continue;
			inputs.emplace_back(name, type);
		}
	// An operand reads the steps before the update as the rule alone does,
	// `o1[t-1]` at its first step and `o1[-1]` alike: the compilation keeps
	// both as reads of a fixed step before step 0, which
	// prepare_update_at_time_point gives the values the run played.
	program_set_detail::floating_literals_scope floating;
	TAU_TRY(auto compiled, compile_program_set<node>(expr, inputs, true));
	// The hidden streams of this compilation get names of their own: the
	// running specification can hold those of another one (a value of
	// type tau it was compiled from, an earlier update), and the same
	// name would make two selectors one stream. The number counts every
	// compilation, accepted or not (update_compiles_), so a rejected
	// update leaves no name that the next one could take with another
	// type; one the run has is skipped. The run alone decides it, never the
	// session: the names enter the hashes of the trees, and with them the
	// order the alternatives are tried in, so two processes that play the
	// same run must give the same names, whatever else each has done.
	tref running_fm = current_spec_fm();
	auto taken = [&](const std::string& prefix) {
		auto in = [&](const io_context<node>& c) {
			for (const auto& [n, _] : c.input_remaps)
				if (n.starts_with(prefix)) return true;
			for (const auto& [n, _] : c.output_remaps)
				if (n.starts_with(prefix)) return true;
			return false;
		};
		return in(ctx) || reads_hidden_stream<node>(running_fm, prefix);
	};
	std::string own;
	do own = "w_psup" + std::to_string(++update_compiles_);
	while (taken(own + "_"));
	// The selector of a union and the membership bit of a literal of a
	// symmetric difference are constant streams: `b[t] = b[t-1]` at every
	// step, back to the start of the always part, so every read of one,
	// `b[t-j]` for any j, is the one value it has from before the first
	// step. Each becomes a hidden uninterpreted constant
	// (is_hidden_choice_constant_name), read where the stream was, and
	// its constancy is `<:s> = <:s>`, true.
	//
	// When the choice is made: u is read at the step just played,
	// time_point - 1 (update_stream in the run loop and api get_update),
	// and the update takes effect at time_point: that step is its step 0
	// (prepare_update_at_time_point counts its fixed steps and time
	// constraints from there), and every candidate of its revision is
	// played from there (plan_data_game_update: "played from this step").
	// A constant the revision brings is chosen once, when the revision is
	// planned, before any input of step time_point is read, from the
	// values the game of the candidate, played from time_point against
	// every input from then on, is won for (ltl_constants_condition,
	// choose_constant_values). So the choice depends on the run's past
	// only (which the value of u itself comes from), never on an input of
	// a step the update's clauses apply at: a program of the revised run
	// keeps one operand whatever its inputs, as a program of the union
	// does (program_set.h). And it is the choice the revision prefers:
	// the candidates are tried in their order, the running specification
	// kept whole with the update first (then the revision operator, then the
	// update alone), and a candidate is refuted only when no value of the
	// constants wins it; within a candidate the least value is taken.
	// The stream instead (C1) had no value before time_point, and the data
	// game reads a stream the run never had as 0 there (prior_values_of,
	// from_memory): the first operand always, the running specification
	// dropped where the second keeps it. Read at its own step, it would be
	// chosen with the inputs of time_point, which no program of the union
	// may depend on. A constant also adds no lookback, so the operands'
	// clauses start where they would as literal updates.
	std::vector<std::string> choices = compiled.selectors;
	choices.insert(choices.end(), compiled.memberships.begin(),
		compiled.memberships.end());
	tref fm = compiled.formula;
	if (!choices.empty()) {
		const size_t carrier = get_ba_type_id<node>(
			bool_carrier_type<node>());
		subtree_map<node, tref> as_constant;
		for (tref v : tau::get(fm).select_top(
			is_child<node, tau::io_var>))
		{
			const std::string& name = get_var_name<node>(v);
			if (std::ranges::find(choices, name) == choices.end()
				|| as_constant.contains(v)) continue;
			const size_t type = tau::get(v).get_ba_type();
			// the variable of the constant takes the place of the
			// variable of the stream, inside the bf around it
			as_constant.emplace(v, tau::get(tau::build_bf_uconst("",
				"_" + own + "_" + name.substr(4),
				type ? type : carrier)).first());
		}
		fm = rewriter::replace<node>(fm, as_constant);
		std::erase_if(compiled.hidden, [&](const auto& h) {
			return std::ranges::find(choices, h.first)
				!= choices.end(); });
	}
	// The guard of a complemented literal `{A}:tau'`, read on the
	// update's clock. The compilation asks `x[t-j] = z[t-j-1]` for j up to
	// the literal's warm-up l, the first input predicted by z[-1], a value
	// chosen before step 0 (program_set.h). As an update its step 0 is
	// time_point, and z[-1] would be z at time_point - 1, a step before
	// the update where the stream has no value: the data game reads 0
	// there (prior_values_of), so the breaking input path had to start at
	// 0, a subset of A'; and a conjunct with j > 0 read a played input
	// against such a value, which could make the guard false at the first
	// step and the clause empty. So, on the update's clock (its time
	// constraints count from the step it takes effect at,
	// prepare_update_at_time_point), the read of step s = t - j is
	//   [t = j] -> x[t-j] = <:f_x>     (s = 0: the first prediction)
	//   [t > j] -> x[t-j] = z[t-j-1]   (s > 0: the prediction of step s-1)
	// and nothing for s < 0, a played input, which is no part of the path
	// the program breaks A on. <:f_x> is a hidden choice constant
	// (is_hidden_choice_constant_name), chosen once by the revision, from
	// the run's past only, as the selector of a union is (above): the
	// first value of the path is the program's own choice and depends on
	// no input of the update. Every step from the first is read, whether
	// the game asks the clause from the first step (the values played) or
	// from step l (the warm-up of its lookbacks): at step l the reads
	// j = l..0 cover the steps 0..l. So the programs of the compiled
	// update are exactly those that break A on some input path from the
	// update's first step on: A'.
	if (!compiled.negatives.empty()) {
		subtree_map<node, tref> on_update_clock;
		tref tvar = tau::get(tau::ctnvar, "t");
		auto conj = [](tref acc, tref x) {
			return acc ? tau::build_wff_and(acc, x) : x; };
		for (const auto& neg : compiled.negatives) {
			if (!neg.guard || !tau::get(fm).find_top([&](tref n) {
				return n == neg.guard; }))
				return r.with_error(code::internal_error,
					"the guard of a complemented literal of the update "
					"is not in its compiled specification",
					{{label::value, truncate_for_message(
						TAU_TO_STR(neg.spec))}});
			tref body = nullptr;
			for (size_t k = 0; k < neg.predictions.size()
				&& k < compiled.inputs.size(); ++k)
			{
				const auto& [x, type] = compiled.inputs[k];
				const std::string& z = neg.predictions[k];
				tref first = tau::build_bf_uconst("",
					"_" + own + "_" + z.substr(4), type);
				tref xname = tau::build_var_name(x);
				for (int_t j = 0; j <= neg.lookback; ++j) {
					tref xr = j == 0
						? build_in_var_at_t<node>(xname, type)
						: build_in_var_at_t_minus<node>(xname,
							(size_t)j, type);
					tref num = tau::get_num(static_cast<uint64_t>(j));
					body = conj(body, tau::build_wff_imply(
						tau::build_wff_ctn_eq(tvar, num),
						tau::build_bf_eq(xr, first)));
					body = conj(body, tau::build_wff_imply(
						tau::build_wff_ctn_gt(tvar, num),
						tau::build_bf_eq(xr,
							build_out_var_at_t_minus<node>(z,
								(size_t)j + 1, type))));
				}
			}
			if (body) on_update_clock.emplace(neg.guard,
				tau::build_wff_always(body));
		}
		fm = rewriter::replace<node>(fm, on_update_clock);
	}
	std::map<std::string, std::string> renamed;
	auto fresh = [&](std::string& name) {
		if (!is_program_set_stream(name)) return;
		auto [it, added] = renamed.emplace(name,
			own + "_" + name.substr(4));
		name = it->second;
	};
	for (auto& [name, type] : compiled.hidden) fresh(name);
	for (auto& name : compiled.universe_inputs) fresh(name);
	for (auto& [name, type] : compiled.inputs) fresh(name);
	if (!renamed.empty()) {
		use_hooks_guard<node> hooks_off(false);
		auto rename = [&](tref n) {
			const auto& t = tau::get(n);
			if (!t.is(tau::var_name)) return n;
			auto it = renamed.find(t.get_string());
			return it == renamed.end() ? n
				: tau::get(tau::var_name, it->second);
		};
		fm = post_order<node>(fm).apply_unique(rename);
	}
	// registered as `run` registers those of a value it plays
	// (make_interpreter): solved, never printed; the universe inputs fed
	// by the run. They stay only if update() commits this update.
	register_compiled_streams<node>(ctx, compiled);
	for (const auto& [name, type] : compiled.hidden)
		pending_hidden_.push_back(name);
	for (const auto& name : compiled.universe_inputs)
		pending_hidden_.push_back(name);
	LOG_DEBUG << "An update that is an expression of specifications, "
		"compiled: " << LOG_FM(fm);
	tref resolved = resolve_io_vars<node>(ctx, fm);
	pending_update_ = tree<node>::geth(resolved);
	pending_term_ = tree<node>::geth(value);
	pending_prefix_ = own + "_";
	return r.with_value(resolved);
}

/** @internal @copydoc interpreter::drop_pending_hidden_streams @endinternal */
template <NodeType node>
void interpreter<node>::drop_pending_hidden_streams() {
	pending_update_.reset();
	pending_term_.reset();
	pending_prefix_.clear();
	if (pending_hidden_.empty()) return;
	unregister_named_streams<node>(ctx, pending_hidden_);
	pending_hidden_.clear();
}

/** @internal @copydoc interpreter::with_choices_written @endinternal */
template <NodeType node>
tref interpreter<node>::with_choices_written(tref fm) const {
	if (!fm || choices_written_.empty()) return fm;
	subtree_map<node, tref> back;
	for (const auto& [played, written] : choices_written_)
		back.emplace(played->get(), written->get());
	return rewriter::replace<node>(fm, back);
}

/** @internal @copydoc interpreter::this_as_written @endinternal */
template <NodeType node>
result<tref> interpreter<node>::this_as_written(tref fm) const {
	result<tref> r;
	std::string why;
	tref value = written_form(fm, why);
	if (!why.empty())
		return r.with_error(code::unsupported_operation,
			"the specification the run plays, read as `this`, has no "
			"exact written form: " + why);
	return r.with_value(value);
}

/** @internal @copydoc interpreter::spec_as_shown @endinternal */
template <NodeType node>
tref interpreter<node>::spec_as_shown(tref fm, std::string& why) const {
	if (!fm) return nullptr;
	return written_form(unsqueeze_always(with_played_values(
		with_choices_written(fm))), why);
}

/** @internal @copydoc interpreter::spec_reads_hidden @endinternal */
template <NodeType node>
bool interpreter<node>::spec_reads_hidden() const {
	const tref fm = current_spec_fm();
	return fm && reads_hidden<node>(with_choices_written(fm));
}

/** @internal @copydoc interpreter::shown_spec_text @endinternal */
template <NodeType node>
std::string interpreter<node>::shown_spec_text(tref fm) const {
	std::string why;
	tref shown = spec_as_shown(fm, why);
	// the types its text needs to read back, set once the value is built
	print_read_back_types_scope read_back;
	if (shown) return TAU_TO_STR(shown);
	return why.empty() ? std::string("(no exact written form)")
		: "(no exact written form: " + why + ")";
}

/** @internal @copydoc interpreter::written_form @endinternal */
template <NodeType node>
tref interpreter<node>::written_form(tref fm, std::string& why) const {
	if constexpr (!pack_has_tau_ba_v<node>) return nullptr;
	else {
		if (!fm) return nullptr;
		const size_t tau_id = get_ba_type_id<node>(tau_type<node>());
		auto pack = [&](tref f) -> tref {
			auto packed = node::ba::pack_tau_ba(f);
			if (!packed) return nullptr;
			return build_bf_ba_constant<node>(*packed, tau_id);
		};
		// the reasons name no hidden stream or constant
		auto none = [&](const std::string& reason) -> tref {
			why = reason;
			return nullptr;
		};
		if (!choices_unwritable_.empty()) return none(choices_unwritable_);
		// A hidden choice bit, the selector of a union or the membership
		// of a literal of a symmetric difference, is the program's choice:
		// the value is the union over its values of the specification
		// with the value put in. Its clauses read it as `= 0` or `!= 0`
		// (a membership is also asked to be 0 or 1), so 0 and 1 give
		// every set.
		for (tref c : constants_of<node>(fm)) {
			tref u = tau::get(c).find_top(is_uconst<node>);
			if (!u) continue;
			const std::string& name = tau::get(u).get_string();
			if (!is_hidden_choice_constant_name(name)
				|| is_hidden_prediction_constant_name(name)) continue;
			const size_t type = tau::get(c).get_ba_type();
			tref value = nullptr;
			for (tref v : { build_bf_f_type<node>(type),
				build_bf_t_type<node>(type) })
			{
				subtree_map<node, tref> at;
				at.emplace(c, v);
				tref part = written_form(rewriter::replace<node>(fm, at),
					why);
				if (!part) return nullptr;
				use_hooks_guard<node> hooks_off(false);
				value = value ? tau::build_bf_or(value, part) : part;
			}
			return value;
		}
		if (hidden_prefixes<node>(fm).empty()) return pack(fm);
		// the clauses that read nothing hidden; an always clause that
		// reads something hidden is cut into the conjuncts of its body.
		// The clauses that read the hidden streams (or the first
		// predicted values) of a written term are its compiled clauses
		// (update() checked it), and they stand for it.
		trefs visible, cs;
		std::set<std::string> read;
		auto classify = [&](tref c, tref as_visible) -> bool {
			const auto prefixes = hidden_prefixes<node>(c);
			if (prefixes.empty()) {
				visible.push_back(as_visible);
				return true;
			}
			if (prefixes.size() > 1) return false;
			read.insert(*prefixes.begin());
			return true;
		};
		const char* two = "one of its statements joins the statements "
			"of two union or complement values";
		::idni::tau_lang::gather_top_conjuncts<node>(fm, cs);
		for (tref c : cs) {
			if (hidden_prefixes<node>(c).empty()
				|| !tau::get(c).child_is(tau::wff_always))
			{
				if (!classify(c, c)) return none(two);
				continue;
			}
			trefs body;
			::idni::tau_lang::gather_top_conjuncts<node>(
				tau::trim2(c), body);
			for (tref b : body)
				if (!classify(b, tau::build_wff_always(b)))
					return none(two);
		}
		trefs terms;
		for (const std::string& prefix : read) {
			auto it = std::ranges::find_if(written_terms_,
				[&](const auto& w) { return w.first == prefix; });
			if (it == written_terms_.end())
				return none("one of its statements was compiled from a "
					"union or complement value the run no longer holds "
					"as written");
			if (auto u = written_term_unwritable_.find(prefix);
				u != written_term_unwritable_.end())
					return none(u->second);
			auto at = written_term_steps_.find(prefix);
			tref term = shift_written_term<node>(it->second->get(),
				at == written_term_steps_.end() ? 0 : at->second);
			if (!term) return none("a literal of the value as written "
				"cannot be moved to the step the update took effect at");
			terms.push_back(term);
		}
		tref value = pack(visible.empty() ? tau::_T()
			: build_wff_and<node>(visible));
		if (!value) return nullptr;
		use_hooks_guard<node> hooks_off(false);
		for (tref term : terms) value = tau::build_bf_and(value, term);
		return value;
	}
}

// The streams and steps of type tau whose values the value of the update
// stream u at step @p at can come from under @p fm: (u, at), then those an
// atomic formula of @p fm reads beside one of them, at the step its time t
// gives each, and so on. A read t-k of an atom at the step s of a stream
// gives t = s + k, and so the step t - j of each read t-j beside it; a
// fixed read gives its own step. u can read an older step than the one it
// fires at, as in u[t] = i1[t-1], also through an output, as in o2[t] =
// i1[t] && u[t] = o2[t-1]: the step's own values are not what u read. Only
// the steps 0 to @p at are kept: no step after it was played. A forward
// read is rewritten into lookbacks before a run (shift_forward_references).
template <NodeType node>
std::set<std::pair<std::string, int_t>> update_carrying_reads(
	tref fm, int_t at)
{
	using tau = tree<node>;
	using point = std::pair<std::string, int_t>;
	std::set<point> reached{ { "u", at } };
	if (!fm || at < 0) return reached;
	const size_t tau_id = get_ba_type_id<node>(tau_type<node>());
	// a read of an atom: its stream, and its fixed step or its lookback
	struct read { std::string name; bool fixed; int_t k; };
	std::vector<std::vector<read>> atoms;
	for (tref a : tau::get(fm).select_top(is_atomic_fm<node>)) {
		std::vector<read> reads;
		for (tref v : tau::get(a).select_top(is_child<node, tau::io_var>)) {
			if (tau::get(v).get_ba_type() != tau_id) continue;
			const bool fixed = is_io_initial<node>(v);
			reads.push_back({ get_var_name<node>(v), fixed, fixed
				? get_io_time_point<node>(v)
				: get_io_var_shift<node>(v) });
		}
		if (reads.size() > 1) atoms.push_back(std::move(reads));
	}
	std::vector<point> todo{ { "u", at } };
	auto reach = [&](const std::string& name, int_t step) {
		if (step < 0 || step > at) return;
		if (reached.emplace(name, step).second)
			todo.emplace_back(name, step);
	};
	while (!todo.empty()) {
		const point p = todo.back();
		todo.pop_back();
		for (const auto& reads : atoms)
			for (const auto& r : reads) {
				if (r.name != p.first || (r.fixed && r.k != p.second))
					continue;
				for (const auto& o : reads)
					if (o.fixed) reach(o.name, o.k);
					else if (!r.fixed) reach(o.name, p.second + r.k - o.k);
					// a fixed read beside a relative one meets it at
					// every step
					else for (int_t s = 0; s <= at; ++s) reach(o.name, s);
			}
	}
	return reached;
}

// The rules of type tau, as written, of the input values the update stream
// u read at the step the run just took (time_point - 1) under @p spec, the
// specification the step ran (update_carrying_reads): those of the steps
// and streams whose values flow into it there, and no other. A rule on
// another input, or on the same input at a step u did not read, is a value.
// The memory keeps only what the next step reads (prune_memory), so a step
// it no longer holds is read from the run's history; one the run no longer
// keeps either (revision_history_steps) is not read.
template <NodeType node>
trefs update_source_rules(interpreter<node>& i, tref spec) {
	using tau = tree<node>;
	const size_t tau_id = get_ba_type_id<node>(tau_type<node>());
	const auto reads = update_carrying_reads<node>(spec, i.time_point - 1);
	std::set<std::pair<std::string, int_t>> found;
	trefs rules;
	for (const auto& [var, val] : i.memory) {
		if (!tau::get(var).is(tau::bf)) continue;
		tref v = tau::trim(var);
		const tau& tv = tau::get(v);
		if (!tv.is(tau::variable) || !tv.child_is(tau::io_var)
			|| !tv[0].is_input_variable()) continue;
		if (!is_io_initial<node>(v) || i.ctx.type_of(var) != tau_id)
			continue;
		const auto name = get_var_name<node>(v);
		const int_t at = get_io_time_point<node>(v);
		if (name == "this" || !reads.contains({ name, at })) continue;
		found.emplace(name, at);
		if (tref rule = unpack_tau_constant<node>(val))
			rules.push_back(rule);
	}
	for (const auto& [name, at] : reads) {
		if (name == "this" || found.contains({ name, at })) continue;
		if (tref val = i.history_.value(name, tau_id, true, at))
			if (tref rule = unpack_tau_constant<node>(val))
				rules.push_back(rule);
	}
	return rules;
}

// The warnings of warn_implicit_always for an update that a run reads from
// the update stream u, as lines: the value of u reaches update() normalized
// into an always, so the rules of type tau that the inputs u read carry are
// read as written. A driver calls it only for a step whose u fires, and only
// the input values u read under @p spec, the specification the step ran,
// are read (update_source_rules): a rule on another input, or at another
// step, is a value. The driver logs the lines after the update, on the
// channel of the other diagnostics of an update (warn_if_update_dropped),
// which every driver of a run shows.
template <NodeType node>
std::vector<std::string> implicit_always_update_warnings(interpreter<node>& i,
	tref spec)
{
	std::vector<std::string> lines;
	if (implicit_always_quiet_depth) return lines;
	std::vector<std::pair<std::string, std::string>> warnings;
	for (tref rule : update_source_rules<node>(i, spec))
		if (auto w = implicit_always_warning<node>(rule))
			warnings.push_back(std::move(*w));
	// in the order of their text, whatever the order of the memory
	std::sort(warnings.begin(), warnings.end(),
		[](const auto& a, const auto& b) { return a.second < b.second; });
	for (const auto& [msg, value] : warnings)
		lines.push_back(msg + " (value=" + value + ")");
	return lines;
}

// The refusal of an update that a run reads from the update stream u when a
// rule it came from reads a time t outside every temporal operator: a
// revision is a specification, no implicit always is read into one, and
// api::update refuses such a revision with this error (check_spec_time). The
// value of u reaches update() normalized into an always, so the rules of type
// tau that the inputs u read carry are checked as written, as
// implicit_always_update_warnings reads them. Only the input values u read
// under @p spec, the specification the step ran, are checked
// (update_source_rules): a rule on another input of the step, or on the same
// input at a step u did not read, is a value, and refuses nothing. Of
// several refusals, the first in the order of the rules' text, whatever the
// order of the memory. Holds true when nothing is refused.
template <NodeType node>
result<bool> update_time_refusal(interpreter<node>& i, tref spec) {
	std::map<std::string, tref> refused;
	for (tref rule : update_source_rules<node>(i, spec))
		if (check_spec_time<node>(rule).has_error())
			refused.emplace(TAU_TO_STR(rule), rule);
	if (refused.empty()) {
		result<bool> r;
		return r.with_value(true);
	}
	return check_spec_time<node>(refused.begin()->second);
}

// B5 diagnostic: a rule arriving on a tau-typed input stream while the
// update stream u solves to 0 vanishes silently -- the update trigger never
// fires (solution_with_max_update cannot always maximize u, e.g. during the
// initial segment). Warn so the drop is visible instead of
// the caller believing the rule was applied.
template <NodeType node>
void warn_if_update_dropped(interpreter<node>& i,
	const assignment<node>& output)
{
	using tau = tree<node>;
	tref update_stream = build_out_var_at_n<node>("u", i.time_point - 1,
		get_ba_type_id<node>(tau_type<node>()));
	if (size_t t = i.ctx.type_of(update_stream);
		t == 0 || t != get_ba_type_id<node>(tau_type<node>()))
		return;
	// u is 0 by the zero test of its value, kept as written
	if (auto it = output.find(update_stream); it != output.end()
		&& !is_update_value_zero<node>(it->second))
		return; // the update fired; nothing was dropped
	// A rule that is false at the values the run chose for its constants
	// arrives as F: said here, where the update planner, which says why it
	// declines an update, is not asked.
	if (tref written = i.input_false_at_the_values()) {
		LOG_WARNING << "An update rule was provided on an input stream: "
			<< truncate_for_message(TAU_TO_STR(written)) << "; it is false "
			"at the values the run has chosen for its uninterpreted "
			"constants; no update was performed\n";
	}
	std::set<std::string> rule_inputs;
	for (const auto& [var, val] : i.memory) {
		if (!tau::get(var).is(tau::bf)) continue;
		tref v = tau::trim(var);
		const tau& tv = tau::get(v);
		if (!tv.is(tau::variable) || !tv.child_is(tau::io_var)
			|| !tv[0].is_input_variable()) continue;
		if (!is_io_initial<node>(v) || get_io_time_point<node>(v)
			!= i.time_point - 1) continue;
		if (i.ctx.type_of(var)
			!= get_ba_type_id<node>(tau_type<node>())) continue;
		// The interpreter itself writes the running specification
		// into `this` at every step (step()): no rule was given there.
		const auto& name = get_var_name<node>(v);
		if (name == "this") continue;
		tref rule = unpack_tau_constant<node>(val);
		if (!rule || tau::get(rule).equals_F()) continue;
		// A rule constrains streams; a plain value does not.
		if (!tau::get(rule).find_top(is_child<node, tau::io_var>))
			continue;
		rule_inputs.insert(name);
	}
	for (const auto& name : rule_inputs)
		LOG_WARNING << "An update rule was provided on input stream "
			<< name << " but the update stream u "
			"solved to 0; the rule was not applied\n";
}

/** @internal @copydoc has_free_vars @endinternal */
template <NodeType node>
result<bool> has_free_vars(tref fm) {
	result<bool> r;
	using tau = tree<node>;
	bool found = false;
	for (tref v : get_free_vars<node>(fm)) {
		if (is_child<node>(v, tau::io_var)) {
			const tau& io_var_node = tau::get(v)[0];
			if (       !io_var_node.is_input_variable()
				&& !io_var_node.is_output_variable()) {
				found = true;
				r.warning("the stream is not defined as an input or "
					"output stream",
					{{label::name, io_var_node.to_str()}});
			}
		} else if (!is_child<node>(v, tau::uconst_name)
			// `:p.a` and `ns:p.a` are members of the flattened
			// constants <:p> and <ns:p>: a variable's name has no `:`
			&& get_var_name<node>(v).find(':') == std::string::npos) {
			found = true;
			r.warning("the variable must be quantified and cannot "
				"appear free",
				{{label::value, truncate_for_message(TAU_TO_STR(v))}});
		}
	}
	return r.with_value(found);
}

/** @internal @copydoc spec_free_variables @endinternal */
template <NodeType node>
std::vector<std::string> spec_free_variables(tref spec) {
	std::vector<std::pair<tref, tref>> defs;
	for (const auto& [head, body] :
		definitions<node>::instance().get_sym_defs())
			defs.emplace_back(head->get(), body->get());
	auto names = spec_free_variable_names<node>(spec, defs);
	// The time t given to a definition that reads a stream at it, as in
	// `p(t) := o1[t] = 0. always p(t)`, is no variable: with the calls
	// applied no t is left but in the streams. A t of any other call is one.
	auto time = std::ranges::find(names, "t");
	if (time == names.end()
		|| !tree<node>::get(spec).find_top(is<node, tree<node>::ref>))
			return names;
	const auto& t = tree<node>::get(spec);
	rr<node> calls;
	if (t.is(tree<node>::spec) || (t.is(tree<node>::start)
		&& t.child_is(tree<node>::spec)))
	{
		auto own = get_nso_rr<node>(
			*definitions<node>::instance().get_io_context(),
			t.is(tree<node>::spec) ? spec : t.first());
		if (!own.has_value()) return names;
		calls = own.value();
	} else calls.main = tree<node>::geth(spec);
	for (const auto& def : definitions<node>::instance().get_sym_defs())
		calls.rec_relations.push_back(def);
	auto applied = nso_rr_apply<node>(calls);
	if (!applied.has_value() || !applied.value()) return names;
	const auto left = free_variable_names<node>(applied.value());
	if (std::ranges::find(left, "t") == left.end()) names.erase(time);
	return names;
}

/** @internal @copydoc is_over_time @endinternal */
template <NodeType node>
bool is_over_time(tref fm) {
	using tau = tree<node>;
	return fm && (tau::get(fm).find_top(is<node, tau::io_var>)
		|| has_temporal_operator<node>(fm));
}

/** @internal @copydoc stream_before_start_message @endinternal */
template <NodeType node>
std::string stream_before_start_message(tref fm) {
	using tau = tree<node>;
	if (!fm) return {};
	for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>))
		if (is_io_initial<node>(v) && get_io_time_point<node>(v) < 0)
			return "the stream position " + tau::get(v).to_str()
				+ " is before step 0, which no run plays";
	return {};
}

/** @internal @copydoc run @endinternal */
template <NodeType node>
result<interpreter<node>> run(tref form, const io_context<node>& ctx,
	const size_t steps)
{
	using tau = tree<node>;
	result<interpreter<node>> r;
	LOG_TRACE << "run/form: " << LOG_FM(form);
	LOG_TRACE << "run/steps: " << steps;
	// The refusals of the REPL's run, in its order, on the formula as the
	// caller gave it: a time t outside every temporal operator is too open
	// (no implicit always is read into it), then a free variable, then a
	// stream named with a prefix Tau keeps for its own streams. The time
	// check reads the registered definitions a call reaches, so it comes
	// before they are applied and cleared below. A term of type tau or a
	// set of programs is checked by neither, as api::run_accepts takes it.
	TAU_TRY([[maybe_unused]] bool bound, check_spec_time<node>(form));
	// a specification has no free variable (the definitions are cleared)
	if (auto names = spec_free_variable_names<node>(form); !names.empty())
		return r.with_error(code::invalid_argument,
			spec_free_variables_message(names));
	if (tref written = run_input_of<node>(form)) {
		TAU_TRY([[maybe_unused]] bool named,
			reserved_stream_refusal<node>(written));
	}

	// The preparation the REPL's run does before it builds a program, so
	// that the same specification is run, or refused, the same way.
	if (const std::string why = stream_before_start_message<node>(form);
		!why.empty())
			return r.with_error(code::invalid_argument, why);
	// A run follows infinite traces: a formula read under finite semantics
	// gets the infinite reading of its reads here, as the REPL's run does.
	if (!ltl_finite_routing()) {
		TAU_TRY(form, shift_forward_references<node>(form));
	}
	// The REPL's run adds the definitions of its session to the
	// specification (add_session_defs); the ones registered through the
	// API are the same thing here. The ones the formula calls are applied
	// before the clear below drops them, or the call would stay in the
	// program as a reference no clause can execute.
	if (const auto registered = definitions<node>::instance().get_sym_defs();
		!registered.empty()
		&& (tau::get(form).is(tau::wff) || tau::get(form).is(tau::bf))
		&& tau::get(form).find_top(is<node, tau::ref>))
	{
		TAU_TRY_OR(form, nso_rr_apply_to_run<node>(rr<node>(registered,
				tau::geth(form))),
			code::internal_error, "Failed to apply definitions");
	}

	// Clear global definitions to avoid type-registry contamination from
	// previous runs (e.g. sequential test cases sharing the singleton).
	definitions<node>::instance().clear();
	warn_implicit_always<node>(form, r);
	TAU_TRY(interpreter<node> intrprtr,
		interpreter<node>::make_interpreter(form, ctx));
	auto ran = r.merge_take(intrprtr.run_loop(steps, false, {},
		[&r](report&& step) { r.append(std::move(step)); }));
	if (!ran || !*ran) {
		return r.with_assert_check_error(code::runtime_error, "Execution stopped on a failed step");
	}
	return r.with_assert_check_value(std::move(intrprtr));
}

/** @internal @copydoc interpreter::next_read @endinternal */
template <NodeType node>
std::optional<int_t> interpreter<node>::next_read(int_t within) const {
	using step_t = std::optional<int_t>;
	for (const auto& [var, _] : outputs)
		if (get_var_name<node>(var) == "u") return time_point;
	// one command under the limits, which end the search as they end a step
	auto found = limited_step<node>([&]() -> result<step_t> {
		result<step_t> r;
		TAU_TRY(auto ahead, detached());
		// the steps ahead are not announced
		ahead.announce_no_output = false;
		fixpoint_trace_scope quiet(false);
		for (int_t k = 0; k < within; ++k) {
			const int_t at = ahead.announced_step_ = ahead.time_point;
			if (!ahead.step().has_value()) return r.with_value(
				step_t(ahead.input_ended ? at : time_point));
		}
		return r.with_value(step_t{});
	});
	return found.has_value() ? found.value() : step_t{};
}

/** @internal @copydoc interpreter::reads_typed @endinternal */
template <NodeType node>
bool interpreter<node>::reads_typed() const {
	return std::ranges::any_of(inputs, [](const auto& in) {
		return in.second && in.second->asks_again(); });
}

/** @internal @copydoc interpreter::file_without_row @endinternal */
template <NodeType node>
std::string interpreter<node>::file_without_row() const {
	if (!input_ended) return {};
	for (const auto& [var, stream] : inputs) {
		if (get_var_name<node>(var) != ended_stream) continue;
		const auto file = find_file_input<node>(stream);
		if (!file) continue;
		// the stream as it is declared, not a member of it
		const auto* tuple = find_adt_stream_for_member<node>(ctx, var);
		return "the run cannot go on: the file \"" + file->path()
			+ "\" of `" + (tuple ? dict(tuple->root_name_sid)
				: ended_stream) + "` has no row for step "
			+ std::to_string(time_point) + " (the first row of a "
			"file is for step 0, the next one for step 1, and a "
			"step that does not read it has its row too)";
	}
	return {};
}

/** @internal @copydoc interpreter::run_loop @endinternal */
template <NodeType node>
result<bool> interpreter<node>::run_loop(const size_t steps, bool quit_on_idle,
	const std::function<void(bool)>& idle_hook,
	const std::function<void(report&&)>& step_report)
{
	auto& intrprtr = *this;
	result<bool> r;
	// The report of a step that went through leaves the loop once the step
	// is done: kept in r, a run would hold one per step.
	auto hand_over = [&](report&& done) {
		if (step_report) step_report(std::move(done));
		else if (logging::has_handler())
			done.print_pending(idni::diagnostics::sinks{
				.error = {}, .warning = [](std::string_view line) {
					LOG_WARNING << line; }, .info = {} });
		else done.print_pending(idni::diagnostics::sinks{
			.error = {}, .warning = &std::cerr, .info = {} });
	};

	LOG_INFO << "-----------------------------------------------------------------------------------------------------------";
	LOG_INFO << "Please provide requested input, or press ENTER to terminate                                               |";
	LOG_INFO << "If no input is requested, press ENTER to continue to the next execution step, or type q(uit) to terminate |";
	LOG_INFO << "-----------------------------------------------------------------------------------------------------------\n\n";
	stdin_named_lines().clear();
	// Whether the standard input ended, and then, while something typed waits to
	// be read: the steps without input since, and the step that reads next.
	bool ended = false;
	int_t idle = 0, reads_next = -1;
	// Says of a run that ends what was typed and no step has read.
	auto tell_unread = [&] {
		const auto& typed = stdin_named_lines();
		const std::string unread = values_that_wait(typed.values, typed,
			stream_pos(time_point));
		if (unread.empty()) return;
		report left;
		left.warning(messages::typed_and_not_read,
			{{label::value, truncate_for_message(unread)},
			{label::time_point, time_point}});
		hand_over(std::move(left));
	};

	// Continuously perform execution step until user quits. Each step, the
	// writing of its outputs and an update of the spec it makes are each a
	// command under the limits (global_limits.h), the wait for input
	// excepted.
	while (true) {
		// taken back as a whole when a part of it fails, so that the run
		// is left at a step it can take again
		whole_or_nothing taken(*this);
		// the update of the step is read with the types of the run as well
		run_session_scope<node> session(ctx);
		auto step_r = limited_step<node>([&] { return intrprtr.step(); });
		if (!step_r.has_value()) {
			// End of input is the normal exit. Every other failure
			// must reach the caller, as in the REPL run loop -- merged
			// into r's own report rather than only printed, since
			// every caller here already treats a valueless r the same
			// as a `false` one.
			if (intrprtr.input_ended
				&& step_awaiting_input(step_r.report()))
			{
				LOG_DEBUG << "The input ended at step "
					<< intrprtr.time_point << ": the run stops";
				if (const std::string why = file_without_row(); !why.empty())
					LOG_INFO << why;
				tell_unread();
				break;
			}
			// a value the user can give again: the step is entered
			// again and asks for it
			const auto stream = std::ranges::find_if(inputs,
				[&](const auto& in) { return get_var_name<node>(in.first)
					== failed_read_stream; });
			if (!failed_read_stream.empty() && stream != inputs.end()
				&& stream->second->asks_again()
				&& step_awaiting_input(step_r.report())
				&& !report_has_code(step_r.report(), code::io_error))
			{
				report refused_value = std::move(step_r).report();
				prepare_for_print(refused_value);
				demote_errors(refused_value);
				hand_over(std::move(refused_value));
				continue;
			}
			r.merge(std::move(step_r));
			return r;
		}
		auto step_val = std::move(step_r.value());
		report step_rep = std::move(step_r).report();
		auto& [output, auto_continue] = step_val;

		// If the user provided empty input for an input stream, quit
		if (!output.has_value()) {
			hand_over(std::move(step_rep));
			break;
		}
		auto write_r = limited_step<node>([&] {
			return intrprtr.write(output.value());
		});
		if (!write_r.has_value()) {
			r.append(std::move(step_rep));
			r.merge(std::move(write_r));
			return r;
		}
		step_rep.append(std::move(write_r).report());
		hand_over(std::move(step_rep));
		// If there is no input, ask the user if execution should continue
		if (!auto_continue && steps == 0) {
			// -q: stop instead of prompting once the loop goes idle.
			if (quit_on_idle) { tell_unread(), taken.keep(); break; }
			auto& typed = stdin_named_lines();
			std::string line;
			if (!ended) {
				LOG_INFO << "No input provided."
					<< " q or quit to terminate."
					<< " Press ENTER to continue.";
				term::enable_getline_mode();
				if (idle_hook) idle_hook(true);
				limits_pause waiting;
				std::getline(std::cin, line);
				if (idle_hook) idle_hook(false);
				term::disable_getline_mode();
				trim_typed_line(line);
				// On closed/exhausted stdin, getline never sets line to
				// "q"/"quit" and keeps returning immediately, spinning
				// this loop forever; stop the same way
				// repl_evaluator::run_cmd does.
				if (std::cin.eof() || std::cin.fail()) {
					ended = line.empty();
					std::cin.clear();
				}
			} else if (!ctx.console_output_factory) std::cout << "\n";
			// Any other line than these is no answer but the next value:
			// one given by name before its step asks for it, or one that
			// the next step to read an input takes, in a run that has one.
			bool stop = is_quit_answer(line);
			if (auto named = typed.read(line)) typed.keep(std::move(*named));
			else if (!stop && !line.empty()) {
				if (reads_typed())
					typed.values.push_back(std::move(line));
				else {
					report nobody;
					nobody.warning(messages::typed_for_no_input,
						{{label::value, truncate_for_message(line)}});
					hand_over(std::move(nobody));
				}
			}
			// what waits for a read is read although the input ended, where a
			// step to come reads
			if (ended && !stop) {
				if (values_that_wait(typed.values, typed,
					stream_pos(time_point)).empty()
					|| idle++ == unasked_steps) stop = true;
				else if (time_point > reads_next) {
					const auto next = next_read(unasked_steps);
					if (next) reads_next = *next;
					else stop = true;
				}
				if (stop) tell_unread();
			}
			if (stop) {
				taken.keep();
				break;
			}
		} else {
			idle = 0;
			if (!ctx.console_output_factory) std::cout << "\n";
		}

		// Update interpreter in case the output stream u is present and unequal to 0
		bool fired = false;
		auto update_stream = build_out_var_at_n<node>(
			"u", intrprtr.time_point - 1, get_ba_type_id<node>(tau_type<node>()));
		// Update only if u is of type tau
		if (size_t t = intrprtr.ctx.type_of(update_stream);
			t != 0 && t == get_ba_type_id<node>(tau_type<node>()))
		{
			auto it = output.value().find(update_stream);
			// u is 0 by the zero test of its value, kept as written
			// (is_update_value_zero); a union or a complement is
			// compiled into one specification (update_specification)
			const auto began = limits_state::clock::now();
			const bool given = it != output.value().end() && it->second
				&& !tree<node>::get(it->second).equals_0()
				&& !tree<node>::get(it->second).equals_F();
			auto spec_r = !given ? result<tref>{}.with_value(nullptr)
				: work_on_update(intrprtr, began, [&]() -> result<tref> {
					if (is_update_value_zero<node>(it->second))
						return result<tref>{}.with_value(nullptr);
					return intrprtr.update_specification(it->second);
				});
			// An update can come from anybody who gives the run an input:
			// one that is not decided, for whatever reason, is refused
			// with its errors as warnings, and the run goes on.
			auto refuse_undecided = [&](report&& why) {
				demote_errors(why);
				why.warning("the update was not decided and is refused; "
					"the running specification stays");
				hand_over(std::move(why));
				last_update = update_result::refused(spec_revision(),
					update_refusal::failed);
			};
			if (spec_r.has_error()) {
				fired = true;
				refuse_undecided(std::move(spec_r).report());
			} else if (spec_r.has_value())
			{
				if (tref update = spec_r.value(); update != nullptr)
				{
					fired = true;
					LOG_DEBUG << "Output u carries a spec update: "
						<< LOG_FM(update);
					// An update with a time t outside every
					// temporal operator is too open, as in
					// api::update: it is not performed, and,
					// as in api::step, the refusal is a
					// warning of the step and the run goes on.
					auto refused = work_on_update(intrprtr, began, [&] {
						return update_time_refusal<node>(
							intrprtr,
							intrprtr.current_spec_fm());
					});
					if (refused.has_error()) {
						demote_errors_with_code(
							refused.report(),
							code::invalid_argument);
						if (refused.report().has_error())
							refuse_undecided(std::move(refused)
								.report());
						else hand_over(std::move(refused).report());
					} else {
						auto written =
							implicit_always_update_warnings(
								intrprtr,
								intrprtr.current_spec_fm());
						auto updated = work_on_update(intrprtr, began,
							[&] {
							return intrprtr.update(update);
						});
						for (const auto& w : written)
							LOG_WARNING << w;
						// An update that gives a stream of
						// the run another type is declined
						// with a warning, as in api::step,
						// and the run goes on; so it does when
						// the update is not decided. One that
						// was accepted and whose file cannot be
						// opened stops the loop.
						demote_errors_with_code(
							updated.report(),
							code::type_error);
						if (!updated.report().has_error())
							hand_over(std::move(updated).report());
						else if (report_has_code(updated.report(),
							code::io_error))
						{
							r.merge(std::move(updated));
							return r;
						} else refuse_undecided(
							std::move(updated).report());
					}
				}
			}
		}
		// It asks again whether u is 0, under no limit, so only of a value
		// the zero test above has decided to be: one it could not decide in
		// the time of a step would hold the run here, after it was refused.
		if (!fired) warn_if_update_dropped(intrprtr, output.value());
		taken.keep();
		if (steps != 0 && std::cmp_equal(intrprtr.time_point, steps)) break;
	}
	return r.with_assert_check_value(true);
}

/** @internal @copydoc interpreter::open_candidate_streams @endinternal */
template <NodeType node>
result<typename interpreter<node>::candidate_streams>
	interpreter<node>::open_candidate_streams(const trefs& fms)
{
	result<candidate_streams> r;
	candidate_streams cs;
	cs.ctx = ctx;
	// The collects register unknown streams in ctx and the builds read
	// it: both run on the candidate's copy.
	std::swap(ctx, cs.ctx);
	take_stream_types<node>(ctx, fms);
	auto opened = [&]() {
		result<bool> s;
		subtree_map<node, size_t> out_ids, in_ids;
		for (tref fm : fms)
			if (auto c = s.merge_take(collect_output_streams(fm, out_ids));
				!c) return s;
		for (tref fm : fms)
			if (auto c = s.merge_take(collect_input_streams(fm, in_ids));
				!c) return s;
		// a revision does not end a stream of the run
		keep_run_streams(out_ids, in_ids);
		// Inputs first: opening an output file truncates it.
		if (auto b = s.merge_take(build_inputs(in_ids, inputs,
			input_stream_sources, cs.inputs, cs.input_sources)); !b)
			return s;
		if (auto b = s.merge_take(build_outputs(out_ids, outputs,
			output_stream_sources, cs.outputs, cs.output_sources,
			&cs.input_sources)); !b) return s;
		return s.with_value(true);
	}();
	std::swap(ctx, cs.ctx);
	if (!r.merge_take(std::move(opened))) {
		const code failed = last_error_code(r.report())
			.value_or(code::io_error);
		return r.with_error(failed, "the streams of the updated "
			"specification could not be opened; the update cannot be "
			"performed");
	}
	return r.with_value(std::move(cs));
}

/** @internal @copydoc interpreter::make_update_plan @endinternal */
template <NodeType node>
typename interpreter<node>::update_plan interpreter<node>::make_update_plan(
	std::vector<htrefs>&& ubt, std::vector<std::pair<htrefs, htref>>&& spec,
	union_find_with_sets<decltype(stream_comp), node>&& partition,
	candidate_streams&& cs, std::string&& spec_str)
{
	update_plan plan(std::move(ubt), std::move(spec), std::move(partition),
		std::move(cs.inputs), std::move(cs.outputs),
		std::move(cs.input_sources), std::move(cs.output_sources),
		std::move(spec_str));
	plan.ctx = std::move(cs.ctx);
	return plan;
}

/** @internal @copydoc interpreter::collect_input_streams(tref, subtree_map<node, size_t>&) @endinternal */
template <NodeType node>
result<bool> interpreter<node>::collect_input_streams(tref dnf,
	subtree_map<node, size_t>& current_inputs)
{
	result<bool> r;
	using tau = tree<node>;
	// select current input variables
	auto is_in_var = [](tref n) {
		const tau& tn = tau::get(n);
		if (!tn.is(tau::variable)) return false;
		return io_var_direction<node>(tn.child(0)) == 1;
	};
	trefs in_vars = tau::get(dnf).select_all(is_in_var);
	// An update the specification assigns to u reads these inputs when it
	// is applied, so they are opened and recorded like the inputs of the
	// specification (their quote types them).
	{
		std::vector<std::pair<tref, int_t>> quoted;
		quoted_update_input_reads<node>(dnf, quoted);
		// only a read before the update's own step needs the stream now;
		// a later fixed step is a read of the updated specification
		for (const auto& [v, pos] : quoted)
			if (pos < 0) in_vars.push_back(v);
	}
	for (tref var_node : in_vars) {
		size_t type_id = tau::get(var_node).get_ba_type();
		if (type_id == 0)
			return r.with_error(code::invalid_input_stream,
				"the type of the input stream is not known: "
				"write it, as in i1[t]:sbf",
				{{label::value, truncate_for_message(
					tau::get(var_node).to_str())}});
		tref var = canonize<node>(var_node);
		// size_t var_sid = get_var_name_sid<node>(var);
		// update current input streams by known stream id
		if (auto it = ctx.inputs.find(var); it != ctx.inputs.end()) {
			current_inputs[var] = it->second;
			// The declaration of a tuple stream registers its members
			// without a type (adt_flatten_rewrite_io_def), so one that
			// an update of the run names first gets its type here: a
			// step asks for an input, and finds its value in the step
			// formula, by the variable of the type ctx has for it.
			ctx.types.emplace(tau::geth(var), type_id);
		} else {
			// or default to console input stream
			LOG_DEBUG << "Input stream with no registered source, read "
				"from the console: " << LOG_FM(var);
			ctx.add_input_console(get_var_name<node>(var), type_id);
			current_inputs[var] = ctx.inputs.find(var)->second;
		}
	}
	return r.with_value(true);
}

/** @internal @copydoc interpreter::collect_input_streams(tref) @endinternal */
template<NodeType node>
result<subtree_map<node, size_t>>
	interpreter<node>::collect_input_streams(tref dnf) {
	result<subtree_map<node, size_t>> r;
	subtree_map<node, size_t> current_inputs;
	if (auto collected = r.merge_take(
		collect_input_streams(dnf, current_inputs)); !collected)
		return r;
	return r.with_value(std::move(current_inputs));
}

/** @internal @copydoc interpreter::collect_output_streams(tref, subtree_map<node, size_t>&) @endinternal */
template <NodeType node>
result<bool> interpreter<node>::collect_output_streams(tref dnf,
	subtree_map<node, size_t>& current_outputs)
{
	result<bool> r;
	using tau = tree<node>;
	// select current output variables
	auto is_out_var = [](tref n) {
		const tau& tn = tau::get(n);
		if (!tn.is(tau::variable)) return false;
		return io_var_direction<node>(tn.child(0)) == 2;
	};
	trefs out_vars = tau::get(dnf).select_all(is_out_var);
	for (tref var_node : out_vars) {
		// The internal streams (LTL state bits, program-set streams,
		// ...) are no user streams: registered here they would become
		// console outputs that step() completes with zeros. A hidden
		// stream of a program set is registered where its compilation
		// names it.
		if (is_excluded_output(var_node)) continue;
		size_t type_id = tau::get(var_node).get_ba_type();
		if (type_id == 0)
			return r.with_error(code::invalid_output_stream,
				"the type of the output stream is not known: "
				"write it, as in o1[t]:sbf",
				{{label::value, truncate_for_message(
					tau::get(var_node).to_str())}});
		tref var = canonize<node>(var_node);
		// size_t var_sid = get_var_name_sid<node>(var);
		// update current output streams by known stream id
		if (auto it = ctx.outputs.find(var); it != ctx.outputs.end()) {
			current_outputs[var] = it->second;
			// a member of a tuple may have no type yet, as an input in
			// collect_input_streams: without it a step would complete
			// the output with a second variable, of no type and value 0
			ctx.types.emplace(tau::geth(var), type_id);
		} else {
			// or default to console output stream
			LOG_DEBUG << "Output stream with no registered target, "
				"written to the console: " << LOG_FM(var);
			ctx.add_output_console(get_var_name<node>(var), type_id);
			current_outputs[var] = ctx.outputs.find(var)->second;
		}
	}
	return r.with_value(true);
}

/** @internal @copydoc interpreter::collect_output_streams(tref) @endinternal */
template<NodeType node>
result<subtree_map<node, size_t>>
	interpreter<node>::collect_output_streams(tref dnf) {
	result<subtree_map<node, size_t>> r;
	subtree_map<node, size_t> current_outputs;
	if (auto collected = r.merge_take(
		collect_output_streams(dnf, current_outputs)); !collected)
		return r;
	return r.with_value(std::move(current_outputs));
}

/** @internal @copydoc interpreter::dump @endinternal */
template <NodeType node>
std::ostream& interpreter<node>::dump(std::ostream& os) const {
	os << "\n" << TC.GREEN() << "=== Interpreter ===" << TC.CLEAR() << "\n";
	os << "Time point:      " << time_point << "\n";
	os << "Inputs:         ";
	if (ctx.inputs.empty()) os << " none";
	for (const auto& [var, _] : ctx.inputs) os << " " << get_var_name<node>(var->get());
	os << "\n";
	os << "Outputs:        ";
	if (ctx.outputs.empty()) os << " none";
	for (const auto& [var, _] : ctx.outputs) os << " " << get_var_name<node>(var->get());
	os << "\n";
	os << "Current inputs: ";
	if (inputs.empty()) os << " none";
	for (const auto& [var, _] : inputs) os << " " << get_var_name<node>(var);
	os << "\n";
	os << "Current outputs:";
	if (outputs.empty()) os << " none";
	for (const auto& [var, _] : outputs) os << " " << get_var_name<node>(var);
	os << "\n";
	os << "Memory:         ";
	if (memory.empty()) os << " empty";
	os << "\n";
	for (const auto& [k, v]: memory)
		os //<< "\t" << k << " := " << v
			<< "\t" << LOG_FM(k) << " := " << LOG_FM(v) << "\n";
	return os << "\n";
}

/** @internal @copydoc interpreter::dump_to_str @endinternal */
template <NodeType node>
std::string interpreter<node>::dump_to_str() const {
	std::stringstream ss;
	return dump(ss), ss.str();
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__INTERPRETER_TMPL_H__
