// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file sbf_codegen.tmpl.h
 * @brief The concrete constant sbf contributes to generated C++.
 *
 * Included from sbf_descriptor.tmpl.h and nowhere else. sbf owns no
 * codegen_witness -- every sbf atom lands on witness_template, solved at
 * runtime -- so this file supplies codegen_constant_expr alone: rebuilding a
 * ground sbf constant's BDD as a self-contained C++ expression rather than
 * ever round-tripping it through sbf's own parser at artifact startup.
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__SBF__SBF_CODEGEN_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__SBF__SBF_CODEGEN_TMPL_H__

#include <algorithm>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "boolean_algebras/sbf/sbf_ba.h"

namespace idni::tau_lang {

// One DNF literal, named rather than numbered: the artifact's BDD tables
// start empty, so a variable's numeric id in *this* process's var_dict is
// never portable across processes -- only its name is. The emitted call
// interns the name through the artifact's own var_dict at startup and builds
// the literal from it, mirroring sbf_eval_node's `type::variable` case
// (sbf_ba.tmpl.h) rather than baking the id this process happened to assign.
inline std::string sbf_literal_expr(const std::string& name, bool negated) {
	std::ostringstream ss;
	ss << "::idni::tau_lang::bdd_handle<::idni::tau_lang::Bool>::bit("
	   << (negated ? "false" : "true")
	   << ", static_cast<::idni::tau_lang::uint_t>("
	      "::idni::tau_lang::var_dict(std::string(\"" << name << "\"))))";
	return ss.str();
}

// A self-contained C++ expression of type sbf_ba rebuilding @p v. A constant
// of at most bdd_print_dnf_clauses DNF clauses is a disjunction of
// conjunctions of named literals, combined with the BDD's own &/| exactly as
// sbf_eval_node combines a parsed conjunction/disjunction; clause and literal
// order are sorted by variable name, so the text does not depend on the
// numeric ids this process assigned, though the clauses themselves are the
// paths of the BDD and follow its variable order. A larger constant is a
// table of its BDD's nodes, children first, each `x & high | x' & low`: its
// size follows the BDD's, where the DNF of the parity of n variables has
// 2^(n-1) clauses. Errors when a variable id has no name in var_dict.
template <NodeType node>
inline result<std::string> sbf_value_expr(const sbf_ba& v) {
	result<std::string> r;
	if (v->is_zero())
		return r.with_value("::idni::tau_lang::bdd_handle<::idni::tau_lang::Bool>::hfalse");
	if (v->is_one())
		return r.with_value("::idni::tau_lang::bdd_handle<::idni::tau_lang::Bool>::htrue");
	if (v->dnf_clauses(bdd_print_dnf_clauses + 1) > bdd_print_dnf_clauses) {
		auto entry = [](long id) {
			if (id == -1) return std::string("h::hfalse");
			if (id == -2) return std::string("h::htrue");
			return "n[" + std::to_string(id) + "]";
		};
		std::ostringstream table;
		result<std::string> unnamed;
		const long root = v->number_nodes(
			[&](uint_t var, long high, long low) {
				auto name = var_dict(static_cast<sym_t>(var));
				if (!name.has_value()) {
					if (!unnamed.has_error())
						unnamed.merge(std::move(name));
					return;
				}
				table << "\t\t\t\tn.push_back(("
					<< sbf_literal_expr(name.value(), false) << " & "
					<< entry(high) << ") | ("
					<< sbf_literal_expr(name.value(), true) << " & "
					<< entry(low) << "));\n";
			});
		if (unnamed.has_error()) return unnamed;
		std::ostringstream ss;
		ss << "[]() -> ::idni::tau_lang::sbf_ba {\n"
		   << "\t\t\t\tusing h = ::idni::tau_lang::bdd_handle<"
		      "::idni::tau_lang::Bool>;\n"
		   << "\t\t\t\tstd::vector<::idni::tau_lang::sbf_ba> n;\n"
		   << table.str()
		   << "\t\t\t\treturn " << entry(root) << ";\n"
		   << "\t\t\t}()";
		return r.with_value(ss.str());
	}
	std::vector<std::pair<std::string, std::string>> clauses; // sort key, expr
	for (const auto& clause : v->dnf()) {
		std::vector<std::pair<std::string, bool>> lits; // name, negated
		for (int_t lit : clause.second) {
			TAU_TRY(std::string name, var_dict(lit < 0 ? -lit : lit));
			lits.emplace_back(name, lit < 0);
		}
		std::sort(lits.begin(), lits.end());
		std::ostringstream expr, key;
		expr << "(";
		bool first = true;
		for (const auto& [name, negated] : lits) {
			if (!first) expr << " & "; else first = false;
			expr << sbf_literal_expr(name, negated);
			key << (negated ? "!" : "") << name << ",";
		}
		expr << ")";
		clauses.emplace_back(key.str(), expr.str());
	}
	std::sort(clauses.begin(), clauses.end());
	std::ostringstream ss;
	ss << "(";
	bool first = true;
	for (const auto& [key, expr] : clauses) {
		if (!first) ss << " | "; else first = false;
		ss << expr;
	}
	ss << ")";
	return r.with_value(ss.str());
}

// A self-contained C++ expression of type tref: an IIFE that rebuilds the
// exact sbf BDD via sbf_value_expr and registers it through the BA's own
// constant pool, mirroring qlt_witness_expr / bv_witness_expr. Carries the
// error of sbf_value_expr.
template <NodeType node>
inline result<std::string> sbf_constant_expr(const sbf_ba& v) {
	result<std::string> r;
	TAU_TRY(std::string value_expr, sbf_value_expr<node>(v));
	std::ostringstream ss;
	ss << "[]() -> ::idni::tref {\n"
	   << "\t\t\t\tusing node_t = ::idni::tau_lang::tau_pack::node_t;\n"
	   << "\t\t\t\t::idni::tau_lang::sbf_ba v = "
	   << value_expr << ";\n"
	   << "\t\t\t\t::idni::tau_lang::tree<node_t>::constant c = v;\n"
	   << "\t\t\t\t::idni::tref witness_raw = "
	   << "::idni::tau_lang::ba_constants<node_t>::get(c, "
	   << "::idni::tau_lang::ba_descriptor<::idni::tau_lang::sbf_ba, node_t>"
	   << "::type_tree());\n"
	   << "\t\t\t\treturn ::idni::tau_lang::tree<node_t>::get("
	   << "::idni::tau_lang::tree<node_t>::bf, witness_raw);\n"
	   << "\t\t\t}()";
	return r.with_value(ss.str());
}

// The codegen_constant_expr capability: @p cst is already a trimmed, known
// sbf BDD value, so this only extracts and spells it. Returns nullopt when
// @p cst is not a BA constant, and the error of sbf_constant_expr.
template <NodeType node>
static result<std::optional<std::string>> sbf_codegen_constant_expr(tref cst) {
	using tau = tree<node>;
	result<std::optional<std::string>> r;
	if (!tau::get(cst).is_ba_constant()) return r.with_value(std::nullopt);
	TAU_TRY(std::string expr, sbf_constant_expr<node>(
		std::get<sbf_ba>(tau::get(cst).get_ba_constant())));
	return r.with_value(std::move(expr));
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__SBF__SBF_CODEGEN_TMPL_H__
