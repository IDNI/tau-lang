# run / stop commands
include(add_repl_test)

set(TF "${CMAKE_SOURCE_DIR}/tests/integration/test_files")
set(BOT "${TF}/tau-bottom-length_8.in")
set(TOP "${TF}/tau-top-length_8.in")
set(ALT "${TF}/tau-alternating_zeros_and_ones-length_10.in")
set(NAM "${TF}/tau-named-length_6.in")
set(A2J "${TF}/tau-named_a_to_j-length_10.in")
set(P2Y "${TF}/tau-named_p_to_y-length_10.in")
set(XYZWVU "${TF}/tau-named_xyzwvu-length_6.in")
set(ABA_XYZXY5 "${TF}/tau-aba-xyzxy-length_5.in")
set(ABA_WXVY4 "${TF}/tau-aba-wxvy-length_4.in")
set(ABA_WXVZYU6 "${TF}/tau-aba-wxvzyu-length_6.in")
set(ABA_XYZXYZXY8 "${TF}/tau-aba-xyzxyzxy-length_8.in")
set(ABA_XYZX4 "${TF}/tau-aba-xyzx-length_4.in")
set(ABA_WXY3 "${TF}/tau-aba-wxy-length_3.in")
set(ABA_XYZXW5 "${TF}/tau-aba-xyzxw-length_5.in")
set(ABA_XYZXYW6 "${TF}/tau-aba-xyzxyw-length_6.in")
set(ABA_XYZWXYZ7 "${TF}/tau-aba-xyzwxyz-length_7.in")
set(ABA_WXVZ4 "${TF}/tau-aba-wxvz-length_4.in")
set(ABA_XYZWX5 "${TF}/tau-aba-xyzwx-length_5.in")
set(SBFONES "${TF}/sbf-ones-length_10.in")
set(BVONES "${TF}/bv-ones-length_10.in")

# ── ADV-G: G(o=c) -- every output is c, regardless of adversarial input ───────
add_repl_test(run_cmd-ltl_correctness-adv_g_01_o_eq_0_bottom
	"i1:tau := in file(\\\"${BOT}\\\"). o1:tau := out console. run 8 steps G (o1[t] = 0)."
	"o1\\[0\\] := F.*o1\\[1\\] := F.*o1\\[2\\] := F.*o1\\[3\\] := F.*o1\\[4\\] := F.*o1\\[5\\] := F.*o1\\[6\\] := F.*o1\\[7\\] := F" REQUIRES hostfs)
add_repl_test(run_cmd-ltl_correctness-adv_g_02_o_eq_0_top
	"i1:tau := in file(\\\"${TOP}\\\"). o1:tau := out console. run 8 steps G (o1[t] = 0)."
	"o1\\[0\\] := F.*o1\\[1\\] := F.*o1\\[2\\] := F.*o1\\[3\\] := F.*o1\\[4\\] := F.*o1\\[5\\] := F.*o1\\[6\\] := F.*o1\\[7\\] := F" REQUIRES hostfs)
add_repl_test(run_cmd-ltl_correctness-adv_g_03_o_eq_0_alt
	"i1:tau := in file(\\\"${ALT}\\\"). o1:tau := out console. run 8 steps G (o1[t] = 0)."
	"o1\\[0\\] := F.*o1\\[1\\] := F.*o1\\[2\\] := F.*o1\\[3\\] := F.*o1\\[4\\] := F.*o1\\[5\\] := F.*o1\\[6\\] := F.*o1\\[7\\] := F" REQUIRES hostfs)
add_repl_test(run_cmd-ltl_correctness-adv_g_04_o_eq_1_bottom
	"i1:tau := in file(\\\"${BOT}\\\"). o1:tau := out console. run 8 steps G (o1[t] = 1)."
	"o1\\[0\\] := T.*o1\\[1\\] := T.*o1\\[2\\] := T.*o1\\[3\\] := T.*o1\\[4\\] := T.*o1\\[5\\] := T.*o1\\[6\\] := T.*o1\\[7\\] := T" REQUIRES hostfs)
add_repl_test(run_cmd-ltl_correctness-adv_g_05_o_eq_1_top
	"i1:tau := in file(\\\"${TOP}\\\"). o1:tau := out console. run 8 steps G (o1[t] = 1)."
	"o1\\[0\\] := T.*o1\\[1\\] := T.*o1\\[2\\] := T.*o1\\[3\\] := T.*o1\\[4\\] := T.*o1\\[5\\] := T.*o1\\[6\\] := T.*o1\\[7\\] := T" REQUIRES hostfs)
add_repl_test(run_cmd-ltl_correctness-adv_g_06_o_eq_1_alt
	"i1:tau := in file(\\\"${ALT}\\\"). o1:tau := out console. run 8 steps G (o1[t] = 1)."
	"o1\\[0\\] := T.*o1\\[1\\] := T.*o1\\[2\\] := T.*o1\\[3\\] := T.*o1\\[4\\] := T.*o1\\[5\\] := T.*o1\\[6\\] := T.*o1\\[7\\] := T" REQUIRES hostfs)

# ── ADV-MIR: G(o=i) -- output mirrors the input stream ────────────────────────
add_repl_test(run_cmd-ltl_correctness-adv_mir_01_bottom_all_f
	"i1:tau := in file(\\\"${BOT}\\\"). o1:tau := out console. run 6 steps G (o1[t]:tau = i1[t]:tau)."
	"o1\\[0\\] := F.*o1\\[1\\] := F.*o1\\[2\\] := F.*o1\\[3\\] := F.*o1\\[4\\] := F.*o1\\[5\\] := F" REQUIRES hostfs)
add_repl_test(run_cmd-ltl_correctness-adv_mir_02_top_all_t
	"i1:tau := in file(\\\"${TOP}\\\"). o1:tau := out console. run 6 steps G (o1[t]:tau = i1[t]:tau)."
	"o1\\[0\\] := T.*o1\\[1\\] := T.*o1\\[2\\] := T.*o1\\[3\\] := T.*o1\\[4\\] := T.*o1\\[5\\] := T" REQUIRES hostfs)
add_repl_test(run_cmd-ltl_correctness-adv_mir_03_alt_mirror
	"i1:tau := in file(\\\"${ALT}\\\"). o1:tau := out console. run 8 steps G (o1[t]:tau = i1[t]:tau)."
	"o1\\[0\\] := F.*o1\\[1\\] := T.*o1\\[2\\] := F.*o1\\[3\\] := T.*o1\\[4\\] := F.*o1\\[5\\] := T.*o1\\[6\\] := F.*o1\\[7\\] := T" REQUIRES hostfs)
add_repl_test(run_cmd-ltl_correctness-adv_mir_04_named_mirror
	"i1:tau := in file(\\\"${NAM}\\\"). o1:tau := out console. run 6 steps G (o1[t]:tau = i1[t]:tau)."
	"o1\\[0\\] := <:a> = 0.*o1\\[1\\] := <:a> = 0.*o1\\[2\\] := <:a> = 0.*o1\\[3\\] := <:a> = 0.*o1\\[4\\] := <:a> = 0.*o1\\[5\\] := <:a> = 0" REQUIRES hostfs)

# ── ADV-LB: G([t > 0] -> o=i[t-1]) -- step 0 is free, steps 1+ equal the prior input
add_repl_test(run_cmd-ltl_correctness-adv_lb_01_bottom
	"i1:tau := in file(\\\"${BOT}\\\"). o1:tau := out console. run 6 steps G ([t > 0] -> (o1[t]:tau = i1[t-1]:tau))."
	"o1\\[1\\] := F.*o1\\[2\\] := F.*o1\\[3\\] := F.*o1\\[4\\] := F.*o1\\[5\\] := F" REQUIRES hostfs)
add_repl_test(run_cmd-ltl_correctness-adv_lb_02_top
	"i1:tau := in file(\\\"${TOP}\\\"). o1:tau := out console. run 6 steps G ([t > 0] -> (o1[t]:tau = i1[t-1]:tau))."
	"o1\\[1\\] := T.*o1\\[2\\] := T.*o1\\[3\\] := T.*o1\\[4\\] := T.*o1\\[5\\] := T" REQUIRES hostfs)
add_repl_test(run_cmd-ltl_correctness-adv_lb_03_alt_shifted
	"i1:tau := in file(\\\"${ALT}\\\"). o1:tau := out console. run 7 steps G ([t > 0] -> (o1[t]:tau = i1[t-1]:tau))."
	"o1\\[1\\] := F.*o1\\[2\\] := T.*o1\\[3\\] := F.*o1\\[4\\] := T.*o1\\[5\\] := F.*o1\\[6\\] := T" REQUIRES hostfs)

# ── ADV-F: F(o=c) -- c eventually appears (check_F) ───────────────────────────
add_repl_test(run_cmd-ltl_correctness-adv_f_01_o_eq_0_bottom
	"i1:tau := in file(\\\"${BOT}\\\"). o1:tau := out console. run 4 steps F (o1[t] = 0)."
	"o1\\[[0-9]+\\] := F" REQUIRES ltlsynt hostfs)
add_repl_test(run_cmd-ltl_correctness-adv_f_02_o_eq_0_top
	"i1:tau := in file(\\\"${TOP}\\\"). o1:tau := out console. run 4 steps F (o1[t] = 0)."
	"o1\\[[0-9]+\\] := F" REQUIRES ltlsynt hostfs)
add_repl_test(run_cmd-ltl_correctness-adv_f_03_o_eq_1_alt
	"i1:tau := in file(\\\"${ALT}\\\"). o1:tau := out console. run 4 steps F (o1[t] = 1)."
	"o1\\[[0-9]+\\] := T" REQUIRES ltlsynt hostfs)

# ── ADV-GF: G(F(o=c)) -- c appears (liveness; check_GF checks every 2-window) ──
add_repl_test(run_cmd-ltl_correctness-adv_gf_01_o_eq_0_bottom
	"i1:tau := in file(\\\"${BOT}\\\"). o1:tau := out console. run 8 steps G (F (o1[t] = 0))."
	"o1\\[[0-9]+\\] := F" REQUIRES ltlsynt hostfs)
add_repl_test(run_cmd-ltl_correctness-adv_gf_02_o_eq_0_top
	"i1:tau := in file(\\\"${TOP}\\\"). o1:tau := out console. run 8 steps G (F (o1[t] = 0))."
	"o1\\[[0-9]+\\] := F" REQUIRES ltlsynt hostfs)
add_repl_test(run_cmd-ltl_correctness-adv_gf_03_o_eq_0_alt
	"i1:tau := in file(\\\"${ALT}\\\"). o1:tau := out console. run 8 steps G (F (o1[t] = 0))."
	"o1\\[[0-9]+\\] := F" REQUIRES ltlsynt hostfs)
add_repl_test(run_cmd-ltl_correctness-adv_gf_04_o_eq_1_bottom
	"i1:tau := in file(\\\"${BOT}\\\"). o1:tau := out console. run 8 steps G (F (o1[t] = 1))."
	"o1\\[[0-9]+\\] := T" REQUIRES ltlsynt hostfs)
add_repl_test(run_cmd-ltl_correctness-adv_gf_05_o_eq_1_named
	"i1:tau := in file(\\\"${NAM}\\\"). o1:tau := out console. run 6 steps G (F (o1[t] = 1))."
	"o1\\[[0-9]+\\] := T" REQUIRES ltlsynt hostfs)

# ── ADV-U: (o=1) U (o=0) -- right (F) eventually appears (check_U) ─────────────
add_repl_test(run_cmd-ltl_correctness-adv_u_01_bottom
	"i1:tau := in file(\\\"${BOT}\\\"). o1:tau := out console. run 6 steps (o1[t] = 1) until (o1[t] = 0)."
	"o1\\[[0-9]+\\] := F" REQUIRES ltlsynt hostfs)
add_repl_test(run_cmd-ltl_correctness-adv_u_02_top
	"i1:tau := in file(\\\"${TOP}\\\"). o1:tau := out console. run 6 steps (o1[t] = 1) until (o1[t] = 0)."
	"o1\\[[0-9]+\\] := F" REQUIRES ltlsynt hostfs)
add_repl_test(run_cmd-ltl_correctness-adv_u_03_alt
	"i1:tau := in file(\\\"${ALT}\\\"). o1:tau := out console. run 6 steps (o1[t] = 1) until (o1[t] = 0)."
	"o1\\[[0-9]+\\] := F" REQUIRES ltlsynt hostfs)

# ── ADV-W: weak until -- right value appears (check_W) ────────────────────────
add_repl_test(run_cmd-ltl_correctness-adv_w_01_o1_until_o0_bottom
	"i1:tau := in file(\\\"${BOT}\\\"). o1:tau := out console. run 6 steps (o1[t] = 1) weak_until (o1[t] = 0)."
	"o1\\[[0-9]+\\] := F" REQUIRES ltlsynt hostfs)
# a weak until need not release: F at every step is a run of it
add_repl_test(run_cmd-ltl_correctness-adv_w_02_o0_until_o1_alt
	"i1:tau := in file(\\\"${ALT}\\\"). o1:tau := out console. run 6 steps (o1[t] = 0) weak_until (o1[t] = 1)."
	"o1\\[5\\] := [TF]" REQUIRES ltlsynt hostfs)

# ── ADV-SBF / ADV-BV: no input; every output is non-empty ─────────────────────
add_repl_test(run_cmd-ltl_correctness-adv_sbf_01_g_x_and_y
	"o1:sbf := out console. run 6 steps G (o1[t]:sbf = {X & Y}:sbf)."
	"o1\\[[0-9]+\\] := X Y")
add_repl_test(run_cmd-ltl_correctness-adv_sbf_02_f_x_or_z
	"o1:sbf := out console. run 4 steps F (o1[t]:sbf = {X | Z}:sbf)."
	"o1\\[[0-9]+\\] := X " REQUIRES ltlsynt)
add_repl_test(run_cmd-ltl_correctness-adv_bv_01_g_b10110101
	"o1:bv[8] := out console. run 6 steps G (o1[t]:bv[8] = {#b10110101}:bv[8])."
	"o1\\[[0-9]+\\] := 181")
# GitHub #136: two equal bv outputs take the solver's pure-equality route;
# every step must print a value for both outputs.
add_repl_test(run_cmd-ltl_correctness-adv_bv_02_g_two_equal_outputs
	"o1:bv[2] := out console. o2:bv[2] := out console. run 3 steps G (o1[t]:bv[2] = o2[t]:bv[2])."
	"o1\\[0\\] := (0|1|2|3|\\{ 1 \\}).*o2\\[0\\] := (0|1|2|3|\\{ 1 \\}).*o1\\[1\\] := (0|1|2|3|\\{ 1 \\}).*o2\\[1\\] := (0|1|2|3|\\{ 1 \\}).*o1\\[2\\] := (0|1|2|3|\\{ 1 \\}).*o2\\[2\\] := (0|1|2|3|\\{ 1 \\})" REQUIRES bv)

# ── stop command ──────────────────────────────────────────────────────────────
add_repl_test(stop_cmd-no_run_in_progress "stop" "no run in progress")

# multi-io: two inputs, two outputs (test_integration-interpreter_ltl_multiio.cpp)
add_repl_test(run_cmd-multiio-t01_dual_mirror_8steps
	"i1:tau := in file(\\\"${A2J}\\\"). i2:tau := in file(\\\"${P2Y}\\\"). o1:tau := out console. o2:tau := out console. run 8 steps G (o1[t]:tau = i1[t]:tau && o2[t]:tau = i2[t]:tau)."
	"o1\\[0\\] := <:a> = 0[^0-9A-Za-z].*o2\\[0\\] := <:p> = 0[^0-9A-Za-z].*o1\\[1\\] := <:b> = 0[^0-9A-Za-z].*o2\\[1\\] := <:q> = 0[^0-9A-Za-z].*o1\\[2\\] := <:c> = 0[^0-9A-Za-z].*o2\\[2\\] := <:r> = 0[^0-9A-Za-z].*o1\\[3\\] := <:d> = 0[^0-9A-Za-z].*o2\\[3\\] := <:s> = 0[^0-9A-Za-z].*o1\\[4\\] := <:e> = 0[^0-9A-Za-z].*o2\\[4\\] := <:t> = 0[^0-9A-Za-z].*o1\\[5\\] := <:f> = 0[^0-9A-Za-z].*o2\\[5\\] := <:u> = 0[^0-9A-Za-z].*o1\\[6\\] := <:g> = 0[^0-9A-Za-z].*o2\\[6\\] := <:v> = 0[^0-9A-Za-z].*o1\\[7\\] := <:h> = 0[^0-9A-Za-z].*o2\\[7\\] := <:w> = 0[^0-9A-Za-z]" REQUIRES hostfs)
add_repl_test(run_cmd-multiio-t02_swapped_mirror_7steps
	"i1:tau := in file(\\\"${A2J}\\\"). i2:tau := in file(\\\"${P2Y}\\\"). o1:tau := out console. o2:tau := out console. run 7 steps G (o1[t]:tau = i2[t]:tau && o2[t]:tau = i1[t]:tau)."
	"o1\\[0\\] := <:p> = 0[^0-9A-Za-z].*o2\\[0\\] := <:a> = 0[^0-9A-Za-z].*o1\\[1\\] := <:q> = 0[^0-9A-Za-z].*o2\\[1\\] := <:b> = 0[^0-9A-Za-z].*o1\\[2\\] := <:r> = 0[^0-9A-Za-z].*o2\\[2\\] := <:c> = 0[^0-9A-Za-z].*o1\\[3\\] := <:s> = 0[^0-9A-Za-z].*o2\\[3\\] := <:d> = 0[^0-9A-Za-z].*o1\\[4\\] := <:t> = 0[^0-9A-Za-z].*o2\\[4\\] := <:e> = 0[^0-9A-Za-z].*o1\\[5\\] := <:u> = 0[^0-9A-Za-z].*o2\\[5\\] := <:f> = 0[^0-9A-Za-z].*o1\\[6\\] := <:v> = 0[^0-9A-Za-z].*o2\\[6\\] := <:g> = 0[^0-9A-Za-z]" REQUIRES hostfs)
add_repl_test(run_cmd-multiio-t03_mirror_and_const_false_6steps
	"i1:tau := in file(\\\"${A2J}\\\"). o1:tau := out console. o2:tau := out console. run 6 steps G (o1[t]:tau = i1[t]:tau && o2[t]:tau = 0)."
	"o1\\[0\\] := <:a> = 0[^0-9A-Za-z].*o2\\[0\\] := F[^0-9A-Za-z].*o1\\[1\\] := <:b> = 0[^0-9A-Za-z].*o2\\[1\\] := F[^0-9A-Za-z].*o1\\[2\\] := <:c> = 0[^0-9A-Za-z].*o2\\[2\\] := F[^0-9A-Za-z].*o1\\[3\\] := <:d> = 0[^0-9A-Za-z].*o2\\[3\\] := F[^0-9A-Za-z].*o1\\[4\\] := <:e> = 0[^0-9A-Za-z].*o2\\[4\\] := F[^0-9A-Za-z].*o1\\[5\\] := <:f> = 0[^0-9A-Za-z].*o2\\[5\\] := F[^0-9A-Za-z]" REQUIRES hostfs)
add_repl_test(run_cmd-multiio-t04_mirror_and_const_true_6steps
	"i1:tau := in file(\\\"${A2J}\\\"). o1:tau := out console. o2:tau := out console. run 6 steps G (o1[t]:tau = i1[t]:tau && o2[t]:tau = 1)."
	"o1\\[0\\] := <:a> = 0[^0-9A-Za-z].*o2\\[0\\] := T[^0-9A-Za-z].*o1\\[1\\] := <:b> = 0[^0-9A-Za-z].*o2\\[1\\] := T[^0-9A-Za-z].*o1\\[2\\] := <:c> = 0[^0-9A-Za-z].*o2\\[2\\] := T[^0-9A-Za-z].*o1\\[3\\] := <:d> = 0[^0-9A-Za-z].*o2\\[3\\] := T[^0-9A-Za-z].*o1\\[4\\] := <:e> = 0[^0-9A-Za-z].*o2\\[4\\] := T[^0-9A-Za-z].*o1\\[5\\] := <:f> = 0[^0-9A-Za-z].*o2\\[5\\] := T[^0-9A-Za-z]" REQUIRES hostfs)
add_repl_test(run_cmd-multiio-t05_two_mirrors_one_g_9steps
	"i1:tau := in file(\\\"${A2J}\\\"). i2:tau := in file(\\\"${P2Y}\\\"). o1:tau := out console. o2:tau := out console. run 9 steps G (o1[t]:tau = i1[t]:tau && o2[t]:tau = i2[t]:tau)."
	"o1\\[0\\] := <:a> = 0[^0-9A-Za-z].*o2\\[0\\] := <:p> = 0[^0-9A-Za-z].*o1\\[1\\] := <:b> = 0[^0-9A-Za-z].*o2\\[1\\] := <:q> = 0[^0-9A-Za-z].*o1\\[2\\] := <:c> = 0[^0-9A-Za-z].*o2\\[2\\] := <:r> = 0[^0-9A-Za-z].*o1\\[3\\] := <:d> = 0[^0-9A-Za-z].*o2\\[3\\] := <:s> = 0[^0-9A-Za-z].*o1\\[4\\] := <:e> = 0[^0-9A-Za-z].*o2\\[4\\] := <:t> = 0[^0-9A-Za-z].*o1\\[5\\] := <:f> = 0[^0-9A-Za-z].*o2\\[5\\] := <:u> = 0[^0-9A-Za-z].*o1\\[6\\] := <:g> = 0[^0-9A-Za-z].*o2\\[6\\] := <:v> = 0[^0-9A-Za-z].*o1\\[7\\] := <:h> = 0[^0-9A-Za-z].*o2\\[7\\] := <:w> = 0[^0-9A-Za-z].*o1\\[8\\] := <:i> = 0[^0-9A-Za-z].*o2\\[8\\] := <:x> = 0[^0-9A-Za-z]" REQUIRES hostfs)
add_repl_test(run_cmd-multiio-t06_both_const_false_7steps
	"o1:tau := out console. o2:tau := out console. run 7 steps G (o1[t]:tau = 0 && o2[t]:tau = 0)."
	"o1\\[0\\] := F[^0-9A-Za-z].*o2\\[0\\] := F[^0-9A-Za-z].*o1\\[1\\] := F[^0-9A-Za-z].*o2\\[1\\] := F[^0-9A-Za-z].*o1\\[2\\] := F[^0-9A-Za-z].*o2\\[2\\] := F[^0-9A-Za-z].*o1\\[3\\] := F[^0-9A-Za-z].*o2\\[3\\] := F[^0-9A-Za-z].*o1\\[4\\] := F[^0-9A-Za-z].*o2\\[4\\] := F[^0-9A-Za-z].*o1\\[5\\] := F[^0-9A-Za-z].*o2\\[5\\] := F[^0-9A-Za-z].*o1\\[6\\] := F[^0-9A-Za-z].*o2\\[6\\] := F[^0-9A-Za-z]")
add_repl_test(run_cmd-multiio-t07_both_const_true_6steps
	"o1:tau := out console. o2:tau := out console. run 6 steps G (o1[t]:tau = 1 && o2[t]:tau = 1)."
	"o1\\[0\\] := T[^0-9A-Za-z].*o2\\[0\\] := T[^0-9A-Za-z].*o1\\[1\\] := T[^0-9A-Za-z].*o2\\[1\\] := T[^0-9A-Za-z].*o1\\[2\\] := T[^0-9A-Za-z].*o2\\[2\\] := T[^0-9A-Za-z].*o1\\[3\\] := T[^0-9A-Za-z].*o2\\[3\\] := T[^0-9A-Za-z].*o1\\[4\\] := T[^0-9A-Za-z].*o2\\[4\\] := T[^0-9A-Za-z].*o1\\[5\\] := T[^0-9A-Za-z].*o2\\[5\\] := T[^0-9A-Za-z]")
add_repl_test(run_cmd-multiio-t08_o1_copies_i2_o2_const_false_8steps
	"i2:tau := in file(\\\"${P2Y}\\\"). o1:tau := out console. o2:tau := out console. run 8 steps G (o1[t]:tau = i2[t]:tau && o2[t]:tau = 0)."
	"o1\\[0\\] := <:p> = 0[^0-9A-Za-z].*o2\\[0\\] := F[^0-9A-Za-z].*o1\\[1\\] := <:q> = 0[^0-9A-Za-z].*o2\\[1\\] := F[^0-9A-Za-z].*o1\\[2\\] := <:r> = 0[^0-9A-Za-z].*o2\\[2\\] := F[^0-9A-Za-z].*o1\\[3\\] := <:s> = 0[^0-9A-Za-z].*o2\\[3\\] := F[^0-9A-Za-z].*o1\\[4\\] := <:t> = 0[^0-9A-Za-z].*o2\\[4\\] := F[^0-9A-Za-z].*o1\\[5\\] := <:u> = 0[^0-9A-Za-z].*o2\\[5\\] := F[^0-9A-Za-z].*o1\\[6\\] := <:v> = 0[^0-9A-Za-z].*o2\\[6\\] := F[^0-9A-Za-z].*o1\\[7\\] := <:w> = 0[^0-9A-Za-z].*o2\\[7\\] := F[^0-9A-Za-z]" REQUIRES hostfs)
add_repl_test(run_cmd-multiio-t09_swapped_mirrors_one_g_10steps
	"i1:tau := in file(\\\"${A2J}\\\"). i2:tau := in file(\\\"${P2Y}\\\"). o1:tau := out console. o2:tau := out console. run 10 steps G (o1[t]:tau = i2[t]:tau && o2[t]:tau = i1[t]:tau)."
	"o1\\[0\\] := <:p> = 0[^0-9A-Za-z].*o2\\[0\\] := <:a> = 0[^0-9A-Za-z].*o1\\[1\\] := <:q> = 0[^0-9A-Za-z].*o2\\[1\\] := <:b> = 0[^0-9A-Za-z].*o1\\[2\\] := <:r> = 0[^0-9A-Za-z].*o2\\[2\\] := <:c> = 0[^0-9A-Za-z].*o1\\[3\\] := <:s> = 0[^0-9A-Za-z].*o2\\[3\\] := <:d> = 0[^0-9A-Za-z].*o1\\[4\\] := <:t> = 0[^0-9A-Za-z].*o2\\[4\\] := <:e> = 0[^0-9A-Za-z].*o1\\[5\\] := <:u> = 0[^0-9A-Za-z].*o2\\[5\\] := <:f> = 0[^0-9A-Za-z].*o1\\[6\\] := <:v> = 0[^0-9A-Za-z].*o2\\[6\\] := <:g> = 0[^0-9A-Za-z].*o1\\[7\\] := <:w> = 0[^0-9A-Za-z].*o2\\[7\\] := <:h> = 0[^0-9A-Za-z].*o1\\[8\\] := <:x> = 0[^0-9A-Za-z].*o2\\[8\\] := <:i> = 0[^0-9A-Za-z].*o1\\[9\\] := <:y> = 0[^0-9A-Za-z].*o2\\[9\\] := <:j> = 0[^0-9A-Za-z]" REQUIRES hostfs)
add_repl_test(run_cmd-multiio-t10_mirror_and_const_true_one_g_8steps
	"i1:tau := in file(\\\"${A2J}\\\"). o1:tau := out console. o2:tau := out console. run 8 steps G (o1[t]:tau = i1[t]:tau && o2[t]:tau = 1)."
	"o1\\[0\\] := <:a> = 0[^0-9A-Za-z].*o2\\[0\\] := T[^0-9A-Za-z].*o1\\[1\\] := <:b> = 0[^0-9A-Za-z].*o2\\[1\\] := T[^0-9A-Za-z].*o1\\[2\\] := <:c> = 0[^0-9A-Za-z].*o2\\[2\\] := T[^0-9A-Za-z].*o1\\[3\\] := <:d> = 0[^0-9A-Za-z].*o2\\[3\\] := T[^0-9A-Za-z].*o1\\[4\\] := <:e> = 0[^0-9A-Za-z].*o2\\[4\\] := T[^0-9A-Za-z].*o1\\[5\\] := <:f> = 0[^0-9A-Za-z].*o2\\[5\\] := T[^0-9A-Za-z].*o1\\[6\\] := <:g> = 0[^0-9A-Za-z].*o2\\[6\\] := T[^0-9A-Za-z].*o1\\[7\\] := <:h> = 0[^0-9A-Za-z].*o2\\[7\\] := T[^0-9A-Za-z]" REQUIRES hostfs)
add_repl_test(run_cmd-multiio-t11_1step_delay_7steps
	"i1:tau := in file(\\\"${A2J}\\\"). o1:tau := out console. run 7 steps G ([t > 0] -> (o1[t]:tau = i1[t-1]:tau))."
	"o1\\[0\\] := F[^0-9A-Za-z].*o1\\[1\\] := <:a> = 0[^0-9A-Za-z].*o1\\[2\\] := <:b> = 0[^0-9A-Za-z].*o1\\[3\\] := <:c> = 0[^0-9A-Za-z].*o1\\[4\\] := <:d> = 0[^0-9A-Za-z].*o1\\[5\\] := <:e> = 0[^0-9A-Za-z].*o1\\[6\\] := <:f> = 0[^0-9A-Za-z]" REQUIRES hostfs)
add_repl_test(run_cmd-multiio-t12_2step_delay_8steps
	"i1:tau := in file(\\\"${A2J}\\\"). o1:tau := out console. run 8 steps G ([t > 1] -> (o1[t]:tau = i1[t-2]:tau))."
	"o1\\[0\\] := F[^0-9A-Za-z].*o1\\[1\\] := F[^0-9A-Za-z].*o1\\[2\\] := <:a> = 0[^0-9A-Za-z].*o1\\[3\\] := <:b> = 0[^0-9A-Za-z].*o1\\[4\\] := <:c> = 0[^0-9A-Za-z].*o1\\[5\\] := <:d> = 0[^0-9A-Za-z].*o1\\[6\\] := <:e> = 0[^0-9A-Za-z].*o1\\[7\\] := <:f> = 0[^0-9A-Za-z]" REQUIRES hostfs)
add_repl_test(run_cmd-multiio-t13_3step_delay_8steps
	"i1:tau := in file(\\\"${A2J}\\\"). o1:tau := out console. run 8 steps G ([t > 2] -> (o1[t]:tau = i1[t-3]:tau))."
	"o1\\[0\\] := F[^0-9A-Za-z].*o1\\[1\\] := F[^0-9A-Za-z].*o1\\[2\\] := F[^0-9A-Za-z].*o1\\[3\\] := <:a> = 0[^0-9A-Za-z].*o1\\[4\\] := <:b> = 0[^0-9A-Za-z].*o1\\[5\\] := <:c> = 0[^0-9A-Za-z].*o1\\[6\\] := <:d> = 0[^0-9A-Za-z].*o1\\[7\\] := <:e> = 0[^0-9A-Za-z]" REQUIRES hostfs)
add_repl_test(run_cmd-multiio-t14_crossed_1step_delay_7steps
	"i1:tau := in file(\\\"${A2J}\\\"). i2:tau := in file(\\\"${P2Y}\\\"). o1:tau := out console. o2:tau := out console. run 7 steps G ([t > 0] -> (o1[t]:tau = i2[t-1]:tau && o2[t]:tau = i1[t-1]:tau))."
	"o1\\[0\\] := F[^0-9A-Za-z].*o2\\[0\\] := F[^0-9A-Za-z].*o1\\[1\\] := <:p> = 0[^0-9A-Za-z].*o2\\[1\\] := <:a> = 0[^0-9A-Za-z].*o1\\[2\\] := <:q> = 0[^0-9A-Za-z].*o2\\[2\\] := <:b> = 0[^0-9A-Za-z].*o1\\[3\\] := <:r> = 0[^0-9A-Za-z].*o2\\[3\\] := <:c> = 0[^0-9A-Za-z].*o1\\[4\\] := <:s> = 0[^0-9A-Za-z].*o2\\[4\\] := <:d> = 0[^0-9A-Za-z].*o1\\[5\\] := <:t> = 0[^0-9A-Za-z].*o2\\[5\\] := <:e> = 0[^0-9A-Za-z].*o1\\[6\\] := <:u> = 0[^0-9A-Za-z].*o2\\[6\\] := <:f> = 0[^0-9A-Za-z]" REQUIRES hostfs)
# A stream first read after step 0 begins with the row of that step, not with
# its first row: under [t > 1] the read i1[t-1] begins at step 1, with b.
add_repl_test(run_cmd-multiio-t15_mixed_delays_8steps
	"i1:tau := in file(\\\"${A2J}\\\"). i2:tau := in file(\\\"${P2Y}\\\"). o1:tau := out console. o2:tau := out console. run 8 steps G ([t > 1] -> (o1[t]:tau = i1[t-1]:tau && o2[t]:tau = i2[t-2]:tau))."
	"o1\\[0\\] := F[^0-9A-Za-z].*o2\\[0\\] := F[^0-9A-Za-z].*o1\\[1\\] := F[^0-9A-Za-z].*o2\\[1\\] := F[^0-9A-Za-z].*o1\\[2\\] := <:b> = 0[^0-9A-Za-z].*o2\\[2\\] := <:p> = 0[^0-9A-Za-z].*o1\\[3\\] := <:c> = 0[^0-9A-Za-z].*o2\\[3\\] := <:q> = 0[^0-9A-Za-z].*o1\\[4\\] := <:d> = 0[^0-9A-Za-z].*o2\\[4\\] := <:r> = 0[^0-9A-Za-z].*o1\\[5\\] := <:e> = 0[^0-9A-Za-z].*o2\\[5\\] := <:s> = 0[^0-9A-Za-z].*o1\\[6\\] := <:f> = 0[^0-9A-Za-z].*o2\\[6\\] := <:t> = 0[^0-9A-Za-z].*o1\\[7\\] := <:g> = 0[^0-9A-Za-z].*o2\\[7\\] := <:u> = 0[^0-9A-Za-z]" REQUIRES hostfs)
add_repl_test(run_cmd-multiio-t16_reversed_mixed_delays_7steps
	"i1:tau := in file(\\\"${A2J}\\\"). i2:tau := in file(\\\"${P2Y}\\\"). o1:tau := out console. o2:tau := out console. run 7 steps G ([t > 1] -> (o1[t]:tau = i1[t-2]:tau && o2[t]:tau = i2[t-1]:tau))."
	"o1\\[0\\] := F[^0-9A-Za-z].*o2\\[0\\] := F[^0-9A-Za-z].*o1\\[1\\] := F[^0-9A-Za-z].*o2\\[1\\] := F[^0-9A-Za-z].*o1\\[2\\] := <:a> = 0[^0-9A-Za-z].*o2\\[2\\] := <:q> = 0[^0-9A-Za-z].*o1\\[3\\] := <:b> = 0[^0-9A-Za-z].*o2\\[3\\] := <:r> = 0[^0-9A-Za-z].*o1\\[4\\] := <:c> = 0[^0-9A-Za-z].*o2\\[4\\] := <:s> = 0[^0-9A-Za-z].*o1\\[5\\] := <:d> = 0[^0-9A-Za-z].*o2\\[5\\] := <:t> = 0[^0-9A-Za-z].*o1\\[6\\] := <:e> = 0[^0-9A-Za-z].*o2\\[6\\] := <:u> = 0[^0-9A-Za-z]" REQUIRES hostfs)
add_repl_test(run_cmd-multiio-t17_3step_delay_6steps
	"i1:tau := in file(\\\"${A2J}\\\"). o1:tau := out console. run 6 steps G ([t > 2] -> (o1[t]:tau = i1[t-3]:tau))."
	"o1\\[0\\] := F[^0-9A-Za-z].*o1\\[1\\] := F[^0-9A-Za-z].*o1\\[2\\] := F[^0-9A-Za-z].*o1\\[3\\] := <:a> = 0[^0-9A-Za-z].*o1\\[4\\] := <:b> = 0[^0-9A-Za-z].*o1\\[5\\] := <:c> = 0[^0-9A-Za-z]" REQUIRES hostfs)
add_repl_test(run_cmd-multiio-t18_crossed_2step_delay_8steps
	"i1:tau := in file(\\\"${A2J}\\\"). i2:tau := in file(\\\"${P2Y}\\\"). o1:tau := out console. o2:tau := out console. run 8 steps G ([t > 1] -> (o1[t]:tau = i2[t-2]:tau && o2[t]:tau = i1[t-2]:tau))."
	"o1\\[0\\] := F[^0-9A-Za-z].*o2\\[0\\] := F[^0-9A-Za-z].*o1\\[1\\] := F[^0-9A-Za-z].*o2\\[1\\] := F[^0-9A-Za-z].*o1\\[2\\] := <:p> = 0[^0-9A-Za-z].*o2\\[2\\] := <:a> = 0[^0-9A-Za-z].*o1\\[3\\] := <:q> = 0[^0-9A-Za-z].*o2\\[3\\] := <:b> = 0[^0-9A-Za-z].*o1\\[4\\] := <:r> = 0[^0-9A-Za-z].*o2\\[4\\] := <:c> = 0[^0-9A-Za-z].*o1\\[5\\] := <:s> = 0[^0-9A-Za-z].*o2\\[5\\] := <:d> = 0[^0-9A-Za-z].*o1\\[6\\] := <:t> = 0[^0-9A-Za-z].*o2\\[6\\] := <:e> = 0[^0-9A-Za-z].*o1\\[7\\] := <:u> = 0[^0-9A-Za-z].*o2\\[7\\] := <:f> = 0[^0-9A-Za-z]" REQUIRES hostfs)
add_repl_test(run_cmd-multiio-t19_1step_delay_xyzwvu_6steps
	"i1:tau := in file(\\\"${XYZWVU}\\\"). o1:tau := out console. run 6 steps G ([t > 0] -> (o1[t]:tau = i1[t-1]:tau))."
	"o1\\[0\\] := F[^0-9A-Za-z].*o1\\[1\\] := <:x> = 0[^0-9A-Za-z].*o1\\[2\\] := <:y> = 0[^0-9A-Za-z].*o1\\[3\\] := <:z> = 0[^0-9A-Za-z].*o1\\[4\\] := <:w> = 0[^0-9A-Za-z].*o1\\[5\\] := <:v> = 0[^0-9A-Za-z]" REQUIRES hostfs)
add_repl_test(run_cmd-multiio-t20_cross_variable_3step_delay_8steps
	"i2:tau := in file(\\\"${P2Y}\\\"). o1:tau := out console. run 8 steps G ([t > 2] -> (o1[t]:tau = i2[t-3]:tau))."
	"o1\\[0\\] := F[^0-9A-Za-z].*o1\\[1\\] := F[^0-9A-Za-z].*o1\\[2\\] := F[^0-9A-Za-z].*o1\\[3\\] := <:p> = 0[^0-9A-Za-z].*o1\\[4\\] := <:q> = 0[^0-9A-Za-z].*o1\\[5\\] := <:r> = 0[^0-9A-Za-z].*o1\\[6\\] := <:s> = 0[^0-9A-Za-z].*o1\\[7\\] := <:t> = 0[^0-9A-Za-z]" REQUIRES hostfs)
add_repl_test(run_cmd-multiio-t21_delay_plus_const_false_7steps
	"i1:tau := in file(\\\"${A2J}\\\"). o1:tau := out console. o2:tau := out console. run 7 steps G ([t > 0] -> (o1[t]:tau = i1[t-1]:tau && o2[t]:tau = 0))."
	"o1\\[0\\] := F[^0-9A-Za-z].*o2\\[0\\] := F[^0-9A-Za-z].*o1\\[1\\] := <:a> = 0[^0-9A-Za-z].*o2\\[1\\] := F[^0-9A-Za-z].*o1\\[2\\] := <:b> = 0[^0-9A-Za-z].*o2\\[2\\] := F[^0-9A-Za-z].*o1\\[3\\] := <:c> = 0[^0-9A-Za-z].*o2\\[3\\] := F[^0-9A-Za-z].*o1\\[4\\] := <:d> = 0[^0-9A-Za-z].*o2\\[4\\] := F[^0-9A-Za-z].*o1\\[5\\] := <:e> = 0[^0-9A-Za-z].*o2\\[5\\] := F[^0-9A-Za-z].*o1\\[6\\] := <:f> = 0[^0-9A-Za-z].*o2\\[6\\] := F[^0-9A-Za-z]" REQUIRES hostfs)
add_repl_test(run_cmd-multiio-t22_delay_plus_const_true_7steps
	"i1:tau := in file(\\\"${A2J}\\\"). o1:tau := out console. o2:tau := out console. run 7 steps G ([t > 0] -> (o1[t]:tau = i1[t-1]:tau && o2[t]:tau = 1))."
	"o1\\[0\\] := F[^0-9A-Za-z].*o2\\[0\\] := F[^0-9A-Za-z].*o1\\[1\\] := <:a> = 0[^0-9A-Za-z].*o2\\[1\\] := T[^0-9A-Za-z].*o1\\[2\\] := <:b> = 0[^0-9A-Za-z].*o2\\[2\\] := T[^0-9A-Za-z].*o1\\[3\\] := <:c> = 0[^0-9A-Za-z].*o2\\[3\\] := T[^0-9A-Za-z].*o1\\[4\\] := <:d> = 0[^0-9A-Za-z].*o2\\[4\\] := T[^0-9A-Za-z].*o1\\[5\\] := <:e> = 0[^0-9A-Za-z].*o2\\[5\\] := T[^0-9A-Za-z].*o1\\[6\\] := <:f> = 0[^0-9A-Za-z].*o2\\[6\\] := T[^0-9A-Za-z]" REQUIRES hostfs)
add_repl_test(run_cmd-multiio-t23_current_plus_2step_delay_8steps
	"i1:tau := in file(\\\"${A2J}\\\"). i2:tau := in file(\\\"${P2Y}\\\"). o1:tau := out console. o2:tau := out console. run 8 steps G ([t > 1] -> (o1[t]:tau = i1[t]:tau && o2[t]:tau = i2[t-2]:tau))."
	"o1\\[0\\] := F[^0-9A-Za-z].*o2\\[0\\] := F[^0-9A-Za-z].*o1\\[1\\] := F[^0-9A-Za-z].*o2\\[1\\] := F[^0-9A-Za-z].*o1\\[2\\] := <:c> = 0[^0-9A-Za-z].*o2\\[2\\] := <:p> = 0[^0-9A-Za-z].*o1\\[3\\] := <:d> = 0[^0-9A-Za-z].*o2\\[3\\] := <:q> = 0[^0-9A-Za-z].*o1\\[4\\] := <:e> = 0[^0-9A-Za-z].*o2\\[4\\] := <:r> = 0[^0-9A-Za-z].*o1\\[5\\] := <:f> = 0[^0-9A-Za-z].*o2\\[5\\] := <:s> = 0[^0-9A-Za-z].*o1\\[6\\] := <:g> = 0[^0-9A-Za-z].*o2\\[6\\] := <:t> = 0[^0-9A-Za-z].*o1\\[7\\] := <:h> = 0[^0-9A-Za-z].*o2\\[7\\] := <:u> = 0[^0-9A-Za-z]" REQUIRES hostfs)
add_repl_test(run_cmd-multiio-t24_both_constant_false_true_10steps
	"o1:tau := out console. o2:tau := out console. run 10 steps G (o1[t]:tau = 0 && o2[t]:tau = 1)."
	"o1\\[0\\] := F[^0-9A-Za-z].*o2\\[0\\] := T[^0-9A-Za-z].*o1\\[1\\] := F[^0-9A-Za-z].*o2\\[1\\] := T[^0-9A-Za-z].*o1\\[2\\] := F[^0-9A-Za-z].*o2\\[2\\] := T[^0-9A-Za-z].*o1\\[3\\] := F[^0-9A-Za-z].*o2\\[3\\] := T[^0-9A-Za-z].*o1\\[4\\] := F[^0-9A-Za-z].*o2\\[4\\] := T[^0-9A-Za-z].*o1\\[5\\] := F[^0-9A-Za-z].*o2\\[5\\] := T[^0-9A-Za-z].*o1\\[6\\] := F[^0-9A-Za-z].*o2\\[6\\] := T[^0-9A-Za-z].*o1\\[7\\] := F[^0-9A-Za-z].*o2\\[7\\] := T[^0-9A-Za-z].*o1\\[8\\] := F[^0-9A-Za-z].*o2\\[8\\] := T[^0-9A-Za-z].*o1\\[9\\] := F[^0-9A-Za-z].*o2\\[9\\] := T[^0-9A-Za-z]")
add_repl_test(run_cmd-multiio-t25_current_and_1step_delayed_same_input_8steps
	"i1:tau := in file(\\\"${A2J}\\\"). o1:tau := out console. o2:tau := out console. run 8 steps G ([t > 0] -> (o1[t]:tau = i1[t]:tau && o2[t]:tau = i1[t-1]:tau))."
	"o1\\[0\\] := F[^0-9A-Za-z].*o2\\[0\\] := F[^0-9A-Za-z].*o1\\[1\\] := <:b> = 0[^0-9A-Za-z].*o2\\[1\\] := <:a> = 0[^0-9A-Za-z].*o1\\[2\\] := <:c> = 0[^0-9A-Za-z].*o2\\[2\\] := <:b> = 0[^0-9A-Za-z].*o1\\[3\\] := <:d> = 0[^0-9A-Za-z].*o2\\[3\\] := <:c> = 0[^0-9A-Za-z].*o1\\[4\\] := <:e> = 0[^0-9A-Za-z].*o2\\[4\\] := <:d> = 0[^0-9A-Za-z].*o1\\[5\\] := <:f> = 0[^0-9A-Za-z].*o2\\[5\\] := <:e> = 0[^0-9A-Za-z].*o1\\[6\\] := <:g> = 0[^0-9A-Za-z].*o2\\[6\\] := <:f> = 0[^0-9A-Za-z].*o1\\[7\\] := <:h> = 0[^0-9A-Za-z].*o2\\[7\\] := <:g> = 0[^0-9A-Za-z]" REQUIRES hostfs)
add_repl_test(run_cmd-multiio-t26_2step_delay_plus_const_true_8steps
	"i1:tau := in file(\\\"${A2J}\\\"). o1:tau := out console. o2:tau := out console. run 8 steps G ([t > 1] -> (o1[t]:tau = i1[t-2]:tau && o2[t]:tau = 1))."
	"o1\\[0\\] := F[^0-9A-Za-z].*o2\\[0\\] := F[^0-9A-Za-z].*o1\\[1\\] := F[^0-9A-Za-z].*o2\\[1\\] := F[^0-9A-Za-z].*o1\\[2\\] := <:a> = 0[^0-9A-Za-z].*o2\\[2\\] := T[^0-9A-Za-z].*o1\\[3\\] := <:b> = 0[^0-9A-Za-z].*o2\\[3\\] := T[^0-9A-Za-z].*o1\\[4\\] := <:c> = 0[^0-9A-Za-z].*o2\\[4\\] := T[^0-9A-Za-z].*o1\\[5\\] := <:d> = 0[^0-9A-Za-z].*o2\\[5\\] := T[^0-9A-Za-z].*o1\\[6\\] := <:e> = 0[^0-9A-Za-z].*o2\\[6\\] := T[^0-9A-Za-z].*o1\\[7\\] := <:f> = 0[^0-9A-Za-z].*o2\\[7\\] := T[^0-9A-Za-z]" REQUIRES hostfs)
add_repl_test(run_cmd-multiio-t27_cross_delayed_plus_current_7steps
	"i1:tau := in file(\\\"${A2J}\\\"). i2:tau := in file(\\\"${P2Y}\\\"). o1:tau := out console. o2:tau := out console. run 7 steps G ([t > 0] -> (o1[t]:tau = i2[t-1]:tau && o2[t]:tau = i1[t]:tau))."
	"o1\\[0\\] := F[^0-9A-Za-z].*o2\\[0\\] := F[^0-9A-Za-z].*o1\\[1\\] := <:p> = 0[^0-9A-Za-z].*o2\\[1\\] := <:b> = 0[^0-9A-Za-z].*o1\\[2\\] := <:q> = 0[^0-9A-Za-z].*o2\\[2\\] := <:c> = 0[^0-9A-Za-z].*o1\\[3\\] := <:r> = 0[^0-9A-Za-z].*o2\\[3\\] := <:d> = 0[^0-9A-Za-z].*o1\\[4\\] := <:s> = 0[^0-9A-Za-z].*o2\\[4\\] := <:e> = 0[^0-9A-Za-z].*o1\\[5\\] := <:t> = 0[^0-9A-Za-z].*o2\\[5\\] := <:f> = 0[^0-9A-Za-z].*o1\\[6\\] := <:u> = 0[^0-9A-Za-z].*o2\\[6\\] := <:g> = 0[^0-9A-Za-z]" REQUIRES hostfs)
add_repl_test(run_cmd-multiio-t28_3step_delay_plus_current_9steps
	"i1:tau := in file(\\\"${A2J}\\\"). i2:tau := in file(\\\"${P2Y}\\\"). o1:tau := out console. o2:tau := out console. run 9 steps G ([t > 2] -> (o1[t]:tau = i1[t-3]:tau && o2[t]:tau = i2[t]:tau))."
	"o1\\[0\\] := F[^0-9A-Za-z].*o2\\[0\\] := F[^0-9A-Za-z].*o1\\[1\\] := F[^0-9A-Za-z].*o2\\[1\\] := F[^0-9A-Za-z].*o1\\[2\\] := F[^0-9A-Za-z].*o2\\[2\\] := F[^0-9A-Za-z].*o1\\[3\\] := <:a> = 0[^0-9A-Za-z].*o2\\[3\\] := <:s> = 0[^0-9A-Za-z].*o1\\[4\\] := <:b> = 0[^0-9A-Za-z].*o2\\[4\\] := <:t> = 0[^0-9A-Za-z].*o1\\[5\\] := <:c> = 0[^0-9A-Za-z].*o2\\[5\\] := <:u> = 0[^0-9A-Za-z].*o1\\[6\\] := <:d> = 0[^0-9A-Za-z].*o2\\[6\\] := <:v> = 0[^0-9A-Za-z].*o1\\[7\\] := <:e> = 0[^0-9A-Za-z].*o2\\[7\\] := <:w> = 0[^0-9A-Za-z].*o1\\[8\\] := <:f> = 0[^0-9A-Za-z].*o2\\[8\\] := <:x> = 0[^0-9A-Za-z]" REQUIRES hostfs)
add_repl_test(run_cmd-multiio-t29_both_delayed_9steps
	"i1:tau := in file(\\\"${A2J}\\\"). i2:tau := in file(\\\"${P2Y}\\\"). o1:tau := out console. o2:tau := out console. run 9 steps G ([t > 1] -> (o1[t]:tau = i1[t-1]:tau && o2[t]:tau = i2[t-2]:tau))."
	"o1\\[0\\] := F[^0-9A-Za-z].*o2\\[0\\] := F[^0-9A-Za-z].*o1\\[1\\] := F[^0-9A-Za-z].*o2\\[1\\] := F[^0-9A-Za-z].*o1\\[2\\] := <:b> = 0[^0-9A-Za-z].*o2\\[2\\] := <:p> = 0[^0-9A-Za-z].*o1\\[3\\] := <:c> = 0[^0-9A-Za-z].*o2\\[3\\] := <:q> = 0[^0-9A-Za-z].*o1\\[4\\] := <:d> = 0[^0-9A-Za-z].*o2\\[4\\] := <:r> = 0[^0-9A-Za-z].*o1\\[5\\] := <:e> = 0[^0-9A-Za-z].*o2\\[5\\] := <:s> = 0[^0-9A-Za-z].*o1\\[6\\] := <:f> = 0[^0-9A-Za-z].*o2\\[6\\] := <:t> = 0[^0-9A-Za-z].*o1\\[7\\] := <:g> = 0[^0-9A-Za-z].*o2\\[7\\] := <:u> = 0[^0-9A-Za-z].*o1\\[8\\] := <:h> = 0[^0-9A-Za-z].*o2\\[8\\] := <:v> = 0[^0-9A-Za-z]" REQUIRES hostfs)
add_repl_test(run_cmd-multiio-t30_cross_2step_delay_plus_const_false_8steps
	"i2:tau := in file(\\\"${P2Y}\\\"). o1:tau := out console. o2:tau := out console. run 8 steps G ([t > 1] -> (o1[t]:tau = i2[t-2]:tau && o2[t]:tau = 0))."
	"o1\\[0\\] := F[^0-9A-Za-z].*o2\\[0\\] := F[^0-9A-Za-z].*o1\\[1\\] := F[^0-9A-Za-z].*o2\\[1\\] := F[^0-9A-Za-z].*o1\\[2\\] := <:p> = 0[^0-9A-Za-z].*o2\\[2\\] := F[^0-9A-Za-z].*o1\\[3\\] := <:q> = 0[^0-9A-Za-z].*o2\\[3\\] := F[^0-9A-Za-z].*o1\\[4\\] := <:r> = 0[^0-9A-Za-z].*o2\\[4\\] := F[^0-9A-Za-z].*o1\\[5\\] := <:s> = 0[^0-9A-Za-z].*o2\\[5\\] := F[^0-9A-Za-z].*o1\\[6\\] := <:t> = 0[^0-9A-Za-z].*o2\\[6\\] := F[^0-9A-Za-z].*o1\\[7\\] := <:u> = 0[^0-9A-Za-z].*o2\\[7\\] := F[^0-9A-Za-z]" REQUIRES hostfs)
# A fixed step the run reaches after its warm-up reads a played input whose
# value names a constant (<:b> = 0): the step equates o1[2] with that value.
# The [t > k-1] guards of t11-t30 give such instances (o1[2] = i1[1] at
# lookback 1), which then had no solution at step 2k.
add_repl_test(run_cmd-multiio-fixed_step_reads_played_named_input
	"i1:tau := in file(\\\"${A2J}\\\"). o1:tau := out console. o2:tau := out console. run 4 steps (always o1[2]:tau = i1[1]:tau) && (always o2[t]:tau = i1[t]:tau)."
	"o1\\[2\\] := <:b> = 0[^0-9A-Za-z].*o2\\[2\\] := <:c> = 0[^0-9A-Za-z].*o2\\[3\\] := <:d> = 0[^0-9A-Za-z]" REQUIRES hostfs)

# ── ltl_aba_execution (tests/integration/test_integration-ltl_aba_execution.cpp)

# ── Group 1: G constant outputs (tau) ──────────────────────────────────────
add_repl_test(run_cmd-ltl_aba_execution-g1_01_g_o_eq0_4steps
	"o1:tau := out console. run 4 steps G(o1[t]:tau = 0)."
	"o1\\[0\\] := F[^0-9A-Za-z].*o1\\[1\\] := F[^0-9A-Za-z].*o1\\[2\\] := F[^0-9A-Za-z].*o1\\[3\\] := F[^0-9A-Za-z]")
add_repl_test(run_cmd-ltl_aba_execution-g1_02_g_o_eq1_4steps
	"o1:tau := out console. run 4 steps G(o1[t]:tau = 1)."
	"o1\\[0\\] := T[^0-9A-Za-z].*o1\\[1\\] := T[^0-9A-Za-z].*o1\\[2\\] := T[^0-9A-Za-z].*o1\\[3\\] := T[^0-9A-Za-z]")
add_repl_test(run_cmd-ltl_aba_execution-g1_03_g_o_eq0_6steps
	"o1:tau := out console. run 6 steps G(o1[t]:tau = 0)."
	"o1\\[0\\] := F[^0-9A-Za-z].*o1\\[1\\] := F[^0-9A-Za-z].*o1\\[2\\] := F[^0-9A-Za-z].*o1\\[3\\] := F[^0-9A-Za-z].*o1\\[4\\] := F[^0-9A-Za-z].*o1\\[5\\] := F[^0-9A-Za-z]")
add_repl_test(run_cmd-ltl_aba_execution-g1_04_g_o_eq1_8steps
	"o1:tau := out console. run 8 steps G(o1[t]:tau = 1)."
	"o1\\[0\\] := T[^0-9A-Za-z].*o1\\[1\\] := T[^0-9A-Za-z].*o1\\[2\\] := T[^0-9A-Za-z].*o1\\[3\\] := T[^0-9A-Za-z].*o1\\[4\\] := T[^0-9A-Za-z].*o1\\[5\\] := T[^0-9A-Za-z].*o1\\[6\\] := T[^0-9A-Za-z].*o1\\[7\\] := T[^0-9A-Za-z]")
add_repl_test(run_cmd-ltl_aba_execution-g1_05_two_outputs_5steps
	"o1:tau := out console. o2:tau := out console. run 5 steps G(o1[t]:tau = 0 && o2[t]:tau = 1)."
	"o1\\[0\\] := F[^0-9A-Za-z].*o2\\[0\\] := T[^0-9A-Za-z].*o1\\[1\\] := F[^0-9A-Za-z].*o2\\[1\\] := T[^0-9A-Za-z].*o1\\[2\\] := F[^0-9A-Za-z].*o2\\[2\\] := T[^0-9A-Za-z].*o1\\[3\\] := F[^0-9A-Za-z].*o2\\[3\\] := T[^0-9A-Za-z].*o1\\[4\\] := F[^0-9A-Za-z].*o2\\[4\\] := T[^0-9A-Za-z]")

# ── Group 2: G input mirroring (tau) ───────────────────────────────────────
add_repl_test(run_cmd-ltl_aba_execution-g2_01_mirror_3vals
	"i1:tau := in file(\\\"${XYZWVU}\\\"). o1:tau := out console. run 3 steps G(o1[t]:tau = i1[t]:tau)."
	"o1\\[0\\] := <:x> = 0[^0-9A-Za-z].*o1\\[1\\] := <:y> = 0[^0-9A-Za-z].*o1\\[2\\] := <:z> = 0[^0-9A-Za-z]" REQUIRES hostfs)
add_repl_test(run_cmd-ltl_aba_execution-g2_02_mirror_compound_4vals
	"i1:tau := in file(\\\"${ABA_WXVY4}\\\"). o1:tau := out console. run 4 steps G(o1[t]:tau = i1[t]:tau)."
	"o1\\[0\\] := <:w> = 0[^0-9A-Za-z].*o1\\[1\\] := <:x> = 0[^0-9A-Za-z].*o1\\[2\\] := <:v> = 0[^0-9A-Za-z].*o1\\[3\\] := <:y> = 0[^0-9A-Za-z]" REQUIRES hostfs)
add_repl_test(run_cmd-ltl_aba_execution-g2_03_mirror_5vals_mixed
	"i1:tau := in file(\\\"${ABA_XYZXY5}\\\"). o1:tau := out console. run 5 steps G(o1[t]:tau = i1[t]:tau)."
	"o1\\[0\\] := <:x> = 0[^0-9A-Za-z].*o1\\[1\\] := <:y> = 0[^0-9A-Za-z].*o1\\[2\\] := <:z> = 0[^0-9A-Za-z].*o1\\[3\\] := <:x> = 0[^0-9A-Za-z].*o1\\[4\\] := <:y> = 0[^0-9A-Za-z]" REQUIRES hostfs)
add_repl_test(run_cmd-ltl_aba_execution-g2_04_mirror_6vals_repeating
	"i1:tau := in file(\\\"${ABA_WXVZYU6}\\\"). o1:tau := out console. run 6 steps G(o1[t]:tau = i1[t]:tau)."
	"o1\\[0\\] := <:w> = 0[^0-9A-Za-z].*o1\\[1\\] := <:x> = 0[^0-9A-Za-z].*o1\\[2\\] := <:v> = 0[^0-9A-Za-z].*o1\\[3\\] := <:z> = 0[^0-9A-Za-z].*o1\\[4\\] := <:y> = 0[^0-9A-Za-z].*o1\\[5\\] := <:u> = 0[^0-9A-Za-z]" REQUIRES hostfs)
add_repl_test(run_cmd-ltl_aba_execution-g2_05_mirror_8vals
	"i1:tau := in file(\\\"${ABA_XYZXYZXY8}\\\"). o1:tau := out console. run 8 steps G(o1[t]:tau = i1[t]:tau)."
	"o1\\[0\\] := <:x> = 0[^0-9A-Za-z].*o1\\[1\\] := <:y> = 0[^0-9A-Za-z].*o1\\[2\\] := <:z> = 0[^0-9A-Za-z].*o1\\[3\\] := <:x> = 0[^0-9A-Za-z].*o1\\[4\\] := <:y> = 0[^0-9A-Za-z].*o1\\[5\\] := <:z> = 0[^0-9A-Za-z].*o1\\[6\\] := <:x> = 0[^0-9A-Za-z].*o1\\[7\\] := <:y> = 0[^0-9A-Za-z]" REQUIRES hostfs)

# ── Group 3: G two outputs (tau) ───────────────────────────────────────────
add_repl_test(run_cmd-ltl_aba_execution-g3_01_mirror_and_const0_3steps
	"i1:tau := in file(\\\"${XYZWVU}\\\"). o1:tau := out console. o2:tau := out console. run 3 steps G(o1[t]:tau = i1[t]:tau && o2[t]:tau = 0)."
	"o1\\[0\\] := <:x> = 0[^0-9A-Za-z].*o2\\[0\\] := F[^0-9A-Za-z].*o1\\[1\\] := <:y> = 0[^0-9A-Za-z].*o2\\[1\\] := F[^0-9A-Za-z].*o1\\[2\\] := <:z> = 0[^0-9A-Za-z].*o2\\[2\\] := F[^0-9A-Za-z]" REQUIRES hostfs)
add_repl_test(run_cmd-ltl_aba_execution-g3_02_mirror_and_const1_4steps
	"i1:tau := in file(\\\"${XYZWVU}\\\"). o1:tau := out console. o2:tau := out console. run 4 steps G(o1[t]:tau = i1[t]:tau && o2[t]:tau = 1)."
	"o1\\[0\\] := <:x> = 0[^0-9A-Za-z].*o2\\[0\\] := T[^0-9A-Za-z].*o1\\[1\\] := <:y> = 0[^0-9A-Za-z].*o2\\[1\\] := T[^0-9A-Za-z].*o1\\[2\\] := <:z> = 0[^0-9A-Za-z].*o2\\[2\\] := T[^0-9A-Za-z].*o1\\[3\\] := <:w> = 0[^0-9A-Za-z].*o2\\[3\\] := T[^0-9A-Za-z]" REQUIRES hostfs)
add_repl_test(run_cmd-ltl_aba_execution-g3_03_const0_and_mirror_to_o2_4steps
	"i1:tau := in file(\\\"${ABA_XYZX4}\\\"). o1:tau := out console. o2:tau := out console. run 4 steps G(o1[t]:tau = 0 && o2[t]:tau = i1[t]:tau)."
	"o1\\[0\\] := F[^0-9A-Za-z].*o2\\[0\\] := <:x> = 0[^0-9A-Za-z].*o1\\[1\\] := F[^0-9A-Za-z].*o2\\[1\\] := <:y> = 0[^0-9A-Za-z].*o1\\[2\\] := F[^0-9A-Za-z].*o2\\[2\\] := <:z> = 0[^0-9A-Za-z].*o1\\[3\\] := F[^0-9A-Za-z].*o2\\[3\\] := <:x> = 0[^0-9A-Za-z]" REQUIRES hostfs)
add_repl_test(run_cmd-ltl_aba_execution-g3_04_two_inputs_3steps
	"i1:tau := in file(\\\"${XYZWVU}\\\"). i2:tau := in file(\\\"${ABA_WXY3}\\\"). o1:tau := out console. o2:tau := out console. run 3 steps G(o1[t]:tau = i1[t]:tau && o2[t]:tau = i2[t]:tau)."
	"o1\\[0\\] := <:x> = 0[^0-9A-Za-z].*o2\\[0\\] := <:w> = 0[^0-9A-Za-z].*o1\\[1\\] := <:y> = 0[^0-9A-Za-z].*o2\\[1\\] := <:x> = 0[^0-9A-Za-z].*o1\\[2\\] := <:z> = 0[^0-9A-Za-z].*o2\\[2\\] := <:y> = 0[^0-9A-Za-z]" REQUIRES hostfs)
add_repl_test(run_cmd-ltl_aba_execution-g3_05_const_pair_5steps
	"o1:tau := out console. o2:tau := out console. run 5 steps G(o1[t]:tau = 1 && o2[t]:tau = 0)."
	"o1\\[0\\] := T[^0-9A-Za-z].*o2\\[0\\] := F[^0-9A-Za-z].*o1\\[1\\] := T[^0-9A-Za-z].*o2\\[1\\] := F[^0-9A-Za-z].*o1\\[2\\] := T[^0-9A-Za-z].*o2\\[2\\] := F[^0-9A-Za-z].*o1\\[3\\] := T[^0-9A-Za-z].*o2\\[3\\] := F[^0-9A-Za-z].*o1\\[4\\] := T[^0-9A-Za-z].*o2\\[4\\] := F[^0-9A-Za-z]")

# ── Group 4: G lookback inputs (tau) ───────────────────────────────────────
add_repl_test(run_cmd-ltl_aba_execution-g4_01_lb1_5steps
	"i1:tau := in file(\\\"${ABA_XYZXW5}\\\"). o1:tau := out console. run 5 steps G([t > 0] -> (o1[t]:tau = i1[t-1]:tau))."
	"o1\\[1\\] := <:x> = 0[^0-9A-Za-z].*o1\\[2\\] := <:y> = 0[^0-9A-Za-z].*o1\\[3\\] := <:z> = 0[^0-9A-Za-z].*o1\\[4\\] := <:x> = 0[^0-9A-Za-z]" REQUIRES hostfs)
add_repl_test(run_cmd-ltl_aba_execution-g4_02_lb2_6steps
	"i1:tau := in file(\\\"${ABA_XYZXYW6}\\\"). o1:tau := out console. run 6 steps G([t > 1] -> (o1[t]:tau = i1[t-2]:tau))."
	"o1\\[2\\] := <:x> = 0[^0-9A-Za-z].*o1\\[3\\] := <:y> = 0[^0-9A-Za-z].*o1\\[4\\] := <:z> = 0[^0-9A-Za-z].*o1\\[5\\] := <:x> = 0[^0-9A-Za-z]" REQUIRES hostfs)
add_repl_test(run_cmd-ltl_aba_execution-g4_03_lb3_7steps
	"i1:tau := in file(\\\"${ABA_XYZWXYZ7}\\\"). o1:tau := out console. run 7 steps G([t > 2] -> (o1[t]:tau = i1[t-3]:tau))."
	"o1\\[3\\] := <:x> = 0[^0-9A-Za-z].*o1\\[4\\] := <:y> = 0[^0-9A-Za-z].*o1\\[5\\] := <:z> = 0[^0-9A-Za-z].*o1\\[6\\] := <:w> = 0[^0-9A-Za-z]" REQUIRES hostfs)
add_repl_test(run_cmd-ltl_aba_execution-g4_04_lb1_4steps_compound
	"i1:tau := in file(\\\"${ABA_WXVZ4}\\\"). o1:tau := out console. run 4 steps G([t > 0] -> (o1[t]:tau = i1[t-1]:tau))."
	"o1\\[1\\] := <:w> = 0[^0-9A-Za-z].*o1\\[2\\] := <:x> = 0[^0-9A-Za-z].*o1\\[3\\] := <:v> = 0[^0-9A-Za-z]" REQUIRES hostfs)
add_repl_test(run_cmd-ltl_aba_execution-g4_05_two_lookbacks_5steps
	"i1:tau := in file(\\\"${ABA_XYZWX5}\\\"). o1:tau := out console. o2:tau := out console. run 5 steps G([t > 1] -> (o1[t]:tau = i1[t-2]:tau && o2[t]:tau = i1[t-1]:tau))."
	"o2\\[0\\] := F[^0-9A-Za-z].*o2\\[1\\] := F[^0-9A-Za-z].*o1\\[2\\] := <:x> = 0[^0-9A-Za-z].*o2\\[2\\] := <:y> = 0[^0-9A-Za-z].*o1\\[3\\] := <:y> = 0[^0-9A-Za-z].*o2\\[3\\] := <:z> = 0[^0-9A-Za-z].*o1\\[4\\] := <:z> = 0[^0-9A-Za-z].*o2\\[4\\] := <:w> = 0[^0-9A-Za-z]" REQUIRES hostfs)

# ── Group 5: F formulas (tau) ──────────────────────────────────────────────
add_repl_test(run_cmd-ltl_aba_execution-g5_01_f_o_eq0_4steps
	"o1:tau := out console. run 4 steps F(o1[t]:tau = 0)."
	"o1\\[[0-9]+\\] := F[\r\n]" REQUIRES ltlsynt)
add_repl_test(run_cmd-ltl_aba_execution-g5_02_f_o_eq1_4steps
	"o1:tau := out console. run 4 steps F(o1[t]:tau = 1)."
	"o1\\[[0-9]+\\] := T[\r\n]" REQUIRES ltlsynt)
add_repl_test(run_cmd-ltl_aba_execution-g5_03_f_o_eq_i1_5steps
	"i1:tau := in file(\\\"${NAM}\\\"). o1:tau := out console. run 5 steps F(o1[t]:tau = i1[t]:tau)."
	"o1\\[0\\] := .*o1\\[1\\] := .*o1\\[2\\] := .*o1\\[3\\] := .*o1\\[4\\] := " REQUIRES ltlsynt hostfs)
add_repl_test(run_cmd-ltl_aba_execution-g5_04_f_two_outputs_4steps
	"o1:tau := out console. o2:tau := out console. run 4 steps F(o1[t]:tau = 0 && o2[t]:tau = 1)."
	"o1\\[[0-9]+\\] := F[\r\n]" REQUIRES ltlsynt)
add_repl_test(run_cmd-ltl_aba_execution-g5_05_g_mirror_and_f_const_5steps
	"i1:tau := in file(\\\"${ABA_XYZXY5}\\\"). o1:tau := out console. o2:tau := out console. run 5 steps G(o1[t]:tau = i1[t]:tau) && F(o2[t]:tau = 0)."
	"o1\\[0\\] := <:x> = 0[^0-9A-Za-z].*o2\\[0\\] := .*o1\\[1\\] := <:y> = 0[^0-9A-Za-z].*o2\\[1\\] := .*o1\\[2\\] := <:z> = 0[^0-9A-Za-z].*o2\\[2\\] := .*o1\\[3\\] := <:x> = 0[^0-9A-Za-z].*o2\\[3\\] := .*o1\\[4\\] := <:y> = 0[^0-9A-Za-z].*o2\\[4\\] := " REQUIRES ltlsynt hostfs)

# ── Group 6: U R W formulas (tau, no input) ────────────────────────────────
add_repl_test(run_cmd-ltl_aba_execution-g6_01_u_4steps
	"o1:tau := out console. run 4 steps (o1[t]:tau = 1) until (o1[t]:tau = 0)."
	"o1\\[[0-9]+\\] := F[\r\n]" REQUIRES ltlsynt)
add_repl_test(run_cmd-ltl_aba_execution-g6_02_u_5steps
	"o1:tau := out console. run 5 steps (o1[t]:tau = 1) until (o1[t]:tau = 0)."
	"o1\\[[0-9]+\\] := F[\r\n]" REQUIRES ltlsynt)
add_repl_test(run_cmd-ltl_aba_execution-g6_03_r_4steps
	"o1:tau := out console. run 4 steps (o1[t]:tau = 0) release (o1[t]:tau = 1)."
	"o1\\[[0-9]+\\] := T[\r\n]" REQUIRES ltlsynt)
add_repl_test(run_cmd-ltl_aba_execution-g6_04_w_5steps
	"o1:tau := out console. run 5 steps (o1[t]:tau = 1) weak_until (o1[t]:tau = 0)."
	"o1\\[[0-9]+\\] := F[\r\n]" REQUIRES ltlsynt)
add_repl_test(run_cmd-ltl_aba_execution-g6_05_w_5steps_variant
	"o1:tau := out console. run 5 steps (o1[t]:tau = 0) weak_until (o1[t]:tau = 1)."
	"o1\\[[0-9]+\\] := F[\r\n]" REQUIRES ltlsynt)

# ── Group 7: sbf G constant outputs (no input; the 4-step G(o1 = {X & Y})
#   run is strategy_exec-exec_sbf_01) ──────────────────────────────────────
add_repl_test(run_cmd-ltl_aba_execution-g7_02_sbf_g_xorz_5steps
	"o1:sbf := out console. run 5 steps G (o1[t]:sbf = {X | Z}:sbf)."
	"o1\\[0\\] := X \\| Z[\r\n].*o1\\[1\\] := X \\| Z[\r\n].*o1\\[2\\] := X \\| Z[\r\n].*o1\\[3\\] := X \\| Z[\r\n].*o1\\[4\\] := X \\| Z[\r\n]")
add_repl_test(run_cmd-ltl_aba_execution-g7_03_sbf_g_compound_6steps
	"o1:sbf := out console. run 6 steps G (o1[t]:sbf = {X | (Y & Z)}:sbf)."
	"o1\\[0\\] := X \\| Y Z[\r\n].*o1\\[1\\] := X \\| Y Z[\r\n].*o1\\[2\\] := X \\| Y Z[\r\n].*o1\\[3\\] := X \\| Y Z[\r\n].*o1\\[4\\] := X \\| Y Z[\r\n].*o1\\[5\\] := X \\| Y Z[\r\n]")
add_repl_test(run_cmd-ltl_aba_execution-g7_04_sbf_g_xandy_7steps
	"o1:sbf := out console. run 7 steps G (o1[t]:sbf = {X & Y}:sbf)."
	"o1\\[0\\] := X Y[\r\n].*o1\\[1\\] := X Y[\r\n].*o1\\[2\\] := X Y[\r\n].*o1\\[3\\] := X Y[\r\n].*o1\\[4\\] := X Y[\r\n].*o1\\[5\\] := X Y[\r\n].*o1\\[6\\] := X Y[\r\n]")
add_repl_test(run_cmd-ltl_aba_execution-g7_05_sbf_g_compound_4steps
	"o1:sbf := out console. run 4 steps G (o1[t]:sbf = {X | (Y & Z)}:sbf)."
	"o1\\[0\\] := X \\| Y Z[\r\n].*o1\\[1\\] := X \\| Y Z[\r\n].*o1\\[2\\] := X \\| Y Z[\r\n].*o1\\[3\\] := X \\| Y Z[\r\n]")

# ── Group 8: sbf G input mirroring (input value not asserted -> reuse ${SBFONES}) ──
add_repl_test(run_cmd-ltl_aba_execution-g8_01_sbf_mirror_3steps
	"i1:sbf := in file(\\\"${SBFONES}\\\"). o1:sbf := out console. run 3 steps G (o1[t]:sbf = i1[t]:sbf)."
	"o1\\[0\\] := 1[\r\n].*o1\\[1\\] := 1[\r\n].*o1\\[2\\] := 1[\r\n]" REQUIRES hostfs)
add_repl_test(run_cmd-ltl_aba_execution-g8_02_sbf_mirror_4steps
	"i1:sbf := in file(\\\"${SBFONES}\\\"). o1:sbf := out console. run 4 steps G (o1[t]:sbf = i1[t]:sbf)."
	"o1\\[0\\] := 1[\r\n].*o1\\[1\\] := 1[\r\n].*o1\\[2\\] := 1[\r\n].*o1\\[3\\] := 1[\r\n]" REQUIRES hostfs)
add_repl_test(run_cmd-ltl_aba_execution-g8_03_sbf_mirror_5steps
	"i1:sbf := in file(\\\"${SBFONES}\\\"). o1:sbf := out console. run 5 steps G (o1[t]:sbf = i1[t]:sbf)."
	"o1\\[0\\] := 1[\r\n].*o1\\[1\\] := 1[\r\n].*o1\\[2\\] := 1[\r\n].*o1\\[3\\] := 1[\r\n].*o1\\[4\\] := 1[\r\n]" REQUIRES hostfs)
add_repl_test(run_cmd-ltl_aba_execution-g8_04_sbf_complement_mirror_4steps
	"i1:sbf := in file(\\\"${SBFONES}\\\"). o1:sbf := out console. run 4 steps G (o1[t]:sbf = i1[t]:sbf')."
	"o1\\[0\\] := 0[\r\n].*o1\\[1\\] := 0[\r\n].*o1\\[2\\] := 0[\r\n].*o1\\[3\\] := 0[\r\n]" REQUIRES hostfs)
add_repl_test(run_cmd-ltl_aba_execution-g8_05_sbf_union_top_5steps
	"i1:sbf := in file(\\\"${SBFONES}\\\"). o1:sbf := out console. run 5 steps G (o1[t]:sbf | i1[t]:sbf = 1)."
	"o1\\[0\\] := 0[\r\n].*o1\\[1\\] := 0[\r\n].*o1\\[2\\] := 0[\r\n].*o1\\[3\\] := 0[\r\n].*o1\\[4\\] := 0[\r\n]" REQUIRES hostfs)

# ── Group 9: sbf G with lookback -- SHAPE-MINIMAL, individually probed live ──
add_repl_test(run_cmd-ltl_aba_execution-g9_01_sbf_lb1_4steps
	"i1:sbf := in file(\\\"${SBFONES}\\\"). o1:sbf := out console. run 4 steps G ([t > 0] -> (o1[t]:sbf = i1[t-1]:sbf))."
	"o1\\[0\\] := 0[\r\n].*o1\\[1\\] := 1[\r\n].*o1\\[2\\] := 1[\r\n].*o1\\[3\\] := 1[\r\n]" REQUIRES hostfs)
add_repl_test(run_cmd-ltl_aba_execution-g9_02_sbf_lb1_5steps
	"i1:sbf := in file(\\\"${SBFONES}\\\"). o1:sbf := out console. run 5 steps G ([t > 0] -> (o1[t]:sbf = i1[t-1]:sbf))."
	"o1\\[0\\] := 0[\r\n].*o1\\[1\\] := 1[\r\n].*o1\\[2\\] := 1[\r\n].*o1\\[3\\] := 1[\r\n].*o1\\[4\\] := 1[\r\n]" REQUIRES hostfs)
add_repl_test(run_cmd-ltl_aba_execution-g9_03_sbf_lb2_5steps
	"i1:sbf := in file(\\\"${SBFONES}\\\"). o1:sbf := out console. run 5 steps G ([t > 1] -> (o1[t]:sbf = i1[t-2]:sbf))."
	"o1\\[0\\] := 0[\r\n].*o1\\[1\\] := 0[\r\n].*o1\\[2\\] := 1[\r\n].*o1\\[3\\] := 1[\r\n].*o1\\[4\\] := 1[\r\n]" REQUIRES hostfs)
add_repl_test(run_cmd-ltl_aba_execution-g9_04_sbf_lb3_6steps
	"i1:sbf := in file(\\\"${SBFONES}\\\"). o1:sbf := out console. run 6 steps G ([t > 2] -> (o1[t]:sbf = i1[t-3]:sbf))."
	"o1\\[0\\] := 0[\r\n].*o1\\[1\\] := 0[\r\n].*o1\\[2\\] := 0[\r\n].*o1\\[3\\] := 1[\r\n].*o1\\[4\\] := 1[\r\n].*o1\\[5\\] := 1[\r\n]" REQUIRES hostfs)
add_repl_test(run_cmd-ltl_aba_execution-g9_05_sbf_self_lookback_5steps
	"o1:sbf := out console. run 5 steps G ([t > 0] -> (o1[t]:sbf = o1[t-1]:sbf))."
	"o1\\[0\\] := 0[\r\n].*o1\\[1\\] := 0[\r\n].*o1\\[2\\] := 0[\r\n].*o1\\[3\\] := 0[\r\n].*o1\\[4\\] := 0[\r\n]")

# ── Group 10: sbf F and U/W operators (no input) ───────────────────────────
add_repl_test(run_cmd-ltl_aba_execution-g10_01_sbf_f_xandy_4steps
	"o1:sbf := out console. run 4 steps F (o1[t]:sbf = {X & Y}:sbf)."
	"o1\\[[0-9]+\\] := X Y[\r\n]" REQUIRES ltlsynt)
add_repl_test(run_cmd-ltl_aba_execution-g10_02_sbf_f_compound_5steps
	"o1:sbf := out console. run 5 steps F (o1[t]:sbf = {X | (Y & Z)}:sbf)."
	"o1\\[[0-9]+\\] := X \\| Y Z[\r\n]" REQUIRES ltlsynt)
add_repl_test(run_cmd-ltl_aba_execution-g10_03_sbf_u_4steps
	"o1:sbf := out console. run 4 steps (o1[t]:sbf = {X & Y}:sbf) until (o1[t]:sbf = {X | Z}:sbf)."
	"o1\\[[0-9]+\\] := X \\| Z[\r\n]" REQUIRES ltlsynt)
add_repl_test(run_cmd-ltl_aba_execution-g10_04_sbf_w_5steps
	"o1:sbf := out console. run 5 steps (o1[t]:sbf = {X | (Y & Z)}:sbf) weak_until (o1[t]:sbf = {X & Y}:sbf)."
	"o1\\[0\\] := X( Y|( \\| Y Z\n.*o1\\[[1-4]\\] := X( Y| \\| Y Z)))[\r\n]" REQUIRES ltlsynt)
add_repl_test(run_cmd-ltl_aba_execution-g10_05_sbf_gf_6steps
	"o1:sbf := out console. run 6 steps G (F (o1[t]:sbf = {X & Y}:sbf))."
	"o1\\[[0-9]+\\] := X Y[\r\n]" REQUIRES ltlsynt)

# A shift by a variable amount is computed at the width of its atom and may
# wrap there (README, the caveats of widening): at one bit i1 << i1 is 0 for
# i1 = 1, so o1 is 0. The interpreter replaced i1 by its value and normalized
# again: the shift, now by a literal, was widened to two bits, where 1 << 1
# is 2, and o1 came out 1.
add_multiline_repl_test(run_cmd-bv_widened_variable_shift_keeps_its_width
	"o1\\[0\\] := 0"
	FAIL_REGEX "o1\\[0\\] := 1|Error"
	FLAGS --bv-widening REQUIRES bv
	STDIN "run 1 steps G((o1[t]:bv[1] = 0) <-> (i1[t]:bv[1] << i1[t]:bv[1] = 0))\\n1\\nq\\n")
add_multiline_repl_test(run_cmd-bv_modular_variable_shift
	"o1\\[0\\] := 0"
	FAIL_REGEX "o1\\[0\\] := 1|Error"
	FLAGS --bv-widening=false REQUIRES bv
	STDIN "run 1 steps G((o1[t]:bv[1] = 0) <-> (i1[t]:bv[1] << i1[t]:bv[1] = 0))\\n1\\nq\\n")
# The same for a subtraction that goes below 0, which wraps at the width of
# its atom: 16 bits here, where (0 - 3) + 1 is 65534, the value of the right
# side, so the comparison holds and o1 is 0. With every input replaced by its
# value no cast was left in the atom, and a second pass widened it to 17
# bits, where 131070 <= 65534 is false.
set(_wrapped_sub "(i1[t]:bv[8] - i2[t]:bv[8]) + i3[t]:bv[8] <= ((i4[t]:bv[8] << {8}:bv[8]) | i5[t]:bv[8])")
add_multiline_repl_test(run_cmd-bv_widened_subtraction_keeps_its_width
	"o1\\[0\\] := 0"
	FAIL_REGEX "o1\\[0\\] := 1|Error"
	FLAGS --bv-widening REQUIRES bv
	STDIN "run 1 steps G((o1[t]:bv[1] = 0) <-> (${_wrapped_sub}))\\n0\\n3\\n{1}\\n255\\n254\\nq\\n")
# modular: (0 - 3) + 1 = 254 at 8 bits, and i4 << 8 is 0, so 254 <= 254, and
# the run does not read i4
add_multiline_repl_test(run_cmd-bv_modular_subtraction
	"o1\\[0\\] := 0"
	FAIL_REGEX "o1\\[0\\] := 1|Error"
	FLAGS --bv-widening=false REQUIRES bv
	STDIN "run 1 steps G((o1[t]:bv[1] = 0) <-> (${_wrapped_sub}))\\n0\\n3\\n{1}\\n254\\nq\\n")
# An interval over streams is one atom, at one width: for i1 = 0 and i2 = 3
# the three bits of 3 + i2 read 2 <= 5 <= 6, so o1 is 0. Its two comparisons
# used to be widened apart, the lower one at two bits, where 0 - 3 is 1.
set(_interval_spec "always ((o1[t]:bv[1] = 0) <-> ({2}:bv[2] <= (i1[t]:bv[2] - {3}:bv[2]) <= ({3}:bv[2] + i2[t]:bv[2])))")
add_multiline_repl_test(run_cmd-bv_widened_interval_has_one_width
	"o1\\[0\\] := 0"
	FAIL_REGEX "o1\\[0\\] := 1|Error"
	FLAGS --bv-widening REQUIRES bv
	STDIN "run 1 steps ${_interval_spec}\\n0\\n3\\nq\\n")
# modular: 2 <= 1 fails, so o1 is 1
add_multiline_repl_test(run_cmd-bv_modular_interval
	"o1\\[0\\] := 1"
	FAIL_REGEX "o1\\[0\\] := 0|Error"
	FLAGS --bv-widening=false REQUIRES bv
	STDIN "run 1 steps ${_interval_spec}\\n0\\n3\\nq\\n")

add_multiline_repl_test(run_cmd-bv_prefix_after_white_space
	"o1\\[0\\] := 5[\r\n].*o1\\[1\\] := 5[\r\n]"
	FAIL_REGEX "Error"
	REQUIRES bv
	STDIN "i1:bv[8] := in console. o1:bv[8] := out console. run 2 steps G (o1[t] = i1[t]).\\n 0x05\\n 0B101\\nq\\n")

# Group 11: bv G constant outputs (the 4-step G(o1 = {#b10110101}) run is
#   strategy_exec-exec_bv_01, size-only; do NOT assert 181, see the note in
#   the section comment above) ──
add_repl_test(run_cmd-ltl_aba_execution-g11_02_bv_g_b00001111_5steps
	"o1:bv[8] := out console. run 5 steps G (o1[t]:bv[8] = {#b00001111}:bv[8])."
	"o1\\[0\\] := 15[\r\n].*o1\\[1\\] := 15[\r\n].*o1\\[2\\] := 15[\r\n].*o1\\[3\\] := 15[\r\n].*o1\\[4\\] := 15[\r\n]")
add_repl_test(run_cmd-ltl_aba_execution-g11_03_bv_g_b11110000_6steps
	"o1:bv[8] := out console. run 6 steps G (o1[t]:bv[8] = {#b11110000}:bv[8])."
	"o1\\[0\\] := 240[\r\n].*o1\\[1\\] := 240[\r\n].*o1\\[2\\] := 240[\r\n].*o1\\[3\\] := 240[\r\n].*o1\\[4\\] := 240[\r\n].*o1\\[5\\] := 240[\r\n]")
add_repl_test(run_cmd-ltl_aba_execution-g11_04_bv_g_dec5_5steps
	"o1:bv[8] := out console. run 5 steps G (o1[t]:bv[8] = {5}:bv[8])."
	"o1\\[0\\] := 5[\r\n].*o1\\[1\\] := 5[\r\n].*o1\\[2\\] := 5[\r\n].*o1\\[3\\] := 5[\r\n].*o1\\[4\\] := 5[\r\n]")
add_repl_test(run_cmd-ltl_aba_execution-g11_05_bv_g_dec255_7steps
	"o1:bv[8] := out console. run 7 steps G (o1[t]:bv[8] = {255}:bv[8])."
	"o1\\[0\\] := 255[\r\n].*o1\\[1\\] := 255[\r\n].*o1\\[2\\] := 255[\r\n].*o1\\[3\\] := 255[\r\n].*o1\\[4\\] := 255[\r\n].*o1\\[5\\] := 255[\r\n].*o1\\[6\\] := 255[\r\n]")

# Group 12: bv G input mirroring + LTL operators (g12_04 is shape-minimal)
#   for 01..04 -> reuse ${BVONES}; g12_04 is SHAPE-MINIMAL, probed live) ────
# ${BVONES} holds bare 1s, each the number one, which a run writes as { 1 }
add_repl_test(run_cmd-ltl_aba_execution-g12_01_bv_mirror_3steps
	"i1:bv[8] := in file(\\\"${BVONES}\\\"). o1:bv[8] := out console. run 3 steps G (o1[t]:bv[8] = i1[t]:bv[8])."
	"o1\\[0\\] := \\{ 1 \\}[\r\n].*o1\\[1\\] := \\{ 1 \\}[\r\n].*o1\\[2\\] := \\{ 1 \\}[\r\n]" REQUIRES hostfs)
add_repl_test(run_cmd-ltl_aba_execution-g12_02_bv_mirror_4steps
	"i1:bv[8] := in file(\\\"${BVONES}\\\"). o1:bv[8] := out console. run 4 steps G (o1[t]:bv[8] = i1[t]:bv[8])."
	"o1\\[0\\] := \\{ 1 \\}[\r\n].*o1\\[1\\] := \\{ 1 \\}[\r\n].*o1\\[2\\] := \\{ 1 \\}[\r\n].*o1\\[3\\] := \\{ 1 \\}[\r\n]" REQUIRES hostfs)
add_repl_test(run_cmd-ltl_aba_execution-g12_03_bv_mirror_5steps
	"i1:bv[8] := in file(\\\"${BVONES}\\\"). o1:bv[8] := out console. run 5 steps G (o1[t]:bv[8] = i1[t]:bv[8])."
	"o1\\[0\\] := \\{ 1 \\}[\r\n].*o1\\[1\\] := \\{ 1 \\}[\r\n].*o1\\[2\\] := \\{ 1 \\}[\r\n].*o1\\[3\\] := \\{ 1 \\}[\r\n].*o1\\[4\\] := \\{ 1 \\}[\r\n]" REQUIRES hostfs)
add_repl_test(run_cmd-ltl_aba_execution-g12_04_bv_lb1_mirror_5steps
	"i1:bv[8] := in file(\\\"${BVONES}\\\"). o1:bv[8] := out console. run 5 steps G ([t > 0] -> (o1[t]:bv[8] = i1[t-1]:bv[8]))."
	"o1\\[0\\] := 0[\r\n].*o1\\[1\\] := \\{ 1 \\}[\r\n].*o1\\[2\\] := \\{ 1 \\}[\r\n].*o1\\[3\\] := \\{ 1 \\}[\r\n].*o1\\[4\\] := \\{ 1 \\}[\r\n]" REQUIRES hostfs)
add_repl_test(run_cmd-ltl_aba_execution-g12_05_bv_f_b10110101_4steps
	"o1:bv[8] := out console. run 4 steps F (o1[t]:bv[8] = {#b10110101}:bv[8])."
	"o1\\[[0-9]+\\] := 181[\r\n]" REQUIRES ltlsynt)
add_repl_test(run_cmd-ltl_aba_execution-g12_06_bv_u_5steps
	"o1:bv[8] := out console. run 5 steps (o1[t]:bv[8] = {#b00001111}:bv[8]) until (o1[t]:bv[8] = {#b11110000}:bv[8])."
	"o1\\[[0-9]+\\] := 240[\r\n]" REQUIRES ltlsynt)
add_repl_test(run_cmd-ltl_aba_execution-g12_07_bv_gf_255_6steps
	"o1:bv[8] := out console. run 6 steps G (F (o1[t]:bv[8] = {255}:bv[8]))."
	"o1\\[[0-9]+\\] := 255[\r\n]" REQUIRES ltlsynt)
add_repl_test(run_cmd-ltl_aba_execution-g12_08_bv_w_4steps
	"o1:bv[8] := out console. run 4 steps (o1[t]:bv[8] = {5}:bv[8]) weak_until (o1[t]:bv[8] = {#b10110101}:bv[8])."
	"o1\\[[0-9]+\\] := 5[\r\n]" REQUIRES ltlsynt)
add_repl_test(run_cmd-ltl_aba_execution-g12_09_bv_r_5steps
	"o1:bv[8] := out console. run 5 steps (o1[t]:bv[8] = {#b00001111}:bv[8]) release (o1[t]:bv[8] = {#b11110000}:bv[8])."
	"o1\\[[0-9]+\\] := 240[\r\n]" REQUIRES ltlsynt)
# G12.10: unblocked by the scoped joint solve in step(); shape-nonempty.
add_repl_test(run_cmd-ltl_aba_execution-g12_10_bv_alternating_6steps
	"o1:bv[8] := out console. run 6 steps G (F (o1[t]:bv[8] = {#b10110101}:bv[8])) && G (F (!(o1[t]:bv[8] = {#b10110101}:bv[8])))."
	"o1\\[[0-9]+\\] := 181[\r\n]" REQUIRES ltlsynt)
#
# run command (repl_evaluator::run_cmd / continue_running / eval's pending resume)
#
# Coverage-driven additions (2026-08-01). repl_evaluator.tmpl.h measured 64.5%
# line coverage -- the largest remaining gap in src/ -- and its single biggest
# cold region is the `run` command: run_cmd() plus continue_running() plus the
# pending-request resume path in eval(), roughly 120 uncovered lines. There was
# no test for `run` at all.
#
# `run` is interactive: continue_running() steps the interpreter and, when a
# console input stream needs a value, SUSPENDS by setting `pending` and
# reprompting rather than blocking. The next eval() call treats its input as the
# answer to that request instead of as a new command. So driving it needs a
# sequence of lines on stdin, which is what these tests do via -X (the legacy
# terminal REPL, the branch that works without a tty).
#
# Each input sequence below was confirmed by hand against the built binary
# before being turned into an assertion.
#

# --- the main step loop ------------------------------------------------------
# `always` spec: every step needs an input, so this exercises the stream_value
# pending path repeatedly and prints an output per step.
add_multiline_repl_test(run_cmd-steps
	"o\\[0\\] := T"
	NO_FAIL_REGEX STDIN "run always (o[t] = i[t]).\\nT.\\nF.\\nq\\nq\\n")

# The per-step prompt carries the stream name, time point and BA type, built in
# continue_running() from the awaiting repl_pending_input_stream.
add_multiline_repl_test(run_cmd-prompt_label
	"i\\[0\\] : tau :="
	NO_FAIL_REGEX STDIN "run always (o[t] = i[t]).\\nT.\\nq\\nq\\n")

# Successive steps advance the time point in both the prompt and the output.
add_multiline_repl_test(run_cmd-advances_time_point
	"o\\[1\\] := F"
	NO_FAIL_REGEX STDIN "run always (o[t] = i[t]).\\nT.\\nF.\\nq\\nq\\n")

# --- more than one console input stream in a single step ---------------------
# read() aborts the whole step at the FIRST stream with no value yet, so a step
# needing N console inputs is entered N times, once per value the REPL collects.
# Each of those attempts re-reads the streams that already answered, so the
# pending stream must hand the same value out again for the same time point;
# consuming it once made the run re-prompt i1 after i2 was given, burn 2^N-1
# input lines per step and then use the wrong values.
add_multiline_repl_test(run_cmd-two_input_streams
	"o1\\[0\\] := T"
	NO_FAIL_REGEX STDIN "run always ((o1[t] = i1[t]) && (o2[t] = i2[t])).\\nT.\\nF.\\nq\\nq\\n")

add_multiline_repl_test(run_cmd-two_input_streams-second_value
	"o2\\[0\\] := F"
	NO_FAIL_REGEX STDIN "run always ((o1[t] = i1[t]) && (o2[t] = i2[t])).\\nT.\\nF.\\nq\\nq\\n")

# Two streams, two steps: the re-delivered value must be dropped once the step
# it belongs to completes, otherwise step 1 silently reuses step 0's inputs.
add_multiline_repl_test(run_cmd-two_input_streams-next_step
	"o1\\[1\\] := F"
	NO_FAIL_REGEX STDIN "run always ((o1[t] = i1[t]) && (o2[t] = i2[t])).\\nT.\\nF.\\nF.\\nT.\\nq\\nq\\n")

# --- rejected value re-asks the same step -----------------------------------
# An unparseable value leaves the step unsatisfied. continue_running() is
# re-entered with the previous request as `retry`, so the SAME time point is
# prompted again rather than the run ending. No FAIL_REGULAR_EXPRESSION here:
# the parse error is the expected output.
add_multiline_repl_test(run_cmd-retry_on_bad_value
	"failed to parse the input value for the stream"
	NO_FAIL_REGEX STDIN "run always (o[t] = i[t]).\\nzzz.\\nq\\nq\\n")

# --- a value written as a spec constant -------------------------------------
# `{ v }:T` reads as v when T is the stream's type or its family.
add_multiline_repl_test(run_cmd-braced_value-qlt
	"o1\\[0\\] := 3"
	STDIN "run always (o1[t]:qlt = i1[t]:qlt).\\n{3}:qlt\\n")
add_multiline_repl_test(run_cmd-braced_value-qint
	"o1\\[0\\] := \\[1, 2\\)"
	STDIN "run always (o1[t]:qint = i1[t]:qint).\\n{ [1,2) }:qint\\n")
add_multiline_repl_test(run_cmd-braced_value-bv
	"o1\\[0\\] := \\{ 1 \\}"
	STDIN "run always (o1[t]:bv[8] = i1[t]:bv[8]).\\n{ #x01 }:bv[8]\\n")
add_multiline_repl_test(run_cmd-braced_value-bv_family
	"o1\\[0\\] := \\{ 1 \\}"
	STDIN "run always (o1[t]:bv[8] = i1[t]:bv[8]).\\n{ #x01 }:bv\\n")
# A bare decimal given to a bv input is the number: a bare 1 is the number
# one (in a formula a bare 1 is all ones). A run writes each value so that it
# reads back as itself: all ones as its number, the number one braced, which
# an input reads as the number one again. At bv[1] the two are one value,
# written 1.
add_multiline_repl_test(run_cmd-bv_bare_one_input_is_the_number_one
	"o1\\[0\\] := \\{ 1 \\}[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|o1\\[0\\] := 1?5[\r\n]"
	STDIN "run 1 steps G(o1[t]:bv[4] = i1[t]:bv[4])\\n1\\nq\\n")
add_multiline_repl_test(run_cmd-bv24_bare_one_and_all_ones_read_back
	"o1\\[0\\] := \\{ 1 \\}[\r\n].*o1\\[1\\] := \\{ 1 \\}[\r\n].*o1\\[2\\] := 16777215[\r\n].*o1\\[3\\] := 16777215[\r\n]"
	STDIN "run 4 steps G(o1[t]:bv[24] = i1[t]:bv[24])\\n1\\n{ 1 }\\n16777215\\n16777215\\nq\\n")
# a bare 1 in a formula is still all ones, 255 at bv[8]
add_multiline_repl_test(run_cmd-bv_formula_one_is_all_ones
	"o1\\[0\\] := 0[\r\n].*o1\\[1\\] := \\{ 1 \\}[\r\n]"
	STDIN "run 2 steps G((i1[t]:bv[8] = 1) ? (o1[t]:bv[8] = {1}:bv[8]) : (o1[t]:bv[8] = {0}:bv[8]))\\n1\\n255\\nq\\n")
add_multiline_repl_test(run_cmd-bv_written_values_read_back
	"o1\\[0\\] := 15[\r\n].*o1\\[1\\] := \\{ 1 \\}[\r\n].*o1\\[2\\] := 5[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|o1\\[[0-9]\\] := 1[\r\n]"
	STDIN "run 3 steps G(o1[t]:bv[4] = i1[t]:bv[4])\\n15\\n{ 1 }\\n5\\nq\\n")
add_multiline_repl_test(run_cmd-bv1_bare_one_is_the_number_one
	"o1\\[0\\] := 1[\r\n]"
	STDIN "run 1 steps G(o1[t]:bv[1] = i1[t]:bv[1])\\n1\\nq\\n")
add_multiline_repl_test(run_cmd-braced_value-sbf
	"o1\\[0\\] := x"
	STDIN "run always (o1[t]:sbf = i1[t]:sbf).\\n{ x }:sbf\\n")
add_multiline_repl_test(run_cmd-braced_value-tau
	"o1\\[0\\] := T"
	STDIN "run always (o1[t]:tau = i1[t]:tau).\\n{ ex x x = 0 }:tau.\\n")
# A type that is not the stream's is refused, and the same step is asked again:
# the bare value on the next line is the value of i1[0].
add_multiline_repl_test(run_cmd-braced_value-other_type
	"the type of the input value is not the type of the stream.*o1\\[0\\] := 3"
	NO_FAIL_REGEX STDIN "run always (o1[t]:qlt = i1[t]:qlt).\\n{3}:qint\\n3\\n")

# --- a tau value is written as it was given on every route ------------------
# A tau value is an element of an infinite algebra: it keeps its formula or
# its term, also when it is equal to 1 or 0. The specification
# (o5[0] = 0) && (i7[0] = 1) below has no program, so it equals 0, and the
# output copying it prints it as written, whether a step is solved or the
# data game plays it (the F conjunct).
add_multiline_repl_test(run_cmd-tau_disjunction_value-solved
	"o9\\[0\\] := [^\n]*i7\\[0\\]:bv\\[1\\] = 1 \\|\\| o5\\[0\\]:bv\\[1\\] = 0"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|o9\\[0\\] := [TF01][^0-9A-Za-z]"
	STDIN "run 1 steps G (o9[t] = i1[t]).\\n(o5[0]:bv[1] = 0) || (i7[0]:bv[1] = 1).\\nq\\nq\\n")
add_multiline_repl_test(run_cmd-tau_disjunction_value-data_game
	"o9\\[0\\] := [^\n]*i7\\[0\\]:bv\\[1\\] = 1 \\|\\| o5\\[0\\]:bv\\[1\\] = 0"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|o9\\[0\\] := [TF01][^0-9A-Za-z]"
	STDIN "run 1 steps (G (o9[t] = i1[t])) && F(o2[t]:bv[1] = 1).\\n(o5[0]:bv[1] = 0) || (i7[0]:bv[1] = 1).\\nq\\nq\\n"
	REQUIRES ltlsynt)
add_multiline_repl_test(run_cmd-tau_value_equal_to_zero-solved
	"o9\\[0\\] := [^\n]*i7\\[0\\]:bv\\[1\\] = 1 && o5\\[0\\]:bv\\[1\\] = 0"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|o9\\[0\\] := [TF01][^0-9A-Za-z]"
	STDIN "run 1 steps G (o9[t] = i1[t]).\\n(o5[0]:bv[1] = 0) && (i7[0]:bv[1] = 1).\\nq\\nq\\n")
add_multiline_repl_test(run_cmd-tau_value_not_constant-solved
	"o9\\[0\\] := [^\n]*o5\\[0\\]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|o9\\[0\\] := [TF01][^0-9A-Za-z]"
	STDIN "run 1 steps G (o9[t] = i1[t]).\\no5[0]:bv[1] = 0.\\nq\\nq\\n")
# A value written as a term over tau constants is a set of programs: here X | X',
# the union of a set and its complement, which is every program. A run prints
# every program as T and no program, the complement of that, as F, on both routes.
add_multiline_repl_test(run_cmd-tau_term_equal_to_one-keeps_form
	"o9\\[0\\] := T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|o9\\[0\\] := [F01][^0-9A-Za-z]"
	STDIN "run 1 steps G (o9[t] = i1[t]).\\n{ o5[0]:bv[1] = i7[0]:bv[1] }:tau | { o5[0]:bv[1] = i7[0]:bv[1] }:tau'.\\nq\\nq\\n")
add_multiline_repl_test(run_cmd-tau_term_equal_to_one-keeps_form-data_game
	"o9\\[0\\] := T[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|o9\\[0\\] := [F01][^0-9A-Za-z]"
	STDIN "run 1 steps (G (o9[t] = i1[t])) && F(o2[t]:bv[1] = 1).\\n{ o5[0]:bv[1] = i7[0]:bv[1] }:tau | { o5[0]:bv[1] = i7[0]:bv[1] }:tau'.\\nq\\nq\\n"
	REQUIRES ltlsynt)
add_multiline_repl_test(run_cmd-tau_term_equal_to_zero-keeps_form
	"o9\\[0\\] := F[\r\n]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|o9\\[0\\] := [T01][^0-9A-Za-z]"
	STDIN "run 1 steps G (o9[t] = i1[t]).\\n({ o5[0]:bv[1] = i7[0]:bv[1] }:tau | { o5[0]:bv[1] = i7[0]:bv[1] }:tau')'.\\nq\\nq\\n")
add_multiline_repl_test(run_cmd-tau_term_one_written_as_one
	"o9\\[0\\] := 1[^0-9A-Za-z]"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|o9\\[0\\] := [^1\n]"
	STDIN "run 1 steps G (o9[t] = i1[t]).\\n1.\\nq\\nq\\n")

# --- the continue-or-quit gate and finish_running ----------------------------
# A spec constraining only time point 0 stops needing input, so the step loop
# reaches the "no awaiting stream" case and asks whether to continue. Answering
# q runs finish_running(), which ends the run: `memory` then finds no run in
# progress. Any other answer runs the next step.
add_multiline_repl_test(run_cmd-continue_or_quit_prompt
	"continue\\?"
	NO_FAIL_REGEX STDIN "run o[0] = i[0].\\nT.\\n\\nq\\n")

# A devel build echoes each command's parse tree between it and its answer.
# No empty line comes before the q: the line REPL drops an empty line, while
# the browser REPL page answers the prompt with it and runs the next step.
# The page does not echo the answer.
add_multiline_repl_test(run_cmd-quit_finishes_run
	"continue\\? \\[Enter\\]/\\[q\\]:[ q]*\n.*memory\n.*no run in progress"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|Execution step: 2"
	STDIN "run o[0] = i[0].\\nT.\\nq\\nmemory\\nq\\n")

# q or quit ends the run also with spaces around it and the period that ends
# a command: the run takes no other step, and the next line is a command.
add_multiline_repl_test(run_cmd-continue_or_quit_prompt_quit_with_a_period
	"o1\\[0\\] := 1.*Quit\\."
	FLAGS --benchmarks false
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|o1\\[1\\]"
	STDIN "run G(o1[t]:sbf = 1)\\n quit. \\nq\\n")

# --- q at the prompt of a console input -------------------------------------
# `q` (or `quit`) ends the run at the prompt of a stream whose type does not
# read the word as a value. It was refused as a value and asked again, and
# every later line of a piped script was taken for a value too, so the script
# had no way to leave the run and go on.
add_multiline_repl_test(run_cmd-q_ends_run_at_bv_prompt
	"o1\\[0\\] := 3.*%[0-9]+[^:]*: T"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|failed to parse the input value"
	STDIN "run G o1[t]:bv[8] = i1[t]:bv[8]\\n3\\nq\\nsat T\\nq\\n"
	REQUIRES bv)
add_multiline_repl_test(run_cmd-quit_ends_run_at_tau_prompt
	"%[0-9]+[^:]*: T"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|failed to parse the input value"
	STDIN "run G (o1[t]:tau = i1[t]:tau).\\nquit\\nsat T\\nq\\n")
# Where the type reads q as a value (the sbf variable q), it stays the value.
add_multiline_repl_test(run_cmd-q_is_a_value_at_sbf_prompt
	"o1\\[0\\] := q"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}"
	STDIN "run 1 steps G o1[t]:sbf = i1[t]:sbf\\nq\\nq\\n")
# There `quit.` ends the run (README, the run command): the period that ends
# a command makes it no sbf value, and the next line is a command.
add_multiline_repl_test(run_cmd-quit_with_a_period_ends_run_at_sbf_prompt
	"o1\\[0\\] := 1.*%[0-9]+[^:]*: T"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|o1\\[1\\]"
	STDIN "run G o1[t]:sbf = i1[t]:sbf\\n1\\nquit.\\nsat T\\nq\\n")

# --- functional quantifiers over bitvector arithmetic -----------------------
# A functional quantifier over bitvector arithmetic is decided bit by bit
# (bit i of fex x f is 1 when some value of x makes bit i of f 1), so the
# fixpoint implication of the run's temporal search is decided. x + o1[t]
# takes every value as x does: its join has every bit set, and the spec is
# refuted. x * o1[t] has join 0 exactly when o1[t] = 0, which the run
# plays. Both implications used to be left undecided: the first run printed
# a give-up before its unsat, and the second answered unsat although o1 = 0
# satisfies it.
add_repl_test(run_cmd-fex_over_arithmetic_refuted
	"run 1 step always ((fex x (x + o1[t]:bv[4])) = 0)"
	"Tau specification is unsat"
	FAIL_REGEX "UNKNOWN|could not be decided|gave up|Error" NO_TRACE REQUIRES bv)
add_repl_test(run_cmd-fex_over_arithmetic_played
	"run 2 steps always ((fex x (x * o1[t]:bv[4])) = 0)"
	"o1\\[0\\] := 0[^0-9].*o1\\[1\\] := 0[^0-9]"
	FAIL_REGEX "UNKNOWN|could not be decided|gave up|unsat|Error" NO_TRACE REQUIRES bv)

# --- a specification that cannot be run -------------------------------------
# run_cmd returns early when the argument does not yield a formula or an
# interpreter; the REPL must stay usable rather than crash or hang.
add_multiline_repl_test(run_cmd-invalid_spec
	"Quit"
	NO_FAIL_REGEX STDIN "run x ) ( invalid\\nq\\n")

# --- issue 20: a definition whose head cannot bind its body's relative offset -
# `f` declares no offset, so the `n` in `r[n](x)` is free. Unfolding `f(1)` then
# rewrites r[n] -> r[n-1] -> r[n-1-1] -> ... forever, which is what hung the
# runner with no output and no message. Written out directly the same spec is
# already rejected ("Main ... cannot contain a relative offset"); hiding it
# behind a definition must be rejected too, and at definition time, so the bad
# definition never reaches the runner or the definition list.
add_multiline_repl_test(run_cmd-unbindable_relative_offset
	"its head declares no offset to bind it"
	NO_FAIL_REGEX STDIN "r[0](x) := 1.\\nr[n](x) := r[n-1](x).\\nf(x) := o1[n] = r[n](x).\\nrun f(1)\\nq\\n")

# The same definition with an offset on the head binds `n` and stays accepted.
add_multiline_repl_test(run_cmd-bound_relative_offset_accepted
	"\\[3\\] f\\[n\\]\\(x\\)"
	STDIN "r[0](x) := 1.\\nr[n](x) := r[n-1](x).\\nf[n](x) := o1[n] = r[n](x).\\ndefs\\nq\\n")

# --- a failed output-file open is reported when the run sets up -------------
# Registering `out file(...)` opens the file, so a missing directory is an
# io_error reported before the first step; the run must surface that report
# named with the file it could not open.
add_repl_test(run_cmd-output_open_error
	"o1:tau := out file(\\\"/nonexistent_dir_xyz_tau_repl_test/out.txt\\\"). run G (o1[t] = 1)."
	"failed to open file.*nonexistent_dir_xyz_tau_repl_test" NO_FAIL_REGEX REQUIRES hostfs)

# GitHub #136: the same failure under a step budget ends the run too. `-b
# false` because the benchmark report would print the error anyway.
add_repl_test(run_cmd-continue_running-genuine_step_error_finite
	"o1:tau := out file(\\\"/nonexistent_dir_xyz_tau_repl_test/out.txt\\\"). run 3 steps G (o1[t] = 1)."
	"failed to open file.*nonexistent_dir_xyz_tau_repl_test" NO_FAIL_REGEX REQUIRES hostfs
	FLAGS -b false)

# --- GitHub #76: bitvector-free mixed :tau stream spec ----------------------
# The reporter's 7-line reproducer (two :tau streams, a cross-stream
# assignment under a meet-guarded case split) produced no output within 400 s
# on fd137e86; it was traced to resolve_ex_block's legacy anti_prenex fallback,
# since deleted. Step 0 now completes in well under a second, so the guard is
# simply that step 1 is reached before the timeout. `set charvar off` is what
# lets multi-letter stream names like o0seal parse as one variable.
add_multiline_repl_test(run_cmd-issue76_mixed_tau_streams
	"Execution step: 1"
	NO_FAIL_REGEX STDIN "set charvar off\\ni1 : tau := in console\\ni2 : tau := in console\\nrun ( (o0seal[0]:tau = { always (o1[t]=1 -> o2[t]=1) }) && (o0law[0]:tau = { always (o1[t]=1 -> o2[t]=1) }) && always ([t > 0] -> ( (i2[t]:tau != 0) ? ((o0seal[t]:tau = o0law[t-1]:tau) && (o0law[t]:tau = o0law[t-1]:tau)) : ( ((o0law[t-1]:tau & i1[t]:tau) != 0) ? ((o0seal[t]:tau = o0seal[t-1]:tau) && (o0law[t]:tau = o0law[t-1]:tau & i1[t]:tau)) : ((o0seal[t]:tau = o0seal[t-1]:tau) && (o0law[t]:tau = o0law[t-1]:tau)) ) )) )\\no3[t]=1 -> o4[t]=1\\n0\\nq\\nq\\n"
	TIMEOUT 120)

# --- GitHub #82: state accumulating N clauses in a :tau constant -------------
# The reporter's reproducer with N=20 clauses in the constant K (their
# numbering, o1..o40 -- lexicographic variable order separates each clause's
# pair, which is what exposed the blowup). One step cost 7.9 s at N=20 on
# fd137e86 and 282 s on c70e41ba: the closed implication check and the tau
# constant's complement both fed a conjunction of variable-disjoint clauses to
# one Boole decomposition (2^N). Now decided per component: ~2.3 s in Release,
# ~42 s in a -O0 Debug build, hence the generous timeout.
add_multiline_repl_test(run_cmd-issue82_accumulated_tau_constant
	"Execution step: 1"
	NO_FAIL_REGEX STDIN "set charvar off\\ni1 : tau := in console\\ni2 : tau := in console\\nrun ( (o0a[0]:tau = { always ((o1[t]=1 -> o2[t]=1) && (o3[t]=1 -> o4[t]=1) && (o5[t]=1 -> o6[t]=1) && (o7[t]=1 -> o8[t]=1) && (o9[t]=1 -> o10[t]=1) && (o11[t]=1 -> o12[t]=1) && (o13[t]=1 -> o14[t]=1) && (o15[t]=1 -> o16[t]=1) && (o17[t]=1 -> o18[t]=1) && (o19[t]=1 -> o20[t]=1) && (o21[t]=1 -> o22[t]=1) && (o23[t]=1 -> o24[t]=1) && (o25[t]=1 -> o26[t]=1) && (o27[t]=1 -> o28[t]=1) && (o29[t]=1 -> o30[t]=1) && (o31[t]=1 -> o32[t]=1) && (o33[t]=1 -> o34[t]=1) && (o35[t]=1 -> o36[t]=1) && (o37[t]=1 -> o38[t]=1) && (o39[t]=1 -> o40[t]=1)) }) && (o0b[0]:tau = { always ((o1[t]=1 -> o2[t]=1) && (o3[t]=1 -> o4[t]=1) && (o5[t]=1 -> o6[t]=1) && (o7[t]=1 -> o8[t]=1) && (o9[t]=1 -> o10[t]=1) && (o11[t]=1 -> o12[t]=1) && (o13[t]=1 -> o14[t]=1) && (o15[t]=1 -> o16[t]=1) && (o17[t]=1 -> o18[t]=1) && (o19[t]=1 -> o20[t]=1) && (o21[t]=1 -> o22[t]=1) && (o23[t]=1 -> o24[t]=1) && (o25[t]=1 -> o26[t]=1) && (o27[t]=1 -> o28[t]=1) && (o29[t]=1 -> o30[t]=1) && (o31[t]=1 -> o32[t]=1) && (o33[t]=1 -> o34[t]=1) && (o35[t]=1 -> o36[t]=1) && (o37[t]=1 -> o38[t]=1) && (o39[t]=1 -> o40[t]=1)) }) && always ([t > 0] -> ( (i2[t]:tau != 0) ? ((o0a[t]:tau = o0b[t-1]:tau) && (o0b[t]:tau = o0b[t-1]:tau)) : ((o0a[t]:tau = o0a[t-1]:tau) && (o0b[t]:tau = o0b[t-1]:tau & i1[t]:tau)) )) )\\no3[t]=1 -> o4[t]=1\\n0\\nq\\nq\\n"
	TIMEOUT 300)

# --- GitHub #107: a ?: controller over a bitvector command --------------------
# The reporter's script: a run with :tau initial conditions whose step spec
# tests a bv[8] command against constants inside nested conditionals and
# assigns a bv[8] result code. The first step closes the spec over the future
# command (universally) and outputs (existentially); the bv guards cannot be
# Boole pivots, were copied into every branch, and the universal block
# distributed the residue: 9.8 s here at defaults, 90 s+ for the reporter,
# and only the split budget kept it bounded. With the bitvector case split
# (the default since this test) the command is eliminated by cells before any
# block forms: 9 ms. The outputs are the ones --block-max-splits 1 gives.
add_raw_repl_test(run_cmd-issue107_bv_command_controller
	"printf 'set charvar off\\n%s\\n(o9[t]=0)\\n0\\nq\\n' 'run ( (o2[0]:tau = { always (o5[t]=1 -> o6[t]=1) }) && (o1[0]:tau = { always (o5[t]=1 -> o6[t]=1) }) && G([t > 0] -> ( (i2[t]:bv[8] = { #x01 }:bv[8]) ? ((o2[t]:tau = o1[t-1]:tau) && (o1[t]:tau = o1[t-1]:tau) && (o3[t]:bv[8] = { #x05 }:bv[8])) : ( (o2[t]:tau = o2[t-1]:tau) && ( (i2[t]:bv[8] = { #x02 }:bv[8]) ? ( ((o2[t-1]:tau & i1[t]:tau) != 0) ? ((o1[t]:tau = o2[t-1]:tau & i1[t]:tau) && (o3[t]:bv[8] = { #x03 }:bv[8])) : ((o1[t]:tau = o1[t-1]:tau) && (o3[t]:bv[8] = { #x08 }:bv[8])) ) : ( ((o1[t-1]:tau & i1[t]:tau) != 0) ? ((o1[t]:tau = o1[t-1]:tau & i1[t]:tau) && (o3[t]:bv[8] = { #x09 }:bv[8])) : ((o1[t]:tau = o1[t-1]:tau) && (o3[t]:bv[8] = { #x08 }:bv[8])) ) ) ) )) )' | ${TAU_RUN} -X"
	"o3\\[0\\] := 0.*o3\\[1\\] := 9"
	FAIL_REGEX "unsat|Error" REQUIRES bv TIMEOUT 120)

# --- sbf multiline value continuation ---------------------------------------
# An incomplete sbf value ("x |") keeps the prompt open (the sbf-parser
# unexpected-end check in awaiting_more_input); the next line completes it.
add_multiline_repl_test(run_cmd-sbf_multiline_value
	"o1\\[0\\] := x \\| y[\r\n]"
	NO_FAIL_REGEX STDIN "run always o1[t]:sbf = i1[t]\\nx |\\ny\\nq\\nq\\n")

# ── MIRROR: F and sometimes are one operator, so both spellings mirror ───────
# The input alternates F and T: the goal is met at step 0, where o1 mirrors
# the F, and the run goes on.
add_repl_test(run_cmd-mirror_01_f_alt
	"i1:tau := in file(\\\"${ALT}\\\"). o1:tau := out console. run 3 steps F (o1[t] = i1[t])."
	"o1\\[0\\] := F.*o1\\[2\\] := " REQUIRES ltlsynt hostfs)
add_repl_test(run_cmd-mirror_02_sometimes_alt
	"i1:tau := in file(\\\"${ALT}\\\"). o1:tau := out console. run 3 steps sometimes (o1[t] = i1[t])."
	"o1\\[0\\] := F.*o1\\[2\\] := " REQUIRES ltlsynt hostfs)
add_repl_test(run_cmd-mirror_03_always_alt
	"i1:tau := in file(\\\"${ALT}\\\"). o1:tau := out console. run 3 steps always o1[t] = i1[t]."
	"o1\\[0\\] := F.*o1\\[1\\] := T.*o1\\[2\\] := F" REQUIRES hostfs)

# ── Initial conditions with a delay chain and `sometimes` ─────────────────────
# o2 repeats o1 one step late from the initial zeros, so o2[1] is 0 and o2
# becomes 1 at a later step.
add_repl_test(run_cmd-delay_chain_initial_conditions_sometimes
	"o1:tau := out console. o2:tau := out console. run 6 steps (always (o1[0] = 0 && o2[0] = 0 && ([t > 0] -> o2[t] = o1[t-1]))) && (sometimes o2[t] = 1)."
	"o1\\[0\\] := F.*o2\\[0\\] := F.*o2\\[1\\] := F.*o2\\[[2-5]\\] := T" REQUIRES ltlsynt)
add_repl_test(run_cmd-delay_chain_initial_conditions_sometimes_bv
	"o1:bv[2] := out console. o2:bv[2] := out console. run 6 steps (always (o1[0]:bv[2] = 0 && o2[0]:bv[2] = 0 && ([t > 0] -> o2[t]:bv[2] = o1[t-1]:bv[2]))) && (sometimes o2[t]:bv[2] = 1)."
	"o1\\[0\\] := 0.*o2\\[0\\] := 0.*o2\\[1\\] := 0.*o2\\[[2-5]\\] := 3" REQUIRES ltlsynt bv)
add_repl_test(run_cmd-initial_value_constant_stream_with_sometimes
	"o1:tau := out console. o2:tau := out console. run 4 steps (always (o1[0] = 0 && ([t > 0] -> o1[t] = o1[t-1]))) && (sometimes o2[t] = 1)."
	"o1\\[0\\] := F.*o1\\[1\\] := F.*o1\\[2\\] := F.*o1\\[3\\] := F" REQUIRES ltlsynt)

# ── A literal normalization drops reads before step 0 ─────────────────────────
# Every statement starts at step 0: at steps 0 and 1 the comparison
# o1[t-2] = o1[t-2] reads before step 0 and gets a truth value of its own,
# which decides the always statement there, so the run is refused, naming
# the read. It gave the always part a two-step warm-up before.
add_repl_test(run_cmd-warm_up_tautology
	"o2:tau := out console. run 3 steps always (o2[t] = 1 && o1[t-2] = o1[t-2])."
	"the reads o1\\[t-2\\][^ ]* at step 0[^\n]* are reads before step 0"
	FAIL_REGEX "Execution step|o2\\[[0-9]+\\] :=|Assertion|Segmentation fault")
add_repl_test(run_cmd-warm_up_tautology_sometimes
	"o2:tau := out console. run 3 steps (always (o2[t] = 1 && o1[t-2] = o1[t-2])) && (sometimes (o2[t-1] = 0))."
	"the reads o1\\[t-2\\][^ ]* at step 0[^\n]* are reads before step 0"
	FAIL_REGEX "Execution step|o2\\[[0-9]+\\] :=|Assertion|Segmentation fault")

# Two outputs take the value of one input: the second commit of the same value
# to the fresh-value ledger is a no-op (recomputing the region did not finish).
add_repl_test(run_cmd-two_outputs_share_an_input_value
	"i1:tau := in file(\\\"${TF}/tau-xyz_disjunction-length_1.in\\\"). o1:tau := out console. o2:tau := out console. run 1 steps (always (i1[t] = o2[t])) && (sometimes (i1[t] = o1[t]))."
	"o1\\[0\\] := .*<:x>.*o2\\[0\\] := .*<:x>" REQUIRES ltlsynt hostfs)
# The values of this run grow with every step, and each step takes longer
# than the one before: only the time limit of the command, not a size of
# the values, may stop the run. Whether it ends at the limit or after its
# ten steps depends on the machine; the solver never gives up on a value.
add_repl_test(run_cmd-growing_values_stop_only_at_the_time_limit
	"set time-limit 10. i1:tau := in file(\\\"${TF}/tau-nonzero_a1_to_a10-length_10.in\\\"). o1:tau := out console. run 10 steps always ([t > 0] -> (o1[t] != o1[t-1] && o1[t] != 0 && o1[t] != 1 && o1[t] != i1[t]))."
	"o1\\[1\\] := " REQUIRES hostfs TIMEOUT 120
	FAIL_REGEX "constant size budget|no solvable alternative|found no solution for the current step|Assert")
# Over inputs pinned to 0 the values of the same run stay small DNFs: each
# complement and conjunction drops its repeated and absorbed disjuncts, and
# the run takes its ten steps.
add_repl_test(run_cmd-values_stay_small_dnfs
	"i1:tau := in file(\\\"${A2J}\\\"). o1:tau := out console. run 10 steps always ([t > 0] -> (o1[t] != o1[t-1] && o1[t] != 0 && o1[t] != 1 && o1[t] != i1[t]))."
	"o1\\[9\\] := " FAIL_REGEX "Error" REQUIRES hostfs)
# No size of the fresh values a run builds stops it.
add_repl_test(run_cmd-fresh_values_do_not_stop_a_run
	"o1:tau := out console. run 3 steps always ([t > 0] -> (o1[t] != o1[t-1] && o1[t] != 0 && o1[t] != 1))."
	"o1\\[2\\] := " FAIL_REGEX "rror|no solvable alternative")
add_repl_test(run_cmd-fresh_values_do_not_stop_a_run_sbf
	"o1:sbf := out console. run 3 steps always ([t > 0] -> (o1[t] != o1[t-1] && o1[t] != 0 && o1[t] != 1))."
	"o1\\[2\\] := " FAIL_REGEX "rror|no solvable alternative")

# a bounded run leaves its session stored: `run N steps` continues it from
# where it stopped, `memory` shows what it keeps, `stop` discards it
add_repl_test(run_cmd-continue_stored_session
	"o1:tau := out console. run 2 steps G (o1[t]:tau = 0). run 2 steps"
	"o1\\[2\\] := F.*o1\\[3\\] := F")
add_repl_test(memory_cmd-during_run
	"o1:tau := out console. run 2 steps G (o1[t]:tau = 0). memory"
	"memory: \\{.*o1\\[1\\]:tau := 0.*1 binding")
add_repl_test(stop_cmd-stops_stored_run
	"o1:tau := out console. run 2 steps G (o1[t]:tau = 0). stop. run"
	"run stopped.*no run to continue" NO_FAIL_REGEX)
add_repl_test(run_cmd-nothing_to_continue "run" "no run to continue" NO_FAIL_REGEX)

# run reports a time constraint that no step satisfies before it starts (GitHub
# #204), and none that its first step does.
add_repl_test(run_cmd-dead_time_constraint_warns
	"o1:sbf := out console. run 3 steps always (([t < 0] -> o1[t] = 1) && ([t >= 1] -> o1[t] = o1[t-1]))."
	"never holds.*\\[t < 0\\].*o1\\[0\\] :=")
add_repl_test(run_cmd-first_step_beside_a_lookback_quiet
	"o1:sbf := out console. run 3 steps always (([t = 0] -> o1[t] = 1) && ([t >= 1] -> o1[t] = o1[t-1]))."
	"o1\\[0\\] := 1.*o1\\[1\\] := 1.*o1\\[2\\] := 1" FAIL_REGEX "never holds")
add_repl_test(run_cmd-fixed_positions_quiet
	"o1:sbf := out console. run 3 steps always ((o1[0] = 1) && ([t >= 1] -> o1[t] = o1[t-1]))."
	"o1\\[0\\] := 1.*o1\\[1\\] := 1.*o1\\[2\\] := 1" FAIL_REGEX "never holds")
# A time constraint is decided on the clock of the run and gives its clause
# no warm-up: a clause that reads no step before t starts at step 0 (README,
# "Lookback initialization"). The safety plan reads a constraint through a
# hidden flag stream that looks one step back, and that lag used to start
# every part of the run one step late, so o1[0] was left free.
add_repl_test(run_cmd-time_constraint_without_lookback
	"run 4 steps always (o1[t]:sbf = 1 && ([t > 2] -> o2[t]:sbf = 1))."
	"o1\\[0\\] := 1.*o1\\[1\\] := 1.*o1\\[2\\] := 1.*o1\\[3\\] := 1.*o2\\[3\\] := 1")
# An input read only behind a constraint is asked from the step the
# constraint holds at: i1 at steps 3 and 4, not before, while o1 is 1 from
# step 0.
add_multiline_repl_test(run_cmd-time_constraint_reads_input_when_guard_holds
	"o1\\[0\\] := 1.*i1\\[3\\] : sbf := .*o2\\[3\\] := 1.*i1\\[4\\] : sbf := .*o2\\[4\\] := 0"
	"run 5 steps G (([t > 2] -> o2[t]:sbf = i1[t]:sbf) && o1[t]:sbf = 1)."
	"1" "0"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|i1\\[[0-2]\\] :")
# A constraint that holds later fixes an output at an earlier step: at step
# 2, [t = 2] asks o1[0] = o1[2] and [t >= 2] asks o1[2] = 1, so o1[0] is 1.
# The part of o2 beside it starts at step 0.
add_repl_test(run_cmd-time_constraint_forces_an_earlier_output
	"run 3 steps G (([t = 2] -> o1[0]:sbf = o1[t]:sbf) && ([t >= 2] -> o1[t]:sbf = 1) && o2[t]:sbf = 1)."
	"o1\\[0\\] := 1.*o2\\[0\\] := 1.*o2\\[1\\] := 1.*o1\\[2\\] := 1.*o2\\[2\\] := 1")
# An uninterpreted constant behind a constraint gets one value for the run
# (sbf's zero), and the clause still starts at step 0.
add_repl_test(run_cmd-time_constraint_without_lookback_reads_constant
	"run 3 steps always (o1[t]:sbf = 1 && ([t > 0] -> o2[t]:sbf = <:c>:sbf))."
	"o1\\[0\\] := 1.*o1\\[1\\] := 1.*o2\\[1\\] := 0.*o1\\[2\\] := 1.*o2\\[2\\] := 0"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN")
# Beside a sometimes clause the run starts at step 0 as well, and the
# witness of the sometimes clause is played.
add_repl_test(run_cmd-time_constraint_beside_sometimes
	"run 3 steps (always o4[t]:sbf = 1) && (always ([t > 0] -> o2[t]:sbf = 1)) && sometimes (o3[t]:sbf = 1)."
	"o3\\[[0-2]\\] := 1"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|o4\\[[0-2]\\] := 0|o2\\[[12]\\] := 0"
	REQUIRES ltlsynt)
# Every statement starts at step 0, also beside a read back: `[t >= 1]`
# fails at step 0, so the first run is unsat. In the other two, G asks
# o1[0] = 0 against o1[0] = 1 at step 0, whatever o2[t-1] reads there: the
# rule is unsatisfiable on every reading.
add_multiline_repl_test(run_cmd-time_constraint_starts_with_its_clause
	"Tau specification is unsat"
	STDIN "run 3 steps G ([t>=1] && o1[t-1]:bv[1] = 0).\\nq\\nq\\n"
	FAIL_REGEX "o1\\[[0-9]+\\] :=|not executable|Error")
add_multiline_repl_test(run_cmd-fixed_step_in_the_warm_up_of_its_clause
	"Tau specification is unsat"
	STDIN "run 2 steps G (([t<5] -> o1[t]:bv[1] = 0) && o1[0]:bv[1] = 1 && o2[t-1]:bv[1] = 0).\\nq\\nq\\n"
	FAIL_REGEX "o[12]\\[[0-9]+\\] :=|not executable|Assertion|Segmentation fault")
add_multiline_repl_test(run_cmd-fixed_step_beside_a_later_start
	"Tau specification is unsat"
	STDIN "run 2 steps G (o1[0]:bv[1] = 1 && o1[t]:bv[1] = 0 && o2[t-1]:bv[1] = 0).\\nq\\nq\\n"
	FAIL_REGEX "o[12]\\[[0-9]+\\] :=|not executable|Assertion|Segmentation fault")

# `run 1 steps <spec>` takes 1 as the step count, not as part of the spec
# over the variables s, t, e, p; a bare `run 1 steps` continues the run.
add_multiline_repl_test(run_cmd-one_step_count
	"o1\\[0\\] := 5.*o1\\[1\\] := 7"
	FAIL_REGEX "free variable|no run to continue"
	STDIN "run 1 steps G o1[t]:bv[8] = i1[t]:bv[8]\\n5\\nrun 1 steps\\n7\\nq\\n")
add_multiline_repl_test(run_cmd-one_step_count_singular
	"o1\\[0\\] := 5"
	FAIL_REGEX "free variable"
	STDIN "run 1 step G o1[t]:bv[8] = i1[t]:bv[8]\\n5\\nq\\n")
# A free variable is refused with its reason as a message, not a metric.
add_repl_test(run_cmd-free_variable_reason_is_a_message
	"run G (o1[t]:bv[8] = x:bv[8])"
	"x is a free variable\\. A specification cannot have one: write <:x>"
	FAIL_REGEX "free: +0" REQUIRES bv)

# `run 0 steps` runs no step, and a bare `run` then starts the session
add_repl_test(run_cmd-0_steps_runs_no_step
	"run 0 steps always o1[t]:bv[8] = 1. memory" "" FAIL_REGEX "Execution step" NO_TRACE)
add_repl_test(run_cmd-0_steps_then_1_step
	"run 0 steps always o2[t]:bv[8] = 1. run 1 steps" "o2\\[0\\] := 255" NO_TRACE)

# A run that pauses after each step with auto continue off prints no error:
# the default fail regex fails the case on any red line.
add_repl_test(run_cmd-pause_prints_no_error
	"run 3 steps G(o1[t] = 1)." "o1\\[2\\] := T")

# A console prompt enters the step again; a file stream of the same step
# keeps its row. The first row was skipped: o1[0] was 2.
add_raw_repl_test(run_cmd-file_row_kept_across_console_prompt
	"printf '1\\n2\\n3\\n' > run_cmd_rows.txt && printf 'i1 : bv[8] := in file(\"run_cmd_rows.txt\").\\ni2 : bv[8] := in console.\\no1 : bv[8] := out console.\\no2 : bv[8] := out console.\\nrun 2 steps always ((o1[t] = i1[t]) && (o2[t] = i2[t]))\\n7\\n8\\nquit\\n' | ${TAU_RUN} -X; rm -f run_cmd_rows.txt"
	"o1\\[0\\] := \\{ 1 \\}[^0-9].*o2\\[0\\] := 7[^0-9].*o1\\[1\\] := 2[^0-9].*o2\\[1\\] := 8[^0-9]"
	FAIL_REGEX "stream has ended" REQUIRES hostfs bv)

# A step keeps the report of each path and probe it rejected on its way to
# its values, but none of their messages reaches the user: they go to the
# debug log. With preprocessing each step of this bitvector run rejects
# paths whose solver answers "No solution found". The run prints its
# outputs and nothing of those, with the benchmarks off (warnings go to
# stderr). The relation of two
# consecutive steps is written forward, o1[t+1] from o1[t], and holds from
# step 0 on. Written back, as [t > 0] -> ... o1[t] from o1[t-1], it holds
# from the same step and the run takes no other values, but each step
# eliminates the quantifier beside the flag of the time constraint: a
# Devel build took 270 s for one step over bv[3] and over 600 s over bv[4],
# the forward form 8 s for three steps.
# o1 is 0 at every step: 8 * 2 is 0. Where 0 is not allowed, it is 2: 1 is odd.
add_repl_test(run_cmd-rejected_candidates_print_nothing
	"run 3 steps G(ex y:bv[4] o1[t+1]:bv[4] = y * { 2 }:bv[4] && y > o1[t]:bv[4])"
	"o1\\[0\\] := 0[\r\n].*o1\\[1\\] := 0[\r\n].*o1\\[2\\] := 0[\r\n]"
	FLAGS --preprocessing true --benchmarks false NO_TRACE
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|No solution found" REQUIRES bv)
add_repl_test(run_cmd-rejected_values_print_nothing
	"run 3 steps G(ex y:bv[4] o1[t+1]:bv[4] = y * { 2 }:bv[4] && y > o1[t]:bv[4] && o1[t+1]:bv[4] != 0)"
	"o1\\[0\\] := 0[\r\n].*o1\\[1\\] := 2[\r\n].*o1\\[2\\] := 2[\r\n]"
	FLAGS --preprocessing true --benchmarks false NO_TRACE
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|No solution found" REQUIRES bv)
# After the update o1 != 0 the run copies i2 where it is not 0, and plays 1, the first
# number left, where it is, as at step 1. That is one formula: the step has no
# alternative to reject, and the step report of the benchmarks names none either.
foreach(_benchmarks true false)
	add_multiline_repl_test(run_cmd-rejected_alternative_in_benchmarks_${_benchmarks}
		"o1\\[0\\] := \\{ 1 \\}\n.*o1\\[1\\] := \\{ 1 \\}\n" FLAGS --benchmarks ${_benchmarks}
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|No solution found|did not solve"
		STDIN "run 2 steps G(u[t] = i1[t]) && G(o1[t]:bv[2] = i2[t]:bv[2])\\nG(o1[t]:bv[2] != 0)\\n{1}\\nF\\n0\\nq\\nq\\n"
		REQUIRES bv)
endforeach()

# A finite decision: x + c takes every value of bv[4] as x does, so the
# clause fails for some x whatever c is. (fex x (x + c)) = 0, the join of the
# same values, is false for every c alike; normalization leaves that form
# undecided, so no case pins its answer.
add_repl_test(run_cmd-clause_refuted_over_every_bv_value_is_unsat
	"run 1 step always (all x (x + o1[t]:bv[4]) = 0)"
	"Tau specification is unsat"
	NO_TRACE FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN|could not be decided" REQUIRES bv)
# A run whose only clause stops at the time budget the user set for a
# bitvector question (bv-solve-timeout) is not refuted: the answer is that
# limit, and no line says UNKNOWN.
add_repl_test(run_cmd-clause_stopped_at_the_bv_time_budget_is_not_unsat
	"run 1 step always ([t > 0] -> (((o2[t]:bv[32] * o2[t]:bv[32]) <= o1[t-1]:bv[32]) && ((o1[t]:bv[32] + o2[t]:bv[32]) < (o1[t-1]:bv[32] + o2[t-1]:bv[32]))))"
	"bitvector time limit reached [(]bv-solve-timeout, 3 s[)]"
	FLAGS --bv-solve-timeout 3 NO_TRACE
	FAIL_REGEX "unsat|unrealizable|:= |UNKNOWN" TIMEOUT 120 REQUIRES bv)
# Whether every input has two factors above 1000 is a question of products
# the solver does not decide in the 2 seconds the user set: the run stops
# before its first step and answers with that limit. It said UNKNOWN twice,
# for the implication the missing answer left undecided and for the limit.
# The next command is decided anew.
if(NOT EMSCRIPTEN)
	set(_product_limit "bitvector time limit reached [(]bv-solve-timeout, 2 s[)]")
	set(_next_output "o3\\[0\\] := 19[\r\n]")
	add_repl_test(run_cmd-product_setup_reports_bv_limit_and_recovers
		"run 3 steps G ((o1[t]:bv[32] * o2[t]:bv[32] = i1[t]:bv[32]) && (o1[t]:bv[32] > {1000}:bv[32]) && (o2[t]:bv[32] > {1000}:bv[32])). run 1 step G (o3[t]:bv[32] = {19}:bv[32])."
		"${_product_limit}.*${_next_output}|${_next_output}.*${_product_limit}"
		FLAGS --bv-widening false --bv-solve-timeout 2 --color false --benchmarks false NO_TRACE
		FAIL_REGEX "UNKNOWN|[Uu]ninterpreted[- ]constant|unsat|unrealizable|o[12]\\[0\\] :=" TIMEOUT 120 REQUIRES bv)
endif()
# A part that refutes the clause (the input may be 1) decides it whatever the
# order of the parts, which the names of the streams decide: the run is unsat, and
# no line says that something was not decided.
add_repl_test(run_cmd-refuting_part_after_an_undecided_part_is_unsat
	"run 1 step G ((fex x (x + o1[t]:bv[4])) = 0 && i1[t]:sbf = 0)"
	"Tau specification is unsat"
	NO_TRACE FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN|could not be decided|gave up" REQUIRES bv sbf)
add_repl_test(run_cmd-refuting_part_before_an_undecided_part_is_unsat
	"run 1 step G ((fex x (x + o1[t]:bv[4])) = 0 && i2[t]:sbf = 0)"
	"Tau specification is unsat"
	NO_TRACE FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|UNKNOWN|could not be decided|gave up" REQUIRES bv sbf)
# A refuted clause still makes the run unsat (a control), with no give-up
# beside it.
add_repl_test(run_cmd-refuted_clause_is_unsat
	"run 3 steps G (([t > 0] -> o1[t]:sbf != o1[t-1]:sbf) && o1[t]:sbf = i1[t]:sbf)"
	"Tau specification is unsat" NO_TRACE
	FAIL_REGEX "UNKNOWN|could not be decided|gave up" REQUIRES sbf ltlsynt)
# An undecided disjunct beside a refuted one leaves the spec undecided, in
# either order: the answer is the time budget the user set for a bitvector
# question, which stopped it. The spec reads no input, so the safety pipeline
# decides each disjunct alone. Every statement starts at step 0, and a
# disjunction beside a read back is not started there yet: each disjunct is
# written in its forward form, read from step 0 as the read back was from
# step 1.
set(_run_cmd_undecided "(always (((o2[t+1]:bv[32] * o2[t+1]:bv[32]) <= o1[t]:bv[32]) && ((o1[t+1]:bv[32] + o2[t+1]:bv[32]) < (o1[t]:bv[32] + o2[t]:bv[32]))))")
set(_run_cmd_refuted "(always (o3[t+1]:bv[8] = {0}:bv[8] && o3[t+1]:bv[8] != o3[t]:bv[8]))")
add_repl_test(run_cmd-undecided_disjunct_before_a_refuted_one_is_not_unsat
	"run 1 step ${_run_cmd_undecided} || ${_run_cmd_refuted}"
	"bitvector time limit reached [(]bv-solve-timeout, 3 s[)]"
	FLAGS --bv-solve-timeout 3 NO_TRACE
	FAIL_REGEX "specification is unsat|:= |UNKNOWN" TIMEOUT 120 REQUIRES bv)
add_repl_test(run_cmd-undecided_disjunct_after_a_refuted_one_is_not_unsat
	"run 1 step ${_run_cmd_refuted} || ${_run_cmd_undecided}"
	"bitvector time limit reached [(]bv-solve-timeout, 3 s[)]"
	FLAGS --bv-solve-timeout 3 NO_TRACE
	FAIL_REGEX "specification is unsat|:= |UNKNOWN" TIMEOUT 120 REQUIRES bv)
# The system owns the tester of a past operator whose operand reads the
# future of an input, so it would have to predict the input: a game it loses
# proves nothing. Writing 1 at every step keeps the first disjunct. It said
# "it is unrealizable". The formula reads the operator negated, so the
# system's tester need only stay at or above it (append_tester_constraints)
# and predicts nothing: `run` plays o2 = 1. With i2 = 1 the step reads i3 as well.
add_multiline_repl_test(run_cmd-lost_game_predicting_an_input_is_not_unrealizable
	"o2\\[0\\] := 1"
	STDIN "run 1 step G((o2[t]:bv[1] = 1) || !((i3[t]:bv[1] = 1) S ((i2[t]:bv[1] = 1) && F(i3[t]:bv[1] = 1)))).\\n1\\n0\\nq\\n"
	FAIL_REGEX "unrealizable|unsat|not executable|o2\\[0\\] := 0" REQUIRES ltlsynt bv)

# A part is solved once a step, with no alternatives before it: what the step leaves to o1 is
# read once, and its first value is taken.
add_repl_test(run_cmd-one_solve_per_part
	"set benchmarks true. run 1 step G ((o1[t]:bv[16] * {3}:bv[16] = {6}:bv[16]))"
	"o1\\[0\\] := 2[\r\n].*produce_step_solution:[^\r\n]*[\r\n]+([ \t]+(anti_prenex|normalization (walks|hits)):[^\r\n]*[\r\n]+)+$"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|select_alternatives")

# An 8-bit output held 3 modulo 7 that rises every step has 37 values to rise
# through, one whose quotient by 3 rises has 86: neither has an infinite run,
# so the specification is unsat. Its fixpoint checks nest one quantifier per
# step over a remainder or a quotient; the bits of the values decide them in
# milliseconds, where cvc5's quantifier instantiation took minutes a step.
# (an argument, not stdin: the stdin of a case is a printf format, where a
# % starts a conversion)
add_repl_test(run_cmd-bv_rising_remainder_unsat
	"run 4 steps G([t > 0] -> (o1[t]:bv[8] % {7}:bv[8] = {3}:bv[8] && o1[t]:bv[8] > o1[t-1]:bv[8]))."
	"Tau specification is unsat" NO_TRACE
	FAIL_REGEX "UNKNOWN|:= |time limit|Error" TIMEOUT 120 REQUIRES bv)
# The quotient's 86 values take about three minutes to rule out.
add_repl_test(run_cmd-bv_rising_quotient_unsat
	"run 4 steps G([t > 0] -> (o1[t]:bv[8] / {3}:bv[8] > o1[t-1]:bv[8] / {3}:bv[8]))."
	"Tau specification is unsat" NO_TRACE
	FAIL_REGEX "UNKNOWN|:= |time limit|Error" TIMEOUT 300 REQUIRES bv)

# A rule that reads the step before is played without a hidden stream, alone and
# beside another one: the step shows the outputs and nothing else.

add_repl_test(run_cmd-two_parts_that_read_back_show_no_flag
	"run 3 steps (always ([t > 0] -> o1[t]:sbf = o1[t-1]:sbf)) && (always ([t > 0] -> o2[t]:sbf = o2[t-1]:sbf))"
	"o1\\[2\\] := 0[\r\n]+o2\\[2\\] := 0"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|_[a-z][0-9]*\\[")
add_repl_test(run_cmd-one_part_that_reads_back_shows_no_flag
	"run 3 steps always ([t > 0] -> o1[t]:sbf = o1[t-1]:sbf)"
	"Execution step: 2.*o1\\[2\\] := 0"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|_[a-z][0-9]*\\[")

# A part that an update revised is solved once a step too: it is one formula, whose
# old rule holds at some steps and whose new one at others. i3 is new to the run, so
# its read is starred: the comparison is true where i3 has no step, and o1 = i2 plays
# on at steps 2 and 3. From step 4 on o1 is i3 two steps back, and i2 is not read.
add_multiline_repl_test(run_cmd-one_solve_per_part_with_alternatives
	"u\\[1\\] *:= always [^\n]*i3\\[t-2\\]:sbf.*Updated specification.*o1\\[2\\] := 0\n.*o1\\[3\\] := 1\n.*Execution step: 4.*o1\\[4\\] := 1\n.*produce_step_solution"
	STDIN "set benchmarks true\nrun 5 steps always (u[t] = i1[t] && o1[t]:sbf = i2[t]:sbf).\nF.\n1\nalways o1[t]:sbf = i3[t-2*]:sbf.\n1\nF.\n0\n1\nF.\n1\n0\nF.\n0\nq\n"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|select_alternatives|no alternative of the specification part|solution_with_max_update:[^\r\n]*([\r\n]+[ \t]+[^\r\n]*)*[\r\n]+[ \t]+solution_with_max_update" REQUIRES sbf)

# o2 is i3 & i2, whatever the rule for o3 makes of i2: with both inputs 1 it is
# 1, and o3 = 1 + 1 is 0.
add_multiline_repl_test(run_cmd-two_rules_share_an_input
	"o2\\[0\\] := 1.*o3\\[0\\] := 0.*o2\\[1\\] := 0.*o3\\[1\\] := 1"
	STDIN "run 2 steps always (o2[t]:bv[1] = i3[t]:bv[1] & i2[t]:bv[1] && o3[t]:bv[1] = i2[t]:bv[1] + o2[t]:bv[1])\n1\n1\n1\n0\nq\n"
	REQUIRES bv)

# An input of type tau typed as 1 is the value T, and prints back as 1. Two rules
# that need its complement beside a xor had no outputs for it, and had them for T.
function(typed_one_test name inputs regex)
	add_multiline_repl_test(run_cmd-${name} "${regex}"
		STDIN "run 1 steps (G (o2[t]:tau = (o3[t]:tau ^ i1[t]:tau) && o2[t]:tau' = i2[t]:tau)) && (G F o5[t]:bv[1] = 1)\n${inputs}\nq\n"
		FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|no outputs in its move"
		REQUIRES ltlsynt bv)
endfunction()
typed_one_test(typed_one_twice "1\n1" "o2\\[0\\] := (0|F).*o3\\[0\\] := (1|T)")
typed_one_test(typed_one_beside_t "1\nT" "o2\\[0\\] := (0|F).*o3\\[0\\] := (1|T)")
typed_one_test(typed_zero_beside_t "T\n0" "o2\\[0\\] := (1|T).*o3\\[0\\] := (0|F)")
typed_one_test(typed_t_twice "T\nT" "o2\\[0\\] := (0|F).*o3\\[0\\] := (1|T)")
add_multiline_repl_test(run_cmd-typed_one_in_a_rule_with_memory
	"o2\\[2\\] := (0|F).*o3\\[2\\] := (1|T)"
	STDIN "run 3 steps (G ([t > 1] -> o3[t]:tau = ((i2[t-2]:tau & o3[t-2]:tau) ^ i2[t-1]:tau))) && (G ([t > 0] -> o2[t]:tau = i2[t-1]:tau')) && (G (i2[t]:tau != 0:tau -> F o5[t]:tau = 1:tau)) && o3[0]:tau = 0\n1\n1\n1\nq\n"
	FAIL_REGEX "${TAU_REPL_DEFAULT_FAIL_REGEX}|no outputs in its move"
	REQUIRES ltlsynt bv)
# A value typed at `continue?` is the value of the next read, also the last one when the
# input ends: the toggle o2 opens the read of i1 at steps 2, 4 and 6.
add_multiline_repl_test(run_cmd-value_typed_at_continue_is_the_next_value
	"o1\\[2\\][^\n]*:= 5\n.*o1\\[4\\][^\n]*:= 6\n.*o1\\[6\\][^\n]*:= 7\n"
	STDIN "i1 : bv[8] := in console\\no1 : bv[8] := out console\\nrun (always ([t >= 1] -> (o2[t-1]:bv[1] = 1 ? o1[t] = i1[t] : o1[t] = 0))) && o1[0] = 0 && o2[0] = 0 && (always ([t >= 1] -> o2[t] = o2[t-1]'))\\n5\\n6\\n7\\n"
	REQUIRES bv)
# One that its type refuses is followed by the next one, at the same step.
add_multiline_repl_test(run_cmd-value_typed_at_continue_after_a_refused_one
	"o1\\[2\\][^\n]*:= 6\n.*o1\\[4\\][^\n]*:= 7\n"
	STDIN "i1 : bv[8] := in console\\no1 : bv[8] := out console\\nrun (always ([t >= 1] -> (o2[t-1]:bv[1] = 1 ? o1[t] = i1[t] : o1[t] = 0))) && o1[0] = 0 && o2[0] = 0 && (always ([t >= 1] -> o2[t] = o2[t-1]'))\\nx y z\\n6\\n7\\n"
	NO_FAIL_REGEX REQUIRES bv)

# A run that replaces one on its own line replaces the value that one waits
# for too: the next line is a command, not the value of i1.
add_multiline_repl_test(run_cmd-new_run_drops_the_awaited_input
	"o2\\[1\\] := 0.*%1: T"
	STDIN "run always o1[t]:sbf = i1[t]:sbf. run 2 steps always o2[t]:sbf = 0.\\nsat T\\nq\\n")
# and so does a run that goes on with the waiting one for some steps
add_multiline_repl_test(run_cmd-more_steps_drop_the_question_to_continue
	"o1\\[2\\] := 0.*%1: T"
	STDIN "run always o1[t]:sbf = 0. run 2 steps\\nsat T\\nq\\n")

# A syntax error after a step count is an error of its line, at its place: the
# next line is a command of its own.
add_multiline_repl_test(run_cmd-syntax_error_after_a_step_count
	"Unexpected '=' at 1:32 [(]32[)]: run 3 steps always o1\\[t\\]:sbf = =.*%1: T"
	"run 3 steps always o1[t]:sbf = = 0" "sat T" NO_FAIL_REGEX)
# and a specification that is not finished still waits for its next line
add_multiline_repl_test(run_cmd-step_count_before_an_unfinished_line
	"o1\\[0\\] := 0.*o1\\[1\\] := 0.*%1: T"
	"run 2 steps always (o1[t]:sbf" "= 0)" "sat T")
# whatever its line ends with: a formula in parentheses, a truth value, or an arrow
# behind a call. An answer equal to the one before it keeps its number
add_multiline_repl_test(run_cmd-a_line_that_ends_with_a_formula_in_parentheses
	"%1: T.*%1: T.*%2: F.*%3: T"
	"sat always ((o1[t]:sbf = 0)" "-> (o2[t]:sbf = 0))"
	"sat always (([t > 0] && o1[t]:sbf = 0)" "<-> (o2[t]:sbf = 0))"
	"sat (T" "&& F)" "sat T")
add_multiline_repl_test(run_cmd-a_line_that_ends_with_an_arrow_behind_a_call
	"%1: T.*%1: T.*%1: T"
	"p(x:sbf) := x = 0" "sat always (p(o1[t]:sbf) <->" "p(o2[t]:sbf))"
	"sat always (p(o1[t]:sbf) <-" "p(o2[t]:sbf))" "sat T")
