#!/usr/bin/env python3
"""The fixed points of the basic form  G phi && GF psi && FG !chi  on small finite games.

Compares four computations of the set of states from which the controller wins:
  paper     W, T, U without exits (sufficient, not necessary)
  exits     the same three, repeated, with Pre(X) replaced by Pre(X u Z), Z what is already won
  nested    one formula: U = mu U. phi & (Pre(U) | nu T. mu W. phi & !chi & ((psi & Pre(T|U)) | (!psi & Pre(W|U))))
  (and, as a check of the check, the same with phi left out inside W: that one claims wins
  that are none)
  parity    the classical three-priority formula  mu X. nu Y. mu Z. ...
against a referee that shares no code with them: it tries every positional strategy and
looks at the cycles of the graph that is left (parity games are positionally determined).

A game: states 0..n-1 (a state is a complete window), inputs 0..I-1 chosen by the
environment, then outputs 0..O-1 chosen by the controller; delta[s][i][o] is the next
state. phi, psi, chi are sets of states. A play wins when every state is in phi, chi holds
at finitely many of its states and psi at infinitely many.
No Tau code is used or run here. design_referee.py applies these computations to the
games that Tau texts of the basic form describe.
"""
import itertools, random, sys

def pre(game, X):
    n, I, O, delta = game
    return frozenset(s for s in range(n)
                     if all(any(delta[s][i][o] in X for o in range(O)) for i in range(I)))

def lfp(f):
    X = frozenset()
    while True:
        Y = f(X)
        if Y == X: return X
        X = Y

def gfp(f, top):
    X = top
    while True:
        Y = f(X)
        if Y == X: return X
        X = Y

def paper(game, phi, psi, chi):
    n = game[0]; S = frozenset(range(n))
    def W(T):
        return lfp(lambda Wm: frozenset(s for s in phi - chi
                   if (s in psi and s in pre(game, T)) or (s not in psi and s in pre(game, Wm))))
    T = gfp(W, S)
    U = lfp(lambda Uk: frozenset(s for s in phi if s in T or s in pre(game, Uk)))
    return U, T

def exits(game, phi, psi, chi):
    n = game[0]; S = frozenset(range(n))
    Z = frozenset(); rounds = 0
    while True:
        rest = S - Z
        def W(T):
            return lfp(lambda Wm: frozenset(s for s in (phi - chi) & rest
                       if (s in psi and s in pre(game, T | Z)) or (s not in psi and s in pre(game, Wm | Z))))
        T = gfp(W, rest)
        U = lfp(lambda Uk: frozenset(s for s in phi & rest if s in T or s in pre(game, Uk | Z)))
        rounds += 1
        if not U: return Z, rounds
        Z = Z | U

def nested(game, phi, psi, chi):
    n = game[0]; S = frozenset(range(n))
    def step(U):
        def W(T):
            return lfp(lambda Wm: frozenset(s for s in phi - chi
                       if (s in psi and s in pre(game, T | U)) or (s not in psi and s in pre(game, Wm | U))))
        T = gfp(W, S)
        return frozenset(s for s in phi if s in pre(game, U) or s in T)
    return lfp(step)

def nested_phi_outside_only(game, phi, psi, chi):
    """The formula with phi only outside: unsound."""
    n = game[0]; S = frozenset(range(n))
    def step(U):
        def W(T):
            return lfp(lambda Wm: frozenset(s for s in S - chi
                       if (s in psi and s in pre(game, T | U)) or (s not in psi and s in pre(game, Wm | U))))
        T = gfp(W, S)
        return frozenset(s for s in phi if s in pre(game, U) or s in T)
    return lfp(step)

def parity(game, phi, psi, chi):
    n = game[0]; S = frozenset(range(n))
    def F(X, Y, Z):
        return frozenset(s for s in phi if
                         (s in chi and s in pre(game, X)) or
                         (s not in chi and s in psi and s in pre(game, Y)) or
                         (s not in chi and s not in psi and s in pre(game, Z)))
    return lfp(lambda X: gfp(lambda Y: lfp(lambda Z: F(X, Y, Z)), S))

def referee(game, phi, psi, chi):
    """Winning states by trying every positional strategy (state, input) -> output."""
    n, I, O, delta = game
    win = set()
    for choice in itertools.product(range(O), repeat=n * I):
        succ = [set(delta[s][i][choice[s * I + i]] for i in range(I)) for s in range(n)]
        reach = []                                   # reach[s]: states reachable in >= 1 step
        for s in range(n):
            seen, todo = set(), list(succ[s])
            while todo:
                t = todo.pop()
                if t not in seen:
                    seen.add(t); todo.extend(succ[t])
            reach.append(seen)
        for s in range(n):
            if s in win: continue
            R = reach[s] | {s}
            if not R <= phi: continue
            if any(t in chi and t in reach[t] for t in R): continue       # a chi on a cycle
            quiet = R - psi                                               # a cycle without psi
            bad = False
            for t in quiet:
                seen, todo = set(), [u for u in succ[t] if u in quiet]
                while todo:
                    u = todo.pop()
                    if u == t: bad = True; break
                    if u not in seen:
                        seen.add(u); todo.extend(v for v in succ[u] if v in quiet)
                if bad: break
            if not bad: win.add(s)
    return frozenset(win)

def the_example():
    """One bit b, starts at 0; safety b = b_old | i; chi: b rises; psi: true.
    States: 0 = (b_old,b) = (0,0), 1 = (0,1), 2 = (1,1), 3 = a state where the safety is broken."""
    n, I, O = 4, 2, 2
    delta = [[[0, 3], [3, 1]],      # from (0,0): i=0 -> b must be 0; i=1 -> b must be 1
             [[3, 2], [3, 2]],      # from (0,1): b must stay 1
             [[3, 2], [3, 2]],      # from (1,1)
             [[3, 3], [3, 3]]]
    game = (n, I, O, delta)
    phi, psi, chi = frozenset({0, 1, 2}), frozenset({0, 1, 2, 3}), frozenset({1})
    return game, phi, psi, chi

def show(name, X): print(f"  {name:8s} {sorted(X)}")

def main():
    game, phi, psi, chi = the_example()
    print("The one-bit example (state 0 is the start, b_old = b = 0):")
    U, T = paper(game, phi, psi, chi)
    show("paper T", T); show("paper U", U)
    Z, rounds = exits(game, phi, psi, chi)
    show("exits", Z); print(f"  (exits needed {rounds} rounds, the last one empty)")
    show("nested", nested(game, phi, psi, chi))
    show("parity", parity(game, phi, psi, chi))
    show("referee", referee(game, phi, psi, chi))

    # Exhaustive: three states, two inputs, ONE output (the controller has no choice at all).
    n, I, O = 3, 2, 1
    total = diff_paper = diff_exits = diff_nested = diff_parity = unsound = false_wins = 0
    subsets = [frozenset(c) for r in range(n + 1) for c in itertools.combinations(range(n), r)]
    for flat in itertools.product(range(n), repeat=n * I):
        delta = [[[flat[s * I + i]] for i in range(I)] for s in range(n)]
        game = (n, I, O, delta)
        for phi in subsets:
            for psi in subsets:
                for chi in subsets:
                    ref = referee(game, phi, psi, chi)
                    total += 1
                    U, _ = paper(game, phi, psi, chi)
                    if U != ref: diff_paper += 1
                    if not U <= ref: unsound += 1
                    if exits(game, phi, psi, chi)[0] != ref: diff_exits += 1
                    if nested(game, phi, psi, chi) != ref: diff_nested += 1
                    if parity(game, phi, psi, chi) != ref: diff_parity += 1
                    if not nested_phi_outside_only(game, phi, psi, chi) <= ref: false_wins += 1
    print(f"All games with 3 states, 2 inputs, 1 output: {total}")
    print(f"  paper differs from the referee in {diff_paper} (of these it claims a win that is none: {unsound})")
    print(f"  exits {diff_exits}, nested {diff_nested}, parity {diff_parity} differ")
    print(f"  the nested formula with phi left out inside W claims a win that is none in {false_wins}")

    # Two states: exhaustive with two outputs.
    n, I, O = 2, 2, 2
    total = diff_paper = diff_other = 0
    subsets = [frozenset(c) for r in range(n + 1) for c in itertools.combinations(range(n), r)]
    for flat in itertools.product(range(n), repeat=n * I * O):
        delta = [[[flat[(s * I + i) * O + o] for o in range(O)] for i in range(I)] for s in range(n)]
        game = (n, I, O, delta)
        for phi in subsets:
            for psi in subsets:
                for chi in subsets:
                    ref = referee(game, phi, psi, chi); total += 1
                    if paper(game, phi, psi, chi)[0] != ref: diff_paper += 1
                    if (exits(game, phi, psi, chi)[0] != ref or nested(game, phi, psi, chi) != ref
                            or parity(game, phi, psi, chi) != ref): diff_other += 1
    print(f"All games with 2 states, 2 inputs, 2 outputs: {total}; paper differs in {diff_paper}, the others in {diff_other}")

    # Random games with a real choice for the controller.
    rnd = random.Random(1229)
    trials = int(sys.argv[1]) if len(sys.argv) > 1 else 20000
    diff_paper = diff_other = unsound = 0
    for _ in range(trials):
        n = rnd.choice([3, 4]); I = 2; O = 2
        delta = [[[rnd.randrange(n) for _ in range(O)] for _ in range(I)] for _ in range(n)]
        game = (n, I, O, delta)
        pick = lambda p: frozenset(s for s in range(n) if rnd.random() < p)
        phi, psi, chi = pick(0.85), pick(0.5), pick(0.35)
        ref = referee(game, phi, psi, chi)
        U, _ = paper(game, phi, psi, chi)
        if U != ref: diff_paper += 1
        if not U <= ref: unsound += 1
        if (exits(game, phi, psi, chi)[0] != ref or nested(game, phi, psi, chi) != ref
                or parity(game, phi, psi, chi) != ref): diff_other += 1
    print(f"{trials} random games with 3 or 4 states, 2 inputs, 2 outputs (seed 1229):")
    print(f"  paper differs in {diff_paper} (unsound in {unsound}); exits, nested or parity differ in {diff_other}")

if __name__ == "__main__":
    main()
