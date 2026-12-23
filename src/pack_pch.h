// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The precompiled header of the shards of a layered build
// (src/instantiate_pack_shard.h): the engine headers and the extern
// declaration of every entry of src/pack_instances.def, parsed once instead of
// once per shard. A shard then instantiates its own entries, which C++ allows
// after an extern declaration.

#include "tau.h"
#include "api.h"
#include "tau_spec.h"
#include "tau_pack.h"
#include "table_step_provider.h"
#include "pack_extern.h"
