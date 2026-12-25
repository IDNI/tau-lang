"""(a) The ladder of easy cases: each rung with one case inside its side
condition and one just outside it, where the rung's rewrite would give the
wrong answer (checked here with the oracle on the rewritten sentence)."""

from common import Terms, consts_of, decide, eq0, neq0, seeded

G = 'ladder'
BASES = ['bv[1]', 'bv[2]', 'sbf']


def short(B):
    return B.replace('[', '').replace(']', '')


def build(R):
    def V(slug, text, comment, doc=None, verb='sat', section=None, timeout=60):
        c = R.verdict(G, slug, text, comment, doc=doc, verb=verb, timeout=timeout)
        if section:
            c.extra['section'] = section
        return c

    def differ(a, b):
        ra, rb = decide(a), decide(b)
        assert ra != rb, (a, ra, b, rb)
        return ra

    def same(a, b):
        ra, rb = decide(a), decide(b)
        assert ra == rb, (a, ra, b, rb)
        return ra

    # ---------------------------------------------------------------- L0 (i)
    sec = 'L0 (i): a function never applied is an element of its algebra'
    V('l0_never_applied_two_atoms_over_bv1',
      "ex f:bf<bv[1]>[1->1] ((f != 0) && (f' != 0))",
      'L0 inside: bf<bv[1]>[1->1] is the 4-element power algebra, so f strictly between 0 and 1 exists',
      doc=True, section=sec)
    V('l0_never_applied_three_atoms_needed',
      "ex f:bf<bv[1]>[1->1] ex g:bf<bv[1]>[1->1] ((f != 0) && (g != 0) && ((f & g) = 0) && ((f | g) != 1))",
      'L0 inside: two disjoint nonzero elements not covering 1 need 3 atoms; bf<bv[1]>[1->1] has 2', doc=False)
    V('l0_never_applied_four_atoms',
      "ex f:bf<bv[1]>[2->1] ex g:bf<bv[1]>[2->1] ((f != 0) && (g != 0) && ((f & g) = 0) && ((f | g) != 1))",
      'L0 inside: bf<bv[1]>[2->1] has 4 atoms', doc=True)
    for B in ('bv[2]', 'sbf'):
        V('l0_atom_of_power_algebra_%s' % short(B),
          'ex f:bf<%s>[1->1] ((f != 0) && (all g:bf<%s>[1->1] ((g <= f) -> ((g = 0) || (g = f)))))' % (B, B),
          'L0 inside: bf<B>[1->1] has an atom iff B is finite (atomless iff B is)',
          doc=(B != 'sbf'))
    V('l0_sbf1_is_finite',
      'ex f:sbf[1] ((f != 0) && (all g:sbf[1] ((g <= f) -> ((g = 0) || (g = f)))))',
      'L0 inside: sbf[1] never applied is the finite algebra of the 4 simple functions, which has atoms',
      doc=True)
    V('l0_sbf2_sixteen_elements',
      'ex f:sbf[2] ex g:sbf[2] ex h:sbf[2] ((f != 0) && (g != 0) && (h != 0) && ((f & g) = 0) && ((f & h) = 0) && ((g & h) = 0) && ((f | g | h) != 1))',
      'L0 inside: sbf[2] has 4 atoms, so three disjoint nonzero elements leave room', doc=True)
    V('l0_complement_in_power_algebra',
      'all f:bf<bv[2]>[2->1] ex g:bf<bv[2]>[2->1] (((f & g) = 0) && ((f | g) = 1))',
      'L0 inside: every function has a complement in bf<bv[2]>[2->1]', doc=True, verb='valid')
    # just outside: also applied (then the values at points matter)
    V('l0_outside_also_applied_constant',
      "ex f:bf<bv[1]>[1->1] ((f != 0) && (f' != 0) && (f(0) = f(1)))",
      'L0 outside: applied too; f(0) = f(1) makes f a constant of bv[1], 0 or 1', doc=False)
    V('l0_outside_also_applied_identity',
      "ex f:bf<bv[1]>[1->1] ((f != 0) && (f' != 0) && (f(0) = 0) && (f(1) = 1))",
      'L0 outside: applied too; the identity is strictly between the constant functions 0 and 1',
      doc=True)

    # ---------------------------------------------------------------- L0 (ii) FOLD
    sec = 'L0 (ii) FOLD: an equation under all whose tuple is only the full argument tuple'
    for B in BASES:
        b = short(B)
        V('fold_inside_identity_%s' % b,
          "ex f:bf<%s>[1->1] all x (((f(x) & x') = 0) && ((x & f(x)') = 0))" % B,
          'FOLD inside: under all x the equations fold to f <= id and id <= f, so f is the identity',
          doc=True, section=sec if B == BASES[0] else None)
        V('fold_inside_two_functions_%s' % b,
          "all f:bf<%s>[2->1] ex g:bf<%s>[2->1] all x, y ((f(x,y) & g(x,y)) = 0)" % (B, B),
          'FOLD inside: folds to all f ex g (f & g = 0), g = 0', doc=True, verb='valid')
        V('fold_inside_projection_%s' % b,
          "ex g:bf<%s>[2->1] all x, y ((g(x,y) ^ (x & y')) = 0)" % B,
          'FOLD inside: a bare argument folds into a projection; g = x1 & x2\'', doc=True)
        # outside: an inequation under all does not fold
        t_ineq = "ex f:bf<%s>[1->1] all x ((f(x) & x) != 0)" % B
        t_fold = "ex f:bf<%s>[1->1] ((f & {x1}:sbf) != 0)" % B if B == 'sbf' else None
        r = V('fold_outside_inequation_under_all_%s' % b, t_ineq,
              'FOLD outside: an inequation under all does not fold (x = 0 makes f(x) & x zero)',
              doc=False)
        # outside: an equation under ex does not fold
        V('fold_outside_equation_under_ex_%s' % b,
          "ex f:bf<%s>[1->1] ((ex x ((f(x) ^ x) = 0)) && (f(0) = 0) && (f(1) = 0))" % B,
          'FOLD outside: an equation under ex is not f = id; f = 0 meets the identity at x = 0',
          doc=True)
    # the folded reading of the inequation, for comparison: f & pi != 0 holds
    assert decide("ex f:bf<sbf>[1->1] ((f & {x1}:sbf) != 0)")

    # ---------------------------------------------------------------- L1 UNATE
    sec = 'L1 UNATE: every application of f with one polarity, f := 0 or f := 1'
    for B in BASES:
        b = short(B)
        c = consts_of(B)[0]
        down = "ex f:bf<%s>[1->1] ((all x ((f(x) & x) = 0)) && ((f(1)' & %s) != 0))" % (B, c)
        V('unate_down_%s' % b, down,
          'L1 inside: f only in "f(..) & t = 0" and "f(..)\' & t != 0", f := 0 decides',
          doc=True, section=sec if B == BASES[0] else None)
        up = "ex f:bf<%s>[1->1] all x (((f(x)' & x) = 0) && ((f(x) & x') != 0))" % B
        V('unate_up_%s' % b, up,
          'L1 inside: f only upward, f := 1 decides; then x\' != 0 fails at x = 1', doc=False)
        # outside: the ring sum is no polarity
        V('unate_outside_xor_%s' % b, "ex f:bf<%s>[1->1] ((f(0) ^ 1) = 0)" % B,
          'L1 outside: f(0) ^ 1 = 0 is not monotone in f(0); f := 0 would answer F', doc=True)
        # outside: two applications of one f, opposite polarities (WAVE1 4, ex. 4)
        V('unate_outside_binate_points_%s' % b,
          "all x, y ((ex f:bf<%s>[1->1] ((f(x) | f(y)') = 0)) <-> (((x ^ y)') = 0))" % B,
          'L1 outside: f(x) | f(y)\' = 0 is solvable iff x = y\', not always', doc=True,
          verb='valid')
        # outside: inside another function's argument counts as both polarities
        V('unate_outside_inside_argument_%s' % b,
          "ex f:bf<%s>[1->1] all g:bf<%s>[1->1] (((g(f(1)) ^ g(1)) = 0) && ((g(f(0)) ^ g(0)) = 0))" % (B, B),
          'L1 outside: f inside g\'s argument; only f = id works, neither f := 0 nor f := 1', doc=True)
        assert not decide("all g:bf<%s>[1->1] (((g(0) ^ g(1)) = 0) && ((g(0) ^ g(0)) = 0))" % B)
    # L1 per linked group: f(0) downward, f(1) upward, not linked (0 and 1 never coincide)
    V('unate_per_linked_group',
      "ex f:bf<bv[2]>[1->1] ((f(0) = 0) && (f(1) = 1) && ((f(0)' & {1}:bv[2]) != 0))",
      'L1 per linked group: f(0) low, f(1) high, the points 0 and 1 never coincide', doc=True)

    # ---------------------------------------------------------------- L2 NO SEPARATION
    sec = 'L2 NO SEPARATION: no universal between f and its argument variables'
    for B in BASES:
        b = short(B)
        V('nosep_outer_universal_%s' % b,
          "all a ex f:bf<%s>[1->1] ((f(a) = a') && (f(1) = 0))" % B,
          'L2 inside: a is outer to f; f(a) = a\', f(1) = 0 agree where a = 1 (f = complement)',
          doc=True, verb='valid', section=sec if B == BASES[0] else None)
        V('nosep_outer_universal_false_%s' % b,
          "all a ex f:bf<%s>[1->1] ((f(a) = a) && (f(0) = 1))" % B,
          'L2 inside: f(a) = a and f(0) = 1 clash where a = 0, so not for every a', doc=False,
          verb='valid')
        V('nosep_inner_existentials_%s' % b,
          "ex f:bf<%s>[1->1] ex x, y ((f(x) = y) && (f(y) = x) && (x != y))" % B,
          'L2 inside: argument variables existential, no universal; f = complement, y = x\'',
          doc=True)
        # outside: section 1.5 C1-C3
        c1 = "ex f:bf<%s>[1->1] all w ex x ((x = w) && (f(x) = w))" % B
        differ(c1, "ex y all w ex x ((x = w) && (y = w))".replace('ex y', 'ex y:%s' % B))
        V('nosep_outside_c1_%s' % b, c1,
          'L2 outside (C1): x is chosen below the universal w; naming f(x) by one y would answer F',
          doc=True)
        c2 = "ex f:bf<%s>[1->1] all w ex x ((x = 0) && (f(x) = w))" % B
        differ(c2, "all w:%s ex x:%s ex y:%s ((x = 0) && (y = w))" % (B, B, B))
        V('nosep_outside_c2_%s' % b, c2,
          'L2 outside (C2): f(0) cannot equal every w; naming with y innermost would answer T',
          doc=False)
        c3 = "ex f:bf<%s>[2->1] all x, z:%s (f(x,0) = x)" % (B, B)
        differ(c3, "ex y:%s all x, z:%s (y = x)" % (B, B))
        V('nosep_outside_c3_%s' % b, c3,
          'L2 outside (C3): one application with a universal argument separates itself; f = x1',
          doc=True)
        V('nosep_outside_c3_false_%s' % b, "ex f:bf<%s>[2->1] all x, z (f(x,0) = z)" % B,
          'L2 outside (C3): f(x, 0) cannot follow z, which is no argument', doc=False)

    # ---------------------------------------------------------------- ADJOINT
    sec = 'ADJOINT: f composed with given maps under a universal (thm:qadj)'
    rng = seeded('adjoint')
    for B in ('bv[2]', 'bv[3]', 'sbf'):
        b = short(B)
        cs = consts_of(B)
        want = {True: 0, False: 0}
        tries = 0
        while min(want.values()) < 2 and tries < 400:
            tries += 1
            T = Terms(rng, ['x'], cs)
            g = T.term(2, need=['x'])
            h = T.term(2, need=['x'])
            if 'x' not in g:
                continue
            text = "ex f:bf<%s>[1->1] all x (f(%s) = %s)" % (B, g, h)
            r = decide(text)
            if want[r] >= 2:
                continue
            want[r] += 1
            V('adjoint_%s_%d%s' % (b, want[r], 't' if r else 'f'), text,
              'ADJOINT: f(g(x)) = h(x) for every x; solvable iff g(x)^g(z) <= h(x)^h(z) for all x, z',
              section=sec if (B == 'bv[2]' and sum(want.values()) == 1) else None)
        assert min(want.values()) == 2, (B, want)
    V('adjoint_two_maps_bv2',
      "ex f:bf<bv[2]>[1->1] all x ((f(x & {1}:bv[2]) = x) && (f(x | {2}:bv[2]) = x'))",
      'ADJOINT with two maps: x & 1 and x | 2 meet at x = 1 where x and x\' differ')

    # ---------------------------------------------------------------- L3 SKOLEM
    sec = 'L3 SKOLEM: ex f all x. g(x, f(x)) = 0 iff all x ex y. g(x, y) = 0'
    rng = seeded('skolem')
    for B in BASES:
        b = short(B)
        cs = consts_of(B)
        n = {True: 0, False: 0}
        while min(n.values()) < 2:
            T = Terms(rng, ['x', 'f(x)'], cs)
            g = T.term(3, need=['x', 'f(x)'])
            if 'f(x)' not in g:
                continue
            text = "ex f:bf<%s>[1->1] all x %s" % (B, eq0(g))
            fo = "all x:%s ex y:%s %s" % (B, B, eq0(g.replace('f(x)', 'y')))
            r = same(text, fo)
            if n[r] >= 2:
                continue
            n[r] += 1
            V('skolem_%s_%d%s' % (b, n[r], 't' if r else 'f'), text,
              'L3 SKOLEM inside: one equation, f applied only at the universal tuple',
              section=sec if (B == BASES[0] and sum(n.values()) == 1) else None)
    # arity 2
    for B in ('bv[1]', 'bv[2]'):
        b = short(B)
        text = "ex f:bf<%s>[2->1] all x, y (((f(x,y) ^ x) & (f(x,y) ^ y')) = 0)" % B
        same(text, "all x:%s, y:%s ex z:%s (((z ^ x) & (z ^ y')) = 0)" % (B, B, B))
        V('skolem_arity2_%s' % b, text, 'L3 SKOLEM inside, arity 2: f(x,y) = x works', doc=True)
    # outside: a general matrix (DECISIONS 4a): all x ex y true, ex f all x false
    phi = "(((x != 0) -> ((%s <= x) && (%s != 0))) && ((x != 1) || (%s != 1)))"
    text = "ex f:bf<bv[2]>[1->1] all x " + phi % ('f(x)', 'f(x)', 'f(x)')
    differ(text, "all x:bv[2] ex y:bv[2] " + phi % ('y', 'y', 'y'))
    V('skolem_outside_general_matrix_bv2', text,
      'L3 SKOLEM outside: not one equation; all x ex y holds, no Boolean function does it', doc=False)
    for B in ('bv[1]', 'bv[3]', 'sbf'):
        V('skolem_outside_general_matrix_%s' % short(B),
          "ex f:bf<%s>[1->1] all x " % B + phi % ('f(x)', 'f(x)', 'f(x)'),
          'L3 SKOLEM outside: the same matrix over another algebra')
    # F1: one inequation rides along (any algebra)
    rng = seeded('f1')
    for B in BASES:
        b = short(B)
        cs = consts_of(B)
        n = {True: 0, False: 0}
        while min(n.values()) < 1:
            T = Terms(rng, ['x', 'f(x)'], cs)
            g, h = T.term(2, need=['f(x)']), T.term(2, need=['x'])
            if 'f(x)' not in g + h:
                continue
            text = "ex f:bf<%s>[1->1] all x (%s && %s)" % (B, eq0(g), neq0(h))
            fo = "all x:%s ex y:%s (%s && %s)" % (B, B, eq0(g.replace('f(x)', 'y')),
                                                   neq0(h.replace('f(x)', 'y')))
            r = same(text, fo)
            if n[r] >= 1:
                continue
            n[r] += 1
            V('skolem_one_inequation_%s_%s' % (b, 't' if r else 'f'), text,
              'L3 SKOLEM with one inequation (F1): exact in every algebra')
    # outside F1: two inequations over atoms (WAVE1 4, ex. 24)
    g1 = "(f(x)' & (x' | {1}:bv[2]))"
    g2 = "(({1}:bv[2] & x') | ({1}:bv[2] & x & f(x)) | ({2}:bv[2] & x & f(x)'))"
    text = "ex f:bf<bv[2]>[1->1] all x (%s && %s)" % (neq0(g1), neq0(g2))
    differ(text, "all x:bv[2] ex y:bv[2] (%s && %s)" % (neq0(g1.replace('f(x)', 'y')),
                                                       neq0(g2.replace('f(x)', 'y'))))
    V('skolem_outside_two_inequations_bv2', text,
      'L3 SKOLEM outside F1: two inequations over atoms; all x ex y holds, no Boolean function',
      doc=False)
    V('skolem_two_inequations_atomless',
      "ex f:bf<sbf>[1->1] all x ((f(x) != 0) && (f(x)' != 0))",
      'F1 with two inequations is exact over the atomless sbf (f constant strictly between 0 and 1)',
      doc=True)
    V('skolem_two_inequations_one_atom',
      "ex f:bf<bv[1]>[1->1] all x ((f(x) != 0) && (f(x)' != 0))",
      'F1 outside: two inequations over bv[1] (one atom) cannot both hold', doc=False)

    # ---------------------------------------------------------------- PIN
    sec = 'PIN (Theorem E): an equation that fixes f(z) at every z substitutes f everywhere'
    for B in BASES:
        b = short(B)
        c = consts_of(B)[0]
        V('pin_inside_%s' % b,
          "ex f:bf<%s>[1->1] ((all z ((f(z) ^ (z & %s)) = 0)) && (f(1) != 0) && (f(0) = 0))" % (B, c),
          'PIN inside: f(z) = z & c fixes f; then f(1) = c != 0 and f(0) = 0 hold', doc=True,
          section=sec if B == BASES[0] else None)
        V('pin_inside_false_%s' % b,
          "ex f:bf<%s>[1->1] ((all z ((f(z) ^ (z & %s)) = 0)) && (f(1) = 1))" % (B, c),
          'PIN inside: with f = z & c, f(1) = c, which is 1 only over bv[1]', doc=(B == 'bv[1]'))
        # outside: an interval, not a point; substituting f_min = 0 would answer F
        text = "ex f:bf<%s>[1->1] ((all z ((f(z) & z') = 0)) && (f(1) != 0))" % B
        V('pin_outside_interval_%s' % b, text,
          'PIN outside: f(z) <= z is an interval of functions; the identity works, f := 0 does not',
          doc=True)

    # ---------------------------------------------------------------- NESTED (B5)
    sec = 'L3 NESTED: functions at nested sub-tuples, one equation (one term of fex/fall)'
    rng = seeded('nested')
    for B in ('bv[1]', 'bv[2]', 'sbf'):
        b = short(B)
        cs = consts_of(B)
        n = {True: 0, False: 0}
        while min(n.values()) < 1:
            T = Terms(rng, ['x', 'y', 'f(x)', 'g(x,y)'], cs, pconst=0.1)
            gt = T.term(3, need=['f(x)', 'g(x,y)', 'y'])
            if 'f(x)' not in gt or 'g(x,y)' not in gt:
                continue
            text = "ex f:bf<%s>[1->1] ex g:bf<%s>[2->1] all x, y %s" % (B, B, eq0(gt))
            # the chain: fex over x, then fall over the value u = f(x),
            # fex over y, fall over v = g(x,y): one term
            term = gt.replace('g(x,y)', 'v').replace('f(x)', 'u')
            chain = "((fex x:%s (fall u:%s (fex y:%s (fall v:%s %s)))) = 0)" % (B, B, B, B, term)
            r = same(text, chain)
            if n[r] >= 1:
                continue
            n[r] += 1
            V('nested_chain_%s_%s' % (b, 't' if r else 'f'), text,
              'NESTED inside: f(x), g(x,y) at nested tuples, one equation',
              section=sec if (B == 'bv[1]' and sum(n.values()) == 1) else None)
            R.verdict(G, 'nested_chain_term_%s_%s' % (b, 't' if r else 'f'),
                      '(%s) <-> %s' % (text, chain),
                      'NESTED: the sentence equals one equation of alternating fex/fall',
                      verb='valid')
    # outside: incomparable argument sets (f(x), g(y)): the chain is wrong
    rng = seeded('nested-out')
    found = 0
    while found < 2:
        B = 'bv[1]'
        T = Terms(rng, ['x', 'y', 'f(x)', 'g(y)'], [], pconst=0)
        gt = T.term(3, need=['f(x)', 'g(y)'])
        if 'f(x)' not in gt or 'g(y)' not in gt:
            continue
        text = "ex f:bf<%s>[1->1] ex g:bf<%s>[1->1] all x, y %s" % (B, B, eq0(gt))
        term = gt.replace('g(y)', 'v').replace('f(x)', 'u')
        chain = "((fex x:%s (fall u:%s (fex y:%s (fall v:%s %s)))) = 0)" % (B, B, B, B, term)
        if decide(text) == decide(chain):
            continue
        found += 1
        V('nested_outside_incomparable_%d' % found, text,
          'NESTED outside: g(y) does not see x (incomparable sets), the chain term answers wrong')

    # ---------------------------------------------------------------- INTERVAL OF FUNCTIONS (L3')
    sec = "L3' INTERVAL OF FUNCTIONS: lo <= f <= hi with data at points"
    V('interval_data_atomless_true',
      "ex f:bf<sbf>[1->1] ((all x (((x & {p}:sbf) & f(x)') = 0)) && (all x ((f(x) & (x | {q}:sbf)') = 0)) && (f({r}:sbf) = ({r & p}:sbf)))",
      "L3' inside: x & p <= f(x) <= x | q with f(r) = r & p; f(x) = x & p works", doc=True,
      section=sec)
    V('interval_data_atomless_false',
      "ex f:bf<sbf>[1->1] ((all x (((x & {p}:sbf) & f(x)') = 0)) && (all x ((f(x) & (x | {q}:sbf)') = 0)) && (f(1) = 0))",
      "L3' inside: f(1) >= p is forced by the lower bound, so f(1) = 0 fails", doc=False)
    V('interval_empty_atomless',
      "ex f:bf<sbf>[1->1] ((all x (((x | {p}:sbf) & f(x)') = 0)) && (all x ((f(x) & x') = 0)))",
      "L3' inside: lo <= hi fails (p & x' is in lo, not in hi)", doc=False)
    V('interval_written_bounds',
      "ex f:bf<sbf>[2->1] (({x1 & x2}:sbf <= f) && (f <= {x1 | x2}:sbf) && (f(1,0) != f(0,1)))",
      "L3' inside: between x1 & x2 and x1 | x2 the projection x1 separates (1,0) from (0,1)", doc=True)
    V('interval_written_bounds_false',
      "ex f:bf<sbf>[2->1] (({x1 & x2}:sbf <= f) && (f <= {x1 | x2}:sbf) && (f(1,1) != 1))",
      "L3' inside: x1 & x2 <= f forces f(1,1) = 1", doc=False)
    for B in ('bv[2]', 'bv[3]'):
        b = short(B)
        cs = consts_of(B)
        V('interval_folded_%s' % b,
          "ex f:bf<%s>[1->1] ((all x (((x & %s) & f(x)') = 0)) && (all x ((f(x) & (x | %s)') = 0)) && (f(%s) = %s))"
          % (B, cs[0], cs[-1], cs[-1], cs[-1]),
          "L3' inside: the interval x & c <= f(x) <= x | d with one data point")
        V('interval_folded_clash_%s' % b,
          "ex f:bf<%s>[1->1] ((all x (((x & %s) & f(x)') = 0)) && (f(1) = 0))" % (B, cs[0]),
          "L3' inside: the lower bound x & c forces f(1) >= c != 0", doc=False)

    # ---------------------------------------------------------------- L4 classes
    sec = 'L4: Horn (least solution by chaining), 2-CNF, affine'
    for B in ('bv[1]', 'bv[2]', 'sbf'):
        b = short(B)
        V('horn_chain_false_%s' % b,
          "ex p:bf<%s>[1->1] ex q:bf<%s>[1->1] ((p(0) = 1) && (all z ((p(z) & q(z)') = 0)) && ((q(0) & p(1)') = 0) && (p(1) = 0))" % (B, B),
          'Horn: p(0) = 1 <= q(0) <= p(1) is chained to p(1) = 1, so p(1) = 0 fails', doc=False,
          section=sec if B == 'bv[1]' else None)
        V('horn_chain_true_%s' % b,
          "ex p:bf<%s>[1->1] ex q:bf<%s>[1->1] ((p(0) = 1) && (all z ((p(z) & q(z)') = 0)) && ((q(0) & p(1)') = 0) && (q(1) != 1))" % (B, B),
          'Horn: the least solution p = q = 1 at 0 and p(1) = 1, q(1) free; q(1) != 1 is not forced',
          doc=False)
        V('horn_recursion_%s' % b,
          "ex f:bf<%s>[1->1] ((all x (((x | f(x')) & f(x)') = 0)) && (f(0) != 1))" % B,
          'Horn, f defined by a positive recursion f(x) >= x | f(x\'): least solution f = 1', doc=False)
        V('two_universals_monotone_%s' % b,
          "ex f:bf<%s>[1->1] ((all x, y (((x & y') = 0) -> ((f(x) & f(y)') = 0))) && (f(0) = 1) && (f(1) != 1))" % B,
          '2-CNF (two universals): f monotone with f(0) = 1 forces f(1) = 1', doc=False)
        V('two_universals_monotone_true_%s' % b,
          "ex f:bf<%s>[1->1] ((all x, y (((x & y') = 0) -> ((f(x) & f(y)') = 0))) && (f(0) = 0) && (f(1) = 1))" % B,
          '2-CNF (two universals): the identity is monotone', doc=True)
        V('affine_true_%s' % b,
          "ex f:bf<%s>[1->1] ((all x, y ((f(x ^ y) ^ f(x) ^ f(y)) = 0)) && (f(1) = 1))" % B,
          'affine: f(x ^ y) = f(x) ^ f(y); the identity', doc=True)
        V('affine_false_%s' % b,
          "ex f:bf<%s>[1->1] ((all x, y ((f(x ^ y) ^ f(x) ^ f(y)) = 0)) && (f(0) = 1))" % B,
          'affine: additivity forces f(0) = 0', doc=False)
    # Horn boundary: a clause of two equations is not Horn; the atomless rule fails on atoms
    V('capacity_atom_bv2',
      "all x:bv[2] (((x & {1}:bv[2]) = 0) || ((x' & {1}:bv[2]) = 0))",
      'outside Horn (two equations in a clause): true over bv[2] since {1} is an atom', doc=True,
      verb='valid')
    V('capacity_two_atoms_bv2',
      "all x:bv[2] (((x & {3}:bv[2]) = 0) || ((x' & {3}:bv[2]) = 0))",
      'outside Horn: {3} has two atoms below it, x = {1} splits it', doc=False, verb='valid')
    V('capacity_atomless',
      "all x:sbf (((x & {p}:sbf) = 0) || ((x' & {p}:sbf) = 0))",
      'outside Horn: over the atomless sbf every nonzero p splits', doc=False, verb='valid')
    for B in ('bv[1]', 'bv[2]', 'bv[3]', 'sbf'):
        V('finite_detects_atom_%s' % short(B),
          "ex f:bf<%s>[1->1] all x ((f(1) != 0) && (((x & f(1)) = 0) || ((x' & f(1)) = 0)))" % B,
          'a universal detects an atom: true over every finite algebra (f(1) an atom), false over sbf',
          doc=(B != 'sbf'))

    # ---------------------------------------------------------------- L5 two functions in a disjunction
    sec = 'L5: several functions in a disjunction (colour the ONE conflict graph)'
    V('two_colouring_bv1',
      "ex f:bf<bv[1]>[1->1] ex g:bf<bv[1]>[1->1] (((f(0) = 0) || (g(0) = 0)) && ((f(0) = 1) || (g(0) = 1)) && ((f(1) = 0) || (g(1) = 0)) && ((f(1) = 1) || (g(1) = 1)))",
      'L5: over bv[1] two functions always suffice', doc=True, section=sec)
    V('two_colouring_atoms_bv2',
      "ex f:bf<bv[2]>[1->1] ex g:bf<bv[2]>[1->1] (((f(0) = 0) || (g(0) = 0)) && ((f(0) = {1}:bv[2]) || (g(0) = {1}:bv[2])) && ((f(0) = {2}:bv[2]) || (g(0) = {2}:bv[2])))",
      'L5 erratum: per atom each conflict graph is bipartite, the union is a triangle', doc=False)
    data = [('{4}:bv[3]', '0'), ('{2}:bv[3]', '{1}:bv[3]'), ('{1}:bv[3]', '{6}:bv[3]')]
    two = ' && '.join("((f(%s) = %s) || (g(%s) = %s))" % (x, y, x, y) for x, y in data)
    three = ' && '.join("((f(%s) = %s) || (g(%s) = %s) || (h(%s) = %s))" % (x, y, x, y, x, y)
                        for x, y in data)
    V('colouring_triangle_two_bv3',
      "ex f:bf<bv[3]>[1->1] ex g:bf<bv[3]>[1->1] (%s)" % two,
      'L5 erratum: each atom gives one edge, their union a triangle: two functions fail', doc=False)
    V('colouring_triangle_three_bv3',
      "ex f:bf<bv[3]>[1->1] ex g:bf<bv[3]>[1->1] ex h:bf<bv[3]>[1->1] (%s)" % three,
      'L5: the triangle is 3-colourable: three functions suffice', doc=True)

    # ---------------------------------------------------------------- SBF per coefficient
    sec = 'SBF variables: coefficients 0 or 1'
    V('sbf_complement', "ex f:sbf[1] all x:sbf (((f(x) & x) = 0) && ((f(x) | x) = 1))",
      'sbf[1]: the complement is simple', doc=True, section=sec)
    V('sbf_not_skolem', "ex f:sbf[1] all x:sbf (f(x) = {p}:sbf)",
      'sbf[1]: no simple function is constantly p (an SBF is no Skolem function)', doc=False)
    V('sbf_vs_bf_skolem', "ex f:bf<sbf>[1->1] all x (f(x) = {p}:sbf)",
      'bf<sbf>[1->1]: the constant function p', doc=True)
    V('sbf_first_order_skolem', "all x:sbf ex y:sbf (y = {p}:sbf)",
      'first order: all x ex y. y = p holds, which no sbf function realizes', doc=True,
      verb='valid')
    V('sbf_two_args', "ex f:sbf[2] all x:sbf, y:sbf ((f(x,y) ^ (x & y')) = 0)",
      'sbf[2]: x1 & x2\' is simple', doc=True)
    V('sbf_coefficient_split', "ex f:sbf[1] ((f({p}:sbf) = {p}:sbf) && (f(0) = 1))",
      'sbf[1]: f(0) = 1 makes f(p) = c p | p\' for a bit c, never p', doc=False)

    # ---------------------------------------------------------------- dropped place
    sec = 'a universal that fills the same place of every application is dropped'
    for B in ('bv[1]', 'bv[2]', 'sbf'):
        b = short(B)
        V('dropped_place_%s' % b,
          "ex f:bf<%s>[2->1] all z ((f(0,z) = 1) && (f(1,z) = 0))" % B,
          'dropped place: z fills the second place of every application only', doc=True,
          section=sec if B == 'bv[1]' else None)
        V('dropped_place_outside_%s' % b,
          "ex f:bf<%s>[2->1] all z ((f(0,z) = 1) && (f(0,0) = 0))" % B,
          'dropped place outside: f(0,0) is not filled by z; z = 0 gives a clash', doc=False)

    # ---------------------------------------------------------------- join-linear
    sec = 'JOIN-LINEAR: left sides that are joins of applications'
    for B in BASES:
        b = short(B)
        eqs = ["((f(0,0) | f(1,1)) = 0)", "((f(0,0) | f(1,0)) = 1)", "((f(0,1) | f(1,0)) = 0)"]
        V('join_linear_%s' % b, "ex f:bf<%s>[2->1] (%s)" % (B, ' && '.join(eqs)),
          'JOIN-LINEAR: the three coefficient equations clash (f(1,0) = 0 and f(0,0) = 0)',
          doc=False, section=sec if B == BASES[0] else None)
        for i in range(3):
            two = [e for j, e in enumerate(eqs) if j != i]
            V('join_linear_drop%d_%s' % (i + 1, b), "ex f:bf<%s>[2->1] (%s)" % (B, ' && '.join(two)),
              'JOIN-LINEAR: any two of the three hold together', doc=True)

    # ---------------------------------------------------------------- existential points then a universal (BF-2)
    sec = 'BF-2: existential points, then one universal point'
    for B in BASES:
        b = short(B)
        V('points_then_universal_%s' % b,
          "ex f:bf<%s>[1->1] ex x all z ((f(x) = 1) && (f(z) <= z))" % B,
          'BF-2: f = id, x = 1', doc=True, section=sec if B == BASES[0] else None)
        V('points_then_universal_two_bounds_%s' % b,
          "ex f:bf<%s>[1->1] ex x all z ((f(x) = 1) && (f(z) <= z) && (f(z) <= z'))" % B,
          'BF-2: f(z) <= z & z\' = 0 forces f = 0', doc=False)
        V('points_then_universal_complement_%s' % b,
          "ex f:bf<%s>[1->1] ex x all z ((f(x) = x') && (f(z) = z))" % B,
          'BF-2: f = id cannot have f(x) = x\'', doc=False)

    # ---------------------------------------------------------------- OPEN
    sec = 'OPEN: an argument cofactored through an application'
    for B in BASES:
        b = short(B)
        V('open_identity_%s' % b,
          "all f:bf<%s>[1->1] all v, a, c (f((v & a) | (v' & c)) = ((v & f(a)) | (v' & f(c))))" % B,
          'OPEN is exact for every Boolean function', doc=True, verb='valid',
          section=sec if B == BASES[0] else None)
        V('open_wrong_identity_%s' % b,
          "all f:bf<%s>[1->1] all v, a (f(v & a) = (v & f(a)))" % B,
          'OPEN: f(v & a) = v & f(a) is not an identity (f = 1, v = 0)', doc=False, verb='valid')
        V('open_two_args_%s' % b,
          "all f:bf<%s>[2->1] all v, a (f(v, a) = ((v & f(1, a)) | (v' & f(0, a))))" % B,
          'OPEN on one place of a binary function', doc=True, verb='valid')
