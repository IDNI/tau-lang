// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef IDNI_TAU_BV_MONITOR_H
#define IDNI_TAU_BV_MONITOR_H

#include "bv_observer_basis.h"
#include <span>
#include <type_traits>

namespace idni::tau_lang {

/** Stream several fixed linear observations. A guarded specification
 * applies its simultaneous update when the test holds, otherwise it
 * repeats the previous state. An invalid event never counts as a hold.
 */
class bv_monitor {
public:
	using fields = bv_recurrence::fields;
	using memory = std::vector<std::uint8_t>;
	template<typename T>
	struct sample {
		std::vector<T> values;
		memory state;
		bool applied = false; // false at reset
	};
	using result = sample<std::string>;
	using word_result = sample<std::uint64_t>;

	static std::optional<bv_monitor> compile(const bv_recurrence& plan,
		const std::vector<fields>& weights) {
		return build(plan, weights, {});
	}
	template<NodeType node>
	static std::optional<bv_monitor> compile_guarded(tref spec,
		const std::vector<fields>& weights) {
		std::vector<bv_recurrence::condition> tests;
		auto p = bv_recurrence::parse<node>(spec, &tests);
		if (!p) return {};
		return build(*p, weights, std::move(tests));
	}

	size_t state_bits() const { return bits; }
	result initial() const;
	std::optional<result> next(const memory& state, const fields& inputs) const;

	// Tick zero is reset. Thereafter a record marks every applied
	// update, even if the readouts are unchanged. Missing ticks hold.
	// An invalid event rejects the whole replay.
	struct frame {
		size_t tick;
		std::vector<std::string> values;
	};
	std::optional<std::vector<frame>> replay(std::span<const fields> events) const;

	// The positional API accepts only widths through 64. Bind the input
	// names once and feed back this plan's own sample. On failure the
	// sample is unchanged. On success check sample.applied for the branch.
	std::vector<std::string> input_names() const;
	std::optional<word_result> initial_words() const;
	bool step_words(word_result& previous, std::span<const std::uint64_t> inputs) const;

private:
	using plan = bv_recurrence;
	using word = plan::word;
	using row = plan::row;
	using matrix = plan::matrix;
	using condition = plan::condition;
	using relation = plan::relation;
	using reduction = plan::reduction;

	bv_monitor() = default;
	size_t width = 0, bits = 0;
	plan::columns ids;
	std::vector<size_t> orders;
	std::vector<condition> tests;
	row reset;
	matrix accepted, held, update;

	static std::optional<bv_monitor> build(const plan& p,
		const std::vector<fields>& weights, std::vector<condition> tests);
	bool valid(const memory& s) const;
	// At most 32 coordinates, 32 input words and the affine constant.
	using slots = std::array<std::uint64_t, 2*plan::max_vars+1>;
	word eval(const row& a, const row& x) const { return plan::dot(a, x, width); }
	word eval(const row& a, const slots& x) const {
		std::uint64_t sum = 0;
		for (size_t i = 0; i < a.size(); ++i) sum += a[i].low()*x[i];
		return word(sum);
	}
	bool compare(relation op, const word& a, const word& b) const;
	template<typename X> bool transition(X& x, memory& state) const;
	std::uint64_t narrow(const word& x) const {
		return width == 64 ? x.low() : x.low() & ((std::uint64_t(1) << width)-1);
	}
};

inline std::optional<bv_monitor> bv_monitor::build(const plan& p,
	const std::vector<fields>& weights, std::vector<condition> tests) {
	if (weights.empty() || weights.size() > plan::max_vars) return {};
	bv_monitor o;
	const size_t n = p.seed.size(), m = p.input_ids.size(), w = p.width;
	o.width = w;
	o.ids = p.input_ids;
	o.tests = std::move(tests);

	// Translate x to z = x - seed. Express all observable functions on
	// the old z and current inputs, before modifying any coordinates.
	auto center = [&](row& r) { r.back() = r.back() + plan::dot(p.seed, r, w); };
	for (const auto& weights_i : weights) {
		row l;
		if (!plan::decode(weights_i, p.state_ids, l, w)) return {};
		o.reset.push_back(plan::dot(l, p.seed, w));
		auto& a = o.accepted.emplace_back(plan::left(l, p.step, w));
		center(a);
		if (!o.tests.empty()) {
			l.resize(n+m+1);
			l.back() = o.reset.back();
			o.held.push_back(std::move(l));
		}
	}
	for (auto& t : o.tests) {
		// An empty row evaluates to zero. Unsigned order still needs
		// both operands because subtraction wraps.
		if (t.op == relation::eq || t.op == relation::ne) {
			for (size_t i = 0; i < t.lhs.size(); ++i)
				t.lhs[i] = t.lhs[i] - t.rhs[i];
			t.rhs = row{};
		} else center(t.rhs);
		center(t.lhs);
	}

	// K spans displacements after arbitrary sequences of applied steps.
	// A hold contributes no new displacement. The drift is a generator
	// even with no input streams.
	const auto drift = p.reset_drift();
	auto zero = [w](const row& v) {
		return std::none_of(v.begin(), v.end(), [w](const word& a) { return a.nonzero(w); });
	};
	matrix columns;
	for (size_t k = 0; k <= m; ++k) {
		row v = drift;
		if (k < m) for (size_t i = 0; i < n; ++i) v[i] = p.step[i][n+k];
		for (size_t j = 0; j < n; ++j) {
			if (zero(v)) break;
			columns.push_back(v);
			if (j+1 == n) break;
			v.resize(n+m+1);
			v = plan::apply(p.step, v, w);
		}
	}
	const auto k = reduction::basis(std::move(columns), w, n);
	auto restrict_to_k = [&](const row& r) {
		row values;
		for (const auto& col : k) values.push_back(plan::dot(col.profile, r, w));
		return values;
	};

	// Reduce [r K | r] on the prefix only. This carries an actual linear
	// form for each pivot without constructing a block Hankel matrix.
	matrix forms;
	auto observe = [&](const row& source) {
		row r(source.begin(), source.begin()+row::difference_type(n));
		for (size_t j = 0; j < n; ++j) {
			auto v = restrict_to_k(r);
			if (zero(v)) break; // A preserves K
			v.insert(v.end(), r.begin(), r.end());
			forms.push_back(std::move(v));
			if (j+1 == n) break;
			r = plan::left(r, p.step, w);
			r.resize(n);
		}
	};
	for (const auto& r : o.tests.empty() ? o.accepted : o.held) observe(r);
	for (const auto& t : o.tests) {
		observe(t.lhs);
		if (!t.rhs.empty()) observe(t.rhs);
	}
	const auto b = reduction::basis(std::move(forms), w, k.size());
	auto encode = [&](row& r) {
		auto v = restrict_to_k(r);
		row coeff;
		for (const auto& pivot : b) {
			if (reduction::valuation(v[pivot.index], w) < pivot.order) return false;
			coeff.push_back(pivot.reduce(v));
		}
		for (const auto& a : v) if (a.nonzero(w)) return false;
		coeff.insert(coeff.end(), r.begin()+row::difference_type(n), r.end());
		r.swap(coeff);
		return true;
	};
	for (const auto& pivot : b) {
		o.orders.push_back(pivot.order);
		o.bits += w-pivot.order;
		row r(pivot.profile.begin()+row::difference_type(k.size()), pivot.profile.end());
		auto& a = o.update.emplace_back(plan::left(r, p.step, w));
		a.back() = plan::dot(r, drift, w);
		if (!encode(a)) return {};
	}
	for (auto& a : o.accepted) if (!encode(a)) return {};
	for (auto& a : o.held) if (!encode(a)) return {};
	for (auto& t : o.tests)
		if (!encode(t.lhs) || (!t.rhs.empty() && !encode(t.rhs))) return {};
	return o;
}

inline bool bv_monitor::valid(const memory& s) const {
	return s.size() == (bits+7)/8 && (!(bits%8) || !(s.back() >> (bits%8)));
}

inline bool bv_monitor::compare(relation op, const word& a, const word& b) const {
	int cmp = 0;
	for (size_t i = (width+31)/32; i-- > 0;) {
		const auto mask = ~std::uint32_t(0) >> ((32-width%32)%32);
		const auto keep = (i+1)*32 > width ? mask : ~std::uint32_t(0);
		const auto l = a.a[i] & keep, r = b.a[i] & keep;
		if (l != r) { cmp = l < r ? -1 : 1; break; }
	}
	switch (op) {
		case relation::eq: return cmp == 0;
		case relation::ne: return cmp != 0;
		case relation::lt: return cmp < 0;
		case relation::le: return cmp <= 0;
	}
	return false;
}

// Each pivot value is a multiple of 2^order. Store bits [order,width).
// All tests, updates and outputs use the same snapshot x.
template<typename X>
inline bool bv_monitor::transition(X& x, memory& state) const {
	// bits is the sum of width - order. Equality means every order is zero.
	const bool whole = width%8 == 0 && bits == width*orders.size();
	// Split at both storage-byte and word-limb boundaries. No host
	// endian assumption and no read beyond the last partial byte.
	auto chunks = [&](size_t i, size_t& offset, auto visit) {
		if (whole) {
			for (size_t j = 0; j < width; j += 8) {
				visit(j, 255u);
				offset += 8;
			}
			return;
		}
		for (size_t j = orders[i]; j < width;) {
			const auto n = std::min({width-j, 8-offset%8, 32-j%32});
			visit(j, (1u << n)-1u);
			offset += n;
			j += n;
		}
	};
	size_t offset = 0;
	for (size_t i = 0; i < orders.size(); ++i)
		chunks(i, offset, [&](size_t j, unsigned mask) {
			const auto part = (state[offset/8] >> (offset%8)) & mask;
			if constexpr (std::is_same_v<X, slots>) x[i] |= std::uint64_t(part) << j;
			else x[i].a[j/32] |= std::uint32_t(part) << (j%32);
		});
	for (const auto& t : tests)
		if (!compare(t.op, eval(t.lhs, x), eval(t.rhs, x))) return false;
	std::fill(state.begin(), state.end(), 0);
	offset = 0;
	for (size_t i = 0; i < update.size(); ++i) {
		auto a = eval(update[i], x);
		chunks(i, offset, [&](size_t j, unsigned mask) {
			state[offset/8] |= std::uint8_t(((a.a[j/32] >> (j%32)) & mask) << (offset%8));
		});
	}
	return true;
}

inline bv_monitor::result bv_monitor::initial() const {
	result s;
	s.state.resize((bits+7)/8);
	for (const auto& r : reset) s.values.push_back(r.bits(width));
	return s;
}

inline std::optional<bv_monitor::result> bv_monitor::next(
	const memory& state, const fields& inputs) const {
	if (!valid(state)) return {};
	row x(orders.size());
	if (!plan::decode(inputs, ids, x, width)) return {};
	x.emplace_back(1);
	result s;
	s.state = state;
	s.applied = transition(x, s.state);
	s.values.reserve(reset.size());
	for (const auto& r : s.applied ? accepted : held)
		s.values.push_back(plan::dot(r, x, width).bits(width));
	return s;
}

inline std::optional<std::vector<bv_monitor::frame>> bv_monitor::replay(
	std::span<const fields> events) const {
	auto s = initial();
	std::vector<frame> log;
	log.push_back({0, std::move(s.values)});
	row x;
	x.reserve(orders.size() + ids.size() + 1);
	for (size_t i = 0; i < events.size(); ++i) {
		// A hold fixes the state. The same complete event will hold again.
		if (log.back().tick < i && events[i] == events[i-1]) continue;
		x.clear();
		x.resize(orders.size());
		if (!plan::decode(events[i], ids, x, width)) return {};
		x.emplace_back(1);
		if (!transition(x, s.state)) continue;
		auto& values = log.emplace_back(i+1).values;
		values.reserve(accepted.size());
		for (const auto& r : accepted)
			values.push_back(plan::dot(r, x, width).bits(width));
	}
	return log;
}

inline std::vector<std::string> bv_monitor::input_names() const {
	std::vector<std::string> names(ids.size());
	for (const auto& [name, i] : ids) names[i] = name;
	return names;
}

inline std::optional<bv_monitor::word_result> bv_monitor::initial_words() const {
	if (width > 64) return {};
	word_result s;
	s.state.resize((bits+7)/8);
	for (const auto& r : reset) s.values.push_back(narrow(r));
	return s;
}

inline bool bv_monitor::step_words(word_result& s,
	std::span<const std::uint64_t> inputs) const {
	if (width > 64 || inputs.size() != ids.size() || !valid(s.state)
		|| s.values.size() != reset.size()) return false;
	slots x{};
	for (size_t i = 0; i < inputs.size(); ++i) {
		if (width < 64 && (inputs[i] >> width)) return false;
		x[orders.size()+i] = inputs[i];
	}
	x[orders.size()+inputs.size()] = 1;
	s.applied = transition(x, s.state);
	const auto& out = s.applied ? accepted : held;
	for (size_t i = 0; i < out.size(); ++i) s.values[i] = narrow(eval(out[i], x));
	return true;
}

} // namespace idni::tau_lang
#endif
