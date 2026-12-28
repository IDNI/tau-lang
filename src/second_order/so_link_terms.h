// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file so_link_terms.h
 * @brief Terms over functions that the linker of operators
 * (so_link_operators.h) leaves for the linker of functions (so_link.h), which
 * knows the value of a function at a point.
 *
 * Each is a call of a reserved name with numbers in it, its arguments terms:
 *
 *   @point/k,0(f, a1, .., ak)        f at the point a
 *   @table/0,m(v0, v1, ..)           the function of m arguments whose value at
 *                                    the i-th point of 0 and 1 is v_i; the
 *                                    first argument is the lowest bit of i
 *   @subst/k,m(f, g1, .., gk)        f after the g, functions of m arguments
 *                                    (elements for m = 0). When f has more than
 *                                    k arguments, those after the k-th stay
 *   @tuple/k,0(f, g1, .., gk)        the same, m as many as the g need
 *   @kernel/k,m(K, f)                at z the union over the points a of 0 and 1
 *                                    of K(a, z) & f(a)
 *   @ring_kernel/k,m(K, f)           and the ring sum
 *   @relation/k,m(K, f)              the first for a K that is written, checked to
 *                                    be an element of sbf[k + m]
 *
 * A third number is 1 when the functions are elements of sbf[k]: f is then checked
 * to be one, and the values of a table are known to be 0 and 1.
 *
 * None of them is left when the functions are linked.
 */

#ifndef __IDNI__TAU__SECOND_ORDER__SO_LINK_TERMS_H__
#define __IDNI__TAU__SECOND_ORDER__SO_LINK_TERMS_H__

#include <algorithm>
#include <cctype>
#include <charconv>
#include <optional>
#include <string>
#include <vector>

#include "../declared_names.h"
#include "../tau_tree.h"
#include "so_points.h"

namespace idni::tau_lang::second_order::detail {

inline constexpr const char* term_point = "@point/";
inline constexpr const char* term_table = "@table/";
inline constexpr const char* term_subst = "@subst/";
inline constexpr const char* term_tuple = "@tuple/";
inline constexpr const char* term_kernel = "@kernel/";
inline constexpr const char* term_ring_kernel = "@ring_kernel/";
inline constexpr const char* term_relation = "@relation/";

/// Visit the letters of a written constant, which are whole words when the
/// variables are not single characters. Zero denotes any letter
/// other than x1, x2, ... or an unknown source (?).
inline bool scan_letters(const std::string& s, auto accept) {
	for (size_t i = 0; i < s.size(); ) {
		if (!std::isalpha(static_cast<unsigned char>(s[i]))) {
			if (s[i++] == '?' && !accept(0)) return false;
			continue;
		}
		const bool argument = s[i++] == 'x';
		const size_t digits = i;
		i = declared_names_detail::past(s, i, pretty_printer_charvar
			? declared_names_detail::digit : declared_names_detail::in_word);
		size_t x = 0;
		if (argument && digits < i && s[digits] != '0') {
			const auto end = s.data() + i;
			const auto parsed = std::from_chars(s.data() + digits, end, x);
			if (parsed.ec != std::errc{} || parsed.ptr != end) x = 0;
		}
		if (!accept(x)) return false;
	}
	return true;
}

template <NodeType node>
struct operator_term {
	using tau = tree<node>;
	using dims_t = std::vector<size_t>;
	std::string kind;
	size_t k = 0, m = 0;
	bool bits = false;
	trefs args;

	/// The call @p name(args) with its numbers.
	static tref build(const char* name, size_t k, size_t m, const trefs& args,
		bool bits = false)
	{
		return tau::get(tau::bf, tau::get(tau::bf_ref, tau::build_ref(
			name + std::to_string(k) + "," + std::to_string(m)
				+ (bits ? ",1" : ",0"), args)));
	}
	/// The `bf_ref` @p n read as one of the terms.
	static std::optional<operator_term> read(tref n) {
		const auto& t = tau::get(n);
		if (!t.is(tau::bf_ref) || !t.child_is(tau::ref)
			|| !t[0].child_is(tau::sym)) return {};
		const std::string& s = t[0][0].get_string();
		const size_t slash = s.find('/');
		if (s.empty() || s[0] != '@' || slash == std::string::npos) return {};
		operator_term f;
		f.kind = s.substr(0, slash + 1);
		const size_t comma = s.find(',', slash);
		f.k = std::stoul(s.substr(slash + 1, comma - slash - 1));
		f.m = std::stoul(s.substr(comma + 1));
		f.bits = s.ends_with(",1");
		f.args = call_arguments<node>(t.first());
		return f;
	}
	static tref op(const typename node::type& nt, tref a, tref b) {
		return tau::get(tau::bf, tau::get(nt, a, b)); }
	static tref bit(bool one) {
		return tau::get(tau::bf, tau::get(one ? tau::bf_t : tau::bf_f)); }

	/// How many arguments the term @p t takes as a function: those of its type,
	/// or in a constant of type sbf up to its last letter x1, x2, ... that occurs.
	static size_t letters(auto& linker, tref t) {
		if (const dims_t d = linker.type_of(t); !d.empty())
			return linker.points(d);
		size_t n = 0;
		for (tref c : tau::get(t).select_top(is<node, tau::ba_constant>)) {
			const auto& constant = tau::get(c);
			if (!constant.child_is(tau::source)) continue;
			const auto& s = constant[0].get_string();
			if (s.find('#') == std::string::npos)
				scan_letters(s, [&](size_t x) { n = std::max(n, x); return true; });
		}
		return n;
	}
	/// How many arguments the g have.
	size_t inner(auto& linker) const {
		size_t n = m;
		if (kind == term_tuple) for (size_t i = 1; i <= k; ++i)
			n = std::max(n, letters(linker, args[i]));
		return n;
	}
	/// How many arguments the function f takes that the others are put in. An
	/// operator that has a type says how many: a constant is then a function of
	/// k arguments, and its other letters stay in the value.
	size_t outer(auto& linker) const {
		const bool typed = !linker.type_of(args[0]).empty();
		return kind == term_tuple || typed ? std::max(typed ? 0 : k,
			letters(linker, args[0])) : k;
	}
	/// The type of the term as a function; empty for an element.
	dims_t type(auto& linker) const {
		if (kind == term_point) return {};
		size_t n = inner(linker);
		if (kind == term_subst || kind == term_tuple)
			if (const size_t f = outer(linker); f > k) n = std::max(n, f);
		return n ? dims_t{ n } : dims_t{};
	}
	/// Is it known to be an element of sbf[n]?
	bool in_bits(auto& linker) const {
		if (kind == term_point || kind == term_table) return bits;
		// Use the same points as at(). A letter past the last point
		// variable belongs to a coefficient, also in a written kernel.
		if (kind != term_subst && kind != term_tuple)
			return linker.in_bits(args[0], k + m) && linker.in_bits(args[1], k);
		if (!linker.in_bits(args[0], outer(linker))) return false;
		const size_t n = inner(linker);
		for (size_t i = 1; i <= k; ++i)
			if (!linker.in_bits(args[i], n)) return false;
		return true;
	}
	/// The type of the function @p t, the argument of an operator on functions of
	/// k arguments.
	dims_t argument(auto& linker, tref t) const {
		const dims_t d = linker.type_of(t);
		if (!d.empty() && linker.points(d) != k)
			linker.fail("the argument " + linker.text(t) + " of an operator is a "
				"function of type " + linker.shape(d) + ", not one of "
				+ std::to_string(k) + " argument(s)");
		else if (bits && !linker.in_bits(t, k))
			linker.fail("the argument " + linker.text(t) + " of an operator is "
				"not known to be of type sbf[" + std::to_string(k) + "]");
		else return d.empty() ? dims_t{ k } : d;
		return {};
	}
	/// Its value at the point @p z.
	tref at(auto& linker, const trefs& z) const {
		if (kind == term_point) {
			const dims_t d = argument(linker, args[0]);
			return d.empty() ? args[0] : linker.at(args[0], d,
				trefs(args.begin() + 1, args.end()));
		}
		if (kind == term_subst || kind == term_tuple) {
			const dims_t d = linker.type_of(args[0]);
			const size_t f = outer(linker);
			if (f < k) {
				linker.fail(linker.text(args[0]) + " takes "
					+ std::to_string(f) + " argument(s), but " + std::to_string(k)
					+ " functions are substituted in it");
				return args[0];
			}
			if (bits && !linker.in_bits(args[0], f)) {
				linker.fail("the argument " + linker.text(args[0]) + " of an "
					"operator is not known to be of type sbf["
					+ std::to_string(f) + "]");
				return args[0];
			}
			const size_t gm = inner(linker);
			const trefs first(z.begin(), z.begin() + static_cast<long>(gm));
			trefs a;
			for (size_t i = 1; i <= k; ++i) a.push_back(linker.at(args[i],
				gm ? dims_t{ gm } : dims_t{}, first));
			for (size_t i = k; i < f; ++i) a.push_back(z[i]);
			return linker.at(args[0], d.empty() ? dims_t{ f } : d, a);
		}
		// the points of 0 and 1, the first argument as the lowest bit
		tref all = nullptr;
		const bool ring = kind == term_ring_kernel;
		if (kind == term_table) {
			for (point p(m); p; ++p) {
				tref x = linker.at(args[p.index], {}, {});
				for (size_t i = 0; i < m; ++i) x = op(tau::bf_and,
					p.bits[i] ? z[i] : tau::get(tau::bf,
						tau::get(tau::bf_neg, z[i])), x);
				all = all ? op(tau::bf_or, all, x) : x;
			}
			return all;
		}
		const dims_t d = argument(linker, args[1]);
		if (d.empty()) return args[1];
		if (kind == term_relation && !linker.in_bits(args[0], k + m)) {
			linker.fail("the kernel " + linker.text(args[0]) + " of an operator "
				"between sbf[" + std::to_string(k) + "] and sbf["
				+ std::to_string(m) + "] is a relation of their points: it is "
				"written in the letters x1 to x" + std::to_string(k + m)
				+ " only");
			return args[1];
		}
		for (point p(k); p; ++p) {
			trefs a;
			for (size_t i = 0; i < k; ++i) a.push_back(bit(p.bits[i]));
			trefs az = a;
			az.insert(az.end(), z.begin(), z.end());
			tref x = op(tau::bf_and, linker.at(args[0], { k + m }, az),
				linker.at(args[1], d, a));
			all = all ? op(ring ? tau::bf_xor : tau::bf_or, all, x) : x;
		}
		return all;
	}
};

} // namespace idni::tau_lang::second_order::detail

#endif // __IDNI__TAU__SECOND_ORDER__SO_LINK_TERMS_H__
