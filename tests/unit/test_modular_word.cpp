// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "heuristics/modular_word.h"

#include <set>

namespace {

const size_t widths[] = { 1, 8, 63, 64, 65, 128, 130 };

uint64_t mask(size_t n) { return n >= 64 ? ~uint64_t{0} : (uint64_t{1} << n) - 1; }

// Digit-string reference, most significant digit first.
string ref_shl(const string& a, size_t k) {
	const size_t n = a.size();
	return k >= n ? string(n, '0') : a.substr(k) + string(k, '0');
}

string ref_shr(const string& a, size_t k) {
	const size_t n = a.size();
	return k >= n ? string(n, '0') : string(k, '0') + a.substr(0, n - k);
}

string ref_add(const string& a, const string& b) {
	string r(a.size(), '0');
	int carry = 0;
	for (size_t i = a.size(); i-- > 0;) {
		int s = (a[i] == '1') + (b[i] == '1') + carry;
		r[i] = s & 1 ? '1' : '0';
		carry = s >> 1;
	}
	return r;
}

string ref_neg(const string& a) {
	string inv = a;
	for (char& c : inv) c = c == '1' ? '0' : '1';
	string one(a.size(), '0');
	one.back() = '1';
	return ref_add(inv, one);
}

string ref_sub(const string& a, const string& b) { return ref_add(a, ref_neg(b)); }

string ref_mul(const string& a, const string& b) {
	string r(a.size(), '0');
	for (size_t j = 0; j < b.size(); ++j)
		if (b[b.size() - 1 - j] == '1') r = ref_add(r, ref_shl(a, j));
	return r;
}

// Zero, one, two, the half and its neighbours, all ones, alternating
// digits and a few pseudo-random patterns.
vector<string> sample(size_t n) {
	vector<string> v;
	string z(n, '0');
	v.push_back(z);
	string one = z; one.back() = '1'; v.push_back(one);
	string two = n > 1 ? z : one; if (n > 1) two[n - 2] = '1'; v.push_back(two);
	string half = z; half[0] = '1'; v.push_back(half);
	v.push_back(ref_sub(half, one));
	v.push_back(ref_add(half, one));
	v.push_back(string(n, '1'));
	string alt = z;
	for (size_t i = 0; i < n; i += 2) alt[i] = '1';
	v.push_back(alt);
	uint64_t s = 0x9e3779b97f4a7c15ull + n;
	for (int k = 0; k < 4; ++k) {
		string p = z;
		for (size_t i = 0; i < n; ++i) {
			s = s * 6364136223846793005ull + 1442695040888963407ull;
			p[i] = s >> 63 ? '1' : '0';
		}
		v.push_back(p);
	}
	return v;
}

modular_word one_of(size_t n) { return modular_word(n, 1); }

} // namespace

TEST_SUITE("modular_word") {

	TEST_CASE("bits_to_words") {
		uint64_t one = 7;
		bits_to_words("", { &one, 1 });
		CHECK(one == 0);
		bits_to_words("1", { &one, 1 });
		CHECK(one == 1);
		bits_to_words("11001000", { &one, 1 });
		CHECK(one == 200);
		bits_to_words(std::string(64, '1'), { &one, 1 });
		CHECK(one == ~uint64_t{0});
		// 2^64 + 5 over 65 digits, and the word past them cleared
		std::vector<uint64_t> words{ 9, 9, 9 };
		bits_to_words("1" + std::string(61, '0') + "101", words);
		CHECK(words == std::vector<uint64_t>{ 5, 1, 0 });
		// 128 digits: the high word all ones, the low word 2^63
		words.assign(2, 0);
		bits_to_words(std::string(65, '1') + std::string(63, '0'), words);
		CHECK(words == std::vector<uint64_t>{ uint64_t{1} << 63, ~uint64_t{0} });
	}
	TEST_CASE("construction reduces modulo 2^n") {
		CHECK(modular_word(8, 0x1ff).to_bits() == "11111111");
		CHECK(modular_word(1, 3).to_bits() == "1");
		CHECK(modular_word(1, 2).is_zero());
		CHECK(modular_word(64, ~uint64_t{0}).to_bits() == string(64, '1'));
		CHECK(modular_word(65, ~uint64_t{0}).to_bits()
			== "0" + string(64, '1'));
		CHECK(modular_word(130, 5).to_bits() == string(127, '0') + "101");
		for (size_t n : widths) {
			CHECK(modular_word(n).is_zero());
			CHECK(!one_of(n).is_zero());
			CHECK(modular_word(n).width() == n);
		}
	}

	TEST_CASE("digits round trip") {
		for (size_t n : widths)
			for (const string& d : sample(n)) {
				modular_word w = modular_word::from_bits(d);
				CHECK(w.width() == n);
				CHECK(w.to_bits() == d);
			}
		CHECK(modular_word::from_bits("1010") == modular_word(4, 10));
	}

	TEST_CASE("up to 64 bits agrees with masked uint64_t") {
		for (size_t n : widths) {
			if (n > 64) continue;
			const uint64_t m = mask(n);
			vector<uint64_t> vals;
			for (const string& d : sample(n))
				vals.push_back(std::stoull(d, nullptr, 2));
			for (uint64_t a : vals) {
				modular_word x(n, a);
				CHECK((-x) == modular_word(n, (~a + 1) & m));
				CHECK(x.is_zero() == (a == 0));
				CHECK(x.valuation() == (a ? size_t(std::countr_zero(a)) : n));
				const uint64_t h = uint64_t{1} << (n - 1);
				CHECK(x.is_half() == (a == h));
				CHECK(x.le_half() == (a <= h));
				for (size_t k : { size_t(0), n - 1, n, n + 1, size_t(200) })
					CHECK(x.shl(k) == modular_word(n,
						k >= n ? 0 : (a << k) & m));
				for (uint64_t b : vals) {
					modular_word y(n, b);
					CHECK((x + y) == modular_word(n, (a + b) & m));
					CHECK((x - y) == modular_word(n, (a - b) & m));
					CHECK((x * y) == modular_word(n, (a * b) & m));
					if (b) CHECK((x / y) == modular_word(n, a / b));
					CHECK((x == y) == (a == b));
					CHECK((x <=> y) == (a <=> b));
				}
			}
		}
	}

	TEST_CASE("every width agrees with the digit-string reference") {
		for (size_t n : widths) {
			vector<string> vals = sample(n);
			for (const string& a : vals) {
				modular_word x = modular_word::from_bits(a);
				CHECK((-x).to_bits() == ref_neg(a));
				for (size_t k : { size_t(0), size_t(1), n - 1, n, n + 1,
					size_t(64), size_t(1000) })
						CHECK(x.shl(k).to_bits() == ref_shl(a, k));
				for (size_t k : { size_t(0), size_t(1), n - 1, n, n + 1,
					size_t(63), size_t(64), size_t(65), size_t(1000) })
						CHECK(x.shr(k).to_bits() == ref_shr(a, k));
				for (const string& b : vals) {
					modular_word y = modular_word::from_bits(b);
					CHECK((x + y).to_bits() == ref_add(a, b));
					CHECK((x - y).to_bits() == ref_sub(a, b));
					CHECK((x * y).to_bits() == ref_mul(a, b));
					CHECK((x == y) == (a == b));
					CHECK((x <=> y) == (a <=> b));
					CHECK((x - y + y) == x);
					CHECK((x + -y) == (x - y));
				}
			}
		}
	}

	TEST_CASE("wide values by hand") {
		const modular_word two64 = modular_word(128, 1).shl(64);
		const modular_word max128 = -one_of(128);
		CHECK((two64 * two64).is_zero());
		CHECK(max128.to_bits() == string(128, '1'));
		CHECK((max128 * max128) == one_of(128));
		CHECK((max128 + one_of(128)).is_zero());
		CHECK((modular_word(128).is_zero()));
		CHECK((modular_word(128) - one_of(128)) == max128);

		// carry and borrow across the word boundary
		modular_word low_max(128, ~uint64_t{0});
		CHECK((low_max + one_of(128)) == two64);
		CHECK((two64 - one_of(128)) == low_max);
		CHECK((low_max * low_max).to_bits()
			== string(63, '1') + "0" + string(63, '0') + "1");

		// 130 bits: 2^129 is the half; twice it wraps to zero
		const modular_word half130 = one_of(130).shl(129);
		CHECK(half130.is_half());
		CHECK((half130 + half130).is_zero());
		CHECK((half130 * modular_word(130, 2)).is_zero());
		CHECK(-half130 == half130);

		// 65 bits: 2^64 is the lowest bit of the second word
		const modular_word w65 = one_of(65).shl(64);
		CHECK(w65.is_half());
		CHECK((w65 - one_of(65)) == modular_word(65, ~uint64_t{0}));
		CHECK((w65 + w65).is_zero());
	}

	TEST_CASE("shift") {
		for (size_t n : widths) {
			modular_word x = one_of(n);
			CHECK(x.shl(0) == x);
			CHECK(x.shl(n - 1).is_half());
			CHECK(x.shl(n).is_zero());
			CHECK(x.shl(n + 64).is_zero());
			CHECK(x.shl(1000).is_zero());
			modular_word all = -x;
			CHECK(all.shl(n - 1).is_half());
			CHECK(all.shl(n).is_zero());
			if (n > 1) CHECK(x.shl(1) * modular_word(n, 3) == x.shl(1) + x.shl(2));
		}
		CHECK(modular_word(8, 0x81).shl(1) == modular_word(8, 0x02));
		CHECK(modular_word(130, 3).shl(64).to_bits()
			== string(64, '0') + "11" + string(64, '0'));
	}

	TEST_CASE("multiplying by a power of two is the shift") {
		for (size_t n : widths)
			for (const string& d : sample(n)) {
				modular_word x = modular_word::from_bits(d);
				for (size_t k = 0; k < n; k += 1 + n / 9)
					CHECK(x * one_of(n).shl(k) == x.shl(k));
			}
	}

	TEST_CASE("valuation") {
		for (size_t n : widths) {
			CHECK(modular_word(n).valuation() == n);
			for (size_t k = 0; k < n; ++k) {
				modular_word p = one_of(n).shl(k);
				CHECK(p.valuation() == k);
				CHECK((p + p.shl(1) + p.shl(2)).valuation() == k);
				CHECK((-p).valuation() == k);
			}
		}
	}

	TEST_CASE("comparison with the half") {
		for (size_t n : widths) {
			const modular_word half = one_of(n).shl(n - 1);
			CHECK(half.is_half());
			CHECK(half.le_half());
			CHECK(-half == half);
			CHECK(!modular_word(n).is_half());
			CHECK(modular_word(n).le_half());
			CHECK(-one_of(n) == (half - one_of(n)) + half);
			if (n == 1) {
				CHECK(one_of(1).is_half());
				continue;
			}
			CHECK((half - one_of(n)).le_half());
			CHECK(!(half - one_of(n)).is_half());
			CHECK(!(half + one_of(n)).le_half());
			CHECK((-one_of(n)).le_half() == false);
			CHECK(!one_of(n).is_half());
		}
	}

	TEST_CASE("the quotient of wide values") {
		for (size_t n : { 65u, 128u, 130u }) {
			const modular_word one = one_of(n);
			const modular_word top = -one;
			CHECK(top / top == one);
			CHECK(top / one == top);
			CHECK(top / one.shl(n - 1) == one);
			CHECK(top.shl(3) / one.shl(3) == top.shr(3));
			uint64_t s = 0x9e3779b97f4a7c15ull + n;
			for (int k = 0; k < 100; ++k) {
				string da(n, '0'), dd(n, '0');
				for (size_t i = 0; i < n; ++i) {
					s = s * 6364136223846793005ull + 1442695040888963407ull;
					da[i] = s >> 63 ? '1' : '0';
					dd[i] = i > n / 2 && s >> 62 & 1 ? '1' : '0';
				}
				const modular_word a = modular_word::from_bits(da);
				const modular_word d = modular_word::from_bits(dd);
				if (d.is_zero()) continue;
				const modular_word q = a / d, r = a - q * d;
				CHECK(q.mul_exact(d).has_value());
				CHECK(!(a < q * d));
				CHECK(r < d);
			}
		}
	}

	TEST_CASE("the inverse of an odd value") {
		for (size_t n : { 1u, 7u, 8u, 63u, 64u, 65u, 128u }) {
			const modular_word one = one_of(n);
			CHECK(one.inverse() == one);
			CHECK((-one).inverse() == -one);
			uint64_t s = 0x2545f4914f6cdd1dull + n;
			for (int k = 0; k < 200; ++k) {
				string d(n, '0');
				for (size_t i = 0; i < n; ++i) {
					s = s * 6364136223846793005ull + 1442695040888963407ull;
					d[i] = s >> 63 ? '1' : '0';
				}
				d.back() = '1';
				const modular_word a = modular_word::from_bits(d);
				CHECK(a * a.inverse() == one);
			}
		}
		CHECK(modular_word(8, 3).inverse() == modular_word(8, 171));
	}

	TEST_CASE("total order and use as a key") {
		for (size_t n : widths) {
			const vector<string> vals = sample(n);
			set<modular_word> s;
			for (const string& d : vals) s.insert(modular_word::from_bits(d));
			string prev;
			for (const modular_word& w : s) {
				CHECK(prev <= w.to_bits());
				prev = w.to_bits();
			}
			CHECK(s.size() == set<string>(vals.begin(), vals.end()).size());
		}
		CHECK(modular_word(8, 5) < modular_word(8, 6));
		CHECK(modular_word(8, 5) < modular_word(9, 0));
	}
}
