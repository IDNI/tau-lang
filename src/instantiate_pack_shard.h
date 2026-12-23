// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Body of the shards of a layered build (-DTAU_PACK_SHARDS=N,
// cmake/tau-pack-shards.cmake), which replace instantiate_pack.cpp and
// instantiate_artifact_pack.cpp in libTAU. cmake writes N translation units,
// each defining TAU_PACK_IS_<id> as `~, 1` for its share of the entries of
// src/pack_instances.def and then including this header: it declares every
// other shard's entries extern (src/pack_extern.h), so the shared template
// closure is compiled once in the whole build, and instantiates its own.

#include "pack_pch.h"

// what instantiate_pack.cpp, which the shards replace, asserts of the pack
static_assert(sizeof(idni::tau_lang::tau_pack::node_t) == 24);

#define TAU_PACK_INST(id, weight, ...) \
	TAU_PACK_CAT(TAU_PACK_IF_, TAU_PACK_OWN(id))(template __VA_ARGS__;)
#define TAU_PACK_INST_CG(id, weight, ...) TAU_PACK_INST(id, weight, __VA_ARGS__)
#define TAU_PACK_INST_HOT(id, weight, ...) TAU_PACK_INST(id, weight, __VA_ARGS__)
#define TAU_PACK_INST_HOT_ONE(id, weight, ...) TAU_PACK_INST(id, weight, __VA_ARGS__)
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
