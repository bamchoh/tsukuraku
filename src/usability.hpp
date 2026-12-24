// Usability check (#368; hml_runtime --check --usability): where a screen is hard to press or to read, on the screens
// as the runtime builds and lays them out, with the fonts it draws them in, in every language of the project.
// Design: docs/superpowers/specs/2026-12-13-usability-check-design.md. Six rules:
//   small    a pressable widget smaller than a finger (by its kind: with a text, a symbol only, a switch's short side)
//   close    two pressable widgets closer than gap_mm
//   danger   a widget that stops, resets, deletes (its own "danger", exit / restart, a word with a writing action)
//            closer than danger_mm to another pressable one, without a guard (a confirm popup, a long press)
//   colour   a widget whose colour follows a tag while nothing near it shows that tag otherwise
//   contrast a text against what is behind it, under 4.5 : 1 (3 : 1 from 24 px)
//   text     a font under font_mm; a text that does not fit its widget in a language
// and one line on numbers without min / max that a larger value would cut.
// The limits are millimetres, turned into px by display.dpi (130: the issue's 48 x 80 px). Advice only: nothing fails.
#pragma once
#include "jsonutil.hpp"
#include <lvgl.h>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace hml {

constexpr double kFingerMm = 9.4;         // what a finger needs to press: 48 px at 130 dpi (the runtime takes a thin slider this wide)

struct UsabilityLimits {
    double dpi = 130;
    bool   dpi_set = false;               // display.dpi is in the project (else 130 is assumed - said once)
    double touch_mm = kFingerMm, touch_text_mm = 15.6, gap_mm = 1.5, danger_mm = 4.7, font_mm = 2.7, contrast = 4.5;
    bool   gloves = false;
    std::set<std::string> skip;           // rules not looked at in this project
    int    px(double mm) const;
    static UsabilityLimits from(const json& project);
    std::string text() const;             // "dpi 130 (assumed): press 48 x 80 px (9.4 x 15.6 mm) ..."
};

struct UsabilityFinding {
    std::string screen, file, path, tmpl, widget, kind;    // tmpl: the template's name when the widget comes from it
    std::string rule, lang, text;
    lv_area_t   box{};                    // on the display, after layout
    bool        has_other = false;
    std::string other_path, other_widget, other_tmpl;
    lv_area_t   other_box{};
    bool        checked = true;           // false: "not checked" (a picture or a gradient behind a text)
    bool        danger = false;           // a finding of the rule "danger" (listed first)
};

class UsabilityPass {
public:
    explicit UsabilityPass(UsabilityLimits limits) : lim_(std::move(limits)) {}
    // From now on the widgets built are remembered (call before the screens are first shown).
    static void start();
    static void stop();
    // The screen (or popup) of this name is shown now: look at it. lang: the language shown ("" = the project's
    // first); texts_only: only the rule "text" (another language).
    void look(const std::string& screen, const std::string& file, const std::string& lang, bool texts_only);
    // Findings, dangerous ones first, then by screen and place; one widget's together.
    std::vector<UsabilityFinding> findings() const;
    const UsabilityLimits& limits() const { return lim_; }
    // Number tags without min / max that a text shows -> the first of 9, 99 .. 999999 that would be cut there. Not
    // findings (nobody said that the tag gets that high): one line under them. A tag that fits at 999999 is not in it.
    const std::map<std::string, double>& unbounded() const { return unbounded_; }

private:
    UsabilityLimits lim_;
    std::vector<UsabilityFinding> found_;
    std::map<std::string, double> unbounded_;
    std::set<std::string> said_;          // screen + path + rule (+ lang): said once
    void add(UsabilityFinding f, const std::string& key);
};

// Lines for --check (text) and objects for --check --json.
std::vector<std::string> usability_lines(const UsabilityPass& pass);
json usability_json(const UsabilityPass& pass);

} // namespace hml
