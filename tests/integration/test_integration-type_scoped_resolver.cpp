// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"
#include "parser_helper.h"

#include <chrono>

#include "ba_types_inference.h"


TEST_SUITE("type_scoped_resolver") {

	TEST_CASE("merging in the same scope") {
		type_scoped_resolver<node_t> r;
		tref a = tau::get("T", parse_opts_wff_no_infer).value_or(nullptr); // just an existing tref for testing
		tref b = tau::get("F", parse_opts_wff_no_infer).value_or(nullptr); // just an existing tref for testing
		r.insert(a);
		r.insert(b);
		size_t t = 1;
		CHECK(!std::holds_alternative<inference_error>(r.assign(a, t)));
		CHECK(!std::holds_alternative<inference_error>(r.merge(a, b)));
		CHECK(r.type_id_of(a) == r.type_id_of(b));
		CHECK(r.type_id_of(a) == t);
	}

	TEST_CASE("merging in different scopes") {
		type_scoped_resolver<node_t> r;
		tref a = tau::get("T", parse_opts_wff_no_infer).value_or(nullptr); // just an existing tref for testing
		tref b = tau::get("F", parse_opts_wff_no_infer).value_or(nullptr); // just an existing tref for testing
		size_t t = 1;
		r.insert(a);
		r.open({{b, t}});
		CHECK(!std::holds_alternative<inference_error>(r.merge(a, b)));
		CHECK(r.type_id_of(a) == r.type_id_of(b));
		CHECK(r.type_id_of(a) == t);
	}

	TEST_CASE("merging conflicting types in the same scope") {
		type_scoped_resolver<node_t> r;
		tref a = tau::get("T", parse_opts_wff_no_infer).value_or(nullptr); // just an existing tref for testing
		tref b = tau::get("F", parse_opts_wff_no_infer).value_or(nullptr); // just an existing tref for testing
		r.insert(a);
		r.insert(b);
		size_t t1 = 1;
		size_t t2 = 2;
		CHECK(!std::holds_alternative<inference_error>(r.assign(a, t1)));
		CHECK(!std::holds_alternative<inference_error>(r.assign(b, t2)));
		CHECK(std::holds_alternative<inference_error>(r.merge(a, b))); // conflicting types
	}

	TEST_CASE("merging conflicting types in different scopes") {
		type_scoped_resolver<node_t> r;
		tref a = tau::get("T", parse_opts_wff_no_infer).value_or(nullptr); // just an existing tref for testing
		tref b = tau::get("F", parse_opts_wff_no_infer).value_or(nullptr); // just an existing tref for testing
		size_t t1 = 1;
		size_t t2 = 2;
		r.insert(a);
		CHECK(!std::holds_alternative<inference_error>(r.assign(a, t1)));
		r.open({{b, t2}});
		CHECK(std::holds_alternative<inference_error>(r.merge(a, b))); // conflicting types
	}
}

// TY-14: direct tests for the free-function helpers declared in
// type_scoped_resolver.h (insert, the 4 open() overloads,
// open_same_type(), the 2 merge() overloads, and unify()).
// These were previously only exercised indirectly through
// infer_ba_types().
TEST_SUITE("type_scoped_resolver free functions") {

	TEST_CASE("free insert (map variant): assigns types without opening a scope") {
		type_scoped_resolver<node_t> r;
		tref a = tau::get("T", parse_opts_wff_no_infer).value_or(nullptr);
		tref b = tau::get("F", parse_opts_wff_no_infer).value_or(nullptr);
		size_t bool_tid = get_ba_type_id<node_t>(bool_type<node_t>());
		size_t sbf_tid = get_ba_type_id<node_t>(sbf_type<node_t>());
		std::map<size_t, subtree_map<node_t, size_t>> types {
			{ 0, { { a, bool_tid } } },
			{ 1, { { b, sbf_tid } } } };
		auto scopes_before = r.scoped.scopes.size();
		auto err = insert<node_t>(r, types);
		CHECK(!err.has_value());
		CHECK(r.scoped.scopes.size() == scopes_before); // no scope opened
		CHECK(r.type_id_of(a) == bool_tid);
		CHECK(r.type_id_of(b) == sbf_tid);
	}

	TEST_CASE("free insert (map variant): reports inference_error on conflicting types") {
		type_scoped_resolver<node_t> r;
		tref a = tau::get("T", parse_opts_wff_no_infer).value_or(nullptr);
		size_t nat_tid = get_ba_type_id<node_t>(nat_type<node_t>());
		size_t bool_tid = get_ba_type_id<node_t>(bool_type<node_t>());
		// Same tref `a` typed twice with incompatible types across two
		// groups; std::map iterates groups 0 then 1, so the conflict is
		// detected when the second assignment is attempted.
		std::map<size_t, subtree_map<node_t, size_t>> types {
			{ 0, { { a, nat_tid } } },
			{ 1, { { a, bool_tid } } } };
		auto err = insert<node_t>(r, types);
		REQUIRE(err.has_value());
		CHECK(err->element == a);
		CHECK(err->expected == nat_tid);
		CHECK(err->found == bool_tid);
	}

	TEST_CASE("free insert (initializer_list variant): assigns types without opening a scope") {
		type_scoped_resolver<node_t> r;
		tref a = tau::get("T", parse_opts_wff_no_infer).value_or(nullptr);
		tref b = tau::get("F", parse_opts_wff_no_infer).value_or(nullptr);
		size_t bool_tid = get_ba_type_id<node_t>(bool_type<node_t>());
		size_t sbf_tid = get_ba_type_id<node_t>(sbf_type<node_t>());
		auto scopes_before = r.scoped.scopes.size();
		auto err = insert<node_t>(r, {
			subtree_map<node_t, size_t>{ { a, bool_tid } },
			subtree_map<node_t, size_t>{ { b, sbf_tid } } });
		CHECK(!err.has_value());
		CHECK(r.scoped.scopes.size() == scopes_before); // no scope opened
		CHECK(r.type_id_of(a) == bool_tid);
		CHECK(r.type_id_of(b) == sbf_tid);
	}

	TEST_CASE("free insert (initializer_list variant): reports inference_error on conflicting types") {
		type_scoped_resolver<node_t> r;
		tref a = tau::get("T", parse_opts_wff_no_infer).value_or(nullptr);
		size_t nat_tid = get_ba_type_id<node_t>(nat_type<node_t>());
		size_t bool_tid = get_ba_type_id<node_t>(bool_type<node_t>());
		auto err = insert<node_t>(r, {
			subtree_map<node_t, size_t>{ { a, nat_tid } },
			subtree_map<node_t, size_t>{ { a, bool_tid } } });
		REQUIRE(err.has_value());
		CHECK(err->element == a);
	}

	TEST_CASE("free open (initializer_list<trefs>, size_t type): opens a new scope, typing every ref with the given id") {
		type_scoped_resolver<node_t> r;
		tref a = tau::get("T", parse_opts_wff_no_infer).value_or(nullptr);
		tref b = tau::get("F", parse_opts_wff_no_infer).value_or(nullptr);
		tref c = tau::get("c = d", parse_opts_wff_no_infer).value_or(nullptr);
		size_t sbf_tid = get_ba_type_id<node_t>(sbf_type<node_t>());
		auto scopes_before = r.scoped.scopes.size();
		open<node_t>(r, { {a, b}, {c} }, sbf_tid);
		CHECK(r.scoped.scopes.size() == scopes_before + 1);
		CHECK(r.type_id_of(a) == sbf_tid);
		CHECK(r.type_id_of(b) == sbf_tid);
		CHECK(r.type_id_of(c) == sbf_tid);
		CHECK(r.scope_of(a) == r.scoped.current);
		CHECK(!r.close().has_value());
		CHECK(r.scoped.scopes.size() == scopes_before);
	}

	TEST_CASE("free open (initializer_list<trefs>, tref type): resolves the type tree to its BA type id") {
		type_scoped_resolver<node_t> r;
		tref a = tau::get("T", parse_opts_wff_no_infer).value_or(nullptr);
		tref bool_type_tree = bool_type<node_t>();
		size_t bool_tid = get_ba_type_id<node_t>(bool_type_tree);
		open<node_t>(r, { {a} }, bool_type_tree);
		CHECK(r.type_id_of(a) == bool_tid);
	}

	TEST_CASE("free open (map variant): opens a scope with per-node types from a grouped map") {
		type_scoped_resolver<node_t> r;
		tref a = tau::get("T", parse_opts_wff_no_infer).value_or(nullptr);
		tref b = tau::get("F", parse_opts_wff_no_infer).value_or(nullptr);
		size_t bool_tid = get_ba_type_id<node_t>(bool_type<node_t>());
		size_t sbf_tid = get_ba_type_id<node_t>(sbf_type<node_t>());
		std::map<size_t, subtree_map<node_t, size_t>> types {
			{ 0, { { a, bool_tid } } },
			{ 1, { { b, sbf_tid } } } };
		auto scopes_before = r.scoped.scopes.size();
		open<node_t>(r, types);
		CHECK(r.scoped.scopes.size() == scopes_before + 1);
		CHECK(r.type_id_of(a) == bool_tid);
		CHECK(r.type_id_of(b) == sbf_tid);
	}

	TEST_CASE("free open (initializer_list<subtree_map> variant): opens a scope with per-node types from a list of maps") {
		type_scoped_resolver<node_t> r;
		tref a = tau::get("T", parse_opts_wff_no_infer).value_or(nullptr);
		tref b = tau::get("F", parse_opts_wff_no_infer).value_or(nullptr);
		size_t bool_tid = get_ba_type_id<node_t>(bool_type<node_t>());
		size_t sbf_tid = get_ba_type_id<node_t>(sbf_type<node_t>());
		auto scopes_before = r.scoped.scopes.size();
		open<node_t>(r, {
			subtree_map<node_t, size_t>{ { a, bool_tid } },
			subtree_map<node_t, size_t>{ { b, sbf_tid } } });
		CHECK(r.scoped.scopes.size() == scopes_before + 1);
		CHECK(r.type_id_of(a) == bool_tid);
		CHECK(r.type_id_of(b) == sbf_tid);
	}

	TEST_CASE("free open_same_type (map variant): infers and correctly assigns the unified type") {
		type_scoped_resolver<node_t> r;
		tref a = tau::get("T", parse_opts_wff_no_infer).value_or(nullptr);
		tref b = tau::get("F", parse_opts_wff_no_infer).value_or(nullptr);
		size_t bool_tid = get_ba_type_id<node_t>(bool_type<node_t>());
		size_t untyped_tid = untyped_type_id<node_t>();
		std::map<size_t, subtree_map<node_t, size_t>> types {
			{ 0, { { a, bool_tid } } },
			{ 1, { { b, untyped_tid } } } };
		auto result = open_same_type<node_t>(r, types, untyped_tid);
		REQUIRE(!std::holds_alternative<inference_error>(result));
		// default_type is folded with every provided type via unify(), so
		// both the return value and each node's type_id reflect the
		// inferred type (bool), not the original default_type (untyped).
		CHECK(std::get<size_t>(result) == bool_tid);
		CHECK(r.type_id_of(a) == bool_tid);
		CHECK(r.type_id_of(b) == bool_tid);
	}

	TEST_CASE("free open_same_type (map variant): reports inference_error on incompatible types") {
		type_scoped_resolver<node_t> r;
		tref a = tau::get("T", parse_opts_wff_no_infer).value_or(nullptr);
		tref b = tau::get("F", parse_opts_wff_no_infer).value_or(nullptr);
		size_t bool_tid = get_ba_type_id<node_t>(bool_type<node_t>());
		size_t sbf_tid = get_ba_type_id<node_t>(sbf_type<node_t>());
		std::map<size_t, subtree_map<node_t, size_t>> types {
			{ 0, { { a, bool_tid } } },
			{ 1, { { b, sbf_tid } } } };
		auto result = open_same_type<node_t>(r, types, untyped_type_id<node_t>());
		CHECK(std::holds_alternative<inference_error>(result));
	}

	TEST_CASE("free merge (initializer_list variant): merges nodes, ignoring the map's type values") {
		type_scoped_resolver<node_t> r;
		tref a = tau::get("T", parse_opts_wff_no_infer).value_or(nullptr);
		tref b = tau::get("F", parse_opts_wff_no_infer).value_or(nullptr);
		tref c = tau::get("c = d", parse_opts_wff_no_infer).value_or(nullptr);
		size_t bool_tid = get_ba_type_id<node_t>(bool_type<node_t>());
		r.insert(a); r.insert(b); r.insert(c);
		CHECK(!std::holds_alternative<inference_error>(r.assign(a, bool_tid)));
		CHECK(!std::holds_alternative<inference_error>(r.assign(b, bool_tid)));
		CHECK(!std::holds_alternative<inference_error>(r.assign(c, bool_tid)));
		// The map's type-id values (999/888/777) are irrelevant: merge<node>
		// only extracts the keys (trefs) and merges their *already assigned*
		// types via resolver.merge(trefs).
		auto merged = merge<node_t>(r, {
			subtree_map<node_t, size_t>{ { a, 999 } },
			subtree_map<node_t, size_t>{ { b, 888 }, { c, 777 } } });
		REQUIRE(!std::holds_alternative<inference_error>(merged));
		CHECK(std::get<size_t>(merged) == bool_tid);
		CHECK(r.type_id_of(a) == bool_tid);
		CHECK(r.type_id_of(b) == bool_tid);
		CHECK(r.type_id_of(c) == bool_tid);
	}

	TEST_CASE("free merge (map variant): merges nodes, ignoring the map's type values") {
		type_scoped_resolver<node_t> r;
		tref a = tau::get("T", parse_opts_wff_no_infer).value_or(nullptr);
		tref b = tau::get("F", parse_opts_wff_no_infer).value_or(nullptr);
		size_t sbf_tid = get_ba_type_id<node_t>(sbf_type<node_t>());
		r.insert(a); r.insert(b);
		CHECK(!std::holds_alternative<inference_error>(r.assign(a, sbf_tid)));
		CHECK(!std::holds_alternative<inference_error>(r.assign(b, sbf_tid)));
		std::map<size_t, subtree_map<node_t, size_t>> types {
			{ 0, { { a, 111 } } },
			{ 1, { { b, 222 } } } };
		auto merged = merge<node_t>(r, types);
		REQUIRE(!std::holds_alternative<inference_error>(merged));
		CHECK(std::get<size_t>(merged) == sbf_tid);
		CHECK(r.type_id_of(a) == r.type_id_of(b));
	}

	TEST_CASE("free merge: reports inference_error when collected nodes have incompatible pre-assigned types") {
		type_scoped_resolver<node_t> r;
		tref a = tau::get("T", parse_opts_wff_no_infer).value_or(nullptr);
		tref b = tau::get("F", parse_opts_wff_no_infer).value_or(nullptr);
		size_t nat_tid = get_ba_type_id<node_t>(nat_type<node_t>());
		size_t bool_tid = get_ba_type_id<node_t>(bool_type<node_t>());
		r.insert(a); r.insert(b);
		CHECK(!std::holds_alternative<inference_error>(r.assign(a, nat_tid)));
		CHECK(!std::holds_alternative<inference_error>(r.assign(b, bool_tid)));
		auto merged = merge<node_t>(r, {
			subtree_map<node_t, size_t>{ { a, 0 } },
			subtree_map<node_t, size_t>{ { b, 0 } } });
		CHECK(std::holds_alternative<inference_error>(merged));
	}

	TEST_CASE("free unify (map, default_type): folds all provided types into one compatible id") {
		tref a = tau::get("T", parse_opts_wff_no_infer).value_or(nullptr);
		tref b = tau::get("F", parse_opts_wff_no_infer).value_or(nullptr);
		size_t untyped_tid = untyped_type_id<node_t>();
		size_t bool_tid = get_ba_type_id<node_t>(bool_type<node_t>());
		std::map<size_t, subtree_map<node_t, size_t>> types {
			{ 0, { { a, untyped_tid } } },
			{ 1, { { b, bool_tid } } } };
		auto result = unify<node_t>(types, untyped_tid);
		REQUIRE(!std::holds_alternative<inference_error>(result));
		CHECK(std::get<size_t>(result) == bool_tid);
	}

	TEST_CASE("free unify (map, default_type): reports inference_error on incompatible types") {
		tref a = tau::get("T", parse_opts_wff_no_infer).value_or(nullptr);
		tref b = tau::get("F", parse_opts_wff_no_infer).value_or(nullptr);
		size_t bool_tid = get_ba_type_id<node_t>(bool_type<node_t>());
		size_t sbf_tid = get_ba_type_id<node_t>(sbf_type<node_t>());
		std::map<size_t, subtree_map<node_t, size_t>> types {
			{ 0, { { a, bool_tid } } },
			{ 1, { { b, sbf_tid } } } };
		auto result = unify<node_t>(types, untyped_type_id<node_t>());
		REQUIRE(std::holds_alternative<inference_error>(result));
		CHECK(std::get<inference_error>(result).element == b);
		// expected: the type unified so far (a's); found: b's own type
		CHECK(std::get<inference_error>(result).expected == bool_tid);
		CHECK(std::get<inference_error>(result).found == sbf_tid);
	}

	// unify()'s "nat never unifies" contract (see TY-1): the nat type is
	// barred from BA unification even against itself.
	TEST_CASE("free unify (map, default_type): nat type never unifies, even with itself") {
		tref a = tau::get("T", parse_opts_wff_no_infer).value_or(nullptr);
		size_t nat_tid = get_ba_type_id<node_t>(nat_type<node_t>());
		std::map<size_t, subtree_map<node_t, size_t>> types {
			{ 0, { { a, nat_tid } } } };
		auto result = unify<node_t>(types, nat_tid);
		CHECK(std::holds_alternative<inference_error>(result));
	}
}

TEST_SUITE("type_scoped_resolver conflicts and dump") {

	TEST_CASE("free open_same_type: names the node whose type conflicts") {
		type_scoped_resolver<node_t> r;
		tref a = tau::get("T", parse_opts_wff_no_infer).value_or(nullptr);
		tref b = tau::get("F", parse_opts_wff_no_infer).value_or(nullptr);
		size_t bool_tid = get_ba_type_id<node_t>(bool_type<node_t>());
		size_t sbf_tid = get_ba_type_id<node_t>(sbf_type<node_t>());
		std::map<size_t, subtree_map<node_t, size_t>> types {
			{ 0, { { a, bool_tid } } },
			{ 1, { { b, sbf_tid } } } };
		auto result = open_same_type<node_t>(r, types, untyped_type_id<node_t>());
		REQUIRE(std::holds_alternative<inference_error>(result));
		CHECK(std::get<inference_error>(result).element == b);
	}

	TEST_CASE("merge of a list names the element that gave the merged type") {
		type_scoped_resolver<node_t> r;
		tref a = tau::get("T", parse_opts_wff_no_infer).value_or(nullptr);
		tref b = tau::get("F", parse_opts_wff_no_infer).value_or(nullptr);
		tref c = tau::get("c = d", parse_opts_wff_no_infer).value_or(nullptr);
		size_t bool_tid = get_ba_type_id<node_t>(bool_type<node_t>());
		size_t sbf_tid = get_ba_type_id<node_t>(sbf_type<node_t>());
		r.insert(a); r.insert(b); r.insert(c);
		// a has no type of its own: the merged type comes from b
		CHECK(!std::holds_alternative<inference_error>(r.assign(b, bool_tid)));
		CHECK(!std::holds_alternative<inference_error>(r.assign(c, sbf_tid)));
		auto merged = r.merge(trefs{ a, b, c });
		REQUIRE(std::holds_alternative<inference_error>(merged));
		const auto& e = std::get<inference_error>(merged);
		CHECK(e.element == c);
		CHECK(e.other == b);
		CHECK(e.expected == bool_tid);
		CHECK(e.found == sbf_tid);
	}

	TEST_CASE("merge of a list names its first element when that one gave the type") {
		type_scoped_resolver<node_t> r;
		tref a = tau::get("T", parse_opts_wff_no_infer).value_or(nullptr);
		tref b = tau::get("F", parse_opts_wff_no_infer).value_or(nullptr);
		tref c = tau::get("c = d", parse_opts_wff_no_infer).value_or(nullptr);
		size_t bool_tid = get_ba_type_id<node_t>(bool_type<node_t>());
		size_t sbf_tid = get_ba_type_id<node_t>(sbf_type<node_t>());
		r.insert(a); r.insert(b); r.insert(c);
		// b has no type of its own and leaves the merged type as it was
		CHECK(!std::holds_alternative<inference_error>(r.assign(a, bool_tid)));
		CHECK(!std::holds_alternative<inference_error>(r.assign(c, sbf_tid)));
		auto merged = r.merge(trefs{ a, b, c });
		REQUIRE(std::holds_alternative<inference_error>(merged));
		const auto& e = std::get<inference_error>(merged);
		CHECK(e.element == c);
		CHECK(e.other == a);
	}

#ifdef DEBUG
	// dump_to_str exists in DEBUG builds only
	TEST_CASE("dump_to_str lists the scopes and each node's type") {
		type_scoped_resolver<node_t> r;
		tref a = tau::get("T", parse_opts_wff_no_infer).value_or(nullptr);
		size_t sbf_tid = get_ba_type_id<node_t>(sbf_type<node_t>());
		r.insert(a);
		REQUIRE(!std::holds_alternative<inference_error>(r.assign(a, sbf_tid)));
		std::string s = r.dump_to_str();
		CHECK(s.starts_with("scopes: "));
		CHECK(s.find(", type: ") != std::string::npos);
	}
#endif // DEBUG
}

// current_types reads the current scope's member list, not the whole
// union-find, and all_types types each node once: the answers are those of
// a walk over every scope, and the cost of current_types does not grow with
// the scopes already closed.
TEST_SUITE("type_scoped_resolver scope index") {

	TEST_CASE("current_types lists the current scope only, all_types every node ever held") {
		type_scoped_resolver<node_t> r;
		tref a = tau::get("T", parse_opts_wff_no_infer).value_or(nullptr);
		tref b = tau::get("F", parse_opts_wff_no_infer).value_or(nullptr);
		tref c = tau::get("c = d", parse_opts_wff_no_infer).value_or(nullptr);
		size_t bool_tid = get_ba_type_id<node_t>(bool_type<node_t>());
		size_t sbf_tid = get_ba_type_id<node_t>(sbf_type<node_t>());
		r.insert(a);
		REQUIRE(!std::holds_alternative<inference_error>(r.assign(a, bool_tid)));
		// control: the global scope sees its own node only
		auto global = r.current_types();
		CHECK(global.size() == 1);
		CHECK(global.at(a) == bool_tid);
		r.open({{ b, sbf_tid }});
		auto inner = r.current_types();
		REQUIRE(inner.size() == 1);
		CHECK(inner.at(b) == sbf_tid);
		CHECK(!inner.contains(a));
		CHECK(!r.close().has_value());
		// a node of a closed scope is no longer current, but all_types
		// still lists it, typed as type_id_of types it: untyped, as the
		// closed scope's entry is out of reach
		r.open({{ c, sbf_tid }});
		CHECK(!r.close().has_value());
		auto after = r.current_types();
		CHECK(after.size() == 1);
		CHECK(after.at(a) == bool_tid);
		auto all = r.all_types();
		CHECK(all.size() == 3);
		CHECK(all.at(a) == bool_tid);
		CHECK(all.at(b) == untyped_type_id<node_t>());
		CHECK(all.at(c) == untyped_type_id<node_t>());
	}

	TEST_CASE("a node held by an outer and an inner scope is typed by the inner one") {
		type_scoped_resolver<node_t> r;
		tref a = tau::get("T", parse_opts_wff_no_infer).value_or(nullptr);
		size_t bool_tid = get_ba_type_id<node_t>(bool_type<node_t>());
		size_t sbf_tid = get_ba_type_id<node_t>(sbf_type<node_t>());
		r.open({{ a, bool_tid }});
		r.open({{ a, sbf_tid }});
		auto all = r.all_types();
		REQUIRE(all.size() == 1);
		CHECK(all.at(a) == sbf_tid);
		CHECK(r.current_types().at(a) == sbf_tid);
	}

	TEST_CASE("current_types costs the size of the current scope, however many scopes closed before") {
		type_scoped_resolver<node_t> r;
		trefs nodes {
			tau::get("T", parse_opts_wff_no_infer).value_or(nullptr),
			tau::get("F", parse_opts_wff_no_infer).value_or(nullptr),
			tau::get("c = d", parse_opts_wff_no_infer).value_or(nullptr),
			tau::get("c != d", parse_opts_wff_no_infer).value_or(nullptr) };
		size_t sbf_tid = get_ba_type_id<node_t>(sbf_type<node_t>());
		const size_t calls = 1000;
		auto time_calls = [&]() {
			const auto start = std::chrono::steady_clock::now();
			size_t seen = 0;
			for (size_t i = 0; i < calls; ++i)
				seen += r.current_types().size();
			CHECK(seen == calls); // the one node of the current scope
			return std::chrono::duration<double>(
				std::chrono::steady_clock::now() - start).count();
		};
		// control: the same calls with no closed scope at all
		r.open({{ nodes[0], sbf_tid }});
		const double alone = time_calls();
		CHECK(!r.close().has_value());
		// 40000 closed scopes of 4 nodes: 160000 entries in the
		// union-find. A call that walked it would visit all of them,
		// 1000 calls some 160 million map steps (seconds); a call
		// that reads the current scope's list visits one node, as in
		// the control. The two timings are compared with each other,
		// so a slow machine moves both; the margin only absorbs noise.
		const size_t scopes = 40000;
		for (size_t i = 0; i < scopes; ++i) {
			subtree_map<node_t, size_t> elements;
			for (tref n : nodes) elements.emplace(n, sbf_tid);
			r.open(elements);
			CHECK(!r.close().has_value());
		}
		r.open({{ nodes[0], sbf_tid }});
		const double after = time_calls();
		CHECK(after < alone * 10.0 + 0.2);
	}
}
