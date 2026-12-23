// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The labels of a data game over codes share most of their parts, and each
// part is read once (code_regions::parts_read).

#include "test_init.h"
#include "test_tau_helpers.h"

using tau_api = api<node_t>;

#ifdef TAU_PACK_HAS_BA_BV
namespace {

std::string is1(const std::string& stream) {
	return "(" + stream + "[t]:bv[1] = {1}:bv[1])";
}

// Three requests with one grant a step. Each is granted at its step or later,
// which one turn after the other achieves; with @p at_once, at its own step,
// which two requests at one step prevent.
std::string grants(bool at_once) {
	std::string s;
	for (const std::string k : { "1", "2", "3" })
		s += "(G (" + is1("i" + k) + " -> " + (at_once ? "" : "F ")
			+ is1("o" + k) + ")) && ";
	return s + "(G (!(" + is1("o1") + " && " + is1("o2") + ") && !("
		+ is1("o1") + " && " + is1("o3") + ") && !(" + is1("o2") + " && "
		+ is1("o3") + "))).";
}

} // namespace

TEST_SUITE("data game: the labels") {

	TEST_CASE("a comparison is read once for many labels") {
		const size_t labels = data_game_labels_read,
			comparisons = data_game_comparisons_read;
		tau_api::reset_definitions();
		auto r = tau_api::realizable(grants(false));
		REQUIRE( r.has_value() );
		CHECK( r.value() );
		const size_t read = data_game_labels_read - labels;
		CHECK( read > 0 );
		CHECK( data_game_comparisons_read - comparisons < read );
	}

	TEST_CASE("two requests at one step with one grant") {
		tau_api::reset_definitions();
		auto r = tau_api::realizable(grants(true));
		REQUIRE( r.has_value() );
		CHECK( !r.value() );
	}
}
#endif // TAU_PACK_HAS_BA_BV
