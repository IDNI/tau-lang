# Reading the parse tree

`parser/tau.tgf` has already chosen the production, precedence and scope.
`tree_symbol` gives equivalent productions one Tau name. For example, both
spellings of until have the same two operands. The long-chain grammar gives
a list where the general grammar gives nested pairs. Both must produce the
same right-associated tree, even with simplification off.

`parse_tree_reader` builds one node from its converted children in post-order.
Most nodes keep those children. A type absorbs its name, a quantifier list
becomes nested binders and a history reference can supply a whole typed
formula. Only the reader has both the original digits for an error and their
checked value, or both the parentheses of a product and its operands.

The grammar cannot know the session, the algebra pack or the arity after
expanding a tuple. Keep application marks until `link_functions` knows the
binders. Run `with_operations` before `adt_flatten` for unshared names and
after it for shared names. Keep definitions in scope while typing quotations.
Save the written tree before linking and the typed tree before shifting.
Check time on the scoped copy and give stored fragments their free time back.
Only then can the caller's choice of hooks and renaming take effect.

Counterexamples would be a different grouping from the two grammars, an
entry captured by a binder, a product treated as a call across a space, or
a warning lost or repeated on the way out. Compare the written, typed and
returned trees and the ordered report, including on failure. Measure startup
and long chains separately. No production or parser guard needs to change.
