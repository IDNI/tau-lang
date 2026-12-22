// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file so_link.tmpl.h
 * @brief Template implementations for so_link.h.
 */

#ifndef __IDNI__TAU__SECOND_ORDER__SO_LINK_TMPL_H__
#define __IDNI__TAU__SECOND_ORDER__SO_LINK_TMPL_H__
#include "so_link.h"

#include <algorithm>
#include <functional>

namespace idni::tau_lang::second_order {

template <NodeType node>
bool is_application(tref n) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	return t.is(tau::ref) && t.has_child() && t[0].is(tau::sym)
		&& is_application_name(t[0].get_string());
}

template <NodeType node>
trefs call_arguments(tref n) {
	using tau = tree<node>;
	trefs out;
	for (tref c : tau::get(n).children())
		if (tau::get(c).is(tau::ref_args))
			for (tref a : tau::get(c).children())
				out.push_back(tau::get(a).first());
	return out;
}

template <NodeType node>
tref applied_variable(tref n) {
	using tau = tree<node>;
	const trefs args = call_arguments<node>(n);
	if (args.empty()) return nullptr;
	const auto& f = tau::get(args[0]);
	return f.is(tau::bf) && f.child_is(tau::variable) ? f.first() : nullptr;
}

template <NodeType node>
bool has_application(tref n) {
	return n && tree<node>::get(n).find_top(is_application<node>) != nullptr;
}

template <NodeType node>
trefs free_functions(tref n) {
	using tau = tree<node>;
	auto name = [](tref x) -> std::string {
		const auto& t = tau::get(x);
		return t.is(tau::variable) && t.has_child() && t[0].is(tau::var_name)
			? t[0].get_string() : std::string();
	};
	trefs out;
	std::vector<std::string> bound;
	std::function<void(tref)> read = [&](tref x) {
		const auto& t = tau::get(x);
		if (is_application<node>(x)) {
			tref f = applied_variable<node>(x);
			if (f && !name(f).empty()
				&& std::ranges::find(bound, name(f)) == bound.end())
					out.push_back(f);
		}
		const bool binds = t.is(tau::wff_ex) || t.is(tau::wff_all)
			|| t.is(tau::bf_fex) || t.is(tau::bf_fall);
		if (binds) bound.push_back(name(t.first()));
		for (tref c : t.children()) read(c);
		if (binds) bound.pop_back();
	};
	read(n);
	return out;
}

template <NodeType node>
std::string unknown_algebra(tref v) {
	using tau = tree<node>;
	const auto& t = tau::get(v);
	const std::string f = t.has_child() && t[0].is(tau::var_name)
		? t[0].get_string() : t.to_str();
	return "the algebra of the function " + f + " is not known: write it, as in "
		+ f + ":bf[1]<sbf>";
}

template <NodeType node>
tref build_application(const std::string& name, const trefs& args, size_t type) {
	using tau = tree<node>;
	return tau::get_typed(tau::bf, tau::get_typed(tau::bf_ref,
		tau::build_ref(name, args), type), type);
}

namespace detail {

template <NodeType node>
struct linker {
	using tau = tree<node>;
	using dims_t = std::vector<size_t>; // bf[k]<bf[m]<B>>: k, m; 0 unknown

	/// What a name stands for in the scope being read.
	struct entry {
		std::string name;
		bool fn = false;
		std::string apply{};   // the reserved name of its applications
		bool letters = false;  // an sbf, applied by its letters x1, x2, ...
		dims_t dims{};
		size_t binder = 0;     // the binder's number in the order of the walk
		bool annotated = false;// an element with a type of its own
		tref typed = nullptr;  // the type of a function solve is asked for
	};
	std::vector<entry> scope;
	// what the atoms say about names bound without a type: binder -> dims
	std::map<size_t, dims_t> found;
	std::map<std::string, dims_t> found_free;
	bool changed = false;
	std::optional<std::string> error;
	size_t binders = 0, tuples = 0;

	void fail(const std::string& what) { if (!error) error = what; }

	const entry* lookup(const std::string& name) const {
		for (auto it = scope.rbegin(); it != scope.rend(); ++it)
			if (it->name == name) return &*it;
		return nullptr;
	}
	/// The name of a plain variable, or "" for a stream or a constant.
	static std::string name_of(tref v) {
		const auto& t = tau::get(v);
		if (!t.is(tau::variable) || !t.has_child() || !t[0].is(tau::var_name))
			return "";
		return t[0].get_string();
	}
	/// The `type` node of an annotated variable, or nullptr.
	static tref annotation(tref v) {
		for (tref c : tau::get(v).children())
			if (tau::get(c).is(tau::typed) && tau::get(c).has_child())
				return tau::get(c).first();
		return nullptr;
	}
	static std::string text(tref n) { return truncate_for_message(TAU_TO_STR(n)); }
	static tref rebuilt(tref n, const trefs& ch) {
		const auto& t = tau::get(n);
		if (std::ranges::equal(t.get_children(), ch)) return n;
		return tau::get_raw(t.value, ch.data(), ch.size());
	}
	static bool is_atom(size_t nt) {
		switch (nt) {
		case tau::bf_eq: case tau::bf_neq: case tau::bf_lteq: case tau::bf_nlteq:
		case tau::bf_gt: case tau::bf_ngt: case tau::bf_gteq: case tau::bf_ngteq:
		case tau::bf_lt: case tau::bf_nlt: case tau::bf_interval: return true;
		default: return false;
		}
	}

	// --- types --------------------------------------------------------------------

	/// `bf...` read into dims and base (nullptr when none is written).
	static void read_bf(tref type, dims_t& dims, tref& base) {
		size_t n = 0;
		tref inner = nullptr;
		for (tref c : tau::get(type).children()) {
			const auto& t = tau::get(c);
			if (t.is(tau::subtype) && t.has_child()) n = t[0].get_num();
			else if (t.is(tau::type)) inner = c;
		}
		dims.push_back(n);
		if (inner && tau::get(inner).get_string() == "bf") read_bf(inner, dims, base);
		else base = inner;
	}
	/// A type as it is written, `bf[2]<bv[2]>`.
	static std::string type_text(tref type) {
		std::string s = tau::get(type).get_string();
		for (tref c : tau::get(type).children()) {
			const auto& t = tau::get(c);
			if (t.is(tau::subtype) && t.has_child())
				s += "[" + std::to_string(t[0].get_num()) + "]";
			else if (t.is(tau::type)) s += "<" + type_text(c) + ">";
		}
		return s;
	}
	static bool has_parameter(tref type) {
		for (tref c : tau::get(type).children())
			if (tau::get(c).is(tau::subtype)) return true;
		return false;
	}

	/// How many arguments `name(...)` is called with where @p name is not
	/// bound again; a second count is an error.
	void calls(tref n, const std::string& name, std::optional<size_t>& k) {
		trefs todo{ n };
		while (!todo.empty()) {
			tref x = todo.back();
			todo.pop_back();
			const auto& t = tau::get(x);
			if ((t.is(tau::wff_ex) || t.is(tau::wff_all) || t.is(tau::bf_fex)
				|| t.is(tau::bf_fall)) && name_of(t.first()) == name) continue;
			if (t.is(tau::bf_ref) && is_plain_call(t.first())
				&& tau::get(t.first())[0].get_string() == name)
			{
				const size_t a = call_arguments<node>(t.first()).size();
				if (k && *k != a) fail(name + " is applied to "
					+ std::to_string(*k) + " and to " + std::to_string(a)
					+ " arguments");
				k = a;
			}
			for (tref c : t.children()) todo.push_back(c);
		}
	}
	/// A call without an index and without a fallback.
	static bool is_plain_call(tref n) {
		const auto& t = tau::get(n);
		if (!t.is(tau::ref) || !t.has_child() || !t[0].is(tau::sym)) return false;
		for (tref c : t.children())
			if (tau::get(c).is(tau::offsets) || tau::get(c).is(tau::fp_fallback))
				return false;
		return true;
	}

	/// Reads the variable @p v, bound over @p body, as a function when it is
	/// one, and returns it with the type of its base algebra.
	tref enter(tref v, tref body, entry& e) {
		tref type = annotation(v);
		const std::string tname = type ? tau::get(type).get_string() : "";
		const bool sbf = tname == "sbf";
		std::optional<size_t> k;
		calls(body, e.name, k);
		dims_t dims;
		tref base = nullptr;
		if (tname == "bf") read_bf(type, dims, base);
		else if (sbf && has_parameter(type)) {
			tref none = nullptr;
			read_bf(type, dims, none);
		} else if (type && !sbf) { e.annotated = true; return v; }
		else if (sbf) {
			if (!k) { e.annotated = true; return v; }
			dims = { *k };
			e.letters = true;
		}
		else if (auto it = found.find(e.binder); it != found.end())
			dims = it->second;
		else if (k) dims = { *k };
		else { e.annotated = type != nullptr; return v; }
		if (dims[0] == 0 && k) dims[0] = *k;
		if (dims[0] == 0)
			if (auto it = found.find(e.binder); it != found.end()
				&& it->second.size() == dims.size()) dims = it->second;
		if (std::ranges::find(dims, size_t(0)) != dims.end()) {
			fail(k && *k == 0 ? e.name + "() has no arguments: write the element "
				+ e.name
				: "the number of arguments of " + e.name + " is not known: write "
				+ (dims.size() > 1 ? "it for each level, as in bf[1]<bf[1]<sbf>>"
					: "it, as in " + e.name + ":bf[2]"));
			dims.assign(dims.size(), 1);
		}
		if (k && *k != dims[0]) fail(e.name + " takes " + std::to_string(dims[0])
			+ " argument(s), but is applied to " + std::to_string(*k));
		if (points(dims) > max_arguments) {
			fail(e.name + " takes " + std::to_string(points(dims))
				+ " arguments in all: a function has at most "
				+ std::to_string(max_arguments) + ", since it is given by its "
				"values at the 2^n tuples of 0 and 1");
			dims.assign(1, 1);
		}
		e.fn = true;
		e.dims = std::move(dims);
		e.apply = e.letters ? apply_letters : sbf ? apply_sbf : apply_bf;
		if (tau::get(body).find_top(is_temporal_quantifier<node>))
			fail("the quantifier over the function " + e.name + " holds a "
				"temporal operator: one function for all time steps is not "
				"supported yet. A function chosen at each step is written "
				"under the operator, as in always (ex " + e.name + " ...)");
		// the variable keeps the type of its base algebra
		if (sbf) base = tau::get(node(tau::type, dict("sbf")));
		trefs ch{ tau::get(v).first() };
		if (base) ch.push_back(tau::get(tau::typed, base));
		return tau::get_raw(tau::get(v).value, ch.data(), ch.size());
	}

	// --- terms ---------------------------------------------------------------------

	static size_t points(const dims_t& d) {
		size_t n = 0;
		for (size_t k : d) n += k;
		return n;
	}
	static std::string shape(const dims_t& d) {
		std::string s, close;
		for (size_t i = 0; i < d.size(); ++i) {
			s += (i ? "<" : "") + std::string("bf[") + std::to_string(d[i]) + "]";
			if (i) close += ">";
		}
		return s + close;
	}
	const entry* applied(const auto& ref_node) {
		if (!ref_node.is(tau::bf_ref) || !is_plain_call(ref_node.first()))
			return nullptr;
		const entry* e = lookup(tau::get(ref_node.first())[0].get_string());
		return e && e->fn ? e : nullptr;
	}

	/// The function type the term t has where a function stands in it outside
	/// all arguments; empty for a term over elements.
	dims_t type_of(tref t) {
		const auto& b = tau::get(t);
		if (!b.is(tau::bf) || !b.has_child()) return {};
		const auto& c = b[0];
		if (c.is(tau::variable)) {
			const entry* e = lookup(name_of(c.get()));
			return e && e->fn && !e->letters ? e->dims : dims_t{};
		}
		if (c.is(tau::bf_ref)) {
			const entry* e = applied(c);
			return e ? dims_t(e->dims.begin() + 1, e->dims.end()) : dims_t{};
		}
		dims_t out;
		for (tref x : c.children()) {
			dims_t d = type_of(x);
			if (d.empty()) continue;
			if (!out.empty() && out != d) fail("functions of different types, "
				+ shape(out) + " and " + shape(d) + ", in " + text(t));
			out = std::move(d);
		}
		return out;
	}

	/// @p typed is the type written after the call, or nullptr.
	static tref apply(const std::string& name, const trefs& args,
		tref typed = nullptr)
	{
		trefs ch{ tau::build_sym(name), tau::build_ref_args(args) };
		if (typed) ch.push_back(typed);
		return tau::get(tau::bf, tau::get(tau::bf_ref, tau::get(tau::ref, ch)));
	}
	/// The function @p e as the first argument of its applications.
	static tref function_term(const entry& e) {
		trefs ch{ tau::build_var_name(e.name) };
		if (e.typed) ch.push_back(e.typed);
		return tau::get(tau::bf, tau::get(tau::variable, ch));
	}

	/// The term t at the point @p z, for a term of function type @p d; both
	/// are empty for a term over elements.
	tref at(tref t, const dims_t& d, const trefs& z) {
		const auto& b = tau::get(t);
		if (!b.is(tau::bf) || !b.has_child()) return rec(t);
		const auto& c = b[0];
		if (c.is(tau::variable)) return variable_at(t, c.get(), d, z);
		if (c.is(tau::ba_constant)) {
			if (d.empty()) return t;
			trefs args{ t };
			args.insert(args.end(), z.begin(), z.end());
			return apply(apply_bf, args);
		}
		if (c.is(tau::bf_ref)) {
			const entry* e = applied(c);
			if (!e) return rebuilt(t, { rec(c.get()) });
			const entry f = *e;
			const dims_t inner(f.dims.begin() + 1, f.dims.end());
			if (inner != d) {
				fail(d.empty()
					? f.name + "(...) is a function of type " + shape(inner)
						+ ", not an element, in " + text(t)
					: text(t) + " is " + (inner.empty() ? "an element"
						: "of type " + shape(inner)) + ", compared with a "
						"function of type " + shape(d));
				return t;
			}
			const trefs given = call_arguments<node>(c.first());
			trefs args{ function_term(f) };
			for (tref a : given) {
				const dims_t got = type_of(a);
				if (!got.empty() && got != inner) {
					fail("an argument of " + f.name + " is a function of type "
						+ shape(got) + ", not "
						+ (inner.empty() ? "an element" : shape(inner))
						+ ", in " + text(t));
					return t;
				}
				args.push_back(at(a, inner, z));
			}
			args.insert(args.end(), z.begin(), z.end());
			tref typed = nullptr;
			for (tref x : tau::get(c.first()).children())
				if (tau::get(x).is(tau::typed)) typed = x;
			return apply(f.apply, args, typed);
		}
		const bool binds = c.is(tau::bf_fall) || c.is(tau::bf_fex);
		if (binds) scope.push_back({ .name = name_of(c.first()),
			.annotated = true });
		trefs ch;
		for (tref x : c.children())
			ch.push_back(tau::get(x).is(tau::bf) ? at(x, d, z) : x);
		if (binds) scope.pop_back();
		return rebuilt(t, { rebuilt(c.get(), ch) });
	}
	tref variable_at(tref t, tref v, const dims_t& d, const trefs& z) {
		const std::string name = name_of(v);
		const entry* e = name.empty() ? nullptr : lookup(name);
		if (e && e->letters && d.empty()) {
			// an element of sbf is its value at its own letters
			trefs args{ function_term(*e) };
			for (size_t i = 1; i <= e->dims[0]; ++i)
				args.push_back(tau::get(tau::bf, tau::get(tau::ba_constant,
					tau::get(tau::source, "x" + std::to_string(i)),
					tau::get(tau::typed, tau::get(node(tau::type, dict("sbf")))))));
			return apply(e->apply, args);
		}
		if (e && e->fn && !e->letters) {
			if (e->dims != d) {
				fail(d.empty() ? "the function " + name + " stands where an "
						"element does. A function is applied, as in " + name
						+ "(0), or compared with a function; it cannot be "
						"passed to a definition yet"
					: name + " is of type " + shape(e->dims) + ", not " + shape(d));
				return t;
			}
			trefs args{ function_term(*e) };
			args.insert(args.end(), z.begin(), z.end());
			return apply(e->apply, args);
		}
		if (d.empty()) return t;
		// compared with a function: a name without a type is one as well
		if (name.empty() || annotation(v) || (e && (e->annotated || e->letters))) {
			fail(text(v) + " is an element, compared with a function of type "
				+ shape(d));
			return t;
		}
		if (e) { if (found.try_emplace(e->binder, d).second) changed = true; }
		else if (found_free.try_emplace(name, d).second) changed = true;
		return t;
	}

	// --- formulas ---------------------------------------------------------------------

	tref atom(tref w, tref a) {
		const auto& t = tau::get(a);
		dims_t d;
		for (tref x : t.children()) {
			const dims_t dx = type_of(x);
			if (dx.empty()) continue;
			if (!d.empty() && d != dx) fail("functions of different types, "
				+ shape(d) + " and " + shape(dx) + ", in " + text(w));
			d = dx;
		}
		trefs z, zv;
		for (size_t i = 0; i < points(d); ++i) {
			tref v = tau::get(tau::variable, tau::build_var_name(
				"z@" + std::to_string(++tuples)));
			zv.push_back(v);
			z.push_back(tau::get(tau::bf, v));
		}
		trefs ch;
		for (tref x : t.children()) ch.push_back(at(x, d, z));
		if (d.empty()) return rebuilt(w, { rebuilt(a, ch) });
		auto make = [&](size_t nt, bool all) {
			tref r = tau::get(tau::wff, tau::get(node(nt), ch));
			for (size_t i = zv.size(); i-- > 0; )
				r = tau::get(tau::wff, tau::get(
					all ? tau::wff_all : tau::wff_ex, zv[i], r));
			return r;
		};
		// a comparison holds of functions when it holds at every argument, and
		// its negation when it fails at one
		switch (t.get_type()) {
		case tau::bf_neq: return make(tau::bf_neq, false);
		case tau::bf_nlteq: return make(tau::bf_nlteq, false);
		case tau::bf_ngteq: return make(tau::bf_ngteq, false);
		case tau::bf_nlt: return make(tau::bf_nlt, false);
		case tau::bf_ngt: return make(tau::bf_ngt, false);
		default: return make(t.get_type(), true);
		}
	}
	tref rec(tref n) {
		const auto& t = tau::get(n);
		if (t.is(tau::bf)) return at(n, {}, {});
		if (t.is(tau::wff) && t.has_child() && is_atom(t[0].get_type()))
			return atom(n, t.first());
		if (t.is(tau::wff_ex) || t.is(tau::wff_all)) {
			entry e;
			e.name = name_of(t.first());
			e.binder = ++binders;
			tref v = e.name.empty() ? t.first() : enter(t.first(), t.second(), e);
			scope.push_back(std::move(e));
			tref body = rec(t.second());
			scope.pop_back();
			return rebuilt(n, { v, body });
		}
		if (t.is(tau::solve_cmd)) {
			const size_t outside = scope.size();
			trefs ch;
			for (tref c : t.children()) ch.push_back(asked(c));
			scope.resize(outside);
			return rebuilt(n, ch);
		}
		if (t.is(tau::type) && t.get_string() == "bf") fail("the type "
			+ type_text(n) + " is for the functions of ex and all: a stream, a "
			"definition or a declared type over functions is not supported yet");
		if (!t.has_child()) return n;
		trefs ch;
		for (tref c : t.children()) ch.push_back(rec(c));
		return rebuilt(n, ch);
	}

	/// The argument of solve: the functions `ex` binds at its front are what
	/// is asked for, so they stay free, under the names written.
	tref asked(tref n) {
		const auto& t = tau::get(n);
		if (!t.is(tau::wff) || !t.child_is(tau::wff_ex)) return rec(n);
		entry e;
		e.name = name_of(t[0].first());
		if (e.name.empty()) return rec(n);
		e.binder = ++binders;
		tref v = enter(t[0].first(), t[0].second(), e);
		if (!e.fn) { --binders; return rec(n); }
		for (tref c : tau::get(v).children())
			if (tau::get(c).is(tau::typed)) e.typed = c;
		scope.push_back(std::move(e));
		return asked(t[0].second());
	}

	/// Does @p n use a function at all? Cheap, for the formulas that do not.
	static bool concerns(tref n) {
		bool call = false, quant = false;
		return tau::get(n).find_top([&](tref x) {
			const auto& t = tau::get(x);
			if (t.is(tau::type)) return t.get_string() == "bf"
				|| (t.get_string() == "sbf" && has_parameter(x));
			if (t.is(tau::bf_ref)) call = true;
			else if (t.is(tau::wff_ex) || t.is(tau::wff_all)) quant = true;
			return call && quant;
		}) != nullptr;
	}
};

} // namespace detail

template <NodeType node>
result<tref> link_functions(tref n, bool asked) {
	using linker = detail::linker<node>;
	result<tref> r;
	if (!n || !linker::concerns(n)) return r.with_value(n);
	linker l;
	tref out = n;
	// a name without a type can turn out to be a function by an atom, which
	// then says the same of another name: read again until nothing is new
	do {
		l.changed = false;
		l.error.reset();
		l.scope.clear();
		l.binders = l.tuples = 0;
		out = asked ? l.asked(n) : l.rec(n);
	} while (l.changed);
	if (l.error) {
		r.error(code::type_error, *l.error);
		return r;
	}
	if (!l.found_free.empty()) {
		r.error(code::type_error, l.found_free.begin()->first + " is compared "
			"with a function but is not bound by ex or all");
		return r;
	}
	return r.with_value(out);
}

} // namespace idni::tau_lang::second_order

#endif // __IDNI__TAU__SECOND_ORDER__SO_LINK_TMPL_H__
