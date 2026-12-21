"""
The language as the IDE knows it: the tokens of highlighting and completion,
and the grammar reference of the help panel.

The REPL commands and their aliases are read from the cli_command production
of parser/tau.tgf, and the type names from the descriptors of the algebras
(src/boolean_algebras/<id>/*_descriptor.tmpl.h), when the server starts. The
keywords, operators, fragments, production summaries and the one line on each
command are written here by hand.
"""
from __future__ import annotations

import re
from dataclasses import dataclass, field
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
GRAMMAR_PATH = REPO_ROOT / "parser" / "tau.tgf"
ALGEBRAS_DIR = REPO_ROOT / "src" / "boolean_algebras"


@dataclass
class GrammarInfo:
    """What the IDE knows of the language."""
    raw_text: str = ""

    # Token sets (for highlighting and autocomplete)
    keywords: list[str] = field(default_factory=list)
    temporal_ops: list[str] = field(default_factory=list)
    ctl_star_ops: list[str] = field(default_factory=list)
    commands: list[str] = field(default_factory=list)
    types: list[str] = field(default_factory=list)
    wff_ops: list[tuple[str, str, str]] = field(default_factory=list)
    bf_ops: list[tuple[str, str, str]] = field(default_factory=list)
    relational_ops: list[tuple[str, str, str]] = field(default_factory=list)
    fragments: list[str] = field(default_factory=list)

    # Production docs for help
    wff_productions: list[dict] = field(default_factory=list)
    bf_productions: list[dict] = field(default_factory=list)
    cli_productions: list[dict] = field(default_factory=list)
    constraint_productions: list[dict] = field(default_factory=list)


def parse_grammar(path: Path | None = None,
                  algebras: Path | None = None) -> GrammarInfo:
    """What the IDE knows of the language, its commands read from the grammar
    at @p path and its types from the algebras under @p algebras."""
    path = path or GRAMMAR_PATH
    raw = path.read_text() if path.exists() else ""
    info = GrammarInfo(raw_text=raw)
    _set_tokens(info)
    for aliases, label in grammar_commands(raw):
        primary = max(aliases, key=len)
        info.commands.append(primary)
        info.cli_productions.append({
            "syntax": " | ".join(aliases),
            "label": label,
            "doc": COMMAND_DOCS.get(label,
                                    f"See `help {primary}` in the REPL"),
            "aliases": aliases,
        })
    info.types = algebra_type_names(algebras or ALGEBRAS_DIR)
    _build_production_docs(info)
    return info


def production_alternatives(raw: str, name: str) -> list[str]:
    """The alternatives of production @p name of the grammar text @p raw:
    its body from `=>` to the `.` that ends it, comments dropped, split at
    each `|` outside parentheses, brackets and quotes."""
    m = re.search(rf"^{re.escape(name)}\s*=>", raw, re.M)
    if not m:
        return []
    alternatives: list[str] = []
    current: list[str] = []
    depth = 0
    quote = None
    i = m.end()
    while i < len(raw):
        c = raw[i]
        if quote:
            if c == "\\":
                current.append(raw[i:i + 2])
                i += 2
                continue
            if c == quote:
                quote = None
        elif c in "\"'":
            quote = c
        elif c == "#":
            i = raw.find("\n", i)
            if i < 0:
                break
            continue
        elif c in "([":
            depth += 1
        elif c in ")]":
            depth -= 1
        elif c == "|" and depth == 0:
            alternatives.append("".join(current))
            current = []
            i += 1
            continue
        elif c == "." and depth == 0:
            break
        current.append(c)
        i += 1
    alternatives.append("".join(current))
    return [" ".join(a.split()) for a in alternatives if a.strip()]


def grammar_commands(raw: str) -> list[tuple[list[str], str]]:
    """The REPL commands of the grammar text @p raw: for each alternative of
    cli_command that names its keyword (`:<name>_sym`), the keywords before
    that name, in the grammar's order, and the alternative's `:<name>_cmd`
    label."""
    commands = []
    for alternative in production_alternatives(raw, "cli_command"):
        symbol = re.search(r":\w+_sym\b", alternative)
        labels = re.findall(r":(\w+_cmd)\b", alternative)
        if not symbol or not labels:
            continue
        aliases = re.findall(r'"([^"]+)"', alternative[:symbol.start()])
        if aliases:
            commands.append((aliases, labels[-1]))
    return commands


def algebra_type_names(algebras: Path) -> list[str]:
    """The type names the descriptors of the algebras under @p algebras
    declare (`type_name = "..."`), sorted; the template's excluded."""
    names = set()
    for descriptor in algebras.glob("*/*_descriptor.tmpl.h"):
        if descriptor.parent.name.startswith("_"):
            continue
        m = re.search(r'\btype_name\s*=\s*"([^"]+)"', descriptor.read_text())
        if m:
            names.add(m.group(1))
    return sorted(names)


# One line on each REPL command, by the label of its alternative in the
# cli_command production. A command without a line here points to the
# REPL's help.
COMMAND_DOCS = {
    "quit_cmd": "Quit the REPL session",
    "version_cmd": "Show Tau version",
    "clear_cmd": "Clear the screen",
    "help_cmd": "Show help (optionally for a specific command)",
    "valid_cmd": "Check if a formula/spec is valid (tautology)",
    "sat_cmd": "Check if a formula/spec is satisfiable",
    "unsat_cmd": "Check if a formula/spec is unsatisfiable",
    "realizable_cmd": "Check if a specification is realizable",
    "unrealizable_cmd": "Check if a specification is unrealizable",
    "unrealizable_core_cmd":
        "Print a minimal unrealizable set of a specification's conjuncts",
    "explain_cmd": "Explain why a specification is unrealizable",
    "solve_cmd": "Find a satisfying assignment. Options: --min, --max, --<type>",
    "lgrs_cmd": "Compute Least General Residual Solution",
    "run_cmd": "Execute a specification (run the synthesis+interpreter pipeline)",
    "stop_cmd": "Clear the stored run session",
    "memory_cmd": "Print the run session's memory (variable-to-value map)",
    "ltl_cmd": "Show the LTL skeleton of a specification",
    "normalize_cmd": "Normalize a formula or specification",
    "subst_cmd": "Substitute: subst <expr> [<from> / <to>]",
    "inst_cmd": "Instantiate: inst <expr> [<var> / <value>]",
    "dnf_cmd": "Convert to Disjunctive Normal Form",
    "cnf_cmd": "Convert to Conjunctive Normal Form",
    "nnf_cmd": "Convert to Negation Normal Form (push negations to atoms)",
    "mnf_cmd": "Convert to Minterm Normal Form",
    "onf_cmd": "Convert to Order Normal Form w.r.t. a variable: onf <var> <expr>",
    "pnf_cmd": "Convert to Prenex Normal Form (quantifiers to the front)",
    "qelim_cmd": "Quantifier elimination",
    "subformulas_cmd": "List the distinct subformulas of an expression, "
                       "numbered from 1 in the order they appear",
    "select_cmd": "Store a numbered subformula of an expression in the "
                  "history: select <n> <expr>",
    "whatis_cmd": "Inspect the type of a formula (wff, bf, spec, etc.)",
    "explicit_cmd": "Write the start of each statement into a specification",
    "explicit_valid_cmd": "Write the start of each statement into a "
                          "specification, read as valid reads it",
    "reset_cmd": "Reset the session: stop a run, clear the history, "
                 "definitions, IO streams and caches, and free unused memory",
    "fragment_cmd": "Switch grammar fragment: fragment ltl (default) or "
                    "fragment ctl_star",
    "get_cmd": "Get the current value of an option",
    "set_cmd": "Set an option: set <name> <value>",
    "enable_cmd": "Enable a boolean option",
    "disable_cmd": "Disable a boolean option",
    "toggle_cmd": "Toggle a boolean option",
    "def_list_cmd": "List all defined recurrence relations and I/O defs",
    "history_list_cmd": "Show the result history",
}


def _set_tokens(info: GrammarInfo):
    """The keywords, operators and fragments, written by hand."""
    info.keywords = [
        "always", "sometimes", "all", "ex", "fall", "fex",
        "in", "out", "console", "file",
        "fallback", "first", "last",
    ]
    info.temporal_ops = ["G", "F", "U", "R", "W", "S", "T"]
    info.ctl_star_ops = ["A", "E"]

    info.wff_ops = [
        ("->", "implication", "wff_imply"),
        ("<-", "reverse implication", "wff_rimply"),
        ("<->", "equivalence", "wff_equiv"),
        ("||", "disjunction", "wff_or"),
        ("^^", "exclusive or", "wff_xor"),
        ("&&", "conjunction", "wff_and"),
        ("!", "negation (syntactic)", "wff_neg"),
        ("|||", "union of the programs (semantic, top level only)", "wff_sem_or"),
        ("&&&", "intersection of the programs (semantic, top level only)", "wff_sem_and"),
        ("-", "complement of the programs (semantic, top level only)", "wff_semantic_neg"),
    ]

    info.bf_ops = [
        (">>", "shift right", "bf_shr"),
        ("<<", "shift left", "bf_shl"),
        ("+", "addition", "bf_add"),
        ("-", "subtraction", "bf_sub"),
        ("%", "modulo", "bf_mod"),
        ("*", "multiplication", "bf_mul"),
        ("/", "division", "bf_div"),
        ("!|", "NOR", "bf_nor"),
        ("!^", "XNOR", "bf_xnor"),
        ("!&", "NAND", "bf_nand"),
        ("|", "OR", "bf_or"),
        ("^", "XOR", "bf_xor"),
        ("&", "AND", "bf_and"),
        ("'", "complement", "bf_neg"),
    ]

    info.relational_ops = [
        ("=", "equality", "bf_eq"),
        ("!=", "inequality", "bf_neq"),
        ("<", "less than", "bf_lt"),
        ("<=", "less or equal", "bf_lteq"),
        (">", "greater than", "bf_gt"),
        (">=", "greater or equal", "bf_gteq"),
        ("!<", "not less than", "bf_nlt"),
        ("!>", "not greater than", "bf_ngt"),
        ("!<=", "not less or equal", "bf_nlteq"),
        ("!>=", "not greater or equal", "bf_ngteq"),
    ]

    info.fragments = ["ltl", "ctl_star", "ctl*"]


def _build_production_docs(info: GrammarInfo):
    """The production summaries of the help panel, written by hand."""
    info.wff_productions = [
        {"syntax": "(wff)", "label": "wff_parenthesis", "doc": "Parenthesized formula"},
        {"syntax": "sometimes wff / <> wff", "label": "wff_sometimes", "doc": "Eventually (diamond)"},
        {"syntax": "always wff / [] wff / G wff", "label": "wff_always", "doc": "Globally (box)"},
        {"syntax": "F wff", "label": "wff_F", "doc": "Future / Eventually"},
        {"syntax": "A wff", "label": "wff_A", "doc": "For-all paths (CTL*)"},
        {"syntax": "E wff", "label": "wff_E", "doc": "Exists-path (CTL*)"},
        {"syntax": "- wff", "label": "wff_semantic_neg", "doc": "Complement of the programs of a specification (top level only)"},
        {"syntax": "wff &&& wff", "label": "wff_sem_and", "doc": "The programs of both specifications (top level only)"},
        {"syntax": "wff ||| wff", "label": "wff_sem_or", "doc": "The programs of one of the specifications (top level only)"},
        {"syntax": "wff ? wff : wff", "label": "wff_conditional", "doc": "Conditional (if-then-else)"},
        {"syntax": "all vars wff", "label": "wff_all", "doc": "Universal quantification"},
        {"syntax": "ex vars wff", "label": "wff_ex", "doc": "Existential quantification"},
        {"syntax": "wff -> wff", "label": "wff_imply", "doc": "Implication"},
        {"syntax": "wff <- wff", "label": "wff_rimply", "doc": "Reverse implication"},
        {"syntax": "wff <-> wff", "label": "wff_equiv", "doc": "Biconditional / equivalence"},
        {"syntax": "wff || wff", "label": "wff_or", "doc": "Disjunction"},
        {"syntax": "wff ^^ wff", "label": "wff_xor", "doc": "Exclusive or"},
        {"syntax": "wff && wff", "label": "wff_and", "doc": "Conjunction"},
        {"syntax": "! wff", "label": "wff_neg", "doc": "Syntactic negation"},
        {"syntax": "T", "label": "wff_t", "doc": "True (tautology)"},
        {"syntax": "F", "label": "wff_f", "doc": "False (contradiction)"},
        {"syntax": "wff U wff", "label": "wff_U", "doc": "Until"},
        {"syntax": "wff R wff", "label": "wff_R", "doc": "Release"},
        {"syntax": "wff W wff", "label": "wff_W", "doc": "Weak until"},
        {"syntax": "wff S wff", "label": "wff_S", "doc": "Since (past)"},
        {"syntax": "wff T wff", "label": "wff_T", "doc": "Triggered (past)"},
        {"syntax": "bf = bf", "label": "bf_eq", "doc": "Equality"},
        {"syntax": "bf != bf", "label": "bf_neq", "doc": "Inequality"},
        {"syntax": "bf < bf", "label": "bf_lt", "doc": "Less than"},
        {"syntax": "bf <= bf", "label": "bf_lteq", "doc": "Less or equal"},
        {"syntax": "bf > bf", "label": "bf_gt", "doc": "Greater than"},
        {"syntax": "bf >= bf", "label": "bf_gteq", "doc": "Greater or equal"},
        {"syntax": "bf <= bf <= bf", "label": "bf_interval", "doc": "Interval constraint"},
    ]

    info.bf_productions = [
        {"syntax": "(bf)", "label": "bf_parenthesis", "doc": "Parenthesized expression"},
        {"syntax": "{source}", "label": "ba_constant", "doc": "BA constant"},
        {"syntax": "variable", "label": "variable", "doc": "Variable reference"},
        {"syntax": "fall vars bf", "label": "bf_fall", "doc": "Boolean universal quantifier"},
        {"syntax": "fex vars bf", "label": "bf_fex", "doc": "Boolean existential quantifier"},
        {"syntax": "bf >> bf", "label": "bf_shr", "doc": "Shift right"},
        {"syntax": "bf << bf", "label": "bf_shl", "doc": "Shift left"},
        {"syntax": "bf + bf", "label": "bf_add", "doc": "Addition"},
        {"syntax": "bf - bf", "label": "bf_sub", "doc": "Subtraction"},
        {"syntax": "bf % bf", "label": "bf_mod", "doc": "Modulo"},
        {"syntax": "bf * bf", "label": "bf_mul", "doc": "Multiplication"},
        {"syntax": "bf / bf", "label": "bf_div", "doc": "Division"},
        {"syntax": "bf !| bf", "label": "bf_nor", "doc": "NOR"},
        {"syntax": "bf !^ bf", "label": "bf_xnor", "doc": "XNOR"},
        {"syntax": "bf !& bf", "label": "bf_nand", "doc": "NAND"},
        {"syntax": "bf | bf", "label": "bf_or", "doc": "OR"},
        {"syntax": "bf ^ bf", "label": "bf_xor", "doc": "XOR"},
        {"syntax": "bf & bf", "label": "bf_and", "doc": "AND (explicit)"},
        {"syntax": "bf bf", "label": "bf_and_nosep", "doc": "AND (implicit, no separator)"},
        {"syntax": "1 [: type]", "label": "bf_t", "doc": "True / top element"},
        {"syntax": "0 [: type]", "label": "bf_f", "doc": "False / bottom element"},
        {"syntax": "bf'", "label": "bf_neg", "doc": "Complement / negation"},
    ]

    info.constraint_productions = [
        {"syntax": "[var != num]", "label": "ctn_neq", "doc": "Constant-time not-equal constraint"},
        {"syntax": "[var = num]", "label": "ctn_eq", "doc": "Constant-time equality constraint"},
        {"syntax": "[var >= num]", "label": "ctn_gteq", "doc": "Constant-time greater-or-equal"},
        {"syntax": "[var > num]", "label": "ctn_gt", "doc": "Constant-time greater-than"},
        {"syntax": "[var <= num]", "label": "ctn_lteq", "doc": "Constant-time less-or-equal"},
        {"syntax": "[var < num]", "label": "ctn_lt", "doc": "Constant-time less-than"},
    ]


def grammar_to_autocomplete(info: GrammarInfo) -> list[dict]:
    """Produce flat autocomplete entries from grammar info."""
    entries = []

    # Commands
    for prod in info.cli_productions:
        for alias in prod["aliases"]:
            entries.append({
                "label": alias,
                "type": "command",
                "doc": prod["doc"],
                "detail": prod["label"],
            })

    # Keywords
    for kw in info.keywords:
        entries.append({"label": kw, "type": "keyword", "doc": f"Keyword: {kw}"})

    # Temporal operators
    for op in info.temporal_ops:
        entries.append({"label": op, "type": "temporal", "doc": "LTL temporal operator"})
    for op in info.ctl_star_ops:
        entries.append({"label": op, "type": "ctl_star", "doc": "CTL* path quantifier"})

    # Types
    for t in info.types:
        entries.append({"label": t, "type": "type", "doc": "Boolean Algebra type"})

    # Fragments
    for f in info.fragments:
        entries.append({"label": f, "type": "fragment", "doc": "Grammar fragment"})

    # Special constants
    entries.append({"label": "T", "type": "constant", "doc": "True (wff tautology)"})
    entries.append({"label": "F", "type": "constant", "doc": "False (wff contradiction)"})

    return entries


def grammar_to_help_sections(info: GrammarInfo) -> dict:
    """Convert grammar info into structured help content."""
    return {
        "grammar_raw": info.raw_text,
        "wff_rules": info.wff_productions,
        "bf_rules": info.bf_productions,
        "cli_rules": info.cli_productions,
        "constraint_rules": info.constraint_productions,
        "keywords": info.keywords,
        "temporal_ops": info.temporal_ops,
        "ctl_star_ops": info.ctl_star_ops,
        "types": info.types,
        "wff_ops": info.wff_ops,
        "bf_ops": info.bf_ops,
        "relational_ops": info.relational_ops,
        "fragments": info.fragments,
    }


# Singleton
_grammar_info: GrammarInfo | None = None


def get_grammar() -> GrammarInfo:
    global _grammar_info
    if _grammar_info is None:
        _grammar_info = parse_grammar()
    return _grammar_info
