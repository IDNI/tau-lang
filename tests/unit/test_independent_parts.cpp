// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Unit tests for src/independent_parts.h: an equation over a Boolean algebra is
// the conjunction of its independent parts, whichever way it is written.
//
// The names are chosen badly on purpose: every `i` comes before every `o` in
// the order of the diagrams, so the diagram of a union of n differences
// `o ^ i` has 2^n nodes, and a reading that builds it does not end at 24.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "independent_parts.h"
#include "tau_bdd.h"

#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace idni::tau_lang;

namespace {

using tbdd = tau_term_bdd<node_t>;

tref parse(const std::string& sample) {
	auto rr = get_nso_rr(sample.c_str());
	REQUIRE(rr.has_value());
	return rr.value().main->get();
}

std::string num(size_t j) { return std::to_string(j); }

std::string joined(const std::vector<std::string>& ps, const std::string& by) {
	std::string s;
	for (size_t i = 0; i < ps.size(); ++i) s += (i ? by : "") + ps[i];
	return s;
}

// Every variable joins, whichever it is.
joins_fn by_variable() {
	auto seen = std::make_shared<std::vector<tref>>();
	return [seen](tref v) -> joining {
		v = tau::trim_right_sibling(v);
		for (size_t i = 0; i < seen->size(); ++i)
			if (tau::subtree_equals((*seen)[i], v)) return { 1, i };
		seen->push_back(v);
		return { 1, seen->size() - 1 };
	};
}

// The parts as the diagrams of their terms, so that the spelling of a part
// does not count.
std::set<tbdd::ref> diagrams(const trefs& eqs) {
	std::set<tbdd::ref> out;
	for (tref e : eqs) {
		REQUIRE(tau::get(e).child_is(tau::bf_eq));
		const tref l = tau::get(e)[0].first(),
			r = tau::get(e)[0].second();
		out.insert(tbdd::build_bdd(tau::build_bf_xor(
			tau::trim_right_sibling(l), r)));
	}
	return out;
}

// Writings of "o_j is i_j for each j up to n" as one equation.
std::vector<std::string> writings(size_t n) {
	std::vector<std::string> d, back, same, halves, crossed;
	for (size_t j = 1; j <= n; ++j) {
		const std::string o = "o" + num(j) + ":sbf",
			i = "i" + num(j) + ":sbf";
		d.push_back("(" + o + " ^ " + i + ")");
		same.push_back("(" + o + " ^ " + i + ")'");
		halves.push_back("(" + o + " & " + i + "')");
		crossed.push_back("(" + o + "' & " + i + ")");
	}
	back.assign(d.rbegin(), d.rend());
	std::vector<std::string> pairs = halves, turns;
	pairs.insert(pairs.end(), crossed.begin(), crossed.end());
	for (size_t j = 0; j < n; ++j) {
		turns.push_back(crossed[j]);
		turns.push_back(halves[n - 1 - j]);
	}
	std::string right, left = d[0];
	for (size_t j = 1; j < n; ++j) left = "(" + left + " | " + d[j] + ")";
	right = d[n - 1];
	for (size_t j = n - 1; j-- > 0; ) right = "(" + d[j] + " | " + right + ")";
	std::vector<std::string> again = d;
	again.insert(again.end(), back.begin(), back.end());
	return {
		"(" + joined(d, " | ") + ") = 0.",
		"(" + joined(back, " | ") + ") = 0.",
		left + " = 0.",
		right + " = 0.",
		"(" + joined(same, " & ") + ") = 1.",
		"(" + joined(same, " & ") + ")' = 0.",
		"(" + joined(d, " | ") + ")' = 1.",
		"(" + joined(pairs, " | ") + ") = 0.",
		"(" + joined(turns, " | ") + ") = 0.",
		"(" + joined(again, " | ") + ") = 0.",
		"0 = (" + joined(d, " | ") + ").",
	};
}

} // namespace

TEST_SUITE("independent parts of an equation") {

	TEST_CASE("every writing of n equalities has the n equalities as its parts") {
		bdd_init<Bool>();
		for (size_t n : { 3u, 12u, 24u }) {
			trefs one_by_one;
			for (size_t j = 1; j <= n; ++j) one_by_one.push_back(parse(
				"(o" + num(j) + ":sbf ^ i" + num(j) + ":sbf) = 0."));
			const auto expected = diagrams(one_by_one);
			REQUIRE(expected.size() == n);
			for (const std::string& w : writings(n)) {
				CAPTURE(w);
				const trefs ps = equation_parts<node_t>(
					parse(w), by_variable());
				CHECK(ps.size() == n);
				CHECK((diagrams(ps) == expected));
			}
		}
	}

	TEST_CASE("an equation of one part comes back as it is written") {
		bdd_init<Bool>();
		for (const char* w : {
			// an equality, cut at its `|`, would be two inclusions
			"(x:sbf & y:sbf') | (x:sbf' & y:sbf) = 0.",
			"(x:sbf & y:sbf') | (y:sbf & z:sbf') | (z:sbf & x:sbf') = 0.",
			"x:sbf & y:sbf = 0.", "x:sbf = y:sbf.", "x:sbf | y:sbf = 1.",
			"x:sbf ^ y:sbf ^ z:sbf = 0.", "x:sbf = 0." })
		{
			CAPTURE(w);
			const tref eq = parse(w);
			const trefs ps = equation_parts<node_t>(eq, by_variable());
			REQUIRE(ps.size() == 1);
			CHECK(tau::subtree_equals(ps[0], eq));
		}
	}

	TEST_CASE("a variable that joins nothing may be read by every part") {
		bdd_init<Bool>();
		const tref eq = parse("((x:sbf ^ (a:sbf & s:sbf))"
			" | (y:sbf ^ (b:sbf & s:sbf))) = 0.");
		CHECK(equation_parts<node_t>(eq, by_variable()).size() == 1);
		const joins_fn all = by_variable();
		const joins_fn unknowns = [&all](tref v) -> joining {
			const std::string name = tau::get(v).to_str();
			return name == "x" || name == "y" ? all(v) : joining{};
		};
		CHECK(equation_parts<node_t>(eq, unknowns).size() == 2);
	}

	TEST_CASE("no diagram is built") {
		bdd_init<Bool>();
		// The diagram of this one part has 2^40 nodes.
		std::string t = "(a1:sbf & b1:sbf)";
		for (size_t j = 2; j <= 40; ++j)
			t += " | (a" + num(j) + ":sbf & b" + num(j) + ":sbf)";
		const tref eq = parse("(" + t + ") = 1.");
		CHECK(equation_parts<node_t>(eq, by_variable()).size() == 1);
	}

	TEST_CASE("over bitvectors a Boolean term has parts, a sum has none") {
		CHECK(equation_parts<node_t>(parse("x:bv[8] | y:bv[8] = 0."),
			by_variable()).size() == 2);
		CHECK(equation_parts<node_t>(parse("x:bv[8] & y:bv[8] = 1."),
			by_variable()).size() == 2);
		// x + y may need nine bits, and 1 is all ones of its width
		CHECK(equation_parts<node_t>(parse(
			"(x:bv[8] + y:bv[8]) & z:bv[8] = 1."),
			by_variable()).size() == 1);
	}
}

TEST_SUITE("a formula in independent parts") {

	TEST_CASE("an address leaves one condition per selected variable before diagrams") {
		bdd_init<Bool>();
		// Write the selector out as an ordinary polynomial. At a corner
		// just one product survives, with coefficient 1.
		std::vector<std::string> terms;
		for (size_t j = 0; j < 16; ++j) {
			std::string product = "y" + num(j) + ":sbf";
			for (size_t i = 0; i < 4; ++i)
				product += " & a" + num(i) + ((j >> i) & 1 ? "" : "'");
			terms.push_back("(" + product + ")");
		}
		const std::string t = "(" + joined(terms, " | ") + ")";
		const std::string all = "all a0:sbf, a1:sbf, a2:sbf, a3:sbf ";
		const std::string ex = "ex a0:sbf, a1:sbf, a2:sbf, a3:sbf ";
		const tref zero = in_independent_parts<node_t>(parse(all + t + " = 0."));
		const tref nonzero = in_independent_parts<node_t>(parse(ex + t + " != 0."));
		CHECK(get_cnf_wff_clauses<node_t>(zero).size() == 16);
		CHECK(get_dnf_wff_clauses<node_t>(nonzero).size() == 16);
		for (tref r : { zero, nonzero }) {
			CHECK_FALSE(tau::get(r).find_top(is_child_quantifier<node_t>));
			CHECK(get_free_vars<node_t>(r).size() == 16);
		}

		// Closing a step binds all 16 outputs outside the address.
		// The same 16 equations must remain inside that choice.
		const tref open = parse(all + t + " = 0.");
		const tref closed = in_independent_parts<node_t>(
			tau::build_wff_ex_many(get_free_vars<node_t>(open), open));
		CHECK(get_free_vars<node_t>(closed).empty());
		CHECK_FALSE(tau::get(closed).find_top(is<node_t, tau::wff_all>));
		CHECK(tau::get(closed).select_all(is<node_t, tau::wff_ex>).size() == 16);
		CHECK(tau::get(closed).select_all(is<node_t, tau::bf_eq>).size() == 16);

		// The first row is also read by all the other rows.
		const tref shared = in_independent_parts<node_t>(
			parse(all + t + " = (y0:sbf ^ z:sbf)."));
		CHECK(is_child_quantifier<node_t>(shared));

		// A row can be 0 or 1 at each corner and still take a third
		// value elsewhere. Set y_j to the low bit of j to get a0.
		const std::string bits = "(" + t + " = 0 || " + t + " = 1)";
		const tref unguarded = in_independent_parts<node_t>(parse(all + bits + "."));
		CHECK(is_child_quantifier<node_t>(unguarded));
		const tref guarded = in_independent_parts<node_t>(parse(all +
			"(((a0 = 0 || a0 = 1) && (a1 = 0 || a1 = 1) && "
			"(a2 = 0 || a2 = 1) && (a3 = 0 || a3 = 1)) -> " + bits + ")."));
		CHECK(get_cnf_wff_clauses<node_t>(guarded).size() == 16);
	}

	TEST_CASE("only the unknowns of the innermost block join") {
		bdd_init<Bool>();
		const tref r = in_independent_parts<node_t>(parse(
			"all s:sbf, a:sbf, b:sbf ex x:sbf, y:sbf"
			" ((x ^ (a & s)) | (y ^ (b & s))) = 0."));
		CHECK(tau::get(r).select_all(is<node_t, tau::bf_eq>).size() == 2);
	}

	TEST_CASE("a disequation is the disjunction of its parts") {
		bdd_init<Bool>();
		const tref r = in_independent_parts<node_t>(parse(
			"ex x:sbf, y:sbf (x | y) != 0."));
		CHECK(tau::get(r).select_all([](tref n) {
			return is_atomic_fm<node_t>(n); }).size() == 2);
	}

	TEST_CASE("a formula without a quantifier stays as it is") {
		bdd_init<Bool>();
		const tref fm = parse("(x:sbf | y:sbf) = 0.");
		CHECK(in_independent_parts<node_t>(fm) == fm);
	}
}
