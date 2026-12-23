// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md
//
// Rules that leave their outputs a choice.
//
// An always body such as `o1[t] != 0` or `o1[t] = i1[t] || o4[t] = 0` does not say
// which value an output has, so an update of it is no rule of output_rules.h.
// Where what is chosen at a step decides nothing about a later one, a run can
// still keep the updates as they came and revise one by the next at the step
// itself, when the inputs are known. docs/design/revision.md has the operator.

#ifndef __IDNI__TAU__OUTPUT_CHOICES_H__
#define __IDNI__TAU__OUTPUT_CHOICES_H__

#include <algorithm>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "output_rules.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "interpreter"

namespace idni::tau_lang {

/// @brief What the updates of a group of outputs ask, oldest first. At a step the
/// answers allowed are those of the first, revised by each next one: the answers
/// of the newer that change as few outputs as possible against what was allowed.
/// @tparam node Tree node type.
template <NodeType node>
struct output_choices {
	using tau = tree<node>;
	/// The outputs of the group, each as the clauses name it at their step.
	htrefs outputs;
	/// The clauses of each update, over the inputs, the outputs of the step and
	/// earlier steps.
	std::vector<htrefs> updates;
	/// The outputs whose earlier steps the clauses read.
	std::set<std::string> outputs_read;
	/// The inputs the clauses name.
	std::set<std::string> inputs_read;

	static const std::string& name_of(tref output) {
		return get_var_name<node>(tau::trim(output));
	}

	/// @brief @p clauses with one tree for each output, as `outputs` has it: a
	/// clause can name the step by another variable.
	htrefs named(const htrefs& clauses) const {
		trefs from, to;
		for (const htref& c : clauses)
			for (tref v : tau::get(c->get()).select_top(
				is_child<node, tau::io_var>))
					for (const htref& o : outputs)
						if (io_var_direction<node>(tau::trim(v)) == 2
							&& get_io_var_shift<node>(v) == 0
							&& name_of(o->get()) == get_var_name<node>(v))
						{
							from.push_back(tau::get(tau::bf, v));
							to.push_back(o->get());
						}
		htrefs same;
		for (const htref& c : clauses)
			same.push_back(tau::geth(put(c->get(), from, to)));
		return same;
	}

	/// @brief Puts @p clauses after the updates before them. One that repeats
	/// the last says nothing new.
	/// @return Whether they were added.
	bool add(const htrefs& clauses) {
		auto same = [](const htrefs& u, const htrefs& v) {
			return std::ranges::equal(u, v,
				[](const htref& a, const htref& b) {
					return tau::subtree_equals(a->get(),
						b->get()); });
		};
		if (!updates.empty() && same(clauses, updates.back()))
			return false;
		for (const htref& c : clauses)
			for (tref v : tau::get(c->get()).select_top(
				is_child<node, tau::io_var>))
			{
				const std::string& name = get_var_name<node>(v);
				if (io_var_direction<node>(tau::trim(v)) != 2)
					inputs_read.insert(name);
				else if (get_io_var_shift<node>(v) != 0)
					outputs_read.insert(name);
				else if (std::ranges::none_of(outputs,
					[&](const htref& o) {
						return name_of(o->get()) == name; }))
					outputs.push_back(tau::geth(
						tau::get(tau::bf, v)));
			}
		updates.push_back(named(clauses));
		// Two updates of one output that take turns: A, B, A, B leaves what
		// B, A, B does, whatever was before.
		if (const size_t n = updates.size(); outputs.size() == 1 && n > 3
			&& same(updates[n - 4], updates[n - 2])
			&& same(updates[n - 3], updates[n - 1]))
				updates.erase(updates.end() - 4);
		return true;
	}

	/// @brief The always body the updates stand for.
	tref body() const {
		trefs asks, outs;
		for (const htrefs& u : updates) asks.push_back(all_of(u));
		for (const htref& o : outputs) outs.push_back(o->get());
		return written_out(asks, outs);
	}

	/**
	 * @brief The answers left by @p asks, oldest first, as one formula.
	 *
	 * With T the answers left so far and U the next update, the answers y are
	 *
	 *     U(y) && ex x (T(x) && !(ex r, z (T(r) && U(z) && less)))
	 *
	 * where x and y, and r and z, agree on every output U does not speak of,
	 * and `less` says that r and z differ in fewer outputs than x and y do. The
	 * formula is shared: it has a bounded number of nodes for each update,
	 * and its text can double with each (definitions()).
	 * @param outs The outputs as @p asks name them.
	 */
	static tref written_out(const trefs& asks, const trefs& outs) {
		const size_t m = outs.size();
		// a name of its own for each update, the outer ones the larger
		auto bound = [&](size_t j, size_t copy, size_t i) {
			return tau::get(tau::bf, build_variable<node>(
				std::to_string((3 * j + copy) * m + i + 1),
				tau::get(outs[i]).get_ba_type()));
		};
		std::map<std::pair<size_t, trefs>, tref> done;
		std::function<tref(size_t, const trefs&)> left =
			[&](size_t j, const trefs& y) -> tref
		{
			if (j == 0) return put(asks[0], outs, y);
			const std::vector<size_t> about = spoken(asks[j], outs);
			if (about.empty()) return left(j - 1, y);
			if (auto it = done.find({ j, y }); it != done.end())
				return it->second;
			trefs x = y, r, z, vs, ws;
			for (size_t i = 0; i < m; ++i)
				r.push_back(bound(j, 0, i));
			z = r;
			ws = r;
			for (size_t i : about) {
				x[i] = bound(j, 2, i);
				vs.push_back(x[i]);
				z[i] = bound(j, 1, i);
				ws.push_back(z[i]);
			}
			tref within = tau::_T(), fewer = tau::_F();
			for (size_t i : about) {
				const tref kept = tau::build_bf_eq(z[i], r[i]),
					changed = tau::build_bf_neq(y[i], x[i]);
				within = tau::build_wff_and(within,
					tau::build_wff_or(kept, changed));
				fewer = tau::build_wff_or(fewer,
					tau::build_wff_and(kept, changed));
			}
			const tref less = some(ws, tau::build_wff_and(
				tau::build_wff_and(left(j - 1, r), put(asks[j], outs, z)),
				tau::build_wff_and(within, fewer)));
			const tref fm = tau::build_wff_and(put(asks[j], outs, y),
				some(vs, tau::build_wff_and(left(j - 1, x),
					tau::build_wff_neg(less))));
			done.emplace(std::pair{ j, y }, fm);
			return fm;
		};
		return asks.empty() ? tau::_T() : left(asks.size() - 1, outs);
	}

	/**
	 * @brief The updates as definitions, one or two for each, each speaking of
	 * the one before: text that grows by what an update says.
	 * @param[in,out] n The number of the last definition written.
	 * @param[out] last The call of the last one with the outputs of the step.
	 * @param back Whether the specification printed reads an earlier step. A
	 * definition that reads a stream by itself cannot be read back there, so
	 * each stream value is an argument.
	 */
	result<std::string> definitions(size_t& n, std::string& last,
		bool back) const
	{
		result<std::string> r;
		const size_t m = outputs.size();
		std::vector<std::string> names, types;
		trefs outs;
		for (const htref& o : outputs) {
			const size_t type = tau::get(o->get()).get_ba_type();
			TAU_TRY(std::string type_name, get_ba_type_name<node>(type));
			names.push_back(name_of(o->get()));
			// `:bv[2]`
			types.push_back(type_name);
			outs.push_back(o->get());
		}
		// the names of the values compared with, none that of an output
		auto fresh = [&](std::string letter, size_t count) {
			while (std::ranges::any_of(names, [&](const std::string& s) {
				return s.starts_with(letter); })) letter += letter[0];
			std::vector<std::string> vs;
			for (size_t i = 0; i < count; ++i)
				vs.push_back(letter + std::to_string(i + 1));
			return vs;
		};
		const auto xs = fresh("x", m), ys = fresh("y", m),
			zs = fresh("z", m);
		// the values read, in the order the updates name them
		trefs reads;
		if (back) for (const htrefs& u : updates)
			for (const htref& c : u)
				for (tref v : tau::get(c->get()).select_top(
					is_child<node, tau::io_var>))
				{
					if (is_io_initial<node>(v)) continue;
					const tref read = tau::get(tau::bf, v);
					auto same = [&](tref e) {
						return tau::subtree_equals(e, read); };
					if (std::ranges::none_of(outs, same)
						&& std::ranges::none_of(reads, same))
							reads.push_back(read);
				}
		const auto ps = fresh("p", reads.size());
		trefs from = outs, reads_as;
		std::string parameters, passed, values;
		for (size_t i = 0; i < reads.size(); ++i) {
			const size_t type = tau::get(reads[i]).get_ba_type();
			TAU_TRY(std::string type_name, get_ba_type_name<node>(type));
			parameters += ", " + ps[i] + type_name;
			passed += ", " + ps[i];
			values += ", " + TAU_TO_STR(reads[i]);
			from.push_back(reads[i]);
			reads_as.push_back(tau::get(tau::bf,
				build_variable<node>(ps[i], type)));
		}
		auto list = [](const std::vector<std::string>& vs,
			const std::vector<std::string>& ts)
		{
			std::string s;
			for (size_t i = 0; i < vs.size(); ++i)
				s += (i ? ", " : "") + vs[i]
					+ (ts.empty() ? "" : ts[i]);
			return s;
		};
		auto call = [&](const std::string& name,
			const std::vector<std::string>& vs) {
				return name + "(" + list(vs, {}) + passed + ")"; };
		std::string text, before;
		for (const htrefs& u : updates) {
			const tref asks = all_of(u);
			const std::vector<size_t> about = spoken(asks, outs);
			if (about.empty()) continue;
			const std::string k = std::to_string(++n), rule = "r" + k,
				head = "(" + list(names, types) + parameters + ") := ";
			auto said = [&](const std::vector<std::string>& vs) {
				trefs to;
				for (size_t i = 0; i < m; ++i)
					to.push_back(tau::get(tau::bf,
						build_variable<node>(vs[i],
							tau::get(outs[i]).get_ba_type())));
				to.insert(to.end(), reads_as.begin(), reads_as.end());
				return "(" + TAU_TO_STR(put(asks, from, to)) + ")";
			};
			if (before.empty())
				text += rule + head + said(names) + ". ";
			else if (about.size() == 1) {
				const size_t i = about.front();
				auto other = names;
				other[i] = xs[i];
				text += rule + head + said(names) + " && ("
					+ call(before, names) + " || !(ex "
					+ list(ys, types) + " (" + call(before, ys)
					+ " && " + said(ys) + "))"
					+ (m == 1 ? "" : " && (ex " + xs[i] + types[i]
						+ " " + call(before, other) + ")")
					+ "). ";
			} else {
				const std::string update = "u" + k;
				auto x = names, z = ys;
				std::vector<std::string> vs, vt, ws = ys, wt = types;
				std::string within, fewer;
				for (size_t i : about) {
					x[i] = xs[i];
					vs.push_back(xs[i]);
					vt.push_back(types[i]);
					z[i] = zs[i];
					ws.push_back(zs[i]);
					wt.push_back(types[i]);
					const std::string kept = zs[i] + " = " + ys[i],
						changed = names[i] + " != " + xs[i];
					within += " && (" + kept + " || " + changed + ")";
					fewer += (fewer.empty() ? "" : " || ")
						+ kept + " && " + changed;
				}
				text += update + head + said(names) + ". "
					+ rule + head + call(update, names)
					+ " && (ex " + list(vs, vt) + " ("
					+ call(before, x) + " && !(ex "
					+ list(ws, wt) + " (" + call(before, ys)
					+ " && " + call(update, z) + within + " && ("
					+ fewer + "))))). ";
			}
			before = rule;
		}
		std::vector<std::string> now;
		for (const htref& o : outputs) now.push_back(TAU_TO_STR(o->get()));
		last = before.empty() ? "T"
			: before + "(" + list(now, {}) + values + ")";
		return r.with_value(std::move(text));
	}

	/// @brief That all the updates together leave the output @p name two values:
	/// satisfiable where a program that keeps them all has a choice of it.
	tref two_values(const std::string& name) const {
		trefs asks, outs, others;
		for (const htrefs& u : updates) asks.push_back(all_of(u));
		tref differ = tau::_F();
		for (size_t i = 0; i < outputs.size(); ++i) {
			outs.push_back(outputs[i]->get());
			others.push_back(tau::get(tau::bf, build_variable<node>(
				std::to_string(i + 1),
				tau::get(outs[i]).get_ba_type())));
			if (name_of(outs[i]) == name)
				differ = tau::build_bf_neq(outs[i], others[i]);
		}
		if (asks.empty()) return tau::_T();
		const tref all = asks.size() == 1 ? asks.front()
			: tau::build_wff_and(asks);
		return tau::build_wff_and(all, some(others,
			tau::build_wff_and(put(all, outs, others), differ)));
	}

	/// @brief How many steps back the updates read.
	int_t look_back() const {
		int_t back = 0;
		for (const htrefs& u : updates)
			for (const htref& c : u)
				back = std::max(back, get_max_shift<node>(
					tau::get(c->get()).select_top(
						is_child<node, tau::io_var>)));
		return back;
	}

	/// @brief Whether @p fm reads a step before the one it is asked at.
	static bool looks_back(tref fm) {
		return tau::get(fm).find_top([](tref n) {
			return is_child<node, tau::io_var>(n)
				&& !is_io_initial<node>(n)
				&& get_io_var_shift<node>(n) != 0; }) != nullptr;
	}

	/// @brief The positions of the outputs @p outs that @p fm names.
	static std::vector<size_t> spoken(tref fm, const trefs& outs) {
		std::vector<size_t> about;
		for (size_t i = 0; i < outs.size(); ++i)
			if (tau::get(fm).find_top([&](tref n) {
				return tau::subtree_equals(n, outs[i]); }))
					about.push_back(i);
		return about;
	}

	/// @brief @p fm with @p to in place of the outputs @p outs.
	static tref put(tref fm, const trefs& outs, const trefs& to) {
		subtree_map<node, tref> values;
		for (size_t i = 0; i < outs.size(); ++i)
			if (!tau::subtree_equals(outs[i], to[i]))
				values.emplace(outs[i], to[i]);
		return values.empty() ? fm : rewriter::replace<node>(fm, values);
	}

	/// @brief `ex vs fm`, the names of @p vs as they are.
	static tref some(const trefs& vs, tref fm) {
		for (tref v : vs) fm = build_wff_ex<node>(tau::trim(v), fm, false);
		return fm;
	}

	static tref all_of(const htrefs& clauses) {
		trefs cs;
		for (const htref& c : clauses) cs.push_back(c->get());
		return cs.empty() ? tau::_T() : cs.size() == 1 ? cs.front()
			: tau::build_wff_and(cs);
	}
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__OUTPUT_CHOICES_H__
