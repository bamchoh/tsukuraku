#include "net_connect.hpp"
#ifdef _WIN32
#  include <winsock2.h>
#  include <ws2tcpip.h>
#else
#  include <cerrno>
#  include <fcntl.h>
#  include <sys/select.h>
#  include <sys/socket.h>
#endif

int socket_connect_within(std::intptr_t sock, const void* addr, int addrlen, unsigned timeout_ms, const std::function<bool()>& keep_going)
{
#ifdef _WIN32
    const SOCKET s = static_cast<SOCKET>(sock);
    u_long nb = 1;
    ioctlsocket(s, FIONBIO, &nb);
    const int rc = ::connect(s, static_cast<const sockaddr*>(addr), addrlen);
    int err = rc == 0 ? 0 : WSAGetLastError();
    const bool waiting = rc != 0 && (err == WSAEWOULDBLOCK || err == WSAEINPROGRESS);
    const int timed_out = WSAETIMEDOUT;
#else
    const int s = static_cast<int>(sock);
    const int fl = fcntl(s, F_GETFL, 0);
    fcntl(s, F_SETFL, fl | O_NONBLOCK);
    const int rc = ::connect(s, static_cast<const sockaddr*>(addr), static_cast<socklen_t>(addrlen));
    int err = rc == 0 ? 0 : errno;
    const bool waiting = rc != 0 && err == EINPROGRESS;
    const int timed_out = ETIMEDOUT;
#endif
    if(waiting) {
        err = timed_out;
        // (in slices of 50 ms when it can be stopped; else one wait)
        const unsigned slice = keep_going ? 50u : timeout_ms;
        for(unsigned waited = 0; waited < timeout_ms; waited += slice) {
            if(keep_going && !keep_going()) break;
            const unsigned ms = timeout_ms - waited < slice ? timeout_ms - waited : slice;
            fd_set wr, ex;
            FD_ZERO(&wr); FD_ZERO(&ex);
            FD_SET(s, &wr); FD_SET(s, &ex);
            timeval tv;
            tv.tv_sec = static_cast<long>(ms / 1000);
            tv.tv_usec = static_cast<long>((ms % 1000) * 1000);
            const int n = select(static_cast<int>(s) + 1, nullptr, &wr, &ex, &tv);
            if(n == 0) continue;
            if(n < 0) break;
            int so = 0;
#ifdef _WIN32
            int sl = sizeof so;
            getsockopt(s, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&so), &sl);
#else
            socklen_t sl = sizeof so;
            getsockopt(s, SOL_SOCKET, SO_ERROR, &so, &sl);
#endif
            err = so;
            break;
        }
    }
#ifdef _WIN32
    nb = 0;
    ioctlsocket(s, FIONBIO, &nb);
#else
    fcntl(s, F_SETFL, fl);
#endif
    return err;
}
