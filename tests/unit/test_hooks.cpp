// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Exercise the construction hooks through the parser or by building just
// the outer node. Interned references pin the exact tree and right sibling.

#include "test_init.h"
#include "test_tau_helpers.h"

using tau_api = api<node_t>;

namespace {

tref fm(const char* src) {
	auto f = tau_api::get_formula(src);
	REQUIRE(f.has_value());
	return f.value();
}

// Whether @p n is the comparison or the term @p nt of @p a and @p b as
// written.
bool kept_as_written(tref n, size_t nt, tref a, tref b) {
	using tau = tree<node_t>;
	const tau& t = tau::get(n);
	return t.child_is(nt) && t[0][0] == tau::get(a)
		&& t[0][1] == tau::get(b);
}

} // namespace

TEST_CASE("negating a raw clock comparison with the numeral first") {
	tref t = tau::get(tau::ctnvar, "t"), k = tau::get_num(3);
	auto check = [&](node_t::type op, tref expected) {
		tref c = tau::get(tau::constraint, tau::get(op, k, t));
		tref raw = tau::get_raw(node_t(tau::wff), &c, 1);
		CHECK(tau::build_wff_neg(raw) == expected);
	};
	check(tau::ctn_gt, tau::build_wff_ctn_gteq(t, k));
	check(tau::ctn_gteq, tau::build_wff_ctn_gt(t, k));
	check(tau::ctn_lt, tau::build_wff_ctn_lteq(t, k));
	check(tau::ctn_lteq, tau::build_wff_ctn_lt(t, k));
}

TEST_CASE("the negation of one step of the clock is two bounds") {
	tref t = tau::get(tau::ctnvar, "t"), k = tau::get_num(3);
	tref at = tau::build_wff_ctn_eq(t, k), off = tau::build_wff_ctn_neq(t, k);
	CHECK(tau::build_wff_neg(at) == off);
	CHECK(tau::build_wff_neg(off) == at);
	CHECK(tau::get(tau::build_wff_or(at, off)).equals_T());
	CHECK(tau::get(tau::build_wff_and(off, at)).equals_F());
	tref lone = tau::build_wff_ctn_gteq(t, k);
	CHECK(!tau::get(tau::build_wff_or(at, lone)).equals_T());
}

TEST_SUITE("hooks: wff_imply") {

	TEST_CASE("F -> $X ::= T") {
		CHECK(fm("F -> x = 0") == fm("T"));
	}
	TEST_CASE("T -> $X ::= $X") {
		CHECK(fm("T -> x = 0") == fm("x = 0"));
	}
	TEST_CASE("$X -> F ::= ! $X") {
		CHECK(fm("(x = 0) -> F") == fm("!(x = 0)"));
	}
	TEST_CASE("$X -> T ::= T") {
		CHECK(fm("(x = 0) -> T") == fm("T"));
	}
	TEST_CASE("$X -> $X ::= T") {
		CHECK(fm("(x = 0) -> (x = 0)") == fm("T"));
	}
	TEST_CASE("a non-degenerate implication is left as-is") {
		CHECK(fm("(x = 0) -> (y = 0)") != fm("T"));
		CHECK(fm("(x = 0) -> (y = 0)") != fm("F"));
	}
}

TEST_SUITE("hooks: wff_rimply") {

	// $X <- $Y is built as $Y -> $X, so a non-degenerate reverse implication
	// must be tref-identical to the equivalent forward implication with
	// swapped operands.
	TEST_CASE("$X <- $Y ::= $Y -> $X") {
		CHECK(fm("(x = 0) <- (y = 0)") == fm("(y = 0) -> (x = 0)"));
	}
	// `<-` shares the rules of `->` with its operands swapped.
	TEST_CASE("F <- $X ::= ! $X") {
		CHECK(fm("F <- (x = 0)") == fm("!(x = 0)"));
	}
	TEST_CASE("$X <- T ::= $X") {
		CHECK(fm("(x = 0) <- T") == fm("x = 0"));
	}
	TEST_CASE("T <- $X ::= T") {
		CHECK(fm("T <- (x = 0)") == fm("T"));
	}
	TEST_CASE("$X <- F ::= T") {
		CHECK(fm("(x = 0) <- F") == fm("T"));
	}
	TEST_CASE("$X <- $X ::= T") {
		CHECK(fm("(x = 0) <- (x = 0)") == fm("T"));
	}
}

TEST_SUITE("hooks: wff_equiv") {

	TEST_CASE("parity keeps the sibling of a bound fold only") {
		tref sibling = fm("x = 0");
		auto fold = [&](node_t::type op, tref a, tref b) {
			tref child = tau::get(op, a, b);
			return tau::get(tau::wff, &child, 1, sibling);
		};
		tref f = tau::_F(), t = tau::_T();
		CHECK(fold(tau::wff_xor, f, f) == tau::get(f, sibling));
		CHECK(fold(tau::wff_xor, t, t) == f);
		CHECK(fold(tau::wff_equiv, t, t) == tau::get(t, sibling));
		CHECK(fold(tau::wff_equiv, f, f) == tau::get(t, sibling));
	}

	TEST_CASE("F <-> $X ::= ! $X") {
		CHECK(fm("F <-> (x = 0)") == fm("!(x = 0)"));
	}
	TEST_CASE("T <-> $X ::= $X") {
		CHECK(fm("T <-> (x = 0)") == fm("x = 0"));
	}
	TEST_CASE("$X <-> F ::= ! $X") {
		CHECK(fm("(x = 0) <-> F") == fm("!(x = 0)"));
	}
	TEST_CASE("$X <-> T ::= $X") {
		CHECK(fm("(x = 0) <-> T") == fm("x = 0"));
	}
	TEST_CASE("$X <-> $X ::= T") {
		CHECK(fm("(x = 0) <-> (x = 0)") == fm("T"));
	}
	TEST_CASE("$X <-> ! $X ::= F") {
		CHECK(fm("(x = 0) <-> !(x = 0)") == fm("F"));
	}
	TEST_CASE("! $X <-> $X ::= F") {
		CHECK(fm("!(x = 0) <-> (x = 0)") == fm("F"));
	}
	// A chain of `<->` and `^^` is one exclusive or: operands that occur
	// twice cancel, a negation or a `<->` flips the parity.
	TEST_CASE("chain: $X <-> $Y <-> $X ::= $Y") {
		CHECK(fm("(x = 0) <-> (y = 0) <-> (x = 0)") == fm("y = 0"));
		CHECK(fm("(x = 0) <-> ((y = 0) <-> (x = 0))") == fm("y = 0"));
	}
	TEST_CASE("chain: ! $X <-> $Y <-> $X ::= ! $Y") {
		CHECK(fm("!(x = 0) <-> (y = 0) <-> (x = 0)") == fm("!(y = 0)"));
	}
	TEST_CASE("chain: ($X <-> $Y) ^^ $X ::= ! $Y") {
		CHECK(fm("((x = 0) <-> (y = 0)) ^^ (x = 0)") == fm("!(y = 0)"));
	}
	TEST_CASE("chain: $X ^^ $Y ^^ $X ::= $Y") {
		CHECK(fm("(x = 0) ^^ (y = 0) ^^ (x = 0)") == fm("y = 0"));
	}
	TEST_CASE("chain: grouping of four distinct operands does not matter") {
		CHECK(fm("(((x = 0) <-> (y = 0)) <-> (z = 0)) <-> (w = 0)")
			== fm("(x = 0) <-> (((y = 0) <-> (z = 0)) <-> (w = 0))"));
	}
	TEST_CASE("chain: a flat chain of seven pairs ::= T") {
		CHECK(fm("x1 = 0 <-> x2 = 0 <-> x3 = 0 <-> x4 = 0 <-> x5 = 0"
			" <-> x6 = 0 <-> x7 = 0 <-> x1 = 0 <-> x2 = 0 <-> x3 = 0"
			" <-> x4 = 0 <-> x5 = 0 <-> x6 = 0 <-> x7 = 0") == fm("T"));
	}
}

TEST_SUITE("hooks: wff_conditional") {

	TEST_CASE("F ? $X : $Y ::= $Y") {
		CHECK(fm("F ? (x = 0) : (y = 0)") == fm("y = 0"));
	}
	TEST_CASE("T ? $X : $Y ::= $X") {
		CHECK(fm("T ? (x = 0) : (y = 0)") == fm("x = 0"));
	}
	TEST_CASE("$X ? $Y : $Y ::= $Y") {
		CHECK(fm("(z = 0) ? (x = 0) : (x = 0)") == fm("x = 0"));
	}
	TEST_CASE("a non-degenerate conditional is left as-is") {
		tref c = fm("(z = 0) ? (x = 0) : (y = 0)");
		CHECK(c != fm("x = 0"));
		CHECK(c != fm("y = 0"));
	}
}

// NF-1's explanation (src/hooks.tmpl.h:1145 for wff_lt, :1264 for wff_lteq)
// documents that `<`/`<=` have a bitvector-specific definition, but expand
// into a generic Boolean-algebra formula for every other (non-bv) type:
//   $X < $Y  ::= ($X & !$Y) = 0 && $X != $Y
//   $X <= $Y ::= ($X & !$Y) = 0
// Plain, untyped variables in this node pack default to a non-bv type, so
// `x < y` never even reaches the bitvector fast path.
TEST_SUITE("hooks: wff_lt / wff_lteq (non-bv expansion)") {

	TEST_CASE("$X < $Y ::= ($X & !$Y) = 0 && $X != $Y for non-bv types") {
		CHECK(fm("x < y") == fm("(x & y') = 0 && x != y"));
	}
	TEST_CASE("$X <= $Y ::= ($X & !$Y) = 0 for non-bv types") {
		CHECK(fm("x <= y") == fm("(x & y') = 0"));
	}
	TEST_CASE("$X < $X ::= F") {
		CHECK(fm("x < x") == fm("F"));
	}
	TEST_CASE("$X <= $X ::= T") {
		CHECK(fm("x <= x") == fm("T"));
	}
}

// A constant pair of two distinct concrete types is a type clash: every
// constant rule of `=` and `!=` keeps the atom for type inference to report,
// instead of deciding it.
TEST_SUITE("hooks: wff_eq / wff_neq constant pairs") {

	using tau = tree<node_t>;

	TEST_CASE("constants of one type are decided") {
		const size_t s = sbf_type_id<node_t>();
		tref one = tau::build_bf_t_type(s), zero = tau::build_bf_f_type(s);
		CHECK(tau::build_bf_eq(one, zero) == tau::_F());
		CHECK(tau::build_bf_eq(zero, one) == tau::_F());
		CHECK(tau::build_bf_eq(zero, zero) == tau::_T());
		CHECK(tau::build_bf_neq(one, zero) == tau::_T());
	}
	TEST_CASE("constants of two types keep the atom") {
		const size_t s = sbf_type_id<node_t>(), t = tau_type_id<node_t>();
		tref one = tau::build_bf_t_type(s), zero = tau::build_bf_f_type(t);
		for (tref atom : { tau::build_bf_eq(one, zero),
			tau::build_bf_eq(zero, one), tau::build_bf_neq(one, zero),
			tau::build_bf_neq(zero, one) })
		{
			CHECK(atom != tau::_F());
			CHECK(atom != tau::_T());
			const bool kept = tau::get(atom).child_is(tau::bf_eq)
				|| tau::get(atom).child_is(tau::bf_neq);
			CHECK(kept);
		}
	}
}

// The hooks keep a Boolean operator on constants spelled; an equation of
// constants alone asks the owning algebra.
TEST_SUITE("hooks: BA constants") {

	using tau = tree<node_t>;

	TEST_CASE("a formula beside the same formula in a tau constant") {
		tref both = fm("x:tau = (1:tau & { o1[0]:sbf = 0 }:tau)"
			" && (T && o1[0]:sbf = 0)");
		CHECK_EQ(tau::get(both).to_str(),
			"x = { o1[0]:sbf = 0 }:tau && o1[0]:sbf = 0");
	}

	TEST_CASE("two bounds take the known type, a lone absorber keeps its own") {
		const size_t s = sbf_type_id<node_t>();
		tref x = parse_bf_or_fail("x:sbf");
		tref zero = tau::get(tau::bf, tau::get(tau::bf_f));
		tref one = tau::get(tau::bf, tau::get(tau::bf_t));
		CHECK(tau::build_bf_and(zero, tau::_1(s)) == tau::_0(s));
		CHECK(tau::build_bf_or(tau::_0(s), one) == tau::_1(s));
		CHECK(tau::build_bf_xor(one, tau::_1(s)) == tau::_0(s));
		CHECK(tau::build_bf_and(zero, x) == zero);
		CHECK(tau::build_bf_or(x, one) == one);
		CHECK(tau::build_bf_xor(one, x) == tau::build_bf_neg(x));
	}

	// Built without hooks, `{1}:sbf` stays a constant equal to 1.
	TEST_CASE("{c} = 1 and {c} != 1 are decided") {
		const size_t s = sbf_type_id<node_t>();
		tref one = tau::build_bf_t_type(s);
		tref a = parse_bf_or_fail("{a}:sbf");
		tref k = parse_bf_or_fail("{1}:sbf", false);
		REQUIRE(tau::get(k).child_is(tau::ba_constant));
		CHECK(tau::build_bf_eq(k, one) == tau::_T());
		CHECK(tau::build_bf_eq(a, one) == tau::_F());
		CHECK(tau::build_bf_neq(k, one) == tau::_F());
		CHECK(tau::build_bf_neq(a, one) == tau::_T());
	}
	TEST_CASE("{c} = {d} and {c} != {d} are decided") {
		tref a = parse_bf_or_fail("{a}:sbf");
		tref b = parse_bf_or_fail("{b}:sbf");
		CHECK(tau::build_bf_eq(a, a) == tau::_T());
		CHECK(tau::build_bf_eq(a, b) == tau::_F());
		CHECK(tau::build_bf_neq(a, a) == tau::_F());
		CHECK(tau::build_bf_neq(a, b) == tau::_T());
	}
	TEST_CASE("{c} & {d} stays a product of two constants until fused") {
		tref t = parse_bf_or_fail("{a}:sbf & {b}:sbf");
		REQUIRE(tau::get(t).child_is(tau::bf_and));
		CHECK(tau::get(t)[0][0].child_is(tau::ba_constant));
		CHECK(tau::get(t)[0][1].child_is(tau::ba_constant));
		CHECK(fuse_constants<node_t>(t) == parse_bf_or_fail("{a & b}:sbf"));
	}
	TEST_CASE("{c}' = 0 is decided once fused") {
		tref na = tau::build_bf_neg(parse_bf_or_fail("{a}:sbf"));
		tref eq = tau::build_bf_eq_0(na);
		tref neq = tau::build_bf_neq_0(na);
		CHECK(tau::get(eq).child_is(tau::bf_eq));
		CHECK(tau::get(neq).child_is(tau::bf_neq));
		CHECK(fuse_constants<node_t>(eq) == tau::_F());
		CHECK(fuse_constants<node_t>(neq) == tau::_T());
	}
}

// With 0 the bottom and 1 the top of a Boolean algebra, an order comparison
// with one constant operand is an equation; `a op b` and its mirror
// `b op' a` give the same one. The rules give no `!=`, so `<` and `!<=` keep
// the Boolean-lattice definition: `a < b` is `a & b' = 0 && a != b`.
TEST_SUITE("hooks: order comparisons with a constant operand") {

	TEST_CASE("< and its mirror >") {
		CHECK(fm("0 < x") == fm("x != 0"));
		CHECK(fm("x > 0") == fm("x != 0"));
		CHECK(fm("x < 1") == fm("x != 1"));
		CHECK(fm("1 > x") == fm("x != 1"));
	}
	TEST_CASE("!< and its mirror !>") {
		CHECK(fm("0 !< x") == fm("x = 0"));
		CHECK(fm("x !> 0") == fm("x = 0"));
		CHECK(fm("x !< 1") == fm("x' = 0"));
		CHECK(fm("1 !> x") == fm("x' = 0"));
	}
	TEST_CASE("<= and its mirror >=") {
		CHECK(fm("x <= 0") == fm("x = 0"));
		CHECK(fm("0 >= x") == fm("x = 0"));
		CHECK(fm("1 <= x") == fm("x' = 0"));
		CHECK(fm("x >= 1") == fm("x' = 0"));
	}
	TEST_CASE("!<= and its mirror !>=") {
		CHECK(fm("x !<= 0") == fm("x != 0"));
		CHECK(fm("0 !>= x") == fm("x != 0"));
		CHECK(fm("1 !<= x") == fm("x' != 0"));
		CHECK(fm("x !>= 1") == fm("x' != 0"));
	}
	TEST_CASE("the trivial sides are T or F") {
		CHECK(fm("x < 0") == fm("F"));
		CHECK(fm("0 > x") == fm("F"));
		CHECK(fm("x <= 1") == fm("T"));
		CHECK(fm("1 >= x") == fm("T"));
		CHECK(fm("0 !<= x") == fm("F"));
		CHECK(fm("x !>= 0") == fm("F"));
	}
}

// A comparison or a term `|`, `&`, `^` whose operands carry two distinct
// concrete types is kept as written, neither decided nor rewritten.
TEST_SUITE("hooks: comparisons of two concrete types") {

	using tau = tree<node_t>;

	TEST_CASE("{c} = 0 and {c} != 1 are kept") {
		const size_t t = tau_type_id<node_t>();
		tref a = parse_bf_or_fail("{a}:sbf");
		tref zero = tau::build_bf_f_type(t), one = tau::build_bf_t_type(t);
		CHECK(kept_as_written(tau::build_bf_eq(a, zero), tau::bf_eq,
			a, zero));
		CHECK(kept_as_written(tau::build_bf_neq(a, one), tau::bf_neq,
			a, one));
	}
	TEST_CASE("an order comparison with a 0 or 1 side is kept") {
		const size_t t = tau_type_id<node_t>();
		tref x = parse_bf_or_fail("x:sbf");
		tref a = parse_bf_or_fail("{a}:sbf");
		tref zero = tau::build_bf_f_type(t), one = tau::build_bf_t_type(t);
		CHECK(kept_as_written(tau::build_bf_lteq(x, zero), tau::bf_lteq,
			x, zero));
		CHECK(kept_as_written(tau::build_bf_lt(a, one), tau::bf_lt,
			a, one));
	}
	TEST_CASE("an order comparison of two terms is kept") {
		tref x = parse_bf_or_fail("x:sbf");
		tref y = parse_bf_or_fail("y:tau");
		CHECK(kept_as_written(tau::build_bf_lt(x, y), tau::bf_lt, x, y));
		CHECK(kept_as_written(tau::build_bf_lteq(x, y), tau::bf_lteq,
			x, y));
	}
	// Neither the operand alone, nor 0, 1, nor its complement.
	TEST_CASE("|, & and ^ with a 0 or 1 of another type are kept") {
		const size_t t = tau_type_id<node_t>();
		tref x = parse_bf_or_fail("x:sbf");
		for (tref k : { tau::build_bf_f_type(t), tau::build_bf_t_type(t) }) {
			CHECK(kept_as_written(tau::build_bf_or(x, k), tau::bf_or,
				x, k));
			CHECK(kept_as_written(tau::build_bf_or(k, x), tau::bf_or,
				k, x));
			CHECK(kept_as_written(tau::build_bf_and(x, k), tau::bf_and,
				x, k));
			CHECK(kept_as_written(tau::build_bf_and(k, x), tau::bf_and,
				k, x));
			CHECK(kept_as_written(tau::build_bf_xor(x, k), tau::bf_xor,
				x, k));
			CHECK(kept_as_written(tau::build_bf_xor(k, x), tau::bf_xor,
				k, x));
		}
	}
}
