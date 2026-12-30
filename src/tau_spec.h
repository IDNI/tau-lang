// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file tau_spec.h
 * @brief Incremental Tau specification parser.
 *
 * `tau_spec<node>` accumulates Tau source parts (e.g., from a streaming REPL)
 * and produces a complete `rr<node>` (recurrence relation) when parsing
 * is complete.
 */

#ifndef __IDNI__TAU__TAU_SPEC_H__
#define __IDNI__TAU__TAU_SPEC_H__

#include "declared_names.h"
#include "tau_tree.h"

namespace idni::tau_lang {

/**
 * @brief Incremental parser for a Tau specification.
 *
 * Accepts source text in one or more parts and constructs an `rr<node>` once
 * all parts have been parsed successfully. Tracks parse errors internally.
 * @tparam node Tree node type.
 */
template <NodeType node>
struct tau_spec {
	using tau = tree<node>;

	/** @brief Construct an empty specification (no parts yet). */
	tau_spec();
	/**
	 * @brief Parse @p tau_spec_part and append it to the current specification.
	 *
	 * Each line is one part. A part that ends early (unexpected end of
	 * file) is kept pending and joined with the next one; a part that fails
	 * on its own is retried joined to the previous part, as a continuation.
	 * @param tau_spec_part Source string for the next part(s).
	 * @return `true` when every line parsed or awaits more input; `false` on
	 * the first syntax error, which is recorded in errors(), or when an
	 * earlier error is still recorded.
	 */
	bool parse(const std::string& tau_spec_part);
	/** @brief Return `true` while the last part ended early and more input is expected. */
	bool is_eof() const;
	/** @brief Return all parse errors collected so far. */
	const std::vector<std::string>& errors() const;
	/**
	 * @brief Where the parser gave up in the text given to parse(), for the
	 * hint to a syntax error (classify_parse_error): the offset in all the
	 * lines read so far, each with the newline after it, of the first
	 * syntax error; npos when there was none.
	 */
	size_t failed_at() const;
	/**
	 * @brief Build the spec tree from every part parsed and every formula
	 * added so far.
	 *
	 * Types are inferred against the global definitions, whose io context
	 * and global scope this updates; a spec it refuses leaves them as they
	 * were. By default construction hooks run and quantifier ids are
	 * canonized (keep_as_written()).
	 * @return The spec tree; an error when input is still pending (recorded
	 * in errors() until a later parse() continues it), when a parse error is
	 * recorded, when there is no main formula or several, or when
	 * transformation or type inference fails.
	 */
	result<tref> get();
	/**
	 * @brief Append a pre-built tree @p expr to the specification.
	 * The specification keeps its main formula and definitions alive.
	 *
	 * A `spec` contributes its main formula and definitions (its type
	 * definitions included), a `wff` or `bf` becomes the main formula, an
	 * io def or `rec_relation` a definition, and a `type_def` replaces any
	 * earlier type of the same name. Formulas added together are conjoined.
	 *
	 * get() flattens the ADTs of the main formula and the definitions
	 * given here, after the parsed parts, with every type the spec
	 * declares (by add() or in the parsed text), when they were read
	 * without flattening: when an added spec held type definitions, or
	 * when one of them holds an annotation naming a declared type.
	 * Otherwise they are joined as given, as a flattened tree is; so is
	 * one whose only sign of ADTs is a member access. When an added spec
	 * or the parsed text declares types, the added parts are flattened
	 * with them as their own, as the spec written in one piece is, so a
	 * member access on a variable of no declared type is refused. The
	 * formals of an added definition that is flattened here are recorded
	 * before the parsed parts are flattened, so a parsed call expands a
	 * tuple argument by them. Three cases still differ from the spec in one
	 * piece: an added definition that was already flattened records no
	 * formals, so a parsed call of its head reads any record an earlier
	 * build left for that head and may bind its fields in another order;
	 * when the parsed
	 * text and an added part both define one head, a parsed call reads the
	 * formals of the text's definition though the added one is kept; and
	 * a stream declared with a tuple type only in an added part is not
	 * known as one to the parsed parts unless an earlier build registered
	 * it.
	 * @param expr Tree to add; may be null.
	 * @return `false` when @p expr is null, of another node kind, or cannot
	 * join an earlier main formula; `true` otherwise.
	 */
	bool add(tref expr);
	/// Add the definition @p d of the session that the text calls. It keeps the type a
	/// call gives it, and a definition that the text states does not, though it may be the
	/// same word for word.
	bool add_called(tref d) {
		const tref head = tree<node>::get(d).first();
		called_.emplace(get_rr_sig<node>(head), 0);
		called_heads_.push_back(tree<node>::geth(head));
		return add(d);
	}
	/// Add the command's session relations before its own definitions.
	/// They take part in typing but remain open to lookup in a quotation.
	void add_session_relations(const htrefs& relations) {
		for (const auto& d : relations) add_called(d->get());
		session_relations_ = relations.size();
	}
	/**
	 * @brief Finalize and return the complete recurrence-relation structure.
	 * @return the `rr<node>` with its report; a failed report when parsing
	 * or resolution fails.
	 */
	result<rr<node>> get_nso_rr();
	/**
	 * @brief Build the specification as written: types inferred, no
	 * construction hook run. The procedures that decide it fold it
	 * themselves.
	 */
	void keep_as_written() { unfolded_ = true; }
	/// Check the parsed main before a rewrite can change its time indices.
	/// @p start: its statements start at step 0, as in a decision or a run.
	void check_spec_time(result<bool> (*check)(tref), bool start = true) {
		check_time_ = check;
		start_at_zero_ = start;
	}
	/// The parsed text is decided or run, or asked to be valid: a constant
	/// applied as an operator is refused otherwise (tree::facts_place).
	void take_operator_facts(typename tree<node>::facts_place facts) {
		operator_facts_ = facts;
	}
	/// @brief Give no warning about bare conjuncts read at step 0 only
	/// (warn_implicit_always_of_input), as for a constant of type tau.
	void no_implicit_always_warning() { warn_implicit_always_ = false; }
	/// @brief The main formula supplied by add(), or `nullptr`.
	tref main() const { return main_ ? main_->get() : nullptr; }
	/// @brief The definitions added so far (add), in order.
	trefs added_definitions() const {
		trefs out;
		out.reserve(defs_.size());
		for (const auto& d : defs_) out.push_back(d->get());
		return out;
	}
	/// @brief The parsed specification as written (before type inference
	/// and the forward-reference shift), built by the last get(); `nullptr`
	/// before, when that get() failed before the transform, and when a
	/// part was given by add() (it has no tree as written). Read by the
	/// early-time analysis.
	tref as_written() const { return as_written_ ? as_written_->get() : nullptr; }
	/// Keep the types of this specification for the values of a run.
	void input_declarations(htrefs& types, tau_dynamic_context& names) const;

private:
	/// @brief get() without the restore of the session on an error.
	result<tref> build();
	/// The types a spec declares, by add() (@ref type_defs_) and in the
	/// parsed parts, one per name, in the order they were given: a later
	/// declaration replaces an earlier one in place, whichever was parsed
	/// and whichever added (@ref type_def_at_).
	struct declared_types {
		htrefs defs{};
		bool parsed = false; ///< a parsed part declares a type
	};
	/// @brief The types declared by add() and by the parsed parts.
	declared_types declared_type_defs() const;
	/// @brief Whether the main formula or the definitions given by add()
	/// were read without ADT flattening: a spec given by add() held type
	/// definitions, or a part holds an annotation naming a type of
	/// @p declared.
	bool added_unflattened(const htrefs& declared) const;
	/// @brief Record in the io context the members of the tuple formals of
	/// the definitions given by add(), read with the types @p declared, so
	/// that the parsed parts, flattened next, call them with those.
	void record_added_formals(const htrefs& declared) const;
	/// @brief Flatten the main formula @p main and the definitions @p defs
	/// given by add() with the types @p declared, in place: as the spec's
	/// own declarations when @p own, else as declared apart.
	result<bool> flatten_added(tref& main, trefs& defs,
		const htrefs& declared, bool own) const;
	/// @brief The same heads for marking the text and typing its calls.
	const htrefs* definition_heads() const;
	/// @brief Build tree-get options from current parser state.
	typename tau::get_options get_options() const;
	/// @brief Record @p error_msg as the pending end-of-input message and
	/// return `true` when it reports an unexpected end of file.
	bool eof_check(const std::string& error_msg);
	/// @brief Parse @p input into `parsed_[part]`; returns whether it parsed
	/// and, when not, the parser's error message.
	std::pair<bool, std::string> parse_(
		const std::string& input,
		size_t part);
	/// @brief Parse part @p part, joined to a pending one; `false` on a
	/// recorded error.
	bool parse_part(size_t part);
	/// @brief Retry @p part joined to the previous part, as its continuation;
	/// `true` when that parses or ends early.
	bool parse_with_prev_part(size_t part);
	/// @brief Combine all parsed parts into one `spec` parse tree; an error
	/// (also recorded in errors()) for several main formulas or none. When
	/// the main was given by add() and a parsed `overflow` or `rounding`
	/// directive follows it, the mode in force where it was given is restated
	/// last among the definitions (@ref added_main_modes_restated_).
	result<tref> build_parse_tree();

	std::string current_part_{};
	std::string prev_part_{};
	std::vector<std::string> parts_{};
	std::deque<tref> parsed_{};
	// the products in parsed_ that are written like applications
	std::unordered_set<tref> like_applications_{};
	std::optional<std::string> eof_msg_{};
	// GR-R4: set when get() recorded eof_msg_ in errors_; a later
	// continuation parse() removes that entry again (non-sticky).
	bool eof_error_reported_ = false;
	size_t failed_at_ = std::string::npos; // failed_at()
	// where the last parse_() that failed gave up in its input
	size_t last_stop_ = 0;
	std::vector<std::string> errors_{};
	htrefs defs_{};
	// A value can call heads from the texts around it before expansion.
	htrefs enclosing_heads_{};
	size_t session_relations_ = 0;
	std::map<rr_sig, size_t> called_{}; // the calls that add_called() answers
	htrefs called_heads_{}; // the heads it added
	htref main_{};
	// the number of parts parsed when main_ was given by add(): the
	// `overflow` and `rounding` modes in force there are those it is typed in
	size_t main_at_ = 0;
	// set by build_parse_tree(): so many last definitions of its tree restate
	// the modes of a main given by add(), which build() moves right before
	// that main, after the definitions given by add()
	size_t added_main_modes_restated_ = 0;
	htref as_written_{};
	// a spec given by add() held type definitions of its own: it was read
	// without ADT flattening, and get() flattens what was added
	// (added_unflattened)
	bool added_spec_type_def_ = false;
	bool unfolded_ = false; // no construction hook runs (keep_as_written)
	bool warn_implicit_always_ = true;
	result<bool> (*check_time_)(tref) = nullptr;
	bool start_at_zero_ = true;
	typename tree<node>::facts_place operator_facts_
		= tree<node>::facts_place::refused;
	// span a spec's parts, since a type declared in one part must stay
	// live for the parts parsed after it; mutable so the const
	// get_options() can hand out their addresses
	mutable htrefs type_defs_{};
	// Once add() gives a type, record how many parts preceded each type.
	// A later declaration of the same name wins (declared_type_defs).
	std::vector<size_t> type_def_at_{};
	mutable tau_dynamic_context names_{};
	// what the texts given so far declare and define (declared_names.h)
	names_before names_before_{};

	// The streaming operator reads parts_/parsed_.
	template <NodeType n>
	friend std::ostream& operator<<(std::ostream&, const tau_spec<n>&);
};

/**
 * @brief Pretty-print the specification @p spec to @p os.
 * @tparam node Tree node type.
 */
template <NodeType node>
std::ostream& operator<<(std::ostream& os, const tau_spec<node>& spec);

} // namespace idni::tau_lang

#include "tau_spec.tmpl.h"

#endif // __IDNI__TAU__TAU_SPEC_H__
