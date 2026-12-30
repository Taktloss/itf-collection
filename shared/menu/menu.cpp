// menu.cpp – siehe menu.h.
#include "menu.h"

#include "imgui_internal.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr ImU32 kText = IM_COL32(236, 241, 252, 255), kFaded = IM_COL32(150, 170, 210, 255);
constexpr ImU32 kGold = IM_COL32(255, 224, 138, 255), kBlue = IM_COL32(127, 180, 255, 255);
constexpr ImU32 kRed = IM_COL32(200, 52, 31, 255), kOrange = IM_COL32(242, 107, 56, 255);
constexpr ImU32 kWhite = IM_COL32(255, 255, 255, 255);
constexpr float kSizes[kMenuFontSizes] = {18, 24, 32, 44, 60, 90};
constexpr float kSlant = 0.2f;

struct Rect {
    float x, y, w, h;
    bool has(ImVec2 p) const { return p.x >= x && p.x < x + w && p.y >= y && p.y < y + h; }
};

struct Painter {
    ImDrawList* dl;
    const MenuArt& art;
    Rect box;      // 16:9 in der Mitte
    ImVec2 full;   // ganzes Fenster
    float u;       // 1/720 der Kastenhöhe

    ImVec2 at(float x, float y) const { return {box.x + x * u, box.y + y * u}; }
    Rect rect(float x, float y, float w, float h) const { return {box.x + x * u, box.y + y * u, w * u, h * u}; }

    ImFont* font(bool bold, float px) const {
        const auto& f = bold ? art.bold : art.regular;
        for (int i = 0; i < kMenuFontSizes; i++)
            if (f[i] && kSizes[i] >= px * 0.98f) return f[i];
        return f[kMenuFontSizes - 1] ? f[kMenuFontSizes - 1] : ImGui::GetFont();
    }
    float width(const std::string& s, float size, bool bold, float spacing = 0) const {
        const float px = size * u;
        const int n = (int)std::count_if(s.begin(), s.end(), [](char c) { return ((unsigned char)c & 0xC0) != 0x80; });
        return font(bold, px)->CalcTextSizeA(px, FLT_MAX, 0, s.c_str()).x + spacing * u * n;
    }
    // Text ab p (Bildpunkte). slant neigt die Buchstaben, spacing sperrt sie.
    void text(ImVec2 p, const std::string& s, float size, bool bold, ImU32 col, float slant = 0, float spacing = 0) const {
        const float px = size * u;
        ImFont* f = font(bold, px);
        p = {std::floor(p.x), std::floor(p.y)};
        const int first = dl->VtxBuffer.Size;
        if (spacing == 0) {
            dl->AddText(f, px, p, col, s.c_str());
        } else {
            float x = p.x;
            for (size_t i = 0; i < s.size();) {
                size_t e = i + 1;
                while (e < s.size() && ((unsigned char)s[e] & 0xC0) == 0x80) e++;
                dl->AddText(f, px, {x, p.y}, col, s.data() + i, s.data() + e);
                x += f->CalcTextSizeA(px, FLT_MAX, 0, s.data() + i, s.data() + e).x + spacing * u;
                i = e;
            }
        }
        if (slant != 0)
            for (int i = first; i < dl->VtxBuffer.Size; i++)
                dl->VtxBuffer[i].pos.x += (p.y + px * 0.8f - dl->VtxBuffer[i].pos.y) * slant;
    }
    // Kürzt mit „...“, bis der Text passt.
    std::string fit(std::string s, float size, bool bold, float max) const {
        if (width(s, size, bold) <= max * u) return s;
        while (!s.empty() && width(s + "...", size, bold) > max * u) {
            while (!s.empty() && ((unsigned char)s.back() & 0xC0) == 0x80) s.pop_back();
            if (!s.empty()) s.pop_back();
        }
        return s + "...";
    }
    void slanted(const Rect& r, ImU32 left, ImU32 right, float slant = kSlant) const {
        const int first = dl->VtxBuffer.Size;
        const float d = r.h * slant;
        const ImVec2 q[4] = {{r.x + d, r.y}, {r.x + r.w + d, r.y}, {r.x + r.w, r.y + r.h}, {r.x, r.y + r.h}};
        dl->AddConvexPolyFilled(q, 4, kWhite);
        ImGui::ShadeVertsLinearColorGradientKeepAlpha(dl, first, dl->VtxBuffer.Size, {r.x, r.y}, {r.x + r.w, r.y}, left, right);
    }
};

Painter make_painter(ImDrawList* dl, const MenuArt& art) {
    const ImVec2 full = ImGui::GetIO().DisplaySize;
    const float h = std::min(full.y, full.x * 9 / 16), w = h * 16 / 9;
    return {dl, art, {(full.x - w) / 2, (full.y - h) / 2, w, h}, full, h / 720};
}

void draw_background(const Painter& p, float dim, bool over_game = false) {
    if (over_game) {
        // Das Spiel bleibt sichtbar, damit man Bildänderungen gleich sieht.
        p.dl->AddRectFilled({0, 0}, p.full, IM_COL32(5, 9, 24, dim > 0 ? 70 : 120));
        if (dim > 0) return;
    } else {
        p.dl->AddRectFilled({0, 0}, p.full, IM_COL32(7, 13, 34, 255));
        if (p.art.background) {
            // Füllend, die rechte Seite mit dem Läufer bleibt immer im Bild.
            const float s = std::max(p.full.x / p.art.background_size.x, p.full.y / p.art.background_size.y);
            const float uw = p.full.x / (p.art.background_size.x * s), uh = p.full.y / (p.art.background_size.y * s);
            p.dl->AddImage(p.art.background, {0, 0}, p.full, {1 - uw, (1 - uh) / 2}, {1, (1 + uh) / 2});
        }
        if (dim > 0) {
            p.dl->AddRectFilled({0, 0}, p.full, IM_COL32(5, 9, 24, (int)(dim * 255)));
            return;
        }
    }
    const ImU32 dark = IM_COL32(5, 9, 24, 235), clear = IM_COL32(5, 9, 24, 0);
    const float a = p.box.x + 250 * p.u, b = p.box.x + 830 * p.u;
    p.dl->AddRectFilled({0, 0}, {a, p.full.y}, dark);
    p.dl->AddRectFilledMultiColor({a, 0}, {b, p.full.y}, dark, clear, clear, dark);
    p.dl->AddRectFilledMultiColor({0, p.full.y - 130 * p.u}, p.full, clear, clear, dark, dark);
}

// ---- Eingabe ----------------------------------------------------------------

struct Input {
    bool up, down, left, right, take, back, prev, next, click, moved;
};

constexpr ImGuiKey kKeys[] = {ImGuiKey_UpArrow, ImGuiKey_DownArrow, ImGuiKey_LeftArrow, ImGuiKey_RightArrow,
    ImGuiKey_W, ImGuiKey_A, ImGuiKey_S, ImGuiKey_D, ImGuiKey_Enter, ImGuiKey_KeypadEnter, ImGuiKey_Space,
    ImGuiKey_Escape, ImGuiKey_Backspace, ImGuiKey_Q, ImGuiKey_E, ImGuiKey_PageUp, ImGuiKey_PageDown};
constexpr ImGuiKey kPad[] = {ImGuiKey_GamepadDpadUp, ImGuiKey_GamepadDpadDown, ImGuiKey_GamepadDpadLeft,
    ImGuiKey_GamepadDpadRight, ImGuiKey_GamepadLStickUp, ImGuiKey_GamepadLStickDown, ImGuiKey_GamepadLStickLeft,
    ImGuiKey_GamepadLStickRight, ImGuiKey_GamepadFaceDown, ImGuiKey_GamepadFaceRight, ImGuiKey_GamepadL1,
    ImGuiKey_GamepadR1, ImGuiKey_GamepadStart};

Input read_input(MenuState& s) {
    const ImGuiIO& io = ImGui::GetIO();
    Input in{};
    bool held = ImGui::IsMouseDown(0) || ImGui::IsMouseDown(1), keys = false, pad = false;
    for (ImGuiKey k : kKeys) { held |= ImGui::IsKeyDown(k); keys |= ImGui::IsKeyPressed(k, false); }
    for (ImGuiKey k : kPad) { held |= ImGui::IsKeyDown(k); pad |= ImGui::IsKeyPressed(k, false); }
    if (s.wait_release) {
        s.wait_release = held;
        return in;
    }
    auto hit = [](std::initializer_list<ImGuiKey> list, bool repeat) {
        for (ImGuiKey k : list)
            if (ImGui::IsKeyPressed(k, repeat)) return true;
        return false;
    };
    in.up = hit({ImGuiKey_UpArrow, ImGuiKey_W, ImGuiKey_GamepadDpadUp, ImGuiKey_GamepadLStickUp}, true);
    in.down = hit({ImGuiKey_DownArrow, ImGuiKey_S, ImGuiKey_GamepadDpadDown, ImGuiKey_GamepadLStickDown}, true);
    in.left = hit({ImGuiKey_LeftArrow, ImGuiKey_A, ImGuiKey_GamepadDpadLeft, ImGuiKey_GamepadLStickLeft}, true);
    in.right = hit({ImGuiKey_RightArrow, ImGuiKey_D, ImGuiKey_GamepadDpadRight, ImGuiKey_GamepadLStickRight}, true);
    in.take = !io.KeyAlt && hit({ImGuiKey_Enter, ImGuiKey_KeypadEnter, ImGuiKey_Space, ImGuiKey_GamepadFaceDown, ImGuiKey_GamepadStart}, false);
    in.back = hit({ImGuiKey_Escape, ImGuiKey_Backspace, ImGuiKey_GamepadFaceRight}, false) || ImGui::IsMouseClicked(1);
    in.prev = hit({ImGuiKey_Q, ImGuiKey_PageUp, ImGuiKey_GamepadL1}, false);
    in.next = hit({ImGuiKey_E, ImGuiKey_PageDown, ImGuiKey_GamepadR1}, false);
    in.click = ImGui::IsMouseClicked(0);
    in.moved = io.MouseDelta.x != 0 || io.MouseDelta.y != 0;
    if (keys) s.device = MenuDevice::Keyboard;
    if (pad) s.device = MenuDevice::Gamepad;
    if (in.moved || in.click) s.device = MenuDevice::Mouse;
    return in;
}

// ---- Teile ------------------------------------------------------------------

struct Hint {
    std::string key, text;
    bool back = false;
};

// Tastenhinweise unten rechts. true = „Zurück“ angeklickt.
bool draw_hints(const Painter& p, const std::vector<Hint>& hints, const Input& in) {
    float x = 1240;
    bool back = false;
    for (auto h = hints.rbegin(); h != hints.rend(); ++h) {
        const float tw = p.width(h->text, 18, false) / p.u, kw = std::max(26.0f, p.width(h->key, 18, true) / p.u + 16);
        x -= tw;
        p.text(p.at(x, 678), h->text, 18, false, kText);
        x -= kw + 9;
        const Rect r = p.rect(x, 674, kw, 28);
        p.dl->AddRectFilled({r.x, r.y}, {r.x + r.w, r.y + r.h}, IM_COL32(28, 50, 100, 235), 5 * p.u);
        p.dl->AddRect({r.x, r.y}, {r.x + r.w, r.y + r.h}, kBlue, 5 * p.u, 0, 1.3f * p.u);
        p.text(p.at(x + (kw - p.width(h->key, 18, true) / p.u) / 2, 677), h->key, 18, true, kWhite);
        if (h->back && in.click && p.rect(x, 666, kw + 9 + tw, 44).has(ImGui::GetIO().MousePos)) back = true;
        x -= 26;
    }
    return back;
}

void chevron(const Painter& p, float x, float y, int dir, ImU32 col) {
    const ImVec2 c = {x, y};
    const float r = 6 * p.u;
    const ImVec2 q[3] = {{c.x - dir * r * .5f, c.y - r}, {c.x + dir * r * .5f, c.y}, {c.x - dir * r * .5f, c.y + r}};
    p.dl->AddPolyline(q, 3, col, 0, 2.6f * p.u);
}

bool selectable(const MenuRow& r) { return r.enabled && r.kind != MenuRow::Section && r.kind != MenuRow::Info &&
                                               r.kind != MenuRow::Progress && r.kind != MenuRow::Record; }

int next_row(const std::vector<MenuRow>& rows, int from, int dir) {
    const int n = (int)rows.size();
    for (int i = 1; i <= n; i++) {
        const int k = ((from + dir * i) % n + n) % n;
        if (selectable(rows[k])) return k;
    }
    return -1;
}

void open_page(MenuState& s, const MenuModel& m, int page) {
    s.page = page;
    s.column = 0;
    s.dragging = false;
    s.mark = page >= 0 && !m.tabs[page].rows.empty() ? next_row(m.tabs[page].rows, -1, 1) : 0;
}

MenuEvent draw_home(MenuState& s, const MenuModel& m, const Painter& p, const Input& in) {
    MenuEvent ev;
    const int n = (int)m.home.size();
    if (n == 0) return ev;
    s.home_mark = std::clamp(s.home_mark, 0, n - 1);
    draw_background(p, 0, !m.title.empty());
    if (!m.title.empty()) {
        p.text(p.at(62, 84), "PAUSE", 20, true, kOrange, 0, 5);
        p.text(p.at(60, 112), m.title, 50, true, kWhite, kSlant);
        p.slanted(p.rect(58, 184, p.width(m.title, 50, true) / p.u + 8, 5), kRed, kOrange);
    } else if (p.art.title) {
        const float w = 500, h = w * p.art.title_size.y / p.art.title_size.x;
        const ImVec2 a = p.at(56, 52), b = p.at(56 + w, 52 + h);
        p.dl->AddImage(p.art.title, a, b);
    }
    // Ab fünf Einträgen enger, ab sechs auch höher: Meldung und Statuszeile bleiben frei.
    const float kTop = n > 5 ? 228 : 288, kStep = n > 4 ? 60 : 72, kHeight = kStep - 12, inset = (kHeight - 40) / 2;
    const float top = kTop + (n < 4 ? 14 : 0);
    auto area = [&](int i) { return p.rect(0, top + i * kStep, 600, kHeight); };
    if (in.up) s.home_mark = (s.home_mark + n - 1) % n;
    if (in.down) s.home_mark = (s.home_mark + 1) % n;
    int over = -1;
    for (int i = 0; i < n; i++)
        if (area(i).has(ImGui::GetIO().MousePos)) over = i;
    if (over >= 0 && (in.moved || in.click)) s.home_mark = over;

    // Bahnen: feine Linien, die markierte ist rot wie der Tartan.
    const float target = top + s.home_mark * kStep;
    s.lane_y = s.lane_y < 0 ? target : s.lane_y + (target - s.lane_y) * std::min(1.0f, ImGui::GetIO().DeltaTime * 18);
    if (std::fabs(target - s.lane_y) < .5f) s.lane_y = target;
    const float x0 = -40 * p.u, x1 = p.box.x + 560 * p.u, y = p.box.y + s.lane_y * p.u;
    p.slanted({x0, y, x1 - x0, kHeight * p.u}, kRed, kOrange);
    p.slanted({x0, y + 4 * p.u, x1 - x0 + 12 * p.u, 3 * p.u}, kWhite, kWhite);
    p.slanted({x0, y + (kHeight - 7) * p.u, x1 - x0, 3 * p.u}, kWhite, kWhite);
    for (int i = 0; i < n; i++) {
        const bool marked = i == s.home_mark;
        const float ty = top + i * kStep;
        const ImU32 col = marked ? kWhite : m.home[i].dim ? kFaded : kText;
        p.text(p.at(62, ty + inset), std::to_string(i + 1), 34, true, marked ? kGold : IM_COL32(110, 134, 186, 255), kSlant);
        p.text(p.at(108, ty + inset), m.home[i].label, 34, true, col, kSlant);
        if (!m.home[i].sub.empty())
            p.text(p.at(130 + p.width(m.home[i].label, 34, true) / p.u, ty + inset + 13), m.home[i].sub, 19, false,
                   marked ? kGold : kFaded);
    }
    if (!m.message.empty()) p.text(p.at(60, 594), p.fit(m.message, 18, false, 1160), 18, false, kGold);
    float x = 60;
    for (const auto& st : m.status) {
        p.text(p.at(x, 648), st.first, 14, true, kBlue, 0, 2);
        const std::string v = p.fit(st.second, 18, false, 230);
        p.text(p.at(x, 670), v, 18, false, kText);
        x += std::max(150.0f, std::max(p.width(v, 18, false), p.width(st.first, 14, true, 2)) / p.u + 40);
    }
    std::vector<Hint> hints = {{s.device == MenuDevice::Gamepad ? m.confirm : s.device == MenuDevice::Mouse ? "Klick" : "Enter", "Auswählen"}};
    if (!m.title.empty()) hints.push_back({s.device == MenuDevice::Gamepad ? m.back : "Esc", "Weiterspielen", true});
    const bool mouse_back = draw_hints(p, hints, in);
    if (!m.title.empty() && (in.back || mouse_back)) {
        ev.type = MenuEvent::Close;
        return ev;
    }

    if (in.take || (in.click && over >= 0)) {
        ev.type = MenuEvent::Activate;
        ev.id = m.home[s.home_mark].id;
    } else if ((in.prev || in.next) && !m.tabs.empty()) {
        open_page(s, m, in.next ? 0 : (int)m.tabs.size() - 1);
    }
    return ev;
}

MenuEvent draw_page(MenuState& s, const MenuModel& m, const Painter& p, const Input& in) {
    MenuEvent ev;
    const int tabs = (int)m.tabs.size();
    s.page = std::min(s.page, tabs - 1);
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    int go = tabs < 2 ? -1 : in.prev ? (s.page + tabs - 1) % tabs : in.next ? (s.page + 1) % tabs : -1;

    draw_background(p, .62f, !m.title.empty());
    // Reiter
    const bool pad = s.device == MenuDevice::Gamepad;
    p.dl->AddRectFilled({0, 0}, {p.full.x, p.box.y + 74 * p.u}, IM_COL32(5, 9, 24, 200));
    p.slanted({-40 * p.u, p.box.y + 72 * p.u, p.full.x + 80 * p.u, 4 * p.u}, kRed, kOrange, 0);
    float x = 70;
    auto cap = [&](const std::string& k, float cx) {
        const float w = std::max(26.0f, p.width(k, 18, true) / p.u + 14);
        const Rect r = p.rect(cx, 24, w, 28);
        p.dl->AddRect({r.x, r.y}, {r.x + r.w, r.y + r.h}, kBlue, 5 * p.u, 0, 1.3f * p.u);
        p.text(p.at(cx + (w - p.width(k, 18, true) / p.u) / 2, 27), k, 18, true, kText);
        return w;
    };
    if (tabs > 1) x += cap(pad ? m.tab_prev : "Q", x) + 26;
    for (int i = 0; i < tabs; i++) {
        const float w = p.width(m.tabs[i].title, 20, true, 2) / p.u;
        const Rect r = p.rect(x - 14, 8, w + 28, 62);
        if (i == s.page) p.slanted(p.rect(x - 16, 18, w + 26, 40), kRed, kOrange);
        p.text(p.at(x, 26), m.tabs[i].title, 20, true, i == s.page ? kWhite : r.has(mouse) && s.device == MenuDevice::Mouse ? kGold : kFaded, 0, 2);
        if (in.click && r.has(mouse) && tabs > 1) go = i;
        x += w + 34;
    }
    if (tabs > 1) cap(pad ? m.tab_next : "E", x);

    const auto& rows = m.tabs[s.page].rows;
    const int n = (int)rows.size();
    if (n && (s.mark < 0 || s.mark >= n || !selectable(rows[s.mark]))) s.mark = next_row(rows, -1, 1);
    // Karte. Volle Seiten rücken etwas zusammen.
    constexpr float kX = 150, kY = 98, kW = 980, kH = 512, kControl = 420;
    const float row_h = n ? std::min(40.0f, (kH - 20) / n) : 40, size = std::min(20.0f, row_h * .56f);
    const Rect card = p.rect(kX, kY, kW, kH);
    p.dl->AddRectFilled({card.x, card.y}, {card.x + card.w, card.y + card.h}, IM_COL32(11, 19, 48, 236), 6 * p.u);
    p.dl->AddRect({card.x, card.y}, {card.x + card.w, card.y + card.h}, IM_COL32(127, 180, 255, 70), 6 * p.u, 0, 1.2f * p.u);
    auto area = [&](int i) { return p.rect(kX + 10, kY + 10 + i * row_h, kW - 20, row_h); };
    const float cx = kX + kW - 28 - kControl;  // linker Rand der Regler

    if (s.mark >= 0 && n) {
        if (in.up) s.mark = next_row(rows, s.mark, -1);
        if (in.down) s.mark = next_row(rows, s.mark, 1);
    }
    int over = -1;
    for (int i = 0; i < n; i++)
        if (selectable(rows[i]) && area(i).has(mouse)) over = i;
    if (!ImGui::IsMouseDown(0)) s.dragging = false;
    if (over >= 0 && !s.dragging && (in.moved || in.click)) {
        s.mark = over;
        if (rows[over].kind == MenuRow::Keys && mouse.x >= p.at(cx, 0).x)
            s.column = mouse.x < p.at(cx + kControl / 2, 0).x ? 0 : 1;
    }

    for (int i = 0; i < n; i++) {
        const MenuRow& r = rows[i];
        const float y = kY + 10 + i * row_h, ty = y + (row_h - size * 1.2f) / 2, mid = p.at(0, y + row_h / 2).y;
        if (r.kind == MenuRow::Section) {
            p.text(p.at(kX + 28, ty + 2), r.label, size * .88f, true, kOrange, 0, 1.5f);
            const float lx = kX + 44 + p.width(r.label, size * .88f, true, 1.5f) / p.u;
            // Tastenseite: Spaltenköpfe
            if (!r.value.empty()) {
                for (int c = 0; c < 2; c++) {
                    const std::string& t = c ? r.value2 : r.value;
                    p.text(p.at(cx + kControl * (.25f + .5f * c) - p.width(t, size * .88f, true) / p.u / 2, ty + 2), t, size * .88f, true, kBlue);
                }
            } else {
                p.dl->AddLine({p.at(lx, 0).x, mid}, {p.at(kX + kW - 28, 0).x, mid}, IM_COL32(127, 180, 255, 60), p.u);
            }
            continue;
        }
        const bool marked = i == s.mark;
        const ImU32 col = marked ? kWhite : r.enabled ? kText : r.kind == MenuRow::Record ? kFaded : IM_COL32(98, 114, 152, 255);
        if (marked) {
            const Rect a = area(i);
            p.dl->AddRectFilled({a.x, a.y + p.u}, {a.x + a.w, a.y + a.h - p.u}, IM_COL32(242, 107, 56, 62), 4 * p.u);
            p.dl->AddRectFilled({a.x, a.y + p.u}, {a.x + 5 * p.u, a.y + a.h - p.u}, kOrange, 2 * p.u);
        }
        p.text(p.at(kX + 28, ty), r.label, size, marked, col);
        auto centered = [&](const std::string& t, float left, float w, ImU32 c, bool bold) {
            const std::string f = p.fit(t, size, bold, w);
            p.text(p.at(left + (w - p.width(f, size, bold) / p.u) / 2, ty), f, size, bold, c);
        };
        auto box = [&](float left, float w, bool lit) {
            const Rect b = p.rect(left, y + 4, w, row_h - 8);
            p.dl->AddRectFilled({b.x, b.y}, {b.x + b.w, b.y + b.h}, lit ? kRed : r.enabled ? IM_COL32(32, 54, 106, 255) : IM_COL32(20, 32, 66, 255), 4 * p.u);
        };
        switch (r.kind) {
        case MenuRow::Choice:
            chevron(p, p.at(cx + 12, 0).x, mid, -1, marked ? kGold : kFaded);
            chevron(p, p.at(cx + kControl - 12, 0).x, mid, 1, marked ? kGold : kFaded);
            centered(r.value, cx + 28, kControl - 56, col, marked);
            break;
        case MenuRow::Slider: {
            const float a = p.at(cx + 12, 0).x, b = p.at(cx + kControl - 84, 0).x, k = a + (b - a) * r.fraction;
            p.dl->AddRectFilled({a, mid - 2.5f * p.u}, {b, mid + 2.5f * p.u}, IM_COL32(60, 84, 140, 255), 3 * p.u);
            p.dl->AddRectFilled({a, mid - 2.5f * p.u}, {k, mid + 2.5f * p.u}, kOrange, 3 * p.u);
            p.dl->AddCircleFilled({k, mid}, 8 * p.u, marked ? kGold : kWhite);
            p.text({p.at(cx + kControl - 12, 0).x - p.width(r.value, size, marked), p.at(0, ty).y}, r.value, size, marked, col);
            if (over == i && in.click && mouse.x >= a - 12 * p.u) s.dragging = true;
            if (s.dragging && marked) {
                ev = {MenuEvent::Slide, r.id, 0, 0, std::clamp((mouse.x - a) / (b - a), 0.0f, 1.0f)};
            }
            break;
        }
        case MenuRow::Progress: {
            const Rect b = p.rect(cx, y + 5, kControl, row_h - 10);
            p.dl->AddRectFilled({b.x, b.y}, {b.x + b.w, b.y + b.h}, IM_COL32(20, 32, 66, 255), 4 * p.u);
            if (r.fraction > 0)
                p.dl->AddRectFilled({b.x, b.y}, {b.x + b.w * std::min(r.fraction, 1.0f), b.y + b.h}, kRed, 4 * p.u);
            centered(r.value, cx + 8, kControl - 16, kWhite, false);
            break;
        }
        case MenuRow::Record: {
            const ImU32 c = r.enabled ? kText : kFaded;
            const float right = p.at(kX + 470, 0).x;
            p.text({right - p.width(r.value, size, r.enabled), p.at(0, ty).y}, r.value, size, r.enabled, r.enabled ? kGold : kFaded);
            p.text(p.at(kX + 540, ty), p.fit(r.value2, size, false, 230), size, false, c);
            p.text({p.at(kX + kW - 28, 0).x - p.width(r.value3, size, false), p.at(0, ty).y}, r.value3, size, false, kFaded);
            break;
        }
        case MenuRow::Button:
            box(cx, kControl, marked);
            centered(r.value, cx + 8, kControl - 16, col, marked);
            break;
        case MenuRow::Keys:
            for (int c = 0; c < 2; c++) {
                const bool lit = marked && c == s.column;
                box(cx + c * (kControl / 2 + 4), kControl / 2 - 4, lit);
                centered(c ? r.value2 : r.value, cx + c * (kControl / 2 + 4) + 6, kControl / 2 - 16, lit ? kWhite : kText, lit);
            }
            break;
        default: {
            const std::string f = p.fit(r.value, size, false, kControl);
            p.text({p.at(kX + kW - 28, 0).x - p.width(f, size, false), p.at(0, ty).y}, f, size, false, kFaded);
        }
        }
    }

    const std::string note = m.message.empty() && s.mark >= 0 && s.mark < n ? rows[s.mark].help : m.message;
    if (!note.empty()) {
        // Höchstens zwei Zeilen, getrennt am letzten passenden Leerzeichen.
        const ImU32 col = m.message.empty() ? kText : kGold;
        size_t cut = note.size();
        while (cut != std::string::npos && cut > 0 && p.width(note.substr(0, cut), 18, false) > (kW - 30) * p.u)
            cut = note.rfind(' ', cut - 1);
        if (cut == std::string::npos || cut == 0) cut = note.size();
        p.text(p.at(kX + 28, 620), p.fit(note.substr(0, cut), 18, false, kW - 30), 18, false, col);
        if (cut < note.size()) p.text(p.at(kX + 28, 643), p.fit(note.substr(cut + 1), 18, false, kW - 30), 18, false, col);
    }
    const bool mouse_back = draw_hints(p, s.mark < 0
        ? std::vector<Hint>{{pad ? m.back : "Esc", "Zurück", true}}
        : pad ? std::vector<Hint>{{m.confirm, "Ändern"}, {m.back, "Zurück", true}}
        : std::vector<Hint>{{"Pfeile", "Wählen und ändern"}, {"Enter", "Nehmen"}, {"Esc", "Zurück", true}}, in);

    if (in.back || mouse_back) {
        s.page = -1;
        ev = {};
        ev.type = MenuEvent::Cancel;
        return ev;
    }
    if (go >= 0) {
        open_page(s, m, go);
        return {};
    }
    if (s.mark < 0 || !n) return ev;
    const MenuRow& r = rows[s.mark];
    const bool clicked = in.click && over == s.mark;
    const int dir = in.left ? -1 : in.right ? 1 : 0;
    switch (r.kind) {
    case MenuRow::Choice:
        if (dir) ev = {MenuEvent::Change, r.id, dir};
        else if (in.take) ev = {MenuEvent::Change, r.id, 1};
        else if (clicked && mouse.x >= p.at(cx, 0).x) ev = {MenuEvent::Change, r.id, mouse.x < p.at(cx + kControl / 2, 0).x ? -1 : 1};
        break;
    case MenuRow::Slider:
        if (dir) ev = {MenuEvent::Change, r.id, dir};
        break;
    case MenuRow::Button:
        if (in.take || (clicked && mouse.x >= p.at(cx, 0).x)) ev = {MenuEvent::Activate, r.id};
        break;
    case MenuRow::Keys:
        if (dir) s.column = dir < 0 ? 0 : 1;
        if (in.take || (clicked && mouse.x >= p.at(cx, 0).x)) ev = {MenuEvent::Activate, r.id, 0, s.column};
        break;
    default: break;
    }
    return ev;
}

void begin_canvas() {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(vp->Size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin("##canvas", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoInputs |
                     ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
                     ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::PopStyleVar();
}

}  // namespace

void menu_load_fonts(MenuArt& art, const std::string& dir) {
    static const ImWchar ranges[] = {0x20, 0xFF, 0x2013, 0x2026, 0};
    ImFontAtlas* atlas = ImGui::GetIO().Fonts;
    // Fehlt eine Datei, bleibt die eingebaute Schrift statt eines Abbruchs.
    for (const char* f : {"LatoLatin-Regular.ttf", "LatoLatin-Bold.ttf"}) {
        FILE* file = ImFileOpen((dir + f).c_str(), "rb");
        if (!file) return;
        fclose(file);
    }
    for (int i = 0; i < kMenuFontSizes; i++) {
        art.regular[i] = atlas->AddFontFromFileTTF((dir + "LatoLatin-Regular.ttf").c_str(), kSizes[i], nullptr, ranges);
        art.bold[i] = atlas->AddFontFromFileTTF((dir + "LatoLatin-Bold.ttf").c_str(), kSizes[i], nullptr, ranges);
    }
}

MenuEvent menu_draw(MenuState& s, const MenuModel& m, const MenuArt& art) {
    begin_canvas();
    const Painter p = make_painter(ImGui::GetWindowDrawList(), art);
    Input in = read_input(s);
    const bool asking = !m.capture.empty();
    const bool cancel = asking && in.back && s.device == MenuDevice::Gamepad;
    if (asking) in = {};
    MenuEvent ev = s.page < 0 || m.tabs.empty() ? draw_home(s, m, p, in) : draw_page(s, m, p, in);
    if (asking) {
        p.dl->AddRectFilled({0, 0}, p.full, IM_COL32(5, 9, 24, 170));
        const Rect r = p.rect(330, 270, 620, 170);
        p.dl->AddRectFilled({r.x, r.y}, {r.x + r.w, r.y + r.h}, IM_COL32(16, 30, 72, 255), 6 * p.u);
        p.dl->AddRect({r.x, r.y}, {r.x + r.w, r.y + r.h}, kOrange, 6 * p.u, 0, 2 * p.u);
        p.text(p.at(640 - p.width(m.capture, 26, true) / p.u / 2, 308), m.capture, 26, true, kWhite);
        const std::string hint = "Esc: abbrechen     Entf: leer lassen";
        p.text(p.at(640 - p.width(hint, 19, false) / p.u / 2, 372), hint, 19, false, kFaded);
        ev = {};
        if (cancel) ev.type = MenuEvent::Cancel;
    }
    ImGui::End();
    return ev;
}

void menu_backdrop(const MenuArt& art, ImVec2* pos, ImVec2* size) {
    begin_canvas();
    const Painter p = make_painter(ImGui::GetWindowDrawList(), art);
    draw_background(p, .62f);
    ImGui::End();
    *pos = p.at(60, 36);
    *size = {1160 * p.u, 648 * p.u};
}
