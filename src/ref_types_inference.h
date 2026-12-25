// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file ref_types_inference.h
 * @brief `rr_sig`, the signature of a definition or call, and the rules by
 * which a call finds its definition.
 */

#ifndef __IDNI__TAU__REF_TYPES_INFERENCE_H__
#define __IDNI__TAU__REF_TYPES_INFERENCE_H__

#include <algorithm>
#include <functional>
#include <map>
#include <ostream>
#include <type_traits>
#include <vector>

#include "dict.h"
#include "utility/hashing.h"

namespace idni::tau_lang {

/**
 * @brief Signature of a recurrence relation: name, offset arity, and argument arity.
 *
 * Ordering and equality use the default three-way comparison over all three fields.
 */
struct rr_sig {
	size_t name = 0;          ///< The name's number in `dict`.
	size_t offset_arity = 0;  ///< Number of offset (time-shift) parameters.
	size_t arg_arity = 0;     ///< Number of arguments.
	auto operator<=>(const rr_sig&) const = default;
};

/**
 * @brief Pretty-print @p s as `name[offset_arity]/arg_arity`.
 * @param os Destination stream.
 * @param s Signature to print.
 * @return @p os.
 */
inline std::ostream& operator<<(std::ostream& os, const rr_sig& s) {
	return os
		<< dict(s.name)
		<< "[" << s.offset_arity << "]/"
		<< s.arg_arity;
}

/**
 * @brief Whether a definition of @p head applies to a call of @p call: the
 * same name and number of arguments, and the same number of offsets or none,
 * since an offset-free call of an indexed family is its fixpoint call.
 */
inline bool defines_call(const rr_sig& head, const rr_sig& call) {
	return head.name == call.name && head.arg_arity == call.arg_arity
		&& (head.offset_arity == call.offset_arity
			|| call.offset_arity == 0);
}

/// @brief Whether a recurrence of the head @p a takes the calls of a definition of the
/// head @p b stated before it: after `h[n](x)` the call `h(x)` asks for its fixed point.
inline bool takes_calls_of(const rr_sig& a, const rr_sig& b) {
	return a.offset_arity && !b.offset_arity
		&& a.name == b.name && a.arg_arity == b.arg_arity;
}

/// @brief Whether a definition of one of @p heads applies to a call of @p call.
inline bool defines_call(const std::vector<rr_sig>& heads, const rr_sig& call) {
	return std::ranges::any_of(heads, [&call](const rr_sig& head) {
		return defines_call(head, call); });
}

/**
 * @brief The entry of @p known that a call of the signature @p call reads:
 * the one of its own signature, else, when it has no offset, the first of an
 * indexed definition it applies to (defines_call); `known.end()` for none.
 * An entry @p usable refuses counts as absent.
 */
template <typename T>
typename std::map<rr_sig, T>::const_iterator find_called(
	const std::map<rr_sig, T>& known, const rr_sig& call,
	bool (*usable)(const std::type_identity_t<T>&) = nullptr)
{
	auto it = known.find(call);
	if (it != known.end() && (!usable || usable(it->second))) return it;
	if (call.offset_arity == 0)
		for (it = known.lower_bound(rr_sig{ call.name, 1, 0 });
			it != known.end() && it->first.name == call.name; ++it)
				if (it->first.arg_arity == call.arg_arity
					&& (!usable || usable(it->second))) return it;
	return known.end();
}

/// The same lookup in a list of cases in definition order. An exact
/// signature wins, then the recurrence with the fewest indexes.
template <typename Cases>
rr_sig find_called(const Cases& cases, const rr_sig& call)
	requires requires { (*cases.begin()).sig; }
{
	if (call.offset_arity) return call;
	rr_sig best = call;
	for (const auto& c : cases) {
		if (c.sig == call) return call;
		if (defines_call(c.sig, call) && (!best.offset_arity
			|| c.sig.offset_arity < best.offset_arity)) best = c.sig;
	}
	return best;
}

} // namespace idni::tau_lang

/** @brief Hash specialization for `rr_sig` enabling use in unordered containers. */
template<>
struct std::hash<idni::tau_lang::rr_sig> {
	size_t operator()(const idni::tau_lang::rr_sig& s) const noexcept {
		std::uint64_t seed = 0;
		idni::hash_combine(seed, s.name);
		idni::hash_combine(seed, s.offset_arity);
		idni::hash_combine(seed, s.arg_arity);
		return static_cast<size_t>(seed);
	}
};

#endif // __IDNI__TAU__REF_TYPES_INFERENCE_H__
