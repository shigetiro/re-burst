// pre:burst's network: the game's own network calls, compiled as the game's units are with the port's overrides, on
// sonarlib's kits/avetcp and core's network, on the loopback, against a server in the test. The game starts its stack
// and sets up its interface by DHCP (init_network_and_connect), looks a name up and reads a numeric one
// (TSocket::resolve_domain), opens a TCP connection to the server, sends to it plain and under its cipher and receives
// from it (TTcpSocket), sends a datagram to a peer and receives its answer (TUdpSocket), and stops (cleanup). The rest
// of the game is net_rest_of_game.cpp. The test's own sonarlib calls only set up what a port's entry would, and play
// the server.
#include "types.h"
#include "avetcp/NetApi.h"
#include "pso/network/NetworkConnect.h"
#include "pso/network/PSOV3Encryption.h"
#include "pso/network/PSOV3EncryptionTCP.h"
#include "pso/network/TTcpSocket.h"
#include "pso/network/TUdpSocket.h"
#include "ginja/AllocatorCallbacks.h"
#include "pso/system/task/TMainTask.h"

#include <sonar/endian.h>
#include <sonar/kit/avetcp/avetcp.h>
#include <sonar/net.h>
#include <sonar/os.h>
#include <sonar/settings.h>
#include <sonar/sonar.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// NetworkConnect.cpp's state, which no header of the decompilation declares.
extern NetworkConfig network_config;
extern s32 connect_pending_flags;

namespace {

int failures = 0;

void check(bool ok, const char* what, int line) {
    if (!ok) {
        ++failures;
        std::printf("net_calls.cpp:%d: %s\n", line, what);
    }
}
#define CHECK(x) check((x), #x, __LINE__)

void pause() { sl_os_thread_sleep(sl_os_ns_to_ticks(1'000'000)); }

// The system heap, on the host's: what init_system_heap_and_global_allocator installs on the console's.
void* heap_allocate(u32 size) { return std::malloc(size); }
void heap_release(void* p) { std::free(p); }
void* heap_allocate_zeroed(s32 count, s32 size) { return std::calloc(count, size); }
void* heap_reallocate(void* p, u32 size) { return std::realloc(p, size); }
const AllocatorCallbacks host_heap = {heap_allocate, heap_release, heap_allocate_zeroed, heap_reallocate};

int callbacks = 0;
void on_packet(TSocket*) { callbacks++; }

// The bytes the console's TCP cipher puts on the wire for `plain`: each 32-bit word read little-endian, as the
// console's byte swap reads it, XORed with the next word of PSOV3Encryption's stream, written back the same way.
void console_cipher(u32 seed, const u8* plain, u8* wire, int size) {
    PSOV3Encryption stream;
    stream.init(seed);
    for (int i = 0; i < size; i += 4)
        sl_store_le32(wire + i, sl_load_le32(plain + i) ^ stream.next());
}

// Polls `socket` for a TCP connection, a few seconds at most.
sl_net_socket accept_one(sl_net_socket listener) {
    sl_net_socket out{};
    for (int i = 0; i < 3000 && out.id == 0; i++) {
        CHECK(sl_net_tcp_accept(listener, &out, nullptr) == SL_OK);
        if (out.id == 0)
            pause();
    }
    return out;
}

// Reads `size` bytes from a TCP socket, a few seconds at most.
size_t receive_all(sl_net_socket socket, u8* buffer, size_t size) {
    size_t have = 0;
    for (int i = 0; i < 3000 && have < size; i++) {
        size_t got = 0;
        CHECK(sl_net_receive(socket, buffer + have, size - have, &got) == SL_OK);
        have += got;
        if (got == 0)
            pause();
    }
    return have;
}

// Waits for the stack's thread to give the socket a packet, a few seconds at most.
s16 wait_for_packet(TSocket* socket) {
    for (int i = 0; i < 3000; i++) {
        const s16 size = *reinterpret_cast<volatile s16*>(&socket->m_size);
        if (size != 0)
            return size;
        pause();
    }
    return 0;
}

// The game's set-up, as its lobby connects (TLobby): a broadband adapter set up by DHCP.
void connect() {
    net_session_mode = NET_SESSION_BROADBAND;
    network_config.valid = 1;
    CHECK(init_network_and_connect() == 0);
    CHECK(lobby_if_config.family == 4);
    s32 local = 0;
    get_local_ip_address(&local);
    sl_net_addr host{};
    CHECK(sl_net_local_address(SL_NET_IPV4, &host) == SL_OK);
    CHECK(std::memcmp(&local, host.bytes, 4) == 0);
}

void names() {
    TTcpSocket socket(nullptr);
    CHECK(socket.resolve_domain("preburst-test.invalid") == 0);
    CHECK(socket.m_dst_addr.addr_bytes[0] == 10 && socket.m_dst_addr.addr_bytes[1] == 1 &&
          socket.m_dst_addr.addr_bytes[2] == 2 && socket.m_dst_addr.addr_bytes[3] == 3);
    CHECK(socket.resolve_domain("127.0.0.1") == 0);
    CHECK(socket.m_dst_addr.addr_bytes[0] == 127 && socket.m_dst_addr.addr_bytes[1] == 0 &&
          socket.m_dst_addr.addr_bytes[2] == 0 && socket.m_dst_addr.addr_bytes[3] == 1);
}

void tcp() {
    sl_net_listen_desc desc{};
    CHECK(sl_net_addr_parse("127.0.0.1", 0, &desc.local) == SL_OK);
    sl_net_socket listener{};
    CHECK(sl_net_tcp_listen(&desc, &listener) == SL_OK);
    sl_net_status status{};
    CHECK(sl_net_get_status(listener, &status) == SL_OK);

    TTcpSocket* socket = new TTcpSocket(nullptr);
    socket->m_callback = on_packet;
    CHECK(socket->resolve_domain("127.0.0.1") == 0);
    socket->set_port(static_cast<short>(status.local.port));
    const int fd = socket->open();
    CHECK(fd >= 0);
    const sl_net_socket server = accept_one(listener);
    CHECK(server.id != 0);
    if (fd < 0 || server.id == 0) {
        sl_net_close(listener, 0);
        delete socket;
        return;
    }
    CHECK(tcp_socket_table[fd] == socket);

    // Plain: the server gets the game's bytes.
    u8 hello[8] = {'P', 'R', 'E', ' ', 'T', 'C', 'P', '!'};
    CHECK(socket->send(hello, sizeof(hello)) == 0);
    u8 got[64] = {};
    CHECK(receive_all(server, got, sizeof(hello)) == sizeof(hello));
    CHECK(std::memcmp(got, "PRE TCP!", 8) == 0);

    // Under the cipher: the console's wire bytes.
    const u32 seed = 0x12345678;
    socket->m_send_crypt.reset(seed);
    socket->m_is_encrypted = 1;
    u8 secret[16];
    for (int i = 0; i < 16; i++)
        secret[i] = static_cast<u8>(i * 17 + 3);
    u8 wire[16];
    console_cipher(seed, secret, wire, 16);
    CHECK(socket->send(secret, sizeof(secret)) == 0);
    CHECK(std::memcmp(secret, wire, 16) == 0);
    CHECK(receive_all(server, got, 16) == 16);
    CHECK(std::memcmp(got, wire, 16) == 0);
    socket->m_is_encrypted = 0;

    // The server's answer, into the game's packet buffer through its receive.
    const char answer[] = "from the server";
    size_t sent = 0;
    CHECK(sl_net_send(server, answer, sizeof(answer), &sent) == SL_OK && sent == sizeof(answer));
    callbacks = 0;
    socket->recv();
    CHECK(wait_for_packet(socket) == sizeof(answer));
    CHECK(std::memcmp(socket->m_packet_buffer, answer, sizeof(answer)) == 0);
    CHECK(callbacks == 1);

    socket->close();
    CHECK(socket->m_sock_fd == -1 && tcp_socket_table[fd] == nullptr);
    delete socket;
    sl_net_close(server, 0);
    sl_net_close(listener, 0);
}

void udp() {
    sl_net_udp_desc desc{};
    CHECK(sl_net_addr_parse("127.0.0.1", 0, &desc.local) == SL_OK);
    sl_net_socket peer{};
    CHECK(sl_net_udp_open(&desc, &peer) == SL_OK);
    sl_net_status status{};
    CHECK(sl_net_get_status(peer, &status) == SL_OK);

    // The game keeps a UDP port as the console's swap of the number (TLobby sets m_dst_port, TUdpSocket swaps it).
    TUdpSocket* socket = new TUdpSocket(nullptr);
    socket->m_callback = on_packet;
    CHECK(socket->resolve_domain("127.0.0.1") == 0);
    socket->m_dst_port = sl_bswap16(status.local.port);
    socket->m_src_port = 0;
    const int fd = socket->open();
    CHECK(fd >= 0x400);
    if (fd < 0x400) {
        delete socket;
        sl_net_close(peer, 0);
        return;
    }
    CHECK(udp_socket_slots[fd - 0x400] == socket);

    u8 ping[12] = {'O', 'S', 'P', ' ', 'U', 'D', 'P', ' ', 'p', 'i', 'n', 'g'};
    CHECK(socket->send(ping, sizeof(ping)) == 0);
    u8 got[64] = {};
    size_t size = 0;
    sl_net_addr from{};
    for (int i = 0; i < 3000 && size == 0; i++) {
        CHECK(sl_net_receive_from(peer, got, sizeof(got), &size, &from) == SL_OK);
        if (size == 0)
            pause();
    }
    CHECK(size == sizeof(ping));
    CHECK(std::memcmp(got, ping, sizeof(ping)) == 0);

    const char pong[] = "pre:burst UDP pong";
    callbacks = 0;
    CHECK(sl_net_send_to(peer, &from, pong, sizeof(pong)) == SL_OK);
    CHECK(wait_for_packet(socket) == sizeof(pong));
    CHECK(std::memcmp(socket->m_packet_buffer, pong, sizeof(pong)) == 0);
    CHECK(callbacks == 1);

    socket->close();
    CHECK(udp_socket_slots[fd - 0x400] == nullptr);
    delete socket;
    sl_net_close(peer, 0);
}

} // namespace

int main() {
    sl_init_desc init{};
    init.app_name = "preburst-net";
    init.log_level = SL_LOG_ERROR;
    init.flags = SL_INIT_NO_LOG_FILE;
    CHECK(sl_init(&init) == SL_OK);
    sl_os_desc os{};
    CHECK(sl_os_start(&os) == SL_OK);
    sl_os_thread_desc main_thread{};
    main_thread.name = "preburst-main";
    sl_os_thread self{};
    CHECK(sl_os_thread_attach(&main_thread, &self) == SL_OK);

    CHECK(sl_avetcp_init(nullptr) == SL_OK);
    CHECK(sl_net_settings_bind() == SL_OK);
    CHECK(sl_settings_set_string(sl_settings_find("sonar.net.hosts"), "preburst-test.invalid=10.1.2.3") == SL_OK);

    // The game's heaps and task tree, as its boot makes them.
    global_allocator = &host_heap;
    main_task.init_main_task();

    // The kit's link is the host's having an address of its own; a host with none has no network to test.
    sl_net_addr host{};
    const bool online = sl_net_local_address(SL_NET_IPV4, &host) == SL_OK;
    if (!online)
        std::printf("preburst_net: the host has no IPv4 address of its own, skipped\n");
    if (online && failures == 0) {
        connect();
        if (failures == 0) {
            names();
            tcp();
            udp();
        }
        cleanup();
        CHECK((connect_pending_flags & 8) == 0);
    }

    sl_avetcp_shutdown();
    sl_os_thread_exit(nullptr);
    sl_os_stop();
    sl_shutdown();
    if (failures != 0)
        std::printf("preburst_net: %d failed\n", failures);
    if (!online && failures == 0)
        return 77;
    return failures == 0 ? 0 : 1;
}
