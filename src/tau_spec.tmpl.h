// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__TAU_SPEC_TMPL_H__
#define __IDNI__TAU__TAU_SPEC_TMPL_H__

#include "tau_spec.h"
#include "overflow_mode.h"
#include "rounding_mode.h"

#include <algorithm>

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "tau_spec"

namespace idni::tau_lang {

// A constant can supply an update, even through a Boolean operation.
// Its reader asks for the same typed tree that a command can retain
// (get_options::before_shift). Consume the request only for this build.
template <NodeType node>
inline thread_local tref* constant_before_shift = nullptr;

// Like the mode directives of a saved text, a declaration travels with
// the text when its original spelling is needed. A tuple or alias can
// refer to another declaration, so keep the group in declaration order.
// Leave local declarations in their own places, also on a second reading.
template <NodeType node>
std::string value_declarations(const std::string& text) {
	using tau = tree<node>;
	const auto* types = value_type_defs<node>;
	if (!types || types->empty()) return {};
	using namespace declared_names_detail;
	declared_name_set local;
	add_type_names(local, outside_constants(text).text);
	std::set<std::string_view> words;
	for (size_t i = 0; i < text.size(); )
		if (in_word(text[i])) words.emplace(word(text, i));
		else ++i;
	if (std::ranges::none_of(*types, [&](const htref& h) {
		const auto& name = tau::get(h)[0].get_string();
		return !local.contains(name) && words.contains(name);
	})) return {};
	const scoped_value highlighting{ pretty_printer_highlighting, false };
	const scoped_value indenting{ pretty_printer_indenting, false };
	std::string declarations;
	for (const htref& h : *types) {
		const auto& td = tau::get(h);
		if (!local.contains(td[0].get_string())) declarations += td.to_str() + ". ";
	}
	return declarations;
}

/// Whether @p n is a directive that says how what follows it is typed:
/// `overflow on|off` or `rounding ...`.
template <NodeType node>
bool is_mode_directive(tref n) {
	using tau = tree<node>;
	return tau::get(n).is(tau::overflow_directive)
		|| tau::get(n).is(tau::rounding_directive);
}

template <NodeType node>
tau_spec<node>::tau_spec() {
	if (!tau_constant_body_depth) return;
	// These are inherited, not added parts. Preserve as_written() for the
	// closure and time checks, and leave the bodies to the usual expansion.
	if (value_type_defs<node>) type_defs_ = *value_type_defs<node>;
	if (value_type_names) names_.values = value_type_names->values;
	if (!texts_around.empty())
		for (const auto& [head, _] : rules_in_force<node>(nullptr, false, texts_around))
			enclosing_heads_.push_back(head);
}

// read partially a part of a tau_spec
// (or multiple if a new line is encountered)
template <NodeType node>
bool tau_spec<node>::parse(const std::string& tau_spec_part) {
	// a name is known in the lines before the one that states it, too
	names_before_.add(tau_spec_part);
	std::istringstream ss(tau_spec_part);
	std::string line;
	while (std::getline(ss, line)) {
		parts_.emplace_back(line);
		parsed_.emplace_back(nullptr);
		if (!parse_part(parts_.size() - 1)) return false;
	}
	return true;
}

template <NodeType node>
bool tau_spec<node>::is_eof() const {
	return eof_msg_.has_value();
}

template <NodeType node>
const std::vector<std::string>& tau_spec<node>::errors() const {
	return errors_;
}

template <NodeType node>
size_t tau_spec<node>::failed_at() const {
	return failed_at_;
}

template <NodeType node>
result<tref> tau_spec<node>::get() {
	// The build records the streams and types it reads in the session as
	// it goes, before its later checks: a spec it refuses must leave the
	// session as it was, as a refused REPL line does.
	auto& defs = definitions<node>::instance();
	const io_context<node> io_before = *defs.get_io_context();
	const subtree_map<node, size_t> scope_before = *defs.get_global_scope();
	auto r = build();
	if (r.has_error()) {
		*defs.get_io_context() = io_before;
		*defs.get_global_scope() = scope_before;
	}
	return r;
}

template <NodeType node>
result<tref> tau_spec<node>::build() {
	result<tref> r;
	// never the tree of an earlier get()
	as_written_ = {};
	auto fail = [&](std::string_view msg = {}) -> result<tref> {
		bool general = msg.empty();
		if (!general) errors_.emplace_back(msg);
		TAU_LOG_DEBUG << "Spec not built, parse errors: "
			<< LOG_VAL(errors_);
		// For a previous parse error, add the general message only to
		// the report. Skip it when errors_ already holds the same text.
		for (const auto& error : errors_) {
			r.error(code::parse_error, error);
			if (error == messages::failed_to_parse_spec) general = false;
		}
		if (general) r.error(code::parse_error, messages::failed_to_parse_spec);
		return std::move(r);
	};

	// A get() while a continuation is pending IS an error for the caller
	// that asked (the REPL reports "Syntax Error: Unexpected end" from it),
	// but GR-R4: it must not be STICKY -- a later parse() may still
	// complete the spec, so parse_part() removes this entry again.
	if (is_eof() && !eof_error_reported_) {
		errors_.push_back(eof_msg_.value());
		eof_error_reported_ = true;
	}
	if (!errors_.empty()) return fail();

	TAU_TRY(tref ptree, build_parse_tree());

	const scoped_value names{ value_type_names, &names_ };
	// Equal texts at the same depth can inherit different declarations.
	// Keep sharing stream types, but cache readings under these definitions
	// only for the lifetime of this specification.
	using readings = decltype(tau_stream_typing::read);
	std::optional<scoped_value<readings>> local;
	if (tau_constant_body_depth && tau_stream_typing_in_force
		&& tau_parser::tree::get(ptree).children_size()
		&& tau_parser::tree::get(ptree).first_tree().is(tau::definitions))
		local.emplace(tau_stream_typing_in_force->read, readings{});

	std::optional<use_hooks_guard<node>> hooks_off;
	if (unfolded_) hooks_off.emplace(false);
	// The parts given by add() that were read without ADT flattening are
	// flattened below, after the parsed parts, with every type this spec
	// declares, the parsed parts' own included. The formals of their
	// definitions are recorded first, so a call in the parsed parts
	// expands a tuple argument by them, as in the text in one piece,
	// where the definitions are read before the main formula.
	const bool added = main_ || !defs_.empty();
	const auto declared = added ? declared_type_defs() : declared_types{};
	const bool flatten = added_unflattened(declared.defs);
	if (flatten) record_added_formals(declared.defs);
	auto opts = get_options(); // transform to tau tree
	if (constant_before_shift<node>)
		opts.before_shift = std::exchange(constant_before_shift<node>, nullptr);
	tref as_written = nullptr;
	opts.as_written = &as_written;
	auto parsed = r.merge_take(tau::get(tau_parser::tree::get(ptree), opts));
	// Parts given by add() have no tree as written.
	if (as_written && !added && type_def_at_.empty())
		as_written_ = tau::geth(as_written);
	constexpr auto failed = "spec failed to transform to tau tree";
	if (!parsed) {
		// tau::get already attached its own error to r via merge;
		// errors_ still gets a matching entry for tau_spec's own
		// error surface (spec.errors()).
		errors_.emplace_back(failed);
		// The error tau::get attached says why (a semantic error with its
		// reason, a type conflict): the user reads that, not a second line
		// naming the internal tree. Without one, the general message.
		if (!r.has_error())
			r.error(code::parse_error, messages::failed_to_parse_spec);
		return r;
	}
	tref spec = *parsed;
	if (!spec) return fail(failed);

	using tt = tau::traverser;
	// The parsed parts went through adt_flatten inside tau::get above; a
	// main or a definition given by add() did not. One read without
	// flattening still holds what only flattening reads (an annotation
	// naming a declared type, a member access), so it is flattened here
	// with the types this spec declares, as the parsed parts were. A tree
	// that was flattened already is joined as given (added_unflattened).
	tref added_main = this->main();
	trefs added_defs = added_definitions();
	if (flatten && !r.merge_take(flatten_added(added_main, added_defs,
		declared.defs, added_spec_type_def_ || declared.parsed)))
	{
		errors_.push_back("ADT flattening of the added parts failed");
		return r;
	}
	tt t(spec);
	tref main = added_main ? tau::get(tau::main, added_main)
			  : (t | tau::main | tt::ref);
	trefs spec_defs = t | tau::definitions || tt::children || tt::refs;
	// The mode in force where the main was given by add(), restated last
	// among the parsed definitions (build_parse_tree), goes right before
	// that main, after the definitions given by add(), as a parsed main's
	// does: a directive parsed after it does not type it.
	auto modes = spec_defs.end();
	for (size_t n = added_main_modes_restated_; n && modes != spec_defs.begin()
		&& is_mode_directive<node>(modes[-1]); --n) --modes;
	// Restatements are read back from the end, last one first.
	std::reverse(modes, spec_defs.end());
	if (!added_defs.empty()) {
		TAU_LOG_DEBUG << "Definitions added with add() joined to the spec: "
			<< LOG_VAL(added_defs);
		spec_defs.insert(modes, added_defs.begin(), added_defs.end());
	}
	if (spec_defs.size()) spec = tau::get(tau::spec,
		tau::get(tau::definitions, spec_defs), main);
	else spec = tau::get(tau::spec, main);
	TAU_LOG_DEBUG << "Spec assembled from the parsed parts: " << LOG_FM(spec);

	auto& defs = definitions<node>::instance();
	auto result = [&] {
		const text_around_scope text(spec);
		const htrefs* inherited = added ? &declared.defs : &type_defs_;
		const auto own = !added && holds_unread_tau_constant<node>(spec)
			? types_for_values<node>(as_written, inherited) : htrefs{};
		const scoped_value types{ value_type_defs<node>, own.empty() ? inherited : &own };
		typename definitions<node>::rule_sources sources{ called_, {} };
		for (const auto& h : called_heads_) sources.session.insert(h->get());
		const scoped_value origins{ defs.sources, &sources };
		return infer_ba_types<node>(spec, defs.get_global_scope(),
			opts.definition_heads, { .diagnostics = &r.report(),
				.called = &called_ });
	}();
	spec = result.first;
	if (!spec) return fail(messages::type_inference_failed);
	// Types now carry the effects of overflow and rounding.
	if (tref ds = tt(spec) | tau::definitions | tt::ref; ds) {
		trefs kept = tau::get(ds).get_children();
		if (std::erase_if(kept, is_mode_directive<node>)) {
			trefs ch = tau::get(spec).get_children();
			if (kept.empty()) std::erase(ch, ds);
			else std::replace(ch.begin(), ch.end(), ds, tau::get(tau::definitions, kept));
			spec = tau::get(tau::get(spec).value, ch);
		}
	}
	TAU_TRY_VOID(defs.get_io_context()->update_types(result.second));
	defs.set_global_scope(std::move(result.second));
	TAU_LOG_DEBUG << "Spec after type inference: " << LOG_FM(spec);
	if constexpr (pack_has_tau_ba_v<node>) {
		// The inference above reads the constants, which waited for the
		// definitions around them.
		TAU_TRY(spec, expand_enclosing_definitions<node>(spec,
			defs.get_io_context(), defs.read_with ? session_relations_ : 0));
		// The parse asked this of the constants with a written type only, and
		// the folding below hides a comparison with an open one.
		TAU_TRY(const bool open, has_open_tau_fm_in_constant<node>(spec));
		if (open) {
			errors_.push_back(std::string(messages::formula_has_semantic_error));
			return r.with_error(code::type_error,
				messages::formula_has_semantic_error);
		}
	}
	// Unfolded, the specification is kept as written: what waits for the
	// expansion of its calls is not simplified.
	spec = unfolded_ ? canonize_quantifier_ids<node>(spec)
		: reget_canonized<node>(spec);
	if (!spec) return fail("simplification failed (reget)");
	if (unfolded_) {
		TAU_LOG_DEBUG << "Spec kept as written, not simplified";
	}
	TAU_LOG_TRACE << "get/spec: " << LOG_FM(spec);
	return r.with_value(spec);
}

template <NodeType node>
void tau_spec<node>::input_declarations(htrefs& types, tau_dynamic_context& names) const {
	// A file still has its tree before flattening. For a specification
	// assembled from parts, use the same order as flatten_added.
	if (as_written()) {
		types = types_for_values<node>(as_written(), &type_defs_);
		if (types.empty()) types = type_defs_;
	} else types = declared_type_defs().defs;
	if (types.empty()) return;
	// A run command parsed its type names in the session. A file
	// parsed them in this specification's own dynamic context.
	if (value_type_names) names.values = value_type_names->values;
	for (const auto& [key, values] : names_.values)
		names.values[key].insert(values.begin(), values.end());
}

template <NodeType node>
typename tau_spec<node>::declared_types
	tau_spec<node>::declared_type_defs() const
{
	using ptree = tau_parser::tree;
	declared_types d{};
	// A type definition of the parsed parts is read on its own, without
	// flattening (which erases it) and without type inference; the parse
	// tree as tau::get reads it is left to the build.
	typename tau::get_options opts;
	opts.infer_ba_types = false;
	opts.flatten_adts = false;
	opts.reget_with_hooks = false;
	// Interleave declarations added as trees with the lines of text.
	for (size_t i = 0; i <= parts_.size(); ++i) {
		for (size_t j = 0; j < type_defs_.size(); ++j) {
			const size_t at = j < type_def_at_.size() ? type_def_at_[j] : 0;
			if (at == i) declare_spec_type<node>(d.defs, type_defs_[j]->get());
		}
		if (i == parts_.size() || !parsed_[i]) continue;
		for (tref c : ptree::get(parsed_[i]).children()) {
			if (!tau::get(c).is(tau::type_def)) continue;
			if (tref td = tau::get(ptree::get(c), opts).value_or(nullptr)) {
				d.parsed = true;
				declare_spec_type<node>(d.defs, td);
			}
		}
	}
	return d;
}

template <NodeType node>
bool tau_spec<node>::added_unflattened(const htrefs& declared) const {
	using tt = tau::traverser;
	if (declared.empty()) return false;
	// A spec added with type definitions of its own was read without
	// flattening, which erases them.
	if (added_spec_type_def_) return true;
	auto is_declared = [&declared](size_t name_sid) {
		for (const htref& h : declared)
			if ((tt(h->get()) | tau::new_type_name | tt::data)
				== name_sid) return true;
		return false;
	};
	// An annotation naming a declared type is left only by a tree read
	// without flattening: flattening rewrites an alias to its base type
	// and a tuple into its members. A member access alone is no sign of
	// one: the dotted name of a flattened member, printed and read again,
	// is a member access that flattening leaves as it is.
	auto unflattened = [&is_declared](const htref& n) {
		return tau::get(n).find_top([&is_declared](tref m) {
			return tau::get(m).is(tau::typed) && is_declared(
				tt(m) | tau::type | tt::data);
		}) != nullptr;
	};
	return (main_ && unflattened(main_))
		|| std::ranges::any_of(defs_, unflattened);
}

template <NodeType node>
void tau_spec<node>::record_added_formals(const htrefs& declared) const {
	trefs rrs;
	for (const auto& d : defs_)
		if (tau::get(d).is(tau::rec_relation)) rrs.push_back(d->get());
	if (rrs.empty()) return;
	// adt_flatten records the parameters of each definition it reads
	// (io_context::adt_formals), which a call reads. Only that is kept
	// here: the tree is flattened again with the main formula by
	// flatten_added, which reports. The types go in as declared apart, so
	// a member access on a stream that an added io def declares is left
	// alone here.
	auto flat = tau_lang::adt_flatten<node>(
		tau::get(tau::spec, tau::get(tau::definitions, rrs)),
		definitions<node>::instance().get_io_context(), &declared);
	if (flat.has_error()) {
		TAU_LOG_DEBUG << "The formals of the added definitions were "
			"not all recorded";
	}
}

template <NodeType node>
result<bool> tau_spec<node>::flatten_added(tref& main, trefs& defs,
	const htrefs& declared, bool own) const
{
	using tt = tau::traverser;
	result<bool> r;
	// When the spec declares types of its own (an added spec with type
	// definitions, or the parsed parts), the added parts are read as when
	// the spec is written in one piece: the declarations go in with them,
	// so the registry counts them as their own and a member access on a
	// variable of no declared type is refused, as in a parsed spec. Each
	// name is held once in @p declared (declared_type_defs), so none is
	// declared twice. Otherwise the types are given as declared apart, as
	// the parsed parts get them (get_options()).
	trefs ch;
	if (own) for (const htref& h : declared) ch.push_back(h->get());
	for (tref d : defs) ch.push_back(d);
	trefs top;
	if (!ch.empty()) top.push_back(tau::get(tau::definitions, ch));
	if (main) top.push_back(tau::get(tau::main, main));
	// An io def given by add() may have been read with no io context to
	// register its stream in, as tau::get registers a parsed one
	// (process_io_def). adt_flatten reads the stream of a tuple-typed one
	// there when it splits it into members, so it is registered here
	// first, as a parsed one is: else its file source is lost.
	if (auto ctx = tau_lang::definitions<node>::instance().get_io_context();
		ctx)
	{
		for (tref d : defs) {
			const auto& io = tau::get(d);
			const bool in = io.is(tau::input_def);
			if (!in && !io.is(tau::output_def)) continue;
			size_t stream_id = 0;
			if (tref fn = tt(d) | tau::stream | tau::q_file_name
				| tau::file_name | tt::ref; fn)
					stream_id = tau::get(fn).get_string_id();
			tref io_var = tau::get(tau::variable,
				tau::get(tau::io_var, io.first()));
			auto key = tau::geth(io_var);
			(in ? ctx->outputs : ctx->inputs).erase(key);
			(in ? ctx->inputs : ctx->outputs)[key] = stream_id;
			ctx->declared.insert(get_var_name<node>(io_var));
		}
	}
	TAU_LOG_DEBUG << "Added parts flattened with the declared types";
	TAU_TRY(tref flat, tau_lang::adt_flatten<node>(
		tau::get(tau::spec, top),
		tau_lang::definitions<node>::instance().get_io_context(),
		own ? nullptr : &declared));
	if (!flat) return r.with_error(code::type_error,
		"the added parts could not be flattened");
	tt f(flat);
	if (main) {
		main = f | tau::main | tt::first | tt::ref;
		if (!main) return r.with_error(code::type_error,
			"the added main formula could not be flattened");
	}
	// A tuple-typed stream definition is registered per member in the
	// io context and leaves the tree, as in a parsed spec.
	defs = f | tau::definitions || tt::children || tt::refs;
	return r.with_value(true);
}

template <NodeType node>
bool tau_spec<node>::add(tref expr) {
	if (expr == nullptr) return false;
	TAU_LOG_TRACE << "add/expr: " << LOG_FM(expr);
	using tt = tau::traverser;
	auto t = tt(expr);
	auto nt = t || tt::nt;
	auto add_def = [this](tref def) {
		defs_.push_back(tau::geth(def));
		TAU_LOG_DEBUG << "Definition added: " << LOG_FM(def);
	};
	// Several main formulas are the statements of one specification: their
	// conjunction, as in a text (join_statements). A term is no statement.
	auto set_main = [this](tref main) {
		if (main_) {
			if (!tau::get(main_).is(tau::wff) || !tau::get(main).is(tau::wff)
				|| main_at_ != parts_.size()) {
				errors_.push_back("Multiple main formulas: \""
					+ TAU_TO_STR(main_->get()) + "\" and \""
					+ TAU_TO_STR(main) + "\"");
				return false;
			}
			use_hooks_guard<node> hooks_off(false);
			main = tau::build_wff_and(main_->get(), main);
		}
		main_ = tau::geth(main);
		main_at_ = parts_.size();
		TAU_LOG_DEBUG << "Main formula set: " << LOG_FM(main);
		return true;
	};
	// The declarations must survive until all parts have been flattened.
	auto add_type_def = [this](tref td) {
		const size_t idx = declare_spec_type<node>(type_defs_, td);
		type_def_at_.resize(type_defs_.size(), 0);
		type_def_at_[idx] = parts_.size();
		TAU_LOG_DEBUG << "Type definition added: " << LOG_FM(td);
	};
	switch (nt) {
	case tau::spec:
		if (tref wff = t | tau::main | tt::first | tt::ref; wff && !set_main(wff))
			return false;
		// Keep rules before inputs and outputs, regardless of textual order.
		for (size_t kind : { tau::rec_relation, tau::input_def, tau::output_def })
			for (tref def : t | tau::definitions || kind || tt::refs)
				add_def(def);
		for (tref td : t | tau::definitions || tau::type_def || tt::refs) {
			added_spec_type_def_ = true;
			add_type_def(td);
		}
		break;
	case tau::bf:
	case tau::wff: return set_main(expr);
	case tau::input_def:
	case tau::output_def:
	case tau::rec_relation: add_def(expr); break;
	case tau::type_def: add_type_def(expr); break;
	default:
		TAU_LOG_DEBUG << "Expression of unexpected kind, not added: "
			<< LOG_FM(expr);
		DBG(assert(false);)
		return false;
	}
	return true;
}

template <NodeType node>
result<rr<node>> tau_spec<node>::get_nso_rr() {
	result<rr<node>> r;
	TAU_TRY(tref spec, get());
	if (!spec) return r.with_error(code::parse_error,
		"the specification could not be parsed");
	// Resolving the io variables rebuilds each atom that holds one.
	std::optional<use_hooks_guard<node>> hooks_off;
	if (unfolded_) hooks_off.emplace(false);
	TAU_TRY(auto nso_rr, tau_lang::get_nso_rr<node>(spec));
	return r.with_value(std::move(nso_rr));
}

template <NodeType node>
const htrefs* tau_spec<node>::definition_heads() const {
	return enclosing_heads_.empty() ? definitions<node>::instance().get_definition_heads()
		: &enclosing_heads_;
}

template <NodeType node>
typename tree<node>::get_options tau_spec<node>::get_options() const {
	auto& defs = definitions<node>::instance();
	return typename tau::get_options{
		.parse = { .start = tau::spec_multiline, .dynamic_ctx = &names_ },
		.infer_ba_types = true,
		.use_default_types = false,
		.reget_with_hooks = false,
		.definition_heads = definition_heads(),
		.global_scope = defs.get_global_scope(),
		.context = defs.get_io_context(),
		.session_type_defs = &type_defs_,
		.warn_implicit_always = warn_implicit_always_,
		.check_spec_time = check_time_,
		.like_applications = &like_applications_,
		.start_at_zero = start_at_zero_,
		.operator_facts = operator_facts_
	};
}
template <NodeType node>
bool tau_spec<node>::eof_check(const std::string& error_msg) {
	if (error_msg.find("Unexpected end of file") != std::string::npos) {
		eof_msg_ = error_msg;
		return true;
	}
	return false;
}

template <NodeType node>
std::pair<bool, std::string> tau_spec<node>::parse_(
	const std::string& input, size_t part)
{
	// what one part declares or defines has its name in the parts after it
	auto& defs = definitions<node>::instance();
	const std::string marked = with_names_marked<node>(input,
		defs.get_io_context(), definition_heads(), names_before_, &type_defs_);
	names_before_.add(input);
	limited_reading text(marked, command_limits_due());
	auto result = parse_tau_text(text,
		{ .start = tau_parser::spec_multiline, .dynamic_ctx = &names_ });
	answer_stopped_reading(text);
	if (result.found) {
		TAU_LOG_DEBUG << "Part " << part << " parsed";
		eof_msg_ = {}; // clear eof
		// a part nested deeper than the parser shapes within the stack
		// this thread has left is refused
		const size_t max_depth = parse_tree_max_depth();
		const std::optional<tref> shaped =
			shaped_tree_within_depth<tau_parser>(result, max_depth);
		if (!shaped)
			return { false, parse_tree_too_deep_message(max_depth) };
		parsed_[part] = *shaped;
		like_applications_.merge(
			products_like_applications(*shaped, input));
		if (!parsed_[part]) { // this should not happen
			DBG(assert(parsed_[part] != nullptr);)
			return { false, "Invalid parse tree" };
		}
		return { true, "" };
	} else {
		auto error_msg = unmarked_error(result.parse_error.to_str(
				tau_parser::error::info_lvl::INFO_BASIC),
			input, result.parse_error.loc);
		last_stop_ = result.parse_error.at_eof() ? input.size()
			: std::min(result.parse_error.loc, input.size());
		TAU_LOG_DEBUG << "Part " << part << " failed to parse: "
			<< error_msg;
		return { false, error_msg };
	}
};

/// @p msg, a parse error located in a part as "at L:C (offset)", with L
/// counted from line @p first_line + 1 of the spec instead of from 1. The
/// offset stays that in the part, whose text the message quotes after it.
inline std::string error_at_spec_line(const std::string& msg,
	size_t first_line)
{
	for (size_t at = msg.find(" at "); at != std::string::npos;
		at = msg.find(" at ", at + 1))
	{
		size_t i = at + 4, b = i;
		while (i < msg.size() && std::isdigit((unsigned char) msg[i])) ++i;
		if (i == b || i >= msg.size() || msg[i] != ':') continue;
		size_t j = i + 1;
		while (j < msg.size() && std::isdigit((unsigned char) msg[j])) ++j;
		if (j == i + 1 || msg.compare(j, 2, " (") != 0) continue;
		const size_t line = std::stoull(msg.substr(b, i - b)) + first_line;
		return msg.substr(0, b) + std::to_string(line) + msg.substr(i);
	}
	return msg;
}

template <NodeType node>
bool tau_spec<node>::parse_part(size_t part) {
	// GR-R4: the eof recorded by a premature get() is withdrawn once a
	// continuation arrives; any OTHER error stays fatal.
	if (eof_error_reported_ && eof_msg_) {
		errors_.erase(std::remove(errors_.begin(), errors_.end(),
			eof_msg_.value()), errors_.end());
		eof_error_reported_ = false;
	}
	if (errors_.size()) return false;

	if (!eof_msg_) current_part_ = parts_[part];
	else current_part_ += "\n" + parts_[part];
	TAU_LOG_DEBUG << "Parsing part " << part << ": " << current_part_;

	auto [found, error_msg] = parse_(current_part_, part);
	if (found) {
		// A blank or comment-only line holds no spec part. It joins
		// the part before it instead of replacing it, so a line after
		// it can still continue that part; with no tree of its own,
		// a continuation clears the tree of that part, not this one.
		if (!tau_parser::tree::get(parsed_[part]).has_child()) {
			parsed_[part] = nullptr;
			prev_part_ += "\n" + current_part_;
		} else prev_part_ = current_part_; // save for continuation
		current_part_ = "";
		return true; // success
	} else {
		parsed_[part] = nullptr;
		if (eof_check(error_msg)) return true; // expect more input
		const size_t stop = last_stop_; // the next parse has its own
		// if error other than eof, reparse with previous part to
		// check if it is actually a continuation
		if (parse_with_prev_part(part)) return true;
		// if another error, fail with error message, at the line of the
		// spec: the parser counts from the start of the part, one line
		// of the spec (several when it continues an earlier one)
		const size_t first_line = part - std::min<size_t>(part,
			static_cast<size_t>(std::count(current_part_.begin(),
				current_part_.end(), '\n')));
		errors_.push_back(first_line
			? error_at_spec_line(error_msg, first_line) : error_msg);
		failed_at_ = stop;
		for (size_t p = 0; p < first_line; ++p)
			failed_at_ += parts_[p].size() + 1;
		return false;
	}
}

template <NodeType node>
bool tau_spec<node>::parse_with_prev_part(size_t part) {
	if (part == 0) return false;

	std::string with_prev = prev_part_ + "\n" + current_part_;
	TAU_LOG_DEBUG << "Retrying part " << part
		<< " as a continuation of the previous part: " << with_prev;

	auto [found, error_msg] = parse_(with_prev, part);
	if (found) { // it is a continuation of the previous part
		// clear previous parsed part
		for (size_t p = part; p > 0; --p) if (parsed_[p - 1]) {
			parsed_[p - 1] = nullptr; break;
		}
		prev_part_ = with_prev; // save for possible continuation
		return true; // success
	} else {
		if (eof_check(error_msg)) return true; // expect more input
		// if error other than eof, parse attempt failed, return false silently
		return false;
	}
}

// An `overflow on|off` directive holds from where it stands until the
// next one, and so does a `rounding` directive. The main formula goes
// last in the assembled spec, so when a directive follows it, the mode in
// force where it stands is restated right before it.
struct statement_mode {
	using ptree = tau_parser::tree;
	/// The nonterminal of the first word of the directive, which the
	/// grammar reads as an overflow_directive in both cases.
	size_t word;
	/// The directive in the text of the mode in force where the text
	/// starts.
	std::string initial;
	// The last directive on each side of the main formula.
	tref before = nullptr, after = nullptr;

	// Whether the parsed part @p n is a directive that sets this mode.
	// (The words themselves are trimmed from the parse tree.)
	bool sets_mode(tref n) const {
		const auto& t = ptree::get(n);
		return t.get_nt() == tau_parser::overflow_directive
			&& t.first_tree().get_nt() == word;
	}

	// The directive that sets the mode in force where the text starts.
	// Read it only if none preceded the main, once for both the
	// comparison with later statements and the restatement.
	tref main_directive(tau_dynamic_context& names) {
		if (before) return before;
		tau_guards::use_configured();
		auto parsed = tau_parser::instance().parse(initial.c_str(),
			initial.size(), { .start = tau_parser::spec_multiline,
				.dynamic_ctx = &names });
		if (parsed.found)
			for (tref c : ptree::get(parsed.get_shaped_tree2()).children())
				if (sets_mode(c)) before = c;
		return before;
	}

	bool changed(tau_dynamic_context& names) {
		// The nonterminal of the mode a directive sets (overflow_off,
		// rounding_up, ...): the last one it holds. After the word comes
		// overflow_mode or rounding_to, each with a single child.
		auto mode_set_by = [](tref directive) {
			return ptree::get(directive).second_tree().first_tree().get_nt();
		};
		if (!after || after == before) return false;
		tref first = main_directive(names);
		return !first || mode_set_by(after) != mode_set_by(first);
	}
};

template <NodeType node>
result<tref> tau_spec<node>::build_parse_tree() {
	using ptree = tau_parser::tree;
	result<tref> r;
	trefs defs;
	tref main = nullptr;

	typename tau::get_options opts = get_options();
	opts.infer_ba_types = false; // disable type inference for printer
	opts.warn_implicit_always = false; // the build warns
	opts.check_spec_time = nullptr;
	// Feeds a display-only string, so its own signature stays fixed; it
	// merges the parse call's report into the enclosing r instead.
	auto ptree_to_str = [&opts, &r](tref n) {
		tref tn = r.merge_take(tau::get(ptree::get(n), opts))
			.value_or(nullptr);
		return tn ? TAU_TO_STR(tn) : ptree::get(n).print_in_line_to_str();
	};

	statement_mode tracks[] = {
		{ tau::overflow_sym, std::string("overflow ")
			+ (arith_overflow_off ? "off" : "on") },
		{ tau::rounding_sym, std::string("rounding ")
			+ rounding_mode_name(rounding_mode) } };
	added_main_modes_restated_ = 0;
	// Find the main formula in the parsed parts. Each further one is a
	// statement of the same specification, which is their conjunction
	// (join_statements); beside a main given by add(), after one with
	// no '.' at its end, or read under another overflow or rounding mode
	// than the first, it is an error.
	trefs more;
	size_t last_main_part = 0;
	// Whether the text of part @p i ends with a '.', a comment after it
	// left out. Two statements of one part have it between them by the
	// grammar; a part that ends without one leaves its statement open.
	auto part_is_ended = [this](size_t i) {
		auto ends = [](std::string_view line) {
			const size_t last = line.find_last_not_of(" \t\r\n\v\f");
			return last != std::string_view::npos && line[last] == '.';
		};
		const std::string_view line = parts_[i];
		if (ends(line)) return true;
		// a # in a quoted text that a pair of braces begins with starts
		// no comment
		for (size_t c = 0; (c = line.find_first_of("{#", c))
			!= std::string_view::npos; )
		{
			const bool comment = line[c++] == '#';
			if (!comment) c = quoted_text_end(line, c);
			else if (ends(line.substr(0, c - 1))) return true;
		}
		return false;
	};
	auto fail = [&](const std::string& message) {
		errors_.push_back(message);
		return r.with_error(code::parse_error, message);
	};
	for (size_t i = 0; i < parts_.size(); ++i) if (parsed_[i]) {
		for (tref c : ptree::get(parsed_[i]).children()) {
			if (!tau::get(c).is(tau::main)) {
				for (auto& m : tracks) if (m.sets_mode(c)) {
					if (main || (main_ && i >= main_at_)) m.after = c;
					else m.before = c;
				}
				defs.push_back(c);
				continue;
			}
			if (!main_ && !main) {
				main = c;
				last_main_part = i;
				continue;
			}
			if (main_ || (i != last_main_part && !part_is_ended(last_main_part))) {
				std::stringstream ss;
				ss << "Multiple main formulas: \""
					<< (main ? ptree_to_str(main) : TAU_TO_STR(main_->get()))
					<< "\" and \"" << ptree_to_str(c) << "\"";
				if (!main_) ss << "; a statement ends with a '.' before the next one";
				return fail(ss.str());
			}
			// Several statements form one main, typed under one mode of each kind.
			for (auto& m : tracks) if (m.changed(names_)) {
				const auto kind = m.initial.substr(0, m.initial.find(' '));
				return fail("The statements of a specification are read under one "
					+ kind + " mode; put the " + kind + " directive before the first of them");
			}
			more.push_back(c);
			last_main_part = i;
		}
	}
	if (!main && !main_) {
		TAU_LOG_DEBUG << "No main formula among the parsed parts, "
			<< defs.size() << " definitions found";
		return fail("No main formula");
	}
	// A main given by add() needs the same restatement. build() moves
	// those directives past the added definitions.
	for (auto& m : tracks) if (m.after) {
		tref d = m.main_directive(names_);
		if (!d) continue;
		defs.push_back(d);
		if (main_) ++added_main_modes_restated_;
	}
	// build spec parse tree from parsed parts
	auto pnode = [](const auto& literal) -> tau_parser::pnode {
		return { tau_parser::instance().literal(literal), { 0, 0 } };
	};
	auto spec = pnode(tau::spec);
	trefs children;
	if (!defs.empty())
		children.push_back(ptree::get(pnode(tau::definitions), defs));
	if (main) children.push_back(main);
	children.insert(children.end(), more.begin(), more.end());
	return r.with_value(children.empty() ? ptree::get(spec) // nothing
		: ptree::get(spec, children));
}

/// Adds the definitions @p called of the session to @p spec, and those of its own, which
/// the tree @p built has, that stand behind them (stands_behind). False when one cannot
/// be added.
template <NodeType node>
bool add_called_definitions(tau_spec<node>& spec, tref built,
	const rewriter::rules& called)
{
	using tau = tree<node>;
	using tt = typename tau::traverser;
	for (const auto& [head, body] : called)
		if (!spec.add_called(tau::get(tau::rec_relation, head->get(), body->get())))
			return false;
	if (tau::get(built).is(tau::start)) built = tau::get(built).first();
	for (tref own : tt(built) | tau::definitions || tt::children || tt::refs)
		if (stands_behind<node>(own, called) && !spec.add(own)) return false;
	return true;
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__TAU_SPEC_TMPL_H__
