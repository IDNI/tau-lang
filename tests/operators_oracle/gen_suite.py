#!/usr/bin/env python3
"""Writes tests/repl/commands/test_repl-operators_independent.cmake.

    python3 -I gen_suite.py [--check] [--tsv FILE]

Every T and F is computed by oracle.py from the text of the command that Tau receives. A refusal and an answer about
time say in the case why they are right. The random cases are seeded, so the file is the same on every run; --check
compares it with the one on disk. --tsv writes `command<tab>answer` lines as well.
"""
import os, random, re, sys, time
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import oracle  # noqa: E402

OUT = os.path.join(HERE, '..', 'repl', 'commands', 'test_repl-operators_independent.cmake')
slow = []           # (seconds, name)
cases = []          # (group, name, note, command, answer or None, regex of a refusal)


unknown = [a for a in sys.argv[1:] if a not in ('--check', '--tsv')]
if unknown['--tsv' in sys.argv:]:
    sys.exit('gen_suite.py [--check] [--tsv FILE]: writes the suite, or compares it with the one there; also as a table')


def case(group, name, note, command, expect=None):
    """expect: checked against the oracle, to see that the example says what its note says."""
    t = time.time()
    ans = oracle.decide(command)
    slow.append((time.time() - t, name))
    if expect: assert ans == expect, (name, ans, expect)
    cases.append((group, name, note, command, ans, None))


def by_reason(group, name, why, command, ans): cases.append((group, name, why, command, ans, None))


def refused(name, why, command, regex): cases.append(('refusals', name, why, command, None, regex))


# --- the meaning, by examples ---------------------------------------------------------------------------------------
E = 'examples'
case(E, 'zero_hemi', '0 goes to 0', 'valid all h:hemi<sbf,sbf> h(0) = 0', 'T')
case(E, 'zero_xhemi', '0 goes to 0', 'valid all h:xhemi<sbf,sbf> h(0) = 0', 'T')
case(E, 'one_hom', '1 goes to 1', 'valid all h:hom<sbf,sbf> h(1) = 1', 'T')
case(E, 'one_hemi', 'a hemi need not keep 1', 'valid all h:hemi<sbf,sbf> h(1) = 1', 'F')
case(E, 'union_hemi', 'union is kept', 'valid all h:hemi<sbf,sbf> all a, b h(a | b) = (h(a) | h(b))', 'T')
case(E, 'meet_hemi', 'intersection is kept by no hemi in general',
     'valid all h:hemi<sbf,sbf> all a, b h(a & b) = (h(a) & h(b))', 'F')
case(E, 'meet_hemi_below', 'but h(a & b) lies below both', 'valid all h:hemi<sbf,sbf> all a, b h(a & b) <= (h(a) & h(b))', 'T')
case(E, 'meet_hom', 'a hom keeps it', 'valid all h:hom<sbf,sbf> all a, b h(a & b) = (h(a) & h(b))', 'T')
case(E, 'complement_hom', 'and the complement', "valid all h:hom<sbf,sbf> all a h(a') = h(a)'", 'T')
case(E, 'complement_hemi', 'a hemi does not', "valid all h:hemi<sbf,sbf> all a h(a') = h(a)'", 'F')
case(E, 'sum_xhemi', 'the ring sum is kept by an xhemi', 'valid all h:xhemi<sbf,sbf> all a, b h(a ^ b) = (h(a) ^ h(b))', 'T')
case(E, 'union_xhemi', 'the union is not', 'valid all h:xhemi<sbf,sbf> all a, b h(a | b) = (h(a) | h(b))', 'F')
case(E, 'sum_hemi', 'and the ring sum not by a hemi', 'valid all h:hemi<sbf,sbf> all a, b h(a ^ b) = (h(a) ^ h(b))', 'F')
case(E, 'xhemi_not_monotone', 'an xhemi can take a larger element to a smaller one',
     'sat ex h:xhemi<sbf,sbf> ex a, b (a <= b && !(h(a) <= h(b)))', 'T')
case(E, 'hemi_monotone', 'a hemi cannot', 'sat ex h:hemi<sbf,sbf> ex a, b (a <= b && !(h(a) <= h(b)))', 'F')
case(E, 'two_values', 'one argument, two values', 'sat ex h:hemi<sbf,sbf> ex a h(a) != h(a)', 'F')
case(E, 'values_below', 'a below b, and h(a) not below h(b)', "sat ex h:hemi<sbf,sbf> (h({p}:sbf) = {q}:sbf && h({p | q}:sbf) = {p & q}:sbf)", 'F')
case(E, 'values_free', 'disjoint arguments take any values', "valid all y ex h:hemi<sbf,sbf> (h({p}:sbf) = y && h({p}:sbf') = y')", 'T')
case(E, 'nested', 'an operator applied to its own value', 'sat ex h:hemi<sbf,sbf> (h({p}:sbf) = {q}:sbf && h(h({p}:sbf)) = {p}:sbf)', 'T')
case(E, 'two_operators', 'two hemis need not commute', 'valid all g, h:hemi<sbf,sbf> all a g(h(a)) = h(g(a))'.replace('all g, h:', 'all g:hemi<sbf,sbf> all h:'), 'F')
case(E, 'two_algebras', 'from the subsets of four points to sbf', 'sat ex h:hom<bv[4],sbf> (h({#b0001}:bv[4]) = {p}:sbf && h({#b0010}:bv[4]) = {q}:sbf)', 'F')
case(E, 'two_algebras_disjoint', 'with disjoint values', "sat ex h:hom<bv[4],sbf> (h({#b0001}:bv[4]) = {p}:sbf && h({#b0010}:bv[4]) = {p' q}:sbf)", 'T')
case(E, 'into_finite', 'from sbf to one point', 'sat ex h:hom<sbf,bv[1]> (h({p}:sbf) = 1 && h({q}:sbf) = 0)', 'T')
case(E, 'no_atoms_kept', 'a hom that sends 1 to 1 and both halves of 1 to 0', "sat ex h:hom<sbf,bv[1]> (h({p}:sbf) = 0 && h({p}:sbf') = 0)", 'F')
case(E, 'inferred', 'both algebras are inferred', 'sat ex h:hemi h({#b01}:bv[2]) = {p}:sbf', 'T')
case(E, 'inferred_in_part', 'from what the operator is applied to', 'valid all x:bv[2] all h:hemi (h(x) = {p}:sbf -> x != 0)', 'T')
case(E, 'onto', 'over a finite algebra every quantifier pattern is allowed', 'sat ex h:hemi<bv[3],bv[2]> all y ex x h(x) = y', 'T')
case(E, 'onto_larger', 'eight elements do not cover sixteen', 'sat ex h:hemi<bv[3],bv[4]> all y ex x h(x) = y', 'F')
case(E, 'injective', 'an injective hom of bv[2] into bv[3]', 'sat ex h:hom<bv[2],bv[3]> all x (h(x) = 0 -> x = 0)', 'T')
case(E, 'injective_smaller', 'none of bv[3] into bv[2]', 'sat ex h:hom<bv[3],bv[2]> all x (h(x) = 0 -> x = 0)', 'F')
case(E, 'eigen', 'the largest fixed point need not be 1', 'valid all h:hemi<bv[2],bv[2]> ex x (x != 0 && h(x) = x)', 'F')
case(E, 'inverse_hom', 'a permutation of the points has an inverse',
     'valid all h:hom<bv[2],bv[2]> ((all x (h(x) = 0 -> x = 0)) -> (ex g:hom<bv[2],bv[2]> all x g(h(x)) = x))', 'T')
case(E, 'hemi_is_no_hom', 'a hemi that keeps complements is a hom', "valid all h:hemi<bv[2],bv[2]> ((all x h(x') = h(x)') -> (ex g:hom<bv[2],bv[2]> all x g(x) = h(x)))", 'T')
case(E, 'numbers', '<= on bv[2] is the order of numbers, which a hemi need not keep',
     'valid all h:hemi<bv[2],bv[2]> all x, y (x <= y -> h(x) <= h(y))', 'F')
case(E, 'per_type', 'a sentence that is false over bv[2] and true over sbf', 'sat ex h:hom<bv[2],bv[2]> ex a, b, c (h(a) = a && h(b) = b && h(c) = c && (a & b) = 0 && (a & c) = 0 && (b & c) = 0 && a != 0 && b != 0 && c != 0)', 'F')
case(E, 'per_type_sbf', 'the same over sbf', 'sat ex h:hom<sbf,sbf> ex a, b, c (h(a) = a && h(b) = b && h(c) = c && (a & b) = 0 && (a & c) = 0 && (b & c) = 0 && a != 0 && b != 0 && c != 0)', 'T')
by_reason(E, 'unused_variable', 'a quantifier over what occurs nowhere says nothing', 'sat ex h:hemi<sbf,sbf> all x:sbf h({p}:sbf) = {q}:sbf', 'T')
by_reason(E, 'unused_variable_not', 'some hom does not map p to 0', 'valid all h:hom<sbf,sbf> all x:sbf ex y:sbf h({p}:sbf) = 0', 'F')
case(E, 'quantified_term', 'fex over an argument', 'valid all h:hemi<sbf,sbf> all a, b h(fex x (x & a | x\' & b)) = (h(a) | h(b))'.replace("fex x (x & a | x' & b)", 'a | b'), 'T')

# --- operators that are constants ------------------------------------------------------------------------------------
C = 'constants'
case(C, 'values', 'some operator has these values', 'sat <:r>:hemi<sbf,sbf>({p}:sbf) = {q}:sbf && <:r>({q}:sbf) = {p}:sbf', 'T')
case(C, 'values_not', 'p | q is mapped above p', "sat <:r>:hemi<sbf,sbf>({p}:sbf) = 1 && <:r>({p | q}:sbf) = {q}:sbf", 'F')
case(C, 'negated', 'a formula and its negation are both satisfiable', 'sat !(<:r>:hemi<sbf,sbf>({p}:sbf) = {q}:sbf)', 'T')
case(C, 'premise', 'valid means for all operators', 'valid <:r>:hemi<sbf,sbf>({p & q}:sbf) <= <:r>({p}:sbf)', 'T')
case(C, 'premise_not', 'and there is one without this value', 'valid <:r>:hemi<sbf,sbf>({p}:sbf) = {q}:sbf', 'F')
case(C, 'or_not', 'excluded middle', 'valid <:r>:hom<sbf,sbf>(<:a>:sbf) = 0 || !(<:r>(<:a>) = 0)', 'T')
case(C, 'finite', 'a constant over bv[2] may be applied to a variable', 'sat all x:bv[2] ex y:bv[2] <:r>:hemi<bv[2],bv[2]>(y) = x', 'T')
case(C, 'finite_hom', 'a hom of bv[2] that maps x to its complement, for all x', "sat all x:bv[2] <:r>:hom<bv[2],bv[2]>(x) = x'", 'F')
case(C, 'finite_xhemi', 'an xhemi over bv[2]', 'valid all x, y:bv[2] <:r>:xhemi<bv[2],sbf>(x ^ y) = (<:r>(x) ^ <:r>(y))'.replace('all x, y:bv[2]', 'all x:bv[2] all y:bv[2]'), 'T')
case(C, 'nested', 'a constant applied to its own value', "sat <:r>:hemi<sbf,sbf>(<:r>({p}:sbf)) = {p}:sbf && <:r>({p}:sbf) = {p}:sbf'", 'T')
case(C, 'nested_not', 'a value below p goes below that value', "sat <:r>:hemi<sbf,sbf>(<:r>({p}:sbf)) = {p}:sbf' && <:r>({p}:sbf) <= {p}:sbf", 'F')
case(C, 'two', 'two constants', 'sat <:r>:hemi<sbf,sbf>(<:s>:hemi<sbf,sbf>({p}:sbf)) != <:s>(<:r>({p}:sbf))', 'T')
case(C, 'complement', 'a complement after an application is that of the value', "valid <:r>:hemi<sbf,sbf>({p}:sbf)' = (<:r>({p}:sbf))'", 'T')
case(C, 'beside_bound', 'a constant and a bound operator', 'valid ex h:hemi<sbf,sbf> h({p}:sbf) = <:r>:hemi<sbf,sbf>({p}:sbf)', 'T')

# --- written by their values -----------------------------------------------------------------------------------------
W = 'written'
J = "J(x) := hemi({p}:sbf -> {p}:sbf, {p}:sbf' -> {p}:sbf')(x). "
case(W, 'closure', 'the union of the blocks that x meets lies above x', J + 'valid all x:sbf x <= J(x)', 'T')
case(W, 'idempotent', 'and is a union of blocks', J + 'valid all x:sbf J(J(x)) = J(x)', 'T')
case(W, 'three_values', 'so it takes p, its complement, 0 and 1 only', J + "valid all x:sbf (J(x) = 0 || J(x) = {p}:sbf || J(x) = {p}:sbf' || J(x) = 1)", 'T')
case(W, 'in_place', 'written where it is applied', "valid all x:sbf hemi({p}:sbf -> {p}:sbf, {p}:sbf' -> {p}:sbf')(x) >= x", 'T')
case(W, 'is_hemi', 'it is a hemi', "valid all a:sbf all b:sbf hemi({p}:sbf -> {q}:sbf)(a | b) = (hemi({p}:sbf -> {q}:sbf)(a) | hemi({p}:sbf -> {q}:sbf)(b))", 'T')
case(W, 'outside', 'an argument outside all blocks goes to 0', "valid hemi({p}:sbf -> {q}:sbf)({p}:sbf') = 0", 'T')
case(W, 'two_algebras', 'the blocks of one algebra, the values of another', 'valid all x:bv[2] ((x & {#b01}:bv[2]) != 0 <-> hemi({#b01}:bv[2] -> {p}:sbf)(x) = {p}:sbf)', 'T')
case(W, 'against_bound', 'every operator with the same values on blocks of a finite algebra is this one',
     'valid all h:hemi<bv[2],bv[2]> all x h(x) = hemi({#b01}:bv[2] -> h({#b01}:bv[2]), {#b10}:bv[2] -> h({#b10}:bv[2]))(x)', 'T')
case(W, 'under_quantifiers', 'a value below both quantifiers', J + "sat ex x:sbf all y:sbf (y <= x -> J(y) = J(x) || y = 0)", 'T')

case(W, 'in_constant', 'the value of a written operator is no variable, so a constant can be applied to it',
     'sat <:r>:hemi<sbf,sbf>(hemi({p}:sbf -> {q}:sbf)({p}:sbf)) = {s}:sbf && <:r>({q}:sbf) = 0', 'F')
PRODUCT = 'an element before a parenthesis is a factor, as before there were operators'
by_reason(W, 'product', PRODUCT, 'valid all x:sbf <:c>:sbf(x) = <:c> & x', 'T')
by_reason(W, 'product_complement', 'and the complement is that of the parenthesis', "valid all x:sbf <:c>:sbf(x)' = <:c> & x'", 'T')
by_reason(W, 'product_space', PRODUCT, 'valid all x:sbf <:c>:sbf (x) = <:c> & x', 'T')
by_reason(W, 'product_twice', PRODUCT, 'valid all x:sbf all y:sbf <:c>:sbf (x)(y) = <:c> & x & y', 'T')
by_reason(W, 'product_beside', 'and an operator beside it is applied',
          'valid <:c>:sbf(<:r>:hemi<sbf,sbf>({p}:sbf)) = <:c> & <:r>({p}:sbf)', 'T')

# --- operators on functions -------------------------------------------------------------------------------------------
F = 'functions'
B1, S1, S2, BV = 'bf<sbf>[1->1]', 'sbf[1]', 'sbf[2]', 'bf<bv[2]>[1->1]'
case(F, 'union', 'a function algebra is one algebra more', f'valid all h:hemi<{B1},sbf> all f:{B1} all g:{B1} h(f | g) = (h(f) | h(g))', 'T')
case(F, 'meet', 'and a hemi on it keeps no intersections', f'valid all h:hemi<{B1},sbf> all f:{B1} all g:{B1} h(f & g) = (h(f) & h(g))', 'F')
case(F, 'swap', 'a hom may exchange the values at 0 and 1',
     f"sat ex h:hom<{B1},{B1}> ex f:{B1} ex g:{B1} (h(f) = g && f(0) = {{p}}:sbf && f(1) = 0 && g(0) = 0 && g(1) = {{p}}:sbf)", 'T')
case(F, 'constants', 'and need not fix the constant functions', f"sat ex h:hom<{B1},{B1}> ex f:{B1} (f(0) = f(1) && h(f) != f)", 'T')
case(F, 'hom_disjoint', 'disjoint functions go to disjoint functions', f"valid all h:hom<{B1},{B1}> all f:{B1} (h(f) & h(f')) = 0", 'T')
case(F, 'hom_one', '1 goes to 1', f'valid all h:hom<{B1},sbf> h(1) = 1', 'T')
case(F, 'to_elements', 'from functions to elements', f"sat ex h:hom<{B1},sbf> ex f:{B1} (f(0) = 1 && f(1) = 0 && h(f) = {{p}}:sbf && h(f') = {{p}}:sbf')", 'T')
case(F, 'to_elements_not', 'the values at f and at its complement cover 1', f"sat ex h:hom<{B1},sbf> ex f:{B1} (h(f) = {{p}}:sbf && h(f') = 0)", 'F')
case(F, 'from_elements', 'from elements to functions', f"sat ex h:hemi<sbf,{B1}> ex f:{B1} (h({{p}}:sbf) = f && f(0) = 1 && f(1) = {{q}}:sbf)", 'T')
case(F, 'sum', 'an xhemi keeps ring sums of functions', f'valid all h:xhemi<{B1},sbf> all f:{B1} all g:{B1} h(f ^ g) = (h(f) ^ h(g))', 'T')
case(F, 'sum_not', 'and not unions', f'valid all h:xhemi<{B1},sbf> all f:{B1} all g:{B1} h(f | g) = (h(f) | h(g))', 'F')
case(F, 'bits', 'sbf[1] has four elements, and some hom maps x1 to its complement', f"sat ex h:hom<{S1},{S1}> h({{x1}}:sbf) = {{x1'}}:sbf", 'T')
case(F, 'bits_all', 'a hom that does it to every element', f"sat ex h:hom<{S1},{S1}> all f:{S1} h(f) = f'", 'F')
case(F, 'bits_onto', 'a relation of two points reaches all four elements', f'sat ex h:hemi<{S1},{S1}> all g:{S1} ex f:{S1} h(f) = g', 'T')
case(F, 'bits_to_sbf', 'into sbf', f"sat ex h:hom<{S1},sbf> (h({{x1}}:sbf) = {{p}}:sbf && h({{x1'}}:sbf) = {{q}}:sbf)", 'F')
case(F, 'sbf_to_bits', 'and from it', f"sat ex h:hom<sbf,{S1}> (h({{p}}:sbf) = {{x1}}:sbf && h({{q}}:sbf) = {{x1'}}:sbf)", 'T')
case(F, 'finite_all', 'over finite algebras every quantifier pattern', f"sat ex h:hemi<bf<bv[1]>[1->1],bv[2]> all y:bv[2] ex f:bf<bv[1]>[1->1] h(f) = y", 'T')
case(F, 'compose', 'f(g, h) with functions g, h is the composition', f'valid all f:{S2} all g:{S1} f(g, g) = f(g, g)', 'T')
case(F, 'compose_order', 'where the order counts', f'valid all f:{S2} all g:{S1} all h:{S1} f(g, h) = f(h, g)', 'F')
case(F, 'compose_values', 'it is taken point by point', f'valid all f:{B1} all g:{B1} all k:{B1} (f(g) = k -> (k(0) = f(g(0)) && k(1) = f(g(1))))', 'T')
case(F, 'compose_twice', 'f after f after f is f, for a function of one argument', f'valid all f:{B1} f(f(f)) = f', 'T')

G1 = 'gh'
case(G1, 'swap', 'the exchange of two arguments', f'valid all f:{S2} ({{x2}}:sbf, {{x1}}:sbf):gh(({{x2}}:sbf, {{x1}}:sbf):gh(f)) = f', 'T')
case(G1, 'swap_not', 'changes some functions', f'valid all f:{S2} ({{x2}}:sbf, {{x1}}:sbf):gh(f) = f', 'F')
case(G1, 'written', "x1 and x1' in place of x1 and x2", "valid ({x1}:sbf, {x1'}:sbf):gh({x1 | x2}:sbf) = 1", 'T')
by_reason(G1, 'written_other_letters', 'p and q are no arguments, so a gh keeps them, and p | q is not 1', "valid ({p}:sbf, {p'}:sbf):gh({p | q}:sbf) = 1", 'F')
by_reason(G1, 'written_keeps', 'as it does any function without arguments', "valid ({p}:sbf, {p'}:sbf):gh({p | q}:sbf) = {p | q}:sbf", 'T')
case(G1, 'letters_stay', 'the letters after the last one replaced stay', "valid ({x1'}:sbf):gh({x1 & x2}:sbf) = {x1' & x2}:sbf", 'T')
case(G1, 'fixes_constants', 'a gh fixes the constant functions, unlike a hom', f'valid all s:gh<{B1},{B1}> all f:{B1} (f(0) = f(1) -> s(f) = f)', 'T')
case(G1, 'is_hom', 'and keeps the operations', f"valid all s:gh<{B1},{B1}> all f:{B1} all g:{B1} (s(f & g) = (s(f) & s(g)) && s(f') = s(f)')", 'T')
case(G1, 'solvable', 'some element solves f(x) = 0 when f(0) & f(1) = 0', f'valid all f:{B1} ((f(0) & f(1)) = 0 -> (ex s:gh<{B1},{B1}> s(f) = 0))', 'T')
case(G1, 'solvable_only', 'and only then', f'valid all f:{B1} ((ex s:gh<{B1},{B1}> s(f) = 0) -> (f(0) & f(1)) = 0)', 'T')
case(G1, 'is_composition', 's(f) is f after the functions of s', f'valid all g:{S1} ex s:gh<{S1},{S1}> all f:{S1} s(f) = f(g)', 'T')
case(G1, 'less_arguments', 'from two arguments to one', f'sat ex s:gh<{S2},{S1}> s({{x1 & x2}}:sbf) = {{x1}}:sbf', 'T')
case(G1, 'hom_not_gh', 'a hom that is no gh', f'valid all h:hom<{BV},{BV}> ex s:gh<{BV},{BV}> all f:{BV} (f(0) = f(1) -> s(f) = h(f))', 'F')

L1 = 'lh'
case(L1, 'written', 'the relation of 0 to 1', f"valid {{x1' & x2}}:lh<{S1},{S1}>({{x1'}}:sbf) = {{x1}}:sbf", 'T')
case(L1, 'written_zero', 'has nothing at 1', f"valid {{x1' & x2}}:lh<{S1},{S1}>({{x1}}:sbf) = 0", 'T')
case(L1, 'diagonal', 'the relation of each point to itself', f"valid all f:{S1} {{x1 & x2 | x1' & x2'}}:lh<{S1},{S1}>(f) = f", 'T')
case(L1, 'union', 'an lh is a hemi', f'valid all h:lh<{B1},{B1}> all f:{B1} all g:{B1} h(f | g) = (h(f) | h(g))', 'T')
case(L1, 'linear', 'and constant factors come out of it', f'valid all h:lh<{B1},{B1}> all f:{B1} all c:{B1} (c(0) = c(1) -> h(c & f) = (c & h(f)))', 'T')
case(L1, 'hemi_not_linear', 'which a hemi does not do', f'valid all h:hemi<{B1},{B1}> all f:{B1} all c:{B1} (c(0) = c(1) -> h(c & f) = (c & h(f)))', 'F')
case(L1, 'moves_no_constant', 'so it takes a constant p below p', f'sat ex h:lh<{B1},{B1}> ex f:{B1} (f(0) = {{p}}:sbf && f(1) = {{p}}:sbf && !(h(f) <= f))', 'F')
case(L1, 'gh_or', 'the union of two gh is an lh', f'valid all s:gh<{S1},{S1}> all u:gh<{S1},{S1}> ex h:lh<{S1},{S1}> all f:{S1} h(f) = (s(f) | u(f))', 'T')
case(L1, 'to_element', 'the union of both values', f"valid ex h:lh<{B1},sbf> all f:{B1} h(f) = (f(0) | f(1))", 'T')

# --- the two axioms ---------------------------------------------------------------------------------------------------
X = 'axioms'
le = lambda g, h: f"(all x:sbf ({g} & {h}' = 0))"
case(X, 'above_identity', 'a hemi above the identity', f"sat ex r:hemi<sbf,sbf> ({le('x', 'r(x)')} && r({{p}}:sbf) = {{p | q}}:sbf)", 'T')
case(X, 'above_identity_not', 'has no value that is not above its argument', f"sat ex r:hemi<sbf,sbf> ({le('x', 'r(x)')} && r({{p}}:sbf) = {{q}}:sbf)", 'F')
case(X, 'negated', 'one that is not above the identity', f"sat ex r:hemi<sbf,sbf> (!{le('x', 'r(x)')} && r({{p}}:sbf) = 1)", 'T')
case(X, 'inequality', 'written with <=', 'valid all r:hemi<sbf,sbf> ((all x:sbf x <= r(x)) -> {p}:sbf <= r(r({p}:sbf)))', 'T')
case(X, 'below', 'a hemi below another', f"valid all g:hemi<sbf,sbf> all h:hemi<sbf,sbf> ({le('g(x)', 'h(x)')} -> g({{p & q}}:sbf) <= h({{p}}:sbf))", 'T')
case(X, 'below_not', 'the other way it does not follow', f"valid all g:hemi<sbf,sbf> all h:hemi<sbf,sbf> ({le('g(x)', 'h(x)')} -> h({{p}}:sbf) <= g({{p}}:sbf))", 'F')
case(X, 'chain', 'the inclusions are chained', f"valid all f:hemi<sbf,sbf> all g:hemi<sbf,sbf> all h:hemi<sbf,sbf> ({le('f(x)', 'g(x)')} && {le('g(x)', 'h(x)')} -> f({{p}}:sbf) <= h({{p}}:sbf))", 'T')
case(X, 'chain_identity', 'also from the identity', f"valid all g:hemi<sbf,sbf> all h:hemi<sbf,sbf> ({le('x', 'g(x)')} && {le('g(x)', 'h(x)')} -> {{p}}:sbf <= h({{p}}:sbf))", 'T')
case(X, 'both_ways', 'two hemis that lie below each other are equal', f"sat ex g:hemi<sbf,sbf> ex h:hemi<sbf,sbf> ({le('g(x)', 'h(x)')} && {le('h(x)', 'g(x)')} && g({{p}}:sbf) != h({{p}}:sbf))", 'F')
case(X, 'either', 'in a disjunction', f"valid all r:hemi<sbf,sbf> ({le('x', 'r(x)')} || (ex a:sbf !(a <= r(a))))", 'T')
case(X, 'on_finite', 'over a finite algebra it is one sentence among all', "sat ex r:hemi<bv[2],bv[2]> ((all x (x & r(x)' = 0)) && r({#b01}:bv[2]) = {#b10}:bv[2])", 'F')

# --- the examples of the README ------------------------------------------------------------------------------------------
R = 'readme'
case(R, 'values_of_a_union', 'the value at 1 is the union of the values at p and at its complement',
     "sat ex r:hemi<sbf,sbf> (r({p}:sbf) = {q}:sbf && r({p'}:sbf) = {s}:sbf && r(1) = 1)", 'F')
case(R, 'unknown_relation', 'of the constant nothing is known but that it is a hemi',
     'sat <:boss>:hemi<sbf,sbf>(<:sales> | <:support>) != <:boss>(<:sales>) | <:boss>(<:support>)', 'F')
case(R, 'class', 'a class whose members have a successor in another one', 'sat <:a>:sbf <= <:r>:hemi<sbf,sbf>(<:b>:sbf) && <:a> & <:b> = 0 && <:a> != 0', 'T')
case(R, 'class_not', 'and have none', 'sat <:a>:sbf <= <:r>:hemi<sbf,sbf>(<:b>:sbf) && <:a> & <:r>(<:b>) = 0 && <:a> != 0', 'F')
case(R, 'constant_hom', 'a hom that is a constant', 'valid <:r>:hom<sbf,sbf>(<:a>:sbf & <:b>:sbf) = <:r>(<:a>) & <:r>(<:b>)', 'T')
case(R, 'blocks', 'only the first block is met', "valid hemi({p}:sbf -> {a}:sbf, {q}:sbf -> {b}:sbf)({p & q'}:sbf) = {a}:sbf", 'T')
by_reason(R, 'shift', 'of two bits the shift keeps the lower one, as the higher one',
     'valid all x:bv[2] hemi({#b01}:bv[2] -> {#b10}:bv[2])(x) = (x << {1}:bv[2])', 'T')
case(R, 'classes', 'the union of the classes that x meets', "J(x) := hemi({p}:sbf -> {p}:sbf, {p'}:sbf -> {p'}:sbf)(x). "
     'valid all x:sbf (x <= J(x) && J(J(x)) = J(x))', 'T')
case(R, 'tuple', 'an exchange of the arguments', "valid ({x2}:sbf, {x1}:sbf):gh({x1 & x2'}:sbf) = {x2 & x1'}:sbf", 'T')
case(R, 'wiring', 'two values of a wiring', 'sat ex h:hemi<bv[4],bv[4]> (h({#b0011}:bv[4]) = {#b0110}:bv[4] && h({#b0101}:bv[4]) = {#b1100}:bv[4])', 'T')
case(R, 'overlap', 'disjoint arguments with a value in common', 'sat ex h:hemi<bv[4],sbf> h({#b0001}:bv[4]) & h({#b0010}:bv[4]) != 0', 'T')
case(R, 'overlap_hom', 'not for a hom', 'sat ex h:hom<bv[4],sbf> h({#b0001}:bv[4]) & h({#b0010}:bv[4]) != 0', 'F')
case(R, 'one_bit', 'the only hom of one bit keeps both elements', "sat ex h:hom<bv[1],bv[1]> ex x h(x) = x'", 'F')
case(R, 'complement', 'one of sbf may exchange p and its complement', "sat ex h:hom<sbf,sbf> ex x h(x) = x'", 'T')
case(R, 'larger', 'a larger argument has a larger value', 'valid all h:hemi<sbf,sbf> all x all y (x <= y -> h(x) <= h(y))', 'T')
case(R, 'above', 'a hemi above the identity', 'sat ex r:hemi<sbf,sbf> ((all x:sbf x <= r(x)) && r({p}:sbf) = {q}:sbf)', 'F')
LOW = 'always o1[t]:sbf <= <:boss>:hemi<sbf,sbf>(<:sales>:sbf | <:support>:sbf)'
OUT_OF_BOTH = 'always (o1[t]:sbf & <:boss>:hemi<sbf,sbf>(<:sales>:sbf) = 0 && o1[t] & <:boss>(<:support>:sbf) = 0)'
by_reason(R, 'shared_low', 'the output 0 does it', f'realizable {LOW}', 'T')
by_reason(R, 'shared_out', 'with a relation that is empty every output does it', f'realizable ({OUT_OF_BOTH}) && (sometimes o1[t] != 0)', 'T')
by_reason(R, 'shared_both', 'the value of the union is the union of both values, so the output has to stay 0',
     f'realizable ({LOW}) && ({OUT_OF_BOTH}) && (sometimes o1[t] != 0)', 'F')

# --- one step at a time ----------------------------------------------------------------------------------------------
G = 'steps'
case(G, 'choice', 'an operator chosen at each step; the input 0 forces the output 0', 'realizable always (ex h:hemi<sbf,sbf> (h(i1[t]:sbf) = o1[t]:sbf && o1[t] != i1[t]))', 'F')
case(G, 'choice_zero', 'only 0 goes to 0', 'realizable always (ex h:hemi<sbf,sbf> (h(i1[t]:sbf) = o1[t]:sbf && o1[t] != 0))', 'F')
case(G, 'constant_finite', 'one operator for all steps, over a finite algebra', 'realizable always (o1[t]:bv[2] = <:r>:hemi<bv[2],bv[2]>(i1[t]:bv[2]))', 'T')
case(G, 'constant_finite_not', 'a hemi cannot take each value to its complement', "realizable always (<:r>:hemi<bv[2],bv[2]>(i1[t]:bv[2]) = i1[t]:bv[2]')", 'F')
case(G, 'written', 'a written operator on a stream', J + 'realizable always (o1[t]:sbf = J(i1[t]:sbf) && o1[t] >= i1[t])', 'T')
by_reason(G, 'constant_value', 'the value of <:r> at p is an element, the same at all steps: the output o1 is computed from it',
          'realizable always o1[t]:sbf = (<:r>:hemi<sbf,sbf>({p}:sbf) & i1[t]:sbf)', 'T')
by_reason(G, 'constant_value_not', 'no element is below every input and not 0',
          'realizable always (<:r>:hemi<sbf,sbf>({p}:sbf) <= i1[t]:sbf && <:r>({p}:sbf) != 0)', 'F')
by_reason(G, 'negation', 'it asks for a step with the input 0 and an output that is not 0, since some hemi takes i to o in every '
          'other case; an environment that never gives 0 prevents it',
          'realizable !(always (ex h:hemi<sbf,sbf> h(i1[t]:sbf) = o1[t]:sbf))', 'F')

# --- refusals ----------------------------------------------------------------------------------------------------------
refused('universal_argument', 'one operator with a condition on all arguments: undecidable in general',
        'sat ex h:hemi<sbf,sbf> all x h(h(x)) <= h(x)', 'the operator h is applied to an argument with the variable x')
refused('dual', 'the same shape in valid', 'valid all h:hemi<sbf,sbf> ex x (x != 0 && h(x) = x)',
        'the operator h is applied to an argument with the variable x')
refused('constant_argument', 'the negation of this formula has that shape', 'sat ex x:sbf (x != 0 && <:r>:hemi<sbf,sbf>(x) = x)',
        'the operator <:r> is applied to an argument')
refused('constant_stream', 'one operator for all steps on an atomless algebra', 'realizable always o1[t]:sbf = <:r>:hemi<sbf,sbf>(i1[t]:sbf)',
        'the operator <:r> is one for all time steps')
refused('around_time', 'an operator bound around a temporal operator', 'realizable ex h:hemi<sbf,sbf> always o1[t]:sbf >= h(i1[t]:sbf)',
        'the operator h holds a temporal operator')
refused('unknown_algebra', 'the algebra of the values is said nowhere', 'sat ex h:hemi h({p}:sbf) = 0', 'the algebra of the values of the operator h')
refused('unknown_algebras', 'nor that of the arguments', 'sat ex h:hemi h(0) = 0', 'of the operator h is not known')
refused('two_algebras', 'an argument of another algebra', 'sat ex h:hemi<bv[2],sbf> h({p}:sbf) = 0', 'the argument of the operator h, expected')
refused('two_arguments', 'an operator has one argument', 'sat ex h:hemi<sbf,sbf> h({p}:sbf, {q}:sbf) = 0', 'takes one argument')
refused('as_element', 'an operator is no element', 'sat ex h:hemi<sbf,sbf> h = 0', 'stands where an element does')
refused('constant_as_element', 'nor is one that is a constant', 'sat <:r>:hemi<sbf,sbf>({p}:sbf) = <:r>', 'stands where an element does')
refused('two_kinds', 'one constant, two kinds', 'sat <:r>:hemi<sbf,sbf>({p}:sbf) = <:r>:hom<sbf,sbf>({p}:sbf)', 'two kinds')
refused('stream', 'a stream of operators', 'sat always o1[t]:hemi<sbf,sbf> = 0', 'not supported yet')
refused('definition', 'a constant operator is known in a command only', 'K(x) := <:r>:hemi<sbf,sbf>(x). sat K(0) = 0', 'is a constant')
refused('function_argument', 'one operator with a condition on all functions', f"sat ex h:hemi<{B1},{B1}> all f:{B1} h(f) = f'",
        'the operator h is applied to an argument with the variable f')
refused('transitive', 'an axiom that is not among the two', "sat ex r:hemi<sbf,sbf> all x:sbf (r(r(x)) & r(x)' = 0)",
        'the operator r is applied to an argument with the variable x')
refused('gh_on_elements', 'a gh is one on functions', 'sat ex s:gh<sbf,sbf> s(0) = 0', 'is one on functions')
refused('gh_constant', 'a tuple that is a constant', f'sat <:s>:gh<{S1},{S1}>({{x1}}:sbf) = 0', 'a tuple or a kernel')
refused('constant_on_functions', 'a constant on functions', f'sat <:r>:hemi<{S1},{S1}>({{x1}}:sbf) = 0', 'not supported yet')
refused('other_arity', 'a function of two arguments where one of one stands', f'sat ex h:hemi<{B1},sbf> ex f:bf<sbf>[2->1] h(f) = 0', 'not one of 1 argument')
refused('no_bits', 'p is no element of sbf[1]', f'sat ex h:hemi<{S1},sbf> h({{p}}:sbf) = 0', 'not known to be of type sbf')
refused('operators_of_operators', 'an operator on operators', 'sat ex h:hemi<hemi<sbf,sbf>,sbf> h(0) = 0', 'maps operators')
refused('no_algebra', 'the values of int[4] are numbers', 'sat ex h:hemi<int[4],sbf> h(0) = 0', 'Boolean algebras, and the values of int')
refused('no_algebra_float', 'and those of float[3,3]', 'sat ex h:hemi<sbf,float[3,3]> h(0) = 0', 'Boolean algebras, and the values of float')
refused('no_algebra_constant', 'also for a constant', 'sat <:r>:hemi<int[2],sbf>({1}:int[2]) = {p}:sbf', 'Boolean algebras, and the values of int')
refused('no_algebra_inferred', 'and where the type is that of the argument', 'sat ex h:hemi ex x:int[4] h(x) = {p}:sbf', 'Boolean algebras: :int.4.')


# where two rules of what is accepted meet
refused('axiom_and_bounds', 'g below a, h below c, and g not below h: x is bound by all in an argument of both',
        "sat ex g:hemi<sbf,sbf> ex h:hemi<sbf,sbf> (!(all x:sbf (g(x) & h(x)' = 0)) && (all x:sbf (g(x) & <:a>' = 0)) && (all x:sbf (h(x) & <:c>' = 0)))",
        # one number stands for x and for a value here, so the message has the number
        'the operator g is applied to an argument with the variable ')
refused('axiom_across_blocks', 'the inclusion of an operator in one that is bound outside its block',
        "valid all g:hemi<sbf,sbf> ex h:hemi<sbf,sbf> ((all x:sbf (h(x) & g(x)' = 0)) && h({p}:sbf) = g({p}:sbf))",
        'the operator h is applied to an argument with the variable x')
refused('operator_in_argument', 'the value of an operator bound by all is as good as any element',
        "sat ex h:hemi<sbf,sbf> all g:hemi<sbf,sbf> ((g(<:c>:sbf) != 0 && g(<:c>) != 1) -> h(g(<:c>)) = g(<:c>)')",
        'the operator h is applied to an argument with a value of the operator g')

# --- names and scopes --------------------------------------------------------------------------------------------------------
N = 'names'
CHAIN = "(ex y:{S} (y & {z}' = 0 && ex x:{S} (x & y' = 0 && h(x) != 0)))"
case(N, 'one_text_two_scopes', 'the same text below two quantifiers: an x below a, and another below its complement',
     "sat ex h:hom<sbf,sbf> ((ex y:sbf (y & {a}:sbf' = 0 && ex x:sbf (x & y' = 0 && h(x) != 0))) && (ex y:sbf (y & {a}:sbf = 0 && ex x:sbf (x & y' = 0 && h(x) != 0))))", 'T')
case(N, 'one_text_two_scopes_finite', 'three quantifiers deep, over a finite algebra',
     "sat ex h:hom<bv[2],bv[2]> ((ex z:bv[2] (z & {#b10}:bv[2] = 0 && " + CHAIN.format(S='bv[2]', z='z') + ")) && (ex z:bv[2] (z & {#b01}:bv[2] = 0 && " + CHAIN.format(S='bv[2]', z='z') + ")))", 'T')
case(N, 'one_text_two_scopes_all', 'the dual',
     "valid all h:hemi<sbf,sbf> ((all y:sbf (y & {a}:sbf' = 0 -> all x:sbf (x & y' = 0 -> h(x) = 0))) || (all y:sbf (y & {a}:sbf = 0 -> all x:sbf (x & y' = 0 -> h(x) = 0))))", 'F')
case(N, 'definition_r', 'a definition called r beside a constant operator: the argument is 0',
     'r(x:sbf) := 0. sat <:s>:hemi<sbf,sbf>(r(<:a>:sbf)) = 1', 'F')
case(N, 'definition_r_valid', '', 'r(x:sbf) := 0. valid <:s>:hemi<sbf,sbf>(r(<:a>:sbf)) = 0', 'T')
case(N, 'range_of_constant', 'bv[1] has two elements, and a hom keeps disjoint ones disjoint',
     'sat <:h>:hom<bv[2],bv[1]>({#b01}:bv[2]) != 0 && <:h>:hom<bv[2],bv[1]>({#b10}:bv[2]) != 0', 'F')
case(N, 'range_of_constant_hemi', '', 'sat <:r>:hemi<bv[1],bv[1]>({#b1}:bv[1]) != 0 && <:r>:hemi<bv[1],bv[1]>({#b1}:bv[1]) != 1', 'F')
case(N, 'axiom_and_inner_name', 'h(a) lies above the g(a) of the outer g',
     'sat ex g:hemi<sbf,sbf> ex h:hemi<sbf,sbf> ((all x:sbf g(x) <= h(x)) && g({a}:sbf) = 1 && ex g:hemi<sbf,sbf> (h({a}:sbf) = 0 && g({a}:sbf) = 0))', 'F')
case(N, 'function_in_written', 'the value of a written operator at f(b) stays where f is bound',
     'sat ex f:bf<sbf>[1->1] hemi(1 -> 1)(f({b}:sbf)) != 0', 'T')
by_reason(N, 'function_hides_definition', 'and f is the bound one also when there is a definition of the name',
          'f(x) := 0. sat ex f:bf<sbf>[1->1] hemi(1 -> 1)(f({b}:sbf)) != 0', 'T')
case(N, 'definition_in_argument', 'a definition of a written operator inside the argument of one that all binds',
     'J(x) := hemi({p}:sbf -> {p}:sbf)(x). valid all h:hemi<sbf,sbf> h(J({a}:sbf)) = h({p}:sbf)', None)
TABLE = 'hemi({#b01}:bv[2] -> {a}:sbf, {#b10}:bv[2] -> {b}:sbf)(x)'
refused('definition_two_algebras', 'a term that is defined has one type, that of its arguments',
        f'J(x) := {TABLE}. sat J({{#b01}}:bv[2]) = {{a}}:sbf', 'goes from bv.2. to sbf')
by_reason(N, 'definition_formula', 'a formula that is defined can say it: #b01 goes to a',
          f'J(x:bv[2], y:sbf) := (y = {TABLE}). valid J({{#b01}}:bv[2], {{a}}:sbf)', 'T')
by_reason(N, 'definition_formula_both', 'and #b11 to a | b, which is not a',
          f'J(x:bv[2], y:sbf) := (y = {TABLE}). sat J({{#b11}}:bv[2], {{a}}:sbf)', 'F')
TO_Q, TO_P = 'hemi({p}:sbf -> {q}:sbf)', 'hemi({a}:sbf -> {p}:sbf)'
by_reason(N, 'definition_one_call', 'a definition that is one call of another formula: a goes to p, and p to q',
          f'J(x:sbf, z:sbf) := (z = {TO_Q}(x)). K(z:sbf) := J({TO_P}({{a}}:sbf), z). valid K({{q}}:sbf)', 'T')
by_reason(N, 'definition_one_call_not', 'and not to p',
          f'J(x:sbf, z:sbf) := (z = {TO_Q}(x)). K(z:sbf) := J({TO_P}({{a}}:sbf), z). sat K({{p}}:sbf)', 'F')
by_reason(N, 'definition_one_call_term', 'the same with terms: p & p is not 0 and goes to q',
          f'J(x) := {TO_Q}(x). K(z) := J({TO_P}({{a}}:sbf) & z). valid K({{p}}:sbf) = {{q}}:sbf', 'T')
by_reason(N, 'definition_one_call_term_not', "p & p' is 0, which goes to 0",
          f"J(x) := {TO_Q}(x). K(z) := J({TO_P}({{a}}:sbf) & z). sat K({{p'}}:sbf) != 0", 'F')
NO_TYPE = 'sat ex h:hemi<bv[1],sbf> ex x ex y (h(x) = {a}:sbf && h(y) = {b}:sbf)'
by_reason(N, 'argument_without_type', 'x and y are 0 or 1 and h(0) is 0, so h has one value that is not 0', NO_TYPE, 'F')
by_reason(N, 'argument_without_type_overflow_off', 'and with widths kept', f'overflow off. {NO_TYPE}', 'F')
by_reason(N, 'argument_without_type_overflow_off_valid', 'the same: x is 0 or 1',
          'overflow off. valid all h:hemi<bv[1],sbf> all x (h(x) = 0 || h(x) = h(1))', 'T')
by_reason(N, 'argument_cast_overflow_off', '01 + 01 is 10 in two bits',
          'overflow off. sat ex h:hemi<bv[2],sbf> (h({#b10}:bv[2]) = {a}:sbf && h((bv[2]) ({#b01}:bv[2] + {#b01}:bv[2])) != {a}:sbf)', 'F')
by_reason(N, 'argument_overflow_off_identity', 'h(x) = x is a hemimorphism',
          'overflow off. sat ex h:hemi<bv[2],bv[2]> all x h(x) = x', 'T')
DIV, OFF = '{#b10}:bv[2] / ', 'overflow off. '
VALUE = f'hemi({{#b10}}:bv[2] -> {DIV}c)({{#b01}}:bv[2])'
by_reason(N, 'divisor_argument', 'the value is 0 or p where x is not 0',
          f'{OFF}sat !(all x:bv[2] (x = 0 || hemi({{#b10}}:bv[2] -> {{p}}:sbf)({DIV}x) <= {{p}}:sbf))', 'F')
by_reason(N, 'divisor_block', 'the same for a remainder in the block',
          f'{OFF}sat !(all x:bv[2] (x = 0 || hemi({{#b10}}:bv[2] % x -> {{p}}:sbf)({{#b01}}:bv[2]) <= {{p}}:sbf))', 'F')
by_reason(N, 'divisor_value', '01 misses 10 for every value of its image',
          f'{OFF}sat ex c:bv[2] (c = 0 && {VALUE} = 0)', 'T')
by_reason(N, 'divisor_value_negated', 'the image of 01 is always zero',
          f'{OFF}sat ex c:bv[2] (c = 0 && !({VALUE} = 0))', 'F')
by_reason(N, 'divisor_value_overflow_on', 'every division has a value there, and 10 does not meet 01',
          f'sat ex c:bv[2] (c = 0 && {VALUE} = 0)', 'T')
by_reason(N, 'divisor_value_not_zero', '10 / 01 is 10, and 10 meets 11',
          f'{OFF}sat ex c:bv[2] (c = {{#b01}}:bv[2] && hemi({{#b10}}:bv[2] -> {DIV}c)({{#b11}}:bv[2]) = {{#b10}}:bv[2])', 'T')
by_reason(N, 'divisor_in_predicate', 'the predicate compares a value with itself', f'P(x:bv[2]) := x = x. {OFF}sat ex c:bv[2] (c = 0 && P({VALUE}))', 'T')
by_reason(N, 'divisor_stream', 'output zero works for every image of 10',
          f'{OFF}realizable always (o1[t]:bv[2] = hemi({{#b10}}:bv[2] -> {DIV}i1[t]:bv[2])({{#b01}}:bv[2]))', 'T')
by_reason(N, 'divisor_stream_guarded', 'the zero case leaves the output free',
          f'{OFF}realizable always (i1[t]:bv[2] = 0 || o1[t]:bv[2] = hemi({{#b10}}:bv[2] -> {DIV}i1[t])({{#b01}}:bv[2]))', 'T')
by_reason(N, 'divisor_constant_operator', '1 is the largest argument',
          f'{OFF}valid all x:bv[2] (x = 0 || <:r>:hemi<bv[2],sbf>({DIV}x) <= <:r>({{#b11}}:bv[2]))', 'T')
NAN = '(bv[2]) {nan}:float[3,3]'
by_reason(N, 'cast_without_value', 'no number is meant by nan, so the atom is false',
          f'{OFF}sat !(hemi({{#b10}}:bv[2] -> {{p}}:sbf)({NAN}) = 0)', 'T')
by_reason(N, 'cast_without_value_in_a_pair', 'the same',
          f'{OFF}sat hemi({{#b10}}:bv[2] -> {NAN})({{#b01}}:bv[2]) = 0', 'F')
refused('divisor_constant_operator', 'r(..) is a constant there, which does not say that its argument has no value',
        f'{OFF}sat <:c>:bv[2] = 0 && !(<:r>:hemi<sbf,sbf>(hemi({{#b10}}:bv[2] -> {{p}}:sbf)({DIV}<:c>:bv[2])) = 0)', 'which can have no value')
refused('overflow_off_algebras', 'they are not looked for in the formula where widths are kept',
        'overflow off. sat ex h:hemi h({#b01}:bv[2]) = {p}:sbf', 'is not known: write both')
refused('overflow_off_argument', 'an argument of another width',
        'overflow off. sat ex h:hemi<bv[2],sbf> h({#b001}:bv[3]) = 0', 'Incompatible type information')
refused('overflow_off_argument_bound', 'and one that is bound',
        'overflow off. sat ex h:hemi<bv[2],sbf> all x:bv[3] h(x) = 0', 'Incompatible type information')
refused('overflow_off_argument_algebra', 'an argument of another algebra',
        'overflow off. sat ex h:hemi<sbf,sbf> all x:tau h(x) = 0', 'Incompatible type information')
refused('overflow_off_argument_sum', 'x + x has three bits, as in the argument of a function',
        'overflow off. sat ex h:hemi<bv[2],sbf> ex x:bv[2] h(x + x) = {a}:sbf', 'has width 3')
TWO = 'ff(x:bv[1]) := hemi({#b1}:bv[1] -> {#b1}:bv[1])(x). gg(x) := hemi(x -> x)(x)'
FF = 'ff({#b1}:bv[1]) = {#b1}:bv[1]'
by_reason(N, 'definitions_two', 'ff(1) = 1 holds; gg(x) is x, which has the type tau and is not only 0 or 1',
          f'{TWO}. sat {FF} && (all x (gg(x) = 0 || gg(x) = 1))', 'F')
by_reason(N, 'definitions_two_valid', 'the negation of the second part',
          f'{TWO}. valid {FF} -> (ex x (gg(x) != 0 && gg(x) != 1))', 'T')
by_reason(N, 'definitions_two_overflow_off', 'the same where widths are kept',
          f'overflow off. {TWO}. sat {FF} && (all x (gg(x) = 0 || gg(x) = 1))', 'F')
by_reason(N, 'definitions_two_types', 'p goes to p, and x to x',
          'ff(x:sbf) := hemi({p}:sbf -> {p}:sbf)(x). gg(x:bv[2]) := hemi(x -> x)(x). '
          'valid ff({p}:sbf) = {p}:sbf && gg({#b01}:bv[2]) = {#b01}:bv[2]', 'T')
refused('overflow_off_definition', 'u of bv[2] beside z of bv[3]: a definition of a term has one type there too',
        'overflow off. J(x:bv[3], z:bv[3]) := (z = x). K(u:bv[2], z:bv[3]) := J(hemi(u -> z)(z), z). '
        'sat K({#b01}:bv[2], {#b001}:bv[3])', 'Incompatible type information')
by_reason(N, 'definition_one_call_overflow_off', 'a goes to p, and p to q, with widths kept',
          f'overflow off. J(x:sbf, z:sbf) := (z = {TO_Q}(x)). K(z:sbf) := J({TO_P}({{a}}:sbf), z). valid K({{q}}:sbf)', 'T')
refused('definition_repeated_parameter', 'the value of the operator is p, which its text does not show',
        'J(x:sbf, y:sbf) := F. J(x:sbf, x:sbf) := T. K(z:sbf) := J(hemi({p}:sbf -> {p}:sbf)({p}:sbf), {p}:sbf). '
        'valid K({p}:sbf)', 'which definition rule applies')
refused('definition_repeated_parameter_recurrence', 'the same inside a recurrence, whose steps are expanded without a check',
        'J(x:sbf, y:sbf) := F. J(x:sbf, x:sbf) := T. L(z:sbf) := J(hemi({p}:sbf -> {p}:sbf)(z), z). '
        'K[0](z:sbf) := L(z). K[n](z:sbf) := K[n-1](z). valid K({p}:sbf)', 'which definition rule applies')
refused('definition_two_algebras_one_call', 'a formula that is one call: the parentheses say that it is one',
        'J(x:sbf, z:sbf) := (z = x). K(z:sbf) := J(hemi({#b01}:bv[2] -> {a}:sbf)({#b01}:bv[2]), z). valid K({a}:sbf)',
        'stands in parentheses')
by_reason(N, 'definition_two_algebras_parentheses', 'the same in parentheses: b01 goes to a',
          'J(x:sbf, z:sbf) := (z = x). K(z:sbf) := (J(hemi({#b01}:bv[2] -> {a}:sbf)({#b01}:bv[2]), z)). valid K({a}:sbf)', 'T')
refused('term_alone', 'the name of a value is bound in a formula, and a term alone has none',
        f'n {TO_Q}({{a}}:sbf)', 'in a term outside all formulas')
refused('overflow_off_width', 'a value has no name that can be written: with overflow off the shift is wider than the value',
        'overflow off. valid all x:bv[2] hemi({#b01}:bv[2] -> {#b10}:bv[2])(x) = (x << {1}:bv[2])', 'the value of an operator =')
by_reason(N, 'fex_beside', 'an operator that is not applied to the variable of fex: the join of x & J over all x is J',
          'valid (fex x:sbf (x & hemi({p}:sbf -> {q}:sbf)({p}:sbf))) = {q}:sbf', 'T')
# Several texts typed as one: the values of their operators have types of their own. y, x and o1 are of type tau,
# which has elements other than 0 and 1; bv[1], the type of the value in the other text, has none.
ONE = 'ex g:hemi<sbf,bv[1]> g({p}:sbf) = {#b1}:bv[1]'
ALL = '(all y (hemi({p}:sbf -> y)({p}:sbf) = y && (y = 0 || y = 1)))'
START = '(hemi({p}:sbf -> o1[0])({p}:sbf) = o1[0] && o1[0] != 0 && o1[0] != 1)'
by_reason(N, 'history_all', 'not every y is 0 or 1', f'{ONE}. sat %1 && {ALL}', 'F')
by_reason(N, 'history_all_written', 'the same with the formula in the place of %1', f'sat ({ONE}) && {ALL}', 'F')
by_reason(N, 'history_valid', 'the premise is true', f'{ONE}. valid %1 -> {ALL}', 'F')
by_reason(N, 'history_ex', 'some x is neither', f'{ONE}. sat %1 && ex x (hemi({{p}}:sbf -> x)({{p}}:sbf) = x && x != 0 && x != 1)', 'T')
by_reason(N, 'history_other_order', 'the same with %1 behind', f'{ONE}. sat {ALL} && %1', 'F')
by_reason(N, 'history_overflow_off', 'the types are found in several rounds then', f'overflow off. {ONE}. sat %1 && {ALL}', 'F')
by_reason(N, 'history_finite', 'and over finite traces', f'set ltl-semantics finite. {ONE}. sat %1 && {ALL}', 'F')
by_reason(N, 'history_twice', 'a formula beside itself', f'{ONE}. sat %1 && %1 && !{ALL}', 'T')
by_reason(N, 'history_two', 'two formulas with values of two types', f'{ONE}. ex h:hemi<sbf,sbf> h({{p}}:sbf) = {{q}}:sbf. sat %1 && %2', 'T')
by_reason(N, 'braces_value', 'o1 can start with an element that is neither, and the constant is 1', f'sat {START} && ({{{ONE}}}:tau = 1)', 'T')
by_reason(N, 'braces_value_not', 'so not every run is without one', f'valid ({{{ONE}}}:tau = 1) -> !{START}', 'F')
by_reason(N, 'braces_two_types', 'a value of type bv[2], and one of type sbf in the braces',
          'sat (ex h:hemi<sbf,bv[2]> h({p}:sbf) = {#b01}:bv[2]) && {ex g:hemi<sbf,sbf> g({p}:sbf) = {q}:sbf}:tau = 1', 'T')
by_reason(N, 'definitions_finite', 'over finite traces a definition keeps the names of its text',
          'set ltl-semantics finite. J(z:sbf) := (ex h:hemi<sbf,bv[2]> h(z) = {#b01}:bv[2]). '
          'L(z:sbf) := (ex h:hemi<sbf,sbf> h(z) = {q}:sbf). sat J({p}:sbf) && L({p}:sbf)', 'T')
refused('bound_in_constant', 'the argument of a constant is given with it, so it holds no name that is bound',
        'sat ex r:hemi<sbf,sbf> (r({a}:sbf) = 0 && <:s>:hemi<sbf,sbf>(r({a}:sbf)) = 1)', 'with the variable r')
refused('stream_in_definition', 'also not a stream that a definition reads',
        'k() := i1[0]:sbf. sat <:r>:hemi<sbf,sbf>(k()) = i1[0]:sbf', 'whose definition reads a stream')
refused('fall', 'fall x h(x) is the meet of all values, not of those at 0 and 1',
        "valid (fall x:bv[2] (hemi({#b01}:bv[2] -> {#b11}:bv[2])(x) | x')) = 1", 'the variable x of fall stands in the argument')
refused('fex_in_definition', 'the same through a definition',
        "J(x) := hemi({p}:sbf -> {q}:sbf)(x). valid (fex x:sbf J(x)) = {q}:sbf", 'variable of a fall or fex')
by_reason('depth', 'constant_in_braces', 'The outer operator can be the zero map. The inner r is an element.',
          'sat <:r>:hemi<tau,tau>({<:r> = 0}:tau) = 0', 'T')

# --- random sentences -----------------------------------------------------------------------------------------------------
class Maker:
    def __init__(self, seed): self.r = random.Random(seed)

    def term(self, atoms, ops, depth, sort):
        """atoms: name -> sort; ops: written name -> (domain, range)."""
        r = self.r
        fits = [o for o, (_, c) in ops.items() if c == sort]
        k = r.random()
        if depth and fits and k < .45:
            o = r.choice(fits)
            return f'{o}({self.term(atoms, ops, depth - 1, ops[o][0])})'
        if depth and k < .7: return f"({self.term(atoms, ops, depth - 1, sort)} {r.choice('&|^')} {self.term(atoms, ops, depth - 1, sort)})"
        if depth and k < .8: return self.term(atoms, ops, depth - 1, sort) + "'"
        have = [a for a, s in atoms.items() if s == sort]
        return r.choice(have) if have and k < .97 else r.choice('01')

    def atom(self, atoms, ops, sorts):
        s = self.r.choice(sorts)
        a, b = self.term(atoms, ops, 2, s), self.r.choice(['0', '1', self.term(atoms, ops, 1, s)])
        return f"{a} {self.r.choice(['=', '=', '!='])} {b}"

    def matrix(self, atoms, ops, sorts, n):
        parts = [self.atom(atoms, ops, sorts) for _ in range(n)]
        out = parts[0]
        for p in parts[1:]: out = f"({out} {self.r.choice(['&&', '&&', '||', '->', '<->'])} {p})"
        return out if n > 1 else f'({out})'


def random_cases(group, seed, make, want, limit=4000):
    """`want` cases with as many T as F, each applying an operator."""
    m, count, seen, n = Maker(seed), {'T': 0, 'F': 0}, set(), 0
    for _ in range(limit):
        c = make(m)
        if c in seen: continue
        seen.add(c)
        t = time.time()
        try: ans = oracle.decide(c)
        except (oracle.Unsupported, TypeError): continue
        finally: slow.append((time.time() - t, group))
        if count[ans] >= (want + 1) // 2: continue
        count[ans] += 1; n += 1
        cases.append((group, f'{n:02d}', None, c, ans, None))
        if n == want: return
    raise SystemExit(f'{group}: {n} cases only, {count}')


KINDS = ('hemi', 'hom', 'xhemi')


def finite(m):
    r = m.r; k, n, c = r.choice(KINDS), r.choice((1, 2)), r.choice((1, 2))
    A, C = f'bv[{n}]', f'bv[{c}]'
    q = [f"{r.choice(('ex', 'all'))} x:{A}", f"{r.choice(('ex', 'all'))} y:{C}"]
    r.shuffle(q)
    return (f"{r.choice(('sat', 'valid'))} {r.choice(('ex', 'all'))} h:{k}<{A},{C}> {' '.join(q)} "
            + m.matrix({'x': A, 'y': C}, {'h': (A, C)}, [C], r.choice((2, 3))))


def points(m):
    r = m.r; k = r.choice(KINDS); q, d = r.choice((('ex', 'all'), ('all', 'ex')))
    two = r.random() < .4
    command = (f"{r.choice(('sat', 'valid'))} {d} a:sbf {d} b:sbf {q} h:{k} {q} x:sbf " + (f'{q} g:{r.choice(KINDS)} ' if two else '')
            + m.matrix({'a': 'sbf', 'b': 'sbf', 'x': 'sbf'}, {'h': ('sbf', 'sbf'), **({'g': ('sbf', 'sbf')} if two else {})}, ['sbf'], 2))
    # The matrix can omit either map. Only a use can infer its two algebras.
    return re.sub(r'\b([gh]):(x?hemi|hom)\b', lambda op:
                  op[0] if op[1] + '(' in command else op[0] + '<sbf,sbf>', command)


def mixed(m):
    r = m.r; k, q = r.choice(KINDS), r.choice(('ex', 'all'))
    if r.random() < .5:
        return (f"sat {q} h:{k}<bv[2],sbf> {r.choice(('ex', 'all'))} x {r.choice(('ex', 'all'))} y "
                + m.matrix({'x': 'bv[2]', 'y': 'sbf', '{p}:sbf': 'sbf'}, {'h': ('bv[2]', 'sbf')}, ['sbf'], 2))
    return (f"valid {q} h:{k}<sbf,bv[2]> {q} x {q} y "
            + m.matrix({'x': 'sbf', 'y': 'bv[2]', '{p}:sbf': 'sbf'}, {'h': ('sbf', 'bv[2]')}, ['bv[2]'], 2))


def typed(s, k):
    """The constant <:r> with its type where it is first applied."""
    return s.replace('<:r>(', f'<:r>:{k}(', 1)


def constant(m):
    r = m.r; k = r.choice(KINDS)
    return typed(f"{r.choice(('sat', 'valid'))} " + m.matrix({'{p}:sbf': 'sbf', '{q}:sbf': 'sbf', '<:a>:sbf': 'sbf'},
                 {'<:r>': ('sbf', 'sbf')}, ['sbf'], r.choice((2, 3))), k + '<sbf,sbf>')


def written(m):
    r = m.r; ps = r.choice((("{p}:sbf", "{p}:sbf'"), ('{p}:sbf',), ('{p}:sbf', '{q}:sbf')))
    h = 'hemi(' + ', '.join(f"{p} -> {m.term({'{q}:sbf': 'sbf', '{p}:sbf': 'sbf'}, {}, 1, 'sbf')}" for p in ps) + ')'
    if r.random() < .5:
        return (f'K(x) := {h}(x). {r.choice(("sat", "valid"))} {r.choice(("ex", "all"))} a:sbf {r.choice(("ex", "all"))} b:sbf '
                + m.matrix({'a': 'sbf', 'b': 'sbf'}, {'K': ('sbf', 'sbf')}, ['sbf'], 2))
    return f"valid {r.choice(('ex', 'all'))} a:sbf " + m.matrix({'a': 'sbf', '{q}:sbf': 'sbf'}, {h: ('sbf', 'sbf')}, ['sbf'], 2)


def functions(m):
    """Operators on and into functions over sbf, sbf[1] and bv[1]."""
    r = m.r; k = r.choice(KINDS + ('gh', 'lh')); q = r.choice(('ex', 'all'))
    X = r.choice((B1, S1, 'bf<bv[1]>[1->1]')); s = X if k in ('gh', 'lh') or r.random() < .6 else {B1: 'sbf', S1: 'sbf'}.get(X, 'bv[1]')
    A, C = r.choice(((X, s), (s, X))) if k not in ('gh', 'lh') else (X, X)
    return (f"{r.choice(('sat', 'valid'))} {r.choice(('ex', 'all')) if 'bv' in X or X == S1 == A else q} f:{A} {q} h:{k}<{A},{C}> {q} g:{A} {q} y:{C} "
            + m.matrix({'f': A, 'g': A, 'y': C}, {'h': (A, C)}, [C], 2))


def axioms(m):
    r = m.r; q = r.choice(('ex', 'all'))
    parts = [f"(all x:sbf ({a} & {b}' = 0))" for a, b in r.sample([('x', 'g(x)'), ('x', 'h(x)'), ('g(x)', 'h(x)'), ('h(x)', 'g(x)')], r.choice((1, 2)))]
    parts += [m.atom({'{p}:sbf': 'sbf', '{q}:sbf': 'sbf'}, {'g': ('sbf', 'sbf'), 'h': ('sbf', 'sbf')}, ['sbf']) for _ in range(2)]
    f = ('!' if r.random() < .3 else '') + parts[0]
    for p in parts[1:]: f = f"({f} {r.choice(['&&', '&&', '||', '->'])} {p})"
    return f"{r.choice(('sat', 'valid'))} {q} g:hemi<sbf,sbf> {q} h:hemi<sbf,sbf> {f}"


random_cases('finite', 1, finite, 24)
random_cases('on_functions', 7, functions, 30)
random_cases('with_axioms', 8, axioms, 20)
random_cases('points', 2, points, 24)
random_cases('mixed', 3, mixed, 16)
random_cases('constant', 4, constant, 16)
random_cases('by_values', 5, written, 16)

# Formulas that are answered are answered when they are combined: two of them that share the constant <:r>.
m = Maker(6)
for n in range(1, 7):
    k = KINDS[n % 3] + ('<sbf,sbf>' if n < 5 else '<bv[2],bv[2]>'); s = 'sbf' if n < 5 else 'bv[2]'
    names = {'<:a>:' + s: s, '<:b>:' + s: s}
    a, b = (m.matrix(names, {'<:r>': (s, s)}, [s], 2) for _ in range(2))
    while '<:r>' not in a: a = m.matrix(names, {'<:r>': (s, s)}, [s], 2)
    for name, f in (('a', a), ('b', b), ('not_a', f'!{a}'), ('and', f'{a} && {b}'), ('or', f'{a} || {b}'), ('implies', f'{a} -> {b}'),
                    ('not_and', f'!({a} && !{b})')):
        if '<:r>' not in f: continue
        for cmd in ('sat', 'valid'):
            case('closure', f'{n}_{name}_{cmd}', None, typed(f'{cmd} {f}', k))


def repeated(seed, n):
    """C1(ex/all z (z below a constant, B(z))) and C2(..) with one text B that has quantifiers of its own."""
    r, i = random.Random(seed), 0
    while i < n:
        s, consts = r.choice([('sbf', ['{a}:sbf', "{a'}:sbf", '{a b}:sbf']), ('bv[2]', ['{#b01}:bv[2]', '{#b10}:bv[2]', '{#b11}:bv[2]'])])
        kind = r.choice(['hemi', 'hom', 'xhemi'])
        want = r.choice(['h(x) != 0', "(h(x) != 0 && h(x) != 1)", 'h(x) = 1', "(h(x) & x) != 0", "(h(x) & x') != 0"])
        low = CHAIN.format(S=s, z='z').replace('h(x) != 0', want) if s != 'sbf' else f"ex x:sbf (x & z' = 0 && {want})"
        c1, c2 = r.sample(consts, 2)
        parts = [f"(ex z:{s} (z & {c}' = 0 && {low}))" for c in (c1, c2)]
        extra = r.choice(['', f' && h({c1}) != 1', f' && (h({c1}) & h({c2})) = 0'])
        yes = f"ex h:{kind}<{s},{s}> ({parts[0]} {r.choice(['&&', '&&', '||'])} {parts[1]}{extra})"
        command = 'sat ' + yes if r.random() < .6 else f'valid !({yes})'
        try: oracle.decide(command)
        except oracle.Unsupported: continue        # too many sets of types
        i += 1
        case('repeated', str(i), '', command)


repeated(11, 24)


# --- values of type tau ---------------------------------------------------------------------------------------------------
# sbf and tau are countable Boolean algebras without atoms, so they are isomorphic, and an isomorphism can take the letters
# of a command to any elements whose combinations are all different from 0. "The output number i is 0 at step 0" is such
# an element: some program does it for any choice of the i, and not for the others. So a command keeps its answer. One with
# a tuple keeps it not: the letters x1, x2, .. are the arguments there, and no two elements.
ZERO = '{{o{}[0]:sbf = 0}}:tau'


def over_tau(command):
    """The command with tau in place of sbf, or None when it holds what is no element of sbf."""
    if re.search(r'bv\[|sbf\[|bf<|qint|:=|[lg]h<|\bG\b|always|\[t|\d:sbf|hemi\(|:sbf\(|:gh\(', command): return None
    letters = sorted({l for body in re.findall(r'\{([^}]*)\}', command) for l in re.findall(r'[a-z]\d*', body)})
    if len(letters) > 3 or 'sbf' not in command: return None

    def element(m):
        body = re.sub(r'(?<=[a-z0-9\'])\s+(?=[a-z])', ' & ', m[1])
        return '(' + re.sub(r'[a-z]\d*', lambda l: f'@{letters.index(l[0]) + 1}@', body) + ')'
    out = re.sub(r'\{([^}]*)\}:sbf', element, command).replace('sbf', 'tau')
    return re.sub(r'@(\d)@', lambda m: ZERO.format(m[1]), out)


V, seen = 'tau', {}
for g, name, note, command, ans, _ in list(cases):
    carried = ans and over_tau(command)
    if not carried: continue
    seen[g] = seen.get(g, 0) + 1
    if g in ('examples', 'constants', 'names', 'readme') or seen[g] % 4 == 1:
        cases.append((V, f'{g}_{name}', None, carried, ans, None))

# without arithmetic a text means the same when widths are kept, where the types are found by other rules
W, seen = 'overflow_off', {}
for g, name, note, command, ans, _ in list(cases):
    if not ans or g == V or re.search(r'overflow|set |[+*/%]|<<|>>|>\[\d+->1\]>', command): continue
    if re.search(r':(x?hemi|hom)\b(?![<(])', command): continue  # the algebras have to be written there
    seen[g] = seen.get(g, 0) + 1
    if g in ('examples', 'readme') or seen[g] % 4 == 1:
        cases.append((W, f'{g}_{name}', None, f'overflow off. {command}', ans, None))

P, Q = ZERO.format(1), ZERO.format(2)
NOT_P = '{o1[0]:sbf != 0}:tau'
by_reason(V, 'negation', "a program that starts o1 with 0 on some inputs only is outside P and outside the negation; a hom can "
          "tell the two by it", f"valid all h:hom<tau,tau> h({P})' = h({NOT_P})", 'F')
by_reason(V, 'negation_below', 'the negation is below the complement: it asks to break P on every input',
          f"valid all h:hemi<tau,tau> h({NOT_P}) <= h({P}')", 'T')
by_reason(V, 'zero', 'no program chooses an input: this is the element 0',
          'valid all h:hemi<tau,tau> h({i1[0]:sbf = 0}:tau) = 0', 'T')
by_reason(V, 'one', 'every program has this property', 'valid all h:hom<tau,sbf> h({i1[0]:sbf = 0 || i1[0] != 0}:tau) = 1', 'T')
by_reason(V, 'one_of_two_zeros', 'each part is 0, their disjunction inside the braces is 1',
          'valid all h:hom<tau,sbf> h({i1[0]:sbf = 0 || i1[0] != 0}:tau) = (h({i1[0]:sbf = 0}:tau) | h({i1[0]:sbf != 0}:tau))', 'F')
by_reason(V, 'union_in_braces', '||| in the braces is the union of the sets',
          f'valid all h:hemi<tau,tau> h({{o1[0]:sbf = 0 ||| o2[0]:sbf = 0}}:tau) = (h({P}) | h({Q}))', 'T')
by_reason(V, 'or_in_braces', 'with || a program may choose by the input which of the two it keeps, and is in no single one',
          f'valid all h:hemi<tau,tau> h({{o1[0]:sbf = 0 || o2[0]:sbf = 0}}:tau) = (h({P}) | h({Q}))', 'F')
by_reason(V, 'to_sbf', 'union is kept from tau to sbf', f'valid all h:hemi<tau,sbf> h({P} | {Q}) = (h({P}) | h({Q}))', 'T')
by_reason(V, 'to_sbf_meet', 'P and Q can have the same value, and their meet a smaller one',
          f'valid all h:hemi<tau,sbf> h({P} & {Q}) = (h({P}) & h({Q}))', 'F')
by_reason(V, 'from_sbf', 'p and q are different from 0 and neither is below the other, so their values are free',
          f'sat ex h:hemi<sbf,tau> (h({{p}}:sbf) = {P} && h({{q}}:sbf) = {Q})', 'T')
by_reason(V, 'from_sbf_hom', "a hom gives p' the complement of P, and Q is another element",
          f"sat ex h:hom<sbf,tau> (h({{p}}:sbf) = {P} && h({{p'}}:sbf) = {Q})", 'F')
by_reason(V, 'gh_keeps', 'P and Q hold no argument x1 or x2, so a gh keeps them, and not every program is in one of them',
          f"valid ({P}, ({P})'):gh({P} | {Q}) = 1", 'F')
by_reason(V, 'gh_keeps_them', 'their union stays as it is', f"valid ({P}, ({P})'):gh({P} | {Q}) = ({P} | {Q})", 'T')
by_reason(V, 'step_zero', 'the input 0 forces the output 0',
          'realizable always (ex h:hemi<tau,tau> (h(i1[t]:tau) = o1[t]:tau && o1[t] != 0))', 'F')
# a specification with an operator is an element as any other
A, B = 'ex h:hemi<sbf,sbf> h(0) = o1[0]:sbf', 'ex h:hemi<sbf,sbf> h({p}:sbf) = o1[0]:sbf'
by_reason(V, 'braces_zero', 'every hemi has the value 0 at 0, so this says that o1 starts with 0', f'valid {{{A}}}:tau = {P}', 'T')
by_reason(V, 'braces_always', 'the same at every step',
          'valid {always (ex h:hemi<sbf,sbf> h(0) = o1[t]:sbf)}:tau = {always o1[t]:sbf = 0}:tau', 'T')
by_reason(V, 'braces_one', 'a hemi can have any value at p, so this says nothing', f'valid {{{B}}}:tau = 1', 'T')
by_reason(V, 'braces_join', 'an element and its complement', f"valid ({{{A}}}:tau | {{{A}}}:tau') = 1", 'T')
by_reason(V, 'braces_meet', 'an element and its complement', f"sat ({{{A}}}:tau & {{{A}}}:tau') != 0", 'F')
by_reason(V, 'braces_negation', 'a program can start o1 with 0 on some inputs only',
          f"valid ({{{A}}}:tau | {{!({A})}}:tau) = 1", 'F')
by_reason(V, 'connectives_join', 'the programs of a specification and all others', f'valid ({A}) ||| -({A})', 'T')
by_reason(V, 'connectives_meet', 'no program is in a set and outside', f'realizable ({A}) &&& -({A})', 'F')
by_reason(V, 'connectives_other', 'some program does not start o1 with 0', f'realizable -({A})', 'T')
# one constant operator on both sides of a connective
C = '<:r>:hemi<sbf,sbf>({p}:sbf) = '
by_reason(V, 'constant_and', '<:r>(p) is one element', f'sat ({C}0) &&& ({C}1)', 'F')
by_reason(V, 'constant_or', 'and it can be 0', f'sat ({C}0) ||| ({C}1)', 'T')
by_reason(V, 'constant_one_or_other', 'or neither 0 nor 1', f'valid ({C}0) ||| ({C}1)', 'F')
by_reason(V, 'constant_complement', 'it is 0 or it is not', f'valid ({C}0) ||| -({C}0)', 'T')
by_reason(V, 'constant_beside_h1', 'the same beside a definition with the name of the operator that is looked for',
          'h1(x:sbf) := x. sat (<:r>:hemi<sbf,sbf>(h1({p}:sbf)) = 0) &&& (<:r>(h1({p}:sbf)) = 1)', 'F')
by_reason(V, 'constant_zero', 'every hemi has the value 0 at 0', 'sat (<:r>:hemi<sbf,sbf>(0) = 0) &&& (<:r>(0) != 0)', 'F')


# --- the file ----------------------------------------------------------------------------------------------------------------
HEADER = """#
# Operators between Boolean algebras: hemi, hom, xhemi, gh, lh (docs/design/operators.md)
#
# Generated by tests/operators_oracle/gen_suite.py; do not edit by hand.
# Every T and F comes from tests/operators_oracle/oracle.py, which decides the text of the command from the definitions
# of the operators, or from the reason written above the case; never from Tau.
#

include(add_repl_test)

# operators_answer(<name> T|F <command>): this answer and not the other.
function(operators_answer name answer cmd)
	if(answer STREQUAL "T")
		set(_other "F")
	else()
		set(_other "T")
	endif()
	add_repl_test(operators-${name} "${cmd}" "%[0-9]+: ${answer}[\\r\\n]" NO_TRACE TIMEOUT 60
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|%[0-9]+: ${_other}[\\r\\n]" ${ARGN})
endfunction()

# operators_refused(<name> <regex> <command>): no answer, and a message that says why.
function(operators_refused name regex cmd)
	add_repl_test(operators-${name} "${cmd}" "${regex}" NO_TRACE TIMEOUT 60
		FAIL_REGEX "%[0-9]+: [TF][\\r\\n]|Syntax Error|Assertion|terminate called|Aborted" ${ARGN})
endfunction()
"""


def text():
    out, group = [HEADER], None
    for g, name, note, cmd, ans, regex in cases:
        if g != group: out.append(f'\n# --- {g}\n'); group = g
        assert not set(cmd) & set('"$;\\`'), cmd
        if note: out.append(f'# {note}')
        req = ' REQUIRES bv' if re.search(r'\bbv\[|\bint\[|\bfloat\[', cmd) else ''
        # inside "..." of the shell
        out.append(f'operators_{"refused" if regex else "answer"}({g}-{name} {chr(34) + regex + chr(34) if regex else ans}\n\t"{cmd.replace("!", "!")}"{req})')
    return '\n'.join(out) + '\n'


def main(argv):
    t = text()
    if '--tsv' in argv:
        with open(argv[argv.index('--tsv') + 1], 'w') as f:
            f.writelines(f'{c[3]}\t{c[4]}\n' for c in cases if c[4])
    n = {k: sum(c[4] == k for c in cases) for k in ('T', 'F', None)}
    print('slowest:', ', '.join(f'{n} {t:.1f} s' for t, n in sorted(slow, reverse=True)[:4]))
    print(f'{len(cases)} cases: {n["T"]} T, {n["F"]} F, {n[None]} refused')
    if '--check' in argv:
        same = os.path.exists(OUT) and open(OUT).read() == t
        print('the same' if same else 'DIFFERS: ' + OUT)
        return 0 if same else 1
    with open(OUT, 'w') as f: f.write(t)
    return 0


if __name__ == '__main__': sys.exit(main(sys.argv[1:]))
