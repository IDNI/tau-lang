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

	TEST_CASE("parts that no union shows are found on the diagram") {
		bdd_init<Bool>();
		// a | b as a ^ b ^ (a & b), with a = x ^ y and b = z ^ w
		const trefs ps = equation_parts<node_t>(parse(
			"((x:sbf ^ y:sbf) ^ (z:sbf ^ w:sbf)"
			" ^ ((x:sbf ^ y:sbf) & (z:sbf ^ w:sbf))) = 0."),
			by_variable(), part_search::diagram);
		CHECK(diagrams(ps) == diagrams({ parse("(x:sbf ^ y:sbf) = 0."),
			parse("(z:sbf ^ w:sbf) = 0.") }));
		// x ^ y = x & y is x = 0 and y = 0
		CHECK(equation_parts<node_t>(parse("x:sbf ^ y:sbf = x:sbf & y:sbf."),
			by_variable(), part_search::diagram).size() == 2);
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
			for (part_search s : { part_search::members,
				part_search::diagram })
			{
				const trefs ps = equation_parts<node_t>(
					eq, by_variable(), s);
				REQUIRE(ps.size() == 1);
				CHECK(tau::subtree_equals(ps[0], eq));
			}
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

	TEST_CASE("the parts of a condition join its equations and its conjuncts") {
		bdd_init<Bool>();
		const joins_fn all = by_variable();
		const trefs one = condition_parts<node_t>(parse(
			"(x:sbf | y:sbf) = 0 && (y:sbf | z:sbf) = 0 && w:sbf = 0."), all);
		const trefs many = condition_parts<node_t>(parse(
			"x:sbf = 0 && y:sbf = 0 && z:sbf = 0 && w:sbf = 0."), all);
		CHECK(one.size() == 4);
		CHECK(many.size() == 4);
		// a conjunction below a negation, and a disjunction that stays whole
		CHECK(condition_parts<node_t>(parse(
			"!(x:sbf != 0 || (y:sbf & z:sbf') != 0)."), all).size() == 2);
		CHECK(condition_parts<node_t>(parse(
			"x:sbf = 0 || y:sbf = 0."), all).size() == 1);
	}

	TEST_CASE("no diagram is built where only members are asked for") {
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
