#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define VCPE_API_VERSION 2
#define VCPE_VERSION_STRING "2.0.0"
#define VCPE_PUBLIC __attribute__((visibility("default")))

typedef struct VcpeNetAPI {
    int (*udp_open)(uint16_t bind_port, int recv_timeout_ms);
    int64_t (*udp_send_to)(int fd, const char* host_ip, uint16_t port, const void* data, size_t len);
    int64_t (*udp_recv_from)(int fd,
                             void* out_buf,
                             size_t max_len,
                             char* out_ip,
                             size_t out_ip_cap,
                             uint16_t* out_port);
    void (*udp_close)(int fd);
} VcpeNetAPI;

typedef struct VcpeAudioAPI {
    int (*is_android_runtime)(void);
    int (*open_input)(void);
    int (*open_output)(void);
    int (*read_pcm16)(int16_t* out_samples, size_t max_samples);
    int (*write_pcm16)(const int16_t* samples, size_t sample_count);
    void (*close_all)(void);
    float (*get_local_rms_level)(void);
    float (*get_remote_rms_level)(void);
} VcpeAudioAPI;

typedef struct VcpeVoiceAPI {
    uint32_t api_version;
    const char* version_string;
    const VcpeNetAPI* net;
    const VcpeAudioAPI* audio;

    void (*connect)(const char* ip, int port, const char* username);
    void (*disconnect)(void);
    void (*set_config)(const char* ip, int port, const char* username);
    void (*set_mic_muted)(int muted);
    void (*set_deafened)(int deafened);
    void (*set_loopback)(int enabled);
    void (*trigger_lan_scan)(void);
    size_t (*get_snapshot_json)(char* out_buf, size_t out_cap);

    int (*ui_is_open)(void);
    void (*ui_set_open)(int open);
    int (*ui_motion_event)(int action, float x, float y, int vp_w, int vp_h);
    int (*ui_key_event)(int action, int keycode, int unicode_char, int shift);

    // v2: Server List, Embedded LAN Host Server, and Game Profile / Xbox Gamerpic
    int (*add_saved_server)(const char* name, const char* ip, int port);
    int (*remove_saved_server)(int index);
    int (*get_saved_server_count)(void);

    int (*start_lan_server)(const char* room_name, int port);
    void (*stop_lan_server)(void);
    int (*is_lan_server_running)(void);
    int (*lan_server_player_count)(void);

    void (*set_game_profile_name)(const char* name);
    int (*set_local_avatar_rgba32)(const uint8_t* rgba, size_t len);
} VcpeVoiceAPI;

VCPE_PUBLIC const VcpeVoiceAPI* vcpe_get_api(void);

#ifdef __cplusplus
}
#endif
