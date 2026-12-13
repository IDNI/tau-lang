#
# The this stream of a run whose strategy comes from the data game: the
# specification the strategy plays, which the game's provider keeps (the run
# has no spec partition). Every case needs ltlsynt on PATH.
#

include(add_repl_test)

# G F sends the run to the data game. this is the running specification, its
# eventuality (printed F) included, not T.
add_multiline_repl_test(this_stream_data_game-running_spec
	"o3\\[0\\] := always \\(F o1\\[t\\]:bv\\[1\\] = 1 && o3\\[t\\]:tau = this\\[t\\]:tau\\)\n.*o3\\[1\\] := always \\(F o1\\[t\\]:bv\\[1\\] = 1 && o3\\[t\\]:tau = this\\[t\\]:tau\\)\n"
	STDIN "run 2 steps G(F(o1[t]:bv[1] = 1)) && G(o3[t] = this[t]).\\nq\\nq\\n"
	FAIL_REGEX "o3\\[[01]\\] := T\n|${TAU_REPL_DEFAULT_FAIL_REGEX}|not executable|Assertion|Segmentation fault|terminate called"
	REQUIRES ltlsynt)

# With ltl-compositional the parts that share no output each play their own
# strategy, and the running specification is the conjunction of the parts'
# specifications.
add_multiline_repl_test(this_stream_data_game-compositional_parts
	"o3\\[0\\] := always \\([^\n]*F o1\\[t\\]:bv\\[1\\] = 1[^\n]*F o2\\[t\\]:bv\\[1\\] = 1[^\n]*\\)\n.*o3\\[1\\] := always \\([^\n]*F o1\\[t\\]:bv\\[1\\] = 1[^\n]*F o2\\[t\\]:bv\\[1\\] = 1[^\n]*\\)\n"
	STDIN "set ltl-compositional on\\nrun 2 steps G(F(o1[t]:bv[1] = 1)) && G(F(o2[t]:bv[1] = 1)) && G(o3[t] = this[t]).\\nq\\nq\\n"
	FAIL_REGEX "o3\\[[01]\\] := T\n|${TAU_REPL_DEFAULT_FAIL_REGEX}|not executable|Assertion|Segmentation fault|terminate called"
	REQUIRES ltlsynt)
