#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
using vcpe_socket_t = SOCKET;
using vcpe_socklen_t = int;
using vcpe_ssize_t = int;
constexpr vcpe_socket_t kInvalidSocket = INVALID_SOCKET;
inline int vcpe_close_socket(vcpe_socket_t s) { return closesocket(s); }
inline int vcpe_poll(pollfd* fds, unsigned long nfds, int timeout_ms) { return WSAPoll(fds, nfds, timeout_ms); }
inline int vcpe_setsockopt_int(vcpe_socket_t s, int level, int opt, int val) {
    return setsockopt(s, level, opt, reinterpret_cast<const char*>(&val), sizeof(val));
}
inline bool vcpe_poll_interrupted() { return WSAGetLastError() == WSAEINTR; }
#else
#include <arpa/inet.h>
#include <cerrno>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
using vcpe_socket_t = int;
using vcpe_socklen_t = socklen_t;
using vcpe_ssize_t = ssize_t;
constexpr vcpe_socket_t kInvalidSocket = -1;
inline int vcpe_close_socket(vcpe_socket_t s) { return ::close(s); }
inline int vcpe_poll(pollfd* fds, nfds_t nfds, int timeout_ms) { return ::poll(fds, nfds, timeout_ms); }
inline int vcpe_setsockopt_int(vcpe_socket_t s, int level, int opt, int val) {
    return ::setsockopt(s, level, opt, &val, sizeof(val));
}
inline bool vcpe_poll_interrupted() { return errno == EINTR; }
#endif

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

constexpr int kDefaultPort = 24454;
constexpr int kDefaultDiscoveryPort = 24455;
constexpr int kHardMaxPlayers = 6;
constexpr int kDefaultTimeoutSec = 15;
constexpr size_t kMaxBaseNameLen = 24;
constexpr size_t kMaxServerNameLen = 32;
constexpr size_t kMaxPacketBytes = 4096;

volatile sig_atomic_t g_stop = 0;

void handle_signal(int /*sig*/) {
    g_stop = 1;
}

struct Peer {
    uint32_t ip_be = 0;
    uint16_t port_be = 0;
    std::string ip_str;
    uint16_t port_host = 0;
    uint32_t ssrc = 0;
    std::string requested_name;
    std::string assigned_name;
    std::string avatar_hex;
    std::chrono::steady_clock::time_point last_seen;
};

std::string trim_copy(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        --end;
    }
    return s.substr(start, end - start);
}

std::string sanitize_base_name(const std::string& raw) {
    std::string clean;
    clean.reserve(raw.size());
    for (unsigned char ch : raw) {
        if (ch < 32 || ch == 127 || ch == '|' || ch == ',' || ch == '\r' || ch == '\n') {
            continue;
        }
        clean.push_back(static_cast<char>(ch));
    }
    clean = trim_copy(clean);
    if (clean.empty()) {
        clean = "Player";
    }
    if (clean.size() > kMaxBaseNameLen) {
        clean.resize(kMaxBaseNameLen);
        clean = trim_copy(clean);
        if (clean.empty()) {
            clean = "Player";
        }
    }
    return clean;
}

std::string to_lower_ascii(const std::string& s) {
    std::string out = s;
    for (char& ch : out) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return out;
}

bool name_in_use(const std::vector<Peer>& peers, const std::string& candidate, size_t ignore_idx) {
    const std::string target = to_lower_ascii(candidate);
    for (size_t i = 0; i < peers.size(); ++i) {
        if (i == ignore_idx) {
            continue;
        }
        if (to_lower_ascii(peers[i].assigned_name) == target) {
            return true;
        }
    }
    return false;
}

std::string assign_unique_name(const std::vector<Peer>& peers,
                               const std::string& base_name,
                               size_t ignore_idx) {
    if (!name_in_use(peers, base_name, ignore_idx)) {
        return base_name;
    }
    for (int n = 2; ; ++n) {
        std::string candidate = base_name + " (" + std::to_string(n) + ")";
        if (!name_in_use(peers, candidate, ignore_idx)) {
            return candidate;
        }
    }
}

std::vector<std::string> split_pipe_fields(const std::string& line) {
    std::vector<std::string> parts;
    size_t start = 0;
    while (start <= line.size()) {
        size_t pos = line.find('|', start);
        if (pos == std::string::npos) {
            parts.push_back(line.substr(start));
            break;
        }
        parts.push_back(line.substr(start, pos - start));
        start = pos + 1;
    }
    return parts;
}

uint32_t parse_ssrc(const std::string& s) {
    std::string t = trim_copy(s);
    if (t.empty()) {
        return 0;
    }
    char* endp = nullptr;
    unsigned long val = std::strtoul(t.c_str(), &endp, 0);
    if (endp == t.c_str()) {
        return 0;
    }
    return static_cast<uint32_t>(val);
}

std::string build_roster_csv(const std::vector<Peer>& peers) {
    std::string out;
    for (size_t i = 0; i < peers.size(); ++i) {
        if (i > 0) {
            out.push_back(',');
        }
        out += peers[i].assigned_name;
    }
    return out;
}

void send_text_to_addr(vcpe_socket_t sock, const sockaddr_in& addr, const std::string& msg) {
    (void)sendto(sock,
                 msg.data(),
#ifdef _WIN32
                 static_cast<int>(msg.size()),
#else
                 msg.size(),
#endif
                 0,
                 reinterpret_cast<const sockaddr*>(&addr),
                 sizeof(addr));
}

void send_text_to_peer(vcpe_socket_t sock, const Peer& peer, const std::string& msg) {
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = peer.ip_be;
    addr.sin_port = peer.port_be;
    send_text_to_addr(sock, addr, msg);
}

void broadcast_roster(vcpe_socket_t sock, const std::vector<Peer>& peers, int max_players) {
    const std::string roster_msg = "ABVC|ROSTER|" + std::to_string(peers.size()) + "|" +
                                   std::to_string(max_players) + "|" + build_roster_csv(peers);
    for (const Peer& peer : peers) {
        send_text_to_peer(sock, peer, roster_msg);
    }
}

int find_peer_by_endpoint(const std::vector<Peer>& peers, uint32_t ip_be, uint16_t port_be) {
    for (size_t i = 0; i < peers.size(); ++i) {
        if (peers[i].ip_be == ip_be && peers[i].port_be == port_be) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

int find_peer_by_sender(const std::vector<Peer>& peers, uint32_t ip_be, uint16_t port_be, uint32_t ssrc) {
    int idx = find_peer_by_endpoint(peers, ip_be, port_be);
    if (idx >= 0) {
        return idx;
    }
    if (ssrc != 0) {
        for (size_t i = 0; i < peers.size(); ++i) {
            if (peers[i].ssrc == ssrc && peers[i].ip_be == ip_be) {
                return static_cast<int>(i);
            }
        }
    }
    return -1;
}

bool purge_timed_out_peers(std::vector<Peer>& peers,
                           int timeout_sec,
                           std::chrono::steady_clock::time_point now,
                           bool quiet) {
    bool removed = false;
    for (auto it = peers.begin(); it != peers.end();) {
        auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - it->last_seen).count();
        if (elapsed > timeout_sec) {
            if (!quiet) {
                std::printf("[TIMEOUT] %s (%s:%u) left after %llds idle (%zu/%d)\n",
                            it->assigned_name.c_str(),
                            it->ip_str.c_str(),
                            it->port_host,
                            static_cast<long long>(elapsed),
                            peers.size() - 1,
                            kHardMaxPlayers);
                std::fflush(stdout);
            }
            it = peers.erase(it);
            removed = true;
        } else {
            ++it;
        }
    }
    return removed;
}

void print_usage(const char* prog) {
    std::printf(
        "VCPE Dedicated Voice Server (v0.0.1-beta)\n"
        "Usage: %s [options]\n\n"
        "Options:\n"
        "  --bind <ip>             IPv4 address to bind (default: 0.0.0.0)\n"
        "  --port <port>           UDP voice port (default: %d)\n"
        "  --discovery-port <port> UDP LAN discovery port, 0 disables (default: %d)\n"
        "  --name <label>          Room name advertised on LAN (default: VCPE Voice Server)\n"
        "  --max-players <1-6>     Maximum players in room (default: %d, max: %d)\n"
        "  --timeout <sec>         Idle peer timeout in seconds (default: %d)\n"
        "  --quiet                 Suppress join/leave event logs\n"
        "  --help                  Show this help text\n",
        prog,
        kDefaultPort,
        kDefaultDiscoveryPort,
        kHardMaxPlayers,
        kHardMaxPlayers,
        kDefaultTimeoutSec);
}

std::string build_beacon_payload(const std::string& server_name,
                                 int port,
                                 size_t peer_count,
                                 int max_players) {
    return "ABVC|BEACON|" + server_name + "|" + std::to_string(port) + "|" +
           std::to_string(peer_count) + "|" + std::to_string(max_players);
}

}  // namespace

int main(int argc, char** argv) {
    std::string bind_ip = "0.0.0.0";
    std::string server_name = "VCPE Voice Server";
    int port = kDefaultPort;
    int discovery_port = kDefaultDiscoveryPort;
    int max_players = kHardMaxPlayers;
    int timeout_sec = kDefaultTimeoutSec;
    bool quiet = false;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            print_usage(argv[0]);
            return 0;
        } else if (arg == "--bind" && i + 1 < argc) {
            bind_ip = argv[++i];
        } else if (arg == "--port" && i + 1 < argc) {
            port = std::atoi(argv[++i]);
        } else if (arg == "--discovery-port" && i + 1 < argc) {
            discovery_port = std::atoi(argv[++i]);
        } else if (arg == "--name" && i + 1 < argc) {
            server_name = sanitize_base_name(argv[++i]);
            if (server_name.size() > kMaxServerNameLen) {
                server_name.resize(kMaxServerNameLen);
            }
        } else if (arg == "--max-players" && i + 1 < argc) {
            max_players = std::atoi(argv[++i]);
        } else if (arg == "--timeout" && i + 1 < argc) {
            timeout_sec = std::atoi(argv[++i]);
        } else if (arg == "--quiet") {
            quiet = true;
        } else {
            std::fprintf(stderr, "Unknown or incomplete option: %s\n", arg.c_str());
            print_usage(argv[0]);
            return 1;
        }
    }

    if (port <= 0 || port > 65535) {
        std::fprintf(stderr, "Invalid port: %d (must be 1..65535)\n", port);
        return 1;
    }
    if (discovery_port < 0 || discovery_port > 65535) {
        std::fprintf(stderr, "Invalid discovery port: %d\n", discovery_port);
        return 1;
    }
    if (max_players < 1) {
        max_players = 1;
    } else if (max_players > kHardMaxPlayers) {
        max_players = kHardMaxPlayers;
    }
    if (timeout_sec < 2) {
        timeout_sec = 2;
    }

#ifdef _WIN32
    WSADATA wsa_data{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa_data) != 0) {
        std::fprintf(stderr, "WSAStartup failed.\n");
        return 1;
    }
    struct WsaGuard {
        ~WsaGuard() { WSACleanup(); }
    } wsa_guard;
#endif

    std::signal(SIGINT, handle_signal);
    std::signal(SIGTERM, handle_signal);

    vcpe_socket_t sock = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (sock == kInvalidSocket) {
        std::fprintf(stderr, "Failed to create UDP socket.\n");
        return 1;
    }

    (void)vcpe_setsockopt_int(sock, SOL_SOCKET, SO_REUSEADDR, 1);

    sockaddr_in bind_addr{};
    bind_addr.sin_family = AF_INET;
    bind_addr.sin_port = htons(static_cast<uint16_t>(port));
    if (inet_pton(AF_INET, bind_ip.c_str(), &bind_addr.sin_addr) != 1) {
        std::fprintf(stderr, "Invalid IPv4 bind address: %s\n", bind_ip.c_str());
        vcpe_close_socket(sock);
        return 1;
    }

    if (::bind(sock, reinterpret_cast<const sockaddr*>(&bind_addr), sizeof(bind_addr)) < 0) {
        std::fprintf(stderr, "Failed to bind %s:%d.\n", bind_ip.c_str(), port);
        vcpe_close_socket(sock);
        return 1;
    }

    vcpe_socket_t disc_sock = kInvalidSocket;
    if (discovery_port > 0) {
        disc_sock = ::socket(AF_INET, SOCK_DGRAM, 0);
        if (disc_sock != kInvalidSocket) {
            (void)vcpe_setsockopt_int(disc_sock, SOL_SOCKET, SO_REUSEADDR, 1);
#ifdef SO_REUSEPORT
            (void)vcpe_setsockopt_int(disc_sock, SOL_SOCKET, SO_REUSEPORT, 1);
#endif
            (void)vcpe_setsockopt_int(disc_sock, SOL_SOCKET, SO_BROADCAST, 1);
            sockaddr_in daddr{};
            daddr.sin_family = AF_INET;
            daddr.sin_port = htons(static_cast<uint16_t>(discovery_port));
            daddr.sin_addr.s_addr = htonl(INADDR_ANY);
            if (::bind(disc_sock, reinterpret_cast<const sockaddr*>(&daddr), sizeof(daddr)) < 0) {
                vcpe_close_socket(disc_sock);
                disc_sock = kInvalidSocket;
            }
        }
    }

    if (!quiet) {
        std::printf(
            "========================================================\n"
            "  VCPE Dedicated Voice Server (v0.0.1-beta)\n"
            "  Room Name   : %s\n"
            "  Bind IP     : %s\n"
            "  UDP Port    : %d\n"
            "  LAN Beacon  : UDP %d (%s)\n"
            "  Max Players : %d\n"
            "  Idle Timeout: %ds\n"
            "  Protocol    : ABVC control + RFC 3550 RTP (PT98/PT11)\n"
            "  Status      : Listening (Ctrl+C to stop)\n"
            "========================================================\n",
            server_name.c_str(),
            bind_ip.c_str(),
            port,
            discovery_port,
            disc_sock != kInvalidSocket ? "active" : "disabled/busy",
            max_players,
            timeout_sec);
        std::fflush(stdout);
    }

    std::vector<Peer> peers;
    peers.reserve(static_cast<size_t>(max_players));
    uint8_t buf[kMaxPacketBytes];
    auto last_sweep = std::chrono::steady_clock::now();
    auto last_beacon = std::chrono::steady_clock::now() - std::chrono::seconds(5);

    while (!g_stop) {
        pollfd pfds[2]{};
        int nfds = 1;
        pfds[0].fd = sock;
        pfds[0].events = POLLIN;
        if (disc_sock != kInvalidSocket) {
            pfds[1].fd = disc_sock;
            pfds[1].events = POLLIN;
            nfds = 2;
        }
        int rc = vcpe_poll(pfds, static_cast<unsigned long>(nfds), 200);
        auto now = std::chrono::steady_clock::now();

        if (std::chrono::duration_cast<std::chrono::seconds>(now - last_sweep).count() >= 1) {
            if (purge_timed_out_peers(peers, timeout_sec, now, quiet)) {
                broadcast_roster(sock, peers, max_players);
            }
            last_sweep = now;
        }

        if (disc_sock != kInvalidSocket &&
            std::chrono::duration_cast<std::chrono::milliseconds>(now - last_beacon).count() >= 2000) {
            const std::string beacon = build_beacon_payload(server_name, port, peers.size(), max_players);
            sockaddr_in baddr{};
            baddr.sin_family = AF_INET;
            baddr.sin_port = htons(static_cast<uint16_t>(discovery_port));
            baddr.sin_addr.s_addr = htonl(INADDR_BROADCAST);
            send_text_to_addr(disc_sock, baddr, beacon);
            last_beacon = now;
        }

        if (rc < 0) {
            if (vcpe_poll_interrupted()) {
                continue;
            }
            break;
        }

        if (disc_sock != kInvalidSocket && (pfds[1].revents & POLLIN) != 0) {
            sockaddr_in dsender{};
            vcpe_socklen_t dlen = sizeof(dsender);
            vcpe_ssize_t dn = recvfrom(disc_sock,
                                       reinterpret_cast<char*>(buf),
#ifdef _WIN32
                                       static_cast<int>(sizeof(buf)),
#else
                                       sizeof(buf),
#endif
                                       0,
                                       reinterpret_cast<sockaddr*>(&dsender),
                                       &dlen);
            if (dn >= 13 && std::memcmp(buf, "ABVC|DISCOVER", 13) == 0) {
                send_text_to_addr(
                    disc_sock, dsender, build_beacon_payload(server_name, port, peers.size(), max_players));
            }
        }

        if ((pfds[0].revents & POLLIN) == 0) {
            continue;
        }

        sockaddr_in sender{};
        vcpe_socklen_t sender_len = sizeof(sender);
        vcpe_ssize_t n = recvfrom(sock,
                                  reinterpret_cast<char*>(buf),
#ifdef _WIN32
                                  static_cast<int>(sizeof(buf)),
#else
                                  sizeof(buf),
#endif
                                  0,
                                  reinterpret_cast<sockaddr*>(&sender),
                                  &sender_len);
        if (n <= 0) {
            continue;
        }

        char ip_cstr[INET_ADDRSTRLEN] = "0.0.0.0";
        (void)inet_ntop(AF_INET, &sender.sin_addr, ip_cstr, sizeof(ip_cstr));
        const uint32_t ip_be = sender.sin_addr.s_addr;
        const uint16_t port_be = sender.sin_port;
        const uint16_t port_host = ntohs(port_be);

        // Control packet family: "ABVC|..."
        if (n >= 5 && std::memcmp(buf, "ABVC|", 5) == 0) {
            std::string packet(reinterpret_cast<const char*>(buf), static_cast<size_t>(n));
            while (!packet.empty() && (packet.back() == '\n' || packet.back() == '\r')) {
                packet.pop_back();
            }
            std::vector<std::string> fields = split_pipe_fields(packet);
            if (fields.size() < 2) {
                continue;
            }
            const std::string& cmd = fields[1];

            if (cmd == "JOIN") {
                if (purge_timed_out_peers(peers, timeout_sec, now, quiet)) {
                    broadcast_roster(sock, peers, max_players);
                }
                const uint32_t ssrc = fields.size() >= 3 ? parse_ssrc(fields[2]) : 0;
                const std::string raw_name = fields.size() >= 4 ? fields[3] : "";
                const std::string base_name = sanitize_base_name(raw_name);

                int existing = find_peer_by_endpoint(peers, ip_be, port_be);
                if (existing >= 0) {
                    Peer& p = peers[static_cast<size_t>(existing)];
                    p.last_seen = now;
                    if (ssrc != 0) {
                        p.ssrc = ssrc;
                    }
                    bool name_changed = false;
                    if (to_lower_ascii(p.requested_name) != to_lower_ascii(base_name)) {
                        p.requested_name = base_name;
                        p.assigned_name = assign_unique_name(peers, base_name, static_cast<size_t>(existing));
                        name_changed = true;
                    }
                    const std::string reply = "ABVC|JOIN_OK|" + p.assigned_name + "|" +
                                              std::to_string(peers.size()) + "|" +
                                              std::to_string(max_players) + "|" +
                                              build_roster_csv(peers);
                    send_text_to_addr(sock, sender, reply);
                    if (name_changed) {
                        broadcast_roster(sock, peers, max_players);
                    }
                    continue;
                }

                if (static_cast<int>(peers.size()) >= max_players) {
                    const std::string deny = "ABVC|JOIN_DENY|ROOM_FULL|" +
                                             std::to_string(peers.size()) + "|" +
                                             std::to_string(max_players);
                    send_text_to_addr(sock, sender, deny);
                    if (!quiet) {
                        std::printf("[DENY] %s (%s:%u) rejected: ROOM_FULL (%zu/%d)\n",
                                    base_name.c_str(),
                                    ip_cstr,
                                    port_host,
                                    peers.size(),
                                    max_players);
                        std::fflush(stdout);
                    }
                    continue;
                }

                Peer p;
                p.ip_be = ip_be;
                p.port_be = port_be;
                p.ip_str = ip_cstr;
                p.port_host = port_host;
                p.ssrc = ssrc;
                p.requested_name = base_name;
                p.assigned_name = assign_unique_name(peers, base_name, static_cast<size_t>(-1));
                p.last_seen = now;
                peers.push_back(p);

                const std::string reply = "ABVC|JOIN_OK|" + p.assigned_name + "|" +
                                          std::to_string(peers.size()) + "|" +
                                          std::to_string(max_players) + "|" +
                                          build_roster_csv(peers);
                send_text_to_addr(sock, sender, reply);
                broadcast_roster(sock, peers, max_players);

                for (const Peer& existing : peers) {
                    if (!existing.avatar_hex.empty() && existing.assigned_name != p.assigned_name) {
                        send_text_to_addr(sock, sender, "ABVC|AVATAR|" + existing.assigned_name + "|" + existing.avatar_hex);
                    }
                }

                if (!quiet) {
                    std::printf("[JOIN] %s (requested: %s) from %s:%u (%zu/%d)\n",
                                p.assigned_name.c_str(),
                                p.requested_name.c_str(),
                                p.ip_str.c_str(),
                                p.port_host,
                                peers.size(),
                                max_players);
                    std::fflush(stdout);
                }
            } else if (cmd == "PING") {
                const uint32_t ssrc = fields.size() >= 3 ? parse_ssrc(fields[2]) : 0;
                int idx = find_peer_by_sender(peers, ip_be, port_be, ssrc);
                if (idx >= 0) {
                    Peer& p = peers[static_cast<size_t>(idx)];
                    p.ip_be = ip_be;
                    p.port_be = port_be;
                    p.port_host = port_host;
                    p.last_seen = now;
                    const std::string pong = "ABVC|PONG|" + p.assigned_name + "|" +
                                             std::to_string(peers.size()) + "|" +
                                             std::to_string(max_players) + "|" +
                                             build_roster_csv(peers);
                    send_text_to_addr(sock, sender, pong);
                } else {
                    const std::string pong = "ABVC|ROSTER|" + std::to_string(peers.size()) + "|" +
                                             std::to_string(max_players) + "|" +
                                             build_roster_csv(peers);
                    send_text_to_addr(sock, sender, pong);
                }
            } else if (cmd == "AVATAR" && fields.size() >= 4) {
                const uint32_t ssrc = parse_ssrc(fields[2]);
                const std::string& hex = fields[3];
                if (hex.size() == 1024) {
                    int idx = find_peer_by_sender(peers, ip_be, port_be, ssrc);
                    if (idx >= 0) {
                        Peer& p = peers[static_cast<size_t>(idx)];
                        p.avatar_hex = hex;
                        p.last_seen = now;
                        const std::string msg = "ABVC|AVATAR|" + p.assigned_name + "|" + hex;
                        for (const Peer& other : peers) {
                            send_text_to_peer(sock, other, msg);
                        }
                    }
                }
            } else if (cmd == "DISCOVER") {
                send_text_to_addr(
                    sock, sender, build_beacon_payload(server_name, port, peers.size(), max_players));
            } else if (cmd == "LEAVE") {
                const uint32_t ssrc = fields.size() >= 3 ? parse_ssrc(fields[2]) : 0;
                int idx = find_peer_by_sender(peers, ip_be, port_be, ssrc);
                if (idx >= 0) {
                    Peer departed = peers[static_cast<size_t>(idx)];
                    peers.erase(peers.begin() + idx);
                    broadcast_roster(sock, peers, max_players);
                    if (!quiet) {
                        std::printf("[LEAVE] %s (%s:%u) disconnected (%zu/%d)\n",
                                    departed.assigned_name.c_str(),
                                    departed.ip_str.c_str(),
                                    departed.port_host,
                                    peers.size(),
                                    max_players);
                        std::fflush(stdout);
                    }
                }
            }
            continue;
        }

        // Voice audio packet family: RFC 3550 RTP/PCM16 (version == 2 -> 0x80)
        if (n >= 12 && (buf[0] & 0xC0) == 0x80) {
            const uint32_t ssrc = (static_cast<uint32_t>(buf[8]) << 24) |
                                  (static_cast<uint32_t>(buf[9]) << 16) |
                                  (static_cast<uint32_t>(buf[10]) << 8) |
                                  static_cast<uint32_t>(buf[11]);
            int sender_idx = find_peer_by_sender(peers, ip_be, port_be, ssrc);
            if (sender_idx < 0) {
                continue;
            }
            peers[static_cast<size_t>(sender_idx)].last_seen = now;
            peers[static_cast<size_t>(sender_idx)].port_be = port_be;
            peers[static_cast<size_t>(sender_idx)].port_host = port_host;

            for (size_t i = 0; i < peers.size(); ++i) {
                if (static_cast<int>(i) == sender_idx) {
                    continue;
                }
                sockaddr_in dst{};
                dst.sin_family = AF_INET;
                dst.sin_addr.s_addr = peers[i].ip_be;
                dst.sin_port = peers[i].port_be;
                (void)sendto(sock,
                             reinterpret_cast<const char*>(buf),
#ifdef _WIN32
                             static_cast<int>(n),
#else
                             static_cast<size_t>(n),
#endif
                             0,
                             reinterpret_cast<const sockaddr*>(&dst),
                             sizeof(dst));
            }
        }
    }

    if (!quiet) {
        std::printf("[STOP] Voice server shutting down cleanly.\n");
        std::fflush(stdout);
    }
    if (disc_sock != kInvalidSocket) {
        vcpe_close_socket(disc_sock);
    }
    vcpe_close_socket(sock);
    return 0;
}
