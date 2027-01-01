// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__TAU_TREE_NODE_TMPL_H__
#define __IDNI__TAU__TAU_TREE_NODE_TMPL_H__

#include "ba_constants.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "node"

namespace idni::tau_lang {

// Tau tree node templates implementation
// -----------------------------------------------------------------------------

/** @internal @copydoc node::ba_retype @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
node<BAs...> node<BAs...>::ba_retype(size_t new_ba) const {
	return node(nt, data, term, new_ba, ext);
}

/** @internal @copydoc node::replace_data @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
node<BAs...> node<BAs...>::replace_data(T new_data) const {
	return node(nt, new_data, term, ba_type, ext);
}

/** @internal @copydoc node::ba_constant @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
constexpr node<BAs...> node<BAs...>::ba_constant(
	T constant_id, size_t ba_type_id)
{
	return node(type::ba_constant, constant_id, true /* is_term */, ba_type_id);
}

/** @internal @copydoc node::ba_typed @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
constexpr node<BAs...> node<BAs...>::ba_typed(type nt, size_t ba_tid) {
	return node(nt, 0, true /* is_term */, ba_tid);
}

/** @internal @copydoc node::input_variable @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
constexpr node<BAs...> node<BAs...>::input_variable(size_t ba_tid)
{
	return node(type::io_var, 1 /* input */, true, ba_tid);
}

/** @internal @copydoc node::output_variable @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
constexpr node<BAs...> node<BAs...>::output_variable(size_t ba_tid)
{
	return node(type::io_var, 2 /* output */, true, ba_tid);
}

// Deliberately narrower than tree<node>::is_term_nt (see tau_tree.tmpl.h):
// this variant only sets the node's `term` bit at construction time for the
// core bf/io_var nonterminals, excluding the extended bf arithmetic/functional
// operators and capture. NOTE: the DBG "all term nodes are typed"
// invariant in tree<node>::get(const parser::tree&, get_options&)
// (tau_tree_from_parser.tmpl.h) does NOT use this function -- unqualified
// lookup there resolves to the wide member tree::is_term_nt, and that is
// load-bearing: this narrower set flags atoms (e.g. qlt ordering operands)
// that are legitimately still untyped at that stage.
inline bool is_term_nt(size_t nt) {
	switch (nt) {
		case tau_parser::bf:
		case tau_parser::ba_constant:
		case tau_parser::bf_ref:
		case tau_parser::bf_or:
		case tau_parser::bf_xor:
		case tau_parser::bf_and:
		case tau_parser::bf_neg:
		case tau_parser::bf_t:
		case tau_parser::bf_f:
		case tau_parser::variable:
		case tau_parser::io_var:
			return true;
		default:
			return false;
	}
}

/** @internal @copydoc node::node @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
constexpr node<BAs...>::node(size_t nt, T data, size_t is_term,
		size_t ba_type, size_t ext) noexcept
	: nt(static_cast<T>(nt) & nt_mask), term(is_term || is_term_nt(nt)),
		ext(static_cast<T>(ext) & T(1)), data(data & data_mask),
		ba_type(static_cast<uint32_t>(ba_type)),
		hash(hashit())
{
	// The masks make each bitfield store visibly fit its width; these catch
	// a value that the width would cut.
	DBG(assert(static_cast<T>(nt) == this->nt);)
	DBG(assert(static_cast<T>(ext) == this->ext);)
	DBG(assert(data == this->data);)
	static_assert(sizeof...(BAs) > 0,
	"Empty template parameter pack not allowed");
}

/** @internal @copydoc node::name() const @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
const std::string& node<BAs...>::name() const {
	return name(nt);
}

/** @internal @copydoc node::name(size_t) @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
const std::string& node<BAs...>::name(size_t nt) {
	// From the table: a global node would make the grammar before tau_init.
	return tau_parser_data::nts().get(nt);
}

/** @internal @copydoc node::get_nt @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
size_t node<BAs...>::get_nt() const {
	DBG(assert(nt <= std::numeric_limits<size_t>::max());)
	return static_cast<size_t>(nt);
}

/** @internal @copydoc node::get_string_id @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
size_t node<BAs...>::get_string_id() const {
	DBG(assert(tree<node_t>::is_string_nt(nt));)
	const uint64_t sid = get_data();
	DBG(assert(sid <= static_cast<uint64_t>(
		std::numeric_limits<size_t>::max()));)
	return static_cast<size_t>(sid);
}

/** @internal @copydoc node::get_ba_constant_id @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
size_t node<BAs...>::get_ba_constant_id() const {
	DBG(assert(nt == type::ba_constant);)
	const uint64_t id = get_data();
	DBG(assert(id <= static_cast<uint64_t>(
		std::numeric_limits<size_t>::max()));)
	return static_cast<size_t>(id);
}

/** @internal @copydoc node::as_int @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
int_t node<BAs...>::as_int() const { return static_cast<int_t>(data); }

/** @internal @copydoc node::get_data @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
uint64_t node<BAs...>::get_data() const {
	return data;
}

#define NODE_CAST(x) static_cast<node<BAs...>::T>(x)

/** @internal @copydoc node::operator<=> @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
std::weak_ordering node<BAs...>::operator<=>(const node& that) const {
	// The hash comparison is needed in order to ensure determinism due to
	// due to different possible storage positions of strings and BA constants
	if (hash != that.hash) return hash    <=> that.hash;
	if (nt   != that.nt)   return NODE_CAST(nt)   <=> NODE_CAST(that.nt);
	// term bit is derived from nt via is_term_nt() and intentionally excluded
	//if (term != that.term) return NODE_CAST(term) <=> NODE_CAST(that.term);
	if (ba_type   != that.ba_type)   return NODE_CAST(ba_type)   <=> NODE_CAST(that.ba_type);
	if (ext  != that.ext)  return NODE_CAST(ext)  <=> NODE_CAST(that.ext);
	// The id a `BDD_ID` node carries depends on process history; its BDD
	// does not. Interning makes one (BDD, type) one live node.
	if (nt == type::BDD_ID && data != that.data) {
		const auto& u = tau_term_bdd_handle<node>::U;
		const auto a = u.at(data).get(), b = u.at(that.data).get();
		return a < b ? std::weak_ordering::less
			: b < a ? std::weak_ordering::greater
			: std::weak_ordering::equivalent;
	}
	// data is a pool index for string nts and ba_constant, not a value --
	// comparing it raw orders by interning position, exactly the
	// storage-position dependence this function's hash comparison above
	// is meant to avoid. Dereference to the pooled value where possible.
	// Strings are ordered, so this closes the gap for them; ba_constant's
	// pooled type is a variant over the configured BA pack, and packs are
	// only required to be equality_comparable (ba_descriptor_complete),
	// not ordered -- bv, a default-pack BA, has no operator<=>, so an
	// ordered variant comparison is ill-formed there. Raw data is the
	// only option left for ba_constant. This is a determinism fix, not a
	// hash-primitive choice, so it applies under every policy.
	if (tree<node>::is_string_nt(nt)) {
		return dict(get_string_id()) <=> dict(that.get_string_id());
	}
	// Two constants whose hashes collide: order them by value where their
	// algebra orders its values (qlt does), so the order does not depend
	// on which was interned first. Otherwise the pool index below. The
	// values are read in the pool, not copied.
	if (nt == tree<node>::ba_constant && data != that.data) {
		auto a = ba_constants<node>::get_shared(static_cast<size_t>(data));
		auto b = ba_constants<node>::get_shared(
			static_cast<size_t>(that.data));
		if (a.has_value() && b.has_value()
			&& a.value()->index() == b.value()->index())
		{
			std::optional<std::weak_ordering> o;
			std::visit([&](const auto& x) {
				using X = std::decay_t<decltype(x)>;
				if constexpr (requires(const X& u, const X& w) {
					{ u <=> w } -> std::convertible_to<
						std::weak_ordering>; })
					o = x <=> std::get<X>(*b.value());
			}, *a.value());
			if (o && *o != 0) return *o;
		}
	}
	return NODE_CAST(data) <=> NODE_CAST(that.data);
}
#undef NODE_CAST
/** @internal @copydoc node::operator< @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
constexpr bool node<BAs...>::operator<(const node& that) const {
	return (*this <=> that) < 0;
}
/** @internal @copydoc node::operator<= @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
constexpr bool node<BAs...>::operator<=(const node& that) const {
	return (*this <=> that) <= 0;
}
/** @internal @copydoc node::operator> @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
constexpr bool node<BAs...>::operator>(const node& that) const {
	return (*this <=> that) > 0;
}
/** @internal @copydoc node::operator>= @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
constexpr bool node<BAs...>::operator>=(const node& that) const {
	return (*this <=> that) >= 0;
}
/** @internal @copydoc node::operator== @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
constexpr auto node<BAs...>::operator==(const node& that) const {
	// term bit is derived from nt via is_term_nt() and intentionally excluded
	return nt == that.nt /*&& term == that.term*/ && ba_type == that.ba_type
			&& ext == that.ext && data == that.data;
}
/** @internal @copydoc node::operator!= @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
constexpr auto node<BAs...>::operator!=(const node& that) const {
	return !(*this == that);
}
// Hash of a nonterminal's name.
inline std::uint64_t nt_hash_of_name(const std::string& nm) {
	std::uint64_t h = tau_string_hash(nm);
	if (!h) h = 1;  // reserve 0 as the "not computed" marker
	return h;
}

// Nonterminal hashed by NAME (cached per id), not by id: a regen renumbers
// ids, which permutes node ordering and re-rolls anti-prenexing's cost.
// Same reason ba_types::name_hash hashes the type name below.
template <typename... BAs>
requires BAsPack<BAs...>
static std::uint64_t nt_name_hash(size_t nt) {
	// index = nt id; 0 marks "not yet computed"
	static std::vector<std::uint64_t> cache;
	if (nt < cache.size() && cache[nt]) return cache[nt];
	if (nt >= cache.size()) cache.resize(nt + 1, 0);
	return cache[nt] = nt_hash_of_name(node<BAs...>::name(nt));
}

// One table entry per variant alternative: the BA's own content hash when it
// declares one, else std::hash.
template <typename Node, std::size_t I>
struct ba_constant_hasher {
	static std::uint64_t hash(const typename Node::constant& c) {
		using BA = std::variant_alternative_t<I, typename Node::constant>;
		static_assert(ba_hash_constant_well_typed_v<Node, BA>,
			"ba_descriptor::hash_constant must return std::uint64_t");
		if constexpr (ba_has_hash_constant_v<Node, BA>)
			return ba_descriptor<BA, Node>::hash_constant(std::get<I>(c));
		else return portable_hash(std::get<I>(c));
	}
};

// The hasher of every variant alternative, indexed by alternative.
template <typename Node, std::size_t... Is>
constexpr auto ba_constant_hasher_table(std::index_sequence<Is...>) {
	return std::array<std::uint64_t (*)(const typename Node::constant&),
		sizeof...(Is)>{ &ba_constant_hasher<Node, Is>::hash... };
}

// Hash one pooled BA constant into seed. The table form keeps the variant
// dispatch out of hashit(), where MSVC 19.44 crashes with C1001.
template <typename... BAs>
void hash_ba_constant_data(std::uint64_t& seed, size_t data) {
	using node_t = node<BAs...>;
	// A free function sees node_t as dependent, so the variant needs a name
	// before it can be default-constructed in an expression.
	using constant_t = typename node_t::constant;
	static constexpr auto table = ba_constant_hasher_table<node_t>(
		std::make_index_sequence<std::variant_size_v<constant_t>>{});
	// node::ba_constant accepts any id, and an id outside the pool is a
	// node the printer shows as `{ INVALID }`. Such a node hashes as a
	// default constant: equal hashes only cost a collision, since equality
	// compares the id itself. A valid id's value is hashed in the pool,
	// not copied: every node built hashes its constant.
	if (auto c = tau_lang::ba_constants<node_t>::get_shared(data);
		c.has_value())
	{
		const constant_t& v = *c.value();
		hash_combine(seed, table[v.index()](v));
		return;
	}
	const constant_t fallback{};
	hash_combine(seed, table[fallback.index()](fallback));
}

/** @internal @copydoc node::hashit @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
uint64_t node<BAs...>::hashit() const {
	std::uint64_t seed = 0;
	hash_combine(seed, nt_name_hash<BAs...>(nt));
	// term bit is derived from nt via is_term_nt() and intentionally excluded
	// hash_combine(seed, static_cast<bool>(term));
	// Hash the type name: a parameterized type's id follows first-discovery
	// order, so hashing the id makes the hash vary between runs.
	hash_combine(seed, tau_lang::ba_types<node>::name_hash(ba_type));
	hash_combine(seed, static_cast<bool>(ext));
	// Get ba constant from pool (ba_constant.data is always a ba_constants
	// pool index, regardless of ba_type -- see node::ba_constant()).
	// Hashed by content, not identity: bintree::operator< compares hashes
	// first, so a constant's default std::hash could make DNF clause order
	// -- and the witness the interpreter picks for a free output -- depend
	// on process history (GitHub #89). A BA whose std::hash isn't already
	// content-derived says so with hash_constant on its descriptor (see
	// ba_has_hash_constant_v); every other BA falls back to std::hash<BA>.
	if (nt == type::ba_constant && data != 0) {
		// A ba_constant payload is a pool index; ba_constants uses size_t.
		hash_ba_constant_data<BAs...>(seed, get_ba_constant_id());
	}
	// A pooled string hashes by its text, through tau_string_hash like the
	// names of nonterminals and types.
	else if (tree<node>::is_string_nt(nt)) {
		hash_combine(seed, tau_string_hash(dict(get_string_id())));
	}
	// By its BDD, not by the id it carries, which depends on process history.
	else if (nt == type::BDD_ID)
		hash_combine(seed, std::hash<tau_term_bdd_handle<node>>{}(
			tau_term_bdd_handle<node>::U.at(data)));
	else hash_combine(seed, static_cast<std::uint64_t>(data));
	return seed;
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__TAU_TREE_NODE_TMPL_H__
