# With the direct route off a goal still asks ltlsynt for a controller.
# A wire meets the first goal. A latch initially at zero meets the second
# and gives each input back one step later.
set(_aiger_copy "G F (o1[t]:bv[1] = i1[t]:bv[1])")
set(_aiger_delay "G ([t > 0] -> o1[t]:bv[1] = i1[t-1]:bv[1]) && F (o1[t]:bv[1] = 0)")
