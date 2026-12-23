#!/usr/bin/env python3
"""
Streams of the type str: a Python str or bytes is the string itself, whatever
is in it, and an output gives it back.
"""

import tau_loader as tau


def refused(error, call):
	try:
		call()
	except error:
		return
	raise AssertionError(f"no {error.__name__}")


TEXTS = ["", "a", "two words", 'say "no"', '"', '""', "{ \"a\" }:str", "}",
	"#x61", "# no comment", "back\\slash\\n", "\u00e9\u20ac", "line\nbreak",
	"0", "always o1[t] = 0.", "\0", "x" * 5000]
BYTES = [b"", b"a", b"\0", b"\xff\xfe", b"\xc3", bytes(range(256))]


def main():
	if not tau.sat('{ "a" }:str = { "a" }:str'):
		tau.skip("strings need str in the pack")
	i = tau.get_interpreter(
		"always (o1[t]:str = i1[t]:str && o2[t]:str != i1[t]:str).").unwrap()
	for given in TEXTS + BYTES:
		raw = given.encode() if isinstance(given, str) else given
		step = i.step({"i1": given}).unwrap().outputs
		out = step["o1"]
		assert out.type == "str"
		assert bytes(out) == raw, (given, out.text)
		if isinstance(given, str):
			assert str(out) == given, (given, out.text)
		assert "\n" not in out.text, out.text
		assert bytes(step["o2"]) != raw
		# the value itself, and what str() and bytes() give of it, read back
		assert bytes(i.step({"i1": out}).unwrap().outputs["o1"]) == raw
		assert bytes(i.step({"i1": bytes(out)}).unwrap()
			.outputs["o1"]) == raw
	# the string invented beside another one
	other = lambda s: bytes(i.step({"i1": s}).unwrap().outputs["o2"])
	assert (other("a"), other(""), other(b"\0")) == (b"", b"\0", b"")
	# no text, so str() has nothing to give
	out = i.step({"i1": b"\xff"}).unwrap().outputs["o1"]
	refused(UnicodeDecodeError, lambda: str(out))
	assert out.text == "#xff", out.text
	refused(TypeError, lambda: int(out))
	refused(TypeError, lambda: i.step({"i1": 1}))
	refused(TypeError, lambda: i.step({"i1": True}))

	tau.reset_definitions()
	j = tau.get_interpreter("always o3[t]:sbf = i3[t]:sbf.").unwrap()
	refused(TypeError, lambda: j.step({"i3": b"1"}))
	refused(TypeError, lambda: bytes(
		j.step({"i3": "1"}).unwrap().outputs["o3"]))
	print("strings: ok")


if __name__ == "__main__":
	main()
