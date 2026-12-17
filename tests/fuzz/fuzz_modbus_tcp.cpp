// Fuzz target (#798): what a Modbus TCP device answers, taken by the driver itself - its thread, its rounds of reading,
// its writes, the transaction ids, a late answer to a request that timed out, a gateway's unit that does not answer.
// The connection is a stream of the input's bytes (modbus_link.hpp set_tcp_stream_maker): the bytes after the first are
// what the device sends, in the order the driver reads them. The first byte: bit k (k = request number % 8) set - no
// answer comes to that request (its timeout runs out; the bytes meant for it come after the next request: a late answer).
// The input used up, or the connection given up by the driver (a broken answer): the driver is stopped.
#include "fuzz_input.hpp"
#include "driver.hpp"
#include "modbus_link.hpp"
#include "network_writes.hpp"
#include "tag.hpp"
#include "util.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace {

struct Wire {
    std::mutex m;
    const uint8_t* bytes = nullptr;
    int  len = 0, at = 0;
    uint8_t silent_bits = 0;
    int  requests = 0;
    bool silent = false;               // the request on the wire gets no answer
    std::atomic<bool> used_up{ false };
};

class FuzzStream final : public hml::ModbusStream {
public:
    explicit FuzzStream(std::shared_ptr<Wire> w) : w_(std::move(w)) {}
    bool open() override { open_ = !w_->used_up; return open_; }
    // (a connection the driver gives up ends the input: the next would come after its wait to reconnect, 100 ms and more)
    void close() override { open_ = false; w_->used_up = true; }
    bool is_open() const override { return open_; }
    int  read(uint8_t* buf, int max, uint32_t timeout_ms) override
    {
        {
            std::lock_guard<std::mutex> l(w_->m);
            if(!w_->silent) {
                if(w_->at >= w_->len) { w_->used_up = true; return -1; }
                const int n = std::min(max, w_->len - w_->at);
                std::memcpy(buf, w_->bytes + w_->at, static_cast<size_t>(n));
                w_->at += n;
                return n;
            }
        }
        hml::sleep_ms(std::min<uint32_t>(timeout_ms, 2));      // (nothing comes: the driver's timeout runs out)
        return 0;
    }
    bool write(const uint8_t*, int) override
    {
        std::lock_guard<std::mutex> l(w_->m);
        w_->silent = (w_->silent_bits >> (w_->requests % 8)) & 1;
        w_->requests++;
        return !w_->used_up;
    }
    void discard_input() override {}
    std::string describe() const override { return "fuzz"; }

private:
    std::shared_ptr<Wire> w_;
    bool open_ = false;
};

void tag(const char* name, hml::TagType type)
{
    if(hml::tags().find(name)) return;
    hml::Value v = hml::Value::number(0, type);
    hml::tags().create(name, type, &v, false, 0, 0);
}

} // namespace

HML_FUZZ_TARGET(modbus_tcp)
{
    using hml::TagType;
#ifdef HML_LIBFUZZER
    static bool quiet = (hml::set_log_quiet(true), true);
    (void)quiet;
#endif
    hml::fuzz::Input in(data, size);
    auto wire = std::make_shared<Wire>();
    wire->bytes = in.bytes();
    wire->len = in.len();
    wire->silent_bits = in.choice();
    hml::set_tcp_stream_maker([wire](const std::string&, uint16_t) { return std::make_unique<FuzzStream>(wire); });

    // every kind of row: 16 / 32 bits, signed, scaled, float with its words swapped, coil, discrete, input, a second unit
    // (a gateway: units of their own)
    tag("mb_h16", TagType::Int); tag("mb_s16", TagType::Float); tag("mb_u32", TagType::Int); tag("mb_f", TagType::Float);
    tag("mb_c", TagType::Bool); tag("mb_di", TagType::Bool); tag("mb_ir", TagType::Int); tag("mb_u2", TagType::Int);
    const hml::json drivers = hml::json::parse(R"([ { "type": "modbus_tcp", "host": "fuzz", "poll_ms": 10, "timeout_ms": 20,
        "reconnect_ms": 100, "map": [
        { "tag": "mb_h16", "area": "holding", "addr": 0 },
        { "tag": "mb_s16", "area": "holding", "addr": 1, "dtype": "s16", "scale": 0.1, "offset": -5 },
        { "tag": "mb_u32", "area": "holding", "addr": 2, "dtype": "u32" },
        { "tag": "mb_f",   "area": "holding", "addr": 4, "dtype": "float", "swap_words": true },
        { "tag": "mb_c",   "area": "coil",    "addr": 3 },
        { "tag": "mb_di",  "area": "discrete", "addr": 0 },
        { "tag": "mb_ir",  "area": "input",   "addr": 7, "dtype": "s32" },
        { "tag": "mb_u2",  "area": "holding", "addr": 0, "unit_id": 2 } ] } ])");
    {
        hml::DriverRegistry reg;
        reg.register_builtins();
        reg.load(&drivers);
        // until the input is used up (or 2 s): the tag store's pass of the main loop, and once the driver takes writes,
        // a write of a register, a float and a coil
        bool wrote = false;
        const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        while(!wire->used_up && std::chrono::steady_clock::now() < end) {
            hml::network_writes().run();
            hml::tags().dispatch(false);
            if(!wrote && !reg.all().empty() && reg.all().front()->takes_writes()) {
                wrote = true;
                hml::tags().find("mb_h16")->set_number(1234, nullptr);
                hml::tags().find("mb_f")->set_number(1.5, nullptr);
                hml::tags().find("mb_c")->set_number(1, nullptr);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        reg.stop_all();
    }
    hml::tags().dispatch(false);
    hml::set_tcp_stream_maker(nullptr);
    return 0;
}
