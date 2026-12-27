#include "pica_renderer.h"
#include "pica_scene.h"
#include "pica_uv_probe.h"

#include "core/io/resource_loader.h"
#include "scene/resources/texture.h"
#include "servers/rendering/rendering_server.h"
#include "servers/rendering/storage/render_scene_buffers.h"
#include "servers/rendering/dummy/rasterizer_scene_dummy.h"
#include "servers/rendering/dummy/storage/mesh_storage.h"
#include "servers/rendering/dummy/storage/texture_storage.h"
#include "servers/rendering/dummy/rasterizer_canvas_dummy.h"
#include <citro2d.h>
#include <cstdio>
#include <cstring>

namespace {
C3D_RenderTarget *top_display = nullptr;
const char *probe_log_path = "sdmc:/3ds/GodotUV47r4/test-results.log";
DVLB_s *vertex_shader = nullptr;
shaderProgram_s program;
bool frame_open = false;
bool scene_drawn = false;
bool canvas_mode = false;
bool canvas_ready = false;
bool canvas_reported = false;
uint64_t canvas_frame = 0;
constexpr int VERTEX_LIMIT = 1536;
enum class UVProbe { Off, Buffered, Textured };
UVProbe uv_probe = UVProbe::Off;
DVLB_s *uv_shader = nullptr;
shaderProgram_s uv_program;
struct UVVertex {
	float clip[4];
	float color[4];
	float uv[2];
};
UVVertex *uv_vertices = nullptr;
bool uv_submit_pending = false;
bool uv_frame_confirmed = false;
constexpr int SEQUENCE_FRAMES_PER_STAGE = 120;
int sequence_stage = -1;
int sequence_frames = 0;
int sequence_passed = 0;
unsigned canvas_probe_textures = 0;
bool solid_submitted = false;
const Color palette[] = { Color(0.30, 0.83, 0.67), Color(1.0, 0.62, 0.29), Color(0.45, 0.59, 0.90) };

struct CanvasTexture {
	C3D_Tex texture = {};
	Ref<Image> source;
	Tex3DS_SubTexture region = {};
	uint64_t last_frame = 0;
};
CanvasTexture canvas_textures[32];
CanvasTexture *uv_texture = nullptr;

unsigned aligned_side(unsigned p_size) {
	unsigned side = 8;
	while (side < p_size && side < 256) {
		side *= 2;
	}
	return side;
}

unsigned tile_bits(unsigned p_coordinate) {
	return (p_coordinate & 1) | ((p_coordinate & 2) << 1) | ((p_coordinate & 4) << 2);
}

CanvasTexture *get_canvas_texture(const Ref<Image> &p_image) {
	if (p_image.is_null() || p_image->is_empty()) {
		return nullptr;
	}
	CanvasTexture *slot = nullptr;
	for (CanvasTexture &entry : canvas_textures) {
		if (entry.source == p_image) {
			entry.last_frame = canvas_frame;
			return &entry;
		}
		if ((entry.source.is_null() || entry.last_frame != canvas_frame) && (!slot || entry.last_frame < slot->last_frame)) {
			slot = &entry;
		}
	}
	if (!slot) {
		return nullptr;
	}
	Ref<Image> image = p_image->duplicate();
	if (image->is_compressed() && image->decompress() != OK) {
		return nullptr;
	}
	image->clear_mipmaps();
	image->convert(Image::FORMAT_RGBA8);
	const unsigned width = aligned_side(image->get_width());
	const unsigned height = aligned_side(image->get_height());
	if (width != unsigned(image->get_width()) || height != unsigned(image->get_height())) {
		image->resize(width, height, Image::INTERPOLATE_NEAREST);
	}
	const Vector<uint8_t> rgba = image->get_data();
	if (uint64_t(rgba.size()) < uint64_t(width) * height * 4) {
		return nullptr;
	}
	if (slot->source.is_valid()) {
		C3D_TexDelete(&slot->texture);
		slot->source.unref();
		slot->last_frame = 0;
	}
	if (!C3D_TexInit(&slot->texture, width, height, GPU_RGBA8)) {
		return nullptr;
	}
	uint32_t *buffer = static_cast<uint32_t *>(slot->texture.data);
	const uint8_t *pixels = rgba.ptr();
	for (unsigned y = 0; y < height; y++) {
		for (unsigned x = 0; x < width; x++) {
			const unsigned tiled = (y & ~7u) * width + 8 * (x & ~7u) + tile_bits(x) + 2 * tile_bits(y);
			const uint8_t *p = pixels + 4 * (y * width + x);
			buffer[tiled] = (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
		}
	}
	C3D_TexSetFilter(&slot->texture, GPU_NEAREST, GPU_NEAREST);
	C3D_TexSetWrap(&slot->texture, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
	C3D_TexFlush(&slot->texture);
	slot->region.width = width;
	slot->region.height = height;
	slot->region.left = 0.0f;
	slot->region.top = 1.0f;
	slot->region.right = 1.0f;
	slot->region.bottom = 0.0f;
	slot->source = p_image;
	slot->last_frame = canvas_frame;
	return slot;
}

class SceneBuffers3DS : public RenderSceneBuffers {
public:
	void configure(const RenderSceneBuffersConfiguration *p_config) override {}
	void set_fsr_sharpness(float p_sharpness) override {}
	void set_texture_mipmap_bias(float p_bias) override {}
	void set_use_debanding(bool p_enabled) override {}
	void set_anisotropic_filtering_level(RSE::ViewportAnisotropicFiltering p_level) override {}
};

class Geometry3DS : public RasterizerSceneDummy::GeometryInstanceDummy {
public:
	RID mesh;
	Transform3D transform;
	AABB bounds;
	void set_transform(const Transform3D &p_transform, const AABB &p_aabb, const AABB &p_transformed_aabb) override {
		transform = p_transform;
		bounds = p_aabb;
	}
	Transform3D get_transform() override { return transform; }
	AABB get_aabb() override { return bounds; }
};

void draw_surface(const RenderingServerTypes::SurfaceData &p_surface, const Transform3D &p_model_view,
		const Projection &p_projection, const Color &p_color, int &r_remaining) {
	const int count = p_surface.vertex_count;
	const bool compressed = p_surface.format & RSE::ARRAY_FLAG_COMPRESS_ATTRIBUTES;
	const int position_stride = compressed ? sizeof(uint16_t) * 4 : sizeof(float) * 3;
	if (count <= 0 || p_surface.primitive != RSE::PRIMITIVE_TRIANGLES ||
			(p_surface.format & RSE::ARRAY_FLAG_USE_2D_VERTICES) ||
			p_surface.vertex_data.size() / position_stride < count) {
		return;
	}
	const bool indexed = p_surface.index_count > 0;
	const int index_stride = count > 65536 ? 4 : 2;
	if (indexed && p_surface.index_data.size() / index_stride < p_surface.index_count) {
		return;
	}
	const uint8_t *positions = p_surface.vertex_data.ptr();
	const uint8_t *indices = p_surface.index_data.ptr();
	PackedVector2Array uv;
	if (uv_probe != UVProbe::Off && (p_surface.format & RSE::ARRAY_FORMAT_TEX_UV)) {
		const Array arrays = RenderingServer::get_singleton()->mesh_create_arrays_from_surface_data(p_surface);
		if (arrays.size() == RSE::ARRAY_MAX) {
			uv = arrays[RSE::ARRAY_TEX_UV];
		}
	}
	const Vector2 *uv_read = uv.size() == count ? uv.ptr() : nullptr;
	const int used = MIN(uint32_t(r_remaining), indexed ? p_surface.index_count : uint32_t(count));
	for (int i = 0; i + 2 < used; i += 3) {
		Vector4 clip[3];
		Vector3 view_positions[3];
		Vector2 texcoords[3];
		bool valid = true;
		for (int vertex = 0; vertex < 3; vertex++) {
			uint32_t index = i + vertex;
			if (indexed) {
				index = 0;
				memcpy(&index, indices + (i + vertex) * index_stride, index_stride);
			}
			if (index >= uint32_t(count)) {
				valid = false;
				break;
			}
			const uint8_t *encoded = positions + index * position_stride;
			Vector3 position;
			if (compressed) {
				uint16_t xyz[3];
				memcpy(xyz, encoded, sizeof(xyz));
				constexpr float unit = 1.0f / 65535.0f;
				position = p_surface.aabb.position + p_surface.aabb.size * Vector3(xyz[0] * unit, xyz[1] * unit, xyz[2] * unit);
			} else {
				float xyz[3];
				memcpy(xyz, encoded, sizeof(xyz));
				position = Vector3(xyz[0], xyz[1], xyz[2]);
			}
			const Vector3 view = p_model_view.xform(position);
			view_positions[vertex] = view;
			clip[vertex] = p_projection.xform(Vector4(view.x, view.y, view.z, 1.0));
			if (uv_read) {
				texcoords[vertex] = uv_read[index];
			}
		}
		if (!valid) {
			continue;
		}
		const Vector3 normal = (view_positions[1] - view_positions[0]).cross(view_positions[2] - view_positions[0]).normalized();
		const float shade = 0.40f + 0.60f * Math::abs(normal.dot(Vector3(0.36, 0.48, 0.8)));
		for (int vertex = 0; vertex < 3; vertex++) {
			const Vector4 &v = clip[vertex];
			const float depth = (v.z - v.w) * 0.5f;
			const Color color = uv_probe == UVProbe::Textured && uv_read ? Color(shade, shade, shade) : p_color * shade;
			if (uv_probe == UVProbe::Off) {
				C3D_ImmSendAttrib(v.y, -v.x, depth, v.w);
				C3D_ImmSendAttrib(color.r, color.g, color.b, 1.0f);
			} else {
				uv_vertices[VERTEX_LIMIT - r_remaining + vertex] = {
					{ float(v.y), float(-v.x), depth, float(v.w) },
					{ color.r, color.g, color.b, 1.0f },
					{ float(texcoords[vertex].x), float(1.0f - texcoords[vertex].y) },
				};
			}
		}
		r_remaining -= 3;
	}

}
}

class Rasterizer3DS::Scene : public RasterizerSceneDummy {
	PagedAllocator<Geometry3DS> instances;
	bool reported_first_mesh = false;

public:
	RenderGeometryInstance *geometry_instance_create(RID p_base) override {
		Geometry3DS *instance = instances.alloc();
		instance->mesh = p_base;
		return instance;
	}
	void geometry_instance_free(RenderGeometryInstance *p_instance) override {
		instances.free(static_cast<Geometry3DS *>(p_instance));
	}
	Ref<RenderSceneBuffers> render_buffers_create() override {
		Ref<SceneBuffers3DS> buffers;
		buffers.instantiate();
		return buffers;
	}
	void render_scene(const Ref<RenderSceneBuffers> &p_render_buffers, const CameraData *p_camera_data, const CameraData *p_prev_camera_data, const PagedArray<RenderGeometryInstance *> &p_instances, const PagedArray<RID> &p_lights, const PagedArray<RID> &p_reflection_probes, const PagedArray<RID> &p_voxel_gi_instances, const PagedArray<RID> &p_decals, const PagedArray<RID> &p_lightmaps, const PagedArray<RID> &p_fog_volumes, RID p_environment, RID p_camera_attributes, RID p_compositor, RID p_shadow_atlas, RID p_occluder_debug_tex, RID p_reflection_atlas, RID p_reflection_probe, int p_reflection_probe_pass, float p_screen_mesh_lod_threshold, const RenderShadowData *p_render_shadows, int p_render_shadow_count, const RenderSDFGIData *p_render_sdfgi_regions, int p_render_sdfgi_region_count, float p_window_output_max_value, const RenderSDFGIUpdateData *p_sdfgi_update_data, RenderingServerTypes::RenderInfo *r_info) override {
		if (!frame_open || canvas_mode || scene_drawn || p_reflection_probe.is_valid() || p_instances.size() == 0) {
			return;
		}
		scene_drawn = true;
		int remaining = VERTEX_LIMIT;
		RendererDummy::MeshStorage *meshes = RendererDummy::MeshStorage::get_singleton();
		const Transform3D view = p_camera_data->main_transform.affine_inverse();
		if (uv_probe == UVProbe::Off) {
			C3D_ImmDrawBegin(GPU_TRIANGLES);
		}
		for (uint64_t i = 0; i < p_instances.size() && remaining >= 3; i++) {
			const auto *instance = static_cast<const Geometry3DS *>(p_instances[i]);
			if (!meshes->owns_mesh(instance->mesh)) {
				continue;
			}
			const Transform3D model_view = view * instance->transform;
			const int surface_count = meshes->mesh_get_surface_count(instance->mesh);
			for (int j = 0; j < surface_count && remaining >= 3; j++) {
				draw_surface(meshes->mesh_get_surface(instance->mesh, j), model_view, p_camera_data->main_projection, palette[j % 3], remaining);
			}
		}
		if (uv_probe == UVProbe::Off) {
			C3D_ImmDrawEnd();
		} else if (remaining != VERTEX_LIMIT) {
			const int submitted = VERTEX_LIMIT - remaining;
			GSPGPU_FlushDataCache(uv_vertices, submitted * sizeof(UVVertex));
			C3D_DrawArrays(GPU_TRIANGLES, 0, submitted);
			if (!uv_submit_pending && !uv_frame_confirmed) {
				printf("UV test: %d vertices queued\n", submitted);
				uv_submit_pending = true;
			}
		}
		if (remaining != VERTEX_LIMIT && !reported_first_mesh) {
			solid_submitted = true;
			printf("PICA200: submitted %d vertices\n", VERTEX_LIMIT - remaining);
			reported_first_mesh = true;
		}
	}
};

class Rasterizer3DS::Canvas : public RasterizerCanvasDummy {
public:
	void canvas_render_items(RID p_to_render_target, Item *p_item_list, const Color &p_modulate, Light *p_light_list, Light *p_directional_list, const Transform2D &p_canvas_transform, RSE::CanvasItemTextureFilter p_default_filter, RSE::CanvasItemTextureRepeat p_default_repeat, bool p_snap_2d_vertices_to_pixel, bool &r_sdf_used, RenderingServerTypes::RenderInfo *r_render_info) override {
		if (!frame_open || !canvas_mode || !canvas_ready) {
			return;
		}
		RendererDummy::TextureStorage *storage = RendererDummy::TextureStorage::get_singleton();
		for (Item *item = p_item_list; item; item = item->next) {
			for (Item::Command *command = item->commands; command; command = command->next) {
				if (command->type != Item::Command::TYPE_RECT) {
					continue;
				}
				const auto &rect = *static_cast<Item::CommandRect *>(command);
				const Rect2 box = item->final_transform.xform(rect.rect);
				if (box.size.x <= 0 || box.size.y <= 0) {
					continue;
				}
				const Color color = rect.modulate * item->final_modulate * p_modulate;
				const uint32_t tint_color = C2D_Color32(color.get_r8(), color.get_g8(), color.get_b8(), color.get_a8());
				if (storage->owns_texture(rect.texture)) {
					CanvasTexture *slot = get_canvas_texture(storage->texture_2d_get(rect.texture));
					if (!slot) {
						continue;
					}
					C2D_ImageTint tint;
					C2D_PlainImageTint(&tint, tint_color, 1.0f);
					C2D_DrawParams params = {};
					params.pos = { box.position.x, box.position.y, box.size.x, box.size.y };
					params.depth = 0.5f;
					Tex3DS_SubTexture region = slot->region;
					if (rect.flags & CANVAS_RECT_REGION) {
						const Vector2 size(slot->source->get_width(), slot->source->get_height());
						const Vector2 first = rect.source.position / size;
						const Vector2 last = rect.source.get_end() / size;
						region.left = first.x;
						region.right = last.x;
						region.top = 1.0f - first.y;
						region.bottom = 1.0f - last.y;
					}
					if (bool(rect.flags & CANVAS_RECT_FLIP_H) != (item->final_transform[0].x < 0)) {
						SWAP(region.left, region.right);
					}
					if (bool(rect.flags & CANVAS_RECT_FLIP_V) != (item->final_transform[1].y < 0)) {
						SWAP(region.top, region.bottom);
					}
					if (C2D_DrawImage({ &slot->texture, &region }, &params, &tint)) {
						if (slot->region.width == 64 && slot->region.height == 64) {
							canvas_probe_textures |= 1;
						} else if (slot->region.width == 8 && slot->region.height == 8) {
							canvas_probe_textures |= 2;
						}
						if (!canvas_reported) {
							printf("Canvas 2D: texture drawn\n");
							canvas_reported = true;
						}
					}
				} else if (!rect.texture.is_valid()) {
					C2D_DrawRectSolid(box.position.x, box.position.y, 0.5f, box.size.x, box.size.y, tint_color);
				}
			}
		}
	}
};

Rasterizer3DS::Rasterizer3DS() :
		RasterizerDummy(memnew(Canvas), memnew(Scene)) {}
RendererCompositor *Rasterizer3DS::create() { return memnew(Rasterizer3DS); }
void Rasterizer3DS::make_current() {
	_create_func = create;
	low_end = true;
}

bool PicaFrame::initialize() {
	if (!C3D_Init(C3D_DEFAULT_CMDBUF_SIZE)) {
		return false;
	}
	top_display = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
	vertex_shader = DVLB_ParseFile(reinterpret_cast<uint32_t *>(shader_builtin_pica_scene), sizeof(shader_builtin_pica_scene));
	if (!top_display || !vertex_shader || vertex_shader->numDVLE < 1) {
		finalize();
		return false;
	}
	shaderProgramInit(&program);
	shaderProgramSetVsh(&program, &vertex_shader->DVLE[0]);
	C3D_RenderTargetSetOutput(top_display, GFX_TOP, GFX_LEFT,
			GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8));
	return true;
}

void PicaFrame::finalize() {
	// Drain the command queue without waiting for new VBlanks during APT exit.
	probe_log("EXIT draining GPU queue");
	C3D_Fini();
	top_display = nullptr; // Citro3D owns and deletes its render targets.
	if (uv_vertices) {
		linearFree(uv_vertices);
		uv_vertices = nullptr;
	}
	if (uv_program.vertexShader) {
		shaderProgramFree(&uv_program);
		uv_program = {};
	}
	if (uv_shader) {
		DVLB_Free(uv_shader);
		uv_shader = nullptr;
	}
	uv_texture = nullptr;
	for (CanvasTexture &entry : canvas_textures) {
		if (entry.source.is_valid()) {
			C3D_TexDelete(&entry.texture);
			entry.source.unref();
		}
	}
	if (canvas_ready) {
		C2D_Fini();
		canvas_ready = false;
	}
	if (program.vertexShader) {
		shaderProgramFree(&program);
		program = {};
	}
	if (vertex_shader) {
		DVLB_Free(vertex_shader);
		vertex_shader = nullptr;
	}
	probe_log("EXIT GPU released");
}

bool PicaFrame::begin(const Color &p_clear) {
	if (!top_display || !C3D_FrameBegin(C3D_FRAME_SYNCDRAW)) {
		return false;
	}
	frame_open = true;
	if (sequence_stage >= 0) {
		sequence_frames++;
	}
	scene_drawn = false;
	if (uv_submit_pending) {
		printf("UV test: previous frame finished\n");
		uv_submit_pending = false;
		uv_frame_confirmed = true;
	}
	C3D_RenderTargetClear(top_display, C3D_CLEAR_ALL, p_clear.to_rgba32(), 0);
	if (canvas_mode) {
		canvas_frame++;
		C2D_Prepare();
		C2D_SetTintMode(C2D_TintMult);
		C2D_SceneBegin(top_display);
		return true;
	}
	C3D_FrameDrawOn(top_display);
	C3D_BindProgram(uv_probe == UVProbe::Off ? &program : &uv_program);
	C3D_DepthMap(true, -1, 0);
	C3D_DepthTest(true, GPU_GEQUAL, GPU_WRITE_ALL);
	C3D_CullFace(GPU_CULL_NONE);
	C3D_AttrInfo *attributes = C3D_GetAttrInfo();
	AttrInfo_Init(attributes);
	AttrInfo_AddLoader(attributes, 0, GPU_FLOAT, 4);
	AttrInfo_AddLoader(attributes, 1, GPU_FLOAT, 4);
	if (uv_probe != UVProbe::Off) {
		AttrInfo_AddLoader(attributes, 2, GPU_FLOAT, 2);
		C3D_BufInfo *buffers = C3D_GetBufInfo();
		BufInfo_Init(buffers);
		BufInfo_Add(buffers, uv_vertices, sizeof(UVVertex), 3, 0x210);
	}
	C3D_TexEnv *env = C3D_GetTexEnv(0);
	C3D_TexEnvInit(env);
	if (uv_probe == UVProbe::Textured) {
		C3D_TexBind(0, &uv_texture->texture);
		C3D_TexEnvSrc(env, C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
		C3D_TexEnvFunc(env, C3D_Both, GPU_MODULATE);
	} else {
		C3D_TexBind(0, nullptr);
		C3D_TexEnvSrc(env, C3D_Both, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
		C3D_TexEnvFunc(env, C3D_Both, GPU_REPLACE);
	}
	return true;
}

void PicaFrame::end() {
	if (frame_open) {
		C3D_FrameEnd(0);
		frame_open = false;
	}
}

void PicaFrame::enable_canvas() {
	if (canvas_mode || !top_display) {
		return;
	}
	C3D_FrameSync();
	canvas_ready = C2D_Init(1024);
	canvas_mode = canvas_ready;
	printf(canvas_ready ? "Canvas 2D: enabled\n" : "Canvas 2D: could not initialize\n");
}

void PicaFrame::advance_uv_probe() {
	if (canvas_mode || !top_display) {
		return;
	}
	C3D_FrameSync();
	if (uv_probe == UVProbe::Off) {
		if (!uv_vertices) {
			uv_vertices = static_cast<UVVertex *>(linearAlloc(VERTEX_LIMIT * sizeof(UVVertex)));
		}
		if (!uv_shader) {
			uv_shader = DVLB_ParseFile(reinterpret_cast<uint32_t *>(shader_builtin_pica_uv_probe), sizeof(shader_builtin_pica_uv_probe));
			if (uv_shader && uv_shader->numDVLE > 0) {
				shaderProgramInit(&uv_program);
				shaderProgramSetVsh(&uv_program, &uv_shader->DVLE[0]);
			}
		}
		if (!uv_vertices || !uv_program.vertexShader) {
			printf("UV test: buffer or shader unavailable\n");
			return;
		}
		uv_probe = UVProbe::Buffered;
		printf("UV test: buffered solid mode\n");
	} else if (uv_probe == UVProbe::Buffered) {
		Ref<Texture2D> source = ResourceLoader::load("res://png-test.ctex");
		uv_texture = source.is_valid() ? get_canvas_texture(source->get_image()) : nullptr;
		if (!uv_texture) {
			printf("UV test: texture upload failed\n");
			return;
		}
		uv_probe = UVProbe::Textured;
		printf("UV test: texture uploaded, enabling sampling\n");
	} else {
		uv_probe = UVProbe::Off;
		printf("UV test: original solid mode\n");
	}
	uv_submit_pending = false;
	uv_frame_confirmed = false;
}

namespace {
bool check_codec(const char *p_path, int p_side, int p_corner, const Color &p_expected) {
	Ref<Texture2D> texture = ResourceLoader::load(p_path);
	Ref<Image> image = texture.is_valid() ? texture->get_image() : Ref<Image>();
	return image.is_valid() && image->get_size() == Vector2i(p_side, p_side) &&
			image->get_pixel(2, 2).to_rgba32() == 0xEB5241FF &&
			image->get_pixel(p_corner, p_corner).to_rgba32() == p_expected.to_rgba32();
}

struct ProbeCase {
	const char *name;
	int frames;
	bool (*prepare)();
	bool (*verify)();
};

const ProbeCase probe_cases[] = {
	{ "PCK startup and solid meshes", SEQUENCE_FRAMES_PER_STAGE, nullptr, [] { return solid_submitted; } },
	{ "PNG CTEX size and pixels", 0, nullptr, [] { return check_codec("res://png-test.ctex", 64, 37, Color::hex(0x44D577FF)); } },
	{ "WebP CTEX size and pixels", 0, nullptr, [] { return check_codec("res://webp-test.ctex", 8, 6, Color::hex(0x379DE7FF)); } },
	{ "Buffered 3D submission", SEQUENCE_FRAMES_PER_STAGE, [] {
		PicaFrame::advance_uv_probe();
		return uv_probe == UVProbe::Buffered;
	}, [] { return uv_frame_confirmed; } },
	{ "Textured 3D submission", SEQUENCE_FRAMES_PER_STAGE, [] {
		if (uv_probe != UVProbe::Buffered) {
			return false;
		}
		PicaFrame::advance_uv_probe();
		return uv_probe == UVProbe::Textured;
	}, [] { return uv_frame_confirmed; } },
	{ "Canvas PNG and WebP submission", SEQUENCE_FRAMES_PER_STAGE, [] {
		PicaFrame::enable_canvas();
		return canvas_mode;
	}, [] { return canvas_probe_textures == 3; } },
};
constexpr int PROBE_COUNT = sizeof(probe_cases) / sizeof(probe_cases[0]);
bool probe_prepared = false;
}

const char *PicaFrame::probe_stage_name() {
    return sequence_stage >= 0 && sequence_stage < PROBE_COUNT ? probe_cases[sequence_stage].name : nullptr;
}

void PicaFrame::set_probe_log_path(const char *p_path) {
	probe_log_path = p_path;
}

void PicaFrame::probe_log(const char *p_message) {
	printf("%s\n", p_message);
	FILE *file = fopen(probe_log_path, "a");
	if (!file) {
		printf("Could not open test-results.log\n");
		return;
	}
	const bool written = fprintf(file, "%s\n", p_message) >= 0;
	if (fclose(file) != 0 || !written) {
		printf("Could not save test-results.log\n");
	}
}

bool PicaFrame::start_probe_sequence() {
	if (!top_display || canvas_mode || uv_probe != UVProbe::Off) {
		return false;
	}
	sequence_stage = 0;
	sequence_frames = 0;
	sequence_passed = 0;
	probe_prepared = false;
	probe_log("SUITE START (GPU submission; visual check on screen)");
	return true;
}

bool PicaFrame::step_probe_sequence() {
	char line[160];
	while (sequence_stage < PROBE_COUNT) {
		const ProbeCase &test = probe_cases[sequence_stage];
		bool setup_ok = true;
		if (!probe_prepared) {
			snprintf(line, sizeof(line), "START %s", test.name);
			probe_log(line);
			setup_ok = !test.prepare || test.prepare();
			probe_prepared = true;
			sequence_frames = 0;
		}
		if (setup_ok && sequence_frames < test.frames) {
			return false;
		}
		const bool passed = setup_ok && test.verify();
		sequence_passed += passed;
		snprintf(line, sizeof(line), "%s %s", passed ? "PASS" : setup_ok ? "FAIL" : "FAIL setup:", test.name);
		probe_log(line);
		sequence_stage++;
		probe_prepared = false;
	}
	snprintf(line, sizeof(line), "SUITE COMPLETE %d/%d; exit pending", sequence_passed, PROBE_COUNT);
	probe_log(line);
	return true;
}

