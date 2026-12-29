// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__ASKED_FOR_H__
#define __IDNI__TAU__ASKED_FOR_H__

#include <cstdint>
#include <optional>
#include "scoped_value.h"

namespace idni::tau_lang {

// Pass the request explicitly. Only a decider asks for a verdict. A rule
// reads it inside the computation whose result it can change. Every memo
// around that computation must use two_sides or skip a changed count.
class asked_for {
	bool verdict_only = false;
	inline static bool require_form = false;
	inline static std::uint64_t count = 0;
	template <class> friend class two_sides;

	bool may_depart() const { return verdict_only && !require_form; }

public:
	static asked_for verdict() {
		asked_for what;
		what.verdict_only = true;
		return what;
	}

	// A decider also returns a report. A departure can affect its caller's
	// messages, so the count is never restored, even at a decider.
	static std::uint64_t departures() { return count; }

	bool verdict_alone() const {
		if (!may_depart()) return false;
		++count;
		return true;
	}

	// A memo returning a reference must be able to keep what it computes.
	struct form_scope {
		scoped_value<bool> scope{require_form, true};
	};
};

// Rows owns the lookup and insertion policy, including reports and budgets.
// Only the first verdict-only write registers a second set with the tree.
template <class Rows>
class two_sides {
	std::optional<Rows> restricted;
public:
	Rows shared;

	auto find(asked_for what, auto&... args) const {
		auto hit = shared.find(args...);
		if (!hit && restricted && what.may_depart()) {
			hit = restricted->find(args...);
			if (hit) ++asked_for::count;
		}
		return hit;
	}

	void keep(asked_for what, std::uint64_t before, const auto&... args) {
		if (before == asked_for::departures()) shared.keep(args...);
		else if (what.may_depart()) {
			if (!restricted) restricted.emplace();
			restricted->keep(args...);
		}
	}

	void clear() {
		shared.clear();
		if (restricted) restricted->clear();
	}
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__ASKED_FOR_H__
