#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <mutex>

namespace vcpe_audio {

constexpr uint8_t kRtpPayloadPcm16 = 97;
constexpr uint8_t kRtpPayloadImaAdpcm = 98;
constexpr size_t kFrameSamples16k = 320;
constexpr size_t kFrameSamples48k = 960;

// Official IMA-ADPCM step-size & index tables
inline const int16_t kImaStepTable[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17,
    19, 21, 23, 25, 28, 31, 34, 37, 41, 45,
    50, 55, 60, 66, 73, 80, 88, 97, 107, 118,
    130, 143, 157, 173, 190, 209, 230, 253, 279, 307,
    337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
    876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066,
    2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358,
    5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899,
    15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
};

inline const int8_t kImaIndexTable[16] = {
    -1, -1, -1, -1, 2, 4, 6, 8,
    -1, -1, -1, -1, 2, 4, 6, 8
};

inline int clamp_int(int v, int lo, int hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

inline int16_t clamp_i16(int32_t v) {
    if (v > 32767) return 32767;
    if (v < -32768) return -32768;
    return static_cast<int16_t>(v);
}

inline uint8_t ima_encode_sample(int16_t sample, int32_t& predictor, int& index) {
    int step = kImaStepTable[index];
    int diff = static_cast<int>(sample) - predictor;
    uint8_t nibble = 0;
    if (diff < 0) {
        nibble = 8;
        diff = -diff;
    }
    int delta = step >> 3;
    if (diff >= step) {
        nibble |= 4;
        diff -= step;
        delta += step;
    }
    if (diff >= (step >> 1)) {
        nibble |= 2;
        diff -= (step >> 1);
        delta += (step >> 1);
    }
    if (diff >= (step >> 2)) {
        nibble |= 1;
        delta += (step >> 2);
    }
    if (nibble & 8) predictor -= delta;
    else predictor += delta;
    predictor = clamp_int(predictor, -32768, 32767);
    index = clamp_int(index + kImaIndexTable[nibble & 0x0Fu], 0, 88);
    return nibble;
}

inline int16_t ima_decode_sample(uint8_t nibble, int32_t& predictor, int& index) {
    int step = kImaStepTable[index];
    int delta = step >> 3;
    if (nibble & 4) delta += step;
    if (nibble & 2) delta += (step >> 1);
    if (nibble & 1) delta += (step >> 2);
    if (nibble & 8) predictor -= delta;
    else predictor += delta;
    predictor = clamp_int(predictor, -32768, 32767);
    index = clamp_int(index + kImaIndexTable[nibble & 0x0Fu], 0, 88);
    return static_cast<int16_t>(predictor);
}

// Stateless-per-packet IMA-ADPCM 4-bit encoder.
// Header (4 bytes): predictor (int16 LE), step_index (uint8 0..88), reserved (0).
// Body: remaining (n_samples - 1) samples packed 2 nibbles/byte (low nibble first).
// For 320 samples: 4 + 160 = 164 bytes (nearly 4x smaller than 640-byte PCM16).
inline size_t ima_adpcm_encode(const int16_t* pcm, size_t n_samples, uint8_t* out, size_t out_cap) {
    if (!pcm || !out || n_samples == 0) return 0;
    const size_t body_bytes = (n_samples + 1) / 2;  // n_samples-1 nibbles rounded up to whole byte
    const size_t needed = 4 + body_bytes;
    if (out_cap < needed) return 0;

    int32_t predictor = pcm[0];
    // Adaptive initial step index based on early signal delta so attack transients stay crisp
    int peak_delta = 0;
    const size_t probe_n = std::min<size_t>(n_samples, 16);
    for (size_t i = 1; i < probe_n; ++i) {
        int d = std::abs(static_cast<int>(pcm[i]) - static_cast<int>(pcm[i - 1]));
        if (d > peak_delta) peak_delta = d;
    }
    int index = 0;
    while (index < 88 && kImaStepTable[index] < peak_delta) ++index;

    uint16_t p_u16 = static_cast<uint16_t>(static_cast<int16_t>(predictor));
    out[0] = static_cast<uint8_t>(p_u16 & 0xFFu);
    out[1] = static_cast<uint8_t>((p_u16 >> 8) & 0xFFu);
    out[2] = static_cast<uint8_t>(index);
    out[3] = 0;

    size_t out_pos = 4;
    for (size_t i = 1; i < n_samples; i += 2) {
        uint8_t lo = ima_encode_sample(pcm[i], predictor, index);
        uint8_t hi = (i + 1 < n_samples) ? ima_encode_sample(pcm[i + 1], predictor, index) : 0;
        out[out_pos++] = static_cast<uint8_t>((lo & 0x0Fu) | ((hi & 0x0Fu) << 4));
    }
    // Ensure fixed 4 + 160 = 164 bytes when n_samples == 320
    while (out_pos < needed) out[out_pos++] = 0;
    return out_pos;
}

inline size_t ima_adpcm_decode(const uint8_t* in, size_t in_len, int16_t* out_pcm, size_t max_samples) {
    if (!in || !out_pcm || in_len < 4 || max_samples == 0) return 0;
    int16_t p0 = static_cast<int16_t>(
        static_cast<uint16_t>(in[0]) | (static_cast<uint16_t>(in[1]) << 8));
    int32_t predictor = p0;
    int index = clamp_int(static_cast<int>(in[2]), 0, 88);

    size_t written = 0;
    out_pcm[written++] = p0;
    for (size_t i = 4; i < in_len && written < max_samples; ++i) {
        uint8_t byte = in[i];
        out_pcm[written++] = ima_decode_sample(byte & 0x0Fu, predictor, index);
        if (written < max_samples) {
            out_pcm[written++] = ima_decode_sample((byte >> 4) & 0x0Fu, predictor, index);
        }
    }
    return written;
}

// 5-tap symmetric low-pass FIR [1, 3, 4, 3, 1] / 12 centered at 3*i for clean 48kHz -> 16kHz decimation
inline void decimate_48k_to_16k(const float* in48k, int16_t* out16k, size_t n16k) {
    if (!in48k || !out16k || n16k == 0) return;
    const int n48 = static_cast<int>(n16k * 3);
    for (size_t i = 0; i < n16k; ++i) {
        int c = static_cast<int>(i * 3);
        auto at = [&](int idx) -> float {
            if (idx < 0) return in48k[0];
            if (idx >= n48) return in48k[n48 - 1];
            return in48k[idx];
        };
        float v = (at(c - 2) * 1.0f + at(c - 1) * 3.0f + at(c) * 4.0f +
                   at(c + 1) * 3.0f + at(c + 2) * 1.0f) * (1.0f / 12.0f);
        if (v > 32767.0f) v = 32767.0f;
        else if (v < -32768.0f) v = -32768.0f;
        out16k[i] = static_cast<int16_t>(v);
    }
}

// Smooth linear interpolation 16kHz -> 48kHz upsampler
inline void upsample_16k_to_48k(const int16_t* in16k, int16_t* out48k, size_t n16k, int16_t& prev_sample) {
    if (!in16k || !out48k || n16k == 0) return;
    float prev = static_cast<float>(prev_sample);
    for (size_t i = 0; i < n16k; ++i) {
        float cur = static_cast<float>(in16k[i]);
        out48k[i * 3 + 0] = clamp_i16(static_cast<int32_t>(std::lrintf(prev + (cur - prev) * (1.0f / 3.0f))));
        out48k[i * 3 + 1] = clamp_i16(static_cast<int32_t>(std::lrintf(prev + (cur - prev) * (2.0f / 3.0f))));
        out48k[i * 3 + 2] = in16k[i];
        prev = cur;
    }
    prev_sample = in16k[n16k - 1];
}

// Bounded adaptive jitter ring buffer (target 40ms / 2 frames, max 80ms / 4 frames).
// Prevents burst-induced speaker buffer drift over Cloudflare Tunnel / Wi-Fi.
class VoiceJitterBuffer {
public:
    static constexpr size_t kCap = 8;
    static constexpr size_t kPrebufferTarget = 2;  // 40ms
    static constexpr size_t kMaxDepth = 4;         // 80ms

    VoiceJitterBuffer() {
        last_frame_.fill(0);
    }

    void clear() {
        std::lock_guard<std::mutex> lock(mu_);
        head_ = 0;
        tail_ = 0;
        count_ = 0;
        primed_ = false;
        underruns_ = 0;
        wait_ticks_ = 0;
        last_frame_.fill(0);
    }

    void push(uint32_t ssrc, const int16_t* samples, size_t n) {
        if (!samples || n == 0) return;
        const size_t copy_n = std::min(n, kFrameSamples16k);
        const auto now = std::chrono::steady_clock::now();
        {
            std::lock_guard<std::mutex> lock(mu_);
            // Simultaneous talker mixing: if tail slot arrived within 10ms from a different SSRC,
            // additively mix into it so multiple speakers never double queue latency.
            if (count_ > 0) {
                size_t last_idx = (tail_ + kCap - 1) % kCap;
                Slot& tail_slot = slots_[last_idx];
                auto dt_ms = std::chrono::duration_cast<std::chrono::milliseconds>(now - tail_slot.pushed_at).count();
                if (tail_slot.ssrc != ssrc && dt_ms <= 10) {
                    for (size_t i = 0; i < copy_n; ++i) {
                        int32_t mixed = static_cast<int32_t>(tail_slot.pcm[i]) + static_cast<int32_t>(samples[i]);
                        tail_slot.pcm[i] = clamp_i16(mixed);
                    }
                    cv_.notify_one();
                    return;
                }
            }

            if (count_ == kCap) {
                head_ = (head_ + 1) % kCap;
                --count_;
            }
            Slot& s = slots_[tail_];
            s.ssrc = ssrc;
            s.pushed_at = now;
            std::memcpy(s.pcm.data(), samples, copy_n * sizeof(int16_t));
            if (copy_n < kFrameSamples16k) {
                std::memset(s.pcm.data() + copy_n, 0, (kFrameSamples16k - copy_n) * sizeof(int16_t));
            }
            tail_ = (tail_ + 1) % kCap;
            ++count_;

            // Drop oldest excess frames on burst so latency NEVER accumulates beyond max depth
            if (count_ > kMaxDepth) {
                while (count_ > kPrebufferTarget) {
                    head_ = (head_ + 1) % kCap;
                    --count_;
                }
            }
        }
        cv_.notify_one();
    }

    bool pop_or_wait(int16_t* out320, const std::atomic<bool>& stop_flag) {
        if (!out320) return false;
        std::unique_lock<std::mutex> lock(mu_);
        if (count_ == 0) {
            cv_.wait_for(lock, std::chrono::milliseconds(20), [&]() {
                return stop_flag.load() || count_ > 0;
            });
        }
        if (stop_flag.load()) return false;

        if (!primed_) {
            if (count_ == 0) {
                wait_ticks_ = 0;
                return false;
            }
            if (count_ < kPrebufferTarget && wait_ticks_ < 2) {
                ++wait_ticks_;
                cv_.wait_for(lock, std::chrono::milliseconds(15), [&]() {
                    return stop_flag.load() || count_ >= kPrebufferTarget;
                });
                if (stop_flag.load()) return false;
            }
            if (count_ == 0) return false;
            primed_ = true;
            wait_ticks_ = 0;
            underruns_ = 0;
        }

        if (count_ > 0) {
            Slot& s = slots_[head_];
            std::memcpy(out320, s.pcm.data(), kFrameSamples16k * sizeof(int16_t));
            std::memcpy(last_frame_.data(), s.pcm.data(), kFrameSamples16k * sizeof(int16_t));
            head_ = (head_ + 1) % kCap;
            --count_;
            underruns_ = 0;
            return true;
        }

        // Gentle 1-frame packet-loss concealment (fade half-amplitude), then reset to silence
        if (underruns_ == 0) {
            ++underruns_;
            for (size_t i = 0; i < kFrameSamples16k; ++i) {
                out320[i] = static_cast<int16_t>(last_frame_[i] / 2);
                last_frame_[i] = out320[i];
            }
            return true;
        }

        primed_ = false;
        underruns_ = 0;
        wait_ticks_ = 0;
        last_frame_.fill(0);
        return false;
    }

private:
    struct Slot {
        uint32_t ssrc = 0;
        std::chrono::steady_clock::time_point pushed_at{};
        std::array<int16_t, kFrameSamples16k> pcm{};
    };

    std::mutex mu_;
    std::condition_variable cv_;
    Slot slots_[kCap]{};
    size_t head_ = 0;
    size_t tail_ = 0;
    size_t count_ = 0;
    bool primed_ = false;
    int underruns_ = 0;
    int wait_ticks_ = 0;
    std::array<int16_t, kFrameSamples16k> last_frame_{};
};

}  // namespace vcpe_audio
