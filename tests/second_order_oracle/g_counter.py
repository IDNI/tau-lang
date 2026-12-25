"""(d) Counterexamples and false statements found by the theory work: each
sentence must get its TRUE answer (the oracle's), whatever a wrong rule or
a misprinted theorem would answer."""

from common import Terms, consts_of, decide, seeded

G = 'counterexamples'
BASES = ['bv[1]', 'bv[2]', 'sbf']


def short(B):
    return B.replace('[', '').replace(']', '')


def build(R):
    def V(slug, text, comment, doc=None, verb='sat', section=None, timeout=60):
        c = R.verdict(G, slug, text, comment, doc=doc, verb=verb, timeout=timeout)
        if section:
            c.extra['section'] = section
        return c

    # ---------------------------------------------------- nested applications
    sec = 'nested applications: the kernel substitution needs the triangular order'
    for B in BASES:
        b = short(B)
        V('nested_three_%s' % b,
          'ex f:bf<%s>[1->1] ((f(0) = 1) && (f(f(0)) = 1) && (f(f(f(0))) = 0))' % B,
          'f(0) = 1 makes f(f(0)) = f(1) and f(f(f(0))) = f(1): they cannot be 1 and 0',
          doc=False, section=sec if B == BASES[0] else None)
        V('nested_two_%s' % b,
          'ex f:bf<%s>[1->1] ((f(0) = 1) && (f(1) = 0) && (f(f(0)) = 1))' % B,
          'f(f(0)) = f(1) = 0', doc=False)
        V('nested_two_true_%s' % b,
          'ex f:bf<%s>[1->1] ((f(0) = 1) && (f(1) = 0) && (f(f(0)) = 0))' % B,
          'f = complement: f(f(0)) = f(1) = 0', doc=True)
    # the starred pairwise form: ex f. chi(f(c1), f(f(c1) ^ c2)) iff
    # ex y1 y2. chi(y1, y2) && c1^(y1 ^ c2) <= y1^y2
    rng = seeded('nested-starred')
    for B in ('bv[2]', 'sbf'):
        cs = consts_of(B)
        for i in range(3):
            c1, c2 = rng.choice(cs), rng.choice(cs)
            T = Terms(rng, ['y', 'w'], cs)
            chi = '(%s = 0)' % T.term(2, need=['y', 'w'])
            lhs = 'ex f:bf<%s>[1->1] %s' % (B, subst(chi, {'y': 'f(%s)' % c1,
                                                        'w': 'f((f(%s) ^ %s))' % (c1, c2)}))
            rhs = 'ex y:%s, w:%s (%s && ((((%s ^ (y ^ %s))\' & (y ^ w))) = 0))' % (
                B, B, chi, c1, c2)
            V('nested_starred_%s_%d' % (short(B), i + 1), '(%s) <-> (%s)' % (lhs, rhs),
              'nested: ex f over f(c1), f(f(c1) ^ c2) equals the starred pairwise condition',
              doc=True, verb='valid')

    # ---------------------------------------------------- transfer between algebras
    sec = 'truth depends on the algebra: two elements against four (thm:transfer, one direction)'
    pairs = [
        ('distinct_three', 'ex x, y, z ((x != y) && (y != z) && (x != z))',
         'three distinct elements', {'bv[1]': False, 'bv[2]': True, 'sbf': True}),
        ('choose_between', 'all x, y ex z (((z = x) -> (x = y)) && ((z = y) -> (x = y)))',
         'a z different from both x and y', {'bv[1]': False, 'bv[2]': True, 'sbf': True}),
        ('function_avoids_both',
         'ex f:bf<B>[2->1] all x, y (((f(x,y) = x) -> (x = y)) && ((f(x,y) = y) -> (x = y)))',
         'a Boolean function avoiding both arguments (over bv[2]: exactly 2 of the 256)',
         {'bv[1]': False, 'bv[2]': True, 'bv[3]': True, 'sbf': True}),
        ('one_eq_one_ineq', "all x ex y (((x & y) = 0) && ((x | y) != 0))",
         'one equation and one inequation: same answer in every algebra (y = x\')',
         {'bv[1]': True, 'bv[2]': True, 'sbf': True}),
        ('strictly_between', "ex x ((x != 0) && (x' != 0))",
         'an element strictly between 0 and 1', {'bv[1]': False, 'bv[2]': True, 'sbf': True}),
        ('equalities_counted', 'all x, y, z ((x = y) || (x = z) || (y = z))',
         'Horn must count equalities: true over two elements only',
         {'bv[1]': True, 'bv[2]': False, 'sbf': False}),
        ('function_equalities_counted',
         'ex f:bf<B>[1->1] all x, y ((x != y) -> (f(x) = y))',
         'Horn must count equalities: f(x) = y for every y != x, possible over two elements only',
         {'bv[1]': True, 'bv[2]': False, 'sbf': False}),
        ('two_inequations_one_point', "ex f:bf<B>[1->1] ((f(1) != 0) && (f(1)' != 0))",
         'two inequations at one point need an element strictly between 0 and 1',
         {'bv[1]': False, 'bv[2]': True, 'sbf': True}),
    ]
    first = True
    for slug, tmpl, comment, docs in pairs:
        for B, d in sorted(docs.items()):
            text = tmpl.replace('<B>', '<%s>' % B)
            # element binders get B by annotation: type the first one
            text = type_elements(text, B)
            V('%s_%s' % (slug, short(B)), text, comment, doc=d,
              section=sec if first else None)
            first = False
    V('sum_of_two_functions_bv1',
      'ex f:bf<bv[1]>[1->1] ex g:bf<bv[1]>[1->1] all x, y ((f(x) ^ g(y)) = (x & y))',
      'f(x) ^ g(y) = x & y has no solution although all x, y ex u, v. u ^ v = x & y holds',
      doc=False)
    V('sum_of_two_values_bv1', 'all x:bv[1], y:bv[1] ex u:bv[1], v:bv[1] ((u ^ v) = (x & y))',
      'the first-order shadow of the previous case', doc=True, verb='valid')

    # ---------------------------------------------------- point data
    sec = 'point data: the pairwise condition, and what it is not'
    for B in BASES:
        b = short(B)
        V('two_points_iff_%s' % b,
          'all a, c ((ex f:bf<%s>[1->1] ((f(a) = 0) && (f(c) != 0))) <-> (a != c))' % B,
          'f(a) = 0, f(c) != 0 is solvable iff a != c', doc=True, verb='valid',
          section=sec if B == BASES[0] else None)
        V('pairwise_criterion_%s' % b,
          "all p, q, r, s ((ex f:bf<%s>[1->1] ((f(p) = q) && (f(r) = s))) <-> ((((p ^ r)' & (q ^ s))) = 0))" % B,
          'f(p) = q, f(r) = s is solvable iff q and s agree wherever p and r agree', doc=True,
          verb='valid')
        V('misprinted_criterion_%s' % b,
          "all p, q, r, s ((ex f:bf<%s>[1->1] ((f(p) = q) && (f(r) = s))) <-> (all z ((((q & (z ^ p)') | (s & (z ^ r)')) & ((q & (z ^ p)) | (s & (z ^ r)))) = 0)))" % B,
          'the misprinted last form of thm:qbf-sat is not equivalent to solvability',
          doc=False, verb='valid')
        V('corrected_criterion_%s' % b,
          "all p, q, r, s ((ex f:bf<%s>[1->1] ((f(p) = q) && (f(r) = s))) <-> (all z ((((q & (z ^ p)') | (s & (z ^ r)')) & ((q' & (z ^ p)') | (s' & (z ^ r)'))) = 0)))" % B,
          'the corrected last form of thm:qbf-sat (f_min <= f_max)', doc=True, verb='valid')
        V('min_not_a_pin_%s' % b, 'ex f:bf<%s>[1->1] ((f(0) = 0) && (f(1) != 0))' % B,
          'a point equation is no pin: f = id works, f := f_min = 0 would fail', doc=True)
        V('occurs_check_%s' % b,
          'ex f:bf<%s>[1->1] ex x ((x = f(x)) && (f(0) = 1) && (f(1) = 0))' % B,
          'x = f(x) is no pin for x; with f the complement no fixed point exists', doc=False)
        V('xor_point_%s' % b, 'ex f:bf<%s>[1->1] ((f(0) ^ 1) = 0)' % B,
          'unate deletion f := 0 is wrong for a ring sum', doc=True)
        V('incremental_%s' % b, 'ex f:bf<%s>[1->1] ((f(0) = 1) && (f(1) = 0))' % B,
          'new data f(1) = 0 beside f(0) = 1 is accepted', doc=True)
        V('incremental_clash_%s' % b, 'ex f:bf<%s>[1->1] ((f(0) = 1) && (f(0) = 0))' % B,
          'f(0) = 0 beside f(0) = 1 is rejected', doc=False)
        V('self_composition_%s' % b, 'all x, y ex f:bf<%s>[1->1] (f(f(x)) = y)' % B,
          'f(f(x)) = y is always solvable (a constant f = y)', doc=True, verb='valid')
        V('self_composition_pair_%s' % b,
          "all x, y ((ex f:bf<%s>[1->1] ((f(f(x)) = y) && (f(x) = y'))) <-> (x = y))" % B,
          'f(f(x)) = y with f(x) = y\' holds iff x = y', doc=True, verb='valid')
        V('surjective_%s' % b, 'ex f:bf<%s>[1->1] all x ex y (f(y) = x)' % B,
          'f = id reaches every x', doc=True)
        V('two_universal_values_%s' % b, 'ex f:bf<%s>[1->1] all x, y (f(x) = y)' % B,
          'f(x) cannot equal every y', doc=False)
    V('point_strictly_between_bv2', 'ex f:bf<bv[2]>[1->1] ((f(0) = 0) && (f({1}:bv[2]) = 1))',
      'for 0 < P < 1, f(0) = 0 and f(P) = 1 clash where P is 0', doc=False)
    V('point_strictly_between_id_bv2',
      'ex f:bf<bv[2]>[1->1] ((f(0) = 0) && (f({1}:bv[2]) = {1}:bv[2]))',
      'f(0) = 0 and f(P) = P: the identity', doc=True)
    V('step_function_bv1', 'ex f:bf<bv[1]>[1->1] ((f(0) = 0) && (all x ((x != 0) -> (f(x) = 1))))',
      'a step function exists over two elements', doc=True)
    for B in ('bv[2]', 'sbf'):
        V('step_function_%s' % short(B),
          'ex f:bf<%s>[1->1] ((f(0) = 0) && (all x ((x != 0) -> (f(x) = 1))))' % B,
          'no step function once a proper nonzero element exists (f(1) = 1 and f(0) = 0 force f = id)',
          doc=False)

    # ---------------------------------------------------- Skolem and its limits
    sec = 'Skolem and its limits'
    for B in BASES:
        b = short(B)
        V('fixed_universal_%s' % b, 'ex f:bf<%s>[1->1] all x (f(x) = x)' % B,
          'f(x) = x has the solution id, though ex y all x. y = x is false', doc=True,
          section=sec if B == BASES[0] else None)
        V('fixed_universal_value_%s' % b, 'ex y:%s all x (y = x)' % B,
          'no element equals every x', doc=False)
        V('collapse_third_form_%s' % b, 'ex f:bf<%s>[1->1] all x ex z ((f(x) ^ f(z)) = 0)' % B,
          'the false third form of thm:qbc fails on this all-ex shape; z = x makes it true',
          doc=True)
    # no diagonal Skolemization: search an instance where the diagonal is true
    rng = seeded('diagonal')
    found = 0
    while found < 2:
        T = Terms(rng, ['x', 'y', 'f(x)', 'f(y)'], [])
        g = T.term(3, need=['f(x)', 'f(y)'])
        text = 'ex f:bf<bv[1]>[1->1] all x, y (%s = 0)' % g
        diag = 'all z:bv[1] ex t:bv[1] (%s = 0)' % subst(g, {'f(x)': 't', 'f(y)': 't', 'x': 'z', 'y': 'z'})
        if decide(text) or not decide(diag):
            continue
        found += 1
        V('no_diagonal_skolem_%d' % found, text,
          'two applications at independent universals: all z ex t. g(z,z,t,t) holds, the sentence not',
          doc=False)

    # ---------------------------------------------------- the chooser's counterexample
    sec = 'the opening-order counterexample: values named before all openings'
    for B in BASES + ['bv[3]']:
        b = short(B)
        V('two_orders_%s' % b,
          "ex f:bf<%s>[2->1] all v, a ((((v' & a) & f(a,v)) | ((v & a') & f(v,a)')) = 0)" % B,
          'f(1,0) asked 0 through f(a,v) and 1 through f(v,a)\'', doc=False,
          section=sec if B == BASES[0] else None)
        V('two_orders_agree_%s' % b,
          "ex f:bf<%s>[2->1] all v, a ((((v' & a) & f(a,v)) | ((v & a') & f(v,a))) = 0)" % B,
          'both orders ask f(1,0) = 0', doc=True)

    # ---------------------------------------------------- per atom is wrong with an inequation
    sec = 'a finite algebra does not split per atom once an inequation is present'
    V('inequation_couples_atoms', 'ex f:bf<bv[2]>[1->1] all x (((f(x) & x) | {1}:bv[2]) != 0)',
      'true, though at the atom {2} the two-valued problem (0 != 0) is false', doc=True,
      section=sec)
    V('several_inequations_cover',
      "ex f:bf<bv[2]>[1->1] ((f(0) != 0) && (f(0)' != 0) && ((f(0) & {1}:bv[2]) != {1}:bv[2]))",
      'f(0) = {2}: three inequations covered by the two atoms', doc=True)
    V('several_inequations_cover_false',
      "ex f:bf<bv[2]>[1->1] ((f(0) != 0) && (f(0)' != 0) && ((f(0) & {1}:bv[2]) != {1}:bv[2]) && ((f(0) & {2}:bv[2]) != {2}:bv[2]))",
      'four inequations need f(0) to avoid both atoms and be nonzero', doc=False)

    # ---------------------------------------------------- the SBF theorem misprint
    sec = 'attaining 0 and 1 does not make a function simple'
    V('attains_both_not_simple_bv2',
      'ex f:bf<bv[2]>[1->1] ((ex x (f(x) = 0)) && (ex x (f(x) = 1)) && (f(0) != 0) && (f(0) != 1))',
      'f(x) = a\'x | ax\' with a an atom takes 0 and 1 but f(0) = a is neither', doc=True,
      section=sec)
    V('attains_both_simple_bv1',
      'ex f:bf<bv[1]>[1->1] ((ex x (f(x) = 0)) && (ex x (f(x) = 1)) && (f(0) != 0) && (f(0) != 1))',
      'over two elements every coefficient is 0 or 1', doc=False)
    V('simple_iff_meet_join_sbf',
      "ex f:bf<sbf>[1->1] ((ex x (f(x) = 0)) && (ex x (f(x) = 1)) && (f(0) != 0) && (f(0) != 1))",
      'over sbf too: f(x) = p\'x | px\'', doc=True)

    # ---------------------------------------------------- thm:kqelim, second line
    sec = 'thm:kqelim: the universal reading needs the implication outside'
    for B in ('bv[2]', 'sbf'):
        cs = consts_of(B)
        a, c = cs[0], cs[-1]
        phi = '((y & w) = 0)'
        V('kqelim_correct_%s' % short(B),
          '(all f:bf<%s>[1->1] ((f(%s) & f(%s)) = 0)) <-> (all y, w ((ex f:bf<%s>[1->1] ((f(%s) = y) && (f(%s) = w))) -> %s))'
          % (B, a, c, B, a, c, phi),
          'all f. phi(f(a), f(c)) iff phi holds at every value pair some f takes', doc=True,
          verb='valid', section=sec if B == 'bv[2]' else None)
        V('kqelim_misprint_%s' % short(B),
          '(all f:bf<%s>[1->1] ((f(%s) & f(%s)) = 0)) <-> (all y, w ex f:bf<%s>[1->1] ((((f(%s) = y) && (f(%s) = w))) -> %s))'
          % (B, a, c, B, a, c, phi),
          'the printed form (ex f inside) differs', doc=False, verb='valid')

    # ---------------------------------------------------- one application at argument terms
    sec = 'one application at any argument terms (closed form of the CEGAR report)'
    rng = seeded('one-app')
    for B in ('bv[1]', 'bv[2]', 'sbf'):
        cs = consts_of(B)
        for i in range(2):
            T = Terms(rng, ['x'], cs)
            t = T.term(2, need=['x'])
            G2 = Terms(rng, ['x', 'u'], cs)
            g = G2.term(2, need=['x', 'u'])
            text = 'ex f:bf<%s>[1->1] all x (%s = 0)' % (B, subst(g, {'u': 'f(%s)' % t}))
            closed = "all x, z ((((%s ^ %s)' & %s) & %s) = 0)" % (
                t, subst(t, {'x': 'z'}), subst(g, {'u': '0'}), subst(g, {'u': '1', 'x': 'z'}))
            V('one_application_%s_%d' % (short(B), i + 1), '(%s) <-> (%s)' % (text, closed),
              'ex f all x. g(x, f(t(x))) = 0 iff all x, z. t(x)^t(z) g(x,0) g(z,1) = 0',
              doc=True, verb='valid', section=sec if (B == 'bv[1]' and i == 0) else None)

    # ---------------------------------------------------- tests of the book notes
    sec = 'known answers from the book notes'
    for B in ('bv[1]', 'sbf'):
        b = short(B)
        V('chain_of_functions_%s' % b,
          "ex a:bf<%s>[1->1] all c:bf<%s>[2->1] ex d:bf<%s>[2->1] all p, s ((a(p) = p) && (d(p,s) = (a(p) & c(p,s)')))" % (B, B, B),
          'a mixed chain of function quantifiers: d is chosen after c', doc=True,
          section=sec if B == 'bv[1]' else None, timeout=120)
        V('chain_of_functions_early_%s' % b,
          "ex a:bf<%s>[1->1] ex d:bf<%s>[2->1] all c:bf<%s>[2->1] all p, s ((a(p) = p) && (d(p,s) = (a(p) & c(p,s)')))" % (B, B, B),
          'd chosen before c cannot follow it', doc=False, timeout=120)
        V('equal_function_%s' % b, 'all g:bf<%s>[1->1] ex h:bf<%s>[1->1] all x (g(x) = h(x))' % (B, B),
          'h = g', doc=True, verb='valid')
        V('equal_function_first_%s' % b, 'ex h:bf<%s>[1->1] all g:bf<%s>[1->1] all x (g(x) = h(x))' % (B, B),
          'one h for all g fails', doc=False)
    for B in ('bv[1]', 'bv[2]', 'sbf'):
        b = short(B)
        V('interval_of_functions_%s' % b,
          "ex f:bf<%s>[2->1] all a, c, r, p ((((a & r) & (p & f(r,p)')) = 0) && (((c & r') & f(r,p)) = 0))" % B,
          'r & p <= f(r,p) <= r has solutions', doc=True, timeout=120)
        V('interval_of_functions_all_%s' % b,
          "all f:bf<%s>[2->1] ((all a, c, r, p ((((a & r) & (p & f(r,p)')) = 0) && (((c & r') & f(r,p)) = 0))) -> (all r, p (((r & p) <= f(r,p)) && (f(r,p) <= r))))" % B,
          'and every solution lies between r & p and r', doc=True, verb='valid', timeout=120)
    V('joint_check', "ex x:bv[2], y:bv[2], z:bv[2] ((x = y) && (y = z) && (z = x'))",
      'every two of the equations are satisfiable, the three together are not', doc=False)
    for B in ('bv[2]', 'sbf'):
        V('constant_per_input_%s' % short(B), 'all i ex f:bf<%s>[1->1] all x (f(x) = i)' % B,
          'a constant function per input', doc=True, verb='valid')
        V('constant_for_all_inputs_%s' % short(B), 'ex f:bf<%s>[1->1] all i all x (f(x) = i)' % B,
          'one function for every input fails', doc=False)

    # ---------------------------------------------------- all f in front of one atom
    sec = 'all f in front of one atom: the join over the 0/1 coefficient vectors'
    rng = seeded('all-f-one-atom')
    for B in ('bv[2]', 'sbf'):
        for i in range(2):
            T = Terms(rng, ['u', 'w'], consts_of(B))
            e = T.term(2, need=['u', 'w'])
            lhs = 'all f:bf<%s>[1->1] (%s = 0)' % (B, subst(e, {'u': 'f(0)', 'w': 'f(1)'}))
            rhs = '((fex u:%s (fex w:%s %s)) = 0)' % (B, B, e)
            V('all_f_one_atom_%s_%d' % (short(B), i + 1), '(%s) <-> %s' % (lhs, rhs),
              'all f. E(f(0), f(1)) = 0 iff fex u fex w E(u, w) = 0', doc=True, verb='valid',
              section=sec if (B == 'bv[2]' and i == 0) else None)

    # ---------------------------------------------------- the remark after thm:7.6
    sec = 'thm:7.6: a constant function decides; a function between the bounds need not solve'
    for B in ('bv[1]', 'bv[2]', 'sbf'):
        V('constant_decides_%s' % short(B), "ex f:bf<%s>[1->1] all x, y ((f(x)' & f(y)) = 0)" % B,
          'g = y1\' y2 at two universal points: a constant f solves it', doc=True,
          section=sec if B == 'bv[1]' else None)
        V('between_bounds_not_solution_%s' % short(B),
          "all f:bf<%s>[1->1] (((f(0) = 0) && (f(1) = 1)) -> (all x, y ((f(x)' & f(y)) = 0)))" % B,
          'f = id lies between the bounds of the remark and is no solution', doc=False, verb='valid')

    # ---------------------------------------------------- permuted arguments under universals (B7)
    sec = 'f(x,y) beside f(y,x) under all x, y: components on the bitstrings'
    rng = seeded('b7')
    for B in ('bv[1]', 'bv[2]', 'sbf'):
        n = {True: 0, False: 0}
        while min(n.values()) < 1:
            T = Terms(rng, ['x', 'y', 'f(x,y)', 'f(y,x)'], consts_of(B), pconst=0.1)
            g = T.term(3, need=['f(x,y)', 'f(y,x)'])
            text = 'ex f:bf<%s>[2->1] all x, y (%s = 0)' % (B, g)
            r = decide(text)
            if n[r]:
                continue
            n[r] += 1
            V('permuted_args_%s_%s' % (short(B), 't' if r else 'f'), text,
              'one equation in f(x,y) and f(y,x)', section=sec if (B == 'bv[1]' and sum(n.values()) == 1) else None)

    # ---------------------------------------------------- nested tuples with one inequation ((A, W) rule)
    sec = 'functions at nested tuples with one inequation (the (A, W) rule)'
    rng = seeded('aw')
    for B in ('bv[1]', 'bv[2]'):
        n = {True: 0, False: 0}
        while min(n.values()) < 2:
            T = Terms(rng, ['x', 'y', 'f(x)', 'g(x,y)'], consts_of(B), pconst=0.1)
            p = T.term(2, need=['g(x,y)'])
            q = T.term(2, need=['f(x)', 'g(x,y)'])
            q1, q2 = rng.choice(['fex', 'fall']), rng.choice(['fex', 'fall'])
            text = 'ex f:bf<%s>[1->1] ex g:bf<%s>[2->1] ((all x, y (%s = 0)) && (((%s x (%s y %s))) != 0))' % (
                B, B, p, q1, q2, q)
            r = decide(text)
            if n[r] >= 2:
                continue
            n[r] += 1
            V('nested_inequation_%s_%d%s' % (short(B), n[r], 't' if r else 'f'), text,
              'f(x), g(x,y): an equation under all x, y and one inequation with %s x %s y' % (q1, q2),
              section=sec if (B == 'bv[1]' and sum(n.values()) == 1) else None)

    # ---------------------------------------------------- symmetric and monotone, written with fex
    sec = 'constraints "for all bitstrings" are joins (fex), not meets'
    for B in ('bv[1]', 'bv[2]', 'sbf'):
        b = short(B)
        V('symmetric_by_fex_%s' % b,
          'all f:bf<%s>[2->1] (((fex x (fex y (f(x,y) ^ f(y,x)))) = 0) <-> (all x, y (f(x,y) = f(y,x))))' % B,
          'symmetry of f is one equation with fex', doc=True, verb='valid',
          section=sec if B == 'bv[1]' else None)
        V('symmetric_by_fall_%s' % b,
          'all f:bf<%s>[2->1] (((fall x (fall y (f(x,y) ^ f(y,x)))) = 0) <-> (all x, y (f(x,y) = f(y,x))))' % B,
          'with fall in place of fex it is not', doc=False, verb='valid')
        V('monotone_by_fex_%s' % b,
          "all f:bf<%s>[2->1] (((fex y (f(0,y) & f(1,y)')) = 0) <-> (all y (f(0,y) <= f(1,y))))" % B,
          'monotone in the first argument is one equation with fex', doc=True, verb='valid')


def subst(text, m):
    """Replace whole variable tokens (one letter and digits) and other keys."""
    import re
    keys = sorted(m, key=len, reverse=True)
    pat = '|'.join(re.escape(k) if not re.fullmatch(r'[a-z][0-9]*', k)
                   else r'(?<![A-Za-z0-9_{])' + re.escape(k) + r'(?![A-Za-z0-9_(])'
                   for k in keys)
    return re.sub(pat, lambda mo: m[mo.group(0)], text)


def type_elements(text, B):
    """Give every untyped element binder of a template the type B."""
    import re

    def fix(mo):
        q, names = mo.group(1), mo.group(2)
        vs = []
        for n in names.split(','):
            n = n.strip()
            vs.append(n if ':' in n else '%s:%s' % (n, B))
        return '%s %s ' % (q, ', '.join(vs))
    return re.sub(r'\b(ex|all) ((?:[a-z][0-9]*(?::[^ ,]+)?)(?:, *[a-z][0-9]*(?::[^ ,]+)?)*) ',
                  fix, text)
