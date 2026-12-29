"""Self-checks of the judge on the prompts and wanted answers of the suite."""
from pathlib import Path
import re
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
from judge import Update, HISTORY, IMPOSSIBLE, TAKEN

SOURCE = Path(__file__).resolve().parents[1] / 'repl/regressions/updates.txt'
BLOCKS = dict(re.findall(r'^([a-z0-9_]+)\n((?:\t[^\n]*\n?)+)', SOURCE.read_text(), re.M))

# Name each case, so removing one cannot silently reduce coverage. Only the
# revision is under test, not the encoding of input values as elements of tau.
CASES = """
update_that_reads_an_input_before_it_is_there
update_beside_a_step_before_the_run_that_nothing_depends_on
update_that_depends_on_a_step_before_the_run
meet_with_zero_hides_a_missing_stream_in_a_live_update
shift_of_a_whole_word_hides_a_missing_stream_in_a_live_update
missing_stream_compared_with_itself_in_a_live_update
missing_stream_beside_its_own_negation_in_a_live_update
meet_with_zero_of_a_step_that_was_played
meet_with_zero_hides_a_missing_stream_in_one_of_two_values
meet_with_zero_hides_a_missing_stream_in_a_constant_update
missing_stream_in_a_call_that_compares_it_with_itself
missing_stream_in_a_union_that_is_true_without_it
missing_stream_in_a_union_of_four_that_is_true_without_it
missing_stream_behind_a_clock_of_the_run_that_is_over
union_beside_a_step_before_the_run_that_nothing_depends_on
update_that_asks_for_an_input_before_the_start
update_that_reads_an_input_it_has_no_value_for
update_with_a_starred_step_before_the_run_holds_once
update_with_a_starred_step_before_the_run_does_not_hold_ever_since
a_starred_read_far_back_in_an_update
missing_stream_that_only_the_normal_form_loses
missing_step_in_a_goal_that_a_later_step_meets
missing_step_on_the_left_of_a_since_that_holds_at_once
missing_step_in_a_side_that_the_rest_excludes
missing_step_in_a_side_that_the_same_always_excludes
missing_step_in_a_side_that_nothing_excludes
missing_step_in_a_side_that_the_next_step_excludes
played_zero_covers_the_only_step_before_the_run
played_zero_covers_a_missing_step_that_the_text_keeps
played_zero_leaves_a_missing_step_open
a_clock_covers_2_steps_of_a_folded_read
a_clock_covers_1000000000_steps_of_a_folded_read
a_clock_leaves_1000_steps_of_a_folded_read_open
missing_read_of_two_steps_in_a_side_that_nothing_excludes
last_chance_for_an_open_goal
since_needs_the_first_witness_of_once_even_when_its_left_side_holds
testing_the_input_for_zero_does_not_supply_its_past
goal_that_hangs_on_two_comparisons_with_a_missing_step
missing_step_below_a_negated_always
played_step_that_meets_the_goal_beside_a_missing_one
change_that_the_update_itself_brings_meets_the_goal
change_that_only_the_missing_step_can_bring
played_zero_covers_a_step_of_a_new_stream
once_at_a_step_before_the_stream_was_there
missing_step_that_matters_for_another_input
goal_with_a_missing_step_on_the_left_of_a_since_that_holds_at_once
missing_step_in_a_condition_with_two_equal_answers
open_once_beside_a_rule_that_settles_it
played_zero_covers_a_fixed_step_of_a_new_stream
played_zero_inside_a_comparison_cannot_supply_a_missing_bit
two_missing_comparisons_coincide_only_after_substituting_a_played_zero
missing_step_in_a_union_of_two_texts
missing_step_in_a_complement_of_a_text
a_rule_that_holds_covers_1000_steps_of_a_folded_read
meet_loses_a_second_offer_that_folds_to_one
meet_loses_a_second_offer_that_folds_to_the_first
fixed_zero_hides_a_missing_relative_read_in_a_reflexive_equality
a_dropped_step_masks_a_later_unplayed_step_inside_since
once_mistakes_a_forward_read_for_the_current_played_zero
once_forgets_a_witness_that_does_not_need_the_missing_read
once_whose_only_witness_is_the_missing_read
missing_step_in_a_rule_that_u_does_not_take
""".split()


def one_bit(text):
    """Projections for these fixtures only. Keep the written occurrences."""
    # The wide words here distinguish only {0} and {1}, compare with
    # themselves, or occur only at a missing step. The two sbf witnesses
    # distinguish zero from nonzero only (the read is missing at run=0).
    text = re.sub(r':(?:bv\[[23]\]|sbf)', ':bv[1]', text)
    text = text.replace('o9[t-1] &', 'o9[t-1]:bv[1] &')
    # The shift's only live comparison reads absent o9[0]. Its other
    # operands cannot affect the free truth bit.
    text = text.replace('o1[t]:bv[1] + (o9[t-1]:bv[1] >> {3})', 'o9[t-1]:bv[1]')
    # The clock and the self-read move together. For every k >= 2 there
    # is a gap at zero, and every position from k on has a value.
    text = re.sub(r'\b(?:1000|1000000000)\b', '3', text)
    # Both observed steps miss this starred read for any distance >= 3.
    # The all-ones continuation always satisfies the implication.
    text = text.replace('t-17000*', 't-3*')
    # In the first since, G(o1=1) guarantees F(o1=1) even in the played
    # prefix. In the other, the right side already holds at the root.
    text = text.replace('(F (o1[t]:bv[1] = 1)) S', 'T S')
    text = text.replace('(F (o9[t-1]:bv[1] = 1)) S [t = 0]', '(o9[t-1]:bv[1] = 1) S [t = 0]')
    if text.endswith("}:tau'"):
        text = '-' + text[:-1]
    # Without inputs each program is one trace (README).
    if '|||' in text or text.startswith(('-', '{')):
        if re.search(r'i\d+\[', text):
            raise ValueError('program union or complement with inputs')
        text = re.sub(r'\{ (.*?) \}:tau', r'(\1)', text)
        text = text.replace('|||', '||').replace(' | ', ' || ')
        if text.startswith('-'):
            text = '!' + text[1:]
    return text


def fixture(name, cls=Update):
    block = BLOCKS[name]
    lines = re.findall(r'^\t> (.+)$', block, re.M)
    i = next(i for i, line in enumerate(lines) if 'run ' in line)
    run = lines[i]
    definitions = [line for line in lines[:i] if '(x:bv[1]) :=' in line]
    offered = lines[i+1:]
    if not offered:
        offered = [re.search(r'u\[t\] = \{ (.*) \}:tau', run)[1]]
    n = 1
    while offered[0] == 'F':
        n += 1
        offered.pop(0)
    count = 2 if 'u[t] = i1[t] & i2[t]' in run else 1
    texts = [one_bit(line) for line in offered[:count]]
    constants = {key: int(bit) for key, bit in
                 re.findall(r'(o\d+)\[t\]:bv\[\d+\] = \{?([01])', run)}
    past = [constants.copy() for _ in range(n)]
    if 'o1[t]:bv[1] = 0 <-> [t = 0]' in run:
        past[1]['o1'] = 1
    if 'o2[t]:bv[1] = i2[t]' in run:
        past[0]['o2'] = past[0]['i2'] = int(re.search(r'\tinput i2 ([01])', block)[1])
    # In the one dropped-step fixture [run >= 2] resets S at step 1,
    # so supplying step 0 cannot affect the result.
    return cls(texts, past, definitions), past


class FoldFirst(Update):
    def comparison(self, f, trace, t):
        if f[2] == f[3]:
            return f[1] == '='
        return super().comparison(f, trace, t)


class ShareByText(Update):
    def comparison(self, f, trace, t):
        key = super().comparison(f, trace, t)
        return f if type(key) is int else key


class ForgetPlayedPrefix(Update):
    def __init__(self, *args):
        super().__init__(*args)
        self.warm = 0


class JudgeTests(unittest.TestCase):
    def test_revision_reads_the_written_updates(self):
        for name in CASES:
            with self.subTest(case=name):
                update, past = fixture(name)
                block = BLOCKS[name]
                expected = HISTORY if re.search(r'\tright text .*(no update|refus)', block) else TAKEN
                answer, rows = update.judge(2)
                self.assertEqual(answer, expected, block)
                for stream, values in re.findall(r'\tright (o\d+) ([01x ]+)', block):
                    if stream == 'o2' and 'i1[t] = 0' in block:
                        continue  # zero test of a tau value, outside revision
                    for i, value in enumerate(values.split()[len(past):]):
                        if value != 'x':
                            row = rows[i] if answer == TAKEN else past[-1]
                            self.assertEqual(row.get(stream), int(value), block)

    def test_refused_offer_commits_the_step_that_carried_it(self):
        block = BLOCKS['unbounded_history_keeps_the_input_of_a_step_whose_update_was_refused']
        first, second = re.findall(r'\t> (G\(o[45].*)', block)
        data = re.search(r'\tinput i2 ([01 ]+)', block)[1]
        run = [{'i2': int(b), 'o1': int(b)} for b in data.split()]
        self.assertIn('right text no update was performed', block)
        self.assertEqual(Update(first, run[:2]).judge()[0], HISTORY)
        answer, rows = Update(second, run[:3]).judge(2)
        self.assertEqual(answer, TAKEN)
        values = ' '.join(str(row['o5']) for row in rows)
        self.assertIn('right o5 x x x ' + values, block)

    def test_a_star_only_excuses_the_missing_input(self):
        name = 'an_update_that_copies_a_new_input_with_a_star'
        update, _ = fixture(name)
        values = re.findall(r'^\t> ([01])$', BLOCKS[name], re.M)
        answer, rows = update.judge(2, [{'i5': int(b)} for b in values])
        self.assertEqual(answer, TAKEN)
        self.assertNotIn('o4', rows[0])
        self.assertIn('right o4 x x x ' + str(rows[1]['o4']), BLOCKS[name])

    def test_three_wrong_rules_lose_on_agreed_questions(self):
        for mutant, name, wrong in [
            (FoldFirst, 'missing_stream_compared_with_itself_in_a_live_update', TAKEN),
            (ShareByText, 'missing_stream_beside_its_own_negation_in_a_live_update', TAKEN),
            (ForgetPlayedPrefix, 'once_at_a_step_before_the_stream_was_there', IMPOSSIBLE),
        ]:
            with self.subTest(rule=mutant.__name__):
                self.assertEqual(fixture(name)[0].judge()[0], HISTORY)
                self.assertEqual(fixture(name, mutant)[0].judge()[0], wrong)

    def test_one_occurrence_keeps_its_choice_when_revisited(self):
        # The once at steps 0 and 1 sees just one possible witness. Either
        # it agrees with [t = 0] now, or it agrees at the next step.
        goal = 'F ([t < 2] && (O ([run = 0] && o9[t]:bv[1] = 1) <-> [t = 0]))'
        self.assertEqual(Update(goal, [{}]).judge()[0], TAKEN)
        # Now two *different* dates of the same comparison may disagree
        # with the clock at both steps.
        goal = 'F ([t < 2] && ((o9[t-2]:bv[1] = 1) <-> [t = 0]))'
        self.assertEqual(Update(goal, [{}]).judge()[0], HISTORY)

    def test_a_program_must_work_for_every_future_input(self):
        # The first program can copy today's input. The second would
        # have to predict tomorrow's, though each input word has a copy.
        copy = 'G (o1[t]:bv[1] = i2[t]:bv[1])'
        self.assertEqual(Update(copy, [{}]).judge(), (TAKEN, [{}]))
        predict = Update(copy.replace('i2[t]', 'i2[t+1]'), [{}])
        self.assertEqual(predict.judge(2, [{'i2': 0}, {'i2': 1}])[0], IMPOSSIBLE)
        # An impossible conjunct masks a missing comparison on every trace.
        update = ['o1[-1]:bv[1] = 1', 'G (o9[t-1]:bv[1] = 0)']
        self.assertEqual(Update(update, [{'o1': 0}]).judge()[0], IMPOSSIBLE)


if __name__ == '__main__':
    unittest.main()
