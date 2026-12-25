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
#include <tuple>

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
	std::set<std::string> taken;
	for (tref v : tau::get(n).select_all(names_value<node>))
		taken.insert(get_var_name<node>(v));
	std::set<std::string> bound;            // by a quantifier read before
	std::map<std::string, std::string> now; // the names in the scope being read
	subtree_unordered_set<node> plain;      // without a name of a value
	size_t last = 0, met = 0;
	std::function<tref(tref)> rec = [&](tref x) -> tref {
		x = tau::trim_right_sibling(x);
		if (plain.contains(x)) return x;
		const auto& t = tau::get(x);
		if (names_value<node>(x)) {
			++met;
			auto it = now.find(get_var_name<node>(x));
			if (it == now.end() || it->second == it->first) return x;
			trefs ch = t.get_children();
			ch[0] = tau::build_var_name(it->second);
			return tau::get(t.value, ch);
		}
		const size_t before = met;
		std::string name, outer;
		if (is_logical_or_functional_quant<node>(x)
			&& names_value<node>(t.first()))
		{
			name = get_var_name<node>(t.first());
			std::string own = name;
			if (!bound.insert(name).second) do own = value_prefix
				+ std::to_string(++last); while (!taken.insert(own).second);
			outer = std::exchange(now[name], own);
		}
		trefs ch;
		bool same = true;
		for (tref c : t.get_children()) {
			ch.push_back(rec(c));
			same = same && ch.back() == tau::trim_right_sibling(c);
		}
		if (outer.size()) now[name] = outer;
		else if (name.size()) now.erase(name);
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

template <NodeType node>
bool is_operator_call(tref n) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	if (!t.is(tau::ref) || !t.has_child() || !t[0].is(tau::sym)) return false;
	const std::string& s = t[0].get_string();
	return is_operator_name(s) || s == apply_in || s == apply_out
		|| s == apply_step;
}

template <NodeType node>
bool is_step_call(tref n) {
	return is_operator_call<node>(n)
		&& tree<node>::get(n)[0].get_string() == apply_step;
}

template <NodeType node>
bool is_operator_atom(tref n) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	return t.is(tau::wff) && t.child_is(tau::wff_ref)
		&& is_operator_call<node>(t[0].first())
		&& is_operator_name(tau::get(t[0].first())[0].get_string());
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
	using tau = tree<node>;
	auto name = [](tref x) -> std::string {
		const auto& t = tau::get(x);
		return t.is(tau::variable) && t.child_is(tau::var_name)
			? t[0].get_string() : std::string();
	};
	trefs out;
	std::vector<std::string> bound;
	std::function<void(tref)> read = [&](tref x) {
		const auto& t = tau::get(x);
		if (is_operator_call<node>(x) && (t[0].get_string() == apply_in
			|| t[0].get_string() == apply_out))
				if (tref h = applied_variable<node>(x);
					h && std::ranges::find(bound, name(h)) == bound.end())
						out.push_back(h);
		const bool binds = t.is(tau::wff_ex) || t.is(tau::wff_all);
		if (binds) bound.push_back(name(t.first()));
		for (tref c : t.children()) read(c);
		if (binds) bound.pop_back();
	};
	read(n);
	return out;
}

template <NodeType node>
std::string unknown_operator_algebra(tref v) {
	using tau = tree<node>;
	const std::string f = tau::get(v)[0].get_string();
	const std::string h = f.substr(0, f.find('@'));
	return "the algebra of the " + std::string(f.ends_with(domain_suffix)
			? "arguments" : "values")
		+ " of the operator " + h + " is not known: write both, as in "
		+ h + ":hemi<sbf,sbf>";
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
struct operator_syntax {
	using tau = tree<node>;
	std::optional<std::string> error;
	void fail(const std::string& what) { if (!error) error = what; }

	/// The reserved name of the atoms of an operator of the type @p type, "" for
	/// any other type and for gh and lh, which are functions.
	static std::string operator_name(const std::string& type) {
		return type == "hemi" ? apply_hemi : type == "hom" ? apply_hom
			: type == "xhemi" ? apply_xhemi : "";
	}
	static bool is_operator_type(tref type) {
		const std::string& s = tau::get(type).get_string();
		return s == "gh" || s == "lh" || !operator_name(s).empty();
	}
	/// The name of a plain variable, or "" for a stream or a constant.
	static std::string name_of(tref v) {
		const auto& t = tau::get(v);
		return t.is(tau::variable) && t.child_is(tau::var_name)
			? t[0].get_string() : std::string();
	}
	/// The `type` node of an annotated variable or application, or nullptr.
	static tref annotation(tref v) {
		for (tref c : tau::get(v).children())
			if (tau::get(c).is(tau::typed) && tau::get(c).has_child())
				return tau::get(c).first();
		return nullptr;
	}
	static std::string text(tref n) { return truncate_for_message(TAU_TO_STR(n)); }
	/// A type as it is written, `hemi<bv[2],sbf>`.
	static std::string type_text(tref type) {
		std::string s = tau::get(type).get_string(), in;
		if (s == "bf") return TAU_TO_STR(type);
		for (tref c : tau::get(type).children()) {
			const auto& t = tau::get(c);
			if (t.is(tau::subtype) && t.has_child())
				s += "[" + std::to_string(t[0].get_num()) + "]";
			else if (t.is(tau::type)) in += (in.empty() ? "" : ",") + type_text(c);
		}
		return in.empty() ? s : s + "<" + in + ">";
	}
	/// The algebras in the type of an operator: none, or two.
	static trefs algebras_of(tref type) {
		trefs out;
		for (tref c : tau::get(type).children())
			if (tau::get(c).is(tau::type)) out.push_back(c);
		if (out.size() == 1) out.push_back(out[0]);
		return out;
	}

	/// An algebra as an operator sees it: that of the functions of n arguments
	/// over a base, or the base itself.
	struct shape {
		bool functions = false;
		bool bits = false;     // sbf[n]: the values at 0 and 1 are 0 and 1
		size_t n = 0;
		tref type = nullptr;   // as it is written, and its base; or nullptr
		tref base = nullptr;
		size_t points() const { return size_t(1) << n; }
	};
	/// @p type read as the domain or range of the operator called @p name.
	shape shape_of(const std::string& name, tref type) {
		shape s{ .type = type, .base = type };
		if (!type) return s;
		const std::string kind = tau::get(type).get_string();
		tref inner = nullptr;
		for (tref c : tau::get(type).children()) {
			const auto& t = tau::get(c);
			if (t.is(tau::subtype) && t.has_child()) s.n = t[0].get_num();
			else if (t.is(tau::type)) inner = c;
		}
		s.bits = kind == "sbf" && s.n;
		s.functions = kind == "bf" || s.bits;
		if (is_operator_type(type)) fail("the operator " + name + " maps "
			"operators, which is not supported yet");
		for (tref a : { type, inner }) if (a)
			if (const std::string of = tau::get(a).get_string();
				of == "int" || of == "float")
					fail("an operator is a map between Boolean algebras, and "
						"the values of " + of + " in the type of the operator "
						+ name + " are numbers: take bv[n] for their bits");
		if (!s.functions) { s.n = 0; return s; }
		if (!s.n) fail("the type of the operator " + name + " says a function "
			"without its number of arguments: write it, as in bf<sbf>[1->1]");
		if (s.n > max_arguments) {
			fail("a function has at most " + std::to_string(max_arguments)
				+ " arguments, also in the type of the operator " + name);
			s.n = 1;
		}
		s.base = s.bits ? named_type("sbf") : inner;
		if (inner && (tau::get(inner).get_string() == "bf"
			|| (tau::get(inner).get_string() == "sbf" && inner_number(inner))))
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
	static bool inner_number(tref type) {
		for (tref c : tau::get(type).children())
			if (tau::get(c).is(tau::subtype)) return true;
		return false;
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

	static bool binds(tref n) { return binds_variable<node>(n); }
	/// Is there a part of the term @p n that has no value for some of its
	/// operands under `overflow off`? The mode is not known here.
	static bool can_lack_value(tref n) {
		return tau::get(n).find_top(is<node>({ tau::bf_div, tau::bf_mod,
			tau::bf_cast })) != nullptr;
	}
	/// The name that @p x applies, as in x(t), or that of a variable, or "".
	static std::string used_name(tref x) {
		return tau::get(x).is(tau::sym) ? tau::get(x).get_string() : name_of(x); }

	static tref rebuilt(tref n, const trefs& ch) {
		const auto& t = tau::get(n);
		if (std::ranges::equal(t.get_children(), ch)) return n;
		return tau::get_raw(t.value, ch.data(), ch.size());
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
	static tref variable(const std::string& name, tref type = nullptr) {
		trefs ch{ tau::build_var_name(name) };
		if (type) ch.push_back(tau::get(tau::typed, type));
		return tau::get(tau::variable, ch);
	}
	static tref call(const std::string& name, const trefs& args) {
		return bf(tau::get(tau::bf_ref, tau::build_ref(name, args))); }
	static bool is_semantic(tref n) {
		const auto& t = tau::get(n);
		return t.is(tau::wff_sem_and) || t.is(tau::wff_sem_or)
			|| t.is(tau::wff_semantic_neg);
	}
};

/// The operators that are constants, in a tree as it was typed. What comes out
/// has the syntax of a text: bound and written operators, and constants.
template <NodeType node>
struct constant_operator_pass : operator_syntax<node> {
	using base = operator_syntax<node>;
	using tau = tree<node>;
	using base::fail, base::text, base::rebuilt, base::bf, base::term, base::make,
		base::both, base::variable, base::annotation, base::bit_term,
		base::name_of;

	/// An operator that is a constant, by its name `:r`.
	struct constant {
		std::string op{};
		tref type = nullptr;
		tref domain = nullptr;
		size_t atoms = 0;                        // N of a domain bv[N]
		std::vector<std::pair<tref, tref>> at{}; // argument -> value
		std::set<std::string> names{};           // of the values
	};
	std::map<std::string, constant> constants;
	/// Of a text that is no command.
	typename tau::facts_place place = tau::facts_place::refused;

	static std::string shown(const std::string& name) { return "<" + name + ">"; }
	static tref constant_term(const std::string& name, tref type) {
		trefs ch{ tau::get(tau::uconst_name, name) };
		if (type) ch.push_back(tau::get(tau::typed, type));
		return bf(tau::get(tau::variable, ch));
	}
	/// The names bound around the term being read.
	std::multiset<std::string> bound;
	/// The definitions of the text: a name, the head and the body.
	std::multimap<std::string, std::pair<tref, tref>> definitions_here;

	/// The kinds and the algebras that the constants applied in @p n are written
	/// with.
	void read_kinds(tref n) {
		constants.clear();
		const trefs calls = tau::get(n).select_all(is<node, tau::op_call>);
		for (tref x : calls) {
			tref type = annotation(x);
			if (!tau::get(x).child_is(tau::uconst_name) || !type
				|| !base::is_operator_type(type)) continue;
			const std::string name = tau::get(x)[0].get_string();
			const std::string op = base::operator_name(
				tau::get(type).get_string());
			if (op.empty()) fail("the constant " + shown(name) + " is of type "
				+ base::type_text(type) + ", a tuple or a kernel of "
				"functions: it is supported when ex or all binds it");
			constant& k = constants[name];
			if (!k.op.empty() && k.op != op)
				fail("the constant " + shown(name) + " has two kinds of operator");
			k.op = op;
			const trefs algebras = base::algebras_of(type);
			for (tref a : algebras) if (this->shape_of(shown(name), a).functions)
				fail("the operator " + shown(name) + " is a constant on "
					"functions, which is not supported yet: bind it by ex or "
					"all");
			if (k.type && algebras.empty()) continue;
			if (k.domain && base::type_text(k.type) != base::type_text(type))
				fail("the operator " + shown(name) + " has two types, "
					+ base::type_text(k.type) + " and " + base::type_text(type));
			k.type = type;
			if (algebras.empty()) continue;
			k.domain = algebras[0];
			for (tref s : tau::get(k.domain).children())
				if (tau::get(k.domain).get_string() == "bv"
					&& tau::get(s).is(tau::subtype) && tau::get(s).has_child())
						k.atoms = tau::get(s)[0].get_num();
		}
		for (tref x : calls) if (tref type = annotation(x);
			tau::get(x).child_is(tau::uconst_name) && type
			&& !base::is_operator_type(type)
			&& constants.contains(tau::get(x)[0].get_string()))
				fail("the operator " + shown(tau::get(x)[0].get_string())
					+ " has the type " + base::type_text(type)
					+ " as well, which is not that of an operator");
		if (auto* o = operator_constants::in_force; o)
			for (const auto& [name, k] : constants) o->names.insert(name);
	}

	/// @p n without the constants that are applied: a constant followed by a
	/// parenthesis is an operator applied, or a factor beside another.
	tref replaced(tref n) {
		const auto& t = tau::get(n);
		if (!t.has_child()) {
			if (t.is(tau::uconst_name)
				&& operator_constants::outside(t.get_string()))
					fail("the operator " + shown(t.get_string()) + " stands in "
						"the braces of a constant, which is not supported yet");
			return n;
		}
		if (t.is(tau::variable) && t.child_is(tau::uconst_name)
			&& constants.contains(t[0].get_string()))
				fail("the operator " + shown(t[0].get_string()) + " stands where "
					"an element does. An operator is applied, as in "
					+ shown(t[0].get_string()) + "(x), with & between the "
					"application and another factor");
		if (!t.is(tau::bf) || !(t.child_is(tau::op_call)
			|| t.child_is(tau::op_comp)))
		{
			trefs ch;
			const bool binder = base::binds(n);
			const auto name = binder ? bound.insert(name_of(t.first()))
				: bound.end();
			for (tref c : t.children()) ch.push_back(replaced(c));
			if (binder) bound.erase(name);
			return rebuilt(n, ch);
		}
		size_t complements = 0;
		tref call = t.first();
		for (; tau::get(call).is(tau::op_comp); ++complements)
			call = tau::get(call).first();
		auto complemented = [&complements](tref y) {
			for (size_t i = 0; i < complements; ++i)
				y = bf(tau::get(tau::bf_neg, y));
			return y;
		};
		const auto& c = tau::get(call);
		trefs ch;
		for (tref y : c.children()) ch.push_back(replaced(y));
		if (!c.child_is(tau::uconst_name))
			return complemented(bf(rebuilt(call, ch)));
		tref arg = ch.back();
		if (auto k = constants.find(c[0].get_string()); k != constants.end())
			return complemented(value(n, k->first, k->second, arg));
		ch.pop_back();
		return term(tau::bf_and, bf(tau::get(tau::variable, ch)),
			complemented(arg));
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
		const trefs algebras = base::algebras_of(k.type);
		k.at.push_back({ arg, constant_term(name + "(" + of + ")",
			algebras.empty() ? nullptr : algebras[1]) });
		return k.at.back().second;
	}
	/// Does a definition that @p n calls, or one that this calls, read a stream or
	/// a variable that is no parameter of it?
	bool reads_more(tref n, std::set<std::string>& seen) const {
		auto open = [&](tref head, tref body) {
			std::set<std::string> known;
			for (tref x : tau::get(head).select_all(is<node, tau::variable>))
				known.insert(name_of(x));
			for (tref q : tau::get(body).select_all(base::binds))
				known.insert(name_of(tau::get(q).first()));
			return tau::get(body).find_top([&](tref x) {
				const auto& y = tau::get(x);
				return y.is(tau::variable) && !y.child_is(tau::uconst_name)
					&& !known.contains(name_of(x)); }) != nullptr
				|| reads_more(body, seen);
		};
		for (tref s : tau::get(n).select_all(is<node, tau::sym>)) {
			const std::string name = tau::get(s).get_string();
			if (!seen.insert(name).second) continue;
			auto [from, to] = definitions_here.equal_range(name);
			for (; from != to; ++from)
				if (open(from->second.first, from->second.second)) return true;
			for (const auto& [head, body]
				: definitions<node>::instance().get_sym_defs())
			{
				tref called = tau::get(head->get()).find_top(
					is<node, tau::sym>);
				if (called && tau::get(called).get_string() == name
					&& open(head->get(), body->get())) return true;
			}
		}
		return false;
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
			auto pair = [](const auto& a) {
				return tau::get(tau::op_pair, a.first, a.second); };
			auto applied = [&](const trefs& pairs) {
				return bf(tau::get(tau::op_call,
					tau::get(tau::step_op, pairs), arg)); };
			trefs pairs;
			for (const auto& a : k.at) pairs.push_back(pair(a));
			if (k.op != apply_xhemi) return applied(pairs);
			// the ring sum of the values at the atoms in the argument
			tref sum = nullptr;
			for (tref p : pairs) sum = sum
				? term(tau::bf_xor, sum, applied({ p })) : applied({ p });
			return sum;
		}
		if (base::can_lack_value(arg)) {
			fail("the operator " + shown(name) + " is applied in " + text(t)
				+ " to an argument with a division, a remainder or a cast, "
				"which can have no value. That is not supported yet, unless "
				"the algebra of the arguments is finite and written, as in "
				+ shown(name) + ":hemi<bv[4],sbf>(x)");
			return t;
		}
		if (tref v = tau::get(arg).find_top([this](tref x) {
			const auto& y = tau::get(x);
			return (y.is(tau::variable) && !y.child_is(tau::uconst_name))
				|| (y.is(tau::sym) && bound.contains(y.get_string())); }))
		{
			const std::string finite = "unless the algebra of the arguments is "
				"finite and written, as in " + shown(name) + ":hemi<bv[4],sbf>(x)";
			fail(tau::get(v).child_is(tau::io_var)
				? "the operator " + shown(name) + " is one for all time steps "
					"and is applied to the stream value " + text(v) + ". "
					"Specifications of this kind are undecidable in general, "
					+ finite + ". An operator chosen at each step is written "
					"always (ex h:hemi ...)"
				: "the operator " + shown(name) + " is applied to an argument "
					"with the variable " + (tau::get(v).is(tau::sym)
						? tau::get(v).get_string() : text(v))
					+ ", in " + text(t) + ". A "
					"formula is supported together with its negation, and "
					"formulas of this shape are undecidable in general, " + finite
					+ ". Bind the operator, ex h:hemi ..., or take a constant in "
					"place of the variable");
			return t;
		}
		if (std::set<std::string> seen; reads_more(arg, seen)) {
			fail("the operator " + shown(name) + " is applied in " + text(t)
				+ " to a call whose definition reads a stream, or a variable "
				"that is not one of its parameters. The operator is one for the "
				"whole specification, and its argument has to be given with it, "
				"unless the algebra of the arguments is finite and written, as "
				"in " + shown(name) + ":hemi<bv[4],sbf>(x)");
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
		tref all = nullptr;
		if (k.atoms) {
			// any values at the atoms are those of a hemi or an xhemi
			if (k.op != apply_hom) return nullptr;
			tref u = nullptr;
			for (size_t i = 0; i < k.at.size(); ++i) {
				tref y = k.at[i].second;
				for (size_t j = 0; j < i; ++j) all = both(all, make(tau::bf_eq,
					term(tau::bf_and, y, k.at[j].second), bit_term(false)));
				u = u ? term(tau::bf_or, u, y) : y;
			}
			return u ? both(all, make(tau::bf_eq, u, bit_term(true))) : nullptr;
		}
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
		const std::string some = constants.empty() ? "" : free_name(n);
		for (const auto& [name, k] : constants)
			if (tref f = fact(k, some); f) facts = both(facts, f);
		if (!facts) return n;
		bool placed = false;
		// the formula first: it tells the types of the constants
		std::function<tref(tref)> put = [&](tref x) -> tref {
			const auto& t = tau::get(x);
			if (t.is(tau::wff)) {
				placed = true;
				if (!t.find_top(base::is_semantic)) return make(premise
					? tau::wff_rimply : tau::wff_and, x, facts);
				return premise ? make(tau::wff_sem_or, x, tau::get(tau::wff,
						tau::get(tau::wff_semantic_neg, facts)))
					: make(tau::wff_sem_and, x, facts);
			}
			if (!t.is(tau::spec) && !t.is(tau::main)
				&& !t.is(tau::fm_or_term) && x != n) return x;
			trefs ch;
			for (tref c : t.children()) ch.push_back(placed ? c : put(c));
			return rebuilt(x, ch);
		};
		tref out = put(n);
		if (!placed) fail("an operator that is a constant stands in a term: it is "
			"supported in formulas");
		return out;
	}
	tref run(tref n) {
		const auto& t = tau::get(n);
		if (definitions_here.empty())
			for (tref d : t.select_all(is<node, tau::rec_relation>))
				if (tref s = tau::get(d)[0].find_top(is<node, tau::sym>); s)
					definitions_here.emplace(tau::get(s).get_string(),
						std::pair{ tau::get(d).first(), tau::get(d).second() });
		if (t.is(tau::cli) || t.is(tau::cli_command)) {
			trefs ch;
			for (tref c : t.children()) ch.push_back(run(c));
			return rebuilt(n, ch);
		}
		read_kinds(n);
		if (takes_facts(n))
			return with_facts(replaced(n), t.is(tau::valid_cmd));
		if (place != tau::facts_place::refused && !in_definition(n)
			&& (t.is(tau::wff) || t.is(tau::fm_or_term) || t.is(tau::spec)))
				return with_facts(replaced(n),
					place == tau::facts_place::premise);
		if (!constants.empty()) fail("the operator "
			+ shown(constants.begin()->first) + " is a constant. What is known of "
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
	using base::rebuilt, base::bf, base::term, base::make, base::both,
		base::bit_term, base::annotation, base::name_of;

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
	/// The hemi of the block that is applied to the variable @p x in @p t, or "".
	std::string applied_to(tref t, const std::string& x) const {
		const auto& b = tau::get(t);
		if (!b.is(tau::bf) || !b.child_is(tau::bf_ref)
			|| !b[0].child_is(tau::ref) || !b[0][0].child_is(tau::sym)) return "";
		const std::string name = b[0][0][0].get_string();
		const trefs args = call_arguments<node>(b[0].first());
		return hemis.contains(name) && args.size() == 1 && is_name(args[0], x)
			? name : "";
	}
	static bool is_name(tref t, const std::string& x) {
		const auto& b = tau::get(t);
		return b.is(tau::bf) && b.child_is(tau::variable)
			&& name_of(b.first()) == x;
	}
	static tref complemented(tref t) {
		const auto& b = tau::get(t);
		return b.is(tau::bf) && b.child_is(tau::bf_neg) ? b[0].first() : nullptr;
	}
	static bool is_zero(tref t) {
		return tau::get(t).is(tau::bf) && tau::get(t).child_is(tau::bf_f); }

	/// @p w read as one of the sentences, and whether it says that it holds.
	std::optional<std::pair<sentence, bool>> read(tref w) const {
		const auto& t = tau::get(w);
		if (!t.is(tau::wff) || !(t.child_is(tau::wff_all)
			|| t.child_is(tau::wff_ex))) return {};
		const std::string x = name_of(t[0].first());
		if (x.empty() || x == witness || hemis.contains(x)) return {};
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
			if (!is_zero(c.second()) || !tau::get(c.first()).child_is(tau::bf_and))
				return {};
			const auto& m = tau::get(c.first())[0];
			high = complemented(m.second()), low = m.first();
			if (!high || applied_to(high, x).empty())
				high = complemented(m.first()), low = m.second();
			if (!high) return {};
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
	/// @p w with @p turn applied to the parts that it knows, where the names of
	/// the block are not bound again.
	tref replaced(tref w, const auto& turn) {
		if (tref y = turn(w); y) return y;
		const auto& t = tau::get(w);
		if (!t.has_child()) return w;
		std::map<std::string, hemi> hidden;
		if (t.is(tau::wff_ex) || t.is(tau::wff_all))
			if (auto it = hemis.find(name_of(t.first())); it != hemis.end())
				hidden.insert(hemis.extract(it));
		trefs ch;
		for (tref c : t.children()) ch.push_back(replaced(c, turn));
		hemis.merge(hidden);
		return rebuilt(w, ch);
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
	/// @p w in the case @p holds.
	tref in_case(tref w, const std::vector<bool>& holds) {
		std::function<tref(tref)> turn = [&](tref x) -> tref {
			if (auto s = read(x); s) {
				const size_t i = static_cast<size_t>(
					std::ranges::find(found, s->first) - found.begin());
				return tau::get(tau::wff, tau::get(holds[i] == s->second
					? tau::wff_t : tau::wff_f));
			}
			const auto& t = tau::get(x);
			if (!t.is(tau::bf) || !t.child_is(tau::bf_ref)
				|| !t[0].child_is(tau::ref) || !t[0][0].child_is(tau::sym)
				|| !hemis.contains(t[0][0][0].get_string())) return nullptr;
			const trefs args = call_arguments<node>(t[0].first());
			if (args.size() != 1) return nullptr;
			tref arg = replaced(args[0], turn), all = nullptr;
			for (const std::string& g : below(t[0][0][0].get_string(), holds)) {
				tref y = g.empty() ? arg : base::call(g, { arg });
				all = all ? term(tau::bf_or, all, y) : y;
			}
			return all;
		};
		return replaced(w, turn);
	}
	/// @p w with another name for what is bound inside under the name of a hemi
	/// of the block, whose calls are written there.
	tref apart(tref w) {
		const auto& t = tau::get(w);
		if (!t.has_child()) return w;
		tref v = nullptr;
		if (base::binds(w)) if (const std::string name = name_of(t.first());
			hemis.contains(name))
		{
			auto used = [&](const std::string& s) {
				return tau::get(n).find_top([&](tref x) {
					return base::used_name(x) == s; }) != nullptr
					|| !names.insert(s).second; };
			size_t i = 1;
			while (used(name + "_" + std::to_string(i))) ++i;
			const std::string now = name + "_" + std::to_string(i);
			v = with_name<node>(t.first(), name, now);
			w = rebuilt(w, { v, with_name<node>(t.second(), name, now) });
		}
		trefs ch;
		for (tref c : tau::get(w).children()) ch.push_back(apart(c));
		return rebuilt(w, ch);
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
			if (type && tau::get(type).get_string() == "hemi") {
				const trefs algebras = base::algebras_of(type);
				// over a finite algebra all arguments are allowed
				if (algebras.empty() || tau::get(algebras[0]).get_string() != "bv")
					hemis[x] = { algebras.empty() ? nullptr : algebras[0],
						!algebras.empty() && ordered(algebras[1]) };
			}
			body = t.second();
			while (tau::get(body).child_is(tau::wff)) body = tau::get(body).first();
			w = tau::get(body).has_child() ? tau::get(body).first() : body;
		}
		if (hemis.empty()) return nullptr;
		replaced(body, [&](tref x) -> tref {
			if (auto s = read(x); s && std::ranges::find(found, s->first)
				== found.end()) found.push_back(s->first);
			return nullptr;
		});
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
	using base::fail, base::text, base::rebuilt, base::bf, base::term, base::make,
		base::both, base::variable, base::annotation, base::bit_term,
		base::name_of;

	using shape = typename base::shape;
	using fn = operator_term<node>;

	/// What a name stands for in the scope being read.
	struct entry {
		std::string name;
		std::string kind{};     // of an operator: hemi, hom, xhemi, gh, lh
		shape domain{}, range{};
		bool used = false;      // the operator is applied
		bool on_functions() const { return kind == "gh" || kind == "lh"
			|| domain.functions || range.functions; }
	};
	std::vector<entry> scope;
	/// The names given to values whose formula is still being read, each with
	/// the formula that says what it names. One that is @p here is bound where
	/// it is used, any other as far out as its variables allow.
	struct value { tref v, says; bool here; };
	std::vector<value> values;
	bool in_function = false; // in the body of the definition of a function
	bool as_written = false;  // in a block that `axioms` rewrites, for its types
	size_t named = 0;
	/// The definitions of the text by name: their bodies.
	std::multimap<std::string, tref> bodies;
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
		const auto& t = tau::get(n);
		if (!t.is(tau::bf) || !t.child_is(tau::bf_ref)) return nullptr;
		const auto& r = tau::get(t[0].first());
		if (!r.is(tau::ref) || !r.child_is(tau::sym)) return nullptr;
		entry* e = lookup(r[0].get_string());
		return e && !e->kind.empty() ? e : nullptr;
	}
	bool applies(tref n) {
		return tau::get(n).find_top([this](tref x) {
			return tau::get(x).is(tau::op_call) || applied(x); }) != nullptr;
	}
	/// Does the definition called @p name, or one that it calls, have a temporal
	/// operator? In a definition one that is not there yet counts as if it had,
	/// since it may turn out so; a command needs all that it calls.
	bool has_temporal(const std::string& name, std::set<std::string>& seen) {
		// a reserved name calls no definition
		if (name.starts_with('@') || !seen.insert(name).second) return false;
		over_time_defined = true;
		bool known = false;
		auto temporal = [&](tref body) {
			known = true;
			const auto& b = tau::get(body);
			if (b.find_top([](tref x) {
				const auto& t = tau::get(x);
				return is_temporal_quantifier<node>(x)
					|| t.is(tau::wff_once) || t.is(tau::wff_historically);
			})) return true;
			// what the body binds is a function or an operator
			std::set<std::string> bound;
			for (tref q : b.select_all(base::binds))
				bound.insert(name_of(tau::get(q).first()));
			for (tref s : b.select_all(is<node, tau::sym>))
				if (const std::string& c = tau::get(s).get_string();
					!bound.contains(c) && has_temporal(c, seen)) return true;
			return false;
		};
		for (auto [i, end] = bodies.equal_range(name); i != end; ++i)
			if (temporal(i->second)) return true;
		for (const auto& [head, body] : definitions<node>::instance()
			.get_sym_defs())
		{
			tref s = tau::get(head->get()).find_top(is<node, tau::sym>);
			if (s && tau::get(s).get_string() == name && temporal(body->get()))
				return true;
		}
		over_time_defined = known || !in_definition;
		return !over_time_defined;
	}
	/// Can the term @p t have another value at another step? It reads a stream at
	/// a step that moves, or what no quantifier around it binds, as the parameter
	/// of a definition, or it calls a definition.
	bool changes(tref t) {
		return tau::get(t).find_top([this](tref x) {
			const auto& v = tau::get(x);
			if (v.is(tau::ref)) return !v.child_is(tau::sym)
				|| !lookup(v[0].get_string());
			return v.is(tau::variable) && (v.child_is(tau::io_var)
				? !is_io_initial<node>(x)
				: v.child_is(tau::var_name) && !lookup(name_of(x)));
		}) != nullptr;
	}
	/// A name for the element that the formula @p says says it is, bound @p here
	/// or as far out as its variables allow.
	tref name_for(const auto& says, bool here, tref type = nullptr) {
		const std::string name = value_prefix + std::to_string(++named);
		tref z = bf(variable(name));
		values.push_back({ variable(name, type), says(z), here });
		return z;
	}
	/// A name for the element @p y, bound where it is used.
	tref name_at_use(tref y) {
		return name_for([&](tref z) { return make(tau::bf_eq, z, y); }, true);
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
	tref value_at(const std::string& kind, const std::string& name, tref arg,
		tref type = nullptr)
	{
		return name_for([&](tref z) { return tau::get(tau::wff,
			tau::get(tau::wff_ref, tau::build_ref(base::operator_name(kind), {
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
	static bool by_substitution(const entry& e) { return e.kind == "gh"
		|| (e.kind == "hom" && e.domain.bits && e.range.bits); }
	static bool by_kernel(const entry& e) { return e.kind == "lh"
		|| (e.domain.bits && e.range.bits); }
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
	void check_declaration(entry& e) {
		const shape& D = e.domain;
		const shape& C = e.range;
		if ((e.kind == "gh" || e.kind == "lh") && !D.functions) {
			fail("the operator " + e.name + " of type " + e.kind + " is one on "
				"functions, and its type says which: write it as in " + e.name
				+ ":" + e.kind + "<bf<sbf>[1->1],bf<sbf>[1->1]>");
			return;
		}
		if (e.kind == "gh" || e.kind == "lh") {
			this->check_scalars(e.name, e.kind, D, C);
			set_base(e.range, scalar(D, C));
		}
		// a table of the others has a value for each pair of points
		else if (!by_substitution(e) && D.n + C.n > max_arguments) {
			fail("the functions in the type of the operator " + e.name + " have "
				+ std::to_string(D.n + C.n) + " arguments together, those it "
				"takes and those it gives: they are at most "
				+ std::to_string(max_arguments));
		}
	}
	/// The variables that a quantifier over the operator @p e binds, and what is
	/// asked of them. Its uses have now supplied any further type information.
	std::pair<trefs, tref> bound_by(const entry& e) {
		trefs out;
		const shape& D = e.domain;
		const shape& C = e.range;
		if (!e.on_functions()) return { { variable(e.name + domain_suffix, D.type),
			variable(e.name + range_suffix, C.type) }, nullptr };
		if (by_substitution(e)) {
			for (size_t i = 1; i <= D.n; ++i)
				out.push_back(variable(part(e.name, i, 0), C.type));
			return { out, nullptr };
		}
		if (by_kernel(e)) {
			const size_t n = D.n + C.n;
			out.push_back(variable(part(e.name, 0, 0), D.bits && C.bits
				? base::named_type("sbf", n)
				: base::named_type("bf", n, scalar(D, C))));
			return { out, nullptr };
		}
		tref says = nullptr;
		for (size_t b = 0; b < C.points(); ++b) {
			trefs pieces;
			for (size_t a = 0; a < D.points(); ++a) {
				const std::string name = part(e.name, a, b);
				if (D.bits) out.push_back(variable(name, values_type(e)));
				else for (const auto& [suffix, type] : {
					std::pair{ domain_suffix, D.base },
					std::pair{ range_suffix, values_type(e) } })
						out.push_back(variable(name + suffix, type));
				if (e.kind != "hom" || !D.functions) continue;
				const std::string u = D.bits ? name : part(e.name, a, b, "u");
				if (!D.bits) out.push_back(variable(u, values_type(e)));
				for (tref x : pieces) says = both(says, make(tau::bf_eq,
					term(tau::bf_and, x, bf(variable(u))), bit_term(false)));
				pieces.push_back(bf(variable(u)));
			}
			tref all = nullptr;
			for (tref x : pieces) all = all ? term(tau::bf_or, all, x) : x;
			if (all) says = both(says, make(tau::bf_eq, all, bit_term(true)));
		}
		return { out, says };
	}
	/// The value at @p arg of the operator on functions @p e.
	tref value_on_functions(const entry& e, tref arg) {
		const shape& D = e.domain;
		const shape& C = e.range;
		if (by_substitution(e)) {
			trefs args{ arg };
			for (size_t i = 1; i <= D.n; ++i)
				args.push_back(bf(variable(part(e.name, i, 0))));
			return fn::build(term_subst, D.n, C.n, args, D.bits);
		}
		if (by_kernel(e)) return fn::build(e.kind == "xhemi" ? term_ring_kernel
			: term_kernel, D.n, C.n, { bf(variable(part(e.name, 0, 0))), arg },
			D.bits);
		trefs table;
		for (size_t b = 0; b < C.points(); ++b) {
			tref all = nullptr;
			for (size_t a = 0; a < D.points(); ++a) {
				const std::string name = part(e.name, a, b);
				tref x = arg;
				if (D.functions) {
					trefs at{ arg };
					for (size_t i = 0; i < D.n; ++i)
						at.push_back(bit_term(a >> i & 1, D.base));
					x = fn::build(term_point, D.n, 0, at, D.bits);
				}
				tref y = D.bits ? chosen(x, bf(variable(name)), true)
					: value_at(e.kind, name, x, values_type(e));
				if (e.kind == "hom" && D.functions && !D.bits)
					y = term(tau::bf_and, bf(variable(part(e.name, a, b, "u"))), y);
				all = all ? term(e.kind == "xhemi" ? tau::bf_xor : tau::bf_or,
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
			: value_at(h.kind, h.name, arg, type);
	}
	/// The term @p t, a written operator applied: the union of the values whose
	/// block meets the argument, a substitution, or a kernel.
	tref written(tref t, tref call) {
		const auto& c = tau::get(call);
		if (c.child_is(tau::gh_op)) {
			trefs args{ rec(c.second()) };
			for (tref g : c[0].children())
				if (tau::get(g).is(tau::bf)) args.push_back(rec(g));
			if (args.size() - 1 > max_arguments) {
				fail("a function has at most " + std::to_string(max_arguments)
					+ " arguments, and " + text(t) + " puts "
					+ std::to_string(args.size() - 1) + " functions in their "
					"place");
				return t;
			}
			return fn::build(term_tuple, args.size() - 1, 0, args);
		}
		if (c.child_is(tau::lh_op)) {
			tref source = nullptr, type = nullptr;
			for (tref x : c[0].children())
				(tau::get(x).is(tau::type) ? type : source) = x;
			const trefs algebras = base::algebras_of(type);
			const std::string name = text(t);
			const shape D = this->shape_of(name, algebras[0]),
				C = this->shape_of(name, algebras[1]);
			if (!D.functions) {
				fail("the letters x1, x2, ... of the kernel " + name + " are the "
					"arguments of the function it is applied to and then those "
					"of its value: its type says how many, as in "
					"{x1 & x2}:lh<sbf[1],sbf[1]>");
				return t;
			}
			this->check_scalars(name, "lh", D, C);
			if (D.n + C.n > max_arguments) {
				fail("the kernel " + name + " takes " + std::to_string(D.n + C.n)
					+ " arguments: a function has at most "
					+ std::to_string(max_arguments));
				return t;
			}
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
		std::vector<std::pair<tref, tref>> pairs;
		for (tref p : c[0].children()) {
			const auto& pair = tau::get(p);
			if (!pair.is(tau::op_pair)) continue;
			tref block = rec(pair.first());
			pairs.push_back({ block, rec(pair.second()) });
		}
		tref arg = rec(c.second());
		// a name would have the value of one step, where the body of the
		// predicate that takes it reads several
		const bool moves = !over_time.empty() && changes(t);
		if (in_function || moves) {
			auto type_of = [&](tref x) {
				tref type = annotation(tau::get(x).first());
				return type ? base::type_text(type) : std::string();
			};
			for (const auto& [p, y] : pairs)
				if (const std::string from = type_of(p), to = type_of(y);
					!from.empty() && !to.empty() && from != to)
						fail(moves && !in_function ? "the operator in " + text(t)
							+ " goes from " + from + " to " + to + " and stands "
							"in an argument of " + over_time_reason()
							+ ". That is not supported: write what " + over_time
							+ " says in place of the call"
						: "the operator in " + text(t) + " goes from " + from
							+ " to " + to + ", and a definition of a term has "
							"one type: write the operator where it is applied, "
							"or define a formula, as in J(x:" + from + ", y:"
							+ to + ") := (y = hemi(...)(x)). A formula that is "
							"one call stands in parentheses: K(z) := (J(...))");
			trefs args;
			for (const auto& [p, y] : pairs) args.insert(args.end(), { p, y });
			args.push_back(arg);
			return base::call(apply_step, args);
		}
		tref all = nullptr;
		for (const auto& [p, y] : pairs) {
			tref m = term(tau::bf_and, p, arg);
			// the value at a stream is one of its step, and an atom is false
			// where a term in it has no value
			const bool here = tau::get(term(tau::bf_and, m, y)).find_top(
					is<node, tau::io_var>) != nullptr
				|| base::can_lack_value(m) || base::can_lack_value(y);
			// also where the block does not meet the argument
			tref z = chosen(m, base::can_lack_value(y) ? name_at_use(y) : y, here);
			all = all ? term(tau::bf_or, all, z) : z;
		}
		return all;
	}

	/// The formula @p w with some of the names given since there were @p from of
	/// them bound around it: those that @p bound_here holds of, and those
	/// defined by one of these. What later ones use is bound outside.
	template <typename P>
	tref with_values(tref w, size_t from, const P& bound_here) {
		std::vector<value> here, stay;
		std::set<std::string> names;
		for (size_t i = from; i < values.size(); ++i) {
			const bool uses = tau::get(values[i].says).find_top([&](tref x) {
				return names.contains(name_of(x)); }) != nullptr;
			if (uses || bound_here(values[i])) {
				names.insert(name_of(values[i].v));
				here.push_back(values[i]);
			} else stay.push_back(values[i]);
		}
		values.resize(from);
		values.insert(values.end(), stay.begin(), stay.end());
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
		return tau::get(n).find_top([&](tref x) {
			const std::string s = base::used_name(x);
			return s == name || s.starts_with(name + "@"); }) != nullptr;
	}

	/// Refuses the type @p type of what is no operator of a quantifier.
	void refuse_type(tref type) {
		if (type && base::is_operator_type(type))
			fail("the type " + base::type_text(type) + " is for the operators of "
				"ex and all: a stream, a constant or a definition that is an "
				"operator is not supported yet");
	}

	tref rec_term(tref n) {
		const auto& t = tau::get(n);
		if (entry* e = applied(n); e) return value_of(n, *e);
		const auto& c = t[0];
		if (c.is(tau::op_call)) return written(n, c.get());
		if (c.is(tau::op_comp))
			return bf(tau::get(tau::bf_neg, rec_term(bf(c.first()))));
		if (c.is(tau::variable)) {
			const entry* e = lookup(name_of(c.get()));
			if (e && !e->kind.empty()) fail("the operator " + e->name + " stands "
				"where an element does. An operator is applied, as in " + e->name
				+ "(x)");
			else refuse_type(annotation(c.get()));
			return n;
		}
		if (c.is(tau::bf_fall) || c.is(tau::bf_fex)) {
			const std::string x = name_of(c.first());
			// the name of a value stands outside the term
			if (tref y = tau::get(c.second()).find_top([&](tref y) {
				return (tau::get(y).is(tau::op_call) || applied(y))
					&& mentions(y, x); }); y) fail("the variable " + x + " of "
				+ (c.is(tau::bf_fall) ? "fall" : "fex") + " stands in the "
				"argument of an operator, in " + text(y) + ", which is not "
				"supported yet");
			scope.push_back({ .name = x });
			trefs ch;
			for (tref y : c.children()) ch.push_back(rec(y));
			scope.pop_back();
			return rebuilt(n, { rebuilt(c.get(), ch) });
		}
		trefs ch;
		for (tref y : c.children()) ch.push_back(rec(y));
		return rebuilt(n, { rebuilt(c.get(), ch) });
	}

	/// The quantifier @p n, over an operator or not.
	tref quantifier(tref n) {
		if (!as_written) if (tref m = axioms<node>(n).run(); m) {
			// In m the sentences about all elements are gone, and with them
			// what they say of types. So n stands beside m as it was written,
			// where it says nothing, until the types are known
			// (without_typing).
			const size_t from = values.size();
			as_written = true;
			tref w = quantifier(n);
			as_written = false;
			if (!tau::get(w).is(tau::wff)) w = tau::get(tau::wff, w);
			w = make(tau::wff_or, with_all_values(w, from), tau::_T());
			return make(tau::wff_and, w, rec(m));
		}
		const auto& t = tau::get(n);
		entry e{ .name = name_of(t.first()) };
		tref type = annotation(t.first());
		const bool is_operator = type && base::is_operator_type(type);
		if (is_operator) {
			e.kind = tau::get(type).get_string();
			const trefs algebras = base::algebras_of(type);
			if (!algebras.empty()) {
				e.domain = this->shape_of(e.name, algebras[0]);
				e.range = this->shape_of(e.name, algebras[1]);
			}
			check_declaration(e);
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
		body = with_values(body, from, [&](const value& x) {
			return mentions(x.says, o.name); });
		if (!is_operator) return rebuilt(n, { t.first(), body });
		// there is an operator between any two algebras: one that is not
		// applied says nothing
		if (!o.used) return body;
		auto [bound, says] = bound_by(o);
		if (says) body = t.is(tau::wff_ex) ? make(tau::wff_and, says, body)
			: make(tau::wff_imply, says, body);
		for (size_t i = bound.size(); i-- > 1; )
			body = make(t.get_type(), bound[i], body);
		return bound.empty() ? body : rebuilt(n, { bound[0], body });
	}

	static bool is_connective(tref n) {
		switch (tau::get(n).get_type()) {
		case tau::wff: case tau::wff_and: case tau::wff_or: case tau::wff_neg:
		case tau::wff_imply: case tau::wff_rimply: case tau::wff_equiv:
		case tau::wff_xor: case tau::wff_conditional: return true;
		default: return false;
		}
	}
	tref rec(tref n) {
		const auto& t = tau::get(n);
		if (!t.has_child()) return n;
		if (t.is(tau::bf)) return rec_term(n);
		if (t.is(tau::wff)) {
			const size_t from = values.size();
			tref r = rec_in(n);
			// the body in place of a quantifier that said nothing
			if (tau::get(r).child_is(tau::wff)) r = tau::get(r).first();
			return with_values(r, from, [](const value& v) { return v.here; });
		}
		return rec_in(n);
	}
	tref rec_in(tref n) {
		const auto& t = tau::get(n);
		if (t.is(tau::wff_ex) || t.is(tau::wff_all)) return quantifier(n);
		if (t.is(tau::rec_relation) && !in_definition) {
			in_definition = true;
			tref r = rec_in(n);
			in_definition = false;
			return r;
		}
		// a body that is one call is a term or a formula: which, the types say
		if (t.is(tau::rec_relation) && (tau::get(t.second()).is(tau::bf)
			|| tau::get(t.second()).is(tau::ref)))
		{
			if (t[0].find_top(is<node, tau::offsets>) && applies(t.second()))
				fail("an operator in the definition of a recurrence is not "
					"supported yet, in " + text(n));
			in_function = true;
			tref head = rec(t.first()), body = rec(t.second());
			in_function = false;
			return rebuilt(n, { head, body });
		}
		if (t.is(tau::type)) refuse_type(n);
		const std::string around = over_time;
		if (t.is(tau::ref) && t.child_is(tau::sym) && over_time.empty()
			&& applies(n))
		{
			const std::string name = t[0].get_string();
			if (std::set<std::string> seen; !lookup(name)
				&& has_temporal(name, seen)) over_time = name;
		}
		trefs ch;
		const size_t from = values.size();
		for (tref c : t.children()) {
			tref x = rec(c);
			// the value at each step, or for the whole statement
			if (tau::get(x).is(tau::wff) && !is_connective(n))
				x = with_all_values(x, from);
			ch.push_back(x);
		}
		over_time = around;
		return rebuilt(n, ch);
	}
};

} // namespace detail

namespace detail {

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
			&& detail::operator_syntax<node>::is_operator_type(x));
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
	for (tref d : tau::get(n).select_all(is<node, tau::rec_relation>))
		if (tref s = tau::get(d)[0].find_top(is<node, tau::sym>); s)
			l.bodies.emplace(tau::get(s).get_string(), tau::get(d).second());
	tref out = l.rec(n);
	if (tau::get(out).is(tau::wff)) out = l.with_all_values(out, 0);
	if (!l.values.empty())
		l.fail("an operator is applied in a term outside all formulas");
	if (l.error) return r.with_error(code::type_error, *l.error);
	return r.with_value(out);
}

} // namespace idni::tau_lang::second_order

#endif // __IDNI__TAU__SECOND_ORDER__SO_LINK_OPERATORS_TMPL_H__
