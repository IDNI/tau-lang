// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_Bool_helpers.h"

// helper: parse a spec source into a tau tree without inference, and WITHOUT
// the automatic flatten-on-parse hook (get_options.flatten_adts, added by
// task 5) so that the explicit adt_flatten<node_t> call below is the thing
// actually under test here, not a no-op re-run of an already-flattened tree
// (adt_flatten's empty-registry fast path would otherwise make the second
// call vacuous once type_defs are already erased by the hook).
static result<tref> flat(const std::string& src) {
	result<tref> r;
	auto parsed = tau::get(src,
		{ .infer_ba_types = false, .flatten_adts = false });
	if (!parsed.has_value()) {
		r.merge(std::move(parsed));
		return r;
	}
	std::optional<tref> v = r.merge_take(adt_flatten<node_t>(parsed.value()));
	if (!v) return r;
	return r.with_value(std::move(*v));
}
// Flattening names a member variable by its whole path, one var_name `x.a`,
// and folds the member access `x.a` of an expected text into that name too,
// so both sides are the same tree.
static void check_flat(const std::string& src, const std::string& expected) {
	auto a = flat(src), b = flat(expected);
	REQUIRE(a.has_value()); REQUIRE(b.has_value());
	CHECK(tau::get(a.value()).to_str()
		== tau::get(b.value()).to_str());
}
// The same for functions, which are linked right after flattening: both texts as
// the parser gives them.
static std::string linked(const std::string& src) {
	auto r = tau::get(src, { .infer_ba_types = false });
	return r.has_value() ? tau::get(r.value()).to_str() : std::string();
}
static void check_linked(const std::string& src, const std::string& expected) {
	const std::string a = linked(src), b = linked(expected);
	REQUIRE(!b.empty());
	CHECK(a == b);
}
#define PT "type Point = {a: bool, b: bool}. "

TEST_SUITE("adt flatten") {
	// NOTE: the brief's first "member path" case (`PT "x:Point x.a = 0."`) is
	// self-acknowledged invalid syntax (`x:Point` and `x.a` on one bare
	// variable occurrence isn't how the grammar attaches an annotation to a
	// later occurrence) and is superseded by "annotation propagates in
	// scope" below, which exercises the same rewrite rule through valid
	// syntax (the annotation carried by the quantifier binder).
	TEST_CASE("annotation propagates in scope") {
		check_flat(PT "ex x:Point x.a = 0.", "ex x.a:bool, x.b:bool x.a = 0.");
	}
	TEST_CASE("tuple equality") {
		check_flat(PT "ex x:Point ex y:Point x = y.",
			"ex x.a:bool, x.b:bool ex y.a:bool, y.b:bool (x.a = y.a && x.b = y.b).");
	}
	TEST_CASE("tuple inequality with constant") {
		check_flat(PT "ex x:Point x != 0.",
			"ex x.a:bool, x.b:bool (x.a != 0 || x.b != 0).");
	}
	TEST_CASE("partial path equality") {
		check_flat("type Point = {a: bool, b: bool}. type Line = {p: Point, q: Point}. "
			"ex l:Line l.p = l.q.",
			"ex l.p.a:bool, l.p.b:bool, l.q.a:bool, l.q.b:bool "
			"(l.p.a = l.q.a && l.p.b = l.q.b).");
	}
	TEST_CASE("alias annotation")  { check_flat("type byte = bv[8]. ex x:byte x = 0.", "ex x:bv[8] x = 0."); }
	TEST_CASE("alias annotation on a constant") {
		auto t = flat("type byte = bv[8]. ex x:byte x = {3}:byte.");
		REQUIRE(t.has_value());
		const std::string s = tau::get(t.value()).to_str();
		CHECK(s.find("byte") == std::string::npos);
		CHECK(s.find(":bv[8]") != std::string::npos);
	}
	TEST_CASE("type defs erased")  { check_flat(PT "x = 0.", "x = 0."); }
	// errors -> nullptr
	TEST_CASE("untyped member access")       { CHECK(flat(PT "x.a = 0.").has_error()); }
	// (x has no ADT annotation anywhere in scope: 'a' could be any type's member)
	TEST_CASE("tuple var in bf op")          { CHECK(flat(PT "ex x:Point ex y:Point (x | y) = 0.").has_error()); }
	TEST_CASE("tuple var in inequality op")  { CHECK(flat(PT "ex x:Point ex y:Point x < y.").has_error()); }
	TEST_CASE("unknown member")              { CHECK(flat(PT "ex x:Point x.c = 0.").has_error()); }
	TEST_CASE("shape mismatch")              { CHECK(flat(PT "type Q = {a: bool}. ex x:Point ex y:Q x = y.").has_error()); }
	// C1 (final review): tuple equality's shape check used to compare only
	// member COUNT and pairwise BASE TYPES, so two same-arity, same-base-
	// type-per-position but otherwise unrelated tuples expanded positionally
	// instead of failing. The fix also compares each member's path SUFFIX
	// relative to the resolved prefix.
	TEST_CASE("cross-name same-arity equality fails") {
		// Same arity (2) and same base types (bool, bool) at each position,
		// but DIFFERENT member names -- the pre-fix positional check would
		// have accepted this and expanded x.a = y.c, x.b = y.d.
		CHECK(flat("type A = {a: bool, b: bool}. type B = {c: bool, d: bool}. "
			"ex x:A ex y:B x = y.").has_error());
	}
	TEST_CASE("cross-depth same-base-types equality fails") {
		// C's one member "p" splices A's own two members in, giving C the
		// SAME arity (2) and SAME base types (bool, bool) as A itself -- but
		// at different, differently-named member paths ("a"/"b" vs
		// "p.a"/"p.b"). The pre-fix positional check would have accepted
		// this too.
		CHECK(flat("type A = {a: bool, b: bool}. type C = {p: A}. "
			"ex x:A ex y:C x = y.").has_error());
	}
	TEST_CASE("cross-depth same-shape equality via a different route still expands") {
		// l.p (a partial path into Line reaching Point) and x (a bare
		// Point) reach the SAME member paths ("a"/"b") by different routes
		// -- this positive case (previously untested) confirms the new
		// structural check compares PATH SUFFIXES, not raw dotted names, so
		// this still expands correctly rather than being caught as a
		// false-positive mismatch.
		check_flat(
			"type Point = {a: bool, b: bool}. type Line = {p: Point, q: Point}. "
			"ex l:Line ex x:Point l.p = x.",
			"ex l.p.a:bool, l.p.b:bool, l.q.a:bool, l.q.b:bool "
			"ex x.a:bool, x.b:bool (l.p.a = x.a && l.p.b = x.b).");
	}
	TEST_CASE("a written tuple is compared by position") {
		check_flat("(x, y) = (u, v).", "x = u && y = v.");
		check_flat("(x, y) != (u, v).", "x != u || y != v.");
		check_flat("((x, y), z) = 0.", "x = 0 && y = 0 && z = 0.");
		check_flat(PT "ex x:Point x = (u, v).",
			"ex x.a:bool, x.b:bool (x.a = u && x.b = v).");
		check_flat(PT "ex x:Point (u, v) = x.",
			"ex x.a:bool, x.b:bool (u = x.a && v = x.b).");
		check_flat(PT "ex x:Point (x, u) = (v, x).",
			"ex x.a:bool, x.b:bool (x.a = v && x.b = x.a && u = x.b).");
	}
	TEST_CASE("a written tuple of another number of members fails") {
		CHECK(flat("(x, y) = (x, y, z).").has_error());
		CHECK(flat("(x, y) = z.").has_error());
		CHECK(flat(PT "ex x:Point x = (u, v, w).").has_error());
	}
	TEST_CASE("a tuple as an argument counts as its members") {
		check_flat("g((x, y)) = 0.", "g(x, y) = 0.");
		check_flat("g(z, ((x, y), z)) = 0.", "g(z, x, y, z) = 0.");
		check_flat(PT "ex x:Point g(x, (u, x)) = 0.",
			"ex x.a:bool, x.b:bool g(x.a, x.b, u, x.a, x.b) = 0.");
	}
	TEST_CASE("a transformation is a function for each value") {
#define F1 "f.r1:bf<bv[2]>[2->1]"
#define F2 "f.r2:bf<bv[2]>[2->1]"
		check_linked("ex f:bf<bv[2]>[2->2] all x, y f(x, y) = (y, x).",
			"ex " F1 ", " F2 " all x, y (" F1 "(x, y) = y && " F2 "(x, y) = x).");
		check_linked("ex f:bf<bv[2]>[2->2] f = 0.",
			"ex " F1 ", " F2 " (f.r1 = 0 && f.r2 = 0).");
		check_linked("ex f:bf<bv[2]>[2->2] f(f(0, 1)) = 0.",
			"ex " F1 ", " F2 " (" F1 "(" F1 "(0, 1), " F2 "(0, 1)) = 0 && "
				F2 "(" F1 "(0, 1), " F2 "(0, 1)) = 0).");
		check_linked("type A = bv[2]. type F = bf<A>[2->2]. "
				"ex f:F f(0, 1) = f:bf<bv[2]>[2->2](1, 0).",
			"ex " F1 ", " F2 " (" F1 "(0, 1) = " F1 "(1, 0) && "
				F2 "(0, 1) = " F2 "(1, 0)).");
#undef F1
#undef F2
	}
	TEST_CASE("a transformation out of its place fails") {
#define F "ex f:bf<bv[2]>[1->2] "
		CHECK(linked(F "f(0) = (0, 1).") != "");
		CHECK(linked(F "f(0, 1) = (0, 1).") == "");
		CHECK(linked(F "f(0) = (0, 1, 1).") == "");
		CHECK(linked(F "f(0) & f(1) = 0.") == "");
		CHECK(linked(F "f(0)' = 0.") == "");
		CHECK(linked(F "f(0) < f(1).") == "");
#undef F
	}
	TEST_CASE("conflicting annotations")     { CHECK(flat(PT "type Q = {a: bool}. ex x:Point x.a = 0 && x:Q x.a = 1.").has_error()); }
	TEST_CASE("idempotent") {
		auto once_r = flat(PT "ex x:Point x = 0.");
		REQUIRE(once_r.has_value());
		tref once = once_r.value();
		auto twice_r = adt_flatten<node_t>(once);
		REQUIRE(twice_r.has_value());
		CHECK(tau::get(once).to_str() == tau::get(twice_r.value()).to_str());
	}
	// Point declared on an earlier, separate parse (an htrefs/dynamic_ctx
	// pair shared the way a REPL session shares one across lines) keeps the
	// registry non-empty here even though THIS spec declares no type of
	// its own -- adt_registry::declares_locally is what still lets the
	// printed-and-reparsed output's stray dotted names pass through
	// unresolved, instead of adt_resolve_var mistaking them for a real,
	// unannotated member access and erroring.
	TEST_CASE("idempotent across a persisted type context (print + reparse)") {
		// Point's own declaration is captured from a spec that also has a
		// (trivial, unrelated) main formula -- adt_registry::build's own
		// spec argument requires one -- but the point of this test is
		// what defs/names carry forward into the SEPARATE calls below,
		// mirroring how a REPL/tau_spec session ever supplies a
		// session_type_defs entry: a `type` statement declared once, resolved
		// on a later, separate parse.
		htrefs defs;
		tau_dynamic_context names;
		// dynamic_ctx must be threaded through this first parse too, or its
		// dynamic type_name grammar growth (names) never happens, and
		// "Point" would not parse as a type_name in the later calls below.
		auto pspec_r = tau::get(PT "z = 0.",
			{ .parse = { .dynamic_ctx = &names },
			  .infer_ba_types = false, .flatten_adts = false });
		REQUIRE(pspec_r.has_value());
		tref pspec = pspec_r.value();
		using tt = tau::traverser;
		tref pdef = tt(pspec) | tau::spec | tau::definitions | tau::type_def | tt::ref;
		REQUIRE(pdef);
		defs.push_back(tau::geth(pdef));

		auto once_r = tau::get("ex x:Point x = 0.",
			{ .parse = { .dynamic_ctx = &names },
			  .infer_ba_types = false, .session_type_defs = &defs });
		REQUIRE(once_r.has_value());
		tref once = once_r.value();
		std::string printed = tau::get(once).to_str();

		auto twice_r = tau::get(printed,
			{ .parse = { .dynamic_ctx = &names },
			  .infer_ba_types = false, .session_type_defs = &defs });
		REQUIRE(twice_r.has_value());
		CHECK(tau::get(once).to_str() == tau::get(twice_r.value()).to_str());
	}
	TEST_CASE("rec_relation formals get their own scope, not the enclosing one") {
		// Two unrelated definitions each locally annotate a formal parameter
		// named "x" with a different registry type. Per design section 3,
		// pass 1, a ref formal's annotation is a valid ADT-typing source for
		// member paths used on it in that definition's own body -- but it
		// must not leak into the enclosing (here: global) scope, or these
		// two definitions' same-named-but-unrelated formals would
		// spuriously "conflict". This only asserts flattening succeeds (no
		// spurious conflict); it does not assert anything about the heads'
		// resulting shape -- see the "adt flatten refs" suite below (Task 6)
		// for the actual ref-arg expansion (`f(x:Point)` -> `f(x.a,x.b)`)
		// this scoping enables.
		CHECK(flat("type Point = {a: bool, b: bool}. type Q = {c: bool}. "
			"f(x:Point) := x.a = 0. g(x:Q) := x.c = 0. y = 0.").has_value());
	}
	TEST_CASE("bf_fex expands the binder per flat member") {
		check_flat(PT "(fex x:Point (x.a)) = 0.",
			"(fex x.a:bool, x.b:bool (x.a)) = 0.");
	}
	TEST_CASE("bf_fall expands the binder per flat member") {
		check_flat(PT "(fall x:Point (x.a)) = 0.",
			"(fall x.a:bool, x.b:bool (x.a)) = 0.");
	}
	TEST_CASE("wff_all expands like wff_ex") {
		check_flat(PT "all x:Point x = 0.",
			"all x.a:bool, x.b:bool (x.a = 0 && x.b = 0).");
	}
	TEST_CASE("tuple equality broadcasts against constant 1") {
		check_flat(PT "ex x:Point x = 1.",
			"ex x.a:bool, x.b:bool (x.a = 1 && x.b = 1).");
	}
	TEST_CASE("constant on the left broadcasts too") {
		// Parse hooks may canonicalize a constant-left equality before the
		// flattener sees it; both src and expected go through the same
		// hooks, so this pins the semantic outcome regardless of which of
		// adt_flatten_rewrite_equality's two broadcast branches actually
		// fires for the surface form.
		check_flat(PT "ex x:Point 0 = x.",
			"ex x.a:bool, x.b:bool (0 = x.a && 0 = x.b).");
	}
	TEST_CASE("two-sided tuple inequality expands to a disjunction") {
		check_flat(PT "ex x:Point ex y:Point x != y.",
			"ex x.a:bool, x.b:bool ex y.a:bool, y.b:bool "
			"(x.a != y.a || x.b != y.b).");
	}
	TEST_CASE("tuple against a plain non-constant term fails") {
		CHECK(flat(PT "ex x:Point x = z.").has_error());
	}
	TEST_CASE("member access through an alias type fails") {
		CHECK(flat("type byte = bv[8]. ex x:byte x.a = 0.").has_error());
	}
	TEST_CASE("member path past a leaf fails") {
		CHECK(flat(PT "ex x:Point x.a.b = 0.").has_error());
	}
	TEST_CASE("free tuple variable equality keeps annotations on every occurrence") {
		check_flat(PT "x:Point = x && x.a = 1.",
			"x.a:bool = x.a:bool && x.b:bool = x.b:bool && x.a:bool = 1.");
	}
	TEST_CASE("inner quantifier shadows an outer tuple type") {
		// Outer x:Point, inner x:Q -- the inner scope's own binder wins for
		// the inner body, the outer stays intact outside it (pass 1's
		// collect stops at a nested quantifier, so no spurious conflict).
		check_flat(PT "type Q = {c: bool}. "
			"ex x:Point (x.a = 0 && ex x:Q x.c = 0).",
			"ex x.a:bool, x.b:bool (x.a = 0 && ex x.c:bool x.c = 0).");
	}
	TEST_CASE("an inner binder of a scalar type hides an outer tuple") {
		// The inner x is a one-bit variable, not the outer Point.
		check_flat(PT "ex x:Point (x.a = 0 && ex x:bv[1] x = 1).",
			"ex x.a:bool, x.b:bool (x.a = 0 && ex x:bv[1] x = 1).");
	}
	TEST_CASE("an inner binder without a type hides an outer tuple") {
		check_flat(PT "ex x:Point (x.a = 0 && ex x x = 1).",
			"ex x.a:bool, x.b:bool (x.a = 0 && ex x x = 1).");
	}
	TEST_CASE("binding one member leaves the tuple with its original type") {
		CHECK(flat(PT "type Q = {a: bool}. "
			"ex x:Point (x.b = 0 && (ex x.a x:Q = 1)).").has_error());
		check_flat(PT "ex x (x.b = 0 && (ex x.a x:Point = 1)).",
			"ex x.a:bool, x.b:bool (x.b = 0 && "
			"(ex x.a:bool (x.a:bool = 1 && x.b:bool = 1))).");
	}
	TEST_CASE("a call below a function binder does not apply the enclosing tuple") {
		CHECK(flat(PT "ex f:Point (ex f:bf<sbf>[1->1] f(0) = 1).").has_value());
	}
	TEST_CASE("a formal of a scalar type hides a free tuple") {
		// The body's x is the one-bit formal, not the free Point x, so it
		// is not a tuple used outside an equality.
		CHECK(flat(PT "f(x:bv[1]) := x. x:Point = 0.").has_value());
	}
	TEST_CASE("a binder hides a variable of its name, not a stream") {
		auto r = flat(PT "ex o1:bv[1] (o1 = 1 && o1[t]:Point = 0).");
		REQUIRE(r.has_value());
		std::string printed = tau::get(r.value()).to_str();
		CHECK(printed.find("ex o1:bv[1]") != std::string::npos);
		CHECK(printed.find("o1[t].a") != std::string::npos);
	}
	TEST_CASE("a tuple annotation inside a scalar binder of its name fails") {
		CHECK(flat(PT "ex x:bv[1] (x = 1 && x:Point = 0).").has_error());
	}
	TEST_CASE("member access resolves through an outer scope") {
		// y is typed only in the OUTER binder; the inner quantifier binds
		// an unrelated z, and y.a in the inner body resolves through the
		// outer entry (the scope stack is searched innermost-out).
		check_flat(PT "ex y:Point ex z (z = 0 && y.a = 0).",
			"ex y.a:bool, y.b:bool ex z (z = 0 && y.a = 0).");
	}
	TEST_CASE("same member path, different base types fails") {
		// Reaches the "differ in member type" half of the C1 structural
		// check -- the cross-name/cross-depth cases above only ever hit
		// the path-mismatch half.
		CHECK(flat("type A = {m: bool}. type B = {m: bv[8]}. "
			"ex x:A ex y:B x = y.").has_error());
	}
	TEST_CASE("same base BA, different subtypes fails too") {
		// is_same_ba_type must distinguish bv[8] from bv[16].
		CHECK(flat("type A = {m: bv[8]}. type B = {m: bv[16]}. "
			"ex x:A ex y:B x = y.").has_error());
	}
	TEST_CASE("type defs erased under spec_multiline") {
		// spec_multiline (used e.g. for REPL scripting) inlines spec_part
		// directly, so type_def sits as a direct child alongside
		// rec_relation/input_def/output_def/main -- same erasure rule as
		// under `definitions`, exercised here via an explicit parse start
		// symbol since check_flat's normal `spec` start never produces a
		// spec_multiline node to erase from.
		tau::get_options opts{ .parse = { .start = tau::spec_multiline },
			.infer_ba_types = false, .flatten_adts = false };
		auto t_r = tau::get(std::string(PT "x = 0."), opts);
		REQUIRE(t_r.has_value());
		auto flattened_r = adt_flatten<node_t>(t_r.value());
		REQUIRE(flattened_r.has_value());
		CHECK(tau::get(flattened_r.value())
			.select_all(is<node_t, tau::type_def>).empty());
	}
	// The passes keep their own stacks: the depth of the tree is the nesting
	// the user writes, and one native frame per level overflowed the process
	// stack. The tree is built here, around a parsed formula, since the
	// parser does not read that nesting; 100000 levels overflow a native
	// stack of 8 MiB. Hooks stay off, as in the parser's tree conversion,
	// so that each level stays one wff node.
	TEST_CASE("a formula in 100000 parentheses flattens") {
		using tt = tau::traverser;
		auto parse = [](const std::string& src) -> tref {
			auto p_r = tau::get(src,
				{ .infer_ba_types = false, .flatten_adts = false });
			REQUIRE(p_r.has_value());
			return p_r.value();
		};
		const tref ok = parse(PT "ex x:Point x.a = 0.");
		const tref bad = parse(PT "ex x:Point x.c = 0.");
		use_hooks_guard<node_t> hooks_off(false);
		// the spec of @p parsed with its main formula under @p depth
		// levels of parentheses
		auto nest = [](tref parsed, size_t depth) -> tref {
			tref defs = tt(parsed) | tau::spec | tau::definitions | tt::ref;
			tref deep = tt(parsed) | tau::spec | tau::main | tau::wff | tt::ref;
			REQUIRE(defs);
			REQUIRE(deep);
			for (size_t i = 0; i < depth; ++i) deep = tau::get(tau::wff, deep);
			return tau::get(tau::spec, defs, tau::get(tau::main, deep));
		};
		// the main formula of @p spec under @p depth levels of parentheses
		auto unnest = [](tref spec, size_t depth) -> tref {
			tref m = tt(spec) | tau::main | tau::wff | tt::ref;
			for (size_t i = 0; m && i < depth; ++i)
				m = tau::get(m).child_is(tau::wff) ? tau::get(m).first() : nullptr;
			return m;
		};
		const size_t depth = 100000;
		// control: the same formula without the parentheses flattens
		auto shallow_r = adt_flatten<node_t>(nest(ok, 0));
		REQUIRE(shallow_r.has_value());
		tref expected = unnest(shallow_r.value(), 0);
		REQUIRE(expected);
		CHECK_FALSE(tau::subtree_equals(expected, unnest(nest(ok, 0), 0)));

		auto deep_r = adt_flatten<node_t>(nest(ok, depth));
		REQUIRE(deep_r.has_value());
		tref inner = unnest(deep_r.value(), depth);
		REQUIRE(inner);
		CHECK(tau::subtree_equals(inner, expected));

		// an error under the parentheses, inside the quantifier's scope,
		// is still the error
		CHECK(adt_flatten<node_t>(nest(bad, depth)).has_error());
	}
}

TEST_SUITE("adt flatten refs") {
	TEST_CASE("a bare zero cannot make a two-bit argument fit a Boolean parameter") {
		check_flat(PT "k(x:bv[2], y:bv[2]) := x != y. k[0](x:bool, y:Point) := x = y.a. "
			"k[n](x:bool, y:Point) := k[n-1](x, y). k({2}:bv[2], 0).",
			"k(x:bv[2], y:bv[2]) := x != y. k[0](x:bool, y.a:bool, y.b:bool) := x = y.a. "
			"k[n](x:bool, y.a:bool, y.b:bool) := k[n-1](x, y.a, y.b). k({2}:bv[2], 0).");
	}
	TEST_CASE("the scalar after a bare one must have the width the head takes") {
		check_flat(PT "type B = bv[2]. k(x:Point, y:B) := x.b = 1. "
			"k(x:bool, y:bv[3]) := x = 0. k(1, {2}:B).",
			"k(x.a:bool, x.b:bool, y:bv[2]) := x.b = 1. "
			"k(x:bool, y:bv[3]) := x = 0. k(1:bool, 1:bool, {2}:bv[2]).");
	}
	TEST_CASE("a member used as a scalar selects the head with its type") {
		check_flat(PT "k(x:bool, y:bool) := x = y. k(x:bv[2], y:Point) := y.a = 1. "
			"ex z:Point k(z.b, 0).",
			"k(x:bool, y:bool) := x = y. k(x:bv[2], y.a:bool, y.b:bool) := y.a = 1. "
			"ex z.a:bool, z.b:bool k(z.b, 0).");
	}
	TEST_CASE("the written members beside a bare argument constrain the head") {
		check_flat(PT "type Q = {a:bv[2], b:bv[2]}. k(x:Point, y:bool) := x.a = y. "
			"k(x:Q, y:Point) := x.a = 0. k((1:bool, 0:bool), 0).",
			"k(x.a:bool, x.b:bool, y:bool) := x.a = y. "
			"k(x.a:bv[2], x.b:bv[2], y.a:bool, y.b:bool) := x.a = 0. "
			"k(1:bool, 0:bool, 0).");
	}
	TEST_CASE("the later fixed point supplies every member of a bare argument") {
		check_flat(PT "k(z:bool) := z = 1. k[0](x:Point) := x.a = 0. "
			"k[n](x:Point) := k[n-1](x). k(0).",
			"k(z:bool) := z = 1. k[0](x.a:bool, x.b:bool) := x.a = 0. "
			"k[n](x.a:bool, x.b:bool) := k[n-1](x.a, x.b). k(0:bool, 0:bool).");
	}
	TEST_CASE("the parameter of a later definition types a literal at an earlier call") {
		check_flat(PT "h() := f(0). f(x:Point) := x.a = 0. h().",
			"h() := f(0:bool, 0:bool). f(x.a:bool, x.b:bool) := x.a = 0. h().");
	}
	TEST_CASE("formal and call site expand") {
		check_flat(PT "f(x:Point, v) := x.a = v && x.b = 0. ex y:Point f(y, 1).",
			"f(x.a:bool, x.b:bool, v) := x.a = v && x.b = 0. "
			"ex y.a:bool, y.b:bool f(y.a, y.b, 1).");
	}
	TEST_CASE("call with non-variable tuple arg fails") {
		// NOTE: the brief's own `f(y | y)` is not usable here -- `y | y`
		// (identical operand on both sides of `|`) folds to bare `y` during
		// PARSING itself (Boolean idempotence, before adt_flatten ever
		// runs), so the ref_arg the flattener would actually see is just a
		// plain variable, not an error case. `y'` (negation) has no such
		// self-folding and exercises the same "any other bf ... = error"
		// path (rule 5, via adt_flatten_rewrite_variable's k_partial
		// branch, reached through the ordinary generic recursive rewrite
		// that adt_flatten_rewrite_ref_args falls back to for a non-variable
		// ref_arg).
		CHECK(flat(PT "f(x:Point) := x.a = 0. ex y:Point f(y').").has_error());
	}
	TEST_CASE("tuple-typed ref result fails") {
		CHECK(flat(PT "f(v):Point := v = 0. f(0) = 0.").has_error());
	}
	TEST_CASE("tuple-typed capture fails") {
		// $X:Point is rejected at the grammar level already (capture has no
		// `typed` production, see Task 4/parser/tau.tgf's `capture` rule) --
		// flat() fails here because tau::get() itself returns no value, not
		// because of anything adt_flatten does.
		CHECK(flat(PT "ex x:Point $X:Point = x.").has_error());
	}
	TEST_CASE("capture binder with a declared type") {
		// a capture binder is a leaf with no head: flattening must keep it
		// as the binder and leave the quantifier otherwise unchanged
		check_flat(PT "ex $X $X = 0.", "ex $X $X = 0.");
		check_flat(PT "all $X $X = 0.", "all $X $X = 0.");
	}
	TEST_CASE("fp_fallback with tuple-typed content fails") {
		CHECK(flat(PT "g(v) := v = 0. ex x:Point (g(1) fallback x) = 0.").has_error());
	}
	TEST_CASE("alias-typed formal rewrites to alias target") {
		check_flat("type byte = bv[8]. f(x:byte) := x = 0. f(1) = 0.",
			"f(x:bv[8]) := x = 0. f(1) = 0.");
	}
	TEST_CASE("alias-typed ref result rewrites to alias target") {
		check_flat("type byte = bv[8]. f(v):byte := v = 0. f(0) = 0.",
			"f(v):bv[8] := v = 0. f(0) = 0.");
	}
	TEST_CASE("call site full member path reaching nested tuple expands") {
		check_flat(
			"type Point = {a: bool, b: bool}. type Line = {p: Point, q: Point}. "
			"h(w:Point) := w.a = 0. ex l:Line h(l.p).",
			"h(w.a:bool, w.b:bool) := w.a = 0. "
			"ex l.p.a:bool, l.p.b:bool, l.q.a:bool, l.q.b:bool h(l.p.a, l.p.b).");
	}
}

TEST_SUITE("adt io defs") {
	// Unlike every other suite in this file, these need an io_context, so
	// they call tau::get directly (mirroring test_io_context.cpp's own
	// construction style: a plain default-constructed io_context<node_t>)
	// rather than going through this file's flat()/check_flat() helpers,
	// which never pass one. `.infer_ba_types = false` isolates the
	// flattener's own ctx-mutation and tree-rewriting behaviour (this
	// task's actual responsibility) from whether the REWRITTEN dotted-name
	// io vars also survive inference/update_types end to end -- that full
	// pipeline is exercised by the interpreter integration tests (Task 8/10),
	// not here, matching how every other suite in this file already isolates
	// flattening from inference.
	TEST_CASE("tuple input def expands into context") {
		io_context<node_t> ctx;
		auto t_r = tau::get("type Point = {a: bool, b: bool}. p:Point := in console. "
			"always p[t] = 0.", { .infer_ba_types = false, .context = &ctx });
		REQUIRE(t_r.has_value());
		tref t = t_r.value();
		auto it = ctx.adt_streams.find(dict("p"));
		REQUIRE(it != ctx.adt_streams.end());
		CHECK(it->second.is_input);
		CHECK(it->second.stream_id == 0);
		REQUIRE(it->second.components.size() == 2);
		CHECK(it->second.components[0].path == std::vector<size_t>{dict("a")});
		CHECK(it->second.components[1].path == std::vector<size_t>{dict("b")});
		CHECK(ctx.inputs.size() == 2);      // members registered, root removed
		CHECK(ctx.outputs.empty());
		// Each member is registered under its own canonized io var handle
		// (see adt_stream_component::io_var's comment, io_context.h) --
		// built the same way the flattener itself builds it (looked up
		// through the map's own transparent comparator, rather than
		// comparing htref values with `==`, which is only pointer identity
		// on the underlying shared_ptr<htree> and not guaranteed to reflect
		// structural equality).
		tref a_var = build_canonized_io_var<node_t>("p.a");
		tref b_var = build_canonized_io_var<node_t>("p.b");
		CHECK(ctx.inputs.contains(a_var));
		CHECK(ctx.inputs.contains(b_var));
		CHECK(ctx.inputs.find(it->second.components[0].io_var) != ctx.inputs.end());
		CHECK(ctx.inputs.find(it->second.components[1].io_var) != ctx.inputs.end());
		// formula flattened member-wise, printed as "p[t].a" / "p[t].b":
		// internally the flattener folds the member name into the io_var's
		// OWN var_name ("p.a", offset unchanged -- see
		// adt_flatten_build_flat_var's comment, src/adt/adt_flatten.tmpl.h,
		// and adt_stream_component::io_var's comment, io_context.h, for why
		// -- in short, so canonize<node>, unmodified by this task, keeps
		// telling members apart), but the pretty-printer (tau_tree_printers.tmpl.h,
		// the `var_name`/`io_var` cases) special-cases a dotted var_name
		// under an io_var to print the base name, then the offset bracket,
		// then the dotted suffix -- restoring the design note's source form
		// and its re-parse round-trip (see the "io member occurrence
		// round-trips through print/reparse" test below).
		std::string printed = tau::get(t).to_str();
		CHECK(printed.find("p[t].a") != std::string::npos);
		CHECK(printed.find("p[t].b") != std::string::npos);
		CHECK(printed.find("p.a[t]") == std::string::npos);
		CHECK(printed.find("p.b[t]") == std::string::npos);
	}
	TEST_CASE("io member occurrence round-trips through print/reparse") {
		io_context<node_t> ctx1;
		auto t1_r = tau::get("type Point = {a: bool, b: bool}. p:Point := in console. "
			"always p[t].a = 0.", { .infer_ba_types = false, .context = &ctx1 });
		REQUIRE(t1_r.has_value());
		tref t1 = t1_r.value();
		std::string printed = tau::get(t1).to_str();
		// Direct print assertion: renders as "p[t].a", not the internal
		// folded-var_name form "p.a[t]".
		CHECK(printed.find("p[t].a") != std::string::npos);
		CHECK(printed.find("p.a[t]") == std::string::npos);

		// Re-parse the printed form. The printed spec no longer has "type
		// Point"/"p:Point := in console." (both already erased/dropped by
		// the first flatten), so this second parse's registry is empty --
		// adt_flatten's fast path leaves the tree untouched -- and "p[t].a"
		// re-parses as an ordinary (now non-ADT) io_var `p[t]` plus a
		// sibling `member_path` ".a", a DIFFERENT tree shape from the first
		// parse's folded "p.a[t]" io_var than what produced this text, yet
		// prints back out to the exact same text -- the round-trip property
		// that matters here (print . reparse . print == print), which is
		// what a `this`-stream spec-as-a-value round trip actually relies
		// on, not tree-shape identity.
		io_context<node_t> ctx2;
		auto t2_r = tau::get(printed, { .infer_ba_types = false, .context = &ctx2 });
		REQUIRE(t2_r.has_value());
		CHECK(tau::get(t2_r.value()).to_str() == printed);
	}
	TEST_CASE("tuple io def removed from tree") {
		io_context<node_t> ctx;
		auto t_r = tau::get("type Point = {a: bool, b: bool}. p:Point := in console. "
			"always p[t] = 0.", { .infer_ba_types = false, .context = &ctx });
		REQUIRE(t_r.has_value());
		CHECK(tau::get(t_r.value()).to_str().find("Point") == std::string::npos);
	}
	TEST_CASE("tuple output def registers under outputs") {
		io_context<node_t> ctx;
		auto t_r = tau::get("type Point = {a: bool, b: bool}. p:Point := out console. "
			"always p[t] = 0.", { .infer_ba_types = false, .context = &ctx });
		REQUIRE(t_r.has_value());
		auto it = ctx.adt_streams.find(dict("p"));
		REQUIRE(it != ctx.adt_streams.end());
		CHECK_FALSE(it->second.is_input);
		CHECK(ctx.outputs.size() == 2);
		CHECK(ctx.inputs.empty());
	}
	TEST_CASE("non-tuple io def is left alone") {
		// A registered type (Point) is present, so adt_flatten does NOT take
		// its empty-registry fast path and adt_flatten_rewrite_io_def does
		// run for "i:bool" -- exercising its "ordinary base type: untouched"
		// branch specifically (as opposed to the fast path skipping io defs
		// entirely, which a registry-less spec would instead exercise).
		io_context<node_t> ctx;
		auto t_r = tau::get("type Point = {a: bool, b: bool}. i:bool := in console. "
			"always i[t] = 0.", { .infer_ba_types = false, .context = &ctx });
		REQUIRE(t_r.has_value());
		tref t = t_r.value();
		CHECK(ctx.adt_streams.empty());
		CHECK(ctx.inputs.size() == 1); // the plain (non-ADT) root, untouched
		CHECK(tau::get(t).to_str().find("Point") == std::string::npos); // type_def still erased
	}
	TEST_CASE("alias-typed io def rewrites the annotation, stays one stream") {
		io_context<node_t> ctx;
		auto t_r = tau::get("type byte = bv[8]. i:byte := in console. always i[t] = 0.",
			{ .infer_ba_types = false, .context = &ctx });
		REQUIRE(t_r.has_value());
		tref t = t_r.value();
		CHECK(ctx.adt_streams.empty());
		CHECK(ctx.inputs.size() == 1); // still ONE root stream, not split into members
		CHECK(tau::get(t).to_str().find("byte") == std::string::npos); // alias rewritten away
	}
	// A tuple stream an earlier parse declared (a REPL line) resolves in a
	// later parse that only names it.
	TEST_CASE("tuple io def of an earlier parse resolves a later reference") {
		io_context<node_t> ctx;
		REQUIRE(tau::get("type Point = {a: bool, b: bool}. p:Point := in console. "
			"always p[t].a = 0.", { .infer_ba_types = false, .context = &ctx }).has_value());
		REQUIRE(ctx.adt_streams.size() == 1u);
		auto t_r = tau::get("type Point = {a: bool, b: bool}. always p[t] = 0.",
			{ .infer_ba_types = false, .context = &ctx });
		REQUIRE(t_r.has_value());
		const std::string s = tau::get(t_r.value()).to_str();
		CHECK(s.find("p[t].a") != std::string::npos);
		CHECK(s.find("p[t].b") != std::string::npos);
	}
	// C2 (final review): adt_flatten_rewrite_io_def erased the tuple root
	// from ctx.inputs/outputs but left its ctx.types entry (if any) behind.
	TEST_CASE("tuple io def root has no BA type entry after flattening") {
		io_context<node_t> ctx;
		auto t_r = tau::get("type Point = {a: bool, b: bool}. p:Point := in console. "
			"always p[t] = 0.", { .infer_ba_types = false, .context = &ctx });
		REQUIRE(t_r.has_value());
		tref root_var = build_canonized_io_var<node_t>("p");
		CHECK(ctx.type_of(root_var) == 0); // untyped: no phantom "p:Point" entry
	}
	// C2's actual live repro: the REPL's def_input_cmd/def_output_cmd path
	// (parser/tau.tgf's `cli` grammar) keeps the ORIGINAL, un-flattened def
	// node (still typed `Point`) in the tree for echo (see
	// adt_flatten_rewrite's `case tau::def_input_cmd` in adt_flatten.tmpl.h),
	// so -- unlike every other case in this suite, which parses with the
	// `spec`/`spec_multiline` start and .infer_ba_types = false -- this one
	// parses with the `cli` start and .infer_ba_types left at its true
	// default, exactly like the REPL's own make_cli (repl_evaluator.tmpl.h).
	// Before the fix, ordinary BA type inference resolved that surviving raw
	// copy's `typed: Point` annotation as if it were any other opaque custom
	// base type, and io_context::update_types then recreated the bare root's
	// ctx.types/ctx.inputs entries right after the flattener had erased them
	// -- all within this SAME parse -- so a later reference to the bare
	// root name (e.g. a separate REPL line's `i[t]`) would pick up a
	// phantom "Point" type.
	TEST_CASE("io member with a shift offset keeps the shift") {
		io_context<node_t> ctx;
		auto t_r = tau::get("type Point = {a: bool, b: bool}. p:Point := in console. "
			"always p[t] = p[t-1].", { .infer_ba_types = false, .context = &ctx });
		REQUIRE(t_r.has_value());
		tref t = t_r.value();
		std::string printed = tau::get(t).to_str();
		// The shifted occurrence's members keep the t-1 offset, printed
		// base-name-then-bracket-then-suffix like every io member.
		CHECK(printed.find("p[t-1].a") != std::string::npos);
		CHECK(printed.find("p[t-1].b") != std::string::npos);
		CHECK(printed.find("p.a[t-1]") == std::string::npos);
	}
	TEST_CASE("io def and variable occurrence with conflicting types fail") {
		io_context<node_t> ctx;
		CHECK(tau::get("type Point = {a: bool}. type Q = {c: bool}. "
			"p:Point := in console. always p[t]:Q = 0.",
			{ .infer_ba_types = false, .context = &ctx }).has_error());
	}
	TEST_CASE("output def with a member path head is rejected too") {
		// Same I4-alt rejection as test_adt_parsing.cpp's input-side case;
		// adt_flatten_check_io_def_head has a separate select_all pass per
		// def kind, so the output side needs its own case.
		CHECK(tau::get(std::string(
			"p.a := out console. always p[t].a = 0.")).has_error());
	}
	TEST_CASE("tuple io def without a context is dropped, parse survives") {
		auto t_r = tau::get("type Point = {a: bool}. p:Point := in console. "
			"always x = 0.", { .infer_ba_types = false });
		REQUIRE(t_r.has_value());
		tref t = t_r.value();
		std::string printed = tau::get(t).to_str();
		CHECK(printed.find("console") == std::string::npos); // def dropped
		CHECK(printed.find("Point") == std::string::npos);   // type_def erased
	}
	TEST_CASE("re-declaring a root as non-tuple retires the stale layout") {
		io_context<node_t> ctx;
		// First parse: p is a tuple stream.
		REQUIRE(tau::get("type Point = {a: bool, b: bool}. p:Point := in console. "
			"always p[t] = 0.", { .infer_ba_types = false, .context = &ctx })
			.has_value());
		REQUIRE(ctx.adt_streams.contains(dict("p")));
		// Second parse, SAME ctx: p re-declared plain. The registry must be
		// non-empty (any type_def) or the empty-registry fast path would
		// skip the io-def rewrite entirely -- hence the unused type Q.
		REQUIRE(tau::get("type Q = {z: bool}. p:bool := in console. "
			"always p[t] = 0.", { .infer_ba_types = false, .context = &ctx })
			.has_value());
		CHECK(!ctx.adt_streams.contains(dict("p"))); // stale layout retired
	}
	TEST_CASE("an un-annotated re-declaration keeps the layout for the formulas of its own spec") {
		io_context<node_t> ctx;
		REQUIRE(tau::get("type Point = {a: bool}. p:Point := in console. "
			"always p[t].a = 0.", { .infer_ba_types = false, .context = &ctx })
			.has_value());
		REQUIRE(ctx.adt_streams.contains(dict("p")));
		// Second parse, SAME ctx: p re-declared without an annotation in
		// the same spec as a member access; the stream keeps its tuple
		// type, so p[t].a resolves.
		REQUIRE(tau::get("type Point = {a: bool}.\n"
			"p := in file(\"x.in\").\nalways p[t].a = 0.",
			{ .infer_ba_types = false, .context = &ctx }).has_value());
		auto it = ctx.adt_streams.find(dict("p"));
		REQUIRE(it != ctx.adt_streams.end());
		CHECK(dict(it->second.stream_id) == "x.in");
	}
	TEST_CASE("re-declaring a tuple root is last-def-wins, like a plain stream") {
		// Regression test for a defect found 2026-08-17: a plain stream
		// re-declared in one spec is last-def-wins (process_io_def
		// overwrites the root's entry during construction), but a TUPLE
		// root used to end up on stream_id 0 (console): the FIRST def's
		// adt_flatten_rewrite_io_def consumed the root's inputs entry
		// (already holding the LAST def's file id) and erased it, so the
		// SECOND def's rewrite found no root entry and defaulted to 0 --
		// silently rerouting a file-declared stream to the console. Fixed
		// by falling back to the prior layout's own stream id when the
		// root entry is already consumed (adt_flatten_rewrite_io_def,
		// src/adt/adt_flatten.tmpl.h).
		io_context<node_t> ctx;
		REQUIRE(tau::get("type Point = {a: bool}.\n"
			"p:Point := in file(\"x.in\").\np:Point := in file(\"y.in\").\n"
			"always p[t].a = 0.",
			{ .infer_ba_types = false, .context = &ctx })
			.has_value());
		auto it = ctx.adt_streams.find(dict("p"));
		REQUIRE(it != ctx.adt_streams.end());
		CHECK(dict(it->second.stream_id) == "y.in"); // last def wins
	}
	TEST_CASE("flattened members get their own inferred BA types") {
		// Unlike the rest of this suite, inference is ON (default options):
		// the point is the SEAM -- the flattener's per-member annotations
		// and registrations must come out of infer_ba_types/update_types as
		// one correct ctx.types entry per member, each with its own type id.
		io_context<node_t> ctx;
		// bool, not sbf: this fixture's pack (bv, Bool) owns "bool" as
		// the classical BA's type name, and inference (unlike the rest
		// of this suite's flatten-only calls) actually resolves it.
		auto t_r = tau::get("type Rec = {tag: bv[8], a: bool}. "
			"r:Rec := in console. always r[t] = 0.", { .context = &ctx });
		REQUIRE(t_r.has_value());
		tref tag_v = build_canonized_io_var<node_t>("r.tag");
		tref a_v   = build_canonized_io_var<node_t>("r.a");
		CHECK(ctx.type_of(tag_v) == bv_type_id<node_t>(8));
		CHECK(ctx.type_of(a_v) == bool_type_id<node_t>());
	}
	TEST_CASE("member used against the wrong BA type fails inference") {
		// The flattener itself is fine with this spec (a is a full leaf);
		// it is ordinary BA type inference, running AFTER flattening, that
		// must reject the bool-annotated member equated to a bv constant
		// ("Incompatible type information in p.a", verified live).
		io_context<node_t> ctx;
		CHECK(tau::get("type Point = {a: bool, b: bool}. "
			"p:Point := in console. always (p[t].a = { #b10101010 }:bv[8]).",
			{ .context = &ctx }).has_error());
	}
	TEST_CASE("tuple io def root stays untyped through the REPL's cli grammar too") {
		io_context<node_t> ctx;
		// Mirrors repl_evaluator<BAs...>::make_cli's own options
		// (repl_evaluator.tmpl.h) as closely as a direct tau::get() call
		// allows, so this actually exercises the same pipeline the REPL
		// itself runs a `type ... ` + io def line through.
		tau::get_options opts{
			.parse = { .start = tau::cli },
			.infer_ba_types = true,
			.use_default_types = false,
			.reget_with_hooks = false,
			.context = &ctx
		};
		auto t_r = tau::get(std::string(PT "p:Point := in console."), opts);
		REQUIRE(t_r.has_value());
		tref root_var = build_canonized_io_var<node_t>("p");
		CHECK(ctx.type_of(root_var) == 0);   // no phantom "p:Point" entry
		CHECK(ctx.inputs.size() == 2);       // members only, root not reinstated
		CHECK_FALSE(ctx.inputs.contains(root_var));
	}
}

TEST_SUITE("adt flatten hook") {
	TEST_CASE("default get flattens and infers") {
		// no manual adt_flatten call -- default options, so inference
		// actually runs; bool (not sbf) is what this pack (bv, Bool) owns.
		auto t_r = tau::get("type Point = {a: bool, b: bool}. ex x:Point x = 0.");
		REQUIRE(t_r.has_value());
		tref t = t_r.value();
		auto e_r = tau::get("ex x.a:bool, x.b:bool (x.a = 0 && x.b = 0).");
		REQUIRE(e_r.has_value());
		CHECK(tau::get(t).to_str() == tau::get(e_r.value()).to_str());
	}
	TEST_CASE("round trip: print, reparse, same tree") {
		// inference runs here too (default options); see above.
		auto t_r = tau::get("type Point = {a: bool, b: bool}. ex x:Point x != 1.");
		REQUIRE(t_r.has_value());
		tref t = t_r.value();
		auto r = tau::get(tau::get(t).to_str());
		REQUIRE(r.has_value());
		CHECK(tau::get(t).to_str() == tau::get(r.value()).to_str());
	}
	TEST_CASE("adt error fails the whole get") {
		CHECK(tau::get("type Point = {a: bool, b: bool}. ex x:Point x.c = 0.").has_error());
	}
	TEST_CASE("alias-typed binder survives inference") {
		// Full pipeline (flatten AND inference, default options): the
		// alias rewrite must come out of infer_ba_types identical to the
		// hand-written base annotation -- the alias flatten test above
		// only compares trees with inference OFF.
		auto t_r = tau::get("type byte = bv[8]. ex x:byte x = 0.");
		REQUIRE(t_r.has_value());
		tref t = t_r.value();
		auto e_r = tau::get("ex x:bv[8] x = 0.");
		REQUIRE(e_r.has_value());
		CHECK(tau::get(t).to_str() == tau::get(e_r.value()).to_str());
	}
}
