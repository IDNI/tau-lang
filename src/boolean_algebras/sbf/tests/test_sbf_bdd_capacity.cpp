// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// A full bdd node table must raise bdd_node_table_exhausted, intern nothing
// past its capacity, and leave the table, its memos and its handle table
// describing exactly what they did before, so work that fits stays correct
// once the flag is lowered. A dedicated 16-entry table (idW = 4) is filled
// for real here; it is separate from the default hbdd<Bool> one. A
// collection after a full table frees what no handle holds, and the
// questions asked then get the answers of a table that never filled.

#include "test_init.h"
#include "backends/bdds/bdd_handle.h"
#include "tau_memory_budget.h"

using namespace idni::tau_lang;

namespace {

constexpr auto tiny = bdd_options<>::create(4, 12);
using tbdd = bdd<Bool, tiny>;
using th = bdd_handle<Bool, tiny>;
using thbdd = hbdd<Bool, tiny>;

thbdd tiny_lit(uint_t v) { return th::bit(true, v); }

// x_i == y_i for i <= n, variables grouped (all x before all y): the bdd
// needs about 2^n nodes, so the tiny table runs out for a small n.
thbdd equal_pairs(uint_t n) {
	thbdd f = th::htrue;
	for (uint_t i = 1; i <= n; ++i) {
		auto x = tiny_lit(i), y = tiny_lit(n + i);
		f = f & ((x & y) | (~x & ~y));
	}
	return f;
}

size_t capacity() { return size_t{1} << tiny.idW; }

// A second table of 32 entries for the interning cases, so their nodes
// do not depend on what the cases above left in the tiny one.
constexpr auto small = bdd_options<>::create(5, 12);
using sbdd = bdd<Bool, small>;
using sh = bdd_handle<Bool, small>;

hbdd<Bool, small> small_equal_pairs(uint_t n) {
	hbdd<Bool, small> f = sh::htrue;
	for (uint_t i = 1; i <= n; ++i) {
		auto x = sh::bit(true, i), y = sh::bit(true, n + i);
		f = f & ((x & y) | (~x & ~y));
	}
	return f;
}

// Every case restores the process-wide flag it may raise.
struct flag_guard {
	~flag_guard() { bdd_node_table_exhausted = false; }
};

// Two engines for the collection: one fills its table and is collected,
// the other never fills, and both are asked the same questions.
constexpr auto filled = bdd_options<>::create(7, 12);
constexpr auto fresh = bdd_options<>::create(8, 12);

using clauses = std::set<std::pair<Bool, std::vector<int_t>>>;

// The clauses of eight functions over variables 1..8, and five verdicts.
// A bdd's clauses do not depend on the ids its nodes got.
template <bdd_options O>
std::pair<std::vector<clauses>, std::vector<bool>> answers() {
	using h = bdd_handle<Bool, O>;
	auto x = [](uint_t v) { return h::bit(true, v); };
	const auto f = (x(1) & ~x(4)) | (x(2) & x(7) & ~x(3))
		| (x(3) ^ x(8)) | (x(5) & x(6) & ~x(1));
	const auto p = x(1) ^ x(2) ^ x(3) ^ x(4);
	std::vector<clauses> c;
	for (const auto& q : { f, p, f & ~p, f->ex(2), f->all(3), f->sub0(5),
		p->compose({ { 4, x(8) } }), f->splitter(splitter_type::upper) })
		c.push_back(q->dnf());
	std::vector<bool> v{ (f & ~f) == h::hfalse, (f | ~f) == h::htrue,
		(p ^ (x(4) ^ x(3) ^ x(2) ^ x(1))) == h::hfalse,
		(f & p) == (p & f), f->ex(1)->all(2) == f->all(2)->ex(1) };
	return { c, v };
}

// Grouped equal pairs over variables past 20, until the table is full.
template <bdd_options O>
void fill_table() {
	using h = bdd_handle<Bool, O>;
	for (uint_t n = 1; n <= 12 && !bdd_node_table_exhausted; ++n) {
		hbdd<Bool, O> f = h::htrue;
		for (uint_t i = 1; i <= n; ++i) {
			auto x = h::bit(true, 20 + i), y = h::bit(true, 20 + n + i);
			f = f & ((x & y) | (~x & ~y));
		}
	}
}

} // namespace

TEST_SUITE("bdd node table exhaustion") {

TEST_CASE("the default table grows through a command and collects between calls") {
	flag_guard g;
	bdd_init<Bool>();
	using engine = bdd<Bool>;
	using handle = bdd_handle<Bool>;
	auto var = [](uint_t v) { return engine::add(v, engine::T, engine::F); };
	const auto held = handle::get(engine::add(1, var(2), var(3)));
	const auto before = engine::Mn.size();
	// Each pair of child shifts gives a different skeleton. Keep no raw
	// references across the API boundary, just the one public handle.
	bool decoded_large_id = false;
	for (uint_t i = 2; i < 514; ++i) {
		for (uint_t j = 514; j < 1026; ++j) {
			const auto ref = engine::add(1, var(i), var(j));
			if (!decoded_large_id && ref.idx() >= (size_t{1} << 18)) {
				const auto decoded = engine::get_node(ref);
				CHECK(decoded.h == var(i));
				CHECK(decoded.l == var(j));
				decoded_large_id = true;
			}
		}
	}
	REQUIRE_FALSE(bdd_node_table_exhausted);
	REQUIRE(decoded_large_id);
	REQUIRE(engine::Mn.size() > (size_t{1} << 18));
	REQUIRE(clear_left_after_limit<node<Bool>>());
	CHECK(engine::Mn.size() <= before);
	const auto decoded = held->get();
	CHECK(decoded.h == var(2));
	CHECK(decoded.l == var(3));
	CHECK(handle::get(engine::add(1, var(2), var(3))).get() == held.get());
}

TEST_CASE("the memory limit counts each entry of the default table whole") {
	bdd_init<Bool>();
	using engine = bdd<Bool>;
	using handle = bdd_handle<Bool>;
	// what the cases before left: the nodes below fill the freed slots
	collect_bdd_tables();
	// x_i == y_i for i <= 8, grouped: about a thousand nodes and memo
	// entries
	hbdd<Bool> f = handle::htrue;
	for (uint_t i = 1; i <= 8; ++i) {
		auto x = handle::bit(true, 3000 + i), y = handle::bit(true, 3008 + i);
		f = f & ((x & y) | (~x & ~y));
	}
	REQUIRE(engine::V.size() > 256);
	REQUIRE(engine::free_ids.empty());
	// an entry of a memo holds at least its value and two words more (a
	// memo keeps at least twice its entries in slots), an entry of the
	// unique table at least its slot
	auto least = [](const auto& m) {
		using M = std::remove_cvref_t<decltype(m)>;
		return uint64_t{ m.size() }
			* (sizeof(typename M::value_type) + 2 * sizeof(void*));
	};
	CHECK(engine::table_bytes() >= uint64_t{ engine::V.size() }
		* sizeof(engine::V[0])
		+ uint64_t{ engine::Mn.size() } * sizeof(uint64_t)
		+ least(engine::and_memo) + least(engine::all_memo));
}

TEST_CASE("a full table raises the flag and interns nothing more") {
	flag_guard g;
	bdd_init<Bool, tiny>();
	auto small = tiny_lit(1) & tiny_lit(2);
	REQUIRE(small != th::hfalse);
	// Quantifying 150 out of wide needs a node for 101 & 199, whose
	// variable distance no other function here has, so it does not fit
	// once the table is full.
	auto wide = tiny_lit(101) & tiny_lit(150) & tiny_lit(199);
	auto not_wide = ~wide;
	REQUIRE(wide != th::hfalse);
	REQUIRE_FALSE(bdd_node_table_exhausted);
	uint_t n = 1;
	for (; n <= 8 && !bdd_node_table_exhausted; ++n)
		(void) equal_pairs(n);
	REQUIRE(bdd_node_table_exhausted);
	CHECK(tbdd::V.size() == capacity());

	bdd_node_table_exhausted = false;

	SUBCASE("functions built before the overflow stay exact") {
		CHECK((small & ~small) == th::hfalse);
		CHECK((small | ~small) == th::htrue);
		CHECK((small & tiny_lit(1)) == small);
		CHECK((small | tiny_lit(1)) == tiny_lit(1));
		CHECK((tiny_lit(1) & tiny_lit(2)) == small);
		CHECK_FALSE(bdd_node_table_exhausted);
	}

	SUBCASE("a later overflow raises the flag again") {
		(void) equal_pairs(n + 2);
		CHECK(bdd_node_table_exhausted);
		CHECK(tbdd::V.size() == capacity());
	}

	SUBCASE("a quantifier on a raised flag computes and memoizes nothing") {
		bdd_node_table_exhausted = true;
		auto all_entries = tbdd::all_memo.size();
		CHECK(not_wide->all(150) == th::hfalse);
		auto e = wide->ex(150);
		CHECK((e == th::hfalse || e == th::htrue));
		CHECK(tbdd::all_memo.size() == all_entries);
		CHECK(bdd_node_table_exhausted);
	}

	SUBCASE("a quantifier that fills the table memoizes no result") {
		(void) wide->ex(150);
		REQUIRE(bdd_node_table_exhausted);
		bdd_node_table_exhausted = false;
		// not answered from a memo: the same call fills the table again
		(void) wide->ex(150);
		CHECK(bdd_node_table_exhausted);
		bdd_node_table_exhausted = false;
		(void) not_wide->all(150);
		CHECK(bdd_node_table_exhausted);
		bdd_node_table_exhausted = false;
		(void) not_wide->all(150);
		CHECK(bdd_node_table_exhausted);
		CHECK(tbdd::V.size() == capacity());
	}
}

TEST_CASE("a handle made while the table is full is the interned one") {
	flag_guard g;
	bdd_init<Bool, small>();
	// an engine node that no handle stands for yet
	auto r = sbdd::add(3, sbdd::T, sbdd::F);
	REQUIRE(r != sbdd::F);
	bdd_node_table_exhausted = true;
	auto during = sh::get(r);
	bdd_node_table_exhausted = false;
	auto after = sh::get(r);
	CHECK(during.get() == after.get());
	CHECK(during == after);
}

TEST_CASE("a node the full table cannot hold gets the interned zero") {
	flag_guard g;
	bdd_init<Bool, small>();
	auto x = sbdd::bit(77);
	for (uint_t n = 1; n <= 8 && !bdd_node_table_exhausted; ++n)
		(void) small_equal_pairs(n);
	REQUIRE(bdd_node_table_exhausted);
	bdd_node_table_exhausted = false;
	// 60 ? x77 : 0 needs a skeleton no function above has
	auto h = sh::get(typename sh::bdd_node_t(60, x, sbdd::F));
	CHECK(bdd_node_table_exhausted);
	CHECK(h.get() == sh::hfalse.get());
	CHECK(h == sh::hfalse);
}

TEST_CASE("after a collection the answers are those of a table that never filled") {
	flag_guard g;
	bdd_init<Bool, fresh>();
	bdd_init<Bool, filled>();
	using fh = bdd_handle<Bool, filled>;
	using fe = bdd<Bool, filled>;
	const auto expected = answers<fresh>();
	// held across the collections: its nodes must stay as they are
	const auto held = fh::bit(true, 1) ^ fh::bit(true, 2) ^ fh::bit(true, 3);
	const clauses held_clauses = held->dnf();
	for (int pass = 0; pass != 2; ++pass) {
		CAPTURE(pass);
		fill_table<filled>();
		REQUIRE(bdd_node_table_exhausted);
		CHECK(fe::V.size() == size_t{ 1 } << filled.idW);
		CHECK(fe::free_ids.empty());
		bdd_node_table_exhausted = false;
		collect_bdd_tables();
		// what is left: the constants and the nodes of held
		CHECK(fe::V.size() - fe::free_ids.size() <= 4);
		CHECK(fe::and_memo.empty());
		CHECK(held->dnf() == held_clauses);
		CHECK((fh::bit(true, 1) ^ fh::bit(true, 2) ^ fh::bit(true, 3))
			== held);
		CHECK(answers<filled>() == expected);
		CHECK_FALSE(bdd_node_table_exhausted);
	}
}

} // TEST_SUITE
