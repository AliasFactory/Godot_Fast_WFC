@tool
extends EditorPlugin

# Fast WFC Plugin
#
# This plugin provides Wave Function Collapse (WFC) functionality for Godot through:
# 1. A GDExtension wrapper around the fast-wfc C++ library (FastWFCWrapper)
# 2. A class that mixes samples and continues a finished output (FastWFCMixer)
# 3. Utility functions for preparing data and interpreting results (FastWFC.gd)
#


func _enter_tree():
	for name_of_class in ["FastWFCWrapper", "FastWFCMixer"]:
		if not ClassDB.class_exists(name_of_class):
			printerr("WARNING: " + name_of_class + " class not registered by GDExtension")
