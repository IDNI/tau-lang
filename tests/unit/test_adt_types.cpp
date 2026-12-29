// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_Bool_helpers.h"

// helper: parse a spec source into a tau tree without inference or
// flattening: adt_registry::build (below) needs the raw type_defs still
// present in the tree -- task 5's default get_options.flatten_adts = true
// would otherwise erase them before the registry ever sees them.
static tref parse_no_infer(const std::string& src) {
	return tau::get(src, { .infer_ba_types = false, .flatten_adts = false })
		.value_or(nullptr);
}

static result<adt_registry<node_t>> reg(const std::string& src) {
	tref spec = parse_no_infer(src);
	REQUIRE(spec != nullptr);
	return adt_registry<node_t>::build(spec);
}
static size_t sid(const std::string& s) { return dict(s); } // same dict the parser uses

// helper: collect every type_def under a parsed spec into an htref list,
// mimicking repl_evaluator::type_defs (one htref per accepted `type` line).
static std::vector<htref> session_type_defs_from(const std::string& src) {
	tref spec = parse_no_infer(src);
	REQUIRE(spec != nullptr);
	std::vector<htref> v;
	for (tref td : tau::get(spec).select_all(is<node_t, tau::type_def>))
		v.push_back(tau::geth(td));
	return v;
}

TEST_SUITE("adt registry") {
	TEST_CASE("alias to subtyped base") {
		auto r = reg("type byte = bv[8]. x = 0.");
		REQUIRE(r.has_value()); CHECK(r->is_alias(sid("byte")));
		CHECK(tau::get(r->alias_target(sid("byte"))).to_str() == tau::get(bv_type<node_t>(8)).to_str());
	}
	TEST_CASE("tuple flat order with inheritance") {
		auto r = reg("type Tagged = {tag: bv[8]}. type Point = {a: bool, b: bool}."
			" type Line of (Tagged) is {p: Point, q: Point}. x = 0.");
		REQUIRE(r.has_value());
		const auto& ms = r->members(sid("Line"));
		REQUIRE(ms.size() == 5);
		CHECK(ms[0].path == std::vector<size_t>{sid("tag")});      // parents first
		CHECK(ms[1].path == (std::vector<size_t>{sid("p"), sid("a")}));
		CHECK(ms[4].path == (std::vector<size_t>{sid("q"), sid("b")}));
	}
	TEST_CASE("alias of tuple is a tuple") {
		auto r = reg("type Point = {a: bool, b: bool}. type P2 = Point. x = 0.");
		REQUIRE(r.has_value()); CHECK(r->is_tuple(sid("P2")));
	}
	TEST_CASE("duplicate member via inheritance fails") {
		CHECK_FALSE(reg("type A = {m: bool}. type B of (A) is {m: bool}. x = 0.").has_value());
	}
	TEST_CASE("cycle fails")             { CHECK_FALSE(reg("type A = {m: B}. type B = {m: A}. x = 0.").has_value()); }
	TEST_CASE("self-cycle fails")        { CHECK_FALSE(reg("type A = {m: A}. x = 0.").has_value()); }
	TEST_CASE("self alias cycle fails")  { CHECK_FALSE(reg("type X = X. x = 0.").has_value()); }
	TEST_CASE("redeclared type resolves to the later definition") {
		auto r = reg("type A = {m: bool}. type A = {n: bool}. x = 0.");
		REQUIRE(r.has_value());
		const auto& ms = r->members(sid("A"));
		REQUIRE(ms.size() == 1);
		CHECK(ms[0].path == std::vector<size_t>{sid("n")});
	}
	TEST_CASE("inherit from alias-of-base fails") { CHECK_FALSE(reg("type byte = bv[8]. type A of (byte) is {m: bool}. x = 0.").has_value()); }
	TEST_CASE("unknown member type is base, not error") {
		auto r = reg("type A = {m: sbf}. x = 0.");   // sbf has no type_def -> base
		REQUIRE(r.has_value()); CHECK(r->members(sid("A"))[0].base_type != nullptr);
	}
	TEST_CASE("empty registry") { auto r = reg("x = 0."); REQUIRE(r.has_value()); CHECK(r->empty()); }
	TEST_CASE("is_tuple/is_alias are safe probes on an unregistered name") {
		// sbf has no type_def in this spec, and neither does an arbitrary
		// unused name: is_tuple/is_alias must return false, not throw --
		// this is the natural guard pattern for the common (base-typed) case.
		auto r = reg("type A = {m: sbf}. x = 0.");
		REQUIRE(r.has_value());
		CHECK_FALSE(r->defines(sid("sbf")));
		CHECK_FALSE(r->is_tuple(sid("sbf")));
		CHECK_FALSE(r->is_alias(sid("sbf")));
		CHECK_FALSE(r->is_tuple(sid("not_a_registered_type")));
		CHECK_FALSE(r->is_alias(sid("not_a_registered_type")));
	}
	TEST_CASE("inherit from an undeclared type fails") {
		CHECK_FALSE(reg("type A of (Nope) is {m: bool}. x = 0.").has_value());
	}
	TEST_CASE("two parents: members in declaration order") {
		auto r = reg("type P1 = {a: bool}. type P2 = {b: bool}. "
			"type C of (P1, P2) is {c: bool}. x = 0.");
		REQUIRE(r.has_value());
		const auto& ms = r->members(sid("C"));
		REQUIRE(ms.size() == 3);
		CHECK(ms[0].path == std::vector<size_t>{sid("a")});
		CHECK(ms[1].path == std::vector<size_t>{sid("b")});
		CHECK(ms[2].path == std::vector<size_t>{sid("c")});
	}
	TEST_CASE("duplicate member across two parents fails") {
		CHECK_FALSE(reg("type P1 = {m: bool}. type P2 = {m: bool}. "
			"type C of (P1, P2) is {c: bool}. x = 0.").has_value());
	}
	TEST_CASE("alias of a registered alias chains to the base") {
		auto r = reg("type byte = bv[8]. type b2 = byte. x = 0.");
		REQUIRE(r.has_value()); CHECK(r->is_alias(sid("b2")));
		CHECK(tau::get(r->alias_target(sid("b2"))).to_str()
			== tau::get(bv_type<node_t>(8)).to_str());
	}
	// A chain of aliases that each name the type declared after it is
	// resolved with the registry's own stack of frames: a native frame per
	// type overflowed the stack of a long chain. The 40000 declarations are
	// those of a REPL session, in its order (session_type_defs), made from
	// one parsed declaration by renaming: a REPL line or a parse per
	// declaration costs far more than the resolution.
	TEST_CASE("a long alias chain declared in reverse resolves to its base") {
		constexpr size_t n = 40000;
		const auto parsed = session_type_defs_from(
			"type a = b. type z = sbf. x = 0.");
		REQUIRE(parsed.size() == 2);
		using tt = tau::traverser;
		// @p td with the name it declares, and the type it names when
		// @p target is given, renamed
		auto renamed = [](tref td, const std::string& name,
			const std::string& target)
		{
			auto rename = [](tref s, const std::string& to) {
				const auto& t = tau::get(s);
				return t.replace_value(t.value.replace_data(dict(to)));
			};
			tref decl = tt(td) | tau::new_type_name | tt::ref;
			REQUIRE(decl != nullptr);
			tref body = tt(td) | tau::type_body | tau::type | tt::ref;
			REQUIRE(body != nullptr);
			tref out = rewriter::replace<node_t>(td, decl,
				rename(decl, name));
			if (!target.empty()) out = rewriter::replace<node_t>(out,
				tt(out) | tau::type_body | tau::type | tt::ref,
				rename(body, target));
			return tau::geth(out);
		};
		std::vector<htref> session;
		session.reserve(n + 1);
		for (size_t i = 0; i < n; ++i)
			session.push_back(renamed(parsed[0]->get(),
				"t" + std::to_string(i), "t" + std::to_string(i + 1)));
		session.push_back(renamed(parsed[1]->get(),
			"t" + std::to_string(n), ""));
		tref spec = parse_no_infer("x = 0.");
		REQUIRE(spec != nullptr);
		auto r = adt_registry<node_t>::build(spec, &session);
		REQUIRE(r.has_value());
		CHECK(r->is_alias(sid("t0")));
		CHECK(r->is_alias(sid("t" + std::to_string(n / 2))));
		CHECK(tau::get(r->alias_target(sid("t0"))).to_str()
			== tau::get(r->alias_target(sid("t" + std::to_string(n))))
				.to_str());
	}
	TEST_CASE("alias cycle fails")  { CHECK_FALSE(reg("type A = B. type B = A. x = 0.").has_value()); }
	TEST_CASE("parent cycle fails") {
		CHECK_FALSE(reg("type A of (B) is {a: bool}. type B of (A) is {b: bool}. x = 0.").has_value());
	}
	TEST_CASE("duplicate member declared directly fails") {
		CHECK_FALSE(reg("type A = {m: bool, m: bool}. x = 0.").has_value());
	}
	TEST_CASE("member typed by a registered alias resolves to the base") {
		auto r = reg("type byte = bv[8]. type A = {m: byte}. x = 0.");
		REQUIRE(r.has_value());
		const auto& ms = r->members(sid("A"));
		REQUIRE(ms.size() == 1);
		CHECK(ms[0].path == std::vector<size_t>{sid("m")});
		CHECK(tau::get(ms[0].base_type).to_str()
			== tau::get(bv_type<node_t>(8)).to_str());
	}
	TEST_CASE("forward reference resolves order-independently") {
		auto r = reg("type Line = {p: Point, q: Point}. "
			"type Point = {a: bool, b: bool}. x = 0.");
		REQUIRE(r.has_value());
		const auto& ms = r->members(sid("Line"));
		REQUIRE(ms.size() == 4);
		CHECK(ms[0].path == (std::vector<size_t>{sid("p"), sid("a")}));
		CHECK(ms[3].path == (std::vector<size_t>{sid("q"), sid("b")}));
	}

	// Task 3: session type_defs (REPL-accepted `type` lines from earlier,
	// separately parsed lines) pre-register into the registry before the
	// current spec's own type_defs, with the current spec always winning on
	// a same-name clash -- see adt_registry::build's header comment.
	TEST_CASE("spec's own type_def overrides a same-name session entry") {
		auto session = session_type_defs_from(
			"type T = {a: sbf, b: sbf}. x = 0.");
		tref spec = parse_no_infer("type T = {a: sbf}. x = 0.");
		REQUIRE(spec != nullptr);
		auto r = adt_registry<node_t>::build(spec, &session);
		REQUIRE(r.has_value());
		REQUIRE(r->is_tuple(sid("T")));
		// the SPEC's one-member layout wins, not the session's two-member one
		REQUIRE(r->members(sid("T")).size() == 1);
		CHECK(r->members(sid("T"))[0].path == std::vector<size_t>{sid("a")});
	}
	TEST_CASE("a session-only type_def is visible when the spec does not redeclare it") {
		auto session = session_type_defs_from(
			"type T = {a: sbf, b: sbf}. x = 0.");
		tref spec = parse_no_infer("x = 0."); // no `type T` here
		REQUIRE(spec != nullptr);
		auto r = adt_registry<node_t>::build(spec, &session);
		REQUIRE(r.has_value());
		REQUIRE(r->is_tuple(sid("T")));
		const auto& ms = r->members(sid("T"));
		REQUIRE(ms.size() == 2);
		CHECK(ms[0].path == std::vector<size_t>{sid("a")});
		CHECK(ms[1].path == std::vector<size_t>{sid("b")});
	}
	TEST_CASE("a later session entry overrides an earlier same-name session entry") {
		std::vector<htref> session;
		for (const auto& part : { "type T = {a: sbf}. x = 0.",
			"type T = {a: sbf, b: sbf}. x = 0." })
		{
			auto part_defs = session_type_defs_from(part);
			session.insert(session.end(), part_defs.begin(), part_defs.end());
		}
		tref spec = parse_no_infer("x = 0.");
		REQUIRE(spec != nullptr);
		auto r = adt_registry<node_t>::build(spec, &session);
		REQUIRE(r.has_value());
		CHECK(r->members(sid("T")).size() == 2); // the later session def wins
	}
	TEST_CASE("the 1-arg build() form still works (session_type_defs defaults to null)") {
		auto r = reg("type T = {a: sbf}. x = 0."); // reg() calls the 1-arg build()
		REQUIRE(r.has_value());
		CHECK(r->members(sid("T")).size() == 1);
	}

	// Looking members up by path goes through an index of the flat list, so
	// it has to return what a scan of the list for the prefix returns, in
	// the order of the list.
	TEST_CASE("members with a path prefix are those a scan of the flat list finds") {
		auto r = reg("type Point = {a: sbf, b: sbf}. type Line = {p: Point, q: Point}."
			" type Quad = {l: Line, r: Line, t: Point}. x = 0.");
		REQUIRE(r.has_value());
		const auto& all = r->members(sid("Quad"));
		REQUIRE(all.size() == 10);
		std::vector<std::vector<size_t>> prefixes{ {},
			{ sid("l") }, { sid("r") }, { sid("t") },
			{ sid("l"), sid("p") }, { sid("r"), sid("q"), sid("b") },
			{ sid("t"), sid("a") }, { sid("t"), sid("a"), sid("a") },
			{ sid("p") }, { sid("l"), sid("a") }, { sid("zz") } };
		for (const auto& pre : prefixes) {
			std::vector<const adt_member<node_t>*> scan;
			for (const auto& m : all)
				if (m.path.size() >= pre.size()
					&& std::equal(pre.begin(), pre.end(), m.path.begin()))
					scan.push_back(&m);
			CHECK(r->members_with_prefix(sid("Quad"), pre) == scan);
		}
		CHECK(r->members_with_prefix(sid("Quad"), { sid("l") }).size() == 4);
		CHECK(r->members_with_prefix(sid("Quad"), { sid("t") }).size() == 2);
		CHECK(r->members_with_prefix(sid("Quad"), { sid("t"), sid("b") }).size() == 1);
		CHECK(r->members_with_prefix(sid("Quad"), { sid("l"), sid("a") }).empty());
	}
	TEST_CASE("members with a path prefix of a pinned stream layout") {
		auto r = reg("type Point = {a: sbf, b: sbf}. x = 0.");
		REQUIRE(r.has_value());
		const auto& pts = r->members(sid("Point"));
		std::vector<adt_member<node_t>> layout;
		for (const auto& m : pts) {
			layout.push_back({ { sid("u"), m.path[0] }, m.base_type });
			layout.push_back({ { sid("v"), m.path[0] }, m.base_type });
		}
		// a layout whose prefix `u` is not one run is read by a scan
		auto point = std::make_shared<stream_layout<node_t>>();
		point->tuple = sid("Point");
		point->fields.members = std::move(layout);
		r->pin_stream(sid("s"), point);
		REQUIRE(r->stream(sid("s")) == point.get());
		CHECK(r->stream_members_with_prefix(sid("s"), { sid("u") }).size() == 2);
		CHECK(r->stream_members_with_prefix(sid("s"), { sid("v"), sid("b") }).size() == 1);
		CHECK(r->stream_members_with_prefix(sid("s"), {}).size() == 4);
		CHECK(r->stream_members_with_prefix(sid("s"), { sid("w") }).empty());
	}
}
