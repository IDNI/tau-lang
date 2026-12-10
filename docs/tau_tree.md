
# Tau tree API

Tau tree API is available in `idni::tau_lang` namespace.

It provides `node<BAs...>` and `tree<node>` types.

Constants are kept in the `ba_constants<node>` pool, and types in `ba_types<node>`.


## struct `node<BAs...>`

`node` is templated by a pack of Boolean algebras.

The `BAs...` pack provides type aliases for packed types so they are accessible everywhere (mostly from templates templated directly with node and not with BAs pack).

Node stores data:
```
	T nt   : nt_bits;   - node::type enum id (nt_bits is tau_parser_data::nt_bits, generated with the parser)
	T term : 1;         - flag if is term or formula
	T ext  : 1;         - extension flag (not implemented yet)
	T data : data_bits; - remaining bits for data
	uint32_t ba_type;   - BA type id
	uint64_t hash;      - hash value
```
`T` is `uint64_t`, so the fields have the same width on every target.

Terminals are collapsed into their parent nonterminals, and non digital data is pooled.
In data field is either number, integer, or id of an object in its respective pool.
These are strings (or terminal sequences) and constants.

Strings are:
 - stored in a pool by `size_t dict(const std::string&)`
 - and retrieved by `const std::string& dict(size_t)`

Constants are managed by the `ba_constants<node>` pool (ba_constants.h), BA types and their names by `ba_types<node>` (ba_types.h).


### type aliases provided by `node`

`node` struct provides several type aliases.

When we are speaking about `tau_parser::nonterminal` in the parse tree, we provide `node::type` alias to be used in tau tree:
```
	using type                              = tau_parser::nonterminal;
```

`node` also provides several `BAs...` packed aliases. They can be used in constructs where the pack is not available directly, ie. in methods and functions templated by `node` and not by the `BAs...` pack:
```
	using node_t                            = node<BAs...>;
	using constant                          = std::variant<BAs...>;
	using bas_tuple                         = std::tuple<BAs...>;
	using constant_with_type                = std::pair<constant, tref>;
	using ba                                = base_ba_dispatcher<BAs...>;
```



## struct `tree<node>`

tree is templated by a `node<BAs...>` type.

It is based on `idni::lcrs_tree<node>` which is then based on `idni::bintree<node>`

It has four base data members (from `idni::bintree<node>`):
```
	const node value;          // node
	const tref l;              // first child
	const tref r;              // right sibling
	const std::uint64_t hash;  // hash of the tree
```


### referencing, passing around, handling (preventing GC), and accessing API

There are four forms of the Tau tree used all around the codebase:

```
tref                          node_ref;            // for passing around and for building
htref (or htree::sp)          sp_node_handle;      // to prevent the node from being gc-ed
const tree<node<BAs...>>&     node_value_and_api;  // to access the value and tree API
tree<node<BAs...>>::traverser traverser_wrapper;   // traverser API with operator| and extractors
```


### Helper types and aliases used in implementation:

It is convenient to have type aliases in structs or functions to reduce templating and shorten the code:

When we got `<typename... BAs>`:

	using node = tau_lang::node<BAs...>;
	using tau = tree<node>;
	using tt = tau::traverser;

When we got `<NodeType node>`:

	using tau = tree<node>;
	using tt = tau::traverser;

These aliases are also used in the following text.


#### node::type enum values on tree

Tau tree inherits the nonterminals enum from a generated tau_parser, so the types are available directly from the tree:

	tau::variable == node::type::variable == tau_parser::variable



### Typical conversions:

1. I want to acces a node value, children or basically the whole tree API: `const tau&`
```
	- from tref:       tau::get(node_ref);
	- from htref:      tau::get(sp_node_handle);
	- from tt:         traverser_wrapper | tt::Tree;   // using extractor
	                or traverser_wrapper.value_tree();
```
2. I want to prevent a node from being GC-ed: `htref`
```
	- from tref:       tau::geth(node_ref);
	- from const tau&: tau::geth(node_value_and_api.get());
	- from:            traverser_wrapper | tt::handle; // using extractor
```

3. I want to pass a node reference around (for API calls and caching): `tref`
```
	- from htref:      sp_node_handle->get();
	- from const tau&: node_value_and_api.get();
	- from tt:         traverser_wrapper | tt::ref;    // using extractor
	                or traverser_wrapper.value();
```

4. I want to use the traverser API: `tt`
```
	- from tref:       tt(node_ref);
	- from htref:      tt(sp_node_handle);
	- from const tau&: tt(node_value_and_api);
	                or node_value_and_api();
```


### Tree equality (with regards to LCRS tree)

When comparing `tref == tref`, ie. comparing two trefs directly, it compares node values, node children and additionally also their right siblings. This is because Tau tree is based on a binary tree using LCRS tree representation.

For most cases we need subtree equality, which ignores right siblings.

Subtree equality is used when comparing `const tree<node<BAs...>>&` nodes directly.

Alternative to `operator==(const tree<node>&, const tree<node>&)` is `tau::subtree_equals(tref, tref)`. which does the conversion to `const tree<node>&` and then compares the trees.

```
        // for simplicity let's have a tree with char as a node
	using chtree = idni::lcrs_tree<char>;
	// create a tree with "R" as a root and two children "A" and "A", each with "B" child.
	tref R = chtree::get('R', {
		chtree::get('A', {
			chtree::get('B') }),
		chtree::get('A', {
			chtree::get('B') }) });

	const chtree& r = chtree::get(R);  // get the root tree node API
	tref A1 = r.first();               // get ref of the first 'A'
	tref A2 = r.second();              // get ref of the second 'A'
	if (A1 == A2) ...; // this results into false
	                   // because A1's right sibling is A2 and
			   // A2's right sibling is nullptr

	const chtree& a1 = chtree::get(A1); // or r[0];
	const chtree& a2 = chtree::get(A2); // or r[1];
	if (a1 == a2) ...; // results into true
	                   // because right siblings are not considered
```

In a same way there is `operator<(const tree<node>&, const tree<node>&)` which is used for ordering. Alternatively `tau::subtree_less(tref, tref)` can be used.

When storing tref in sets, as keys in maps or in other containers, the parser provides the comparators `subtree_less<node>` and `subtree_equality<node>`, and the hash `hash_lcrs_tref<node>`, all of which ignore right siblings.

It also provides aliases for sets and tref maps that use them:
```
	template <typename node>
	using subtree_set = std::set<tref, subtree_less<node>>;
	template <typename node, typename PT>
	using subtree_map = std::map<tref, PT, subtree_less<node>>;
	template <typename node>
	using subtree_unordered_set = std::unordered_set<tref,
				hash_lcrs_tref<node>, subtree_equality<node>>;
	template <typename node, typename PT>
	using subtree_unordered_map = std::unordered_map<tref, PT,
				hash_lcrs_tref<node>, subtree_equality<node>>;
```


### Tree updates (with regards to LCRS tree)

It is necessary to remember that when replacing a node manually we often need to keep the right sibling value. For that some tau::get() methods accepts `tref right_sibling` as the last argument.

post_order and pre_order non-const traversers keep the right sibling values, so you don't have to care about it when using them.

Example replacing just children of a node:
```
	// have a node with a right sibling and some children
	tref n;
	// have two children to be placed instead of the original children
	tref child1, child2;

	// get access to the api
	const auto& t = tau::get(n);
	// create a new node with children while passing the right sibling
	tau::get(t.value, { child1, child2 }, t.right_sibling());

	// or use the base data member r
	tau::get(t.value, { child1, child2 }, t.r);

	// calling the same method without the right sibling trims the branch of the right siblings and their children away
	tau::get(t.value, { child1, child2 });
```


### Accessing the node value

Node value is stored in `tree<node>::value`.

And there are also helpers to access the value members directly:
```
	uint64_t data() const;
	uint64_t child_data() const;

	bool is(size_t nt) const;
	bool is_string() const;
	bool is_integer() const;
	bool is_num() const;
	bool is_ba_constant() const;
	bool is_term() const;
	bool is_input_variable() const;
	bool is_output_variable() const;

	bool equals_0() const;
	bool equals_1() const;
	bool equals_F() const;
	bool equals_T() const;

	bool child_is(size_t nt) const;

	node::type get_type() const;
	const std::string& get_type_name() const;
	const std::string& get_string() const;
	int_t get_integer() const;
	uint64_t get_num() const;
	size_t get_ba_constant_id() const;
	constant get_ba_constant() const;
	size_t get_ba_type() const;
```

### creating nodes and trees with `tree<node>::get`

`get` interns a node and returns its `tref`: a node equal to one built before is that same node.
 - `get(const node& v, ...)` builds a node of value `v`, and `get(const node::type& nt, ...)` one of nonterminal `nt`. Both take no child, one or two children, a `trefs` vector, an initializer list or a pointer and a length, and an optional right sibling last.
 - `get(const node::type& nt, const std::string& str)` builds a string terminal.
 - `get_typed(nt, ..., size_t ba_type_id)` builds a node of nonterminal `nt` and BA type `ba_type_id`.
 - `get_num(uint64_t)` and `get_integer(int_t)` build number and integer terminals, and `get_ba_constant(...)` a constant (see constants below).

Every `get` runs the construction hooks (hooks.h), which simplify the node as they build it. `get_raw(...)` builds without them, `reget(tref)` rebuilds a tree through them, and `use_hooks_guard<node>` switches them off for a scope (the flag is `tree<node>::use_hooks`).

### getting tree from parser

Every overload returns a `result<tref>`, which carries the report of a failure:
 - `get(const std::string& str)` and `get(const std::string& str, get_options& options)` parse a string,
 - `get(std::istream& is, get_options& options)` a stream,
 - `get_from_file(const std::string& filename, get_options& options)` a file,
 - `get(tau_parser::result& result, get_options& options)` and `get(const tau_parser::tree& t, get_options& options)` convert what the parser produced.

`get_options` selects the start symbol (`parse.start`), type inference and the construction hooks.

### builders, queries, and other helpers

 - tau_tree_builders.h declares the builders, `build_wff_and`, `build_bf_eq_0`, `build_variable` and the others, as free functions of `node` and as static members of `tree<node>`. They build through the construction hooks.
 - The queries, such as `is<node>(tref, nt)` and `is_quantifier<node>(tref)`, are declared in tau_tree.h and defined in tau_tree_queries.tmpl.h.
 - The extractors, such as `get_free_vars<node>(tref)` and `get_cnf_wff_clauses<node>(tref)`, are declared in tau_tree.tmpl.h and defined in tau_tree_extractors.tmpl.h.

### struct `tree<node>::traverser` API

traverser is used as an alternative way to manually traverse a tree and extract values from it or transform it.

In implementation it is usually aliased with `using tt = tree<node>::traverser;` to reduce template usage.

Traverser acts as `std::optional` able to wrap single or multiple `tref` nodes.

Construction:
 - `traverser();` - w/o value
 - `traverser(tref r);` - wrapping a single node
 - `traverser(const tree& t);` - wrapping a single node from its tree API
 - `traverser(const std::optional<tref>& r);` - wrapping the node the optional holds
 - `traverser(const htref& r);` - wrapping a single node from sp_handle
 - `traverser(const trefs& n);` - wrapping multiple nodes

A null `tref`, given as such, in an optional or behind a handle, is no value: the traverser is empty.

From `std::optional` it follows:
  - `bool has_value()`
  - `explicit operator bool()`
  - `tref value()`

It adds methods for multiple values:
  - `trefs values()`
  - `bool empty()`
  - `size_t size()`

It adds fast access to tree API of wrapped nodes
  - `const tree& value_tree()` - access tree API of the wrapped node (first one if multiple)
  - `const tree& operator[](size_t n)` - access tree API of the nth child of the wrapped node (of the first one if multiple)
  - `bool is(size_t nt)` - whether the wrapped node (first one if multiple) has nonterminal `nt`

And it can return vector of traversers wrapping each of the contained nodes
  - `std::vector<traverser> traversers()`
  - or `std::vector<traverser> operator()()`

Traverser is to be used with `operator|` or `operator||` which accepts `node::type` (`size_t`) or one of prepared tree traverser extractors `tree<node>::extractor<result_type>`. With a nonterminal, `|` gives the first child of the wrapped nodes that has it, and `||` all of them.

Available extractors:
```
	// handles
	extractor<tref>                   ref;                  // value()
	extractor<trefs>                  refs;                 // values()
	extractor<htref>                  handle;               // geth(value())
	extractor<const tree<node>&>      Tree;                 // value_tree()

	// print/dump - returns itself
	extractor<traverser>              dump;                 // value_tree().dump(cout)
	extractor<traverser>              print_tree;           // value_tree().print_tree(cout)

	// node data
	extractor<type>                   nt;                   // value_tree().get_type()
	extractor<std::string>            string;               // value_tree().get_string()
	extractor<int_t>                  integer;              // value_tree().get_integer()
	extractor<uint64_t>               num;                  // value_tree().get_num()
	extractor<size_t>                 data;                 // value_tree().data()
	extractor<size_t>                 ba_constant_id;       // value_tree().get_ba_constant_id()
	extractor<size_t>                 ba_type;              // value_tree().get_ba_type()
	extractor<constant>               ba_constant;          // value_tree().get_ba_constant()

	// children
	extractor<traverser>              only_child;           // value_tree().only_child()
	extractor<traverser>              first;                // value_tree().first()
	extractor<traverser>              second;
	extractor<traverser>              third;
	extractor<traverser>              fourth;
	extractor<traverser>              children;             // value_tree().get_children()
	extractor<tref_range<node>>       children_range;       // value_tree().children()
	extractor<tree_range<tree<node>>> children_trees_range; // value_tree().children_trees()

	// (tref) -> tref function wrapping extractor
	static const extractor<traverser> f(const auto& fn);
```

```
	using tau = tree<node<BAs...>>;
	using tt = tau::traverser;
	tref start_node; // having a tree reference

	// traverse from start_node tref to wff tref
	tref wff_node = tt(start_node) | tau::spec | tau::main | tau::wff | tt::ref;
	// extract rec relations
	trefs rec_rels = tt(start_node) | tau::spec | tau::definitions
					|| tau::rec_relation | tt::refs;
```


### pre_order and post_order, const and non-const traverser

`pre_order<node>(n)` and `post_order<node>(n)` (the parser's tree.h) walk the tree of `n`. Their `search` methods visit the nodes, and their apply methods (`apply_unique` in both, `apply` and `apply_until_change` in `pre_order`) rebuild the tree from what a callback returns for each node, keeping the right sibling of every rebuilt node.


### rewriter API

The parser's `rewriter` namespace (tree.h, tree_rewriter.tmpl.h) rewrites trees: `rewriter::replace<node>(n, what, with)` and its overloads taking a map of changes replace subtrees, and `rewriter::apply_rule<node>(rule, n, is_capture)` applies a rule, a pair of pattern and body handles, binding the captures of the pattern.


### terminals

 - numbers and integers

   `get_num(uint64_t)` and `get_integer(int_t)` build them, and `get_num()` and `get_integer()` read them back. The value is stored in the node's data.

 - strings

   A string terminal stores the `dict` id of its text in the node's data. `get(nt, const std::string&)` builds one, `get_string()` reads the text, and `get_string_id()` the id.

#### constants

Tree provides several methods for creating BA constant nodes:
```
	// creates a ba_constant node from its value and the type tree or the type id
	static tref get_ba_constant(const constant& constant, const tref type_tree);
	static tref get_ba_constant(const constant& constant, size_t ba_type_id);

	// parses the source of a constant of the type the type tree names
	static result<tref> get_ba_constant(const std::string& constant_source, tref type_tree);

	// parses the pre-interned source of a constant of a type id
	static result<tref> get_ba_constant_from_source(size_t constant_source_sid, size_t ba_type_id);

	// creates a ba_constant node from a constant id of the pool and a type id
	static result<tref> get_ba_constant(size_t constant_id, size_t ba_type_id);

	// creates a ba_constant node from a constant with its type tree
	static tref get_ba_constant(const std::pair<constant, tref>& typed_const);

	// the same from an optional pair; nullptr when it is empty
	static tref get_ba_constant(const std::optional<std::pair<constant, tref>>& typed_const);
```

## `ba_constants<node>` pool

### `ba_constants<node>`

Following static methods store a constant into the pool and return the tree node wrapping it, or read the pool.

```
	// insert the constant value of a type id to the pool
	static tref get(const constant& constant, size_t type_id);

	// insert the constant value of the type a tree node names to the pool
	static tref get(const constant& constant, tref type_tree);

	// the constant value of a pool id
	static result<constant> get(size_t constant_id);

	// parse a constant from its source, for the type a tree node names
	static result<constant_with_type> get(const std::string& constant_source,
		tref type_tree, const std::string options = "");

	// parse the value of an input stream of the type a tree node names
	static result<constant_with_type> get_input(const std::string& value,
		tref type_tree);
```

## struct `base_ba_dispatcher<BAs...>`

`base_ba_dispatcher` is the one generic dispatcher, driven by `ba_descriptor`. To add an algebra see [adding_base_bas.md](adding_base_bas.md).
