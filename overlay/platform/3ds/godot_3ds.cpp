#include "main/main.h"
#include "core/io/file_access_pack.h"
#include "core/version.h"
#include "os_3ds.h"
#include "platform_config.h"
#include "servers/pica_renderer.h"
#include "servers/display/display_server.h"
#include <sys/resource.h>
#include <filesystem>
#include <malloc.h>
#include <atomic>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <unistd.h>

// PCRE2 can exhaust 32 KiB while compiling a regex on the main thread.
u32 __stacksize__ = 1024 * 1024;
extern "C" int pue_update(bool at_start);

// libctru gives the remaining budget to the application heap. Keep a
// separate linear heap for Citro3D commands, textures, and vertex buffers.
u32 __ctru_linear_heap_size = 8 * 1024 * 1024;

// One emergency block for a fragmented application heap. Never touch
// allocations owned by Citro3D and leave at least 3 MiB for graphics.
static std::atomic<void *> overflow_block{ nullptr };
static size_t overflow_size = 0;

void *pue_try_overflow(size_t bytes) {
	constexpr size_t reserve = 3 * 1024 * 1024;
	if (bytes < 256 * 1024 || bytes > reserve || overflow_block.load() ||
			linearSpaceFree() < reserve + bytes + 128) {
		return nullptr;
	}
	void *block = linearAlloc(bytes);
	if (!block) {
		return nullptr;
	}
	void *empty = nullptr;
	if (!overflow_block.compare_exchange_strong(empty, block)) {
		linearFree(block);
		return nullptr;
	}
	overflow_size = bytes;
	return block;
}

bool pue_release_overflow(void *block) {
	if (!block || block != overflow_block.load()) {
		return false;
	}
	linearFree(block);
	overflow_block.store(nullptr);
	return true;
}

void *pue_resize_unpadded(void *block, size_t bytes) {
	if (block != overflow_block.load()) {
		return realloc(block, bytes);
	}
	if (!bytes) {
		pue_release_overflow(block);
		return nullptr;
	}
	if (bytes <= overflow_size) {
		return block;
	}
	void *replacement = malloc(bytes);
	if (replacement) {
		memcpy(replacement, block, overflow_size);
		pue_release_overflow(block);
	}
	return replacement;
}

static void log_heap_budget() {
	char message[144];
	snprintf(message, sizeof(message), "GAME heap application=%lu linear=%lu linear_free=%lu",
			static_cast<unsigned long>(envGetHeapSize()),
			static_cast<unsigned long>(envGetLinearHeapSize()),
			static_cast<unsigned long>(linearSpaceFree()));
	PicaFrame::probe_log(message);
}

static void log_main_stack() {
	MemInfo memory{};
	PageInfo page{};
	char message[144];
	const u32 address = reinterpret_cast<uintptr_t>(&memory);
	const Result result = svcQueryMemory(&memory, &page, address);
	if (R_SUCCEEDED(result)) {
		snprintf(message, sizeof(message), "GAME main stack requested=%lu mapped=%lu local=%08lx",
				static_cast<unsigned long>(__stacksize__), static_cast<unsigned long>(memory.size),
				static_cast<unsigned long>(address));
	} else {
		snprintf(message, sizeof(message), "GAME main stack query failed (%08lx)",
				static_cast<unsigned long>(static_cast<u32>(result)));
	}
	PicaFrame::probe_log(message);
}

// Probe only the unencrypted outer header. Godot still validates and loads the pack.
static bool check_pack(const char *path, char *message, size_t capacity) {
	FILE *file = fopen(path, "rb");
	if (!file) {
		snprintf(message, capacity, "Could not open %s", path);
		return false;
	}
	unsigned char header[20];
	const size_t count = fread(header, 1, sizeof(header), file);
	fclose(file);
	if (count != sizeof(header) || memcmp(header, "GDPC", 4) != 0) {
		snprintf(message, capacity, "Invalid PCK header at %s", path);
		return false;
	}
	auto read_u32 = [&header](size_t offset) {
		return uint32_t(header[offset]) | (uint32_t(header[offset + 1]) << 8) |
				(uint32_t(header[offset + 2]) << 16) | (uint32_t(header[offset + 3]) << 24);
	};
	const unsigned format = read_u32(4);
	const unsigned major = read_u32(8);
	const unsigned minor = read_u32(12);
	const unsigned patch = read_u32(16);
	if (format < PACK_FORMAT_VERSION_V2 || format > PACK_FORMAT_VERSION_V4) {
		snprintf(message, capacity, "PCK format %u, Godot %u.%u.%u\nRuntime supports PCK formats 2-4.", format, major, minor, patch);
		return false;
	}
	if (major > GODOT_VERSION_MAJOR || (major == GODOT_VERSION_MAJOR && minor > GODOT_VERSION_MINOR)) {
		snprintf(message, capacity, "PCK format %u, Godot %u.%u.%u\nThis runtime is built on Godot %d.%d.", format, major, minor, patch, GODOT_VERSION_MAJOR, GODOT_VERSION_MINOR);
		return false;
	}
	return true;
}

static void wait_for_start() {
	while (aptMainLoop()) {
		hidScanInput();
		if (hidKeysDown() & KEY_START) {
			break;
		}
		gspWaitForVBlank();
	}
}

// Keep enough space for libctru and a short log even on an exhausted heap.
static bool game_diagnostics = false;
static void *emergency_space = nullptr;
static uint64_t boot_tick = 0;
static unsigned script_checkpoint_count = 0;
static bool trace_startup_scripts = false;

bool pue_3ds_game_boot() {
	return game_diagnostics;
}
static unsigned boot_error_count = 0;

static void log_boot_error(void *, const char *function, const char *file, int line,
		const char *error, const char *message, bool, ErrorHandlerType type) {
	if (type == ERR_HANDLER_WARNING || boot_error_count >= 128) {
		return;
	}
	++boot_error_count;
	FILE *log = fopen("sdmc:/3ds/GodotPUE47/boot-errors.log", "a");
	if (log) {
		fprintf(log, "%.120s:%d %.96s | %.360s\n", file, line, function,
				message && *message ? message : error);
		fclose(log);
	}
}

static ErrorHandlerList boot_errors;

void pue_3ds_checkpoint(const char *p_stage, const String &p_path) {
	if (!game_diagnostics) {
		return;
	}
	const struct mallinfo heap = mallinfo();
	char line[216];
	snprintf(line, sizeof(line), "BOOT +%llu ms used=%lu arena=%lu %s %.110s",
			static_cast<unsigned long long>(osGetTime() - boot_tick),
			static_cast<unsigned long>(heap.uordblks), static_cast<unsigned long>(heap.arena),
			p_stage, p_path.utf8().get_data());
	PicaFrame::probe_log(line);
}

void pue_3ds_script_checkpoint(const char *p_stage, const String &p_path) {
	if (!trace_startup_scripts) {
		return;
	}
	// Sampling avoids opening the SD log several times per script.
	++script_checkpoint_count;
	if (script_checkpoint_count % 32 == 0 || mallinfo().uordblks > 76 * 1024 * 1024) {
		pue_3ds_checkpoint(p_stage, p_path);
	}
}

void pue_3ds_out_of_memory(size_t p_bytes, void *p_caller) {
	if (!game_diagnostics) {
		return;
	}
	static bool reporting = false;
	if (__atomic_exchange_n(&reporting, true, __ATOMIC_ACQ_REL)) {
		_Exit(EXIT_FAILURE);
	}
	free(emergency_space);
	const struct mallinfo heap = mallinfo();
	char line[160];
	snprintf(line, sizeof(line), "OOM requested=%lu caller=%p used=%lu arena=%lu linear_free=%lu overflow=%lu",
			static_cast<unsigned long>(p_bytes), p_caller,
			static_cast<unsigned long>(heap.uordblks), static_cast<unsigned long>(heap.arena),
			static_cast<unsigned long>(linearSpaceFree()), overflow_block.load() ? static_cast<unsigned long>(overflow_size) : 0UL);
	PicaFrame::probe_log(line);
	puts("Memoria insuficiente. START para sair.");
	wait_for_start();
	gfxExit();
	// Do not run destructors on a partially constructed Godot instance.
	_Exit(EXIT_FAILURE);
}

int main(int argc, char *argv[]) {
	// Direct 3DSX loaders may omit argv entirely. Identify the packaged
	// application independently of the launcher's command line.
	const char *launch_path = argc > 0 && argv && argv[0] ? argv[0] : "";
	bool game_probe = std::filesystem::path(launch_path).stem() == "GodotPUE47";
	bool menu_test = false;
	if (R_SUCCEEDED(romfsInit())) {
		menu_test = access("romfs:/menu.flag", F_OK) == 0;
		game_probe = game_probe || menu_test || access("romfs:/pue.flag", F_OK) == 0;
		romfsExit();
	}
	if (game_probe) {
		launch_path = "sdmc:/3ds/GodotPUE47/GodotPUE47.3dsx";
	} else if (!*launch_path) {
		launch_path = "sdmc:/3ds/GodotUV47r4/GodotUV47r4.3dsx";
	}
	const std::filesystem::path executable(launch_path);
	const char *sd_pack = game_probe ? "sdmc:/3ds/GodotPUE47/Game.pck" : "sdmc:/3ds/GodotUV47r4/Game.pck";
	if (menu_test) {
		sd_pack = "sdmc:/3ds/GodotPUE47/Menu.pck";
	}
	if (game_probe) {
		gfxInitDefault();
		consoleInit(GFX_BOTTOM, nullptr);
		PicaFrame::set_probe_log_path("sdmc:/3ds/GodotPUE47/boot-results.log");
		PicaFrame::probe_log("SESSION PUE 4.7.1 deferred CTEX + AnimatedTexture");
		boot_tick = osGetTime();
		if (menu_test) {
			PicaFrame::probe_log("TEST isolated menu; empty slots; updater off");
		}
		const bool offline_test = access("sdmc:/3ds/GodotPUE47/skip-update.flag", F_OK) == 0;
		if (offline_test) {
			PicaFrame::probe_log("TEST local package; updater skipped by skip-update.flag");
		}
		const int update = (menu_test || offline_test) ? 1 : pue_update(true);
		PicaFrame::probe_log(update == 0 ? "UPDATE current" : update == 1 ? "UPDATE skipped" : "UPDATE offline or failed");
		log_main_stack();
		log_heap_budget();
		emergency_space = malloc(64 * 1024);
		game_diagnostics = true;
		FILE *error_log = fopen("sdmc:/3ds/GodotPUE47/boot-errors.log", "w");
		if (error_log) {
			fclose(error_log);
		}
		boot_errors.errfunc = log_boot_error;
		add_error_handler(&boot_errors);
		pue_3ds_checkpoint("updater finished", String());
	}
	const char *pack = "romfs:/Game.pck";
	if (game_probe || access(sd_pack, F_OK) == 0) {
		pack = sd_pack;
		char message[160];
		if (!check_pack(pack, message, sizeof(message))) {
			if (!game_probe) {
				gfxInitDefault();
				consoleInit(GFX_BOTTOM, nullptr);
			}
			if (game_probe) {
				PicaFrame::probe_log(message);
			}
			printf("%s\nPress START to close.\n", message);
			wait_for_start();
			gfxExit();
			return EXIT_FAILURE;
		}
	}
	OS_3DS os(game_probe);
	setlocale(LC_CTYPE, "");
	std::string without_filename = executable.parent_path();
	chdir(without_filename.c_str());
	const char *path[] = { "--display-driver", "3ds",
		"--rendering-method", "3ds", "--rendering-driver", "3ds", "--audio-driver", "Dummy", "--render-thread", "safe" };
	if (game_probe) {
		PicaFrame::probe_log("GAME header accepted; entering Godot setup");
	}
	Error err = Main::setup(launch_path, sizeof(path) / sizeof(path[0]), (char **)path, true, pack);
	if (err != OK) {
		if (game_probe) {
			char message[96];
			snprintf(message, sizeof(message), "GAME Godot setup failed, code %d", int(err));
			PicaFrame::probe_log(message);
		}
		printf("The error of setup was %i\n", err);
		if (err == ERR_HELP) { // Returned by --help and --version, so success.
			return 0;
		}
		printf("Pack: %s\nPress START to close.\n", pack);
		wait_for_start();
		return err;
	}
	printf("PCK loaded: %s\n", pack);
	if (game_probe) {
		PicaFrame::probe_log("GAME package mounted; entering Main::start");
		pue_3ds_checkpoint("mounted", String());
		trace_startup_scripts = true;
	}
	if (Main::start() == EXIT_SUCCESS) {
		trace_startup_scripts = false;
		if (game_probe) {
			PicaFrame::probe_log("GAME Main::start returned successfully");
		}
		os.set_exit_code(EXIT_SUCCESS);
		os.run(game_probe);
	} else if (game_probe) {
		PicaFrame::probe_log("GAME Main::start failed");
		os.set_exit_code(EXIT_FAILURE);
	}
	PicaFrame::probe_log("EXIT cleaning up Godot");
	Main::cleanup();
	if (game_probe) {
		remove_error_handler(&boot_errors);
	}
	game_diagnostics = false;
	free(emergency_space);
	printf("Exit code : %d\n", os.get_exit_code());
	gfxExit();
	return os.get_exit_code();
}

extern "C" {
uint32_t htonl(uint32_t hostlong) {
	return __builtin_bswap32(hostlong);
}

uint16_t htons(uint16_t hostshort) {
	return __builtin_bswap16(hostshort);
}

uint32_t ntohl(uint32_t netlong) {
	return __builtin_bswap32(netlong);
}

uint16_t ntohs(uint16_t netshort) {
	return __builtin_bswap16(netshort);
}
}
