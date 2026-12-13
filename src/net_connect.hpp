#pragma once
// connect() with a time limit, shared by the Modbus / SLMP / FINS ... links, MQTT and deploy (#741: there were three
// hand-written copies). A blocking connect to an address where nothing answers waits ~21 s on Windows and minutes on
// Linux: a driver could not be stopped meanwhile.
#include <cstdint>
#include <functional>

// Connects the socket `sock` (a SOCKET on Windows, an fd elsewhere) to addr, waiting at most timeout_ms; keep_going, if
// given, is asked every 50 ms and ends the wait when it says no. The socket is blocking again afterwards.
// Returns 0 when connected, else the error of the OS (ECONNREFUSED / WSAECONNREFUSED ...; ETIMEDOUT / WSAETIMEDOUT when
// the time ran out or keep_going said no).
int socket_connect_within(std::intptr_t sock, const void* addr, int addrlen, unsigned timeout_ms,
                          const std::function<bool()>& keep_going = {});
