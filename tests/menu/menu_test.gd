extends Node
var title
var menu
var elapsed := 0.0
var step := 0
var bars := []
var last_index := -1
var automated := true
var injecting := false

func tap(button: JoyButton) -> void:
	injecting = true
	for pressed in [true, false]:
		var event := InputEventJoypadButton.new()
		event.button_index = button
		event.pressed = pressed
		Input.parse_input_event(event)
		Input.flush_buffered_events()
	injecting = false

func bake_sky(path: String) -> void:
	# Render the game's own GLSL once on PC for hardware without canvas shaders.
	var cinematic = load("res://arena_advanced/titulo.gd")
	var viewport := SubViewport.new()
	viewport.size = Vector2i(400, 225)
	viewport.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	add_child(viewport)
	for code in [cinematic.CEU, cinematic.NUVEM_PERTO]:
		var rect := ColorRect.new()
		rect.size = viewport.size
		var mat := ShaderMaterial.new()
		mat.shader = Shader.new()
		mat.shader.code = code
		mat.set_shader_parameter("t", 8.0)
		rect.material = mat
		viewport.add_child(rect)
	await RenderingServer.frame_post_draw
	await RenderingServer.frame_post_draw
	var result := viewport.get_texture().get_image().save_png(path)
	report("sky bake " + str(result))
	get_tree().quit(result)

func adapt_title() -> void:
	var cin = title._cin
	if not cin:
		return
	var image := Image.new()
	if image.load_png_from_buffer(FileAccess.get_file_as_bytes("res://menu_sky.png")) == OK:
		var sky := TextureRect.new()
		sky.texture = ImageTexture.create_from_image(image)
		sky.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
		for layer in cin.get_children():
			if layer is ColorRect and layer.material is ShaderMaterial:
				layer.hide()
		cin.add_child(sky)
		cin.move_child(sky, 0)
	for label in title._logo.find_children("*", "Label", true, false):
		if label.material is ShaderMaterial:
			label.add_theme_color_override("font_color", label.material.get_shader_parameter("c1"))
			label.material = null
	# Avoid shrinking a long sprite strip to a single 256-pixel texture.
	for sprite in [cin._ray, cin._lug]:
		if not sprite.texture is AtlasTexture:
			continue
		var atlas = sprite.texture
		var pixels = atlas.atlas.get_image()
		var side = pixels.get_height()
		sprite.texture = ImageTexture.create_from_image(pixels.get_region(Rect2i(0, 0, side, side)))

func add_panel(list) -> void:
	var panel := ColorRect.new()
	panel.color = Color("f5f5fc")
	menu.add_child(panel)
	menu.move_child(panel, 0)
	var bar := ColorRect.new()
	bar.color = Color("203557")
	panel.add_child(bar)
	bars.append([panel, bar, list])

func refresh_panels() -> void:
	for entry in bars:
		var list = entry[2]
		var panel = entry[0]
		panel.position = list.global_position - menu.global_position - Vector2(12, 8)
		panel.size = list.size + Vector2(24, 16)
		var bar = entry[1]
		bar.visible = list.active and list.index >= 0 and list.index < list._rows.size()
		if bar.visible:
			var row = list._rows[list.index]
			bar.position = row.global_position - panel.global_position
			bar.size = row.size

func report(message: String) -> void:
	print("MENU ", message)
	var path := OS.get_environment("PUE_TEST_LOG") if OS.has_environment("PUE_TEST_LOG") else "sdmc:/3ds/GodotPUE47/menu.log"
	var log_file := FileAccess.open(path, FileAccess.WRITE if message == "mount" else FileAccess.READ_WRITE)
	if log_file:
		log_file.seek_end()
		log_file.store_line(message)

func _ready() -> void:
	var path := OS.get_environment("PUE_TEST_PACK")
	if path.is_empty():
		path = "sdmc:/3ds/GodotPUE47/Game.pck"
	report("mount")
	if not ProjectSettings.load_resource_pack(path, false):
		report("mount failed")
		return
	if OS.has_environment("PUE_BAKE_SKY"):
		await bake_sky(OS.get_environment("PUE_BAKE_SKY"))
		return
	Controls.setup_menus()
	var locale = load("res://coop/pt_br.gd")
	locale.start()
	locale.locale = "pt_BR"
	TranslationServer.set_locale("pt_BR")
	var font := FontFile.new()
	font.data = FileAccess.get_file_as_bytes("res://arena_advanced/lyran/BarlowCondensed-Bold.ttf")
	ThemeDB.fallback_font = font
	ThemeDB.get_default_theme().default_font = font
	report("loading title")
	var script = load("res://scripts/front/title_screen.gd")
	if not script or not script.can_instantiate():
		report("title failed")
		return
	title = script.new()
	add_child(title)
	title.show_instant()
	adapt_title()
	report("title attached")
	var slots = load("res://scripts/front/save_slots_menu.gd")
	if not slots or not slots.can_instantiate():
		report("menu failed")
		return
	menu = slots.new()
	add_child(menu)
	add_panel(menu.slots)
	add_panel(menu.side)
	menu.picked.connect(func(id, slot): report("picked %s %s" % [id,slot]))
	report("slots attached")

func _process(delta: float) -> void:
	if not menu:
		return
	elapsed += delta
	if menu.visible:
		refresh_panels()
		if last_index != menu.slots.index:
			last_index = menu.slots.index
			report("slot index " + str(last_index))
	if not automated:
		return
	if step == 0 and elapsed > 6:
		step = 1
		tap(JOY_BUTTON_A)
		report("slots visible: " + str(menu.visible))
	elif step == 1 and elapsed > 9:
		step = 2
		tap(JOY_BUTTON_DPAD_DOWN)
	elif step == 2 and elapsed > 11:
		step = 3
		report("down: " + str(menu.slots.index))
		tap(JOY_BUTTON_B)
		report("returned: " + str(not menu.visible))
	elif step == 3 and elapsed > 14:
		step = 4
		tap(JOY_BUTTON_A)
		report("reopened: " + str(menu.visible))
		automated = false

func _input(event: InputEvent) -> void:
	if not menu or not event.is_pressed() or event.is_echo():
		return
	if not injecting and event is InputEventJoypadButton:
		automated = false
	if (not menu.visible and event.is_action_pressed("pk_ok")) or event.is_action_pressed("pk_back"):
		get_viewport().set_input_as_handled()
		if menu.visible:
			menu.hide()
			title.show_press_start(true)
		else:
			title.show_press_start(false)
			menu.open([])
	report("input " + event.as_text())
