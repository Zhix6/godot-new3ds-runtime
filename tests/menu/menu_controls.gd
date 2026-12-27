class_name Controls
extends RefCounted
static func device() -> String:
	return "keyboard"
static func key_label(_action: StringName) -> String:
	return "A"
static func setup_menus() -> void:
	var mapping := {"pk_up": JOY_BUTTON_DPAD_UP, "pk_down": JOY_BUTTON_DPAD_DOWN,
		"pk_left": JOY_BUTTON_DPAD_LEFT, "pk_right": JOY_BUTTON_DPAD_RIGHT,
		"pk_ok": JOY_BUTTON_A, "pk_back": JOY_BUTTON_B, "pk_menu": JOY_BUTTON_X,
		"pk_alt": JOY_BUTTON_Y}
	for action in mapping:
		if not InputMap.has_action(action):
			InputMap.add_action(action)
			var event := InputEventJoypadButton.new()
			event.button_index = mapping[action]
			InputMap.action_add_event(action, event)
static func on_device_changed(_callback: Callable) -> void:
	pass
static func off_device_changed(_callback: Callable) -> void:
	pass
