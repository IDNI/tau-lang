// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// cvc5_bitblast.h - Deciding a narrow bit-vector formula on a BDD of its bits

#ifndef __IDNI__TAU__BACKENDS__CVC5_BITBLAST_H__
#define __IDNI__TAU__BACKENDS__CVC5_BITBLAST_H__

#include <cvc5/cvc5.h>
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "backends/bdds/data_bdd.h"
#include "utility/hashing.h"

namespace idni::tau_lang {

/// Widest product of two values, neither constant nor the same, that
/// cvc5_bitblast_sat takes by default.
inline constexpr size_t cvc5_bitblast_product_width = 10;

/// The number of a term in a word_terms.
enum class word_term : uint64_t {};
/// Its place in a table with an entry for each term.
constexpr size_t place_of(word_term t) { return static_cast<size_t>(t); }

/// The terms of one question, for its bits: the operators and constants have the
/// names of cvc5, and no solver holds them. Equal terms are one term, so a square
/// shows as a factor met twice and a shared part gets one circuit. cvc5_terms has
/// the same names over the terms of cvc5, so that one reading writes either.
struct word_terms {
	using term = word_term;
	using Kind = cvc5::Kind;

	word_terms() = default;
	word_terms(const word_terms&) = delete;
	word_terms& operator=(const word_terms&) = delete;

	/// Where a reading writes its terms; a scoped_value sets it.
	static inline thread_local word_terms* written = nullptr;
	static word_terms& current() { return *written; }

	size_t size() const { return all.size(); }
	Kind kind(term t) const { return at(t).kind; }
	/// The bits of a word; 0 for a truth value.
	size_t width(term t) const { return at(t).width; }
	size_t count(term t) const { return at(t).operands; }
	term operand(term t, size_t i) const { return term{ data[at(t).first + i] }; }
	/// Bit @p i of a constant, the lowest first.
	bool bit(term t, size_t i) const {
		return data[at(t).first + i / 64] >> (i % 64) & 1; }
	/// The lowest bit that an extract takes.
	size_t low(term t) const { return data[at(t).first + 1]; }
	/// The binary digits of a constant, the highest first.
	std::string digits(term t) const {
		std::string s(width(t), '0');
		for (size_t i = 0; i < s.size(); ++i)
			if (bit(t, i)) s[s.size() - 1 - i] = '1';
		return s;
	}

	/// A new variable: Kind::CONSTANT is free, Kind::VARIABLE is for a binder.
	term open(Kind k, size_t width, const auto& /* name */) {
		data.push_back(all.size());
		return made(k, width, 0, data.size() - 1);
	}
	term truth(bool b) {
		data.push_back(b);
		return made(Kind::CONST_BOOLEAN, 0, 0, data.size() - 1);
	}
	term number(size_t width, uint64_t k) {
		assert(width >= 64 || k >> width == 0);
		return constant(width, [&](uint64_t* limbs) { *limbs = k; });
	}
	/// 2^i, or 0 when that does not fit.
	term power(size_t width, size_t i) {
		return constant(width, [&](uint64_t* limbs) {
			if (i < width) limbs[i / 64] = uint64_t{ 1 } << (i % 64); });
	}
	/// The constant of the binary digits @p digits, the highest first.
	term value(size_t width, std::string_view digits) {
		assert(digits.size() <= width);
		return constant(width, [&](uint64_t* limbs) {
			for (size_t i = 0; i < digits.size(); ++i)
				if (digits[digits.size() - 1 - i] == '1')
					limbs[i / 64] |= uint64_t{ 1 } << (i % 64);
		});
	}
	// most significant digit first
	term value(const cvc5::Term& v) {
		return value(v.getSort().getBitVectorSize(), v.getBitVectorValue(2)); }
	term make(Kind k, std::span<const term> x) {
		const size_t w = width_of(k, x), first = data.size();
		for (term t : x) data.push_back(static_cast<uint64_t>(t));
		return made(k, w, x.size(), first);
	}
	term make(Kind k, std::initializer_list<term> x) {
		return make(k, std::span<const term>(x.begin(), x.size())); }
	term extend(term t, size_t bits) {
		data.push_back(static_cast<uint64_t>(t));
		return made(Kind::BITVECTOR_ZERO_EXTEND, width(t) + bits, 1,
			data.size() - 1);
	}
	/// The bits @p high to @p low.
	term extract(term t, size_t high, size_t low) {
		assert(low <= high && high < width(t));
		data.push_back(static_cast<uint64_t>(t));
		data.push_back(low);
		return made(Kind::BITVECTOR_EXTRACT, high - low + 1, 1, data.size() - 2);
	}

private:
	struct entry { Kind kind; size_t width, operands, first; };
	struct by_content {
		const word_terms* in;
		size_t operator()(term t) const {
			uint64_t seed = 0;
			idni::hash_combine(seed, in->kind(t), in->width(t));
			for (uint64_t d : in->held(t)) idni::hash_combine(seed, d);
			return static_cast<size_t>(seed);
		}
		bool operator()(term a, term b) const {
			return in->kind(a) == in->kind(b) && in->width(a) == in->width(b)
				&& std::ranges::equal(in->held(a), in->held(b));
		}
	};

	std::vector<entry> all;
	// From `first` of a term up to that of the next one: its operands and the
	// lowest bit of an extract, or the bits of a constant, the lowest first, or
	// the number of the variable itself, which no other term equals.
	std::vector<uint64_t> data;
	std::unordered_set<term, by_content, by_content> seen{ 0,
		by_content{ this }, by_content{ this } };

	const entry& at(term t) const { return all[place_of(t)]; }
	std::span<const uint64_t> held(term t) const {
		const size_t next = place_of(t) + 1;
		return std::span(data).subspan(at(t).first, (next < all.size()
			? all[next].first : data.size()) - at(t).first);
	}
	size_t width_of(Kind k, std::span<const term> x) const {
		[[maybe_unused]] auto one_width = [&](std::span<const term> words) {
			return std::ranges::all_of(words, [&](term t) {
				return width(t) == width(words[0]); }); };
		switch (k) {
		case Kind::FORALL: case Kind::EXISTS: case Kind::VARIABLE_LIST:
			return 0;
		case Kind::NOT: case Kind::AND: case Kind::OR: case Kind::XOR:
		case Kind::IMPLIES: case Kind::EQUAL: case Kind::DISTINCT:
		case Kind::BITVECTOR_ULT: case Kind::BITVECTOR_ULE:
		case Kind::BITVECTOR_UGT: case Kind::BITVECTOR_UGE:
			assert(one_width(x));
			return 0;
		case Kind::ITE:
			assert(!width(x[0]) && one_width(x.subspan(1)));
			return width(x[1]);
		case Kind::BITVECTOR_CONCAT: {
			size_t w = 0;
			for (term t : x) w += width(t);
			return w;
		}
		default:
			assert(one_width(x));
			return width(x[0]);
		}
	}
	term constant(size_t width, auto&& fill) {
		assert(width > 0);
		const size_t first = data.size();
		data.resize(first + (width + 63) / 64);
		fill(data.data() + first);
		return made(Kind::CONST_BITVECTOR, width, 0, first);
	}
	// The term of the data from `first` on, or the equal one that is there.
	term made(Kind k, size_t width, size_t operands, size_t first) {
		poll_limits();
		all.push_back({ k, width, operands, first });
		const auto [it, fresh] = seen.insert(term{ all.size() - 1 });
		if (!fresh) {
			all.pop_back();
			data.resize(first);
		}
		return *it;
	}
};

// A binder's variable list has no value of its own.
inline size_t cvc5_first_input(cvc5::Kind k) {
	return k == cvc5::Kind::FORALL || k == cvc5::Kind::EXISTS ? 1 : 0;
}

// Copying terms and building circuits both need children before parents,
// left to right. Only the copy includes the declarations of binders.
// A shared child may finish after it was pushed but before it is popped.
template <class Terms, class Known, class Finish>
bool cvc5_post_order(const Terms& terms, const typename Terms::term& root,
	Known known, Finish finish, bool circuit = false)
{
	std::vector<std::pair<typename Terms::term, bool>> stack{ { root, false } };
	while (!stack.empty()) {
		poll_limits();
		auto [t, expanded] = std::move(stack.back());
		stack.pop_back();
		if (known(t)) continue;
		if (const size_t count = terms.count(t); !expanded && count) {
			stack.emplace_back(t, true);
			const size_t first = circuit ? cvc5_first_input(terms.kind(t)) : 0;
			for (size_t i = count; i-- > first; ) {
				const auto x = terms.operand(t, i);
				if (!circuit || !known(x)) stack.emplace_back(x, false);
			}
		} else if (!finish(t)) return false;
	}
	return true;
}

/// The values that the bits give the free variables of a satisfiable question.
struct bit_model {
	/// The binary digits of each variable, the highest first. Without `wanted`
	/// a variable that does not occur has none.
	std::unordered_map<word_term, std::string> values;
	/// For an extreme: the free variables, the one that counts most first, and
	/// the value that the next bit of `order[i]` takes where a model has it, given
	/// the digits above it.
	std::vector<word_term> order;
	std::function<bool(size_t i, const std::string& above)> wanted;
};

namespace cvc5_bitblast_detail {

using cvc5::Kind;
using bit_circuits::bits;
using id = data_bdd::id;
// The bits of each term by its number; none where they are not known.
// A Boolean term takes one entry, a bit-vector term one per bit.
using circuit_values = std::vector<bits>;

// Low bits first except for computed shifts: knowing the high exponent
// bits first lets a float align its digits one way at a time.
struct variables {
	// Variables and free constants, outermost first, and their widths.
	std::unordered_map<word_term, size_t> index;
	std::vector<word_term> met;
	std::vector<size_t> widths;
	size_t max_w = 1;
	bool highest_first = false;
	bit_places places;

	uint32_t bit(size_t v, size_t b) const {
		return static_cast<uint32_t>(places.first[v]
			+ places.step[v] * (highest_first ? max_w - 1 - b : b));
	}

	// The order of the bits changes the size of the table and never a verdict. But the
	// values read off it are the first ones in that order, so a question with a
	// @p model keeps all variables side by side, as they are met.
	void place(const word_terms& terms, const std::vector<bool>& seen, bool model) {
		index_groups joined(widths.size());
		std::vector<bool> in_parts(widths.size(), false);
		std::vector<std::vector<size_t>> read;
		if (model) for (size_t v = 1; v < widths.size(); ++v) joined.join(v, 0);
		else read = junctions(terms, seen, joined, in_parts);
		// Counted from the highest bit, each variable has the room of the widest.
		places.lay_out(highest_first ? std::vector<size_t>(widths.size(), max_w)
			: widths, joined, read, 0, in_parts);
	}

	// Does @p t pick bits out of a number: a mask, a shift by a constant, a division by a
	// power of two? Another product or division carries from one bit to the next.
	static bool picks_bits(const word_terms& terms, word_term t) {
		const Kind k = terms.kind(t);
		const bool divides = k == Kind::BITVECTOR_UDIV || k == Kind::BITVECTOR_UREM;
		if (!divides && k != Kind::BITVECTOR_AND && k != Kind::BITVECTOR_NAND
			&& k != Kind::BITVECTOR_OR && k != Kind::BITVECTOR_NOR
			&& k != Kind::BITVECTOR_SHL && k != Kind::BITVECTOR_LSHR) return false;
		for (size_t j = 0; j < terms.count(t); ++j)
			if (const word_term c = terms.operand(t, j);
				terms.kind(c) == Kind::CONST_BITVECTOR && (!divides
					|| std::ranges::count(terms.digits(c), '1') == 1)) return true;
		return false;
	}

	// Joins the variables that one atom reads, and gives what each junction reads. Where
	// the atom picks out bits, @p in_parts says so of one of them. For an
	// atom one variable stands, a free one or else the outermost, the first of the bound
	// ones. So what a binder leaves is what the formula reads from outside of it.
	std::vector<std::vector<size_t>> junctions(const word_terms& terms,
		const std::vector<bool>& seen, index_groups& joined,
		std::vector<bool>& in_parts) const
	{
		// Of each term: it stands below an atom, it continues a junction of its own
		// kind, how many terms still ask for what it reads, and that.
		std::vector<bool> below(terms.size(), false), link(terms.size(), false);
		std::vector<size_t> askers(terms.size(), 0);
		std::vector<std::set<size_t>> reads(terms.size());
		// A term has a higher number than its operands.
		for (size_t i = terms.size(); i-- > 0; ) {
			const word_term t{ i };
			const Kind k = terms.kind(t);
			if (!seen[i] || k == Kind::VARIABLE_LIST) continue;
			for (size_t j = cvc5_first_input(k); j < terms.count(t); ++j) {
				const word_term x = terms.operand(t, j);
				++askers[place_of(x)];
				if (below[i] || terms.width(x)) below[place_of(x)] = true;
				if (terms.kind(x) == k) link[place_of(x)] = true;
			}
		}
		std::vector<std::vector<size_t>> out;
		for (size_t i = 0; i < terms.size(); ++i) {
			const word_term t{ i };
			const Kind k = terms.kind(t);
			if (!seen[i] || k == Kind::VARIABLE_LIST) continue;
			std::set<size_t>& all = reads[i];
			if (const auto it = index.find(t); it != index.end())
				all.insert(it->second);
			bool atom = below[i];
			for (size_t j = cvc5_first_input(k); j < terms.count(t); ++j) {
				const size_t x = place_of(terms.operand(t, j));
				atom |= terms.width(word_term{ x }) > 0;
				// the last one takes the set, so a long junction copies none
				std::set<size_t> part = --askers[x] ? reads[x]
					: std::move(reads[x]);
				if (part.size() > all.size()) part.swap(all);
				all.merge(part);
			}
			if (atom && !all.empty()) {
				const size_t one = *std::ranges::min_element(all, {}, [&](size_t v) {
					return std::pair{ terms.kind(met[v]) == Kind::VARIABLE, v }; });
				for (size_t v : all) joined.join(v, one);
				all = { one };
				if (picks_bits(terms, t)) in_parts[one] = true;
			}
			if (cvc5_first_input(k)) {
				const word_term bound = terms.operand(t, 0);
				for (size_t j = 0; j < terms.count(bound); ++j)
					all.erase(index.at(terms.operand(bound, j)));
			}
			if ((k == Kind::AND || k == Kind::OR) && !atom && !link[i])
				out.emplace_back(all.begin(), all.end());
		}
		return out;
	}

	bool scan(const word_terms& terms, word_term root, size_t max_width,
		size_t product, bool& outgrown, bool model)
	{
		std::vector<bool> seen(terms.size(), false);
		std::vector<word_term> todo{ root };
		while (!todo.empty()) {
			const word_term t = todo.back();
			todo.pop_back();
			if (seen[place_of(t)]) continue;
			seen[place_of(t)] = true;
			const Kind k = terms.kind(t);
			const size_t w = terms.width(t);
			if (w > max_width) return false;
			if (k == Kind::VARIABLE || k == Kind::CONSTANT) {
				if (!w) return false;
				index.emplace(t, widths.size());
				met.push_back(t);
				widths.push_back(w);
				max_w = std::max(max_w, w);
				continue;
			}
			// The BDD of a product of two independent values grows about
			// sevenfold with every two bits: 85 thousand nodes at 10
			// bits, 600 thousand at 12, 4 million at 14. A square and a
			// product by a constant stay small.
			auto fixed = [&](size_t i) {
				return terms.kind(terms.operand(t, i)) == Kind::CONST_BITVECTOR; };
			if (w > product && k == Kind::BITVECTOR_MULT) {
				std::optional<word_term> factor;
				for (size_t i = 0; i < terms.count(t); ++i) {
					if (fixed(i)) continue;
					if (!factor) factor = terms.operand(t, i);
					else if (terms.operand(t, i) != *factor) {
						outgrown = true;
						break;
					}
				}
			}
			if (w > product && (k == Kind::BITVECTOR_UDIV
				|| k == Kind::BITVECTOR_UREM)) outgrown = !fixed(1);
			if (outgrown) return false;
			if (k == Kind::BITVECTOR_SHL || k == Kind::BITVECTOR_LSHR) {
				const Kind by = terms.kind(terms.operand(t, 1));
				highest_first |= by != Kind::CONST_BITVECTOR
					&& by != Kind::VARIABLE && by != Kind::CONSTANT;
			}
			// reversed pushes keep the first child first, so the outer
			// binders take the lower indices
			for (size_t i = terms.count(t); i-- > 0; )
				todo.push_back(terms.operand(t, i));
		}
		// A BDD variable is a 32-bit number below the two the table reserves.
		place(terms, seen, model);
		return places.bits < data_bdd::freed;
	}

	// Follow the low branch wherever it reaches true. Skipped bits stay
	// zero and bound variables have been quantified away.
	void read(const word_terms& terms, const data_bdd& bdd, id n,
		bit_model& model) const
	{
		std::vector<bool> set(places.bits, false);
		while (n != data_bdd::T) {
			const auto& x = bdd.nodes[n];
			if (x.lo != data_bdd::F) n = x.lo;
			else set[x.var] = true, n = x.hi;
		}
		model.values.clear();
		for (size_t v = 0; v < met.size(); ++v) {
			if (terms.kind(met[v]) != Kind::CONSTANT) continue;
			std::string value(widths[v], '0');
			for (size_t b = 0; b < widths[v]; ++b)
				if (set[bit(v, b)]) value[widths[v] - 1 - b] = '1';
			model.values.emplace(met[v], std::move(value));
		}
	}

	// Fix one bit after the other at its wanted value, or at the other one where
	// the bits fixed so far then leave no way to true. Any value of a variable
	// that does not occur is one of a model. False when the deadline passes.
	bool read_extreme(const word_terms& terms, data_bdd& bdd, id n,
		bit_model& model) const
	{
		std::vector<int> fixed(places.bits, -1);
		std::vector<size_t> seen(bdd.nodes.size(), 0);
		size_t walk = 0;
		// Most walks reach true at once, where quantify() sees every node.
		auto open = [&] {
			++walk;
			// The clock and the limits are looked at once for each bit at least.
			bdd.until_clock = 0;
			std::vector<id> todo{ n };
			while (!todo.empty() && !bdd.passed_deadline()) {
				const id m = todo.back();
				todo.pop_back();
				if (m == data_bdd::T) return true;
				if (m == data_bdd::F || seen[m] == walk) continue;
				seen[m] = walk;
				const auto& x = bdd.nodes[m];
				if (fixed[x.var] != 1) todo.push_back(x.lo);
				if (fixed[x.var] != 0) todo.push_back(x.hi);
			}
			return false;
		};
		model.values.clear();
		for (size_t i = 0; i < model.order.size(); ++i) {
			const word_term x = model.order[i];
			const auto at = index.find(x);
			std::string value;
			for (size_t b = terms.width(x); b-- > 0; ) {
				bool one = model.wanted(i, value);
				if (at != index.end()) {
					int& is = fixed[bit(at->second, b)];
					is = one;
					if (!open()) is = one = !one;
					if (bdd.late) return false;
				}
				value += one ? '1' : '0';
			}
			model.values.emplace(x, std::move(value));
		}
		return true;
	}
};

// One bit for a Boolean, at least one for a word. An empty result
// declines the operator. A full table invalidates even a variable's bits.
inline bits circuit(const word_terms& terms, word_term t, data_bdd& bdd,
	const variables& vars, const circuit_values& val, bool& outgrown)
{
	const Kind k = terms.kind(t);
	const size_t n = terms.count(t);
	auto arg = [&](size_t i) -> const bits& {
		return val[place_of(terms.operand(t, i))]; };
	auto one = [&](size_t i) { return arg(i)[0]; };
	auto bitwise = [&](auto gate, bool invert = false) -> bits {
		if (n != 2) return {};
		const bits& x = arg(0);
		const bits& y = arg(1);
		bits out(x.size());
		for (size_t i = 0; i < x.size(); ++i) {
			const id b = (bdd.*gate)(x[i], y[i]);
			out[i] = invert ? bdd.neg(b) : b;
		}
		return out;
	};
	switch (k) {
	case Kind::VARIABLE: case Kind::CONSTANT: {
		const size_t v = vars.index.at(t);
		bits out(vars.widths[v]);
		for (size_t b = 0; b < out.size(); ++b)
			out[b] = bdd.var(vars.bit(v, b));
		return out;
	}
	case Kind::CONST_BOOLEAN: return { terms.bit(t, 0) ? data_bdd::T : data_bdd::F };
	case Kind::CONST_BITVECTOR: {
		bits out(terms.width(t), data_bdd::F);
		for (size_t b = 0; b < out.size(); ++b)
			if (terms.bit(t, b)) out[b] = data_bdd::T;
		return out;
	}
	case Kind::NOT: return { bdd.neg(one(0)) };
	case Kind::AND: case Kind::OR: {
		id acc = k == Kind::AND ? data_bdd::T : data_bdd::F;
		for (size_t i = 0; i < n; ++i)
			acc = k == Kind::AND ? bdd.conj(acc, one(i)) : bdd.disj(acc, one(i));
		return { acc };
	}
	case Kind::XOR: return { bdd.exor(one(0), one(1)) };
	case Kind::IMPLIES: return { bdd.disj(bdd.neg(one(0)), one(1)) };
	case Kind::EQUAL: case Kind::DISTINCT: {
		if (n != 2) return {};
		const id e = bit_circuits::same(bdd, arg(0), arg(1));
		return { k == Kind::EQUAL ? e : bdd.neg(e) };
	}
	case Kind::ITE: return bit_circuits::select(bdd, one(0), arg(1), arg(2));
	case Kind::BITVECTOR_ULT: return { bit_circuits::less(bdd, arg(0), arg(1)) };
	case Kind::BITVECTOR_UGT: return { bit_circuits::less(bdd, arg(1), arg(0)) };
	case Kind::BITVECTOR_ULE: return { bdd.neg(bit_circuits::less(bdd, arg(1), arg(0))) };
	case Kind::BITVECTOR_UGE: return { bdd.neg(bit_circuits::less(bdd, arg(0), arg(1))) };
	case Kind::BITVECTOR_NOT: {
		bits out = arg(0);
		for (auto& e : out) e = bdd.neg(e);
		return out;
	}
	case Kind::BITVECTOR_AND: return bitwise(&data_bdd::conj);
	case Kind::BITVECTOR_OR: return bitwise(&data_bdd::disj);
	case Kind::BITVECTOR_XOR: return bitwise(&data_bdd::exor);
	case Kind::BITVECTOR_NAND: return bitwise(&data_bdd::conj, true);
	case Kind::BITVECTOR_NOR: return bitwise(&data_bdd::disj, true);
	case Kind::BITVECTOR_XNOR: return bitwise(&data_bdd::iff);
	case Kind::BITVECTOR_ADD: {
		bits out = arg(0);
		for (size_t i = 1; i < n; ++i) out = bit_circuits::add(bdd, out, arg(i));
		return out;
	}
	case Kind::BITVECTOR_SUB: return bit_circuits::sub(bdd, arg(0), arg(1));
	case Kind::BITVECTOR_MULT: {
		// a product gets a quarter of the table, so the attempt
		// gives up early on one that explodes
		// So does a division. Only
		// exhaustion of the table itself warrants collecting and redoing.
		bits out = arg(0);
		for (size_t i = 1; i < n && !bdd.full; ++i) {
			bits p;
			if (!bit_circuits::mul(bdd, out, arg(i),
				bdd.size() + bdd.max_nodes / 4, p) && !bdd.full) {
				outgrown = true;
				return {};
			}
			out = std::move(p);
		}
		return out;
	}
	case Kind::BITVECTOR_UDIV: case Kind::BITVECTOR_UREM: {
		// SMT-LIB gives x / 0 all ones and x % 0 the value x.
		bits q, r;
		if (!bit_circuits::divide(bdd, arg(0), arg(1),
			bdd.size() + bdd.max_nodes / 4, q, r) && !bdd.full) {
			outgrown = true;
			return {};
		}
		return k == Kind::BITVECTOR_UDIV ? std::move(q) : std::move(r);
	}
	case Kind::BITVECTOR_SHL: case Kind::BITVECTOR_LSHR:
		return bit_circuits::shifted(bdd, arg(0), arg(1), k == Kind::BITVECTOR_SHL);
	case Kind::BITVECTOR_ZERO_EXTEND: {
		bits out = arg(0);
		out.resize(terms.width(t), data_bdd::F);
		return out;
	}
	case Kind::BITVECTOR_CONCAT: {
		// The first operand gives the highest bits.
		bits out;
		for (size_t i = n; i-- > 0;) {
			const auto& part = arg(i);
			out.insert(out.end(), part.begin(), part.end());
		}
		return out;
	}
	case Kind::BITVECTOR_EXTRACT: {
		const auto from = arg(0).begin() + static_cast<std::ptrdiff_t>(terms.low(t));
		return bits(from, from + static_cast<std::ptrdiff_t>(terms.width(t)));
	}
	case Kind::FORALL: case Kind::EXISTS: {
		std::vector<bool> qs(vars.places.bits, false);
		const word_term bound = terms.operand(t, 0);
		for (size_t i = 0; i < terms.count(bound); ++i) {
			auto it = vars.index.find(terms.operand(bound, i));
			if (it == vars.index.end()) return {};
			const size_t v = it->second;
			for (size_t b = 0; b < vars.widths[v]; ++b) qs[vars.bit(v, b)] = true;
		}
		return { bdd.quantify(one(1), qs, k == Kind::EXISTS) };
	}
	default: return {};
	}
}

} // namespace cvc5_bitblast_detail

/**
 * @brief Decides the satisfiability of a cvc5 formula over narrow bit-vectors
 * by building the BDD of its bits.
 *
 * Every bit of every variable is a BDD variable, the same bit of all
 * variables of one atom side by side, so a comparison of two values stays linear in
 * their width. Operators become circuits (bit_circuits) and a quantifier
 * quantifies the bits of its variables, so a formula of any quantifier
 * alternation is decided exactly: the BDD of a closed formula is true or
 * false, and a formula with free constants is satisfiable when its BDD is
 * not false.
 *
 * cvc5's instantiation-based procedure has no bound on such formulas: a
 * product under alternating quantifiers, or a chain of a few hundred nested
 * existentials, keeps it busy for minutes on 8-bit values that have only
 * 256 of them each. The BDD answers these in milliseconds; what it cannot
 * hold it declines.
 *
 * A decline gives no verdict. Only outgrown can be
 * remedied by increasing the table or product width.
 *
 * @param terms The terms the formula is made of.
 * @param f The formula: a Boolean term of @p terms.
 * @param max_width Widest bit-vector sort accepted.
 * @param max_nodes Most nodes live at once before giving up. Once the
 * table fills, the nodes of the terms no longer read are freed, and the
 * term that ran out of nodes is built again, within a few times the room
 * it had, when that more than doubled its room.
 * @param deadline Time after which the BDD stops and the call declines;
 * no limit by default.
 * @param late Optional out flag (may be null); on return it is true exactly
 * when the BDD stopped at @p deadline.
 * @param max_product_width Widest product of two values, neither constant
 * nor the same, and widest division or remainder by a value that is not
 * constant, that is accepted.
 * @param outgrown Optional out flag (may be null); on return it is true when
 * the call declined for room: such a product, division or remainder wider
 * than @p max_product_width, one that took more than a quarter of the
 * table, or a table that @p max_nodes keeps from growing as far as a term
 * needs.
 * @param model Optional (may be null); when the formula is satisfiable it
 * receives the binary digits of a model (bit_model), the extreme one that
 * its `wanted` asks for when that is set.
 * @return The verdict, or nullopt, a decline: a sort is wider than
 * @p max_width or has no width, the room above runs out, an operator has no
 * circuit here, the bits of the variables are more than the table can
 * number, or @p deadline passes (also while an extreme model is read),
 * which sets @p late.
 */
inline std::optional<bool> cvc5_bitblast_sat(const word_terms& terms, word_term f,
	size_t max_width, size_t max_nodes,
	data_bdd::clock::time_point deadline = data_bdd::clock::time_point::max(),
	bool* late = nullptr,
	size_t max_product_width = cvc5_bitblast_product_width,
	bool* outgrown = nullptr,
	bit_model* model = nullptr)
{
	using namespace cvc5_bitblast_detail;
	bool ignored = false;
	bool& exceeded = outgrown ? *outgrown : ignored;
	exceeded = false;
	variables vars;
	if (!vars.scan(terms, f, max_width, max_product_width, exceeded, model))
		return std::nullopt;

	// Node ids are 32-bit.
	// the memo of the operations grows with them; past four entries a
	// node the attempt costs more than it is worth
	max_nodes = std::min(max_nodes, data_bdd::max_ids - 1);
	data_bdd bdd(max_nodes, max_nodes > SIZE_MAX / 4 ? 0 : 4 * max_nodes);
	bdd.stop_at(deadline);
	circuit_values val(terms.size());
	auto known = [&](word_term t) { return !val[place_of(t)].empty(); };
	// A wide fex can fill memory with constant words without making nodes.
	constexpr size_t value_bits_floor = size_t(1) << 24;
	size_t value_bits = 0, value_bits_cap = value_bits_floor;
	auto each_value = [&](auto&& mark) {
		for (const bits& x : val) for (id e : x) mark(e);
	};
	// Drops the values no unevaluated term reads, which no term asks for
	// again. Every unevaluated term is reached from f through unevaluated
	// terms, since a term is evaluated after its operands.
	// Stop at the first finished term on each path. Its descendants are
	// needed only if some other unfinished parent can still reach them.
	auto drop_values_read = [&] {
		std::vector<bool> seen(terms.size(), false);
		std::vector<word_term> todo{ f };
		while (!todo.empty()) {
			const word_term t = todo.back();
			todo.pop_back();
			if (seen[place_of(t)]) continue;
			seen[place_of(t)] = true;
			if (known(t)) continue;
			for (size_t i = cvc5_first_input(terms.kind(t)); i < terms.count(t); ++i)
				todo.push_back(terms.operand(t, i));
		}
		for (size_t i = 0; i < val.size(); ++i) if (!seen[i]) bits().swap(val[i]);
	};

	auto finish = [&](word_term t) {
		const bool leaf = !terms.count(t);
		for (;;) {
			// A selection of constants may create no BDD nodes to poll.
			if (!leaf) check_limits();
			const size_t room = bdd.room();
			bits out = circuit(terms, t, bdd, vars, val, exceeded);
			if (!bdd.full) {
				if (out.empty()) return false;
				if (!leaf || terms.kind(t) == Kind::CONST_BITVECTOR)
					value_bits += out.size();
				val[place_of(t)] = std::move(out);
				break;
			}
			// A term built again may grow the table by four times the room it
			// ran out of, and a little more: one that needs more is declined
			// at the cost of a small part of the table instead of all of it.
			// A partial variable is as invalid as a partial operation.
			// Retry only if collecting more than doubled the room.
			drop_values_read();
			bdd.collect(each_value);
			if (!bdd.worth_redoing(room)) {
				exceeded = !bdd.late;
				return false;
			}
			bdd.grow_at_most(4 * room + max_nodes / 64);
		}
		if (leaf) return true;
		bdd.grow_freely();
		if (value_bits > value_bits_cap || bdd.wants_collect()) {
			drop_values_read();
			value_bits = 0;
			for (const bits& x : val) value_bits += x.size();
			// Pay for another walk only after as many more bits are held.
			value_bits_cap = std::max(value_bits_floor, 2 * value_bits);
		}
		if (bdd.wants_collect()) bdd.collect(each_value);
		return true;
	};
	const bool done = cvc5_post_order(terms, f, known, finish, true);
	if (late) *late = bdd.late;
	if (!done) return std::nullopt;
	const bits& r = val[place_of(f)];
	if (r.size() != 1) return std::nullopt;
	if (r[0] == data_bdd::F) return false;
	if (!model) return true;
	if (!model->wanted) vars.read(terms, bdd, r[0], *model);
	else if (!vars.read_extreme(terms, bdd, r[0], *model)) {
		if (late) *late = true;
		return std::nullopt;
	}
	return true;
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BACKENDS__CVC5_BITBLAST_H__
