// Retained tags (#794): a tag of the HMI marked "retain": true keeps its value over a restart and a power cut - a
// setpoint typed on the screen, a counter the HMI keeps, the product chosen last. The values are in
// <project>/logs/retain.json (logs/ is the device's own: a deploy, a transfer and a project file leave it as it is),
// written as a whole file that is either the old or the new one (write_file_atomic), at most every kRetainSaveMs while
// they change and once more when the project is closed. A tag of a device (a PLC's map, an MQTT subscribe) is not kept:
// the device holds it (--check says so).
#pragma once

#include <cstdint>
#include <map>
#include <string>

#include "jsonutil.hpp"
#include "tag.hpp"

namespace hml {

constexpr uint32_t kRetainSaveMs = 5000;   // (the same as a log's commit_s: what a power cut may lose)

class Retain {
public:
    // Project::load, before the tags are made: the values of the file (if any); then mark() for each tag marked "retain".
    void load(const std::string& file);
    void mark(const std::string& name) { names_[name] = true; }
    // The value to start a tag with: the one kept for it when the tag is retained and the file has one of its type
    // (a tag whose type changed starts from "init"). False: start from "init".
    bool initial(const std::string& name, TagType type, Value& v) const;
    // Saving is started only by a runtime that runs (main): --check and --test read the file, never write it.
    void start() { saving_ = true; }
    void stop() { saving_ = false; }
    // From the UI loop: write the file when a retained value changed and the last write is kRetainSaveMs ago.
    void poll(uint32_t now_ms);
    // Write now if anything changed (Project::unload: a quit, a reload, another project).
    void save_now();
    void clear();
    bool retained(const std::string& name) const { return names_.count(name) != 0; }
    const std::string& file() const { return file_; }

private:
    std::string snapshot() const;          // the file's text for the values the tags hold now
    std::string file_;
    std::map<std::string, bool> names_;    // (ordered: the same text for the same values)
    std::map<std::string, std::pair<std::string, std::string>> kept_;   // name -> (type, value text) read from the file
    std::string written_;                  // what the file holds (as written or read)
    uint32_t last_save_ms_ = 0;
    bool saving_ = false;
    bool warned_ = false;
};

Retain& retain();

} // namespace hml
