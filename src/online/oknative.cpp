/* The game talks UDP to "10.x.y.z" stand-in addresses made from player ids, exactly as it does with okplay.dll.
 * Here those datagrams travel over ENet connections that okplay's oknative code sets up. The host has one connection
 * per joiner; joiners only ever talk to the host, which relays race traffic itself. */
#include "oknative.h"

#include <enet/enet.h>
extern "C" int (*enet_virtual_send_hook)(const ENetAddress *, const ENetBuffer *, size_t);
extern "C" int (*enet_virtual_receive_hook)(ENetAddress *, ENetBuffer *, size_t);
extern "C" {
#include "okplay_game.h"
#include "okp.h"
#include "../../third_party/okplay/rr_fix.h"
extern uint32_t rrf_sim_ms;   /* rr_fix.c's clock */
}

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace oknative
{
    typedef uint8_t uint8;
    typedef uint16_t uint16;
    typedef uint32_t uint32;
    typedef uint64_t uint64;
    typedef int64_t int64;

    OknHooks g_Hooks = {};

    __attribute__((format(printf, 1, 2))) void Log(const char *format, ...)
    {
        char line[512];
        va_list args;
        va_start(args, format);
        vsnprintf(line, sizeof line, format, args);
        va_end(args);
        if (g_Hooks.log) g_Hooks.log(line);
    }
/* The vendored files log the Android way. */
#define __android_log_print(level, tag, ...) Log(__VA_ARGS__)

    int64 NowMs()
    {
        timespec now;
        clock_gettime(CLOCK_MONOTONIC, &now);
        return static_cast<int64>(now.tv_sec) * 1000 + now.tv_nsec / 1000000;
    }

    uint64 Random64()
    {
        std::random_device device;
        return static_cast<uint64>(device()) << 32 | device();
    }

    struct Out
    {
        std::vector<uint8> b;
        void u8(uint8 v) { b.push_back(v); }
        void u16(uint16 v) { u8(v & 0xff); u8(v >> 8); }
        void u32(uint32 v) { u16(v & 0xffff); u16(v >> 16); }
        void u64(uint64 v) { u32(static_cast<uint32>(v)); u32(static_cast<uint32>(v >> 32)); }
        void raw(const void *p, size_t n) { const uint8 *d = static_cast<const uint8 *>(p); b.insert(b.end(), d, d + n); }
        void str(const std::string &s) { size_t n = std::min<size_t>(s.size(), 0xffff); u16(static_cast<uint16>(n)); raw(s.data(), n); }
        void kv(const std::map<std::string, std::string> &m) { u16(static_cast<uint16>(m.size())); for (auto &e : m) { str(e.first); str(e.second); } }
    };

    struct In
    {
        const uint8 *p; size_t n; size_t o = 0; bool ok = true;
        In(const void *data, size_t size) : p(static_cast<const uint8 *>(data)), n(size) {}
        bool need(size_t k) { if (k > n - o) ok = false; return ok; }
        uint8 u8() { return need(1) ? p[o++] : 0; }
        uint16 u16() { uint16 low = u8(); return static_cast<uint16>(low | u8() << 8); }
        uint32 u32() { uint32 low = u16(); return low | static_cast<uint32>(u16()) << 16; }
        uint64 u64() { uint64 low = u32(); return low | static_cast<uint64>(u32()) << 32; }
        std::string str() { uint16 k = u16(); if (!need(k)) return {}; std::string s(reinterpret_cast<const char *>(p + o), k); o += k; return s; }
        std::map<std::string, std::string> kv() { std::map<std::string, std::string> m; uint16 c = u16(); for (int i = 0; i < c && ok; i++) { auto k = str(); m[k] = str(); } return m; }
    };

    /* ---- what the vendored files expect around them ---- */
    struct Lobby
    {
        uint64 id = 0;
        bool joinable = true;
        int limit = 8;
        std::map<std::string, std::string> data;
        std::vector<int> members;   /* only counted */
    };
    struct LobbyInfo
    {
        uint64 id = 0, owner = 0;
        uint32 ip = 0; uint16 port = 0;
        int members = 0, limit = 0;
        bool joinable = false;
        std::string ownerName;
        std::map<std::string, std::string> data;
        uint32 room = 0;
        bool okplay = false;
        std::vector<ENetAddress> cands;
    };

    ENetHost *g_Host = nullptr;
    uint16 g_Port = 0;
    uint64 g_MyId = 0;
    std::string g_MyName;
    Lobby g_Lobby;
    bool g_InLobby = false;      /* our room is open to joiners */
    bool g_IsOwner = false;
    bool g_JoinPending = false;
    std::vector<int> g_Conns;    /* "a match goes on": non-empty while we are in a session */
    std::map<uint64, LobbyInfo> g_LobbyCache;
    std::vector<LobbyInfo> g_PendingLobbyList;
    std::map<uint64, std::string> g_Names;
    bool g_ListLoading = false;

    enum class Rv { Ping };
    const uint8 c_PingMagic[4] = { 'R', 'R', '9', 'p' };
    Out RvHeader(Rv) { Out o; o.raw(c_PingMagic, 4); return o; }
    void RvSend(const ENetAddress &to, const Out &o)
    {
        ENetBuffer buffer;
        buffer.data = const_cast<uint8 *>(o.b.data());
        buffer.dataLength = o.b.size();
        enet_socket_send(g_Host->socket, &to, &buffer, 1);
    }
    void PumpRendezvous() {}
    bool UpnpCandidate(ENetAddress &out);
    void RelayStart(uint32 room, int64 armMs);
    void OnServerReply(bool ok);

#include "../../third_party/oknative/okplay_client.inc"
#include "../../third_party/oknative/netplus.inc"

    /* ---- the session ---- */
    constexpr uint32 c_Magic = 0x35395252u;   /* "RR95" */
    constexpr uint16 c_Protocol = 1;
    constexpr uint16 c_PortBase = 50695, c_LanPort = 50694;
    constexpr int c_PortTries = 8, c_Peers = 64;
    constexpr uint8 c_Control = 0, c_Datagrams = 1;
    constexpr uint16 c_AdvertPort = 6995;     /* Road Rash lists games from broadcasts on this port */
    constexpr size_t c_AdvertBytes = 57, c_AdvertAddress = 4, c_AdvertSlots = 17, c_AdvertName = 37, c_NameBytes = 20;
    constexpr size_t c_MostDatagram = 1200, c_MostQueued = 256, c_MostHeld = 16;
    constexpr int64 c_JoinMs = 19000, c_RelayAfterMs = 2500, c_IdleMs = 3000, c_LanRoomMs = 6000;
    constexpr int c_PasswordTries = 5;

    enum class Msg : uint8 { Hello = 1, Challenge, Auth, Welcome, WrongPassword, Closed, Full, Fixes, Datagram };

    struct Packet { uint32 address; uint16 port; std::vector<uint8> data; };
    struct Socket
    {
        uint16 port = 0, peerPort = 0;
        uint32 address = 0, peer = 0;
        std::deque<Packet> queue;
    };
    struct Link { uint64 id = 0; bool in = false; int tries = 0; uint8 nonce[16] = {}; };
    enum class Join { None, Connecting, Checking, In, WrongPassword, Failed };

    int g_Mode = 0;
    std::map<int, Socket> g_Sockets;
    uint16 g_NextPort = 30000;
    int64 g_LastSocketMs = 0;          /* 0: the session has had no socket yet */
    std::map<ENetPeer *, Link> g_Links;   /* host: one per joiner */
    std::set<uint64> g_Known;             /* host: joiners let in before; they may return after the room closed */
    std::string g_HostPassword;
    std::string g_Advert;

    Join g_Join = Join::None;
    LobbyInfo g_JoinRoom;
    std::string g_JoinPassword;
    uint8 g_JoinNonce[16];
    ENetPeer *g_OwnerPeer = nullptr;
    std::vector<ENetPeer *> g_Candidates;
    std::deque<std::vector<uint8>> g_Held;   /* what the game sent before the host let us in */
    int64 g_JoinStart = 0, g_JoinRetry = 0;
    bool g_RelayTried = false, g_ForceRelay = false, g_Offline = false;

    int g_LanSocket = -1;
    std::map<uint32, std::pair<LobbyInfo, int64>> g_LanRooms;
    int64 g_NextSearch = 0, g_NextInject = 0;
    bool g_LanSearching = false;

    int g_ServerFailures = 0;
    bool g_ServerTold = false;
    std::deque<int> g_Notices;
    bool g_ThreadStarted = false;
    bool g_Fixes = false;

    uint32 StandIn(uint64 id)   /* as okplay: 10.a.b.c with c in 1..254 */
    {
        uint32 h = static_cast<uint32>(id ^ (id >> 32));
        h ^= h >> 16;
        h *= 0x45d9f3bu;
        h ^= h >> 16;
        return htonl(10u << 24 | (h >> 16 & 255) << 16 | (h >> 8 & 255) << 8 | (h % 254 + 1));
    }

    void OnServerReply(bool ok)
    {
        if (ok) { g_ServerFailures = 0; g_ServerTold = false; return; }
        if (++g_ServerFailures < 3 || g_ServerTold) return;
        g_ServerTold = true;
        g_Notices.push_back(OKN_UI_SERVER_DOWN);
    }

    /* ---- SHA-256: a password never travels, only the answer to the host's random challenge ---- */
    struct Sha256
    {
        uint32 h[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
        static uint32 rotate(uint32 v, int n) { return v >> n | v << (32 - n); }
        void block(const uint8 *p)
        {
            static const uint32 k[64] = {
                0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
                0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
                0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
                0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
                0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
                0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
                0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
                0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2 };
            uint32 w[64], v[8];
            for (int i = 0; i < 16; i++) w[i] = uint32(p[i * 4]) << 24 | uint32(p[i * 4 + 1]) << 16 | uint32(p[i * 4 + 2]) << 8 | p[i * 4 + 3];
            for (int i = 16; i < 64; i++)
                w[i] = w[i - 16] + w[i - 7] + (rotate(w[i - 15], 7) ^ rotate(w[i - 15], 18) ^ w[i - 15] >> 3)
                     + (rotate(w[i - 2], 17) ^ rotate(w[i - 2], 19) ^ w[i - 2] >> 10);
            memcpy(v, h, sizeof v);
            for (int i = 0; i < 64; i++)
            {
                uint32 a = v[7] + (rotate(v[4], 6) ^ rotate(v[4], 11) ^ rotate(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + k[i] + w[i];
                uint32 b = (rotate(v[0], 2) ^ rotate(v[0], 13) ^ rotate(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
                memmove(v + 1, v, 7 * sizeof v[0]);
                v[4] += a;
                v[0] = a + b;
            }
            for (int i = 0; i < 8; i++) h[i] += v[i];
        }
        static std::vector<uint8> of(std::vector<uint8> d)
        {
            Sha256 s;
            uint64 bits = d.size() * 8;
            d.push_back(0x80);
            while (d.size() % 64 != 56) d.push_back(0);
            for (int i = 7; i >= 0; i--) d.push_back(static_cast<uint8>(bits >> (i * 8)));
            for (size_t i = 0; i < d.size(); i += 64) s.block(&d[i]);
            std::vector<uint8> out;
            for (uint32 v : s.h) for (int i = 3; i >= 0; i--) out.push_back(static_cast<uint8>(v >> (i * 8)));
            return out;
        }
    };

    std::vector<uint8> Answer(const uint8 *nonce, uint32 room, const std::string &password)
    {
        Out o;
        o.raw(nonce, 16); o.u32(room); o.str(password);
        return Sha256::of(o.b);
    }

    /* ---- sending ---- */
    void Send(ENetPeer *peer, uint8 channel, const void *data, size_t length)
    {
        if (!peer || peer->state != ENET_PEER_STATE_CONNECTED) return;
        ENetPacket *packet = enet_packet_create(data, length, channel == c_Control ? ENET_PACKET_FLAG_RELIABLE : ENET_PACKET_FLAG_UNSEQUENCED);
        if (packet && enet_peer_send(peer, channel, packet)) enet_packet_destroy(packet);
    }
    void Send(ENetPeer *peer, const Out &o) { Send(peer, c_Control, o.b.data(), o.b.size()); }
    void Send(ENetPeer *peer, Msg kind) { Out o; o.u8(static_cast<uint8>(kind)); Send(peer, o); }

    /* ---- the game's sockets ---- */
    void Queue(Socket &s, uint32 from, uint16 port, const uint8 *data, size_t length)
    {
        if (s.queue.size() >= c_MostQueued) return;   /* a full socket buffer drops too */
        s.queue.push_back({ from, port, std::vector<uint8>(data, data + length) });
    }

    /* The socket connected to this sender, else every unconnected one on the port, as okplay does. */
    void Deliver(uint32 from, uint16 source, uint16 target, const uint8 *data, size_t length)
    {
        for (auto &e : g_Sockets)
        {
            Socket &s = e.second;
            if (s.port != target || s.peer != from || s.peerPort != source) continue;
            Queue(s, from, source, data, length);
            return;
        }
        for (auto &e : g_Sockets) if (e.second.port == target && !e.second.peer) Queue(e.second, from, source, data, length);
    }

    /* ---- joining ---- */
    void DropCandidates(ENetPeer *keep)
    {
        for (ENetPeer *peer : g_Candidates)
        {
            if (peer == keep) continue;
            if (peer->state == ENET_PEER_STATE_CONNECTED) enet_peer_disconnect_now(peer, 0);
            else enet_peer_reset(peer);
        }
        g_Candidates.clear();
    }

    void LeaveRoom(Join why)
    {
        DropCandidates(nullptr);
        if (g_OwnerPeer) { enet_peer_disconnect_now(g_OwnerPeer, 0); g_OwnerPeer = nullptr; }
        g_Held.clear();
        g_JoinPending = false;
        g_OkpJoinRoom = 0;
        g_Conns.clear();
        g_Join = why;
        g_JoinRetry = NowMs() + 2000;
    }

    void JoinFailed(int notice, const char *why)
    {
        Log("could not join room %08x: %s", g_JoinRoom.room, why);
        LeaveRoom(Join::Failed);
        g_Notices.push_back(notice);
    }

    void SendAnswer()
    {
        Out o;
        o.u8(static_cast<uint8>(Msg::Auth));
        std::vector<uint8> answer = Answer(g_JoinNonce, g_JoinRoom.room, g_JoinPassword);
        o.raw(answer.data(), answer.size());
        Send(g_OwnerPeer, o);
        g_Join = Join::Checking;
    }

    void StartJoin(const LobbyInfo &room, const std::string &password)
    {
        if (g_IsOwner || !g_Host) return;
        bool same = g_JoinRoom.owner == room.owner && g_JoinRoom.room == room.room;
        if (same && g_Join == Join::WrongPassword && g_OwnerPeer)   /* another try on the same connection */
        {
            g_JoinPassword = password;
            g_JoinStart = NowMs();
            g_JoinPending = true;
            SendAnswer();
            return;
        }
        if (same && g_JoinPassword == password && (g_Join == Join::Connecting || g_Join == Join::Checking || g_Join == Join::In)) return;
        std::deque<std::vector<uint8>> held;
        if (same) held.swap(g_Held);
        LeaveRoom(Join::Connecting);
        g_Held.swap(held);
        g_JoinRoom = room;
        g_JoinPassword = password;
        g_JoinStart = NowMs();
        g_JoinPending = true;
        g_RelayTried = false;
        if (g_Mode == OKN_MODE_ONLINE) { g_OkpJoinRoom = room.room; g_OkpNextKnock = 0; }
        if (!(g_ForceRelay && g_Mode == OKN_MODE_ONLINE))
            for (const ENetAddress &address : room.cands)
                if (ENetPeer *peer = enet_host_connect(g_Host, &address, 2, c_Protocol)) g_Candidates.push_back(peer);
        Log("joining room %08x (%d addresses)", room.room, static_cast<int>(room.cands.size()));
    }

    std::vector<LobbyInfo> Rooms()
    {
        std::vector<LobbyInfo> rooms;
        if (g_Mode == OKN_MODE_ONLINE) OkpAddRecent(rooms);
        else for (auto &e : g_LanRooms) rooms.push_back(e.second.first);
        return rooms;
    }

    bool FindRoom(uint32 address, LobbyInfo &out)
    {
        for (LobbyInfo &room : Rooms()) if (StandIn(room.owner) == address) { out = room; return true; }
        if (g_JoinRoom.owner && StandIn(g_JoinRoom.owner) == address) { out = g_JoinRoom; return true; }
        return false;
    }

    bool Locked(const LobbyInfo &room)
    {
        auto it = room.data.find("locked");
        return it != room.data.end() && it->second == "1";
    }

    /* ---- hosting ---- */
    void ReadAdvert(const uint8 *data, size_t length)
    {
        g_Advert.assign(reinterpret_cast<const char *>(data), length);
        g_Lobby.data["advert"] = g_Advert;
        g_Lobby.data["locked"] = g_HostPassword.empty() ? "0" : "1";
        if (length != c_AdvertBytes) return;
        int free = std::min<int>(data[c_AdvertSlots], g_Lobby.limit - 1);
        g_Lobby.members.resize(static_cast<size_t>(g_Lobby.limit - free));
        const char *name = reinterpret_cast<const char *>(data + c_AdvertName);
        g_Lobby.data["name"] = g_MyName = std::string(name, strnlen(name, c_NameBytes));
    }

    void Broadcast(const uint8 *data, size_t length)
    {
        if (!g_IsOwner)
        {
            LeaveRoom(Join::None);
            g_JoinRoom = {};
            g_IsOwner = true;
            g_Lobby = {};
            g_Lobby.id = LobbyOfRoom(static_cast<uint32>(Random64()) | 1);
            if (g_Mode == OKN_MODE_ONLINE && !g_Offline) UpnpMapAsync();
            Log("hosting room %08x on port %d", RoomOf(g_Lobby.id), g_Port);
        }
        ReadAdvert(data, length);
        g_InLobby = true;
    }

    bool Browsing()
    {
        if (g_IsOwner || g_Join == Join::In) return false;
        for (auto &e : g_Sockets) if (e.second.port == c_AdvertPort && !e.second.peer) return true;
        return false;
    }

    void Route(uint16 source, uint32 address, uint16 target, const uint8 *data, size_t length)
    {
        rrf_sim_ms = static_cast<uint32>(NowMs());
        if (g_Fixes) rrf_game_out(data, static_cast<int>(length));
        Out o;
        o.u8(static_cast<uint8>(Msg::Datagram)); o.u16(source); o.u16(target); o.raw(data, length);
        if (g_IsOwner)
        {
            for (auto &e : g_Links)
                if (e.second.in && StandIn(e.second.id) == address) { Send(e.first, c_Datagrams, o.b.data(), o.b.size()); break; }
            return;
        }
        if (g_Join == Join::In && StandIn(g_JoinRoom.owner) == address)
        {
            Send(g_OwnerPeer, c_Datagrams, o.b.data(), o.b.size());
            return;
        }
        LobbyInfo room;
        if (!FindRoom(address, room)) return;
        bool same = g_JoinRoom.owner == room.owner;
        if (g_Join == Join::WrongPassword || (g_Join == Join::Failed && NowMs() < g_JoinRetry)) return;
        StartJoin(room, same ? g_JoinPassword : std::string());
        if (g_Held.size() < c_MostHeld) g_Held.push_back(std::move(o.b));
    }

    /* ---- what arrives ---- */
    void HostHears(ENetPeer *peer, Msg kind, In &in)
    {
        Link &link = g_Links[peer];
        if (kind == Msg::Hello)
        {
            uint32 magic = in.u32(); uint16 protocol = in.u16(); uint32 room = in.u32(); uint64 id = in.u64(), wanted = in.u64();
            if (!in.ok || magic != c_Magic || protocol != c_Protocol || !id || id == g_MyId || wanted != g_MyId || link.id) { enet_peer_disconnect_later(peer, 0); return; }
            bool known = g_Known.count(id);
            if (!g_IsOwner || room != RoomOf(g_Lobby.id) || (!g_InLobby && !known)) { Send(peer, Msg::Closed); enet_peer_disconnect_later(peer, 0); return; }
            if (!known && static_cast<int>(g_Lobby.members.size()) >= g_Lobby.limit) { Send(peer, Msg::Full); enet_peer_disconnect_later(peer, 0); return; }
            link.id = id;
            for (int i = 0; i < 16; i += 8) { uint64 v = Random64(); memcpy(link.nonce + i, &v, 8); }
            Out o;
            o.u8(static_cast<uint8>(Msg::Challenge)); o.raw(link.nonce, 16);
            Send(peer, o);
        }
        else if (kind == Msg::Auth && link.id && !link.in)
        {
            std::vector<uint8> want = Answer(link.nonce, RoomOf(g_Lobby.id), g_HostPassword);
            uint8 wrong = in.need(want.size()) ? 0 : 1;
            for (size_t i = 0; i < want.size() && in.ok; i++) wrong |= want[i] ^ in.p[in.o + i];
            if (wrong)
            {
                Log("player %016llx: wrong password", static_cast<unsigned long long>(link.id));
                Send(peer, Msg::WrongPassword);
                if (++link.tries >= c_PasswordTries) enet_peer_disconnect_later(peer, 0);
                return;
            }
            for (auto it = g_Links.begin(); it != g_Links.end();)   /* the same player on an older connection */
            {
                if (it->first == peer || it->second.id != link.id || !it->second.in) { ++it; continue; }
                enet_peer_reset(it->first);
                it = g_Links.erase(it);
            }
            link.in = true;
            g_Known.insert(link.id);
            g_Conns.assign(1, 1);
            Send(peer, Msg::Welcome);
            Log("player %016llx is in, over %s", static_cast<unsigned long long>(link.id), AddrStr(peer->address).c_str());
        }
    }

    void JoinerHears(ENetPeer *peer, Msg kind, In &in)
    {
        bool candidate = std::find(g_Candidates.begin(), g_Candidates.end(), peer) != g_Candidates.end();
        if (kind == Msg::Hello) { enet_peer_disconnect_later(peer, 0); return; }   /* someone took us for a host */
        if (peer != g_OwnerPeer && !candidate) return;
        switch (kind)
        {
        case Msg::Challenge:
            if (!in.need(16)) return;
            if (candidate)   /* the first way through to the host itself; the others are not needed */
            {
                g_OwnerPeer = peer;
                DropCandidates(peer);
            }
            memcpy(g_JoinNonce, in.p + in.o, 16);
            SendAnswer();
            break;
        case Msg::Welcome:
            if (g_Join != Join::Checking) return;
            g_Join = Join::In;
            g_JoinPending = false;
            g_OkpJoinRoom = 0;
            g_Conns.assign(1, 1);
            Log("in room %08x over %s", g_JoinRoom.room, AddrStr(peer->address).c_str());
            for (auto &held : g_Held) Send(peer, c_Datagrams, held.data(), held.size());
            g_Held.clear();
            break;
        case Msg::WrongPassword:
            g_Join = Join::WrongPassword;
            g_JoinPending = false;
            break;
        case Msg::Closed: JoinFailed(OKN_UI_NO_ANSWER, "the race has started or closed"); break;
        case Msg::Full: JoinFailed(OKN_UI_GAME_FULL, "it is full"); break;
        default: break;
        }
    }

    void Hear(ENetPeer *peer, const ENetPacket *packet)
    {
        In in(packet->data, packet->dataLength);
        Msg kind = static_cast<Msg>(in.u8());
        uint64 from = 0;
        if (peer == g_OwnerPeer) { if (g_Join == Join::In) from = g_JoinRoom.owner; }
        else { auto it = g_Links.find(peer); if (it != g_Links.end() && it->second.in) from = it->second.id; }
        if (kind == Msg::Datagram)
        {
            uint16 source = in.u16(), target = in.u16();
            size_t length = packet->dataLength - in.o;
            if (!from || !in.ok || length > c_MostDatagram) return;
            const uint8 *data = in.p + in.o;
            uint8 filtered[c_MostDatagram];
            if (g_Fixes && rrf_game_filter(data, static_cast<int>(length), filtered)) data = filtered;
            Deliver(StandIn(from), source, target, data, length);
        }
        else if (kind == Msg::Fixes) { if (from && g_Fixes) rrf_ctrl(from, in.p + in.o, static_cast<int>(packet->dataLength - in.o)); }
        else if (g_IsOwner) HostHears(peer, kind, in);
        else JoinerHears(peer, kind, in);
    }

    void Connected(ENetPeer *peer)
    {
        enet_peer_timeout(peer, 0, 5000, 20000);
        /* ENet thins out unreliable packets when the ping rises; the game wants all of them. */
        enet_peer_throttle_configure(peer, ENET_PEER_PACKET_THROTTLE_INTERVAL, ENET_PEER_PACKET_THROTTLE_SCALE, 0);
        if (std::find(g_Candidates.begin(), g_Candidates.end(), peer) == g_Candidates.end()) return;   /* a joiner of ours */
        if (g_Join != Join::Connecting || g_OwnerPeer) return;
        /* A private address may belong to another phone on this network, or to this one: only the host answers this. */
        Out o;
        o.u8(static_cast<uint8>(Msg::Hello)); o.u32(c_Magic); o.u16(c_Protocol); o.u32(g_JoinRoom.room); o.u64(g_MyId); o.u64(g_JoinRoom.owner);
        Send(peer, o);
    }

    void Disconnected(ENetPeer *peer)
    {
        g_Candidates.erase(std::remove(g_Candidates.begin(), g_Candidates.end(), peer), g_Candidates.end());
        auto link = g_Links.find(peer);
        if (link != g_Links.end())
        {
            if (link->second.in) Log("player %016llx has gone", static_cast<unsigned long long>(link->second.id));
            g_Links.erase(link);
        }
        if (peer != g_OwnerPeer) return;
        g_OwnerPeer = nullptr;
        if (g_Join == Join::In)   /* the game's next packet joins again */
        {
            Log("lost the connection to the host");
            LeaveRoom(Join::Failed);
            g_JoinRetry = 0;
        }
        else if (g_Join != Join::Failed) JoinFailed(OKN_UI_NO_ANSWER, "the host hung up");
    }

    int ENET_CALLBACK Intercept(ENetHost *host, ENetEvent *)
    {
        const uint8 *data = host->receivedData;
        size_t length = host->receivedDataLength;
        if (length >= 4 && !memcmp(data, c_PingMagic, 4)) return 1;
        return StunHandle(data, length) ? 1 : 0;
    }

    /* ---- races on the same network ---- */
    void LanSearching(bool on)
    {
        if (g_LanSearching == on) return;
        g_LanSearching = on;
        if (g_Hooks.lan_search) g_Hooks.lan_search(on);
    }

    void CloseLan()
    {
        if (g_LanSocket >= 0) close(g_LanSocket);
        g_LanSocket = -1;
        LanSearching(false);
    }

    void OpenLan(bool host)
    {
        if (g_LanSocket >= 0) return;
        g_LanSocket = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
        if (g_LanSocket < 0) return;
        int one = 1;
        setsockopt(g_LanSocket, SOL_SOCKET, SO_BROADCAST, &one, sizeof one);
        setsockopt(g_LanSocket, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
        fcntl(g_LanSocket, F_SETFL, fcntl(g_LanSocket, F_GETFL) | O_NONBLOCK);
        sockaddr_in at = {};
        at.sin_family = AF_INET;
        at.sin_port = htons(host ? c_LanPort : 0);
        if (bind(g_LanSocket, reinterpret_cast<sockaddr *>(&at), sizeof at)) Log("LAN search port %d is taken: others will not see this race", c_LanPort);
        LanSearching(true);
    }

    void LanSend(const Out &o, uint32 address, uint16 port)
    {
        sockaddr_in to = {};
        to.sin_family = AF_INET;
        to.sin_addr.s_addr = address;
        to.sin_port = htons(port);
        sendto(g_LanSocket, o.b.data(), o.b.size(), MSG_NOSIGNAL, reinterpret_cast<sockaddr *>(&to), sizeof to);
    }

    void LanSearch()
    {
        Out o;
        o.u32(c_Magic); o.u16(c_Protocol); o.u8(1);
        LanSend(o, INADDR_BROADCAST, c_LanPort);
        ifaddrs *list = nullptr;
        if (getifaddrs(&list)) return;
        for (ifaddrs *i = list; i; i = i->ifa_next)
            if (i->ifa_addr && i->ifa_addr->sa_family == AF_INET && (i->ifa_flags & IFF_UP) && (i->ifa_flags & IFF_BROADCAST) && i->ifa_broadaddr)
                LanSend(o, reinterpret_cast<sockaddr_in *>(i->ifa_broadaddr)->sin_addr.s_addr, c_LanPort);
        freeifaddrs(list);
    }

    void PumpLan()
    {
        if (g_LanSocket < 0) return;
        uint8 buffer[1500];
        sockaddr_in from;
        socklen_t size = sizeof from;
        ssize_t got;
        while ((got = recvfrom(g_LanSocket, buffer, sizeof buffer, 0, reinterpret_cast<sockaddr *>(&from), &size)) > 0)
        {
            In in(buffer, static_cast<size_t>(got));
            size = sizeof from;
            if (in.u32() != c_Magic || in.u16() != c_Protocol) continue;
            uint8 kind = in.u8();
            if (kind == 1 && g_InLobby)
            {
                Out o;
                o.u32(c_Magic); o.u16(c_Protocol); o.u8(2);
                o.u32(RoomOf(g_Lobby.id)); o.u64(g_MyId); o.u16(g_Port);
                o.u16(static_cast<uint16>(g_Lobby.members.size())); o.u16(static_cast<uint16>(g_Lobby.limit));
                o.str(g_MyName); o.kv(g_Lobby.data);
                LanSend(o, from.sin_addr.s_addr, ntohs(from.sin_port));
            }
            else if (kind == 2 && !g_IsOwner)
            {
                LobbyInfo room;
                room.room = in.u32(); room.owner = in.u64();
                ENetAddress address;
                address.host = from.sin_addr.s_addr; address.port = in.u16();
                room.members = in.u16(); room.limit = in.u16(); room.ownerName = in.str(); room.data = in.kv();
                if (!in.ok || !room.owner || room.owner == g_MyId || (g_LanRooms.size() >= 64 && !g_LanRooms.count(room.room))) continue;
                room.id = LobbyOfRoom(room.room);
                room.cands.push_back(address);
                g_LanRooms[room.room] = { room, NowMs() };
            }
        }
        for (auto it = g_LanRooms.begin(); it != g_LanRooms.end();)
            if (NowMs() - it->second.second > c_LanRoomMs) it = g_LanRooms.erase(it); else ++it;
    }

    /* The game's own race list hears each room's broadcast as if the host were next door. */
    void InjectRooms()
    {
        for (LobbyInfo &room : Rooms())
        {
            auto it = room.data.find("advert");
            if (it == room.data.end() || it->second.size() != c_AdvertBytes) continue;
            uint8 advert[c_AdvertBytes];
            memcpy(advert, it->second.data(), sizeof advert);
            uint32 address = StandIn(room.owner);
            memcpy(advert + c_AdvertAddress, &address, 4);   /* whatever the host claims to be */
            char *name = reinterpret_cast<char *>(advert + c_AdvertName);
            name[c_NameBytes - 1] = 0;
            if (Locked(room))   /* how rr95's race list knows a locked race */
            {
                std::string marked = std::string(name).substr(0, c_NameBytes - 1 - 5) + " (pw)";
                memset(name, 0, c_NameBytes);
                memcpy(name, marked.data(), marked.size());
            }
            Deliver(address, c_AdvertPort, c_AdvertPort, advert, sizeof advert);
        }
    }

    /* ---- the session's clockwork ---- */
    void EndSession()
    {
        LeaveRoom(Join::None);
        for (auto &e : g_Links) enet_peer_disconnect_now(e.first, 0);
        g_Links.clear();
        g_Known.clear();
        g_InLobby = false;
        if (g_OkpEnabled) OkpClose();
        g_IsOwner = false;
        g_JoinPassword.clear();
        g_JoinRoom = {};
        g_Lobby = {};
        g_LanRooms.clear();
        g_OkpSeen.clear();
        CloseLan();
        RelayStop();
        UpnpUnmapAsync();
        g_LastSocketMs = 0;
        if (g_Host) enet_host_flush(g_Host);
    }

    void Tick()
    {
        rrf_sim_ms = static_cast<uint32>(NowMs());
        ENetEvent event;
        while (enet_host_service(g_Host, &event, 0) > 0)
        {
            if (event.type == ENET_EVENT_TYPE_CONNECT) Connected(event.peer);
            else if (event.type == ENET_EVENT_TYPE_DISCONNECT) Disconnected(event.peer);
            else if (event.type == ENET_EVENT_TYPE_RECEIVE) { Hear(event.peer, event.packet); enet_packet_destroy(event.packet); }
        }
        PumpOkplay();   /* also withdraws a room after its session has ended */
        UpdateConnStatus(g_IsOwner ? nullptr : g_OwnerPeer);
        if (g_Mode < OKN_MODE_ONLINE) return;

        int64 now = NowMs();
        bool online = g_Mode == OKN_MODE_ONLINE;
        if (g_JoinPending && online && !g_OwnerPeer && !g_RelayTried && now - g_JoinStart >= (g_ForceRelay ? 0 : c_RelayAfterMs))
        {
            g_RelayTried = true;
            RelayStart(g_JoinRoom.room, 20000);
            ENetAddress address = RelayAddressFor(g_JoinRoom.owner);
            if (ENetPeer *peer = enet_host_connect(g_Host, &address, 2, c_Protocol)) g_Candidates.push_back(peer);
            Log("no direct answer yet: trying the relay too");
        }
        if (g_JoinPending && now - g_JoinStart > c_JoinMs) JoinFailed(OKN_UI_NO_ANSWER, "no answer");

        bool browsing = Browsing();
        if (!online)
        {
            if (g_InLobby || browsing) OpenLan(g_InLobby); else CloseLan();
            PumpLan();
        }
        if (browsing && now >= g_NextSearch)
        {
            g_NextSearch = now + 1500;
            if (online) OkpRequestList(); else LanSearch();
        }
        if (browsing && now >= g_NextInject) { g_NextInject = now + 500; InjectRooms(); }

        uint8 fixes[256];
        fixes[0] = static_cast<uint8>(Msg::Fixes);
        int length = g_Fixes ? rrf_ctrl_due(fixes + 1, sizeof fixes - 1) : 0;
        if (length > 0)
        {
            if (g_Join == Join::In) Send(g_OwnerPeer, c_Datagrams, fixes, static_cast<size_t>(length) + 1);
            for (auto &e : g_Links) if (e.second.in) Send(e.first, c_Datagrams, fixes, static_cast<size_t>(length) + 1);
        }
        enet_host_flush(g_Host);

        if (!g_Sockets.empty()) g_LastSocketMs = now;
        else if (g_LastSocketMs && now - g_LastSocketMs > c_IdleMs && !g_JoinPending && !(g_Join == Join::In && now - g_JoinStart < c_JoinMs))
        {
            Log("the game has left the network");
            EndSession();
        }
    }

    void Run()
    {
        while (true)
        {
            bool busy;
            {
                std::lock_guard<std::recursive_mutex> lock(g_NetMutex);
                Tick();
                busy = g_Mode >= OKN_MODE_ONLINE;
            }
            pollfd wait = { g_Host->socket, POLLIN, 0 };
            poll(&wait, busy ? 1 : 0, busy ? 5 : 200);
        }
    }

    bool Start()
    {
        if (g_Host) return true;
        if (enet_initialize()) return false;
        ENetAddress at;
        at.host = ENET_HOST_ANY;
        for (int i = 0; i < c_PortTries && !g_Host; i++)
        {
            at.port = static_cast<uint16>(c_PortBase + i);
            g_Host = enet_host_create(&at, c_Peers, 2, 0, 0);
        }
        at.port = 0;
        if (!g_Host) g_Host = enet_host_create(&at, c_Peers, 2, 0, 0);
        if (!g_Host) { Log("no UDP socket: online play is unavailable"); return false; }
        g_Port = g_Host->address.port;
        g_Host->intercept = Intercept;
        g_Host->maximumPacketSize = 4096;
        LoadOkplayConfig();
        std::thread(Run).detach();
        return true;
    }

    uint64 Me()
    {
        if (!g_MyId) g_MyId = (Random64() & 0x1fffffffffffffffull) | 1;
        return g_MyId;
    }

    Socket *Find(int fd)
    {
        auto it = g_Sockets.find(fd);
        return it == g_Sockets.end() ? nullptr : &it->second;
    }

    int Fail(int error) { errno = error; return -1; }
}

using namespace oknative;
#define LOCK std::lock_guard<std::recursive_mutex> lock(g_NetMutex)

extern "C" void okp_log(int, const char *format, ...)
{
    char line[512];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof line, format, args);
    va_end(args);
    Log("%s", line);
}

static std::string HookPost(const std::string &url, const std::string &body)
{
    size_t length = 0;
    char *reply = g_Hooks.http_post ? g_Hooks.http_post(url.c_str(), body.c_str(), &length) : nullptr;
    std::string out = reply ? std::string(reply, length) : std::string("0\n");
    free(reply);
    return out;
}

void okn_setup(const OknHooks *hooks) { LOCK; g_Hooks = *hooks; g_HttpPost = HookPost; }
void okn_set_server(const char *url) { LOCK; g_OkpUrl = url; }
void okn_test(bool relay_only) { LOCK; g_Offline = true; g_ForceRelay = relay_only; }

void okn_set_mode(int mode)
{
    LOCK;
    Me();
    if (g_Host) EndSession();
    g_Mode = mode;
    g_HostPassword.clear();
    g_Notices.clear();
    g_ServerFailures = 0;
    g_ServerTold = false;
    if (mode < OKN_MODE_ONLINE) return;
    if (!Start()) { g_Mode = OKN_MODE_ORIGINAL; return; }
    if (mode != OKN_MODE_ONLINE || g_Offline) return;
    g_HaveSrflx = false;   /* the phone may have changed networks since */
    g_StunTries = 0;
    if (!g_StunCount) OkpSubmit(OkpJob::ResolveStun, {});
}

uint32_t okn_my_address(void) { LOCK; return StandIn(Me()); }

void okn_host_password(const char *typed) { LOCK; g_HostPassword = typed ? typed : ""; }

bool okn_room(uint32_t address, bool *locked, int *players, int *most)
{
    LOCK;
    LobbyInfo room;
    if (!FindRoom(address, room)) return false;
    if (locked) *locked = Locked(room);
    if (players) *players = room.members;
    if (most) *most = room.limit;
    return true;
}

void okn_join(uint32_t address, const char *password)
{
    LOCK;
    LobbyInfo room;
    if (!password)
    {
        if (g_JoinRoom.owner && StandIn(g_JoinRoom.owner) == address) { LeaveRoom(Join::None); g_JoinRoom = {}; g_JoinPassword.clear(); }
        return;
    }
    if (FindRoom(address, room)) StartJoin(room, password);
}

int okn_join_status(uint32_t address)
{
    LOCK;
    if (!g_JoinRoom.owner || StandIn(g_JoinRoom.owner) != address) return -2;
    return g_Join == Join::In ? 1 : g_Join == Join::WrongPassword ? -1 : g_Join == Join::Failed || g_Join == Join::None ? -2 : 0;
}

int okn_ui_take(void)
{
    LOCK;
    if (g_Notices.empty()) return 0;
    int kind = g_Notices.front();
    g_Notices.pop_front();
    return kind;
}

bool okn_routing(void) { LOCK; return g_Mode >= OKN_MODE_ONLINE; }

int okn_socket(void)
{
    LOCK;
    int fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (fd >= 0) g_Sockets[fd] = {};
    return fd;
}

bool okn_owns(int fd) { LOCK; return Find(fd) != nullptr; }

int okn_bind(int fd, uint32_t address, uint16_t port)
{
    LOCK;
    Socket *s = Find(fd);
    if (!s) return Fail(EBADF);
    if (!port)
    {
        bool taken;
        do
        {
            port = g_NextPort++;
            if (g_NextPort >= 60000) g_NextPort = 30000;
            taken = false;
            for (auto &e : g_Sockets) taken |= e.second.port == port;
        } while (taken);
    }
    s->port = port;
    s->address = address;
    return 0;
}

int okn_connect(int fd, uint32_t address, uint16_t port)
{
    LOCK;
    Socket *s = Find(fd);
    if (!s) return Fail(EBADF);
    s->peer = address;
    s->peerPort = port;
    if (!s->port) okn_bind(fd, 0, 0);
    return 0;
}

int okn_sendto(int fd, const void *data, size_t length, uint32_t address, uint16_t port)
{
    LOCK;
    Socket *s = Find(fd);
    if (!s) return Fail(EBADF);
    if (length > c_MostDatagram) return Fail(EMSGSIZE);
    if (!s->port) okn_bind(fd, 0, 0);
    if (g_Mode < OKN_MODE_ONLINE) return static_cast<int>(length);   /* left over from an ended session */
    if (address == INADDR_BROADCAST) Broadcast(static_cast<const uint8 *>(data), length);
    else
    {
        Route(s->port, address, port, static_cast<const uint8 *>(data), length);
        if (g_Host) enet_host_flush(g_Host);
    }
    return static_cast<int>(length);
}

int okn_send(int fd, const void *data, size_t length)
{
    LOCK;
    Socket *s = Find(fd);
    if (!s) return Fail(EBADF);
    if (!s->peer) return Fail(ENOTCONN);
    return okn_sendto(fd, data, length, s->peer, s->peerPort);
}

int okn_recvfrom(int fd, void *data, size_t length, uint32_t *address, uint16_t *port)
{
    LOCK;
    Socket *s = Find(fd);
    if (!s) return Fail(EBADF);
    if (s->queue.empty()) return Fail(EAGAIN);
    Packet packet = std::move(s->queue.front());
    s->queue.pop_front();
    if (address) *address = packet.address;
    if (port) *port = packet.port;
    size_t n = std::min(length, packet.data.size());
    memcpy(data, packet.data.data(), n);
    return static_cast<int>(n);
}

int okn_available(int fd)
{
    LOCK;
    Socket *s = Find(fd);
    return s && !s->queue.empty() ? static_cast<int>(s->queue.front().data.size()) : 0;
}

int okn_getsockname(int fd, uint32_t *address, uint16_t *port)
{
    LOCK;
    Socket *s = Find(fd);
    if (!s) return Fail(EBADF);
    *address = s->address;
    *port = s->port;
    return 0;
}

int okn_close(int fd)
{
    LOCK;
    Socket *s = Find(fd);
    if (!s) return Fail(EBADF);
    bool advertised = s->port == c_AdvertPort && !s->peer;
    g_Sockets.erase(fd);
    if (advertised && g_IsOwner) g_InLobby = false;   /* the race starts: its room comes off the list */
    g_LastSocketMs = NowMs();
    return close(fd);
}

int okn_rr_fixes(void) { LOCK; rrf_sim_ms = static_cast<uint32>(NowMs()); g_Fixes = true; return okplay_rr_fixes(); }
void okn_rr_report(int rider, int32_t step, int32_t across, int32_t height, uint32_t now) { LOCK; okplay_rr_report(rider, step, across, height, now); }
uint32_t okn_rr_pre(int rider, uint32_t now) { LOCK; return okplay_rr_pre(rider, now); }
void okn_rr_post(int rider, int32_t *pose, uint32_t now, int ai) { LOCK; okplay_rr_post(rider, pose, now, ai); }
