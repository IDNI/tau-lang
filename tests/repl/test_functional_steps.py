"""Compare the default solver and the optional provider on typed Tau commands."""
from pathlib import Path
from subprocess import run
from tempfile import TemporaryDirectory
import re
import sys


def check(label, formula, compiled, expected=None, inputs=(0, 1, 2, 255)):
    """Run each arm with fresh streams. Check the route as well as the bytes."""
    baseline = None
    warnings = None
    for flag in (None, "false", "true"):
        with TemporaryDirectory() as directory:
            work = Path(directory)
            (work / "in").write_text("".join(f"{v}\n" for v in inputs))
            script = ('i1 : bv[8] := in file("in")\n'
                      'o1 : bv[8] := out file("out")\n'
                      f'r ({formula})\nq\n')
            args = [sys.argv[1], "--charvar", "false", "--benchmarks", "false", "--severity", "info"]
            if flag is not None:
                args.extend(["--functional-steps", flag])
            p = run(args, input=script, capture_output=True, cwd=work,
                    text=True, timeout=30)
            trace = p.stdout + p.stderr
            route = re.findall(r"functional step provider: (true|false|0|1)", trace)
            values = (work / "out").read_bytes() if (work / "out").exists() else None
            if compiled is None:
                if values is not None or route or "Syntax Error" not in trace:
                    raise AssertionError((label, flag, values, trace[-500:]))
                result = (p.returncode, p.stderr)
                if flag is None:
                    baseline = result
                if result != baseline:
                    raise AssertionError((label, flag, baseline, result))
                continue
            if p.returncode or values is None:
                raise AssertionError((label, flag, trace[-500:]))
            temporal = [s for s in trace.splitlines() if "no future temporal operator" in s]
            if flag is None:
                baseline, warnings = values, temporal
            if temporal != warnings:
                raise AssertionError((label, flag, warnings, temporal))
            if values != baseline or (expected is not None and
                                      list(map(int, values.split())) != expected):
                raise AssertionError((label, flag, baseline, values))
            if flag == "true":
                if len(route) != 1 or (route[0] in ("true", "1")) != compiled:
                    raise AssertionError((label, flag, route, trace[-500:]))
            elif route:
                raise AssertionError((label, flag, route))


x, y = "i1[t]:bv[8]", "o1[t]:bv[8]"
zero, one = "{ #x00 }:bv[8]", "{ #x01 }:bv[8]"
check("space before offset", f"{y} = i1 [t]:bv[8]", None)
check("wrap", f"{y} = ({x} + {one})", True, [1, 2, 3, 0])
check("guard", f"(({x} = {zero}) -> ({y} = {one})) && "
      f"(!({x} = {zero}) -> ({y} = {x}))", True, [1, 1, 2, 255])
check("choice", f"({y} = {x}) || ({y} = {zero})", False)
check("cycle", f"({y} = {y}) && ({y} = {x})", False, [0, 1, 2, 255])
check("partial guard", f"({x} != {zero}) -> ({y} = {x})", False,
      [1, 2, 255], inputs=(1, 2, 255))
check("unused input", f"{y} = ({x} - {x})", False, [0])
two, three, seven = "{ #x02 }:bv[8]", "{ #x03 }:bv[8]", "{ #x07 }:bv[8]"
guard = f"({x} <= {seven})"
numerator = f"({x} * {two})"
bounds = (f"({y} <= {x}) && (({y} * {three}) <= {numerator}) && "
          f"({numerator} < (({y} + {one}) * {three}))")
check("bounded quotient", f"({guard} -> ({bounds})) && "
      f"(!{guard} -> ({y} = {zero}))", True, [0, 0, 1, 4, 0],
      inputs=(0, 1, 2, 7, 255))
# The same comparisons cannot justify division over the entire word.
check("possible wrap", bounds, False, [0, 0, 1, 4], inputs=(0, 1, 2, 7))
