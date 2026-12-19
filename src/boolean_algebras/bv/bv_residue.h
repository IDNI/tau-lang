// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#pragma once

// Decision of same-width modular equations in a quantifier-free matrix
// or a closed all/ex prefix. This path produces no model. A nullopt
// result leaves the decision to the caller's existing solvers.
#include <cvc5/cvc5.h>
#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cstdint>
#include <map>
#include <optional>
#include <utility>
#include <vector>

namespace idni::tau_lang::bv_residue {
using Time = std::chrono::steady_clock::time_point;
// Ring modulo 2^512. Every supported Tau modulus divides this modulus.
// Only small nonnegative values are passed to the single-limb constructor.
struct Word {
	static constexpr int N = 16;
	std::array<std::uint32_t, N> limbs{};
	Word() = default;
	Word(std::uint32_t x) { limbs[0] = x; }
	bool operator==(const Word&) const = default;
	explicit operator bool() const {
		for (auto x : limbs)
			if (x) return true;
		return false;
	}
	explicit operator std::uint64_t() const { return limbs[0] | (std::uint64_t(limbs[1]) << 32); }
	friend Word operator+(Word a, const Word& b) {
		std::uint64_t c = 0;
		for (int i = 0; i < N; ++i) {
			c += std::uint64_t(a.limbs[i]) + b.limbs[i];
			a.limbs[i] = std::uint32_t(c);
			c >>= 32;
		}
		return a;
	}
	friend Word operator-(Word a, const Word& b) {
		std::uint64_t borrow = 0;
		for (int i = 0; i < N; ++i) {
			auto prev = a.limbs[i];
			std::uint64_t amount = b.limbs[i] + borrow;
			a.limbs[i] = std::uint32_t(prev - amount);
			borrow = prev < amount;
		}
		return a;
	}
	friend Word operator*(const Word& a, const Word& b) {
		Word r;
		for (int i = 0; i < N; ++i)
			if (a.limbs[i]) {
				std::uint64_t carry = 0;
				for (int j = 0; j < N - i; ++j) {
					carry += std::uint64_t(a.limbs[i]) * b.limbs[j] + r.limbs[i + j];
					r.limbs[i + j] = std::uint32_t(carry);
					carry >>= 32;
				}
			}
		return r;
	}
	friend Word operator&(Word a, const Word& b) {
		for (int i = 0; i < N; ++i) a.limbs[i] &= b.limbs[i];
		return a;
	}
	friend Word operator|(Word a, const Word& b) {
		for (int i = 0; i < N; ++i) a.limbs[i] |= b.limbs[i];
		return a;
	}
	friend Word operator<<(const Word& a, unsigned count) {
		Word r;
		if (count >= 32 * N) return r;
		int offset = int(count / 32), bits = int(count % 32);
		for (int i = offset; i < N; ++i) {
			r.limbs[i] = a.limbs[i - offset] << bits;
			if (bits && i > offset) r.limbs[i] |= a.limbs[i - offset - 1] >> (32 - bits);
		}
		return r;
	}
	friend Word operator>>(const Word& a, unsigned count) {
		Word r;
		if (count >= 32 * N) return r;
		int offset = int(count / 32), bits = int(count % 32);
		for (int i = 0; i + offset < N; ++i) {
			r.limbs[i] = a.limbs[i + offset] >> bits;
			if (bits && i + offset + 1 < N) r.limbs[i] |= a.limbs[i + offset + 1] << (32 - bits);
		}
		return r;
	}
};
using U = Word;
using K = cvc5::Kind;
using T = cvc5::Term;
using Row = std::vector<U>;
// The empty key is the constant term. A nonempty key contains sorted
// typed symbol ids, with repetitions. Its length is the total degree.
using Monomial = std::vector<uint8_t>;
using Poly = std::map<Monomial, U>;


// Resource limits are admission guards for this implementation. They
// cannot produce an unsatisfiable verdict. All state is local to one call.
struct Trial {
	static constexpr int max_width = 384, max_depth = 64, max_visits = 4096;
	static constexpr unsigned max_vars = 64, max_rows = 128;
	static constexpr int degree = 4;
	static constexpr int max_products = 16384, max_transforms = 16384;
	using Diff = std::array<U, degree + 1>;
	explicit Trial(Time limit) : deadline(limit) {}
	Time deadline;
	int width = 0, visits = 0, transforms = 0, products = 0;
	U mask = 0;
	std::map<T, uint8_t> symbols;
	std::vector<Poly> eq;
	bool visit(int d) {
		return d <= max_depth && ++visits <= max_visits && std::chrono::steady_clock::now() < deadline;
	}
	bool accept_width(const T& t) {
		auto s = t.getSort();
		if (!s.isBitVector()) return false;
		auto w = s.getBitVectorSize();
		if (!w || w > max_width || (width && w != unsigned(width))) return false;
		if (!width) {
			width = int(w);
			mask = (U(1) << w) - 1;
		}
		return true;
	}
	void add(Poly& a, const Poly& b, bool minus) {
		for (const auto& [k, v] : b) {
			auto& x = a[k];
			x = (minus ? x - v : x + v) & mask;
			if (x == 0) a.erase(k);
		}
	}
	std::optional<Poly> multiply(const Poly& a, const Poly& b) {
		Poly p;
		for (auto& [i, x] : a)
			for (auto& [j, y] : b) {
				if (++products > max_products || i.size() + j.size() > size_t(degree)) return std::nullopt;
				auto k = i;
				k.insert(k.end(), j.begin(), j.end());
				if (!i.empty() && !j.empty() && i.back() > j.front())
					std::sort(k.begin(), k.end());
				auto& v = p[k];
				v = (v + x * y) & mask;
				if (v == 0) p.erase(k);
			}
		return p;
	}
	std::optional<Poly> expression(const T& t, int d) {
		if (!visit(d) || !accept_width(t)) return std::nullopt;
		auto k = t.getKind();
		auto n = t.getNumChildren();
		if (k == K::CONST_BITVECTOR) {
			U a = 0;
			auto text = t.getBitVectorValue(2);
			if (text.empty() || text.size() > unsigned(width)) return std::nullopt;
			for (char c : text) {
				if (c != '0' && c != '1') return std::nullopt;
				a = (a << 1) | unsigned(c - '0');
			}
			if (a == 0) return Poly{};
			return Poly{{Monomial{}, a}};
		}
		if (k == K::VARIABLE) {
			auto it = symbols.find(t);
			if (it == symbols.end()) return std::nullopt;
			return Poly{{Monomial{it->second}, 1}};
		}
		if (k == K::CONSTANT) {
			auto it = symbols.emplace(t, uint8_t(symbols.size())).first;
			if (symbols.size() > max_vars) return std::nullopt;
			return Poly{{Monomial{it->second}, 1}};
		}
		if (k == K::BITVECTOR_NEG && n == 1) {
			auto a = expression(t[0], d + 1);
			if (!a) return std::nullopt;
			Poly p;
			add(p, *a, true);
			return p;
		}
		if (n < 2 || !(k == K::BITVECTOR_ADD || k == K::BITVECTOR_MULT || (k == K::BITVECTOR_SUB && n == 2))) return std::nullopt;
		auto p = expression(t[0], d + 1);
		if (!p) return std::nullopt;
		for (size_t i = 1; i < n; ++i) {
			auto a = expression(t[i], d + 1);
			if (!a) return std::nullopt;
			if (k == K::BITVECTOR_MULT) {
				p = multiply(*p, *a);
				if (!p) return std::nullopt;
			} else add(*p, *a, k == K::BITVECTOR_SUB);
		}
		return p;
	}
	bool read(const T& t, int d = 0) {
		if (!visit(d)) return false;
		if (t.getKind() == K::AND && t.getNumChildren() >= 2) {
			for (auto c : t)
				if (!read(c, d + 1)) return false;
			return true;
		}
		if (eq.size() >= max_rows || t.getKind() != K::EQUAL || t.getNumChildren() != 2) return false;
		auto a = expression(t[0], d + 1);
		if (!a) return false;
		auto b = expression(t[1], d + 1);
		if (!b) return false;
		add(*a, *b, true);
		eq.push_back(std::move(*a));
		return true;
	}
	// All coefficients are masked after each operation. The valuation of
	// zero is capped at the bit width, the top element of the ideal chain.
	int val(const U& n) const {
		for (int i = 0; i < width; i += 64) {
			const auto chunk = uint64_t(n >> unsigned(i));
			if (chunk) return i + std::countr_zero(chunk);
		}
		return width;
	}
	U inverse_odd(const U& odd, int bits) const {
		U inv = 1;
		for (int t = 1; t < bits; t *= 2) inv = (inv * (2 - odd * inv)) & mask;
		return inv;
	}
	// Select the lowest valuation in the whole active rectangle. Relative to
	// this pivot, every remaining coefficient is divisible by the pivot power.
	std::optional<bool> linear() {
		size_t n = symbols.size(), m = eq.size();
		std::vector<Row> a(m, Row(n + 1));
		for (size_t i = 0; i < m; ++i)
			for (auto& [k, x] : eq[i]) a[i][k.empty() ? n : k[0]] = x;
		return eliminate(a, n);
	}
	// Only the first n columns are eligible pivots. Every trailing
	// column is a separate right side for the same linear map.
	std::optional<bool> eliminate(std::vector<Row>& a, size_t n) const {
		const auto m = a.size();
		size_t h = 0;
		for (; h < std::min(n, m); ++h) {
			if (std::chrono::steady_clock::now() >= deadline) return std::nullopt;
			size_t row = h, col = h;
			int v = width;
			for (size_t i = h; i < m && v; ++i)
				for (size_t j = h; j < n && v; ++j) {
					int y = val(a[i][j]);
					if (y < v) {
						v = y;
						row = i;
						col = j;
					}
				}
			if (v == width) break;
			std::swap(a[h], a[row]);
			if (col != h)
				for (auto& r : a) std::swap(r[h], r[col]);
			for (size_t j = n; j < a[h].size(); ++j)
				if (val(a[h][j]) < v) return false;
			// Invert only the odd part. Newton's iteration doubles the number
			// of valid inverse bits. Once the pivot column is cleared, every
			// solution of the tail extends through the pivot row, since the
			// other coefficients AND its constant are multiples of 2^v.
			U inv = inverse_odd(a[h][h] >> v, width - v);
			for (size_t i = h + 1; i < m; ++i)
				if (a[i][h]) {
					U f = ((a[i][h] >> v) * inv) & mask;
					for (size_t j = h; j < a[i].size(); ++j)
						a[i][j] = (a[i][j] - f * a[h][j]) & mask;
					if (a[i][h] != 0) return std::nullopt;
				}
		}
		for (; h < m; ++h)
			for (size_t j = n; j < a[h].size(); ++j)
				if (a[h][j]) return false;
		return true;
	}
	// d[j] = Delta^j P(0). Newton interpolation expresses P(x) as
	// sum_j d[j] binom(x,j) with integer binomial coefficients. If
	// d[0] lacks a common factor of all d[j>0], no root is possible.
	Diff differences(const Poly& p) {
		Diff values{}, coeff{};
		for (auto& [k, x] : p) coeff[k.size()] = x;
		for (int i = 0; i <= degree; ++i)
			for (int j = degree; j >= 0; --j) values[i] = (values[i] * i + coeff[j]) & mask;
		return forward(values);
	}
	Diff forward(Diff values) const {
		Diff d{};
		for (int j = 0; j <= degree; ++j) {
			d[j] = values[0];
			for (int i = 0; i < degree - j; ++i) values[i] = (values[i + 1] - values[i]) & mask;
		}
		return d;
	}
	// If E is the unit shift and D=E-I, the stride-two difference is
	// E^2-I = 2D+D^2. Apply it once per output degree after selecting parity.
	Diff child(Diff a, bool odd) {
		Diff z{};
		if (odd)
			for (int i = 0; i < degree; ++i) a[i] = (a[i] + a[i + 1]) & mask;
		for (int j = 0; j <= degree; ++j) {
			z[j] = a[j];
			for (int i = j + 1; i <= degree; ++i) a[i] = (a[i] + a[i] + (i < degree ? a[i + 1] : U(0))) & mask;
		}
		return z;
	}
	std::optional<bool> roots(const std::vector<Diff>& ds, int left) {
		if ((transforms += int(ds.size())) > max_transforms || std::chrono::steady_clock::now() >= deadline) return std::nullopt;
		bool zero = true;
		for (auto& d : ds)
			if (d[0]) {
				zero = false;
				int k = width;
				for (int j = 1; j <= degree; ++j) k = std::min(k, val(d[j]));
				if (val(d[0]) < k) return false;
			}
		if (zero || left == 0) return zero;
		// All equations must hold at the same point. Keep each parity branch
		// joint, even when its individual equations have different easy roots.
		std::vector<Diff> next(ds.size());
		for (int bit : {0, 1}) {
			for (size_t i = 0; i < ds.size(); ++i) next[i] = child(ds[i], bit != 0);
			auto answer = roots(next, left - 1);
			if (!answer || *answer) return answer;
		}
		return false;
	}
	// Each variable is a*root+b, with one free word per component.
	// Flatten the labels eagerly. At most max_vars-1 links can succeed.
	struct Label {
		size_t root;
		U a = 1, b = 0;
	};
	// For an affine edge, solve for a root only when its coefficient
	// is a unit. Keep the original row for checking, including cycles.
	void link(const Poly& p, std::vector<Label>& labels) {
		auto it = p.begin();
		if (it == p.end()) return;
		U c = 0;
		if (it->first.empty()) c = (it++)->second;
		if (it == p.end() || it->first.size() != 1) return;
		auto x = it++;
		if (it == p.end() || it->first.size() != 1) return;
		auto y = it++;
		if (it != p.end()) return;
		auto left = labels[x->first[0]], right = labels[y->first[0]];
		if (left.root == right.root) return;
		U a = (x->second * left.a) & mask;
		U b = (y->second * right.a) & mask;
		c = (c + x->second * left.b + y->second * right.b) & mask;
		if (val(a) != 0) {
			if (val(b) != 0) return;
			std::swap(a, b);
			std::swap(left, right);
		}
		// a*L + b*R + c = 0  iff  L = (-b/a)*R + (-c/a).
		const U neg_inv = (0 - inverse_odd(a, width)) & mask;
		const U scale = (b * neg_inv) & mask, shift = (c * neg_inv) & mask;
		for (auto& v : labels) if (v.root == left.root) {
			v.root = right.root;
			v.b = (v.b + v.a * shift) & mask;
			v.a = (v.a * scale) & mask;
		}
	}

	// In the cell x = r + 2^k t, the nonlinear Taylor remainder has
	// valuation >= 2k + the least valuation of a nonlinear coefficient.
	// After row-wise scaling, a full-rank linear part lifts one bit at
	// a time. A singular cell may still contain a solution.
	std::optional<bool> cell(const Row& r, int k, int inputs) const {
		std::array<uint64_t, max_vars> basis{};
		Row gradient(r.size());
		bool exact = true, regular = true;
		for (const auto& p : eq) {
			std::fill(gradient.begin(), gradient.end(), U(0));
			U value = 0;
			int bound = width;
			for (const auto& [key, c] : p) {
				U term = c;
				for (auto i : key) term = term * r[i];
				value = value + term;
				if (key.size() >= 2) bound = std::min(bound, 2*k + val(c));
				// Each occurrence contributes to the formal derivative.
				for (size_t i = 0; i < key.size(); ++i) {
					term = c;
					for (size_t j = 0; j < key.size(); ++j)
						if (j != i) term = term * r[key[j]];
					auto& d = gradient[key[i]];
					d = d + term;
				}
			}
			int q = bound;
			for (const auto& d : gradient) q = std::min(q, k + val(d & mask));
			value = value & mask;
			if (val(value) < q) return false;
			if (q == width) continue;
			if (value) exact = false;
			// Equality at the bound may leave a nonlinear term modulo 2.
			if (q == bound) { regular = false; continue; }
			uint64_t row = 0;
			// Only output bits are available for corrections.
			for (size_t i = inputs; i < r.size(); ++i)
				if (k + val(gradient[i] & mask) == q) row |= uint64_t(1) << i;
			while (row) {
				auto& pivot = basis[std::countr_zero(row)];
				if (!pivot) { pivot = row; break; }
				row ^= pivot;
			}
			if (!row) regular = false;
		}
		// An exact centre covers only one assignment of the input bits.
		if (regular || (!inputs && exact)) return true;
		return std::nullopt;
	}

	std::optional<bool> lift(int inputs = 0) {
		// Reserve the entire cover before visiting the first cell. A
		// degree-d term and all its partials cost d^2 word products.
		int cost = 0;
		for (const auto& p : eq) {
			++cost;
			for (const auto& [key, c] : p) cost += int(key.size() * key.size());
		}
		const auto n = int(symbols.size());
		const auto capacity = unsigned((max_products - products) / cost);
		if (!capacity) return std::nullopt;
		int k = std::min({width, 3, (int(std::bit_width(capacity)) - 1) / n});
		if (!k) return std::nullopt;
		const unsigned count = 1u << (n * k);
		products += int(count) * cost;
		Row r(n);
		bool unknown = false;
		// The low positions of index encode the universal inputs.
		// Every input cell needs at least one valid output cell.
		const unsigned groups = 1u << (inputs * k);
		for (unsigned input = 0; input < groups; ++input) {
			bool found = false, maybe = false;
			for (unsigned index = input; index < count; index += groups) {
				if (std::chrono::steady_clock::now() >= deadline) return std::nullopt;
				for (int i = 0; i < n; ++i)
					r[i] = (index >> (i * k)) & ((1u << k) - 1);
				auto result = cell(r, k, inputs);
				if (!result) maybe = true;
				else if (*result) { found = true; break; }
			}
			if (!found && !maybe) return false;
			if (!found) unknown = true;
		}
		if (unknown) return std::nullopt;
		return true;
	}

	// Multiply B_alpha = product_i binom(x_i,alpha_i) by the first count
	// input factors of key. In one coordinate, x B_k = k B_k + (k+1) B_{k+1}.
	// No factorial is inverted. At most four steps, each factor at most seven.
	template<class Emit>
	bool newton_product(const Monomial& key, size_t count, Monomial alpha,
			const U& c, const Emit& emit, uint32_t scale = 1) {
		if (!count) {
			if (transforms >= max_transforms) return false;
			++transforms;
			return emit(alpha, scale == 1 ? c : (U(scale) * c) & mask);
		}
		const auto x = key[--count];
		auto [first, last] = std::equal_range(alpha.begin(), alpha.end(), x);
		const auto k = uint32_t(last - first);
		if (k && !newton_product(key, count, alpha, c, emit, scale * k)) return false;
		// Indices beyond the largest unsigned input vanish on the whole box.
		if (int(std::bit_width(k + 1)) > width) return true;
		alpha.insert(last, x);
		return newton_product(key, count, std::move(alpha), c, emit, scale * (k + 1));
	}

	// Test a family of right sides against one matrix. Keep the output
	// id in each variation key so distinct columns cannot cancel.
	enum class Image { variation, values };
	std::optional<bool> in_image(unsigned inputs, Image test) {
		const auto outputs = symbols.size() - inputs;
		std::map<Monomial, size_t> columns;
		std::vector<Row> a(eq.size(), Row(outputs));
		for (size_t i = 0; i < eq.size(); ++i) {
			auto emit = [&](const Monomial& key, const U& c) {
				auto [it, fresh] = columns.emplace(key, outputs + columns.size());
				if (fresh) {
					if (columns.size() > max_rows) return false;
					for (auto& row : a) row.emplace_back();
				}
				auto& v = a[i][it->second];
				v = (v + c) & mask;
				return true;
			};
			for (const auto& [key,c] : eq[i]) {
				if (std::chrono::steady_clock::now() >= deadline) return std::nullopt;
				if (key.empty() || key.back() < inputs) {
					if (test == Image::values && !newton_product(key, key.size(), {}, c, emit))
						return std::nullopt;
				} else if (key.size() == 1) {
					a[i][key[0] - inputs] = test == Image::values ? c : (c + c) & mask;
				} else if (test == Image::variation) {
					if (key[key.size()-2] >= inputs || transforms >= max_transforms)
						return std::nullopt;
					++transforms;
					if (!emit(key, c)) return std::nullopt;
				}
			}
		}
		return columns.empty() ? true : eliminate(a, outputs);
	}

	std::optional<bool> fixed_image_response(unsigned inputs) {
		// E = A(X) - A(0) in im(2 A(0)) gives A(X) = A(0)(I + 2 D(X)).
		// The last factor is invertible since (2 D)^width vanishes.
		if (in_image(inputs, Image::variation) != true) return std::nullopt;
		// Every value lies in im(A(0)) iff every mixed difference does.
		// Differences combine values and Newton interpolation reverses it.
		return in_image(inputs, Image::values);
	}

	enum class Basis { powers, binomial };
	template<class Emit>
	bool response_product(Basis basis, const Monomial& key, size_t count,
			const Monomial& term, const U& c, const Emit& emit) {
		if (basis == Basis::binomial) return newton_product(key, count, term, c, emit);
		if (products >= max_products) return false;
		++products;
		auto mon = key;
		mon.resize(count);
		mon.insert(mon.end(), term.begin(), term.end());
		std::sort(mon.begin(), mon.end());
		return emit(mon, c);
	}

	// A sufficient totality certificate when the outputs occur linearly.
	// Substitute one unknown polynomial per output, shared across all
	// equations. Each input monomial then gives a linear constraint on
	// their coefficients. Failure here never refutes totality.
	bool polynomial_response(unsigned inputs, Basis kind = Basis::powers) {
		const auto outputs = symbols.size() - inputs;
		// Enumerate sorted input monomials through degree three. Stop
		// before the coefficient matrix would exceed the column cap.
		std::vector<Monomial> basis(1);
		for (size_t i = 0; i < basis.size() && basis[i].size() < 3; ++i) {
			for (unsigned j = basis[i].empty() ? 0 : basis[i].back(); j < inputs; ++j) {
				if ((basis.size() + 1) * outputs > max_vars) return false;
				auto key = basis[i];
				key.push_back(uint8_t(j));
				basis.push_back(std::move(key));
			}
		}
		const auto columns = basis.size() * outputs;
		std::vector<Row> a;
		for (const auto& p : eq) {
			std::map<Monomial, size_t> rows;
			for (const auto& [key,c] : p) {
				if (std::chrono::steady_clock::now() >= deadline) return false;
				const bool output = !key.empty() && key.back() >= inputs;
				if (key.size() > 1 && key[key.size()-2] >= inputs) return false;
				for (size_t j = 0; j < (output ? basis.size() : 1); ++j) {
					const auto col = output ? (key.back() - inputs) * basis.size() + j : columns;
					auto emit = [&](const Monomial& mon, const U& value) {
						auto [it, fresh] = rows.emplace(mon, a.size());
						if (fresh) {
							if (a.size() >= max_rows) return false;
							a.emplace_back(columns + 1);
						}
						auto& v = a[it->second][col];
						v = (v + value) & mask;
						return true;
					};
					if (!response_product(kind, key, key.size() - output,
							basis[j], c, emit)) return false;
				}
			}
		}
		return eliminate(a, columns).value_or(false);
	}

	std::optional<bool> components() {
		const auto n = symbols.size();
		std::vector<Label> labels;
		for (size_t i = 0; i < n; ++i) labels.push_back({i});
		for (const auto& p : eq) {
			if (std::chrono::steady_clock::now() >= deadline) return std::nullopt;
			link(p, labels);
		}
		// Affine substitution cannot raise the degree. Evaluate at
		// 0..degree to recover the difference table without expansion.
		std::vector<std::vector<Diff>> groups(n);
		for (const auto& p : eq) {
			if (std::chrono::steady_clock::now() >= deadline) return std::nullopt;
			size_t root = n;
			Diff values{};
			for (const auto& [key, coeff] : p) {
				for (auto i : key) if (labels[i].a) {
					if (root != n && root != labels[i].root) return lift();
					root = labels[i].root;
				}
				products += int(key.size()) * (degree + 1);
				if (products > max_products) return std::nullopt;
				Diff term;
				term.fill(coeff);
				for (auto i : key) {
					const auto& v = labels[i];
					U x = v.b;
					for (auto& t : term) {
						t = (t * x) & mask;
						x = (x + v.a) & mask;
					}
				}
				for (int j = 0; j <= degree; ++j)
					values[j] = (values[j] + term[j]) & mask;
			}
			// A constant constraint may be checked in any group.
			groups[root == n ? 0 : root].push_back(forward(values));
		}
		// Check admission of every row before returning any verdict.
		for (const auto& g : groups) if (!g.empty()) {
			auto answer = roots(g, width);
			if (!answer || !*answer) return answer;
		}
		return true;
	}
	std::optional<bool> sat() {
		if (!width || eq.empty()) return std::nullopt;
		bool nonlinear = false;
		for (const auto& p : eq)
			for (const auto& term : p)
				if (term.first.size() > 1) nonlinear = true;
		if (!nonlinear) return linear();
		if (symbols.size() > 1) return components();
		std::vector<Diff> rows;
		for (auto& p : eq) rows.push_back(differences(p));
		return roots(rows, width);
	}
};
inline std::optional<bool> decide(const T& q, Time deadline) {
	Trial trial(deadline);
	if (!trial.read(q)) return std::nullopt;
	auto answer = trial.sat();
	if (std::chrono::steady_clock::now() >= deadline) return std::nullopt;
	return answer;
}
// A closed universal block followed by a single existential block.
// Each output may depend on all the inputs, but never the reverse.
inline std::optional<bool> total(const T& q, Time deadline) {
	Trial trial(deadline);
	auto body = q;
	int inputs = 0;
	for (K kind : {K::FORALL, K::EXISTS}) {
		if (body.getKind() != kind) return std::nullopt;
		while (body.getKind() == kind) {
			if (body.getNumChildren() != 2 || body[0].getKind() != K::VARIABLE_LIST
				|| !body[0].getNumChildren()) return std::nullopt;
			for (const auto& var : body[0]) {
				if (trial.symbols.size() >= Trial::max_vars || var.getKind() != K::VARIABLE
					|| !trial.accept_width(var) || !trial.visit(0)) return std::nullopt;
				auto id = uint8_t(trial.symbols.size());
				if (!trial.symbols.emplace(var, id).second) return std::nullopt;
			}
			body = body[1];
		}
		if (kind == K::FORALL) inputs = int(trial.symbols.size());
	}
	const auto bound = trial.symbols.size();
	if (!trial.read(body) || trial.symbols.size() != bound) return std::nullopt;
	auto answer = trial.fixed_image_response(unsigned(inputs));
	if (!answer) answer = trial.lift(inputs);
	if (!answer && (trial.polynomial_response(unsigned(inputs))
		|| trial.polynomial_response(unsigned(inputs), Trial::Basis::binomial))) answer = true;
	if (std::chrono::steady_clock::now() >= deadline) return std::nullopt;
	return answer;
}
} // namespace idni::tau_lang::bv_residue
