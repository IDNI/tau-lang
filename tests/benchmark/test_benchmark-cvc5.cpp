// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN

#include "../quiet_doctest.h"

#include <cvc5/cvc5.h>

namespace testing = doctest;

using namespace cvc5;

// cvc5 >= 1.2 deprecated the Solver-based term factory (Solver::mkTerm and
// friends) in favour of TermManager, and deprecated the default Solver ctor.
// Follow the production idiom (src/backends/cvc5/cvc5.h's `cvc5_term_manager` +
// `cvc5::Solver solver(cvc5_term_manager)`, mirrored in
// src/backends/cvc5/tests/test_cvc5.cpp): one term manager, every mk* call
// through it.
static TermManager bench_term_manager;

TEST_SUITE("sample cvc5 programs") {

	struct test_parameters {
		size_t loopback;
		size_t n_inputs;
		size_t n_outputs;
		Solver solver;
		std::vector<Kind> bitvector_ops;
		std::vector<Kind> logical_ops;
		std::vector<Kind> comparators;
		size_t bitvector_size;
		size_t literal_depth;
		size_t clauses_depth;
	};

	Term mkBitvectorFormula(test_parameters& params, std::vector<Term> vars, size_t depth = 0) {
		// if depth equals zero, return a comparator of bitvectors
		if (depth == 0) {
			// choose a random comparator from the comparators
			Kind op = params.comparators[static_cast<size_t>(rand()) % params.comparators.size()];
			auto left = mkBitvectorFormula(params, vars, depth + 1);
			auto right = mkBitvectorFormula(params, vars, depth + 1);
			return bench_term_manager.mkTerm(op, {left, right});
		}
		// if depth == params.literal_depth, choose a random variable or a literal
		if (depth == params.literal_depth) {
			if (rand() % 2 == 0) {
				// choose a variable from vars
				return vars[static_cast<size_t>(rand()) % vars.size()];
			} else {
				// choose a literal
				return bench_term_manager.mkBitVector(static_cast<uint32_t>(params.bitvector_size), static_cast<uint64_t>(rand()) % (uint64_t{1} << params.bitvector_size));
			}
		}
		// otherwise, choose a random operation from the bitvector_ops
		Kind op = params.bitvector_ops[static_cast<size_t>(rand()) % params.bitvector_ops.size()];
		if (op == Kind::BITVECTOR_NOT) {
			return bench_term_manager.mkTerm(op, { mkBitvectorFormula(params, vars, depth + 1) });
		}
		if (op == Kind::BITVECTOR_SHL) {
			// for shift operations, we need a second argument
			auto left = mkBitvectorFormula(params, vars, depth + 1);
			auto right = bench_term_manager.mkBitVector(static_cast<uint32_t>(params.bitvector_size), static_cast<uint64_t>(rand()) % (uint64_t{1} << params.bitvector_size));
			return bench_term_manager.mkTerm(op, {left, right});
		}
		auto left = mkBitvectorFormula(params, vars, depth + 1);
		auto right = mkBitvectorFormula(params, vars, depth + 1);
		return bench_term_manager.mkTerm(op, {left, right});
	}

	Term mkQuantifiedFreeFormula(test_parameters& params, std::vector<Term> vars, size_t clauses_depth = 0) {
		// if clause_depth == params.clauses_depth, choose a random var from the vector of vars
		if (clauses_depth == params.clauses_depth) {
			return mkBitvectorFormula(params, vars);
		}
		// otherwise, choose a random operation from the logical_ops
		Kind op = params.logical_ops[static_cast<size_t>(rand()) % params.logical_ops.size()];
		if (op == Kind::NOT) {
			return bench_term_manager.mkTerm(op, { mkQuantifiedFreeFormula(params, vars, clauses_depth + 1) });
		}

		auto left = mkQuantifiedFreeFormula(params, vars, clauses_depth + 1);
		auto right = mkQuantifiedFreeFormula(params, vars, clauses_depth + 1);
		return bench_term_manager.mkTerm(op, { left, right });
	}

	Term mkFormula(test_parameters& params) {
		// create a bitvector sort
		Sort bvSort = bench_term_manager.mkBitVectorSort(static_cast<uint32_t>(params.bitvector_size));

		std::vector<std::pair<std::vector<Term>, std::vector<Term>>> ios;
		std::vector<Term> vars;

		for (size_t t = 0; t <= params.loopback; ++t) {
			std::vector<Term> is_t;
			for (size_t i = 1; i <= params.n_inputs; ++i) {
				auto i_t = bench_term_manager.mkVar(bvSort, "i_" + std::to_string(i) + "_" + std::to_string(t));
				is_t.emplace_back(i_t);
				vars.emplace_back(i_t);
			}
			std::vector<Term> os_t;
			for (size_t j = 1; j <= params.n_outputs; ++j) {
				auto o_t = bench_term_manager.mkVar(bvSort, "o_" + std::to_string(j) + "_" + std::to_string(t));
				os_t.emplace_back(o_t);
				vars.emplace_back(o_t);
			}
			ios.emplace_back(is_t, os_t);
		}

		auto qf_fml = mkQuantifiedFreeFormula(params, vars);

		auto fml = qf_fml;
		for (size_t i = params.loopback + 1; i-- > 0;) {
			fml = bench_term_manager.mkTerm(
				Kind::FORALL, {
					bench_term_manager.mkTerm(Kind::VARIABLE_LIST, ios[i].first /* inputs */),
					bench_term_manager.mkTerm(Kind::EXISTS, {
						bench_term_manager.mkTerm(Kind::VARIABLE_LIST, ios[i].second /* outputs */),
						fml
					})
				});
		}

		return bench_term_manager.mkTerm(Kind::NOT, {fml});
	}

	TEST_CASE("initialize random seed") {
		// This test is just to ensure that the random seed is initialized correctly.
		srand(static_cast<unsigned int>(time(nullptr)));
		CHECK(true);
	}

	TEST_CASE("bitvector sample 1") {
		test_parameters params = {
			.loopback = 0, // TODO (HIGH) check non zero loopback
			.n_inputs = 2,
			.n_outputs = 2,
			.solver = Solver(bench_term_manager),
			.bitvector_ops = {Kind::BITVECTOR_ADD, Kind::BITVECTOR_SUB, Kind::BITVECTOR_AND, Kind::BITVECTOR_OR, Kind::BITVECTOR_XOR},
			.logical_ops = {Kind::AND, Kind::OR, Kind::NOT},
			.comparators = {Kind::EQUAL, Kind::DISTINCT},
			.bitvector_size = 16,
			.literal_depth = 4,
			.clauses_depth = 4
		};

		// configuring solver
		params.solver.setOption("produce-models", "false");
		params.solver.setOption("produce-unsat-cores", "false");
		params.solver.setLogic("BV");

		Term fml = mkFormula(params);
		std::cout << "formula: " << fml << std::endl;
		// create a std::thread to run the checkSat method

		// and assert the formula

		params.solver.assertFormula(fml);
		Result r1 = params.solver.checkSat();

		std::cout << "result: " << r1 << std::endl;
		CHECK(true);
	}
}
