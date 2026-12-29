// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// cvc5_bitblast.h - Deciding a narrow bit-vector formula on a BDD of its bits

#ifndef __IDNI__TAU__BACKENDS__CVC5_BITBLAST_H__
#define __IDNI__TAU__BACKENDS__CVC5_BITBLAST_H__

#include <cvc5/cvc5.h>
#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "backends/bdds/data_bdd.h"

namespace idni::tau_lang {

/// Widest product of two values, neither constant nor the same, that
/// cvc5_bitblast_sat takes by default.
inline constexpr size_t cvc5_bitblast_product_width = 10;

// A binder's variable list declares its inputs and has no circuit.
inline size_t cvc5_first_input(const cvc5::Term& t) {
	const auto k = t.getKind();
	return k == cvc5::Kind::FORALL || k == cvc5::Kind::EXISTS ? 1 : 0;
}

// Copying terms and building circuits both need children before parents,
// left to right. Only the copy includes the declarations of binders.
// A shared child may finish after it was pushed but before it is popped.
template <class Known, class Finish>
bool cvc5_post_order(const cvc5::Term& root, Known known, Finish finish,
	bool circuit = false)
{
	std::vector<std::pair<cvc5::Term, bool>> stack{ { root, false } };
	while (!stack.empty()) {
		poll_limits();
		auto [t, expanded] = std::move(stack.back());
		stack.pop_back();
		if (known(t)) continue;
		if (!expanded && t.getNumChildren()) {
			stack.emplace_back(t, true);
			const size_t first = circuit ? cvc5_first_input(t) : 0;
			for (size_t i = t.getNumChildren(); i-- > first; )
				if (!circuit || !known(t[i])) stack.emplace_back(t[i], false);
		} else if (!finish(t)) return false;
	}
	return true;
}

namespace cvc5_bitblast_detail {

using cvc5::Kind;
using cvc5::Term;
using bit_circuits::bits;
using id = data_bdd::id;
using circuit_values = std::unordered_map<Term, bits>;
using bit_assignment = std::unordered_map<Term, std::string>;

// Interleave the same bit of every variable to keep comparisons linear.
// Low bits first except for computed shifts: knowing the high exponent
// bits first lets a float align its digits one way at a time.
struct variables {
	std::unordered_map<Term, size_t> index;
	std::vector<size_t> widths;
	size_t max_w = 1;
	bool highest_first = false;

	uint32_t bit(size_t v, size_t b) const {
		return static_cast<uint32_t>((highest_first ? max_w - 1 - b : b)
			* widths.size() + v);
	}

	bool scan(const Term& root, size_t max_width, size_t product, bool& outgrown) {
		std::unordered_set<Term> seen;
		std::vector<Term> todo{ root };
		while (!todo.empty()) {
			const Term t = std::move(todo.back());
			todo.pop_back();
			if (!seen.insert(t).second) continue;
			const Kind k = t.getKind();
			const auto sort = t.getSort();
			const size_t w = sort.isBitVector() ? sort.getBitVectorSize() : 0;
			if (w > max_width) return false;
			if (k == Kind::VARIABLE || k == Kind::CONSTANT) {
				if (!w) return false;
				index.emplace(t, widths.size());
				widths.push_back(w);
				max_w = std::max(max_w, w);
				continue;
			}
			// A product of independent values grows sevenfold every two
			// bits. A square or a constant factor can stay small.
			if (w > product && k == Kind::BITVECTOR_MULT) {
				std::optional<Term> factor;
				for (size_t i = 0; i < t.getNumChildren(); ++i) {
					if (t[i].getKind() == Kind::CONST_BITVECTOR) continue;
					if (!factor) factor = t[i];
					else if (t[i] != *factor) {
						outgrown = true;
						break;
					}
				}
			}
			if (w > product && (k == Kind::BITVECTOR_UDIV
				|| k == Kind::BITVECTOR_UREM))
				outgrown = t[1].getKind() != Kind::CONST_BITVECTOR;
			if (outgrown) return false;
			if (k == Kind::BITVECTOR_SHL || k == Kind::BITVECTOR_LSHR) {
				const Kind by = t[1].getKind();
				highest_first |= by != Kind::CONST_BITVECTOR
					&& by != Kind::VARIABLE && by != Kind::CONSTANT;
			}
			// The first child first gives outer binders the lower indices.
			for (size_t i = t.getNumChildren(); i-- > 0; ) todo.push_back(t[i]);
		}
		// A BDD variable is a 32-bit number below the two the table reserves.
		return widths.size() <= (data_bdd::freed - 1) / max_w;
	}

	// Follow the low branch wherever it reaches true. Skipped bits stay
	// zero and bound variables have been quantified away.
	void read(const data_bdd& bdd, id n, bit_assignment& model) const {
		std::vector<bool> set(widths.size() * max_w, false);
		while (n != data_bdd::T) {
			const auto& x = bdd.nodes[n];
			if (x.lo != data_bdd::F) n = x.lo;
			else set[x.var] = true, n = x.hi;
		}
		model.clear();
		for (const auto& [t, v] : index) {
			if (t.getKind() != Kind::CONSTANT) continue;
			std::string value(widths[v], '0');
			for (size_t b = 0; b < widths[v]; ++b)
				if (set[bit(v, b)]) value[widths[v] - 1 - b] = '1';
			model.emplace(t, std::move(value));
		}
	}
};

// One bit for a Boolean, at least one for a word. An empty result
// declines the operator. A full table invalidates even a variable's bits.
inline bits circuit(const Term& t, data_bdd& bdd, const variables& vars,
	const circuit_values& val, bool& outgrown)
{
	const Kind k = t.getKind();
	const size_t n = t.getNumChildren();
	auto arg = [&](size_t i) -> const bits& { return val.at(t[i]); };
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
	case Kind::CONST_BOOLEAN: return { t.getBooleanValue() ? data_bdd::T : data_bdd::F };
	case Kind::CONST_BITVECTOR: {
		const std::string s = t.getBitVectorValue(2);
		bits out(t.getSort().getBitVectorSize(), data_bdd::F);
		for (size_t b = 0; b < s.size() && b < out.size(); ++b)
			if (s[s.size() - 1 - b] == '1') out[b] = data_bdd::T;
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
		// Give each product or division a quarter of the table. Only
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
		out.resize(t.getSort().getBitVectorSize(), data_bdd::F);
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
		cvc5::Op op = t.getOp();
		const uint32_t hi = op[0].getUInt32Value(), lo = op[1].getUInt32Value();
		const bits& x = arg(0);
		if (hi < lo || hi >= x.size()) return {};
		return bits(x.begin() + lo, x.begin() + hi + 1);
	}
	case Kind::FORALL: case Kind::EXISTS: {
		std::vector<bool> qs(vars.widths.size() * vars.max_w, false);
		for (size_t i = 0; i < t[0].getNumChildren(); ++i) {
			auto it = vars.index.find(t[0][i]);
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

// cvc5 can spend minutes instantiating an alternating product or a long
// chain of existentials even at 8 bits. A non-false BDD decides sat for
// free constants too. A decline gives no verdict. Only outgrown can be
// remedied by increasing the table or product width.
inline std::optional<bool> cvc5_bitblast_sat(const cvc5::Term& f,
	size_t max_width, size_t max_nodes,
	data_bdd::clock::time_point deadline = data_bdd::clock::time_point::max(),
	bool* late = nullptr,
	size_t max_product_width = cvc5_bitblast_product_width,
	bool* outgrown = nullptr,
	std::unordered_map<cvc5::Term, std::string>* model = nullptr)
{
	using namespace cvc5_bitblast_detail;
	bool ignored = false;
	bool& exceeded = outgrown ? *outgrown : ignored;
	exceeded = false;
	variables vars;
	if (!vars.scan(f, max_width, max_product_width, exceeded)) return std::nullopt;

	// Node ids are 32-bit. Past four memo entries per node the attempt
	// costs more than it is worth.
	max_nodes = std::min(max_nodes, data_bdd::max_ids - 1);
	data_bdd bdd(max_nodes, max_nodes > SIZE_MAX / 4 ? 0 : 4 * max_nodes);
	bdd.stop_at(deadline);
	circuit_values val;
	// A wide fex can fill memory with constant words without making nodes.
	constexpr size_t value_bits_floor = size_t(1) << 24;
	size_t value_bits = 0, value_bits_cap = value_bits_floor;
	auto each_value = [&](auto&& mark) {
		for (const auto& [_, x] : val)
			for (id e : x) mark(e);
	};
	// Stop at the first finished term on each path. Its descendants are
	// needed only if some other unfinished parent can still reach them.
	auto drop_values_read = [&] {
		std::unordered_set<Term> seen;
		std::vector<Term> todo{ f };
		while (!todo.empty()) {
			const Term t = std::move(todo.back());
			todo.pop_back();
			if (!seen.insert(t).second || val.contains(t)) continue;
			for (size_t i = cvc5_first_input(t); i < t.getNumChildren(); ++i)
				todo.push_back(t[i]);
		}
		std::erase_if(val, [&](const auto& e) { return !seen.contains(e.first); });
	};

	auto finish = [&](const Term& t) {
		const bool leaf = !t.getNumChildren();
		for (;;) {
			// A selection of constants may create no BDD nodes to poll.
			if (!leaf) check_limits();
			const size_t room = bdd.room();
			bits out = circuit(t, bdd, vars, val, exceeded);
			if (!bdd.full) {
				if (out.empty()) return false;
				if (!leaf || t.getKind() == Kind::CONST_BITVECTOR)
					value_bits += out.size();
				val.emplace(t, std::move(out));
				break;
			}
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
			for (const auto& e : val) value_bits += e.second.size();
			// Pay for another walk only after as many more bits are held.
			value_bits_cap = std::max(value_bits_floor, 2 * value_bits);
		}
		if (bdd.wants_collect()) bdd.collect(each_value);
		return true;
	};
	const bool done = cvc5_post_order(f,
		[&](const Term& t) { return val.contains(t); }, finish, true);
	if (late) *late = bdd.late;
	if (!done) return std::nullopt;
	const bits& r = val.at(f);
	if (r.size() != 1) return std::nullopt;
	if (model && r[0] != data_bdd::F) vars.read(bdd, r[0], *model);
	return r[0] != data_bdd::F;
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BACKENDS__CVC5_BITBLAST_H__
