#pragma once

#include <arpa/inet.h>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <fcntl.h>
#include <mutex>
#include <netinet/in.h>
#include <poll.h>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace vcpe {

class LanVoiceServer {
public:
    static constexpr size_t kMaxClients = 6;
    static constexpr uint16_t kDefaultDiscoveryPort = 24455;
    static constexpr int kIdleTimeoutSeconds = 30;

    LanVoiceServer() = default;
    ~LanVoiceServer() { stop(); }

    LanVoiceServer(const LanVoiceServer&) = delete;
    LanVoiceServer& operator=(const LanVoiceServer&) = delete;

    bool start(const std::string& room_name, uint16_t port, uint16_t disc_port = kDefaultDiscoveryPort) {
        stop();

        int vfd = ::socket(AF_INET, SOCK_DGRAM, 0);
        if (vfd < 0) return false;
        int reuse = 1;
        (void)::setsockopt(vfd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
        int flags = ::fcntl(vfd, F_GETFL, 0);
        if (flags >= 0) (void)::fcntl(vfd, F_SETFL, flags | O_NONBLOCK);
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
        addr.sin_port = htons(port);
        if (::bind(vfd, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) != 0) {
            ::close(vfd);
            return false;
        }
        socklen_t alen = sizeof(addr);
        if (::getsockname(vfd, reinterpret_cast<sockaddr*>(&addr), &alen) == 0) {
            port = ntohs(addr.sin_port);
        }

        int dfd = -1;
        if (disc_port > 0) {
            dfd = ::socket(AF_INET, SOCK_DGRAM, 0);
            if (dfd >= 0) {
                int bcast = 1;
                (void)::setsockopt(dfd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
#ifdef SO_REUSEPORT
                (void)::setsockopt(dfd, SOL_SOCKET, SO_REUSEPORT, &reuse, sizeof(reuse));
#endif
                (void)::setsockopt(dfd, SOL_SOCKET, SO_BROADCAST, &bcast, sizeof(bcast));
                sockaddr_in daddr{};
                daddr.sin_family = AF_INET;
                daddr.sin_addr.s_addr = htonl(INADDR_ANY);
                daddr.sin_port = htons(disc_port);
                if (::bind(dfd, reinterpret_cast<const sockaddr*>(&daddr), sizeof(daddr)) != 0) {
                    ::close(dfd);
                    dfd = -1;
                }
            }
        }

        {
            std::lock_guard<std::mutex> lock(mu_);
            room_name_ = sanitize_room_name(room_name);
            port_ = port;
            disc_port_ = disc_port;
            clients_.clear();
        }
        player_count_.store(0);
        stop_flag_.store(false);
        running_.store(true);
        worker_ = std::thread(&LanVoiceServer::run_loop, this, vfd, dfd);
        return true;
    }

    void stop() {
        stop_flag_.store(true);
        if (worker_.joinable()) worker_.join();
        running_.store(false);
        player_count_.store(0);
        std::lock_guard<std::mutex> lock(mu_);
        clients_.clear();
    }

    bool is_running() const { return running_.load(); }
    int player_count() const { return player_count_.load(); }

    uint16_t port() const {
        std::lock_guard<std::mutex> lock(mu_);
        return port_;
    }

    std::string room_name() const {
        std::lock_guard<std::mutex> lock(mu_);
        return room_name_;
    }

    void set_public_tunnel_slug(const std::string& slug) {
        std::lock_guard<std::mutex> lock(mu_);
        public_tunnel_slug_ = slug;
    }

private:
    struct Client {
        sockaddr_in addr{};
        uint32_t ssrc = 0;
        std::string base_name;
        std::string assigned_name;
        std::string avatar_hex;  // 16x16 RGB565 hex (up to 1024 chars)
        std::chrono::steady_clock::time_point last_seen;
    };

    mutable std::mutex mu_;
    std::string room_name_ = "VCPE LAN Room";
    std::string public_tunnel_slug_;
    uint16_t port_ = 24454;
    uint16_t disc_port_ = kDefaultDiscoveryPort;
    std::vector<Client> clients_;
    std::atomic<bool> running_{false};
    std::atomic<bool> stop_flag_{false};
    std::atomic<int> player_count_{0};
    std::thread worker_;

    static std::string trim_copy(const std::string& s) {
        size_t a = 0;
        while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
        size_t b = s.size();
        while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
        return s.substr(a, b - a);
    }

    static std::string sanitize_room_name(const std::string& raw) {
        std::string out;
        for (unsigned char c : raw) {
            if (c < 32 || c == 127 || c == '|' || c == '\r' || c == '\n') continue;
            out.push_back(static_cast<char>(c));
        }
        out = trim_copy(out);
        if (out.empty()) out = "VCPE LAN Room";
        if (out.size() > 24) out.resize(24);
        return out;
    }

    static std::string sanitize_player_name(const std::string& raw) {
        std::string out;
        for (unsigned char c : raw) {
            if (c < 32 || c == 127 || c == '|' || c == ',' || c == '\r' || c == '\n') continue;
            out.push_back(static_cast<char>(c));
        }
        out = trim_copy(out);
        if (out.empty()) out = "Player";
        if (out.size() > 20) out.resize(20);
        return out;
    }

    static std::vector<std::string> split(const std::string& s, char d) {
        std::vector<std::string> out;
        size_t start = 0;
        while (start <= s.size()) {
            size_t pos = s.find(d, start);
            if (pos == std::string::npos) {
                out.push_back(s.substr(start));
                break;
            }
            out.push_back(s.substr(start, pos - start));
            start = pos + 1;
        }
        return out;
    }

    static bool same_endpoint(const sockaddr_in& a, const sockaddr_in& b) {
        return a.sin_addr.s_addr == b.sin_addr.s_addr && a.sin_port == b.sin_port;
    }

    static void send_str(int fd, const sockaddr_in& dst, const std::string& msg) {
        (void)::sendto(fd, msg.data(), msg.size(), 0, reinterpret_cast<const sockaddr*>(&dst), sizeof(dst));
    }

    std::string build_roster_csv() const {
        std::string out;
        for (size_t i = 0; i < clients_.size(); ++i) {
            if (i > 0) out.push_back(',');
            out += clients_[i].assigned_name;
        }
        return out;
    }

    bool name_taken(const std::string& candidate) const {
        for (const auto& c : clients_) {
            if (c.assigned_name == candidate) return true;
        }
        return false;
    }

    std::string assign_unique_name(const std::string& base) const {
        if (!name_taken(base)) return base;
        for (int n = 2; n <= 99; ++n) {
            std::string cand = base + " (" + std::to_string(n) + ")";
            if (!name_taken(cand)) return cand;
        }
        return base + " (X)";
    }

    void broadcast_roster(int vfd) {
        std::string msg = "ABVC|ROSTER|" + std::to_string(clients_.size()) + "|" +
                          std::to_string(kMaxClients) + "|" + build_roster_csv();
        for (const auto& c : clients_) {
            send_str(vfd, c.addr, msg);
        }
        player_count_.store(static_cast<int>(clients_.size()));
    }

    void broadcast_avatar(int vfd, const std::string& assigned_name, const std::string& hex) {
        if (hex.empty()) return;
        std::string msg = "ABVC|AVATAR|" + assigned_name + "|" + hex;
        for (const auto& c : clients_) {
            send_str(vfd, c.addr, msg);
        }
    }

    void handle_control(int vfd, const sockaddr_in& from, const std::string& raw) {
        std::string trimmed = raw;
        while (!trimmed.empty() && (trimmed.back() == '\n' || trimmed.back() == '\r')) trimmed.pop_back();
        std::vector<std::string> f = split(trimmed, '|');
        if (f.size() < 2 || f[0] != "ABVC") return;

        auto now = std::chrono::steady_clock::now();
        std::lock_guard<std::mutex> lock(mu_);
        const std::string& cmd = f[1];

        if (cmd == "JOIN") {
            uint32_t ssrc = f.size() >= 3 ? static_cast<uint32_t>(std::strtoul(f[2].c_str(), nullptr, 10)) : 0;
            std::string base = sanitize_player_name(f.size() >= 4 ? f[3] : "Player");
            for (auto& c : clients_) {
                if (same_endpoint(c.addr, from) || (ssrc != 0 && c.ssrc == ssrc)) {
                    c.addr = from;
                    c.last_seen = now;
                    send_str(vfd, from, "ABVC|JOIN_OK|" + c.assigned_name + "|" +
                                       std::to_string(clients_.size()) + "|" +
                                       std::to_string(kMaxClients) + "|" + build_roster_csv());
                    return;
                }
            }
            if (clients_.size() >= kMaxClients) {
                send_str(vfd, from, "ABVC|JOIN_DENY|ROOM_FULL|" +
                                   std::to_string(clients_.size()) + "|" +
                                   std::to_string(kMaxClients));
                return;
            }
            Client c;
            c.addr = from;
            c.ssrc = ssrc;
            c.base_name = base;
            c.assigned_name = assign_unique_name(base);
            c.last_seen = now;
            clients_.push_back(c);

            send_str(vfd, from, "ABVC|JOIN_OK|" + c.assigned_name + "|" +
                               std::to_string(clients_.size()) + "|" +
                               std::to_string(kMaxClients) + "|" + build_roster_csv());
            broadcast_roster(vfd);

            // Replay existing peer avatars to the newly joined member
            for (const auto& existing : clients_) {
                if (!existing.avatar_hex.empty() && existing.assigned_name != c.assigned_name) {
                    send_str(vfd, from, "ABVC|AVATAR|" + existing.assigned_name + "|" + existing.avatar_hex);
                }
            }
        } else if (cmd == "PING") {
            uint32_t ssrc = f.size() >= 3 ? static_cast<uint32_t>(std::strtoul(f[2].c_str(), nullptr, 10)) : 0;
            for (auto& c : clients_) {
                if (same_endpoint(c.addr, from) || (ssrc != 0 && c.ssrc == ssrc)) {
                    c.addr = from;
                    c.last_seen = now;
                    send_str(vfd, from, "ABVC|PONG|" + c.assigned_name + "|" +
                                       std::to_string(clients_.size()) + "|" +
                                       std::to_string(kMaxClients) + "|" + build_roster_csv());
                    return;
                }
            }
            send_str(vfd, from, "ABVC|REJOIN");
        } else if (cmd == "LEAVE") {
            uint32_t ssrc = f.size() >= 3 ? static_cast<uint32_t>(std::strtoul(f[2].c_str(), nullptr, 10)) : 0;
            bool removed = false;
            for (auto it = clients_.begin(); it != clients_.end();) {
                if (same_endpoint(it->addr, from) || (ssrc != 0 && it->ssrc == ssrc)) {
                    it = clients_.erase(it);
                    removed = true;
                } else {
                    ++it;
                }
            }
            if (removed) broadcast_roster(vfd);
        } else if (cmd == "AVATAR" && f.size() >= 4) {
            uint32_t ssrc = static_cast<uint32_t>(std::strtoul(f[2].c_str(), nullptr, 10));
            const std::string& hex = f[3];
            if (hex.size() == 1024) {
                for (auto& c : clients_) {
                    if (same_endpoint(c.addr, from) || (ssrc != 0 && c.ssrc == ssrc)) {
                        c.avatar_hex = hex;
                        c.last_seen = now;
                        broadcast_avatar(vfd, c.assigned_name, hex);
                        break;
                    }
                }
            }
        }
    }

    void run_loop(int vfd, int dfd) {
        auto last_beacon = std::chrono::steady_clock::now() - std::chrono::seconds(5);
        uint8_t buf[2048];

        while (!stop_flag_.load()) {
            auto now = std::chrono::steady_clock::now();

            // Send LAN discovery beacon every 2 seconds (+ optional PUBLIC tunnel beacon)
            if (dfd >= 0 && std::chrono::duration_cast<std::chrono::milliseconds>(now - last_beacon).count() >= 2000) {
                std::string beacon, tbeacon;
                uint16_t dp = 0;
                {
                    std::lock_guard<std::mutex> lock(mu_);
                    dp = disc_port_;
                    beacon = "ABVC|BEACON|" + room_name_ + "|" + std::to_string(port_) + "|" +
                             std::to_string(clients_.size()) + "|" + std::to_string(kMaxClients);
                    if (!public_tunnel_slug_.empty()) {
                        tbeacon = "ABVC|TBEACON|" + room_name_ + "|" + public_tunnel_slug_ + "|" +
                                  std::to_string(clients_.size()) + "|" + std::to_string(kMaxClients);
                    }
                }
                sockaddr_in bdst{};
                bdst.sin_family = AF_INET;
                bdst.sin_port = htons(dp);
                bdst.sin_addr.s_addr = htonl(INADDR_BROADCAST);
                send_str(dfd, bdst, beacon);
                if (!tbeacon.empty()) send_str(dfd, bdst, tbeacon);
                last_beacon = now;
            }

            // Prune timed-out clients
            {
                std::lock_guard<std::mutex> lock(mu_);
                bool changed = false;
                for (auto it = clients_.begin(); it != clients_.end();) {
                    if (std::chrono::duration_cast<std::chrono::seconds>(now - it->last_seen).count() > kIdleTimeoutSeconds) {
                        it = clients_.erase(it);
                        changed = true;
                    } else {
                        ++it;
                    }
                }
                if (changed) broadcast_roster(vfd);
            }

            pollfd pfds[2]{};
            int nfds = 0;
            pfds[nfds++] = {vfd, POLLIN, 0};
            if (dfd >= 0) pfds[nfds++] = {dfd, POLLIN, 0};
            int rc = ::poll(pfds, static_cast<nfds_t>(nfds), 120);
            if (rc <= 0) continue;

            if (pfds[0].revents & POLLIN) {
                for (int pkt_i = 0; pkt_i < 64; ++pkt_i) {
                    sockaddr_in src{};
                    socklen_t slen = sizeof(src);
                    ssize_t n = ::recvfrom(vfd, buf, sizeof(buf), MSG_DONTWAIT,
                                           reinterpret_cast<sockaddr*>(&src), &slen);
                    if (n <= 0) break;
                    if (n >= 5 && std::memcmp(buf, "ABVC|", 5) == 0) {
                        handle_control(vfd, src, std::string(reinterpret_cast<const char*>(buf), static_cast<size_t>(n)));
                    } else if (n >= 12 && (buf[0] & 0xC0) == 0x80) {
                        std::lock_guard<std::mutex> lock(mu_);
                        for (auto& c : clients_) {
                            if (same_endpoint(c.addr, src)) {
                                c.last_seen = now;
                            } else {
                                (void)::sendto(vfd, buf, static_cast<size_t>(n), 0,
                                               reinterpret_cast<const sockaddr*>(&c.addr), sizeof(c.addr));
                            }
                        }
                    }
                }
            }
            if (dfd >= 0 && (pfds[1].revents & POLLIN)) {
                sockaddr_in src{};
                socklen_t slen = sizeof(src);
                ssize_t n = ::recvfrom(dfd, buf, sizeof(buf), 0, reinterpret_cast<sockaddr*>(&src), &slen);
                if (n > 0) {
                    std::string msg(reinterpret_cast<const char*>(buf), static_cast<size_t>(n));
                    if (msg.find("ABVC|DISCOVER") == 0) {
                        std::string beacon;
                        {
                            std::lock_guard<std::mutex> lock(mu_);
                            beacon = "ABVC|BEACON|" + room_name_ + "|" + std::to_string(port_) + "|" +
                                     std::to_string(clients_.size()) + "|" + std::to_string(kMaxClients);
                        }
                        send_str(dfd, src, beacon);
                    }
                }
            }
        }

        if (dfd >= 0) ::close(dfd);
        ::close(vfd);
    }
};

}  // namespace vcpe
