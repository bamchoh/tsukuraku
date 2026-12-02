// IC card readers through PC/SC (Sony PaSoRi RC-S380 and the like, ACS ACR122U ...): the number of a card put on the reader
// (FeliCa IDm, MIFARE / ISO 14443 UID - PC/SC "Get Data", FF CA 00 00 00) goes to the scanner like a code a reader typed:
// a user's card logs in, another number is an ordinary scan (scanner.hpp).
//
//   "scanner": { "pcsc": true }
//
// Windows: winscard (part of Windows). Linux: pcsc-lite, loaded when it starts (sudo apt install pcscd libpcsclite1) - the
// runtime is built without it. Every reader is watched; a reader plugged in later is found. A card is read once each time it
// is put on the reader.
#pragma once

#include <atomic>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

namespace hml {

// The number in the answer to "Get Data" (the UID, then 90 00): upper-case hex; "" when the answer is no number.
std::string pcsc_uid_hex(const uint8_t* resp, size_t len);

class PcscReader {
public:
    ~PcscReader() { stop(); }
    void start();                          // the thread that watches the readers
    void stop();
    bool running() const { return thread_.joinable(); }

private:
    void run();
    std::thread       thread_;
    std::atomic<bool> stop_{ false };
    std::atomic<intptr_t> ctx_{ 0 };       // (to cancel a wait from stop())
};

PcscReader& pcsc_reader();

} // namespace hml
