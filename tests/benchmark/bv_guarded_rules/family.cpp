// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// One reusable policy over 2^20 distinct simulated account records.
// No signature verification, disk, network or rule revision is modeled here.
#include "tau.h"
#include "tau_pack.h"
#include "boolean_algebras/bv/bv_guarded_rules.h"
#include <array>
#include <bitset>
#include <chrono>
#include <iostream>

using namespace idni::tau_lang;
using key_type = std::array<uint64_t, 6>;
struct policy {
	std::array<uint32_t, 3> limits;
	std::array<key_type, 3> keys;
};

static std::string bits(const key_type& k) {
	std::string result;
	result.reserve(384);
	for (auto n : k) result += std::bitset<64>(n).to_string();
	return result;
}

int main() {
	using N = tau_pack::node_t;
	using timer = std::chrono::steady_clock;
	constexpr size_t count = size_t{1} << 20;
	auto init = tau_init<N>();
	if (!init.has_value()) return 1;
	auto t0 = timer::now();
	auto spec = api<N>::get_spec_as_written(
		"always (((i1[t]:bv[24] > i11[t]:bv[24] && !(i18[t]:bv[384] = i28[t]:bv[384])) || "
		"(i1[t]:bv[24] > i12[t]:bv[24] && !(i19[t]:bv[384] = i29[t]:bv[384])) || "
		"(i1[t]:bv[24] > i13[t]:bv[24] && !(i20[t]:bv[384] = i30[t]:bv[384]))) "
		"? o5[t]:bv[24] = {0}:bv[24] : o5[t]:bv[24] = {1}:bv[24]).");
	if (!spec.has_value()) return 2;
	auto p = bv_guarded_rules::compile<N>(spec.value());
	if (!p || p->disagreement()) return 3;
	auto t1 = timer::now();
	std::vector<policy> accounts(count);
	uint64_t seed = 47191;
	for (size_t i = 0; i < count; ++i) {
		auto& a = accounts[i];
		for (size_t j = 0; j < 3; ++j) {
			a.limits[j] = (1000u << (3*j)) + static_cast<uint32_t>(i % 997);
			for (auto& limb : a.keys[j])
				limb = seed = seed * 6364136223846793005ULL + 1;
			a.keys[j].back() = 3*i + j + 1;
		}
	}
	auto t2 = timer::now();
	size_t allowed = 0;
	bv_guarded_rules::fields event;
	for (size_t i = 0; i < count; ++i) {
		// Odd stride visits every row once. Alternate exact thresholds,
		// one above, zero, and maximum, flipping a single signer bit.
		auto& a = accounts[(i * 65537) % count];
		const size_t band = (i >> 3) % 3;
		const uint32_t amount = i % 4 == 0 ? 0 : i % 4 == 1 ? 16777215
			: a.limits[band] + (i & 1);
		event["i1"] = std::bitset<24>(amount).to_string();
		bool expected = true;
		for (size_t j = 0; j < 3; ++j) {
			auto signer = a.keys[j];
			if ((i >> 2) % 4 == j) signer[(i >> 6) % 6] ^= uint64_t{1} << ((i >> 10) % 64);
			expected &= amount <= a.limits[j] || signer == a.keys[j];
			event["i" + std::to_string(11+j)] = std::bitset<24>(a.limits[j]).to_string();
			event["i" + std::to_string(18+j)] = bits(signer);
			event["i" + std::to_string(28+j)] = bits(a.keys[j]);
		}
		auto result = p->evaluate(event);
		if (!result || result->size() != 1 ||
			result->at("o5") != std::bitset<24>(expected).to_string()) return 4;
		allowed += expected;
	}
	auto t3 = timer::now();
	auto ns = [](auto d) { return std::chrono::duration_cast<std::chrono::nanoseconds>(d).count(); };
	std::cout << "accounts,allow,deny,record_bytes,parse_compile_ns,table_ns,replay_ns\n"
		<< count << ',' << allowed << ',' << count-allowed << ',' << sizeof(policy)
		<< ',' << ns(t1-t0) << ',' << ns(t2-t1) << ',' << ns(t3-t2) << '\n';
	return !allowed || allowed == count;
}
