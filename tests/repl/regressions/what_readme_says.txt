# Known faults: what README says and Tau does not do yet. Each question holds the
# right answer. When Tau gives it the case fails, and the word `open` goes out.

# A formula that reads t outside every temporal operator is too open and is refused.
# normalize adds an always to it. The same formulas with the operator written are asked
# where they belong.
normalize_refuses_an_open_time_join_beside_an_equation
	open
	right refused
	> normalize (fex t (o1[t] & t)) = 0 && o2[t] = 0

normalize_refuses_an_open_time_order_on_rationals
	open
	right refused
	> n o1[t]:qlt < {1/2}

normalize_refuses_an_open_time_excluded_middle
	open
	right refused
	> normalize o1[t]:bv[1] = 0 || o1[t]:bv[1] = 1

normalize_refuses_an_open_time_two_half_spaces
	open
	right refused
	> n o1[t]:hsb = {x[0] < 1.0000001}:hsb && o2[t]:hsb = {x[0] < 1.0000002}:hsb

normalize_refuses_an_open_time_half_space_below_a_number
	open
	right refused
	> normalize o1[t]:hsb = {x[0] < 1}:hsb

normalize_refuses_an_open_time_half_space_below_a_variable
	open
	right refused
	> normalize o1[t]:hsb = {x[0] < x[1]}:hsb

normalize_refuses_an_open_time_half_space_with_a_coefficient
	open
	right refused
	> normalize o1[t]:hsb = {2*x[0] < x[1] - 1}:hsb

normalize_refuses_an_open_time_half_space_with_a_variable_on_both_sides
	open
	right refused
	> normalize o1[t]:hsb = {x[0] + x[1] < x[1] + 3}:hsb

normalize_refuses_an_open_time_closed_half_space
	open
	right refused
	> normalize o1[t]:hsb = {1 <= x[0]}:hsb

normalize_refuses_an_open_time_closed_half_space_of_two_variables
	open
	right refused
	> normalize o1[t]:hsb = {x[1] <= x[0]}:hsb

normalize_refuses_an_open_time_closed_half_space_with_a_coefficient
	open
	right refused
	> normalize o1[t]:hsb = {-x[0]*2 <= x[1]}:hsb

normalize_refuses_an_open_time_half_space_below_a_third
	open
	right refused
	> normalize o1[t]:hsb = {x[0] < 1/3}:hsb

normalize_refuses_an_open_time_half_space_below_a_sum
	open
	right refused
	> normalize o1[t]:hsb = {x[0] < 0.1 + 0.2}:hsb

# The option gives its type to whatever the formula leaves untyped, a constant too.
solve_with_a_type_gives_it_to_a_constant
	open
	right text x :=
	> solve --bv[8] (x > {3})

solve_with_a_type_gives_it_to_a_sum
	open
	right text x :=
	> solve --bv[8] x + {1} = {3}
