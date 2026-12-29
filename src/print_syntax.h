// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file print_syntax.h
 * @brief The sign and the binding level of each production, for the printers
 * and for a message that writes a formula.
 */

#ifndef __IDNI__TAU__PRINT_SYNTAX_H__
#define __IDNI__TAU__PRINT_SYNTAX_H__

#include <cstddef>
#include <string_view>

#include "tau_parser.generated.h"

namespace idni::tau_lang {

namespace print_syntax {

// The levels of wff and bf in parser/tau.tgf, loosest first. A production
// gives both the sign to write and the operands that can stand beside it.
enum class level : unsigned char {
	none, semantic_or, semantic_and, conditional, logical_quantifier,
	imply, reverse_imply, equiv, disjunction, exclusive, conjunction,
	temporal, prefix, comparison, universal, existential, shift, sum,
	product, nor_gate, xnor_gate, nand_gate, join, ring_sum, meet,
	cast, complement, delimited
};

struct production {
	level binding;
	std::string_view sign = {};

	constexpr bool term() const {
		return binding >= level::universal && binding < level::delimited;
	}
	constexpr bool quantifier() const {
		return binding == level::logical_quantifier
			|| binding == level::universal || binding == level::existential;
	}
};

constexpr production of(size_t nt) {
	using enum tau_parser::nonterminal;
	switch (nt) {
		case wff_sem_or:       return { level::semantic_or, " ||| " };
		case wff_sem_and:      return { level::semantic_and, " &&& " };
		case wff_conditional:  return { level::conditional };
		case wff_all:          return { level::logical_quantifier, "all " };
		case wff_ex:           return { level::logical_quantifier, "ex " };
		case wff_imply:        return { level::imply, " -> " };
		case wff_rimply:       return { level::reverse_imply, " <- " };
		case wff_equiv:        return { level::equiv, " <-> " };
		case wff_or:           return { level::disjunction, " || " };
		case wff_xor:          return { level::exclusive, " ^^ " };
		case wff_and:          return { level::conjunction, " && " };
		case wff_until:        return { level::temporal, " U " };
		case wff_release:      return { level::temporal, " R " };
		case wff_weak_until:   return { level::temporal, " W " };
		case wff_since:        return { level::temporal, " S " };
		case wff_trigger:      return { level::temporal, " T " };
		case wff_neg: case wff_semantic_neg:
		case wff_always: case wff_sometimes: return { level::prefix };
		case bf_interval:
		case ctn_lteq: case bf_lteq: return { level::comparison, " <= " };
		case ctn_eq:   case bf_eq:   return { level::comparison, " = " };
		case ctn_neq:  case bf_neq:  return { level::comparison, " != " };
		case bf_nlteq:         return { level::comparison, " !<= " };
		case ctn_gt:   case bf_gt:   return { level::comparison, " > " };
		case bf_ngt:           return { level::comparison, " !> " };
		case ctn_gteq: case bf_gteq: return { level::comparison, " >= " };
		case bf_ngteq:         return { level::comparison, " !>= " };
		case ctn_lt:   case bf_lt:   return { level::comparison, " < " };
		case bf_nlt:           return { level::comparison, " !< " };
		case bf_fall:          return { level::universal, "fall " };
		case bf_fex:           return { level::existential, "fex " };
		case bf_shl:           return { level::shift, "<<" };
		case bf_shr:           return { level::shift, ">>" };
		case bf_add:           return { level::sum, "+" };
		case bf_sub:           return { level::sum, "-" };
		case bf_mod:           return { level::product, "%" };
		case bf_mul:           return { level::product, "*" };
		case bf_div:           return { level::product, "/" };
		case bf_nor:           return { level::nor_gate, "!|" };
		case bf_xnor:          return { level::xnor_gate, "!^" };
		case bf_nand:          return { level::nand_gate, "!&" };
		case bf_or:            return { level::join, "|" };
		case bf_xor:           return { level::ring_sum, "^" };
		case bf_and:           return { level::meet };
		case bf_cast:          return { level::cast };
		case bf_minus:         return { level::cast, "-" };
		case bf_neg:           return { level::complement };
		case rec_relation: case ref_args: case bf_min: case bf_max:
		case bf_float_op: case bf_float_test: return { level::delimited };
		default: return { level::none };
	}
}

} // namespace print_syntax

} // namespace idni::tau_lang

#endif // __IDNI__TAU__PRINT_SYNTAX_H__
