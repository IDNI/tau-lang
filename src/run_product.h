// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Whether some program realizes A and none of C1, ..., Cn, as one game.
//
// A run of A is in its core when some program that realizes A makes it. A
// program that realizes A and breaks each Cj exists exactly when A is
// realizable and, for each j on its own, some run of the core breaks Cj. This
// rests on the fixed universe of programs (docs/design/tau_algebra.md). No
// stream is added to write a run
// or a choice into.
//
// The game of A (fixpoint_reduction.h) reads each letter of a word in one way,
// so it is a deterministic automaton of A. That of C, with who wins turned
// round, is one of the runs that break C (complement): a specification and its
// complement are one automaton, so no run is in both or in neither, whatever
// the preparation of the formula of C made of it. A run is searched for in the
// product of the two, by the system alone, which chooses the inputs as well as
// the outputs. The environment may stop
// the search at every step and ask for the game of A from there: the search
// wins only through positions A is won from, which is what the core is.
//
// An uninterpreted constant in the labels has its value before the first move,
// also before the environment says which Cj it asks for: with one value per
// search, `<:c> = 0` and `<:c> != 0` would both be broken.
//
// Nothing here knows a Tau type: the labels are the letters of the reduction.

#ifndef __IDNI__TAU__RUN_PRODUCT_H__
#define __IDNI__TAU__RUN_PRODUCT_H__

#include <algorithm>
#include <cassert>
#include <map>
#include <optional>
#include <set>
#include <tuple>
#include <utility>
#include <vector>

#include "fixpoint_reduction.h"

namespace idni::tau_lang {

/// Whether the arena reads a word as an automaton does: a step is one vertex of
/// the environment with one move, which holds for all inputs, and one of the
/// system behind it. That its labels leave each letter one move is not looked
/// at.
inline bool is_automaton(const reduced_arena& a) {
	if (!a.layers.empty()) return false;
	for (size_t x = reduced_arena::environment_wins + 1; x < a.v.size(); ++x)
		if (!a.v[x].system && (a.v[x].edges.size() != 1
			|| a.v[x].edges[0].label != 1
			|| !a.v[a.v[x].edges[0].dst].system)) return false;
	return true;
}

/// The automaton of the runs that @p a, an automaton, does not accept. Each
/// letter has one move, so a run is one path in both, and the largest priority
/// it meets for ever is odd in one and even in the other.
inline reduced_arena complement(reduced_arena a) {
	assert(is_automaton(a));
	auto other = [](size_t x) {
		return x <= reduced_arena::environment_wins
			? reduced_arena::system_wins + reduced_arena::environment_wins - x
			: x; };
	for (size_t x = reduced_arena::environment_wins + 1; x < a.v.size(); ++x) {
		if (!a.v[x].system) ++a.v[x].priority;
		for (auto& e : a.v[x].edges) e.dst = other(e.dst);
	}
	a.init = other(a.init);
	return a;
}

/// A game where who moves and what the move chooses are independent: in a
/// search for a run the system chooses the inputs. A move after the choice of
/// outputs ends the step. The system loses where it has no move, at a vertex
/// without edges as at one where no label holds: such a vertex has an even
/// priority.
struct run_game {
	enum class chooses { nothing, inputs, outputs };
	struct vertex {
		bool system;
		chooses what;
		int priority = 0; // max parity, odd for the system
		std::vector<reduced_arena::edge> edges;
	};
	/// The sinks first, as in a reduced_arena.
	std::vector<vertex> v{
		{ false, chooses::nothing, 1, { { 1, reduced_arena::system_wins } } },
		{ false, chooses::nothing, 0,
			{ { 1, reduced_arena::environment_wins } } } };
	size_t init = 0;

	size_t add(vertex x) { return v.push_back(std::move(x)), v.size() - 1; }
	/// A vertex where the system, or the environment, takes one of the moves
	/// to `to`; that vertex itself when there is one.
	size_t choice(bool system, std::vector<size_t> to) {
		if (to.size() == 1) return to[0];
		vertex x{ system, chooses::nothing, 0, {} };
		for (size_t y : to) x.edges.push_back({ 1, y });
		return add(std::move(x));
	}
};

/// Makes the game of a set of programs over the letters @p L. The arenas are
/// without layers (step_by_step). `tick` of the letters is called at each
/// vertex.
template <typename L>
class run_game_maker {
public:
	explicit run_game_maker(L& letters) : l(letters) {}

	/// Adds the programs that realize the specification with the game @p a
	/// and for each of the automata @p breaks make some run it accepts, one
	/// that breaks a complemented specification (complement).
	void add(const reduced_arena& a, const std::vector<reduced_arena>& breaks)
	{
		// the search takes a step of two arenas at once
		assert(is_automaton(a));
		assert(std::ranges::all_of(breaks, is_automaton));
		std::vector<size_t> at(a.v.size());
		for (size_t x = 0; x < a.v.size(); ++x) at[x] = x <= lost ? x
			: g.add({ a.v[x].system, a.v[x].system
				? run_game::chooses::outputs : run_game::chooses::inputs,
				a.v[x].priority, {} });
		for (size_t x = lost + 1; x < a.v.size(); ++x)
			for (const auto& e : a.v[x].edges)
				g.v[at[x]].edges.push_back({ e.label, at[e.dst] });
		std::vector<size_t> asked;
		for (const reduced_arena& b : breaks)
			asked.push_back(search(a, at, b));
		// each search asks for the game of a at its first step
		if (asked.empty()) asked.push_back(at[a.init]);
		sets.push_back(g.choice(false, std::move(asked)));
	}
	/// The game the system wins exactly when one of the sets added holds a
	/// program.
	run_game made() {
		g.init = sets.empty() ? lost : g.choice(true, std::move(sets));
		return std::move(g);
	}

private:
	static constexpr size_t won = reduced_arena::system_wins,
		lost = reduced_arena::environment_wins;
	L& l;
	run_game g;
	std::vector<size_t> sets;

	// The odd and the even priorities a play can meet for ever, over the
	// vertices on a cycle from @p first on; the sink of the environment does
	// not count. The even ones are none when the acceptance of the automaton
	// asks nothing.
	struct priorities { std::set<int> odd, even; };
	static priorities met(const reduced_arena& a, size_t first) {
		const auto c = fixpoint_reduction<L>::components_of(a,
			std::vector<bool>(a.v.size(), true));
		priorities out;
		for (size_t x = first; x < a.v.size(); ++x)
			if (x != lost && !a.v[x].system && c.cyclic[c.of[x]])
				(a.v[x].priority % 2 ? out.odd : out.even)
					.insert(a.v[x].priority);
		return out;
	}

	// The vertex that asks for a run of the core of `a` which `b` accepts.
	// The vertices of `a` are those `at` names.
	//
	// A place of the search is a vertex of a, one of b and a phase. A run has
	// to meet both parity conditions. Where one of them asks nothing, the
	// priorities are those of the other. Otherwise the system says from some
	// step on which odd priorities m and n are the largest met for ever, one
	// of each automaton: from there on a larger one loses, and m and n have to
	// be met in turns. That is two phases for each pair, one for each turn,
	// with priority 1 where a round of turns ends, and one phase before them.
	// A single player can say so: nothing the environment does later makes it
	// wrong.
	//
	// Once b accepts whatever comes, any run of the core will do, and there is
	// one from every position a is won from: the play goes on as the game of
	// a.
	size_t search(const reduced_arena& a, const std::vector<size_t>& at,
		const reduced_arena& b)
	{
		// a run stays where a is won, but the search is over where b is
		const priorities ma = met(a, won), mb = met(b, lost + 1);
		enum class counts { a, b, both };
		const counts by = ma.even.empty() ? counts::b
			: mb.even.empty() ? counts::a : counts::both;
		struct phase { int m, n; bool second; };
		std::vector<phase> phases{ { 0, 0, false } };
		if (by == counts::both) for (int m : ma.odd) for (int n : mb.odd)
			phases.push_back({ m, n, false }),
			phases.push_back({ m, n, true });
		using place = std::tuple<size_t, size_t, size_t>;
		std::map<place, size_t> ids;
		std::vector<std::pair<place, size_t>> todo;
		// The priority of a place where a step starts, and the phase its moves
		// go on in; nullopt where the phase forbids the place.
		auto counted = [&](size_t x, size_t y, size_t ph)
			-> std::optional<std::pair<int, size_t>>
		{
			const int p = a.v[x].priority, q = b.v[y].priority;
			if (by == counts::b) return std::pair{ q, ph };
			if (by == counts::a) return std::pair{ p, ph };
			if (ph == 0) return std::pair{ 0, ph };
			const phase& f = phases[ph];
			// a that is won asks nothing any more
			if ((x != won && p > f.m) || q > f.n) return std::nullopt;
			if (!f.second)
				return std::pair{ 0, x == won || p == f.m ? ph + 1 : ph };
			return q == f.n ? std::pair{ 1, ph - 1 } : std::pair{ 0, ph };
		};
		// the vertex of a place where a step starts, nullopt for a lost one
		auto vertex = [&](size_t x, size_t y, size_t ph)
			-> std::optional<size_t>
		{
			if (x == lost || y == lost) return std::nullopt;
			if (y == won) return at[x];
			const auto here = counted(x, y, ph);
			if (!here) return std::nullopt;
			const auto [it, fresh] = ids.try_emplace({ x, y, ph }, 0);
			if (!fresh) return it->second;
			const size_t run = g.add({ true, run_game::chooses::inputs,
				x == won ? here->first : 0, {} });
			todo.push_back({ { x, y, here->second }, run });
			// the environment may ask for the game of a instead
			return it->second = x == won ? run : g.add({ false,
				run_game::chooses::nothing, here->first,
				{ { 1, at[x] }, { 1, run } } });
		};
		// the phases a step that starts in phase ph may end in
		auto phases_after = [&](size_t ph) {
			std::vector<size_t> out{ ph };
			if (by == counts::both && ph == 0)
				for (size_t f = 1; f < phases.size(); f += 2)
					out.push_back(f);
			return out;
		};
		std::set<size_t> starts;
		for (size_t ph : phases_after(0))
			if (auto x = vertex(a.init, b.init, ph)) starts.insert(*x);
		while (!todo.empty()) {
			const auto [from, run] = todo.back();
			const auto [x, y, ph] = from;
			todo.pop_back(), l.tick();
			std::map<size_t, int> label;
			const std::vector<reduced_arena::edge> stay{ { 1, won } };
			const auto& of_a = x == won ? stay
				: a.v[a.v[x].edges[0].dst].edges;
			for (const auto& e : of_a)
				for (const auto& f : b.v[b.v[y].edges[0].dst].edges) {
					const int both = l.conj(e.label, f.label);
					if (both == 0) continue;
					for (size_t next : phases_after(ph)) {
						const auto z = vertex(e.dst, f.dst, next);
						if (!z) continue;
						int& all = label.try_emplace(*z, 0).first->second;
						all = l.disj(all, both);
					}
				}
			run_game::vertex step{ true, run_game::chooses::outputs, 0, {} };
			for (const auto& [z, by_letters] : label)
				step.edges.push_back({ by_letters, z });
			const size_t outputs = g.add(std::move(step));
			g.v[run].edges.push_back({ 1, outputs });
		}
		return starts.empty() ? lost
			: g.choice(true, { starts.begin(), starts.end() });
	}
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__RUN_PRODUCT_H__
