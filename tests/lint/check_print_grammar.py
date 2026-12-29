# To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

"""Keep the printer's word boundaries and grouping rules tied to tau.tgf."""
import re
from collections import defaultdict
from pathlib import Path

root = Path(__file__).resolve().parents[2]
printer = "".join((root / "src" / name).read_text(encoding="utf-8")
                  for name in ("print_syntax.h", "tau_tree_printers.tmpl.h"))
names = (root / "src/declared_names.h").read_text(encoding="utf-8")
grammar = (root / "parser/tau.tgf").read_text(encoding="utf-8")
grammar = re.sub(r"(?m)(?:^|[ \t]+)#.*", "", grammar)
rules = defaultdict(list)
for name, body in re.findall(r"^(\w+)(?:\[\w+\])?\s*=>\s*(.*?)\.[ \t]*$",
                             grammar, re.M | re.S):
    rules[name].append(" ".join(body.split()))


def quoted(text):
    return re.findall(r'"(\w+)"', text)


def table(source, name):
    return quoted(source.split(name, 1)[1].split("{", 1)[1].split("}", 1)[0])


def check(name, expected, actual):
    if expected != actual:
        raise SystemExit(f"Review {name} in the printer.\nGrammar {expected}\nPrinter {actual}")


# Strip optional switches and step counts. A required operand before or
# after the expression prevents an ordinary product from being a command.
commands = []
for body in rules["cli_command"]:
    for arm in re.split(r":\w+_cmd\b", body):
        arm = re.sub(r"\[([^]]*)\]", lambda m: m[1] if "_arg" in m[1] else "", arm)
        arm = re.sub(r":\w+_sym\b", "", arm)
        # A command whose words stand in a rule of their own.
        arm = re.sub(r"\b\w+_sym\b", lambda m: " ".join(rules.get(m[0], [m[0]])), arm)
        arm = re.sub(r"[\s|()]", "", arm)
        if re.fullmatch(r'(?:"\w+")+__(?:spec_arg|term_or_spec|\w+_cmd_arg)(?:&~\w+)?', arm):
            commands.extend(quoted(arm))
check("expression_commands", sorted(commands), sorted(table(printer, "expression_commands")))

check("prefix_words", sorted(quoted(" ".join(rules["temporal_word"]))),
      sorted(table(names, "prefix_words")))
tight = " ".join(rules["wff_tight_op"])
pairs = re.findall(r"wff_temporal_lhs __ \((.*?)\) __ wff_or_operand", tight)
check("infix_words in production order", quoted(" ".join(pairs)), table(names, "infix_words"))
check("two spellings per temporal sign", [2] * len(pairs), [len(quoted(p)) for p in pairs])
signs = re.findall(r'level::temporal, " (\w) "', printer)
check("the same signs joined to an operand",
      [f"wff_temporal_lhs (({p}) _ | __ ({p})) wff_or_operand" for p in pairs],
      [body for name in rules if name.startswith("wff_joined_") for body in rules[name]])
check("printed temporal signs", [quoted(p)[0] for p in pairs], signs)

# Inspect every alternative of an expression, including unnamed references
# and the intermediate levels. The parser lowers or removes the forms below
# before the printer sees them. Every other operation needs a binding level.
levels = {n for n in rules if re.fullmatch(r"bf_\w+_(level|first)|wff_joined_\w+", n)
          and n != "bf_open_first"}
levels.update("bf bf_factor bf_primary wff wff_nsem wff_or_operand wff_tight_op".split())
forms = " ".join(body for n in levels for body in rules[n])
unquoted = re.sub(r"\"[^\"]*\"|'[^']*'", "", forms)
symbols = set(re.findall(r"\b[a-z]\w*", unquoted))
leaves = set("""
    ba_constant variable capture history constraint type typed op_comp op_call
    bf_t bf_f wff_t wff_f bf_ref wff_ref expr_ref ref q_vars bare_term
    bf_abs wff_once wff_historically bf_parenthesis wff_parenthesis
    bf_cast_oprnd bf_neg_oprnd sub_operand bf_nosep_or_capture wff_temporal_lhs
    tuple_eq tuple_neq tuple_first
""".split())
table_body = printer.split("constexpr production of(")[1].split("default:")[0]
bindings = set(re.findall(r"case (\w+):", table_body))
guards = {n for n in rules if n.startswith("bf_past_")}
check("unclassified operands in case bf", [], sorted(symbols - levels - leaves - bindings - guards))

# These delimiters can extend a binder, type or fallback past its parent.
check("binder list", ["q_var (_ ',' _ q_var)*"], rules["q_vars"])
check("call arguments", ["'(' [ (_ bf:ref_arg) (_ ',' _ ref_arg)* ] _ ')'"], rules["ref_args"])
check("conditional", ["wff_nsem _ '?' _ wff_nsem _ ':' _ wff_nsem"],
      re.findall(r"\(([^()]*)\)\s*:wff_conditional", forms))
check("call", ['sym [offsets] ref_args [typed] [_ "fallback" __ fp_fallback]'], rules["ref"])
check("fallback", ['"first":first_sym | "last":last_sym | capture | expr_ref | wff | bf'],
      rules["fp_fallback"])
