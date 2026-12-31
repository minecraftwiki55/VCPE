#include "vcpe_api.h"
#include "vcpe_audio_codec.h"
#include "vcpe_gl_ui.h"
#include "vcpe_lan_server.h"
#include "vcpe_ws_tunnel.h"

#include <alphabedrock/elf_hooks.h>
#include <rnnoise.h>

#include <arpa/inet.h>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdarg>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <deque>
#include <dlfcn.h>
#include <elf.h>
#include <errno.h>
#include <fcntl.h>
#include <fstream>
#include <functional>
#include <map>
#include <mutex>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <sstream>
#include <string>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <vector>

#if defined(__ANDROID__)
#include <android/log.h>
#include <jni.h>
#endif

namespace {

constexpr int kMaxRoomPlayers = 6;
constexpr uint16_t kDefaultPort = 24454;
constexpr uint16_t kDefaultDiscoveryPort = 24455;
constexpr uint32_t kAudioSampleRate = 16000;
constexpr uint16_t kAudioChannels = 1;
constexpr size_t kFrameSamples = 320;
constexpr size_t kFrameBytes = kFrameSamples * sizeof(int16_t);
constexpr size_t kAvatarRgbaBytes = 32 * 32 * 4;

// Verified GameActivity struct layout on ARM64 & x86_64 libminecraftpe.so 1.26.51
constexpr size_t kGameActivityMotionEventSize = 0x6E0;
constexpr size_t kGameActivityPointerAxesSize = 0xD0;
constexpr size_t kGameActivityKeyEventSize = 0x40;

struct ABAndroidInputBuffer {
    uint8_t* motionEvents;
    uint64_t motionEventsCount;
    uint64_t motionEventsBufferSize;
    uint8_t* keyEvents;
    uint64_t keyEventsCount;
    uint64_t keyEventsBufferSize;
};

using SwapInputBuffersFn = ABAndroidInputBuffer* (*)(void* android_app);
using ClearEventsFn = void (*)(ABAndroidInputBuffer* buf);
using SwappySwapFn = bool (*)(void* dpy, void* surface);
using EglSwapBuffersFn = unsigned int (*)(void* dpy, void* surface);
using EglQuerySurfaceFn = unsigned int (*)(void* dpy, void* surface, int attr, int* val);
using XalGetGamertagFn = int32_t (*)(void* user, int component, size_t size, char* gamertag, size_t* used);
using XalGetGamerPicResFn = int32_t (*)(void* async, size_t buffer_size, void* buffer, size_t* used);
using XalUserResFn = int32_t (*)(void* async, void** new_user);
#if defined(__ANDROID__) && defined(__aarch64__)
using NativeSetIntegrityStrFn = void (*)(JNIEnv* env, jobject thiz, jstring str);
using XalCreateGlobalStateFn = int32_t (*)(const void* args, void* queue);
using XalExceptionToResultFn = int32_t (*)(const void* ex, const char* func, const char* file, uint32_t line);
using XalSetHandlersFn = int32_t (*)(void* queue, const void* handlers);
using XblInitFn = int32_t (*)(const void* args);
using XalCleanupAsyncFn = int32_t (*)(void* async);
using HCTraceCallbackFn = void (*)(const char* areaName, int32_t level, uint64_t threadId, uint64_t timestamp, const char* message);
using HCTraceSetClientCallbackFn = void (*)(HCTraceCallbackFn cb);
using HCSettingsSetTraceLevelFn = int32_t (*)(int32_t level);
#endif

alphabedrock::InlineHook g_swappy_swap_hook;
alphabedrock::InlineHook g_swap_input_hook;
alphabedrock::InlineHook g_xal_tag_hook;
alphabedrock::InlineHook g_xal_pic_hook;
#if defined(__ANDROID__) && defined(__aarch64__)
alphabedrock::InlineHook g_xal_silent_res_hook;
alphabedrock::InlineHook g_xal_ui_res_hook;
alphabedrock::InlineHook g_xal_create_state_hook;
alphabedrock::InlineHook g_xal_exc_hook;
alphabedrock::InlineHook g_xal_storage_handlers_hook;
alphabedrock::InlineHook g_xal_remote_handlers_hook;
alphabedrock::InlineHook g_xbl_init_hook;
alphabedrock::InlineHook g_xal_cleanup_hook;
alphabedrock::InlineHook g_integrity_err_hook;
NativeSetIntegrityStrFn g_orig_set_integrity_token = nullptr;
std::atomic<bool> g_hc_trace_attached{false};
std::atomic<bool> g_hooks_traced{false};
#endif
std::mutex g_auth_trace_mu;
std::string g_auth_trace_path;
std::string g_last_traced_gt;
ClearEventsFn g_clear_motion_events = nullptr;
ClearEventsFn g_clear_key_events = nullptr;
EglQuerySurfaceFn g_egl_query_surface = nullptr;
EglSwapBuffersFn* g_egl_got_slot = nullptr;
EglSwapBuffersFn g_orig_egl_swap_buffers = nullptr;

thread_local bool t_in_vcpe_swap = false;

vcpe_ui::VcpeGlUi g_ui;
vcpe::LanVoiceServer g_lan_server;
vcpe::WsTunnelBridge g_ws_tunnel;

std::mutex g_tunnel_state_mu;
bool g_tunnel_host_live = false;
bool g_tunnel_host_starting = false;
std::string g_tunnel_host_url;
bool g_tunnel_host_private = false;
std::string g_tunnel_host_code;
bool g_tunnel_guest_live = false;
std::string g_tunnel_guest_label;
int g_tunnel_guest_port = 0;
std::string g_tunnel_guest_status;

std::atomic<bool> g_host_joined_own_tunnel{false};
std::atomic<int> g_host_tunnel_port{0};
std::atomic<bool> g_auto_stop_in_progress{false};

struct LocalTunnelEntry {
    std::string name;
    std::string slug;
    int count = 0;
    int max_players = 6;
    std::chrono::steady_clock::time_point last_seen;
};
std::vector<vcpe_ui::UiPublicTunnel> g_global_public_tunnels;
std::vector<LocalTunnelEntry> g_local_public_tunnels;

#if defined(__ANDROID__)
JavaVM* g_jvm = nullptr;
jclass g_bridge_cls = nullptr;
jmethodID g_decode_mid = nullptr;
jmethodID g_join_tun_mid = nullptr;
jmethodID g_leave_tun_mid = nullptr;
jmethodID g_scan_tun_mid = nullptr;
jmethodID g_start_host_tun_mid = nullptr;
jmethodID g_stop_host_tun_mid = nullptr;
std::mutex g_jni_mu;
#endif

struct VoiceConfig {
    std::string server_ip = "127.0.0.1";
    uint16_t server_port = kDefaultPort;
    std::string username = "Player";
    bool mic_muted = false;
    bool deafened = false;
    bool noise_suppression = true;
    std::string config_dir = "/tmp";
    std::string config_path = "/tmp/vcpe_voice.cfg";
    std::string servers_path = "/tmp/vcpe_servers.cfg";
    std::string avatar_cache_path = "/tmp/vcpe_gamerpic.rgba";
};

struct SavedServer {
    std::string name;
    std::string ip;
    uint16_t port = kDefaultPort;
};

struct LanServerEntry {
    std::string name;
    std::string ip;
    uint16_t port = kDefaultPort;
    int count = 0;
    int max_players = kMaxRoomPlayers;
    std::chrono::steady_clock::time_point last_seen;
};

std::mutex g_state_mutex;
std::mutex g_lan_mutex;
std::mutex g_saved_mutex;
std::mutex g_avatar_mutex;
std::mutex g_sock_send_mutex;
std::mutex g_session_mutex;
std::mutex g_audio_in_mutex;
std::mutex g_audio_out_mutex;
std::mutex g_async_mutex;
std::condition_variable g_async_cv;
std::deque<std::function<void()>> g_async_queue;
std::mutex g_init_mutex;

VoiceConfig g_config;
std::string g_assigned_name = "Offline";
std::string g_game_username = "Player";
bool g_got_xal_name = false;
std::vector<std::string> g_roster;
std::vector<LanServerEntry> g_lan_servers;
std::vector<SavedServer> g_saved_servers;
std::string g_status_line = "Disconnected";
std::string g_audio_backend_status = "Idle";

vcpe_ui::UiAvatar g_local_avatar;
std::string g_local_avatar_hex;
std::map<std::string, vcpe_ui::UiAvatar> g_peer_avatars;
std::atomic<uint32_t> g_avatar_ver_seq{1};

std::atomic<bool> g_initialized{false};
std::atomic<int> g_connected{0};
std::atomic<int> g_connecting{0};
std::atomic<int> g_room_full{0};
std::atomic<int> g_member_count{0};
std::atomic<int> g_mic_muted{0};
std::atomic<int> g_deafened{0};
std::atomic<int> g_loopback{0};
std::atomic<int> g_noise_suppression{1};
std::atomic<uint16_t> g_discovery_port{kDefaultDiscoveryPort};
std::atomic<int> g_viewport_w{0};
std::atomic<int> g_viewport_h{0};
std::atomic<int> g_view_w{0};
std::atomic<int> g_view_h{0};

std::atomic<float> g_local_rms{0.0f};
std::atomic<float> g_remote_rms{0.0f};
std::atomic<uint64_t> g_tx_packets{0};
std::atomic<uint64_t> g_rx_packets{0};
std::atomic<int> g_udp_fd{-1};
std::atomic<uint32_t> g_ssrc{0x56435045u};

std::atomic<bool> g_net_stop{false};
std::atomic<bool> g_mic_stop{false};
std::atomic<bool> g_spk_stop{false};
std::atomic<bool> g_lan_stop{false};
std::atomic<bool> g_lan_scan_now{false};
std::atomic<bool> g_async_stop{false};
std::atomic<bool> g_hook_stop{false};

vcpe_audio::VoiceJitterBuffer g_jitter_buf;
int16_t g_out_upsample_prev = 0;

std::thread g_net_worker;
std::thread g_mic_worker;
std::thread g_spk_worker;
std::thread g_lan_worker;
std::thread g_async_worker;
std::thread g_hook_worker;

void api_stop_tunnel_bridge(void);
void enqueue_async(std::function<void()> fn);
#if defined(__ANDROID__)
void call_java_tunnel_void(jmethodID mid);
#endif

void log_msg(const char* msg) {
#if defined(__ANDROID__)
    __android_log_print(ANDROID_LOG_INFO, "VCPE", "%s", msg ? msg : "");
#else
    (void)msg;
#endif
}

struct ThreadCleanupGuard {
    ~ThreadCleanupGuard() {
        g_ws_tunnel.stop();
        g_lan_server.stop();
        g_hook_stop.store(true);
        g_async_stop.store(true);
        g_async_cv.notify_all();
        g_lan_stop.store(true);
        g_net_stop.store(true);
        g_spk_stop.store(true);
        g_mic_stop.store(true);
        if (g_hook_worker.joinable()) g_hook_worker.join();
        if (g_async_worker.joinable()) g_async_worker.join();
        if (g_lan_worker.joinable()) g_lan_worker.join();
        if (g_net_worker.joinable()) g_net_worker.join();
        if (g_spk_worker.joinable()) g_spk_worker.join();
        if (g_mic_worker.joinable()) g_mic_worker.join();
    }
};
ThreadCleanupGuard g_thread_guard;

bool is_real_android_runtime() { return ::access("/system/build.prop", F_OK) == 0; }
bool audio_io_disabled_by_env() {
    const char* v = std::getenv("VCPE_DISABLE_AUDIO_IO");
    if (v && v[0] == '1') return true;
    const char* v2 = std::getenv("AB_VOICE_DISABLE_AUDIO_IO");
    return v2 && v2[0] == '1';
}
bool ui_hooks_disabled_by_env() {
    const char* v = std::getenv("VCPE_DISABLE_UI");
    if (v && v[0] == '1') return true;
    const char* v2 = std::getenv("AB_VOICE_DISABLE_UI");
    return v2 && v2[0] == '1';
}

std::string trim_copy(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

std::string sanitize_name(const std::string& raw, const std::string& fallback = "Player") {
    std::string out;
    for (unsigned char c : raw) {
        if (c < 32 || c == 127 || c == '|' || c == ',' || c == '\r' || c == '\n') continue;
        out.push_back(static_cast<char>(c));
    }
    out = trim_copy(out);
    if (out.empty()) out = fallback;
    if (out.size() > 24) out.resize(24);
    out = trim_copy(out);
    return out.empty() ? fallback : out;
}

std::vector<std::string> split_delim(const std::string& s, char d) {
    std::vector<std::string> parts;
    size_t start = 0;
    while (start <= s.size()) {
        size_t pos = s.find(d, start);
        if (pos == std::string::npos) { parts.push_back(s.substr(start)); break; }
        parts.push_back(s.substr(start, pos - start));
        start = pos + 1;
    }
    return parts;
}

std::string json_escape(const std::string& raw) {
    std::string out;
    out.reserve(raw.size() + 8);
    for (unsigned char c : raw) {
        if (c == '"') out += "\\\"";
        else if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else if (c >= 0x20) out.push_back(static_cast<char>(c));
    }
    return out;
}

// --- Avatar RGB565 Hex Encoding/Decoding (for compact single-UDP-packet relay) ---

std::string rgba32_to_rgb565_16_hex(const uint8_t* rgba32) {
    static const char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(1024);
    for (int y = 0; y < 16; ++y) {
        for (int x = 0; x < 16; ++x) {
            int sy = y * 2, sx = x * 2;
            uint32_t r = 0, g = 0, b = 0;
            for (int dy = 0; dy < 2; ++dy) {
                for (int dx = 0; dx < 2; ++dx) {
                    size_t i = (static_cast<size_t>(sy + dy) * 32 + static_cast<size_t>(sx + dx)) * 4;
                    r += rgba32[i + 0];
                    g += rgba32[i + 1];
                    b += rgba32[i + 2];
                }
            }
            r >>= 2; g >>= 2; b >>= 2;
            uint16_t p = static_cast<uint16_t>(((r & 0xF8u) << 8) | ((g & 0xFCu) << 3) | (b >> 3));
            out.push_back(kHex[(p >> 12) & 0xFu]);
            out.push_back(kHex[(p >> 8) & 0xFu]);
            out.push_back(kHex[(p >> 4) & 0xFu]);
            out.push_back(kHex[p & 0xFu]);
        }
    }
    return out;
}

bool hex_val(char c, uint8_t& out) {
    if (c >= '0' && c <= '9') { out = static_cast<uint8_t>(c - '0'); return true; }
    if (c >= 'a' && c <= 'f') { out = static_cast<uint8_t>(10 + (c - 'a')); return true; }
    if (c >= 'A' && c <= 'F') { out = static_cast<uint8_t>(10 + (c - 'A')); return true; }
    return false;
}

bool rgb565_16_hex_to_rgba32(const std::string& hex, std::vector<uint8_t>& out_rgba) {
    if (hex.size() != 1024) return false;
    out_rgba.assign(kAvatarRgbaBytes, 255);
    for (int y = 0; y < 16; ++y) {
        for (int x = 0; x < 16; ++x) {
            size_t hi = static_cast<size_t>(y * 16 + x) * 4;
            uint8_t h0, h1, h2, h3;
            if (!hex_val(hex[hi], h0) || !hex_val(hex[hi + 1], h1) ||
                !hex_val(hex[hi + 2], h2) || !hex_val(hex[hi + 3], h3)) {
                return false;
            }
            uint16_t p = static_cast<uint16_t>((h0 << 12) | (h1 << 8) | (h2 << 4) | h3);
            uint8_t r = static_cast<uint8_t>(((p >> 11) & 0x1Fu) * 255 / 31);
            uint8_t g = static_cast<uint8_t>(((p >> 5) & 0x3Fu) * 255 / 63);
            uint8_t b = static_cast<uint8_t>((p & 0x1Fu) * 255 / 31);
            for (int dy = 0; dy < 2; ++dy) {
                for (int dx = 0; dx < 2; ++dx) {
                    size_t oi = (static_cast<size_t>(y * 2 + dy) * 32 + static_cast<size_t>(x * 2 + dx)) * 4;
                    out_rgba[oi + 0] = r;
                    out_rgba[oi + 1] = g;
                    out_rgba[oi + 2] = b;
                    out_rgba[oi + 3] = 255;
                }
            }
        }
    }
    return true;
}

std::string detect_local_lan_ip() {
    int fd = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return "127.0.0.1";
    sockaddr_in dst{};
    dst.sin_family = AF_INET;
    dst.sin_port = htons(53);
    (void)::inet_pton(AF_INET, "8.8.8.8", &dst.sin_addr);
    std::string ip = "127.0.0.1";
    if (::connect(fd, reinterpret_cast<const sockaddr*>(&dst), sizeof(dst)) == 0) {
        sockaddr_in local{};
        socklen_t len = sizeof(local);
        if (::getsockname(fd, reinterpret_cast<sockaddr*>(&local), &len) == 0) {
            char buf[INET_ADDRSTRLEN] = {0};
            if (::inet_ntop(AF_INET, &local.sin_addr, buf, sizeof(buf))) ip = buf;
        }
    }
    ::close(fd);
    return ip;
}

float compute_rms(const int16_t* samples, size_t n) {
    if (!samples || n == 0) return 0.0f;
    double acc = 0.0;
    for (size_t i = 0; i < n; ++i) {
        double v = static_cast<double>(samples[i]) / 32768.0;
        acc += v * v;
    }
    return static_cast<float>(std::sqrt(acc / static_cast<double>(n)));
}

// --- Self-contained VcpeNetAPI ---

int vcpe_udp_open(uint16_t bind_port, int /*recv_timeout_ms*/) {
    int fd = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return -1;
    int reuse = 1;
    (void)::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    int flags = ::fcntl(fd, F_GETFL, 0);
    if (flags >= 0) (void)::fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(bind_port);
    if (::bind(fd, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) != 0) {
        ::close(fd);
        return -1;
    }
    return fd;
}

int64_t vcpe_udp_send_to(int fd, const char* host_ip, uint16_t port, const void* data, size_t len) {
    if (fd < 0 || !host_ip || !data || len == 0) return -1;
    sockaddr_in dst{};
    dst.sin_family = AF_INET;
    dst.sin_port = htons(port);
    if (::inet_pton(AF_INET, host_ip, &dst.sin_addr) != 1) {
        addrinfo hints{};
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_DGRAM;
        addrinfo* res = nullptr;
        if (::getaddrinfo(host_ip, nullptr, &hints, &res) != 0 || !res) return -1;
        dst.sin_addr = reinterpret_cast<sockaddr_in*>(res->ai_addr)->sin_addr;
        ::freeaddrinfo(res);
    }
    return static_cast<int64_t>(::sendto(fd, data, len, 0, reinterpret_cast<const sockaddr*>(&dst), sizeof(dst)));
}

int64_t vcpe_udp_recv_from(int fd, void* out_buf, size_t max_len, char* out_ip, size_t out_ip_cap, uint16_t* out_port) {
    if (fd < 0 || !out_buf || max_len == 0) return -1;
    pollfd pfd{fd, POLLIN, 0};
    int rc = ::poll(&pfd, 1, 100);
    if (rc <= 0 || (pfd.revents & POLLIN) == 0) return 0;
    sockaddr_in src{};
    socklen_t slen = sizeof(src);
    ssize_t n = ::recvfrom(fd, out_buf, max_len, 0, reinterpret_cast<sockaddr*>(&src), &slen);
    if (n <= 0) return 0;
    if (out_ip && out_ip_cap > 0) (void)::inet_ntop(AF_INET, &src.sin_addr, out_ip, static_cast<socklen_t>(out_ip_cap));
    if (out_port) *out_port = ntohs(src.sin_port);
    return static_cast<int64_t>(n);
}

void vcpe_udp_close(int fd) { if (fd >= 0) ::close(fd); }

const VcpeNetAPI kNetApi = { &vcpe_udp_open, &vcpe_udp_send_to, &vcpe_udp_recv_from, &vcpe_udp_close };

// --- Self-contained VcpeAudioAPI (AAudio on real Android, PulseAudio/PipeWire on Linux) ---

using AAudioStream = struct AAudioStream;
using AAudioStreamBuilder = struct AAudioStreamBuilder;

struct AAudioDyn {
    void* lib = nullptr;
    int32_t (*create_builder)(AAudioStreamBuilder**) = nullptr;
    void (*set_direction)(AAudioStreamBuilder*, int32_t) = nullptr;
    void (*set_sample_rate)(AAudioStreamBuilder*, int32_t) = nullptr;
    void (*set_channel_count)(AAudioStreamBuilder*, int32_t) = nullptr;
    void (*set_format)(AAudioStreamBuilder*, int32_t) = nullptr;
    void (*set_sharing_mode)(AAudioStreamBuilder*, int32_t) = nullptr;
    void (*set_performance_mode)(AAudioStreamBuilder*, int32_t) = nullptr;
    void (*set_usage)(AAudioStreamBuilder*, int32_t) = nullptr;
    void (*set_input_preset)(AAudioStreamBuilder*, int32_t) = nullptr;
    int32_t (*open_stream)(AAudioStreamBuilder*, AAudioStream**) = nullptr;
    int32_t (*delete_builder)(AAudioStreamBuilder*) = nullptr;
    int32_t (*request_start)(AAudioStream*) = nullptr;
    int32_t (*request_stop)(AAudioStream*) = nullptr;
    int32_t (*close_stream)(AAudioStream*) = nullptr;
    int32_t (*read)(AAudioStream*, void*, int32_t, int64_t) = nullptr;
    int32_t (*write)(AAudioStream*, const void*, int32_t, int64_t) = nullptr;
    int32_t (*get_state)(AAudioStream*) = nullptr;
    int32_t (*set_buffer_size)(AAudioStream*, int32_t) = nullptr;
    int32_t (*get_frames_per_burst)(AAudioStream*) = nullptr;
    AAudioStream* in_stream = nullptr;
    AAudioStream* out_stream = nullptr;
    int32_t in_rate = 16000;
    int32_t out_rate = 16000;
    bool initialized = false;

    bool is_stream_dead(AAudioStream* s) const {
        if (!s) return true;
        return get_state && get_state(s) >= 11;  // CLOSING=11, CLOSED=12, DISCONNECTED=13
    }

    bool ensure_loaded() {
        if (initialized) return lib != nullptr;
        initialized = true;
        if (!is_real_android_runtime() || audio_io_disabled_by_env()) return false;
        lib = ::dlopen("libaaudio.so", RTLD_LAZY);
        if (!lib) return false;
        create_builder = reinterpret_cast<decltype(create_builder)>(::dlsym(lib, "AAudio_createStreamBuilder"));
        set_direction = reinterpret_cast<decltype(set_direction)>(::dlsym(lib, "AAudioStreamBuilder_setDirection"));
        set_sample_rate = reinterpret_cast<decltype(set_sample_rate)>(::dlsym(lib, "AAudioStreamBuilder_setSampleRate"));
        set_channel_count = reinterpret_cast<decltype(set_channel_count)>(::dlsym(lib, "AAudioStreamBuilder_setChannelCount"));
        set_format = reinterpret_cast<decltype(set_format)>(::dlsym(lib, "AAudioStreamBuilder_setFormat"));
        set_sharing_mode = reinterpret_cast<decltype(set_sharing_mode)>(::dlsym(lib, "AAudioStreamBuilder_setSharingMode"));
        set_performance_mode = reinterpret_cast<decltype(set_performance_mode)>(::dlsym(lib, "AAudioStreamBuilder_setPerformanceMode"));
        set_usage = reinterpret_cast<decltype(set_usage)>(::dlsym(lib, "AAudioStreamBuilder_setUsage"));
        set_input_preset = reinterpret_cast<decltype(set_input_preset)>(::dlsym(lib, "AAudioStreamBuilder_setInputPreset"));
        open_stream = reinterpret_cast<decltype(open_stream)>(::dlsym(lib, "AAudioStreamBuilder_openStream"));
        delete_builder = reinterpret_cast<decltype(delete_builder)>(::dlsym(lib, "AAudioStreamBuilder_delete"));
        request_start = reinterpret_cast<decltype(request_start)>(::dlsym(lib, "AAudioStream_requestStart"));
        request_stop = reinterpret_cast<decltype(request_stop)>(::dlsym(lib, "AAudioStream_requestStop"));
        close_stream = reinterpret_cast<decltype(close_stream)>(::dlsym(lib, "AAudioStream_close"));
        read = reinterpret_cast<decltype(read)>(::dlsym(lib, "AAudioStream_read"));
        write = reinterpret_cast<decltype(write)>(::dlsym(lib, "AAudioStream_write"));
        get_state = reinterpret_cast<decltype(get_state)>(::dlsym(lib, "AAudioStream_getState"));
        set_buffer_size = reinterpret_cast<decltype(set_buffer_size)>(::dlsym(lib, "AAudioStream_setBufferSizeInFrames"));
        get_frames_per_burst = reinterpret_cast<decltype(get_frames_per_burst)>(::dlsym(lib, "AAudioStream_getFramesPerBurst"));
        if (!create_builder || !set_direction || !set_sample_rate || !set_channel_count ||
            !set_format || !open_stream || !delete_builder || !request_start ||
            !request_stop || !close_stream || !read || !write) {
            ::dlclose(lib);
            lib = nullptr;
            return false;
        }
        return true;
    }

    AAudioStream* try_open_stream(bool is_input, int32_t rate, int32_t perf_mode, bool voice_profile) {
        AAudioStreamBuilder* b = nullptr;
        if (create_builder(&b) != 0 || !b) return nullptr;
        set_direction(b, is_input ? 1 : 0);
        set_sample_rate(b, rate);
        set_channel_count(b, static_cast<int32_t>(kAudioChannels));
        set_format(b, 1);  // AAUDIO_FORMAT_PCM_I16
        if (set_sharing_mode) set_sharing_mode(b, 1);  // AAUDIO_SHARING_MODE_SHARED
        if (set_performance_mode) set_performance_mode(b, perf_mode);
        if (voice_profile) {
            if (!is_input && set_usage) set_usage(b, 2);  // USAGE_VOICE_COMMUNICATION
            if (is_input && set_input_preset) set_input_preset(b, 7);  // INPUT_PRESET_VOICE_COMMUNICATION
        }
        AAudioStream* s = nullptr;
        int32_t rc = open_stream(b, &s);
        delete_builder(b);
        if (rc != 0 || !s) return nullptr;
        if (!is_input && get_frames_per_burst && set_buffer_size) {
            int32_t burst = get_frames_per_burst(s);
            if (burst > 0) (void)set_buffer_size(s, burst * 2);
        }
        if (request_start(s) != 0) { close_stream(s); return nullptr; }
        return s;
    }

    AAudioStream* open_pcm16(bool is_input) {
        if (!ensure_loaded()) return nullptr;
        // Prefer native 48kHz (bypasses Android AudioFlinger software resampler = saves 20-40ms
        // and feeds RNNoise at its exact native rate!). Fall back to 16kHz on strict OEM HALs.
        const int32_t rates[2] = {48000, 16000};
        for (int32_t rate : rates) {
            AAudioStream* s = try_open_stream(is_input, rate, 12, true);
            if (!s) s = try_open_stream(is_input, rate, 10, false);
            if (s) {
                if (is_input) in_rate = rate;
                else out_rate = rate;
                return s;
            }
        }
        return nullptr;
    }

    void close_one(AAudioStream*& s) {
        if (s) {
            if (request_stop) (void)request_stop(s);
            if (close_stream) (void)close_stream(s);
            s = nullptr;
        }
    }
};

struct PipeProc {
    pid_t pid = -1;
    int fd = -1;
    void close_proc() {
        if (fd >= 0) { ::close(fd); fd = -1; }
        if (pid > 0) { ::kill(pid, SIGTERM); int st = 0; ::waitpid(pid, &st, 0); pid = -1; }
    }
};

AAudioDyn g_aaudio;
PipeProc g_linux_in, g_linux_out;

bool spawn_linux_audio(bool capture, PipeProc& proc) {
    proc.close_proc();
    if (is_real_android_runtime() || audio_io_disabled_by_env()) return false;
    const char* exe = capture ? "/usr/bin/parec" : "/usr/bin/pacat";
    if (::access(exe, X_OK) != 0) {
        exe = capture ? "/usr/bin/pw-record" : "/usr/bin/pw-play";
        if (::access(exe, X_OK) != 0) return false;
    }
    int pfd[2] = {-1, -1};
    if (::pipe(pfd) != 0) return false;
    pid_t pid = ::fork();
    if (pid < 0) { ::close(pfd[0]); ::close(pfd[1]); return false; }
    if (pid == 0) {
        ::dup2(capture ? pfd[1] : pfd[0], capture ? STDOUT_FILENO : STDIN_FILENO);
        int dn = ::open("/dev/null", O_RDWR);
        if (dn >= 0) {
            ::dup2(dn, capture ? STDIN_FILENO : STDOUT_FILENO);
            ::dup2(dn, STDERR_FILENO);
            if (dn > 2) ::close(dn);
        }
        if (pfd[0] > 2) ::close(pfd[0]);
        if (pfd[1] > 2) ::close(pfd[1]);
        if (std::strstr(exe, "pw-")) {
            const char* a[] = {exe, "--rate=16000", "--channels=1", "--format=s16", "-", nullptr};
            ::execv(exe, const_cast<char* const*>(a));
        } else if (capture) {
            const char* a[] = {exe, "--format=s16le", "--rate=16000", "--channels=1", "--latency-msec=20", nullptr};
            ::execv(exe, const_cast<char* const*>(a));
        } else {
            const char* a[] = {exe, "--playback", "--format=s16le", "--rate=16000", "--channels=1", "--latency-msec=20", nullptr};
            ::execv(exe, const_cast<char* const*>(a));
        }
        ::_exit(127);
    }
    if (capture) { ::close(pfd[1]); proc.fd = pfd[0]; }
    else { ::close(pfd[0]); proc.fd = pfd[1]; }
    proc.pid = pid;
    return true;
}

int vcpe_audio_open_input(void) {
    if (audio_io_disabled_by_env()) return -1;
    std::lock_guard<std::mutex> lock(g_audio_in_mutex);
    if (is_real_android_runtime()) {
        if (g_aaudio.in_stream && g_aaudio.is_stream_dead(g_aaudio.in_stream)) {
            g_aaudio.close_one(g_aaudio.in_stream);
        }
        if (!g_aaudio.in_stream) g_aaudio.in_stream = g_aaudio.open_pcm16(true);
        return g_aaudio.in_stream ? 0 : -1;
    }
    return (g_linux_in.fd >= 0 || spawn_linux_audio(true, g_linux_in)) ? 0 : -1;
}

int vcpe_audio_open_output(void) {
    if (audio_io_disabled_by_env()) return -1;
    if (is_real_android_runtime()) {
        if (g_aaudio.out_stream && g_aaudio.is_stream_dead(g_aaudio.out_stream)) {
            g_aaudio.close_one(g_aaudio.out_stream);
        }
        if (!g_aaudio.out_stream) g_aaudio.out_stream = g_aaudio.open_pcm16(false);
        return g_aaudio.out_stream ? 0 : -1;
    }
    return (g_linux_out.fd >= 0 || spawn_linux_audio(false, g_linux_out)) ? 0 : -1;
}

int vcpe_audio_read_pcm16(int16_t* out, size_t max_n) {
    if (!out || max_n == 0 || audio_io_disabled_by_env()) return 0;
    std::lock_guard<std::mutex> lock(g_audio_in_mutex);
    if (is_real_android_runtime()) {
        if (!g_aaudio.in_stream || !g_aaudio.read || g_aaudio.is_stream_dead(g_aaudio.in_stream)) {
            g_aaudio.close_one(g_aaudio.in_stream);
            return -1;
        }
        int32_t f = g_aaudio.read(g_aaudio.in_stream, out, static_cast<int32_t>(max_n), 40000000LL);
        if (f < 0) {
            g_aaudio.close_one(g_aaudio.in_stream);
            log_msg("AAudio input disconnected/error, will reopen");
            return -1;
        }
        return f;
    }
    if (g_linux_in.fd < 0) return 0;
    size_t want = max_n * sizeof(int16_t), got = 0;
    auto* dst = reinterpret_cast<uint8_t*>(out);
    while (got < want && !g_mic_stop.load()) {
        ssize_t n = ::read(g_linux_in.fd, dst + got, want - got);
        if (n > 0) got += static_cast<size_t>(n);
        else if (n < 0 && errno == EINTR) continue;
        else { g_linux_in.close_proc(); return 0; }
    }
    return static_cast<int>(got / sizeof(int16_t));
}

int vcpe_audio_write_pcm16(const int16_t* samples, size_t n) {
    if (!samples || n == 0 || audio_io_disabled_by_env()) return 0;
    std::lock_guard<std::mutex> lock(g_audio_out_mutex);
    if (is_real_android_runtime()) {
        if (g_aaudio.out_stream && g_aaudio.is_stream_dead(g_aaudio.out_stream)) {
            g_aaudio.close_one(g_aaudio.out_stream);
        }
        if (!g_aaudio.out_stream) g_aaudio.out_stream = g_aaudio.open_pcm16(false);
        if (!g_aaudio.out_stream || !g_aaudio.write) return 0;
        int32_t w = g_aaudio.write(g_aaudio.out_stream, samples, static_cast<int32_t>(n), 5000000LL);
        if (w < 0) {
            g_aaudio.close_one(g_aaudio.out_stream);
            g_aaudio.out_stream = g_aaudio.open_pcm16(false);
            if (g_aaudio.out_stream && g_aaudio.write) {
                w = g_aaudio.write(g_aaudio.out_stream, samples, static_cast<int32_t>(n), 5000000LL);
            }
        }
        return w > 0 ? w : 0;
    }
    if (vcpe_audio_open_output() != 0) return 0;
    if (g_linux_out.fd < 0) return 0;
    const auto* p = reinterpret_cast<const uint8_t*>(samples);
    size_t left = n * sizeof(int16_t);
    while (left > 0) {
        ssize_t w = ::write(g_linux_out.fd, p, left);
        if (w > 0) { p += w; left -= static_cast<size_t>(w); }
        else if (w < 0 && errno == EINTR) continue;
        else { g_linux_out.close_proc(); return 0; }
    }
    return static_cast<int>(n);
}

void vcpe_audio_close_all(void) {
    std::scoped_lock lock(g_audio_in_mutex, g_audio_out_mutex);
    if (is_real_android_runtime()) {
        g_aaudio.close_one(g_aaudio.out_stream);
        g_aaudio.close_one(g_aaudio.in_stream);
    } else {
        g_linux_out.close_proc();
        g_linux_in.close_proc();
    }
}

void stop_speaker_only() {
    std::lock_guard<std::mutex> lock(g_audio_out_mutex);
    g_out_upsample_prev = 0;
    if (is_real_android_runtime()) g_aaudio.close_one(g_aaudio.out_stream);
    else g_linux_out.close_proc();
}

int vcpe_audio_read_in_pcm16(int16_t* out, size_t max_n, int* out_rate) {
    if (!out || max_n == 0 || audio_io_disabled_by_env()) return 0;
    if (is_real_android_runtime()) {
        std::lock_guard<std::mutex> lock(g_audio_in_mutex);
        if (!g_aaudio.in_stream || !g_aaudio.read || g_aaudio.is_stream_dead(g_aaudio.in_stream)) {
            g_aaudio.close_one(g_aaudio.in_stream);
            return -1;
        }
        int32_t want = (g_aaudio.in_rate == 48000) ? static_cast<int32_t>(std::min<size_t>(max_n, vcpe_audio::kFrameSamples48k))
                                                   : static_cast<int32_t>(std::min<size_t>(max_n, vcpe_audio::kFrameSamples16k));
        if (out_rate) *out_rate = g_aaudio.in_rate;
        int32_t f = g_aaudio.read(g_aaudio.in_stream, out, want, 40000000LL);
        if (f < 0) {
            g_aaudio.close_one(g_aaudio.in_stream);
            log_msg("AAudio input disconnected/error, will reopen");
            return -1;
        }
        return f;
    }
    if (out_rate) *out_rate = 16000;
    return vcpe_audio_read_pcm16(out, std::min<size_t>(max_n, vcpe_audio::kFrameSamples16k));
}

int vcpe_audio_write_out_16k(const int16_t* samples16k, size_t n16k) {
    if (!samples16k || n16k == 0 || audio_io_disabled_by_env()) return 0;
    if (is_real_android_runtime()) {
        int32_t rate = 16000;
        {
            std::lock_guard<std::mutex> lock(g_audio_out_mutex);
            if (g_aaudio.out_stream && g_aaudio.is_stream_dead(g_aaudio.out_stream)) {
                g_aaudio.close_one(g_aaudio.out_stream);
            }
            if (!g_aaudio.out_stream) g_aaudio.out_stream = g_aaudio.open_pcm16(false);
            if (!g_aaudio.out_stream || !g_aaudio.write) return 0;
            rate = g_aaudio.out_rate;
        }
        if (rate == 48000 && n16k <= vcpe_audio::kFrameSamples16k) {
            int16_t pcm48k[vcpe_audio::kFrameSamples48k];
            {
                std::lock_guard<std::mutex> lock(g_audio_out_mutex);
                vcpe_audio::upsample_16k_to_48k(samples16k, pcm48k, n16k, g_out_upsample_prev);
            }
            return vcpe_audio_write_pcm16(pcm48k, n16k * 3);
        }
    }
    return vcpe_audio_write_pcm16(samples16k, n16k);
}

const VcpeAudioAPI kAudioApi = {
    []() -> int { return is_real_android_runtime() ? 1 : 0; },
    &vcpe_audio_open_input,
    &vcpe_audio_open_output,
    &vcpe_audio_read_pcm16,
    &vcpe_audio_write_pcm16,
    &vcpe_audio_close_all,
    []() -> float { return g_local_rms.load(); },
    []() -> float { return g_remote_rms.load(); },
};

// --- Persistence: Config, Server List, Cached Xbox Gamerpic & Minecraft options.txt ---

void save_config(const VoiceConfig& cfg) {
    std::ofstream out(cfg.config_path, std::ios::trunc);
    if (out.is_open()) {
        out << "server_ip=" << cfg.server_ip << "\n"
            << "server_port=" << cfg.server_port << "\n"
            << "username=" << cfg.username << "\n"
            << "mic_muted=" << (cfg.mic_muted ? 1 : 0) << "\n"
            << "deafened=" << (cfg.deafened ? 1 : 0) << "\n"
            << "noise_suppression=" << (cfg.noise_suppression ? 1 : 0) << "\n";
    }
}

void save_servers_locked(const std::string& path) {
    std::ofstream out(path, std::ios::trunc);
    if (!out.is_open()) return;
    for (const auto& s : g_saved_servers) {
        out << s.name << "|" << s.ip << "|" << s.port << "\n";
    }
}

void load_servers(const std::string& path) {
    std::lock_guard<std::mutex> lock(g_saved_mutex);
    g_saved_servers.clear();
    std::ifstream in(path);
    std::string line;
    while (in.is_open() && std::getline(in, line)) {
        auto f = split_delim(trim_copy(line), '|');
        if (f.size() < 3) continue;
        long p = std::strtol(f[2].c_str(), nullptr, 10);
        if (p <= 0 || p > 65535) continue;
        g_saved_servers.push_back(SavedServer{sanitize_name(f[0], "Voice Server"), trim_copy(f[1]), static_cast<uint16_t>(p)});
    }
}

void load_cached_avatar(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) return;
    std::vector<uint8_t> buf(kAvatarRgbaBytes);
    in.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(kAvatarRgbaBytes));
    if (in.gcount() == static_cast<std::streamsize>(kAvatarRgbaBytes)) {
        std::lock_guard<std::mutex> lock(g_avatar_mutex);
        g_local_avatar.rgba32 = std::move(buf);
        g_local_avatar.valid = true;
        g_local_avatar.version = g_avatar_ver_seq.fetch_add(1);
        g_local_avatar_hex = rgba32_to_rgb565_16_hex(g_local_avatar.rgba32.data());
    }
}

std::string read_mp_username_from_options(const char* ext_dir) {
    std::vector<std::string> candidates;
    if (const char* env_opt = std::getenv("VCPE_OPTIONS_PATH")) {
        if (env_opt[0] != '\0') candidates.emplace_back(env_opt);
    }
    if (ext_dir && ext_dir[0] != '\0') {
        candidates.emplace_back(std::string(ext_dir) + "/games/com.mojang/minecraftpe/options.txt");
    }
    candidates.emplace_back("/sdcard/Android/data/com.vcpe.app/files/games/com.mojang/minecraftpe/options.txt");
    candidates.emplace_back("/sdcard/Android/data/com.mojang.minecraftpe/files/games/com.mojang/minecraftpe/options.txt");
    candidates.emplace_back("/sdcard/games/com.mojang/minecraftpe/options.txt");

    for (const auto& p : candidates) {
        std::ifstream in(p);
        if (!in.is_open()) continue;
        std::string line;
        while (std::getline(in, line)) {
            if (line.rfind("mp_username:", 0) == 0) {
                std::string val = sanitize_name(line.substr(12), "");
                if (!val.empty()) return val;
            }
        }
    }
    return "";
}

VoiceConfig load_config(const char* config_dir, const char* ext_dir) {
    VoiceConfig cfg;
    if (config_dir && config_dir[0] != '\0') cfg.config_dir = config_dir;
    if (const char* env_cfg = std::getenv("VCPE_CONFIG_PATH")) {
        if (env_cfg[0] != '\0') cfg.config_path = env_cfg;
    } else {
        cfg.config_path = cfg.config_dir + "/vcpe_voice.cfg";
    }
    cfg.servers_path = cfg.config_dir + "/vcpe_servers.cfg";
    cfg.avatar_cache_path = cfg.config_dir + "/vcpe_gamerpic.rgba";

    std::ifstream in(cfg.config_path);
    std::string line;
    while (in.is_open() && std::getline(in, line)) {
        std::string t = trim_copy(line);
        if (t.empty() || t[0] == '#') continue;
        size_t eq = t.find('=');
        if (eq == std::string::npos) continue;
        std::string k = trim_copy(t.substr(0, eq)), v = trim_copy(t.substr(eq + 1));
        if (k == "server_ip" && !v.empty()) cfg.server_ip = v;
        else if (k == "server_port") {
            long p = std::strtol(v.c_str(), nullptr, 10);
            if (p > 0 && p <= 65535) cfg.server_port = static_cast<uint16_t>(p);
        } else if (k == "username" && !v.empty()) cfg.username = sanitize_name(v);
        else if (k == "mic_muted") cfg.mic_muted = (v == "1" || v == "true");
        else if (k == "deafened") cfg.deafened = (v == "1" || v == "true");
        else if (k == "noise_suppression") cfg.noise_suppression = !(v == "0" || v == "false");
    }

    // Auto-read Minecraft options.txt mp_username
    std::string opt_name = read_mp_username_from_options(ext_dir);
    if (!opt_name.empty()) {
        cfg.username = opt_name;
    }

    if (const char* env_disc = std::getenv("VCPE_DISCOVERY_PORT")) {
        long p = std::strtol(env_disc, nullptr, 10);
        if (p >= 0 && p <= 65535) g_discovery_port.store(static_cast<uint16_t>(p));
    }
    return cfg;
}

uint32_t generate_ssrc() {
    uint64_t t = static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
    uint32_t m = static_cast<uint32_t>(t ^ (t >> 32) ^ static_cast<uint64_t>(::getpid() * 2654435761u));
    return m == 0 ? 0x56435045u : m;
}

// --- Networking & Avatar Relay ---

bool send_datagram(int fd, const std::string& ip, uint16_t port, const void* data, size_t len) {
    if (fd < 0 || !data || len == 0) return false;
    std::lock_guard<std::mutex> lock(g_sock_send_mutex);
    return kNetApi.udp_send_to(fd, ip.c_str(), port, data, len) == static_cast<int64_t>(len);
}

void maybe_send_local_avatar_to_server() {
    int fd = g_udp_fd.load();
    if (fd < 0 || !g_connected.load()) return;
    std::string hex;
    {
        std::lock_guard<std::mutex> lock(g_avatar_mutex);
        hex = g_local_avatar_hex;
    }
    if (hex.size() != 1024) return;
    VoiceConfig cfg;
    {
        std::lock_guard<std::mutex> lock(g_state_mutex);
        cfg = g_config;
    }
    std::string pkt = "ABVC|AVATAR|" + std::to_string(g_ssrc.load()) + "|" + hex;
    (void)send_datagram(fd, cfg.server_ip, cfg.server_port, pkt.data(), pkt.size());
}

void record_lan_beacon(const std::string& msg, const std::string& sender_ip) {
    std::string trimmed = msg;
    while (!trimmed.empty() && (trimmed.back() == '\n' || trimmed.back() == '\r')) trimmed.pop_back();
    auto f = split_delim(trimmed, '|');
    if (f.size() < 6 || f[0] != "ABVC") return;
    if (f[1] == "TBEACON") {
        std::string sname = sanitize_name(f[2], "VCPE Public Room");
        std::string slug = f[3];
        if (slug.empty()) return;
        int cnt = std::atoi(f[4].c_str());
        int maxp = std::atoi(f[5].c_str());
        if (maxp <= 0 || maxp > kMaxRoomPlayers) maxp = kMaxRoomPlayers;
        auto now = std::chrono::steady_clock::now();
        std::lock_guard<std::mutex> lock(g_tunnel_state_mu);
        for (auto& e : g_local_public_tunnels) {
            if (e.slug == slug) {
                e.name = sname; e.count = cnt; e.max_players = maxp; e.last_seen = now; return;
            }
        }
        g_local_public_tunnels.push_back(LocalTunnelEntry{sname, slug, cnt, maxp, now});
        return;
    }
    if (f[1] != "BEACON") return;
    std::string sname = sanitize_name(f[2], "VCPE Voice Room");
    long pl = std::strtol(f[3].c_str(), nullptr, 10);
    if (pl <= 0 || pl > 65535) return;
    uint16_t sport = static_cast<uint16_t>(pl);
    int cnt = std::atoi(f[4].c_str());
    int maxp = std::atoi(f[5].c_str());
    if (maxp <= 0 || maxp > kMaxRoomPlayers) maxp = kMaxRoomPlayers;

    std::lock_guard<std::mutex> lock(g_lan_mutex);
    auto now = std::chrono::steady_clock::now();
    for (auto& e : g_lan_servers) {
        if (e.ip == sender_ip && e.port == sport) {
            e.name = sname; e.count = cnt; e.max_players = maxp; e.last_seen = now; return;
        }
    }
    g_lan_servers.push_back(LanServerEntry{sname, sender_ip, sport, cnt, maxp, now});
}

void lan_discovery_loop() {
    int probe_fd = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (probe_fd >= 0) {
        int bcast = 1;
        (void)::setsockopt(probe_fd, SOL_SOCKET, SO_BROADCAST, &bcast, sizeof(bcast));
        sockaddr_in la{};
        la.sin_family = AF_INET;
        la.sin_addr.s_addr = htonl(INADDR_ANY);
        (void)::bind(probe_fd, reinterpret_cast<const sockaddr*>(&la), sizeof(la));
    }

    int listen_fd = -1;
    uint16_t dport = g_discovery_port.load();
    if (dport > 0) {
        listen_fd = ::socket(AF_INET, SOCK_DGRAM, 0);
        if (listen_fd >= 0) {
            int reuse = 1, bcast = 1;
            (void)::setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
#ifdef SO_REUSEPORT
            (void)::setsockopt(listen_fd, SOL_SOCKET, SO_REUSEPORT, &reuse, sizeof(reuse));
#endif
            (void)::setsockopt(listen_fd, SOL_SOCKET, SO_BROADCAST, &bcast, sizeof(bcast));
            sockaddr_in da{};
            da.sin_family = AF_INET;
            da.sin_addr.s_addr = htonl(INADDR_ANY);
            da.sin_port = htons(dport);
            if (::bind(listen_fd, reinterpret_cast<const sockaddr*>(&da), sizeof(da)) < 0) {
                ::close(listen_fd); listen_fd = -1;
            }
        }
    }

    auto last_probe = std::chrono::steady_clock::now() - std::chrono::seconds(5);
    auto host_absent_since = std::chrono::steady_clock::time_point{};
    bool tracking_host_absent = false;
    uint8_t buf[1024];

    while (!g_lan_stop.load()) {
        auto now = std::chrono::steady_clock::now();

        // Watchdog: if host started a Tunnel and is NOT in their own room for >6s after joining, auto-stop it!
        bool tunnel_live_now = false;
        {
            std::lock_guard<std::mutex> lock(g_tunnel_state_mu);
            tunnel_live_now = g_tunnel_host_live;
        }
        if (tunnel_live_now && g_host_joined_own_tunnel.load() &&
            !g_connected.load() && !g_connecting.load()) {
            if (!tracking_host_absent) {
                tracking_host_absent = true;
                host_absent_since = now;
            } else if (std::chrono::duration_cast<std::chrono::seconds>(now - host_absent_since).count() >= 6) {
                tracking_host_absent = false;
                g_host_joined_own_tunnel.store(false);
                bool expected = false;
                if (g_auto_stop_in_progress.compare_exchange_strong(expected, true)) {
                    log_msg("Host left own Tunnel room -> auto-stopping Tunnel.");
#if defined(__ANDROID__)
                    enqueue_async([]() {
                        jmethodID mid = nullptr;
                        { std::lock_guard<std::mutex> lock(g_jni_mu); mid = g_stop_host_tun_mid; }
                        call_java_tunnel_void(mid);
                        g_auto_stop_in_progress.store(false);
                    });
#else
                    api_stop_tunnel_bridge();
                    g_auto_stop_in_progress.store(false);
#endif
                }
            }
        } else {
            tracking_host_absent = false;
        }

        dport = g_discovery_port.load();
        if (dport > 0 && probe_fd >= 0 &&
            (g_lan_scan_now.exchange(false) ||
             std::chrono::duration_cast<std::chrono::milliseconds>(now - last_probe).count() >= 2000)) {
            static const char kProbe[] = "ABVC|DISCOVER";
            sockaddr_in dst{};
            dst.sin_family = AF_INET;
            dst.sin_port = htons(dport);
            dst.sin_addr.s_addr = htonl(INADDR_BROADCAST);
            (void)::sendto(probe_fd, kProbe, sizeof(kProbe) - 1, 0, reinterpret_cast<const sockaddr*>(&dst), sizeof(dst));
            if (!is_real_android_runtime()) {
                dst.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
                (void)::sendto(probe_fd, kProbe, sizeof(kProbe) - 1, 0, reinterpret_cast<const sockaddr*>(&dst), sizeof(dst));
            }
            last_probe = now;
        }
        {
            std::lock_guard<std::mutex> lock(g_lan_mutex);
            for (auto it = g_lan_servers.begin(); it != g_lan_servers.end();) {
                if (std::chrono::duration_cast<std::chrono::seconds>(now - it->last_seen).count() > 8) it = g_lan_servers.erase(it);
                else ++it;
            }
        }
        pollfd pfds[2]{};
        int nfds = 0;
        if (probe_fd >= 0) pfds[nfds++] = {probe_fd, POLLIN, 0};
        if (listen_fd >= 0) pfds[nfds++] = {listen_fd, POLLIN, 0};
        if (nfds == 0) { std::this_thread::sleep_for(std::chrono::milliseconds(200)); continue; }
        if (::poll(pfds, static_cast<nfds_t>(nfds), 200) <= 0) continue;
        for (int i = 0; i < nfds; ++i) {
            if ((pfds[i].revents & POLLIN) == 0) continue;
            sockaddr_in s{}; socklen_t sl = sizeof(s);
            ssize_t n = ::recvfrom(pfds[i].fd, buf, sizeof(buf) - 1, 0, reinterpret_cast<sockaddr*>(&s), &sl);
            if (n > 0) {
                char ip_s[INET_ADDRSTRLEN] = "0.0.0.0";
                (void)::inet_ntop(AF_INET, &s.sin_addr, ip_s, sizeof(ip_s));
                record_lan_beacon(std::string(reinterpret_cast<const char*>(buf), static_cast<size_t>(n)), ip_s);
            }
        }
    }
    if (probe_fd >= 0) ::close(probe_fd);
    if (listen_fd >= 0) ::close(listen_fd);
}

void update_roster_locked(const std::string& csv, int hint) {
    g_roster.clear();
    if (!csv.empty()) {
        for (const auto& item : split_delim(csv, ',')) {
            std::string t = trim_copy(item);
            if (!t.empty()) g_roster.push_back(t);
        }
    }
    int c = !g_roster.empty() ? static_cast<int>(g_roster.size()) : hint;
    if (c < 0) c = 0;
    if (c > kMaxRoomPlayers) c = kMaxRoomPlayers;
    g_member_count.store(c);
}

void handle_control_packet(const std::string& msg) {
    std::string trimmed = msg;
    while (!trimmed.empty() && (trimmed.back() == '\n' || trimmed.back() == '\r')) trimmed.pop_back();
    auto f = split_delim(trimmed, '|');
    if (f.size() < 2 || f[0] != "ABVC") return;
    const std::string& cmd = f[1];

    if (cmd == "AVATAR" && f.size() >= 4) {
        std::vector<uint8_t> rgba32;
        if (rgb565_16_hex_to_rgba32(f[3], rgba32)) {
            std::lock_guard<std::mutex> lock(g_avatar_mutex);
            vcpe_ui::UiAvatar av;
            av.rgba32 = std::move(rgba32);
            av.valid = true;
            av.version = g_avatar_ver_seq.fetch_add(1);
            g_peer_avatars[f[2]] = std::move(av);
        }
        return;
    }

    bool just_joined = false;
    bool need_rejoin = false;
    VoiceConfig rejoin_cfg;
    {
        std::lock_guard<std::mutex> lock(g_state_mutex);
        if (cmd == "JOIN_OK" || cmd == "PONG") {
            just_joined = (!g_connected.load() && cmd == "JOIN_OK");
            std::string assigned = f.size() >= 3 ? trim_copy(f[2]) : g_config.username;
            int cnt = f.size() >= 4 ? std::atoi(f[3].c_str()) : 1;
            int maxp = f.size() >= 5 ? std::atoi(f[4].c_str()) : kMaxRoomPlayers;
            std::string csv = f.size() >= 6 ? f[5] : assigned;
            g_assigned_name = assigned.empty() ? g_config.username : assigned;
            update_roster_locked(csv, cnt);
            g_connected.store(1);
            g_connecting.store(0);
            g_room_full.store(0);
            g_status_line = "Connected as " + g_assigned_name + " (" + std::to_string(g_member_count.load()) + "/" + std::to_string(maxp) + ")";
        } else if (cmd == "JOIN_DENY") {
            std::string reason = f.size() >= 3 ? f[2] : "DENIED";
            int cnt = f.size() >= 4 ? std::atoi(f[3].c_str()) : kMaxRoomPlayers;
            int maxp = f.size() >= 5 ? std::atoi(f[4].c_str()) : kMaxRoomPlayers;
            g_connected.store(0);
            g_connecting.store(0);
            g_room_full.store(reason == "ROOM_FULL" ? 1 : 0);
            g_member_count.store(cnt);
            g_status_line = "Room Full (" + std::to_string(cnt) + "/" + std::to_string(maxp) + ")";
        } else if (cmd == "ROSTER") {
            int cnt = f.size() >= 3 ? std::atoi(f[2].c_str()) : 0;
            int maxp = f.size() >= 4 ? std::atoi(f[3].c_str()) : kMaxRoomPlayers;
            std::string csv = f.size() >= 5 ? f[4] : "";
            update_roster_locked(csv, cnt);
            if (g_connected.load()) {
                g_status_line = "Connected as " + g_assigned_name + " (" + std::to_string(g_member_count.load()) + "/" + std::to_string(maxp) + ")";
            }
        } else if (cmd == "REJOIN") {
            g_connected.store(0);
            g_connecting.store(1);
            g_status_line = "Reconnecting...";
            rejoin_cfg = g_config;
            need_rejoin = true;
        }
    }
    if (just_joined) maybe_send_local_avatar_to_server();
    if (need_rejoin) {
        int fd = g_udp_fd.load();
        if (fd >= 0) {
            std::string join = "ABVC|JOIN|" + std::to_string(g_ssrc.load()) + "|" + rejoin_cfg.username;
            (void)send_datagram(fd, rejoin_cfg.server_ip, rejoin_cfg.server_port, join.data(), join.size());
        }
    }
}

void process_datagram(const uint8_t* buf, size_t len) {
    if (len >= 5 && std::memcmp(buf, "ABVC|", 5) == 0) {
        handle_control_packet(std::string(reinterpret_cast<const char*>(buf), len));
        return;
    }
    if (len >= 12 && (buf[0] & 0xC0) == 0x80) {
        g_rx_packets.fetch_add(1);
        size_t payload = len - 12;
        if (payload >= 2 && !g_deafened.load()) {
            const uint8_t pt = buf[1] & 0x7Fu;
            const uint32_t ssrc = (static_cast<uint32_t>(buf[8]) << 24) |
                                  (static_cast<uint32_t>(buf[9]) << 16) |
                                  (static_cast<uint32_t>(buf[10]) << 8) |
                                  static_cast<uint32_t>(buf[11]);
            int16_t samples[vcpe_audio::kFrameSamples16k];
            size_t n = 0;
            if (pt == vcpe_audio::kRtpPayloadImaAdpcm) {
                n = vcpe_audio::ima_adpcm_decode(buf + 12, payload, samples, vcpe_audio::kFrameSamples16k);
            } else {
                n = payload / sizeof(int16_t);
                if (n > vcpe_audio::kFrameSamples16k) n = vcpe_audio::kFrameSamples16k;
                std::memcpy(samples, buf + 12, n * sizeof(int16_t));
            }
            if (n > 0) {
                g_remote_rms.store(compute_rms(samples, n));
                g_jitter_buf.push(ssrc, samples, n);
            }
        }
    }
}

void send_rtp_frame(const int16_t* samples, size_t n, uint16_t& seq, uint32_t& ts, const VoiceConfig& cfg) {
    int fd = g_udp_fd.load();
    if (fd < 0 || !g_connected.load() || n == 0) return;
    if (n > kFrameSamples) n = kFrameSamples;
    const char* raw_env = std::getenv("VCPE_RAW_PCM");
    const bool use_raw = (raw_env && raw_env[0] == '1');

    uint8_t pkt[12 + kFrameBytes];
    uint32_t ssrc = g_ssrc.load();
    pkt[0] = 0x80;
    pkt[2] = static_cast<uint8_t>((seq >> 8) & 0xFFu); pkt[3] = static_cast<uint8_t>(seq & 0xFFu);
    pkt[4] = static_cast<uint8_t>((ts >> 24) & 0xFFu); pkt[5] = static_cast<uint8_t>((ts >> 16) & 0xFFu);
    pkt[6] = static_cast<uint8_t>((ts >> 8) & 0xFFu);  pkt[7] = static_cast<uint8_t>(ts & 0xFFu);
    pkt[8] = static_cast<uint8_t>((ssrc >> 24) & 0xFFu); pkt[9] = static_cast<uint8_t>((ssrc >> 16) & 0xFFu);
    pkt[10] = static_cast<uint8_t>((ssrc >> 8) & 0xFFu); pkt[11] = static_cast<uint8_t>(ssrc & 0xFFu);

    size_t pb = 0;
    if (use_raw) {
        pkt[1] = vcpe_audio::kRtpPayloadPcm16;
        pb = n * sizeof(int16_t);
        std::memcpy(pkt + 12, samples, pb);
    } else {
        pkt[1] = vcpe_audio::kRtpPayloadImaAdpcm;
        pb = vcpe_audio::ima_adpcm_encode(samples, n, pkt + 12, kFrameBytes);
        if (pb == 0) return;
    }

    if (send_datagram(fd, cfg.server_ip, cfg.server_port, pkt, 12 + pb)) {
        g_tx_packets.fetch_add(1);
        ++seq;
        ts += static_cast<uint32_t>(n);
    }
}

void spk_worker_loop() {
    int16_t frame320[vcpe_audio::kFrameSamples16k];
    while (!g_spk_stop.load()) {
        if (g_deafened.load() || audio_io_disabled_by_env()) {
            g_jitter_buf.clear();
            std::this_thread::sleep_for(std::chrono::milliseconds(40));
            continue;
        }
        if (g_jitter_buf.pop_or_wait(frame320, g_spk_stop)) {
            (void)vcpe_audio_write_out_16k(frame320, vcpe_audio::kFrameSamples16k);
        } else {
            g_remote_rms.store(g_remote_rms.load() * 0.80f);
        }
    }
}

void ensure_spk_worker() {
    if (!g_spk_worker.joinable()) {
        g_spk_stop.store(false);
        g_spk_worker = std::thread(spk_worker_loop);
    }
}

void mic_worker_loop() {
    uint16_t seq = 1;
    uint32_t ts = 0;
    int16_t raw_in[vcpe_audio::kFrameSamples48k];
    float f48[vcpe_audio::kFrameSamples48k];
    int16_t pcm16k[vcpe_audio::kFrameSamples16k];
    const char* vad_ev = std::getenv("VCPE_DISABLE_VAD");
    const bool vad_disabled = (vad_ev && vad_ev[0] == '1');
    const char* rnn_ev = std::getenv("VCPE_DISABLE_RNNOISE");
    const bool rnnoise_env_disabled = (rnn_ev && rnn_ev[0] == '1');

    DenoiseState* rn_state = rnnoise_env_disabled ? nullptr : rnnoise_create(nullptr);
    int consecutive_empty = 0;
    int vad_hangover = 0;
    float hp_prev_x = 0.0f;
    float hp_prev_y = 0.0f;
    int16_t up_prev = 0;

    while (!g_mic_stop.load()) {
        bool active = !g_mic_muted.load() && !g_deafened.load() &&
                      (g_connected.load() || g_loopback.load()) && !audio_io_disabled_by_env();
        if (!active) {
            consecutive_empty = 0;
            vad_hangover = 0;
            g_local_rms.store(g_local_rms.load() * 0.7f);
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            continue;
        }
        if (kAudioApi.open_input() != 0) {
            std::lock_guard<std::mutex> lock(g_state_mutex);
            g_audio_backend_status = is_real_android_runtime() ? "AAudio mic waiting permission" : "Linux mic unavailable";
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
            continue;
        }
        int in_rate = 16000;
        int frames = vcpe_audio_read_in_pcm16(raw_in, vcpe_audio::kFrameSamples48k, &in_rate);
        bool ns_on = (g_noise_suppression.load() != 0) && (rn_state != nullptr);
        {
            std::lock_guard<std::mutex> lock(g_state_mutex);
            if (is_real_android_runtime()) {
                g_audio_backend_status = (in_rate == 48000 ? "AAudio 48kHz" : "AAudio 16kHz") +
                                         std::string(ns_on ? " + RNNoise" : " + ADPCM");
            } else {
                g_audio_backend_status = ns_on ? "PulseAudio + RNNoise" : "PulseAudio + ADPCM";
            }
        }
        if (frames < 0) {
            consecutive_empty = 0;
            std::this_thread::sleep_for(std::chrono::milliseconds(120));
        } else if (frames == 0) {
            ++consecutive_empty;
            if (consecutive_empty >= 20) {
                if (is_real_android_runtime()) {
                    std::lock_guard<std::mutex> lock(g_audio_in_mutex);
                    g_aaudio.close_one(g_aaudio.in_stream);
                }
                consecutive_empty = 0;
                log_msg("AAudio input stalled, reopening");
                std::this_thread::sleep_for(std::chrono::milliseconds(80));
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(15));
            }
        } else {
            consecutive_empty = 0;
            size_t n48 = 0;
            if (in_rate == 48000 && frames >= static_cast<int>(vcpe_audio::kFrameSamples48k)) {
                n48 = vcpe_audio::kFrameSamples48k;
                for (size_t i = 0; i < n48; ++i) {
                    float x = static_cast<float>(raw_in[i]);
                    float y = x - hp_prev_x + 0.995f * hp_prev_y;
                    hp_prev_x = x; hp_prev_y = y;
                    f48[i] = y;
                }
            } else {
                int n16 = std::min(frames, static_cast<int>(vcpe_audio::kFrameSamples16k));
                // DC high-pass then linear upsample 1:3 to 48kHz for RNNoise
                float prev = static_cast<float>(up_prev);
                for (int i = 0; i < n16; ++i) {
                    float x = static_cast<float>(raw_in[i]);
                    float y = x - hp_prev_x + 0.995f * hp_prev_y;
                    hp_prev_x = x; hp_prev_y = y;
                    f48[i * 3 + 0] = prev + (y - prev) * (1.0f / 3.0f);
                    f48[i * 3 + 1] = prev + (y - prev) * (2.0f / 3.0f);
                    f48[i * 3 + 2] = y;
                    prev = y;
                }
                up_prev = static_cast<int16_t>(std::max(-32768.0f, std::min(32767.0f, prev)));
                n48 = static_cast<size_t>(n16) * 3;
                for (size_t i = n48; i < vcpe_audio::kFrameSamples48k; ++i) f48[i] = 0.0f;
            }

            float vad_prob = 0.0f;
            if (ns_on) {
                float v1 = rnnoise_process_frame(rn_state, f48, f48);
                float v2 = rnnoise_process_frame(rn_state, f48 + 480, f48 + 480);
                vad_prob = std::max(v1, v2);
            }

            size_t out_n16 = (in_rate == 48000) ? vcpe_audio::kFrameSamples16k
                                                : static_cast<size_t>(std::min(frames, static_cast<int>(vcpe_audio::kFrameSamples16k)));
            vcpe_audio::decimate_48k_to_16k(f48, pcm16k, out_n16);

            float rms = compute_rms(pcm16k, out_n16);
            g_local_rms.store(rms);
            if (g_loopback.load() && !g_deafened.load()) {
                (void)vcpe_audio_write_out_16k(pcm16k, out_n16);
            }
            if (g_connected.load()) {
                bool is_speech = vad_disabled ||
                                 (ns_on ? ((vad_prob >= 0.55f && rms >= 0.0025f) || rms >= 0.020f)
                                        : (rms >= 0.007f));
                if (is_speech) {
                    vad_hangover = ns_on ? 12 : 15;  // 240ms (NoiseTorch grace) / 300ms
                }
                if (vad_hangover > 0) {
                    VoiceConfig snap;
                    { std::lock_guard<std::mutex> lock(g_state_mutex); snap = g_config; }
                    send_rtp_frame(pcm16k, out_n16, seq, ts, snap);
                    if (!vad_disabled && !is_speech) {
                        --vad_hangover;
                    }
                }
            }
        }
    }
    if (rn_state) rnnoise_destroy(rn_state);
    kAudioApi.close_all();
}

void ensure_mic_worker() {
    if (!g_mic_worker.joinable()) {
        g_mic_stop.store(false);
        g_mic_worker = std::thread(mic_worker_loop);
    }
}

void net_worker_loop(int fd) {
    auto last_action = std::chrono::steady_clock::now();
    auto last_rx = std::chrono::steady_clock::now();
    uint8_t buf[2048];
    char sip[64] = {0}; uint16_t sp = 0;

    while (!g_net_stop.load()) {
        int64_t n = kNetApi.udp_recv_from(fd, buf, sizeof(buf), sip, sizeof(sip), &sp);
        if (n > 0) {
            last_rx = std::chrono::steady_clock::now();
            process_datagram(buf, static_cast<size_t>(n));
            // Drain burst packets immediately with MSG_DONTWAIT so kernel UDP queue never builds latency
            for (int d = 0; d < 32 && !g_net_stop.load(); ++d) {
                sockaddr_in src{};
                socklen_t slen = sizeof(src);
                ssize_t dn = ::recvfrom(fd, buf, sizeof(buf), MSG_DONTWAIT,
                                        reinterpret_cast<sockaddr*>(&src), &slen);
                if (dn <= 0) break;
                process_datagram(buf, static_cast<size_t>(dn));
            }
        } else {
            g_remote_rms.store(g_remote_rms.load() * 0.85f);
        }

        VoiceConfig snap;
        { std::lock_guard<std::mutex> lock(g_state_mutex); snap = g_config; }
        auto now = std::chrono::steady_clock::now();
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now - last_action).count();
        if (g_connected.load()) {
            if (ms >= 3500) {
                auto silent_s = std::chrono::duration_cast<std::chrono::seconds>(now - last_rx).count();
                if (silent_s >= 12) {
                    std::string join = "ABVC|JOIN|" + std::to_string(g_ssrc.load()) + "|" + snap.username;
                    (void)send_datagram(fd, snap.server_ip, snap.server_port, join.data(), join.size());
                } else {
                    std::string ping = "ABVC|PING|" + std::to_string(g_ssrc.load());
                    (void)send_datagram(fd, snap.server_ip, snap.server_port, ping.data(), ping.size());
                }
                last_action = now;
            }
        } else if (ms >= 2000) {
            std::string join = "ABVC|JOIN|" + std::to_string(g_ssrc.load()) + "|" + snap.username;
            (void)send_datagram(fd, snap.server_ip, snap.server_port, join.data(), join.size());
            last_action = now;
        }
    }

    if (g_connected.load()) {
        VoiceConfig snap;
        { std::lock_guard<std::mutex> lock(g_state_mutex); snap = g_config; }
        std::string leave = "ABVC|LEAVE|" + std::to_string(g_ssrc.load());
        (void)send_datagram(fd, snap.server_ip, snap.server_port, leave.data(), leave.size());
    }
    g_udp_fd.store(-1);
    kNetApi.udp_close(fd);
    g_connected.store(0);
    g_connecting.store(0);
}

// --- Public API Implementations ---

void api_disconnect(void) {
    std::lock_guard<std::mutex> sl(g_session_mutex);
    g_net_stop.store(true);
    if (g_net_worker.joinable()) g_net_worker.join();
    g_jitter_buf.clear();
    g_connected.store(0); g_connecting.store(0); g_room_full.store(0); g_member_count.store(0);
    g_local_rms.store(0.0f); g_remote_rms.store(0.0f);
    {
        std::lock_guard<std::mutex> lock(g_state_mutex);
        g_roster.clear();
        g_assigned_name = "Offline";
        g_status_line = "Disconnected";
    }
    {
        std::lock_guard<std::mutex> lock(g_avatar_mutex);
        g_peer_avatars.clear();
    }
    if (!g_loopback.load()) stop_speaker_only();

    // Auto-stop hosted Cloudflare Tunnel when host leaves their own voice room
    bool host_tunnel_active = false;
    {
        std::lock_guard<std::mutex> lock(g_tunnel_state_mu);
        host_tunnel_active = g_tunnel_host_live || g_tunnel_host_starting || g_ws_tunnel.is_running();
    }
    if (host_tunnel_active) {
        g_host_joined_own_tunnel.store(false);
        bool expected = false;
        if (g_auto_stop_in_progress.compare_exchange_strong(expected, true)) {
            log_msg("Host disconnected -> auto-stopping Tunnel.");
#if defined(__ANDROID__)
            enqueue_async([]() {
                jmethodID mid = nullptr;
                { std::lock_guard<std::mutex> lock(g_jni_mu); mid = g_stop_host_tun_mid; }
                call_java_tunnel_void(mid);
                g_auto_stop_in_progress.store(false);
            });
#else
            api_stop_tunnel_bridge();
            g_auto_stop_in_progress.store(false);
#endif
        }
    }
}

void api_connect(const char* ip, int port, const char* username) {
    // If host is running a tunnel and switches to a DIFFERENT server, stop the hosted tunnel.
    const std::string target_ip = (ip && ip[0] != '\0') ? trim_copy(ip) : "";
    const int own_port = static_cast<int>(g_lan_server.port());
    const bool joining_own_host = (target_ip == "127.0.0.1" && port == own_port && g_lan_server.is_running());
    bool had_host_tunnel = false;
    {
        std::lock_guard<std::mutex> lock(g_tunnel_state_mu);
        had_host_tunnel = g_tunnel_host_live || g_tunnel_host_starting || g_ws_tunnel.is_running();
    }
    if (g_connected.load() || g_net_worker.joinable()) {
        // Disconnect without killing our tunnel if we're just re-connecting to our own local host port
        if (joining_own_host && had_host_tunnel) {
            std::lock_guard<std::mutex> sl(g_session_mutex);
            g_net_stop.store(true);
            if (g_net_worker.joinable()) g_net_worker.join();
            g_jitter_buf.clear();
            g_connected.store(0); g_connecting.store(0);
        } else {
            api_disconnect();
        }
    } else if (!joining_own_host && had_host_tunnel) {
        api_stop_tunnel_bridge();
    }

    std::lock_guard<std::mutex> sl(g_session_mutex);
    VoiceConfig active;
    {
        std::lock_guard<std::mutex> lock(g_state_mutex);
        if (!target_ip.empty()) g_config.server_ip = target_ip;
        if (port > 0 && port <= 65535) g_config.server_port = static_cast<uint16_t>(port);
        if (username && username[0] != '\0') g_config.username = sanitize_name(username);
        else g_config.username = g_game_username;
        save_config(g_config);
        active = g_config;
        g_assigned_name = active.username;
        g_roster.clear();
        g_status_line = "Connecting " + active.server_ip + ":" + std::to_string(active.server_port) + "...";
    }

    g_jitter_buf.clear();
    g_connecting.store(1); g_room_full.store(0); g_ssrc.store(generate_ssrc());
    int fd = kNetApi.udp_open(0, 100);
    if (fd < 0) {
        g_connecting.store(0);
        std::lock_guard<std::mutex> lock(g_state_mutex);
        g_status_line = "UDP socket error";
        return;
    }
    g_udp_fd.store(fd);

    std::string join = "ABVC|JOIN|" + std::to_string(g_ssrc.load()) + "|" + active.username;
    if (send_datagram(fd, active.server_ip, active.server_port, join.data(), join.size())) {
        auto t0 = std::chrono::steady_clock::now();
        uint8_t rx[2048]; char sip[64] = {0}; uint16_t sp = 0;
        while (!g_connected.load() && !g_room_full.load()) {
            if (std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count() >= 350) break;
            int64_t n = kNetApi.udp_recv_from(fd, rx, sizeof(rx), sip, sizeof(sip), &sp);
            if (n > 0) process_datagram(rx, static_cast<size_t>(n));
            else break;
        }
    }
    if (!g_connected.load() && !g_room_full.load()) {
        std::lock_guard<std::mutex> lock(g_state_mutex);
        g_status_line = "Waiting for " + active.server_ip + ":" + std::to_string(active.server_port);
    }
    if (joining_own_host && had_host_tunnel) {
        g_host_joined_own_tunnel.store(true);
    }
    g_net_stop.store(false);
    g_net_worker = std::thread(net_worker_loop, fd);
    ensure_spk_worker();
    ensure_mic_worker();
}

void api_set_config(const char* ip, int port, const char* username) {
    std::lock_guard<std::mutex> lock(g_state_mutex);
    if (ip && ip[0] != '\0') g_config.server_ip = trim_copy(ip);
    if (port > 0 && port <= 65535) g_config.server_port = static_cast<uint16_t>(port);
    if (username && username[0] != '\0') g_config.username = sanitize_name(username);
    save_config(g_config);
}

void api_set_mic_muted(int muted) {
    int m = muted ? 1 : 0;
    g_mic_muted.store(m);
    if (!m && g_deafened.load()) g_deafened.store(0);
    if (!m) ensure_mic_worker();
    std::lock_guard<std::mutex> lock(g_state_mutex);
    g_config.mic_muted = (g_mic_muted.load() != 0);
    g_config.deafened = (g_deafened.load() != 0);
    save_config(g_config);
}

void api_set_deafened(int deafened) {
    int d = deafened ? 1 : 0;
    g_deafened.store(d);
    if (d) { g_mic_muted.store(1); g_jitter_buf.clear(); stop_speaker_only(); }
    else { g_mic_muted.store(0); ensure_spk_worker(); ensure_mic_worker(); }
    std::lock_guard<std::mutex> lock(g_state_mutex);
    g_config.deafened = (d != 0);
    g_config.mic_muted = (g_mic_muted.load() != 0);
    save_config(g_config);
}

void api_set_noise_suppression(int enabled) {
    int e = enabled ? 1 : 0;
    g_noise_suppression.store(e);
    std::lock_guard<std::mutex> lock(g_state_mutex);
    g_config.noise_suppression = (e != 0);
    save_config(g_config);
}

void api_set_loopback(int enabled) {
    int e = enabled ? 1 : 0;
    g_loopback.store(e);
    if (e) { g_deafened.store(0); g_mic_muted.store(0); ensure_mic_worker(); }
    else if (!g_connected.load() && !g_net_worker.joinable()) stop_speaker_only();
}

void api_trigger_lan_scan(void) { g_lan_scan_now.store(true); }

int api_add_saved_server(const char* name, const char* ip, int port) {
    if (!ip || ip[0] == '\0' || port <= 0 || port > 65535) return -1;
    std::string spath;
    { std::lock_guard<std::mutex> st(g_state_mutex); spath = g_config.servers_path; }
    std::lock_guard<std::mutex> lock(g_saved_mutex);
    g_saved_servers.push_back(SavedServer{
        sanitize_name(name ? name : "Voice Server", "Voice Server"),
        trim_copy(ip),
        static_cast<uint16_t>(port),
    });
    save_servers_locked(spath);
    return static_cast<int>(g_saved_servers.size()) - 1;
}

int api_remove_saved_server(int index) {
    std::string spath;
    { std::lock_guard<std::mutex> st(g_state_mutex); spath = g_config.servers_path; }
    std::lock_guard<std::mutex> lock(g_saved_mutex);
    if (index < 0 || index >= static_cast<int>(g_saved_servers.size())) return -1;
    g_saved_servers.erase(g_saved_servers.begin() + index);
    save_servers_locked(spath);
    return 0;
}

int api_get_saved_server_count(void) {
    std::lock_guard<std::mutex> lock(g_saved_mutex);
    return static_cast<int>(g_saved_servers.size());
}

int api_start_lan_server(const char* room_name, int port) {
    uint16_t p = (port > 0 && port <= 65535) ? static_cast<uint16_t>(port) : kDefaultPort;
    std::string rn = sanitize_name(room_name ? room_name : "VCPE LAN Room", "VCPE LAN Room");
    uint16_t disc = g_discovery_port.load();
    return g_lan_server.start(rn, p, disc) ? 0 : -1;
}

void api_stop_lan_server(void) {
    g_ws_tunnel.stop();
    g_lan_server.stop();
    std::lock_guard<std::mutex> lock(g_tunnel_state_mu);
    g_tunnel_host_live = false;
    g_tunnel_host_url.clear();
    g_tunnel_host_code.clear();
    g_tunnel_host_private = false;
}
int api_is_lan_server_running(void) { return g_lan_server.is_running() ? 1 : 0; }
int api_lan_server_player_count(void) { return g_lan_server.player_count(); }

int api_start_tunnel_bridge(const char* room_name, int udp_port, int is_private, const char* code6) {
    uint16_t p = (udp_port > 0 && udp_port <= 65535) ? static_cast<uint16_t>(udp_port) : kDefaultPort;
    std::string rn = sanitize_name(room_name ? room_name : "VCPE LAN Room", "VCPE LAN Room");
    if (!g_lan_server.is_running()) {
        uint16_t disc = g_discovery_port.load();
        if (!g_lan_server.start(rn, p, disc)) return -1;
    }
    const bool priv = (is_private != 0);
    std::string code = code6 ? code6 : "";
    if (!g_ws_tunnel.start(g_lan_server.port(), rn, priv, code, []() { return g_lan_server.player_count(); }, 0)) {
        return -1;
    }
    {
        std::lock_guard<std::mutex> lock(g_tunnel_state_mu);
        g_tunnel_host_private = priv;
        g_tunnel_host_code = priv ? code : "";
    }
    return static_cast<int>(g_ws_tunnel.local_http_port());
}

void api_stop_tunnel_bridge(void) {
    g_ws_tunnel.stop();
    g_host_joined_own_tunnel.store(false);
    std::lock_guard<std::mutex> lock(g_tunnel_state_mu);
    g_tunnel_host_live = false;
    g_tunnel_host_starting = false;
    g_tunnel_host_url.clear();
    g_tunnel_host_private = false;
    g_tunnel_host_code.clear();
}

void api_set_tunnel_state(bool host_live, bool host_starting, const std::string& host_url, bool host_priv, const std::string& host_code,
                          bool guest_live, const std::string& guest_label, int guest_port,
                          const std::string& guest_status = "") {
    if (host_live && !host_priv && !host_url.empty()) {
        std::string slug = host_url;
        const std::string pfx = "https://";
        if (slug.rfind(pfx, 0) == 0) slug = slug.substr(pfx.size());
        const std::string sfx = ".trycloudflare.com";
        if (slug.size() > sfx.size() && slug.substr(slug.size() - sfx.size()) == sfx) {
            slug = slug.substr(0, slug.size() - sfx.size());
        }
        g_lan_server.set_public_tunnel_slug(slug);
    } else {
        g_lan_server.set_public_tunnel_slug("");
    }
    {
        std::lock_guard<std::mutex> lock(g_tunnel_state_mu);
        g_tunnel_host_live = host_live;
        g_tunnel_host_starting = host_starting;
        g_tunnel_host_url = host_url;
        g_tunnel_host_private = host_priv;
        g_tunnel_host_code = host_priv ? host_code : "";
        g_tunnel_guest_live = guest_live;
        g_tunnel_guest_label = guest_label;
        g_tunnel_guest_port = guest_port;
        if (!guest_status.empty() || !guest_live) {
            g_tunnel_guest_status = guest_status;
        }
    }
    // Mirror guest tunnel connecting/error status into g_status_line so TAB_VOICE always shows it!
    if (!guest_live && !guest_status.empty() && !g_connected.load()) {
        bool is_err = guest_status.rfind("ERROR", 0) == 0 || guest_status.rfind("Wrong", 0) == 0;
        bool is_conn = guest_status.rfind("CONNECTING", 0) == 0;
        if (is_err || is_conn) {
            g_connecting.store(is_conn ? 1 : 0);
            std::lock_guard<std::mutex> lock(g_state_mutex);
            g_status_line = guest_status;
        }
    }
}

void api_set_public_tunnels(const std::vector<vcpe_ui::UiPublicTunnel>& list) {
    std::lock_guard<std::mutex> lock(g_tunnel_state_mu);
    g_global_public_tunnels = list;
}

#if defined(__ANDROID__)
void call_java_tunnel_join(const std::string& addr, const std::string& code) {
    JavaVM* vm = nullptr; jclass cls = nullptr; jmethodID mid = nullptr;
    { std::lock_guard<std::mutex> lock(g_jni_mu); vm = g_jvm; cls = g_bridge_cls; mid = g_join_tun_mid; }
    if (!vm || !cls || !mid) return;
    JNIEnv* env = nullptr; bool attached = false;
    if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK || !env) {
        if (vm->AttachCurrentThread(&env, nullptr) != JNI_OK || !env) return;
        attached = true;
    }
    jstring ja = env->NewStringUTF(addr.c_str());
    jstring jc = env->NewStringUTF(code.c_str());
    env->CallStaticVoidMethod(cls, mid, ja, jc);
    if (ja) env->DeleteLocalRef(ja);
    if (jc) env->DeleteLocalRef(jc);
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (attached) vm->DetachCurrentThread();
}
void call_java_tunnel_start_host(const std::string& room_name, int port, bool is_priv, const std::string& code6) {
    JavaVM* vm = nullptr; jclass cls = nullptr; jmethodID mid = nullptr;
    { std::lock_guard<std::mutex> lock(g_jni_mu); vm = g_jvm; cls = g_bridge_cls; mid = g_start_host_tun_mid; }
    if (!vm || !cls || !mid) return;
    JNIEnv* env = nullptr; bool attached = false;
    if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK || !env) {
        if (vm->AttachCurrentThread(&env, nullptr) != JNI_OK || !env) return;
        attached = true;
    }
    jstring jn = env->NewStringUTF(room_name.c_str());
    jstring jc = env->NewStringUTF(code6.c_str());
    env->CallStaticVoidMethod(cls, mid, jn, static_cast<jint>(port), is_priv ? JNI_TRUE : JNI_FALSE, jc);
    if (jn) env->DeleteLocalRef(jn);
    if (jc) env->DeleteLocalRef(jc);
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (attached) vm->DetachCurrentThread();
}
void call_java_tunnel_void(jmethodID mid) {
    JavaVM* vm = nullptr; jclass cls = nullptr;
    { std::lock_guard<std::mutex> lock(g_jni_mu); vm = g_jvm; cls = g_bridge_cls; }
    if (!vm || !cls || !mid) return;
    JNIEnv* env = nullptr; bool attached = false;
    if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK || !env) {
        if (vm->AttachCurrentThread(&env, nullptr) != JNI_OK || !env) return;
        attached = true;
    }
    env->CallStaticVoidMethod(cls, mid);
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (attached) vm->DetachCurrentThread();
}
#endif

void api_set_game_profile_name(const char* name) {
    if (!name || name[0] == '\0') return;
    std::string clean = sanitize_name(name, "Player");
    std::lock_guard<std::mutex> lock(g_state_mutex);
    g_game_username = clean;
    g_config.username = clean;
    g_got_xal_name = true;
    save_config(g_config);
}

int api_set_local_avatar_rgba32(const uint8_t* rgba, size_t len) {
    if (!rgba || len != kAvatarRgbaBytes) return -1;
    std::string cache_path;
    { std::lock_guard<std::mutex> st(g_state_mutex); cache_path = g_config.avatar_cache_path; }
    {
        std::lock_guard<std::mutex> lock(g_avatar_mutex);
        g_local_avatar.rgba32.assign(rgba, rgba + kAvatarRgbaBytes);
        g_local_avatar.valid = true;
        g_local_avatar.version = g_avatar_ver_seq.fetch_add(1);
        g_local_avatar_hex = rgba32_to_rgb565_16_hex(rgba);
    }
    std::ofstream out(cache_path, std::ios::binary | std::ios::trunc);
    if (out.is_open()) out.write(reinterpret_cast<const char*>(rgba), static_cast<std::streamsize>(kAvatarRgbaBytes));
    maybe_send_local_avatar_to_server();
    return 0;
}

vcpe_ui::UiSnapshot make_snapshot() {
    vcpe_ui::UiSnapshot s;
    s.connected = g_connected.load() != 0;
    s.connecting = g_connecting.load() != 0;
    s.room_full = g_room_full.load() != 0;
    s.mic_muted = g_mic_muted.load() != 0;
    s.deafened = g_deafened.load() != 0;
    s.loopback = g_loopback.load() != 0;
    s.noise_suppression = g_noise_suppression.load() != 0;
    s.lan_hosting = g_lan_server.is_running();
    s.lan_host_count = g_lan_server.player_count();
    s.lan_host_port = g_lan_server.port();
    s.lan_host_room = g_lan_server.room_name();
    s.local_lan_ip = detect_local_lan_ip();
    s.member_count = g_member_count.load();
    s.max_players = kMaxRoomPlayers;
    s.local_rms = g_local_rms.load();
    s.remote_rms = g_remote_rms.load();
    s.tx_packets = g_tx_packets.load();
    s.rx_packets = g_rx_packets.load();
    {
        std::lock_guard<std::mutex> lock(g_state_mutex);
        s.status_line = g_status_line;
        s.audio_backend = g_audio_backend_status;
        s.assigned_name = g_assigned_name;
        s.game_username = g_game_username;
        s.config_ip = g_config.server_ip;
        s.config_port = g_config.server_port;
        s.roster = g_roster;
    }
    {
        std::lock_guard<std::mutex> lock(g_lan_mutex);
        for (const auto& e : g_lan_servers) s.lan_servers.push_back({e.name, e.ip, e.port, e.count, e.max_players});
    }
    {
        std::lock_guard<std::mutex> lock(g_saved_mutex);
        for (const auto& sv : g_saved_servers) s.saved_servers.push_back({sv.name, sv.ip, sv.port});
    }
    {
        std::lock_guard<std::mutex> lock(g_avatar_mutex);
        s.local_avatar = g_local_avatar;
        for (size_t i = 0; i < 6 && i < s.roster.size(); ++i) {
            auto it = g_peer_avatars.find(s.roster[i]);
            if (it != g_peer_avatars.end()) s.slot_avatars[i] = it->second;
        }
    }
    {
        std::lock_guard<std::mutex> lock(g_tunnel_state_mu);
        s.tunnel_host_live = g_tunnel_host_live;
        s.tunnel_host_starting = g_tunnel_host_starting;
        s.tunnel_host_url = g_tunnel_host_url;
        s.tunnel_host_private = g_tunnel_host_private;
        s.tunnel_host_code = g_tunnel_host_code;
        s.tunnel_guest_live = g_tunnel_guest_live;
        s.tunnel_guest_label = g_tunnel_guest_label;
        s.tunnel_guest_port = g_tunnel_guest_port;
        s.tunnel_guest_status = g_tunnel_guest_status;

        // Merge global directory + local LAN public tunnel beacons (deduplicated by slug)
        auto now = std::chrono::steady_clock::now();
        for (const auto& pt : g_global_public_tunnels) {
            s.public_tunnels.push_back(pt);
        }
        for (auto it = g_local_public_tunnels.begin(); it != g_local_public_tunnels.end();) {
            if (std::chrono::duration_cast<std::chrono::seconds>(now - it->last_seen).count() > 10) {
                it = g_local_public_tunnels.erase(it);
                continue;
            }
            bool dup = false;
            for (const auto& ex : s.public_tunnels) {
                if (ex.slug == it->slug) { dup = true; break; }
            }
            if (!dup) {
                s.public_tunnels.push_back(vcpe_ui::UiPublicTunnel{it->name, it->slug, it->count, it->max_players});
            }
            ++it;
        }
    }
    return s;
}

size_t api_get_snapshot_json(char* out_buf, size_t out_cap) {
    auto s = make_snapshot();
    std::ostringstream ss;
    ss << "{"
       << "\"connected\":" << (s.connected ? "true" : "false") << ","
       << "\"ui_open\":" << (g_ui.is_panel_open() ? "true" : "false") << ","
       << "\"mic_muted\":" << (s.mic_muted ? "true" : "false") << ","
       << "\"deafened\":" << (s.deafened ? "true" : "false") << ","
       << "\"lan_hosting\":" << (s.lan_hosting ? "true" : "false") << ","
       << "\"lan_host_count\":" << s.lan_host_count << ","
       << "\"lan_host_port\":" << s.lan_host_port << ","
       << "\"has_local_avatar\":" << (s.local_avatar.valid ? "true" : "false") << ","
       << "\"game_username\":\"" << json_escape(s.game_username) << "\","
       << "\"assigned_name\":\"" << json_escape(s.assigned_name) << "\","
       << "\"member_count\":" << s.member_count << ","
       << "\"saved_servers\":[";
    for (size_t i = 0; i < s.saved_servers.size(); ++i) {
        if (i > 0) ss << ",";
        ss << "{\"name\":\"" << json_escape(s.saved_servers[i].name)
           << "\",\"ip\":\"" << json_escape(s.saved_servers[i].ip)
           << "\",\"port\":" << s.saved_servers[i].port << "}";
    }
    ss << "],\"lan_servers\":[";
    for (size_t i = 0; i < s.lan_servers.size(); ++i) {
        if (i > 0) ss << ",";
        ss << "{\"name\":\"" << json_escape(s.lan_servers[i].name)
           << "\",\"ip\":\"" << json_escape(s.lan_servers[i].ip)
           << "\",\"port\":" << s.lan_servers[i].port << "}";
    }
    ss << "],\"roster\":[";
    for (size_t i = 0; i < s.roster.size(); ++i) {
        if (i > 0) ss << ",";
        ss << "\"" << json_escape(s.roster[i]) << "\"";
    }
    ss << "]}";
    std::string out = ss.str();
    if (out_buf && out_cap > 0) {
        size_t n = std::min(out.size(), out_cap - 1);
        std::memcpy(out_buf, out.data(), n);
        out_buf[n] = '\0';
    }
    return out.size();
}

int api_ui_is_open(void) { return g_ui.is_panel_open() ? 1 : 0; }
void api_ui_set_open(int open) { g_ui.set_panel_open(open != 0); }
int api_ui_motion_event(int action, float x, float y, int vp_w, int vp_h) {
    return g_ui.on_motion_event(action, x, y, vp_w, vp_h, make_snapshot()) ? 1 : 0;
}
int api_ui_key_event(int action, int keycode, int unicode_char, int shift) {
    return g_ui.on_key_event(action, keycode, unicode_char, shift != 0) ? 1 : 0;
}

const VcpeVoiceAPI kVoiceApi = {
    VCPE_API_VERSION,
    VCPE_VERSION_STRING,
    &kNetApi,
    &kAudioApi,
    &api_connect,
    &api_disconnect,
    &api_set_config,
    &api_set_mic_muted,
    &api_set_deafened,
    &api_set_loopback,
    &api_trigger_lan_scan,
    &api_get_snapshot_json,
    &api_ui_is_open,
    &api_ui_set_open,
    &api_ui_motion_event,
    &api_ui_key_event,
    &api_add_saved_server,
    &api_remove_saved_server,
    &api_get_saved_server_count,
    &api_start_lan_server,
    &api_stop_lan_server,
    &api_is_lan_server_running,
    &api_lan_server_player_count,
    &api_set_game_profile_name,
    &api_set_local_avatar_rgba32,
};

// --- Async UI Dispatch Worker ---

void async_worker_loop() {
    while (!g_async_stop.load()) {
        std::function<void()> task;
        {
            std::unique_lock<std::mutex> lock(g_async_mutex);
            g_async_cv.wait(lock, []() { return g_async_stop.load() || !g_async_queue.empty(); });
            if (g_async_stop.load()) break;
            task = std::move(g_async_queue.front());
            g_async_queue.pop_front();
        }
        if (task) task();
    }
}

void enqueue_async(std::function<void()> fn) {
    if (!g_async_worker.joinable()) {
        g_async_stop.store(false);
        g_async_worker = std::thread(async_worker_loop);
    }
    { std::lock_guard<std::mutex> lock(g_async_mutex); g_async_queue.push_back(std::move(fn)); }
    g_async_cv.notify_one();
}

void append_auth_trace(const char* fmt, ...) {
    char msg[240];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);
    msg[sizeof(msg) - 1] = '\0';
    log_msg(msg);

    std::lock_guard<std::mutex> lock(g_auth_trace_mu);
    if (g_auth_trace_path.empty()) return;

    std::time_t now = std::time(nullptr);
    struct tm tmbuf{};
    localtime_r(&now, &tmbuf);
    char line[300];
    std::snprintf(line, sizeof(line), "%02d:%02d:%02d %s\n",
                  tmbuf.tm_hour, tmbuf.tm_min, tmbuf.tm_sec, msg);

    long fsz = 0;
    {
        FILE* check = std::fopen(g_auth_trace_path.c_str(), "rb");
        if (check) {
            std::fseek(check, 0, SEEK_END);
            fsz = std::ftell(check);
            std::fclose(check);
        }
    }
    const char* mode = (fsz > 24576) ? "wb" : "ab";
    FILE* f = std::fopen(g_auth_trace_path.c_str(), mode);
    if (f) {
        std::fputs(line, f);
        std::fclose(f);
    }
}

#if defined(__ANDROID__) && defined(__aarch64__)
bool contains_sensitive_auth_text(const char* msg) {
    static const char* kSensitive[] = {
        "Authorization", "XBL3.0", "access_token", "refresh_token",
        "Signature:", "Bearer ", "\"Token\"", "eyJ", "t="
    };
    for (const char* needle : kSensitive) {
        if (std::strstr(msg, needle) != nullptr) return true;
    }
    return false;
}

void vcpe_hc_trace_cb(const char* area, int32_t level, uint64_t, uint64_t, const char* msg) {
    if (!msg || !msg[0]) return;
    const char* a = (area && area[0]) ? area : "?";
    bool is_auth_area = (std::strncmp(a, "XAL", 3) == 0 ||
                         std::strncmp(a, "XSAPI", 5) == 0 ||
                         std::strncmp(a, "HTTP", 4) == 0);
    if (!(level <= 3 || (is_auth_area && level <= 4))) return;
    if (std::strstr(msg, "Trace") != nullptr ||
        std::strstr(msg, ">>> ") != nullptr ||
        std::strstr(msg, "<<< ") != nullptr ||
        std::strstr(msg, "OperationQueue") != nullptr ||
        std::strstr(msg, "preparing to continue") != nullptr) {
        return;
    }
    if (contains_sensitive_auth_text(msg)) {
        append_auth_trace("[%s/L%d] (redacted auth payload)", a, static_cast<int>(level));
        return;
    }
    append_auth_trace("[%s/L%d] %.190s", a, static_cast<int>(level), msg);
}

void attach_xal_trace_capture() {
    if (g_hc_trace_attached.load()) return;
    void* hc_lib = ::dlopen("libHttpClient.Android.so", RTLD_NOLOAD | RTLD_LAZY);
    auto find_hc = [hc_lib](const char* sym) -> void* {
        void* p = hc_lib ? ::dlsym(hc_lib, sym) : nullptr;
        if (!p) p = ::dlsym(RTLD_DEFAULT, sym);
        return p;
    };
    auto set_cb = reinterpret_cast<HCTraceSetClientCallbackFn>(find_hc("HCTraceSetClientCallback"));
    auto set_lvl = reinterpret_cast<HCSettingsSetTraceLevelFn>(find_hc("HCSettingsSetTraceLevel"));
    if (hc_lib) ::dlclose(hc_lib);
    // Do NOT call HCTraceInit() here: Minecraft calls HCTraceSetPlatformCallbacks()
    // during startup, which fails with E_HC_ALREADY_INITIALIZED (0x89235004) if
    // g_initCount != 0 and triggers SIGABRT before entering the game.
    if (set_cb && !g_hc_trace_attached.exchange(true)) {
        if (set_lvl) (void)set_lvl(4);
        set_cb(&vcpe_hc_trace_cb);
        append_auth_trace("HCTrace client callback attached");
    }
}
#endif

// --- XAL Xbox Live Profile Hooks (Auto Gamertag + Gamerpic!) ---

int32_t hooked_xal_get_gamertag(void* user, int component, size_t size, char* gamertag, size_t* used) {
    auto orig = g_xal_tag_hook.trampoline<XalGetGamertagFn>();
    int32_t hr = orig ? orig(user, component, size, gamertag, used) : -1;
    if (hr == 0 && gamertag && gamertag[0] != '\0') {
        api_set_game_profile_name(gamertag);
        bool trace_it = false;
        {
            std::lock_guard<std::mutex> lock(g_auth_trace_mu);
            if (g_last_traced_gt != gamertag) {
                g_last_traced_gt = gamertag;
                trace_it = true;
            }
        }
        if (trace_it) {
            append_auth_trace("XalUserGetGamertag ok: %.48s", gamertag);
        }
    }
    return hr;
}

#if defined(__ANDROID__) && defined(__aarch64__)
int32_t hooked_xal_silent_result(void* async, void** new_user) {
    auto orig = g_xal_silent_res_hook.trampoline<XalUserResFn>();
    int32_t hr = orig ? orig(async, new_user) : -1;
    append_auth_trace("XalTryAddDefaultUserSilentlyResult hr=0x%08x user=%d",
                      static_cast<unsigned>(hr), (new_user && *new_user) ? 1 : 0);
    return hr;
}

int32_t hooked_xal_ui_result(void* async, void** new_user) {
    auto orig = g_xal_ui_res_hook.trampoline<XalUserResFn>();
    int32_t hr = orig ? orig(async, new_user) : -1;
    append_auth_trace("XalAddUserWithUiResult hr=0x%08x user=%d",
                      static_cast<unsigned>(hr), (new_user && *new_user) ? 1 : 0);
    return hr;
}

int32_t hooked_xal_create_global_state(const void* args, void* queue) {
    append_auth_trace("XalCreateGlobalState enter(args=%p q=%p)", args, queue);
    auto orig = g_xal_create_state_hook.trampoline<XalCreateGlobalStateFn>();
    int32_t hr = orig ? orig(args, queue) : -1;
    append_auth_trace("XalCreateGlobalState exit -> hr=0x%08x", static_cast<unsigned>(hr));
    return hr;
}

int32_t hooked_xal_storage_handlers(void* queue, const void* handlers) {
    auto orig = g_xal_storage_handlers_hook.trampoline<XalSetHandlersFn>();
    int32_t hr = orig ? orig(queue, handlers) : -1;
    append_auth_trace("XalPlatformStorageSetEventHandlers -> hr=0x%08x", static_cast<unsigned>(hr));
    return hr;
}

int32_t hooked_xal_remote_handlers(void* queue, const void* handlers) {
    auto orig = g_xal_remote_handlers_hook.trampoline<XalSetHandlersFn>();
    int32_t hr = orig ? orig(queue, handlers) : -1;
    append_auth_trace("XalPlatformRemoteConnectSetEventHandlers -> hr=0x%08x", static_cast<unsigned>(hr));
    return hr;
}

int32_t hooked_xbl_initialize(const void* args) {
    auto orig = g_xbl_init_hook.trampoline<XblInitFn>();
    int32_t hr = orig ? orig(args) : -1;
    append_auth_trace("XblInitialize(args=%p) -> hr=0x%08x", args, static_cast<unsigned>(hr));
    return hr;
}

int32_t hooked_xal_cleanup_async(void* async) {
    auto orig = g_xal_cleanup_hook.trampoline<XalCleanupAsyncFn>();
    int32_t hr = orig ? orig(async) : -1;
    append_auth_trace("XalCleanupAsync -> hr=0x%08x", static_cast<unsigned>(hr));
    return hr;
}

int32_t hooked_xal_exception_to_result(const void* ex, const char* func, const char* file, uint32_t line) {
    int32_t hr = -1;
    const char* what_str = "";
    if (ex) {
        hr = *reinterpret_cast<const int32_t*>(reinterpret_cast<const uint8_t*>(ex) + 8);
        auto vtbl = *reinterpret_cast<void* const* const*>(ex);
        if (vtbl && vtbl[2]) {
            const char* w = reinterpret_cast<const char* (*)(const void*)>(vtbl[2])(ex);
            if (w) what_str = w;
        }
    }
    append_auth_trace("XalException hr=0x%08x func=%.48s line=%u what=%.120s",
                      static_cast<unsigned>(hr), func ? func : "?",
                      static_cast<unsigned>(line), what_str);
    auto orig = g_xal_exc_hook.trampoline<XalExceptionToResultFn>();
    return orig ? orig(ex, func, file, line) : hr;
}
#endif

#if defined(__ANDROID__)
void decode_and_store_image_jni(const uint8_t* data, size_t len) {
    if (!data || len < 16 || len > 512 * 1024) return;
    JavaVM* vm = nullptr;
    jclass cls = nullptr;
    jmethodID mid = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_jni_mu);
        vm = g_jvm; cls = g_bridge_cls; mid = g_decode_mid;
    }
    if (!vm || !cls || !mid) return;
    JNIEnv* env = nullptr;
    bool attached = false;
    if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK || !env) {
        if (vm->AttachCurrentThread(&env, nullptr) != JNI_OK || !env) return;
        attached = true;
    }
    jbyteArray raw = env->NewByteArray(static_cast<jsize>(len));
    if (raw) {
        env->SetByteArrayRegion(raw, 0, static_cast<jsize>(len), reinterpret_cast<const jbyte*>(data));
        auto out_arr = static_cast<jbyteArray>(env->CallStaticObjectMethod(cls, mid, raw));
        if (!env->ExceptionCheck() && out_arr && env->GetArrayLength(out_arr) == static_cast<jsize>(kAvatarRgbaBytes)) {
            std::vector<uint8_t> rgba32(kAvatarRgbaBytes);
            env->GetByteArrayRegion(out_arr, 0, static_cast<jsize>(kAvatarRgbaBytes), reinterpret_cast<jbyte*>(rgba32.data()));
            (void)api_set_local_avatar_rgba32(rgba32.data(), rgba32.size());
        }
        if (out_arr) env->DeleteLocalRef(out_arr);
        env->DeleteLocalRef(raw);
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (attached) vm->DetachCurrentThread();
}
#endif

int32_t hooked_xal_get_gamerpic_result(void* async, size_t buf_size, void* buffer, size_t* used) {
    auto orig = g_xal_pic_hook.trampoline<XalGetGamerPicResFn>();
    int32_t hr = orig ? orig(async, buf_size, buffer, used) : -1;
#if defined(__ANDROID__)
    if (hr == 0 && buffer) {
        size_t sz = (used && *used > 0) ? *used : buf_size;
        if (sz >= 16 && sz <= 512 * 1024) {
            const auto* b = static_cast<const uint8_t*>(buffer);
            bool is_png = (b[0] == 0x89 && b[1] == 0x50 && b[2] == 0x4E && b[3] == 0x47);
            bool is_jpg = (b[0] == 0xFF && b[1] == 0xD8 && b[2] == 0xFF);
            bool is_webp = (sz > 12 && std::memcmp(b, "RIFF", 4) == 0 && std::memcmp(b + 8, "WEBP", 4) == 0);
            if (is_png || is_jpg || is_webp) {
                std::vector<uint8_t> copy(b, b + sz);
                enqueue_async([copy = std::move(copy)]() { decode_and_store_image_jni(copy.data(), copy.size()); });
            }
        }
    }
#else
    (void)buf_size; (void)buffer; (void)used;
#endif
    return hr;
}

#if defined(__ANDROID__) && defined(__aarch64__)
// Bypass Google Play Integrity error rejection when running under com.vcpe.app
// (matches LeviLauncher's MainActivity.requestIntegrityToken UUID fallback).
void hooked_set_integrity_error(JNIEnv* env, jobject thiz, jstring err_msg) {
    if (err_msg && env) {
        const char* p = env->GetStringUTFChars(err_msg, nullptr);
        if (p) {
            append_auth_trace("PlayIntegrity suppressed: %.180s", p);
            env->ReleaseStringUTFChars(err_msg, p);
        }
    }
    if (g_orig_set_integrity_token && env) {
        uint64_t r1 = static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
        uint64_t r2 = r1 ^ (static_cast<uint64_t>(::getpid()) * 2654435761ull);
        char uuid[40];
        std::snprintf(uuid, sizeof(uuid), "%08x-%04x-4%03x-%04x-%012llx",
                      static_cast<unsigned>(r1 & 0xFFFFFFFFu),
                      static_cast<unsigned>((r1 >> 32) & 0xFFFFu),
                      static_cast<unsigned>((r1 >> 48) & 0x0FFFu),
                      static_cast<unsigned>(0x8000u | ((r2 >> 48) & 0x3FFFu)),
                      static_cast<unsigned long long>(r2 & 0xFFFFFFFFFFFFull));
        jstring tok = env->NewStringUTF(uuid);
        if (tok) {
            g_orig_set_integrity_token(env, thiz, tok);
            env->DeleteLocalRef(tok);
        }
        return;
    }
    auto orig = g_integrity_err_hook.trampoline<NativeSetIntegrityStrFn>();
    if (orig) orig(env, thiz, err_msg);
}
#endif

// --- Dual Render Hook (SwappyGL::swap + eglSwapBuffers GOT) & Input Hook ---

void render_vcpe_overlay(void* dpy, void* surface) {
    if (ui_hooks_disabled_by_env()) return;
    int w = 0, h = 0;
    if (!g_egl_query_surface) {
        g_egl_query_surface = reinterpret_cast<EglQuerySurfaceFn>(::dlsym(RTLD_DEFAULT, "eglQuerySurface"));
        if (!g_egl_query_surface) {
            if (void* eh = ::dlopen("libEGL.so", RTLD_NOLOAD | RTLD_LAZY)) {
                g_egl_query_surface = reinterpret_cast<EglQuerySurfaceFn>(::dlsym(eh, "eglQuerySurface"));
                ::dlclose(eh);
            }
        }
    }
    if (g_egl_query_surface && dpy && surface) {
        int qw = 0, qh = 0;
        if (g_egl_query_surface(dpy, surface, 0x3057, &qw) &&
            g_egl_query_surface(dpy, surface, 0x3056, &qh) && qw > 0 && qh > 0) {
            w = qw; h = qh;
        }
    }
    if (w <= 0 || h <= 0) {
        using GlGetIntFn = void (*)(unsigned int, int*);
        static GlGetIntFn p = reinterpret_cast<GlGetIntFn>(::dlsym(RTLD_DEFAULT, "glGetIntegerv"));
        if (p) { int vp[4]{}; p(0x0BA2, vp); if (vp[2] > 0 && vp[3] > 0) { w = vp[2]; h = vp[3]; } }
    }
    if (w > 0 && h > 0) {
        g_viewport_w.store(w); g_viewport_h.store(h);
        g_ui.render(w, h, make_snapshot());
    }
}

bool hooked_swappy_swap(void* dpy, void* surface) {
    auto orig = g_swappy_swap_hook.trampoline<SwappySwapFn>();
    bool did = false;
    if (!t_in_vcpe_swap) { t_in_vcpe_swap = true; did = true; render_vcpe_overlay(dpy, surface); }
    bool ok = orig ? orig(dpy, surface) : true;
    if (did) t_in_vcpe_swap = false;
    return ok;
}

unsigned int hooked_egl_swap(void* dpy, void* surface) {
    bool did = false;
    if (!t_in_vcpe_swap) { t_in_vcpe_swap = true; did = true; render_vcpe_overlay(dpy, surface); }
    unsigned int ok = g_orig_egl_swap_buffers ? g_orig_egl_swap_buffers(dpy, surface) : 1u;
    if (did) t_in_vcpe_swap = false;
    return ok;
}

ABAndroidInputBuffer* hooked_swap_input(void* app) {
    auto orig = g_swap_input_hook.trampoline<SwapInputBuffersFn>();
    ABAndroidInputBuffer* buf = orig ? orig(app) : nullptr;
    if (!buf || ui_hooks_disabled_by_env()) return buf;

    const int vp_w = g_viewport_w.load(), vp_h = g_viewport_h.load();
    const int vw = g_view_w.load(), vh = g_view_h.load();
    const float sx = (vw > 0 && vp_w > 0) ? (static_cast<float>(vp_w) / static_cast<float>(vw)) : 1.0f;
    const float sy = (vh > 0 && vp_h > 0) ? (static_cast<float>(vp_h) / static_cast<float>(vh)) : 1.0f;
    const auto snap = make_snapshot();

    if (buf->motionEvents && buf->motionEventsCount > 0 && vp_w > 0 && vp_h > 0) {
        bool consumed = g_ui.is_panel_open();
        for (uint64_t i = 0; i < buf->motionEventsCount; ++i) {
            const uint8_t* ev = buf->motionEvents + i * kGameActivityMotionEventSize;
            int32_t action = 0; uint32_t ptr_count = 0;
            std::memcpy(&action, ev + 0x08, sizeof(action));
            std::memcpy(&ptr_count, ev + 0x38, sizeof(ptr_count));
            if (ptr_count == 0) continue;
            uint32_t pidx = 0; int masked = action & 0xFF;
            if (masked == 5 || masked == 6) {
                uint32_t cand = static_cast<uint32_t>((action >> 8) & 0xFF);
                if (cand < ptr_count) pidx = cand;
            }
            const size_t base = 0x3C + static_cast<size_t>(pidx) * kGameActivityPointerAxesSize;
            float px = 0.0f, py = 0.0f;
            std::memcpy(&px, ev + base + 0x08, sizeof(px));
            std::memcpy(&py, ev + base + 0x0C, sizeof(py));
            if (g_ui.on_motion_event(action, px * sx, py * sy, vp_w, vp_h, snap)) consumed = true;
        }
        if (consumed) {
            if (g_clear_motion_events) g_clear_motion_events(buf);
            else buf->motionEventsCount = 0;
        }
    }

    if (buf->keyEvents && buf->keyEventsCount > 0) {
        bool consumed = g_ui.is_panel_open();
        for (uint64_t i = 0; i < buf->keyEventsCount; ++i) {
            const uint8_t* ev = buf->keyEvents + i * kGameActivityKeyEventSize;
            int32_t action = 0, meta = 0, keycode = 0, uchar = 0;
            std::memcpy(&action, ev + 0x08, sizeof(action));
            std::memcpy(&meta, ev + 0x24, sizeof(meta));
            std::memcpy(&keycode, ev + 0x30, sizeof(keycode));
            std::memcpy(&uchar, ev + 0x38, sizeof(uchar));
            if (g_ui.on_key_event(action, keycode, uchar, (meta & 1) != 0)) consumed = true;
        }
        if (consumed) {
            if (g_clear_key_events) g_clear_key_events(buf);
            else buf->keyEventsCount = 0;
        }
    }
    return buf;
}

bool write_got_slot(EglSwapBuffersFn* slot, EglSwapBuffersFn fn) {
    if (!slot) return false;
    long ps = ::sysconf(_SC_PAGESIZE);
    if (ps <= 0) ps = 4096;
    uintptr_t a = reinterpret_cast<uintptr_t>(slot);
    uintptr_t start = a & ~static_cast<uintptr_t>(ps - 1);
    uintptr_t end = (a + sizeof(void*) + ps - 1) & ~static_cast<uintptr_t>(ps - 1);
    if (::mprotect(reinterpret_cast<void*>(start), static_cast<size_t>(end - start), PROT_READ | PROT_WRITE) != 0) return false;
    *slot = fn;
    ::mprotect(reinterpret_cast<void*>(start), static_cast<size_t>(end - start), PROT_READ);
    return true;
}

bool install_egl_got_hook() {
    if (g_egl_got_slot) return true;
    uintptr_t base = alphabedrock::get_symbol_module_base("android_app_swap_input_buffers");
    if (!base) return false;
    const auto* ehdr = reinterpret_cast<const Elf64_Ehdr*>(base);
    if (std::memcmp(ehdr->e_ident, ELFMAG, SELFMAG) != 0 || ehdr->e_ident[EI_CLASS] != ELFCLASS64) return false;
    const auto* phdrs = reinterpret_cast<const Elf64_Phdr*>(base + ehdr->e_phoff);
    uintptr_t min_va = ~uintptr_t{0}, max_va = 0;
    const Elf64_Dyn* dyn = nullptr;
    for (Elf64_Half i = 0; i < ehdr->e_phnum; ++i) {
        if (phdrs[i].p_type == PT_LOAD) {
            min_va = std::min(min_va, static_cast<uintptr_t>(phdrs[i].p_vaddr));
            max_va = std::max(max_va, static_cast<uintptr_t>(phdrs[i].p_vaddr + phdrs[i].p_memsz));
        }
    }
    if (min_va == ~uintptr_t{0}) min_va = 0;
    const uintptr_t load_bias = base - min_va, map_end = load_bias + max_va;
    for (Elf64_Half i = 0; i < ehdr->e_phnum; ++i) {
        if (phdrs[i].p_type == PT_DYNAMIC) { dyn = reinterpret_cast<const Elf64_Dyn*>(load_bias + phdrs[i].p_vaddr); break; }
    }
    if (!dyn) return false;
    auto to_ptr = [load_bias, map_end](uintptr_t v) -> uintptr_t { return !v ? 0 : ((v >= load_bias && v < map_end) ? v : (load_bias + v)); };
    uintptr_t jmprel = 0, symtab = 0, strtab = 0; size_t pltrelsz = 0;
    for (const Elf64_Dyn* d = dyn; d->d_tag != DT_NULL; ++d) {
        if (d->d_tag == DT_JMPREL) jmprel = to_ptr(static_cast<uintptr_t>(d->d_un.d_ptr));
        else if (d->d_tag == DT_PLTRELSZ) pltrelsz = static_cast<size_t>(d->d_un.d_val);
        else if (d->d_tag == DT_SYMTAB) symtab = to_ptr(static_cast<uintptr_t>(d->d_un.d_ptr));
        else if (d->d_tag == DT_STRTAB) strtab = to_ptr(static_cast<uintptr_t>(d->d_un.d_ptr));
    }
    if (!jmprel || !pltrelsz || !symtab || !strtab) return false;
#if defined(__aarch64__)
    constexpr uint32_t kJumpSlot = 1026;
#else
    constexpr uint32_t kJumpSlot = 7;
#endif
    const auto* relas = reinterpret_cast<const Elf64_Rela*>(jmprel);
    const auto* syms = reinterpret_cast<const Elf64_Sym*>(symtab);
    const char* strs = reinterpret_cast<const char*>(strtab);
    for (size_t i = 0; i < pltrelsz / sizeof(Elf64_Rela); ++i) {
        if (static_cast<uint32_t>(ELF64_R_TYPE(relas[i].r_info)) != kJumpSlot) continue;
        if (std::strcmp(strs + syms[ELF64_R_SYM(relas[i].r_info)].st_name, "eglSwapBuffers") != 0) continue;
        auto* slot = reinterpret_cast<EglSwapBuffersFn*>(load_bias + relas[i].r_offset);
        EglSwapBuffersFn orig = *slot ? *slot : reinterpret_cast<EglSwapBuffersFn>(::dlsym(RTLD_DEFAULT, "eglSwapBuffers"));
        g_orig_egl_swap_buffers = orig;
        if (write_got_slot(slot, &hooked_egl_swap)) { g_egl_got_slot = slot; return true; }
        return false;
    }
    return false;
}

bool try_install_game_hooks() {
    bool got_ok = g_egl_got_slot || install_egl_got_hook();
    bool swappy_ok = g_swappy_swap_hook.is_installed();
    bool tag_ok = g_xal_tag_hook.is_installed();
    bool pic_ok = g_xal_pic_hook.is_installed();
#if defined(__aarch64__)
    if (!swappy_ok) {
        if (void* s = alphabedrock::resolve_symbol("_ZN6swappy8SwappyGL4swapEPvS1_"))
            swappy_ok = g_swappy_swap_hook.install(s, reinterpret_cast<void*>(&hooked_swappy_swap), 16);
    }
    if (!tag_ok) {
        if (void* s = alphabedrock::resolve_symbol("XalUserGetGamertag"))
            tag_ok = g_xal_tag_hook.install(s, reinterpret_cast<void*>(&hooked_xal_get_gamertag), 16);
    }
    if (!pic_ok) {
        if (void* s = alphabedrock::resolve_symbol("XalUserGetGamerPictureResult"))
            pic_ok = g_xal_pic_hook.install(s, reinterpret_cast<void*>(&hooked_xal_get_gamerpic_result), 16);
    }
#if defined(__ANDROID__)
    bool silent_ok = g_xal_silent_res_hook.is_installed();
    bool ui_ok = g_xal_ui_res_hook.is_installed();
    if (!silent_ok) {
        if (void* s = alphabedrock::resolve_symbol("XalTryAddDefaultUserSilentlyResult")) {
            silent_ok = g_xal_silent_res_hook.install(s, reinterpret_cast<void*>(&hooked_xal_silent_result), 16);
        }
    }
    if (!ui_ok) {
        if (void* s = alphabedrock::resolve_symbol("XalAddUserWithUiResult")) {
            ui_ok = g_xal_ui_res_hook.install(s, reinterpret_cast<void*>(&hooked_xal_ui_result), 16);
        }
    }
    bool xal_stor_ok = g_xal_storage_handlers_hook.is_installed();
    bool xal_rc_ok = g_xal_remote_handlers_hook.is_installed();
    bool xal_init_ok = g_xal_create_state_hook.is_installed();
    bool xbl_init_ok = g_xbl_init_hook.is_installed();
    bool xal_cln_ok = g_xal_cleanup_hook.is_installed();
    bool xal_exc_ok = g_xal_exc_hook.is_installed();
    if (!xal_stor_ok) {
        if (void* s = alphabedrock::resolve_symbol("XalPlatformStorageSetEventHandlers")) {
            xal_stor_ok = g_xal_storage_handlers_hook.install(s, reinterpret_cast<void*>(&hooked_xal_storage_handlers), 16);
        }
    }
    if (!xal_rc_ok) {
        if (void* s = alphabedrock::resolve_symbol("XalPlatformRemoteConnectSetEventHandlers")) {
            xal_rc_ok = g_xal_remote_handlers_hook.install(s, reinterpret_cast<void*>(&hooked_xal_remote_handlers), 16);
        }
    }
    if (!xal_init_ok) {
        if (void* s = alphabedrock::resolve_symbol("_ZN3Xal5State17CreateGlobalStateEPK14XalAndroidArgsP16XTaskQueueObject")) {
            xal_init_ok = g_xal_create_state_hook.install(s, reinterpret_cast<void*>(&hooked_xal_create_global_state), 16);
        }
    }
    if (!xbl_init_ok) {
        if (void* s = alphabedrock::resolve_symbol("XblInitialize")) {
            xbl_init_ok = g_xbl_init_hook.install(s, reinterpret_cast<void*>(&hooked_xbl_initialize), 16);
        }
    }
    if (!xal_cln_ok) {
        if (void* s = alphabedrock::resolve_symbol("XalCleanupAsync")) {
            xal_cln_ok = g_xal_cleanup_hook.install(s, reinterpret_cast<void*>(&hooked_xal_cleanup_async), 16);
        }
    }
    if (!xal_exc_ok) {
        if (void* s = alphabedrock::resolve_symbol("_ZN3Xal6Detail20XalExceptionToResultERKNS_9ExceptionEPKcS5_j")) {
            xal_exc_ok = g_xal_exc_hook.install(s, reinterpret_cast<void*>(&hooked_xal_exception_to_result), 16);
        }
    }
    if (!g_orig_set_integrity_token) {
        g_orig_set_integrity_token = reinterpret_cast<NativeSetIntegrityStrFn>(
            alphabedrock::resolve_symbol("Java_com_mojang_minecraftpe_MainActivity_nativeSetIntegrityToken"));
    }
    if (!g_integrity_err_hook.is_installed()) {
        if (void* s = alphabedrock::resolve_symbol("Java_com_mojang_minecraftpe_MainActivity_nativeSetIntegrityTokenErrorMessage")) {
            (void)g_integrity_err_hook.install(s, reinterpret_cast<void*>(&hooked_set_integrity_error), 16);
        }
    }
    attach_xal_trace_capture();
#endif
#endif
    if (!g_clear_motion_events) g_clear_motion_events = reinterpret_cast<ClearEventsFn>(alphabedrock::resolve_symbol("android_app_clear_motion_events"));
    if (!g_clear_key_events) g_clear_key_events = reinterpret_cast<ClearEventsFn>(alphabedrock::resolve_symbol("android_app_clear_key_events"));
    bool input_ok = g_swap_input_hook.is_installed();
    if (!input_ok) {
        if (void* s = alphabedrock::resolve_symbol("android_app_swap_input_buffers")) {
#if defined(__aarch64__)
            input_ok = g_swap_input_hook.install(s, reinterpret_cast<void*>(&hooked_swap_input), 16);
#else
            input_ok = g_swap_input_hook.install(s, reinterpret_cast<void*>(&hooked_swap_input), 15);
#endif
        }
    }
    char msg[240];
#if defined(__aarch64__) && defined(__ANDROID__)
    std::snprintf(msg, sizeof(msg),
                  "VCPE hooks: swappy=%d egl=%d input=%d xal_tag=%d xal_pic=%d xal_sil=%d xal_ui=%d xal_stor=%d xal_rc=%d xal_init=%d xbl_init=%d xal_cln=%d xal_exc=%d",
                  swappy_ok ? 1 : 0, got_ok ? 1 : 0, input_ok ? 1 : 0, tag_ok ? 1 : 0, pic_ok ? 1 : 0,
                  silent_ok ? 1 : 0, ui_ok ? 1 : 0, xal_stor_ok ? 1 : 0, xal_rc_ok ? 1 : 0,
                  xal_init_ok ? 1 : 0, xbl_init_ok ? 1 : 0, xal_cln_ok ? 1 : 0, xal_exc_ok ? 1 : 0);
    if (!g_hooks_traced.exchange(true)) {
        append_auth_trace("%s", msg);
    } else {
        log_msg(msg);
    }
#else
    std::snprintf(msg, sizeof(msg), "VCPE hooks: swappy=%d egl=%d input=%d xal_tag=%d xal_pic=%d",
                  swappy_ok ? 1 : 0, got_ok ? 1 : 0, input_ok ? 1 : 0, tag_ok ? 1 : 0, pic_ok ? 1 : 0);
    log_msg(msg);
#endif
    return (got_ok || swappy_ok) && input_ok;
}

void init_internal(const char* config_dir, const char* ext_dir) {
    std::lock_guard<std::mutex> lock(g_init_mutex);
    if (g_initialized.load()) return;
    (void)std::signal(SIGPIPE, SIG_IGN);

    VoiceConfig cfg = load_config(config_dir, ext_dir);
    {
        std::lock_guard<std::mutex> lock(g_auth_trace_mu);
        g_auth_trace_path = cfg.config_dir + "/vcpe_auth_trace.log";
    }
    load_servers(cfg.servers_path);
    load_cached_avatar(cfg.avatar_cache_path);
    {
        std::lock_guard<std::mutex> st(g_state_mutex);
        g_config = cfg;
        g_game_username = cfg.username;
        g_mic_muted.store(cfg.mic_muted ? 1 : 0);
        g_deafened.store(cfg.deafened ? 1 : 0);
        g_noise_suppression.store(cfg.noise_suppression ? 1 : 0);
        g_status_line = "Disconnected";
        g_audio_backend_status = is_real_android_runtime() ? "AAudio 48kHz + RNNoise" : "PulseAudio + RNNoise";
    }

    vcpe_ui::UiCallbacks cbs;
    cbs.on_connect = [](const std::string& ip, int port) {
        enqueue_async([ip, port]() { api_connect(ip.c_str(), port, nullptr); });
    };
    cbs.on_disconnect = []() { enqueue_async([]() { api_disconnect(); }); };
    cbs.on_set_mic_muted = [](bool m) { api_set_mic_muted(m ? 1 : 0); };
    cbs.on_set_deafened = [](bool d) { api_set_deafened(d ? 1 : 0); };
    cbs.on_set_noise_suppression = [](bool e) { api_set_noise_suppression(e ? 1 : 0); };
    cbs.on_set_loopback = [](bool e) { api_set_loopback(e ? 1 : 0); };
    cbs.on_scan_lan = []() { api_trigger_lan_scan(); };
    cbs.on_add_server = [](const std::string& nm, const std::string& ip, int port) { (void)api_add_saved_server(nm.c_str(), ip.c_str(), port); };
    cbs.on_remove_server = [](int idx) { (void)api_remove_saved_server(idx); };
    cbs.on_start_lan = [](const std::string& rn, int port) { enqueue_async([rn, port]() { (void)api_start_lan_server(rn.c_str(), port); }); };
    cbs.on_stop_lan = []() { enqueue_async([]() { api_stop_lan_server(); }); };
    cbs.on_join_tunnel = [](const std::string& addr, const std::string& code) {
        g_connecting.store(1);
        {
            std::lock_guard<std::mutex> lock(g_tunnel_state_mu);
            g_tunnel_guest_status = "CONNECTING TO " + addr + "...";
        }
        {
            std::lock_guard<std::mutex> lock(g_state_mutex);
            g_status_line = "Tunnel: Connecting to " + addr + "...";
        }
#if defined(__ANDROID__)
        enqueue_async([addr, code]() { call_java_tunnel_join(addr, code); });
#else
        (void)addr; (void)code;
#endif
    };
    cbs.on_leave_tunnel = []() {
#if defined(__ANDROID__)
        enqueue_async([]() {
            jmethodID mid = nullptr;
            { std::lock_guard<std::mutex> lock(g_jni_mu); mid = g_leave_tun_mid; }
            call_java_tunnel_void(mid);
        });
#endif
    };
    cbs.on_scan_tunnels = []() {
        api_trigger_lan_scan();
#if defined(__ANDROID__)
        enqueue_async([]() {
            jmethodID mid = nullptr;
            { std::lock_guard<std::mutex> lock(g_jni_mu); mid = g_scan_tun_mid; }
            call_java_tunnel_void(mid);
        });
#endif
    };
    cbs.on_start_host_tunnel = [](const std::string& rn, int port, bool is_priv, const std::string& code6) {
        {
            std::lock_guard<std::mutex> lock(g_tunnel_state_mu);
            g_tunnel_host_starting = true;
        }
#if defined(__ANDROID__)
        enqueue_async([rn, port, is_priv, code6]() { call_java_tunnel_start_host(rn, port, is_priv, code6); });
#else
        (void)rn; (void)port; (void)is_priv; (void)code6;
#endif
    };
    cbs.on_stop_host_tunnel = []() {
#if defined(__ANDROID__)
        enqueue_async([]() {
            jmethodID mid = nullptr;
            { std::lock_guard<std::mutex> lock(g_jni_mu); mid = g_stop_host_tun_mid; }
            call_java_tunnel_void(mid);
        });
#else
        enqueue_async([]() { api_stop_tunnel_bridge(); });
#endif
    };
    g_ui.set_callbacks(std::move(cbs));

    g_async_stop.store(false);
    g_async_worker = std::thread(async_worker_loop);
    g_lan_stop.store(false);
    g_lan_worker = std::thread(lan_discovery_loop);

    g_initialized.store(true);
    log_msg("VCPE OreUI internal API v2.0.0 initialized.");
}

void attach_hooks_internal() {
    if (ui_hooks_disabled_by_env()) return;
    if (!try_install_game_hooks() && !g_hook_worker.joinable()) {
        g_hook_stop.store(false);
        g_hook_worker = std::thread([]() {
            for (int i = 0; i < 40 && !g_hook_stop.load(); ++i) {
                if (try_install_game_hooks()) return;
                std::this_thread::sleep_for(std::chrono::milliseconds(250));
            }
        });
    }
    // If host already started a Tunnel from the launcher before hitting PLAY, auto-join their own room!
    bool tunnel_live = false;
    {
        std::lock_guard<std::mutex> lock(g_tunnel_state_mu);
        tunnel_live = g_tunnel_host_live;
    }
    if (tunnel_live && g_lan_server.is_running() && !g_connected.load() && !g_connecting.load()) {
        int port = static_cast<int>(g_lan_server.port());
        enqueue_async([port]() { api_connect("127.0.0.1", port, nullptr); });
    }
}

void shutdown_internal() {
    std::lock_guard<std::mutex> lock(g_init_mutex);
    if (!g_initialized.load()) return;
    g_ws_tunnel.stop();
    g_lan_server.stop();
    g_hook_stop.store(true);
    if (g_hook_worker.joinable()) g_hook_worker.join();
    if (g_egl_got_slot && g_orig_egl_swap_buffers) (void)write_got_slot(g_egl_got_slot, g_orig_egl_swap_buffers);
    g_egl_got_slot = nullptr; g_orig_egl_swap_buffers = nullptr;
    g_swappy_swap_hook.uninstall();
    g_swap_input_hook.uninstall();
    g_xal_tag_hook.uninstall();
    g_xal_pic_hook.uninstall();
#if defined(__ANDROID__) && defined(__aarch64__)
    g_xal_silent_res_hook.uninstall();
    g_xal_ui_res_hook.uninstall();
    g_xal_create_state_hook.uninstall();
    g_xal_storage_handlers_hook.uninstall();
    g_xal_remote_handlers_hook.uninstall();
    g_xbl_init_hook.uninstall();
    g_xal_cleanup_hook.uninstall();
    g_xal_exc_hook.uninstall();
    g_integrity_err_hook.uninstall();
#endif
    g_async_stop.store(true);
    g_async_cv.notify_all();
    if (g_async_worker.joinable()) g_async_worker.join();
    g_lan_stop.store(true);
    if (g_lan_worker.joinable()) g_lan_worker.join();
    api_disconnect();
    g_spk_stop.store(true);
    g_jitter_buf.clear();
    if (g_spk_worker.joinable()) g_spk_worker.join();
    g_mic_stop.store(true);
    if (g_mic_worker.joinable()) g_mic_worker.join();
    kAudioApi.close_all();
    g_initialized.store(false);
}

}  // namespace

extern "C" {

VCPE_PUBLIC const VcpeVoiceAPI* vcpe_get_api(void) { return &kVoiceApi; }
VCPE_PUBLIC int vcpe_init_c(const char* config_dir) { init_internal(config_dir, nullptr); return 0; }
VCPE_PUBLIC int vcpe_attach_hooks_c(void) { attach_hooks_internal(); return 0; }
VCPE_PUBLIC void vcpe_shutdown_c(void) { shutdown_internal(); }
VCPE_PUBLIC int vcpe_ui_get_icon_center_c(int vp_w, int vp_h, float* out_x, float* out_y) { return g_ui.get_icon_center(vp_w, vp_h, out_x, out_y) ? 0 : -1; }
VCPE_PUBLIC int vcpe_ui_get_element_center_c(const char* name, int vp_w, int vp_h, float* out_x, float* out_y) { return g_ui.get_element_center(name, vp_w, vp_h, make_snapshot(), out_x, out_y) ? 0 : -1; }
VCPE_PUBLIC int vcpe_ui_motion_c(int action, float x, float y, int vp_w, int vp_h) { return api_ui_motion_event(action, x, y, vp_w, vp_h); }
VCPE_PUBLIC int vcpe_ui_key_c(int action, int keycode, int unicode_char, int shift) { return api_ui_key_event(action, keycode, unicode_char, shift); }
VCPE_PUBLIC size_t vcpe_get_snapshot_json_c(char* out_buf, size_t out_cap) { return api_get_snapshot_json(out_buf, out_cap); }
VCPE_PUBLIC int vcpe_start_tunnel_bridge_c(const char* room_name, int udp_port, int is_private, const char* code6) {
    return api_start_tunnel_bridge(room_name, udp_port, is_private, code6);
}
VCPE_PUBLIC void vcpe_stop_tunnel_bridge_c(void) { api_stop_tunnel_bridge(); }
VCPE_PUBLIC int vcpe_get_lan_port_c(void) { return static_cast<int>(g_lan_server.port()); }
VCPE_PUBLIC int vcpe_is_tunnel_bridge_running_c(void) { return g_ws_tunnel.is_running() ? 1 : 0; }
VCPE_PUBLIC void vcpe_set_noise_suppression_c(int enabled) { api_set_noise_suppression(enabled); }
VCPE_PUBLIC int vcpe_get_noise_suppression_c(void) { return g_noise_suppression.load(); }
VCPE_PUBLIC int vcpe_test_denoise_frame_c(const int16_t* in480, int16_t* out480, float* out_vad) {
    if (!in480 || !out480) return -1;
    DenoiseState* st = rnnoise_create(nullptr);
    if (!st) return -1;
    float tmp[480];
    for (int i = 0; i < 480; ++i) tmp[i] = static_cast<float>(in480[i]);
    // Warm up 10 frames so RNNoise noise estimator converges on steady noise tests
    float vad = 0.0f;
    for (int k = 0; k < 10; ++k) {
        for (int i = 0; i < 480; ++i) tmp[i] = static_cast<float>(in480[i]);
        vad = rnnoise_process_frame(st, tmp, tmp);
    }
    for (int i = 0; i < 480; ++i) {
        float v = tmp[i];
        if (v > 32767.0f) v = 32767.0f;
        else if (v < -32768.0f) v = -32768.0f;
        out480[i] = static_cast<int16_t>(v);
    }
    if (out_vad) *out_vad = vad;
    rnnoise_destroy(st);
    return 0;
}
VCPE_PUBLIC int vcpe_test_adpcm_roundtrip_c(const int16_t* in320, int16_t* out320) {
    if (!in320 || !out320) return -1;
    uint8_t enc[256];
    size_t elen = vcpe_audio::ima_adpcm_encode(in320, 320, enc, sizeof(enc));
    if (elen == 0) return -1;
    size_t dlen = vcpe_audio::ima_adpcm_decode(enc, elen, out320, 320);
    return (dlen == 320) ? static_cast<int>(elen) : -1;
}

#if defined(__ANDROID__)
JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void*) {
    std::lock_guard<std::mutex> lock(g_jni_mu);
    g_jvm = vm;
    JNIEnv* env = nullptr;
    if (vm && vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) == JNI_OK && env) {
        if (jclass cls = env->FindClass("com/vcpe/app/VcpeBridge")) {
            g_bridge_cls = static_cast<jclass>(env->NewGlobalRef(cls));
            g_decode_mid = env->GetStaticMethodID(g_bridge_cls, "decodeImageToRgba32", "([B)[B");
            g_join_tun_mid = env->GetStaticMethodID(g_bridge_cls, "onNativeJoinTunnel", "(Ljava/lang/String;Ljava/lang/String;)V");
            g_leave_tun_mid = env->GetStaticMethodID(g_bridge_cls, "onNativeLeaveTunnel", "()V");
            g_scan_tun_mid = env->GetStaticMethodID(g_bridge_cls, "onNativeScanPublicTunnels", "()V");
            g_start_host_tun_mid = env->GetStaticMethodID(g_bridge_cls, "onNativeStartHostTunnel", "(Ljava/lang/String;IZLjava/lang/String;)V");
            g_stop_host_tun_mid = env->GetStaticMethodID(g_bridge_cls, "onNativeStopHostTunnel", "()V");
            env->DeleteLocalRef(cls);
        }
        if (env->ExceptionCheck()) env->ExceptionClear();
    }
    return JNI_VERSION_1_6;
}

JNIEXPORT jint JNICALL Java_com_vcpe_app_VcpeBridge_nativeInitVcpe(JNIEnv* env, jclass, jstring cfg_j, jstring ext_j) {
    std::string cfg, ext;
    if (cfg_j) { const char* p = env->GetStringUTFChars(cfg_j, nullptr); if (p) { cfg = p; env->ReleaseStringUTFChars(cfg_j, p); } }
    if (ext_j) { const char* p = env->GetStringUTFChars(ext_j, nullptr); if (p) { ext = p; env->ReleaseStringUTFChars(ext_j, p); } }
    init_internal(cfg.c_str(), ext.c_str());
    return static_cast<jint>(VCPE_API_VERSION);
}

JNIEXPORT void JNICALL Java_com_vcpe_app_VcpeBridge_nativeAttachGameHooks(JNIEnv*, jclass) {
    attach_hooks_internal();
}

JNIEXPORT void JNICALL Java_com_vcpe_app_VcpeBridge_nativeSetDisplayMetrics(JNIEnv*, jclass, jint vw, jint vh) {
    if (vw > 0 && vh > 0) { g_view_w.store(static_cast<int>(vw)); g_view_h.store(static_cast<int>(vh)); }
}

JNIEXPORT jint JNICALL Java_com_vcpe_app_VcpeBridge_nativeStartLanServer(JNIEnv* env, jclass, jstring name_j, jint port) {
    std::string nm = "VCPE LAN Room";
    if (name_j) { const char* p = env->GetStringUTFChars(name_j, nullptr); if (p) { nm = p; env->ReleaseStringUTFChars(name_j, p); } }
    return api_start_lan_server(nm.c_str(), static_cast<int>(port));
}

JNIEXPORT void JNICALL Java_com_vcpe_app_VcpeBridge_nativeStopLanServer(JNIEnv*, jclass) { api_stop_lan_server(); }
JNIEXPORT jboolean JNICALL Java_com_vcpe_app_VcpeBridge_nativeIsLanServerRunning(JNIEnv*, jclass) { return api_is_lan_server_running() ? JNI_TRUE : JNI_FALSE; }
JNIEXPORT jint JNICALL Java_com_vcpe_app_VcpeBridge_nativeGetLanPlayerCount(JNIEnv*, jclass) { return static_cast<jint>(api_lan_server_player_count()); }
JNIEXPORT jint JNICALL Java_com_vcpe_app_VcpeBridge_nativeStartTunnelBridge(
        JNIEnv* env, jclass, jstring name_j, jint udp_port, jboolean is_priv, jstring code_j) {
    std::string nm = "VCPE LAN Room", code;
    if (name_j) { const char* p = env->GetStringUTFChars(name_j, nullptr); if (p) { nm = p; env->ReleaseStringUTFChars(name_j, p); } }
    if (code_j) { const char* p = env->GetStringUTFChars(code_j, nullptr); if (p) { code = p; env->ReleaseStringUTFChars(code_j, p); } }
    return static_cast<jint>(api_start_tunnel_bridge(nm.c_str(), static_cast<int>(udp_port), is_priv ? 1 : 0, code.c_str()));
}
JNIEXPORT void JNICALL Java_com_vcpe_app_VcpeBridge_nativeStopTunnelBridge(JNIEnv*, jclass) {
    api_stop_tunnel_bridge();
}
JNIEXPORT void JNICALL Java_com_vcpe_app_VcpeBridge_nativeSetTunnelState(
        JNIEnv* env, jclass, jboolean host_live, jboolean host_starting, jstring host_url_j, jboolean host_priv, jstring host_code_j,
        jboolean guest_live, jstring guest_label_j, jint guest_port, jstring guest_status_j) {
    auto get_s = [env](jstring js) -> std::string {
        if (!js) return "";
        const char* p = env->GetStringUTFChars(js, nullptr);
        std::string r = p ? p : "";
        if (p) env->ReleaseStringUTFChars(js, p);
        return r;
    };
    api_set_tunnel_state(host_live == JNI_TRUE, host_starting == JNI_TRUE, get_s(host_url_j), host_priv == JNI_TRUE, get_s(host_code_j),
                         guest_live == JNI_TRUE, get_s(guest_label_j), static_cast<int>(guest_port),
                         get_s(guest_status_j));
}
JNIEXPORT void JNICALL Java_com_vcpe_app_VcpeBridge_nativeOnHostTunnelReady(JNIEnv*, jclass, jint udp_port) {
    if (udp_port > 0 && udp_port <= 65535) {
        int p = static_cast<int>(udp_port);
        g_host_tunnel_port.store(p);
        g_ui.set_active_tab(vcpe_ui::VcpeGlUi::TAB_VOICE);
        enqueue_async([p]() { api_connect("127.0.0.1", p, nullptr); });
    }
}
JNIEXPORT void JNICALL Java_com_vcpe_app_VcpeBridge_nativeSetGameProfileName(JNIEnv* env, jclass, jstring name_j) {
    if (!name_j) return;
    const char* p = env->GetStringUTFChars(name_j, nullptr);
    if (p) {
        api_set_game_profile_name(p);
        env->ReleaseStringUTFChars(name_j, p);
    }
}
JNIEXPORT void JNICALL Java_com_vcpe_app_VcpeBridge_nativeSetPublicTunnels(
        JNIEnv* env, jclass, jobjectArray names_j, jobjectArray slugs_j, jintArray players_j, jintArray maxes_j) {
    std::vector<vcpe_ui::UiPublicTunnel> out;
    if (names_j && slugs_j && players_j && maxes_j) {
        jsize n = env->GetArrayLength(slugs_j);
        jint* pl = env->GetIntArrayElements(players_j, nullptr);
        jint* mx = env->GetIntArrayElements(maxes_j, nullptr);
        for (jsize i = 0; i < n && i < 16; ++i) {
            auto jn = static_cast<jstring>(env->GetObjectArrayElement(names_j, i));
            auto js = static_cast<jstring>(env->GetObjectArrayElement(slugs_j, i));
            std::string nm, sl;
            if (jn) { const char* p = env->GetStringUTFChars(jn, nullptr); if (p) { nm = p; env->ReleaseStringUTFChars(jn, p); } env->DeleteLocalRef(jn); }
            if (js) { const char* p = env->GetStringUTFChars(js, nullptr); if (p) { sl = p; env->ReleaseStringUTFChars(js, p); } env->DeleteLocalRef(js); }
            if (!sl.empty()) {
                out.push_back(vcpe_ui::UiPublicTunnel{nm.empty() ? "Public Room" : nm, sl, pl ? pl[i] : 0, (mx && mx[i] > 0) ? mx[i] : 6});
            }
        }
        if (pl) env->ReleaseIntArrayElements(players_j, pl, JNI_ABORT);
        if (mx) env->ReleaseIntArrayElements(maxes_j, mx, JNI_ABORT);
    }
    api_set_public_tunnels(out);
}
JNIEXPORT void JNICALL Java_com_vcpe_app_VcpeBridge_nativeConnectViaTunnel(JNIEnv*, jclass, jint local_port) {
    if (local_port > 0 && local_port <= 65535) {
        int p = static_cast<int>(local_port);
        g_ui.set_active_tab(vcpe_ui::VcpeGlUi::TAB_VOICE);
        enqueue_async([p]() { api_connect("127.0.0.1", p, nullptr); });
    }
}
#endif

}  // extern "C"
