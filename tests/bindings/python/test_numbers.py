#!/usr/bin/env python3
"""
Python numbers as the values of bitvector streams: an int is the number it is,
one among them, and int() of an output gives it back.
"""

import tau_loader as tau


def refused(error, call):
	try:
		call()
	except error:
		return
	raise AssertionError(f"no {error.__name__}")


def main():
	if not any(n.startswith("bv-") for n in tau.option_names()):
		tau.skip("numbers need bv in the pack")
	for width in (1, 2, 8, 24, 64, 384):
		tau.reset_definitions()
		i = tau.get_interpreter(
			f"always o1[t]:bv[{width}] = i1[t]:bv[{width}].").unwrap()
		top = 2 ** width - 1
		for n in sorted({0, 1, min(2, top), top - 1, top}):
			for given in (n, str(n), "{" + str(n) + "}", hex(n)):
				out = i.step({"i1": given}).unwrap().outputs["o1"]
				assert int(out) == n, (width, given, out.text)
				assert out.type == f"bv[{width}]"
			# as written, and the value itself
			assert int(i.step({"i1": out.text}).unwrap()
				.outputs["o1"]) == n
			assert int(i.step({"i1": out}).unwrap().outputs["o1"]) == n
		# the same through step() on the module, by stream_at
		r = tau.step(i, {tau.stream_at("i1", i.time_point): 1}).unwrap()
		assert list(r.values()) == ["1" if width == 1 else "{ 1 }"], r
		assert not i.step({"i1": top + 1}), "a value too wide was taken"
		assert not i.step({"i1": -1}), "a negative value was taken"

	tau.reset_definitions()
	i = tau.get_interpreter(
		"always (o2[t]:sbf = i2[t]:sbf && o3[t]:tau = i3[t]:tau).").unwrap()
	out = i.step({"i2": True, "i3": False}).unwrap().outputs
	assert (out["o2"].text, out["o3"].text) == ("1", "F"), out
	refused(TypeError, lambda: i.step({"i2": 1, "i3": "F"}))
	refused(TypeError, lambda: i.step({"i2": 1.5, "i3": "F"}))
	refused(TypeError, lambda: int(out["o2"]))
	print("numbers: ok")


if __name__ == "__main__":
	main()
