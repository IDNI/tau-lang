# Reading the parse tree

For `A && B && C`, the reader builds `A && (B && C)` whether the parser
gives it a list or nested pairs. The grouping holds with simplification off.
`parser/tau.tgf` determines precedence and scope. In
`src/tau_tree_from_parser.tmpl.h`, `tree_symbol` maps equivalent productions
to the same Tau symbol.

`parse_tree_reader` visits children before their parent. It checks numbers
against the limit for their use and keeps the original digits for diagnostics.
A quantifier list becomes nested binders. When a history reference supplies
a formula, the reader keeps its free variables apart from those binders.

`parsed_calls::link` resolves builtins with `with_operations`. If a definition
shares the name of a builtin such as `neg`, the choice waits until
`adt_flatten` has expanded tuple arguments. The reader keeps the spelling
of a product such as `a(b)` until `link_functions` can see the binders.
The surrounding definitions stay in scope while Tau types `{ }:tau` constants.

A caller can request the tree as written before linking operators and
functions, and the typed tree before shifting forward reads.
`read_input_time` temporarily puts stored fragments with free time under
`always` for the shift and its checks, then restores the fragments.
Rewriting hooks and the renaming of bound variables come last.
