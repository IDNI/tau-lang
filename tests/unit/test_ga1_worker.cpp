// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"
#include "ga1/worker.h"

using namespace idni::tau_lang;

namespace {

const std::string rule =
	"always ( i1[t]:bv[24] > {5000}:bv[24]\n"
	"  ? o5[t]:bv[1] = {1}:bv[1] : o5[t]:bv[1] = {0}:bv[1] ).";

ga1::json call(ga1::worker& w, ga1::json c) {
	c.set("schema", ga1::json::str(ga1::SCHEMA));
	if (!c.get("cap")) c.set("cap", ga1::json::integer(100000));
	ga1::json j = ga1::json::object();
	j.set("call", std::move(c));
	return w.request(j);
}

std::string field(const ga1::json& j, const char* key) {
	std::string s;
	if (const auto* v = j.get(key)) v->ascii(s);
	return s;
}

bool completed(const ga1::json& j) {
	const auto* outcome = j.get("outcome");
	return outcome && field(*outcome, "status") == "Completed";
}

ga1::json control(const char* name, const std::string& digest) {
	ga1::json j = ga1::json::object();
	j.set(name, ga1::json::str(digest));
	return j;
}

} // namespace

TEST_CASE("GA1 saved plan steps in a fresh worker and can be dropped") {
	using ga1::json;
	for (const char* fmt : {"tba1", "varint", "packed"}) {
		CAPTURE(fmt);
		ga1::worker original, fresh;
		json build = json::object();
		build.set("op", json::str("get_interpreter"));
		build.set("text", json::str(rule));
		build.set("strategy", json::str("dag"));
		build.set("format", json::str(fmt));
		const auto b = call(original, build);
		REQUIRE(completed(b));
		auto plan = *b.get("plan");
		auto digest = field(plan, "digest");
		auto hex = field(plan, "saved");
		CHECK(original.held_count() == 1);
		CHECK(fresh.held_count() == 0);

		json step = json::object();
		step.set("op", json::str("step"));
		step.set("state", *b.get("post"));
		step.set("eval", json::str("lazy"));
		json inputs = json::object();
		inputs.set("i1", json::str("001389"));
		step.set("inputs", std::move(inputs));
		const auto unavailable = call(fresh, step);
		CHECK(field(*unavailable.get("outcome"), "kind") == "plan_not_held");
		CHECK(ga1_wire::dump(*unavailable.get("post")) == ga1_wire::dump(*step.get("state")));

		json load = json::object();
		load.set("op", json::str("load"));
		load.set("format", json::str(fmt));
		load.set("bind", json::str(digest));
		if (std::string_view(fmt) == "tba1") {
			std::string text;
			auto nibble = [](char c) { return c <= '9' ? c - '0' : c - 'a' + 10; };
			for (std::size_t i = 0; i + 1 < hex.size(); i += 2)
				text.push_back((char)(16 * nibble(hex[i]) + nibble(hex[i + 1])));
			load.set("artifact", json::str(text));
		} else load.set("bytes", json::str(hex));

		json bad = load;
		bad.set("bind", json::str(std::string(64, '0')));
		CHECK_FALSE(completed(call(fresh, bad)));
		CHECK(fresh.held_count() == 0);
		if (std::string_view(fmt) != "tba1") {
			for (const auto& bytes : {hex + "0", "G" + hex.substr(1),
			                          "A" + hex.substr(1)}) {
				auto invalid = load;
				invalid.set("bytes", json::str(bytes));
				auto r = call(fresh, std::move(invalid));
				REQUIRE(r.get("outcome"));
				CHECK(field(*r.get("outcome"), "stage") == "load.admit");
				CHECK(fresh.held_count() == 0);
			}
			auto nonascii = load;
			nonascii.set("bytes", *ga1_wire::parse_json(std::string_view(R"("\u01000")")));
			auto invalid_unicode = call(fresh, std::move(nonascii));
			CHECK(field(*invalid_unicode.get("outcome"), "stage") == "load.admit");
			CHECK(fresh.held_count() == 0);
			auto small_cap = load;
			small_cap.set("cap", json::integer(0));
			auto r = call(fresh, std::move(small_cap));
			CHECK(field(*r.get("outcome"), "status") == "UnknownBudget");
			CHECK(fresh.held_count() == 0);
		}
		const auto l = call(fresh, load);
		REQUIRE(completed(l));
		REQUIRE(l.get("plan"));
		CHECK(ga1_wire::dump(*l.get("plan")) == ga1_wire::dump(plan));

		const auto next = call(fresh, step);
		REQUIRE(completed(next));
		CHECK(ga1_wire::dump(next) == ga1_wire::dump(call(original, step)));
		CHECK(ga1_wire::dump(*next.get("post")->get("time")) == "1");
		CHECK(ga1_wire::dump(*next.get("outcome")->get("value")->get("outputs"))
			== R"([["o5",0,"1"]])");
		CHECK(ga1_wire::dump(*fresh.request(control("save", digest)).get("plan"))
			== ga1_wire::dump(plan));
		CHECK(field(fresh.request(control("drop", digest)), "status") == "Completed");
		CHECK(fresh.held_count() == 0);
		CHECK(field(*call(fresh, step).get("outcome"), "kind") == "plan_not_held");
		CHECK(completed(call(fresh, load)));
		CHECK(ga1_wire::dump(call(fresh, step)) == ga1_wire::dump(next));
	}
}

TEST_CASE("GA1 worker releases explicitly dropped plans without touching another worker") {
	using ga1::json;
	ga1::worker a, b;
	for (int i = 0; i < 32; ++i) {
		json build = json::object();
		build.set("op", json::str("get_interpreter"));
		build.set("text", json::str("always ( o5[t]:bv[24] = {" + std::to_string(i) + "}:bv[24] )."));
		build.set("format", json::str("varint"));
		const auto r = call(a, std::move(build));
		REQUIRE(completed(r));
		CHECK(a.held_count() == 1);
		CHECK(b.held_count() == 0);
		const auto plan = r.get("plan");
		REQUIRE(plan);
		a.request(control("drop", field(*plan, "digest")));
		CHECK(a.held_count() == 0);
	}
}

TEST_CASE("GA1 block prefixes preserve the first unfunded event") {
	using namespace ga1;
	for (int64_t n : {0, 1, 2, 33, 8192}) {
		for (int64_t cap : {int64_t(3), int64_t(4), n + 2, n + 3, n + 4}) {
			if (cap < 3) continue;
			meter slow, fast;
			slow.cap = fast.cap = cap;
			REQUIRE(slow.charge("load.admit", int64_t(0), "len", 3));
			REQUIRE(fast.charge("load.admit", int64_t(0), "len", 3));
			bool ok = true;
			for (int64_t b = 0; b < n; ++b)
				if (!(ok = slow.charge("load.scan", b, "block", 1))) break;
			CHECK(fast.charge_blocks("load.scan", n) == ok);
			CHECK(fast.used == slow.used);
			CHECK(fast.seq == slow.seq);
			if (!ok) CHECK(ga1_wire::dump(ga1_wire::outcome_of_stop(fast))
				== ga1_wire::dump(ga1_wire::outcome_of_stop(slow)));
		}
	}
}

TEST_CASE("GA1 packed literals decode at every alignment, without consuming padding") {
	using namespace ga1;
	for (int start = 0; start < 8; ++start) {
		for (int width = 1; width <= MAX_WIDTH; ++width) {
			std::string wire(1, char(TAG_PACKED));
			for (int k = 0; k < (start + width + 7) / 8; ++k)
				wire.push_back(char((k * 197 + width * 23 + start) & 255));
			detail::bit_reader r(wire);
			r.p = start;
			std::string want(hex_digits(width), '0'), got(want.size(), '?');
			for (int j = 0; j < width; ++j) {
				const int pos = start + j;
				const unsigned bit = (static_cast<unsigned char>(wire[1 + pos / 8]) >> (7 - pos % 8)) & 1;
				const auto k = want.size() - 1 - (width - j - 1) / 4;
				want[k] = "0123456789abcdef"[detail::hexv(want[k]) * 2 + bit];
			}
			REQUIRE(r.hex_append(width, got.data()));
			REQUIRE(got == want);
			REQUIRE(r.p == size_t(start + width));
			r.p = start;
			CHECK_FALSE(r.hex_append(int64_t(r.total) - start + 1, got.data()));
			CHECK(r.p == size_t(start));
		}
	}
}

TEST_CASE("GA1 update checks sparse input numbers before the output") {
	using namespace ga1;
	auto build = json::object();
	build.set("op", json::str("get_interpreter"));
	build.set("schema", json::str(SCHEMA));
	build.set("cap", json::integer(100000));
	build.set("format", json::str("packed"));
	build.set("text", json::str("always (o5[t]:bv[8] = i91002[t]:bv[8])."));
	const auto first = transition(build, {});
	REQUIRE(first.prepared);
	auto st = state_of(&*first.post);
	st.pl = first.prepared.get();
	build.set("op", json::str("update"));
	build.set("text", json::str("always (o5[t]:bv[7] = i91002[t]:bv[7])."));
	auto conflict = transition(build, st);
	CHECK(field(conflict.outcome, "reason") == "stream_width_conflict");
	CHECK(field(conflict.outcome, "at") == "i91002");
	build.set("text", json::str("always (o6[t]:bv[7] = i3[t]:bv[7])."));
	CHECK(field(transition(build, st).outcome, "reason") == "output_stream_change");
	build.set("text", json::str("always (o5[t]:bv[8] = i3[t]:bv[8])."));
	const auto ok = transition(build, st);
	REQUIRE(ok.prepared);
	CHECK(field(ok.outcome, "status") == "Completed");
}

namespace {

// Independent encoding used by hosts that only have the JSON interface.
ga1::json load_request(const std::string& bytes, const std::string& format,
	const std::string& digest, int64_t cap, const std::string* compiler)
{
	using namespace ga1;
	auto j = json::object();
	j.set("schema", json::str(SCHEMA));
	j.set("op", json::str("load"));
	j.set("cap", json::integer(cap));
	j.set("format", json::str(format));
	j.set("bind", json::str(digest));
	if (compiler) j.set("compiler", json::str(*compiler));
	if (format == "tba1") j.set("artifact", json::str(bytes));
	else {
		std::string h;
		for (unsigned char b : bytes) {
			h += "0123456789abcdef"[b >> 4];
			h += "0123456789abcdef"[b & 15];
		}
		j.set("bytes", json::str(h));
	}
	return j;
}

void compare_loads(const std::string& bytes, const std::string& format,
	const std::string& digest, int64_t cap, const std::string* compiler = nullptr)
{
	using namespace ga1;
	CAPTURE(format);
	CAPTURE(cap);
	CAPTURE(bytes.size());
	const auto j = load_request(bytes, format, digest, cap, compiler);
	probe left, right;
	std::vector<event> a, b;
	meter m;
	m.cap = cap;
	m.trace = &a;
	auto ref = cap < 0 ? transition(j, {}, &left) : run(j, {}, m, &left);
	auto got = load_saved(bytes, format, digest, cap, compiler, &right, &b);
	CHECK(ga1_wire::dump(ref.outcome) == ga1_wire::dump(got.outcome));
	CHECK(ga1_wire::dump(ref.outcome) ==
		ga1_wire::dump(load_saved(bytes, format, digest, cap, compiler).outcome));
	CHECK(ga1_wire::dump(ref.post.value_or(json{})) == ga1_wire::dump(got.post.value_or(json{})));
	REQUIRE(bool(ref.prepared) == bool(got.prepared));
	if (got.prepared) CHECK(got.prepared->saved == bytes);
	CHECK(left.artifact_hashes == right.artifact_hashes);
	CHECK(left.artifact_decodes == right.artifact_decodes);
	CHECK(right.builds == 0);
	REQUIRE(a.size() == b.size());
	for (size_t i = 0; i < a.size(); ++i)
		CHECK(ga1_wire::dump(ga1_wire::event_json(a[i])) == ga1_wire::dump(ga1_wire::event_json(b[i])));
}

} // namespace

TEST_CASE("GA1 byte loads match bound calls at every debit and publish only on success") {
	using namespace ga1;
	for (std::string fmt : {"packed", "varint", "tba1"}) {
		auto j = json::object();
		j.set("op", json::str("get_interpreter"));
		j.set("schema", json::str(SCHEMA));
		j.set("cap", json::integer(100000));
		j.set("text", json::str(rule));
		j.set("compiler", json::str(MULTILINE_COMPILER));
		j.set("format", json::str(fmt));
		auto plan = transition(j, {}).prepared;
		REQUIRE(plan);
		const auto& bytes = plan->saved;
		const auto& digest = plan->digest;
		const std::string compiler = MULTILINE_COMPILER, other = "test/1", invalid = "BAD";
		for (int64_t cap = -1; cap <= 3 + 2 * blocks(bytes.size()); ++cap)
			compare_loads(bytes, fmt, digest, cap, &compiler);
		compare_loads(bytes, fmt, digest, LOAD_CAP, &other);
		compare_loads(bytes, fmt, digest, LOAD_CAP, &invalid);
		compare_loads(bytes, fmt, std::string(64, '0'), LOAD_CAP);
		compare_loads(bytes, fmt, std::string(64, 'A'), LOAD_CAP);
		compare_loads(bytes, fmt, "", 0);
		compare_loads(bytes, fmt, "", LOAD_CAP);
		compare_loads(bytes, "unknown", digest, LOAD_CAP);
		compare_loads(bytes, fmt == "packed" ? "varint" : "packed", digest, LOAD_CAP);
		compare_loads(std::string(MAX_ARTIFACT_BYTES + 1, 'x'), fmt, digest, LOAD_CAP);
		for (size_t i = 0; i < bytes.size(); ++i) {
			auto cut = bytes.substr(0, i);
			compare_loads(cut, fmt, ga1_wire::sha256(cut), LOAD_CAP);
			auto changed = bytes;
			changed[i] ^= 0x55;
			compare_loads(changed, fmt, ga1_wire::sha256(changed), LOAD_CAP);
		}
		plan_table held;
		auto success = held.restore(bytes, fmt, digest);
		CHECK(ga1_wire::dump(success) == ga1_wire::dump(transition(
			load_request(bytes, fmt, digest, LOAD_CAP, nullptr), {}).outcome));
		REQUIRE(held.by_digest.size() == 1);
		auto prior = held.by_digest.begin()->second;
		probe seen;
		auto fail = held.restore(bytes + char(0xff), fmt, digest, &seen);
		CHECK(field(fail, "status") == "Unsupported");
		CHECK(seen.artifact_decodes == 0);
		REQUIRE(held.by_digest.size() == 1);
		CHECK(held.by_digest.begin()->second == prior);
		held.evict(digest);
		CHECK(held.by_digest.empty());
	}
}
