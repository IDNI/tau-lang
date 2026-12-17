// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#pragma once

#include <cvc5/cvc5.h>
#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <vector>

namespace idni::tau_lang::bv_identity {
using Clock = std::chrono::steady_clock;
using T = cvc5::Term;
using K = cvc5::Kind;

// Is P != Q satisfiable? Test the polynomial functions in the word ring.
// A point indexes a mixed forward difference at zero. The indices are
// downward closed, so evaluations on this same set suffice.
struct Trial {
	static constexpr unsigned variables = 8, slots = 256, points = 256;
	static constexpr unsigned max_depth = 64;
	static constexpr unsigned budget = 16384;
	using Point = std::array<uint8_t, variables>;
	using Grid = std::set<Point>;
	struct Op {
		K kind;
		unsigned twos;
		size_t a = 0, b = 0;
		uint64_t value = 0;
		size_t shared = slots;
	};
	Clock::time_point deadline;
	std::map<T, size_t> ids;
	std::vector<Op> program;
	unsigned width = 0, work = 0, visits = 0;

	static unsigned factorial_twos(unsigned n) { return n - unsigned(std::popcount(n)); }

	// A difference at alpha is divisible by the product of alpha_i!.
	// Its valuation bound is monotone, so discarded indices can never
	// contribute to a retained sum. For width <= 64 each index is <= 65.
	bool multiply(Grid& a, const Grid& b, unsigned bits) {
		Grid result;
		for (const auto& x : a) {
			if (Clock::now() >= deadline) return false;
			for (const auto& y : b) {
				if (++work > budget) return false;
				Point z{};
				unsigned v = 0;
				for (size_t i = 0; i < ids.size(); ++i) {
					unsigned n = x[i] + y[i];
					v += factorial_twos(n);
					z[i] = uint8_t(n);
				}
				if (v < bits) result.insert(z);
				if (result.size() > points) return false;
			}
		}
		a.swap(result);
		return true;
	}

	static bool supported_arity(K kind, size_t n) {
		return n >= 2 && (kind == K::BITVECTOR_ADD || kind == K::BITVECTOR_MULT
			|| (kind == K::BITVECTOR_SUB && n == 2));
	}

	struct Multiple {
		T base;
		size_t index;
		uint64_t factor;
	};

	Multiple multiple(const T& t, size_t i) const {
		const auto& op = program[i];
		if (op.kind == K::BITVECTOR_MULT && t.getNumChildren() == 2) {
			if (program[op.a].kind == K::CONST_BITVECTOR)
				return {t[1], op.b, program[op.a].value};
			if (program[op.b].kind == K::CONST_BITVECTOR)
				return {t[0], op.a, program[op.b].value};
		}
		return {t, i, 1};
	}

	// A scaled copy of the same term can supply a stronger bound
	// than the minimum. The program still evaluates both operands.
	void combine(const T& t, Op& op) const {
		auto x = multiple(t[0], op.a), y = multiple(t[1], op.b);
		if (x.base != y.base) return;
		auto c = op.kind == K::BITVECTOR_ADD
			? x.factor + y.factor : x.factor - y.factor;
		op.twos = std::min(width, program[x.index].twos + unsigned(std::countr_zero(c)));
		op.shared = x.index;
	}

	// Each slot records a lower bound on the common power of two in
	// its coefficients. Validate every occurrence, even under a zero.
	bool emit(const T& t, unsigned depth = 0) {
		if (depth > max_depth || ++visits > slots || program.size() >= slots
			|| Clock::now() >= deadline) return false;
		auto s = t.getSort();
		if (!s.isBitVector() || s.getBitVectorSize() != width) return false;
		auto k = t.getKind();
		if (k == K::CONST_BITVECTOR) {
			uint64_t value = 0;
			for (char c : t.getBitVectorValue(2))
				value = value * 2 + uint64_t(c - '0');
			auto twos = std::min(width, unsigned(std::countr_zero(value)));
			program.push_back({k, twos, 0, 0, value});
			return true;
		}
		if (k == K::CONSTANT) {
			auto id = ids.emplace(t, ids.size()).first->second;
			if (id >= variables) return false;
			program.push_back({k, 0, id});
			return true;
		}
		auto n = t.getNumChildren();
		if (k == K::BITVECTOR_NEG && n == 1) {
			if (!emit(t[0], depth + 1) || program.size() >= slots) return false;
			program.push_back({k, program.back().twos, program.size() - 1});
			return true;
		}
		if (!supported_arity(k, n)) return false;
		if (!emit(t[0], depth + 1)) return false;
		for (size_t i = 1; i < n; ++i) {
			auto a = program.size() - 1;
			if (!emit(t[i], depth + 1) || program.size() >= slots) return false;
			auto u = program[a].twos, v = program.back().twos;
			unsigned twos = k == K::BITVECTOR_MULT
				? std::min(width, u + v) : std::min(u, v);
			Op op{k, twos, a, program.size() - 1};
			if (n == 2 && k != K::BITVECTOR_MULT) combine(t, op);
			program.push_back(op);
		}
		return true;
	}

	// A monomial below this slot already has width - bits factors of
	// two from enclosing products. Send each operand its sibling's
	// guaranteed factors before constructing either grid.
	bool support(size_t i, unsigned bits, Grid& grid) {
		if (Clock::now() >= deadline) return false;
		const auto& op = program[i];
		if (op.twos >= bits) return true;
		if (op.shared != slots) {
			auto shift = op.twos - program[op.shared].twos;
			return support(op.shared, bits - shift, grid);
		}
		if (op.kind == K::CONST_BITVECTOR || op.kind == K::CONSTANT) {
			grid.insert(Point{});
			if (op.kind == K::CONSTANT) {
				Point unit{};
				unit[op.a] = 1;
				grid.insert(unit);
			}
			return true;
		}
		if (op.kind == K::BITVECTOR_NEG) return support(op.a, bits, grid);
		Grid right;
		if (op.kind == K::BITVECTOR_MULT) {
			// op.twos < bits implies both subtractions are safe.
			return support(op.a, bits - program[op.b].twos, grid)
				&& support(op.b, bits - program[op.a].twos, right)
				&& multiply(grid, right, bits - op.twos);
		}
		if (!support(op.a, bits, grid) || !support(op.b, bits, right)) return false;
		grid.merge(right);
		return grid.size() <= points;
	}

	using Word = uint64_t;
	using Row = std::array<Word, variables>;

	// constant + linear.x + a polynomial in previously recorded rows.
	// Every coefficient of that remainder has at least 'twos' factors of two.
	struct Form {
		Row linear{};
		Word constant = 0;
		unsigned degree = 0, twos = 0;

		void add(const Form& b, bool subtract) {
			const Word sign = subtract ? Word(0) - 1 : 1;
			for (size_t i = 0; i < variables; ++i)
				linear[i] += sign * b.linear[i];
			constant += sign * b.constant;
			degree = std::max(degree, b.degree);
			twos = std::min(twos, b.twos);
		}

		void scale(Word factor, unsigned width) {
			for (auto& c : linear) c *= factor;
			constant *= factor;
			twos = std::min(width, twos + unsigned(std::countr_zero(factor)));
		}
	};

	// Record the primitive row once and count its scalar only in the bound.
	unsigned close(Form& f, std::vector<Row>& rows) const {
		unsigned shift = width;
		for (Word c : f.linear)
			shift = std::min(shift, unsigned(std::countr_zero(c)));
		if (shift < width) {
			// Even unmasked, (c >> shift) << shift restores c since only zero bits are lost.
			for (auto& c : f.linear) c >>= shift;
			if (rows.empty() || rows.back() != f.linear) rows.push_back(f.linear);
		}
		return std::min({shift, f.twos, unsigned(std::countr_zero(f.constant))});
	}

	void product(Form& a, Form& b, std::vector<Row>& rows) const {
		if (!b.degree) a.scale(b.constant, width);
		else if (!a.degree) {
			b.scale(a.constant, width);
			a = b;
		} else {
			auto factors = close(a, rows);
			factors += close(b, rows);
			a = Form{{}, 0, a.degree + b.degree, std::min(width, factors)};
		}
	}

	// The two postorder programs leave their results next to each other.
	bool collect(std::vector<Row>& rows, unsigned& degree, unsigned& bits) const {
		std::vector<Form> stack;
		for (const auto& op : program) {
			if (Clock::now() >= deadline) return false;
			if (op.kind == K::CONSTANT || op.kind == K::CONST_BITVECTOR) {
				auto& f = stack.emplace_back();
				f.twos = width;
				if (op.kind == K::CONSTANT) {
					f.linear[op.a] = 1;
					f.degree = 1;
				} else f.constant = op.value;
			} else if (op.kind == K::BITVECTOR_NEG) {
				stack.back().scale(Word(0) - 1, width);
			} else {
				auto& a = stack[stack.size() - 2];
				auto& b = stack.back();
				if (op.kind == K::BITVECTOR_MULT) product(a, b, rows);
				else a.add(b, op.kind == K::BITVECTOR_SUB);
				stack.pop_back();
			}
		}
		stack.front().add(stack.back(), true);
		degree = stack.front().degree;
		bits = width - close(stack.front(), rows);
		return true;
	}

	struct Axis { size_t variable; unsigned shift; };
	using Axes = std::vector<Axis>;

	// Each iteration squares the error 1 - odd * x.
	static Word inverse(Word odd, unsigned bits) {
		Word x = 1;
		for (unsigned correct = 1; correct < bits; correct *= 2)
			x *= 2 - odd * x;
		return x;
	}

	// Clear a pivot row using only column operations. In the original
	// coordinates each resulting axis is translated by later axes, which
	// preserves the consecutive differences on each fibre of the grid.
	bool reduce(std::vector<Row>& rows, unsigned bits, Axes& axes) const {
		std::array<bool, variables> used{};
		while (axes.size() < ids.size()) {
			if (Clock::now() >= deadline) return false;
			Axis pivot{0, bits};
			const Row* source = nullptr;
			for (const auto& row : rows) {
				for (size_t j = 0; j < ids.size(); ++j) {
					if (used[j]) continue;
					auto shift = unsigned(std::countr_zero(row[j]));
					if (shift < pivot.shift) {
						pivot = {j, shift};
						source = &row;
					}
				}
				if (!pivot.shift) break;
			}
			if (!source) break;
			axes.push_back(pivot);
			auto i = pivot.variable;
			used[i] = true;
			// source is in rows. Column i stays fixed and we read (*source)[j] before updating it.
			auto inv = inverse((*source)[i] >> pivot.shift, bits - pivot.shift);
			for (size_t j = 0; j < ids.size(); ++j) {
				if (used[j] || !(*source)[j]) continue;
				Word q = ((*source)[j] >> pivot.shift) * inv;
				for (auto& row : rows) row[j] -= q * row[i];
			}
		}
		return true;
	}

	template<class Visit>
	static bool walk(const Axes& axes, size_t j, unsigned degree, unsigned bits,
		Point& x, Visit& visit) {
		if (j == axes.size()) return visit(x);
		const auto [i, shift] = axes[j];
		for (unsigned a = 0; a <= degree; ++a) {
			unsigned cost = a * shift + factorial_twos(a);
			if (cost >= bits) break;
			x[i] = uint8_t(a);
			if (!walk(axes, j + 1, degree - a, bits - cost, x, visit)) return false;
		}
		return true;
	}

	using Polynomial = std::vector<Word>;

	Word word_mask() const { return ~Word(0) >> (64 - width); }

	// In the binomial basis, multiplying by t sends b[j] to
	// j * (b[j] + b[j-1]). Horner steps consume the monomials in place.
	std::optional<bool> newton(Polynomial& p, size_t remaining) const {
		const auto n = p.size();
		for (size_t first = n - 1; first > 0; --first) {
			if (n - first > remaining || Clock::now() >= deadline) return std::nullopt;
			remaining -= n - first;
			for (size_t j = first; j < n; ++j)
				p[j] = (j - first + 1) * (p[j] + (j + 1 < n ? p[j + 1] : 0));
		}
		const Word mask = word_mask();
		return std::any_of(p.begin(), p.end(), [mask](Word c) { return (c & mask) != 0; });
	}

	static void add_coefficients(Polynomial& a, const Polynomial& b, bool subtract) {
		const Word sign = subtract ? Word(0) - 1 : 1;
		if (a.size() < b.size()) a.resize(b.size());
		for (size_t i = 0; i < b.size(); ++i) a[i] += sign * b[i];
	}

	static bool convolve(Polynomial& a, const Polynomial& b, size_t& remaining) {
		auto pairs = a.size() * b.size();
		if (pairs > remaining) return false;
		remaining -= pairs;
		Polynomial product(a.size() + b.size() - 1);
		for (size_t i = 0; i < a.size(); ++i)
			for (size_t j = 0; j < b.size(); ++j)
				product[i + j] += a[i] * b[j];
		a.swap(product);
		return true;
	}

	std::optional<bool> univariate(size_t variable) const {
		std::vector<Polynomial> stack;
		// Charge coefficient pairs and Newton entries separately from grid work.
		size_t remaining = budget;
		for (const auto& op : program) {
			if (Clock::now() >= deadline) return std::nullopt;
			if (op.kind == K::CONSTANT) {
				stack.push_back(op.a == variable ? Polynomial{0, 1} : Polynomial{0});
				continue;
			}
			if (op.kind == K::CONST_BITVECTOR) {
				stack.push_back({op.value});
				continue;
			}
			if (op.kind == K::BITVECTOR_NEG) {
				for (auto& c : stack.back()) c = 0 - c;
				continue;
			}
			auto& a = stack[stack.size() - 2];
			auto& b = stack.back();
			if (op.kind == K::BITVECTOR_MULT) {
				if (!convolve(a, b, remaining)) return std::nullopt;
			} else add_coefficients(a, b, op.kind == K::BITVECTOR_SUB);
			stack.pop_back();
		}
		add_coefficients(stack.front(), stack.back(), true);
		return newton(stack.front(), remaining);
	}

	std::optional<bool> project(size_t left) const {
		std::vector<Row> rows;
		unsigned degree, bits;
		if (!collect(rows, degree, bits)) return std::nullopt;
		if (!bits) return false;
		Axes axes;
		if (!reduce(rows, bits, axes)) return std::nullopt;
		const auto cap = std::min(size_t(points), size_t(budget) / program.size());
		Point x{};
		// Size the grid before spending any of the evaluation budget.
		size_t count = 0;
		auto admit = [&](const Point&) {
			return ++count <= cap && Clock::now() < deadline;
		};
		if (!walk(axes, 0, degree, bits, x, admit)) {
			// With one pivot every observable value is attained on this axis.
			if (axes.size() == 1) return univariate(axes.front().variable);
			return std::nullopt;
		}
		std::optional<bool> answer = false;
		auto evaluate = [&](const Point& p) {
			if (Clock::now() >= deadline) answer = std::nullopt;
			else answer = differs_at(p, left);
			return answer == false;
		};
		walk(axes, 0, degree, bits, x, evaluate);
		return answer;
	}

	std::optional<bool> different(const T& a, const T& b) {
		if (!a.getSort().isBitVector()) return std::nullopt;
		width = a.getSort().getBitVectorSize();
		if (!width || width > 64) return std::nullopt;
		if (!emit(a)) return std::nullopt;
		const auto left = program.size() - 1;
		if (!emit(b)) return std::nullopt;
		if (auto r = project(left)) return r;
		Grid grid, right;
		if (!support(left, width, grid)
			|| !support(program.size() - 1, width, right)) return std::nullopt;
		grid.merge(right);
		if (grid.size() > points || grid.size() * program.size() > budget) return std::nullopt;
		return differs_on_grid(grid, left);
	}

	std::optional<bool> differs_at(const Point& x, size_t left) const {
		// Reducing modulo 2^64 and then taking the low w bits is exact.
		const uint64_t mask = word_mask();
		std::array<uint64_t, slots> values{};
		size_t i = 0;
		for (const auto& op : program) {
			uint64_t v;
			switch (op.kind) {
			case K::CONSTANT: v = x[op.a]; break;
			case K::CONST_BITVECTOR: v = op.value; break;
			case K::BITVECTOR_NEG: v = 0 - values[op.a]; break;
			case K::BITVECTOR_ADD: v = values[op.a] + values[op.b]; break;
			case K::BITVECTOR_SUB: v = values[op.a] - values[op.b]; break;
			case K::BITVECTOR_MULT: v = values[op.a] * values[op.b]; break;
			default: return std::nullopt;
			}
			values[i++] = v;
		}
		return ((values[left] ^ values[i-1]) & mask) != 0;
	}

	std::optional<bool> differs_on_grid(const Grid& grid, size_t left) const {
		for (const auto& x : grid) {
			if (Clock::now() >= deadline) return std::nullopt;
			if (auto d = differs_at(x, left); d != false) return d;
		}
		return false;
	}
};

inline std::optional<bool> decide(const T& q, Clock::time_point deadline) {
	auto t = q;
	if (q.getKind() == K::NOT && q.getNumChildren() == 1 && q[0].getKind() == K::EQUAL)
		t = q[0];
	else if (q.getKind() != K::DISTINCT) return std::nullopt;
	if (t.getNumChildren() != 2) return std::nullopt;
	Trial trial{};
	trial.deadline = deadline;
	auto result = trial.different(t[0], t[1]);
	if (Clock::now() >= deadline) return std::nullopt;
	return result;
}
} // namespace idni::tau_lang::bv_identity
