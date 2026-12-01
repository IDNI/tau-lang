// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"
#include "tau_pack.h"
#include "boolean_algebras/nlang/nlang_llm.h"
#include "format/json/json.h"

using namespace idni::tau_lang;
namespace json = idni::format::json;

namespace {

// The provider key variables the resolver reads, cleared for the life of one
// case and put back afterwards, so a key exported in the shell never reaches
// a case.
struct clean_llm_env {
	static constexpr const char* vars[] = {
		"OPENAI_API_KEY", "ANTHROPIC_API_KEY", "TAU_NLANG_API_KEY" };
	std::vector<std::pair<std::string, std::optional<std::string>>> saved;
	clean_llm_env() {
		for (const char* v : vars) {
			auto old = test_env(v);
			old.print_pending();
			REQUIRE(old.has_value());
			saved.emplace_back(v, old.value());
			unsetenv(v);
		}
	}
	~clean_llm_env() {
		for (const auto& [k, v] : saved)
			if (v) setenv(k.c_str(), v->c_str(), 1);
			else unsetenv(k.c_str());
	}
};

bool has_header(const llm_http_request& r, const std::string& h) {
	return std::find(r.headers.begin(), r.headers.end(), h)
		!= r.headers.end();
}

const json::tree& parsed(const std::string& s) {
	auto r = json::tree::get(std::string_view(s));
	REQUIRE(!r.has_error());
	REQUIRE(r.has_value());
	return json::tree::get(r.value());
}

// the member @p key of object @p v
const json::tree* find(const json::tree& v, const char* key) {
	tref m = v.find(key);
	return m ? &json::tree::get(m) : nullptr;
}

std::string str_member(const json::tree& v, const char* key) {
	const json::tree* m = find(v, key);
	REQUIRE(m);
	REQUIRE(m->is_string());
	return m->get_string();
}

llm_config anthropic_default() {
	return { llm_provider::anthropic, "sk-ant", "https://api.anthropic.com/v1",
		"claude-opus-5-5", 16000, "low", true };
}

} // namespace

TEST_SUITE("nlang llm: configuration") {

TEST_CASE("nothing given: openai, default endpoint, no model, no key") {
	clean_llm_env env;
	const llm_config c = llm_config_from_env(llm_options{});
	CHECK(c.provider == llm_provider::openai);
	CHECK(c.endpoint == "https://api.openai.com/v1");
	CHECK(c.model.empty());
	CHECK(c.api_key.empty());
	CHECK(!c.has_key());
	CHECK(c.effort.empty());
	CHECK(c.max_tokens == 16000);
	CHECK(!c.server_fallback);
}

TEST_CASE("the openai key is the option, else OPENAI_API_KEY") {
	clean_llm_env env;
	setenv("OPENAI_API_KEY", "sk-openai", 1);
	CHECK(llm_config_from_env(llm_options{}).api_key == "sk-openai");
	llm_options o;
	o.api_key = "sk-tau";
	CHECK(llm_config_from_env(o).api_key == "sk-tau");
}

TEST_CASE("the provider's key goes to its own endpoint only") {
	clean_llm_env env;
	setenv("OPENAI_API_KEY", "sk-openai", 1);
	llm_options o;
	CHECK(llm_config_from_env(o).api_key == "sk-openai");
	o.endpoint = "https://API.openai.com/v1/";
	CHECK(llm_config_from_env(o).api_key == "sk-openai");
	for (const char* other : { "https://proxy.example/v1",
		"http://localhost:8080/v1", "https://api.openai.com.example/v1",
		"https://api.openai.com@proxy.example/v1" })
	{
		CAPTURE(other);
		o.endpoint = other;
		CHECK(!llm_config_from_env(o).has_key());
	}
	o.api_key = "sk-given";
	CHECK(llm_config_from_env(o).api_key == "sk-given");
}

TEST_CASE("the anthropic key goes to the anthropic host only") {
	clean_llm_env env;
	setenv("ANTHROPIC_API_KEY", "sk-ant", 1);
	llm_options o;
	o.endpoint = "https://api.anthropic.com/v1";
	CHECK(llm_config_from_env(o).api_key == "sk-ant");
	// the provider is still guessed from the text, but the key stays home
	o.endpoint = "https://proxy.example/anthropic/v1";
	const llm_config c = llm_config_from_env(o);
	CHECK(c.provider == llm_provider::anthropic);
	CHECK(!c.has_key());
}

TEST_CASE("an endpoint is https, or http on this machine") {
	for (const char* ok : { "", "https://api.openai.com/v1",
		"https://host.example.com/v1?api-version=2026-01&x=a+b",
		"http://localhost:8080/v1", "http://127.0.0.1:4000/v1",
		"http://[::1]:4000/v1", "HTTPS://api.anthropic.com/v1" })
	{
		CAPTURE(ok);
		CHECK(llm_endpoint_is_valid(ok));
	}
	for (const char* bad : { "http://example.com/v1",
		"http://localhost.example.com/v1", "http://127.0.0.1@example.com/v1",
		"http://127.example.com/v1",
		"ftp://example.com/v1", "file:///etc/passwd", "api.openai.com/v1",
		"https:///v1" })
	{
		CAPTURE(bad);
		CHECK_FALSE(llm_endpoint_is_valid(bad));
	}
}

TEST_CASE("an empty key variable reads as no key") {
	clean_llm_env env;
	setenv("OPENAI_API_KEY", "", 1);
	CHECK(!llm_config_from_env(llm_options{}).has_key());
}

TEST_CASE("ANTHROPIC_API_KEY as the only key selects anthropic") {
	clean_llm_env env;
	setenv("ANTHROPIC_API_KEY", "sk-ant", 1);
	const llm_config c = llm_config_from_env(llm_options{});
	CHECK(c.provider == llm_provider::anthropic);
	CHECK(c.api_key == "sk-ant");
	CHECK(c.endpoint == "https://api.anthropic.com/v1");
	CHECK(c.model == "claude-opus-5-5");
	CHECK(c.effort == "low");
	CHECK(c.max_tokens == 16000);
	CHECK(c.server_fallback);
}

TEST_CASE("a key given as an option does not undo the detection") {
	clean_llm_env env;
	setenv("ANTHROPIC_API_KEY", "sk-ant", 1);
	llm_options o;
	o.api_key = "sk-ant-other";
	const llm_config c = llm_config_from_env(o);
	CHECK(c.provider == llm_provider::anthropic);
	CHECK(c.api_key == "sk-ant-other");
}

TEST_CASE("ANTHROPIC_API_KEY beside another key leaves openai") {
	clean_llm_env env;
	setenv("ANTHROPIC_API_KEY", "sk-ant", 1);
	setenv("OPENAI_API_KEY", "sk-openai", 1);
	const llm_config c = llm_config_from_env(llm_options{});
	CHECK(c.provider == llm_provider::openai);
	CHECK(c.api_key == "sk-openai");
}

TEST_CASE("an anthropic endpoint selects anthropic") {
	clean_llm_env env;
	llm_options o;
	o.endpoint = "https://api.anthropic.com/v1";
	o.api_key = "sk-tau";
	const llm_config c = llm_config_from_env(o);
	CHECK(c.provider == llm_provider::anthropic);
	CHECK(c.api_key == "sk-tau");
}

TEST_CASE("a provider option wins over detection") {
	clean_llm_env env;
	setenv("ANTHROPIC_API_KEY", "sk-ant", 1);
	llm_options o;
	o.provider = "openai";
	const llm_config c = llm_config_from_env(o);
	CHECK(c.provider == llm_provider::openai);
	// the key of the other provider is not this provider's key
	CHECK(!c.has_key());
}

TEST_CASE("a provider word that names no provider leaves detection") {
	clean_llm_env env;
	setenv("ANTHROPIC_API_KEY", "sk-ant", 1);
	llm_options o;
	o.provider = "nobody";
	CHECK(llm_config_from_env(o).provider == llm_provider::anthropic);
}

TEST_CASE("a model named by the user gets no effort") {
	clean_llm_env env;
	setenv("ANTHROPIC_API_KEY", "sk-ant", 1);
	llm_options o;
	o.model = "claude-haiku-4-5";
	const llm_config c = llm_config_from_env(o);
	CHECK(c.model == "claude-haiku-4-5");
	CHECK(c.effort.empty());
	CHECK(c.server_fallback);
}

TEST_CASE("an effort applies to a named model") {
	clean_llm_env env;
	setenv("ANTHROPIC_API_KEY", "sk-ant", 1);
	llm_options o;
	o.model = "claude-sonnet-5-5";
	o.effort = "high";
	const llm_config c = llm_config_from_env(o);
	CHECK(c.effort == "high");
	CHECK(c.server_fallback);
}

TEST_CASE("the fallback option off switches the fallback off") {
	clean_llm_env env;
	setenv("ANTHROPIC_API_KEY", "sk-ant", 1);
	llm_options o;
	o.fallback = false;
	CHECK(!llm_config_from_env(o).server_fallback);
}

TEST_CASE("another endpoint keeps the fallback") {
	clean_llm_env env;
	llm_options o;
	o.provider = "anthropic";
	o.endpoint = "https://proxy.example/v1";
	const llm_config c = llm_config_from_env(o);
	CHECK(c.provider == llm_provider::anthropic);
	CHECK(c.effort == "low");
	CHECK(c.server_fallback);
}

TEST_CASE("openai gets no fallback") {
	clean_llm_env env;
	llm_options o;
	o.provider = "openai";
	CHECK(!llm_config_from_env(o).server_fallback);
}

TEST_CASE("the max tokens option is read, and zero keeps the default") {
	clean_llm_env env;
	llm_options o;
	o.max_tokens = 2048;
	CHECK(llm_config_from_env(o).max_tokens == 2048);
	o.max_tokens = 0;
	CHECK(llm_config_from_env(o).max_tokens == 16000);
}

TEST_CASE("a trailing slash of the endpoint is dropped") {
	clean_llm_env env;
	llm_options o;
	o.endpoint = "https://api.openai.com/v1/";
	CHECK(llm_config_from_env(o).endpoint == "https://api.openai.com/v1");
}

TEST_CASE("provider and effort words") {
	CHECK(llm_provider_from_name("openai") == llm_provider::openai);
	CHECK(llm_provider_from_name("anthropic") == llm_provider::anthropic);
	CHECK(!llm_provider_from_name("Anthropic "));
	CHECK(!llm_provider_from_name(""));
	CHECK(std::string(llm_provider_name(llm_provider::anthropic))
		== "anthropic");
	CHECK(std::string(llm_provider_name(llm_provider::openai)) == "openai");
	for (const char* e : { "low", "medium", "high", "xhigh", "max" })
		CHECK(llm_effort_is_valid(e));
	CHECK(!llm_effort_is_valid("extreme"));
	CHECK(!llm_effort_is_valid(""));
}

}

TEST_SUITE("nlang llm: request") {

TEST_CASE("openai request: url, headers and body") {
	const llm_config c{ llm_provider::openai, "sk-openai",
		"https://api.openai.com/v1", "gpt-x", 16000, "", false };
	const llm_http_request r = llm_build_request(c, "hello");
	CHECK(r.url == "https://api.openai.com/v1/chat/completions");
	CHECK(r.headers.size() == 2);
	CHECK(has_header(r, "Content-Type: application/json"));
	CHECK(has_header(r, "Authorization: Bearer sk-openai"));
	const json::tree& b = parsed(r.body);
	CHECK(str_member(b, "model") == "gpt-x");
	const json::tree* t = find(b, "temperature");
	REQUIRE(t);
	CHECK(static_cast<size_t>(t->get_number()) == 0);
	CHECK(!b.find("max_tokens"));
	const json::tree* m = find(b, "messages");
	REQUIRE(m);
	REQUIRE(m->is_array());
	REQUIRE(m->children_size() == 1);
	CHECK(str_member((*m)[0], "role") == "user");
	CHECK(str_member((*m)[0], "content") == "hello");
}

TEST_CASE("openai request names no model when none is configured") {
	const llm_config c{ llm_provider::openai, "k",
		"https://api.openai.com/v1", "", 16000, "", false };
	CHECK(!parsed(llm_build_request(c, "p").body).find("model"));
}

TEST_CASE("anthropic request: url, headers and body") {
	const llm_http_request r = llm_build_request(anthropic_default(), "hello");
	CHECK(r.url == "https://api.anthropic.com/v1/messages");
	CHECK(r.headers.size() == 4);
	CHECK(has_header(r, "Content-Type: application/json"));
	CHECK(has_header(r, "x-api-key: sk-ant"));
	CHECK(has_header(r, "anthropic-version: 2023-06-01"));
	CHECK(has_header(r, "anthropic-beta: server-side-fallback-2026-07-01"));
	const json::tree& b = parsed(r.body);
	CHECK(str_member(b, "model") == "claude-opus-5-5");
	CHECK(str_member(b, "fallbacks") == "default");
	const json::tree* mt = find(b, "max_tokens");
	REQUIRE(mt);
	CHECK(static_cast<size_t>(mt->get_number()) == 16000);
	const json::tree* oc = find(b, "output_config");
	REQUIRE(oc);
	CHECK(str_member(*oc, "effort") == "low");
	// current models reject both
	CHECK(!b.find("temperature"));
	CHECK(!b.find("thinking"));
	const json::tree* m = find(b, "messages");
	REQUIRE(m);
	REQUIRE(m->children_size() == 1);
	CHECK(str_member((*m)[0], "role") == "user");
	CHECK(str_member((*m)[0], "content") == "hello");
}

TEST_CASE("max_tokens is spelled as an integer whatever its size") {
	for (size_t n : { size_t(1), size_t(16000), size_t(100000),
		size_t(200000), size_t(1000000), size_t(128000) })
	{
		llm_config c = anthropic_default();
		c.max_tokens = n;
		const std::string body = llm_build_request(c, "p").body;
		CAPTURE(body);
		CHECK(body.find("\"max_tokens\":" + std::to_string(n) + ",")
			!= std::string::npos);
	}
}

TEST_CASE("anthropic request without effort and fallback sends neither") {
	llm_config c = anthropic_default();
	c.model = "claude-haiku-4-5";
	c.effort.clear();
	c.server_fallback = false;
	const llm_http_request r = llm_build_request(c, "p");
	CHECK(r.headers.size() == 3);
	const json::tree& b = parsed(r.body);
	CHECK(!b.find("output_config"));
	CHECK(!b.find("fallbacks"));
}

TEST_CASE("the prompt survives the body: quotes, backslash, controls, utf-8") {
	const std::string prompt =
		std::string("a \"q\" \\ back\nline\ttab\r") + '\x01' + '\x1f'
		+ " caf\xc3\xa9";
	for (const llm_config& c : { anthropic_default(), llm_config{
		llm_provider::openai, "k", "https://api.openai.com/v1", "", 1,
		"", false } })
	{
		const std::string body = llm_build_request(c, prompt).body;
		// no raw control character may reach the wire
		for (char ch : body)
			CHECK(static_cast<unsigned char>(ch) >= 0x20);
		const json::tree& b = parsed(body);
		CHECK(str_member((*find(b, "messages"))[0], "content") == prompt);
	}
}

}

TEST_SUITE("nlang llm: reply") {

TEST_CASE("openai reply: choices[0].message.content") {
	const std::string r = R"({"id":"x","choices":[{"index":0,"message":)"
		R"({"role":"assistant","content":"YES"},"finish_reason":"stop"}]})";
	CHECK(llm_extract_text(llm_provider::openai, r) == "YES");
}

TEST_CASE("openai reply: reasoning_content after content is not the answer") {
	const std::string r = R"({"choices":[{"message":{"content":"NO",)"
		R"("reasoning_content":"the \"content\": \"YES\" trap"}}]})";
	CHECK(llm_extract_text(llm_provider::openai, r) == "NO");
}

TEST_CASE("openai reply: escapes are decoded") {
	const std::string r = R"({"choices":[{"message":{"content":)"
		R"("a \"b\"\nc é \\"}}]})";
	CHECK(llm_extract_text(llm_provider::openai, r)
		== "a \"b\"\nc \xc3\xa9 \\");
}

TEST_CASE("openai reply: an error object is no answer") {
	std::string why;
	const std::string r = R"({"error":{"message":"bad key","type":"x"}})";
	CHECK(llm_extract_text(llm_provider::openai, r, &why).empty());
	CHECK(why.find("bad key") != std::string::npos);
}

TEST_CASE("openai reply: a null error member is not an error") {
	const std::string r = R"({"error":null,"choices":[{"message":)"
		R"({"content":"YES"}}]})";
	CHECK(llm_extract_text(llm_provider::openai, r) == "YES");
}

TEST_CASE("openai reply: a null content is no answer") {
	std::string why;
	const std::string r = R"({"choices":[{"message":{"content":null}}]})";
	CHECK(llm_extract_text(llm_provider::openai, r, &why).empty());
	CHECK(!why.empty());
}

TEST_CASE("anthropic reply: text after a thinking block") {
	const std::string r = R"({"type":"message","role":"assistant","content":[)"
		R"({"type":"thinking","thinking":"","signature":"s"},)"
		R"({"type":"text","text":"YES"}],"stop_reason":"end_turn"})";
	CHECK(llm_extract_text(llm_provider::anthropic, r) == "YES");
}

TEST_CASE("anthropic reply: text blocks are concatenated") {
	const std::string r = R"({"content":[{"type":"text","text":"a \"b\""},)"
		R"({"type":"text","text":"\nc"}],"stop_reason":"end_turn"})";
	CHECK(llm_extract_text(llm_provider::anthropic, r) == "a \"b\"\nc");
}

TEST_CASE("anthropic reply: a refusal is no answer") {
	std::string why;
	const std::string r = R"({"content":[{"type":"text","text":"I cannot"}],)"
		R"("stop_reason":"refusal"})";
	CHECK(llm_extract_text(llm_provider::anthropic, r, &why).empty());
	CHECK(why.find("refusal") != std::string::npos);
}

// A reply cut at max_tokens met the limit nlang-max-tokens sets, which
// llm_query reports as that limit, not as a reply without an answer.
TEST_CASE("a reply cut at max_tokens is recognized as such") {
	const std::string cut = R"({"content":[{"type":"text","text":"YE"}],)"
		R"("stop_reason":"max_tokens"})";
	CHECK(llm_reply_cut_at_max_tokens(llm_provider::anthropic, cut));
	for (const char* r : {
		R"({"content":[{"type":"text","text":"YES"}],)"
			R"("stop_reason":"end_turn"})",
		R"({"content":[],"stop_reason":"refusal"})",
		R"({"stop_reason":7})", "{}", "not json", "" })
		CHECK(!llm_reply_cut_at_max_tokens(llm_provider::anthropic, r));
	// an openai request names no max_tokens, so no reply meets it
	CHECK(!llm_reply_cut_at_max_tokens(llm_provider::openai, cut));
}

TEST_CASE("anthropic reply: a reply cut at max_tokens is no answer") {
	std::string why;
	const std::string r = R"({"content":[{"type":"text","text":"YE"}],)"
		R"("stop_reason":"max_tokens"})";
	CHECK(llm_extract_text(llm_provider::anthropic, r, &why).empty());
	CHECK(why.find("max_tokens") != std::string::npos);
}

TEST_CASE("anthropic reply: a reply cut at the context window is no answer") {
	std::string why;
	const std::string r = R"({"content":[{"type":"text","text":"YE"}],)"
		R"("stop_reason":"model_context_window_exceeded"})";
	CHECK(llm_extract_text(llm_provider::anthropic, r, &why).empty());
	CHECK(why.find("model_context_window_exceeded") != std::string::npos);
}

TEST_CASE("openai reply: a reply cut at the length limit is no answer") {
	for (const char* stop : { "length", "content_filter" }) {
		CAPTURE(stop);
		std::string why;
		const std::string r = std::string(R"({"choices":[{"message":)"
			R"({"content":"{\"op\":\"atom\""},"finish_reason":")")
			+ stop + "\"}]}";
		CHECK(llm_extract_text(llm_provider::openai, r, &why).empty());
		CHECK(why.find(stop) != std::string::npos);
	}
	const std::string done = R"({"choices":[{"message":{"content":"NO"},)"
		R"("finish_reason":"stop"}]})";
	CHECK(llm_extract_text(llm_provider::openai, done) == "NO");
}

TEST_CASE("anthropic reply: an error object is no answer") {
	std::string why;
	const std::string r = R"({"type":"error","error":{"type":)"
		R"("invalid_request_error","message":"model: not found"}})";
	CHECK(llm_extract_text(llm_provider::anthropic, r, &why).empty());
	CHECK(why.find("model: not found") != std::string::npos);
}

TEST_CASE("anthropic reply: no text block is no answer") {
	std::string why;
	const std::string r = R"({"content":[{"type":"thinking","thinking":""}],)"
		R"("stop_reason":"end_turn"})";
	CHECK(llm_extract_text(llm_provider::anthropic, r, &why).empty());
	CHECK(!why.empty());
}

TEST_CASE("an error given as a string is its own reason") {
	std::string why;
	CHECK(llm_extract_text(llm_provider::openai,
		R"({"error":"quota exceeded"})", &why).empty());
	CHECK(why == "quota exceeded");
}

TEST_CASE("an error object without a message is a generic error") {
	std::string why;
	CHECK(llm_extract_text(llm_provider::openai,
		R"({"error":{"code":429}})", &why).empty());
	CHECK(why == "the endpoint reported an error");
}

TEST_CASE("openai reply: choices that hold no message content") {
	for (const char* r : { R"({"choices":{}})", R"({"choices":[{}]})",
		R"({"choices":[{"message":{"content":""}}]})" })
	{
		std::string why;
		CHECK(llm_extract_text(llm_provider::openai, r, &why).empty());
		CHECK(!why.empty());
	}
}

TEST_CASE("anthropic reply: a text block needs its type and its text") {
	std::string why;
	const std::string r = R"({"content":[{"type":"text"},)"
		R"({"type":"tool_use","text":"YES"}],"stop_reason":"end_turn"})";
	CHECK(llm_extract_text(llm_provider::anthropic, r, &why).empty());
	CHECK(why == "the reply has no text block");
}

TEST_CASE("no answer without a reason pointer") {
	CHECK(llm_extract_text(llm_provider::openai, "{}").empty());
	CHECK(llm_extract_text(llm_provider::anthropic, "not json").empty());
}

TEST_CASE("garbage is no answer for either provider") {
	for (llm_provider p : { llm_provider::openai, llm_provider::anthropic })
		for (const char* r : { "", "<html>502</html>", "{\"content\":",
			"[]", "42", "{}", "{\"choices\":[]}", "{\"content\":{}}" })
		{
			std::string why;
			CHECK(llm_extract_text(p, r, &why).empty());
			CHECK(!why.empty());
		}
}

}

TEST_SUITE("nlang llm: decomposition") {

TEST_CASE("a nested object becomes the formula it spells") {
	const std::string r = R"({"op":"and","left":{"op":"atom","text":"a \"b\""},)"
		R"("right":{"op":"not","inner":{"op":"or","left":)"
		R"({"op":"atom","text":"c"},"right":{"op":"atom","text":"d"}}}})";
	auto f = llm_parse_decomposition(r);
	REQUIRE(f);
	CHECK(f->to_string() == "(a \"b\") and (not ((c) or (d)))");
}

TEST_CASE("prose and a code fence around the object are skipped") {
	auto f = llm_parse_decomposition(
		"Here it is:\n```json\n{ \"op\" : \"atom\", \"text\" : \"x\" }\n```");
	REQUIRE(f);
	CHECK(f->to_string() == "x");
}

TEST_CASE("a text holding the key of another field is not that field") {
	auto f = llm_parse_decomposition(
		R"({"text":"the \"op\":\"not\" trap","op":"atom"})");
	REQUIRE(f);
	CHECK(f->to_string() == "the \"op\":\"not\" trap");
}

TEST_CASE("braces in the prose before the object are skipped") {
	for (const char* r : {
		R"(Here is {the format}: {"op":"atom","text":"x"})",
		R"(Unclosed { brace: {"op":"atom","text":"x"})",
		R"({"op":"xor"} then {"op":"atom","text":"x"})",
		R"({"note":"not a node"}
{"op":"atom","text":"x"})" })
	{
		CAPTURE(r);
		auto f = llm_parse_decomposition(r);
		REQUIRE(f);
		CHECK(f->to_string() == "x");
	}
}

TEST_CASE("a reply that spells no formula gives none") {
	for (const char* r : { "", "no json here", "{\"op\":\"and\"}",
		"{\"op\":\"xor\"}", "{\"op\":\"atom\"}", "{\"op\":\"not\",",
		"{\"op\":\"not\",\"inner\":\"x\"}", "{op: atom}",
		"{\"op\":\"atom\",\"text\":\"\"}",
		"{\"op\":\"atom\",\"text\":\" \\n\"}",
		"{\"op\":\"atom\",\"text\":7}", "{\"op\":1}", "{}",
		"Here is {the format}." })
	{
		CAPTURE(r);
		CHECK(!llm_parse_decomposition(r));
	}
}

// A node that is not well formed is not replaced by the statement, which
// would change the meaning ("(a) or (S)" for S), nor dropped: the whole
// reply spells nothing, and an object inside it is not tried as an answer.
TEST_CASE("one malformed node anywhere makes the whole reply spell nothing") {
	for (const char* r : {
		R"({"op":"or","left":{"op":"atom","text":"a"},"right":{"op":"?"}})",
		R"({"op":"and","left":{"op":"atom","text":"a"}})",
		R"({"op":"and","left":"a","right":{"op":"atom","text":"b"}})",
		R"({"op":"not","inner":[{"op":"atom","text":"a"}]})",
		R"({"op":"not","inner":{"op":"not","inner":{"op":"and",)"
		R"("left":{"op":"atom","text":"a"},"right":{"op":"atom"}}}})",
		R"({"op":"or","left":{"op":"atom","text":"a"},)"
		R"("right":{"op":"atom","text":""}})" })
	{
		CAPTURE(r);
		CHECK(!llm_parse_decomposition(r));
	}
}

TEST_CASE("a nested decomposition is read operand by operand") {
	constexpr size_t deep = 200;
	std::string r;
	for (size_t i = 0; i != deep; ++i)
		r += i % 2 ? R"({"op":"not","inner":)"
			: R"({"op":"and","left":{"op":"atom","text":"b"},"right":)";
	r += R"({"op":"atom","text":"a"})";
	r += std::string(deep, '}');
	auto f = llm_parse_decomposition(r);
	REQUIRE(f);
	std::string expected = "a";
	for (size_t i = deep; i-- != 0; )
		expected = i % 2 ? "not (" + expected + ")"
			: "(b) and (" + expected + ")";
	CHECK(f->to_string() == expected);
}

}

TEST_SUITE("nlang llm: yes or no") {

TEST_CASE("a bare yes or no is the answer") {
	for (const char* r : { "YES", "yes", "Yes", "yEs", "YES.", "yes!",
		"  Yes\n", "\tyes.\r\n", "**YES**", "**Yes.**", "**yes**.",
		"\"yes\"", "'Yes'", "`YES`", "_yes_" })
	{
		CAPTURE(r);
		CHECK(llm_parse_yes_no(r) == std::optional<bool>{ true });
	}
	for (const char* r : { "NO", "no", "No.", "no!", " NO \n", "**No**",
		"\"NO.\"", "`no`" })
	{
		CAPTURE(r);
		CHECK(llm_parse_yes_no(r) == std::optional<bool>{ false });
	}
}

// A word that only begins the reply, or stands among other words, could
// be hedged or reversed by the rest: the reply is no answer.
TEST_CASE("a reply that is more than a bare yes or no is none") {
	for (const char* r : {
		"I cannot answer with only YES or NO",
		"No further detail is given, but it is not a contradiction",
		"Yes, but only if it rains.",
		"No, it is not.",
		"YES. Actually no.",
		"Answer: YES",
		"YES or NO",
		"yes no",
		"Yes?",
		"Yes..",
		"yes.!",
		"Yesterday",
		"Nope",
		"Not",
		"N/A",
		"y",
		"",
		"   ",
		"**",
		"yes\nno",
		"\"yes\" or \"no\"" })
	{
		CAPTURE(r);
		CHECK(!llm_parse_yes_no(r).has_value());
	}
}

}

TEST_SUITE("nlang llm: oracle cache") {

// Nothing listens on port 1, so every query fails at once and gets no answer.
TEST_CASE("a query that gets no answer is not cached") {
	clean_llm_env env;
	const llm_options saved = nlang_llm_options();
	const size_t saved_timeout = nlang_http_timeout_sec;
	nlang_llm_options() = {};
	nlang_llm_options().provider = "openai";
	nlang_llm_options().endpoint = "http://127.0.0.1:1/v1";
	nlang_llm_options().api_key = "sk-test";
	nlang_http_timeout_sec = 5;
	llm_clear_cache();
	REQUIRE(llm_cache_size() == 0);

	CHECK(llm_is_empty("it rains").has_error());
	CHECK(llm_is_universal("it rains").has_error());
	CHECK(llm_equivalent("it rains", "it pours").has_error());
	CHECK(llm_stronger_statement("it rains").has_error());
	CHECK(llm_decompose("it rains and it pours").has_error());
	CHECK(llm_cache_size() == 0);

	nlang_http_timeout_sec = saved_timeout;
	nlang_llm_options() = saved;
}

}
