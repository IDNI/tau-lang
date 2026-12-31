// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "testing"

// #define TAU_TEST_MULTILINE_PARSING_BRUTE_FORCE 1

std::vector<std::string> split(const std::string& str, char delimiter) {
	std::vector<std::string> result;
	std::istringstream stream(str);
	std::string line;
	while (std::getline(stream, line, delimiter)) result.push_back(line);
	return result;
}

struct specification_fixture {  // 0      1       2          3              4
	enum class value_type { space, newline, sep_dot, sep_newline, sep_dot_newline };
	std::vector<std::vector<std::string>> fixture;
	std::vector<value_type> indices;
	specification_fixture() :
		fixture(init_fixture()),
		indices(init_indices(fixture))
		{}

	std::string get() {
		std::stringstream ss;
		size_t index = 0;
		auto out = [&]() {
			switch (indices[index++]) {
				case value_type::space:
					ss << " ";
					break;
				case value_type::newline:
					ss << "\n";
					break;
				case value_type::sep_dot:
					ss << ".";
					break;
				case value_type::sep_newline:
					ss << "\n";
					break;
				case value_type::sep_dot_newline:
					ss << ".\n";
					break;
			}
		};
		for (size_t i = 0; i < fixture.size(); ++i) {
			for (size_t j = 0; j < fixture[i].size(); ++j) {
				out();
				ss << fixture[i][j];
			}
			out();
			out();
		}
		std::stringstream ss2;
		for (const auto& v : indices) ss2 << (int)v;
		TAU_LOG_INFO << "indices: " << ss2.str();

		return ss.str();
	}

	bool next() {
		for (size_t i = indices.size() - 1; ; --i) {
			switch (indices[i]) {
				case value_type::space:
					indices[i] = value_type::newline;
					return true;
				case value_type::newline:
					if (i == 0) return false;
					indices[i] = value_type::space;
					continue;

				case value_type::sep_dot:
					indices[i] = value_type::sep_newline;
					return true;
				case value_type::sep_newline:
					indices[i] = value_type::sep_dot_newline;
					return true;
				case value_type::sep_dot_newline:
					if (i == 0) return false;
					indices[i] = value_type::sep_dot;
					continue;
			}
			if (i == 0) break;
		}
		return false;
	}

	std::vector<std::vector<std::string>> init_fixture() {
		std::vector<std::string> fixture_spec = {
			// "o : tau := out console",
			// "f[t](x) := i[t] & x = 0",
			"i := in console",
			"g(x) := x = 0 || x = 1",
			"o[t] = g(i[t]) && g(0) || g(1)"
		};
		std::vector<std::vector<std::string>> result(fixture_spec.size());
		for (size_t i = 0; i < fixture_spec.size(); ++i) {
			result[i] = split(fixture_spec[i], ' ');
			DBG(TAU_LOG_TRACE << "fixture line parts[" << i << "]: " << result[i].size();)
		}
		return result;
	}

	std::vector<value_type> init_indices(
		const std::vector<std::vector<std::string>>& fixture)
	{
		std::vector<value_type> result;
		for (size_t i = 0; i < fixture.size(); ++i) {
			for (size_t j = 0; j < fixture[i].size(); ++j) {
				result.push_back(value_type::space);
			}
			result.push_back(value_type::space);
			result.push_back(value_type::sep_dot);
		}
		return result;
	}

	std::vector<value_type> init_indices_end(
		const std::vector<std::vector<std::string>>& fixture)
	{
		std::vector<value_type> result;
		for (size_t i = 0; i < fixture.size(); ++i) {
			for (size_t j = 0; j < fixture[i].size(); ++j) {
				result.push_back(value_type::newline);
			}
			result.push_back(value_type::newline);
			result.push_back(value_type::sep_dot_newline);
		}
		return result;
	}

};

template <NodeType node>
tref get_spec_multiline(const strings& src) {
	tau_spec<node> spec;
	for (const auto& line : src) if (!spec.parse(line)) break;
	if (spec.errors().size()) {
		for (const auto& error : spec.errors())
			TAU_LOG_ERROR << error;
		return nullptr;
	}
	auto r = spec.get();
	return r.has_value() ? r.value() : nullptr;
}

bool has_main(tref fm) {
	return (tt(fm) | tau::main).has_value();
}

TEST_SUITE("specification multiline parsing") {

	TEST_CASE("simple case: o[t] = i[t].") {
		tref fm = get_spec_multiline<node_t>({
			"o[t] = i[t]."
		});
		CHECK( (tt(fm) | tau::main).has_value() );
	}

	TEST_CASE("simple case: o[t] = i[t]") {
		tref fm = get_spec_multiline<node_t>({
			"o[t] = i[t]"
		});
		CHECK( (tt(fm) | tau::main).has_value() );
	}

	TEST_CASE("simple case: no main") {
		tref fm = get_spec_multiline<node_t>({
			" "
		});
		CHECK( fm == nullptr );
	}

	// The statements of a specification are read as their conjunction.
	TEST_CASE("several statements") {
		tref fm = get_spec_multiline<node_t>({
			"o1[t] = i1[t].",
			"o2[t] = i2[t]."
		});
		tref whole = get_spec_multiline<node_t>({
			"o1[t] = i1[t] && o2[t] = i2[t]."
		});
		REQUIRE( fm != nullptr );
		REQUIRE( whole != nullptr );
		CHECK( tau::get(fm) == tau::get(whole) );
	}

	TEST_CASE("several statements: a term is none") {
		CHECK( get_spec_multiline<node_t>({ "o1[t] = 0.", "x." })
			== nullptr );
		CHECK( get_spec_multiline<node_t>({ "x.", "y." }) == nullptr );
	}

	TEST_CASE("simple case: o[t]\\n=\\ni[t].") {
		tref fm = get_spec_multiline<node_t>({
			"o[t]\n=\ni[t]\n"
		});
		CHECK( (tt(fm) | tau::main).has_value() );
	}

	TEST_CASE("multiline inline no dots") {
		tref fm = get_spec_multiline<node_t>({
			"i\n:\ntau\n:=\nin\nconsole\n"
			"o\n:\ntau\n:=\nout\nconsole\n"
			"o[t]\n=\ni[t]\n"
		});
		CHECK( (tt(fm) | tau::main).has_value() );
	}

	TEST_CASE("multiple commands inline") {
		auto& defs = definitions<node_t>::instance();
		defs.clear();
		tref fm = get_spec_multiline<node_t>({
			"i : tau := in console. o : tau := out console. o[t] = i[t]"
		});
		CHECK( (tt(fm) | tau::main).has_value() );
                auto& ctx = *defs.get_io_context();
                CHECK( ctx.inputs.size() == 1 );
                CHECK( ctx.outputs.size() == 1 );
	}

TEST_SUITE("TauSpecAdd") {
#if defined(TAU_PACK_HAS_BA_TAU) && defined(TAU_PACK_HAS_BA_SBF)
	TEST_CASE("a quotation inherits types from an earlier part of the specification") {
		// The type declaration is erased when the outer specification
		// is flattened. Both inner fields still have type sbf.
		auto& defs = definitions<node_t>::instance();
		defs.clear();
		CHECK( get_spec_multiline<node_t>({ "type Pair = {a:sbf, b:sbf}.",
			"{ { G o863502[t]:Pair = 1 }:tau != 0 }:tau != 0." }) != nullptr );
		defs.clear();
	}

	TEST_CASE("a quotation cannot name a zero marker even in a tautology") {
		CHECK( get_spec_multiline<node_t>({
			"{ always o__zero_k[t]:sbf = o__zero_k[t] }:tau != 0." }) == nullptr );
	}
#endif

	TEST_CASE("a spec added as a tree expands its nested types") {
		const std::string source = "type Pair = {a:sbf, b:sbf}. x:Pair = y:Pair.";
		tau_spec<node_t> from_text;
		REQUIRE( from_text.parse(source) );
		auto expected = from_text.get();
		REQUIRE( expected.has_value() );
		tref written = from_text.as_written();
		REQUIRE( written != nullptr );
		tref defs = tt(written) | tau::definitions | tt::ref;
		REQUIRE( defs != nullptr );
		tau_spec<node_t> spec;
		bool redeclared = false;
		SUBCASE("the added main uses the declaration") {
			REQUIRE( spec.add(written) );
		}
		SUBCASE("a later parsed main uses the declaration") {
			REQUIRE( spec.add(tau::get(tau::spec, defs)) );
			REQUIRE( spec.parse("x:Pair = y:Pair.") );
		}
		SUBCASE("a later added declaration replaces one from text") {
			REQUIRE( spec.parse("type Pair = {other:sbf}.") );
			REQUIRE( spec.add(written) );
			redeclared = true;
		}
		SUBCASE("a later text declaration replaces one added as a tree") {
			auto earlier = parse_or_fail("type Pair = {other:sbf}. T.",
				{ .parse = { .start = tau::spec }, .infer_ba_types = false,
				  .flatten_adts = false, .reget_with_hooks = false });
			REQUIRE( spec.add(tau::get(tau::spec, tt(earlier) | tau::definitions | tt::ref)) );
			REQUIRE( spec.parse(source) );
			redeclared = true;
		}
		auto built = spec.get();
		REQUIRE( built.has_value() );
		CHECK( tau::subtree_equals(built.value(), expected.value()) );
		CHECK( spec.as_written() == nullptr );
		if (redeclared) {
			std::ostringstream os;
			built.report().print(os);
			CHECK( os.str().find("redeclared, replacing the earlier definition")
				!= std::string::npos );
		}
	}

#ifdef TAU_PACK_HAS_BA_BV
	TEST_CASE("later directives preserve the mode of a prebuilt main") {
		auto raw = parse_or_fail("type Pair = {a:sbf}. x:Pair = y:Pair "
			"&& (a:bv[2] + b:bv[2]) = c:bv[2].",
			{ .parse = { .start = tau::spec }, .infer_ba_types = false,
			  .flatten_adts = false, .reget_with_hooks = false });
		tau_spec<node_t> spec;
		REQUIRE( spec.parse("overflow on.") );
		REQUIRE( spec.add(raw) );
		REQUIRE( spec.parse("overflow off.") );
		CHECK( spec.get().has_value() );
	}
#endif // TAU_PACK_HAS_BA_BV

	TEST_CASE("an added tuple input keeps its file source") {
		// Parse only syntax, with no I/O context to register this file in.
		auto raw = parse_or_fail("type Packet = {a:sbf}. "
			"i863501:Packet := in file(\"tuple-source.in\"). always i863501[t].a = 0.",
			{ .parse = { .start = tau::spec }, .infer_ba_types = false,
			  .flatten_adts = false, .reget_with_hooks = false });
		tau_spec<node_t> spec;
		REQUIRE( spec.add(raw) );
		REQUIRE( spec.get().has_value() );
		const auto& layouts = definitions<node_t>::instance().get_io_context()->adt_streams;
		auto it = layouts.find(dict("i863501"));
		REQUIRE( it != layouts.end() );
		CHECK( it->second.is_input );
		CHECK( dict(it->second.stream_id) == "tuple-source.in" );
	}

	TEST_CASE("an added input opens the decoded name of its file") {
		auto raw = parse_or_fail("type Packet = {a:sbf}. "
			"i863503:Packet := in file(\"\\x61\"). always i863503[t].a = 0.",
			{ .parse = { .start = tau::spec }, .infer_ba_types = false,
			  .flatten_adts = false, .reget_with_hooks = false });
		tau_spec<node_t> spec;
		REQUIRE( spec.add(raw) );
		REQUIRE( spec.get().has_value() );
		const auto& layouts = definitions<node_t>::instance().get_io_context()->adt_streams;
		auto it = layouts.find(dict("i863503"));
		REQUIRE( it != layouts.end() );
		CHECK( dict(it->second.stream_id) == "a" );
	}

	TEST_CASE("add(nullptr) returns false") {
		// The null-guard at the top of add() must fire immediately
		tau_spec<node_t> spec;
		CHECK( !spec.add(nullptr) );
	}

	TEST_CASE("add pre-built wff formula returns true") {
		// exercise the non-parsing path: attach a formula tree directly
		// rather than going through parse()
		tref wff_fm = get_nso_rr("xy = 0.").value().main->get();
		tau_spec<node_t> spec;
		CHECK( spec.add(wff_fm) );
	}

	TEST_CASE("add spec tref extracts main and sets main_") {
		// tau_spec::get() builds a proper tau::spec node (not the raw start
		// node that tau::get(string) returns). The add() spec branch extracts
		// the inner wff and calls set_main(), exercising the spec-type case.
		tau_spec<node_t> helper;
		helper.parse("xy = 0.");
		auto spec_fm_r = helper.get();
		REQUIRE( spec_fm_r.has_value() );
		tref spec_fm = spec_fm_r.value();
		using tt = tau::traverser;
		auto nt = tt(spec_fm) || tt::nt;
		REQUIRE( nt == tau::spec );
		tau_spec<node_t> spec;
		CHECK( spec.add(spec_fm) );
	}
}

TEST_SUITE("TauSpecAddAndEof") {
	TEST_CASE("add keeps the main and definitions through collection") {
		tau_spec<node_t> spec;
		{
			tau_spec<node_t> source;
			REQUIRE( source.parse("gc_f(x) := x. gc_f(y) = 0.") );
			auto tree = source.get();
			REQUIRE( tree.has_value() );
			REQUIRE( spec.add(tree.value()) );
		}
		SUBCASE("one statement") {}
		SUBCASE("the conjunction made by add") {
			REQUIRE( spec.add(spec_or_fail("z = 1.")) );
			REQUIRE( tau::get(spec.main()).child_is(tau::wff_and) );
		}
		REQUIRE( spec.added_definitions().size() == 1 );
		std::weak_ptr main = tau::geth(spec.main());
		std::weak_ptr def = tau::geth(spec.added_definitions().front());
		std::unordered_set<tref> keep;
		definitions<node_t>::instance().collect_live_refs(keep);
		tau_term_bdd<node_t>::collect_live_refs(keep);
		tau::gc(keep);
		REQUIRE_FALSE( main.expired() );
		REQUIRE_FALSE( def.expired() );
		auto built = spec.get();
		REQUIRE( built.has_value() );
		CHECK( tau::get(built.value()).find_top(is<node_t, tau::rec_relation>) );
	}

	// GR-R3: add() used to swallow a second main and still return true.
	TEST_CASE("[GR-R3] add() keeps a second main") {
		tau_spec<node_t> helper1, helper2;
		helper1.parse("xy = 0.");
		helper2.parse("xy = 1.");
		auto m1_r = helper1.get();
		auto m2_r = helper2.get();
		REQUIRE( m1_r.has_value() );
		REQUIRE( m2_r.has_value() );
		tref m1 = m1_r.value();
		tref m2 = m2_r.value();
		tau_spec<node_t> spec;
		CHECK( spec.add(m1) );
		CHECK( spec.errors().empty() );
		CHECK( spec.add(m2) );
		CHECK( spec.errors().empty() );
		// both are there, as one conjunction
		tref main = spec.main();
		REQUIRE( main != nullptr );
		CHECK( tau::get(main).child_is(tau::wff_and) );
	}

	// GR-R4: a premature get() while a continuation is pending used to
	// record the eof message as a permanent error, bricking every later
	// parse() of the same object.
	TEST_CASE("[GR-R4] a premature get() does not poison the incremental parse") {
		tau_spec<node_t> spec;
		CHECK( spec.parse("o[t] =") );   // incomplete
		CHECK( spec.is_eof() );
		CHECK( !spec.get().has_value() );  // too early: reported ...
		CHECK( !spec.errors().empty() );
		CHECK( spec.parse(" i[t].") );   // ... but the continuation still completes it
		CHECK( !spec.is_eof() );
		REQUIRE( spec.get().has_value() );
		CHECK( spec.errors().empty() );
	}

	// GR-RT6: operator<< had no call site, so its friend fix was
	// never compiled into an instantiation.
	TEST_CASE("[GR-RT6] operator<<(ostream&, const tau_spec&) instantiates") {
		tau_spec<node_t> spec;
		REQUIRE( spec.parse("xy = 0.") );
		REQUIRE( spec.get().has_value() );
		std::stringstream ss;
		ss << spec;
		CHECK( !ss.str().empty() );
	}
}

TEST_SUITE("TauSpecRedefinition") {
#ifdef TAU_PACK_HAS_BA_BV
#ifdef TAU_PACK_HAS_BA_TAU
	TEST_CASE("a Boolean function in a value shares the type of its parameter") {
		// In eight bits 1 is the top element, whose complement is zero.
		tref fm = get_spec_multiline<node_t>({ "f(x:bv[8]) := x'.",
			"{ f(1) = 0 }:tau != 0." });
		REQUIRE( fm != nullptr );
		tref rel = tt(fm) | tau::definitions | tau::rec_relation | tt::ref;
		REQUIRE( rel != nullptr );
		CHECK( tau::get(rel)[0].get_ba_type() == bv_type_id<node_t>(8) );
	}
#endif

	TEST_CASE("a minimum returns the wider type even when the smaller word wins") {
		// 3 < 4. The value comes from a, the width from b.
		tref fm = get_spec_multiline<node_t>({ "overflow off.",
			"f(a:bv[2],b:bv[3]) := min(a,b).",
			"f({3}:bv[2],{4}:bv[3]) = {3}:bv[3]." });
		REQUIRE( fm != nullptr );
		tref rel = tt(fm) | tau::definitions | tau::rec_relation | tt::ref;
		REQUIRE( rel != nullptr );
		const auto& rule = tau::get(rel);
		const auto params = off_head_params<node_t>(rule.first());
		REQUIRE( params.size() == 2 );
		CHECK( params[0] == bv_type_id<node_t>(2) );
		CHECK( params[1] == bv_type_id<node_t>(3) );
		CHECK( rule[0].get_ba_type() == bv_type_id<node_t>(3) );
		CHECK( rule[1].get_ba_type() == bv_type_id<node_t>(3) );
	}

	TEST_CASE("an earlier alias takes the result width of a cast across directives") {
		// The low four bits of the eight-bit word 20 are 4.
		tref fm = get_spec_multiline<node_t>({ "overflow on.",
			"h(x:bv[8]) := f(x).", "overflow off.", "f(a:bv[8]) := (bv[4]) a.",
			"overflow on.", "h({20}:bv[8]) = {4}:bv[4]." });
		REQUIRE( fm != nullptr );
		const trefs rels = tt(fm) | tau::definitions || tau::rec_relation
			|| tt::refs;
		REQUIRE( rels.size() == 2 );
		for (tref rel : rels) {
			const auto& rule = tau::get(rel);
			const auto params = off_head_params<node_t>(rule.first());
			REQUIRE( params.size() == 1 );
			CHECK( params[0] == bv_type_id<node_t>(8) );
			CHECK( rule[0].get_ba_type() == bv_type_id<node_t>(4) );
			CHECK( rule[1].get_ba_type() == bv_type_id<node_t>(4) );
		}
	}

	TEST_CASE("an alias before a sum takes the result width of the sum") {
		// The alias returns the sum unchanged, including its carry.
		tref fm = get_spec_multiline<node_t>({ "overflow off.",
			"h(x:bv[8]) := f(x).", "f(a:bv[8]) := a + a.",
			"h({200}:bv[8]) = {400}:bv[9]." });
		REQUIRE( fm != nullptr );
		const trefs rels = tt(fm) | tau::definitions || tau::rec_relation
			|| tt::refs;
		REQUIRE( rels.size() == 2 );
		CHECK( tau::get(rels[0]).to_str().starts_with("h(") );
		CHECK( tau::get(rels[1]).to_str().starts_with("f(") );
		for (tref rel : rels) {
			const auto& rule = tau::get(rel);
			CHECK( rule[0].get_ba_type() == bv_type_id<node_t>(9) );
			CHECK( rule[1].get_ba_type() == bv_type_id<node_t>(9) );
			const auto params = off_head_params<node_t>(rule.first());
			REQUIRE( params.size() == 1 );
			CHECK( params[0] == bv_type_id<node_t>(8) );
		}
	}

	TEST_CASE("an alias keeps the result width across overflow directives") {
		// 15 squared under overflow off is the eight-bit number 225.
		// Neither the earlier alias nor the later call multiplies.
		tref fm = get_spec_multiline<node_t>({ "overflow on.",
			"h(x:bv[4]) := f(x).", "overflow off.", "f(a:bv[4]) := a * a.",
			"overflow on.", "h({15}:bv[4]) = {225}:bv[8]." });
		REQUIRE( fm != nullptr );
		const trefs rels = tt(fm) | tau::definitions || tau::rec_relation
			|| tt::refs;
		REQUIRE( rels.size() == 2 );
		CHECK( tau::get(rels[0]).to_str().starts_with("h(") );
		CHECK( tau::get(rels[0])[0].get_ba_type() == bv_type_id<node_t>(8) );
		CHECK( tau::get(rels[1])[1].get_ba_type() == bv_type_id<node_t>(8) );
	}

	TEST_CASE("a product in a function keeps four-bit arguments and an eight-bit result") {
		// README, Typed widths. W(a * a) = W(a) + W(a).
		tref fm = get_spec_multiline<node_t>({ "overflow off.",
			"g(a:bv[4]) := a * a.", "g({15}:bv[4]) = {225}:bv[8]." });
		REQUIRE( fm != nullptr );
		tref rel = tt(fm) | tau::definitions | tau::rec_relation | tt::ref;
		REQUIRE( rel != nullptr );
		const auto& rule = tau::get(rel);
		CHECK( rule[0].get_ba_type() == bv_type_id<node_t>(8) );
		CHECK( rule[1].get_ba_type() == bv_type_id<node_t>(8) );
		const auto params = off_head_params<node_t>(rule.first());
		REQUIRE( params.size() == 1 );
		CHECK( params[0] == bv_type_id<node_t>(4) );
	}

	TEST_CASE("a replacement has its own arithmetic and the first head's priority") {
		// The replacement is read in its own mode, so its result still has two bits.
		tref fm = get_spec_multiline<node_t>({
			"overflow off.", "f(x:bv[2]) := x.", "g(x) := T.",
			"overflow on.", "f(y:bv[2]) := y + y.", "f(0:bv[2]) = 0." });
		REQUIRE( fm != nullptr );
		trefs defs = tt(fm) | tau::definitions || tau::rec_relation
			|| tt::refs;
		REQUIRE( defs.size() == 2 );
		CHECK( tau::get(defs[0]).to_str().starts_with("f(") );
		CHECK( tau::get(defs[1]).to_str() == "g(x) := T." );
	}
#endif

#ifdef TAU_PACK_HAS_BA_BV
	TEST_CASE("a definition takes the type of a call in a later part") {
		CHECK( get_spec_multiline<node_t>({ "overflow off.", "f(x) := x.",
			"all a:bv[4] f(a) = a." }) != nullptr );
		CHECK( get_spec_multiline<node_t>({ "overflow off.", "f(x) := x.",
			"(ex a:bv[4] f(a) = 0) && (ex b:bv[2] f(b) = 0)." }) == nullptr );
	}
#endif

	TEST_CASE("a later definition of the same head replaces the earlier one") {
		tref fm = get_spec_multiline<node_t>({
			"f(x) := x.", "g(x) := T.", "f(x) := 0.", "f(x) := x'.",
			"f(a) = a." });
		REQUIRE( fm != nullptr );
		trefs defs = tt(fm) | tau::definitions || tau::rec_relation
			|| tt::refs;
		REQUIRE( defs.size() == 2 );
		CHECK( tau::get(defs[0]).to_str() == "f(x) := x'." );
		CHECK( tau::get(defs[1]).to_str() == "g(x) := T." );
	}

	TEST_CASE("a head with other parameter names is the same head") {
		tref fm = get_spec_multiline<node_t>({
			"f(x) := x.", "f(y) := y'.", "f(a) = a." });
		REQUIRE( fm != nullptr );
		trefs defs = tt(fm) | tau::definitions || tau::rec_relation
			|| tt::refs;
		REQUIRE( defs.size() == 1 );
		CHECK( tau::get(defs[0]).to_str() == "f(y) := y'." );
	}
}

TEST_SUITE("TauSpecGet") {
	TEST_CASE("successful get() does not poison errors_ for later parse calls") {
		// Regression test for TT-16: tau_spec::get() used to push
		// "spec failed to transform to tau tree" into errors_
		// unconditionally, even when the transform succeeded. Since
		// parse_part() bails out whenever errors_ is non-empty, every
		// parse() call after a successful get() used to silently fail.
		tau_spec<node_t> spec;
		REQUIRE( spec.parse("xy = 0.") );
		REQUIRE( spec.get().has_value() );
		CHECK( spec.errors().empty() );
		CHECK( spec.parse("xy = 1.") );
	}

	TEST_CASE("is_eof reports true for an incomplete part awaiting continuation") {
		// TT-21: tau_spec::is_eof() is otherwise untested. An incomplete
		// part still makes parse() return true (it means "expect more
		// input", not failure); is_eof() is how a caller distinguishes it
		// from a genuinely completed parse.
		tau_spec<node_t> spec;
		CHECK( spec.parse("o[t] =") ); // incomplete, needs the RHS
		CHECK( spec.is_eof() );
		CHECK( spec.parse(" i[t].") ); // completes the expression
		CHECK( !spec.is_eof() );
		REQUIRE( spec.get().has_value() );
	}

	TEST_CASE("a line failing alone is re-parsed as continuation of the previous part") {
		// parse_with_prev_part's success path: line 1 parses complete
		// (no eof pending), line 2 alone is a hard parse error ("&&"
		// cannot start a spec) but line 1 + line 2 parse as one spec.
		tau_spec<node_t> spec;
		REQUIRE( spec.parse("o1[t] = 0") );
		REQUIRE( !spec.is_eof() );
		CHECK( spec.parse("&& o2[t] = 0.") );
		CHECK( spec.errors().empty() );
		std::cout << "PROBE continuation errors: ";
		for (auto& e : spec.errors()) std::cout << e << " | ";
		std::cout << "\n";
		auto fm_r = spec.get();
		CHECK( fm_r.has_value() );
	}

	TEST_CASE("a continuation that still awaits input keeps expecting more") {
		// parse_with_prev_part's eof path: line 2 alone is a hard error,
		// line 1 + line 2 is a valid prefix (unclosed paren), so the
		// spec goes back to expecting more input; line 3 completes it.
		tau_spec<node_t> spec;
		REQUIRE( spec.parse("o1[t] = 0") );
		CHECK( spec.parse("&& (o2[t]") );
		CHECK( spec.is_eof() );
		CHECK( spec.parse("| o2[t]) = 0.") );
		auto fm_r = spec.get();
		CHECK( fm_r.has_value() );
	}

	TEST_CASE("a continuation after a blank or comment line joins the part before it") {
		// A blank or comment-only line parses on its own but holds no
		// spec part; it must not hide the part before it from a
		// continuation line that follows. ("\n" is one empty line:
		// parse() reads its text line by line.)
		for (const std::vector<std::string>& gap : {
			std::vector<std::string>{ "\n" },
			std::vector<std::string>{ "# gap" },
			std::vector<std::string>{ "   ", "# one", "\n", "# two" } })
		{
			tau_spec<node_t> spec;
			REQUIRE( spec.parse("o1[t] = 0") );
			for (const auto& line : gap) REQUIRE( spec.parse(line) );
			CHECK( spec.parse("&& o2[t] = 0.") );
			CHECK( spec.errors().empty() );
			auto fm_r = spec.get();
			REQUIRE( fm_r.has_value() );
			// one main, holding both conjuncts
			auto m = tt(fm_r.value()) | tau::main;
			REQUIRE( m.has_value() );
			const std::string s = tau::get(m.value()).to_str();
			CHECK( s.find("o1") != std::string::npos );
			CHECK( s.find("o2") != std::string::npos );
		}
	}

	TEST_CASE("a continuation in one parse() call after a blank line") {
		tau_spec<node_t> spec;
		CHECK( spec.parse("o1[t] = 0\n\n# gap\n&& o2[t] = 0.\n") );
		CHECK( spec.errors().empty() );
		auto fm_r = spec.get();
		REQUIRE( fm_r.has_value() );
		auto m = tt(fm_r.value()) | tau::main;
		REQUIRE( m.has_value() );
		CHECK( tau::get(m.value()).to_str().find("o2")
			!= std::string::npos );
	}

	// two complete statements are one specification, their conjunction
	TEST_CASE("a blank line between two complete statements keeps both") {
		tau_spec<node_t> spec;
		CHECK( spec.parse("o1[t] = 0.") );
		CHECK( spec.parse("\n") );
		CHECK( spec.parse("o2[t] = 0.") );
		auto fm_r = spec.get();
		REQUIRE( fm_r.has_value() );
		const std::string s = tau::get(fm_r.value()).to_str();
		CHECK( s.find("o1") != std::string::npos );
		CHECK( s.find("o2") != std::string::npos );
	}

	// The '.' that ends the first statement stands before a comment. A quote
	// that no constant begins with is a character and hides neither of them.
	TEST_CASE("a comment after a statement with a quote in it") {
		if (!pack_owns_ba_type_name<node_t>("nlang")) return;
		// the cases before leave o1 and o2 of type tau in the session
		definitions<node_t>::instance().clear();
		tau_spec<node_t> spec;
		CHECK( spec.parse("always o1[t]:nlang = { 5\" pipe }:nlang. # one") );
		CHECK( spec.parse("always o2[t]:sbf = 1:sbf.") );
		CHECK( spec.get().value_or(nullptr) != nullptr );
	}

	// In a quoted text that a constant begins with both are text, so the
	// first statement has no end.
	TEST_CASE("a dot and a comment sign in a quoted text end no statement") {
		if (!pack_owns_ba_type_name<node_t>("str")) return;
		definitions<node_t>::instance().clear();
		tau_spec<node_t> spec;
		CHECK( spec.parse("always o1[t]:str = { \"a. # b\" }:str") );
		CHECK( spec.parse("always o2[t]:sbf = 1:sbf.") );
		CHECK( !spec.get().has_value() );
		// refused for the missing '.', not for a type
		REQUIRE( spec.errors().size() == 1 );
		CHECK( spec.errors().back().find("a statement ends with a '.'")
			!= std::string::npos );
	}

	TEST_CASE("a line failing alone and with the previous part reports the error") {
		// parse_with_prev_part's failure path: the combined text is no
		// continuation either, so the original error surfaces.
		tau_spec<node_t> spec;
		REQUIRE( spec.parse("o1[t] = 0") );
		CHECK( !spec.parse(") ) )") );
		CHECK( !spec.errors().empty() );
		CHECK( !spec.get().has_value() );
	}

	TEST_CASE("conflicting stream types fail to build a spec") {
		// A type conflict inside one line dies in the tau-tree
		// transform, before get()'s own inference pass.
		tau_spec<node_t> spec;
		REQUIRE( spec.parse("o1[t]:sbf = 0 && o1[t]:tau = 0.") );
		CHECK( !spec.get().has_value() );
		REQUIRE( !spec.errors().empty() );
		CHECK( spec.errors()[0] == "spec failed to transform to tau tree" );
	}

	TEST_CASE("def/main type conflict is rejected") {
		// Both lines parse on their own; the sbf-typed definition body
		// conflicts with the tau-typed stream only once they are joined,
		// and the joint transform rejects the spec. (get()'s later
		// standalone "type inference failed" pass is only reachable via
		// add()-injected defs, since the transform itself infers types.)
		tau_spec<node_t> spec;
		REQUIRE( spec.parse("f(x) := x:sbf.") );
		REQUIRE( spec.parse("o1[t]:tau = f(y).") );
		CHECK( !spec.get().has_value() );
		REQUIRE( !spec.errors().empty() );
		CHECK( spec.errors()[0] == "spec failed to transform to tau tree" );
	}

	TEST_CASE("get() after a genuine (non-eof) parse error stays nullptr and does not crash") {
		// TT-21: repeated get() after an error is otherwise untested.
		// Regression test: get() used to skip straight to build_parse_tree()
		// even when errors_ already held a genuine parse error, ending up
		// with a null main formula and crashing further down instead of
		// failing cleanly.
		tau_spec<node_t> spec;
		CHECK( !spec.parse(") = (") ); // malformed, not an eof/continuation case
		CHECK( !spec.is_eof() );
		REQUIRE( !spec.errors().empty() );
		const size_t n_errors = spec.errors().size();
		CHECK( !spec.get().has_value() );
		CHECK( !spec.get().has_value() ); // repeated call: no crash, still an error
		CHECK( spec.errors().size() == n_errors );
	}

	// as_written() is the tree of the last get(),
	// and none when a part came from add(), which has no tree as written
	TEST_CASE("as_written() is the tree of the last get()") {
		tau_spec<node_t> spec;
		REQUIRE( spec.parse("o1[t] = i1[t].") );
		REQUIRE( spec.get().has_value() );
		CHECK( spec.as_written() != nullptr );
		CHECK( !spec.parse(") = (") );
		CHECK( !spec.get().has_value() );
		CHECK( spec.as_written() == nullptr );
	}
	TEST_CASE("as_written() is none for a main given by add()") {
		tref fm = get_nso_rr("o1[t] = i1[t].").value().main->get();
		tau_spec<node_t> spec;
		REQUIRE( spec.parse("g(y) := y = 0.") );
		REQUIRE( spec.add(fm) );
		REQUIRE( spec.get().has_value() );
		CHECK( spec.as_written() == nullptr );
	}
	TEST_CASE("as_written() is none for a type definition given by add()") {
		tau_spec<node_t> helper;
		REQUIRE( helper.parse("type Point = {a:sbf, b:sbf}. T.") );
		REQUIRE( helper.get().has_value() );
		REQUIRE( helper.as_written() != nullptr );
		tref td = tau::get(helper.as_written()).find_top(
			is<node_t, tau::type_def>);
		REQUIRE( td != nullptr );
		tau_spec<node_t> spec;
		REQUIRE( spec.parse("T.") );
		REQUIRE( spec.add(td) );
		REQUIRE( spec.get().has_value() );
		CHECK( spec.as_written() == nullptr );
	}
}

#ifdef TAU_TEST_MULTILINE_PARSING_BRUTE_FORCE
	TEST_CASE_FIXTURE(specification_fixture, "test cases") {
		size_t start = 0;
		size_t stop = 0;
		size_t tier = 0;
		size_t skip = 0;
		size_t limit = 1000;
		size_t test_case_number = start;
		size_t skipped = 0;
		size_t tested = 0;

		for (size_t i = 0; i != start; ++i) {
			// DBG(TAU_LOG_TRACE << "skipping test case: " << i;)
			if (!next()) break;
		}
		TAU_LOG_INFO << "Starting from test case: " << start;
		do {
			++tested;
			std::string test_case = get();

			auto& defs = definitions<node_t>::instance();
			defs.clear();

			TAU_LOG_INFO << TC.GREEN() << "TEST CASE " << test_case_number << TC.CLEAR()
				<< TC.WHITE() << TC.BRIGHT() << " `" << test_case
				<< "`" << TC.CLEAR();

			tau_spec<node_t> spec;
			for (const auto& line : split(test_case, '\n')) {
				spec.parse(line);
			}
			CHECK( spec.errors().empty() );

			auto maybe_nso_rr = spec.get_nso_rr();
			CHECK( maybe_nso_rr.has_value() );
			if (!maybe_nso_rr.has_value()) {
				TAU_LOG_INFO << TC.RED() << "test_case failed" << TC.CLEAR();
				continue;
			}

			auto& nso_rr = maybe_nso_rr.value();
			CHECK( nso_rr.rec_relations.size() == 1 );
			CHECK( tau::get(nso_rr.main).to_str() == "o[t]:tau = g(i[t]:tau) && g(0) || g(1)" );

			auto* io_context = defs.get_io_context();
			CHECK( io_context->inputs.size() == 1 );
			CHECK( io_context->outputs.size() == 1 );

			++test_case_number;
			if (test_case_number >= limit) {
				++tier;
				if (tier == 1) {
					limit = limit * 3;
					skip = 2;
				} else {
					limit = limit * 2;
					skip <<= 1;
				}
			}
			if (skip > 0) {
				TAU_LOG_INFO << "skipping test cases: " << skip;
				size_t skip_stop = test_case_number + skip;
				bool end = false;
				for ( ; test_case_number < skip_stop
					&& (stop == 0 || test_case_number != stop);
					++test_case_number)
				{
					if (!next()) { end = true; break; }
					skipped++;
				}
				if (end) break;
			}
		} while (next() && (stop == 0 || test_case_number < stop));
		TAU_LOG_INFO << "Number of combinations:  " << test_case_number;
		TAU_LOG_INFO << "Number of tests:         " << tested;
		TAU_LOG_INFO << "Number of skipped tests: " << skipped;
		// TAU_LOG_INFO << "Controll sum:  " << (test_case_number - tested - skipped);
	}
#endif

}
