#pragma once

#include "servers/rendering/dummy/rasterizer_dummy.h"

class Rasterizer3DS : public RasterizerDummy {
	class Scene;
	class Canvas;

	static RendererCompositor *create();

public:
	Rasterizer3DS();
	static void make_current();
};

namespace PicaFrame {
bool initialize();
void finalize();
void begin(const Color &p_clear);
void end();
void enable_canvas();
void advance_uv_probe();
bool start_probe_sequence();
bool step_probe_sequence();
void probe_log(const char *p_message);
}
