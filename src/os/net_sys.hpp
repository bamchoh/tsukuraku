#pragma once
// The system's socket headers, for the files that call ::socket / ::send / ::recv / ::select and use sockaddr
// (os/net.hpp is the rest). Include it before <windows.h>.
#ifdef _WIN32
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <winsock2.h>
#  include <ws2tcpip.h>
#else
#  include <arpa/inet.h>
#  include <cerrno>
#  include <netdb.h>
#  include <netinet/in.h>
#  include <netinet/tcp.h>
#  include <sys/select.h>
#  include <sys/socket.h>
#  include <unistd.h>
#endif

#include "os/net.hpp"
