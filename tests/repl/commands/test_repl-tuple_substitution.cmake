cmake_minimum_required(VERSION 3.22.1 FATAL_ERROR)

# Substitution (s) and instantiation (i) of a tuple-typed variable. A tuple
# variable is flattened into its members (x.a, x.b) when it is read, so a
# pattern naming the tuple stands for its members, as in an equality: the
# substitution means the same as the one written member by member. Without
# that, the pattern "did not match anything" in an entry of the history and
# the entry was kept (x.a = 0, so the answer was x.a = 0 where the member
# form gives T), and a tuple-typed pattern in the command was refused
# ("tuple-typed term used outside an equality or quantifier context").

include(add_repl_test)

# the entry of the history, its tuple variable replaced by 0 or 1
add_repl_test(tuple_substitution-history_entry_by_zero
	"type K={a:sbf}. x:K=0. s %1 [x/0]"
	"%2: T[\r\n]"
	FAIL_REGEX "did not match|%3:|rror|[Aa]ssert")
add_repl_test(tuple_substitution-history_entry_by_one
	"type K={a:sbf}. x:K=0. s %1 [x/1]"
	"%2: F[\r\n]"
	FAIL_REGEX "did not match|%3:|rror|[Aa]ssert")
# members of two types: each takes 0 at its own type
add_repl_test(tuple_substitution-history_entry_two_types
	"type K = {a:sbf, b:bv[2]}. x:K = 0. s %1 [x/0]"
	"%2: T[\r\n]"
	FAIL_REGEX "did not match|%3:|rror|[Aa]ssert" REQUIRES bv)
# a nested tuple: every leaf member
add_repl_test(tuple_substitution-history_entry_nested
	"type I = {p:bv[1]}. type K = {a:I, b:tau}. x:K != 0. s %1 [x/1]"
	"%2: T[\r\n]"
	FAIL_REGEX "did not match|%3:|rror|[Aa]ssert" REQUIRES bv)
# a member that is itself a tuple
add_repl_test(tuple_substitution-history_entry_tuple_member
	"type I = {p:sbf}. type K = {a:I, b:sbf}. x:K = 0. s %1 [x.a/1]"
	"%2: (F|1 = 0 && x[.]b(:sbf)? = 0|x[.]b(:sbf)? = 0 && 1 = 0)[\r\n]"
	FAIL_REGEX "did not match|%3:|rror|[Aa]ssert")
# a variable of no type takes the members' names
add_repl_test(tuple_substitution-history_entry_by_a_variable
	"type K={a:sbf}. x:K=0. s %1 [x/y]"
	"%2: y[.]a(:sbf)? = 0[\r\n]"
	FAIL_REGEX "did not match|%3:|rror|[Aa]ssert")
add_repl_test(tuple_substitution-instantiate_history_entry
	"type K={a:sbf}. x:K=0. i %1 [x/0]"
	"%2: T[\r\n]"
	FAIL_REGEX "did not match|%3:|rror|[Aa]ssert")
# the same on two lines: the pattern has no type on its own line
add_multiline_repl_test(tuple_substitution-history_entry_on_a_later_line
	"%2: T[\r\n]"
	"type K={a:sbf}. x:K=0"
	"s \\0451 [x/0]"
	FAIL_REGEX "did not match|%3:|rror|[Aa]ssert")
add_multiline_repl_test(tuple_substitution-member_on_a_later_line
	"%2: F[\r\n]"
	"type K={a:sbf}. x:K=0"
	"s \\0451 [x.a/1]"
	FAIL_REGEX "did not match|%3:|rror|[Aa]ssert")
# a tuple-typed pattern in the command itself
add_repl_test(tuple_substitution-typed_pattern
	"type K={a:sbf}. s x:K=0 [x:K/0]"
	"%1: T[\r\n]"
	FAIL_REGEX "outside an equality|%2:|rror|[Aa]ssert")
add_repl_test(tuple_substitution-pattern_typed_in_the_input
	"type K={a:sbf}. s x:K=0 [x/1]"
	"%1: F[\r\n]"
	FAIL_REGEX "outside an equality|%2:|rror|[Aa]ssert")
add_repl_test(tuple_substitution-typed_pattern_by_a_tuple
	"type K={a:sbf}. s x:K=0 [x:K/y:K]"
	"%1: y[.]a(:sbf)? = 0[\r\n]"
	FAIL_REGEX "outside an equality|%2:|rror|[Aa]ssert")
# what the replacement cannot be: a term that is not 0, 1 or a variable,
# or a tuple of other members
add_repl_test(tuple_substitution-typed_pattern_by_a_term
	"type K={a:sbf}. s x:K=0 [x:K/z']"
	"a tuple is replaced member by member: replace it by 0, 1 or a variable of its type"
	FAIL_REGEX "%1:|[Aa]ssert")
add_repl_test(tuple_substitution-typed_pattern_by_another_tuple
	"type K={a:sbf}. type L={b:sbf}. s x:K=0 [x:K/y:L]"
	"a tuple is replaced by a tuple of other members"
	FAIL_REGEX "%1:|[Aa]ssert")
add_repl_test(tuple_substitution-history_entry_by_a_term
	"type K={a:sbf}. x:K=0. s %1 [x/z']"
	"a tuple is replaced member by member: replace it by 0, 1 or a variable of its type"
	FAIL_REGEX "%2:|[Aa]ssert")
add_multiline_repl_test(tuple_substitution-history_entry_by_a_term_on_a_later_line
	"a tuple is replaced member by member: replace it by 0, 1 or a variable of its type"
	"type K={a:sbf}. x:K=0"
	"s \\0451 [x/z']"
	FAIL_REGEX "%2:|[Aa]ssert")
# controls: the member form, and a pattern that names nothing of the input,
# which still only warns and keeps the entry
add_repl_test(tuple_substitution-member_form_control
	"a:sbf=0. s %1 [a/0]"
	"%2: T[\r\n]"
	FAIL_REGEX "did not match|%3:|rror|[Aa]ssert")
add_repl_test(tuple_substitution-unmatched_pattern_control
	"type K={a:sbf}. x:K=0. s %1 [w/1]"
	"did not match anything"
	FAIL_REGEX "%2: T|%2: F|rror|[Aa]ssert")
