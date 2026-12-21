// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md
#ifndef IDNI_TAU_FUNCTIONAL_BV_SYNTAX_H
#define IDNI_TAU_FUNCTIONAL_BV_SYNTAX_H

#include "functional_bv.h"

#ifdef TAU_PACK_HAS_BA_BV
namespace idni::tau_lang::functional_bv_detail {

// A narrow prefix of the command grammar. Require a complete, explicitly typed
// run or file declaration. Leave incomplete lines and other syntax to Tau.
template <NodeType N>
struct command_reader {
	using T = tree<N>;
	using tag = typename N::type;
	std::string_view text;
	size_t pos = 0, type = 0, budget = 4 * node_limit;
	unsigned width = 0;
	std::map<std::string, tref> leaves;
	bool take(std::string_view token) {
		while (pos < text.size() && (text[pos] == ' ' || text[pos] == '\t')) ++pos;
		if (text.substr(pos, token.size()) != token) return false;
		pos += token.size();
		return true;
	}
	std::string_view digits(bool hex = false) {
		size_t start = pos;
		while (pos < text.size()) {
			char c = text[pos];
			if (!(c >= '0' && c <= '9') &&
				!(hex && ((c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')))) break;
			++pos;
		}
		return text.substr(start, pos-start);
	}
	bool suffix() {
		if (!take(":bv[")) return false;
		auto bits = digits();
		if (bits.empty() || bits.size() > 3 || bits.front() == '0' || !take("]")) return false;
		unsigned w = 0;
		for (char c : bits) w = w*10 + static_cast<unsigned>(c-'0');
		if (w > 256 || (width && width != w)) return false;
		if (!width) {
			width = w;
			type = get_ba_type_id<N>(bv_type<N>(width));
		}
		return type != 0;
	}
	tref atom(unsigned depth) {
		if (depth > depth_limit || !budget) return nullptr;
		--budget;
		if (take("(")) {
			tref a = formula(depth+1);
			return a && take(")") ? a : nullptr;
		}
		if (take("min(")) {
			tref a = formula(depth+1);
			if (!a || !take(",")) return nullptr;
			tref b = formula(depth+1);
			return b && take(")") ? binary(T::bf_min, a, b) : nullptr;
		}
		if (take("{")) {
			if (!take("#x")) return nullptr;
			auto hex = digits(true);
			if (hex.empty() || !take("}") || !suffix() || hex.size()*4 != width) return nullptr;
			auto key = "#" + std::string(hex);
			if (auto it = leaves.find(key); it != leaves.end()) return it->second;
			auto v = cvc5_term_manager.mkBitVector(width, std::string(hex), 16);
			return leaves[key] = T::get_typed(T::bf, T::get_ba_constant(v, type), type);
		}
		if (pos == text.size() || (text[pos] != 'i' && text[pos] != 'o')) return nullptr;
		char dir = text[pos++];
		auto number = digits();
		if (number.empty() || number.size() > 4 || number.front() == '0'
			|| text.substr(pos, 3) != "[t]") return nullptr;
		// The stream name and its offset are adjacent in io_var.
		pos += 3;
		if (!suffix()) return nullptr;
		std::string key = dir + std::string(number);
		if (auto it = leaves.find(key); it != leaves.end()) return it->second;
		auto name = build_var_name<N>(key);
		auto time = T::get(T::variable, build_var_name<N>("t"));
		auto io = T::get(T::io_var, name, T::get(T::offset, time));
		return leaves[key] = T::get_typed(T::bf, T::get_typed(T::variable, io, type), type);
	}
	tref binary(tag kind, tref a, tref b) const {
		if (!a || !b) return nullptr;
		const bool logic = kind == T::wff_imply || kind == T::wff_and || kind == T::wff_or;
		const auto expected = logic ? T::wff : T::bf;
		if (!T::get(a).is(expected) || !T::get(b).is(expected)) return nullptr;
		if (logic) return T::get(T::wff, T::get(kind, a, b));
		const bool term = kind == T::bf_add || kind == T::bf_sub ||
			kind == T::bf_mul || kind == T::bf_div || kind == T::bf_min;
		auto value = T::get_typed(kind, a, b, type);
		return term ? T::get_typed(T::bf, value, type) : T::get(T::wff, value);
	}
	tref product(unsigned depth) {
		auto a = atom(depth);
		if (a && take("*")) return binary(T::bf_mul, a, atom(depth));
		if (a && take("/")) return binary(T::bf_div, a, atom(depth));
		return a;
	}
	tref sum(unsigned depth) {
		auto a = product(depth);
		while (a) {
			if (take("+")) a = binary(T::bf_add, a, product(depth));
			else if (text.substr(pos,2) != "->" && take("-"))
				a = binary(T::bf_sub, a, product(depth));
			else break;
		}
		return a;
	}
	tref comparison(unsigned depth) {
		if (depth > depth_limit) return nullptr;
		if (take("!")) {
			if (text.substr(pos,1) != "(" && text.substr(pos,1) != "!") return nullptr;
			auto arg = text[pos] == '!' ? comparison(depth+1) : atom(depth+1);
			return arg && T::get(arg).is(T::wff) ? T::get(T::wff, T::get(T::wff_neg, arg)) : nullptr;
		}
		auto a = sum(depth);
		if (!a) return nullptr;
		for (auto [s, kind] : {std::pair{"!=",T::bf_neq},{"<=",T::bf_lteq},
			{">=",T::bf_gteq},{"=",T::bf_eq},{"<",T::bf_lt},{">",T::bf_gt}})
			if (take(s)) return binary(kind, a, sum(depth));
		return a;
	}
	tref formula(unsigned depth) {
		auto a = comparison(depth);
		if (!a) return nullptr;
		if (take("->")) return binary(T::wff_imply, a, comparison(depth));
		for (auto [s, kind] : {std::pair{"&&",T::wff_and},{"||",T::wff_or}}) {
			if (!take(s)) continue;
			std::vector<tref> args{a};
			do {
				if (args.size() > stream_limit) return nullptr;
				if (auto right = comparison(depth)) args.push_back(right);
				else return nullptr;
			} while (take(s));
			a = args.back();
			for (size_t i = args.size()-1; i > 0; --i)
				a = binary(kind, args[i-1], a);
			break;
		}
		return a;
	}
	tref declaration() {
		if (text.empty() || (text[0] != 'i' && text[0] != 'o') || text.size() > 4096) return nullptr;
		bool in = text[0] == 'i';
		pos = 1;
		auto id = digits();
		if (id.empty() || id.size() > 4 || id.front() == '0' || !take(": bv[")) return nullptr;
		auto bits = digits();
		if (bits.empty() || bits.size() > 3 || bits.front() == '0') return nullptr;
		unsigned w = 0;
		for (char c : bits) w = w*10 + static_cast<unsigned>(c-'0');
		if (w > 256 || !take(in ? "] := in file(\"" : "] := out file(\"")) return nullptr;
		size_t start = pos;
		while (pos < text.size()) {
			auto c = text[pos];
			if (!(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') && !(c >= '0' && c <= '9')
				&& c != '_' && c != '.' && c != '/' && c != '-') break;
			++pos;
		}
		if (pos == start || text.substr(pos) != "\")") return nullptr;
		auto filename = T::get(T::file_name, std::string(text.substr(start, pos-start)));
		auto stream = T::get(T::stream, T::get(T::q_file_name, filename));
		auto name = build_var_name<N>(std::string(text.substr(0, id.size()+1)));
		auto typed = bv_type<N>(w);
		type = get_ba_type_id<N>(typed);
		auto def = T::get(in ? T::input_def : T::output_def, {name, typed, stream});
		auto cmd = T::get(in ? T::def_input_cmd : T::def_output_cmd, def);
		return T::get(T::cli, T::get(T::cli_command, cmd));
	}
	// A file definition also registers a binding in the REPL session.
	// Leave redeclarations and nontrivial typing to the ordinary parser.
	tref bind(tref line) {
		auto& defs = definitions<N>::instance();
		auto& ctx = *defs.get_io_context();
		if (!ctx.adt_streams.empty() || !ctx.input_remaps.empty()
			|| !ctx.output_remaps.empty()) return nullptr;
		auto& command = T::get(line)[0][0];
		if (command.is(T::run_cmd)) {
			size_t count = 0;
			for (const auto& [name, var] : leaves) {
				if (name.front() == '#') continue;
				auto key = canonize<N>(var);
				if (!key || ctx.type_of(var) != type
					|| !(name.front() == 'i' ? ctx.inputs : ctx.outputs).contains(key))
					return nullptr;
				++count;
			}
			return count == ctx.inputs.size()+ctx.outputs.size() ? line : nullptr;
		}
		const auto& def = command[0];
		const auto name = def[0].get_string();
		const auto file = def[2][0][0].get_string();
		auto key = build_canonized_io_var<N>(name);
		if (ctx.type_of(key) || ctx.inputs.contains(key) || ctx.outputs.contains(key))
			return nullptr;
		use_hooks_guard<N> no_folding(false);
		report rep;
		auto types = infer_ba_types<N>(line, defs.get_global_scope(), defs.get_definition_heads(),
			{.use_defaults = false, .diagnostics = &rep});
		if (!types.first || types.first != line || rep.has_error()) return nullptr;
		if (command.is(T::def_input_cmd)) ctx.add_input_file(name, type, file);
		else ctx.add_output_file(name, type, file);
		*defs.get_global_scope() = std::move(types.second);
		return line;
	}
	tref read() {
		if (!text.starts_with("r (")) return declaration();
		if (text.size() > 262144) return nullptr;
		pos = 2;
		use_hooks_guard<N> no_folding(false);
		auto main = atom(0);
		if (!main || !T::get(main).is(T::wff) || !take("") || pos != text.size()) return nullptr;
		return T::get(T::cli, T::get(T::cli_command,
			T::get(T::run_cmd, T::get(T::run_sym), T::get(T::spec, T::get(T::main, main)))));
	}
};
} // namespace idni::tau_lang::functional_bv_detail
#endif
#endif
