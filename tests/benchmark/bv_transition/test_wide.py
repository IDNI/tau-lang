"""Directed regression for the generated price predicate, before SDK parsing."""
import re
import unittest

import wide


class Price(unittest.TestCase):
    def test_quotes(self):
        # Interpret this generator's fixed arithmetic vocabulary as integers.
        # The SDK replay separately exercises parsing, policy and both directions.
        def compile_guard(text):
            text = re.sub(r'\{(\d+)\}:bv\[64\]', r'\1', text)
            return compile(text.replace('/', '//').replace('=', '=='),
                           '<price>', 'eval')

        guards = [compile_guard(g) for g in wide.payout('x', 'y', 'a', 'q')]
        m = wide.MAX
        for x, y, a in [(997, 1997, 997), (1, m, m-1), (m-1, m, 1),
                        (m//2, m, m//2), (m//2, 4, m//2), (2**37, 2**39, 2**37)]:
            due = (997*a*y) // (1000*x + 997*a)
            for q in {due-1, due, due+1, 1, y-1, 2**38}:
                if not 0 < q < y:
                    continue
                with self.subTest(x=x, y=y, a=a, q=q):
                    values = dict(x=x, y=y, a=a, q=q)
                    ok = all(eval(g, {'__builtins__': {}}, values) for g in guards)
                    self.assertEqual(ok, q == due)
