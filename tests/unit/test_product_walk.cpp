// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// product_walk.h: the walk of product_walk.h against `plain_products` below, which multiplies the expression out from left to right and shares no code with it. `plain_products` below is that walk: it shares no code
// with the other one and gives the products an expression has when it is
// multiplied out from left to right.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "product_walk.h"
#include "hoa_label.h"
#include "normalizer.h"
#include "satisfiability.h"

#include <algorithm>
#include <functional>
#include <random>
#include <set>

using namespace idni::tau_lang;

namespace {

/// An expression in one vector, the operands of a node before it, the root
/// last.
struct node_of { char kind; size_t lhs = 0, rhs = 0; }; // '&', '|', 'l', 't', 'f'
struct expression {
	std::vector<node_of> nodes;
	size_t add(char kind, size_t lhs = 0, size_t rhs = 0) {
		nodes.push_back({ kind, lhs, rhs });
		return nodes.size() - 1;
	}
};
/// against[i] holds j when the literals i and j contradict each other.
using contradictions = std::vector<std::vector<bool>>;
using products = std::vector<std::vector<size_t>>;

/// What the walk reads. With `whole_ors` an "or" one of whose operands is
/// held or true is taken whole, as the paths of a formula have it.
struct read_product {
	const expression& e;
	const contradictions& against;
	bool whole_ors;
	products out = {};
	std::vector<std::pair<size_t, choice_set>> held = {};

	bool holds(size_t literal) const {
		return std::ranges::any_of(held, [&](const auto& h) {
			return h.first == literal; });
	}
	product_step read(size_t at, choice_set& by, size_t& first,
		size_t& second)
	{
		const node_of& n = e.nodes[at];
		if (n.kind == 't') return product_step::taken;
		if (n.kind == 'f') return product_step::refused;
		if (n.kind == 'l') {
			if (holds(n.lhs)) return product_step::taken;
			for (const auto& [literal, brought] : held)
				if (against[literal][n.lhs]) {
					by |= brought;
					return product_step::refused;
				}
			held.emplace_back(n.lhs, by);
			return product_step::taken;
		}
		first = n.lhs, second = n.rhs;
		if (n.kind == '&') return product_step::both;
		return whole_ors && (given(first) || given(second))
			? product_step::taken : product_step::either;
	}
	bool given(size_t at) const {
		const node_of& n = e.nodes[at];
		return n.kind == 't' || (n.kind == 'l' && holds(n.lhs));
	}
	size_t size() const { return held.size(); }
	void keep(size_t n) { while (held.size() > n) held.pop_back(); }
	bool whole() {
		out.emplace_back();
		for (const auto& h : held) out.back().push_back(h.first);
		return true;
	}
};

void multiply_out(const expression& e, const contradictions& against,
	bool whole_ors, std::vector<size_t> todo, std::vector<size_t> held,
	products& out)
{
	auto has = [&](size_t l) { return std::ranges::count(held, l) > 0; };
	auto given = [&](size_t at) {
		const node_of& n = e.nodes[at];
		return n.kind == 't' || (n.kind == 'l' && has(n.lhs));
	};
	while (!todo.empty()) {
		const node_of n = e.nodes[todo.back()];
		todo.pop_back();
		if (n.kind == 'f') return;
		if (n.kind == 'l' && !has(n.lhs)) {
			for (size_t h : held) if (against[h][n.lhs]) return;
			held.push_back(n.lhs);
		} else if (n.kind == '&')
			todo.push_back(n.rhs), todo.push_back(n.lhs);
		else if (n.kind == '|') {
			if (whole_ors && (given(n.lhs) || given(n.rhs))) continue;
			for (size_t side : { n.lhs, n.rhs }) {
				todo.push_back(side);
				multiply_out(e, against, whole_ors, todo, held, out);
				todo.pop_back();
			}
			return;
		}
	}
	out.push_back(held);
}

products plain_products(const expression& e, const contradictions& against,
	bool whole_ors)
{
	products out;
	multiply_out(e, against, whole_ors, { e.nodes.size() - 1 }, {}, out);
	return out;
}

products walked(const expression& e, const contradictions& against,
	bool whole_ors)
{
	read_product r{ e, against, whole_ors };
	const bool ended = !for_each_product(e.nodes.size() - 1, r);
	CHECK_FALSE(ended);
	return r.out;
}

/// Literal 2v is a variable, 2v+1 its negation.
contradictions opposites(size_t variables) {
	contradictions c(2 * variables, std::vector<bool>(2 * variables));
	for (size_t l = 0; l < c.size(); ++l) c[l][l ^ 1] = true;
	return c;
}

/// Calls `f` on every tree of "and" and "or" over `leaves`, in this order.
void each_tree(const std::vector<node_of>& leaves,
	const std::function<void(const expression&)>& f)
{
	// the trees over the leaves from a to b, each added to an expression
	std::function<void(size_t, size_t, expression&,
		const std::function<void(size_t)>&)> over = [&](size_t a,
		size_t b, expression& e, const std::function<void(size_t)>& next)
	{
		const size_t before = e.nodes.size();
		if (b - a == 1) {
			e.nodes.push_back(leaves[a]);
			next(before);
			e.nodes.resize(before);
			return;
		}
		for (size_t cut = a + 1; cut < b; ++cut)
			over(a, cut, e, [&](size_t lhs) {
				over(cut, b, e, [&](size_t rhs) {
					for (char op : { '&', '|' }) {
						const size_t at = e.add(op, lhs, rhs);
						next(at);
						e.nodes.resize(at);
					}
				});
			});
	};
	expression e;
	over(0, leaves.size(), e, [&](size_t) { f(e); });
}

/// Calls `f` on every row of `n` literals over opposites, up to the names of
/// the variables.
void each_row(size_t n, std::vector<node_of>& row, size_t variables,
	const std::function<void()>& f)
{
	if (row.size() == n) return f();
	for (size_t l = 0; l <= 2 * variables; ++l) {
		row.push_back({ 'l', l });
		each_row(n, row, std::max(variables, l / 2 + 1), f);
		row.pop_back();
	}
}

size_t random_expression(std::mt19937& g, expression& e, size_t literals,
	int depth, bool top = true)
{
	const auto r = g() % 100;
	if (depth == 0 || (!top && r < 30)) {
		const auto q = g() % 100;
		return q < 3 ? e.add('t') : q < 6 ? e.add('f')
			: e.add('l', g() % literals);
	}
	const size_t lhs = random_expression(g, e, literals, depth - 1, false);
	const size_t rhs = random_expression(g, e, literals, depth - 1, false);
	return e.add(top || r < 65 ? '&' : '|', lhs, rhs);
}

/// `n` conjuncts "x or y" over names of their own. The part after them is
/// against the first side of the first one, or else against both sides of
/// a late one. So no product takes the first side of the first conjunct, and
/// the choices between the two tell nothing.
std::string spoilt_choices(size_t n, const std::function<std::string(char,
	size_t, bool)>& literal, const std::string& conj, const std::string& disj)
{
	const size_t late = n - n / 4;
	std::string s;
	for (size_t i = 0; i < n; ++i) s += "(" + literal('a', i, true) + disj
		+ literal('b', i, true) + ")" + conj;
	return s + "(" + literal('a', 0, false) + disj + "("
		+ literal('a', late, false) + conj + literal('b', late, false)
		+ "))";
}

} // namespace

TEST_SUITE("choice_set") {

	TEST_CASE("it holds what a set of numbers holds") {
		std::mt19937 g(1229);
		for (int k = 0; k < 400; ++k) {
			// numbers of one word, of a few, and far apart
			const size_t range = k % 3 == 0 ? 60 : k % 3 == 1 ? 200 : 5000;
			const size_t base = g() % 300;
			choice_set a, b;
			std::set<size_t> x, y;
			for (size_t i = g() % 6; i-- > 0;) {
				const size_t c = base + g() % range;
				a.insert(c), x.insert(c);
			}
			if (g() % 3 == 0) {
				const size_t n = g() % range;
				b = choice_set::first(n);
				for (size_t c = 0; c < n; ++c) y.insert(c);
			}
			for (size_t i = g() % 6; i-- > 0;) {
				const size_t c = g() % range;
				b.insert(c), y.insert(c);
			}
			a |= b;
			x.insert(y.begin(), y.end());
			while (!x.empty()) {
				REQUIRE_FALSE(a.empty());
				REQUIRE(a.last() == *x.rbegin());
				a.drop_last(), x.erase(std::prev(x.end()));
			}
			CHECK(a.empty());
			// an emptied set starts anew
			a.insert(base);
			CHECK(a.last() == base);
			a.drop_last();
			CHECK(a.empty());
		}
	}

	TEST_CASE("the first choices, around the ends of the words") {
		for (size_t n : std::vector<size_t>{ 0, 1, 63, 64, 65, 127, 128,
			129, 1000 })
		{
			CAPTURE(n);
			choice_set s = choice_set::first(n);
			for (size_t c = n; c-- > 0; s.drop_last())
				REQUIRE(s.last() == c);
			CHECK(s.empty());
		}
	}
}

TEST_SUITE("the walk over products") {

	// Every expression of up to five leaves over variables and their
	// negations: none lost, none added, the order kept.
	TEST_CASE("every small expression: the products of multiplying out") {
		for (size_t n = 1; n <= 5; ++n) {
			const contradictions against = opposites(n);
			size_t asked = 0, wrong = 0;
			std::vector<node_of> row;
			each_row(n, row, 0, [&] {
				each_tree(row, [&](const expression& e) {
					for (bool whole_ors : { false, true }) {
						++asked;
						wrong += walked(e, against, whole_ors)
							!= plain_products(e, against, whole_ors);
					}
				});
			});
			CAPTURE(n);
			CHECK(wrong == 0);
			CHECK(asked == std::vector<size_t>{ 0, 2, 12, 176, 3920,
				115136 }[n]);
		}
	}

	TEST_CASE("random expressions, any literals against each other") {
		std::mt19937 g(20261229);
		for (int k = 0; k < 4000; ++k) {
			const size_t literals = 6 + g() % 10;
			contradictions against(literals, std::vector<bool>(literals));
			for (size_t i = 0; i < literals; ++i)
				for (size_t j = 0; j < i; ++j) if (g() % 8 == 0)
					against[i][j] = against[j][i] = true;
			expression e;
			random_expression(g, e, literals, 4 + static_cast<int>(g() % 3));
			CAPTURE(k);
			for (bool whole_ors : { false, true })
				CHECK(walked(e, against, whole_ors)
					== plain_products(e, against, whole_ors));
		}
	}

	// Number each member on its first appearance in the plain expansion,
	// then read each product in that order. Two rules on different sides
	// of a choice can never require a merge.
	TEST_CASE("temporal members follow first appearances in the full expansion") {
		std::vector<node_of> leaves;
		trefs goals, rules;
		for (size_t i = 0; i < 5; ++i) {
			leaves.push_back({ 'l', i });
			tref v = tau::build_out_var_at_t_indexed(i, sbf_type_id<node_t>());
			goals.push_back(tau::build_wff_sometimes(tau::build_bf_neq_0(v)));
			rules.push_back(tau::build_wff_always(tau::build_bf_eq_0(v)));
		}
		each_tree(leaves, [&](const expression& e) {
			if (e.nodes.back().kind != '&') return;
			const auto rows = plain_products(e, contradictions(5,
				std::vector<bool>(5)), false);
			if (rows.size() == 1) return;
			std::vector<size_t> order;
			for (const auto& row : rows) for (size_t i : row)
				if (!std::ranges::count(order, i)) order.push_back(i);
			for (unsigned mask : { 0u, 3u, 10u, 17u, 31u }) {
				trefs parts;
				for (const auto& n : e.nodes) {
					if (n.kind == 'l')
						parts.push_back((mask >> n.lhs & 1 ? rules : goals)[n.lhs]);
					else parts.push_back(n.kind == '&'
						? tau::build_wff_and(parts[n.lhs], parts[n.rhs])
						: tau::build_wff_or(parts[n.lhs], parts[n.rhs]));
				}
				bool final = true;
				std::vector<trefs> expected;
				for (const auto& row : rows) {
					auto& want = expected.emplace_back();
					size_t always = 0;
					for (size_t i : order) if (std::ranges::count(row, i)) {
						const bool rule = (mask >> i) & 1;
						always += rule;
						want.push_back((rule ? rules : goals)[i]);
					}
					if (always > 1) final = false;
				}
				size_t at = 0;
				auto walked = walk_temporal_products<node_t>(parts.back(),
					[&](const trefs& row, bool complete) {
						REQUIRE(at < expected.size());
						CHECK(row == expected[at]);
						CHECK(complete == final);
						++at;
						return true;
					});
				REQUIRE(walked.has_value());
				CHECK(*walked);
				CHECK(at == expected.size());
			}
		});
	}

	// Keeping one number for each part in place of a set would end the walk too early here.
	TEST_CASE("the second side hangs on what spoilt the first") {
		constexpr size_t L = 0, p = 1, q = 2, a = 3, b = 4;
		contradictions against(5, std::vector<bool>(5));
		against[a][p] = against[p][a] = true;
		against[b][L] = against[L][b] = true;
		// L & (p | q) & (a | b): a is spoilt by p, b by L. With the
		// number of its "or" alone b would end the walk.
		expression e;
		size_t left = e.add('l', p), right = e.add('l', q);
		const size_t pq = e.add('|', left, right);
		left = e.add('l', a), right = e.add('l', b);
		const size_t ab = e.add('|', left, right);
		const size_t both = e.add('&', pq, ab);
		left = e.add('l', L);
		e.add('&', left, both);
		CHECK(walked(e, against, false) == products{ { L, q, a } });
		CHECK(walked(e, against, true) == products{ { L, q, a } });
	}

	TEST_CASE("the second side hangs on what brought its \"or\"") {
		constexpr size_t L = 0, p = 1, q = 2, a = 3, b = 4;
		contradictions against(5, std::vector<bool>(5));
		against[a][L] = against[L][a] = true;
		against[b][L] = against[L][b] = true;
		// L & ((p & (a | b)) | q): a and b are spoilt by L, and their "or"
		// is there by p. With the number of L alone b would end the walk.
		expression e;
		size_t left = e.add('l', a), right = e.add('l', b);
		const size_t ab = e.add('|', left, right);
		left = e.add('l', p);
		const size_t pab = e.add('&', left, ab);
		right = e.add('l', q);
		const size_t choice = e.add('|', pab, right);
		left = e.add('l', L);
		e.add('&', left, choice);
		CHECK(walked(e, against, false) == products{ { L, q } });
		CHECK(walked(e, against, true) == products{ { L, q } });
	}

	// The cases below end only when the walk passes over the choices that
	// have no part in the contradiction, more than a word of them: one
	// choice at a time they take 2^74 steps.
	constexpr size_t many = 100;

	TEST_CASE("labels: choices that tell nothing are passed over") {
		const auto e = hoa_label::read(spoilt_choices(many,
			[](char side, size_t i, bool positive) {
				return (positive ? "" : "!") + std::to_string(
					2 * i + (side == 'b')); }, "&", "|"));
		REQUIRE(e.has_value());
		hoa_label::cube want{ { 0, false }, { 1, true } }, seen;
		for (size_t i = 1; i < many; ++i) want[2 * i] = true;
		CHECK_FALSE(hoa_label::for_each_cube(*e, [&](const auto& c) {
			return seen = c, false; }));
		CHECK(seen == want);
	}

	TEST_CASE("paths: choices that tell nothing are passed over") {
		auto literal = [](char side, size_t i, bool positive) {
			return std::string("<:") + side + std::to_string(i) + ">"
				+ (positive ? " = 0" : " != 0"); };
		tref fm = parse_wff_or_fail(spoilt_choices(many, literal,
			" && ", " || "), false);
		REQUIRE(has_static_paths<node_t>(fm));
		std::vector<std::string> want{ literal('b', 0, true) }, seen;
		for (size_t i = 1; i < many; ++i)
			want.push_back(literal('a', i, true));
		want.push_back(literal('a', 0, false));
		CHECK_FALSE(for_each_static_path<node_t>(fm, [&](tref path) {
			for (tref c : get_cnf_wff_clauses<node_t>(path))
				seen.push_back(tau::get(c).to_str());
			return false;
		}));
		CHECK(seen == want);
	}
}

TEST_SUITE("the count of the paths asked") {

	static size_t count_of(const report& rep, std::string_view name) {
		size_t found = 0, value = 0;
		for (const auto& n : rep.nodes())
			if (n.tag == code::info_count && rep.str(n.key) == name)
				++found, value = static_cast<size_t>(n.value);
		REQUIRE(found == 1);
		return value;
	}

	TEST_CASE("some_path_sat counts to the first path with a run") {
		tref fm = parse_wff_or_fail(
			"<:a> = 0 || <:b> = 0 || <:c> = 0 || <:d> = 0");
		for (size_t with_run : std::vector<size_t>{ 1, 3, 0 }) {
			CAPTURE(with_run);
			size_t calls = 0;
			auto r = some_path_sat<node_t>(fm, [&](tref) {
				return result<bool>().with_value(++calls == with_run); });
			REQUIRE(r.has_value());
			CHECK(r.value() == (with_run != 0));
			CHECK(count_of(r.report(), "paths_asked")
				== (with_run ? with_run : 4));
			CHECK(count_of(r.report(), "first_path_with_run") == with_run);
		}
	}

	// The first path stands for one that normalization leaves open. The decision
	// loop has the answer, and can take long.
	TEST_CASE("an open path is asked to the end only where no other one has a run") {
		const tref open = parse_wff_or_fail(
			"ex x:sbf ex y:sbf ((x & y) != 0 && (x & y') != 0)");
		const tref none = parse_wff_or_fail("all x:sbf x = 0");
		const tref run = parse_wff_or_fail("<:b> = 0");
		for (tref left : { open, none }) for (bool another : { true, false }) {
			CAPTURE(another);
			std::vector<tref> asked;
			path_answers<node_t> paths;
			auto decide = [&](tref c) {
				asked.push_back(c);
				result<bool> v;
				if (c == left) return v.with_error(code::solver_error, "undecided");
				return v.with_value(another);
			};
			CHECK(paths.ask(left, decide));
			CHECK(paths.ask(run, decide) != another);
			auto r = paths.finish();
			CHECK(asked == std::vector<tref>{ left, run });
			REQUIRE(r.has_value());
			CHECK(r.value() == (another || left == open));
			CHECK(count_of(r.report(), "paths_asked") == 2);
			CHECK(count_of(r.report(), "first_path_with_run")
				== (another ? 2 : left == open ? 1 : 0));
		}
	}

	TEST_CASE("a verdict reads exactly the paths of the form through the first success") {
		const tref fm = spec_or_fail(
			"((F (i71[t]:sbf != 0)) || (F (i72[t]:sbf != 0))) && "
			"((F (o73[t]:sbf != 0)) || (F (o74[t]:sbf != 0))).");
		auto full = normalize_with_temp_simp<node_t>(fm);
		REQUIRE(full.has_value());
		tref check;
		{
			use_hooks_guard<node_t> off(false);
			check = inputs_as_outputs<node_t>(full.value());
		}
		trefs expected;
		for (tref c : expression_paths<node_t>(check)) expected.push_back(c);
		REQUIRE(expected.size() == 4);
		for (bool unknown : { false, true }) for (size_t win : { 1u, 3u, 0u }) {
			CAPTURE(win);
			CAPTURE(unknown);
			// A missing verdict on path two matters only if asked, as a
			// warning on success and an error on exhaustion.
			auto decide = [win, unknown](size_t k) {
				result<bool> v;
				if (unknown && k == 2)
					return v.with_error(code::solver_error, "undecided");
				return v.with_value(k == win);
			};
			size_t listed = 0;
			auto by_form = some_path_sat<node_t>(check,
				[&](tref) { return decide(++listed); });
			path_answers<node_t> paths;
			trefs read;
			auto reader = paths.reader(fm, true, [&](tref c) {
				read.push_back(c);
				return decide(read.size());
			});
			auto nf = normalize_with_temp_simp<node_t>(fm, asked_for::verdict(), reader);
			REQUIRE(nf.has_value());
			if (logging::level() <= boost::log::trivial::debug) {
				CHECK(nf.value() == full.value());
				CHECK(read.empty());
				continue;
			}
			CHECK(nf.value() == nullptr);
			auto by_row = paths.finish();
			REQUIRE(read.size() == (win ? win : expected.size()));
			CHECK(read.size() == listed);
			for (size_t i = 0; i < read.size(); ++i)
				CHECK(tau::subtree_equals(read[i], expected[i]));
			CHECK(count_of(by_row.report(), "paths_asked") == listed);
			CHECK(count_of(by_row.report(), "first_path_with_run") == win);
			REQUIRE(by_row.has_value() == (win != 0 || !unknown));
			if (by_row.has_value()) CHECK(by_row.value() == (win != 0));
			std::ostringstream a, b;
			by_form.report().print_pending(a);
			by_row.report().print_pending(b);
			CHECK(a.str() == b.str());
		}
		// A stopped verdict cannot supply a form to a later caller.
		auto again = normalize_with_temp_simp<node_t>(fm);
		REQUIRE(again.has_value());
		CHECK(tau::subtree_equals(again.value(), full.value()));
	}

	TEST_CASE("the reader skips only a repeat dropped by the join and hands back T") {
		const tref a = spec_or_fail("F (o84[t]:sbf != 0).");
		const tref b = spec_or_fail("F (o85[t]:sbf != 0).");
		trefs read;
		temporal_reader reader{ [](tref) { return true; }, [&](tref row) {
			read.push_back(row);
			return true;
		} };
		tref joined = tau::_F();
		for (tref row : { a, a, tau::_F(), b, a })
			CHECK(reader.append<node_t>(joined, row));
		CHECK(read == (trefs{a, b, a}));
		CHECK_FALSE(reader.append<node_t>(joined, tau::_T()));
		CHECK(tau::get(joined).equals_T());
		CHECK(read.size() == 3);
	}
}
