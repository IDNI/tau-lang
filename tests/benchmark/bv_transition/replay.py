"""Compare every output of the SDK helper to independent integer rules."""
import argparse
import csv
from pathlib import Path
import random
import subprocess
import sys
from time import perf_counter_ns
import wide

HERE = Path(__file__).resolve().parent
MAX = (1 << 24) - 1


def swap(state, event):
    direction, amount, limit = event
    if direction > 1:
        return state
    x, y = state[::1-2*direction]
    if not amount or x + amount > MAX:
        return state
    # Find the greatest payout satisfying the adjusted reserve inequality.
    lo, hi = 0, y
    while hi - lo > 1:
        b = (lo + hi) // 2
        if 997 * amount * (y - b) >= 1000 * x * b:
            lo = b
        else:
            hi = b
    if lo < max(1, limit):
        return state
    residual = 997 * amount * (y-lo) - 1000 * x * lo
    delta = (x+amount) * (y-lo) - x*y
    assert 0 <= residual < 1000*x + 997*amount
    assert 1000*delta == residual + 3*amount*(y-lo)
    assert delta > 0 and y-lo > 0
    return (x+amount, y-lo)[::1-2*direction]


def charter(state, event):
    bank, paid, base, paused, epoch, cap = state
    op, votes, value, target = event
    if votes > 5 or target != epoch + (op == 3):
        return state
    if paused:
        if op == 2 and votes == 5:
            paused = 0
    elif op == 1 and votes >= 4:
        paused = 1
    elif op == 3 and votes >= 4:
        base, epoch = paid, target
    elif op in (4, 5) and votes == 5:
        new = cap + (value if op == 4 else -value)
        if 1 <= new <= 150:
            cap = new
    elif op == 0 and votes >= 3 and value <= cap:
        if bank-value >= 250 and paid+value <= base+200:
            bank, paid = bank-value, paid+value
    assert bank + paid == 1000 and bank >= 250 and 0 <= paid-base <= 200
    return bank, paid, base, paused, epoch, cap


def grant(state, event):
    bank, pending, paid, now, start = state
    op, votes, value, authorized = event
    if pending and now-start >= 3:
        bank, pending = bank+pending, 0
    elif op == 0:
        now = min(MAX, now+1)
    elif op == 1 and not pending and votes in (4, 5) and now+5 <= MAX:
        if 0 < value <= 250 and bank-value >= 250:
            pending, bank, start = value, bank-value, now+2
    elif op == 2 and authorized == 1 and 0 <= now-start < 3:
        paid, pending = paid+pending, 0
    assert bank + pending + paid == 1000 and bank >= 250
    return bank, pending, paid, now, start


def counter(state, event):
    return ((state[0] + {0: 1, 1: -1}.get(event[0], 0)) % 16,)


def transfer(state, event):
    bank, held = state
    if event[0] == 1 and bank:
        return bank-1, held+1
    if event[0] and held:
        return bank+held, 0
    return state


def nonlinear(state, event):
    x, u = state[0], event[0]
    if u < 3:
        return (x//u if u else 7,)
    return (x % u if u < 6 else x*u % 8,)


def payout(state, event):
    direction, amount, bid, minimum = event
    if direction > 1 or not amount:
        return state
    x, y = state[::1-2*direction]
    due = (997*amount*y) // (1000*x + 997*amount)
    if bid != due or due < max(1, minimum) or x+amount > wide.MAX:
        return state
    assert 0 < due < y and (x+amount)*(y-due) > x*y
    return (x+amount, y-due)[::1-2*direction]


TICK, FUND, CLAIM = (0, 0, 0, 0), (1, 4, 100, 0), (2, 0, 0, 1)
X, Y = wide.INITIAL
CASES = {
    counter: (4, (5,), [(0,), (1,), (2,)]),
    transfer: (2, (3, 0), [(i,) for i in [1, 1, 1, 1, 1, 0, 2, 0]*4]),
    nonlinear: (3, (7,), [(i,) for i in [1, 2, 4, 7, 3, 5, 0, 6]*4]),
    swap: (64, (1000000, 2000000), [
        (0, 10000, 19744), (0, 10000, 19743), (1, 19743, 0), (1, 1, 0),
        (0, 0, 0), (0, 2**64-1, 0), (2, 1, 0), (1, MAX-2000000, 0),
        (0, MAX, 0), (1, 1, 0), (1, 1, 2**64-1)]),
    charter: (24, (1000, 0, 0, 0, 0, 100), [
        (0, 3, 100, 0), (1, 4, 0, 0), (0, 5, 1, 0), (2, 4, 0, 0),
        (2, 5, 0, 0), (4, 5, 50, 0), (4, 5, 1, 0), (0, 3, 101, 0),
        (0, 3, 100, 0), (3, 4, 0, 1), (5, 5, 25, 1), (0, 3, 125, 1),
        (3, 5, 0, 1), (0, 3, 25, 0), (0, 6, 25, 1), (5, 5, 125, 1)]),
    grant: (24, (1000, 0, 0, 0, 0), [
        FUND, CLAIM, TICK, TICK, (2, 0, 0, 0), CLAIM, CLAIM, FUND,
        TICK, TICK, TICK, TICK, TICK, CLAIM, CLAIM, (1, 3, 250, 0),
        (1, 5, 251, 0), FUND, TICK, TICK, TICK, TICK, CLAIM]),
    # The first bid that can settle has zero remainder.
    payout: (64, wide.INITIAL, [
        (0, X, X-1, 0), (0, X, X+1, 0), (0, X, X, X+1),
        (0, X, X, X), (0, wide.MAX, 1, 0), (1, 0, 0, 0),
        (1, 1, 1, 0), (0, 1, 0, 0), (2, 1, 1, 0)]),
}


def trace(fn, count):
    rng = random.Random(73929)
    _, state, prefix = CASES[fn]
    events, expected = [], [state]
    for k in range(count):
        if k < len(prefix):
            event = prefix[k]
        elif fn is swap:
            event = (rng.choice([0, 1, k % 2, k % 11]),
                     rng.randrange(1, 100001), rng.choice([0, 0, 1, 99999]))
        elif fn is charter:
            kind = rng.choice([0, 0, 0, 1, 2, 3, 4, 5, 6])
            event = (kind, rng.randrange(2, 7), rng.randrange(1, 152),
                     state[4] + (kind == 3) + (k % 13 == 0))
        elif fn is grant:
            event = rng.choice([TICK, TICK, FUND, CLAIM, (1, 5, 1, 0), (3, 5, MAX, 1)])
        elif fn is payout:
            d = rng.randrange(2)
            x, y = state[::1-2*d]
            room = wide.MAX - x
            a = rng.choice([min(wide.MAX, room+1), room, rng.randrange(room+1),
                            rng.getrandbits(64), 2**rng.randrange(64)])
            q = (997*a*y) // (1000*x + 997*a)
            b = rng.choice([q, q, q, q+1, max(0, q-1), rng.getrandbits(64)])
            event = d, a, b, rng.choice([0, q, q+1])
        else:
            event = (rng.randrange(3),)
        events.append(event)
        state = fn(state, event)
        expected.append(state)
    return events, expected


def invoke(binary, mode, width, spec, events, expected):
    payload = spec + '\n' + ''.join(' '.join(map(str, e))+'\n' for e in events)
    start = perf_counter_ns()
    proc = subprocess.run([binary, mode, str(width)], input=payload, text=True,
                          capture_output=True, timeout=30 if mode == 'tau' else 60)
    wall = perf_counter_ns() - start
    if proc.returncode:
        raise RuntimeError((proc.returncode, proc.stderr[-600:], proc.stdout[-300:]))
    lines = proc.stdout.splitlines()
    actual = [tuple(map(int, s.split()[1:])) for s in lines if s.startswith('out ')]
    if len(actual) != len(expected):
        raise ValueError((len(actual), len(expected)))
    for k, (got, want) in enumerate(zip(actual, expected)):
        if got != want:
            raise ValueError((mode, k, got, want))
    times, = [s for s in lines if s.startswith('times ')]
    return (*map(int, times.split()[1:]), wall)


def source(fn):
    text = wide.generate() if fn is payout else (HERE / (fn.__name__+'.tau')).read_text()
    return ' '.join(text.split())


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('binary', type=Path)
    ap.add_argument('--pairs', type=int, default=1)
    ap.add_argument('--ticks', type=int, default=16384)
    ap.add_argument('--only', choices=[fn.__name__ for fn in CASES])
    ap.add_argument('--control-repeats', type=int, default=1,
                    help='repeat each short input sequence without resetting state')
    ap.add_argument('--ground', action='store_true', help='check each directed transition in Tau')
    ap.add_argument('--symbolic', action='store_true', help='also try full interpreter on large examples')
    args = ap.parse_args()
    if min(args.pairs, args.ticks, args.control_repeats) < 1 or not __debug__:
        ap.error('use positive counts and enable assertions')
    writer = csv.writer(sys.stdout)
    writer.writerow(['example', 'mode', 'pair', 'events', 'changes', 'parse_ns',
                     'setup_ns', 'run_ns', 'process_ns'])
    for fn, (width, initial, prefix) in CASES.items():
        name = fn.__name__
        if args.only and args.only != name:
            continue
        spec = source(fn)
        small = fn in (counter, transfer, nonlinear)
        n = min(32, args.ticks) if small else args.ticks
        events, expected = trace(fn, n)
        if small and args.control_repeats > 1:
            events *= args.control_repeats
            expected = [initial]
            for event in events:
                expected.append(fn(expected[-1], event))
            n = len(events)
        changes = sum(a != b for a, b in zip(expected, expected[1:]))
        for k in range(args.pairs):
            modes = ['plan', 'tau'] if small else ['plan']
            for mode in modes[::1-2*(k % 2)]:
                dt = invoke(args.binary.resolve(), mode, width, spec, events, expected)
                writer.writerow([name, mode, k, n, changes, *dt])
                sys.stdout.flush()
        if small:
            continue
        if args.ground:
            for j, e in enumerate(events[:len(prefix)]):
                # Leave the output unknown. Ask Tau for exactly one assignment.
                step = 'always ' + spec.split('always ')[1]
                for i, v in enumerate(expected[j], 1):
                    step = step.replace(f'o{i}[t-1]', '{'+str(v)+'}')
                for i, v in enumerate(e, 1):
                    step = step.replace(f'i{i}[t]', '{'+str(v)+'}')
                dt = invoke(args.binary.resolve(), 'tau', width, step, [], [expected[j+1]])
                writer.writerow([name, 'ground', j, 1, int(expected[j]!=expected[j+1]), *dt])
                sys.stdout.flush()
        if args.symbolic:
            try:
                dt = invoke(args.binary.resolve(), 'tau', width, spec, events[:1], expected[:2])
            except subprocess.TimeoutExpired:
                writer.writerow([name, 'tau_timeout', 0, 1, '', '', '', '', ''])
            else:
                writer.writerow([name, 'tau', 0, 1, int(initial != expected[1]), *dt])
            sys.stdout.flush()


if __name__ == '__main__':
    main()
