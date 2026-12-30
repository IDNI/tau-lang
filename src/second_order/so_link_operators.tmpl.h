// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file so_link_operators.tmpl.h
 * @brief Template implementations for so_link_operators.h.
 */

#ifndef __IDNI__TAU__SECOND_ORDER__SO_LINK_OPERATORS_TMPL_H__
#define __IDNI__TAU__SECOND_ORDER__SO_LINK_OPERATORS_TMPL_H__
#include "so_link_operators.h"

#include <algorithm>
#include <deque>
#include <functional>
#include <iterator>
#include <limits>

#include "../engine_streams.h"
#include "../heuristics/modular_word.h"
#include "../ltl_aba_limits.h"
#include "../natural_bits.h"
#include "../parse_error_hint.h"
#include "so_link_terms.h"

namespace idni::tau_lang {
template <NodeType node> bool nonzero_word(tref word);
template <NodeType node> constexpr bool inference_atom(size_t nt);
// The parser and the two readings of a trace finish linking together.
template <NodeType node>
result<tref> functions_linked(tref root, bool asks, const std::vector<htref>* heads);
}

namespace idni::tau_lang::second_order {

template <NodeType node>
bool names_value(tref v) {
	using tau = tree<node>;
	const auto& t = tau::get(v);
	return t.is(tau::variable) && t.has_child() && t[0].is(tau::var_name)
		&& t[0].get_string().starts_with(value_prefix);
}

template <NodeType node>
tref value_names_apart(tref n) {
	using tau = tree<node>;
	if (!n || !tau::get(n).find_top(names_value<node>)) return n;
	// A null entry means never bound. The original name denotes itself
	// outside its first scope too, so only later binders need restoring.
	std::map<std::string_view, tref> now;
	for (tref v : tau::get(n).select_all(names_value<node>))
		now.emplace(tau::get(v)[0].get_string(), nullptr);
	subtree_unordered_set<node> plain;      // without a name of a value
	size_t last = 0, met = 0;
	std::function<tref(tref)> rec = [&](tref x) -> tref {
		x = tau::trim_right_sibling(x);
		if (plain.contains(x)) return x;
		const auto& t = tau::get(x);
		if (names_value<node>(x)) {
			++met;
			tref name = now.at(t[0].get_string());
			if (!name || tau::get(name).get_string_id() == t[0].get_string_id()) return x;
			trefs ch = t.get_children();
			ch[0] = name;
			return tau::get(t.value, ch);
		}
		const size_t before = met;
		tref outer = nullptr;
		if (is_logical_or_functional_quant<node>(x) && names_value<node>(t.first())) {
			auto& name = now.at(t[0][0].get_string());
			if (!name) name = t[0].first();
			else {
				std::string own;
				do own = value_prefix + std::to_string(++last); while (now.contains(own));
				outer = std::exchange(name, tau::build_var_name(own));
			}
		}
		trefs ch = t.get_children();
		bool same = true;
		for (tref& c : ch) {
			tref old = c;
			c = rec(c);
			same = same && c == tau::trim_right_sibling(old);
		}
		if (outer) now.at(t[0][0].get_string()) = outer;
		if (met == before) plain.insert(x);
		return same ? x : tau::get(t.value, ch);
	};
	return rec(n);
}

template <NodeType node>
bool is_operator_variable(tref v) {
	using tau = tree<node>;
	const auto& t = tau::get(v);
	return t.is(tau::variable) && t.child_is(tau::var_name)
		&& (t[0].get_string().ends_with(domain_suffix)
			|| t[0].get_string().ends_with(range_suffix));
}

namespace detail {

// Both a deferred application and the lexical name of a function
// constant have all their reads in their arguments. Walk through them
// when looking for a call that could hide a read at another step.
enum class refs { all, opaque };

template <NodeType node>
const std::string* ref_symbol(tref n, refs which = refs::all) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	if (!t.is(tau::ref) || !t.child_is(tau::sym)) return nullptr;
	const auto& name = t[0].get_string();
	return which == refs::opaque && (is_adjacent_call(name)
		|| function_syntax<node>::constant_name(name)) ? nullptr : &name;
}

} // namespace detail

template <NodeType node>
bool is_constant_operator(tref n) {
	const auto* s = detail::ref_symbol<node>(n);
	return s && is_constant_operator(*s);
}

template <NodeType node>
bool is_operator_call(tref n) {
	const auto* s = detail::ref_symbol<node>(n);
	return s && (is_operator_name(*s) || is_constant_operator(*s) || *s == apply_in || *s == apply_out
		|| *s == apply_step || is_adjacent_call(*s));
}

template <NodeType node>
bool is_step_call(tref n) {
	const auto* s = detail::ref_symbol<node>(n);
	return s && *s == apply_step;
}

template <NodeType node>
bool is_operator_atom(tref n) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	if (!t.is(tau::wff) || !t.child_is(tau::wff_ref)) return false;
	const auto* s = detail::ref_symbol<node>(t[0].first());
	return s && is_operator_name(*s);
}

template <NodeType node>
bool has_operator(tref n) {
	return n && tree<node>::get(n).find_top(is_operator_atom<node>) != nullptr;
}

template <NodeType node>
bool holds_operator_value(tref n, const std::string& name) {
	using tau = tree<node>;
	// An image can also occur in the argument of another named image.
	return n && tau::get(n).find_top([key = name + "("](tref x) {
		const auto& t = tau::get(x);
		return t.is(tau::uconst_name) && t.get_string().contains(key);
	}) != nullptr;
}

template <NodeType node>
trefs free_operators(tref n) {
	return detail::free_heads<node>(n, [](tref x) {
		const auto* s = detail::ref_symbol<node>(x);
		return s && (*s == apply_in || *s == apply_out);
	}, is_quantifier<node>);
}

namespace detail {

inline std::string missing_algebra(const std::string& h, bool domain,
	const std::string& kind)
{
	const std::string example = kind == "gh" || kind == "lh"
		? "<bf<sbf>[1->1],bf<sbf>[1->1]>" : "<sbf,sbf>";
	return "the algebra of the " + std::string(domain ? "arguments" : "values")
		+ " of the operator " + h + " is not known: write both, as in "
		+ h + ":" + kind + example;
}

} // namespace detail

template <NodeType node>
std::string unknown_operator_algebra(tref v) {
	const std::string f = tree<node>::get(v)[0].get_string();
	return detail::missing_algebra(f.substr(0, f.find('@')),
		f.ends_with(domain_suffix), "hemi");
}

template <NodeType node>
std::string operator_part(tref v) {
	using tau = tree<node>;
	if (tau::get(v).is(tau::bf)) v = tau::get(v).first();
	if (names_value<node>(v)) return "the value of an operator";
	if (!is_operator_variable<node>(v)) return {};
	const std::string f = tau::get(v)[0].get_string();
	return "the " + std::string(f.ends_with(domain_suffix) ? "argument"
		: "value") + " of the operator " + f.substr(0, f.find('@'));
}

namespace detail {

/// What both parts of the pass build and read.
template <NodeType node>
struct operator_syntax : function_syntax<node> {
	using function_syntax<node>::name_of;
	using function_syntax<node>::annotation;
	using function_syntax<node>::text;
	using function_syntax<node>::type_text;
	using tau = tree<node>;
	std::optional<std::string> error;
	void fail(const std::string& what) { if (!error) error = what; }

	/// Does @p n hold or apply what is called @p name, or a part of the operator?
	static bool mentions(tref n, const std::string& name, bool parts = true) {
		const auto part = name + "@";
		return tau::get(n).find_top_until([&](tref x) {
			const std::string s = function_syntax<node>::used_name(x);
			return s == name || (parts && s.starts_with(part));
		}, [&](tref x) {
			return is_logical_or_functional_quant<node>(x)
				&& name_of(tau::get(x).first()) == name;
		}) != nullptr;
	}

	/// The reserved atom or function term for this declaration.
	static std::string_view operator_name(tref type) {
		if (!type) return {};
		const std::string& s = tau::get(type).get_string();
		return s == "hemi" ? apply_hemi : s == "hom" ? apply_hom
			: s == "xhemi" ? apply_xhemi : s == "gh" ? term_subst
			: s == "lh" ? term_kernel : "";
	}
	/// The algebras in the type of an operator: none, or two.
	static std::pair<tref, tref> algebras_of(tref type) {
		tref domain = nullptr;
		for (tref c : tau::get(type).children()) if (tau::get(c).is(tau::type)) {
			if (domain) return { domain, c };
			domain = c;
		}
		return { domain, domain };
	}

	/// An algebra as an operator sees it: that of the functions of n arguments
	/// over a base, or the base itself.
	struct shape {
		bool functions = false;
		bool bits = false;     // sbf[n]: the values at 0 and 1 are 0 and 1
		size_t n = 0;
		tref type = nullptr;   // as it is written, and its base; or nullptr
		tref base = nullptr;
	};
	/// @p type read as the domain or range of the operator called @p name.
	shape shape_of(const std::string& name, tref type) {
		shape s{ .type = type, .base = type };
		if (!type) return s;
		const auto& kind = tau::get(type).get_string();
		auto [n, inner] = this->type_parts(type);
		s.n = n.value_or(0);
		s.bits = kind == "sbf" && s.n;
		s.functions = kind == "bf" || s.bits;
		for (tref a : { type, inner }) if (a) {
			if (!operator_name(a).empty()) fail("the operator " + name + " maps "
				"operators. An operator type has no Boolean operations in Tau. "
				"Use a Boolean algebra on each side, as in hemi<sbf,sbf>");
			else if (const auto& of = tau::get(a).get_string();
				of == "int" || of == "float")
					fail("an operator is a map between Boolean algebras, and "
						"the values of " + of + " in the type of the operator "
						+ name + " are numbers: take bv[n] for their bits");
		}
		if (!s.functions) s.n = 0;
		else if (!s.n) fail("the type of the operator " + name + " says a function "
			"without its number of arguments: write it, as in bf<sbf>[1->1]");
		if (s.functions) s.base = s.bits ? named_type("sbf") : inner;
		if (s.functions && inner && linker<node>::is_function_type(inner)) {
			// A point of a function over functions lists the outer
			// arguments followed by the inner ones (operator_term::argument).
			shape part = shape_of(name, inner);
			s.n += part.n;
			s.bits = part.bits;
			s.base = part.base;
		} else if (s.base && pack_type_is_non_aba_omcat<node>(this->type_id(s.base)))
			fail("the operator " + name + " needs two Boolean algebras. "
				"Use an element type such as sbf or bv[2] in place of "
				+ type_text(s.base));
		return s;
	}
	shape result_shape(const std::string& name, tref type) {
		shape s = shape_of(name, type);
		if (s.functions) for (tref c : tau::get(type).children())
			if (tau::get(c).is(tau::type) && linker<node>::is_function_type(c))
				fail("the result of " + name + " has nested function type "
					+ type_text(type) + ". Write one table with the outer "
					"arguments first, as in " + type_text(named_type(
						s.bits ? "sbf" : "bf", s.n, s.bits ? nullptr : s.base)));
		return s;
	}
	/// A gh and an lh keep the elements that the functions are over: h(c & f) is
	/// c & h(f). So the values of @p name from D to C are functions over the
	/// algebra of its arguments, and over 0 and 1 only when these are.
	void check_scalars(const std::string& name, const std::string& kind,
		const shape& D, const shape& C)
	{
		const bool other = !D.bits && D.base && C.base
			&& type_text(D.base) != type_text(C.base);
		if (D.functions && ((C.bits && !D.bits) || other)) fail("the operator "
			+ name + " of type " + kind + " maps functions over "
			+ (D.base ? type_text(D.base) : std::string("an algebra")) + " and "
			"keeps its elements, so its values are functions over the same "
			"algebra, not of type " + type_text(C.type));
	}
	/// The type called @p name, with a number and a base if they are given.
	static tref named_type(const std::string& name, size_t n = 0,
		tref base = nullptr)
	{
		trefs ch;
		if (n) ch.push_back(tau::get(tau::subtype, tau::get_num(n)));
		if (base) ch.push_back(base);
		return tau::get(node(tau::type, dict(name)), ch);
	}

	static size_t word_width(tref type) {
		return type && tau::get(type).get_string() == "bv"
			? function_syntax<node>::type_parts(type).first.value_or(0) : 0;
	}
	// Before inference a literal still holds its source. Afterwards the
	// arithmetic pass knows the value and any extensions it introduced.
	static bool nonzero(tref d) {
		const auto& t = tau::get(d);
		if (t.child_is(tau::ba_constant) && t[0].child_is(tau::source)) {
			const size_t width = word_width(annotation(t.first(), t.get_ba_type()));
			if (!width) return false;
			const auto value = natural_bits::numeral(t[0][0].get_string());
			return value && !value->is_zero() && value->bit_width() <= width;
		}
		if (t.get_ba_type() && !is_untyped<node>(t.get_ba_type()))
			return nonzero_word<node>(d);
		return t.child_is(tau::bf_t) || (t.child_is(tau::bf_or)
			&& (nonzero(t[0].first()) || nonzero(t[0].second())));
	}
	// The overflow mode is not known here. A widening word cast is
	// total in either mode, even when the operand needs a guard of its own.
	static bool partial_operation(tref x) {
		const auto& t = tau::get(x);
		if (t.is(tau::bf_div) || t.is(tau::bf_mod)) return !nonzero(t.second());
		if (!t.is(tau::bf_cast)) return false;
		if (t.value.data != cast_written) return t.value.data == cast_partial;
		const auto& source = t[0];
		const size_t from = word_width(annotation(source.first(),
			source.get_ba_type() ? source.get_ba_type() : source[0].get_ba_type()));
		return !from || from > word_width(annotation(x, t.get_ba_type()));
	}
	static bool can_lack_value(tref n, bool streams = false) {
		return tau::get(n).find_top([streams](tref x) {
			return partial_operation(x) || (streams && tau::get(x).is(tau::io_var));
		}) != nullptr;
	}
	static const std::string* term_symbol(tref n) {
		const auto& t = tau::get(n);
		return t.is(tau::bf) && t.has_child()
			? function_syntax<node>::local_call(t.first()) : nullptr;
	}

	static tref bf(tref x) { return tau::get(tau::bf, x); }
	static tref bit_term(bool one, tref type = nullptr) {
		const auto nt = one ? tau::bf_t : tau::bf_f;
		return bf(type ? tau::get(nt, tau::get(tau::typed, type))
			: tau::get(nt));
	}
	static tref at_point(const shape& domain, tref arg, const point& p) {
		if (!domain.functions) return arg;
		trefs at{ arg };
		for (bool bit : p.bits) at.push_back(bit_term(bit, domain.base));
		return operator_term<node>::build(term_point, domain.n, 0, at, domain.bits);
	}
	static tref term(const typename node::type& nt, tref a, tref b) {
		return bf(tau::get(nt, a, b)); }
	/// A formula of the kind @p nt with the parts @p a and @p b.
	static tref make(const typename node::type& nt, tref a, tref b) {
		return tau::get(tau::wff, tau::get(nt, a, b)); }
	static tref both(tref a, tref b) {
		return a ? make(tau::wff_and, a, b) : b; }
	/// The images of disjoint pieces of 1 under a hom partition 1. In a
	/// constant's facts the new image stands first, in a table it stands last.
	static tref partition(tref says, size_t count, const auto& image, bool newest_first) {
		tref all = nullptr;
		for (size_t i = 0; i < count; ++i) {
			tref y = image(i);
			for (size_t j = 0; j < i; ++j) says = both(says, make(tau::bf_eq,
				newest_first ? term(tau::bf_and, y, image(j))
					: term(tau::bf_and, image(j), y), bit_term(false)));
			all = all ? term(tau::bf_or, all, y) : y;
		}
		return all ? both(says, make(tau::bf_eq, all, bit_term(true))) : says;
	}
	static tref variable(tref name, tref type) {
		return type ? tau::get(tau::variable, name, tau::get(tau::typed, type))
			: tau::get(tau::variable, name);
	}
	static tref variable(const std::string& name, tref type = nullptr) {
		return variable(tau::build_var_name(name), type); }
	static tref call(const std::string& name, const trefs& args) {
		return bf(tau::get(tau::bf_ref, tau::build_ref(name, args))); }
};

/// A term or a definition, before linking. A variable of the head or
/// a quantifier is local to its body. A predicate or indexed reference
/// still calls a definition even if a local variable has that spelling.
template <NodeType node>
struct operator_definitions : function_syntax<node> {
	using tau = tree<node>;
	using function_syntax<node>::name_of;
	struct effects {
		bool temporal = false, external = false, missing = false, partial = false;
		trefs constants{};
	};
	struct inputs {
		bool temporal = false, external = false, moving = false, partial = false;
		trefs calls;
	};
	// Present each use to the reader with its lexical origin. A reader
	// can mark a use for the calls enclosing it. A mark cannot reach a
	// sibling or escape the definition being read.
	enum class origin { variable, application, definition, time, partial };
	static void walk(tref root, tref head, const auto& outside, const auto& read) {
		std::multiset<std::string> bound;
		if (head) for (tref v : tau::get(head).select_all(is<node, tau::variable>))
			bound.insert(name_of(v));
		auto visit = [&](auto& self, tref x, bool term) -> bool {
			const auto& t = tau::get(x);
			if (is_logical_or_functional_quant<node>(x)) {
				auto i = bound.insert(name_of(t.first()));
				const bool found = self(self, t.second(), false);
				bound.erase(i);
				return found;
			}
			if (t.is(tau::variable)) {
				if (t.child_is(tau::uconst_name)) return false;
				if (!t.child_is(tau::io_var)) {
					const auto name = name_of(x);
					if (function_syntax<node>::constant_name(name)
						|| bound.contains(name) || outside(name)) return false;
				}
				return read(x, origin::variable, bound, false);
			}
			if (t.is(tau::offsets)) return false;
			bool below = false;
			if (t.is(tau::bf_ref) && function_syntax<node>::stream_call(t)) {
				// Visit the arguments and the stream, never a definition.
				for (tref c : t[0].children()) below |= self(self, c, false);
				return self(self, t.second(), false) || below;
			}
			for (tref c : t.children()) below |= self(self, c, t.is(tau::bf_ref));
			if (const auto* f = ref_symbol<node>(x); f && !f->starts_with('@')) {
				if (term && plain_call_args<node>(x)) {
					if (function_syntax<node>::constant_name(*f) || bound.contains(*f)) return below;
					if (outside(*f)) return read(x, origin::application, bound, below) || below;
				}
				return read(x, origin::definition, bound, below) || below;
			}
			if (is_temporal_quantifier<node>(x) || t.is(tau::wff_once)
				|| t.is(tau::wff_historically)) read(x, origin::time, bound, below);
			if (head && operator_syntax<node>::partial_operation(x))
				read(x, origin::partial, bound, below);
			return below;
		};
		// A definition whose whole body is f(x) has no term wrapper yet.
		visit(visit, root, head != nullptr);
	}
	static inputs inspect(tref root, tref head, const auto& outside) {
		inputs out;
		walk(root, head, outside, [&](tref x, origin from, const auto&, bool) {
			if (from == origin::definition) out.calls.push_back(x);
			else if (from == origin::time) out.temporal = true;
			else if (from == origin::partial) out.partial = true;
			else if (from == origin::variable) {
				out.external = true;
				const auto& v = tau::get(x);
				if (!v.child_is(tau::io_var) || v[0].children_size() < 2
					|| !is_io_initial<node>(x)) out.moving = true;
			}
			return false;
		});
		return out;
	}

	// Build the visible index only if an operator needs a definition.
	// Session replacement and fixed-point precedence are the tree's own.
	using signature = typename function_syntax<node>::signature;
	struct rule {
		signature sig;
		tref head, body;
		std::optional<inputs> reads{};
	};
	std::map<rr_sig, std::vector<rule>> families;
	std::map<signature, effects> known;
	trefs local;
	bool indexed = false, reset = false;

	void read(tref n) {
		if (tau::get(n).is(tau::cli)) return;
		const trefs defs = tau::get(n).select_all(is<node, tau::rec_relation>);
		if (defs.empty()) return;
		local.insert(local.end(), defs.begin(), defs.end());
		indexed = false;
	}
	/// A command sees earlier definitions on the line. Definitions local
	/// to its specification disappear when the command ends.
	tref line(tref n, const auto& visit) {
		return map_children<node>(n, [&](tref c) {
			const auto& t = tau::get(c);
			const size_t before = local.size();
			read(c);
			tref out = visit(c);
			if (t.find_top(is<node, tau::reset_cmd>)) {
				reset = true;
				local.clear();
				indexed = false;
			} else if (local.size() != before && t.find_top(is<node, tau::spec>)) {
				local.resize(before);
				indexed = false;
			}
			return out;
		});
	}
	void index() {
		families.clear();
		known.clear();
		auto add = [&](const auto& rules) {
			for (const auto& [head, body] : rules) {
				tref h = tau::get(head->get()).find_top(is<node, tau::ref>);
				if (!h) continue;
				auto s = get_indexed_sig<node>(h);
				families[s.sig].push_back({ std::move(s), h, body->get() });
			}
		};
		const auto& session = definitions<node>::instance();
		if (local.empty() && !reset) add(session.get_sym_defs());
		else {
			auto all = reset ? decltype(session.placed()){} : session.placed();
			for (tref d : local) {
				const auto& t = tau::get(d);
				all.put({ tau::geth(t.first()), tau::geth(t.second()) });
			}
			add(all.rules);
		}
		indexed = true;
	}

	// A linked call stores its head as a variable of the result algebra.
	// It is not a second, scalar use. In particular an adjacent call can
	// still learn its kind from another reached body.
	static trefs constant_uses(tref root) {
		trefs uses;
		subtree_unordered_set<node> seen;
		auto visit = [&](auto& self, tref x) -> void {
			if (!seen.insert(x).second) return;
			const auto& t = tau::get(x);
			const auto* s = ref_symbol<node>(x);
			const bool pending = s && is_adjacent_call(*s);
			if (pending || (is_application<node>(x) && applied_variable<node>(x))) {
				uses.push_back(x);
				const auto args = call_arguments<node>(x);
				for (size_t i = 1; i < args.size(); ++i) self(self, args[i]);
				return;
			}
			if ((s && is_constant_operator(*s)) || ((t.is(tau::op_call)
				|| t.is(tau::variable)) && t.child_is(tau::uconst_name)))
				uses.push_back(x);
			for (tref c : t.children()) self(self, c);
		};
		visit(visit, root);
		return uses;
	}

	/// Read only the rules that take the call (cases_taken). Visit a body
	/// once, even when it calls its own recurrence.
	const effects& of(tref ref) {
		if (!indexed) index();
		auto root = this->call_signature(ref);
		if (auto i = known.find(root); i != known.end()) return i->second;
		effects out;
		std::set<const rule*> seen;
		std::vector<signature> todo{ root };
		while (!todo.empty()) {
			auto call = std::move(todo.back());
			todo.pop_back();
			auto it = find_called(families, call.sig);
			if (it == families.end()) { out.missing = true; continue; }
			call.sig = it->first;
			auto& cases = families.at(call.sig);
			const auto taken = cases_taken(cases, call, &rule::sig);
			if (taken.empty()) out.missing = true;
			for (size_t i : taken) {
				rule& r = cases[i];
				if (!seen.insert(&r).second) continue;
				if (!r.reads) r.reads = inspect(r.body, r.head,
					[](const std::string&) { return false; });
				out.temporal |= r.reads->temporal;
				out.external |= r.reads->external;
				out.partial |= r.reads->partial;
				for (tref x : constant_uses(r.body)) out.constants.push_back(x);
				for (tref c : r.reads->calls) todo.push_back(this->call_signature(c));
			}
		}
		return known.emplace(std::move(root), std::move(out)).first->second;
	}

	// The name of an image is bound before calls expand. Its scope must
	// include the domain conditions and step reads of the selected bodies.
	bool needs_guard(tref n, bool* external = nullptr) {
		return tau::get(n).find_top([&](tref x) {
			if (operator_syntax<node>::partial_operation(x)) return true;
			if (external && tau::get(x).is(tau::io_var)) *external = true;
			const auto* s = ref_symbol<node>(x, refs::opaque);
			if (!s || s->starts_with('@')) return false;
			const auto& use = of(x);
			if (external && use.external) *external = true;
			return use.partial;
		}) != nullptr;
	}
};

template <NodeType node> struct rigid_map;

/// The operators that are constants, in a tree as it was typed. What comes out
/// has the syntax of a text: bound and written operators, and constants.
template <NodeType node>
struct constant_operator_pass : operator_syntax<node> {
	using base = operator_syntax<node>;
	using tau = tree<node>;
	using base::fail, base::text, base::bf, base::term, base::make,
		base::both, base::variable, base::annotation, base::name_of;

	/// An operator that is a constant, by its name `:r`.
	struct constant {
		std::string_view op{};
		tref type = nullptr;
		tref domain = nullptr;
		tref range = nullptr;
		typename base::shape input{}, rows{};
		size_t atoms = 0;                        // per row of the domain
		size_t columns_per_row = 0;              // per row of a function result
		bool moving = false;
		bool deferred = false;
		tref step = nullptr, prescribed = nullptr;
		std::vector<std::pair<tref, tref>> at{}; // argument -> value
		bool independent_columns() const { return atoms && op != apply_hom; }
	};
	std::map<std::string, constant> constants;
	// A parenthesis after a function constant belongs to the function
	// linker. Its type can be on another occurrence, even a comparison.
	std::map<std::string, tref> functions;
	// Distinct from sbf[n] even when the element is applied to n letters.
	std::map<std::string, tref> elements;
	// Only the declared types cross from one quotation to another. Images,
	// moving arguments and witnesses belong to the question about a value.
	using signature = std::map<std::string, htref>;
	using signatures = std::map<size_t, signature>;
	static inline thread_local const signatures* command = nullptr;
	bool storing = false;
	// After substitution operator_domain collects the typed images,
	// including those supplied by earlier rounds.
	bool defer_facts = false;
	// A term round has no formula around it to bind a step's value.
	bool term_round = false;
	bool has_adjacent = false;
	/// Of a text that is no command.
	typename tau::facts_place place = tau::facts_place::refused;

	static std::string shown(const std::string& name) { return "<" + name + ">"; }

	// Complete a partial declaration from a use in a different rule.
	void note_function(const std::string& name, tref type) {
		if (auto k = constants.find(name); k != constants.end())
			fail("the constant " + shown(name) + " has two types, "
				+ base::type_text(k->second.type) + " and " + base::type_text(type));
		auto [i, fresh] = functions.try_emplace(name, type);
		if (!fresh) {
			auto [n, inner] = base::type_parts(type);
			auto [m, other] = base::type_parts(i->second);
			if (tau::get(type).get_string() != tau::get(i->second).get_string()
				|| (n && m && *n != *m) || !linker<node>::same_base(inner, other))
				fail("the constant " + shown(name) + " has two types, "
					+ base::type_text(i->second) + " and " + base::type_text(type));
			else if ((!other && inner) || (!m && n))
				i->second = base::named_type(tau::get(type).get_string(),
					n.value_or(m.value_or(0)), inner ? inner : other);
		}
	}
	// A linked application and a stored corner both retain the kind,
	// the arity and the element algebra of the original declaration.
	void note_function(const std::string& name, std::string_view kind,
		size_t arity, size_t id)
	{
		if (!id || is_untyped<node>(id)) return;
		if (kind == apply_bf) note_function(name, base::named_type("bf",
			arity, tau::get(get_ba_type_tree<node>(id)).first()));
		else if (kind == apply_sbf) note_function(name, base::named_type("sbf", arity));
		else if (kind == apply_letters)
			elements.try_emplace(name, tau::get(get_ba_type_tree<node>(id)).first());
	}

	void note_operator(const std::string& name, tref type, const chosen_hemi* held = nullptr) {
		const auto op = base::operator_name(type);
		auto& k = constants[name];
		if (!k.op.empty() && k.op != op)
			fail("the constant " + shown(name) + " has two kinds of operator, "
				+ base::type_text(k.type) + " and " + base::type_text(type));
		auto [domain, range] = base::algebras_of(type);
		if (k.type && !domain) return;
		if (k.domain && base::type_text(k.type) != base::type_text(type))
			fail("the operator " + shown(name) + " has two types, "
				+ base::type_text(k.type) + " and " + base::type_text(type));
		if (auto f = functions.find(name); f != functions.end())
			fail("the constant " + shown(name) + " has two types, "
				+ base::type_text(type) + " and " + base::type_text(f->second));
		k.op = op;
		k.type = type;
		k.domain = domain;
		k.range = range;
		k.input = this->shape_of(shown(name), domain);
		k.rows = this->result_shape(shown(name), range);
		// Keep the small graph for a function result at fixed arguments.
		// read_kinds switches all its calls to columns if an argument varies.
		k.atoms = k.rows.functions ? 0 : atom_count(k.input);
		if (held) {
			if (held->step) {
				k.step = held->step->get();
				k.moving = false;
			} else k.prescribed = held->prescribed->get();
		}
	}
	/// The names bound around the term being read.
	std::multiset<std::string> bound;
	operator_definitions<node> defs;

	// A column is named by a one-hot word in the domain. The type
	// on the variable is the range, even when it is a different algebra.
	struct image_signature {
		std::string name;
		tref type;
		std::string_view argument;
		bool column = false;
	};
	static std::optional<image_signature> read_image(tref v) {
		const auto& var = tau::get(v);
		const auto& key = var[0].get_string();
		const size_t at = key.find("(@");
		if (at == key.npos || !key.ends_with(')')) return {};
		const auto colon = key.find(':', at);
		if (colon == key.npos) return {};
		const auto op = std::string_view(key).substr(at + 1, colon - at - 1);
		if (!is_operator_name(op)) return {};
		auto text = std::string_view(key).substr(colon + 1, key.size() - colon - 2);
		tref range = annotation(v, var.get_ba_type());
		if (!range) return image_signature{ key.substr(0, at), nullptr, text };
		const bool column = text.starts_with("#b") && text.size() > 2
			&& text.find_first_not_of("01", 2) == text.npos;
		tref domain = column ? base::named_type("bv", text.size() - 2) : range;
		// A column encodes its domain in its width. For an image
		// between different element algebras keep the domain by name.
		if (text.starts_with('@')) {
			const auto end = text.find(':');
			if (end == text.npos || end == 1) return {};
			domain = base::named_type(std::string(text.substr(1, end - 1)));
			text.remove_prefix(end + 1);
		}
		return image_signature{ key.substr(0, at), tau::get(node(tau::type,
			dict(std::string(op.substr(1)))), domain, range), text, column };
	}

	// Recover the application as written. Typed zeros carry the domain
	// and, when different, the range through inference and expansion.
	static tref as_written(tref ref) {
		const auto& sym = tau::get(ref)[0].get_string();
		const auto at = sym.find('<');
		const auto args = call_arguments<node>(ref);
		auto algebra = [](tref a) {
			return annotation(tau::get(a).first(), tau::get(a).get_ba_type()); };
		tref type = tau::get(node(tau::type, dict(sym.substr(1, at - 1))),
			algebra(args[1]), algebra(args.back()));
		return tau::get(tau::op_call, { tau::get(tau::uconst_name,
			sym.substr(at + 1, sym.size() - at - 2)), tau::get(tau::typed, type), args.front() });
	}

	/// The kinds and algebras of the constants in @p n. A preliminary read
	/// gathers declarations in the bodies reached at one depth, including
	/// those whose only other occurrence is in another body.
	bool read_kinds(tref n, bool linked = false, bool gathering = false) {
		if (!gathering) {
			constants.clear();
			functions.clear();
			elements.clear();
		}
		has_adjacent = false;
		trefs calls = linked ? defs.constant_uses(n)
			: tau::get(n).select_all(is<node>({ tau::op_call, tau::variable }));
		if (linked) for (tref& a : calls) {
			if (const auto* s = ref_symbol<node>(a); s && is_adjacent_call(*s))
				has_adjacent = true;
			if (is_constant_operator<node>(a)) a = as_written(a);
		}
		// If the caller uses the same symbol as a rule, keep both uses
		// until substitution. Their images must satisfy one graph.
		std::set<std::string> used, later;
		for (tref c : calls) if (tau::get(c).child_is(tau::uconst_name))
			used.insert(tau::get(c)[0].get_string());
		if (gathering || (!linked && !used.empty())) {
			for (tref c : tau::get(n).select_all(is<node, tau::ref>)) {
				const auto* s = ref_symbol<node>(c);
				if (!s || s->starts_with('@')) continue;
				for (tref x : defs.of(c).constants) {
					if (is_application<node>(x)) {
						calls.push_back(x);
						continue;
					}
					if (const auto* kind = ref_symbol<node>(x); kind && is_adjacent_call(*kind)) {
						const auto args = call_arguments<node>(x);
						later.insert(tau::get(args.front())[0][0].get_string());
						continue;
					}
					if (tau::get(x).is(tau::ref)) x = as_written(x);
					const auto& name = tau::get(x)[0].get_string();
					auto row = constant_corner::read(name);
					auto column = read_image(x);
					const auto& root = row ? row->name : column ? column->name : name;
					if (!gathering && !used.contains(root)) continue;
					if (!row) later.insert(root);
					calls.push_back(x);
				}
			}
		}
		// A pending call in a reached rule can also get its declaration
		// from a sibling quotation. In the joint stream typing the body
		// is still a separate text at its relative depth.
		const auto* typing = tau_stream_typing_in_force;
		const size_t depth = tau_constant_body_depth
			+ (linked && typing && typing->typing ? typing->body_depth : 0);
		if (command && (!gathering || linked) && !storing && depth) {
			if (linked && gathering) used.insert(later.begin(), later.end());
			const auto at = command->find(depth);
			if (at != command->end()) for (const auto& name : used) {
				auto it = at->second.find(name);
				if (it == at->second.end()) continue;
				tref type = it->second->get();
				if (base::is_function_type(type)) note_function(name, type);
				else note_operator(name, type);
			}
		}
		bool applies = false;
		for (tref x : calls) {
			if (is_application<node>(x)) {
				tref v = applied_variable<node>(x);
				if (!v || !tau::get(v).child_is(tau::uconst_name)) continue;
				const auto& name = tau::get(v)[0].get_string();
				if (linked || gathering || used.contains(name))
					note_function(name, tau::get(x)[0].get_string(),
						application_arity<node>(x), tau::get(v).get_ba_type());
				continue;
			}
			applies |= tau::get(x).is(tau::op_call);
			if (!tau::get(x).child_is(tau::uconst_name)) continue;
			tref type = annotation(x);
			const auto& name = tau::get(x)[0].get_string();
			if (auto row = constant_corner::read(name)) {
				note_function(row->name, row->kind, row->bits.size(), tau::get(x).get_ba_type());
				continue;
			}
			if (auto column = read_image(x); column && column->type) {
				note_operator(column->name, column->type);
				constants[column->name].deferred = later.contains(column->name);
				continue;
			}
			if (type && base::is_function_type(type)) {
				note_function(name, type);
				continue;
			}
			const auto op = base::operator_name(type);
			if (op.empty()) {
				const size_t id = tau::get(x).get_ba_type();
				if (type) elements.try_emplace(name, type);
				else if (id && !is_untyped<node>(id))
					elements.try_emplace(name, tau::get(get_ba_type_tree<node>(id)).first());
				continue;
			}
			if (!tau::get(x).is(tau::op_call)) continue;
			if (!is_operator_name(op)) fail("the constant " + shown(name) + " is of type "
				+ base::type_text(type) + ", a tuple or a kernel of "
				"functions: it is supported when ex or all binds it");
			note_operator(name, type);
			constants[name].deferred = later.contains(name);
		}
		for (const auto& [name, element] : elements) {
			tref other = functions.contains(name) ? functions.at(name)
				: constants.contains(name) ? constants.at(name).type : nullptr;
			if (other) fail("the constant " + shown(name) + " has two types, "
				+ base::type_text(element) + " and " + base::type_text(other));
		}
		if (gathering || constants.empty()) return applies || !functions.empty();
		for (tref x : calls) {
			const auto& t = tau::get(x);
			if (!t.is(tau::op_call) || !t.child_is(tau::uconst_name)) continue;
			auto it = constants.find(t[0].get_string());
			if (it == constants.end()) continue;
			if (tref type = annotation(x); type && base::operator_name(type).empty())
				fail("the operator " + shown(it->first)
					+ " has the type " + base::type_text(type)
					+ " as well, which is not that of an operator");
			// Read all calls of a moving map together, including the
			// fixed ones. They can agree on a single extremum.
			auto& k = it->second;
			if (k.rows.functions && !k.deferred && !k.atoms) {
				const size_t atoms = atom_count(k.input);
				if (atoms && t.find_top([&](tref v) {
					const auto& a = tau::get(v);
					if (a.is(tau::variable)) return !a.child_is(tau::uconst_name);
					if (!function_call_name<node>(v)) return false;
					const auto& use = defs.of(v);
					return use.missing || use.external;
				})) k.atoms = atoms;
			}
			if (!k.deferred && !k.moving && !k.atoms && k.domain && k.range
				&& !k.input.functions && !k.rows.functions)
				k.moving = t.find_top(is<node, tau::io_var>) != nullptr;
		}
		return true;
	}

	// A constant is one element throughout the question. Apply it by the
	// same letters as a variable. With no letters the value is unchanged,
	// but the argument reads still belong to the comparison.
	static tref applied_constant(const trefs& args) {
		const size_t type = get_effective_ba_type<node>(tau::get(args.front()).first());
		if (type && pack_constant_letters<node>(type, tau::_0(type)))
			return build_application<node>(apply_letters, args, type);
		return base::element_at(args.front(), std::span(args).subspan(1));
	}

	// Inverse of as_written. Before inference a zero has an annotation,
	// afterwards it has a type id. A map between different algebras
	// always needs both zeros, even if its name was originally bare.
	static tref deferred_call(const std::string& name, const constant& k,
		tref arg, size_t result_type = 0)
	{
		const bool mixed = !linker<node>::same_base(k.domain, k.range);
		auto zero = [&](tref type) {
			if (!result_type) return base::bit_term(false, type);
			return tau::_0(mixed ? base::type_id(type) : result_type);
		};
		trefs args{ arg, zero(k.domain) };
		if (mixed) args.push_back(zero(k.range));
		const auto symbol = std::string(k.op) + shown(name);
		if (!result_type) return base::call(symbol, args);
		return tau::get_typed(tau::bf, tau::get_typed(tau::bf_ref,
			tau::build_ref(symbol, args), result_type), result_type);
	}

	// The algebra came from inference, or the caller of a stored rule
	// supplied a function or operator declaration. Give declared maps
	// between elements their types before inference. Leave the other
	// applications for expansion, when their types are known.
	tref resolve_adjacent(tref n, bool before_inference = false) {
		const auto& t = tau::get(n);
		if (!t.is(tau::bf) || !t.child_is(tau::bf_ref)) return n;
		tref ref = t[0].first();
		const auto* s = ref_symbol<node>(ref);
		if (!s || !is_adjacent_call(*s)) return n;
		const auto args = call_arguments<node>(ref);
		const auto& name = tau::get(args[0])[0][0].get_string();
		const auto id = t.get_ba_type();
		auto prime = [&](tref x) { return *s == adjacent ? x : tau::build_bf_neg(x); };
		if (auto k = constants.find(name); k != constants.end()) {
			const auto& map = k->second;
			if (before_inference && (!map.domain || !map.range
				|| map.input.functions || map.rows.functions)) return n;
			if (args.size() != 2) {
				fail("the operator " + shown(name) + " takes one argument");
				return n;
			}
			return prime(deferred_call(name, map, args[1], before_inference ? 0 : id));
		}
		if (before_inference) return n;
		if (auto f = functions.find(name); f != functions.end()) {
			if (base::type_parts(f->second).first != args.size() - 1) {
				fail(shown(name) + " is applied to " + std::to_string(args.size() - 1)
					+ " arguments but has type " + base::type_text(f->second));
				return n;
			}
			return prime(build_application<node>(tau::get(f->second).get_string() == "bf"
				? apply_bf : apply_sbf, args, id));
		}
		return prime(applied_constant(args));
	}

	// Before typing, a pending application still has an element in
	// its first position. Only a declaration reached at this depth
	// can tell us that its argument has a different algebra. Gather
	// from the main and the rules it calls, just as for a quotation.
	tref type_rule_calls(tref spec) {
		using tt = typename tau::traverser;
		const tref main = tt(spec) | tau::main | tt::ref;
		const tref rules = tt(spec) | tau::definitions | tt::ref;
		if (!main || !rules || !tau::get(rules).find_top([](tref x) {
			const auto* s = ref_symbol<node>(x);
			return s && is_adjacent_call(*s);
		})) return spec;
		defs.read(spec);
		read_kinds(main, true, true);
		if (this->error || constants.empty()) return spec;
		auto resolved = [&](tref x) { return resolve_adjacent(x, true); };
		auto typed = [&](tref n) {
			return post_order<node>(n).apply_unique(resolved); };
		// A rule that nobody calls, or only a quotation, keeps its text.
		const trefs stated = tau::get(rules).select_top(is<node, tau::rec_relation>);
		subtree_map<node, tref> changes{ { main, typed(main) } };
		for (size_t i : definitions_reached<node>(calls_in<node>(main),
			stated_definitions<node>(stated)))
				changes.emplace(stated[i], typed(stated[i]));
		return rewriter::replace<node>(spec, changes);
	}

	/// @p n with each constant applied according to its declared type.
	tref replaced(tref n, bool in_graph = false) {
		const auto& t = tau::get(n);
		if (!t.has_child()) return n;
		// A local rule may be reached only inside a value, or never.
		// Store it like a separate definition at the prompt. Its uses
		// are joined to the declarations at the depth of each call.
		if (!storing && t.is(tau::rec_relation)) {
			constant_operator_pass rule;
			std::swap(rule.defs, defs);
			tref out = rule.run(n);
			std::swap(rule.defs, defs);
			if (rule.error) fail(*rule.error);
			return out;
		}
		if (t.is(tau::variable) && t.child_is(tau::uconst_name)) {
			const auto& name = t[0].get_string();
			if (constants.contains(name))
				fail("the operator " + shown(name) + " stands where "
					"an element does. An operator is applied, as in "
					+ shown(name) + "(x), with & between the "
					"application and another factor");
			if (auto f = functions.find(name); f != functions.end())
				return variable(shown(name), annotation(n) ? annotation(n) : f->second);
		}
		if (!t.is(tau::bf) || !(t.child_is(tau::op_call)
			|| t.child_is(tau::op_comp)))
		{
			const bool binder = is_logical_or_functional_quant<node>(n);
			const auto name = binder ? bound.insert(name_of(t.first()))
				: bound.end();
			tref out = map_children<node>(n, [&](tref c) { return replaced(c, in_graph); });
			if (binder) bound.erase(name);
			return out;
		}
		size_t complements = 0;
		tref call = t.first();
		for (; tau::get(call).is(tau::op_comp); ++complements)
			call = tau::get(call).first();
		const auto& c = tau::get(call);
		auto k = c.child_is(tau::uconst_name) ? constants.find(c[0].get_string())
			: constants.end();
		// A fixed graph keeps its arguments outside the formula walked by
		// rigid_map. Name any inner images there before saving the argument.
		const bool save = k != constants.end() && !k->second.moving
			&& !k->second.atoms && !k->second.deferred && !k->second.step;
		trefs ch;
		for (tref y : c.children()) ch.push_back(replaced(y, in_graph || save));
		tref y = ch.back();
		if (!c.child_is(tau::uconst_name)) y = bf(linker<node>::rebuilt(call, ch));
		else if (auto f = functions.find(c[0].get_string()); f != functions.end()) {
			const auto name = shown(f->first);
			tref type = annotation(call);
			ch.erase(ch.begin(), ch.begin() + (type ? 2 : 1));
			y = bf(tau::get(tau::bf_ref, tau::build_ref(name, ch),
				variable(name, type ? type : f->second)));
		}
		else if (k != constants.end()) {
			if (ch.size() != (annotation(call) ? 3u : 2u)) {
				fail("the operator " + shown(k->first) + " takes one argument");
				return n;
			}
			y = value(n, k->first, k->second, y, in_graph);
		}
		else {
			tref type = annotation(call);
			ch.front() = bf(variable(tau::trim_right_sibling(ch.front()), type));
			// A bare call can learn its algebra from another occurrence,
			// its arguments or its result. Keep the arguments until then.
			if (!type) return base::call(complements % 2 ? adjacent_negated : adjacent, ch);
			ch.erase(ch.begin() + 1);
			y = applied_constant(ch);
		}
		for (; complements; --complements) y = bf(tau::get(tau::bf_neg, y));
		return y;
	}

	// The name is carried through Boolean operations, history, and the
	// choices of a run. Keep the entire argument, including a nested image.
	// Neither a member dot nor a closing angle can occur inside the name.
	static std::string image_key(std::string_view text, bool read = false) {
		constexpr std::string_view special = "%.<> \n\t\r", codes = "pdlrsntc";
		std::string key;
		for (size_t i = 0; i < text.size(); ++i) {
			if (read && text[i] == '%') {
				if (++i == text.size()) return {};
				const auto j = codes.find(text[i]);
				if (j == codes.npos) return {};
				key += special[j];
			} else if (const auto j = special.find(text[i]); !read && j != special.npos) {
				key += '%';
				key += codes[j];
			} else key += text[i];
		}
		return key;
	}

	// A sweep can evict the argument. Its spelling in the key suffices
	// to read it again, including after a value was printed and pasted.
	static auto& arguments() {
		static auto& saved = tau::template create_cache<subtree_unordered_map<node, tref>>();
		return saved;
	}

	/// The constant that is the value of @p k at @p arg, named after it.
	tref named_value(const std::string& name, constant& k, tref arg,
		std::string of)
	{
		of = image_key(of);
		// An independent word column can be named before the rules are
		// expanded. Its key must be the same if a round names it again.
		if (!k.rows.functions && (defer_facts || k.deferred
			|| (k.independent_columns() && !k.input.functions))) {
			if (!k.atoms && !linker<node>::same_base(k.domain, k.range))
				of = "@" + base::type_text(k.domain) + ":" + of;
			of = std::string(k.op) + ":" + of;
		}
		auto image = [&](const std::string& key, tref type) {
			tref id = tau::get(tau::uconst_name, name + "(" + key + ")");
			if (defer_facts && type) {
				const auto ba = base::type_id(type);
				return tau::get_typed(tau::bf, tau::build_variable(id, ba), ba);
			}
			return bf(variable(id, type)); };
		tref y = nullptr;
		if (k.rows.functions && k.atoms) {
			y = image(of, k.rows.base);
			if (k.rows.bits) y = base::bit_row(y);
		} else if (k.rows.functions) {
			trefs rows;
			for (point p(k.rows.n); p; ++p) {
				poll_limits();
				rows.push_back(image(of + "," + std::to_string(p.index), k.rows.base));
			}
			y = operator_term<node>::build(term_table, 0, k.rows.n, rows, k.rows.bits);
		} else y = image(of, k.range);
		if (defer_facts && !k.atoms)
			arguments().insert_or_assign(tau::get(y).first(), tau::trim_right_sibling(arg));
		if (asked_hemis && !tau_constant_body_depth && k.op == apply_hemi
			&& !k.input.functions && !k.rows.functions) {
			auto& graph = (*asked_hemis)[shown(name)];
			graph.atoms = k.atoms != 0;
			graph.arguments.insert_or_assign(tau::get(y)[0][0].get_string(), tau::geth(arg));
		}
		k.at.emplace_back(arg, y);
		return k.at.back().second;
	}
	static size_t atom_count(const typename base::shape& input) {
		return input.bits ? 1 : base::word_width(input.base);
	}
	// A step can bind its result in a formula. A term uses the bits
	// directly, folding only once the search has supplied the arguments.
	enum class column_form { step, written, round };
	/// An operator held fixed, with a constant or a bound name per image.
	static tref at_atoms(constant& k, tref arg, const auto& add,
		column_form form = column_form::step, size_t column = 0)
	{
		const bool as_term = form != column_form::step;
		const bool ring = k.op == apply_xhemi;
		const size_t word = as_term ? base::type_id(k.domain) : 0;
		tref low_bit = nullptr;
		tref sum = nullptr;
		auto join = [&](tref y) {
			if (!sum) sum = y;
			else if (as_term) sum = ring ? tau::build_bf_xor(sum, y) : tau::build_bf_or(sum, y);
			else sum = term(ring ? tau::bf_xor : tau::bf_or, sum, y);
		};
		for (point a(k.input.n); a; ++a) {
			tref row = base::at_point(k.input, arg, a);
			auto applied = [&](const trefs& pairs) {
				return bf(tau::get(tau::op_call,
					tau::get(tau::step_op, pairs), row)); };
			trefs pairs;
			for (size_t i = 0; i < k.atoms; ++i, ++column) {
				poll_limits();
				if (column == k.at.size()) {
					std::string key = k.input.functions ? std::to_string(a.index) : "";
					tref block = base::bit_term(true, k.input.base);
					if (!k.input.bits) {
						std::string bits = "#b" + std::string(k.atoms, '0');
						bits[bits.size() - 1 - i] = '1';
						block = bf(tau::get(tau::ba_constant, tau::get(tau::source, bits),
							tau::get(tau::typed, k.input.base)));
						key += bits;
					}
					add(block, key);
				}
				const auto& [x, y] = k.at[column];
				if (as_term) {
					// The i-th input bit, as the number 0 or 1, selects
					// this column. The product cannot overflow.
					use_hooks_guard<node> hooks(form == column_form::round);
					if (k.atoms == 1) {
						join(tau::build_bf_and(row, y));
						continue;
					}
					if (!low_bit) low_bit = pack_modular_constant<node>(
						word, modular_word(k.atoms, 1).to_bits());
					tref shifted = i ? tau::build_bf_shr(row, pack_modular_constant<node>(
						word, modular_word(k.atoms, i).to_bits())) : row;
					join(tau::build_bf_mul(tau::build_bf_and(shifted, low_bit), y));
					continue;
				}
				tref p = tau::get(tau::op_pair, x, y);
				if (ring) join(applied({ p }));
				else pairs.push_back(p);
			}
			if (!as_term && !ring) join(applied(pairs));
		}
		return sum;
	}

	tref columns(const std::string& name, constant& k, tref arg, column_form form) {
		if (!k.rows.functions)
			return at_atoms(k, arg, [&](tref p, const std::string& bits) {
				named_value(name, k, p, bits); }, form);
		// Evaluation at each result point is a map to the base algebra.
		// Each uses the same input atoms and its own fixed images.
		trefs rows;
		for (point b(k.rows.n); b; ++b) {
			rows.push_back(at_atoms(k, arg, [&](tref p, const std::string& bits) {
				named_value(name, k, p, bits + "," + std::to_string(b.index));
			}, column_form::step, b.index * k.columns_per_row));
			if (!k.columns_per_row) k.columns_per_row = k.at.size();
		}
		return operator_term<node>::build(term_table, 0, k.rows.n, rows, k.rows.bits);
	}

	// Once the rules and their caller have been typed together, a map
	// from words to words of the same width is already a term in the
	// columns. Use the same terms in the caller and in each rule, before
	// any loop guard is built. Keep the reads of the original argument.
	tref word_image(tref n) {
		const auto& t = tau::get(n);
		if (!t.is(tau::bf) || !t.child_is(tau::bf_ref)) return n;
		const tref ref = t[0].first();
		if (!is_constant_operator<node>(ref)) return n;
		const auto& sym = tau::get(ref)[0].get_string();
		const auto at = sym.find('<');
		auto it = constants.find(sym.substr(at + 1, sym.size() - at - 2));
		if (it == constants.end()) return n;
		auto& [name, k] = *it;
		if (!k.atoms || k.input.functions || !k.range
			|| !linker<node>::same_base(k.domain, k.range)) return n;
		return columns(name, k, call_arguments<node>(ref).front(), column_form::written);
	}

	/// The term @p t, the operator @p k applied to @p arg.
	tref value(tref t, const std::string& name, constant& k, tref arg, bool in_graph = false) {
		if (k.step) return bf(tau::get(tau::op_call, k.step, arg));
		// Finite columns already carry both types on their pairs.
		if (k.deferred && !(k.atoms && !k.input.functions && !k.rows.functions && k.range
			&& !linker<node>::same_base(k.domain, k.range))) {
			const bool mixed = !linker<node>::same_base(k.domain, k.range);
			if (!k.domain || !k.range || k.input.functions || k.rows.functions
				|| (mixed && storing)) {
				fail("in a definition give the constant operator " + shown(name)
					+ " the same element algebra on both sides, as in "
					+ shown(name) + ":hemi<sbf,sbf>(x)");
				return t;
			}
			return deferred_call(name, k, arg);
		}
		if (k.moving && !in_graph) return base::call("@" + name, { arg });
		auto finite = [&] { return "unless the arguments have a finite domain "
			"such as bv[4] or sbf[2], as in "
			+ shown(name) + ":hemi<bv[4],sbf>(x)"; };
		const bool tables = k.rows.functions || k.input.functions;
		// The division in the body of a definition can have a value at
		// the arguments of this call: on tables only the written one counts.
		const bool partial = tables ? base::can_lack_value(arg)
			: !k.atoms && defs.needs_guard(arg);
		if (tables && partial) {
			fail("a constant operator on tables needs a total argument. "
				"Give the rows as elements and put the division or cast "
				"in a separate comparison");
			return t;
		}
		if (k.atoms) return columns(name, k, arg,
			term_round ? column_form::round : column_form::step);
		if (tref v = tau::get(arg).find_top([this](tref x) {
			const auto& y = tau::get(x);
			const auto* f = base::local_call(x);
			return (y.is(tau::variable) && !y.child_is(tau::uconst_name)
					&& !base::constant_name(name_of(x)))
				|| (f && bound.contains(*f)); }))
		{
			const auto* f = base::local_call(v);
			fail(tau::get(v).child_is(tau::io_var)
				? "the operator " + shown(name) + " is one for all time steps "
					"and is applied to the stream value " + text(v) + ". "
					"Specifications of this kind are undecidable in general, "
					+ finite() + ". An operator chosen at each step is written "
					"always (ex h:hemi ...)"
				: "the operator " + shown(name) + " is applied to an argument "
					"with the variable " + (f ? *f : text(v))
					+ ", in " + text(t) + ". A "
					"formula is supported together with its negation, and "
					"formulas of this shape are undecidable in general, " + finite()
					+ ". Bind the operator, ex h:hemi ..., or take a constant in "
					"place of the variable");
			return t;
		}
		// After expansion, a call still in the argument has no value.
		// Encoding its text in the image name would hide it from the
		// caller, and create a fresh constant for every uncovered index.
		if (tref call = tau::get(arg).find_top([&](tref x) {
			const auto* f = ref_symbol<node>(x, refs::opaque);
			return f && !f->starts_with('@') && (defer_facts || defs.of(x).external); })) {
			if (defer_facts) {
				fail("no definition applies to " + text(call)
					+ " in the argument of the operator " + shown(name));
				return t;
			}
			fail("the operator " + shown(name) + " is applied in " + text(t)
				+ " to a call whose definition reads a stream, or a variable "
				"that is not one of its parameters. The operator is one for the "
				"whole specification, and its argument has to be given with it, "
				+ finite());
			return t;
		}
		tref image = nullptr;
		for (const auto& [a, y] : k.at) if (tau::subtree_equals(a, arg)) {
			image = y;
			break;
		}
		if (!image) image = named_value(name, k, arg, TAU_TO_STR(arg));
		if (!partial) return image;
		// The written step returns the image even at 0. Its test reads
		// the argument, so its domain guards stay at the using atom.
		tref one = base::bit_term(true, k.domain);
		return bf(tau::get(tau::op_call, tau::get(tau::step_op,
			tau::get(tau::op_pair, one, image)), term(tau::bf_or, arg, one)));
	}

	/// A name for the operator of a fact about the constants of @p n: one letter
	/// and a number, which reads back in every mode of names, since a side of a
	/// semantic operator is printed and read again (desugar_semantic_operators).
	/// Nothing in @p n has it: a definition that an argument calls may be named
	/// like a constant.
	static std::string free_name(tref n) {
		std::set<std::string> used;
		for (tref x : tau::get(n).select_all(
			is<node>({ tau::var_name, tau::sym })))
				used.insert(tau::get(x).get_string());
		size_t i = 1;
		while (used.contains("h" + std::to_string(i))) ++i;
		return "h" + std::to_string(i);
	}
	/// What is true of the values of the constant @p k: an operator, here called
	/// @p some, has them.
	static tref graph(const constant& k, const std::string& some, bool upper = false,
		operator_definitions<node>* definitions = nullptr) {
		tref all = nullptr;
		for (const auto& [t, y] : k.at) {
			const tref value = base::call(some, { t });
			tref pair = upper ? make(tau::bf_eq,
				term(tau::bf_and, value, bf(tau::get(tau::bf_neg, y))), base::bit_term(false))
				: make(tau::bf_eq, value, y);
			// Where t has no value there is no pair to extend.
			if (definitions ? definitions->needs_guard(t) : base::can_lack_value(t))
				pair = make(tau::wff_imply, make(tau::bf_eq, t, t), pair);
			all = both(all, pair);
		}
		return all;
	}
	static tref fact(const constant& k, const std::string& some, tref prescribed = nullptr,
		operator_definitions<node>* definitions = nullptr) {
		// any values at the atoms are those of a hemi or an xhemi
		if (k.independent_columns()) return nullptr;
		if (k.atoms) {
			// A hom partitions one separately at every output point.
			tref says = nullptr;
			const size_t count = k.columns_per_row ? k.columns_per_row : k.at.size();
			for (size_t j = 0; j < k.at.size(); j += count)
				says = base::partition(says, count, [&](size_t i) { return k.at[j+i].second; }, true);
			return says;
		}
		tref all = graph(k, some, false, definitions);
		if (!all) return nullptr;
		const tref h = variable(some, k.type);
		if (!prescribed) return make(tau::wff_ex, h, all);
		// The images must be attained together and dominate the images
		// of every extension of the graph fixed before the first move.
		return both(make(tau::wff_ex, h, both(prescribed, all)),
			make(tau::wff_all, h, make(tau::wff_imply, prescribed, graph(k, some, true, definitions))));
	}
	static bool takes_facts(tref n) {
		const auto& t = tau::get(n);
		return t.is(tau::sat_cmd) || t.is(tau::unsat_cmd) || t.is(tau::valid_cmd)
			|| t.is(tau::realizable_cmd) || t.is(tau::unrealizable_cmd)
			|| t.is(tau::unrealizable_core_cmd) || t.is(tau::explain_cmd)
			|| t.is(tau::ltl_cmd) || t.is(tau::run_cmd) || t.is(tau::solve_cmd);
	}
	/// @p question determines whether an extremum is sound. A mere
	/// operand can only supply images for the enclosing question.
	tref with_facts(tref n, typename tau::facts_place question) {
		const bool premise = question == tau::facts_place::premise;
		const bool moving = std::ranges::any_of(constants,
			[](const auto& entry) { return entry.second.moving; });
		// A hemi or xhemi given by its columns needs no formula.
		if (!moving && std::ranges::all_of(constants, [](const auto& entry) {
			const auto& k = entry.second;
			return k.deferred || k.at.empty() || k.independent_columns();
		})) return n;
		bool placed = false;
		// the formula first: it tells the types of the constants
		std::function<tref(tref)> put = [&](tref x) -> tref {
			const auto& t = tau::get(x);
			if (t.is(tau::wff)) {
				placed = true;
				tref facts = nullptr;
				std::string some;
				for (auto& [name, k] : constants) {
					if (!k.atoms && some.empty()) some = free_name(n);
					if (k.moving) {
						const std::string local = "h@" + name;
						rigid_map<node> map(k, local, [&](tref a, const std::string&) {
							named_value(name, k, a, TAU_TO_STR(a));
						});
						// A choice needs the whole question, including every
						// observation of this map. An image already named by
						// a round is opaque to the direction test.
						const bool whole = question != tau::facts_place::refused
							&& !(defer_facts && holds_operator_value<node>(x, name));
						tref body = map.reduce(with_name<node>(x, "@" + name, local),
							!premise, whole, defer_facts && !premise && choosing_operators<node>);
						if (!body && !whole) {
							fail("the moving argument of " + shown(name) + " in a "
								"definition needs a finite equality guard or a finite "
								"domain. An operand cannot choose the operator for "
								"the whole specification");
							return x;
						}
						if (!body || t.find_top(is_semantic_operator<node>)) {
							fail("the operator " + shown(name) + " is one for all time steps. "
								"Give its moving argument a finite equality guard, use a "
								"one-direction bound on a hemi, or write a finite domain "
								"such as bv[2] or sbf[1]");
							return x;
						}
						if (map.chosen) k.step = map.step();
						x = body;
					}
					if (!defer_facts && !k.deferred)
						if (tref f = fact(k, some, nullptr, &defs)) facts = both(facts, f);
				}
				if (!facts) return x;
				if (!t.find_top(is_semantic_operator<node>)) return make(premise
					? tau::wff_rimply : tau::wff_and, x, facts);
				return premise ? make(tau::wff_sem_or, x, tau::get(tau::wff,
						tau::get(tau::wff_semantic_neg, facts)))
					: make(tau::wff_sem_and, x, facts);
			}
			if (!t.is(tau::spec) && !t.is(tau::main)
				&& !t.is(tau::fm_or_term) && x != n) return x;
			return map_children<node>(x, [&](tref c) { return placed ? c : put(c); });
		};
		tref out = put(n);
		if (moving && tau::get(out).find_top([&](tref c) {
			const auto* f = base::term_symbol(c);
			return f && f->starts_with("@:") && constants.contains(f->substr(1));
		})) fail("a moving argument of a constant operator needs its formula. "
			"Write the body of the definition at the call");
		if (!placed) fail("an operator that is a constant stands in a term: it is "
			"supported in formulas");
		return out;
	}
	tref run(tref n) {
		const auto& t = tau::get(n);
		if (t.is(tau::cli)) return defs.line(n, [this](tref c) { return run(c); });
		if (t.is(tau::cli_command))
			return map_children<node>(n, [this](tref c) { return run(c); });
		storing = t.is(tau::def_rr_cmd) || t.is(tau::rec_relation);
		tref main = !storing && t.find_top(is<node, tau::rec_relation>)
			? t.find_top(is<node, tau::main>) : nullptr;
		if (!read_kinds(main ? main : n) && !main) return n;
		if (this->error) return n;
		if (constants.empty()) return replaced(n);
		if (storing) {
			for (auto& [_, k] : constants) {
				k.deferred = true;
				k.moving = false;
			}
			return replaced(n);
		}
		// These applications can reappear in different operands of a
		// set operation, or in a later revision. Name them after typing,
		// just as for calls of a definition.
		if (tau_constant_body_depth || t.is(tau::run_cmd)
			|| (t.is(tau::spec) && place == tau::facts_place::conjunct))
			for (auto& [_, k] : constants)
				if (k.domain && k.range && !k.input.functions && !k.rows.functions) {
					// The choice belongs to the whole expanded question.
					k.deferred = true;
					k.moving = false;
				}
		if (tau_constant_body_depth && std::ranges::all_of(constants,
			[](const auto& entry) { return entry.second.deferred; }))
			return replaced(n);
		if (takes_facts(n))
			return with_facts(replaced(n), t.is(tau::valid_cmd)
				? tau::facts_place::premise : tau::facts_place::conjunct);
		if (place != tau::facts_place::refused
			&& (t.is(tau::wff) || t.is(tau::fm_or_term) || t.is(tau::spec)))
				return with_facts(replaced(n), place);
		// Independent columns need no graph. Keep the kind on hom
		// columns until the caller and all reached rules are together.
		if ((t.is(tau::normalize_cmd) || t.is(tau::qelim_cmd)) && t.find_top(is<node, tau::wff>)
			&& std::ranges::all_of(constants, [](const auto& entry) {
				const auto& k = entry.second;
				return k.independent_columns()
					|| (k.atoms && !k.input.functions && !k.rows.functions && k.range);
			})) {
			for (auto& [_, k] : constants)
				if (k.op == apply_hom) k.deferred = true;
			return replaced(n);
		}
		fail("the operator " + shown(constants.begin()->first)
			+ " is a constant. What is known of "
			"it concerns the whole specification, so it is supported in the "
			"formula of a specification that is run and of the commands sat, "
			"unsat, valid, realizable, unrealizable, explain, run and solve");
		return replaced(n);
	}
};

/// Two sentences about the operators of a block of quantifiers of one kind are
/// supported though a quantifier over all elements reaches an argument: that one
/// hemi lies below another, and that a hemi lies above the identity,
///
///   all x (g(x) & h(x)' = 0)        all x (x & h(x)' = 0)
///
/// also written with <= where that is inclusion, or negated. The block is split
/// into the cases of which of them hold. In a case the hemis are the unions
/// h(t) = b(t) | g(t) | .. | t over the g that lie below h, with any b in place
/// of h, and a sentence that fails is one about some x.
template <NodeType node>
struct axioms : operator_syntax<node> {
	using base = operator_syntax<node>;
	using tau = tree<node>;
	using base::bf, base::term, base::make, base::bit_term, base::annotation, base::name_of;

	tref n;                             // the first quantifier of the block
	trefs block;
	/// A hemi of the block: the type of its domain, or nullptr, and whether <= is
	/// inclusion in its range.
	struct hemi { tref domain; bool ordered; };
	std::map<std::string, hemi> hemis;
	/// Two names, the lower "" for the identity.
	using sentence = std::pair<std::string, std::string>;
	std::vector<sentence> found;
	/// The element at which a sentence fails.
	static constexpr const char* witness = "@x";
	explicit axioms(tref n) : n(n) {}

	/// Is <= inclusion on the algebra of the type @p type?
	static bool ordered(tref type) {
		const std::string& s = tau::get(type).get_string();
		size_t bits = 0;
		for (tref c : tau::get(type).children()) {
			if (tau::get(c).is(tau::type)) return ordered(c);
			if (tau::get(c).is(tau::subtype)) bits = tau::get(c)[0].get_num();
		}
		return s != "bf" && s != "int" && s != "float"
			&& (s != "bv" || bits == 1);
	}
	/// A hemi of the block and its one argument.
	std::pair<const std::string*, tref> application(tref t) const {
		const auto* h = base::term_symbol(t);
		if (!h || !hemis.contains(*h)) return {};
		const trefs args = call_arguments<node>(tau::get(t)[0].first());
		if (args.size() != 1) return {};
		return { h, args[0] };
	}
	std::string applied_to(tref t, const std::string& x) const {
		auto [h, arg] = application(t);
		// x hides only the operator of that name. After apart it has a fresh name.
		return h && *h != x && is_name(arg, x) ? *h : "";
	}
	static bool is_name(tref t, const std::string& x) {
		const auto& b = tau::get(t);
		return b.is(tau::bf) && b.child_is(tau::variable)
			&& name_of(b.first()) == x;
	}

	/// @p w read as one of the sentences, and whether it says that it holds.
	std::optional<std::pair<sentence, bool>> read(tref w) const {
		const auto& t = tau::get(w);
		if (!t.is(tau::wff) || !(t.child_is(tau::wff_all)
			|| t.child_is(tau::wff_ex))) return {};
		const std::string x = name_of(t[0].first());
		if (x.empty() || x == witness) return {};
		bool holds = true;
		tref a = t[0].second();
		while (tau::get(a).child_is(tau::wff_neg) || tau::get(a).child_is(tau::wff)) {
			if (tau::get(a).child_is(tau::wff_neg)) holds = !holds,
				a = tau::get(a)[0].first();
			else a = tau::get(a).first();
		}
		const auto& c = tau::get(a)[0];
		tref low = nullptr, high = nullptr;
		bool order = false;
		switch (c.get_type()) {
		case tau::bf_nlteq: holds = !holds; [[fallthrough]];
		case tau::bf_lteq: low = c.first(), high = c.second(), order = true; break;
		case tau::bf_ngteq: holds = !holds; [[fallthrough]];
		case tau::bf_gteq: low = c.second(), high = c.first(), order = true; break;
		case tau::bf_neq: holds = !holds; [[fallthrough]];
		case tau::bf_eq: {
			if (!c[1].is(tau::bf) || !c[1].child_is(tau::bf_f)
				|| !c[0].child_is(tau::bf_and)) return {};
			const auto& m = c[0][0];
			low = m.first(), high = m.second();
			if (!tau::get(high).child_is(tau::bf_neg)) std::swap(low, high);
			const auto& b = tau::get(high);
			if (!b.is(tau::bf) || !b.child_is(tau::bf_neg)) return {};
			high = b[0].first();
			break;
		}
		default: return {};
		}
		// all x says that it holds, ex x that it fails
		if (holds != t.child_is(tau::wff_all)) return {};
		const std::string h = applied_to(high, x), g = applied_to(low, x);
		if (h.empty() || (g.empty() && !is_name(low, x))
			|| (order && !hemis.at(h).ordered)) return {};
		return std::pair{ sentence{ g, h }, holds };
	}
	/// All distributes over conjunction. Expose just the sentences
	/// of this block. Keep one binder on the remaining uses of x.
	tref narrow(tref w) const {
		const auto& t = tau::get(w);
		if (!t.is(tau::wff) || !t.child_is(tau::wff_all)) return w;
		const tref v = t[0].first();
		const std::string x = name_of(v);
		if (x.empty()) return w;
		tref body = t[0].second();
		while (tau::get(body).child_is(tau::wff)) body = tau::get(body).first();
		if (!tau::get(body).child_is(tau::wff_and)) return w;
		tref sentences = nullptr, rest = nullptr;
		auto split = [&](auto& self, tref a) -> void {
			while (tau::get(a).child_is(tau::wff)) a = tau::get(a).first();
			const auto& f = tau::get(a);
			if (f.child_is(tau::wff_and)) {
				self(self, f[0].first());
				self(self, f[0].second());
				return;
			}
			const tref q = make(tau::wff_all, v, a);
			if (read(q)) sentences = base::both(sentences, q);
			else rest = base::both(rest, a);
		};
		split(split, body);
		if (!sentences) return w;
		if (!rest) return sentences;
		if (tau::get(rest).find_top([&](tref c) { return base::used_name(c) == x; }))
			rest = make(tau::wff_all, v, rest);
		return base::both(sentences, rest);
	}
	/// Read the sentences in text order where the block's names are in scope.
	tref collect(tref w) {
		w = narrow(w);
		if (auto s = read(w); s && std::ranges::find(found, s->first) == found.end())
			found.push_back(s->first);
		const auto& t = tau::get(w);
		if (!t.has_child()) return w;
		typename decltype(hemis)::node_type hidden;
		if (is_quantifier<node>(w)) hidden = hemis.extract(name_of(t.first()));
		tref r = map_children<node>(w, [&](tref c) { return collect(c); });
		if (hidden) hemis.insert(std::move(hidden));
		return r;
	}
	/// The hemis whose values make up that of @p h in the case @p holds, "" for
	/// the identity.
	std::set<std::string> below(const std::string& h,
		const std::vector<bool>& holds) const
	{
		std::set<std::string> out{ h };
		for (size_t before = 0; before != out.size(); ) {
			before = out.size();
			for (size_t i = 0; i < found.size(); ++i)
				if (holds[i] && out.contains(found[i].second))
					out.insert(found[i].first);
		}
		return out;
	}
	/// What the T and F in a formula leave open: whether it can be T, and F.
	struct outcomes {
		bool t = true, f = true;
		static outcomes neg(outcomes x) { return { x.f, x.t }; }
		static outcomes conj(outcomes x, outcomes y) { return { x.t && y.t, x.f || y.f }; }
		static outcomes disj(outcomes x, outcomes y) { return { x.t || y.t, x.f && y.f }; }
	};
	static outcomes outcomes_of(tref w) {
		const auto& t = tau::get(w);
		if (t.equals_T()) return { true, false };
		if (t.equals_F()) return { false, true };
		if (t.is(tau::wff)) return outcomes_of(t.first());
		if (tau_lang::is_connective(t.value.nt))
			return connective_value(t.value.nt, outcomes{},
				[&](size_t i) { return outcomes_of(t.child(i)); });
		// no trace and no algebra is empty
		if (t.is(tau::wff_always) || t.is(tau::wff_sometimes)) return outcomes_of(t.first());
		if (t.is(tau::wff_ex) || t.is(tau::wff_all)) return outcomes_of(t.second());
		return {};
	}
	/// After apart no inner binder hides a name of the block.
	tref in_case(tref w, const std::vector<bool>& holds) {
		if (auto s = read(w)) {
			const size_t i = static_cast<size_t>(std::ranges::find(found, s->first) - found.begin());
			return tau::get(tau::wff, tau::get(holds[i] == s->second
				? tau::wff_t : tau::wff_f));
		}
		auto [h, x] = application(w);
		if (!h) return map_children<node>(w, [&](tref c) { return in_case(c, holds); });
		tref arg = in_case(x, holds), all = nullptr;
		for (const std::string& g : below(*h, holds)) {
			tref y = g.empty() ? arg : base::call(g, { arg });
			all = all ? term(tau::bf_or, all, y) : y;
		}
		return all;
	}
	/// The block in the case @p holds, or nullptr where that case adds nothing to
	/// the others: for `ex` one that is F, for `all` one that is T. Any other case
	/// is kept as written, since a part that is F can give a variable its type.
	tref block_in(tref body, const std::vector<bool>& holds, bool some) {
		tref c = in_case(body, holds);
		if (const auto o = outcomes_of(c); some ? !o.t : !o.f) return nullptr;
		for (size_t i = found.size(); i-- > 0; ) if (!holds[i]) {
			// some x in g(x) and not in h(x)
			tref v = base::variable(witness, hemis.at(found[i].second).domain);
			tref x = bf(base::variable(witness));
			auto value = [&](const std::string& h) {
				return h.empty() ? x : in_case(base::call(h, { x }), holds); };
			tref fails = make(tau::bf_neq, term(tau::bf_and,
				value(found[i].first), bf(tau::get(tau::bf_neg,
					value(found[i].second)))), bit_term(false));
			fails = make(tau::wff_ex, v, fails);
			c = make(some ? tau::wff_and : tau::wff_imply, fails, c);
		}
		for (size_t i = block.size(); i-- > 0; )
			c = make(some ? tau::wff_ex : tau::wff_all, block[i], c);
		return c;
	}
	/// @p w with another name for what is bound inside under the name of a hemi
	/// of the block, whose calls are written there.
	tref apart(tref w) {
		const auto& t = tau::get(w);
		if (!t.has_child()) return w;
		if (is_logical_or_functional_quant<node>(w))
		if (const std::string name = name_of(t.first()); hemis.contains(name))
		{
			auto used = [&](const std::string& s) {
				return tau::get(n).find_top([&](tref x) {
					return base::used_name(x) == s; }) != nullptr
					|| !names.insert(s).second; };
			size_t i = 1;
			while (used(name + "_" + std::to_string(i))) ++i;
			const std::string now = name + "_" + std::to_string(i);
			w = map_children<node>(w, [&](tref c) { return with_name<node>(c, name, now); });
		}
		return map_children<node>(w, [this](tref c) { return apart(c); });
	}
	std::set<std::string> names; // given by apart

	/// The block without the sentences, or nullptr when it has none.
	tref run() {
		tref body = n;
		const typename node::type q = tau::get(n).get_type();
		tref w = n;
		while (true) {
			const auto& t = tau::get(w);
			if (t.get_type() != q) break;
			block.push_back(t.first());
			const std::string x = name_of(t.first());
			hemis.erase(x);
			tref type = annotation(t.first());
			if (base::operator_name(type) == apply_hemi) {
				auto [domain, range] = base::algebras_of(type);
				// over a finite algebra all arguments are allowed
				if (!domain || tau::get(domain).get_string() != "bv")
					hemis[x] = { domain, range && ordered(range) };
			}
			body = t.second();
			while (tau::get(body).child_is(tau::wff)) body = tau::get(body).first();
			w = tau::get(body).has_child() ? tau::get(body).first() : body;
		}
		if (hemis.empty()) return nullptr;
		body = collect(body);
		if (found.empty()) return nullptr;
		body = apart(body);
		const bool some = q == tau::wff_ex;
		tref out = nullptr;
		std::vector<bool> holds(found.size(), true);
		while (true) {
			poll_limits();
			if (tref c = block_in(body, holds, some); c)
				out = !out ? c : make(some ? tau::wff_or : tau::wff_and, out, c);
			size_t i = 0;
			while (i < holds.size() && !holds[i]) holds[i++] = true;
			if (i == holds.size()) break;
			holds[i] = false;
		}
		return out ? out : some ? tau::_F() : tau::_T();
	}
};

/// A finite graph shared by the whole formula. Its images are either
/// variables at the operator binder or constants of the command.
template <NodeType node>
struct rigid_map : operator_syntax<node> {
	using base = operator_syntax<node>;
	using tau = tree<node>;
	using pass = constant_operator_pass<node>;
	using base::fail, base::bf, base::term, base::make, base::annotation,
		base::name_of, base::bit_term, base::variable;

	typename pass::constant& k;
	const std::string& name;
	using add_image = std::function<void(tref, const std::string&)>;
	using visible = std::function<bool(const std::string&)>;
	add_image add;
	visible outside;
	std::multimap<std::string, size_t> inner; // binder name and depth
	bool ordered;
	enum class witness { zero, greatest, identity, block, projection };
	std::optional<witness> chosen{};
	tref block = nullptr, weight = nullptr;

	rigid_map(typename pass::constant& k, const std::string& name,
		add_image add, visible outside = {})
		: k(k), name(name), add(std::move(add)), outside(std::move(outside)),
		  ordered(axioms<node>::ordered(k.range)) {}

	bool hidden(tref x) const {
		return is_logical_or_functional_quant<node>(x)
			&& name_of(tau::get(x).first()) == name;
	}
	// Only applications still count here. Their named images have
	// already left the map and are held fixed in the direction test.
	bool uses(tref x) const { return base::mentions(x, name, false); }
	/// In which direction can the formula change when the hemi grows?
	/// 0 independent, 1 increasing, 2 decreasing, 3 no single direction.
	unsigned direction(tref n, bool positive = true) const {
		const auto& t = tau::get(n);
		if (is_logical_or_functional_quant<node>(n)) return name_of(t.first()) == name
			? 0 : direction(t.second(), positive);
		if (const auto* f = base::term_symbol(n); f && *f == name) {
			// A hemi grows in both the map and its argument. Both
			// occurrences count, even when a complement separates them.
			unsigned d = positive ? 1 : 2;
			for (tref a : call_arguments<node>(t[0].first()))
				d |= direction(a, positive);
			return d;
		}
		if (!t.has_child()) return 0;
		auto left = [&](bool p) { return direction(t.first(), p); };
		auto right = [&](bool p) { return direction(t.second(), p); };
		switch (t.get_type()) {
		case tau::bf_neg: return left(!positive);
		case tau::bf_lteq: case tau::bf_lt:
		case tau::bf_ngteq: case tau::bf_ngt:
			return ordered ? (left(!positive) | right(positive)) : uses(n) ? 3 : 0;
		case tau::bf_gteq: case tau::bf_gt:
		case tau::bf_nlteq: case tau::bf_nlt:
			return ordered ? (left(positive) | right(!positive)) : uses(n) ? 3 : 0;
		case tau::bf_eq: case tau::bf_neq: {
			if (t.children_size() != 2) return uses(n) ? 3 : 0;
			// Equality to bottom is an upper bound, equality to top
			// a lower bound. No other equality is an inclusion.
			const bool up = positive == t.is(tau::bf_eq);
			for (size_t i = 0; i != 2; ++i) {
				if (!t[i].is(tau::bf)) continue;
				if (t[i].child_is(tau::bf_t)) return i ? left(up) : right(up);
				if (t[i].child_is(tau::bf_f)) return i ? left(!up) : right(!up);
			}
			return uses(n) ? 3 : 0;
		}
		case tau::wff: case tau::bf: case tau::wff_once: case tau::wff_historically:
		case tau::bf_or: break;
		case tau::bf_and:
			// A juxtaposition can be a function application.
			if (t.value.data && uses(n)) return 3;
			break;
		default:
			if (!tau_lang::is_connective(t.value.nt) && !is_temporal_quantifier<node>(n))
				return uses(n) ? 3 : 0;
		}
		unsigned d = 0;
		size_t i = 0;
		for (tref c : t.children()) {
			int way = operand_way(t.value.nt, i++);
			d |= way ? direction(c, positive == (way > 0)) : uses(c) ? 3 : 0;
		}
		return d;
	}

	// Step zero exists on every trace. A signature constant must be
	// chosen before even that input, so it has no outside scope.
	static bool fixed_argument(tref a, const auto& bound, const auto& available,
		bool step_zero)
	{
		return !base::can_lack_value(a) && !tau::get(a).find_top([&](tref y) {
			const auto& v = tau::get(y);
			if (ref_symbol<node>(y, refs::opaque) || v.is(tau::op_call) || v.is(tau::capture)
				|| is_functional_quantifier<node>(y)) return true;
			if (!v.is(tau::variable) || v.child_is(tau::uconst_name)) return false;
			if (v.child_is(tau::io_var)) return !step_zero || v[0].children_size() < 2
				|| !is_io_initial<node>(y) || get_io_time_point<node>(y) != 0;
			const auto s = name_of(y);
			return !base::constant_name(s) && (bound.contains(s) || !available(s));
		});
	}
	bool fixed(tref a) const {
		return fixed_argument(a, inner, [&](const std::string& s) {
			return outside && (s.starts_with(name + "@t") || outside(s));
		}, bool(outside));
	}
	tref image(tref a) {
		for (const auto& [arg, y] : k.at)
			if (tau::subtree_equals(arg, a)) return y;
		add(a, {});
		return k.at.back().second;
	}

	// The same read can carry its annotation on just one occurrence.
	static bool same(tref a, tref b) {
		if (tau::subtree_equals(a, b)) return true;
		const auto& x = tau::get(a);
		const auto& y = tau::get(b);
		return x.is(tau::bf) && x.child_is(tau::variable)
			&& y.is(tau::bf) && y.child_is(tau::variable)
			&& tau::subtree_equals(x[0].first(), y[0].first());
	}

	/// When this side matters, the other side must have the given truth
	/// value. A disjunction covers the argument only if BOTH alternatives do.
	struct guard { tref test; bool holds; const guard* next; size_t depth; };
	// The parts of a guard that hold at each later step too.
	static void lasting(tref x, bool holds, size_t depth, std::deque<guard>& out) {
		const auto& t = tau::get(x);
		if (t.is(tau::wff) || t.is(tau::wff_neg))
			lasting(t.first(), holds != t.is(tau::wff_neg), depth, out);
		else if (t.is(holds ? tau::wff_and : tau::wff_or)) {
			lasting(t.first(), holds, depth, out);
			lasting(t.second(), holds, depth, out);
		} else if (t.is(holds ? tau::wff_always : tau::wff_sometimes))
			out.push_back({ x, holds, out.empty() ? nullptr : &out.back(), depth });
	}
	// Collect the values of equalities that suffice on every branch.
	static bool cover(tref x, bool holds, trefs& at, const auto& accepts) {
		const auto& t = tau::get(x);
		if (t.is(tau::wff) || t.is(tau::wff_neg))
			return cover(t.first(), holds != t.is(tau::wff_neg), at, accepts);
		if (t.is(holds ? tau::wff_always : tau::wff_sometimes))
			return cover(t.first(), holds, at, accepts);
		if ((t.is(tau::bf_eq) && holds) || (t.is(tau::bf_neq) && !holds)) {
			if (t.children_size() != 2) return false;
			for (size_t i = 0; i != 2; ++i)
				if (accepts(t[i].get(), t[1-i].get())) {
					at.push_back(t[1-i].get());
					return true;
				}
			return false;
		}
		if (!(t.is(tau::wff_and) || t.is(tau::wff_or)
			|| t.is(tau::wff_imply) || t.is(tau::wff_rimply))) return false;
		const bool either = holds == t.is(tau::wff_and);
		const size_t from = at.size();
		const bool left = cover(t.first(), holds != t.is(tau::wff_imply), at, accepts);
		if (left == either) return left;
		if (!left) at.resize(from);
		return cover(t.second(), holds != t.is(tau::wff_rimply), at, accepts);
	}

	tref step() const {
		tref pair = *chosen == witness::block ? tau::get(tau::op_pair, block, weight)
			: tau::get(tau::op_pair, bit_term(true, k.domain),
				bit_term(*chosen == witness::greatest, k.range));
		return tau::get(tau::step_op, pair);
	}

	tref instance(tref arg) const {
		// Keep the declared type and the reads of the argument,
		// even when the map sends every element to zero.
		if (*chosen == witness::identity)
			return term(tau::bf_or, arg, bit_term(false, k.domain));
		if (*chosen == witness::projection) return term(tau::bf_and, arg, weight);
		return bf(tau::get(tau::op_call, step(), arg));
	}
	// Only total reads can be replaced throughout a comparison. An
	// absent step decides a comparison according to the stars on its reads.
	static bool total(tref a, bool keep_reads = false, std::string_view table = {}) {
		return !base::can_lack_value(a) && !tau::get(a).find_top([&](tref x) {
			const auto& t = tau::get(x);
			if (const auto* f = ref_symbol<node>(x, refs::opaque))
				return table.empty() || *f != table || !plain_call_args<node>(x);
			return t.is(tau::op_call) || t.is(tau::capture)
				|| is_functional_quantifier<node>(x) || (!keep_reads && t.is(tau::io_var)
					&& (t.children_size() < 2 || is_io_shift<node>(x)
						|| is_io_ahead<node>(x) || (is_io_initial<node>(x)
							&& get_io_time_point<node>(x) != 0)));
		});
	}

	// A comparison of fixed images alone has just one truth value at
	// every step. Keep its occurrence separate from any shadowing scope.
	trefs tests, marks;
	tref test(tref w) {
		if (!outside || pass::atom_count(k.rows) || !fixed(w)) return w;
		for (size_t i = 0; i < tests.size(); ++i)
			if (tau::subtree_equals(w, tests[i])) return marks[i];
		tests.push_back(w);
		marks.push_back(make(tau::bf_eq, bf(variable(name + "@case"
			+ std::to_string(tests.size()))), bit_term(false)));
		return marks.back();
	}
	// Split at the whole argument or at a guarded read in it. Replacing
	// it throughout also turns h(i) = i into fixed tests at the guard values.
	tref guarded(tref x, const guard* g) {
		trefs at;
		tref a = nullptr;
		auto match = [&](tref y) {
			const auto* h = base::term_symbol(y);
			if (!h || *h != name) return false;
			const auto args = call_arguments<node>(tau::get(y)[0].first());
			if (args.size() != 1 || fixed(args[0]) || !total(args[0])) return false;
			auto covered = [&](tref part) {
				auto at_argument = [&](tref arg, tref value) {
					return same(arg, part) && fixed(value); };
				for (auto when = g; when; when = when->next) {
					// Crossing a binder keeps the step. The argument
					// must still name what it named at the guard, and
					// fixed(value) checks the other side of the equality.
					if (when->depth < inner.size() && std::ranges::any_of(inner,
						[&](const auto& binding) {
							return binding.second > when->depth
								&& base::mentions(part, binding.first, false);
						})) continue;
					at.clear();
					if (cover(when->test, when->holds, at, at_argument)) {
						a = part;
						return true;
					}
				}
				return false;
			};
			if (covered(args[0])) return true;
			// A typed application in a quotation can still have a
			// moving argument even when each read in it is fixed.
			if (outside) return false;
			const auto domain = base::type_id(k.domain);
			return tau::get(args[0]).find_top([&](tref part) {
				const auto& t = tau::get(part);
				return t.is(tau::bf) && t.child_is(tau::variable)
					&& t[0].child_is(tau::io_var)
					&& (t.get_ba_type() == domain || get_effective_ba_type<node>(t.first()) == domain)
					&& covered(part);
			}) != nullptr;
		};
		if (!tau::get(x).find_top(match)) return nullptr;
		// Substitution cannot cross a binding or an opaque call. Another
		// constant operator, @:s or @hemi<:s>, reads its argument alone.
		if (tau::get(x).find_top([&](tref y) {
			const auto* f = ref_symbol<node>(y, refs::opaque);
			return is_functional_quantifier<node>(y) || (f && *f != name
				&& !(f->starts_with('@') && f->find(':') != f->npos));
		})) return nullptr;
		tref out = nullptr;
		for (tref p : at) {
			tref value = term(tau::bf_or, p, bit_term(false, k.domain));
			tref on = make(tau::bf_eq, a, value);
			tref instance = rewriter::replace<node>(x, a, value);
			tref branch = make(tau::wff_and, on, test(read(instance, g)));
			out = out ? make(tau::wff_or, out, branch) : branch;
		}
		return out;
	}

	tref read(tref x, const guard* g = nullptr) {
		const auto& t = tau::get(x);
		if (this->error || !t.has_child() || hidden(x)) return x;
		if (is_logical_or_functional_quant<node>(x)) {
			auto i = inner.emplace(name_of(t.first()), inner.size() + 1);
			tref body = read(t.second(), g);
			inner.erase(i);
			return linker<node>::rebuilt(x, { t.first(), body });
		}
		if (const auto* h = base::term_symbol(x); h && *h == name) {
			tref ref = t[0].first();
			const trefs args = call_arguments<node>(ref);
			if (args.size() != 1) {
				fail("apply the operator " + name + " to one argument, as in " + name + "(x)");
				return x;
			}
			if (tref type = annotation(ref); type && base::type_text(type) != base::type_text(k.range)) {
				fail("the value of " + name + " has type " + base::type_text(k.range)
					+ ", but the call says " + base::type_text(type));
				return x;
			}
			tref a = read(args.front(), g);
			if (k.atoms) return pass::at_atoms(k, a, add);
			if (chosen) return instance(a);
			return fixed(a) ? image(a) : base::call(name, { a });
		}
		if (base::used_name(x) == name) {
			fail("the operator " + name + " stands where an element does. "
				"Apply it to an argument, as in " + name + "(x)");
			return x;
		}
		if (g && t.is(tau::wff) && inference_atom<node>(t[0].value.nt))
			if (tref cases = guarded(x, g)) return cases;
		if (!k.atoms && !chosen && (t.is(tau::wff_and) || t.is(tau::wff_or)
			|| t.is(tau::wff_imply) || t.is(tau::wff_rimply))) {
			guard left{ t.second(), t.is(tau::wff_and) || t.is(tau::wff_rimply), g, inner.size() };
			guard right{ t.first(), t.is(tau::wff_and) || t.is(tau::wff_imply), g, inner.size() };
			return linker<node>::rebuilt(x, { read(t.first(), &left), read(t.second(), &right) });
		}
		// A predicate or a temporal operand can read a different step. At a
		// later one the parts under an `always` of their own still hold.
		std::deque<guard> kept;
		if (is_future_temporal_quantifier<node>(x)) {
			for (auto when = g; when; when = when->next)
				lasting(when->test, when->holds, when->depth, kept);
			g = kept.empty() ? nullptr : &kept.back();
		} else if (is_temporal_quantifier<node>(x) || t.is(tau::wff_once)
			|| t.is(tau::wff_historically) || ref_symbol<node>(x, refs::opaque)) g = nullptr;
		return map_children<node>(x, [&](tref c) { return read(c, g); });
	}

	// Among the extensions of a graph that has one there is a greatest hemi.
	// An increasing comparison holds there when some extension meets it, a
	// decreasing one when all extensions do.
	tref at_greatest(tref x, tref graph) const {
		const auto& t = tau::get(x);
		if (!t.has_child() || hidden(x)) return x;
		if (t.is(tau::wff) && is_atomic_fm<node>(x) && uses(x)) {
			const bool up = direction(x) == 1;
			return make(up ? tau::wff_ex : tau::wff_all, variable(name, k.type),
				make(up ? tau::wff_and : tau::wff_imply, graph, x));
		}
		if (is_logical_or_functional_quant<node>(x)) {
			const auto s = name_of(t.first());
			if (!s.empty() && tau::get(graph).find_top([&](tref v) {
				return name_of(v) == s; })) {
				// Moving the graph inside must not capture an outer argument.
				x = map_children<node>(x, [&](tref c) {
					return with_name<node>(c, s, name + "@inner@" + s);
				});
			}
		}
		return map_children<node>(x, [&](tref c) { return at_greatest(c, graph); });
	}

	// Split on fixed comparisons at the original binder. After each
	// choice, the temporal part reads only the tests that still move.
	tref bind(tref body, const typename node::type& q) const {
		const bool some = q == tau::wff_ex;
		const tref graph = pass::fact(k, name);
		tref out = nullptr;
		for (point bits(tests.size()); bits; ++bits) {
			poll_limits();
			subtree_map<node, tref> values;
			tref facts = graph;
			for (size_t i = 0; i < tests.size(); ++i) {
				values.emplace(marks[i], bits.bits[i] ? tau::_T() : tau::_F());
				facts = base::both(facts, bits.bits[i] ? tests[i]
					: tau::get(tau::wff, tau::get(tau::wff_neg, tests[i])));
			}
			tref part = values.empty() ? body : rewriter::replace<node>(body, values);
			// When no image remains in time, only feasibility of the
			// fixed tests is quantified, also for the universal premise.
			const bool separate = !values.empty() && !tau::get(part).find_top(
				[&](tref x) { return name_of(x).starts_with(name + "@t"); });
			auto bind_images = [&](auto kind, tref w) {
				for (size_t i = k.at.size(); i-- > 0; )
					w = make(kind, tau::get(k.at[i].second).first(), w);
				return w;
			};
			if (separate) facts = bind_images(tau::wff_ex, facts);
			if (facts) part = make(some ? tau::wff_and : tau::wff_imply, facts, part);
			if (!separate) part = bind_images(q, part);
			out = out ? make(some ? tau::wff_or : tau::wff_and, out, part) : part;
		}
		return out;
	}

	tref reduce(tref body, bool some, bool whole = true, bool images_first = false) {
		// Finite columns and equality guards also work in an operand.
		// Both extremum arguments need the complete scope of the map.
		const bool hemi = whole && !k.atoms && k.op == apply_hemi;
		if (hemi && k.at.empty()) {
			const unsigned d = direction(body);
			if (d == 1 || d == 2) {
				// For a run, h(x) under x = p commits exactly the
				// same image as h(p). Read the whole guarded body
				// before splitting its rules or committing a map.
				if (images_first) {
					const size_t before = k.at.size();
					tref guarded_body = read(body);
					if (this->error) return nullptr;
					if (!uses(guarded_body)) return guarded_body;
					// The unbounded calls still need one map. Its
					// instances include the fixed calls of this trial.
					k.at.resize(before);
				}
				chosen = (d == 1) == some ? witness::greatest : witness::zero;
			}
		}
		body = read(body);
		if (this->error) return nullptr;
		if (k.atoms || chosen || !uses(body)) return body;
		if (!hemi || k.at.empty() || direction(body) != (some ? 1u : 2u)) return nullptr;
		k.prescribed = pass::graph(k, name);
		body = at_greatest(body, k.prescribed);
		return uses(body) ? nullptr : body;
	}
};

/// Two implications on the same trace, low => formula => high. The
/// connective algebra used for division already exchanges the endpoints
/// under negation, including the two occurrences of an equivalence.
template <NodeType node>
struct trace_bounds : operator_syntax<node> {
	using tau = tree<node>;
	using base = operator_syntax<node>;
	struct pair { tref low, high; };
	using base::make;
	/// What stands for an operator in the bound that fixes its map: nothing
	/// fixed, only a choice at each place, the fixed maps joined in one
	/// formula, or, beside a nested operator over time, each in a formula of
	/// its own. The chain game is a sufficient condition at the root.
	enum class maps { local, each, joint, chain };

	static bool temporal(tref x) {
		const auto& t = tau::get(x);
		return is_temporal_quantifier<node>(x) || t.is(tau::wff_once)
			|| t.is(tau::wff_historically);
	}

	// A clock can leave G (dually F) just one test. On all other
	// intervals its operand is forced true (false) before choosing a
	// map. The one remaining step may consult the map many times.
	static bool one_test(tref w, bool always) {
		const auto& body = tau::get(w);
		if (!body.find_top(is<node, tau::constraint>) || body.find_top(temporal))
			return false;
		std::set<int_t> changes{ 0 };
		tref clock = nullptr;
		for (tref c : body.select_top(is<node, tau::constraint>)) {
			const auto& op = tau::get(c)[0];
			if (op.children_size() != 2 || op[0].is(tau::num) == op[1].is(tau::num))
				return false;
			tref v = op[0].is(tau::num) ? op.second() : op.first();
			if (clock && !tau::subtree_equals(clock, v)) return false;
			clock = v;
			for (int_t t : constraint_changes<node>(c)) changes.insert(t);
		}
		bool used = false;
		for (auto i = changes.begin(); i != changes.end(); ++i) {
			poll_limits();
			auto o = axioms<node>::outcomes_of(constraints_at<node>(w, *i));
			if (!(always ? o.f : o.t)) continue;
			auto next = std::next(i);
			if (used || next == changes.end() || *next - *i != 1) return false;
			used = true;
		}
		return true;
	}

	// Input is a formula, before linking. All temporal operands and
	// the bodies of quantifiers are increasing in their truth sets.
	static pair through(tref w, const auto& at) {
		if (auto p = at(w)) return *p;
		const auto& t = tau::get(w);
		const auto& op = t[0];
		if (tau_lang::is_connective(op.value.nt)) {
			using ends = open_ends<node>;
			auto p = connective_value(op.value.nt, ends{}, [&](size_t i) {
				auto [lo, hi] = through(op.child(i), at);
				return ends::formulas(lo, hi);
			});
			return { p.least.template as_formula<node>(),
				p.greatest.template as_formula<node>() };
		}
		if (!temporal(t.first()) && !is_quantifier<node>(t.first()))
			return { w, w };
		trefs lo, hi;
		for (tref c : op.children()) {
			auto p = tau::get(c).is(tau::wff) ? through(c, at) : pair{c, c};
			lo.push_back(p.low);
			hi.push_back(p.high);
		}
		auto put = [&](const trefs& ch) {
			return tau::get(tau::wff, linker<node>::rebuilt(t.first(), ch)); };
		return { put(lo), put(hi) };
	}

	static auto extra_input(tref input) {
		std::set<std::string> used;
		if (input) for (tref x : tau::get(input).select_all(is<node, tau::var_name>))
			used.insert(tau::get(x).get_string());
		return [used = std::move(used)](tref offset, tref type) mutable {
			std::string key = "i@image";
			while (!used.insert(key).second) key += "_";
			tref io = tau::get(node::input_variable(), tau::build_var_name(key), offset);
			return base::bf(base::variable(io, type));
		};
	}

	// A program that wins for arbitrary extra inputs also wins when
	// fed the images of the current inputs under a fixed hom. This
	// simulation is causal. It says nothing about a loss: the extra
	// inputs need not even agree at two visits to the same argument.
	static tref observations(tref w, const std::string& name, tref range, auto& fresh)
	{
		if (tau::get(w).find_top([&](tref x) {
			return is_logical_or_functional_quant<node>(x)
				&& base::name_of(tau::get(x).first()) == name;
		})) return nullptr;
		const auto& ctx = *definitions<node>::instance().get_io_context();
		tref facts = nullptr;
		auto direct = [&](tref x) {
			const auto* h = base::term_symbol(x);
			if (!h || *h != name) return false;
			const auto args = call_arguments<node>(tau::get(x)[0].first());
			if (args.size() != 1) return false;
			const auto& a = tau::get(args.front());
			if (!a.child_is(tau::variable) || !a[0].child_is(tau::io_var)) return false;
			const auto& io = a[0][0];
			if (!io.child_is(tau::var_name) || io.children_size() != 2 || !io[1].has_child()
				|| is_io_initial<node>(io.get()) || !rigid_map<node>::total(args.front()))
				return false;
			return io_var_direction<node>(resolve_io_vars<node>(ctx, io.get())) == 1;
		};
		for (tref x : tau::get(w).select_top(direct)) {
			const auto args = call_arguments<node>(tau::get(x)[0].first());
			const auto& io = tau::get(args.front())[0][0];
			facts = base::both(facts, make(tau::bf_eq, x, fresh(io.second(), range)));
		}
		return facts;
	}

	// A sufficient game for ex h G P, including its dual !all h F !P.
	// Supply a nonempty part k as an extra current input, starting at
	// one. Ask for a local hom taking k to one and each observed argument
	// to zero or one. Intersect k with each argument or its complement
	// according to that answer. Its image is still one, so it can be fed
	// back at the next step. An ultrafilter through the descending chain
	// realizes every answer at once, also as a hemi or an XOR map.
	// This is a strategy for the whole question, never a substitution
	// under another binder or an equivalence.
	static tref descending(tref input, tref fm, tref binder) {
		if (tau::get(input).find_top(is<node, tau::output_def>)) return nullptr;
		bool neg = false;
		auto unwrap = [&](tref w) {
			while (tau::get(w).child_is(tau::wff_neg) || tau::get(w).child_is(tau::wff)) {
				if (tau::get(w).child_is(tau::wff_neg)) {
					neg = !neg;
					w = tau::get(w)[0].first();
				} else w = tau::get(w).first();
			}
			return tau::get(w).first();
		};
		tref root = unwrap(fm);
		const auto& q = tau::get(binder);
		if (!tau::subtree_equals(root, binder) || !q.is(neg ? tau::wff_all : tau::wff_ex))
			return nullptr;
		const auto& time = tau::get(unwrap(q.second()));
		if (!time.is(neg ? tau::wff_sometimes : tau::wff_always)) return nullptr;
		tref body = time.first();
		const auto name = base::name_of(q.first());
		const auto [domain, range] = base::algebras_of(base::annotation(q.first()));
		if (!domain || !range) return nullptr;
		tref offset = nullptr;
		// All observations have to be known when feeding back the part.
		// No quantified family of arguments, hidden read or future step.
		if (base::can_lack_value(body) || tau::get(body).find_top([&](tref x) {
			const auto& t = tau::get(x);
			if (temporal(x) || is_logical_or_functional_quant<node>(x)
				|| t.is(tau::op_call) || t.is(tau::capture)) return true;
			if (const auto* f = ref_symbol<node>(x, refs::opaque))
				return *f != name || !plain_call_args<node>(x);
			if (!t.is(tau::io_var)) return false;
			if (t.children_size() != 2 || !t[1].has_child() || is_io_initial<node>(x)
				|| is_io_shift<node>(x) || is_io_ahead<node>(x)) return true;
			offset = t.second();
			return false;
		}) || !offset) return nullptr;
		tref k = extra_input(input)(offset, domain);
		tref facts = make(tau::bf_eq, base::call(name, { k }), base::bit_term(true, range));
		if (pack_modular_width<node>(base::type_id(range)) != 1) {
			for (tref x : tau::get(body).select_all([&](tref y) {
				const auto* f = base::term_symbol(y);
				return f && *f == name;
			})) facts = base::both(facts, make(tau::wff_or,
				make(tau::bf_eq, x, base::bit_term(false, range)),
				make(tau::bf_eq, x, base::bit_term(true, range))));
		}
		tref hom = tau::get(node(tau::type, dict("hom")), domain, range);
		if (neg) body = tau::get(tau::wff, tau::get(tau::wff_neg, body));
		tref choose = make(tau::wff_ex, base::variable(name, hom), base::both(facts, body));
		tref test = make(tau::wff_or, make(tau::bf_eq, k, base::bit_term(false, domain)), choose);
		return tau::get(tau::wff, tau::get(tau::wff_always, test));
	}

	// Keep every call of a non-temporal formula under ONE binder.
	// These are quantifiers on the trace. An extra output stream
	// would require a decision without knowing the future.
	static pair local(tref body, tref v, const std::string& name, tref observe, tref input) {
		auto fresh = extra_input(observe ? input : nullptr);
		return through(body, [&](tref w) -> std::optional<pair> {
			if (!base::mentions(w, name, false)) return pair{w, w};
			if (tau::get(w).find_top(temporal)) return {};
			if (observe) if (tref f = observations(w, name, observe, fresh))
				return pair{make(tau::wff_all, v, make(tau::wff_imply, f, w)),
					make(tau::wff_ex, v, make(tau::wff_and, f, w))};
			return pair{make(tau::wff_all, v, w), make(tau::wff_ex, v, w)};
		});
	}

	// A candidate is substituted throughout the original scope. The
	// disjunction (dually conjunction) of them stays at the operator binder.
	// Each of them alone implies it (dually is implied by it).
	static std::vector<pair> at_binder(tref n, tref input, bool strong, maps how) {
		using witness = typename rigid_map<node>::witness;
		const auto& q = tau::get(n);
		const bool some = q.is(tau::wff_ex);
		tref type = base::annotation(q.first());
		const auto [domain, range] = base::algebras_of(type);
		typename constant_operator_pass<node>::constant k{
			.op = base::operator_name(type), .type = type,
			.domain = domain, .range = range };
		const std::string name = base::name_of(q.first());
		rigid_map<node> map(k, name, {});
		const bool same = base::type_text(k.domain) == base::type_text(k.range);
		// Only the winning test can simulate a fixed map this way.
		const bool observe = strong && !same && k.op == apply_hom
			&& !tau::get(input).find_top(is<node, tau::output_def>);
		pair p = local(q.second(), q.first(), name, nullptr, input);
		if (observe) {
			// A single simulated map can witness an existential or
			// refute a universal. It cannot stand for every map.
			auto one = local(q.second(), q.first(), name, range, input);
			if (some) p.low = one.low;
			else p.high = one.high;
		}
		if (how == maps::local) return { p };
		trefs fixed;
		auto take = [&](witness h) {
			map.chosen = h;
			tref part = map.read(q.second());
			if (how == maps::joint && !fixed.empty()) fixed[0] =
				make(some ? tau::wff_or : tau::wff_and, fixed[0], part);
			else fixed.push_back(part);
		};
		if (same) take(witness::identity);
		if (k.op != apply_hom) take(witness::zero);
		if (k.op == apply_hemi) take(witness::greatest);
		// For every valuation of the extra signature constants these
		// are legal maps. A block test preserves union. Intersection
		// distributes over both union and symmetric difference.
		if (k.op == apply_hemi || (same && k.op == apply_xhemi)) {
			std::set<std::string> used;
			for (tref c : tau::get(input).select_all(is<node, tau::uconst_name>))
				used.insert(tau::get(c).get_string());
			auto parameter = [&](std::string key, tref type) {
				while (!used.insert(key).second) key += "_";
				return base::bf(base::variable(tau::get(tau::uconst_name, key), type));
			};
			map.weight = parameter(":@map_value", k.range);
			if (same) take(witness::projection);
			if (k.op == apply_hemi) {
				map.block = parameter(":@map_block", k.domain);
				take(witness::block);
			}
		}
		// With no named witness, success for every local map suffices
		// for any one fixed map. Boolean homomorphisms exist here.
		if (fixed.empty()) return { p };
		std::vector<pair> out;
		for (tref part : fixed) {
			(some ? p.low : p.high) = part;
			out.push_back(p);
		}
		return out;
	}

	/// Does another operator over time stand in the scope of @p n in @p fm, or
	/// @p n in its scope? Joining the maps of both would multiply the copies.
	static bool nested(tref fm, tref n) {
		auto holds = [](tref x, tref y) {
			return tau::get(x).find_top([&](tref z) {
				return tau::subtree_equals(z, y); }) != nullptr;
		};
		return tau::get(fm).find_top([&](tref x) {
			return is_quantifier<node>(x) && !base::operator_name(
					base::annotation(tau::get(x).first())).empty()
				&& tau::get(x).find_top(temporal) && !tau::subtree_equals(x, n)
				&& (holds(x, n) || holds(n, x));
		}) != nullptr;
	}

	// Only replace a binder in the main formula. A definition or a
	// value of type tau can be used again in an unrelated question.
	// Empty when the binder @p n cannot be replaced.
	static trefs split(tref input, tref n, bool strong, maps how) {
		using tt = typename tau::traverser;
		tref fm = tau::get(input).is(tau::spec)
			? (tt(input) | tau::main | tau::wff | tt::ref) : input;
		if (!fm || !tau::get(fm).is(tau::wff)
			|| tau::get(fm).find_top(is_semantic_operator<node>)) return {};
		if (how == maps::each && !nested(fm, n)) how = maps::joint;
		std::vector<pair> parts;
		trefs out;
		for (size_t i = 0; i == 0 || i < parts.size(); ++i) {
			tref x;
			if (how == maps::chain) {
				if (!strong || !(x = descending(input, fm, n))) return {};
			} else {
				pair p = through(fm, [&](tref w) -> std::optional<pair> {
					if (!tau::subtree_equals(tau::get(w).first(), n)) return {};
					if (parts.empty()) parts = at_binder(n, input, strong, how);
					return parts[i];
				});
				if (parts.empty()) return {};
				x = strong ? p.low : p.high;
			}
			if (fm != input) x = map_children<node>(input, [&](tref c) {
				return tau::get(c).is(tau::main) ? tau::get(tau::main, x) : c; });
			// Under the other polarity no fixed map is read.
			if (std::ranges::none_of(out, [&](tref y) {
				return tau::subtree_equals(x, y); })) out.push_back(x);
		}
		return out;
	}
};

/// Names are introduced after the names in their definitions. Bind the
/// selected suffix entries and their dependants here, in reverse order.
/// Compact the others in place so they can be bound farther out.
template <NodeType node, typename Value>
tref bind_values(tref w, std::vector<Value>& values, size_t from,
	const auto& pick, const auto& bind)
{
	using tau = tree<node>;
	std::vector<Value> here;
	std::set<size_t> names;
	auto uses = [&](tref x) {
		const auto& t = tau::get(x);
		return t.is(tau::variable) && t.child_is(tau::var_name)
			&& names.contains(t[0].get_string_id());
	};
	size_t keep = from;
	for (size_t i = from; i < values.size(); ++i) {
		const auto& v = values[i];
		if (pick(v) || (!names.empty() && tau::get(v.says).find_top(uses))) {
			names.insert(tau::get(v.v)[0].get_string_id());
			here.push_back(v);
		} else values[keep++] = v;
	}
	values.resize(keep);
	for (size_t i = here.size(); i-- > 0; ) w = bind(here[i], w);
	return w;
}

/// The operators that are bound or written.
template <NodeType node>
struct operator_linker : operator_syntax<node> {
	using base = operator_syntax<node>;
	using tau = tree<node>;
	using base::fail, base::text, base::bf, base::term, base::make,
		base::variable, base::annotation, base::bit_term, base::name_of, base::mentions;

	using shape = typename base::shape;
	using fn = operator_term<node>;

	/// What a name stands for in the scope being read.
	struct entry {
		std::string name;
		std::string_view op{};  // the atom or function term, empty for an element
		shape domain{}, range{};
		tref term_binder = nullptr;
		bool on_functions() const { return domain.functions || range.functions; }
		bool kernel() const { return op == term_kernel || op == term_ring_kernel; }
		bool needs_partition() const { return op == apply_hom && domain.functions; }
	};
	std::vector<entry> scope;
	/// The names given to values whose formula is still being read, each with
	/// the formula that says what it names. One that is @p here is bound where
	/// it is used, any other as far out as its variables allow.
	struct value { tref v, says; bool here; };
	std::vector<value> values;
	bool in_function = false; // in the body of the definition of a function
	// A generated case may have lost the last application of a map.
	// The original block supplies and checks the types of all its cases.
	enum class reading { source, types, cases };
	reading mode = reading::source;
	size_t named = 0;
	tref moving = nullptr; // a well-formed binder left by rigid_map
	operator_definitions<node> defs;
	bool in_definition = false;
	/// The predicate whose argument is read, when its body has a temporal
	/// operator, and "" elsewhere. A call stands for its body with the argument in
	/// place of the parameter, so there the argument is read at other steps too.
	std::string over_time;
	bool over_time_defined = true;
	/// What the messages say of it.
	std::string over_time_reason() const { return over_time
		+ (over_time_defined ? ", whose definition has a temporal operator"
			: ", which has no definition yet and may get one with a temporal operator"); }

	entry* lookup(const std::string& name) {
		for (auto it = scope.rbegin(); it != scope.rend(); ++it)
			if (it->name == name) return &*it;
		return nullptr;
	}
	/// The operator that the term @p n applies, or nullptr.
	entry* applied(tref n) {
		const auto* name = base::term_symbol(n);
		entry* e = name ? lookup(*name) : nullptr;
		return e && !e->op.empty() ? e : nullptr;
	}
	tref applies(tref n) {
		return tau::get(n).find_top([&](tref x) {
			return tau::get(x).is(tau::op_call) || applied(x); });
	}
	/// A parameter can itself stand for a moving read. A definition
	/// supplied later may introduce time, too.
	bool changes(tref t) {
		auto use = defs.inspect(t, nullptr, [this](const std::string& name) {
			return lookup(name) != nullptr; });
		return use.moving || !use.calls.empty();
	}
	/// A name for the element that the formula @p says says it is, bound @p here
	/// or as far out as its variables allow.
	tref name_for(const auto& says, bool here, tref type = nullptr) {
		const std::string name = value_prefix + std::to_string(++named);
		tref z = bf(variable(name));
		values.push_back({ variable(name, type), says(z), here });
		return z;
	}
	/// The element that is @p y when @p test is not 0, and 0 otherwise.
	tref chosen(tref test, tref y, bool here, tref type = nullptr) {
		// Inference sees z = 0 before z = y. Bind z in the range of y.
		// Substitution leaves the type on the term, but a newly built
		// step (including an extremal map) still has a written type.
		if (!type) type = annotation(tau::get(y).first(), tau::get(y).get_ba_type());
		return name_for([&](tref z) { return make(tau::wff_or,
			make(tau::wff_and, make(tau::bf_eq, test, bit_term(false)),
				make(tau::bf_eq, z, bit_term(false))),
			make(tau::wff_and, make(tau::bf_neq, test, bit_term(false)),
				make(tau::bf_eq, z, y))); }, here, type);
	}
	/// The value at @p arg of the operator between two algebras that has the
	/// variables called @p name.
	tref value_at(std::string_view op, const std::string& name, tref arg,
		tref type = nullptr)
	{
		return name_for([&](tref z) { return tau::get(tau::wff,
			tau::get(tau::wff_ref, tau::build_ref(std::string(op), {
				base::call(apply_in, { bf(variable(name + domain_suffix)), arg }),
				base::call(apply_out, { bf(variable(name + range_suffix)), z })
			}))); }, true, type);
	}

	// --- operators on functions -------------------------------------------------------
	//
	// The functions of n arguments over C are the tables of 2^n elements of C,
	// one for each point of 0 and 1, and every operation goes point by point.
	// So an operator into functions is one operator for each point b of its
	// range, and a hemi or an xhemi from functions is the union, the ring sum, of
	// one for each point a of its domain, applied to the value at a. A hom is
	// such a union in which the values at different a are disjoint and all of
	// them make 1: its part at a is a hom cut down to an element u_a, and the u_a
	// cut 1 into pieces.
	//
	// Over sbf[n] the values at the points are 0 or 1. An operator from such a
	// table has an element for each point a, its value when f(a) = 1. One between
	// two of them is a relation of points, which is a function of k + m
	// arguments; a hom takes each point back to one point, by k functions.

	/// The name of the part at the points a and b of the operator @p name.
	static std::string part(const std::string& name, size_t a, size_t b,
		const char* what = "")
	{
		return name + "@" + what + std::to_string(a) + "_" + std::to_string(b);
	}
	/// The type of the values of the parts of an operator: that of the range, and
	/// one point for the values 0 and 1.
	static tref values_type(const entry& e) {
		return e.range.bits ? base::named_type("bv", 1) : e.range.base; }

	/// The coefficients of a substitution or kernel are over the common
	/// base. Either side may say which. Bit coefficients fit every base.
	static tref scalar(const shape& D, const shape& C) {
		return !D.bits && D.base ? D.base : C.base;
	}
	/// Complete a function type whose base was left out.
	static void set_base(shape& s, tref type) {
		if (s.base || !type) return;
		s.base = type;
		s.type = base::named_type("bf", s.n, type);
	}
	/// Check the declaration before expanding even the first application.
	void check_declaration(entry& e, tref type) {
		auto& D = e.domain;
		auto& C = e.range;
		auto [domain, range] = base::algebras_of(type);
		D = this->shape_of(e.name, domain);
		C = this->result_shape(e.name, range);
		if (!is_operator_name(e.op)) {
			const auto& kind = tau::get(type).get_string();
			if (!D.functions) return fail("the operator " + e.name + " of type "
				+ kind + " is one on functions, and its type says which: write it as in "
				+ e.name + ":" + kind + "<bf<sbf>[1->1],bf<sbf>[1->1]>");
			this->check_scalars(e.name, kind, D, C);
			set_base(C, scalar(D, C));
			if (C.functions) set_base(D, scalar(D, C));
		} else if (D.bits && C.bits)
			e.op = e.op == apply_hom ? term_subst
				: e.op == apply_xhemi ? term_ring_kernel : term_kernel;
	}
	/// The variables that a quantifier over the operator @p e binds, and what is
	/// asked of them. Its uses have now supplied any further type information.
	std::pair<trefs, tref> bound_by(const entry& e) {
		trefs out;
		const shape& D = e.domain;
		const shape& C = e.range;
		if (!e.on_functions()) return { { variable(e.name + domain_suffix, D.type),
			variable(e.name + range_suffix, C.type) }, nullptr };
		if (e.op == term_subst) {
			for (size_t i = 1; i <= D.n; ++i)
				out.push_back(variable(part(e.name, i, 0), C.type));
			return { std::move(out), nullptr };
		}
		if (e.kernel()) {
			const size_t n = D.n + C.n;
			return { { variable(part(e.name, 0, 0), D.bits && C.bits
				? base::named_type("sbf", n)
				: base::named_type("bf", n, scalar(D, C))) }, nullptr };
		}
		tref says = nullptr, type = values_type(e);
		for (point b(C.n); b; ++b) {
			trefs pieces;
			for (point a(D.n); a; ++a) {
				const std::string name = part(e.name, a.index, b.index);
				if (!D.bits) out.push_back(variable(name + domain_suffix, D.base));
				out.push_back(D.bits ? variable(name, type) : variable(name + range_suffix, type));
				if (!e.needs_partition()) continue;
				const std::string u = D.bits ? name : part(e.name, a.index, b.index, "u");
				if (!D.bits) out.push_back(variable(u, type));
				pieces.push_back(bf(variable(u)));
			}
			says = base::partition(says, pieces.size(), [&](size_t i) { return pieces[i]; }, false);
		}
		return { std::move(out), says };
	}
	/// The value at @p arg of the operator on functions @p e.
	tref value_on_functions(const entry& e, tref arg) {
		const shape& D = e.domain;
		const shape& C = e.range;
		if (e.op == term_subst) {
			trefs args{ arg };
			for (size_t i = 1; i <= D.n; ++i)
				args.push_back(bf(variable(part(e.name, i, 0))));
			return fn::build(term_subst, D.n, C.n, args, D.bits);
		}
		if (e.kernel()) return fn::build(e.op.data(), D.n, C.n,
			{ bf(variable(part(e.name, 0, 0))), arg }, D.bits);
		trefs table;
		tref type = D.bits ? nullptr : values_type(e);
		for (point b(C.n); b; ++b) {
			tref all = nullptr;
			for (point a(D.n); a; ++a) {
				const std::string name = part(e.name, a.index, b.index);
				tref x = base::at_point(D, arg, a);
				tref y = D.bits ? chosen(x, bf(variable(name)), true)
					: value_at(e.op, name, x, type);
				if (e.needs_partition() && !D.bits)
					y = term(tau::bf_and, bf(variable(part(e.name, a.index, b.index, "u"))), y);
				all = all ? term(e.op == apply_xhemi ? tau::bf_xor : tau::bf_or,
					all, y) : y;
			}
			table.push_back(C.bits ? chosen(all, bit_term(true), true, C.base)
				: all);
		}
		return C.functions ? fn::build(term_table, 0, C.n, table, C.bits)
			: table[0];
	}

	/// The value of the operator @p e in the term @p t = h(..).
	tref value_of(tref t, entry& e) {
		const trefs args = call_arguments<node>(tau::get(t)[0].first());
		if (args.size() != 1) {
			fail("the operator " + e.name + " takes one argument, but is applied "
				"to " + std::to_string(args.size()));
			return t;
		}
		if (!over_time.empty() && mode != reading::types) {
			fail("the operator " + e.name + " is applied in an argument of "
				+ over_time_reason() + ". Its argument can be read at several "
				"steps. Write the body in place of the call, or pass an "
				"operator value at a fixed, total argument");
			return t;
		}
		const tref type = annotation(tau::get(t)[0].first());
		if (type && e.on_functions()) {
			const shape s = this->shape_of(e.name, type);
			const shape& c = e.range;
			if ((s.functions && (s.n != c.n || s.bits != c.bits))
				|| (s.base && c.base && base::type_text(s.base) != base::type_text(c.base)))
				fail("the operator " + e.name + " gives values of type "
					+ base::type_text(c.type) + ", but " + text(t)
					+ " is written with type " + base::type_text(type));
			set_base(e.range, s.base);
		}
		const entry h = e; // it moves when the argument opens a scope
		tref arg = rec(args[0]);
		return h.on_functions() ? value_on_functions(h, arg)
			: value_at(h.op, h.name, arg, type);
	}
	/// The term @p t, a written operator applied: the union of the values whose
	/// block meets the argument, a substitution, or a kernel.
	tref written(tref t, tref call) {
		const auto& c = tau::get(call);
		if (c.child_is(tau::gh_op)) {
			trefs args{ rec(c.second()) };
			for (tref g : c[0].children())
				if (tau::get(g).is(tau::bf)) args.push_back(rec(g));
			return fn::build(term_tuple, args.size() - 1, 0, args);
		}
		if (c.child_is(tau::lh_op)) {
			tref source = nullptr, type = nullptr;
			for (tref x : c[0].children())
				(tau::get(x).is(tau::type) ? type : source) = x;
			auto [domain, range] = base::algebras_of(type);
			const std::string name = text(t);
			const shape D = this->shape_of(name, domain), C = this->result_shape(name, range);
			if (!D.functions) {
				fail("the letters x1, x2, ... of the kernel " + name + " are the "
					"arguments of the function it is applied to and then those "
					"of its value: its type says how many, as in "
					"{x1 & x2}:lh<sbf[1],sbf[1]>");
				return t;
			}
			this->check_scalars(name, "lh", D, C);
			// over 0 and 1 on both sides it is a relation of points: the
			// linker of functions checks it (operator_term)
			trefs kernel{ tau::get(tau::source, tau::get(source).get_string()) };
			if (tref s = scalar(D, C)) kernel.push_back(tau::get(tau::typed, s));
			return fn::build(D.bits && C.bits ? term_relation : term_kernel,
				D.n, C.n, { bf(tau::get(tau::ba_constant, kernel)),
				rec(c.second()) }, D.bits);
		}
		if (!c.child_is(tau::step_op)) {
			fail("the constant in " + text(t) + " is no operator");
			return t;
		}
		trefs args;
		for (tref p : c[0].children()) {
			const auto& pair = tau::get(p);
			if (!pair.is(tau::op_pair)) continue;
			args.push_back(rec(pair.first()));
			args.push_back(rec(pair.second()));
		}
		tref arg = rec(c.second());
		// a name would have the value of one step, where the body of the
		// predicate that takes it reads several
		const bool moves = !over_time.empty() && changes(t);
		tref all = nullptr;
		for (size_t i = 0; i < args.size(); i += 2) {
			tref p = args[i], y = args[i + 1];
			if (in_function || moves) {
				tref a = annotation(tau::get(p).first()), b = annotation(tau::get(y).first());
				if (!a || !b) continue;
				const auto from = base::type_text(a), to = base::type_text(b);
				if (from.empty() || to.empty() || from == to) continue;
				fail("the operator in " + text(t) + " goes from " + from + " to " + to
					+ (in_function ? ", and a definition of a term has one type: "
						"write the operator where it is applied, or define a formula, "
						"as in J(x:" + from + ", y:" + to + ") := (y = hemi(...)(x)). "
						"A formula that is one call stands in parentheses: K(z) := (J(...))"
					: " and stands in an argument of " + over_time_reason()
						+ ". A term passed across steps has one algebra. "
						"Write the body of " + over_time + " in place of the call"));
				break;
			}
			tref m = term(tau::bf_and, p, arg);
			// the value at a stream is one of its step, and an atom is false
			// where y has no value, even when the block misses the argument
			bool external = false;
			const bool partial = defs.needs_guard(y, &external);
			const bool here = partial || defs.needs_guard(m, &external) || external;
			if (partial) y = name_for([&](tref z) { return make(tau::bf_eq, z, y); }, true);
			tref z = chosen(m, y, here);
			all = all ? term(tau::bf_or, all, z) : z;
		}
		if (!in_function && !moves) return all;
		args.push_back(arg);
		return base::call(apply_step, args);
	}

	/// The formula @p w with some of the names given since there were @p from of
	/// them bound around it: those that @p bound_here holds of, and those
	/// defined by one of these. What later ones use is bound outside.
	tref with_values(tref w, size_t from, const auto& bound_here) {
		// The conjunction carries the mark of condition_of_comparison: what
		// says reads is read by the comparisons in w that use the name, which
		// decides them where a step does not exist (comparison_reads).
		const node both(tau::wff_and);
		const node marked(both.nt, both.data, both.term, both.ba_type, 1);
		return bind_values<node>(w, values, from, bound_here, [&](const value& v, tref body) {
			return make(tau::wff_ex, v.v, tau::get(tau::wff, tau::get(marked, v.says, body)));
		});
	}
	tref with_all_values(tref w, size_t from) {
		return with_values(w, from, [](const value&) { return true; }); }

	/// Refuses the type @p type of what is no operator of a quantifier.
	void refuse_type(tref type) {
		if (!base::operator_name(type).empty())
			fail("the type " + base::type_text(type) + " is for the operators of "
				"ex and all: a stream, a constant or a definition that is an "
				"operator is not supported yet");
	}

	static constexpr const char* term_binder_reason =
		". Its values at 0 and 1 need not determine the meet or join. "
		"For a test on every value write a formula, as in all x (h(x) = 0)";

	// Move a join or meet through a map only when its argument attains
	// the extremum. A constant table attains either endpoint at every
	// tuple simultaneously. Keep the binder at the leaf so the function
	// linker still checks the arity, arguments and algebra of the call.
	struct extreme {
		tref value = nullptr;
		unsigned at = 0; // 1 at bottom, 2 at top, 3 at either
		bool full = false; // the extremum itself is bottom (meet) or top (join)
		bool crossed = false;
	};
	extreme extremum(tref t, const tau& q, const std::string& x, bool join) {
		if (x.empty()) return {};
		if (!mentions(t, x, false)) return { t, 3 };
		const auto& body = tau::get(t);
		const auto& c = body[0];
		const auto* f = base::local_call(c.get());
		const tref app = term_application<node>(t);
		const tref v = app ? applied_variable<node>(app) : nullptr;
		if (name_of(c.get()) == x || (f && *f == x) || (v && name_of(v) == x)) {
			trefs args;
			if (f || app) {
				args = call_arguments<node>(c.first());
				if (app) args.erase(args.begin());
				// A table at an endpoint is constant at every address,
				// including addresses computed with that same table.
				for (tref arg : args)
					if (!rigid_map<node>::total(arg, true, x)) return {};
			}
			// The binder below keeps the address for comparison_reads.
			// On a stored, already typed step keep it on the constant
			// table as well, including the stars of any missing samples.
			if (const auto type = body.get_ba_type(); type && type != untyped_type_id<node>()) {
				tref end = join ? tau::_1(type) : tau::_0(type);
				if (!body.find_top(is<node, tau::io_var>))
					return { end, join ? 2u : 1u, true };
				// Leave the binder in place if keeping the address
				// would otherwise leave a free use of its name.
				if (std::ranges::none_of(args, [&](tref a) { return mentions(a, x, false); }))
					return { base::element_at(end, args), join ? 2u : 1u, true };
			}
			return { bf(tau::get(join ? tau::bf_fex : tau::bf_fall, q.first(), t)),
				join ? 2u : 1u, true };
		}
		if (c.is(tau::bf_neg) || c.is(tau::op_comp)) {
			auto a = extremum(c.is(tau::op_comp) ? bf(c.first()) : c.first(), q, x, !join);
			if (!a.at) return {};
			a.value = tau::build_bf_neg(a.value);
			return a;
		}
		if (c.is(tau::bf_or) || (c.is(tau::bf_and) && !c.value.data)) {
			const auto a = extremum(c.first(), q, x, join);
			const auto b = extremum(c.second(), q, x, join);
			if (!(a.at & b.at)) return {};
			// Splitting an untyped binder would let its two uses infer
			// different arities or different algebras.
			if (a.at != 3 && b.at != 3 && !q[0].get_ba_type()) {
				tref type = annotation(q.first());
				if (!type || (tau::get(type).get_string() == "bf"
					&& (!base::has_parameter(type) || !base::type_parts(type).second)))
					return {};
			}
			// At a common endpoint, one zero factor or one top
			// summand suffices. The dual bounds need both operands.
			const bool full = join == c.is(tau::bf_or)
				? a.full || b.full : a.full && b.full;
			return { tau::get(body.value, tau::get(c.value, a.value, b.value)), a.at & b.at,
				full, a.crossed || b.crossed };
		}
		const entry* h = f ? lookup(*f) : nullptr;
		const bool step = c.is(tau::op_call) && c.child_is(tau::step_op);
		const bool stored = c.is(tau::bf_ref) && is_step_call<node>(c.first());
		trefs args;
		tref arg;
		if (step) {
			if (mentions(c.first(), x, false)) return {};
			arg = c.second();
		} else if (stored || (h && !h->on_functions() && is_operator_name(h->op))) {
			args = call_arguments<node>(c.first());
			if (args.empty() || (!stored && args.size() != 1)) return {};
			arg = args.back();
			args.pop_back();
			for (tref p : args) if (mentions(p, x, false)) return {};
		} else return {};
		auto a = extremum(arg, q, x, join);
		if (!a.at) return {};
		// XOR maps preserve zero but need not preserve order.
		if (h && h->op == apply_xhemi && (join || !a.full)) return {};
		a.full &= !join || (h && h->op == apply_hom);
		a.crossed = true;
		args.push_back(a.value);
		a.value = step ? bf(tau::get(tau::op_call, c.first(), a.value))
			: rewriter::replace<node>(t, plain_call_args<node>(c.first()),
				tau::build_ref_args(args));
		return a;
	}

	tref rec_term(tref n) {
		const auto& t = tau::get(n);
		const auto& c = t[0];
		const auto* f = base::local_call(c.get());
		entry* local = f ? lookup(*f) : nullptr;
		if ((local && !local->op.empty()) || c.is(tau::op_call)) {
			// A value needs a formula outside this term. Check the actual
			// application after the intervening term binders have taken scope.
			for (auto i = scope.rbegin(); i != scope.rend() && i->term_binder; ++i)
				if (mentions(n, i->name)) {
					fail("the variable " + i->name + " of "
						+ (tau::get(i->term_binder).is(tau::bf_fall) ? "fall" : "fex")
						+ " stands in the argument of an operator, in " + text(n)
						+ term_binder_reason);
					return n;
				}
			return local ? value_of(n, *local) : written(n, c.get());
		}
		if (c.is(tau::op_comp))
			return bf(tau::get(tau::bf_neg, rec_term(bf(c.first()))));
		if (c.is(tau::variable)) {
			const entry* e = lookup(name_of(c.get()));
			if (e && !e->op.empty()) fail("the operator " + e->name + " stands "
				"where an element does. An operator is applied, as in " + e->name
				+ "(x)");
			else refuse_type(annotation(c.get()));
			return n;
		}
		const bool binds = c.is(tau::bf_fall) || c.is(tau::bf_fex);
		if (binds) {
			const auto x = name_of(c.first());
			scope.push_back({ .name = x, .term_binder = c.get() });
			if (applies(c.second())) {
				auto end = extremum(c.second(), c, x, c.is(tau::bf_fex));
				if (end.crossed) {
					scope.pop_back();
					return rec_term(end.value);
				}
			}
		}
		tref out = map_children<node>(c.get(), [&, bound = local != nullptr](tref y) {
			return rec(y, bound); });
		if (binds) scope.pop_back();
		return linker<node>::rebuilt(n, { out });
	}

	/// Which images must stay at the binder? A call can introduce time
	/// only for the arguments of that call. Pass the presence of a fixed
	/// image up through its enclosing calls, never across to a sibling.
	struct images { bool used = false, across = false; };
	images uses(tref body, const entry& e) {
		using origin = typename operator_definitions<node>::origin;
		images out;
		auto visible = [&](const std::string& f) { return f == e.name || lookup(f); };
		defs.walk(body, nullptr, visible, [&](tref x, origin from, const auto& inner, bool below) {
			if (from == origin::time) out.across = true;
			if (from == origin::definition && below && !out.across && !e.on_functions())
				out.across = defs.of(x).temporal;
			if (from != origin::application || tau::get(x)[0].get_string() != e.name)
				return false;
			out.used = true;
			return !out.across && !e.on_functions() && rigid_map<node>::fixed_argument(
				plain_call_args<node>(x), inner, [&](const std::string& s) {
					const auto* v = lookup(s);
					return v && v->op.empty();
				}, true);
		});
		return out;
	}

	/// A quantifier spanning time. Bind all images at the original binder.
	/// Only the evaluation of a table, never the choice of one, moves inside.
	tref across_time(tref n, const entry& e) {
		using pass = constant_operator_pass<node>;
		const auto& q = tau::get(n);
		const bool some = q.is(tau::wff_ex);
		tref body = q.second();
		typename pass::constant k{ .op = e.op, .type = annotation(q.first()),
			.domain = e.domain.type, .range = e.range.type, .input = e.domain,
			.rows = e.range };
		auto refuse = [&]() {
			fail("the quantifier over the operator " + e.name + " holds a temporal "
				"operator. For one map across steps write both algebras and "
				"use fixed arguments or a bitvector domain, a finite table domain "
				"such as sbf[2], finite equality guards, or a hemi in one direction. "
				"With fixed images, the moving bounds "
				"must favor the greatest extension for ex, or have the opposite "
				"direction for all. For an unrestricted moving equality use "
				"ex h:hemi<bv[2],sbf> always (o1[t]:sbf = h(i1[t]:bv[2])). "
				"For a choice at each step write always (ex " + e.name + " ...)");
			return n;
		};
		k.atoms = pass::atom_count(k.input);
		if (!is_operator_name(e.op) || !k.domain || !k.range || e.range.functions
			|| (e.domain.functions && !k.atoms)) return refuse();
		rigid_map<node> map(k, e.name, [&](tref a, const std::string&) {
			const std::string name = e.name + "@t" + std::to_string(++named);
			k.at.emplace_back(a, bf(variable(name, k.range)));
		}, [&](const std::string& s) {
			const entry* v = lookup(s);
			return v && v->op.empty();
		});
		body = map.reduce(body, some);
		if (map.error) {
			fail(*map.error);
			return n;
		}
		if (!body) {
			if (!this->error && !in_definition && !e.on_functions()
				&& q.find_top(trace_bounds<node>::temporal)
				&& q.find_top(is<node, tau::io_var>)) moving = n;
			return refuse();
		}
		return in_place_of(n, map.bind(body, q.get_type()));
	}

	/// Reads @p w, made from the quantifier @p n. The caller can replace a
	/// binder of @p n, not one of @p w: the same one where @p n has it, for
	/// another can have its name, else the one of its name over time.
	tref in_place_of(tref n, tref w) {
		const tref earlier = std::exchange(moving, nullptr);
		tref out = rec(w);
		const tref found = std::exchange(moving, earlier);
		if (!found) return out;
		moving = tau::get(n).find_top([&](tref q) {
			return tau::subtree_equals(q, found); });
		if (!moving) moving = tau::get(n).find_top([&](tref q) {
			return is_quantifier<node>(q) && tau::subtree_equals(
					tau::get(q).first(), tau::get(found).first())
				&& tau::get(q).find_top(trace_bounds<node>::temporal); });
		return out;
	}

	/// The quantifier @p n, over an operator or not.
	tref quantifier(tref n) {
		if (mode != reading::types) if (tref m = axioms<node>(n).run(); m) {
			// In m the sentences about all elements are gone, and with them
			// what they say of types. So n stands beside m as it was written,
			// where it says nothing, until the types are known
			// (without_typing). That reading chooses no map for all steps.
			const size_t from = values.size();
			const auto outer = std::exchange(mode, reading::types);
			tref w = quantifier(n);
			if (!tau::get(w).is(tau::wff)) w = tau::get(tau::wff, w);
			w = make(tau::wff_or, with_all_values(w, from), tau::_T());
			mode = reading::cases;
			tref cases = in_place_of(n, m);
			mode = outer;
			return make(tau::wff_and, w, cases);
		}
		const auto& t = tau::get(n);
		tref type = annotation(t.first());
		entry e{ .name = name_of(t.first()), .op = base::operator_name(type) };
		images calls;
		if (!e.op.empty()) {
			check_declaration(e, type);
			if (this->error) return n;
			calls = uses(t.second(), e);
			if (calls.used && calls.across && mode != reading::types) {
				const auto& w = tau::get(t.second());
				const bool some = t.is(tau::wff_ex);
				if (w.child_is(some ? tau::wff_sometimes : tau::wff_always)
					|| (w.child_is(some ? tau::wff_always : tau::wff_sometimes)
						&& trace_bounds<node>::one_test(w[0].first(), some))) {
					tref inner = make(t.get_type(), t.first(), w[0].first());
					return in_place_of(n, tau::get(tau::wff, tau::get(w[0].value, inner)));
				}
				// For crisp tables bound_by already binds just the columns,
				// substitution or kernel at this quantifier.
				if (!e.domain.bits || !is_operator_name(base::operator_name(type)))
					return across_time(n, e);
			}
		}
		scope.push_back(std::move(e));
		const size_t from = values.size();
		tref body = rec(t.second());
		const entry o = std::move(scope.back());
		scope.pop_back();
		body = with_values(body, from, [&](const value& x) { return mentions(x.says, o.name); });
		if (o.op.empty()) return linker<node>::rebuilt(n, { t.first(), body });
		// there is an operator between any two algebras: one that is not
		// applied says nothing
		if (!calls.used) {
			const bool known = is_operator_name(o.op)
				? o.domain.base && o.range.base
				: scalar(o.domain, o.range) != nullptr;
			if (!known && mode != reading::cases) fail(missing_algebra(o.name,
				!o.domain.base, tau::get(type).get_string()));
			return body;
		}
		auto [bound, says] = bound_by(o);
		if (says) body = t.is(tau::wff_ex) ? make(tau::wff_and, says, body)
			: make(tau::wff_imply, says, body);
		for (size_t i = bound.size(); i-- > 1; )
			body = make(t.get_type(), bound[i], body);
		return bound.empty() ? body : linker<node>::rebuilt(n, { bound[0], body });
	}

	static bool is_connective(tref n) {
		const auto& t = tau::get(n);
		return t.is(tau::wff) || tau_lang::is_connective(t.value.nt);
	}
	tref rec(tref n, bool local = false) {
		const auto& t = tau::get(n);
		if (t.is(tau::cli)) return defs.line(n, [this](tref c) { return rec(c); });
		if (!t.has_child()) return n;
		if (t.is(tau::bf)) return rec_term(n);
		if (t.is(tau::wff_ex) || t.is(tau::wff_all)) return quantifier(n);
		if (t.is(tau::rec_relation)) {
			in_definition = true;
			// a body that is one call is a term or a formula: which, the types say
			in_function = tau::get(t.second()).is(tau::bf)
				|| tau::get(t.second()).is(tau::ref);
			// A term round carries @step just like an ordinary definition.
			// Its caller supplies the argument before define_steps binds it.
		}
		if (t.is(tau::type)) refuse_type(n);
		bool entered = false;
		if (const auto* name = ref_symbol<node>(n); name && !local
			&& !name->starts_with('@') && over_time.empty() && applies(n)) {
			const auto& use = defs.of(n);
			over_time_defined = use.temporal || !use.missing || !in_definition;
			if (use.temporal || !over_time_defined) {
				entered = true;
				over_time = *name;
			}
		}
		const size_t from = values.size();
		tref out = map_children<node>(n, [&](tref c) {
			tref x = rec(c);
			// the value at each step, or for the whole statement
			return tau::get(x).is(tau::wff) && !is_connective(n)
				? with_all_values(x, from) : x;
		});
		if (entered) over_time.clear();
		if (t.is(tau::rec_relation)) in_definition = in_function = false;
		if (!t.is(tau::wff)) return out;
		// the body in place of a quantifier that said nothing
		if (tau::get(out).child_is(tau::wff)) out = tau::get(out).first();
		return with_values(out, from, [](const value& v) { return v.here; });
	}

	tref run(tref n) {
		defs.read(n);
		tref out = rec(n);
		if (tau::get(out).is(tau::wff)) out = with_all_values(out, 0);
		if (!values.empty()) fail("an operator is applied in a term outside all formulas");
		return out;
	}
};

/// A decision can use either implication on the whole specification.
/// A normal form, stored formula or call of a definition cannot.
///
/// Joining the maps of nested operators gives a copy of the body for each
/// combination. All but the last of them are therefore given one map after the
/// other. What one map decides, all of them joined decide alike. The formula
/// that joins all is asked last: it alone lets a program use other maps of
/// those operators on other traces.
template <NodeType node>
struct trace_decision : trace_bounds<node> {
	using tau = tree<node>;
	using base = trace_bounds<node>;
	using typename base::maps;
	const tau& command;
	/// Every formula asked, without a formula where the linker refused it.
	/// Equal formulas are one question, whichever bound they come from.
	struct question { htref formula; result<bool> answer; };
	std::deque<question> asked;

	explicit trace_decision(tref cmd) : command(tau::get(cmd)) {}

	/// A formula with no operator across time, or the formulas that
	/// take the place of one in which the maps of an operator are to choose.
	struct reading { tref linked = nullptr; std::vector<htref> ways; };

	// Each retry removes a binder spanning time. A new local binder
	// has no temporal operand and goes to ordinary operator elimination.
	result<reading> link(tref input, bool strong, maps how) const {
		result<reading> r;
		for (;;) {
			poll_limits();
			operator_linker<node> l;
			tref out = l.run(input);
			if (!l.error) return r.with_value(reading{ out, {} });
			trefs ways;
			if (l.moving) ways = base::split(input, l.moving, strong, how);
			if (ways.empty()) return r.with_error(code::type_error, *l.error);
			if (ways.size() == 1) {
				input = ways[0];
				continue;
			}
			reading open;
			for (tref w : ways) open.ways.push_back(tau::geth(w));
			return r.with_value(std::move(open));
		}
	}

	// Ask in a private type scope. The parse has linked the operators
	// only. The API takes a formula with the functions linked as well.
	result<bool> decided(tref linked) const {
		result<bool> r;
		const definitions_scope<node> session;
		const inner_question_scope quiet;
		const text_of_its_own_scope text;
		auto& defs = definitions<node>::instance();
		const auto* heads = defs.get_definition_heads();
		TAU_TRY(linked, functions_linked<node>(linked, false, heads));
		// Leave starting the trace (including any missing lookback) and
		// the default types to the same decision that checks a tree supplied
		// to the API: `z = 0` stands before what types the value z.
		tref typed = infer_ba_types<node>(plain_products<node>(linked),
			defs.get_global_scope(), heads,
			{ .use_defaults = false, .diagnostics = &r.report(),
				.comparisons_wait = true }).first;
		if (!typed) {
			if (!r.has_error()) r.error(code::type_error, "type inference produced no tree");
			return r;
		}
		if (std::string why = function_error<node>(typed); !why.empty())
			return r.with_error(code::type_error, why);
		const htref pin = tau::geth(typed);
		use_hooks_guard<node> hooks_on(true);
		TAU_TRY(bool answer, command.is(tau::valid_cmd) ? api<node>::valid(typed)
			: command.is(tau::sat_cmd) || command.is(tau::unsat_cmd)
				? api<node>::sat(typed) : api<node>::realizable(typed));
		return r.with_value(answer);
	}

	question& ask(tref linked) {
		for (question& q : asked)
			if (q.formula && tau::subtree_equals(q.formula->get(), linked)) return q;
		const htref pin = tau::geth(linked);
		return asked.emplace_back(question{ pin, decided(linked) });
	}
	/// @p how leaves no choice open.
	question& ask(tref input, bool strong, maps how) {
		auto l = link(input, strong, how);
		return l.has_value() ? ask(l.value().linked) : refused(std::move(l));
	}
	question& refused(result<reading>&& l) {
		return asked.emplace_back(question{ {}, result<bool>(std::move(l).report()) });
	}
	static bool gives(const question& q, bool yes) {
		return q.answer.has_value() && q.answer.value() == yes;
	}

	/// The question that decides the command with one map for each operator
	/// that link chooses: T for the @p strong bound, F for the weak one. Else
	/// nullptr.
	/// A map is left when the opposite bound already excludes that answer.
	question* search(tref input, bool strong) {
		auto l = link(input, strong, maps::each);
		if (!l.has_value()) {
			refused(std::move(l));
			return nullptr;
		}
		if (l.value().ways.empty()) {
			question& q = ask(l.value().linked);
			return gives(q, strong) ? &q : nullptr;
		}
		for (const htref& way : l.value().ways)
			if (!gives(ask(way->get(), !strong, maps::local), !strong))
				if (question* q = search(way->get(), strong)) return q;
		return nullptr;
	}

	/// The report of every question, once. Only what @p a and @p b say is
	/// printed: the others are steps of the search.
	void reports(result<tref>& r, const question* a, const question* b = nullptr) {
		for (question& q : asked) {
			if (&q == a || &q == b) {
				r.merge(std::move(q.answer));
				continue;
			}
			report other;
			append_rejected_candidate(other, "another choice of maps is asked",
				(q.formula ? tau::get(q.formula) : command).to_str(),
				std::move(q.answer).report());
			hide_rejected_candidates(other, [](const std::string&) {});
			r.append(std::move(other));
		}
	}

	result<tref> decide(tref root, tref binder) {
		result<tref> r;
		// A self-check can run a program and collect unheld trees.
		const htref original = tau::geth(root);
		const tref text = command.second();
		// Complementation of a negative command belongs to the command.
		// Only the answer, never a one-sided formula, may escape.
		auto answer = [&](bool yes, const question& q) {
			reports(r, &q);
			return r.with_value(rewriter::replace<node>(root, text,
				yes ? tau::_T() : tau::_F()));
		};
		for (bool strong : { true, false })
			if (const question* q = search(text, strong)) return answer(strong, *q);
		const question& lower = ask(text, true, maps::joint);
		if (gives(lower, true)) return answer(true, lower);
		const question& upper = ask(text, false, maps::joint);
		if (gives(upper, false)) return answer(false, upper);
		for (tref game : base::split(text, binder, true, maps::chain))
			if (const question& q = ask(game, true, maps::local); gives(q, true))
				return answer(true, q);
		reports(r, &lower, &upper);
		if (r.has_error()) return r;
		tref v = tau::get(binder).first();
		const auto name = base::name_of(v);
		return r.with_error(code::unsupported_operation,
			"the bounds differ for one operator " + name + " per trace. "
			"Testing fixed maps and allowing local choices at each step "
			"give different answers. "
			"For one operator chosen before the first input on all traces, "
			"write the constant <:" + name + ">:" + base::type_text(base::annotation(v)));
	}
};

/// The names of the variables bound in @p n in the order of the text, and no more
/// than @p most and one of them.
template <NodeType node>
std::vector<std::string> bound_names(tref n, size_t most) {
	using tau = tree<node>;
	std::vector<std::string> out;
	subtree_unordered_set<node> plain; // without a binder
	std::function<void(tref)> read = [&](tref x) {
		x = tau::trim_right_sibling(x);
		if (out.size() > most || plain.contains(x)) return;
		const size_t from = out.size();
		if (is_logical_or_functional_quant<node>(x))
			out.push_back(get_var_name<node>(tau::get(x).first()));
		for (tref c : tau::get(x).children()) read(c);
		if (out.size() == from) plain.insert(x);
	};
	read(n);
	return out;
}

} // namespace detail

template <NodeType node>
void keep_written_names(tref written, tref numbered) {
	using tau = tree<node>;
	// a specification put together from trees reads a text without a formula,
	// between the text that has the names and the decision
	if (numbered && tau::get(numbered).is(tau::spec)
		&& !tau::get(numbered).find_top(is<node, tau::wff>)) return;
	written_binders.clear();
	if (!written || !numbered || !has_operator<node>(numbered)) return;
	const size_t all = std::numeric_limits<size_t>::max() - 1;
	const auto names = detail::bound_names<node>(written, all),
		numbers = detail::bound_names<node>(numbered, all);
	if (names.size() != numbers.size()) return;
	for (size_t i = 0; i < names.size(); ++i)
		written_binders.push_back({ numbers[i], names[i] });
}

template <NodeType node>
std::map<std::string, std::string> names_as_written(tref n) {
	std::map<std::string, std::string> out;
	const auto& all = written_binders;
	const auto part = detail::bound_names<node>(n, all.size());
	if (part.empty() || part.size() > all.size()) return out;
	std::set<std::string> several;
	for (size_t i = 0; i + part.size() <= all.size(); ++i) {
		size_t k = 0;
		while (k < part.size() && all[i + k].first == part[k]) ++k;
		if (k < part.size()) continue;
		for (k = 0; k < part.size(); ++k) {
			const std::string& name = all[i + k].second;
			if (auto [it, fresh] = out.emplace(part[k], name);
				!fresh && it->second != name) several.insert(part[k]);
		}
	}
	for (const std::string& s : several) out.erase(s);
	return out;
}

template <NodeType node>
bool uses_operators(tref n) {
	using tau = tree<node>;
	bool calls = false, constant = false;
	return n && tau::get(n).find_top([&](tref x) {
		const auto& t = tau::get(x);
		if (t.is(tau::op_call) || (t.is(tau::type)
			&& !detail::operator_syntax<node>::operator_name(x).empty())) return true;
		// A called definition can supply the type of a whole constant.
		if (t.is(tau::variable) && t.child_is(tau::uconst_name)) {
			tref type = detail::function_syntax<node>::annotation(x);
			if (type && detail::function_syntax<node>::is_function_type(type)) return true;
			if (!type && detail::constant_operator_pass<node>::command) return true;
			// A reached rule can also disagree with an explicit element.
			constant = true;
		}
		calls |= t.is(tau::ref);
		return constant && calls;
	}) != nullptr;
}

template <NodeType node>
tref without_typing(tref n) {
	using tau = tree<node>;
	// a formula that applies something, `|| T`, and so one that says nothing
	// wherever it was written
	auto is_typing = [](tref x) {
		const auto& t = tau::get(x);
		return t.is(tau::wff) && t.child_is(tau::wff_or)
			&& tau::get(t[0].second()).equals_T()
			&& tau::get(t[0].first()).find_top([](tref y) {
				return is_operator_call<node>(y)
					|| is_application<node>(y); }); };
	if (!n || !tau::get(n).find_top(is_typing)) return n;
	use_hooks_guard<node> hooks_off(false);
	auto without = [&](tref x) -> tref {
		const auto& t = tau::get(x);
		return t.is(tau::wff) && t.child_is(tau::wff_and)
			&& is_typing(t[0].first()) ? tau::trim_right_sibling(
				t[0].second()) : x; };
	return post_order<node>(n).apply_unique(without);
}

template <NodeType node>
result<tref> constant_operators(tref n,
	typename tree<node>::facts_place facts)
{
	result<tref> r;
	detail::constant_operator_pass<node> p;
	p.defs.read(n);
	p.place = facts;
	tref out = p.run(n);
	if (p.error) return r.with_error(code::type_error, *p.error);
	return r.with_value(out);
}

template <NodeType node>
result<tref> link_operators(tref n) {
	using tau = tree<node>;
	using bounds = detail::trace_bounds<node>;
	result<tref> r;
	detail::operator_linker<node> l;
	tref out = l.run(n);
	if (!l.error) return r.with_value(out);
	if (l.moving) {
		const auto& t = tau::get(n);
		if (t.is(tau::cli) && t.children_size() == 1 && t.child_is(tau::cli_command)) {
			const auto& cmd = t[0][0];
			if (cmd.is(tau::sat_cmd) || cmd.is(tau::unsat_cmd) || cmd.is(tau::valid_cmd)
				|| cmd.is(tau::realizable_cmd) || cmd.is(tau::unrealizable_cmd))
				if (!bounds::split(cmd.second(), l.moving, true, bounds::maps::local).empty())
					return detail::trace_decision<node>(cmd.get()).decide(n, l.moving);
		}
	}
	return r.with_error(code::type_error, *l.error);
}

} // namespace idni::tau_lang::second_order

#endif // __IDNI__TAU__SECOND_ORDER__SO_LINK_OPERATORS_TMPL_H__
