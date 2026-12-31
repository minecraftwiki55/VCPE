#pragma once

#include <arpa/inet.h>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <fcntl.h>
#include <functional>
#include <map>
#include <mutex>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace vcpe {

namespace ws_detail {

inline uint32_t rotl32(uint32_t x, int n) {
    return (x << n) | (x >> (32 - n));
}

inline void sha1_digest(const uint8_t* data, size_t len, uint8_t out[20]) {
    uint32_t h0 = 0x67452301u;
    uint32_t h1 = 0xEFCDAB89u;
    uint32_t h2 = 0x98BADCFEu;
    uint32_t h3 = 0x10325476u;
    uint32_t h4 = 0xC3D2E1F0u;

    std::vector<uint8_t> msg(data, data + len);
    msg.push_back(0x80u);
    while ((msg.size() % 64) != 56) msg.push_back(0x00u);
    const uint64_t bit_len = static_cast<uint64_t>(len) * 8u;
    for (int i = 7; i >= 0; --i) {
        msg.push_back(static_cast<uint8_t>((bit_len >> (i * 8)) & 0xFFu));
    }

    uint32_t w[80];
    for (size_t off = 0; off < msg.size(); off += 64) {
        for (int i = 0; i < 16; ++i) {
            w[i] = (static_cast<uint32_t>(msg[off + i * 4 + 0]) << 24) |
                   (static_cast<uint32_t>(msg[off + i * 4 + 1]) << 16) |
                   (static_cast<uint32_t>(msg[off + i * 4 + 2]) << 8) |
                   static_cast<uint32_t>(msg[off + i * 4 + 3]);
        }
        for (int i = 16; i < 80; ++i) {
            w[i] = rotl32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        }
        uint32_t a = h0, b = h1, c = h2, d = h3, e = h4;
        for (int i = 0; i < 80; ++i) {
            uint32_t f = 0, k = 0;
            if (i < 20) {
                f = (b & c) | ((~b) & d);
                k = 0x5A827999u;
            } else if (i < 40) {
                f = b ^ c ^ d;
                k = 0x6ED9EBA1u;
            } else if (i < 60) {
                f = (b & c) | (b & d) | (c & d);
                k = 0x8F1BBCDCu;
            } else {
                f = b ^ c ^ d;
                k = 0xCA62C1D6u;
            }
            uint32_t tmp = rotl32(a, 5) + f + e + k + w[i];
            e = d;
            d = c;
            c = rotl32(b, 30);
            b = a;
            a = tmp;
        }
        h0 += a;
        h1 += b;
        h2 += c;
        h3 += d;
        h4 += e;
    }

    const uint32_t hs[5] = {h0, h1, h2, h3, h4};
    for (int i = 0; i < 5; ++i) {
        out[i * 4 + 0] = static_cast<uint8_t>((hs[i] >> 24) & 0xFFu);
        out[i * 4 + 1] = static_cast<uint8_t>((hs[i] >> 16) & 0xFFu);
        out[i * 4 + 2] = static_cast<uint8_t>((hs[i] >> 8) & 0xFFu);
        out[i * 4 + 3] = static_cast<uint8_t>(hs[i] & 0xFFu);
    }
}

inline std::string base64_encode(const uint8_t* data, size_t len) {
    static const char* kTbl =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((len + 2) / 3) * 4);
    for (size_t i = 0; i < len; i += 3) {
        uint32_t n = static_cast<uint32_t>(data[i]) << 16;
        if (i + 1 < len) n |= static_cast<uint32_t>(data[i + 1]) << 8;
        if (i + 2 < len) n |= static_cast<uint32_t>(data[i + 2]);
        out.push_back(kTbl[(n >> 18) & 0x3Fu]);
        out.push_back(kTbl[(n >> 12) & 0x3Fu]);
        out.push_back((i + 1 < len) ? kTbl[(n >> 6) & 0x3Fu] : '=');
        out.push_back((i + 2 < len) ? kTbl[n & 0x3Fu] : '=');
    }
    return out;
}

inline std::string ws_accept_key(const std::string& client_key) {
    std::string concat = client_key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
    uint8_t digest[20]{};
    sha1_digest(reinterpret_cast<const uint8_t*>(concat.data()), concat.size(), digest);
    return base64_encode(digest, 20);
}

inline std::string to_lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

inline std::string trim_ws(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

inline std::string json_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 4);
    for (unsigned char c : s) {
        if (c == '\\') out += "\\\\";
        else if (c == '"') out += "\\\"";
        else if (c < 0x20 || c == 0x7F) continue;
        else out.push_back(static_cast<char>(c));
    }
    return out;
}

inline bool ct_equal(const std::string& a, const std::string& b) {
    const size_t max_len = a.size() > b.size() ? a.size() : b.size();
    unsigned char diff = static_cast<unsigned char>(a.size() ^ b.size());
    for (size_t i = 0; i < max_len; ++i) {
        unsigned char ca = i < a.size() ? static_cast<unsigned char>(a[i]) : 0u;
        unsigned char cb = i < b.size() ? static_cast<unsigned char>(b[i]) : 0u;
        diff |= static_cast<unsigned char>(ca ^ cb);
    }
    return diff == 0;
}

inline std::string get_query_param(const std::string& target, const std::string& key) {
    size_t q = target.find('?');
    if (q == std::string::npos) return "";
    std::string qs = target.substr(q + 1);
    size_t start = 0;
    while (start <= qs.size()) {
        size_t amp = qs.find('&', start);
        std::string pair = (amp == std::string::npos) ? qs.substr(start) : qs.substr(start, amp - start);
        size_t eq = pair.find('=');
        if (eq != std::string::npos && pair.substr(0, eq) == key) {
            return pair.substr(eq + 1);
        }
        if (amp == std::string::npos) break;
        start = amp + 1;
    }
    return "";
}

inline bool send_all(int fd, const void* data, size_t len) {
    const auto* ptr = static_cast<const uint8_t*>(data);
    size_t sent = 0;
    while (sent < len) {
        ssize_t n = ::send(fd, ptr + sent, len - sent, MSG_NOSIGNAL);
        if (n < 0) {
            if (errno == EINTR) continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                pollfd pfd{fd, POLLOUT, 0};
                if (::poll(&pfd, 1, 1000) <= 0) return false;
                continue;
            }
            return false;
        }
        if (n == 0) return false;
        sent += static_cast<size_t>(n);
    }
    return true;
}

inline bool send_ws_frame(int fd, uint8_t opcode, const uint8_t* payload, size_t len) {
    uint8_t hdr[10];
    size_t hlen = 0;
    hdr[0] = static_cast<uint8_t>(0x80u | (opcode & 0x0Fu));
    if (len <= 125) {
        hdr[1] = static_cast<uint8_t>(len);
        hlen = 2;
    } else if (len <= 65535) {
        hdr[1] = 126u;
        hdr[2] = static_cast<uint8_t>((len >> 8) & 0xFFu);
        hdr[3] = static_cast<uint8_t>(len & 0xFFu);
        hlen = 4;
    } else {
        return false;
    }
    if (!send_all(fd, hdr, hlen)) return false;
    if (len > 0 && !send_all(fd, payload, len)) return false;
    return true;
}

}  // namespace ws_detail

class WsTunnelBridge {
public:
    static constexpr int kMaxWsSessions = 8;
    static constexpr int kMaxRoomPlayers = 6;
    static constexpr size_t kMaxFrameBytes = 8192;

    using PlayerCountFn = std::function<int()>;

    WsTunnelBridge() = default;
    ~WsTunnelBridge() { stop(); }

    WsTunnelBridge(const WsTunnelBridge&) = delete;
    WsTunnelBridge& operator=(const WsTunnelBridge&) = delete;

    bool start(uint16_t target_udp_port,
               const std::string& room_name,
               bool is_private,
               const std::string& room_code,
               PlayerCountFn player_count_fn = nullptr,
               uint16_t bind_http_port = 0) {
        stop();
        if (target_udp_port == 0) return false;
        if (is_private && !is_valid_code6(room_code)) return false;

        int lfd = ::socket(AF_INET, SOCK_STREAM, 0);
        if (lfd < 0) return false;
        int reuse = 1;
        (void)::setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = htons(bind_http_port);
        if (::bind(lfd, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) != 0) {
            ::close(lfd);
            return false;
        }
        if (::listen(lfd, 16) != 0) {
            ::close(lfd);
            return false;
        }
        socklen_t alen = sizeof(addr);
        uint16_t bound_port = bind_http_port;
        if (::getsockname(lfd, reinterpret_cast<sockaddr*>(&addr), &alen) == 0) {
            bound_port = ntohs(addr.sin_port);
        }

        {
            std::lock_guard<std::mutex> lock(mu_);
            target_udp_port_ = target_udp_port;
            room_name_ = sanitize_name(room_name);
            is_private_ = is_private;
            room_code_ = is_private ? room_code : "";
            player_count_fn_ = std::move(player_count_fn);
            http_port_ = bound_port;
            listen_fd_ = lfd;
            fail_window_.clear();
        }
        active_clients_.store(0);
        stop_flag_.store(false);
        running_.store(true);
        accept_thread_ = std::thread(&WsTunnelBridge::accept_loop, this, lfd);
        return true;
    }

    void stop() {
        stop_flag_.store(true);
        int lfd = -1;
        {
            std::lock_guard<std::mutex> lock(mu_);
            lfd = listen_fd_;
            listen_fd_ = -1;
        }
        if (lfd >= 0) {
            ::shutdown(lfd, SHUT_RDWR);
            ::close(lfd);
        }
        if (accept_thread_.joinable()) accept_thread_.join();
        std::vector<std::thread> to_join;
        {
            std::lock_guard<std::mutex> lock(sessions_mu_);
            to_join.swap(sessions_);
        }
        for (auto& t : to_join) {
            if (t.joinable()) t.join();
        }
        running_.store(false);
        active_clients_.store(0);
    }

    bool is_running() const { return running_.load(); }
    int active_clients() const { return active_clients_.load(); }

    uint16_t local_http_port() const {
        std::lock_guard<std::mutex> lock(mu_);
        return http_port_;
    }

    bool is_private() const {
        std::lock_guard<std::mutex> lock(mu_);
        return is_private_;
    }

    std::string room_code() const {
        std::lock_guard<std::mutex> lock(mu_);
        return room_code_;
    }

    static bool is_valid_code6(const std::string& code) {
        if (code.size() != 6) return false;
        for (char c : code) {
            if (c < '0' || c > '9') return false;
        }
        return true;
    }

private:
    struct FailBucket {
        std::chrono::steady_clock::time_point window_start;
        int count = 0;
    };

    mutable std::mutex mu_;
    uint16_t target_udp_port_ = 0;
    uint16_t http_port_ = 0;
    int listen_fd_ = -1;
    std::string room_name_ = "VCPE LAN Room";
    bool is_private_ = false;
    std::string room_code_;
    PlayerCountFn player_count_fn_;
    std::map<std::string, FailBucket> fail_window_;
    FailBucket global_fail_{};

    std::mutex sessions_mu_;
    std::vector<std::thread> sessions_;
    std::thread accept_thread_;
    std::atomic<bool> running_{false};
    std::atomic<bool> stop_flag_{false};
    std::atomic<int> active_clients_{0};

    static std::string sanitize_name(const std::string& raw) {
        std::string out;
        for (unsigned char c : raw) {
            if (c < 32 || c == 127 || c == '|' || c == '\r' || c == '\n') continue;
            out.push_back(static_cast<char>(c));
        }
        out = ws_detail::trim_ws(out);
        if (out.empty()) out = "VCPE LAN Room";
        if (out.size() > 24) out.resize(24);
        return out;
    }

    bool is_rate_limited(const std::string& peer_key) {
        const auto now = std::chrono::steady_clock::now();
        std::lock_guard<std::mutex> lock(mu_);
        if (global_fail_.count >= 30 &&
            std::chrono::duration_cast<std::chrono::seconds>(now - global_fail_.window_start).count() < 30) {
            return true;
        }
        auto it = fail_window_.find(peer_key);
        if (it != fail_window_.end()) {
            if (std::chrono::duration_cast<std::chrono::seconds>(now - it->second.window_start).count() >= 30) {
                fail_window_.erase(it);
                return false;
            }
            return it->second.count >= 10;
        }
        return false;
    }

    void record_auth_failure(const std::string& peer_key) {
        const auto now = std::chrono::steady_clock::now();
        std::lock_guard<std::mutex> lock(mu_);
        if (global_fail_.count == 0 ||
            std::chrono::duration_cast<std::chrono::seconds>(now - global_fail_.window_start).count() >= 30) {
            global_fail_.window_start = now;
            global_fail_.count = 1;
        } else {
            ++global_fail_.count;
        }
        auto& b = fail_window_[peer_key];
        if (b.count == 0 ||
            std::chrono::duration_cast<std::chrono::seconds>(now - b.window_start).count() >= 30) {
            b.window_start = now;
            b.count = 1;
        } else {
            ++b.count;
        }
    }

    void send_http_reply(int cfd, const std::string& status, const std::string& ctype, const std::string& body) {
        std::string resp =
            "HTTP/1.1 " + status + "\r\n"
            "Content-Type: " + ctype + "\r\n"
            "Content-Length: " + std::to_string(body.size()) + "\r\n"
            "Connection: close\r\n"
            "Cache-Control: no-store\r\n\r\n" + body;
        (void)ws_detail::send_all(cfd, resp.data(), resp.size());
    }

    void accept_loop(int lfd) {
        while (!stop_flag_.load()) {
            pollfd pfd{lfd, POLLIN, 0};
            int rc = ::poll(&pfd, 1, 150);
            if (rc <= 0) continue;
            sockaddr_in cli{};
            socklen_t clen = sizeof(cli);
            int cfd = ::accept(lfd, reinterpret_cast<sockaddr*>(&cli), &clen);
            if (cfd < 0) continue;
            int one = 1;
            (void)::setsockopt(cfd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
            (void)::setsockopt(cfd, SOL_SOCKET, SO_KEEPALIVE, &one, sizeof(one));

            std::lock_guard<std::mutex> lock(sessions_mu_);
            if (sessions_.size() >= 32) {
                // Reap finished session handles? We detach nothing to guarantee clean stop()
                std::vector<std::thread> keep;
                for (auto& t : sessions_) {
                    if (t.joinable()) keep.push_back(std::move(t));
                }
                sessions_.swap(keep);
            }
            sessions_.emplace_back(&WsTunnelBridge::handle_client, this, cfd);
        }
    }

    void handle_client(int cfd) {
        // Read HTTP request headers (up to 8KB, 5s deadline)
        std::string req;
        req.reserve(1024);
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        while (req.find("\r\n\r\n") == std::string::npos && req.size() < 8192 && !stop_flag_.load()) {
            if (std::chrono::steady_clock::now() >= deadline) {
                ::close(cfd);
                return;
            }
            pollfd pfd{cfd, POLLIN, 0};
            if (::poll(&pfd, 1, 150) <= 0) continue;
            char tmp[1024];
            ssize_t n = ::recv(cfd, tmp, sizeof(tmp), 0);
            if (n <= 0) {
                ::close(cfd);
                return;
            }
            req.append(tmp, static_cast<size_t>(n));
        }

        const size_t hdr_end = req.find("\r\n\r\n");
        if (hdr_end == std::string::npos) {
            send_http_reply(cfd, "400 Bad Request", "text/plain", "BAD_REQUEST");
            ::close(cfd);
            return;
        }

        std::string hdr_block = req.substr(0, hdr_end);
        std::string leftover = req.substr(hdr_end + 4);

        // Parse request line
        size_t line_end = hdr_block.find("\r\n");
        std::string req_line = (line_end == std::string::npos) ? hdr_block : hdr_block.substr(0, line_end);
        size_t sp1 = req_line.find(' ');
        size_t sp2 = (sp1 == std::string::npos) ? std::string::npos : req_line.find(' ', sp1 + 1);
        if (sp1 == std::string::npos || sp2 == std::string::npos) {
            send_http_reply(cfd, "400 Bad Request", "text/plain", "BAD_REQUEST");
            ::close(cfd);
            return;
        }
        std::string method = req_line.substr(0, sp1);
        std::string target = req_line.substr(sp1 + 1, sp2 - sp1 - 1);
        size_t qpos = target.find('?');
        std::string path = (qpos == std::string::npos) ? target : target.substr(0, qpos);

        // Parse headers (lowercased keys)
        std::map<std::string, std::string> headers;
        size_t pos = (line_end == std::string::npos) ? hdr_block.size() : (line_end + 2);
        while (pos < hdr_block.size()) {
            size_t next = hdr_block.find("\r\n", pos);
            std::string line = (next == std::string::npos) ? hdr_block.substr(pos) : hdr_block.substr(pos, next - pos);
            size_t col = line.find(':');
            if (col != std::string::npos) {
                headers[ws_detail::to_lower(ws_detail::trim_ws(line.substr(0, col)))] =
                    ws_detail::trim_ws(line.substr(col + 1));
            }
            if (next == std::string::npos) break;
            pos = next + 2;
        }

        if (method != "GET") {
            send_http_reply(cfd, "405 Method Not Allowed", "text/plain", "METHOD_NOT_ALLOWED");
            ::close(cfd);
            return;
        }

        // Endpoint 1: GET /room (public room metadata, NEVER exposes room_code)
        if (path == "/room" || path == "/") {
            std::string name;
            bool priv = false;
            PlayerCountFn pfn;
            {
                std::lock_guard<std::mutex> lock(mu_);
                name = room_name_;
                priv = is_private_;
                pfn = player_count_fn_;
            }
            int players = pfn ? pfn() : 0;
            std::string json = "{\"name\":\"" + ws_detail::json_escape(name) +
                               "\",\"mode\":\"" + (priv ? "private" : "public") +
                               "\",\"players\":" + std::to_string(players) +
                               ",\"max\":" + std::to_string(kMaxRoomPlayers) +
                               ",\"beta\":true}";
            send_http_reply(cfd, "200 OK", "application/json", json);
            ::close(cfd);
            return;
        }

        // Endpoint 2: GET /ws (WebSocket-to-UDP bridge)
        if (path != "/ws") {
            send_http_reply(cfd, "404 Not Found", "text/plain", "NOT_FOUND");
            ::close(cfd);
            return;
        }

        std::string peer_key = "local";
        if (auto it = headers.find("cf-connecting-ip"); it != headers.end() && !it->second.empty()) {
            peer_key = it->second;
        } else if (auto it2 = headers.find("x-forwarded-for"); it2 != headers.end() && !it2->second.empty()) {
            peer_key = it2->second;
        }

        bool priv = false;
        std::string expected_code;
        uint16_t udp_port = 0;
        {
            std::lock_guard<std::mutex> lock(mu_);
            priv = is_private_;
            expected_code = room_code_;
            udp_port = target_udp_port_;
        }

        if (priv) {
            if (is_rate_limited(peer_key)) {
                send_http_reply(cfd, "429 Too Many Requests", "text/plain", "RATE_LIMITED");
                ::close(cfd);
                return;
            }
            std::string given = ws_detail::get_query_param(target, "code");
            if (given.empty()) {
                if (auto it = headers.find("x-vcpe-code"); it != headers.end()) given = it->second;
            }
            if (!ws_detail::ct_equal(given, expected_code)) {
                record_auth_failure(peer_key);
                send_http_reply(cfd, "403 Forbidden", "text/plain", "INVALID_CODE");
                ::close(cfd);
                return;
            }
        }

        auto up_it = headers.find("upgrade");
        auto key_it = headers.find("sec-websocket-key");
        if (up_it == headers.end() ||
            ws_detail::to_lower(up_it->second).find("websocket") == std::string::npos ||
            key_it == headers.end() || key_it->second.empty()) {
            send_http_reply(cfd, "400 Bad Request", "text/plain", "WS_REQUIRED");
            ::close(cfd);
            return;
        }

        if (active_clients_.load() >= kMaxWsSessions) {
            send_http_reply(cfd, "503 Service Unavailable", "text/plain", "BRIDGE_FULL");
            ::close(cfd);
            return;
        }

        // Open dedicated local UDP socket connected to LanVoiceServer on 127.0.0.1:<udp_port>
        int ufd = ::socket(AF_INET, SOCK_DGRAM, 0);
        if (ufd < 0) {
            send_http_reply(cfd, "500 Internal Server Error", "text/plain", "UDP_OPEN_FAIL");
            ::close(cfd);
            return;
        }
        sockaddr_in dst{};
        dst.sin_family = AF_INET;
        dst.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        dst.sin_port = htons(udp_port);
        if (::connect(ufd, reinterpret_cast<const sockaddr*>(&dst), sizeof(dst)) != 0) {
            ::close(ufd);
            send_http_reply(cfd, "500 Internal Server Error", "text/plain", "UDP_CONNECT_FAIL");
            ::close(cfd);
            return;
        }

        // RFC 6455 Upgrade response
        std::string accept = ws_detail::ws_accept_key(key_it->second);
        std::string handshake =
            "HTTP/1.1 101 Switching Protocols\r\n"
            "Upgrade: websocket\r\n"
            "Connection: Upgrade\r\n"
            "Sec-WebSocket-Accept: " + accept + "\r\n\r\n";
        if (!ws_detail::send_all(cfd, handshake.data(), handshake.size())) {
            ::close(ufd);
            ::close(cfd);
            return;
        }

        active_clients_.fetch_add(1);
        pump_session(cfd, ufd, leftover);
        active_clients_.fetch_sub(1);
        ::close(ufd);
        ::close(cfd);
    }

    void pump_session(int cfd, int ufd, const std::string& initial_bytes) {
        std::vector<uint8_t> rx_buf(initial_bytes.begin(), initial_bytes.end());
        uint8_t udp_buf[4096];
        uint8_t tcp_buf[4096];
        auto last_ping = std::chrono::steady_clock::now();
        bool alive = true;

        auto process_ws_frames = [&]() {
            size_t off = 0;
            while (rx_buf.size() - off >= 2) {
                const uint8_t b0 = rx_buf[off];
                const uint8_t b1 = rx_buf[off + 1];
                const uint8_t opcode = b0 & 0x0Fu;
                const bool masked = (b1 & 0x80u) != 0;
                uint64_t plen = b1 & 0x7Fu;
                size_t hdr_len = 2;

                if (plen == 126) {
                    if (rx_buf.size() - off < 4) break;
                    plen = (static_cast<uint64_t>(rx_buf[off + 2]) << 8) |
                           static_cast<uint64_t>(rx_buf[off + 3]);
                    hdr_len = 4;
                } else if (plen == 127) {
                    if (rx_buf.size() - off < 10) break;
                    plen = 0;
                    for (int i = 0; i < 8; ++i) {
                        plen = (plen << 8) | static_cast<uint64_t>(rx_buf[off + 2 + i]);
                    }
                    hdr_len = 10;
                }
                if (plen > kMaxFrameBytes) {
                    alive = false;
                    return;
                }
                if (masked) hdr_len += 4;
                if (rx_buf.size() - off < hdr_len + plen) break;

                uint8_t mask[4]{0, 0, 0, 0};
                if (masked) {
                    std::memcpy(mask, rx_buf.data() + off + hdr_len - 4, 4);
                }
                std::vector<uint8_t> payload(static_cast<size_t>(plen));
                for (size_t i = 0; i < payload.size(); ++i) {
                    uint8_t c = rx_buf[off + hdr_len + i];
                    payload[i] = masked ? static_cast<uint8_t>(c ^ mask[i & 3]) : c;
                }
                off += hdr_len + static_cast<size_t>(plen);

                if (opcode == 0x01 || opcode == 0x02) {
                    if (!payload.empty()) {
                        (void)::send(ufd, payload.data(), payload.size(), 0);
                    }
                } else if (opcode == 0x09) {
                    if (!ws_detail::send_ws_frame(cfd, 0x0A, payload.data(), payload.size())) {
                        alive = false;
                        return;
                    }
                } else if (opcode == 0x08) {
                    (void)ws_detail::send_ws_frame(cfd, 0x08, nullptr, 0);
                    alive = false;
                    return;
                }
                // Ignore Pong (0x0A)
            }
            if (off > 0) {
                rx_buf.erase(rx_buf.begin(), rx_buf.begin() + static_cast<ptrdiff_t>(off));
            }
        };

        if (!rx_buf.empty()) process_ws_frames();

        while (alive && !stop_flag_.load()) {
            pollfd pfds[2]{};
            pfds[0] = {cfd, POLLIN, 0};
            pfds[1] = {ufd, POLLIN, 0};
            int rc = ::poll(pfds, 2, 150);
            if (rc < 0) {
                if (errno == EINTR) continue;
                break;
            }

            if (pfds[0].revents & (POLLERR | POLLHUP | POLLNVAL)) break;
            if (pfds[0].revents & POLLIN) {
                ssize_t n = ::recv(cfd, tcp_buf, sizeof(tcp_buf), 0);
                if (n <= 0) break;
                rx_buf.insert(rx_buf.end(), tcp_buf, tcp_buf + n);
                if (rx_buf.size() > kMaxFrameBytes * 4) break;
                process_ws_frames();
            }

            if (alive && (pfds[1].revents & POLLIN)) {
                ssize_t n = ::recv(ufd, udp_buf, sizeof(udp_buf), 0);
                if (n > 0) {
                    if (!ws_detail::send_ws_frame(cfd, 0x02, udp_buf, static_cast<size_t>(n))) {
                        break;
                    }
                }
            }

            auto now = std::chrono::steady_clock::now();
            if (alive && std::chrono::duration_cast<std::chrono::seconds>(now - last_ping).count() >= 10) {
                if (!ws_detail::send_ws_frame(cfd, 0x09, nullptr, 0)) break;
                last_ping = now;
            }
        }
    }
};

}  // namespace vcpe
