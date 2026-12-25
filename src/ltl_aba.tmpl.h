// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md
//
// Umbrella implementation header for ltl_aba.h: pulls in the synthesis
// game header (ltl_synth_game.h), the formula type-set helpers and satisfiability.h, sets the
// "ltl_aba" log channel, and then
// includes the sub-files in the original code order:
// ltl_aba_helpers.tmpl.h, ltl_aba_synthesis.tmpl.h,
// ltl_aba_normalization.tmpl.h, ltl_aba_data_game.tmpl.h,
// ltl_aba_builders.tmpl.h and ltl_aba_compositional.tmpl.h.

#ifndef __IDNI__TAU__LTL_ABA_TMPL_H__
#define __IDNI__TAU__LTL_ABA_TMPL_H__

#include "ltl_aba.h"
#include "formula_type_set.h"
#include "ltl_synth_game.h"
#include "satisfiability.h"
#include "backends/bdds/data_bdd.h"
#include "set_cells.h"
#include "floating_point/float_circuits.h"
#include "reset_hooks.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "ltl_aba"

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <deque>
#include <limits>
#include <map>
#include <set>
#include <cstdio>
#include <cstdlib>
#include <cerrno>
#include <fstream>
#include <memory>
#include <mutex>
#include <numeric>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <unordered_map>
#include <vector>

// Split into logical sub-files for readability.
// Include order matches the original code order.
#include "ltl_aba_helpers.tmpl.h"
#include "ltl_aba_synthesis.tmpl.h"
#include "ltl_aba_normalization.tmpl.h"
#include "ltl_aba_data_game.tmpl.h"
#include "ltl_aba_builders.tmpl.h"
#include "ltl_aba_compositional.tmpl.h"
// The direct fixpoint route builds its games for the data game above.
#include "fixpoint_route.h"

#endif // __IDNI__TAU__LTL_ABA_TMPL_H__
