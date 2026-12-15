// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Declares every entry of src/pack_instances.def extern, as each translation
// unit of a layered build does (src/pack_extern.h, with the includes of
// src/instantiate_pack_shard.h), in a build that is not layered: an entry
// that no longer names a template fails to compile here, at its line of the
// list. Compiled by the test test_pack_instances_list only.

#define TAU_PACK_LAYERED
#include "tau.h"
#include "api.h"
#include "tau_spec.h"
#include "tau_pack.h"
#include "table_step_provider.h"
#include "pack_extern.h"
