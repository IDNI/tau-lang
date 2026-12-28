// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md
#pragma once

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "testing"

template <NodeType node>
bool check_solution(tref eq, const solution<node>& sol) {
	using tau = tree<node>;
	DBG(TAU_LOG_TRACE << "check_solution/sol:\n" << dump_to_str(sol);)
	tref substitution = rewriter::replace<node>(eq, sol);
	auto normalized = normalizer<node>(substitution);
	if (!normalized.has_value()) return false;
	tref check = normalized.value();
#ifdef DEBUG
	std::cout << "check_solution/equation: " << TAU_DUMP_TO_STR(eq) << "\n";
	std::cout << "check_solution/substitution: " << TAU_DUMP_TO_STR(substitution) << "\n";
	std::cout << "check_solution/check: " << TAU_DUMP_TO_STR(check) << "\n";
#endif
	// A solved value may still carry free uconsts (bare witnesses);
	// equals_T() alone can't see past them, so existentially close what's
	// left before deciding, exactly as is_non_temp_nso_satisfiable does.
	if (tau::get(check).equals_T()) return true;
	auto sat = is_non_temp_nso_satisfiable<node>(check);
	return sat.has_value() && sat.value();
}

inline bool test_find_solution(const char* src) {
	tref equation = get_nso_rr<node_t>(tau::get(src).value_or(nullptr)).value().main->get();
	equation = norm_all_equations<node_t>(equation);
	equation = apply_all_xor_def<node_t>(equation);
	auto solution = find_solution<node_t>(equation);
	return solution.has_value() && solution.value().has_value()
		&& check_solution<node_t>(equation, solution.value().value());
}

// Builds the inequality_system the same way solve_general_system does:
// normalized to bf_neq_0 form, a clause reduced to T dropped, one reduced
// to F fails the system outright (nullopt).
inline std::optional<inequality_system<node_t>> build_inequality_system(
		const std::vector<std::string>& inequalities) {
	inequality_system<node_t> system;
	for (const auto& ineq : inequalities) {
		tref eq = get_nso_rr<node_t>(tau::get(ineq).value_or(nullptr)).value().main->get();
		eq = norm_all_equations<node_t>(eq);
		eq = apply_all_xor_def<node_t>(eq);
		if (tau::get(eq).equals_F()) return {};
		if (tau::get(eq).equals_T()) continue;
		system.insert(eq);
	}
	return system;
}

inline bool test_solve_inequality_system(
		const std::vector<std::string>& inequalities, tref splitter_one) {
	auto built = build_inequality_system(inequalities);
	if (!built.has_value()) return false;
	const inequality_system<node_t>& system = built.value();
	solver_options options = {
		.splitter_one = splitter_one,
		.mode = solver_mode::general,
		.type_id = system.empty() ? 0 : find_ba_type<node_t>(*system.begin())
	};
	auto solution_r = solve_inequality_system<node_t>(system, options);
	if (!solution_r.has_value() || !solution_r.value().has_value())
		return false;
	auto solution = std::move(solution_r).value();
	bool check = true;
	for (tref equation : system)
		check = check && check_solution<node_t>(equation, solution.value());
	return check;
}

inline bool test_solve_system(
		const std::string& equality,
		const std::vector<std::string>& inequalities,
		tref splitter_one) {
	equation_system<node_t> system;
	if (!equality.empty())
		system.first = get_nso_rr<node_t>(
			tau::get(equality).value_or(nullptr)).value().main->get();
	for (const auto& ineq : inequalities)
		system.second.insert(get_nso_rr<node_t>(
			tau::get(ineq).value_or(nullptr)).value().main->get());
	solver_options options = {
		.splitter_one = splitter_one,
		.mode = solver_mode::general,
		.type_id = find_ba_type<node_t>(system.first
			? *system.first : *system.second.begin())
	};
	auto solution_r = solve_system<node_t>(system, options);
	if (!solution_r.has_value() || !solution_r.value().has_value())
		return false;
	auto solution = std::move(solution_r).value();
	auto copy = solution.value();
	bool check = system.first
		? check_solution<node_t>(system.first.value(), copy) : false;
	for (const auto& equation : system.second) {
		auto copy2 = solution.value();
		check = check && check_solution<node_t>(equation, copy2);
	}
	return check;
}

template <NodeType N = node_t>
inline result<solution<N>> test_solve_result(const std::string& system,
	const solver_options& options)
{
	tref form = get_nso_rr<N>(tree<N>::get(system).value_or(nullptr))
		.value().main->get();
	return solve<N>(form, options);
}

template <NodeType N = node_t>
inline solver_options test_solve_options(tref type, solver_mode mode) {
	return { .splitter_one = N::ba::splitter_one(type), .mode = mode };
}

// Whether solve finds a solution of system and the solution checks.
template <NodeType N = node_t>
inline bool test_solve(const std::string& system, const solver_options& options) {
	auto solution = test_solve_result<N>(system, options);
	if (!solution.has_value()) return false;
	tref form = get_nso_rr<N>(tree<N>::get(system).value_or(nullptr))
		.value().main->get();
	return check_solution<N>(form, solution.value());
}

// Whether solve reports that system has no solution: code::unsat and no
// other error, so a solver failure does not read as "no solution".
template <NodeType N = node_t>
inline bool test_no_solution(const std::string& system,
	const solver_options& options)
{
	auto solution = test_solve_result<N>(system, options);
	return !solution.has_value()
		&& report_fails_only_with(solution.report(), code::unsat);
}

// Whether @p rep says that solutions exist and none is the extreme one of
// @p mode: the message of that answer, not any other error of the solver.
inline bool report_says_no_extreme(const report& rep, solver_mode mode) {
	const std::string_view said = mode == solver_mode::maximum
		? idni::tau_lang::messages::no_maximum_found : idni::tau_lang::messages::no_minimum_found;
	const std::string_view product = mode == solver_mode::maximum
		? "Solutions exist, but there is no greatest solution"
		: "Solutions exist, but there is no least solution";
	for (const auto& n : rep.nodes()) {
		if (!diag::is_error(n.tag)) continue;
		const auto& message = rep.str(n.key);
		if (message.starts_with(said) || message.starts_with(product))
			return true;
	}
	return false;
}

// Whether solve reports solutions with no extreme one among them: that is a
// code::solver_error with the message of that answer. The code::unsat of a
// system without solutions is none, and neither is an UNKNOWN, which carries
// the same code.
template <NodeType N = node_t>
inline bool test_no_extreme(const std::string& system,
	const solver_options& options)
{
	auto solution = test_solve_result<N>(system, options);
	return !solution.has_value()
		&& report_fails_only_with(solution.report(), code::solver_error)
		&& report_says_no_extreme(solution.report(), options.mode);
}

template <NodeType N = node_t>
inline bool test_solve(const std::string& system, tref type) {
	return test_solve<N>(system, test_solve_options<N>(type, solver_mode::general));
}

template <NodeType N = node_t>
inline bool test_solve_min(const std::string& system, tref type) {
	return test_solve<N>(system, test_solve_options<N>(type, solver_mode::minimum));
}

template <NodeType N = node_t>
inline bool test_solve_max(const std::string& system, tref type) {
	return test_solve<N>(system, test_solve_options<N>(type, solver_mode::maximum));
}

template <NodeType N = node_t>
inline bool test_no_solution(const std::string& system, tref type) {
	return test_no_solution<N>(system,
		test_solve_options<N>(type, solver_mode::general));
}

template <NodeType N = node_t>
inline bool test_no_extreme_min(const std::string& system, tref type) {
	return test_no_extreme<N>(system,
		test_solve_options<N>(type, solver_mode::minimum));
}

template <NodeType N = node_t>
inline bool test_no_extreme_max(const std::string& system, tref type) {
	return test_no_extreme<N>(system,
		test_solve_options<N>(type, solver_mode::maximum));
}
