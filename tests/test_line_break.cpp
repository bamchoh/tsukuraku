// Line breaking of Japanese and Chinese (cmake/lvgl_kinsoku.cmake): LVGL breaks a line before any CJK character; a
// closing mark ("。", "、", "」") must not start a line and an opening one ("「") must not end one (review 3 U14).
#include <doctest.h>
#include "lvgl.h"
#include "src/misc/lv_text_private.h"

#include <cstring>
#include <string>
#include <vector>

namespace {

// a font where every character is 10 px wide: where a line breaks depends on the rules alone
bool ten_px(const lv_font_t*, lv_font_glyph_dsc_t* dsc, uint32_t letter, uint32_t)
{
    if(letter == '\n' || letter == '\r') return false;
    dsc->adv_w = 10;
    dsc->box_w = 10;
    dsc->box_h = 10;
    return true;
}

std::vector<std::string> lines(const std::string& text, int32_t width)
{
    lv_font_t font;
    std::memset(&font, 0, sizeof font);
    font.get_glyph_dsc = &ten_px;
    font.line_height = 10;
    std::vector<std::string> out;
    uint32_t pos = 0;
    while(pos < text.size()) {
        lv_text_attributes_t a;
        lv_text_attributes_init(&a);
        a.max_width = width;
        const uint32_t n = lv_text_get_next_line(text.c_str() + pos, static_cast<uint32_t>(text.size() - pos), &font, nullptr, &a);
        if(n == 0) break;
        out.push_back(text.substr(pos, n));
        pos += n;
    }
    return out;
}

bool starts_with(const std::string& s, const char* p) { return s.compare(0, std::strlen(p), p) == 0; }
bool ends_with(const std::string& s, const char* p) { return s.size() >= std::strlen(p) && s.compare(s.size() - std::strlen(p), std::string::npos, p) == 0; }

} // namespace

TEST_SUITE("usability") {

TEST_CASE("line breaking: no \"。\" or \"、\" at the start of a line, no \"「\" at its end (Japanese, Chinese)")
{
    // バルブ V-3 を閉じます。次に、「ポンプ」の電源を切ってください。冷却水（入口）を確認します、終わり。
    const std::string text =
        "\xE3\x83\x90\xE3\x83\xAB\xE3\x83\x96 V-3 \xE3\x82\x92\xE9\x96\x89\xE3\x81\x98\xE3\x81\xBE\xE3\x81\x99\xE3\x80\x82"
        "\xE6\xAC\xA1\xE3\x81\xAB\xE3\x80\x81\xE3\x80\x8C\xE3\x83\x9D\xE3\x83\xB3\xE3\x83\x97\xE3\x80\x8D\xE3\x81\xAE"
        "\xE9\x9B\xBB\xE6\xBA\x90\xE3\x82\x92\xE5\x88\x87\xE3\x81\xA3\xE3\x81\xA6\xE3\x81\x8F\xE3\x81\xA0\xE3\x81\x95"
        "\xE3\x81\x84\xE3\x80\x82\xE5\x86\xB7\xE5\x8D\xB4\xE6\xB0\xB4\xEF\xBC\x88\xE5\x85\xA5\xE5\x8F\xA3\xEF\xBC\x89"
        "\xE3\x82\x92\xE7\xA2\xBA\xE8\xAA\x8D\xE3\x81\x97\xE3\x81\xBE\xE3\x81\x99\xE3\x80\x81\xE7\xB5\x82\xE3\x82\x8F"
        "\xE3\x82\x8A\xE3\x80\x82";
    const char* no_start[] = { "\xE3\x80\x82", "\xE3\x80\x81", "\xE3\x80\x8D", "\xEF\xBC\x89", "\xE3\x81\xA3" };   // 。、」）っ
    const char* no_end[] = { "\xE3\x80\x8C", "\xEF\xBC\x88" };                                               // 「（
    int broken = 0;
    for(int32_t width = 30; width <= 160; width += 10) {
        const std::vector<std::string> ls = lines(text, width);
        std::string joined;
        for(size_t i = 0; i < ls.size(); i++) {
            joined += ls[i];
            CAPTURE(width);
            CAPTURE(ls[i]);
            if(i > 0) for(const char* p : no_start) CHECK_FALSE(starts_with(ls[i], p));
            if(i + 1 < ls.size()) for(const char* p : no_end) CHECK_FALSE(ends_with(ls[i], p));
        }
        CHECK(joined == text);                                         // nothing lost, nothing doubled
        broken += static_cast<int>(ls.size()) - 1;
    }
    CHECK(broken > 20);                                                // (it was broken into lines at all)
    // a mark that would just fit at the end of the line goes down with the character before it
    const std::vector<std::string> ls = lines("\xE3\x81\x82\xE3\x81\x84\xE3\x81\x86\xE3\x80\x82\xE3\x81\x88", 30);   // あいう。え
    REQUIRE(ls.size() >= 2);
    CHECK(ls[0] == "\xE3\x81\x82\xE3\x81\x84");                       // あい
    CHECK(starts_with(ls[1], "\xE3\x81\x86\xE3\x80\x82"));            // う。
    // English is broken at the spaces as before
    const std::vector<std::string> en = lines("Close the valve", 60);
    REQUIRE(en.size() == 3);
    CHECK(en[0] == "Close ");
    CHECK(en[2] == "valve");
}

} // TEST_SUITE
