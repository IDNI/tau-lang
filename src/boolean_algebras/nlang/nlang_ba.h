// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__NLANG__NLANG_BA_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__NLANG__NLANG_BA_H__

#include <algorithm>
#include <compare>
#include <string>
#include <optional>
#include <functional>
#include <limits>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "utility/hashing.h"
#include "tau_string_hash.h"
#include "tau_tree.h"
#include "global_limits.h"
#include "tau_diagnostics.h"
#include "ba_constants.h"
#include "splitter_types.h"
#include "boolean_algebras/nlang/nlang_llm.h"
#include "boolean_algebras/nlang/parser/nlang_parser.generated.h"

namespace idni::tau_lang {

/** @brief Type tree of the nlang type. */
template <NodeType node> tref nlang_type();
/** @brief Type id of the nlang type. */
template <NodeType node> size_t nlang_type_id();


// Type definitions for nlang_ba


// -----------------------------------------------------------------------------
// nlang_ba — Natural Language Boolean Algebra (Lindenbaum-Tarski algebra)
//
// Elements are natural language propositions/statements represented as
// structural formula trees. The logical engine catches contradictions and
// tautologies structurally — A & ~A = bottom, A | ~A = top, ~~A = A —
// without any LLM calls. A language model (an OpenAI-compatible or an
// Anthropic endpoint) is only invoked on atomic propositions (leaf nodes of the formula tree).
//
// This minimises LLM mistakes: compound formulas built by the engine are
// simplified algebraically; only irreducible atoms need semantic judgement.
//
// Top = any tautology (canonical: "everything"), Bottom = any contradiction
// (canonical: "nothing"). The algebra is atomless: between any two distinct
// propositions p < q there always exists r with p < r < q.
// -----------------------------------------------------------------------------

// Configuration: the `nlang-*` options of nlang_options.h, each loaded from
// `TAU_NLANG_<NAME>`. nlang_llm.h holds the resolution rules.
//   nlang-provider   — `openai` (chat completions) or `anthropic` (Messages
//                       API). Empty: `anthropic` when the endpoint contains
//                       `anthropic`, or when no endpoint is given and
//                       ANTHROPIC_API_KEY is the only key, else `openai`.
//   nlang-api-key    — required; for the provider's own endpoint only, falls
//                       back to its OPENAI_API_KEY / ANTHROPIC_API_KEY.
//                       Without a key no query leaves the process, and a
//                       question the structure leaves open is an error
//                       that names the missing key.
//   nlang-endpoint   — API base URL, https or http to this machine
//                       (default: https://api.openai.com/v1 or
//                       https://api.anthropic.com/v1)
//   nlang-model      — openai: when empty no model is sent and the endpoint
//                       picks its own. anthropic: claude-opus-5-5.
//   nlang-effort     — anthropic; `low` for the default model, none for a
//                       model the user names.
//   nlang-max-tokens — anthropic; default 16000.
//   nlang-fallback   — anthropic server-side fallback; on by default.
//   nlang-http-timeout — seconds per request (default 0 = no cap).

/**
 * @brief Wall-clock cap, in seconds, on each LLM HTTP request the nlang
 * oracle makes (curl's CURLOPT_TIMEOUT). Bound to the option
 * `nlang-http-timeout`; the default 0 = no cap.
 */
inline size_t nlang_http_timeout_sec = 0;

/// The most answers each oracle cache keeps; a full cache is emptied
/// before the next answer goes in. Bound to `nlang-cache-max`; 0 = no cap.
inline size_t nlang_cache_max_entries = 65536;

// --- LLM API helpers (implemented in nlang_ba.cpp, linked via libTAU) ---
// The oracles answer from a process-wide cache first. A question the oracle
// does not answer (no API key, a failed request, a status that is not 2xx,
// a reply without an answer) is an error that says why, never a default, and is
// not cached. Without a key the error is also a configuration error: its
// code is `code::not_found` and it names `nlang-api-key`
// (missing_configuration). Each statement goes into the prompt as a JSON
// string, so its text cannot close the quotes around it.

/**
 * @brief Send one chat-completion request to the configured endpoint.
 *
 * Blocking; bounded by nlang_http_timeout_sec and by the time limit of the
 * running command, the smaller of the two; a request the command's limit
 * stops throws limit_reached (time) instead of returning an error.
 * @param prompt The user message.
 * @return The reply's content; an error that says why when no API
 * key is set (a configuration error that names `nlang-api-key`), the
 * request reaches nlang-http-timeout or the reply is cut at
 * nlang-max-tokens (an error that names the limit reached), the request
 * fails, the status is not 2xx or the reply holds no text.
 */
result<std::string> llm_query(const std::string& prompt);

/// The timeout of one oracle request, as CURLOPT_TIMEOUT_MS takes it.
struct llm_request_timeout {
	long long ms = 0;        ///< 0: no timeout
	bool by_command = false; ///< the time left to the command sets it
};
/**
 * @brief The timeout of a request: @p http_timeout_sec seconds
 * (nlang-http-timeout, 0 = no cap) or the time left to the command,
 * @p command_left_ms (none when the command has no time limit), whichever
 * ends first.
 *
 * The result fits @p ms_max (at least 1), the largest timeout the transport
 * takes. A number of seconds whose milliseconds exceed it is no cap of its
 * own, so the command's limit still applies; the time left is clamped to
 * [1, ms_max], as 0 would mean no timeout.
 */
llm_request_timeout llm_timeout(size_t http_timeout_sec,
	std::optional<long long> command_left_ms,
	long long ms_max = std::numeric_limits<long>::max());
/// @brief Ask the oracle whether @p description is a contradiction.
/// @return true for "nothing", false for "everything", else the oracle's
/// yes or no; the oracle's error when it gives neither.
result<bool> llm_is_empty(const std::string& description);
/// @brief Ask the oracle whether @p description is a tautology.
/// @return true for "everything", false for "nothing", else the oracle's
/// yes or no; the oracle's error when it gives neither.
result<bool> llm_is_universal(const std::string& description);
/// @brief Ask the oracle whether @p a and @p b are logically equivalent.
/// @return true for equal strings; false when exactly one is "nothing" or
/// "everything"; else the oracle's yes or no (cached for the unordered
/// pair); the oracle's error when it gives neither.
result<bool> llm_equivalent(const std::string& a, const std::string& b);
/**
 * @brief Ask the oracle for a statement strictly stronger than @p description.
 * @return "nothing" for "nothing", "it is raining" for "everything", else
 * the oracle's reply trimmed of blanks and dots; the oracle's error when
 * there is no reply or it is empty.
 */
result<std::string> llm_stronger_statement(const std::string& description);
/**
 * @brief The answer of a reply to a yes/no question, which asks for only
 * YES or NO; nullopt when the reply is none.
 *
 * Trimmed of blanks, the reply must be the word yes or no, in any case,
 * and nothing else but emphasis or quote marks around it (any of
 * `* _ " ' backquote`) and one `.` or `!` after it: "YES", "No.", "yes!",
 * "**No**", "\"yes\"", "**Yes.**". Any other reply is none: one that only
 * begins with the word ("Yes, but only if ...", "No further detail is
 * given, but ..."), that holds it among other words ("I cannot answer with
 * only YES or NO", "Answer: YES") or that asks back ("Yes?"). Words
 * around the answer could hedge or reverse it, and an answer read wrong
 * would be cached; a reply that is none is the error that the oracle did
 * not answer the question instead.
 */
std::optional<bool> llm_parse_yes_no(const std::string& reply);
/// @brief How many requests the oracle has sent to an endpoint so far.
size_t llm_request_count();
/// @brief @p s as a JSON string literal, quotes included.
std::string llm_json_string(const std::string& s);
/// @brief Number of oracle answers the process-wide cache holds.
size_t llm_cache_size();
// llm_decompose declared after nlang_ba struct (return type needs nlang_ba::fptr)

// -----------------------------------------------------------------------------
// nlang_ba struct
// -----------------------------------------------------------------------------

/**
 * @brief An element of the natural-language Boolean algebra: a shared,
 * immutable formula tree over natural-language atoms.
 */
struct nlang_ba {
	/// Structural formula tree; children are shared, never mutated.
	struct formula {
		/// Shared handle to a formula node.
		using fptr = std::shared_ptr<formula>;
		/// Node kind.
		enum class kind : uint8_t { bot, top, atom, and_, or_, not_ };

		/// Node kind.
		kind k = kind::bot;
		/// The proposition of an atom.
		std::string atom_str;  // only for kind::atom
		/// The operands of a conjunction or disjunction.
		fptr lhs, rhs;         // for kind::and_, kind::or_
		/// The operand of a negation.
		fptr inner;            // for kind::not_

		/// New bottom node.
		static fptr mk_bot() {
			auto p = std::make_shared<formula>(); p->k = kind::bot; return p;
		}
		/// New top node.
		static fptr mk_top() {
			auto p = std::make_shared<formula>(); p->k = kind::top; return p;
		}
		/// New atom with proposition @p s; "nothing" and "everything" are
		/// bottom and top, which print the same.
		static fptr mk_atom(std::string s) {
			if (s == "nothing") return mk_bot();
			if (s == "everything") return mk_top();
			auto p = std::make_shared<formula>();
			p->k = kind::atom; p->atom_str = std::move(s); return p;
		}
		/// New conjunction of @p l and @p r, unsimplified.
		static fptr mk_and(fptr l, fptr r) {
			auto p = std::make_shared<formula>();
			p->k = kind::and_; p->lhs = std::move(l); p->rhs = std::move(r); return p;
		}
		/// New disjunction of @p l and @p r, unsimplified.
		static fptr mk_or(fptr l, fptr r) {
			auto p = std::make_shared<formula>();
			p->k = kind::or_; p->lhs = std::move(l); p->rhs = std::move(r); return p;
		}
		/// New negation of @p i, unsimplified.
		static fptr mk_not(fptr i) {
			auto p = std::make_shared<formula>();
			p->k = kind::not_; p->inner = std::move(i); return p;
		}

		/// The atom text as the grammar reads it back: a backslash, a
		/// `(` and a `)` each get a backslash before them, because the
		/// bare characters are the structure of the printed form.
		static std::string escape_atom(const std::string& s) {
			std::string out;
			out.reserve(s.size());
			for (char c : s) {
				if (c == '\\' || c == '(' || c == ')') out += '\\';
				out += c;
			}
			return out;
		}
		/// Whether @p s holds a backslash with a backslash or a
		/// parenthesis after it: the spellings that the grammar reads as
		/// an escape. Other text is not read as an escape (a lone
		/// backslash fails the grammar), so it reads back as it is.
		static bool has_escape_spelling(const std::string& s) {
			for (size_t i = 0; i + 1 < s.size(); ++i)
				if (s[i] == '\\' && (s[i + 1] == '\\'
					|| s[i + 1] == '(' || s[i + 1] == ')'))
						return true;
			return false;
		}

		/// Canonical text: "nothing", "everything", the atom, or
		/// `not (..)`, `(..) and (..)`, `(..) or (..)`; parse_nlang reads it back.
		/// An atom inside a compound is escaped (escape_atom), or the
		/// parentheses of its text would be taken as structure. A formula
		/// that is one atom prints it as it is, as the text of a constant
		/// always did, unless that text holds an escape spelling: the
		/// grammar does not match a bare atom with a parenthesis, and
		/// the whole text is then read as the atom.
		/// @param escape false prints every atom as it is: the text for
		/// the oracle, which is not read back.
		/// Iterative with one output buffer: a formula nested a hundred
		/// thousand deep would overflow the stack if each level recursed,
		/// and would copy the text once per level.
		/// The text counts shared parts once per use, so a formula that
		/// shares its operands (a chain of `^`) prints exponentially long:
		/// the limits of the command stop it (global_limits.h).
		std::string to_string(bool escape = true) const {
			return text(true, escape);
		}

		/// @ref to_string; @p poll tells whether it checks the limits of the
		/// command as it writes (not where an exception must not leave).
		/// nlang_hash computes the length of this text (escapes included)
		/// without writing it: a change here must be made there too.
		std::string text(bool poll, bool escape = true) const {
			// A work item is a node to print, or (node null) a piece of text.
			std::vector<std::pair<const formula*, const char*>> todo;
			std::string out;
			todo.emplace_back(this, nullptr);
			while (!todo.empty()) {
				if (poll) poll_limits();
				auto [f, piece] = todo.back();
				todo.pop_back();
				if (!f) { out += piece; continue; }
				// pushed in reverse: the first piece is printed first
				switch (f->k) {
				case kind::bot:  out += "nothing"; break;
				case kind::top:  out += "everything"; break;
				case kind::atom:
					if (!escape || (f == this
						&& !has_escape_spelling(f->atom_str)))
							out += f->atom_str;
					else out += escape_atom(f->atom_str);
					break;
				case kind::not_:
					out += "not (";
					todo.emplace_back(nullptr, ")");
					todo.emplace_back(f->inner.get(), nullptr);
					break;
				case kind::and_:
				case kind::or_:
					out += "(";
					todo.emplace_back(nullptr, ")");
					todo.emplace_back(f->rhs.get(), nullptr);
					todo.emplace_back(nullptr, f->k == kind::and_
						? ") and (" : ") or (");
					todo.emplace_back(f->lhs.get(), nullptr);
					break;
				}
			}
			return out;
		}

		/// Structural order of two trees: kind, then atom text, then the
		/// operands, left before right; equal exactly when struct_eq is.
		/// The trees share operands (a chain of `^` holds its left operand
		/// twice per step), so a pair of nodes is compared once, and a node
		/// against itself not at all: the work is linear in the nodes held,
		/// not in the unfolded size. Iterative, with an explicit stack.
		std::strong_ordering struct_cmp(const formula& o) const {
			using pair = std::pair<const formula*, const formula*>;
			struct pair_hash {
				size_t operator()(const pair& p) const noexcept {
					return std::hash<const formula*>{}(p.first) * 31
						+ std::hash<const formula*>{}(p.second);
				}
			};
			std::vector<pair> todo;
			// The compound pairs met: when one comes up again, the whole of
			// its first visit has compared equal (it was on top of the
			// stack, and a difference ends the walk), so it is skipped.
			std::unordered_set<pair, pair_hash> seen;
			todo.emplace_back(this, &o);
			while (!todo.empty()) {
				auto [a, b] = todo.back();
				todo.pop_back();
				if (a == b) continue;
				if (auto c = a->k <=> b->k; c != 0) return c;
				switch (a->k) {
				case kind::bot:
				case kind::top:  break;
				case kind::atom:
					if (auto c = a->atom_str <=> b->atom_str; c != 0)
						return c;
					break;
				case kind::not_:
					if (seen.insert({ a, b }).second)
						todo.emplace_back(a->inner.get(), b->inner.get());
					break;
				case kind::and_:
				case kind::or_:
					if (seen.insert({ a, b }).second) {
						// the right pair first: the left is compared first
						todo.emplace_back(a->rhs.get(), b->rhs.get());
						todo.emplace_back(a->lhs.get(), b->lhs.get());
					}
					break;
				}
			}
			return std::strong_ordering::equal;
		}

		/// Structural (syntactic) equality of two trees. Iterative, as
		/// struct_cmp.
		bool struct_eq(const formula& o) const {
			return std::is_eq(struct_cmp(o));
		}

		/// true iff one formula is syntactically the negation of the other.
		bool is_complement_of(const formula& o) const {
			if (k == kind::not_ && inner->struct_eq(o)) return true;
			if (o.k == kind::not_ && o.inner->struct_eq(*this)) return true;
			return false;
		}

		formula() = default;
		formula(const formula&) = default;
		formula& operator=(const formula&) = default;
		/// Frees the nodes only this one holds without a call per level:
		/// the default destructor of a chain of shared_ptr recurses once
		/// per nesting level and overflows the stack on a deep formula.
		/// Each child this node alone holds is moved onto a stack before
		/// its handle is released, so the node it points to has no
		/// children left when it is destroyed; a child another handle
		/// still holds is only released.
		~formula() {
			std::vector<fptr> todo;
			auto take = [&todo](fptr& child) {
				if (child && child.use_count() == 1)
					todo.push_back(std::move(child));
				else child.reset();
			};
			take(lhs); take(rhs); take(inner);
			while (!todo.empty()) {
				fptr n = std::move(todo.back());
				todo.pop_back();
				take(n->lhs); take(n->rhs); take(n->inner);
			}
		}
	};
	/// Shared handle to a formula node.
	using fptr = formula::fptr;

	/// The formula; never null.
	fptr fm;

	/// Bottom.
	nlang_ba() : fm(formula::mk_bot()) {}
	/// Bottom for "nothing", top for "everything", else the atom @p s.
	explicit nlang_ba(std::string s) {
		if (s == "nothing")         fm = formula::mk_bot();
		else if (s == "everything") fm = formula::mk_top();
		else                        fm = formula::mk_atom(std::move(s));
	}

	/// The bottom element.
	static nlang_ba bottom() { return nlang_ba{"nothing"}; }
	/// The top element.
	static nlang_ba top()    { return nlang_ba{"everything"}; }
	/// Same as nlang_ba(std::string); no parsing, no oracle.
	static nlang_ba from_string(const std::string& s) { return nlang_ba{s}; }

	/// Construct from a pre-built formula tree (used by parse_nlang after decompose).
	static nlang_ba from_fm(fptr f) { nlang_ba r; r.fm = std::move(f); return r; }

	// --- BA operations with structural simplifications ---
	// The engine catches A & ~A = bottom, A | ~A = top, ~~A = A without LLM calls.

	/// Join; folds bottom, top, `A | A` and `A | ~A` structurally.
	nlang_ba operator|(const nlang_ba& o) const {
		if (fm->k == formula::kind::bot) return o;
		if (o.fm->k == formula::kind::bot) return *this;
		if (fm->k == formula::kind::top || o.fm->k == formula::kind::top) return top();
		if (fm->struct_eq(*o.fm)) return *this;               // A | A = A
		if (fm->is_complement_of(*o.fm)) return top();         // A | ~A = top
		nlang_ba r; r.fm = formula::mk_or(fm, o.fm); return r;
	}

	/// Meet; folds bottom, top, `A & A` and `A & ~A` structurally.
	nlang_ba operator&(const nlang_ba& o) const {
		if (fm->k == formula::kind::bot || o.fm->k == formula::kind::bot) return bottom();
		if (fm->k == formula::kind::top) return o;
		if (o.fm->k == formula::kind::top) return *this;
		if (fm->struct_eq(*o.fm)) return *this;               // A & A = A
		if (fm->is_complement_of(*o.fm)) return bottom();      // A & ~A = bottom
		nlang_ba r; r.fm = formula::mk_and(fm, o.fm); return r;
	}

	/// Complement; folds bottom, top and `~~A`.
	nlang_ba operator~() const {
		if (fm->k == formula::kind::bot) return top();
		if (fm->k == formula::kind::top) return bottom();
		if (fm->k == formula::kind::not_) { nlang_ba r; r.fm = fm->inner; return r; } // ~~A = A
		nlang_ba r; r.fm = formula::mk_not(fm); return r;
	}

	/// Symmetric difference, as `(a | b) & ~(a & b)`.
	nlang_ba operator^(const nlang_ba& o) const {
		return (*this | o) & ~(*this & o);
	}

	/// Structural equality. It must stay consistent with std::hash (which
	/// hashes to_string()) and with the string-based `<`/`<=>` below, and
	/// must not query the oracle: the constant pool compares constants
	/// pairwise on every insertion. Use semantically_equal for the oracle.
	bool operator==(const nlang_ba& o) const {
		return fm->struct_eq(*o.fm);
	}
	/// Negation of structural equality.
	bool operator!=(const nlang_ba& o) const { return !(*this == o); }

	/// Semantic equivalence. Fold structural constants before comparing
	/// descriptions with llm_equivalent (blocking I/O, bounded by
	/// nlang_http_timeout_sec).
	/// Never for container keys or pooling identity.
	result<bool> semantically_equal(const nlang_ba& o) const;

	/// Whether the formula is literally top (@p b true) or bottom (@p b
	/// false); no oracle.
	bool operator==(bool b) const {
		return b ? (fm->k == formula::kind::top) : (fm->k == formula::kind::bot);
	}
	/// Negation of `*this == b`.
	bool operator!=(bool b) const { return !(*this == b); }

	/// The structural order: a total order that agrees with operator==,
	/// not the algebra's order. The printed form is not injective (an atom
	/// may print like a compound), so it does not order.
	bool operator<(const nlang_ba& o) const { return std::is_lt(*this <=> o); }
	/// Three-way comparison by structure (formula::struct_cmp).
	std::strong_ordering operator<=>(const nlang_ba& o) const {
		return fm->struct_cmp(*o.fm);
	}

	/// The canonical text of the formula (formula::to_string).
	std::string to_string(bool escape = true) const {
		return fm->to_string(escape);
	}
};

/// Print the canonical text of @p n.
inline std::ostream& operator<<(std::ostream& os, const nlang_ba& n) {
	return os << n.to_string();
}

/**
 * @brief Decompose a natural-language statement into a formula tree with
 * the oracle (llm_query), cached per statement.
 * @param s The statement.
 * @return Bottom for "nothing", top for "everything"; the formula the reply
 * spells (llm_parse_decomposition); `mk_atom(s)`, the statement undivided,
 * when the reply spells none, so that no part of a malformed reply changes
 * its meaning; the oracle's error when it does not answer (a reply cut
 * short at a length limit is no answer). An error is not cached.
 */
result<nlang_ba::fptr> llm_decompose(const std::string& s);
/**
 * @brief The formula tree an LLM decomposition reply spells, or null when
 * it spells none.
 *
 * @p response may carry prose around the JSON object, braces included: each
 * top-level balanced object is tried in turn, and the first that spells a
 * formula is the answer. An object spells one only when every node of it is
 * well formed: `{"op":"atom","text":T}` with T not blank,
 * `{"op":"not","inner":N}` or `{"op":"and"|"or","left":L,"right":R}` with
 * N, L and R such nodes. One malformed node anywhere makes the whole object
 * spell nothing.
 */
nlang_ba::fptr llm_parse_decomposition(const std::string& response);
/// Drop every cached oracle answer: an answer of one model is not another's.
void llm_clear_cache();

// --- Structural emptiness/universality checks ---

/**
 * @brief Whether @p f is top (@p one) or bottom (not @p one), by structure.
 *
 * A meet is bottom and a join top when a side is, or when one side is the
 * complement of the other; the other operator needs both sides. An atom,
 * and a meet (join for top) that structure leaves open, answer false.
 * Iterative, with the sides tried left first and short-circuited as
 * `&&` and `||` would: a formula nested a hundred thousand deep must not
 * overflow the stack. Each compound node is decided once per polarity.
 */
inline bool nlang_syntactic_is_constant(const nlang_ba::fptr& f, bool one) {
	using F = nlang_ba::formula;
	using K = F::kind;
	// The answer for each compound node and polarity, found once: operands
	// are shared (a chain of `^` holds its left operand twice per step), and
	// a walk that repeated them would take the unfolded size.
	std::unordered_map<const F*, bool> memo[2];
	// A frame asks whether its node is the constant `one` says; `stage`
	// counts the operands already answered, whose answer is in `answer`.
	struct frame { const F* f; bool one; unsigned char stage; };
	std::vector<frame> todo;
	todo.push_back({ f.get(), one, 0 });
	bool answer = false;
	while (!todo.empty()) {
		frame& fr = todo.back();
		const F* n = fr.f;
		const bool o = fr.one;
		switch (n->k) {
		case K::bot:  answer = !o; todo.pop_back(); continue;
		case K::top:  answer = o; todo.pop_back(); continue;
		case K::atom: answer = false; todo.pop_back(); continue;
		default: break;
		}
		auto& known = memo[o];
		if (fr.stage == 0) {
			if (auto it = known.find(n); it != known.end()) {
				answer = it->second;
				todo.pop_back();
				continue;
			}
		}
		if (n->k == K::not_) {
			// the answer of the operand, for the other constant, is
			// the answer of the negation
			if (fr.stage == 0) {
				fr.stage = 1;
				todo.push_back({ n->inner.get(), !o, 0 });
				continue;
			}
		} else {
			// both sides (`all`), else either side or a complement
			const bool all = (n->k == K::and_) == o;
			if (fr.stage == 0) {
				fr.stage = 1;
				todo.push_back({ n->lhs.get(), o, 0 });
				continue;
			}
			// at stage 1 a left answer other than `all` decides
			if (fr.stage == 1 && answer == all) {
				fr.stage = 2;
				todo.push_back({ n->rhs.get(), o, 0 });
				continue;
			}
			if (fr.stage == 2 && !all && !answer)
				answer = n->lhs->is_complement_of(*n->rhs);
		}
		known.emplace(n, answer);
		todo.pop_back();
	}
	return answer;
}

inline result<bool> nlang_ba::semantically_equal(const nlang_ba& o) const {
	if (fm->struct_eq(*o.fm)) return result<bool>{true};
	// A printed atom can look exactly like a compound formula. Use
	// the trees while we can still distinguish them.
	auto description = [](const fptr& f) -> std::string {
		if (nlang_syntactic_is_constant(f, true)) return "everything";
		if (nlang_syntactic_is_constant(f, false)) return "nothing";
		return f->to_string(false);
	};
	return llm_equivalent(description(fm), description(o.fm));
}

/**
 * @brief Whether @p f is top (@p one) or bottom (not @p one): by structure
 * where it decides, else by the oracle (llm_is_universal / llm_is_empty)
 * on the printed formula.
 * @return The answer; the oracle's error when it gives none.
 */
inline result<bool> nlang_is_constant(const nlang_ba::fptr& f, bool one) {
	using K = nlang_ba::formula::kind;
	if (nlang_syntactic_is_constant(f, one)) return result<bool>{true};
	// a side that is the other constant decides without the oracle
	if (nlang_syntactic_is_constant(f, !one)) return result<bool>{false};
	// A negation is the other constant of its operand. Structure answers
	// a negation as it answers its operand for the other constant, so
	// once it has not decided the negation it decides no operand below:
	// the negations are peeled in a loop, not in a call per level.
	const nlang_ba::formula* n = f.get();
	while (n->k == K::not_) {
		n = n->inner.get();
		one = !one;
	}
	const std::string s = n->to_string(false);
	return one ? llm_is_universal(s) : llm_is_empty(s);
}

// --- free functions expected by the dispatcher ---

/// Whether @p x is bottom by structure alone (no oracle).
inline bool is_nlang_zero(const nlang_ba& x) {
	return nlang_syntactic_is_constant(x.fm, false);
}

/// Whether @p x is top by structure alone (no oracle).
inline bool is_nlang_one(const nlang_ba& x) {
	return nlang_syntactic_is_constant(x.fm, true);
}

/// @p f with each atom replaced by its decomposition (llm_decompose).
/// Iterative, in the order the recursion had (left operand first, the first
/// error stops it): a formula nested a hundred thousand deep must not
/// overflow the stack.
/// @return The formula; the oracle's error when it gives no answer.
inline result<nlang_ba::fptr> nlang_decompose_atoms(const nlang_ba::fptr& f) {
	using F = nlang_ba::formula;
	using K = F::kind;
	using R = result<nlang_ba::fptr>;
	R r;
	if (f->k == K::atom) return llm_decompose(f->atom_str);
	// A work item is a node, and whether its operands' results are on
	// `done` already so that it can be rebuilt. The tree is immutable, so
	// the pointers to its handles stay valid.
	std::vector<std::pair<const nlang_ba::fptr*, bool>> todo;
	std::vector<nlang_ba::fptr> done;
	// The result for each compound node, built once: operands are shared
	// (a chain of `^` holds its left operand twice per step), and a walk
	// that rebuilt them per use would build the unfolded tree. A shared
	// operand stays shared in the result. A node is on `todo` for its
	// second visit only after both operands are finished, and operands are
	// read left to right, so a repeat is always found finished.
	std::unordered_map<const nlang_ba::formula*, nlang_ba::fptr> built;
	todo.emplace_back(&f, false);
	while (!todo.empty()) {
		auto [p, ready] = todo.back();
		todo.pop_back();
		const nlang_ba::fptr& n = *p;
		if (!ready) {
			if (auto it = built.find(n.get()); it != built.end()) {
				done.push_back(it->second);
				continue;
			}
			switch (n->k) {
			case K::bot: case K::top: done.push_back(n); break;
			case K::atom: {
				auto d = llm_decompose(n->atom_str);
				if (d.has_error()) { r.merge(std::move(d)); return r; }
				done.push_back(d.value());
				break;
			}
			case K::not_:
				todo.emplace_back(p, true);
				todo.emplace_back(&n->inner, false);
				break;
			case K::and_: case K::or_:
				todo.emplace_back(p, true);
				todo.emplace_back(&n->rhs, false);
				todo.emplace_back(&n->lhs, false);
				break;
			}
			continue;
		}
		if (n->k == K::not_) {
			auto inner = std::move(done.back());
			done.back() = F::mk_not(std::move(inner));
			built.emplace(n.get(), done.back());
			continue;
		}
		auto rhs = std::move(done.back());
		done.pop_back();
		auto lhs = std::move(done.back());
		done.back() = n->k == K::and_
			? F::mk_and(std::move(lhs), std::move(rhs))
			: F::mk_or(std::move(lhs), std::move(rhs));
		built.emplace(n.get(), done.back());
	}
	return r.with_value(std::move(done.back()));
}

/// Normalize: reduce contradictions to bottom, tautologies to top, else the
/// formula with its atoms decomposed. Structure decides first, with no
/// oracle; then the atoms are decomposed and the oracle is asked about the
/// rest, so a constant leaves the process only when a decision needs it.
/// @return The normal form; the oracle's error when it gives no answer.
inline result<nlang_ba> normalize_nlang(const nlang_ba& x) {
	result<nlang_ba> r;
	if (nlang_syntactic_is_constant(x.fm, false))
		return r.with_value(nlang_ba::bottom());
	if (nlang_syntactic_is_constant(x.fm, true))
		return r.with_value(nlang_ba::top());
	auto fm = nlang_decompose_atoms(x.fm);
	if (fm.has_error()) { r.merge(std::move(fm)); return r; }
	const nlang_ba y = nlang_ba::from_fm(fm.value());
	auto empty = nlang_is_constant(y.fm, false);
	if (empty.has_error()) { r.merge(std::move(empty)); return r; }
	if (empty.value()) return r.with_value(nlang_ba::bottom());
	auto full = nlang_is_constant(y.fm, true);
	if (full.has_error()) { r.merge(std::move(full)); return r; }
	if (full.value()) return r.with_value(nlang_ba::top());
	return r.with_value(y);
}

/// Symbol simplification hook; nlang has none, so @p sym is returned.
inline tref simplify_nlang_symbol(tref sym) { return sym; }
/// Term simplification hook; nlang has none, so @p t is returned.
inline tref simplify_nlang_term(tref t) { return t; }

/// Splitter: return a logically stronger statement implying @p x.
/// Bottom for bottom; the left operand of a disjunction (A <= A|B);
/// otherwise the atom llm_stronger_statement gives, or its error.
/// The splitter type is ignored.
inline result<nlang_ba> nlang_splitter(const nlang_ba& x,
	splitter_type /*st*/)
{
	using K = nlang_ba::formula::kind;
	result<nlang_ba> r;
	auto part = [](const nlang_ba::fptr& f) {
		nlang_ba p;
		p.fm = f;
		return p;
	};
	// A disjunction whose split is the split of one operand continues
	// with that operand: a loop, not a call per level.
	nlang_ba cur = x;
	for (;;) {
		if (cur.fm->k == K::bot) return r.with_value(nlang_ba::bottom());
		if (cur.fm->k != K::or_) break;
		// The left operand is a proper part only when it is not empty and
		// the right one adds to it. Decide what the structure shows: an
		// empty operand leaves x equal to the other one, a full operand
		// makes x full, and an operand equal to the other adds nothing.
		const nlang_ba::fptr lhs = cur.fm->lhs;
		const nlang_ba::fptr rhs = cur.fm->rhs;
		if (nlang_syntactic_is_constant(lhs, false)) {
			cur = part(rhs);
			continue;
		}
		if (nlang_syntactic_is_constant(rhs, false)
			|| part(lhs).to_string() == part(rhs).to_string())
		{
			cur = part(lhs);
			continue;
		}
		if (!nlang_syntactic_is_constant(lhs, true)
			&& !nlang_syntactic_is_constant(rhs, true))
			return r.with_value(part(lhs));
		break;
	}
	auto stronger = llm_stronger_statement(cur.to_string(false));
	if (stronger.has_error()) { r.merge(std::move(stronger)); return r; }
	return r.with_value(nlang_ba{stronger.value()});
}

/// A fixed non-trivial contingent proposition (neither tautology nor contradiction).
inline nlang_ba nlang_splitter_one() {
	return nlang_ba{"it is raining"};
}

// --- parsing ---

/// Walk a shaped nlang parse tree and build a formula tree.
/// Iterative, with an explicit stack: a formula nested a hundred thousand
/// deep must not overflow the stack.
/// @param t A traverser pointing at a 'formula' node.
/// The connectives are built with nlang_ba's operators, which fold
/// bottom, top, `A | A`, `A | ~A`, their duals and `~~A`, as a value
/// computed by the engine is: a literal such as `(nothing) or (rain)` is
/// the atom `rain` itself, so an identity that the structure settles is
/// decided without the oracle. Raw connectives (formula::mk_or) would keep
/// a tree that differs structurally from `rain`, and its equality with
/// `rain` would go to the oracle.
/// @return The tree; atoms are trimmed of surrounding blanks, and a
/// connective missing an operand becomes bottom.
inline nlang_ba::fptr nlang_eval_parse_tree(
	const nlang_parser::tree::traverser& t)
{
	using tt = nlang_parser::tree::traverser;
	using type = nlang_parser::nonterminal;
	using F = nlang_ba::formula;

	// A work item evaluates a 'formula' node, or (once the values of the
	// operands are on `done`) builds a negation, conjunction or disjunction.
	enum class op { eval, mk_not, mk_and, mk_or };
	struct item { tt t; op o; };
	std::vector<item> todo;
	std::vector<nlang_ba::fptr> done;
	todo.push_back({ t, op::eval });

	while (!todo.empty()) {
		item it = std::move(todo.back());
		todo.pop_back();

		switch (it.o) {
		case op::mk_not:
			done.back() = (~nlang_ba::from_fm(std::move(done.back()))).fm;
			continue;
		case op::mk_and:
		case op::mk_or: {
			auto rhs = nlang_ba::from_fm(std::move(done.back()));
			done.pop_back();
			auto lhs = nlang_ba::from_fm(std::move(done.back()));
			done.back() = (it.o == op::mk_and ? lhs & rhs : lhs | rhs).fm;
			continue;
		}
		case op::eval: break;
		}

		auto n  = it.t | tt::only_child;
		auto nt = n | tt::nonterminal;

		switch (nt) {
		case type::nlang_bot: done.push_back(F::mk_bot()); break;
		case type::nlang_top: done.push_back(F::mk_top()); break;

		case type::nlang_atom: {
			std::string s = n | tt::terminals;
			s.erase(0, s.find_first_not_of(" \t\n\r"));
			auto last = s.find_last_not_of(" \t\n\r");
			if (last != std::string::npos) s = s.substr(0, last + 1);
			// drop the backslash of each escape (see to_string)
			std::string text;
			text.reserve(s.size());
			for (size_t i = 0; i < s.size(); ++i) {
				if (s[i] == '\\' && i + 1 < s.size()) ++i;
				text += s[i];
			}
			done.push_back(F::mk_atom(std::move(text)));
			break;
		}

		case type::nlang_not: {
			auto children = (n | tt::children)();
			if (children.empty()) { done.push_back(F::mk_bot()); break; }
			todo.push_back({ {}, op::mk_not });
			todo.push_back({ children[0], op::eval });
			break;
		}

		case type::nlang_and:
		case type::nlang_or: {
			auto children = (n | tt::children)();
			if (children.size() < 2) { done.push_back(F::mk_bot()); break; }
			todo.push_back({ {}, nt == type::nlang_and
				? op::mk_and : op::mk_or });
			// the right operand is pushed first, so the left is read first
			todo.push_back({ children[1], op::eval });
			todo.push_back({ children[0], op::eval });
			break;
		}

		default:
			done.push_back(F::mk_atom(it.t | tt::terminals));
			break;
		}
	}
	return std::move(done.back());
}

/// Grammar-based parse of @p s; no oracle.
/// @param too_deep When given, set to the limit, parse_tree_max_depth() of
/// the calling thread, when @p s matches but its parse tree is nested deeper
/// than it, which is not shaped (the parser shapes with a stack frame per
/// level); to 0 otherwise.
/// @return The formula tree, or nullopt if the input doesn't match or is
/// nested too deep.
inline std::optional<nlang_ba::fptr> parse_nlang_grammar(const std::string& s,
	size_t* too_deep = nullptr)
{
	if (too_deep) *too_deep = 0;
	auto result = nlang_parser::instance().parse(s.c_str(), s.size());
	if (!result.found) return std::nullopt;

	const size_t max_depth = parse_tree_max_depth();
	const std::optional<tref> shaped =
		shaped_tree_within_depth<nlang_parser>(result, max_depth);
	if (!shaped) {
		if (too_deep) *too_deep = max_depth;
		return std::nullopt;
	}
	auto t = nlang_parser::tree::traverser(*shaped)
		| nlang_parser::formula;
	if (!t.has_value()) return std::nullopt;

	return nlang_eval_parse_tree(t);
}

/**
 * @brief Parse an nlang constant.
 *
 * The source string is taken as the natural language description or a
 * structural formula in canonical form (see nlang_ba::formula::to_string()).
 * Surrounding braces and quotes are stripped.
 *
 * The grammar reads the canonical structural forms (nothing, everything,
 * not (...), (...) and (...), (...) or (...)); any other text, unbalanced
 * parentheses included, is one atom. Parsing asks no oracle: a constant or
 * an input value leaves the process only when a decision needs it.
 * @tparam BAs The Boolean algebras of the node pack.
 * @param src The constant's source text.
 * @return The constant with the nlang type; a parse error only for an empty
 * literal.
 */
template <typename... BAs>
requires BAsPack<BAs...>
result<typename node<BAs...>::constant_with_type> parse_nlang(
	const std::string& src)
{
	result<typename node<BAs...>::constant_with_type> r;
	std::string s = strip_ba_constant_source(src, /*strip_quotes=*/true);

	if (s.empty()) {
		r.error(code::parse_error, "Empty nlang literal");
		return r;
	}

	nlang_ba::fptr fm;
	size_t too_deep = 0;
	if (auto gr = parse_nlang_grammar(s, &too_deep); gr) fm = *gr;
	// a structural form nested too deep to read is refused: it is not
	// the atom of its text
	else if (too_deep) {
		r.error(code::parse_error, parse_tree_too_deep_message(too_deep));
		return r;
	}
	else fm = nlang_ba::formula::mk_atom(s);

	return r.with_value(typename node<BAs...>::constant_with_type{
		std::variant<BAs...>{ nlang_ba::from_fm(std::move(fm)) },
		ba_descriptor<nlang_ba, node<BAs...>>::type_tree() });
}

/// Content hash in uint64_t, the same on every platform. Equal formulas
/// (operator==) hash alike.
///
/// The hash of the printed text, while that text is short. A formula that
/// shares operands prints exponentially long (a chain of `^`), and the hash
/// of such a text cannot be had in time or memory: past
/// nlang_hash_text_limit characters the hash is built from the nodes
/// instead, each shared node once. The text length is a function of the
/// structure, so equal formulas take the same branch.
inline std::uint64_t nlang_hash(const nlang_ba& n) {
	using F = nlang_ba::formula;
	using K = F::kind;
	constexpr std::uint64_t nlang_hash_text_limit = 1 << 20;
	auto mix = [](std::uint64_t h, std::uint64_t v) {
		return h ^ (v + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2));
	};
	// Per node: the length of its text (saturated just above the limit)
	// and its structural hash. Iterative: a formula can nest very deep.
	struct info { std::uint64_t len, hash; };
	std::unordered_map<const F*, info> memo;
	auto cap = [&](std::uint64_t len) {
		return std::min(len, nlang_hash_text_limit + 1);
	};
	std::vector<std::pair<const F*, bool>> todo;
	todo.emplace_back(n.fm.get(), false);
	while (!todo.empty()) {
		auto [f, ready] = todo.back();
		todo.pop_back();
		if (memo.contains(f)) continue;
		if (!ready) {
			switch (f->k) {
			case K::bot:
				memo.emplace(f, info{ 7, mix(1, 0) });
				break;
			case K::top:
				memo.emplace(f, info{ 10, mix(2, 0) });
				break;
			case K::atom: {
				// the length as text() prints it: escaped (escape_atom)
				// inside a compound, and as a whole formula unless its
				// text holds an escape spelling
				std::uint64_t len = f->atom_str.size();
				if (f != n.fm.get()
					|| F::has_escape_spelling(f->atom_str))
						for (char c : f->atom_str)
							if (c == '\\' || c == '(' || c == ')')
								++len;
				memo.emplace(f, info{ cap(len),
					mix(3, tau_string_hash(f->atom_str)) });
				break;
			}
			case K::not_:
				todo.emplace_back(f, true);
				todo.emplace_back(f->inner.get(), false);
				break;
			case K::and_: case K::or_:
				todo.emplace_back(f, true);
				todo.emplace_back(f->rhs.get(), false);
				todo.emplace_back(f->lhs.get(), false);
				break;
			}
			continue;
		}
		if (f->k == K::not_) {
			const info i = memo.at(f->inner.get());
			memo.emplace(f, info{ cap(i.len + 6), mix(4, i.hash) });
			continue;
		}
		const info l = memo.at(f->lhs.get()), r = memo.at(f->rhs.get());
		// "(" + lhs + ") and (" or ") or (" + rhs + ")"
		memo.emplace(f, info{ cap(l.len + r.len + (f->k == K::and_ ? 9 : 8)),
			mix(mix(f->k == K::and_ ? 5 : 6, l.hash), r.hash) });
	}
	const info top = memo.at(n.fm.get());
	// Within the limit nothing can throw: no check of the command's limits,
	// for std::hash is noexcept.
	if (top.len <= nlang_hash_text_limit)
		return tau_string_hash(n.fm->text(false));
	return top.hash;
}

} // namespace idni::tau_lang

/// Hash of nlang_ba: nlang_hash, consistent with structural operator==.
template<>
struct std::hash<idni::tau_lang::nlang_ba> {
	size_t operator()(const idni::tau_lang::nlang_ba& n) const noexcept {
		return static_cast<size_t>(idni::tau_lang::nlang_hash(n));
	}
};

#include "boolean_algebras/nlang/nlang_descriptor.tmpl.h"
namespace idni::tau_lang {
/** @internal @copydoc nlang_type @endinternal */
template <NodeType node> tref nlang_type() { return ba_type_tree<nlang_ba, node>(); }
/** @internal @copydoc nlang_type_id @endinternal */
template <NodeType node> size_t nlang_type_id() { return ba_type_id<nlang_ba, node>(); }
} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__NLANG__NLANG_BA_H__
