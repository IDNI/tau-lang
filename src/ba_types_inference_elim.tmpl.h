// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Functions eliminated into formulas (included by ba_types_inference.tmpl.h).
//
// Arithmetic has a meaning only inside an atom, where the width rule types
// it. So a function whose body does arithmetic under `overflow off` is not
// a rewrite rule with one type: it is eliminated before the atoms are
// typed. Its meaning is the predicate F(x, r) that its body gives the
// result r: for a body that is a term t, F is `r = t`. A call f(a) inside
// the atom A is replaced, at that atom (inside any negation around it), by
//
//     OR over the paths p of F:  cond_p(a) && OR over t in leaves_p: A[t(a)]
//
// where the paths come from a decision diagram over the conditions of F
// (one path with condition T and one leaf for a body that is a term). So
// `f(x) := x + 1. sat f(a:bv[8]) = b` types the atom `a + 1 = b`, and an
// atom that holds a division by zero is false as a whole, its negation
// true, exactly as when the body is written in place.
//
// The type of a call is the type of r in r = body(a): the leaves are typed
// in the atom by the rule in force there, and every leaf, a declared
// result type and a typed parameter are tied together by tautologies
// `(s = u || s != u)` that only carry types (their division-free form, so
// they cannot be false).
//
// The direct form substitutes the arguments for the parameters. The graph
// form names an argument instead, `ex p (p = arg && A[...p...])`, when the
// argument is not a variable or a constant and its parameter occurs more
// than once in F (substituting it would duplicate it).

#ifndef __IDNI__TAU__BA_TYPES_INFERENCE_ELIM_TMPL_H__
#define __IDNI__TAU__BA_TYPES_INFERENCE_ELIM_TMPL_H__

#include "definitions.h"

namespace idni::tau_lang {

// Types the formula @p w under the mode @p off (forward declaration; it is
// defined after infer_ba_types_region). With @p complete, a term whose
// width is still undetermined is an error; without, it is left untyped and
// @p pending counts it. Returns nullptr on a type error, reported to
// @p diagnostics.
template <NodeType node>
tref elim_type_formula(tref w, bool off, bool complete, size_t& pending,
	report* diagnostics);

// Whether @p d is a stored eliminated function (defined below).
template <NodeType node>
bool elim_is_stored(tref d);

/// One definition of a function eliminated at its calls.
template <NodeType node>
struct elim_def {
	tref def = nullptr;      ///< the rec_relation as written
	bool eliminated = true;  ///< false: a rewrite rule of the same family
	bool off = false;        ///< defined under `overflow off`
	bool arith = false;      ///< its body holds untyped arithmetic
	size_t result_type = 0;  ///< known result type, 0 when per call
	/// The place of its definition in the line typed (the index of its
	/// command); -1 for a stored definition, which is in force before the
	/// line.
	long pos = -1;
};

/// The functions eliminated at their calls, for one inference.
template <NodeType node>
struct elim_table {
	std::vector<elim_def<node>> defs;
	std::set<off_signature> sigs;
	bool has(const off_signature& s) const { return sigs.contains(s); }
	/// Whether a call of signature @p s is one of these functions: also
	/// a call without an offset of an indexed one (a fixed point).
	bool calls(const off_signature& s) const {
		if (sigs.contains(s)) return true;
		return std::get<1>(s) == 0 && sigs.contains(
			{ std::get<0>(s), 1, std::get<2>(s) });
	}
	/// The predicates defined, which a function body cannot be.
	std::set<off_signature> predicates;
	/// The function definitions seen that are rewrite rules: members of a
	/// family when it is eliminated later.
	std::vector<tref> rules;
};

// The functions an inference in progress has seen defined: a nested parse
// (a tau constant) sees those of the line it sits in.
template <NodeType node>
std::vector<elim_def<node>>& elim_pending() {
	static std::vector<elim_def<node>> p;
	return p;
}

// While one command of a line is eliminated: a nested inference (a tau
// constant of the command) sees, of the definitions of the line (those from
// @p mark on), only the ones written before the command (pos < @p place).
// What enclosing inferences added before @p mark stays.
// Whether the stored eliminated functions are out of force for a nested
// inference: a `reset` comes before the command on its line.
template <NodeType node>
bool& elim_stored_hidden() {
	static bool hidden = false;
	return hidden;
}

template <NodeType node>
struct elim_pending_scope {
	std::vector<elim_def<node>> saved;
	bool saved_hidden;
	// @p floor: a `reset` before the command (what was written before it
	// and what was stored are not in force), or LONG_MIN
	elim_pending_scope(size_t mark, long place,
		long floor = std::numeric_limits<long>::min())
		: saved(elim_pending<node>()), saved_hidden(elim_stored_hidden<node>())
	{
		auto& p = elim_pending<node>();
		std::vector<elim_def<node>> in_force;
		for (size_t i = 0; i < p.size(); ++i)
			if (i < mark || (p[i].pos < place && p[i].pos >= floor))
				in_force.push_back(p[i]);
		p = std::move(in_force);
		if (floor != std::numeric_limits<long>::min())
			elim_stored_hidden<node>() = true;
	}
	~elim_pending_scope() {
		elim_pending<node>() = std::move(saved);
		elim_stored_hidden<node>() = saved_hidden;
	}
	elim_pending_scope(const elim_pending_scope&) = delete;
	elim_pending_scope& operator=(const elim_pending_scope&) = delete;
};

// The tau constants of @p n parsed now. Typing parses a constant while it
// types the whole line, where the place of its command is not known; here,
// inside elim_pending_scope, the nested inference sees the definitions in
// force at the command. A constant that does not parse there is reported
// as typing reports it, and nullptr is returned: left to typing, it would
// be parsed again with every definition of the line.
//
// A constant written without a type is one of tau, a formula, when its
// source calls a function of @p calls_eliminated (a function eliminated
// into formulas): no constant of another algebra calls one. It is fixed at
// the command when it parses there; when it does not, it is left to be
// typed where it is used, as devel types a constant written without a type
// (and as on a line where the function is not known yet).
template <NodeType node>
tref elim_parse_tau_constants(tref n, report* diagnostics,
	const std::set<std::string>& calls_eliminated = {})
{
	using tau = tree<node>;
	std::map<tref, tref> memo;
	bool failed = false;
	auto calls_one = [&](const std::string& src) {
		for (const auto& f : calls_eliminated)
			for (size_t p = src.find(f); p != std::string::npos;
				p = src.find(f, p + 1))
			{
				const bool start = p == 0 || !(std::isalnum(
					static_cast<unsigned char>(src[p - 1])) || src[p - 1] == '_');
				size_t q = p + f.size();
				while (q < src.size() && (src[q] == ' ' || src[q] == '['))
					if (src[q++] == '[')
						while (q < src.size() && src[q] != ']') ++q;
				if (start && q < src.size() && src[q] == '(') return true;
			}
		return false;
	};
	std::function<tref(tref)> go = [&](tref t) -> tref {
		if (failed) return t;
		if (auto it = memo.find(t); it != memo.end()) return it->second;
		const auto& x = tau::get(t);
		tref r = t;
		if (x.is(tau::ba_constant)) {
			size_t type = get_effective_ba_type<node>(t);
			bool guessed = false;
			if (x.data() == 0 && (!type || is_untyped<node>(type))
				&& !calls_eliminated.empty()
				&& calls_one(std::string(dict(
					x.first_tree().get_string_id()))))
				type = tau_type_id<node>(), guessed = true;
			if (x.data() == 0 && type && is_tau_type<node>(type)) {
				auto saved_hooks = tau::use_hooks;
				tau::use_hooks = true;
				auto parsed = tau::get_ba_constant_from_source(
					x.first_tree().get_string_id(), type);
				tau::use_hooks = saved_hooks;
				if (parsed.has_value() && parsed.value())
					r = update_tref<node>(parsed.value(), type);
				else if (guessed) r = t;
				else {
					failed = true;
					const std::string msg = "Unable to parse "
						+ off_str<node>(t) + " as a constant of type tau";
					auto detail = parse_detail(std::move(parsed));
					if (diagnostics) {
						diagnostics->error(code::parse_error, msg);
						if (detail) diagnostics->append(*detail);
					} else {
						LOG_ERROR << msg << "\n";
						if (detail && detail->has_error())
							LOG_ERROR << *detail;
					}
					return t;
				}
			}
		} else {
			trefs ch;
			bool changed = false;
			for (tref c : x.children()) {
				tref y = go(c);
				changed |= y != c;
				ch.push_back(y);
			}
			if (changed) r = tau::get(x.value, ch);
		}
		memo.emplace(t, r);
		return r;
	};
	tref r = go(n);
	return failed ? nullptr : r;
}

namespace elim_detail {

// The definition of a predicate (a rec_relation whose body is a formula)
// that the command @p c of a line is, or nullptr.
template <NodeType node>
tref predicate_of_command(tref c) {
	using tau = tree<node>;
	while (c && !tau::get(c).is(tau::rec_relation)) {
		if (tau::get(c).children_size() != 1) return nullptr;
		c = tau::get(c).first();
	}
	return c && tau::get(tau::get(c).child(1)).is(tau::wff) ? c : nullptr;
}

// The text of the definition @p d without its types, inferred or written:
// the same for the tree as written and for a copy rebuilt from it.
template <NodeType node>
std::string def_text(tref d) {
	using tau = tree<node>;
	auto u = [](tref x) { return tau::untype(x); };
	std::string str = tau::get(pre_order<node>(d).apply_unique(u)).to_str();
	for (size_t p; (p = str.find(":untyped")) != std::string::npos; )
		str.erase(p, 8);
	// the ids of quantifiers (`ex b1 y`), which a specification build may
	// number again, are not part of the text
	for (const std::string q : { "ex b", "all b" })
		for (size_t p = 0; (p = str.find(q, p)) != std::string::npos; ) {
			const size_t e = p + q.size();
			size_t f = e;
			while (f < str.size() && std::isdigit(
				static_cast<unsigned char>(str[f]))) ++f;
			if (f > e && f < str.size() && str[f] == ' ' && (p == 0
				|| !std::isalnum(static_cast<unsigned char>(str[p - 1]))))
				str.erase(e - 1, f - e + 2);
			else p = e;
		}
	return str;
}

// The key of a predicate stored as written: its head without types. The
// mode found when its line is checked waits by it until the predicate is
// stored (definitions::written_modes_pending), and is kept by it
// (definitions::written_modes): the text stored, and the text a
// specification reads, may differ from the one checked (quantifiers
// renumbered, constants folded), while the session stores one definition
// of a head.
template <NodeType node>
std::string head_key(tref d) {
	return def_text<node>(head_without_types<node>(
		tree<node>::get(d).first()));
}

// The mode of the definition of @p d when it is a predicate stored as
// written (definitions::written_modes), or nullopt.
// (by its head: the session stores one definition of a head, and the text
// a specification reads it with may differ from the stored one, folded)
template <NodeType node>
std::optional<bool> written_mode(tref d) {
	const auto& m = definitions<node>::instance().written_modes();
	if (m.empty()) return std::nullopt;
	if (auto it = m.find(head_key<node>(d)); it != m.end())
		return it->second;
	return std::nullopt;
}

template <NodeType node>
bool is_atom_nt(size_t nt) {
	using tau = tree<node>;
	switch (nt) {
	case tau::bf_eq: case tau::bf_neq: case tau::bf_lt: case tau::bf_nlt:
	case tau::bf_lteq: case tau::bf_nlteq: case tau::bf_gt: case tau::bf_ngt:
	case tau::bf_gteq: case tau::bf_ngteq: case tau::bf_interval:
	case tau::wff_ref:
		return true;
	default: return false;
	}
}

// The untyped arithmetic operator under @p t, or nullptr.
template <NodeType node>
tref untyped_arith(tref t) {
	using tau = tree<node>;
	return tau::get(t).find_top([](tref x) {
		const auto& xt = tau::get(x);
		return xt.get_ba_type() == 0 && off_detail::is_arith_nt(
			xt.get_type(), tau::bf_add, tau::bf_sub, tau::bf_mul,
			tau::bf_div, tau::bf_mod, tau::bf_shl, tau::bf_shr,
			tau::bf_add, tau::bf_add);
	});
}

// The name of the plain variable @p v (a `variable` or a `bf` holding
// one), or empty for anything else.
template <NodeType node>
std::string var_name_of(tref v) {
	using tau = tree<node>;
	if (!v) return {};
	if (tau::get(v).is(tau::bf) && tau::get(v).children_size() == 1)
		v = tau::get(v).first();
	const auto& t = tau::get(v);
	if (!t.is(tau::variable) || t.children_size() == 0) return {};
	const auto& c = t.first_tree();
	if (!c.is(tau::var_name)) return {};
	return c.get_string();
}

// Every variable name under @p t.
template <NodeType node>
void collect_names(tref t, std::set<std::string>& out) {
	using tau = tree<node>;
	for (tref v : tau::get(t).select_all(is<node, tau::var_name>))
		out.insert(tau::get(v).get_string());
}

// Whether @p b is a leaf term: a variable, a stream, a constant, 0 or 1.
template <NodeType node>
bool is_leaf(tref b) {
	using tau = tree<node>;
	if (!tau::get(b).is(tau::bf) || tau::get(b).children_size() != 1)
		return false;
	const auto& c = tau::get(b).first_tree();
	return c.is(tau::variable) || c.is(tau::ba_constant)
		|| c.is(tau::bf_t) || c.is(tau::bf_f);
}

// Whether every leaf of @p b is an untyped constant (it carries no type).
template <NodeType node>
bool type_free(tref b) {
	using tau = tree<node>;
	return !tau::get(b).find_top([](tref x) {
		const auto& t = tau::get(x);
		if (t.is(tau::variable) || t.is(tau::bf_ref) || t.is(tau::bf_cast))
			return true;
		if ((t.is(tau::ba_constant) || t.is(tau::bf_t) || t.is(tau::bf_f))
			&& get_effective_ba_type<node>(x) != 0
			&& !is_untyped<node>(get_effective_ba_type<node>(x)))
			return true;
		return false;
	});
}

// @p b with every division and remainder replaced by the operand whose
// width it has (`a / d` by a, `a % d` by d): the same types, no zero
// divisor, so a comparison of it cannot be false for lack of a value.
template <NodeType node>
tref strip_partial(tref b) {
	using tau = tree<node>;
	const auto& t = tau::get(b);
	if (t.is(tau::bf_div)) return strip_partial<node>(t.first());
	if (t.is(tau::bf_mod)) return strip_partial<node>(t.child(1));
	if (t.is(tau::bf) && t.children_size() == 1) {
		const auto& c = t.first_tree();
		if (c.is(tau::bf_div) || c.is(tau::bf_mod))
			return strip_partial<node>(c.is(tau::bf_div)
				? c.first() : c.child(1));
	}
	trefs ch;
	bool changed = false;
	for (tref c : t.children()) {
		tref s = strip_partial<node>(c);
		changed |= s != c;
		ch.push_back(s);
	}
	return changed ? tau::get(t.value, ch) : b;
}

// The nodes of @p t that can leave it without a value: its divisions and
// remainders (@p own_divisions), and its reads of a stream a step back
// (`x[t-k]`, no value before step k) or ahead (`x[t+k]`, no value past the
// end of a finite trace), with the reads of the bodies of the functions it
// calls that are rules (@p rules, and the stored ones), by name and
// transitively: a rule hides its reads in its body. The offsets of a call
// (`g[n-1]`) are indices, not reads.
/// The calls a definedness scan has followed: name, arity, offset (or
/// unknown_offset, or no_offset for a call without one).
using partial_seen = std::set<std::tuple<size_t, int_t, int64_t>>;
inline constexpr int64_t unknown_offset = std::numeric_limits<int64_t>::min();
inline constexpr int64_t no_offset = unknown_offset + 1;

// Whether the divisor @p dv is a constant other than 0, so that dividing by
// it always has a value.
template <NodeType node>
bool nonzero_constant(tref dv) {
	using tau = tree<node>;
	const auto& d = tau::get(dv);
	if (!d.is(tau::bf) || d.children_size() != 1) return false;
	const auto& c = d.first_tree();
	// the bare 1 of an algebra is its top, never 0
	if (c.is(tau::bf_t)) return true;
	if (!c.is(tau::ba_constant)) return false;
	// a constant not parsed yet (typing parses it) is not known
	if (c.get_ba_constant_id() == 0) return false;
	// decided by the constant's algebra; an undecided one is not known
	// to be nonzero
	auto z = node::ba::is_zero(c.get_ba_constant());
	return z.has_value() && !z.value();
}

template <NodeType node>
void partial_nodes(tref t, const std::vector<tref>* rules, bool own_divisions,
	partial_seen& seen, trefs& out,
	const std::map<std::string, int64_t>& env = {})
{
	using tau = tree<node>;
	using tt = typename tau::traverser;
	const auto& n = tau::get(t);
	if (n.is(tau::shift) || n.is(tau::fwd_shift)
		|| (own_divisions && (n.is(tau::bf_div) || n.is(tau::bf_mod))
			&& !nonzero_constant<node>(n.child(1))))
		out.push_back(t);
	if (n.is(tau::ref)) {
		// the definitions this call reaches: of its name and arity, and
		// of its offset when the offset is known (a numeral, or an index
		// variable bound by the definition being scanned)
		auto sig = get_function_signature<node>(t);
		auto value = [&](tref offs) -> int64_t {
			if (!offs) return no_offset;
			const auto& o = tau::get(offs);
			if (o.children_size() != 1) return unknown_offset;
			const auto& c = o.first_tree();
			if (c.children_size() != 1) return unknown_offset;
			const auto& x = c.first_tree();
			if (x.is(tau::integer)) return x.get_integer();
			std::string v;
			int64_t d = 0;
			if (x.is(tau::variable))
				v = elim_detail::var_name_of<node>(c.first());
			else if (x.is(tau::shift) || x.is(tau::fwd_shift)) {
				v = elim_detail::var_name_of<node>(x.first());
				d = static_cast<int64_t>(tau::get(x.child(1)).get_num());
				if (x.is(tau::shift)) d = -d;
			}
			auto it = env.find(v);
			return it == env.end() ? unknown_offset : it->second + d;
		};
		const int64_t k = value(tt(t) | tau::offsets | tt::ref);
		if (seen.insert({ std::get<0>(sig), std::get<2>(sig), k }).second
			&& !(k != no_offset && k != unknown_offset && k < 0))
		{
			std::vector<std::pair<tref, tref>> cands;
			auto add = [&](tref h, tref b) {
				tref hr = unwrap_to_ref<node>(h);
				if (!hr || tau::get(b).is(tau::wff)) return;
				auto hs = get_function_signature<node>(hr);
				if (std::get<0>(hs) == std::get<0>(sig)
					&& std::get<2>(hs) == std::get<2>(sig))
					cands.emplace_back(hr, b);
			};
			auto& defs = definitions<node>::instance();
			for (size_t i = 0; i < defs.size(); ++i) {
				auto [h, b] = defs[i];
				add(h->get(), b->get());
			}
			if (rules) for (tref d : *rules)
				add(tau::get(d).first(), tau::get(d).child(1));
			// the head offset of a candidate: its numeral, or its variable
			auto head = [&](tref hr, int64_t& num, std::string& var) {
				tref ho = tt(hr) | tau::offsets | tt::ref;
				if (!ho) return false;
				const auto& c = tau::get(ho).first_tree();
				if (c.children_size() != 1) return true;
				if (c.first_tree().is(tau::integer))
					num = c.first_tree().get_integer();
				else var = elim_detail::var_name_of<node>(c.first());
				return true;
			};
			bool exact = false;
			if (k != no_offset && k != unknown_offset)
				for (auto [hr, b] : cands) {
					int64_t num = unknown_offset; std::string var;
					if (head(hr, num, var) && num == k) exact = true;
				}
			for (auto [hr, b] : cands) {
				int64_t num = unknown_offset; std::string var;
				const bool indexed = head(hr, num, var);
				std::map<std::string, int64_t> benv;
				// a call without an offset (a function, or a fixed point
				// of a family) or with an unknown one may reach every
				// definition of the family
				if (k != no_offset && k != unknown_offset) {
					if (!indexed) continue;
					if (num != unknown_offset) { if (num != k) continue; }
					else if (exact) continue;
					else if (!var.empty()) benv[var] = k;
				}
				partial_nodes<node>(b, rules, false, seen, out, benv);
			}
		}
		for (tref c : n.children())
			if (!tau::get(c).is(tau::offsets))
				partial_nodes<node>(c, rules, own_divisions, seen, out, env);
		return;
	}
	for (tref c : n.children())
		partial_nodes<node>(c, rules, own_divisions, seen, out, env);
}

// Whether the term or atom @p t may have no value: it divides, reads a
// stream a step back or ahead, or calls a rule whose body does (@p rules).
template <NodeType node>
bool may_be_undefined(tref t, const std::vector<tref>* rules = nullptr) {
	elim_detail::partial_seen seen;
	trefs out;
	partial_nodes<node>(t, rules, true, seen, out);
	return !out.empty();
}

// The data of the T that marks a tie of types. The parser builds every
// T with data 0, so no written formula holds this node: a user cannot
// write a tie, and nothing the user writes is taken for one.
inline constexpr uint64_t tie_mark_data = 0x7e1e;

// The mark of a tie: a T that only type_link builds.
template <NodeType node>
tref tie_mark() {
	using tau = tree<node>;
	static htref m = tau::geth(tau::get(tau::wff,
		tau::get(node(tau::wff_t, tie_mark_data))));
	return m->get();
}

// The tie of types `T && (a = b || a != b)`: a tautology (a and b are
// division-free) that only carries the types of a and b to the width rule.
// The leading T is the mark (tie_mark), which no written formula holds, so
// that the tie is taken out of the formula after typing (elim_strip_ties)
// and a formula the user writes is never taken for one.
template <NodeType node>
tref type_link(tref a, tref b) {
	using tau = tree<node>;
	a = strip_partial<node>(a), b = strip_partial<node>(b);
	tref tie = tau::get(tau::wff, tau::get(tau::wff_or,
		tau::get(tau::wff, tau::get(tau::bf_eq, a, b)),
		tau::get(tau::wff, tau::get(tau::bf_neq, a, b))));
	return tau::get(tau::wff, tau::get(tau::wff_and, tie_mark<node>(), tie));
}

// Whether @p w (a wff or the node under it) is a tie made by type_link:
// it starts with the mark, which only type_link builds.
template <NodeType node>
bool is_type_link(tref w) {
	using tau = tree<node>;
	const auto* t = &tau::get(w);
	if (t->is(tau::wff) && t->children_size() == 1) t = &t->first_tree();
	if (!t->is(tau::wff_and) || t->children_size() != 2) return false;
	const auto& a = t->first_tree();
	if (!(a.is(tau::wff) && a.children_size() == 1
		&& a.first_tree().is(tau::wff_t)
		&& a.first_tree().value.data == tie_mark_data)) return false;
	const auto& o = tau::get(t->child(1));
	if (!(o.is(tau::wff) && o.children_size() == 1
		&& o.first_tree().is(tau::wff_or))) return false;
	const auto& l = o.first_tree().first_tree();
	const auto& r = tau::get(o.first_tree().child(1));
	return l.children_size() == 1 && r.children_size() == 1
		&& l.first_tree().is(tau::bf_eq) && r.first_tree().is(tau::bf_neq);
}

// @p t with the node at @p path (child indices from @p t) replaced by @p to.
template <NodeType node>
tref replace_at(tref t, const std::vector<size_t>& path, size_t i, tref to) {
	using tau = tree<node>;
	if (i == path.size()) return to;
	const auto& n = tau::get(t);
	trefs ch = n.get_children();
	ch[path[i]] = replace_at<node>(ch[path[i]], path, i + 1, to);
	return tau::get(n.value, ch);
}

// @p t with every occurrence of @p from replaced by @p to.
template <NodeType node>
tref replace_all(tref t, tref from, tref to) {
	using tau = tree<node>;
	if (t == from) return to;
	const auto& n = tau::get(t);
	trefs ch;
	bool changed = false;
	for (tref c : n.children()) {
		tref r = replace_all<node>(c, from, to);
		changed |= r != c;
		ch.push_back(r);
	}
	return changed ? tau::get(n.value, ch) : t;
}

// @p t with every variable name @p from renamed to @p to.
template <NodeType node>
tref rename(tref t, const std::string& from, const std::string& to) {
	using tau = tree<node>;
	const auto& n = tau::get(t);
	if (n.is(tau::var_name))
		return n.get_string() == from ? tau::get(tau::var_name, to) : t;
	trefs ch;
	bool changed = false;
	for (tref c : n.children()) {
		tref r = rename<node>(c, from, to);
		changed |= r != c;
		ch.push_back(r);
	}
	return changed ? tau::get(n.value, ch) : t;
}

// The positive form of a negated comparison, or 0.
template <NodeType node>
size_t positive_of(size_t nt) {
	using tau = tree<node>;
	switch (nt) {
	case tau::bf_neq:   return tau::bf_eq;
	case tau::bf_nlt:   return tau::bf_lt;
	case tau::bf_nlteq: return tau::bf_lteq;
	case tau::bf_ngt:   return tau::bf_gt;
	case tau::bf_ngteq: return tau::bf_gteq;
	default: return 0;
	}
}

// A propositional skeleton of a body formula: conditions are atoms, the
// leaves `r = t` are the result's values.
struct prop {
	enum kind_t { T, F, COND, LEAF, NOT, AND, OR } kind = T;
	size_t idx = 0;
	std::vector<prop> ch;
};

inline bool eval(const prop& p, const std::vector<bool>& conds,
	const std::vector<bool>& leaves)
{
	switch (p.kind) {
	case prop::T: return true;
	case prop::F: return false;
	case prop::COND: return conds[p.idx];
	case prop::LEAF: return leaves[p.idx];
	case prop::NOT: return !eval(p.ch[0], conds, leaves);
	case prop::AND:
		for (const auto& c : p.ch) if (!eval(c, conds, leaves)) return false;
		return true;
	case prop::OR:
		for (const auto& c : p.ch) if (eval(c, conds, leaves)) return true;
		return false;
	}
	return false;
}

// The first node under @p t that decides a width and is not typed yet: an
// arithmetic operator, min, max, or a cast of an untyped operand.
template <NodeType node>
tref untyped_width_op(tref t) {
	using tau = tree<node>;
	return tau::get(t).find_top([](tref x) {
		const auto& xt = tau::get(x);
		if (xt.is(tau::bf_cast))
			return xt.children_size() > 0 && tau::get(
				xt.child(xt.children_size() - 1)).get_ba_type() == 0;
		return xt.get_ba_type() == 0 && off_detail::is_arith_nt(
			xt.get_type(), tau::bf_add, tau::bf_sub, tau::bf_mul,
			tau::bf_div, tau::bf_mod, tau::bf_shl, tau::bf_shr,
			tau::bf_min, tau::bf_max);
	});
}

} // namespace elim_detail

/// One path of a body: the literals of its condition and its values.
template <NodeType node>
struct elim_path {
	std::vector<std::pair<tref, bool>> lits; // condition wff, polarity
	std::vector<tref> leaves;                // terms, in leaf order
};

/// The paths of a body formula, read off a reduced decision diagram over
/// its conditions.
template <NodeType node>
struct elim_paths {
	// the paths not known to be infeasible, in the order of the diagram;
	// a path may have no value, or several (in the order written)
	std::vector<elim_path<node>> paths;
	std::vector<tref> leaves;               // every distinct leaf
	std::optional<std::string> err;
};

// @p n without the ties of types (defined below).
template <NodeType node>
tref elim_strip_ties(tref n);

/// The condition of the path @p p as text, without the ties of types that
/// the elimination of a call in it brought in (they are not the user's).
template <NodeType node>
std::string elim_path_text(const elim_path<node>& p,
	const std::function<tref(tref)>& show = nullptr)
{
	std::string c;
	for (auto [w, pos] : p.lits) {
		if (!c.empty()) c += " && ";
		tref s = elim_strip_ties<node>(w);
		if (show) s = show(s);
		c += pos ? off_str<node>(s) : "!(" + off_str<node>(s) + ")";
	}
	return c.empty() ? std::string("T") : c;
}

/// The condition of the path @p p as a formula.
template <NodeType node>
tref elim_path_formula(const elim_path<node>& p) {
	using tau = tree<node>;
	trefs conj;
	for (auto [c, pos] : p.lits)
		conj.push_back(pos ? c : tau::build_wff_neg(c));
	return tau::build_wff_and(conj);
}

/// The definedness of the term @p t: every divisor in it is not 0 (under
/// `overflow off`, where a division by 0 has no value; @p off), and every
/// stream it reads k steps back is read at a step >= k (a read before step
/// 0 has no value, in both modes).
///
/// The reads are found through the bodies of the rules @p t calls (@p rules
/// and the stored ones). A read ahead (`x[t+k]`) has no value past the end
/// of a finite trace, which no formula of the language names: it is not
/// part of the condition (the engine decides it at the atom).
template <NodeType node>
tref elim_defined(tref t, bool off = true,
	const std::vector<tref>* rules = nullptr)
{
	using tau = tree<node>;
	trefs conj;
	elim_detail::partial_seen seen;
	trefs partial;
	elim_detail::partial_nodes<node>(t, rules, false, seen, partial);
	std::set<std::pair<std::string, uint64_t>> done;
	for (tref sh : partial) {
		const auto& n = tau::get(sh);
		if (!n.is(tau::shift)) continue;
		std::string v = elim_detail::var_name_of<node>(n.first());
		if (v.empty()) continue;
		const uint64_t k = tau::get(n.child(1)).get_num();
		if (!done.insert({ v, k }).second) continue;
		conj.push_back(build_wff_constraint<node>(tau::ctn_gteq,
			tau::get(tau::ctnvar, v), tau::get_num(k)));
	}
	if (!off) return tau::build_wff_and(conj);
	for (tref d : tau::get(t).select_all([](tref x) {
		return tau::get(x).is(tau::bf_div) || tau::get(x).is(tau::bf_mod);
	})) {
		tref dv = tau::get(d).child(1);
		// a constant divisor other than 0: always a value
		if (elim_detail::nonzero_constant<node>(dv)) continue;
		size_t ty = tau::get(dv).get_ba_type();
		tref z = ty && !is_untyped<node>(ty) ? _0<node>(ty)
			: tau::get(tau::bf, tau::get(tau::bf_f));
		conj.push_back(tau::get(tau::wff, tau::get(tau::bf_neq, dv, z)));
	}
	return tau::build_wff_and(conj);
}

/**
 * @brief The paths of the body formula @p f over the result variable named
 * @p r: conditions are its subformulas that do not mention r, leaves its
 * atoms `r = t`.
 */
template <NodeType node>
elim_paths<node> elim_reduce(tref f, const std::string& r,
	const std::vector<tref>* rules = nullptr)
{
	using tau = tree<node>;
	using namespace elim_detail;
	elim_paths<node> out;
	std::vector<tref> conds;
	std::map<tref, size_t> cond_ix;
	auto mentions_r = [&](tref t) {
		return tau::get(t).find_top([&](tref x) {
			return tau::get(x).is(tau::var_name)
				&& tau::get(x).get_string() == r;
		}) != nullptr;
	};
	std::function<prop(tref)> conv = [&](tref w) -> prop {
		const auto& t = tau::get(w);
		if (t.is(tau::wff) && t.children_size() == 1)
			return conv(t.first());
		const size_t nt = t.get_type();
		prop p;
		if (!mentions_r(w)) {
			if (nt == tau::wff_t) { p.kind = prop::T; return p; }
			if (nt == tau::wff_f) { p.kind = prop::F; return p; }
			// a tie of types made by type_link is true
			if (is_type_link<node>(w)) { p.kind = prop::T; return p; }
			// a Boolean combination with T or F in it (a call with no
			// value became F, a tie T) is read by its parts, so that the
			// constants fold away
			if ((nt == tau::wff_and || nt == tau::wff_or
				|| nt == tau::wff_neg) && t.find_top([](tref x) {
					return tau::get(x).is(tau::wff_t)
						|| tau::get(x).is(tau::wff_f); }))
				goto structural;
			// a written `(a = b || a != b)` is true when a and b always
			// have a value (otherwise both comparisons can be false)
			if (nt == tau::wff_or && !may_be_undefined<node>(w, rules)) {
				const auto& l = tau::get(t.first()), & rr = tau::get(t.child(1));
				auto untyped = [](tref x) {
					auto u = [](tref y) { return tau::untype(y); };
					return pre_order<node>(x).apply_unique(u);
				};
				if (l.children_size() == 1 && rr.children_size() == 1
					&& l.first_tree().is(tau::bf_eq)
					&& rr.first_tree().is(tau::bf_neq)
					&& untyped(l.first_tree().first())
						== untyped(rr.first_tree().first())
					&& untyped(l.first_tree().child(1))
						== untyped(rr.first_tree().child(1)))
				{ p.kind = prop::T; return p; }
			}
			bool neg = false;
			tref key = tau::get(tau::wff, w);
			// a negated comparison shares the condition of its positive
			// form only when it always has a value: `a/0 != 0` is false,
			// and so is `a/0 = 0`
			if (size_t pos = positive_of<node>(nt); pos
				&& !may_be_undefined<node>(w, rules)) {
				neg = true;
				key = tau::get(tau::wff, tau::get(
					static_cast<typename node::type>(pos),
					t.get_children()));
			}
			// one condition, typed or not (typing may rebuild a copy)
			auto do_untype = [](tref x) { return tau::untype(x); };
			tref ukey = pre_order<node>(key).apply_unique(do_untype);
			auto [it, fresh] = cond_ix.try_emplace(ukey, conds.size());
			if (fresh) conds.push_back(key);
			p.kind = prop::COND, p.idx = it->second;
			if (!neg) return p;
			prop q; q.kind = prop::NOT; q.ch.push_back(p);
			return q;
		}
	structural:
		switch (nt) {
		case tau::bf_eq: {
			tref a = t.first(), b = t.child(1);
			if (var_name_of<node>(b) == r) std::swap(a, b);
			if (var_name_of<node>(a) == r && !mentions_r(b)) {
				// each written value is its own leaf, numbered in the
				// order written: the first one that has a value is taken
				p.kind = prop::LEAF, p.idx = out.leaves.size();
				out.leaves.push_back(b);
				return p;
			}
			break;
		}
		case tau::wff_neg:
			p.kind = prop::NOT, p.ch.push_back(conv(t.first()));
			return p;
		case tau::wff_and: case tau::wff_or:
			p.kind = nt == tau::wff_and ? prop::AND : prop::OR;
			p.ch.push_back(conv(t.first()));
			p.ch.push_back(conv(t.child(1)));
			return p;
		case tau::wff_imply: case tau::wff_rimply: {
			prop a = conv(t.first()), b = conv(t.child(1));
			if (nt == tau::wff_rimply) std::swap(a, b);
			prop na; na.kind = prop::NOT; na.ch.push_back(a);
			p.kind = prop::OR, p.ch = { na, b };
			return p;
		}
		case tau::wff_equiv: case tau::wff_xor: {
			prop a = conv(t.first()), b = conv(t.child(1));
			prop na; na.kind = prop::NOT; na.ch.push_back(a);
			prop nb; nb.kind = prop::NOT; nb.ch.push_back(b);
			prop x, y;
			x.kind = y.kind = prop::AND;
			if (nt == tau::wff_equiv) x.ch = { a, b }, y.ch = { na, nb };
			else x.ch = { a, nb }, y.ch = { na, b };
			p.kind = prop::OR, p.ch = { x, y };
			return p;
		}
		case tau::wff_conditional: {
			prop c = conv(t.first()), a = conv(t.child(1)),
				b = conv(t.child(2));
			prop nc; nc.kind = prop::NOT; nc.ch.push_back(c);
			prop x, y;
			x.kind = y.kind = prop::AND;
			x.ch = { c, a }, y.ch = { nc, b };
			p.kind = prop::OR, p.ch = { x, y };
			return p;
		}
		default: break;
		}
		if (!out.err) out.err = "`" + off_str<node>(w) + "` uses the "
			"result in a way that is not supported: the result may "
			"only be given as a value, under conditions";
		p.kind = prop::F;
		return p;
	};
	prop root = conv(f);
	if (out.err) return out;
	// T and F folded away: `(T && F && v) || w` is the single value w
	std::function<prop(const prop&)> fold = [&](const prop& p) -> prop {
		if (p.kind != prop::NOT && p.kind != prop::AND
			&& p.kind != prop::OR) return p;
		prop q; q.kind = p.kind;
		for (const auto& c : p.ch) {
			prop f = fold(c);
			if (p.kind == prop::NOT) {
				if (f.kind == prop::T || f.kind == prop::F) {
					prop k; k.kind = f.kind == prop::T ? prop::F : prop::T;
					return k;
				}
			} else if (f.kind == (p.kind == prop::AND ? prop::F : prop::T))
				return f;
			else if (f.kind == (p.kind == prop::AND ? prop::T : prop::F))
				continue;
			q.ch.push_back(std::move(f));
		}
		if (p.kind == prop::NOT) return q;
		if (q.ch.empty()) {
			prop k; k.kind = p.kind == prop::AND ? prop::T : prop::F;
			return k;
		}
		if (q.ch.size() == 1) return q.ch[0];
		return q;
	};
	root = fold(root);
	// The accepted shape: on every path, what is left after the split on
	// the conditions is a disjunction of single values.
	std::function<bool(const prop&)> has_leaf = [&](const prop& p) {
		if (p.kind == prop::LEAF) return true;
		for (const auto& c : p.ch) if (has_leaf(c)) return true;
		return false;
	};
	std::function<void(const prop&)> shape = [&](const prop& p) {
		if (out.err) return;
		switch (p.kind) {
		case prop::NOT:
			if (has_leaf(p.ch[0])) out.err = "a value under a negation "
				"(`!t`, which would mean any value but t) is not "
				"supported";
			return;
		case prop::AND: {
			size_t n = 0;
			for (const auto& c : p.ch) n += has_leaf(c);
			if (n > 1) out.err = "two values joined by && (`t1 && t2`) "
				"are not supported";
			for (const auto& c : p.ch) shape(c);
			return;
		}
		case prop::OR:
			for (const auto& c : p.ch)
				if (!has_leaf(c) && c.kind != prop::F) {
					out.err = "a case made of conditions only, with no "
						"value, is not supported: every case of a body "
						"must give a value";
					return;
				}
			for (const auto& c : p.ch) shape(c);
			return;
		default: return;
		}
	};
	// a body that became false (a call of a value that does not exist,
	// such as a predecessor before the first index) has no value
	if (root.kind == prop::F) return out;
	if (!has_leaf(root)) out.err = "the body gives no value";
	else shape(root);
	if (out.err) return out;
	const size_t k = conds.size(), l = out.leaves.size();
	if (k > 12) {
		out.err = "a body with more than 12 conditions is not supported";
		return out;
	}
	if (l > 16) {
		out.err = "a body with more than 16 written values is not "
			"supported";
		return out;
	}
	// For each assignment of the conditions, the set of values.
	std::vector<std::vector<size_t>> sets(size_t(1) << k);
	for (size_t m = 0; m < sets.size(); ++m) {
		std::vector<bool> cv(k);
		for (size_t i = 0; i < k; ++i) cv[i] = (m >> i) & 1;
		std::vector<bool> lv(l, false);
		if (eval(root, cv, lv)) {
			out.err = "the body has a value outside its terms (a term "
				"under a negation): not supported yet";
			return out;
		}
		std::vector<size_t> s;
		for (size_t j = 0; j < l; ++j) {
			lv.assign(l, false);
			lv[j] = true;
			if (eval(root, cv, lv)) s.push_back(j);
		}
		// it must be the disjunction of those values
		if (l <= 10) for (size_t lm = 1; lm < (size_t(1) << l); ++lm) {
			for (size_t j = 0; j < l; ++j) lv[j] = (lm >> j) & 1;
			bool expect = false;
			for (size_t j : s) expect |= lv[j];
			if (eval(root, cv, lv) != expect) {
				out.err = "the body combines its values in a way that "
					"is not supported yet (a value under a negation, "
					"or two values joined by &&)";
				return out;
			}
		}
		sets[m] = s;
	}
	// The reduced decision diagram, conditions in order of appearance.
	struct bdd_node { size_t var; int hi, lo; };
	std::vector<bdd_node> nodes;
	std::vector<std::vector<size_t>> leafsets;
	std::map<std::vector<size_t>, int> leaf_id;
	std::map<std::tuple<size_t, int, int>, int> unique;
	// ids: >= 0 internal nodes, < 0 leaves (-1 - index)
	std::function<int(size_t, size_t)> build = [&](size_t i, size_t m)
		-> int
	{
		if (i == k) {
			auto [it, fresh] = leaf_id.try_emplace(sets[m],
				static_cast<int>(leafsets.size()));
			if (fresh) leafsets.push_back(sets[m]);
			return -1 - it->second;
		}
		int lo = build(i + 1, m), hi = build(i + 1, m | (size_t(1) << i));
		if (lo == hi) return lo;
		auto [it, fresh] = unique.try_emplace({ i, hi, lo },
			static_cast<int>(nodes.size()));
		if (fresh) nodes.push_back({ i, hi, lo });
		return it->second;
	};
	int top = build(0, 0);
	// A path whose literals give one variable two different constants
	// cannot be taken.
	auto feasible = [&](const std::vector<std::pair<tref, bool>>& lits) {
		std::map<tref, tref> value;
		for (auto [c, pos] : lits) {
			if (!pos) continue;
			const auto& a = tau::get(c).first_tree();
			if (!a.is(tau::bf_eq)) continue;
			tref x = a.first(), y = a.child(1);
			if (is_leaf<node>(x) && !var_name_of<node>(x).empty()
				&& is_leaf<node>(y) && var_name_of<node>(y).empty()) {}
			else if (is_leaf<node>(y) && !var_name_of<node>(y).empty()
				&& is_leaf<node>(x) && var_name_of<node>(x).empty())
				std::swap(x, y);
			else continue;
			// only a constant parsed at its type is known to be one value:
			// the pool keeps one node per value and type, so two such nodes
			// differ exactly when their values do. Any other spelling (a
			// bare `1`, `{#b11}` not parsed yet) may be the same value, and
			// the path is kept: its condition is decided with the rest.
			const auto& yc = tau::get(y);
			if (!yc.is(tau::bf) || yc.children_size() != 1) continue;
			const auto& yv = yc.first_tree();
			if (!yv.is(tau::ba_constant) || yv.get_ba_constant_id() == 0
				|| yv.get_ba_type() == 0) continue;
			tref ux = tau::untype(x);
			auto [it, fresh] = value.try_emplace(ux, y);
			if (!fresh && it->second != y
				&& tau::get(it->second).first_tree().get_ba_type()
					== yv.get_ba_type()) return false;
		}
		return true;
	};
	std::vector<std::pair<tref, bool>> lits;
	std::function<void(int)> walk = [&](int id) {
		if (id < 0) {
			if (!feasible(lits)) return;
			elim_path<node> p;
			p.lits = lits;
			for (size_t j : leafsets[static_cast<size_t>(-1 - id)])
				p.leaves.push_back(out.leaves[j]);
			out.paths.push_back(std::move(p));
			return;
		}
		const auto n = nodes[static_cast<size_t>(id)];
		lits.emplace_back(conds[n.var], true);
		walk(n.hi);
		lits.back().second = false;
		walk(n.lo);
		lits.pop_back();
	};
	walk(top);
	return out;
}

/// The elimination of the functions of an elim_table from a tree.
template <NodeType node>
struct eliminator {
	using tau = tree<node>;
	using tt = typename tau::traverser;

	eliminator(const elim_table<node>& t, report* d, bool o)
		: table(t), diagnostics(d), off(o) {}

	/// The names of @p t, and of every definition of a function that
	/// @p t calls, by name and transitively, are not fresh: the names a
	/// generated variable avoids depend on the text that is eliminated and
	/// on the definitions it uses, never on other stored definitions.
	/// A function is its name and its arity: `f(x)` does not reach a
	/// definition of `f(x, y)`.
	std::set<std::pair<size_t, int_t>> reached;
	void reach(tref t) {
		elim_detail::collect_names<node>(t, names);
		for (tref x : tau::get(t).select_all(is<node, tau::ref>)) {
			auto sig = get_function_signature<node>(x);
			std::pair<size_t, int_t> key{ std::get<0>(sig),
				std::get<2>(sig) };
			if (!reached.insert(key).second) continue;
			for (const auto& d : table.defs)
				if (tref h = unwrap_to_ref<node>(tau::get(d.def).first());
					h) {
					auto hs = get_function_signature<node>(h);
					if (std::get<0>(hs) == key.first
						&& std::get<2>(hs) == key.second) reach(d.def);
				}
		}
	}

	const elim_table<node>& table;
	report* diagnostics = nullptr;
	/// The mode of the tree.
	bool off = false;
	/// Typing a definition: a call whose offset is not a number is left
	/// as it is (it stands for the result of the recursion).
	bool defining = false;
	std::optional<std::string> err;
	/// Set when a call was left in place while defining.
	bool deferred = false;
	size_t expansions = 0;
	/// The place in the line of the command being eliminated: a call
	/// reaches the definitions written before it (pos < cur_pos), the
	/// latest of them; LONG_MAX where all are in force (a specification,
	/// whose main formula comes after its definitions).
	long cur_pos = std::numeric_limits<long>::max();
	/// A `reset` on the line before the command: the definitions written
	/// before it (and the stored ones, pos -1) are not in force (pos <
	/// floor); none without one.
	long floor = std::numeric_limits<long>::min();
	/// The calls and conditional terms being expanded, one inside the
	/// other: each is a level of the C++ stack, so their nesting is bound
	/// by a number (the same in every build) instead of by the stack.
	size_t depth = 0;
	static constexpr size_t max_depth = 64;
	struct nesting {
		size_t& d;
		explicit nesting(size_t& d_) : d(d_) { ++d; }
		~nesting() { --d; }
	};
	std::set<std::string> names;
	size_t counter = 0;
	/// Set by select when the call has no definition written before it;
	/// such calls (the bf nodes) are left unresolved.
	bool left = false;
	std::set<tref> unresolved;
	/// Eliminating the commands of a REPL line: a predicate defined there is
	/// checked in the mode in force, whatever an earlier definition of the
	/// same text was.
	bool line = false;

	std::string fresh(const std::string& base) {
		std::string n;
		do n = base + "_" + std::to_string(++counter);
		while (names.contains(n));
		names.insert(n);
		return n;
	}

	tref variable(const std::string& name, size_t type = 0) {
		tref v = type ? tau::get_typed(tau::variable,
				tau::get(tau::var_name, name), type)
			: tau::get(tau::variable, tau::get(tau::var_name, name));
		return type ? tau::get_typed(tau::bf, v, type) : tau::get(tau::bf, v);
	}

	void fail(const std::string& msg) { if (!err) err = msg; }

	// The definitions of the family of the call @p ref and the one that
	// applies to it, with the value of its offset variable.
	struct match {
		const elim_def<node>* def = nullptr;
		std::string index_var;
		int_t index = 0;
	};

	std::optional<match> select(tref ref) {
		auto sig = get_function_signature<node>(ref);
		const std::string fname = off_str<node>(tau::get(ref).first());
		tref offs = tt(ref) | tau::offsets | tt::ref;
		std::optional<int_t> k;
		if (offs) {
			const auto& o = tau::get(offs);
			if (o.children_size() != 1) {
				fail("`" + fname + "` has more than one offset: a function "
					"eliminated into formulas takes at most one");
				return std::nullopt;
			}
			const auto& off1 = o.first_tree();
			if (off1.children_size() == 1
				&& off1.first_tree().is(tau::integer))
				k = off1.first_tree().get_integer();
			else {
				if (defining) { deferred = true; return std::nullopt; }
				fail("the call `" + off_str<node>(ref) + "` cannot be "
					"unrolled: its offset is not a number");
				return std::nullopt;
			}
		}
		const elim_def<node>* by_number = nullptr, * by_var = nullptr;
		std::string var;
		bool indexed_family = false;
		// a definition of the function (its name and arity) written
		// before the call, whatever its offset
		bool any_before = false;
		// the definition in force at the place of the call: written
		// before it, the latest of them (and, at one place, an eliminated
		// one over a rewrite rule, then the later in the table)
		auto better = [](const elim_def<node>& d, const elim_def<node>* c) {
			return !c || d.pos > c->pos
				|| (d.pos == c->pos && d.eliminated >= c->eliminated);
		};
		for (const auto& d : table.defs) {
			if (d.pos >= cur_pos || d.pos < floor) continue;
			tref h = unwrap_to_ref<node>(tau::get(d.def).first());
			if (!h) continue;
			auto hs = get_function_signature<node>(h);
			if (std::get<0>(hs) == std::get<0>(sig)
				&& std::get<2>(hs) == std::get<2>(sig)) any_before = true;
			if (hs != sig && !(!offs && std::get<0>(hs) == std::get<0>(sig)
				&& std::get<2>(hs) == std::get<2>(sig))) continue;
			tref ho = tt(h) | tau::offsets | tt::ref;
			if (!ho) {
				if (!offs && better(d, by_number)) by_number = &d;
				continue;
			}
			indexed_family = true;
			if (!k) continue;
			const auto& hoff = tau::get(ho).first_tree();
			if (hoff.children_size() != 1) continue;
			const auto& hc = hoff.first_tree();
			if (hc.is(tau::integer)) {
				if (hc.get_integer() == *k && better(d, by_number))
					by_number = &d;
			} else if (hc.is(tau::variable) && better(d, by_var)) {
				by_var = &d;
				var = elim_detail::var_name_of<node>(hoff.first());
			}
		}
		if (by_number) return match{ by_number, {}, 0 };
		if (by_var && k && *k >= 0) return match{ by_var, var, *k };
		// a call before any definition of its function is left as it is
		// written, unresolved, as a call of a rule written later is: the
		// command that holds it reports it when it runs, and the rest of
		// the line runs (6 December, late: each call placed at its use)
		if (!any_before && !defining) { left = true; return std::nullopt; }
		// a predecessor before the first index: that value does not exist
		if (k && *k < 0) return match{ nullptr, {}, *k };
		if (offs && !k) return std::nullopt;
		if (!offs && indexed_family) fail("`" + off_str<node>(ref)
			+ "` calls the indexed function `" + fname + "` without an "
			"offset (a fixed point): not supported for a function "
			"eliminated into formulas");
		else if (!offs) fail("`" + off_str<node>(ref) + "`: no definition "
			"of `" + fname + "` can be used here. A function eliminated "
			"into formulas calls only functions defined before it, and "
			"itself only at a smaller offset (`" + fname + "[n-1]`)");
		// no definition written before the call applies to its offset: it
		// is left unresolved, as a call of a rule family no definition
		// covers is (a definition for it may come later on the line)
		else if (!defining) left = true;
		else fail("`" + off_str<node>(ref) + "` cannot be unrolled: no "
			"definition of `" + fname + "` applies to offset "
			+ std::to_string(*k));
		return std::nullopt;
	}

	// Whether the call @p call_bf (written in the command, at depth 0) is
	// left: its definition in force is a rewrite rule, or it has none (left
	// unresolved). A dry run of select: what it records is put back.
	bool left_to_rule(tref call_bf) {
		tref ref = unwrap_to_ref<node>(call_bf);
		if (!ref || depth != 0 || defining) return false;
		const auto saved_err = err;
		const bool saved_left = left, saved_deferred = deferred;
		left = false;
		auto m = select(ref);
		const bool r = (m && m->def && !m->def->eliminated) || (!m && left);
		err = saved_err, left = saved_left, deferred = saved_deferred;
		return r;
	}

	// Whether a call of signature @p s is a call of a function eliminated
	// into formulas here: an eliminated definition of its family is in
	// force at the place (written before it, after a reset before it). A
	// family eliminated only later on the line is not, as it is not on a
	// separate line written before that definition.
	bool calls_here(const off_signature& s) const {
		if (!table.calls(s)) return false;
		// a definition being checked calls its own family, whose
		// definitions are not in the table yet
		if (defining) return true;
		for (const auto& e : table.defs) {
			if (!e.eliminated || e.pos >= cur_pos || e.pos < floor) continue;
			tref h = unwrap_to_ref<node>(tau::get(e.def).first());
			if (!h) continue;
			auto hs = get_function_signature<node>(h);
			if (hs == s || (std::get<1>(s) == 0
				&& std::get<0>(hs) == std::get<0>(s)
				&& std::get<1>(hs) == 1 && std::get<2>(hs) == std::get<2>(s)))
				return true;
		}
		return false;
	}

	// @p t with the variables of @p subst (by name) replaced by their
	// terms, the offset variable @p ivar by @p k, and every binder whose
	// name is free in a replacement renamed apart.
	tref substitute(tref t, std::map<std::string, tref> subst,
		const std::set<std::string>& avoid, const std::string& ivar,
		int_t k)
	{
		const auto& n = tau::get(t);
		const size_t nt = n.get_type();
		if (nt == tau::bf && n.children_size() == 1) {
			std::string v = elim_detail::var_name_of<node>(t);
			if (!v.empty()) if (auto it = subst.find(v); it != subst.end())
				return it->second;
		}
		if (nt == tau::offset && !ivar.empty() && n.children_size() == 1) {
			const auto& c = n.first_tree();
			if (c.is(tau::variable)
				&& elim_detail::var_name_of<node>(c.get()) == ivar)
				return tau::get(tau::offset, tau::get_integer(k));
			if ((c.is(tau::shift) || c.is(tau::fwd_shift))
				&& elim_detail::var_name_of<node>(c.first()) == ivar)
			{
				int_t j = static_cast<int_t>(tau::get(c.child(1)).get_num());
				return tau::get(tau::offset, tau::get_integer(
					c.is(tau::shift) ? k - j : k + j));
			}
		}
		if (nt == tau::wff_all || nt == tau::wff_ex || nt == tau::bf_fall
			|| nt == tau::bf_fex)
		{
			tref bv = n.first(), body = n.child(1);
			std::string b = elim_detail::var_name_of<node>(bv);
			if (!b.empty()) {
				subst.erase(b);
				if (avoid.contains(b)) {
					std::string nb = fresh(b);
					bv = elim_detail::rename<node>(bv, b, nb);
					body = elim_detail::rename<node>(body, b, nb);
				}
			}
			return tau::get(n.value, trefs{ bv, substitute(body, subst,
				avoid, ivar, k) });
		}
		trefs ch;
		bool changed = false;
		for (tref c : n.children()) {
			tref s = substitute(c, subst, avoid, ivar, k);
			changed |= s != c;
			ch.push_back(s);
		}
		return changed ? tau::get(n.value, ch) : t;
	}

	// How many times the variable named @p v occurs in @p t.
	static size_t occurrences(tref t, const std::string& v) {
		const auto& n = tau::get(t);
		if (n.is(tau::var_name)) return n.get_string() == v ? 1 : 0;
		size_t k = 0;
		for (tref c : n.children()) k += occurrences(c, v);
		return k;
	}

	/// A call or a conditional term, ready to be put into its atom.
	struct expansion {
		elim_paths<node> paths;
		trefs links;                              // type ties
		std::vector<std::pair<tref, tref>> named; // graph form: p, arg
		bool cross = false; // typed in the mode of its definition
		std::vector<size_t> result_types; // declared: definition, call
		trefs arg_defined; // every argument has a value (strict actuals)
	};

	/// Set while a term on its own (not in an atom) is eliminated.
	bool in_term = false;

	// The term @p a typed under the mode @p mode: alone (`a = a`), or as
	// a value of the type @p ty (`a = 0:ty`). nullptr when it has no such
	// type (the equation inside a guard of a divisor that typing adds); @p a
	// (a guard of a divisor).
	tref typed_term(tref a, bool mode, bool complete, size_t ty = 0) {
		size_t pending = 0;
		tref w = tau::get(tau::wff, tau::get(tau::bf_eq, a,
			ty ? _0<node>(ty) : a));
		tref typed = elim_type_formula<node>(w, mode, complete, pending,
			nullptr);
		if (!typed || pending) return nullptr;
		const auto& tw = tau::get(typed);
		if (tw.children_size() == 1 && tw.first_tree().is(tau::bf_eq))
			return tw.first_tree().first();
		// typing added a guard of a divisor around the atom: the atom
		// is the equation inside it
		if (tref eq = tw.find_top(is<node, tau::bf_eq>); eq)
			return tau::get(eq).first();
		return a;
	}

	// The body formula F(a, r) of the call @p call_bf (a bf holding a
	// bf_ref), with r the variable named @p r.
	std::optional<expansion> expand_call(tref call_bf, const std::string& r,
		bool under_term_quantifier)
	{
		tref ref = unwrap_to_ref<node>(call_bf);
		if (tt(ref) | tau::fp_fallback) {
			fail("`" + off_str<node>(ref) + "` has a fallback: a call of "
				"a function eliminated into formulas cannot have one");
			return std::nullopt;
		}
		auto m = select(ref);
		if (!m) return std::nullopt;
		if (!m->def) return expansion{}; // no value: the atom is false
		const elim_def<node>& d = *m->def;
		// A call written in the command itself whose definition in force
		// is a rewrite rule (a member of a family eliminated elsewhere) is
		// left to the rule, as it is where the family has no eliminated
		// member yet: one line and separate lines keep the same text (a
		// history entry, a term). Inside an expansion it is replaced, and
		// so is an argument of a call that is replaced.
		if (!d.eliminated && depth == 0 && !defining
			&& (!occ_parent || left_to_rule(occ_parent)))
		{
			left = true;
			return std::nullopt;
		}
		// the names of the definition are not fresh
		elim_detail::collect_names<node>(d.def, names);
		// the arithmetic of a function keeps the mode of its definition:
		// its body is typed in that mode, its arguments in the caller's
		const bool cross = d.eliminated && d.arith && d.off != off;
		tref head = unwrap_to_ref<node>(tau::get(d.def).first());
		tref body = tau::get(d.def).child(1);
		// a body typed already (a rule, as stored), which typing leaves
		// as it is: an untyped argument put into it would stay untyped
		const bool typed_body = tau::get(body).find_top([](tref x) {
			const auto& b = tau::get(x);
			return b.is(tau::bf) && b.get_ba_type()
				&& !is_untyped<node>(b.get_ba_type());
		}) != nullptr;
		expansion ex;
		// parameters
		trefs params, args;
		if (tref pa = tt(head) | tau::ref_args | tt::ref; pa)
			for (tref a : tau::get(pa).children())
				params.push_back(tau::get(a).first());
		if (tref ca = tt(ref) | tau::ref_args | tt::ref; ca)
			for (tref a : tau::get(ca).children())
				args.push_back(tau::get(a).first());
		if (params.size() != args.size()) {
			fail("`" + off_str<node>(ref) + "`: wrong number of arguments");
			return std::nullopt;
		}
		// F as written, over the result variable r
		tref rv = variable(r);
		tref F = body_formula(body, rv);
		if (!F) return std::nullopt;
		std::map<std::string, tref> subst;
		std::set<std::string> avoid;
		for (tref a : args) elim_detail::collect_names<node>(a, avoid);
		for (size_t i = 0; i < params.size(); ++i) {
			std::string p = elim_detail::var_name_of<node>(params[i]);
			if (p.empty()) {
				fail("the head of `" + off_str<node>(head) + "` must name "
					"its parameters to be eliminated into formulas");
				return std::nullopt;
			}
			size_t pty = get_effective_ba_type<node>(
				tau::get(params[i]).first());
			if (pty && is_untyped<node>(pty)) pty = 0;
			tref a = args[i];
			if (!elim_detail::is_leaf<node>(a) && cross && !pty
				&& !under_term_quantifier)
				// an untyped parameter takes the type the argument has
				// in the caller's mode, when that mode decides it
				if (tref ta = typed_term(a, off, true); ta)
					if (size_t ty = tau::get(ta).get_ba_type();
						ty && !is_untyped<node>(ty)) pty = ty;
			if (!elim_detail::is_leaf<node>(a) && cross) {
				// typed in the caller's mode, outside the body
				if (!pty || under_term_quantifier) {
					fail("the call `" + off_str<node>(ref) + "` is typed "
						"under `overflow " + (d.off ? "off" : "on") + "`, "
						"where its function was defined: its parameter `"
						+ p + "` needs a type for the argument `"
						+ off_str<node>(a) + "`");
					return std::nullopt;
				}
				tref pv = variable(fresh(p), pty);
				ex.named.emplace_back(pv, a);
				subst[p] = pv;
				continue;
			}
			// a term on its own has no atom to hold `ex p (p = a && ...)`:
			// there the argument is substituted, typed as the parameter
			// (when it has none, the tie below says why, at the term)
			if (in_term && pty)
				if (tref ta = typed_term(a, off, false, pty); ta) a = ta;
			if (!in_term && !elim_detail::is_leaf<node>(a)
				&& !under_term_quantifier && occurrences(F, p) > 1)
			{
				std::string pn = fresh(p);
				tref pv = variable(pn, 0);
				ex.named.emplace_back(pv, a);
				if (pty) ex.links.push_back(elim_detail::type_link<node>(
					pv, _0<node>(pty)));
				subst[p] = pv;
				continue;
			}
			// an argument put into a typed body is typed first (see
			// typed_body)
			if (typed_body && pty)
				if (tref ta = typed_term(a, off, false, pty); ta) a = ta;
			if (pty) ex.links.push_back(elim_detail::type_link<node>(a,
				_0<node>(pty)));
			// strict actuals: a call has a value only where each of its
			// arguments has one, used by the body or not (the reading of
			// the design notes; see the report)
			if (elim_detail::may_be_undefined<node>(a, &table.rules)) {
				// read typed, so that a constant divisor is known (a
				// typed constant is parsed only by typing)
				tref ca = a;
				if (!elim_detail::is_leaf<node>(a))
					if (tref ta = typed_term(a, off, false); ta) ca = ta;
				if (elim_detail::may_be_undefined<node>(ca, &table.rules))
					ex.arg_defined.push_back(elim_defined<node>(ca, off,
						&table.rules));
			}
			subst[p] = a;
		}
		F = substitute(F, subst, avoid, m->index_var, m->index);
		// a declared result type, of the definition or of the call
		for (size_t ty : { get_effective_ba_type<node>(head),
			get_effective_ba_type<node>(ref) })
			if (ty && !is_untyped<node>(ty)) ex.result_types.push_back(ty);
		// nested calls and conditional terms of F
		if (++expansions > 4096) {
			fail("the calls of `" + off_str<node>(tau::get(ref).first())
				+ "` expand to more than 4096 terms (a recursion that does "
				"not end, or calls by cases nested too deep): not "
				"supported for a function eliminated into formulas");
			return std::nullopt;
		}
		if (depth >= max_depth) {
			fail("the calls of `" + off_str<node>(tau::get(ref).first())
				+ "` nest more than " + std::to_string(max_depth)
				+ " deep: a function eliminated into formulas is unrolled "
				"at most that deep (a present limitation). Call it at a "
				"smaller offset, or write the recursion as a predicate");
			return std::nullopt;
		}
		{
			nesting level(depth);
			F = run(F);
		}
		if (err) return std::nullopt;
		// the arithmetic of a function keeps the mode of its definition
		if (cross) {
			size_t pending = 0;
			tref typed = elim_type_formula<node>(F, d.off, true, pending,
				diagnostics);
			if (!typed) {
				fail("the call `" + off_str<node>(ref) + "` is typed under "
					"`overflow " + (d.off ? "off" : "on") + "`, where its "
					"function was defined, and its arguments must then "
					"have known types");
				return std::nullopt;
			}
			F = typed;
			ex.cross = true;
		}
		ex.paths = elim_reduce<node>(F, r, &table.rules);
		if (ex.paths.err) {
			LOG_TRACE << "elim: the body formula of " << LOG_FM(ref)
				<< " is refused: " << LOG_FM(F);
			fail(*ex.paths.err);
			return std::nullopt;
		}
		return ex;
	}

	// The formula of a body by cases (a cbf): each term that stands where
	// a formula is expected becomes the atom `r = term`.
	tref cases_formula(tref c, tref rv) {
		const auto& t = tau::get(c);
		const size_t nt = t.get_type();
		if (nt == tau::cbf || nt == tau::cbf_parenthesis) {
			tref x = t.first();
			if (tau::get(x).is(tau::bf))
				return tau::get(tau::wff, tau::get(tau::bf_eq, rv, x));
			if (tau::get(x).is(tau::wff)) return x;
			return cases_formula(x, rv);
		}
		trefs ch;
		for (tref x : t.children()) ch.push_back(tau::get(x).is(tau::wff)
			? x : cases_formula(x, rv));
		size_t w = nt == tau::cbf_and ? tau::wff_and
			: nt == tau::cbf_or ? tau::wff_or
			: nt == tau::cbf_neg ? tau::wff_neg
			: nt == tau::cbf_conditional ? tau::wff_conditional : 0;
		if (!w) {
			fail("`" + off_str<node>(c) + "` cannot stand in a body by "
				"cases");
			return tau::_F();
		}
		return tau::get(tau::wff, tau::get(
			static_cast<typename node::type>(w), ch));
	}

	// The formula `r = body` that the body @p body of a function gives
	// its result @p rv.
	tref body_formula(tref body, tref rv) {
		const auto& bt = tau::get(body);
		if (bt.is(tau::cbf)) return cases_formula(body, rv);
		if (bt.is(tau::wff) || bt.is(tau::capture)) {
			fail("`" + off_str<node>(body) + "` is not the body of a "
				"function");
			return nullptr;
		}
		tref b = bt.is(tau::bf) ? body
			: tau::get(tau::bf, tau::get(tau::bf_ref, body));
		return tau::get(tau::wff, tau::get(tau::bf_eq, rv, b));
	}

	// The body formula of the conditional term @p cond_bf (a bf holding
	// a bf_conditional): `(c ? r = t : r = e)`.
	std::optional<expansion> expand_conditional(tref cond_bf,
		const std::string& r)
	{
		const auto& c = tau::get(cond_bf).first_tree();
		tref rv = variable(r);
		tref F = tau::get(tau::wff, tau::get(tau::wff_conditional, trefs{
			c.first(),
			tau::get(tau::wff, tau::get(tau::bf_eq, rv, c.child(1))),
			tau::get(tau::wff, tau::get(tau::bf_eq, rv, c.child(2))) }));
		if (++expansions > 4096) {
			fail("too many conditional terms");
			return std::nullopt;
		}
		if (depth >= max_depth) {
			fail("conditional terms and calls nest more than "
				+ std::to_string(max_depth) + " deep (a present "
				"limitation)");
			return std::nullopt;
		}
		{
			nesting level(depth);
			F = run(F);
		}
		if (err) return std::nullopt;
		expansion ex;
		ex.paths = elim_reduce<node>(F, r, &table.rules);
		if (ex.paths.err) { fail(*ex.paths.err); return std::nullopt; }
		return ex;
	}

	std::optional<expansion> expand(tref occ, const std::string& r,
		bool under_q)
	{
		if (tau::get(occ).first_tree().is(tau::bf_conditional))
			return expand_conditional(occ, r);
		return expand_call(occ, r, under_q);
	}

	// The occurrence to eliminate first in the atom @p w: a call of an
	// eliminated function. Sets @p under_q when it stands under a term
	// quantifier.
	// The occurrence to eliminate first in @p w: a call of an eliminated
	// function or a conditional term (the first in written order, a call's
	// arguments before the call). Sets @p under_q when it stands under a
	// term quantifier, and occ_path to its position: only that occurrence
	// is replaced, so a replacement never crosses a binder.
	std::vector<size_t> occ_path;
	/// The variables of the term quantifiers (fex, fall) around the
	/// occurrence found, outermost first.
	trefs occ_binders;
	/// The call (a bf) of whose arguments the occurrence found is one, or
	/// nullptr.
	tref occ_parent = nullptr;
	tref find_occurrence(tref w, bool& under_q) {
		tref found = nullptr;
		std::vector<size_t> path;
		trefs binders;
		trefs calls; // the calls whose arguments are searched
		std::function<void(tref, bool, bool)> go = [&](tref t, bool q,
			bool amount)
		{
			if (found) return;
			const auto& n = tau::get(t);
			if (n.is(tau::bf) && n.children_size() == 1
				&& n.first_tree().is(tau::bf_ref))
				if (tref ref = unwrap_to_ref<node>(t); ref
					&& calls_here(get_function_signature<node>(ref))
					&& !unresolved.contains(t))
				{
					// arguments first: an inner call is one of the
					// argument's terms
					path.push_back(0);
					const auto& br = n.first_tree(); (void)br;
					// bf > bf_ref > ref > ... ref_args > ref_arg > bf
					std::function<void(tref)> args = [&](tref x) {
						const auto& xn = tau::get(x);
						size_t i = 0;
						for (tref c : xn.children()) {
							if (found) return;
							path.push_back(i++);
							if (tau::get(c).is(tau::bf)) go(c, q, false);
							else if (!tau::get(c).is(tau::fp_fallback))
								args(c);
							if (!found) path.pop_back();
						}
					};
					calls.push_back(t);
					args(n.first());
					calls.pop_back();
					path.pop_back();
					if (found) return;
					// the owner's rule on shift amounts is a rule of
					// `overflow off`: under `on` any amount is allowed
					if (amount && off) {
						fail("`" + off_str<node>(t) + "` is a shift amount: "
							"under overflow off only a constant amount is "
							"supported for now. Write the amount as one "
							"number, as in `x << {2}`");
						return;
					}
					found = t, under_q = q, occ_path = path;
					occ_binders = binders;
					occ_parent = calls.empty() ? nullptr : calls.back();
					return;
				}
			if (n.is(tau::bf) && n.children_size() == 1
				&& n.first_tree().is(tau::bf_conditional))
			{
				found = t, under_q = q, occ_path = path;
				occ_binders = binders;
				occ_parent = calls.empty() ? nullptr : calls.back();
				return;
			}
			const bool binds = n.is(tau::bf_fall) || n.is(tau::bf_fex);
			const bool shift = n.is(tau::bf_shl) || n.is(tau::bf_shr);
			if (binds) binders.push_back(n.first());
			size_t i = 0;
			for (tref c : n.children()) {
				path.push_back(i);
				go(c, q || binds, amount || (shift && i == 1));
				if (found) return;
				path.pop_back();
				++i;
			}
			if (binds) binders.pop_back();
		};
		go(w, false, false);
		return found;
	}

	static tref replace_occ(tref w, const std::vector<size_t>& path,
		tref to)
	{
		return elim_detail::replace_at<node>(w, path, 0, to);
	}

	// The atom @p w (a wff holding a comparison or a predicate call) with
	// its eliminated calls replaced.
	tref atom(tref w) {
		bool under_q = false;
		tref occ = find_occurrence(w, under_q);
		if (!occ) return w;
		const std::vector<size_t> path = occ_path;
		const trefs binders = occ_binders;
		reach(occ);
		std::string r = fresh("r");
		auto ex = expand(occ, r, under_q);
		if (!ex) {
			if (deferred && !err) {
				// defining a recursion: the call stands for a value
				deferred_value(occ);
				return atom(replace_occ(w, path, deferred_values[occ]));
			}
			// no definition before the call: it stays, the others go
			if (left && !err) {
				left = false;
				unresolved.insert(occ);
				return atom(w);
			}
			return w;
		}
		return put(w, path, occ, *ex, under_q, binders);
	}

	// While typing a definition, the values that stand for recursive
	// calls, typed with the declared result type when there is one.
	std::map<tref, tref> deferred_values;
	void deferred_value(tref occ) {
		if (deferred_values.contains(occ)) return;
		size_t ty = 0;
		tref ref = unwrap_to_ref<node>(occ);
		auto sig = get_function_signature<node>(ref);
		for (const auto& d : table.defs) {
			tref h = unwrap_to_ref<node>(tau::get(d.def).first());
			if (h && get_function_signature<node>(h) == sig) {
				if (size_t t = get_effective_ba_type<node>(h);
					t && !is_untyped<node>(t)) ty = t;
				else if (!ty && d.result_type)
					ty = d.result_type;
			}
		}
		if (!ty && result_var) ty = tau::get(result_var).get_ba_type();
		tref v = variable(fresh("v"), ty);
		deferred_values[occ] = v;
		// a family has one result type: the value of a recursive call
		// has the type of the result being defined
		if (result_var) deferred_links.push_back(
			elim_detail::type_link<node>(v, result_var));
	}
	/// The result variable of the definition being typed, and the ties of
	/// the recursive calls to it.
	tref result_var = nullptr;
	trefs deferred_links;

	// Puts the expansion @p ex of the occurrence @p occ into the atom @p w.
	tref put(tref w, const std::vector<size_t>& path, tref occ,
		const expansion& ex, bool under_q, const trefs& binders)
	{
		const auto& ps = ex.paths.paths;
		const bool single = ps.size() == 1 && ps[0].lits.empty()
			&& !ps[0].leaves.empty();
		if (under_q && !single) {
			fail("`" + off_str<node>(occ) + "` stands under fall or fex and "
				"its value depends on conditions: not supported");
			return w;
		}
		// A read a step back has no value before its step, in the
		// atom of a value and in a condition alike: the formula says so
		// itself (`[t >= k] && ...`), whatever the clause it stands in.
		// (A division by 0 makes the typed atom false by itself.)
		auto reads = [&](tref x) {
			return elim_defined<node>(x, false, &table.rules);
		};
		auto explicit_cond = [&](tref c) {
			tref d = reads(c);
			return d == tau::_T() ? c : tau::build_wff_and(d, c);
		};
		trefs disj;
		for (const auto& p : ps) {
			if (p.leaves.empty()) continue; // no value: the atom is false
			// the first value written that has one is taken: a later
			// one only where every earlier one is undefined
			trefs vals, undefined;
			std::set<tref> seen;
			for (tref t : p.leaves) {
				if (!seen.insert(t).second) continue; // the same term
				trefs conj = undefined;
				if (tref d = reads(t); d != tau::_T()) conj.push_back(d);
				conj.push_back(replace_occ(w, path, t));
				vals.push_back(tau::build_wff_and(conj));
				tref dt = elim_defined<node>(t, off, &table.rules);
				if (dt == tau::_T()) break; // t always has a value
				undefined.push_back(tau::build_wff_neg(dt));
			}
			tref v = tau::build_wff_or(vals);
			trefs conj;
			for (auto [c, pos] : p.lits) {
				tref e = explicit_cond(c);
				conj.push_back(pos ? e : tau::build_wff_neg(e));
			}
			conj.push_back(v);
			disj.push_back(tau::build_wff_and(conj));
		}
		tref res = disj.empty() ? tau::_F() : tau::build_wff_or(disj);
		// one type for every value, and the declared ones
		trefs links = ex.links;
		trefs ls;
		for (tref l : ex.paths.leaves)
			if (std::find(ls.begin(), ls.end(), l) == ls.end())
				ls.push_back(l);
		if (!ex.cross) for (size_t i = 1; i < ls.size(); ++i)
			if (!elim_detail::type_free<node>(ls[i - 1])
				|| !elim_detail::type_free<node>(ls[i]))
				links.push_back(elim_detail::type_link<node>(ls[i - 1],
					ls[i]));
		if (!ls.empty()) for (size_t ty : ex.result_types)
			links.push_back(elim_detail::type_link<node>(ls[0],
				_0<node>(ty)));
		if (!links.empty())
			res = tau::build_wff_and(tau::build_wff_and(links), res);
		// strict actuals: every argument has a value; under a term
		// quantifier, for every value of its variable (the join or meet
		// over them has a value only then), so the condition stays inside
		// the binder of each variable it mentions
		if (!ex.arg_defined.empty()) {
			tref d = tau::build_wff_and(ex.arg_defined);
			for (auto it = binders.rbegin(); it != binders.rend(); ++it) {
				tref bv = *it;
				if (tau::get(bv).is(tau::bf) && tau::get(bv).children_size() == 1)
					bv = tau::get(bv).first();
				std::string b = elim_detail::var_name_of<node>(bv);
				if (b.empty() || !tau::get(d).find_top([&](tref x) {
					return tau::get(x).is(tau::var_name)
						&& tau::get(x).get_string() == b; })) continue;
				d = tau::build_wff_all(bv, d, false);
			}
			res = tau::build_wff_and(d, res);
		}
		for (auto it = ex.named.rbegin(); it != ex.named.rend(); ++it)
			res = tau::build_wff_ex(tau::get(it->first).first(),
				tau::build_wff_and(tau::get(tau::wff,
					tau::get(tau::bf_eq, it->first, it->second)), res),
				false);
		// what the values brought in is eliminated in turn
		return run(res);
	}

	// A term that stands on its own (not in an atom): only a call with
	// one value under no condition can be replaced.
	tref term(tref b) {
		bool under_q = false;
		tref occ = find_occurrence(b, under_q);
		if (!occ) return b;
		const std::vector<size_t> path = occ_path;
		std::string r = fresh("r");
		if (tau::get(occ).first_tree().is(tau::bf_conditional)) {
			fail("the conditional term `" + off_str<node>(occ) + "` has a "
				"value only inside a formula: write it in an atom, as in `"
				+ off_str<node>(occ) + " = x`");
			return b;
		}
		// substituted, not named: there is no atom to hold the name
		const bool was = in_term;
		in_term = true;
		auto ex = expand(occ, r, under_q);
		in_term = was;
		if (!ex) {
			if (left && !err) {
				left = false;
				unresolved.insert(occ);
				return term(b);
			}
			return b;
		}
		const auto& ps = ex->paths.paths;
		if (!(ps.size() == 1 && ps[0].lits.empty()
			&& ps[0].leaves.size() == 1) || !ex->named.empty())
		{
			fail("`" + off_str<node>(occ) + "` has a value only inside a "
				"formula: write it in an atom, as in `" + off_str<node>(occ)
				+ " = x`");
			return b;
		}
		// strict actuals: the value exists only where the arguments
		// have one, which a term cannot say
		if (!ex->arg_defined.empty()) {
			fail("`" + off_str<node>(occ) + "` has a value only where its "
				"arguments have one: write it in an atom, as in `"
				+ off_str<node>(occ) + " = x`");
			return b;
		}
		if (!ex->links.empty()) {
			// the ties cannot stand in a term: they are checked alone
			size_t pending = 0;
			if (!elim_type_formula<node>(tau::build_wff_and(ex->links),
				off, false, pending, diagnostics))
			{
				fail("the arguments of `" + off_str<node>(occ) + "` do "
					"not have the types of its parameters");
				return b;
			}
		}
		// a declared result type types the value
		tref leaf = ps[0].leaves[0];
		for (size_t ty : ex->result_types) {
			tref tl = typed_term(leaf, off, false, ty);
			if (!tl) {
				fail("the value `" + off_str<node>(leaf) + "` of `"
					+ off_str<node>(occ) + "` does not have its declared "
					"type " + [&] { auto nm = ba_types<node>::name(ty);
					return nm.has_value() ? nm.value() : std::string(); }());
				return b;
			}
			leaf = tl;
		}
		return term(replace_occ(b, path, leaf));
	}

	// The tree @p n with the calls of the eliminated functions replaced.
	// The definitions of eliminated functions are left as they are.
	tref run(tref n) {
		if (err) return n;
		const auto& t = tau::get(n);
		if (t.is(tau::rec_relation)) {
			// a predicate body is a formula: its atoms are eliminated;
			// the head and a function body are left (a function body
			// with a call of an eliminated function is eliminated itself)
			tref body = t.child(1);
			if (!tau::get(body).is(tau::wff)) return n;
			// the parameters with the types the head gives them, so that
			// a call typed in the mode of its function's definition knows
			// the types of its arguments
			tref head = unwrap_to_ref<node>(t.first());
			std::map<std::string, tref> subst;
			if (tref pa = head ? tt(head) | tau::ref_args | tt::ref
				: nullptr; pa)
				for (tref a : tau::get(pa).children()) {
					tref p = tau::get(a).first();
					std::string pn = elim_detail::var_name_of<node>(p);
					if (!pn.empty()) subst[pn] = p;
				}
			tref typed_params = subst.empty() ? body
				: substitute(body, subst, {}, "", 0);
			// a predicate stored as written keeps the mode of its
			// definition: used under the other mode, its calls are
			// eliminated as calls from its mode, and its body is typed in
			// it (as the body of a function called across modes is)
			if (auto mode = line ? std::nullopt
					: elim_detail::written_mode<node>(n);
				mode && *mode != off)
			{
				const bool caller = off;
				off = *mode;
				tref b = run(typed_params);
				off = caller;
				if (err) return n;
				size_t pending = 0;
				tref typed = elim_type_formula<node>(b, *mode, false,
					pending, diagnostics);
				if (!typed) {
					fail("the predicate `" + off_str<node>(head
						? tau::get(head).first() : n) + "` is typed under "
						"`overflow " + (*mode ? "off" : "on") + "`, where "
						"it was defined, and its body has no type there");
					return n;
				}
				return tau::get(t.value, trefs{ t.first(), typed });
			}
			tref b = run(typed_params);
			// nothing eliminated: the definition as it was
			if (b == typed_params) return n;
			return tau::get(t.value, trefs{ t.first(), b });
		}
		// a call of an eliminated function read as a formula: it is the
		// term of a term command (`n f(a)`)
		if (t.is(tau::wff) && t.children_size() == 1
			&& t.first_tree().is(tau::wff_ref))
			if (tref ref = unwrap_to_ref<node>(n); ref
				&& calls_here(get_function_signature<node>(ref)))
			{
				tref b = tau::get(tau::bf, tau::get(tau::bf_ref, ref));
				tref r = term(b);
				return r == b ? n : r;
			}
		if (t.is(tau::wff) && t.children_size() == 1
			&& elim_detail::is_atom_nt<node>(t.first_tree().get_type()))
			return atom(n);
		if (t.is(tau::bf)) return term(n);
		// a call standing for a term command's argument
		if (t.is(tau::ref) && calls_here(get_function_signature<node>(n))) {
			tref b = tau::get(tau::bf, tau::get(tau::bf_ref, n));
			tref r = term(b);
			return r == b ? n : r;
		}
		if (t.is(tau::ba_constant) || t.is(tau::history)) return n;
		trefs ch;
		bool changed = false;
		for (tref c : t.children()) {
			tref r = run(c);
			changed |= r != c;
			ch.push_back(r);
		}
		return changed ? tau::get(t.value, ch) : n;
	}
};

/// Whether the definition @p def is a function to eliminate at its calls
/// under the mode @p off, given the functions of @p table: a function whose
/// body does arithmetic under `overflow off`, or calls an eliminated
/// function, or belongs to the family of one.
template <NodeType node>
bool elim_is_eliminated(tref def, bool off, const elim_table<node>& table) {
	using tau = tree<node>;
	const auto& t = tau::get(def);
	if (!t.is(tau::rec_relation)) return false;
	tref head = unwrap_to_ref<node>(t.first());
	if (!head) return false;
	tref body = t.child(1);
	const auto& bt = tau::get(body);
	// a body by cases is a function, eliminated in either mode
	if (bt.is(tau::cbf)) return true;
	// a predicate is a formula
	const bool function = bt.is(tau::bf)
		|| (!bt.is(tau::wff) && !bt.is(tau::capture)
			&& !is_untyped_tref<node>(t.first()))
		|| (!bt.is(tau::wff) && !bt.is(tau::capture)
			&& unwrap_to_ref<node>(body) && table.has(
				get_function_signature<node>(unwrap_to_ref<node>(body))));
	if (!function) return false;
	if (table.has(get_function_signature<node>(head))) return true;
	// a function defined by cases, in either mode
	if (tau::get(body).find_top(is<node, tau::bf_conditional>)) return true;
	// a definition typed already (by an earlier inference, in its own
	// mode) keeps what it is
	if (t.find_top([](tref x) { return tau::get(x).is(tau::bf)
		&& tau::get(x).get_ba_type() != 0; })) return false;
	// under `overflow off` the widths of a body are decided by the width
	// rule, which types atoms: a function whose head names its parameters
	// is eliminated into the atoms of its calls when its body decides a
	// width (arithmetic, min, max, a cast) or it has no offset. A head
	// that matches a pattern stays a rule, and so does an indexed family
	// of Boolean bodies (its fixed points are computed as rules).
	const bool indexed = (typename tau::traverser(head) | tau::offsets
		| tau::traverser::ref) != nullptr;
	if (off && (!indexed || elim_detail::untyped_width_op<node>(body))) {
		bool named = true;
		if (tref pa = typename tau::traverser(head) | tau::ref_args
			| tau::traverser::ref; pa)
			for (tref a : tau::get(pa).children())
				named = named && !elim_detail::var_name_of<node>(
					tau::get(a).first()).empty();
		if (named) return true;
	}
	return tau::get(body).find_top([&](tref x) {
		return tau::get(x).is(tau::bf_ref) && table.has(
			get_function_signature<node>(unwrap_to_ref<node>(x)));
	}) != nullptr || (unwrap_to_ref<node>(body) && table.has(
		get_function_signature<node>(unwrap_to_ref<node>(body))));
}

/**
 * @brief Checks the definition @p def of a function eliminated at its calls,
 * made under the mode @p off: its body formula `r = body` is typed once, so
 * that a type error of the body is reported here, and its result type is
 * read off r when the parameter types determine it. A body that is not a
 * function (no value, or two values, under some condition) gets a warning.
 * @return The info to store, or nullopt after reporting an error.
 */
template <NodeType node>
std::optional<typename definitions<node>::eliminated_info>
	elim_check_definition(tref def, bool off, const elim_table<node>& table,
		report* diagnostics)
{
	using tau = tree<node>;
	using tt = typename tau::traverser;
	auto error = [&](const std::string& msg) {
		if (diagnostics) diagnostics->error(code::type_error, msg);
		else LOG_ERROR << msg;
		return std::nullopt;
	};
	const auto& t = tau::get(def);
	tref head = unwrap_to_ref<node>(t.first());
	const std::string fname = off_str<node>(tau::get(head).first());
	// a recurrence only looks back: its calls cannot be unrolled forward
	for (tref o : t.select_all(is<node, tau::offsets>))
		if (tau::get(o).find_top(is<node, tau::fwd_shift>))
			return error("a forward offset [n+k] is not allowed in a "
				"recurrence relation: `" + off_str<node>(o) + "` in the "
				"definition of `" + fname + "`. Write the recurrence "
				"with offsets [n-k]");
	eliminator<node> e{ table, diagnostics, off };
	e.defining = true;
	e.reach(def);
	size_t declared = get_effective_ba_type<node>(head);
	if (declared && is_untyped<node>(declared)) declared = 0;
	std::string r = e.fresh("result");
	tref rv = e.variable(r, declared);
	e.result_var = rv;
	if (tref br = unwrap_to_ref<node>(t.child(1)); br
		&& !tau::get(t.child(1)).is(tau::bf))
	{
		auto bsig = get_function_signature<node>(br);
		if (table.predicates.contains(bsig))
			return error("`" + fname + "` is a function, but its body `"
				+ off_str<node>(t.child(1)) + "` calls the predicate `"
				+ off_str<node>(tau::get(br).first()) + "`: a predicate "
				"is a formula, not a value");
		auto& defs = definitions<node>::instance();
		for (size_t i = 0; i < defs.size(); ++i) {
			auto [h, b] = defs[i];
			tref hr = unwrap_to_ref<node>(h->get());
			if (hr && get_function_signature<node>(hr) == bsig
				&& tau::get(b->get()).is(tau::wff))
				return error("`" + fname + "` is a function, but its body `"
					+ off_str<node>(t.child(1)) + "` calls the predicate `"
					+ off_str<node>(tau::get(br).first()) + "`: a predicate "
					"is a formula, not a value");
		}
	}
	tref F = e.body_formula(t.child(1), rv);
	if (!F) return error(*e.err);
	// the parameters with the types the head gives them
	std::map<std::string, tref> subst;
	if (tref pa = tt(head) | tau::ref_args | tt::ref; pa)
		for (tref a : tau::get(pa).children()) {
			tref p = tau::get(a).first();
			std::string pn = elim_detail::var_name_of<node>(p);
			if (pn.empty()) return error("the head of `"
				+ off_str<node>(head) + "` must name its parameters: a "
				"function eliminated into formulas cannot match a pattern");
			subst[pn] = p;
		}
	F = e.substitute(F, subst, {}, "", 0);
	F = e.run(F);
	if (e.err) return error(*e.err);
	auto paths = elim_reduce<node>(F, r, &table.rules);
	if (paths.err) return error("in the definition of `" + fname + "`: "
		+ *paths.err);
	typename definitions<node>::eliminated_info info;
	info.off = off;
	info.arith = elim_detail::untyped_arith<node>(F) != nullptr;
	// one type for every value
	trefs links, dl;
	for (tref l : paths.leaves)
		if (std::find(dl.begin(), dl.end(), l) == dl.end()) dl.push_back(l);
	for (size_t i = 1; i < dl.size(); ++i)
		if (!elim_detail::type_free<node>(dl[i - 1])
			|| !elim_detail::type_free<node>(dl[i]))
			links.push_back(elim_detail::type_link<node>(dl[i - 1], dl[i]));
	for (tref l : e.deferred_links) links.push_back(l);
	// the ties are typed with F, and left out of the typed F after
	tref typing = links.empty() ? F : tau::get(tau::wff, tau::get(
		tau::wff_and, tau::build_wff_and(links), F));
	size_t pending = 0;
	tref typed = elim_type_formula<node>(typing, off, false, pending,
		diagnostics);
	if (!typed) return error("the body of `" + fname + "` has no type: "
		+ off_str<node>(t.child(1)));
	tref typed_F = typed;
	if (!links.empty()) {
		const auto& tw = tau::get(typed);
		if (tw.children_size() == 1 && tw.first_tree().is(tau::wff_and))
			typed_F = tw.first_tree().child(1);
	}
	if (!e.deferred || declared)
		for (tref v : tau::get(typed).select_all(is<node, tau::variable>))
			if (elim_detail::var_name_of<node>(v) == r) {
				size_t ty = tau::get(v).get_ba_type();
				if (ty && !is_untyped<node>(ty)
					&& !type_needs_param<node>(ty)) info.result_type = ty;
				break;
			}
	// a family has one result type
	for (const auto& d : table.defs) {
		if (!d.result_type || !info.result_type || d.def == def) continue;
		// a definition of the same head is replaced, not a member
		auto do_untype = [](tref x) { return tau::untype(x); };
		if (same_definition_head<node>(
			pre_order<node>(tau::get(d.def).first()).apply_unique(do_untype),
			pre_order<node>(t.first()).apply_unique(do_untype))) continue;
		tref h = unwrap_to_ref<node>(tau::get(d.def).first());
		if (h && get_function_signature<node>(h)
				== get_function_signature<node>(head)
			&& d.result_type != info.result_type)
			return error("the definitions of `" + fname + "` give it two "
				"result types: a function has one");
	}
	// Is it a function? Read on the typed paths when the parameter types
	// decide them, and asked to the solver when one is there; otherwise
	// read on the text, and said as "may".
	if (diagnostics) {
		auto tpaths = pending == 0
			? elim_reduce<node>(typed_F, r, &table.rules) : paths;
		if (tpaths.err) tpaths = paths;
		auto& hook = definitions<node>::instance().sat_hook;
		auto holds = [&](tref c) -> std::optional<bool> {
			if (pending != 0 || !hook) return std::nullopt;
			// the ties did their work in typing: the solver sees none
			return hook(elim_strip_ties<node>(c));
		};
		// a recursive call is shown as written, not as the value that
		// stood for it while typing
		auto show = [&](tref x) {
			for (const auto& [occ, v] : e.deferred_values) {
				tref tv = nullptr;
				// the typed copy of v, as typing left it
				for (tref y : tau::get(x).select_all(is<node, tau::bf>))
					if (elim_detail::var_name_of<node>(y)
						== elim_detail::var_name_of<node>(v)) { tv = y; break; }
				if (tv) x = elim_detail::replace_all<node>(x, tv, occ);
			}
			return x;
		};
		bool gap = false, overlap = false;
		for (const auto& p : tpaths.paths) {
			tref c = elim_path_formula<node>(p);
			if (!gap && p.leaves.empty()) {
				auto h = holds(c);
				if (h && !*h) continue;
				gap = true;
				const std::string when = elim_path_text<node>(p, show);
				diagnostics->warning(fname + (h ? " has" : " may have")
					+ " no value when " + when + "\n  to give it one there,"
					" add a case to the body: `(" + when + " && v)` with the"
					" value v; to leave it without one, nothing (an atom that"
					" calls it there is false)");
			}
			// two different values on the case: every pair, the first
			// pair the solver cannot rule out
			bool told = overlap;
			for (size_t a = 0; a < p.leaves.size() && !told; ++a)
				for (size_t b = a + 1; b < p.leaves.size() && !told; ++b) {
					tref t1 = p.leaves[a], t2 = p.leaves[b];
					if (t1 == t2) continue;
					auto h = holds(tau::build_wff_and(c, tau::get(tau::wff,
						tau::get(tau::bf_neq, t1, t2))));
					if (h && !*h) continue;
					told = overlap = true;
					diagnostics->warning(fname + (h ? " has" : " may have")
						+ " two values " + off_str<node>(show(t1)) + " and "
						+ off_str<node>(show(t2)) + " when "
						+ elim_path_text<node>(p, show) + "; the first "
						"written, " + off_str<node>(show(p.leaves[0]))
						+ ", is used\n  to use another value there, write "
						"its case first, or add `!(...)` of the other case's "
						"condition to one of the two cases");
				}
		}
	}
	return info;
}

/**
 * @brief Prepares @p n for type inference under the mode in force: the
 * functions it defines that are eliminated at their calls are checked and
 * added to @p table, their definitions are taken out of @p n (a REPL
 * command that defines one is put back by elim_restore), and the calls of
 * every function of @p table are eliminated.
 * @param[out] skip True when @p n is nothing but such a definition.
 * @return The tree to type, or nullptr after reporting an error.
 */
template <NodeType node>
tref elim_prepare(tref n, elim_table<node>& table, report* diagnostics,
	std::map<size_t, tref>& kept, std::map<size_t, tref>& written,
	bool& skip)
{
	using tau = tree<node>;
	skip = false;
	if (!n) return n;
	auto& defs = definitions<node>::instance();
	// a REPL line is typed before it runs: the modes found for the
	// predicates of an earlier line that did not store them are void
	if (tau::get(n).is(tau::cli)) {
		defs.written_modes_pending().clear();
		// and so are the places of an earlier line's definitions
		defs.classified_places().clear();
	}
	// the definitions of enclosing inferences end here; this line's follow
	const size_t pending_mark = elim_pending<node>().size();
	// the families eliminated before n (stored, or of an enclosing inference)
	const std::set<off_signature> sigs_before = table.sigs;
	// the places of each definition of a line: the indices of the commands
	// that write it (a text written twice is one tree, at two places)
	std::map<tref, std::vector<long>> place;
	if (tau::get(n).is(tau::cli)) {
		long i = 0;
		for (tref c : tau::get(n).children()) {
			for (tref d : tau::get(c).select_all(
				is<node, tau::rec_relation>)) place[d].push_back(i);
			++i;
		}
	}
	// A specification (a file, or a tau constant typed inside a line) has
	// no places: its own definitions come after everything outside it (the
	// stored ones, those of the line around a tau constant), as written
	// later in the session.
	const bool spec = !tau::get(n).is(tau::cli);
	auto places_of = [&](tref d) -> std::vector<long> {
		if (spec) return { std::numeric_limits<long>::max() - 1 };
		auto it = place.find(d);
		return it == place.end() ? std::vector<long>{ -1 } : it->second;
	};
	auto add_family = [&](const off_signature& sig) {
		if (table.sigs.contains(sig)) return;
		table.sigs.insert(sig);
		for (tref d : table.rules)
			if (tref h = unwrap_to_ref<node>(tau::get(d).first()); h
				&& get_function_signature<node>(h) == sig)
			{
				// a member written as a rule: its result type, read off
				// its body as for an eliminated one
				elim_def<node> m{ d, false };
				// (checked only for its result type: what it finds is
				// reported where the member is defined or used)
				report quiet;
				if (auto info = elim_check_definition<node>(d,
					arith_overflow_off, table, &quiet); info)
					m.result_type = info->result_type;
				// a nested inference (a tau constant of the line) sees it
				// too: it is not stored before the line runs
				for (long p : places_of(d)) {
					m.pos = p;
					table.defs.push_back(m);
					elim_pending<node>().push_back(m);
				}
			}
		for (size_t i = 0; i < defs.size(); ++i) {
			auto [h, b] = defs[i];
			tref hr = unwrap_to_ref<node>(h->get());
			if (hr && get_function_signature<node>(hr) == sig) {
				elim_def<node> m{ tau::get(tau::rec_relation, h->get(),
					b->get()), false };
				report quiet;
				if (auto info = elim_check_definition<node>(m.def,
					arith_overflow_off, table, &quiet); info)
					m.result_type = info->result_type;
				table.defs.push_back(m);
			}
		}
	};
	// the predicates n defines
	for (tref d : tau::get(n).select_all(is<node, tau::rec_relation>))
		if (tau::get(tau::get(d).child(1)).is(tau::wff))
			if (tref h = unwrap_to_ref<node>(tau::get(d).first()); h)
				table.predicates.insert(get_function_signature<node>(h));
	// the definitions in n, in order; those of specification parts
	std::set<tref> in_definitions;
	for (tref ds : tau::get(n).select_all(is<node, tau::definitions>))
		for (tref d : tau::get(ds).children()) in_definitions.insert(d);
	// After a `reset` on a line, what was written before it, and what was
	// stored, is gone: a definition after it is classified as on a line of
	// its own (by the definitions written after the reset).
	std::vector<long> line_resets;
	if (!spec) {
		long i = 0;
		for (tref c : tau::get(n).children()) {
			if (tau::get(c).find_top(is<node, tau::reset_cmd>))
				line_resets.push_back(i);
			++i;
		}
	}
	// the last reset before the place @p p, or LONG_MIN
	auto reset_before = [&](long p) {
		long r = std::numeric_limits<long>::min();
		for (long x : line_resets) if (x < p) r = x;
		return r;
	};
	// the reset before the first place of @p d on the line, or LONG_MIN
	auto reset_of = [&](tref d) {
		if (spec || line_resets.empty() || !place.contains(d))
			return std::numeric_limits<long>::min();
		return reset_before(*std::min_element(place[d].begin(),
			place[d].end()));
	};
	// the table as seen after a reset at @p r: the definitions written
	// after it
	auto after_reset = [&](long r) {
		elim_table<node> a;
		for (const auto& e : table.defs)
			if (e.pos >= r) {
				a.defs.push_back(e);
				if (e.eliminated)
					if (tref eh = unwrap_to_ref<node>(
						tau::get(e.def).first()); eh)
						a.sigs.insert(get_function_signature<node>(eh));
			}
		for (tref d : table.rules)
			if (place.contains(d) && *std::max_element(place[d].begin(),
				place[d].end()) >= r) a.rules.push_back(d);
		a.predicates = table.predicates;
		return a;
	};
	std::set<tref> mine, seen;
	for (tref d : tau::get(n).select_all(is<node, tau::rec_relation>)) {
		if (!seen.insert(d).second) continue;
		tref h = unwrap_to_ref<node>(tau::get(d).first());
		if (!h) continue;
		// a stored eliminated function, as it comes back in the
		// specifications built from the session (which may rebuild its
		// tree): known by its head there, in its own mode. A definition
		// command that writes the same text again under the other mode is
		// a new definition, classified again.
		const auto* stored = defs.find_eliminated(d);
		if ((stored && (in_definitions.contains(d)
				|| stored->off == arith_overflow_off))
			|| (!stored && in_definitions.contains(d)
				&& elim_is_stored<node>(d)))
		{
			// the text of a stored function written again on a line, in
			// its mode, is a definition again at each place it is written
			// there: after another definition of its head on the line, it
			// is the one in force again (the stored entry is in force only
			// before the line)
			if (stored && !spec && place.contains(d)) {
				const auto info = *stored;
				for (long p : place[d]) {
					table.defs.push_back({ d, true, info.off, info.arith,
						info.result_type, p });
					elim_pending<node>().push_back(table.defs.back());
				}
				defs.classified()[d] = info;
			}
			mine.insert(d);
			continue;
		}
		defs.classified_places().erase(d);
		const long r = reset_of(d);
		// a member of a family eliminated by another of its definitions is
		// judged place by place below (the families of the rules), not
		// here at every place of its text: its own family does not count
		elim_table<node> judge = r == std::numeric_limits<long>::min()
			? table : after_reset(r);
		if (!spec) judge.sigs.erase(get_function_signature<node>(h));
		if (!elim_is_eliminated<node>(d, arith_overflow_off, judge)) {
			defs.classified().erase(d);
			if (!tau::get(tau::get(d).child(1)).is(tau::wff))
				table.rules.push_back(d);
			continue;
		}
		auto sig = get_function_signature<node>(h);
		add_family(sig);
		auto info = r == std::numeric_limits<long>::min()
			? elim_check_definition<node>(d, arith_overflow_off, table,
				diagnostics)
			: elim_check_definition<node>(d, arith_overflow_off,
				after_reset(r), diagnostics);
		if (!info) return nullptr;
		for (long p : places_of(d)) {
			table.defs.push_back({ d, true, info->off, info->arith,
				info->result_type, p });
			elim_pending<node>().push_back(table.defs.back());
		}
		defs.classified()[d] = *info;
		mine.insert(d);
	}
	// the families of the definitions in n that are rewrite rules
	// On a line, a member written as a rule before the first definition
	// that makes its family eliminated stays a rule, as it does when that
	// definition comes on a later line (a family eliminated before the line
	// takes every member).
	// (the first such definition of each family, read before any member
	// is classified, so that the order of the members does not matter)
	std::vector<std::pair<off_signature, long>> eliminated_on_line;
	for (const auto& e : table.defs)
		if (e.eliminated && e.pos >= 0)
			if (tref eh = unwrap_to_ref<node>(tau::get(e.def).first()); eh)
				eliminated_on_line.emplace_back(
					get_function_signature<node>(eh), e.pos);
	// the first place, at or after @p r, of a definition that makes the
	// family @p sig eliminated
	auto first_eliminated_from = [&](const off_signature& sig, long r) {
		long first = std::numeric_limits<long>::max();
		for (const auto& [es, ep] : eliminated_on_line)
			if (es == sig && ep >= r) first = std::min(first, ep);
		return first;
	};
	for (tref d : tau::get(n).select_all(is<node, tau::rec_relation>))
		if (!mine.contains(d))
			if (tref h = unwrap_to_ref<node>(tau::get(d).first()); h
				&& table.has(get_function_signature<node>(h)))
			{
				// a member defined as a rewrite rule after its family
				// was eliminated: it is eliminated too, at the places
				// written after that (a text written before and after it
				// is a rule at the first places, eliminated at the others)
				const auto sig = get_function_signature<node>(h);
				std::vector<long> at_places = places_of(d);
				// each place by the line since the last reset before it:
				// eliminated after a definition that makes the family
				// eliminated there (or, with no reset before it, when the
				// family was eliminated before the line)
				if (!spec && place.contains(d))
					std::erase_if(at_places, [&](long p) {
						const long r = reset_before(p);
						if (r == std::numeric_limits<long>::min()
							&& sigs_before.contains(sig)) return false;
						return first_eliminated_from(sig, std::max(r, 0L))
							> p;
					});
				if (at_places.empty()) continue;
				// checked with the definitions in force at its first place
				// where it is eliminated (on a line: written before it, after
				// a reset before it), as a definition on a line of its own
				std::optional<typename definitions<node>::eliminated_info> info;
				if (!spec && place.contains(d)) {
					const long at = *std::min_element(at_places.begin(),
						at_places.end());
					const long r = reset_before(at);
					elim_table<node> in_force;
					for (const auto& e : table.defs)
						if (e.pos < at && e.pos >= r) {
							in_force.defs.push_back(e);
							if (e.eliminated)
								if (tref eh = unwrap_to_ref<node>(
									tau::get(e.def).first()); eh)
									in_force.sigs.insert(
										get_function_signature<node>(eh));
						}
					in_force.sigs.insert(sig);
					for (tref rd : table.rules)
						if (place.contains(rd) && *std::min_element(
							place[rd].begin(), place[rd].end()) < at)
							in_force.rules.push_back(rd);
					in_force.predicates = table.predicates;
					info = elim_check_definition<node>(d, arith_overflow_off,
						in_force, diagnostics);
				} else info = elim_check_definition<node>(d,
					arith_overflow_off, table, diagnostics);
				if (!info) return nullptr;
				for (long p : at_places) {
					table.defs.push_back({ d, true, info->off, info->arith,
						info->result_type, p });
					elim_pending<node>().push_back(table.defs.back());
				}
				defs.classified()[d] = *info;
				if (!spec && place.contains(d)
					&& at_places.size() < place[d].size())
					defs.classified_places()[d] = std::set<long>(
						at_places.begin(), at_places.end());
				else defs.classified_places().erase(d);
				mine.insert(d);
			}
	// A predicate of a REPL line whose body calls a function with no rule
	// written for it (none yet, or one eliminated into formulas) is stored
	// as written, as one whose calls are eliminated is: whether its callee
	// is written later on its line or on a later line, it is the same
	// definition and lists the same.
	// (a rule of the line counts when it is written before @p before, the
	// place of the predicate: a rule written after it is not known there,
	// as on a later line)
	auto has_rule = [&](tref ref, long before) {
		auto sig = get_function_signature<node>(ref);
		auto same = [&](tref h) {
			if (!h) return false;
			auto hs = get_function_signature<node>(h);
			return std::get<0>(hs) == std::get<0>(sig)
				&& std::get<2>(hs) == std::get<2>(sig);
		};
		for (size_t i = 0; i < defs.size(); ++i)
			if (same(unwrap_to_ref<node>(defs[i].first->get()))) return true;
		for (tref d : tau::get(n).select_all(is<node, tau::rec_relation>)) {
			if (!same(unwrap_to_ref<node>(tau::get(d).first()))) continue;
			if (spec || !place.contains(d)) {
				if (!mine.contains(d)) return true;
				continue;
			}
			// the places where it is a rule: all of them, or those of a
			// text eliminated at only some of its places
			auto pl = defs.classified_places().find(d);
			if (mine.contains(d) && pl == defs.classified_places().end())
				continue;
			for (long p : place[d])
				if (p < before && (!mine.contains(d) || !pl->second.contains(p)))
					return true;
		}
		return false;
	};
	auto calls_without_rule = [&](tref pred, long before) {
		return tau::get(tau::get(pred).child(1)).find_top([&](tref x) {
			return tau::get(x).is(tau::bf_ref)
				&& !has_rule(unwrap_to_ref<node>(x), before);
		}) != nullptr;
	};
	bool open_predicate = false;
	if (tau::get(n).is(tau::cli)) {
		long i = 0;
		for (tref c : tau::get(n).children()) {
			if (tref pr = elim_detail::predicate_of_command<node>(c); pr
				&& calls_without_rule(pr, i)) open_predicate = true;
			++i;
		}
	}
	// a predicate stored as written that keeps the other mode (a
	// specification of a command, built from the session): its body is typed
	// in its mode by the eliminator
	bool other_mode_predicate = false;
	if (!tau::get(n).is(tau::cli) && !defs.written_modes().empty())
		for (tref d : tau::get(n).select_all(is<node, tau::rec_relation>))
			if (tau::get(tau::get(d).child(1)).is(tau::wff))
				if (auto md = elim_detail::written_mode<node>(d);
					md && *md != arith_overflow_off)
					other_mode_predicate = true;
	if (mine.empty() && table.sigs.empty() && !open_predicate
		&& !other_mode_predicate
		&& !tau::get(n).find_top(is<node, tau::bf_conditional>)) return n;
	// take the eliminated definitions out of n
	const auto& t = tau::get(n);
	if (mine.contains(n)) { skip = true; return n; }
	auto holds_mine = [&](tref c, long at = -1) {
		while (c && !tau::get(c).is(tau::rec_relation)) {
			if (tau::get(c).children_size() != 1) return false;
			c = tau::get(c).first();
		}
		if (!c || !mine.contains(c)) return false;
		// a text eliminated only at some of its places is a rule at the
		// others: typed there, as a rule
		if (auto pl = defs.classified_places().find(c);
			at >= 0 && pl != defs.classified_places().end())
			return pl->second.contains(at);
		return true;
	};
	if (holds_mine(n)) { skip = true; return n; }
	std::function<tref(tref)> strip = [&](tref x) -> tref {
		const auto& xt = tau::get(x);
		if (xt.is(tau::ba_constant)) return x;
		trefs ch;
		bool changed = false;
		for (tref c : xt.children()) {
			if (xt.is(tau::definitions) && mine.contains(c)) {
				changed = true;
				continue;
			}
			tref s = strip(c);
			changed |= s != c;
			if (s) ch.push_back(s);
		}
		if (!changed) return x;
		if (xt.is(tau::definitions) && ch.empty()) return nullptr;
		return tau::get(xt.value, ch);
	};
	tref m = n;
	eliminator<node> e{ table, diagnostics, arith_overflow_off };
	e.line = t.is(tau::cli);
	if (t.is(tau::cli)) {
		// each command is eliminated at its place in the line: its calls
		// reach the definitions written before it
		trefs ch;
		std::vector<long> where;
		size_t i = 0;
		for (tref c : t.children()) {
			if (holds_mine(c, static_cast<long>(i))) kept[i] = c;
			else ch.push_back(c), where.push_back(static_cast<long>(i));
			++i;
		}
		if (ch.empty()) { skip = true; return n; }
		trefs stripped;
		std::vector<long> at;
		for (size_t k = 0; k < ch.size(); ++k)
			if (tref c = strip(ch[k]); c)
				stripped.push_back(c), at.push_back(where[k]);
		for (tref c : stripped) e.reach(c);
		trefs out;
		for (size_t k = 0; k < stripped.size() && !e.err; ++k) {
			// A predicate is stored as written: each command that uses it
			// is typed again in a specification of the definitions stored
			// when it runs, where its calls are eliminated, so they reach
			// the definitions in force at the use. Here it is only
			// checked, with every definition of the line in force.
			const tref pred = elim_detail::predicate_of_command<node>(
				stripped[k]);
			e.cur_pos = pred ? std::numeric_limits<long>::max() : at[k];
			// after a `reset` on the line only what is written after it
			// is in force
			e.floor = reset_before(at[k]);
			// a call left unresolved at one command may have a definition
			// at the next
			e.unresolved.clear();
			tref c;
			{
				elim_pending_scope<node> scope(pending_mark, e.cur_pos,
					e.floor);
				c = e.run(stripped[k]);
			}
			// the functions eliminated into formulas that have a
			// definition in force at the command, by name: a constant
			// written without a type that calls one is a tau constant
			std::set<std::string> elim_names;
			for (const auto& d : table.defs)
				if (d.eliminated && d.pos < at[k] && d.pos >= e.floor)
					if (tref dh = unwrap_to_ref<node>(
						tau::get(d.def).first()); dh)
						elim_names.insert(std::string(dict(std::get<0>(
							get_function_signature<node>(dh)))));
			const bool write = pred
				&& (c != stripped[k] || calls_without_rule(pred, at[k]));
			// A tau constant of the command sees the definitions of the
			// line written before the command: it is parsed here, at its
			// place. So is one in a predicate, stored parsed: the constant
			// is typed at the command that writes it, the predicate's
			// calls outside it at the predicate's uses.
			tref as_written = stripped[k];
			if (!e.err) {
				elim_pending_scope<node> scope(pending_mark, at[k], e.floor);
				c = elim_parse_tau_constants<node>(c, diagnostics,
					elim_names);
				if (c && write) as_written = elim_parse_tau_constants<node>(
					as_written, diagnostics, elim_names);
				if (!c || !as_written) return nullptr;
			}
			if (write) {
				written[static_cast<size_t>(at[k])] = as_written;
				// it keeps the mode of its definition where it is used;
				// the mode is kept once the predicate is stored
				defs.written_modes_pending()[elim_detail::head_key<node>(
					pred)] = arith_overflow_off;
			}
			out.push_back(c);
		}
		m = tau::get(t.value, out);
	} else {
		m = strip(m);
		e.reach(m);
		m = e.run(m);
	}
	if (e.err) {
		if (diagnostics) diagnostics->error(code::type_error, *e.err);
		else LOG_ERROR << *e.err;
		return nullptr;
	}
	return m;
}

/// Whether @p d is a stored eliminated function: the same tree, or (as it
/// comes back rebuilt in a specification built from the session) the same
/// text up to types. A local definition of the same head with another body
/// is not it.
template <NodeType node>
bool elim_is_stored(tref d) {
	using tau = tree<node>;
	auto& defs = definitions<node>::instance();
	if (defs.find_eliminated(d)) return true;
	if (!tau::get(d).is(tau::rec_relation)) return false;
	auto text = [](tref t) {
		auto u = [](tref x) { return tau::untype(x); };
		std::string str = tau::get(pre_order<node>(t).apply_unique(u))
			.to_str();
		for (size_t p; (p = str.find(":untyped")) != std::string::npos; )
			str.erase(p, 8);
		return str;
	};
	// the types both trees carry agree: a type written in one and not in
	// the other may come from typing, two different ones are two
	// definitions (`f(x:bv[1]) := x` is not `f(x:bv[2]) := x`)
	std::function<bool(tref, tref)> agree = [&](tref a, tref b) {
		const auto& x = tau::get(a), & y = tau::get(b);
		size_t ta = x.get_ba_type(), tb = y.get_ba_type();
		if (ta && tb && !is_untyped<node>(ta) && !is_untyped<node>(tb)
			&& ta != tb) return false;
		if (x.children_size() != y.children_size()) return true;
		for (size_t k = 0; k < x.children_size(); ++k)
			if (!agree(x.child(k), y.child(k))) return false;
		return true;
	};
	const std::string mine = text(d);
	for (const auto& [sd, i] : defs.get_eliminated())
		if (text(sd->get()) == mine && agree(sd->get(), d)) return true;
	return false;
}

/// The functions eliminated at their calls that are known before an
/// inference: those stored, with the rewrite rules of their families, and
/// those of the line an inference in progress types.
template <NodeType node>
elim_table<node> elim_initial_table() {
	using tau = tree<node>;
	elim_table<node> t;
	auto& defs = definitions<node>::instance();
	auto family = [&](tref d) {
		tref h = unwrap_to_ref<node>(tau::get(d).first());
		if (!h) return;
		auto sig = get_function_signature<node>(h);
		if (!t.sigs.insert(sig).second) return;
		for (size_t i = 0; i < defs.size(); ++i) {
			auto [dh, db] = defs[i];
			tref hr = unwrap_to_ref<node>(dh->get());
			if (hr && get_function_signature<node>(hr) == sig)
				t.defs.push_back({ tau::get(tau::rec_relation,
					dh->get(), db->get()), false });
		}
	};
	if (!elim_stored_hidden<node>())
		for (const auto& [d, i] : defs.get_eliminated()) {
			family(d->get());
			t.defs.push_back({ d->get(), true, i.off, i.arith,
				i.result_type });
		}
	for (const auto& p : elim_pending<node>()) {
		family(p.def);
		t.defs.push_back(p);
	}
	return t;
}

/// @p n without the ties of types made by type_link (each becomes T).
template <NodeType node>
tref elim_strip_ties(tref n) {
	using tau = tree<node>;
	if (!n) return n;
	std::function<tref(tref)> go = [&](tref t) -> tref {
		const auto& x = tau::get(t);
		if (x.is(tau::wff) && elim_detail::is_type_link<node>(t))
			return tau::_T();
		// `tie && phi` is phi
		if (x.is(tau::wff) && x.children_size() == 1
			&& x.first_tree().is(tau::wff_and))
		{
			tref a = x.first_tree().first(), b = x.first_tree().child(1);
			if (elim_detail::is_type_link<node>(a)) return go(b);
			if (elim_detail::is_type_link<node>(b)) return go(a);
		}
		if (x.is(tau::ba_constant)) return t;
		trefs ch;
		bool changed = false;
		for (tref c : x.children()) {
			tref r = go(c);
			changed |= r != c;
			ch.push_back(r);
		}
		if (!changed) return t;
		// a conjunct that became T (all ties) is dropped
		if (x.is(tau::wff_and) && ch.size() == 2) {
			if (ch[0] == tau::_T()) return tau::get(ch[1]).first();
			if (ch[1] == tau::_T()) return tau::get(ch[0]).first();
		}
		return tau::get(x.value, ch);
	};
	return go(n);
}

/// Puts the REPL commands that define eliminated functions, taken out by
/// elim_prepare, back into the typed line @p n.
template <NodeType node>
tref elim_restore(tref n, const std::map<size_t, tref>& kept) {
	using tau = tree<node>;
	if (kept.empty() || !n) return n;
	const auto& t = tau::get(n);
	trefs ch, cs = t.get_children();
	size_t j = 0;
	for (size_t i = 0; ; ++i) {
		if (auto k = kept.find(i); k != kept.end()) ch.push_back(k->second);
		else if (j < cs.size()) ch.push_back(cs[j++]);
		else break;
	}
	return tau::get(t.value, ch);
}

/// Puts back, into the typed line @p n (after elim_restore), the predicates
/// elim_prepare checked in their eliminated form (@p written, by the index
/// of their command): the body as written, the head as typed (the types of
/// its parameters), which the REPL stores.
template <NodeType node>
tref elim_put_written(tref n, const std::map<size_t, tref>& written) {
	using tau = tree<node>;
	if (written.empty() || !n) return n;
	const auto& t = tau::get(n);
	trefs ch = t.get_children();
	// the command @p c with its definition replaced by @p rr
	std::function<tref(tref, tref)> with_rr = [&](tref c, tref rr) -> tref {
		if (tau::get(c).is(tau::rec_relation)) return rr;
		const auto& x = tau::get(c);
		if (x.children_size() != 1) return c;
		return tau::get(x.value, trefs{ with_rr(x.first(), rr) });
	};
	for (const auto& [i, c] : written) {
		if (i >= ch.size()) continue;
		tref as_written = elim_detail::predicate_of_command<node>(c);
		tref typed = elim_detail::predicate_of_command<node>(ch[i]);
		if (!as_written || !typed) { ch[i] = c; continue; }
		ch[i] = with_rr(c, tau::get(tau::get(as_written).value,
			trefs{ tau::get(typed).first(), tau::get(as_written).child(1) }));
	}
	return tau::get(t.value, ch);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BA_TYPES_INFERENCE_ELIM_TMPL_H__
