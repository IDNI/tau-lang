#
# A variable named G, O or H, a run of one-letter variables spelling
# always, sometimes, once or historically, or a name that starts with such a
# word, printed at the start of a formula, does not read back as the prefix
# operator: the conjunction after such a word keeps its `&`, and a longer
# name is written in parentheses.
#

include(add_repl_test)

# A and E are names and no operators, so nothing keeps their products apart
add_repl_test(print_operator_letters-A_and_name "(A x) = 0" "%1: Ax = 0")
add_repl_test(print_operator_letters-E_and_name "(E x) = 0" "%1: Ex = 0")
add_repl_test(print_operator_letters-G_and_name "(G x) = 0" "%1: G&x = 0")
add_repl_test(print_operator_letters-O_and_name "(O x) = 0" "%1: O&x = 0")
add_repl_test(print_operator_letters-H_and_name "(H x) = 0" "%1: H&x = 0")
add_repl_test(print_operator_letters-G_and_1 "(G 1) = 0" "%1: G&1 = 0")
add_repl_test(print_operator_letters-name_after_G "(G1) = 0" "%1: [(]G1[)] = 0")
add_repl_test(print_operator_letters-name_after_G_and_name "(G1) x = 0"
	"%1: [(]G1[)]x = 0")
add_repl_test(print_operator_letters-spelled_always "a l w a y s x = 0"
	"%1: always&x = 0")
add_repl_test(print_operator_letters-spelled_once "o n c e x = 0"
	"%1: once&x = 0")
add_repl_test(print_operator_letters-under_a_quantifier "ex x (G x) = 0"
	"%1: ex b1 G&b1 = 0")
add_repl_test(print_operator_letters-not_at_the_start "x = G y" "%1: x = Gy")
# the normal form sorts G first; the history reference reads it back
add_repl_test(print_operator_letters-history_reads_the_normal_form
	"n x G = 0 && x != 0. solve (%1)" "x := ")
add_repl_test(print_operator_letters-history_reads_the_name
	"(G1) = 0. n (%1) <-> ((G1) = 0)" "%2: T")
# a stream named so: `Go1[0]:sbf = 0` reads as `always o1[0]:sbf = 0`
add_repl_test(print_operator_letters-stream_name_after_G
	"Go1:sbf := out console. (Go1[0]:sbf) = 0" "%1: [(]Go1\\[0\\]:sbf[)] = 0")
# control: G2 reads as one name, as a number right behind G is not its operand
add_repl_test(print_operator_letters-G2_keeps_the_spelling "(G2) = 0" "%1: G2 = 0")
# a prefix word that a name completes: `always1 = 0` reads as `always 1 = 0`
add_repl_test(print_operator_letters-word_ends_inside_a_name
	"a l w a y s1 = 0" "%1: alway&s1 = 0[\r\n]")
add_repl_test(print_operator_letters-word_ends_inside_a_name_reads_back
	"a l w a y s1 = 0. solve (%1)" "s1 := ")
