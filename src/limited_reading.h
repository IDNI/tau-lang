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
 * The parser reads a stream in two ways. It reads the text in order, asking
 * for its position (seekoff by 0 from the current one) before each
 * character it takes, which is where @p due is asked, and looking at the
 * next one (sgetc). And it reads back characters it has passed, a few at a
 * time, by a seek to their position (seekpos) and the reading of each in
 * turn (sbumpc): the name of a type it declares, the character at an
 * earlier set, the text of a node. Such a reading back must leave the
 * position of the reading in order where it was, as reading back the
 * parser's own copy of a text does, or the parser goes on reading from the
 * place it read back. The buffer therefore keeps both positions itself and
 * serves every character through underflow and uflow: a seekpos starts a
 * reading back, and the next seekoff or sgetc, which only the reading in
 * order asks, ends it.
 *
 * After the cut every position past it reads as the end of the text, so
 * the parser's tree, built from the characters it read, reads the same
 * text it parsed.
 */
class limited_reading_buf : public std::streambuf {
public:
	limited_reading_buf(const std::string& text, std::function<bool()> due)
		: due_(std::move(due)), text_(text.data()),
		  end_(static_cast<off_type>(text.size()))
	{
		// no get area: each character comes through underflow or uflow,
		// which know which of the two readings asks for it
		setg(nullptr, nullptr, nullptr);
	}
	/// Apply the same input boundaries as a parse from memory. The SDK's
	/// stream reader has no length cap and recognizes only one sentinel.
	/// End the buffer at the first boundary, then use real EOF for all
	/// endings, including a cut by the deadline or a missing delimiter.
	void bound_input(size_t length, int_type delimiter) {
		if (length && length < static_cast<size_t>(end_))
			end_ = static_cast<off_type>(length);
		if (!traits_type::eq_int_type(delimiter, traits_type::eof()))
			if (const char* p = traits_type::find(text_,
				static_cast<size_t>(end_), traits_type::to_char_type(delimiter)))
				end_ = static_cast<off_type>(p - text_);
	}
	/// Whether the text was cut short.
	bool stopped() const { return stopped_; }

protected:
	pos_type seekoff(off_type off, std::ios_base::seekdir dir,
		std::ios_base::openmode which) override
	{
		if (!(which & std::ios_base::in)) return pos_type(off_type(-1));
		// only the reading in order asks for its position
		back_.reset();
		if (dir == std::ios_base::cur && off == 0 && !stopped_
			&& here_ < end_ && due_())
		{
			// the character at here_ is the parser's last one
			stopped_ = true;
			end_ = here_ + 1;
		}
		const off_type to = dir == std::ios_base::beg ? off
			: dir == std::ios_base::cur ? here_ + off : end_ + off;
		if (to < 0 || to > end_) return pos_type(off_type(-1));
		here_ = to;
		return pos_type(to);
	}
	pos_type seekpos(pos_type to, std::ios_base::openmode which) override {
		const off_type p = to;
		if (!(which & std::ios_base::in) || p < 0)
			return pos_type(off_type(-1));
		// a reading back from p, which leaves here_ where it is; past
		// the end it reads the end of the text
		back_ = p;
		return p > end_ ? pos_type(off_type(-1)) : to;
	}
	// the next character of the reading in order, which sgetc asks for
	int_type underflow() override {
		back_.reset();
		return at(here_);
	}
	// the next character of the reading under way, taken
	int_type uflow() override {
		off_type& p = back_ ? *back_ : here_;
		const int_type c = at(p);
		if (!traits_type::eq_int_type(c, traits_type::eof())) ++p;
		return c;
	}

private:
	int_type at(off_type p) const {
		return p < end_ ? traits_type::to_int_type(text_[p])
			: traits_type::eof();
	}

	std::function<bool()> due_;
	const char* text_;
	off_type end_;
	// the position of the reading in order
	off_type here_ = 0;
	// the position of a reading back under way, if one is
	std::optional<off_type> back_;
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
		due_ = std::move(due);
		buf_.emplace(text_, due_);
		stream_.emplace(&*buf_);
	}
	limited_reading(const limited_reading&) = delete;
	limited_reading& operator=(const limited_reading&) = delete;

	/// Parses the text with @p parser and @p opts.
	template <typename Parser>
	auto parse(Parser& parser, typename Parser::parse_options opts) {
		if (!stream_) return parser.parse(text_.c_str(), text_.size(),
			opts);
		buf_->bound_input(opts.max_length, opts.eof);
		opts.max_length = 0;
		opts.eof = std::char_traits<char>::eof();
		return parser.parse(*stream_, opts);
	}
	/// Whether the parse stopped reading before the end of the text.
	bool stopped() const { return buf_ && buf_->stopped(); }
	/// The text this reading serves.
	const std::string& text() const { return text_; }
	/// Reads the text again from its start, for another parse of it. The
	/// result of an earlier parse must not be read after this.
	void restart() {
		if (!buf_) return;
		stream_.reset();
		buf_.emplace(text_, due_);
		stream_.emplace(&*buf_);
	}

private:
	const std::string& text_;
	std::function<bool()> due_;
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
/// With no deadline nothing bounds the line, but one that needs more memory
/// than there is (require_memory, a failed allocation) is rejected the same
/// way, and does not end tau.
template <typename F>
std::invoke_result_t<F> within_reading_deadline(
	std::optional<limits_state::clock::time_point> deadline,
	limit_kind& stopped, F&& f)
{
	stopped = limit_kind::none;
	if (!deadline && !limits().depth) {
		struct reading {
			reading() { reading_line = true; }
			~reading() { reading_line = false; }
		};
		try { reading here; return f(); }
		catch (const limit_reached& e) { stopped = e.kind; }
		catch (const std::bad_alloc&) { stopped = limit_kind::memory; }
		catch (...) {
			if (!handling_sat_solver_out_of_memory()) throw;
			stopped = limit_kind::memory;
		}
		// no command is open for the limit to stay reached in
		limits().reached = limit_kind::none;
		return limit_result<std::invoke_result_t<F>>(stopped);
	}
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
/// limit bounds the command or it can be cancelled; nothing otherwise, and
/// the parser reads the text from its own characters.
inline std::function<bool()> command_limits_due() {
	if (!limits_watched()) return {};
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
