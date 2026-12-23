# Mixed WFC Demo
#
# Demonstrates FastWFCMixer, which makes an output in several pieces with a style that
# changes from place to place.
# This example shows how to:
# 1. Add samples to groups
# 2. Change the style with shares: small rooms on the left, large halls on the right
# 3. Give an edge of a finished piece to the next one, so that the two fit together
#

extends Node

# FastWFC utility class for data conversion
const FastWFC = preload("../../FastWFC.gd")

# File paths
var input_image_path = "res://addons/Godot_Fast_WFC/demo/overlapping/Rooms.png"
var image_output_path = "res://addons/Godot_Fast_WFC/demo/mixed/Mixed_output.png"

# Generation parameters
const PIECE = 48  # Cells on each side of a piece
const PIECES = 4  # In one row, from left to right
const EDGE = 3  # Cells of the last piece that the next one gets. Not less than the pattern size.
const REMAKE = 4  # The last cells of a piece are made again, because nothing fits behind some of them
const ATTEMPTS = 20  # Some seeds have no solution

func _ready():
	var mixer = FastWFCMixer.new()
	var rooms = FastWFC.png_to_color_array(input_image_path)

	# The same sample two times. White is open floor. Group 0 prefers patterns with little
	# white, and group 1 prefers patterns with much white. Two different samples also work.
	mixer.add_sample(rooms, 0, 1.0, Color.WHITE, -0.4)
	mixer.add_sample(rooms, 1, 1.0, Color.WHITE, 0.9)

	# The output has numbers. Each number is a position in this list of colors.
	var colors = mixer.get_colors()
	var width = PIECE * PIECES
	var output = PackedByteArray()
	output.resize(width * PIECE)

	for piece in PIECES:
		# The first piece starts at the left side. The others start inside the last one.
		var start = maxi(piece * PIECE - REMAKE - EDGE, 0)
		if not generate_piece(mixer, output, width, start, (piece + 1) * PIECE, piece):
			printerr("WFC generation failed - try other seeds")
			get_tree().quit(1)
			return

	var image = Image.create(width, PIECE, false, Image.FORMAT_RGB8)
	for i in output.size():
		image.set_pixel(i % width, i / width, colors[output[i]])
	if image.save_png(ProjectSettings.globalize_path(image_output_path)) == OK:
		print("Mixed WFC demo completed successfully")
		print("Output saved to: " + image_output_path)
	else:
		printerr("Failed to save output image")
	get_tree().quit()

# Fills the columns from `start` to `end` of the output. If there is a piece before this
# one, its first EDGE columns are known, and stay as they are.
func generate_piece(mixer: FastWFCMixer, output: PackedByteArray, width: int, start: int, end: int, piece: int) -> bool:
	var piece_width = end - start
	var known = PackedByteArray()
	var shares = PackedFloat32Array()
	for y in PIECE:
		for x in range(start, end):
			var is_known = piece > 0 and x < start + EDGE
			known.append(output[y * width + x] if is_known else FastWFCMixer.UNKNOWN)
			# The share of the halls grows from 0 on the left to 1 on the right
			var halls = float(x) / (width - 1)
			shares.append(1.0 - halls)
			shares.append(halls)

	for attempt in ATTEMPTS:
		var result = mixer.generate(piece_width, PIECE, known, shares, 1000 * piece + attempt)
		if result.is_empty():
			continue
		for y in PIECE:
			for x in piece_width:
				output[y * width + start + x] = result[y * piece_width + x]
		return true
	return false
