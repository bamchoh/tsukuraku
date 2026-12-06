#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest.h>
#include <cstdio>
#include <string>
#include <vector>
#include "lvgl_fixture.hpp"

#ifdef _WIN32
#include <windows.h>
#include <timeapi.h>
#else
#include <csignal>
#endif

// After every test: what it left set that belongs to no object (lvgl_fixture.cpp: globals_changed). The next test
// would start with it - and pass or fail for a reason that is not in it, depending on the order. It is put back, and
// the run fails with the name of the test that left it (a test with a Runtime is tidied by the Runtime).
namespace {
std::vector<std::string> s_left;
struct LeftBehind : doctest::IReporter {
    explicit LeftBehind(const doctest::ContextOptions& o) : opt(o) {}
    const doctest::ContextOptions& opt;
    const doctest::TestCaseData* now = nullptr;
    void test_case_start(const doctest::TestCaseData& tc) override { now = &tc; }
    void test_case_end(const doctest::CurrentTestCaseStats&) override
    {
        for(const std::string& what : hmltest::globals_changed())
            s_left.push_back(std::string(now ? now->m_file.c_str() : "?") + ": \"" + (now ? now->m_name : "?") + "\" leaves behind: " + what);
        hmltest::reset_globals();
    }
    void report_query(const doctest::QueryData&) override {}
    void test_run_start() override {}
    void test_run_end(const doctest::TestRunStats&) override
    {
        // (the order the tests ran in, to run the same again)
        if(opt.order_by == "rand") std::printf("[hml_tests] random order: --order-by=rand --rand-seed=%u\n", opt.rand_seed);
    }
    void test_case_reenter(const doctest::TestCaseData&) override {}
    void test_case_exception(const doctest::TestCaseException&) override {}
    void subcase_start(const doctest::SubcaseSignature&) override {}
    void subcase_end() override {}
    void log_assert(const doctest::AssertData&) override {}
    void log_message(const doctest::MessageData&) override {}
    void test_case_skipped(const doctest::TestCaseData&) override {}
};
} // namespace
REGISTER_LISTENER("left_behind", 1, LeftBehind);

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
    int result = context.run();
    for(const std::string& l : s_left) std::printf("[hml_tests] ERROR: %s\n", l.c_str());
    if(!s_left.empty() && result == 0) result = 1;
#ifdef _WIN32
    timeEndPeriod(1);
#endif
    return result;
}
