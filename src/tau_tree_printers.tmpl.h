// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__TAU_TREE_PRINTERS_TMPL_H__
#define __IDNI__TAU__TAU_TREE_PRINTERS_TMPL_H__

#include "overflow_mode.h"
#include "tau_tree.h"
#include "utils.h"
#include "natural_bits.h"
#include "floating_point/float_calls.h" // the formats and the operations
#include "second_order/so_link_operators.h"
#include "ltl_aba_limits.h" // tau_body_definition_names

#include <algorithm>
#include <map>
#include <optional>
#include <sstream>
#include <unordered_map>

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "printers"

namespace idni::tau_lang {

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
			|| nt == tau::bf_interval
			|| nt == tau::bf_eq
			|| nt == tau::bf_neq
			|| nt == tau::bf_lteq
			|| nt == tau::bf_nlteq
			|| nt == tau::bf_gt
			|| nt == tau::bf_ngt
			|| nt == tau::bf_gteq
			|| nt == tau::bf_ngteq
			|| nt == tau::bf_lt
			|| nt == tau::bf_nlt
			|| nt == tau::bf_or
			|| nt == tau::bf_nor
			|| nt == tau::bf_xor
			|| nt == tau::bf_xnor
			|| nt == tau::bf_and
			|| nt == tau::bf_nand
			|| nt == tau::bf_neg
			|| nt == tau::bf_cast
			|| nt == tau::bf_add
			|| nt == tau::bf_sub
			|| nt == tau::bf_mul
			|| nt == tau::bf_div
			|| nt == tau::bf_mod
			|| nt == tau::bf_shr
			|| nt == tau::bf_shl
			|| nt == tau::bf_min
			|| nt == tau::bf_max
			|| nt == tau::bf_float_op
			|| nt == tau::bf_float_test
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
	if (bool print_nt_ids  = false; print_nt_ids) os << "(" << n.nt << ")";
	//if (bool print_is_term = true; print_is_term && n.term) os << "*";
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
		named.emplace(n, tau::get(tau::wff, tau::get(tau::wff_ref,
			build_ref<node>(name, args))));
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

/** @internal @copydoc tree::print @endinternal */
template <NodeType node>
std::ostream& tree<node>::print(std::ostream& os, bool as_is) const {
	if (!as_is && (pretty_printer_read_back_types || pretty_printer_all_types))
		return get(with_written_sign_calls<node>(pack_raise_readings<node>(
			this->get()))).print(os, true);

// TODO review indenting and syntax highlighting

	std::vector<size_t> hl_path;
	size_t depth = 0;
	std::unordered_set<tref> wraps, indented, highlighted;
	char last_written_char = 0;
	bool type_printed = false;
	// pretty_printer_all_types: for each atom (`=`, `<`, ...) being
	// printed, whether something in it already carries the type (a typed
	// stream or variable, a `{ ... }` constant or a `:type`). A typed 0 or
	// 1 in such an atom is printed without its type, since inference gives
	// it the type of the rest of the atom: `o1[t]:bv[1] = 1`, not
	// `o1[t]:bv[1] = 1:bv[1]`.
	std::vector<bool> atom_typed;
	// The operand of a cast is a typing scope of its own: inference types
	// its variables, 0s and 1s from their own annotations and from nothing
	// around the cast. Inside one (in_cast > 0) they print their type when
	// it is not tau, in every mode: `(bv[2]) 1:bv[1]`, `(bv[16]) x:bv[8]`;
	// printed without it the text does not type.
	size_t in_cast = 0;
	// For each atom (`=`, `<`, ...) being printed, when the text is for the
	// user (pretty_printer_read_back_types) and print-types is off, whether
	// its text still lacks a type: no part of it outside a cast prints one
	// (atom_gives_type). Its first free variable that is not tau then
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
		bool operand = false, argument = false;
		// the calls around it (in_call), and whether the arguments of a
		// call in it are parts of it
		size_t calls = 0;
		bool in_calls = false;
		// no free variable can print the type, so a 0 or 1 does (an
		// operand prints that of a 1 anyway, and a 0 there has no width)
		bool scalar = false;
	};
	std::vector<type_scope> type_scopes;
	// A term printed as the whole text (a term of the history, `%1: x^y`,
	// or its normal form) is a typing scope of its own, as an atom is:
	// read back alone, `x^y` over bv[8] is tau. It takes the type of its
	// first free variable the same way (type_scopes), also when it is
	// that variable alone: `x` for the sbf term `x | x` is tau. The name of
	// a solution is printed outside this mode; its typed value follows it.
	const tref scalar_root = [&]() -> tref {
		if (!pretty_printer_read_back_types || pretty_printer_all_types)
			return nullptr;
		const tref r = this->get();
		return get(r).is(bf) ? r : nullptr;
	}();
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
	auto rule_mark = [](tref x) {
		const auto& n = get(x);
		if (n.value.ext == 0) return false;
		if (arith_overflow_off || n.is(bf_cast) || !n.has_child())
			return true;
		for (tref c : n.children())
			if (get(c).get_ba_type() != n.get_ba_type()) return true;
		return false;
	};
	const bool off_text = (pretty_printer_read_back_types
		|| pretty_printer_all_types)
		&& get(this->get()).find_top(rule_mark) != nullptr;
	// the width of the type @p ty, if it has one
	auto type_width = [](size_t ty) -> std::optional<size_t> {
		if (!ty || is_untyped<node>(ty)) return std::nullopt;
		tref type_tree = ba_types<node>::type_tree_or_null(ty);
		if (!type_tree) return std::nullopt;
		auto w = pack_type_width<node>(ty, type_tree);
		if (!w) return std::nullopt;
		return static_cast<size_t>(*w);
	};
	// the type of the term @p b (a bf), or of what it holds
	auto bf_type = [](tref b) {
		const auto& n = get(b);
		size_t ty = n.get_ba_type();
		if ((!ty || is_untyped<node>(ty)) && n.has_child())
			ty = n.first_tree().get_ba_type();
		return ty;
	};
	// How a cast from or to a floating-point type is written. In a typed tree
	// it keeps the bits, and `(T) x` would read back as the conversion of the
	// number, so it is written with bits(x) and frombits(b); over the call of
	// an operation of its own type it is not written at all.
	enum class float_cast { no, hidden, bits, frombits, rebits };
	auto float_cast_of = [&bf_type](const tau& c) {
		if (!c.is(bf_cast) || c.value.data == cast_written
			|| !c.has_child())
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
	};
	auto is_exact_cast = [](const tau& c) {
		return c.is(bf_cast) && c.value.ext != 0;
	};
	auto is_exact_op = [](const tau& c) {
		if (c.value.ext == 0) return false;
		switch (c.get_type()) {
			case bf_add: case bf_sub: case bf_mul: case bf_min:
			case bf_max: case bf_shl: case bf_shr: case bf_div:
			case bf_mod:
				return true;
			default: return false;
		}
	};
	// Whether the reference @p r is a signed operator written as a call,
	// `neg(x)` or `abs(x)`. No definition types its operand, which is a term
	// of the atom, as those of `-` are.
	auto is_operator_call = [](tref r) {
		if (!r || !get(r).is(tau::ref)) return false;
		const auto& c = get(r);
		if (c.children_size() != 2 || !c[0].is(sym) || !c[1].is(ref_args)
			|| c[1].children_size() != 1) return false;
		const std::string name = c[0].get_string();
		return name == "neg" || name == "abs";
	};
	// the arguments (ref_arg), entered so far, that are scopes of their own:
	// of such an operator under `overflow off`, and of other calls
	std::unordered_set<tref> operator_args, call_args;
	auto is_argument = [&](tref ref, tref parent) {
		return parent && get(ref).is(bf) && call_args.contains(parent); };
	auto is_signed = [](size_t ty) {
		return ty && !is_untyped<node>(ty) && !pack_ends_order<node>(ty);
	};
	// An annotation in the count of a signed shift gives no type to
	// the shifted term, and conversely.
	auto separate_amount = [&](tref ref, const tau& p) {
		return (p.is(bf_shl) || p.is(bf_shr)) && p.children_size() == 2
			&& p.second() == ref && is_signed(bf_type(p.first()));
	};
	// An operand with its own type scope. A count stored at the signed
	// working type prints as a bare number and needs no scope.
	auto is_exact_operand = [&](tref ref, tref parent) {
		if (!parent || !get(ref).is(bf)) return false;
		if (operator_args.contains(parent)) return true;
		const auto& p = get(parent);
		if (separate_amount(ref, p)) return !is_signed(bf_type(ref));
		return off_text && is_exact_op(p) && !((p.is(bf_shl) || p.is(bf_shr))
			&& p.children_size() == 2 && p[1].get() == ref);
	};
	// the operand (a bf) of the cast @p c
	auto cast_operand = [](const tau& c) -> tref {
		tref r = nullptr;
		for (tref ch : c.children()) if (get(ch).is(bf)) r = ch;
		return r;
	};
	// the operands of the operator @p c whose widths give its width: both,
	// or the shifted term of a shift (its amount adds a number)
	auto op_operands = [](const tau& c) {
		trefs ch = c.get_children();
		if ((c.is(bf_shl) || c.is(bf_shr)) && ch.size() > 1) ch.resize(1);
		return ch;
	};
	// the decimal digits of the constant @p c as it prints (its source or
	// its value), with the sign of a negative one, empty when it is written
	// otherwise (`#b...`): a width is only given to a number written in
	// decimal
	auto decimal_text = [](const tau& c) -> std::string {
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
	};
	// Whether @p ref, a child of the operator @p p, is the written amount of a
	// shift of a signed value. The tree gives it the type of that value, but it is
	// the number its bits say (shift_counts_apart) and prints as that, without a
	// type: with one it would read as a signed amount, which is refused.
	auto is_bare_amount = [&](tref ref, const tau& p) {
		const auto& a = get(ref);
		return (p.is(bf_shl) || p.is(bf_shr)) && p.children_size() == 2
			&& p[1].get() == ref && a.is(bf) && a.has_child()
			&& (a[0].is(ba_constant) || a[0].is(bf_t))
			&& is_signed(a[0].get_ba_type());
	};
	// The text of the constant @p c of such an amount.
	auto amount_text = [&](const tau& c) {
		std::string s = c.is(bf_t) ? "-1" : decimal_text(c);
		const auto w = type_width(c.get_ba_type());
		if (s.starts_with("-") && w && *w < 64 && s.size() < 20)
			// (4 over int[3] has the bits of -4)
			s = std::to_string((uint64_t{ 1 } << *w)
				- std::stoull(s.substr(1)));
		else if (tref src = tt(c.get()) | source | tt::ref; s.empty() && src)
			s = get(src).get_string();
		return "{ " + s + " }";
	};
	// The least width a type like @p ty needs to hold the number written
	// @p s: a signed type takes one bit for the sign, but for -2^k, whose
	// magnitude alone has k + 1 bits.
	auto width_needed = [&](const std::string& s, size_t ty)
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
	};
	// The constant held by the term @p b printed at the width @p target,
	// narrower than its type, when its value fits: that type. A constant
	// folded from a cast of the rule (`{ 200 }:bv[9]` after `x =
	// {200}:bv[8]`) would widen its operator printed at its own width, and
	// so would a 0 that prints its type (`(bv[4]) (0:bv[4]-z:bv[4])`).
	auto narrowed_const = [&](tref b, size_t target) -> size_t {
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
	};
	// the written amount of the shift whose amount is the term @p b
	auto amount_of = [&](tref b) -> std::optional<size_t> {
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
	};
	// The type of the text of the term @p b printed where any type that
	// holds its value will do (an operand of an operator of the rule, the
	// operand of a cast), as the rule of `overflow off` reads it; nullopt
	// when not known (a 0 or 1 prints its type or not by its place).
	// Computed by free_type below.
	std::unordered_map<tref, std::optional<size_t>> free_types;
	auto known_free_type = [&](tref b) -> std::optional<size_t> {
		auto it = free_types.find(b);
		return it == free_types.end() ? std::nullopt : it->second;
	};
	// whether every number of the type @p from is one of the type @p to
	auto holds_all = [&](size_t from, size_t to) {
		const auto f = type_width(from), t = type_width(to);
		if (from == to) return true;
		if (!f || !t) return false;
		if (is_signed(from) == is_signed(to)) return *f <= *t;
		return is_signed(to) && *f < *t;
	};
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
	auto plan_op = [&](const tau& c, size_t ty) {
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
			if (wa) pl.known = true, pl.type = like(
				c.is(bf_shl) ? *wa + *k : *wa, is_signed(*ta));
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
		const bool sgn = sa || sb || c.is(bf_sub);
		const size_t wa = *na + (sa != sb && !sa ? 1 : 0);
		const size_t wb = *nb + (sa != sb && !sb ? 1 : 0);
		switch (c.get_type()) {
			case bf_add: case bf_sub:
				pl.type = like(std::max(wa, wb) + 1, sgn); break;
			case bf_mul: pl.type = like(wa + wb, sgn); break;
			// the least number divided by -1 takes one bit more
			case bf_div: pl.type = like(wa + (sgn ? 1 : 0), sgn); break;
			case bf_mod: pl.type = like(wb, sgn); break;
			default:     pl.type = like(std::max(wa, wb), sgn); // min, max
		}
		return pl;
	};
	// the free type of @p b, its operands' computed already
	auto free_type_of = [&](tref b) -> std::optional<size_t> {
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
	};
	// Computed with a stack of its own: a term is as deep as the input
	// writes it.
	auto free_type = [&](tref root) -> std::optional<size_t> {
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
	};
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
	auto arith_frame_of = [&](tref ref, tref parent) {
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
	};
	// the frame of the term @p ref when it is the one being printed
	auto arith_frame_at = [&](tref ref) -> const arith_frame* {
		if (!off_text || arith_frames.empty()) return nullptr;
		const arith_frame& f = arith_frames.back();
		const auto& b = get(f.ref);
		return b.has_child() && b.first() == ref ? &f : nullptr;
	};
	auto is_atom = [](size_t nt) {
		switch (nt) {
			case bf_interval: case bf_eq: case bf_neq: case bf_lt:
			case bf_nlt: case bf_lteq: case bf_nlteq: case bf_gt:
			case bf_ngt: case bf_gteq: case bf_ngteq:
			case bf_float_test: return true;
			default: return false;
		}
	};
	auto carries_type = [&](tref r) {
		std::vector<tref> todo{ r };
		while (!todo.empty()) {
			const auto& n = get(todo.back());
			todo.pop_back();
			if (n.is(ba_constant) || n.is(typed)) return true;
			if (n.is(variable)) {
				const size_t ty = n.get_ba_type();
				if (ty && !is_untyped<node>(ty)
					&& !is_tau_type<node>(ty)) return true;
			}
			for (tref c : n.children())
				if (!is_bare_amount(c, n)) todo.push_back(c);
		}
		return false;
	};
	// Whether the text of the node @p r may end in a type annotation
	// (`x:sbf`, `{ a }:bv[8]`, `s[t]:sbf`): the rightmost path of the
	// node reaches a typed node, a constant or a variable that is printed
	// with a type. A `:` written right after it, as the separator of a
	// conditional, would read as part of that annotation.
	auto ends_in_type = [&](tref r) {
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
	};
	// the output position right after the last type, which outlives
	// type_printed: closing a bf_and clears that one
	size_t written = 0, type_end = 0;
	// the last characters written, for the words a space would complete
	std::string last_text;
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
	auto is_prefix_word = [](const std::string& s) {
		static const std::set<std::string> words = { "G", "A", "E", "O",
			"H", "F", "always", "sometimes", "once", "historically" };
		return words.contains(s);
	};
	// whether @p name begins with a prefix word and goes on with what can
	// start a term (a letter, `0`, `1`): `G1` reads as `always 1`, `Gx` as
	// `always x`, `Go1[0]` as `always o1[0]`; `G2` reads as one name
	auto starts_with_prefix_word = [&](const std::string& name) {
		for (size_t k = 1; k < name.size(); ++k) {
			if (!is_prefix_word(name.substr(0, k))) continue;
			const unsigned char c = static_cast<unsigned char>(name[k]);
			if (std::isalpha(c) || c == '0' || c == '1') return true;
		}
		return false;
	};
	typename node::type last_quant_nt = nul;
	std::unordered_map<tref, size_t> chpos; // child positions if tracked
	int_t bound_var_id_offset = get_max_var_name_b_id<node>(get());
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
	auto quant_binder = [](const tau& c) -> const std::string* {
		const bool quant = c.is(wff_all) || c.is(wff_ex) || c.is(bf_fall)
			|| c.is(bf_fex);
		if (quant && c.has_child() && c[0].is(variable) && c[0].has_child()
			&& c[0][0].is(var_name)) return &c[0][0].get_string();
		return nullptr;
	};
	// The names that the quantifiers around the node being printed bind,
	// innermost last. A variable is bound by the name only inside the body
	// of its quantifier: a functional binder (fex, fall) keeps its written
	// name, which a free variable of another type can share, and the
	// binder's type does not reach that free variable
	// (`x:bv[1] != 0 && (fex x:sbf x) != 0` reads its free x as bv[1]).
	std::vector<std::string> scope_binders;
	auto in_scope = [](const std::vector<std::string>& names,
		const std::string& nm)
	{
		return std::find(names.begin(), names.end(), nm) != names.end();
	};
	auto collect_binders = [&](tref n) {
		if (const std::string* nm = quant_binder(tau::get(n));
			nm && !is_bound_var_name(*nm)
			&& !is_readable_var_name(*nm, pretty_printer_charvar))
				renamed_binders.insert(*nm);
	};
	pre_order<node>(get()).visit_unique(collect_binders);
	auto collect_free = [&](tref n) {
		const auto& c = tau::get(n);
		if (!c.is(variable) || !c.has_child() || !c[0].is(var_name)) return;
		const std::string& nm = c[0].get_string();
		if (!is_bound_var_name(nm) && !renamed_binders.contains(nm))
			used_names.insert(nm);
	};
	pre_order<node>(get()).visit_unique(collect_free);
	// Whether a part of the atom @p r outside a cast prints a type in the
	// default mode: a `{ ... }` constant, an annotation, a stream, a cast
	// (its target type), an annotated variable, an uninterpreted constant
	// that is not tau; or a bound variable that is not tau, which its binder
	// or the body of its quantifier types (body_types_binder). A 0, a 1 and
	// a free variable print none. The operand of a cast is a typing scope of
	// its own, so it gives the atom no type; the arguments of a call are
	// asked with @p calls only, and never those of a bound function, whose
	// binder types them.
	// A variable is bound when a quantifier around the atom
	// (scope_binders) or one in the atom above it binds its name.
	// An operator of the width rule gives the type of its value.
	auto atom_gives_type = [&](tref r, bool calls) {
		std::vector<std::string> bound(scope_binders);
		// each node to visit with the number of names of bound in scope
		// at it: the depth first walk keeps the names of the quantifiers
		// on the path to the node in that prefix of bound
		std::vector<std::pair<tref, size_t>> todo{
			{ r, bound.size() } };
		while (!todo.empty()) {
			const auto [m, scope] = todo.back();
			todo.pop_back();
			// the operand of neg and abs is a term of the atom, which has a
			// width of its own under `overflow off`
			const bool op = is_operator_call(m);
			if (op && arith_overflow_off) return true;
			if (op || (calls && get(m).is(ref_args))) {
				for (tref arg : (op ? get(m)[1] : get(m)).children())
					for (tref c : get(arg).children())
						todo.push_back({ c, scope });
				continue;
			}
			const auto& n = get(m);
			bound.resize(scope);
			if (n.is(ba_constant) || n.is(typed) || n.is(bf_cast)
				|| (off_text && is_exact_op(n)))
				return true;
			// the binder of a function prints its type (function_binders)
			if (n.is(application)) if (tref f
				= second_order::applied_variable<node>(m); f
				&& get(f).has_child() && get(f)[0].is(var_name)
				&& in_scope(bound, get(f)[0].get_string())) return true;
			if (n.is(ref_args)) continue;
			if (n.is(variable) && n.has_child()) {
				const auto& c = n[0];
				if (c.is(io_var)) return true;
				for (tref ch : n.children())
					if (get(ch).is(typed)) return true;
				const size_t ty = n.get_ba_type();
				const bool not_tau = ty && !is_untyped<node>(ty)
					&& !is_tau_type<node>(ty);
				if (not_tau && (c.is(uconst_name) || (c.is(var_name)
					&& in_scope(bound, c.get_string()))))
						return true;
				continue;
			}
			if (const std::string* nm = quant_binder(n))
				bound.push_back(*nm);
			for (tref c : n.children())
				if ((!n.is(application) || !get(c).is(ref_args))
					&& !separate_amount(c, n))
						todo.push_back({ c, bound.size() });
		}
		return false;
	};
	// Whether the atom or term @p r, which prints no type itself, has a free
	// variable that can, also in the arguments of a call (type_scopes).
	auto has_free_variable = [&](tref r) {
		return get(r).find_top_until([&](tref m) {
			const auto& n = get(m);
			if (!n.is(variable) || !n.has_child() || !n[0].is(var_name))
				return false;
			const size_t ty = n.get_ba_type();
			return ty && !is_untyped<node>(ty) && !is_tau_type<node>(ty);
		}, [&](tref m) {
			return get(m).is(offsets)
				|| second_order::is_application<node>(m);
		}) != nullptr;
	};
	// The scope of types the atom, term, operand or argument @p r opens.
	auto open_type_scope = [&](tref r, bool operand, bool argument) {
		type_scope s;
		s.operand = operand, s.argument = argument, s.calls = in_call;
		if (pretty_printer_read_back_types && !pretty_printer_all_types) {
			s.in_calls = !in_definition && !arith_overflow_off;
			s.needs = !atom_gives_type(r, s.in_calls);
			s.scalar = s.needs && s.in_calls && !operand
				&& !has_free_variable(r);
		}
		type_scopes.push_back(s);
	};
	// Whether a type is still to be printed for the scope being printed, and
	// here is a place for it.
	auto scope_needs_type = [&] {
		if (type_scopes.empty() || in_cast || in_application) return false;
		const type_scope& s = type_scopes.back();
		return s.needs && (s.in_calls || in_call == s.calls);
	};
	auto bound_name = [&](const std::string& internal) {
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
	};

	// nt: the child's type, pt: the parent's type, right: the child is the
	// parent's right operand. A child is wrapped when the parent binds
	// tighter; a right operand is also wrapped when it sits on the same
	// left-chaining level as the parent (`a - (b - c)`, `a + (b - c)`,
	// `a * (b / c)`, `a >> (b << c)`), since the grammar chains those
	// levels left to right and an unwrapped right operand would re-parse
	// as the left-chained tree.
	auto is_to_wrap = [](size_t nt, size_t pt, bool right = false) {
		static const std::set<size_t> no_wrap_for = {
			bf_ref, bf_neg, ba_constant, bf_t,
			bf_f, wff_ref, wff_neg, wff_t, wff_f, constraint, capture,
			variable, ref_args, start, bf_min, bf_max, bf_float_op,
			bf_float_test
		};
		// priority map (lower number = higher priority)
		static const std::map<size_t, size_t> prio = {
			{ start,                0 },
			{ help_cmd,            50 },
			{ normalize_cmd,       50 },
			{ run_cmd,             50 },
			{ solve_cmd,           50 },
			{ dnf_cmd,             50 },
			{ cnf_cmd,             50 },
			{ pnf_cmd,             50 },
			{ nnf_cmd,             50 },
			{ mnf_cmd,             50 },
			{ onf_cmd,             50 },
			{ inst_cmd,            50 },
			{ subst_cmd,           50 },
			{ def_rr_cmd,          50 },
			{ def_list_cmd,        50 },
			{ history_list_cmd,    50 },
			{ history_print_cmd,   50 },
			{ history_store_cmd,   50 },
			{ sat_cmd,             50 },
			{ spec,                50 },
			{ main,                60 },
			{ ref,                 80 },
			// the semantic operators bind more loosely than every
			// syntactic one, ||| the loosest
			{ wff_sem_or,         380 },
			{ wff_sem_and,        390 },
			{ wff_conditional,    400 },
			{ wff_ex,             430 },
			{ wff_all,            430 },
			{ wff_imply,          450 },
			{ wff_rimply,         455 },
			{ wff_equiv,          460 },
			{ wff_or,             470 },
			{ wff_xor,            475 },
			{ wff_and,            480 },
			// the grammar binds U / R / W / S / T looser than the
			// prefix operators
			{ wff_until,          495 },
			{ wff_release,        495 },
			{ wff_weak_until,     495 },
			{ wff_since,          495 },
			{ wff_trigger,        495 },
			{ wff_neg,            500 },
			{ wff_sometimes,      500 },
			{ wff_always,         500 },
			{ wff_semantic_neg,   500 },
			{ bf_interval,        501 },
			{ bf_eq,              502 },
			{ bf_neq,             503 },
			{ bf_lt,              504 },
			{ bf_nlt,             505 },
			{ bf_lteq,            506 },
			{ bf_nlteq,           507 },
			{ bf_gt,              508 },
			{ bf_ngt,             509 },
			{ bf_gteq,            510 },
			{ bf_ngteq,           511 },
			{ wff,                580 },
			{ bf_fall,            700 },
			{ bf_fex,             710 },
			// the three braced groups of the README's precedence table
			// share one level each and chain left to right
			{ bf_shr,             711 },
			{ bf_shl,             711 },
			{ bf_add,             713 },
			{ bf_sub,             713 },
			{ bf_mod,             715 },
			{ bf_mul,             715 },
			{ bf_div,             715 },
			{ bf_nor,             718 },
			{ bf_xnor,            719 },
			{ bf_nand,            720 },
			{ bf_or,              721 },
			{ bf_xor,             730 },
			{ bf_and,             740 },
			// a cast takes a complement as its operand and a
			// complement takes no cast (bf_cast_oprnd lists bf_neg,
			// bf_neg_oprnd does not list bf_cast): `(bv[2]) x'` casts
			// `x'`, and the complement of a cast is `((bv[2]) x)'`
			{ bf_cast,            745 },
			{ bf_neg,             750 },
			{ bf,                 790 },
			{ rec_relation,       900 },
			{ ref_args,           900 },
			// call-style, self-delimiting like ref_args
			{ bf_min,             900 },
			{ bf_max,             900 },
			{ bf_float_op,        900 },
			{ bf_float_test,      900 },
		};

		// their relative binding and associativity are not worth relying
		// on: a binary temporal operand, or a negated one, is always wrapped
		static const std::set<size_t> binary_temporal = {
			wff_until, wff_release, wff_weak_until, wff_since, wff_trigger };
		if (binary_temporal.contains(pt)
			&& (binary_temporal.contains(nt) || nt == wff_neg))
			return true;
		if (no_wrap_for.find(nt) != no_wrap_for.end())
			return false;
		// `-5 = x` would re-parse with `-5` as a literal
		if (pt == wff_semantic_neg) return true;
		auto p_it = prio.find(pt);
		auto n_it = prio.find(nt);
		if (p_it == prio.end() || n_it == prio.end()) {
			LOG_DEBUG << "No print priority set, not wrapped: "
				<< (p_it == prio.end() ? node::name(pt)
							: node::name(nt));
			return false;
		}
		// std::cerr << "\n"
		// 	<< node::name(parent_type) << " vs " << node::name(node_type)
		// 	//<< "(" << parent_type << ")
		// 	<< " " << parent_it->second
		// 	<< (parent_it->second > node_it->second
		// 		? " > " : " <= ")
		// 	<< node_it->second
		// 	// << " (" << node_type << ")"
		// 	<< "\n";
		if (p_it->second > n_it->second) return true;
		// NAND, NOR and XNOR chain left too (bf "!&" (bf & ~bf_nand)).
		// NAND and NOR are not associative: `a !& (b !& c)` is not
		// `(a !& b) !& c`. XNOR is, but the other grouping is another
		// tree, and the text keeps the tree.
		static const std::set<size_t> left_chaining = {
			bf_shr, bf_shl, bf_add, bf_sub, bf_mod, bf_mul, bf_div,
			bf_nand, bf_nor, bf_xnor };
		// `->`, `<-` and `<->` group to the right: the parser reads
		// `a <-> b <-> c` as `a <-> (b <-> c)`, so `(a <-> b) <-> c`
		// keeps its parentheses
		static const std::set<size_t> right_chaining = {
			wff_imply, wff_rimply, wff_equiv };
		if (p_it->second != n_it->second) return false;
		return right ? left_chaining.contains(pt)
			: right_chaining.contains(pt);
	};

	auto indent = [&depth, &os]() {
		if (!pretty_printer_indenting) return;
		for (size_t i = 0; i < depth; ++i) os << "\t";
	};
	auto break_line = [&os, &indent]() {
		if (!pretty_printer_indenting) return;
		os << "\n", indent();
	};
	// auto break_if_needed = [&break_line](size_t nt) -> bool {
	// 	static const std::vector<size_t> breaks = {
	// 		wff_and, wff_or, wff_xor, wff_imply, wff_equiv,
	// 		wff_all, wff_ex
	// 	};
	// 	if (!pretty_printer_indenting) return false;
	// 	if (find(breaks.begin(), breaks.end(), nt)
	// 		!= breaks.end()) return break_line(), true;
	// 	return false;
	// };
	auto inc_indent = [&](size_t nt) {
		static const std::vector<size_t> indents = {
			wff_sometimes, wff_always, wff_conditional,
			wff_all, wff_ex, wff_imply, wff_equiv
		};
		bool ret = pretty_printer_indenting &&
			find(indents.begin(), indents.end(), nt)
							!= indents.end();
		if (ret) depth++;
		return ret;
	};

	// The colors, not their codes: TC gives a code, or nothing when colors
	// are off, at each print, so a print follows the switch in force.
	using idni::term::color;
	static const std::map<size_t, color> hl_colors = {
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
	auto syntax_highlight = [&](size_t nt) {
		if (!pretty_printer_highlighting) return false;
		if (auto it = hl_colors.find(nt); it == hl_colors.end())
			return false;
		else return hl_path.push_back(nt), os << TC(it->second), true;
	};

	auto out = [&](const auto& what) {
		std::stringstream ss; std::string str = (ss << what, ss.str());
		if (str.size()) last_written_char = str[str.size()-1];
		written += str.size();
		last_text += str;
		if (last_text.size() > 8)
			last_text.erase(0, last_text.size() - 8);
		since_wff += str.size();
		if (since_wff_head.size() < 16) since_wff_head += str.substr(0,
			std::min(str.size(), 16 - since_wff_head.size()));
#ifdef PRETTY_PRINTER_LOGGING_ENABLED
		std::cerr << "<" << str << ">";
#endif
		os << str;
	};

	// The name that the text of the wff or bf node @p n starts with when
	// that node is a plain variable (no stream, no constant) or a call; ""
	// otherwise. @p call tells a call, whose name a '(' follows.
	auto leading_name = [&](tref n, bool& call) -> std::string {
		call = false;
		const auto& c = get(n);
		if (!c.has_child()) return "";
		const auto& f = c[0];
		if (f.is(variable)) {
			// a stream by the name of its base (`Go1` of `Go1[0]`)
			if (f.has_child() && f[0].is(io_var) && f[0].has_child())
				return f[0][0].get_string();
			if (!f.has_child() || !f[0].is(var_name)) return "";
			const std::string& s = f[0].get_string();
			// a bound variable prints as b<digits>
			return is_bound_var_name(s) ? std::string("b") : s;
		}
		if ((f.is(bf_ref) || f.is(wff_ref)) && f.has_child()) {
			const auto& r = f[0];
			if (!r.has_child() || !r[0].is(sym)) return "";
			call = true;
			return r[0].get_string();
		}
		return "";
	};
	// Whether the wff or bf node @p n, of type @p nt, is a variable or a
	// call written at the start of a formula whose name would read as a
	// prefix operator applied to the rest (`G1 = 0`, `G(x) = 0`, `Gp(x)`):
	// it is then written in parentheses.
	auto reads_as_prefix = [&](tref n, size_t nt) {
		if (nt == bf && since_wff != 0) return false;
		bool call = false;
		const std::string name = leading_name(n, call);
		if (name.empty()) return false;
		return starts_with_prefix_word(name)
			|| (call && is_prefix_word(name));
	};
	// Whether the wff or bf node @p n is a call with a fallback that is a
	// formula or a term, used as an operand of the node type @p pnt. The
	// fallback extends as far to the right as the grammar lets it, so
	// `(f(y) fallback T) && z = 0` printed without its parentheses reads as
	// `f(y) fallback (T && z = 0)`.
	// tail[n]: nothing is written after the node n until the end of the
	// text or a closing parenthesis, so a fallback at its end takes in
	// nothing (`T && p() fallback F`). Set on entering each node.
	std::unordered_map<tref, bool> tail;
	auto set_tail = [&](tref n, tref parent) {
		if (!parent) { tail[n] = true; return; }
		const auto& par = get(parent);
		static const std::set<size_t> suffixed = { bf_neg, ref_args,
			ref_arg, bf_min, bf_max, bf_float_op, bf_float_test, offsets,
			constraint };
		const trefs ch = par.get_children();
		const bool last = !ch.empty() && ch.back() == n;
		tail[n] = last && !suffixed.contains(par.get_type())
			&& (tail[parent] || wraps.contains(parent));
	};
	auto is_fallback_operand = [&](tref n, size_t pnt) {
		static const std::set<size_t> operators = {
			wff_and, wff_or, wff_xor, wff_imply, wff_rimply, wff_equiv,
			wff_neg, wff_conditional, wff_all, wff_ex, wff_always,
			wff_sometimes, wff_until, wff_release,
			wff_weak_until, wff_since, wff_trigger, wff_semantic_neg,
			bf_interval, bf_eq, bf_neq, bf_lt, bf_nlt, bf_lteq, bf_nlteq,
			bf_gt, bf_ngt, bf_gteq, bf_ngteq,
			bf_and, bf_or, bf_xor, bf_nand, bf_nor, bf_xnor, bf_add,
			bf_sub, bf_mul, bf_div, bf_mod, bf_shl, bf_shr, bf_neg,
			bf_cast, bf_fall, bf_fex };
		static const std::set<size_t> term_operators = {
			bf_and, bf_or, bf_xor, bf_nand, bf_nor, bf_xnor, bf_add,
			bf_sub, bf_mul, bf_div, bf_mod, bf_shl, bf_shr, bf_neg,
			bf_cast, bf_fall, bf_fex };
		if (!operators.contains(pnt) || tail[n]) return false;
		const auto& c = get(n);
		if (!c.has_child() || !(c[0].is(bf_ref) || c[0].is(wff_ref))
			|| !c[0].has_child()) return false;
		for (tref ch : c[0][0].children()) {
			const auto& fb = get(ch);
			if (!fb.is(fp_fallback)) continue;
			// `first` and `last` end where the word ends in a formula,
			// but in a term they also read as a product of one-letter
			// variables, which a term operator after them extends:
			// `r() fallback firstc`, `r() fallback first^1`
			if (fb.has_child() && (fb[0].is(first_sym)
				|| fb[0].is(last_sym))) return term_operators.contains(pnt);
			return true;
		}
		return false;
	};

	// The argument lists being printed that belong to an application.
	std::unordered_set<tref> applications;
	// Those of an operator written by its values (so_written.h).
	std::unordered_set<tref> steps;
	// The function of the application being entered: its node has the type of
	// the algebra, which is not the function's, and its binder prints its own.
	tref applied = nullptr;
	// The variables that quantifiers bind to functions, with the types that
	// their applications give: the node has the type of the algebra only.
	const bool has_functions = second_order::has_application<node>(this->get());
	std::unordered_map<tref, std::string> function_binders;
	std::unordered_set<tref> not_printed;
	// The constant of the written amount being entered (is_bare_amount).
	tref bare_amount = nullptr;
	auto on_enter = [&](tref ref, tref parent) {
		DBG(assert(ref != nullptr);)
		const auto& t = get(ref);
		size_t nt = t.get_type();
		size_t pnt = parent ? get(parent).get_type() : nul;
		set_tail(ref, parent);
#ifdef PRETTY_PRINTER_LOGGING_ENABLED
		std::cerr << "[" << node::name(nt)
			  << " " << node::name(pnt) << "]";
		// t.print_in_line(std::cerr << "<") << ">";
#endif
		if (inc_indent(nt)) indented.insert(ref);
		if (pretty_printer_all_types && is_atom(nt))
			atom_typed.push_back(carries_type(ref));
		if (nt == rec_relation) ++in_definition;
		if (is_operator_call(ref)) {
			if (arith_overflow_off) operator_args.insert(t[1].first());
		} else if (nt == tau::ref && !in_definition
			&& (pnt == wff_ref || arith_overflow_off)
			&& !second_order::is_application<node>(ref))
				for (tref c : t.children()) if (get(c).is(ref_args))
					for (tref arg : get(c).children())
						call_args.insert(arg);
		if (const bool operand = is_exact_operand(ref, parent),
				argument = is_argument(ref, parent);
			operand || argument || is_atom(nt) || ref == scalar_root)
				open_type_scope(ref, operand, argument);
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
		if (syntax_highlight(nt)) highlighted.insert(ref);

		// track the position of the child for on_between
		auto track_chpos = [&]() { chpos[ref] = 0; };

		switch (nt) {
			case bf_f:              out('0'); break;
			case bf_t:
				if (ref == bare_amount) {
					bare_amount = nullptr;
					out(amount_text(t));
					break;
				}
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
						break;
					}
				}
				out('1'); break;
			case BDD_ID:            out(t.data()); break;
			case wff_f:             out('F'); break;
			case wff_t:             out('T'); break;
			case wff_neg:           out("!");
						last_quant_nt = nul; break;
			case wff_semantic_neg:  out("-");
						last_quant_nt = nul; break;
			case console_sym:       out("console"); break;
			case first_sym:         out("first"); break;
			case last_sym:          out("last"); break;
			case weak_mark:         out("*"); break;
			case fp_fallback:       out(" fallback "); break;
			// wraps
			case ref_args:
						// f(x), kept as a call `apply(f, x)`
						// (so_link.h), is written as it was typed
						if (parent && second_order::is_application<node>(
							parent)) applications.insert(ref),
								applied = second_order
									::applied_variable<node>(parent);
						else applications.erase(ref), out("(");
						if (parent && get(parent).child_is(sym)
							&& get(parent)[0].get_string()
								== second_order::apply_step)
									steps.insert(ref);
						else steps.erase(ref);
						if (applications.contains(ref)) ++in_application;
						// the head of a definition types its
						// parameters itself (in_def_head)
						if (parent && parent == def_head
							&& !def_head_done)
							++in_def_head;
						else if (!is_operator_call(parent)) ++in_call;
						break;
			case constraint:
			case subtype:
			case offsets:           out("["); break;
			case offset:            if (pnt == io_var) out("[");
						break;
			case ba_constant: {
				// A value of type tau that is an expression, a term over
				// literals the operations built, has no source and
				// prints as its term, without braces or type: braces
				// around a term of type tau are a syntax error. The
				// constant `1` or `0` written so is a literal.
				if (ref == bare_amount) {
					bare_amount = nullptr;
					out(amount_text(t));
					break;
				}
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
					break;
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
				break;
			}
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
			case bf:
				// an operator of the width rule that prints under a
				// cast to its own width stands there as that cast
				if (parent && (is_to_wrap(off_text && nt == bf
						&& arith_frames.back().how
							== arith_print::op_cast
						? size_t{ bf_cast }
						: t.first_tree().get_type(),
					pnt, get(parent).children_size() == 2
						&& get(parent)[1].get() == ref)
					|| reads_as_prefix(ref, nt)
					|| is_fallback_operand(ref, pnt)
					// the grammar reads `a ? b : c ? d : e` as
					// `a ? b : (c ? d : e)`: a conditional that is the
					// condition of another keeps its
					// parentheses
					|| (pnt == wff_conditional
						&& t.child_is(wff_conditional)
						&& chpos.contains(parent) && chpos[parent] == 0)
					// a then-branch that ends in a type annotation is
					// followed by the separator `:`, which would read
					// as part of the annotation (`{ a }:sbf : y = 0`
					// as the variable `sbf` of the type `y`)
					|| (pnt == wff_conditional && chpos.contains(parent)
						&& chpos[parent] == 1 && ends_in_type(ref))))
				{
					wraps.insert(ref), out("(");
					last_quant_nt = nul;
					if (static_cast<node::type>(nt) == wff)
							depth++, break_line();
				}
				// a formula begins here, after its parenthesis
				if (static_cast<node::type>(nt) == wff)
					since_wff = 0, since_wff_head.clear();
				break;

			case wff_all:
				if (last_quant_nt == wff_all) out(", ");
				else last_quant_nt = wff_all, out("all ");
				break;
			case wff_ex:
				if (last_quant_nt == wff_ex) out(", ");
				else last_quant_nt = wff_ex, out("ex ");
				break;
			case bf_fall:
				if (last_quant_nt == bf_fall) out(", ");
				else last_quant_nt = bf_fall, out("fall ");
				break;
			case bf_fex:
				if (last_quant_nt == bf_fex) out(", ");
				else last_quant_nt = bf_fex, out("fex ");
				break;

			case bf_cast: {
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
				break;
			}

			case bf_min:            out("min("); break;
			case bf_max:            out("max("); break;
			case bf_float_op:
			case bf_float_test: {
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
				break;
			}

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
			case subst_group:       track_chpos(); out("["); break;
			case wff_conditional:   track_chpos(); break;
			/*case ba_constant:
				if (auto first = tau::tt(ref) | tt::first | tt::ref; first) out(first);
				else out(t.get_bv_constant());
				out(" : ");
				out(tau::get(t.get_ba_type_tree()));
				break;*/
			case source: break; // is printed from bf_constant
			case member_name: {
				// Each segment of a member_path is written `.name` (the
				// grammar's own separator); inside a type_def's `tuple`
				// `member` (member_name typed), there is no leading dot.
				if (pnt == member_path) out(".");
				out(t.get_string());
				break;
			}
			case var_name:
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
				break;
			case tau_parser::type:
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
					return false;
				}
				out(t.get_string());
				// the algebras of a type of functions or operators,
				// `bf[2]<sbf>`, `hemi<bv[4],sbf>`
				if (t.child_is(tau_parser::type)) out("<");
				break;
			// an operator as it was typed, before it is linked
			// (so_link_operators.h)
			case step_op:           out("hemi("); break;
			case gh_op:             out("("); break;
			case lh_op:             out("{ "); break;
			default:
				if (is_string_nt(nt)) {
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
				else if (is_digital_nt(nt)) out(t.data());
				else if (t.is_integer()) out(t.get_integer());
		}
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
	};
	auto on_between = [&](tref left, tref parent) {
		auto is_conj_next_wrapped = [&](const tau& n) {
			tref tmp = n.get();
			// Find left-most conjunction, since this is printed next
			while (get(tmp).child_is(bf_and)) tmp = get(tmp)[0][0].get();
			// Check if node is wrapped
			if (is_to_wrap(get(tmp)[0].get_type(), bf_and)) return true;
			// Check if node is a wrapped negation
			else if (get(tmp).child_is(bf_neg)) {
				return is_to_wrap(get(tmp)[0][0][0].get_type(), bf_neg);
			} else return false;
		};
		// The two conjuncts that meet where a conjunction is written: the
		// last conjunct of its left operand, and the first of its right
		// operand, looking through the complements written after it.
		auto last_conjunct = [&](tref n) {
			while (get(n).child_is(bf_and)) n = get(n)[0][1].get();
			return n;
		};
		auto first_conjunct = [&](tref n) {
			while (true) {
				const auto& c = get(n);
				if (c.child_is(bf_and)) n = c[0][0].get();
				else if (c.child_is(bf_neg) && !is_to_wrap(
					c[0][0][0].get_type(), bf_neg))
						n = c[0][0].get();
				else return n;
			}
		};
		if (parent == nullptr) return true;
		const auto& t = get(left), p = get(parent);
		size_t pnt = p.get_type();
#ifdef PRETTY_PRINTER_LOGGING_ENABLED
		size_t nt = t.get_type();
		std::cerr << "[|" << node::name(nt)
			  << " "  << node::name(pnt) << "] \n";
#endif
		// increment the position of the child
		auto inc_chpos = [&chpos, &parent]() { return chpos[parent]++;};
		// clear tracking of the child position
		auto chpos_end = [&chpos, &parent]() { chpos.erase(parent); };

		// The name the text of the right operand @p n of a conjunction
		// starts with: its first conjunct, through the complements
		// written after it
		auto next_name = [&](tref n) {
			while (true) {
				const auto& c = get(n);
				if (c.child_is(bf_and) || c.child_is(bf_neg))
					n = c[0][0].get();
				else break;
			}
			bool call = false;
			return leading_name(n, call);
		};
		// Whether the text @p head that starts a formula and is a part of
		// a longer prefix word becomes that word and more with the name
		// @p next written after it without a sign: `alway` and `s1` spell
		// `always1`, read as `always 1`. A name that ends the word
		// (`alway` and `s`) needs none: the word is then a whole text so
		// far, which keeps the sign of the next conjunction.
		auto completes_prefix_word = [](const std::string& head,
			const std::string& next)
		{
			if (head.empty() || next.empty()) return false;
			const std::string s = head + next;
			for (const std::string w : { "always", "sometimes", "once",
				"historically" })
				if (head.size() < w.size() && s.size() > w.size()
					&& s.compare(0, w.size(), w) == 0) return true;
			return false;
		};
		switch (pnt) {
			case bf_and: {
				// A conjunction is written as `&`, as a space or as
				// nothing (`xy`). It is written as nothing or a space
				// only where the text reads back as the same two
				// conjuncts; that is decided from the two conjuncts that
				// meet (l, r) and the text before:
				// - a name on the left and a stream, a call, `min`,
				//   `max`, `0` or `1` on the right fuse into one token
				//   (`io1[t]`, `xmin(y, z)'`, `a0`): a space, or `&`
				//   after `ex` or `all`, which a space makes a binder;
				// - a member of a tuple on the left ends in a word, not
				//   in one letter: `x.a` and `y` fuse into the member
				//   `ay` of x: a space, or `&` before a parenthesis;
				// - `0` or `1` is no right operand of a conjunction
				//   without a sign (`x'1`): a space; its complement is
				//   one (`x'0'` reads back);
				// - a name on the left and a parenthesis on the right,
				//   through any complements after it, read as a call
				//   (`z(x|y)''`): `&`;
				// - a cast is no operand of a conjunction without a sign,
				//   on either side (`x(bv[8]) y` is a call of `x`,
				//   `(bv[8]) yx` does not parse): `&`.
				const bool after_name = isalnum(static_cast<unsigned char>(
					last_written_char)) || last_written_char == '_';
				const auto& l = get(last_conjunct(left));
				const auto& r = get(first_conjunct(p[1].get()));
				// the first conjunct on the right, not looking through
				// complements
				tref rd = p[1].get();
				while (get(rd).child_is(bf_and)) rd = get(rd)[0][0].get();
				const bool bit_alone = get(rd).child_is(bf_t)
					|| get(rd).child_is(bf_f);
				const bool bit = r.child_is(bf_t) || r.child_is(bf_f);
				// a parenthesis opens the text on the right, however
				// many complements follow its closing one
				tref rp = rd;
				while (get(rp).child_is(bf_neg)) rp = get(rp)[0][0].get();
				const bool paren_next = rp != rd
					&& is_to_wrap(get(rp)[0].get_type(), bf_neg);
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
				const bool wrapped_next = is_conj_next_wrapped(p[1])
					|| (after_name && paren_next);
				// Text that starts a formula and is a prefix word so far
				// (`G` in `Gx = 0`, `always` spelled by the variables a,
				// l, w, a, y, s) reads as that prefix operator whatever
				// follows, a space included: such a conjunction keeps
				// its sign.
				if (!pretty_printer_charvar
					|| l.child_is(bf_cast) || r.child_is(bf_cast)
					|| (since_wff == since_wff_head.size()
						&& (is_prefix_word(since_wff_head)
						|| completes_prefix_word(since_wff_head,
							next_name(p[1].get())))))
						out("&");
				else if (type_printed || (type_end && type_end == written)
					|| isdigit(static_cast<unsigned char>(last_written_char))
					|| t.child_is(tau::ba_constant)
					|| bit_alone || (after_member && !wrapped_next)
					|| (after_name && (stream || bit
						|| r.child_is(bf_min) || r.child_is(bf_max)
						|| r.child_is(bf_float_op)
						|| r.child_is(bf_ref)))) {
					// a space after letters ending in `ex` or `all`
					// (`e x`, `f e x`, `a l l`) reads as a quantifier
					// over what follows: `ex i[0]:tau y = 0`
					const auto ends = [&](const std::string& w) {
						return last_text.size() >= w.size()
							&& last_text.compare(last_text.size()
								- w.size(), w.size(), w) == 0;
					};
					out(ends("ex") || ends("all") ? "&" : " ");
				}
				else if (wrapped_next) out("&");
				last_quant_nt = nul;
				break;
			}
			case bf_or:             out("|");
						last_quant_nt = nul; break;
			case bf_xor:            out("^");
						last_quant_nt = nul; break;
			case bf_eq:             out(" = ");
						last_quant_nt = nul; break;
			case bf_neq:            out(" != ");
						last_quant_nt = nul; break;
			case bf_lteq:           out(" <= ");
						last_quant_nt = nul; break;
			case bf_nlteq:          out(" !<= ");
						last_quant_nt = nul; break;
			case bf_gt:             out(" > ");
						last_quant_nt = nul; break;
			case bf_ngt:            out(" !> ");
						last_quant_nt = nul; break;
			case bf_gteq:           out(" >= ");
						last_quant_nt = nul; break;
			case bf_ngteq:          out(" !>= ");
						last_quant_nt = nul; break;
			case bf_lt:             out(" < ");
						last_quant_nt = nul; break;
			case bf_nlt:            out(" !< ");
						last_quant_nt = nul; break;

			case bf_add:            out("+"); last_quant_nt = nul; break;
			case bf_sub:            out("-"); last_quant_nt = nul; break;
			case bf_mul:            out("*"); last_quant_nt = nul; break;
			case bf_div:            out("/"); last_quant_nt = nul; break;
			case bf_mod:            out("%"); last_quant_nt = nul; break;
			case bf_nand:           out("!&"); last_quant_nt = nul; break;
			case bf_nor:            out("!|"); last_quant_nt = nul; break;
			case bf_xnor:           out("!^"); last_quant_nt = nul; break;
			case bf_shl:            out("<<"); last_quant_nt = nul; break;
			case bf_shr:            out(">>"); last_quant_nt = nul; break;

			case ctn_neq:           out(" != "); break;
			case ctn_eq:            out(" = "); break;
			case ctn_gteq:          out(" >= "); break;
			case ctn_gt:            out(" > "); break;
			case ctn_lteq:          out(" <= "); break;
			case ctn_lt:            out(" < "); break;

			case wff_and:           out(" && ");
						last_quant_nt = nul; break;
			case wff_sem_and:       out(" &&& ");
						last_quant_nt = nul; break;
			case wff_sem_or:        out(" ||| ");
						last_quant_nt = nul; break;
			case wff_or:            out(" || ");
						last_quant_nt = nul; break;
			case wff_xor:           out(" ^^ ");
						last_quant_nt = nul; break;
			case wff_imply:         out(" -> ");
						last_quant_nt = nul;  break;
			case wff_rimply:        out(" <- ");
						last_quant_nt = nul;  break;
			case wff_equiv:         out(" <-> ");
						last_quant_nt = nul; break;
			case wff_until:         out(" U ");
						last_quant_nt = nul; break;
			case wff_release:       out(" R ");
						last_quant_nt = nul; break;
			case wff_weak_until:    out(" W ");
						last_quant_nt = nul; break;
			case wff_since:         out(" S ");
						last_quant_nt = nul; break;
			case wff_trigger:       out(" T ");
						last_quant_nt = nul; break;

			case bf_interval:       out(" <= "); last_quant_nt = nul; break;

			case op_pair:           out(" -> "); break;
			case step_op:
			case gh_op:             out(", "); break;
			case lh_op:             out(" }:"); break;
			case op_call:           if (p.children_size() < 3
							|| t.is(typed)) out("(");
						break;
			case tau_parser::type:  out(t.is(tau_parser::type) ? "," : "<");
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
				if (applications.contains(parent)
					&& p.first() == left) { out("("); break; }
				// @step(p, a, q, b, t) is hemi(p -> a, q -> b)(t)
				if (steps.contains(parent)) {
					const auto args = p.get_children();
					const auto i = std::ranges::find(args, left)
						- args.begin();
					out(i + 2 == std::ssize(args) ? ")("
						: i % 2 == 0 ? " -> " : ", ");
					break;
				}
				[[fallthrough]];
			case bf_min:
			case bf_max:
			case bf_float_test:
			case offsets:
			case type_parents:      // ", "-separated type_name list
			case tuple:             out(", "); // ", "-separated member list
						// a separator ends a quantifier chain
						last_quant_nt = nul; break;
			case shift:             out("-"); break;
			case fwd_shift:         out("+"); break;
			case variable:
			case ba_constant:       break;

			case wff_all:
			case wff_ex:
			case bf_fall:
			case bf_fex:
				if (!t.right_sibling_tree()
					.child_is(last_quant_nt)) out(" ");
				break;

			case cli:               out(". "); break;
			case wff_conditional:
				if (inc_chpos()) chpos_end(), out(" : ");
				else out(" ? ");
				last_quant_nt = nul;
				break;

			case definitions:
			case spec:              out(" "); last_quant_nt = nul; break;

			// the command symbol prints with the command itself
			case onf_cmd:           if (!t.is(onf_sym)) out(" "); break;
			case set_cmd:           if (!t.is(set_sym)) out(" "); break;
			case inst_cmd:          if (!t.is(inst_sym)) out(" "); break;
			case subst_cmd:         if (!t.is(subst_sym)) out(" "); break;
			// match / replace, match / replace, ...
			case inst_group:
			case subst_group:
				out(inc_chpos() % 2 ? ", " : " / ");
				break;
		};
		return true;
	};
	// Whether the body @p body of a quantifier gives its bound variable
	// @p var its type back when the text is read without the binder's
	// annotation. Inference gives a variable one type in its scope, taken
	// from an atom where it stands beside something typed: a `{ ... }`
	// constant, an annotation, a stream, or a cast (of its target type).
	// The operand of a cast is a typing scope of its own, typed before the
	// atom around it: an occurrence of the variable there takes nothing
	// from outside the cast, so the binder needs its annotation
	// (`all b1:bv[1] (bv[2]) b1 = 0 && b1 = i[0]:bv[1]`).
	auto body_types_binder = [&](tref body, tref var) {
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
			if (!is_atom(c.get_type())) {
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
				// (an operand of the width rule is a scope as the operand
				// of a cast is)
				const bool exact = (off_text && is_exact_op(d))
					|| (arith_overflow_off && is_operator_call(m));
				if (!in_cast && (d.is(ba_constant) || d.is(typed)
					|| d.is(bf_cast) || exact || (d.is(variable)
						&& d.has_child() && d[0].is(io_var))))
							typed_part = true;
				for (tref ch : d.children()) if (!separate_amount(ch, d))
					parts.push_back({ ch, in_cast || d.is(bf_cast)
						|| exact });
			}
			if (has_var && typed_part) given = true;
		}
		return given && !under_cast;
	};
	auto on_leave = [&](tref ref, tref parent) {
		const auto& t = get(ref);
		size_t nt = t.get_type(),
			pnt = parent ? get(parent).get_type() : nul;
#ifdef PRETTY_PRINTER_LOGGING_ENABLED
		std::cerr << "\n\t[/" << node::name(nt)
			  << " "      << node::name(pnt) << "]";
#endif
		// t.print_tree( << "leaving: ") << "\n";
		if (pretty_printer_all_types && is_atom(nt)) atom_typed.pop_back();
		if (nt == rec_relation) --in_definition;
		if (is_exact_operand(ref, parent) || is_argument(ref, parent)
			|| is_atom(nt) || ref == scalar_root) type_scopes.pop_back();
		if (quant_binder(t)) scope_binders.pop_back();
		if (off_text && nt == bf) {
			if (arith_frames.back().how == arith_print::op_cast)
				out(")"), --in_cast;
			arith_frames.pop_back();
		}
		switch (nt) {
			case bf_cast: {
				--in_cast;
				const auto how = float_cast_of(t);
				if (how == float_cast::no || how == float_cast::hidden)
					break;
				out(how == float_cast::rebits ? "))" : ")");
				// a bare `float` is no type to write: its format is given
				// by the position
				if (how != float_cast::bits)
					if (tref type_tree = ba_types<node>::type_tree_or_null(
						t.get_ba_type()); type_tree
						&& get(type_tree)[0].children_size() == 2)
							out(get(type_tree));
				break;
			}
			case bf_neg:            out("'");
						last_quant_nt = nul; break;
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
			case subst_group:       chpos.erase(ref); out("]"); break;
			case type_parents:      out(")"); break;
			case tuple:             out("}"); break;
			case offset:            if (pnt == io_var) out("]");
						break;
			case tau_parser::type:  if (t.has_child() && get(t.get_children()
							.back()).is(tau_parser::type)) out(">");
						break;
			case step_op:
			case op_call:           out(")"); break;
			case gh_op:             out("):gh"); break;
			case op_comp:           out("'"); break;
			case ref_args:          out(")");
						if (applications.contains(ref)) --in_application;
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
			case bf_t: {
				// (printed with its type already)
				if (t.is(bf_t) && is_signed(t.get_ba_type())) break;
				// a 0 at the width that gives its operator its own
				// (off_text, op_plan)
				if (const arith_frame* f = arith_frame_at(ref);
					f && f->how == arith_print::const_narrow)
				{
					if (tref type_tree = ba_types<node>
						::type_tree_or_null(f->type); type_tree)
							out(get(type_tree)), type_printed = true;
					break;
				}
				// pretty_printer_all_types: the type of a typed 0 or 1
				// (`1:bv[2]`), which inference keeps in the node as it does
				// for a variable. Printed without it, a core of constants
				// only, `1+1 = 0`, reads back as tau, which has no
				// arithmetic. The default type, tau, needs none, and
				// neither does a constant whose atom carries the type
				// elsewhere (atom_typed).
				// A 0 or 1 in a term printed as the whole text for the
				// user (scalar_root) that nothing else in it types, as
				// `%1: 1` for `{ #b11 }:bv[2]`: read back alone it is tau,
				// so it prints its type as a variable there does
				// (type_scopes). So does one that is an argument, or in an
				// atom where no variable can give the type, and a 1 that is
				// an operand of the width rule; a 0 there is the number 0,
				// which has no width.
				const bool scalar_free = scope_needs_type()
					&& ((scalar_root && type_scopes.size() == 1)
						|| (type_scopes.back().operand && nt == bf_t)
						|| type_scopes.back().argument
						|| type_scopes.back().scalar);
				if (!pretty_printer_all_types && in_cast == 0
					&& !scalar_free) break;
				if (in_cast == 0 && !scalar_free && !atom_typed.empty()
					&& atom_typed.back()) break;
				const size_t ty = t.get_ba_type();
				if (!ty || is_untyped<node>(ty) || is_tau_type<node>(ty))
					break;
				if (tref type_tree = ba_types<node>::type_tree_or_null(ty)) {
					out(get(type_tree));
					type_printed = true;
					if (scalar_free) type_scopes.back().needs = false;
				}
				break;
			}
			case variable: {
				if (ref == applied) { applied = nullptr; break; }
				if ((pnt == wff_ex || pnt == wff_all)
					&& function_binders.contains(ref))
				{
					out(":" + function_binders.at(ref));
					type_printed = true;
					break;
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
				const bool binder = (pnt == wff_all || pnt == wff_ex
					|| pnt == bf_fall || pnt == bf_fex)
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
				// any variable alone does, scalar_root).
				const tref root = this->get();
				const bool alone = ref == root || (get(root).is(bf)
					&& get(root).children_size() == 1
					&& get(root).first() == ref);
				bool path = false;
				for (tref c : t.children())
					if (get(c).is(member_path)) path = true;
				const bool member = !alone && t.has_child()
					&& get(t.first()).is(var_name)
					&& (path || get(t.first()).get_string().find('.')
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
					|| pnt == fwd_shift) break;
				bool annotated = false;
				for (tref c : t.children())
					if (get(c).is(typed)) annotated = true;
				const size_t ty = t.get_ba_type();
				if (annotated || !ty || is_untyped<node>(ty)
					|| is_tau_type<node>(ty)) break;
				if (tref type_tree = ba_types<node>::type_tree_or_null(ty)) {
					out(get(type_tree));
					type_printed = true;
					if (atom_free) type_scopes.back().needs = false;
				}
				break;
			}
			case io_var: {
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
				break;
			}
			case bf_and:
				if (type_printed) type_end = written;
				type_printed = false;
				break;
			case bf:
			case wff:
				if (wraps.find(ref) != wraps.end()) {
					wraps.erase(ref), out(")");
					last_quant_nt = nul;
					if (static_cast<node::type>(nt) == wff)
							depth--, break_line();
				}
				break;
		}
		if (pretty_printer_highlighting
			&& highlighted.find(ref) != highlighted.end())
		{
			hl_path.pop_back(), os << TC.CLEAR();
			if (hl_path.size()) os << TC(hl_colors.at(hl_path.back()));
			highlighted.erase(ref);
		}
		if (pretty_printer_indenting
			&& indented.find(ref) != indented.end())
				depth--, indented.erase(ref);
	};
	auto is_printed = [&](tref n) { return !not_printed.contains(n); };
	pre_order<node>(this->get()).visit(on_enter, is_printed,
						on_leave, on_between);
	return os;
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__TAU_TREE_PRINTERS_TMPL_H__
