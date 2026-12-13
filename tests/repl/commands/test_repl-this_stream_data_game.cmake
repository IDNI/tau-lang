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
