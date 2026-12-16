// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file limited_reading.h
 * @brief The parser's reading of a text under a limit (global_limits.h).
 *
 * The parser checks no limit. Under one, tau hands it the text through a
 * @ref limited_reading, whose buffer asks whether the limit is reached each
 * time the parser takes a character, and ends the text there once it is.
 * The parser then stops reading at that character, by its own path for an
 * input that ended, and tau answers the limit after the parse returns: no
 * exception leaves through the parser, and a parse cut short is never read
 * as a parse of the whole text, since its caller checks the limit first.
 *
 * Only the reading stops early. The parser's report of the error in a text
 * cut short, and the tree it builds of a text read whole, run to their end.
 */

#ifndef __IDNI__TAU__LIMITED_READING_H__
#define __IDNI__TAU__LIMITED_READING_H__

#include <chrono>
#include <functional>
#include <ios>
#include <istream>
#include <optional>
#include <streambuf>
#include <string>
#include <utility>

#include "global_limits.h"

namespace idni::tau_lang {

/**
 * @brief A read-only buffer over a text that ends the text at the character
 * the parser takes when @p due answers true.
 *
 * The parser asks a stream for its position (seekoff by 0 from the current
 * one) before each character it takes, which is where @p due is asked.
 * After the cut every position past it reads as the end of the text, so
 * the parser's tree, built from the characters it read, reads the same
 * text it parsed.
 */
class limited_reading_buf : public std::streambuf {
public:
	limited_reading_buf(const std::string& text, std::function<bool()> due)
		: due_(std::move(due))
	{
		// the parser only reads: the get area is the text itself
		char* b = const_cast<char*>(text.data());
		setg(b, b, b + text.size());
		end_ = static_cast<off_type>(text.size());
	}
	/// Whether the text was cut short.
	bool stopped() const { return stopped_; }

protected:
	pos_type seekoff(off_type off, std::ios_base::seekdir dir,
		std::ios_base::openmode which) override
	{
		if (!(which & std::ios_base::in)) return pos_type(off_type(-1));
		const off_type here = gptr() - eback();
		if (dir == std::ios_base::cur && off == 0 && !stopped_
			&& here < end_ && due_())
		{
			// the character at here is the parser's last one
			stopped_ = true;
			end_ = here + 1;
			setg(eback(), gptr(), eback() + end_);
		}
		const off_type to = dir == std::ios_base::beg ? off
			: dir == std::ios_base::cur ? here + off : end_ + off;
		return seekpos(pos_type(to), which);
	}
	pos_type seekpos(pos_type to, std::ios_base::openmode which) override {
		const off_type p = to;
		if (!(which & std::ios_base::in) || p < 0 || p > end_)
			return pos_type(off_type(-1));
		setg(eback(), eback() + p, eback() + end_);
		return to;
	}
	int_type underflow() override { return traits_type::eof(); }

private:
	std::function<bool()> due_;
	off_type end_ = 0;
	bool stopped_ = false;
};

/**
 * @brief The text of one parse, read through a @ref limited_reading_buf
 * when @p due is given, else from the text's own characters.
 *
 * It must outlive the result of the parse, which reads the text through it.
 */
class limited_reading {
public:
	explicit limited_reading(const std::string& text,
		std::function<bool()> due = {}) : text_(text)
	{
		if (!due) return;
		buf_.emplace(text_, std::move(due));
		stream_.emplace(&*buf_);
	}
	limited_reading(const limited_reading&) = delete;
	limited_reading& operator=(const limited_reading&) = delete;

	/// Parses the text with @p parser and @p opts.
	template <typename Parser>
	auto parse(Parser& parser, typename Parser::parse_options opts) {
		if (!stream_) return parser.parse(text_.c_str(), text_.size(),
			opts);
		return parser.parse(*stream_, opts);
	}
	/// Whether the parse stopped reading before the end of the text.
	bool stopped() const { return buf_ && buf_->stopped(); }

private:
	const std::string& text_;
	std::optional<limited_reading_buf> buf_;
	std::optional<std::istream> stream_;
};

/// What a parse asks at each character to stop at @p deadline; nothing
/// without one.
inline std::function<bool()> deadline_due(
	std::optional<std::chrono::steady_clock::time_point> deadline)
{
	if (!deadline) return {};
	return [d = *deadline] { return std::chrono::steady_clock::now() >= d; };
}

/// Convert and type the parsed REPL line under the deadline that began
/// before parsing. A limit here rejects the whole line, just as a limit
/// during parsing does. The caller restores the session on either error.
template <typename F>
std::invoke_result_t<F> within_reading_deadline(
	std::optional<limits_state::clock::time_point> deadline,
	limit_kind& stopped, F&& f)
{
	stopped = limit_kind::none;
	if (!deadline && !limits().depth) return f();
	limits_scope reading(deadline.value_or(limits_state::clock::time_point::max()));
	auto result = within_limits([&] {
		check_limits();
		auto value = f();
		check_limits();
		return value;
	});
	stopped = limits_scope::reached();
	return result;
}

/// What a parse in a command asks at each character (limits_due) when a
/// limit bounds the command; nothing otherwise, and the parser reads the
/// text from its own characters.
inline std::function<bool()> command_limits_due() {
	if (!limits_bound()) return {};
	return [] { return limits_due(); };
}

/// Answers the limit that stopped the reading of @p text (limit_reached),
/// so that no caller reads the parse of a text cut short; nothing when the
/// reading ended with the text.
inline void answer_stopped_reading(const limited_reading& text) {
	if (!text.stopped()) return;
	const limit_kind k = limits().reached;
	reach_limit(k != limit_kind::none ? k : limit_kind::time);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__LIMITED_READING_H__
