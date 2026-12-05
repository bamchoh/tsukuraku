#include "locale_fmt.hpp"
#include "shown.hpp"
#include "table_view.hpp"
#include <algorithm>
#include <cstdlib>
#include <unordered_map>
#include <vector>
#include "log_query.hpp"
#include "src/widgets/table/lv_table_private.h"     // the heights of the rows (which rows are seen)
#include "tag.hpp"
#include "texts.hpp"
#include "ui.hpp"
#include "util.hpp"

namespace hml {
namespace {

constexpr uint32_t kPollMs = 250;
constexpr size_t   kMaxRows = 2000, kMaxColumns = 32;

struct Live {                             // a cell that follows a tag
    uint32_t    row = 0, col = 0;         // in the lv_table (the titles are row 0 when there are any)
    Tag*        tag = nullptr;
    std::string format;
    std::vector<std::pair<double, std::string>> by_number;
    std::vector<std::pair<std::string, std::string>> by_text;
    std::string fallback;                 // "default" of the map
    bool        has_map = false, has_fallback = false;
    std::string shown;
    bool        drawn = false;

    std::string text() const
    {
        const Value v = tag->get();
        if(has_map) {
            if(!v.is_string()) { const double n = v.as_number(); for(const auto& m : by_number) if(m.first == n) return m.second; }
            const std::string s = (v.type == TagType::Float) ? local_number_text(v.shown()) : v.format();
            for(const auto& m : by_text) if(m.first == s) return m.second;
            if(has_fallback) return fallback;
        }
        return log_view_text((v.type == TagType::Float || v.type == TagType::Int) ? local_number_text(v.shown(format)) : v.format(format));
    }
};

struct Ctx {
    lv_obj_t*   obj = nullptr;            // the lv_table itself
    lv_timer_t* timer = nullptr;
    bool        header = true;
    uint32_t    rows = 0, cols = 0;       // without the titles
    std::vector<int32_t> widths;          // 0 = shares what is left
    std::vector<lv_text_align_t> aligns;
    std::vector<Live> live;               // by row, then column
    std::vector<uint32_t> filled;         // per row of the lv_table: the columns that hold a text (a bit each; 32 columns at most)
    int32_t     laid_out_for = -1;

    // ---- what LVGL measures, and when
    // lv_table works out the height of a row again at every text that is put into it - by measuring every text of the
    // row - and the heights of ALL rows at every column width that is set. A row of 32 cells was measured 32 times
    // while it was filled (528 texts), the whole table once more per column: 2000 x 32 cells took 5.9 s to open, 15
    // times as long as 2000 x 8, and 0.7 s every time all of its tags changed (review 5 PCP5).
    // A cell marked "crop" is not measured (its row is one line high). So: while many texts or widths are set the
    // cells are marked, and afterwards each row - or the whole table - is measured once. What is shown is the same.
    // (the mark is set in the cell itself: lv_table_set_cell_ctrl asks for the whole table to be drawn again at every
    // call - 64 000 of them were 0.8 s on a screen that is shown)
    void crop_row(uint32_t row, bool on)
    {
        lv_table_t* t = reinterpret_cast<lv_table_t*>(obj);
        if(row >= filled.size() || row >= t->row_cnt) return;
        for(uint32_t c = 0; c < cols && c < t->col_cnt; c++) {
            lv_table_cell_t* cell = (filled[row] & (1u << c)) ? t->cell_data[row * t->col_cnt + c] : nullptr;
            if(!cell) continue;
            if(on) cell->ctrl = static_cast<lv_table_cell_ctrl_t>(cell->ctrl | LV_TABLE_CELL_CTRL_TEXT_CROP);
            else cell->ctrl = static_cast<lv_table_cell_ctrl_t>(cell->ctrl & ~LV_TABLE_CELL_CTRL_TEXT_CROP);
        }
    }
    // a text into a cell, while its row is marked (crop_row) or the table is being filled
    void put(uint32_t row, uint32_t col, const char* text, bool marked)
    {
        if(row < filled.size() && col < 32) {
            if(marked && !(filled[row] & (1u << col))) lv_table_set_cell_ctrl(obj, row, col, LV_TABLE_CELL_CTRL_TEXT_CROP);
            filled[row] |= 1u << col;
        }
        lv_table_set_cell_value(obj, row, col, text);
    }
    void measure_all()                     // every row once (what setting a column width does)
    {
        if(cols) lv_table_set_column_width(obj, 0, lv_table_get_column_width(obj, 0));
    }
    void measure_row(uint32_t row)         // one row once (what putting a text into it does)
    {
        if(row >= filled.size() || !filled[row]) return;
        uint32_t c = 0;
        while(!(filled[row] & (1u << c))) c++;
        const char* t = lv_table_get_cell_value(obj, row, c);
        const std::string same = t ? t : "";
        lv_table_set_cell_value(obj, row, c, same.c_str());
    }

    void layout()
    {
        lv_obj_update_layout(obj);
        const int32_t all = lv_obj_get_content_width(obj);
        if(all == laid_out_for || cols == 0) return;
        laid_out_for = all;
        int32_t used = 0;
        int open = 0;
        for(int32_t w : widths) { if(w > 0) used += w; else open++; }
        const int32_t share = open > 0 ? std::max<int32_t>((all - used) / open, 40) : 0;
        for(uint32_t r = 0; r < filled.size(); r++) crop_row(r, true);
        for(uint32_t c = 0; c < cols; c++) lv_table_set_column_width(obj, c, widths[c] > 0 ? widths[c] : share);
        for(uint32_t r = 0; r < filled.size(); r++) crop_row(r, false);
        measure_all();
    }

    // The rows of the lv_table that are seen now (first .. last, with one row more on each side), from the heights of
    // the rows and how far the table is scrolled.
    std::pair<uint32_t, uint32_t> seen() const
    {
        const lv_table_t* t = reinterpret_cast<const lv_table_t*>(obj);
        const int32_t top = lv_obj_get_scroll_y(obj), bottom = top + lv_obj_get_height(obj);
        uint32_t first = 0, last = 0;
        int32_t y = 0;
        bool any = false;
        for(uint32_t r = 0; r < t->row_cnt; r++) {
            const int32_t h = t->row_h[r];
            if(y + h > top && y < bottom) { if(!any) first = r; last = r; any = true; }
            y += h;
            if(y >= bottom) break;
        }
        if(!any) return { 0, 0 };
        return { first > 0 ? first - 1 : 0, std::min(last + 1, t->row_cnt - 1) };
    }

    // The cells of the rows from..to that follow a tag: brought up to date. One measuring per row that changed.
    void update(uint32_t from, uint32_t to)
    {
        auto it = std::lower_bound(live.begin(), live.end(), from, [](const Live& l, uint32_t row) { return l.row < row; });
        while(it != live.end() && it->row <= to) {
            const uint32_t row = it->row;
            bool marked = false;
            for(; it != live.end() && it->row == row; ++it) {
                Live& l = *it;
                std::string now = l.text();
                if(l.drawn && now == l.shown) continue;
                if(!marked) { crop_row(row, true); marked = true; }
                put(row, l.col, now.c_str(), true);
                l.shown = std::move(now);
                l.drawn = true;
            }
            if(marked) { crop_row(row, false); measure_row(row); }
        }
    }

    // Every 250 ms: the rows that are seen. A table of 2000 rows shows a dozen of them: the others were formatted and
    // compared four times a second too (24 ms a pass with nothing changing, 734 ms when all changed). A row that comes
    // into view is brought up to date as it does (the scroll event below, and the next tick).
    void tick(bool force = false)
    {
        if(!force && !hml_widget_shown(obj)) return;       // (brought up to date when the screen is shown)
        layout();
        if(live.empty()) return;
        const auto [first, last] = seen();
        update(first, last);
    }
};

std::unordered_map<lv_obj_t*, Ctx*>& registry() { static std::unordered_map<lv_obj_t*, Ctx*> r; return r; }

std::string plain(const json& v)
{
    if(v.is_string()) return log_view_text(texts().resolve(v.get<std::string>()));
    if(v.is_boolean()) return v.get<bool>() ? "true" : "false";
    if(v.is_number_integer()) return std::to_string(v.get<int64_t>());
    if(v.is_number()) return number_text(v.get<double>());
    return "";
}

} // namespace

lv_obj_t* build_table_view(lv_obj_t* parent, const json& w)
{
    lv_obj_t* obj = lv_table_create(parent);
    lv_obj_set_size(obj, lv_pct(100), 200);
    lv_obj_set_style_pad_ver(obj, 6, LV_PART_ITEMS);
    lv_obj_set_style_pad_hor(obj, 6, LV_PART_ITEMS);

    auto* c = new Ctx;
    c->obj = obj;
    c->header = jbool(w, "header", true);
    const json none = json::array();
    const json* columns = jget(w, "columns");
    if(!columns || !columns->is_array()) columns = &none;
    const json* rows = jget(w, "rows");
    if(!rows || !rows->is_array()) rows = &none;
    if(rows->size() > kMaxRows) HML_WARN("table: %zu rows, the first %zu are shown", rows->size(), kMaxRows);

    size_t ncols = columns->size();
    c->rows = static_cast<uint32_t>(std::min(rows->size(), kMaxRows));
    for(size_t r = 0; r < c->rows; r++) if((*rows)[r].is_array()) ncols = std::max(ncols, (*rows)[r].size());
    if(ncols > kMaxColumns) { HML_WARN("table: %zu columns, the first %zu are shown", ncols, kMaxColumns); ncols = kMaxColumns; }
    c->cols = static_cast<uint32_t>(ncols);
    c->widths.assign(ncols, 0);
    c->aligns.assign(ncols, LV_TEXT_ALIGN_LEFT);

    const uint32_t first = c->header ? 1 : 0;
    lv_table_set_column_count(obj, static_cast<uint32_t>(std::max<size_t>(ncols, 1)));
    lv_table_set_row_count(obj, std::max<uint32_t>(c->rows + first, 1));
    c->filled.assign(std::max<uint32_t>(c->rows + first, 1), 0);
    for(size_t i = 0; i < ncols; i++) {
        std::string title;
        if(i < columns->size()) {
            const json& col = (*columns)[i];
            if(col.is_object()) {
                title = plain(col.value("title", json("")));
                c->widths[i] = std::clamp(static_cast<int32_t>(jnum(col, "width", 0)), 0, 4000);
                const std::string a = jstr(col, "align", "left");
                c->aligns[i] = iequals(a, "right") ? LV_TEXT_ALIGN_RIGHT : iequals(a, "center") ? LV_TEXT_ALIGN_CENTER : LV_TEXT_ALIGN_LEFT;
            }
            else title = plain(col);
        }
        if(c->header) c->put(0, static_cast<uint32_t>(i), title.c_str(), true);
    }
    for(size_t r = 0; r < c->rows; r++) {
        const json& row = (*rows)[r];
        if(!row.is_array()) continue;
        for(size_t i = 0; i < ncols && i < row.size(); i++) {
            const json& cell = row[i];
            const uint32_t tr = static_cast<uint32_t>(r) + first, tc = static_cast<uint32_t>(i);
            if(!cell.is_object()) { c->put(tr, tc, plain(cell).c_str(), true); continue; }
            const std::string tagname = jstr(cell, "tag", "");
            Tag* tag = tagname.empty() ? nullptr : tags().find(tagname);
            if(!tag) {
                if(!tagname.empty()) HML_WARN("table: unknown tag '%s'", tagname.c_str());
                c->put(tr, tc, plain(cell.value("text", json(""))).c_str(), true);
                continue;
            }
            Live l;
            l.row = tr; l.col = tc; l.tag = tag;
            l.format = jstr(cell, "format", "");
            if(const json* map = jget(cell, "map"); map && map->is_object()) {
                l.has_map = true;
                for(auto it = map->begin(); it != map->end(); ++it) {
                    const std::string text = plain(it.value());
                    if(it.key() == "default") { l.fallback = text; l.has_fallback = true; continue; }
                    char* end = nullptr;
                    const double n = std::strtod(it.key().c_str(), &end);
                    if(!it.key().empty() && end && *end == '\0') l.by_number.emplace_back(n, text);
                    else if(it.key() == "true") l.by_number.emplace_back(1, text);
                    else if(it.key() == "false") l.by_number.emplace_back(0, text);
                    l.by_text.emplace_back(it.key(), text);
                }
            }
            c->live.push_back(std::move(l));
        }
    }

    // the titles stand out; a column is aligned as it asks
    lv_obj_set_send_draw_task_events(obj, true);
    lv_obj_add_event_cb(obj, [](lv_event_t* e) {
        auto* cx = static_cast<Ctx*>(lv_event_get_user_data(e));
        lv_draw_task_t* task = lv_event_get_draw_task(e);
        auto* base = static_cast<lv_draw_dsc_base_t*>(lv_draw_task_get_draw_dsc(task));
        if(!base || base->part != LV_PART_ITEMS) return;
        if(lv_draw_label_dsc_t* l = lv_draw_task_get_label_dsc(task)) { if(base->id2 < cx->aligns.size()) l->align = cx->aligns[base->id2]; }
        if(lv_draw_fill_dsc_t* f = lv_draw_task_get_fill_dsc(task)) {
            if(cx->header && base->id1 == 0) { f->color = lv_color_mix(lv_palette_main(LV_PALETTE_BLUE), f->color, LV_OPA_30); f->opa = LV_OPA_COVER; }
        }
    }, LV_EVENT_DRAW_TASK_ADDED, c);

    registry()[obj] = c;
    c->timer = lv_timer_create([](lv_timer_t* t) { static_cast<Ctx*>(lv_timer_get_user_data(t))->tick(); }, kPollMs, c);
    lv_obj_add_event_cb(obj, [](lv_event_t* e) { auto* cx = static_cast<Ctx*>(lv_event_get_user_data(e)); cx->laid_out_for = -1; cx->layout(); }, LV_EVENT_SIZE_CHANGED, c);
    lv_obj_add_event_cb(obj, [](lv_event_t* e) {
        auto* cx = static_cast<Ctx*>(lv_event_get_user_data(e));
        if(cx->timer) lv_timer_delete(cx->timer);
        registry().erase(cx->obj);
        delete cx;
    }, LV_EVENT_DELETE, c);
    // the first values of every cell that follows a tag (all rows: their heights are the length of what scrolls), then
    // the widths, and every row measured once
    for(Live& l : c->live) {
        l.shown = l.text();
        l.drawn = true;
        c->put(l.row, l.col, l.shown.c_str(), true);
    }
    c->laid_out_for = -1;
    c->layout();                                                  // (takes the marks off and measures; without columns: nothing to measure)
    lv_obj_add_event_cb(obj, [](lv_event_t* e) { static_cast<Ctx*>(lv_event_get_user_data(e))->tick(); }, LV_EVENT_SCROLL, c);
    { std::vector<Tag*> shown; for(const Live& l : c->live) shown.push_back(l.tag); ui_shows_tags(obj, shown); }   // (greyed while their device is away)
    return obj;
}

int table_view_rows(lv_obj_t* table) { auto it = registry().find(table); return it == registry().end() ? 0 : static_cast<int>(it->second->rows); }
int table_view_columns(lv_obj_t* table) { auto it = registry().find(table); return it == registry().end() ? 0 : static_cast<int>(it->second->cols); }

std::string table_view_cell(lv_obj_t* table, int row, int column)
{
    auto it = registry().find(table);
    if(it == registry().end()) return "";
    const Ctx* c = it->second;
    if(column < 0 || static_cast<uint32_t>(column) >= c->cols || row < -1 || row >= static_cast<int>(c->rows)) return "";
    if(row == -1 && !c->header) return "";
    const uint32_t at = static_cast<uint32_t>(row + (c->header ? 1 : 0));
    if(hml_widget_shown(table)) it->second->update(at, at);       // (a row that is not in view is brought up to date when it is asked for)
    const char* t = lv_table_get_cell_value(table, at, static_cast<uint32_t>(column));
    return t ? t : "";
}

} // namespace hml
