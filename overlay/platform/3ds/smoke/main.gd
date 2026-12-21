extends Node3D

func _ready() -> void:
	var arrays: Array = $Box.mesh.get_mesh_arrays()
	var compressed := ArrayMesh.new()
	compressed.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays, [], {}, Mesh.ARRAY_FLAG_COMPRESS_ATTRIBUTES)
	assert(compressed.surface_get_format(0) & Mesh.ARRAY_FLAG_COMPRESS_ATTRIBUTES)
	$Box.mesh = compressed
	print("PICA200 test scene entered")
	var png := _check_codec("PNG", "res://png-test.ctex", 64, Vector2i(37, 37))
	var webp := _check_codec("WebP", "res://webp-test.ctex", 8, Vector2i(6, 6))
	var ui := CanvasLayer.new()
	add_child(ui)
	_add_panel(ui, png, Vector2(52, 64))
	_add_panel(ui, webp, Vector2(224, 64))
	print("Canvas 2D scene ready. A opens the display test.")

func _add_panel(ui: CanvasLayer, texture: Texture2D, origin: Vector2) -> void:
	var border := ColorRect.new()
	border.color = Color(0.92, 0.95, 0.97)
	border.position = origin - Vector2(4, 4)
	border.size = Vector2(132, 132)
	ui.add_child(border)
	var picture := TextureRect.new()
	picture.texture = texture
	picture.expand_mode = TextureRect.EXPAND_IGNORE_SIZE
	picture.position = origin
	picture.size = Vector2(124, 124)
	ui.add_child(picture)

func _check_codec(label: String, path: String, side: int, blue_point: Vector2i) -> Texture2D:
	var texture := load(path) as CompressedTexture2D
	if texture == null:
		print("%s CTEX FAIL: load" % label)
		return null
	var image := texture.get_image()
	if image == null or image.get_size() != Vector2i(side, side):
		print("%s CTEX FAIL: size" % label)
		return null
	var first := image.get_pixel(2, 2)
	var last := image.get_pixelv(blue_point)
	var expected := Vector3i(68, 213, 119) if label == "PNG" else Vector3i(55, 157, 231)
	if Vector3i(first.r8, first.g8, first.b8) != Vector3i(235, 82, 65) or Vector3i(last.r8, last.g8, last.b8) != expected:
		print("%s CTEX FAIL: pixels" % label)
		return null
	print("%s CTEX OK (%dx%d)" % [label, side, side])
	return texture

func _process(delta: float) -> void:
	$Box.rotate_y(delta)
	$Prism.rotate_y(-delta)
	$Camera.position.x = Input.get_joy_axis(0, JOY_AXIS_LEFT_X) * 0.65
