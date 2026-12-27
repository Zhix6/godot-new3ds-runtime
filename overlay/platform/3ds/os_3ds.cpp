#include "platform_config.h"
#include "os_3ds.h"
#include "core/config/project_settings.h"
#include "core/input/input.h"
#include "core/io/ip.h"
#include "core/os/main_loop.h"
#include <main/main.h>
#include "servers/display/display_server.h"
#include "servers/display/display_server_headless.h"
#include "servers/rendering/rendering_server.h"
#include "filesystem/file_access_3ds.h"
#include "filesystem/dir_access_3ds.h"
#include "servers/display/display_server_3ds.h"
#include "servers/pica_renderer.h"
#include "frame_trace.h"
#include <time.h>
#include <malloc.h>

class IP3DSOffline final : public IP {
	static IP *create_offline() { return memnew(IP3DSOffline); }

public:
	static void make_default() { _create = create_offline; }
	void _resolve_hostname(List<IPAddress> &r_addresses, const String &p_hostname, Type p_type) const override {}
	void get_local_interfaces(HashMap<String, Interface_Info> *r_interfaces) const override {}
};

OS_3DS::OS_3DS(bool p_graphics_ready) : graphics_ready(p_graphics_ready) {}

void OS_3DS::initialize_core() {
    osSetSpeedupEnable(true);
    psInit();
    archiveMountSdmc();
    romfsInit();
	if (!graphics_ready) {
		gfxInitDefault();
		consoleInit(GFX_BOTTOM, NULL);
		graphics_ready = true;
	}

    ticks_start = svcGetSystemTick();
    FileAccess::make_default<FileAccess3DS>(FileAccess::ACCESS_RESOURCES);
	FileAccess::make_default<FileAccess3DS>(FileAccess::ACCESS_USERDATA);
	FileAccess::make_default<FileAccess3DS>(FileAccess::ACCESS_FILESYSTEM);

    DirAccess::make_default<DirAccess3DS>(DirAccess::ACCESS_RESOURCES);
	DirAccess::make_default<DirAccess3DS>(DirAccess::ACCESS_USERDATA);
	DirAccess::make_default<DirAccess3DS>(DirAccess::ACCESS_FILESYSTEM);

    DisplayServer3DS::register_3ds_driver();
    IP3DSOffline::make_default();
}   

void OS_3DS::finalize() {
    PicaFrame::probe_log("EXIT engine finalized; releasing platform services");
    psExit();
    romfsExit();
    archiveUnmountAll();
}

void OS_3DS::finalize_core() {

}

void OS_3DS::initialize() {
    main_loop = nullptr;
    initialize_core();
}

void OS_3DS::initialize_joypads() {
    Input::get_singleton()->joy_connection_changed(0, true, "Nintendo 3DS");
}

void OS_3DS::run(bool p_game_probe) {

    if (!main_loop)
    {
        return;
    }

    const bool gpu_initialized = PicaFrame::initialize();
    if (!gpu_initialized) {
        printf("Could not create the PICA200 render target.\n");
    }

    if (p_game_probe) {
        if (gpu_initialized) {
            PicaFrame::enable_canvas();
        }
        PicaFrame::probe_log(gpu_initialized ? "GAME GPU initialized; initializing main loop" : "GAME GPU failed; initializing main loop");
    }
    main_loop->initialize();
    PicaFrame::probe_log(p_game_probe ? "GAME main loop initialized" : "SESSION Godot 4.7.1 UV 3D r4");
    bool first_iteration = true;
    bool first_frame_submitted = false;
    bool first_frame_logged = false;
    uint32_t previous_buttons = 0;
    bool canvas_button_armed = false;
    bool uv_button_armed = false;
    bool sequence_button_armed = false;
    bool sequence_running = false;
    FrameTrace frame_trace;
    if (!p_game_probe) {
        printf("Y runs all graphics tests and exits.\n");
    }
    circlePosition previous_circle{};
    const struct {
        uint32_t mask;
        JoyButton button;
    } bindings[] = {
        { KEY_A, JoyButton::A }, { KEY_B, JoyButton::B },
        { KEY_X, JoyButton::X }, { KEY_Y, JoyButton::Y },
        { KEY_L, JoyButton::LEFT_SHOULDER }, { KEY_R, JoyButton::RIGHT_SHOULDER },
        { KEY_DUP, JoyButton::DPAD_UP }, { KEY_DDOWN, JoyButton::DPAD_DOWN },
        { KEY_DLEFT, JoyButton::DPAD_LEFT }, { KEY_DRIGHT, JoyButton::DPAD_RIGHT },
        { KEY_START, JoyButton::START }, { KEY_SELECT, JoyButton::BACK },
    };
    while (aptMainLoop())
    {
        hidScanInput();
        const uint32_t held = hidKeysHeld();
        constexpr uint32_t exit_keys = KEY_START | KEY_SELECT;
        if ((held & exit_keys) == exit_keys) {
            PicaFrame::probe_log("EXIT requested by START + SELECT");
            break;
        }
        const uint32_t pressed = hidKeysDown();
        if (!(held & KEY_Y)) {
            sequence_button_armed = true;
        }
        if (!p_game_probe && !sequence_running && sequence_button_armed && (pressed & KEY_Y)) {
            sequence_running = PicaFrame::start_probe_sequence();
            if (sequence_running) {
                frame_trace.start("sdmc:/3ds/GodotUV47r4/frame-times.csv");
            }
        }
        if (sequence_running && PicaFrame::step_probe_sequence()) {
            break;
        }
        if (!(held & KEY_A)) {
            canvas_button_armed = true;
        }
        if (!p_game_probe && !sequence_running && canvas_button_armed && (pressed & KEY_A)) {
            PicaFrame::enable_canvas();
        }
        if (!(held & KEY_X)) {
            uv_button_armed = true;
        }
        if (!p_game_probe && !sequence_running && uv_button_armed && (pressed & KEY_X)) {
            PicaFrame::advance_uv_probe();
        }
        Input *input = Input::get_singleton();
        for (const auto &binding : bindings) {
            if ((held ^ previous_buttons) & binding.mask) {
                input->joy_button(0, binding.button, (held & binding.mask) != 0);
            }
        }
        if ((held ^ previous_buttons) & KEY_ZL) {
            input->joy_axis(0, JoyAxis::TRIGGER_LEFT, (held & KEY_ZL) ? 1.0f : 0.0f);
        }
        if ((held ^ previous_buttons) & KEY_ZR) {
            input->joy_axis(0, JoyAxis::TRIGGER_RIGHT, (held & KEY_ZR) ? 1.0f : 0.0f);
        }
        previous_buttons = held;
        circlePosition circle;
        hidCircleRead(&circle);
        if (circle.dx != previous_circle.dx) {
            input->joy_axis(0, JoyAxis::LEFT_X, CLAMP(circle.dx / 156.0f, -1.0f, 1.0f));
        }
        if (circle.dy != previous_circle.dy) {
            input->joy_axis(0, JoyAxis::LEFT_Y, CLAMP(-circle.dy / 156.0f, -1.0f, 1.0f));
        }
        previous_circle = circle;
        DisplayServer::get_singleton()->process_events();
        const Color clear = GLOBAL_GET("rendering/environment/defaults/default_clear_color");
        const uint64_t frame_start = get_ticks_usec();
        const bool frame_started = PicaFrame::begin(clear);
        if (p_game_probe && frame_started && first_frame_submitted && !first_frame_logged) {
            char line[120];
            snprintf(line, sizeof(line), "GAME first GPU frame completed; heap used: %lu bytes",
                    static_cast<unsigned long>(mallinfo().uordblks));
            PicaFrame::probe_log(line);
            first_frame_logged = true;
        }
        if (p_game_probe && first_iteration) {
            PicaFrame::probe_log("GAME entering first engine iteration");
        }
        const bool quit = Main::iteration();
        PicaFrame::end();
        if (sequence_running) {
            frame_trace.record(PicaFrame::probe_stage_name(), frame_start, get_ticks_usec());
        }
        if (p_game_probe && first_iteration) {
            PicaFrame::probe_log("GAME first engine iteration returned");
            first_iteration = false;
        }
        first_frame_submitted |= frame_started;
        if (quit) {
            break;
        }
        gspWaitForVBlank();
    }
    
    PicaFrame::probe_log("EXIT loop ended; finalizing scene");
    main_loop->finalize();
    if (gpu_initialized) {
        PicaFrame::finalize();
    }
}


void OS_3DS::set_main_loop(MainLoop *p_main_loop){
    main_loop = p_main_loop;
}

MainLoop *OS_3DS::get_main_loop() const {
    return main_loop;
}

void OS_3DS::delete_main_loop() {
    if (main_loop)
    {
        memdelete(main_loop);
    }
    main_loop = nullptr;
}

uint64_t OS_3DS::get_static_memory_usage() const {
    return get_static_memory_peak_usage() - get_free_static_memory();
}
uint64_t OS_3DS::get_static_memory_peak_usage() const{
    return osGetMemRegionSize(MEMREGION_APPLICATION);
}
uint64_t OS_3DS::get_free_static_memory() const{
    return osGetMemRegionFree(MEMREGION_APPLICATION);
}

bool OS_3DS::_check_internal_feature_support(const String &p_feature) {
    return false;
}

Vector<String> OS_3DS::get_video_adapter_driver_info() const {
    if (RenderingServer::get_singleton()->get_rendering_device() == nullptr) {
		return Vector<String>();
	}
    Vector<String> vec = Vector<String>();
    vec.push_back(String("3ds"));
    return vec;
}

String OS_3DS::get_stdin_string(int64_t p_buffer_size) { return String(); }
PackedByteArray OS_3DS::get_stdin_buffer(int64_t p_buffer_size) { return PackedByteArray(); }

extern "C" int64_t mbedtls_ms_time() {
	const uint64_t ticks = svcGetSystemTick();
	return (ticks / SYSCLOCK_ARM11) * 1000 + (ticks % SYSCLOCK_ARM11) * 1000 / SYSCLOCK_ARM11;
}

// mbedTLS requests entropy after initialize_core has opened the PS service.
extern "C" int mbedtls_hardware_poll(void *, unsigned char *output, size_t length, size_t *written) {
	*written = 0;
	if (R_FAILED(PS_GenerateRandomBytes(output, length))) {
		return -1;
	}
	*written = length;
	return 0;
}

Error OS_3DS::get_entropy(uint8_t *r_buffer, int p_bytes) {
    Result result = PS_GenerateRandomBytes(r_buffer,p_bytes);
    ERR_FAIL_COND_V(R_FAILED(result),FAILED);
    return OK;
}

Error OS_3DS::execute(const String &p_path, const List<String> &p_arguments, String *r_pipe, int *r_exitcode, bool read_stderr, Mutex *p_pipe_mutex, bool p_open_console)
{
    return FAILED;
}

Error OS_3DS::create_process(const String &p_path, const List<String> &p_arguments, ProcessID *r_child_id, bool p_open_console)
{
    return FAILED;
}

Error OS_3DS::kill(const ProcessID &p_pid)
{
    return FAILED;
}

bool OS_3DS::is_process_running(const ProcessID &p_pid) const {
    return false;
}

bool OS_3DS::has_environment(const String &p_var) const {
    return false;
}

String OS_3DS::get_environment(const String &p_var) const {
    return "";
}

void OS_3DS::set_environment(const String &p_var, const String &p_value) const {

}

void OS_3DS::unset_environment(const String &p_var) const {

}

String OS_3DS::get_name() const {
    return "Nintendo 3DS";
}

String OS_3DS::get_distribution_name() const {
    return "Horizon";
}

String OS_3DS::get_version() const {
    char buffer[256];
    Result res = osGetSystemVersionDataString(NULL,NULL,buffer,256);
    if (R_FAILED(res))
    {
        return "";
    }
    return buffer;
}

OS::DateTime OS_3DS::get_datetime(bool p_utc) const {
    time_t t = time(nullptr);
	struct tm lt;
	if (p_utc) {
		gmtime_r(&t, &lt);
	} else {
		localtime_r(&t, &lt);
	}
	DateTime ret;
	ret.year = 1900 + lt.tm_year;
	// Index starting at 1 to match OS_Unix::get_date
	//   and Windows SYSTEMTIME and tm_mon follows the typical structure
	//   of 0-11, noted here: http://www.cplusplus.com/reference/ctime/tm/
	ret.month = (Month)(lt.tm_mon + 1);
	ret.day = lt.tm_mday;
	ret.weekday = (Weekday)lt.tm_wday;
	ret.hour = lt.tm_hour;
	ret.minute = lt.tm_min;
	ret.second = lt.tm_sec;
	ret.dst = lt.tm_isdst;
	return ret;
}

OS::TimeZoneInfo OS_3DS::get_time_zone_info() const {
    time_t t = time(nullptr);
	struct tm lt;
	localtime_r(&t, &lt);
	char name[16];
	strftime(name, 16, "%Z", &lt);
	name[15] = 0;
	TimeZoneInfo ret;
	ret.name = name;
	char bias_buf[16];
	strftime(bias_buf, 16, "%z", &lt);
	int bias;
	bias_buf[15] = 0;
	sscanf(bias_buf, "%d", &bias);
	// convert from ISO 8601 (1 minute=1, 1 hour=100) to minutes
	int hour = (int)bias / 100;
	int minutes = bias % 100;
	if (bias < 0) {
		ret.bias = hour * 60 - minutes;
	} else {
		ret.bias = hour * 60 + minutes;
	}
	return ret;
}

void OS_3DS::delay_usec(uint32_t p_usec) const {
    svcSleepThread(1000ULL * p_usec);
}
#define TICKS_PER_SEC 268123480ULL
#define TICKS_PER_USEC 268
uint64_t OS_3DS::get_ticks_usec() const{
   uint64_t ticks =  (svcGetSystemTick() - ticks_start) / TICKS_PER_USEC;
   return ticks;
}
