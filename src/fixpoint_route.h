// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The direct fixpoint route: the specifications whose realizability is a
// μ-calculus formula over the window of their lookback and a few flags,
// decided and run without needing the LTL synthesis tool, which is asked beside
// it for a verdict whose game is large (ltlsynt_verdict_beside). The reduction
// (fixpoint_reduction.h) reads every connective and temporal operator and
// gives the parity game of the formula: conjunctions of `always`, `sometimes`
// and `always sometimes` statements, implications between them (GR(1)),
// `sometimes always`, the until family and the past operators, under any
// Boolean combination. The data game plays it on the data, as it plays the
// games ltlsynt gives. The parts of a conjunction that share no output are games
// of their own in a verdict, and in a run where ltl_parts_first says so.
//
// Every formula of these operators has such a game, a past operator over a
// future one included. The formula over finite traces is read as one over
// infinite traces first (fixpoint_reading.h). What goes whole to the LTL(ABA)
// pipeline are program-set streams, calls, free variables and the outputs only
// ltlsynt gives.
//
// Why the game is built here: docs/design/fixpoint_route.md.

#ifndef __IDNI__TAU__FIXPOINT_ROUTE_H__
#define __IDNI__TAU__FIXPOINT_ROUTE_H__

// first: the route builds games for the data game, which it defines
#include "ltl_aba.h"

#include "fixpoint_route.tmpl.h"

#endif // __IDNI__TAU__FIXPOINT_ROUTE_H__
