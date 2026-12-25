// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "api.h"
// api<node>::apply_preferences wraps the free apply_preferences<node>
// function; preferences.h's own #include "api.h" is a no-op here (the
// api.h guard is already set, and the class is fully declared by now).
#include "preferences.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "api"

namespace idni::tau_lang {

// Helper functions
// ------------------------------------------------------------

// Renders a tref->tref map (e.g. a solver solution) as printed strings,
// key and value each through to_str<node>.
template <NodeType node>
std::map<std::string, std::string> to_str(const subtree_map<node, tref>& m) {
	std::map<std::string, std::string> sm;
	for (auto [k, v] : m) sm[to_str<node>(k)] = to_str<node>(v);
	return sm;
}

// The body of a string overload: @p expr read by @p parse, @p f, the tref
// overload, on the tree it gives, and the result printed.
template <NodeType node, typename P, typename F>
result<std::string> parse_apply_print(const std::string& expr, P&& parse,
	F&& f)
{
	return with_budget<node>([&] {
		return parse(expr).and_then(f).transform(
			[](tref v) { return api<node>::to_str(v); });
	});
}

// ------------------------------------------------------------
// String API — convenience wrappers that accept/return std::string
// ------------------------------------------------------------
// Each method parses its string arguments via the corresponding
// get_* function, delegates to the tref overload, and serializes
// the result back to a string (or returns a structured error on failure).

// A parse that fails answers false; a call the budgets refused carries
// their runtime_error and answers nothing.
template <NodeType node>
static result<bool> parses_as(result<tref>&& parsed) {
	result<bool> r;
	if (parsed.has_value()) return r.with_value(true);
	if (report_has_code(parsed.report(), code::runtime_error)) {
		r.merge(std::move(parsed));
		return r;
	}
	return r.with_value(false);
}

template <NodeType node>
result<bool> api<node>::is_term(const std::string& term) {
	return parses_as<node>(get_term(term));
}

template <NodeType node>
result<bool> api<node>::is_formula(const std::string& formula) {
	return parses_as<node>(get_formula(formula));
}

// Using definitions
// ------------------------------------------------------------

template <NodeType node>
result<std::string> api<node>::apply_def(
	const std::string& def, const std::string& expr)
{
	return with_budget<node>([&] {
		return apply_defs(std::set<std::string>{ def }, expr);
	});
}

// Reads the expression given to the string apply_defs and apply_all_defs.
// A formula or a term is read untyped, as the definitions are: a spec infers
// default types into the call's arguments. A call typed as written
// (`f(z:sbf)`) is typed against its head when the definitions are applied
// (calls_typed_as), as simplify types it. A formula written as a spec, with the
// trailing '.', is read the same way. Only an input that is no formula or
// term, a spec with its own definitions, is read as a spec. A bare call
// parses as a predicate call; it is a function call when one of @p heads,
// the heads of the definitions applied, is a function head of its
// signature.
template <NodeType node>
result<tref> read_for_defs(const std::string& expr, const trefs& heads) {
	using tau = tree<node>;
	using tt = typename tau::traverser;
	result<tref> r;
	std::string text = expr;
	if (size_t last = text.find_last_not_of(" \t\r\n");
		last != std::string::npos && text[last] == '.')
			text.resize(last);
	tref parsed = nullptr;
	auto fot = api<node>::get_formula_or_term(text);
	if (fot.has_value()) {
		parsed = fot.value();
		r.merge(std::move(fot));
	} else {
		auto spec = api<node>::get_spec_or_term(expr);
		if (!spec.has_value()) {
			r.merge(std::move(fot));
			r.merge(std::move(spec));
			DBG(assert(r.is_well_formed());)
			return r;
		}
		parsed = spec.value();
		r.merge(std::move(spec));
		append_rejected_candidate(r, "the input is not a single "
			"formula or term", expr, std::move(fot).report());
	}
	if (tref call = tau::get(parsed).is(tau::wff)
		? tt(parsed) | tau::wff_ref | tau::ref | tt::ref : nullptr)
	{
		const rr_sig sig = get_rr_sig<node>(call);
		for (tref head : heads) {
			// a function head is wrapped in bf, or a bare ref when the
			// definition was read without type inference
			const auto& h = tau::get(head);
			tref ref = h.is(tau::ref) ? head
				: h.is(tau::bf) ? unwrap_to_ref<node>(head) : nullptr;
			if (ref && get_rr_sig<node>(ref) == sig) {
				TAU_TRY(parsed, api<node>::get_term(text));
				break;
			}
		}
	}
	return r.with_assert_check_value(parsed);
}

// A spec keeps its spec shape through the application, which renders with a
// trailing '.'; the result is its main formula.
template <NodeType node>
std::string applied_to_str(tref a) {
	using tau = tree<node>;
	using tt = typename tau::traverser;
	if (tau::get(a).is(tau::spec)) {
		tref main = tt(a) | tau::main | tau::wff | tt::ref;
		if (!main) main = tt(a) | tau::main | tau::bf | tt::ref;
		if (main) a = main;
	}
	return api<node>::to_str(a);
}

template <NodeType node>
result<std::string> api<node>::apply_defs(
	const std::set<std::string>& defs, const std::string& expr)
{
	return with_budget<node>([&] {
		result<std::string> r;
		subtree_set<node> tdefs;
		trefs heads;
		// The definitions given apply here, not the registered ones, so
		// these are read without the registered heads, and the
		// expression with the given heads alone: a registered definition
		// of the same name, of other types, refuses neither.
		const std::vector<htref> no_heads;
		std::vector<htref> given_heads;
		// A definition that fails to parse fails the call: the tref-level
		// apply_defs skips a null definition, which would hide it. The
		// definitions apply to this call only; they are not registered in
		// the global definition store.
		for (const std::string& def : defs) {
			definition_heads_scope<node> scope(&no_heads);
			auto d = r.merge_take(tau::get(def,
				get_options<node>(tau::rec_relation, true)));
			if (!d) {
				DBG(assert(r.is_well_formed());)
				return r;
			}
			if (!*d) return r.with_assert_check_error(code::parse_error,
				"Failed to parse definition");
			tdefs.insert(*d);
			heads.push_back(tau::get(*d).first());
			given_heads.push_back(tau::geth(heads.back()));
		}
		tref parsed = nullptr;
		{
			definition_heads_scope<node> scope(&given_heads);
			TAU_TRY(parsed, read_for_defs<node>(expr, heads));
		}
		TAU_TRY(tref a, apply_defs(tdefs, parsed));
		return r.with_assert_check_value(applied_to_str<node>(a));
	});
}

template <NodeType node>
result<std::string> api<node>::apply_all_defs(const std::string& expr) {
	return with_budget<node>([&] {
		result<std::string> r;
		trefs heads;
		for (const auto& [head, body] :
			definitions<node>::instance().get_sym_defs())
				heads.push_back(head->get());
		TAU_TRY(tref parsed, read_for_defs<node>(expr, heads));
		TAU_TRY(tref a, apply_all_defs(parsed));
		return r.with_assert_check_value(applied_to_str<node>(a));
	});
}

// Substitution
// ------------------------------------------------------------

// An argument of a substitution as written: typed as far as its text says,
// and nothing in it folded. get_formula_or_term simplifies, and the hooks
// fold an untyped `x & x` as a Boolean meet before the substitution can make
// it a meet of qlt points; the result is typed as a whole and folded by the
// tree overloads (type_then_fold), as the REPL's input is.
template <NodeType node>
result<tref> substitution_argument(const std::string& text) {
	using tau = tree<node>;
	result<tref> r;
	// what is replaced is what was written
	const quantified_values_as_written_scope quantifiers;
	auto as_written = get_options<node>(tau::fm_or_term, true);
	as_written.reget_with_hooks = false;
	TAU_TRY(tref e, tau::get(text, as_written));
	if (!e) return r.with_assert_check_error(code::parse_error,
		"Failed to parse formula or term");
	e = tau::trim(e);
	if (tau::get(e).is(tau::wff))
		e = resolve_io_vars<node>(
			*definitions<node>::instance().get_io_context(), e);
	if (!e) return r.with_assert_check_error(code::internal_error,
		"Failed to parse formula or term");
	return r.with_assert_check_value(e);
}

template <NodeType node>
result<std::string> api<node>::substitute(
	const std::string& expr,
	const std::string& that,
	const std::string& with)
{
	return with_budget<node>([&] {
		result<std::string> r;
		TAU_TRY(tref e, substitution_argument<node>(expr));
		TAU_TRY(tref t, substitution_argument<node>(that));
		TAU_TRY(tref w, substitution_argument<node>(with));
		TAU_TRY(tref s, substitute(e, t, w));
		return r.with_assert_check_value(to_str(s));
	});
}

template <NodeType node>
result<std::string> api<node>::substitute(
	const std::string& expr,
	const std::map<std::string, std::string>& that_with)
{
	return with_budget<node>([&] {
		result<std::string> r;
		TAU_TRY(tref cur, substitution_argument<node>(expr));
		// Parse every pair, then apply them all in one simultaneous pass --
		// matches the tref overload's semantics (see api.tmpl.h).
		std::map<tref, tref> parsed;
		for (auto [that, with] : that_with) {
			TAU_TRY(tref t, substitution_argument<node>(that));
			TAU_TRY(tref w, substitution_argument<node>(with));
			// Two spellings of one pattern with different replacements
			// leave no single substitution to apply.
			if (auto [it, fresh] = parsed.emplace(t, w); !fresh
				&& it->second != w)
				return r.with_assert_check_error(code::invalid_argument,
					"the substitution replaces one pattern twice",
					{{label::value, truncate_for_message(that)}});
		}
		TAU_TRY(cur, substitute(cur, parsed));
		return r.with_assert_check_value(to_str(cur));
	});
}


// Normal forms
// ------------------------------------------------------------

template <NodeType node>
result<std::string> api<node>::boole_normal_form(const std::string& expr)
{
	// The tref overload runs simplify first, so both overloads agree.
	return parse_apply_print<node>(expr,
		[](const std::string& e) { return get_formula_or_term(e); },
		[](tref e) { return boole_normal_form(e); });
}

template <NodeType node>
result<std::string> api<node>::dnf(const std::string& expr) {
	return parse_apply_print<node>(expr,
		[](const std::string& e) { return get_formula_or_term(e); },
		[](tref e) { return dnf(e); });
}

template <NodeType node>
result<std::string> api<node>::cnf(const std::string& expr) {
	return parse_apply_print<node>(expr,
		[](const std::string& e) { return get_formula_or_term(e); },
		[](tref e) { return cnf(e); });
}

template <NodeType node>
result<std::string> api<node>::nnf(const std::string& expr) {
	return parse_apply_print<node>(expr,
		[](const std::string& e) { return get_formula_or_term(e); },
		[](tref e) { return nnf(e); });
}

template <NodeType node>
result<std::string> api<node>::onf(const std::string& fm, const std::string& var) {
	return with_budget<node>([&] {
		// The variable parses as a term: onf wraps a bare variable node in a
		// bf itself, so either form reaches onf_wff correctly.
		return get_term(var, false).and_then([&fm](tref v) {
			return get_formula(fm).and_then(
				[v](tref e) { return onf(e, v); });
		}).transform([](tref v) { return to_str(v); });
	});
}

template <NodeType node>
result<std::string> api<node>::pnf(const std::string& fm) {
	return parse_apply_print<node>(fm,
		[](const std::string& e) { return get_formula(e); },
		[](tref e) { return pnf(e); });
}

template <NodeType node>
result<std::string> api<node>::mnf(const std::string& expr) {
	return parse_apply_print<node>(expr,
		[](const std::string& e) { return get_formula_or_term(e); },
		[](tref e) { return mnf(e); });
}

// Procedures
// ------------------------------------------------------------

template <NodeType node>
result<std::string> api<node>::syntactic_term_simplification(
	const std::string& term)
{
	return parse_apply_print<node>(term,
		[](const std::string& e) { return get_term(e); },
		[](tref e) { return syntactic_term_simplification(e); });
}

template <NodeType node>
result<std::string> api<node>::syntactic_formula_simplification(
	const std::string& fm)
{
	return parse_apply_print<node>(fm,
		[](const std::string& e) { return get_formula(e); },
		[](tref e) { return syntactic_formula_simplification(e); });
}

template <NodeType node>
result<std::string> api<node>::normalize_term(const std::string& expr)
{
	return parse_apply_print<node>(expr,
		[](const std::string& e) { return get_term(e); },
		[](tref e) { return normalize_term(e); });
}

template <NodeType node>
result<std::string> api<node>::normalize_formula(
	const std::string& expr)
{
	return parse_apply_print<node>(expr,
		[](const std::string& e) { return get_formula(e); },
		[](tref e) { return normalize_formula(e); });
}

template <NodeType node>
result<std::string> api<node>::anti_prenex(const std::string& expr) {
	return parse_apply_print<node>(expr,
		[](const std::string& e) { return get_formula(e); },
		[](tref e) { return anti_prenex(e); });
}

template <NodeType node>
result<std::string> api<node>::eliminate_quantifiers(
	const std::string& expr)
{
	return parse_apply_print<node>(expr,
		[](const std::string& e) { return get_formula(e); },
		[](tref e) { return eliminate_quantifiers(e); });
}

template <NodeType node>
result<tref> api<node>::parse_as_written(const std::string& expr, bool check_time,
	typename tree<node>::facts_place facts)
{
	result<tref> r;
	auto fot = [&expr, check_time, facts] {
		// The decision procedures read the warm-up of each clause before
		// the construction hooks run (pin_written_warm_ups).
		use_hooks_guard<node> hooks_off(false);
		return read_formula_or_term<node>(expr, true, check_time, false,
			facts);
	}();
	if (fot.has_value()) return fot;
	auto spec = get_spec(expr, true, check_time, facts);
	if (!spec.has_value()) {
		r.merge(std::move(fot));
		r.merge(std::move(spec));
		DBG(assert(r.is_well_formed());)
		return r;
	}
	tref parsed = spec.value();
	r.merge(std::move(spec));
	// The input is read as a specification: why it is no formula is for
	// the debug log, not a warning about valid input.
	append_rejected_candidate(r, "the input is not a single formula or term",
		expr, std::move(fot).report());
	hide_rejected_candidates(r.report(), [](const std::string& m) {
		TAU_LOG_DEBUG << "The input is read as a specification, not as "
			"a formula: " << m;
	});
	return r.with_assert_check_value(parsed);
}

// Each decision on text below reads its input in a definitions_scope: the
// question types no stream for the specifications given after it.

template <NodeType node>
result<bool> api<node>::realizable(const std::string& expr) {
	return with_budget<node>([&] {
		definitions_scope<node> session;
		return parse_as_written(expr, true,
			tau::facts_place::conjunct).and_then([](tref e) {
			auto r = realizable(e);
			add_overflow_warnings(e, r);
			return r;
		});
	});
}

template <NodeType node>
result<tref> api<node>::bit_spec(const std::string& expr) {
	result<tref> r;
	const typed_text_scope typed(expr, &is_declared_stream<node>);
	// a spec file: its definitions, then the main formula
	TAU_TRY(tref spec, get_spec_as_written(expr));
	// with its definitions, which are applied below
	warn_implicit_always<node>(spec, r);
	quiet_implicit_always quiet;
	if (auto names = spec_free_variables<node>(spec); !names.empty())
		return r.with_error(code::invalid_argument,
			spec_free_variables_message(names));
	// The user's input, checked as realizable checks it, as written:
	// simplification below could fold a refused name away.
	TAU_TRY([[maybe_unused]] bool accepted, run_accepts(spec, true));
	TAU_TRY(auto defs, get_nso_rr(spec));
	using tt = typename tau::traverser;
	tref fm = tau::get(spec).is(tau::spec)
		? (tt(spec) | tau::main | tau::wff | tt::ref) : spec;
	// Applying definitions builds the formula again, which can fold away
	// the comparison that carries the start of a statement before
	// prepare_realizability keeps it (pin_written_warm_ups): without
	// definitions the formula is taken as written.
	if (!fm || !defs.rec_relations.empty()) {
		TAU_TRY(fm, nso_rr_apply<node>(defs));
	}
	// The formula realizable decides (realizability_target, whose checks
	// of the spec as written are made above), so that the circuit and the
	// machine read it as realizable and run do, normalized, not merely
	// prepared.
	TAU_TRY(fm, prepare_realizability(fm));
	TAU_TRY(fm, realizability_target_of(fm));
	return r.with_value(fm);
}

template <NodeType node>
result<std::string> api<node>::aiger(const std::string& expr) {
	return with_budget<node>([&] {
		definitions_scope<node> session;
		result<std::string> r;
		TAU_TRY(tref fm, bit_spec(expr));
		// bit_spec warned about the spec as written
		quiet_implicit_always quiet;
		TAU_TRY(tref written, get_spec_as_written(expr));
		TAU_TRY(auto circuit, aiger_of<node>(fm, written));
		return r.with_value(std::move(circuit));
	});
}

template <NodeType node>
result<bool> api<node>::unrealizable(const std::string& expr) {
	return with_budget<node>([&] {
		definitions_scope<node> session;
		return parse_as_written(expr, true,
			tau::facts_place::conjunct).and_then([](tref e) {
			auto r = realizable(e);
			add_overflow_warnings(e, r);
			if (r.has_value()) r = !r.value();
			return r;
		});
	});
}

template <NodeType node>
result<bool> api<node>::sat(const std::string& expr) {
	return with_budget<node>([&] {
		definitions_scope<node> session;
		return parse_as_written(expr, true,
			tau::facts_place::conjunct).and_then(
			[](tref e) { return sat(e); });
	});
}

template <NodeType node>
result<bool> api<node>::unsat(const std::string& expr) {
	return with_budget<node>([&] {
		definitions_scope<node> session;
		return parse_as_written(expr, true,
			tau::facts_place::conjunct).and_then(
			[](tref e) { return unsat(e); });
	});
}

template <NodeType node>
result<bool> api<node>::valid(const std::string& expr) {
	return with_budget<node>([&] {
		definitions_scope<node> session;
		auto read = [&expr] {
			const validity_asked_scope asked;
			return parse_as_written(expr, true,
				tau::facts_place::premise);
		}();
		return std::move(read).and_then(
			[](tref e) { return valid(e); });
	});
}

template <NodeType node>
result<bool> api<node>::valid_spec(const std::string& expr) {
	return with_budget<node>([&] {
		definitions_scope<node> session;
		auto read = [&expr] {
			const validity_asked_scope asked;
			return parse_as_written(expr, true,
				tau::facts_place::premise);
		}();
		return std::move(read).and_then(
			[](tref e) { return valid_spec(e); });
	});
}


template <NodeType node>
result<std::vector<std::string>> api<node>::unsat_core(
	const std::string& spec, bool realizability)
{
	return with_budget<node>([&] {
		definitions_scope<node> session;
		return get_spec(spec, true, true,
			tau::facts_place::conjunct).and_then([&](tref e) {
			return unsat_core(e, realizability);
		}).transform([](const trefs& core) {
			// each conjunct reads back with its types: a renamed bound
			// variable has none in the text otherwise, and `ex b1 b1 != 0
			// && b1 != 1` over bv[1] would read as tau
			print_all_types_scope typed;
			std::vector<std::string> out;
			for (tref c : core) out.push_back(to_str(c));
			return out;
		});
	});
}

// Solving
// ------------------------------------------------------------

// Render a solved variable's value the way the REPL does
// (print_solver_cmd_solution, repl_evaluator.tmpl.h): a compound BA constant
// already stringifies with its own type-tagged form (tau_tree_printers.tmpl.h's
// `ba_constant` case), so it goes through the generic printer unchanged; the
// atomic bf_t/bf_f nodes carry no BA type of their own, so serialize_constant
// recovers the declared type's own literal instead of the generic "0"/"1".
// fallback_type mirrors the REPL, resolving the variable's own type first and
// falling back to the formula's type only for untyped variables.
template <NodeType node>
std::map<std::string, std::string> serialize_solution(
	const solution<node>& sol, size_t fallback_type)
{
	using tau = tree<node>;
	using tt = typename tau::traverser;
	std::map<std::string, std::string> s;
	for (auto& [var, val] : sol) {
		// the value of a function is a term in x1, x2, ...
		if ((tt(val) | tau::ba_constant)
			|| tau::get(val).find_top(is<node, tau::variable>)) {
			s.emplace(tau::get(var).to_str(), tau::get(val).to_str());
			continue;
		}
		size_t t = find_ba_type<node>(var);
		if (t == 0) t = fallback_type;
		std::stringstream ss;
		auto ser = serialize_constant<node>(ss, val, t);
		// to_str() is the rendering of a non-BA element; a failed
		// serialization renders the same way and its report waits for the
		// next boundary
		if (!ser.has_value()) note_pending_failure(std::move(ser));
		s.emplace(tau::get(var).to_str(),
			ser.has_value() && ser.value() ? ss.str()
							 : tau::get(val).to_str());
	}
	return s;
}

template <NodeType node>
result<std::map<std::string, std::string>> api<node>::solve(
	const std::string& formula,
	solver_mode mode)
{
	return with_budget<node>([&] {
		definitions_scope<node> session;
		const reads_as_written_scope values;
		result<std::map<std::string, std::string>> r;
		TAU_TRY(tref fm, read_formula_input<node>(formula, true, true, false,
			true, true));
		tref written = fm;
		if (mode != solver_mode::general
			|| tau::get(fm).find_top(is<node, tau::capture>)) {
			auto raw = get_options<node>(tau::wff, false);
			raw.asks_functions = true;
			raw.operator_facts = tau::facts_place::conjunct;
			TAU_TRY(written, tau::get(formula, raw));
		}
		TAU_TRY(auto sol, solve_as_written<node>(fm, mode, written));
		return r.with_value(serialize_solution<node>(sol,
			find_ba_type_or_default<node>(fm)));
	});
}

template <NodeType node>
result<std::map<std::string, std::string>> api<node>::lgrs(
	const std::string& equation)
{
	return with_budget<node>([&] {
		definitions_scope<node> session;
		const reads_as_written_scope values;
		return get_formula(equation).and_then([](tref eq) {
			return lgrs(eq).transform(
				[eq](const subtree_map<node, tref>& sol) {
					return serialize_solution<node>(sol,
						find_ba_type_or_default<node>(eq));
				});
		});
	});
}

// Execution
// ------------------------------------------------------------

template <NodeType node>
result<interpreter<node>> api<node>::get_interpreter(
	const std::string& specification)
{
	return with_budget<node>([&] {
		interpreter_options options;
		return get_interpreter(specification, options);
	});
}

template <NodeType node>
result<interpreter<node>> api<node>::get_interpreter(
	const std::string& specification,
	interpreter_options& options)
{
	return with_budget<node>([&] {
		result<interpreter<node>> r;
		// the streams of a specification and their types are those of the
		// interpreter, which keeps them: the session is left as it was
		definitions_scope<node> session;
		TAU_LOG_TRACE << "get_interpreter/specification: "
			<< LOG_VAL(specification);
		const typed_text_scope typed(specification,
			&is_declared_stream<node>);
		// Parse the specification string into a tau_spec, reporting any
		// parse errors, then delegate to the tau_spec overload.
		tau_spec<node> spec;
		spec.take_operator_facts(tau::facts_place::conjunct);
		if (!spec.parse(specification)) {
			for (const auto& error : spec.errors()) {
				r.error(code::parse_error, error);
			}
			if (!r.has_error()) r.error(code::parse_error, messages::failed_to_parse_spec);
			add_parse_hint<node>(r, specification, spec.failed_at());
			TAU_LOG_DEBUG << "Specification failed to parse: "
				<< LOG_VAL(spec.errors());
			DBG(assert(r.is_well_formed());)
			return r;
		}
		// the tau_spec overload adds the early-time warning
		r = get_interpreter(spec, options);
		if (!r.has_value()) add_command_statement_hint(r, specification);
		DBG(assert(r.is_well_formed());)
		return r;
	});
}

template <NodeType node>
std::string api<node>::current_spec(const interpreter<node>& i) {
	// with the values the run played at its fixed steps, as
	// interpreter::current_spec reports it, and with the types its text
	// needs to read back (print_read_back_types_scope). One that reads
	// a hidden stream or a hidden choice of a compiled union or
	// complement is reported as interpreter::current_spec reports it, as
	// written: never a hidden name.
	// So is one that keeps updates as choices: their definitions.
	// So is one whose run plays a formula that implies it.
	if (i.written_spec_ || i.spec_reads_hidden())
		return i.current_spec();
	const tref fm = i.with_played_values(i.current_spec_fm());
	print_read_back_types_scope read_back;
	return TAU_TO_STR(fm);
}

template <NodeType node>
size_t api<node>::spec_revision(const interpreter<node>& i) {
	return i.spec_revision();
}

template <NodeType node>
result<std::vector<stream_at>> api<node>::get_inputs_for_step(
	interpreter<node>& i)
{
	return with_budget<node>([&] {
		result<std::vector<stream_at>> r;
		if (!r.merge_take(i.calculate_initial_spec()).value_or(false)) {
			return r.with_assert_check_error(code::internal_error,
				messages::failed_to_calculate_initial_spec);
		}
		// Build the set of input variables needed at the current time point,
		// filter to those within the spec's lookback window, and return
		// as (name, time_point) pairs.
		auto [step_inputs, _] = i.build_inputs_for_step(i.time_point);
		std::vector<stream_at> inputs;
		if (auto reads = i.provider_->read_set(step_inputs, i.memory,
			(int_t)i.time_point))
			step_inputs = *reads;
		else {
			TAU_TRY(step_inputs, i.appear_within_lookback(step_inputs));
		}
		TAU_LOG_DEBUG << "Inputs needed at time point " << i.time_point
			<< ": " << LOG_VAL(step_inputs);
		for (auto& var : step_inputs) {
			// an input of the universe of programs of a compiled value of
			// type tau (w_ps_u<j>) is fed by the run itself (step below),
			// never asked of the caller
			if (is_program_set_stream(get_var_name<node>(var))) continue;
			inputs.emplace_back(get_var_name<node>(var), i.time_point);
		}
		return r.with_assert_check_value(std::move(inputs));
	});
}

template <NodeType node>
const update_result& api<node>::last_update(const interpreter<node>& i) {
	return i.last_update;
}

// Whether a statement of @p rule constrains input streams alone: no program
// chooses them, so none keeps the rule. An output counts at whatever step it is
// read: `o5[t] = i7[t+1]` is delayed to `o5[t-1] = i7[t]`, which speaks of o5.
template <NodeType node>
bool constrains_inputs_alone(tref rule) {
	using tau = tree<node>;
	trefs statements;
	gather_top_conjuncts<node>(rule, statements);
	auto inputs_alone = [](tref c) {
		return !tau::get(c).equals_T()
			&& tau::get(c).find_top(is_child<node, tau::io_var>)
			&& !tau::get(c).find_top(is_uconst<node>)
			&& !tau::get(c).find_top([](tref n) {
				return is_child<node, tau::io_var>(n)
					&& tau::get(n).is_output_variable(); });
	};
	for (tref s : statements) {
		trefs parts;
		if (tau::get(s).child_is(tau::wff_always))
			gather_top_conjuncts<node>(tau::trim2(s), parts);
		else parts.push_back(s);
		if (std::ranges::any_of(parts, inputs_alone)) return true;
	}
	return false;
}

// Why no program keeps @p rule, an update the run refused with no reason of
// its own; or, for @p value, a value of type tau whose rule the update stream
// did not carry, why it did not. The answer takes a share of the limits of
// the command, so that naming a refusal never stops a step that was taken: a
// question that outgrows its share leaves the general reason.
template <NodeType node>
update_refusal refusal_of(tref rule, tref value = nullptr) {
	using tau = tree<node>;
	update_refusal why = update_refusal::unrealizable;
	limits_share share(10);
	// a question that runs out of its budget is undecided here, no error
	time_budget_handled budgets;
	try {
		if (value) {
			if (!is_update_value_zero<node>(value))
				return update_refusal::not_taken;
			rule = unpack_tau_constant<node>(value);
		}
		if (!rule || tau::get(rule).equals_F())
			return update_refusal::unsat;
		if (constrains_inputs_alone<node>(rule))
			why = update_refusal::restricts_inputs;
		// no trace at all: with every input read as an output, no
		// choice of them satisfies it. Its streams are registered for
		// the question only.
		definitions_scope<node> session;
		tref traces;
		{
			use_hooks_guard<node> hooks_off(false);
			traces = inputs_as_outputs<node>(rule,
				definitions<node>::instance().get_io_context());
		}
		auto some = api<node>::sat(traces);
		if (some.has_value() && !some.value())
			why = update_refusal::unsat;
	} catch (const limit_reached&) {}
	// what a stopped question computed may sit in any cache
	if (share.end()) tau::clear_caches();
	return why;
}

// Gives the update @p rule that @p i refused its reason, where the run gave
// none.
template <NodeType node>
void complete_refusal(interpreter<node>& i, tref rule) {
	if (i.last_update.status == update_status::refused
		&& !i.last_update.reason)
			i.last_update.reason = refusal_of<node>(rule);
}

// @p text without the '.' that may end a specification, and the space after
// it: a revision is read with it or without, as a rule given to a stream is.
inline std::string without_end(std::string text) {
	auto trim = [&text] {
		while (!text.empty() && std::isspace(
			static_cast<unsigned char>(text.back()))) text.pop_back();
	};
	trim();
	if (text.ends_with('.')) text.pop_back();
	return text;
}

// The update @p psi of @p i as update() and can_extend() read it: a parse
// error first, as their contract says, or the refusal of a time t outside
// every temporal operator, with the reason in api::last_update.
// @p psi has no '.' at its end here (without_end).
// @p types gives streams of @p psi a type, as read_formula_input takes it.
template <NodeType node>
result<tref> read_revision(interpreter<node>& i, const std::string& psi,
	subtree_map<node, size_t>* types = nullptr)
{
	i.last_update = update_result::nothing(i.spec_revision());
	auto read = read_formula_input<node>(psi, true, false, true, false, false,
		false, types);
	if (read.has_value()) return read;
	// no formula: several statements, or definitions before one
	const bool statements = report_has_code(read.report(),
		code::parse_error) && read_formula_input<node>(psi, true, false,
			false, false, false, true).has_value();
	if (statements) {
		read = read_formula_input<node>(psi, true, false, true, false,
			false, true, types);
		if (read.has_value()) return read;
	}
	i.last_update = update_result::refused(i.spec_revision(),
		report_has_code(read.report(), code::type_error)
			? update_refusal::type
		// it reads without the check of its time
		: statements || read_formula_input<node>(psi, true, false, false,
			false).has_value() ? update_refusal::open_time
		: update_refusal::parse);
	if (i.last_update.reason == update_refusal::parse)
		add_parse_hint<node>(read, psi);
	return read;
}

/** @internal @copydoc api::finish_step @endinternal */
template <NodeType node>
result<std::map<stream_at, std::string>> api<node>::finish_step(
	interpreter<node>& i, result<std::map<stream_at, std::string>>&& r,
	result<typename interpreter<node>::step_result>&& stepped, bool& goes_on)
{
	i.last_update = update_result::nothing(i.spec_revision());
	auto step_v = r.take_or_error(std::move(stepped), code::invalid_state,
		messages::no_input_provided);
	if (!step_v) {
		TAU_LOG_DEBUG << "Step at time point " << i.time_point
			<< " produced no output: no input or a failed step";
		DBG(assert(r.is_well_formed());)
		return r;
	}
	auto& [output, auto_continue] = *step_v;
	goes_on = auto_continue;

	// Write output values so they are recorded for subsequent steps
	if (!r.merge_take(i.write(output.value())))
		return r;

	// Build outputs for the step
	std::map<stream_at, std::string> outputs;
	TAU_LOG_DEBUG << "Step outputs: " << LOG_VAL(output.value());
	for (const auto& [out, val] : output.value()) {
		if (!i.is_written_output(out)) continue;
		std::stringstream ss;
		auto ser = r.merge_take(serialize_constant<node>(ss, val, i.ctx.type_of(out)));
		if (!ser) return r;
		if (!*ser) {
			return r.with_assert_check_error(code::invalid_output_stream,
				"No Boolean algebra element assigned to output",
				{{label::name, get_var_name<node>(out)},
				 {label::time_point, i.time_point}});
		}
		// the step has already advanced time_point: label by the
		// output's own time
		const int_t out_t = get_io_time_point<node>(tau::trim(out));
		if (out_t < 0) continue;
		outputs[{ get_var_name<node>(out), (size_t)out_t }] = ss.str();
	}

	// Run update if update stream is present and unequal to 0. step()'s own
	// value is the outputs map: the verdict of the update is in
	// api::last_update, and its report is merged in here.
	const auto began = limits_state::clock::now();
	auto update_r = get_update<node>(i, output.value());
	// An update can come from anybody who gives the run an input. One that
	// is not decided, for whatever reason, is refused with its errors as
	// warnings: the step is taken, and the run goes on under its rules.
	auto refuse_undecided = [&](report&& why) {
		demote_errors(why);
		r.append(std::move(why));
		r.warning("the update was not decided and is refused; the running "
			"specification stays");
		i.last_update = update_result::refused(i.spec_revision(),
			update_refusal::failed);
	};
	if (!update_r.has_value()) {
		refuse_undecided(std::move(update_r).report());
		return r.with_assert_check_value(std::move(outputs));
	}
	tref update = update_r.value();
	r.append(std::move(update_r).report());
	// An update with a time t outside every temporal operator is too
	// open, as update() refuses it: it is not performed, the step is taken
	// and the refusal is a warning beside its outputs.
	auto refused = update
		? work_on_update(i, began, [&] {
			return update_time_refusal<node>(i, i.current_spec_fm()); })
		: result<bool>{};
	if (update && refused.has_error()) {
		i.last_update = update_result::refused(i.spec_revision(),
			update_refusal::open_time);
		demote_errors_with_code(refused.report(), code::invalid_argument);
		if (refused.report().has_error())
			refuse_undecided(std::move(refused).report());
		else r.append(std::move(refused).report());
	}
	else if (update) {
		auto written = implicit_always_update_warnings<node>(i,
			i.current_spec_fm());
		auto updated = work_on_update(i, began, [&] {
			return i.update(update); });
		// An update that gives a stream of the run another type is
		// declined, as an input of another type is: the step is taken, its
		// outputs are returned, and the type error is a warning beside them.
		demote_errors_with_code(updated.report(), code::type_error);
		for (const auto& w : written) TAU_LOG_WARNING << w;
		// An update that was accepted and whose file cannot be opened
		// stops the run with its error, as the interpreter's own loop
		// does: the run does not go on under the old specification. Any
		// other failure is a refusal.
		if (updated.report().has_error()
			&& !report_has_code(updated.report(), code::io_error))
				refuse_undecided(std::move(updated).report());
		else {
			r.merge(std::move(updated));
			if (r.has_error()) return r;
			complete_refusal<node>(i, update);
		}
	}
	else {
		// A union that reads a step the run does not have is refused, with
		// its reason, before there is a formula to revise with.
		const bool said = i.last_update.status == update_status::refused;
		if (said) TAU_LOG_DEBUG << "The update was refused as it was read";
		else if (tref rule = i.rule_not_carried())
			i.last_update = update_result::refused(i.spec_revision(),
				refusal_of<node>(nullptr, rule));
		warn_if_update_dropped<node>(i, output.value());
	}

	return r.with_assert_check_value(std::move(outputs));
}

/** @internal @copydoc api::whole_step @endinternal */
template <NodeType node>
template <typename F>
result<std::map<stream_at, std::string>> api<node>::whole_step(
	interpreter<node>& i, bool pause, F&& step)
{
	bool goes_on = true;
	// around the limits: a step they stop, at whatever point, is not taken
	typename interpreter<node>::whole_or_nothing taken(i);
	auto r = taken.keep_with(with_budget<node>([&] {
		// a rule on an input, and the update of the step, are read with the
		// types of the run
		run_session_scope<node> of_run(i.ctx);
		return step(goes_on);
	}));
	if (!r.has_value() || !pause || goes_on) return r;
	TAU_LOG_DEBUG << "Execution pauses: auto continue is off";
	result<std::map<stream_at, std::string>> paused;
	paused.append(std::move(r).report());
	return paused.with_assert_check_error(code::invalid_state,
		messages::auto_continue_is_false);
}

template <NodeType node>
result<std::map<stream_at, std::string>> api<node>::step(
	interpreter<node>& i, std::map<stream_at, std::string> inputs,
	bool interactive)
{
	return whole_step(i, interactive, [&](bool& goes_on) {
		result<std::map<stream_at, std::string>> r;
		auto& ctx = i.ctx;
		i.last_update = update_result::nothing(i.spec_revision());

		if (!r.merge_take(i.calculate_initial_spec()).value_or(false)) {
			return r.with_assert_check_error(code::internal_error, messages::failed_to_calculate_initial_spec);
		}
		// The inputs the step reads, as interpreter::step reads them
		TAU_TRY(auto needed, get_inputs_for_step(i));
		// The inputs of the universe of programs of a compiled value of
		// type tau (w_ps_u<j>) are no caller's: the run plays them as
		// `run` does (universe_input_stream), and a value the caller
		// gives them is not taken.
		std::erase_if(inputs, [](const auto& in) {
			return is_program_set_stream(in.first.name); });
		for (const auto& stream : i.inputs)
			if (const std::string& name = get_var_name<node>(stream.first);
				is_program_set_stream(name))
				inputs[{ name, static_cast<size_t>(i.time_point) }]
					= universe_input_stream{}.value;
		// Build inputs for the step
		subtree_map<node, stream_at> step_input_map;
		trefs step_inputs;
		std::set<std::string> supplied;
		for (auto& [in, value] : inputs) {
			if (in.name == "this") continue;
			// a past time point would overwrite the memory of a step
			// already taken, a future one is not read yet
			if (in.time_point != static_cast<size_t>(i.time_point))
				return r.with_assert_check_error(code::invalid_argument,
					"the input is not at the current time point",
					{{label::name, in.name},
					 {label::time_point, in.time_point}});
			size_t var_name_sid = dict(in.name);
			auto has_var_name_sid = [&var_name_sid](const auto& it) {
				return get_var_name_sid<node>(it.first->get()) == var_name_sid;
			};
			auto it = std::find_if(ctx.inputs.begin(), ctx.inputs.end(),
						has_var_name_sid);
			if (it == ctx.inputs.end()) {
				// the flattener replaces a tuple stream by its members
				if (auto adt = ctx.adt_streams.find(var_name_sid);
					adt != ctx.adt_streams.end() && adt->second.is_input)
					return r.with_assert_check_error(
						code::invalid_input_stream,
						"a tuple stream takes its input member by member",
						{{label::name, in.name},
						 {label::time_point, in.time_point}});
				return r.with_assert_check_error(code::invalid_input_stream,
					"Input stream not found in context",
					{{label::name, in.name}, {label::time_point, in.time_point}});
			}
			// i.ctx is a copy of the process-wide context, which also
			// holds the inputs of every other machine and of earlier
			// specs. A name has to be one of the streams of this machine.
			if (std::ranges::none_of(i.inputs, [&](const auto& stream) {
					return get_var_name_sid<node>(stream.first) == var_name_sid; }))
				return r.with_assert_check_error(code::invalid_input_stream,
					"Input stream not found in context",
					{{label::name, in.name}, {label::time_point, in.time_point}});
			supplied.insert(in.name);
			step_inputs.emplace_back(
				build_in_var_at_n<node>(in.name, static_cast<int_t>(in.time_point),
					i.ctx.type_of(it->first->get())));
			step_input_map[step_inputs.back()] = in;
		}
		for (const stream_at& need : needed)
			if (!supplied.contains(need.name))
				return r.with_assert_check_error(code::invalid_input_stream,
					"the step reads an input that has no value",
					{{label::name, need.name},
					 {label::time_point, need.time_point}});
		assignment<node> values;

		// parse input values
		for (tref step_input : step_inputs) {
			const std::string& input_value =
						inputs[step_input_map[step_input]];
			size_t type_id = i.ctx.type_of(canonize<node>(step_input));
			missing_in_update_scope update_text(i.missing_in_update_from(
				step_input, input_value, i.time_point + 1));
			auto typing = typing_of_value<node>(input_value, type_id);
			auto cnst = r.merge_take([&] {
				const tau_stream_typing_scope as_typed(
					typing ? &*typing : tau_stream_typing_in_force);
				return ba_constants<node>::get_input(input_value,
					get_ba_type_tree<node>(type_id));
			}());
			if (!cnst) {
				const stream_at& sa = step_input_map[step_input];
				auto type_name = r.merge_take(get_ba_type_name<node>(type_id));
				return r.with_assert_check_error(code::parse_error,
					"Failed to parse input value",
					{{label::name, sa.name},
					 {label::value, truncate_for_message(input_value)},
					 {label::type_name, type_name.value_or(std::string("INVALID"))},
					 {label::time_point, sa.time_point}});
			}
			if (!r.merge_take(i.check_input_stream_types(typing))) {
				// a rule that types a stream of the run otherwise
				i.last_update = update_result::refused(
					i.spec_revision(), update_refusal::type);
				return r;
			}
			// the definitions the interpreter was built with, as a
			// revision reads them (interpreter::input_with_definitions)
			auto applied = r.merge_take(i.input_with_definitions(
				input_value, std::move(cnst.value())));
			if (!applied) return r;
			tref c = build_bf_ba_constant<node>(applied->first, type_id);
			// A parsed value its type does not hold is refused, not
			// read as a null.
			if (!c) return not_a_value_of_type<node>(r, type_id);
			TAU_TRY(bool is_open, has_open_tau_fm_in_constant<node>(c));
			if (is_open) {
				const stream_at& sa = step_input_map[step_input];
				return r.with_assert_check_error(code::invalid_argument,
					"the constant contains an open tau formula",
					{{label::name, sa.name},
					 {label::value, truncate_for_message(input_value)},
					 {label::time_point, sa.time_point}});
			}
			// what it says of a constant the run does not hold, as
			// interpreter::read reads it
			TAU_TRY(c, i.with_conditions_on_constants(c));
			i.record_offered_rule(get_var_name<node>(step_input),
				i.time_point, input_value, c);
			values[step_input] = c;
		}
		TAU_LOG_DEBUG << "Input values of the step at time point "
			<< i.time_point << ": " << LOG_VAL(values);

		return finish_step(i, std::move(r), i.step(values), goes_on);
	});
}

template <NodeType node>
result<std::map<stream_at, std::string>> api<node>::step(
	interpreter<node>& i)
{
	return step_from_streams(i, true);
}

template <NodeType node>
result<std::map<stream_at, std::string>> api<node>::step_noninteractive(
	interpreter<node>& i)
{
	return step_from_streams(i, false);
}

template <NodeType node>
result<std::map<stream_at, std::string>> api<node>::step_from_streams(
	interpreter<node>& i, bool pause)
{
	return whole_step(i, pause, [&](bool& goes_on) {
		result<std::map<stream_at, std::string>> r;
		if (!r.merge_take(i.calculate_initial_spec()).value_or(false)) {
			return r.with_assert_check_error(code::internal_error, messages::failed_to_calculate_initial_spec);
		}
		return finish_step(i, std::move(r), i.step(), goes_on);
	});
}

// The name of the type of each stream of @p streams, by its own name.
template <NodeType node, typename streams_t>
std::map<std::string, std::string> stream_types(const streams_t& streams,
	const io_context<node>& ctx)
{
	std::map<std::string, std::string> types;
	for (const auto& stream : streams) {
		auto name = get_ba_type_name<node>(ctx.type_of(stream.first));
		if (!name.has_value()) continue;
		std::string type = std::move(name.value());
		if (type.starts_with(':')) type.erase(0, 1);
		types[get_var_name<node>(stream.first)] = std::move(type);
	}
	return types;
}

template <NodeType node>
std::map<std::string, std::string> api<node>::input_types(
	const interpreter<node>& i)
{
	return stream_types<node>(i.inputs, i.ctx);
}

template <NodeType node>
result<typename api<node>::step_outcome> api<node>::take_step(
	interpreter<node>& i, const std::map<std::string, std::string>& inputs)
{
	typename interpreter<node>::whole_or_nothing taken(i);
	return taken.keep_with(with_budget<node>([&] {
		result<step_outcome> r;
		step_outcome done;
		done.update = update_result::nothing(i.spec_revision());
		TAU_TRY(auto needed, get_inputs_for_step(i));
		for (const stream_at& need : needed)
			if (!inputs.contains(need.name)) done.missing.push_back(need);
		if (!done.missing.empty())
			return r.with_assert_check_value(std::move(done));
		std::map<stream_at, std::string> at;
		for (const auto& [name, value] : inputs)
			at[{ name, static_cast<size_t>(i.time_point) }] = value;
		// the types before the update of the step, which can end a stream
		auto types = stream_types<node>(i.outputs, i.ctx);
		TAU_TRY(auto outputs, step(i, std::move(at), false));
		for (auto& [out, text] : outputs)
			done.outputs[out] = { std::move(text), types[out.name] };
		done.update = i.last_update;
		return r.with_assert_check_value(std::move(done));
	}));
}

template <NodeType node>
result<typename api<node>::step_outcome> api<node>::query(
	interpreter<node>& i, const std::map<std::string, std::string>& inputs)
{
	return with_budget<node>([&] {
		result<step_outcome> r;
		definitions_scope<node> session;
		// before the copy, so that the queries of one step share it
		if (!r.merge_take(i.calculate_initial_spec()).value_or(false))
			return r.with_assert_check_error(code::internal_error,
				messages::failed_to_calculate_initial_spec);
		TAU_TRY(auto asked, i.detached());
		TAU_TRY(auto done, take_step(asked, inputs));
		return r.with_assert_check_value(std::move(done));
	});
}

template <NodeType node>
result<interpreter<node>> api<node>::clone(const interpreter<node>& i,
	const interpreter_options& options)
{
	return with_budget<node>([&] {
		return i.detached(options.input_remaps, options.output_remaps); });
}

template <NodeType node>
result<checkpoint<node>> api<node>::checkpoint_of(const interpreter<node>& i) {
	return with_budget<node>([&] {
		result<checkpoint<node>> r;
		return r.with_value(checkpoint<node>(i));
	});
}

template <NodeType node>
result<void> api<node>::restore(interpreter<node>& i,
	const checkpoint<node>& at)
{
	result<void> r;
	TAU_TRY(auto there, with_budget<node>([&] {
		return i.back_at(at.state()); }));
	i = std::move(there);
	return r.with_value();
}

template <NodeType node>
result<bool> api<node>::run(interpreter<node>& i, bool quit_on_idle,
	const std::function<void(report&&)>& step_report)
{
	// each step is a command under the limits, not the whole run
	return with_budget<node>([&] {
		result<bool> r;
		auto ran = r.merge_take(i.run_loop(0, quit_on_idle, {},
			step_report));
		if (!ran || !*ran)
			r.error(code::runtime_error, "Execution stopped on a failed step");
		else r = true;
		DBG(assert(r.is_well_formed());)
		return r;
	}, false);
}

template <NodeType node>
bool api<node>::has_free_revision(const interpreter<node>& i,
	const std::string& psi, result<bool>& r)
{
	// As written: get_formula folds `x = x` to T before plan_update looks.
	auto written = parse_as_written(psi, false);
	if (!written.has_value() || !written.value()) return false;
	// the bodies the revision is applied with (revision_with_definitions),
	// not those registered since the interpreter was built
	std::vector<std::pair<tref, tref>> defs;
	for (const auto& [head, body] : i.registered_definitions)
		defs.emplace_back(head->get(), body->get());
	const auto names = spec_free_variable_names<node>(written.value(), defs);
	if (names.empty()) return false;
	// as plan_update rejects it: no candidate accepts the revision
	r.warning(spec_free_variables_message(names)
		+ " The update is not applied.");
	return true;
}

// The revision @p formula of @p i with the definitions registered when @p i
// was built (interpreter::registered_definitions) applied, each typed with
// its calls (join_registered_definitions). A call that none of them applies
// to has none: the revision is refused before it is decided, as sat refuses
// such a formula (refuse_unresolved_calls).
template <NodeType node>
result<tref> revision_with_definitions(const interpreter<node>& i,
	tref formula)
{
	result<tref> r;
	const tref joined = join_registered_definitions<node>(formula,
		i.registered_definitions);
	tref applied = formula;
	rewriter::rules rules;
	if (joined != formula) {
		TAU_TRY(tref typed, api<node>::simplify(joined));
		TAU_TRY(applied, api<node>::apply_defs(subtree_set<node>{}, typed));
		// the definitions joined, typed with their calls
		if (tree<node>::get(applied).find_top(is<node, tree<node>::ref>)) {
			TAU_TRY(auto with_defs, get_nso_rr<node>(typed));
			rules = with_defs.rec_relations;
		}
	}
	TAU_TRY(applied, refuse_unresolved_calls<node>(applied, rules));
	return r.with_value(applied);
}

template <NodeType node>
template <typename T>
result<T> api<node>::ask_of_revision(interpreter<node>& i,
	const std::string& given, const T& refused, const auto& ask,
	subtree_map<node, size_t>* types)
{
	return with_budget<node>([&] {
		result<T> r;
		const std::string psi = without_end(given);
		definitions_scope<node> session;
		run_session_scope<node> of_run(i.ctx);
		missing_in_update_scope update_text(
			i.missing_in_update_at(i.time_point));
		// a parse error first, as the contract says, or a time t outside
		// every temporal operator, as update() refuses it; then the free
		// variables of the revision as written. The revision is read as
		// update() reads it: not from step 0.
		TAU_TRY(tref formula, read_revision<node>(i, psi, types));
		result<bool> variables;
		const bool open = has_free_revision(i, psi, variables);
		r.append(std::move(variables).report());
		if (open) {
			i.last_update = update_result::refused(i.spec_revision(),
				update_refusal::free_variable);
			return r.with_assert_check_value(refused);
		}
		i.last_update = update_result::refused(i.spec_revision(),
			update_refusal::failed);
		TAU_TRY(formula, revision_with_definitions<node>(i, formula));
		auto answer = r.merge_take(ask(formula));
		if (!answer) return r;
		complete_refusal<node>(i, formula);
		return r.with_assert_check_value(std::move(*answer));
	});
}

template <NodeType node>
result<bool> api<node>::can_extend(interpreter<node>& i,
	const std::string& given)
{
	return ask_of_revision<bool>(i, given, false,
		[&](tref formula) { return i.can_extend(formula); });
}

template <NodeType node>
result<typename api<node>::update_preview> api<node>::preview(
	interpreter<node>& i, const std::string& given)
{
	auto told = ask_of_revision<update_preview>(i, given, {},
		[&](tref formula) {
			result<update_preview> r;
			TAU_TRY(auto found, i.preview(formula));
			update_preview told;
			print_read_back_types_scope read_back;
			auto text = [](tref fm) { return hidden_free_text<node>(fm); };
			for (const auto& l : found.lost)
				told.lost.push_back({ text(l.given.written->get()),
					static_cast<size_t>(l.given.step), l.held,
					l.where ? text(l.where->get()) : std::string() });
			return r.with_value(std::move(told));
		});
	// the reason of a refusal is complete only now
	if (told.has_value()) told.value().update = i.last_update;
	return told;
}

// The values @p played gives, a conjunction of equations of a stream at a fixed
// step with a value, and the step after the last one it names.
template <NodeType node>
result<std::pair<assignment<node>, int_t>> played_values(tref played) {
	using tau = tree<node>;
	result<std::pair<assignment<node>, int_t>> r;
	std::pair<assignment<node>, int_t> found{ {}, 0 };
	auto wrong = [&](tref c, const std::string& why) {
		return r.with_error(code::invalid_argument, why,
			{{label::value, truncate_for_message(TAU_TO_STR(c))}}); };
	trefs clauses;
	gather_top_conjuncts<node>(played, clauses);
	for (tref c : clauses) {
		if (tau::get(c).equals_T()) continue;
		static const std::string form = "what was played is given as values of "
			"streams at fixed steps, as in i1[0] = 1 && o1[0] = 0";
		if (tau::get(c).equals_F()) return wrong(c, "what was played cannot "
			"be: no values make it true");
		if (!tau::get(c).child_is(tau::bf_eq)) return wrong(c, form);
		tref v = tau::get(c)[0].first(), value = tau::get(c)[0].second();
		auto stream = [](tref x) { return is_child<node, tau::io_var>(
			tau::trim(tau::get(x).child_is(tau::bf_neg)
				? tau::trim2(x) : x)); };
		if (!stream(v)) std::swap(v, value);
		if (!stream(v) || tau::get(value).find_top([](tref n) {
			return tau::get(n).is(tau::variable)
				|| tau::get(n).is(tau::ref); })) return wrong(c, form);
		if (tau::get(v).child_is(tau::bf_neg)) {
			v = tau::trim2(v);
			value = tau::build_bf_neg(tau::trim_right_sibling(value));
		}
		v = tau::trim_right_sibling(v);
		value = tau::trim_right_sibling(value);
		const tref var = tau::trim(v);
		if (!is_io_initial<node>(var) || get_io_time_point<node>(var) < 0)
			return wrong(c, form);
		auto [at, fresh] = found.first.emplace(v, value);
		if (!fresh && !tau::subtree_equals(at->second, value))
			return wrong(c, "what was played gives a stream two values at "
				"one step");
		found.second = std::max(found.second,
			get_io_time_point<node>(var) + 1);
	}
	return r.with_value(std::move(found));
}

template <NodeType node>
result<bool> api<node>::realizable_after(const std::string& spec,
	const std::string& played)
{
	return with_budget<node>([&] {
		result<bool> r;
		const std::string psi = without_end(spec), past = without_end(played);
		definitions_scope<node> session;
		auto& defs = definitions<node>::instance();
		// either text can give a stream its type, so the values are read
		// again once the formula was
		subtree_map<node, size_t> types = *defs.get_global_scope();
		auto typed_only = [&]() {
			std::erase_if(types, [](const auto& x) { return !x.second; }); };
		TAU_TRY(auto i, get_interpreter("always T."));
		auto read_played = [&]() {
			auto given = read_formula_input<node>(past, true, false, false,
				false, false, false, &types);
			typed_only();
			return given;
		};
		TAU_TRY([[maybe_unused]] tref first, read_played());
		{
			// read for its types alone: which values are missing is asked
			// below
			missing_in_update_scope none([](tref, int_t) { return false; });
			auto formula = read_revision<node>(i, psi, &types);
			if (!formula.has_value()) {
				r.append(std::move(formula).report());
				return r;
			}
		}
		typed_only();
		TAU_TRY(tref given, read_played());
		// a stream neither text types has the type an update gives it
		tref typed = infer_ba_types<node>(given, &types,
			defs.get_definition_heads(),
			{ .diagnostics = &r.report() }).first;
		if (!typed) {
			if (!r.has_error()) r.error(code::type_error,
				"what was played could not be typed",
				{{label::value, truncate_for_message(past)}});
			return r;
		}
		TAU_TRY(auto values, played_values<node>(typed));
		// a run that asks nothing, after these steps
		i.begin_after(values.first, values.second);
		auto taken = ask_of_revision<bool>(i, psi, false,
			[&](tref formula) { return i.can_extend(formula); }, &types);
		if (!taken.has_value()) {
			r.append(std::move(taken).report());
			return r;
		}
		if (taken.value()) {
			r.append(std::move(taken).report());
			return r.with_value(true);
		}
		switch (i.last_update.reason.value_or(update_refusal::unrealizable)) {
		case update_refusal::unsat: case update_refusal::restricts_inputs:
		case update_refusal::unrealizable:
			// the warnings speak of an update that was not performed
			return r.with_value(false);
		case update_refusal::free_variable:
			return r.with_error(code::invalid_argument, "the formula has a "
				"free variable", {{label::value,
					truncate_for_message(psi)}});
		case update_refusal::history:
			return r.with_error(code::invalid_argument, "the formula can "
				"depend on a step before its first one whose value was not "
				"given. Give the value after `after`, guard the read, as in "
				"[t > 0] -> ..., where t = 0 is the first step of the "
				"formula, or star it, as in x[t-1*], which makes its "
				"comparison true there",
				{{label::value, truncate_for_message(psi)}});
		default:
			r.append(std::move(taken).report());
			return r.with_error(code::solver_error, "whether the formula has "
				"a program after these steps was not decided",
				{{label::value, truncate_for_message(psi)}});
		}
	});
}

template <NodeType node>
result<bool> api<node>::update(interpreter<node>& i, const std::string& given) {
	typename interpreter<node>::whole_or_nothing applied(i);
	return applied.keep_with(with_budget<node>([&] {
		result<bool> r;
		const std::string psi = without_end(given);
		// read with the types of the run, which keeps those it brings: the
		// session is left as it was
		definitions_scope<node> session;
		run_session_scope<node> of_run(i.ctx);
		missing_in_update_scope update_text(
			i.missing_in_update_at(i.time_point));
		// a parse error first, as the contract says, or a time t outside
		// every temporal operator: a revision is a specification, and no
		// implicit always is read into one; then the free variables of
		// the revision as written. An update continues a run, so the
		// revision does not start at step 0: one that reads back, as
		// o1[t] = i1[t-1], keeps the start the engine gives it.
		TAU_TRY(tref formula, read_revision<node>(i, psi));
		if (has_free_revision(i, psi, r)) {
			i.last_update = update_result::refused(i.spec_revision(),
				update_refusal::free_variable);
			return r.with_assert_check_value(false);
		}
		i.last_update = update_result::refused(i.spec_revision(),
			update_refusal::failed);
		TAU_TRY(formula, revision_with_definitions<node>(i, formula));
		auto verdict = r.merge_take(i.update(formula));
		if (!verdict) return r;
		complete_refusal<node>(i, formula);
		return r.with_assert_check_value(*verdict);
	}));
}

template <NodeType node>
result<std::vector<assignment<node>>> api<node>::admissible_outputs(
	interpreter<node>& i, size_t max_results)
{
	return with_budget<node>([&] {
		result<std::vector<assignment<node>>> r;
		auto outputs = r.merge_take(i.admissible_outputs(max_results));
		if (!outputs) return r;
		return r.with_assert_check_value(std::move(*outputs));
	});
}

template <NodeType node>
std::string api<node>::approval_hash(const interpreter<node>& i) {
	return i.committed_approval_hash;
}

template <NodeType node>
result<void> api<node>::reset_interpreter(interpreter<node>& i) {
	return with_budget<node>([&] { return i.reset(); });
}

template <NodeType node>
result<size_t> api<node>::current_state(const interpreter<node>& i) {
	return with_budget<node>([&] { return i.current_state(); });
}

template <NodeType node>
result<std::string> api<node>::accumulator_state(const interpreter<node>& i,
	const std::string& name)
{
	return with_budget<node>([&] { return i.accumulator_state(name); });
}

template <NodeType node>
result<std::vector<std::vector<size_t>>> api<node>::boundary_traces(
	const interpreter<node>& i, int n, int max_length)
{
	return with_budget<node>([&] {
		result<std::vector<std::vector<size_t>>> r;
		// the search polls the limits of this command: without one it
		// would run to the end of an exponential enumeration
		return r.with_assert_check_value(i.boundary_traces(n, max_length));
	});
}

template <NodeType node>
result<std::string> api<node>::apply_preferences(const std::string& spec,
	const preference_order& po)
{
	return with_budget<node>([&] {
		result<std::string> r;
		TAU_TRY(tref parsed, get_spec(spec));
		// the preferences strengthen a formula: the main formula of the
		// specification, its definitions applied
		TAU_TRY(auto nso_rr, get_nso_rr(parsed));
		TAU_TRY_OR(tref fm, nso_rr_apply<node>(nso_rr),
			code::internal_error, "Failed to apply definitions");
		// each preference is kept by a realizability verdict, which a
		// call no definition applies to leaves without a meaning
		TAU_TRY(fm, refuse_unresolved_calls<node>(fm,
			nso_rr.rec_relations));
		TAU_TRY(tref strengthened,
			::idni::tau_lang::apply_preferences<node>(fm, po));
		return r.with_assert_check_value(to_str(strengthened));
	});
}

template <NodeType node>
result<std::string> api<node>::simplify(const std::string& expr,
	bool use_defaults)
{
	return with_budget<node>([&] {
		return get_formula_or_term(expr).and_then(
			[use_defaults](tref e) { return simplify(e, use_defaults); }
		).transform([](tref v) { return to_str(v); });
	});
}

} // namespace idni::tau_lang
