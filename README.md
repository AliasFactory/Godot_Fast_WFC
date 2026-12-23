This is a wrapper of a C++ version of a WFC algorithm. This plugin includes three quick demos as well as the sample data used in the repo of the core algorithm.

The authors of the core algorithm provide much more detail on their project page.

https://github.com/mxgmn/WaveFunctionCollapse

https://github.com/math-fehr/fast-wfc

## Mix samples and continue an output

`FastWFCMixer` makes overlapping WFC with more than one sample. You can use it for two things:

* **Change the style from place to place.** Each sample belongs to a group. Each cell of the output has a share for each group.
* **Continue a finished output.** Cells can be known before the generation. Give an edge of a finished piece to the next piece, and the two fit together. With this, you can make a map without an end.

```gdscript
const FastWFC = preload("res://addons/Godot_Fast_WFC/FastWFC.gd")

func make_map(width: int, height: int) -> Array:
	var mixer = FastWFCMixer.new()
	mixer.add_sample(FastWFC.png_to_color_array("res://rooms.png"), 0)    # group 0
	mixer.add_sample(FastWFC.png_to_color_array("res://halls.png"), 1)    # group 1

	# One value for each cell, row after row: UNKNOWN, or the number of a color
	var known = PackedByteArray()
	known.resize(width * height)
	known.fill(FastWFCMixer.UNKNOWN)

	# One value for each cell and group. Here, both samples count the same everywhere.
	var shares = PackedFloat32Array()
	shares.resize(width * height * 2)
	shares.fill(1.0)

	# Each value in the result is a position in colors. The result is empty if it failed.
	var result = mixer.generate(width, height, known, shares, 12345)
	var colors = mixer.get_colors()
	return Array(result).map(func(number): return colors[number])
```

Things to know:

* **The samples must fit together.** Groups that touch need patterns in common. If they have none, the generation fails.
* **Share 0 forbids a group in a cell.** Use it to keep a style pure. Near the border between two styles, give both a share.
* **Known edge:** give the next piece at least as many cells as the pattern size (3 by default).
* **Do not use the outermost cells of a piece as the known edge.** In some places, nothing fits behind them. Take the edge a few cells farther inside, and let the next piece make the last cells again. The demo in `demo/mixed` shows this.
* **If the generation fails, try another seed.** The same seed and the same input always give the same result.
* **Threads:** you can call `generate()` in a thread. Do not add samples at the same time.
