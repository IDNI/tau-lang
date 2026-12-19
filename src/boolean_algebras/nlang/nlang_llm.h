// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file nlang_llm.h
 * @brief The provider layer of the nlang oracle: which LLM API a query goes
 * to, the HTTP request that carries it and the text its reply holds.
 *
 * Nothing here opens a connection. `llm_query` in nlang_ba.cpp owns the
 * transport and calls these functions around it.
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__NLANG__NLANG_LLM_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__NLANG__NLANG_LLM_H__

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace idni::tau_lang {

/** @brief The wire protocol of the LLM endpoint. */
enum class llm_provider {
	openai,   ///< chat completions (`<endpoint>/chat/completions`)
	anthropic ///< Messages API (`<endpoint>/messages`)
};

/// The provider @p name spells (`openai`, `anthropic`), or nothing.
std::optional<llm_provider> llm_provider_from_name(std::string_view name);
/// The word @ref llm_provider_from_name reads back.
const char* llm_provider_name(llm_provider p);
/// `true` for `low`, `medium`, `high`, `xhigh` and `max`.
bool llm_effort_is_valid(std::string_view effort);
/// `true` for an endpoint a key may travel to: an https URL, or an http one
/// on this machine (localhost, 127.x.x.x, [::1]). Empty is the provider's.
bool llm_endpoint_is_valid(std::string_view endpoint);

/// The model an anthropic request names when none is configured.
inline constexpr const char* llm_default_anthropic_model = "claude-opus-5-5";
inline constexpr const char* llm_default_openai_endpoint =
	"https://api.openai.com/v1";
inline constexpr const char* llm_default_anthropic_endpoint =
	"https://api.anthropic.com/v1";
/// Default of `nlang-max-tokens`.
inline constexpr size_t llm_default_max_tokens = 16000;

/**
 * @brief The fields of the `nlang-*` LLM options. An empty text is "not
 * given", and @ref llm_config_from_env resolves its default.
 *
 * | member       | option             | environment |
 * |--------------|--------------------|-------------|
 * | `provider`   | `nlang-provider`   | `TAU_NLANG_PROVIDER`   |
 * | `endpoint`   | `nlang-endpoint`   | `TAU_NLANG_ENDPOINT`   |
 * | `model`      | `nlang-model`      | `TAU_NLANG_MODEL`      |
 * | `api_key`    | `nlang-api-key`    | `TAU_NLANG_API_KEY`, else, for the provider's own endpoint, its own (`OPENAI_API_KEY`, `ANTHROPIC_API_KEY`) |
 * | `effort`     | `nlang-effort`     | `TAU_NLANG_EFFORT`     |
 * | `max_tokens` | `nlang-max-tokens` | `TAU_NLANG_MAX_TOKENS` |
 * | `fallback`   | `nlang-fallback`   | `TAU_NLANG_FALLBACK`   |
 */
struct llm_options {
	std::string provider, endpoint, model, api_key, effort;
	size_t max_tokens = llm_default_max_tokens;
	bool fallback = true;
};

/// The options of this process, bound to the `nlang-*` options.
llm_options& nlang_llm_options();

/** @brief One resolved configuration: everything a request needs. */
struct llm_config {
	llm_provider provider = llm_provider::openai;
	std::string api_key;
	std::string endpoint;  ///< base URL, no trailing slash
	std::string model;     ///< empty: the request names none (openai only)
	size_t max_tokens = llm_default_max_tokens; ///< anthropic only
	std::string effort;    ///< empty: none sent (anthropic only)
	/// Ask the anthropic API to answer from another model when the
	/// named one declines the request.
	bool server_fallback = false;

	/// Without a key no query leaves the process.
	bool has_key() const { return !api_key.empty(); }
};

/** @brief An HTTP POST, ready for a transport. */
struct llm_http_request {
	std::string url;
	std::vector<std::string> headers; ///< `Name: value`
	std::string body;
};

/**
 * @brief Resolve a configuration: each option of @p opts when given, else
 * its default. The provider's own key variable is the one environment read,
 * and only for an endpoint on the provider's own host: a key the user did
 * not give for another endpoint never goes there.
 *
 * The provider, when the option names none, is `anthropic` when the text of
 * the endpoint contains `anthropic`, or when no endpoint is given and
 * `ANTHROPIC_API_KEY` is the only provider key, and `openai` otherwise. An
 * anthropic request needs a model, so it defaults to
 * @ref llm_default_anthropic_model; that default model alone
 * gets effort `low`, since not every model accepts it. The server-side
 * fallback applies to anthropic only. A `max_tokens` of 0 is the default.
 */
llm_config llm_config_from_env(const llm_options& opts = nlang_llm_options());

/// The request that puts @p prompt to the endpoint of @p cfg as one user
/// message.
llm_http_request llm_build_request(const llm_config& cfg,
	const std::string& prompt);

/**
 * @brief The answer text in @p response, the body of a successful reply.
 *
 * Empty when the reply holds no answer: it is not JSON, it is an error
 * object, it has no text, the model refused (anthropic `refusal`, openai
 * `content_filter`), or the reply was cut short at a length limit (openai
 * `length`, anthropic `max_tokens` or `model_context_window_exceeded`): a
 * truncated answer may say something else than the whole one would.
 * @p why then receives the reason.
 */
std::string llm_extract_text(llm_provider provider,
	const std::string& response, std::string* why = nullptr);

/// Whether @p response is a reply cut at `max_tokens`, the limit
/// `nlang-max-tokens` sets: an anthropic reply whose stop_reason says so.
/// An openai request names no such limit, so its replies never are.
bool llm_reply_cut_at_max_tokens(llm_provider provider,
	const std::string& response);

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__NLANG__NLANG_LLM_H__
