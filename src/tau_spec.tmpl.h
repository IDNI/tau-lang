// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__TAU_SPEC_TMPL_H__
#define __IDNI__TAU__TAU_SPEC_TMPL_H__

#include "tau_spec.h"
#include "overflow_mode.h"
#include "rounding_mode.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "tau_spec"

namespace idni::tau_lang {

/// Whether @p n is a directive that says how what follows it is typed:
/// `overflow on|off` or `rounding ...`.
template <NodeType node>
bool is_mode_directive(tref n) {
	using tau = tree<node>;
	return tau::get(n).is(tau::overflow_directive)
		|| tau::get(n).is(tau::rounding_directive);
}

template <NodeType node>
tau_spec<node>::tau_spec() = default;

// read partially a part of a tau_spec
// (or multiple if a new line is encountered)
template <NodeType node>
bool tau_spec<node>::parse(const std::string& tau_spec_part) {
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
	auto fail = [&](std::string_view msg) -> result<tref> {
		TAU_LOG_DEBUG << "Spec not built, parse errors: "
			<< LOG_VAL(errors_);
		for (const auto& error : errors_)
			r.error(code::parse_error, error);
		// Skip msg when errors_ already holds the same text.
		const std::string m(msg);
		if (errors_.empty()
			|| std::find(errors_.begin(), errors_.end(), m)
				== errors_.end())
			r.error(code::parse_error, m);
		return std::move(r);
	};

	// A get() while a continuation is pending IS an error for the caller
	// that asked (the REPL reports "Syntax Error: Unexpected end" from it),
	// but GR-R4: it must not be STICKY -- a later parse() may still
	// complete the spec, so parse_part() removes this entry again.
	if (is_eof()) {
		if (!eof_error_reported_) {
			errors_.push_back(eof_msg_.value());
			eof_error_reported_ = true;
		}
		return fail(messages::failed_to_parse_spec);
	}
	if (!errors_.empty()) return fail(messages::failed_to_parse_spec);

	TAU_TRY(tref ptree, build_parse_tree());

	// Warm-ups are read before reget: until then no construction hook may
	// fold a tautological atom and the lookback it is written with.
	std::optional<use_hooks_guard<node>> hooks_off;
	if (mode_ != build_mode::folded) hooks_off.emplace(false);
	// The parts given by add() that were read without ADT flattening are
	// flattened below, after the parsed parts, with every type this spec
	// declares, the parsed parts' own included. The formals of their
	// definitions are recorded first, so a call in the parsed parts
	// expands a tuple argument by them, as in the text in one piece,
	// where the definitions are read before the main formula.
	declared_types declared;
	bool flatten = false;
	if (main_ || !defs_.empty()) {
		declared = declared_type_defs();
		flatten = added_unflattened(declared.defs);
	}
	if (flatten) record_added_formals(declared.defs);
	auto opts = get_options(); // transform to tau tree
	tref as_written = nullptr;
	opts.as_written = &as_written;
	auto parsed = r.merge_take(tau::get(tau_parser::tree::get(ptree), opts));
	// a main or a definition (or a type definition) given by add() has no
	// tree as written, so a
	// parsed tree without it is not the specification: none then
	if (as_written && !main_ && defs_.empty() && !added_type_def_)
		as_written_ = tau::geth(as_written);
	if (!parsed) {
		// tau::get already attached its own error to r via merge;
		// errors_ still gets a matching entry for tau_spec's own
		// error surface (spec.errors()).
		errors_.push_back("spec failed to transform to tau tree");
		// The error tau::get attached says why (a semantic error with its
		// reason, a type conflict): the user reads that, not a second line
		// naming the internal tree. Without one, the general message.
		if (!r.has_error())
			r.error(code::parse_error, messages::failed_to_parse_spec);
		return r;
	}
	tref spec = *parsed;
	if (!spec) {
		errors_.push_back("spec failed to transform to tau tree");
		return fail("spec failed to transform to tau tree");
	}

	using tt = tau::traverser;
	// The parsed parts went through adt_flatten inside tau::get above; a
	// main or a definition given by add() did not. One read without
	// flattening still holds what only flattening reads (an annotation
	// naming a declared type, a member access), so it is flattened here
	// with the types this spec declares, as the parsed parts were. A tree
	// that was flattened already is joined as given (added_unflattened).
	tref added_main = main_;
	trefs added_defs = defs_;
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
	trefs added_main_modes;
	for (size_t i = 0; i < added_main_modes_restated_ && added_main
		&& !spec_defs.empty() && is_mode_directive<node>(spec_defs.back());
		++i)
	{
		added_main_modes.push_back(spec_defs.back());
		spec_defs.pop_back();
	}
	if (added_defs.size()) {
		TAU_LOG_DEBUG << "Definitions added with add() joined to the spec: "
			<< LOG_VAL(added_defs);
		for (tref def : added_defs) spec_defs.push_back(def);
	}
	for (tref mode : added_main_modes) spec_defs.push_back(mode);
	// A later function or predicate definition of the same head, up to the
	// names of its parameters, replaces the earlier one in place, and a
	// recurrence takes those without an index out (definition_places).
	{
		definition_places<node> places;
		std::vector<size_t> at; // where the definition of each place stands
		for (size_t i = 0; i < spec_defs.size(); ++i) {
			const auto& d = tau::get(spec_defs[i]);
			if (!d.is(tau::rec_relation)) continue;
			const auto p = places.put(d[0].get());
			for (size_t out : p.out) spec_defs[at[out]] = nullptr;
			places.take_out(at, p);
			if (p.at == at.size()) at.push_back(i);
			else spec_defs[at[p.at]] = std::exchange(spec_defs[i], nullptr);
		}
		std::erase(spec_defs, nullptr);
	}
	if (spec_defs.size()) spec = tau::get(tau::spec,
		tau::get(tau::definitions, spec_defs), main);
	else spec = tau::get(tau::spec, main);
	TAU_LOG_DEBUG << "Spec assembled from the parsed parts: " << LOG_FM(spec);

	auto& defs = definitions<node>::instance();
	auto result = [&] {
		const text_around_scope text(spec);
		return infer_ba_types<node>(spec, defs.get_global_scope(),
			defs.get_definition_heads(), { .diagnostics = &r.report() });
	}();
	spec = result.first;
	if (!spec) {
		errors_.push_back(std::string(messages::type_inference_failed));
		return fail(messages::type_inference_failed);
	}
	// The `overflow on|off` and `rounding` directives did their work when the
	// parts were typed (infer_ba_types, overflow_mode.h, rounding_mode.h); the
	// typed parts depend on no mode.
	if (tref ds = tt(spec) | tau::definitions | tt::ref; ds) {
		trefs kept;
		for (tref d : tau::get(ds).get_children())
			if (!is_mode_directive<node>(d)) kept.push_back(d);
		if (kept.size() != tau::get(ds).children_size()) {
			trefs ch;
			for (tref c : tau::get(spec).get_children())
				if (c != ds) ch.push_back(c);
				else if (!kept.empty())
					ch.push_back(tau::get(tau::definitions, kept));
			spec = tau::get(tau::get(spec).value, ch);
		}
	}
	TAU_TRY_VOID(defs.get_io_context()->update_types(result.second));
	defs.set_global_scope(std::move(result.second));
	TAU_LOG_DEBUG << "Spec after type inference: " << LOG_FM(spec);
	if constexpr (pack_has_tau_ba_v<node>) if (main_ || !defs_.empty()) {
		// a part given by add() was read without the others
		TAU_TRY(spec, expand_enclosing_definitions<node>(spec,
			defs.get_io_context()));
	}
	if (mode_ == build_mode::as_written) {
		spec = canonize_quantifier_ids<node>(spec);
		if (!spec) {
			errors_.push_back("simplification failed (reget)");
			return fail("simplification failed (reget)");
		}
		TAU_LOG_DEBUG << "Spec kept as written, not simplified";
		TAU_LOG_TRACE << "get/spec: " << LOG_FM(spec);
		return r.with_value(spec);
	}
	hooks_off.reset();
	if (tref fm = tt(spec) | tau::main | tau::wff | tt::ref;
		mode_ == build_mode::pinned && fm)
	{
		auto pinned = r.merge_take(pin_written_warm_ups<node>(fm));
		if (!pinned) {
			errors_.push_back("warm-up pinning failed");
			return r;
		}
		if (*pinned != fm)
			spec = rewriter::replace<node>(spec, fm, *pinned);
	}
	// what waits for the expansion of its calls is not folded
	spec = reget_canonized<node>(spec);
	if (!spec) {
		errors_.push_back("simplification failed (reget)");
		return fail("simplification failed (reget)");
	}
	TAU_LOG_TRACE << "get/spec: " << LOG_FM(spec);
	return r.with_value(spec);
}

template <NodeType node>
typename tau_spec<node>::declared_types
	tau_spec<node>::declared_type_defs() const
{
	using tt = tau::traverser;
	using ptree = tau_parser::tree;
	declared_types d{};
	auto name_of = [](tref td) { return tt(td) | tau::new_type_name | tt::data; };
	// A later declaration of a name replaces the earlier one in place, as
	// adt_registry::build does with the parsed ones after the session's.
	// Each name is held once, so the registry built from the list warns
	// about none again.
	auto declare = [&](tref td) {
		for (htref& h : d.defs)
			if (name_of(h->get()) == name_of(td)) { h = tau::geth(td); return; }
		d.defs.push_back(tau::geth(td));
	};
	// A type definition of the parsed parts is read on its own, without
	// flattening (which erases it) and without type inference; the parse
	// tree as tau::get reads it is left to the build.
	typename tau::get_options opts;
	opts.infer_ba_types = false;
	opts.flatten_adts = false;
	opts.reget_with_hooks = false;
	// The declarations go in in the order they were given, as in the spec
	// written in one piece: one given by add() after the parts parsed
	// before it (type_def_at_) and before those parsed after it, so the
	// later of an added and a parsed declaration of a name is the one kept.
	auto declare_added = [&](size_t at) {
		for (size_t j = 0; j < type_defs_.size(); ++j)
			if (std::min(j < type_def_at_.size() ? type_def_at_[j] : 0,
				parts_.size()) == at) declare(type_defs_[j]->get());
	};
	for (size_t i = 0; i < parts_.size(); ++i) {
		declare_added(i);
		if (parsed_[i])
			for (tref c : ptree::get(parsed_[i]).children())
				if (tau::get(c).is(tau::type_def))
					if (tref td = tau::get(ptree::get(c), opts)
						.value_or(nullptr); td)
					{
						d.parsed = true;
						declare(td);
					}
	}
	declare_added(parts_.size());
	return d;
}

template <NodeType node>
bool tau_spec<node>::added_unflattened(const htrefs& declared) const {
	using tt = tau::traverser;
	if (declared.empty() || (!main_ && defs_.empty())) return false;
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
	auto unflattened = [&is_declared](tref n) {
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
	for (tref d : defs_)
		if (tau::get(d).is(tau::rec_relation)) rrs.push_back(d);
	if (rrs.empty()) return;
	// adt_flatten drops the record of each definition it reads and
	// records the members of its tuple formals (io_context::adt_formals),
	// which a call reads. Only that is kept here: the tree is flattened
	// again with the main formula by flatten_added, which reports. The
	// types go in as declared apart, so a member access on a stream that
	// an added io def declares is left alone here.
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
	if (!main && defs.empty()) return r.with_value(true);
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
		defs_.push_back(def);
		TAU_LOG_DEBUG << "Definition added: " << LOG_FM(def);
	};
	// Several main formulas are the statements of one specification: their
	// conjunction, as in a text (join_statements). A term is no statement.
	auto set_main = [this](tref main) {
		if (main_) {
			if (!tau::get(main_).is(tau::wff) || !tau::get(main).is(tau::wff)
				|| main_at_ != parts_.size()) return false;
			use_hooks_guard<node> hooks_off(false);
			main = tau::build_wff_and(main_, main);
		}
		main_ = main;
		main_at_ = parts_.size();
		TAU_LOG_DEBUG << "Main formula set: " << LOG_FM(main_);
		return true;
	};
	// Recorded into this spec's own context (not defs_/spec_defs: a
	// type_def carries no wff/bf content for infer_ba_types to see), so
	// get_options()'s session_type_defs hands it to adt_flatten on every
	// later part() of this same spec, and flatten_added() applies it to
	// the parts given by add().
	//
	// A later declaration replaces an earlier one of the same name (see
	// adt_registry::build) -- keep one stored type_def per name, or the
	// warning it raises would fire again on every later part().
	auto add_type_def = [this](tref td) {
		added_type_def_ = true;
		size_t name_sid = tt(td) | tau::new_type_name | tt::data;
		htrefs& defs = type_defs_;
		size_t idx = defs.size();
		for (size_t i = 0; i < defs.size(); ++i)
			if ((tt(defs[i]->get()) | tau::new_type_name | tt::data)
				== name_sid) { idx = i; break; }
		if (idx == defs.size()) defs.push_back(tau::geth(td));
		else defs[idx] = tau::geth(td);
		// given after the parts parsed so far (declared_type_defs)
		type_def_at_.resize(defs.size(), 0);
		type_def_at_[idx] = parts_.size();
		TAU_LOG_DEBUG << "Type definition added: " << LOG_FM(td);
	};
	switch (nt) {
	case tau::spec:
		// GR-R3: a second main that cannot be a statement beside the
		// first is refused loudly, as parse() does, instead of
		// vanishing behind a `true`.
		if (tref wff = t | tau::main | tt::first | tt::ref; wff)
			if (!set_main(wff)) {
				errors_.push_back("Multiple main formulas: \""
					+ TAU_TO_STR(main_) + "\" and \""
					+ TAU_TO_STR(wff) + "\"");
				return false;
			}
		if (trefs defs = t | tau::definitions
			|| tau::rec_relation || tt::refs; defs.size())
				for (tref def : defs) add_def(def);
		// The grammar allows io defs inside `definitions` too
		// (definitions => (rec_relation | input_def | output_def
		// | type_def)+), so they are kept like the top-level cases below.
		if (trefs defs = t | tau::definitions
			|| tau::input_def || tt::refs; defs.size())
				for (tref def : defs) add_def(def);
		if (trefs defs = t | tau::definitions
			|| tau::output_def || tt::refs; defs.size())
				for (tref def : defs) add_def(def);
		// A type definition of a spec that was not flattened is kept
		// as a top-level one is: without it, the annotations naming
		// the type could not be read.
		if (trefs tds = t | tau::definitions
			|| tau::type_def || tt::refs; tds.size())
		{
			added_spec_type_def_ = true;
			for (tref td : tds) add_type_def(td);
		}
		break;
	case tau::bf:
	case tau::wff:
		if (!set_main(expr)) {
			errors_.push_back("Multiple main formulas: \""
				+ TAU_TO_STR(main_) + "\" and \""
				+ TAU_TO_STR(expr) + "\"");
			return false;
		}
		break;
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
	if (mode_ == build_mode::as_written) hooks_off.emplace(false);
	TAU_TRY(auto nso_rr, tau_lang::get_nso_rr<node>(spec));
	return r.with_value(std::move(nso_rr));
}

template <NodeType node>
typename tree<node>::get_options tau_spec<node>::get_options() const {
	auto& defs = definitions<node>::instance();
	return typename tau::get_options{
		.parse = { .start = tau::spec_multiline, .dynamic_ctx = &names_ },
		.infer_ba_types = true,
		.use_default_types = false,
		.reget_with_hooks = false,
		.definition_heads = defs.get_definition_heads(),
		.global_scope = defs.get_global_scope(),
		.context = defs.get_io_context(),
		.session_type_defs = &type_defs_,
		.warn_implicit_always = warn_implicit_always_,
		.check_spec_time = check_time_,
		.like_applications = &like_applications_,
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
		defs.get_io_context(), defs.get_definition_heads(), &names_,
		names_before_);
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

	// An `overflow on|off` directive holds from where it stands until the
	// next one, and so does a `rounding` directive. The main formula goes
	// last in the assembled spec, so when a directive follows it, the mode in
	// force where it stands is restated right before it.
	struct mode_track {
		/// The nonterminal of the first word of the directive, which the
		/// grammar reads as an overflow_directive in both cases.
		size_t word;
		/// The directive in the text of the mode in force where the text
		/// starts.
		std::string initial;
		tref main_directive = nullptr, last = nullptr;
		bool after_main = false;
		// The same for a main given by add() after the first main_at_ parts.
		tref added_main_directive = nullptr;
		bool after_added_main = false;
	};
	mode_track tracks[] = {
		{ tau::overflow_sym, std::string("overflow ")
			+ (arith_overflow_off ? "off" : "on") },
		{ tau::rounding_sym, std::string("rounding ")
			+ rounding_mode_name(rounding_mode) } };
	added_main_modes_restated_ = 0;
	// Whether the parsed part @p n is a directive that sets the mode @p m.
	// (The words themselves are trimmed from the parse tree.)
	auto sets_mode = [](const mode_track& m, tref n) {
		return tau::get(n).is(tau::overflow_directive)
			&& ptree::get(ptree::get(n).first()).is_nt()
			&& ptree::get(ptree::get(n).first()).get_nt() == m.word;
	};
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
	// The nonterminal of the mode a directive sets (overflow_off,
	// rounding_up, ...): the last one it holds.
	auto mode_set_by = [](tref directive) {
		size_t mode = 0;
		for (tref n = directive; n && ptree::get(n).is_nt(); ) {
			mode = ptree::get(n).get_nt();
			const trefs parts = ptree::get(n).get_children();
			n = parts.empty() ? nullptr : parts.back();
		}
		return mode;
	};
	// The directive that sets the mode in force where the text starts.
	auto mode_directive = [&](const mode_track& m) -> tref {
		const std::string& src = m.initial;
		tau_guards::use_configured();
		auto parsed = tau_parser::instance().parse(src.c_str(),
			src.size(), { .start = tau_parser::spec_multiline,
				.dynamic_ctx = &names_ });
		tref directive = nullptr;
		if (parsed.found)
			for (tref c : ptree::get(parsed.get_shaped_tree2()).children())
				if (sets_mode(m, c)) directive = c;
		return directive;
	};
	auto mode_in_force = [&](const mode_track& m, tref directive) {
		return mode_set_by(directive ? directive : mode_directive(m)); };
	for (size_t i = 0; i < parts_.size(); ++i) if (parsed_[i]) {
		for (tref c : ptree::get(parsed_[i]).children()) {
			for (auto& m : tracks) if (sets_mode(m, c)) {
				m.last = c;
				if (main) m.after_main = true;
				if (main_) {
					if (i < main_at_) m.added_main_directive = c;
					else m.after_added_main = true;
				}
			}
			if (tau::get(c).is(tau::main)) {
				// a statement after the ones found so far
				const bool further = !main_ && main
					&& (i == last_main_part
						|| part_is_ended(last_main_part));
				if (!main_ && !main) { // first main found
					main = c;
					for (auto& m : tracks) m.main_directive = m.last;
					last_main_part = i;
				} else if (further) {
					// the assembled specification has one main
					// formula, read under one mode of each kind
					for (const auto& m : tracks)
						if (m.last != m.main_directive
							&& mode_in_force(m, m.last)
								!= mode_in_force(m, m.main_directive))
					{
						const std::string kind = m.initial.substr(0,
							m.initial.find(' '));
						const std::string message = "The statements of "
							"a specification are read under one " + kind
							+ " mode; put the " + kind + " directive "
							"before the first of them";
						errors_.push_back(message);
						r.error(code::parse_error, message);
						return r;
					}
					more.push_back(c);
					last_main_part = i;
				} else {
					// When the first main came from add(),
					// local `main` is null here -- print main_
					// instead of dereferencing.
					std::stringstream ss; ss
						<< "Multiple main formulas: \""
						<< (main ? ptree_to_str(main)
							: TAU_TO_STR(main_))
						<< "\" and \""
						<<ptree_to_str(c) << "\"";
					if (!main_) ss << "; a statement ends with a "
						"'.' before the next one";
					errors_.push_back(ss.str());
					r.error(code::parse_error, ss.str());
					return r;
				}
			} else defs.push_back(c);
		}
	}
	if (errors_.empty() && !main && !main_) {
		errors_.push_back("No main formula");
		TAU_LOG_DEBUG << "No main formula among the parsed parts, "
			<< defs.size() << " definitions found";
		r.error(code::parse_error, "No main formula");
		return r;
	}
	for (auto& m : tracks) if (main && m.after_main) {
		if (!m.main_directive) m.main_directive = mode_directive(m);
		if (m.main_directive) defs.push_back(m.main_directive);
	}
	// A main given by add() goes last too; build() moves this restated
	// mode after the definitions given by add(), right before it.
	for (auto& m : tracks) if (main_ && m.after_added_main) {
		if (!m.added_main_directive)
			m.added_main_directive = mode_directive(m);
		if (m.added_main_directive) {
			defs.push_back(m.added_main_directive);
			++added_main_modes_restated_;
		}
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
		if (!spec.add(tau::get(tau::rec_relation, head->get(), body->get())))
			return false;
	if (tau::get(built).is(tau::start)) built = tau::get(built).first();
	for (tref own : tt(built) | tau::definitions || tt::children || tt::refs)
		if (stands_behind<node>(own, called) && !spec.add(own)) return false;
	return true;
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__TAU_SPEC_TMPL_H__
