"""What the IDE reads of the language: the REPL commands from the grammar and
the type names from the algebras' descriptors.

Run from the repository root:

    python -m unittest -v ide.test_grammar
"""
from __future__ import annotations

import tempfile
import unittest
from pathlib import Path

from ide import grammar

GRAMMAR = """
# a comment | with "quotes"
cli => _ cli_command _ ('.' _ cli_command _)* ['.' _] .
cli_command            =>
          ("q" | "quit")   :quit_sym                          :quit_cmd
# a comment between the alternatives: ("x" :x_sym) :x_cmd
        | (("r" | "run"):run_sym
                [__ num __ ("steps" | "step")])               :run_cmd
        | ("set":set_sym __ option_name (__ | _ '=' _) value) :set_cmd
        | ("brand_new" :brand_new_sym __ spec_arg)            :brand_new_cmd
        | (               def_sym __ num)                     :def_print_cmd
        |                 rec_relation                        :def_rr_cmd
        .
after => "never" :never_sym :never_cmd .
"""


class CommandsTests(unittest.TestCase):

    def test_commands_and_aliases_come_from_cli_command(self):
        self.assertEqual(grammar.grammar_commands(GRAMMAR), [
            (["q", "quit"], "quit_cmd"),
            (["r", "run"], "run_cmd"),
            (["set"], "set_cmd"),
            (["brand_new"], "brand_new_cmd"),
        ])

    def test_a_command_without_a_line_points_to_the_repl_help(self):
        path = Path(tempfile.mkdtemp(prefix="tau-ide-grammar-")) / "tau.tgf"
        path.write_text(GRAMMAR)
        info = grammar.parse_grammar(path, grammar.ALGEBRAS_DIR)
        self.assertEqual(info.commands, ["quit", "run", "set", "brand_new"])
        docs = {p["label"]: p["doc"] for p in info.cli_productions}
        self.assertEqual(docs["quit_cmd"], grammar.COMMAND_DOCS["quit_cmd"])
        self.assertEqual(docs["brand_new_cmd"], "See `help brand_new` in the REPL")

    def test_the_repository_grammar(self):
        info = grammar.parse_grammar()
        for command in ("quit", "run", "substitute", "history", "definitions",
                        "realizable", "unrealizable", "unrealizable_core",
                        "explain", "stop", "memory", "explicit"):
            self.assertIn(command, info.commands)
        aliases = {p["label"]: p["aliases"] for p in info.cli_productions}
        self.assertEqual(aliases["subst_cmd"], ["s", "subst", "substitute"])


class TypesTests(unittest.TestCase):

    def test_function_type(self):
        info = grammar.parse_grammar()
        self.assertIn("bf", info.types)
        self.assertIn("bf<sbf>[2->1]", [entry["label"] for entry in
                                       grammar.grammar_to_autocomplete(info)])

    def test_types_come_from_the_descriptors(self):
        root = Path(tempfile.mkdtemp(prefix="tau-ide-algebras-"))
        for folder, text in [("zeta", 'static constexpr const char* type_name = "zeta";'),
                             ("alpha", 'static constexpr const char* type_name = "alpha";'),
                             ("_template", 'static constexpr const char* type_name = "my_ba";')]:
            (root / folder).mkdir()
            (root / folder / f"{folder}_descriptor.tmpl.h").write_text(text)
        self.assertEqual(grammar.algebra_type_names(root), ["alpha", "zeta"])

    def test_the_repository_algebras(self):
        types = grammar.parse_grammar().types
        for name in ("bv", "float", "f32", "hsb", "int", "nlang", "qint", "qlt",
                     "sbf", "tau"):
            self.assertIn(name, types)
        self.assertNotIn("my_ba", types)


if __name__ == "__main__":
    unittest.main()
