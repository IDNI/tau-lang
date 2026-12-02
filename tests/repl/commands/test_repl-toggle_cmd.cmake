#
# toggle command
#

include(add_repl_test)

add_repl_test(toggle_cmd-status "toggle status"  "status: *false")
add_repl_test(toggle_cmd-color "toggle color" "color: *true")

# bv-widening defaults to off, so one toggle proves the command acted.
# bv-widening is on by default, so a toggle turns it off
add_repl_test(toggle_cmd-bvwidening "toggle bv-widening. get bv-widening"
	"bv-widening: *false")
