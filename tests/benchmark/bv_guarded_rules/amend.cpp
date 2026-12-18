// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md
#include "tau.h"
#include "tau_pack.h"
#include "boolean_algebras/bv/bv_guarded_rules.h"
#include <bitset>
#include <charconv>
#include <chrono>
#include <iostream>

using namespace idni;
using namespace idni::tau_lang;
using N = tau_pack::node_t;
using T = tree<N>;
using plan = bv_guarded_rules;
using timer = std::chrono::steady_clock;

static htref parse(const std::string& text) {
	auto r = api<N>::get_spec_as_written(text);
	r.print_pending();
	return r.has_value() ? T::geth(r.value()) : htref{};
}

// Control for a host already retaining the parsed modules and able to
// build a single joint tree without reapplying simplification hooks.
static std::optional<plan> compose(const trefs& roots) {
	use_hooks_guard<N> guard(false);
	trefs level;
	for (auto spec : roots) level.push_back(T::get(spec)[0][0][0].first());
	while (level.size() > 1) {
		trefs next;
		for (size_t i = 0; i < level.size(); i += 2)
			next.push_back(i+1 == level.size() ? level[i] : T::get(T::wff,
				T::get(T::wff_and, level[i], level[i+1])));
		level = std::move(next);
	}
	auto w = T::get(T::wff, T::get(T::wff_always, level.front()));
	return plan::compile<N>(T::get(T::spec, T::get(T::main, w)));
}

int main(int argc, char** argv) {
	if (argc != 3) return 2;
	std::string mode = argv[1], count = argv[2];
	size_t n = 0;
	auto [end, ec] = std::from_chars(count.data(), count.data()+count.size(), n);
	if (ec != std::errc{} || end != count.data()+count.size() || !n || n > 512
		|| (mode != "text" && mode != "compose" && mode != "modules")) return 2;
	auto init = tau_init<N>();
	init.print_pending();
	if (!init.has_value()) return 3;
	size_t changed = n/2;
	auto fee = [&](size_t i, bool edit) { return i+1 + (edit && i == changed ? n : 0); };
	auto clause = [&](size_t i, bool edit) {
		return "((i1[t]:bv[24] >= {" + std::to_string(4*i) + "}:bv[24] && "
			"i1[t]:bv[24] < {" + std::to_string(4*i+3) + "}:bv[24]) -> "
			"o1[t]:bv[24] = {" + std::to_string(fee(i, edit)) + "}:bv[24])";
	};
	htrefs pinned(n);
	for (bool edit : {false, true}) {
		auto start = timer::now();
		std::optional<plan> p;
		if (mode == "text") {
			std::string source = "always (";
			for (size_t i = 0; i < n; ++i) {
				if (i) source += " && ";
				source += clause(i, edit);
			}
			auto root = parse(source + ").");
			if (!root) return 4;
			p = plan::compile<N>(root->get());
		} else {
			trefs roots;
			for (size_t i = 0; i < n; ++i) {
				if (!edit || i == changed) pinned[i] = parse("always " + clause(i, edit) + ".");
				if (!pinned[i]) return 4;
				roots.push_back(pinned[i]->get());
			}
			p = mode == "modules" ? plan::compile_conjunction<N>(roots) : compose(roots);
		}
		if (!p || p->disagreement()) return 5;
		auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(timer::now()-start);
		// Outside the admission clock, check every value and every gap.
		for (size_t v = 0; v <= 4*n; ++v) {
			auto result = p->evaluate({{"i1", std::bitset<24>(v).to_string()}});
			if (!result) return 6;
			if (v == 4*n || v%4 == 3) {
				if (!result->empty()) return 7;
			} else if (*result != plan::fields{{"o1", std::bitset<24>(fee(v/4, edit)).to_string()}})
				return 8;
		}
		std::cout << (edit ? "edit " : "load ") << ns.count() << std::endl;
	}
}
