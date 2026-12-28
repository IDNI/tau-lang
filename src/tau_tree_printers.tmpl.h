// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__TAU_TREE_PRINTERS_TMPL_H__
#define __IDNI__TAU__TAU_TREE_PRINTERS_TMPL_H__

#include "declared_names.h"
#include "rounding_mode.h"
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
		case bf_interval:
		case ctn_lteq: case bf_lteq: return { level::comparison, " <= " };
		case ctn_eq:   case bf_eq:   return { level::comparison, " = " };
		case ctn_neq:  case bf_neq:  return { level::comparison, " != " };
		case bf_nlteq:         return { level::comparison, " !<= " };
		case ctn_gt:   case bf_gt:   return { level::comparison, " > " };
		case bf_ngt:           return { level::comparison, " !> " };
		case ctn_gteq: case bf_gteq: return { level::comparison, " >= " };
		case bf_ngteq:         return { level::comparison, " !>= " };
		case ctn_lt:   case bf_lt:   return { level::comparison, " < " };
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
			if (declared_names_detail::letter(rest.front())) return true;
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
		// Include the nodes useful when tracing overload resolution.
		switch (nt) {
			case tau::ba_constant: case tau::variable: case tau::bf:
			case tau::bf_min: case tau::bf_max: case tau::bf_float_op:
			case tau::bf_f: case tau::bf_t: case tau::input_def:
			case tau::output_def: case tau::io_var_name: case tau::fp_fallback:
			case tau::ref: case tau::bf_ref: case tau::wff_ref:
			case tau::ref_args: case tau::ref_arg: case tau::offset: return true;
		}
		const auto op = print_syntax::of(nt);
		return inference_atom<node>(nt) || (op.term() && !op.quantifier());
	};
	if (n.term == 0 && n.ba_type == tau_type_id<node>()
		&& n.nt == tau_parser::ref)
		os << LOG_WARNING_COLOR << "?" << TC.CLEAR();
	if (n.data) os << "[" << n.data << "]";
	if (is_typeable(n.nt)) os << " " << LOG_BA_TYPE(n.ba_type);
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

	auto remaps = [&](const char* title, const auto& names) {
		if (names.empty()) return;
		os << title;
		for (const auto& [name, _] : names) os << " " << name;
		os << "\n";
	};
	remaps("Input remaps: ", ctx.input_remaps);
	remaps("Output remaps:", ctx.output_remaps);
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
		const bool top = bool(tt(constant) | tau::bf_t);
		if (!top && !(tt(constant) | tau::bf_f))
			return r.with_assert_check_value(false);
		const tref ty = get_ba_type_tree<node>(type);
		TAU_TRY(auto text, top ? node::ba::one(ty) : node::ba::zero(ty));
		ss << text;
		return r.with_assert_check_value(true);
	}

	// A bare 1 can mean all bits set (bv) or the number one (int[n]).
	// Prefer a distinct typed spelling, then the algebra's input format.
	const auto c = value | tt::ba_constant;
	std::ostringstream typed, plain;
	plain << c;
	if (pack_print_typed_constant<node>(typed, c, type)
		&& typed.view() != plain.view()) ss << typed.view();
	else std::visit([&](const auto& a) {
		using BA = std::decay_t<decltype(a)>;
		if constexpr (ba_has_print_value<node, BA>)
			ba_descriptor<BA, node>::print_value(ss, a);
		else ss << c;
	}, c);
	return r.with_assert_check_value(true);
}

// A direct child, with its siblings intact. An annotation or fallback
// inside an argument belongs to that argument.
template <NodeType node>
tref syntax_child(const tree<node>& t, size_t nt) {
	for (tref c : t.children()) if (tree<node>::get(c).is(nt)) return c;
	return nullptr;
}

// Restore the return type inference took off the head: without it the
// definition reads back as a function of the default type, tau. Even a function
// of type tau needs it when its body could be read as a predicate call.
template <NodeType node>
tref printed_head_type(tref head, tref body) {
	using tau = tree<node>;
	const auto& h = tau::get(head);
	if (!h.is(tau::bf) || !h.child_is(tau::bf_ref)) return nullptr;
	// the grammar has the annotation before a fallback
	if (syntax_child(h[0][0], tau::fp_fallback)) return nullptr;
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

namespace print_syntax {

template <typename T>
std::string render(const T& value, std::ostream& (*write)(std::ostream&, const std::type_identity_t<T>&)) {
	std::stringstream ss;
	write(ss, value);
	return ss.str();
}

} // namespace print_syntax

template <NodeType node>
std::string to_str(const rewriter::rule& r) { return print_syntax::render(r, print<node>); }
template <NodeType node>
std::string to_str(const rewriter::rules& rs) { return print_syntax::render(rs, print<node>); }
template <NodeType node>
std::string to_str(const rr<node>& r) { return print_syntax::render(r, print<node>); }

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

template <NodeType node>
std::string dump_to_str(const rewriter::rule& r) { return print_syntax::render(r, dump<node>); }
template <NodeType node>
std::string dump_to_str(const rewriter::rules& rs) { return print_syntax::render(rs, dump<node>); }
template <NodeType node>
std::string dump_to_str(const rr<node>& r) { return print_syntax::render(r, dump<node>); }

/** @internal @copydoc tree::print_tree @endinternal */
template <NodeType node>
std::ostream& tree<node>::print_tree(std::ostream& os, size_t s) const {
	for (size_t i = 0; i < s; i++) os << "\t";
	os << this->value;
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
		tau::get(fm).print(plain);
		// a stream that finds no memory notes it and drops the rest
		if (!plain) throw std::bad_alloc();
		return { std::string(), plain.str() };
	}
	// The same part can have different right siblings. Count its uses
	// before deciding which parts to name, children before parents.
	auto alone = [](tref n) { return tau::trim_right_sibling(n); };
	struct part {
		size_t uses = 0, size = 1;
		std::map<std::pair<std::string, size_t>, tref> variables;
	};
	std::unordered_map<tref, part> parts;
	std::vector<tref> order;
	const tref root = alone(fm);
	std::vector<std::pair<tref, bool>> open{ { root, false } };
	while (!open.empty()) {
		auto [n, parts_done] = open.back();
		open.pop_back();
		if (parts_done) { order.push_back(n); continue; }
		if (parts[n].uses++) continue;
		open.emplace_back(n, true);
		for (tref c : tau::get(n).children())
			open.emplace_back(alone(c), false);
	}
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
		auto& p = parts.at(n);
		auto& vars = p.variables;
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
			const auto& child = parts.at(alone(with_next));
			// a count past this says no more, and must not run over
			p.size = std::min<size_t>(p.size + child.size, 1000000);
			if (!stream) vars.insert(child.variables.begin(), child.variables.end());
		}
		if (is_logical_or_functional_quant<node>(n))
			vars.erase(key(t.first()));
		// a short part is written where it stands
		if (n == root || !t.is(tau::wff) || p.uses < 2 || p.size < 40)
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
			// one letter and digits, which every setting of `charvar`
			// reads as one name
			do arg = "a" + std::to_string(++k);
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
		p.size = 1 + args.size();
	}
	std::stringstream main;
	tau::get(rewriter::replace<node>(fm, named)).print(main);
	if (!ss || !main) throw std::bad_alloc();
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
	if (subtree) t.print_in_line(os << " \t#\t");
	return os;
}

//------------------------------------------------------------------------------
// print

/// Whether @p s is a variable name the grammar reads back as one name: a
/// letter and digits with charvar on, a letter and letters, digits or `_`
/// with charvar off (parser/tau.tgf, var_name).
inline bool is_readable_var_name(const std::string& s, bool charvar) {
	using namespace declared_names_detail;
	if (s.empty() || !letter(s[0]) || s[0] == 'T' || s[0] == 'F') return false;
	for (size_t i = 1; i < s.size(); ++i)
		if (charvar ? !std::isdigit(static_cast<unsigned char>(s[i])) : !in_word(s[i]))
			return false;
	return true;
}

// pretty printer settings
// NOTE: These globals are NOT thread-safe. The tau library assumes single-threaded access.
// Do not call set_highlighting() or set_indenting() concurrently from multiple threads.
/// Syntax-highlight the printed tree (`api::set_highlighting`).
inline bool pretty_printer_highlighting = false;
/// Indent the printed tree by nesting (`api::set_indenting`).
inline bool pretty_printer_indenting    = false;
/// Print the type of every variable that is not a stream (`ex b1:bv[1] ...`),
/// so that the text reads back with the types it has: an unsat core handed
/// to a caller. A stream prints its type anyway.
inline bool pretty_printer_all_types   = false;
/// Turns pretty_printer_all_types on for its scope, or off.
struct print_all_types_scope : scoped_value<bool> {
	explicit print_all_types_scope(bool on = true)
		: scoped_value(pretty_printer_all_types, on) {}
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
struct print_read_back_types_scope : scoped_value<bool> {
	print_read_back_types_scope()
		: scoped_value(pretty_printer_read_back_types, true) {}
};
/// Whether what is printed can be typed again, and is no key.
inline bool print_reads_back() {
	return pretty_printer_all_types || pretty_printer_read_back_types; }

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

// @p n with the value 0 or 1 in place of the function 0 or 1 at an argument: `1(x)`
// is no text that can be typed. The tree keeps the argument, with its types and its
// reads, until resolve_values. An argument that reads a step before can have no value
// at the first steps, nor has its comparison then: it is written, as `(x):gh(1)`.
template <NodeType node>
tref with_functions_0_and_1_as_values(tref n) {
	using tau = tree<node>;
	auto value = [](tref x) -> tref {
		const auto& t = tau::get(x);
		if (!t.is(tau::bf) || !t.child_is(tau::bf_ref)) return nullptr;
		const tref call = t[0].first();
		if (!second_order::is_application<node>(call)
			|| tau::get(call)[0].get_string() != second_order::apply_value)
				return nullptr;
		trefs args = second_order::call_arguments<node>(call);
		const auto& f = tau::get(args[0]);
		const tref v = f.child_is(tau::bf_t) ? tau::_1(t.get_ba_type())
			: f.child_is(tau::bf_f) ? tau::_0(t.get_ba_type()) : nullptr;
		if (!v || !t.find_top([](tref r) { return is_child<node, tau::io_var>(r)
			&& get_io_var_shift<node>(r) > 0; })) return v;
		args.erase(args.begin());
		return tau::get_typed(tau::bf, tau::get(tau::op_call,
			tau::get(tau::gh_op, args), v), t.get_ba_type());
	};
	if (!tau::get(n).find_top([&value](tref x) { return value(x) != nullptr; })) return n;
	use_hooks_guard<node> hooks_off(false);
	auto put_in = [&value](tref x) {
		const tref v = value(x);
		return v ? v : x;
	};
	return pre_order<node>(n).apply_unique(put_in);
}

namespace print_syntax {

// The walk opens each scope on entry and closes it on leave. write
// gives the spelling before, between and after the children together.
// What a node needs from around it is kept in stacks: the syntax it stands in
// (path), the types still to be written (type_scopes), the widths of
// `overflow off` (arith_frames) and the names bound (scope_binders).
template <NodeType node>
struct printer : tau_parser_nonterminals {
	using tau = tree<node>;
	static const tau& get(tref r) { return tau::get(r); }
	std::ostream& os;
	const tref root;

	printer(std::ostream& os, tref root) : os(os), root(root), path(1) { collect_names(); }

	using color = idni::term::color;
	// Numbers of colors: the type color is an enum without a name of its own,
	// and GCC takes no member of such a type.
	std::vector<int> hl_path;
	size_t depth = 0;
	bool type_printed = false;
	// Cast operands infer their own types. Other independent scopes are
	// atoms, exact operands and arguments without a definition to type them.
	size_t in_cast = 0;
	struct type_scope {
		// The calls around it and whether a nested call shares this scope.
		size_t calls;
		bool in_calls;
		bool needs, operand; // still needs a type, and is an exact operand
		// no free variable can print the type, so a 0 or 1 does (an
		// operand prints that of a 1 anyway, and a 0 there has no width)
		bool scalar;
	};
	std::vector<type_scope> type_scopes;
	// How deep the node is in the arguments of a call, in those of a bound
	// function (its binder types them), in a definition (its head types the
	// parameters) and in that head, where they print their types.
	size_t in_call = 0, in_application = 0, in_definition = 0, in_def_head = 0;
	tref def_head = nullptr;

	bool off_text = false, has_functions = false;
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
	struct float_cast {
		bool bits = false, frombits = false, hidden = false;
	};
	static float_cast float_cast_of(const tau& c) {
		if (c.value.data == cast_written || c.value.data == cast_partial || !c.has_child())
			return {};
		// the family and, of `float[e,p]`, the format
		using reading = std::pair<std::string_view, float_core::format>;
		auto read = [](size_t type) -> reading {
			tref tree_of = type ? ba_types<node>::type_tree_or_null(type) : nullptr;
			if (!tree_of) return {};
			const auto& ty = get(tree_of)[0];
			reading of{ ty.get_string(), { 0, 0 } };
			if (of.first == "float" && ty.children_size() == 2)
				of.second = { static_cast<size_t>(ty[0][0].get_num()),
					static_cast<size_t>(ty[1][0].get_num()) };
			return of;
		};
		const reading to = read(c.get_ba_type());
		const bool to_float = to.first == "float";
		if (c.value.data == cast_bits) return { .bits = !to_float, .frombits = to_float };
		reading from;
		const auto& operand = c.first_tree();
		if (operand.child_is(bf_float_op)) {
			const auto k = float_core::call::unpack(operand[0].value.data);
			using float_core::operation;
			from = k.op == operation::to_unsigned
				? reading{ "bv", { 0, 0 } } : k.op == operation::to_signed
				? reading{ "int", { 0, 0 } } : reading{ "float",
					k.op == operation::convert ? k.to : k.of };
			if (from == to) return { .hidden = true };
		} else from = read(bf_type(c.first()));
		return { .bits = from.first == "float", .frombits = to_float };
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
		const std::string& name = c[0].get_string();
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
	static bool is_shift(const tau& p) { return p.is(bf_shl) || p.is(bf_shr); }
	static bool shift_count(tref ref, const tau& p) {
		return is_shift(p) && p.children_size() == 2 && p.second() == ref;
	}
	// The count of a signed shift cannot type the shifted term.
	static bool separate_amount(tref ref, const tau& p) {
		return shift_count(ref, p) && is_signed(bf_type(p.first()));
	}
	// the operand (a bf) of the cast @p c
	static auto cast_operand(const tau& c) -> tref {
		tref r = nullptr;
		for (tref ch : c.children()) if (get(ch).is(bf)) r = ch;
		return r;
	}
	// Widths apply only to decimal spellings. Keep a leading minus.
	static std::string decimal_text(const tau& c) {
		auto decimal = [](std::string_view text) -> std::string {
			const auto [s, base] = natural_bits::numeral_digits(text);
			if (base != 10 || s == "-") return {};
			for (size_t i = s.starts_with('-') ? 1 : 0; i < s.size(); ++i)
				if (!declared_names_detail::digit(s[i])) return {};
			return std::string(s);
		};
		if (tref src = syntax_child(c, source)) return decimal(get(src).get_string());
		if (!c.data()) return {};
		std::stringstream ss;
		print_typed_constant(ss, c.get_ba_constant(), c.get_ba_type());
		return decimal(ss.view());
	}
	// Whether @p ref, a child of the operator @p p, is the written amount of a
	// shift of a signed value. The tree gives it the type of that value, but it is
	// the number its bits say and prints as that number, without a
	// type: with one it would read as a signed amount, which is refused.
	static bool is_bare_amount(tref ref, const tau& p) {
		const auto& a = get(ref);
		return shift_count(ref, p) && a.is(bf) && a.has_child()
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
		else if (s.empty())
			if (tref src = syntax_child(c, source)) s = get(src).get_string();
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
		if (!off_arith_type<node>(ty)) return 0;
		const auto w = type_width(ty);
		if (!w || target >= *w) return 0;
		if (!c.is(bf_f)) {
			const auto needed = width_needed(decimal_text(c), ty);
			if (!needed || *needed > target) return 0;
		}
		return pack_type_with_width<node>(ty,
			static_cast<unsigned short>(target)).value_or(0);
	}
	// As in inference, read only a machine word. Only a printed decimal
	// or a bare zero can supply the shift count here.
	static std::optional<size_t> amount_of(tref b) {
		const auto& n = get(b);
		if (n.child_is(bf_f)) return 0;
		if (!n.child_is(ba_constant)) return std::nullopt;
		const auto k = off_detail::numeral(decimal_text(n[0]));
		return k && *k <= 0xffff ? k : std::nullopt;
	}
	// In a free position any width preserving the value will do. Cache
	// only the type of that spelling (0 if unknown), never a decision
	// about a particular occurrence of a shared term.
	std::unordered_map<tref, size_t> free_types;
	struct arith_frame {
		tref op = nullptr; // first child of the bf
		size_t literal = 0, cast_to = 0;
		size_t narrowed[2]{};
		unsigned char entered = 0;
		bool free_operands = false, omit_cast = false;
	};
	std::vector<arith_frame> arith_frames;
	// whether every number of the type @p from is one of the type @p to
	static bool holds_all(size_t from, size_t to) {
		if (from == to) return true;
		const auto f = type_width(from), t = type_width(to);
		if (!f || !t) return false;
		if (is_signed(from) == is_signed(to)) return *f <= *t;
		return is_signed(to) && *f < *t;
	}
	// A constant prints at the width that gives the operator its own
	// width if it fits there: `{ 200 }:bv[8]+y:bv[8]`, `x:bv[4]*{ 3 }:bv[4]`.
	// Once both widths are known, even a result outside this type family
	// (return 0) lets us print those operands and cast the result.
	size_t plan_op(const tau& c, size_t ty, size_t w, arith_frame& f) {
		if (c.children_size() != 2) return 0;
		const tref ch[] = { c.first(), c.second() };
		const auto op = arithmetic_of<tau>(c.get_type());
		const bool shift = is_shift(c);
		const auto count = shift ? amount_of(ch[1]) : std::optional<size_t>(0);
		if (!count) return 0;
		const size_t operands = shift ? 1 : 2;
		for (size_t i = 0; i < operands; ++i) {
			const auto& n = get(ch[i]);
			const auto other = ch[1 - i];
			size_t used = w;
			if (c.is(bf_add) || c.is(bf_sub)) used = 1;
			else if (c.is(bf_shl)) used = *count;
			else if (c.is(bf_mul) && n.child_is(ba_constant)
				&& !get(other).child_is(ba_constant)) {
				// An unsigned factor needs one extra bit in a signed product.
				const auto t = free_types.at(other);
				if (auto width = type_width(t))
					used = *width + (is_signed(ty) && !is_signed(t));
			}
			if (w > used)
				f.narrowed[i] = narrowed_const(ch[i], w - used);
			// A bare 0 or unsigned 1 has no width of its own.
			if (!shift && !f.narrowed[i] && (n.child_is(bf_f) || n.child_is(bf_t))) {
				const size_t t = bf_type(ch[i]);
				if (type_width(t) && (n.child_is(bf_f) || !is_signed(t)))
					f.narrowed[i] = t;
			}
		}
		word_type inputs[2]{};
		for (size_t i = 0; i < operands; ++i) {
			const size_t t = f.narrowed[i] ? f.narrowed[i]
				: free_types.at(ch[i]);
			const auto width = type_width(t);
			if (!width) return 0;
			inputs[i] = { *width, is_signed(t) };
		}
		f.free_operands = true;
		// An order needs both sides of one family.
		if (op == arithmetic_op::c_max && inputs[0].is_signed != inputs[1].is_signed)
			return 0;
		const auto result = exact_width(op, inputs[0],
			shift ? inputs[0] : inputs[1], *count).result;
		if (result.is_signed == is_signed(ty) && result.width <= 0xffff)
			return pack_type_with_width<node>(ty,
				static_cast<unsigned short>(result.width)).value_or(0);
		return 0;
	}
	// Given the free types of the operands, decide what to write and
	// return the type that spelling gives. Outside a free position the
	// result must have its own type, even if a narrower one would fit.
	size_t plan_term(tref b, bool free, arith_frame& f) {
		const auto& t = get(b);
		const size_t ty = bf_type(b);
		const auto w = type_width(ty);
		if (!w || !t.has_child()) return w ? ty : 0;
		const auto& c = t[0];
		// All ones of a signed type prints as -1 of that type.
		if (c.is(bf_f) || (c.is(bf_t) && !is_signed(ty))) return 0;
		size_t as = 0;
		if (is_exact_cast(c)) {
			if (tref o = cast_operand(c)) as = free_types.at(o);
		} else if (is_exact_op(c)) as = plan_op(c, ty, *w, f);
		else return ty;
		if (as && (free ? holds_all(as, ty) : as == ty)) {
			f.omit_cast = c.is(bf_cast);
			return as;
		}
		if (f.free_operands && !c.is(bf_cast)) f.cast_to = ty;
		return ty;
	}
	// A term may be as deep as the input. Schedule only the operands
	// contributing a width (a shift count contributes a number instead).
	static void width_operands(const tau& c, auto visit) {
		if (is_exact_cast(c)) {
			if (tref b = cast_operand(c)) visit(b);
		} else if (is_exact_op(c)) {
			for (tref b : c.children()) {
				visit(b);
				if (is_shift(c)) break;
			}
		}
	}
	void prepare_operands(const tau& op) {
		std::vector<std::pair<tref, bool>> todo;
		auto push = [&](tref b) {
			if (!free_types.contains(b)) todo.emplace_back(b, false);
		};
		width_operands(op, [&](tref root) {
			push(root);
			while (!todo.empty()) {
				const auto [b, ready] = todo.back();
				todo.pop_back();
				if (free_types.contains(b)) continue;
				if (!ready && get(b).has_child()) {
					todo.emplace_back(b, true);
					width_operands(get(b)[0], push);
				} else {
					arith_frame operand;
					free_types.emplace(b, plan_term(b, true, operand));
				}
			}
		});
	}
	arith_frame* arith_frame_at(tref op) {
		return op && !arith_frames.empty() && arith_frames.back().op == op
			? &arith_frames.back() : nullptr;
	}
	arith_frame arith_frame_of(tref ref, tref parent) {
		arith_frame f;
		bool free = false;
		if (auto* up = arith_frame_at(parent); up && up->free_operands) {
			// A cast has one operand, a known operation exactly two.
			const auto i = up->entered++;
			free = !(i == 1 && is_shift(get(parent)));
			if (i < 2) f.literal = up->narrowed[i];
		}
		const auto& t = get(ref);
		if (!t.has_child()) return {};
		f.op = t.first();
		if (f.literal) return f;
		const auto& c = t[0];
		f.free_operands = c.is(bf_cast);
		if (is_exact_cast(c) || is_exact_op(c)) {
			prepare_operands(c);
			plan_term(ref, free, f);
		}
		return f;
	}
	static tref last_child(const tau& t) {
		tref last = nullptr;
		for (tref child : t.children()) last = child;
		return last;
	}
	// Whether the text of the node @p r may end in a type annotation
	// (`x:sbf`, `{ a }:bv[8]`, `s[t]:sbf`): the rightmost path of the
	// node reaches a typed node, a constant or a variable that is printed
	// with a type. A `:` written right after it, as the separator of a
	// conditional, would read as part of that annotation.
	bool ends_in_type(tref r) {
		while (r) {
			const auto& n = get(r);
			if (n.is(typed)) return true;
			if (n.is(application) && function_type_at(second_order::applied_variable<node>(r))
				== function_annotation::result) return true;
			if (n.is(ba_constant) || n.is(bf_t) || n.is(bf_f) || n.is(variable)) {
				const size_t ty = n.get_ba_type();
				if (ty && !is_untyped<node>(ty)
					&& (annotation(n) || !is_tau_type<node>(ty))) return true;
			}
			r = last_child(n);
			if (r && is_bare_amount(r, n)) return false;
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
	// One byte past a prefix distinguishes a whole word from a clipped head.
	static constexpr size_t prefix_size = print_syntax::longest(prefix_words);
	static constexpr size_t head_size = std::max(prefix_size + 1,
		print_syntax::longest(print_syntax::expression_commands));
	std::string last_text;
	std::bitset<suffix_size + 1> formula_ends;
	size_t call_end = 0;
	// A formula can begin with a temporal prefix even without a space.
	// Keep enough of its start to recognise one across product factors.
	std::string since_wff_head;
	int_t bound_var_id_offset = 0;
	// Reserve free names before assigning b<id + offset>. Saturation can
	// otherwise leave two binders or a binder and a free name alike.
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
	// Only names bound on the current path count. Dictionary strings
	// are interned and have stable addresses, even as the table grows.
	using names = std::vector<const std::string*>;
	names scope_binders;
	void collect_names() {
		const bool types = print_reads_back();
		auto collect = [&](tref n) {
			const auto& t = get(n);
			if (t.is(application) || second_order::is_given_function<node>(n))
				has_functions = true;
			if (types && !off_text && is_width_rule_mark<node>(n)) off_text = true;
			if (const auto* nm = quant_binder(t); nm && !is_bound_var_name(*nm)
				&& !is_readable_var_name(*nm, pretty_printer_charvar))
					renamed_binders.insert(*nm);
			if (!t.is(variable)) return;
			// Every b<number> raises the offset, including stream bases.
			// Only plain names can collide, and b<number> is always
			// readable, so no later binder can make us rename it.
			const bool plain = t.child_is(var_name);
			const auto& name = plain ? t[0].get_string() : get_var_name<node>(n);
			if (!name.starts_with('b')) return;
			if (auto id = bound_var_id(name.substr(1))) {
				bound_var_id_offset = std::max(bound_var_id_offset,
					std::min(*id, std::numeric_limits<int_t>::max() - 1));
				if (plain) used_names.insert(name);
			}
		};
		pre_order<node>(root).visit_unique(collect);
	}

	// A scope can omit its annotation if some part of it supplies the
	// type. Otherwise prefer a free name to a Boolean end. In print-types
	// mode every non-default name supplies its type, even inside a cast.
	enum class source_of_type { supplied, name, literal };
	source_of_type type_source(tref r, bool calls) {
		auto supply = source_of_type::literal;
		names bound;
		if (!pretty_printer_all_types) bound = scope_binders;
		// each node to visit with the number of names of bound in scope
		// at it: the depth first walk keeps the names of the quantifiers
		// on the path to the node in that prefix of bound
		std::vector<std::pair<tref, size_t>> todo{ { r, bound.size() } };
		while (!todo.empty()) {
			const auto [m, scope] = todo.back();
			todo.pop_back();
			const auto& n = get(m);
			if (pretty_printer_all_types) {
				if (n.is(ba_constant) || n.is(typed)
					|| (n.is(variable) && nondefault(n.get_ba_type())))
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
			// A bare function over tau still needs an algebra for solve.
			// Its arguments share the atom, as does its result.
			if (tref v = n.is(application) ? second_order::applied_variable<node>(m)
				: nullptr) {
				if (syntax_child(n, typed)
					|| function_type_at(v) != function_annotation::result)
					return source_of_type::supplied;
				for (tref a : second_order::call_arguments<node>(m))
					todo.emplace_back(a, scope);
				continue;
			}
			if (n.is(ref_args) || n.is(offsets)) continue;
			if (n.is(variable) && n.has_child()) {
				const auto& c = n[0];
				if (syntax_child(n, typed)) return source_of_type::supplied;
				if (!nondefault(n.get_ba_type())) continue;
				if (c.is(uconst_name) || (c.is(var_name)
					&& std::ranges::contains(bound, &c.get_string())))
					return source_of_type::supplied;
				if (c.is(var_name)) supply = source_of_type::name;
				continue;
			}
			if (auto nm = quant_binder(n)) bound.push_back(nm);
			for (tref c : n.children())
				if ((!n.is(application) || !get(c).is(ref_args))
					&& !separate_amount(c, n))
						todo.push_back({ c, bound.size() });
		}
		return supply;
	}
	// A top-level term (including the main term of a specification)
	// has no surrounding atom. An argument can have its own scope too.
	enum class arguments : unsigned char { shared, independent, operands };
	bool open_type_scope(tref r, size_t nt, tref parent, size_t pnt, arguments args) {
		if (!print_reads_back()) return false;
		bool operand = false, standalone = false;
		if (nt == bf && !pretty_printer_all_types) {
			standalone = !parent || pnt == main || pnt == history_store_cmd
				|| (pnt == ref_arg && args == arguments::independent);
			if (pnt == ref_arg) operand = args == arguments::operands;
			else if (!standalone) {
				const auto& p = get(parent);
				operand = shift_count(r, p)
					? is_signed(bf_type(p.first())) && !is_signed(bf_type(r))
					: off_text && is_exact_op(p);
			}
			if (!standalone && !operand) return false;
		} else if (!inference_atom<node>(nt)) return false;
		const bool calls = !in_definition && !arith_overflow_off;
		const auto supply = type_source(r, calls);
		// An argument or a term printed alone needs its own type even
		// when the whole term is a single 0 or 1.
		type_scopes.push_back({ .calls = in_call, .in_calls = calls,
			.needs = supply != source_of_type::supplied, .operand = operand,
			.scalar = standalone || (calls && !operand
				&& supply == source_of_type::literal) });
		return true;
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
		uint64_t id = 1;
		if (auto bid = bound_var_id(internal))
			id = std::min<uint64_t>(uint64_t(*bid)
					+ uint64_t(bound_var_id_offset),
				std::numeric_limits<int_t>::max());
		std::string name = "b" + std::to_string(id);
		while (!used_names.insert(name).second)
			name = "b" + std::to_string(++id);
		return bound_names[internal] = name;
	}

	// An occurrence below a cast cannot inherit a type from the enclosing
	// atom, even if a different occurrence does.
	bool body_types_binder(tref body, tref var) {
		if (!get(var).child_is(var_name)) return false;
		const auto& name = get(var)[0].get_string();
		if (name.empty()) return false;
		bool given = false;
		std::vector<tref> todo{ body };
		while (!todo.empty()) {
			tref n = todo.back();
			todo.pop_back();
			const auto& c = get(n);
			if (!inference_atom<node>(c.get_type())) {
				for (tref ch : c.children()) todo.push_back(ch);
				continue;
			}
			bool has_var = false, typed_part = false;
			std::vector<std::pair<tref, bool>> parts{ { n, false } };
			while (!parts.empty()) {
				auto [m, in_cast] = parts.back();
				parts.pop_back();
				const auto& d = get(m);
				if (d.is(variable) && d.child_is(var_name) && &d[0].get_string() == &name) {
					if (in_cast) return false;
					has_var = true;
					continue;
				}
				const bool independent = typed_operation(d);
				if (!in_cast && (annotation(d) || independent)) typed_part = true;
				for (tref ch : d.children()) if (!separate_amount(ch, d))
					parts.push_back({ ch, in_cast || independent });
			}
			if (has_var && typed_part) given = true;
		}
		return given;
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
		if (!pretty_printer_indenting) return false;
		switch (nt) {
			case wff_sometimes: case wff_always: case wff_conditional:
			case wff_all: case wff_ex: case wff_imply: case wff_equiv:
				++depth;
				return true;
			default: return false;
		}
	}

	// Save the color itself. TC chooses the escape sequence at emission.
	bool syntax_highlight(size_t nt) {
		if (!pretty_printer_highlighting) return false;
		switch (nt) {
			case bf:           hl_path.push_back(color::LIGHT_GREEN); break;
			case io_var:
			case variable:     hl_path.push_back(color::WHITE); break;
			case capture:      hl_path.push_back(color::BLUE); break;
			case wff_all:      hl_path.push_back(color::MAGENTA); break;
			case wff_ex:
			case constraint:   hl_path.push_back(color::LIGHT_MAGENTA); break;
			case rec_relation: hl_path.push_back(color::YELLOW); break;
			case ba_constant:  hl_path.push_back(color::LIGHT_CYAN); break;
			default: return false;
		}
		os << TC(static_cast<color>(hl_path.back()));
		return true;
	}

	void emit(std::string_view str) {
		if (str.empty()) return;
		written += str.size();
		formula_ends <<= str.size();
		if (str.size() >= suffix_size)
			last_text = str.substr(str.size() - suffix_size);
		else {
			if (last_text.size() + str.size() > suffix_size)
				last_text.erase(0, last_text.size() + str.size() - suffix_size);
			last_text += str;
		}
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
		bool applied = false, step = false, conversion = false;
		bool type_result = false;
		float_cast cast{};
	};
	std::vector<position> path;
	// At its right edge a comparison can absorb another factor even
	// under F. At its left edge only a prefix made of variables can join it.
	static bool comparison(tref n, bool left) {
		while (get(n).child_is(wff_always) || (left && get(n).child_is(wff_sometimes)))
			n = get(n)[0].first();
		return get(n).has_child()
			&& print_syntax::of(get(n)[0].get_type()).binding == level::comparison;
	}
	position child_position(const tau& t, size_t pnt) {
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
			if (rhs.has_child() && !inference_atom<node>(rhs[0].get_type())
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
	// the text already ends in a formula, as in F Up(x). After F alone the sign
	// that follows the call goes with the rest: F S (p(x) U x = 0).
	bool splits_name(const tau& t, const context& pos) {
		if (t.is(bf) && !since_wff_head.empty()) return false;
		const auto h = leading_name(t);
		return splits(h.name, prefix_words, h.call)
			|| (formula_ends[0] && splits(h.name,
				pos.candidates(false, !pos.left), h.operand(pos.right)));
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
	static bool open_fallback(const tau& t, production op, level following) {
		if (op.binding == level::none || op.binding == level::delimited
			|| !(t[0].is(bf_ref) || t[0].is(wff_ref)) || !t[0].has_child()) return false;
		const tref child = syntax_child(t[0][0], fp_fallback);
		if (!child) return false;
		const auto& fb = get(child);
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

	// The function of the application or of the argument `ref_arg` being entered:
	// its node has the type of the algebra, which is not the function's, and its
	// binder prints its own.
	tref applied = nullptr, use_of_name = nullptr;
	// A key, a history entry and a function passed by name need the full
	// signature. In a displayed application leave the name bare over tau.
	enum class function_annotation { none, name, result };
	std::unordered_map<size_t, function_annotation> printed_functions;
	function_annotation function_type_at(tref v, bool given = false) {
		if (!v) return function_annotation::none;
		const auto& f = get(v);
		if (!f.child_is(var_name) || f.children_size() != 1
			|| std::ranges::contains(scope_binders, &f[0].get_string()))
				return function_annotation::none;
		// An application supplies the algebra. A bare function argument
		// still needs its arity unless a signature already supplied it.
		if (auto i = printed_functions.find(f[0].get_string_id());
			i != printed_functions.end() && (!given || i->second == function_annotation::name))
				return function_annotation::none;
		if (!given && pretty_printer_read_back_types && !pretty_printer_all_types
			&& is_tau_type<node>(f.get_ba_type())) return function_annotation::result;
		return function_annotation::name;
	}
	// The variables that quantifiers bind to functions, with the types that
	// their applications give: the node has the type of the algebra only.
	std::unordered_map<tref, std::string> function_binders;
	std::unordered_set<tref> not_printed;
	// The constant of the written amount being entered (is_bare_amount).
	tref bare_amount = nullptr;

	void enter_scopes(const tau& t, tref ref, tref parent, size_t pnt, position& pos) {
		const size_t nt = t.get_type();
		if (nt == tau::ref) {
			pos.syntax.args = arguments::shared;
			if (is_operator_call(ref)) {
				if (arith_overflow_off) pos.syntax.args = arguments::operands;
			} else if (!in_definition && (pnt == wff_ref || arith_overflow_off)
				&& !second_order::is_application<node>(ref))
					pos.syntax.args = arguments::independent;
		}
		pos.opens_scope = open_type_scope(ref, nt, parent, pnt, pos.syntax.args);
		if (auto nm = quant_binder(t)) scope_binders.push_back(nm);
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
			++in_definition;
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
			use_of_name = parent;
			if (function_type_at(applied) == function_annotation::result) {
				printed_functions[get(applied)[0].get_string_id()] = function_annotation::result;
				pos.type_result = !syntax_child(get(parent), typed)
					&& (type_scopes.empty() ? !in_application : scope_needs_type());
				if (pos.type_result && !type_scopes.empty())
					type_scopes.back().needs = false;
			}
			++in_application;
		} else out("(");
		pos.step = parent && get(parent).child_is(sym)
			&& get(parent)[0].get_string() == second_order::apply_step;
		// The definition head types its own parameters.
		if (parent && parent == def_head) ++in_def_head;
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

	// A stored definition may still have its syntactic annotation. Never
	// manufacture ":untyped". A required but missing type is diagnostic.
	bool write_type(size_t ty, bool required = false) {
		if (tref type = ba_types<node>::type_tree_or_null(ty)) {
			out(get(type));
			return true;
		}
		if (required) out("INVALID");
		return false;
	}

	void write_constant(tref ref, const tau& t) {
		// Braces around a computed tau term would be a syntax error.
		const tref src = syntax_child(t, source);
		auto expression = [](const auto& v) {
			if (!v.is_term_form()) return false;
			const auto& term = tau::get(v.term->get());
			return !term.child_is(tau::bf_t) && !term.child_is(tau::bf_f);
		};
		if (!src && is_tau_type<node>(t.get_ba_type())
			&& with_spec<bool>(t, expression))
		{
			out(*t.get_ba_constant_shared());
			type_end = written;
			return;
		}
		out("{ ");
		if (src) out(tau::get(src).get_string());
		else {
			// A specification says first the modes it was typed in, where
			// others are in force around it.
			const arithmetic_modes around;
			arithmetic_modes own = around;
			if (print_reads_back()) with_spec(t, [&](const auto& v) {
				if (v.nso_rr.main) note_modes<node>(v.nso_rr.main->get(), own);
				for (const auto& rule : v.nso_rr.rec_relations)
					note_modes<node>(rule.second->get(), own);
			});
			if (own.overflow_off != around.overflow_off)
				out(own.overflow_off ? "overflow off. " : "overflow on. ");
			if (own.rounding != around.rounding)
				out(std::string("rounding ") + rounding_mode_name(own.rounding)
					+ ". ");
			const overflow_mode_scope overflow(own.overflow_off);
			const rounding_mode_scope rounding(own.rounding);
			std::ostringstream value;
			print_typed_constant(value, *t.get_ba_constant_shared(), t.get_ba_type());
			out(value.str());
		}
		out(" }");
		if (const size_t ty = t.get_ba_type(); !is_untyped<node>(ty)) {
			const auto* f = arith_frame_at(ref);
			if (f && f->literal) write_type(f->literal);
			else write_type(ty, true);
		}
		type_end = written;
	}

	void open_expression(const tau& t, tref ref, tref parent, size_t pnt, position& pos) {
		const size_t nt = t.get_type();
		if (!t.has_child()) return;
		auto& syntax = pos.syntax;
		const bool cast = off_text && nt == bf && arith_frames.back().cast_to;
		const size_t op = cast ? size_t{ bf_cast } : size_t{ t.first_tree().get_type() };
		const size_t index = path[path.size() - 2].child;
		const auto inner = print_syntax::of(op), outer = print_syntax::of(pnt);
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
			|| open_fallback(t, outer, syntax.following)
			// A conditional groups to the right. A type at the end
			// of the then branch can take in its separating colon.
			|| (pnt == wff_conditional && ((index == 0
				&& op == wff_conditional) || (index == 1 && ends_in_type(ref)))));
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
		if (nt == wff) since_wff_head.clear();
		if (cast) {
			cast_target(arith_frames.back().cast_to, true);
			++in_cast;
		}
	}

	// A target is a type annotation without the leading colon.
	void cast_target(size_t ty, bool grouped = false) {
		out("(");
		if (tref type = ba_types<node>::type_tree_or_null(ty))
			for (tref c : get(type).children()) out(get(c));
		out(grouped ? ") (" : ") ");
	}

	void open_cast(tref ref, const tau& t, position& pos) {
		pos.cast = float_cast_of(t);
		const auto how = pos.cast;
		if (how.frombits) out("frombits(");
		if (how.bits) out("bits(");
		if (!how.bits && !how.frombits && !how.hidden) {
			const auto* f = arith_frame_at(ref);
			if (!f || !f->omit_cast) cast_target(t.get_ba_type());
		}
		++in_cast; // even an elided cast has an independently typed operand
	}

	void open_float(const tau& t, position& pos) {
		// as it is read back: an operator in parentheses, a
		// conversion as a cast, whose operand is a typing scope of
		// its own, or a call
		using float_core::operation;
		const auto k = float_core::call::unpack(t.value.data);
		switch (k.op) {
		case operation::add: case operation::sub:
		case operation::mul: case operation::div:
			out("("); return;
		case operation::from_unsigned: case operation::from_signed:
		case operation::convert:
			out("((" + float_core::type_name(k.op == operation::convert ? k.to : k.of) + ") (");
			break;
		case operation::to_unsigned: case operation::to_signed:
			out(std::string(k.op == operation::to_signed ? "((int["
				: "((bv[") + std::to_string(k.width) + "]) (");
			break;
		default:
			out(std::string(float_core::operation_name(k.op)) + "(");
			return;
		}
		pos.conversion = true;
		++in_cast;
	}

	// A flattened p.a has to be written around the offset as p[t].a.
	void write_variable_name(const tau& t, size_t pnt) {
		const auto& s = t.get_string();
		if (is_bound_var_name(s) || (pnt == variable && renamed_binders.contains(s)))
			out(bound_name(s));
		else if (pnt == io_var) out(std::string_view(s).substr(0, s.find('.')));
		else out(s);
	}

	bool open_type(tref ref, const tau& t) {
		if (adt_is_transformation<node>(ref)) out(t.get_string());
		// A numeric pair prints as a unit (f32 or float[4,4]).
		else if (t.children_size() == 2 && t[1].is(tau_parser::subtype)) {
			const uint64_t e = t[0][0].get_num(),
				p = t[1][0].get_num();
			out(t.get_string() == "float"
				&& float_core::is_format(e, p)
				? float_core::type_name({ static_cast<size_t>(e),
					static_cast<size_t>(p) })
				: t.get_string() + "[" + std::to_string(e) + ","
					+ std::to_string(p) + "]");
		} else {
			out(t.get_string());
			if (t.child_is(tau_parser::type) || t.children_size() == 2) out("<");
			return true;
		}
		path.pop_back(); // skipping the children skips on_leave too
		return false;
	}

	void write_leaf(const tau& t, size_t nt) {
		if (tau::is_digital_nt(nt)) return out(t.data());
		if (t.is_integer()) return out(t.get_integer());
		if (!t.is_string()) return;
		const auto& s = t.get_string();
		if (nt == file_name) return out("file(\"" + s + "\")");
		if (nt == uconst_name) {
			// A named qlt point reads as {_x}. An uninterpreted
			// constant must start with a letter, with members outside <>.
			if (s.starts_with(":_")) return out("{ " + s.substr(1) + " }");
			const size_t dot = s.find('.', s.find(':'));
			if (dot == s.npos) return out("<" + s + ">");
			return out("<" + s.substr(0, dot) + ">" + s.substr(dot));
		}
		if (nt == sym) {
			if (second_order::is_application_name(s)) return; // the first argument
			if (s == second_order::apply_step) return out("hemi");
			if (tau_stream_typing_in_force && tau_stream_typing_in_force->typing) {
				const auto it = tau_body_definition_names.find(s);
				if (it != tau_body_definition_names.end()) return out(it->second);
			}
		}
		out(s);
	}

	bool on_enter(tref ref, tref parent) {
		DBG(assert(ref != nullptr);)
		const auto& t = get(ref);
		size_t nt = t.get_type();
		size_t pnt = parent ? get(parent).get_type() : nul;
		// The first child holds the arity, printed after the base on leave.
		if (nt == subtype && pnt == tau_parser::type
			&& get(parent).get_string() == "bf") return false;
		auto& pos = path.emplace_back(child_position(t, pnt));
#ifdef PRETTY_PRINTER_LOGGING_ENABLED
		std::cerr << "[" << node::name(nt)
			  << " " << node::name(pnt) << "]";
#endif
		pos.indented = inc_indent(nt);
		enter_scopes(t, ref, parent, pnt, pos);
		pos.highlighted = syntax_highlight(nt);
		if (ref == bare_amount) {
			out(amount_text(t));
			return true;
		}
		return write<part::before>(ref, pos, parent, pnt);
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

	void product_boundary() {
		if (type_printed) type_end = written;
		type_printed = false;
	}

	void separate_factors(tref left, const tau& p, const context& syntax) {
		if (!pretty_printer_charvar) return out("&");
		// bf_and and bf_and_nosep meet at the last factor of
		// the left side and the first factor of the right side.
		tref end = left, start = p.second();
		while (get(end).child_is(bf_and)) end = get(end)[0].second();
		while (get(start).child_is(bf_and)) start = get(start)[0].first();
		const auto& l = get(end);
		const bool call = l.child_is(bf_ref);
		const bool bit_alone = get(start).child_is(bf_t) || get(start).child_is(bf_f);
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
		const char last_char = last_text.empty() ? 0 : last_text.back();
		const bool after_name = declared_names_detail::in_word(last_char);
		const bool bit = r.child_is(bf_t) || r.child_is(bf_f);
		const bool stream = r.child_is(variable) && r[0].child_is(io_var);
		const bool after_member = after_name && l.child_is(variable) && has_member(l[0]);
		const auto h = leading_name(r);
		const auto next = h.name;
		// A word can start, end or straddle this boundary. In
		// x = GU R y = z even the final U has a right operand.
		auto infix = [&] {
			if (!syntax.right && !h.call) return false;
			const bool last = !h.call && !stream && syntax.right
				&& syntax.following == level::temporal && start == p.second();
			return ((syntax.left || call) && splits(next, syntax.candidates(call, h.call),
					last || h.operand(syntax.right)))
				|| ends_infix(syntax, h.call || stream ? std::string_view{} : next, last, h.call);
		};
		// a f:B(x) without a separator would apply (a f:B) to x.
		if (l.child_is(bf_cast) || r.child_is(bf_cast)
			|| (r.child_is(bf_ref) && r[0].child_is(application)
				&& function_type_at(second_order::applied_variable<node>(
					r[0].first())) == function_annotation::name)
			|| infix()
			|| (since_wff_head.size() <= prefix_size
				&& std::ranges::any_of(prefix_words, [&](auto word) {
					return since_wff_head == word || print_syntax::joins_word(
						since_wff_head, next, word);
				})))
				out("&");
		else if (type_printed || (type_end && type_end == written)
			|| isdigit(static_cast<unsigned char>(last_char))
			|| get(left).child_is(ba_constant)
			|| bit_alone || (after_member && !wrapped_next)
			|| (after_name && (stream || bit
				|| r.child_is(bf_min) || r.child_is(bf_max)
				|| r.child_is(bf_float_op)
				|| r.child_is(bf_ref)))) {
			// Space can complete a quantifier or introduce a
			// fallback after a reference. In either case keep &.
			const bool keyword = (pretty_printer_read_back_types
				&& written == since_wff_head.size()
				&& std::ranges::contains(print_syntax::expression_commands, since_wff_head))
				|| last_text.ends_with("ex") || last_text.ends_with("all")
				|| (call_end && written == call_end + fallback_word.size()
					&& last_text.ends_with(fallback_word));
			out(keyword ? "&" : " ");
		} else if (wrapped_next && last_char != '\'')
			out("&"); // no complement is the name of a call
		if (!last_text.ends_with('&')) {
			if (call) call_end = written;
			if (syntax.left || call_end == written)
				formula_ends.set(0);
		}
	}

	bool on_between(tref left, tref parent) {
		if (parent == nullptr) return true;
		auto& pos = path.back();
		const auto nt = get(parent).get_type();
#ifdef PRETTY_PRINTER_LOGGING_ENABLED
		std::cerr << "[|" << node::name(get(left).get_type())
			  << " " << node::name(nt) << "] \n";
#endif
		++pos.child;
		const auto op = print_syntax::of(nt);
		if (op.sign.empty() || op.quantifier())
			return write<part::between>(parent, pos, nullptr, nul, left);
		// Like F, T can be a formula where one is expected (x = yU T Sp(x)).
		const bool truth = nt == wff_trigger && ends_infix(pos.syntax);
		if (op.binding == level::temporal && comparison(left, true))
			pos.syntax.left = print_syntax::competing(op, false);
		out(op.sign);
		if (truth) formula_ends.set(0);
		return true;
	}

	void close_cast(const tau& t, float_cast how) {
		--in_cast;
		if (!how.bits && !how.frombits) return;
		out(how.bits && how.frombits ? "))" : ")");
		// A bare float has no format to write. Its position supplies it.
		if (!how.frombits) return;
		tref type = ba_types<node>::type_tree_or_null(t.get_ba_type());
		if (type && get(type)[0].children_size() == 2) out(get(type));
	}

	// A variable and a Boolean end can each supply the missing annotation
	// of their scope. Only an annotation actually written discharges it.
	static bool nondefault(size_t ty) {
		return ty && !is_untyped<node>(ty) && !is_tau_type<node>(ty);
	}
	void annotate(size_t ty, bool supplies_scope) {
		if (!nondefault(ty) || !write_type(ty)) return;
		type_printed = true;
		if (supplies_scope) type_scopes.back().needs = false;
	}

	void write_bit_type(tref ref, const tau& t, size_t nt) {
		if (nt == bf_t && is_signed(t.get_ba_type())) return; // write_one
		if (const auto* f = arith_frame_at(ref); f && f->literal) {
			if (write_type(f->literal)) type_printed = true;
			return;
		}
		const bool scalar_free = scope_needs_type()
			&& (type_scopes.back().scalar
				|| (type_scopes.back().operand && nt == bf_t));
		if (!in_cast && !scalar_free && (!pretty_printer_all_types
			|| (!type_scopes.empty() && !type_scopes.back().needs))) return;
		annotate(t.get_ba_type(), scalar_free);
	}

	// Flattening puts the member path in the name. Parsing the same
	// text leaves a separate path beside it.
	static bool has_member(const tau& v) {
		if (!v.has_child()) return false;
		if (syntax_child(v, member_path)) return true;
		const auto& head = v[0];
		const auto& name = head.is(io_var) && head.has_child() ? head[0] : head;
		return (name.is(var_name) || name.is(uconst_name))
			&& name.get_string().find('.') != std::string::npos;
	}

	void write_variable_type(tref ref, tref parent, size_t pnt, const tau& t) {
		if (ref == applied) {
			applied = nullptr;
			if ((in_def_head && !in_call)
				|| function_type_at(ref, get(use_of_name).is(ref_arg))
					== function_annotation::name) {
				printed_functions[t[0].get_string_id()] = function_annotation::name;
				out(":" + second_order::function_type<node>(ref, use_of_name));
			}
			return;
		}
		if ((pnt == wff_ex || pnt == wff_all) && function_binders.contains(ref)) {
			out(":" + function_binders.at(ref));
			type_printed = true;
			return;
		}
		// Stream types follow the offset. The grammar gives a time
		// variable no place for an annotation.
		if (!t.has_child() || t[0].is(io_var) || pnt == offset
			|| pnt == offsets || pnt == shift || pnt == fwd_shift) return;
		const bool free = t[0].is(var_name) && scope_needs_type()
			&& !std::ranges::contains(scope_binders, &t[0].get_string());
		// A standalone member can be the name of a solution.
		const bool alone = ref == root || (get(root).is(bf)
			&& get(root).children_size() == 1 && get(root).first() == ref);
		if (!(pretty_printer_all_types || in_cast || free || t[0].is(uconst_name)
			|| (in_def_head && !in_call)
			|| (!alone && t[0].is(var_name) && has_member(t))
			|| (print_syntax::of(pnt).quantifier()
				&& !body_types_binder(get(parent).second(), ref)))) return;
		if (!syntax_child(t, typed)) annotate(t.get_ba_type(), free);
	}

	void finish_stream(const tau& t, tref parent) {
		const std::string& full = get(t.first()).get_string();
		if (auto dot = full.find('.'); dot != std::string::npos)
			out(full.substr(dot));
		// A syntactic annotation before inference prints as its own child.
		if (parent && !is_untyped<node>(get(parent).get_ba_type())) {
			write_type(get(parent).get_ba_type(), true);
			type_printed = true;
		}
	}

	enum class part { before, between, after };
	// The walk selects the part at compile time. Only the middle part
	// uses left, the child just written, and only the outside parts need
	// the parent. Returning false skips the children and the closing mark.
	template<part at>
	bool write(tref ref, position& pos, tref parent, size_t pnt, tref left = nullptr) {
		constexpr bool before = at == part::before, between = at == part::between,
			after = at == part::after;
		const auto& t = get(ref);
		const size_t nt = t.get_type();
		const size_t index = between ? pos.child - 1 : 0;
		auto marks = [&](std::string_view first, std::string_view sep = {},
				std::string_view last = {}) {
			const auto text = before ? first : between ? sep : last;
			if (!text.empty()) emit(text);
		};
		// The command symbol prints with the command itself.
		auto command = [&](std::string_view name, size_t symbol) {
			if (before) emit(name);
			if (between && !get(left).is(symbol)) out(" ");
		};
		switch (nt) {
			case wff: case bf:
				if (before) open_expression(t, ref, parent, pnt, pos);
				if (after && pos.wrapped) {
					out(")");
					if (nt == wff) --depth, break_line();
				}
				break;
			case bf_and:
				if (between) separate_factors(left, t, pos.syntax);
				else product_boundary();
				break;
			case bf_cast:
				if (before) open_cast(ref, t, pos);
				if (after) close_cast(t, pos.cast);
				break;
			case bf_f: case bf_t:
				if (before) nt == bf_t ? write_one(t) : out('0');
				if (after) write_bit_type(ref, t, nt);
				break;
			case wff_all: case wff_ex: case bf_fall: case bf_fex:
				if (before && !pos.syntax.continued) out(print_syntax::of(nt).sign);
				break;
			case wff_conditional: marks("", index ? " : " : " ? "); break;
			case wff_f:           marks("F"); break;
			case wff_t:           marks("T"); break;
			case wff_neg:         marks("!"); break;
			case wff_semantic_neg: marks("-"); break;
			case wff_sometimes:   marks("F "); break;
			case wff_always:      marks("always "); break;
			case bf_neg: case op_comp: marks("", "", "'"); break;
			case bf_min:          marks("min(", ", ", ")"); break;
			case bf_max:          marks("max(", ", ", ")"); break;
			case bf_float_op: case bf_float_test:
				if (before) open_float(t, pos);
				if (between) {
					using float_core::operation;
					const auto op = nt == bf_float_test ? operation::none
						: float_core::call::unpack(t.value.data).op;
					out(op == operation::add ? "+" : op == operation::sub ? "-"
						: op == operation::mul ? "*" : op == operation::div ? "/" : ", ");
				}
				if (after) {
					const bool conversion = nt == bf_float_op && pos.conversion;
					if (conversion) --in_cast;
					out(conversion ? "))" : ")");
				}
				break;
			case ref_arg:
				if (before && second_order::is_given_function<node>(ref)) {
					applied = second_order::detail::argument_variable<node>(ref);
					use_of_name = ref;
				}
				break;
			case ref_args:
				if (before) open_arguments(parent, pos);
				if (between) {
					// @step(p, a, q, b, t) is hemi(p -> a, q -> b)(t)
					if (pos.applied && !index) out("(");
					else if (pos.step && !get(left).right_sibling_tree().has_right_sibling())
						out(")(");
					else out(pos.step && index % 2 == 0 ? " -> " : ", ");
				}
				if (after) {
					out(")");
					if (pos.type_result && write_type(tau_type_id<node>()))
						type_printed = true;
					if (pos.applied) --in_application;
					if (parent && parent == def_head && in_def_head) {
						--in_def_head;
						// The body may reuse the head as a recursive call.
						def_head = nullptr;
					} else if (!is_operator_call(parent)) --in_call;
				}
				break;
			case rec_relation:
				if (between)
					// the return type of a function
					if (tref ty = printed_head_type<node>(left, t.second())) out(get(ty));
				marks("", " := ", ".");
				break;
			case tau_parser::type:
				if (before) return open_type(ref, t);
				if (between && get(left).is(tau_parser::type)) out(",");
				if (after) {
					if (tref end = last_child(t); end && get(end).is(tau_parser::type)) out(">");
					if (t.child_is(subtype) && t.get_string() == "bf")
						out(second_order::function_arity(t[0][0].get_num()));
				}
				break;
			case typed:           if (before) type_printed = true, out(":"); break;
			// A standalone type command has no terminating dot.
			case type_def:
				marks("type ", "", pnt != nul && pnt != def_type_cmd ? "." : "");
				break;
			case type_parents:    marks(" of (", ", ", ")"); break;
			case type_body:       marks(" = "); break;
			case tuple:           marks("{", ", ", "}"); break;
			case stream:
				if (before && pnt == input_def) out(" := in ");
				if (before && pnt == output_def) out(" := out ");
				break;
			case main: case input_def: case output_def: marks("", "", "."); break;
			case definitions: case spec: marks("", " "); break;
			case console_sym:     marks("console"); break;
			case first_sym:       marks("first"); break;
			case last_sym:        marks("last"); break;
			case weak_mark:       marks("*"); break;
			case fp_fallback:     marks(" fallback "); break;
			case constraint: case subtype: marks("[", "", "]"); break;
			case offsets:         marks("[", ", ", "]"); break;
			case offset:          if (pnt == io_var) marks("[", "", "]"); break;
			case shift:           marks("", "-"); break;
			case fwd_shift:       marks("", "+"); break;
			// An operator as typed, before linking (so_link_operators.h).
			case step_op:         marks("hemi(", ", ", ")"); break;
			case gh_op:           marks("(", ", ", "):gh"); break;
			case bf_tuple:        marks("(", ", ", ")"); break;
			case lh_op:           marks("{ ", " }:"); break;
			case op_pair:         marks("", " -> "); break;
			case op_call:
				if (between && (t.children_size() < 3 || get(left).is(typed))) out("(");
				if (after) out(")");
				break;
			case cli:             marks("", ". "); break;
			case rel_history:     marks("%-"); break;
			case abs_history:     marks("%"); break;
			case dnf_cmd:         marks("dnf "); break;
			case cnf_cmd:         marks("cnf "); break;
			case pnf_cmd:         marks("pnf "); break;
			case nnf_cmd:         marks("nnf "); break;
			case mnf_cmd:         marks("mnf "); break;
			case def_print_cmd: case def_rr_cmd: case def_list_cmd: marks("defs "); break;
			case history_list_cmd: case history_print_cmd: marks("history "); break;
			case get_cmd:         marks("get "); break;
			case toggle_cmd:      marks("toggle "); break;
			case quit_cmd:        marks("quit "); break;
			case version_cmd:     marks("version "); break;
			case clear_cmd:       marks("clear "); break;
			case help_cmd:        marks("help "); break;
			case valid_cmd:       marks("valid "); break;
			case sat_cmd:         marks("sat "); break;
			case unsat_cmd:       marks("unsat "); break;
			case solve_cmd:       marks("solve "); break;
			case run_cmd:         marks("run "); break;
			case normalize_cmd:   marks("normalize "); break;
			case onf_cmd:         command("onf ", onf_sym); break;
			case set_cmd:         command("set ", set_sym); break;
			case inst_cmd:        command("instantiate ", inst_sym); break;
			case subst_cmd:       command("substitute ", subst_sym); break;
			// match / replace, match / replace, ...
			case inst_group: case subst_group:
				marks("[", index % 2 ? ", " : " / ", "]");
				break;
			case source:          break; // write_constant emits the source
			case member_name:
				if (before && pnt == member_path) out(".");
				if (before) out(t.get_string());
				break;
			case variable:        if (after) write_variable_type(ref, parent, pnt, t); break;
			case io_var:          if (after) finish_stream(t, parent); break;
			case var_name:        if (before) write_variable_name(t, pnt); break;
			case ba_constant:     if (before) write_constant(ref, t); break;
			case BDD_ID:          if (before) out(t.data()); break;
			default:              if (before) write_leaf(t, nt);
		}
		return true;
	}

	void on_leave(tref ref, tref parent) {
		const auto& t = get(ref);
		size_t nt = t.get_type(),
			pnt = parent ? get(parent).get_type() : nul;
#ifdef PRETTY_PRINTER_LOGGING_ENABLED
		std::cerr << "\n\t[/" << node::name(nt)
			  << " "      << node::name(pnt) << "]";
#endif
		auto pos = path.back();
		path.pop_back();
		// a parameter is no function of what stands after its definition
		if (nt == rec_relation && !--in_definition) printed_functions.clear();
		if (pos.opens_scope) type_scopes.pop_back();
		if (quant_binder(t)) scope_binders.pop_back();
		if (off_text && nt == bf) {
			if (arith_frames.back().cast_to)
				out(")"), --in_cast;
			arith_frames.pop_back();
		}
		// A count printed as a number needs no trailing type, even in a cast.
		if (ref == bare_amount) bare_amount = nullptr;
		else write<part::after>(ref, pos, parent, pnt);
		if (pos.highlighted) {
			hl_path.pop_back(), os << TC.CLEAR();
			if (!hl_path.empty())
				os << TC(static_cast<color>(hl_path.back()));
		}
		if (pos.indented) --depth;
	}
};

} // namespace print_syntax

/** @internal @copydoc tree::print @endinternal */
template <NodeType node>
std::ostream& tree<node>::print(std::ostream& os, bool as_is) const {
	if (!as_is) {
		tref shown = with_functions_0_and_1_as_values<node>(this->get());
		if (print_reads_back())
			shown = with_written_sign_calls<node>(
				pack_raise_readings<node>(shown));
		return get(shown).print(os, true);
	}

	print_syntax::printer<node> p(os, get());
	auto enter = [&](tref r, tref parent) { return p.on_enter(r, parent); };
	auto printed = [&](tref r) { return !p.not_printed.contains(r); };
	auto between = [&](tref r, tref parent) { return p.on_between(r, parent); };
	auto leave = [&](tref r, tref parent) { p.on_leave(r, parent); };
	pre_order<node>(get()).visit(enter, printed, leave, between);
	return os;
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__TAU_TREE_PRINTERS_TMPL_H__
