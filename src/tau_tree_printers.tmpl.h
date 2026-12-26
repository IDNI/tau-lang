// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__TAU_TREE_PRINTERS_TMPL_H__
#define __IDNI__TAU__TAU_TREE_PRINTERS_TMPL_H__

#include "declared_names.h"
#include "overflow_mode.h"
#include "tau_tree.h"
#include "utils.h"
#include "natural_bits.h"
#include "arithmetic_width.h"
#include "floating_point/float_calls.h" // the formats and the operations
#include "second_order/so_link_operators.h"
#include "ltl_aba_limits.h" // tau_body_definition_names

#include <algorithm>
#include <bitset>
#include <cctype>
#include <map>
#include <optional>
#include <span>
#include <sstream>
#include <string_view>
#include <type_traits>
#include <unordered_map>

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "printers"

namespace idni::tau_lang {

namespace print_syntax {

// The levels of wff and bf in parser/tau.tgf, loosest first. A production
// gives both the sign to write and the operands that can stand beside it.
enum class level : unsigned char {
	none, semantic_or, semantic_and, conditional, logical_quantifier,
	imply, reverse_imply, equiv, disjunction, exclusive, conjunction,
	temporal, prefix, comparison, universal, existential, shift, sum,
	product, nor_gate, xnor_gate, nand_gate, join, ring_sum, meet,
	cast, complement, delimited
};

struct production {
	level binding;
	std::string_view sign = {};

	constexpr bool term() const {
		return binding >= level::universal && binding < level::delimited;
	}
	constexpr bool quantifier() const {
		return binding == level::logical_quantifier
			|| binding == level::universal || binding == level::existential;
	}
};

constexpr production of(size_t nt) {
	using enum tau_parser::nonterminal;
	switch (nt) {
		case wff_sem_or:       return { level::semantic_or, " ||| " };
		case wff_sem_and:      return { level::semantic_and, " &&& " };
		case wff_conditional:  return { level::conditional };
		case wff_all:          return { level::logical_quantifier, "all " };
		case wff_ex:           return { level::logical_quantifier, "ex " };
		case wff_imply:        return { level::imply, " -> " };
		case wff_rimply:       return { level::reverse_imply, " <- " };
		case wff_equiv:        return { level::equiv, " <-> " };
		case wff_or:           return { level::disjunction, " || " };
		case wff_xor:          return { level::exclusive, " ^^ " };
		case wff_and:          return { level::conjunction, " && " };
		case wff_until:        return { level::temporal, " U " };
		case wff_release:      return { level::temporal, " R " };
		case wff_weak_until:   return { level::temporal, " W " };
		case wff_since:        return { level::temporal, " S " };
		case wff_trigger:      return { level::temporal, " T " };
		case wff_neg: case wff_semantic_neg:
		case wff_always: case wff_sometimes: return { level::prefix };
		case bf_interval: case bf_lteq: return { level::comparison, " <= " };
		case bf_eq:            return { level::comparison, " = " };
		case bf_neq:           return { level::comparison, " != " };
		case bf_nlteq:         return { level::comparison, " !<= " };
		case bf_gt:            return { level::comparison, " > " };
		case bf_ngt:           return { level::comparison, " !> " };
		case bf_gteq:          return { level::comparison, " >= " };
		case bf_ngteq:         return { level::comparison, " !>= " };
		case bf_lt:            return { level::comparison, " < " };
		case bf_nlt:           return { level::comparison, " !< " };
		case bf_fall:          return { level::universal, "fall " };
		case bf_fex:           return { level::existential, "fex " };
		case bf_shl:           return { level::shift, "<<" };
		case bf_shr:           return { level::shift, ">>" };
		case bf_add:           return { level::sum, "+" };
		case bf_sub:           return { level::sum, "-" };
		case bf_mod:           return { level::product, "%" };
		case bf_mul:           return { level::product, "*" };
		case bf_div:           return { level::product, "/" };
		case bf_nor:           return { level::nor_gate, "!|" };
		case bf_xnor:          return { level::xnor_gate, "!^" };
		case bf_nand:          return { level::nand_gate, "!&" };
		case bf_or:            return { level::join, "|" };
		case bf_xor:           return { level::ring_sum, "^" };
		case bf_and:           return { level::meet };
		case bf_cast:          return { level::cast };
		case bf_neg:           return { level::complement };
		case rec_relation: case ref_args: case bf_min: case bf_max:
		case bf_float_op: case bf_float_test: return { level::delimited };
		default: return { level::none };
	}
}

constexpr bool atom(size_t nt) {
	return of(nt).binding == level::comparison || nt == tau_parser::bf_float_test;
}

// cli_command followed directly by __ spec_arg, wff_cmd_arg or nf_cmd_arg.
// A space at this boundary runs a command. Commands requiring a further
// argument (as in 's ... [x/y]') cannot take an ordinary product.
inline constexpr std::string_view expression_commands[] = {
	"n", "r", "valid", "sat", "unsat", "realizable", "unrealizable",
	"unrealizable_core", "explain", "solve", "lgrs", "run", "ltl",
	"normalize", "dnf", "cnf", "pnf", "nnf", "mnf", "onf", "qelim",
	"subformulas", "select", "whatis", "explicit", "explicit_valid"
};

constexpr size_t longest(const auto& words) {
	size_t size = 0;
	for (auto word : words) size = std::max(size, word.size());
	return size;
}

using declared_names_detail::infix_words;
using declared_names_detail::prefix_words;
using words = std::span<const std::string_view>;

// Among possible splits the first production wins, then the shortest
// left operand. A sign already in the text thus competes with both its
// spellings on the left, but only earlier productions on the right.
using limit = unsigned char;
constexpr limit all_words = infix_words.size();
constexpr limit competing(production op, bool left) {
	if (op.sign == " T ") return 0; // T cannot be a factor
	const auto it = std::ranges::find(infix_words, op.sign.substr(1, 1));
	return static_cast<limit>(it - infix_words.begin() + (left ? 2 : 0));
}

// A name can supply both the operator and its operand. A number other
// than the bare bits is protected by mark_variables.
inline bool splits(std::string_view name, words candidates, bool whole) {
	if (name.empty()) return false;
	for (auto word : candidates)
		if (name.starts_with(word)) {
			const auto rest = name.substr(word.size());
			if (rest.empty()) return whole;
			if (std::isalpha(static_cast<unsigned char>(rest.front()))) return true;
			return (rest.front() == '0' || rest.front() == '1')
				&& (rest.size() == 1 || is_temporal_word(word));
		}
	return false;
}

// Joining alway and s1 finishes "always" and starts its operand. If
// the next token is a temporal sign it can itself start the operand.
constexpr bool joins_word(std::string_view head, std::string_view next,
	std::string_view word, bool whole = false)
{
	return !head.empty() && head.size() < word.size() && word.starts_with(head)
		&& (whole || head.size() + next.size() > word.size())
		&& next.starts_with(word.substr(head.size()));
}

constexpr bool wrap(size_t child, size_t parent, bool right = false) {
	const level inner = of(child).binding, outer = of(parent).binding;
	// Both temporal operands keep their parentheses (README).
	if (outer == level::temporal
		&& (inner == level::temporal || child == tau_parser::wff_neg)) return true;
	if (inner == level::none || inner == level::delimited
		|| inner == level::complement || child == tau_parser::wff_neg) return false;
	// Without parentheses a leading minus can become part of a numeral.
	if (parent == tau_parser::wff_semantic_neg) return true;
	if (inner != outer) return inner < outer;
	// a - (b + c), (a -> b) -> c. The shifts through NAND group to
	// the left, the implications and equivalence to the right.
	return right ? outer >= level::shift && outer <= level::nand_gate
		: outer >= level::imply && outer <= level::equiv;
}

} // namespace print_syntax

// -----------------------------------------------------------------------------
// Tau tree and comp. printers

/** @internal @copydoc operator<<(std::ostream&, const std::variant<BAs...>&) @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
std::ostream& operator<<(std::ostream& os, const std::variant<BAs...>& v) {
	// A BA whose own operator<< renders a constant the wrong way for Tau
	// says so with a print_constant arm; everyone else just streams.
	std::visit([&os](const auto& a) {
		using BA = std::decay_t<decltype(a)>;
		if constexpr (ba_has_print_constant<node<BAs...>, BA>)
			ba_descriptor<BA, node<BAs...>>::print_constant(os, a);
		else os << a;
	}, v);
	return os;
}

/**
 * @internal
 * Prints the constant @p v of the type @p ba_type: as a number of that type
 * when its owner tells its types apart (ba_has_print_typed_constant).
 * @endinternal
 */
template <typename... BAs>
requires BAsPack<BAs...>
std::ostream& print_typed_constant(std::ostream& os,
	const std::variant<BAs...>& v, size_t ba_type)
{
	if (!pack_print_typed_constant<node<BAs...>>(os, v, ba_type)) os << v;
	return os;
}

/** @internal @copydoc operator<<(std::ostream&, const node<BAs...>&) @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
std::ostream& operator<<(std::ostream& os, const node<BAs...>& n) {
	static_assert(sizeof...(BAs) > 0,
		"Empty template parameter pack not allowed");
	using node = node<BAs...>;
	using tau = tree<node>;
	os << node::name(n.nt);
#ifdef DEBUG
	auto is_typeable = [](size_t nt) {
		return nt == tau::ba_constant
			|| nt == tau::variable
			|| nt == tau::bf
			|| print_syntax::atom(nt)
			|| (print_syntax::of(nt).term() && !print_syntax::of(nt).quantifier())
			|| nt == tau::bf_min
			|| nt == tau::bf_max
			|| nt == tau::bf_float_op
			|| nt == tau::bf_f
			|| nt == tau::bf_t
			// added for debugging purposes in overloading
			|| nt == tau::input_def
			|| nt == tau::output_def
			|| nt == tau::io_var_name
			|| nt == tau::fp_fallback
			|| nt == tau::ref
			|| nt == tau::bf_ref
			|| nt == tau::wff_ref
			|| nt == tau::ref_args
			|| nt == tau::ref_arg
			|| nt == tau::offset;
	};
	if (n.term == 0 && n.ba_type == tau_type_id<node>()
		&& n.nt == tau_parser::ref)
		os << LOG_WARNING_COLOR << "?" << TC.CLEAR();
	if (n.data) os << "[" << n.data << "]";
	if (bool print_ba_type = true; print_ba_type && is_typeable(n.nt))
						os << " " << LOG_BA_TYPE(n.ba_type);
#endif
	if (n.nt == tau::integer) os << " { " << n.as_int() << " }";
	else if (n.nt == tau::ba_constant) {
		std::string type_name = ba_types<node>::name_or_invalid(n.ba_type);
		// ba_constants indexes its pool with size_t.
		const size_t cid = n.get_ba_constant_id();
		if (n.data == 0)
			os << " { UNPARSED } : " << type_name;
		else if (auto c = ba_constants<node>::get_shared(cid);
			c.has_value())
			os << " { " << *c.value() << " } : " << type_name;
		else { // the report of the invalid id waits for the next boundary
			note_pending_failure(std::move(c));
			os << " { INVALID } : " << type_name;
		}
	} else if (tau::is_digital_nt(n.nt) || n.nt == tau::BDD_ID)
		os << " { " << n.data << " }";
	else if (n.nt == tau::uconst_name) {
		os << "<" << dict(n.get_string_id()) << ">";
	} else if (tau::is_string_nt(n.nt)) {
		os << " { \"" << dict(n.get_string_id()) << "\" }";
	}
 	// else if (n.ext) os << "{EXT}";
	if (n.nt == tau::io_var) {
		if (n.data == 1) os << " IN";
		else if (n.data == 2) os << " OUT";
		else os << LOG_WARNING_COLOR << " I/O" << TC.CLEAR();
	}

	return os;
}

/** @internal @copydoc operator<<(std::ostream&, const tree<node>&) @endinternal */
template <NodeType node>
std::ostream& operator<<(std::ostream& os, const tree<node>& t) {
	return t.print(os);
}

/** @internal @copydoc operator<<(std::ostream&, const typename tree<node>::traverser&) @endinternal */
template <NodeType node>
std::ostream& operator<<(std::ostream& os,
	const typename tree<node>::traverser& tt)
{
	if (!tt.has_value()) return os << "(no value)";
	if (tt.values().size() == 1) return os << tree<node>::get(tt.value());
	for (const auto& c : tt.values()) os << tree<node>::get(c) << "\n";
	return os << "\n\n";
}

/** @internal @copydoc operator<<(std::ostream&, const tau_spec<node>&) @endinternal */
template <NodeType node>
std::ostream& operator<<(std::ostream& os, const tau_spec<node>& spec) {
	os << "tau_spec {" << std::endl;
	for (size_t i = 0; i < spec.parts_.size(); ++i) {
		os << "  part " << i << ": \"" << spec.parts_[i] << "\""
		<< (spec.parsed_[i] ? " (parsed)" : "")
		<< std::endl;
	}
	os << "}" << std::endl;
	return os;
}


/** @internal @copydoc operator<<(std::ostream&, const io_context<node>&) @endinternal */
template <NodeType node>
std::ostream& operator<<(std::ostream& os, const io_context<node>& ctx) {
#ifdef DEBUG
	os << "\n" << TC.GREEN() << "=== IO Context ===" << TC.CLEAR() << "\n";

	os << "IO types:     ";
	if (ctx.types.empty()) os << " none";
	os << "\n";
	for (const auto& [var, type] : ctx.types)
		os << "\t" << get_var_name<node>(var->get())
			<< ba_types<node>::name_or_invalid(type) << "\n";
#endif
	os << "IO variables:   ";
	if (ctx.inputs.empty() && ctx.outputs.empty()) os << " none";
	os << "\n";
	auto print_io = [&](tref var, size_t s, bool output) {
		os << "\t" << get_var_name<node>(var)
			<< ba_types<node>::name_or_invalid(ctx.type_of(var)) << " := "
			<< (output ? "out" : "in") << " "
			<< (s == 0 ? "console"
				: "file(\"" + dict(s) + "\")")
			<< "\n";
	};
	for (const auto& [var, s] : ctx.inputs)  print_io(var->get(), s, false);
	for (const auto& [var, s] : ctx.outputs) print_io(var->get(), s, true);

	if (ctx.input_remaps.size()) {
		os << "Input remaps: ";
		for (const auto& [name, _] : ctx.input_remaps) os << " " << name;
		os << "\n";
	}

	if (ctx.output_remaps.size()) {
		os << "Output remaps:";
		for (const auto& [name, _] : ctx.output_remaps) os << " " << name;
		os << "\n";
	}
	return os << "\n";
}

// Writes one "\tvar := value" binding line, type-agnostic; returns @p os.
template <NodeType node>
std::ostream& print_binding(std::ostream& os, tref var, tref value) {
	return os << "\t" << tree<node>::get(var).to_str() << " := "
			<< tree<node>::get(value).to_str() << "\n";
}

// Serialize a BA constant of @p type into @p ss. bf_t/bf_f carry no type of
// their own, so they render as the type's one/zero. False value if it is not
// a BA element; an error when the type's one or zero cannot be built.
template <NodeType node>
result<bool> serialize_constant(std::stringstream& ss, tref constant,
	size_t type)
{
	using tau = tree<node>;
	using tt = typename tau::traverser;
	result<bool> r;
	auto value = tt(constant) | tau::ba_constant;
	if (!value) {
		if (auto check = tt(constant) | tau::bf_t; check) {
			auto one = r.merge_take(node::ba::one(
				get_ba_type_tree<node>(type)));
			if (!one) return r;
			ss << *one;
		} else if (auto check = tt(constant) | tau::bf_f; check) {
			auto zero = r.merge_take(node::ba::zero(
				get_ba_type_tree<node>(type)));
			if (!zero) return r;
			ss << *zero;
		} else return r.with_assert_check_value(false);
	} else {
		// written so that an input reads it back as the same value: a BA
		// whose bare literals mean something else (bv's `1`) says how
		const auto c = value | tt::ba_constant;
		// (a number of a type read otherwise than its BA's first type, as
		// int[n], is written as one: a bare `1` is the number one there)
		std::ostringstream typed, plain;
		plain << c;
		if (pack_print_typed_constant<node>(typed, c, type)
			&& typed.str() != plain.str()) ss << typed.str();
		else std::visit([&ss, &c](const auto& a) {
			using BA = std::decay_t<decltype(a)>;
			if constexpr (ba_has_print_value<node, BA>)
				ba_descriptor<BA, node>::print_value(ss, a);
			else ss << c;
		}, c);
	}
	return r.with_assert_check_value(true);
}

/**
 * @internal
 * The return type a function definition prints after its head, or nullptr.
 * Type inference takes the annotation of `f(x):bv[2] := ...` off the head and
 * keeps the type in the head's nodes, so the printer has to write it back:
 * without it the definition reads back as a function of the default type,
 * tau. A tau function needs the annotation only where its body is a
 * reference, which without it defines a predicate.
 * @endinternal
 */
template <NodeType node>
tref printed_head_type(tref head, tref body) {
	using tau = tree<node>;
	const auto& h = tau::get(head);
	if (!h.is(tau::bf) || !h.child_is(tau::bf_ref)) return nullptr;
	// the grammar has the annotation before a fallback
	for (tref c : h[0][0].children())
		if (tau::get(c).is(tau::fp_fallback)) return nullptr;
	const size_t ty = h.get_ba_type();
	if (!ty || is_untyped<node>(ty)) return nullptr;
	if (is_tau_type<node>(ty) && !(tau::get(body).is(tau::bf)
		&& tau::get(body).child_is(tau::bf_ref))) return nullptr;
	return ba_types<node>::type_tree_or_null(ty);
}

/** @internal @copydoc print(std::ostream&, const rewriter::rule&) @endinternal */
template <NodeType node>
std::ostream& print(std::ostream& os, const rewriter::rule& r) {
	os << tree<node>::get(r.first);
	if (tref ty = printed_head_type<node>(r.first->get(), r.second->get()))
		os << tree<node>::get(ty);
	return os << " := " << tree<node>::get(r.second) << ".";
}

/** @internal @copydoc print(std::ostream&, const rewriter::rules&) @endinternal */
template <NodeType node>
std::ostream& print(std::ostream& os, const rewriter::rules& rs) {
	for (const auto& r : rs) print<node>(os, r) << " ";
	return os;
}

/** @internal @copydoc print(std::ostream&, const rr<node>&) @endinternal */
template <NodeType node>
std::ostream& print(std::ostream& os, const rr<node>& rr_) {
	print<node>(os, rr_.rec_relations);
	if (rr_.main) os << tree<node>::get(rr_.main).to_str();
	return os;
}

/** @internal @copydoc to_str(const rewriter::rule&) @endinternal */
template <NodeType node>
std::string to_str(const rewriter::rule& r) {
	std::stringstream ss;
	return print<node>(ss, r), ss.str();
}

/** @internal @copydoc to_str(const rewriter::rules&) @endinternal */
template <NodeType node>
std::string to_str(const rewriter::rules& rs) {
	std::stringstream ss;
	return print<node>(ss, rs), ss.str();
}

/** @internal @copydoc to_str(const rr<node>&) @endinternal */
template <NodeType node>
std::string to_str(const rr<node>& rr_) {
	std::stringstream ss;
	return print<node>(ss, rr_), ss.str();
}

// Nodes of @p t unfolded as the printer writes it, counted up to just past
// @p cap: a shared subterm is counted once per occurrence, each distinct
// node is visited once.
template <NodeType node>
size_t log_unfolded_size(tref t, size_t cap) {
	std::unordered_map<tref, size_t> memo;
	auto count = [&](auto& self, tref n) -> size_t {
		if (auto it = memo.find(n); it != memo.end()) return it->second;
		size_t s = 1;
		for (tref c : tree<node>::get(n).children())
			if ((s += self(self, c)) > cap) break;
		return memo[n] = std::min(s, cap + 1);
	};
	return count(count, t);
}

// A formula as a log line prints it: its text, `null`, or its size past
// log_max_nodes.
template <NodeType node>
std::string log_formula(tref t) {
	if (!t) return "null";
	if (log_max_nodes && log_unfolded_size<node>(t, log_max_nodes)
		> log_max_nodes)
		return "<formula of more than " + std::to_string(log_max_nodes)
			+ " nodes>";
	return tree<node>::get(t).to_str();
}

/** @internal @copydoc log_value(const T&) @endinternal */
template <NodeType node, typename T>
std::string log_value(const T& x) {
	if constexpr (std::is_convertible_v<const T&, tref>) {
		return log_formula<node>(x);
	} else if constexpr (std::is_convertible_v<const T&, htref>) {
		htref h = x;
		return log_formula<node>(h ? h->get() : nullptr);
	} else if constexpr (std::is_same_v<T, bool>) {
		return x ? "true" : "false";
	} else if constexpr (std::is_convertible_v<const T&, std::string_view>) {
		return std::string(std::string_view(x));
	} else if constexpr (requires { x.has_value(); *x; }) {
		return x.has_value() ? log_value<node>(*x) : std::string("none");
	} else if constexpr (requires { x.first; x.second; }) {
		return "(" + log_value<node>(x.first) + ", "
			+ log_value<node>(x.second) + ")";
	} else if constexpr (requires { x.begin(); x.end(); }) {
		std::string s = "{";
		bool first = true;
		for (const auto& e : x) {
			s += first ? "" : ", ";
			first = false;
			if constexpr (requires { e.first; e.second; })
				s += log_value<node>(e.first) + " := "
					+ log_value<node>(e.second);
			else s += log_value<node>(e);
		}
		return s + "}";
	} else {
		std::stringstream ss;
		return ss << x, ss.str();
	}
}

/** @internal @copydoc dump(std::ostream&, const rewriter::rule&) @endinternal */
template <NodeType node>
std::ostream& dump(std::ostream& os, const rewriter::rule& r) {
	return (tree<node>::get(r.first).dump(os) << " := ",
			tree<node>::get(r.second).dump(os) << ".");
}

/** @internal @copydoc dump(std::ostream&, const rewriter::rules&) @endinternal */
template <NodeType node>
std::ostream& dump(std::ostream& os, const rewriter::rules& rs) {
	for (const auto& r : rs) dump<node>(os, r);
	return os;
}

/** @internal @copydoc dump(std::ostream&, const rr<node>&) @endinternal */
template <NodeType node>
std::ostream& dump(std::ostream& os, const rr<node>& rr_) {
	dump<node>(os, rr_.rec_relations);
	if (rr_.main) tree<node>::get(rr_.main).dump(os);
	return os;
}

/** @internal @copydoc dump_to_str(const rewriter::rule&) @endinternal */
template <NodeType node>
std::string dump_to_str(const rewriter::rule& r) {
	std::stringstream ss;
	return dump<node>(ss, r), ss.str();
}

/** @internal @copydoc dump_to_str(const rewriter::rules&) @endinternal */
template <NodeType node>
std::string dump_to_str(const rewriter::rules& rs) {
	std::stringstream ss;
	return dump<node>(ss, rs), ss.str();
}

/** @internal @copydoc dump_to_str(const rr<node>&) @endinternal */
template <NodeType node>
std::string dump_to_str(const rr<node>& rr_) {
	std::stringstream ss;
	return dump<node>(ss, rr_), ss.str();
}

/** @internal @copydoc tree::print_tree @endinternal */
template <NodeType node>
std::ostream& tree<node>::print_tree(std::ostream& os, size_t s) const {
	for (size_t i = 0; i < s; i++) os << "\t";
	os << this->value;
	// DBG(os << " *" << get();)
	os << "\n";
	for (const auto& ch : children()) get(ch).print_tree(os, s + 1);
	return os;
}

// The text of the formula @p fm in two parts, to be read one after the other:
// definitions, and @p fm itself over them. The definitions are the statements
// that occur in it more than once, each over its variables: `part1(arg1:bv[1]) :=
// (...). ... `. It reads back as @p fm, unless @p fm reads earlier steps and a
// definition holds a time constraint. A formula is a tree whose equal parts are
// one, and written out in place they can double its text with every level. With
// @p back, @p fm stands beside a formula that reads an earlier step.
template <NodeType node>
std::pair<std::string, std::string> shared_to_str(tref fm, bool back = false) {
	using tau = tree<node>;
	// past this size the parts a formula repeats make its text
	constexpr size_t repeats = 200000;
	// a call left in it is one of a quantified function, no matter of a part
	if (!tau::get(fm).is(tau::wff)
		|| log_unfolded_size<node>(fm, repeats) <= repeats
		|| tau::get(fm).find_top(is<node, tau::ref>))
	{
		std::stringstream plain;
		return tau::get(fm).print(plain), std::pair{ std::string(),
			plain.str() };
	}
	// A node is one with what stands beside it: a part is the same wherever it
	// stands only without that.
	auto alone = [](tref n) { return tau::trim_right_sibling(n); };
	// every node once, the parts of one before it
	std::vector<tref> order;
	std::unordered_map<tref, size_t> uses;
	std::vector<std::pair<tref, bool>> open{ { alone(fm), false } };
	while (!open.empty()) {
		auto [n, parts_done] = open.back();
		open.pop_back();
		if (parts_done) { order.push_back(n); continue; }
		if (uses[n]++) continue;
		open.emplace_back(n, true);
		for (tref c : tau::get(n).children())
			open.emplace_back(alone(c), false);
	}
	std::unordered_map<tref, size_t> size;
	// the variables free in a node, by name and type
	using variables = std::map<std::pair<std::string, size_t>, tref>;
	std::unordered_map<tref, variables> free_in;
	auto key = [](tref v) { return std::pair{ get_var_name<node>(v),
		tau::get(v).get_ba_type() }; };
	std::set<std::string> taken;
	// Beside a read of an earlier step a definition cannot read a stream by
	// itself: its value is an argument there.
	auto is_stream = [](tref n) {
		return is_child<node, tau::io_var>(n) && !is_io_initial<node>(n); };
	back = back || tau::get(fm).find_top([&](tref n) {
		return is_stream(n) && get_io_var_shift<node>(n) != 0; }) != nullptr;
	subtree_map<node, tref> named;
	std::stringstream ss;
	for (tref n : order) {
		const auto& t = tau::get(n);
		variables& vars = free_in[n];
		size[n] = 1;
		if (t.is(tau::variable) && !t.child_is(tau::io_var)
			&& !t.child_is(tau::uconst_name))
		{
			vars.emplace(key(n), n);
			taken.insert(get_var_name<node>(n));
		}
		// the step a stream is read at stays as it is: `o1[t]` in a definition
		// is the stream at the step it is called at
		const bool stream = t.child_is(tau::io_var);
		if (stream && back && is_stream(n)) {
			std::stringstream text;
			t.print(text);
			vars.emplace(std::pair{ text.str(), t.get_ba_type() }, n);
		}
		for (tref with_next : t.children()) {
			const tref c = alone(with_next);
			// a count past this says no more, and must not run over
			size[n] = std::min<size_t>(size[n] + size[c], 1000000);
			if (stream) continue;
			const variables& of = free_in[c];
			vars.insert(of.begin(), of.end());
		}
		if (is_logical_or_functional_quant<node>(n))
			vars.erase(key(t.first()));
		// a short part is written where it stands
		if (n == alone(fm) || !t.is(tau::wff) || uses[n] < 2 || size[n] < 40)
			continue;
		const std::string name = "part" + std::to_string(named.size() + 1);
		// The printer names a bound variable anew in every text, so the
		// definition gets names of its own.
		trefs args;
		subtree_map<node, tref> own;
		size_t k = 0;
		ss << name << "(";
		for (const auto& [typed, v] : vars) {
			std::string arg;
			do arg = "arg" + std::to_string(++k);
			while (taken.contains(arg));
			const size_t type = typed.second;
			ss << (args.empty() ? "" : ", ") << arg;
			// `:bv[1]`
			if (auto type_name = get_ba_type_name<node>(type);
				type && type_name.has_value()) ss << type_name.value();
			args.push_back(tau::get(tau::bf, v));
			own.emplace(v, build_variable<node>(arg, type));
		}
		tref body = rewriter::replace<node>(
			rewriter::replace<node>(n, named), own);
		tau::get(body).print(ss << ") := (") << "). ";
		named.emplace(n,
			build_wff_ref<node>(build_ref<node>(name, args)));
		size[n] = 1 + args.size();
	}
	std::stringstream main;
	tau::get(rewriter::replace<node>(fm, named)).print(main);
	return { ss.str(), main.str() };
}

/** @internal @copydoc tree::to_str @endinternal */
template <NodeType node>
std::string tree<node>::to_str() const {
	auto [definitions, text] = shared_to_str<node>(get());
	return definitions + text;
}

/** @internal @copydoc tree::tree_to_str @endinternal */
template <NodeType node>
std::string tree<node>::tree_to_str() const {
	std::stringstream ss;
	return print_tree(ss), ss.str();
}

/** @internal @copydoc tree::dump_to_str @endinternal */
template <NodeType node>
std::string tree<node>::dump_to_str(bool subtree) const {
	std::stringstream ss;
	return dump(ss, subtree), ss.str();
}

/** @internal @copydoc tree::dump(std::ostream&, bool) const @endinternal */
template <NodeType node>
std::ostream& tree<node>::dump(std::ostream& os, bool subtree) const {
	return dump(os, get(), subtree);
}

/** @internal @copydoc tree::dump(bool) const @endinternal */
template <NodeType node>
const tree<node>& tree<node>::dump(bool subtree) const {
	return dump(std::cout, subtree), *this;
}

/** @internal @copydoc tree::dump(std::ostream&, tref, bool) @endinternal */
template <NodeType node>
std::ostream& tree<node>::dump(std::ostream& os, tref n, bool subtree) {
	const auto& t = get(n);
	t.print(os) << " \t\t " << t.value;
	if (bool print_lcrs_pointers = false;
		print_lcrs_pointers)
	{
		os << " [" << n ;
		if (t.has_right_sibling()) os << " >> " << t.right_sibling();
		if (t.has_child())         os << " __ " << t.left_child();
		os << "] ";
	}
	if (subtree) t.print_in_line(os << " \t#\t");
	return os;
}

//------------------------------------------------------------------------------
// print

// Return the largest n such that "bn" occurs as a variable name (0 when
// none does; max - 1 of int_t when n overflows it); callers derive fresh
// names from id + 1.
template <NodeType node>
int_t get_max_var_name_b_id(tref fm) {
	// Find all occurrences of bn where n is some number in fm
	// and return the maximal such n
	using tau = tree<node>;
	int_t id = 0;
	auto f = [&](tref n) {
		if (tau::get(n).is(tau::variable)) {
			const auto& name = get_var_name<node>(n);
			if (!name.empty() && name[0] == 'b')
				if (auto v = bound_var_id(name.substr(1)))
					id = std::max(id, std::min(*v,
						std::numeric_limits<int_t>::max() - 1));
		}
	};
	pre_order<node>(fm).visit_unique(f);
	return id;
}

/// The decimal number @p s (digits only) without its leading zeros, "0" for
/// zero.
inline std::string decimal_trimmed(const std::string& s) {
	const size_t i = s.find_first_not_of('0');
	return i == std::string::npos ? "0" : s.substr(i);
}

/// The sum of the decimal numbers @p a and @p b (digits only), of any length.
inline std::string decimal_sum(const std::string& a, const std::string& b) {
	std::string r;
	int carry = 0;
	for (size_t i = 0; i < a.size() || i < b.size() || carry; ++i) {
		int d = carry;
		if (i < a.size()) d += a[a.size() - 1 - i] - '0';
		if (i < b.size()) d += b[b.size() - 1 - i] - '0';
		r.push_back(static_cast<char>('0' + d % 10));
		carry = d / 10;
	}
	std::reverse(r.begin(), r.end());
	return decimal_trimmed(r);
}

/// Whether @p s is a variable name the grammar reads back as one name: a
/// letter and digits with charvar on, a letter and letters, digits or `_`
/// with charvar off (parser/tau.tgf, var_name).
inline bool is_readable_var_name(const std::string& s, bool charvar) {
	if (s.empty() || !std::isalpha(static_cast<unsigned char>(s[0]))
		|| s[0] == 'T' || s[0] == 'F') return false;
	for (size_t i = 1; i < s.size(); ++i) {
		const unsigned char c = static_cast<unsigned char>(s[i]);
		if (charvar ? !std::isdigit(c) : !(std::isalnum(c) || c == '_'))
			return false;
	}
	return true;
}

// pretty printer settings
// NOTE: These globals are NOT thread-safe. The tau library assumes single-threaded access.
// Do not call set_highlighting() or set_indenting() concurrently from multiple threads.
/// Syntax-highlight the printed tree (`api::set_highlighting`).
inline bool pretty_printer_highlighting = false;
/// Indent the printed tree by nesting (`api::set_indenting`).
inline bool pretty_printer_indenting    = false;
/// Single-character variables (`api::set_charvar`).
// Without charvar `xy` is one variable, so a conjunction always prints `&`.
inline bool pretty_printer_charvar      = true;
/// Print the type of every variable that is not a stream (`ex b1:bv[1] ...`),
/// so that the text reads back with the types it has: an unsat core handed
/// to a caller. A stream prints its type anyway.
inline bool pretty_printer_all_types   = false;
/// Turns pretty_printer_all_types on for its scope, or off.
struct print_all_types_scope {
	bool saved = pretty_printer_all_types;
	explicit print_all_types_scope(bool on = true) {
		pretty_printer_all_types = on;
	}
	~print_all_types_scope() { pretty_printer_all_types = saved; }
	print_all_types_scope(const print_all_types_scope&) = delete;
	print_all_types_scope& operator=(const print_all_types_scope&) = delete;
};
/// Print the type a read back needs: with pretty_printer_all_types off, an
/// atom or a term printed whole whose text carries no type otherwise prints
/// the type of its first free variable that is not tau (`x:bv[8]^y`), so
/// the text reads back with that type. Only the text shown to the user
/// turns it on (print_read_back_types_scope): to_str is also a sort and
/// dedup key (the atom order of normal_forms_bf, atomless_stable_sort, ...),
/// and those keys stay the untyped text whatever is printed.
inline bool pretty_printer_read_back_types = false;
/// Turns pretty_printer_read_back_types on for its scope.
struct print_read_back_types_scope {
	bool saved = pretty_printer_read_back_types;
	print_read_back_types_scope() { pretty_printer_read_back_types = true; }
	~print_read_back_types_scope() {
		pretty_printer_read_back_types = saved;
	}
	print_read_back_types_scope(const print_read_back_types_scope&)
		= delete;
	print_read_back_types_scope& operator=(
		const print_read_back_types_scope&) = delete;
};

/** @internal @copydoc type_error_text @endinternal */
template <NodeType node>
std::string type_error_text(tref n) {
	std::optional<print_read_back_types_scope> read_back;
	if (arith_overflow_off && tree<node>::get(n).find_top([](tref t) {
		return tree<node>::get(t).value.ext != 0; })) read_back.emplace();
	return truncate_for_message(TAU_TO_STR(n));
}

/** @internal @copydoc with_written_sign_calls @endinternal */
template <NodeType node>
tref with_written_sign_calls(tref n) {
	using tau = tree<node>;
	auto marked = [](tref x) {
		const auto& o = tau::get(x);
		return (o.is(tau::bf_sub) || o.is(tau::bf_max))
			&& o.value.data != 0 && o.children_size() == 2;
	};
	if (!n || !tau::get(n).find_top(marked)) return n;
	use_hooks_guard<node> hooks_off(false);
	auto as_call = [&](tref x) -> tref {
		if (!marked(x)) return x;
		const auto& o = tau::get(x);
		const bool neg = o.is(tau::bf_sub);
		return tau::get_typed(tau::bf_ref, tau::get(tau::ref, trefs{
			tau::get(tau::sym, neg ? "neg" : "abs"),
			tau::get(tau::ref_args, tau::get(tau::ref_arg,
				neg ? o.second() : tau::trim_right_sibling(o.first())))
			}), o.get_ba_type());
	};
	return pre_order<node>(n).apply_unique(as_call);
}

namespace print_syntax {

template <NodeType node>
struct printer : tau_parser_nonterminals {
	using tau = tree<node>;
	using tt = typename tau::tt;
	static const tau& get(tref r) { return tau::get(r); }
	std::ostream& os;
	const tref root;

	printer(std::ostream& os, tref root) : os(os), root(root) {}

// TODO review indenting and syntax highlighting

	std::vector<size_t> hl_path;
	size_t depth = 0;
	char last_written_char = 0;
	bool type_printed = false;
	// The operand of a cast is a typing scope of its own: inference types
	// its variables, 0s and 1s from their own annotations and from nothing
	// around the cast. Inside one (in_cast > 0) they print their type when
	// it is not tau, in every mode: `(bv[2]) 1:bv[1]`, `(bv[16]) x:bv[8]`;
	// printed without it the text does not type.
	size_t in_cast = 0;
	// For each atom (`=`, `<`, ...) being printed, when the text is for the
	// user (pretty_printer_read_back_types) and print-types is off, whether
	// its text still lacks a type: no part of it outside a cast prints one
	// (type_source). Its first free variable that is not tau then
	// prints its type, and inference gives that type to the whole atom:
	// `x != y && y !< x && x !< y` over bv[17] printed without one
	// reads back over tau, where it is satisfiable. Every such atom prints
	// its own annotation: inference types the scope of a quantifier before
	// the formula around it, so one annotation per variable elsewhere comes
	// too late for an atom inside a quantifier.
	// A part of an atom can be such a scope too:
	// - an operand of an operator of the width rule (off_text below): the
	//   rule gives each operand a width of its own, so `x` in
	//   `x>>{ 1 }:bv[4] = z` and in `min(x, (y:bv[3])) < z` takes no type
	//   from the rest of the atom, which takes its own from the operator;
	// - an argument of a predicate, `p(x:sbf)`, and under `overflow off`
	//   one of a function. A call is printed when no definition applies to
	//   it, so nothing but its text can give its types back.
	// The arguments of a function are of the type of the atom that holds the
	// call and are parts of it: the variable that prints the type can stand
	// in the call, `h(x:sbf, y) = y`. Those of a bound function are typed by
	// its binder (in_application), and the parameters in the body of a
	// definition by its head (in_definition): there the type is printed
	// outside the call or not at all.
	struct type_scope {
		// no type is printed yet, and one is needed
		bool needs = false;
		bool operand = false;
		// the calls around it (in_call), and whether the arguments of a
		// call in it are parts of it
		size_t calls = 0;
		bool in_calls = false;
		// no free variable can print the type, so a 0 or 1 does (an
		// operand prints that of a 1 anyway, and a 0 there has no width)
		bool scalar = false;
	};
	std::vector<type_scope> type_scopes;
	// inside the arguments of a call (in_call > 0), and inside those of a
	// bound function (in_application > 0), whose binder types them
	size_t in_call = 0;
	size_t in_application = 0;
	// inside a definition (in_definition > 0), whose head types its parameters
	size_t in_definition = 0;
	// The head of the definition being printed (the left side of `:=`)
	// and whether its parameters are being printed (in_def_head > 0): they
	// print their type as a binder does, since nothing else in the text
	// gives it back: `p(a:bv[1], b, c) := a < b && b < c` printed as
	// `p(a, b, c) := ...` reads back as a predicate over tau.
	tref def_head = nullptr;
	size_t in_def_head = 0;
	// Whether the head's arguments were printed: a call in the body equal
	// to the head is the same node (trees are shared), and is a call.
	bool def_head_done = false;
	// ---- typed widths (`overflow off`) --------------------------------
	// A tree typed under `overflow off` holds the nodes its width rule
	// built, marked exact (`ext`): each arithmetic operator computed at a
	// width where it cannot wrap, its operands zero-extended to that width
	// by casts, a quotient, remainder or right shift cut back to its width
	// by a cast. Read again, the text goes through the rule again, so these
	// casts printed as written ones widen each operator once more:
	// `(bv[9]) x:bv[8]+(bv[9]) y:bv[8]` is a sum of 10 bits, refused beside
	// a side of 9, and under an outer cast one more cast each time `n` runs.
	// The text shown to the user (pretty_printer_read_back_types, and
	// pretty_printer_all_types, the text of a core) prints such a tree as
	// the rule reads it instead:
	// - a cast the rule built is left out where the operand printed alone
	//   gives the width the rule needs, since the rule builds it again
	//   (`x:bv[8]+y:bv[8]` is the sum of 9 bits);
	// - a constant operand, which may be folded from such a cast, prints
	//   at the width that gives the operator its own width when its value
	//   fits there (`{ 200 }:bv[8]+y:bv[8]` for `{ 200 }:bv[9]+...`);
	// - an operator whose operands so printed give it another width than
	//   its own prints under a cast to its own width, which keeps its value
	//   (the rule computes it without wrapping, the cast cuts it as the
	//   tree does): `(bv[9]) ({ 300 }:bv[9]+y:bv[8])`.
	// Each node keeps its value, the text reads back under `overflow off`
	// at the same widths, and `n` of it prints it again. The text used as
	// a sort key (to_str without these modes) is left as it was, and a
	// tree with no exact node (`overflow on`) prints as before.
	// The lowering of signed numbers marks operators of its own in both
	// modes (bv_lowering: the sums, the differences and the shift of the
	// sign in terms), each over operands of its own width. Such an operator
	// computes what the unmarked one does, so under `overflow on` it makes
	// no text of the width rule: `n x:int[8] + {100}:int[8] < 0` printed the
	// constant 28 at the 7 bits that the rule would widen, and the text was
	// refused beside the 8 bits of x.
	static bool rule_mark(tref x) {
		const auto& n = get(x);
		if (n.value.ext == 0) return false;
		if (arith_overflow_off || n.is(bf_cast) || !n.has_child())
			return true;
		for (tref c : n.children())
			if (get(c).get_ba_type() != n.get_ba_type()) return true;
		return false;
	}
	const bool off_text = (pretty_printer_read_back_types
		|| pretty_printer_all_types)
		&& get(root).find_top(rule_mark) != nullptr;
	static constexpr auto type_width = off_width<node>;
	// the type of the term @p b (a bf), or of what it holds
	static size_t bf_type(tref b) {
		const auto& n = get(b);
		size_t ty = n.get_ba_type();
		if ((!ty || is_untyped<node>(ty)) && n.has_child())
			ty = n.first_tree().get_ba_type();
		return ty;
	}
	// How a cast from or to a floating-point type is written. In a typed tree
	// it keeps the bits, and `(T) x` would read back as the conversion of the
	// number, so it is written with bits(x) and frombits(b); over the call of
	// an operation of its own type it is not written at all.
	enum class float_cast { no, hidden, bits, frombits, rebits };
	static float_cast float_cast_of(const tau& c) {
		if (!c.is(bf_cast) || c.value.data == cast_written
			|| c.value.data == cast_partial || !c.has_child())
			return float_cast::no;
		// the family and, of `float[e,p]`, the format
		using reading = std::pair<std::string, float_core::format>;
		auto read = [](size_t type) -> reading {
			tref tree_of = type ? ba_types<node>::type_tree_or_null(type)
				: nullptr;
			if (!tree_of) return { {}, { 0, 0 } };
			const auto& ty = get(tree_of)[0];
			reading of{ ty.get_string(), { 0, 0 } };
			if (of.first == "float" && ty.children_size() == 2)
				of.second = { static_cast<size_t>(ty[0][0].get_num()),
					static_cast<size_t>(ty[1][0].get_num()) };
			return of;
		};
		const reading to = read(c.get_ba_type());
		const bool to_float = to.first == "float";
		if (c.value.data == cast_bits)
			return to_float ? float_cast::frombits : float_cast::bits;
		reading from;
		const auto& operand = c.first_tree();
		if (operand.has_child() && operand[0].is(bf_float_op)) {
			const auto k = float_core::call::unpack(operand[0].value.data);
			using float_core::operation;
			from = k.op == operation::to_unsigned
				? reading{ "bv", { 0, 0 } } : k.op == operation::to_signed
				? reading{ "int", { 0, 0 } } : reading{ "float",
					k.op == operation::convert ? k.to : k.of };
			if (from == to) return float_cast::hidden;
		} else from = read(bf_type(c.first()));
		const bool from_float = from.first == "float";
		return from_float && to_float ? float_cast::rebits
			: from_float ? float_cast::bits
			: to_float ? float_cast::frombits : float_cast::no;
	}
	static bool is_exact_cast(const tau& c) {
		return c.is(bf_cast) && c.value.ext != 0;
	}
	static bool is_exact_op(const tau& c) {
		return c.value.ext
			&& arithmetic_of<tau>(c.get_type()) != arithmetic_op::c_none;
	}
	// Whether the reference @p r is a signed operator written as a call,
	// `neg(x)` or `abs(x)`. No definition types its operand, which is a term
	// of the atom, as those of `-` are.
	static bool is_operator_call(tref r) {
		if (!r || !get(r).is(tau::ref)) return false;
		const auto& c = get(r);
		if (c.children_size() != 2 || !c[0].is(sym) || !c[1].is(ref_args)
			|| c[1].children_size() != 1) return false;
		const std::string name = c[0].get_string();
		return name == "neg" || name == "abs";
	}
	// An annotation supplies the type in its scope. A cast or an operator
	// of the width rule supplies its result type and starts a new scope
	// for its operands. The same boundaries apply when typing a binder.
	static bool annotation(const tau& t) {
		return t.is(ba_constant) || t.is(typed)
			|| (t.is(variable) && t.child_is(io_var));
	}
	bool typed_operation(const tau& t) {
		return t.is(bf_cast) || (off_text && is_exact_op(t))
			|| (arith_overflow_off && t.is(tau::ref) && is_operator_call(t.get()));
	}
	static constexpr auto is_signed = has_signed_reading<node>;
	// An annotation in the count of a signed shift gives no type to
	// the shifted term, and conversely.
	static bool separate_amount(tref ref, const tau& p) {
		return (p.is(bf_shl) || p.is(bf_shr)) && p.children_size() == 2
			&& p.second() == ref && is_signed(bf_type(p.first()));
	}
	// An operand with its own type scope. A count stored at the signed
	// working type prints as a bare number and needs no scope.
	bool is_exact_operand(tref ref, tref parent) {
		if (!parent || !get(ref).is(bf)) return false;
		const auto& p = get(parent);
		if (separate_amount(ref, p)) return !is_signed(bf_type(ref));
		return off_text && is_exact_op(p) && !((p.is(bf_shl) || p.is(bf_shr))
			&& p.children_size() == 2 && p[1].get() == ref);
	}
	// the operand (a bf) of the cast @p c
	static auto cast_operand(const tau& c) -> tref {
		tref r = nullptr;
		for (tref ch : c.children()) if (get(ch).is(bf)) r = ch;
		return r;
	}
	// the operands of the operator @p c whose widths give its width: both,
	// or the shifted term of a shift (its amount adds a number)
	static trefs op_operands(const tau& c) {
		trefs ch = c.get_children();
		if ((c.is(bf_shl) || c.is(bf_shr)) && ch.size() > 1) ch.resize(1);
		return ch;
	}
	// the decimal digits of the constant @p c as it prints (its source or
	// its value), with the sign of a negative one, empty when it is written
	// otherwise (`#b...`): a width is only given to a number written in
	// decimal
	static auto decimal_text(const tau& c) -> std::string {
		std::string s;
		if (tref src = tt(c.get()) | source | tt::ref; src)
			s = get(src).get_string();
		else if (c.data() != 0) {
			std::stringstream ss;
			print_typed_constant(ss, c.get_ba_constant(),
				c.get_ba_type());
			s = ss.str();
		}
		while (!s.empty() && s.front() == ' ') s.erase(0, 1);
		while (!s.empty() && s.back() == ' ') s.pop_back();
		for (size_t i = s.starts_with("-") ? 1 : 0; i < s.size(); ++i)
			if (s[i] < '0' || s[i] > '9') return {};
		return s == "-" ? std::string() : s;
	}
	// Whether @p ref, a child of the operator @p p, is the written amount of a
	// shift of a signed value. The tree gives it the type of that value, but it is
	// the number its bits say and prints as that number, without a
	// type: with one it would read as a signed amount, which is refused.
	static bool is_bare_amount(tref ref, const tau& p) {
		const auto& a = get(ref);
		return (p.is(bf_shl) || p.is(bf_shr)) && p.children_size() == 2
			&& p[1].get() == ref && a.is(bf) && a.has_child()
			&& (a[0].is(ba_constant) || a[0].is(bf_t) || a[0].is(bf_f))
			&& is_signed(a[0].get_ba_type());
	}
	// The text of the constant @p c of such an amount.
	static std::string amount_text(const tau& c) {
		std::string s = c.is(bf_f) ? "0" : c.is(bf_t) ? "-1" : decimal_text(c);
		const auto w = type_width(c.get_ba_type());
		if (s.starts_with("-") && w && *w < 64 && s.size() < 20)
			// (4 over int[3] has the bits of -4)
			s = std::to_string((uint64_t{ 1 } << *w)
				- std::stoull(s.substr(1)));
		else if (tref src = tt(c.get()) | source | tt::ref; s.empty() && src)
			s = get(src).get_string();
		return "{ " + s + " }";
	}
	// The least width a type like @p ty needs to hold the number written
	// @p s: a signed type takes one bit for the sign, but for -2^k, whose
	// magnitude alone has k + 1 bits.
	static auto width_needed(const std::string& s, size_t ty)
		-> std::optional<size_t>
	{
		const bool negative = s.starts_with("-");
		const auto bits = natural_bits::of_numeral(
			negative ? s.substr(1) : s);
		if (!bits) return std::nullopt;
		if (!is_signed(ty)) return negative ? std::nullopt
			: std::optional<size_t>(bits->size());
		return bits->size() + (negative
			&& std::count(bits->begin(), bits->end(), '1') == 1 ? 0 : 1);
	}
	// The constant held by the term @p b printed at the width @p target,
	// narrower than its type, when its value fits: that type. A constant
	// folded from a cast of the rule (`{ 200 }:bv[9]` after `x =
	// {200}:bv[8]`) would widen its operator printed at its own width, and
	// so would a 0 that prints its type (`(bv[4]) (0:bv[4]-z:bv[4])`).
	static auto narrowed_const(tref b, size_t target) -> size_t {
		const auto& n = get(b);
		if (target == 0 || !n.has_child()) return 0;
		const auto& c = n.first_tree();
		if (!c.is(ba_constant) && !c.is(bf_f)) return 0;
		const size_t ty = c.is(bf_f) ? bf_type(b) : c.get_ba_type();
		if (!ty || is_untyped<node>(ty)
			|| !pack_type_has_arith_ops<node>(ty)) return 0;
		const auto w = type_width(ty);
		if (!w || target >= *w) return 0;
		if (!c.is(bf_f)) {
			const std::string s = decimal_text(c);
			if (s.empty()) return 0;
			const auto needed = width_needed(s, ty);
			if (!needed || *needed > target) return 0;
		}
		const auto id = pack_type_with_width<node>(ty,
			static_cast<unsigned short>(target));
		return id ? *id : 0;
	}
	// the written amount of the shift whose amount is the term @p b
	static auto amount_of(tref b) -> std::optional<size_t> {
		const auto& n = get(b);
		if (!n.has_child()) return std::nullopt;
		const auto& c = n.first_tree();
		if (c.is(bf_f)) return 0;
		if (!c.is(ba_constant)) return std::nullopt;
		const std::string s = decimal_text(c);
		if (s.empty()) return std::nullopt;
		const auto bits = natural_bits::of_numeral(s);
		if (!bits) return std::nullopt;
		const auto k = natural_bits::to_size(*bits);
		if (!k || *k > 0xffff) return std::nullopt;
		return k;
	}
	// The type of the text of the term @p b printed where any type that
	// holds its value will do (an operand of an operator of the rule, the
	// operand of a cast), as the rule of `overflow off` reads it; nullopt
	// when not known (a 0 or 1 prints its type or not by its place).
	// Computed by free_type below.
	std::unordered_map<tref, std::optional<size_t>> free_types;
	auto known_free_type(tref b) -> std::optional<size_t> {
		auto it = free_types.find(b);
		return it == free_types.end() ? std::nullopt : it->second;
	}
	// whether every number of the type @p from is one of the type @p to
	static bool holds_all(size_t from, size_t to) {
		const auto f = type_width(from), t = type_width(to);
		if (from == to) return true;
		if (!f || !t) return false;
		if (is_signed(from) == is_signed(to)) return *f <= *t;
		return is_signed(to) && *f < *t;
	}
	// How the exact operator @p c of type @p ty prints its operands: whether
	// their types are known, the type the rule gives it from them (0: none
	// that @p ty is like), and the type each constant operand prints at (0:
	// its own). A constant operand prints at the width that gives the
	// operator its own width when its value fits there:
	// `{ 200 }:bv[8]+y:bv[8]`, `x:bv[4]*{ 3 }:bv[4]`.
	struct op_plan {
		bool known = false;
		size_t type = 0;
		size_t narrowed[2] = { 0, 0 };
	};
	op_plan plan_op(const tau& c, size_t ty) {
		op_plan pl;
		const trefs ch = c.get_children();
		const auto own = type_width(ty);
		if (ch.size() != 2 || !own) return pl;
		const size_t w = *own;
		// the type of width n of the family of ty, when signed is its
		// reading
		auto like = [&](size_t n, bool sgn) -> size_t {
			if (sgn != is_signed(ty) || n > 0xffff) return 0;
			return pack_type_with_width<node>(ty,
				static_cast<unsigned short>(n)).value_or(0);
		};
		std::optional<size_t> ta = known_free_type(ch[0]);
		if (c.is(bf_shl) || c.is(bf_shr)) {
			const auto k = amount_of(ch[1]);
			if (!k) return pl;
			if (c.is(bf_shl) && w > *k) {
				pl.narrowed[0] = narrowed_const(ch[0], w - *k);
				if (pl.narrowed[0]) ta = pl.narrowed[0];
			}
			const auto wa = ta ? type_width(*ta) : std::nullopt;
			if (wa) {
				const auto a = word_type{ *wa, is_signed(*ta) };
				const auto result = exact_width(arithmetic_of<tau>(c.get_type()),
					a, a, *k).result;
				pl.known = true;
				pl.type = like(result.width, result.is_signed);
			}
			return pl;
		}
		std::optional<size_t> tb = known_free_type(ch[1]);
		// the width the operand of type @p t is computed at in this
		// operator: one bit more for an unsigned one in a signed operator
		auto width_in = [&](const std::optional<size_t>& t)
			-> std::optional<size_t>
		{
			const auto n = t ? type_width(*t) : std::nullopt;
			if (!n) return std::nullopt;
			return *n + (is_signed(ty) && !is_signed(*t) ? 1 : 0);
		};
		// A 0 or a 1 prints its type: alone it has no width.
		for (size_t i = 0; i < 2; ++i) {
			const auto& n = get(ch[i]);
			const size_t t = bf_type(ch[i]);
			if (type_width(t) && (n.child_is(bf_f)
				|| (n.child_is(bf_t) && !is_signed(t))))
					pl.narrowed[i] = t;
		}
		if ((c.is(bf_add) || c.is(bf_sub)) && w > 1) {
			for (size_t i = 0; i < 2; ++i)
				if (const size_t t = narrowed_const(ch[i], w - 1))
					pl.narrowed[i] = t;
		} else if (c.is(bf_mul)) {
			// a constant beside an operand that is none
			auto is_const = [](tref x) {
				return get(x).child_is(ba_constant);
			};
			const auto wa = width_in(ta), wb = width_in(tb);
			if (is_const(ch[0]) && !is_const(ch[1]) && wb && w > *wb)
				pl.narrowed[0] = narrowed_const(ch[0], w - *wb);
			if (is_const(ch[1]) && !is_const(ch[0]) && wa && w > *wa)
				pl.narrowed[1] = narrowed_const(ch[1], w - *wa);
		}
		if (pl.narrowed[0]) ta = pl.narrowed[0];
		if (pl.narrowed[1]) tb = pl.narrowed[1];
		const auto na = ta ? type_width(*ta) : std::nullopt;
		const auto nb = tb ? type_width(*tb) : std::nullopt;
		if (!na || !nb) return pl;
		pl.known = true;
		const bool sa = is_signed(*ta), sb = is_signed(*tb);
		// an order needs both sides of one family
		if ((c.is(bf_min) || c.is(bf_max)) && sa != sb) return pl;
		const auto result = exact_width(arithmetic_of<tau>(c.get_type()),
			{ *na, sa }, { *nb, sb }).result;
		pl.type = like(result.width, result.is_signed);
		return pl;
	}
	// the free type of @p b, its operands' computed already
	auto free_type_of(tref b) -> std::optional<size_t> {
		const auto& n = get(b);
		const size_t ty = bf_type(b);
		if (!type_width(ty)) return std::nullopt;
		if (!n.has_child()) return ty;
		const auto& c = n.first_tree();
		// all ones of a signed type prints as the number -1 of its type
		if (c.is(bf_f) || (c.is(bf_t) && !is_signed(ty)))
			return std::nullopt;
		if (is_exact_cast(c)) {
			// left out when its operand fits
			const tref o = cast_operand(c);
			const auto st = o ? known_free_type(o) : std::nullopt;
			return st && holds_all(*st, ty) ? *st : ty;
		}
		if (is_exact_op(c)) {
			// as written when that does not wrap, else under a cast
			const size_t r = plan_op(c, ty).type;
			return r && holds_all(r, ty) ? r : ty;
		}
		return ty;
	}
	// Computed with a stack of its own: a term is as deep as the input
	// writes it.
	auto free_type(tref root) -> std::optional<size_t> {
		std::vector<std::pair<tref, bool>> st{ { root, false } };
		while (!st.empty()) {
			const auto [b, ready] = st.back();
			if (free_types.contains(b)) { st.pop_back(); continue; }
			if (ready) {
				st.pop_back();
				free_types.emplace(b, free_type_of(b));
				continue;
			}
			st.back().second = true;
			const auto& n = get(b);
			if (!n.has_child()) continue;
			const auto& c = n.first_tree();
			trefs deps;
			if (is_exact_cast(c)) {
				if (tref o = cast_operand(c)) deps.push_back(o);
			} else if (is_exact_op(c)) deps = op_operands(c);
			for (tref d : deps)
				if (!free_types.contains(d)) st.push_back({ d, false });
		}
		return known_free_type(root);
	}
	// How each term being printed is printed (off_text): its cast left
	// out or printed, its operator as written, under a cast to its width
	// or as before (a width not known), its constant at a narrower width.
	enum class arith_print : unsigned char { other, cast_out, cast_kept,
		op_written, op_cast, op_as_is, const_narrow };
	struct arith_frame {
		tref ref;
		arith_print how = arith_print::other;
		// op_cast and const_narrow: the type printed
		size_t type = 0;
		// an operator: the types of its constant operands (op_plan)
		size_t narrowed[2] = { 0, 0 };
		// the operands entered so far
		size_t entered = 0;
	};
	// the terms (bf) being printed, innermost last
	std::vector<arith_frame> arith_frames;
	// The frame of the term @p ref (a bf) whose parent is @p parent. A
	// term in a free place (an operand of an operator printed as written
	// or under a cast, but not a shift amount, or the operand of a cast)
	// may print at any width that keeps its value; any other must print
	// at its own width.
	arith_frame arith_frame_of(tref ref, tref parent) {
		bool free_place = false;
		size_t narrowed = 0;
		if (!arith_frames.empty() && parent) {
			arith_frame& up = arith_frames.back();
			const auto& ub = get(up.ref);
			if (ub.has_child() && ub.first() == parent) {
				const size_t i = up.entered++;
				const auto& p = get(parent);
				switch (up.how) {
				case arith_print::cast_out:
				case arith_print::cast_kept: free_place = true; break;
				case arith_print::op_written:
				case arith_print::op_cast:
					free_place = !((p.is(bf_shl) || p.is(bf_shr))
						&& i == 1);
					if (i < 2) narrowed = up.narrowed[i];
					break;
				default: break;
				}
			}
		}
		arith_frame f{ ref };
		const auto& t = get(ref);
		if (!t.has_child()) return f;
		const size_t ty = bf_type(ref);
		// where any type that holds the value will do, else its own
		auto prints = [&](size_t as) {
			return as && (free_place ? holds_all(as, ty) : as == ty); };
		const auto& c = t.first_tree();
		if (narrowed) {
			f.how = arith_print::const_narrow, f.type = narrowed;
		} else if (c.is(bf_cast)) {
			f.how = arith_print::cast_kept;
			if (!is_exact_cast(c)) return f;
			const tref o = cast_operand(c);
			const auto st = o ? free_type(o) : std::nullopt;
			if (st && prints(*st)) f.how = arith_print::cast_out;
		} else if (is_exact_op(c)) {
			for (tref o : op_operands(c)) free_type(o);
			const op_plan pl = type_width(ty) ? plan_op(c, ty) : op_plan{};
			if (!pl.known) f.how = arith_print::op_as_is;
			else {
				f.narrowed[0] = pl.narrowed[0];
				f.narrowed[1] = pl.narrowed[1];
				if (prints(pl.type)) f.how = arith_print::op_written;
				else f.how = arith_print::op_cast, f.type = ty;
			}
		}
		return f;
	}
	// the frame of the term @p ref when it is the one being printed
	auto arith_frame_at(tref ref) -> const arith_frame* {
		if (!off_text || arith_frames.empty()) return nullptr;
		const arith_frame& f = arith_frames.back();
		const auto& b = get(f.ref);
		return b.has_child() && b.first() == ref ? &f : nullptr;
	}
	// Whether the text of the node @p r may end in a type annotation
	// (`x:sbf`, `{ a }:bv[8]`, `s[t]:sbf`): the rightmost path of the
	// node reaches a typed node, a constant or a variable that is printed
	// with a type. A `:` written right after it, as the separator of a
	// conditional, would read as part of that annotation.
	static bool ends_in_type(tref r) {
		while (r) {
			const auto& n = get(r);
			if (n.is(typed)) return true;
			if (n.is(ba_constant) || n.is(bf_t) || n.is(bf_f)
				|| n.is(variable))
			{
				const size_t ty = n.get_ba_type();
				if (ty && !is_untyped<node>(ty)
					&& (n.is(ba_constant) || !is_tau_type<node>(ty)
						|| (n.is(variable) && n.has_child()
							&& get(n.first()).is(io_var)))) return true;
			}
			if (!n.has_child()) return false;
			r = n.get_children().back();
			if (is_bare_amount(r, n)) return false;
		}
		return false;
	}
	// the output position right after the last type, which outlives
	// type_printed: closing a bf_and clears that one
	size_t written = 0, type_end = 0;
	// Keep the suffix that could spell a word across implicit products.
	// At distance k, a set bit means a formula could end just before the
	// last k characters. Thus ySi can split at S, but Si cannot.
	static constexpr std::string_view fallback_word = "fallback";
	static constexpr size_t suffix_size = std::max(fallback_word.size(),
		print_syntax::longest(infix_words));
	static constexpr size_t head_size = std::max(print_syntax::longest(prefix_words),
		print_syntax::longest(print_syntax::expression_commands));
	std::string last_text;
	std::bitset<suffix_size + 1> formula_ends;
	size_t call_end = 0;
	// The text written since the innermost formula (wff) began: its length
	// and its first characters. The grammar reads a formula that starts
	// with `G`, `O`, `H`, `F`, `always`, `sometimes`, `once` or
	// `historically` as that prefix operator, with or without a space
	// after it, so a term written at the start of a formula must not begin
	// with one of these words followed by more of the term: `Gx = 0` and
	// `G1 = 0` read as `always x = 0` and `always 1 = 0`. A whole printed
	// term or command starts a formula too.
	size_t since_wff = 0;
	std::string since_wff_head;
	int_t bound_var_id_offset = get_max_var_name_b_id<node>(root);
	// The printed names of bound variables. A bound variable is named
	// b<id + offset> as before; a name that some free variable or another
	// bound variable already has, which a saturated sum gave
	// (`ex x x != b2147483647` printed `ex b2147483647 b2147483647 != ...`),
	// is moved on to the next free b<n>. A binder named so that it does not
	// read back as one name (`fq1`, made by normalization, reads as f, q1)
	// gets a b<n> too. The names of the free variables are taken first.
	std::unordered_set<std::string> used_names, renamed_binders;
	std::unordered_map<std::string, std::string> bound_names;
	// The name of the variable the quantifier @p c binds, or null when @p c
	// is no quantifier or binds a stream.
	static auto quant_binder(const tau& c) -> const std::string* {
		if (c.child_is(variable) && print_syntax::of(c.get_type()).quantifier()
			&& c[0].child_is(var_name))
				return &c[0][0].get_string();
		return nullptr;
	}
	// The names that the quantifiers around the node being printed bind,
	// innermost last. A variable is bound by the name only inside the body
	// of its quantifier: a functional binder (fex, fall) keeps its written
	// name, which a free variable of another type can share, and the
	// binder's type does not reach that free variable
	// (`x:bv[1] != 0 && (fex x:sbf x) != 0` reads its free x as bv[1]).
	std::vector<std::string> scope_binders;
	static bool in_scope(const std::vector<std::string>& names,
		const std::string& nm)
	{
		return std::find(names.begin(), names.end(), nm) != names.end();
	}
	void collect_names() {
		auto collect_binders = [&](tref n) {
			if (const std::string* nm = quant_binder(tau::get(n));
				nm && !is_bound_var_name(*nm)
				&& !is_readable_var_name(*nm, pretty_printer_charvar))
					renamed_binders.insert(*nm);
		};
		pre_order<node>(root).visit_unique(collect_binders);
		auto collect_free = [&](tref n) {
			const auto& c = tau::get(n);
			if (!c.is(variable) || !c.has_child() || !c[0].is(var_name)) return;
			const std::string& nm = c[0].get_string();
			if (!is_bound_var_name(nm) && !renamed_binders.contains(nm))
				used_names.insert(nm);
		};
		pre_order<node>(root).visit_unique(collect_free);
	}

	// A scope can omit its annotation if some part of it supplies the
	// type. Otherwise prefer a free name to a Boolean end. In print-types
	// mode every non-default name supplies its type, even inside a cast.
	enum class source_of_type { supplied, name, literal };
	source_of_type type_source(tref r, bool calls) {
		auto supply = source_of_type::literal;
		std::vector<std::string> bound;
		if (!pretty_printer_all_types) bound = scope_binders;
		// each node to visit with the number of names of bound in scope
		// at it: the depth first walk keeps the names of the quantifiers
		// on the path to the node in that prefix of bound
		std::vector<std::pair<tref, size_t>> todo{
			{ r, bound.size() } };
		while (!todo.empty()) {
			const auto [m, scope] = todo.back();
			todo.pop_back();
			const auto& n = get(m);
			if (pretty_printer_all_types) {
				const size_t ty = n.get_ba_type();
				if (n.is(ba_constant) || n.is(typed) || (n.is(variable)
					&& ty && !is_untyped<node>(ty) && !is_tau_type<node>(ty)))
						return source_of_type::supplied;
				for (tref c : n.children())
					if (!is_bare_amount(c, n)) todo.emplace_back(c, 0);
				continue;
			}
			bound.resize(scope);
			if (annotation(n) || typed_operation(n))
				return source_of_type::supplied;
			// The operand of neg or abs shares the atom's type only when
			// the width rule is off.
			const bool op = !arith_overflow_off && is_operator_call(m);
			if (op || (calls && n.is(ref_args))) {
				for (tref arg : (op ? n[1] : n).children())
					for (tref c : get(arg).children()) todo.emplace_back(c, scope);
				continue;
			}
			// The binder or the first free application types the function.
			if (n.is(application) && second_order::applied_variable<node>(m))
				return source_of_type::supplied;
			if (n.is(ref_args) || n.is(offsets)) continue;
			if (n.is(variable) && n.has_child()) {
				const auto& c = n[0];
				for (tref ch : n.children())
					if (get(ch).is(typed)) return source_of_type::supplied;
				const size_t ty = n.get_ba_type();
				const bool not_tau = ty && !is_untyped<node>(ty)
					&& !is_tau_type<node>(ty);
				if (not_tau && (c.is(uconst_name) || (c.is(var_name)
					&& in_scope(bound, c.get_string()))))
						return source_of_type::supplied;
				if (not_tau && c.is(var_name)) supply = source_of_type::name;
				continue;
			}
			if (const std::string* nm = quant_binder(n))
				bound.push_back(*nm);
			for (tref c : n.children())
				if ((!n.is(application) || !get(c).is(ref_args))
					&& !separate_amount(c, n))
						todo.push_back({ c, bound.size() });
		}
		return supply;
	}
	void open_type_scope(tref r, bool operand, bool standalone) {
		type_scope s;
		s.operand = operand;
		s.calls = in_call;
		s.in_calls = !in_definition && !arith_overflow_off;
		const auto supply = type_source(r, s.in_calls);
		s.needs = supply != source_of_type::supplied;
		// An argument or a term printed alone needs its own type even
		// when the whole term is a single 0 or 1.
		s.scalar = standalone || (s.in_calls && !operand
			&& supply == source_of_type::literal);
		type_scopes.push_back(s);
	}
	// Whether a type is still to be printed for the scope being printed, and
	// here is a place for it.
	bool scope_needs_type() {
		if (pretty_printer_all_types || type_scopes.empty()
			|| in_cast || in_application) return false;
		const type_scope& s = type_scopes.back();
		return s.needs && (s.in_calls || in_call == s.calls);
	}
	std::string bound_name(const std::string& internal) {
		if (auto it = bound_names.find(internal); it != bound_names.end())
			return it->second;
		std::string digits = "1";
		if (auto bid = bound_var_id(internal)) {
			const int_t id = *bid > std::numeric_limits<int_t>::max()
					- bound_var_id_offset
				? std::numeric_limits<int_t>::max()
				: *bid + bound_var_id_offset;
			digits = std::to_string(id);
		}
		while (used_names.contains("b" + digits))
			digits = decimal_sum(digits, "1");
		used_names.insert("b" + digits);
		return bound_names[internal] = "b" + digits;
	}

	// Whether the body @p body of a quantifier gives its bound variable
	// @p var its type back when the text is read without the binder's
	// annotation. Inference gives a variable one type in its scope, taken
	// from an atom where it stands beside something typed: a `{ ... }`
	// constant, an annotation, a stream, or a cast (of its target type).
	// The operand of a cast is a typing scope of its own, typed before the
	// atom around it: an occurrence of the variable there takes nothing
	// from outside the cast, so the binder needs its annotation
	// (`all b1:bv[1] (bv[2]) b1 = 0 && b1 = i[0]:bv[1]`).
	bool body_types_binder(tref body, tref var) {
		const auto& v = get(var);
		const std::string name = v.has_child() && v[0].is(var_name)
			? v[0].get_string() : std::string();
		if (name.empty()) return false;
		auto is_var = [&](const tau& d) {
			return d.is(variable) && d.has_child() && d[0].is(var_name)
				&& d[0].get_string() == name;
		};
		bool given = false, under_cast = false;
		std::vector<tref> todo{ body };
		while (!todo.empty()) {
			tref n = todo.back();
			todo.pop_back();
			const auto& c = get(n);
			if (!print_syntax::atom(c.get_type())) {
				for (tref ch : c.children()) todo.push_back(ch);
				continue;
			}
			bool has_var = false, typed_part = false;
			std::vector<std::pair<tref, bool>> parts{ { n, false } };
			while (!parts.empty()) {
				auto [m, in_cast] = parts.back();
				parts.pop_back();
				const auto& d = get(m);
				if (is_var(d)) {
					if (in_cast) under_cast = true;
					else has_var = true;
					continue;
				}
				const bool independent = typed_operation(d);
				if (!in_cast && (annotation(d) || independent)) typed_part = true;
				for (tref ch : d.children()) if (!separate_amount(ch, d))
					parts.push_back({ ch, in_cast || independent });
			}
			if (has_var && typed_part) given = true;
		}
		return given && !under_cast;
	}

	void indent() {
		if (!pretty_printer_indenting) return;
		for (size_t i = 0; i < depth; ++i) os << "\t";
	}
	void break_line() {
		if (!pretty_printer_indenting) return;
		os << "\n", indent();
	}
	bool inc_indent(size_t nt) {
		static const std::vector<size_t> indents = {
			wff_sometimes, wff_always, wff_conditional,
			wff_all, wff_ex, wff_imply, wff_equiv
		};
		bool ret = pretty_printer_indenting &&
			find(indents.begin(), indents.end(), nt)
							!= indents.end();
		if (ret) depth++;
		return ret;
	}

	// The colors, not their codes: TC gives a code, or nothing when colors
	// are off, at each print, so a print follows the switch in force.
	using color = idni::term::color;
	inline static const std::map<size_t, color> hl_colors = {
		{ bf,            color::LIGHT_GREEN },
		{ variable,      color::WHITE },
		{ capture,       color::BLUE },
		{ wff_all,       color::MAGENTA },
		{ wff_ex,        color::LIGHT_MAGENTA },

		{ rec_relation,  color::YELLOW },
		{ constraint,    color::LIGHT_MAGENTA },
		{ io_var,        color::WHITE },
		{ ba_constant,   color::LIGHT_CYAN }
	};
	bool syntax_highlight(size_t nt) {
		if (!pretty_printer_highlighting) return false;
		if (auto it = hl_colors.find(nt); it == hl_colors.end())
			return false;
		else return hl_path.push_back(nt), os << TC(it->second), true;
	}

	void emit(std::string_view str) {
		if (str.empty()) return;
		last_written_char = str.back();
		written += str.size();
		formula_ends <<= str.size();
		if (str.size() >= suffix_size)
			last_text = str.substr(str.size() - suffix_size);
		else {
			if (last_text.size() + str.size() > suffix_size)
				last_text.erase(0, last_text.size() + str.size() - suffix_size);
			last_text += str;
		}
		since_wff += str.size();
		if (since_wff_head.size() < head_size)
			since_wff_head += str.substr(0, head_size - since_wff_head.size());
#ifdef PRETTY_PRINTER_LOGGING_ENABLED
		std::cerr << "<" << str << ">";
#endif
		os << str;
	}
	void out(const auto& what) {
		if constexpr (std::is_convertible_v<decltype(what), std::string_view>)
			emit(what);
		else if constexpr (std::is_same_v<decltype(what), const char&>)
			emit({ &what, 1 });
		else {
			std::ostringstream ss;
			ss << what;
			emit(ss.str());
		}
	}

	struct initial_name {
		std::string_view name;
		const tau* call = nullptr;

		// If the entire name is the sign, what remains of until(x)
		// is a term, and what remains of until(p(x)) can be a formula.
		bool operand(bool term) const {
			if (!call || call->children_size() != 2) return false;
			const auto& args = (*call)[1];
			return args.is(ref_args) && args.children_size() == 1
				&& (term || (args[0].child_is(bf) && args[0][0].child_is(bf_ref)));
		}
	};
	static auto leading_name(const tau& c) -> initial_name {
		if (!c.has_child()) return {};
		const auto& f = c[0];
		if (f.is(variable)) {
			// a stream by the name of its base (`Go1` of `Go1[0]`)
			if (f.has_child() && f[0].is(io_var) && f[0].has_child())
				return { f[0][0].get_string() };
			if (!f.child_is(var_name)) return {};
			const std::string& s = f[0].get_string();
			// a bound variable prints as b<digits>
			if (is_bound_var_name(s)) return { "b" };
			return { s };
		}
		if ((f.is(bf_ref) || f.is(wff_ref)) && f.has_child() && f[0].child_is(sym))
			return { f[0][0].get_string(), &f[0] };
		return {};
	}
	// An occurrence inherits the syntax still open around it. A parenthesis
	// ends that context. In particular a shared subtree can be an argument
	// of a predicate in one place and a term of a comparison in another.
	enum class arguments : unsigned char { shared, independent, operands };
	struct context {
		level following = level::none;
		arguments args = arguments::shared;
		bool comma = false, continued = false;
		// How many temporal spellings can split off a formula on each
		// side. A comparison admits all of them, a call can stand alone.
		print_syntax::limit left = 0, right = 0;
		words candidates(bool lhs_call = false, bool rhs_call = false) const {
			return words(infix_words).first(std::min(
				left && !lhs_call ? left : all_words,
				right && !rhs_call ? right : all_words));
		}
	};
	struct position {
		size_t child = 0;
		context syntax;
		bool opens_scope = false, wrapped = false;
		bool indented = false, highlighted = false;
		bool applied = false, step = false;
	};
	std::vector<position> path = std::vector<position>(1);
	// At its right edge a comparison can absorb another factor even
	// under F. At its left edge only a prefix made of variables can join it.
	static bool comparison(tref n, bool left) {
		while (get(n).child_is(wff_always) || (left && get(n).child_is(wff_sometimes)))
			n = get(n)[0].first();
		return get(n).has_child()
			&& print_syntax::of(get(n)[0].get_type()).binding == level::comparison;
	}
	position enter(const tau& t, size_t pnt) {
		context pos = path.back().syntax;
		const auto op = print_syntax::of(pnt);
		if (t.has_right_sibling() || op.binding == level::complement)
			pos.following = op.binding;
		if (op.binding == level::temporal && t.has_right_sibling()) {
			// first U z = 0 can be a comparison. In first U T the T
			// cannot continue a term, nor can a parenthesized formula.
			const auto& rhs = t.right_sibling_tree();
			if (comparison(rhs.get(), false))
				pos.right = print_syntax::competing(op, true);
			if (rhs.has_child() && !print_syntax::atom(rhs[0].get_type())
				&& !rhs.child_is(wff_ref) && !rhs.child_is(wff_always))
					pos.following = level::delimited;
		}
		if (op.binding == level::delimited || pnt == ref_arg) {
			pos.following = level::delimited;
			pos.left = pos.right = 0;
			pos.comma = pnt == ref_arg;
		}
		if (op.binding == level::comparison) {
			if (path.back().child) pos.left = all_words;
			if (t.has_right_sibling()) pos.right = all_words;
		}
		return position{ .syntax = pos };
	}
	// A prefix can start any formula. An infix can start here too if
	// the text already ends in a formula, as in F Up(x).
	bool splits_name(const tau& t, const context& pos) {
		if (t.is(bf) && since_wff) return false;
		const auto h = leading_name(t);
		return splits(h.name, prefix_words, h.call)
			|| (formula_ends[0] && splits(h.name, pos.candidates(), h.operand(pos.right)));
	}
	// The spaces of a binder are compulsory. Close the term if one of
	// them would expose an operator, even in the name of a call.
	static bool split_quantifier(const tau& q, const context& pos) {
		if (!pos.left || q.children_size() != 2) return false;
		if (const auto* name = quant_binder(q);
			pos.right && name && splits(*name, pos.candidates(), true)) return true;
		tref first = q.second();
		while (get(first).has_child()) {
			const auto& op = get(first)[0];
			if (!print_syntax::of(op.get_type()).term() || op.is(bf_cast)
				|| !op.child_is(bf) || !op[0].has_child()
				|| wrap(op[0][0].get_type(), op.get_type())) break;
			first = op.first();
		}
		const auto h = leading_name(get(first));
		const bool predicate = h.call && first == q.second();
		const bool last = !h.call && pos.right && pos.following == level::temporal
			&& first == q.second();
		return (pos.right || predicate)
			&& splits(h.name, pos.candidates(false, predicate), last || h.operand(pos.right));
	}
	// A fallback can take all the text that follows the call. Even first
	// and last can start a term. A temporal sign between two formulas can
	// extend it just as a term operator can (first U x = 0).
	static bool open_fallback(const tau& t, size_t pnt, level following) {
		const auto op = print_syntax::of(pnt);
		if (op.binding == level::none
			|| op.binding == level::delimited || !t.has_child()
			|| !(t[0].is(bf_ref) || t[0].is(wff_ref))
			|| !t[0].has_child()) return false;
		for (tref ch : t[0][0].children()) {
			const auto& fb = get(ch);
			if (!fb.is(fp_fallback)) continue;
			if (following != level::none)
				return op.term() || following == level::temporal
					|| !fb.has_child() || !(fb[0].is(first_sym) || fb[0].is(last_sym));
			// At the end, a looser connective can escape the call
			// and take the surrounding operator as its left operand.
			if (!fb.child_is(wff)) return false;
			tref value = fb.first();
			while (get(value).has_child()) {
				const auto& outer = get(value)[0];
				const auto inner = print_syntax::of(outer.get_type());
				if (!inner.quantifier())
					return inner.binding != level::none && inner.binding < op.binding;
				value = outer.second();
			}
			return false;
		}
		return false;
	}

	// The function of the application being entered: its node has the type of
	// the algebra, which is not the function's, and its binder prints its own.
	tref applied = nullptr, application_of_name = nullptr;
	std::unordered_set<size_t> printed_functions;
	bool needs_function_type(tref v) {
		if (!v) return false;
		const auto& f = get(v);
		return f.child_is(var_name) && f.children_size() == 1
			&& !in_scope(scope_binders, f[0].get_string())
			&& !printed_functions.contains(f[0].get_string_id());
	}
	// The variables that quantifiers bind to functions, with the types that
	// their applications give: the node has the type of the algebra only.
	const bool has_functions = second_order::has_application<node>(root);
	std::unordered_map<tref, std::string> function_binders;
	std::unordered_set<tref> not_printed;
	// The constant of the written amount being entered (is_bare_amount).
	tref bare_amount = nullptr;

	void enter_scopes(tref ref, tref parent, size_t pnt, position& pos) {
		const auto& t = get(ref);
		const size_t nt = t.get_type();
		if (nt == rec_relation) ++in_definition;
		if (nt == tau::ref) {
			pos.syntax.args = arguments::shared;
			if (is_operator_call(ref)) {
				if (arith_overflow_off) pos.syntax.args = arguments::operands;
			} else if (!in_definition && (pnt == wff_ref || arith_overflow_off)
				&& !second_order::is_application<node>(ref))
					pos.syntax.args = arguments::independent;
		}
		// The main term of a specification has no surrounding atom,
		// just like a term printed on its own.
		const bool arg = pnt == ref_arg && nt == bf;
		const bool operand = (arg && pos.syntax.args == arguments::operands)
			|| is_exact_operand(ref, parent);
		const bool standalone = (arg && pos.syntax.args == arguments::independent)
			|| (nt == bf && (!parent || pnt == main || pnt == history_store_cmd));
		pos.opens_scope = pretty_printer_all_types ? print_syntax::atom(nt)
			: pretty_printer_read_back_types
				&& (operand || standalone || print_syntax::atom(nt));
		if (pos.opens_scope) open_type_scope(ref, operand, standalone);
		if (const std::string* nm = quant_binder(t))
			scope_binders.push_back(*nm);
		if (has_functions && (nt == wff_ex || nt == wff_all)) {
			std::string type = second_order::function_type<node>(t.first(),
				t.second());
			if (type.empty()) function_binders.erase(t.first());
			else {
				function_binders[t.first()] = std::move(type);
				// before the types are inferred, that of the algebra
				for (tref c : get(t.first()).children())
					if (get(c).is(typed)) not_printed.insert(c);
			}
		}
		// The head is a reference: bare as written, or wrapped in
		// wff > wff_ref or bf > bf_ref once type inference has run
		// (definitions::head_key); its arguments are those of the ref.
		if (nt == rec_relation) {
			def_head_done = false;
			def_head = t.first();
			while (def_head && !get(def_head).is(tau::ref)
				&& get(def_head).has_child())
					def_head = get(def_head).first();
		}
		if (off_text && nt == bf)
			arith_frames.push_back(arith_frame_of(ref, parent));
		if (nt == bf && parent && is_bare_amount(ref, get(parent)))
			bare_amount = t.first();
	}

	void open_arguments(tref parent, position& pos) {
		// f(x), kept as a call `apply(f, x)`
		// (so_link.h), is written as it was typed
		pos.applied = parent && second_order::is_application<node>(parent);
		if (pos.applied) {
			applied = second_order::applied_variable<node>(parent);
			application_of_name = parent;
			++in_application;
		} else out("(");
		pos.step = parent && get(parent).child_is(sym)
			&& get(parent)[0].get_string()
				== second_order::apply_step;
		// the head of a definition types its
		// parameters itself (in_def_head)
		if (parent && parent == def_head
			&& !def_head_done)
			++in_def_head;
		else if (!is_operator_call(parent)) ++in_call;
	}

	void write_one(const tau& t) {
		// all ones of a type that reads it as a number (-1 in
		// int[n]) prints as that number, never as a bare 1
		if (const size_t ty = t.get_ba_type(); is_signed(ty)) {
			tref type_tree = ba_types<node>::type_tree_or_null(ty);
			const auto top = type_tree
				? node::ba::one(type_tree) : result<std::string>{};
			if (top.has_value()) {
				out("{ "), out(top.value()), out(" }");
				out(tau::get(type_tree));
				type_printed = true;
				type_end = written;
				return;
			}
		}
		out('1');
	}

	void write_constant(tref ref, const tau& t) {
		// A value of type tau that is an expression, a term over
		// literals the operations built, has no source and
		// prints as its term, without braces or type: braces
		// around a term of type tau are a syntax error. The
		// constant `1` or `0` written so is a literal.
		tref src = tt(ref) | source | tt::ref;
		bool expression = false;
		if (!src && is_tau_type<node>(t.get_ba_type()))
			std::visit([&](const auto& v) {
				if constexpr (requires {
					v.term; v.nso_rr; v.is_term_form(); })
					if (v.is_term_form()) {
						const auto& tt0 = tau::get(v.term->get());
						expression = !tt0.child_is(tau::bf_t)
							&& !tt0.child_is(tau::bf_f);
					}
			}, *tau::get(ref).get_ba_constant_shared());
		if (expression) {
			out(*tau::get(ref).get_ba_constant_shared());
			type_end = written;
			return;
		}
		out("{ ");
		if (src) out(tau::get(src).get_string());
		else {
			std::ostringstream value;
			print_typed_constant(value, *tau::get(ref)
				.get_ba_constant_shared(), t.get_ba_type());
			out(value.str());
		}
		out(" }");
		// A constant inference has not typed yet (the body of a
		// stored definition) prints as written: `:untyped` does
		// not read back. An operand of an operator of the
		// width rule may print at the width that gives the
		// operator its own (off_text, op_plan).
		const arith_frame* f = arith_frame_at(ref);
		if (const size_t ty = t.get_ba_type();
			is_untyped<node>(ty)) {}
		else if (f && f->how == arith_print::const_narrow) {
			if (tref ba_type_tree = ba_types<node>::
				type_tree_or_null(f->type); ba_type_tree)
					out(tau::get(ba_type_tree));
		}
		else if (tref ba_type_tree =
			ba_types<node>::type_tree_or_null(ty); ba_type_tree)
				out(tau::get(ba_type_tree));
		else out(std::string("INVALID"));
		type_end = written;
	}

	void open_expression(tref ref, tref parent, size_t pnt, position& pos) {
		const auto& t = get(ref);
		const size_t nt = t.get_type();
		if (!t.has_child()) return;
		auto& syntax = pos.syntax;
		// The width rule can make a cast the outermost operation.
		const size_t op = off_text && nt == bf
			&& arith_frames.back().how == arith_print::op_cast
				? size_t{ bf_cast } : t.first_tree().get_type();
		const size_t index = path[path.size() - 2].child;
		const auto inner = print_syntax::of(op);
		if (nt == wff) {
			// F alone is false. A temporal sign after a comparison
			// can be its last factor instead.
			if (pnt == wff_sometimes) syntax.left = 0;
			if (pnt == wff_sometimes || syntax.left) formula_ends.set(0);
		}
		pos.wrapped = parent && (wrap(op, pnt, index == 1)
			|| splits_name(t, syntax)
			// Close q_vars before a comma can open another argument.
			|| (syntax.comma && inner.quantifier()
				&& t[0].children_size() == 2 && t[0][1].child_is(op))
			|| (inner.term() && inner.quantifier() && split_quantifier(t[0], syntax))
			|| open_fallback(t, pnt, syntax.following)
			// A conditional groups to the right. A type at the end
			// of the then branch can take in its separating colon.
			|| (pnt == wff_conditional && ((index == 0
				&& op == wff_conditional) || (index == 1 && ends_in_type(ref)))));
		const auto outer = print_syntax::of(pnt);
		syntax.continued = !pos.wrapped && op == pnt && inner.quantifier();
		if (outer.quantifier()) {
			// Only the immediate body can continue the binder list.
			out(syntax.continued ? ", " : " ");
			if (outer.term() && syntax.left)
				formula_ends.set(0);
		}
		if (pos.wrapped) {
			out("(");
			if (nt == wff) depth++, break_line();
			syntax.following = level::none;
			syntax.left = syntax.right = 0;
			syntax.comma = false;
		}
		if (nt == wff) since_wff = 0, since_wff_head.clear();
	}

	void open_cast(tref ref, const tau& t) {
		// the target type's children, i.e. the
		// annotation without its leading ':'; a cast of the
		// width rule that the rule builds again prints
		// nothing, but its operand still prints its types
		// (off_text)
		const arith_frame* f = arith_frame_at(ref);
		if (const auto how = float_cast_of(t); how != float_cast::no)
		{
			if (how == float_cast::frombits
				|| how == float_cast::rebits) out("frombits(");
			if (how == float_cast::bits
				|| how == float_cast::rebits) out("bits(");
		} else if (!f || f->how != arith_print::cast_out) {
			out("(");
			if (tref ba_type_tree = ba_types<node>::
				type_tree_or_null(t.get_ba_type());
				ba_type_tree)
				for (tref c : get(ba_type_tree).children())
					out(get(c));
			out(") ");
		}
		++in_cast;
	}

	void open_float(const tau& t) {
		// as it is read back: an operator in parentheses, a
		// conversion as a cast, whose operand is a typing scope of
		// its own, or a call
		using float_core::operation;
		const auto k = float_core::call::unpack(t.value.data);
		switch (k.op) {
		case operation::add: case operation::sub:
		case operation::mul: case operation::div:
			out("("); break;
		case operation::from_unsigned: case operation::from_signed:
			out("((" + float_core::type_name(k.of) + ") ("), ++in_cast;
			break;
		case operation::convert:
			out("((" + float_core::type_name(k.to) + ") ("), ++in_cast;
			break;
		case operation::to_unsigned: case operation::to_signed:
			out(std::string(k.op == operation::to_signed ? "((int["
				: "((bv[") + std::to_string(k.width) + "]) (");
			++in_cast;
			break;
		default:
			out(std::string(float_core::operation_name(k.op)) + "(");
		}
	}

	void write_variable_name(const tau& t, size_t pnt) {
		// Only bound variable names are numbers
		if (is_bound_var_name(t.get_string())
			|| (pnt == variable
				&& renamed_binders.contains(t.get_string())))
		{
			out(bound_name(t.get_string()));
		} else if (pnt == io_var
				&& t.get_string().find('.') != std::string::npos) {
			// A flattened ADT member folds its dotted member path
			// into the io_var's own var_name
			// (adt_flatten_build_flat_var, src/adt/adt_flatten.tmpl.h
			// -- so canonize<node> keeps telling members apart; see
			// adt_stream_component::io_var's comment, io_context.h).
			// Restore the source round-trip form here: print only
			// the base name now (before the offset bracket); the
			// dotted member suffix prints after the bracket closes,
			// in io_var's own on_leave case below -- together
			// rendering `p[t].a`, which re-parses as io_var `p[t]`
			// + member_path `.a` and re-flattens back to this exact
			// tree.
			const std::string& s = t.get_string();
			out(s.substr(0, s.find('.')));
		} else out(t.get_string());
	}

	bool open_type(tref ref, const tau& t) {
		if (adt_is_transformation<node>(ref)) {
			out(t.get_string()); // its name is its text
			path.pop_back(); // skipping the children skips on_leave too
			return false;
		}
		// a type of two numbers prints whole, by its short name
		// when it has one: `f32`, `float[4,4]`. The second child
		// of a function type is its base type, no number.
		if (t.children_size() == 2 && t[1].is(tau_parser::subtype)) {
			const uint64_t e = t[0][0].get_num(),
				p = t[1][0].get_num();
			out(t.get_string() == "float"
				&& float_core::is_format(e, p)
				? float_core::type_name({ static_cast<size_t>(e),
					static_cast<size_t>(p) })
				: t.get_string() + "[" + std::to_string(e) + ","
					+ std::to_string(p) + "]");
			path.pop_back(); // skipping the children skips on_leave too
			return false;
		}
		out(t.get_string());
		// the algebras of a type of functions or operators,
		// `bf<sbf>[2->1]`, `hemi<bv[4],sbf>`
		if (t.child_is(tau_parser::type) || t.children_size() == 2)
			out("<");
		return true;
	}

	void write_leaf(const tau& t, size_t nt) {
		if (tau::is_string_nt(nt)) {
			const std::string& s = t.get_string();
			// `<:_x>` does not read back (a name of an
			// uninterpreted constant starts with a letter):
			// such a constant is a named qlt point `{_x}`
			// (constants_as_symbols), printed as one
			if (nt == uconst_name && s.starts_with(":_"))
				out("{ " + s.substr(1) + " }");
			else if (nt == uconst_name) {
				// A member of a tuple constant (`:c.a`,
				// adt_flatten_build_flat_var) prints as
				// `<:c>.a`, which reads back as that member
				// (adt_flatten_fold_uconst_member).
				const size_t dot = s.find('.', s.find(':'));
				if (dot == std::string::npos) out("<" + s + ">");
				else out("<" + s.substr(0, dot) + ">" + s.substr(dot));
			}
			// the name of a file stream reads back in its call
			else if (nt == file_name) out("file(\"" + s + "\")");
			// printed as its first argument, the function
			else if (nt == sym
				&& second_order::is_application_name(s)) ;
			else if (nt == sym
				&& s == second_order::apply_step) out("hemi");
			// a definition of the body of a constant, renamed
			// apart for the typing of its command, is named as
			// written in what that typing says
			// (tau_body_definition_names)
			else if (nt == sym && tau_stream_typing_in_force
				&& tau_stream_typing_in_force->typing
				&& tau_body_definition_names.contains(s))
					out(tau_body_definition_names.at(s));
			else out(s);
		}
		else if (tau::is_digital_nt(nt)) out(t.data());
		else if (t.is_integer()) out(t.get_integer());
	}

	bool write_prefix(tref ref, tref parent, size_t pnt, position& pos) {
		const auto& t = get(ref);
		const size_t nt = t.get_type();
		switch (nt) {
			case bf_f:              out('0'); break;
			case bf_t:              write_one(t); break;
			case BDD_ID:            out(t.data()); break;
			case wff_f:             out('F'); break;
			case wff_t:             out('T'); break;
			case wff_neg:           out("!"); break;
			case wff_semantic_neg:  out("-"); break;
			case console_sym:       out("console"); break;
			case first_sym:         out("first"); break;
			case last_sym:          out("last"); break;
			case weak_mark:         out("*"); break;
			case fp_fallback:       out(" fallback "); break;
			// wraps
			case ref_args:          open_arguments(parent, pos); break;
			case constraint:
			case subtype:
			case offsets:           out("["); break;
			case offset:            if (pnt == io_var) out("[");
						break;
			case ba_constant:       write_constant(ref, t); break;
			case typed:
				type_printed = true;
				out(":"); break;
			// ADT type declarations (parser/tau.tgf: type_def => "type" __
			// type_name [(__ "of" __ | _ '/' _) type_parents]
			// (__ "is" __ | _ '=' _) type_body; type_body => tuple |
			// type [_ '[' _ subtype _ ']']). Printed canonically as
			// `type Name [of (Parent, ...)] = Body` -- always the
			// "of"/"=" spelling, never "/"/"is", both grammar-legal
			// alternatives for the same production. type_name itself
			// (type_def's own name, or each type_parents entry) needs no
			// case: it's a plain `chars` leaf, already handled by the
			// `is_string_nt` default below. A `tuple` type_body's own
			// `member` (member_name typed) also needs no case: member_name
			// prints via that same default, immediately followed by
			// `typed`'s ":" case above -- e.g. "a:sbf", the same colon
			// convention `typed` prints everywhere else (a variable
			// annotation, an io def, ...), not a space-separated "a: sbf".
			case type_def:          out("type "); break;
			case type_parents:      out(" of ("); break;
			case type_body:         out(" = "); break;
			case tuple:             out("{"); break;
			case bf_and:
				if (type_printed) type_end = written;
				type_printed = false;
				break;
			case stream:
				if (pnt == input_def) out(" := in ");
				else if (pnt == output_def) out(" := out ");
				break;
			case wff:
			case bf:                open_expression(ref, parent, pnt, pos); break;
			case wff_all: case wff_ex: case bf_fall: case bf_fex:
				if (!pos.syntax.continued) out(print_syntax::of(nt).sign);
				break;
			case bf_cast:           open_cast(ref, t); break;
			case bf_min:            out("min("); break;
			case bf_max:            out("max("); break;
			case bf_float_op:
			case bf_float_test:     open_float(t); break;
			case wff_sometimes:     out("F "); break;
			case wff_always:        out("always "); break;

			case rel_history:       out("%-"); break;
			case abs_history:       out("%"); break;
			case dnf_cmd:           out("dnf "); break;
			case cnf_cmd:           out("cnf "); break;
			case pnf_cmd:           out("pnf "); break;
			case nnf_cmd:           out("nnf "); break;
			case mnf_cmd:           out("mnf "); break;
			case onf_cmd:           out("onf "); break;
			case def_print_cmd:
			case def_rr_cmd:
			case def_list_cmd:      out("defs "); break;
			case history_list_cmd:
			case history_print_cmd: out("history "); break;
			case get_cmd:           out("get "); break;
			case set_cmd:           out("set "); break;
			case toggle_cmd:        out("toggle "); break;
			case quit_cmd:          out("quit "); break;
			case version_cmd:       out("version "); break;
			case clear_cmd:         out("clear "); break;
			case help_cmd:          out("help "); break;
			case valid_cmd:         out("valid "); break;
			case sat_cmd:           out("sat "); break;
			case unsat_cmd:         out("unsat "); break;
			case solve_cmd:         out("solve "); break;
			case run_cmd:           out("run "); break;
			case normalize_cmd:     out("normalize "); break;
			case inst_cmd:          out("instantiate "); break;
			case subst_cmd:         out("substitute "); break;
			case inst_group:
			case subst_group:       out("["); break;
			case source: break; // is printed from bf_constant
			case member_name: {
				// Each segment of a member_path is written `.name` (the
				// grammar's own separator); inside a type_def's `tuple`
				// `member` (member_name typed), there is no leading dot.
				if (pnt == member_path) out(".");
				out(t.get_string());
				break;
			}
			case var_name:          write_variable_name(t, pnt); break;
			case tau_parser::type:  return open_type(ref, t);
			// an operator as it was typed, before it is linked
			// (so_link_operators.h)
			case step_op:           out("hemi("); break;
			case gh_op:
			case bf_tuple:          out("("); break;
			case lh_op:             out("{ "); break;
			default:                write_leaf(t, nt);
		}
		return true;
	}

	bool on_enter(tref ref, tref parent) {
		DBG(assert(ref != nullptr);)
		const auto& t = get(ref);
		size_t nt = t.get_type();
		size_t pnt = parent ? get(parent).get_type() : nul;
		// The first child holds the arity, printed after the base on leave.
		if (nt == subtype && pnt == tau_parser::type
			&& get(parent).get_string() == "bf") return false;
		auto& pos = path.emplace_back(enter(t, pnt));
#ifdef PRETTY_PRINTER_LOGGING_ENABLED
		std::cerr << "[" << node::name(nt)
			  << " " << node::name(pnt) << "]";
		// t.print_in_line(std::cerr << "<") << ">";
#endif
		pos.indented = inc_indent(nt);
		enter_scopes(ref, parent, pnt, pos);
		pos.highlighted = syntax_highlight(nt);
		if (ref == bare_amount) {
			out(amount_text(t));
			return true;
		}
		if (!write_prefix(ref, parent, pnt, pos)) return false;
		// an operator of the width rule under a cast to its own width,
		// inside the parenthesis the term may have (off_text)
		if (off_text && nt == bf && arith_frames.back().how
			== arith_print::op_cast)
		{
			out("(");
			if (tref ba_type_tree = ba_types<node>::type_tree_or_null(
				arith_frames.back().type); ba_type_tree)
					for (tref c : get(ba_type_tree).children())
						out(get(c));
			out(") (");
			++in_cast;
		}
		return true;
	}

	// A word can span several factors. A call at its left edge
	// is a formula even without the comparison to its left.
	bool ends_infix(const context& syntax,
		std::string_view next = {}, bool last = false,
		bool call = false) {
		if (formula_ends.none()) return false;
		const auto tail = std::string_view(last_text);
		const auto candidates = syntax.candidates(true, call);
		const bool letter = (last && next.size() == 1) || (next.size() == 2
			&& (next[1] == '0' || next[1] == '1'));
		for (size_t i = 0; i < candidates.size(); ++i) {
			const auto word = candidates[i];
			auto starts = [&](size_t k) {
				return formula_ends[k] && (!syntax.left || i < syntax.left
					|| (call_end && written == call_end + k));
			};
			if (starts(word.size()) && tail.ends_with(word)) return true;
			// The last letter can carry a subscript (unti and l1).
			const auto k = word.size() - 1;
			if (letter && k && starts(k) && tail.size() >= k && print_syntax::joins_word(
				tail.substr(tail.size() - k), next, word, last)) return true;
		}
		return false;
	}

	void separate_factors(tref left, const tau& p, const context& syntax) {
		const auto& t = get(left);
		if (!pretty_printer_charvar) {
			out("&");
			return;
		}
		// bf_and and bf_and_nosep meet at the last factor of
		// the left side and the first factor of the right side.
		tref end = left, start = p[1].get();
		while (get(end).child_is(bf_and)) end = get(end)[0][1].get();
		while (get(start).child_is(bf_and)) start = get(start)[0][0].get();
		const auto& l = get(end);
		const bool bit_alone = get(start).child_is(bf_t)
			|| get(start).child_is(bf_f);
		// A complement follows its operand, so look through it
		// until a parenthesis or the first token.
		bool wrapped_next = wrap(get(start)[0].get_type(), bf_and);
		while (get(start).child_is(bf_neg)) {
			const auto& inner = get(start)[0][0];
			if (wrap(inner[0].get_type(), bf_neg)) {
				wrapped_next = true;
				break;
			}
			start = inner.get();
		}
		const auto& r = get(start);
		const bool after_name = declared_names_detail::in_word(last_written_char);
		const bool bit = r.child_is(bf_t) || r.child_is(bf_f);
		const bool stream = r.child_is(variable) && r[0].has_child()
			&& r[0][0].is(io_var);
		// the member name is part of the variable's name, or a
		// member_path beside it (src/adt/adt_flatten.tmpl.h)
		const bool after_member = after_name && [&l] {
			if (!l.child_is(variable) || !l[0].has_child())
				return false;
			for (tref c : l[0].children())
				if (get(c).is(member_path)) return true;
			const auto& head = l[0][0];
			const auto& name = head.is(io_var) && head.has_child()
				? head[0] : head;
			return (name.is(var_name) || name.is(uconst_name))
				&& name.get_string().find('.')
					!= std::string::npos;
		}();
		const auto h = leading_name(r);
		const auto next = h.name;
		// A word can start, end or straddle this boundary. In
		// x = GU R y = z even the final U has a right operand.
		auto infix = [&] {
			if (!syntax.right && !h.call) return false;
			const bool last = !h.call && !stream && syntax.right
				&& syntax.following == level::temporal && start == p[1].get();
			if ((syntax.left || l.child_is(bf_ref))
				&& splits(next, syntax.candidates(l.child_is(bf_ref), h.call),
					last || h.operand(syntax.right)))
					return true;
			return ends_infix(syntax, h.call || stream ? std::string_view{} : next, last, h.call);
		};
		// a f:B(x) without a separator would apply (a f:B) to x.
		if (l.child_is(bf_cast) || r.child_is(bf_cast)
			|| (r.child_is(bf_ref) && r[0].child_is(application)
				&& needs_function_type(second_order::applied_variable<node>(
					r[0].first())))
			|| infix()
			|| (since_wff == since_wff_head.size()
				&& std::ranges::any_of(prefix_words, [&](auto word) {
					return since_wff_head == word || print_syntax::joins_word(
						since_wff_head, next, word);
				})))
				out("&");
		else if (type_printed || (type_end && type_end == written)
			|| isdigit(static_cast<unsigned char>(last_written_char))
			|| t.child_is(tau::ba_constant)
			|| bit_alone || (after_member && !wrapped_next)
			|| (after_name && (stream || bit
				|| r.child_is(bf_min) || r.child_is(bf_max)
				|| r.child_is(bf_float_op)
				|| r.child_is(bf_ref)))) {
			// Space can complete a quantifier or introduce a
			// fallback after a reference. In either case keep &.
			const bool keyword = (pretty_printer_read_back_types
				&& written == since_wff_head.size()
				&& std::ranges::find(print_syntax::expression_commands,
					since_wff_head) != std::end(print_syntax::expression_commands))
				|| last_text.ends_with("ex")
				|| last_text.ends_with("all")
				|| (call_end && written == call_end + fallback_word.size()
					&& last_text.ends_with(fallback_word));
			out(keyword ? "&" : " ");
		} else if (wrapped_next && last_written_char != '\'')
			out("&"); // no complement is the name of a call
		if (last_written_char != '&') {
			if (l.child_is(bf_ref)) call_end = written;
			if (syntax.left || call_end == written)
				formula_ends.set(0);
		}
	}

	bool on_between(tref left, tref parent) {
		if (parent == nullptr) return true;
		const auto& t = get(left), p = get(parent);
		size_t pnt = p.get_type();
#ifdef PRETTY_PRINTER_LOGGING_ENABLED
		size_t nt = t.get_type();
		std::cerr << "[|" << node::name(nt)
			  << " "  << node::name(pnt) << "] \n";
#endif
		const size_t index = path.back().child++;
		const auto production = print_syntax::of(pnt);
		auto& syntax = path.back().syntax;
		if (!production.sign.empty() && !production.quantifier()) {
			// Like F, T can be a formula where one is expected (x = yU T Sp(x)).
			const bool truth = pnt == wff_trigger && ends_infix(syntax);
			if (production.binding == level::temporal && comparison(left, true))
				syntax.left = print_syntax::competing(production, false);
			out(production.sign);
			if (truth) formula_ends.set(0);
			return true;
		}

		switch (pnt) {
			case bf_and:            separate_factors(left, p, syntax); break;
			case ctn_neq:           out(" != "); break;
			case ctn_eq:            out(" = "); break;
			case ctn_gteq:          out(" >= "); break;
			case ctn_gt:            out(" > "); break;
			case ctn_lteq:          out(" <= "); break;
			case ctn_lt:            out(" < "); break;

			case op_pair:           out(" -> "); break;
			case step_op:
			case bf_tuple:
			case gh_op:             out(", "); break;
			case lh_op:             out(" }:"); break;
			case op_call:           if (p.children_size() < 3
							|| t.is(typed)) out("(");
						break;
			case tau_parser::type:  if (t.is(tau_parser::type)) out(",");
						break;

			case bf_float_op: {
				using float_core::operation;
				const auto op = float_core::call::unpack(p.value.data).op;
				out(op == operation::add ? "+" : op == operation::sub ? "-"
					: op == operation::mul ? "*" : op == operation::div
					? "/" : ", ");
				break;
			}
			case rec_relation:
				// the return type of a function
				if (tref ty = printed_head_type<node>(left, p[1].get()))
					out(get(ty));
				out(" := "); break;
			case ref_args:
				if (path.back().applied && !index) { out("("); break; }
				// @step(p, a, q, b, t) is hemi(p -> a, q -> b)(t)
				if (path.back().step) {
					out(!t.right_sibling_tree().has_right_sibling() ? ")("
						: index % 2 == 0 ? " -> " : ", ");
					break;
				}
				[[fallthrough]];
			case bf_min:
			case bf_max:
			case bf_float_test:
			case offsets:
			case type_parents:      // ", "-separated type_name list
			case tuple:             out(", "); break;
			case shift:             out("-"); break;
			case fwd_shift:         out("+"); break;
			case variable:
			case ba_constant:       break;

			case cli:               out(". "); break;
			case wff_conditional:
				out(index ? " : " : " ? ");
				break;

			case definitions:
			case spec:              out(" "); break;

			// the command symbol prints with the command itself
			case onf_cmd:           if (!t.is(onf_sym)) out(" "); break;
			case set_cmd:           if (!t.is(set_sym)) out(" "); break;
			case inst_cmd:          if (!t.is(inst_sym)) out(" "); break;
			case subst_cmd:         if (!t.is(subst_sym)) out(" "); break;
			// match / replace, match / replace, ...
			case inst_group:
			case subst_group:
				out(index % 2 ? ", " : " / ");
				break;
		};
		return true;
	}

	void close_cast(const tau& t) {
		--in_cast;
		const auto how = float_cast_of(t);
		if (how == float_cast::no || how == float_cast::hidden)
			return;
		out(how == float_cast::rebits ? "))" : ")");
		// a bare `float` is no type to write: its format is given
		// by the position
		if (how != float_cast::bits)
			if (tref type_tree = ba_types<node>::type_tree_or_null(
				t.get_ba_type()); type_tree
				&& get(type_tree)[0].children_size() == 2)
					out(get(type_tree));
	}

	void write_bit_type(tref ref, const tau& t, size_t nt) {
		// (printed with its type already)
		if (t.is(bf_t) && is_signed(t.get_ba_type())) return;
		// a 0 at the width that gives its operator its own
		// (off_text, op_plan)
		if (const arith_frame* f = arith_frame_at(ref);
			f && f->how == arith_print::const_narrow)
		{
			if (tref type_tree = ba_types<node>
				::type_tree_or_null(f->type); type_tree)
					out(get(type_tree)), type_printed = true;
			return;
		}
		// A typed end needs its type inside a cast or if the
		// surrounding scope has no other source for it. A zero
		// operand of the width rule is the number zero.
		const bool scalar_free = scope_needs_type()
			&& (type_scopes.back().scalar
				|| (type_scopes.back().operand && nt == bf_t));
		if (!in_cast && !scalar_free && (!pretty_printer_all_types
			|| (!type_scopes.empty() && !type_scopes.back().needs))) return;
		const size_t ty = t.get_ba_type();
		if (!ty || is_untyped<node>(ty) || is_tau_type<node>(ty))
			return;
		if (tref type_tree = ba_types<node>::type_tree_or_null(ty)) {
			out(get(type_tree));
			type_printed = true;
			if (scalar_free) type_scopes.back().needs = false;
		}
	}

	void write_variable_type(tref ref, tref parent, size_t pnt, const tau& t) {
		if (ref == applied) {
			applied = nullptr;
			if (needs_function_type(ref)) {
				printed_functions.insert(t[0].get_string_id());
				out(":" + second_order::function_type<node>(ref,
					application_of_name));
			}
			return;
		}
		if ((pnt == wff_ex || pnt == wff_all)
			&& function_binders.contains(ref))
		{
			out(":" + function_binders.at(ref));
			type_printed = true;
			return;
		}
		// pretty_printer_all_types: the type of a variable that is
		// not a stream, which inference keeps in the node and not in
		// a `typed` child. The default type, tau, needs none.
		// A time variable (`t` of `o1[t]`, `n` of `f[n]`) is
		// written without one: the grammar has no type there.
		// A binder (`all x:bv[1] ...`) prints its type when its
		// body does not give it back (body_types_binder): without
		// it the text quantifies over tau. `ex b1 b1 != { 1 }:qlt`
		// and `ex b1 b1 = (bv[2]) i[0]:bv[1]` need none.
		const bool binder = print_syntax::of(pnt).quantifier()
			&& !body_types_binder(get(parent)[1].get(), ref);
		// An uninterpreted constant prints its type always: the
		// name and the type together name the constant, and
		// `{ <:c> = 0 }:tau` read back names the tau constant,
		// not the sbf one that was printed.
		const bool constant = t.has_child()
			&& get(t.first()).is(uconst_name);
		// A member of a tuple prints its type in a formula: the
		// annotation that typed it is not in the printed text, and
		// `x.a` read alone is tau. That holds for a flattened member
		// (`x.a` from `x:K`, one name with a dot) and for the same
		// member read back from printed text (`x` and the member
		// path `.a`). A member printed alone, the name of a
		// solution, needs none (one shown as a term prints it as
		// any variable alone does).
		const bool alone = ref == root || (get(root).is(bf)
			&& get(root).children_size() == 1
			&& get(root).first() == ref);
		bool has_path = false;
		for (tref c : t.children())
			if (get(c).is(member_path)) has_path = true;
		const bool member = !alone && t.has_child()
			&& get(t.first()).is(var_name)
			&& (has_path || get(t.first()).get_string().find('.')
				!= std::string::npos);
		// The first free variable of an atom that prints no type
		// otherwise (type_scopes), outside a cast.
		const bool atom_free = scope_needs_type()
			&& t.has_child() && get(t.first()).is(var_name)
			&& !in_scope(scope_binders,
				get(t.first()).get_string());
		// A parameter in the head of a definition (in_def_head),
		// outside a call in it.
		const bool head_param = in_def_head && !in_call;
		if (!(pretty_printer_all_types || in_cast || binder
			|| constant || member || atom_free || head_param)
			|| !t.has_child()
			|| get(t.first()).is(io_var) || pnt == offset
			|| pnt == offsets || pnt == shift
			|| pnt == fwd_shift) return;
		bool annotated = false;
		for (tref c : t.children())
			if (get(c).is(typed)) annotated = true;
		const size_t ty = t.get_ba_type();
		if (annotated || !ty || is_untyped<node>(ty)
			|| is_tau_type<node>(ty)) return;
		if (tref type_tree = ba_types<node>::type_tree_or_null(ty)) {
			out(get(type_tree));
			type_printed = true;
			if (atom_free) type_scopes.back().needs = false;
		}
	}

	void finish_stream(const tau& t, tref parent) {
		// Counterpart to the var_name case in on_enter above: print
		// the dotted member suffix (if any) now that the offset
		// bracket has closed -- a flattened member's var_name
		// printed only its base name earlier (e.g. "p" out of
		// "p.a"), so print the rest here (".a"), together
		// rendering `p[t].a` / `l[t-1].p.x`.
		const std::string& full = get(t.first()).get_string();
		if (auto dot = full.find('.'); dot != std::string::npos)
			out(full.substr(dot));
		// Print type information if present. Guarded against
		// "untyped": pre-inference (the syntactic `typed` child, if
		// any, not yet stripped), the variable's own `ba_type`
		// field is still its default/untyped value, and printing
		// it unconditionally would double-annotate any io_var
		// occurrence that carries a syntactic `typed` child (which
		// prints separately below, via `case typed:`) -- e.g. a
		// flattened ADT member (always explicitly typed by
		// adt_flatten_build_flat_var) or a user writing
		// `p[t]:sbf = 0` and printing pre-inference.
		if (parent && !is_untyped<node>(tau::get(parent).get_ba_type())) {
			if (tref ba_type_tree = ba_types<node>::type_tree_or_null(
				tau::get(parent).get_ba_type()); ba_type_tree)
					out(tau::get(ba_type_tree));
			else out(std::string("INVALID"));
			type_printed = true;
		}
	}

	void write_suffix(tref ref, tref parent, size_t pnt, const position& pos) {
		const auto& t = get(ref);
		const size_t nt = t.get_type();
		switch (nt) {
			case bf_cast:           close_cast(t); break;
			case bf_neg:            out("'"); break;
			case main:
			case input_def:
			case output_def:
			case rec_relation:	out("."); break;
			// a type_def among a spec's definitions ends with '.'
			// like every other definition; a standalone one (the
			// `type` command, whose echo has no parent or sits
			// under def_type_cmd) stays unterminated
			case type_def:		if (pnt != nul && pnt != def_type_cmd)
							out(".");
						break;
			case constraint:
			case offsets:
			case subtype:           out("]"); break;
			case inst_group:
			case subst_group:       out("]"); break;
			case type_parents:      out(")"); break;
			case tuple:             out("}"); break;
			case offset:            if (pnt == io_var) out("]");
						break;
			case tau_parser::type:
				if (t.has_child() && get(t.get_children().back())
					.is(tau_parser::type)) out(">");
				if (t.child_is(subtype) && t.get_string() == "bf")
					out(second_order::function_arity(t[0][0].get_num()));
				break;
			case step_op:
			case bf_tuple:
			case op_call:           out(")"); break;
			case gh_op:             out("):gh"); break;
			case op_comp:           out("'"); break;
			case ref_args:          out(")");
						if (pos.applied) --in_application;
						if (parent && parent == def_head
							&& in_def_head)
						{
							--in_def_head;
							def_head_done = true;
						}
						else if (!is_operator_call(parent)) --in_call;
						break;
			case bf_min:
			case bf_float_op: {
				using float_core::operation;
				const auto op = float_core::call::unpack(t.value.data).op;
				const bool cast = op == operation::from_unsigned
					|| op == operation::from_signed
					|| op == operation::convert
					|| op == operation::to_unsigned
					|| op == operation::to_signed;
				if (cast) --in_cast;
				out(cast ? "))" : ")");
				break;
			}
			case bf_float_test:
			case bf_max:            out(")"); break;
			case bf_f:
			case bf_t:              write_bit_type(ref, t, nt); break;
			case variable:          write_variable_type(ref, parent, pnt, t); break;
			case io_var:            finish_stream(t, parent); break;
			case bf_and:
				if (type_printed) type_end = written;
				type_printed = false;
				break;
			case bf:
			case wff:
				if (pos.wrapped) {
					out(")");
					if (static_cast<node::type>(nt) == wff)
							depth--, break_line();
				}
				break;
		}
	}

	void on_leave(tref ref, tref parent) {
		const auto& t = get(ref);
		size_t nt = t.get_type(),
			pnt = parent ? get(parent).get_type() : nul;
#ifdef PRETTY_PRINTER_LOGGING_ENABLED
		std::cerr << "\n\t[/" << node::name(nt)
			  << " "      << node::name(pnt) << "]";
#endif
		const auto pos = path.back();
		path.pop_back();
		if (nt == rec_relation) --in_definition;
		if (pos.opens_scope) type_scopes.pop_back();
		if (quant_binder(t)) scope_binders.pop_back();
		if (off_text && nt == bf) {
			if (arith_frames.back().how == arith_print::op_cast)
				out(")"), --in_cast;
			arith_frames.pop_back();
		}
		// A count printed as a number needs no trailing type, even in a cast.
		if (ref == bare_amount) bare_amount = nullptr;
		else write_suffix(ref, parent, pnt, pos);
		if (pos.highlighted) {
			hl_path.pop_back(), os << TC.CLEAR();
			if (hl_path.size()) os << TC(hl_colors.at(hl_path.back()));
		}
		if (pos.indented) --depth;
	}
};

} // namespace print_syntax

/** @internal @copydoc tree::print @endinternal */
template <NodeType node>
std::ostream& tree<node>::print(std::ostream& os, bool as_is) const {
	if (!as_is && (pretty_printer_read_back_types || pretty_printer_all_types))
		return get(with_written_sign_calls<node>(pack_raise_readings<node>(
			this->get()))).print(os, true);

	print_syntax::printer<node> p(os, get());
	p.collect_names();
	auto enter = [&](tref r, tref parent) { return p.on_enter(r, parent); };
	auto printed = [&](tref r) { return !p.not_printed.contains(r); };
	auto between = [&](tref r, tref parent) { return p.on_between(r, parent); };
	auto leave = [&](tref r, tref parent) { p.on_leave(r, parent); };
	pre_order<node>(get()).visit(enter, printed, leave, between);
	return os;
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__TAU_TREE_PRINTERS_TMPL_H__
