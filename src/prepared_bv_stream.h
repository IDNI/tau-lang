// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__PREPARED_BV_STREAM_H__
#define __IDNI__TAU__PREPARED_BV_STREAM_H__

#include "tau.h"
#include "prepared_bv_runtime.h"
#include <limits>

namespace idni::tau_lang {

/// One serial stream for a closed, generated bitvector recurrence.
template <NodeType node>
class prepared_bv_stream {
	using frame = std::map<stream_at, std::string>;
	prepared_bv_detail::runtime machine;
	size_t time = 0, generation = interpreter<node>::resets;

	bool available() const {
		return !machine.outputs().empty() && time != std::numeric_limits<size_t>::max()
			&& generation == interpreter<node>::resets && !bv_widening;
	}

	explicit prepared_bv_stream(prepared_bv_detail::program p) : machine(std::move(p)) {}

public:
	using layout = prepared_bv_detail::layout;

	static result<prepared_bv_stream> make(std::string_view source, layout shape) {
		result<prepared_bv_stream> r;
		prepared_bv_detail::program p{shape, {}, {}};
		if (bv_widening || !prepared_bv_detail::reader(source, p).read())
			return r.with_assert_check_error(code::invalid_argument,
				"expected a fully typed modular bitvector recurrence matching the layout");
		return r.with_value(prepared_bv_stream(std::move(p)));
	}

	result<void> reset() {
		result<void> r;
		if (!available())
			return r.with_assert_check_error(code::invalid_state, "invalid prepared stream");
		time = 0;
		return r.with_value();
	}

	result<std::vector<stream_at>> inputs() const {
		result<std::vector<stream_at>> r;
		if (!available())
			return r.with_assert_check_error(code::invalid_state, "invalid prepared step");
		std::vector<stream_at> keys;
		const auto& s = machine.shape();
		for (size_t i = time ? s.states : 0; i < (time ? s.inputs : s.states); ++i)
			keys.push_back({"i" + std::to_string(i + 1), time});
		return r.with_value(std::move(keys));
	}

	result<frame> step(const frame& values) {
		result<frame> r;
		const auto& s = machine.shape();
		auto keys = r.merge_take(inputs());
		if (!keys) return r;
		if (values.size() != keys->size())
			return r.with_assert_check_error(code::invalid_argument, "wrong frame size");

		// Parse the entire frame before changing any register or the clock.
		std::vector<prepared_bv_detail::word> row(keys->size());
		for (size_t i = 0; i < keys->size(); ++i) {
			auto it = values.find((*keys)[i]);
			if (it == values.end())
				return r.with_assert_check_error(code::invalid_argument, "wrong input name or time");
			const auto& v = it->second;
			if (v.empty() || v.size() > s.bits || (v.size() > 1 && v.front() == '0')
				|| v.find_first_not_of("0123456789") != v.npos || row[i].set_str(v, 10)
				|| mpz_sizeinbase(row[i].get_mpz_t(), 2) > s.bits)
				return r.with_assert_check_error(code::invalid_argument, "expected unsigned decimal in range");
		}

		if (time) machine.advance(row);
		else machine.seed(row);
		frame answer;
		for (size_t i = 0; i < s.visible; ++i)
			answer.emplace(stream_at{"o" + std::to_string(i + 1), time}, machine.outputs()[i]);
		++time;
		return r.with_value(std::move(answer));
	}
};

} // namespace idni::tau_lang

#endif
