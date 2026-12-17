// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "bv_ba_simplification"

namespace idni::tau_lang {

using namespace cvc5;
using namespace idni;

// Translation results per cvc5 term (nullptr included: a term that declines
// declines every time). cvc5 terms are hash-consed DAGs and simplification
// shares subterms freely, so a plain tree walk visits a subterm once per path
// to it, exponentially many times in the depth of the sharing.
using cvc5_tau_memo = std::unordered_map<cvc5::Term, tref>;

template<NodeType node>
static tref cvc5_tree_to_tau_tree_node(const bv& n,
	const std::map<std::string, tref>& var_map, cvc5_tau_memo& memo);

// The result depends only on the term (and the fixed var_map), so a subterm
// reached again is not translated again; the tau trees are hash-consed, so
// the reused tref is the very node a second translation would build.
template<NodeType node>
static tref cvc5_tree_to_tau_tree_memo(const bv& n,
	const std::map<std::string, tref>& var_map, cvc5_tau_memo& memo) {
	if (auto it = memo.find(n); it != memo.end()) return it->second;
	tref res = cvc5_tree_to_tau_tree_node<node>(n, var_map, memo);
	memo.emplace(n, res);
	return res;
}

template<NodeType node>
static tref cvc5_tree_to_tau_tree_node(const bv& n,
	const std::map<std::string, tref>& var_map, cvc5_tau_memo& memo) {
#undef rec
#define rec(x) (cvc5_tree_to_tau_tree_memo<node>(x, var_map, memo)) // ease recursive calls
	using tau = tree<node>;

	auto from_collection = [&var_map, &memo](const bv& t, const auto& f) -> tref {
		tref res = rec(t[0]);
		if (res == nullptr) return nullptr; // Unable to transform to tau (returning null)

		for (size_t i = 1; i < t.getNumChildren(); ++i) {
			auto temp = rec(t[i]);
			if (temp == nullptr) return nullptr; // Unable to transform to tau (returning null)
			res = f(res, temp);
		}
		return res;
	};

	auto get_var = [&](const cvc5::Term& v) -> tref {
		std::string cvc5_var = v.toString();
		// remove leading and trailing `|` delimiters added by CVC5
		if (cvc5_var.front() == '|') cvc5_var.erase(0, 1);
		if (cvc5_var.back() == '|') cvc5_var.pop_back();
		size_t bv_size = v.getSort().getBitVectorSize();
		// return the original tau node (bf-wrapped) if it was registered in the var_map
		if (auto it = var_map.find(cvc5_var); it != var_map.end())
			return tau::get_typed(tau::bf, it->second,
				get_ba_type_id<node>(bv_type<node>(bv_size)));
		auto result = build_bf_variable<node>(cvc5_var, get_ba_type_id<node>(bv_type<node>(bv_size)));
		return result;
	};

	switch (n.getKind()) {
		case Kind::AND: return from_collection(n, build_wff_and<node>);
		case Kind::OR: return from_collection(n, build_wff_or<node>);
		case Kind::NOT: {
			auto fml = rec(n[0]);
			return fml != nullptr ? build_wff_neg<node>(fml) : nullptr; // Unable to transform to tau (returning null)
		}
		case Kind::EXISTS: {
			auto var_list = rec(n[0]);
			auto body = rec(n[1]);
			return (var_list != nullptr && body != nullptr) ? build_wff_ex<node>(var_list, body) : nullptr; // Unable to transform to tau (returning null)
		}
		case Kind::FORALL: {
			auto var_list = rec(n[0]);
			auto body = rec(n[1]);
			return (var_list != nullptr && body != nullptr) ? build_wff_all<node>(var_list, body) : nullptr; // Unable to transform to tau (returning null)
		}
		case Kind::VARIABLE_LIST: {
			// A multi-variable binder list has no single tau variable
			// node to stand for it, so it declines (nullptr).
			if (n.getNumChildren() != 1) return nullptr;
			auto var_list = rec(n[0]);
			return var_list != nullptr ? tau::trim(var_list) : nullptr; // Unable to transform to tau (returning null)
		}
		case Kind::VARIABLE:
			return get_var(n);

		case Kind::CONST_BOOLEAN:
			if (n.getBooleanValue()) return tau::_T();
			else return tau::_F();

		case Kind::EQUAL: {
			// Binary: cvc5's mkTerm turns an n-ary EQUAL into a chain of
			// binary ones.
			auto left = rec(n[0]);
			auto right = rec(n[1]);
			return (left != nullptr && right != nullptr) ? build_bf_eq<node>(left, right) : nullptr; // Unable to transform to tau (returning null)
		}
		case Kind::DISTINCT: {
			// DISTINCT stays n-ary in cvc5 and means pairwise different;
			// disequality is not transitive, so every pair is needed.
			std::vector<tref> args;
			for (size_t i = 0; i < n.getNumChildren(); ++i) {
				auto arg = rec(n[i]);
				if (arg == nullptr) return nullptr; // Unable to transform to tau (returning null)
				args.push_back(arg);
			}
			tref res = nullptr;
			for (size_t i = 0; i < args.size(); ++i)
				for (size_t j = i + 1; j < args.size(); ++j) {
					tref neq = build_bf_neq<node>(args[i], args[j]);
					res = res == nullptr ? neq : build_wff_and<node>(res, neq);
				}
			return res;
		}
		case Kind::BITVECTOR_ULE: {
			auto left = rec(n[0]);
			auto right = rec(n[1]);
			return (left != nullptr && right != nullptr) ? build_bf_lteq<node>(left, right) : nullptr; // Unable to transform to tau (returning null)
		}
		case Kind::BITVECTOR_UGT: {
			auto left = rec(n[0]);
			auto right = rec(n[1]);
			return (left != nullptr && right != nullptr) ? build_bf_gt<node>(left, right) : nullptr; // Unable to transform to tau (returning null)
		}
		case Kind::BITVECTOR_UGE: {
			auto left = rec(n[0]);
			auto right = rec(n[1]);
			return (left != nullptr && right != nullptr) ? build_bf_gteq<node>(left, right) : nullptr; // Unable to transform to tau (returning null)
		}
		case Kind::BITVECTOR_ULT: {
			auto left = rec(n[0]);
			auto right = rec(n[1]);
			return (left != nullptr && right != nullptr) ? build_bf_lt<node>(left, right) : nullptr; // Unable to transform to tau (returning null)
		}
		case Kind::CONSTANT: return get_var(n);
		case Kind::CONST_BITVECTOR: return build_bf_ba_constant<node>(n,
			get_ba_type_id<node>(bv_type<node>(n.getSort().getBitVectorSize())));

		case Kind::BITVECTOR_NOT: {
			auto operand = rec(n[0]);
			return operand != nullptr ? build_bf_neg<node>(operand) : nullptr; // Unable to transform to tau (returning null)
		}
		case Kind::BITVECTOR_NEG: {
			// two's complement negation: -x = NOT(x) + 1
			auto operand = rec(n[0]);
			if (operand == nullptr) return nullptr; // Unable to transform to tau (returning null)
			size_t bitwidth = n[0].getSort().getBitVectorSize();
			typename node::constant one = { make_bitvector_value(bitwidth, 1) };
			tref one_term = build_bf_ba_constant<node>(one,
				get_ba_type_id<node>(bv_type<node>(bitwidth)));
			return build_bf_add<node>(build_bf_neg<node>(operand), one_term);
		}
		case Kind::BITVECTOR_AND: return from_collection(n, build_bf_and<node>);
		case Kind::BITVECTOR_OR: return from_collection(n, build_bf_or<node>);
		case Kind::BITVECTOR_XOR: return from_collection(n, build_bf_xor<node>);
		case Kind::BITVECTOR_NAND: return from_collection(n, build_bf_nand<node>);
		case Kind::BITVECTOR_NOR: return from_collection(n, build_bf_nor<node>);
		case Kind::BITVECTOR_XNOR: return from_collection(n, build_bf_xnor<node>);
		case Kind::BITVECTOR_ADD: return from_collection(n, build_bf_add<node>);
		case Kind::BITVECTOR_SUB: return from_collection(n, build_bf_sub<node>);
		case Kind::BITVECTOR_MULT: return from_collection(n, build_bf_mul<node>);
		case Kind::BITVECTOR_UDIV: {
			auto left = rec(n[0]);
			auto right = rec(n[1]);
			return (left != nullptr && right != nullptr) ? build_bf_div<node>(left, right) : nullptr; // Unable to transform to tau (returning null)
		}
		case Kind::BITVECTOR_UREM: {
			auto left = rec(n[0]);
			auto right = rec(n[1]);
			return (left != nullptr && right != nullptr) ? build_bf_mod<node>(left, right) : nullptr; // Unable to transform to tau (returning null)
		}
		case Kind::BITVECTOR_SHL: {
			auto left = rec(n[0]);
			auto right = rec(n[1]);
			return (left != nullptr && right != nullptr) ? build_bf_shl<node>(left, right) : nullptr; // Unable to transform to tau (returning null)
		}
		case Kind::BITVECTOR_LSHR: {
			auto left = rec(n[0]);
			auto right = rec(n[1]);
			return (left != nullptr && right != nullptr) ? build_bf_shr<node>(left, right) : nullptr; // Unable to transform to tau (returning null)
		}
		case Kind::BITVECTOR_ZERO_EXTEND: {
			tref operand = rec(n[0]);
			if (!operand) return nullptr;
			uint32_t extra_bits = n.getOp()[0].getUInt32Value();
			size_t src_size = n[0].getSort().getBitVectorSize();
			size_t target_size = src_size + extra_bits;
			return build_bf_cast<node>(operand, get_ba_type_id<node>(bv_type<node>(target_size)));
		}
		case Kind::BITVECTOR_EXTRACT: {
			tref operand = rec(n[0]);
			if (!operand) return nullptr;
			uint32_t hi = n.getOp()[0].getUInt32Value();
			uint32_t lo = n.getOp()[1].getUInt32Value();
			size_t target_size = hi - lo + 1;
			// bf_cast truncates to the LOW bits of its operand, so shift
			// the bits of interest down to position 0 before casting.
			if (lo > 0) {
				size_t src_size = n[0].getSort().getBitVectorSize();
				typename node::constant shift = { make_bitvector_value(src_size, lo) };
				tref shift_term = build_bf_ba_constant<node>(shift,
					get_ba_type_id<node>(bv_type<node>(src_size)));
				operand = build_bf_shr<node>(operand, shift_term);
			}
			return build_bf_cast<node>(operand, get_ba_type_id<node>(bv_type<node>(target_size)));
		}

		case Kind::BITVECTOR_CONCAT: {
			// concat(a, b) = (a << width(b)) | b
			// CVC5 frequently represents zero-extension as concat(0_bvN, expr), e.g.
			// bvurem(x,2) -> concat(#b000...0, extract(0,0,x)).  In that case, emit a
			// bf_cast (zero-extension) rather than a shift-or, which contains bf_shl
			// (a non-boolean term) and would block Boole decomposition.
			// An n-ary concat folds to the right.
			if (n.getNumChildren() > 2) {
				std::vector<cvc5::Term> tail;
				for (size_t i = 1; i < n.getNumChildren(); ++i)
					tail.push_back(n[i]);
				return rec(cvc5_term_manager.mkTerm(Kind::BITVECTOR_CONCAT,
					{ n[0], cvc5_term_manager.mkTerm(
						Kind::BITVECTOR_CONCAT, tail) }));
			}
			tref b = rec(n[1]);
			if (!b) return nullptr;
			uint32_t bw = n[1].getSort().getBitVectorSize();
			uint32_t rw = n.getSort().getBitVectorSize();
			size_t tid = get_ba_type_id<node>(bv_type<node>(rw));
			// If the upper (left) operand is an all-zero constant, this concat is
			// simply a zero-extension of the lower part to the result width.
			if (n[0].getKind() == Kind::CONST_BITVECTOR &&
				n[0].getBitVectorValue(10) == "0") {
				return build_bf_cast<node>(b, tid);
			}
			// General case: both operands widened to result width via bf_cast, then
			//   result = (a << width(b)) | b
			tref a = rec(n[0]);
			if (!a) return nullptr;
			tref cast_a = build_bf_cast<node>(a, tid);
			tref cast_b = build_bf_cast<node>(b, tid);
			cvc5::Term shift_amt = cvc5_term_manager.mkBitVector(rw, bw);
			tref shift_c = build_bf_ba_constant<node>(shift_amt, tid);
			return build_bf_or<node>(
				build_bf_shl<node>(cast_a, shift_c), cast_b);
		}
		case Kind::ITE: {
			// A tau term can express an ITE only in the two shapes
			// make_bitvector_min/max emit (and their strict-order
			// variants, which flip nothing for equal operands):
			//   ite(a <= b, a, b) = ite(a < b, a, b) = min(a, b)
			//   ite(a <= b, b, a) = ite(a < b, b, a) = max(a, b)
			// Any other ITE is untranslatable like any unknown kind.
			const auto& c = n[0];
			if (c.getKind() == Kind::BITVECTOR_ULE
				|| c.getKind() == Kind::BITVECTOR_ULT) {
				const bool is_min = c[0] == n[1] && c[1] == n[2];
				const bool is_max = c[0] == n[2] && c[1] == n[1];
				if (is_min || is_max) {
					auto left = rec(c[0]);
					auto right = rec(c[1]);
					if (left == nullptr || right == nullptr)
						return nullptr;
					return is_min
						? build_bf_min<node>(left, right)
						: build_bf_max<node>(left, right);
				}
			}
			LOG_DEBUG << "ITE is neither a min nor a max, no tau term for it: " << n;
			return nullptr;
		}
		default: {
			LOG_DEBUG << "Bitvector kind has no tau term: " << n.getKind();
		}
		return nullptr;
	}
#undef rec
}

/** @internal @copydoc cvc5_tree_to_tau_tree @endinternal */
template<NodeType node>
tref cvc5_tree_to_tau_tree(bv n,
	const std::map<std::string, tref>& var_map) {
	cvc5_tau_memo memo;
	return cvc5_tree_to_tau_tree_memo<node>(n, var_map, memo);
}

/** @internal @copydoc bv_ba_cvc5_simplification @endinternal */
template<NodeType node>
result<tref> bv_ba_cvc5_simplification(tref term) {
	using tau = tree<node>;
	using tt = tau::traverser;

	result<tref> r;
	subtree_map<node, bv> vars, free_vars;
	LOG_TRACE << "bv_ba_cvc5_simplification/term: " << LOG_FM(term);
	TAU_TRY(auto bv_term, bv_eval_node<node>(tt(term), vars, free_vars));
	auto simplified_bv = normalize_bv(bv_term);
	LOG_DEBUG << "Term simplified by cvc5 from " << bv_term << " to "
		<< simplified_bv;
	// build reverse lookup so cvc5_tree_to_tau_tree can recover original tau nodes
	std::map<std::string, tref> var_map;
	for (const auto& [orig, cvc5_var] : free_vars) {
		std::string name = cvc5_var.toString();
		if (!name.empty() && name.front() == '|') name.erase(0, 1);
		if (!name.empty() && name.back() == '|') name.pop_back();
		var_map.emplace(name, orig);
	}
	auto simplified_term = cvc5_tree_to_tau_tree<node>(simplified_bv, var_map);

	// cvc5_tree_to_tau_tree declines (nullptr) for an untranslatable
	// back-shape; that is this function's own decline too, not a value.
	if (!simplified_term) {
		LOG_DEBUG << "Simplified term has no tau translation, simplification declined";
		return r;
	}
	LOG_TRACE << "bv_ba_cvc5_simplification/simplified_term: " << LOG_FM(simplified_term);
	return r.with_value(simplified_term);
}

} // namespace idni::tau_lang