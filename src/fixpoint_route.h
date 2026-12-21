// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The direct fixpoint route: the specifications whose realizability is a
// μ-calculus formula over the window of their lookback and a few flags,
// decided and run without the LTL synthesis tool. The reduction
// (fixpoint_reduction.h) reads every connective and temporal operator and
// gives the parity game of the formula: conjunctions of `always`, `sometimes`
// and `always sometimes` statements, implications between them (GR(1)),
// `sometimes always`, the until family and the past operators, under any
// Boolean combination. The data game plays it on the data, as it plays the
// games ltlsynt gives. The parts of a conjunction that share no output are games
// of their own where the pipeline decides them first (ltl_parts_first).
//
// What the reduction refuses goes whole to the LTL(ABA) pipeline: the few
// nestings of `until` and past operators that no flag follows, and the formulas
// that need more events and flags than their temporal operators ask for. So
// do program-set streams, calls, free variables, finite traces and the
// outputs only ltlsynt gives.

#ifndef __IDNI__TAU__FIXPOINT_ROUTE_H__
#define __IDNI__TAU__FIXPOINT_ROUTE_H__

// first: the route builds games for the data game, which it defines
#include "ltl_aba.h"

#include "fixpoint_route.tmpl.h"

#endif // __IDNI__TAU__FIXPOINT_ROUTE_H__
