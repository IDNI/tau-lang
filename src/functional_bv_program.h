// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md
#ifndef IDNI_TAU_FUNCTIONAL_BV_PROGRAM_H
#define IDNI_TAU_FUNCTIONAL_BV_PROGRAM_H

#include <algorithm>
#include <bitset>
#include <cstdint>
#include <gmpxx.h>
#include <map>
#include <set>
#include <vector>

namespace idni::tau_lang::functional_bv_detail {

using word = mpz_class;
using index = std::uint32_t;
constexpr size_t stream_limit = 128;
constexpr index node_limit = 16384;
constexpr unsigned depth_limit = 256;
using defined = std::bitset<stream_limit>;
enum class op { invalid, input, output, literal, add, sub, mul, div, min,
	eq, ne, lt, le, gt, ge, neg, both, either, imply };
struct expr {
	op kind;
	index a = 0, b = 0;
	defined reads{};
	word value{};
};
struct action {
	enum kind { guard, assign, floor, ceil, root } how;
	index to, arg, divisor = 0;
};

// Compilation keeps only integer slots. A row owns its cache, including
// scratch values produced while checking the original relation.
struct program {
	std::vector<expr> nodes{expr{op::invalid}};
	std::vector<action> code;
	word mask;
	index root = 0;
	struct frame {
		const program& p;
		std::vector<word> values;
		std::vector<bool> ready;

		explicit frame(const program& plan)
			: p(plan), values(p.nodes.size()), ready(p.nodes.size()) {}

		const word& eval(index id) {
			const auto& e = p.nodes[id];
			auto& v = values[id];
			if (e.kind == op::literal) return e.value;
			if (e.kind == op::input || e.kind == op::output || ready[id]) return v;
			const auto& a = eval(e.a);
			ready[id] = true;
			if (e.kind == op::neg) { v = a == 0; return v; }
			const auto& b = eval(e.b);
			switch (e.kind) {
				case op::add: v = (a + b) & p.mask; break;
				case op::sub: v = (a - b) & p.mask; break;
				case op::mul: v = (a * b) & p.mask; break;
				case op::div: if (b == 0) v = p.mask; else v = a / b; break;
				case op::min: v = std::min(a, b); break;
				case op::eq: v = a == b; break;
				case op::ne: v = a != b; break;
				case op::lt: v = a < b; break;
				case op::le: v = a <= b; break;
				case op::gt: v = a > b; break;
				case op::ge: v = a >= b; break;
				case op::both: v = a != 0 && b != 0; break;
				case op::either: v = a != 0 || b != 0; break;
				case op::imply: v = a == 0 || b != 0; break;
				default: break;
			}
			return v;
		}

		bool run() {
			size_t pc = 0;
			while (pc < p.code.size()) {
				const auto& i = p.code[pc++];
				const auto& a = eval(i.arg);
				if (i.how == action::guard) {
					if (a == 0) pc = i.to;
					continue;
				}
				auto& v = values[i.to];
				if (i.how == action::assign) v = a;
				else if (i.how == action::root)
					mpz_sqrt(v.get_mpz_t(), a.get_mpz_t());
				else {
					const auto& d = eval(i.divisor);
					if (d == 0) return false;
					if (i.how == action::floor) v = a / d;
					else v = (a + d - 1) / d;
				}
				if (v < 0 || v > p.mask) return false;
			}
			std::fill(ready.begin(), ready.end(), false);
			return eval(p.root) != 0;
		}
	};
};

// A branch contributes only positive conjuncts. Unknown facts cannot
// justify a quotient. Unsigned arithmetic still wraps outside the bounds.
struct facts {
	std::map<index, word> ceilings;
	std::set<std::pair<index, index>> le;
	std::set<index> positive;
};
struct compiler {
	program& p;
	size_t fuel = 4 * node_limit;
	const expr& at(index i) const { return p.nodes[i]; }
	bool literal(index i) const { return at(i).kind == op::literal; }
	bool next(index i, index x) const {
		const auto& e = at(i);
		return e.kind == op::add && e.a == x && literal(e.b) && at(e.b).value == 1;
	}
	bool write(index x, defined& seen) const {
		if (at(x).kind != op::output || seen[at(x).a]) return false;
		seen.set(at(x).a);
		return true;
	}
	bool known(index i, const defined& seen) const {
		return (at(i).reads & ~seen).none();
	}
	bool spend() { if (!fuel) return false; --fuel; return true; }
	bool assume(index i, facts& f) {
		if (!spend()) return false;
		const auto& e = at(i);
		if (e.kind == op::both) return assume(e.a, f) && assume(e.b, f);
		if (e.kind == op::le) {
			f.le.emplace(e.a, e.b);
			if (literal(e.b)) f.ceilings[e.a] = at(e.b).value;
		} else if ((e.kind == op::gt || e.kind == op::ne) &&
			literal(e.b) && at(e.b).value == 0) f.positive.insert(e.a);
		return true;
	}
	word upper(index i, const facts& f) {
		if (!spend()) return p.mask;
		const auto& e = at(i);
		if (literal(i)) return e.value;
		if (auto it = f.ceilings.find(i); it != f.ceilings.end()) return it->second;
		// Saturating to mask is a valid bound for a word, even on overflow.
		if (e.kind == op::add || e.kind == op::mul) {
			word u = upper(e.a, f), v = upper(e.b, f);
			if (e.kind == op::add) u += v;
			else u *= v;
			return std::min(u, p.mask);
		}
		if (e.kind == op::sub && f.le.contains({e.b, e.a})) return upper(e.a, f);
		return p.mask;
	}
	bool positive(index i, const facts& f) const {
		return f.positive.contains(i) || (literal(i) && at(i).value > 0);
	}
	bool part(index i, index total, const facts& f) {
		if (!spend()) return false;
		const auto& a = at(i); const auto& b = at(total);
		if (i == total || f.le.contains({i, total})) return true;
		if (literal(total) && upper(i, f) <= b.value) return true;
		if (a.kind == op::sub && a.a == total && f.le.contains({a.b, total})) return true;
		return b.kind == op::add && upper(b.a, f) + upper(b.b, f) <= p.mask
			&& (part(i, b.a, f) || part(i, b.b, f));
	}
	// Recognize three consecutive comparisons. The cap must include the
	// constructed result and preclude wrap for every candidate up to it.
	bool inverse(index i, index j, index k, defined& seen, const facts& f) {
		const auto& cap = at(i); const auto& lo = at(j); const auto& hi = at(k);
		if (cap.kind != op::le || lo.kind != op::le || hi.kind != op::lt) return false;
		index x = cap.a, c = cap.b;
		if (at(x).kind != op::output || !known(c, seen)) return false;
		word top = upper(c, f);
		const auto& l = at(lo.a); const auto& u = at(hi.b);
		if (l.kind == op::mul && l.a == x && lo.b == hi.a &&
			u.kind == op::mul && next(u.a, x)) {
			if (!known(lo.b, seen)) return false;
			if (l.b == x && u.b == u.a) {
				word end = (top+1)*(top+1);
				if (!literal(c) || end > p.mask || upper(lo.b, f) >= end) return false;
				p.code.push_back({action::root, x, lo.b});
			} else {
				index d = l.b;
				const auto& n = at(lo.b);
				if (u.b != d || !known(d, seen) || !positive(d, f) || top == p.mask
					|| (top+1)*upper(d, f) > p.mask || n.kind != op::mul
					|| n.a != c || !part(n.b, d, f)) return false;
				p.code.push_back({action::floor, x, lo.b, d});
			}
		} else {
			const auto& m = at(lo.b);
			if (m.kind != op::mul || m.a != x || hi.a != lo.b || u.kind != op::add
				|| u.a != lo.a || u.b != m.b || lo.a != c || !known(m.b, seen)
				|| !positive(m.b, f) || top*upper(m.b, f) > p.mask
				|| top+upper(m.b, f) > p.mask) return false;
			p.code.push_back({action::ceil, x, c, m.b});
		}
		return write(x, seen);
	}
	bool flatten(index i, std::vector<index>& seq) {
		if (!spend()) return false;
		const auto& e = at(i);
		if (e.kind == op::both) return flatten(e.a, seq) && flatten(e.b, seq);
		seq.push_back(i);
		return true;
	}
	bool arm(const expr& e, defined& seen, const facts& f) {
		auto site = p.code.size();
		p.code.push_back({action::guard, 0, e.a});
		if (!walk(e.b, seen, f)) return false;
		p.code[site].to = static_cast<index>(p.code.size());
		return true;
	}
	bool walk(index id, defined& seen, const facts& f) {
		std::vector<index> seq;
		if (!flatten(id, seq)) return false;
		for (size_t i = 0; i < seq.size(); ++i) {
			const auto& a = at(seq[i]);
			if (a.kind == op::eq) {
				if (!known(a.b, seen) || !write(a.a, seen)) return false;
				p.code.push_back({action::assign, a.a, a.b});
			} else if (a.kind == op::imply && i+1 < seq.size()) {
				const auto& b = at(seq[++i]);
				if (b.kind != op::imply || at(b.a).kind != op::neg
					|| at(b.a).a != a.a || !known(a.a, seen)) return false;
				auto yes = seen;
				auto branch = f;
				if (!assume(a.a, branch) || !arm(a, yes, branch)
					|| !arm(b, seen, f) || yes != seen) return false;
			} else if (i+2 < seq.size() && inverse(seq[i], seq[i+1], seq[i+2], seen, f))
				i += 2;
			else return false;
		}
		return fuel != 0;
	}
};

} // namespace idni::tau_lang::functional_bv_detail
#endif
