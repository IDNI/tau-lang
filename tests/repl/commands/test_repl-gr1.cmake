include(add_repl_test)
include(tau_repl_pack)
include(gr1_specs)

add_repl_test(gr1-route_option "set gr1-route native. get gr1-route" "native")
add_repl_test(gr1-implication_option "set gr1-implication strict. get gr1-implication" "strict")
add_repl_test(gr1-route_option_refuses_a_word "set gr1-route maybe" "gr1-route" NO_FAIL_REGEX)
