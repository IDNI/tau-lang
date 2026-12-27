// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BA_CONSTANTS_TMPL_H__
#define __IDNI__TAU__BA_CONSTANTS_TMPL_H__

#include "ba_types.h"
#include "ba_constants.h"

namespace idni::tau_lang {

// -----------------------------------------------------------------------------
// BA constants

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "ba_constants"

template <NodeType node>
typename ba_constants<node>::constant_pool& ba_constants<node>::C() {
	static constant_pool* c = new constant_pool();
	return *c;
}

template <NodeType node>
std::vector<size_t>& ba_constants<node>::free_ids() {
	static std::vector<size_t>* f = new std::vector<size_t>();
	return *f;
}

template <NodeType node>
std::mutex& ba_constants<node>::mutex() {
	static std::mutex* m = new std::mutex();
	return *m;
}

template <NodeType node>
typename ba_constants<node>::pool_index& ba_constants<node>::index_() {
	static pool_index* i = new pool_index();
	return *i;
}

template <NodeType node>
void ba_constants<node>::forget_built_nodes() {
	// A gc callback runs after every sweep, collect() or not, and for
	// tree::clear_caches(): dropping a cached node is safe either way.
	static const bool registered = [] {
		std::unique_lock lock(bintree<node>::mutex());
		bintree<node>::gc_callbacks.push_back(
			[](const std::unordered_set<tref>& kept) {
				std::lock_guard lock(mutex());
				for (slot& s : C())
					if (s.built && !kept.contains(s.built))
						s.built = nullptr;
			});
		return true;
	}();
	(void)registered;
}

template <NodeType node>
void ba_constants<node>::collect(const std::unordered_set<tref>& survivors) {
	// destroyed after the lock is released: declared before it (a reader
	// that still holds a value keeps it alive, see get_shared())
	std::vector<std::shared_ptr<const constant>> dead;
	std::lock_guard lock(mutex());
	++collects;
	auto& pool = C();
	std::vector<bool> named(pool.size()), freed(pool.size());
	for (tref t : survivors) {
		const node& v = bintree<node>::get(t).value;
		if (v.nt != node::type::ba_constant) continue;
		if (size_t id = v.get_ba_constant_id(); id && id <= pool.size())
			named[id - 1] = true;
	}
	bool any = false;
	for (size_t i = 0; i < pool.size(); ++i) {
		const slot& s = pool[i];
		if (!s.value) continue;
		if (named[i] || s.used_at + 1 >= collects) continue;
		freed[i] = any = true;
	}
	if (!any) return;
	// The index keys refer to the values: erased before the values go.
	for (auto it = index_().begin(); it != index_().end(); )
		if (freed[it->second]) it = index_().erase(it);
		else ++it;
	for (size_t i = 0; i < pool.size(); ++i) {
		if (!freed[i]) continue;
		dead.push_back(std::move(pool[i].value));
		free_ids().push_back(i);
	}
}

template <NodeType node>
size_t ba_constants<node>::size() {
	std::lock_guard lock(mutex());
	return C().size() - free_ids().size();
}

/// @brief The constants of @p BA are restricted to its values, which it
/// tells with `tau_constant_is_value(x)`, found by argument-dependent lookup.
/// A named concept, since AGENTS.md keeps a requires-expression out of a
/// per-element lambda (gcc 13 crashes on it).
template <typename BA>
concept ba_has_constant_is_value = requires(const BA& x) {
	tau_constant_is_value(x); };

/**
 * @brief True when @p c may be interned under the type @p type_id.
 *
 * An algebra whose constants are restricted says so through
 * tau_constant_is_value, found by ADL (qlt: one rational or one named point).
 * A constant of such an algebra must be one of its values and carry that
 * algebra's type, and a type of such an algebra holds only its own values: a
 * qint interval's pool id retagged as qlt is no qlt value. Every other pair
 * fits. Checked in every build, not by an assertion a release build drops.
 */
template <NodeType node>
bool ba_constant_fits_type(const typename node::constant& c, size_t type_id) {
	using constant = typename node::constant;
	const bool payload_fits = std::visit([&](const auto& x) {
		using BA = std::decay_t<decltype(x)>;
		if constexpr (ba_has_constant_is_value<BA>)
			return tau_constant_is_value(x)
				&& ba_descriptor<BA, node>::owns_type(type_id);
		else return true;
	}, c);
	if (!payload_fits) return false;
	bool type_fits = true;
	[&]<std::size_t... Is>(std::index_sequence<Is...>) {
		auto step = [&]<std::size_t I>() {
			using BA = std::variant_alternative_t<I, constant>;
			if constexpr (ba_has_constant_is_value<BA>)
				if (c.index() != I
					&& ba_descriptor<BA, node>::owns_type(type_id))
						type_fits = false;
		};
		(step.template operator()<Is>(), ...);
	}(std::make_index_sequence<std::variant_size_v<constant>>{});
	return type_fits;
}

template <NodeType node>
tref ba_constants<node>::get(const constant& constant, size_t type_id) {
	// After cleanup() interning would pool into a freshly reset pool.
	// Poisoning is a programming error, not a reportable input failure,
	// so it is caught by the debug assert only.
	DBG(assert(!poisoned && "ba_constants::get called after cleanup()");)
	// Nothing interns a constant its type does not hold (a set as a qlt
	// value): no node, in every build (see ba_constant_fits_type).
	if (!ba_constant_fits_type<node>(constant, type_id)) return nullptr;
	// No tracing here: this runs for every constant the bv evaluation
	// hooks fold during a step, and the pool lookup is index-backed.
	forget_built_nodes();
	size_t constant_id;
	{
		std::lock_guard lock(mutex());
		// The key refers to the caller's constant: a hit copies nothing.
		if (auto it = index_().find(key_view{ constant, type_id });
			it != index_().end())
		{
			slot& s = C()[it->second];
			s.used_at = collects;
			if (s.built) return s.built;
			constant_id = it->second + 1;
		} else {
			// The one copy of a new constant, which its index key
			// refers to. Hashing it for the index below fills, under
			// the lock, the hash cache a value may keep (hsb), before
			// get_shared() lets a reader share it.
			auto value = std::make_shared<const typename
				node::constant>(constant);
			size_t pos = C().size();
			if (!free_ids().empty())
				pos = free_ids().back(), free_ids().pop_back();
			else C().emplace_back();
			slot& s = C()[pos];
			s.value = std::move(value);
			s.type_id = type_id;
			s.built = nullptr;
			s.used_at = collects;
			index_().emplace(key_view{ *s.value, type_id }, pos);
			constant_id = pos + 1;
		}
	}
	// Built without the pool's lock: the node's hash reads the pool, and a
	// sweep takes the tree store's lock before the pool's.
	tref r = tree<node>::get(node::ba_constant(constant_id, type_id));
	std::lock_guard lock(mutex());
	C()[constant_id - 1].built = r;
	return r;
}

template <NodeType node>
bool ba_constants<node>::fits(size_t constant_id, size_t type_id) {
	std::lock_guard lock(mutex());
	if (constant_id == 0 || constant_id > C().size()
		|| !C()[constant_id - 1].value) return true;
	const slot& s = C()[constant_id - 1];
	return s.type_id == type_id
		|| ba_constant_fits_type<node>(*s.value, type_id);
}

template <NodeType node>
tref ba_constants<node>::get(const constant& constant, tref type_tree) {
	return get(constant, ba_types<node>::id(type_tree));
}

template <NodeType node>
result<typename ba_constants<node>::constant> ba_constants<node>::get(
	size_t constant_id)
{
	result<constant> r;
	TAU_TRY(auto value, get_shared(constant_id));
	return r.with_value(*value);
}

template <NodeType node>
result<std::shared_ptr<const typename ba_constants<node>::constant>>
	ba_constants<node>::get_shared(size_t constant_id)
{
	using shared = std::shared_ptr<const constant>;
	// constant_id == 0 underflows to SIZE_MAX below, so validate it here.
	std::lock_guard lock(mutex());
	if (constant_id == 0 || constant_id > C().size()
		|| !C()[constant_id - 1].value)
	{
		result<shared> r;
		return r.with_assert_check_error(code::out_of_range,
			"the Boolean-algebra constant id is invalid",
			{{label::actual, constant_id}, {label::limit, C().size()}});
	}
	return result<shared>{C()[constant_id - 1].value};
}

/**
 * @internal
 * @brief Split @p value written as `{ v }` or `{ v }:T`, optionally ended by
 * the REPL's `.`, into `v` and `T` without spaces (`T` empty when absent).
 * @return nullopt when @p value is not exactly one braced constant, as in
 * `{ a } & { b }` or `{ a }:tau | { b }:tau'`.
 * @endinternal
 */
inline std::optional<std::pair<std::string, std::string>>
	split_braced_constant(std::string_view value)
{
	auto is_space = [](char c) {
		return std::isspace(static_cast<unsigned char>(c)) != 0; };
	auto trim = [&](std::string_view s) {
		while (!s.empty() && is_space(s.front())) s.remove_prefix(1);
		while (!s.empty() && is_space(s.back())) s.remove_suffix(1);
		return s;
	};
	value = trim(value);
	if (value.empty() || value.front() != '{') return std::nullopt;
	size_t depth = 0, close = std::string_view::npos;
	for (size_t i = 0; i < value.size(); ++i) {
		if (value[i] == '{') ++depth;
		else if (value[i] == '}' && --depth == 0) { close = i; break; }
	}
	if (close == std::string_view::npos) return std::nullopt;
	std::string_view rest = trim(value.substr(close + 1));
	if (rest.ends_with('.')) rest = trim(rest.substr(0, rest.size() - 1));
	std::string type;
	if (!rest.empty()) {
		if (rest.front() != ':') return std::nullopt;
		// a type name, `bv[8]` say; anything else after it, as in
		// `{ a }:tau | { b }:tau'`, makes the value a term of several
		// constants, not one braced constant
		for (char c : rest.substr(1)) {
			if (is_space(c)) continue;
			if (!std::isalnum(static_cast<unsigned char>(c))
				&& c != '_' && c != '[' && c != ']')
					return std::nullopt;
			type += c;
		}
		if (type.empty()) return std::nullopt;
	}
	return std::make_pair(std::string(trim(value.substr(1, close - 1))),
		std::move(type));
}

template <NodeType node>
result<typename node::constant_with_type> ba_constants<node>::get_input(
	const std::string& value, tref type_tree)
{
	result<typename node::constant_with_type> r;
	auto braced = split_braced_constant(value);
	// bare, a value is read as a formula reads it (bv: `1` is all ones);
	// braced, as the inside of a constant (`{1}` is the number one)
	if (!braced) return get_value(value, type_tree);
	auto& [source, type] = *braced;
	// Untyped braces around a closed term of type tau make a set of
	// programs (program_set_type.h), which no stream holds.
	if (type.empty() && type_tree && is_tau_type<node>(type_tree)
		&& classify_brace_body(source) == brace_body_kind::lift)
		return r.with_assert_check_error(code::type_error,
			std::string(messages::no_variable_holds_a_program_set)
			+ ": the value of a stream of type tau is a formula, and "
			"braces around a closed term of type tau make a set of "
			"programs", {{label::value, truncate_for_message(value)}});
	if (!type.empty()) {
		TAU_TRY(std::string stream_type,
			get_ba_type_name<node>(get_ba_type_id<node>(type_tree)));
		// The name carries a leading ':', a subtype as `[n]`.
		std::string_view expected = stream_type;
		if (expected.starts_with(':')) expected.remove_prefix(1);
		std::string_view family = expected.substr(0, expected.find('['));
		if (type != expected && type != family)
			return r.with_assert_check_error(code::type_error,
				"the type of the input value is not the type of the stream",
				{{label::value, truncate_for_message(value)},
				 {label::expected, std::string(expected)},
				 {label::type_name, type}});
	}
	TAU_TRY(auto cnst, get(source, type_tree));
	return r.with_value(std::move(cnst));
}

template <NodeType node>
std::ostream& ba_constants<node>::dump(std::ostream& os) {
	// taken first: printing a constant may read the pool again
	std::vector<std::pair<size_t, std::shared_ptr<const constant>>> live;
	{
		std::lock_guard lock(mutex());
		for (size_t i = 0; i < C().size(); ++i)
			if (C()[i].value) live.emplace_back(i + 1, C()[i].value);
	}
	os << "BA constants pool(" << live.size() << "):\n";
	for (const auto& [id, c] : live)
		os << LOG_INDENT << "constant: " << id << " " << LOG_BA(*c) << "\n";
	return os;
}

template <NodeType node>
std::string ba_constants<node>::dump_to_str() {
	std::stringstream ss;
	return dump(ss), ss.str();
}

template <NodeType node>
void ba_constants<node>::cleanup() {
	// The pools live behind leaked function-local statics (see C() and
	// index_() above), so none runs a static destructor at exit; they are
	// cleared together here to keep their indices aligned.
	// The values are destroyed after the lock is released, as collect()
	// does; the index, whose keys refer to them, is cleared first.
	constant_pool dead;
	std::lock_guard lock(mutex());
	index_().clear();
	C().swap(dead);
	free_ids().clear();
	poisoned = true; // any later get() must fail loudly, see header
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BA_CONSTANTS_TMPL_H__
