// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__INTERPRETER_TMPL_H__
#define __IDNI__TAU__INTERPRETER_TMPL_H__

#include <algorithm>
#include <bit>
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
#include "independent_parts.h"
#include "pointwise_revision.h"
#include "revision_memory.h"
#include "revision_rule_text.h"
#include "revision_union.h"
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

// How the value @p line of a stream of type @p type types the streams it names, for its
// reading and for the run's check of them; nullopt for a value of another type, one
// that names no stream, and one that does not type, of which the reading says why.
template <NodeType node>
static std::optional<tau_stream_typing> typing_of_value(const std::string& line,
	size_t type)
{
	if constexpr (pack_has_tau_ba_v<node>)
		// a stream is written with its position in brackets
		if (is_tau_type<node>(type) && line.find('[') != std::string::npos) {
			// `{ v }:tau` is the value v
			auto braced = split_braced_constant(line);
			auto typing = typing_on_its_own<node>(
				braced ? braced->first : line);
			if (typing.has_value()) return std::move(typing.value());
		}
	return std::nullopt;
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

		const size_t type = ctx.type_of(vn);
		if (line.empty() || (type && it->second->bare_answer()
			&& ends_the_run<node>(line, get_ba_type_tree<node>(type))))
		{ // no more inputs
			LOG_DEBUG << "Empty input line for " << LOG_FM(var)
				<< ": the input ends, values read so far: " << LOG_VAL(value);
			ended_stream = std::move(failed_read_stream);
			failed_read_stream.clear();
			return r.with_assert_check_value(read_result{ value, true });
		}
		// Whatever refuses the value also rejects it on the stream: a step
		// entered again would read it again otherwise.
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
		auto typing = typing_of_value<node>(line, type);
		auto cnst = r.merge_take(read_by_condition(!block, [&] {
			const tau_stream_typing_scope as_typed(
				typing ? &*typing : tau_stream_typing_in_force);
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
		if (!r.merge_take(check_input_stream_types(typing))) {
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
					type, applied->first); }))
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
result<bool> interpreter<node>::keep_written_outputs(tref written) {
	result<bool> r;
	if (!written) return r.with_value(true);
	// A stream its declaration makes an input (`o5 := in console`) is an
	// input of the run, and no output it prints.
	auto is_out_var = [](tref n) {
		const tau& tn = tau::get(n);
		return tn.is(tau::variable)
			&& io_var_direction<node>(tn.child(0)) == 2
			&& !is_excluded_output(n);
	};
	// A stream inside a constant (`{ ... }`) is no stream of this run.
	subtree_map<node, size_t> dropped;
	for (tref var_node : streams_as_written<node>(ctx, written)) {
		if (!is_out_var(var_node)) continue;
		tref var = canonize<node>(var_node);
		if (outputs.contains(var) || dropped.contains(var)) continue;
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
		LOG_DEBUG << "Output written in the specification that no part of "
			"the run plays, kept: " << LOG_FM(var);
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
interpreter<node>::interpreter(const io_context<node>& ctx) {
	static_assert(sizeof(interpreter) == sizeof(interpreter_layout<node>),
		"a data member of the interpreter belongs in one of its groups "
		"(run_fixed ... run_streams), so that a copy of a run has it");
	this->ctx = ctx;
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
	provider = run.provider_;
	if (provider) put_strategy_back = provider->place();
	{
		// taken out while the rest is copied
		struct aside_t {
			interpreter& run;
			const bool history_too;
			run_history<node> history = history_too
				? std::move(run.history_) : run_history<node>{};
			void swap() {
				if (history_too) std::swap(history, run.history_);
			}
			~aside_t() { swap(); }
		} aside{ run, keeps_every_step };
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
	// what was not copied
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
// as written_form cuts them: a top-level conjunct, or `always b` for a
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

// The value of @p term over literals, keeping the marks of @p original.
template <NodeType node>
static result<typename node::constant> tau_value_with_term(
	const typename node::constant& original, tref term)
{
	using constant = typename node::constant;
	return std::visit([&](const auto& x) -> result<constant> {
		using BA = std::decay_t<decltype(x)>;
		result<constant> r;
		if constexpr (is_tau_ba_v<BA>) {
			TAU_TRY(auto v, tau_with_term(x, term));
			return r.with_value(constant(std::in_place_type<BA>, std::move(v)));
		} else return r.with_error(code::type_error, "expected a value of type tau");
	}, original);
}

// The tau constant @p b with @p term in place of its own.
template <NodeType node>
static tref tau_constant_with_term(tref b, tref term) {
	using tau = tree<node>;
	auto out = tau_value_with_term<node>(
		tau::get(tau::trim(b)).get_ba_constant(), term);
	if (!out.has_value()) {
		note_pending_failure(std::move(out));
		return nullptr;
	}
	return build_bf_ba_constant<node>(out.value(),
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

// The last whole number that is tried by itself for a value, up and down.
inline constexpr unsigned last_counted = 16;

// The number that @p c, a variable or constant of a number type, takes with
// @p fm satisfiable: the first of 0, 1, 2, ..., then -1, -2, ..., and of a float
// type, where these are tried up to last_counted, else the value nearest
// to 0, of two equally near the positive one. The caller has asked for 0. nullptr
// when @p sat, which says whether a formula is satisfiable, leaves a question
// open. @p fm is satisfiable.
//
// Read as one number, the bits of 0 up to k are the first k + 1, those of the
// numbers from -k to -1 of int[n] the last k, and those of -0.0 down to the
// negative of the float with the bits k the first k + 1 behind the sign bit; what
// is no number comes after the infinities.
template <NodeType node, typename Sat>
tref nearest_number(tref fm, tref c, const Sat& sat) {
	using tau = tree<node>;
	using digits = std::vector<bool>; // the least significant first
	const size_t type = tau::get(c).get_ba_type();
	const size_t width = pack_modular_width<node>(type);
	const auto same_width = static_cast<unsigned short>(width);
	const bool is_signed = has_signed_reading<node>(type);
	const bool is_float = is_signed
		&& pack_type_of_reading<node>(type, true, same_width) != type;
	const size_t plain = pack_type_of_reading<node>(type, false, same_width)
		.value_or(type);
	const tref bits = is_float ? tau::get(tau::bf, tau::get(
			node(tau::bf_cast, cast_bits, 1, plain), c))
		: is_signed ? build_bf_cast<node>(c, plain) : c;
	auto constant = [](const std::string& text, size_t of) -> tref {
		auto x = tau::get_ba_constant(text, get_ba_type_tree<node>(of));
		if (!x.has_value() || !x.value()) return nullptr;
		return tau::get(x.value()).is(tau::bf) ? x.value()
			: tau::get(tau::bf, x.value());
	};
	auto number = [&](const digits& k, size_t of) {
		std::string text = "#b";
		for (size_t i = k.size(); i-- > 0; ) text += k[i] ? '1' : '0';
		return constant(text, of);
	};
	auto with = [&](tref value) { return rewriter::replace<node>(fm,
		subtree_map<node, tref>{ { c, value } }); };
	// the bits of -k
	auto negative = [&](digits k) {
		if (is_float) { k[width - 1] = true; return k; }
		const auto last = std::ranges::find(k, true);
		if (last != k.end()) for (auto i = last + 1; i != k.end(); ++i)
			*i = !*i;
		return k;
	};
	// The first of k, k + 1, ..., last_counted, or of their negatives, that fm
	// allows; nullptr for none, nullopt when a question is open. One that fm refuses
	// at sight, as the other outputs of a step do that have the number already,
	// costs no question. An integer type asks one question, for the search below is
	// quicker than to go on; k is then the first that may be left.
	auto counted = [&](bool down, unsigned& k) -> std::optional<tref> {
		for (; k <= last_counted; ++k) {
			tref value = nullptr;
			if (is_float) value = constant((down ? "-" : "")
				+ std::to_string(k) + ".0", type);
			else if (static_cast<size_t>(std::bit_width(down ? k - 1 : k))
				<= (is_signed ? width - 1 : width))
			{
				digits d(width);
				for (size_t i = 0; i < width && i < 32; ++i) d[i] = k >> i & 1;
				value = number(down ? negative(d) : d, type);
			}
			// a small type does not hold it
			if (!value) break;
			const tref left = with(value);
			if (tau::get(left).equals_F()) continue;
			const auto ok = sat(left);
			if (!ok) return std::nullopt;
			if (*ok) return value;
			if (!is_float) { ++k; break; }
		}
		return nullptr;
	};
	auto up_to = [&](const digits& k) {
		return build_bf_lteq<node>(bits, number(k, plain)); };
	auto down_to = [&](const digits& k) {
		return build_bf_gteq<node>(bits, number(negative(k), plain)); };
	auto up_or_down_to = [&](const digits& k) {
		return tau::build_wff_or(up_to(k), tau::build_wff_and(
			down_to(digits(width)),
			build_bf_lteq<node>(bits, number(negative(k), plain))));
	};
	// The least k of at most `longest` digits with which `reach`(k) leaves an
	// answer, found by its length and then digit by digit from the top; empty
	// when there is none, nullopt when a question is open.
	auto least = [&](size_t length, size_t longest, const auto& reach)
		-> std::optional<digits>
	{
		auto reached = [&](digits k, size_t i) {
			std::fill_n(k.begin(), i, true);
			return sat(tau::build_wff_and(fm, reach(k)));
		};
		for (;; ++length) {
			if (length > longest) return digits{};
			const auto ok = reached(digits(width), length);
			if (!ok) return std::nullopt;
			if (*ok) break;
		}
		digits k(width);
		if (length) k[length - 1] = true;
		for (size_t i = length ? length - 1 : 0; i-- > 0; ) {
			const auto ok = reached(k, i);
			if (!ok) return std::nullopt;
			k[i] = !*ok;
		}
		return k;
	};
	unsigned up = 1, down = 1;
	if (const auto first = counted(false, up); !first || *first)
		return first.value_or(nullptr);
	if (is_float) {
		if (const auto first = counted(true, down); !first || *first)
			return first.value_or(nullptr);
		// -0.0 is another value than 0.0
		const auto k = least(0, width - 1, up_or_down_to);
		if (!k || k->empty()) return nullptr;
		const tref value = number(*k, type);
		const auto ok = sat(with(value));
		return !ok ? nullptr : *ok ? value : number(negative(*k), type);
	}
	auto places = [](unsigned k) {
		return static_cast<size_t>(std::bit_width(k)); };
	const auto k = least(places(up), is_signed ? width - 1 : width, up_to);
	if (!k || !k->empty()) return k ? number(*k, type) : nullptr;
	if (!is_signed) return nullptr;
	if (const auto first = counted(true, down); !first || *first)
		return first.value_or(nullptr);
	const auto below = least(places(down), width, down_to);
	return below && !below->empty() ? number(negative(*below), type) : nullptr;
}

// THE ONE PLACE that chooses among the values which leave an answer: of the
// uninterpreted constants of a run (choose_constant_values), and of the outputs
// of a step (solve_step_outputs). @p what names one of them in a message.
//
// The values of @p order are chosen one after the other, each the first with which
// @p cond stays satisfiable, given the values taken before it:
// - 0;
// - a number: the first of 1, 2, 3, ..., then of -1, -2, -3, ..., else the
//   nearest to 0 (nearest_number);
// - a rational (a dense order), where no point need be the nearest: the simplest
//   point, the least denominator, then the least magnitude: the endpoints of
//   the constants of the condition cut the order into cells, every point of a
//   cell gives the condition the same truth, and the first cell's point,
//   simplest first, with which the condition stays satisfiable is that point
//   (pack_dense_order_candidates);
// - sbf, tau and every other type, which have no order of their values:
//   the least value where there is one, else 1, else, of a type whose
//   constants have atoms, the first value that is made of a new atom alone,
//   else the first value in a fixed order that reads only the condition. The atoms
//   of the type's constants in it (sbf: their variables), else those constants,
//   sorted by their printed form, cut the type into rows (minterms), and
//   the values are ordered as their rows are read, first atom first, its
//   positive side first, a row left out before it is taken in. That order
//   extends the Boolean order, and over sbf's atoms it is the canonical
//   order of sbf values (sbf_canonical_compare). The first union of rows
//   that meets @p cond is taken; when none meets it, the rows are cut in
//   two by a splitter of each, and the first union of the cut rows is
//   taken. The rows are searched lazily, a block at a time, with no cap
//   on the atoms: the command's time and memory limits bound the work.
//   A value the solver gives is taken only when @p cond leaves no other, or, of
//   these types, when it lies below all others; where the search does not decide
//   and neither holds, the choice is refused.
// One that @p cond does not read takes the type's zero ({0} of a dense
// order). No form a session prints or orders decides a value. Where
// Tau cannot decide whether a value meets @p cond, the choice is refused
// (UNKNOWN), never another value given.
// When no values meet @p cond, the error has code unsat: a refutation. A
// solver that gives up passes its own error on, and a state the steps above
// rule out is an internal error; neither is unsat.
template <NodeType node>
result<subtree_map<node, tref>> values_nearest_to_0(tref cond,
	const trefs& order, const std::string& what)
{
	using tau = tree<node>;
	result<subtree_map<node, tref>> r;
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
	// the constants and variables, by the owner of its type, as that game
	// decided it.
	auto sat = [&](tref fm) -> std::optional<bool> {
		auto s = is_non_temp_nso_satisfiable<node>(fm);
		if (s.has_value()) return s.value();
		closed_asked = true;
		closed_why.append(std::move(s).report());
		tref closed = close_over_constants<node>(fm, true);
		if (closed) for (tref v : trefs(get_free_vars<node>(closed)))
			closed = tau::build_wff_ex(v, closed);
		return decide_closed_formula<node>(closed, closed_why);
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
		return r.with_error(code::solver_error, "UNKNOWN: " + why,
			{{label::value, shown_name(c)}});
	};
	auto undecided = [&](tref c) {
		return refused(c, "whether a value of " + what + " meets the "
			"condition it is chosen from could not be decided");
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
			"condition has no value of " + what);
		return nullptr;
	};
	subtree_map<node, tref> model;
	tref cur = cond ? cond : tau::_T();
	if (!tau::get(cur).equals_T()) {
		auto some = sat(cur);
		if (!some) r.append(std::move(closed_why));
		if (!some) return r.with_error(code::solver_error,
			"UNKNOWN: whether some value of " + what + " meets the "
			"condition it is chosen from could not be decided");
		// decided: no values meet it, a refutation
		if (!*some) {
			fold_closed();
			return r.with_error(code::unsat,
				"no value of " + what + " meets the condition it is "
				"chosen from");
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
	// whether the generators are atoms, and not whole constants
	bool atoms_alone = true;
	auto generators = [&](size_t tid) {
		trefs gs;
		atoms_alone = true;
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
			else add_gen(k), atoms_alone = false;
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
	// Only the rows between the two values of @p range are searched: what lies in
	// the first is in c, and what lies outside the second is not.
	// With @p only_row the lower bound is 0 and has already failed.
	// Record the upper bound there if no generator cuts it.
	auto least_union = [&](tref c, const trefs& gs,
		const std::pair<tref, tref>& range, tref* only_row = nullptr)
		-> std::optional<tref>
	{
		const size_t n = gs.size();
		auto off = [&](tref m) {
			return tau::build_bf_eq_0(tau::build_bf_and(c, m)); };
		auto on = [&](tref m) {
			return tau::build_bf_eq_0(tau::build_bf_and(
				tau::build_bf_neg(c), m)); };
		tref fixed = cur;
		tref v = range.first;
		std::vector<block> pending{ { tau::build_bf_and(range.second,
			tau::build_bf_neg(range.first)), 0 } };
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
			const bool whole = only_row && j == 0;
			// a generator that does not cut the block has no halves
			for (; j < n; ++j) {
				if (tau::subtree_equals(p, gs[j])) continue;
				tref half = reduce(tau::build_bf_and(p, gs[j]));
				if (!half) return std::nullopt;
				if (!tau::get(half).equals_0()
					&& !tau::subtree_equals(half, p)) break;
			}
			if (j == n) {
				if (whole) *only_row = p;
				tref taken = whole ? with(fixed, c, p)
					: tau::build_wff_and(fixed, on(p));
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
			// Leaving out the whole range would give 0, already tried.
			if (!only_row || j != 0) {
				tref left_out = tau::build_wff_and(fixed, off(p));
				auto ok = sat(left_out);
				if (!ok) return std::nullopt;
				if (*ok) {
					trail.push_back({ fixed, v, pending, p, j });
					fixed = left_out;
					continue;
				}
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
	// An atom that is none of @p gs: with it as one more generator every row of
	// theirs is cut in two. nullptr where the type gives none.
	auto new_atom = [&](const trefs& gs, size_t tid) -> tref {
		tref row = tau::_1(tid);
		for (tref g : gs) row = tau::build_bf_and(row, g);
		row = reduce(row);
		if (!row) return nullptr;
		tref part = nullptr;
		if (tau::get(row).equals_1())
			part = node::ba::splitter_one(get_ba_type_tree<node>(tid));
		else {
			auto sp = atomless_bad_splitter<node>(row);
			if (!sp.has_value()) {
				closed_why.append(std::move(sp).report());
				return nullptr;
			}
			part = sp.value();
		}
		if (const auto atoms = part ? pack_constant_atoms<node>(tid, part)
			: std::nullopt) for (tref a : *atoms)
				if (std::ranges::none_of(gs, [&](tref g) {
					return tau::subtree_equals(a, g); })) return a;
		return nullptr;
	};
	// A splitter of each row of @p gs, joined: with it as one more
	// generator, every row is cut in two, and in an atomless type some
	// union of the cut rows meets a satisfiable cur (a value meets cur as
	// each value of the same part, empty, whole or cut, of each row does).
	// The rows are read in their order, a block that reduces to 0 not cut
	// further, and those outside @p within are left as they are. nullptr when a
	// row has no splitter or does not reduce.
	auto splitter_of_rows = [&](const trefs& gs, size_t tid, tref within) -> tref {
		tref s = tau::_0(tid);
		std::vector<block> pending{ { within, 0 } };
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
	// Under Boolean operators alone, with only constants beside c when unary.
	auto boolean_in = [&](auto&& self, tref n, tref c, bool unary) -> bool {
		if (tau::subtree_equals(n, c) || (!unary && !present(n, c))) return true;
		const auto& t = tau::get(n);
		if (t.equals_0() || t.equals_1() || t.child_is(tau::ba_constant))
			return t.get_ba_type() == tau::get(c).get_ba_type();
		return (t.child_is(tau::bf_and) || t.child_is(tau::bf_or)
				|| t.child_is(tau::bf_xor) || t.child_is(tau::bf_neg)
				|| t.child_is(tau::bf_parenthesis))
			&& std::ranges::all_of(t[0].get_children(), [&](tref x) {
				return self(self, x, c, unary); });
	};
	// The least and the greatest value that the equations of cur leave c where they
	// read nothing else: s(c) = 0 holds exactly from s(0) up to s(1)'. A union is 0
	// where each of its parts is.
	auto range_of = [&](tref c, size_t tid, bool& unary) -> std::pair<tref, tref> {
		tref low = tau::_0(tid), out = tau::_0(tid);
		trefs parts, sides;
		gather_top_conjuncts<node>(cur, parts);
		for (tref p : parts) {
			const auto& t = tau::get(p);
			const bool eq = t.child_is(tau::bf_eq);
			if ((!eq && !unary) || !present(p, c)) continue;
			unary = unary && (eq || t.child_is(tau::bf_neq))
				&& boolean_in(boolean_in, t[0].first(), c, true)
				&& boolean_in(boolean_in, t[0].second(), c, true);
			if (!eq) continue;
			if (!t[0][1].equals_0()) sides.push_back(tau::build_bf_xor(
				t[0].first(), t[0].second()));
			else for (tref x : get_leaves<node>(t[0].first(), tau::bf_or))
				sides.push_back(x);
		}
		for (tref side : sides) {
			if (!present(side, c)
				|| (!unary && !boolean_in(boolean_in, side, c, false))) continue;
			const tref at_0 = reduce(with(side, c, tau::_0(tid)));
			const tref at_1 = reduce(with(side, c, tau::_1(tid)));
			// one that reads another value still open gives no bound yet
			if (!at_0 || !at_1 || std::ranges::any_of(trefs{ at_0, at_1 },
				[](tref x) { return tau::get(x).find_top([](tref n) {
					return is<node, tau::variable>(n)
						|| is_uconst<node>(n); }) != nullptr; }))
			{
				unary = false;
				continue;
			}
			low = tau::build_bf_or(low, at_0);
			out = tau::build_bf_or(out, at_1);
		}
		low = reduce(low), out = reduce(tau::build_bf_neg(out));
		if (!low || !out) {
			unary = false;
			return { tau::_0(tid), tau::_1(tid) };
		}
		return { low, out };
	};
	for (tref c : order) {
		const size_t tid = tau::get(c).get_ba_type();
		tref zero = typed_default_constant<node>(tid);
		tref value = nullptr;
		// Keep the condition of a successful trial for the next value.
		const bool occurs = present(cur, c);
		tref checked = occurs ? nullptr : zero, at_checked = cur;
		auto accepts = [&](tref candidate) {
			tref at = with(cur, c, candidate);
			auto ok = sat(at);
			if (ok && *ok) checked = candidate, at_checked = at;
			return ok;
		};
		std::optional<bool> zero_meets = false;
		if (zero && occurs) zero_meets = accepts(zero);
		if (!zero_meets) return undecided(c);
		if (!occurs || *zero_meets) value = zero;
		else if (pack_type_is_dense_order<node>(tid)) {
			// the simplest point of the values c can take, those
			// after it still free: the first candidate, simplest first,
			// with which the condition stays satisfiable. Every cell is
			// listed: only an endpoint left named or inexact, which type
			// inference rules out (a named point is a constant symbol by
			// then), or a dense order without a lister gives no list.
			auto candidates = pack_dense_order_candidates<node>(tid, cur);
			if (!candidates) return r.with_error(code::internal_error,
				"the points that " + what + " of a dense order can take "
				"were not listed", {{label::value, shown_name(c)}});
			for (tref p : *candidates) {
				auto ok = accepts(p);
				if (!ok) return undecided(c);
				if (*ok) { value = p; break; }
			}
		} else if (pack_type_is_equality_only<node>(tid)) {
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
				auto ok = accepts(p);
				if (!ok) return undecided(c);
				if (*ok) { value = p; break; }
			}
		} else {
			const bool number = pack_type_has_arith_ops<node>(tid)
				&& pack_modular_width<node>(tid);
			// A value the solver gives is taken when cur leaves c no
			// other, or, of a type with no order of its own, none that it
			// does not lie below. Otherwise it is the nearest number, or
			// the first value of the order of the rows
			// of the generators that is a union of rows and meets cur; when
			// no union meets it, the first over the rows cut in two by a
			// splitter of each. Any other value the solver gives is never
			// taken. cur is satisfiable (checked above, and kept so by each
			// value taken), so a solver that gives no value of c gave up:
			// its own error is passed on, never as a refutation (a model
			// without c is an internal error, solved_value).
			report why;
			// bounds that are one value leave no other, and need no solver
			bool unary = !number && pack_type_is_atomless<node>(tid);
			const auto range = number ? std::pair<tref, tref>{}
				: range_of(c, tid, unary);
			const bool fixed = range.first
				&& tau::subtree_equals(range.first, range.second);
			// In an atomless algebra the infimum of a satisfiable unary
			// conjunction is the lower bound of its equations. Here 0 failed.
			const bool no_least = unary && zero && tau::get(zero).equals_0()
				&& tau::get(range.first).equals_0();
			// Where no least value exists, 1 comes before every proper
			// union of rows. It is itself a union of whole rows.
			if (no_least && tau::get(range.second).equals_1()) {
				const tref one = tau::_1(tid);
				const auto ok = accepts(one);
				if (!ok) return undecided(c);
				if (*ok) value = one;
			}
			tref only_row = nullptr;
			tref v = value ? value : fixed ? range.first
				: no_least ? nullptr : solved_value(cur, c, why);
			std::optional<bool> other = false;
			if (v && !value && !fixed) other = sat(tau::build_wff_and(cur, number
				? tau::build_bf_neq(c, v)
				: tau::build_wff_neg(build_bf_lteq<node>(v, c))));
			if (v && other && !*other) value = v;
			else if (number) {
				value = nearest_number<node>(cur, c, sat);
				if (!value) return undecided(c);
			}
			else if (const trefs gs = generators(tid);
				const std::optional<tref> least = least_union(c, gs, range,
					no_least ? &only_row : nullptr))
			{
				value = no_least ? nullptr : *least;
				// the first union is the least value where there is one
				const tref one = tau::_1(tid);
				// Without a union of whole rows, 1 is ruled out too.
				if (value && !tau::get(value).equals_1()) {
					const auto above = sat(tau::build_wff_and(cur,
						tau::build_wff_neg(build_bf_lteq<node>(value, c))));
					if (!above) return undecided(c);
					if (*above) {
						const auto ok = accepts(one);
						if (!ok) return undecided(c);
						value = *ok ? one : nullptr;
					}
				}
				if (!value) {
					// The first union of the rows of @p names cut in two each,
					// so that values between them are let in, where no
					// union of the rows themselves, @p first, meets cur;
					// nullptr for none
					auto over = [&](const trefs& names, tref first,
						const std::pair<tref, tref>& range, tref row)
						-> std::optional<tref>
					{
						if (first) return first;
						// without a constant in cur nothing tells yet
						// whether those of the type have atoms
						tref sp = atoms_alone ? new_atom(names, tid) : nullptr;
						if (!sp) sp = row ? splitter_of_rows({}, tid, row)
							: splitter_of_rows(names, tid, range.second);
						if (!sp) return std::nullopt;
						// Every proper nonzero part of the only row meets
						// the same unary tests. Leave out its positive half.
						if (row) {
							tref part = reduce(tau::build_bf_and(row,
								tau::build_bf_neg(sp)));
							if (!part) return std::nullopt;
							return part;
						}
						trefs cut = names;
						cut.push_back(sp);
						return least_union(c, cut, range);
					};
					// A value that needs no name of the condition is made
					// without them, so one that says nothing changes nothing.
					// Neither a fresh atom nor its complement fits
					// strictly inside one row of the named atoms.
					std::optional<tref> found = nullptr;
					if (atoms_alone && !only_row && (!gs.empty()
						|| !tau::get(range.first).equals_0()
						|| !tau::get(range.second).equals_1()))
					{
						const std::pair all{ tau::_0(tid), tau::_1(tid) };
						// The unions over no names are 0 and 1. Both failed.
						found = over({}, nullptr, all, nullptr);
					}
					if (found && !*found) found = over(gs, *least, range, only_row);
					if (!found) return undecided(c);
					value = *found;
				}
				// some union of the cut rows meets the satisfiable cur
				// (splitter_of_rows): none is a state the steps above
				// rule out
				if (!value) {
					r.append(std::move(why));
					return r.with_error(code::internal_error, "no "
						"value in the order of the values of " + what
						+ " meets the condition it is chosen from, which "
						"some value meets",
						{{label::value, shown_name(c)}});
				}
			} else {
				// the search did not decide, and no value is known to be
				// the least
				if (v || no_least) return undecided(c);
				demote_errors_with_code(why, code::unsat);
				const code failed = last_error_code(why)
					.value_or(code::solver_error);
				r.append(std::move(why));
				return r.with_error(failed, "Tau's solver gives no value "
					"of " + what + " for the condition it is chosen from, "
					"which some value meets, and the first such value "
					"could not be decided",
					{{label::value, shown_name(c)}});
			}
		}
		// Every branch above takes a value that keeps cur satisfiable: one
		// that does not, or none, is a state the steps above rule out.
		const std::optional<bool> meets = !value ? false
			: value == checked ? true : accepts(value);
		if (!meets) return undecided(c);
		if (!*meets) return r.with_error(code::internal_error,
			"the value chosen for " + what + " does not meet the condition it "
			"is chosen from, which some value meets",
			{{label::value, shown_name(c)}});
		cur = at_checked;
		model.emplace(c, value);
	}
	for (tref c : order) if (!model.contains(c)) model.emplace(c,
		typed_default_constant<node>(tau::get(c).get_ba_type()));
	fold_closed();
	return r.with_value(std::move(model));
}

// The values a run takes for its uninterpreted constants @p constants, and for
// those @p cond reads, in the order of their names (values_nearest_to_0): at
// setup from the condition the game is won for, and for a part of a revision
// from its constraints.
template <NodeType node>
result<std::vector<std::pair<htref, htref>>> choose_constant_values(
	tref cond, const trefs& constants)
{
	using tau = tree<node>;
	result<std::vector<std::pair<htref, htref>>> r;
	trefs order;
	for (const trefs& cs : { constants, constants_of<node>(cond) })
		for (tref c : cs) if (std::ranges::none_of(order, [&](tref o) {
			return tau::subtree_equals(o, c); })) order.push_back(c);
	std::ranges::stable_sort(order, {}, [](tref c) {
		return tau::get(tau::get(c).find_top(is_uconst<node>))
			.get_string(); });
	TAU_TRY(auto model, values_nearest_to_0<node>(cond, order,
		"an uninterpreted constant"));
	std::vector<std::pair<htref, htref>> chosen;
	for (tref c : order)
		chosen.emplace_back(tau::geth(c), tau::geth(model.at(c)));
	return r.with_value(std::move(chosen));
}

template <NodeType node>
static tref decide_time_constraints(tref f, const int_t t);

// The message of a build or a step that failed because a strategy encoding
// is too large to execute, from @p rep, which holds the refusal
// (strategy_refusal_in); empty when it holds none.
inline std::string encoding_too_large_message(const report& rep) {
	const std::string why = ::idni::tau_lang::strategy_refusal_in(rep);
	if (why.empty()) return {};
	return why + std::string(::idni::tau_lang::strategy_too_large_marker);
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
	// show in place of its compiled clauses (written_form)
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
	const tref spec_as_given = spec;
	// The answer without a verdict, the error `msg` with code `c`. No error
	// of the report reads as a refutation: one nested in a failure that did
	// not decide the answer (the solver found no model before a budget
	// stopped it, say) becomes a warning.
	auto no_verdict = [&r](code c, std::string_view msg) {
		demote_errors_with_code(r.report(), code::unsat);
		return r.with_assert_check_error(c, msg);
	};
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
			auto kept = i.value().keep_written_outputs(spec);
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
	if (reads_constants(spec)) {
		auto cond_r = ltl_constants_condition<node>(spec);
		tref cond = cond_r.has_value() ? cond_r.value() : nullptr;
		if (!cond || tau::get(cond).equals_F()) {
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
	if (!game_constants.empty()) {
		spec_with_constants = spec;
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
		&data_strategy, true, &unrealizable))> by_game;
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
		interpreter i{ ctx_eff };
		i.bool_carrier_ = get_ba_type_id<node>(bool_carrier_type<node>());
		i.constants_ = game_constants;
		i.constant_order_ = constant_order;
		i.text_constants_ = text_constants;
		i.written_terms_ = written_terms;
		// the Mealy view, when the strategy plays one
		if (view) i.cached_solution = std::move(view);
		i.provider_ = std::move(provider);
		i.compute_lookback_and_initial();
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
				&part_strategy, true, &part_unrealizable);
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
	const bool may_split = !witness_ltl_route;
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
		: ltl_to_safety_formula_full<node>(spec, &data_strategy, true,
			&unrealizable);
	// The whole spec gives no strategy: the parts are tried second, as
	// the verdict tries them, and play when each gives one. The whole
	// is then a rejected candidate; otherwise its answer stands, and
	// the reports of the parts are dropped.
	if (!parts_first && may_split
		&& (!full.has_value() || !data_strategy))
	{
		if (auto providers = part_providers(); !providers.empty()) {
			append_rejected_candidate(r, "the specification as one "
				"game has no strategy; its parts each play their "
				"own", TAU_TO_STR(spec), std::move(full).report());
			return play_parts(std::move(providers));
		}
		part_reports.clear();
	}
	// The strategy chooses every step's outputs.
	if (full.has_value() && data_strategy) {
		r.merge(std::move(full));
		std::optional<ltl_aba_solution<node>> view;
		if (data_strategy->view) view = *data_strategy->view;
		return play_game(std::make_shared<
			data_game_step_provider<node>>(
				std::move(data_strategy), spec), std::move(view));
	}
	// No strategy refutes the spec only when it was shown unrealizable
	// on the way. Any other failure (a give-up, a refusal) leaves it
	// undecided, and the answer keeps its code.
	const code failed = last_error_code(full.report())
		.value_or(code::solver_error);
	const bool gave_up = !full.has_value(), goal = witness_ltl_route
		|| block_route || realizability_has_game_operators<node>(spec);
	// a formula for the steps says that a strategy exists, though the game on it
	// gives no player
	const bool exists = !gave_up && full.value().first;
	const std::string too_large = failed == code::out_of_range
		? encoding_too_large_message(full.report()) : std::string{};
	r.append(std::move(full).report());
	const std::string no_strategy = "Tau specification is not executable: "
		+ (too_large.empty() ? "no strategy was synthesised (see "
			"`realizable`)" : too_large);
	if (unrealizable) return r.with_assert_check_error(code::unsat,
		gave_up ? no_strategy : goal ? "Tau specification is not "
			"executable: it is unrealizable, no choice of output values "
			"keeps it for all inputs" : "Tau specification is unsat");
	return no_verdict(failed == code::unsat ? code::solver_error : failed,
		gave_up || goal || exists ? no_strategy : "UNKNOWN: whether the Tau "
			"specification is realizable could not be decided, so it "
			"cannot be executed");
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
	interpreter i{ ctx };
	i.bool_carrier_ = get_ba_type_id<node>(bool_carrier_type<node>());
	// a table holds no specification to read these from
	i.lookback = lookback;
	i.highest_initial_pos = highest_initial_pos;
	// so that a step-0 lookback atom is asked once its steps are there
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
			// (`i2[t] = 7 && o1[t] = 7`)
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

// preferred_outputs of the outputs of `rule`, at each of its steps: `o[t] = value`,
// and `o[t] = o[t-1]` for `prev`.
template <NodeType node>
result<trefs> output_preferences_of_rule(tref rule) {
	using tau = tree<node>;
	result<trefs> r;
	if (output_prefer_param.empty()) return r.with_value(trefs{});
	std::vector<std::pair<std::string, size_t>> outs;
	assignment<node> before;
	for (tref v : tau::get(rule).select_top(is_child<node, tau::io_var>)) {
		if (tau::get(v).is_input_variable()) continue;
		const std::pair out(get_var_name<node>(v), tau::get(v).get_ba_type());
		if (std::ranges::contains(outs, out)) continue;
		outs.push_back(out);
		before.emplace(build_out_var_at_n<node>(out.first, 0, out.second),
			build_out_var_at_t_minus<node>(out.first, 1, out.second));
	}
	TAU_TRY(const auto wishes, preferred_outputs<node>(outs, 1, before));
	trefs atoms;
	for (const auto& [name, value] : wishes) {
		const size_t tid = std::ranges::find(outs, name,
			&std::pair<std::string, size_t>::first)->second;
		atoms.push_back(build_bf_eq<node>(build_out_var_at_t<node>(
			build_var_name<node>(name), tid), value));
	}
	return r.with_value(std::move(atoms));
}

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

// The outputs of step @p t that @p fm, a formula over them, asks for; nullopt
// when it has no solution. Each is chosen as README says ("Execution"),
// in the order of the names (values_nearest_to_0). Without a
// choice are an output that an equation gives its value, and the update
// stream `u`, which takes the greatest (solution_with_max_update). The values
// a strategy starts from before step 0 are chosen alike, step by step.
template <NodeType node>
result<std::optional<solution<node>>> nearest_step_outputs(tref fm, int_t t) {
	using tau = tree<node>;
	result<std::optional<solution<node>>> r;
	auto none = [&](report why) {
		append_rejected_candidate(r, "the step has no solution",
			TAU_TO_STR(fm), std::move(why));
		return r.with_value(std::nullopt);
	};
	solution<node> out;
	TAU_TRY(fm, propagate_step_definitions<node>(fm, out));
	const tref u = build_out_var_at_n<node>("u", t, tau_type_id<node>());
	if (tau::get(fm).find_top([&](tref n) {
		return tau::subtree_equals(n, u); }))
	{
		auto greatest = solution_with_max_update<node>(fm,
			std::max<int_t>(t, 0));
		if (!greatest.has_value() && report_refutes(greatest.report()))
			return none(std::move(greatest).report());
		TAU_TRY(auto found, std::move(greatest));
		if (auto it = found.find(u); it != found.end()) {
			out.emplace(u, it->second);
			fm = rewriter::replace<node>(fm,
				subtree_map<node, tref>{ { u, it->second } });
		}
	}
	trefs open;
	for (tref v : get_free_vars<node>(fm)) open.push_back(tau::get(tau::bf, v));
	// a bit in which a game remembers what is asked comes after the outputs
	std::ranges::stable_sort(open, {}, [](tref x) {
		const tref v = tau::trim(x);
		const std::string& name = get_var_name<node>(v);
		return std::tuple{ is_io_var<node>(v) ? get_io_time_point<node>(v) : 0,
			is_remembered_bit_name(name), name };
	});
	std::vector<trefs> groups, asked;
	if (open.size() > 1) {
		// Normalization can put several equations into one union equal
		// to zero. Let the same variables join its members and the
		// other conjuncts in one partition.
		trefs clauses;
		for (tref c : get_cnf_wff_clauses<node>(fm)) {
			if (!tau::get(c).child_is(tau::bf_eq))
				clauses.push_back(c);
			else for (tref p : equation_parts<node>(c,
				[](tref) { return joining{}; })) clauses.push_back(p);
		}
		groups = independent_conjuncts<node>(clauses, open, asked, true);
	}
	auto choose = [](tref part, const trefs& order) {
		return values_nearest_to_0<node>(part, order, "an output"); };
	auto chosen = groups.empty() ? choose(fm, open)
		: solve_groups<node>(groups, asked, choose);
	if (!groups.empty() && !chosen.has_value() && !report_refutes(chosen.report())) {
		auto whole = choose(fm, open);
		if (whole.has_value() || report_refutes(whole.report())) {
			append_rejected_candidate(r, "choice in independent parts",
				TAU_TO_STR(fm), std::move(chosen).report());
			chosen = std::move(whole);
		} else chosen.append(std::move(whole).report());
	}
	if (!chosen.has_value() && report_refutes(chosen.report()))
		return none(std::move(chosen).report());
	TAU_TRY(auto values, std::move(chosen));
	out.merge(values);
	return r.with_value(std::move(out));
}

// nearest_step_outputs with the values `output-prefer` asks for first, each
// kept where it leaves an answer beside those before it; `memory` and `offset`
// are those of output_preference_atoms.
template <NodeType node>
result<std::optional<solution<node>>> solve_step_outputs(tref fm, int_t t,
	const assignment<node>& memory, int_t offset)
{
	using tau = tree<node>;
	result<std::optional<solution<node>>> r;
	TAU_TRY(const trefs wishes, output_preference_atoms<node>(fm, t, memory,
		offset));
	for (tref wish : wishes) {
		const tref with = tau::build_wff_and(fm, wish);
		TAU_TRY(const bool left, is_non_temp_nso_satisfiable<node>(with));
		if (left) fm = with;
	}
	TAU_TRY(auto out, nearest_step_outputs<node>(fm, t));
	return r.with_value(std::move(out));
}

/// Whether nothing a revised specification asks depends on the stream of a name at
/// a step before the revision at which the run has no value of it
/// (data_game_step_provider::prior_values).
using unread_step = std::function<bool(const std::string&, int_t)>;

/**
 * @brief Plays a strategy of the data game: each step's outputs are among
 * the ones the strategy leaves for the history in memory and the step's
 * inputs, chosen by nearest_step_outputs.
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
	// The rule on its written clock. A two-stage rule keeps the two
	// bodies apart until reset or a revision with a different clock.
	htref initial, repeating;
	size_t first_steps = 0;
	// A rule already known to ask the same at every step.
	bool uniform = false;
	const char* restart_error = nullptr;
	tref from_start() const {
		if (!initial) return spec->get();
		if (!repeating) return initial->get();
		return build_wff_always<node>(body_asking<node>({
			{ initial->get(), first_steps }, { repeating->get() } }, 0));
	}
	// The absolute step the strategy's step 0 is: a revision re-solves
	// the game from the step it is made at.
	int_t offset = 0;

	// Plays `s`, solved for `fm` from the absolute step `start`.
	explicit data_game_step_provider(
		std::shared_ptr<data_game_strategy<node>> s, tref fm = nullptr,
		int_t start = 0)
		: strategy(std::move(s)), at(opening()),
		  spec(fm ? tree<node>::geth(fm) : nullptr), offset(start) {}

	// The start of a play. It chooses among the moves: the Mealy view of a
	// strategy, which has one for each case, is there to be shown and written out.
	typename data_game_strategy<node>::place opening() const {
		return strategy->opening(true); }

	std::shared_ptr<step_provider<node>> clone() const override {
		return std::make_shared<data_game_step_provider>(*this);
	}

	// Why no step can be played, where a reset left it so.
	result<void> played_after_reset() {
		result<void> r;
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
		return r.with_value();
	}

	// The values of @p memory by the strategy's own steps, and the choice
	// among those left at a step.
	auto values_of(const assignment<node>& memory) const {
		return [&memory, this](const std::string& name, size_t tid, bool input,
			int_t time) -> tref
		{
			tref key = input
				? build_in_var_at_n<node>(name, time + offset, tid)
				: build_out_var_at_n<node>(name, time + offset, tid);
			auto it = memory.find(key);
			return it == memory.end() ? nullptr : it->second;
		};
	}
	static result<std::optional<solution<node>>> chosen(tref fm, int_t t) {
		return nearest_step_outputs<node>(fm, t); }

	// @p out, keyed by the strategy's own step, keyed by step @p time_point.
	solution<node> at_run_step(solution<node> out, int_t time_point) const {
		if (!offset) return out;
		const int_t t = time_point - offset;
		solution<node> moved;
		for (const auto& x : strategy->streams) {
			auto var = [&](int_t at) { return x.input
				? build_in_var_at_n<node>(x.name, at, x.tid)
				: build_out_var_at_n<node>(x.name, at, x.tid); };
			if (auto it = out.find(var(t)); it != out.end())
				moved.emplace(var(time_point), it->second);
		}
		return moved;
	}

	result<std::optional<solution<node>>> produce(const trefs&,
		const assignment<node>& memory, int_t time_point, int_t) override
	{
		result<std::optional<solution<node>>> r;
		TAU_TRY_VOID(played_after_reset());
		const int_t t = (int_t)time_point - offset;
		std::vector<std::pair<std::string, size_t>> outs;
		for (const auto& x : strategy->streams)
			if (!x.input && !x.own) outs.emplace_back(x.name, x.tid);
		TAU_TRY(const auto wishes, preferred_outputs<node>(outs,
			(int_t)time_point, memory));
		TAU_TRY(auto out, strategy->step(at, values_of(memory), t, chosen,
			wishes));
		return r.with_value(std::optional<solution<node>>(
			at_run_step(std::move(out), time_point)));
	}

	result<std::vector<solution<node>>> admissible(
		const assignment<node>& memory, int_t time_point, size_t most) override
	{
		result<std::vector<solution<node>>> r;
		TAU_TRY_VOID(played_after_reset());
		TAU_TRY(auto all, strategy->admissible(at, values_of(memory),
			time_point - offset, chosen, most));
		for (auto& one : all) one = at_run_step(std::move(one), time_point);
		return r.with_value(std::move(all));
	}

	// The values before `time_point` a strategy `next` over the same or
	// other streams starts from, prior[s][k-1] the value of its stream s
	// k steps before: from the first of `parts` that plays a stream of
	// that name and type, the values its strategy started from before its
	// first step, else from memory; 0 for a stream no part has and for a step
	// at which @p unread says nothing depends on it. nullopt when one is not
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

	std::optional<trefs> read_set(const trefs& vars,
		const assignment<node>& memory, int_t time_point) const override
	{
		const auto names = strategy->reads(at, values_of(memory),
			time_point - offset);
		trefs read;
		for (tref v : vars)
			if (names.contains(get_var_name<node>(v))) read.push_back(v);
		return read;
	}
	std::optional<size_t> strategy_state() const override {
		return strategy->state(at);
	}
	std::function<void()> place() override {
		return [this, was = at]() mutable { at = std::move(was); };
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
	// whether it gave a formula that keeps the spec, and no strategy
	bool formula_only_after_reset = false;
	// what solving it again reported
	report reset_report;
	bool needs_restart() const {
		return spec && (offset || unsolved_after_reset);
	}
	void reset() override { reset_from_start(needs_restart()); }
	void reset_from_start(bool solve_from_start) {
		unsolved_after_reset = unrealizable_after_reset = false;
		formula_only_after_reset = false;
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
				formula_only_after_reset = full.has_value()
					&& !unrealizable && std::get<0>(*full);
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
		if (!unsolved_after_reset) at = opening();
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

	// The parts share no output, so each answer of one stands beside each of
	// the others that has the same inputs.
	result<std::vector<solution<node>>> admissible(
		const assignment<node>& memory, int_t time_point, size_t most) override
	{
		result<std::vector<solution<node>>> r;
		std::vector<solution<node>> all(1);
		for (auto& part : parts) {
			TAU_TRY(const auto some, part->admissible(memory, time_point, most));
			std::vector<solution<node>> beside;
			for (const auto& x : all) for (const auto& y : some) {
				if (beside.size() == most) break;
				if (std::ranges::any_of(y, [&](const auto& of) {
					const auto it = x.find(of.first);
					return it != x.end() && !tree<node>::subtree_equals(
						it->second, of.second); })) continue;
				beside.push_back(x);
				beside.back().insert(y.begin(), y.end());
			}
			all = std::move(beside);
		}
		return r.with_value(std::move(all));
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

	std::optional<trefs> read_set(const trefs& vars,
		const assignment<node>& memory, int_t time_point) const override
	{
		trefs read;
		std::unordered_set<tref> seen;
		for (const auto& part : parts) {
			auto some = part->read_set(vars, memory, time_point);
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
	whole_or_nothing taken(*this);
	return taken.keep_with(take_step_(values));
}

template <NodeType node>
result<typename interpreter<node>::step_result>
interpreter<node>::take_step_(const assignment<node>& values) {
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
	// The step after the last time point Tau represents, or a step the
	// specification would be decided at past it (run_reach), is refused
	// before the step counter or the steps the specification reads would
	// wrap around to negative time points.
	if (time_point >= last_time_point
		|| formula_time_point >= last_time_point)
	{
		return r.with_error(code::unsupported_operation,
			"the run needs a time point past "
			+ std::to_string(last_time_point)
			+ ", the last one Tau represents, at step "
			+ std::to_string(time_point) + " with a lookback of "
			+ std::to_string(lookback));
	}
	LOG_TRACE << "step/values: " << LOG_VAL(values);
	// Deferred from the previous step's tail -- see the note above its
	// return: sweeping there frees the just-returned output map's nodes.
	// `values` (this step's inputs) is a caller-built local the sweep
	// cannot see through collect_live_refs, so it is pinned explicitly.
	maybe_gc(&values);

	// A step that fails commits nothing: its writes to memory are undone.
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
	// So is the move of its strategy (step_provider::place).
	struct strategy_undo {
		std::function<void()> put_back;
		const bool& committed;
		~strategy_undo() {
			if (!committed && put_back) put_back();
		}
	} strategy{ provider_->place(), mem.committed };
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
		// The run chooses its outputs. A value given for one would stay in
		// memory beside the value played, and the next steps would read it.
		if (tau::get(var).is_output_variable())
			return r.with_error(code::invalid_argument,
				"a step takes the values of inputs, and the run chooses "
				"those of outputs", {{label::name, get_var_name<node>(var)}});
		// If there is at least one input, continue automatically in execution
		auto_continue = true;
		// An input is read with the constants at the values the run chose
		// (one value for the whole run), also inside its `{ }` blocks.
		auto read_r = read_input_constants(value);
		TAU_TRY(tref read, std::move(read_r));
		mem.set(var, carried(var, read));
	}
	inputs_from_text_.clear();
	inputs_texts_.clear();

	bool has_this_stream = has_this_input_stream();
	// If the "this" input stream is present, write the current spec into it
	if (has_this_stream) {
		if constexpr (!pack_has_tau_ba_v<node>) {
			return r.with_error(code::unsupported_operation,
				"the `this` stream needs the type tau, which this "
				"build does not have");
		} else {
			// the specification this step follows, with the values the
			// run has played in it
			// A compiled value of type tau (a run of a term, an update
			// that is a union or a complement) is fed back as written:
			// its hidden streams only decide realizability and enter no
			// value (written_form).
			// The hidden choices of the last revision are read back as
			// constants first (with_choices_written): the value is the
			// union over them. A specification with no exact written
			// form stops the step with the reason. The printed
			// specification takes the same path (spec_as_shown).
			std::string why;
			tref packed = spec_as_shown(current_spec_fm(), why);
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

	std::optional<solution<node>> produced;
	{
		auto sc = r.open("produce_step_solution");
		auto from_provider = r.merge_take(provider_->produce({}, memory,
			time_point, formula_time_point));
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
	LOG_DEBUG << "Solution of the step: " << LOG_VAL(*produced);
	solution<node> global;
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
	// An output no strategy names is asked for nothing, and is 0.
	for (const auto& [o, _] : outputs) {
		const size_t type = ctx.type_of(o);
		tref ot = build_out_var_at_n<node>(get_var_name_node<node>(o),
			time_point, type);
		if (global.contains(ot)) continue;
		tref zero = pack_zero_constant<node>(type);
		if (!zero) zero = tau::_0(type);
		mem.emplace(ot, zero);
		global.emplace(ot, zero);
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
	record_broken_ways(completed_time_point);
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
	if (auto reads = provider_->read_set(step_inputs, memory,
		(int_t)time_point))
	{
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
	// A fixed step (o[3]) is read for the whole run, so an entry at or
	// below highest_initial_pos is never evicted.
	//
	// Every other entry is read through a shift back from the step being
	// played, at most lookback steps before formula_time_point, which never
	// goes down: an entry below that window is read by no later step.
	//
	// However, run()'s driver calls update() *after* step() returns,
	// referencing completed_time_point (== old time_point) via a literal
	// shift such as `o2[-1]` (see run()'s use of `time_point - 1` and
	// is_memory_access_valid). That is a step later than this function
	// sees, so never evict the step that was just completed -- only
	// entries strictly older than it -- giving such a caller one full
	// step to reference it before it is gone.
	const int_t oldest_needed = std::min(
		std::min(formula_time_point, completed_time_point + 1) - lookback,
		completed_time_point);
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
	// ctx.{types,inputs,outputs} hold htrefs directly; bintree<node>::gc()
	// preserves their nodes via M's non-expired weak_ptr entries, no walk
	// needed.
	for (auto& [k, v] : memory)  { keep.insert(k); keep.insert(v); }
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
	// ba_types::type_trees() and the io_context maps hold htrefs — gc() preserves their nodes via M's non-expired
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

// @p f with each time constraint (`[t > 3]`) decided at step @p t: a rule holds
// them as written, and the solver takes none.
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

// @p body with each of its time constraints that is the same at every step from step
// @p from on decided.
template <NodeType node>
static tref constraints_decided_from(tref body, const int_t from) {
	using tau = tree<node>;
	subtree_map<node, tref> values;
	for (tref c : tau::get(body).select_top(is<node, tau::constraint>)) {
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
	if (values.empty()) return body;
	use_hooks_guard<node> hooks_on(true);
	return tau::reget(rewriter::replace<node>(body, values));
}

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
		tref decided = constraints_decided_from<node>(body, from);
		if (decided == body || tau::get(decided).equals_F()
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
// that step still to be chosen let the run off those rules before it.
template <NodeType node>
static tref fixed_steps_asked_until_played(tref fm, const int_t from) {
	using tau = tree<node>;
	subtree_map<node, tref> statements;
	for (tref aw : tau::get(fm).select_top(is_child<node, tau::wff_always>)) {
		tref body = tau::trim2(aw);
		if (goal_body_nests_temporal<node>(body)) continue;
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
// not count. Where an always statement nests a temporal operator, a first step counts at
// later ones too, so each comparison is written out in its place: `O (i2[t-1] = 1)` as
// `O ([t = 2] || i2[t-1] = 1 && [t >= 3])`. nullptr when nothing looks back, a goal does
// without @p goals or nests a temporal operator, the value of an output is missing, or a
// first step cannot hold with the values played, which sets @p cannot_hold. A goal that
// reads no step before @p from stays as it is.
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
	// @p body with each comparison that looks back written out in its place; nullptr
	// where it reads a value the run does not have
	auto comparisons_written_out = [&](tref body) -> tref {
		const tref t = tau::get(tau::ctnvar, relative_time_variable<node>(body));
		auto step = [](int_t u) { return tau::get_num(static_cast<size_t>(u)); };
		subtree_map<node, tref> said;
		for (tref c : tau::get(body).select_top(is_aba_comparison<node>)) {
			const int_t k = lookback(c);
			if (k == 0) continue;
			trefs ways{ tau::build_wff_and(c,
				tau::build_wff_ctn_gteq(t, step(from + k))) };
			for (int_t u = from; u < from + k; ++u) {
				subtree_map<node, tref> before;
				for (tref v : tau::get(c).select_top(
					is_child<node, tau::io_var>))
				{
					const int_t at = u - get_io_var_shift<node>(v);
					if (is_io_initial<node>(v) || at >= from) continue;
					const tref name = get_var_name_node<node>(v);
					const size_t type = tau::get(v).get_ba_type();
					before.emplace(v, tau::trim(tau::get(v).is_input_variable()
						? build_in_var_at_n<node>(name, at, type)
						: build_out_var_at_n<node>(name, at, type)));
				}
				const tref here = played(rewriter::replace<node>(c, before));
				if (tau::get(here).find_top([&](tref v) {
					return is_child<node, tau::io_var>(v)
						&& is_io_initial<node>(v)
						&& get_io_time_point<node>(v) < from; }))
							return nullptr;
				ways.push_back(tau::build_wff_and(here,
					tau::build_wff_ctn_eq(t, step(u))));
			}
			said.emplace(c, build_wff_or<node>(ways));
		}
		return rewriter::replace<node>(body, said);
	};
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
		if (goal_body_nests_temporal<node>(body)) {
			body = comparisons_written_out(body);
			if (!body) return nullptr;
			changed = true;
			if (!whole) return tau::build_wff_always(body);
			bodies[i] = { body };
			return st;
		}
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

// @p f for every value of the variables @p vars; nullptr when a quantifier stays.
template <NodeType node>
static tref for_every_value(tref f, const trefs& vars) {
	for (tref v : vars) f = build_wff_all<node>(v, f, false);
	auto n = normalize_non_temp<node>(f);
	return n.has_value()
		&& !tree<node>::get(n.value()).find_top(is_quantifier<node>)
			? n.value() : nullptr;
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
tref shift_time_constraints(tref f, const int_t by, const bool update)
{
	using tau = tree<node>;
	if (!by && !update) return f;
	subtree_map<node, tref> moved;
	for (tref c : tau::get(f).select_top(is<node, tau::constraint>)) {
		const auto& rel = tau::get(c)[0];
		const bool num_left = rel[0].is(tau::num);
		if (update && rel[num_left ? 1 : 0].get_string() == run_time_variable)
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

// @p f at step @p t: each io variable read through a shift back from it, and
// each time constraint decided there.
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
	lookback = provider_ ? provider_->lookback() : 0;
	formula_time_point = run_reach(time_point, lookback);
	highest_initial_pos = provider_ ? provider_->highest_fixed_step() : 0;
	quoted_inputs_.clear();
	const tref fm = provider_spec_fm<node>(provider_);
	if (time_point == 0) {
		// the last step at which a time constraint changes, its numeral or
		// the step after it
		int_t last_change = -1;
		bool goal = false;
		if (fm) {
			goal = realizability_has_game_operators<node>(fm);
			for (tref c : tau::get(fm).select_all(
				is<node, tau::constraint>))
				if (const int_t k = constraint_numeral<node>(c); k < last_time_point)
						last_change = std::max(last_change, k
							+ (ctn_holds_at<node>(c, k)
							!= ctn_holds_at<node>(c, k + 1) ? 1 : 0));
		}
		first_steps_until_ = goal || last_change < 0 ? 0
			: run_reach(last_change, std::max<int_t>(1, lookback));
		if (first_steps_until_ > unasked_steps) first_steps_until_ = 0;
	}
	if (fm) note_quoted_update_inputs(fm);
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

/** @internal @copydoc interpreter::running_statements @endinternal */
template <NodeType node>
std::vector<std::pair<tref, int_t>> interpreter<node>::running_statements() const
{
	std::vector<std::pair<tref, int_t>> all;
	auto add = [&](tref fm, int_t start) {
		trefs cs;
		::idni::tau_lang::gather_top_conjuncts<node>(fm, cs);
		for (tref c : cs) all.emplace_back(c, start);
	};
	if (auto dg = std::dynamic_pointer_cast<data_game_step_provider<node>>(
		provider_))
	{
		if (dg->spec) add(dg->spec->get(), dg->offset);
	} else if (auto comp = std::dynamic_pointer_cast<
		composite_step_provider<node>>(provider_))
	{
		for (const auto& part : comp->parts)
			if (part && part->spec) add(part->spec->get(), part->offset);
	}
	return all;
}

/** @internal @copydoc interpreter::running_goals @endinternal */
template <NodeType node>
std::vector<std::pair<tref, int_t>> interpreter<node>::running_goals() const {
	std::vector<std::pair<tref, int_t>> goals;
	// a disjunction is met by a goal it leaves the choice of
	for (const auto& [c, start] : running_statements())
		for (tref goal : get_dnf_wff_clauses<node>(c)) {
			if (!tau::get(goal).child_is(tau::wff_sometimes)) continue;
			std::pair<tref, int_t> g{ goal, start };
			if (std::ranges::find(goals, g) == goals.end())
				goals.push_back(g);
		}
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
				return g.goal && !g.by && g.goal->get() == goal
					&& g.start == start; });
		if (it != goal_records_.end()) kept.push_back(std::move(*it));
		else kept.push_back({ tree<node>::geth(goal), start, false, {} });
	}
	const auto running = running_statements();
	for (goal_record& g : goal_records_) if (g.by && !g.met
		&& std::ranges::find(running, std::pair{ tref(g.by->get()), g.by_start })
			!= running.end()) kept.push_back(std::move(g));
	goal_records_ = std::move(kept);
}

/** @internal @copydoc interpreter::record_goals_asked_at @endinternal */
template <NodeType node>
void interpreter<node>::record_goals_asked_at(int_t j) {
	for (const auto& [c, start] : running_statements()) {
		if (!tau::get(c).child_is(tau::wff_always)
			|| !goal_body_nests_temporal<node>(tau::trim2(c))) continue;
		for (tref part : get_cnf_wff_clauses<node>(
			to_nnf<node>(tau::trim2(c))))
		{
			// `!A || F B`: B is owed where A holds, and by a later step
			// again where it is all that the part says
			trefs now, later;
			bool told = true;
			for (tref d : get_dnf_wff_clauses<node>(part)) {
				const bool goal = tau::get(d).child_is(tau::wff_sometimes);
				tref body = goal ? tau::trim2(d) : d;
				told = told && !goal_body_nests_temporal<node>(body);
				(goal ? later : now).push_back(body);
			}
			if (!told || now.empty() || later.empty()) continue;
			tref a = ::idni::tau_lang::goal_body_at<node>(
				tau::build_wff_sometimes(tau::build_wff_neg(
					tau::build_wff_or(now))), j, start);
			if (!a || ::idni::tau_lang::decide_goal_body<node>(a, j, memory)
				.first != goal_verdict::met) continue;
			tref goal = tau::build_wff_sometimes(tau::build_wff_or(later));
			// one met from now on meets what was owed before too
			if (std::ranges::none_of(goal_records_, [&](const goal_record& g) {
				return g.by && g.goal->get() == goal && g.by->get() == c
					&& g.by_start == start; }))
						goal_records_.push_back({ tau::geth(goal), j, false,
							{}, tau::geth(c), start });
		}
	}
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
	record_goals_asked_at(j);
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

/** @internal @copydoc interpreter::record_broken_ways @endinternal */
template <NodeType node>
void interpreter<node>::record_broken_ways(int_t completed_time_point) {
	const int_t j = completed_time_point;
	for (rule_ways& x : open_ways_) {
		if (j < x.from) continue;
		auto history = history_reader(x.from, j + 1, history_.kept_from(), {},
			true);
		// the run plays the first one
		for (size_t i = 1; i < x.ways.size(); ++i) {
			if (x.broken.contains(i)) continue;
			trefs statements;
			::idni::tau_lang::gather_top_conjuncts<node>(
				x.ways[i]->get(), statements);
			if (std::ranges::any_of(statements, [&](tref s) {
				const tref holds = history.value_at(tau::get(s).child_is(
					tau::wff_always) ? tau::trim2(s) : s, j);
				return holds && tau::get(holds).equals_F(); }))
					x.broken.insert(i);
		}
	}
}

/** @internal @copydoc interpreter::still_asked @endinternal */
template <NodeType node>
tref interpreter<node>::still_asked(tref alt, int_t start) const {
	if (std::ranges::none_of(goal_records_, [](const goal_record& g) {
		return g.met || g.by; })) return alt;
	trefs conjuncts, kept;
	::idni::tau_lang::gather_top_conjuncts<node>(alt, conjuncts);
	bool changed = false;
	for (tref c : conjuncts) {
		if (std::ranges::any_of(get_dnf_wff_clauses<node>(c), [&](tref g) {
			return tau::get(g).child_is(tau::wff_sometimes)
				&& goal_fulfilled(g, start); }))
		{
			LOG_DEBUG << "Goal already met, dropped before the "
				"revision: " << LOG_FM(c);
			changed = true;
			continue;
		}
		kept.push_back(c);
	}
	for (const goal_record& g : goal_records_) if (g.by && !g.met
		&& g.by_start == start
		&& std::ranges::find(conjuncts, g.by->get()) != conjuncts.end()
		&& std::ranges::find(kept, g.goal->get()) == kept.end())
			kept.push_back(g.goal->get()), changed = true;
	if (!changed) return alt;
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
	// the input's text as written, kept for the run (input_texts_of): an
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
result<bool> interpreter<node>::check_stream_types(tref typed) const {
	for (tref v : tau::get(typed).select_top(is_child<node, tau::io_var>)) {
		auto r = check_stream_type(get_var_name<node>(v),
			tau::get(v).get_ba_type(), "the update");
		if (!r.has_value()) return r;
	}
	return result<bool>{ true };
}

/** @internal @copydoc interpreter::check_stream_type @endinternal */
template <NodeType node>
result<bool> interpreter<node>::check_stream_type(const std::string& name,
	size_t type, std::string_view where) const
{
	result<bool> r;
	const size_t running = ctx.type_of(build_canonized_io_var<node>(name));
	if (type == 0 || running == 0 || running == type)
		return r.with_value(true);
	auto type_name = [](size_t t) {
		auto n = get_ba_type_name<node>(t);
		return n.has_value() ? n.value() : std::string("none");
	};
	return r.with_error(code::type_error,
		"a stream has another type than the run gives it; annotate "
		"the stream with the run's type",
		{{label::value, name + type_name(type) + " in " + std::string(where)
			+ ", " + name + type_name(running) + " in the run"}});
}

/** @internal @copydoc interpreter::check_input_stream_types @endinternal */
template <NodeType node>
result<bool> interpreter<node>::check_input_stream_types(
	const std::optional<tau_stream_typing>& typing) const
{
	if (typing) for (const std::string& name : typing->annotated) {
		const auto type = typing->types.find(name);
		if (type == typing->types.end()) continue;
		auto r = check_stream_type(name, type->second, "the input");
		if (!r.has_value()) return r;
	}
	return result<bool>{ true };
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

// Writing out the calls of an input can give a formula or a term over
// specifications. Only the former is itself the main formula of a value.
template <NodeType node>
static result<typename node::constant> input_tau_value(tref text,
	const typename node::constant& original)
{
	using constant = typename node::constant;
	result<constant> r;
	if (tree<node>::get(text).is(tree<node>::bf))
		return tau_value_with_term<node>(original, text);
	if (auto packed = node::ba::pack_tau_ba(text))
		return r.with_value(std::move(*packed));
	return r.with_error(code::type_error, "the input has no value of type tau");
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
		add_called_definitions<node>(with_called, root, called);
		TAU_TRY(auto joined, with_called.get_nso_rr());
		// An indexed definition reaches its base case only when the hooks
		// fold the offset of each call (is_tau_closed).
		use_hooks_guard<node> hooks_on(true);
		TAU_TRY(tref applied, nso_rr_apply<node>(joined));
		TAU_TRY(auto packed, input_tau_value<node>(applied, c.first));
		return r.with_value(typename node::constant_with_type{
			std::move(packed), c.second });
	}
	return r.with_value(std::move(c));
}

/** @internal @copydoc interpreter::input_definitions_at_the_values @endinternal */
template <NodeType node>
tref interpreter<node>::input_definitions_at_the_values(tref as_written,
	size_t type, const typename node::constant& original) const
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
		if (in_session) {
			rewriter::rules called = registered_definitions_called<node>(
				as_written, definitions<node>::instance().get_sym_defs());
			for (auto& [_, body] : called) body = tau::geth(
				read_chosen_constants_deep<node>(body->get(), chosen));
			if (!add_called_definitions<node>(at_values,
				read_chosen_constants_deep<node>(as_written, chosen),
				called)) return nullptr;
		}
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
		auto packed = input_tau_value<node>(value, original);
		if (!packed.has_value()) return nullptr;
		return build_bf_ba_constant<node>(packed.value(), type);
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
// of facts about fixed steps. An update with a goal is left to the revision
// operator.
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
	if (!r.merge_take(check_stream_types(update))) return r;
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
	auto by_game = plan_data_game_update(update_as_given);
	r.append(std::move(by_game).report());
	if (!by_game.has_value()) return r;
	return r.with_assert_check_value(std::move(by_game.value()));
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
// an ordered type), and so is one over a hidden stream. An input that a step
// of that part did not read did not matter to it, so any value says the same
// there: all atoms read one (sample_at);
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
	// One step of since or trigger, including an unknown operand.
	static std::pair<tref, tref> past_step(bool since, tref left, tref right,
		tref prev)
	{
		tref inner = since ? and3(left, prev) : or3(left, prev);
		return { inner, constant(since ? or3(right, inner) : and3(right, inner)) };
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

	// The sample of `v` at step `pos`, nullptr when there is none. An input that no
	// step read takes any value: the rules played did not ask for it. A side of a
	// union that is not played can ask for one too; such a side does not come here.
	tref sample_at(tref v, int_t pos) const {
		if (pos < 0) return nullptr;
		tref x = sample(v, pos);
		if (x || guess || pos < anchor || !tau::get(v).is_input_variable())
			return x;
		const size_t type = tau::get(v).get_ba_type();
		return tau::trim(input_before_start<node>(type,
			pack_type_is_dense_order<node>(type)));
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
			return pos < start && !sample_at(v, pos);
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
			tref x = sample_at(v, pos);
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
			auto [inner, next] = past_step(since, f, p, prev);
			const bool inner_lost = !inner
				&& (lost(phi, i) || (!prev && prev_lost));
			prev = next;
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
			// No memory is needed if every valuation leaves the bit
			// where the played steps put it.
			if (is_T(h) || is_F(h)) {
				tref next = past_step(since, phi, done[1], h).second;
				if (!has_temporal(next)) {
					next = constraints_decided_from<node>(next, start);
					const tref stays = is_T(h) ? next : neg(next);
					if (is_T(stays)) return h;
					if (!is_F(stays) && !is_atomic_fm<node>(stays)
						&& !tau::get(stays).find_top(is<node, tau::constraint>)
						&& is_T(for_every_value<node>(stays,
							tau::get(stays).get_free_vars()))) return h;
				}
			}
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
auto interpreter<node>::parts_read_by_revision() -> std::vector<part_read> {
	// as plan_data_game_update reads them: the game's spec from the step
	// it started at, and every part of a compositional run from its own
	std::vector<part_read> parts;
	auto dg = std::dynamic_pointer_cast<data_game_step_provider<node>>(
		provider_);
	auto comp = std::dynamic_pointer_cast<composite_step_provider<node>>(
		provider_);
	if (dg) {
		if (dg->spec) parts.push_back({ dg->spec->get(), dg->offset });
	} else if (comp) {
		for (const auto& part : comp->parts)
			parts.push_back({ part->spec->get(), part->offset });
	}
	for (const rule_ways& x : open_ways_)
		for (size_t i = 1; i < x.ways.size(); ++i)
			parts.push_back({ x.ways[i]->get(), x.from, true });
	return parts;
}

/** @internal @copydoc interpreter::history_reader @endinternal */
template <NodeType node>
fold_run_history<node> interpreter<node>::history_reader(int_t anchor,
	int_t start, int_t oldest,
	std::function<std::optional<bool>(tref, int_t)> guess, bool open_way) const
{
	if (open_way && !guess) guess = [](tref, int_t) {
		return std::optional<bool>{}; };
	return fold_run_history<node>(anchor, start,
		[this](tref v, int_t pos) -> tref {
			tref x = history_.value(get_var_name<node>(v),
				tau::get(v).get_ba_type(),
				tau::get(v).is_input_variable(), pos);
			return x ? tau::trim(x) : nullptr;
		}, oldest,
		[this, anchor, open_way](tref op) -> std::optional<carried_past> {
			auto it = past_carry_.find({ tau::trim_right_sibling(op), anchor,
				open_way });
			if (it == past_carry_.end()) return std::nullopt;
			return it->second.second;
		}, std::move(guess));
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
	// the past operators in a formula; one is the same whatever stands beside it
	auto past_in = [](tref fm) {
		trefs ops = tau::get(fm).select_all([](tref n) {
			const auto& t = tau::get(n);
			return t.is(tau::wff) && t.has_child()
				&& (t[0].get_type() == tau::wff_since
					|| t[0].get_type() == tau::wff_trigger); });
		for (tref& op : ops) op = tau::trim_right_sibling(op);
		return ops;
	};
	// the oldest step the run keeps once it drops the steps before, which
	// it does right after this carry (record_history)
	const int_t kept_from = std::max<int_t>(history_.kept_from(),
		revision_history_steps
			? step + 1 - (int_t)revision_history_steps : 0);
	decltype(past_carry_) next;
	for (const auto& part : parts_read_by_revision()) {
		const tref fm = part.fm;
		const int_t anchor = part.anchor;
		const bool open_way = part.open_way;
		if (!fm || step < anchor || !has_past_operators<node>(fm))
			continue;
		trefs ops;
		for (tref op : past_in(fm))
			if (!tau::get(op).find_top(other_temporal)) ops.push_back(op);
		if (ops.empty()) continue;
		// what was carried before stays, for an operator not carried
		// further now: a revision reads the steps after it that the run
		// still keeps
		for (tref op : ops)
			if (auto it = past_carry_.find({ op, anchor, open_way });
				it != past_carry_.end()) next.insert(*it);
		auto fold = history_reader(anchor, step + 1, history_.kept_from(), {},
			open_way);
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
			trefs within = past_in(op);
			within.push_back(op);
			for (tref p : within)
				if (auto it = past_carry_.find({ p, anchor, open_way });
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
			if (auto it = next.find({ op, anchor, open_way }); it != next.end())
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
				for (tref p : past_in(values[i].op))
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
				next.insert_or_assign({ op, anchor, open_way },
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
			next.insert_or_assign({ op, anchor, open_way },
				std::make_pair(tau::geth(op), std::move(c)));
		}
	}
	past_carry_ = std::move(next);
}

/** @internal @copydoc interpreter::read_history @endinternal */
template <NodeType node>
result<tref> interpreter<node>::read_history(tref fm, int_t anchor,
	past_of what)
{
	result<tref> r;
	const int_t start = (int_t)time_point;
	if (!fm || start <= anchor || !has_past_operators<node>(fm))
		return r.with_value(fm);
	// a sample the run did not keep, of a stream it did not have yet or
	// an input a step did not read, is none, as one of a step before 0: an
	// atom of the update reading it is unknown, and one of a running part
	// takes its value at the edge of the run (fold_run_history::edge_value),
	// but for an input that its own steps did not read (sample_at).
	// The update is refused when the value the revision reads is unknown
	// because of such a sample. A step
	// older than the ones the run keeps (revision_history_steps) is one
	// the run dropped: a value that reads it is unknown, unless the run
	// carried the past operator over it (carry_past_operators). When the
	// value the revision reads is unknown because of such a step, the
	// revision is not made.
	const int_t oldest = oldest_kept_step();
	const bool update = what == past_of::update;
	auto reader = [&](std::function<std::optional<bool>(tref, int_t)> guess) {
		return history_reader(anchor, start, oldest, std::move(guess),
			what == past_of::open_way); };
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
	auto fold = what == past_of::running ? reader({}) : reader(guess);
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
	if (!out && !budget && what == past_of::open_way)
		return r.with_value(nullptr);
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

// At a restart the steps of every rule count from zero. A goal or a
// rule of another output keeps its own statement, including fixed reads.
template <NodeType node>
static std::vector<rule_ways> statements_at_restart(tref fm) {
	using tau = tree<node>;
	std::vector<rule_ways> out;
	trefs statements;
	gather_top_conjuncts<node>(fm, statements);
	for (tref s : statements) {
		if (tau::get(s).equals_T()) continue;
		if (!tau::get(s).child_is(tau::wff_always)) {
			out.emplace_back().add<node>(s);
			continue;
		}
		trefs bodies;
		gather_top_conjuncts<node>(tau::trim2(s), bodies);
		for (tref body : bodies)
			out.emplace_back().add<node>(build_wff_always<node>(body));
	}
	return out;
}

// Both a strategy of rules and a game of the whole specification can
// start after a clock has changed. Keep the first stages with the new
// players before the old ones leave the run.
template <NodeType node>
static void keep_initial_stages(
	const std::vector<const data_game_step_provider<node>*>& before,
	tref update,
	const std::vector<std::shared_ptr<data_game_step_provider<node>>>& players,
	rules_that_stay<node>* live = nullptr)
{
	using tau = tree<node>;
	if (players.empty() || !players.front()->offset) return;
	auto unavailable = [&](const char* why) {
		for (auto& p : players) p->restart_error = why;
	};
	auto has_start = [](tref fm) {
		return tau::get(fm).find_top([](tref x) {
			return is<node, tau::constraint>(x)
				|| (is_child<node, tau::io_var>(x) && is_io_initial<node>(x));
		}) != nullptr;
	};
	bool earlier = false;
	for (const auto* p : before) {
		if (p->restart_error) return unavailable(p->restart_error);
		earlier = earlier || p->initial || (!p->uniform && has_start(p->spec->get()));
	}
	if (!earlier && !has_start(update) && (!live || std::ranges::none_of(
		live->rules, [](const auto& rule) { return rule.asks.size() > 1; })))
	{
		if (live) for (auto& p : players) p->uniform = true;
		return;
	}
	// The quote of a single remaining stage has no lower bound of its
	// own. Its strategy already starts at the step of the update.
	auto bound = [&](size_t i) {
		if (!live || live->rules[i].asks.size() != 1) return;
		auto& rule = live->rules[i];
		tref t = tau::get(tau::ctnvar, relative_time_var<node>(rule.body));
		rule.body = tau::build_wff_imply(
			steps_condition<node>(t, players[i]->offset, nullptr), rule.body);
		players[i]->spec = tau::geth(build_wff_always<node>(rule.body));
	};
	// For a row of rules opening at the same step, only the repeating
	// body changes. It is the one already found for the run.
	if (live && players.size() == 1 && before.size() <= 1) {
		const auto* old = before.empty() ? nullptr : before.front();
		if (tref body = rules_alone<node>(update);
			body && (!earlier || old->repeating))
		{
			const auto by = asked_from<node>(body, 0);
			if (by && by->size() == 2 && tau::get(by->front().asks).equals_T()
				&& (!earlier || old->first_steps == by->front().steps))
			{
				const tref first = earlier ? old->initial->get()
					: old ? rules_alone<node>(old->spec->get()) : tau::_T();
				if (first) {
					auto& p = *players.front();
					p.initial = tau::geth(first);
					p.first_steps = by->front().steps;
					p.repeating = tau::geth(live->rules.front().asks.back().asks);
					bound(0);
					return;
				}
			}
		}
	}
	// With one clock, the stages of the run count from the update.
	// Fixed steps in a rule body have already become stage bounds. An
	// input before the update can have been replaced by what was read.
	if (live && !earlier && !tau::get(update).find_top([](tref x) {
		if (is<node, tau::ctnvar>(x)) return tau::get(x).get_string() == run_time_variable;
		if (!is_child<node, tau::io_var>(x)) return false;
		if (is_io_initial<node>(x)) return get_io_time_point<node>(x) < 0;
		return is_input_stream<node>(x) && get_io_var_shift<node>(x) > 0;
	}))
	{
		for (size_t i = 0; i < players.size(); ++i) {
			const auto& p = players[i];
			const tref fm = shift_time_constraints<node>(p->spec->get(), -p->offset);
			if (!tau::subtree_equals(fm, p->spec->get())) p->initial = tau::geth(fm);
		}
		return;
	}
	trefs old;
	for (const auto* p : before) old.push_back(p->from_start());
	const auto groups = ways_that_meet<node>(
		statements_at_restart<node>(build_wff_and<node>(old)),
		statements_at_restart<node>(update));
	trefs statements;
	for (const auto& group : groups) {
		const tref a = group.older.ways.front()->get(), b = group.by.ways.front()->get();
		if (tau::get(a).equals_T() || tau::get(b).equals_T()
			|| tau::subtree_equals(a, b)) {
			statements.push_back(tau::get(a).equals_T() ? b : a);
			continue;
		}
		// A goal can stand beside a rule of the same output too.
		auto steps = [&](tref fm, bool older) -> tref {
			trefs bodies;
			for (const auto& part : statements_at_restart<node>(fm)) {
				const tref s = part.ways.front()->get();
				if (tref body = rules_alone<node>(s)) bodies.push_back(body);
				else {
					const tref goal = tau::get(s).child_is(tau::wff_always)
						? tau::trim2(s) : s;
					if (!tau::get(goal).child_is(tau::wff_sometimes)) return nullptr;
					// A revision can give up an older goal on these outputs.
					if (older && std::ranges::none_of(players, [&](const auto& p) {
						for (tref g : tau::get(p->spec->get()).select_top(
							is_child<node, tau::wff_sometimes>))
						{
							if (tau::subtree_equals(g, goal)) return true;
							rule_ways kept;
							kept.add<node>(g);
							if (kept.shares(part.outputs)) return true;
						}
						return false;
					})) continue;
					statements.push_back(s);
				}
			}
			return build_wff_and<node>(bodies);
		};
		const tref left = steps(a, true), right = steps(b, false);
		if (!left || !right) return unavailable("cannot reset: the first steps of "
			"the overlapping temporal statements could not be determined");
		if (tau::get(left).equals_T() || tau::get(right).equals_T()) {
			statements.push_back(build_wff_always<node>(
				tau::get(left).equals_T() ? right : left));
			continue;
		}
		const auto older = asked_from<node>(left, 0), by = asked_from<node>(right, 0);
		if (!older || !by) return unavailable("cannot reset: the revised rule "
			"reads a fixed step whose value is unknown at the start of the run");
		auto revised = rule_revised<node>(*older, *by, 0);
		if (!revised.has_value() || !revised.value())
			return unavailable("cannot reset: the first steps of "
				"the revised rule could not be determined");
		for (const auto& rule : revised.value()->rules)
			statements.push_back(build_wff_always<node>(rule.body));
	}
	std::vector<trefs> assigned(players.size());
	if (players.size() == 1) assigned.front() = std::move(statements);
	else {
		std::vector<rule_ways> outputs(players.size());
		for (size_t i = 0; i < players.size(); ++i)
			outputs[i].add<node>(players[i]->spec->get());
		for (tref s : statements) {
			rule_ways part;
			part.add<node>(s);
			size_t found = players.size();
			for (size_t i = 0; i < players.size(); ++i) {
				if (!part.shares(outputs[i].outputs)) continue;
				if (found != players.size()) return unavailable(
					"cannot reset: an initial rule joins outputs now played separately");
				found = i;
			}
			// A goal already met can be absent from the continuation.
			assigned[found == players.size() ? 0 : found].push_back(s);
		}
	}
	for (size_t i = 0; i < players.size(); ++i) {
		if (assigned[i].empty()) return unavailable(
			"cannot reset: a revised output has no rule for its first steps");
		const tref fm = build_wff_and<node>(assigned[i]);
		if (tau::subtree_equals(fm, players[i]->spec->get())) continue;
		players[i]->initial = tau::geth(fm);
		if (has_start(fm)) bound(i);
	}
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
	// a run that plays a safety formula; its revision is played by a game
	// a compiled program plays a table and holds no specification
	if ((!dg || !dg->spec) && !comp) {
		r.warning("the running strategy cannot follow a revised "
			"specification; no update was performed");
		return r;
	}
	// A compositional run revises only the parts sharing an output with
	// the update; the others keep playing their strategies.
	std::vector<std::shared_ptr<data_game_step_provider<node>>> kept_parts;
	// The constants the run has chosen; a revision reads them at their
	// values. The run plays its specification with the values in it already
	// (make_interpreter).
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
	// An input that no step read did not matter to the rules that ran: with @p ran,
	// where @p fm is one of them, it has the value the steps before are read with
	// (fold_run_history::sample_at).
	auto played = [&](tref fm, bool ran = false) {
		fm = with_constraints_decided_from<node>(fm, (int_t)time_point);
		subtree_map<node, tref> values;
		for (tref v : tau::get(fm).select_top(
			is_child<node, tau::io_var>))
		{
			if (!is_io_initial<node>(v)) continue;
			const int_t at = get_io_time_point<node>(v);
			if (at >= (int_t)time_point) continue;
			tref x = played_value(v);
			if (!x && ran && tau::get(v).is_input_variable()
				&& at >= oldest_kept_step())
			{
				const size_t type = tau::get(v).get_ba_type();
				x = tau::trim(input_before_start<node>(type,
					pack_type_is_dense_order<node>(type)));
			}
			if (x) values.emplace(v, x);
		}
		return rewriter::replace<node>(fm, values);
	};
	// A goal the run has met is no obligation of the revision, and one that a
	// rule asked for and the run has not met yet is (record_fulfilled_goals).
	tref running_spec = dg
		? still_asked(dg->spec->get(), dg->offset) : tau::_T();
	tref all_parts = running_spec;
	// the parts revised, each with the step it started at
	std::vector<std::pair<tref, int_t>> started;
	std::vector<const data_game_step_provider<node>*> from_start;
	if (dg) {
		started.emplace_back(running_spec, dg->offset);
		from_start.push_back(dg.get());
	}
	if (comp) {
		// The outputs that the update reaches: a part ties its own together, and so
		// do the ways of a union and, with the option, a rule as it is written.
		std::vector<rule_ways> tied = open_ways_;
		rule_ways reached;
		reached.add<node>(update);
		for (const auto& part : comp->parts)
			tied.emplace_back().add<node>(part->spec->get());
		if (revision_by_rule && rules_written_)
			for (tref c : get_cnf_wff_clauses<node>(rules_written_->get()))
				tied.emplace_back().add<node>(c);
		while (std::erase_if(tied, [&](const rule_ways& x) {
			if (!x.shares(reached.outputs)) return false;
			reached.outputs.insert(x.outputs.begin(), x.outputs.end());
			return true; })) {}
		trefs touched, every;
		for (const auto& part : comp->parts) {
			tref fm = part->spec->get();
			every.push_back(fm);
			rule_ways own;
			own.add<node>(fm);
			if (own.shares(reached.outputs)) {
				// without the goals this part has met
				tref revised = still_asked(fm, part->offset);
				touched.push_back(revised);
				started.emplace_back(revised, part->offset);
				from_start.push_back(part.get());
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
	// The streams of the update are streams of the revised run, also one that the
	// value of a constant takes out of the formula.
	const tref as_given = update;
	// a constant that took its type from a running stream just now reads
	// its value like the ones plan_update found
	{
		std::vector<std::pair<tref, tref>> read;
		update = read_chosen_constants<node>(update, chosen, &read);
		update = read_chosen_constants_deep<node>(update, chosen);
		report_read_constants<node>(r, read);
	}
	// A normal form of several ways at once also has what two of them say together, so
	// each is prepared by itself.
	std::vector<rule_ways> update_ways;
	auto ways_of = [&](tref fm) {
		union_find_with_sets<decltype(stream_comp), node> uf(stream_comp);
		std::vector<rule_ways> out;
		for (const auto& [part, _] : create_spec_partition(fm, uf)) {
			rule_ways& one = out.emplace_back();
			for (tref way : sides_of_union<node>(part->get()))
				one.add<node>(way);
		}
		return out;
	};
	if (has_hidden_choice_constant<node>(update)) update_ways = ways_of(update);
	if (std::ranges::any_of(update_ways, [](const rule_ways& x) {
		return std::ranges::any_of(x.ways, [](const htref& way) {
			return has_hidden_choice_constant<node>(way->get()); }); }))
				update_ways.clear();
	tref shifted_update = nullptr;
	// the update @p fm at the step it takes effect at, with the steps before it
	// read; nullptr when it is refused
	auto prepared = [&](tref fm) -> result<tref> {
		result<tref> r;
		TAU_TRY(const tref at_step, prepare_update_at_time_point(fm));
		if (!at_step) return r.with_value(nullptr);
		auto got = read_history(at_step, 0, past_of::update);
		const tref read = got.has_value() ? got.value() : nullptr;
		r.append(std::move(got).report());
		if (r.has_error()) return r;
		if (!read) {
			r.warning("the revision cannot read the steps of the run "
				"before it; no update was performed");
			last_update.reason = update_refusal::history;
		}
		if (!read || read == at_step) return r.with_value(read);
		TAU_TRY(const tref out, normalizer_keeping_parts<node>(read));
		LOG_DEBUG << "Update read with the steps before it: " << LOG_FM(out);
		return r.with_value(out);
	};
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
		trefs parts;
		for (const auto& [fm, anchor] : started) {
			auto got = read_history(fm, anchor, past_of::running);
			const tref out = got.has_value() ? got.value() : nullptr;
			r.append(std::move(got).report());
			if (out) parts.push_back(out);
			else unread = true;
		}
		if (r.has_error()) return r;
		if (unread) {
			r.warning("the revision cannot read the steps of the run "
				"before it; no update was performed");
			last_update.reason = update_refusal::history;
			return r;
		}
		if (!started.empty()) running_spec = build_wff_and<node>(parts);
	}
	for (rule_ways& x : update_ways) {
		rule_ways ready;
		for (const htref& way : x.ways) {
			if (tau::get(way->get()).equals_F()) continue;
			TAU_TRY(const tref one, prepared(way->get()));
			if (!one) return r;
			if (!tau::get(one).equals_F()) ready.add<node>(one);
		}
		x = std::move(ready);
	}
	if (std::ranges::any_of(update_ways, [](const rule_ways& x) {
		return x.ways.empty(); })) update_ways.clear();
	constexpr auto no_continuation = "the update has no program from the "
		"values already played; no update was performed";
	if (update_ways.empty()) {
		TAU_TRY(shifted_update, prepared(update));
		if (!shifted_update) return r;
		if (tau::get(shifted_update).equals_F()) {
			r.warning(no_continuation);
			return r;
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
	tref running = fixed_steps_asked_until_played<node>(
		without_dead_sides<node>(played(running_spec, true)),
		(int_t)time_point);
	// As in plan_update, only the parts of the running spec that share an
	// output with the update are revised; the others, the definition of
	// the update stream among them, are kept as they run.
	// A choice between statements (`(F a) || (F b)`, as a complement of
	// type tau compiles to one, and as an earlier union
	// leaves one) is one conjunct with all its outputs: it is
	// kept, or revised, as a whole, and what stands beside it apart from it.
	tref revised_part = running, kept = tau::_T();
	trefs touched, untouched;
	{
		union_find_with_sets<decltype(stream_comp), node> uf(stream_comp);
		auto tie = [&](tref fm, trefs& reps) {
			for (auto& [_, rep] : create_spec_partition(fm, uf))
				if (rep) reps.push_back(rep->get());
		};
		auto one_part = [&](const trefs& rules) {
			trefs own;
			for (tref rule : rules) tie(rule, own);
			for (tref o : own) uf.merge(own.front(), o);
		};
		for (const rule_ways& x : open_ways_) {
			trefs ways;
			for (const htref& way : x.ways) ways.push_back(way->get());
			one_part(ways);
		}
		// a rule as written can tie outputs that what the rules say together does
		// not: `o1 = 0 && o2 = o1` runs as `o1 = 0 && o2 = 0`
		if (tref written = revision_by_rule ? written_rules_fm() : nullptr)
			for (tref c : get_cnf_wff_clauses<node>(written)) one_part({ c });
		auto parts = create_spec_partition(running, uf);
		trefs update_reps;
		for (const rule_ways& x : update_ways)
			for (const htref& way : x.ways) tie(way->get(), update_reps);
		if (update_ways.empty())
			for (tref clause : expression_paths<node>(shifted_update))
				tie(clause, update_reps);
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
	tref revised_clause = nullptr;
	// A rule that updates rules, and the goals beside them: what gives way is
	// told by what the rules mean (revision_rule.h), and a goal stays where a
	// program can promise it beside the result.
	std::optional<rules_that_stay<node>> stay;
	// With the option, what is left of rules that define their outputs one after the
	// other, as they are written (revision_by_rule.h).
	rule_revision one_by_one;
	tref rules_left = nullptr;
	trefs goals_beside, goals_brought;
	std::optional<std::vector<asked_steps>> older_asks, update_asks;
	past_as_outputs<node> remembered((int_t)time_point);
	// Whether a program can only keep @p body or lose it: it asks for something to
	// come, and no rule with a memory or a choice of rules is in it.
	auto is_goal = [](tref body) {
		const auto& t = tau::get(body);
		return t.child_is(tau::wff_sometimes)
			|| (goal_body_nests_temporal<node>(body)
				&& !holds_past_operator<node>(body)
				&& !t.find_top(is_child<node, tau::wff_always>));
	};
	// The samples before this step read by @p fm on the game's clock.
	// A time constraint counts beside a read in the same operand.
	using prior_reads = std::set<std::pair<std::string, int_t>>;
	auto reads_before = [&](tref fm) {
		prior_reads read;
		auto io_vars_of = [](tref n) { return tau::get(n).select_all(
			is_child<node, tau::io_var>); };
		const size_t type = get_ba_type_id<node>(bool_carrier_type<node>());
		// `a S b` and `a T b` are b at their first step: a is asked from the next on
		auto reads_of = [&](auto&& self, tref f, const int_t first,
			prior_reads& into) -> void
		{
			subtree_map<node, tref> operators; // each as a value nobody knows
			for (tref n : tau::get(f).select_top(
				is_child_temporal_quantifier<node>))
			{
				const auto& op = tau::get(n)[0];
				const bool past = op.is(tau::wff_since)
					|| op.is(tau::wff_trigger);
				for (size_t i = 0; i < op.children_size(); ++i)
					self(self, op.child(i), past && !i, into);
				operators.emplace(n, tau::build_bf_eq(build_bf_variable<node>(
					"_said" + std::to_string(operators.size()), type),
					build_bf_t_type<node>(type)));
			}
			if (!operators.empty())
				f = rewriter::replace<node>(f, operators);
			for (int_t u = first; u < get_max_shift<node>(io_vars_of(f)); ++u)
				for (tref v : io_vars_of(asked_at_step<node>(f, u)))
					if (get_io_var_shift<node>(v) > u)
						into.emplace(get_var_name<node>(v),
							(int_t)time_point + u
							- get_io_var_shift<node>(v));
		};
		reads_of(reads_of, fm, 0, read);
		return read;
	};
	auto update_reads = [&] {
		if (shifted_update) return reads_before(shift_time_constraints<node>(
			shifted_update, -(int_t)time_point));
		return reads_before(update);
	};
	// @p asks, where an input that no step has read can have had any value: at a step
	// that looks back at it a conjunct is asked for each of them, and not at all where
	// no output fits them all.
	auto whatever_was_not_read = [&](std::vector<asked_steps> asks) {
		auto reads = [](tref f) { return tau::get(f).select_top(
			is_child<node, tau::io_var>); };
		// Both sides contain the equations of the memory bits. A sample
		// only the running rule reads has its value from prior_of.
		std::optional<prior_reads> asked;
		std::vector<asked_steps> out;
		int_t u = time_point;
		bool changed = false;
		for (const asked_steps& x : asks) {
			const bool last = &x == &asks.back();
			const int_t end = last ? std::numeric_limits<int_t>::max()
				: u + (int_t)x.steps;
			const int_t looks_back = (int_t)time_point
				+ get_max_shift<node>(reads(x.asks));
			for (; u < std::min(end, looks_back); ++u) {
				trefs cs;
				::idni::tau_lang::gather_top_conjuncts<node>(x.asks, cs);
				for (tref& c : cs) {
					trefs missing;
					for (tref v : reads(c)) {
						const int_t at = u - get_io_var_shift<node>(v);
						if (tau::get(v).is_input_variable()
							&& at >= 0 && at < (int_t)time_point
							&& !played_value(tau::trim(
								build_in_var_at_n<node>(
									get_var_name_node<node>(v), at,
									tau::get(v).get_ba_type())))) {
							if (!asked) asked = update_reads();
							if (asked->contains({ get_var_name<node>(v), at }))
								missing.push_back(v);
						}
					}
					if (missing.empty()) continue;
					const tref all = for_every_value<node>(c, missing);
					if (!all) return asks;
					c = tau::get(all).equals_F() ? tau::_T() : all;
					changed = true;
				}
				out.push_back({ build_wff_and<node>(cs) });
			}
			if (last) out.push_back({ x.asks });
			else if (u < end)
				out.push_back({ x.asks, static_cast<size_t>(end - u) }), u = end;
		}
		return changed ? out : asks;
	};
	// what the always statement with the body @p body asks at each step from now on
	auto steps_of = [&](tref body) {
		auto asks = asked_from<node>(played(body), time_point);
		if (asks) asks = whatever_was_not_read(std::move(*asks));
		return asks;
	};
	// what the always statements of @p fm ask at each step from now on, its goals
	// put in @p goals; nullopt where another statement, or one with a constant, is
	// not told by a step and the values before it. What a past operator remembers is
	// a bit of @p remembered where that is given.
	auto rule_steps = [&](tref fm, trefs* goals,
		past_as_outputs<node>* remembered = nullptr)
		-> std::optional<std::vector<asked_steps>>
	{
		auto no_step = [](tref body) {
			return goal_body_nests_temporal<node>(body)
				|| tau::get(body).find_top(is_uconst<node>); };
		trefs statements, bodies;
		::idni::tau_lang::gather_top_conjuncts<node>(fm, statements);
		for (tref c : statements) {
			const auto& t = tau::get(c);
			if (t.equals_T()) continue;
			// what stands without `always` is asked at every step as well
			const bool every_step = t.child_is(tau::wff_always);
			trefs asked;
			if (every_step) gather_top_conjuncts<node>(tau::trim2(c), asked);
			else asked.push_back(c);
			for (tref body : asked) {
				if (goals && is_goal(body)) {
					goals->push_back(every_step
						? build_wff_always<node>(body) : body);
					continue;
				}
				if (remembered) body = remembered->told_by_bits(body);
				if (no_step(body)) return std::nullopt;
				bodies.push_back(body);
			}
		}
		// goals alone leave every step open
		if (bodies.empty() && !goals) return std::nullopt;
		if (remembered && !remembered->empty()) {
			bodies.push_back(remembered->rules());
			if (no_step(bodies.back())) return std::nullopt;
		}
		return steps_of(build_wff_and<node>(bodies));
	};
	// Where the update or a rule it meets can be kept in several ways, what is left of
	// both, in all the ways that are as near (revision_union.h); shifted_update is what
	// the update asks in the one that the run plays. nullopt where one of them has a
	// goal or is not decided: the first ways are revised then.
	std::vector<rule_ways> ways_after;
	auto revise_ways = [&]() -> result<std::optional<rules_that_stay<node>>> {
		result<std::optional<rules_that_stay<node>>> r;
		std::vector<rule_ways> older;
		for (tref part : touched) {
			rule_ways& one = older.emplace_back();
			one.add<node>(part);
			// the run plays the first way; another one is no longer open where
			// what it remembers hangs on a value that nobody knows
			for (const rule_ways& x : open_ways_) if (x.shares(one.outputs))
				for (size_t i = 1; i < x.ways.size(); ++i) {
					TAU_TRY(const tref way, read_history(x.ways[i]->get(),
						x.from, past_of::open_way));
					if (!way) continue;
					if (x.broken.contains(i))
						one.broken.insert(one.ways.size());
					one.add<node>(way);
				}
		}
		auto several = [](const rule_ways& x) { return x.ways.size() > 1; };
		if (update_ways.empty()) {
			if (std::ranges::none_of(older, several))
				return r.with_value(std::nullopt);
			update_ways = ways_of(shifted_update);
		}
		if (!goals_beside.empty()) return r.with_value(std::nullopt);
		// what the past operators of any way remember is asked in all of them
		past_as_outputs<node> of_ways((int_t)time_point);
		for (const auto* rules : { &older, &update_ways })
			for (const rule_ways& x : *rules)
				for (const htref& way : x.ways) of_ways.told_by_bits(way->get());
		bits_of_memory bits{ of_ways.names(), {}, of_ways.rules() };
		if (!bits.empty()) {
			auto asks = steps_of(bits.rules);
			if (!asks) return r.with_value(std::nullopt);
			bits.asks = std::move(*asks);
		}
		auto rule_alone = [&](tref fm) {
			trefs goals;
			auto asks = rule_steps(fm, &goals, &of_ways);
			return goals.empty() ? asks : std::nullopt;
		};
		auto value_at = [&](tref v, int_t step) -> tref {
			const size_t type = tau::get(v).get_ba_type();
			const bool input = tau::get(v).is_input_variable();
			tref name = get_var_name_node<node>(v);
			if (tref x = played_value(tau::trim(input
				? build_in_var_at_n<node>(name, step, type)
				: build_out_var_at_n<node>(name, step, type)))) return x;
			// a stream that is new to the run
			auto is_it = [&](const auto& s) {
				return get_var_name<node>(s.first) == get_var_name<node>(v); };
			return std::ranges::any_of(inputs, is_it)
				|| std::ranges::any_of(outputs, is_it) ? nullptr
				: tau::trim(input_before_start<node>(type,
					pack_type_is_dense_order<node>(type)));
		};
		rules_that_stay<node> all;
		all.as_before = true;
		std::vector<rule_ways> left;
		trefs asked;
		for (const ways_meeting& x : ways_that_meet<node>(older, update_ways)) {
			std::vector<std::vector<asked_steps>> asks, by;
			for (const auto& [from, to] : { std::pair{ &x.older, &asks },
				std::pair{ &x.by, &by } })
					for (const htref& way : from->ways) {
						auto steps = rule_alone(way->get());
						if (!steps) return r.with_value(std::nullopt);
						to->push_back(std::move(*steps));
					}
			// A side in force goes before those that the steps played have
			// broken, where it can be kept beside the update from some step on.
			const auto& broken = x.older.broken;
			bool goes_on = false;
			for (size_t i = 0; !broken.empty() && i < asks.size(); ++i)
				for (size_t k = 0; !goes_on && !broken.contains(i)
					&& k < by.size(); ++k)
				{
					const tref continuation = continuation_of_way<node>(
						asks[i].back().asks, by[k], (int_t)time_point, value_at);
					if (!continuation) return r.with_value(std::nullopt);
					auto both = is_tau_formula_sat<node>(
						inputs_as_outputs<node>(continuation));
					// what is not decided can go on
					goes_on = !both.has_value() || both.value();
					report rep = std::move(both).report();
					rep.demote_errors_to_warnings();
					r.append(std::move(rep));
				}
			if (goes_on) for (size_t i : broken | std::views::reverse)
				asks.erase(asks.begin() + static_cast<std::ptrdiff_t>(i));
			trefs ways;
			for (const rule_ways* from : { &x.older, &x.by })
				for (const htref& way : from->ways) ways.push_back(way->get());
			TAU_TRY(const trefs wishes, output_preferences_of_rule<node>(
				build_wff_and<node>(ways)));
			TAU_TRY(auto found, ways_revised<node>(asks, by, (int_t)time_point,
				value_at, wishes, bits));
			if (!found) return r.with_value(std::nullopt);
			for (auto& way : found->ways) of_ways.say_as_operators(way);
			asked.push_back(x.by.ways[found->by]->get());
			all.as_before = all.as_before && found->as_before;
			rule_ways& out = left.emplace_back();
			out.from = (int_t)time_point;
			for (const auto& way : found->ways) out.add<node>(way.statement());
			std::ranges::move(found->ways[0].rules, std::back_inserter(all.rules));
			std::ranges::move(found->ways[0].met, std::back_inserter(all.met));
		}
		std::erase_if(left, std::not_fn(several));
		ways_after = std::move(left);
		shifted_update = build_wff_and<node>(asked);
		return r.with_value(std::optional(std::move(all)));
	};
	{
		if (revision_by_rule && update_ways.empty() && !nothing_to_revise) {
			const tref rules = rules_alone<node>(revised_part),
				by = rules_alone<node>(shifted_update);
			if (rules && by) {
				TAU_TRY(one_by_one, revise_rule_by_rule<node>(rules, by,
					(int_t)time_point, written_rules_fm()));
			}
		}
		if (!one_by_one.body)
			older_asks = rule_steps(revised_part, &goals_beside, &remembered);
		if (older_asks) { TAU_TRY(stay, revise_ways()); }
		if (!shifted_update) {
			TAU_TRY(shifted_update, prepared(update));
			if (!shifted_update) return r;
		}
		if (nothing_to_revise) revised_clause = shifted_update;
		if (older_asks) update_asks = rule_steps(shifted_update, &goals_brought,
			&remembered);
		if (update_asks && (goals_brought.empty()
			|| (!nothing_to_revise && remembered.empty())))
		{
			std::optional<std::vector<asked_steps>> bits;
			if (!remembered.empty()) bits = steps_of(remembered.rules());
			if (!stay && (bits || remembered.empty())) {
				TAU_TRY(stay, rule_revised<node>(*older_asks, *update_asks,
					(int_t)time_point, {}, {},
					{ remembered.names(), bits.value_or(
						std::vector<asked_steps>{}) }));
				if (stay) remembered.say_as_operators(*stay);
			}
			if (stay) {
				rules_left = stay->statement();
				// what the rules left meet by themselves stays unsaid
				trefs open;
				for (tref goal : goals_brought) {
					TAU_TRY(const bool met, pwr_rules_keep<node>(
						trefs{ rules_left }, goal, (int_t)time_point,
						(int_t)time_point));
					if (!met) open.push_back(goal);
				}
				goals_brought = std::move(open);
			} else if (!nothing_to_revise)
				r.info("what the running rules leave to the update is not "
					"decided from their meaning alone; the revision goes by "
					"their statements");
			LOG_DEBUG << "The rules the update leaves: " << LOG_FM(rules_left);
		}
	}
	// With a goal of the update beside them the rules left can have no program.
	const bool by_rules = rules_left && goals_brought.empty();
	const bool told_by_rules = by_rules || one_by_one.body;
	auto revision_r = nothing_to_revise || told_by_rules
		? result<std::optional<htrefs>>{}.with_value(
			htrefs{ tree<node>::geth(shifted_update) })
		: pointwise_revision(revised_part, shifted_update, time_point,
			revised_clause);
	if ((!revision_r.has_value() || revision_r.has_error())
		&& !report_refutes(revision_r.report()))
	{
		r.append(std::move(revision_r).report());
		demote_errors_with_code(r.report(), code::unsat);
		if (r.has_error()) return r;
		return r.with_error(code::internal_error,
			"the pointwise revision failed without a reason");
	}
	const bool revised = !told_by_rules && revision_r.has_value()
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
	else if (!told_by_rules) failures.emplace_back(revised_part,
		std::move(revision_r).report());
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
	// stream. plan_played_by leaves the report of such a failure here.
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
		// no formula: where `keeps_goals` is refuted, each goal of the update
		// at the first step at which it can be met
		bool goals_by_step = false;
		// where it holds the rules left, those that gave way
		std::vector<rules_met> met = {};
		// and the ways they can be kept in, of which it holds the first
		std::vector<rule_ways> ways = {};
		// whether it is what one_by_one leaves
		bool one_by_one = false;
	};
	// The lines about what gives way are read from the rules that met.
	auto tell_rules_met = [](update_plan& plan,
		const std::vector<rules_met>& met)
	{
		for (const rules_met& x : met) plan.revised.push_back({
			tau::geth(build_wff_always<node>(x.older)),
			tau::geth(build_wff_always<node>(x.by)), false, x });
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
	// @p asked with the goals of the running specification, then without them
	auto beside_goals = [&](const rules_that_stay<node>& left, trefs asked) {
		asked.insert(asked.begin(), left.statement());
		std::vector<candidate> out;
		tref with_goals = nullptr;
		if (!goals_beside.empty()) {
			trefs all = asked;
			all.insert(all.end(), goals_beside.begin(), goals_beside.end());
			with_goals = with_kept(build_wff_and<node>(all));
			out.push_back({ with_goals, nullptr, false });
		}
		out.push_back({ with_kept(build_wff_and<node>(asked)), with_goals,
			false, asked, goals_beside });
		for (candidate& c : out) c.met = left.met;
		return out;
	};
	if (by_rules) {
		candidates = beside_goals(*stay, {});
		for (candidate& c : candidates) c.ways = ways_after;
	}
	if (one_by_one.body) {
		if (one_by_one.whole_first) candidates.push_back({
			with_kept(drop_repeated_conjuncts<node>(build_wff_and<node>(
				revised_part, shifted_update))), nullptr, false });
		candidates.push_back({ with_kept(build_wff_always<node>(
			one_by_one.body)), nullptr, false });
		candidates.back().one_by_one = true;
	}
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
	if (!nothing_to_revise && !told_by_rules
		&& !tau::get(shifted_update).find_top(has_side)) {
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
	// The rules left hold the update already.
	if (tref last = with_kept(shifted_update);
		!by_rules && seen.insert(last).second)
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
	// procedure (pointwise_revision), whose result is the candidate.
	// Where the running part holds a choice between statements, as a union leaves
	// one, the choice is asked like the goals: with them, or given up with them.
	// Before it is given up, each side of it is revised as a rule of its own, since
	// a program of the revised choice keeps to one side: one that the update goes
	// against at one step gives way there alone.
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
		if (!p_choices.empty()) {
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
				return pointwise_revision(revised_part, c, time_point,
					by);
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
	// The values before the revision step the game @p g of the candidate
	// @p fm reads, @p fm on the game's clock. The game keeps every stream
	// for as many steps as the deepest read of any, so it names steps of a
	// stream that nothing asks for: further back than @p fm reads the stream
	// (a stream an earlier update added may not have had a value there), and
	// before step 0 when no statement of @p fm depends on a read of a step
	// that does not exist. They are 0, and so is an input that no step read,
	// where the update does not ask for it: it did not matter to the rules that
	// ran, and of an update that is told by rules nothing is left that asks for
	// one (whatever_was_not_read). Without a value there the revised
	// specification would restart (below), and no rule of the run would be
	// asked for as many steps as the update looks back.
	auto prior_of = [&](const data_game_strategy<node>& g, tref fm) {
		const assignment<node> played = played_before(g);
		const bool zero_before_start = (int_t)g.depth > (int_t)time_point
			&& !decide_missing_reads_(fm).read;
		// the steps before this one @p fm reads each stream at, where its time
		// constraints ask it. An operator over time asks its operands at steps
		// of their own, so each is looked at by itself, and whole: `[t > 0] &&
		// i1[t-1] = 1` reads no step before the first. A read ahead moves the
		// statement that holds it, so nothing is known then.
		std::set<std::string> names, inputs;
		const auto read = reads_before(fm);
		const auto by_update = told_by_rules ? prior_reads{} : update_reads();
		bool ahead = false;
		for (tref v : tau::get(fm).select_all(
			is_child<node, tau::io_var>))
		{
			if (tau::get(v).find_top(is<node, tau::fwd_shift>))
				ahead = true;
			names.insert(get_var_name<node>(v));
			if (tau::get(v).is_input_variable())
				inputs.insert(get_var_name<node>(v));
		}
		const unread_step unread = [&, oldest = oldest_kept_step()](
			const std::string& name, int_t at)
		{
			if (at < 0 && zero_before_start) return true;
			if (ahead || !names.contains(name)) return false;
			return !read.contains({ name, at }) || (at >= oldest
				&& inputs.contains(name) && !by_update.contains({ name, at }));
		};
		return comp ? comp->prior_values(g, played, (int_t)time_point,
				unread)
			: dg->prior_values(g, played, (int_t)time_point, unread);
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
	// The update with its rules as they are written, on the clock of the run: its normal
	// form says `o1 = 0 && o2 = 0` where they say `o1 = 0 && o2 = o1`.
	auto written_on_clock = [&]() -> htref {
		if (!update_ways.empty()) return tau::geth(shifted_update);
		const tref fm = shift_time_constraints<node>(update, (int_t)time_point, true);
		return tau::geth(shift_const_io_vars_in_fm<node>(fm, tau::get(fm)
			.select_top(is_child<node, tau::io_var>), time_point));
	};
	// The plan of a run that goes on with @p players, one for each part of
	// @p revised, beside those that stay as they run. nullopt when a stream cannot
	// be opened (refuse_unopened): the report is in `unopened` then.
	auto plan_played_by = [&](
		std::vector<std::shared_ptr<data_game_step_provider<node>>> players,
		tref revised, std::string shown) -> std::optional<update_plan>
	{
		trefs fms{ revised, as_given };
		if (tref written = input_as_written(update))
			fms.push_back(written);
		auto opened = open_candidate_streams(fms);
		if (!opened.has_value()) {
			unopened = std::move(opened).report();
			return std::nullopt;
		}
		r.append(std::move(opened).report());
		LOG_DEBUG << "The revised spec has a strategy that plays it: "
			<< LOG_FM(revised);
		fold_failures();
		update_plan plan = make_update_plan(std::move(opened.value()),
			std::move(shown));
		plan.prepared_update = tree<node>::geth(shifted_update);
		plan.written_update = written_on_clock();
		if (comp || players.size() != 1) {
			players.insert(players.begin(), kept_parts.begin(),
				kept_parts.end());
			plan.provider = std::make_shared<
				composite_step_provider<node>>(std::move(players));
		} else plan.provider = std::move(players.front());
		return plan;
	};
	// Whether the values played let the game @p g of the rule @p rule begin; nullopt
	// where the run has no value of a step it reads.
	auto begins = [&](data_game_strategy<node>& g, tref rule)
		-> result<std::optional<bool>>
	{
		result<std::optional<bool>> r;
		const auto before = prior_of(g,
			shift_time_constraints<node>(rule, -(int_t)time_point));
		if (!before) return r.with_value(std::nullopt);
		TAU_TRY(const bool won, g.start_from(*before));
		return r.with_value(won);
	};
	// The update where the rules that stay are played as they are, each group of
	// outputs by itself, from the values played. nullopt with goals beside them, or
	// beside a statement that is no rule, or where the run has no value of a step
	// that one reads: a game of the whole is played then. nullopt too with a stream
	// that cannot be opened (plan_played_by). No value and no error when the update
	// has no program from the values played.
	auto played_as_rules = [&](rules_that_stay<node> stay)
		-> result<std::optional<update_plan>>
	{
		result<std::optional<update_plan>> r;
		if (!goals_beside.empty()) return r.with_value(std::nullopt);
		// what the update leaves alone stands before the rules it brings
		std::vector<typename rules_that_stay<node>::one> rules;
		for (tref part : untouched) {
			std::optional<rules_that_stay<node>> alone;
			if (const auto asks = rule_steps(part, nullptr)) {
				TAU_TRY(alone, rule_revised<node>(
					std::vector<asked_steps>{ { tau::_T() } }, *asks,
					(int_t)time_point));
			}
			if (!alone) return r.with_value(std::nullopt);
			std::ranges::move(alone->rules, std::back_inserter(rules));
		}
		stay.rules.insert(stay.rules.begin(), rules.begin(), rules.end());
		std::vector<std::shared_ptr<data_game_step_provider<node>>> players;
		bool lost = false;
		for (const auto& rule : stay.rules) {
			const tref text = build_wff_always<node>(rule.body);
			auto strategy = strategy_of_rule<node>(rule);
			TAU_TRY(const auto won, begins(*strategy, text));
			if (!won) return r.with_value(std::nullopt);
			lost = lost || !*won;
			players.push_back(std::make_shared<data_game_step_provider<node>>(
				std::move(strategy), text, (int_t)time_point));
		}
		if (lost) {
			r.warning(no_continuation);
			return r;
		}
		keep_initial_stages<node>(from_start, update, players, &stay);
		trefs statements;
		for (const auto& part : kept_parts)
			statements.push_back(part->spec->get());
		statements.push_back(stay.statement());
		const tref revised = unsqueeze_always(build_wff_and<node>(statements));
		const bool stages = std::ranges::any_of(stay.rules,
			[](const auto& rule) { return rule.asks.size() > 1; });
		auto plan = plan_played_by(std::move(players), revised,
			TAU_TO_STR(stages ? written_step_guards<node>(revised) : revised));
		if (plan) tell_rules_met(*plan, stay.met);
		return r.with_value(std::move(plan));
	};
	// An update that asks nothing new leaves the run as it is.
	if (by_rules && stay->as_before) {
		const tref running = current_spec_fm();
		auto plan = plan_played_by({}, running, TAU_TO_STR(running));
		if (!plan) return refuse_unopened(std::move(*unopened));
		plan->provider = provider_;
		plan->keeps_run = true;
		if (!plan_changes_run(*plan))
			return r.with_assert_check_value(std::move(*plan));
	}
	// the bits of past operators are no streams of the run
	if (by_rules && remembered.empty()
		&& !holds_past_operator<node>(rules_left))
	{
		TAU_TRY(auto plan, played_as_rules(*stay));
		if (unopened) return refuse_unopened(std::move(*unopened));
		if (plan) plan->ways = std::move(ways_after);
		if (plan) return r.with_assert_check_value(std::move(*plan));
	}
	// The goals of the update beside the rules left, then each at a step of its own
	// for which the older rules give way.
	if (rules_left && !by_rules) {
		auto first = beside_goals(*stay, goals_brought);
		for (candidate& c : first) {
			c.whole_choice = true;
			seen.insert(c.fm);
			std::erase_if(candidates, [&](const candidate& x) {
				return x.fm == c.fm; });
		}
		candidate by_step;
		by_step.keeps_goals = first.back().fm, by_step.goals_by_step = true;
		first.push_back(by_step);
		candidates.insert(candidates.begin(), first.begin(), first.end());
	}
	// The rules left where each goal of the update is met at the first step at which
	// it can be; nullopt where there is no such step, or with a goal that is no
	// `sometimes`: an until asks something of the steps before as well.
	auto rules_meeting_goals = [&]()
		-> result<std::optional<rules_that_stay<node>>>
	{
		result<std::optional<rules_that_stay<node>>> r;
		std::vector<std::vector<asked_steps>> goals;
		for (tref goal : goals_brought) {
			const tref body = tau::trim2(goal);
			auto asks = !tau::get(goal).child_is(tau::wff_sometimes)
				|| goal_body_nests_temporal<node>(body)
				|| tau::get(body).find_top(is_uconst<node>) ? std::nullopt
				: asked_from<node>(played(body), (int_t)time_point);
			if (!asks) return r.with_value(std::nullopt);
			goals.push_back(std::move(*asks));
		}
		return rule_revised<node>(*older_asks, *update_asks, (int_t)time_point,
			goals, [&](tref after) {
				typename rules_that_stay<node>::one rule{
					{ { after } }, after, after };
				auto now = begins(*strategy_of_rule<node>(rule),
					build_wff_always<node>(after));
				const bool yes = now.has_value() && now.value()
					&& *now.value();
				report rep = std::move(now).report();
				rep.demote_errors_to_warnings();
				r.append(std::move(rep));
				return yes;
			});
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
		if (candidates[ci].goals_by_step) {
			if (!refuted.contains(candidates[ci].keeps_goals)) continue;
			TAU_TRY(auto met, rules_meeting_goals());
			if (!met) continue;
			TAU_TRY(auto plan, played_as_rules(*met));
			if (unopened) return refuse_unopened(std::move(*unopened));
			if (plan) return r.with_assert_check_value(std::move(*plan));
			const auto more = beside_goals(*met, {});
			candidates.insert(candidates.begin()
				+ static_cast<std::ptrdiff_t>(ci + 1), more.begin(), more.end());
			continue;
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
		// constants: set when it brings one (written_form)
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
		const char* const reason = "the data game found no strategy and "
			"did not refute the revision";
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
			// keeps): the revised specification restarts.
			// The game with the warm-up of its lookbacks asks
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
		std::optional<ltl_aba_solution<node>> view;
		if (next->view && !comp) view = *next->view;
		auto player = std::make_shared<data_game_step_provider<node>>(
			std::move(next), alt, (int_t)time_point);
		const tref written = brought.empty() ? update
			: read_chosen_constants<node>(update, run_constants());
		keep_initial_stages<node>(from_start, written, { player });
		// the candidate prints as given
		auto played_by = plan_played_by({ player }, whole(alt), TAU_TO_STR(whole(given)));
		if (!played_by) return refuse_unopened(std::move(*unopened));
		update_plan plan = std::move(*played_by);
		if (!brought.empty()) plan.constants = run_constants();
		if (alt_written) {
			plan.played_choices = tree<node>::geth(alt);
			plan.written_choices = tree<node>::geth(alt_written);
		}
		if (const bool alone = last_resort || update_alone.contains(given);
			revised_clause && !nothing_to_revise
			&& (alone || cand.operator_fm))
				plan.revised.push_back({
					tree<node>::geth(revised_part),
					tree<node>::geth(revised_clause), alone });
		tell_rules_met(plan, cand.met);
		plan.ways = cand.ways;
		if (cand.one_by_one) plan.one_by_one = one_by_one;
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
	trefs statements, bodies;
	::idni::tau_lang::gather_top_conjuncts<node>(applied, statements);
	for (tref s : statements)
		if (tref body = rules_alone<node>(s); body
			&& !tau::get(body).equals_T()) bodies.push_back(body);
	rules_written_ = bodies.empty() ? nullptr
		: tau::geth(build_wff_and<node>(bodies));
}

/** @internal @copydoc interpreter::written_rules_after @endinternal */
template <NodeType node>
tref interpreter<node>::written_rules_after(const update_plan& plan) const {
	std::set<std::string> changed;
	auto change = [&](tref fm) {
		for (tref o : pwr_step_outputs<node>(fm))
			changed.insert(get_var_name<node>(o)); };
	if (plan.one_by_one) change(plan.one_by_one->body);
	// the rules made of these are in no form a person wrote
	else for (const auto& part : plan.revised)
		change(part.before->get()), change(part.by->get());
	trefs out;
	auto keep = [&](tref rules) {
		for (tref c : get_cnf_wff_clauses<node>(rules))
			if (std::ranges::none_of(pwr_step_outputs<node>(c), [&](tref o) {
				return changed.contains(get_var_name<node>(o)); }))
					out.push_back(c); };
	if (rules_written_) keep(rules_written_->get());
	if (plan.one_by_one) out.push_back(plan.one_by_one->body);
	else if (plan.written_update) {
		trefs statements;
		::idni::tau_lang::gather_top_conjuncts<node>(
			plan.written_update->get(), statements);
		for (tref s : statements)
			if (tref body = rules_alone<node>(s)) keep(body);
	}
	return build_wff_and<node>(out);
}

/** @internal @copydoc interpreter::written_rules_fm @endinternal */
template <NodeType node>
tref interpreter<node>::written_rules_fm() const {
	return rules_written_ ? rewriter::replace<node>(
		read_chosen_constants<node>(rules_written_->get(), constants_), memory)
		: nullptr;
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
	if (plan.one_by_one) for (rules_given_way g : plan.one_by_one->given) {
		g.rules = shown_names(std::move(g.rules));
		if (g.rules.empty()) continue;
		text += (text.empty() ? "" : "\n") + rule_replaced_text(g,
			condition(g.where), g.where && tau::get(g.where).equals_T());
		given_way.insert(g.rules.begin(), g.rules.end());
	}
	for (const auto& part : plan.revised) {
		tref body = body_of(part.before->get());
		if (!body) body = tau::_T();
		tref by = body_of(part.by->get());
		if (!by) continue;
		rules_given_way g;
		if (part.replaced) {
			g.where = tau::_T();
			for (tref o : pwr_step_outputs<node>(body))
				g.rules.insert(get_var_name<node>(o));
			g.free = g.rules;
			for (tref o : pwr_step_outputs<node>(by))
				g.free.erase(get_var_name<node>(o));
		} else {
			// the update stands whatever becomes of its report
			auto found = rules_given_way_to<node>(body, by, time_point);
			if (!found.has_value()) continue;
			g = std::move(found.value());
			if (part.met) g.rules = part.met->changed, g.free = part.met->free;
		}
		// Where the rules define their outputs one after the other, the
		// steps at which the part gives way are those at which one of its
		// rules would: the same condition, in the terms of the rules as
		// written, where that of the whole part can be too long to read.
		std::string where = condition(g.where);
		if (g.where && !tau::get(g.where).equals_T())
			if (auto ruled = revise_rule_by_rule<node>(body, by,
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
	if (!plan_changes_run(*plan)) {
		LOG_INFO << "The running specification says this already.\n\n";
		given_ = std::make_shared<const std::vector<given_statement<node>>>(
			given_after_(update, false, {}));
		last_update = update_result::accepted(spec_revision_, false);
		applied.keep();
		return r.with_assert_check_value(true);
	}
	// A compiled update shows, and is fed back as `this`, as written
	// (written_form): its term stands for the clauses that read its
	// hidden streams, which only decide realizability and are never shown.
	const bool term_added = compiled_update && pending_term_;
	// its literals' fixed steps and time constraints count from the step
	// it takes effect at (a prefix is never reused: a stale entry of an
	// update not committed is harmless)
	if (term_added) {
		written_terms_.emplace_back(pending_prefix_, pending_term_);
		written_term_steps_[pending_prefix_] = (int_t)time_point;
	}
	tref planned = provider_spec_fm<node>(plan->provider);
	// The planned specification with the hidden choices of this revision
	// as constants again (update_plan::written_choices), as `this` reads
	// it (written_form).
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
	// that read its hidden streams (written_form): every such clause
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
	// written_form shows each term whole, its clauses that read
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
	// What `this` reads (written_form) from the next step on, set now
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
	{
		rule_ways asked;
		asked.add<node>(update);
		std::erase_if(open_ways_, [&](const rule_ways& x) {
			return x.shares(asked.outputs); });
		std::ranges::move(plan->ways, std::back_inserter(open_ways_));
	}
	// A data-game plan names the candidate as given, before the values of
	// the constants it brought were put in. A specification that reads a
	// hidden stream or a hidden choice (its choices as constants again)
	// shows as `this` will show it: the hidden choices open (the union
	// over a selector), a compiled term as written, or why it has no
	// exact written form; never a hidden name.
	std::string shown = plan->spec_str;
	if (planned && (shows_as_value(planned)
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
	auto given = std::make_shared<const std::vector<given_statement<node>>>(
		given_after_(update, true, term_added ? pending_term_ : htref{}));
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
	given_ = std::move(given);
	keep_written_rules(written_rules_after(*plan));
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
	last_update = update_result::accepted(spec_revision_, true);
	spec_revision_ = last_update.revision_after;
	// the streams of the run before this revision
	std::set<std::string> had;
	for (const auto& [v, _] : inputs) had.insert(get_var_name<node>(v));
	for (const auto& [v, _] : outputs) had.insert(get_var_name<node>(v));
	outputs = std::move(plan->outputs);
	inputs = std::move(plan->inputs);
	for (const std::string& name : stream_names_())
		if (!had.contains(name))
			stream_since_.insert_or_assign(name, (int_t)time_point);

	output_stream_sources = std::move(plan->output_sources);
	input_stream_sources = std::move(plan->input_sources);
	// the run plays the strategy of the revised specification
	provider_ = std::move(plan->provider);
	cached_solution = std::move(plan->solution);
	compute_lookback_and_initial();
	sync_goal_records();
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
	// Streams are compared as trees: what is asked today, after the update and by a
	// statement reads them all at one time variable. A formula that reads ahead
	// stays as it is, and one with a time constraint on a variable of another name.
	auto reads_ahead = [](tref fm) {
		return std::ranges::any_of(tau::get(fm).select_top(
			is_child<node, tau::io_var>), [](tref v) {
				return tau::get(io_var_node<node>(v))[1][0].is(
					tau::fwd_shift); }); };
	tref time = nullptr;
	auto at_one_time = [&](tref fm) {
		if (reads_ahead(fm)) return fm;
		if (!time) time = time_variable_of<node>(trefs{ fm });
		if (!time || (relative_time_var<node>(fm) != get_var_name<node>(time)
			&& tau::get(fm).find_top(is<node, tau::ctnvar>))) return fm;
		return read_at_time<node>(fm, time);
	};
	// A specification as its player holds it, without the goals that are
	// met, and its outputs; nullptr when the player holds none.
	struct played_spec {
		tref fm = nullptr;
		names outs;
		bool goal = false;
	};
	auto played_by = [&](const std::shared_ptr<step_provider<node>>& player) {
		played_spec p;
		if (tref fm = provider_spec_fm<node>(player)) {
			p.fm = at_one_time(still_asked(fm));
			p.outs = outputs_of(p.fm);
			p.goal = !tau::get(p.fm).equals_T()
				&& !is_always_only<node>(p.fm);
		}
		return p;
	};
	const played_spec today = played_by(provider_),
		after = played_by(plan.provider);
	// the outputs of a specification that changes: no other statement loses
	names changed;
	if (!today.fm || !after.fm
		|| !tau::subtree_equals(today.fm, after.fm))
	{
		changed = today.outs;
		changed.insert(after.outs.begin(), after.outs.end());
	}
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
	// the same of what @p p says about @p outs
	auto step_of = [&](const played_spec& p, const names& outs) {
		return meet(p.outs, outs) ? asked_of(p.fm) : tau::_T();
	};
	// Whether what @p p says about @p outs implies @p s along every trace,
	// for a goal.
	auto follows = [&](const played_spec& p, const names& outs, tref s) {
		const tref fm = meet(p.outs, outs)
			? unsqueeze_always(p.fm) : tau::_T();
		tref implied;
		{
			use_hooks_guard<node> hooks_off(false);
			implied = inputs_as_outputs<node>(tau::build_wff_imply(
				with_played_values(fm), s));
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
		tref s = at_one_time(with_played_values(given.formula->get()));
		const names outs = outputs_of(s);
		if (!meet(outs, changed)) continue;
		// A goal is broken by no single step, and a term by none of its
		// clauses alone: such a statement is asked about along whole traces.
		if (given.of_term) s = for_some_choice(s, given.step >= time_point);
		tref asked = given.of_term || !is_always_only<node>(s) ? nullptr
			: asked_of(s), step_today = nullptr, step_after = nullptr;
		if (asked) {
			step_today = step_of(today, outs);
			step_after = step_of(after, outs);
		}
		if (!asked || !step_today || !step_after) {
			TAU_TRY(const bool holds, follows(today, outs, s));
			if (!holds) continue;
			TAU_TRY(const bool stays, follows(after, outs, s));
			if (!stays) whole.push_back({ given, true, nullptr });
			continue;
		}
		tref broken = tau::build_wff_neg(asked);
		tref lost = tau::build_wff_and(step_after, broken);
		TAU_TRY(const bool loses, can_hold_from_here_(lost));
		if (!loses) continue;
		// the goals beside the always statements can keep it all the same
		if (after.goal && meet(after.outs, outs)) {
			TAU_TRY(const bool stays, follows(after, outs, s));
			if (stays) continue;
		}
		TAU_TRY(tref where, pwr_exists_current_outputs<node>(lost));
		tref already = tau::build_wff_and(step_today, broken);
		TAU_TRY(bool lost_some, can_hold_from_here_(already));
		if (lost_some && today.goal && meet(today.outs, outs)) {
			TAU_TRY(const bool holds, follows(today, outs, s));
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
		|| plan.constants.size() > constants_.size();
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
	tref running, tref update, const int_t start_time, tref& revised_clause)
{
	revised_clause = nullptr;
	bool_carrier_scope<node> carrier(bool_carrier_);
	result<std::optional<htrefs>> r;
	LOG_TRACE << "pointwise_revision/running: " << LOG_FM(running);
	LOG_TRACE << "pointwise_revision/update: " << LOG_FM(update);
	LOG_TRACE << "pointwise_revision/start_time: " << start_time;
	// A running formula that is a disjunction gives one alternative for each
	// of its clauses. They are not normalized as specifications: that decides
	// whether every input can be answered, and would drop an alternative that
	// needs the help of the inputs.
	//
	// Nested temporal operators (U/R/W/S/T) and one below a negation are no
	// always or sometimes statements of a clause: the full temporal algorithm
	// (pointwise_revision_temporal) revises such a formula as a whole.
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
	if (has_nested_temporal(update) || has_nested_temporal(running)) {
		LOG_DEBUG << "Nested temporal operators: the full temporal "
			"algorithm revises";
		TAU_TRY(tref rev, pointwise_revision_temporal<node>(
			running, update, start_time, 0));
		if (!rev) return r.with_error(code::internal_error,
			"temporal revision produced no formula");
		if (tau::get(rev).equals_F())
			return r.with_assert_check_value(std::nullopt);
		revised_clause = update;
		return r.with_assert_check_value(
			std::optional<htrefs>(htrefs{ tau::geth(rev) }));
	}

	trefs alts;
	// the paths of the running formula as they are, for an update that changes
	// nothing
	trefs unchanged;
	for (tref c : expression_paths<node>(running)) {
		if (!tau::get(c).equals_F()) unchanged.push_back(c);
		// a rule for a step that is over asks nothing more, and
		// alternatives that differ in such rules only are one
		c = pwr_without_past_constraints<node>(c, start_time);
		if (tau::get(c).equals_F() || std::any_of(
			alts.begin(), alts.end(), [&](tref e) {
				return tau::subtree_equals(e, c); }))
					continue;
		alts.push_back(c);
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
		revised_clause = update;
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
			start_time, &memo, 0));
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
		if (spec_implies_clause) {
			LOG_DEBUG << "Every step of the alternatives meets the update "
				"clause: they stay unchanged";
			revised_clause = clause;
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
		// are asked at every step: these are tried first.
		trefs whole(n, nullptr);
		bool any_always = false;
		for (size_t i = 0; i < n; ++i) {
			if (tref aw = pwr_always_part<node>(alts[i]); aw)
			{
				bodies[i] = tau::trim2(aw);
				any_always = true;
			}
			alt_sometimes[i] = pwr_statements<node>(alts[i],
				tau::wff_sometimes);
		}

		// the goals of an alternative stand beside what is made of its rules
		auto with_spec_sometimes = [&](tref base, const trefs& sts) {
			return sts.empty() ? base : build_wff_and<node>(base,
				build_wff_and<node>(sts));
		};

		trefs new_alts;
		if (!any_always) {
			LOG_DEBUG << "No alternative has an always part: the update "
				"clause replaces them, keeping their sometimes clauses";
			// No alternative carries an always part: the update
			// clause replaces the always-free spec, keeping each
			// alternative's sometimes clauses where possible.
			if (n == 0) new_alts.push_back(clause);
			for (size_t i = 0; i < n; ++i)
				new_alts.push_back(with_spec_sometimes(
					clause, alt_sometimes[i]));
		} else {
			// Each alternative's always body and the update's keep the
			// step they are written at: both hold at every step from the
			// one the update takes effect at, reading the steps before
			// it as the run played them.
			tref u_body = upd_always
				? tau::trim2(upd_always) : nullptr;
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
					// the parts come as one
					bool freed = false;
					TAU_TRY(tref kept, pwr_by_groups<node>(bodies[i],
						u_body, [&](tref phi, tref psi) {
							auto k = pwr_free_where_named<node>(phi,
								psi, start_time);
							if (k.has_value() && !tau::subtree_equals(
								k.value(), phi)) freed = true;
							return k;
						}));
					if (!freed) kept = bodies[i];
					if (!tau::subtree_equals(kept, bodies[i])) {
						TAU_TRY(whole[i], normalize_non_temp<node>(
							drop_repeated_conjuncts<node>(
								build_wff_and<node>(bodies[i], u_body))));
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
				start_time, &memo, 0));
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
				revised_clause = clause;
				return r.with_assert_check_value(
					std::optional<htrefs>(to_htrefs({ normalized })));
			}
			// An entry that adds nothing is dropped (finalize_alternatives
			// drops the dead and the repeated ones). When every entry is an
			// always body that reads its own step only
			// (pwr_reads_its_step_only), that is one whose `ex outputs.`
			// implies the disjunction of the earlier ones', and one that the
			// next entry contains and that allows as much where it solves.
			auto prune_revision = [&](const trefs& in) -> result<trefs> {
				result<trefs> r;
				std::vector<bool> keep(in.size(), true);
				if (std::ranges::all_of(in, [](tref alt) {
					tref aw = pwr_always_part<node>(alt);
					return aw && pwr_statements<node>(alt,
						tau::wff_sometimes).empty()
						&& pwr_reads_its_step_only<node>(
							tau::trim2(aw)); }))
				{
					tref reach = nullptr;
					for (size_t k = 0; k < in.size(); ++k) {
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
				// Alternative without an always part under an
				// always-free update: it contributes no
				// conjoined body; the clause itself takes its
				// place.
				if (!bodies[i]) {
					new_alts.push_back(with_spec_sometimes(clause,
						alt_sometimes[i]));
					continue;
				}
				for (tref body : { whole[i], bodies[i] }) {
					// Dead alternative: the conjunction with the
					// update is pointwise unsatisfiable.
					if (!body || tau::get(body).equals_F()) continue;
					tref alt = build_wff_and<node>(
						build_wff_always<node>(body),
						build_wff_and<node>(upd_sometime));
					// Also dead when no input sequence lets it hold over
					// time (each step solvable, the run not). One that needs
					// the inputs' cooperation stays.
					auto live = is_tau_formula_sat<node>(
						inputs_as_outputs<node>(alt), start_time,
						false, 0);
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
					const bool alive = live.value();
					r.merge(std::move(live));
					if (!alive) {
						LOG_DEBUG << "Alternative with no execution "
							"under any input dropped: " << LOG_FM(alt);
						continue;
					}
					new_alts.push_back(with_spec_sometimes(alt,
						alt_sometimes[i]));
				}
			}
			// the update alone last, where it cannot stand beside the rules
			if (!plain_ok) new_alts.push_back(clause);
			if (u_body) {
				TAU_TRY(new_alts, prune_revision(new_alts));
			}
		}
		auto final_alts = r.merge_take(finalize_alternatives(new_alts));
		if (!final_alts) return r;
		if (final_alts->empty()) continue;
		LOG_DEBUG << "Revised alternatives: " << LOG_VAL(*final_alts);
		revised_clause = clause;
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
	const tref fm = provider_spec_fm<node>(provider_);
	return fm ? fm : tau::_T();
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
	// a compiled program holds no specification
	const tref fm = provider_spec_fm<node>(provider_);
	if (!fm) return "T.";
	if (shows_as_value(fm))
		return shown_spec_text(fm);
	tref played = with_played_values(fm);
	if (spec_revision()) played = written_step_guards<node>(played);
	print_read_back_types_scope read_back;
	return TAU_TO_STR(played);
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
	// as a constant, and written_form takes the union over it).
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
	result<void> r;
	bool_carrier_scope<node> carrier(bool_carrier_);
	run_session_scope<node> session(ctx);
	using game_provider = data_game_step_provider<node>;
	using composite = composite_step_provider<node>;
	using game_ptr = std::shared_ptr<game_provider>;
	game_ptr restart;
	// Prepare a revised strategy before changing the current snapshot.
	// A part that already starts at step zero can wait until commit.
	auto prepare = [&](const game_ptr& game, tref fm) -> result<void> {
		result<void> r;
		if (!ltl_finite_reading() && start_lookback<node>(fm)) {
			TAU_TRY(fm, start_at_step_zero<node>(fm));
			fm = tau::reget(fm);
		}
		restart = std::make_shared<game_provider>(game->strategy, fm);
		restart->reset_from_start(true);
		return r.with_value();
	};
	if (auto game = std::dynamic_pointer_cast<game_provider>(provider_);
		game && game->needs_restart()) {
		if (game->restart_error)
			return r.with_error(code::unsupported_operation, game->restart_error);
		TAU_TRY_VOID(prepare(game, game->from_start()));
	} else if (auto group = std::dynamic_pointer_cast<composite>(provider_)) {
		auto parts = group->parts;
		for (const auto& part : parts) if (part->restart_error)
			return r.with_error(code::unsupported_operation, part->restart_error);
		for (auto& part : parts) {
			if (!part->needs_restart()) continue;
			TAU_TRY_VOID(prepare(part, part->from_start()));
			if (restart->formula_only_after_reset) {
				// the whole can have a strategy where a part has none
				if (parts.size() > 1) {
					trefs all;
					for (const auto& p : group->parts) all.push_back(p->from_start());
					TAU_TRY_VOID(prepare(part, build_wff_and<node>(all)));
					if (!restart->formula_only_after_reset
						&& restart->unsolved_after_reset)
					{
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
	} else provider_->reset();
	if (restart) {
		if (!restart->unsolved_after_reset) {
			cached_solution.reset();
			if (restart->strategy->view)
				cached_solution = shared_optional<
					ltl_aba_solution<node>>(restart->strategy->view);
		}
		provider_ = std::move(restart);
	}
	memory.clear();
	history_.clear();
	past_carry_.clear();
	// the revised specification is the one the run starts with
	given_.reset();
	time_point = 0;
	formula_time_point = 0;
	announced_step_ = -1;
	last_outputs_.clear();
	// The run starts again: every goal counts from step 0.
	goal_records_.clear();
	stream_since_.clear();
	// A new strategy can require a different lookback.
	compute_lookback_and_initial();
	return r.with_value();
}

/** @internal @copydoc interpreter::current_state @endinternal */
template <NodeType node>
result<size_t> interpreter<node>::current_state() const {
	result<size_t> r;
	// a run whose reset found no program has no player
	const auto at = provider_ ? provider_->strategy_state() : std::nullopt;
	return r.with_assert_check_value(at.value_or(0));
}

// ── admissible_outputs ────────────────────────────────────────────────────────

/** @internal @copydoc interpreter::admissible_outputs @endinternal */
template <NodeType node>
result<std::vector<assignment<node>>>
interpreter<node>::admissible_outputs(size_t max_results)
{
	bool_carrier_scope<node> carrier(bool_carrier_);
	run_session_scope<node> session(ctx);
	return provider_->admissible(memory, time_point, max_results);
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
	if (!cached_solution.has_value()) return "";
	return mealy_dot(cached_solution->aut);
}

// ── determinise ───────────────────────────────────────────────────────────────

/** @internal @copydoc interpreter::determinise @endinternal */
template <NodeType node>
hoa_automaton interpreter<node>::determinise() const {
	if (!cached_solution.has_value()) return hoa_automaton{};
	return cached_solution->aut;
}

// ── boundary_traces ───────────────────────────────────────────────────────────

/** @internal @copydoc interpreter::boundary_traces @endinternal */
template <NodeType node>
std::vector<std::vector<size_t>>
interpreter<node>::boundary_traces(int n, int max_length) const {
	if (n <= 0 || max_length <= 0) return {};
	if (!cached_solution.has_value()) return {};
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
	// maximal update is as good as another's. A path whose maximal update
	// could not be decided does not stop the search for another path's. The
	// fallback below gives an update that need not be maximal, so it runs only
	// when no path gave up.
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
	// read with the run's values as the step reads them
	run_values_scope run_values;
	run_update_scope run_update_reading;
	result<trefs> r;
	trefs appeared;
	for (int_t t = time_point; t <= time_point + lookback; ++t) {
		const int_t at = std::max(t, formula_time_point);
		for (const auto& h : live_probe_atoms) {
			TAU_TRY(tref atom, update_to_time_point<node>(h->get(), at));
			if (std::ranges::none_of(vars, [&](tref v) {
					return contains<node>(atom, v); }))
				continue;
			TAU_TRY(atom, syntactic_formula_simplification<node>(
				rewriter::replace<node>(atom, memory)));
			for (tref v : vars)
				if (contains<node>(atom, v)
					&& std::ranges::none_of(appeared, [&](tref n) {
						return tau::get(n) == tau::get(v); }))
							appeared.emplace_back(v);
		}
	}
	LOG_DEBUG << "Inputs the table reads within the lookback: "
		<< LOG_VAL(appeared);
	return r.with_value(std::move(appeared));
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
	// game reads a stream the run never had as 0 there (prior_values_of):
	// the first operand always, the running specification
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

/** @internal @copydoc interpreter::spec_as_shown @endinternal */
template <NodeType node>
tref interpreter<node>::spec_as_shown(tref fm, std::string& why) const {
	if (!fm) return nullptr;
	auto written = [&](tref f) { return written_form(unsqueeze_always(
		with_played_values(with_choices_written(f))), why); };
	if (open_ways_.empty()) return written(fm);
	// a rule that can be kept in several ways, as the union of them
	trefs statements, alone;
	::idni::tau_lang::gather_top_conjuncts<node>(fm, statements);
	for (tref s : statements) {
		const bool every_step = tau::get(s).child_is(tau::wff_always);
		trefs bodies{ s };
		if (every_step) bodies.clear(),
			::idni::tau_lang::gather_top_conjuncts<node>(tau::trim2(s), bodies);
		for (tref b : bodies) {
			rule_ways one;
			one.add<node>(b);
			if (std::ranges::none_of(open_ways_, [&](const rule_ways& x) {
				return x.shares(one.outputs); }))
					alone.push_back(every_step ? tau::build_wff_always(b) : b);
		}
	}
	tref value = alone.empty() ? nullptr : written(build_wff_and<node>(alone));
	if (!alone.empty() && !value) return nullptr;
	for (const rule_ways& x : open_ways_) {
		tref any = nullptr;
		for (const htref& way : x.ways) {
			const tref one = written(way->get());
			if (!one) return nullptr;
			use_hooks_guard<node> hooks_off(false);
			any = any ? tau::build_bf_or(any, one) : one;
		}
		use_hooks_guard<node> hooks_off(false);
		value = value ? tau::build_bf_and(value, any) : any;
	}
	return value;
}

/** @internal @copydoc interpreter::spec_reads_hidden @endinternal */
template <NodeType node>
bool interpreter<node>::spec_reads_hidden() const {
	const tref fm = current_spec_fm();
	return fm && shows_as_value(fm);
}

/** @internal @copydoc interpreter::shows_as_value @endinternal */
template <NodeType node>
bool interpreter<node>::shows_as_value(tref fm) const {
	return !open_ways_.empty() || reads_hidden<node>(with_choices_written(fm));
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
specification_variables<node> spec_free_variables(tref spec) {
	std::vector<std::pair<tref, tref>> defs;
	for (const auto& [head, body] :
		definitions<node>::instance().get_sym_defs())
			defs.emplace_back(head->get(), body->get());
	auto out = variables_as_written<node>(spec, defs);
	auto& names = out.names;
	// The time t given to a definition that reads a stream at it, as in
	// `p(t) := o1[t] = 0. always p(t)`, is no variable: with the calls
	// applied no t is left but in the streams. A t of any other call is one.
	auto time = std::ranges::find(names, "t");
	if (time == names.end()
		|| !tree<node>::get(spec).find_top(is<node, tree<node>::ref>))
			return out;
	const auto& t = tree<node>::get(spec);
	rr<node> calls;
	if (t.is(tree<node>::spec) || (t.is(tree<node>::start)
		&& t.child_is(tree<node>::spec)))
	{
		auto own = get_nso_rr<node>(
			*definitions<node>::instance().get_io_context(),
			t.is(tree<node>::spec) ? spec : t.first());
		if (!own.has_value()) return out;
		calls = own.value();
	} else calls.main = tree<node>::geth(spec);
	add_given_definitions<node>(calls.rec_relations,
		definitions<node>::instance().get_sym_defs());
	auto applied = nso_rr_apply<node>(calls);
	if (!applied.has_value() || !applied.value()) return out;
	const auto left = variables_as_written<node>(applied.value(), {});
	if (std::ranges::find(left.names, "t") == left.names.end()) names.erase(time);
	return out;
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
	if (auto names = variables_as_written<node>(form, {}); !names.empty())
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
	// Whether the standard input ended
	bool ended = false;
	reads_to_come to_come;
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
		if (auto_continue) to_come = {};
		// If there is no input, ask the user if execution should continue
		if (!auto_continue && steps == 0
			&& !(reads_files_alone() && to_come.any(intrprtr)))
		{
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
				stop = values_that_wait(typed.values, typed,
					stream_pos(time_point)).empty() || !to_come.any(intrprtr);
				if (stop) tell_unread();
			}
			if (stop) {
				taken.keep();
				break;
			}
		} else if (!ctx.console_output_factory) std::cout << "\n";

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
	candidate_streams&& cs, std::string&& spec_str)
{
	update_plan plan;
	plan.inputs = std::move(cs.inputs);
	plan.outputs = std::move(cs.outputs);
	plan.input_sources = std::move(cs.input_sources);
	plan.output_sources = std::move(cs.output_sources);
	plan.spec_str = std::move(spec_str);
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
