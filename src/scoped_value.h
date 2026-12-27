// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file scoped_value.h
 * @brief A variable that has another value for the extent of a scope.
 */

#ifndef __IDNI__TAU__SCOPED_VALUE_H__
#define __IDNI__TAU__SCOPED_VALUE_H__

#include <type_traits>
#include <utility>

namespace idni::tau_lang {

/// Gives @p at the value @p value and, at its end, the one it had (`outer`). A struct
/// with several of them puts back the last one first.
template <typename T>
struct scoped_value {
	T& at;
	T outer;
	scoped_value(T& at, std::type_identity_t<T> value)
		: at(at), outer(std::exchange(at, std::move(value))) {}
	~scoped_value() { at = std::move(outer); }
	scoped_value(const scoped_value&) = delete;
	scoped_value& operator=(const scoped_value&) = delete;
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__SCOPED_VALUE_H__
