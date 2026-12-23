// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Extern template declarations of a layered build (-DTAU_PACK_SHARDS=N,
// cmake/tau-pack-shards.cmake). Each entry of src/pack_instances.def is
// instantiated in exactly one of the N shards of libTAU
// (src/instantiate_pack_shard.h); a translation unit that includes this
// header after the templates are declared instantiates none of them again and
// links the shard's copy. main.cpp, src/instantiate_test_pack.h and
// src/extern_template_test_pack.h include it. Outside a layered build it
// declares nothing.
//
// A TAU_PACK_INST_CG entry names the types of the codegen headers, so it is
// declared only where table_step_provider.h came before this header.
//
// A TAU_PACK_INST_HOT entry is a class of small members that every engine
// function calls, such as tree<node>: it is instantiated in one shard for the
// units that link it, and not declared extern here, so that each unit keeps
// inlining its members. An extern member that is not declared inline cannot
// be inlined, which made a layered engine slower.
//
// In a shard, TAU_PACK_IS_<id> is defined as `~, 1` for each entry the shard
// instantiates itself; TAU_PACK_OWN(id) is then 1, and the entry is not
// declared extern here.

#ifndef __IDNI__TAU__PACK_EXTERN_H__
#define __IDNI__TAU__PACK_EXTERN_H__

#ifdef TAU_PACK_LAYERED

#include "ltl_aba.h"
#include "satisfiability.h"
#include "api.h"
#include "tau_spec.h"
#include "base_ba_dispatcher.h"
#include "boolean_algebras/variant_ba.h"
#include "tau_pack.h"

#define TAU_PACK_SECOND_(a, b, ...) b
#define TAU_PACK_SECOND(...) TAU_PACK_SECOND_(__VA_ARGS__, 0, )
#define TAU_PACK_OWN(id) TAU_PACK_SECOND(TAU_PACK_IS_##id, 0)
#define TAU_PACK_CAT_(a, b) a##b
#define TAU_PACK_CAT(a, b) TAU_PACK_CAT_(a, b)
#define TAU_PACK_IF_1(...) __VA_ARGS__
#define TAU_PACK_IF_0(...)
#define TAU_PACK_UNLESS_1(...)
#define TAU_PACK_UNLESS_0(...) __VA_ARGS__

#define TAU_PACK_INST(id, weight, ...) \
	TAU_PACK_CAT(TAU_PACK_UNLESS_, TAU_PACK_OWN(id))(extern template __VA_ARGS__;)
#ifdef __IDNI__TAU__TABLE_STEP_PROVIDER_H__
#define TAU_PACK_INST_CG(id, weight, ...) TAU_PACK_INST(id, weight, __VA_ARGS__)
#else
#define TAU_PACK_INST_CG(id, weight, ...)
#endif

#define TAU_PACK_INST_HOT(id, weight, ...)
#define TAU_PACK_INST_HOT_ONE(id, weight, ...)
#define TAU_PACK_INST_ONE(id, weight, ...) TAU_PACK_INST(id, weight, __VA_ARGS__)
#define TAU_PACK_INST_FULL(id, weight, ...) TAU_PACK_INST(id, weight, __VA_ARGS__)
#define TAU_PACK_NODE idni::tau_lang::tau_pack::node_t

#include "pack_instances.def"

#undef TAU_PACK_INST
#undef TAU_PACK_INST_CG
#undef TAU_PACK_INST_HOT
#undef TAU_PACK_INST_HOT_ONE
#undef TAU_PACK_INST_ONE
#undef TAU_PACK_INST_FULL
#undef TAU_PACK_NODE

#endif // TAU_PACK_LAYERED

#endif // __IDNI__TAU__PACK_EXTERN_H__
