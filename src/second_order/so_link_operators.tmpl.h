// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file so_link_operators.tmpl.h
 * @brief Template implementations for so_link_operators.h.
 */

#ifndef __IDNI__TAU__SECOND_ORDER__SO_LINK_OPERATORS_TMPL_H__
#define __IDNI__TAU__SECOND_ORDER__SO_LINK_OPERATORS_TMPL_H__
#include "so_link_operators.h"

#include <algorithm>
#include <functional>
#include <limits>

#include "so_link_terms.h"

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

template <NodeType node>
const std::string* ref_symbol(tref n) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	return t.is(tau::ref) && t.child_is(tau::sym) ? &t[0].get_string() : nullptr;
}

} // namespace detail

template <NodeType node>
bool is_operator_call(tref n) {
	const auto* s = detail::ref_symbol<node>(n);
	return s && (is_operator_name(*s) || *s == apply_in || *s == apply_out
		|| *s == apply_step);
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
bool holds_operator_value(tref n) {
	using tau = tree<node>;
	return n && tau::get(n).find_top([](tref x) {
		const auto& t = tau::get(x);
		return t.is(tau::uconst_name)
			&& t.get_string().find('(') != std::string::npos;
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
		if (!operator_name(type).empty()) fail("the operator " + name + " maps "
			"operators, which is not supported yet");
		for (tref a : { type, inner }) if (a)
			if (const auto& of = tau::get(a).get_string();
				of == "int" || of == "float")
					fail("an operator is a map between Boolean algebras, and "
						"the values of " + of + " in the type of the operator "
						+ name + " are numbers: take bv[n] for their bits");
		if (!s.functions) { s.n = 0; return s; }
		if (!s.n) fail("the type of the operator " + name + " says a function "
			"without its number of arguments: write it, as in bf<sbf>[1->1]");
		s.base = s.bits ? named_type("sbf") : inner;
		if (inner && linker<node>::is_function_type(inner))
			fail("the operator " + name + " is one on functions whose "
				"values are functions, which is not supported yet");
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

	/// Is there a part of the term @p n that has no value for some of its
	/// operands under `overflow off`? The mode is not known here.
	static bool can_lack_value(tref n, bool streams = false) {
		return tau::get(n).find_top([streams](tref x) {
			const auto& t = tau::get(x);
			return t.is(tau::bf_div) || t.is(tau::bf_mod) || t.is(tau::bf_cast)
				|| (streams && t.is(tau::io_var)); }) != nullptr;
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
		bool temporal = false, external = false, missing = false;
	};
	struct inputs {
		bool temporal = false, external = false, moving = false;
		trefs calls;
	};
	static inputs inspect(tref root, tref head, const auto& outside) {
		inputs out;
		std::multiset<std::string> bound;
		if (head) for (tref v : tau::get(head).select_all(is<node, tau::variable>))
			bound.insert(name_of(v));
		auto local = [&](const std::string& name) {
			return bound.contains(name) || outside(name); };
		auto walk = [&](auto& self, tref x, bool term) -> void {
			const auto& t = tau::get(x);
			if (is_logical_or_functional_quant<node>(x)) {
				auto i = bound.insert(name_of(t.first()));
				self(self, t.second(), false);
				bound.erase(i);
				return;
			}
			if (t.is(tau::variable)) {
				if (t.child_is(tau::uconst_name)) return;
				const bool stream = t.child_is(tau::io_var);
				if (!stream && local(name_of(x))) return;
				out.external = true;
				if (!stream || t[0].children_size() < 2 || !is_io_initial<node>(x)) out.moving = true;
				return;
			}
			if (t.is(tau::offsets)) return;
			if (const auto* f = ref_symbol<node>(x); f && !f->starts_with('@')
				&& !(term && plain_call_args<node>(x) && local(*f)))
				out.calls.push_back(x);
			if (is_temporal_quantifier<node>(x) || t.is(tau::wff_once)
				|| t.is(tau::wff_historically)) out.temporal = true;
			for (tref c : t.children()) self(self, c, t.is(tau::bf_ref));
		};
		// A definition whose whole body is f(x) has no term wrapper yet.
		walk(walk, root, head != nullptr);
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

	/// Read only rules applicable at these indices. As in rules_taken,
	/// a concrete case accepting every argument settles a call at numbers.
	/// Visit a body once, even when it calls its own recurrence.
	effects of(tref ref) {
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
			const bool exact = call.at_numbers() && std::ranges::any_of(cases,
				[&](const rule& r) { return r.sig.any_arguments && r.sig.at == call.at; });
			bool found = false;
			for (auto& r : cases) {
				if (!r.sig.can_take(call) || (exact && r.sig.at != call.at)) continue;
				found = true;
				if (!seen.insert(&r).second) continue;
				if (!r.reads) r.reads = inspect(r.body, r.head,
					[](const std::string&) { return false; });
				out.temporal |= r.reads->temporal;
				out.external |= r.reads->external;
				for (tref c : r.reads->calls) todo.push_back(this->call_signature(c));
			}
			if (!found) out.missing = true;
		}
		known.emplace(std::move(root), out);
		return out;
	}
};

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
		size_t atoms = 0;                        // N of a domain bv[N]
		std::vector<std::pair<tref, tref>> at{}; // argument -> value
		std::set<std::string> names{};           // of the values
	};
	std::map<std::string, constant> constants;
	/// Of a text that is no command.
	typename tau::facts_place place = tau::facts_place::refused;

	static std::string shown(const std::string& name) { return "<" + name + ">"; }
	/// The names bound around the term being read.
	std::multiset<std::string> bound;
	operator_definitions<node> defs;

	/// The kinds and the algebras that the constants applied in @p n are written
	/// with.
	bool read_kinds(tref n) {
		constants.clear();
		const trefs calls = tau::get(n).select_all(is<node, tau::op_call>);
		if (calls.empty()) return false;
		for (tref x : calls) {
			if (!tau::get(x).child_is(tau::uconst_name)) continue;
			tref type = annotation(x);
			const auto op = base::operator_name(type);
			if (op.empty()) continue;
			const auto& name = tau::get(x)[0].get_string();
			if (!is_operator_name(op)) fail("the constant " + shown(name) + " is of type "
				+ base::type_text(type) + ", a tuple or a kernel of "
				"functions: it is supported when ex or all binds it");
			constant& k = constants[name];
			if (!k.op.empty() && k.op != op)
				fail("the constant " + shown(name) + " has two kinds of operator");
			k.op = op;
			auto [domain, range] = base::algebras_of(type);
			for (tref a : { domain, range }) if (a && this->shape_of(shown(name), a).functions)
				fail("the operator " + shown(name) + " is a constant on "
					"functions, which is not supported yet: bind it by ex or "
					"all");
			if (k.type && !domain) continue;
			if (k.domain && base::type_text(k.type) != base::type_text(type))
				fail("the operator " + shown(name) + " has two types, "
					+ base::type_text(k.type) + " and " + base::type_text(type));
			k.type = type;
			k.domain = domain;
			k.range = range;
			if (domain && tau::get(domain).get_string() == "bv")
				k.atoms = base::type_parts(domain).first.value_or(k.atoms);
		}
		if (constants.empty()) return true; // products and complemented calls
		for (tref x : calls) if (tref type = annotation(x);
			tau::get(x).child_is(tau::uconst_name) && type
			&& base::operator_name(type).empty()
			&& constants.contains(tau::get(x)[0].get_string()))
				fail("the operator " + shown(tau::get(x)[0].get_string())
					+ " has the type " + base::type_text(type)
					+ " as well, which is not that of an operator");
		return true;
	}

	/// @p n without the constants that are applied: a constant followed by a
	/// parenthesis is an operator applied, or a factor beside another.
	tref replaced(tref n) {
		const auto& t = tau::get(n);
		if (!t.has_child()) return n;
		if (t.is(tau::variable) && t.child_is(tau::uconst_name)
			&& constants.contains(t[0].get_string()))
				fail("the operator " + shown(t[0].get_string()) + " stands where "
					"an element does. An operator is applied, as in "
					+ shown(t[0].get_string()) + "(x), with & between the "
					"application and another factor");
		if (!t.is(tau::bf) || !(t.child_is(tau::op_call)
			|| t.child_is(tau::op_comp)))
		{
			const bool binder = is_logical_or_functional_quant<node>(n);
			const auto name = binder ? bound.insert(name_of(t.first()))
				: bound.end();
			tref out = map_children<node>(n, [this](tref c) { return replaced(c); });
			if (binder) bound.erase(name);
			return out;
		}
		size_t complements = 0;
		tref call = t.first();
		for (; tau::get(call).is(tau::op_comp); ++complements)
			call = tau::get(call).first();
		const auto& c = tau::get(call);
		trefs ch;
		for (tref y : c.children()) ch.push_back(replaced(y));
		tref y = ch.back(), factor = nullptr;
		if (!c.child_is(tau::uconst_name)) y = bf(linker<node>::rebuilt(call, ch));
		else if (auto k = constants.find(c[0].get_string()); k != constants.end())
			y = value(n, k->first, k->second, y);
		else {
			// In a product the primes belong to the parenthesized factor.
			ch.pop_back();
			factor = bf(tau::get(tau::variable, ch));
		}
		for (; complements; --complements) y = bf(tau::get(tau::bf_neg, y));
		return factor ? term(tau::bf_and, factor, y) : y;
	}

	/// The constant that is the value of @p k at @p arg, named after it.
	tref named_value(const std::string& name, constant& k, tref arg,
		std::string of)
	{
		std::erase_if(of, [](char c) {
			return c == '<' || c == '>' || c == ' '; });
		// a dot is that of a member
		if (of.size() > 40 || of.find('.') != std::string::npos)
			of = std::to_string(k.at.size() + 1);
		while (!k.names.insert(of).second) of += "_";
		tref v = tau::get(tau::uconst_name, name + "(" + of + ")");
		k.at.emplace_back(arg, bf(variable(v, k.range)));
		return k.at.back().second;
	}
	/// The term @p t, the operator @p k applied to @p arg.
	tref value(tref t, const std::string& name, constant& k, tref arg) {
		if (k.atoms) {
			if (k.at.empty()) for (size_t i = 0; i < k.atoms; ++i) {
				std::string bits = "#b" + std::string(k.atoms, '0');
				bits[bits.size() - 1 - i] = '1';
				tref p = bf(tau::get(tau::ba_constant,
					tau::get(tau::source, bits), tau::get(tau::typed, k.domain)));
				named_value(name, k, p, bits);
			}
			auto applied = [&](const trefs& pairs) {
				return bf(tau::get(tau::op_call,
					tau::get(tau::step_op, pairs), arg)); };
			// An xhemi takes the ring sum of the values at the atoms in the argument.
			const bool ring = k.op == apply_xhemi;
			trefs pairs;
			tref sum = nullptr;
			for (auto [x, y] : k.at) {
				tref p = tau::get(tau::op_pair, x, y);
				if (!ring) pairs.push_back(p);
				else sum = sum ? term(tau::bf_xor, sum, applied({ p })) : applied({ p });
			}
			return sum ? sum : applied(pairs);
		}
		auto finite = [&] { return "unless the algebra of the arguments is "
			"finite and written, as in " + shown(name) + ":hemi<bv[4],sbf>(x)"; };
		if (base::can_lack_value(arg)) {
			fail("the operator " + shown(name) + " is applied in " + text(t)
				+ " to an argument with a division, a remainder or a cast, "
				"which can have no value. That is not supported yet, " + finite());
			return t;
		}
		if (tref v = tau::get(arg).find_top([this](tref x) {
			const auto& y = tau::get(x);
			const auto* f = base::local_call(x);
			return (y.is(tau::variable) && !y.child_is(tau::uconst_name))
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
		if (tau::get(arg).find_top([&](tref x) {
			const auto* f = ref_symbol<node>(x);
			return f && !f->starts_with('@') && defs.of(x).external; })) {
			fail("the operator " + shown(name) + " is applied in " + text(t)
				+ " to a call whose definition reads a stream, or a variable "
				"that is not one of its parameters. The operator is one for the "
				"whole specification, and its argument has to be given with it, "
				+ finite());
			return t;
		}
		for (const auto& [a, y] : k.at) if (tau::subtree_equals(a, arg)) return y;
		return named_value(name, k, arg, TAU_TO_STR(arg));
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
	static tref fact(const constant& k, const std::string& some) {
		// any values at the atoms are those of a hemi or an xhemi
		if (k.atoms) return k.op != apply_hom ? nullptr : base::partition(nullptr,
			k.at.size(), [&](size_t i) { return k.at[i].second; }, true);
		tref all = nullptr;
		for (const auto& [t, y] : k.at)
			all = both(all, make(tau::bf_eq, base::call(some, { t }), y));
		return all ? make(tau::wff_ex, variable(some, k.type), all) : nullptr;
	}
	/// Does a definition of the specification @p n apply one of the constants?
	bool in_definition(tref n) const {
		return std::ranges::any_of(tau::get(n).get_children(), [&](tref d) {
			return tau::get(d).is(tau::definitions)
				&& tau::get(d).find_top([&](tref c) {
					return tau::get(c).is(tau::uconst_name)
						&& constants.contains(tau::get(c).get_string());
				}); });
	}
	static bool takes_facts(tref n) {
		const auto& t = tau::get(n);
		return t.is(tau::sat_cmd) || t.is(tau::unsat_cmd) || t.is(tau::valid_cmd)
			|| t.is(tau::realizable_cmd) || t.is(tau::unrealizable_cmd)
			|| t.is(tau::unrealizable_core_cmd) || t.is(tau::explain_cmd)
			|| t.is(tau::ltl_cmd) || t.is(tau::run_cmd) || t.is(tau::solve_cmd);
	}
	/// @p n with the facts about its constants: a premise of what is asked to be
	/// valid, a conjunct of any other formula.
	tref with_facts(tref n, bool premise) {
		tref facts = nullptr;
		std::string some;
		for (const auto& [name, k] : constants) {
			if (!k.atoms && some.empty()) some = free_name(n);
			if (tref f = fact(k, some); f) facts = both(facts, f);
		}
		if (!facts) return n;
		bool placed = false;
		// the formula first: it tells the types of the constants
		std::function<tref(tref)> put = [&](tref x) -> tref {
			const auto& t = tau::get(x);
			if (t.is(tau::wff)) {
				placed = true;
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
		if (!placed) fail("an operator that is a constant stands in a term: it is "
			"supported in formulas");
		return out;
	}
	tref run(tref n) {
		const auto& t = tau::get(n);
		if (t.is(tau::cli)) return defs.line(n, [this](tref c) { return run(c); });
		if (t.is(tau::cli_command))
			return map_children<node>(n, [this](tref c) { return run(c); });
		if (!read_kinds(n)) return n;
		if (constants.empty()) return replaced(n);
		if (takes_facts(n))
			return with_facts(replaced(n), t.is(tau::valid_cmd));
		if (place != tau::facts_place::refused && !in_definition(n)
			&& (t.is(tau::wff) || t.is(tau::fm_or_term) || t.is(tau::spec)))
				return with_facts(replaced(n),
					place == tau::facts_place::premise);
		fail("the operator " + shown(constants.begin()->first)
			+ " is a constant. What is known of "
			"it concerns the whole specification, so it is supported in the "
			"formula of a specification that is run and of the commands sat, "
			"unsat, valid, realizable, unrealizable, explain, run and solve, not "
			"in a definition or a constant of its own");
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
			tref c = in_case(body, holds);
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
			out = !out ? c : make(some ? tau::wff_or : tau::wff_and, out, c);
			size_t i = 0;
			while (i < holds.size() && !holds[i]) holds[i++] = true;
			if (i == holds.size()) break;
			holds[i] = false;
		}
		return out;
	}
};

/// The operators that are bound or written.
template <NodeType node>
struct operator_linker : operator_syntax<node> {
	using base = operator_syntax<node>;
	using tau = tree<node>;
	using base::fail, base::text, base::bf, base::term, base::make,
		base::variable, base::annotation, base::bit_term, base::name_of;

	using shape = typename base::shape;
	using fn = operator_term<node>;

	/// What a name stands for in the scope being read.
	struct entry {
		std::string name;
		std::string_view op{};  // the atom or function term, empty for an element
		shape domain{}, range{};
		bool used = false;      // the operator is applied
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
	/// A block that `axioms` rewrites is read as it is written, for its types, and
	/// then in its cases, one of which can have lost the last use of an operator.
	enum class reading { source, types, cases };
	reading mode = reading::source;
	size_t named = 0;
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
			: ", which has no definition yet and may get one with a temporal "
				"operator"); }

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
		C = this->shape_of(e.name, range);
		for (tref a : { D.base, C.base })
			if (a && pack_type_is_non_aba_omcat<node>(this->type_id(a)))
				fail("the operator " + e.name + " needs two Boolean algebras, "
					"and " + base::type_text(a) + " is none");
		if (!is_operator_name(e.op)) {
			const auto& kind = tau::get(type).get_string();
			if (!D.functions) return fail("the operator " + e.name + " of type "
				+ kind + " is one on functions, and its type says which: write it as in "
				+ e.name + ":" + kind + "<bf<sbf>[1->1],bf<sbf>[1->1]>");
			this->check_scalars(e.name, kind, D, C);
			set_base(C, scalar(D, C));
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
				tref x = arg;
				if (D.functions) {
					trefs at{ arg };
					for (size_t i = 0; i < D.n; ++i)
						at.push_back(bit_term(a.bits[i], D.base));
					x = fn::build(term_point, D.n, 0, at, D.bits);
				}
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
		if (!over_time.empty()) {
			fail("the operator " + e.name + " is applied in an argument of "
				+ over_time_reason() + ". A call stands for its definition, so "
				"this is one operator for all time steps, which is not "
				"supported. An operator chosen at each step is written under "
				"the temporal one, as in always (ex " + e.name + " ...)");
			return t;
		}
		e.used = true;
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
			const shape D = this->shape_of(name, domain), C = this->shape_of(name, range);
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
						+ ". That is not supported: write what " + over_time
						+ " says in place of the call"));
				break;
			}
			tref m = term(tau::bf_and, p, arg);
			// the value at a stream is one of its step, and an atom is false
			// where y has no value, even when the block misses the argument
			const bool partial = base::can_lack_value(y);
			const bool here = partial || base::can_lack_value(m, true)
				|| tau::get(y).find_top(is<node, tau::io_var>);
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
		std::vector<value> here;
		std::set<size_t> names;
		size_t keep = from;
		auto uses = [&](tref x) { return tau::get(x).is(tau::var_name)
			&& names.contains(tau::get(x).get_string_id()); };
		for (size_t i = from; i < values.size(); ++i) {
			const auto& v = values[i];
			if (bound_here(v) || (!names.empty() && tau::get(v.says).find_top(uses))) {
				names.insert(tau::get(v.v)[0].get_string_id());
				here.push_back(v);
			} else values[keep++] = v;
		}
		values.resize(keep);
		// The conjunction carries the mark of condition_of_comparison: what
		// says reads is read by the comparisons in w that use the name, which
		// decides them where a step does not exist (comparison_reads).
		const node both(tau::wff_and);
		const node marked(both.nt, both.data, both.term, both.ba_type, 1);
		for (size_t i = here.size(); i-- > 0; )
			w = make(tau::wff_ex, here[i].v,
				tau::get(tau::wff, tau::get(marked, here[i].says, w)));
		return w;
	}
	tref with_all_values(tref w, size_t from) {
		return with_values(w, from, [](const value&) { return true; }); }
	/// Does @p n hold or apply what is called @p name, or a part of the operator?
	static bool mentions(tref n, const std::string& name) {
		const auto part = name + "@";
		return tau::get(n).find_top_until([&](tref x) {
			const std::string s = base::used_name(x);
			return s == name || s.starts_with(part);
		}, [&](tref x) {
			return is_logical_or_functional_quant<node>(x)
				&& name_of(tau::get(x).first()) == name;
		}) != nullptr;
	}

	/// Refuses the type @p type of what is no operator of a quantifier.
	void refuse_type(tref type) {
		if (!base::operator_name(type).empty())
			fail("the type " + base::type_text(type) + " is for the operators of "
				"ex and all: a stream, a constant or a definition that is an "
				"operator is not supported yet");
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
						+ ", which is not supported yet");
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
		if (binds) scope.push_back({ .name = name_of(c.first()), .term_binder = c.get() });
		tref out = map_children<node>(c.get(), [&, bound = local != nullptr](tref y) {
			return rec(y, bound); });
		if (binds) scope.pop_back();
		return linker<node>::rebuilt(n, { out });
	}

	/// The quantifier @p n, over an operator or not.
	tref quantifier(tref n) {
		if (mode != reading::types) if (tref m = axioms<node>(n).run(); m) {
			// In m the sentences about all elements are gone, and with them
			// what they say of types. So n stands beside m as it was written,
			// where it says nothing, until the types are known
			// (without_typing).
			const size_t from = values.size();
			const auto outer = std::exchange(mode, reading::types);
			tref w = quantifier(n);
			if (!tau::get(w).is(tau::wff)) w = tau::get(tau::wff, w);
			w = make(tau::wff_or, with_all_values(w, from), tau::_T());
			mode = reading::cases;
			tref cases = rec(m);
			mode = outer;
			return make(tau::wff_and, w, cases);
		}
		const auto& t = tau::get(n);
		tref type = annotation(t.first());
		entry e{ .name = name_of(t.first()), .op = base::operator_name(type) };
		if (!e.op.empty()) {
			check_declaration(e, type);
			if (this->error) return n;
			if (tau::get(t.second()).find_top(is_temporal_quantifier<node>))
				fail("the quantifier over the operator " + e.name + " holds a "
					"temporal operator: one operator for all time steps is not "
					"supported yet. An operator chosen at each step is written "
					"under the temporal one, as in always (ex " + e.name
					+ " ...)");
		}
		scope.push_back(std::move(e));
		const size_t from = values.size();
		tref body = rec(t.second());
		const entry o = std::move(scope.back());
		scope.pop_back();
		body = with_values(body, from, [&](const value& x) { return mentions(x.says, o.name); });
		if (o.op.empty()) return linker<node>::rebuilt(n, { t.first(), body });
		// there is an operator between any two algebras: one that is not
		// applied says nothing, once both are known
		if (!o.used) {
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
			if (in_function && t[0].find_top(is<node, tau::offsets>) && applies(t.second()))
				fail("an operator in the definition of a recurrence is not "
					"supported yet, in " + text(n));
		}
		if (t.is(tau::type)) refuse_type(n);
		bool entered = false;
		if (const auto* name = ref_symbol<node>(n); name && !local
			&& !name->starts_with('@') && over_time.empty() && applies(n)) {
			const auto use = defs.of(n);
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
	return n && tau::get(n).find_top([](tref x) {
		const auto& t = tau::get(x);
		return t.is(tau::op_call) || (t.is(tau::type)
			&& !detail::operator_syntax<node>::operator_name(x).empty());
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
	result<tref> r;
	detail::operator_linker<node> l;
	l.defs.read(n);
	tref out = l.rec(n);
	if (tau::get(out).is(tau::wff)) out = l.with_all_values(out, 0);
	if (!l.values.empty())
		l.fail("an operator is applied in a term outside all formulas");
	if (l.error) return r.with_error(code::type_error, *l.error);
	return r.with_value(out);
}

} // namespace idni::tau_lang::second_order

#endif // __IDNI__TAU__SECOND_ORDER__SO_LINK_OPERATORS_TMPL_H__
