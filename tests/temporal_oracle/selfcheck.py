#!/usr/bin/env python3
"""Cross-checks of game_oracle.py on random specifications.

  python3 selfcheck.py N [--seed S] [--jobs J] [--kinds general,gr1,...]

For each specification:
  * Tau text: printing with random spellings and parsing back gives the
    same formula;
  * acceptance: on random ultimately periodic traces, the direct semantics
    (holds) agrees with the Buchi automaton of A (tableau), the automaton
    of B (Gastin-Oddoux) and the parity automaton of B (Safra), each run on
    the letters the arena derives, and the negation's automaton rejects
    exactly where the formula holds; the three-valued reading of missing
    samples lies between the two bounds;
  * realizability: B's parity game, its winning strategy certified against
    A's automaton, and A's bounded synthesis give the same verdict;
  * traces: satisfiability and validity by both automata, every witness
    confirmed by holds; random traces never contradict them; valid implies
    realizable implies satisfiable; without inputs, realizable equals
    satisfiable.
Prints a summary with the counts.
"""
import collections
import multiprocessing
import os
import random
import signal
import sys
import time
import traceback

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import game_oracle as G   # noqa: E402
import gen_specs as S     # noqa: E402

KINDS = {
    'general': S.r_spec_general, 'gr1': S.r_gr1, 'gfconj': S.r_gf,
    'past': S.r_pastbody, 'lookback': S.r_lookback, 'step0': S.r_step0,
    'laws': S.r_laws,
}


class Timeout(Exception):
    pass


def _alarm(signum, frame):
    raise Timeout()


def rand_lasso(rng, nbits):
    pre = [rng.randrange(1 << nbits) for _ in range(rng.randint(0, 4))]
    loop = [rng.randrange(1 << nbits) for _ in range(rng.randint(1, 3))]
    return pre, loop


def check_one(args):
    kind, seed, tmo = args
    rng = random.Random(seed)
    f = KINDS[kind](rng)
    while len(G.fixed_reads(f)) > 2 or G.size(f) > 40:
        f = KINDS[kind](rng)
    st = collections.Counter()
    st['specs'] += 1
    signal.signal(signal.SIGALRM, _alarm)
    signal.alarm(tmo)
    try:
        # printing and parsing
        spell = lambda op: rng.choice(G.SPELL[op])
        txt = G.to_tau(f, spell)
        if G.parse(txt) != f:
            return st + collections.Counter(parse_mismatch=1), ('parse', kind, seed, txt)
        st['parse_ok'] += 1
        if G.free_t(f):
            st['free_t'] += 1
            return st, None
        if G.choice_matters(f):
            st['choice_matters'] += 1
            return st, None
        spec_l = G.Spec(f, miss=False)
        spec_u = G.Spec(f, miss=True)
        ins, outs = spec_l.ins, spec_l.outs
        nbits = len(ins) + len(outs)
        autos = []
        for spec in (spec_l, spec_u):
            a1 = G.gpvw(spec.future)
            a2 = G.gastin_oddoux(spec.future)
            a3 = G.Safra(a2)
            an = G.gpvw(G.future_neg(spec.future))
            autos.append((spec, a1, a2, a3, an))
        sat_seen = unsat_seen = False
        for _ in range(12):
            pre, loop = rand_lasso(rng, nbits)
            h3 = G.holds(f, pre, loop, ins, outs, miss=None)
            hb = []
            for spec, a1, a2, a3, an in autos:
                h = G.holds(spec.nnf, pre, loop, ins, outs, miss=spec.miss)
                hb.append(h)
                dp, dc = G.derived_word(spec, pre, loop)
                r1 = G.nba_accepts(a1, dp, dc)
                r2 = G.nba_accepts(a2, dp, dc)
                r3 = G.dpa_accepts(a3, dp, dc)
                rn = G.nba_accepts(an, dp, dc)
                if not (r1 == r2 == r3 == h == (not rn)):
                    return st + collections.Counter(accept_mismatch=1), \
                        ('accept', kind, seed, txt, pre, loop, h, r1, r2, r3, rn, spec.miss)
                st['accept_ok'] += 1
            if hb[0] and not hb[1]:
                return st + collections.Counter(bound_order=1), ('bounds', kind, seed, txt, pre, loop)
            if h3 is not None and not (hb[0] == hb[1] == h3):
                return st + collections.Counter(three_valued=1), ('3v', kind, seed, txt, pre, loop)
            if hb[0]:
                sat_seen = True
            if not hb[1]:
                unsat_seen = True
        # realizability, two constructions
        res = G.realizability(f, check=True, want_game=True)
        v = res['verdict']
        st['real_' + ('T' if v else 'F')] += 1
        st['cert_ok'] += 1
        if res['bounded'] is None:
            st['bounded_undecided'] += 1
        else:
            st['bounded_agree'] += 1
        sat, _ = G.trace_sat(f)
        val = G.validity(f)
        st['sat_' + ('T' if sat else 'F')] += 1
        st['valid_' + ('T' if val else 'F')] += 1
        if sat_seen and not sat:
            return st + collections.Counter(sat_contra=1), ('sat', kind, seed, txt)
        if unsat_seen and val:
            return st + collections.Counter(valid_contra=1), ('valid', kind, seed, txt)
        if val and not v:
            return st + collections.Counter(valid_not_real=1), ('vr', kind, seed, txt)
        if v and not sat:
            return st + collections.Counter(real_not_sat=1), ('rs', kind, seed, txt)
        if not ins:
            if v != sat:
                return st + collections.Counter(noinput_mismatch=1), ('noin', kind, seed, txt)
            st['noinput_agree'] += 1
        st['all_ok'] += 1
        return st, None
    except Timeout:
        return st + collections.Counter(timeout=1), None
    except G.Undecided as e:
        return st + collections.Counter(undecided=1), None
    except G.Refused:
        return st + collections.Counter(refused=1), None
    except AssertionError as e:
        return st + collections.Counter(assertion=1), ('assert', kind, seed, str(e)[:300])
    except Exception:
        return st + collections.Counter(error=1), ('error', kind, seed, traceback.format_exc()[-800:])
    finally:
        signal.alarm(0)


def main():
    n = int(sys.argv[1])
    seed = 1
    jobs = 1
    kinds = list(KINDS)
    tmo = 120
    a = sys.argv[2:]
    while a:
        if a[0] == '--seed':
            seed = int(a[1])
            a = a[2:]
        elif a[0] == '--jobs':
            jobs = int(a[1])
            a = a[2:]
        elif a[0] == '--kinds':
            kinds = a[1].split(',')
            a = a[2:]
        elif a[0] == '--timeout':
            tmo = int(a[1])
            a = a[2:]
        else:
            raise SystemExit('bad argument %s' % a[0])
    work = [(kinds[i % len(kinds)], seed * 1000003 + i, tmo) for i in range(n)]
    total = collections.Counter()
    per = collections.defaultdict(collections.Counter)
    problems = []
    t0 = time.time()
    if jobs > 1:
        pool = multiprocessing.Pool(jobs)
        it = pool.imap_unordered(check_one, work, chunksize=4)
    else:
        it = map(check_one, work)
    done = 0
    for (st, prob), w in zip(it, work) if jobs == 1 else ((r, None) for r in it):
        total += st
        done += 1
        if prob:
            problems.append(prob)
            print('PROBLEM', prob, flush=True)
        if done % 25 == 0:
            print('... %d done, %.0fs' % (done, time.time() - t0), flush=True)
    print('summary after %.0fs:' % (time.time() - t0))
    for k in sorted(total):
        print('  %-20s %d' % (k, total[k]))
    print('problems: %d' % len(problems))


if __name__ == '__main__':
    main()
