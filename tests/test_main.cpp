#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest.h>

#ifdef _WIN32
#include <windows.h>
#include <timeapi.h>
#else
#include <csignal>
#endif

int main(int argc, char** argv)
{
#ifdef _WIN32
    // Windows sleeps in steps of 15.6 ms by default: every sleep_ms(5) of a driver or of wait_for()
    // took 15.6 ms, and the tests that talk to a fake PLC hundreds of times took most of the run.
    // 1 ms steps for the tests only (the runtime keeps the default).
    timeBeginPeriod(1);
#else
    // as the runtime does (main.cpp): writing to a socket the other end has closed is an error to
    // handle, not the end of the program. The fake PLCs and the drivers both write to such sockets.
    std::signal(SIGPIPE, SIG_IGN);
#endif
    doctest::Context context;
    context.applyCommandLine(argc, argv);
    const int result = context.run();
#ifdef _WIN32
    timeEndPeriod(1);
#endif
    return result;
}
