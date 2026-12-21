#pragma once

#include "servers/display/display_server_headless.h"
#include "../pica_renderer.h"

class DisplayServer3DS final : public DisplayServerHeadless {
	static Vector<String> rendering_drivers() {
		Vector<String> drivers;
		drivers.push_back("3ds");
		return drivers;
	}

	static DisplayServer *create(const String &p_driver, DisplayServerEnums::WindowMode p_mode,
			DisplayServerEnums::VSyncMode p_vsync, uint32_t p_flags, const Vector2i *p_position,
			const Vector2i &p_resolution, int p_screen, DisplayServerEnums::Context p_context,
			int64_t p_parent, Error &r_error) {
		if (p_driver != "3ds") {
			r_error = ERR_UNAVAILABLE;
			return nullptr;
		}
		Rasterizer3DS::make_current();
		r_error = OK;
		return memnew(DisplayServer3DS);
	}

public:
	String get_name() const override { return "3ds"; }
	int get_screen_count() const override { return 1; }
	Size2i screen_get_size(int p_screen) const override { return Size2i(400, 240); }
	Rect2i screen_get_usable_rect(int p_screen) const override { return Rect2i(0, 0, 400, 240); }
	Size2i window_get_size(DisplayServerEnums::WindowID p_window) const override { return Size2i(400, 240); }
	Size2i window_get_size_with_decorations(DisplayServerEnums::WindowID p_window) const override { return window_get_size(p_window); }
	DisplayServerEnums::WindowMode window_get_mode(DisplayServerEnums::WindowID p_window) const override { return DisplayServerEnums::WINDOW_MODE_FULLSCREEN; }
	bool window_can_draw(DisplayServerEnums::WindowID p_window) const override { return p_window == DisplayServerEnums::MAIN_WINDOW_ID; }
	bool can_any_window_draw() const override { return true; }

	static void register_3ds_driver() { register_create_function("3ds", create, rendering_drivers); }
};
