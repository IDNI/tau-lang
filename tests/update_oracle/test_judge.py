"""Self-checks of the judge on the prompts and wanted answers of the suite."""
from pathlib import Path
import re
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
from judge import Update, SeesPlayed, HISTORY, UNREAD, IMPOSSIBLE, TAKEN

SOURCE = Path(__file__).resolve().parents[1] / 'repl/regressions/updates.txt'
BLOCKS = dict(re.findall(r'^([a-z0-9_]+)\n((?:\t[^\n]*\n?)+)', SOURCE.read_text(), re.M))

# Name each case, so removing one cannot silently reduce coverage. Only the
# revision is under test, not the encoding of input values as elements of tau.
CASES = """
update_that_reads_an_input_before_it_is_there
update_reads_an_input_as_far_back_as_the_run_keeps
update_that_reads_an_input_the_run_no_longer_keeps_is_refused
update_reads_an_input_33_steps_back_where_the_run_keeps_40
update_reads_the_first_input_where_the_run_keeps_every_step
update_reads_an_output_as_far_back_as_the_run_keeps
update_that_reads_an_output_the_run_no_longer_keeps_is_refused
update_reads_an_output_33_steps_back_where_the_run_keeps_40
update_reads_the_first_output_where_the_run_keeps_every_step
update_that_looks_back_further_than_the_run_keeps
update_that_reads_a_step_the_run_no_longer_keeps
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
update_with_a_starred_step_before_the_run_holds_once
update_with_a_starred_step_before_the_run_holds_ever_since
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
once_with_a_forward_read_is_met_by_the_program
once_does_not_see_a_witness_that_needs_no_missing_read
once_whose_only_witness_is_the_missing_read
missing_step_in_a_rule_that_u_does_not_take
""".split()

INPUT_CASES = """
update_that_asks_for_an_input_before_the_start
update_that_reads_an_input_it_has_no_value_for
update_with_a_past_input_reads_ahead
update_that_looks_back_at_an_input_nobody_read
update_that_looks_back_two_steps_at_an_input_nobody_read
guard_beside_an_unread_look_back_in_once
an_input_not_read_before_an_update_with_goals
an_input_not_read_before_an_update_without_goals
two_rules_on_an_input_not_read_have_one_answer_beside_a_goal
two_rules_on_an_input_not_read_have_one_answer_without_a_goal
an_update_that_asks_for_the_value_of_an_input_not_read_with_goals
an_update_that_asks_for_the_value_of_an_input_not_read_without_goals
an_update_that_asks_for_the_value_of_an_input_not_read_beside_an_event
an_update_that_copies_an_input_not_read
an_update_that_copies_an_input_not_read_two_steps_back
an_update_that_copies_an_input_not_read_two_steps_back_guarded
an_update_that_copies_an_input_not_read_with_goals
an_update_that_copies_an_input_not_read_with_a_star
an_update_that_copies_an_input_not_read_with_a_star_beside_a_goal
an_update_that_compares_an_input_not_read_with_a_star_by_an_inequation
an_update_that_copies_an_input_from_its_second_step_on
an_input_read_before_an_update_with_goals
an_input_read_before_an_update_without_goals
a_starred_copy_of_an_input_that_was_read_keeps_its_value
a_starred_read_under_a_past_operator_skips_the_step_nobody_read
a_starred_read_under_a_past_operator_does_not_see_the_steps_that_were_read
""".split()

# The once begins with the update, which has no program that meets it.
IMPOSSIBLE_CASES = """
once_at_a_step_before_the_stream_was_there
once_does_not_see_a_witness_that_needs_no_missing_read
once_whose_only_witness_is_the_missing_read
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
    # In the file fixtures with sbf inputs the only predicate on a
    # sample is "equals 1". Its two answers are represented by 1 and 0.
    text = text.replace('a[t]', 'o1[t]').replace('b[t-', 'i2[t-')
    # Recurring goals here constrain only a separate o3 which can
    # alternate forever, independently of every choice of o4 and i5.
    text = re.sub(r'(?: && G F \(o3\[t\]:bv\[1\] = [01]\))+$', '', text)
    # The long goals can witness only at the origin. Keep the actual
    # distance, without storing 34 rows of every possible continuation.
    text = re.sub(r'(\[t = 0\] && [io]1\[)t(-3[234]\])', r'\1\2', text)
    # For the 40-step copy its first equation alone separates two
    # completions. All later equations can hold on the very same tail.
    text = text.replace('G(o3[t]:bv[1] = o9[t-40]:bv[1])', 'o3[0]:bv[1] = o9[-40]:bv[1]')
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
        if offered[0] in ('0', '1'):
            offered.pop(0)  # i5 at the same step, recorded below
    count = 2 if 'u[t] = i1[t] & i2[t]' in run else 1
    texts = [one_bit(line) for line in offered[:count]]
    constants = {key: int(bit) for key, bit in
                 re.findall(r'(o\d+)\[t\]:bv\[\d+\] = \{?([01])', run)}
    past = [constants.copy() for _ in range(n)]
    if 'o1[t]:bv[1] = 0 <-> [t = 0]' in run:
        past[1]['o1'] = 1
    inputs = []
    for key, data in re.findall(r'^\tinput (i[123]|b) ([01x ]+)$', block, re.M):
        source = 'i2' if key == 'b' else key
        values = data.split()
        copied = re.search(r'(o\d+)\[t\]:bv\[1\] = ' + source + r'\[t\]', run)
        for j, row in enumerate(past):
            # The i3 copies in these two runs start after the offer.
            if copied and '[t >' not in run:
                row[copied[1]] = row[source] = int(values[j])
            else:
                row[source] = None
        inputs = [{source: int(bit)} for bit in values[n:]]
    if 'o2[t]:bv[1] = i5[t]' in run:
        # i0 is asked before i5. The copy is live on both old steps,
        # only at zero, or on neither step.
        bits = iter(int(s) for s in lines[i+1:] if s in ('0', '1'))
        for j, row in enumerate(past):
            read = '[t >' not in run or (j == 0 and '[t = 0]' in run)
            row['i5'] = next(bits) if read else None
        inputs = [{'i5': bit} for bit in bits]
    keep = re.search(r'set revision-history-steps (\d+)', block)
    update = cls(texts, past, definitions, keep=int(keep[1]) if keep else 32)
    inputs = [{k: v for k, v in row.items() if k in update.names} for row in inputs]
    return update, past, inputs


class FoldFirst(Update):
    def comparison(self, f, trace, t):
        if f[2] == f[3]:
            return f[1] == '='
        return super().comparison(f, trace, t)


class ShareByText(Update):
    def comparison(self, f, trace, t):
        key = super().comparison(f, trace, t)
        return f if type(key) is int else key


class UnreadAsNew(Update):
    def __init__(self, text, past, *args, **kwargs):
        past = [{k: bit for k, bit in row.items() if bit is not None} for row in past]
        super().__init__(text, past, *args, **kwargs)


class JudgeTests(unittest.TestCase):
    def test_revision_reads_the_written_updates(self):
        for name in CASES + INPUT_CASES:
            with self.subTest(case=name):
                update, past, inputs = fixture(name)
                block = BLOCKS[name]
                expected = TAKEN
                if re.search(r'\tright text .*(no update|refus)', block):
                    expected = (IMPOSSIBLE if name in IMPOSSIBLE_CASES else
                                UNREAD if name in INPUT_CASES else HISTORY)
                outputs = re.findall(r'\tright (o\d+|a) ([01x ]+)', block)
                steps = max([2] + [len(s.split()) - len(past) for _, s in outputs])
                answer, rows = update.judge(steps, inputs)
                self.assertEqual(answer, expected, block)
                if name == 'update_with_a_past_input_reads_ahead':
                    self.assertIn(r'right text o2\[2\] := ' + str(rows[1]['o2']), block)
                for stream, values in outputs:
                    if stream == 'a':
                        stream = 'o1'
                    if stream == 'o2' and 'i1[t] = 0' in block:
                        continue  # zero test of a tau value, outside revision
                    for i, value in enumerate(values.split()[len(past):]):
                        if value != 'x':
                            row = rows[i] if answer == TAKEN else past[-1]
                            # After an actual 0 the one-way implication
                            # leaves the output free. The run chooses 0.
                            if (name.startswith('an_input_not_read_before_an_update_') or
                                    name == 'update_that_looks_back_two_steps_at_an_input_nobody_read') and value == '0':
                                self.assertNotIn(stream, row, block)
                                continue
                            self.assertEqual(row.get(stream), int(value), block)

    def test_refused_offer_commits_the_step_that_carried_it(self):
        block = BLOCKS['unbounded_history_keeps_the_input_of_a_step_whose_update_was_refused']
        first, second = re.findall(r'\t> (G\(o[45].*)', block)
        data = re.search(r'\tinput i2 ([01 ]+)', block)[1]
        run = [{'i2': int(b), 'o1': int(b)} for b in data.split()]
        self.assertIn('right text no update was performed', block)
        self.assertEqual(Update(first, run[:2], keep=0).judge()[0], HISTORY)
        answer, rows = Update(second, run[:3], keep=0).judge(2)
        self.assertEqual(answer, TAKEN)
        values = ' '.join(str(row['o5']) for row in rows)
        self.assertIn('right o5 x x x ' + values, block)

    def test_stars_and_guards_only_excuse_the_missing_input(self):
        for name in ('an_update_that_copies_a_new_input_with_a_star',
                     'an_update_that_compares_a_new_input_with_a_star_by_an_inequation',
                     'an_update_that_copies_a_new_input_from_its_second_step_on'):
            with self.subTest(case=name):
                update, _, _ = fixture(name)
                values = re.findall(r'^\t> ([01])$', BLOCKS[name], re.M)
                answer, rows = update.judge(2, [{'i5': int(b)} for b in values])
                self.assertEqual(answer, TAKEN)
                result = ' '.join(str(row.get('o4', 'x')) for row in rows)
                self.assertIn('right o4 x x ' + result, BLOCKS[name])

    def test_a_known_zero_cannot_witness_once(self):
        name = 'update_that_asks_for_a_past_input_is_refused'
        update, past, inputs = fixture(name)
        self.assertEqual(update.judge(2, inputs)[0], IMPOSSIBLE)
        self.assertIn('right no Updated specification', BLOCKS[name])
        values = [row['o9'] for row in past] + [row['i2'] for row in inputs]
        self.assertIn('right o9 ' + ' '.join(map(str, values)), BLOCKS[name])

    def test_only_the_other_side_of_an_unread_copy_can_play(self):
        # A program belongs to a union if it meets one side. In these
        # two prompts the meet, if present, applies to each side.
        for name in ('a_side_that_copies_an_input_not_read_is_not_taken',
                     'an_unread_copy_loses_to_a_playable_side_beside_a_goal'):
            with self.subTest(case=name):
                block = BLOCKS[name]
                *goals, copy, constant = re.findall(r'\{ (.*?) \}:tau', block)
                past = [{'i5': None}, {'i5': None}]
                self.assertEqual(Update(goals + [copy], past).judge()[0], UNREAD)
                status, rows = Update(goals + [constant], past).judge(2)
                self.assertEqual(status, TAKEN)
                self.assertIn('right o4 x x ' + ' '.join(str(r['o4']) for r in rows), block)

    def test_two_values_already_rule_out_the_wide_copy(self):
        block = BLOCKS['update_that_reads_an_input_of_the_step_before_for_the_first_time']
        text = re.search(r'\t> (always .*i4\[t-1\].*)', block)[1]
        # No output can copy even the two values 0 and 1 of the word.
        update = Update(text.replace('bv[8]', 'bv[1]'), [{'i4': None}, {'i4': None}])
        self.assertEqual(update.judge()[0], UNREAD)
        self.assertIn('right o1 7 7 7', block)

    def test_a_past_operator_begins_at_step_0_of_the_update(self):
        text = 'G (o2[t]:bv[1] = 1 <-> O (i2[t]:bv[1] = 1))'
        # Whether the step before was 1, 0, not read, or without the stream
        # makes no difference, since the once does not see it.
        for past in ({'i2': 1}, {'i2': 0}, {'i2': None}, {}):
            for bits in ((0, 0), (0, 1), (1, 0)):
                rows = [{'o2': bits[0]}, {'o2': max(bits)}]
                self.assertEqual(Update(text, [past]).judge(2, [{'i2': b} for b in bits]), (TAKEN, rows))
        # A read by name sees it.
        copy = 'G ([t = 0] -> (o2[t]:bv[1] = 1 <-> i2[t-1]:bv[1] = 1))'
        self.assertEqual(Update(copy, [{'i2': 1}]).judge(), (TAKEN, [{'o2': 1}]))
        self.assertEqual(Update(copy, [{'i2': None}]).judge()[0], UNREAD)
        self.assertEqual(Update(copy, [{}]).judge()[0], HISTORY)

    def test_the_same_discarded_sample_has_one_bit(self):
        past = [{'o1': 1}, {'o1': 0}]
        same = 'G ([t = 0] -> o1[-2]:bv[1] = o1[t-2]:bv[1])'
        self.assertEqual(Update(same, past, keep=1).judge()[0], TAKEN)
        self.assertEqual(Update(same, [{}, past[1]], keep=1).judge()[0], HISTORY)
        copy = 'G (o2[t]:bv[1] = o1[-2]:bv[1])'
        self.assertEqual(Update(copy, past, keep=1).judge()[0], HISTORY)
        self.assertEqual(Update(copy, past, keep=2).judge(), (TAKEN, [{'o2': 1}]))

    def test_one_program_can_meet_the_goal_at_different_dates(self):
        goal = 'F ([t < 2] && o3[t]:bv[1] = i2[-1]:bv[1])'
        past = [{'i2': None}]
        # 01 and 10 each cover both possibilities, neither step is forced.
        self.assertEqual(Update(goal, past).judge(2), (TAKEN, [{}, {}]))
        self.assertEqual(Update(goal.replace('< 2', '< 1'), past).judge()[0], UNREAD)

    def test_four_wrong_rules_lose_on_agreed_questions(self):
        for mutant, name, right, wrong in [
            (FoldFirst, 'missing_stream_compared_with_itself_in_a_live_update', HISTORY, TAKEN),
            (ShareByText, 'missing_stream_beside_its_own_negation_in_a_live_update', HISTORY, TAKEN),
            (SeesPlayed, 'once_at_a_step_before_the_stream_was_there', IMPOSSIBLE, HISTORY),
            (UnreadAsNew, 'update_that_looks_back_at_an_input_nobody_read', TAKEN, HISTORY),
        ]:
            with self.subTest(rule=mutant.__name__):
                self.assertEqual(fixture(name)[0].judge()[0], right)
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
