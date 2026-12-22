// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"

TEST_SUITE("Tau_splitter_upper_tests") {
	TEST_CASE("Tau_splitter_1") {
		const char *sample = "xyz = 0.";
		auto [fm, s] = get_nso_rr_tau_splitter(sample, splitter_type::upper);
		CHECK(fm != nullptr);
		CHECK(s != nullptr);
		// std::cout << "splitter: " << tau::get(s) << "\n";
		CHECK(is_splitter<bas_pack>(fm, s).value());
	}

	TEST_CASE("Tau_splitter_2") {
		const char *sample = "xyz != 0.";
		auto [fm, s] = get_nso_rr_tau_splitter(sample, splitter_type::upper);
		CHECK(fm != nullptr);
		CHECK(s != nullptr);
		// std::cout << "splitter: " << tau::get(s) << "\n";
		CHECK(is_splitter<bas_pack>(fm, s).value());
	}

	TEST_CASE("Tau_splitter_3") {
		const char *sample = "x = 0 && w != 0 || yz = 0.";
		auto [fm, s] = get_nso_rr_tau_splitter(sample, splitter_type::upper);
		CHECK(fm != nullptr);
		CHECK(s != nullptr);
		// std::cout << "splitter: " << tau::get(s) << "\n";
		CHECK(is_splitter<bas_pack>(fm, s).value());
	}

	TEST_CASE("Tau_splitter_4") {
		const char *sample = "x = 0 && w != 0 || y|z != 0.";
		auto [fm, s] = get_nso_rr_tau_splitter(sample, splitter_type::upper);
		CHECK(fm != nullptr);
		CHECK(s != nullptr);
		// std::cout << "splitter: " << tau::get(s) << "\n";
		CHECK(is_splitter<bas_pack>(fm, s).value());
	}

	TEST_CASE("Tau_splitter_5") {
		const char *sample = "(G ([t>0] -> (o1[t] = 0 || o1[t] = 1))) && (F (o1[t] != 0 && o1[t] != 1)) && (F o1[t] = 0).";
		auto [fm, s] = get_nso_rr_tau_splitter(sample, splitter_type::upper);
		CHECK(fm != nullptr);
		CHECK(s != nullptr);
		// std::cout << "splitter: " << tau::get(s) << "\n";
		CHECK(is_splitter<bas_pack>(fm, s, fm).value());
	}


	TEST_CASE("Tau_splitter_6") {
		const char *sample = "(G ([t>0] -> (o1[t] = 0 || o1[t] = 1))) && (F (o1[t] != 0 && o1[t] != 1)) && (F o1[t] = 1).";
		auto [fm, s] = get_nso_rr_tau_splitter(sample, splitter_type::upper);
		CHECK(fm != nullptr);
		CHECK(s != nullptr);
		// std::cout << "splitter: " << tau::get(s) << "\n";
		CHECK(is_splitter<bas_pack>(fm, s, fm).value());
	}

	TEST_CASE("Tau_splitter_7") {
		const char *sample = "(F o1[t] = 1).";
		auto [fm, s] = get_nso_rr_tau_splitter(sample, splitter_type::upper);
		CHECK(fm != nullptr);
		CHECK(s != nullptr);
		// std::cout << "splitter: " << tau::get(s) << "\n";
		CHECK(is_splitter<bas_pack>(fm, s, fm).value());
	}

	TEST_CASE("Tau_splitter_8") {
		const char *sample = "(G o1[t] = 1).";
		auto [fm, s] = get_nso_rr_tau_splitter(sample, splitter_type::upper);
		CHECK(fm != nullptr);
		CHECK(s != nullptr);
		// std::cout << "splitter: " << tau::get(s) << "\n";
		CHECK(is_splitter<bas_pack>(fm, s, fm).value());
	}

	TEST_CASE("Tau_splitter_9") {
		const char *sample = "(G o1[t] = i1[t]).";
		auto [fm, s] = get_nso_rr_tau_splitter(sample, splitter_type::upper);
		CHECK(fm != nullptr);
		CHECK(s != nullptr);
		// std::cout << "splitter: " << tau::get(s) << "\n";
		CHECK(is_splitter<bas_pack>(fm, s, fm).value());
	}

	TEST_CASE("Tau_splitter_10") {
		const char *sample = "(G o1[0] = 0) && (F o1[0]|o1[1] != 0).";
		auto [fm, s] = get_nso_rr_tau_splitter(sample, splitter_type::upper);
		CHECK(fm != nullptr);
		CHECK(s != nullptr);
		// std::cout << "splitter: " << tau::get(s) << "\n";
		CHECK(is_splitter<bas_pack>(fm, s, fm).value());
	}

	TEST_CASE("Tau_splitter_11") {
		const char *sample = "xy = 0 && x != 0.";
		auto [fm, s] = get_nso_rr_tau_splitter(sample, splitter_type::upper);
		CHECK(fm != nullptr);
		CHECK(s != nullptr);
		// std::cout << "splitter: " << tau::get(s) << "\n";
		CHECK(is_splitter<bas_pack>(fm, s ).value());
	}

	TEST_CASE("Tau_splitter_12") {
		const char *sample = "{<:a><:b>|<:c><:d> = 0} & y = 0 && {<:a><:b>|<:c><:d> = 0} & y < {<:a><:b>|<:c><:d> = 0}.";
		auto [fm, s] = get_nso_rr_tau_splitter(sample, splitter_type::upper);
		CHECK(fm != nullptr);
		CHECK(s != nullptr);
		// std::cout << "splitter: " << tau::get(s) << "\n";
		CHECK(is_splitter<bas_pack>(fm, s).value());
	}

	TEST_CASE("Tau_splitter_13") {
		const char *sample = "{<:a><:b>|<:c><:d> = 0} & y != 0 && { <:a><:b>|<:c><:d> = 0 } : tau ({ <:a><:b>|<:c><:d> = 0 } : tau y)' != 0.";
		auto [fm, s] = get_nso_rr_tau_splitter(sample, splitter_type::upper);
		CHECK(fm != nullptr);
		CHECK(s != nullptr);
		// std::cout << "splitter: " << tau::get(s) << "\n";
		CHECK(is_splitter<bas_pack>(fm, s).value());
	}

	TEST_CASE("Tau_splitter_14") {
		const char *sample = "x = 0 && y != 0 || z = 0 && k = 0.";
		auto [fm, s] = get_nso_rr_tau_splitter(sample, splitter_type::upper);
		CHECK(fm != nullptr);
		CHECK(s != nullptr);
		// std::cout << "splitter: " << tau::get(s) << "\n";
		CHECK(is_splitter<bas_pack>(fm, s).value());
	}
}

// The splitter of an inequality of the points of an order that is no Boolean
// algebra (qlt) must imply the formula: `x != c` has no `g != 0` form, and
// turning it into `x >= c` admitted x = c, which the formula excludes.
TEST_SUITE("Tau_splitter_qlt_inequality") {
#ifdef TAU_PACK_HAS_BA_QLT
	TEST_CASE("the splitter of a qlt inequality implies it") {
		auto [fm, s] = get_nso_rr_tau_splitter(
			"x:qlt != {5}:qlt.", splitter_type::upper, true);
		REQUIRE( fm != nullptr );
		REQUIRE( s != nullptr );
		CHECK( is_nso_impl<node_t>(s, fm).value() );
	}
#endif // TAU_PACK_HAS_BA_QLT

	// Control: an inequality of a Boolean algebra still splits.
	TEST_CASE("the splitter of a Boolean inequality implies it") {
		auto [fm, s] = get_nso_rr_tau_splitter(
			"xyz != 0.", splitter_type::upper, true);
		REQUIRE( fm != nullptr );
		REQUIRE( s != nullptr );
		CHECK( is_nso_impl<node_t>(s, fm).value() );
	}
}

// A formula splits the same way for middle and lower as for upper; the two
// types differ on BA constants, where bdd_handle's splitter() implements
// them, so the suites below exercise sbf_ba constants directly.
namespace idni::tau_lang {
inline sbf_ba parse_sbf_value(const char* src) {
	auto opt = parse_sbf<bv, sbf_ba>(src);
	assert(opt.has_value());
	return std::get<sbf_ba>(opt.value().first);
}
} // namespace idni::tau_lang

// The strategy a constant splits with when the caller names none, as the
// coefficient split of a formula does (splitter.tmpl.h): upper, which drops
// one clause of a|b|c, and not lower, which keeps one.
TEST_SUITE("Tau_splitter_default_strategy") {
	TEST_CASE("a constant splits with upper when no strategy is named") {
		tref bf = tau::get("{a|b|c}:sbf", parse_bf()).value_or(nullptr);
		REQUIRE( bf != nullptr );
		tref c = tau::get(bf).find_top(is<node_t, tau::ba_constant>);
		REQUIRE( c != nullptr );
		auto by_default = tau_splitter<bas_pack>(tau::get(c));
		auto upper = tau_splitter<bas_pack>(tau::get(c),
			splitter_type::upper);
		auto lower = tau_splitter<bas_pack>(tau::get(c),
			splitter_type::lower);
		REQUIRE( by_default.has_value() );
		REQUIRE( upper.has_value() );
		REQUIRE( lower.has_value() );
		CHECK( by_default.value() == upper.value() );
		CHECK( by_default.value() != lower.value() );
	}
}

TEST_SUITE("Tau_splitter_middle_tests") {
	TEST_CASE("Tau_splitter_1: a|b") {
		sbf_ba elem = parse_sbf_value("a|b");
		sbf_ba s = sbf_splitter(elem, splitter_type::middle);
		CHECK(!is_sbf_zero(s));
		CHECK(s != elem);
		CHECK((s & elem) == s);
	}

	TEST_CASE("Tau_splitter_2: a|b|c") {
		sbf_ba elem = parse_sbf_value("a|b|c");
		sbf_ba s = sbf_splitter(elem, splitter_type::middle);
		CHECK(!is_sbf_zero(s));
		CHECK(s != elem);
		CHECK((s & elem) == s);
	}

	TEST_CASE("Tau_splitter_3: a&b|c") {
		sbf_ba elem = parse_sbf_value("a&b|c");
		sbf_ba s = sbf_splitter(elem, splitter_type::middle);
		CHECK(!is_sbf_zero(s));
		CHECK(s != elem);
		CHECK((s & elem) == s);
	}

	TEST_CASE("Tau_splitter_4: single clause (a) falls back to a bad splitter") {
		sbf_ba elem = parse_sbf_value("a");
		sbf_ba s = sbf_splitter(elem, splitter_type::middle);
		// Already a single clause: rm_half_clauses() collapses to F, which
		// bdd_handle::splitter() rejects (it requires the result to be
		// neither F nor unchanged), so it silently falls back to the
		// generic "bad splitter" (split_clause: conjunct with a fresh,
		// never-used variable). That fallback is still a valid splitter:
		// satisfiable and a strict subset of the original.
		CHECK(!is_sbf_zero(s));
		CHECK(s != elem);
		CHECK((s & elem) == s);
	}

	TEST_CASE("Tau_splitter_4") {
		const char *sample = "x = 0 && w != 0 || y|z != 0.";
		auto [fm, s] = get_nso_rr_tau_splitter(sample, splitter_type::middle);
		CHECK(fm != nullptr);
		CHECK(s != nullptr);
		CHECK(is_splitter<bas_pack>(fm, s).value());
	}
#ifndef DEBUG
	TEST_CASE("Tau_splitter_5") {
		const char *sample = "(G ([t>0] -> (o1[t] = 0 || o1[t] = 1))) && (F (o1[t] != 0 && o1[t] != 1)) && (F o1[t] = 0).";
		auto [fm, s] = get_nso_rr_tau_splitter(sample, splitter_type::middle);
		CHECK(fm != nullptr);
		CHECK(s != nullptr);
		CHECK(is_splitter<bas_pack>(fm, s, fm).value());
	}

	TEST_CASE("Tau_splitter_6") {
		const char *sample = "(G ([t>0] -> (o1[t] = 0 || o1[t] = 1))) && (F (o1[t] != 0 && o1[t] != 1)) && (F o1[t] = 1).";
		auto [fm, s] = get_nso_rr_tau_splitter(sample, splitter_type::middle);
		CHECK(fm != nullptr);
		CHECK(s != nullptr);
		CHECK(is_splitter<bas_pack>(fm, s, fm).value());
	}
#endif
	TEST_CASE("Tau_splitter_7") {
		const char *sample = "(F o1[t] = 1).";
		auto [fm, s] = get_nso_rr_tau_splitter(sample, splitter_type::middle);
		CHECK(fm != nullptr);
		CHECK(s != nullptr);
		CHECK(is_splitter<bas_pack>(fm, s, fm).value());
	}
	TEST_CASE("Tau_splitter_8") {
		const char *sample = "(G o1[t] = 1).";
		auto [fm, s] = get_nso_rr_tau_splitter(sample, splitter_type::middle);
		CHECK(fm != nullptr);
		CHECK(s != nullptr);
		CHECK(is_splitter<bas_pack>(fm, s, fm).value());
	}
}

TEST_SUITE("Tau_splitter_lower_tests") {
	TEST_CASE("Tau_splitter_1: a|b") {
		sbf_ba elem = parse_sbf_value("a|b");
		sbf_ba s = sbf_splitter(elem, splitter_type::lower);
		CHECK(!is_sbf_zero(s));
		CHECK(s != elem);
		CHECK((s & elem) == s);
	}

	TEST_CASE("Tau_splitter_2: a|b|c") {
		sbf_ba elem = parse_sbf_value("a|b|c");
		sbf_ba s = sbf_splitter(elem, splitter_type::lower);
		CHECK(!is_sbf_zero(s));
		CHECK(s != elem);
		CHECK((s & elem) == s);
	}

	TEST_CASE("Tau_splitter_3: a&b|c") {
		sbf_ba elem = parse_sbf_value("a&b|c");
		sbf_ba s = sbf_splitter(elem, splitter_type::lower);
		CHECK(!is_sbf_zero(s));
		CHECK(s != elem);
		CHECK((s & elem) == s);
	}

	TEST_CASE("Tau_splitter_4: single clause (a) falls back to a bad splitter") {
		sbf_ba elem = parse_sbf_value("a");
		sbf_ba s = sbf_splitter(elem, splitter_type::lower);
		// Already a single clause: rm_all_except_one_clause() returns the
		// bdd unchanged, which bdd_handle::splitter() rejects (it requires
		// the result to differ from the input), so it falls back to the
		// same generic "bad splitter" fallback as the middle-splitter case
		// above. Still a valid splitter: satisfiable and a strict subset.
		CHECK(!is_sbf_zero(s));
		CHECK(s != elem);
		CHECK((s & elem) == s);
	}
}

TEST_SUITE("Tau_splitter_coeff") {

	TEST_CASE("Tau_splitter_coeff1") {
		const char *sample = "{x3}:sbf & {y}:sbf w != 0.";
		auto [fm, s] = get_nso_rr_tau_splitter(sample, splitter_type::upper, true);
		CHECK(fm != nullptr);
		CHECK(s != nullptr);
		CHECK(is_splitter<bas_pack>(fm, s).value());
	}

	TEST_CASE("Tau_splitter_coeff2") {
		const char *sample = "({x}:sbf|{y}:sbf) w != 0.";
		auto [fm, s] = get_nso_rr_tau_splitter(sample, splitter_type::upper, true);
		CHECK(fm != nullptr);
		CHECK(s != nullptr);
		CHECK(is_splitter<bas_pack>(fm, s).value());
	}

	TEST_CASE("Tau_splitter_coeff3") {
		const char *sample = "{x}:sbf f = 0 && {y}:sbf g = 0.";
		auto [fm, s] = get_nso_rr_tau_splitter(sample, splitter_type::upper, true);
		CHECK(fm != nullptr);
		CHECK(s != nullptr);
		CHECK(is_splitter<bas_pack>(fm, s).value());
	}
}

// Every case of this suite that tests the bad splitter of a tau formula, and
// "a bare conjunct beside an always clause is passed over" below, fails on
// devel 8a7fdf73c: none is a control (run of 6 December 2026, eSc1).
// The temporal route splits one DNF clause and keeps the others. Its result
// must still lie strictly below the formula: a clause another clause
// implies is the one to drop, and a split whose lost part the other clauses
// cover gives the formula back. Each case fails on review/ohad-prs
// 2be6c5d80, where the result was equivalent to the formula.
TEST_SUITE("Tau_splitter_temporal_clauses") {
	// G p implies F p. The clause dropped as redundant was F p, the one
	// implied, and the split of G p then stayed inside F p.
	TEST_CASE("the clause implied by another one is kept") {
		auto [fm, s] = get_nso_rr_tau_splitter(
			"(G (o1[t]:sbf = 0 || o1[t]:sbf = 1)) "
			"|| (F (o1[t]:sbf = 0 || o1[t]:sbf = 1)).",
			splitter_type::upper);
		REQUIRE(fm != nullptr);
		REQUIRE(s != nullptr);
		CHECK(sat_or_fail(s));
		CHECK(is_tau_impl<node_t>(s, fm).value());
		CHECK_FALSE(is_tau_impl<node_t>(fm, s).value());
	}

	// Neither clause implies the other. The split of the G clause keeps
	// one of its two disjuncts and loses the runs that reach the other
	// value; F of that value covers them. Both variants are asked, so
	// that one of them covers the lost part whichever disjunct the split
	// keeps.
	TEST_CASE("a split whose lost part another clause covers is not used") {
		for (const char* src : {
			"(G (o1[t]:sbf = 0 || o1[t]:sbf = 1)) || (F o1[t]:sbf = 1).",
			"(G (o1[t]:sbf = 0 || o1[t]:sbf = 1)) || (F o1[t]:sbf = 0)." })
		{
			CAPTURE(src);
			auto [fm, s] = get_nso_rr_tau_splitter(src,
				splitter_type::upper);
			REQUIRE(fm != nullptr);
			REQUIRE(s != nullptr);
			CHECK(sat_or_fail(s));
			CHECK(is_tau_impl<node_t>(s, fm).value());
			CHECK_FALSE(is_tau_impl<node_t>(fm, s).value());
		}
	}
}

TEST_SUITE("Tau_splitter_uniter_const") {
	TEST_CASE("Tau_splitter_tau_uniter_const") {
		const char *src = "<:split1> = 0.";
		auto [fm, s] = get_nso_rr_tau_splitter(src, splitter_type::upper, true);
		CHECK(fm != nullptr);
		CHECK(s != nullptr);
		// The bad splitter conjoins a test of an output stream the
		// formula does not read, never a fresh uninterpreted constant: a
		// constant is one value of the signature, and a test of it holds
		// of every program or of none.
		auto s_str = tau::get(s).to_str();
		CHECK(s_str.starts_with("<:split1> = 0 && o__split1[t]"));
		trefs names = tau::get(s).select_top(is<node_t, tau::uconst_name>);
		REQUIRE(names.size() == 1);
		CHECK(tau::get(names[0]).get_string() == ":split1");
	}

	// The untouched `F p` of the old one-part placement covered
	// every model of the guarded `G p`. Fails on devel, which placed the
	// constant in that one part (the split implies the original back).
	TEST_CASE("bad splitter strictly narrows an eventually clause covering an always clause") {
		auto [original, split] = get_nso_rr_tau_splitter(
			"(G o1[t]:sbf = 0) || (F o1[t]:sbf = 0).", splitter_type::bad);
		REQUIRE(original != nullptr);
		REQUIRE(split != nullptr);
		CHECK(sat_or_fail(split));
		CHECK(is_tau_impl<node_t>(split, original).value());
		CHECK_FALSE(is_tau_impl<node_t>(original, split).value());
	}

	// Over finite traces this clause ends at step 0, before its always part
	// starts; a guard that is an always part of its own would share that
	// warm-up and leave the set as it is. The guard is an obligation at
	// step 0. Fails on devel (the constant went inside the always part) and
	// on a9b00e158 (an always guard): the original implies the split.
	TEST_CASE("bad splitter over finite traces of a clause that ends at step 0") {
		const std::string saved = ltl_semantics_param;
		ltl_semantics_param = "finite";
		auto [original, split] = get_nso_rr_tau_splitter(
			"G(o1[t-1]:sbf != o1[t]:sbf && [t = 0]).", splitter_type::bad);
		REQUIRE(original != nullptr);
		REQUIRE(split != nullptr);
		CHECK(sat_or_fail(split));
		CHECK(is_tau_impl<node_t>(split, original).value());
		CHECK_FALSE(is_tau_impl<node_t>(original, split).value());
		ltl_semantics_param = saved;
	}

	// The bad splitter guards the whole clause: guarding only its first
	// disjunct gives the clause again when the other disjunct holds on
	// every model of it (here o1 and o2 are 0 and kept). Fails on devel and
	// on e5315aa5a, which both guarded the first disjunct.
	TEST_CASE("bad splitter of a clause whose second disjunct always holds") {
		const char *src = "always (o2[0]:sbf = 0 && o1[t]:sbf = "
			"o1[t-1]:sbf && o1[0]:sbf = 0 && o2[t]:sbf = o2[t-1]:sbf "
			"&& (o1[t-1]:sbf = 0 || o2[t-1]:sbf = 0)).";
		auto [fm, s] = get_nso_rr_tau_splitter(src, splitter_type::bad, true);
		CHECK(fm != nullptr);
		CHECK(s != nullptr);
		CHECK(is_splitter<bas_pack>(fm, s, fm).value());
	}

	// Regression: the temporal single-clause bad-splitter fallback
	// (splitter.tmpl.h ~:429-439, documented at solver.tmpl.h's
	// atomless_bad_splitter wrapper) finds `aw` -- the always-clause to
	// conjunct a fresh uconst into -- by scanning the *whole* fm, but mints
	// the fresh name by scanning only aw's own inner body. Before
	// d367bbcd's process-wide per-family floor, that scan-vs-result mismatch
	// could re-mint a ":split*" name already bound in a different,
	// untouched conjunct of the very same fm -- degenerate (the "splitter"
	// binds a name that already means something elsewhere in the result).
	// st = bad forces nso_tau_splitter to report "bad" for every spec
	// unconditionally, so this always falls through to that fallback.
	TEST_CASE("bad splitter after a temporal clause stays fresh "
		"w.r.t. the whole formula")
	{
		// The only wff_always node is the G-clause, so `aw` is
		// unambiguous; its inner body ("o1[t] = 0") has no uconst, while
		// the untouched F-clause right next to it already binds <:split1>.
		const char *src = "(F <:split1> = 0) && (G o1[t] = 0).";
		auto [fm, s] = get_nso_rr_tau_splitter(src, splitter_type::bad, true);
		CHECK(fm != nullptr);
		CHECK(s != nullptr);
		// No uconst name is bound at more than one position in the result:
		// the freshly minted name must differ from the pre-existing
		// <:split1>, wherever in fm it scanned from.
		trefs names = tau::get(s).select_top(is<node_t, tau::uconst_name>);
		std::set<std::string> unique_names;
		for (tref n : names) unique_names.insert(tau::get(n).get_string());
		CHECK(names.size() == unique_names.size());
		// and the stream it tests is none the formula reads anywhere
		CHECK(names.size() == 1);
		CHECK(tau::get(s).to_str().find("o__split1[t]") != std::string::npos);
	}

	// The split stream is the least o__split<n> the formula does not read:
	// a formula that reads o__split1 is split by o__split2.
	TEST_CASE("bad splitter takes the least split stream the formula does not read") {
		auto [fm, s] = get_nso_rr_tau_splitter(
			"G o__split1[t]:sbf = 0.", splitter_type::bad);
		REQUIRE(fm != nullptr);
		REQUIRE(s != nullptr);
		const std::string s_str = tau::get(s).to_str();
		CHECK(s_str.find("o__split2[t]:tau = 0") != std::string::npos);
		CHECK(s_str.find("o__split1[t]:tau") == std::string::npos);
	}

	// A nested tau constant is read back in the same type scope, so the
	// streams it reads count too: o__split1 is taken inside it.
	TEST_CASE("bad splitter counts the streams of a nested tau constant") {
		auto [fm, s] = get_nso_rr_tau_splitter(
			"G o2[t]:tau = {G o__split1[t]:sbf = 0}:tau.",
			splitter_type::bad);
		REQUIRE(fm != nullptr);
		REQUIRE(s != nullptr);
		const std::string s_str = tau::get(s).to_str();
		CHECK(s_str.find("o__split2[t]:tau = 0") != std::string::npos);
		CHECK(s_str.find("o__split1[t]:tau") == std::string::npos);
	}
}


// SO-15: the temporal branch of tau_splitter (has_temp_var true) and the
// temporal gate of is_splitter had zero coverage -- every prior sample was
// non-temporal.
TEST_SUITE("Tau_splitter_temporal (SO-15)") {

	// The two-arg is_splitter overload is non-temporal only (it asserts
	// always-freedom); for temporal results the splitter property is
	// checked directly: satisfiable and strictly below the original.
	TEST_CASE("always-wrapped clause yields a temporal splitter") {
		const char* sample = "always o1[t]x = 0.";
		auto [fm, s] = get_nso_rr_tau_splitter(sample,
			splitter_type::upper);
		REQUIRE( fm != nullptr );
		REQUIRE( s != nullptr );
		CHECK( is_tau_formula_sat<node_t>(s).value() );
		CHECK( !are_tau_equivalent<node_t>(s, fm).value() );
	}

	TEST_CASE("always && sometimes clause yields a temporal splitter") {
		const char* sample =
			"(always o1[t]x = 0) && (sometimes o1[t] != 0).";
		auto [fm, s] = get_nso_rr_tau_splitter(sample,
			splitter_type::upper);
		REQUIRE( fm != nullptr );
		REQUIRE( s != nullptr );
		CHECK( is_tau_formula_sat<node_t>(s).value() );
		CHECK( !are_tau_equivalent<node_t>(s, fm).value() );
	}
}

TEST_SUITE("Tau_splitter clause paths") {

	// Neither literal splits on its own (no constant to bound by, no
	// coefficient to split), so one disjunct is dropped instead.
	TEST_CASE("a disjunction of bare equations splits by dropping a clause") {
		auto [fm, s] = get_nso_rr_tau_splitter("x = 0 || y = 0.",
			splitter_type::upper);
		REQUIRE( fm != nullptr );
		REQUIRE( s != nullptr );
		CHECK( is_splitter<bas_pack>(fm, s).value() );
		CHECK( tau::get(s).find_top(is<node_t, tau::wff_or>) == nullptr );
	}

	// The atomic conjunct is not temporal-wrapped and is passed over; no
	// clause splits, and the guard is a new always conjunct on the complete
	// formula (over infinite traces an always part), beside the bare
	// conjunct and the always clause, both kept.
	// A spec cannot spell an unscoped atom, so the clause is assembled
	// directly.
	TEST_CASE("a bare conjunct beside an always clause is passed over") {
		auto nso_rr = get_nso_rr("G o1[t] = 0.");
		REQUIRE( nso_rr.has_value() );
		tref aw = nso_rr.value().main->get();
		tref bare = tau::get("x = 0", tau::get_options{
			.parse = { .start = tau::wff } }).value_or(nullptr);
		REQUIRE( bare != nullptr );
		tref fm = tau::build_wff_and(aw, bare);
		auto s_r = tau_splitter<bas_pack>(fm, splitter_type::upper);
		REQUIRE( s_r.has_value() );
		tref s = s_r.value();
		REQUIRE( s != nullptr );
		CHECK( tau::get(s) != tau::get(fm) );
		CHECK( is_tau_impl<node_t>(s, fm).value() );
		trefs conjs = get_cnf_wff_clauses<node_t>(s);
		bool kept_bare = false, kept_aw = false, guard = false;
		for (tref c : conjs) {
			if (tau::get(c) == tau::get(bare)) kept_bare = true;
			else if (tau::get(c) == tau::get(aw)) kept_aw = true;
			else if (is_child<node_t>(c, tau::wff_always)) guard =
				tau::get(c).to_str().find("o__split1[t]")
					!= std::string::npos;
		}
		CHECK( kept_bare );
		CHECK( kept_aw );
		CHECK( guard );
	}

	// Every clause reports a bad splitter when bad is asked for, so the
	// disjunction itself has to be split.
	TEST_CASE("a bad splitter of a temporal disjunction drops a clause") {
		auto [fm, s] = get_nso_rr_tau_splitter(
			"(G o1[t] = 0) || (G o1[t] = 1).", splitter_type::bad);
		REQUIRE( fm != nullptr );
		REQUIRE( s != nullptr );
		CHECK( tau::get(s) != tau::get(fm) );
		CHECK( is_tau_formula_sat<node_t>(s).value() );
		CHECK( !are_tau_equivalent<node_t>(s, fm).value() );
		CHECK( is_tau_impl<node_t>(s, fm).value() );
	}

	// No clause implies another single one, but the first two together
	// imply the last: dropping the last would give back the formula.
	TEST_CASE("a clause the others imply together is not the one dropped") {
		auto [fm, s] = get_nso_rr_tau_splitter(
			"(G o1[t] = 0 && G o3[t] = 0) "
			"|| (F o1[t] != 0 && G o2[t] = 0) "
			"|| (G o2[t] = 0 && G o3[t] = 0).", splitter_type::bad);
		REQUIRE( fm != nullptr );
		REQUIRE( s != nullptr );
		CHECK( is_tau_formula_sat<node_t>(s).value() );
		CHECK( !are_tau_equivalent<node_t>(s, fm).value() );
		CHECK( is_tau_impl<node_t>(s, fm).value() );
	}

	// an implication between CTL* clauses is not decided
	TEST_CASE("an undecided redundancy check is kept in the report") {
		auto nso_rr = get_nso_rr(
			"(A (G o1[t] = 0)) || (A (G o2[t] = 0)).");
		REQUIRE( nso_rr.has_value() );
		auto r = tau_splitter<bas_pack>(nso_rr.value().main->get(),
			splitter_type::bad);
		REQUIRE( r.has_value() );
		bool found = false;
		for (const auto& n : r.report().nodes())
			if (std::string(r.report().str(n.key)).find(
				"whether this clause implies another one is "
				"undecided") != std::string::npos) found = true;
		CHECK( found );
	}

	// The always clause splits (one of its disjuncts dropped), but whether
	// the formula with the split clause implies the formula is undecided
	// beside a CTL* clause: the split is rejected, and the report says why.
	TEST_CASE("an undecided implication of the split formula is kept in the report") {
		auto nso_rr = get_nso_rr(
			"(G (o1[t] = 0 || o3[t] = 0)) || (A (G o2[t] = 0)).");
		REQUIRE( nso_rr.has_value() );
		auto r = tau_splitter<bas_pack>(nso_rr.value().main->get(),
			splitter_type::upper);
		REQUIRE( r.has_value() );
		bool found = false;
		for (const auto& n : r.report().nodes())
			if (std::string(r.report().str(n.key)).find(
				"whether the split formula implies the formula is "
				"undecided") != std::string::npos) found = true;
		CHECK( found );
	}

	TEST_CASE("a clause implied by another is dropped before splitting") {
		auto [fm, s] = get_nso_rr_tau_splitter(
			"(G o1[t] = 0) || (G (o1[t] = 0 && o2[t] = 0)).",
			splitter_type::upper);
		REQUIRE( fm != nullptr );
		REQUIRE( s != nullptr );
		CHECK( is_tau_formula_sat<node_t>(s).value() );
		CHECK( !are_tau_equivalent<node_t>(s, fm).value() );
		CHECK( is_tau_impl<node_t>(s, fm).value() );
	}
}

// good_splitter_using_function and good_reverse_splitter_using_function over
// a constant coefficient of sbf, whose splits and complement are constants
// again.
TEST_SUITE("Tau_splitter coefficient searches") {

	// The function has one disjunct, so dropping it leaves 0, which is no
	// splitter: the coefficient {a} is split instead.
	TEST_CASE("the coefficient split narrows a constant of an inequality") {
		tref neq = spec_or_fail("{a}:sbf x != 0.");
		REQUIRE( tau::get(neq).child_is(tau::bf_neq) );
		auto r = good_splitter_using_function<bas_pack>(
			neq, neq, tau::_F(), neq, nullptr);
		REQUIRE( r.has_value() );
		CHECK_FALSE( r.has_error() );
		CHECK( is_splitter<bas_pack>(neq, r.value()).value() );
	}

	// The reverse split of {a} is the complement of a split of {a}': it
	// lies above {a}, and the equation with it is stronger.
	TEST_CASE("the reverse coefficient split complements a constant of an equation") {
		tref eq = spec_or_fail("{a}:sbf x = 0.");
		REQUIRE( tau::get(eq).child_is(tau::bf_eq) );
		auto r = good_reverse_splitter_using_function<bas_pack>(
			eq, splitter_type::upper, eq, tau::_F(), eq, nullptr);
		REQUIRE( r.has_value() );
		CHECK_FALSE( r.has_error() );
		CHECK( is_splitter<bas_pack>(eq, r.value()).value() );
	}

	// Weakening x first gives {a} = 0, which is F; the split of {a} is
	// then tried on the function without that attempt.
	TEST_CASE("the reverse coefficient split follows a failed weakening") {
		tref eq = spec_or_fail("x {a}:sbf = 0.");
		REQUIRE( tau::get(eq).child_is(tau::bf_eq) );
		auto r = good_reverse_splitter_using_function<bas_pack>(
			eq, splitter_type::upper, eq, tau::_F(), eq, nullptr);
		REQUIRE( r.has_value() );
		CHECK_FALSE( r.has_error() );
		CHECK( is_splitter<bas_pack>(eq, r.value()).value() );
	}
}
