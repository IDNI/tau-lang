// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The tree shape layer (src/tau_tree_shape.h): every case reads the tree
// through the layer, so the suite passes with and without the `wff` and `bf`
// nodes; it is registered for both (TAU_TREE_WRAPPERS=1 for the second).

#include "test_init.h"
#include "test_tau_helpers.h"
#include "grammar_inspector.h"

namespace {

// Every node of the tree @p n, each subtree once.
trefs all_nodes(tref n) {
	trefs out;
	auto f = [&out](tref x) { out.push_back(x); };
	pre_order<node_t>(n).visit_unique(f);
	return out;
}

// The first node of @p n with the nonterminal @p nt.
tref find(tref n, size_t nt) {
	return tau::get(n).find_top([nt](tref x) { return tau::get(x).is(nt); });
}

tref spec(const char* src) {
	auto r = tau::get(src);
	if (!r.has_value()) r.print();
	REQUIRE( r.has_value() );
	REQUIRE( r.value() != nullptr );
	return r.value();
}

const char* corpus[] = {
	"T.",
	"x = 0.",
	"x & y' | z = 0 && !(a < b).",
	"all x ex y x = y.",
	"f(x) := x & y. f(a) = 0.",
	"{0}:sbf = x.",
	"x:sbf = 0 && y:sbf != 0.",
	"always x = 0 || sometimes y != 0.",
};

// formulas whose printed form needs parentheses, untyped so that the printed
// text reads back as the same tree
const char* printable[] = {
	"x & (y | z) = 0.",
	"(x = 0 || y = 0) && z = 0.",
	"!(x = 0 && y = 0) || z = 0.",
	"x' & y = 0 -> z = 0.",
	"(x | y)' = 0.",
	"all x (x = 0 || y = 0).",
	"ex x, y x & y = z.",
};

} // namespace

TEST_SUITE("census") {

	TEST_CASE("counts the wrapper nodes and their first children") {
		REQUIRE( spec("x = 0 && y = 0 || x = 0 && z = 0.") != nullptr );
		const auto c = tau::census();
		CHECK( c.nodes == tau::m_size() );
		CHECK( c.wrappers() == c.wff + c.bf );
		if (tree_wrappers()) {
			CHECK( c.under_wrapper > 0 );
			// the operator of `x = 0` sits under two wrappers, which
			// differ in their right sibling
			CHECK( c.under_wrapper < c.wrappers() );
		} else CHECK( c.wrappers() == 0 );
	}
}

TEST_SUITE("switch") {

	TEST_CASE("answers the same on every call") {
		const bool first = tree_wrappers();
		CHECK( tree_wrappers() == first );
	}

	TEST_CASE("no wff or bf node without the wrappers") {
		for (const char* src : corpus) {
			CAPTURE(src);
			bool wrapper = false;
			for (tref n : all_nodes(spec(src)))
				if (tau::get(n).is(tau::wff) || tau::get(n).is(tau::bf))
					wrapper = true;
			CHECK( wrapper == tree_wrappers() );
		}
		tref t = parse_bf_or_fail("x & y | z");
		bool wrapper = false;
		for (tref n : all_nodes(t))
			if (tau::get(n).is(tau::bf)) wrapper = true;
		CHECK( wrapper == tree_wrappers() );
	}
}

TEST_SUITE("kinds") {

	TEST_CASE("the alternatives of wff and bf are formulas and terms") {
		// a nonterminal the grammar inlines or the transformer rewrites
		const std::set<size_t> never_in_a_tree = {
			tau::wff_parenthesis, tau::wff_once, tau::wff_historically,
			tau::bf_parenthesis, tau::bf_and_nosep };
		grammar_inspector<tau_parser::char_type, tau_parser::terminal_type>
			gi(tau_parser::instance().get_grammar());
		size_t seen_wff = 0, seen_bf = 0;
		for (const auto& [head, body] : gi.G()) {
			if (!head.nt()) continue;
			const size_t h = head.n();
			if (h != tau::wff && h != tau::bf) continue;
			if (body.size() != 1 || body[0].neg || body[0].size() != 1
				|| !body[0][0].nt()) continue;
			const size_t x = body[0][0].n();
			if (x == h || never_in_a_tree.contains(x)) continue;
			CAPTURE(node_t::name(x));
			if (h == tau::wff) {
				++seen_wff;
				CHECK( tau::is_wff_nt(x) );
			} else {
				++seen_bf;
				CHECK( tau::is_term_nt(x) );
			}
			CHECK( !(tau::is_wff_nt(x) && tau::is_term_nt(x)) );
		}
		CHECK( seen_wff > 20 );
		CHECK( seen_bf > 20 );
		CHECK( !tau::is_wff_nt(tau::wff) );
		CHECK( !tau::is_wff_nt(tau::bf) );
	}

	TEST_CASE("binder and handle positions") {
		CHECK( tau::is_binder_position(tau::wff_all, 0) );
		CHECK( tau::is_binder_position(tau::bf_fex, 0) );
		CHECK( !tau::is_binder_position(tau::wff_all, 1) );
		CHECK( !tau::is_binder_position(tau::bf_and, 0) );
		CHECK( !tau::is_handle_position(tau::wff_ex, 0) );
		CHECK( !tau::is_handle_position(tau::offset, 0) );
		CHECK( tau::is_handle_position(tau::bf_or, 1) );
	}
}

TEST_SUITE("accessors") {

	TEST_CASE("a formula, its operands and their operators") {
		tref h = parse_wff_or_fail("x = 0 && y != 0");
		const tau& t = tau::get(h);
		CHECK( t.is_wff() );
		CHECK( !t.is_bf() );
		CHECK( t.op_is(tau::wff_and) );
		CHECK( t.op_nt() == tau::wff_and );
		CHECK( t.handle_type() == 0 );
		const tau& eq = t.op_tree()[0];
		CHECK( eq.is_wff() );
		CHECK( eq.op_is(tau::bf_eq) );
		const tau& x = eq.op_tree()[0];
		CHECK( x.is_bf() );
		CHECK( x.op_is(tau::variable) );
		CHECK( tau::get(tau::as_wff(t.op())) == t );
		CHECK( tau::get(tau::as_bf(x.op())) == x );
		CHECK( is_wff<node_t>(h) );
		CHECK( op_is<node_t>(h, tau::wff_and) );
		CHECK( op_is<node_t, tau::wff_and>(h) );
		CHECK( op_is<node_t>(tau::wff_and)(h) );
	}

	TEST_CASE("a term handle and its type") {
		tref h = parse_bf_or_fail("x:sbf & y");
		const tau& t = tau::get(h);
		CHECK( t.is_bf() );
		CHECK( t.op_is(tau::bf_and) );
		CHECK( t.handle_type() == sbf_type_id<node_t>() );
		CHECK( tau::get(tau::as_bf(t.op(), sbf_type_id<node_t>())) == t );
	}

	TEST_CASE("an operator built bare and finished") {
		tref x = parse_bf_or_fail("x:sbf");
		tref bare = tau::get_bare(tau::bf_eq, x, x);
		CHECK( tau::get(bare).is(tau::bf_eq) );
		CHECK( tau::get(bare).children_size() == 2 );
		CHECK( tau::get(tau::finish_wff(bare)).equals_T() );
	}
}

TEST_SUITE("traverser") {

	TEST_CASE("steps that name no wrapper") {
		tref h = parse_wff_or_fail("ex x x = y && fex z z x = 0");
		CHECK( (tt(h) | tt::op_of(tau::wff_ex)) );
		CHECK( !(tt(h) | tt::op_of(tau::wff_and)) );
		CHECK( (tt(h) | tt::op | tt::second | tt::op_of(tau::wff_and)) );
		tref eq = tt(h) | tt::op | tt::second | tt::op | tt::first
			| tt::ref;
		REQUIRE( eq );
		CHECK( (tt(eq) | tt::op_of(tau::bf_eq) | tt::bf_child) );
		CHECK( (tt(eq) | tt::op | tt::bf_children).size() == 2 );
	}

	TEST_CASE("term handles never include a bound variable") {
		tref h = parse_wff_or_fail("ex x x = y && fex z z x = 0");
		const trefs top = select_top_bf<node_t>(h);
		// x, y, the fex term and 0, in tree order
		REQUIRE( top.size() == 4 );
		CHECK( tau::get(top[0]).op_is(tau::variable) );
		CHECK( tau::get(top[2]).op_is(tau::bf_fex) );
		CHECK( tau::get(top[3]).equals_0() );
		const trefs all = select_all_bf<node_t>(h);
		size_t vars = 0;
		for (tref t : all) if (tau::get(t).op_is(tau::variable)) ++vars;
		// the uses of x, y and z
		CHECK( vars == 3 );
		for (tref t : all) CHECK( tau::get(t).is_bf() );
		CHECK( select_top_wff<node_t>(h).size() == 1 );
		CHECK( select_all_wff<node_t>(h).size() >= 4 );
	}
}

TEST_SUITE("core") {

	TEST_CASE("every operator keeps the type it has with the wrappers") {
		tref h = spec("x:sbf = 0 && y:sbf != 0.");
		const size_t sbf = sbf_type_id<node_t>();
		CHECK( tau::get(find(h, tau::bf_eq)).get_ba_type() == sbf );
		CHECK( tau::get(find(h, tau::bf_neq)).get_ba_type() == sbf );
		CHECK( tau::get(find(h, tau::wff_and)).get_ba_type() == 0 );
		tref n = spec("!(x:sbf = 0).");
		CHECK( tau::get(find(n, tau::wff_neg)).get_ba_type() == 0 );
		tref q = spec("ex x x:sbf = 0.");
		CHECK( tau::get(find(q, tau::wff_ex)).get_ba_type() == sbf );
	}

	TEST_CASE("printed and parsed again, a spec is the same tree") {
		for (const char* src : printable) {
			CAPTURE(src);
			tref t = spec(src);
			const std::string s = tau::get(t).to_str();
			CAPTURE(s);
			auto again = tau::get(s);
			REQUIRE( again.has_value() );
			CHECK( tau::get(again.value()) == tau::get(t) );
		}
	}

	TEST_CASE("a root that is a quantifier or a variable") {
		tref q = parse_wff_or_fail("all x ex y x = y");
		CHECK( tau::get(q).op_is(tau::wff_all) );
		tref x = parse_bf_or_fail("x");
		CHECK( tau::get(x).op_is(tau::variable) );
		CHECK( tau::get(x).get_ba_type() != 0 );
	}
}

TEST_SUITE("hooks") {

	TEST_CASE("constants fold to the typed 0 and 1") {
		tref z = parse_bf_or_fail("{0}:sbf");
		CHECK( tau::get(z).equals_0() );
		CHECK( tau::get(z).get_ba_type() == sbf_type_id<node_t>() );
		tref o = parse_bf_or_fail("{1}:sbf & x");
		CHECK( tau::get(o).op_is(tau::variable) );
		tref d = parse_bf_or_fail("x:sbf | x'");
		CHECK( tau::get(d).equals_1() );
		CHECK( tau::get(d).get_ba_type() == sbf_type_id<node_t>() );
	}

	TEST_CASE("a rule that returns an operand keeps the right sibling") {
		tref h = parse_wff_or_fail("(T && x = 0) || y = 0");
		CHECK( tau::get(h).op_is(tau::wff_or) );
		CHECK( tau::get(h).op_tree().children_size() == 2 );
		CHECK( tau::get(h).op_tree()[0].op_is(tau::bf_eq) );
		CHECK( tau::get(h).op_tree()[1].op_is(tau::bf_eq) );
	}
}

TEST_SUITE("boolean skeleton") {

	TEST_CASE("replace_boolean leaves a bound variable bound") {
		tref t = parse_bf_or_fail("fex x x & y");
		tref x = parse_bf_or_fail("x");
		tref r = replace_boolean<node_t>(t, x,
			tau::_1(tau::get(x).get_ba_type()));
		CHECK( tau::get(r).op_is(tau::bf_fex) );
		CHECK( tau::get(r).op_tree()[0].is(tau::variable) );
	}
}

TEST_SUITE("sibling") {

	// A key taken as the first operand of a conjunction is found with the
	// same formula taken as the second operand of another one.
	TEST_CASE("a subtree map finds a formula whatever its right sibling") {
		tref a = parse_wff_or_fail("x = 0");
		tref b = parse_wff_or_fail("y = 0");
		tref c = parse_wff_or_fail("z = 0");
		tref ab = nullptr, ca = nullptr;
		{
			use_hooks_guard<node_t> hooks_off(false);
			ab = tau::build_wff_and(a, b);
			ca = tau::build_wff_and(c, a);
		}
		tref first = tau::get(ab).op_tree().first();
		tref second = tau::get(ca).op_tree().second();
		REQUIRE( tau::get(first).right_sibling() != nullptr );
		REQUIRE( tau::get(second).right_sibling() == nullptr );
		subtree_map<node_t, int> m;
		m[first] = 1;
		CHECK( m.contains(second) );
		CHECK( first != second );
		CHECK( tau::trim_right_sibling(first) == second );
	}

	// A memoized traversal result takes the right sibling of the node it
	// stands for, so an atom with two equal operands, built without hooks,
	// is not rebuilt (and folded) when another node of its formula changes.
	TEST_CASE("a replacement keeps an atom built without hooks") {
		tref x = parse_bf_or_fail("x");
		tref a = parse_wff_or_fail("y = 0");
		tref b = parse_wff_or_fail("z = 0");
		tref fm = nullptr;
		{
			use_hooks_guard<node_t> hooks_off(false);
			fm = tau::build_wff_and(a, tau::build_bf_eq(x, x));
		}
		subtree_map<node_t, tref> changes{ { a, b } };
		tref r = rewriter::replace<node_t>(fm, changes);
		auto equal_sides = [](tref n) {
			const auto& t = tau::get(n);
			return t.is_wff() && t.op_is(tau::bf_eq)
				&& tau::subtree_equals(t.op_tree().first(),
					t.op_tree().second());
		};
		CHECK( tau::get(r).find_top(equal_sides) != nullptr );
		CHECK( tau::get(r).find_top([&](tref n) {
			return tau::subtree_equals(n, b); }) != nullptr );
	}
}
