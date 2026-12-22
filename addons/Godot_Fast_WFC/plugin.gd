@tool
extends EditorPlugin

# Fast WFC Plugin
#
# This plugin provides Wave Function Collapse (WFC) functionality for Godot through:
# 1. A GDExtension wrapper around the fast-wfc C++ library (FastWFCWrapper)
# 2. Utility functions for preparing data and interpreting results (FastWFC.gd)
#


func _enter_tree():
	if not ClassDB.class_exists("FastWFCWrapper"):
		printerr("WARNING: FastWFCWrapper class not registered by GDExtension")
