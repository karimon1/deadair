#include "ui/menu.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "core/rng.h"

namespace da {

namespace {
const Vec4 kBg{0.0f, 0.0f, 0.0f, 0.86f};
const Vec4 kYellow{1.0f, 0.92f, 0.2f, 1.0f};
const Vec4 kCyan{0.3f, 1.0f, 1.0f, 1.0f};
const Vec4 kWhite{0.95f, 0.95f, 0.92f, 1.0f};
const Vec4 kGreen{0.4f, 1.0f, 0.4f, 1.0f};
const Vec4 kRed{1.0f, 0.2f, 0.2f, 1.0f};
const Vec4 kMagenta{1.0f, 0.3f, 1.0f, 1.0f};
const Vec4 kDim{0.55f, 0.6f, 0.55f, 1.0f};
}  // namespace

void Menu::push(std::shared_ptr<MenuPage> p) {
    editing_ = false;
    waitingBind_ = false;
    stack_.push_back(std::move(p));
    MenuPage* t = top();
    if (t->refresh) t->refresh(*t);
    t->selected = std::clamp(t->selected, 0, std::max(0, (int)t->items.size() - 1));
    if (!t->items.empty() && !selectable(t->items[(size_t)t->selected])) moveSel(1);
}

void Menu::pop() {
    editing_ = false;
    waitingBind_ = false;
    if (!stack_.empty()) stack_.pop_back();
}

bool Menu::selectable(const MenuItem& it) const { return it.kind != MenuItemKind::Label && it.kind != MenuItemKind::Spacer; }

void Menu::moveSel(int dir) {
    MenuPage* p = top();
    if (!p || p->items.empty()) return;
    int n = (int)p->items.size();
    for (int i = 0; i < n; ++i) {
        p->selected = (p->selected + dir + n) % n;
        if (selectable(p->items[(size_t)p->selected])) return;
    }
}

void Menu::keyUp() {
    if (editing_) return;
    moveSel(-1);
    if (sound.move) sound.move();
}
void Menu::keyDown() {
    if (editing_) return;
    moveSel(1);
    if (sound.move) sound.move();
}

void Menu::changed(MenuItem& it) {
    if (it.onChange) it.onChange();
}

void Menu::adjust(MenuItem& it, int dir) {
    switch (it.kind) {
        case MenuItemKind::Toggle:
            cfg_.setBool(it.cvar, !cfg_.getBool(it.cvar));
            changed(it);
            break;
        case MenuItemKind::Slider: {
            float v = cfg_.getFloat(it.cvar, it.minV);
            v = std::clamp(std::round((v + dir * it.step) / it.step) * it.step, it.minV, it.maxV);
            cfg_.setFloat(it.cvar, v);
            changed(it);
            break;
        }
        case MenuItemKind::Choice: {
            if (it.values.empty()) break;
            std::string cur = cfg_.getString(it.cvar);
            int idx = 0;
            for (size_t i = 0; i < it.values.size(); ++i)
                if (it.values[i] == cur) idx = (int)i;
            idx = (idx + dir + (int)it.values.size()) % (int)it.values.size();
            cfg_.set(it.cvar, it.values[(size_t)idx]);
            changed(it);
            break;
        }
        default: return;
    }
    if (sound.move) sound.move();
}

void Menu::keyLeft() {
    if (editing_ || !top() || top()->items.empty()) return;
    adjust(top()->items[(size_t)top()->selected], -1);
}
void Menu::keyRight() {
    if (editing_ || !top() || top()->items.empty()) return;
    adjust(top()->items[(size_t)top()->selected], 1);
}

void Menu::keyEnter() {
    MenuPage* p = top();
    if (!p || p->items.empty()) return;
    MenuItem& it = p->items[(size_t)p->selected];
    if (editing_) {
        editing_ = false;
        cfg_.set(it.cvar, editBuf_);
        changed(it);
        if (sound.select) sound.select();
        return;
    }
    if (waitingBind_) return;
    switch (it.kind) {
        case MenuItemKind::Action:
            if (sound.select) sound.select();
            if (it.action) it.action();  // may push/pop pages: don't touch `it` afterwards
            return;
        case MenuItemKind::Text:
            editing_ = true;
            editBuf_ = cfg_.getString(it.cvar);
            if (sound.select) sound.select();
            return;
        case MenuItemKind::Bind:
            waitingBind_ = true;
            if (sound.select) sound.select();
            return;
        case MenuItemKind::Toggle:
        case MenuItemKind::Choice:
            adjust(it, 1);
            return;
        default: return;
    }
}

void Menu::keyBack() {
    if (waitingBind_) {
        waitingBind_ = false;
        if (sound.back) sound.back();
        return;
    }
    if (editing_) {
        editing_ = false;
        if (sound.back) sound.back();
        return;
    }
    MenuPage* p = top();
    if (!p) return;
    if (sound.back) sound.back();
    if (p->onBack) p->onBack();
    else if (stack_.size() > 1) pop();
}

void Menu::keyBackspace() {
    if (editing_ && !editBuf_.empty()) editBuf_.pop_back();
    else if (top() && !top()->items.empty() && top()->items[(size_t)top()->selected].kind == MenuItemKind::Bind) {
        MenuItem& it = top()->items[(size_t)top()->selected];
        cfg_.set(it.cvar, ""); changed(it);
    }
}

void Menu::captureBind(const std::string& value) {
    if (!waitingBind_ || !top() || top()->items.empty()) return;
    MenuItem& it = top()->items[(size_t)top()->selected];
    if (it.kind != MenuItemKind::Bind) { waitingBind_ = false; return; }
    cfg_.set(it.cvar, value); changed(it); waitingBind_ = false;
    if (sound.select) sound.select();
}

void Menu::textInput(const std::string& s) {
    if (!editing_ || !top()) return;
    const MenuItem& it = top()->items[(size_t)top()->selected];
    for (char c : s) {
        if ((unsigned char)c < 32 || (unsigned char)c > 126) continue;
        if (!it.allowed.empty() && it.allowed.find(c) == std::string::npos) continue;
        if (editBuf_.size() < it.maxLen) editBuf_ += c;
    }
}

void Menu::mouseMove(float x, float y) {
    if (editing_ || waitingBind_ || !top()) return;
    for (const Hit& h : hits_)
        if (y >= h.y0 && y < h.y1 && x >= listX0_ && x <= listX1_ && top()->selected != h.index) {
            top()->selected = h.index;
            if (sound.move) sound.move();
        }
}

void Menu::mouseClick(float x, float y, bool right) {
    if (!top()) return;
    if (right) {
        keyBack();
        return;
    }
    for (const Hit& h : hits_) {
        if (y < h.y0 || y >= h.y1 || x < listX0_ || x > listX1_) continue;
        top()->selected = h.index;
        MenuItem& it = top()->items[(size_t)h.index];
        if (it.kind == MenuItemKind::Slider || it.kind == MenuItemKind::Choice) {
            adjust(it, x < h.valueX ? -1 : 1);
        } else {
            keyEnter();
        }
        return;
    }
}

void Menu::wheel(int dy) {
    if (dy > 0) keyUp();
    else if (dy < 0) keyDown();
}

std::string Menu::valueText(const MenuItem& it) const {
    if (it.dynamicValue) return it.dynamicValue();
    char buf[64];
    switch (it.kind) {
        case MenuItemKind::Toggle: return cfg_.getBool(it.cvar) ? "[ON ]" : "[OFF]";
        case MenuItemKind::Slider: {
            float v = cfg_.getFloat(it.cvar, it.minV);
            snprintf(buf, sizeof(buf), "%.*f", it.decimals, v);
            int segs = 12, lit = (int)std::round((v - it.minV) / std::max(1e-6f, it.maxV - it.minV) * segs);
            std::string bar(" ");
            for (int i = 0; i < segs; ++i) bar += i < lit ? '#' : '.';
            return "<" + bar + " > " + buf;
        }
        case MenuItemKind::Choice: {
            std::string cur = cfg_.getString(it.cvar);
            for (size_t i = 0; i < it.values.size(); ++i)
                if (it.values[i] == cur) return "< " + it.choices[i] + " >";
            return "< " + cur + " >";
        }
        case MenuItemKind::Text: return cfg_.getString(it.cvar);
        case MenuItemKind::Bind: return cfg_.getString(it.cvar).empty() ? "[ UNBOUND ]" : "[ " + cfg_.getString(it.cvar) + " ]";
        default: return "";
    }
}

void Menu::draw(UIDraw& ui, float t, bool overGame) {
    MenuPage* p = top();
    if (!p) return;
    if (p->refresh) p->refresh(*p);
    if (!p->items.empty()) {
        p->selected = std::clamp(p->selected, 0, (int)p->items.size() - 1);
        if (!selectable(p->items[(size_t)p->selected])) moveSel(1);
    }
    float W = (float)ui.width(), H = (float)ui.height();
    float s = std::clamp(H / 720.0f, 0.75f, 2.2f);
    float px = 18 * s;  // body text size
    float lh = 26 * s;

    // panel
    float pw = std::min(W - 40 * s, 900 * s);
    float x0 = (W - pw) / 2, y0 = 40 * s;
    float ph = H - 80 * s;
    ui.rect(x0, y0, pw, ph, overGame ? Vec4{0, 0, 0, 0.8f} : kBg);

    // teletext header row
    char hdr[128];
    int clock = (int)t;
    snprintf(hdr, sizeof(hdr), "%s  DEAD AIR TELETEXT  %02d:%02d:%02d", p->pageNumber.empty() ? "P100" : p->pageNumber.c_str(),
             (12 + clock / 3600) % 24, (clock / 60) % 60, clock % 60);
    ui.text(x0 + 12 * s, y0 + 8 * s, hdr, 14 * s, kWhite);
    // title bar: double height block letters on a colored band
    ui.rect(x0, y0 + 30 * s, pw, 62 * s, {0.0f, 0.0f, 0.55f, 1.0f});
    ui.rect(x0, y0 + 30 * s, 10 * s, 62 * s, kRed);
    ui.text(x0 + 26 * s, y0 + 34 * s, p->title, 50 * s, kYellow, TXT_CHROMA, 1.05f);
    float y = y0 + 100 * s;
    if (!p->subtitle.empty()) {
        ui.text(x0 + 26 * s, y, p->subtitle, 14 * s, kCyan);
        y += 24 * s;
    }
    // separator of colored blocks
    for (int i = 0; i < 36; ++i) {
        static const Vec4 cols[] = {kRed, kGreen, kYellow, {0.2f, 0.3f, 1.0f, 1}, kMagenta, kCyan, kWhite};
        ui.rect(x0 + 26 * s + i * (pw - 52 * s) / 36, y, (pw - 52 * s) / 36 - 2 * s, 4 * s, cols[(i + (int)(t * 2)) % 7]);
    }
    y += 16 * s;

    // items (scrolling)
    float listTop = y, listBottom = y0 + ph - 70 * s;
    int visible = std::max(1, (int)((listBottom - listTop) / lh));
    if (p->selected < p->scroll) p->scroll = p->selected;
    if (p->selected >= p->scroll + visible) p->scroll = p->selected - visible + 1;
    p->scroll = std::clamp(p->scroll, 0, std::max(0, (int)p->items.size() - visible));
    hits_.clear();
    listX0_ = x0;
    listX1_ = x0 + pw;
    float valueX = x0 + pw * 0.52f;
    for (int i = p->scroll; i < (int)p->items.size() && i < p->scroll + visible; ++i) {
        MenuItem& it = p->items[(size_t)i];
        bool sel = i == p->selected;
        std::string label = it.dynamicLabel ? it.dynamicLabel() : it.label;
        if (it.kind == MenuItemKind::Spacer) {
            y += lh * 0.5f;
            continue;
        }
        if (it.kind == MenuItemKind::Label) {
            ui.text(x0 + 26 * s, y + 4 * s, label, 14 * s, it.color.w > 0 ? it.color : kDim);
            y += lh * 0.8f;
            continue;
        }
        hits_.push_back({y, y + lh, i, valueX + 100 * s});
        if (sel) {
            float flick = 0.75f + 0.25f * std::sin(t * 9.0f);
            ui.rect(x0 + 18 * s, y, pw - 36 * s, lh - 2 * s, {0.85f * flick, 0.85f * flick, 0.1f, 1.0f});
        }
        Vec4 c = sel ? Vec4{0, 0, 0, 1} : (it.color.w > 0 ? it.color : kWhite);
        ui.text(x0 + 30 * s, y + 3 * s, (sel ? "> " : "  ") + label, px, c);
        std::string val;
        if (waitingBind_ && sel) val = std::fmod(t, 0.8f) < 0.4f ? "PRESS A KEY..." : "               ";
        else if (editing_ && sel) val = editBuf_ + (std::fmod(t, 0.8f) < 0.4f ? "_" : " ");
        else val = valueText(it);
        if (!val.empty()) ui.text(valueX, y + 3 * s, val, px, sel ? Vec4{0, 0, 0.4f, 1} : kCyan);
        y += lh;
    }
    if (p->scroll > 0) ui.text(x0 + pw - 40 * s, listTop - 2 * s, "^", px, kYellow);
    if (p->scroll + visible < (int)p->items.size()) ui.text(x0 + pw - 40 * s, listBottom - lh * 0.6f, "v", px, kYellow);

    // help line for selected item
    float fy = y0 + ph - 62 * s;
    if (!p->items.empty() && !p->items[(size_t)p->selected].help.empty())
        ui.text(x0 + 26 * s, fy, p->items[(size_t)p->selected].help, 13 * s, kGreen);
    if (!statusLine.empty() && statusAge < 8.0f)
        ui.text(x0 + 26 * s, fy + 18 * s, statusLine, 14 * s, std::fmod(t, 0.6f) < 0.4f ? kRed : kYellow);
    // fastext bar
    float fb = y0 + ph - 26 * s;
    float qw = (pw - 24 * s) / 4;
    const char* fast[] = {"ENTER SELECT", "</> ADJUST", "ESC BACK", p->footer.empty() ? "DO NOT ADJUST YOUR SET" : p->footer.c_str()};
    const Vec4 fcol[] = {kRed, kGreen, kYellow, kCyan};
    for (int i = 0; i < 4; ++i) ui.text(x0 + 12 * s + i * qw, fb, fast[i], 13 * s, fcol[i]);
}

}  // namespace da
