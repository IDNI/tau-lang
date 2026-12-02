// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file modular_word.h
 * @brief An unsigned word modulo 2^n, for any width n >= 1.
 */

#ifndef __IDNI__TAU__MODULAR_WORD_H__
#define __IDNI__TAU__MODULAR_WORD_H__

#include <algorithm>
#include <bit>
#include <cassert>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace idni::tau_lang {

/**
 * @brief Writes the binary digits @p bits, most significant first, into
 * @p words as 64-bit words, the least significant word first; words past the
 * digits are zero.
 * @pre @p words holds at least `(bits.size() + 63) / 64` words.
 */
inline void bits_to_words(std::string_view bits, std::span<uint64_t> words) {
	std::fill(words.begin(), words.end(), uint64_t{0});
	const size_t n = bits.size();
	if (n <= 64) {
		uint64_t w = 0;
		for (char ch : bits) w = w << 1 | (ch == '1');
		if (n) words[0] = w;
		return;
	}
	for (size_t i = 0; i < n; ++i)
		if (bits[n - 1 - i] == '1') words[i / 64] |= uint64_t{1} << (i % 64);
}

/**
 * @brief An unsigned integer modulo 2^n with the width n fixed per value.
 *
 * A width up to 64 lives in one inline word and allocates nothing; a wider
 * value is a vector of 64-bit words, least significant first. Every
 * operation walks the words through one code path for both, and keeps the
 * bits above n clear. Operands of one operation share their width.
 */
class modular_word {
public:
	/// The value @p value reduced modulo 2^@p n.
	explicit modular_word(size_t n, uint64_t value = 0) : n_(n) {
		assert(n >= 1);
		if (n > 64) big_.assign((n + 63) / 64, 0);
		words()[0] = value;
		trim();
	}

	/// The word whose @p bits are its n binary digits, most significant first.
	static modular_word from_bits(std::string_view bits) {
		modular_word r(bits.size());
		bits_to_words(bits, r.words());
		return r;
	}

	/// The n binary digits, most significant first.
	std::string to_bits() const {
		std::string s(n_, '0');
		for (size_t i = 0; i < n_; ++i)
			if (bit(n_ - 1 - i)) s[i] = '1';
		return s;
	}

	size_t width() const { return n_; }

	bool is_zero() const {
		return std::ranges::all_of(words(), [](uint64_t w) { return !w; });
	}

	/// The number of trailing zero bits; n for zero.
	size_t valuation() const {
		std::span<const uint64_t> w = words();
		for (size_t i = 0; i < w.size(); ++i)
			if (w[i]) return i * 64 + size_t(std::countr_zero(w[i]));
		return n_;
	}

	/// `true` when the value is 2^(n-1), its own negative.
	bool is_half() const { return bit(n_ - 1) && valuation() == n_ - 1; }

	/// `true` when the value is at most 2^(n-1).
	bool le_half() const { return !bit(n_ - 1) || is_half(); }

	modular_word operator+(const modular_word& o) const {
		assert(n_ == o.n_);
		modular_word r(n_);
		std::span<const uint64_t> a = words(), b = o.words();
		std::span<uint64_t> d = r.words();
		uint64_t carry = 0;
		for (size_t i = 0; i < d.size(); ++i) {
			uint64_t t = a[i] + carry;
			carry = t < carry;
			d[i] = t + b[i];
			carry += d[i] < t;
		}
		r.trim();
		return r;
	}

	modular_word operator-(const modular_word& o) const {
		assert(n_ == o.n_);
		modular_word r(n_);
		std::span<const uint64_t> a = words(), b = o.words();
		std::span<uint64_t> d = r.words();
		uint64_t borrow = 0;
		for (size_t i = 0; i < d.size(); ++i) {
			uint64_t t = a[i] - borrow;
			borrow = a[i] < borrow;
			d[i] = t - b[i];
			borrow += t < b[i];
		}
		r.trim();
		return r;
	}

	/// 2^n - x.
	modular_word operator-() const {
		modular_word r(n_);
		std::span<const uint64_t> a = words();
		std::span<uint64_t> d = r.words();
		uint64_t carry = 1;
		for (size_t i = 0; i < d.size(); ++i) {
			d[i] = ~a[i] + carry;
			carry = carry && !d[i];
		}
		r.trim();
		return r;
	}

	modular_word operator*(const modular_word& o) const {
		assert(n_ == o.n_);
		modular_word r(n_);
		std::span<const uint64_t> a = words(), b = o.words();
		std::span<uint64_t> d = r.words();
		if (d.size() == 1) {
			d[0] = a[0] * b[0];
			r.trim();
			return r;
		}
		for (size_t i = 0; i < d.size(); ++i) {
			uint64_t carry = 0;
			for (size_t j = 0; i + j < d.size(); ++j) {
				uint64_t hi, lo = mul_wide(a[i], b[j], hi);
				uint64_t t = d[i + j] + lo;
				hi += t < lo;
				d[i + j] = t + carry;
				hi += d[i + j] < carry;
				carry = hi;
			}
		}
		r.trim();
		return r;
	}

	/// The product as an integer, when it is below 2^n.
	std::optional<modular_word> mul_exact(const modular_word& o) const {
		assert(n_ == o.n_);
		modular_word r(n_);
		for (size_t k = 0; k < n_; ++k) {
			if (!o.bit(k)) continue;
			// `shl(k)` would push these bits past 2^n.
			if (!shr(n_ - k).is_zero()) return std::nullopt;
			modular_word next = r + shl(k);
			if (next < r) return std::nullopt;
			r = std::move(next);
		}
		return r;
	}

	/// The value times 2^@p k; zero when @p k >= n.
	modular_word shl(size_t k) const {
		modular_word r(n_);
		if (k >= n_) return r;
		std::span<const uint64_t> a = words();
		std::span<uint64_t> d = r.words();
		const size_t ws = k / 64, bs = k % 64;
		for (size_t i = ws; i < d.size(); ++i) {
			d[i] = a[i - ws] << bs;
			if (bs && i > ws) d[i] |= a[i - ws - 1] >> (64 - bs);
		}
		r.trim();
		return r;
	}

	/// The value divided by 2^@p k, rounded down; zero when @p k >= n.
	modular_word shr(size_t k) const {
		modular_word r(n_);
		if (k >= n_) return r;
		std::span<const uint64_t> a = words();
		std::span<uint64_t> d = r.words();
		const size_t ws = k / 64, bs = k % 64;
		for (size_t i = 0; i + ws < d.size(); ++i) {
			d[i] = a[i + ws] >> bs;
			if (bs && i + ws + 1 < d.size())
				d[i] |= a[i + ws + 1] << (64 - bs);
		}
		return r;
	}

	/// The unsigned quotient by @p d, rounded down; @p d nonzero.
	modular_word operator/(const modular_word& d) const {
		assert(n_ == d.n_ && !d.is_zero());
		modular_word q(n_), r(n_);
		for (size_t i = n_; i-- > 0;) {
			// `2r + 1` may pass 2ⁿ, but it is then above `d`, and the
			// difference, below `d`, is exact modulo 2ⁿ.
			const bool carry = r.bit(n_ - 1);
			r = r.shl(1);
			if (bit(i)) r.words()[0] |= 1;
			if (carry || !(r < d)) {
				r = r - d;
				q.words()[i / 64] |= uint64_t{1} << (i % 64);
			}
		}
		return q;
	}

	/**
	 * @brief The inverse modulo 2^n of an odd value, by the Newton step
	 * `y ← y·(2 − a·y)`, which doubles the bits of `y` that are correct.
	 * The seed `y = a` is correct to 3 bits, as `a·a ≡ 1 (mod 8)`; a wide
	 * value continues from the inverse of its low word.
	 */
	modular_word inverse() const {
		assert(bit(0));
		const uint64_t a = words()[0];
		uint64_t y = a;
		for (size_t ok = 3; ok < std::min<size_t>(n_, 64); ok *= 2)
			y *= 2 - a * y;
		modular_word r(n_, y);
		if (n_ <= 64) return r;
		const modular_word two(n_, 2);
		for (size_t ok = 64; ok < n_; ok *= 2) r = r * (two - *this * r);
		return r;
	}

	bool operator==(const modular_word&) const = default;

	/// Width first, then the numeric order.
	std::strong_ordering operator<=>(const modular_word& o) const {
		if (auto c = n_ <=> o.n_; c != 0) return c;
		std::span<const uint64_t> a = words(), b = o.words();
		for (size_t i = a.size(); i-- > 0;)
			if (auto c = a[i] <=> b[i]; c != 0) return c;
		return std::strong_ordering::equal;
	}

private:
	std::span<uint64_t> words() {
		return big_.empty() ? std::span<uint64_t>(&small_, 1) : big_;
	}
	std::span<const uint64_t> words() const {
		return big_.empty() ? std::span<const uint64_t>(&small_, 1) : big_;
	}

	bool bit(size_t i) const { return words()[i / 64] >> (i % 64) & 1; }

	void trim() {
		if (n_ % 64) words().back() &= (uint64_t{1} << n_ % 64) - 1;
	}

	/// The low half of a * b; @p hi gets the high half.
	static uint64_t mul_wide(uint64_t a, uint64_t b, uint64_t& hi) {
		const uint64_t a0 = a & 0xffffffff, a1 = a >> 32;
		const uint64_t b0 = b & 0xffffffff, b1 = b >> 32;
		const uint64_t p00 = a0 * b0, p01 = a0 * b1;
		const uint64_t p10 = a1 * b0, p11 = a1 * b1;
		const uint64_t mid = (p00 >> 32) + (p01 & 0xffffffff)
			+ (p10 & 0xffffffff);
		hi = p11 + (p01 >> 32) + (p10 >> 32) + (mid >> 32);
		return mid << 32 | (p00 & 0xffffffff);
	}

	size_t n_;
	uint64_t small_ = 0;
	std::vector<uint64_t> big_;
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__MODULAR_WORD_H__
