// UI loader, the look of things: colours, the fonts (built-in Montserrat or the project's font file), sizes and
// alignments as a screen file writes them, the image files of a project, and the "style" properties of a widget.
// (The parts of the UI loader: see ui_internal.hpp.)
#include "ui_internal.hpp"
#include <cctype>
#include "src/misc/lv_text_private.h"
#include "src/core/lv_obj_private.h"          // (the styles of an object: which font they name - fonts_release_unused)
#include "src/core/lv_obj_style_private.h"
#include "src/display/lv_display_private.h"   // (the screens and layers of a display, its theme)
#include "src/themes/lv_theme_private.h"
#include "font_cmap.hpp"
#include "project_archive.hpp"

namespace hml {

// ================================================================ helpers

namespace {
// The named colours (palette names, white, black); false when the name is none of them.
bool named_color(const std::string& s, lv_color_t& out)
{
    static const struct { const char* name; lv_palette_t p; } palette[] = {
        { "red", LV_PALETTE_RED }, { "pink", LV_PALETTE_PINK }, { "purple", LV_PALETTE_PURPLE },
        { "deep_purple", LV_PALETTE_DEEP_PURPLE }, { "indigo", LV_PALETTE_INDIGO }, { "blue", LV_PALETTE_BLUE },
        { "light_blue", LV_PALETTE_LIGHT_BLUE }, { "cyan", LV_PALETTE_CYAN }, { "teal", LV_PALETTE_TEAL },
        { "green", LV_PALETTE_GREEN }, { "light_green", LV_PALETTE_LIGHT_GREEN }, { "lime", LV_PALETTE_LIME },
        { "yellow", LV_PALETTE_YELLOW }, { "amber", LV_PALETTE_AMBER }, { "orange", LV_PALETTE_ORANGE },
        { "deep_orange", LV_PALETTE_DEEP_ORANGE }, { "brown", LV_PALETTE_BROWN }, { "grey", LV_PALETTE_GREY },
        { "gray", LV_PALETTE_GREY }, { "blue_grey", LV_PALETTE_BLUE_GREY },
    };
    for(const auto& p : palette) if(iequals(s, p.name)) { out = lv_palette_main(p.p); return true; }
    if(iequals(s, "white")) { out = lv_color_white(); return true; }
    if(iequals(s, "black")) { out = lv_color_black(); return true; }
    return false;
}
} // namespace

bool color_valid(const std::string& s)
{
    if(s.empty()) return true;
    if(s[0] == '#') {
        if(s.size() != 4 && s.size() != 7) return false;
        for(size_t i = 1; i < s.size(); i++) if(!std::isxdigit(static_cast<unsigned char>(s[i]))) return false;
        return true;
    }
    lv_color_t c;
    return named_color(s, c);
}

lv_color_t parse_color(const std::string& s, lv_color_t dflt)
{
    if(s.empty()) return dflt;
    if(s[0] == '#') {
        unsigned v = static_cast<unsigned>(std::strtoul(s.c_str() + 1, nullptr, 16));
        if(s.size() == 4) {
            unsigned r = (v >> 8) & 0xF, g = (v >> 4) & 0xF, b = v & 0xF;
            return lv_color_make(static_cast<uint8_t>(r * 17), static_cast<uint8_t>(g * 17), static_cast<uint8_t>(b * 17));
        }
        return lv_color_hex(v);
    }
    lv_color_t named;
    if(named_color(s, named)) return named;
    HML_WARN("unknown color '%s'", s.c_str());
    return dflt;
}

namespace {
std::string s_font_file;                         // the project's font ("" = the built-in Montserrat)
// One per size: the TinyTTF font, and a copy of it that LVGL uses. The copy asks the font only
// for characters it has (FontCmap): see font_cmap.hpp for why.
// A font with digits of one width (tabular figures): each digit takes the advance of the widest one and is drawn in the
// middle of it - a number that counts up does not shift sideways in a right-aligned field (numeric_display). Everything
// else is the base font's: the copy draws with the base's own bitmaps (its dsc) and falls back where it does.
struct TabFont {
    lv_font_t        f{};                            // first: the font LVGL is given is this struct
    const lv_font_t* base = nullptr;
    uint16_t         adv = 0;                        // of the widest digit
};
bool tab_glyph_dsc(const lv_font_t* font, lv_font_glyph_dsc_t* dsc, uint32_t letter, uint32_t next)
{
    const auto* t = reinterpret_cast<const TabFont*>(font);
    if(!t->base->get_glyph_dsc(t->base, dsc, letter, next)) return false;
    if(letter >= '0' && letter <= '9' && dsc->adv_w < t->adv) {
        dsc->ofs_x = static_cast<int16_t>(dsc->ofs_x + (t->adv - dsc->adv_w) / 2);
        dsc->adv_w = t->adv;
    }
    return true;
}
std::unique_ptr<TabFont> make_tab(const lv_font_t* base)
{
    auto t = std::make_unique<TabFont>();
    t->f = *base;
    t->f.get_glyph_dsc = &tab_glyph_dsc;
    t->base = base;
    for(uint32_t c = '0'; c <= '9'; c++) {
        lv_font_glyph_dsc_t g{};
        if(base->get_glyph_dsc(base, &g, c, 0) && g.adv_w > t->adv) t->adv = g.adv_w;
    }
    return t;
}
std::map<const lv_font_t*, std::unique_ptr<TabFont>> s_tab;   // of the built-in fonts, by base (they are never freed)

struct TtfFont {
    lv_font_t* ttf = nullptr;
    lv_font_t  use{};
    int        size = 0;
    std::unique_ptr<TabFont> tab;                    // its tabular copy, made when a numeric display asks for it
};
std::map<int, std::unique_ptr<TtfFont>> s_ttf;   // by size
// The fonts of the file before (set_font_file): kept - their file open - while LVGL still uses one, freed and the file
// closed when nothing does any more (fonts_release_unused).
std::vector<std::unique_ptr<TtfFont>> s_retired;
FontCmap s_cmap;
bool s_font_failed = false;

// Does an object of this tree name the font in one of its styles - local or the theme's, of any part and state? (What
// an object draws with is in its styles or inherited from a parent's: an object of the tree has it then.)
bool tree_uses(lv_obj_t* root, const lv_font_t* f)
{
    if(!root) return false;
    struct Look { const lv_font_t* f; bool found; } look{ f, false };
    lv_obj_tree_walk(root, [](lv_obj_t* obj, void* user) -> lv_obj_tree_walk_res_t {
        auto* l = static_cast<Look*>(user);
        for(uint32_t i = 0; i < obj->style_cnt; i++) {
            lv_style_value_t v;
            if(lv_style_get_prop(obj->styles[i].style, LV_STYLE_TEXT_FONT, &v) == LV_STYLE_RES_FOUND && v.ptr == l->f) {
                l->found = true;
                return LV_OBJ_TREE_WALK_END;
            }
        }
        return LV_OBJ_TREE_WALK_NEXT;
    }, &look);
    return look.found;
}

// Is the font used by LVGL: a theme of a display, or an object of its screens and layers?
bool font_in_use(const lv_font_t* f)
{
    for(lv_display_t* d = lv_display_get_next(nullptr); d; d = lv_display_get_next(d)) {
        for(const lv_theme_t* th = d->theme; th; th = th->parent)
            if(th->font_small == f || th->font_normal == f || th->font_large == f) return true;
        for(uint32_t i = 0; i < d->screen_cnt; i++) if(tree_uses(d->screens[i], f)) return true;
        for(lv_obj_t* layer : { d->bottom_layer, d->top_layer, d->sys_layer }) if(tree_uses(layer, f)) return true;
    }
    return false;
}

bool ttf_glyph_dsc(const lv_font_t* font, lv_font_glyph_dsc_t* dsc, uint32_t letter, uint32_t next)
{
    if(!s_cmap.has(letter)) return false;            // -> LVGL tries the fallback (Montserrat)
    const auto* t = static_cast<const TtfFont*>(font->user_data);
    if(!t->ttf->get_glyph_dsc(font, dsc, letter, s_cmap.has(next) ? next : 0)) return false;
    // the advance from the font's own metrics (TinyTTF's can be another glyph's: font_cmap.hpp)
    const int adv = s_cmap.advance_px(letter, t->size);
    if(adv >= 0) dsc->adv_w = static_cast<uint16_t>(adv);
    return true;
}

const lv_font_t* montserrat(int size)
{
    static const struct { int size; const lv_font_t* f; } tbl[] = {
        { 12, &lv_font_montserrat_12 }, { 14, &lv_font_montserrat_14 }, { 16, &lv_font_montserrat_16 }, { 18, &lv_font_montserrat_18 },
        { 20, &lv_font_montserrat_20 }, { 24, &lv_font_montserrat_24 }, { 28, &lv_font_montserrat_28 }, { 32, &lv_font_montserrat_32 },
        { 40, &lv_font_montserrat_40 }, { 48, &lv_font_montserrat_48 },
    };
    const lv_font_t* best = tbl[0].f;
    int diff = 1000;
    for(const auto& t : tbl) if(std::abs(t.size - size) < diff) { diff = std::abs(t.size - size); best = t.f; }
    return best;
}
} // namespace

void set_font_file(const std::string& path)
{
    if(path == s_font_file) return;
    // The fonts made so far are not destroyed at once: a theme or a style made before may still point at one (the
    // screens of the project before, until they are deleted). Each is freed - and its file closed - as soon as nothing
    // uses it any more: now, when the screens are deleted (Ui::unload_all) or the theme changes (Project::apply_theme).
    // Kept open, the file could not be deleted or replaced on Windows, and stayed open on a device after a deploy.
    for(auto& [size, f] : s_ttf) s_retired.push_back(std::move(f));
    s_ttf.clear();
    s_font_file = path;
    s_font_failed = false;
    if(!path.empty()) {
        std::string err;
        if(!s_cmap.load(path, &err)) { HML_ERROR("font '%s': %s: using the built-in font", path.c_str(), err.c_str()); s_font_failed = true; }
    }
    fonts_release_unused();
}

void fonts_release_unused()
{
#if LV_USE_TINY_TTF
    if(s_retired.empty() || !lv_is_initialized()) return;
    for(auto it = s_retired.begin(); it != s_retired.end();) {
        TtfFont& t = **it;
        if(font_in_use(&t.use) || font_in_use(t.ttf) || (t.tab && font_in_use(&t.tab->f))) { ++it; continue; }
        lv_tiny_ttf_destroy(t.ttf);                      // (closes the file)
        it = s_retired.erase(it);
    }
#endif
}

size_t fonts_kept() { return s_retired.size(); }

void fonts_close()
{
    if(!lv_is_initialized()) return;
    set_font_file("");
    // (the theme and the layers named the font of the file - Project::apply_theme: the built-in font instead, the same
    // way the tests' Runtime puts the theme back)
    for(lv_display_t* d = lv_display_get_next(nullptr); d; d = lv_display_get_next(d)) {
        lv_theme_t* th = d->theme;
        bool ours = false;
        for(const auto& t : s_retired) ours = ours || (th && (th->font_normal == &t->use || th->font_small == &t->use || th->font_large == &t->use));
        if(ours && th == lv_theme_default_get())
            lv_theme_default_init(d, th->color_primary, th->color_secondary, (th->flags & 1) != 0, LV_FONT_DEFAULT);   // (1: dark)
        for(lv_obj_t* layer : { d->top_layer, d->sys_layer }) {
            if(!layer) continue;
            lv_style_value_t v;
            if(lv_obj_get_local_style_prop(layer, LV_STYLE_TEXT_FONT, &v, LV_PART_MAIN) != LV_STYLE_RES_FOUND) continue;
            for(const auto& t : s_retired) if(v.ptr == &t->use) { lv_obj_remove_local_style_prop(layer, LV_STYLE_TEXT_FONT, LV_PART_MAIN); break; }
        }
    }
    fonts_release_unused();
    if(!s_retired.empty()) HML_WARN("font: %zu size(s) of the font file are still used at the end: their file stays open", s_retired.size());
}

bool has_font_file() { return !s_font_file.empty(); }

bool font_file_has(const std::string& text)
{
    if(s_font_file.empty() || s_font_failed) return false;
    const char* p = text.c_str();
    uint32_t i = 0;
    while(uint32_t c = lv_text_encoded_next(p, &i)) if(!s_cmap.has(c)) return false;
    return true;
}

const lv_font_t* font_of_size(int size)
{
#if LV_USE_TINY_TTF
    if(!s_font_file.empty() && !s_font_failed && size >= 6 && size <= 200) {
        auto it = s_ttf.find(size);
        if(it != s_ttf.end()) return &it->second->use;
        // (no kerning: it matters little at HMI sizes, not at all for Japanese, and looking pairs up
        // in a CFF font is slow. LVGL 9.4 also used a freed entry when the kerning cache evicted
        // one - found with AddressSanitizer, fixed in 9.6)
        lv_font_t* f = lv_tiny_ttf_create_file_ex(("A:" + s_font_file).c_str(), size, LV_FONT_KERNING_NONE, LV_TINY_TTF_CACHE_GLYPH_CNT);
        if(f) {
            auto t = std::make_unique<TtfFont>();
            t->ttf = f;
            t->size = size;
            t->use = *f;                                 // same metrics and drawing, own glyph lookup
            t->use.get_glyph_dsc = &ttf_glyph_dsc;
            t->use.user_data = t.get();
            t->use.fallback = montserrat(size);          // LV_SYMBOL_* and anything the file does not have
            lv_font_t* use = &t->use;
            s_ttf[size] = std::move(t);
            return use;
        }
        HML_ERROR("font: cannot read '%s' (TTF / OTF): using the built-in font", s_font_file.c_str());
        s_font_failed = true;
    }
#endif
    return nullptr;
}

int font_size_of(const lv_font_t* f)
{
    if(!f) return 0;
#if LV_USE_TINY_TTF
    for(const auto& [size, t] : s_ttf) if(&t->use == f || t->ttf == f) return size;
#endif
    static const std::pair<const lv_font_t*, int> built_in[] = {
        { &lv_font_montserrat_12, 12 }, { &lv_font_montserrat_14, 14 }, { &lv_font_montserrat_16, 16 }, { &lv_font_montserrat_18, 18 },
        { &lv_font_montserrat_20, 20 }, { &lv_font_montserrat_24, 24 }, { &lv_font_montserrat_28, 28 }, { &lv_font_montserrat_32, 32 },
        { &lv_font_montserrat_40, 40 }, { &lv_font_montserrat_48, 48 } };
    for(const auto& [font, size] : built_in) if(font == f) return size;
    if(f->get_glyph_dsc == &tab_glyph_dsc) return font_size_of(reinterpret_cast<const TabFont*>(f)->base);
    return 0;
}

const lv_font_t* tabular_font(const lv_font_t* f)
{
    if(!f || f->get_glyph_dsc == &tab_glyph_dsc) return f;
#if LV_USE_TINY_TTF
    for(auto& [size, t] : s_ttf) if(&t->use == f) { if(!t->tab) t->tab = make_tab(f); return &t->tab->f; }
    for(auto& t : s_retired) if(&t->use == f) { if(!t->tab) t->tab = make_tab(f); return &t->tab->f; }
#endif
    auto& t = s_tab[f];
    if(!t) t = make_tab(f);
    return &t->f;
}

const lv_font_t* font_from_json(const json* v)
{
    int size = 0;
    if(v && v->is_number()) size = static_cast<int>(v->get<double>());
    else if(v && v->is_string()) {
        const std::string& s = v->get_ref<const std::string&>();
        size_t p = s.rfind('_');
        size = std::atoi(p == std::string::npos ? s.c_str() : s.c_str() + p + 1);
    }
    if(const lv_font_t* f = font_of_size(size)) return f;     // the project's font: any size
    switch(size) {
        case 12: return &lv_font_montserrat_12;
        case 14: return &lv_font_montserrat_14;
        case 16: return &lv_font_montserrat_16;
        case 18: return &lv_font_montserrat_18;
        case 20: return &lv_font_montserrat_20;
        case 24: return &lv_font_montserrat_24;
        case 28: return &lv_font_montserrat_28;
        case 32: return &lv_font_montserrat_32;
        case 40: return &lv_font_montserrat_40;
        case 48: return &lv_font_montserrat_48;
        default:
            HML_WARN("font size %d not available (12,14,16,18,20,24,28,32,40,48; any size with a \"font\": { \"file\": ... } in project.json)", size);
            return LV_FONT_DEFAULT;
    }
}

inline namespace ui_detail {

int32_t parse_size(const json* v, int32_t dflt)
{
    if(!v) return dflt;
    if(v->is_number()) return static_cast<int32_t>(v->get<double>());
    if(v->is_string()) {
        const std::string& s = v->get_ref<const std::string&>();
        if(iequals(s, "content")) return LV_SIZE_CONTENT;
        if(iequals(s, "full")) return lv_pct(100);
        if(s.size() > 1 && s.back() == '%') return lv_pct(std::atoi(s.c_str()));
        return std::atoi(s.c_str());
    }
    return dflt;
}

// "pivot_x" / "pivot_y": the point a widget turns and grows around - px from its left / top, or a percent of its
// width / height ("50%"). Not there (or neither of the two): the centre, as before the keys were there. Kept to
// +-10000 px and +-1000 %: LVGL's transform multiplies the pivot by a sine of 15 bits, in 32 bits.
int32_t parse_pivot(const json* v, const char* key)
{
    constexpr double kMaxPx = 10000, kMaxPct = 1000;
    if(!v) return lv_pct(50);
    if(v->is_number()) return static_cast<int32_t>(std::lround(std::clamp(v->get<double>(), -kMaxPx, kMaxPx)));
    if(v->is_string()) {
        const std::string& s = v->get_ref<const std::string&>();
        char* end = nullptr;
        const double pct = s.size() > 1 && s.back() == '%' ? std::strtod(s.c_str(), &end) : 0;
        if(end && end != s.c_str() && end == s.c_str() + s.size() - 1 && std::isfinite(pct))
            return lv_pct(static_cast<int32_t>(std::lround(std::clamp(pct, -kMaxPct, kMaxPct))));
    }
    HML_WARN("%s: a number (px) or a percent (\"50%%\"); the centre is used", key);
    return lv_pct(50);
}

lv_align_t parse_align(const std::string& s)
{
    static const struct { const char* n; lv_align_t a; } tbl[] = {
        { "center", LV_ALIGN_CENTER }, { "top_left", LV_ALIGN_TOP_LEFT }, { "top_mid", LV_ALIGN_TOP_MID },
        { "top_right", LV_ALIGN_TOP_RIGHT }, { "left_mid", LV_ALIGN_LEFT_MID }, { "right_mid", LV_ALIGN_RIGHT_MID },
        { "bottom_left", LV_ALIGN_BOTTOM_LEFT }, { "bottom_mid", LV_ALIGN_BOTTOM_MID },
        { "bottom_right", LV_ALIGN_BOTTOM_RIGHT }, { "top", LV_ALIGN_TOP_MID }, { "bottom", LV_ALIGN_BOTTOM_MID },
        { "left", LV_ALIGN_LEFT_MID }, { "right", LV_ALIGN_RIGHT_MID },
    };
    for(const auto& t : tbl) if(iequals(s, t.n)) return t.a;
    HML_WARN("unknown align '%s'", s.c_str());
    return LV_ALIGN_TOP_LEFT;
}

lv_flex_align_t parse_flex_align(const std::optional<std::string>& s, lv_flex_align_t dflt)
{
    if(!s) return dflt;
    if(iequals(*s, "start")) return LV_FLEX_ALIGN_START;
    if(iequals(*s, "end")) return LV_FLEX_ALIGN_END;
    if(iequals(*s, "center")) return LV_FLEX_ALIGN_CENTER;
    if(iequals(*s, "space_evenly")) return LV_FLEX_ALIGN_SPACE_EVENLY;
    if(iequals(*s, "space_around")) return LV_FLEX_ALIGN_SPACE_AROUND;
    if(iequals(*s, "space_between")) return LV_FLEX_ALIGN_SPACE_BETWEEN;
    return dflt;
}

lv_screen_load_anim_t parse_anim(const std::string& s)
{
    if(s.empty() || iequals(s, "none")) return LV_SCREEN_LOAD_ANIM_NONE;
    if(iequals(s, "fade")) return LV_SCREEN_LOAD_ANIM_FADE_IN;
    if(iequals(s, "slide_left") || iequals(s, "move_left")) return LV_SCREEN_LOAD_ANIM_MOVE_LEFT;
    if(iequals(s, "slide_right") || iequals(s, "move_right")) return LV_SCREEN_LOAD_ANIM_MOVE_RIGHT;
    if(iequals(s, "slide_top") || iequals(s, "move_top")) return LV_SCREEN_LOAD_ANIM_MOVE_TOP;
    if(iequals(s, "slide_bottom") || iequals(s, "move_bottom")) return LV_SCREEN_LOAD_ANIM_MOVE_BOTTOM;
    if(iequals(s, "over_left")) return LV_SCREEN_LOAD_ANIM_OVER_LEFT;
    if(iequals(s, "over_right")) return LV_SCREEN_LOAD_ANIM_OVER_RIGHT;
    return LV_SCREEN_LOAD_ANIM_FADE_IN;
}

// Join a JSON array with '\n' (dropdown / roller options).
std::string join_options(const json* arr)
{
    std::string out;
    if(!arr || !arr->is_array()) return out;
    for(const json& e : *arr) {
        if(!out.empty()) out += '\n';
        out += texts().resolve(jscalar_to_string(e));
    }
    return out;
}

lv_opa_t pct_to_opa(int32_t pct) { return static_cast<lv_opa_t>(std::clamp<int32_t>(pct, 0, 100) * 255 / 100); }   // (255 for "solid" wrapped to 138 before)

namespace {
lv_style_selector_t sel(lv_part_t part, lv_state_t state = LV_STATE_DEFAULT)
{
    return static_cast<lv_style_selector_t>(part) | static_cast<lv_style_selector_t>(state);
}
} // namespace

// ================================================================ styles

// ---- image files -------------------------------------------------------------------------
// The folder the screen being built belongs to (image paths in styles are relative to it).
std::string s_image_base_dir;
// LVGL keeps the pointer of an image path only: the strings live here (one per file).
const char* keep_path(const std::string& path)
{
    static std::set<std::string> pool;
    return pool.insert(path).first->c_str();
}
// An image of the project as LVGL wants it ("A:<folder>/<file>"), or "" (and a warning): the
// file must be inside the project folder (no "..", no absolute path), readable as an image and
// not larger than kMaxImagePixels (a decoded image takes 4 bytes per pixel of memory).
constexpr uint32_t kMaxImagePixels = 4u * 1024 * 1024;
std::string image_path(const std::string& base_dir, const std::string& src)
{
    if(src.empty()) return "";
    std::string norm = src;
    for(char& c : norm) if(c == '\\') c = '/';
    bool outside = norm[0] == '/' || (norm.size() > 1 && norm[1] == ':') || norm == ".." || norm.rfind("../", 0) == 0
                      || norm.find("/../") != std::string::npos || (norm.size() >= 3 && norm.compare(norm.size() - 3, 3, "/..") == 0);
    // (a device of Windows - "nul.png", "aux/x.png": opening it reads no file, and may not come back)
    for(size_t at = 0; !outside && at <= norm.size(); ) {
        const size_t end = std::min(norm.find('/', at), norm.size());
        outside = windows_device_name(norm.substr(at, end - at));
        at = end + 1;
    }
    if(outside) { HML_WARN("image '%s': only files inside the project folder can be shown", src.c_str()); return ""; }
    const std::string path = "A:" + base_dir + "/" + norm;
    if(norm.size() > 4 && iequals(norm.substr(norm.size() - 4), ".gif")) {
        // (GIFs are read by the gif widget, not by an image decoder: look at the file itself)
        std::string err;
        auto data = read_file(base_dir + "/" + norm, 4u << 20, &err);
        if(!data || data->size() < 10 || data->compare(0, 4, "GIF8") != 0) { HML_WARN("image '%s': no such file, not a GIF, or larger than 4 MB", src.c_str()); return ""; }
        const uint32_t w = static_cast<uint8_t>((*data)[6]) | static_cast<uint8_t>((*data)[7]) << 8, hgt = static_cast<uint8_t>((*data)[8]) | static_cast<uint8_t>((*data)[9]) << 8;
        if(static_cast<uint64_t>(w) * hgt > kMaxImagePixels / 4) { HML_WARN("image '%s': %ux%u is too large for an animation", src.c_str(), w, hgt); return ""; }
        return path;
    }
    lv_image_header_t h;
    if(lv_image_decoder_get_info(path.c_str(), &h) != LV_RESULT_OK) { HML_WARN("image '%s': no such file, or not a PNG / JPEG / BMP / GIF", src.c_str()); return ""; }
    if(static_cast<uint64_t>(h.w) * h.h > kMaxImagePixels) {
        HML_WARN("image '%s': %ux%u is too large (at most %u pixels in all)", src.c_str(), static_cast<unsigned>(h.w), static_cast<unsigned>(h.h), static_cast<unsigned>(kMaxImagePixels));
        return "";
    }
    return path;
}
// JPEG and BMP are decoded piece by piece while they are drawn: they can only be shown in their
// own size (no fit / zoom / rotation; stretching one draws garbage).
bool own_size_only(const std::string& src)
{
    const size_t dot = src.rfind('.');
    const std::string ext = dot == std::string::npos ? "" : src.substr(dot);
    return iequals(ext, ".jpg") || iequals(ext, ".jpeg") || iequals(ext, ".bmp");
}
bool is_gif(const std::string& src)
{
    return src.size() > 4 && iequals(src.substr(src.size() - 4), ".gif");
}

void apply_style(lv_obj_t* obj, const json& st, lv_style_selector_t s)
{
    if(!st.is_object()) return;
    for(auto it = st.begin(); it != st.end(); ++it) {
        const std::string& k = it.key();
        const json& p = it.value();
        std::string sv = p.is_string() ? p.get<std::string>() : "";
        int32_t nv = p.is_number() ? static_cast<int32_t>(p.get<double>()) : (p.is_boolean() ? p.get<bool>() : 0);
        auto color = [&] { return parse_color(sv, lv_color_black()); };

        if(iequals(k, "bg_color")) { lv_obj_set_style_bg_color(obj, color(), s); lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, s); }
        else if(iequals(k, "bg_opa")) lv_obj_set_style_bg_opa(obj, pct_to_opa(nv), s);
        else if(iequals(k, "bg_image")) {
            const std::string path = image_path(s_image_base_dir, sv);
            if(!path.empty()) lv_obj_set_style_bg_image_src(obj, keep_path(path), s);
        }
        else if(iequals(k, "bg_image_opa")) lv_obj_set_style_bg_image_opa(obj, pct_to_opa(nv), s);
        else if(iequals(k, "bg_image_tiled")) lv_obj_set_style_bg_image_tiled(obj, p.is_boolean() ? p.get<bool>() : nv != 0, s);
        else if(iequals(k, "bg_grad_color")) lv_obj_set_style_bg_grad_color(obj, color(), s);
        else if(iequals(k, "bg_grad_dir")) lv_obj_set_style_bg_grad_dir(obj, iequals(sv, "hor") ? LV_GRAD_DIR_HOR : iequals(sv, "ver") ? LV_GRAD_DIR_VER : LV_GRAD_DIR_NONE, s);
        else if(iequals(k, "border_color")) lv_obj_set_style_border_color(obj, color(), s);
        else if(iequals(k, "border_width")) lv_obj_set_style_border_width(obj, nv, s);
        else if(iequals(k, "border_opa")) lv_obj_set_style_border_opa(obj, pct_to_opa(nv), s);
        else if(iequals(k, "outline_width")) lv_obj_set_style_outline_width(obj, nv, s);
        else if(iequals(k, "outline_color")) lv_obj_set_style_outline_color(obj, color(), s);
        else if(iequals(k, "radius")) lv_obj_set_style_radius(obj, nv, s);
        else if(iequals(k, "shadow_width")) lv_obj_set_style_shadow_width(obj, nv, s);
        else if(iequals(k, "shadow_color")) lv_obj_set_style_shadow_color(obj, color(), s);
        else if(iequals(k, "shadow_opa")) lv_obj_set_style_shadow_opa(obj, pct_to_opa(nv), s);
        else if(iequals(k, "text_color")) lv_obj_set_style_text_color(obj, color(), s);
        else if(iequals(k, "text_opa")) lv_obj_set_style_text_opa(obj, pct_to_opa(nv), s);
        else if(iequals(k, "text_align")) lv_obj_set_style_text_align(obj, iequals(sv, "center") ? LV_TEXT_ALIGN_CENTER : iequals(sv, "right") ? LV_TEXT_ALIGN_RIGHT : LV_TEXT_ALIGN_LEFT, s);
        else if(iequals(k, "text_letter_space")) lv_obj_set_style_text_letter_space(obj, nv, s);
        else if(iequals(k, "text_line_space")) lv_obj_set_style_text_line_space(obj, nv, s);
        else if(iequals(k, "font")) lv_obj_set_style_text_font(obj, font_from_json(&p), s);
        else if(iequals(k, "pad")) lv_obj_set_style_pad_all(obj, nv, s);
        else if(iequals(k, "pad_left")) lv_obj_set_style_pad_left(obj, nv, s);
        else if(iequals(k, "pad_right")) lv_obj_set_style_pad_right(obj, nv, s);
        else if(iequals(k, "pad_top")) lv_obj_set_style_pad_top(obj, nv, s);
        else if(iequals(k, "pad_bottom")) lv_obj_set_style_pad_bottom(obj, nv, s);
        else if(iequals(k, "pad_row")) lv_obj_set_style_pad_row(obj, nv, s);
        else if(iequals(k, "pad_column")) lv_obj_set_style_pad_column(obj, nv, s);
        else if(iequals(k, "pad_gap")) lv_obj_set_style_pad_gap(obj, nv, s);
        else if(iequals(k, "margin")) lv_obj_set_style_margin_all(obj, nv, s);
        else if(iequals(k, "opa")) lv_obj_set_style_opa(obj, pct_to_opa(nv), s);
        else if(iequals(k, "line_color")) lv_obj_set_style_line_color(obj, color(), s);
        else if(iequals(k, "line_width")) lv_obj_set_style_line_width(obj, nv, s);
        else if(iequals(k, "line_rounded")) lv_obj_set_style_line_rounded(obj, nv != 0, s);
        else if(iequals(k, "arc_color")) lv_obj_set_style_arc_color(obj, color(), s);
        else if(iequals(k, "arc_width")) lv_obj_set_style_arc_width(obj, nv, s);
        else if(iequals(k, "arc_rounded")) lv_obj_set_style_arc_rounded(obj, nv != 0, s);
        else if(iequals(k, "image_recolor")) { lv_obj_set_style_image_recolor(obj, color(), s); lv_obj_set_style_image_recolor_opa(obj, LV_OPA_COVER, s); }
        else if(iequals(k, "width")) lv_obj_set_style_width(obj, parse_size(&p, 0), s);
        else if(iequals(k, "height")) lv_obj_set_style_height(obj, parse_size(&p, 0), s);
        else if(iequals(k, "max_height")) lv_obj_set_style_max_height(obj, parse_size(&p, 0), s);
        else HML_WARN("unknown style property '%s'", k.c_str());
    }
}

void apply_styles(lv_obj_t* obj, const json& w)
{
    static const struct { const char* key; lv_style_selector_t s; } tbl[] = {
        { "style", sel(LV_PART_MAIN) },
        { "style_pressed", sel(LV_PART_MAIN, LV_STATE_PRESSED) },
        { "style_checked", sel(LV_PART_MAIN, LV_STATE_CHECKED) },
        { "style_disabled", sel(LV_PART_MAIN, LV_STATE_DISABLED) },
        { "style_focused", sel(LV_PART_MAIN, LV_STATE_FOCUSED) },
        { "style_indicator", sel(LV_PART_INDICATOR) },
        { "style_indicator_checked", sel(LV_PART_INDICATOR, LV_STATE_CHECKED) },
        { "style_knob", sel(LV_PART_KNOB) },
        { "style_items", sel(LV_PART_ITEMS) },
        { "style_selected", sel(LV_PART_SELECTED) },
        { "style_scrollbar", sel(LV_PART_SCROLLBAR) },
    };
    for(const auto& t : tbl) {
        if(const json* st = jget(w, t.key)) apply_style(obj, *st, t.s);
    }
}

} // namespace ui_detail

const char* ui_image_src(const std::string& base_dir, const std::string& src, bool* own_size)
{
    if(own_size) *own_size = own_size_only(src);
    const std::string path = image_path(base_dir, src);
    return path.empty() ? nullptr : keep_path(path);
}

} // namespace hml
