#pragma once
// The sockets of the operating system (issue #1005, stage 1). What differs between Windows (Winsock) and POSIX is here
// and in os/net_win.cpp / os/net_posix.cpp (CMake picks one): the type of a socket, starting Winsock, closing, the
// error numbers, non-blocking, the socket options the runtime sets, a connect with a time limit.
//
// This header does not include the system's socket headers. A file that calls ::send / ::recv / ::select or uses
// sockaddr includes os/net_sys.hpp, which includes them (and this header).
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace hml::os {

#ifdef _WIN32
using socket_t = std::uintptr_t;                              // SOCKET (UINT_PTR)
inline constexpr socket_t invalid_socket = ~socket_t(0);      // INVALID_SOCKET
#else
using socket_t = int;                                         // a file descriptor
inline constexpr socket_t invalid_socket = -1;
#endif

// Starts the sockets of the OS (WSAStartup on Windows, once; nothing elsewhere). Thread-safe; false when it failed (it
// is tried again at the next call).
bool net_start();

void socket_close(socket_t s);
void socket_shutdown(socket_t s);                             // both directions: a send or recv that waits returns
int last_error();                                             // WSAGetLastError() / errno

// The errors the callers tell apart (WSAE... on Windows, E... elsewhere).
extern const int err_conn_refused;
extern const int err_host_unreach;
extern const int err_net_unreach;
extern const int err_timed_out;
extern const int err_udp_refused;   // a recv on a "connected" UDP socket after the peer's ICMP "port unreachable"
                                    // (WSAECONNRESET on Windows, ECONNREFUSED elsewhere)

// How long a TCP connect needs at least to tell "refused" from "no answer": Windows says "refused" only after about
// 2 s - it tries the SYN again after the RST.
extern const unsigned min_connect_ms;

bool set_nonblocking(socket_t s, bool on);
void set_recv_timeout(socket_t s, unsigned ms);               // SO_RCVTIMEO
void set_send_timeout(socket_t s, unsigned ms);               // SO_SNDTIMEO
void set_nodelay(socket_t s);                                 // TCP_NODELAY
// SO_KEEPALIVE, with the idle time, the interval and the count of the probes where the system has them
void set_keepalive(socket_t s, int idle_s, int interval_s, int count);
// Before the bind of a listening socket. Windows: SO_EXCLUSIVEADDRUSE (without it a bind to every address works on a
// port another program holds on one address - 127.0.0.1 - and connections to that address go to the other program,
// #733). Elsewhere: SO_REUSEADDR (a port in TIME_WAIT can be listened on again at once).
void set_listen_options(socket_t s);

// select() for reading: > 0 readable, 0 not within ms, < 0 an error.
int wait_readable(socket_t s, int ms);

// Connects s to addr, waiting at most timeout_ms (#741: a blocking connect to an address where nothing answers waits
// ~21 s on Windows and minutes on Linux: a driver could not be stopped meanwhile). keep_going, if given, is asked every
// 50 ms and ends the wait when it says no. The socket is blocking again afterwards.
// Returns 0 when connected, else the error of the OS (err_conn_refused ...; err_timed_out when the time ran out or
// keep_going said no).
int socket_connect_within(socket_t s, const void* addr, int addrlen, unsigned timeout_ms, const std::function<bool()>& keep_going = {});

// Whether a TCP port is free on IPv4: not held by another server, nor by a client that got it as its own port. Windows
// asks with SO_EXCLUSIVEADDRUSE (SO_REUSEADDR would take a port over from its holder); elsewhere it binds as
// open62541 does (SO_REUSEADDR, through mbedTLS). True also when it cannot ask.
bool tcp_port_free_v4(std::uint16_t port);

// The name of this host ("" when not known). Does not start the sockets (Windows: call net_start() first).
std::string host_name();

// The IPv4 addresses of this device but loopback. Windows: "192.168.0.8" (those of the host name); elsewhere
// "192.168.0.8 (eth0)" (each interface). Starts the sockets.
std::vector<std::string> local_ipv4_addresses();

} // namespace hml::os
