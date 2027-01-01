// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__INTERPRETER_TMPL_H__
#define __IDNI__TAU__INTERPRETER_TMPL_H__

#include <algorithm>
#include <bit>
#include <cassert>
#include <cstddef>
#include <filesystem>
#include <iostream>
#include <iterator>
#include <limits>
#include <set>
#include <sstream>
#include <chrono>
#include <string>
#include <type_traits>
#ifdef __linux__
#include <malloc.h>
#endif

#include "atomless_decode.h"
#include "ba_types.h"
#include "heuristics/modular_word.h"
#include "independent_parts.h"
#include "pointwise_revision.h"
#include "revision_memory.h"
#include "revision_rule_text.h"
#include "revision_union.h"
#include "scoped_value.h"
#include "second_order/so_tau.h"
#include "tau_bdd.h"
#include "union_find.h"
#include "union_find_with_sets.h"
#include "value_parameters.h"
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
	bool bare_answer() const override { return inner->bare_answer(); }
};

// A tuple is decoded before read() sees any member. A bare quit at
// its prompt is an empty read, just as at a scalar prompt. No tuple
// literal is a quit word. A named answer or a file row is always data.
template <typename Source>
struct tuple_input : Source {
	using Source::Source;
	using Source::get;
	std::optional<std::string> get(size_t step) override {
		auto row = Source::get(step);
		if (row && this->bare_answer() && is_quit_answer(*row)) row->clear();
		return row;
	}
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

template <NodeType node>
std::shared_ptr<file_input_stream> find_file_input(
	const std::shared_ptr<serialized_constant_input_stream>& stream)
{
	return std::dynamic_pointer_cast<file_input_stream>(
		physical_input<node>(stream));
}

template <NodeType node>
static std::pair<std::string, size_t> uconst_name_and_type(tref n);

// The tau-typed input @p line as the user wrote it: its specification
// (local definitions and main formula) with no construction hook run.
// Parsed as an input it is folded, and what the folding decided is gone.
// nullptr when the stream is not tau-typed, when the line has no `<` (it
// names no uninterpreted constant, so nobody asks), or does not parse.
template <NodeType node>
static tref input_text_as_written(const std::string& line, size_t type)
{
	if constexpr (pack_has_tau_ba_v<node>) {
		if (!is_tau_type<node>(type) || line.find('<') == std::string::npos)
			return nullptr;
		// `{ v }:tau` is the value v
		auto braced = split_braced_constant(line);
		tau_constant_body_scope constant_body;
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
				braced ? braced->first : line, true);
			if (typing.has_value()) return std::move(typing.value());
		}
	return std::nullopt;
}

// As in constants_as_symbols, {c}:qlt is <:c>:qlt. Only a point at
// the surface names a constant of the run. A tau value owns its symbols.
template <NodeType node>
static tref named_point_of(tref value) {
	using tau = tree<node>;
	if (!value || !tau::get(value).is(tau::bf)
		|| !tau::get(value).child_is(tau::ba_constant)) return nullptr;
	tref c = tau::trim(value);
	const size_t type = tau::get(c).get_ba_type();
	if (!type || !pack_type_is_dense_order<node>(type)) return nullptr;
	auto name = pack_constant_symbol<node>(type, c);
	if (!name) return nullptr;
	return tau::get_typed(tau::bf,
		tau::trim(tau::build_bf_uconst("", *name, type)), type);
}

/** @internal @copydoc interpreter::read @endinternal */
template <NodeType node>
result<assignment<node>> interpreter<node>::read(
	trefs& in_vars, int_t time_step)
{
	result<assignment<node>> r;

	LOG_TRACE << "read/in_vars: " << LOG_VAL(in_vars);
	LOG_TRACE << "read/time_step: " << time_step;

	std::ranges::sort(in_vars, constant_io_comp<node>);
	// The files before the console, so that no typed value goes to a step for
	// which a file has no row; among those that are typed the names decide.
	std::ranges::stable_partition(in_vars, [&](tref v) {
		const auto it = inputs.find(canonize<node>(v));
		return it != inputs.end() && it->second
			&& !it->second->asks_again();
	});
	assignment<node> value;
	for (tref var : in_vars) {
		if (tau::get(var).is_output_variable()
			|| get_io_time_point<node>(tau::trim(var)) > time_step) continue;
		tref vn = canonize<node>(var);
		// named until its value is taken: any failure below is this
		// stream's
		failed_read_stream = get_var_name<node>(var);

		auto it = inputs.find(vn);
		if (it == inputs.end()) {
			return r.with_assert_check_error(code::invalid_input_stream,
				"failed to find the input stream for the stream",
				{{label::name, failed_read_stream}});
		}
		// The row belongs to the step requesting the value, even
		// when the variable names an earlier position.
		auto maybe_line = it->second->get(stream_pos(time_step));
		if (!maybe_line.has_value()) {
			// the cause a stream left behind, since get() has no channel:
			// a row that holds no value is no failure to read
			report cause = take_pending_report();
			const bool no_value = report_has_code(cause, code::parse_error)
				&& !report_has_code(cause, code::io_error);
			r.error(no_value ? code::parse_error : code::io_error,
				"failed to read from the input stream",
				{{label::name, failed_read_stream}});
			r.append(std::move(cause));
			return r;
		}
		const auto& line = *maybe_line;
		missing_in_update_scope update_text(
			missing_in_update_from(var, line, time_step + 1, in_vars));

		const size_t type = ctx.type_of(vn);
		if (line.empty() || (type && it->second->bare_answer()
			&& ends_the_run<node>(line, get_ba_type_tree<node>(type))))
		{ // no more inputs
			LOG_DEBUG << "Empty input line for " << LOG_FM(var)
				<< ": the input ends, values read so far: " << LOG_VAL(value);
			ended_stream = std::move(failed_read_stream);
			input_ended = true;
			break;
		}
		// Reject only a row we got. On retry the stream must give
		// its correction, while earlier streams keep their rows.
		auto parsed = r.merge_take(read_value(var, line, type, nullptr));
		if (!parsed) {
			it->second->reject(stream_pos(time_step));
			return r;
		}
		value[var] = *parsed;
	}

	if (!input_ended) LOG_TRACE << "read/value: " << LOG_VAL(value);
	failed_read_stream.clear();
	return r.with_assert_check_value(std::move(value));
}

template <NodeType node>
result<tref> interpreter<node>::read_value(tref var, const std::string& line,
	size_t type, auto reject)
{
	result<tref> r;
	constexpr bool stream = std::is_null_pointer_v<decltype(reject)>;
	if (stream && !type)
		return r.with_assert_check_error(code::missing_type_information,
			"failed to find the type for the stream",
			{{label::name, failed_read_stream}});
	// Both the joint stream typing and the reading of a value use the
	// declarations of the program that is asking for it.
	const scoped_value types{ value_type_defs<node>,
		input_type_defs.empty() ? value_type_defs<node> : &input_type_defs };
	const scoped_value names{ value_type_names,
		input_type_defs.empty() ? value_type_names : &input_type_names };
	// A tau input carries its own constants. Save its text for the order
	// of names if it is later applied as an update.
	const tref written = stream ? input_text_as_written<node>(line, type) : nullptr;
	auto typing = typing_of_value<node>(line, type);
	report free_time;
	auto cnst = r.merge_take([&] {
		const scoped_value noted(free_time_of_value, &free_time);
		const tau_stream_typing_scope as_typed(
			typing ? &*typing : tau_stream_typing_in_force);
		return ba_constants<node>::get_input(line,
			get_ba_type_tree<node>(type));
	}());
	if (!cnst) {
		if constexpr (!stream) return reject(r, false);
		auto type_name = r.merge_take(get_ba_type_name<node>(type));
		const std::string form =
			pack_constant_form<node>(get_ba_type_tree<node>(type));
		return r.with_assert_check_error(code::parse_error,
			"failed to parse the input value for the stream"
				+ (form.empty() ? "" : ", which takes " + form),
			{{label::value, truncate_for_message(line)},
			 {label::name, failed_read_stream},
			 {label::type_name, type_name.value_or(std::string("INVALID"))},
			 {label::time_point,
				get_io_time_point<node>(tau::trim(var))}});
	}

	// a stream of the run the input annotates with another type
	// refuses the input, as it refuses an update, and the run goes on
	if (!r.merge_take(check_input_stream_types(typing))) {
		if (!stream) last_update = update_result::refused(
			spec_revision(), update_refusal::type);
		return r;
	}
	// Apply definitions before the closure check.
	auto applied = r.merge_take(input_with_definitions(line, std::move(*cnst)));
	if (!applied) return r;

	tref wrapped_const = build_bf_ba_constant<node>(
		applied->first, type);
	// A parsed value its type does not hold is refused, not read
	// as a null.
	if (!wrapped_const) return not_a_value_of_type<node>(r, type);
	// Refuse a missing point while the stream can retry the row.
	if (tref point = stream ? named_point_of<node>(wrapped_const) : nullptr) {
		TAU_TRY(tref value, named_point_value(point));
		input_readings_[tau::geth(wrapped_const)].point = tau::geth(value);
	}

	// Check that the input is a closed formula
	TAU_TRY(bool is_open, has_open_tau_fm_in_constant<node>(wrapped_const));
	if (is_open) {
		if constexpr (!stream) return reject(r, true);
		LOG_DEBUG << "Input for " << LOG_FM(var)
			<< " is an open Tau formula, rejected: "
			<< LOG_FM(wrapped_const);
		return r.with_assert_check_error(code::parse_error,
			"the input value is an open Tau formula",
			{{label::value, truncate_for_message(line)},
			 {label::name, failed_read_stream},
			 {label::time_point,
				get_io_time_point<node>(tau::trim(var))}});
	}
	if (written) {
		tref main = tau::get(written).find_top(is<node, tau::main>);
		auto& text = input_readings_[tau::geth(wrapped_const)].text;
		if (!text) text = tau::geth(main ? tau::trim(main) : written);
	}
	record_offered_rule(get_var_name<node>(var), get_io_time_point<node>(tau::trim(var)),
		line, wrapped_const, std::move(free_time));
	return r.with_value(wrapped_const);
}

template <NodeType node>
trefs update_source_rules(interpreter<node>& i, tref spec, bool compared = false);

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

	for (tref io_var : io_vars) {
		tref vn = canonize<node>(io_var);
		assert(vn != nullptr);
		auto it = outputs.find(vn);
		if (it == outputs.end())
			return r.with_assert_check_error(code::invalid_output_stream,
				"failed to find the output stream for the stream",
				{{label::value, TAU_TO_STR(io_var)}});
		std::stringstream ss;
		// Console formatting can split a tau value over several lines.
		// A file reader takes each line as a separate value.
		const bool highlighting = pretty_printer_highlighting;
		const bool indenting = pretty_printer_indenting;
		if ((highlighting || indenting) && !it->second->shows_highlighting())
			pretty_printer_highlighting = pretty_printer_indenting = false;
		const tref value = output_values.find(io_var)->second;
		const size_t type = ctx.type_of(vn);
		auto ser = r.merge_take(serialize_constant<node>(ss, value, type));
		pretty_printer_highlighting = highlighting;
		pretty_printer_indenting = indenting;
		if (!ser) return r;
		if (!*ser) return r.with_assert_check_error(code::invalid_output_stream,
			messages::no_ba_element_assigned_to_output,
			{{label::value, TAU_TO_STR(io_var)}});
		auto row = std::move(ss).str();
		// Solving u can bind a free t under always. Show the single
		// source rule that update_time_refusal will check, without
		// assigning a composite update the text of one of its inputs.
		const int_t at = get_io_time_point<node>(tau::trim(io_var));
		if (at == time_point - 1 && is_tau_type<node>(type)
			&& get_var_name<node>(vn) == "u"
			&& std::dynamic_pointer_cast<console_prompt_output_stream>(it->second))
		{
			if (tref fm = unpack_tau_constant<node>(value);
				fm && tau::get(fm).child_is(tau::wff_always))
			{
				const auto rules = update_source_rules<node>(*this, current_spec_fm());
				if (rules.size() == 1 && open_time_fragment<node>(rules.front()))
					row = TAU_TO_STR(rules.front());
			}
		}
		LOG_DEBUG << "Write " << LOG_FM(io_var) << " := " << row;
		if (!it->second->put(row, stream_pos(at)))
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

// Build beside the current streams. A tuple can reuse its physical
// stream and cursor, a file need not be reopened and emptied, and a
// failed build leaves both maps in place.
// A scalar and a tuple root have the same physical stream rules. Only
// the tuple takes sole ownership and gives each member a path into it.
template <NodeType node, typename Stream>
static result<bool> build_streams(const io_context<node>& ctx,
	const subtree_map<node, size_t>& current,
	const subtree_map<node, std::shared_ptr<Stream>>& previous,
	const subtree_map<node, size_t>& sources,
	subtree_map<node, std::shared_ptr<Stream>>& streams,
	subtree_map<node, size_t>& stream_sources,
	const std::map<std::string, std::shared_ptr<Stream>>& remaps,
	const auto& factory, auto&& fresh)
{
	result<bool> r;
	// Both destinations may alias the previous maps.
	subtree_map<node, std::shared_ptr<Stream>> out;
	subtree_map<node, size_t> out_sources;
	constexpr bool input = std::is_same_v<Stream, serialized_constant_input_stream>;
	using prompt = std::conditional_t<input, console_prompt_input_stream,
		console_prompt_output_stream>;
	using tuple_prompt = std::conditional_t<input, tuple_input<prompt>, prompt>;
	using bridge = std::conditional_t<input, tuple_input<adt_shared_physical_input_stream>,
		adt_shared_physical_output_stream>;
	using group = std::conditional_t<input, adt_tuple_reader<node>,
		adt_tuple_writer<node>>;
	using member = std::conditional_t<input, adt_member_input_stream<node>,
		adt_member_output_stream<node>>;
	const auto& registered = input ? ctx.inputs : ctx.outputs;

	// Layouts can change between builds. Measure this build alone, by
	// root name. Remapped inputs count, remapped and hidden outputs do not.
	subtree_map<node, size_t> roots;
	for (const auto& [root, layout] : ctx.adt_streams)
		if (layout.is_input == input)
			for (const auto& c : layout.components)
				roots[c.io_var->get()] = root;
	size_t width = 0;
	for (const auto& [v, id] : current) {
		tref var = canonize<node>(v);
		auto root = roots.find(var);
		const bool tuple = root != roots.end();
		if (tuple ? ctx.adt_streams.at(root->second).stream_id : id) continue;
		if (!input && !tuple && interpreter<node>::is_excluded_output(var))
			continue;
		const auto& name = tuple ? dict(root->second) : get_var_name<node>(var);
		if (input || !remaps.contains(name)) width = std::max(width, name.size());
	}

	std::map<size_t, std::shared_ptr<group>> groups;
	for (const auto& [v, id] : current) {
		tref var = canonize<node>(v);
		if (!registered.contains(var))
			return r.with_error(input ? code::invalid_input_stream
				: code::invalid_output_stream,
				input ? "no input stream is registered for the stream"
					: "no output stream is registered for the stream",
				{{label::name, get_var_name<node>(var)}});

		auto root = roots.find(var);
		const auto* layout = root == roots.end() ? nullptr
			: &ctx.adt_streams.at(root->second);
		const auto& name = layout ? dict(root->second) : get_var_name<node>(var);
		const size_t sid = layout ? layout->stream_id : id;
		auto remap = remaps.find(name);
		const bool mapped = remap != remaps.end();
		auto* shared = layout ? &groups[root->second] : nullptr;
		if (!shared || !*shared) {
			// A remap keeps its cursor. A declared file keeps it only
			// when the source matches. A new console gets the new width.
			auto prior = [&](tref key) -> const std::shared_ptr<Stream>* {
				if (!mapped) {
					auto old = sources.find(key);
					if (old == sources.end() || old->second != sid) return nullptr;
				}
				auto it = previous.find(key);
				return it == previous.end() ? nullptr : &it->second;
			};
			std::shared_ptr<Stream> stream;
			std::unique_ptr<Stream> physical;
			if (!mapped && !sid) {
				if (factory) stream = factory(name);
				else if (layout) physical = std::make_unique<tuple_prompt>(name, width);
				else stream = std::make_shared<prompt>(name, width);
			} else {
				// Rebuild for the current layout. Any old member
				// can supply the physical stream and its position.
				const auto* old_scalar = layout ? nullptr : prior(var);
				if (layout) {
					for (const auto& c : layout->components) {
						auto old = prior(c.io_var->get());
						if (!old) continue;
						auto m = std::dynamic_pointer_cast<member>(*old);
						if (!m) continue;
						if constexpr (input) stream = physical_input<node>(m);
						else stream = physical_output(m->writer->physical_stream());
						break;
					}
				}
				if (old_scalar) stream = *old_scalar;
				else if (!stream) {
					TAU_TRY(stream, fresh(sid, mapped ? &remap->second : nullptr));
				}
			}
			if (!layout) out.emplace(var, std::move(stream));
			else {
				if (!physical) physical = std::make_unique<bridge>(std::move(stream));
				if constexpr (input)
					*shared = std::make_shared<group>(std::move(physical), *layout);
				else *shared = std::make_shared<group>(std::move(physical),
					*layout, current);
			}
		}
		if (layout) {
			auto comp = std::ranges::find_if(layout->components,
				[&](const auto& c) { return c.io_var->get() == var; });
			DBG(assert(comp != layout->components.end());)
			auto adapter = std::make_shared<member>();
			if constexpr (input) adapter->reader = *shared;
			else adapter->writer = *shared;
			adapter->path = comp->path;
			out.emplace(var, std::move(adapter));
		}
		if (!mapped) {
			if (sid) out_sources[var] = sid;
		} else if constexpr (input) {
			// Protect the file actually read from truncation. For a
			// tuple the remap names the file and out holds an adapter.
			if (auto f = std::dynamic_pointer_cast<file_input_stream>(
				layout ? remap->second : out.at(var)))
					out_sources[var] = dict(f->path());
		}
	}
	streams = std::move(out);
	stream_sources = std::move(out_sources);
	return r.with_value(true);
}

/** @internal @copydoc interpreter::rebuild_inputs @endinternal */
template<NodeType node>
result<bool> interpreter<node>::rebuild_inputs(
	const subtree_map<node, size_t>& current_inputs,
	run_streams<node>* candidate)
{
	using reader = std::shared_ptr<serialized_constant_input_stream>;
	auto fresh = [&](size_t id, const reader* remap) -> result<reader> {
		result<reader> r;
		if (remap) return r.with_value((*remap)->rebuild());
		// A detached run opens no declared file and sees no rows.
		if (ctx.detached) return r.with_value(
			std::make_shared<vector_input_stream>(std::vector<std::string>{}));
		TAU_TRY(auto file, file_input_stream::make(dict(id)));
		return r.with_value(std::move(file));
	};
	auto& dest = candidate ? *candidate : static_cast<run_streams<node>&>(*this);
	return build_streams(ctx, current_inputs, inputs, input_stream_sources,
		dest.inputs, dest.input_stream_sources, ctx.input_remaps,
		ctx.console_input_factory, fresh);
}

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
		auto it = ctx.outputs.try_emplace(tau::geth(var), 0).first;
		LOG_DEBUG << "Output written in the specification that no part of "
			"the run plays, kept: " << LOG_FM(var);
		dropped.emplace(var, it->second);
	}
	if (dropped.empty()) return r.with_value(true);
	// The outputs are built again all together, since they are written
	// together: the labels on the console share one width, and the writer of
	// a tuple writes it only when it was built with all of its members. An
	// open file, and a stream the caller gave, stays (rebuild_outputs).
	subtree_map<node, size_t> all = std::move(dropped), ins;
	keep_run_streams(all, ins);
	return rebuild_outputs(all);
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

/** @internal @copydoc interpreter::rebuild_outputs @endinternal */
template<NodeType node>
result<bool> interpreter<node>::rebuild_outputs(
	const subtree_map<node, size_t>& current_outputs,
	run_streams<node>* candidate)
{
	// Only a new writer can truncate a file. Check active inputs and
	// those of the candidate, including aliases of the same file.
	auto reads = [](const subtree_map<node, size_t>& ins, size_t id) {
		for (const auto& [_, in] : ins) {
			std::error_code ec;
			if (in == id || std::filesystem::equivalent(dict(in), dict(id), ec))
				return true;
		}
		return false;
	};
	using writer = std::shared_ptr<serialized_constant_output_stream>;
	auto fresh = [&](size_t id, const writer* remap) -> result<writer> {
		result<writer> r;
		// A remapped file must also wait for open_deferred_outputs:
		// rebuild() would empty it even for a rejected plan, and a
		// file that cannot be opened would be told only at its first
		// value, after the plan had emptied the other new files.
		if (remap) {
			auto file = std::dynamic_pointer_cast<file_output_stream>(*remap);
			if (!file) return r.with_value((*remap)->rebuild());
			id = dict(file->path());
		}
		if (reads(input_stream_sources, id)
			|| (candidate && reads(candidate->input_stream_sources, id)))
			return r.with_error(code::invalid_output_stream,
				messages::input_and_output_on_one_file, {{label::name, dict(id)}});
		if (!remap && ctx.detached)
			return r.with_value(std::make_shared<silent_output_stream>());
		TAU_TRY(auto file, file_output_stream::make(dict(id), true));
		return r.with_value(std::move(file));
	};
	auto& dest = candidate ? *candidate : static_cast<run_streams<node>&>(*this);
	auto r = build_streams(ctx, current_outputs, outputs, output_stream_sources,
		dest.outputs, dest.output_stream_sources, ctx.output_remaps,
		ctx.console_output_factory, fresh);
	// A candidate defers opening a file; an interpreter being built
	// starts with its output files emptied, as before, and reports one it
	// cannot open.
	if (!r.has_value()) return r;
	if (candidate) return r;
	auto opened = open_deferred_outputs(outputs);
	if (!opened.has_value()) return opened;
	return r;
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

template <NodeType node>
interpreter<node>::interpreter(const interpreter& other)
	: live_registry<interpreter>(other), run_fixed<node>(other),
	run_state<node>(other), run_call(other),
	provider_(other.provider_ ? other.provider_->clone() : nullptr) {}

template <NodeType node>
interpreter<node>::interpreter(const interpreter& run, for_putting_back)
	: run_state<node>(run) {}

template <NodeType node>
interpreter<node>::whole_or_nothing::whole_or_nothing(interpreter& run,
	bool apart) : run(run), inside(run.unfinished_)
{
	if (inside && !apart) return;
	keeps_every_step = !revision_history_steps;
	provider = run.provider_;
	if (provider) put_strategy_back = provider->place();
	// Unbounded history only appends. Leave it out of the copy and
	// discard any appended steps on failure.
	std::optional<scoped_value<run_history<node>>> aside;
	if (keeps_every_step) aside.emplace(run.history_, run_history<node>{});
	before.emplace(interpreter(run, for_putting_back{}));
	run.unfinished_ = true;
}

template <NodeType node>
interpreter<node>::whole_or_nothing::~whole_or_nothing() {
	if (!before) return;
	if (kept) { run.unfinished_ = inside; return; }
	// Rollback can follow a failed allocation. Move the saved state back.
	if (run.last_update.status != update_status::refused)
		run.last_update = update_result::nothing(before->spec_revision_);
	if (keeps_every_step) {
		before->history_ = std::move(run.history_);
		before->history_.forget_from(before->time_point);
	}
	static_cast<run_state<node>&>(run) = std::move(*before);
	run.unfinished_ = inside;
	run.provider_ = std::move(provider);
	if (put_strategy_back) put_strategy_back();
}

template <NodeType node, typename F>
std::invoke_result_t<F> work_on_update(interpreter<node>& run,
	limits_state::clock::time_point began, F&& work)
{
	typename interpreter<node>::whole_or_nothing apart(run, true);
	return apart.keep_with(limited_update<node>(began,
		std::forward<F>(work)));
}

// Hidden streams have no host remap. A copy must bring them along.
template <typename remap_t>
static remap_t with_hidden_streams(remap_t given, const remap_t& run) {
	for (const auto& [name, stream] : run)
		if (is_program_set_stream(name)) given.emplace(name, stream);
	return given;
}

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

// Only a report whose errors are all unsat refutes the candidate.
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

// How a constant of name @p name is printed: `<:c>`.
template <NodeType node>
static std::string constant_text(const std::string& name) {
	return name.starts_with(":") ? "<" + name + ">" : "<:" + name + ">";
}

// On the unhooked source, left-to-right traversal gives the order to
// print chosen constants independently of tree ids and session settings.
// A quote is one node. Its own constants belong to a different formula.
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

template <NodeType node>
void add_constants_in_text_order(tref fm, std::vector<std::string>& names) {
	in_text_order<node>(fm, [&](tref n) {
		if (!is_uconst<node>(n)) return;
		std::string name = tree<node>::get(n).get_string();
		if (std::ranges::find(names, name) == names.end())
			names.push_back(std::move(name));
	});
}

template <NodeType node>
static std::vector<std::string> constants_in_text_order(const trefs& texts,
	bool program_set = false)
{
	using tau = tree<node>;
	std::vector<std::string> names;
	for (tref fm : texts) {
		if (!program_set) add_constants_in_text_order<node>(fm, names);
		// Running a term runs its literal specifications. Only these
		// literals, at one depth, supply names to the game.
		else if constexpr (pack_has_tau_ba_v<node>)
			in_text_order<node>(fm, [&](tref n) {
				const auto& t = tau::get(n);
				if (t.is(tau::bf) && t.child_is(tau::ba_constant))
					if (tref main = unpack_tau_constant<node>(n))
						add_constants_in_text_order<node>(main, names);
			});
	}
	return names;
}

// Prints `<:c> := v` for each of @p values, in the order of @p order (the
// constants as they occur in the text), a constant @p order does not name
// after the others, by its name. A run that a check of a verdict plays prints none.
template <NodeType node>
void print_chosen_constants(
	std::vector<std::pair<htref, htref>> values,
	const std::vector<std::string>& order)
{
	using tau = tree<node>;
	if (!ltl_decision_output_on) return;
	auto name_of = [](const htref& c) -> std::string {
		tref u = tau::get(c->get()).find_top(is_uconst<node>);
		return u ? tau::get(u).get_string() : std::string{};
	};
	auto rank = [&](const htref& c) {
		const std::string n = name_of(c);
		auto it = std::ranges::find(order, n);
		return std::pair{ (size_t)(it - order.begin()), n };
	};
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

// The player fixes all choices. A written formula must be able to
// reopen a union's selector and a complement's predicted values.
template <NodeType node>
static assignment<node> constant_values(
	const std::vector<std::pair<htref, htref>>& constants, bool include_hidden = false)
{
	assignment<node> values;
	for (const auto& [c, v] : constants)
		if (include_hidden || !has_hidden_choice_constant<node>(c->get()))
			values.emplace(c->get(), v->get());
	return values;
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

// The initial compilation shares w_ps. Each update owns one w_psup<n>_ prefix.
inline std::string hidden_prefix_of(std::string name) {
	if (name.starts_with(":")) name.erase(0, 1);
	if (name.starts_with("_")) name.erase(0, 1);
	if (!name.starts_with("w_psup")) return "w_ps";
	const size_t end = name.find('_', 6);
	return end == std::string::npos ? name + "_" : name.substr(0, end + 1);
}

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

// A written term stands for whole clauses. Split an always that
// reads a hidden name so its individual clauses can be matched after
// revision. To find all visible clauses, split plain rules as well.
template <NodeType node>
static bool visit_written_clauses(tref fm, bool split_visible, const auto& visit) {
	using tau = tree<node>;
	trefs cs;
	::idni::tau_lang::gather_top_conjuncts<node>(fm, cs);
	for (tref c : cs) {
		const bool always = tau::get(c).child_is(tau::wff_always);
		if (!always || !split_visible) {
			const auto prefixes = hidden_prefixes<node>(c);
			if (!always || prefixes.empty()) {
				if (!visit(c, false, prefixes)) return false;
				continue;
			}
		}
		trefs body;
		::idni::tau_lang::gather_top_conjuncts<node>(tau::trim2(c), body);
		for (tref b : body)
			if (!visit(b, true, hidden_prefixes<node>(b))) return false;
	}
	return true;
}

// The same conjunct must match wherever it stood in the conjunction.
enum class clause_view { visible, hidden };

template <NodeType node>
static subtree_set<node> cut_clauses(tref fm, clause_view view) {
	using tau = tree<node>;
	const bool visible = view == clause_view::visible;
	subtree_set<node> out;
	visit_written_clauses<node>(fm, visible, [&](tref c, bool always, const auto& prefixes) {
		if (prefixes.empty() == visible)
			out.insert(always ? tau::build_wff_always(c) : tau::trim_right_sibling(c));
		return true;
	});
	return out;
}

// The statements of @p fm that ask something, an always statement cut into its conjuncts.
template <NodeType node>
static trefs single_statements(tref fm) {
	using tau = tree<node>;
	trefs out;
	if (fm) visit_written_clauses<node>(fm, true, [&](tref c, bool always, const auto&) {
		if (!tau::get(c).equals_T())
			out.push_back(always ? tau::build_wff_always(c) : tau::trim_right_sibling(c));
		return true;
	});
	return out;
}

template <NodeType node>
static bool share_a_constant(tref a, tref b) {
	const trefs in_b = constants_of<node>(b);
	return std::ranges::any_of(constants_of<node>(a), [&](tref c) {
		return subtree_vec_contains<node>(in_b, c); });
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
		ctx.layouts.erase(dict(n));
		ctx.input_remaps.erase(n);
		ctx.output_remaps.erase(n);
	}
}

// Resolve names against this run's streams, including its hidden ones.
// Two runs may give the same name different types. Nested calls already
// in this context must leave it in place for their caller.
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
		if (session.layouts == run.layouts && same(session.types, run.types)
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
	if (held.empty()) return fm;
	tref fixed = rewriter::replace<node>(fm, held);
	// A chosen sbf now stands in the function position of its calls.
	// Substitute its letters just as after expanding a definition.
	return second_order::resolve_values<node>(fixed).value_or(fixed);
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
			// Only physical streams carry elements at run time.
			if (type && !is_reserved_stream_name(name)
				&& !ctx.layouts.contains(dict(name))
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
	return with_spec<tref>(tau::get(c), [](const auto& x) -> tref {
		if (!x.is_term_form() || !x.term || !x.term->get()) return nullptr;
		const auto& t = tau::get(x.term->get());
		return t.equals_1() || t.equals_0() || t.equals_T() || t.equals_F()
			? nullptr : x.term->get();
	});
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

template <NodeType node>
tref read_chosen_constants(tref fm,
	const std::vector<std::pair<htref, htref>>& chosen)
{
	return read_chosen_constants<node>(fm, constant_values<node>(chosen, true));
}

// The constants @p fm reads, each once, as `bf` nodes over their typed
// names, in the order they first occur in @p fm.
template <NodeType node>
trefs constants_of(tref fm) {
	return names_of<node>(fm);
}

// A run prints the values of its constants in their order in the text
// before construction and normalization, including the texts a history
// reference came from.
template <NodeType node>
inline trefs& constant_choice_texts() {
	static thread_local trefs texts;
	return texts;
}

template <NodeType node>
struct constant_choice_text_scope {
	trefs outer = constant_choice_texts<node>();
	second_order::chosen_hemis operators;
	const scoped_value<second_order::chosen_hemis*> capture{
		second_order::choosing_operators<node>, &operators };
	// The text as the user wrote it wins: an outer scope (the caller that
	// has the specification before it is folded) is kept, and an inner
	// one only fills in when there is none.
	explicit constant_choice_text_scope(trefs texts, bool as_written = false) {
		std::erase(texts, nullptr);
		if (!texts.empty()
			&& (as_written || constant_choice_texts<node>().empty()))
			constant_choice_texts<node>() = std::move(texts);
	}
	explicit constant_choice_text_scope(tref text, bool as_written = false)
		: constant_choice_text_scope(text ? trefs{ text } : trefs{},
			as_written) {}
	constant_choice_text_scope(const constant_choice_text_scope&) = delete;
	constant_choice_text_scope& operator=(
		const constant_choice_text_scope&) = delete;
	~constant_choice_text_scope() {
		constant_choice_texts<node>() = std::move(outer);
	}
};

// A trial fixes just c. Keep the condition as well as the value, so
// the next choice starts from exactly the question that succeeded.
template <NodeType node, typename Sat>
struct value_choice {
	using tau = tree<node>;
	struct selection { tref value, rest; };
	tref fm, c;
	const Sat& sat;
	report& why;
	const size_t type = tau::get(c).get_ba_type();
	selection picked{ nullptr, fm };

	// Only false means try the next value. An open question stops the search.
	std::optional<bool> accepts(tref x, tref at = nullptr) {
		if (!x) return false;
		if (x == picked.value) return true;
		if (!at) at = rewriter::replace<node>(fm, c, x);
		const auto ok = sat(at);
		if (ok == true) picked = { x, at };
		return ok;
	}

	// Zero has already failed. A bound that did not reduce gives no trial.
	std::optional<bool> try_nonzero(tref x) {
		if (!x || tau::get(x).equals_0()) return false;
		return accepts(x);
	}

	static tref as_bf(tref n) {
		return tau::get(n).is(tau::bf) ? n : tau::get(tau::bf, n);
	}

	result<solution<node>> model_of(const solver_options& options) const {
		// The scalar solver alone cannot reconstruct an applied element
		// from its projections. Use the same reconstruction as solve.
		if (second_order::has_application<node>(fm))
			return api<node>::solve(fm, options.mode, options.asked_points);
		// solve goes through the paths of fm one by one. A condition that
		// leaves out n regions, as the search for the move of an update makes
		// it, has a path for each choice of a comparison to miss in each of
		// them. The solver of the numbers reads such a condition as a whole.
		// A conjunction of comparisons is one path, often solved without it.
		if constexpr (pack_has_arithmetic_theory_v<node>) {
			if (pack_type_has_arithmetic_theory<node>(type)
				&& !std::ranges::all_of(get_cnf_wff_clauses<node>(fm), is_atomic_fm<node>)
				&& !tau::get(fm).find_top(is_logical_or_functional_quant<node>)
				&& pack_can_solve<node>(fm))
			{
				result<solution<node>> r;
				TAU_TRY(auto whole, (pack_solve<node, solution<node>>(type, fm)));
				if (whole) return r.with_value(std::move(*whole));
				return r.with_error(code::solver_error,
					"the solver found no model of the condition");
			}
		}
		return solve<node>(fm, options);
	}

	// A model of a satisfiable condition can omit c only if zero
	// would have worked too.
	tref solved(const solver_options& options, const std::string& what,
		report& failure) const
	{
		auto model = model_of(options);
		if (!model.has_value()) {
			failure = std::move(model).report();
			return nullptr;
		}
		for (const auto& [k, v] : model.value())
			if (tau::subtree_equals(as_bf(k), c)) return as_bf(v);
		failure.error(code::internal_error, "the solver's model of the "
			"condition has no value of " + what);
		return nullptr;
	}

	// Does a solution remain outside the upper cone of x, or for
	// numbers, different from x?
	std::optional<bool> has_other(tref x, bool number = false) const {
		return sat(tau::build_wff_and(fm, number ? tau::build_bf_neq(c, x)
			: tau::build_wff_neg(build_bf_lteq<node>(x, c))));
	}

	// Zero has already failed. Count up first and then down. For integers a
	// single solver question in each direction suffices before searching by
	// bits. Floats try all the small whole numbers before comparing magnitudes;
	// of two equally near 0 the positive one is taken.
	std::optional<bool> nearest_number(size_t width) {
		const auto n = static_cast<unsigned short>(width);
		const bool is_signed = has_signed_reading<node>(type);
		const bool is_float = is_signed
			&& pack_type_of_reading<node>(type, true, n) != type;
		const size_t plain = pack_type_of_reading<node>(type, false, n).value_or(type);
		const tref bits = is_float ? tau::get(tau::bf, tau::get(
				node(tau::bf_cast, cast_bits, 1, plain), c))
			: is_signed ? build_bf_cast<node>(c, plain) : c;
		const modular_word one(width, 1), sign = one.shl(width - 1);
		auto number = [](size_t of, const modular_word& k) {
			return pack_modular_constant<node>(of, k.to_bits()); };
		// The last k bit patterns are -k through -1. Float magnitudes
		// increase on both sides of the sign bit, with NaNs last.
		auto reaches = [&](const modular_word& k, bool down) {
			tref range = down && !is_float
				? build_bf_gteq<node>(bits, number(plain, -k))
				: build_bf_lteq<node>(bits, number(plain, k));
			if (is_float) range = tau::build_wff_or(range, tau::build_wff_and(
				build_bf_gteq<node>(bits, number(plain, sign)),
				build_bf_lteq<node>(bits, number(plain, sign + k))));
			return sat(tau::build_wff_and(fm, range));
		};
		const size_t magnitude = is_signed ? width - 1 : width;
		for (bool down : { false, true }) {
			if (down && !is_signed) break;
			size_t k = 1;
			for (; k <= 16; ++k) {
				tref trial;
				if (is_float) {
					auto x = tau::get_ba_constant((down ? "-" : "")
						+ std::to_string(k) + ".0", get_ba_type_tree<node>(type));
					if (!x.has_value() || !x.value()) break;
					trial = as_bf(x.value());
				} else {
					if (static_cast<size_t>(std::bit_width(down ? k - 1 : k))
						> magnitude) break;
					const modular_word m(width, k);
					trial = number(type, down ? -m : m);
				}
				if (!trial) break;
				const tref left = rewriter::replace<node>(fm, c, trial);
				// refused at sight, as where another output holds the
				// number already: it costs no question
				if (tau::get(left).equals_F()) continue;
				if (auto ok = accepts(trial, left); ok != false) return ok;
				if (!is_float) { ++k; break; }
			}
			if (is_float && !down) continue;
			// First find the shortest possible length, then clear each
			// lower bit that still leaves a solution. Length zero tests -0.0.
			const size_t longest = down && !is_float ? width : magnitude;
			const size_t first = is_float ? 0 : static_cast<size_t>(std::bit_width(k));
			for (size_t len = first; len <= longest; ++len) {
				auto m = one.shl(len) - one;
				const auto any = reaches(m, down);
				if (!any) return std::nullopt;
				if (!*any) continue;
				for (size_t i = len; i > 1; --i) {
					auto smaller = m - one.shl(i - 2);
					const auto ok = reaches(smaller, down);
					if (!ok) return std::nullopt;
					if (*ok) m = std::move(smaller);
				}
				if (!is_float) return accepts(number(type, down ? -m : m));
				if (auto ok = accepts(number(type, m)); ok != false) return ok;
				return accepts(number(type, sign + m));
			}
		}
		return std::nullopt;
	}

	tref candidate(result<tref> x) {
		if (x.has_value()) return x.value();
		why.append(std::move(x).report());
		return nullptr;
	}
	tref reduce(tref x) { return candidate(bf_reduce_canonical<node>()(x)); }
	tref minus(tref a, tref b) {
		return reduce(tau::build_bf_and(a, tau::build_bf_neg(b))); }

	bool boolean_in(tref n) const {
		if (tau::subtree_equals(n, c) || !contains<node>(n, c)) return true;
		const auto& t = tau::get(n);
		return (t.child_is(tau::bf_and) || t.child_is(tau::bf_or)
				|| t.child_is(tau::bf_xor) || t.child_is(tau::bf_neg)
				|| t.child_is(tau::bf_parenthesis))
			&& std::ranges::all_of(t[0].get_children(), [&](tref x) {
				return boolean_in(x); });
	}

	// In each alternative, s(c) = 0 requires s(0) inside c and s(1)
	// outside. Only ground cofactors give bounds. In an atomless algebra
	// with no other unknown in these literals, any least solution must
	// be one of the lower bounds.
	cofactor_pairs intervals(tref f, bool& alone) {
		const auto& t = tau::get(f);
		const tref zero = tau::_0(type);
		if (!contains<node>(f, c)) return { { zero, zero } };
		auto join = [&](tref x, tref y) {
			tref z = reduce(tau::build_bf_or(x, y));
			return z ? z : x;
		};
		const bool any = t.child_is(tau::wff_or);
		if (any || t.child_is(tau::wff_and)) {
			cofactor_pairs out;
			auto add = [&](const std::pair<tref, tref>& x) {
				if (std::ranges::none_of(out, [&](const auto& y) {
					poll_limits();
					return subtree_pair_equal<node, tref>{}(x, y); }))
						out.push_back(x);
			};
			// A disjunction appends alternatives. A conjunction needs
			// every combination, in the order of the alternatives.
			for (tref part : get_leaves<node>(f, any ? tau::wff_or : tau::wff_and)) {
				if (!any && !contains<node>(part, c)) continue;
				cofactor_pairs prev;
				if (!any) prev.swap(out);
				for (const auto& b : intervals(part, alone)) {
					if (prev.empty()) add(b);
					else for (const auto& a : prev)
						add({ join(a.first, b.first), join(a.second, b.second) });
				}
			}
			return out;
		}
		auto unknown = [](tref n) {
			return is<node, tau::variable>(n) || is_uconst<node>(n); };
		const bool eq = t.child_is(tau::bf_eq);
		alone = alone && (eq || t.child_is(tau::bf_neq))
			&& boolean_in(t[0].first()) && boolean_in(t[0].second())
			&& std::ranges::all_of(t.select_top(unknown),
				[&](tref n) { return contains<node>(c, n); });
		std::pair<tref, tref> found{ zero, zero };
		if (eq) for (tref side : t[0][1].equals_0()
			? get_leaves<node>(t[0].first(), tau::bf_or)
			: trefs{ tau::build_bf_xor(t[0].first(), t[0].second()) })
		{
			if (!contains<node>(side, c) || !boolean_in(side)) continue;
			auto include = [&](tref& x, tref bit) {
				const tref at = reduce(rewriter::replace<node>(side, c, bit));
				if (at && !tau::get(at).find_top(unknown)) x = join(x, at);
			};
			include(found.first, zero);
			include(found.second, tau::_1(type));
		}
		return { found };
	}

	// The lower bound below all the others that are met, taken only where
	// no solution lies outside its upper cone: else it is not the least.
	std::optional<bool> least(const cofactor_pairs& sides) {
		std::vector<selection> met;
		for (const auto& [low, _] : sides) {
			const auto ok = try_nonzero(low);
			if (!ok) return std::nullopt;
			if (*ok) met.push_back(picked);
		}
		for (auto x : met) {
			if (!std::ranges::all_of(met, [&](selection y) {
				tref out = minus(x.value, y.value);
				return out && tau::get(out).equals_0(); })) continue;
			if (sides.size() > 1) {
				const auto more = has_other(x.value);
				if (!more) return std::nullopt;
				if (*more) return false;
			}
			picked = x;
			return true;
		}
		return false;
	}

	// In each interval try its top, then remove a part of the free
	// region or add that part to the bottom. For tau, named parts come
	// first because a fresh split introduces a stream.
	std::optional<bool> split(const cofactor_pairs& sides) {
		subtree_set<node> named;
		if (is_tau_type<node>(type))
			for (tref n : tau::get(fm).select_all([&](tref n) {
				const auto& t = tau::get(n);
				return t.is(tau::bf) && t.child_is(tau::ba_constant)
					&& t.get_ba_type() == type; })) named.insert(n);
		for (const auto& [low, out] : sides) {
			const tref up = reduce(tau::build_bf_neg(out));
			if (auto ok = try_nonzero(up); ok != false) return ok;
			const tref free = up ? minus(up, low) : nullptr;
			if (!free || tau::get(free).equals_0()) continue;
			auto part = [&](tref x) -> std::optional<bool> {
				if (!x) return false;
				if (auto ok = try_nonzero(minus(up, x)); ok != false) return ok;
				return try_nonzero(reduce(tau::build_bf_or(low, x)));
			};
			for (tref n : named)
				if (auto ok = part(reduce(tau::build_bf_and(free, n))); ok != false)
					return ok;
			const tref fresh = tau::get(free).equals_1()
				? node::ba::splitter_one(get_ba_type_tree<node>(tau::get(free).get_ba_type()))
				: candidate(atomless_bad_splitter<node>(free));
			if (auto ok = part(fresh); ok != false) return ok;
		}
		return false;
	}

	std::string shown_name() const {
		if (has_hidden_choice_constant<node>(c))
			return "(a value Tau chooses to decide a value of type tau, not shown)";
		const tref u = tau::get(c).find_top(is_uconst<node>);
		return u ? tau::get(u).get_string() : TAU_TO_STR(c);
	}

	result<selection> choose(const std::string& what, const solver_options& options) {
		result<selection> r;
		auto finish = [&](std::optional<bool> ok) {
			if (ok == true) return r.with_value(picked);
			if (!ok) {
				r.append(std::move(why));
				return r.with_error(code::solver_error, "UNKNOWN: whether a value of "
					+ what + " meets the condition it is chosen from could not be decided",
					{{label::value, shown_name()}});
			}
			return r.with_error(code::internal_error,
				"the value chosen for " + what + " does not meet the condition it "
				"is chosen from, which some value meets", {{label::value, shown_name()}});
		};
		const tref zero = typed_default_constant<node>(type);
		if (!contains<node>(fm, c)) return r.with_value(selection{ zero, fm });
		if (auto ok = accepts(zero); ok != false) return finish(ok);

		// The points are listed simplest first. A point that no constant of
		// the condition names does as well as any other such point, so only
		// the least of them is listed. Type inference leaves no endpoint
		// named, so a list that cannot be made is an internal error.
		const bool dense = pack_type_is_dense_order<node>(type);
		if (dense || pack_type_is_equality_only<node>(type)) {
			auto points = dense ? pack_dense_order_candidates<node>(type, fm)
				: std::optional{ equality_points<node>(type, { fm }) };
			if (!points) return r.with_error(code::internal_error,
				"the points that " + what + " of a dense order can take "
				"were not listed", {{label::value, shown_name()}});
			if (!dense) std::ranges::stable_sort(*points, [](tref a, tref b) {
				return atomless_value_order<node>(tau::get(a)[0].get_ba_constant(),
					tau::get(b)[0].get_ba_constant()) < 0; });
			for (tref p : *points) if (!tau::subtree_equals(p, zero))
				if (auto ok = accepts(p); ok != false) return finish(ok);
			return finish(false);
		}

		const size_t width = pack_type_has_arith_ops<node>(type)
			? pack_modular_width<node>(type) : 0;
		bool alone = pack_type_is_atomless<node>(type);
		cofactor_pairs sides;
		if (!width) {
			sides = intervals(fm, alone);
			if (auto ok = least(sides); ok != false) return finish(ok);
		}
		// A solver value can save the search when forced or least.
		// An inconclusive shortcut leaves the ordered trials available.
		report failure;
		const tref v = alone ? nullptr : solved(options, what, failure);
		if (v && has_other(v, width != 0) == false) return finish(accepts(v));
		if (width) return finish(nearest_number(width));
		if (auto ok = split(sides); ok != false) return finish(ok);
		const tref fallback = alone ? solved(options, what, failure) : v;
		if (auto ok = try_nonzero(fallback); ok != false) return finish(ok);

		// The condition has a solution. Failure to produce it refutes nothing.
		demote_errors_with_code(failure, code::unsat);
		const code failed = last_error_code(failure).value_or(code::solver_error);
		r.append(std::move(failure));
		return r.with_error(failed, "Tau's solver gives no value of " + what
			+ " for the condition it is chosen from, which some value meets",
			{{label::value, shown_name()}});
	}
};

// Choose constants or outputs in order. Only a refutation of the initial
// condition means unsat. Each choice after that has a solution. The order
// of the values of each type is the one README gives under Execution. Only
// the condition decides a value, never a form a session printed or an order
// of nodes (docs/design/same_answer.md). Where Tau cannot decide whether a
// value meets the condition, the choice is refused, never another value given.
template <NodeType node>
result<solution<node>> values_nearest_to_0(tref cond, const trefs& order,
	const std::string& what)
{
	using tau = tree<node>;
	result<solution<node>> r;
	const solver_options options = {
		.splitter_one = node::ba::splitter_one(tau_type<node>()),
		.mode = solver_mode::general
	};
	// Close any quantifier the normalizer leaves standing as the data
	// game does. Its report explains a refusal, or a rejected attempt
	// when the closed decision succeeds.
	report why;
	bool closed_asked = false;
	auto sat = [&](tref fm) -> std::optional<bool> {
		auto s = is_non_temp_nso_satisfiable<node>(fm);
		if (s.has_value()) return s.value();
		closed_asked = true;
		why.append(std::move(s).report());
		tref closed = close_over_constants<node>(fm, true);
		if (closed) for (tref v : trefs(get_free_vars<node>(closed)))
			closed = tau::build_wff_ex(v, closed);
		return decide_closed_formula<node>(closed, why);
	};

	solution<node> model;
	tref cur = cond ? cond : tau::_T();
	const auto some = tau::get(cur).equals_T() ? std::optional{true} : sat(cur);
	if (!some) {
		r.append(std::move(why));
		return r.with_error(code::solver_error,
			"UNKNOWN: whether some value of " + what + " meets the "
			"condition it is chosen from could not be decided");
	}
	if (*some) for (tref c : order) {
		poll_limits();
		value_choice<node, decltype(sat)> choice{ cur, c, sat, why };
		TAU_TRY(const auto picked, choice.choose(what, options));
		model.emplace(c, picked.value);
		cur = picked.rest;
	}
	if (closed_asked) append_rejected_candidate(r, "the normalizer, which leaves a "
		"quantifier of the condition standing", hidden_free_text<node>(cond),
		std::move(why));
	if (!*some) return r.with_error(code::unsat,
		"no value of " + what + " meets the condition it is chosen from");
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
		for (tref c : cs) if (!subtree_vec_contains<node>(order, c))
			order.push_back(c);
	// What an update keeps hidden chooses among the programs that the values of the
	// user's constants leave: a side of a union first, then the predicted inputs.
	std::ranges::stable_sort(order, {}, [](tref c) {
		const std::string& name = get_var_name<node>(c);
		const bool hidden = has_hidden_choice_constant<node>(c);
		return std::tuple{ hidden, is_hidden_prediction_constant_name(name),
			hidden ? std::string{} : name }; });
	TAU_TRY(auto model, values_nearest_to_0<node>(cond, order,
		"an uninterpreted constant"));
	std::vector<std::pair<htref, htref>> chosen;
	for (tref c : order)
		chosen.emplace_back(tau::geth(c), tau::geth(model.at(c)));
	return r.with_value(std::move(chosen));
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
			// possible step is the first change. An empty
			// interval fails the membership test below. The selected
			// step need not occur literally, as in 4 < t < 6.
			if (!ctn_holds_at<node>(p.first(), 0)) {
				const auto at = constraint_changes<node>(p.first());
				if (at.empty()) return fm;
				k = std::max(k, at[0]);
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

// The direct fixpoint route plays the original formula, whose normal form
// can need more events than the route can represent.
template <NodeType node>
result<tref> run_program<node>::normalize(tref applied, bool from_its_start) {
	if (from_its_start && (tree<node>::get(applied).is(tree<node>::bf)
		|| fixpoint_route_plays<node>(applied)))
			return result<tref>{}.with_value(applied);
	return normalizer_keeping_parts<node>(applied);
}

template <NodeType node>
static std::string operator_quote_refusal(tref fm, const second_order::chosen_hemis& maps);

template <NodeType node>
result<interpreter<node>> run_program<node>::open(
	const io_context<node>& ctx, tref written) const
{
	result<interpreter<node>> r;
	if (auto why = operator_quote_refusal<node>(formula->get(), operators); !why.empty())
		return r.with_error(code::unsupported_operation, why);
	TAU_TRY(auto run, interpreter<node>::play(formula->get(), ctx));
	TAU_TRY([[maybe_unused]] bool kept, run.keep_written_outputs(written));
	run.keep_written_rules(rules->get());
	run.operators_ = operators;
	return r.with_value(std::move(run));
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
	const constant_choice_text_scope<node> choice_text(spec);
	TAU_TRY(auto program, run_program<node>::from_formula(spec, given));
	TAU_TRY(r, program.open(given, spec));
	return r;
}

inline constexpr std::string_view unrealizable_run = "Tau specification is not "
	"executable: it is unrealizable, no choice of output values keeps it for all inputs";

// Whether a rule for a quantifier around a temporal operator decides @p spec, which
// the game gave up with the report @p why. Such a rule gives an answer and no player
// (README "Known LTL limitations"), and the error of @p r is then that answer in place
// of the refusal.
template <NodeType node>
static bool answered_by_a_rule(result<interpreter<node>>& r, tref spec, report& why) {
	if (!keeps_quantifier_over_time<node>(spec)) return false;
	const ltl_witness_suppressed_scope quiet(true);
	const auto verdict = decide_realizability<node>(
		inputs_before_start_as_outputs<node>(spec), 0, false);
	if (!verdict.has_value()) return false;
	const code failed = last_error_code(why).value_or(code::solver_error);
	append_rejected_candidate(r, "the game has no player for a quantifier around a "
		"temporal operator", TAU_TO_STR(spec), std::move(why));
	hide_rejected_candidates(r.report(), [](const std::string& m) {
		LOG_DEBUG << "Not why the run has no program: " << m; });
	if (!verdict.value()) {
		r.error(code::unsat, unrealizable_run);
		return true;
	}
	demote_errors_with_code(r.report(), code::unsat);
	r.error(failed, "Tau specification is not executable: it is realizable, and the "
		"rule that says so for a quantifier around a temporal operator gives no "
		"program to play");
	return true;
}

template <NodeType node>
result<interpreter<node>> interpreter<node>::play(tref spec,
	const io_context<node>& given)
{
	result<interpreter<node>> r;
	// every stream the specification or a constant in it names has a type
	// from the start of the run
	io_context<node> ctx = given;
	take_stream_types<node>(ctx, { spec });
	// Print the chosen values in the order of the specification as written.
	constant_choice_text_scope<node> choice_text(spec);
	auto constant_order = constants_in_text_order<node>(constant_choice_texts<node>(),
		tau::get(spec).is(tau::bf));
	spec = fixed_copy_event<node>(spec);
	LOG_TRACE << "make_interpreter/spec: " << LOG_FM(spec);
	// A compiled term with hidden streams needs the LTL game.
	bool witness_ltl_route = false;
	// in the session until the run is built
	std::optional<run_session_scope<node>> session;
	// the run's term as written, which `this` and a printed specification
	// show in place of its compiled clauses (written_form)
	htref written_term;
	// A term of type tau is a program-set expression (program_set.h): the
	// run plays its compiled specification, whose hidden prediction and
	// selector outputs are registered as internal outputs and never
	// printed (is_excluded_output).
	if (tau::get(spec).is(tau::bf)) {
		written_term = tau::geth(spec);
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
			register_compiled_streams<node>(ctx, compiled);
			session.emplace(ctx);
		}
		spec = resolve_io_vars<node>(ctx, compiled.formula);
	}
	// the hidden 0/1 streams of the run, in the carrier the spec's types
	// name; kept on the interpreter for the steps
	bool_carrier_scope<node> carrier(spec);
	// The values the run chose for the uninterpreted constants of a
	// specification the game plays (choose below), kept on the run.
	std::vector<std::pair<htref, htref>> game_constants;
	// The specification with its constants, before their values are put
	// in: a value can drop a stream from a formula (G(o1[t] & <:c> = 0) at
	// <:c> := 0 is T), and the run still writes and reads that stream.
	tref spec_with_constants = nullptr;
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
	if (!witness_ltl_route) {
		TAU_TRY(const auto binders, temporal_binders<node>::prepare(spec, true));
		const size_t parts = undecided_parts(binders);
		for (size_t moves = 0; moves < 2; ++moves) {
			const tref played = with_undecided_parts_as<node>(
				binders.fm, parts, false, moves);
			if (!played) continue;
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
				const undecided_parts_scope fewer(parts);
				return play(played, given);
			}();
			if (i.has_value()) {
				LOG_DEBUG << "The run plays the specification with its "
					"undecided parts false: " << LOG_FM(played);
				auto kept = i.value().keep_written_outputs(spec);
				i.value().written_spec_ = tau::geth(spec);
				if (kept.has_value()) return i;
			}
		}
	}
	// An uninterpreted constant is one value for the whole run, chosen
	// once, before the first input, as `realizable` decides it (README
	// "Variables and uninterpreted constants"). The run chooses the
	// values from those the game is won for (ltl_constant_witness)
	// and then plays the specification with the values in it: no
	// step chooses a constant again, and nothing of the constant is
	// left for a step to read. The constants of a tau value belong to
	// its own specification.
	if (tau::get(spec).find_top(is_uconst<node>)) {
		auto cond_r = ltl_constant_witness<node>(spec);
		tref cond = cond_r.has_value() ? cond_r.value() : nullptr;
		if (!cond && answered_by_a_rule<node>(r, spec, cond_r.report()))
			return r;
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
				"computed (the data game over formulas does not decide "
				"the specification), so it cannot be executed");
		}
		append_as_warnings(r, std::move(cond_r).report());
		// every constant of the specification gets a value; one the
		// condition leaves free gets its type's default
		TAU_TRY(game_constants, choose_constant_values<node>(cond,
			constants_of<node>(spec)));
	}
	if (!game_constants.empty()) {
		spec_with_constants = spec;
		spec = read_chosen_constants<node>(spec, game_constants);
		LOG_DEBUG << "The specification the run plays, with the "
			"values of its constants: " << LOG_FM(spec);
	}
	// choose_constant_values gives every constant of the
	// specification a value
	if (tau::get(spec).find_top(is_uconst<node>))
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
		const scoped_value synthesis(ltl_propositional_synthesis, false);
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
		shared_optional<ltl_aba_solution<node>> view) -> decltype(r)
	{
		interpreter i{ ctx };
		i.bool_carrier_ = get_ba_type_id<node>(bool_carrier_type<node>());
		if (spec_with_constants && std::ranges::any_of(game_constants,
			[](const auto& x) { return !has_hidden_choice_constant<node>(
				x.first->get()); }))
			i.quoted_spec_ = tau::geth(spec_with_constants);
		i.constants_ = std::move(game_constants);
		i.constant_order_ = std::move(constant_order);
		if (written_term) i.written_terms_["w_ps"].value = std::move(written_term);
		// the Mealy view, when the strategy plays one
		i.cached_solution = std::move(view);
		i.provider_ = std::move(provider);
		i.compute_lookback_and_initial();
		subtree_map<node, size_t> output_streams, input_streams;
		for (tref fm : { spec, spec_with_constants }) {
			if (!fm) continue;
			if (!r.merge_take(i.collect_streams(fm, output_streams, false))
				|| !r.merge_take(i.collect_streams(fm, input_streams, true)))
					return std::move(r);
		}
		// A missing input must leave every output file untouched.
		if (!r.merge_take(i.rebuild_inputs(input_streams))
			|| !r.merge_take(i.rebuild_outputs(output_streams)))
				return std::move(r);
		// the values, printed once the run is accepted
		print_chosen_constants<node>(i.constants_, i.constant_order_);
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
				std::move(providers)), {});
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
		shared_optional<ltl_aba_solution<node>> view(data_strategy->view);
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
		|| realizability_has_game_operators<node>(spec);
	if (gave_up && answered_by_a_rule<node>(r, spec, full.report())) return r;
	// a formula for the steps says that a strategy exists, though the game on it
	// gives no player
	const bool exists = !gave_up && full.value().first;
	r.append(std::move(full).report());
	const std::string_view no_strategy = "Tau specification is not executable: "
		"no strategy was synthesised (see `realizable`)";
	if (unrealizable) return r.with_assert_check_error(code::unsat,
		gave_up ? no_strategy : goal ? unrealizable_run
			: "Tau specification is unsat");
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
interpreter<node>::create_spec_partition(tref spec, auto& output_partition, tref* tie) {
	// The first clause keeps the statement's position. Its remaining
	// clauses follow the original statements in the order they were read.
	trefs clauses = get_cnf_wff_clauses<node>(spec);
	for (size_t i = 0; i < clauses.size(); ++i) {
		if (!tau::get(clauses[i]).child_is(tau::wff_always)) continue;
		const auto body = pwr_guarded_clauses<node>(tau::trim2(clauses[i]));
		DBG(assert(!body.empty()));
		clauses[i] = tau::build_wff_always(body.front());
		for (size_t j = 1; j < body.size(); ++j)
			clauses.push_back(tau::build_wff_always(body[j]));
	}
	// A later clause can join two earlier groups. Finish all merges
	// before folding the clauses into their first occurrence.
	std::vector<std::pair<htref, htref>> partition;
	for (tref c : clauses) {
		tref rep = tie ? *tie : nullptr;
		for (tref name : outputs_and_constants_of<node>(c))
			rep = rep ? output_partition.merge(rep, name) : name;
		if (tie) *tie = rep;
		else partition.emplace_back(tau::geth(c), rep ? tau::geth(rep) : htref{});
	}
	for (size_t i = 0; i < partition.size(); ++i) {
		auto& [part, rep] = partition[i];
		if (!rep) continue; // Each statement without a name stands alone.
		for (size_t j = i + 1; j < partition.size();) {
			const auto& [other, name] = partition[j];
			if (name && output_partition.connected(rep->get(), name->get())) {
				part = tau::geth(tau::build_wff_and(part->get(), other->get()));
				erase_at(partition, j);
			} else ++j;
		}
		part = tau::geth(unsqueeze_always(part->get()));
	}
	return partition;
}

// The normal form of @p value, a value of a step. Whether a set has a program is asked where
// it is compared or taken, not where it is written (normalize_tau). One without a normal form
// stays as it is written, with its definitions put in. So does one with a divisor that can
// be 0, for a normal form keeps no mark of it, and an update is asked for it (plan_update).
template <NodeType node>
result<tref> normalized_step_value(tref value) {
	using tau = tree<node>;
	const auto& c = tau::get(tau::trim(value));
	if (!c.is_ba_constant() || !is_tau_type<node>(c.get_ba_type()))
		return normalize_ba<node>(value);
	if (!has_division_in_constant<node>(value)) {
		auto normal = normalize_ba<node>(value);
		if (normal.has_value()) return normal;
		LOG_DEBUG << "A value without a normal form: " << LOG_FM(value);
	}
	return with_spec<result<tref>>(c, [&]<class BA>(const BA& x) -> result<tref> {
		result<tref> r;
		if (x.is_term_form()) return r.with_value(value);
		TAU_TRY(tref main, apply_defs_to_constant<node>(x.nso_rr));
		return r.with_value(build_bf_ba_constant<node>(
			typename node::constant(std::in_place_type<BA>, BA(tau::geth(main)),
				x.written_relative), c.get_ba_type()));
	});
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
			TAU_TRY(tref cbf, normalized_step_value<node>(lc ? lbf : rbf));
			if (!consts.emplace(vbf, cbf).second) continue;
			propagated.emplace(vbf, cbf);
			// The definition holds by itself. Substituted into, it would
			// compare the constant with its own folded form, which can be
			// a long question between two spellings of one set.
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

// A step reads point preferences once for all providers. A resolved
// type with no value means the step dropped the preference.
struct run_preference {
	output_preference entry;
	size_t type = 0;
	tref point = nullptr, value = nullptr;
};

inline std::vector<run_preference> run_preferences() {
	std::vector<run_preference> out;
	if (output_prefer_param.empty()) return out;
	if (auto prefs = parse_output_preferences(output_prefer_param)) {
		out.reserve(prefs->size());
		for (auto& p : *prefs) out.push_back({ std::move(p) });
	}
	return out;
}

template <NodeType node>
inline thread_local const std::vector<run_preference>* step_preferences = nullptr;

template <NodeType node>
static result<tref> preference_value(const output_preference& p, size_t tid) {
	result<tref> r;
	auto cnst = r.merge_take(ba_constants<node>::get_input(p.value,
		get_ba_type_tree<node>(tid)));
	if (!cnst) {
		auto type_name = r.merge_take(get_ba_type_name<node>(tid));
		return r.with_error(code::parse_error,
			"failed to parse the output-prefer value for the stream",
			{{label::value, truncate_for_message(p.value)},
			 {label::name, p.stream},
			 {label::type_name, type_name.value_or(std::string("INVALID"))}});
	}
	tref value = build_bf_ba_constant<node>(cnst->first, tid);
	if (!value) return not_a_value_of_type<node>(r, tid);
	return r.with_value(value);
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
	const auto* prefs = step_preferences<node>;
	if (output_prefer_param.empty() && (!prefs || prefs->empty()))
		return r.with_value(std::move(wishes));
	std::vector<run_preference> local;
	if (!prefs) {
		local = run_preferences();
		prefs = &local;
	}
	for (const auto& pref : *prefs)
		for (const auto& [name, tid] : outs) {
			const auto& p = pref.entry;
			if (name != p.stream) continue;
			tref value = nullptr;
			if (pref.type && pref.type == tid) value = pref.value;
			else if (p.value == "prev") {
				auto it = memory.find(build_out_var_at_n<node>(p.stream,
					step - 1, tid));
				if (it != memory.end()) value = it->second;
			} else {
				TAU_TRY(value, preference_value<node>(p, tid));
				// A rule can be considered outside a step, or name an
				// output the run does not have. Only resolved points apply.
				if (tref point = named_point_of<node>(value)) {
					auto it = std::ranges::find(*prefs, point,
						&run_preference::point);
					if (it == prefs->end()) continue;
					value = it->value;
				}
			}
			if (value) wishes.emplace_back(name, value);
		}
	return r.with_value(std::move(wishes));
}

// The wishes as equalities, in option order, of the outputs free in fm at this
// step. Memory keys the same streams offset steps later. This is the entry
// instantiated by the pack.
template <NodeType node>
result<trefs> output_preference_atoms(tref fm, int_t step,
	const assignment<node>& memory, int_t offset)
{
	using tau = tree<node>;
	result<trefs> r;
	if (output_prefer_param.empty() && (!step_preferences<node>
		|| step_preferences<node>->empty())) return r.with_value(trefs{});
	std::vector<std::pair<std::string, size_t>> outs;
	for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>)) {
		if (tau::get(v).is_input_variable()
			|| !is_io_initial<node>(v) || get_io_time_point<node>(v) != step) continue;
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
	// value names no variable
	tref var = tau::build_bf_variable("x", tid);
	auto solved = solve<node>(tau::build_bf_eq(var, value), solver_options{
		.splitter_one = node::ba::splitter_one(get_ba_type_tree<node>(tid)),
		.mode = solver_mode::general });
	if (solved.has_value())
		for (const auto& [v, c] : solved.value())
			if (tau::subtree_equals(v, var) && is_step_value<node>(c))
				value = c;
	append_as_warnings(r, std::move(solved).report());
	return r.with_value(value);
}

// Choose step @p t outputs satisfying @p fm, or return nullopt if none.
// Keep values fixed by equations. For u seek a maximal update on an
// individual alternative (solution_with_max_update). An ordinary solution
// is the fallback. Without a rule asking for u, the default is F.
// Choose strategy values before step 0 one step at a time.
template <NodeType node>
result<std::optional<subtree_map<node, tref>>> nearest_step_outputs(tref fm, int_t t) {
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
	if (contains<node>(fm, u)) {
		auto greatest = solution_with_max_update<node>(fm,
			std::max<int_t>(t, 0));
		if (!greatest.has_value() && report_refutes(greatest.report()))
			return none(std::move(greatest).report());
		TAU_TRY(auto found, std::move(greatest));
		if (auto it = found.find(u); it != found.end()) {
			out.emplace(u, it->second);
			fm = rewriter::replace<node>(fm, u, it->second);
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
/// (game_players::prior_values).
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
	// The absolute step the strategy's step 0 is: a revision re-solves
	// the game from the step it is made at.
	int_t offset = 0;
	// The step from which `spec` is read, its past operators too: `offset`, or that of a
	// later update which left this player alone, when what they remember is in the text.
	int_t read_from = 0;

	// Plays `s`, solved for `fm` from the absolute step `start`.
	explicit data_game_step_provider(
		std::shared_ptr<data_game_strategy<node>> s, tref fm = nullptr,
		int_t start = 0)
		: strategy(std::move(s)), at(opening()),
		  spec(fm ? tree<node>::geth(fm) : nullptr), offset(start), read_from(start) {}

	// The start of a play. It chooses among the moves: the Mealy view of a
	// strategy, which has one for each case, is there to be shown and written out.
	typename data_game_strategy<node>::place opening() const {
		return strategy->opening(); }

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
			auto it = memory.find(stream_at_step<node>(
				name, tid, input, time + offset));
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
			auto var = [&](int_t at) { return stream_at_step<node>(
				x.name, x.tid, x.input, at); };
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
		TAU_TRY(auto out, strategy->step(at, values_of(memory), t, chosen, wishes));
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
		return last_fixed_step<node>(spec->get());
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
		return spec && (read_from || unsolved_after_reset);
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
			const scoped_value revision(ltl_revision_planned, true);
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
		offset = read_from = 0;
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

// Read the players in the order of the run. Even a group with one
// player keeps its own rules for selecting and replacing parts.
template <NodeType node>
struct game_players {
	using game = data_game_step_provider<node>;
	using player_ptr = std::shared_ptr<game>;
	player_ptr one;
	std::shared_ptr<composite_step_provider<node>> group;

	explicit game_players(const std::shared_ptr<step_provider<node>>& p)
		: one(std::dynamic_pointer_cast<game>(p)) {
		if (!one) group = std::dynamic_pointer_cast<composite_step_provider<node>>(p);
	}
	std::span<const player_ptr> parts() const {
		if (one) return { &one, 1 };
		if (group) return group->parts;
		return {};
	}

	// The first player of the right type can supply values from before
	// its own start. Further back, the new game can still read the run.
	auto prior_values(const data_game_strategy<node>& next, const interpreter<node>& run,
		int_t oldest, const unread_step& unread) const
		-> std::optional<std::vector<std::vector<tref>>>
	{
		std::vector<std::vector<tref>> prior(next.streams.size());
		for (size_t s = 0; s < next.streams.size(); ++s) {
			const auto& x = next.streams[s];
			const game* player = nullptr;
			size_t player_index = 0;
			bool known = false;
			for (const auto& part : parts()) {
				auto i = part->strategy->index.find(x.name);
				if (i == part->strategy->index.end()) continue;
				known = true;
				if (part->strategy->streams[i->second].tid != x.tid) continue;
				player = part.get();
				player_index = i->second;
				break;
			}
			for (size_t k = 1; k <= next.depth; ++k) {
				const int_t at = run.time_point - (int_t)k;
				tref v = player && at < player->offset
					? player->strategy->value_before(player->at,
						player_index, (size_t)(player->offset - at))
					: nullptr;
				if (!v) {
					const tref key = stream_at_step<node>(x.name, x.tid, x.input, at);
					auto it = run.memory.find(key);
					if (it != run.memory.end()) v = it->second;
					else if (at >= oldest) v = run.history_.value(tree<node>::trim(key), at);
				}
				// Only a sample the formula does not depend on may be filled in.
				if (x.own) v = build_bf_f_type<node>(x.tid);
				else if (!v && (!known || unread(x.name, at)))
					v = input_before_start<node>(x.tid);
				if (!v) return std::nullopt;
				prior[s].push_back(v);
			}
		}
		return prior;
	}
};

template <NodeType node>
assignment<node> interpreter<node>::chosen_constants() const {
	return constant_values<node>(constants_, true);
}

/** @internal @copydoc interpreter::plays_data_game @endinternal */
template <NodeType node>
bool interpreter<node>::plays_data_game() const {
	const game_players<node> games(provider_);
	return games.one || games.group;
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
// a test said they are equal (but see told_of_every_trace).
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
	return normalized_step_value<node>(value);
}

// T or F for a value of a step whose text says so of every trace; else @p value.
// `{ F i1[t]:sbf = 1 }:tau` has no program and keeps its text. @p for_update tells whether `u`
// takes the value. One that reads a step before its own first one then waits for its plan: a
// past operator remembers there, and to decide the value alone can take longer.
template <NodeType node>
static tref told_of_every_trace(tref value, const auto& for_update) {
	using tau = tree<node>;
	const tref text = has_division_in_constant<node>(value) || tau_expression_term<node>(value)
		? nullptr : unpack_tau_constant<node>(value);
	if (!text || ((has_lookback<node>(text) || any_read<node>(text, fixed_before_start<node>)
		|| tau::get(text).find_top(is_child_past_quantifier<node>)) && for_update())) return value;
	const scoped_value alone(run_values_depth, 0u);
	const scoped_value waiting(pending_report(), report{});
	const auto& c = tau::get(tau::trim(value));
	const auto decided = node::ba::normalize(c.get_ba_constant());
	return decided.has_value() && (node::ba::is_syntactic_zero(decided.value())
		|| node::ba::is_syntactic_one(decided.value()))
			? build_bf_ba_constant<node>(decided.value(), c.get_ba_type()) : value;
}

// The reads the value of u can come from (defined below, beside the other
// helpers of the update stream).
template <NodeType node>
std::set<std::pair<std::string, int_t>> update_carrying_reads(
	tref fm, int_t at, bool compared = false);

// Whether the rule that the stream @p name gets at step @p at is what `u` takes at that step and at
// no later one (defined beside update_carrying_reads).
template <NodeType node>
static bool reaches_update_at_its_step(tref fm, const std::string& name, int_t at,
	const auto& played);

template <NodeType node>
step_missing interpreter<node>::missing_in_update_from(tref var,
	const std::string& text, int_t start, const trefs& reading) const
{
	if constexpr (pack_has_tau_ba_v<node>)
		if (text.find('*') != std::string::npos
			&& is_tau_type<node>(ctx.type_of(canonize<node>(var)))
			&& current_spec_fm() && reaches_update_at_its_step<node>(read_chosen_constants<node>(
				current_spec_fm(), constants_),
				get_var_name<node>(var), start - 1, [&](tref v) { return played_value_(v); }))
			return missing_in_update_at(start, false, &reading);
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
interpreter<node>::take_step_(const assignment<node>& values,
	std::optional<bool> has_this)
{
	run_values_scope run_values;
	bool_carrier_scope<node> carrier(bool_carrier_);
	run_session_scope<node> session(ctx);
	result<step_result> r;
	// Reject the step before its counter or any lookahead can wrap.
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

	// Warn even when the provider never asks about this output. A later
	// update can give the point a value, so resolve it again next step.
	auto preferences = run_preferences();
	for (auto& pref : preferences) {
		const auto& p = pref.entry;
		if (p.value == "prev") continue;
		auto out = std::ranges::find_if(outputs, [&](const auto& stream) {
			return get_var_name<node>(stream.first) == p.stream; });
		if (out == outputs.end()) continue;
		const size_t tid = ctx.type_of(out->first);
		if (!tid || !pack_type_is_dense_order<node>(tid)) continue;
		// Only reuse a silent parse. Diagnostics belong to the provider
		// that actually asks for this output.
		auto parsed = preference_value<node>(p, tid);
		if (!parsed.has_value()) continue;
		if (parsed.report().nodes().empty()) pref.type = tid;
		pref.value = parsed.value();
		pref.point = named_point_of<node>(pref.value);
		if (!pref.point) continue;
		auto read = named_point_value(pref.point);
		pref.value = read.has_value() ? read.value() : nullptr;
		if (read.has_value()) continue;
		const std::string entry = p.stream + "=" + p.value;
		if (std::ranges::contains(dropped_preferences_, entry)) continue;
		dropped_preferences_.push_back(entry);
		r.warning("an output-prefer value names a point the run "
			"cannot read; the preference is dropped",
			{{label::name, p.stream},
			 {label::value, truncate_for_message(p.value)}});
		append_as_warnings(r, std::move(read).report());
	}
	const scoped_value prefer_values(step_preferences<node>, &preferences);

	// Continue through the lookback and the fixed or time-constrained
	// first steps even when no stream supplied an input.
	const bool auto_continue = !values.empty() || time_point < formula_time_point
		|| time_point < last_unasked_step();
	// Save inputs in memory
	for (const auto& [var, value] : values) {
		assert(get_io_time_point<node>(tau::trim(var)) <= time_point);
		// The run chooses its outputs. A value given for one would stay in
		// memory beside the value played, and the next steps would read it.
		if (tau::get(var).is_output_variable())
			return r.with_error(code::invalid_argument,
				"a step takes the values of inputs, and the run chooses "
				"those of outputs", {{label::name, get_var_name<node>(var)}});
		TAU_TRY(memory[var], read_input_constants(value));
	}
	input_readings_.clear();

	if (!has_this) has_this = std::ranges::any_of(inputs,
		[&](const auto& entry) { return is_this_input(entry.first); });
	if (*has_this) {
		if constexpr (!pack_has_tau_ba_v<node>) {
			return r.with_error(code::unsupported_operation,
				"the `this` stream needs the type tau, which this "
				"build does not have");
		} else {
			// Quote fixed steps at their played values but keep user constants
			// symbolic. As for display, reopen the last hidden choices before
			// replacing intact compiled terms or the result loses branches.
			std::string why;
			tref packed = spec_as_shown(quoted_spec_ ? quoted_spec_->get()
				: current_spec_fm(), why);
			if (!why.empty())
				return r.with_error(code::unsupported_operation,
					"the specification the run plays, read as `this`, "
					"has no exact written form: " + why);
			if (!packed)
				return r.with_error(code::internal_error,
					"could not pack the executed spec for `this`");
			// Comparisons need a single tau value even for a union of terms.
			packed = fuse_constants<node>(packed);
			tref current_this_stream = build_in_var_at_n<node>(
				"this", time_point,
				get_ba_type_id<node>(tau_type<node>()));
			memory[current_this_stream] = packed;
			LOG_DEBUG << "The executed spec is fed back as input "
				<< LOG_FM(current_this_stream);
		}
	}

	std::optional<solution<node>> produced;
	{
		auto sc = r.open("produce_step_solution");
		auto from_provider = r.merge_take(
			provider_->produce({}, memory, time_point, formula_time_point));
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
		value = told_of_every_trace<node>(value, [&] {
			return tt(var) | tau::variable | tau::io_var && update_carrying_reads<node>(
				current_spec_fm(), time_point).contains({ get_var_name<node>(tau::trim(var)),
					get_io_time_point<node>(tau::trim(var)) }); });
		bool hidden = false;
		if (tt(var) | tau::variable | tau::io_var) {
			assert(tau::get(value).is(tau::bf));
			// A negative lookback precedes the run. Future values
			// have not been played either.
			tref io = tau::trim(var);
			const int_t at = get_io_time_point<node>(io);
			if (at < 0 || at > time_point) continue;
			hidden = is_excluded_output(io);
		}
		memory.emplace(var, value);
		if (!hidden) global.emplace(var, value);
	}
	// An output no strategy names is asked for nothing, and is 0.
	for (const auto& [o, _] : outputs) {
		const size_t type = ctx.type_of(o);
		tref ot = build_out_var_at_n<node>(get_var_name_node<node>(o),
			time_point, type);
		if (global.contains(ot)) continue;
		tref zero = pack_zero_constant<node>(type);
		if (!zero) zero = tau::_0(type);
		memory.emplace(ot, zero);
		global.emplace(ot, zero);
	}
	if (global.empty() && announce_no_output)
		LOG_INFO << "currently no output is specified";
	const int_t completed_time_point = time_point++;
	formula_time_point = std::max(formula_time_point, time_point);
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
	return r.with_assert_check_value(step_result{ std::move(global), auto_continue });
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
	bool has_this;
	TAU_TRY(auto step_inputs, build_inputs_for_step(time_point, &has_this));
	std::optional<assignment<node>> values;
	{
		auto sc = r.open("read_step_inputs");
		values = r.merge_take(read(step_inputs, time_point));
	}
	// Both a refusal and EOF leave the step awaiting input. The
	// driver can ask again after a refusal, and stops on input_ended.
	if (!values) return r.with_assert_check_error(code::invalid_state,
		messages::failed_to_read_step_input);
	LOG_DEBUG << "Inputs read at step " << time_point << ": " << LOG_VAL(values);
	if (input_ended) return r.with_assert_check_error(code::invalid_state,
		"no more input; the stream has ended");

	TAU_TRY_OR(r, take_step_(*values, has_this), code::internal_error,
		"Step did not produce a result");
	DBG(assert(r.is_well_formed());)
	taken.keep();
	return r;
}

template <NodeType node>
static tref uncomplemented_key(tref key) {
	using tau = tree<node>;
	while (tau::get(key).has_child()
		&& tau::get(key)[0].is(tau::bf_neg))
		key = tau::get(key)[0].first();
	return key;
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
	// An update can still ask for the step just completed through o2[-1].
	const int_t oldest_needed = std::min(
		std::min(formula_time_point, completed_time_point + 1) - lookback,
		completed_time_point);
	dropped_before_ = std::max(dropped_before_, std::min(
		oldest_kept_step(completed_time_point + 1), completed_time_point + 1 - lookback));
	std::erase_if(memory, [&](const auto& kv) {
		// IN-M5: a solution can key an aux bit by its complement
		// (o__ltl_s0__[t]', bf_neg-wrapped; see write()). Unwrap so
		// such entries age out like the stream entry they stand for,
		// instead of accumulating one per step for the run's lifetime.
		tref key = uncomplemented_key<node>(kv.first);
		tref v = tau::trim(key);
		// Leave non-stream entries (e.g. solved uninterpreted constants)
		// alone: they are not time-indexed and do not grow with time_point.
		if (!is_io_var<node>(v) || !is_io_initial<node>(v)) return false;
		int_t t = get_io_time_point<node>(v);
		if (t <= highest_initial_pos) return false;
		return t < oldest_needed;
	});
}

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
	const size_t keep = revision_history_steps;
	if (!keep || (size_t)step + 1 < keep) return;
	const int_t oldest = step + 1 - (int_t)keep;
	// An update chosen with the next step counts that step among those kept
	// (oldest_kept_step). So the past is carried one step before a step goes.
	if (oldest >= history_.kept_from()) carry_past_operators(step);
	if (oldest > history_.kept_from()) history_.forget_before(oldest);
}

template <NodeType node>
int_t interpreter<node>::oldest_kept_step(int_t start) const {
	const size_t keep = history_.given ? 0 : revision_history_steps;
	const int_t oldest = history_.kept_from();
	return keep && start > 0 && (size_t)start > keep
		? std::max(oldest, start - (int_t)keep) : oldest;
}

template <NodeType node>
std::string interpreter<node>::dropped_step(int_t at, int_t oldest,
	const std::string& name)
{
	return "step " + std::to_string(at) + ", before step " + std::to_string(oldest)
		+ ", the oldest the run keeps (stream " + name + ", revision-history-steps "
		+ std::to_string(revision_history_steps) + ")";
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
	// Force a sweep only here, where all roots are known. Even with the
	// growth trigger off, dead nodes count against the command's limit.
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

template <NodeType node>
static bool goal_body_nests_temporal(tref body);

// @p fm with elapsed clocks of its always statements decided from @p from,
// except where they still guard a read of an earlier step:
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
		tref decided = pwr_asked_from<node>(body, from);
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
	return tree<node>::reget(constraints_at<node>(c, u));
}

// A remaining quantifier leaves the answer open.
template <NodeType node>
static tref without_quantifiers(tref f) {
	auto n = normalize_non_temp<node>(f);
	return n.has_value() && n.value() && !tree<node>::get(n.value()).find_top(is_quantifier<node>)
		? n.value() : nullptr;
}

template <NodeType node>
static tref for_every_value(tref f, const trefs& vars) {
	for (tref v : vars) f = build_wff_all<node>(v, f, false);
	return without_quantifiers<node>(f);
}

template <NodeType node>
static tref bind_steps_from(tref fm, const int_t from);

// The comparison @p c, asked from step @p from on, with each step at which it looks back before
// @p from written out as @p here(step) says it: `i2[t-1] = 1` from step 1 on is `i2[0] = 1 &&
// [t = 1] || i2[t-1] = 1 && [t >= 2]`. nullptr where @p here gives none.
template <NodeType node>
static tref with_first_steps_written(tref c, const int_t from, const auto& here) {
	using tau = tree<node>;
	const tref t = tau::get(tau::ctnvar, relative_time_variable<node>(c));
	auto step = [](int_t u) { return tau::get_num(static_cast<size_t>(u)); };
	const int_t after = from + get_deepest_lookback<node>(c);
	trefs ways{ tau::build_wff_and(c, tau::build_wff_ctn_gteq(t, step(after))) };
	for (int_t u = from; u < after; ++u) {
		const tref x = here(u);
		if (!x) return nullptr;
		ways.push_back(tau::build_wff_and(x, tau::build_wff_ctn_eq(t, step(u))));
	}
	return build_wff_or<node>(ways);
}

// A skipped input had no effect on the run, but can matter to an update.
// The update must work for every value. Try keeping older demands that
// meet that test together, then leaving them out. Both candidates read
// the same first steps, and each reports only what it left out.
struct written_steps {
	tref fm = nullptr;
	trefs left_out;
};

// Write the first k steps of a lookback of k at the values played.
// After i2[1] = 1, o1[t] = i2[t-1] from step 2 asks for o1[2] = 1
// and the original rule from step 3. A goal can hold at any such
// step or later. Under another temporal operator each comparison
// needs its own guard because earlier steps can still matter later.
// False refutes the candidate. A missing formula leaves it to the game.
template <NodeType node>
static bool first_steps_written_out(tref fm, int_t from,
	const auto& played, written_steps& less, written_steps& every)
{
	using tau = tree<node>;
	if (!get_deepest_lookback<node>(fm)) return true;
	const bool goals = !constants_of<node>(fm).empty();
	trefs statements, asked;
	::idni::tau_lang::gather_top_conjuncts<node>(fm, statements);
	struct unknown_step { tref step, conjunct; size_t statement; };
	std::vector<unknown_step> unknown_steps;
	trefs bodies(statements.size());
	bool unknown = false, cannot_hold = false;
	// @p body with each comparison that looks back written out in its place; nullptr
	// where it reads a value the run does not have
	auto comparisons_written_out = [&](tref body) -> tref {
		subtree_map<node, tref> said;
		for (tref c : tau::get(body).select_top(is_aba_comparison<node>)) {
			if (!get_deepest_lookback<node>(c)) continue;
			const tref out = with_first_steps_written<node>(c, from, [&](int_t u) -> tref {
				const tref here = played(with_reads<node>(c, [&](tref v) {
					const int_t at = u - get_io_var_shift<node>(v);
					return is_io_initial<node>(v) || at >= from ? nullptr
						: read_at_step<node>(v, at); }));
				return tau::get(here).find_top([&](tref v) {
					return is_child<node, tau::io_var>(v)
						&& is_io_initial<node>(v)
						&& get_io_time_point<node>(v) < from; }) ? nullptr : here; });
			if (!out) return nullptr;
			said.emplace(c, out);
		}
		return rewriter::replace<node>(body, said);
	};
	// A step can promise a goal or a rule only for every possible value
	// of each missing input. The last one names the failure of a rule.
	auto step_at = [&](tref here, int_t u, tref& missing) -> tref {
		auto at = tau_lang::update_to_time_point<node>(here, u);
		if (!at.has_value()) return nullptr;
		tref step = played(at.value());
		if (tau::get(step).equals_T() || tau::get(step).equals_F()) return step;
		auto vars = tau::get(step).select_top(is_child<node, tau::io_var>);
		std::erase_if(vars, [&](tref v) {
			return !is_io_initial<node>(v) || get_io_time_point<node>(v) >= from; });
		if (vars.empty()) return step;
		if (!std::ranges::all_of(vars, is_input_var<node>)) return nullptr;
		missing = vars.back();
		return for_every_value<node>(step, vars);
	};
	// Only a choice can differ inside a statement. For the whole
	// conjunction we test the extra demands together after the walk.
	struct versions { tref less = nullptr, every = less; };
	auto write = [&](auto&& self, tref st, size_t i, bool whole) -> versions {
		const int_t depth = get_deepest_lookback<node>(st);
		if (!depth) return { st };
		const auto& t = tau::get(st);
		if (t.child_is(tau::wff_and) || t.child_is(tau::wff_or)) {
			const auto l = self(self, t[0].first(), i, false);
			if (!l.less) return {};
			const auto r = self(self, t[0].second(), i, false);
			if (!r.less) return {};
			auto join = [&](tref a, tref b) { return t.child_is(tau::wff_and)
				? tau::build_wff_and(a, b) : tau::build_wff_or(a, b); };
			const tref base = join(l.less, r.less);
			return { base, l.less == l.every && r.less == r.every
				? base : join(l.every, r.every) };
		}
		if (t.child_is(tau::wff_sometimes)) {
			const tref body = tau::trim2(st);
			if (goal_body_nests_temporal<node>(body)) return {};
			bool reads_before = false;
			for (int_t j = 0; !reads_before && j < depth; ++j)
				reads_before = get_deepest_lookback<node>(
					asked_at_step<node>(body, from + j)) > j;
			if (!reads_before) return { st };
			if (!goals) return {};
			trefs met;
			for (int_t u = from; u < from + depth; ++u) {
				tref missing = nullptr;
				const tref step = step_at(asked_at_step<node>(body, u), u, missing);
				if (!step) return {};
				if (tau::get(step).equals_T()) return { step };
				if (!tau::get(step).equals_F()) met.push_back(step);
			}
			met.push_back(st);
			return { tau::build_wff_or(met) };
		}
		if (!t.child_is(tau::wff_always)) return {};
		// Expired guards on a side must not accumulate with each update.
		if (!whole) {
			st = with_constraints_decided_from<node>(st, from);
			if (!get_deepest_lookback<node>(st)) return { st };
			if (!tau::get(st).child_is(tau::wff_always)) return {};
		}
		const tref body = tau::trim2(st);
		trefs cs;
		::idni::tau_lang::gather_top_conjuncts<node>(body, cs);
		tref base = tau::_T(), stronger = nullptr;
		auto add = [&](tref x) {
			base = tau::build_wff_and(base, x);
			if (stronger) stronger = tau::build_wff_and(stronger, x);
		};
		for (tref c : cs) {
			const int_t k = get_deepest_lookback<node>(c);
			if (k && goal_body_nests_temporal<node>(c)) {
				c = comparisons_written_out(c);
				if (!c) return {};
				add(c);
				continue;
			}
			bool says = false;
			for (int_t u = from; u < from + k; ++u) {
				const tref here = asked_at_step<node>(c, u);
				if (tau::get(here).equals_T()) continue;
				says = true;
				tref missing = nullptr;
				const tref step = step_at(here, u, missing);
				if (!step) return {};
				if (missing) unknown = true;
				if (tau::get(step).equals_T()) continue;
				if (missing) {
					if (whole) {
						unknown_steps.push_back({ step, c, i });
						continue;
					}
					less.left_out.push_back(c);
					if (tau::get(step).equals_F()) every.left_out.push_back(c);
					else stronger = tau::build_wff_and(stronger ? stronger : base, step);
					continue;
				}
				if (tau::get(step).equals_F()) {
					cannot_hold = whole;
					return { whole ? nullptr : tau::_F() };
				}
				add(step);
				if (whole) asked.push_back(step);
			}
			add(says ? tau::build_wff_or(c, step_clock<node>(tau::ctn_lt,
				relative_time_variable<node>(body), from + k)) : c);
		}
		if (whole) bodies[i] = base;
		const tref rule = tau::build_wff_always(base);
		return { rule, stronger ? tau::build_wff_always(stronger) : rule };
	};
	trefs stronger;
	for (size_t i = 0; i < statements.size(); ++i) {
		const auto both = write(write, statements[i], i, true);
		if (!both.less) return !cannot_hold;
		statements[i] = both.less;
		stronger.push_back(both.every);
	}
	if (!unknown) return true;
	// whether the outputs can answer every input at the steps asked
	auto answered = [&](const trefs& steps) {
		if (steps.empty()) return true;
		auto n = normalize_non_temp<node>(bind_steps_from<node>(
			build_wff_and<node>(steps), from));
		return n.has_value() && tau::get(n.value()).equals_T();
	};
	less.fm = build_wff_and<node>(statements);
	const bool answers = !unknown_steps.empty() && answered(asked);
	for (const unknown_step& u : unknown_steps) {
		less.left_out.push_back(u.conjunct);
		if (!tau::get(u.step).equals_F()) {
			asked.push_back(u.step);
			if (!answers || answered(asked)) {
				tref& body = bodies[u.statement];
				body = tau::build_wff_and(body, u.step);
				stronger[u.statement] = nullptr;
				continue;
			}
			asked.pop_back();
		}
		every.left_out.push_back(u.conjunct);
	}
	for (size_t i = 0; i < stronger.size(); ++i)
		if (!stronger[i]) stronger[i] = tau::build_wff_always(bodies[i]);
	every.fm = build_wff_and<node>(stronger);
	return true;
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
			if (tref all = for_every_value<node>(c, unread)) {
				c = all;
				changed = true;
			}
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

template <NodeType node>
std::set<std::string> interpreter<node>::stream_names_() const {
	std::set<std::string> names;
	for (const auto& [v, _] : inputs) names.insert(get_var_name<node>(v));
	for (const auto& [v, _] : outputs) names.insert(get_var_name<node>(v));
	return names;
}

template <NodeType node>
step_missing interpreter<node>::missing_in_update_at(int_t start,
	bool dropped, const trefs* reading) const
{
	using tau = tree<node>;
	const int_t oldest = oldest_kept_step(start);
	return { [this, start, oldest, dropped, reading, had = stream_names_()](tref v, int_t j) {
		const std::string& name = get_var_name<node>(v);
		const int_t at = is_io_initial<node>(v)
			? start + get_io_time_point<node>(v)
			: start + j - get_io_var_shift<node>(v);
		if (at >= start || is_reserved_stream_name(name)) return false;
		if (at < 0) return true;
		// What the run dropped had a value: a star asks for it as a plain read does.
		if (!dropped && history_.forgot(name, at)) return false;
		// An input had a value at a step that did not read it, only nobody knows it
		// (for_every_unread_set). A star asks nothing there.
		const bool kept = at >= oldest || !dropped || is_io_initial<node>(v);
		if (kept && tau::get(v).is_input_variable() && !is_weak_read<node>(v))
			return false;
		// Before the step an update brought the stream at there is a value
		// only where the run had it earlier and an update in between took it
		// away: the history has that one. (Memory can hold a 0 for it that
		// no step played, update().)
		const auto since = stream_since_.find(name);
		const bool before = since != stream_since_.end()
			&& at < since->second;
		auto is_it = [&](tref x) { return get_var_name<node>(x) == name; };
		const bool can_be_unread = reading && is_weak_read<node>(v)
			&& std::ranges::any_of(inputs, [&](const auto& x) {
				return is_it(x.first); })
			&& std::ranges::none_of(*reading, [&](tref x) { return is_it(x)
				&& get_io_time_point<node>(tau::trim(x)) == at; });
		if (!before && !can_be_unread && had.contains(name) && kept) return false;
		// a stream the run had before, or a step it no longer keeps: a value
		// it has all the same, as one the running specification looks back to
		size_t tid = tau::get(v).get_ba_type();
		if (!tid) tid = ctx.type_of(v);
		for (const bool input : { true, false })
			if ((!before && memory.contains(
					stream_at_step<node>(name, tid, input, at)))
				|| history_.value(name, tid, input, at)) return false;
		return true;
	}, start };
}

// How a read of a step that has no value is written so that the update holds.
// The two ways do not say the same, so the text tells what the star makes of a
// comparison: `!=` is the negation of `=`.
inline std::string or_star(const std::string& read = "x[t-1*]") {
	return ", or star it, as in " + read + ", which makes `=` true there and "
		"`!=` false";
}

// How a read of @p fm that has a value from step @p first of `whole` on is written
// so that `whole` holds.
template <NodeType node>
std::string guard_from(tref fm, int_t first, const std::string& whole) {
	return "guard the read, " + read_guard_advice<node>(fm, first)
		+ " (t = 0 is the first step of the " + whole + ")";
}
template <NodeType node>
std::string guard_or_star(tref fm, const std::string& whole, int_t first) {
	return guard_from<node>(fm, first, whole) + or_star();
}

template <NodeType node>
int_t interpreter<node>::first_step_with_value_(tref v) const {
	if (is_io_initial<node>(v)) return 0;
	const step_missing missing = missing_in_update_at(time_point, true);
	// an input has a value only at a step that read it
	auto read = [&](int_t at) { return !tree<node>::get(v).is_input_variable()
		|| played_value_(read_at_step<node>(v, at)); };
	const int_t back = get_io_var_shift<node>(v), oldest = oldest_kept_step();
	int_t j = back;
	while (j > 0 && time_point + j - 1 - back >= oldest
		&& !missing(v, j - 1) && read(time_point + j - 1 - back)) --j;
	return j;
}

template <NodeType node>
void interpreter<node>::refuse_missing_read_(report& to, tref update,
	const typename unplayed_steps<node>::open_read& on)
{
	const auto [read, step, dropped] = on;
	last_update.reason = update_refusal::history;
	const std::string shown = truncate_for_message(TAU_TO_STR(read));
	const bool fixed = is_io_initial<node>(read);
	const int_t at = time_point + (fixed ? get_io_time_point<node>(read)
		: step - get_io_var_shift<node>(read));
	if (history_.given) {
		to.error(code::invalid_argument, "the formula can depend on " + get_var_name<node>(read)
			+ " at step " + std::to_string(at) + ", whose value was not given. "
			+ (fixed ? "Give the value after `after` or star the read"
				: guard_or_star<node>(update, "formula", first_step_with_value_(read))),
			{{label::value, shown}});
		return;
	}
	if (!dropped && fixed) {
		to.warning("the update reads " + get_var_name<node>(read) + " at step "
			+ std::to_string(at) + (at < 0 ? ", before step 0"
				: ", a value the run does not have")
			+ ", and can depend on it; no update was performed",
			{{label::value, shown}});
		return;
	}
	if (!dropped) {
		to.warning("the update reads " + get_var_name<node>(read) + " at step "
			+ std::to_string(at)
			+ ", which does not exist: it is before step 0, or the run did not have the "
			"stream then. It can depend on it there: " + guard_or_star<node>(update, "update",
				std::max<int_t>(1, first_step_with_value_(read)))
			+ "; no update was performed",
			{{label::value, shown}});
		return;
	}
	if (is_io_initial<node>(read)) {
		to.warning("the update reads " + dropped_step(at, oldest_kept_step(), get_var_name<node>(read))
			+ "; no update was performed", {{label::value, shown}});
		return;
	}
	to.warning("the update reads " + dropped_step(at, oldest_kept_step(),
		get_var_name<node>(read)) + ", and can depend on it: "
		"keep more steps from the start of the run, or "
		+ guard_from<node>(update, first_step_with_value_(read), "update")
		+ "; no update was performed", {{label::value, shown}});
}

inline constexpr const char* steps_before_unread = "the revision cannot read the steps "
	"of the run before it; no update was performed";

// Calls @p ask with each part of @p update, taken at step @p start of the run, that has no
// temporal operator, and with the steps before its deepest lookback at which the update can
// ask it, until it returns true. The steps are given by the first and the last of a stretch
// in which no clock of the part changes and each read is before step 0 of the run or none
// is: the part says one thing there. @p update is a whole statement, asked at its step 0. A
// time constraint around a temporal operator leaves steps out for the parts below it too,
// and so does an operand that settles the operator (early_time_detail::walk). `G F B` and
// `F G B` do not depend on B at finitely many steps. With @p played the left operand of a
// since is asked at step 0 too.
template <NodeType node>
static void at_steps_looking_back(tref update, const int_t start, auto&& ask,
	const bool played = true)
{
	using tau = tree<node>;
	using early_time_detail::step_set;
	auto tail_only = [](tref n) {
		for (const auto& [outer, inner] : {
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
	bool done = false;
	auto part = [&](tref n, const step_set& asked) {
		if (done || tail_only(n)) return false;
		if (zero_has_temporal<node>(n)) return true;
		const int_t k = get_deepest_lookback<node>(n);
		std::set<int_t> begins{ 0, k };
		auto changes = [&](const step_set& steps) {
			for (const auto& [a, b] : steps.iv) for (const size_t j : { a, b + 1 })
				if (std::cmp_less(j, k)) begins.insert(static_cast<int_t>(j));
		};
		changes(asked);
		for (tref c : tau::get(n).select_top(is<node, tau::constraint>))
			changes(early_time_detail::constraint_steps<node>(c));
		// each step that the run played is one of its own
		for (tref v : tau::get(n).select_top(is_child<node, tau::io_var>)) {
			if (is_io_initial<node>(v)) continue;
			const int_t back = get_io_var_shift<node>(v);
			for (int_t j = std::max(int_t{ 0 }, back - start); j <= back && j < k; ++j)
				begins.insert(j);
		}
		for (auto it = begins.begin(); !done && *it < k; ) {
			const int_t j = *it++;
			done = early_time_detail::has_step(asked, static_cast<size_t>(j))
				&& ask(n, j, *it - 1);
		}
		return false;
	};
	auto read = [](tref, size_t) {};
	early_time_detail::walk<node>(update, step_set{ { { 0, 0 } } }, false, read, part, played);
}

/** @internal @copydoc interpreter::first_open_read_ @endinternal */
template <NodeType node>
zero_value interpreter<node>::first_open_read_(tref own, const step_missing& missing) const {
	using tau = tree<node>;
	const use_hooks_guard<node> hooks_on(true);
	zero_value open;
	at_steps_looking_back<node>(own, time_point, [&](tref part, int_t j, int_t) {
		auto x = zero_at<node>(part, j, 0, &missing);
		// A value that the run played can settle the part first.
		if (x.kind == zero_value::open_v)
			x = zero_at<node>(with_reads<node>(part, [&](tref v) -> tref {
				const int_t at = time_point + (is_io_initial<node>(v)
					? get_io_time_point<node>(v) : j - get_io_var_shift<node>(v));
				const tref played = at >= time_point || at < 0 || missing(v, j) ? nullptr
					: played_value_(read_at_step<node>(v, at));
				return played ? tau::trim(played) : nullptr; }), j, 0, &missing);
		if (x.kind != zero_value::open_v) return false;
		open = x;
		return true;
	});
	return open;
}

// @p fm with its negations at its comparisons, an operand of `<->` once for each of its ways,
// and none of them folded. It is true most often where each comparison that is open, with its
// `!`, is T, and least often where each is F. A condition, which would take F with both signs,
// has its two sides together beside it: `c ? a : b` is true whatever c is where both are. A
// quantifier over one step stays as it is written, as its two bounds are read off that
// (fold_run_history::between).
template <NodeType node>
static tref growing_with_comparisons(tref fm) {
	using tau = tree<node>;
	const use_hooks_guard<node> hooks_off(false);
	auto compared = [](tref n) {
		const tref both = tau::get(n).child_is(tau::bf_interval)
			? comparisons_of_interval<node>(n) : nullptr;
		return both ? both : n;
	};
	auto pushed = [](tref n) {
		const tref x = push_negation_one_in<node, true>(n);
		bool no = false;
		for (; tau::get(n).child_is(tau::wff_neg); no = !no) n = tau::get(n)[0].first();
		const auto& c = tau::get(n);
		if (!c.child_is(tau::wff_conditional)) return x;
		auto side = [&](size_t i) {
			return no ? tau::build_wff_neg(c[0].child(i)) : c[0].child(i); };
		return tau::build_wff_or(x, tau::build_wff_and(side(1), side(2)));
	};
	auto over_steps = [](tref n) { return visit_wff<node>(n)
		&& (!is_child_quantifier<node>(n) || has_temporal<node>(n)); };
	fm = pre_order<node>(fm).apply_unique(compared, over_steps);
	return pre_order<node>(fm).apply_unique(pushed, over_steps);
}

/** @internal @copydoc interpreter::steps_before_ @endinternal */
template <NodeType node>
unplayed_steps<node> interpreter<node>::steps_before_() const {
	using tau = tree<node>;
	using steps = unplayed_steps<node>;
	using found = typename steps::found;
	steps ask;
	const int_t start = time_point;
	ask.start = start;
	ask.read = [this, start, nobody = missing_in_update_at(start, false)](
		tref v, int_t j) -> typename steps::sample
	{
		const int_t at = start + (is_io_initial<node>(v)
			? get_io_time_point<node>(v) : j - get_io_var_shift<node>(v));
		const tref here = read_at_step<node>(v, at), x = played_value_(here);
		const std::string& name = get_var_name<node>(v);
		// A hidden stream that the run did not play is the update's own, and its rules
		// guard what it reads back.
		if (at >= start || (!x && is_reserved_stream_name(name))) return {};
		if (nobody(v, j)) return { found::never, here };
		// Every step skipped an input that the update introduces.
		if (!x && tau::get(v).is_input_variable() && !history_.forgot(name, at))
			return { found::skipped, here };
		// A lookback of the running rule can keep the sample live
		// beyond the history window. Entries kept incidentally (in
		// particular step zero) are outside that window, and a rule that
		// looks back further does not bring back what was dropped.
		if (!x || at < dropped_before_ || (at < oldest_kept_step(start) && (start - at > lookback
			|| !memory.contains(tau::get(tau::bf, here)))))
				return { found::forgotten, here };
		return { found::played, x };
	};
	return ask;
}

template <NodeType node>
bool interpreter<node>::reads_unknown_sample(tref update) const {
	using found = typename unplayed_steps<node>::found;
	const auto ask = steps_before_();
	return any_read<node>(update, [&](tref v) {
		const int_t steps = is_io_initial<node>(v) ? 1 : get_io_var_shift<node>(v);
		for (int_t j = 0; j < steps; ++j)
			if (const auto x = ask.read(v, j).kind; x != found::own && x != found::played)
				return true;
		return false;
	});
}

// The first sample of @p ask that nobody knows on which the set @p whole hangs, as its
// constants stand in it: whether a program is in the set for one value of the samples and not
// for another, put in their place in every text at once. As both stand for any value, one
// inclusion is enough. A set that hangs on several hangs on one of them alone for some
// values of the others, so halving finds one. A program is outside the set if it misses
// @p at_some, the set at some value of the inputs that a step skipped.
template <NodeType node>
static result<std::optional<typename unplayed_steps<node>::unknown_sample>> hangs_on_a_sample(
	const program_set_expr<node>& whole, const program_set_expr<node>& at_some,
	const unplayed_steps<node>& ask)
{
	using set = program_set_expr<node>;
	using found = std::optional<typename unplayed_steps<node>::unknown_sample>;
	result<found> r;
	const text_of_its_own_scope alone;
	auto changes_with = [&](auto from, auto to) -> result<bool> {
		result<bool> r;
		subtree_map<node, tref> others;
		for (; from != to; ++from) others.emplace(from->value, from->other);
		TAU_TRY(auto other, program_set_detail::map_literals<node>(at_some, [&](tref f) {
			return result<tref>{}.with_value(rewriter::replace<node>(f, others)); }));
		return api<node>::program_set_realizable(
			set::intersection(whole, set::complement(std::move(other))));
	};
	auto from = ask.samples.begin(), to = ask.samples.end();
	TAU_TRY(const bool hangs, changes_with(from, to));
	if (!hangs) return r.with_value(found{});
	while (to - from > 1) {
		const auto half = from + (to - from) / 2;
		TAU_TRY(const bool here, changes_with(from, half));
		(here ? to : from) = half;
	}
	return r.with_value(found{ *from });
}

// An update is refused whatever this question says. It chooses the words, and those that
// name a read hold in both cases, so its work is bounded.
struct question_about_words {
	const text_of_its_own_scope alone;
	const inner_question_scope quiet;
	const ltlsynt_question_scope small{ ltlsynt_side_question };
	const data_game_work_scope quick{ size_t{1} << 20 };
};

// The first sample of @p ask with which the clocks of @p text alone change: they make it F with
// one of the values 0 and 1 and not with the other. It hangs on that sample then, and no step
// is counted for that, unless it has no program with the other value either.
template <NodeType node>
static std::optional<typename unplayed_steps<node>::unknown_sample> clocks_change_with(
	tref text, const unplayed_steps<node>& ask)
{
	const use_hooks_guard<node> hooks_on(true);
	for (const auto& x : ask.samples) {
		const size_t type = find_ba_type<node>(x.value);
		const tref zero = rewriter::replace<node>(text, x.value, build_bf_f_type<node>(type)),
			one = rewriter::replace<node>(text, x.value, build_bf_t_type<node>(type));
		const bool no = ask.refused_by_clocks(zero).has_value();
		if (no == ask.refused_by_clocks(one).has_value()) continue;
		const question_about_words bounded;
		const auto some = is_tau_formula_sat<node>(no ? one : zero);
		if (!some.has_value() || some.value()) return x;
	}
	return {};
}

// Whether @p v, a read on the update's clock, is one of an input that its step skipped.
template <NodeType node>
static bool is_skipped_input(tref v, const unplayed_steps<node>& ask) {
	using tau = tree<node>;
	return is_child<node, tau::io_var>(v) && fixed_before_start<node>(v)
		&& tau::get(v).is_input_variable()
		&& ask.read(v, 0).kind == unplayed_steps<node>::found::skipped;
}

// The same parameter for every occurrence of one skipped stream and date.
// A name from the text cannot contain a bracket.
template <NodeType node>
static tref skipped_parameter(tref v, bool other = false) {
	return tree<node>::build_bf_uconst("", get_var_name<node>(v) + "["
		+ std::to_string(get_io_time_point<node>(v)) + (other ? " other skipped]" : " skipped]"),
		find_ba_type<node>(v));
}

template <NodeType node>
static result<program_set_expr<node>> at_some_reading(const program_set_expr<node>& set,
	const unplayed_steps<node>& ask, bool other = false)
{
	return program_set_detail::map_literals<node>(set, [&](tref f) {
		return result<tref>{}.with_value(with_reads<node>(f, [&](tref v) -> tref {
			return is_skipped_input<node>(v, ask)
				? tree<node>::trim(skipped_parameter<node>(v, other)) : nullptr; })); });
}

// The value has no local names. Some classes have no finite expression
// in the language. Their positive game is still exact. A prediction in
// that game is existential and can never be negated or quoted.
template <NodeType node>
struct closed_readings {
	using set = program_set_expr<node>;
	std::optional<set> value, game = {};
	const set& positive() const { return game ? *game : *value; }
};

// A program includes its constants. A side or a counterexample path may
// differ between readings. All other unknowns keep the same values.
template <NodeType node>
static result<closed_readings<node>> for_every_unread_set(
	const program_set_expr<node>& whole, const unplayed_steps<node>& ask)
{
	using closed = closed_readings<node>;
	using tau = tree<node>;
	using set = program_set_expr<node>;
	using kind = typename set::kind;
	const use_hooks_guard<node> hooks_on(true);
	auto unread = [&](tref v) { return is_skipped_input<node>(v, ask); };
	auto reads = [&](tref f) { return tau::get(f).select_top(unread); };
	auto empty = [](const set& e) { return e.op == kind::literal && tau::get(e.spec).equals_F(); };
	auto full = [](const set& e) { return e.op == kind::literal && tau::get(e.spec).equals_T(); };
	auto meet = [&](set a, set b) {
		if (empty(a) || full(b) || a == b) return a;
		if (empty(b) || full(a)) return b;
		// In particular the result for a single text is again a single text.
		if (a.op == kind::literal && b.op == kind::literal)
			return set::literal(tau::build_wff_and(a.spec, b.spec));
		return set::intersection(std::move(a), std::move(b));
	};
	// Substitution can settle operations at any depth, including under ^.
	auto reduce = [&](const auto& self, set e) -> set {
		if (e.op == kind::literal) {
			if (!ltl_finite_routing())
				if (auto v = unplayed_steps<node>::decided_by_clocks(e.spec))
					return set::literal(*v ? tau::_T() : tau::_F());
			return e;
		}
		for (set& x : e.args) x = self(self, std::move(x));
		if (e.op == kind::complement) {
			if (empty(e.args[0])) return set::literal(tau::_T());
			if (full(e.args[0])) return set::literal(tau::_F());
			return e;
		}
		if (e.args[0] == e.args[1]) return e.op == kind::symmetric_difference
			? set::literal(tau::_F()) : std::move(e.args[0]);
		for (size_t j : { 0u, 1u }) {
			const auto& x = e.args[j];
			if (!empty(x) && !full(x)) continue;
			if (e.op == kind::intersection ? empty(x) : e.op == kind::set_union && full(x))
				return x;
			if (e.op == kind::symmetric_difference && full(x))
				return program_set_detail::push_complement(e.args[1 - j], true);
			return std::move(e.args[1 - j]);
		}
		return e;
	};
	auto combine = [](closed a, closed b, const auto& op) {
		closed out;
		if (a.game || b.game) out.game = op(a.positive(), b.positive());
		if (a.value && b.value) out.value = op(std::move(*a.value), std::move(*b.value));
		return out;
	};
	auto join = [&](set a, set b) {
		return reduce(reduce, set::set_union(std::move(a), std::move(b)));
	};
	auto width = [](size_t type) {
		return pack_type_is_two_element<node>(type) ? size_t{ 1 } : pack_modular_width<node>(type);
	};
	auto mask = [](size_t type, size_t n, size_t bit) {
		return n == 1 ? build_bf_t_type<node>(type)
			: pack_modular_constant<node>(type, modular_word(n, 1).shl(bit).to_bits());
	};
	// All paths in one class. For its complement, one uncovered path
	// suffices. Otherwise one path must enter a class and another miss
	// it. Both tests use the same choice, local to this positive game.
	size_t choices = 0;
	auto prediction = [&](size_t type) {
		return tau::build_bf_uconst("", "_w_ps_d_sample_" + std::to_string(choices++), type);
	};
	// With @p steps every step of every path is asked, else fixed steps.
	auto text = [](tref f, bool steps) {
		return set::literal(steps ? tau::build_wff_always(f) : f); };
	auto one_class = [&](tref covered, tref picked, bool neg, const trefs& key,
		const auto& test, bool steps) -> closed {
		auto lit = [&](tref f) { return text(f, steps); };
		if (tau::get(covered).equals_F())
			return { set::literal(neg ? tau::_T() : tau::_F()) };
		closed out;
		out.game = neg ? meet(set::complement(lit(tau::build_wff_and(covered, picked))),
			set::complement(lit(tau::build_wff_and(covered, tau::build_wff_neg(picked)))))
			: lit(picked);
		// A public class is identified bit by bit, signed words included.
		// A type with no bits can still play the game.
		set same = lit(covered);
		for (tref y : key) {
			const size_t type = find_ba_type<node>(y), n = width(type);
			if (!n) return out;
			auto bits = [&](const auto& self, size_t lo, size_t hi) -> set {
				poll_limits();
				if (hi - lo == 1) {
					const tref b = test(tau::build_bf_eq_0(tau::build_bf_and(y, mask(type, n, lo))));
					return set::set_union(lit(b), lit(tau::build_wff_neg(b)));
				}
				const size_t mid = lo + (hi - lo) / 2;
				return set::intersection(self(self, lo, mid), self(self, mid, hi));
			};
			same = meet(std::move(same), bits(bits, 0, n));
		}
		out.value = neg ? set::complement(std::move(same)) : std::move(same);
		return out;
	};
	auto exists = [&](tref f, const trefs& vars) {
		const tref some = tau::build_wff_ex_many(vars, f);
		const tref reduced = without_quantifiers<node>(some);
		return reduced ? reduced : some;
	};
	auto uniform = [&](tref y, const auto& covered, bool neg, bool steps) {
		const tref d = prediction(find_ba_type<node>(y)), some = covered(y);
		tref picked = tau::build_bf_eq(y, d);
		if (neg || tau::get(some).equals_T())
			return one_class(some, picked, neg, { y }, std::identity{}, steps);
		// In the union with its opposite test, paths that match no
		// reading form one more class, regardless of the value of y.
		// The game stays a single text: a plan weighs the sides of a
		// union against the running rules one by one.
		const tref taken = covered(d), outside = tau::build_wff_neg(some);
		picked = tau::build_wff_or(tau::build_wff_and(taken, picked),
			tau::build_wff_and(tau::build_wff_neg(taken), outside));
		auto same = one_class(tau::_T(), picked, false, { y }, std::identity{}, steps);
		if (same.value) same.value = join(text(outside, steps), std::move(*same.value));
		return same;
	};
	auto fixed = [](tref f) {
		return early_time_detail::reads_only<node>(f, early_time_detail::offsets::fixed); };
	// Of an always statement each step of each path is a path of its own.
	auto body = [&](tref f) -> tref {
		const bool always = tau::get(f).child_is(tau::wff_always);
		if (always) f = tau::trim2(f);
		return !has_division<node>(f) && !holds_partial_cast<node>(f) && !reads_bare_time<node>(f)
			&& (fixed(f) || (always && !has_temporal<node>(f)
				&& !tau::get(f).find_top(is<node, tau::constraint>)
				&& !tau::get(f).find_top(is<node, tau::ref>))) ? f : nullptr;
	};
	// Direct class proofs for equality and for cuts of an ordered word.
	auto by_comparison = [&](const set& e, tref facts) -> std::optional<closed> {
		const bool neg = e.op == kind::complement;
		if (!neg && e.op != kind::set_union && e.op != kind::symmetric_difference)
			return {};
		tref y = nullptr, target = nullptr;
		bool steps = false;
		// Bit sets of the order outcomes accepted by each side.
		enum : unsigned { lt = 1, eq = 2, gt = 4, le = lt | eq, ne = lt | gt, ge = gt | eq };
		auto outcomes = [&](const set& x) -> unsigned {
			if (x.op != kind::literal) return 0;
			tref f = body(x.spec);
			if (!f) return 0;
			steps |= !fixed(f);
			if (tau::get(f).child_is(tau::wff_neg)) f = push_negation_one_in<node>(f);
			if (!is_atomic_fm<node>(f)) return 0;
			const auto& op = tau::get(f)[0];
			// Normalization can write equality as a zero exclusive-or.
			const auto& pair = (op.is(tau::bf_eq) || op.is(tau::bf_neq))
				&& op[1].equals_0() && op[0].child_is(tau::bf_xor)
				&& op[0][0].children_size() == 2 ? op[0][0] : op;
			const bool reverse = tau::get(pair.first()).find_top(unread) != nullptr;
			const tref a = tau::trim_right_sibling(pair.child(reverse)),
				b = tau::trim_right_sibling(pair.child(!reverse));
			const size_t type = find_ba_type<node>(a);
			if (!type || find_ba_type<node>(b) != type || tau::get(a).find_top(unread)
				|| !tau::get(b).find_top(unread)
				|| !std::ranges::all_of(tau::get(b).select_top(is<node, tau::variable>),
					[&](tref v) { return unread(v) || is_child<node, tau::uconst_name>(v); })
				|| pack_widening_exceeds_type<node>(type, a)
				|| pack_widening_exceeds_type<node>(type, b))
				return 0;
			if (y && (!tau::subtree_equals(y, a) || !tau::subtree_equals(target, b))) return 0;
			y = a, target = b;
			if (op.is(tau::bf_eq)) return eq;
			if (op.is(tau::bf_neq)) return ne;
			if (op.is(tau::bf_lt) || op.is(tau::bf_ngteq)) return reverse ? gt : lt;
			if (op.is(tau::bf_gt) || op.is(tau::bf_nlteq)) return reverse ? lt : gt;
			if (op.is(tau::bf_lteq) || op.is(tau::bf_ngt)) return reverse ? ge : le;
			if (op.is(tau::bf_gteq) || op.is(tau::bf_nlt)) return reverse ? le : ge;
			return 0;
		};
		unsigned a = outcomes(e.args[0]);
		if (!a) return {};
		unsigned b = neg ? 0 : outcomes(e.args[1]);
		if (!neg && a > b) std::swap(a, b);
		const bool all = unread(tau::trim(target)) && tau::get(facts).equals_T();
		if (a == eq && (neg || b == ne)) {
			// A common equality exists exactly for a constant, attainable y.
			// Equality and inequality cover a program at every reading iff
			// y is constant or never takes an attainable value.
			return uniform(y, [&](tref x) {
				const tref f = tau::build_wff_and(facts, tau::build_bf_eq(x, target));
				return all ? tau::_T() : exists(f, reads(f)); }, neg, steps);
		}
		if (!all || neg || !order_is_total<node>(y, target)) return {};
		auto any = [](tref) { return tau::_T(); };
		// Opposite strict and weak bounds separate any two distinct words.
		if ((a == lt && b == ge) || (a == le && b == gt))
			return uniform(y, any, false, steps);
		if (a != le || b != ge || e.op != kind::set_union
			|| width(find_ba_type<node>(y)) < 2 || !pack_ends_order<node>(find_ba_type<node>(y))) return {};
		// Two weak bounds separate them iff there is an integer strictly
		// between them. Consecutive words share either floor(y/2) or
		// ceil(y/2). The latter sum fits even for the greatest word.
		const size_t type = find_ba_type<node>(y);
		const tref one = mask(type, width(type), 0);
		const tref half = tau::build_bf_shr(y, one);
		const tref up = tau::build_bf_add(half, tau::build_bf_and(y, one));
		auto near = combine(uniform(half, any, false, steps),
			uniform(up, any, false, steps), join);
		const tref d = prediction(find_ba_type<node>(y));
		near.game = text(tau::build_wff_or(tau::build_bf_eq(y, d), tau::build_wff_and(
			tau::build_bf_neq(d, build_bf_t_type<node>(find_ba_type<node>(y))),
			tau::build_bf_eq(y, tau::build_bf_add(d, one)))), steps);
		return near;
	};
	// A complemented text excludes a program iff one reading accepts
	// every path. For a union of two texts every pair of paths must
	// fit a common side at each reading (otherwise take a path missing
	// each side). In that case use a second path as the class label.
	auto classes = [&](const set& e, tref facts) -> std::optional<closed> {
		if (auto direct = by_comparison(e, facts)) return direct;
		const bool neg = e.op == kind::complement;
		if ((!neg && e.op != kind::set_union) || e.args[0].op != kind::literal
			|| (!neg && e.args[1].op != kind::literal)) return {};
		const tref a = body(e.args[0].spec), b = neg ? a : body(e.args[1].spec);
		if (!a || !b) return {};
		const bool steps = !fixed(a) || !fixed(b);
		const fresh_name_scope<node> names({ a, b, facts });
		auto fresh = [](tref v) { return tau::build_variable(find_ba_type<node>(v)); };
		subtree_map<node, tref> path, other;
		trefs columns, labels, keys;
		for (tref x : { a, b }) {
			for (tref v : tau::get(x).select_top(is_child<node, tau::io_var>))
				if (!unread(v) && !path.contains(v)) {
					columns.push_back(v);
					path.emplace(v, fresh(v));
				}
			// A key can be a part of a mixed product, on either side.
			for (tref y : tau::get(x).select_top([&](tref n) {
				const auto& t = tau::get(n);
				return t.is(tau::bf) && t.find_top(is_child<node, tau::io_var>)
					&& std::ranges::all_of(t.select_top(is<node, tau::variable>), [&](tref v) {
						return (is_child<node, tau::io_var>(v) && !unread(v))
							|| is_child<node, tau::uconst_name>(v); })
					&& !pack_widening_exceeds_type<node>(find_ba_type<node>(n), n); }))
				if (!subtree_vec_contains<node>(keys, y)) keys.push_back(tau::trim_right_sibling(y));
			if (neg) break;
		}
		auto next = [&](tref x) { return rewriter::replace<node>(x, path); };
		tref f = tau::build_wff_and(facts, a);
		if (neg) labels = reads(f);
		else {
			const tref pair = tau::build_wff_imply(facts, tau::build_wff_or(
				tau::build_wff_and(a, next(a)), tau::build_wff_and(b, next(b))));
			f = without_quantifiers<node>(tau::build_wff_all_many(reads(pair), pair));
			if (!f) return {};
			if (tau::get(f).equals_T() || tau::get(f).equals_F())
				return closed{ set::literal(f) };
			for (tref v : columns) {
				labels.push_back(path.at(v));
				path.at(v) = fresh(v);
			}
		}
		trefs others;
		for (tref v : labels) others.push_back(other.emplace(v, fresh(v)).first->second);
		const tref g = rewriter::replace<node>(f, other);
		// Given f(p,s) and f(q,t), does q also fit s exactly when
		// the keys agree? Without a key, three corners of the rectangle
		// must imply the fourth. This is precisely disjoint or equal
		// classes, including when some paths have no class at all.
		const tref both = tau::build_wff_and(f, next(g)), h = next(f);
		auto impossible = [&](tref x) {
			const auto answer = is_non_temp_nso_unsat<node>(tau::build_wff_and(both, x));
			return answer.has_value() && answer.value();
		};
		tref equal = tau::_T();
		for (tref y : keys) equal = tau::build_wff_and(equal, tau::build_bf_eq(y, next(y)));
		const bool keyed = impossible(tau::build_wff_xor(h, equal));
		if (!keyed && !impossible(tau::build_wff_and(h, tau::build_wff_neg(g)))) return {};
		const tref covered = exists(f, labels);
		for (tref v : labels) other.at(v) = tau::trim(prediction(find_ba_type<node>(v)));
		const tref picked = rewriter::replace<node>(f, other);
		if (keyed) return one_class(covered, picked, neg, keys, std::identity{}, steps);
		// Finite classes need no guessed name even without a key in
		// the text. Their least accepting tuples are distinct.
		tref less = tau::_F();
		keys.clear();
		for (size_t j = 0; j < labels.size(); ++j) {
			const tref x = tau::get(tau::bf, labels[j]), y = tau::get(tau::bf, others[j]);
			if (!width(find_ba_type<node>(x)))
				return one_class(covered, picked, neg, { x }, std::identity{}, steps);
			keys.push_back(x);
			less = tau::build_wff_or(tau::build_bf_lt(y, x),
				tau::build_wff_and(tau::build_bf_eq(x, y), less));
		}
		const tref least = tau::build_wff_and(f, tau::build_wff_neg(
			tau::build_wff_ex_many(others, tau::build_wff_and(g, less))));
		return one_class(covered, picked, neg, keys, [&](tref bit) {
			return exists(tau::build_wff_and(least, bit), labels); }, steps);
	};
	// Intersect the readings satisfying facts. A predicate on the prefix alone
	// partitions even an infinite domain into two parts. Keep the joint condition
	// until the last use of the sample, including constraints on free constants.
	// The other operands of the meets around a set can rule out a side of it.
	struct rest { const set* other; const rest* outer; };
	size_t ruled_out = 0;
	// @p words are the samples of the set and of @p facts, @p some says that
	// there is a reading at all.
	auto close = [&](const auto& self, const set& e, tref facts, tref some,
		trefs words, const rest* beside) -> result<closed>
	{
		result<closed> r;
		// Universal closure distributes over meets, including conjunctions
		// of statements. In particular independent words need no product.
		if (e.op == kind::literal && tau::get(e.spec).child_is(tau::wff_and)
			&& tau::get(e.spec)[0].children_size() == 2) {
			const auto& both = tau::get(e.spec)[0];
			return self(self, set::intersection(set::literal(both.first()),
				set::literal(both.second())), facts, beside);
		}
		if (e.op == kind::intersection) {
			// One side without a program settles it, whatever the other one is.
			const rest first{ &e.args[1], beside }, second{ &e.args[0], beside };
			auto a = self(self, e.args[0], facts, &first);
			if (a.has_value() && empty(a.value().positive())) return a;
			auto b = self(self, e.args[1], facts, &second);
			if (!b.has_value() || empty(b.value().positive())) return b;
			if (!a.has_value()) return a;
			return r.with_value(combine(std::move(a.value()), std::move(b.value()), meet));
		}
		// The fixed operands of a union can be taken outside the intersection.
		// Moving the others outside too would demand a single winning side.
		if (e.op == kind::set_union) {
			std::optional<set> known, open;
			auto gather = [&](const auto& more, const set& x) -> void {
				if (x.op == kind::set_union) {
					for (const set& y : x.args) more(more, y);
					return;
				}
				auto& to = program_set_detail::visit_literals(x, [&](tref f, bool) {
					return !tau::get(f).find_top(unread); }) ? known : open;
				to = to ? set::set_union(std::move(*to), x) : x;
			};
			gather(gather, e);
			if (known && open) {
				TAU_TRY(auto other, self(self, *open, facts, beside));
				return r.with_value(combine({ std::move(*known) }, std::move(other), join));
			}
		}
		// In particular a common requirement beside two bounds must not
		// force a separate choice of side for each value of the bound.
		if ((e.op == kind::set_union || e.op == kind::symmetric_difference)
			&& e.args[0].op == kind::literal && e.args[1].op == kind::literal) {
			auto parts = [](tref f) {
				trefs out;
				visit_written_clauses<node>(f, true, [&](tref c, bool always, const auto&) {
					out.push_back(always ? tau::build_wff_always(c) : tau::trim_right_sibling(c));
					return true;
				});
				return out;
			};
			trefs left = parts(e.args[0].spec), right = parts(e.args[1].spec), shared;
			std::erase_if(left, [&](tref f) {
				if (!subtree_vec_contains<node>(right, f)) return false;
				shared.push_back(f);
				return true;
			});
			if (!shared.empty()) {
				std::erase_if(right, [&](tref f) { return subtree_vec_contains<node>(shared, f); });
				auto op = e.op == kind::set_union ? set::set_union : set::symmetric_difference;
				return self(self, set::intersection(set::literal(build_wff_and<node>(shared)),
					reduce(reduce, op(set::literal(build_wff_and<node>(left)),
						set::literal(build_wff_and<node>(right))))), facts, beside);
			}
		}
		tref sample = nullptr, test = nullptr;
		program_set_detail::visit_literals(e, [&](tref f, bool) {
			if (!sample) sample = tau::get(f).find_top(unread);
			if (sample) test = tau::get(f).find_top([&](tref a) {
				return is_read_comparison<node>(a) && tau::get(a).find_top(unread)
					&& !has_division<node>(a) && !holds_partial_cast<node>(a)
					&& std::ranges::all_of(tau::get(a).select_top(is<node, tau::variable>),
						[&](tref v) { return unread(v) || is_child<node, tau::uconst_name>(v); });
			});
			return !test;
		});
		if (!sample) {
			if (full(e) || tau::get(some).equals_T()) return r.with_value(closed{ e });
			if (e.op == kind::literal)
				return r.with_value(closed{ set::literal(tau::build_wff_imply(some, e.spec)) });
			return r.with_value(closed{ set::set_union(set::literal(tau::build_wff_neg(some)), e) });
		}
		// Universal path, step and value quantifiers commute. Let the usual
		// quantifier elimination do the intersection at once where it can.
		if (e.op == kind::literal) {
			const bool always = tau::get(e.spec).child_is(tau::wff_always);
			const tref body = always ? tau::trim2(e.spec) : e.spec;
			if (!goal_body_nests_temporal<node>(body)) {
				const tref f = tau::build_wff_imply(facts, body);
				if (const tref x = for_every_value<node>(f, reads(f)))
					return r.with_value(closed{ set::literal(always ? tau::build_wff_always(x) : x) });
			}
		}
		auto put = [&](const subtree_map<node, tref>& change) {
			return program_set_detail::map_literals<node>(e, [&](tref f) {
				return result<tref>{}.with_value(tau::reget(rewriter::replace<node>(f, change)));
			});
		};
		auto branch = [&](tref what, tref value, tref given) -> result<closed> {
			result<closed> r;
			TAU_TRY(auto part, put({ { what, value } }));
			return self(self, reduce(reduce, std::move(part)), given, beside);
		};
		// Three bits have more readings than the first cuts and the question after them.
		const bool bits = words.size() > 2 && std::ranges::all_of(words, [&](tref v) {
			return width(find_ba_type<node>(v)) == 1; });
		if (test && !bits) {
			TAU_TRY(auto a, branch(test, tau::_F(),
				tau::build_wff_and(facts, tau::build_wff_neg(test))));
			if (empty(a.positive())) return r.with_value(std::move(a));
			TAU_TRY(auto b, branch(test, tau::_T(), tau::build_wff_and(facts, test)));
			return r.with_value(combine(std::move(a), std::move(b), meet));
		}
		// Leave out each side that no program of the rest of the meet can
		// be on, at any reading. What is left can have a text of its own, which
		// a choice by classes has not.
		if (beside && e.op == kind::set_union) {
			auto tied = [&](const set& x) {
				std::set<size_t> names;
				program_set_detail::visit_literals(x, [&](tref f, bool) {
					for (tref v : tau::get(f).select_top(is<node, tau::variable>))
						if (tau::get(v).is_output_variable() || is_child<node, tau::uconst_name>(v)
							|| (unread(v) && !tau::get(facts).equals_T()))
							names.insert(get_var_name_sid<node>(v));
					return true;
				});
				return names;
			};
			// An operand that no output or constant ties to the union rules out
			// none, nor does a common skipped input where nothing is known of it.
			set others = set::literal(facts);
			auto names = tied(meet(e, others));
			std::vector<const set*> apart, sides;
			for (const rest* x = beside; x; x = x->outer) apart.push_back(x->other);
			while (std::erase_if(apart, [&](const set* x) {
				auto more = tied(*x);
				if (std::ranges::none_of(more, [&](size_t n) { return names.contains(n); })) return false;
				names.merge(more);
				others = meet(std::move(others), *x);
				return true;
			})) sides = { &e };
			std::optional<set> left;
			bool all = true;
			while (!sides.empty()) {
				const set& x = *sides.back();
				sides.pop_back();
				if (x.op == kind::set_union) {
					for (const set& y : x.args) sides.push_back(&y);
					continue;
				}
				const auto both = at_some_reading<node>(meet(others, x), ask);
				const auto possible = both.has_value()
					? api<node>::program_set_realizable(both.value()) : result<bool>{};
				if (possible.has_value() && !possible.value()) all = false;
				else left = left ? set::set_union(x, std::move(*left)) : x;
			}
			if (!all) {
				++ruled_out;
				return self(self, left ? *left : set::literal(tau::_F()), facts, beside);
			}
		}
		if (!bits)
			if (auto x = classes(e, facts)) return r.with_value(std::move(*x));
		if (e.op != kind::literal)
			if (auto fewer = program_set_detail::with_fewer_literals(e))
				return self(self, nnf_program_set(*fewer), facts, beside);

		// A union also distributes if no program can require opposite
		// sides at two readings. Only the skipped coordinates vary.
		if (e.op == kind::set_union) {
			auto only = [&](size_t j) {
				return at_some_reading<node>(meet(set::literal(facts),
					meet(e.args[j], set::complement(e.args[1 - j]))), ask, j != 0);
			};
			TAU_TRY(auto left, only(0));
			TAU_TRY(auto right, only(1));
			const auto switches = api<node>::program_set_realizable(
				meet(std::move(left), std::move(right)));
			if (switches.has_value() && !switches.value()) {
				auto a = self(self, e.args[0], facts, beside),
					b = self(self, e.args[1], facts, beside);
				if (a.has_value() && b.has_value())
					return r.with_value(combine(std::move(a.value()), std::move(b.value()), join));
			}
		}

		// A cut fixes the finite coordinates together. Close everything
		// that remains by the same rule, even a class without bits.
		const auto unbounded = [&](tref v) { return !width(find_ba_type<node>(v)); };
		if (e.op == kind::literal && std::ranges::all_of(words, unbounded)) {
			const tref f = tau::build_wff_imply(facts, e.spec);
			return r.with_value(closed{ set::literal(tau::build_wff_all_many(words, f)) });
		}
		std::erase_if(words, unbounded);

		// Meet equal-sized blocks first. Never choose a side of a union
		// here, or distribute the meet into a product of alternatives.
		std::vector<std::optional<closed>> blocks;
		auto add = [&](const subtree_map<node, tref>& values) -> result<void> {
			result<void> r;
			const tref guard = tau::reget(rewriter::replace<node>(facts, values));
			if (tau::get(guard).equals_F()) return r.with_value();
			TAU_TRY(auto at, put(values));
			TAU_TRY(auto part, self(self, reduce(reduce, std::move(at)), guard, nullptr));
			if (full(part.positive())) return r.with_value();
			size_t i = 0;
			while (i < blocks.size() && blocks[i]) {
				part = combine(std::move(*blocks[i]), std::move(part), meet);
				blocks[i++].reset();
			}
			if (i == blocks.size()) blocks.emplace_back();
			blocks[i] = std::move(part);
			return r.with_value();
		};
		auto upper = [&] {
			closed u{ set::literal(tau::_T()) };
			for (const auto& b : blocks) if (b) u = combine(*b, std::move(u), meet);
			return u;
		};
		if (!words.empty()) {
			// Cheap first cuts, often conclusive for masks and bounds.
			for (bool top : { false, true }) {
				subtree_map<node, tref> values;
				for (tref v : words) {
					const size_t type = find_ba_type<node>(v);
					values.emplace(tau::get(tau::bf, v), top
						? build_bf_t_type<node>(type) : build_bf_f_type<node>(type));
				}
				TAU_TRY_VOID(add(values));
				if (empty(upper().positive())) return r.with_value(closed{ set::literal(tau::_F()) });
			}
			if (words.size() == 1 && width(find_ba_type<node>(words.front())) == 1)
				return r.with_value(upper());
		}

		// U contains the required intersection. Seek a program of U
		// outside the offer at ONE reading S satisfying facts.
		TAU_TRY(auto outside, at_some_reading<node>(
			set::intersection(set::literal(facts), set::complement(e)), ask));
		for (;;) {
			poll_limits();
			closed u = upper();
			if (empty(u.positive())) return r.with_value(std::move(u));
			const set bad = meet(u.positive(), outside);
			TAU_TRY(const bool more, api<node>::program_set_realizable(bad));
			if (!more) return r.with_value(std::move(u));
			if (words.empty()) return r.with_error(code::solver_error,
				"no finite word projection for this skipped input",
				{{label::value, TAU_TO_STR(sample)}});

			// A yes keeps the zero half. Only a proved no permits the
			// one half. Keep the entire prefix, across word boundaries.
			tref prefix = tau::_T();
			subtree_map<node, tref> values;
			for (tref v : words) {
				const size_t type = find_ba_type<node>(v), n = width(type);
				const tref s = skipped_parameter<node>(v);
				std::string digits(n, '0');
				for (size_t j = 0; j < n; ++j) {
					poll_limits();
					const tref bit = mask(type, n, n - j - 1);
					const tref zero = tau::build_bf_eq_0(tau::build_bf_and(s, bit));
					const tref trial = tau::build_wff_and(prefix, zero);
					TAU_TRY(const bool keep, api<node>::program_set_realizable(
						meet(set::literal(trial), bad)));
					if (!keep) digits[j] = '1';
					prefix = keep ? trial : tau::build_wff_and(prefix, tau::build_wff_neg(zero));
				}
				const tref value = n > 1 ? pack_modular_constant<node>(type, digits)
					: digits[0] == '0' ? build_bf_f_type<node>(type) : build_bf_t_type<node>(type);
				values.emplace(tau::get(tau::bf, v), value);
			}
			// Only S is fixed. With this entire guarded reading in U,
			// no program can witness this tuple again.
			TAU_TRY_VOID(add(values));
		}
	};
	// The same rest can be reached by several tests, and is closed once: for every
	// meet it stands in, or where that ruled out a side of it, for this one.
	std::map<std::vector<const void*>, closed> done;
	auto project = [&](const auto& self, const set& e, tref facts, const rest* beside)
		-> result<closed>
	{
		result<closed> r;
		poll_limits();
		// One coordinate per stream and date, also for a word which
		// occurs only in a condition. Parameters of the offer stay free.
		trefs words, spent;
		auto collect = [&](tref f, trefs& to) {
			for (tref v : reads(f)) if (!subtree_vec_contains<node>(words, v)
				&& !subtree_vec_contains<node>(to, v)) to.push_back(v);
			return true;
		};
		program_set_detail::visit_literals(e, [&](tref f, bool) { return collect(f, words); });
		// A sample that is left in the condition alone needs no value.
		collect(facts, spent);
		auto without = [](const trefs& vars, tref f) {
			return vars.empty() ? f : without_quantifiers<node>(tau::build_wff_ex_many(vars, f)); };
		if (const tref x = without(spent, facts)) facts = x;
		else words.insert(words.end(), spent.begin(), spent.end());
		const trefs left = reads(facts);
		const tref known = without(left, facts),
			some = known ? known : tau::build_wff_ex_many(left, facts);
		if (tau::get(some).equals_F()) return r.with_value(closed{ set::literal(tau::_T()) });
		std::vector<const void*> key{ facts };
		auto spell = [&](const auto& more, const set& x) -> void {
			key.push_back(reinterpret_cast<const void*>(static_cast<uintptr_t>(x.op)));
			key.push_back(x.spec);
			for (const set& y : x.args) more(more, y);
		};
		spell(spell, e);
		if (const auto it = done.find(key); it != done.end()) return r.with_value(it->second);
		const size_t before = ruled_out, own = key.size();
		for (const rest* x = beside; x; x = x->outer) spell(spell, *x->other);
		if (const auto it = done.find(key); beside && it != done.end()) {
			++ruled_out;
			return r.with_value(it->second);
		}
		TAU_TRY(auto all, close(self, e, facts, some, std::move(words), beside));
		if (before == ruled_out) key.resize(own);
		done.emplace(std::move(key), all);
		return r.with_value(std::move(all));
	};
	return project(project, reduce(reduce, nnf_program_set(whole)), tau::_T(), nullptr);
}

template <NodeType node>
struct interpreter<node>::update_from_here {
	closed_readings<node> programs;
	std::optional<typename unplayed_steps<node>::unknown_sample> on{};
	// Keep the original offer for the reason if no program fits.
	bool has_skips = false;
};

/** @internal @copydoc interpreter::with_steps_before_ @endinternal */
template <NodeType node>
auto interpreter<node>::with_steps_before_(const program_set_expr<node>& update) const
	-> result<update_from_here>
{
	using set = program_set_expr<node>;
	using steps = unplayed_steps<node>;
	result<update_from_here> r;
	const text_of_its_own_scope alone;
	const assignment<node> chosen = chosen_constants();
	auto known = [&](tref f) { return read_chosen_constants<node>(f, chosen); };
	auto each = [](const set& e, const auto& change) {
		return program_set_detail::map_literals<node>(e, [&](tref f) {
			return result<tref>{}.with_value(change(f)); }); };
	for (bool each_step = false; ; each_step = true) {
		auto ask = steps_before_();
		ask.each_step = each_step;
		tref single = nullptr;
		TAU_TRY(auto here, each(update, [&](tref f) {
			single = ask.fixed_values(steps::at_first_step(f));
			return ask.with_samples(single); }));
		if (ask.one_for_many ? ask.has_skips : ask.shared) continue;
		update_from_here x;
		x.has_skips = ask.has_skips;
		if (!x.has_skips && ask.samples.empty()) {
			// The rules of a single text read the played window step by step. A goal
			// can be met by it already, so it has the values.
			if (update.op == set::kind::literal) {
				trefs parts;
				subtree_map<node, tref> goals;
				::idni::tau_lang::gather_top_conjuncts<node>(single, parts);
				for (tref p : parts) if (!tau::get(p).child_is(tau::wff_always)
					|| goal_body_nests_temporal<node>(tau::trim2(p)))
						goals.emplace(p, ask.with_samples(p));
				here.spec = goals.empty() ? single
					: tau::reget(rewriter::replace<node>(single, goals));
			}
			x.programs.value = std::move(here);
			return r.with_value(std::move(x));
		}
		TAU_TRY(here, each(here, known));
		if (x.has_skips) {
			TAU_TRY(x.programs, for_every_unread_set<node>(here, ask));
		} else x.programs.value = std::move(here);
		if (ask.samples.empty()) return r.with_value(std::move(x));
		const auto& programs = x.programs.positive();
		if (programs.op == set::kind::literal && !x.programs.game)
			x.on = clocks_change_with<node>(programs.spec, ask);
		if (!x.on) {
			// A miss on the right needs just one reading. On the left
			// the game's private choices are existential in nonemptiness.
			if (x.has_skips) {
				TAU_TRY(here, at_some_reading<node>(here, ask));
			}
			TAU_TRY(x.on, hangs_on_a_sample<node>(programs,
				x.has_skips ? here : programs, ask));
		}
		if (x.on) return r.with_value(std::move(x));
		if (ask.one_for_many) continue;
		subtree_map<node, tref> any;
		for (const auto& s : ask.samples)
			any.emplace(s.value, build_bf_f_type<node>(find_ba_type<node>(s.value)));
		for (auto* form : { &x.programs.value, &x.programs.game }) if (*form) {
			TAU_TRY(**form, each(**form, [&](tref f) { return rewriter::replace<node>(f, any); }));
		}
		return r.with_value(std::move(x));
	}
}

template <NodeType node>
bool interpreter<node>::settles_missing_reads_(tref update) const {
	using tau = tree<node>;
	const int_t oldest = oldest_kept_step();
	// There is no proof for the whole update here. A sample has to be held by the player.
	auto is_dropped = [&](tref v, int_t j) {
		if (is_io_initial<node>(v)) return false;
		const int_t at = time_point + j - get_io_var_shift<node>(v);
		const std::string& name = get_var_name<node>(v);
		if (at < 0 || at >= oldest || is_reserved_stream_name(name))
			return false;
		size_t tid = tau::get(v).get_ba_type();
		if (!tid) tid = ctx.type_of(v);
		return !memory.contains(stream_at_step<node>(
			name, tid, tau::get(v).is_input_variable(), at));
	};
	const step_missing missing([&is_dropped,
		none = missing_in_update_at(time_point, true)](tref v, int_t j)
	{ return none(v, j) || is_dropped(v, j); }, time_point);
	// A fixed step that nobody played is missing at every step of the update.
	const bool looks_back = get_deepest_lookback<node>(update);
	if (!looks_back && !any_read<node>(update, [&](tref v) {
		return is_io_initial<node>(v) && missing(v, 0); })) return true;
	// A revision with no earlier samples starts as a new specification.
	// A revision reading the run's past must keep those reads relative.
	auto starts_here = [&] {
		if (!time_point) return true;
		if (holds_past_operator<node>(update)) return false;
		for (tref v : tau::get(update).select_top(is_child<node, tau::io_var>)) {
			if (is_io_initial<node>(v)) continue;
			for (int_t j = 0, k = get_io_var_shift<node>(v); j < k; ++j)
				if (!missing(v, j) || is_dropped(v, j)) return false;
		}
		return true;
	};
	if (!ltl_finite_routing() && looks_back && starts_here()
		&& run_program<node>::start(update).has_value()) return true;
	return !first_open_read_(update, missing).read;
}

template <NodeType node>
bool interpreter<node>::is_this_input(tref var) const {
	return get_var_name<node>(var) == "this"
		&& ctx.type_of(var) == get_ba_type_id<node>(tau_type<node>());
}

/** @internal @copydoc interpreter::build_inputs_for_step @endinternal */
template <NodeType node>
result<trefs> interpreter<node>::build_inputs_for_step(
	const int_t t, bool* stream_has_this)
{
	LOG_TRACE << "build_inputs_for_step/t: " << t;
	trefs step_inputs;
	bool has_this_stream = false;
	for (auto& [var, _] : inputs) {
		if (is_this_input(var)) {
			has_this_stream = true;
			continue;
		}
		step_inputs.emplace_back(build_in_var_at_n<node>(
			get_var_name_node<node>(var), t, ctx.type_of(var)));
	}
	LOG_TRACE << "build_inputs_for_step/step_inputs: " << LOG_VAL(step_inputs);
	if (stream_has_this) *stream_has_this = has_this_stream;
	auto reads = provider_->read_set(step_inputs, memory, t);
	if (!reads) return appear_within_lookback(step_inputs);
	// A provider keeps the streams its strategy reads. A stream a
	// quoted update reads before its own step is read at every step
	// too: the update takes it from the run's history.
	if (stream_has_this && !quoted_inputs_.empty())
		for (tref v : step_inputs)
			if (quoted_inputs_.contains(get_var_name<node>(v))
				&& !subtree_vec_contains<node>(*reads, v)) reads->push_back(v);
	return result<trefs>{ std::move(*reads) };
}

template <NodeType node>
static tref asked_from_step(tref fm, const int_t from);

// Two texts of always statements as a revision compares them
// (compared_after_every_past), and what the switch in them obeys, nullptr where
// they have none.
struct compared_texts { tref a, b, past; };

// @p a and @p b, two texts of always statements and goals, written so that a decision
// over traces compares them at every step from @p from on, where a revision takes
// effect, and after every past, also one the run does not reach. `o1[t] = o1[t-1]`
// follows from `o1[t] = 1` along each trace, but after a past with o1 = 0 it asks
// for another value; taken for the same, it was lost to an update that set o1 = 0
// for one step.
//
// Both are asked from a step on that a switch chooses, an output of its own that
// stays on once it is: the steps before it are any past. None of them meets a goal,
// so beside a goal the switch does come. Both also move onto a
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
			&& get_deepest_lookback<node>(fm) == 0;
	};
	if (same_at_every_step(a) && same_at_every_step(b))
		return { a, b, nullptr };
	bool has_goal = false;
	auto each_statement = [&](tref fm, const auto& change, const auto& of_goal) {
		subtree_map<node, tref> changed;
		for (tref s : tau::get(fm).select_top([](tref n) {
			return tau::get(n).child_is(tau::wff_always)
				|| tau::get(n).child_is(tau::wff_sometimes); }))
		{
			const bool goal = tau::get(s).child_is(tau::wff_sometimes);
			has_goal |= goal;
			changed.emplace(s, goal
				? tau::build_wff_sometimes(of_goal(tau::trim2(s)))
				: tau::build_wff_always(change(tau::trim2(s))));
		}
		return changed.empty() ? fm
			: rewriter::replace<node>(fm, changed);
	};
	auto at_their_step = [&](tref body) {
		return pwr_fixed_at_their_step<node>(body, from); };
	auto as_it_is = [](tref body) { return body; };
	a = each_statement(a, at_their_step, as_it_is);
	b = each_statement(b, at_their_step, as_it_is);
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
		} else moved.emplace(v, read_at_step<node>(v, here));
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
	auto while_on = [&](tref body) {
		return tau::build_wff_and(
			is_on(0, relative_time_variable<node>(body)), body);
	};
	auto on_own_clock = [&](tref fm) {
		if (!moved.empty()) fm = rewriter::replace<node>(fm, moved);
		fm = shift_time_constraints<node>(fm, start - from);
		return asked_from_step<node>(each_statement(fm, once_on, while_on), start);
	};
	tref past = tau::build_wff_always(tau::build_wff_or(
		tau::build_wff_ctn_lteq(tau::get(tau::ctnvar, std::string("t")),
			tau::get_num(static_cast<size_t>(start))),
		tau::build_wff_or(tau::build_wff_neg(is_on(1, "t")),
			is_on(0, "t"))));
	if (has_goal) past = tau::build_wff_and(past,
		tau::build_wff_sometimes(is_on(0, "t")));
	return { on_own_clock(a), on_own_clock(b), past };
}

// @p f at step @p t: each io variable read through a shift back from it, and
// each time constraint decided there.
template <NodeType node>
result<tref> update_to_time_point(tref f, const int_t t) {
	using tau = tree<node>;
	result<tref> r;
	auto io_vars = tau::get(f).select_top(is_child<node, tau::io_var>);
	TAU_TRY(tref updated, fm_at_time_point<node>(f, io_vars, t));
	return r.with_value(constraints_at<node>(updated, t));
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

// The quotations handed to u, including a next update in an update.
template <NodeType node>
static bool any_quoted_update(tref fm, const auto& test) {
	using tau = tree<node>;
	auto is_u = [](tref n) {
		const tau& t = tau::get(n);
		return t.is(tau::variable) && t.child_is(tau::io_var)
			&& io_var_direction<node>(t.child(0)) == 2
			&& get_var_name<node>(n) == "u";
	};
	for (tref a : tau::get(fm).select_all(is_atomic_fm<node>)) {
		if (!tau::get(a).find_top(is_u)) continue;
		for (tref b : tau::get(a).select_all([](tref n) {
			const auto& t = tau::get(n);
			return t.is(tau::bf) && t.has_child()
				&& tau::get(tau::trim(n)).is_ba_constant(); }))
		{
			tref main = unpack_tau_constant<node>(b);
			if (main && (test(main) || any_quoted_update<node>(main, test))) return true;
		}
	}
	return false;
}

// A quote for u reads the run before the update at a negative position and where its
// first steps look back. Sample that input even if no player needs it yet. No step is
// asked for that the update does not come to, as step -1 in `[t > 0] -> o1[t] = i1[t-1]`.
// Over infinite traces a star in a quote means the plain read that covers it, and is gone
// here (strip_covered_weak_lookbacks); over finite ones it asks for none.
template <NodeType node>
void quoted_update_input_reads(tref fm, trefs& reads) {
	using tau = tree<node>;
	auto is_input = [](tref n) {
		const tau& t = tau::get(n);
		return t.is(tau::variable) && t.child_is(tau::io_var)
			&& io_var_direction<node>(t.child(0)) == 1 && t.get_ba_type() != 0
			&& get_var_name<node>(n) != "this";
	};
	auto add = [&](tref part, const auto& is_before) {
		for (tref v : tau::get(part).select_all(is_input))
			if (is_before(v)) reads.push_back(v);
	};
	const use_hooks_guard<node> hooks_on(true);
	any_quoted_update<node>(fm, [&](tref main) {
		add(main, [](tref v) {
			return is_io_initial<node>(v) && get_io_time_point<node>(v) < 0; });
		// each operand of -, &&& and ||| begins at step 0 of the update
		for (tref whole : tau::get(main).select_top([](tref n) {
			const tref o = op_of<node>(n);
			return o && !is_semantic_operator<node>(o); }))
			at_steps_looking_back<node>(whole, 0, [&](tref part, int_t step, int_t) {
				add(constraints_at<node>(part, step), [&](tref v) {
					return !is_io_initial<node>(v) && !is_weak_read<node>(v)
						&& step + steps_ahead<node>(v) < 0; });
				return false;
			}, false);
		return false;
	});
}

// After the guards, only an unbounded moving application needs a
// whole map. Its witness is valid for play. A quotation can be met
// with another set, so that witness cannot stand for its members.
template <NodeType node>
static std::string operator_quote_refusal(tref fm, const second_order::chosen_hemis& maps) {
	if (maps.empty()) return {};
	auto reads_this = [](tref body) {
		return any_read<node>(body, [](tref v) { return get_var_name<node>(v) == "this"; });
	};
	if (!reads_this(fm) && !any_quoted_update<node>(fm, reads_this)) return {};
	return "this cannot quote the moving argument of the operator <" + maps.begin()->first
		+ ">. Give the argument a finite equality guard or use a finite domain";
}

// The past operators in @p fm with no other temporal operator inside. The value of one with
// such an operator at a step before the one a revision reads from depends on that step.
template <NodeType node>
static trefs past_operators_to_carry(tref fm) {
	using tau = tree<node>;
	trefs ops = tau::get(fm).select_all(is_child_past_quantifier<node>);
	std::erase_if(ops, has_future_op<node>);
	// one is the same whatever stands beside it
	for (tref& op : ops) op = tau::trim_right_sibling(op);
	return ops;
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
		// the first step from which on every time constraint says the same
		const int_t settled = fm ? last_constraint_change<node>(fm) + 1 : 0;
		first_steps_until_ = settled == 0
			|| realizability_has_game_operators<node>(fm) ? 0
				: run_reach(settled, std::max<int_t>(1, lookback));
		if (first_steps_until_ > unasked_steps) first_steps_until_ = 0;
	}
	if (fm) {
		trefs reads;
		quoted_update_input_reads<node>(fm, reads);
		for (tref v : reads) quoted_inputs_.insert(get_var_name<node>(v));
	}
}

// Implication with arithmetic and lookbacks can take arbitrarily long.
// Only the syntactic implication is used to skip such a revision.
template <NodeType node>
static bool pwr_contains_arith_content(tref f) {
	return tree<node>::get(f).find_top([](tref t) {
		return pack_type_has_arith_ops<node>(
			tree<node>::get(t).get_ba_type());
	}) != nullptr;
}

// Implication and revision read the same split of a running clause.
// Each attempt can free a rule at a named step, keeping its goals beside it.
template <NodeType node>
struct pwr_alternative {
	tref clause;
	trefs goals = {};
	tref always = pwr_always_part<node>(clause, &goals);
	tref body = nullptr, whole = nullptr;

	tref with_goals(tref base) const {
		return goals.empty() ? base
			: build_wff_and<node>(base, build_wff_and<node>(goals));
	}
};

template <NodeType node>
result<bool> pwr_rules_keep(std::span<const pwr_alternative<node>> alts, tref clause,
	const int_t start, const int_t played_from);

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

// The witness for @p st at step @p j, counting from step @p start:
// its streams at step j and its time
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
	// A counterexample to G A is a witness of F !A. Keep G A itself as
	// the key, including any fixed reads the revision will substitute.
	if (tau::get(st).child_is(tau::wff_always))
		body = tau::build_wff_neg(body);
	trefs visible;
	for (tref v : tau::get(body).select_top(is_child<node, tau::io_var>))
		if (!is_program_set_stream(get_var_name<node>(v)))
			visible.push_back(v);
	if (get_max_shift<node>(visible) > j) return nullptr;
	// the time constraints first: a read that one of them rules out at
	// step j is gone, and is not taken for a value never played
	{
		use_hooks_guard<node> hooks_on(true);
		body = constraints_at<node>(body, j);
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

template <NodeType node>
std::vector<std::pair<tref, int_t>> interpreter<node>::running_statements() const
{
	std::vector<std::pair<tref, int_t>> all;
	const game_players<node> games(provider_);
	for (const auto& part : games.parts())
		if (part && part->spec) visit_top_conjuncts<node>(part->spec->get(),
			[&](tref c) { all.emplace_back(c, part->read_from); });
	return all;
}

template <NodeType node>
std::vector<std::pair<tref, int_t>> interpreter<node>::running_goals(
	const std::vector<std::pair<tref, int_t>>& statements) const
{
	std::vector<std::pair<tref, int_t>> goals;
	auto add = [&](tref st, int_t start) {
		const auto g = std::pair{ st, start };
		if (std::ranges::find(goals, g) == goals.end()) goals.push_back(g);
	};
	// A witness of F A settles the choice. A witness of !A for G A
	// settles just the side that asks for it.
	for (const auto& [c, start] : statements) {
		const bool choice = !revision_by_rule && tau::get(c).child_is(tau::wff_or);
		for (tref side : get_dnf_wff_clauses<node>(c)) {
			if (tau::get(side).child_is(tau::wff_sometimes)) add(side, start);
			if (!choice) continue;
			for (tref st : get_cnf_wff_clauses<node>(side))
				if (tau::get(st).child_is(tau::wff_always)
					&& !goal_body_nests_temporal<node>(tau::trim2(st)))
						add(tau::trim_right_sibling(st), start);
		}
	}
	return goals;
}

template <NodeType node>
void interpreter<node>::sync_goal_records() {
	std::vector<goal_record> kept;
	const auto statements = running_statements();
	for (const auto& running : running_goals(statements)) {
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
	for (goal_record& g : goal_records_) if (g.by && !g.met
		&& std::ranges::find(statements, std::pair{ tref(g.by->get()), g.by_start })
			!= statements.end()) kept.push_back(std::move(g));
	goal_records_ = std::move(kept);
}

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

template <NodeType node>
bool interpreter<node>::goal_fulfilled(tref st, int_t start) const {
	for (const goal_record& g : goal_records_)
		if (g.met && g.goal && g.goal->get() == st && g.start == start)
			return true;
	return false;
}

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
			if (tau::get(g.goal->get()).child_is(tau::wff_sometimes))
				LOG_DEBUG << "Goal met by step " << j << ": "
					<< LOG_FM(g.goal->get());
		} else g.waiting = std::move(still);
	}
}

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

// A choice down to one rule can change sides only if the update rules
// that one out (revise_ways). Normalization can put the same conjuncts,
// e.g. the definition of u, in every side. Leave them in the running
// specification, outside the group of outputs that can change sides.
template <NodeType node>
static rule_ways ways_of_decided_choice(tref live, const trefs& broken, int_t start) {
	std::vector<trefs> sides{ clauses_of_specification<node>(live) };
	for (tref side : broken) sides.push_back(clauses_of_specification<node>(side));
	// The number of successive sides from the first that contain a clause.
	subtree_map<node, size_t> count;
	for (size_t i = 0; i < sides.size(); ++i)
		for (tref c : sides[i])
			if (count[c] == i) ++count[c];
	rule_ways choice;
	choice.from = start;
	for (trefs& side : sides) {
		std::erase_if(side, [&](tref c) { return count[c] == sides.size(); });
		if (!choice.ways.empty()) choice.broken.insert(choice.ways.size());
		choice.add<node>(build_wff_and<node>(side));
	}
	return choice;
}

template <NodeType node>
std::pair<tref, bool> interpreter<node>::still_asked(tref alt, int_t start,
	std::vector<rule_ways>& ways) const
{
	if (std::ranges::none_of(goal_records_, [](const goal_record& g) {
		return g.met || g.by; })) return { alt, false };
	trefs conjuncts, kept;
	::idni::tau_lang::gather_top_conjuncts<node>(alt, conjuncts);
	bool changed = false, narrowed = false;
	for (tref c : conjuncts) {
		const trefs sides = get_dnf_wff_clauses<node>(c);
		if (std::ranges::any_of(sides, [&](tref g) {
			return tau::get(g).child_is(tau::wff_sometimes)
				&& goal_fulfilled(g, start); }))
		{
			LOG_DEBUG << "Goal already met, dropped before the "
				"revision: " << LOG_FM(c);
			changed = true;
			continue;
		}
		if (revision_by_rule || sides.size() == 1) {
			kept.push_back(c);
			continue;
		}
		// Compare the very statements the steps saw. Substitution of a
		// single fixed read can change every side of a normalized choice.
		trefs live, broken;
		for (tref side : sides) {
			const bool lost = std::ranges::any_of(get_cnf_wff_clauses<node>(side),
				[&](tref st) { return tau::get(st).child_is(tau::wff_always)
					&& goal_fulfilled(tau::trim_right_sibling(st), start); });
			(lost ? broken : live).push_back(side);
		}
		if (broken.empty() || live.empty()) {
			kept.push_back(c);
			continue;
		}
		changed = narrowed = true;
		kept.push_back(build_wff_or<node>(live));
		if (live.size() == 1)
			ways.push_back(ways_of_decided_choice<node>(live.front(), broken, start));
	}
	for (const goal_record& g : goal_records_) if (g.by && !g.met
		&& g.by_start == start
		&& std::ranges::find(conjuncts, g.by->get()) != conjuncts.end()
		&& std::ranges::find(kept, g.goal->get()) == kept.end())
			kept.push_back(g.goal->get()), changed = true;
	return { changed ? build_wff_and<node>(kept) : alt, narrowed };
}

template <NodeType node>
std::string run_type_conflict(const std::string& name, size_t type, size_t running,
	std::string_view where)
{
	auto type_name = [](size_t t) { return get_ba_type_name<node>(t).value_or("none"); };
	return name + type_name(type) + " in " + std::string(where) + ", "
		+ name + type_name(running) + " in the run";
}

template <NodeType node>
std::string constant_types_text(tref c, size_t running, std::string_view where) {
	const auto [name, type] = uconst_name_and_type<node>(c);
	return run_type_conflict<node>(constant_text<node>(name), type, running, where);
}

template <NodeType node>
result<tref> interpreter<node>::read_input_constants(tref value) {
	using tau = tree<node>;
	result<tref> r;
	if (!value) return r.with_value(value);
	auto it = input_readings_.find(value);
	if (it == input_readings_.end()) {
		// Values supplied directly to step() bypass the stream reader.
		if (tref point = named_point_of<node>(value))
			return named_point_value(point);
		return r.with_value(value);
	}
	const auto& [point, text] = it->second;
	if (point) return r.with_value(point->get());
	// Keep each distinct text for an update just once.
	tref m = unpack_tau_constant<node>(value);
	if (m && std::ranges::none_of(run_input_texts_, [&](const auto& kept) {
		return tau::subtree_equals(kept.first->get(), m)
			&& tau::subtree_equals(kept.second->get(), text->get());
	})) run_input_texts_.emplace_back(tau::geth(m), text);
	return r.with_value(value);
}

template <NodeType node>
trefs interpreter<node>::input_texts_of(tref fm) const {
	using tau = tree<node>;
	if (!fm) return {};
	auto first_text = [&](tref value) -> tref {
		for (const auto& [read, text] : run_input_texts_)
			if (tau::subtree_equals(read->get(), value)) return text->get();
		return nullptr;
	};
	if (tref text = first_text(fm)) return { text };
	// The solver may regroup or reorder a rule. Prefer the latest input
	// with the same comparisons, including multiplicity. A shared
	// constant alone would let an unrelated input decide the order.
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
		if (tref m = unpack_tau_constant<node>(o.value->get()))
			if (tref text = first_text(m)) carried.push_back(text);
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
	// A value chosen now could contradict what the run accepted.
	if (std::ranges::find(constant_order_, key.first)
		!= constant_order_.end())
		return r.with_error(code::unsupported_operation,
			"the named point is an uninterpreted constant the "
			"specification reads, and the run has no value for it",
			{{label::value, TAU_TO_STR(point)}});
	// A qlt input denotes one rational, so its name must have a value.
	return r.with_error(code::invalid_argument,
		"the named point is no uninterpreted constant of the run; a run "
		"reads a named point at the value it has chosen for the constant "
		"of its name",
		{{label::value, TAU_TO_STR(point)}});
}

template <NodeType node>
result<bool> interpreter<node>::check_stream_types(tref typed) const {
	for (tref v : tau::get(typed).select_top(is_child<node, tau::io_var>)) {
		auto r = check_stream_type(get_var_name<node>(v),
			tau::get(v).get_ba_type(), "the update");
		if (!r.has_value()) return r;
	}
	return result<bool>{ true };
}

template <NodeType node>
result<bool> interpreter<node>::check_stream_type(const std::string& name,
	size_t type, std::string_view where) const
{
	result<bool> r;
	// A typed update can arrive without a source parse.
	if (auto it = ctx.layouts.find(dict(name)); it != ctx.layouts.end()
		&& type && !is_untyped<node>(type))
		return r.with_error(code::type_error,
			stream_type_conflict<node>(name, *it->second, { type, type }));
	const size_t running = ctx.type_of(build_canonized_io_var<node>(name));
	if (type == 0 || running == 0 || running == type)
		return r.with_value(true);
	return r.with_error(code::type_error,
		"a stream has another type than the run gives it; annotate "
		"the stream with the run's type",
		{{label::value, run_type_conflict<node>(name, type, running, where)}});
}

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
	for (tref c : constants_of<node>(fm)) {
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
	tref tv = time_variable_of<node>(trefs{ fm });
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
		if (is_fact_of_steps<node>(c))
			c = fixed_step_clause<node>(c).guarded(tv,
				fixed_step_clause<node>::form::lookback);
	}
	return tau::build_wff_always(conjuncts.size() == 1 ? conjuncts.front()
		: build_wff_and<node>(conjuncts));
}

template <NodeType node>
result<bool> interpreter<node>::can_hold_from_here_(tref fm) const {
	using tau = tree<node>;
	// two steps differ in the time constraints only
	result<bool> r;
	std::set<int_t> steps{ static_cast<int_t>(time_point) };
	for (tref c : tau::get(fm).select_top(is<node, tau::constraint>))
		for (int_t s : constraint_changes<node>(c))
			if (std::cmp_greater(s, time_point)) steps.insert(s);
	trefs asked;
	for (const int_t u : steps) {
		tref there = asked_at_step<node>(fm, u);
		if (tau::get(there).equals_F()
			|| std::ranges::any_of(asked, [&](tref a) {
				return tau::subtree_equals(a, there); })) continue;
		asked.push_back(there);
		const int_t at = get_deepest_lookback<node>(there);
		TAU_TRY(tref grounded, tau_lang::update_to_time_point<node>(
			there, at));
		TAU_TRY(const bool yes,
			is_non_temp_nso_satisfiable<node>(grounded));
		if (yes) return r.with_value(true);
	}
	return r.with_value(false);
}

template <NodeType node>
tref interpreter<node>::from_here_(tref fm) const {
	if (!is_always_only<node>(fm)) return nullptr;
	return fixed_steps_as_lookback<node>(fm, time_point,
		[&](tref v) { return played_value_(v); });
}

template <NodeType node>
tref interpreter<node>::played_value_(tref v) const {
	const auto& read = tree<node>::get(v);
	const int_t step = get_io_time_point<node>(v);
	const auto it = memory.find(stream_at_step<node>(get_var_name_node<node>(v),
		read.get_ba_type(), read.is_input_variable(), step));
	return it != memory.end() ? it->second : history_.value(v, step);
}

template <NodeType node>
result<tref> interpreter<node>::typed_in_the_run_(tref update) {
	using tau = tree<node>;
	result<tref> r;
	const trefs streams = tau::get(update).select_top(is_child<node, tau::io_var>);
	if (std::ranges::none_of(streams,
		[](tref v) { return tau::get(v).get_ba_type() == 0; }))
		return r.with_value(update);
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

/** @internal @copydoc interpreter::plan_update @endinternal */
template <NodeType node>
result<typename interpreter<node>::update_plan>
	interpreter<node>::plan_update(tref update, bool verdict_only, tref& over_unread)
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
	TAU_TRY(bool closed, admit_specification<node>(update, specification_use::revision));
	if (!closed) {
		last_update.reason = update_refusal::free_variable;
		return r;
	}
	// The run supplies missing types. An explicit type must agree with it.
	TAU_TRY(update, typed_in_the_run_(update));
	if (!r.merge_take(check_stream_types(update))) return r;
	TAU_TRY(const auto read, with_steps_before_(program_set_expr<node>::literal(update)));
	if (read.on) {
		refuse_missing_read_(r.report(), read.on->text, read.on->on);
		return r;
	}
	if (read.has_skips) over_unread = update;
	// Plan the same intersection whose independence we just proved.
	const tref own = read.programs.value->spec;
	// `G [t >= 2]` has no program, whatever stands beside it.
	if (!ltl_finite_routing() && unplayed_steps<node>::refused_by_clocks(own)) {
		r.warning(revision_input::no_continuation);
		return r;
	}
	if (own != update || any_read<node>(update, is_io_ahead<node>)) {
		{
			use_hooks_guard<node> hooks_off(false);
			TAU_TRY(update, shift_forward_references<node>(own));
		}
		update = reget_canonized<node>(update);
	}
	if (auto why = operator_quote_refusal<node>(update, operators_); !why.empty()) {
		r.warning(why);
		return r;
	}
	// On lifting, the images in the update belong to the run. Check
	// extension before substituting the already chosen values, even
	// for old arguments that no surviving rule of the run mentions.
	TAU_TRY(update, second_order::name_operator_images<node>(update));
	if (second_order::holds_operator_value<node>(update)
		|| (!operators_.empty() && tau::get(update).find_top(is_uconst<node>))) {
		trefs earlier;
		for (const auto& [key, _] : constants_) earlier.push_back(key->get());
		TAU_TRY(update, second_order::operator_domain<node>(update, false, earlier, operators_));
	}
	TAU_TRY(auto readings, division_readings<node>(update));
	const htref read_update = tau::geth(readings.low);
	const assignment<node> bound = chosen_constants();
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
	auto by_game = plan_data_game_update(readings.low, bound, verdict_only);
	if (readings.low != readings.high && !by_game.has_value() && !by_game.has_error()) {
		// The weaker reading can explain a refusal, never replace it.
		const scoped_value rejection(last_update, last_update);
		auto possible = plan_data_game_update(readings.high, bound, true);
		if (possible.has_value()) {
			r.warning("The update is not applied.");
			return r.with_error(code::type_error, readings.why);
		}
		if (possible.has_error()) {
			r.append(std::move(possible).report());
			return r;
		}
	}
	r.append(std::move(by_game).report());
	if (!by_game.has_value()) return r;
	by_game.value().read_update = read_update;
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
	// a past operator asked at the first step alone goes, before that step moves
	update = unplayed_steps<node>::at_first_step(update);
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
	tref before = nullptr;
	tref shifted = on_run_clock<node>(update, time_point, &before);
	if (before) {
		r.warning("the update reads " + get_var_name<node>(before)
			+ " at step " + std::to_string(time_point
				+ get_io_time_point<node>(before))
			+ ", before step 0; no update was performed",
			{{label::value, TAU_TO_STR(before)}});
		last_update.reason = update_refusal::history;
		return r.with_value(nullptr);
	}
	// an update that reduced to F
	if (tau::get(shifted).equals_F()) {
		r.warning("the update reduces to F; no update was performed");
		return r.with_value(nullptr);
	}
	trefs io_vars = tau::get(shifted).select_top(is_child<node, tau::io_var>);
	// Dropped samples have already been checked on the whole text.
	// Fill the remaining gaps from history, preserving live lookbacks.
	subtree_map<node, tref> recorded;
	for (tref v : io_vars) {
		if (!is_io_initial<node>(v)) continue;
		const int_t pos = get_io_time_point<node>(v);
		if (pos >= time_point) continue;
		const tref key = tau::get(tau::bf, v);
		if (memory.contains(key)) continue;
		if (tref x = history_.value(v, pos)) recorded.emplace(key, x);
	}
	if (!recorded.empty()) {
		shifted = rewriter::replace<node>(shifted, recorded);
		io_vars = tau::get(shifted).select_top(
			is_child<node, tau::io_var>);
	}
	for (tref v : io_vars) {
		if (!is_io_initial<node>(v) || get_io_time_point<node>(v) >= time_point
			|| tau::get(v).is_input_variable()
			|| memory.contains(tau::get(tau::bf, v))) continue;
		last_update.reason = update_refusal::history;
		r.warning("the update reads " + get_var_name<node>(v)
			+ " at step " + std::to_string(get_io_time_point<node>(v))
			+ ", a value the run does not have (neither its history "
			"nor its memory holds one); no update was performed",
			{{label::value, TAU_TO_STR(v)}});
		return r.with_value(nullptr);
	}
	TAU_TRY(tref prepared, run_program<node>::normalize(
		conditions_as_statements<node>(rewriter::replace<node>(shifted, memory)), false));
	return r.with_value(prepared);
}

// ── The run a revision reads ─────────────────────────────────────────────────
//
// A specification is anchored at step 0, an update at the step k it takes effect
// at. The game of a revision starts at k, and all past operators with it. Those of
// the update have seen nothing. Those of a running rule go on, so fold_run_history
// reads the steps before k into it. `φ S ψ` holds at a step t >= k when ψ held at
// a step j <= t and φ at every step after j; with h the value of `φ S ψ` at
// k-1,
//   φ S ψ  =  (φ S ψ from k)  ||  (h && (H φ from k))
//   φ T ψ  =  (φ T ψ from k)  &&  (h || (O φ from k))
// where an operator "from k" reads no step before k, as the game plays it.
// An atom that reads a step nobody played is false when it is `=`, `<`,
// `>` or an equation, and true when it negates one (`!=`, and `<=`, `>=` of
// an ordered type). An input that a step of that part did not read did not
// matter to it, so any value says the same there: all atoms read one (sample_at).
// A time constraint is read on the formula's own clock. Each value at a
// played step is constant from k on, even if it is still a formula. Its
// reads are fixed by state_at, and future_at anchors the unplayed suffix
// at k (G a becomes H a && G a). The Boolean and past recurrences combine
// such values only. Thus h itself goes into the identities above, also
// inside another h. No choices of their truth values need to be listed.
// A variable a quantifier binds is one value at every step. A value of
// the body is read with it free and bound again. As before, only closed
// values over future steps are carried into the revised rules. The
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
	// The truth of an atom, with a `!` it can keep, that reads a sample the run
	// does not have, at the step it is read at: T, F or a formula that stands for it;
	// nullptr when it is unknown. For a quantifier over such an atom T and F are bounds
	// alone (between).
	using guess_fn = std::function<tref(tref atom, int_t j)>;

	// @p from: the first step the past operators read; @p first_step: the
	// step the formula is read from, its time constraints counting from
	// step 0; @p oldest_kept: the oldest step the run keeps, a step from 0
	// to it being one it dropped; @p carried: the values the run carried its
	// past operators to; @p guessed: the truth of the atoms that read a sample
	// the run does not have (a way that is not played); without it such an
	// atom takes its edge_value.
	fold_run_history(int_t from, int_t first_step,
		sample_fn read, int_t oldest_kept = 0, carry_fn carried = {},
		guess_fn guessed = {})
		: anchor(from), start(first_step),
		  oldest(oldest_kept), sample(std::move(read)),
		  carry(std::move(carried)), guess(std::move(guessed)) {}

	// @p fm, read from `start` on, with the steps from `anchor` to `start`
	// read into its past operators; nullptr when those steps leave a value
	// it reads unknown. Command limits still throw limit_reached.
	tref operator()(tref fm) {
		check_limits();
		note_binders(fm);
		return folded(fm);
	}

	// The value of @p fm at step @p j < start: T or F, nullptr when
	// unknown, or a formula read at start. A probe cannot carry another
	// open temporal value inside it. A reader retaining the whole
	// formula can use the same anchored continuation as folded().
	tref value_at(tref fm, int_t j, bool probe_only = true) {
		check_limits();
		note_binders(fm);
		const scoped_value probe{ probing, probe_only };
		return at(fm, j);
	}

	// The oldest step the fold read that the run dropped, if any: each
	// value that read one is unknown. dropped_read is the read of that
	// step, for the warning that the revision is not made.
	std::optional<int_t> dropped;
	tref dropped_read = nullptr;
	// The first read of a sample the run does not have that left a value
	// unknown, and the step it falls on; null when none did.
	tref missing_read = nullptr;
	int_t missing_step = 0;
	std::string failure;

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

	static bool is_temporal(size_t nt) {
		return nt == tau::wff_once || nt == tau::wff_historically
			|| is_temporal_op(nt);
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

private:
	const int_t anchor, start, oldest;
	const sample_fn sample;
	const carry_fn carry;
	const guess_fn guess;
	std::map<std::pair<tref, int_t>, tref> at_memo;
	// the steps of a past operator known from `anchor` up to it, and of a
	// future one known from it down to `start` - 1
	std::map<tref, int_t> reach;
	std::map<tref, tref> folded_memo;
	bool probing = false; // value_at
	// the variables a quantifier of the formula read binds. A tree node
	// is shared with its next sibling, so the variable a quantifier names
	// (followed by its body) and the same variable read in the body are
	// different nodes: they are compared as subtrees.
	subtree_set<node> binders;
	void note_binders(tref fm) {
		for (tref q : tau::get(fm).select_all(is_quantifier<node>))
			binders.insert(tau::get(q).first());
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
	static tref past_step(bool since, tref left, tref right, tref prev) {
		tref inner = since ? and3(left, prev) : or3(left, prev);
		return constant(since ? or3(right, inner) : and3(right, inner));
	}
	static tref neg3(tref a) { return a ? neg(a) : nullptr; }

	// The value of @p fm at step j < start, as a formula read at start:
	// T or F when the steps before start settle it, nullptr when unknown.
	tref at(tref fm, int_t j) {
		check_limits();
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
		// a time constraint first: where it settles the value no other
		// operand is read, and none is named as the one left unknown
		if (nt == tau::wff_and || nt == tau::wff_or)
			std::ranges::stable_partition(kids, [](tref c) {
				return tau::get(c).child_is(tau::constraint); });
		switch (nt) {
		case tau::wff_and:
			v = tau::_T();
			for (tref c : kids) if (!is_F(v)) v = and3(v, at(c, j));
			break;
		case tau::wff_or:
			v = tau::_F();
			for (tref c : kids) if (!is_T(v)) v = or3(v, at(c, j));
			break;
		case tau::wff_neg:
			v = guess && is_read_comparison<node>(kids[0]) ? state_at(fm, j)
				: neg3(at(kids[0], j));
			break;
		case tau::wff_imply:
			v = or3(neg3(at(kids[0], j)), at(kids[1], j));
			break;
		case tau::wff_rimply:
			v = or3(at(kids[0], j), neg3(at(kids[1], j)));
			break;
		case tau::wff_equiv: case tau::wff_xor: {
			tref a = at(kids[0], j), b = at(kids[1], j);
			const bool eq = nt == tau::wff_equiv;
			if (!a || !b) v = nullptr;
			else if ((is_T(a) || is_F(a)) && (is_T(b) || is_F(b)))
				v = (is_T(a) == is_T(b)) == eq ? tau::_T() : tau::_F();
			else v = eq ? tau::build_wff_equiv(a, b)
				: tau::build_wff_xor(a, b);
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
		at_memo.emplace(std::make_pair(fm, j), v);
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
		if (!quantifiers_over_time_detail::occurs_free<node>(var, b)) return b;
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

	// The sample of `v` at step `pos`, nullptr when there is none. An input that no
	// step read takes any value: the rules played did not ask for it. A side of a
	// union that is not played can ask for one too; such a side does not come here.
	tref sample_at(tref v, int_t pos) const {
		if (pos < 0) return nullptr;
		tref x = sample(v, pos);
		if (x || guess || pos < anchor || !tau::get(v).is_input_variable()) return x;
		const size_t type = tau::get(v).get_ba_type();
		return tau::trim(input_before_start<node>(type));
	}

	// @p fm, a quantifier, at step @p j, where an atom under it with a read that has no
	// known value (@p unread) is not known. With @p guessed T it is the text where these make
	// it true most often, with F the one where they make it true least, and without a guess
	// what both say, nullptr where they differ.
	// An atom with which fm only grows is T in the first and F in the second. One in a side of
	// `<->` or in a condition has a truth of its own, and the first asks for some of these
	// truths, the second for each: `ex x (a <-> x = 0)` is T in both. That is one truth for all
	// x, also for `o9[t] = x` where nobody played o9[t], as at the start of a specification. A
	// value that the run dropped (@p lost) makes `o1[t] = x` another thing for each x, so there
	// each sign of the atom counts by itself. A read outside an atom has no such bounds.
	tref between(tref fm, int_t j, const auto& unread, const auto& lost,
		std::optional<bool> guessed)
	{
		const size_t type = get_ba_type_id<node>(bool_carrier_type<node>());
		// no specification may use this name (is_reserved_stream_name)
		auto truth = [&](size_t i) { return tau::build_out_var_at_n(
			"w_truth" + std::to_string(i), start, type); };
		auto holds = [&](size_t i) { return tau::build_bf_eq(truth(i), tau::_1(type)); };
		const subtree_set<node> either{ truth(0) }; // T or F by the sign alone
		trefs truths;                               // the others
		// A part written as @p text, or where it @p turns as `text <-> a` for a truth a of its
		// own. One truth turns a chain of `<->` however many of its operands have one, and
		// `a && b` of two truths alone is as free as one.
		struct part { tref text; bool turns; };
		auto same = [](tref a, tref b) { // the hooks fold a chain of these
			return tau::get(tau::wff, tau::get(tau::wff_equiv, a, b)); };
		auto is_truth = [](const part& p) { return p.turns
			&& (tau::get(p.text).equals_T() || tau::get(p.text).equals_F()); };
		auto with_truth = [&](const part& p) -> tref {
			if (!p.turns) return p.text;
			truths.push_back(tau::get(truth(truths.size() + 1)).first());
			const tref a = holds(truths.size());
			return is_truth(p) ? a : same(p.text, a);
		};
		bool bounded = true;
		// A part is kept unless a truth of its own went into it: each copy needs others.
		std::map<std::pair<tref, bool>, part> walked;
		auto marked = [&](const auto& self, tref n, bool one_way) -> part {
			if (const auto it = walked.find({ n, one_way }); it != walked.end())
				return it->second;
			const auto& t = tau::get(n);
			if (!t.is(tau::wff) || is_read_comparison<node>(n)) {
				const trefs reads = t.select_top(is_child<node, tau::io_var>);
				if (std::ranges::none_of(reads, unread)) return { n, false };
				if (!t.is(tau::wff)) return bounded = false, part{ n, false };
				if (t.child_is(tau::bf_interval))
					if (tref both = comparisons_of_interval<node>(n))
						return self(self, both, one_way);
				const part open = one_way || (speaks_of_variable<node>(n)
					&& std::ranges::any_of(reads, lost))
						? part{ holds(0), false } : part{ tau::_T(), true };
				// It is known where its arguments select entries that the run has.
				const auto [misses, known] = where_it_misses<node>(n, unread);
				if (is_T(misses)) return open;
				const tref there = with_truth(open);
				return { tau::build_wff_or(tau::build_wff_and(misses, there),
					tau::build_wff_and(tau::build_wff_neg(misses), known)), false };
			}
			if (!t[0].has_child() || t.child_is(tau::constraint)) return { n, false };
			const size_t before = truths.size();
			const auto& op = t[0];
			std::vector<part> of;
			for (size_t i = 0; i < op.children_size(); ++i) of.push_back(self(self,
				op.child(i), one_way && operand_way(op.value.nt, i)));
			const auto formulas = std::ranges::subrange(
				of.begin() + is_quantifier<node>(op.get()), of.end());
			part x{ n, false };
			if (op.is(tau::wff_neg) && of[0].turns) x = of[0];
			else if ((op.is(tau::wff_equiv) || op.is(tau::wff_xor))
				&& (of[0].turns || of[1].turns))
					x = { same(of[0].text, of[1].text), true };
			else if (std::ranges::all_of(formulas, is_truth)) x = { tau::_T(), true };
			else {
				trefs ch;
				for (const part& p : of) ch.push_back(with_truth(p));
				if (ch != op.get_children())
					x.text = tau::get(tau::wff, tau::get(op.value, ch));
				// `c ? a : b` is T whatever c is where a and b both are
				if (op.is(tau::wff_conditional) && tau::get(ch[0]).find_top(
					[&](tref v) { return either.contains(v); })) x.text =
						tau::build_wff_or(x.text, tau::build_wff_and(ch[1], ch[2]));
			}
			if (one_way && is_truth(x)) x = { holds(0), false };
			if (before == truths.size()) walked.emplace(std::pair{ n, one_way }, x);
			return x;
		};
		const tref text = with_truth(marked(marked, fm, true));
		if (!bounded) return nullptr;
		std::map<tref, open_ends<node>> done;
		const auto ends = open_ends<node>::of(text, either, done);
		tref says = nullptr;
		for (const bool most : { true, false }) {
			if (guessed && *guessed != most) continue;
			tref x = (most ? ends.greatest : ends.least).template as_formula<node>();
			// The truth of each missing comparison is a parameter of the
			// entire quantified statement, even when the comparison named x.
			// All are bound before anything is decided: `ex x` alone would
			// first get a normal form with one case for each choice of them.
			x = at(most ? tau::build_wff_ex_many(truths, x)
				: tau::build_wff_all_many(truths, x), j);
			if (!x || (says && !tau::subtree_equals(says, x))) return nullptr;
			says = x;
		}
		return says;
	}

	// A formula with no temporal operator at step j < start: a time
	// constraint is read at step j, an atom that reads a
	// sample the run does not have takes its edge_value, or the truth
	// guessed for it, unknown without one, and the other atoms read the
	// samples.
	tref state_at(tref fm, int_t j) {
		auto pos_of = [&](tref v) {
			return is_io_initial<node>(v) ? get_io_time_point<node>(v)
				: j + steps_ahead<node>(v);
		};
		auto missing = [&](tref v) {
			const int_t pos = pos_of(v);
			return pos < start && !sample_at(v, pos);
		};
		// a step the run dropped holds a value the fold does not know:
		// the formula is unknown there, whatever the steps kept say; so
		// is one that reads a sample the run does not have, of a stream
		// of the user, where the truth of such an atom is guessed and no
		// guess is given.
		auto is_dropped = [&](tref v) {
			return pos_of(v) >= 0 && pos_of(v) < std::min(oldest, start); };
		auto is_guessed = [&](tref v) { return guess && missing(v)
			&& !is_reserved_stream_name(get_var_name<node>(v)); };
		bool unknown = false, guessed = false;
		for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>)) {
			const int_t pos = pos_of(v);
			if (is_dropped(v)) {
				if (!dropped || pos < *dropped) {
					dropped = pos;
					dropped_read = v;
				}
				unknown = true;
			} else if (is_guessed(v)) {
				if (!missing_read) {
					missing_read = v;
					missing_step = pos;
				}
				guessed = true;
			}
		}
		const tref truth = unknown || !guessed ? nullptr : guess(fm, j);
		const bool told = is_T(truth) || is_F(truth);
		auto lacks = [&](tref v) { return is_dropped(v) || is_guessed(v); };
		// One comparison, or its negation, lacks a sample where its arguments select it.
		if ((unknown || guessed) && is_read_comparison<node>(tau::get(fm).child_is(tau::wff_neg)
			? tau::get(fm)[0].first() : fm))
		{
			const auto [misses, known] = where_it_misses<node>(fm, lacks);
			if (!is_T(misses)) {
				const tref there = at(misses, j);
				return or3(and3(there, truth), and3(neg3(there), at(known, j)));
			}
		}
		if ((unknown || guessed) && !is_read_comparison<node>(fm) && (told || !truth))
			if (const tref same = between(fm, j, lacks, is_dropped,
				told ? std::optional(is_T(truth)) : std::nullopt)) return same;
		if (unknown || guessed) return truth;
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
			if (std::ranges::any_of(tau::get(a).select_top(is_child<node, tau::io_var>),
				missing)) edges.emplace(a, edge_value(a));
		if (!edges.empty()) g = rewriter::replace<node>(g, edges);
		subtree_map<node, tref> values;
		for (tref v : tau::get(g).select_top(is_child<node, tau::io_var>)) {
			const int_t pos = pos_of(v);
			if (pos >= start) {
				if (!is_io_initial<node>(v))
					values.emplace(v, read_at_step<node>(v, pos));
				continue;
			}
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
		if (r && !c) {
			prev = at_memo.at({ fm, *r });
			from = *r + 1;
		} else if (c) {
			prev = c->value == 1 ? tau::_T()
				: c->value == 0 ? tau::_F() : nullptr;
			if (!prev && !c->failure.empty()) fail(c->failure);
			at_memo.insert_or_assign(std::make_pair(fm, c->step), prev);
			reached(fm, c->step);
			from = c->step + 1;
		}
		for (int_t i = from; i <= j; ++i) {
			check_limits();
			const tref p = at(psi, i);
			if (since ? is_T(p) || is_F(prev) : is_F(p) || is_T(prev)) prev = p;
			else prev = past_step(since, at(phi, i), p, prev);
			at_memo.emplace(std::make_pair(fm, i), prev);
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
		int_t from = start - 1;
		if (auto it = reach.find(fm); it != reach.end()) {
			next = at_memo.at({ fm, it->second });
			from = it->second - 1;
		} else {
			next = folded(fm);
			if (next) next = anchored(next);
		}
		for (int_t i = from; i >= j; --i) {
			check_limits();
			tref a = at(kids[0], i);
			const bool conj = nt == tau::wff_always
				|| nt == tau::wff_until || nt == tau::wff_weak_until;
			tref v = conj ? and3(a, next) : or3(a, next);
			if (nt != tau::wff_sometimes && nt != tau::wff_always) {
				tref b = at(kids[1], i);
				v = nt == tau::wff_release ? and3(b, v) : or3(b, v);
			}
			next = constant(v);
			at_memo.emplace(std::make_pair(fm, i), next);
			reach[fm] = i;
		}
		return at_memo.at({ fm, j });
	}

	// @p fm read from start on.
	tref folded(tref fm) {
		check_limits();
		if (!has_past_operators<node>(fm)) return fm;
		if (auto it = folded_memo.find(fm); it != folded_memo.end())
			return it->second;
		tref out = fold(fm);
		folded_memo.emplace(fm, out);
		return out;
	}
	tref fold(tref fm) {
		const auto& t = tau::get(fm);
		if (!t.is(tau::wff) || !t.has_child()) return fm;
		const auto nt = t[0].get_type();
		trefs kids;
		for (size_t i = 0; i < t[0].children_size(); ++i)
			kids.push_back(t[0].child(i));
		trefs done;
		for (tref c : kids) {
			tref d = tau::get(c).is(tau::wff) ? folded(c) : c;
			if (!d) return nullptr;
			done.push_back(d);
		}
		if (nt == tau::wff_since || nt == tau::wff_trigger) {
			const bool since = nt == tau::wff_since;
			tref h = past_at(fm, since, kids[0], kids[1], start - 1);
			if (!h) return nullptr;
			tref phi = done[0];
			// No memory is needed if every valuation leaves the bit
			// where the played steps put it.
			if (is_T(h) || is_F(h)) {
				tref next = past_step(since, phi, done[1], h);
				if (!has_temporal(next)) {
					next = pwr_asked_from<node>(next, start, false);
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
			if ((probing || !binders.empty()) && !is_T(h) && !is_F(h)
				&& !same_at_every_step(h)) {
				if (!binders.empty() && std::ranges::any_of(tau::get(h).get_free_vars(),
					[&](tref v) { return binders.contains(v); })) {
					fail("a value the steps before leave open reads "
						"a quantified variable");
					return nullptr;
				}
				if (probing) return nullptr;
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

template <NodeType node>
auto interpreter<node>::parts_read_by_revision() -> std::vector<part_read> {
	std::vector<part_read> parts;
	const game_players<node> games(provider_);
	for (const auto& part : games.parts())
		if (part->spec) parts.push_back({ part->spec->get(), part->read_from });
	for (const rule_ways& x : open_ways_)
		for (size_t i = 1; i < x.ways.size(); ++i)
			parts.push_back({ x.ways[i]->get(), x.from, true });
	return parts;
}

template <NodeType node>
fold_run_history<node> interpreter<node>::history_reader(int_t anchor,
	int_t start, int_t oldest,
	std::function<tref(tref, int_t)> guess, bool open_way) const
{
	if (open_way && !guess) guess = [](tref, int_t) -> tref { return nullptr; };
	return fold_run_history<node>(anchor, start,
		[this](tref v, int_t pos) -> tref {
			const tref x = history_.value(v, pos);
			return x ? tau::trim(x) : nullptr;
		}, oldest,
		[this, anchor, open_way](tref op) -> std::optional<carried_past> {
			auto it = past_carry_.find({ tau::trim_right_sibling(op), anchor,
				open_way });
			if (it == past_carry_.end()) return std::nullopt;
			return it->second.second;
		}, std::move(guess));
}

template <NodeType node>
void interpreter<node>::carry_past_operators(int_t step) {
	decltype(past_carry_) next;
	auto truth = [](tref v) { return !v ? -1 : tau::get(v).equals_T() ? 1
		: tau::get(v).equals_F() ? 0 : -1; };
	for (const auto& part : parts_read_by_revision()) {
		const tref fm = part.fm;
		const int_t anchor = part.anchor;
		const bool open_way = part.open_way;
		if (!fm || step < anchor || !has_past_operators<node>(fm))
			continue;
		const trefs ops = past_operators_to_carry<node>(fm);
		if (ops.empty()) continue;
		// what was carried before stays, for an operator not carried
		// further now: a revision reads the steps after it that the run
		// still keeps
		for (tref op : ops)
			if (auto it = past_carry_.find({ op, anchor, open_way });
				it != past_carry_.end()) next.insert(*it);
		auto fold = history_reader(anchor, step + 1, history_.kept_from(), {},
			open_way);
		// A later read can set dropped or failure for the whole fold.
		std::vector<std::pair<tref, tref>> values;
		for (tref op : ops) values.emplace_back(op, fold.value_at(op, step));
		for (const auto& [op, v] : values) {
			carried_past c{ step, truth(v), {} };
			// a formula over a fixed step not played yet, which a later
			// revision reads played
			if (c.value < 0 && v) continue;
			// unknown: carried when the steps played leave it so, not
			// when a step the run dropped or one not played yet does
			if (c.value < 0 && (fold.dropped || std::ranges::any_of(tau::get(op)
				.select_top(is_child<node, tau::io_var>), [&](tref x) {
					return is_io_initial<node>(x)
						&& get_io_time_point<node>(x) > step; })))
				continue;
			if (c.value < 0) c.failure = fold.failure;
			next.insert_or_assign({ op, anchor, open_way },
				std::make_pair(tau::geth(op), std::move(c)));
		}
	}
	past_carry_ = std::move(next);
}

template <NodeType node>
result<tref> interpreter<node>::read_history(tref fm, int_t anchor,
	bool open_way)
{
	result<tref> r;
	const int_t start = (int_t)time_point;
	if (!fm || start <= anchor || !has_past_operators<node>(fm))
		return r.with_value(fm);
	// a sample the run did not keep, of a stream it did not have yet or
	// an input a step did not read, is none, as one of a step before 0: an
	// atom reading it takes its value at the edge of the run
	// (fold_run_history::edge_value), but for an input that its own steps did
	// not read (sample_at). In a way that the run does not play the atom
	// is unknown. A step
	// older than the ones the run keeps (revision_history_steps) is one
	// the run dropped: a value that reads it is unknown, unless the run
	// carried the past operator over it (carry_past_operators). When the
	// value the revision reads is unknown because of such a step, the
	// revision is not made.
	const int_t oldest = oldest_kept_step();
	auto fold = history_reader(anchor, start, oldest, {}, open_way);
	tref out = fold(fm);
	// Such a way can say the same whatever those atoms do: `(a && X) || X` is X.
	if (!out && open_way && fold.missing_read && !fold.dropped) {
		const tref grows = growing_with_comparisons<node>(fm);
		auto says = [&](const bool most) { return history_reader(anchor, start, oldest,
			[most](tref, int_t) { return most ? tau::_T() : tau::_F(); },
			open_way)(grows); };
		const tref least = says(false), greatest = says(true);
		if (least && greatest && tree<node>::subtree_equals(least, greatest)) out = least;
	}
	if (!out && open_way) return r.with_value(nullptr);
	if (!out && fold.dropped) {
		r.warning("the revision reads " + dropped_step(*fold.dropped, oldest,
			get_var_name<node>(fold.dropped_read)),
			{{label::value, truncate_for_message(TAU_TO_STR(fm))}});
		return r.with_value(nullptr);
	}
	if (!out) {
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

// Shift a formula between the run and game clocks. Only a positive
// move can overflow. A negative move can name a played step in @p before.
template <NodeType node>
static tref pwr_moved_in_time(tref fm, int_t by, tref* before = nullptr) {
	if (by > 0 && moved_past_last_time_point<node>(fm, by)) return nullptr;
	fm = fixed_steps_later<node>(fm, by, before);
	return fm ? shift_time_constraints<node>(fm, by) : nullptr;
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

// Only outer statements count. G F p is a rule, never a separate goal.
// Candidate construction needs whole statements and rejects F or an
// unrecognised conjunct. Pointwise revision collects just the bodies,
// including a bare F, and keeps a lone G as written through @p single.
template <NodeType node>
static bool revision_statements(tref f, trefs& rules, trefs* goals,
	trefs* choices = nullptr, tref* single = nullptr)
{
	using tau = tree<node>;
	// Whether @p choice is built with `&&` and `||` alone from step formulas and
	// from always and sometimes statements of step formulas.
	auto is_choice = [](tref choice) {
		std::function<bool(tref)> walk = [&](tref n) {
			const auto& t = tau::get(n);
			if (t.child_is(tau::wff_and) || t.child_is(tau::wff_or))
				return walk(t[0].first()) && walk(t[0].second());
			if (t.child_is(tau::wff_always)
				|| t.child_is(tau::wff_sometimes))
					n = tau::trim2(n);
			return !goal_body_nests_temporal<node>(n);
		};
		return tau::get(choice).child_is(tau::wff_or) && walk(choice);
	};
	bool only = true;
	const bool bodies = single != nullptr;
	visit_top_conjuncts<node>(f, [&](tref n) {
		const auto& t = tau::get(n);
		if (t.child_is(tau::wff_always)) {
			if (single) *single = n;
			rules.push_back(bodies ? tau::trim2(n) : n);
		} else if (t.child_is(tau::wff_sometimes)) {
			if (goals) goals->push_back(n);
		} else if (t.equals_T()) return;
		else if (!bodies && t.equals_F()) only = false;
		else if (choices && is_choice(n)) choices->push_back(n);
		else if (!goal_body_nests_temporal<node>(n))
			rules.push_back(bodies ? n : build_wff_always<node>(n));
		else only = false;
	});
	return only;
}

// A revision has two clocks. Keep the text with its constants, the
// value of that text in this run and the requirement on the run's clock.
template <NodeType node>
struct interpreter<node>::revision_input {
	using players = std::vector<typename game_players<node>::player_ptr>;
	interpreter& run;
	const game_players<node> games{ run.provider_ };
	tref as_given = nullptr, update = nullptr, shifted = nullptr;
	std::vector<rule_ways> running_ways = run.open_ways_, update_ways = {};
	players kept_parts = {};
	trefs touched = {}, untouched = {};
	static constexpr auto no_continuation = "the update has no program from the "
		"values already played; no update was performed";

	// Select players before typing. A decided choice can narrow a part
	// even beside an independent update. Read each from its own start.
	tref select(tref fm, std::vector<std::pair<tref, int_t>>& started) {
		if (const auto& one = games.one) {
			const tref part = run.still_asked(one->spec->get(),
				one->read_from, running_ways).first;
			started.emplace_back(part, one->read_from);
			return part;
		}
		// Each player, open union and (by option) written rule ties
		// its outputs together. Keep the player's index through closure.
		const auto parts = games.parts();
		index_groups joined(parts.size() + 1);
		std::map<std::string, size_t> first;
		auto link = [&](tref text, size_t i) {
			rule_ways::for_each_output<node>(text,
				[&](const auto& name) { joined.join_by(first, name, i); });
		};
		for (size_t i = 0; i < parts.size(); ++i) link(parts[i]->spec->get(), i);
		auto next = [&] { return joined.up.emplace_back(joined.up.size()); };
		for (const rule_ways& x : running_ways) {
			const size_t i = next();
			for (const auto& name : x.outputs) joined.join_by(first, name, i);
		}
		if (revision_by_rule && run.rules_written_)
			for (tref c : get_cnf_wff_clauses<node>(run.rules_written_->get()))
				link(c, next());
		link(fm, parts.size());
		trefs all;
		for (size_t i = 0; i < parts.size(); ++i) {
			const auto& part = parts[i];
			const tref text = part->spec->get();
			all.push_back(text);
			const bool hit = joined.root(i) == joined.root(parts.size());
			const auto [left, narrowed] = hit || !revision_by_rule
				? run.still_asked(text, part->read_from, running_ways)
				: std::pair{ text, false };
			if (hit || narrowed) started.emplace_back(left, part->read_from);
			else kept_parts.push_back(part);
		}
		return build_wff_and<node>(all);
	}

	// the revised spec with the parts kept as they run
	tref whole(tref alt) const {
		if (kept_parts.empty()) return alt;
		trefs fms{ alt };
		for (const auto& part : kept_parts)
			fms.push_back(part->spec->get());
		return build_wff_and<node>(fms);
	}

	using components = union_find_with_sets<decltype(run_revision<node>::stream_comp), node>;
	static std::vector<rule_ways> ways_of(tref fm) {
		components uf{ run_revision<node>::stream_comp };
		std::vector<rule_ways> out;
		for (const auto& [part, _] : create_spec_partition(fm, uf)) {
			rule_ways& one = out.emplace_back();
			for (tref way : sides_of_union<node>(part->get()))
				one.add<node>(way);
		}
		return out;
	}

	void unread_history(result<tref>& r) {
		r.warning(steps_before_unread);
		run.last_update.reason = update_refusal::history;
	}

	// Type against every player, but fold only histories of those being
	// revised. Keep all their diagnostics even when one cannot be read.
	result<tref> read(tref fm, const assignment<node>& bound) {
		result<tref> r;
		if ((!games.one || !games.one->spec) && !games.group) {
			r.warning("the running strategy cannot follow a revised "
				"specification; no update was performed");
			return r;
		}
		std::vector<std::pair<tref, int_t>> started;
		const tref all = select(fm, started);
		subtree_map<node, size_t> types;
		for (tref v : tau::get(all).select_top(is_child<node, tau::io_var>))
			types.emplace(v, tau::get(v).get_ba_type());
		as_given = infer_ba_types<node>(fm, &types).first;
		if (!as_given) {
			r.warning("the update gives a stream a type other than "
				"the running one; no update was performed");
			return r;
		}
		std::vector<std::pair<tref, tref>> values;
		update = read_chosen_constants<node>(as_given, bound, &values);
		report_read_constants<node>(r, values);

		// Normalizing several ways together would also give their intersections.
		if (has_hidden_choice_constant<node>(update)) update_ways = ways_of(update);
		if (std::ranges::none_of(update_ways, [](const rule_ways& x) {
			return x.ways.size() > 1; })) update_ways.clear();

		if (run.time_point > 0 && (revision_history_steps || run.history_.kept_from() > 0))
			run.carry_past_operators(run.time_point - 1);
		trefs parts;
		for (const auto& [text, anchor] : started) {
			auto got = run.read_history(text, anchor);
			if (got.has_value() && got.value()) parts.push_back(got.value());
			r.append(std::move(got).report());
		}
		if (r.has_error()) return r;
		if (parts.size() != started.size()) {
			unread_history(r);
			return r;
		}
		// The games of the parts kept go on. Their texts, which `this[t]` gives, say what
		// their past operators remember, as those of the parts revised do.
		for (auto& part : kept_parts) {
			const tref asks = run.still_asked(part->spec->get(), part->read_from,
				running_ways).first;
			const auto got = run.read_history(asks, part->read_from);
			if (!got.has_value() || !got.value() || got.value() == asks) continue;
			part = std::make_shared<data_game_step_provider<node>>(*part);
			part->spec = tau::geth(got.value()), part->read_from = run.time_point;
		}
		const tref running = build_wff_and<node>(parts);
		for (rule_ways& x : update_ways) {
			rule_ways ready;
			for (const htref& way : x.ways) {
				if (tau::get(way->get()).equals_F()) continue;
				TAU_TRY(const tref one, run.prepare_update_at_time_point(way->get()));
				if (!one) return r;
				if (!tau::get(one).equals_F()) ready.add<node>(one);
			}
			x = std::move(ready);
		}
		// No side is open while a rule in it hangs on a constant still to be chosen. What
		// a complement on other outputs says is asked beside the sides (revise_ways).
		if (std::ranges::any_of(update_ways, [](const rule_ways& x) {
			return x.ways.empty()
				|| (x.ways.size() > 1 && revision_steps::hangs_on_choice(x)); }))
					update_ways.clear();
		if (update_ways.empty()) {
			TAU_TRY(shifted, run.prepare_update_at_time_point(update));
			if (!shifted) return r;
			if (tau::get(shifted).equals_F()) {
				r.warning(no_continuation);
				return r;
			}
		}
		return r.with_value(running);
	}

	// Players can hold several independent rules. Only the connected
	// clauses within a selected player take part in the revision.
	std::pair<tref, tref> partition(tref running) {
		components uf{ run_revision<node>::stream_comp };
		auto tie = [&](const rule_ways& x, tref rep = nullptr) {
			for (const htref& way : x.ways) create_spec_partition(way->get(), uf, &rep);
			return rep;
		};
		for (const rule_ways& x : running_ways) tie(x);
		// a rule as written can tie outputs that what the rules say together does
		// not: `o1 = 0 && o2 = o1` runs as `o1 = 0 && o2 = 0`
		if (tref written = revision_by_rule ? run.written_rules_fm() : nullptr)
			for (tref c : get_cnf_wff_clauses<node>(written)) {
				tref rep = nullptr;
				create_spec_partition(c, uf, &rep);
			}
		auto parts = create_spec_partition(running, uf);
		// After the split a single representative marks every part hit.
		tref by = nullptr;
		for (const rule_ways& x : update_ways) by = tie(x, by);
		if (update_ways.empty())
			for (tref clause : expression_paths<node>(shifted))
				create_spec_partition(clause, uf, &by);
		for (auto& [part, rep] : parts) {
			const bool hit = rep && by && uf.connected(rep->get(), by);
			(hit ? touched : untouched).push_back(part->get());
		}
		return { unsqueeze_always(build_wff_and<node>(touched)),
			build_wff_and<node>(untouched) };
	}
};

// Fixed steps, lookbacks and the game window must all read the
// same samples. This reader lives for just one revision.
template <NodeType node>
struct interpreter<node>::revision_steps {
	using stages = std::vector<asked_steps>;
	revision_input& input;
	interpreter& run = input.run;
	const int_t time_point = run.time_point, oldest = run.oldest_kept_step();
	bool told_by_rules = false;

	tref played_value(tref v) const {
		tref x = run.played_value_(v);
		return x ? tau::trim(x) : nullptr;
	}
	tref played(tref fm, bool ran = false) const { return run.played_until_now(fm, ran); }

	// Whether a program can only keep @p body or lose it: it asks for something to
	// come, and no rule with a memory or a choice of rules is in it.
	static bool is_goal(tref body) {
		const auto& t = tau::get(body);
		return t.child_is(tau::wff_sometimes)
			|| (goal_body_nests_temporal<node>(body)
				&& !holds_past_operator<node>(body)
				&& !t.find_top(is_child<node, tau::wff_always>));
	}
	// Whether a rule in a way of @p x holds a constant still to be chosen. A goal may
	// hold one, as a complement leaves it.
	static bool hangs_on_choice(const rule_ways& x) {
		return std::ranges::any_of(x.ways, [](const htref& way) {
			trefs parts;
			::idni::tau_lang::gather_top_conjuncts<node>(way->get(), parts);
			return std::ranges::any_of(parts, [](tref c) {
				return has_hidden_choice_constant<node>(c) && !is_goal(c); });
		});
	}
	// The samples before this step read by @p fm on the game's clock.
	// A time constraint counts beside a read in the same operand.
	using prior_reads = std::set<std::pair<std::string, int_t>>;
	prior_reads reads_before(tref fm) {
		prior_reads read;
		const size_t type = get_ba_type_id<node>(bool_carrier_type<node>());
		// `a S b` and `a T b` are b at their first step: a is asked from the next on
		auto reads_of = [&](auto&& self, tref f, int_t first) -> void
		{
			subtree_map<node, tref> operators; // each as a value nobody knows
			for (tref n : tau::get(f).select_top(
				is_child_temporal_quantifier<node>))
			{
				const auto& op = tau::get(n)[0];
				const bool past = op.is(tau::wff_since)
					|| op.is(tau::wff_trigger);
				if (!independent_of_prefix<node>(n))
					for (size_t i = 0; i < op.children_size(); ++i)
						self(self, op.child(i), past && !i);
				operators.emplace(n, tau::build_bf_eq(build_bf_variable<node>(
					"_said" + std::to_string(operators.size()), type),
					build_bf_t_type<node>(type)));
			}
			if (!operators.empty())
				f = rewriter::replace<node>(f, operators);
			const int_t depth = get_deepest_lookback<node>(f);
			for (int_t u = first; u < depth; ++u)
				for (tref v : tau::get(asked_at_step<node>(f, u))
					.select_all(is_child<node, tau::io_var>))
					if (const int_t back = get_io_var_shift<node>(v); back > u)
						read.emplace(get_var_name<node>(v), time_point + u - back);
		};
		reads_of(reads_of, fm, 0);
		return read;
	}
	// A union starts with all its ways. The chosen way can read a
	// different past, so a change of text invalidates the saved reads.
	tref read_for = nullptr;
	std::optional<prior_reads> asked = {};
	const prior_reads& update_reads() {
		if (!asked || read_for != input.shifted) {
			read_for = input.shifted;
			asked = reads_before(read_for
				? shift_time_constraints<node>(read_for, -time_point) : input.update);
		}
		return *asked;
	}

	// what the always statement with the body @p body asks at each step from now on
	auto steps_of(tref body, bool clocked = false) {
		return asked_from<node>(played(body), clocked ? 0 : time_point);
	}
	static bool no_step(tref body) {
		return goal_body_nests_temporal<node>(body)
			|| tau::get(body).find_top(is_uconst<node>);
	}

	// Collect goals separately. Past operators become shared memory
	// equations before we decide whether a step can tell the whole rule.
	std::optional<stages> rule_steps(tref fm, trefs* goals,
		past_as_outputs<node>* remembered = nullptr, bool clocked = false)
	{
		trefs statements, bodies;
		::idni::tau_lang::gather_top_conjuncts<node>(fm, statements);
		for (tref c : statements) {
			const auto& t = tau::get(c);
			if (t.equals_T()) continue;
			// what stands without `always` is asked at every step as well
			const bool every_step = t.child_is(tau::wff_always);
			trefs asked;
			if (every_step) ::idni::tau_lang::gather_top_conjuncts<node>(tau::trim2(c), asked);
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
		// nothing, or goals alone, leaves every step open
		if (remembered && !remembered->empty()) {
			bodies.push_back(remembered->rules());
			if (no_step(bodies.back())) return std::nullopt;
		}
		return steps_of(build_wff_and<node>(bodies), clocked);
	}
	// A clock that defers a read has to be in the stages of both
	// operands. The running rule can itself have such a clock.
	bool guards_read(tref fm) const {
		if (!fm || !time_point || !tau::get(fm).find_top(is<node, tau::constraint>))
			return false;
		const auto all = pwr_lookbacks<node>(fm);
		if (all.empty()) return false;
		const auto first = pwr_lookbacks<node>(asked_at_step<node>(fm, 0));
		return std::ranges::any_of(all, [&](tref v) {
			return std::ranges::find(first, v) == first.end(); });
	}
	// The solver and the player can ask for different windows of the
	// same formula. Only the dependence on steps before zero is shared.
	tref tested = nullptr;
	bool zero_before_start = false;
	auto prior_of(const data_game_strategy<node>& g, tref fm) {
		if ((int_t)g.depth > time_point && tested != fm) {
			zero_before_start = run.settles_missing_reads_(fm);
			tested = fm;
		}
		// A read ahead can move a whole statement to a later step.
		std::set<std::string> names, inputs;
		const auto read = reads_before(fm);
		const auto* by_update = told_by_rules ? nullptr : &update_reads();
		bool ahead = false;
		for (tref v : tau::get(fm).select_all(
			is_child<node, tau::io_var>))
		{
			ahead = ahead || is_io_ahead<node>(v);
			names.insert(get_var_name<node>(v));
			if (tau::get(v).is_input_variable())
				inputs.insert(get_var_name<node>(v));
		}
		const unread_step unread = [&](
			const std::string& name, int_t at)
		{
			if (at < 0 && tested == fm && zero_before_start) return true;
			if (ahead || !names.contains(name)) return false;
			return !read.contains({ name, at }) || (at >= oldest
				&& inputs.contains(name) && (!by_update || !by_update->contains({ name, at })));
		};
		return input.games.prior_values(g, run, oldest, unread);
	}
	// A missing history lets a full game restart. A separate rule must
	// instead defer to the game of the whole candidate.
	auto start_game(data_game_strategy<node>& g, tref on_game_clock)
		-> std::optional<result<bool>>
	{
		auto prior = prior_of(g, on_game_clock);
		if (!prior) return std::nullopt;
		return g.start_from(*prior);
	}
	// Each candidate has its own clock and may read a different window.
	auto from_here(tref fm, auto&& play) {
		if (!time_point) return play();
		const data_game_start_scope<node> start(
			[&](const auto& g) { return prior_of(g, fm); });
		return play();
	}
	// What the steps played since say of the private constants @p open of running clauses.
	tref played_of_choices(const trefs& open) const {
		tref all = tau::_T();
		auto asked = [&](const trefs& own) { return std::ranges::any_of(own, [&](tref c) {
			return subtree_vec_contains<node>(open, c); }); };
		for (const auto& x : run.choices_written_) for (tref f : single_statements<node>(x.written->get())) {
			if (tau::get(f).child_is(tau::wff_always)) f = tau::trim2(f);
			const trefs own = constants_of<node>(f);
			if (!asked(own)) continue;
			// A clause at fixed steps holds what was played itself.
			if (!reads_bare_time<node>(f)) {
				const tref said = played(f);
				if (!tau::get(said).find_top(is_child<node, tau::io_var>))
					all = tau::build_wff_and(all, said);
				continue;
			}
			auto history = run.history_reader(x.from, time_point,
				run.history_.kept_from(), {}, true);
			for (int_t j = x.from; j < time_point; ++j) {
				tref said = history.value_at(f, j);
				// Without the sample only the value already chosen is known to fit.
				if (!said) {
					said = tau::_T();
					for (const auto& [c, v] : constant_values<node>(run.constants_, true))
						if (subtree_vec_contains<node>(own, c))
							said = tau::build_wff_and(said, tau::build_bf_eq(c, v));
					j = time_point;
				}
				all = tau::build_wff_and(all, said);
			}
		}
		for (const auto& x : run.choices_written_) {
			trefs before;
			::idni::tau_lang::gather_top_conjuncts<node>(x.told->get(), before);
			for (tref said : before) if (asked(constants_of<node>(said)))
				all = tau::build_wff_and(all, said);
		}
		return all;
	}
	// The values of the constants of @p fm that its game from here is won for. The sides of
	// an update are chosen once, before its first input, so each way to choose them has a
	// game of its own. One game of them all would follow what every way asks, at the same
	// time. A way that is won for every value of the user's constants is the last one asked:
	// these are chosen before the sides (choose_constant_values), and a later way allows
	// them no smaller values.
	result<tref> values_won(tref fm) {
		const tref c = choice_in<node>(fm);
		if (!c) return from_here(fm, [&] {
			return ltl_constant_witness<node>(fm); });
		const size_t type = tau::get(c).get_ba_type();
		result<tref> r;
		std::optional<result<tref>> open;
		tref values = tau::_F();
		for (tref x : { tau::_0(type), tau::_1(type) }) {
			const tref way = with_choice<node>(fm, c, x);
			if (tau::get(way).equals_F()) continue;
			auto won = values_won(way);
			if (!won.has_value() || !won.value()) {
				// with more time the same question can choose this way
				if (!time_budget_exhausted().empty()) return won;
				open = std::move(won);
				continue;
			}
			const tref v = won.value();
			if (tau::get(v).equals_F()) continue;
			r.append(std::move(won).report());
			values = tau::build_wff_or(values,
				tau::build_wff_and(tau::build_bf_eq(c, x), v));
			if (std::ranges::all_of(constants_of<node>(v),
				has_hidden_choice_constant<node>)) break;
		}
		if (open) {
			if (tau::get(values).equals_F()) return std::move(*open);
			append_as_warnings(r, std::move(*open).report());
			r.warning("a way to choose the sides of the update is left out, "
				"as its game is not decided");
		}
		return r.with_value(values);
	}
	// Only a candidate we may install tries to eliminate an unread input.
	// A goal probe gives up if it cannot play the formula directly.
	auto on_game_clock(tref& fm, tref* unread = nullptr) {
		tref moved = pwr_moved_in_time<node>(fm, -time_point, unread);
		if (!moved && unread) {
			tref known = for_every_unread_input<node>(fm,
				time_point, oldest);
			if (known != fm) {
				fm = known;
				moved = pwr_moved_in_time<node>(fm, -time_point, unread);
			}
		}
		// The past operators have already read the run. Identities at the
		// start hold again here, even where a lookback reads a played value.
		return moved && ltl_past_over_future_rewrite
			? rewrite_past_over_future<node>(moved, true) : moved;
	}
	struct candidate_game {
		std::shared_ptr<data_game_strategy<node>> strategy;
		bool unrealizable = false;
		std::optional<result<bool>> start;
	};
	// A probe must win from the same values as the candidate we install.
	// The solver reads them while choosing moves, then the player starts
	// with them. A missing window leaves the game's own start in place.
	auto solve_game(tref fm, candidate_game& game) {
		auto full = from_here(fm, [&] {
			return ltl_to_safety_formula_full<node>(fm, &game.strategy,
				true, &game.unrealizable); });
		if (time_point > 0 && full.has_value() && game.strategy)
			game.start = start_game(*game.strategy, fm);
		return full;
	}
	bool goal_game_won(tref fm) {
		fm = played(fm);
		tref rebased = on_game_clock(fm);
		if (!rebased || !constants_of<node>(rebased).empty()) return false;
		candidate_game game;
		auto full = solve_game(rebased, game);
		return full.has_value() && game.strategy && !game.unrealizable
			&& (!game.start || (game.start->has_value() && game.start->value()));
	}
	// Rule strategies need their initial values even at step zero.
	auto begin_rule(data_game_strategy<node>& g, tref rule) {
		return start_game(g, shift_time_constraints<node>(rule, -time_point));
	}

	// Only a sometimes goal can be met at the first possible step
	// independently of the earlier steps. An until constrains those too.
	result<std::optional<rules_that_stay<node>>> revise_steps(
		const stages& older, const stages& by, bool clocked,
		const bits_of_memory& bits = {}, const trefs& brought = {})
	{
		result<std::optional<rules_that_stay<node>>> r;
		std::vector<stages> goals;
		for (tref goal : brought) {
			const tref body = tau::trim2(goal);
			if (!tau::get(goal).child_is(tau::wff_sometimes) || no_step(body))
				return r.with_value(std::nullopt);
			auto asks = asked_from<node>(played(body), time_point);
			if (!asks) return r.with_value(std::nullopt);
			goals.push_back(std::move(*asks));
		}
		std::function<bool(tref)> begins;
		if (!goals.empty()) begins = [&](tref after) {
			typename rules_that_stay<node>::one rule{ { { after } }, after, after };
			auto now = begin_rule(*strategy_of_rule<node>(rule), build_wff_always<node>(after));
			return now && now->has_value() && now->value();
		};
		return clocked
			? rule_revised_whole<node>(older, by, 0, goals, begins, bits,
				static_cast<size_t>(time_point))
			: rule_revised<node>(older, by, time_point, goals, begins, bits);
	}

	// Only a successful choice changes the update on the run's clock.
	// Without a decision, or with a goal on an output of a choice, the hidden
	// constants of the update choose, and no other way stays open.
	result<std::optional<rules_that_stay<node>>> revise_ways(
		std::vector<rule_ways>& ways_after)
	{
		result<std::optional<rules_that_stay<node>>> r;
		auto& by_way = input.update_ways;
		if (by_way.empty() && input.running_ways.empty()) return r.with_value(std::nullopt);
		std::vector<rule_ways> older;
		for (tref part : input.touched) {
			rule_ways& one = older.emplace_back();
			one.add<node>(part);
			// the run plays the first way; another one is no longer open where
			// what it remembers hangs on a value that nobody knows
			for (const rule_ways& x : input.running_ways) if (x.shares(one.outputs))
				for (size_t i = 1; i < x.ways.size(); ++i) {
					TAU_TRY(const tref way, run.read_history(x.ways[i]->get(),
						x.from, true));
					if (!way) continue;
					if (x.broken.contains(i))
						one.broken.insert(one.ways.size());
					one.add<node>(way);
				}
		}
		if (by_way.empty()) {
			if (std::ranges::none_of(older, [](const rule_ways& x) {
				return x.ways.size() > 1; })) return r.with_value(std::nullopt);
			by_way = input.ways_of(input.shifted);
		}
		// what the past operators of any way remember is asked in all that have some
		past_as_outputs<node> of_ways(time_point);
		for (const auto* rules : { &older, &by_way })
			for (const rule_ways& x : *rules)
				for (const htref& way : x.ways) of_ways.told_by_bits(way->get());
		bits_of_memory bits{ of_ways.names(), {}, of_ways.rules() };
		if (!bits.empty()) {
			auto asks = steps_of(bits.rules);
			if (!asks) return r.with_value(std::nullopt);
			bits.asks = std::move(*asks);
		}
		const auto streams = run.stream_names_();
		auto value_at = [&](tref v, int_t step) -> tref {
			if (tref x = played_value(read_at_step<node>(v, step))) return x;
			return streams.contains(get_var_name<node>(v)) ? nullptr
				: tau::trim(input_before_start<node>(tau::get(v).get_ba_type()));
		};
		rules_that_stay<node> all;
		all.as_before = true;
		std::vector<rule_ways> left;
		trefs chosen;
		for (const ways_meeting& x : ways_that_meet<node>(older, by_way)) {
			std::vector<stages> asks, by;
			trefs ways;
			const bool one_way = x.older.ways.size() == 1 && x.by.ways.size() == 1;
			// A rule that hangs on a constant is asked as it is, where the run has
			// none on its outputs.
			if (hangs_on_choice(x.by)) {
				if (!one_way || !tau::get(x.older.ways[0]->get()).equals_T())
					return r.with_value(std::nullopt);
				chosen.push_back(x.by.ways[0]->get());
				all.as_before = false;
				continue;
			}
			auto looks_back = [](const htref& way) {
				return holds_past_operator<node>(way->get()); };
			const bool remembers = std::ranges::any_of(x.older.ways, looks_back)
				|| std::ranges::any_of(x.by.ways, looks_back);
			// A goal shares no output with a choice where its own rules have none.
			// It is asked beside the rules then, as without a choice.
			const bool goals_beside = one_way && !remembers;
			auto take = [&](const rule_ways& from, auto& to) {
				trefs goals;
				for (const htref& way : from.ways) {
					ways.push_back(way->get());
					auto one = rule_steps(way->get(), &goals,
						remembers ? &of_ways : nullptr);
					if (!one || (!goals.empty() && !goals_beside)) return false;
					to.push_back(std::move(*one));
				}
				return true;
			};
			if (!take(x.older, asks) || !take(x.by, by))
				return r.with_value(std::nullopt);
			// A side in force goes before those that the steps played have
			// broken, where it can be kept beside the update from some step on.
			const auto& broken = x.older.broken;
			bool goes_on = false;
			for (size_t i = 0; !broken.empty() && !goes_on && i < asks.size(); ++i) {
				if (broken.contains(i)) continue;
				for (size_t k = 0; !goes_on && k < by.size(); ++k) {
					const tref continuation = continuation_of_way<node>(
						asks[i].back().asks, by[k], time_point, value_at);
					if (!continuation) return r.with_value(std::nullopt);
					auto both = is_tau_formula_sat<node>(
						inputs_as_outputs<node>(continuation));
					// what is not decided can go on
					goes_on = !both.has_value() || both.value();
					append_as_warnings(r, std::move(both).report());
				}
			}
			if (goes_on) for (size_t i : broken | std::views::reverse)
				asks.erase(asks.begin() + static_cast<std::ptrdiff_t>(i));
			TAU_TRY(const trefs wishes, output_preferences_of_rule<node>(
				build_wff_and<node>(ways)));
			TAU_TRY(auto found, ways_revised<node>(asks, by, time_point,
				value_at, wishes, remembers ? bits : bits_of_memory{}));
			if (!found) return r.with_value(std::nullopt);
			for (auto& way : found->ways) of_ways.say_as_operators(way);
			chosen.push_back(x.by.ways[found->by]->get());
			all.as_before = all.as_before && found->as_before;
			if (found->ways.size() > 1) {
				rule_ways& out = left.emplace_back();
				out.from = time_point;
				for (const auto& way : found->ways) out.add<node>(way.statement());
			}
			std::ranges::move(found->ways[0].rules, std::back_inserter(all.rules));
			std::ranges::move(found->ways[0].met, std::back_inserter(all.met));
		}
		ways_after = std::move(left);
		input.shifted = build_wff_and<node>(chosen);
		return r.with_value(std::optional(std::move(all)));
	}
};

// The first occurrence of a formula fixes its place and its role.
// Remember clauses tried alone even when an earlier occurrence wins.
template <NodeType node>
struct interpreter<node>::update_candidates {
	enum class kind {
		ordinary, whole_choice, by_step, by_side, by_rule, pointwise, last_resort
	};
	struct candidate {
		tref fm;
		kind how = kind::ordinary;
		// Dropping goals requires a refutation of the formula keeping them.
		tref keeps_goals = nullptr;
		trefs base = {}, running = {};
		std::vector<rules_met> met = {};
		// The game can reuse the fixed steps read for expansion.
		tref played = nullptr;
		// Made of the revised rules: the other ways stay open beside it.
		bool of_rules = false;
	};
	using list = std::vector<candidate>;

	revision_steps& steps;
	result<update_plan>& plan;
	tref part, kept;
	bool verdict_only;
	interpreter& run = steps.run;
	const revision_input& input = steps.input;
	bool dropped_named = false;
	// All candidates made of the revised rules keep the same open ways.
	std::vector<rule_ways> ways = {};
	list order = {};
	std::unordered_set<tref> seen = {}, update_alone = {}, refuted = {};
	std::unordered_map<tref, trefs> not_asked = {};
	std::unordered_map<tref, tref> asks_less = {};
	std::vector<std::pair<tref, report>> failures = {};
	bool undecided = false, weaker_noted = false;
	trefs later = {};
	size_t next = 0;
	const bool revision_from_later_step = ltl_played_from_later_step;

	// A later clause is reached inside the game loop. Ask it on the
	// same clock as the first, then restore the clock of the game.
	std::optional<htrefs> revise(tref update, tref& clause, bool initial) {
		const scoped_value clock(ltl_played_from_later_step, revision_from_later_step);
		auto got = run.pointwise_revision(part, update, run.time_point, clause);
		undecided = (!got.has_value() || got.has_error()) && !report_refutes(got.report());
		if (!undecided && got.has_value() && got.value()) {
			auto alts = std::move(got.value());
			plan.append(std::move(got).report());
			return alts;
		}
		// A failure of the initial revision ends planning immediately. A later
		// one is asked when every earlier candidate has lost: the update stays
		// undecided then, and is not tried alone.
		if (initial && undecided) {
			plan.append(std::move(got).report());
			demote_errors_with_code(plan.report(), code::unsat);
			if (!plan.has_error()) plan.error(code::internal_error,
				"the pointwise revision failed without a reason");
		} else failures.emplace_back(initial ? part : update, std::move(got).report());
		return std::nullopt;
	}

	// An untouched part can have goals of its own. Join it only after
	// deciding which goals of the revised part to try.
	tref with_kept(tref fm) const {
		return tau::get(kept).equals_T() ? fm
			: unsqueeze_always(tau::build_wff_and(kept, fm));
	}

	void add(list& out, candidate c) {
		if (c.fm && seen.insert(c.fm).second) out.push_back(std::move(c));
	}

	// A clause can occur as an alternative before the last resort.
	bool alone(const candidate& c, tref fm) const {
		return c.how == kind::last_resort || update_alone.contains(fm);
	}

	tref together(tref clause) const {
		return with_kept(drop_repeated_conjuncts<node>(
			build_wff_and<node>(part, clause)));
	}

	void by_definition(const rule_revision& left, tref update) {
		if (left.whole_first) order.push_back({ together(update) });
		order.push_back({ with_kept(build_wff_always<node>(left.body)),
			kind::by_rule });
		add(order, { with_kept(update), kind::last_resort });
	}

	candidate without_goals(trefs base, trefs goals, tref both) const {
		return { with_kept(build_wff_and<node>(base)), kind::ordinary,
			both, std::move(base), std::move(goals) };
	}

	list beside_goals(tref rules, const std::vector<rules_met>& met,
		const trefs& running, trefs asked = {}) const
	{
		asked.insert(asked.begin(), rules);
		list out;
		tref both = nullptr;
		if (!running.empty()) {
			trefs all = asked;
			all.insert(all.end(), running.begin(), running.end());
			both = with_kept(build_wff_and<node>(all));
			out.push_back({ both });
		}
		out.push_back(without_goals(std::move(asked), running, both));
		for (candidate& c : out) c.met = met, c.of_rules = true;
		return out;
	}

	struct statements {
		trefs rules, goals;
		bool read(tref fm, trefs* choices = nullptr) {
			return revision_statements<node>(fm, rules, &goals, choices);
		}
		trefs bodies() const {
			trefs out;
			for (tref a : rules) out.push_back(tau::trim2(a));
			return out;
		}
	};

	static trefs running_goals(trefs goals, const trefs& brought) {
		std::erase_if(goals, [&](tref g) { return std::ranges::contains(brought, g); });
		return goals;
	}

	// All intact alternatives precede all retries. A nested F in the
	// update belongs to it too, but only its outer goals are conjoined.
	void alternatives(list& out, const htrefs& alts, tref clause,
		const statements* by)
	{
		for (const htref& alt : alts) add(out, { with_kept(alt->get()) });
		if (!by) return;
		const auto own = tau::get(clause).select_top(
			is_child<node, tau::wff_sometimes>);
		for (const htref& alt : alts) {
			statements a;
			if (!a.read(alt->get())) continue;
			auto goals = running_goals(std::move(a.goals), own);
			if (goals.empty()) continue;
			auto& base = a.rules;
			base.insert(base.end(), by->goals.begin(), by->goals.end());
			if (!base.empty()) add(out, without_goals(std::move(base),
				std::move(goals), with_kept(alt->get())));
		}
	}

	// A program can keep a disjunction without keeping any one path.
	// Only a complement's predictions have this priority over the
	// clauses of the update. A union chooses its side once.
	static bool complement(tref update) {
		auto side = [](tref n) {
			if (!is_uconst<node>(n)) return false;
			const auto name = tau::get(n).get_string();
			return is_hidden_choice_constant_name(name)
				&& !is_hidden_prediction_constant_name(name);
		};
		if (tau::get(update).find_top(side)) return false;
		trefs cs;
		::idni::tau_lang::gather_top_conjuncts<node>(update, cs);
		return std::ranges::any_of(cs, [](tref c) {
			return tau::get(c).child_is(tau::wff_or)
				&& !hidden_prefixes<node>(c).empty(); });
	}

	void prefer(list& out, candidate c) {
		if (seen.insert(c.fm).second) out.insert(out.begin(), std::move(c));
	}

	// The running rules @p p revised by the update, with @p goals beside them and without.
	// A conjunction can lose on one input. The pointwise operator
	// keeps the running rule on every input where both have an answer.
	// Its outputs belong to one step, hence the check on nested time.
	result<std::pair<tref, tref>> revised(const statements& p, trefs goals,
		const statements& by, tref clause) const
	{
		using pair = std::pair<tref, tref>;
		result<pair> r;
		const trefs pb = p.bodies(), ub = by.bodies();
		if (pb.empty()
			|| std::ranges::any_of(pb, goal_body_nests_temporal<node>)
			|| std::ranges::any_of(ub, goal_body_nests_temporal<node>))
		{
			LOG_DEBUG << "No always body, or one that nests a temporal "
				"operator: the revision is the temporal procedure's";
			return r.with_value(pair{});
		}
		auto chi = pwr_revise_bodies<node>(build_wff_and<node>(pb),
			build_wff_and<node>(ub), run.time_point);
		tref body = nullptr;
		if (chi.has_value()) {
			auto normalized = normalize_non_temp<node>(chi.value());
			if (normalized.has_value()) body = normalized.value();
			r.append(std::move(normalized).report());
		}
		r.append(std::move(chi).report());
		if (!body) {
			demote_errors_with_code(r.report(), code::unsat);
			if (r.has_error()) return r;
			return r.with_error(code::solver_error,
				"the revision of the running specification by the "
				"update could not be built",
				{{label::value, truncate_for_message(
					hidden_free_text<node>(clause))}});
		}
		if (tau::get(body).equals_F()) return r.with_value(pair{});
		goals = running_goals(std::move(goals), by.goals);
		tref base = build_wff_and<node>(build_wff_always<node>(body),
			build_wff_and<node>(by.goals));
		return r.with_value(pair{ goals.empty() ? nullptr
			: with_kept(build_wff_and<node>(base, build_wff_and<node>(goals))),
			with_kept(base) });
	}

	// Before giving up a choice, each way to keep one side of every choice is revised by
	// itself, in the order written and first with its goals. The next one is built when those
	// before it have lost.
	struct sides_in_turn {
		tref clause;
		statements old, by;
		typename expression_paths<node>::iterator next;
		list without_goals, without_choices;
	};
	std::optional<sides_in_turn> sides = {};

	result<list> operators(tref clause, const statements& old,
		const trefs& choices, const statements& by)
	{
		result<list> r;
		list out;
		trefs goals = old.goals;
		goals.insert(goals.end(), choices.begin(), choices.end());
		TAU_TRY(const auto rules, revised(old, std::move(goals), by, clause));
		add(out, { rules.first, kind::pointwise });
		if (choices.empty()) add(out, { rules.second, kind::pointwise });
		else {
			sides.emplace(sides_in_turn{ clause, old, by,
				expression_paths<node>(build_wff_and<node>(choices)).begin(),
				{}, { { rules.second, kind::pointwise } } });
			out.push_back({ nullptr, kind::by_side });
		}
		return r.with_value(std::move(out));
	}

	// The candidates that follow the place @p at, where the list left the sides open.
	void next_side(size_t at) {
		list found;
		while (found.empty()) {
			const tref path = *sides->next;
			if (!path) break;
			++sides->next;
			statements p = sides->old;
			if (!p.read(path)) continue;
			auto side = revised(p, p.goals, sides->by, sides->clause);
			if (!side.has_value()) {
				failures.emplace_back(path, std::move(side).report());
				undecided = true;
				continue;
			}
			const auto [with, without] = side.value();
			add(found, { with ? with : without, kind::pointwise });
			if (with) sides->without_goals.push_back({ without, kind::pointwise });
			plan.append(std::move(side).report());
		}
		if (!found.empty()) found.push_back({ nullptr, kind::by_side });
		else for (const list* rest : { &sides->without_goals, &sides->without_choices })
			if (!undecided) for (const candidate& c : *rest) add(found, c);
		order.insert(order.begin() + static_cast<std::ptrdiff_t>(at + 1),
			found.begin(), found.end());
	}

	// Only the first clause also schedules candidates for the whole
	// update. Reserve the update alone before deduplicating the operator,
	// but try the operator before any occurrence of the clause alone.
	list for_clause(const htrefs& alts, tref clause, tref source, tref update = nullptr) {
		list out;
		statements old, by;
		trefs choices;
		const bool simple = clause && by.read(clause);
		alternatives(out, alts, clause, simple ? &by : nullptr);
		const bool split = clause && old.read(part, &choices);
		if (update) {
			if (split && !choices.empty()) prefer(out, { together(clause) });
			if (complement(update)) {
				tref all = unsqueeze_always(tau::build_wff_and(part, update));
				prefer(out, { with_kept(drop_repeated_conjuncts<node>(all)),
					kind::whole_choice });
			}
			add(out, { with_kept(update), kind::last_resort });
		}
		if (!clause) return out;
		const tref alone = with_kept(clause);
		update_alone.insert(alone);
		if (!split || !simple || (old.rules.empty() && choices.empty())
			|| by.rules.empty())
		{
			LOG_DEBUG << "The running part or the update clause is no "
				"conjunction of always and sometimes statements: the "
				"revision is the temporal procedure's";
			return out;
		}
		auto ops = operators(clause, old, choices, by);
		if (!ops.has_value()) {
			// A failed construction leaves the other candidates open,
			// but cannot justify dropping the running part altogether.
			failures.emplace_back(source, std::move(ops).report());
			undecided = true;
			return out;
		}
		auto at = std::ranges::find_if(out, [&](const candidate& c) {
			return c.how == kind::last_resort || c.fm == alone
				|| c.keeps_goals == alone;
		});
		const auto& formulas = ops.value();
		for (const candidate& c : formulas) if (c.fm)
			LOG_DEBUG << "The revision as one formula: " << LOG_FM(c.fm);
		out.insert(at, formulas.begin(), formulas.end());
		plan.append(std::move(ops).report());
		return out;
	}

	void first(const std::optional<htrefs>& alts, tref clause, tref update) {
		const htrefs empty;
		order = for_clause(alts ? *alts : empty, clause, clause, update);
		if (!clause) return;
		bool after = false;
		size_t paths = 0;
		for (tref c : expression_paths<node>(update)) {
			++paths;
			if (after) later.push_back(c);
			else after = c == clause;
		}
		// Union sides have no priority. One beside which the running part
		// stays whole goes first. Then comes one beside which every running
		// rule stays: it gives up goals alone, which no step shows, where
		// another side can break a rule at each step.
		if (!has_hidden_choice_constant<node>(update)) {
			// The inputs can pick the side as the run goes on, as in `(G F i)
			// -> (G F o)`: the whole update comes before one side of it.
			if (paths < 2) return;
			candidate whole{ together(update) };
			if (seen.insert(whole.fm).second)
				order.insert(order.begin(), std::move(whole));
			return;
		}
		statements old;
		const bool goals = old.read(part) && !old.rules.empty()
			&& !old.goals.empty();
		trefs sides = later;
		if (goals) sides.push_back(clause);
		list intact, rules_stay;
		auto take = [&](list& to, list::iterator at, candidate c) {
			std::erase_if(order, [&](const candidate& x) { return x.fm == c.fm; });
			seen.insert(c.fm);
			to.insert(at, std::move(c));
		};
		for (tref c : sides) {
			const tref whole = with_kept(
				unsqueeze_always(tau::build_wff_and(part, c)));
			take(intact, intact.end(), { whole });
			if (!goals) continue;
			trefs base = old.rules;
			base.push_back(c);
			take(rules_stay, c == clause ? rules_stay.begin() : rules_stay.end(),
				without_goals(std::move(base), old.goals, whole));
		}
		order.insert(order.begin(), rules_stay.begin(), rules_stay.end());
		order.insert(order.begin(), intact.begin(), intact.end());
	}

	// A later clause is revised only after all earlier candidates lost.
	void revise_next(size_t at) {
		while (!undecided && next < later.size()) {
			tref c = later[next++], by = nullptr;
			LOG_DEBUG << "Every candidate of the revision was refuted; "
				"revising by the next update clause: " << LOG_FM(c);
			auto alts = revise(c, by, false);
			if (!alts) continue;
			auto more = for_clause(*alts, by ? by : c, c);
			if (more.empty()) continue;
			order.insert(order.begin() + static_cast<std::ptrdiff_t>(at),
				more.begin(), more.end());
			break;
		}
	}

	// Goals that the rules alone do not ensure get two chances before
	// the fallback. Ask them alongside the rules, then at their first
	// possible steps, only if the game of the first attempt was lost.
	void goals_first(tref rules, const std::vector<rules_met>& met,
		const trefs& running, const trefs& brought)
	{
		auto first = beside_goals(rules, met, running, brought);
		for (candidate& c : first) {
			c.how = kind::whole_choice;
			seen.insert(c.fm);
			std::erase_if(order, [&](const candidate& x) { return x.fm == c.fm; });
		}
		first.push_back({ nullptr, kind::by_step, first.back().fm });
		order.insert(order.begin(), first.begin(), first.end());
	}

	// Keeping another goal only restricts the game. With all the others
	// kept the last would recreate the candidate already refuted.
	tref keep_goals(const candidate& c, size_t at) {
		if (c.running.size() < 2) return c.fm;
		trefs parts = c.base;
		for (tref goal : c.running) {
			if (parts.size() + 1 == c.base.size() + c.running.size()) break;
			parts.push_back(goal);
			if (steps.goal_game_won(with_kept(build_wff_and<node>(parts)))) continue;
			parts.pop_back();
			LOG_DEBUG << "Running goal given up, the game of the "
				"revision keeping it is not won: " << LOG_FM(goal);
		}
		if (parts.size() == c.base.size()) return c.fm;
		tref both = with_kept(build_wff_and<node>(parts));
		if (refuted.contains(both)) return c.fm;
		order.insert(order.begin() + static_cast<std::ptrdiff_t>(at + 1),
			candidate{ .fm = c.fm, .keeps_goals = both, .of_rules = c.of_rules });
		plan.info("the revision keeping every running goal is "
			"refuted; the running goals whose game is still "
			"won from the values already played are kept",
			{{label::value, truncate_for_message(hidden_free_text<node>(both))}});
		return both;
	}

	// A later clause may still give a winning operator.
	void note_weaker(size_t at) {
		if (weaker_noted || next < later.size()) return;
		bool lost = false;
		for (size_t i = 0; i < order.size(); ++i) {
			if (order[i].how != kind::pointwise) continue;
			if (i >= at) return;
			lost = lost || refuted.contains(order[i].fm);
		}
		if (!lost) return;
		plan.warning("the revision of the running specification by the "
			"update, update && ((ex [outputs] update && running) -> "
			"running) at every step, is unrealizable; a weaker "
			"candidate is tried",
			{{label::value, hidden_free_message<node>(order[at].fm)}});
		weaker_noted = true;
	}

	// An unknown input is tried for every value, then without the read.
	// Insert in reverse order. A loss even without the read rules out the
	// original, whose own game could otherwise pick a convenient value.
	bool first_steps(size_t at, tref update) {
		const tref fm = order[at].fm;
		if (!run.time_point || not_asked.contains(fm) || order[at].played) return true;
		order[at].played = fm == input.shifted ? update : steps.played(fm);
		written_steps less, every;
		if (!first_steps_written_out<node>(order[at].played, run.time_point,
			[&](tref f) { return steps.played(f); }, less, every))
		{
			plan.info("the first steps of the revised specification "
				"cannot hold with the values already played; the "
				"alternative is skipped", {{label::value,
					hidden_free_message<node>(fm)}});
			refuted.insert(fm);
			return false;
		}
		if (!less.fm) return true;
		asks_less.emplace(fm, less.fm);
		for (auto* version : { &less, &every }) {
			const tref written = version->fm;
			if (!seen.insert(written).second) continue;
			not_asked.emplace(written, std::move(version->left_out));
			if (update_alone.contains(fm)) update_alone.insert(written);
			const auto& c = order[at];
			order.insert(order.begin() + static_cast<std::ptrdiff_t>(at),
				candidate{ .fm = written, .how = c.how, .keeps_goals = c.keeps_goals,
					.met = c.met, .of_rules = c.of_rules });
		}
		return true;
	}

	bool eligible(size_t at) {
		const candidate& c = order[at];
		if (auto it = asks_less.find(c.fm); it != asks_less.end()
			&& refuted.contains(it->second))
		{
			plan.info("the revised specification is refuted without what "
				"reads an input the run did not read; the alternative is "
				"skipped", {{label::value, hidden_free_message<node>(c.fm)}});
			refuted.insert(c.fm);
			return false;
		}
		note_weaker(at);
		LOG_DEBUG << "Revised spec candidate for the data game: " << LOG_FM(c.fm);
		if (undecided && alone(c, c.fm)) {
			plan.info("an alternative of the revision is undecided, not "
				"refuted; the update alone is skipped",
				{{label::value, hidden_free_message<node>(c.fm)}});
			return false;
		}
		if (c.keeps_goals && !refuted.contains(c.keeps_goals)) {
			plan.info("the running goals are kept: the data game does not "
				"show that the revision keeping them is unrealizable; "
				"the alternative without them is skipped",
				{{label::value, hidden_free_message<node>(c.fm)}});
			return false;
		}
		return true;
	}

	// Rejected candidates keep their reports under a separate scope.
	// Only the failure that ends the search contributes an error code.
	code fold_failures(auto& into, size_t first_error = std::numeric_limits<size_t>::max()) {
		code failed = code::solver_error;
		for (size_t i = 0; i < failures.size(); ++i) {
			auto& [fm, rep] = failures[i];
			if (i < first_error) {
				append_rejected_candidate(into, "the update candidate was "
					"not accepted", hidden_free_text<node>(fm), std::move(rep));
				continue;
			}
			demote_errors_with_code(rep, code::unsat);
			failed = last_error_code(rep).value_or(failed);
			into.append(std::move(rep));
		}
		return failed;
	}

	// Stream failure ends the search. Keep the reports of rejected
	// candidates before the I/O error, after the opened streams on success.
	result<update_plan> open(typename revision_input::players players,
		tref revised, tref shown = nullptr)
	{
		result<update_plan> r;
		update_plan out;
		auto opened = run.open_candidate_streams(out, { revised, input.as_given });
		if (!opened.has_value()) {
			fold_failures(r);
			r.append(std::move(opened).report());
			return r;
		}
		plan.append(std::move(opened).report());
		LOG_DEBUG << "The revised spec has a strategy that plays it: " << LOG_FM(revised);
		fold_failures(plan);
		// An implied update can still bring a stream. Only this probe
		// has no new candidate and therefore no new constants.
		out.keeps_run = !shown && out.streams.inputs.size() == run.inputs.size()
			&& out.streams.outputs.size() == run.outputs.size();
		if (!shown || verdict_only) return r.with_value(std::move(out));
		out.ways = std::move(ways);
		out.spec_str = TAU_TO_STR(written_step_guards<node>(shown));
		out.prepared_update = tau::geth(input.shifted);
		out.written_update = tau::geth(input.update_ways.empty()
			? on_run_clock<node>(input.update, run.time_point) : input.shifted);
		if (!input.games.group && players.size() == 1)
			out.provider = std::move(players.front());
		else {
			players.insert(players.begin(), input.kept_parts.begin(), input.kept_parts.end());
			out.provider = std::make_shared<composite_step_provider<node>>(std::move(players));
		}
		return r.with_value(std::move(out));
	}

	static void tell_rules_met(update_plan& out, const std::vector<rules_met>& met) {
		for (const rules_met& x : met) out.revised.push_back({
			tau::geth(build_wff_always<node>(x.older)),
			tau::geth(build_wff_always<node>(x.by)), false, x });
	}

	// Try one player per output group. Goals, non-rules and missing
	// starts need a game of the whole. A lost start refuses the update.
	result<std::optional<update_plan>> play_rules(rules_that_stay<node> stay,
		const trefs& goals)
	{
		result<std::optional<update_plan>> r;
		if (!goals.empty()) return r.with_value(std::nullopt);
		// what the update leaves alone stands before the rules it brings
		std::vector<typename rules_that_stay<node>::one> rules;
		for (tref fm : input.untouched) {
			std::optional<rules_that_stay<node>> alone;
			const bool guarded = steps.guards_read(fm);
			if (const auto asks = steps.rule_steps(fm, nullptr, nullptr, guarded)) {
				TAU_TRY(alone, steps.revise_steps(
					std::vector<asked_steps>{ { tau::_T() } }, *asks, guarded));
			}
			if (!alone) return r.with_value(std::nullopt);
			std::ranges::move(alone->rules, std::back_inserter(rules));
		}
		stay.rules.insert(stay.rules.begin(), std::make_move_iterator(rules.begin()),
			std::make_move_iterator(rules.end()));
		typename revision_input::players players;
		bool lost = false;
		for (const auto& rule : stay.rules) {
			const tref text = build_wff_always<node>(rule.body);
			auto strategy = strategy_of_rule<node>(rule);
			auto start = steps.begin_rule(*strategy, text);
			if (!start) return r.with_value(std::nullopt);
			TAU_TRY(const bool won, std::move(*start));
			lost = lost || !won;
			if (!verdict_only)
				players.push_back(std::make_shared<data_game_step_provider<node>>(
					std::move(strategy), text, run.time_point));
		}
		if (lost) {
			r.warning(input.no_continuation);
			return r;
		}
		trefs statements;
		for (const auto& p : input.kept_parts) statements.push_back(p->spec->get());
		statements.push_back(stay.statement());
		const tref revised = unsqueeze_always(build_wff_and<node>(statements));
		TAU_TRY(auto out, open(std::move(players), revised, revised));
		if (!verdict_only) tell_rules_met(out, stay.met);
		return r.with_value(std::optional(std::move(out)));
	}

	// A candidate is displayed as given. The game reads fixed steps
	// and chooses new constants once. Only user choices go into the quote.
	struct trial {
		tref given, alt;
		tref before_choices = nullptr;
		std::vector<typename run_revision<node>::written_choice> choices = {};
		std::vector<std::pair<htref, htref>> brought = {};
		typename revision_steps::candidate_game game = {};
	};

	// Only a refutation permits dropping a goal. An undecided whole
	// choice may still be tried by its clauses. Any other doubt is final.
	result<bool> decide(trial& t, kind how) {
		result<bool> r;
		const size_t first_report = failures.size();
		auto unknown = [&](const char* why) -> result<bool> {
			if (how == kind::whole_choice) {
				r.info(std::string("the running specification with the whole "
					"update is not decided, ") + why
					+ "; the revision by the parts of the update follows",
					{{label::value, hidden_free_message<node>(t.given)}});
				return r.with_value(false);
			}
			const code failed = fold_failures(r, first_report);
			return r.with_error(failed, std::string("the updated specification "
				"could not be decided because ") + why,
				{{label::value, hidden_free_message<node>(t.given)}});
		};
		auto lost = [&](const char* why) -> result<bool> {
			refuted.insert(t.given);
			r.info(std::string(why) + "; the alternative is skipped",
				{{label::value, hidden_free_message<node>(t.alt)}});
			return r.with_value(false);
		};
		tref unread = nullptr;
		tref fm = steps.on_game_clock(t.alt, &unread);
		if (!fm) {
			if (unread && !dropped_named) {
				const int_t at = get_io_time_point<node>(unread);
				if (at < steps.oldest && !steps.played_value(unread)) {
					dropped_named = true;
					r.warning("the revision reads " + dropped_step(at, steps.oldest,
						get_var_name<node>(unread)),
						{{label::value, hidden_free_message<node>(t.alt)}});
				}
			}
			return unknown("the revised specification reads a fixed step already played");
		}
		if (const trefs fresh = constants_of<node>(fm); !fresh.empty()) {
			const tref told = steps.played_of_choices(fresh);
			fm = tau::build_wff_and(told, fm);
			auto condition = steps.values_won(fm);
			tref cond = condition.has_value() ? condition.value() : nullptr;
			if (!cond || tau::get(cond).equals_F()) {
				failures.emplace_back(t.alt, std::move(condition).report());
				if (!cond) return unknown("the data game does not give the "
					"values of the uninterpreted constants the revision brings");
				return lost("no values of the uninterpreted constants the "
					"revision brings win its game from the revision step");
			}
			append_as_warnings(r, std::move(condition).report());
			auto values = choose_constant_values<node>(cond, fresh);
			if (!values.has_value()) {
				const bool none = last_error_code(values.report()) == code::unsat;
				failures.emplace_back(t.alt, std::move(values).report());
				if (!none) return unknown("the values of the uninterpreted "
					"constants the revision brings could not be chosen");
				return lost("no values of the uninterpreted constants the "
					"revision brings meet the condition its game is won for");
			}
			t.brought = std::move(values.value());
			r.append(std::move(values).report());
			const auto chosen = constant_values<node>(t.brought, true);
			const auto visible = constant_values<node>(t.brought);
			fm = read_chosen_constants<node>(fm, chosen);
			if (visible.size() != t.brought.size())
				t.choices = run.clauses_with_choices(t.alt, visible, chosen, told);
			if (!visible.empty()) t.before_choices = t.alt;
			t.alt = read_chosen_constants<node>(t.alt, chosen);
			if (!constants_of<node>(fm).empty())
				return r.with_assert_check_error(code::internal_error,
					"an uninterpreted constant the revision brings got no value");
			LOG_DEBUG << "The revised specification the game plays, with "
				"the values of the constants it brings: " << LOG_FM(fm);
		}
		auto full = steps.solve_game(fm, t.game);
		if (!full.has_value() || !t.game.strategy) {
			failures.emplace_back(t.alt, std::move(full).report());
			// A loss with chosen values cannot rule out other values.
			if (!t.game.unrealizable || !t.brought.empty())
				return unknown("the data game found no strategy and "
					"did not refute the revision");
			return lost("the revised specification is not realizable from the "
				"values already played");
		}
		r.merge(std::move(full));
		if (auto it = not_asked.find(t.given); it != not_asked.end() && !it->second.empty())
			r.info("a statement of the revised specification reads a step "
				"the run has no value of; it asks nothing at that step",
				{{label::value, hidden_free_message<node>(build_wff_and<node>(it->second))}});
		if (auto& start = t.game.start; start) {
			TAU_TRY(const bool started, std::move(*start));
			if (!started) return r.with_assert_check_error(code::internal_error,
				"a game won from the values already played is lost from them",
				{{label::value, hidden_free_message<node>(t.alt)}});
		} else if (run.time_point > 0)
			r.info("the revised specification reads a step the run "
				"has no value of; it restarts, its game starting from "
				"values of its own", {{label::value, hidden_free_message<node>(t.alt)}});
		return r.with_value(true);
	}

	result<update_plan> winner(trial& t, const candidate& c, tref clause,
		const rule_revision& written)
	{
		result<update_plan> r;
		const tref revised = input.whole(t.alt);
		if (verdict_only) return open({}, revised, t.given);
		auto player = std::make_shared<data_game_step_provider<node>>(
			std::move(t.game.strategy), t.alt, run.time_point);
		TAU_TRY(auto out, open({ player }, revised, input.whole(t.given)));
		if (!input.games.group)
			out.solution = shared_optional<ltl_aba_solution<node>>(player->strategy->view);
		if (!t.brought.empty()) {
			out.constants = run.constants_;
			std::erase_if(out.constants, [&](const auto& old) {
				return std::ranges::any_of(t.brought, [&](const auto& x) {
					return tau::subtree_equals(x.first->get(), old.first->get()); }); });
			out.constants.insert(out.constants.end(), t.brought.begin(), t.brought.end());
		}
		if (t.before_choices) out.before_choices = tau::geth(input.whole(t.before_choices));
		out.choices = std::move(t.choices);
		if (const bool replaced = alone(c, t.given);
			clause && (replaced || c.how == kind::pointwise))
				out.revised.push_back({ tau::geth(part), tau::geth(clause), replaced });
		tell_rules_met(out, c.met);
		if (c.how == kind::by_rule) out.one_by_one = written;
		return r.with_value(std::move(out));
	}
};

/** @internal @copydoc interpreter::plan_data_game_update @endinternal */
template <NodeType node>
result<typename interpreter<node>::update_plan>
	interpreter<node>::plan_data_game_update(tref incoming,
		const assignment<node>& bound, bool verdict_only)
{
	result<update_plan> r;
	LOG_TRACE << "plan_data_game_update/update: " << LOG_FM(incoming);
	revision_input input{ *this };
	TAU_TRY(const tref running_spec, input.read(incoming, bound));
	const tref update = input.update;
	auto& shifted_update = input.shifted;
	revision_steps steps{ input };
	// Each past operator of a running rule has already read its history.
	const scoped_value past_from_start(ltl_past_from_start_time, true);
	const auto [revised_part, kept] = input.partition(as_it_stands(running_spec));
	LOG_DEBUG << "Running part revised by the update: "
		<< LOG_FM(revised_part) << ", part kept: " << LOG_FM(kept);
	const bool nothing_to_revise = tau::get(revised_part).equals_T();
	// The update clause the revision conjoins (the revision takes the
	// first clause that revises): its goals are the update's own.
	tref revised_clause = nullptr;
	std::optional<rules_that_stay<node>> stay;
	rule_revision one_by_one;
	tref rules_left = nullptr;
	trefs goals_beside, goals_brought;
	std::optional<std::vector<asked_steps>> older_asks, update_asks;
	past_as_outputs<node> remembered((int_t)time_point);
	std::vector<rule_ways> ways_after;
	// Where a past operator is left, the game goes on remembering for it.
	const bool clocked = (steps.guards_read(shifted_update) || steps.guards_read(revised_part))
		&& !holds_past_operator<node>(revised_part)
		&& !holds_past_operator<node>(shifted_update ? shifted_update : update);
	if (revision_by_rule && input.update_ways.empty() && !nothing_to_revise) {
		const tref rules = rules_alone<node>(revised_part),
			by = rules_alone<node>(shifted_update);
		if (rules && by) {
			TAU_TRY(one_by_one, revise_rule_by_rule<node>(rules, by,
				(int_t)time_point, written_rules_fm()));
		}
	}
	if (!one_by_one.body)
		older_asks = steps.rule_steps(revised_part, &goals_beside, &remembered, clocked);
	if (older_asks) { TAU_TRY(stay, steps.revise_ways(ways_after)); }
	if (!shifted_update) {
		TAU_TRY(shifted_update, prepare_update_at_time_point(update));
		if (!shifted_update) return r;
	}
	if (older_asks) update_asks = steps.rule_steps(clocked || nothing_to_revise
		? shifted_update : remembered.choices_as_rules(shifted_update),
		&goals_brought, &remembered, clocked);
	if (update_asks && (goals_brought.empty()
		|| (!nothing_to_revise && remembered.empty())))
	{
		std::optional<std::vector<asked_steps>> bits;
		if (!remembered.empty()) bits = steps.steps_of(remembered.rules());
		if (!stay && (bits || remembered.empty())) {
			TAU_TRY(stay, steps.revise_steps(*older_asks, *update_asks, clocked,
				{ remembered.names(), std::move(bits).value_or(std::vector<asked_steps>{}) }));
			if (stay) remembered.say_as_operators(*stay);
		}
		if (stay) rules_left = stay->statement();
		else if (!nothing_to_revise)
			r.info("what the running rules leave to the update is not "
				"decided from their meaning alone; the revision goes by "
				"their statements");
		// What the rules left meet by themselves stays unsaid.
		if (rules_left && !goals_brought.empty()) {
			const pwr_alternative<node> rule{ rules_left };
			trefs open;
			for (tref goal : goals_brought) {
				TAU_TRY(const bool met, pwr_rules_keep<node>(
					{ &rule, 1 }, goal, time_point, time_point));
				if (!met) open.push_back(goal);
			}
			goals_brought = std::move(open);
		}
		LOG_DEBUG << "The rules the update leaves: " << LOG_FM(rules_left);
	}
	// With a goal of the update beside them the rules left can have no program.
	const bool by_rules = rules_left && goals_brought.empty();
	steps.told_by_rules = by_rules || one_by_one.body;
	update_candidates search{ steps, r, revised_part, kept, verdict_only };
	// While every running rule can stay, its private constants are chosen again.
	if (const tref open = with_choices_written(revised_part, true); open != revised_part
		&& input.running_ways.empty() && input.update_ways.empty() && !one_by_one.body)
	{
		const scoped_value later_step(ltl_played_from_later_step, time_point > 0);
		const scoped_value planning(ltl_revision_planned, true);
		const scoped_value whole(steps.told_by_rules, false);
		const tref all = search.with_kept(unsqueeze_always(
			tau::build_wff_and(open, shifted_update)));
		typename update_candidates::trial trial{ all, steps.played(all) };
		TAU_TRY(const bool won, search.decide(trial, update_candidates::kind::whole_choice));
		if (won) {
			TAU_TRY(auto plan, search.winner(trial, { .fm = all }, nullptr, one_by_one));
			return r.with_assert_check_value(std::move(plan));
		}
	}
	std::optional<htrefs> revision;
	if (!nothing_to_revise && !steps.told_by_rules) {
		revision = search.revise(shifted_update, revised_clause, true);
		if (search.undecided) return r;
	}
	using candidate = typename update_candidates::candidate;
	using kind = typename update_candidates::kind;
	auto& candidates = search.order;
	search.ways = std::move(ways_after);
	if (by_rules)
		candidates = search.beside_goals(rules_left, stay->met, goals_beside);
	else if (one_by_one.body) search.by_definition(one_by_one, shifted_update);
	else if (nothing_to_revise)
		search.add(candidates, { .fm = search.with_kept(shifted_update),
			.of_rules = true });
	else search.first(revision, revised_clause, shifted_update);

	// Each game below plays its candidate from this step, as
	// pointwise_revision decides it: after step 0 without the identities
	// of the past rewrite that hold only at step 0.
	const scoped_value later_step(ltl_played_from_later_step, time_point > 0);
	const scoped_value planning(ltl_revision_planned, true);
	steps.asked.reset(); // The game reads the chosen way on its own clock.
	// Even an implied update can introduce streams.
	if (by_rules && stay->as_before) {
		TAU_TRY(auto plan, search.open({}, current_spec_fm()));
		if (plan.keeps_run)
			return r.with_assert_check_value(std::move(plan));
	}
	// the bits of past operators are no streams of the run
	if (by_rules && remembered.empty()
		&& !holds_past_operator<node>(rules_left))
	{
		TAU_TRY(auto plan, search.play_rules(std::move(*stay), goals_beside));
		if (plan) return r.with_assert_check_value(std::move(*plan));
	}
	if (rules_left && !by_rules)
		search.goals_first(rules_left, stay->met, goals_beside, goals_brought);
	// the update as a candidate holds it
	const tref update_asked = steps.played(shifted_update);
	for (size_t ci = 0;; ++ci) {
		if (ci == candidates.size() || candidates[ci].how == kind::last_resort)
			search.revise_next(ci);
		if (ci >= candidates.size()) break;
		if (candidates[ci].how == kind::by_side) {
			search.next_side(ci);
			continue;
		}
		if (candidates[ci].how == kind::by_step) {
			if (!search.refuted.contains(candidates[ci].keeps_goals)) continue;
			TAU_TRY(auto by_step, steps.revise_steps(*older_asks, *update_asks,
				clocked, {}, goals_brought));
			if (!by_step) continue;
			TAU_TRY(auto plan, search.play_rules(*by_step, goals_beside));
			if (plan) return r.with_assert_check_value(std::move(*plan));
			const auto more = search.beside_goals(by_step->statement(), by_step->met, goals_beside);
			candidates.insert(candidates.begin()
				+ static_cast<std::ptrdiff_t>(ci + 1), more.begin(), more.end());
			continue;
		}
		if (!search.first_steps(ci, update_asked) || !search.eligible(ci)) continue;
		// keep_goals can insert the retry immediately after this one.
		const tref given = search.keep_goals(candidates[ci], ci);
		const candidate& cand = candidates[ci];
		const tref alt = given == cand.fm && cand.played ? cand.played : steps.played(given);
		typename update_candidates::trial trial{ given, alt };
		TAU_TRY(const bool won, search.decide(trial, cand.how));
		if (!won) continue;
		if (!cand.of_rules) search.ways.clear();
		TAU_TRY(auto plan, search.winner(trial, cand, revised_clause, one_by_one));
		return r.with_assert_check_value(std::move(plan));
	}
	search.fold_failures(r);
	if (search.undecided) {
		r.warning("the updated specification could not be decided; "
			"no update was performed");
		last_update.reason = update_refusal::failed;
	} else r.warning("the updated specification is unsat; no update was "
		"performed");
	return r;
}

template <NodeType node>
bool interpreter<node>::refuse_unread_input_(report& to, tref offer) {
	// For the reason only: some values would have helped. The inputs are closed one after the
	// other, and the one that leaves no program is named.
	using tau = tree<node>;
	using expr = program_set_expr<node>;
	const text_of_its_own_scope alone;
	auto ask = steps_before_();
	ask.each_step = true;
	const auto chosen = chosen_constants();
	trefs reads, texts;
	auto known = [&](tref f) {
		const tref text = unplayed_steps<node>::at_first_step(read_chosen_constants<node>(f, chosen));
		const tref x = ask.with_samples(ask.fixed_values(text));
		for (tref v : tau::get(x).select_top([&](tref v) { return is_skipped_input<node>(v, ask); }))
			if (!subtree_vec_contains<node>(reads, v)) reads.push_back(v), texts.push_back(text);
		return x;
	};
	auto here = [&]() -> result<expr> {
		result<expr> r;
		if (tau::get(offer).is(tau::wff)) return r.with_value(expr::literal(known(offer)));
		TAU_TRY(const auto whole, program_set_of_term<node>(offer));
		return program_set_detail::map_literals<node>(whole, [&](tref f) {
			return result<tref>{}.with_value(known(f)); });
	}();
	if (!here.has_value() || reads.empty()) return false;
	size_t closed = 0;
	auto remains = [&]() -> result<bool> {
		auto others = ask;
		others.read = [&](tref v, int_t j) {
			for (size_t i = 0; i < closed; ++i)
				if (tau::subtree_equals(reads[i], v)) return typename unplayed_steps<node>::sample{};
			return ask.read(v, j);
		};
		auto x = at_some_reading<node>(here.value(), others);
		if (!x.has_value()) return {};
		if (!closed) return api<node>::program_set_realizable(x.value());
		auto all = for_every_unread_set<node>(x.value(), ask);
		if (!all.has_value()) return {};
		return api<node>::program_set_realizable(all.value().positive());
	};
	// Failure to decide a prefix cannot implicate the next input.
	for (; closed < reads.size(); ++closed) {
		const auto some = remains();
		if (!some.has_value()) return false;
		if (!some.value()) break;
	}
	if (!closed) return false;
	name_unread_input_(to, texts[closed - 1], ask.read(reads[closed - 1], 0).value);
	return true;
}

template <NodeType node>
void interpreter<node>::name_unread_input_(report& to, tref update, tref read) {
	using tau = tree<node>;
	last_update.reason = update_refusal::history;
	auto reads_it = [&](tref v) { return is_child<node, tau::io_var>(v)
		&& get_var_name<node>(v) == get_var_name<node>(read); };
	int_t first = 1;
	for (tref v : tau::get(update).select_top(reads_it))
		first = std::max(first, first_step_with_value_(v));
	if (history_.given) {
		to.error(code::invalid_argument, "no program fits every reading of "
			+ get_var_name<node>(read) + " at step " + std::to_string(get_io_time_point<node>(read))
			+ ", whose value was not given. Give the value after `after`, "
			+ guard_or_star<node>(update, "formula", first),
			{{label::value, truncate_for_message(TAU_TO_STR(read))}});
		return;
	}
	to.warning(std::string("the update reads an input at a step at which the run "
		"did not read it, and no output fits every value it may have had there: ")
		+ guard_or_star<node>(update, "update", first)
		+ "; no update was performed",
		{{label::value, truncate_for_message(TAU_TO_STR(read))}});
}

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

template <NodeType node>
tref interpreter<node>::written_rules_fm() const {
	return rules_written_ ? rewriter::replace<node>(
		read_chosen_constants<node>(rules_written_->get(), constants_), memory)
		: nullptr;
}

template <NodeType node>
std::optional<rules_given_way> interpreter<node>::change_of(
	const typename update_plan::revised_part& part, tref& body, tref& by) const
{
	auto body_of = [](tref clause) {
		tref aw = pwr_always_part<node>(clause);
		return aw ? tau::trim2(aw) : nullptr;
	};
	body = body_of(part.before->get());
	if (!body) body = tau::_T();
	by = body_of(part.by->get());
	if (!by) return std::nullopt;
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
		if (!found.has_value()) return std::nullopt;
		g = std::move(found.value());
		if (part.met) g.rules = part.met->changed, g.free = part.met->free;
	}
	return g;
}

template <NodeType node>
htref interpreter<node>::quoted_after(tref planned, const update_plan& plan) const {
	// New choices have their whole candidate. A name already held was
	// read at its value before revision, in both the run and the update.
	if (plan.before_choices) planned = plan.before_choices->get();
	if (!planned || constants_.empty()) return plan.before_choices;
	const tref update = plan.read_update->get();
	if (!quoted_spec_ && !tau::get(update).find_top(is_uconst<node>))
		return plan.before_choices;
	const tref running = quoted_spec_ ? quoted_spec_->get() : current_spec_fm();
	const auto chosen = constant_values<node>(constants_);
	if (chosen.empty()) return plan.before_choices;
	const auto kept = cut_clauses<node>(planned, clause_view::visible);
	// A replacement can say the same thing at the run's values. Its
	// symbols come from the update alone, even in that case.
	std::set<std::string> replaced;
	for (const auto& part : plan.revised)
		if (part.replaced)
			for (tref o : select_output_vars<node>(part.before->get()))
				replaced.insert(get_var_name<node>(o));
	if (plan.one_by_one) for (const auto& g : plan.one_by_one->given)
		if (g.where && tau::get(g.where).equals_T())
			replaced.insert(g.rules.begin(), g.rules.end());
	subtree_set<node> named, plain, covered;
	// Keep a statement with its symbols only when its specialization
	// survived whole. A constraint on constants alone can have become T.
	// Never replace a chosen value by a name. Two distinct statements
	// can specialize to the same clause, including a literal clause.
	for (bool old : { true, false }) {
		tref source = old ? running : on_run_clock<node>(update, time_point);
		for (tref c : cut_clauses<node>(source, clause_view::visible)) {
			if (has_hidden_choice_constant<node>(c)) continue;
			if (old && !replaced.empty()
				&& std::ranges::any_of(select_output_vars<node>(c), [&](tref o) {
					return replaced.contains(get_var_name<node>(o)); })) continue;
			const tref written = with_played_values(c, true);
			// The whole rule supplied the guard for each image before
			// the clauses were cut. The partial revision below uses
			// exactly the same named constants.
			const tref played = read_chosen_constants<node>(written, chosen);
			if (played == written) {
				plain.insert(written);
				continue;
			}
			if (!tau::get(played).equals_T()) {
				const auto parts = cut_clauses<node>(played, clause_view::visible);
				if (parts.empty() || !std::ranges::all_of(parts,
					[&](tref x) { return kept.contains(x); })) continue;
				covered.insert(parts.begin(), parts.end());
			}
			named.insert(written);
		}
	}
	std::set<std::string> ruled_before;
	// A fixed output already played and an elapsed clock leave no
	// rule to give way. Group the surviving rules on the same suffix.
	const tref live = with_constraints_decided_from<node>(running, time_point);
	for (tref o : select_output_vars<node>(live))
		if (!is_io_initial<node>(o) || get_io_time_point<node>(o) >= time_point)
			ruled_before.insert(get_var_name<node>(o));
	// A partially replaced rule survives on the complement of the
	// conflict condition. Put that guard round the original words,
	// together with the new rule. The normalizer may have combined or
	// split their clauses, so verify their joint specialization.
	auto partial = [&](const rules_given_way& g) {
		auto splits = [](tref where) {
			return !tau::get(where).equals_T() && !tau::get(where).equals_F()
				&& !reads_hidden<node>(where); };
		if (g.rules.empty() || (g.where && !splits(g.where))) return;
		const auto brought = cut_clauses<node>(on_run_clock<node>(update, time_point),
			clause_view::visible);
		auto outputs_of = [](tref c) {
			std::set<std::string> outs;
			if (tau::get(c).child_is(tau::wff_always))
				for (tref o : pwr_step_outputs<node>(tau::trim2(c)))
					outs.insert(get_var_name<node>(o));
			return outs;
		};
		// An output that no running rule binds has none to give way. It
		// belongs to the rules that the update ties it to.
		std::set<std::string> group = g.rules;
		auto in_group = [&](const std::string& o) { return group.contains(o); };
		for (size_t size = 0; size != group.size();) {
			size = group.size();
			for (tref c : brought) {
				const auto outs = outputs_of(c);
				if (std::ranges::any_of(outs, in_group)
					&& std::ranges::all_of(outs, [&](const std::string& o) {
						return in_group(o) || !ruled_before.contains(o); }))
							group.insert(outs.begin(), outs.end());
			}
		}
		auto relevant = [&](tref c) {
			const auto outs = outputs_of(c);
			return !outs.empty() && std::ranges::all_of(outs, in_group);
		};
		trefs old, added, now, clauses;
		for (tref c : cut_clauses<node>(live, clause_view::visible))
			if (relevant(c)) old.push_back(tau::trim2(c));
		if (old.empty()) return;
		const tref original = build_wff_and<node>(old);
		for (tref c : brought) if (relevant(c)) added.push_back(tau::trim2(c));
		for (tref c : kept) if (relevant(c)) {
			clauses.push_back(c);
			now.push_back(tau::trim2(c));
		}
		if (added.empty() || now.empty()) return;
		// Asked of the rules as written, the condition names their constants, too. With the
		// chosen values in it the text would be wrong for any other value.
		const tref by = build_wff_and<node>(added);
		if (original == read_chosen_constants<node>(original, chosen)
			&& by == read_chosen_constants<node>(by, chosen)) return;
		auto found = rules_given_way_to<node>(original, by, (int_t)time_point);
		if (!found.has_value()) return;
		tref where = found.value().where;
		if (!where) {
			// Beside arithmetic the condition of the whole part is not
			// asked. These few rules can still give it, from what the
			// update leaves to them for some value of its new outputs.
			trefs own = pwr_step_outputs<node>(by);
			std::erase_if(own, [&](tref o) {
				return g.rules.contains(get_var_name<node>(o)); });
			tref left = by;
			if (!own.empty()) {
				const auto some = normalize_non_temp<node>(
					tau::build_wff_ex_many(own, by));
				if (!some.has_value()) return;
				left = some.value();
			}
			const auto ruled = revise_rule_by_rule<node>(original, left,
				(int_t)time_point, original);
			if (!ruled.has_value() || !ruled.value().body) return;
			where = tau::_F();
			for (const rules_given_way& x : ruled.value().given)
				where = build_wff_or<node>(where, x.where);
		}
		if (!splits(where)) return;
		added.push_back(tau::build_wff_or(where, original));
		const tref written = with_played_values(build_wff_and<node>(added), true);
		const tref specialized = read_chosen_constants<node>(written, chosen);
		const tref actual = with_played_values(build_wff_and<node>(now), true);
		if (!are_nso_equivalent<node>(specialized, actual).value_or(false)) return;
		named.insert(tau::build_wff_always(written));
		covered.insert(clauses.begin(), clauses.end());
		// The guarded group already includes the plain update.
		for (tref c : clauses) plain.erase(c);
	};
	if (plan.one_by_one) for (const auto& g : plan.one_by_one->given) partial(g);
	for (const auto& part : plan.revised) if (!part.replaced) {
		tref body, by;
		if (auto g = change_of(part, body, by)) partial(*g);
	}
	if (named.empty()) return plan.before_choices;
	trefs clauses(named.begin(), named.end());
	for (tref c : kept)
		if (!covered.contains(c) || plain.contains(c)) clauses.push_back(c);
	for (tref c : cut_clauses<node>(planned, clause_view::hidden)) clauses.push_back(c);
	return tau::geth(build_wff_and<node>(clauses));
}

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
		tref body, by;
		auto change = change_of(part, body, by);
		if (!change) continue;
		auto g = std::move(*change);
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

template <NodeType node>
void interpreter<node>::keep_written_terms(tref planned, const update_plan& plan) {
	// A constant word chosen before the first input can be the only
	// prediction of a game. It too stands for the saved public term.
	std::string added;
	if (!pending_.hidden.empty()) added = hidden_prefix_of(pending_.hidden.front());
	else if (pending_.update) {
		const auto own = hidden_prefixes<node>(pending_.update->get());
		if (own.size() == 1) added = *own.begin();
	}
	if (!added.empty()) written_terms_[added] = { pending_.term, time_point, {},
		pending_.term ? "" : "the path classes have no finite written key" };
	const tref old = current_spec_fm();
	const tref previous = with_choices_written(old);
	keep_choices(planned, plan);
	const tref written = with_choices_written(planned);

	const auto prefixes = hidden_prefixes<node>(written);
	if (planned && !written_terms_.empty() && (pending_.term || !prefixes.empty())) {
		// Match each clause both as written and at the values played.
		auto add = [&](std::set<tref>& to, tref fm, clause_view view) {
			if (!fm) return;
			for (tref c : cut_clauses<node>(fm, view)) to.insert(c);
			if (tref played = with_played_values(fm); played != fm)
				for (tref c : cut_clauses<node>(played, view)) to.insert(c);
		};
		// A hidden clause must come whole from either operand. Matching
		// only after fixing a prediction changes the complement's meaning.
		std::set<tref> whole, bound, now;
		add(whole, previous, clause_view::hidden);
		if (plan.prepared_update) add(whole, plan.prepared_update->get(), clause_view::hidden);
		if (previous != old) add(bound, old, clause_view::hidden);
		for (tref h : cut_clauses<node>(written, clause_view::hidden)) {
			if (whole.contains(h)) continue;
			for (const auto& prefix : hidden_prefixes<node>(h)) {
				auto it = written_terms_.find(prefix);
				if (it == written_terms_.end() || !it->second.unwritable.empty()) continue;
				it->second.unwritable = bound.contains(h)
					? "a revision after the update fixed the first value of "
						"the input path its complement predicts, as the run chose it"
					: "a revision combined the statements of a union or "
						"complement value with other statements into one";
			}
		}

		// Remember the visible clauses as the first player held them.
		add(now, written, clause_view::visible);
		if (!spec_revision_ && written_terms_.contains("w_ps"))
			for (tref c : cut_clauses<node>(old, clause_view::visible))
				written_terms_.at("w_ps").visible.push_back(tau::geth(c));
		if (!added.empty() && plan.prepared_update) {
			auto& visible = written_terms_.at(added).visible;
			const auto values = constant_values<node>(plan.constants);
			for (tref c : cut_clauses<node>(plan.prepared_update->get(), clause_view::visible)) {
				if (!now.contains(c)) {
					const tref played = read_chosen_constants<node>(c, values);
					if (now.contains(played)) c = played;
					else if (tref fixed = with_played_values(played); now.contains(fixed))
						c = fixed;
				}
				visible.push_back(tau::geth(c));
			}
		}
		// Showing a term whole would put back a visible rule that gave way.
		auto kept = [&](const htref& clause) {
			if (now.contains(clause->get())) return true;
			const tref p = with_played_values(clause->get());
			return now.contains(p) || tau::get(p).equals_T();
		};
		for (const auto& prefix : prefixes) {
			if (prefix == added) continue;
			auto it = written_terms_.find(prefix);
			if (it == written_terms_.end()) continue;
			auto& term = it->second;
			if (term.unwritable.empty() && !std::ranges::all_of(term.visible, kept))
				term.unwritable = "a revision changed a statement of a union or "
					"complement value after it took effect, and the value is shown as written";
		}
	}
	quoted_spec_ = quoted_after(written, plan);
}

/** @internal @copydoc interpreter::update @endinternal */
template <NodeType node>
result<bool> interpreter<node>::update(tref update) {
	return check_update_(update, true);
}

template <NodeType node>
result<bool> interpreter<node>::check_update_(tref update, bool apply,
	std::vector<lost_statement<node>>* lost)
{
	bool_carrier_scope<node> carrier(bool_carrier_);
	run_values_scope run_values;
	result<bool> r;
	if (apply) {
		LOG_TRACE << "update/update: " << LOG_FM(update);
	} else {
		last_update = update_result::nothing(spec_revision_);
		if (!update) return r.with_assert_check_value(true);
	}
	whole_or_nothing applied(*this);
	last_update = update_result::refused(spec_revision_);
	// Only update consumes a compilation. Its hidden streams stay registered
	// on commit, and a compilation of another value expires before planning.
	if (apply && (!pending_.update || pending_.update->get() != update))
		drop_pending_hidden_streams();
	struct pending_scope {
		interpreter& run;
		bool consume;
		~pending_scope() { if (consume) run.drop_pending_hidden_streams(); }
	} pending{ *this, apply };
	run_session_scope<node> session(ctx);
	// Read while the running specification is the one the update came from.
	trefs update_texts = apply ? input_texts_of(update) : trefs{};
	tref over_unread = apply && pending_.over_unread ? pending_.over_unread->get() : nullptr;
	auto trial = plan_update(update, !apply && !lost, over_unread);
	if (over_unread && !trial.has_value() && !trial.report().has_error()
		&& !last_update.reason && refuse_unread_input_(r.report(), over_unread))
	{
		if (r.has_error()) return r;
		applied.keep();
		return r.with_value(false);
	}
	auto plan = r.merge_take(std::move(trial));
	if (!plan) {
		// An ordinary refusal has a verdict. A failed question has only its report.
		if (r.has_error()) {
			if (!last_update.reason) last_update.reason = report_has_code(
				r.report(), code::type_error) ? update_refusal::type : update_refusal::failed;
			return r;
		}
		applied.keep();
		return r.with_value(false);
	}
	const bool changes = !plan->keeps_run;
	if (changes && lost) { TAU_TRY(*lost, lost_statements_(*plan)); }
	if (!apply || !changes) {
		if (apply) {
			LOG_INFO << "The running specification says this already.\n\n";
			given_ = given_after_(plan->read_update->get(), false);
		}
		last_update = update_result::accepted(spec_revision_, changes);
		applied.keep();
		return r.with_assert_check_value(true);
	}
	const tref planned = provider_spec_fm<node>(plan->provider);
	keep_written_terms(planned, *plan);
	{
		rule_ways asked;
		asked.add<node>(update);
		std::erase_if(open_ways_, [&](const rule_ways& x) {
			return x.shares(asked.outputs); });
		std::ranges::move(plan->ways, std::back_inserter(open_ways_));
	}
	// The warning measures the candidate before hiding internal choices.
	// The report gives the size of the text actually shown.
	const size_t candidate_size = plan->spec_str.size();
	auto& shown = plan->spec_str;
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
		&& candidate_size > spec_size_warn_threshold)
		LOG_WARNING << "Updated specification size "
			<< candidate_size << " chars exceeds the "
			"spec-size-warn threshold "
			<< spec_size_warn_threshold << "\n";
	auto given = given_after_(plan->read_update->get(), true);
	// The files of new outputs are held open, and only then emptied,
	// before anything changes (rebuild_outputs defers them): a file that
	// cannot be opened leaves the interpreter and every file as they were,
	// and a plan that is dropped leaves the files.
	if (auto opened = open_deferred_outputs(plan->streams.outputs);
		!opened.has_value())
	{
		r.merge(std::move(opened));
		return r;
	}
	// Commit: every component was validated by plan_update, so nothing
	// below can fail and leave the interpreter half-updated.
	ctx = std::move(plan->ctx);
	// the hidden streams of a compiled update stay registered
	pending_.hidden.clear();
	given_ = std::move(given);
	keep_written_rules(written_rules_after(*plan));
	// The constants the update brought, printed in the order of its text.
	update_texts.push_back(update);
	for (tref text : update_texts)
		add_constants_in_text_order<node>(text, constant_order_);
	if (!plan->constants.empty()) {
		std::vector<std::pair<htref, htref>> brought;
		// The plan starts with the constants already held.
		for (size_t j = constants_.size(); j < plan->constants.size(); ++j) {
			const auto& cv = plan->constants[j];
			if (std::ranges::none_of(constants_, [&](const auto& old) {
				return tau::subtree_equals(old.first->get(), cv.first->get()); }))
					brought.push_back(cv);
		}
		print_chosen_constants<node>(std::move(brought), constant_order_);
		constants_ = std::move(plan->constants);
	}
	last_update = update_result::accepted(spec_revision_, true);
	spec_revision_ = last_update.revision_after;
	// the streams of the run before this revision
	const auto had = stream_names_();
	static_cast<run_streams<node>&>(*this) = std::move(plan->streams);
	for (const std::string& name : stream_names_())
		if (!had.contains(name))
			stream_since_.insert_or_assign(name, (int_t)time_point);
	// one that leaves is still a stream that the run had
	for (const std::string& name : had) stream_since_.try_emplace(name, 0);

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
	return check_update_(psi, false);
}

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

template <NodeType node>
result<update_preview<node>> interpreter<node>::preview(tref psi) {
	result<update_preview<node>> r;
	std::vector<lost_statement<node>> lost;
	if (!r.merge_take(check_update_(psi, false, &lost))) return r;
	return r.with_value(update_preview<node>{ last_update, std::move(lost) });
}

template <NodeType node>
std::vector<given_statement<node>> interpreter<node>::statements_of_(tref fm,
	const int_t step)
{
	using tau = tree<node>;
	std::vector<given_statement<node>> found;
	auto last_step = [](tref s) -> int_t {
		int_t last = last_fixed_step<node>(s);
		if (is_fact_of_steps<node>(s)) return last;
		if (!tau::get(s).child_is(tau::wff_always)
			|| goal_body_nests_temporal<node>(tau::trim2(s))) return -1;
		last = std::max(last, last_constraint_change<node>(s));
		// every step past the numbers is the same
		return last >= 0 && tau::get(asked_at_step<node>(tau::trim2(s),
			last + 1)).equals_T() ? last : -1;
	};
	auto add = [&](tref s) {
		if (tau::get(s).equals_T() || std::ranges::any_of(found,
			[&](const given_statement<node>& g) {
				return tau::subtree_equals(g.formula->get(), s); })) return;
		found.push_back({ tau::geth(s), tau::geth(s), step, last_step(s) });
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

template <NodeType node>
std::shared_ptr<const std::vector<given_statement<node>>>
	interpreter<node>::given_after_(tref update, bool changes)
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
	const auto initial = given_ ? std::vector<given_statement<node>>{}
		: statements_of_(current_spec_fm(), 0);
	for (const auto& g : given_ ? *given_ : initial) {
		if (g.last >= 0 && g.last < time_point) continue;
		const tref now = with_constraints_decided_from<node>(g.formula->get(), time_point);
		if (tau::get(now).equals_T()) continue;
		anew.push_back(now != g.formula->get());
		given.push_back(g);
		if (anew.back()) given.back().formula = tau::geth(now);
	}
	auto brought = statements_of_(with_played_values(
		on_run_clock<node>(update, time_point)), time_point);
	if (changes && pending_.term && !brought.empty()) {
		trefs clauses;
		for (const auto& s : brought) clauses.push_back(s.formula->get());
		brought = { { tau::geth(tau::build_wff_and(clauses)), pending_.term,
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
	return std::make_shared<const std::vector<given_statement<node>>>(std::move(kept));
}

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
	// A revision cannot take back a goal that has been met.
	subtree_set<node> met;
	for (const auto& [goal, start] : running_goals(running_statements()))
		if (tau::get(goal).child_is(tau::wff_sometimes)
			&& goal_fulfilled(goal, start)) met.insert(goal);
	auto still_asked = [&](tref fm) {
		if (met.empty()) return fm;
		trefs conjuncts;
		::idni::tau_lang::gather_top_conjuncts<node>(fm, conjuncts);
		std::erase_if(conjuncts, [&](tref c) {
			return std::ranges::any_of(get_dnf_wff_clauses<node>(c),
				[&](tref way) { return met.contains(way); }); });
		return conjuncts.empty() ? tau::_T() : tau::build_wff_and(conjuncts);
	};
	// Streams are compared as trees: what is asked today, after the update and by a
	// statement reads them all at one time variable. A formula that reads ahead
	// stays as it is, and one with a time constraint on a variable of another name.
	auto reads_ahead = [](tref fm) {
		return std::ranges::any_of(tau::get(fm).select_top(
			is_child<node, tau::io_var>), is_io_ahead<node>); };
	tref time = nullptr;
	auto at_one_time = [&](tref fm) {
		if (reads_ahead(fm)) return fm;
		if (!time) time = time_variable_of<node>(trefs{ fm });
		if (!time || (relative_time_variable<node>(fm) != get_var_name<node>(time)
			&& tau::get(fm).find_top(is<node, tau::ctnvar>))) return fm;
		return read_at_time<node>(fm, time);
	};
	// A specification as its player holds it, without the goals that are
	// met, and its outputs; nullptr when the player holds none.
	struct played_spec {
		tref fm = nullptr;
		names outs;
		bool goal = false;
		std::optional<tref> step;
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
	played_spec today = played_by(provider_), after = played_by(plan.provider);
	if (today.fm && after.fm && tau::subtree_equals(today.fm, after.fm))
		return r.with_value(std::vector<lost_statement<node>>{});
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
	// Every statement about a player's outputs compares against the same
	// step. A null result means we must compare whole traces instead.
	auto step_of = [&](played_spec& p, bool relevant) -> tref {
		if (!relevant) return tau::_T();
		if (!p.step) p.step = asked_of(p.fm);
		return *p.step;
	};
	auto follows = [&](const played_spec& p, bool relevant, tref s) {
		const tref fm = relevant ? unsqueeze_always(p.fm) : tau::_T();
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
	const auto initial = given_ ? std::vector<given_statement<node>>{}
		: statements_of_(current_spec_fm(), 0);
	for (const auto& given : given_ ? *given_ : initial) {
		// at the values of the constants the run has chosen
		tref s = at_one_time(with_played_values(given.formula->get()));
		const names outs = outputs_of(s);
		const bool before = meet(outs, today.outs), later = meet(outs, after.outs);
		if (!before && !later) continue;
		// A goal is broken by no single step, and a term by none of its
		// clauses alone: such a statement is asked about along whole traces.
		if (given.of_term) s = for_some_choice(s, given.step >= time_point);
		const tref asked = given.of_term || !is_always_only<node>(s) ? nullptr : asked_of(s);
		const tref step_today = asked ? step_of(today, before) : nullptr;
		const tref step_after = asked ? step_of(after, later) : nullptr;
		if (!asked || !step_today || !step_after) {
			TAU_TRY(const bool holds, follows(today, before, s));
			if (!holds) continue;
			TAU_TRY(const bool stays, follows(after, later, s));
			if (!stays) whole.push_back({ given, true, nullptr });
			continue;
		}
		tref broken = tau::build_wff_neg(asked);
		tref lost = tau::build_wff_and(step_after, broken);
		TAU_TRY(const bool loses, can_hold_from_here_(lost));
		if (!loses) continue;
		// the goals beside the always statements can keep it all the same
		if (after.goal && later) {
			TAU_TRY(const bool stays, follows(after, later, s));
			if (stays) continue;
		}
		TAU_TRY(tref where, pwr_exists_current_outputs<node>(lost));
		tref already = tau::build_wff_and(step_today, broken);
		TAU_TRY(bool lost_some, can_hold_from_here_(already));
		if (lost_some && today.goal && before) {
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

template <NodeType node>
void interpreter<node>::record_offered_rule(const std::string& stream,
	int_t step, const std::string& line, tref value, report&& free_time)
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
	offered_rules.push_back({ stream, step, tau::geth(value), std::move(free_time) });
}

template <NodeType node>
tref interpreter<node>::rule_not_carried() const {
	if (offered_rules.empty()) return nullptr;
	const auto reads = update_carrying_reads<node>(current_spec_fm(),
		time_point - 1);
	for (const offered_rule& o : offered_rules)
		if (reads.contains({ o.stream, o.step })) return o.value->get();
	return nullptr;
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
static tref pwr_always_part(tref clause, trefs* goals) {
	trefs bodies;
	tref always = nullptr;
	revision_statements<node>(clause, bodies, goals, nullptr, &always);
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

// Equal reach aligns the first and last steps of both rules. Checking
// each conjunct directly also works on arithmetic, where we skip the
// solver check. This keeps a rule written back through u from growing.
template <NodeType node>
static bool pwr_always_parts_imply(std::span<const pwr_alternative<node>> alts, tref clause) {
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
	for (const auto& alt : alts) {
		const tref aw = alt.always;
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

// Whether each step of a run that plays the alternatives @p alts from step
// @p played_from on meets the update clause @p clause, asked from step
// @p start on, whatever was played before @p start.
// Check one step for all histories allowed by the alternatives since
// @p played_from. Account for changes of alternative, earlier rules and
// steps already played. Move both formulas to the same time origin.
//
// Use the always parts of the alternatives. Check a goal at the first
// played step with its required lookback in the run of the clause
// (goal_body_at). When the check cannot establish the implication,
// keep the clause in the specification.
template <NodeType node>
result<bool> pwr_each_step_meets(std::span<const pwr_alternative<node>> alts, tref clause,
	const int_t start, const int_t played_from)
{
	using tau = tree<node>;
	result<bool> r;
	if (alts.empty()) return r.with_value(false);
	auto reads_other_steps = [](tref fm) {
		return tau::get(fm).find_top([](tref n) {
			const auto& t = tau::get(n);
			return is_temporal_quantifier<node>(n)
				|| t.is(tau::wff_once) || t.is(tau::wff_historically)
				|| t.is(tau::wff_since) || t.is(tau::wff_trigger);
		}) != nullptr;
	};
	trefs bodies, statements;
	for (const auto& a : alts) bodies.push_back(a.always ? tau::trim2(a.always) : tau::_T());
	::idni::tau_lang::gather_top_conjuncts<node>(clause, statements);
	tref played = tau::build_wff_or(bodies);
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
	const auto played_then = moved(played);
	if (!played_then) return r.with_value(false);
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
				earlier(played_then, i)));
		tref played_there = tau::build_wff_and(steps);
		for (tref s : statements) {
			const auto body = moved(tau::trim2(s));
			if (!body) return r.with_value(false);
			tref where = tau::get(s).child_is(tau::wff_always)
				? from(first)
				: tau::build_wff_ctn_eq(tau::get(tau::ctnvar, "t"),
					at(std::max(first_played, first
						+ get_deepest_lookback<node>(body))));
			asked.push_back(tau::build_wff_imply(
				tau::build_wff_and(where, played_there), body));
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
result<bool> pwr_rules_keep(std::span<const pwr_alternative<node>> alts, tref clause,
	const int_t start, const int_t played_from)
{
	using tau = tree<node>;
	if (alts.size() != 1 || (!has_past_operators<node>(clause)
		&& !has_past_operators<node>(alts.front().clause)))
			return pwr_each_step_meets<node>(alts, clause, start, played_from);
	auto [rules, asked, past] = compared_after_every_past<node>(
		alts.front().clause, clause, start);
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
		return tau::get(f).find_top([](tref m) {
			return tau::get(m).is(tau::wff) && is_binary_temporal(get_temporal_op<node>(m));
		}) != nullptr;
	};
	if (has_nested_temporal(update) || has_nested_temporal(running)) {
		LOG_DEBUG << "Nested temporal operators: the full temporal "
			"algorithm revises";
		TAU_TRY(tref rev, pointwise_revision_temporal<node>(
			running, update, start_time));
		if (!rev) return r.with_error(code::internal_error,
			"temporal revision produced no formula");
		if (tau::get(rev).equals_F())
			return r.with_assert_check_value(std::nullopt);
		revised_clause = update;
		return r.with_assert_check_value(
			std::optional<htrefs>(htrefs{ tau::geth(rev) }));
	}

	// Keep the original paths for an implied update. Alternatives
	// differing only in expired constraints revise as one.
	const bool trivial = tau::get(update).equals_T();
	htrefs unchanged;
	std::vector<pwr_alternative<node>> parts;
	for (tref c : expression_paths<node>(running)) {
		if (!tau::get(c).equals_F()) unchanged.push_back(tau::geth(c));
		if (trivial) continue;
		c = pwr_without_past_constraints<node>(c, start_time);
		if (!tau::get(c).equals_F() && std::ranges::none_of(parts,
			[&](const auto& a) { return tau::subtree_equals(a.clause, c); }))
				parts.push_back({ c });
	}
	// If the update is T, nothing changes
	if (trivial) {
		LOG_DEBUG << "The update is T: the alternatives stay unchanged";
		revised_clause = update;
		return r.with_assert_check_value(std::optional(std::move(unchanged)));
	}
	const bool any_always = std::ranges::any_of(parts,
		[](const auto& a) { return a.always != nullptr; });
	// One satisfiability memo per factored revision — the clause,
	// sometimes-conjunction and gate checks repeat identical hash-consed
	// (formula, start_time) queries, each a subprocess on temporal
	// content (see pointwise_revision.h for the delegated-path twin).
	pwr_sat_memo memo;
	for (tref clause : expression_paths<node>(update)) {
		trefs upd_sometime;
		tref upd_always = pwr_always_part<node>(clause, &upd_sometime);

		// Check if the update by itself is sat from current time point onwards
		// taking the memory into account
		TAU_TRY(bool clause_sat, pwr_memo_sat<node>(clause,
			start_time, &memo));
		if (!clause_sat) {
			LOG_DEBUG << "Update clause unsat from step " << start_time
				<< ", skipped: " << LOG_FM(clause);
			continue;
		}
		LOG_DEBUG << "Update clause to revise with: " << LOG_FM(clause);

		// An update already implied by the running spec is a no-op;
		// conjoining it anyway re-embeds it verbatim and feeds the
		// per-update growth.
		// Try the syntactic implication first. Only arithmetic-free
		// clauses also get the solver check.
		bool spec_implies_clause = pwr_always_parts_imply<node>(parts, clause);
		if (!spec_implies_clause
			&& std::ranges::none_of(parts, [](const auto& a) {
				return a.always && pwr_contains_arith_content<node>(a.always); })
			&& !pwr_contains_arith_content<node>(clause)) {
			auto impl = pwr_rules_keep<node>(parts, clause,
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
				std::optional(std::move(unchanged)));
		}

		trefs new_alts;
		if (!any_always) {
			LOG_DEBUG << "No alternative has an always part: the update "
				"clause replaces them, keeping their sometimes clauses";
			if (parts.empty()) new_alts.push_back(clause);
			for (const auto& a : parts) new_alts.push_back(a.with_goals(clause));
		} else {
			const tref u_body = upd_always ? tau::trim2(upd_always) : nullptr;
			trefs live_bodies;
			for (auto& a : parts) {
				a.whole = nullptr;
				a.body = a.always ? tau::trim2(a.always) : nullptr;
				if (!a.body) a.body = u_body;
				else if (!u_body) {
					TAU_TRY(a.body, normalize_non_temp<node>(a.body));
				} else {
					// When no group gives way, retain the original grouping.
					bool freed = false;
					TAU_TRY(tref kept, pwr_by_groups<node>(a.body, u_body,
						[&](tref phi, tref psi) {
							auto k = pwr_free_where_named<node>(phi, psi, start_time);
							if (k.has_value() && !tau::subtree_equals(k.value(), phi))
								freed = true;
							return k;
						}));
					auto together = [&](tref body) {
						return normalize_non_temp<node>(drop_repeated_conjuncts<node>(
							build_wff_and<node>(body, u_body)));
					};
					if (!freed) kept = a.body;
					if (!tau::subtree_equals(kept, a.body)) {
						TAU_TRY(a.whole, together(a.body));
					}
					TAU_TRY(a.body, together(kept));
				}
				if (a.body && !tau::get(a.body).equals_F()) live_bodies.push_back(a.body);
			}
			// One always over the disjunction lets different inputs use
			// different alternatives.
			const tref goals = build_wff_and<node>(upd_sometime);
			const tref gate = build_wff_and<node>(build_wff_always<node>(
				tau::build_wff_or(live_bodies)), goals);
			TAU_TRY(bool plain_ok, pwr_memo_sat<node>(gate,
				start_time, &memo));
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
					std::optional<htrefs>(htrefs{ tau::geth(normalized) }));
			}
			for (const auto& a : parts) {
				if (!a.body) {
					new_alts.push_back(a.with_goals(clause));
					continue;
				}
				for (tref body : { a.whole, a.body }) {
					if (!body || tau::get(body).equals_F()) continue;
					tref alt = build_wff_and<node>(build_wff_always<node>(body), goals);
					// Also dead when no input sequence lets it hold over
					// time (each step solvable, the run not). One that needs
					// the inputs' cooperation stays.
					auto live = is_tau_formula_sat<node>(
						inputs_as_outputs<node>(alt), start_time);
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
					new_alts.push_back(a.with_goals(alt));
				}
			}
			if (!plain_ok) new_alts.push_back(clause);
		}
		auto final_alts = r.merge_take(finalize_alternatives(std::move(new_alts),
			any_always && upd_always));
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
result<htrefs> interpreter<node>::finalize_alternatives(trefs alts, bool prune) {
	result<htrefs> r;
	// Only step rules without goals can be compared on one input.
	trefs bodies;
	if (prune) for (tref alt : alts) {
		trefs goals;
		tref aw = pwr_always_part<node>(alt, &goals);
		if (!aw || !goals.empty() || !pwr_reads_its_step_only<node>(tau::trim2(aw))) {
			bodies.clear();
			break;
		}
		bodies.push_back(tau::trim2(aw));
	}
	// The first rule with an answer plays. A rule adds nothing if
	// earlier rules together cover every input it can answer.
	tref reach = nullptr;
	for (size_t k = 0; k < bodies.size(); ++k) {
		auto e = pwr_exists_current_outputs<node>(bodies[k]);
		if (!e.has_value()) break;
		if (!reach) reach = e.value();
		else if (pwr_has_no_solution<node>(build_wff_and<node>(
			e.value(), build_wff_neg<node>(reach))))
		{
			LOG_DEBUG << "Revised alternative never reached, an earlier one "
				"solves wherever it does: " << LOG_FM(alts[k]);
			alts[k] = nullptr;
		} else {
			auto joined = normalize_non_temp<node>(build_wff_or<node>(reach, e.value()));
			if (!joined.has_value()) break;
			reach = joined.value();
		}
	}
	// A later rule can replace its predecessor only if it allows
	// exactly the same outputs on every input the predecessor answers.
	tref next = nullptr;
	for (size_t k = bodies.size(); k-- > 0;) {
		if (!alts[k]) continue;
		const tref body = bodies[k];
		if (next && pwr_has_no_solution<node>(
			build_wff_and<node>(body, build_wff_neg<node>(next))))
		{
			TAU_TRY(tref solves, pwr_exists_current_outputs<node>(body));
			if (pwr_has_no_solution<node>(build_wff_and<node>(solves,
				build_wff_and<node>(next, build_wff_neg<node>(body)))))
			{
				LOG_DEBUG << "Revised alternative that adds nothing to the next one: "
					<< LOG_FM(alts[k]);
				alts[k] = nullptr;
				continue;
			}
		}
		next = body;
	}
	// Preserve the earliest occurrence of every remaining preference.
	htrefs kept;
	kept.reserve(alts.size());
	for (tref a : alts)
		if (a && !tau::get(a).equals_F() && std::ranges::none_of(kept,
			[&](const htref& b) { return tau::subtree_equals(b->get(), a); }))
				kept.push_back(tau::geth(a));
	return r.with_value(std::move(kept));
}

// ── current_spec ──────────────────────────────────────────────────────────────

// The spec a run the data game plays keeps in its provider @p p, which has
// no spec partition: the conjunction of the parts' specs for a
// compositional run; nullptr when @p p keeps none.
template <NodeType node>
static tref provider_spec_fm(const std::shared_ptr<step_provider<node>>& p) {
	const game_players<node> games(p);
	if (games.one) return games.one->spec ? games.one->spec->get() : nullptr;
	trefs parts;
	for (const auto& part : games.parts())
		if (part->spec) parts.push_back(part->spec->get());
	return parts.empty() ? nullptr : build_wff_and<node>(parts);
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
	const tref fm = written_spec_ ? written_spec_->get()
		: provider_spec_fm<node>(provider_);
	if (!fm) return "T.";
	if (!written_spec_ && shows_as_value(fm)) return shown_spec_text(fm);
	tref played = with_played_values(fm);
	if (!written_spec_ && spec_revision())
		played = written_step_guards<node>(played);
	// Type annotations can affect ordering, so enable them only for printing.
	print_read_back_types_scope read_back;
	return TAU_TO_STR(played);
}

template <NodeType node>
tref interpreter<node>::with_played_values(tref fm, bool quote) const {
	if (!fm) return fm;
	subtree_map<node, tref> played;
	// Look for clocks on the same walk. A `{ }` block has its own steps.
	bool clock = false;
	for (tref v : tau::get(fm).select_top([&](tref x) {
		const auto& t = tau::get(x);
		if (quote && t.is(tau::constraint)) clock = true;
		return t.child_is(tau::io_var);
	})) {
		if (!is_io_initial<node>(v)) continue;
		const int_t pos = get_io_time_point<node>(v);
		// of time_point, memory holds the inputs the step has read
		if (pos > time_point) continue;
		if (tref x = played_value_(v))
			played.emplace(tau::get(tau::bf, v), x);
	}
	if (!played.empty()) fm = rewriter::replace<node>(fm, played);
	// A quote keeps the constant symbols. A fixed step may have been
	// written as a guarded rule, so keep a boundary that opens a live
	// lookback when the quote is written back to u.
	if (quote) return clock ? with_constraints_decided_from<node>(
		fm, time_point) : fm;
	return read_chosen_constants<node>(fm,
		constant_values<node>(constants_));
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
		// Folded first: an equation of a read with itself (lookback_anchor)
		// asks nothing, also where the read is one before step 0.
		fm = tau::reget(fm);
		if (!ltl_finite_reading() && get_deepest_lookback<node>(fm) > 0) {
			TAU_TRY(fm, start_at_step_zero<node>(fm));
			fm = tau::reget(fm);
		}
		restart = std::make_shared<game_provider>(game->strategy, fm);
		restart->reset_from_start(true);
		return r.with_value();
	};
	if (auto game = std::dynamic_pointer_cast<game_provider>(provider_);
		game && game->needs_restart()) {
		TAU_TRY_VOID(prepare(game, game->spec->get()));
	} else if (auto group = std::dynamic_pointer_cast<composite>(provider_)) {
		auto parts = group->parts;
		for (auto& part : parts) {
			if (!part->needs_restart()) continue;
			TAU_TRY_VOID(prepare(part, part->spec->get()));
			if (restart->formula_only_after_reset) {
				// the whole can have a strategy where a part has none
				if (parts.size() > 1) {
					TAU_TRY_VOID(prepare(part, provider_spec_fm<node>(provider_)));
					if (!restart->formula_only_after_reset
						&& restart->unsolved_after_reset)
					{
						r.append(std::move(restart->reset_report));
						return r.with_error(restart->unrealizable_after_reset
							? code::unsat : last_error_code(r.report())
								.value_or(code::solver_error),
							"cannot restart the revised output groups together");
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
		if (!restart->unsolved_after_reset)
			cached_solution = shared_optional<ltl_aba_solution<node>>(restart->strategy->view);
		provider_ = std::move(restart);
	}
	memory.clear();
	history_.clear();
	dropped_before_ = 0;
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
			with_spec(tau::get(b)[0], [&](const auto& x) {
				if (!x.term || !x.term->get()) return;
				const auto& t = tau::get(x.term->get());
				const size_t type = tau::get(b).get_ba_type();
				if (t.child_is(tau::bf_t)) bare.emplace(b, tau::_1(type));
				else if (t.child_is(tau::bf_f)) bare.emplace(b, tau::_0(type));
			});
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
		TAU_TRY(tref differ,
			bf_only_value<node>(build_bf_xor<node>(f0, f1)));
		if (differ && (tau::get(differ).equals_0()
			|| tau::get(differ).equals_1())) continue;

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
	tref base = uncomplemented_key<node>(key);
	if (is_excluded_output(base)) return false;
	if (!tau::get(key)[0].child_is(tau::io_var)) return true;
	// collect_streams attaches a default console stream to every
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
				if (contains<node>(atom, v) && !subtree_vec_contains<node>(appeared, v))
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
	trefs clauses = get_cnf_wff_clauses<node>(cnf_expression);
	tref aw_body = nullptr;
	for (tref& c : clauses) if (tau::get(c).child_is(tau::wff_always)) {
		tref b = tau::trim2(c);
		c = tau::_T();
		aw_body = aw_body ? tau::build_wff_and(aw_body, b) : b;
	}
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

template <NodeType node>
result<bool> is_update_value_zero(tref value) {
	using tau = tree<node>;
	result<bool> r;
	if (!value) return r.with_value(false);
	const auto& v = tau::get(value);
	if (v.equals_0() || v.equals_F()) return r.with_value(true);
	const tref c = v.is(tau::bf) ? tau::trim(value) : value;
	if constexpr (pack_has_tau_ba_v<node>)
		if (c && tau::get(c).is_ba_constant() && tau::get(c).get_ba_constant_id())
			return with_spec<result<bool>>(tau::get(c), [](const auto& x) { return x.is_zero(); });
	return r.with_value(false);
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
			auto packed = node::ba::pack_tau_ba(
				on_run_clock<node>(spec, by));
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

// The last step @p spec speaks of, 0 for `G ([t = 0] -> o1[t] = 1)`; nullopt where it goes
// on for ever, holds a temporal operator or reads a step before the first one of the run,
// which played @p played steps before step 0.
template <NodeType node>
std::optional<int_t> last_step_spoken_of(tref spec, int_t played) {
	using tau = tree<node>;
	int_t last = std::max(int_t{0}, last_fixed_step<node>(spec));
	if (last) played = 0;
	const step_missing before_run{ [=](tref v, int_t u) {
		return get_io_var_shift<node>(v) > u + played; } };
	trefs parts;
	gather_top_conjuncts<node>(spec, parts);
	for (tref part : parts) {
		if (fold_run_history<node>::same_at_every_step(part)) continue;
		const tref body = tau::trim2(part);
		if (!tau::get(part).child_is(tau::wff_always)
			|| fold_run_history<node>::has_temporal(body)) return std::nullopt;
		const int_t end = last_constraint_change<node>(body);
		if (zero_at<node>(body, end + 1).kind != zero_value::t_v) return std::nullopt;
		if (at_first_steps<node>(body, std::min(end + 1, get_deepest_lookback<node>(body)),
			false, false, &before_run).kind == zero_value::open_v) return std::nullopt;
		last = std::max(last, end);
	}
	return last;
}

template <NodeType node>
result<tref> interpreter<node>::update_specification(tref value) {
	result<tref> r;
	// the streams of an earlier compilation whose update was not
	// committed (update() rejected it, or it was refused before)
	drop_pending_hidden_streams();
	if (!value) return r.with_value(nullptr);
	// A literal is the one specification it holds; the bare `1` or `0`
	// of a term is the literal T or F. Its plan tells whether it has a program
	// (update_after_step).
	const tref term = tau_expression_term<node>(value);
	if (!term) {
		const tref text = unpack_tau_constant<node>(value);
		return r.with_value(text && tau::get(text).equals_F() ? nullptr : text);
	}
	TAU_TRY(auto expr, program_set_of_term<node>(value));
	// A meet of texts goes through the single-text planner, samples included.
	{
		using set = program_set_expr<node>;
		using kind = typename set::kind;
		const set normal = nnf_program_set<node>(expr);
		if (tref meet = meet_of_literals<node>(normal)) return r.with_value(meet);
		// Before comparing two copies of a product or choosing its sides,
		// ask what every choice requires. Keep each literal's own clock.
		std::optional<set> required;
		bool branches = false;
		auto gather = [&](const auto& self, const set& x) -> void {
			if (x.op == kind::intersection) {
				for (const set& y : x.args) self(self, y);
			} else if (x.op == kind::literal)
				required = required ? set::intersection(std::move(*required), x) : x;
			else branches |= x.op == kind::set_union || x.op == kind::symmetric_difference;
		};
		gather(gather, normal);
		if (required && branches) {
			const text_of_its_own_scope alone;
			const tau_constant_traces_scope traces;
			const inner_question_scope quiet;
			const program_set_detail::floating_literals_scope floating;
			const auto some = api<node>::program_set_realizable(*required);
			if (some.has_value() && !some.value()) return r.with_value(nullptr);
		}
	}
	TAU_TRY(auto read, with_steps_before_(expr));
	if (read.on) {
		refuse_missing_read_(r.report(), read.on->text, read.on->on);
		last_update = update_result::refused(spec_revision(), update_refusal::history);
		return r.with_value(nullptr);
	}
	if (read.has_skips) pending_.over_unread = tau::geth(value);
	const auto& closed = read.programs;
	if (closed.value) if (tref meet = meet_of_literals<node>(nnf_program_set<node>(*closed.value))) {
		if (pending_.over_unread) pending_.update = tau::geth(meet);
		return r.with_value(meet);
	}
	std::vector<std::pair<std::string, size_t>> inputs;
	const tref running = current_spec_fm();
	if (running)
		for (tref v : tau::get(running).select_all([](tref n) {
			return tau::get(n).is(tau::variable) && is_input_stream<node>(n); }))
		{
			const std::string& name = get_var_name<node>(v);
			if (name == "this" || is_reserved_stream_name(name))
				continue;
			const size_t type = ctx.type_of(canonize<node>(v));
			if (!type || std::ranges::any_of(inputs, [&](const auto& p) {
				return p.first == name; })) continue;
			inputs.emplace_back(name, type);
		}
	program_set_detail::floating_literals_scope floating;
	TAU_TRY(auto compiled, compile_program_set<node>(closed.positive(), inputs, true));
	// Even a refused compilation consumes a prefix. Its names affect
	// formula order, so only this run can decide which ones are taken.
	std::string prefix;
	auto taken = [&](const auto& entry) { return entry.first.starts_with(prefix); };
	do prefix = "w_psup" + std::to_string(++update_compiles_) + "_";
	while (std::ranges::any_of(ctx.input_remaps, taken)
		|| std::ranges::any_of(ctx.output_remaps, taken)
		|| reads_hidden_stream<node>(running, prefix));

	// A union selector or membership bit is chosen once from the past,
	// before the first input of the update. A constant adds no lookback.
	auto choice = [&](const std::string& name, size_t type) {
		return tau::build_bf_uconst("", "_" + prefix + name.substr(4), type);
	};
	std::set<std::string> choices(compiled.selectors.begin(), compiled.selectors.end());
	choices.insert(compiled.memberships.begin(), compiled.memberships.end());
	tref fm = compiled.formula;
	if (!choices.empty()) {
		const size_t carrier = get_ba_type_id<node>(bool_carrier_type<node>());
		fm = with_reads<node>(fm, [&](tref v) -> tref {
			const std::string& name = get_var_name<node>(v);
			if (!choices.contains(name)) return nullptr;
			const size_t type = tau::get(v).get_ba_type();
			return tau::get(choice(name, type ? type : carrier)).first();
		});
		std::erase_if(compiled.hidden, [&](const auto& h) { return choices.contains(h.first); });
	}
	// A complement predicts the first input before its stream exists.
	// Use a choice for step zero and the preceding prediction thereafter.
	// Beside the rules of the set this is one goal: the path is left or a rule broken.
	// Two goals, one or the other, would double the normal form with every complement.
	// A set that says nothing after some step has a complement that is no goal: by that
	// step the path is left or a rule broken. A hidden stream carries it from step to step.
	if (!compiled.negatives.empty()) {
		subtree_map<node, tref> on_update_clock;
		const tref first = step_clock<node>(tau::ctn_eq, "t", 0);
		const tref later = step_clock<node>(tau::ctn_gt, "t", 0);
		for (const auto& neg : compiled.negatives) {
			// beside another conjunct the clause is another node of the same text
			if (!neg.clause || !tau::get(fm).find_top([&](tref n) {
				return tau::subtree_equals(n, neg.clause); }))
			{
				// the complement of the empty set asks for nothing
				if (tau::get(neg.spec).equals_F()) continue;
				return r.with_error(code::internal_error,
					"the clause of a complemented literal of the update "
					"is not in its compiled specification",
					{{label::value, truncate_for_message(
						TAU_TO_STR(neg.spec))}});
			}
			const size_t n = std::min(neg.predictions.size(), compiled.inputs.size());
			if (!n) continue;
			// the complement of a set that its clocks make empty asks for nothing
			tref spec = unplayed_steps<node>::past_at_only_step(neg.spec);
			if (!ltl_finite_routing() && unplayed_steps<node>::refused_by_clocks(spec))
			{
				on_update_clock.emplace(neg.clause, tau::_T());
				continue;
			}
			const std::string& z = neg.predictions.front();
			const std::string own = z.substr(0, z.find("_d_"));
			// A past operator over the past names no later step. A hidden stream remembers
			// what it says. One over a future operator would have to foretell the inputs.
			past_as_outputs<node> remembered(0, own + "_was");
			if (last_fixed_step<node>(spec) <= 0 && std::ranges::none_of(
				tau::get(spec).select_all(is_child_past_quantifier<node>),
				[](tref n) { return has_future_op<node>(n); }))
					spec = remembered.told_by_bits(spec);
			const auto last = last_step_spoken_of<node>(spec, time_point);
			tref body = tau::_T();
			auto also = [&body](tref fm) { body = tau::build_wff_and(body, fm); };
			for (size_t k = 0; k < n; ++k) {
				const auto& [x, type] = compiled.inputs[k];
				const auto& z = neg.predictions[k];
				const tref now = build_in_var_at_t<node>(tau::build_var_name(x), type);
				also(tau::build_wff_imply(first, tau::build_bf_eq(now, choice(z, type))));
				also(tau::build_wff_imply(later,
					tau::build_bf_eq(now, build_out_var_at_t_minus<node>(z, 1, type))));
			}
			if (!last) {
				on_update_clock.emplace(neg.clause, tau::build_wff_neg(
					flatten_always_conjuncts<node>(tau::build_wff_and(
						tau::build_wff_always(body), neg.spec))));
				continue;
			}
			tref at_fixed_steps = tau::_T();
			visit_top_conjuncts<node>(spec, [&](tref part) {
				const tref asked = tau::get(part).child_is(tau::wff_always)
					? tau::trim2(part) : part;
				if (fold_run_history<node>::same_at_every_step(part)) {
					at_fixed_steps = tau::build_wff_and(at_fixed_steps, asked);
					return;
				}
				// The bit written now can only depend on values up to now.
				// Keep earlier instances with the facts tested at the deadline.
				const int_t ready = last_fixed_step<node>(asked);
				if (ready <= 0) return also(asked);
				const auto early = at_first_steps<node>(asked, ready, false, false);
				// last_step_spoken_of has already excluded open instances.
				at_fixed_steps = tau::build_wff_and(at_fixed_steps,
					early.template as_formula<node>());
				if (ready <= last_constraint_change<node>(asked))
					also(tau::build_wff_imply(step_clock<node>(tau::ctn_gteq, "t", ready),
						asked));
			});
			const size_t bit = get_ba_type_id<node>(bool_carrier_type<node>());
			for (const std::string& name : remembered.names())
				compiled.hidden.emplace_back(name, bit);
			tref left = tau::build_wff_neg(body),
				carried = remembered.empty() ? tau::_T() : remembered.rules();
			if (*last) {
				const std::string name = own + "_left";
				compiled.hidden.emplace_back(name, bit);
				const tref before = tau::build_bf_neq_0(
					build_out_var_at_t_minus<node>(name, 1, bit));
				const tref now = tau::build_bf_neq_0(
					build_out_var_at_t<node>(tau::build_var_name(name), bit));
				carried = tau::build_wff_and(carried, tau::build_wff_equiv(now,
					tau::build_wff_or(left, tau::build_wff_and(later, before))));
				left = now;
			}
			on_update_clock.emplace(neg.clause, tau::build_wff_always(tau::build_wff_and(
				carried, tau::build_wff_imply(step_clock<node>(tau::ctn_eq, "t", *last),
					tau::build_wff_or(left, tau::build_wff_neg(at_fixed_steps))))));
		}
		fm = rewriter::replace<node>(fm, on_update_clock);
	}
	if constexpr (pack_has_tau_ba_v<node>) {
		// Bind class choices in the same scope as predictions of paths.
		subtree_map<node, tref> local;
		for (const auto& p : compiled.parameters) {
			const auto name = p.name.substr(p.name.starts_with(":") ? 1 : 0);
			if (name.starts_with("_w_ps_d_sample_"))
				local.emplace(p.constant, choice(name.substr(1), p.type));
		}
		if (!local.empty()) fm = bind_parameters<node>(fm, local);
		// Write the closed set itself. The game alone uses local predictions.
		using set = program_set_expr<node>;
		using kind = typename set::kind;
		const use_hooks_guard<node> hooks_off(false);
		auto write = [&](const auto& self, const set& e) -> tref {
			if (e.op == kind::literal) {
				auto a = node::ba::pack_tau_ba(e.spec);
				return a ? build_bf_ba_constant<node>(*a, get_ba_type_id<node>(tau_type<node>()))
					: nullptr;
			}
			const tref a = self(self, e.args[0]);
			if (!a || e.op == kind::complement) return a ? tau::build_bf_neg(a) : a;
			const tref b = self(self, e.args[1]);
			return !b ? b : e.op == kind::intersection ? tau::build_bf_and(a, b)
				: e.op == kind::set_union ? tau::build_bf_or(a, b) : tau::build_bf_xor(a, b);
		};
		value = closed.value ? write(write, *closed.value) : nullptr;
		if (closed.value && !value) return r.with_error(code::solver_error,
			"the update with its earlier samples filled in could not be quoted");
	}
	std::map<std::string, std::string> renamed;
	auto fresh = [&](std::string& name) {
		if (!is_program_set_stream(name)) return;
		name = renamed.try_emplace(name, prefix + name.substr(4)).first->second;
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
	register_compiled_streams<node>(ctx, compiled);
	for (const auto& [name, type] : compiled.hidden)
		pending_.hidden.push_back(name);
	pending_.hidden.insert(pending_.hidden.end(), compiled.universe_inputs.begin(),
		compiled.universe_inputs.end());
	LOG_DEBUG << "An update that is an expression of specifications, "
		"compiled: " << LOG_FM(fm);
	tref resolved = resolve_io_vars<node>(ctx, fm);
	pending_.update = tree<node>::geth(resolved);
	if (value) pending_.term = tree<node>::geth(value);
	return r.with_value(resolved);
}

template <NodeType node>
void interpreter<node>::drop_pending_hidden_streams() {
	unregister_named_streams<node>(ctx, pending_.hidden);
	pending_ = {};
}

// @p fm with what was played put in. An input that no step read did not matter to the rules
// that ran: with @p ran, where @p fm is one of them, it has the value the steps before are
// read with (fold_run_history::sample_at).
template <NodeType node>
tref interpreter<node>::with_steps_played(tref fm, bool ran) const {
	const int_t oldest = oldest_kept_step();
	return with_reads<node>(fm, [&](tref v) -> tref {
		if (!is_io_initial<node>(v)) return nullptr;
		const int_t at = get_io_time_point<node>(v);
		if (at >= (int_t)time_point) return nullptr;
		if (tref x = played_value_(v)) return tau::trim(x);
		if (!ran || at < oldest || !tau::get(v).is_input_variable()) return nullptr;
		return tau::trim(input_before_start<node>(tau::get(v).get_ba_type()));
	});
}

template <NodeType node>
tref interpreter<node>::played_until_now(tref fm, bool ran) const {
	return with_steps_played(with_constraints_decided_from<node>(fm, time_point), ran);
}

// A running statement in the form in which a plan takes it at this step: what was played is
// put in, the clocks are decided, a side that no step can keep is gone, and a fixed step to
// come is asked at its step.
template <NodeType node>
tref interpreter<node>::as_it_stands(tref fm) const {
	return fixed_steps_asked_until_played<node>(
		without_dead_sides<node>(played_until_now(fm, true)), time_point);
}

template <NodeType node>
trefs interpreter<node>::standing_statements(tref fm) const {
	trefs out;
	for (tref c : single_statements<node>(fm))
		for (tref now : single_statements<node>(as_it_stands(c))) out.push_back(now);
	return out;
}

template <NodeType node>
tref interpreter<node>::with_choices_written(tref fm, bool again) const {
	if (!fm || choices_written_.empty()) return fm;
	const trefs text = single_statements<node>(fm), all = standing_statements(fm);
	auto hold = [](const trefs& in, const trefs& parts) {
		return std::ranges::all_of(parts, [&](tref p) {
			return subtree_vec_contains<node>(in, p); }); };
	// The statements of a choice go together, for its open form in the place of the first.
	subtree_map<node, trefs> back;
	for (const auto& x : choices_written_) {
		const trefs parts = standing_statements(x.played->get());
		if (parts.empty() || !hold(all, parts)
			|| (again && reads_hidden_stream<node>(x.written->get()))) continue;
		for (tref p : parts) back[p];
		back[parts.front()].push_back(hold(text, single_statements<node>(x.played->get()))
			? x.written->get() : with_played_values(x.written->get(), true));
	}
	if (back.empty()) return fm;
	auto chosen = [&](tref p) { return back.contains(p); };
	trefs out, statements;
	::idni::tau_lang::gather_top_conjuncts<node>(fm, statements);
	for (tref statement : statements) {
		if (std::ranges::none_of(standing_statements(statement), chosen)) {
			out.push_back(statement);
			continue;
		}
		for (tref part : single_statements<node>(statement)) {
			const trefs here = standing_statements(part);
			if (std::ranges::none_of(here, chosen)) out.push_back(part);
			else for (tref p : here) {
				if (auto it = back.find(p); it == back.end()) out.push_back(p);
				else out.insert(out.end(), it->second.begin(), it->second.end());
			}
		}
	}
	return build_wff_and<node>(out);
}

// The statements of @p fm that a private constant is in, those with one constant together:
// it is chosen once for all of them. @p told is what the steps so far say of the constants.
// A statement that says what one of them says at the values chosen stands with them, for
// they go out together.
template <NodeType node>
auto interpreter<node>::clauses_with_choices(tref fm, const assignment<node>& visible,
	const assignment<node>& chosen, tref told) const -> std::vector<written_choice>
{
	trefs open, plain, before;
	for (tref c : single_statements<node>(fm)) {
		tref with = read_chosen_constants<node>(c, visible);
		if (tau::subtree_equals(with, read_chosen_constants<node>(c, chosen))) {
			plain.push_back(with);
			continue;
		}
		std::erase_if(open, [&](tref other) {
			if (!share_a_constant<node>(other, with)) return false;
			with = tau::build_wff_and(other, with);
			return true;
		});
		open.push_back(with);
	}
	::idni::tau_lang::gather_top_conjuncts<node>(told, before);
	std::vector<written_choice> out;
	for (tref written : open) {
		tref own = tau::_T();
		for (tref said : before) if (share_a_constant<node>(said, written))
			own = tau::build_wff_and(own, said);
		const tref played = read_chosen_constants<node>(written, chosen);
		const trefs parts = single_statements<node>(played);
		for (tref c : plain) if (subtree_vec_contains<node>(parts, c))
			written = tau::build_wff_and(written, c);
		out.push_back({ tau::geth(played), tau::geth(written), tau::geth(own), (int_t)time_point });
	}
	return out;
}

// The choices of the plan, and those before it that it did not make again, where all their
// statements stand in @p planned. One that gave way is a rule like any other: what is left of
// it stands at the values chosen. A statement of the update that says what was chosen stands
// beside the choice.
template <NodeType node>
void interpreter<node>::keep_choices(tref planned, const update_plan& plan) {
	const auto before = std::exchange(choices_written_, {});
	if (before.empty() && plan.choices.empty()) return;
	const trefs now = standing_statements(planned), brought = standing_statements(
		plan.prepared_update ? plan.prepared_update->get() : nullptr);
	auto keep = [&](const written_choice& x) {
		const trefs parts = standing_statements(x.played->get());
		tref written = with_steps_played(x.written->get());
		if (parts.empty() || !std::ranges::all_of(parts, [&](tref p) {
				return subtree_vec_contains<node>(now, p); })) return;
		for (tref c : brought) if (subtree_vec_contains<node>(parts, c))
			written = tau::build_wff_and(written, c);
		choices_written_.push_back({ tau::geth(with_steps_played(x.played->get(), true)),
			tau::geth(written), x.told, x.from });
	};
	for (const written_choice& x : plan.choices) keep(x);
	for (const written_choice& x : before)
		if (!reads_hidden_stream<node>(x.written->get())
			&& std::ranges::none_of(plan.choices, [&](const written_choice& y) {
				return share_a_constant<node>(x.written->get(), y.written->get()); })) keep(x);
}

template <NodeType node>
tref interpreter<node>::spec_as_shown(tref fm, std::string& why) const {
	if (!fm) return nullptr;
	auto written = [&](tref f) { return written_form(unsqueeze_always(
		with_played_values(with_choices_written(f), true)), why); };
	if (open_ways_.empty()) return written(fm);
	// a rule that can be kept in several ways, as the union of them
	trefs alone;
	visit_top_conjuncts<node>(fm, [&](tref s) {
		const bool every_step = tau::get(s).child_is(tau::wff_always);
		visit_top_conjuncts<node>(every_step ? tau::trim2(s) : s, [&](tref b) {
			rule_ways one;
			one.add<node>(b);
			if (std::ranges::none_of(open_ways_, [&](const rule_ways& x) {
				return x.shares(one.outputs); }))
					alone.push_back(every_step ? tau::build_wff_always(b) : b);
		});
	});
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

template <NodeType node>
bool interpreter<node>::spec_reads_hidden() const {
	const tref fm = current_spec_fm();
	return fm && shows_as_value(fm);
}

template <NodeType node>
bool interpreter<node>::shows_as_value(tref fm) const {
	return !open_ways_.empty() || reads_hidden<node>(with_choices_written(fm));
}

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
		auto none = [&](std::string_view reason) -> tref {
			why = reason;
			return nullptr;
		};
		// Selector guards test zero against nonzero, and memberships are
		// bits. The union over 0 and 1 therefore covers every choice.
		if (const tref c = choice_in<node>(fm)) {
			const size_t type = tau::get(c).get_ba_type();
			tref value = nullptr;
			for (tref v : { build_bf_f_type<node>(type),
				build_bf_t_type<node>(type) })
			{
				tref part = written_form(with_choice<node>(fm, c, v), why);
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
		trefs visible;
		std::set<std::string> read;
		auto classify = [&](tref c, bool always, const auto& prefixes) {
			if (prefixes.empty()) visible.push_back(always ? tau::build_wff_always(c) : c);
			else if (prefixes.size() == 1) read.insert(*prefixes.begin());
			else return false;
			return true;
		};
		if (!visit_written_clauses<node>(fm, false, classify))
			return none("one of its statements joins the statements "
				"of two union or complement values");
		// What was played is settled where the value asks it of every path. A complement
		// asks it of some path, which need not be the one that was played.
		auto settled = [&](const auto& self, tref x) -> tref {
			const auto& t = tau::get(x);
			if (t.child_is(tau::bf_and) || t.child_is(tau::bf_or)) {
				const tref a = self(self, t[0].first()), b = self(self, t[0].second());
				use_hooks_guard<node> hooks_off(false);
				return !a || !b ? nullptr : t.child_is(tau::bf_and)
					? tau::build_bf_and(a, b) : tau::build_bf_or(a, b);
			}
			if (const tref inner = tau_expression_term<node>(x)) return self(self, inner);
			const tref asked = unpack_tau_constant<node>(x);
			return asked ? pack(with_played_values(asked, true)) : x;
		};
		trefs terms;
		for (const std::string& prefix : read) {
			auto it = written_terms_.find(prefix);
			if (it == written_terms_.end())
				return none("one of its statements was compiled from a "
					"union or complement value the run no longer holds "
					"as written");
			const auto& kept = it->second;
			if (!kept.unwritable.empty()) return none(kept.unwritable);
			tref term = shift_written_term<node>(kept.value->get(), kept.from);
			if (term) term = settled(settled, term);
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

// Follow a supply in either direction. A sample can supply each of
// several outputs. An equation cannot supply an input, or pass a
// value from one argument of an expression to another.
template <NodeType node>
struct tau_supplies {
	using tau = tree<node>;
	using point = std::pair<std::string, int_t>;
	struct end {
		std::string name;
		bool fixed;
		int_t k;
		explicit end(tref v) : name(get_var_name<node>(v)), fixed(is_io_initial<node>(v)),
			k(fixed ? get_io_time_point<node>(v) : get_io_var_shift<node>(v)) {}
	};
	struct edge { end from, to; bool changed; early_time_detail::step_set when; tref equation; };
	std::vector<edge> edges;

	// With @p compared an output also hangs on every other sample of a comparison: two
	// bounds give it its value as an equation does.
	explicit tau_supplies(tref fm, bool compared = false) {
		using namespace early_time_detail;
		const size_t type = get_ba_type_id<node>(tau_type<node>());
		subtree_map<node, step_set> asked;
		auto enter = [&](tref a, const step_set& when) {
			if (when.iv.empty()) return false;
			auto [it, first] = asked.try_emplace(a, when);
			if (!first) {
				auto more = unite(it->second, when);
				if (more.iv == it->second.iv) return false;
				it->second = std::move(more);
			}
			return !is_atomic_fm<node>(a);
		};
		auto skip = [](tref, size_t) {};
		early_time_detail::walk<node>(fm, step_set{ { { 0, 0 } } }, false, skip, enter, false);
		for (const auto& [a, when] : asked) {
			if (compared) {
				const trefs reads = tau::get(a).select_top([&](tref n) {
					return is_child<node, tau::io_var>(n) && tau::get(n).get_ba_type() == type; });
				for (tref o : reads) if (tau::get(o).is_output_variable())
					for (tref v : reads) if (v != o)
						edges.push_back({ end(v), end(o), false, when, a });
				continue;
			}
			if (!tau::get(a).child_is(tau::bf_eq)) continue;
			const auto& eq = tau::get(a)[0];
			for (size_t j : { 0u, 1u }) {
				tref dest = eq.child(j);
				const bool neg = tau::get(dest).child_is(tau::bf_neg);
				if (neg) dest = tau::trim2(dest);
				if (!tau::get(dest).is_output_variable()) continue;
				dest = tau::trim(dest);
				if (tau::get(dest).get_ba_type() != type) continue;
				auto changed = [](tref n) {
					const auto& t = tau::get(n);
					return t.is(tau::bf) && !t.child_is(tau::variable)
						&& !t.child_is(tau::bf_and) && !t.child_is(tau::bf_or); };
				for (tref part : tau::get(eq.child(1 - j)).select_top([&](tref n) {
					return changed(n) || is_child<node, tau::io_var>(n); }))
					for (tref v : tau::get(part).select_top(is_child<node, tau::io_var>))
						if (tau::get(v).get_ba_type() == type)
							edges.push_back({ end(v), end(dest), neg || changed(part), when, a });
			}
		}
	}

	std::map<point, bool> reached(const point& from, int_t first, int_t last, bool back) const {
		std::map<point, bool> found{ { from, false } };
		// A complement read back through its own equation at the same step
		// is undone, also after plain copies. Through another equation it
		// counts. The last complement bars only its own equation, so two
		// visits with different ones go every way there is.
		std::vector<std::tuple<point, tref, bool>> todo{ { from, nullptr, false } };
		std::map<std::pair<point, bool>, std::set<tref>> seen;
		while (!todo.empty()) {
			poll_limits();
			const auto [p, last_change, changed] = todo.back();
			todo.pop_back();
			for (const auto& e : edges) {
				const end& r = back ? e.to : e.from;
				const end& o = back ? e.from : e.to;
				if (r.name != p.first || (r.fixed && r.k != p.second)) continue;
				auto asked = [&](int_t t) { return t >= 0
					&& early_time_detail::has_step(e.when, static_cast<size_t>(t)); };
				if (!r.fixed && !asked(p.second + r.k)) continue;
				auto reach = [&](int_t s) {
					if (s < first || s > last || (back ? s > p.second : s < p.second)) return;
					const bool here = s == p.second, altered = changed || e.changed;
					if (here && e.changed && e.equation == last_change) return;
					const tref by = !here ? nullptr : e.changed ? e.equation : last_change;
					const point next{ o.name, s };
					found[next] |= altered;
					auto& in = seen[{ next, altered }];
					if (in.size() < 2 && !in.contains(nullptr) && in.insert(by).second)
						todo.emplace_back(next, by, altered);
				};
				if (o.fixed) reach(o.k);
				else if (!r.fixed) reach(p.second + r.k - o.k);
				else for (int_t s = first; s <= last; ++s) {
					poll_limits();
					if (asked(s + o.k)) reach(s);
				}
			}
		}
		return found;
	}
};

// Replace a guard by its answer at just the dates where every sample
// has been played. In particular no input of this move is known yet.
template <NodeType node>
static bool reaches_update_at_its_step(tref fm, const std::string& name, int_t at,
	const auto& played)
{
	using tau = tree<node>;
	if (!fm) return false;
	const use_hooks_guard<node> hooks_on(true);
	subtree_map<node, tref> guards;
	for (tref a : tau::get(fm).select_top(is_read_comparison<node>)) {
		tref test = with_reads<node>(a, [&](tref v) -> tref {
			if (!is_io_initial<node>(v) || get_io_time_point<node>(v) >= at) return nullptr;
			const tref x = played(v);
			return x ? tau::trim(x) : nullptr; });
		const int_t deepest = get_deepest_lookback<node>(test);
		int_t back = deepest;
		for (tref v : tau::get(test).select_top(is_child<node, tau::io_var>))
			back = std::min(back, get_io_var_shift<node>(v));
		tref given = test;
		for (int_t j = std::max<int_t>(0, deepest - at); j < back; ++j) {
			poll_limits();
			const tref value = with_reads<node>(test, [&](tref v) -> tref {
				const int_t s = at + j - get_io_var_shift<node>(v);
				const tref x = s < 0 ? nullptr : played(read_at_step<node>(v, s));
				return x ? tau::trim(x) : nullptr; });
			if (tau::get(value).find_top(is<node, tau::variable>)) continue;
			const tref truth = without_quantifiers<node>(value);
			if (!truth) continue;
			const tref here = step_clock<node>(tau::ctn_eq, "t", at + j);
			if (tau::get(truth).equals_T()) given = tau::build_wff_or(here, given);
			if (tau::get(truth).equals_F()) given = tau::build_wff_and(tau::build_wff_neg(here), given);
		}
		if (given != a) guards.emplace(a, given);
	}
	if (!guards.empty()) fm = rewriter::replace<node>(fm, guards);
	const tau_supplies<node> rule(fm);
	// Past the last change a route need only traverse each delay once.
	int_t last = 1 + std::max({ at, last_fixed_step<node>(fm), last_constraint_change<node>(fm) });
	for (const auto& e : rule.edges) if (!e.from.fixed) last += e.from.k;
	const auto reached = rule.reached({ name, at }, at, last, false);
	return reached.contains({ "u", at }) && std::ranges::none_of(reached, [at](const auto& x) {
		return x.first.first == "u" && (x.second || x.first.second != at); });
}

// Read the same equations backwards for the rules the update can come from.
template <NodeType node>
std::set<std::pair<std::string, int_t>> update_carrying_reads(tref fm, int_t at, bool compared) {
	std::set<std::pair<std::string, int_t>> points;
	if (fm && at >= 0)
		for (const auto& x : tau_supplies<node>(fm, compared).reached({ "u", at }, 0, at, true))
			points.insert(x.first);
	return points;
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
trefs update_source_rules(interpreter<node>& i, tref spec, bool compared) {
	using tau = tree<node>;
	const size_t tau_id = get_ba_type_id<node>(tau_type<node>());
	const auto reads = update_carrying_reads<node>(spec, i.time_point - 1, compared);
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

// The refusal of the update @p update, the value of u, when a rule it came from
// reads a time t outside every temporal operator: a revision is a
// specification, no implicit always is read into one, and api::update refuses
// such a revision with this error (check_spec_time). The value of u reaches
// update() normalized into an always, so the rules of the inputs are asked as
// they were typed. Only inputs that u reads under @p spec, the specification
// the step ran, can refuse it: first those an equation hands on, then those
// that stand in a comparison with it. There u can also have the set of a rule
// that is closed, whatever else it is compared with. Of several refusals, the
// first in the order of the rules' text, whatever the order of the memory.
// Holds true when nothing is refused.
template <NodeType node>
result<bool> update_time_refusal(interpreter<node>& i, tref spec, tref update) {
	using tau = tree<node>;
	result<bool> r;
	for (const bool compared : { false, true }) {
		const auto reads = update_carrying_reads<node>(spec, i.time_point - 1, compared);
		std::map<std::string, report> refused;
		trefs closed;
		for (const auto& o : i.offered_rules) if (reads.contains({ o.stream, o.step })) {
			const tref value = o.value->get(), rule = unpack_tau_constant<node>(value);
			if (o.free_time.has_error())
				refused.emplace(TAU_TO_STR((rule ? rule : value)), o.free_time);
			else closed.push_back(value);
		}
		// a rule that came by more steps than an offer is kept for
		for (tref rule : update_source_rules<node>(i, spec, compared))
			if (auto bound = check_spec_time<node>(rule); bound.has_error())
				refused.emplace(TAU_TO_STR(rule), std::move(bound).report());
		if (refused.empty() || (compared && std::ranges::any_of(closed, [&](tref value) {
			const auto other = is_update_value_zero<node>(tau::build_bf_xor(value, update));
			return other.has_value() && other.value();
		}))) continue;
		r.append(std::move(refused.begin()->second));
		return r;
	}
	return r.with_value(true);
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
	const auto it = output.find(update_stream);
	std::set<std::string> rule_inputs;
	for (const auto& o : i.offered_rules)
		if (o.step == i.time_point - 1) rule_inputs.insert(o.stream);
	for (const auto& name : rule_inputs)
		LOG_WARNING << "An update rule was provided on input stream "
			<< name << " but the update stream u "
			"solved to 0; the rule was not applied\n";
	// A rule that the specification writes itself. A term can come to 0 so that nothing changes.
	if (it == output.end() || !it->second || !rule_inputs.empty()) return;
	if (const tref rule = unpack_tau_constant<node>(it->second); rule && !tau::get(rule).equals_F())
		LOG_WARNING << "The rule on the update stream u has no program, so u is 0; "
			"the rule was not applied\n";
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

template <NodeType node>
specification_variables<node> spec_free_variables(tref spec) {
	using tau = tree<node>;
	if (!spec) return {};
	if (tau::get(spec).is(tau::start) && tau::get(spec).child_is(tau::spec))
		spec = tau::get(spec).first();
	const auto given = definitions_beside<node>(stated_heads<node>(spec),
		definitions<node>::instance().get_sym_defs());
	return variables_as_written<node>(spec, heads_and_bodies<node>(given));
}

template <NodeType node>
result<bool> open_specification_refusal(tref written, bool formula) {
	result<bool> r;
	const auto free = spec_free_variables<node>(written);
	if (!free.empty()) return r.with_error(code::invalid_argument,
		spec_free_variables_message(free, formula, is_over_time<node>(written)));
	return r.with_value(true);
}

template <NodeType node>
bool is_over_time(tref fm) {
	using tau = tree<node>;
	return fm && (tau::get(fm).find_top(is<node, tau::io_var>)
		|| has_temporal_operator<node>(fm));
}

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
	result<interpreter<node>> r;
	LOG_TRACE << "run/form: " << LOG_FM(form);
	LOG_TRACE << "run/steps: " << steps;
	TAU_TRY([[maybe_unused]] bool accepted, admit_specification<node>(
		form, specification_use::run));

	const constant_choice_text_scope<node> choice_text(form);
	TAU_TRY(auto program, run_program<node>::from_formula(form, ctx));

	// Clear global definitions to avoid type-registry contamination from
	// previous runs (e.g. sequential test cases sharing the singleton).
	definitions<node>::instance().clear();
	warn_implicit_always<node>(form, r);
	TAU_TRY(interpreter<node> intrprtr,
		program.open(ctx, form));
	auto ran = r.merge_take(intrprtr.run_loop(steps, false, {},
		[&r](report&& step) { r.append(std::move(step)); }));
	if (!ran || !*ran) {
		return r.with_assert_check_error(code::runtime_error, "Execution stopped on a failed step");
	}
	return r.with_assert_check_value(std::move(intrprtr));
}

template <NodeType node>
std::optional<int_t> interpreter<node>::next_read(int_t within) const {
	using step_t = std::optional<int_t>;
	// one command under the limits, which end the search as they end a step
	auto found = limited_step<node>([&]() -> result<step_t> {
		result<step_t> r;
		TAU_TRY(auto ahead, detached());
		// the steps ahead are not announced
		ahead.announce_no_output = false;
		const inner_question_scope quiet;
		for (int_t k = 0; k < within; ++k) {
			const int_t at = ahead.announced_step_ = ahead.time_point;
			auto taken = ahead.step();
			if (!taken.has_value()) return r.with_value(
				step_t(ahead.input_ended ? at : time_point));
			// with an update the steps after it are others
			if (taken.value().first)
				for (const auto& [var, value] : *taken.value().first)
					if (get_var_name<node>(var) == "u" && value
						&& !tree<node>::get(value).equals_0())
							return r.with_value(step_t(time_point));
		}
		return r.with_value(step_t{});
	});
	return found.has_value() ? found.value() : step_t{};
}

template <NodeType node>
bool interpreter<node>::reads_typed() const {
	return std::ranges::any_of(inputs, [](const auto& in) {
		return in.second && in.second->asks_again(); });
}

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

// The prompt times the update from the lookup of u. The API times
// decoding separately and measures the whole update from before the lookup.
template <NodeType node>
result<tref> read_update_stream(interpreter<node>& i, const assignment<node>& output,
	limits_state::clock::time_point* began)
{
	const auto type = get_ba_type_id<node>(tau_type<node>());
	const auto u = build_out_var_at_n<node>("u", i.time_point - 1, type);
	if (i.ctx.type_of(u) != type || !type) return result<tref>{}.with_value(nullptr);
	auto it = output.find(u);
	if (began) *began = limits_state::clock::now();
	if (it == output.end() || !it->second)
		return result<tref>{}.with_value(nullptr);
	return work_on_update(i, began ? *began : limits_state::clock::now(),
		[&]() -> result<tref> {
			return i.update_specification(it->second);
		});
}

template <NodeType node>
result<tref> get_update(interpreter<node>& i, const assignment<node>& output) {
	return read_update_stream<node>(i, output, nullptr);
}

// An undecided update is refused and the step stands. An accepted
// update whose file cannot be opened fails the step.
template <NodeType node>
void interpreter<node>::update_after_step(const assignment<node>& output,
	auto& r, const auto& hand_over, auto explain)
{
	constexpr bool prompt = std::is_null_pointer_v<decltype(explain)>;
	auto began = limits_state::clock::now();
	if constexpr (prompt) last_update = update_result::nothing(spec_revision());
	auto read = prompt ? read_update_stream<node>(*this, output, &began)
		: get_update<node>(*this, output);
	auto refuse = [&](report&& why) {
		demote_errors(why);
		constexpr auto message = "the update was not decided and is refused; "
			"the running specification stays";
		if constexpr (prompt) why.warning(message);
		hand_over(std::move(why));
		if constexpr (!prompt) r.warning(message);
		last_update = update_result::refused(spec_revision(), update_refusal::failed);
	};
	// A plan already witnesses nonzero. On every exit without a plan
	// ask once, on u itself, within the same update budget.
	auto dropped = [&] {
		const auto type = get_ba_type_id<node>(tau_type<node>());
		const tref u = build_out_var_at_n<node>("u", time_point - 1, type);
		const auto it = output.find(u);
		const tref value = type && ctx.type_of(u) == type && it != output.end() ? it->second : nullptr;
		if (value) {
			auto zero = work_on_update(*this, began, [&] { return is_update_value_zero<node>(value); });
			// Keep a refusal already proved, or the failed plan's
			// report, if the second question is itself undecided.
			if (!zero.has_value() || !zero.value()) return false;
		}
		last_update = update_result::nothing(spec_revision());
		if constexpr (!prompt) explain(nullptr, value);
		warn_if_update_dropped<node>(*this, output);
		return true;
	};
	const tref rule = read.has_value() ? read.value() : nullptr;
	if (!rule && dropped()) return;
	if (prompt ? read.has_error() : !read.has_value())
		return refuse(std::move(read).report());
	if constexpr (!prompt) r.append(std::move(read).report());
	if (!rule) {
		if constexpr (prompt) if (!read.report().nodes().empty())
			hand_over(std::move(read).report());
		return;
	}
	if constexpr (prompt) {
		LOG_DEBUG << "Output u carries a spec update: " << LOG_FM(rule);
	}
	auto refused = work_on_update(*this, began, [&] {
		return update_time_refusal<node>(*this, current_spec_fm(), output.at(
			build_out_var_at_n<node>("u", time_point - 1,
				get_ba_type_id<node>(tau_type<node>())))); });
	if (refused.has_error()) {
		if (dropped()) return;
		if constexpr (!prompt)
			last_update = update_result::refused(spec_revision(), update_refusal::open_time);
		demote_errors_with_code(refused.report(), code::invalid_argument);
		if (refused.report().has_error()) return refuse(std::move(refused).report());
		return hand_over(std::move(refused).report());
	}
	auto written = implicit_always_update_warnings<node>(*this, current_spec_fm());
	auto updated = work_on_update(*this, began, [&] { return update(rule); });
	if ((!updated.has_value() || !updated.value()) && !report_has_code(updated.report(), code::io_error)
		&& dropped()) return;
	demote_errors_with_code(updated.report(), code::type_error);
	for (const auto& w : written) LOG_WARNING << w;
	if (updated.report().has_error() && !report_has_code(updated.report(), code::io_error))
		return refuse(std::move(updated).report());
	if constexpr (prompt) {
		if (!updated.report().has_error()) return hand_over(std::move(updated).report());
	}
	r.merge(std::move(updated));
	if constexpr (!prompt) {
		if (!r.has_error()) explain(rule, nullptr);
	}
}

/** @internal @copydoc interpreter::run_loop @endinternal */
template <NodeType node>
result<bool> interpreter<node>::run_loop(const size_t steps, bool quit_on_idle,
	const std::function<void(bool)>& idle_hook,
	const std::function<void(report&&)>& step_report)
{
	result<bool> r;
	// Release completed reports promptly even for unbounded runs.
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
		auto step_r = limited_step<node>([&] { return step(); });
		if (!step_r.has_value()) {
			// End of input is normal only for a step awaiting input.
			const bool waiting = step_awaiting_input(step_r.report());
			if (input_ended && waiting) {
				LOG_DEBUG << "The input ended at step "
					<< time_point << ": the run stops";
				if (const std::string why = file_without_row(); !why.empty())
					LOG_INFO << why;
				tell_unread();
				break;
			}
			// a value the user can give again: the step is entered
			// again and asks for it
			if (waiting && !failed_read_stream.empty()
				&& !report_has_code(step_r.report(), code::io_error)
				&& std::ranges::any_of(inputs, [&](const auto& in) {
					return get_var_name<node>(in.first) == failed_read_stream
						&& in.second->asks_again(); }))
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
		// A successful step always has outputs, possibly an empty map.
		auto [output, auto_continue] = std::move(step_r.value());
		report step_rep = std::move(step_r).report();
		auto write_r = limited_step<node>([&] { return write(*output); });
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
			&& !(reads_files_alone() && to_come.any(*this)))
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
					stream_pos(time_point)).empty() || !to_come.any(*this);
				if (stop) tell_unread();
			}
			if (stop) {
				taken.keep();
				break;
			}
		} else if (!ctx.console_output_factory) std::cout << "\n";

		update_after_step(*output, r, hand_over, nullptr);
		if (r.has_error()) return r;
		taken.keep();
		if (steps != 0 && std::cmp_equal(time_point, steps)) break;
	}
	return r.with_assert_check_value(true);
}

template <NodeType node>
result<bool> interpreter<node>::open_candidate_streams(update_plan& cs, const trefs& fms)
{
	result<bool> r;
	// Collecting a new stream registers it in the current context.
	// Only the winning plan takes that copy back to the run.
	const scoped_value restore(ctx, ctx);
	auto failed = [&]() -> result<bool> {
		const code why = last_error_code(r.report()).value_or(code::io_error);
		return r.with_error(why, "the streams of the updated "
			"specification could not be opened; the update cannot be "
			"performed");
	};
	take_stream_types<node>(ctx, fms);
	subtree_map<node, size_t> out_ids, in_ids;
	for (tref fm : fms)
		if (!r.merge_take(collect_streams(fm, out_ids, false))) return failed();
	for (tref fm : fms)
		if (!r.merge_take(collect_streams(fm, in_ids, true))) return failed();
	keep_run_streams(out_ids, in_ids);
	// Check every input before an output can claim its file.
	if (!r.merge_take(rebuild_inputs(in_ids, &cs.streams))) return failed();
	if (!r.merge_take(rebuild_outputs(out_ids, &cs.streams))) return failed();
	cs.ctx = std::move(ctx);
	return r.with_value(true);
}

template <NodeType node>
result<bool> interpreter<node>::collect_streams(tref fm,
	subtree_map<node, size_t>& current, bool input)
{
	result<bool> r;
	trefs vars = tau::get(fm).select_all([&](tref n) {
		const auto& v = tau::get(n);
		return v.is(tau::variable)
			&& io_var_direction<node>(v.child(0)) == (input ? 1u : 2u);
	});
	if (input) quoted_update_input_reads<node>(fm, vars);
	else add_other_entries<node>(ctx, vars);
	const auto& registered = input ? ctx.inputs : ctx.outputs;
	for (tref v : vars) {
		// Registering a hidden output here would have the step
		// complete it with zero and print it on the console.
		if (!input && is_excluded_output(v)) continue;
		const size_t type = tau::get(v).get_ba_type();
		if (!type)
			return r.with_error(input ? code::invalid_input_stream
				: code::invalid_output_stream,
				input ? "the type of the input stream is not known: "
					"write it, as in i1[t]:sbf"
					: "the type of the output stream is not known: "
					"write it, as in o1[t]:sbf",
				{{label::value, truncate_for_message(tau::get(v).to_str())}});
		tref var = canonize<node>(v);
		if (auto it = registered.find(var); it != registered.end()) {
			current[var] = it->second;
			// A tuple declaration can leave a member untyped. A step
			// must look up its input or complete its output by the
			// same typed variable that the formula uses.
			ctx.types.emplace(tau::geth(var), type);
		} else {
			LOG_DEBUG << (input ? "Input stream with no registered source, "
				"read from the console: " : "Output stream with no registered "
				"target, written to the console: ") << LOG_FM(var);
			if (input) ctx.add_input_console(get_var_name<node>(var), type);
			else ctx.add_output_console(get_var_name<node>(var), type);
			current[var] = 0;
		}
	}
	return r.with_value(true);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__INTERPRETER_TMPL_H__
