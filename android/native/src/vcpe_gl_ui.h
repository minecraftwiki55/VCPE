#pragma once

#include "vcpe_icons.h"
#include "vcpe_mc_font.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace vcpe_ui {

// --- Self-contained GLES2/GLES3/EGL constants & typedefs (zero link deps) ---

using GLuint = unsigned int;
using GLint = int;
using GLsizei = int;
using GLenum = unsigned int;
using GLboolean = unsigned char;
using GLfloat = float;
using GLchar = char;
using GLsizeiptr = intptr_t;

constexpr GLboolean V_GL_FALSE = 0;
constexpr GLboolean V_GL_TRUE = 1;
constexpr GLenum V_GL_TRIANGLES = 0x0004;
constexpr GLenum V_GL_SRC_ALPHA = 0x0302;
constexpr GLenum V_GL_ONE_MINUS_SRC_ALPHA = 0x0303;
constexpr GLenum V_GL_TEXTURE_2D = 0x0DE1;
constexpr GLenum V_GL_UNSIGNED_BYTE = 0x1401;
constexpr GLenum V_GL_FLOAT = 0x1406;
constexpr GLenum V_GL_RGBA = 0x1908;
constexpr GLenum V_GL_NEAREST = 0x2600;
constexpr GLenum V_GL_TEXTURE_MAG_FILTER = 0x2800;
constexpr GLenum V_GL_TEXTURE_MIN_FILTER = 0x2801;
constexpr GLenum V_GL_TEXTURE_WRAP_S = 0x2802;
constexpr GLenum V_GL_TEXTURE_WRAP_T = 0x2803;
constexpr GLenum V_GL_CLAMP_TO_EDGE = 0x812F;
constexpr GLenum V_GL_TEXTURE0 = 0x84C0;
constexpr GLenum V_GL_ARRAY_BUFFER = 0x8892;
constexpr GLenum V_GL_ELEMENT_ARRAY_BUFFER = 0x8893;
constexpr GLenum V_GL_STREAM_DRAW = 0x88E0;
constexpr GLenum V_GL_FRAGMENT_SHADER = 0x8B30;
constexpr GLenum V_GL_VERTEX_SHADER = 0x8B31;
constexpr GLenum V_GL_COMPILE_STATUS = 0x8B81;
constexpr GLenum V_GL_LINK_STATUS = 0x8B82;

constexpr GLenum V_GL_BLEND = 0x0BE2;
constexpr GLenum V_GL_CULL_FACE = 0x0B44;
constexpr GLenum V_GL_DEPTH_TEST = 0x0B71;
constexpr GLenum V_GL_SCISSOR_TEST = 0x0C11;
constexpr GLenum V_GL_STENCIL_TEST = 0x0B90;
constexpr GLenum V_GL_VIEWPORT = 0x0BA2;
constexpr GLenum V_GL_COLOR_WRITEMASK = 0x0C23;
constexpr GLenum V_GL_UNPACK_ALIGNMENT = 0x0CF5;
constexpr GLenum V_GL_CURRENT_PROGRAM = 0x8B8D;
constexpr GLenum V_GL_ACTIVE_TEXTURE = 0x84E0;
constexpr GLenum V_GL_TEXTURE_BINDING_2D = 0x8069;
constexpr GLenum V_GL_ARRAY_BUFFER_BINDING = 0x8894;
constexpr GLenum V_GL_ELEMENT_ARRAY_BUFFER_BINDING = 0x8895;
constexpr GLenum V_GL_VERTEX_ARRAY_BINDING = 0x85B5;
constexpr GLenum V_GL_FRAMEBUFFER = 0x8D40;
constexpr GLenum V_GL_FRAMEBUFFER_BINDING = 0x8CA6;
constexpr GLenum V_GL_BLEND_DST_RGB = 0x80C8;
constexpr GLenum V_GL_BLEND_SRC_RGB = 0x80C9;
constexpr GLenum V_GL_BLEND_DST_ALPHA = 0x80CA;
constexpr GLenum V_GL_BLEND_SRC_ALPHA = 0x80CB;
constexpr GLenum V_GL_BLEND_EQUATION_RGB = 0x8009;
constexpr GLenum V_GL_BLEND_EQUATION_ALPHA = 0x883D;
constexpr GLenum V_GL_FUNC_ADD = 0x8006;

struct Color {
    float r, g, b, a;
};

constexpr Color rgba(uint32_t hex, float a = 1.0f) {
    return Color{
        static_cast<float>((hex >> 16) & 0xFFu) / 255.0f,
        static_cast<float>((hex >> 8) & 0xFFu) / 255.0f,
        static_cast<float>(hex & 0xFFu) / 255.0f,
        a,
    };
}

constexpr Color darken(const Color& c, float f) {
    return Color{c.r * f, c.g * f, c.b * f, c.a};
}

// --- Authentic Minecraft Bedrock Square Dark Palette ---
constexpr Color kBgBackdrop      = rgba(0x000000, 0.64f);
constexpr Color kOutline         = rgba(0x1E1E1F, 1.00f);
constexpr Color kPanelBg         = rgba(0x48494A, 0.99f);
constexpr Color kPanelHi         = rgba(0x6B6C6E, 1.00f);
constexpr Color kPanelSh         = rgba(0x2E2F30, 1.00f);
constexpr Color kHeaderBg        = rgba(0x313233, 1.00f);
constexpr Color kCardBg          = rgba(0x38393B, 1.00f);
constexpr Color kWellBg          = rgba(0x1E1E1F, 1.00f);
constexpr Color kWellTop         = rgba(0x111112, 1.00f);
constexpr Color kWellBot         = rgba(0x5E6063, 1.00f);

constexpr Color kGreenFace       = rgba(0x3C8527, 1.00f);
constexpr Color kGreenTop        = rgba(0x6BC349, 1.00f);
constexpr Color kGreenBot        = rgba(0x2A641C, 1.00f);

constexpr Color kGrayFace        = rgba(0xD0D1D4, 1.00f);
constexpr Color kGrayTop         = rgba(0xECEDF0, 1.00f);
constexpr Color kGrayBot         = rgba(0x8C8D90, 1.00f);

constexpr Color kDarkBtnFace     = rgba(0x585A5D, 1.00f);
constexpr Color kDarkBtnTop      = rgba(0x7B7D81, 1.00f);
constexpr Color kDarkBtnBot      = rgba(0x363739, 1.00f);

constexpr Color kRedFace         = rgba(0xCA3636, 1.00f);
constexpr Color kRedTop          = rgba(0xE85B5B, 1.00f);
constexpr Color kRedBot          = rgba(0x8D1E1E, 1.00f);

constexpr Color kBlueFace        = rgba(0x2B6CE6, 1.00f);
constexpr Color kBlueTop         = rgba(0x6C9DF8, 1.00f);
constexpr Color kBlueBot         = rgba(0x1E4BA8, 1.00f);

constexpr Color kGoldAccent      = rgba(0xF3C433, 1.00f);
constexpr Color kTextWhite       = rgba(0xFFFFFF, 1.00f);
constexpr Color kTextLight       = rgba(0xE0E0E0, 1.00f);
constexpr Color kTextMuted       = rgba(0xA6A8AD, 1.00f);
constexpr Color kTextDark        = rgba(0x1E1E1F, 1.00f);
constexpr Color kTextShadow      = rgba(0x141415, 0.90f);

constexpr uint32_t kAvatarSwatches[8] = {
    0x3C8527, 0x56787E, 0xC99039, 0xBF7755,
    0x8B5E83, 0x4E7C99, 0x788A75, 0xC17C64,
};

struct Rect {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;

    bool contains(float px, float py) const {
        return w > 0.0f && h > 0.0f && px >= x && px <= (x + w) && py >= y && py <= (y + h);
    }
};

struct UiLanEntry {
    std::string name;
    std::string ip;
    uint16_t port = 24454;
    int count = 0;
    int max_players = 6;
};

struct UiSavedServer {
    std::string name;
    std::string ip;
    uint16_t port = 24454;
};

struct UiPublicTunnel {
    std::string name;
    std::string slug;
    int count = 0;
    int max_players = 6;
};

struct UiAvatar {
    uint32_t version = 0;
    bool valid = false;
    std::vector<uint8_t> rgba32;
};

struct UiSnapshot {
    bool connected = false;
    bool connecting = false;
    bool room_full = false;
    bool mic_muted = false;
    bool deafened = false;
    bool loopback = false;
    bool noise_suppression = true;
    bool lan_hosting = false;
    int lan_host_count = 0;
    int lan_host_port = 24454;
    std::string lan_host_room = "VCPE LAN Room";
    std::string local_lan_ip = "127.0.0.1";
    int member_count = 0;
    int max_players = 6;
    float local_rms = 0.0f;
    float remote_rms = 0.0f;
    uint64_t tx_packets = 0;
    uint64_t rx_packets = 0;
    std::string status_line;
    std::string audio_backend;
    std::string assigned_name;
    std::string game_username;
    std::string config_ip;
    uint16_t config_port = 24454;
    std::vector<std::string> roster;
    std::vector<UiLanEntry> lan_servers;
    std::vector<UiSavedServer> saved_servers;
    UiAvatar local_avatar;
    UiAvatar slot_avatars[6];

    // Cloudflare Quick Tunnel (Beta) status
    bool tunnel_host_live = false;
    bool tunnel_host_starting = false;
    std::string tunnel_host_url;
    bool tunnel_host_private = false;
    std::string tunnel_host_code;
    bool tunnel_guest_live = false;
    std::string tunnel_guest_label;
    int tunnel_guest_port = 0;
    std::string tunnel_guest_status;
    std::vector<UiPublicTunnel> public_tunnels;
};

struct UiCallbacks {
    std::function<void(const std::string& ip, int port)> on_connect;
    std::function<void()> on_disconnect;
    std::function<void(bool muted)> on_set_mic_muted;
    std::function<void(bool deafened)> on_set_deafened;
    std::function<void(bool enabled)> on_set_loopback;
    std::function<void(bool enabled)> on_set_noise_suppression;
    std::function<void()> on_scan_lan;
    std::function<void(const std::string& name, const std::string& ip, int port)> on_add_server;
    std::function<void(int index)> on_remove_server;
    std::function<void(const std::string& room_name, int port)> on_start_lan;
    std::function<void()> on_stop_lan;
    std::function<void(const std::string& addr, const std::string& code6)> on_join_tunnel;
    std::function<void()> on_leave_tunnel;
    std::function<void()> on_scan_tunnels;
    std::function<void(const std::string& room_name, int port, bool is_private, const std::string& code6)> on_start_host_tunnel;
    std::function<void()> on_stop_host_tunnel;
};

inline uint32_t avatar_swatch_for_name(const std::string& name) {
    uint32_t h = 2166136261u;
    for (unsigned char c : name) {
        h ^= static_cast<uint32_t>(std::tolower(c));
        h *= 16777619u;
    }
    return kAvatarSwatches[h % 8];
}

class VcpeGlUi {
public:
    enum TabId {
        TAB_VOICE = 0,
        TAB_SERVERS = 1,
        TAB_TUNNEL = 2,
        TAB_LAN = 3,
    };

    enum FocusField {
        FOCUS_NONE = -1,
        FOCUS_SRV_NAME = 0,
        FOCUS_SRV_IP = 1,
        FOCUS_SRV_PORT = 2,
        FOCUS_LAN_NAME = 3,
        FOCUS_LAN_PORT = 4,
        FOCUS_TUN_ADDR = 5,
        FOCUS_TUN_CODE = 6,
        FOCUS_LAN_TUN_CODE = 7,
    };

    struct KeyButton {
        Rect rect;
        std::string label;
        std::string value;
    };

    struct Layout {
        float scale = 1.0f;
        int font_px = 2;
        float hdr_h = 48.0f;
        Rect icon;
        Rect panel;
        Rect close_btn;
        Rect tab_btn[4];

        // Tab 0: VOICE
        Rect join_btn;
        Rect mic_btn;
        Rect deafen_btn;
        Rect ns_btn;
        Rect test_btn;

        // Tab 1: SERVERS
        Rect add_srv_btn;
        Rect scan_lan_btn;
        Rect saved_card;
        Rect lan_card;
        Rect saved_join_btn[5];
        Rect saved_del_btn[5];
        int saved_visible = 0;
        Rect lan_join_btn[5];
        int lan_visible = 0;
        Rect form_box;
        Rect f_name_box;
        Rect f_ip_box;
        Rect f_port_box;
        Rect f_save_btn;
        Rect f_cancel_btn;

        // Tab 2: TUNNEL (BETA)
        Rect tun_pub_card;
        Rect tun_join_card;
        Rect tun_scan_btn;
        Rect tun_pub_join_btn[5];
        int tun_pub_visible = 0;
        Rect tun_addr_box;
        Rect tun_code_box;
        Rect tun_join_btn;

        // Tab 3: LAN HOST & TUNNEL
        Rect lan_name_box;
        Rect lan_port_box;
        Rect start_lan_btn;
        Rect join_my_lan_btn;
        Rect lan_pub_btn;
        Rect lan_priv_btn;
        Rect lan_tun_code_box;
        Rect lan_tun_regen_btn;
        Rect start_tunnel_btn;

        std::vector<KeyButton> keys;
    };

    void set_callbacks(UiCallbacks cb) {
        std::lock_guard<std::mutex> lock(ui_mutex_);
        cb_ = std::move(cb);
    }

    bool is_panel_open() const {
        std::lock_guard<std::mutex> lock(ui_mutex_);
        return panel_open_;
    }

    void set_panel_open(bool open) {
        std::lock_guard<std::mutex> lock(ui_mutex_);
        panel_open_ = open;
        if (!open) { focused_ = FOCUS_NONE; adding_server_ = false; panel_pointer_down_ = false; }
    }

    void set_active_tab(TabId tab) {
        std::lock_guard<std::mutex> lock(ui_mutex_);
        active_tab_ = tab;
        focused_ = FOCUS_NONE;
        if (tab != TAB_SERVERS) adding_server_ = false;
    }

    void toggle_panel() {
        std::lock_guard<std::mutex> lock(ui_mutex_);
        panel_open_ = !panel_open_;
        if (!panel_open_) { focused_ = FOCUS_NONE; adding_server_ = false; panel_pointer_down_ = false; }
    }

    bool get_icon_center(int vp_w, int vp_h, float* out_x, float* out_y) const {
        if (vp_w <= 0 || vp_h <= 0 || !out_x || !out_y) return false;
        std::lock_guard<std::mutex> lock(ui_mutex_);
        Rect r = compute_icon_rect_locked(vp_w, vp_h);
        *out_x = r.x + r.w * 0.5f;
        *out_y = r.y + r.h * 0.5f;
        return true;
    }

    bool get_element_center(const char* name, int vp_w, int vp_h, const UiSnapshot& snap, float* out_x, float* out_y) const {
        if (!name || !out_x || !out_y || vp_w <= 0 || vp_h <= 0) return false;
        std::lock_guard<std::mutex> lock(ui_mutex_);
        Layout lay = compute_layout_locked(vp_w, vp_h, snap);
        Rect r{};
        if (std::strcmp(name, "icon") == 0) r = lay.icon;
        else if (std::strcmp(name, "close") == 0) r = lay.close_btn;
        else if (std::strcmp(name, "tab_voice") == 0) r = lay.tab_btn[0];
        else if (std::strcmp(name, "tab_servers") == 0) r = lay.tab_btn[1];
        else if (std::strcmp(name, "tab_tunnel") == 0) r = lay.tab_btn[2];
        else if (std::strcmp(name, "tab_lan") == 0) r = lay.tab_btn[3];
        else if (std::strcmp(name, "tun_scan") == 0) r = lay.tun_scan_btn;
        else if (std::strcmp(name, "tun_join") == 0) r = lay.tun_join_btn;
        else if (std::strcmp(name, "tun_pub0") == 0 && lay.tun_pub_visible > 0) r = lay.tun_pub_join_btn[0];
        else if (std::strcmp(name, "join") == 0) r = lay.join_btn;
        else if (std::strcmp(name, "mic") == 0) r = lay.mic_btn;
        else if (std::strcmp(name, "deafen") == 0) r = lay.deafen_btn;
        else if (std::strcmp(name, "ns_btn") == 0) r = lay.ns_btn;
        else if (std::strcmp(name, "test") == 0) r = lay.test_btn;
        else if (std::strcmp(name, "add_srv") == 0) r = lay.add_srv_btn;
        else if (std::strcmp(name, "save_srv") == 0) r = lay.f_save_btn;
        else if (std::strcmp(name, "scan") == 0) r = lay.scan_lan_btn;
        else if (std::strcmp(name, "join_srv0") == 0 && lay.saved_visible > 0) r = lay.saved_join_btn[0];
        else if (std::strcmp(name, "del_srv0") == 0 && lay.saved_visible > 0) r = lay.saved_del_btn[0];
        else if (std::strcmp(name, "lan0") == 0 && lay.lan_visible > 0) r = lay.lan_join_btn[0];
        else if (std::strcmp(name, "start_lan") == 0) r = lay.start_lan_btn;
        else if (std::strcmp(name, "join_my_lan") == 0) r = lay.join_my_lan_btn;
        else if (std::strcmp(name, "lan_pub_btn") == 0) r = lay.lan_pub_btn;
        else if (std::strcmp(name, "lan_priv_btn") == 0) r = lay.lan_priv_btn;
        else if (std::strcmp(name, "start_tunnel_btn") == 0) r = lay.start_tunnel_btn;
        else return false;
        if (r.w <= 0.0f || r.h <= 0.0f) return false;
        *out_x = r.x + r.w * 0.5f;
        *out_y = r.y + r.h * 0.5f;
        return true;
    }

    bool on_motion_event(int action, float x, float y, int vp_w, int vp_h, const UiSnapshot& snap) {
        if (vp_w <= 0 || vp_h <= 0) return false;
        const int masked = action & 0xFF;
        const bool is_down = (masked == 0 || masked == 5 || masked == 11);
        const bool is_move = (masked == 2 || masked == 7);
        const bool is_up = (masked == 1 || masked == 6 || masked == 3 || masked == 12);

        UiCallbacks cb_copy;
        std::string kind, a1, a2;
        int i1 = 0;
        bool consumed = false;

        {
            std::lock_guard<std::mutex> lock(ui_mutex_);
            cb_copy = cb_;
            Layout lay = compute_layout_locked(vp_w, vp_h, snap);

            if (!panel_open_) {
                if (is_down && lay.icon.contains(x, y)) {
                    pointer_on_icon_ = true;
                    dragging_icon_ = false;
                    drag_start_x_ = x;
                    drag_start_y_ = y;
                    drag_origin_cx_ = lay.icon.x + lay.icon.w * 0.5f;
                    drag_origin_cy_ = lay.icon.y + lay.icon.h * 0.5f;
                    return true;
                }
                if (pointer_on_icon_) {
                    if (is_move) {
                        float dx = x - drag_start_x_;
                        float dy = y - drag_start_y_;
                        float thresh = 12.0f * lay.scale;
                        if (!dragging_icon_ && (dx * dx + dy * dy) > (thresh * thresh)) dragging_icon_ = true;
                        if (dragging_icon_) {
                            float half = lay.icon.w * 0.5f;
                            float m = 10.0f * lay.scale;
                            float ncx = clampf(drag_origin_cx_ + dx, half + m, static_cast<float>(vp_w) - half - m);
                            float ncy = clampf(drag_origin_cy_ + dy, half + m, static_cast<float>(vp_h) - half - m);
                            icon_norm_x_ = ncx / static_cast<float>(vp_w);
                            icon_norm_y_ = ncy / static_cast<float>(vp_h);
                        }
                        return true;
                    }
                    if (is_up) {
                        bool was_drag = dragging_icon_;
                        pointer_on_icon_ = false;
                        dragging_icon_ = false;
                        if (!was_drag) {
                            panel_open_ = true;
                            kind = "scan_tunnels";
                            consumed = true;
                        } else {
                            return true;
                        }
                    } else {
                        return true;
                    }
                } else {
                    return false;
                }
            } else {

            consumed = true;
            if (is_down && !panel_pointer_down_) {
                panel_pointer_down_ = true;
                pressed_x_ = x;
                pressed_y_ = y;
                handle_panel_click_locked(x, y, lay, snap, kind, a1, a2, i1);
            } else if (is_move && panel_pointer_down_) {
                pressed_x_ = x;
                pressed_y_ = y;
            } else if (is_up) {
                panel_pointer_down_ = false;
                pressed_x_ = -9999.0f;
                pressed_y_ = -9999.0f;
            }
            }
        }

        dispatch_action(cb_copy, kind, a1, a2, i1, snap);
        return consumed;
    }

    bool on_key_event(int action, int keycode, int unicode_char, bool shift) {
        if (action != 0) return is_panel_open();
        if (keycode == 139) { toggle_panel(); return true; }
        std::lock_guard<std::mutex> lock(ui_mutex_);
        if (!panel_open_) return false;
        if (keycode == 111 || keycode == 4) {
            if (focused_ != FOCUS_NONE) focused_ = FOCUS_NONE;
            else if (adding_server_) adding_server_ = false;
            else panel_open_ = false;
            return true;
        }
        if (focused_ != FOCUS_NONE) {
            if (keycode == 67 || keycode == 112) backspace_locked();
            else if (keycode == 66 || keycode == 160) focused_ = FOCUS_NONE;
            else if (keycode == 61) {
                if (adding_server_) {
                    focused_ = (focused_ == FOCUS_SRV_NAME) ? FOCUS_SRV_IP
                             : (focused_ == FOCUS_SRV_IP) ? FOCUS_SRV_PORT : FOCUS_SRV_NAME;
                } else if (active_tab_ == TAB_TUNNEL) {
                    focused_ = (focused_ == FOCUS_TUN_ADDR) ? FOCUS_TUN_CODE : FOCUS_TUN_ADDR;
                } else if (active_tab_ == TAB_LAN) {
                    focused_ = (focused_ == FOCUS_LAN_NAME) ? FOCUS_LAN_PORT
                             : (focused_ == FOCUS_LAN_PORT && lan_tun_private_) ? FOCUS_LAN_TUN_CODE
                             : FOCUS_LAN_NAME;
                }
            } else {
                char ch = decode_android_key(keycode, unicode_char, shift);
                if (ch != '\0') append_char_locked(ch);
            }
        }
        return true;
    }

    void render(int vp_w, int vp_h, const UiSnapshot& snap) {
        if (vp_w <= 0 || vp_h <= 0 || !ensure_gl()) return;

        Layout lay;
        bool open_now = false, adding = false, kbd_upper = true, p_down = false, icon_down = false;
        float px_p = -9999.0f, py_p = -9999.0f;
        TabId tab = TAB_VOICE;
        FocusField foc = FOCUS_NONE;
        bool l_priv = false;
        std::string s_name, s_ip, s_port, l_name, l_port, l_tcode, t_addr, t_code;
        {
            std::lock_guard<std::mutex> lock(ui_mutex_);
            open_now = panel_open_;
            tab = active_tab_;
            adding = adding_server_;
            foc = focused_;
            kbd_upper = touch_upper_;
            p_down = panel_pointer_down_;
            icon_down = pointer_on_icon_;
            px_p = pressed_x_;
            py_p = pressed_y_;
            if (snap.lan_hosting && foc != FOCUS_LAN_NAME && !snap.lan_host_room.empty()) {
                lan_name_buf_ = snap.lan_host_room;
            }
            s_name = srv_name_buf_;
            s_ip = srv_ip_buf_;
            s_port = srv_port_buf_;
            l_name = lan_name_buf_;
            l_port = lan_port_buf_;
            l_priv = lan_tun_private_;
            l_tcode = lan_tun_code_buf_;
            t_addr = tun_addr_buf_;
            t_code = tun_code_buf_;
            lay = compute_layout_locked(vp_w, vp_h, snap);
        }

        sync_avatar_texture(local_avatar_tex_, local_avatar_ver_, snap.local_avatar);
        for (int i = 0; i < 6; ++i) sync_avatar_texture(slot_avatar_tex_[i], slot_avatar_ver_[i], snap.slot_avatars[i]);

        const double t = now_seconds();
        const bool blink = (static_cast<int>(t * 2.0) % 2) == 0;

        if (open_now && (tab == TAB_TUNNEL || tab == TAB_SERVERS)) {
            std::function<void()> scan_cb;
            {
                std::lock_guard<std::mutex> lock(ui_mutex_);
                if ((t - last_auto_scan_t_) >= 12.0) {
                    last_auto_scan_t_ = t;
                    scan_cb = cb_.on_scan_tunnels;
                }
            }
            if (scan_cb) scan_cb();
        }

        solid_verts_.clear();
        text_verts_.clear();
        icon_verts_.clear();
        avatar_draws_.clear();
        cur_pdown_ = p_down;
        cur_px_ = px_p;
        cur_py_ = py_p;

        if (!open_now) {
            render_floating_square_mic(lay.icon, lay.scale, t, snap, icon_down);
        } else {
            render_panel_ui(vp_w, vp_h, lay, snap, tab, adding, foc, s_name, s_ip, s_port, l_name, l_port, l_priv, l_tcode, t_addr, t_code, blink, kbd_upper, t);
        }
        flush_batch(vp_w, vp_h);
    }

private:
    struct Vertex { float x, y, u, v, r, g, b, a; };
    struct AvatarDraw { GLuint tex = 0; Rect rect; };

    mutable std::mutex ui_mutex_;
    UiCallbacks cb_{};
    bool panel_open_ = false;
    TabId active_tab_ = TAB_VOICE;
    bool adding_server_ = false;
    bool pointer_on_icon_ = false;
    bool dragging_icon_ = false;
    bool panel_pointer_down_ = false;
    float pressed_x_ = -9999.0f, pressed_y_ = -9999.0f;
    double last_auto_scan_t_ = 0.0;
    float icon_norm_x_ = 0.93f;
    float icon_norm_y_ = 0.14f;
    float drag_start_x_ = 0.0f, drag_start_y_ = 0.0f;
    float drag_origin_cx_ = 0.0f, drag_origin_cy_ = 0.0f;
    bool touch_upper_ = true;
    FocusField focused_ = FOCUS_NONE;

    // Frame-local pressed state for tactile feedback
    bool cur_pdown_ = false;
    float cur_px_ = -9999.0f, cur_py_ = -9999.0f;

    std::string srv_name_buf_ = "My Server";
    std::string srv_ip_buf_ = "192.168.1.100";
    std::string srv_port_buf_ = "24454";
    std::string lan_name_buf_ = "VCPE LAN Room";
    std::string lan_port_buf_ = "24454";
    bool lan_tun_private_ = false;
    std::string lan_tun_code_buf_ = "482915";
    std::string tun_addr_buf_;
    std::string tun_code_buf_;

    // GL state
    bool gl_attempted_ = false, gl_ready_ = false;
    void* last_egl_ctx_ = nullptr;
    GLuint program_ = 0;
    GLint loc_vp_ = -1, loc_tex_ = -1;
    GLuint vbo_ = 0, vao_ = 0;
    GLuint white_tex_ = 0, font_tex_ = 0, icon_atlas_tex_ = 0;
    GLuint local_avatar_tex_ = 0;
    uint32_t local_avatar_ver_ = 0;
    GLuint slot_avatar_tex_[6]{};
    uint32_t slot_avatar_ver_[6]{};

    std::vector<Vertex> solid_verts_, text_verts_, icon_verts_;
    std::vector<AvatarDraw> avatar_draws_;

    // GL/EGL function pointers
    void* (*p_eglGetCurrentContext)(void) = nullptr;
    void* (*p_eglGetProcAddress)(const char*) = nullptr;
    GLuint (*p_glCreateShader)(GLenum) = nullptr;
    void (*p_glShaderSource)(GLuint, GLsizei, const GLchar**, const GLint*) = nullptr;
    void (*p_glCompileShader)(GLuint) = nullptr;
    void (*p_glGetShaderiv)(GLuint, GLenum, GLint*) = nullptr;
    GLuint (*p_glCreateProgram)(void) = nullptr;
    void (*p_glAttachShader)(GLuint, GLuint) = nullptr;
    void (*p_glBindAttribLocation)(GLuint, GLuint, const GLchar*) = nullptr;
    void (*p_glLinkProgram)(GLuint) = nullptr;
    void (*p_glGetProgramiv)(GLuint, GLenum, GLint*) = nullptr;
    void (*p_glDeleteShader)(GLuint) = nullptr;
    void (*p_glUseProgram)(GLuint) = nullptr;
    GLint (*p_glGetUniformLocation)(GLuint, const GLchar*) = nullptr;
    void (*p_glUniform2f)(GLint, GLfloat, GLfloat) = nullptr;
    void (*p_glUniform1i)(GLint, GLint) = nullptr;
    void (*p_glGenBuffers)(GLsizei, GLuint*) = nullptr;
    void (*p_glBindBuffer)(GLenum, GLuint) = nullptr;
    void (*p_glBufferData)(GLenum, GLsizeiptr, const void*, GLenum) = nullptr;
    void (*p_glGenTextures)(GLsizei, GLuint*) = nullptr;
    void (*p_glBindTexture)(GLenum, GLuint) = nullptr;
    void (*p_glTexImage2D)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*) = nullptr;
    void (*p_glTexParameteri)(GLenum, GLenum, GLint) = nullptr;
    void (*p_glActiveTexture)(GLenum) = nullptr;
    void (*p_glEnableVertexAttribArray)(GLuint) = nullptr;
    void (*p_glDisableVertexAttribArray)(GLuint) = nullptr;
    void (*p_glVertexAttribPointer)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void*) = nullptr;
    void (*p_glDrawArrays)(GLenum, GLint, GLsizei) = nullptr;
    void (*p_glEnable)(GLenum) = nullptr;
    void (*p_glDisable)(GLenum) = nullptr;
    GLboolean (*p_glIsEnabled)(GLenum) = nullptr;
    void (*p_glGetIntegerv)(GLenum, GLint*) = nullptr;
    void (*p_glGetBooleanv)(GLenum, GLboolean*) = nullptr;
    void (*p_glViewport)(GLint, GLint, GLsizei, GLsizei) = nullptr;
    void (*p_glBlendFuncSeparate)(GLenum, GLenum, GLenum, GLenum) = nullptr;
    void (*p_glBlendEquationSeparate)(GLenum, GLenum) = nullptr;
    void (*p_glColorMask)(GLboolean, GLboolean, GLboolean, GLboolean) = nullptr;
    void (*p_glPixelStorei)(GLenum, GLint) = nullptr;
    void (*p_glBindFramebuffer)(GLenum, GLuint) = nullptr;
    GLenum (*p_glGetError)(void) = nullptr;
    void (*p_glGenVertexArrays)(GLsizei, GLuint*) = nullptr;
    void (*p_glBindVertexArray)(GLuint) = nullptr;

    static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
    static float snapf(float v) { return std::floor(v + 0.5f); }
    static float snap_icon_px(float target) {
        int mult = std::max(1, static_cast<int>(std::round(target / 16.0f)));
        return static_cast<float>(mult * 16);
    }
    static double now_seconds() {
        return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }
    static int parse_port(const std::string& s) {
        long p = std::strtol(s.c_str(), nullptr, 10);
        return (p > 0 && p <= 65535) ? static_cast<int>(p) : 24454;
    }

    static float compute_scale(int vp_w, int vp_h, bool with_kp) {
        const float lw = 820.0f;
        const float lh = with_kp ? 548.0f : 444.0f;
        float s = std::min((static_cast<float>(vp_w) * 0.92f) / lw,
                           (static_cast<float>(vp_h) * 0.90f) / lh);
        return clampf(s, 0.55f, 2.25f);
    }

    Rect compute_icon_rect_locked(int vp_w, int vp_h) const {
        float s = compute_scale(vp_w, vp_h, false);
        int k = std::max(2, static_cast<int>(std::round(2.0f * s)));
        float isz = 16.0f * static_cast<float>(k);
        float sz = isz + snapf(20.0f * s);
        float half = sz * 0.5f;
        float m = snapf(12.0f * s);
        float cx = clampf(icon_norm_x_ * static_cast<float>(vp_w), half + m, static_cast<float>(vp_w) - half - m);
        float cy = clampf(icon_norm_y_ * static_cast<float>(vp_h), half + m, static_cast<float>(vp_h) - half - m);
        return Rect{snapf(cx - half), snapf(cy - half), sz, sz};
    }

    Layout compute_layout_locked(int vp_w, int vp_h, const UiSnapshot& snap) const {
        Layout lay;
        const bool with_kp = (panel_open_ && focused_ != FOCUS_NONE);
        const float s = compute_scale(vp_w, vp_h, with_kp);
        lay.scale = s;
        // Exact integer Minecraft pixel font scale so every glyph pixel is crisp & square
        lay.font_px = std::max(1, static_cast<int>(std::round(1.65f * s)));
        lay.icon = compute_icon_rect_locked(vp_w, vp_h);
        if (!panel_open_) return lay;

        const float pw = snapf(820.0f * s);
        const float ph = snapf((with_kp ? 548.0f : 444.0f) * s);
        const float px = snapf((static_cast<float>(vp_w) - pw) * 0.5f);
        const float py = snapf((static_cast<float>(vp_h) - ph) * 0.5f);
        lay.panel = Rect{px, py, pw, ph};
        lay.hdr_h = snapf(48.0f * s);

        // Seamless Top Header & 4 Tabs
        lay.close_btn = Rect{px + pw - snapf(42.0f * s), py + snapf(8.0f * s), snapf(32.0f * s), snapf(32.0f * s)};
        const float tab_w = snapf(98.0f * s);
        const float tab_x = px + snapf(122.0f * s);
        const float tab_h = lay.hdr_h - snapf(8.0f * s);
        for (int i = 0; i < 4; ++i) {
            lay.tab_btn[i] = Rect{tab_x + static_cast<float>(i) * (tab_w + snapf(4.0f * s)), py + snapf(8.0f * s), tab_w, tab_h};
        }

        const float pad = snapf(14.0f * s);
        const float cw = pw - 2.0f * pad;
        const float body_y = py + lay.hdr_h + snapf(12.0f * s);

        if (active_tab_ == TAB_VOICE) {
            const float gap = snapf(8.0f * s);
            const float th = snapf(82.0f * s);
            const float st_y = body_y + 3.0f * th + 2.0f * snapf(10.0f * s) + snapf(10.0f * s);
            const float dock_y = st_y + snapf(32.0f * s) + snapf(10.0f * s);
            const float bw = snapf((cw - 4.0f * gap) / 5.0f);
            const float bh = snapf(46.0f * s);
            lay.join_btn   = Rect{px + pad + 0.0f * (bw + gap), dock_y, bw, bh};
            lay.mic_btn    = Rect{px + pad + 1.0f * (bw + gap), dock_y, bw, bh};
            lay.deafen_btn = Rect{px + pad + 2.0f * (bw + gap), dock_y, bw, bh};
            lay.ns_btn     = Rect{px + pad + 3.0f * (bw + gap), dock_y, bw, bh};
            lay.test_btn   = Rect{px + pad + 4.0f * (bw + gap), dock_y, bw, bh};
        } else if (active_tab_ == TAB_SERVERS) {
            const float col_gap = snapf(12.0f * s);
            const float col_w = snapf((cw - col_gap) * 0.5f);
            const float card_h = snapf(adding_server_ ? 248.0f * s : 362.0f * s);
            const float lx = px + pad;
            const float rx = lx + col_w + col_gap;
            lay.saved_card = Rect{lx, body_y, col_w, card_h};
            lay.lan_card = Rect{rx, body_y, col_w, card_h};

            lay.add_srv_btn = Rect{lx + col_w - snapf(88.0f * s), body_y + snapf(8.0f * s), snapf(78.0f * s), snapf(28.0f * s)};
            lay.scan_lan_btn = Rect{rx + col_w - snapf(88.0f * s), body_y + snapf(8.0f * s), snapf(78.0f * s), snapf(28.0f * s)};

            const int max_rows = adding_server_ ? 3 : 5;
            const float row_pitch = snapf(52.0f * s);
            lay.saved_visible = std::min(max_rows, static_cast<int>(snap.saved_servers.size()));
            for (int i = 0; i < lay.saved_visible; ++i) {
                float ry = body_y + snapf(46.0f * s) + static_cast<float>(i) * row_pitch;
                float row_w = col_w - snapf(16.0f * s);
                lay.saved_del_btn[i] = Rect{lx + snapf(8.0f * s) + row_w - snapf(34.0f * s), ry + snapf(7.0f * s), snapf(30.0f * s), snapf(30.0f * s)};
                lay.saved_join_btn[i] = Rect{lay.saved_del_btn[i].x - snapf(68.0f * s), ry + snapf(7.0f * s), snapf(62.0f * s), snapf(30.0f * s)};
            }
            int total_lan = ((snap.tunnel_guest_live && snap.tunnel_guest_port > 0) ? 1 : 0) +
                            static_cast<int>(snap.lan_servers.size()) +
                            static_cast<int>(snap.public_tunnels.size());
            lay.lan_visible = std::min(max_rows, total_lan);
            for (int i = 0; i < lay.lan_visible; ++i) {
                float ry = body_y + snapf(46.0f * s) + static_cast<float>(i) * row_pitch;
                float row_w = col_w - snapf(16.0f * s);
                lay.lan_join_btn[i] = Rect{rx + snapf(8.0f * s) + row_w - snapf(68.0f * s), ry + snapf(7.0f * s), snapf(62.0f * s), snapf(30.0f * s)};
            }

            if (adding_server_) {
                lay.form_box = Rect{lx, body_y + card_h + snapf(10.0f * s), cw, snapf(104.0f * s)};
                float fx = lay.form_box.x + snapf(12.0f * s);
                float fw = lay.form_box.w - snapf(24.0f * s);
                float fg = snapf(10.0f * s);
                float nw = snapf(fw * 0.36f);
                float iw = snapf(fw * 0.36f);
                float pw2 = fw - nw - iw - 2.0f * fg;
                lay.f_name_box = Rect{fx, lay.form_box.y + snapf(24.0f * s), nw, snapf(30.0f * s)};
                lay.f_ip_box   = Rect{fx + nw + fg, lay.form_box.y + snapf(24.0f * s), iw, snapf(30.0f * s)};
                lay.f_port_box = Rect{fx + nw + iw + 2.0f * fg, lay.form_box.y + snapf(24.0f * s), pw2, snapf(30.0f * s)};
                lay.f_save_btn   = Rect{fx, lay.form_box.y + snapf(62.0f * s), snapf(140.0f * s), snapf(32.0f * s)};
                lay.f_cancel_btn = Rect{fx + snapf(150.0f * s), lay.form_box.y + snapf(62.0f * s), snapf(116.0f * s), snapf(32.0f * s)};
            }
        } else if (active_tab_ == TAB_TUNNEL) {
            const float col_gap = snapf(12.0f * s);
            const float col_w = snapf((cw - col_gap) * 0.5f);
            const float card_h = snapf(362.0f * s);
            const float lx = px + pad;
            const float rx = lx + col_w + col_gap;
            lay.tun_pub_card = Rect{lx, body_y, col_w, card_h};
            lay.tun_join_card = Rect{rx, body_y, col_w, card_h};
            lay.tun_scan_btn = Rect{lx + col_w - snapf(88.0f * s), body_y + snapf(8.0f * s), snapf(78.0f * s), snapf(28.0f * s)};
            const float row_pitch = snapf(52.0f * s);
            lay.tun_pub_visible = std::min(5, static_cast<int>(snap.public_tunnels.size()));
            for (int i = 0; i < lay.tun_pub_visible; ++i) {
                float ry = body_y + snapf(46.0f * s) + static_cast<float>(i) * row_pitch;
                float row_w = col_w - snapf(16.0f * s);
                lay.tun_pub_join_btn[i] = Rect{lx + snapf(8.0f * s) + row_w - snapf(68.0f * s), ry + snapf(7.0f * s), snapf(62.0f * s), snapf(30.0f * s)};
            }
            float jx = rx + snapf(14.0f * s);
            float jw = col_w - snapf(28.0f * s);
            lay.tun_addr_box = Rect{jx, body_y + snapf(74.0f * s), jw, snapf(36.0f * s)};
            lay.tun_code_box = Rect{jx, body_y + snapf(144.0f * s), jw, snapf(36.0f * s)};
            lay.tun_join_btn = Rect{jx, body_y + snapf(206.0f * s), jw, snapf(46.0f * s)};
        } else if (active_tab_ == TAB_LAN) {
            float fx = px + pad + snapf(20.0f * s);
            float fw = cw - snapf(40.0f * s);
            float fg = snapf(12.0f * s);
            float name_w = snapf(fw * 0.68f - fg * 0.5f);
            float port_w = fw - name_w - fg;
            lay.lan_name_box = Rect{fx, body_y + snapf(118.0f * s), name_w, snapf(36.0f * s)};
            lay.lan_port_box = Rect{fx + name_w + fg, body_y + snapf(118.0f * s), port_w, snapf(36.0f * s)};
            float half_bw = snapf((fw - fg) * 0.5f);
            lay.start_lan_btn = Rect{fx, body_y + snapf(166.0f * s), half_bw, snapf(42.0f * s)};
            lay.join_my_lan_btn = Rect{fx + half_bw + fg, body_y + snapf(166.0f * s), half_bw, snapf(42.0f * s)};

            // Integrated TUNNEL (BETA) host row inside TAB_LAN
            float trow_y = body_y + snapf(242.0f * s);
            float t_gap = snapf(8.0f * s);
            float mode_w = snapf(92.0f * s);
            lay.lan_pub_btn = Rect{fx, trow_y, mode_w, snapf(42.0f * s)};
            lay.lan_priv_btn = Rect{fx + mode_w + t_gap, trow_y, mode_w, snapf(42.0f * s)};
            float cur_x = lay.lan_priv_btn.x + lay.lan_priv_btn.w + t_gap;
            if (lan_tun_private_) {
                float code_w = snapf(116.0f * s);
                float regen_w = snapf(64.0f * s);
                lay.lan_tun_code_box = Rect{cur_x, trow_y, code_w, snapf(42.0f * s)};
                cur_x += code_w + t_gap;
                lay.lan_tun_regen_btn = Rect{cur_x, trow_y, regen_w, snapf(42.0f * s)};
                cur_x += regen_w + t_gap;
            }
            float start_tw = std::max(snapf(140.0f * s), fx + fw - cur_x);
            lay.start_tunnel_btn = Rect{cur_x, trow_y, start_tw, snapf(42.0f * s)};
        }

        if (with_kp) {
            const float kp_y = py + snapf(446.0f * s);
            const float kp_x = px + pad;
            const bool numeric = (focused_ == FOCUS_SRV_IP || focused_ == FOCUS_SRV_PORT ||
                                  focused_ == FOCUS_LAN_PORT || focused_ == FOCUS_TUN_CODE ||
                                  focused_ == FOCUS_LAN_TUN_CODE);
            if (numeric) {
                static const char* kNum[] = {"1","2","3","4","5","6","7","8","9","0",".","BKSP","CLR","OK"};
                const int n = 14;
                const float kg = snapf(4.0f * s);
                const float kw = (cw - kg * (n - 1)) / static_cast<float>(n);
                for (int i = 0; i < n; ++i) {
                    lay.keys.push_back(KeyButton{
                        Rect{snapf(kp_x + i * (kw + kg)), kp_y + snapf(20.0f * s), snapf(kw), snapf(48.0f * s)},
                        kNum[i], kNum[i]
                    });
                }
            } else {
                const bool addr_mode = (focused_ == FOCUS_TUN_ADDR);
                const char* r1 = addr_mode ? "abcdefghijklmnop" : (touch_upper_ ? "ABCDEFGHIJKLMN" : "abcdefghijklmn");
                const char* r2 = addr_mode ? "qrstuvwxyz0123456789-." : (touch_upper_ ? "OPQRSTUVWXYZ0123456789_" : "opqrstuvwxyz0123456789_");
                const float kg = snapf(3.0f * s);
                const float kh = snapf(27.0f * s);
                auto add_row = [&](const char* chars, float ry) {
                    int n = static_cast<int>(std::strlen(chars));
                    float kw = (cw - kg * (n - 1)) / static_cast<float>(n);
                    for (int i = 0; i < n; ++i) {
                        std::string ch(1, chars[i]);
                        lay.keys.push_back(KeyButton{
                            Rect{snapf(kp_x + i * (kw + kg)), ry, snapf(kw), kh}, ch, ch
                        });
                    }
                };
                add_row(r1, kp_y + snapf(2.0f * s));
                add_row(r2, kp_y + kh + snapf(6.0f * s));
                struct Ctrl { const char* lbl; const char* val; };
                const Ctrl ctrls[] = {{"a/A","SHIFT"},{"SPACE","SPACE"},{"BKSP","BKSP"},{"CLR","CLR"},{"OK","OK"}};
                float ckw = (cw - kg * 4.0f) / 5.0f;
                for (int i = 0; i < 5; ++i) {
                    lay.keys.push_back(KeyButton{
                        Rect{snapf(kp_x + i * (ckw + kg)), kp_y + 2.0f * kh + snapf(10.0f * s), snapf(ckw), kh},
                        ctrls[i].lbl, ctrls[i].val
                    });
                }
            }
        }
        return lay;
    }

    void handle_panel_click_locked(float x, float y, const Layout& lay, const UiSnapshot& snap,
                                   std::string& kind, std::string& a1, std::string& a2, int& i1) {
        if (!lay.panel.contains(x, y) || lay.close_btn.contains(x, y)) {
            panel_open_ = false; focused_ = FOCUS_NONE; adding_server_ = false; return;
        }
        for (int i = 0; i < 4; ++i) {
            if (lay.tab_btn[i].contains(x, y)) {
                active_tab_ = static_cast<TabId>(i);
                focused_ = FOCUS_NONE;
                if (i != TAB_SERVERS) adding_server_ = false;
                if (i == TAB_TUNNEL || i == TAB_SERVERS) kind = "scan_tunnels";
                return;
            }
        }
        if (focused_ != FOCUS_NONE) {
            for (const auto& kb : lay.keys) {
                if (kb.rect.contains(x, y)) { apply_key_tok_locked(kb.value); return; }
            }
        }
        if (active_tab_ == TAB_VOICE) {
            if (lay.join_btn.contains(x, y)) {
                if (snap.connected || snap.connecting) kind = "disconnect";
                else { kind = "connect"; a1 = snap.config_ip; i1 = snap.config_port; }
            } else if (lay.mic_btn.contains(x, y)) kind = "mic";
            else if (lay.deafen_btn.contains(x, y)) kind = "deafen";
            else if (lay.ns_btn.contains(x, y)) kind = "ns";
            else if (lay.test_btn.contains(x, y)) kind = "loopback";
        } else if (active_tab_ == TAB_SERVERS) {
            if (lay.add_srv_btn.contains(x, y)) {
                adding_server_ = !adding_server_;
                focused_ = adding_server_ ? FOCUS_SRV_NAME : FOCUS_NONE;
                return;
            }
            if (lay.scan_lan_btn.contains(x, y)) { kind = "scan_tunnels"; return; }
            if (adding_server_) {
                if (lay.f_name_box.contains(x, y)) { focused_ = FOCUS_SRV_NAME; return; }
                if (lay.f_ip_box.contains(x, y)) { focused_ = FOCUS_SRV_IP; return; }
                if (lay.f_port_box.contains(x, y)) { focused_ = FOCUS_SRV_PORT; return; }
                if (lay.f_cancel_btn.contains(x, y)) { adding_server_ = false; focused_ = FOCUS_NONE; return; }
                if (lay.f_save_btn.contains(x, y)) {
                    kind = "add_server";
                    a1 = srv_name_buf_.empty() ? "Voice Server" : srv_name_buf_;
                    a2 = srv_ip_buf_.empty() ? "127.0.0.1" : srv_ip_buf_;
                    i1 = parse_port(srv_port_buf_);
                    adding_server_ = false; focused_ = FOCUS_NONE;
                    return;
                }
            }
            for (int i = 0; i < lay.saved_visible; ++i) {
                if (lay.saved_del_btn[i].contains(x, y)) { kind = "del_server"; i1 = i; return; }
                if (lay.saved_join_btn[i].contains(x, y) && i < static_cast<int>(snap.saved_servers.size())) {
                    kind = "connect"; a1 = snap.saved_servers[i].ip; i1 = snap.saved_servers[i].port; active_tab_ = TAB_VOICE; return;
                }
            }
            for (int i = 0; i < lay.lan_visible; ++i) {
                if (lay.lan_join_btn[i].contains(x, y)) {
                    const bool has_tg = (snap.tunnel_guest_live && snap.tunnel_guest_port > 0);
                    if (has_tg && i == 0) {
                        kind = "connect"; a1 = "127.0.0.1"; i1 = snap.tunnel_guest_port; active_tab_ = TAB_VOICE; return;
                    }
                    int idx = has_tg ? (i - 1) : i;
                    if (idx >= 0 && idx < static_cast<int>(snap.lan_servers.size())) {
                        kind = "connect"; a1 = snap.lan_servers[idx].ip; i1 = snap.lan_servers[idx].port; active_tab_ = TAB_VOICE; return;
                    }
                    int pi = idx - static_cast<int>(snap.lan_servers.size());
                    if (pi >= 0 && pi < static_cast<int>(snap.public_tunnels.size())) {
                        kind = "join_tunnel"; a1 = snap.public_tunnels[pi].slug; a2 = ""; active_tab_ = TAB_VOICE; return;
                    }
                }
            }
        } else if (active_tab_ == TAB_TUNNEL) {
            if (lay.tun_scan_btn.contains(x, y)) { kind = "scan_tunnels"; return; }
            for (int i = 0; i < lay.tun_pub_visible; ++i) {
                if (lay.tun_pub_join_btn[i].contains(x, y) && i < static_cast<int>(snap.public_tunnels.size())) {
                    kind = "join_tunnel";
                    a1 = snap.public_tunnels[i].slug;
                    a2 = "";
                    focused_ = FOCUS_NONE;
                    return;
                }
            }
            if (lay.tun_addr_box.contains(x, y)) { focused_ = FOCUS_TUN_ADDR; return; }
            if (lay.tun_code_box.contains(x, y)) { focused_ = FOCUS_TUN_CODE; return; }
            if (lay.tun_join_btn.contains(x, y)) {
                focused_ = FOCUS_NONE;
                if (snap.tunnel_guest_live) {
                    kind = "leave_tunnel";
                } else if (!tun_addr_buf_.empty()) {
                    kind = "join_tunnel";
                    a1 = tun_addr_buf_;
                    a2 = tun_code_buf_;
                }
                return;
            }
        } else if (active_tab_ == TAB_LAN) {
            if (lay.lan_name_box.contains(x, y)) { focused_ = FOCUS_LAN_NAME; return; }
            if (lay.lan_port_box.contains(x, y)) { focused_ = FOCUS_LAN_PORT; return; }
            if (lay.lan_pub_btn.contains(x, y)) { lan_tun_private_ = false; focused_ = FOCUS_NONE; return; }
            if (lay.lan_priv_btn.contains(x, y)) {
                lan_tun_private_ = true;
                if (lan_tun_code_buf_.size() != 6) {
                    lan_tun_code_buf_ = random_code6();
                }
                focused_ = FOCUS_NONE;
                return;
            }
            if (lan_tun_private_ && lay.lan_tun_code_box.contains(x, y)) { focused_ = FOCUS_LAN_TUN_CODE; return; }
            if (lan_tun_private_ && lay.lan_tun_regen_btn.contains(x, y)) {
                lan_tun_code_buf_ = random_code6();
                return;
            }
            if (lay.start_tunnel_btn.contains(x, y)) {
                focused_ = FOCUS_NONE;
                if (snap.tunnel_host_live || snap.tunnel_host_starting) {
                    kind = "stop_host_tunnel";
                } else {
                    if (lan_tun_private_ && lan_tun_code_buf_.size() != 6) {
                        lan_tun_code_buf_ = random_code6();
                    }
                    kind = "start_host_tunnel";
                    a1 = lan_name_buf_.empty() ? "VCPE LAN Room" : lan_name_buf_;
                    a2 = lan_tun_private_ ? lan_tun_code_buf_ : "";
                    i1 = parse_port(lan_port_buf_);
                }
                return;
            }
            if (lay.start_lan_btn.contains(x, y)) {
                focused_ = FOCUS_NONE;
                if (snap.lan_hosting) kind = "stop_lan";
                else { kind = "start_lan"; a1 = lan_name_buf_.empty() ? "VCPE LAN Room" : lan_name_buf_; i1 = parse_port(lan_port_buf_); }
                return;
            }
            if (lay.join_my_lan_btn.contains(x, y) && snap.lan_hosting) {
                kind = "connect"; a1 = "127.0.0.1"; i1 = snap.lan_host_port; active_tab_ = TAB_VOICE;
            }
        }
    }

    static std::string random_code6() {
        uint64_t t = static_cast<uint64_t>(
            std::chrono::steady_clock::now().time_since_epoch().count());
        uint32_t v = static_cast<uint32_t>((t ^ (t >> 17)) * 2654435761u);
        int code = 100000 + static_cast<int>(v % 900000u);
        return std::to_string(code);
    }

    std::string* active_buf_locked() {
        switch (focused_) {
            case FOCUS_SRV_NAME: return &srv_name_buf_;
            case FOCUS_SRV_IP: return &srv_ip_buf_;
            case FOCUS_SRV_PORT: return &srv_port_buf_;
            case FOCUS_LAN_NAME: return &lan_name_buf_;
            case FOCUS_LAN_PORT: return &lan_port_buf_;
            case FOCUS_TUN_ADDR: return &tun_addr_buf_;
            case FOCUS_TUN_CODE: return &tun_code_buf_;
            case FOCUS_LAN_TUN_CODE: return &lan_tun_code_buf_;
            default: return nullptr;
        }
    }
    void backspace_locked() { if (auto* b = active_buf_locked(); b && !b->empty()) b->pop_back(); }
    void append_char_locked(char ch) {
        auto* b = active_buf_locked();
        if (!b) return;
        if (focused_ == FOCUS_SRV_IP) { if (((ch >= '0' && ch <= '9') || ch == '.') && b->size() < 40) b->push_back(ch); }
        else if (focused_ == FOCUS_SRV_PORT || focused_ == FOCUS_LAN_PORT) { if (ch >= '0' && ch <= '9' && b->size() < 5) b->push_back(ch); }
        else if (focused_ == FOCUS_TUN_CODE || focused_ == FOCUS_LAN_TUN_CODE) { if (ch >= '0' && ch <= '9' && b->size() < 6) b->push_back(ch); }
        else if (focused_ == FOCUS_TUN_ADDR) {
            if (((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '-' || ch == '.' || ch == ':' || ch == '/') && b->size() < 64) {
                b->push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
            }
        }
        else { if (ch >= 0x20 && ch <= 0x7E && ch != '|' && ch != ',' && b->size() < 22) b->push_back(ch); }
    }
    void apply_key_tok_locked(const std::string& tok) {
        if (tok == "SHIFT") touch_upper_ = !touch_upper_;
        else if (tok == "BKSP") backspace_locked();
        else if (tok == "CLR") { if (auto* b = active_buf_locked()) b->clear(); }
        else if (tok == "OK") focused_ = FOCUS_NONE;
        else if (tok == "SPACE") append_char_locked(' ');
        else if (tok.size() == 1) append_char_locked(tok[0]);
    }
    static char decode_android_key(int keycode, int uchar, bool shift) {
        if (uchar >= 0x20 && uchar <= 0x7E) return static_cast<char>(uchar);
        if (keycode >= 7 && keycode <= 16) return static_cast<char>('0' + (keycode - 7));
        if (keycode >= 144 && keycode <= 153) return static_cast<char>('0' + (keycode - 144));
        if (keycode >= 29 && keycode <= 54) return static_cast<char>((shift ? 'A' : 'a') + (keycode - 29));
        if (keycode == 56 || keycode == 158) return '.';
        if (keycode == 62) return ' ';
        if (keycode == 69) return shift ? '_' : '-';
        return '\0';
    }
    static void dispatch_action(const UiCallbacks& cb, const std::string& k,
                                const std::string& a1, const std::string& a2, int i1, const UiSnapshot& snap) {
        if (k.empty()) return;
        if (k == "connect" && cb.on_connect) cb.on_connect(a1, i1);
        else if (k == "disconnect" && cb.on_disconnect) cb.on_disconnect();
        else if (k == "mic" && cb.on_set_mic_muted) cb.on_set_mic_muted(!snap.mic_muted);
        else if (k == "deafen" && cb.on_set_deafened) cb.on_set_deafened(!snap.deafened);
        else if (k == "ns" && cb.on_set_noise_suppression) cb.on_set_noise_suppression(!snap.noise_suppression);
        else if (k == "loopback" && cb.on_set_loopback) cb.on_set_loopback(!snap.loopback);
        else if (k == "scan" && cb.on_scan_lan) cb.on_scan_lan();
        else if (k == "add_server" && cb.on_add_server) cb.on_add_server(a1, a2, i1);
        else if (k == "del_server" && cb.on_remove_server) cb.on_remove_server(i1);
        else if (k == "start_lan" && cb.on_start_lan) cb.on_start_lan(a1, i1);
        else if (k == "stop_lan" && cb.on_stop_lan) cb.on_stop_lan();
        else if (k == "join_tunnel" && cb.on_join_tunnel) cb.on_join_tunnel(a1, a2);
        else if (k == "leave_tunnel" && cb.on_leave_tunnel) cb.on_leave_tunnel();
        else if (k == "scan_tunnels" && cb.on_scan_tunnels) cb.on_scan_tunnels();
        else if (k == "start_host_tunnel" && cb.on_start_host_tunnel) cb.on_start_host_tunnel(a1, i1, !a2.empty(), a2);
        else if (k == "stop_host_tunnel" && cb.on_stop_host_tunnel) cb.on_stop_host_tunnel();
    }

    // --- Primitive & Bevel Helpers (Sharp Square, Zero Circles) ---

    void push_tri(std::vector<Vertex>& dst,
                  float x0, float y0, float u0, float v0,
                  float x1, float y1, float u1, float v1,
                  float x2, float y2, float u2, float v2, const Color& c) {
        dst.push_back({x0, y0, u0, v0, c.r, c.g, c.b, c.a});
        dst.push_back({x1, y1, u1, v1, c.r, c.g, c.b, c.a});
        dst.push_back({x2, y2, u2, v2, c.r, c.g, c.b, c.a});
    }
    void push_quad(std::vector<Vertex>& dst, float x, float y, float w, float h,
                   float u0, float v0, float u1, float v1, const Color& c) {
        push_tri(dst, x, y, u0, v0, x + w, y, u1, v0, x + w, y + h, u1, v1, c);
        push_tri(dst, x, y, u0, v0, x + w, y + h, u1, v1, x, y + h, u0, v1, c);
    }
    void draw_rect(const Rect& r, const Color& c) {
        if (r.w <= 0.0f || r.h <= 0.0f) return;
        push_quad(solid_verts_, snapf(r.x), snapf(r.y), snapf(r.w), snapf(r.h), 0.5f, 0.5f, 0.5f, 0.5f, c);
    }
    void draw_border(const Rect& r, const Color& c, float t) {
        float tt = std::max(1.0f, snapf(t));
        draw_rect(Rect{r.x, r.y, r.w, tt}, c);
        draw_rect(Rect{r.x, r.y + r.h - tt, r.w, tt}, c);
        draw_rect(Rect{r.x, r.y, tt, r.h}, c);
        draw_rect(Rect{r.x + r.w - tt, r.y, tt, r.h}, c);
    }

    // Returns the optically centered visible face Rect (excluding outer outline & bottom bevel lip)
    Rect draw_bevel(const Rect& r, const Color& face, const Color& top_hi, const Color& bot_lip,
                    float s, float lip_px = 3.0f, bool pressed = false) {
        float o = std::max(2.0f, snapf(2.0f * s * 0.75f));
        float hi = std::max(1.0f, snapf(2.0f * s * 0.75f));
        float lp = pressed ? std::max(1.0f, snapf(1.0f * s * 0.75f)) : std::max(2.0f, snapf(lip_px * s * 0.75f));
        draw_rect(r, kOutline);
        Rect in{r.x + o, r.y + o, r.w - 2.0f * o, r.h - 2.0f * o};
        draw_rect(in, pressed ? darken(face, 0.86f) : face);
        if (!pressed) {
            draw_rect(Rect{in.x, in.y, in.w, hi}, top_hi);
            draw_rect(Rect{in.x, in.y, std::max(1.0f, snapf(hi * 0.55f)), in.h - lp}, top_hi);
            draw_rect(Rect{in.x, in.y + in.h - lp, in.w, lp}, bot_lip);
            return Rect{in.x, in.y + hi * 0.5f, in.w, in.h - lp - hi * 0.5f};
        }
        draw_rect(Rect{in.x, in.y, in.w, lp}, kWellTop);
        return Rect{in.x, in.y + lp, in.w, in.h - lp};
    }

    void draw_well(const Rect& r, bool focused, float s) {
        float o = std::max(2.0f, snapf(2.0f * s * 0.7f));
        draw_rect(r, focused ? kGreenTop : kOutline);
        Rect in{r.x + o, r.y + o, r.w - 2.0f * o, r.h - 2.0f * o};
        draw_rect(in, kWellBg);
        draw_rect(Rect{in.x, in.y, in.w, std::max(1.0f, snapf(o * 0.8f))}, kWellTop);
        draw_rect(Rect{in.x, in.y + in.h - 1.0f, in.w, 1.0f}, kWellBot);
    }

    void draw_icon(int icon_id, const Rect& r, const Color& tint = kTextWhite) {
        float col = static_cast<float>(icon_id % vcpe_icons::kCols);
        float row = static_cast<float>(icon_id / vcpe_icons::kCols);
        float u0 = (col * 16.0f) / static_cast<float>(vcpe_icons::kAtlasW);
        float v0 = (row * 16.0f) / static_cast<float>(vcpe_icons::kAtlasH);
        float u1 = ((col + 1.0f) * 16.0f) / static_cast<float>(vcpe_icons::kAtlasW);
        float v1 = ((row + 1.0f) * 16.0f) / static_cast<float>(vcpe_icons::kAtlasH);
        push_quad(icon_verts_, snapf(r.x), snapf(r.y), snapf(r.w), snapf(r.h), u0, v0, u1, v1, tint);
    }

    // --- Authentic Minecraft-Seven-v4 Pixel Font Rendering ---

    float measure_text(const std::string& text, int px_scale) const {
        float total = 0.0f;
        for (unsigned char ch : text) {
            if (ch < 0x20 || ch > 0x7E) ch = '?';
            total += static_cast<float>(vcpe_font::kGlyphAdv[ch - 0x20] * px_scale);
        }
        return total;
    }

    std::string ellipsize(const std::string& text, int px_scale, float max_w) const {
        if (measure_text(text, px_scale) <= max_w) return text;
        std::string out = text;
        while (!out.empty() && measure_text(out + "..", px_scale) > max_w) out.pop_back();
        return out.empty() ? "." : (out + "..");
    }

    void draw_text(float x, float y, const std::string& text, int px_scale, const Color& c, bool shadow = true) {
        if (px_scale < 1) px_scale = 1;
        const float gw = static_cast<float>(vcpe_font::kCellW * px_scale);
        const float gh = static_cast<float>(vcpe_font::kCellH * px_scale);
        float cx = std::floor(x);
        float cy = std::floor(y);
        for (unsigned char ch : text) {
            if (ch < 0x20 || ch > 0x7E) ch = '?';
            int gi = static_cast<int>(ch) - 0x20;
            if (ch != ' ') {
                float u0 = static_cast<float>((gi % vcpe_font::kCols) * vcpe_font::kCellW) / static_cast<float>(vcpe_font::kAtlasW);
                float v0 = static_cast<float>((gi / vcpe_font::kCols) * vcpe_font::kCellH) / static_cast<float>(vcpe_font::kAtlasH);
                float u1 = static_cast<float>((gi % vcpe_font::kCols + 1) * vcpe_font::kCellW) / static_cast<float>(vcpe_font::kAtlasW);
                float v1 = static_cast<float>((gi / vcpe_font::kCols + 1) * vcpe_font::kCellH) / static_cast<float>(vcpe_font::kAtlasH);
                if (shadow) {
                    push_quad(text_verts_, cx + px_scale, cy + px_scale, gw, gh, u0, v0, u1, v1,
                              Color{kTextShadow.r, kTextShadow.g, kTextShadow.b, c.a * 0.85f});
                }
                push_quad(text_verts_, cx, cy, gw, gh, u0, v0, u1, v1, c);
            }
            cx += static_cast<float>(vcpe_font::kGlyphAdv[gi] * px_scale);
        }
    }

    // Center text optically using cap height (7px inside 12px cell, top margin 1px)
    void draw_text_centered(const Rect& r, const std::string& text, int px_scale, const Color& c, bool shadow = true) {
        std::string fit = ellipsize(text, px_scale, std::max(8.0f, r.w - 6.0f));
        float tw = measure_text(fit, px_scale);
        float cap = static_cast<float>(vcpe_font::kCapHeight * px_scale);
        float ty = r.y + (r.h - cap) * 0.5f - static_cast<float>(px_scale);
        draw_text(r.x + (r.w - tw) * 0.5f, ty, fit, px_scale, c, shadow);
    }

    void draw_btn(const Rect& r, const std::string& label, int icon_id,
                  const Color& face, const Color& top_hi, const Color& bot_lip,
                  const Color& text_col, int font_px, float s, bool shadow = true) {
        bool pressed = cur_pdown_ && r.contains(cur_px_, cur_py_);
        Rect f = draw_bevel(r, face, top_hi, bot_lip, s, 3.0f, pressed);
        if (icon_id >= 0 && !label.empty()) {
            float raw_isz = std::min(f.h - 4.0f, snapf(18.0f * s));
            float isz = (f.h - 4.0f >= 16.0f) ? std::min(snap_icon_px(raw_isz), snap_icon_px(f.h - 4.0f)) : snapf(raw_isz);
            if (isz > f.h - 4.0f) isz = 16.0f;
            float gap = snapf(6.0f * s);
            std::string fit = ellipsize(label, font_px, std::max(8.0f, f.w - isz - gap - 6.0f));
            float tw = measure_text(fit, font_px);
            float sx = f.x + (f.w - (isz + gap + tw)) * 0.5f;
            draw_icon(icon_id, Rect{snapf(sx), snapf(f.y + (f.h - isz) * 0.5f), isz, isz}, text_col);
            float cap = static_cast<float>(vcpe_font::kCapHeight * font_px);
            draw_text(sx + isz + gap, f.y + (f.h - cap) * 0.5f - static_cast<float>(font_px), fit, font_px, text_col, shadow);
        } else if (icon_id >= 0) {
            float max_i = std::min(f.w - 4.0f, f.h - 4.0f);
            float isz = (max_i >= 16.0f) ? std::min(snap_icon_px(max_i), static_cast<float>(static_cast<int>(max_i / 16.0f) * 16)) : snapf(max_i);
            draw_icon(icon_id, Rect{snapf(f.x + (f.w - isz) * 0.5f), snapf(f.y + (f.h - isz) * 0.5f), isz, isz}, text_col);
        } else {
            draw_text_centered(f, label, font_px, text_col, shadow);
        }
    }

    void draw_input(const Rect& r, const std::string& val, bool focused, bool blink, int font_px, float s) {
        draw_well(r, focused, s);
        std::string shown = val + ((focused && blink) ? "_" : "");
        float max_w = r.w - 16.0f;
        while (shown.size() > 1 && measure_text(shown, font_px) > max_w) shown.erase(shown.begin());
        float cap = static_cast<float>(vcpe_font::kCapHeight * font_px);
        draw_text(r.x + 8.0f, r.y + (r.h - cap) * 0.5f - static_cast<float>(font_px), shown, font_px, kTextWhite, false);
    }

    void draw_avatar(const Rect& r, const std::string& name, GLuint tex, bool has_tex, bool speaking, float s) {
        float bt = std::max(2.0f, snapf(2.0f * s * 0.75f));
        draw_border(Rect{r.x - bt, r.y - bt, r.w + 2.0f * bt, r.h + 2.0f * bt}, speaking ? kGreenTop : kOutline, bt);
        if (has_tex && tex != 0) {
            avatar_draws_.push_back(AvatarDraw{tex, r});
        } else {
            draw_rect(r, rgba(avatar_swatch_for_name(name.empty() ? "Player" : name), 1.0f));
            std::string initial(1, name.empty() ? '?' : static_cast<char>(std::toupper(static_cast<unsigned char>(name[0]))));
            int ips = std::max(2, static_cast<int>(std::floor(r.h / 11.0f)));
            draw_text_centered(r, initial, ips, kTextWhite, true);
        }
    }

    // --- Crisp OreUI Square Floating Menu Button (Exact Integer Pixel Scaling) ---

    void render_floating_square_mic(const Rect& r, float s, double t, const UiSnapshot& snap, bool pressed) {
        const float speak = clampf(std::max(snap.local_rms, snap.remote_rms) * 3.5f, 0.0f, 1.0f);
        const bool is_speaking = snap.connected && speak > 0.08f && !snap.deafened;

        const Color face = snap.deafened ? kRedFace
                         : (snap.connected ? (snap.mic_muted ? kDarkBtnFace : kGreenFace) : kPanelBg);
        const Color top  = snap.deafened ? kRedTop
                         : (snap.connected ? (snap.mic_muted ? kDarkBtnTop  : kGreenTop)  : kPanelHi);
        const Color bot  = snap.deafened ? kRedBot
                         : (snap.connected ? (snap.mic_muted ? kDarkBtnBot  : kGreenBot)  : kPanelSh);

        // Flush highlight border only while actively speaking (snug against outer outline)
        if (is_speaking) {
            float bt = 2.0f;
            draw_border(Rect{r.x - bt, r.y - bt, r.w + 2.0f * bt, r.h + 2.0f * bt}, kGreenTop, bt);
        }

        Rect f = draw_bevel(r, face, top, bot, s, 4.0f, pressed);

        const int k = std::max(2, static_cast<int>(std::round(2.0f * s)));
        float isz = 16.0f * static_cast<float>(k);
        while (isz > std::min(f.w, f.h) - 4.0f && isz > 16.0f) {
            isz -= 16.0f;
        }
        const float ix = snapf(f.x + (f.w - isz) * 0.5f);
        const float iy = snapf(f.y + (f.h - isz) * 0.5f);

        const int icon_id = snap.deafened ? vcpe_icons::ICON_DEAFENED
                          : (snap.mic_muted ? vcpe_icons::ICON_MIC_MUTED : vcpe_icons::ICON_MIC_ON);

        // Subtle pixel drop shadow matching Minecraft UI style
        const float sh = static_cast<float>(std::max(1, k));
        draw_icon(icon_id, Rect{ix + sh, iy + sh, isz, isz}, rgba(0x141415, 0.75f));
        draw_icon(icon_id, Rect{ix, iy, isz, isz}, kTextWhite);

        // Integrated state indicators cleanly inset inside the button face (zero floating clutter)
        const float bar_h = 3.0f;
        const float pad_x = std::max(3.0f, snapf(4.0f * s));
        const float track_w = std::max(6.0f, f.w - 2.0f * pad_x);
        if (snap.connecting) {
            float bar_y = snapf(f.y + f.h - bar_h - 3.0f);
            draw_rect(Rect{f.x + pad_x, bar_y, track_w, bar_h}, rgba(0x141415, 0.55f));
            float seg_w = std::max(6.0f, snapf(track_w * 0.34f));
            float pos = static_cast<float>(0.5 + 0.5 * std::sin(t * 4.5));
            draw_rect(Rect{snapf(f.x + pad_x + (track_w - seg_w) * pos), bar_y, seg_w, bar_h}, kGoldAccent);
        } else if (snap.connected && snap.mic_muted && !snap.deafened) {
            // Crisp top gold accent bar indicating muted state
            draw_rect(Rect{snapf(f.x + pad_x), snapf(f.y + 3.0f), track_w, bar_h}, kGoldAccent);
        } else if (snap.connected && !snap.deafened && speak > 0.04f) {
            // Crisp integrated bottom voice-level bar
            float bar_y = snapf(f.y + f.h - bar_h - 3.0f);
            draw_rect(Rect{f.x + pad_x, bar_y, track_w, bar_h}, rgba(0x141415, 0.45f));
            draw_rect(Rect{f.x + pad_x, bar_y, snapf(track_w * speak), bar_h}, kTextWhite);
        }
    }

    // --- Full 3-Tab Polished Square Panel ---

    void render_panel_ui(int vp_w, int vp_h, const Layout& lay, const UiSnapshot& snap,
                         TabId tab, bool adding, FocusField foc,
                         const std::string& s_name, const std::string& s_ip, const std::string& s_port,
                         const std::string& l_name, const std::string& l_port, bool l_priv, const std::string& l_tcode,
                         const std::string& t_addr, const std::string& t_code,
                         bool blink, bool kbd_upper, double t) {
        const float s = lay.scale;
        const int fpx = lay.font_px;
        const int fpx_sm = std::max(1, fpx - (fpx >= 3 ? 1 : 0));

        draw_rect(Rect{0.0f, 0.0f, static_cast<float>(vp_w), static_cast<float>(vp_h)}, kBgBackdrop);
        draw_bevel(lay.panel, kPanelBg, kPanelHi, kPanelSh, s, 4.0f);

        // Seamless Header Bar
        float border_o = std::max(2.0f, snapf(2.0f * s * 0.75f));
        Rect hdr{lay.panel.x + border_o, lay.panel.y + border_o, lay.panel.w - 2.0f * border_o, lay.hdr_h - border_o};
        draw_rect(hdr, kHeaderBg);
        draw_rect(Rect{hdr.x, hdr.y + hdr.h - 2.0f, hdr.w, 2.0f}, kOutline);

        float isz = snap_icon_px(std::min(hdr.h - 10.0f, snapf(24.0f * s)));
        if (isz > hdr.h - 6.0f) isz = 16.0f;
        draw_icon(vcpe_icons::ICON_MIC_ON, Rect{snapf(hdr.x + snapf(12.0f * s)), snapf(hdr.y + (hdr.h - isz) * 0.5f), isz, isz}, kTextWhite);
        float cap_h = static_cast<float>(vcpe_font::kCapHeight * fpx);
        draw_text(hdr.x + snapf(12.0f * s) + isz + snapf(8.0f * s), hdr.y + (hdr.h - cap_h) * 0.5f - fpx, "VCPE", fpx, kTextWhite);

        // Seamless Folder-Style 4 Tabs
        static const char* kTabs[4] = {"VOICE", "SERVERS", "TUNNEL", "LAN HOST"};
        for (int i = 0; i < 4; ++i) {
            Rect tr = lay.tab_btn[i];
            bool act = (static_cast<int>(tab) == i);
            bool tp = cur_pdown_ && tr.contains(cur_px_, cur_py_);
            if (act) {
                draw_rect(tr, kOutline);
                Rect ti{tr.x + 2.0f, tr.y + 2.0f, tr.w - 4.0f, tr.h};  // merges seamlessly into panel!
                draw_rect(ti, kPanelBg);
                draw_rect(Rect{ti.x, ti.y, ti.w, std::max(2.0f, snapf(3.0f * s))}, (i == 2) ? kGoldAccent : kGreenTop);
                draw_text_centered(Rect{ti.x, ti.y + 3.0f, ti.w, ti.h - 5.0f}, kTabs[i], fpx_sm, kTextWhite);
            } else {
                draw_rect(tr, kOutline);
                Rect ti{tr.x + 2.0f, tr.y + 2.0f, tr.w - 4.0f, tr.h - 4.0f};
                draw_rect(ti, tp ? kDarkBtnFace : kDarkBtnBot);
                draw_text_centered(ti, kTabs[i], fpx_sm, kTextMuted);
            }
        }

        // Right-aligned Player Profile Chip + Close Button
        std::string gname = snap.game_username.empty() ? "Player" : snap.game_username;
        Rect av_r{lay.close_btn.x - snapf(38.0f * s), hdr.y + (hdr.h - snapf(28.0f * s)) * 0.5f, snapf(28.0f * s), snapf(28.0f * s)};
        draw_avatar(av_r, gname, local_avatar_tex_, snap.local_avatar.valid, false, s);
        float max_nw = std::max(28.0f, av_r.x - (lay.tab_btn[3].x + lay.tab_btn[3].w + 16.0f));
        std::string gfit = ellipsize(gname, fpx_sm, max_nw);
        float cap_sm = static_cast<float>(vcpe_font::kCapHeight * fpx_sm);
        draw_text(av_r.x - measure_text(gfit, fpx_sm) - 10.0f, hdr.y + (hdr.h - cap_sm) * 0.5f - fpx_sm, gfit, fpx_sm, kTextLight);

        draw_btn(lay.close_btn, "", vcpe_icons::ICON_CLOSE, kRedFace, kRedTop, kRedBot, kTextWhite, fpx_sm, s);

        const float body_y = lay.panel.y + lay.hdr_h + snapf(12.0f * s);
        const float pad = snapf(14.0f * s);
        const float cw = lay.panel.w - 2.0f * pad;

        if (tab == TAB_VOICE) render_tab_voice(lay, snap, body_y, pad, cw, fpx, fpx_sm, s, t);
        else if (tab == TAB_SERVERS) render_tab_servers(lay, snap, adding, foc, s_name, s_ip, s_port, fpx_sm, s, blink);
        else if (tab == TAB_TUNNEL) render_tab_tunnel(lay, snap, foc, t_addr, t_code, fpx_sm, s, blink);
        else render_tab_lan(lay, snap, foc, l_name, l_port, l_priv, l_tcode, body_y, pad, cw, fpx, fpx_sm, s, blink);

        if (foc != FOCUS_NONE && !lay.keys.empty()) {
            Rect kp_bg{lay.panel.x + 4.0f, lay.panel.y + snapf(440.0f * s), lay.panel.w - 8.0f, snapf(104.0f * s)};
            draw_rect(kp_bg, kHeaderBg);
            draw_border(kp_bg, kOutline, 2.0f);
            for (const auto& kb : lay.keys) {
                Color fc = kGrayFace, tc = kGrayTop, bc = kGrayBot, fg = kTextDark;
                bool sh = false;
                if (kb.value == "OK") { fc = kGreenFace; tc = kGreenTop; bc = kGreenBot; fg = kTextWhite; sh = true; }
                else if (kb.value == "CLR") { fc = kRedFace; tc = kRedTop; bc = kRedBot; fg = kTextWhite; sh = true; }
                else if (kb.value == "BKSP" || kb.value == "SHIFT") {
                    fc = kDarkBtnFace; tc = kDarkBtnTop; bc = kDarkBtnBot;
                    fg = (kb.value == "SHIFT" && !kbd_upper) ? kGoldAccent : kTextWhite; sh = true;
                }
                draw_btn(kb.rect, kb.label, -1, fc, tc, bc, fg, fpx_sm, s, sh);
            }
        }
    }

    void render_tab_voice(const Layout& lay, const UiSnapshot& snap, float body_y, float pad, float cw,
                          int fpx, int fpx_sm, float s, double t) {
        const float gap = snapf(10.0f * s);
        const float tw = snapf((cw - gap) * 0.5f);
        const float th = snapf(82.0f * s);
        const float local_lvl = clampf(snap.local_rms * 3.5f, 0.0f, 1.0f);
        const float remote_lvl = clampf(snap.remote_rms * 3.5f, 0.0f, 1.0f);

        for (int i = 0; i < 6; ++i) {
            Rect tile{lay.panel.x + pad + (i % 2) * (tw + gap), body_y + (i / 2) * (th + gap), tw, th};
            bool occ = i < static_cast<int>(snap.roster.size()) && !snap.roster[i].empty();
            bool is_self = occ && snap.connected && snap.roster[i] == snap.assigned_name;
            bool speaking = occ && snap.connected &&
                            (is_self ? (local_lvl > 0.08f && !snap.mic_muted && !snap.deafened)
                                     : (remote_lvl > 0.08f && !snap.deafened));

            draw_well(tile, speaking, s);
            Rect av{tile.x + snapf(14.0f * s), tile.y + (th - snapf(52.0f * s)) * 0.5f, snapf(52.0f * s), snapf(52.0f * s)};
            if (occ) {
                const std::string& nm = snap.roster[i];
                bool has_pic = is_self ? snap.local_avatar.valid : snap.slot_avatars[i].valid;
                GLuint atex = is_self ? local_avatar_tex_ : slot_avatar_tex_[i];
                draw_avatar(av, nm, atex, has_pic, speaking, s);
                float tx = av.x + av.w + snapf(14.0f * s);
                float mw = tile.x + tile.w - tx - snapf(12.0f * s);
                draw_text(tx, tile.y + snapf(22.0f * s), ellipsize(nm, fpx, mw), fpx, kTextWhite);
                std::string tag = is_self
                                      ? (snap.deafened ? "DEAFENED" : (snap.mic_muted ? "MUTED" : (speaking ? "SPEAKING" : "YOU")))
                                      : (speaking ? "SPEAKING" : "CONNECTED");
                Color tcol = (is_self && snap.deafened) ? kRedTop
                           : (is_self && snap.mic_muted) ? kGoldAccent
                           : (speaking ? kGreenTop : kTextMuted);
                draw_text(tx, tile.y + snapf(44.0f * s), tag, fpx_sm, tcol, false);
            } else {
                draw_rect(av, kCardBg);
                draw_border(av, kOutline, 2.0f);
                draw_text_centered(av, std::to_string(i + 1), fpx, kTextMuted, false);
                float cap_sm = static_cast<float>(vcpe_font::kCapHeight * fpx_sm);
                draw_text(av.x + av.w + snapf(14.0f * s), tile.y + (th - cap_sm) * 0.5f - fpx_sm, "OPEN SLOT", fpx_sm, kTextMuted, false);
            }
        }

        // Uniform 10px gap to Status & Meter Bar
        Rect st{lay.panel.x + pad, body_y + 3.0f * th + 2.0f * gap + gap, cw, snapf(32.0f * s)};
        draw_well(st, false, s);
        std::string status_txt = snap.status_line.empty() ? "OFFLINE" : snap.status_line;
        if (!snap.connected && !snap.tunnel_guest_status.empty() && snap.tunnel_guest_status != "OFFLINE") {
            status_txt = snap.tunnel_guest_status;
        }
        std::string info = status_txt +
                           "  |  TX:" + std::to_string(snap.tx_packets) + "  RX:" + std::to_string(snap.rx_packets);
        Color sc = snap.connected ? kGreenTop
                 : (snap.room_full || status_txt.find("ERROR") != std::string::npos ? kRedTop
                 : (snap.connecting || status_txt.find("CONNECTING") != std::string::npos ? kGoldAccent : kTextLight));
        float cap_sm = static_cast<float>(vcpe_font::kCapHeight * fpx_sm);
        draw_text(st.x + snapf(10.0f * s), st.y + (st.h - cap_sm) * 0.5f - fpx_sm,
                  ellipsize(info, fpx_sm, st.w - snapf(114.0f * s)), fpx_sm, sc, false);

        Rect mb{st.x + st.w - snapf(94.0f * s), st.y + snapf(9.0f * s), snapf(84.0f * s), snapf(14.0f * s)};
        draw_rect(mb, kHeaderBg);
        float lvl = clampf(std::max(local_lvl, remote_lvl), 0.0f, 1.0f);
        if (snap.connected && !snap.deafened && lvl > 0.01f) {
            draw_rect(Rect{mb.x + 2.0f, mb.y + 2.0f, (mb.w - 4.0f) * lvl, mb.h - 4.0f}, kGreenTop);
        } else if (snap.connecting) {
            float pos = static_cast<float>(0.5 + 0.5 * std::sin(t * 5.0));
            draw_rect(Rect{mb.x + 2.0f + (mb.w - 22.0f) * pos, mb.y + 2.0f, 18.0f, mb.h - 4.0f}, kGoldAccent);
        }

        // Bottom Dock Buttons (5 equal-width buttons including RNNoise NS toggle!)
        const bool active = snap.connected || snap.connecting;
        draw_btn(lay.join_btn, active ? "LEAVE" : "JOIN",
                 active ? vcpe_icons::ICON_CLOSE : vcpe_icons::ICON_PLAY,
                 active ? kRedFace : kGreenFace, active ? kRedTop : kGreenTop, active ? kRedBot : kGreenBot,
                 kTextWhite, fpx_sm, s);
        draw_btn(lay.mic_btn, snap.mic_muted ? "MUTED" : "MIC ON",
                 snap.mic_muted ? vcpe_icons::ICON_MIC_MUTED : vcpe_icons::ICON_MIC_ON,
                 snap.mic_muted ? kRedFace : kGrayFace, snap.mic_muted ? kRedTop : kGrayTop, snap.mic_muted ? kRedBot : kGrayBot,
                 snap.mic_muted ? kTextWhite : kTextDark, fpx_sm, s, snap.mic_muted);
        draw_btn(lay.deafen_btn, snap.deafened ? "DEAF" : "AUDIO",
                 snap.deafened ? vcpe_icons::ICON_DEAFENED : vcpe_icons::ICON_SPEAKER_ON,
                 snap.deafened ? kRedFace : kGrayFace, snap.deafened ? kRedTop : kGrayTop, snap.deafened ? kRedBot : kGrayBot,
                 snap.deafened ? kTextWhite : kTextDark, fpx_sm, s, snap.deafened);
        draw_btn(lay.ns_btn, snap.noise_suppression ? "NS:ON" : "NS:OFF",
                 -1,
                 snap.noise_suppression ? kGreenFace : kDarkBtnFace,
                 snap.noise_suppression ? kGreenTop : kDarkBtnTop,
                 snap.noise_suppression ? kGreenBot : kDarkBtnBot,
                 kTextWhite, fpx_sm, s);
        draw_btn(lay.test_btn, snap.loopback ? "TEST ON" : "TEST",
                 vcpe_icons::ICON_TEST,
                 snap.loopback ? kBlueFace : kDarkBtnFace, snap.loopback ? kBlueTop : kDarkBtnTop, snap.loopback ? kBlueBot : kDarkBtnBot,
                 kTextWhite, fpx_sm, s);
    }

    void render_tab_servers(const Layout& lay, const UiSnapshot& snap, bool adding, FocusField foc,
                            const std::string& s_name, const std::string& s_ip, const std::string& s_port,
                            int fpx_sm, float s, bool blink) {
        const Rect& lc = lay.saved_card;
        const Rect& rc = lay.lan_card;
        const float isz = snap_icon_px(snapf(16.0f * s));
        const float cap_sm = static_cast<float>(vcpe_font::kCapHeight * fpx_sm);

        draw_well(lc, false, s);
        draw_icon(vcpe_icons::ICON_SERVER, Rect{snapf(lc.x + snapf(10.0f * s)), snapf(lc.y + snapf(22.0f * s) - isz * 0.5f), isz, isz}, kTextLight);
        draw_text(lc.x + snapf(10.0f * s) + isz + snapf(8.0f * s), lc.y + snapf(22.0f * s) - cap_sm * 0.5f - fpx_sm, "SERVER LIST", fpx_sm, kTextWhite);
        draw_btn(lay.add_srv_btn, "ADD", vcpe_icons::ICON_ADD, kGreenFace, kGreenTop, kGreenBot, kTextWhite, fpx_sm, s);

        if (snap.saved_servers.empty()) {
            draw_text(lc.x + snapf(12.0f * s), lc.y + snapf(58.0f * s), "No saved servers yet.", fpx_sm, kTextMuted, false);
            draw_text(lc.x + snapf(12.0f * s), lc.y + snapf(78.0f * s), "Press ADD to save one.", fpx_sm, kTextMuted, false);
        } else {
            for (int i = 0; i < lay.saved_visible; ++i) {
                const auto& srv = snap.saved_servers[i];
                Rect row{lc.x + snapf(8.0f * s), lc.y + snapf(46.0f * s) + i * snapf(52.0f * s), lc.w - snapf(16.0f * s), snapf(44.0f * s)};
                draw_rect(row, kCardBg);
                draw_border(row, kOutline, 2.0f);
                float max_tw = std::max(36.0f, lay.saved_join_btn[i].x - row.x - snapf(16.0f * s));
                draw_text(row.x + snapf(8.0f * s), row.y + snapf(7.0f * s), ellipsize(srv.name, fpx_sm, max_tw), fpx_sm, kTextWhite);
                draw_text(row.x + snapf(8.0f * s), row.y + snapf(23.0f * s), ellipsize(srv.ip + ":" + std::to_string(srv.port), fpx_sm, max_tw), fpx_sm, kTextMuted, false);
                draw_btn(lay.saved_join_btn[i], "JOIN", -1, kGreenFace, kGreenTop, kGreenBot, kTextWhite, fpx_sm, s);
                draw_btn(lay.saved_del_btn[i], "", vcpe_icons::ICON_DELETE, kRedFace, kRedTop, kRedBot, kTextWhite, fpx_sm, s);
            }
        }

        draw_well(rc, false, s);
        draw_icon(vcpe_icons::ICON_LAN, Rect{snapf(rc.x + snapf(10.0f * s)), snapf(rc.y + snapf(22.0f * s) - isz * 0.5f), isz, isz}, kGreenTop);
        draw_text(rc.x + snapf(10.0f * s) + isz + snapf(8.0f * s), rc.y + snapf(22.0f * s) - cap_sm * 0.5f - fpx_sm, "LAN & PUBLIC", fpx_sm, kTextWhite);
        draw_btn(lay.scan_lan_btn, "SCAN", vcpe_icons::ICON_SCAN, kDarkBtnFace, kDarkBtnTop, kDarkBtnBot, kTextWhite, fpx_sm, s);

        const bool has_tg = (snap.tunnel_guest_live && snap.tunnel_guest_port > 0);
        if (snap.lan_servers.empty() && snap.public_tunnels.empty() && !has_tg) {
            draw_text(rc.x + snapf(12.0f * s), rc.y + snapf(58.0f * s), "Scanning LAN & Public...", fpx_sm, kTextMuted, false);
        } else {
            for (int i = 0; i < lay.lan_visible; ++i) {
                Rect row{rc.x + snapf(8.0f * s), rc.y + snapf(46.0f * s) + i * snapf(52.0f * s), rc.w - snapf(16.0f * s), snapf(44.0f * s)};
                draw_rect(row, kCardBg);
                int idx = has_tg ? (i - 1) : i;
                bool is_pub = (!has_tg || i > 0) && idx >= static_cast<int>(snap.lan_servers.size());
                draw_border(row, (has_tg && i == 0) ? kGreenTop : (is_pub ? kGoldAccent : kOutline), 2.0f);
                float max_tw = std::max(36.0f, lay.lan_join_btn[i].x - row.x - snapf(16.0f * s));
                if (has_tg && i == 0) {
                    std::string ttitle = "TUNNEL (BETA): " + (snap.tunnel_guest_label.empty() ? "Remote" : snap.tunnel_guest_label);
                    draw_text(row.x + snapf(8.0f * s), row.y + snapf(7.0f * s), ellipsize(ttitle, fpx_sm, max_tw), fpx_sm, kGreenTop);
                    draw_text(row.x + snapf(8.0f * s), row.y + snapf(23.0f * s),
                              ellipsize("127.0.0.1:" + std::to_string(snap.tunnel_guest_port) + " (Cloudflare)", fpx_sm, max_tw),
                              fpx_sm, kTextLight, false);
                } else if (!is_pub) {
                    const auto& srv = snap.lan_servers[idx];
                    draw_text(row.x + snapf(8.0f * s), row.y + snapf(7.0f * s), ellipsize(srv.name, fpx_sm, max_tw), fpx_sm, kGreenTop);
                    draw_text(row.x + snapf(8.0f * s), row.y + snapf(23.0f * s),
                              ellipsize(srv.ip + ":" + std::to_string(srv.port) + " " + std::to_string(srv.count) + "/" + std::to_string(srv.max_players), fpx_sm, max_tw),
                              fpx_sm, kTextLight, false);
                } else {
                    int pi = idx - static_cast<int>(snap.lan_servers.size());
                    if (pi >= 0 && pi < static_cast<int>(snap.public_tunnels.size())) {
                        const auto& pt = snap.public_tunnels[pi];
                        draw_text(row.x + snapf(8.0f * s), row.y + snapf(7.0f * s),
                                  ellipsize("[PUBLIC] " + pt.name, fpx_sm, max_tw), fpx_sm, kGoldAccent);
                        draw_text(row.x + snapf(8.0f * s), row.y + snapf(23.0f * s),
                                  ellipsize(pt.slug + "  " + std::to_string(pt.count) + "/" + std::to_string(pt.max_players), fpx_sm, max_tw),
                                  fpx_sm, kTextLight, false);
                    }
                }
                draw_btn(lay.lan_join_btn[i], "JOIN", -1, kGreenFace, kGreenTop, kGreenBot, kTextWhite, fpx_sm, s);
            }
        }

        if (adding) {
            draw_bevel(lay.form_box, kCardBg, kPanelHi, kPanelSh, s, 3.0f);
            draw_text(lay.f_name_box.x, lay.form_box.y + snapf(8.0f * s), "SERVER NAME", fpx_sm, kTextLight, false);
            draw_text(lay.f_ip_box.x, lay.form_box.y + snapf(8.0f * s), "SERVER IP", fpx_sm, kTextLight, false);
            draw_text(lay.f_port_box.x, lay.form_box.y + snapf(8.0f * s), "PORT", fpx_sm, kTextLight, false);
            draw_input(lay.f_name_box, s_name, foc == FOCUS_SRV_NAME, blink, fpx_sm, s);
            draw_input(lay.f_ip_box, s_ip, foc == FOCUS_SRV_IP, blink, fpx_sm, s);
            draw_input(lay.f_port_box, s_port, foc == FOCUS_SRV_PORT, blink, fpx_sm, s);
            draw_btn(lay.f_save_btn, "SAVE SERVER", vcpe_icons::ICON_ADD, kGreenFace, kGreenTop, kGreenBot, kTextWhite, fpx_sm, s);
            draw_btn(lay.f_cancel_btn, "CANCEL", vcpe_icons::ICON_CLOSE, kGrayFace, kGrayTop, kGrayBot, kTextDark, fpx_sm, s, false);
        }
    }

    void render_tab_tunnel(const Layout& lay, const UiSnapshot& snap, FocusField foc,
                           const std::string& t_addr, const std::string& t_code,
                           int fpx_sm, float s, bool blink) {
        const Rect& lc = lay.tun_pub_card;
        const Rect& rc = lay.tun_join_card;
        const float isz = snap_icon_px(snapf(16.0f * s));
        const float cap_sm = static_cast<float>(vcpe_font::kCapHeight * fpx_sm);

        // Left Card: Auto-Discovered PUBLIC Tunnels (Beta)
        draw_well(lc, false, s);
        draw_icon(vcpe_icons::ICON_LAN, Rect{snapf(lc.x + snapf(10.0f * s)), snapf(lc.y + snapf(22.0f * s) - isz * 0.5f), isz, isz}, kGoldAccent);
        draw_text(lc.x + snapf(10.0f * s) + isz + snapf(8.0f * s), lc.y + snapf(22.0f * s) - cap_sm * 0.5f - fpx_sm, "PUBLIC TUNNELS (BETA)", fpx_sm, kGoldAccent);
        draw_btn(lay.tun_scan_btn, "SCAN", vcpe_icons::ICON_SCAN, kDarkBtnFace, kDarkBtnTop, kDarkBtnBot, kTextWhite, fpx_sm, s);

        if (snap.public_tunnels.empty()) {
            draw_text(lc.x + snapf(12.0f * s), lc.y + snapf(58.0f * s), "No public tunnels found.", fpx_sm, kTextMuted, false);
            draw_text(lc.x + snapf(12.0f * s), lc.y + snapf(78.0f * s), "Press SCAN to discover live", fpx_sm, kTextMuted, false);
            draw_text(lc.x + snapf(12.0f * s), lc.y + snapf(96.0f * s), "PUBLIC rooms automatically.", fpx_sm, kTextMuted, false);
        } else {
            for (int i = 0; i < lay.tun_pub_visible; ++i) {
                const auto& pt = snap.public_tunnels[i];
                Rect row{lc.x + snapf(8.0f * s), lc.y + snapf(46.0f * s) + i * snapf(52.0f * s), lc.w - snapf(16.0f * s), snapf(44.0f * s)};
                draw_rect(row, kCardBg);
                draw_border(row, kOutline, 2.0f);
                float max_tw = std::max(36.0f, lay.tun_pub_join_btn[i].x - row.x - snapf(16.0f * s));
                draw_text(row.x + snapf(8.0f * s), row.y + snapf(7.0f * s), ellipsize(pt.name, fpx_sm, max_tw), fpx_sm, kGreenTop);
                draw_text(row.x + snapf(8.0f * s), row.y + snapf(23.0f * s),
                          ellipsize(pt.slug + "  " + std::to_string(pt.count) + "/" + std::to_string(pt.max_players), fpx_sm, max_tw),
                          fpx_sm, kTextLight, false);
                draw_btn(lay.tun_pub_join_btn[i], "JOIN", -1, kGreenFace, kGreenTop, kGreenBot, kTextWhite, fpx_sm, s);
            }
        }

        // Right Card: Manual JOIN TUNNEL (Beta) (Public or Private 6-digit code)
        draw_well(rc, false, s);
        draw_icon(vcpe_icons::ICON_SERVER, Rect{snapf(rc.x + snapf(10.0f * s)), snapf(rc.y + snapf(22.0f * s) - isz * 0.5f), isz, isz}, kTextWhite);
        draw_text(rc.x + snapf(10.0f * s) + isz + snapf(8.0f * s), rc.y + snapf(22.0f * s) - cap_sm * 0.5f - fpx_sm, "JOIN TUNNEL (BETA)", fpx_sm, kTextWhite);

        draw_text(lay.tun_addr_box.x, lay.tun_addr_box.y - snapf(18.0f * s), "TUNNEL ADDRESS / SLUG", fpx_sm, kTextLight, false);
        draw_input(lay.tun_addr_box, t_addr, foc == FOCUS_TUN_ADDR, blink, fpx_sm, s);

        draw_text(lay.tun_code_box.x, lay.tun_code_box.y - snapf(18.0f * s), "6-DIGIT CODE (PRIVATE ONLY)", fpx_sm, kTextLight, false);
        draw_input(lay.tun_code_box, t_code, foc == FOCUS_TUN_CODE, blink, fpx_sm, s);

        draw_btn(lay.tun_join_btn, snap.tunnel_guest_live ? "LEAVE TUNNEL" : "JOIN TUNNEL (BETA)",
                 snap.tunnel_guest_live ? vcpe_icons::ICON_CLOSE : vcpe_icons::ICON_PLAY,
                 snap.tunnel_guest_live ? kRedFace : kGreenFace,
                 snap.tunnel_guest_live ? kRedTop : kGreenTop,
                 snap.tunnel_guest_live ? kRedBot : kGreenBot,
                 kTextWhite, fpx_sm, s);

        std::string st = snap.tunnel_guest_status.empty() ? "Ready (no VPN required)" : snap.tunnel_guest_status;
        Color scol = snap.tunnel_guest_live ? kGreenTop
                   : (st.find("ERROR") != std::string::npos || st.find("Wrong") != std::string::npos ? kRedTop : kTextLight);
        draw_text(lay.tun_addr_box.x, lay.tun_join_btn.y + lay.tun_join_btn.h + snapf(16.0f * s),
                  ellipsize(st, fpx_sm, lay.tun_join_btn.w), fpx_sm, scol, false);
        draw_text(lay.tun_addr_box.x, lay.tun_join_btn.y + lay.tun_join_btn.h + snapf(38.0f * s),
                  "PRIVATE rooms stay hidden.", fpx_sm, kTextMuted, false);
    }

    void render_tab_lan(const Layout& lay, const UiSnapshot& snap, FocusField foc,
                        const std::string& l_name, const std::string& l_port,
                        bool l_priv, const std::string& l_tcode,
                        float body_y, float pad, float cw, int fpx, int fpx_sm, float s, bool blink) {
        Rect card{lay.panel.x + pad, body_y, cw, snapf(354.0f * s)};
        draw_well(card, false, s);
        float fx = card.x + snapf(20.0f * s);
        float fw = card.w - snapf(40.0f * s);
        float isz = snap_icon_px(snapf(24.0f * s));
        draw_icon(vcpe_icons::ICON_LAN, Rect{snapf(fx), snapf(card.y + snapf(18.0f * s)), isz, isz}, snap.lan_hosting ? kGreenTop : kTextLight);
        draw_text(fx + isz + snapf(10.0f * s), card.y + snapf(18.0f * s) + (isz - vcpe_font::kCapHeight * fpx) * 0.5f - fpx, "HOST LAN & TUNNEL", fpx, kTextWhite);

        // Full-width status banner
        Rect banner{fx, card.y + snapf(52.0f * s), fw, snapf(36.0f * s)};
        draw_rect(banner, snap.lan_hosting ? rgba(0x3C8527, 0.35f) : kCardBg);
        draw_border(banner, snap.lan_hosting ? kGreenTop : kOutline, 2.0f);
        std::string st = snap.lan_hosting
                             ? ("LIVE: " + snap.local_lan_ip + ":" + std::to_string(snap.lan_host_port) + "  |  " + std::to_string(snap.lan_host_count) + "/6 PLAYERS")
                             : ("OFFLINE  |  WIFI IP: " + snap.local_lan_ip);
        float cap_sm = static_cast<float>(vcpe_font::kCapHeight * fpx_sm);
        draw_text(banner.x + snapf(12.0f * s), banner.y + (banner.h - cap_sm) * 0.5f - fpx_sm, st, fpx_sm, snap.lan_hosting ? kGreenTop : kTextLight, false);

        draw_text(lay.lan_name_box.x, lay.lan_name_box.y - snapf(17.0f * s), "ROOM NAME (LAN & TUNNEL)", fpx_sm, kTextLight, false);
        draw_text(lay.lan_port_box.x, lay.lan_port_box.y - snapf(17.0f * s), "UDP PORT", fpx_sm, kTextLight, false);
        draw_input(lay.lan_name_box, l_name, foc == FOCUS_LAN_NAME, blink, fpx_sm, s);
        draw_input(lay.lan_port_box, l_port, foc == FOCUS_LAN_PORT, blink, fpx_sm, s);

        draw_btn(lay.start_lan_btn, snap.lan_hosting ? "STOP LAN" : "START LAN",
                 snap.lan_hosting ? vcpe_icons::ICON_CLOSE : vcpe_icons::ICON_LAN,
                 snap.lan_hosting ? kRedFace : kGreenFace, snap.lan_hosting ? kRedTop : kGreenTop, snap.lan_hosting ? kRedBot : kGreenBot,
                 kTextWhite, fpx, s);
        draw_btn(lay.join_my_lan_btn, "JOIN MY LAN", vcpe_icons::ICON_PLAY,
                 snap.lan_hosting ? kGrayFace : kDarkBtnBot, snap.lan_hosting ? kGrayTop : kDarkBtnTop, snap.lan_hosting ? kGrayBot : kOutline,
                 snap.lan_hosting ? kTextDark : kTextMuted, fpx, s, !snap.lan_hosting);

        // Integrated TUNNEL (BETA) section
        draw_text(fx, lay.lan_pub_btn.y - snapf(18.0f * s), "CLOUDFLARE TUNNEL (BETA) - AUTO-JOINS & AUTO-STOPS WHEN YOU LEAVE", fpx_sm, kGoldAccent, false);
        draw_btn(lay.lan_pub_btn, "PUBLIC", -1,
                 !l_priv ? kGreenFace : kDarkBtnFace, !l_priv ? kGreenTop : kDarkBtnTop, !l_priv ? kGreenBot : kDarkBtnBot,
                 kTextWhite, fpx_sm, s);
        draw_btn(lay.lan_priv_btn, "PRIVATE", -1,
                 l_priv ? kBlueFace : kDarkBtnFace, l_priv ? kBlueTop : kDarkBtnTop, l_priv ? kBlueBot : kDarkBtnBot,
                 kTextWhite, fpx_sm, s);
        if (l_priv) {
            draw_input(lay.lan_tun_code_box, l_tcode, foc == FOCUS_LAN_TUN_CODE, blink, fpx_sm, s);
            draw_btn(lay.lan_tun_regen_btn, "NEW", -1, kDarkBtnFace, kDarkBtnTop, kDarkBtnBot, kTextWhite, fpx_sm, s);
        }
        bool t_active = snap.tunnel_host_live || snap.tunnel_host_starting;
        std::string t_lbl = snap.tunnel_host_live ? "STOP TUNNEL" : (snap.tunnel_host_starting ? "STOP..." : "START TUNNEL");
        draw_btn(lay.start_tunnel_btn, t_lbl,
                 t_active ? vcpe_icons::ICON_CLOSE : vcpe_icons::ICON_LAN,
                 t_active ? kRedFace : kBlueFace, t_active ? kRedTop : kBlueTop, t_active ? kRedBot : kBlueBot,
                 kTextWhite, fpx_sm, s);

        if (snap.tunnel_host_live) {
            std::string tslug = snap.tunnel_host_url;
            const std::string pfx = "https://";
            if (tslug.rfind(pfx, 0) == 0) tslug = tslug.substr(pfx.size());
            const std::string sfx = ".trycloudflare.com";
            if (tslug.size() > sfx.size() && tslug.substr(tslug.size() - sfx.size()) == sfx) {
                tslug = tslug.substr(0, tslug.size() - sfx.size());
            }
            std::string mode_tag = snap.tunnel_host_private
                                       ? ("PRIVATE CODE: " + snap.tunnel_host_code)
                                       : "PUBLIC";
            std::string tline = "LIVE: " + (tslug.empty() ? "tunnel" : tslug) + "  [" + mode_tag + "]";
            draw_text(fx, lay.start_tunnel_btn.y + lay.start_tunnel_btn.h + snapf(14.0f * s), ellipsize(tline, fpx_sm, fw), fpx_sm, kGreenTop, false);
            draw_text(fx, lay.start_tunnel_btn.y + lay.start_tunnel_btn.h + snapf(34.0f * s), "Friends see PUBLIC rooms automatically under SERVERS -> LAN & PUBLIC.", fpx_sm, kTextMuted, false);
        } else if (snap.tunnel_host_starting) {
            draw_text(fx, lay.start_tunnel_btn.y + lay.start_tunnel_btn.h + snapf(14.0f * s), "Starting Cloudflare Tunnel (Beta)...", fpx_sm, kGoldAccent, false);
        } else {
            draw_text(fx, lay.start_tunnel_btn.y + lay.start_tunnel_btn.h + snapf(14.0f * s), "Starting a tunnel auto-joins you. Leaving your room stops it automatically.", fpx_sm, kTextMuted, false);
        }
    }

    // --- Dynamic GL Loading & Full State Preservation ---

    void* resolve_gl(const char* name) {
        void* sym = p_eglGetProcAddress ? p_eglGetProcAddress(name) : nullptr;
        if (!sym) sym = ::dlsym(RTLD_DEFAULT, name);
        if (!sym) {
            for (const char* lib : {"libGLESv2.so", "libGLESv2.so.2", "libGLESv3.so", "libEGL.so", "libEGL.so.1"}) {
                void* h = ::dlopen(lib, RTLD_NOLOAD | RTLD_LAZY);
                if (h) { sym = ::dlsym(h, name); ::dlclose(h); if (sym) break; }
            }
        }
        return sym;
    }
    template <typename T> bool load_sym(T& out, const char* name) { out = reinterpret_cast<T>(resolve_gl(name)); return out != nullptr; }

    void reset_gl_objects() {
        program_ = 0; vbo_ = 0; vao_ = 0;
        white_tex_ = 0; font_tex_ = 0; icon_atlas_tex_ = 0;
        local_avatar_tex_ = 0; local_avatar_ver_ = 0;
        for (int i = 0; i < 6; ++i) { slot_avatar_tex_[i] = 0; slot_avatar_ver_[i] = 0; }
    }

    void sync_avatar_texture(GLuint& tex, uint32_t& ver, const UiAvatar& av) {
        if (!av.valid || av.rgba32.size() != 32 * 32 * 4) return;
        if (tex != 0 && ver == av.version) return;
        GLint pa = V_GL_TEXTURE0, pt = 0, pal = 4;
        p_glGetIntegerv(V_GL_ACTIVE_TEXTURE, &pa); p_glActiveTexture(V_GL_TEXTURE0);
        p_glGetIntegerv(V_GL_TEXTURE_BINDING_2D, &pt); p_glGetIntegerv(V_GL_UNPACK_ALIGNMENT, &pal);
        p_glPixelStorei(V_GL_UNPACK_ALIGNMENT, 1);
        if (!tex) p_glGenTextures(1, &tex);
        p_glBindTexture(V_GL_TEXTURE_2D, tex);
        p_glTexParameteri(V_GL_TEXTURE_2D, V_GL_TEXTURE_MIN_FILTER, V_GL_NEAREST);
        p_glTexParameteri(V_GL_TEXTURE_2D, V_GL_TEXTURE_MAG_FILTER, V_GL_NEAREST);
        p_glTexParameteri(V_GL_TEXTURE_2D, V_GL_TEXTURE_WRAP_S, V_GL_CLAMP_TO_EDGE);
        p_glTexParameteri(V_GL_TEXTURE_2D, V_GL_TEXTURE_WRAP_T, V_GL_CLAMP_TO_EDGE);
        p_glTexImage2D(V_GL_TEXTURE_2D, 0, V_GL_RGBA, 32, 32, 0, V_GL_RGBA, V_GL_UNSIGNED_BYTE, av.rgba32.data());
        p_glPixelStorei(V_GL_UNPACK_ALIGNMENT, pal);
        p_glBindTexture(V_GL_TEXTURE_2D, static_cast<GLuint>(pt)); p_glActiveTexture(static_cast<GLenum>(pa));
        ver = av.version;
    }

    bool ensure_gl() {
        if (!gl_attempted_) {
            gl_attempted_ = true;
            (void)load_sym(p_eglGetCurrentContext, "eglGetCurrentContext");
            (void)load_sym(p_eglGetProcAddress, "eglGetProcAddress");
            bool ok = true;
            ok &= load_sym(p_glCreateShader, "glCreateShader"); ok &= load_sym(p_glShaderSource, "glShaderSource");
            ok &= load_sym(p_glCompileShader, "glCompileShader"); ok &= load_sym(p_glGetShaderiv, "glGetShaderiv");
            ok &= load_sym(p_glCreateProgram, "glCreateProgram"); ok &= load_sym(p_glAttachShader, "glAttachShader");
            ok &= load_sym(p_glBindAttribLocation, "glBindAttribLocation"); ok &= load_sym(p_glLinkProgram, "glLinkProgram");
            ok &= load_sym(p_glGetProgramiv, "glGetProgramiv"); ok &= load_sym(p_glDeleteShader, "glDeleteShader");
            ok &= load_sym(p_glUseProgram, "glUseProgram"); ok &= load_sym(p_glGetUniformLocation, "glGetUniformLocation");
            ok &= load_sym(p_glUniform2f, "glUniform2f"); ok &= load_sym(p_glUniform1i, "glUniform1i");
            ok &= load_sym(p_glGenBuffers, "glGenBuffers"); ok &= load_sym(p_glBindBuffer, "glBindBuffer");
            ok &= load_sym(p_glBufferData, "glBufferData"); ok &= load_sym(p_glGenTextures, "glGenTextures");
            ok &= load_sym(p_glBindTexture, "glBindTexture"); ok &= load_sym(p_glTexImage2D, "glTexImage2D");
            ok &= load_sym(p_glTexParameteri, "glTexParameteri"); ok &= load_sym(p_glActiveTexture, "glActiveTexture");
            ok &= load_sym(p_glEnableVertexAttribArray, "glEnableVertexAttribArray"); ok &= load_sym(p_glDisableVertexAttribArray, "glDisableVertexAttribArray");
            ok &= load_sym(p_glVertexAttribPointer, "glVertexAttribPointer"); ok &= load_sym(p_glDrawArrays, "glDrawArrays");
            ok &= load_sym(p_glEnable, "glEnable"); ok &= load_sym(p_glDisable, "glDisable");
            ok &= load_sym(p_glIsEnabled, "glIsEnabled"); ok &= load_sym(p_glGetIntegerv, "glGetIntegerv");
            ok &= load_sym(p_glGetBooleanv, "glGetBooleanv"); ok &= load_sym(p_glViewport, "glViewport");
            ok &= load_sym(p_glBlendFuncSeparate, "glBlendFuncSeparate"); ok &= load_sym(p_glBlendEquationSeparate, "glBlendEquationSeparate");
            ok &= load_sym(p_glColorMask, "glColorMask"); ok &= load_sym(p_glPixelStorei, "glPixelStorei");
            ok &= load_sym(p_glBindFramebuffer, "glBindFramebuffer"); ok &= load_sym(p_glGetError, "glGetError");
            (void)load_sym(p_glGenVertexArrays, "glGenVertexArrays"); (void)load_sym(p_glBindVertexArray, "glBindVertexArray");
            gl_ready_ = ok;
        }
        if (!gl_ready_) return false;
        void* ctx = p_eglGetCurrentContext ? p_eglGetCurrentContext() : nullptr;
        if (ctx != last_egl_ctx_) { reset_gl_objects(); last_egl_ctx_ = ctx; }
        if (program_ && vbo_ && white_tex_ && font_tex_ && icon_atlas_tex_) return true;

        const char* vs =
            "attribute vec2 aPos;\nattribute vec2 aUv;\nattribute vec4 aCol;\n"
            "uniform vec2 uViewport;\nvarying vec2 vUv;\nvarying vec4 vCol;\n"
            "void main() {\n  gl_Position = vec4((aPos.x / uViewport.x) * 2.0 - 1.0, 1.0 - (aPos.y / uViewport.y) * 2.0, 0.0, 1.0);\n"
            "  vUv = aUv; vCol = aCol;\n}\n";
        const char* fs =
            "#ifdef GL_ES\nprecision mediump float;\n#endif\n"
            "varying vec2 vUv;\nvarying vec4 vCol;\nuniform sampler2D uTex;\n"
            "void main() { gl_FragColor = vCol * texture2D(uTex, vUv); }\n";
        GLuint vsh = compile_sh(V_GL_VERTEX_SHADER, vs), fsh = compile_sh(V_GL_FRAGMENT_SHADER, fs);
        if (!vsh || !fsh) { if (vsh) p_glDeleteShader(vsh); if (fsh) p_glDeleteShader(fsh); return false; }
        GLuint prog = p_glCreateProgram();
        p_glAttachShader(prog, vsh); p_glAttachShader(prog, fsh);
        p_glBindAttribLocation(prog, 0, "aPos"); p_glBindAttribLocation(prog, 1, "aUv"); p_glBindAttribLocation(prog, 2, "aCol");
        p_glLinkProgram(prog);
        GLint linked = 0; p_glGetProgramiv(prog, V_GL_LINK_STATUS, &linked);
        p_glDeleteShader(vsh); p_glDeleteShader(fsh);
        if (!linked) return false;
        program_ = prog; loc_vp_ = p_glGetUniformLocation(program_, "uViewport"); loc_tex_ = p_glGetUniformLocation(program_, "uTex");
        p_glGenBuffers(1, &vbo_);
        if (p_glGenVertexArrays && p_glBindVertexArray) {
            GLint pv = 0; p_glGetIntegerv(V_GL_VERTEX_ARRAY_BINDING, &pv);
            if (p_glGetError() == 0) p_glGenVertexArrays(1, &vao_);
        }

        GLint pa = V_GL_TEXTURE0, pt = 0, pal = 4;
        p_glGetIntegerv(V_GL_ACTIVE_TEXTURE, &pa); p_glActiveTexture(V_GL_TEXTURE0);
        p_glGetIntegerv(V_GL_TEXTURE_BINDING_2D, &pt); p_glGetIntegerv(V_GL_UNPACK_ALIGNMENT, &pal);
        p_glPixelStorei(V_GL_UNPACK_ALIGNMENT, 1);

        auto upload = [&](GLuint& t, int w, int h, const uint8_t* data) {
            p_glGenTextures(1, &t); p_glBindTexture(V_GL_TEXTURE_2D, t);
            p_glTexParameteri(V_GL_TEXTURE_2D, V_GL_TEXTURE_MIN_FILTER, V_GL_NEAREST);
            p_glTexParameteri(V_GL_TEXTURE_2D, V_GL_TEXTURE_MAG_FILTER, V_GL_NEAREST);
            p_glTexParameteri(V_GL_TEXTURE_2D, V_GL_TEXTURE_WRAP_S, V_GL_CLAMP_TO_EDGE);
            p_glTexParameteri(V_GL_TEXTURE_2D, V_GL_TEXTURE_WRAP_T, V_GL_CLAMP_TO_EDGE);
            p_glTexImage2D(V_GL_TEXTURE_2D, 0, V_GL_RGBA, w, h, 0, V_GL_RGBA, V_GL_UNSIGNED_BYTE, data);
        };
        const uint8_t white[4] = {255, 255, 255, 255};
        upload(white_tex_, 1, 1, white);
        upload(font_tex_, vcpe_font::kAtlasW, vcpe_font::kAtlasH, vcpe_font::kAtlasRgba);
        upload(icon_atlas_tex_, vcpe_icons::kAtlasW, vcpe_icons::kAtlasH, vcpe_icons::kIconAtlasRgba);

        p_glPixelStorei(V_GL_UNPACK_ALIGNMENT, pal);
        p_glBindTexture(V_GL_TEXTURE_2D, static_cast<GLuint>(pt)); p_glActiveTexture(static_cast<GLenum>(pa));
        return true;
    }

    GLuint compile_sh(GLenum type, const char* src) {
        GLuint sh = p_glCreateShader(type);
        if (!sh) return 0;
        p_glShaderSource(sh, 1, &src, nullptr); p_glCompileShader(sh);
        GLint ok = 0; p_glGetShaderiv(sh, V_GL_COMPILE_STATUS, &ok);
        if (!ok) { p_glDeleteShader(sh); return 0; }
        return sh;
    }

    void flush_batch(int vp_w, int vp_h) {
        if (solid_verts_.empty() && text_verts_.empty() && icon_verts_.empty() && avatar_draws_.empty()) return;

        GLint pfbo = 0, pprog = 0, pa = V_GL_TEXTURE0, pt = 0, pvbo = 0, pibo = 0, pvao = 0;
        bool has_vao = false;
        GLint pvp[4] = {0, 0, vp_w, vp_h};
        GLint psrgb = V_GL_SRC_ALPHA, pdrgb = V_GL_ONE_MINUS_SRC_ALPHA, psa = V_GL_SRC_ALPHA, pda = V_GL_ONE_MINUS_SRC_ALPHA;
        GLint peqrgb = V_GL_FUNC_ADD, peqa = V_GL_FUNC_ADD;
        GLboolean pm[4] = {V_GL_TRUE, V_GL_TRUE, V_GL_TRUE, V_GL_TRUE};

        p_glGetIntegerv(V_GL_FRAMEBUFFER_BINDING, &pfbo); p_glGetIntegerv(V_GL_CURRENT_PROGRAM, &pprog);
        p_glGetIntegerv(V_GL_ACTIVE_TEXTURE, &pa); p_glGetIntegerv(V_GL_ARRAY_BUFFER_BINDING, &pvbo);
        p_glGetIntegerv(V_GL_ELEMENT_ARRAY_BUFFER_BINDING, &pibo); p_glGetIntegerv(V_GL_VIEWPORT, pvp);
        p_glGetIntegerv(V_GL_BLEND_SRC_RGB, &psrgb); p_glGetIntegerv(V_GL_BLEND_DST_RGB, &pdrgb);
        p_glGetIntegerv(V_GL_BLEND_SRC_ALPHA, &psa); p_glGetIntegerv(V_GL_BLEND_DST_ALPHA, &pda);
        p_glGetIntegerv(V_GL_BLEND_EQUATION_RGB, &peqrgb); p_glGetIntegerv(V_GL_BLEND_EQUATION_ALPHA, &peqa);
        p_glGetBooleanv(V_GL_COLOR_WRITEMASK, pm);
        const GLboolean wb = p_glIsEnabled(V_GL_BLEND), wd = p_glIsEnabled(V_GL_DEPTH_TEST), wc = p_glIsEnabled(V_GL_CULL_FACE);
        const GLboolean ws = p_glIsEnabled(V_GL_SCISSOR_TEST), wt = p_glIsEnabled(V_GL_STENCIL_TEST);

        if (p_glBindVertexArray) {
            p_glGetIntegerv(V_GL_VERTEX_ARRAY_BINDING, &pvao);
            if (p_glGetError() == 0) { has_vao = true; p_glBindVertexArray(vao_); }
        }
        p_glBindFramebuffer(V_GL_FRAMEBUFFER, 0);
        p_glActiveTexture(V_GL_TEXTURE0);
        p_glGetIntegerv(V_GL_TEXTURE_BINDING_2D, &pt);

        p_glViewport(0, 0, vp_w, vp_h);
        p_glDisable(V_GL_DEPTH_TEST); p_glDisable(V_GL_CULL_FACE); p_glDisable(V_GL_SCISSOR_TEST); p_glDisable(V_GL_STENCIL_TEST);
        p_glEnable(V_GL_BLEND);
        p_glBlendEquationSeparate(V_GL_FUNC_ADD, V_GL_FUNC_ADD);
        p_glBlendFuncSeparate(V_GL_SRC_ALPHA, V_GL_ONE_MINUS_SRC_ALPHA, V_GL_SRC_ALPHA, V_GL_ONE_MINUS_SRC_ALPHA);
        p_glColorMask(V_GL_TRUE, V_GL_TRUE, V_GL_TRUE, V_GL_TRUE);

        p_glUseProgram(program_);
        p_glUniform2f(loc_vp_, static_cast<float>(vp_w), static_cast<float>(vp_h));
        p_glUniform1i(loc_tex_, 0);
        p_glBindBuffer(V_GL_ARRAY_BUFFER, vbo_);
        p_glBindBuffer(V_GL_ELEMENT_ARRAY_BUFFER, 0);
        p_glEnableVertexAttribArray(0); p_glEnableVertexAttribArray(1); p_glEnableVertexAttribArray(2);
        const GLsizei stride = static_cast<GLsizei>(sizeof(Vertex));
        p_glVertexAttribPointer(0, 2, V_GL_FLOAT, V_GL_FALSE, stride, reinterpret_cast<const void*>(0));
        p_glVertexAttribPointer(1, 2, V_GL_FLOAT, V_GL_FALSE, stride, reinterpret_cast<const void*>(8));
        p_glVertexAttribPointer(2, 4, V_GL_FLOAT, V_GL_FALSE, stride, reinterpret_cast<const void*>(16));

        auto draw_stream = [&](GLuint tex, std::vector<Vertex>& buf) {
            if (buf.empty()) return;
            p_glBindTexture(V_GL_TEXTURE_2D, tex);
            p_glBufferData(V_GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(buf.size() * sizeof(Vertex)), buf.data(), V_GL_STREAM_DRAW);
            p_glDrawArrays(V_GL_TRIANGLES, 0, static_cast<GLsizei>(buf.size()));
            buf.clear();
        };

        draw_stream(white_tex_, solid_verts_);
        for (const auto& ad : avatar_draws_) {
            std::vector<Vertex> q;
            push_quad(q, snapf(ad.rect.x), snapf(ad.rect.y), snapf(ad.rect.w), snapf(ad.rect.h), 0.0f, 0.0f, 1.0f, 1.0f, kTextWhite);
            draw_stream(ad.tex, q);
        }
        avatar_draws_.clear();
        draw_stream(icon_atlas_tex_, icon_verts_);
        draw_stream(font_tex_, text_verts_);

        if (!vao_) { p_glDisableVertexAttribArray(0); p_glDisableVertexAttribArray(1); p_glDisableVertexAttribArray(2); }
        if (has_vao) p_glBindVertexArray(static_cast<GLuint>(pvao));
        p_glBindBuffer(V_GL_ARRAY_BUFFER, static_cast<GLuint>(pvbo));
        p_glBindBuffer(V_GL_ELEMENT_ARRAY_BUFFER, static_cast<GLuint>(pibo));
        p_glBindTexture(V_GL_TEXTURE_2D, static_cast<GLuint>(pt));
        p_glActiveTexture(static_cast<GLenum>(pa));
        p_glUseProgram(static_cast<GLuint>(pprog));
        p_glBindFramebuffer(V_GL_FRAMEBUFFER, static_cast<GLuint>(pfbo));
        p_glColorMask(pm[0], pm[1], pm[2], pm[3]);
        p_glBlendEquationSeparate(static_cast<GLenum>(peqrgb), static_cast<GLenum>(peqa));
        p_glBlendFuncSeparate(static_cast<GLenum>(psrgb), static_cast<GLenum>(pdrgb), static_cast<GLenum>(psa), static_cast<GLenum>(pda));
        if (wb) p_glEnable(V_GL_BLEND); else p_glDisable(V_GL_BLEND);
        if (wd) p_glEnable(V_GL_DEPTH_TEST); else p_glDisable(V_GL_DEPTH_TEST);
        if (wc) p_glEnable(V_GL_CULL_FACE); else p_glDisable(V_GL_CULL_FACE);
        if (ws) p_glEnable(V_GL_SCISSOR_TEST); else p_glDisable(V_GL_SCISSOR_TEST);
        if (wt) p_glEnable(V_GL_STENCIL_TEST); else p_glDisable(V_GL_STENCIL_TEST);
        p_glViewport(pvp[0], pvp[1], pvp[2], pvp[3]);
    }
};

}  // namespace vcpe_ui
