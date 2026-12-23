// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The canonical form and order of sbf values (sbf_canonical_* in sbf_ba.h):
// the printed text and the order depend only on the value and the variable
// names, never on the order in which the process first saw the names.

#include <cstdint>
#include <sstream>
#include <string>

#include "test_init.h"
#include "test_Bool_helpers.h"
#include "boolean_algebras/sbf/sbf_ba.h"
#define TAU_FIXTURE_TAU_BV_SBF
#include "fixture_packs.h"

using namespace idni::tau_lang;

namespace {

sbf_ba cf_one()  { bdd_init<Bool>(); return bdd_handle<Bool>::htrue; }
sbf_ba cf_zero() { bdd_init<Bool>(); return bdd_handle<Bool>::hfalse; }

// the variable of name n; its id is given on first sight
sbf_ba cf_var(const char* n) {
	bdd_init<Bool>();
	return bdd_handle<Bool>::bit(true, lit_var(var_dict(n)));
}

std::string cf_text(const sbf_ba& x) {
	std::stringstream ss;
	ss << x;
	return ss.str();
}

sbf_ba cf_parse(const std::string& src) {
	auto r = parse_sbf<tau_ba<bv, sbf_ba>, bv, sbf_ba>(src);
	REQUIRE(r.has_value());
	return std::get<sbf_ba>(r.value().first);
}

// every function of the variables vs, as truth tables (bit i of the table is
// the value at the assignment whose bits are i)
std::vector<sbf_ba> cf_all_functions(const std::vector<sbf_ba>& vs) {
	const size_t n = vs.size(), rows = size_t(1) << n;
	std::vector<sbf_ba> fs;
	for (size_t table = 0; table < (size_t(1) << rows); ++table) {
		sbf_ba f = cf_zero();
		for (size_t row = 0; row < rows; ++row) {
			if (!((table >> row) & 1)) continue;
			sbf_ba m = cf_one();
			for (size_t i = 0; i < n; ++i)
				m = m & (((row >> i) & 1) ? vs[i] : ~vs[i]);
			f = f | m;
		}
		fs.push_back(f);
	}
	return fs;
}

} // namespace

TEST_SUITE("sbf canonical form") {

	// z, y and x get their ids before a, so the engine orders them first;
	// the canonical order reads the names
	TEST_CASE("the printed form does not depend on the order of first sight") {
		sbf_ba z = cf_var("z"), y = cf_var("y"), x = cf_var("x");
		sbf_ba a = cf_var("a");
		// the engine's own clauses, with z first, are z and z' a: the
		// text the printer gave before ("a z' | z")
		bool z_alone = false;
		for (auto& c : (a | z)->dnf())
			if (c.second == std::vector<int_t>{ var_dict("z") }) z_alone = true;
		CHECK(z_alone);
		CHECK(cf_text(a | z) == "a | z");
		CHECK(cf_text(z | a) == "a | z");
		CHECK(cf_text(x & (y | z)) == "x y | x z");
		CHECK(cf_text(x & (~y | ~z)) == "x y' | x z'");
		CHECK(cf_text(~a & z) == "a' z");
		CHECK(cf_text(cf_one()) == "1");
		CHECK(cf_text(cf_zero()) == "0");
	}

	TEST_CASE("the canonical atoms are sorted by name") {
		sbf_ba z = cf_var("z"), a = cf_var("a"), y = cf_var("y");
		std::vector<int_t> atoms = sbf_canonical_atoms(z & a & y);
		REQUIRE(atoms.size() == 3);
		CHECK(var_dict(atoms[0]).value() == "a");
		CHECK(var_dict(atoms[1]).value() == "y");
		CHECK(var_dict(atoms[2]).value() == "z");
	}

	TEST_CASE("the canonical clauses are the cover in name order") {
		sbf_ba z = cf_var("z"), a = cf_var("a");
		REQUIRE(sbf_canonical_clauses(a | z).has_value());
		auto clauses = *sbf_canonical_clauses(a | z);
		const int_t ia = var_dict("a"), iz = var_dict("z");
		REQUIRE(clauses.size() == 2);
		CHECK(clauses[0] == std::vector<int_t>{ ia });
		CHECK(clauses[1] == std::vector<int_t>{ iz });
		auto c2 = *sbf_canonical_clauses(~a & z);
		REQUIRE(c2.size() == 1);
		CHECK(c2[0] == std::vector<int_t>{ -ia, iz });
		CHECK(sbf_canonical_clauses(cf_zero())->empty());
		REQUIRE(sbf_canonical_clauses(cf_one())->size() == 1);
		CHECK((*sbf_canonical_clauses(cf_one()))[0].empty());
	}

	TEST_CASE("the cover is the value and irredundant") {
		std::vector<sbf_ba> vs{ cf_var("z"), cf_var("b"), cf_var("c") };
		auto cube = [](const std::vector<int_t>& c) {
			sbf_ba r = cf_one();
			for (int_t l : c)
				r = r & bdd_handle<Bool>::bit(l > 0, lit_var(l));
			return r;
		};
		for (const sbf_ba& f : cf_all_functions(vs)) {
			auto cover = *sbf_canonical_clauses(f);
			sbf_ba all = cf_zero();
			for (auto& c : cover) all = all | cube(c);
			CHECK(all == f);
			for (size_t i = 0; i < cover.size(); ++i) {
				sbf_ba rest = cf_zero();
				for (size_t j = 0; j < cover.size(); ++j)
					if (j != i) rest = rest | cube(cover[j]);
				CHECK(rest != f);
			}
		}
	}

	// the data atoms come before the selectors in name order, the worst
	// order for the diagram's paths; the cover stays the eight clauses
	TEST_CASE("a multiplexer prints as its eight clauses") {
		sbf_ba x = cf_var("x"), y = cf_var("y"), z = cf_var("z");
		std::vector<sbf_ba> d;
		for (const char* n : { "a", "b", "c", "d", "e", "f", "g", "h" })
			d.push_back(cf_var(n));
		sbf_ba m = cf_zero();
		for (size_t k = 0; k < 8; ++k)
			m = m | (((k & 4) ? x : ~x) & ((k & 2) ? y : ~y)
				& ((k & 1) ? z : ~z) & d[k]);
		CHECK(cf_text(m) == "a x' y' z' | b x' y' z | c x' y z' | "
			"d x' y z | e x y' z' | f x y' z | g x y z' | h x y z");
	}

	TEST_CASE("the printed form reads back as the value") {
		std::vector<sbf_ba> vs{ cf_var("z"), cf_var("b"), cf_var("c") };
		for (const sbf_ba& f : cf_all_functions(vs))
			CHECK(cf_parse(cf_text(f)) == f);
	}

	TEST_CASE("the canonical order is total and extends the Boolean order") {
		std::vector<sbf_ba> vs{ cf_var("z"), cf_var("b"), cf_var("c") };
		std::vector<sbf_ba> fs = cf_all_functions(vs);
		for (const sbf_ba& f : fs) for (const sbf_ba& g : fs) {
			const int c = sbf_canonical_compare(f, g);
			CHECK(c == -sbf_canonical_compare(g, f));
			CHECK((c == 0) == (f == g));
			// f <= g as functions
			if ((f & ~g) == cf_zero()) CHECK(c <= 0);
		}
		// transitivity, on all triples of a smaller family
		std::vector<sbf_ba> gs = cf_all_functions({ cf_var("z"), cf_var("b") });
		for (const sbf_ba& f : gs) for (const sbf_ba& g : gs)
			for (const sbf_ba& h : gs)
				if (sbf_canonical_compare(f, g) < 0
					&& sbf_canonical_compare(g, h) < 0)
					CHECK(sbf_canonical_compare(f, h) < 0);
	}

	TEST_CASE("the canonical order reads the names, not the ids") {
		// z was seen before a: by ids z would be the first atom
		sbf_ba z = cf_var("z"), a = cf_var("a");
		// truth tables over (a, z) with a most significant: a' z < a z'
		CHECK(sbf_canonical_compare(~a & z, a & ~z) < 0);
		CHECK(sbf_canonical_compare(cf_zero(), ~a & z) < 0);
		CHECK(sbf_canonical_compare(a & ~z, cf_one()) < 0);
	}
	// a cyclic function: its irredundant cover has 6 clauses, the paths of
	// its diagram in name order 4, and those are printed
	TEST_CASE("the paths are printed when they are fewer") {
		auto block = [](const char* p, const char* q, const char* r,
			const char* s)
		{
			sbf_ba a = cf_var(p), b = cf_var(q), c = cf_var(r), d = cf_var(s);
			return (a & b & c) | (a & c & ~d) | (~a & ~b & ~c)
				| (~a & ~c & ~d) | (b & c & ~d) | (~b & ~c & ~d);
		};
		sbf_ba one_block = block("a", "b", "c", "d");
		CHECK(cf_text(one_block) == "a b c | a b' d' | a' b d' | a' b' c'");
		sbf_ba two = one_block & block("e", "f", "g", "h");
		REQUIRE(sbf_canonical_clauses(two).has_value());
		CHECK(sbf_canonical_clauses(two)->size() == 16);
	}

	// Values of 7 to 12 atoms exercise the word-level cofactors of the
	// truth table (an atom index of 6 or more moves whole words): the cover
	// must be the value and irredundant.
	TEST_CASE("the cover is the value for values of seven to twelve atoms") {
		std::vector<sbf_ba> v;
		for (const char* n : { "wa", "wb", "wc", "wd", "we", "wf", "wg",
			"wh", "wi", "wj", "wk", "wl" })
			v.push_back(cf_var(n));
		auto cube = [](const std::vector<int_t>& c) {
			sbf_ba r = cf_one();
			for (int_t l : c)
				r = r & bdd_handle<Bool>::bit(l > 0, lit_var(l));
			return r;
		};
		uint64_t seed = 61206;
		auto next = [&seed]() {
			seed = seed * 6364136223846793005ULL + 1442695040888963407ULL;
			return seed >> 33;
		};
		for (size_t n = 7; n <= 12; ++n) for (size_t round = 0; round < 5; ++round) {
			sbf_ba f = cf_zero();
			for (size_t k = 0; k < 6; ++k) {
				sbf_ba c = cf_one();
				for (size_t i = 0; i < n; ++i)
					switch (next() % 3) {
					case 0: c = c & v[i]; break;
					case 1: c = c & ~v[i]; break;
					default: break;
					}
				f = f | c;
			}
			auto cover = sbf_canonical_clauses(f);
			REQUIRE(cover.has_value());
			sbf_ba all = cf_zero();
			for (auto& c : *cover) all = all | cube(c);
			CHECK(all == f);
			for (size_t i = 0; i < cover->size(); ++i) {
				sbf_ba rest = cf_zero();
				for (size_t j = 0; j < cover->size(); ++j)
					if (j != i) rest = rest | cube((*cover)[j]);
				CHECK(rest != f);
			}
		}
	}

	// the engine's own text: its clauses, literals and clauses sorted as
	// text (the printer of devel)
	static std::string cf_engine_text(const sbf_ba& f) {
		std::set<std::string> clauses;
		for (const auto& c : f->dnf()) {
			std::set<std::string> lits;
			for (int_t v : c.second)
				lits.insert(var_dict(v < 0 ? -v : v).value()
					+ (v < 0 ? "'" : ""));
			std::string t;
			for (const auto& l : lits) t += (t.empty() ? "" : " ") + l;
			clauses.insert(t);
		}
		std::string r;
		for (const auto& c : clauses) r += (r.empty() ? "" : " | ") + c;
		return r;
	}

	// Up to 12 atoms the cover is computed on the truth table; beyond, by the
	// same procedure on the engine's diagram, still in the order of names.
	TEST_CASE("twelve and thirteen atoms print canonically") {
		// seen in reverse order of name
		std::vector<sbf_ba> v;
		for (const char* n : { "tl", "tk", "tj", "ti", "th", "tg", "tf",
			"te", "td", "tc", "tb", "ta", "tm" })
			v.push_back(cf_var(n));
		// v[11] is ta, v[10] tb, ... v[0] tl, v[12] tm
		sbf_ba twelve = cf_zero();
		for (size_t k = 0; k < 12; k += 2) twelve = twelve | (v[k] & v[k + 1]);
		REQUIRE(sbf_canonical_atoms(twelve).size() == 12);
		REQUIRE(sbf_canonical_clauses(twelve).has_value());
		CHECK(cf_text(twelve) == "ta tb | tc td | te tf | tg th | ti tj | tk tl");
		sbf_ba thirteen = twelve | (v[12] & v[0]);
		REQUIRE(sbf_canonical_atoms(thirteen).size() == 13);
		REQUIRE(sbf_canonical_clauses(thirteen).has_value());
		const std::string canonical =
			"ta tb | tc td | te tf | tg th | ti tj | tk tl | tl tm";
		CHECK(cf_text(thirteen) == canonical);
		// the engine's clauses, with tl first, read otherwise
		CHECK(cf_engine_text(thirteen) != canonical);
	}

	// The same values over two sets of 16 names, one seen in the order of
	// name and one in reverse, so the engine orders them oppositely: their
	// texts agree but for the names, and each cover is the value and
	// irredundant.
	TEST_CASE("more than twelve atoms print the same in either order of first sight") {
		const std::string letters = "abcdefghijklmnop";
		std::vector<sbf_ba> r(16), s(16);
		for (size_t i = 0; i < 16; ++i)
			r[i] = cf_var(("r" + letters.substr(i, 1)).c_str());
		for (size_t i = 16; i-- > 0; )
			s[i] = cf_var(("s" + letters.substr(i, 1)).c_str());
		auto as_s = [](std::string t) {
			for (char& c : t) if (c == 'r') c = 's';
			return t;
		};
		auto cube = [](const std::vector<int_t>& c) {
			sbf_ba x = cf_one();
			for (int_t l : c)
				x = x & bdd_handle<Bool>::bit(l > 0, lit_var(l));
			return x;
		};
		// (m | a) b c ... l: the engine puts ra, and sm, on top
		auto shape = [](const std::vector<sbf_ba>& v) {
			sbf_ba f = v[12] | v[0];
			for (size_t i = 1; i < 12; ++i) f = f & v[i];
			return f;
		};
		CHECK(cf_text(shape(r)) == "ra rb rc rd re rf rg rh ri rj rk rl | "
			"rb rc rd re rf rg rh ri rj rk rl rm");
		CHECK(cf_text(shape(s)) == as_s(cf_text(shape(r))));
		uint64_t seed = 61217;
		auto next = [&seed]() {
			seed = seed * 6364136223846793005ULL + 1442695040888963407ULL;
			return seed >> 33;
		};
		for (size_t n = 13; n <= 16; ++n) for (size_t round = 0; round < 5; ++round) {
			sbf_ba fr = cf_zero(), fs = cf_zero();
			for (size_t k = 0; k < 6; ++k) {
				sbf_ba cr = cf_one(), cs = cf_one();
				for (size_t i = 0; i < n; ++i)
					switch (next() % 3) {
					case 0: cr = cr & r[i], cs = cs & s[i]; break;
					case 1: cr = cr & ~r[i], cs = cs & ~s[i]; break;
					default: break;
					}
				fr = fr | cr, fs = fs | cs;
			}
			CHECK(cf_text(fs) == as_s(cf_text(fr)));
			auto cover = sbf_canonical_clauses(fr);
			REQUIRE(cover.has_value());
			sbf_ba all = cf_zero();
			for (auto& c : *cover) all = all | cube(c);
			CHECK(all == fr);
			for (size_t i = 0; i < cover->size(); ++i) {
				sbf_ba rest = cf_zero();
				for (size_t j = 0; j < cover->size(); ++j)
					if (j != i) rest = rest | cube((*cover)[j]);
				CHECK(rest != fr);
			}
		}
	}

	// Above 12 atoms a value whose covers have more than 256 clauses (a
	// parity of 13 atoms has 4096) prints the engine's own text: its
	// Shannon form, which stays short.
	TEST_CASE("thirteen atoms of more than 256 clauses print as the engine does") {
		sbf_ba f = cf_zero();
		for (const char* n : { "xa", "xb", "xc", "xd", "xe", "xf", "xg",
			"xh", "xi", "xj", "xk", "xl", "xm" })
			f = f ^ cf_var(n);
		REQUIRE(sbf_canonical_atoms(f).size() == 13);
		CHECK_FALSE(sbf_canonical_clauses(f).has_value());
		const std::string t = cf_text(f);
		CHECK_FALSE(t.empty());
		CHECK(t.size() < 1000);
	}

	// Printing a value of at most 12 atoms builds neither a handle nor a
	// node in the shared table: such a print cannot fill it. Above 12 atoms
	// the cover is computed on the engine's table.
	TEST_CASE("printing builds nothing in the shared table") {
		std::vector<sbf_ba> v;
		for (const char* n : { "ul", "uk", "uj", "ui", "uh", "ug", "uf",
			"ue", "ud", "uc", "ub", "ua" })
			v.push_back(cf_var(n));
		sbf_ba small_v = cf_zero();
		for (size_t k = 0; k < 12; k += 2)
			small_v = small_v | (v[k] & ~v[k + 1]);
		const size_t handles = bdd_handle<Bool>::Mn().size();
		const size_t nodes = bdd<Bool>::V.size();
		CHECK_FALSE(cf_text(small_v).empty());
		CHECK(bdd_handle<Bool>::Mn().size() == handles);
		CHECK(bdd<Bool>::V.size() == nodes);
	}
}
