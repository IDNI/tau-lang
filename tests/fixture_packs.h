// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The engine over the small packs some suites use as fixtures, compiled once.
//
// A suite that names a pack of its own, such as tau_ba<bv, sbf_ba>, needs the
// whole engine over that pack: normalizer, solver, realizability and
// interpreter. Compiled in each such suite that took most of the time of the
// slowest ones. In a layered build (-DTAU_PACK_SHARDS=N) the entries of
// src/pack_instances.def that take their node as TAU_PACK_NODE are
// instantiated over each fixture pack in the units tests/CMakeLists.txt
// generates (tests/instantiate_fixture_pack.h); a suite includes this header
// after its other headers, with the packs it uses selected:
//
//   #define TAU_FIXTURE_TAU_BV_SBF    node<tau_ba<bv, sbf_ba>, bv, sbf_ba>
//   #define TAU_FIXTURE_TAU_SBF       node<tau_ba<sbf_ba>, sbf_ba>
//
// Outside a layered build it declares nothing and the suite compiles the
// engine itself.

#ifndef __IDNI__TAU__TESTS__FIXTURE_PACKS_H__
#define __IDNI__TAU__TESTS__FIXTURE_PACKS_H__

#include "tau_pack.h"

namespace idni::tau_lang {

#if defined(TAU_PACK_HAS_BA_BV) && defined(TAU_PACK_HAS_BA_SBF)
/// The fixture pack of the suites on tau_ba over bv and sbf.
using fixture_tau_bv_sbf_t = node<tau_ba<bv, sbf_ba>, bv, sbf_ba>;
#endif
#ifdef TAU_PACK_HAS_BA_SBF
/// The fixture pack of the descriptor suites.
using fixture_tau_sbf_t = node<tau_ba<sbf_ba>, sbf_ba>;
#endif

} // namespace idni::tau_lang

#ifdef TAU_PACK_LAYERED

#define TAU_PACK_INST(id, weight, ...) extern template __VA_ARGS__;
#define TAU_PACK_INST_HOT(id, weight, ...) extern template __VA_ARGS__;
#define TAU_PACK_INST_CG(id, weight, ...)
#define TAU_PACK_INST_ONE(id, weight, ...)
#define TAU_PACK_INST_FULL(id, weight, ...)
#define TAU_PACK_INST_HOT_ONE(id, weight, ...)

#ifdef TAU_FIXTURE_TAU_BV_SBF
extern template struct idni::tau_lang::tau_ba<idni::tau_lang::bv, idni::tau_lang::sbf_ba>;
#define TAU_PACK_NODE idni::tau_lang::fixture_tau_bv_sbf_t
#include "pack_instances.def"
#undef TAU_PACK_NODE
#endif

#ifdef TAU_FIXTURE_TAU_SBF
extern template struct idni::tau_lang::tau_ba<idni::tau_lang::sbf_ba>;
#define TAU_PACK_NODE idni::tau_lang::fixture_tau_sbf_t
#include "pack_instances.def"
#undef TAU_PACK_NODE
#endif

#undef TAU_PACK_INST
#undef TAU_PACK_INST_HOT
#undef TAU_PACK_INST_CG
#undef TAU_PACK_INST_ONE
#undef TAU_PACK_INST_FULL
#undef TAU_PACK_INST_HOT_ONE

#endif // TAU_PACK_LAYERED

#endif // __IDNI__TAU__TESTS__FIXTURE_PACKS_H__
