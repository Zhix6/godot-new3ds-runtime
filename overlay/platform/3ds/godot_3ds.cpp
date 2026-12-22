#include "main/main.h"
#include "core/io/file_access_pack.h"
#include "core/version.h"
#include "os_3ds.h"
#include "platform_config.h"
#include "servers/pica_renderer.h"
#include "servers/display/display_server.h"
#include <sys/resource.h>
#include <filesystem>
#include <cstdio>
#include <cstring>
#include <unistd.h>

int __stacksize__ = STACKSIZE * 8;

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

int main(int argc, char *argv[]) {
	const char *sd_pack = "sdmc:/3ds/GodotUV47r4/Game.pck";
	const char *pack = "romfs:/Game.pck";
	if (access(sd_pack, F_OK) == 0) {
		pack = sd_pack;
		char message[160];
		if (!check_pack(pack, message, sizeof(message))) {
			gfxInitDefault();
			consoleInit(GFX_BOTTOM, nullptr);
			printf("%s\nPress START to close.\n", message);
			wait_for_start();
			gfxExit();
			return EXIT_FAILURE;
		}
	}
	OS_3DS os;
	setlocale(LC_CTYPE, "");
	std::string without_filename = std::filesystem::path(argv[0]).remove_filename();
	chdir(without_filename.c_str());
	const char *path[] = { "--display-driver", "3ds",
		"--rendering-method", "3ds", "--rendering-driver", "3ds", "--audio-driver", "Dummy", "--render-thread", "safe" };
	Error err = Main::setup(argv[0], sizeof(path) / sizeof(path[0]), (char **)path, true, pack);
	if (err != OK) {
		printf("The error of setup was %i\n", err);
		if (err == ERR_HELP) { // Returned by --help and --version, so success.
			return 0;
		}
		printf("Pack: %s\nPress START to close.\n", pack);
		wait_for_start();
		return err;
	}
	printf("PCK loaded: %s\n", pack);
	if (Main::start() == EXIT_SUCCESS) {
		
		os.set_exit_code(EXIT_SUCCESS);
		os.run();
	}
	PicaFrame::probe_log("EXIT cleaning up Godot");
	Main::cleanup();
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
